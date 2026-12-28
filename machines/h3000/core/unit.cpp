#include "unit.h"

#include <complex>

#include "murata.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace h3000 {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr float kInputSilence = 1e-10f; // -200 dBFS
// The op-amps' swing on +-15 V (TL072/TL074, NE5532).
constexpr double kSwing = 13.5;
// The analog side's points per sample period, and the D/A model's lag in them.
constexpr int kPoints = 4;
constexpr int kDacLag = DacOut::latencyPoints();
// Each input leg: R2 10K in series, R3 100K to ground at its follower.
constexpr double kLegs = 100e3 / 110e3;

// The CX20018's idle code: the auto-offset servo (U178/U179, U16) parks it between -6 and -5 LSB
// with the links as drawn (B = 11): analog-notes 3.1, a reading of the logic.
constexpr double kAdcIdle = -5.5;

double clip(double v) { return std::clamp(v, -kSwing, kSwing); }

// The bilinear transform of (b1 s + b0) / (a1 s + a0), matched at w (rad/s; 0: unwarped).
void firstOrder(double b1, double b0, double a1, double a0, double fs, double w, double &B0, double &B1, double &A1)
{
	const double k = w > 0 ? w / std::tan(w / (2 * fs)) : 2 * fs;
	const double d = a1 * k + a0;
	B0 = (b1 * k + b0) / d;
	B1 = (b0 - b1 * k) / d;
	A1 = (a0 - a1 * k) / d;
}

// The bilinear transform of (b2 s^2 + b1 s + b0) / (a2 s^2 + a1 s + a0), matched at w.
template <typename Bq>
void secondOrder(double b2, double b1, double b0, double a2, double a1, double a0, double fs, double w, Bq &q)
{
	const double k = w > 0 ? w / std::tan(w / (2 * fs)) : 2 * fs, k2 = k * k;
	const double d = a2 * k2 + a1 * k + a0;
	q.b0 = (b2 * k2 + b1 * k + b0) / d;
	q.b1 = 2 * (b0 - b2 * k2) / d;
	q.b2 = (b2 * k2 - b1 * k + b0) / d;
	q.a1 = 2 * (a0 - a2 * k2) / d;
	q.a2 = (a2 * k2 - a1 * k + a0) / d;
}
} // namespace

void Unit::Channel::reset()
{
	for (FirstOrder *f : {&inCoupling, &track, &outCoupling, &fbPole, &de, &hotPole, &coldPole})
		f->reset();
	pre.reset();
	in.reset();
	out.reset();
	sinx.reset();
	sh = shHeld = fb = vu = 0;
	dryLine.fill(0);
	xLine.fill(0);
}

Unit::Unit(Board::Roms roms) : m_board(std::make_unique<Board>(std::move(roms)))
{
	prepareFilters();
	prepare(44100);
}

void Unit::prepareFilters()
{
	for (auto &c : m_ch)
		prepareChannel(c);
}

