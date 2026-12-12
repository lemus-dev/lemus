#include "sp12/core/analog.h"

#include <cstddef>
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace sp12 {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kVt = 0.02585;              // thermal voltage at 300 K
constexpr double kVoct = 0.018 / 0.69314718; // SSM2044 FREQ law: 18 mV an octave (SSI2144 data sheet, -18..-20)
constexpr double kPad = 200.0 / (33000.0 + 200.0); // R114 33k / R117 200 ohm
constexpr double kHold = 4.7e-9;            // C95-C102
constexpr double kWindow = 2.25e-6;         // the 4051's on time per frame (uc.md 4.5)
// The GAIN-keyed control RC (analog.md 3.1): C111 10 µF; low: through D9 and R98 100 ohm to the
// latch's low (V_OL + V_D); high: from +15 V through R135 30k, Thevenin 4.99 V / 10.2k.
constexpr double kVcLow = 0.75, kTauLow = 100.0 * 10e-6;
constexpr double kVcRest = 4.99, kTauHigh = 10.2e3 * 10e-6;
constexpr double kFreqPerVc = 0.025053; // dV(FREQ)/dV(C) of the R125/R118/R112/R104 network
constexpr double kTrimQCurrent = (15.0 - 0.7) / (4.7e3 + 900.0); // the trim's Q current, 2.55 mA
// The metronome pulse at D12's cathode: the 74LS273's high less a diode drop.
constexpr double kMetronomeVolts = 3.4 - 0.6;

// A 10k "log" pot's resistance from its CCW end to the wiper, as a fraction: audio taper, 10 %
// at the middle.
double audioTaper(double x)
{
	x = std::clamp(x, 0.0, 1.0);
	constexpr double k = 4.394449; // 2 ln 9
	return (std::exp(k * x) - 1.0) / (std::exp(k) - 1.0);
}

// Polynomials in s, ascending powers.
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

} // namespace

// ---------------------------------------------------------------------------- SSM2044

void Ssm2044::reset()
{
	m_v.fill(0);
	m_f.fill(0);
	m_in = 0;
	m_hp = m_hpIn = m_lp = 0;
	unconverged = 0;
	setFreqVolts(restFreqVolts);
}

void Ssm2044::setFreqVolts(double v)
{
	if (v == m_lastV && restPoleHz == m_lastRest[0] && restFreqVolts == m_lastRest[1])
		return; // the cutoff as it was (it's set every slot; the control voltage rests most of the time)
	m_lastV = v;
	m_lastRest = {restPoleHz, restFreqVolts};
	m_poleHz = std::clamp(restPoleHz * std::exp(-(v - restFreqVolts) / kVoct), 1.0, 2.0e6);
	const double w = 2 * kPi * m_poleHz;
	m_w = {w, w, w, w * (0.01e-6 / 820e-12)};
}

