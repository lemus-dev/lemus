#include "unit.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vortex {

namespace {
constexpr float kInputSilence = 1e-10f; // -200 dBFS

// The op-amps' swings about their references. U34, a TLC2272 on +5VA, rail to rail, about VREF
// (REFBUF, 2.1 V); its input clamped by D16/D18 to the rails. U32, an MC34072 on +8VA, about 3.5 V:
// to within 0.1 V of ground, 1.4 V of the supply.
constexpr double kU34Low = -2.05, kU34High = 2.85, kClampLow = -2.7, kClampHigh = 3.5;
constexpr double kU32Low = -3.4, kU32High = 3.1;

// The converters' filters, between the analog rate and the codec's: the sinc's -6 dB point at 0.5
// Fs, 0.8 ms each side, 80 dB (Kaiser): the data sheet's passband to 0.45 Fs, stopband from 0.55 Fs.
constexpr double kFilterCutoff = 0.5 * kSampleRate, kFilterHalf = 0.8e-3, kFilterBeta = 7.86;
// Between the host's rate and the analog rate: a sinc at the lower rate's Nyquist frequency, 0.3 ms
// each side (80 dB from 4.2 kHz above it; flat to 17.9 kHz at 44.1 kHz, past the codec's band).
constexpr double kHostHalf = 0.3e-3;

// The CS4216's noise, white in band: the A/D's 85 dB and the D/A's 83 dB instantaneous dynamic
// range (typical, its data sheet), against a full-scale sine.
constexpr double kAdcRangeDb = 85, kDacRangeDb = 83;

uint64_t mix64(uint64_t x)
{
	x ^= x >> 33;
	x *= 0xff51afd7ed558ccdull;
	x ^= x >> 33;
	x *= 0xc4ceb9fe1a85ec53ull;
	return x ^ (x >> 33);
}
} // namespace

double Unit::potShare(double rotation)
{
	// an audio taper as an exponential through 10 % at mid: (81^t - 1) / 80
	const double t = std::clamp(rotation, 0.0, 1.0);
	return (std::pow(81.0, t) - 1.0) / 80.0;
}

void Unit::Channel::reset()
{
	for (analog::Cascade *f : {&couplingIn, &preEmphasis, &antiAlias, &output, &outCoupling})
		f->reset();
}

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

void Unit::factoryInitialize()
{
	Board &b = *m_board;
	const int knob = b.knob(Board::kProgram);
	auto press = [&](Board::Switch sw) {
		b.setSwitch(sw, true);
		runSilent(0.15);
		b.setSwitch(sw, false);
		runSilent(0.3);
	};
	auto turnTo = [&](int detent) {
		while (b.knob(Board::kProgram) != detent) {
			b.setKnob(Board::kProgram, b.knob(Board::kProgram) + 1);
			runSilent(0.03);
		}
		runSilent(0.2);
	};
	b.setSwitch(Board::kPresetReg, true);
	b.setSwitch(Board::kAB, true);
	powerOn(1.0);
	b.setSwitch(Board::kPresetReg, false);
	b.setSwitch(Board::kAB, false);
	runSilent(0.2);
	press(Board::kPresetReg); // the test list
	turnTo(12);
	press(Board::kPresetReg); // test C: "PA" after about a second
	runSilent(1.5);
	press(Board::kPresetReg); // back to the list
	turnTo(9);
	press(Board::kPresetReg); // test 9: out of the diagnostics
	runSilent(0.5);
	turnTo(knob);
}

void Unit::wake()
{
	m_asleep = false;
	m_quiet = 0;
	m_hissTail.levels.clear();
	m_panelSteadyBlocks = 0;
}

bool Unit::loadState(const std::vector<uint8_t> &s)
{
	if (!m_board->loadState(s))
		return false;
	prepare(m_hostRate);
	wake();
	return true;
}

