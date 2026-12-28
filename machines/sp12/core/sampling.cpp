#include "sp12/core/sampling.h"
#include "sp12/core/analog.h"

#include <cstddef>
#include <algorithm>
#include <cmath>
#include <complex>

namespace sp12 {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kAafSteps = 4; // the filter's steps an analog sample

// Polynomials in s' = s / kW0 (scaled so their coefficients stay near 1), ascending powers.
constexpr double kW0 = 2 * kPi * 10e3;
using Poly = std::vector<double>;
Poly mul(const Poly &a, const Poly &b)
{
	Poly r(a.size() + b.size() - 1, 0.0);
	for (size_t i = 0; i < a.size(); ++i)
		for (size_t j = 0; j < b.size(); ++j)
			r[i + j] += a[i] * b[j];
	return r;
}
Poly add(const Poly &a, const Poly &b)
{
	Poly r(std::max(a.size(), b.size()), 0.0);
	for (size_t i = 0; i < a.size(); ++i)
		r[i] += a[i];
	for (size_t i = 0; i < b.size(); ++i)
		r[i] += b[i];
	return r;
}
Poly scale(const Poly &a, double k)
{
	Poly r = a;
	for (auto &x : r)
		x *= k;
	return r;
}
// s as a polynomial in s'
const Poly kS{0.0, kW0};

// The anti-alias filter (soundmem.md 4.3; all R 1 %, all C 1000 pF polystyrene), solved for ideal
// op-amps. A section: an inverting summer (inputs X = sum of V/R, feedback Rf) whose output Vs
// drives a lossy integrator (Ra in, Rd || C feedback) -> V1, then an integrator (Rb, C) -> V2, fed
// back to the summer through Rfb. With P = Ra Rb C Rfb s (1 + s Rd C) and D = P + Rf Rd:
//   Vs = -Rf X P / D,   V1 = Rf Rd Rb C Rfb s X / D,   V2 = -Rf Rd Rfb X / D.
// Each signal is a numerator over the product of the sections' D so far.
struct Section {
	Poly vs, v1, v2, den;
};
Section section(const Poly &x, const Poly &xDen, double rf, double rfb, double ra, double rd, double rb)
{
	constexpr double c = 1e-9;
	const Poly p = mul(scale(kS, ra * rb * c * rfb), add({1.0}, scale(kS, rd * c)));
	const Poly d = add(p, {rf * rd});
	return {scale(mul(x, p), -rf), scale(mul(x, kS), rf * rd * rb * c * rfb), scale(x, -rf * rd * rfb), mul(xDen, d)};
}

} // namespace

double SampleInput::Iir::process(double x)
{
	const size_t n = a.size() - 1;
	const double y = b[0] * x + z[0];
	for (size_t i = 0; i + 1 < n; ++i)
		z[i] = b[i + 1] * x - a[i + 1] * y + z[i + 1];
	z[n - 1] = b[n] * x - a[n] * y;
	return y;
}

