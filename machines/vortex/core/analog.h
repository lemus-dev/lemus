// The Vortex's linear analog stages (sheet 1; right channel designators, the left's alike, as
// docs/circuit.md lists them) as discrete filters at kRate, four times the codec's rate: each
// stage's s-domain transfer from its parts, split at its real poles and zeros into first-order
// sections, each by the bilinear transform prewarped where it acts. Shared by the unit
// (core/unit.cpp) and the check against ngspice (tools/analog, tools/spice/ac.py).
//
// At the host's rate (44.1 or 48 kHz) a bilinear transform of the output network was 0.6 dB off at
// 3 kHz and 1.2 dB at 14 kHz (U32's feedback pole is at 28 kHz, R70/C50's at 81 kHz); at 125 kHz,
// section by section, it is within 0.01 dB to 14 kHz.
#pragma once

#include "board.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <initializer_list>

namespace vortex::analog {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 4 * kSampleRate; // 125 kHz

// Sheet 1, the right channel.
// Input: J11, C70 150p to ground (nothing against the host's zero ohms), C74 into the INPUT pot R86
// (its whole track to VREF_R), the wiper through R90 470R to U34's + input (no current).
constexpr double C74 = 10e-6, R86 = 50e3, R90 = 470;
// U34 (TLC2272), non-inverting: R89 || C77 from the output to the - input, R84 || (R83 + C71) from
// it to VREF_R. 1 + R89 / R84 = 21.08 at DC (26.5 dB), 66 above the pre-emphasis.
constexpr double R84 = 392, R89 = 7.87e3, C77 = 100e-12, R83 = 174, C71 = 0.1e-6;
// The TLC2272's gain-bandwidth product (typical at 5 V): at a gain of 66 the loop runs out at 33 kHz,
// 0.7 dB down at 14 kHz. Its second pole (50 degrees of phase margin) is left out.
constexpr double kU34Gbw = 2.18e6;
// The noise at U34's + input: the TLC2272's 9 nV/rtHz (1 kHz, typical; its 1/f part below 300 Hz left
// out) and the thermal noise of what drives it, R90 and the pot's wiper (its two parts in
// parallel), at 25 C. U32's 32 nV/rtHz at a noise gain of 3 is 20 dB under the D/A's: left out.
constexpr double kU34Noise = 9e-9, kFourKT = 4 * 1.380649e-23 * 298.15;
// V/rtHz at U34's + input for the wiper at `share` of the track
// Exactly zero (a coefficient or a root's imaginary part set to 0, not computed near it).
inline bool exactZero(double x) { return std::fpclassify(x) == FP_ZERO; }

inline double inputNoise(double share)
{
	return std::sqrt(kU34Noise * kU34Noise + kFourKT * (R90 + R86 * share * (1 - share)));
}
// R88 into C58 at the codec's input (its input resistance, 20K at least, left out: 0.065 dB at most).
constexpr double R88 = 150, C58 = 0.01e-6;
// Output: the codec's output into R70, C50 || (C49 + R66) to ground, C52 into R75 at U32's virtual
// ground (MC34072, inverting), R79 || C60 its feedback.
constexpr double R70 = 820, C50 = 0.01e-6, C49 = 0.047e-6, R66 = 316, C52 = 10e-6, R75 = 4.22e3, R79 = 10e3,
                 C60 = 560e-12;
// U32's output through R78 510R, R69 110R, C48 into the jack, R64 47K (|| C46 150p, a pole at 1.7
// MHz, left out) to ground; the jack open (a high-impedance input).
constexpr double R78 = 510, R69 = 110, C48 = 10e-6, R64 = 47e3;

// transposed direct form II; a first-order section has b2 = a2 = 0
struct Biquad {
	double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
	double operator()(double x)
	{
		const double y = b0 * x + z1;
		z1 = b1 * x - a1 * y + z2;
		z2 = b2 * x - a2 * y;
		return y;
	}
	void reset() { z1 = z2 = 0; }
	std::complex<double> response(double f, double rate) const
	{
		const auto z = std::polar(1.0, -2 * kPi * f / rate);
		return (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z);
	}
};

// A polynomial in s, lowest power first, up to kMax.
constexpr int kMax = 4;
using Roots = std::array<std::complex<double>, kMax>;
struct Poly {
	std::array<double, kMax + 1> c{};
	int degree = 0;
	static Poly of(std::initializer_list<double> l)
	{
		Poly p;
		int i = 0;
		for (const double v : l)
			p.c[size_t(i++)] = v;
		p.degree = i - 1;
		return p;
	}
	Poly operator*(const Poly &o) const
	{
		Poly r;
		r.degree = degree + o.degree;
		for (int i = 0; i <= degree; ++i)
			for (int j = 0; j <= o.degree; ++j)
				r.c[size_t(i + j)] += c[size_t(i)] * o.c[size_t(j)];
		return r;
	}
	Poly operator+(const Poly &o) const
	{
		Poly r;
		r.degree = std::max(degree, o.degree);
		for (int i = 0; i <= r.degree; ++i)
			r.c[size_t(i)] = (i <= degree ? c[size_t(i)] : 0) + (i <= o.degree ? o.c[size_t(i)] : 0);
		return r;
	}
	int order() const
	{
		int n = degree;
		while (n > 0 && exactZero(c[size_t(n)]))
			--n;
		return n;
	}
	std::complex<double> at(std::complex<double> s) const
	{
		std::complex<double> v = 0;
		for (int i = degree; i >= 0; --i)
			v = v * s + c[size_t(i)];
		return v;
	}
	// The roots (Durand-Kerner), smallest first; those at the origin exact.
	int roots(Roots &out) const
	{
		const int n = order();
		int zeros = 0;
		while (zeros < n && exactZero(c[size_t(zeros)]))
			++zeros;
		Roots r{};
		const int m = n - zeros;
		if (m > 0) {
			Poly rest;
			rest.degree = m;
			for (int i = 0; i <= m; ++i)
				rest.c[size_t(i)] = c[size_t(i + zeros)];
			Roots z;
			double scale = 0;
			for (int i = 0; i < m; ++i)
				scale = std::max(scale, std::pow(std::abs(rest.c[size_t(i)] / rest.c[size_t(m)]), 1.0 / (m - i)));
			for (int i = 0; i < m; ++i)
				z[size_t(i)] = std::polar(scale, 0.4 + 2 * kPi * i / m);
			for (int it = 0; it < 1000; ++it) {
				double moved = 0;
				for (int i = 0; i < m; ++i) {
					std::complex<double> den = rest.c[size_t(m)];
					for (int j = 0; j < m; ++j)
						if (j != i)
							den *= z[size_t(i)] - z[size_t(j)];
					const auto d = rest.at(z[size_t(i)]) / den;
					z[size_t(i)] -= d;
					moved = std::max(moved, std::abs(d) / std::abs(z[size_t(i)]));
				}
				if (moved < 1e-15)
					break;
			}
			for (int i = 0; i < m; ++i) // real roots made exactly real
				r[size_t(zeros + i)] = std::abs(z[size_t(i)].imag()) < 1e-9 * std::abs(z[size_t(i)])
				                           ? std::complex<double>(z[size_t(i)].real(), 0)
				                           : z[size_t(i)];
		}
		std::sort(r.begin(), r.begin() + n, [](auto a, auto b) { return std::abs(a) < std::abs(b); });
		out = r;
		return n;
	}
};

// A transfer N(s) / D(s) as a gain and sections of first or second order: each pole, or complex
// pair, slowest first, takes the nearest zeros left (a pair up to two). Each section is whichever
// of two designs has the smaller worst error over 20 Hz to 15 kHz (the codec's band), in magnitude
// and phase (a degree as 0.01 dB): the bilinear transform prewarped where that error is least (the
// couplings, the poles above the band), or the matched z-transform with its gain set at DC, or at
// 1 kHz with a zero at the origin (the emphasis shelves, 3 to 16 kHz: 0.003 dB where the bilinear
// transform's warping left 0.08).
struct Cascade {
	static constexpr int kSections = kMax;
	std::array<Biquad, kSections> s;
	int n = 0;
	double gain = 1;

