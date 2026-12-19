// The D/A converters' outputs as continuous signals: each PCM53 holds its code from one clock edge
// to the next, and its clock (a frequency synthesizer's, 22-88 kHz, or CLK1S) is not the host's.
// Each update is a step at its own time; rendered as band-limited steps (a windowed sinc's
// integral) at a fixed rate of 4 x 44.1 kHz, the hold's own sinc droop and images (up to that
// rate's Nyquist frequency) stay in, for the output filters to take out as the unit's do.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace h3000 {

class DacOut {
public:
	static constexpr int kOversample = 4;             // output points per 44.1 kHz period
	static constexpr int kClk1PerPoint = 832 / kOversample; // CLK1 ticks between points
	static constexpr int kHalf = 8;                   // the step's half width, in points
	static constexpr int kPhases = kClk1PerPoint; // an edge falls on a CLK1 tick: exact phases

	DacOut()
	{
		// The band-limited step's residual (its value minus the ideal step's) at offsets
		// -kHalf..kHalf points from the edge, per fractional phase: a Kaiser-windowed sinc cut at
		// 0.42 of the point rate (74 kHz), integrated.
		constexpr double kPi = 3.14159265358979323846;
		constexpr int kFine = 512; // integration steps per point
		const double fc = 0.42;
		const int n = 2 * kHalf * kFine;
		std::vector<double> integral(size_t(n + 1));
		double sum = 0;
		auto i0 = [](double x) {
			double s = 1, t = 1;
			for (int k = 1; k < 30; ++k) {
				t *= (x / (2 * k)) * (x / (2 * k));
				s += t;
			}
			return s;
		};
		const double beta = 8.0;
		for (int i = 0; i <= n; ++i) {
			const double x = double(i) / kFine - kHalf; // points from the centre
			const double s = std::fabs(x) < 1e-12 ? 2 * fc : std::sin(2 * kPi * fc * x) / (kPi * x);
			const double r = x / kHalf;
			const double w = std::fabs(r) <= 1 ? i0(beta * std::sqrt(1 - r * r)) / i0(beta) : 0;
			sum += s * w / kFine;
			integral[size_t(i)] = sum;
		}
		for (auto &v : integral)
			v /= sum;
		for (int p = 0; p < kPhases; ++p) {
			// the first point at or after an edge lies `frac` points after it (frac in [0, 1));
			// entry j is the point j - kHalf from that one, at t = j - kHalf + frac after the edge
			const double frac = double(p) / kPhases;
			for (int j = 0; j < 2 * kHalf; ++j) {
				const double t = (j - kHalf) + frac;
				const double pos = (t + kHalf) * kFine;
				const int i = int(std::floor(pos));
				double v = 1;
				if (i < n)
					v = integral[size_t(i)] + (pos - i) * (integral[size_t(i + 1)] - integral[size_t(i)]);
				m_table[size_t(p)][size_t(j)] = float(v - (t >= 0 ? 1.0 : 0.0));
			}
		}
	}

	void reset()
	{
		for (auto &c : m_ch) {
			c.level = 0;
			c.buf.fill(0);
		}
	}

	// A step to `value` (any scale) on channel ch, `clk1` CLK1 ticks into the period that render()
	// will close next (0 to 2 x 832 - 1: up to a period on). A channel's steps come in time order.
	void step(int ch, int clk1, float value)
	{
		auto &c = m_ch[size_t(ch)];
		const float delta = value - c.level;
		c.level = value;
		if (delta == 0)
			return;
		// point k (0 = the period's start, kOversample = the next one's) is the first at or after
		// the edge; buf index i is point i - kHalf
		const int k = (clk1 + kClk1PerPoint - 1) / kClk1PerPoint;
		const auto &a = m_table[size_t(k * kClk1PerPoint - clk1)];
		for (int j = 0; j < 2 * kHalf; ++j)
			c.buf[size_t(k + j)] += delta * a[size_t(j)];
		for (size_t i = size_t(k + kHalf); i < c.buf.size(); ++i)
			c.buf[i] += delta;
	}

	// Closes the period: kOversample points per channel, kHalf points (two periods) late.
	void render(float *out0, float *out1)
	{
		for (int ch = 0; ch < 2; ++ch) {
			auto &c = m_ch[size_t(ch)];
			float *out = ch ? out1 : out0;
			for (int q = 0; q < kOversample; ++q)
				out[q] = c.buf[size_t(q)];
			for (size_t i = 0; i + kOversample < c.buf.size(); ++i)
				c.buf[i] = c.buf[i + kOversample];
			for (size_t i = c.buf.size() - kOversample; i < c.buf.size(); ++i)
				c.buf[i] = c.level;
		}
	}

	// The latency the step's centring adds, in points.
	static constexpr int latencyPoints() { return kHalf; }

private:
	struct Channel {
		float level = 0; // after the last step
		// the output at points -kHalf .. kHalf + 2 kOversample - 1 of the open period
		std::array<float, 2 * kHalf + 2 * kOversample> buf{};
	};
	std::array<std::array<float, 2 * kHalf>, kPhases> m_table{};
	std::array<Channel, 2> m_ch;
};

} // namespace h3000
