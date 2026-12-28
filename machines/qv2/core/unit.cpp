#include "unit.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace qv2 {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr float kInputSilence = 1e-10f; // -200 dBFS
// The op-amps' swing (on +-12 V).
constexpr double kSwing = 10.5;
// A 10K "A" pot's share of its track at mid rotation (the INPUT and OUTPUT LEVEL pots' taper is not
// in the service manual; an assumption, docs/improvements.md).
constexpr double kTaperMid = 0.15;

double potShare(double position)
{
	const double t = std::clamp(position, 0.0, 1.0);
	return t < 0.5 ? 2 * t * kTaperMid : kTaperMid + (t - 0.5) * 2 * (1 - kTaperMid);
}

// A first-order high-pass (C into R) by the bilinear transform at rate fs.
void highPass(double r, double c, double fs, double &b0, double &b1, double &a1)
{
	const double k = 2 * fs * r * c;
	b0 = k / (1 + k);
	b1 = -b0;
	a1 = (1 - k) / (1 + k);
}
} // namespace

Unit::Unit(std::vector<uint8_t> rom) : m_board(std::make_unique<Board>(std::move(rom)))
{
	prepare(48000);
}

void Unit::runSilent(double seconds)
{
	m_board->runSilent(int(seconds * kSampleRate));
}

void Unit::powerOn(double seconds)
{
	m_board->powerOn();
	runSilent(seconds);
	wake();
}

void Unit::reinitialize()
{
	m_board->powerOn();
	for (const int k : {Board::kKeyProgram, Board::kKeyCompare, Board::kKeyBlockLeft})
		m_board->setKey(k, true);
	runSilent(1.0);
	for (const int k : {Board::kKeyProgram, Board::kKeyCompare, Board::kKeyBlockLeft})
		m_board->setKey(k, false);
	runSilent(1.5);
	wake();
}

void Unit::prepare(double hostRate)
{
	m_hostRate = hostRate;
	m_direct = std::abs(hostRate - kSampleRate) < 1e-6;
	m_inL = std::make_unique<Resampler>(hostRate, kSampleRate, 0.9);
	m_inR = std::make_unique<Resampler>(hostRate, kSampleRate, 0.9);
	m_upL = std::make_unique<Resampler>(kSampleRate, hostRate, 0.9);
	m_upR = std::make_unique<Resampler>(kSampleRate, hostRate, 0.9);
	for (FirstOrder *f : {&m_inCoupL, &m_inCoupR}) {
		highPass(12e3, 4.7e-6, kSampleRate, f->b0, f->b1, f->a1);
		f->reset();
	}
	for (FirstOrder *f : {&m_outCoupL, &m_outCoupR}) {
		highPass(10e3, 4.7e-6, kSampleRate, f->b0, f->b1, f->a1);
		f->reset();
	}
	for (FirstOrder *f : {&m_adcHpL, &m_adcHpR}) {
		highPass(1.0, 1.0 / (2 * kPi * 1.7), kSampleRate, f->b0, f->b1, f->a1);
		f->reset();
	}
	// The converters' noise, white across the band: the SAA7360's 97 dB dynamic range (typical, in
	// 18-bit mode: its data sheet; the firmware reads 18 bits from 1.02) and the AK4318A's 98 dB S/N
	// (service manual §4.20).
	m_adcNoise = std::pow(10.0, -97.0 / 20) * 131072.0;
	m_dacNoise = std::pow(10.0, -98.0 / 20) * kDacVoltsFS / std::sqrt(2.0);
	m_noise.reseed(0x2545f491u);
	m_hissTail.prepare(hostRate);
	m_latency = latencyAt(hostRate);
	m_fifoL.assign(size_t(m_latency), 0.0f);
	m_fifoR.assign(size_t(m_latency), 0.0f);
	for (auto *b : {&m_bufL, &m_bufR, &m_wetL, &m_wetR}) {
		b->clear();
		b->reserve(64); // one sample's, at any two rates: none is taken on the audio thread
	}
	m_heldDebt = 0;
	m_settleSamples = int(std::ceil(kSettleSeconds * hostRate));
	(void)kPi;
}