void Unit::prepareChannel(Channel &c)
{
	const double fs = kRate;
	{
		// C1/C6 10u into R2 10K + R3 100K: 0.145 Hz
		firstOrder(10e-6 * 110e3, 0, 10e-6 * 110e3, 1, fs, 0, c.inCoupling.b0, c.inCoupling.b1, c.inCoupling.a1);
		// U4A: -(R16 / R14) (1 + s (R14 + R15) C12) / ((1 + s R15 C12) (1 + s R16 C13)), R14 15K,
		// R15 4.75K, C12 3.3n, R16 12K, C13 100p
		{
			const double g = -12e3 / 15e3, tz = (15e3 + 4.75e3) * 3.3e-9, tp = 4.75e3 * 3.3e-9, t13 = 12e3 * 100e-12;
			secondOrder(0, g * tz, g, tp * t13, tp + t13, 1, fs, 2 * kPi * 10e3, c.pre);
		}
		for (Murata *m : {&c.in, &c.out})
			for (int i = 0; i < kMurataSections; ++i) {
				auto &b = m->s[size_t(i)];
				b.b0 = kMurataSos[i][0];
				b.b1 = kMurataSos[i][1];
				b.b2 = kMurataSos[i][2];
				b.a1 = kMurataSos[i][3];
				b.a2 = kMurataSos[i][4];
			}
		// the deglitcher tracking: R91 2.2K with C96 1200 pF, 60.3 kHz
		firstOrder(0, 1, 2.2e3 * 1.2e-9, 1, fs, 2 * kPi * 20e3, c.track.b0, c.track.b1, c.track.a1);
		// C102 10u into R95 10K: 1.59 Hz
		firstOrder(10e-6 * 10e3, 0, 10e-6 * 10e3, 1, fs, 0, c.outCoupling.b0, c.outCoupling.b1, c.outCoupling.a1);
		// U29A, sin x/x: R96 13.7K, R97 4.3K, the T of C104/C105 1n and R98 2.2K
		{
			const double C = 1e-9, g96 = 1 / 13.7e3, g97 = 1 / 4.3e3, g98 = 1 / 2.2e3;
			secondOrder(C * C, C * (2 * g96 + 2 * g97 + g98), g98 * (g96 + g97), C * C, 2 * C * g96, g96 * g98, fs,
			            2 * kPi * 20e3, c.sinx);
		}
		// U29C: the AD7524's Rfb (about 10K, its data sheet's typical) with C109 1000 pF
		firstOrder(0, 1, 10e3 * 1e-9, 1, fs, 2 * kPi * 15.9e3, c.fbPole.b0, c.fbPole.b1, c.fbPole.a1);
		// de-emphasis: R101 10K, R102 1.58K, C113 10n, R108 11K (into U33B's virtual ground)
		{
			const double r101 = 10e3, r102 = 1.58e3, c113 = 10e-9, r108 = 11e3, rth = r101 * r108 / (r101 + r108);
			const double g = r108 / (r101 + r108);
			firstOrder(g * r102 * c113, g, (rth + r102) * c113, 1, fs, 2 * kPi * 10e3, c.de.b0, c.de.b1, c.de.a1);
		}
		// the drivers' feedback poles: R103 10K with C114 33p (482 kHz), R107 30K with C115 33p (161 kHz)
		firstOrder(0, 1, 10e3 * 33e-12, 1, fs, 2 * kPi * 20e3, c.hotPole.b0, c.hotPole.b1, c.hotPole.a1);
		firstOrder(0, 1, 30e3 * 33e-12, 1, fs, 2 * kPi * 20e3, c.coldPole.b0, c.coldPole.b1, c.coldPole.a1);
		c.reset();
	}
}

std::vector<Unit::StageResponse> Unit::stageResponses(double hz)
{
	Channel c;
	prepareChannel(c);
	using C = std::complex<double>;
	const C z1 = std::polar(1.0, -2 * kPi * hz / kRate); // z^-1
	auto first = [&](const FirstOrder &f) { return (f.b0 + f.b1 * z1) / (1.0 + f.a1 * z1); };
	auto biquad = [&](const Biquad &b) { return (b.b0 + b.b1 * z1 + b.b2 * z1 * z1) / (1.0 + b.a1 * z1 + b.a2 * z1 * z1); };
	auto out = [](const char *name, C h) {
		return StageResponse{name, 20 * std::log10(std::abs(h) + 1e-300), std::arg(h) * 180 / kPi};
	};
	return {
		out("receiver", -kLegs * 0.8932 * first(c.inCoupling)), // XLR pin 3 to U2A's output (+4 dBm jumpers)
		out("pre", biquad(c.pre)),                              // U2B's output to U4A's
		out("track", -first(c.track)),                       // the DAC to U27B's output, tracking
		out("sinx", first(c.outCoupling) * biquad(c.sinx)),  // U28's output through C102/R95 and U29A
		out("feedback", -first(c.fbPole)),                   // WET to U29C's output, the MDAC at full code
		out("output", (2.613 * first(c.hotPole) + 2.727 * first(c.coldPole)) * first(c.de)), // U29B's output to the XLR, hot - cold
	};
}

void Unit::runSilent(double seconds)
{
	const int n = int(seconds * kSampleRate);
	for (int i = 0; i < n; ++i)
		m_board->runSample(int16_t(-5), int16_t(-5));
}

