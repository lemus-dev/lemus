#include "analog.h"
#include "board.h"

#include <algorithm>
#include <cmath>

namespace drumulator {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kH = 1.0 / kSlotHz;

// The fixed filters' parts, schematic p.12 (Rev 2), by channel.
constexpr FixedFilterParts kClaveCowbell{15e3, 4700e-12, 16e3, 16e3, 0.01e-6, 330e-12, 20e3, 20e3, 0.01e-6, 82e-12};  // CNL2: R47 C37, R51 R55 C41 C45, R59 R63 C49 C53
constexpr FixedFilterParts kClaps{10e3, 4700e-12, 11e3, 11e3, 0.01e-6, 330e-12, 13e3, 13e3, 0.01e-6, 82e-12};         // CNL3: R49 C39, R53 R57 C43 C47, R61 R65 C51 C55
constexpr FixedFilterParts kSnareRim{9.1e3, 4700e-12, 10e3, 10e3, 0.01e-6, 330e-12, 13e3, 13e3, 0.01e-6, 82e-12};     // CNL6: R48 C38, R52 R56 C42 C46, R60 R64 C50 C54
constexpr FixedFilterParts kBass{22e3, 4700e-12, 24e3, 24e3, 0.01e-6, 330e-12, 3.0e3, 3.0e3, 0.1e-6, 820e-12};        // CNL7: R50 C40, R54 R58 C44 C48, R62 R66 C52 C56
constexpr int kFixedChannel[4] = {2, 3, 6, 7};

// The tom filters (schematic p.13; lo tom 16A, mid/hi tom 14A, the same parts).
constexpr double kR25 = 100, kC9 = 10e-6, kR30 = 30e3, kR29 = 15e3, kR28 = 390, kR31 = 39e3, kR32 = 330e3;
constexpr double kAtten = 200.0 / (33e3 + 200.0);     // R43 33k into R42 200
constexpr double kPoleRatio = 0.01e-6 / 820e-12;      // C17 (C4) 820 pF against C16, C18, C19 0.01 uF
constexpr double kDecadeVolts = 0.0595;               // SSM2044: 60 mV a decade (data sheet: 1000:1 for 180 mV)
constexpr double kVt2 = 2 * 0.02585;                  // its input pair's linear range [chosen, waits on data]
constexpr double kIvPole = 1.0 / (2 * kPi * 15e3 * 470e-12); // R37 15k || C5 470 pF
constexpr double kTtlLow = 0.2, kDiode = 0.6;
constexpr double kClickVolts = 3.4;                   // a 74LS32's high output

double rp()
{
	return 1.0 / (1 / kR28 + 1 / kR29 + 1 / kR31 + 1 / kR32);
}

double pinVolts(double ve, double trimWiper)
{
	return rp() * (ve / kR29 - 15.0 / kR31 + trimWiper / kR32);
}

// The cutoff of the three equal poles for the chip's control voltage. The chip's own scale is unit
// spread, trimmed out: at the reference voltage (the rest node, 5 V, with the trimmer's wiper at 0 V)
// it sits where the SM's procedure leaves it, so its 1.2 kHz oscillation needs the wiper at 0 V.
double oscillationRatio()
{
	// with Q up, the four poles oscillate where their phases add to 180 degrees
	double lo = 1, hi = 3;
	for (int i = 0; i < 60; ++i) {
		const double x = 0.5 * (lo + hi);
		const double ph = 3 * std::atan(x) + std::atan(x / kPoleRatio);
		(ph > kPi ? hi : lo) = x;
	}
	return 0.5 * (lo + hi);
}

// The transient node at rest (FILT high, settled): R30 from +15 V against R29 into pin 13's network.
double restNode(double trimWiper)
{
	const double a = 1 / kR30 + 1 / kR29 - rp() / (kR29 * kR29);
	return (15.0 / kR30 + rp() * (-15.0 / kR31 + trimWiper / kR32) / kR29) / a;
}

const double kRestPin = pinVolts(restNode(0.0), 0.0);

// The loop gain the four poles need to oscillate (1 / |H| where their phases add to 180 degrees),
// times the jumpered Q current over the 500 uA the data sheet gives for oscillation.
double oscillationGain()
{
	const double x = oscillationRatio();
	return std::pow(1 + x * x, 1.5) * std::sqrt(1 + (x / kPoleRatio) * (x / kPoleRatio));
}
const double kQGain = oscillationGain() * ((15.0 - 0.5) / (4.7e3 + 900.0)) / 500e-6;
const double kRefCutoff = 1200.0 / oscillationRatio();

double cutoffFor(double vp)
{
	return kRefCutoff * std::pow(10.0, -(vp - kRestPin) / kDecadeVolts);
}

double tptG(double fc)
{
	return std::tan(kPi * std::min(fc, 0.45 * kSlotHz) * kH);
}

double clipRail(double v)
{
	const double a = std::fabs(v);
	if (a < Analog::kRail - 1.5)
		return v;
	const double s = Analog::kRail - 1.5 + 1.5 * std::tanh((a - (Analog::kRail - 1.5)) / 1.5);
	return v < 0 ? -s : s;
}

StateSpace<5> makeFixedFilter(const FixedFilterParts &p, double h = kH)
{
	// states: Ca, C1 (from the first stage's middle node to its output), C2 (the first stage's
	// output), C3, C4 (the same for the second stage)
	std::array<double, 25> A{};
	auto a = [&](int i, int j) -> double & { return A[size_t(i * 5 + j)]; };
	a(0, 0) = -1 / (p.ra * p.ca) - 1 / (p.r1 * p.ca);
	a(0, 1) = 1 / (p.r1 * p.ca);
	a(0, 2) = 1 / (p.r1 * p.ca);
	a(1, 0) = 1 / (p.r1 * p.c1);
	a(1, 1) = -1 / (p.r1 * p.c1) - 1 / (p.r2 * p.c1);
	a(1, 2) = -1 / (p.r1 * p.c1);
	a(2, 1) = 1 / (p.r2 * p.c2);
	a(3, 2) = 1 / (p.r3 * p.c3);
	a(3, 3) = -1 / (p.r3 * p.c3) - 1 / (p.r4 * p.c3);
	a(3, 4) = -1 / (p.r3 * p.c3);
	a(4, 3) = 1 / (p.r4 * p.c4);
	const std::array<double, 5> B{1 / (p.ra * p.ca), 0, 0, 0, 0};
	const std::array<double, 5> C{0, 0, 0, 0, 1};
	StateSpace<5> s;
	s.set(A, B, C, kH);
	return s;
}

} // namespace