	void design(const Poly &num, const Poly &den, double rate)
	{
		Roots zr, pr;
		const int nz = num.roots(zr), np = den.roots(pr);
		std::array<bool, kMax> zUsed{}, pUsed{};
		n = 0;
		for (int i = 0; i < np; ++i) {
			if (pUsed[size_t(i)])
				continue;
			pUsed[size_t(i)] = true;
			// the pole, and its conjugate if complex
			Roots poles{}, zeros{};
			int npl = 0, nzr = 0;
			poles[size_t(npl++)] = pr[size_t(i)];
			if (!exactZero(pr[size_t(i)].imag()))
				for (int j = i + 1; j < np; ++j)
					if (!pUsed[size_t(j)] && std::abs(pr[size_t(j)] - std::conj(pr[size_t(i)])) <
					                             1e-6 * std::abs(pr[size_t(i)])) {
						pUsed[size_t(j)] = true;
						poles[size_t(npl++)] = pr[size_t(j)];
						break;
					}
			// zeros: as many as poles, nearest in size first (a complex zero brings its conjugate)
			while (nzr < npl) {
				int best = -1;
				for (int j = 0; j < nz; ++j)
					if (!zUsed[size_t(j)] && (best < 0 || std::abs(std::abs(zr[size_t(j)]) - std::abs(poles[0])) <
					                                          std::abs(std::abs(zr[size_t(best)]) - std::abs(poles[0]))))
						best = j;
				if (best < 0 || (!exactZero(zr[size_t(best)].imag()) && nzr + 2 > npl))
					break;
				zUsed[size_t(best)] = true;
				zeros[size_t(nzr++)] = zr[size_t(best)];
				if (!exactZero(zr[size_t(best)].imag()))
					for (int j = 0; j < nz; ++j)
						if (!zUsed[size_t(j)] && std::abs(zr[size_t(j)] - std::conj(zr[size_t(best)])) <
						                             1e-6 * std::abs(zr[size_t(best)])) {
							zUsed[size_t(j)] = true;
							zeros[size_t(nzr++)] = zr[size_t(j)];
							break;
						}
			}
			s[size_t(n++)] = section(zeros, nzr, poles, npl, rate);
		}
		// N/D = (num's leading coefficient prod(s - z)) / (den's prod(s - p)); each section is
		// prod(s - z) / prod(s - p) over its own roots
		gain = num.c[size_t(nz)] / den.c[size_t(np)];
	}