SampleInput::SampleInput()
{
	// section 1: R36 10.0k in, R40 10.0k, R34 10.0k from V2; R44 19.1k, C84 || R50 21.0k; R27 19.1k, C66
	const Poly one{1.0};
	const auto s1 = section(scale(one, 1.0 / 10.0e3), one, 10.0e3, 10.0e3, 19.1e3, 21.0e3, 19.1e3);
	// section 2: R22 107k from Vs1, R23 118k from V1, R25 14.7k from V2; R18, R20 10.0k; R26 13.3k, C67 || R28 43.2k; R24 13.3k, C65
	const Poly x2 = add(add(scale(s1.vs, 1 / 107e3), scale(s1.v1, 1 / 118e3)), scale(s1.v2, 1 / 14.7e3));
	const auto s2 = section(x2, s1.den, 10.0e3, 10.0e3, 13.3e3, 43.2e3, 13.3e3);
	// section 3: R16 124k, R15 402k, R13 47.5k; R17, R11 10.0k; R9 12.1k, C53 || R7 162k; R14 12.1k, C55
	const Poly x3 = add(add(scale(s2.vs, 1 / 124e3), scale(s2.v1, 1 / 402e3)), scale(s2.v2, 1 / 47.5e3));
	const auto s3 = section(x3, s2.den, 10.0e3, 10.0e3, 12.1e3, 162e3, 12.1e3);
	// the output summer IC76: R8 6.9k, R10 82.5k, R12 3.92k; feedback R6 31.6k || C51 1000 pF
	const Poly sum = add(add(scale(s3.vs, 1 / 6.9e3), scale(s3.v1, 1 / 82.5e3)), scale(s3.v2, 1 / 3.92e3));
	const Poly num = scale(sum, -31.6e3);
	const Poly den = mul(s3.den, add({1.0}, scale(kS, 31.6e3 * 1e-9)));
	// the bilinear transform at kAafSteps x the analog rate: s' = k (1 - z^-1) / (1 + z^-1)
	const size_t order = den.size() - 1;
	const double k = 2.0 * kAnalogRate * kAafSteps / kW0;
	std::vector<double> a(order + 1, 0.0), b(order + 1, 0.0);
	auto expand = [&](const Poly &p, std::vector<double> &out) {
		for (size_t q = 0; q < p.size(); ++q) {
			Poly t{1.0};
			for (size_t i = 0; i < q; ++i)
				t = mul(t, {1.0, -1.0});
			for (size_t i = q; i < order; ++i)
				t = mul(t, {1.0, 1.0});
			const double kq = p[q] * std::pow(k, double(q));
			for (size_t i = 0; i <= order; ++i)
				out[i] += kq * t[i];
		}
	};
	expand(den, a);
	expand(num, b);
	m_aaf.a.resize(order + 1);
	m_aaf.b.resize(order + 1);
	for (size_t i = 0; i <= order; ++i) {
		m_aaf.a[i] = a[i] / a[0];
		m_aaf.b[i] = b[i] / a[0];
	}
	m_aaf.z.assign(order, 0.0);
	prepare(48000);
}

double SampleInput::filterDb(double hz) const
{
	const std::complex<double> z1 = std::polar(1.0, -2 * kPi * hz / (kAnalogRate * kAafSteps));
	std::complex<double> n = 0, d = 0, zk = 1;
	for (size_t i = 0; i < m_aaf.a.size(); ++i) {
		n += m_aaf.b[i] * zk;
		d += m_aaf.a[i] * zk;
		zk *= z1;
	}
	return 20 * std::log10(std::abs(n / d));
}

double SampleInput::filterDcGain() const
{
	double n = 0, d = 0;
	for (size_t i = 0; i < m_aaf.a.size(); ++i) {
		n += m_aaf.b[i];
		d += m_aaf.a[i];
	}
	return n / d;
}

void SampleInput::prepare(double hostRate, double lead)
{
	m_rate = hostRate;
	m_step = hostRate / kAnalogRate;
	m_lead = int(std::ceil(lead + kSlots * m_step)) + 1; // and the frame that crosses the block's end
	// the interpolator's kernel: a Kaiser-windowed sinc cut at 0.95 of the host's Nyquist
	constexpr double kBeta = 8.0;
	auto i0 = [](double x) {
		double sum = 1, term = 1;
		for (int k = 1; k < 50; ++k) {
			term *= (x / (2 * k)) * (x / (2 * k));
			sum += term;
		}
		return sum;
	};
	const double fc = 0.95;
	m_table.assign(size_t((m_phases + 1) * 2 * m_half), 0.0f);
	for (int p = 0; p <= m_phases; ++p) {
		const double frac = double(p) / m_phases;
		double sum = 0;
		std::vector<double> row(size_t(2 * m_half));
		for (int j = 0; j < 2 * m_half; ++j) {
			const double t = (j - m_half + 1) - frac;
			const double x = fc * t;
			const double s = std::fabs(x) < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x);
			const double r = t / (m_half + 0.5);
			const double w = std::fabs(r) >= 1 ? 0.0 : i0(kBeta * std::sqrt(1 - r * r)) / i0(kBeta);
			row[size_t(j)] = s * w;
			sum += s * w;
		}
		for (int j = 0; j < 2 * m_half; ++j)
			m_table[size_t(p * 2 * m_half + j)] = float(row[size_t(j)] / sum);
	}
	m_hist.reserve(size_t(2 * m_half + m_lead) + (1 << 14)); // room for a block (push, on the audio thread)
	reset();
}

void SampleInput::reset()
{
	m_hist.assign(size_t(2 * m_half + m_lead), 0.0f);
	m_off = 0;
	m_pos = double(m_half);
	m_rest = false;
	std::fill(m_aaf.z.begin(), m_aaf.z.end(), 0.0);
	m_lastIn = 0;
	m_hpIn = m_hpOut = 0;
}