template <int N>
void StateSpace<N>::set(const std::array<double, N * N> &A, const std::array<double, N> &B, const std::array<double, N> &C, double h)
{
	// exp of the augmented matrix [[A h, B h], [0, 0]]: its top rows are [phi, gamma]. Scaling and
	// squaring, then a Taylor series.
	constexpr int M = N + 1;
	std::array<double, M * M> m{};
	for (int i = 0; i < N; ++i) {
		for (int j = 0; j < N; ++j)
			m[size_t(i * M + j)] = A[size_t(i * N + j)] * h;
		m[size_t(i * M + N)] = B[size_t(i)] * h;
	}
	double norm = 0;
	for (double v : m)
		norm = std::max(norm, std::fabs(v));
	int squarings = 0;
	while (norm * M > 0.25) {
		norm *= 0.5;
		++squarings;
	}
	const double scale = std::ldexp(1.0, -squarings);
	for (double &v : m)
		v *= scale;
	auto mul = [&](const std::array<double, M * M> &x, const std::array<double, M * M> &y) {
		std::array<double, M * M> r{};
		for (int i = 0; i < M; ++i)
			for (int k = 0; k < M; ++k)
				for (int j = 0; j < M; ++j)
					r[size_t(i * M + j)] += x[size_t(i * M + k)] * y[size_t(k * M + j)];
		return r;
	};
	std::array<double, M * M> e{}, term{};
	for (int i = 0; i < M; ++i)
		e[size_t(i * M + i)] = term[size_t(i * M + i)] = 1;
	for (int k = 1; k <= 18; ++k) {
		term = mul(term, m);
		for (int i = 0; i < M * M; ++i) {
			term[size_t(i)] /= k;
			e[size_t(i)] += term[size_t(i)];
		}
	}
	for (int s = 0; s < squarings; ++s)
		e = mul(e, e);
	for (int i = 0; i < N; ++i) {
		for (int j = 0; j < N; ++j)
			a[size_t(i * N + j)] = e[size_t(i * M + j)];
		b[size_t(i)] = e[size_t(i * M + N)];
	}
	c = C;
	reset();
}

const FixedFilterParts &Analog::fixedParts(int k)
{
	static const FixedFilterParts parts[4] = {kClaveCowbell, kClaps, kSnareRim, kBass};
	return parts[k & 3];
}

double audioTaper(double p)
{
	p = std::clamp(p, 0.0, 1.0);
	return (std::pow(81.0, p) - 1.0) / 80.0;
}

StateSpace<5> Analog::fixedFilterAt(int k, double h)
{
	return makeFixedFilter(fixedParts(k), h);
}