void Unit::HissTail::prepare(double rate)
{
	const size_t n = size_t(rate * 0.25);
	ring[0].assign(n, 0.0f);
	ring[1].assign(n, 0.0f);
	pos = 0;
	blockSum = 0;
	blockCount = 0;
	blockLen = int(rate * 0.1);
	levels.clear();
	levels.reserve(17);
	for (auto &yy : y)
		for (auto &v : yy)
			v = 0;
}

void Unit::HissTail::push(float l, float r)
{
	ring[0][pos] = l;
	ring[1][pos] = r;
	pos = pos + 1 == ring[0].size() ? 0 : pos + 1;
	blockSum += 0.5 * (double(l) * l + double(r) * r);
	if (++blockCount == blockLen) {
		levels.push_back(10 * std::log10(blockSum / blockLen + 1e-30));
		if (levels.size() > 16)
			levels.erase(levels.begin());
		blockSum = 0;
		blockCount = 0;
	}
}

bool Unit::HissTail::steady() const
{
	if (levels.size() < 16)
		return false;
	const auto [lo, hi] = std::minmax_element(levels.begin(), levels.end());
	return *hi - *lo < 1.0 && *hi < -40.0;
}

// An all-pole fit (autocorrelation, Levinson-Durbin) of each channel's last 0.25 s: white noise
// through it has the same spectrum and level.
void Unit::HissTail::fit()
{
	const size_t n = ring[0].size();
	for (int ch = 0; ch < 2; ++ch) {
		// Every lag's sum in one pass over the ring, oldest first, 256 at a time laid newest first:
		// each lag adds up in the order it always did.
		double r[kOrder + 1]{}, w[256 + kOrder]{};
		for (size_t i = 0; i < n;) {
			const size_t m = std::min<size_t>(256, n - i);
			std::memmove(w + m, w, kOrder * sizeof(double));
			for (size_t j = m; j-- > 0; ++i)
				w[j] = ring[ch][pos + i < n ? pos + i : pos + i - n];
			for (size_t j = m; j-- > 0;)
				for (int k = 0; k <= kOrder; ++k)
					r[k] += w[j] * w[j + size_t(k)];
		}
		for (auto &v : a[ch])
			v = 0;
		a[ch][0] = 1;
		double e = r[0] * (1 + 1e-9) + 1e-30;
		for (int i = 1; i <= kOrder; ++i) {
			double acc = r[i];
			for (int j = 1; j < i; ++j)
				acc += a[ch][j] * r[i - j];
			const double k = -acc / e;
			double tmp[kOrder + 1];
			for (int j = 0; j <= kOrder; ++j)
				tmp[j] = a[ch][j];
			for (int j = 1; j < i; ++j)
				a[ch][j] = tmp[j] + k * tmp[i - j];
			a[ch][i] = k;
			e *= 1 - k * k;
		}
		gain[ch] = std::sqrt(std::max(e, 0.0) / double(n));
		for (auto &v : y[ch])
			v = 0;
	}
}

void Unit::HissTail::render(Noise &noise, float &l, float &r)
{
	for (int ch = 0; ch < 2; ++ch) {
		double v = gain[ch] * noise.gauss();
		for (int k = 1; k <= kOrder; ++k)
			v -= a[ch][k] * y[ch][k - 1];
		for (int k = kOrder - 1; k > 0; --k)
			y[ch][k] = y[ch][k - 1];
		y[ch][0] = v;
		(ch == 0 ? l : r) = float(v);
	}
}

// One word clock: volts at U26A/C's outputs in, volts at the jacks out.
void Unit::dspSample(double inL, double inR, double &outL, double &outR)
{
	auto code = [&](double v, FirstOrder &coupling, FirstOrder &dcFilter) {
		const double c = coupling(v) / kAdcVoltsFS * 131072.0 + m_adcNoise * m_noise.gauss();
		return int32_t(std::clamp(std::floor(dcFilter(c)), -131072.0, 131071.0));
	};
	int32_t l = 0, r = 0;
	m_board->runSample(code(inL, m_inCoupL, m_adcHpL), code(inR, m_inCoupR, m_adcHpR), l, r);
	// the D/A, U26's differential stages (gain 2), C26/C30 into the OUTPUT LEVEL pot, U18's drivers
	// (6 dB)
	const double share = potShare(outputPot);
	auto out = [&](int32_t c, FirstOrder &coupling) {
		const double dac = c / 131072.0 * kDacVoltsFS + m_dacNoise * m_noise.gauss();
		const double stage = std::clamp(2 * dac, -kSwing, kSwing);
		return std::clamp(2 * coupling(stage) * share, -kSwing, kSwing);
	};
	outL = out(l, m_outCoupL);
	outR = out(r, m_outCoupR);
}

