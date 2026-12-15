#include "unit.h"

#include "la2a/netlists.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace la2a {

namespace {
constexpr double kT2Ratio = 5;   // UTC A-24: 5800:1160 turns (research.md)
constexpr double kRawB = 341;    // C7A's mean, for 275 V at C7B at rest (la2a.cir's vraw)
// Full-wave 60 Hz into C7A (40 uF) at the unit's 14 mA: I / (2 f C) = 2.9 V peak to peak at 120 Hz,
// charging in about a millisecond at each peak and falling evenly between.
constexpr double kRippleHz = 120, kRipplePp = 2.92, kChargeShare = 0.12;
constexpr double kBoltzmannT = 1.380649e-23 * 300; // the resistors at about 27 C
constexpr double kEinDensity = 18e-9; // 12AX7A: 1.8 uV rms over 25 Hz-10 kHz (RCA, GE)
constexpr int kArOrder = 16;
// The heaters: the cathodes' temperature moves toward working (warming) or room (cooling)
// exponentially. Oxide cathodes work at about 1050 K with a work function of about 1 eV; their
// emission goes as Richardson's T^2 exp(-W/kT), so a tube starts to conduct at about 750 K. At
// 98 % of the way the limit is off (it's then 0.9 of the full emission, 20-300 times what the tubes
// draw).
constexpr double kHeatTau = 7, kCoolTau = 20; // seconds (indirectly heated 12AX7A, 12BH7A, 6AQ5A)
constexpr double kRoomK = 300, kCathodeK = 1050, kWorkK = 11605; // 1 eV / k
constexpr double kWarm = 0.98;
constexpr double kRawUpTau = 0.02; // B+ into C7A through the transformer and rectifier
constexpr int kHeatEvery = 32;     // host samples between emission updates while warming
double emissionAt(double heat)
{
	const double t = kRoomK + heat * (kCathodeK - kRoomK);
	return (t / kCathodeK) * (t / kCathodeK) * std::exp(kWorkK * (1 / kCathodeK - 1 / t));
}
}

namespace {
// The drawing's netlist with node Q split for the stereo link (Unit's linked)
std::string linkedNetlist()
{
	std::string t = netlists::la2a;
	const std::string p3 = "P3 q v4g 0 1meg stereo\n";
	const auto at = t.find(p3);
	if (at == std::string::npos)
		throw std::runtime_error("la2a.cir: R3 (P3) isn't as the stereo link expects");
	t.replace(at, p3.size(),
	          "* linked: R3's top driven by the pair's Q (core/unit.h); R3's load on this unit's Q as 1 MEG\n"
	          "Vqlink qd 0 input qlink\nRqrep q 0 1meg\nP3 qd v4g 0 1meg stereo\n");
	t += "\n.output q q\n";
	return t;
}
}

Unit::Unit(const std::map<std::string, double> &params, bool linked)
	: m_linked(linked)
{
	const auto net = circuit::Netlist::parse(linked ? linkedNetlist() : std::string(netlists::la2a), params);
	m_c.load(net);
	m_c.setName("la2a");
	m_inIn = net.input("in");
	m_inG = net.input("g");
	m_outOut = net.output("out");
	m_outEl = net.output("el");
	m_ctlGain = net.control("gain");
	m_ctlPeak = net.control("peak");
	m_ctlR37 = net.control("r37");
	m_ctlStereo = net.control("stereo");
	m_ctlComp = net.control("comp");
	m_inRaw = net.input("raw");
	m_inNsrc = net.input("nsrc");
	m_inN5 = net.input("n5");
	m_inN6 = net.input("n6");
	m_inN1 = net.input("n1");
	m_inNg1 = net.input("ng1");
	if (linked) {
		m_inQlink = net.input("qlink");
		m_outQ = net.output("q");
		if (m_inQlink < 0 || m_outQ < 0)
			throw std::runtime_error("la2a.cir: the stereo link's split didn't parse");
	}
	if (m_inRaw < 0 || m_inNsrc < 0 || m_inN5 < 0 || m_inN6 < 0 || m_inN1 < 0 || m_inNg1 < 0)
		throw std::runtime_error("la2a.cir: a missing noise or supply input");
	setSeed(0);
	if (m_inIn < 0 || m_inG < 0 || m_outOut < 0 || m_outEl < 0 || m_ctlGain < 0 || m_ctlPeak < 0 || m_ctlR37 < 0 || m_ctlStereo < 0
	    || m_ctlComp < 0)
		throw std::runtime_error("la2a.cir: a missing input, output or control");
}

void Unit::setSeed(uint64_t seed)
{
	// xoshiro256** seeded by splitmix64
	uint64_t z = 0x9e3779b97f4a7c15ULL * (seed + 1);
	for (auto &r : m_rng) {
		z += 0x9e3779b97f4a7c15ULL;
		uint64_t x = z;
		x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
		x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
		r = x ^ (x >> 31);
	}
	m_hasSpare = false;
}

