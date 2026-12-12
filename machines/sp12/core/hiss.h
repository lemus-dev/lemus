// The SP-12's own hiss at its outputs, from the data sheets (always on, as the project has it; it
// runs while the rest of the unit sleeps). Added at the host's rate after the decimators:
// - ch1, ch2: the SSM2044's input noise (its "90 dB signal-to-noise" against the ±400 µA output
//   through 15k, about 0.95 µV/√Hz at the output with the filter open: 5.7 nV/√Hz at its input),
//   filtered by the filter as it is (three poles at its current cutoff), and the transimpedance
//   amp's own (TL084 18 nV/√Hz, noise gain 1 + 15k / 3.3k);
// - ch3-ch6: the hold buffer, the two filter followers and the filter's resistors, about 30 nV/√Hz;
// - ch7, ch8: the hold buffer, 18 nV/√Hz;
// - MIX OUT: the channels' through 22k + 1k into the MIX pot's feedback, and the mix amp's own
//   (18 nV/√Hz times its noise gain, 1 + Rfb / (23k / 8)).
// Deterministic (a fixed seed), so renders repeat. No JUCE.
#pragma once

#include <cstddef>
#include <array>
#include <cmath>
#include <cstdint>

namespace sp12 {

class Hiss {
public:
	void prepare(double rate)
	{
		m_rate = rate;
		m_unit = std::sqrt(rate / 2); // white noise of 1 V/√Hz has this RMS at this rate
		m_state = 0x9e3779b97f4a7c15ull;
		m_lp.fill(0);
		m_pole.fill(-1);
	}

	// One sample of each output's hiss (volts). `poleHz`: the dynamic filters' cutoffs now;
	// `rfb`: the MIX pot's resistance; `plugged`: the outputs in use (off the mix).
	void sample(const double poleHz[2], double rfb, const std::array<bool, 8> &plugged, double ch[8], double &mix)
	{
		constexpr double kTl084 = 18e-9, kFixed = 30e-9, kSsmOut = 0.95e-6, kIvGain = 1 + 15e3 / 3.3e3;
		for (int c = 0; c < 2; ++c) {
			// three one-pole sections at the filter's cutoff
			if (poleHz[c] != m_pole[size_t(c)]) { // the filter's cutoff moved
				m_pole[size_t(c)] = poleHz[c];
				m_a[size_t(c)] = std::exp(-2 * 3.14159265358979323846 * std::min(poleHz[c], 0.45 * m_rate) / m_rate);
			}
			const double a = m_a[size_t(c)];
			double x = gauss() * kSsmOut * m_unit;
			for (int k = 0; k < 3; ++k) {
				auto &z = m_lp[size_t(c * 3 + k)];
				z = x + a * (z - x);
				x = z;
			}
			ch[c] = x + gauss() * kTl084 * kIvGain * m_unit;
		}
		for (int c = 2; c < 6; ++c)
			ch[c] = gauss() * kFixed * m_unit;
		for (int c = 6; c < 8; ++c)
			ch[c] = gauss() * kTl084 * m_unit;
		double sum = 0;
		int on = 0;
		for (int c = 0; c < 8; ++c)
			if (!plugged[size_t(c)]) {
				sum += ch[c];
				++on;
			}
		mix = -rfb / 23e3 * sum + gauss() * kTl084 * (1 + rfb / (23e3 / std::max(1, on))) * m_unit;
	}

	// MIX OUT's hiss alone, for when no channel output is taken: the same noise at MIX OUT as
	// sample() gives (the same spectrum and level), with the white parts (the channels' buffers,
	// the transimpedance amps, the mix amp) drawn as one. 3 draws a sample in place of 11.
	double sampleMix(const double poleHz[2], double rfb, const std::array<bool, 8> &plugged)
	{
		constexpr double kTl084 = 18e-9, kFixed = 30e-9, kSsmOut = 0.95e-6, kIvGain = 1 + 15e3 / 3.3e3;
		const double g = -rfb / 23e3;
		double sum = 0, var = 0;
		int on = 0;
		for (int c = 0; c < 2; ++c) {
			if (poleHz[c] != m_pole[size_t(c)]) {
				m_pole[size_t(c)] = poleHz[c];
				m_a[size_t(c)] = std::exp(-2 * 3.14159265358979323846 * std::min(poleHz[c], 0.45 * m_rate) / m_rate);
			}
			if (plugged[size_t(c)])
				continue;
			const double a = m_a[size_t(c)];
			double x = gauss() * kSsmOut * m_unit;
			for (int k = 0; k < 3; ++k) {
				auto &z = m_lp[size_t(c * 3 + k)];
				z = x + a * (z - x);
				x = z;
			}
			sum += x;
			var += (kTl084 * kIvGain) * (kTl084 * kIvGain);
			++on;
		}
		for (int c = 2; c < 8; ++c)
			if (!plugged[size_t(c)]) {
				var += c < 6 ? kFixed * kFixed : kTl084 * kTl084;
				++on;
			}
		const double amp = kTl084 * (1 + rfb / (23e3 / std::max(1, on)));
		if (g != m_lastG || var != m_lastVar || amp != m_lastAmp) {
			m_lastG = g;
			m_lastVar = var;
			m_lastAmp = amp;
			m_white = std::sqrt(g * g * var + amp * amp) * m_unit;
		}
		return g * sum + gauss() * m_white;
	}

private:
	double m_lastG = 0, m_lastVar = -1, m_lastAmp = 0, m_white = 0;
	// A standard normal sample (sum of four uniforms, scaled: close enough for hiss).
	double gauss()
	{
		double s = 0;
		for (int k = 0; k < 4; ++k) {
			m_state ^= m_state << 13;
			m_state ^= m_state >> 7;
			m_state ^= m_state << 17;
			s += double(m_state >> 11) * (1.0 / 9007199254740992.0);
		}
		return (s - 2.0) * 1.7320508075688772; // variance 4/12 -> 1
	}

	double m_rate = 48000, m_unit = 1;
	uint64_t m_state = 1;
	std::array<double, 6> m_lp{};
	std::array<double, 2> m_pole{-1, -1}, m_a{}; // the cutoffs last seen, their pole coefficient
};

} // namespace sp12