// One stage: C dv/dt = Ifc tanh((u - v) / 2Vt), i.e. dv/dt = w f(u - v) with f(x) = 2Vt tanh(x / 2Vt),
// by the trapezoidal rule, solved by Newton (monotonic, so it converges from the last value).
double Ssm2044::stage(int i, double u)
{
	// g(v) = v - v0 - h (f(u - v) + f0) rises with v, and f lies in (-2Vt, 2Vt): the root is inside
	// [v0 + h (f0 - 2Vt), v0 + h (f0 + 2Vt)]. Newton inside that bracket, halving it where a step
	// would leave it (tanh saturates far from u, where Newton alone overshoots).
	const double v0 = m_v[size_t(i)], f0 = m_f[size_t(i)];
	const double h = 0.5 * m_t * m_w[size_t(i)];
	double lo = v0 + h * (f0 - 2 * kVt), hi = v0 + h * (f0 + 2 * kVt);
	double v = std::clamp(v0, lo, hi);
	bool ok = false;
	double fNew = 0;
	for (int it = 0; it < 60; ++it) {
		const double th = std::tanh((u - v) / (2 * kVt));
		const double g = v - v0 - h * (2 * kVt * th + f0);
		const double dg = 1 + h * (1 - th * th);
		const double dv = g / dg;
		if (std::fabs(dv) < 1e-12) { // converged: the step is inside any bracket
			v -= dv;
			// f(u - v) at the new v, to first order in the last step (its second order is under
			// the double's resolution): saves a tanh a solve
			fNew = 2 * kVt * th + (1 - th * th) * dv;
			ok = true;
			break;
		}
		if (g > 0)
			hi = v;
		else
			lo = v;
		double next = v - dv;
		if (!(next > lo && next < hi))
			next = 0.5 * (lo + hi);
		v = next;
		if (hi - lo < 1e-12) {
			fNew = 2 * kVt * std::tanh((u - v) / (2 * kVt));
			ok = true;
			break;
		}
	}
	if (!ok) {
		++unconverged;
		fNew = 2 * kVt * std::tanh((u - v) / (2 * kVt));
	}
	m_v[size_t(i)] = v;
	m_f[size_t(i)] = fNew;
	return v;
}

double Ssm2044::process(double in)
{
	// the Q feedback from the last stage, a sample late (it is zero in use: the Q pin floats)
	double u = in * kPad - m_k * m_v[3];
	for (int i = 0; i < 4; ++i)
		u = stage(i, u);
	// the output current into the 15k || 470 pF transimpedance stage, coupled by 10 µF into
	// 3.3k: unity overall gain assumed (the chip's output scale isn't documented)
	const double y = u / kPad;
	// 4.8 Hz high-pass (10 µF, 3.3k), trapezoidal
	const double ahp = 1.0 / (1.0 + m_t * 0.5 / (3.3e3 * 10e-6));
	const double hp = ahp * (m_hp + y - m_hpIn);
	m_hp = hp;
	m_hpIn = y;
	// 22.6 kHz low-pass (15k, 470 pF), trapezoidal
	const double wl = m_t / (15e3 * 470e-12);
	const double lp = (m_lp * (1 - 0.5 * wl) + 0.5 * wl * (hp + m_in)) / (1 + 0.5 * wl);
	m_in = hp;
	m_lp = lp;
	return lp;
}

// ---------------------------------------------------------------------------- the fixed filters

double Analog::Lowpass5::process(double x)
{
	const double y = b[0] * x + z[0];
	for (int i = 0; i < 4; ++i)
		z[size_t(i)] = b[size_t(i + 1)] * x - a[size_t(i + 1)] * y + z[size_t(i + 1)];
	z[4] = b[5] * x - a[5] * y;
	return y;
}

// Stage 1: in -Ra- A (C1 4700p to ground) -Rb- B (C2 0.01µ to the output) -Rc- C (C3 1000p to
// ground), follower out = C. Stage 2: -Rd- D (C4 0.01µ to the output) -Re- E (C5 1000p to
// ground), follower. analog.md 3.2. The analog transfer function, then the bilinear transform.
// `ceramic` scales the ceramic caps, C2-C5 (C1 is plastic).
Analog::Lowpass5 Analog::fixedFilter(double ra, double rb, double rc, double rd, double re, double ceramic, double rate)
{
	const double c1 = 4700e-12, c2 = 0.01e-6 * ceramic, c3 = 1000e-12 * ceramic, c4 = 0.01e-6 * ceramic, c5 = 1000e-12 * ceramic;
	// stage 1 solved backwards from V_C = 1
	const Poly one{1.0};
	const Poly vb{1.0, rc * c3};
	const Poly vbm1 = add(vb, scale(one, -1.0));
	const Poly va = add(vb, scale(add(mul({0.0, c2}, vbm1), scale(vbm1, 1.0 / rc)), rb));
	const Poly vin = add(va, scale(add(mul({0.0, c1}, va), scale(add(va, scale(vb, -1.0)), 1.0 / rb)), ra));
	const Poly d2{1.0, c5 * (rd + re), rd * re * c4 * c5};
	const Poly den = mul(vin, d2); // H(s) = 1 / den(s), degree 5
	const double k = 2.0 * rate;
	// den(s) (1 + z^-1)^5 with s = k (1 - z^-1) / (1 + z^-1)
	std::array<double, 6> a{}, b{};
	for (size_t p = 0; p < den.size(); ++p) {
		// (1 - z)^p (1 + z)^(5 - p), coefficients in z^-1
		Poly t{1.0};
		for (size_t i = 0; i < p; ++i)
			t = mul(t, {1.0, -1.0});
		for (size_t i = p; i < 5; ++i)
			t = mul(t, {1.0, 1.0});
		const double kp = den[p] * std::pow(k, double(p));
		for (size_t i = 0; i < 6; ++i)
			a[i] += kp * t[i];
	}
	Poly n{1.0};
	for (int i = 0; i < 5; ++i)
		n = mul(n, {1.0, 1.0});
	Lowpass5 f;
	for (size_t i = 0; i < 6; ++i) {
		f.b[i] = n[i] / a[0];
		f.a[i] = a[i] / a[0];
	}
	(void)b;
	return f;
}