void Unit::powerOn(double seconds)
{
	m_board->powerOn();
	runSilent(seconds);
	for (auto &c : m_ch)
		c.reset();
	m_dac.reset();
	wake();
}

void Unit::reinitialize()
{
	// Each answer when its question is on the LCD, as a hand would; 2 s for the OS to load the
	// first program after the last one.
	auto waitFor = [&](const char *text, double limit) {
		for (int i = 0; i < int(limit * kSampleRate); i += 441) {
			if (m_board->lcd().text(0).find(text) != std::string::npos || m_board->lcd().text(1).find(text) != std::string::npos)
				return;
			runSilent(0.01);
		}
	};
	auto press = [&](int key) {
		runSilent(0.5); // a reader's pause: a key the moment the question shows is not taken
		m_board->setKey(key, true);
		runSilent(0.1);
		m_board->setKey(key, false);
		runSilent(0.1);
	};
	m_board->powerOn();
	m_board->setKey(Board::kKeyFunction, true);
	runSilent(1.0);
	m_board->setKey(Board::kKeyFunction, false);
	waitFor("presets", 5.0);
	press(Board::kKeySoft2); // Yes
	waitFor("Operating", 5.0);
	press(Board::kKeySoft2); // Yes
	runSilent(2.0);
	for (auto &c : m_ch)
		c.reset();
	m_dac.reset();
	wake();
}

void Unit::prepare(double hostRate)
{
	m_hostRate = hostRate;
	m_direct = std::abs(hostRate - kRate) < 1e-6;
	m_inL = std::make_unique<Resampler>(hostRate, kRate, 0.9);
	m_inR = std::make_unique<Resampler>(hostRate, kRate, 0.9);
	m_upL = std::make_unique<Resampler>(kRate, hostRate, 0.9);
	m_upR = std::make_unique<Resampler>(kRate, hostRate, 0.9);
	// Noise: the A/D about 1 LSB rms; the D/A (PCM53) about half an LSB of its 20 V p-p; the output
	// stages about -95 dBu across 20 kHz. White at the analog rate.
	m_adcNoise = 1.0;
	m_dacNoise = 0.5 * 2 * kDacVoltsFS / 65536.0;
	m_outNoise = 13.7e-6 * std::sqrt(kRate / 2 / 20000.0);
	m_noise.reseed(0x51ed270bu);
	// the meter: C100 0.1u charged through R88 100R; it lets go through the front panel's load,
	// not on the schematic's sheets: 0.3 s taken (docs/research.md)
	m_vuAttack = 1 - std::exp(-1 / (kRate * 100 * 0.1e-6));
	m_vuRelease = 1 - std::exp(-1 / (kRate * 0.3));
	m_hissTail.prepare(hostRate);
	m_latency = latencyAt(hostRate);
	m_fifoL.assign(size_t(m_latency), 0.0f);
	m_fifoR.assign(size_t(m_latency), 0.0f);
	m_pendL.clear();
	m_pendR.clear();
	for (auto *b : {&m_bufL, &m_bufR, &m_wetL, &m_wetR}) { // a sample's worth: the audio thread doesn't grow them
		b->clear();
		b->reserve(64);
	}
	m_heldDebt = 0;
	m_settleSamples = int(std::ceil(kSettleSeconds * hostRate));
}

// The resamplers interpolate about their kernels' centres; the analog side runs a period at a time
// and the D/A model lags kDacLag points. The FIFO is primed with all of it and a margin.
int Unit::latencyAt(double hostRate)
{
	if (std::abs(hostRate - kRate) < 1e-6)
		return kDacLag + kPoints;
	const int half = Resampler::kDefaultHalfTaps;
	return int(std::ceil((half + 1) + (half + 1 + kDacLag + kPoints) * hostRate / kRate)) + 4;
}