double Unit::gauss()
{
	auto next = [this]() {
		auto rotl = [](uint64_t x, int k) { return (x << k) | (x >> (64 - k)); };
		const uint64_t result = rotl(m_rng[1] * 5, 7) * 9;
		const uint64_t t = m_rng[1] << 17;
		m_rng[2] ^= m_rng[0];
		m_rng[3] ^= m_rng[1];
		m_rng[1] ^= m_rng[2];
		m_rng[0] ^= m_rng[3];
		m_rng[2] ^= t;
		m_rng[3] = rotl(m_rng[3], 45);
		return (double(result >> 11) + 0.5) * (1.0 / 9007199254740992.0);
	};
	// Box-Muller: both of the pair, the second kept for the next call
	if (m_hasSpare) {
		m_hasSpare = false;
		return m_spare;
	}
	const double r = std::sqrt(-2 * std::log(next())), a = 2 * kPi * next();
	m_spare = r * std::sin(a);
	m_hasSpare = true;
	return r * std::cos(a);
}

void Unit::prepare(double hostRate, int oversample)
{
	m_hostRate = hostRate;
	{
		// each source's rms over the circuit's band (white, fs/2): a resistor's current sqrt(4kT/R B),
		// V1a's input noise its density times sqrt(B)
		const double band = hostRate * oversample / 2;
		auto current = [&](double ohms) { return std::sqrt(4 * kBoltzmannT / ohms * band); };
		m_sigNsrc = current(66470); // the source (600 ohm) and T1's primary (64.7 ohm), times 100
		m_sigN5 = current(68e3);
		m_sigN6 = current(68e3);
		m_sigN1 = current(100e3);
		m_sigNg1 = kEinDensity * std::sqrt(band);
	}
	m_recent.assign(size_t(std::max(4096.0, hostRate / 3)), 0.0f);
	m_recentPos = 0;
	// beginSleep's room, so falling asleep in the audio thread doesn't allocate
	m_sleep.v.assign(m_recent.size(), 0.0);
	m_hum.reserve(size_t(std::lround(hostRate / 60)));
	m_ar.reserve(kArOrder);
	m_arHist.reserve(kArOrder);
	m_os.prepare(hostRate, oversample, 20000);
	m_buf.assign(size_t(oversample), 0.0);
	m_c.setRate(hostRate * oversample);
	m_cell.setRate(hostRate * oversample);
	reset();
}

void Unit::setControls(const Controls &c)
{
	if (c == m_controls)
		return;
	m_controls = c;
	applyControls();
}

void Unit::applyControls()
{
	m_c.setControl(m_ctlGain, m_controls.gain);
	m_c.setControl(m_ctlPeak, m_controls.peak);
	m_c.setControl(m_ctlR37, m_controls.r37);
	m_c.setControl(m_ctlStereo, m_controls.stereo);
	m_c.setControl(m_ctlComp, m_controls.compress ? 1.0 : 0.0);
}

void Unit::reset()
{
	m_cell.reset();
	m_heat = 1;
	m_rawUp = 1;
	m_ripplePhase = 0;
	m_inGain = m_inTarget;
	settle();
}

void Unit::settle()
{
	m_os.reset();
	applyHeat();
	applyControls();
	m_c.setInput(m_inIn, 0);
	m_c.setInput(m_inG, m_cell.conductance());
	m_c.setInput(m_inRaw, m_rawUp < 1 ? kRawB * m_rawUp : kRawB);
	if (m_linked) {
		m_q = 0;
		m_c.setInput(m_inQlink, 0);
	}
	for (int i : {m_inNsrc, m_inN5, m_inN6, m_inN1, m_inNg1})
		m_c.setInput(i, 0);
	if (!m_c.solveDc())
		++m_dcFailures;
	m_outDc = m_rawUp < 1 ? 0 : m_c.output(m_outOut);
}

void Unit::beginSample(double x)
{
	const int f = m_os.factor();
	if (m_inGain != m_inTarget)
		m_inGain = std::abs(m_inTarget - m_inGain) < 1e-6 ? m_inTarget : m_inGain + (m_inTarget - m_inGain) * 0.002;
	m_os.up(x * m_inGain * m_vfs, m_buf.data());
	m_dPhase = kRippleHz / (m_hostRate * f);
	if (m_heat < 1 && ++m_heatCount >= kHeatEvery) {
		m_heat += (1 - m_heat) * (1 - std::exp(-kHeatEvery / (kHeatTau * m_hostRate)));
		m_heatCount = 0;
		applyHeat();
	}
	m_rawStep = m_rawUp < 1 ? std::exp(-1 / (kRawUpTau * m_hostRate * f)) : 1;
}