// ---------------------------------------------------------------------------- the path

Analog::Analog()
{
	for (auto &s : m_ssm)
		s.setRate(kAnalogRate);
	setCalibration(Calibration{});
	reset();
}

// The trim procedure (service manual, RT5/RT6): TP12 shorted to TP13 feeds the Q pin from +15 V
// through R111 4.7k (the pin's input sits near 0.7 V behind about 900 ohm), and the filter, its GAIN
// line high, oscillates; RT5/RT6 set that to 1.3 kHz. The frequency of the oscillation, on the
// model, for a rest pole of `pole` Hz.
double Analog::trimOscillation(double pole)
{
	Ssm2044 f;
	f.setRate(kAnalogRate);
	f.restPoleHz = pole;
	f.restFreqVolts = kFreqPerVc * kVcRest;
	f.reset();
	f.setQCurrent(kTrimQCurrent);
	f.setFreqVolts(kFreqPerVc * kVcRest);
	const int n = int(0.2 * kAnalogRate);
	double prev = 0, first = -1, last = -1;
	int crossings = 0;
	for (int i = 0; i < n; ++i) {
		const double y = f.process(i == 0 ? 1.0 : 0.0);
		if (i > n / 2 && prev < 0 && y >= 0) {
			const double t = (i - 1) + prev / (prev - y);
			if (first < 0)
				first = t;
			last = t;
			++crossings;
		}
		prev = y;
	}
	return crossings > 1 ? (crossings - 1) * kAnalogRate / (last - first) : 0.0;
}

void Analog::setCalibration(const Calibration &c)
{
	m_cal = c;
	m_settle = 1.0 - std::exp(-kWindow / (c.ronOhms * kHold));
	// analog.md 3.2: Ra, Rb, Rc, Rd, Re for ch3-ch6
	m_fixed[0] = fixedFilter(7.5e3, 3.6e3, 6.2e3, 6.2e3, 6.2e3, c.ceramicScale, kAnalogRate * kFixedSteps);
	m_fixed[1] = fixedFilter(6.2e3, 3.0e3, 5.1e3, 5.1e3, 5.1e3, c.ceramicScale, kAnalogRate * kFixedSteps);
	m_fixed[2] = fixedFilter(5.1e3, 2.4e3, 4.3e3, 4.3e3, 4.3e3, c.ceramicScale, kAnalogRate * kFixedSteps);
	m_fixed[3] = fixedFilter(4.3e3, 2.2e3, 3.9e3, 3.9e3, 3.9e3, c.ceramicScale, kAnalogRate * kFixedSteps);
	// the rest pole that makes the trim procedure's oscillation c.oscTrimHz (it rises with the
	// pole), found by bisection; the same for every instance with this calibration
	// (the default, 1.3 kHz, gives 1555.9 Hz: kept here, so an instance doesn't run the bisection;
	// tools/service/check.py runs the procedure on it)
	static double cachedTrim = 1300.0, cachedPole = 1555.9;
	if (cachedTrim != c.oscTrimHz) {
		double lo = 100, hi = 20000;
		for (int i = 0; i < 40; ++i) {
			const double mid = std::sqrt(lo * hi);
			(trimOscillation(mid) > c.oscTrimHz ? hi : lo) = mid;
		}
		cachedTrim = c.oscTrimHz;
		cachedPole = std::sqrt(lo * hi);
	}
	for (auto &s : m_ssm) {
		s.restPoleHz = cachedPole;
		s.restFreqVolts = kFreqPerVc * kVcRest;
	}
}