// One point of a channel's input side: the XLR's volts to the sample/hold's input. Returns the dry
// mix signal (U4B's output).
double Unit::inputPoint(Channel &c, double x, uint8_t levelIn)
{
	const double receiver = plusFour ? 0.8932 : 4.75; // U2A: (47.5K || 11K) / 10K, or 47.5K / 10K
	const double rx = clip(-receiver * kLegs * c.inCoupling(x));
	const double u2b = clip(-rx * levelIn / 256.0);   // the AD7524 and U2B
	const double pre = clip(c.pre(u2b));
	const double dry = clip(7.8 * pre);                // U4B: 1 + 6.8K / 1K
	const double vu = dry * (10.0 / 28.0);             // R99 18K over R100 10K into U29D
	c.vu += (vu > c.vu ? m_vuAttack : m_vuRelease) * (std::max(vu, 0.0) - c.vu);
	const double mi = kMurataInGain * c.in(pre);
	const double sum = clip(-3.3 * mi - 0.22 * c.fb);  // U6A: R18 33K over R17 10K and R66 150K
	c.sh = -sum;                                       // the sample/hold's loop (U6B, Q1, U7A)
	return dry;
}

// One point of a channel's output side: the D/A's output (as a fraction of full scale) to the
// XLR's volts.
double Unit::outputPoint(Channel &c, double dac, double dry, uint8_t dryCode, uint8_t wetCode, uint8_t fbCode)
{
	// the PCM53: its complementary input with the MSB inverted (U204) turns the data over
	const double dacV = -dac * kDacVoltsFS + m_dacNoise * m_noise.gauss();
	const double held = -c.track(dacV);                 // U27B, inverting
	const double att = clip(-0.47 * held);              // U27A: 4.7K / 10K
	const double mo = kMurataOutGain * c.out(att);
	const double wet = clip(c.sinx(c.outCoupling(mo)));
	c.fb = clip(c.fbPole(-wet * fbCode / 256.0));       // U31 and U29C
	const double mix = clip(-(dryCode * dry + wetCode * wet) / 256.0); // the AD7528 into U29B
	const double de = c.de(mix);
	const double hot = clip(2.613 * c.hotPole(de)), cold = clip(-2.727 * c.coldPole(de)); // U33A: 1 + 10K / 6.2K; U33B: -30K / 11K
	return hot - cold + m_outNoise * m_noise.gauss();
}

int Unit::meterLeds(int ch) const
{
	// LM3915, bar mode: LED k (1-10) lit from 3.125 V x 10^(-3 (10 - k) / 20)
	const double v = m_ch[size_t(ch & 1)].vu;
	if (v <= 0)
		return 0;
	const int lit = int(std::floor(10 + 20 * std::log10(v / 3.125) / 3.0));
	return std::clamp(lit, 0, 10);
}

void Unit::period()
{
	Board &b = *m_board;
	const uint8_t levelIn[2] = {b.fader(2), b.fader(4)};
	auto code = [&](double v) {
		const double c = -v / kAdcVoltsFS * 32768.0 + kAdcIdle + m_adcNoise * m_noise.gauss();
		return int16_t(std::clamp(std::lround(c), -32768L, 32767L));
	};
	// the left converts from the sample/hold half a period before the right
	const int16_t adcL = code(m_ch[0].shHeld), adcR = [&] {
		const double xl = m_pendL.front(), xr = m_pendR.front();
		m_pendL.pop_front();
		m_pendR.pop_front();
		for (int ch = 0; ch < 2; ++ch) {
			Channel &c = m_ch[size_t(ch)];
			const size_t at = size_t(m_point & 15);
			c.xLine[at] = ch ? xr : xl;
			c.dryLine[at] = inputPoint(c, ch ? xr : xl, levelIn[ch]);
		}
		return code(m_ch[1].sh);
	}();
	for (int q = 1; q < kPoints; ++q) {
		const double xl = m_pendL.front(), xr = m_pendR.front();
		m_pendL.pop_front();
		m_pendR.pop_front();
		for (int ch = 0; ch < 2; ++ch) {
			Channel &c = m_ch[size_t(ch)];
			const size_t at = size_t((m_point + q) & 15);
			c.xLine[at] = ch ? xr : xl;
			c.dryLine[at] = inputPoint(c, ch ? xr : xl, levelIn[ch]);
		}
		if (q == kPoints / 2)
			m_ch[0].shHeld = m_ch[0].sh;
	}

	b.runSample(adcL, adcR);
	for (const auto &e : b.dacEvents())
		m_dac.step(e.channel, e.clk1, float(e.value) / 32768.0f);
	float dac[2][kPoints];
	m_dac.render(dac[0], dac[1]);

	// U32: A dry (06h), B wet (16h); U41: A wet (03h), B dry (13h)
	const uint8_t dryCode[2] = {b.fader(0x06), b.fader(0x13)}, wetCode[2] = {b.fader(0x16), b.fader(0x03)};
	const uint8_t fbCode[2] = {b.fader(0x05), b.fader(0x07)};
	const bool processed = b.relay();
	for (int q = 0; q < kPoints; ++q) {
		const size_t at = size_t((m_point + q - kDacLag) & 15);
		float y[2];
		for (int ch = 0; ch < 2; ++ch) {
			Channel &c = m_ch[size_t(ch)];
			const double v = outputPoint(c, dac[ch][q], c.dryLine[at], dryCode[ch], wetCode[ch], fbCode[ch]);
			y[ch] = float((processed ? v : c.xLine[at]) / kVoltsFS);
		}
		if (m_direct) {
			m_fifoL.push_back(y[0]);
			m_fifoR.push_back(y[1]);
		} else {
			m_wetL.clear();
			m_wetR.clear();
			m_upL->push(y[0], m_wetL);
			m_upR->push(y[1], m_wetR);
			m_fifoL.append(m_wetL.data(), m_wetL.size());
			m_fifoR.append(m_wetR.data(), m_wetR.size());
		}
	}
	m_point = (m_point + kPoints) & 15;
}