double Analog::clickPathR() const
{
	const double tap = audioTaper(m_clickPos);
	return 10e3 + 10e3 * tap * (1 - tap);
}

double Analog::oscillationHz(double trim)
{
	// the SM's procedure (p.18): the test point jumpered, FILT high, nothing playing; the frequency
	// from the zero crossings of the last 100 ms of 200
	Tom t;
	t.ve = restNode(-15.0 + 30.0 * trim);
	t.jumper = true;
	t.s[0] = 1e-6;
	const int n = int(0.2 * kSlotHz);
	int crossings = 0;
	double prev = 0, first = -1, lastCross = 0;
	for (int i = 0; i < n; ++i) {
		const double y = tomStep(t, 0.0, true, trim);
		if (i > n / 2 && prev < 0 && y >= 0) {
			const double at = i - y / (y - prev); // interpolated
			if (first < 0)
				first = at;
			else
				++crossings;
			lastCross = at;
		}
		prev = y;
	}
	return crossings > 0 ? crossings * kSlotHz / (lastCross - first) : 0;
}

double Analog::trimForOscillation(double hz)
{
	// the trimmer turned until it reads hz, as the technician does (bisection: higher wiper, lower)
	double lo = 0.0, hi = 1.0;
	for (int i = 0; i < 30; ++i) {
		const double mid = 0.5 * (lo + hi);
		(oscillationHz(mid) > hz ? lo : hi) = mid;
	}
	return 0.5 * (lo + hi);
}

double Analog::tomTrimForOscillation(double hz)
{
	// the wiper that moves the rest cutoff from the reference to hz's
	const double dv = -kDecadeVolts * std::log10(hz / 1200.0); // at pin 13
	const double wiper = dv / (rp() / kR32);
	return std::clamp((wiper + 15.0) / 30.0, 0.0, 1.0);
}

Analog::Analog()
{
	m_fixed[0] = makeFixedFilter(kClaveCowbell);
	m_fixed[1] = makeFixedFilter(kClaps);
	m_fixed[2] = makeFixedFilter(kSnareRim);
	m_fixed[3] = makeFixedFilter(kBass);
	static const double factory = trimForOscillation(1200.0); // the SM's trim, done once
	m_trim = {factory, factory};
	reset();
	updateMixer();
}

void Analog::reset()
{
	for (auto &f : m_fixed)
		f.reset();
	for (int k = 0; k < 2; ++k) {
		m_tom[size_t(k)] = Tom{};
		m_tom[size_t(k)].ve = restNode(-15.0 + 30.0 * m_trim[size_t(k)]); // at rest
		m_tom[size_t(k)].fc = cutoffFor(pinVolts(m_tom[size_t(k)].ve, -15.0 + 30.0 * m_trim[size_t(k)]));
	}
	m_cnl.fill(0);
	m_jack.fill(0);
	m_mixState = 0;
	m_prevOut.fill(0);
	m_moving = 0;
}

void Analog::setTomTrim(int tom, double wiper)
{
	m_trim[size_t(tom & 1)] = std::clamp(wiper, 0.0, 1.0);
}

void Analog::updateMixer()
{
	m_mixR = 10e3 * audioTaper(m_mixPos);
	const double fc = m_mixR > 1 ? 1.0 / (2 * kPi * m_mixR * 680e-12) : 0.45 * kSlotHz;
	const double g = tptG(fc);
	m_mixA = g / (1 + g);
}