void SampleInput::push(const float *in, int n)
{
	if (m_off > 0) { // drop what the frames are done with, once a block
		m_hist.erase(m_hist.begin(), m_hist.begin() + std::ptrdiff_t(m_off));
		m_off = 0;
	}
	if (in == nullptr)
		m_hist.insert(m_hist.end(), size_t(n), 0.0f);
	else
		m_hist.insert(m_hist.end(), in, in + n);
}

void SampleInput::skip()
{
	m_pos += kSlots * m_step;
	const auto used = size_t(std::max(0.0, std::floor(m_pos) - m_half - 1));
	if (used > 0 && used < m_hist.size() - m_off) {
		m_off += used;
		m_pos -= double(used);
	}
	if (!m_rest) {
		std::fill(m_aaf.z.begin(), m_aaf.z.end(), 0.0);
		m_lastIn = 0;
		m_hpIn = m_hpOut = 0;
		m_rest = true;
	}
}

uint16_t SampleInput::frame(uint8_t gainBits, double pot)
{
	// the preamp: SAMPLE GAIN (10k log; its wiper loaded by the preamp's input resistance), the
	// 4053 (A = GAIN1 adds R67 11k at the input, B = -GAIN2 adds R81 110k in the feedback), R68
	// 100k in, R84 1M feedback; inverting
	const bool a = gainBits & 0x20, b = gainBits & 0x10;
	const double rin = a ? (100e3 * 11e3) / (100e3 + 11e3) : 100e3;
	const double rfb = b ? (1e6 * 110e3) / (1e6 + 110e3) : 1e6;
	const double t = (std::exp(4.394449 * std::clamp(pot, 0.0, 1.0)) - 1.0) / (std::exp(4.394449) - 1.0);
	const double rth = 10e3 * t * (1 - t);
	const double gain = -rfb * t / (rth + rin);
	double held = 0;
	m_rest = false;
	const float *hist = m_hist.data() + m_off;
	const size_t have = m_hist.size() - m_off;
	for (int k = 0; k < kSlots; ++k) {
		// the input at the analog rate
		double x = 0;
		const double base = std::floor(m_pos);
		const int i0 = int(base) - m_half + 1;
		if (i0 >= 0 && size_t(i0 + 2 * m_half) <= have) {
			const double fp = (m_pos - base) * m_phases;
			const int p = int(fp);
			const float mu = float(fp - p);
			const float *h0 = &m_table[size_t(p * 2 * m_half)], *h1 = h0 + 2 * m_half;
			float acc0 = 0, acc1 = 0;
			for (int j = 0; j < 2 * m_half; ++j) {
				acc0 += hist[i0 + j] * h0[j];
				acc1 += hist[i0 + j] * h1[j];
			}
			x = (acc0 + mu * (acc1 - acc0)) * Analog::kInVoltsFullScale;
		}
		m_pos += m_step;
		// the preamp, then the coupling caps' high-pass
		constexpr double kTau = 10.0e3 * 5e-6, kT = 1.0 / kAnalogRate;
		constexpr double kA = 2 * kTau / (2 * kTau + kT), kB = (2 * kTau - kT) / (2 * kTau + kT);
		const double pre = gain * x;
		m_hpOut = kA * (pre - m_hpIn) + kB * m_hpOut;
		m_hpIn = pre;
		const double v = m_hpOut;
		double y = 0;
		for (int st = 1; st <= kAafSteps; ++st)
			y = m_aaf.process(m_lastIn + (v - m_lastIn) * st / kAafSteps);
		m_lastIn = v;
		// the SAR starts during CNL7 (UCNL 7, UCNT2 = 1): the S&H holds the filter's output there
		if (k == kSlots - 1)
			held = y;
	}
	// done with the samples the kernel no longer needs
	const auto used = size_t(std::max(0.0, std::floor(m_pos) - m_half - 1));
	if (used > 0 && used < have) {
		m_off += used;
		m_pos -= double(used);
	}
	// the comparator against DACOUT = 5 V - 10 V x code / 4096
	return uint16_t(std::clamp(int(std::lround((5.0 - held) / 10.0 * 4096.0)), 0, 4095));
}

} // namespace sp12