void Unit::stepAt(int k)
{
	m_c.setInput(m_inIn, m_buf[size_t(k)]);
	// the supply's ripple: a fast charge at each peak, an even fall between
	m_ripplePhase += m_dPhase;
	m_ripplePhase -= std::floor(m_ripplePhase);
	const double r = m_ripplePhase < kChargeShare ? m_ripplePhase / kChargeShare : 1 - (m_ripplePhase - kChargeShare) / (1 - kChargeShare);
	const double raw = kRawB + kRipplePp * (r - 0.5);
	if (m_rawUp < 1) {
		m_rawUp = 1 - (1 - m_rawUp) * m_rawStep;
		if (m_rawUp > 1 - 1e-9)
			m_rawUp = 1;
	}
	m_c.setInput(m_inRaw, m_rawUp < 1 ? raw * m_rawUp : raw);
	m_c.setInput(m_inNsrc, m_sigNsrc * gauss());
	m_c.setInput(m_inN5, m_sigN5 * gauss());
	m_c.setInput(m_inN6, m_sigN6 * gauss());
	m_c.setInput(m_inN1, m_sigN1 * gauss());
	m_c.setInput(m_inNg1, m_sigNg1 * gauss());
	static FILE *dump = std::getenv("LA2A_DUMP") ? std::fopen(std::getenv("LA2A_DUMP"), "w") : nullptr;
	if (dump)
		std::fprintf(dump, "%.17g %.17g\n", m_buf[size_t(k)], m_cell.conductance());
	m_c.step();
	m_el = m_c.output(m_outEl);
	m_c.setInput(m_inG, m_cell.step(m_el));
	m_buf[size_t(k)] = (m_c.output(m_outOut) - m_outDc) / kT2Ratio;
	if (m_linked)
		m_q = m_c.output(m_outQ);
}

double Unit::endSample()
{
	const double y = m_os.down(m_buf.data()) / m_vfs;
	m_recent[m_recentPos] = float(y);
	m_recentPos = (m_recentPos + 1) % m_recent.size();
	return y;
}

double Unit::processSample(double x)
{
	beginSample(x);
	const int f = m_os.factor();
	for (int k = 0; k < f; ++k) {
		if (m_linked)
			m_c.setInput(m_inQlink, m_q); // joined to itself
		stepAt(k);
	}
	return endSample();
}

void Unit::processLinked(Unit &a, Unit &b, const float *inA, const float *inB, float *outA, float *outB, int n)
{
	const int f = a.m_os.factor();
	for (int i = 0; i < n; ++i) {
		a.beginSample(inA[i]);
		b.beginSample(inB[i]);
		for (int k = 0; k < f; ++k) {
			const double q = linkedQ(a, b);
			a.m_c.setInput(a.m_inQlink, q);
			b.m_c.setInput(b.m_inQlink, q);
			a.stepAt(k);
			b.stepAt(k);
		}
		outA[i] = float(a.endSample());
		outB[i] = float(b.endSample());
	}
}

void Unit::takeStateFrom(const Unit &o)
{
	m_cell = o.m_cell;
	m_heat = o.m_heat;
	m_rawUp = o.m_rawUp;
	m_ripplePhase = o.m_ripplePhase;
	m_inGain = o.m_inGain;
	std::copy(std::begin(o.m_rng), std::end(o.m_rng), std::begin(m_rng));
	m_spare = o.m_spare;
	m_hasSpare = o.m_hasSpare;
	settle();
}

void Unit::applyHeat()
{
	if (m_heat >= kWarm)
		m_heat = 1;
	m_c.setEmission(m_heat >= 1 ? 1.0 : emissionAt(m_heat));
}

void Unit::powerOff()
{
	m_rawUp = 0;
}

void Unit::cool(int n)
{
	m_heat *= std::exp(-n / (kCoolTau * m_hostRate));
	idle(n);
}

void Unit::setCold()
{
	m_heat = 0;
	m_rawUp = 0;
}

void Unit::powerOn()
{
	// everything at rest with no B+ (the caps discharged while it was off), the cathodes as they
	// are; B+ then rises in processSample
	m_rawUp = 0;
	applyHeat();
	m_os.reset();
	m_c.setInput(m_inIn, 0);
	m_c.setInput(m_inG, m_cell.conductance());
	m_c.setInput(m_inRaw, 0);
	if (m_linked) {
		m_q = 0;
		m_c.setInput(m_inQlink, 0);
	}
	for (int i : {m_inNsrc, m_inN5, m_inN6, m_inN1, m_inNg1})
		m_c.setInput(i, 0);
	if (!m_c.solveDc())
		++m_dcFailures;
	m_outDc = 0; // TB2 through a transformer: nothing at rest
	m_heatCount = 0;
}