void Analog::reset()
{
	m_hold.fill(0);
	m_pending.fill(0);
	m_pending7 = false;
	m_vc.fill(kVcRest);
	for (auto &s : m_ssm)
		s.reset();
	for (auto &f : m_fixed)
		f.reset();
	m_chOut.fill(0);
}

double Analog::fixedFilterDb(int ch, double hz) const
{
	const auto &f = m_fixed[size_t(ch - 2)];
	const std::complex<double> z1 = std::polar(1.0, -2 * kPi * hz / (kAnalogRate * kFixedSteps)); // z^-1
	std::complex<double> num = 0, den = 0, zk = 1;
	for (size_t k = 0; k < 6; ++k) {
		num += f.b[k] * zk;
		den += f.a[k] * zk;
		zk *= z1;
	}
	return 20 * std::log10(std::abs(num / den));
}

void Analog::quiesce()
{
	const auto vc = m_vc;
	reset();
	m_vc = vc;
}

void Analog::idleFrame(uint8_t latch88)
{
	static const double kLowFrame = 1.0 - std::exp(-(1.0 / kFrameRate) / kTauLow), kHighFrame = 1.0 - std::exp(-(1.0 / kFrameRate) / kTauHigh);
	const bool low[2] = {!(latch88 & 0x20), !(latch88 & 0x10)};
	for (int n = 0; n < 2; ++n) {
		auto &vc = m_vc[size_t(n)];
		const double k = low[n] ? kLowFrame : kHighFrame;
		vc += ((low[n] ? kVcLow : kVcRest) - vc) * k;
	}
}

bool Analog::settled() const
{
	for (double h : m_hold)
		if (h != 0.0)
			return false;
	for (double o : m_chOut)
		if (std::fabs(o) > 1e-9)
			return false;
	return true;
}

double Analog::mixFeedbackOhms() const { return 10e3 * audioTaper(mixPot); }