// Each resampler interpolates about its kernel's centre: an output stands for the input time it is
// at but exists only once the kernel has filled. The FIFO is primed with the chain's lag and a
// margin, for a fixed latency; none at 48 kHz, the DSP's own rate.
int Unit::latencyAt(double hostRate)
{
	if (std::abs(hostRate - kSampleRate) < 1e-6)
		return 0;
	const int half = Resampler::kDefaultHalfTaps; // the kernels' centres, in their input's samples
	return int(std::ceil((half + 1) + (half + 1) * hostRate / kSampleRate)) + 4;
}

void Unit::process(const float *inL, const float *inR, float *outL, float *outR, int n)
{
	// the INPUT LEVEL stages: inverting, the pot's track (10K) over R62/R56 (1K)
	const double gainL = 10.0 * potShare(inputPotL), gainR = 10.0 * potShare(inputPotR);
	for (int i = 0; i < n; ++i) {
		// NaN or Inf from the host as silence: through the input stages it would stay in the filters
		// for good, NaN out until a reload (as the QuadraVerb's and the QuadraVerb GT's)
		float l = inL[i], r = inR[i];
		if (!std::isfinite(l))
			l = 0.0f;
		if (!std::isfinite(r))
			r = 0.0f;
		if (std::abs(l) >= kInputSilence || std::abs(r) >= kInputSilence) {
			m_quiet = 0;
			m_asleep = false;
		} else if (m_quiet < m_settleSamples)
			++m_quiet;

		if (m_asleep) {
			// the 80C31 keeps its time; DSP1 holds its memory; the hiss goes on
			for (m_heldDebt += kSampleRate / m_hostRate; m_heldDebt >= 1.0; m_heldDebt -= 1.0)
				m_board->runSampleHeld();
			m_hissTail.render(m_noise, outL[i], outR[i]);
			continue;
		}

		const double vl = std::clamp(-gainL * l * kVoltsFS, -kSwing, kSwing);
		const double vr = std::clamp(-gainR * r * kVoltsFS, -kSwing, kSwing);
		float yl = 0, yr = 0;
		if (m_direct) {
			double ol, orr;
			dspSample(vl, vr, ol, orr);
			yl = float(ol / kVoltsFS);
			yr = float(orr / kVoltsFS);
		} else {
			m_bufL.clear();
			m_bufR.clear();
			m_inL->push(float(vl), m_bufL);
			m_inR->push(float(vr), m_bufR);
			const size_t steps = std::min(m_bufL.size(), m_bufR.size());
			for (size_t k = 0; k < steps; ++k) {
				double ol, orr;
				dspSample(m_bufL[k], m_bufR[k], ol, orr);
				m_wetL.clear();
				m_wetR.clear();
				m_upL->push(float(ol / kVoltsFS), m_wetL);
				m_upR->push(float(orr / kVoltsFS), m_wetR);
				m_fifoL.append(m_wetL.data(), m_wetL.size());
				m_fifoR.append(m_wetR.data(), m_wetR.size());
			}
			if (!m_fifoL.empty()) {
				yl = m_fifoL.front();
				m_fifoL.pop_front();
			}
			if (!m_fifoR.empty()) {
				yr = m_fifoR.front();
				m_fifoR.pop_front();
			}
		}
		// The inverting input stages and U26's inverting differential stages: in phase overall.
		outL[i] = -yl;
		outR[i] = -yr;

		m_hissTail.push(outL[i], outR[i]);
		if (m_idleSleep && m_quiet >= m_settleSamples && m_hissTail.steady()) {
			m_hissTail.fit();
			m_asleep = true;
			m_heldDebt = 0;
		}
	}
}

} // namespace qv2