void Unit::beginSleep()
{
	// (in the audio thread: no allocation; the vectors were sized in prepare)
	const size_t n = m_recent.size();
	auto x = [&](size_t i) { return double(m_recent[(m_recentPos + i) % n]); }; // the recent output in time order
	// The hum: the average over whole 60 Hz periods (the ripple's 120 Hz and the circuit's own
	// asymmetries), the last sample of x at phase n % period.
	const size_t period = size_t(std::lround(m_hostRate / 60));
	const size_t whole = n / period * period;
	m_hum.assign(period, 0.0);
	if (whole >= period) {
		for (size_t i = n - whole; i < n; ++i)
			m_hum[(i - (n - whole)) % period] += x(i) / double(whole / period);
	}
	m_humPos = 0; // x's last sample was at phase period-1 of the averaging
	// The hiss: an AR(16) model of what's left (autocorrelation, Levinson-Durbin).
	if (m_sleep.v.size() < whole)
		m_sleep.v.resize(whole); // (only a copied unit, which wasn't prepared)
	double *e = m_sleep.v.data();
	for (size_t i = 0; i < whole; ++i)
		e[i] = x(n - whole + i) - m_hum[i % period];
	std::array<double, kArOrder + 1> r{};
	for (int lag = 0; lag <= kArOrder; ++lag)
		for (size_t i = size_t(lag); i < whole; ++i)
			r[size_t(lag)] += e[i] * e[i - size_t(lag)];
	m_ar.assign(kArOrder, 0.0);
	double err = r[0];
	if (err > 0) {
		std::array<double, kArOrder + 1> a{}, tmp{};
		a[0] = 1;
		for (int k = 1; k <= kArOrder; ++k) {
			double acc = r[size_t(k)];
			for (int j = 1; j < k; ++j)
				acc += a[size_t(j)] * r[size_t(k - j)];
			const double refl = -acc / err;
			tmp = a;
			for (int j = 1; j < k; ++j)
				a[size_t(j)] = tmp[size_t(j)] + refl * tmp[size_t(k - j)];
			a[size_t(k)] = refl;
			err *= 1 - refl * refl;
			if (err <= 0)
				break;
		}
		for (int j = 0; j < kArOrder; ++j)
			m_ar[size_t(j)] = -a[size_t(j + 1)];
	}
	m_arGain = std::sqrt(std::max(err, 0.0) / std::max<size_t>(whole, 1));
	m_arHist.assign(kArOrder, 0.0);
	for (int j = 0; j < kArOrder && j < int(whole); ++j)
		m_arHist[size_t(j)] = e[whole - 1 - size_t(j)];
}

void Unit::idle(int n, float *out)
{
	const int steps = n * m_os.factor();
	for (int k = 0; k < steps; ++k)
		m_cell.step(0);
	m_c.setInput(m_inG, m_cell.conductance());
	m_ripplePhase += kRippleHz * n / m_hostRate;
	m_ripplePhase -= std::floor(m_ripplePhase);
	m_inGain = m_inTarget; // asleep there is no input to scale: INPUT lands where it was going
	if (out == nullptr)
		return;
	for (int i = 0; i < n; ++i) {
		double h = m_arGain * gauss();
		for (int j = 0; j < kArOrder; ++j)
			h += m_ar[size_t(j)] * m_arHist[size_t(j)];
		for (int j = kArOrder - 1; j > 0; --j)
			m_arHist[size_t(j)] = m_arHist[size_t(j - 1)];
		if (kArOrder > 0)
			m_arHist[0] = h;
		const double hum = m_hum.empty() ? 0.0 : m_hum[m_humPos];
		if (!m_hum.empty())
			m_humPos = (m_humPos + 1) % m_hum.size();
		out[i] = float(h + hum);
	}
}

void Unit::process(const float *in, float *out, int n)
{
	for (int i = 0; i < n; ++i)
		out[i] = float(processSample(in[i]));
}

double Unit::gainReductionDb() const
{
	// node B's division with the cell lit against dark, with R1 across it and R6 + R7 in front
	// (the load T1 sees moves too; this is the meter's idea of it, not the circuit's)
	auto at = [](double gUs) {
		const double rb = 1 / (gUs * 1e-6 + 1 / 100e3);
		return rb / (rb + 68e3 + 2.7e3);
	};
	return 20 * std::log10(at(m_cell.params().gDark) / at(m_cell.conductance()));
}

SolverStats Unit::stats() const
{
	const auto &s = m_c.stats();
	SolverStats r;
	r.solves = s.steps;
	r.substepped = s.substepped;
	r.failures = s.failures;
	r.dcFailures = m_dcFailures;
	return r;
}

} // namespace la2a