void Analog::runFrame(const FrameOut &f, uint8_t latch88, float *mix, float *const *out, float *metronome)
{
	const double rfb = mixFeedbackOhms();
	const double rMet = 10e3 * audioTaper(metronomePot);
	const double vMet = (latch88 & 0x80) ? kMetronomeVolts : 0.0;
	// the metronome into the mix: MET -100k- pot (rMet to ground, the rest above) -wiper- 4.7k
	const double vth = vMet * rMet / (100e3 + 10e3);
	const double rth = rMet * (100e3 + 10e3 - rMet) / (100e3 + 10e3);
	const double iMet = vth / (rth + 4.7e3);
	// the control capacitors: GAIN1 (bit 5) keys ch1's, GAIN2 (bit 4) ch2's; a low line
	// discharges, a high one lets +15 V recharge
	const bool low[2] = {!(latch88 & 0x20), !(latch88 & 0x10)};
	static const double kLow = 1.0 - std::exp(-(1.0 / kAnalogRate) / kTauLow), kHigh = 1.0 - std::exp(-(1.0 / kAnalogRate) / kTauHigh);
	for (int k = 0; k < kSlots; ++k) {
		// the 4051 refreshes channel c's hold in slot c + 1 (uc.md 4.5); ch8's lands in the
		// next frame's slot 0
		if (k == 0 && m_pending7) {
			m_hold[7] += (m_pending[7] - m_hold[7]) * m_settle;
			if (std::fabs(m_hold[7]) < 1e-15)
				m_hold[7] = 0;
			m_pending7 = false;
		}
		if (k >= 1) {
			const int c = k - 1;
			const double v = (10.0 * f.sample[size_t(c)] / 4096.0 - 5.0) * f.level[size_t(c)] / 256.0;
			m_hold[size_t(c)] += (v - m_hold[size_t(c)]) * m_settle;
			if (std::fabs(m_hold[size_t(c)]) < 1e-15)
				m_hold[size_t(c)] = 0;
		}
		if (k == kSlots - 1) {
			m_pending[7] = (10.0 * f.sample[7] / 4096.0 - 5.0) * f.level[7] / 256.0;
			m_pending7 = true;
		}
		for (int n = 0; n < 2; ++n) {
			auto &vc = m_vc[size_t(n)];
			vc += ((low[n] ? kVcLow : kVcRest) - vc) * (low[n] ? kLow : kHigh);
			auto &ssm = m_ssm[size_t(n)];
			ssm.setFreqVolts(kFreqPerVc * vc);
			// a silent channel whose filter has rung out to exact zeros: the step would give 0
			m_chOut[size_t(n)] = m_hold[size_t(n)] == 0 && ssm.idle() ? 0.0 : ssm.process(m_hold[size_t(n)]);
		}
		// the fixed filters take kFixedSteps steps a slot (the hold is constant through it): the
		// trapezoidal rule's warping at 20 kHz is then 0.1 dB, where at one step it was 1.3 dB
		for (int c = 2; c < 6; ++c) {
			auto &flt = m_fixed[size_t(c - 2)];
			if (m_hold[size_t(c)] == 0 && flt.idle()) { // the same: zeros in, zeros out
				m_chOut[size_t(c)] = 0;
				continue;
			}
			double y = 0;
			for (int st = 0; st < kFixedSteps; ++st)
				y = flt.process(m_hold[size_t(c)]);
			m_chOut[size_t(c)] = y;
		}
		m_chOut[6] = m_hold[6];
		m_chOut[7] = m_hold[7];
		double sum = 0;
		for (int c = 0; c < 8; ++c) {
			if (!plugged[size_t(c)])
				sum += m_chOut[size_t(c)] / 23e3;
			if (out != nullptr && out[c] != nullptr)
				out[c][k] = float(m_chOut[size_t(c)] / kOutVoltsFullScale);
		}
		const double vmix = std::clamp(-rfb * (sum + iMet), -13.5, 13.5);
		mix[k] = float(vmix / kOutVoltsFullScale);
		if (metronome != nullptr)
			metronome[k] = float(vMet / kOutVoltsFullScale);
	}
}

// ---------------------------------------------------------------------------- decimator

namespace {
double besselI0(double x)
{
	double sum = 1, term = 1;
	for (int k = 1; k < 50; ++k) {
		term *= (x / (2 * k)) * (x / (2 * k));
		sum += term;
		if (term < 1e-16 * sum)
			break;
	}
	return sum;
}
} // namespace