	// prod(s - z) / prod(s - p) as a discrete section
	static Biquad section(const Roots &z, int nzr, const Roots &p, int npl, double rate)
	{
		// s-domain coefficients, lowest power first
		auto expand = [](const Roots &r, int k) {
			std::array<double, 3> c{1, 0, 0};
			if (k == 1)
				c = {-r[0].real(), 1, 0};
			else if (k == 2)
				c = {(r[0] * r[1]).real(), -(r[0] + r[1]).real(), 1};
			return c;
		};
		const auto nc = expand(z, nzr), dc = expand(p, npl);
		auto analog = [&](double hz) {
			const std::complex<double> sj(0, 2 * kPi * hz);
			return (nc[0] + nc[1] * sj + nc[2] * sj * sj) / (dc[0] + dc[1] * sj + dc[2] * sj * sj);
		};
		auto score = [&](const Biquad &f) {
			double err = 0;
			for (int m = 0; m <= 48; ++m) {
				const double hz = 20 * std::pow(750.0, m / 48.0); // 20 Hz to 15 kHz
				const auto ratio = f.response(hz, rate) / analog(hz);
				err = std::max(err, std::abs(20 * std::log10(std::abs(ratio))) + 0.01 * std::abs(std::arg(ratio)) * 180 / kPi);
			}
			return err;
		};
		Biquad best;
		double bestErr = 1e300;
		for (int k = 0; k <= 80; ++k) { // the bilinear transform, prewarped from 100 Hz up
			const double warp = 100 * std::pow(10.0, k / 40.0);
			if (warp >= 0.45 * rate)
				break;
			const double kk = 2 * kPi * warp / std::tan(kPi * warp / rate), k2 = kk * kk;
			const double d = dc[0] + dc[1] * kk + dc[2] * k2;
			Biquad f;
			f.b0 = (nc[0] + nc[1] * kk + nc[2] * k2) / d;
			f.b1 = (2 * nc[0] - 2 * nc[2] * k2) / d;
			f.b2 = (nc[0] - nc[1] * kk + nc[2] * k2) / d;
			f.a1 = (2 * dc[0] - 2 * dc[2] * k2) / d;
			f.a2 = (dc[0] - dc[1] * kk + dc[2] * k2) / d;
			const double err = score(f);
			if (err < bestErr) {
				bestErr = err;
				best = f;
			}
		}
		{ // the matched z-transform: each root r at exp(r T)
			auto zpoly = [&](const Roots &r, int k) {
				std::array<double, 3> c{1, 0, 0};
				if (k == 1)
					c = {1, -std::exp(r[0].real() / rate), 0};
				else if (k == 2) {
					const auto e0 = std::exp(r[0] / rate), e1 = std::exp(r[1] / rate);
					c = {1, -(e0 + e1).real(), (e0 * e1).real()};
				}
				return c;
			};
			const auto bn = zpoly(z, nzr), ad = zpoly(p, npl);
			Biquad f;
			f.b0 = bn[0], f.b1 = bn[1], f.b2 = bn[2], f.a1 = ad[1], f.a2 = ad[2];
			bool atOrigin = false;
			for (int i = 0; i < nzr; ++i)
				atOrigin = atOrigin || z[size_t(i)] == 0.0;
			const double ref = atOrigin ? 1000 : 0;
			const double g = std::abs(analog(ref)) / std::abs(f.response(ref, rate));
			f.b0 *= g, f.b1 *= g, f.b2 *= g;
			if (std::isfinite(g) && score(f) < bestErr)
				best = f;
		}
		best.reset();
		return best;
	}