double Analog::tomStep(Tom &t, double in, bool filtHigh, double trim)
{
	// the AR transient (SM p.15): FILT low pulls the node down through R25 and the diode; high,
	// it charges back through R30 against R29's pull into pin 13's network
	const double wiper = -15.0 + 30.0 * trim;
	t.vp = pinVolts(t.ve, wiper);
	double i = (15.0 - t.ve) / kR30 - (t.ve - t.vp) / kR29;
	double gDis = 0;
	if (!filtHigh && t.ve > kTtlLow + kDiode)
		gDis = 1.0 / kR25;
	// semi-implicit in the discharge path (its 1 ms time constant against a 6 us step is stiff enough)
	t.ve = (t.ve + kH / kC9 * (i + gDis * (kTtlLow + kDiode))) / (1 + kH / kC9 * gDis);
	if (t.vp != t.cachedVp) { // the coefficients only when pin 13 has moved
		t.cachedVp = t.vp;
		t.fc = cutoffFor(t.vp);
		t.g = tptG(t.fc);
		t.g4 = tptG(t.fc * kPoleRatio);
	}
	// nothing in and nothing held: the chip and the I/V stage put out exactly zero
	if (in == 0.0 && !t.jumper && t.out == 0.0 && t.s[0] == 0.0 && t.s[1] == 0.0 && t.s[2] == 0.0 && t.s[3] == 0.0)
		return 0.0;

	// SSM2044: the Q current's feedback (only with the test point jumpered: R33 4.7k from +15 V
	// into pin 2's 900 ohm, above its 0.5 V threshold), the input pair (tanh), three poles at fc and
	// the fourth (820 pF) above. The feedback takes the last step's output.
	double x = in * kAtten;
	if (t.jumper)
		x -= kQGain * t.s4;
	x = kVt2 * std::tanh(x / kVt2);
	const double g = t.g, g4 = t.g4;
	for (int k = 0; k < 4; ++k) {
		const double gk = k == 3 ? g4 : g;
		const double v = (x - t.s[size_t(k)]) * gk / (1 + gk);
		const double y = v + t.s[size_t(k)];
		t.s[size_t(k)] = y + v;
		x = y;
	}
	t.s4 = x;
	// the I/V converter: overall unity against the channel [chosen], inverted, R37 || C5's pole
	const double target = -x / kAtten;
	const double gi = tptG(kIvPole);
	const double v = (target - t.out) * gi / (1 + gi);
	t.out += 2 * v;
	return clipRail(t.out - v);
}

double Analog::step(int ch, float hold, bool filt0, bool filt1, bool click)
{
	// MUXIN: the main DAC's +-5 V through the level DAC's inverting stage 6C, held for this channel
	m_cnl[size_t(ch & 7)] = -kDacVolts * double(hold);

	for (int k = 0; k < 4; ++k) {
		auto &f = m_fixed[size_t(k)];
		const double in = m_cnl[size_t(kFixedChannel[k])];
		// nothing in and nothing held: exactly zero out, without the step
		m_jack[size_t(kFixedChannel[k])] = in == 0.0 && f.x[0] == 0.0 && f.x[1] == 0.0 && f.x[2] == 0.0 && f.x[3] == 0.0 && f.x[4] == 0.0 ? 0.0 : f.step(in);
	}
	m_jack[4] = m_cnl[4]; // ride, unfiltered
	m_jack[5] = m_cnl[5]; // hi-hat, unfiltered
	m_jack[0] = tomStep(m_tom[0], m_cnl[0], filt0, m_trim[0]);
	m_jack[1] = tomStep(m_tom[1], m_cnl[1], filt1, m_trim[1]);
	const double clickV = click ? kClickVolts : 0.0;
	m_jack[8] = clickV;

	// the mixer 12A: 8 x 10k (12B) and the metronome through RT1 and R3 into RT2 || C2
	double sum = 0;
	for (int i = 0; i < 8; ++i)
		sum += m_jack[size_t(i)] / 10e3;
	const double clickTap = audioTaper(m_clickPos);
	const double rth = 10e3 * clickTap * (1 - clickTap);
	sum += clickV * clickTap / (10e3 + rth);
	const double target = -m_mixR * sum;
	const double v = (target - m_mixState) * m_mixA;
	const double y = v + m_mixState;
	m_mixState = y + v;
	const double out = clipRail(y);
	double moving = std::fabs(out - m_prevOut[9]);
	m_prevOut[9] = out;
	for (int k = 0; k < 9; ++k) {
		moving = std::max(moving, std::fabs(m_jack[size_t(k)] - m_prevOut[size_t(k)]));
		m_prevOut[size_t(k)] = m_jack[size_t(k)];
	}
	m_moving = moving;
	return out;
}

bool Analog::settledNodes() const
{
	for (int k = 0; k < 2; ++k)
		if (std::fabs(m_tom[size_t(k)].ve - restNode(-15.0 + 30.0 * m_trim[size_t(k)])) > 1e-4)
			return false;
	return true;
}

bool Analog::settled(double eps) const
{
	for (const auto &f : m_fixed)
		if (!f.settled(eps))
			return false;
	for (int k = 0; k < 2; ++k) {
		const auto &t = m_tom[size_t(k)];
		if (std::fabs(t.out) > eps || std::fabs(t.ve - restNode(-15.0 + 30.0 * m_trim[size_t(k)])) > 1e-4)
			return false;
		for (double s : t.s)
			if (std::fabs(s) > eps * kAtten)
				return false;
	}
	for (double c : m_cnl)
		if (std::fabs(c) > eps)
			return false;
	return std::fabs(m_mixState) <= eps;
}

template struct StateSpace<5>;

} // namespace drumulator