Decimator::Decimator(double inRate, double outRate) : m_ratio(inRate / outRate)
{
	constexpr int kZeroCrossings = 32; // each side, at the output rate
	constexpr double kBeta = 9.0;
	const double cutoff = 0.5 * outRate * 0.94; // Hz
	m_half = int(std::ceil(kZeroCrossings * std::max(1.0, m_ratio)));
	const double fc = 2.0 * cutoff / inRate; // normalised to the input rate
	m_table.assign(size_t((m_phases + 1) * 2 * m_half), 0.0f);
	const double i0b = besselI0(kBeta);
	for (int p = 0; p <= m_phases; ++p) {
		const double frac = double(p) / m_phases;
		double sum = 0;
		std::vector<double> row(size_t(2 * m_half));
		for (int j = 0; j < 2 * m_half; ++j) {
			const double t = (j - m_half + 1) - frac;
			const double x = fc * t;
			const double s = std::fabs(x) < 1e-12 ? fc : std::sin(kPi * x) / (kPi * t);
			const double r = t / (m_half + 0.5);
			const double w = std::fabs(r) >= 1 ? 0.0 : besselI0(kBeta * std::sqrt(1 - r * r)) / i0b;
			row[size_t(j)] = s * w;
			sum += s * w;
		}
		for (int j = 0; j < 2 * m_half; ++j)
			m_table[size_t(p * 2 * m_half + j)] = float(row[size_t(j)] / sum);
	}
	reset();
}

void Decimator::reset()
{
	m_hist.assign(size_t(4 * m_half + 4), 0.0f);
	m_w = 0;
	m_count = 0;
	m_pos = 0;
	m_zeros = 0;
}

int Decimator::process(const float *in, int n, float *out, int maxOut)
{
	const int len = 2 * m_half + 2;
	int produced = 0;
	// the ring all zeros and zeros coming: the same zeros out, without touching it
	if (m_zeros > 2 * m_half + 1 && std::all_of(in, in + n, [](float v) { return v == 0.0f; })) {
		m_w = (m_w + n) % len;
		m_count += n;
		m_zeros = std::min<decltype(m_zeros)>(m_zeros + n, 1 << 30);
		while (m_pos + m_half < double(m_count) && produced < maxOut) {
			out[produced++] = 0.0f;
			m_pos += m_ratio;
		}
		return produced;
	}
	for (int i = 0; i < n; ++i) {
		m_hist[size_t(m_w)] = in[i];
		m_hist[size_t(m_w + len)] = in[i];
		if (++m_w == len)
			m_w = 0;
		++m_count;
		m_zeros = in[i] == 0.0f ? std::min<decltype(m_zeros)>(m_zeros + 1, 1 << 30) : 0;
		// output k sits at input position m_pos; it needs samples up to floor(m_pos) + m_half
		while (m_pos + m_half < double(m_count) && produced < maxOut) {
			if (m_zeros > 2 * m_half + 1) {
				out[produced++] = 0.0f;
				m_pos += m_ratio;
				continue;
			}
			const double base = std::floor(m_pos);
			const double frac = m_pos - base;
			const int64_t s0 = int64_t(base) - m_half + 1; // the first tap's sample number
			// sample number s sits at ring index (s mod len); count - 1 is at m_w - 1
			const int64_t back = (m_count - 1) - s0;        // how far s0 is behind the newest
			int idx = int(((m_w - 1 - back) % len + len) % len);
			const float *x = &m_hist[size_t(idx)];
			const double fp = frac * m_phases;
			const int p = int(fp);
			const float mu = float(fp - p);
			const float *h0 = &m_table[size_t(p * 2 * m_half)];
			const float *h1 = h0 + 2 * m_half;
			// eight partial sums, so the compiler can vectorise the two dot products
			float a0[8] = {}, a1[8] = {};
			const int taps = 2 * m_half, full = taps & ~7;
			for (int j = 0; j < full; j += 8)
				for (int k = 0; k < 8; ++k) {
					a0[k] += x[j + k] * h0[j + k];
					a1[k] += x[j + k] * h1[j + k];
				}
			float acc0 = 0, acc1 = 0;
			for (int j = full; j < taps; ++j) {
				acc0 += x[j] * h0[j];
				acc1 += x[j] * h1[j];
			}
			for (int k = 0; k < 8; ++k) {
				acc0 += a0[k];
				acc1 += a1[k];
			}
			out[produced++] = acc0 + mu * (acc1 - acc0);
			m_pos += m_ratio;
		}
	}
	return produced;
}

} // namespace sp12