void Unit::process(const float *inL, const float *inR, float *outL, float *outR, int n)
{
	for (int i = 0; i < n; ++i) {
		// NaN or Inf from the host as silence: in the filters it would stay for good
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
			// the brain keeps its time; the PELs and the delay memory hold; the hiss goes on
			for (m_heldDebt += kSampleRate / m_hostRate; m_heldDebt >= 1.0; m_heldDebt -= 1.0)
				m_board->runSampleHeld(int16_t(-5), int16_t(-5));
			m_hissTail.render(m_noise, outL[i], outR[i]);
			continue;
		}

		const float vl = float(l * kVoltsFS), vr = float(r * kVoltsFS);
		if (m_direct) {
			m_pendL.push_back(vl);
			m_pendR.push_back(vr);
		} else {
			m_bufL.clear();
			m_bufR.clear();
			m_inL->push(vl, m_bufL);
			m_inR->push(vr, m_bufR);
			const size_t k = std::min(m_bufL.size(), m_bufR.size());
			m_pendL.append(m_bufL.data(), k);
			m_pendR.append(m_bufR.data(), k);
		}
		while (m_pendL.size() >= size_t(kPoints) && m_pendR.size() >= size_t(kPoints))
			period();

		float yl = 0, yr = 0;
		if (!m_fifoL.empty()) {
			yl = m_fifoL.front();
			m_fifoL.pop_front();
		}
		if (!m_fifoR.empty()) {
			yr = m_fifoR.front();
			m_fifoR.pop_front();
		}
		outL[i] = yl;
		outR[i] = yr;

		m_hissTail.push(outL[i], outR[i]);
		if (m_idleSleep && m_quiet >= m_settleSamples && m_hissTail.steady()) {
			m_hissTail.fit();
			m_asleep = true;
			m_heldDebt = 0;
		}
	}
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

// Settled: the last 0.8 s's power within 1 dB of the 0.8 s before, every block under -40 dBFS. By
// halves rather than block by block: a modulated program's hiss (222 FLANGER's swings 6 dB with its
// sweep) settles too.
bool Unit::HissTail::steady() const
{
	if (levels.size() < 16)
		return false;
	double a = 0, b = 0;
	for (size_t i = 0; i < 8; ++i) {
		a += std::pow(10.0, levels[i] / 10);
		b += std::pow(10.0, levels[i + 8] / 10);
	}
	const double hi = *std::max_element(levels.begin(), levels.end());
	return std::abs(10 * std::log10(a / b)) < 1.0 && hi < -40.0;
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

} // namespace h3000