int Unit::latencyAt(double hostRate)
{
	// each resampler's kernel centre (and a sample of its stepping) in host samples, a codec
	// sample's wait for its frame, and a margin
	const double up = std::ceil(kHostHalf * hostRate) + 1;
	const double dec = (std::ceil(kFilterHalf * analog::kRate) + 1) * hostRate / analog::kRate;
	const double inter = (std::ceil(kFilterHalf * kSampleRate) + 1) * hostRate / kSampleRate;
	const double down = (std::ceil(kHostHalf * analog::kRate) + 1) * hostRate / analog::kRate;
	return int(std::ceil(up + dec + inter + down + 2 * hostRate / kSampleRate)) + 2;
}

void Unit::prepare(double hostRate)
{
	m_hostRate = hostRate;
	const double edge = 0.5 * std::min(hostRate, analog::kRate);
	for (int ch = 0; ch < 2; ++ch) {
		m_up[ch] = std::make_unique<Resampler>(hostRate, analog::kRate, edge, kHostHalf, kFilterBeta);
		m_dec[ch] = std::make_unique<Resampler>(analog::kRate, kSampleRate, kFilterCutoff, kFilterHalf, kFilterBeta);
		m_int[ch] = std::make_unique<Resampler>(kSampleRate, analog::kRate, kFilterCutoff, kFilterHalf, kFilterBeta);
		m_down[ch] = std::make_unique<Resampler>(analog::kRate, hostRate, edge, kHostHalf, kFilterBeta);
	}
	const double fs = analog::kRate;
	analog::Poly num, den;
	for (auto &c : m_ch) {
		analog::inputCoupling(num, den);
		c.couplingIn.design(num, den, fs);
		analog::preEmphasis(num, den);
		c.preEmphasis.design(num, den, fs);
		analog::antiAlias(num, den);
		c.antiAlias.design(num, den, fs);
		analog::output(num, den);
		c.output.design(num, den, fs);
		analog::outputCoupling(num, den);
		c.outCoupling.design(num, den, fs);
	}
	m_adcNoise = std::pow(10.0, -kAdcRangeDb / 20) * 32768.0 / std::sqrt(2.0);
	m_dacNoise = std::pow(10.0, -kDacRangeDb / 20) / std::sqrt(2.0);
	m_noise.reseed(0x5f3759dfu);
	m_hissTail.prepare(hostRate);

	m_latency = latencyAt(hostRate);
	size_t size = 64;
	while (size < size_t(m_latency) * 2 + 64)
		size *= 2;
	for (auto &f : m_fifo)
		f.assign(size, 0.0f);
	m_fifoMask = size - 1;
	m_fifoRead = 0;
	m_fifoWrite = size_t(m_latency);
	m_adcCount[0] = m_adcCount[1] = 0;
	m_settleSamples = int64_t(std::ceil((kMemorySeconds + 0.2) * hostRate));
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
		if (levels.size() == 16)
			levels.erase(levels.begin());
		levels.push_back(10 * std::log10(blockSum / blockLen + 1e-30));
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

// One host sample to the analog rate, through the input stages to the A/D's modulator (its full
// scale as 1), and on through the decimation filter: each codec sample it completes waits in the
// queue for its frame.
void Unit::inputSample(int channel, float x, double share)
{
	Channel &c = m_ch[channel];
	auto &queue = m_adcQueue[channel];
	int &count = m_adcCount[channel];
	Resampler &dec = *m_dec[channel];
	// the A/D's input gain (LG/RG, 1.5 dB a step) and its modulator's full scale
	const int gain = channel == 0 ? m_board->codec().gainL() : m_board->codec().gainR();
	const double toCodec = (gain != 0 ? std::pow(10.0, 1.5 * gain / 20) : 1.0) / kCodecFS;
	// U34's input noise and the thermal noise of the wiper and R90, white to the analog rate's
	// Nyquist frequency
	const double hiss = analog::inputNoise(share) * std::sqrt(0.5 * analog::kRate);
	m_up[channel]->push(x, [&](float a) {
		double v = c.couplingIn(double(a) * kVoltsFS) * share + hiss * m_noise.gauss();
		v = std::clamp(v, kClampLow, kClampHigh);
		v = std::clamp(c.preEmphasis(v), kU34Low, kU34High);
		v = c.antiAlias(v);
		const float u = float(std::clamp(v * toCodec, -1.0, 1.0));
		dec.push(u, [&](float y) {
			if (count < int(queue.size()))
				queue[size_t(count++)] = y;
		});
	});
}

void Unit::frame()
{
	int16_t adc[2];
	for (int ch = 0; ch < 2; ++ch) {
		const double c = double(m_adcQueue[ch][0]) * 32768.0 + m_adcNoise * m_noise.gauss();
		adc[ch] = int16_t(std::clamp(std::floor(c + 0.5), -32768.0, 32767.0));
		for (int k = 1; k < m_adcCount[ch]; ++k)
			m_adcQueue[ch][size_t(k - 1)] = m_adcQueue[ch][size_t(k)];
		--m_adcCount[ch];
	}
	int16_t dac[2];
	m_board->runFrame(adc[0], adc[1], dac[0], dac[1]);
	watchPanel();

	const auto &codec = m_board->codec();
	for (int ch = 0; ch < 2; ++ch) {
		// the D/A: its attenuation (1.5 dB a step), mute, its noise; the interpolation filter, the
		// output stages at the analog rate, the host's rate
		const int atten = ch == 0 ? codec.attenL() : codec.attenR();
		double d = codec.mute() ? 0.0 : dac[ch] / 32768.0;
		if (atten != 0)
			d *= std::pow(10.0, -1.5 * atten / 20);
		d += m_dacNoise * m_noise.gauss();
		Channel &c = m_ch[ch];
		auto &fifo = m_fifo[ch];
		Resampler &down = *m_down[ch];
		size_t at = m_fifoWrite; // both channels from here: their resamplers run in step
		m_int[ch]->push(float(d), [&](float a) {
			double v = std::clamp(c.output(double(a) * kCodecFS), kU32Low, kU32High);
			v = c.outCoupling(v);
			down.push(float(v / kVoltsFS), [&](float y) {
				fifo[at & m_fifoMask] = y;
				++at;
			});
		});
		if (ch == 1)
			m_fifoWrite = at;
	}
}

// The panel's state, for sleep: the display latch's values over a tenth of a second (the
// multiplexing cycles through the same few), steady when two tenths in a row saw the same set.
void Unit::watchPanel()
{
	const uint16_t v = m_board->displayLatch();
	bool seen = false;
	for (int i = 0; i < m_seenCount; ++i)
		if (m_seen[size_t(i)] == v) {
			seen = true;
			break;
		}
	if (!seen && m_seenCount < int(m_seen.size()))
		m_seen[size_t(m_seenCount++)] = v;
	if (++m_seenFrames < int(kSampleRate / 10))
		return;
	uint64_t sig = uint64_t(m_seenCount);
	for (int i = 0; i < m_seenCount; ++i)
		sig += mix64(m_seen[size_t(i)] + 1);
	m_panelSteadyBlocks = sig == m_lastPanelSig ? m_panelSteadyBlocks + 1 : 0;
	m_lastPanelSig = sig;
	m_seenCount = 0;
	m_seenFrames = 0;
}

void Unit::process(const float *inL, const float *inR, float *outL, float *outR, int n)
{
	// the pot turns smoothly: from where it was to where it is across the block
	const double target = potShare(inputPot);
	const double from = m_share < 0 ? target : m_share;
	const double step = n > 0 ? (target - from) / n : 0.0;
	m_share = target;
	for (int i = 0; i < n; ++i) {
		const double share = from + step * (i + 1);
		// NaN or Inf from the host as silence: through the filters it would stay for good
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
			m_hissTail.render(m_noise, outL[i], outR[i]);
			continue;
		}

		inputSample(0, l, share);
		inputSample(1, r, share);
		while (m_adcCount[0] > 0 && m_adcCount[1] > 0)
			frame();

		if (m_fifoRead >= m_fifoWrite)
			++m_underruns;
		outL[i] = m_fifo[0][m_fifoRead & m_fifoMask];
		outR[i] = m_fifo[1][m_fifoRead & m_fifoMask];
		++m_fifoRead;

		m_hissTail.push(outL[i], outR[i]);
		if (m_idleSleep && m_quiet >= m_settleSamples && m_panelSteadyBlocks >= 3 && m_hissTail.steady()) {
			m_hissTail.fit();
			m_asleep = true;
		}
	}
}

} // namespace vortex
