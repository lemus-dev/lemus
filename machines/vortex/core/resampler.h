// The CS4216's converter filters as resamplers between the host's rate and the codec's 31.25 kHz:
// a streaming Kaiser-windowed sinc (mono), its polyphase table precomputed. The data sheet's
// decimation and interpolation filters pass to 0.45 Fs, stop from 0.55 Fs (80 dB for the A/D, 74 dB
// for the D/A), linear phase: here a sinc cut at 0.5 Fs (15.625 kHz) with a window for 80 dB over
// the same transition, so what the codec lets through between 0.45 and 0.55 Fs (aliases, images)
// comes through here too.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vortex {

class Resampler {
public:
	// cutoffHz: the sinc's -6 dB point; halfSeconds: the kernel's half length; beta: Kaiser's.
	Resampler(double inRate, double outRate, double cutoffHz, double halfSeconds, double beta)
		: m_step(inRate / outRate)
	{
		m_half = std::max(2, int(std::ceil(halfSeconds * inRate)));
		m_taps = 2 * m_half;
		m_ring.assign(size_t(2 * m_taps), 0.0f);
		const double fc = cutoffHz / inRate; // cycles per input sample
		const double i0b = besselI0(beta);
		m_table.resize(size_t((kPhases + 1) * m_taps));
		for (int p = 0; p <= kPhases; ++p) {
			const double frac = double(p) / kPhases;
			for (int j = 0; j < m_taps; ++j) {
				// tap j holds input (floor(t) - half + 1 + j): its distance from the output time t
				const double u = frac + (m_half - 1 - j);
				const double x = 2 * fc * u;
				const double sinc = std::fabs(x) < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x);
				const double r = u / (m_half + 0.0);
				const double w = std::fabs(r) >= 1 ? 0.0 : besselI0(beta * std::sqrt(1 - r * r)) / i0b;
				m_table[size_t(p * m_taps + j)] = float(2 * fc * sinc * w);
			}
		}
	}

	// The kernel's centre, in input samples: the delay it adds.
	int latencyInput() const { return m_half; }

	void reset()
	{
		std::fill(m_ring.begin(), m_ring.end(), 0.0f);
		m_at = 0;
		m_pos = 0;
		m_inCount = 0;
	}

	// One input sample in; emit(y) for each output sample it completes.
	template <typename Emit> void push(float x, Emit &&emit)
	{
		m_ring[size_t(m_at)] = x;
		m_ring[size_t(m_at + m_taps)] = x;
		m_at = m_at + 1 == m_taps ? 0 : m_at + 1;
		++m_inCount;
		// outputs whose kernel the inputs so far cover: time t (in input samples) with
		// floor(t) + half <= newest, so the window is always the last m_taps inputs
		const double newest = double(m_inCount - 1);
		while (m_pos < newest - m_half + 1) {
			emit(interp(m_pos));
			m_pos += m_step;
		}
	}

private:
	static constexpr int kPhases = 512;
	static constexpr double kPi = 3.14159265358979323846;

	static double besselI0(double x)
	{
		double sum = 1, term = 1;
		for (int k = 1; k < 64; ++k) {
			term *= (x / (2 * k)) * (x / (2 * k));
			sum += term;
			if (term < sum * 1e-17)
				break;
		}
		return sum;
	}

	float interp(double t) const
	{
		const double fl = std::floor(t);
		const double ph = (t - fl) * kPhases;
		const int p0 = std::min(int(ph), kPhases - 1);
		const float a = float(ph - p0);
		const float *k0 = &m_table[size_t(p0 * m_taps)];
		const float *k1 = k0 + m_taps;
		// the window is the last m_taps inputs (push), oldest first from the write position
		const float *x = &m_ring[size_t(m_at)];
		float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
		int j = 0;
		for (; j + 4 <= m_taps; j += 4) {
			s0 += x[j] * (k0[j] + a * (k1[j] - k0[j]));
			s1 += x[j + 1] * (k0[j + 1] + a * (k1[j + 1] - k0[j + 1]));
			s2 += x[j + 2] * (k0[j + 2] + a * (k1[j + 2] - k0[j + 2]));
			s3 += x[j + 3] * (k0[j + 3] + a * (k1[j + 3] - k0[j + 3]));
		}
		for (; j < m_taps; ++j)
			s0 += x[j] * (k0[j] + a * (k1[j] - k0[j]));
		return (s0 + s1) + (s2 + s3);
	}

	double m_step, m_pos = 0;
	int64_t m_inCount = 0; // 64 bits everywhere (Windows's long is 32)
	int m_half = 2, m_taps = 4, m_at = 0;
	std::vector<float> m_ring;  // the last m_taps inputs, twice over: a window never wraps
	std::vector<float> m_table; // (kPhases + 1) x m_taps
};

} // namespace vortex