	double operator()(double x)
	{
		double y = x * gain;
		for (int i = 0; i < n; ++i)
			y = s[size_t(i)](y);
		return y;
	}
	void reset()
	{
		for (auto &f : s)
			f.reset();
	}
	std::complex<double> response(double f, double rate) const
	{
		std::complex<double> h = gain;
		for (int i = 0; i < n; ++i)
			h *= s[size_t(i)].response(f, rate);
		return h;
	}
};

// The stages' transfers.
inline void inputCoupling(Poly &num, Poly &den)
{
	num = Poly::of({0, C74 * R86});
	den = Poly::of({1, C74 * R86});
}
inline void preEmphasis(Poly &num, Poly &den)
{
	// 1 + Zf / Zg: [R84 (1 + s t77)(1 + s t83) + R89 (1 + s t83) + R89 R84 C71 s] / [R84 (1 + s t77)(1 + s t83)];
	// with the op-amp's gain wt / s, N / D becomes N / (D + s N / wt)
	const Poly a = Poly::of({1, R89 * C77}), b = Poly::of({1, R83 * C71});
	num = Poly::of({R84}) * a * b + Poly::of({R89}) * b + Poly::of({0, R89 * R84 * C71});
	den = Poly::of({R84}) * a * b + Poly::of({0, 1 / (2 * kPi * kU34Gbw)}) * num;
}
inline void antiAlias(Poly &num, Poly &den)
{
	num = Poly::of({1});
	den = Poly::of({1, R88 * C58});
}
inline void output(Poly &num, Poly &den)
{
	// -Zf G_L / (1 + R70 (G_A + G_L)): G_A = s C50 + s C49 / (1 + s t49), G_L = s C52 / (1 + s tL),
	// Zf = R79 / (1 + s tf); over (1 + s t49)(1 + s tL):
	// -R79 C52 s (1 + s t49) / [(1 + s tf) ((1 + s t49)(1 + s tL)(1 + s R70 C50) + s R70 C49 (1 + s tL)
	//                                       + s R70 C52 (1 + s t49))]
	const Poly a49 = Poly::of({1, C49 * R66}), aL = Poly::of({1, C52 * R75});
	num = Poly::of({0, -R79 * C52}) * a49;
	den = Poly::of({1, R79 * C60}) *
	      (a49 * aL * Poly::of({1, R70 * C50}) + Poly::of({0, R70 * C49}) * aL + Poly::of({0, R70 * C52}) * a49);
}
inline void outputCoupling(Poly &num, Poly &den)
{
	num = Poly::of({0, C48 * R64});
	den = Poly::of({1, C48 * (R64 + R78 + R69)});
}

// The analog response of a transfer, for the checks.
inline std::complex<double> analogResponse(const Poly &num, const Poly &den, double f)
{
	const std::complex<double> s(0, 2 * kPi * f);
	return num.at(s) / den.at(s);
}

} // namespace vortex::analog
