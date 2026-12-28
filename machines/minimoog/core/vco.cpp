#include "vco.h"

#include "circuit.h"
#include "minimoog/netlists.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace minimoog {

namespace {

constexpr int kMaxEvents = 64; // Vco::tick's events in one sample (overflows())

circuit::Circuit loadNetlist(const char *text)
{
	circuit::Circuit c;
	c.load(circuit::Netlist::parse(std::string(netlists::models) + "\n" + text));
	return c;
}

double dcOutput(circuit::Circuit &c, int input, double value, int output)
{
	c.setInput(input, value);
	if (!c.solveDc())
		throw std::runtime_error("VcoShape: no operating point");
	return c.output(output);
}

} // namespace

const VcoShape &VcoShape::get()
{
	static const VcoShape s = [] {
		VcoShape v;
		v.build();
		return v;
	}();
	return s;
}

void VcoShape::build()
{
	// The FET-input amplifier with everything x drives, per WAVEFORM position: its transfer, a
	// straight line within about a millivolt (docs/model.md, "Oscillators"), from its two ends.
	{
		auto c = loadNetlist(netlists::oscamp);
		const auto &net = c.netlist();
		const int in = net.input("ramp"), out = net.output("x");
		const char *pos[] = {"w1", "w2", "w3", "w4", "w5", "w6"};
		for (int w = 0; w < 6; ++w) {
			for (int k = 0; k < 6; ++k)
				c.setControl(net.control(pos[k]), k == w ? 1.0 : 0.0);
			const double x0 = dcOutput(c, in, 0.0, out), x1 = dcOutput(c, in, -4.0, out);
			xGain[w] = (x0 - x1) / 4.0;
			xOffset[w] = x0;
		}
	}
	// The shapers against x.
	auto c = loadNetlist(netlists::oscshape);
	const auto &net = c.netlist();
	const int inX = net.input("x");
	const int oSaw = net.output("saw"), oTri = net.output("tri"), oRect = net.output("rect");
	// WAVEFORM's deck B: the square's 0 V on 22B for the sawtooth and triangle (they don't see it)
	const char *deckB[] = {"w4", "w5", "w6"};
	auto widthAt = [&](int w) {
		for (int k = 0; k < 3; ++k)
			c.setControl(net.control(deckB[k]), k == w - Vco::Square ? 1.0 : 0.0);
	};
	widthAt(Vco::Square);
	sawGain = dcOutput(c, inX, 4.0, oSaw) / 4.0;
	// the triangle, every 10 mV from -8 V to +5 V (the reset's swing reaches -7 V)
	m_tri.clear();
	for (double x = m_triX0; x <= 5.0 + 1e-9; x += m_triDx)
		m_tri.push_back(dcOutput(c, inX, x, oTri));
	// the fold's asymptotes: straight-line fits well away from it
	auto fit = [this](double lo, double hi, double &slope, double &icpt) {
		double sx = 0, sy = 0, sxx = 0, sxy = 0;
		int n = 0;
		for (double x = lo; x <= hi; x += 0.05, ++n) {
			const double y = tri(x);
			sx += x;
			sy += y;
			sxx += x * x;
			sxy += x * y;
		}
		slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
		icpt = (sy - slope * sx) / n;
	};
	double bLo = 0, bHi = 0;
	fit(-4.0, -1.0, triSlopeLo, bLo);
	fit(1.0, 4.0, triSlopeHi, bHi);
	xFold = (bLo - bHi) / (triSlopeHi - triSlopeLo);
	triAtFold = triSlopeHi * xFold + bHi;
	// The rectangle's Schmitt trigger: x swept down and up slowly at each width (square, wide,
	// narrow: the panel's divider on 22B through deck B, its own resistance in series with R1, so
	// the width moves the thresholds a little less than volt for volt), its two thresholds. The netlist
	// has no capacitance: past each threshold the state the trigger was in stops existing (the
	// fold), and Newton from it doesn't find the other in any step size (the step's solve, retries
	// and all, fails). There the step is the operating point, the only one past the fold; a step
	// that finds neither is counted (failures). (Until 2026-11-17 those steps were taken as they
	// stood and the flip seen 3-4 steps late: thresholds 1.35 and 0.9 mV past the folds.) The
	// circuit's retry can't help there either, so it is off.
	c.setRetry(false);
	c.setRate(20000);
	auto stepTo = [&](double x) {
		c.setInput(inX, x);
		const long failed = c.stats().failures;
		c.step();
		if (c.stats().failures > failed && !c.solveDc())
			++failures;
		return c.output(oRect);
	};
	for (const int w : {Vco::Square, Vco::Wide, Vco::Narrow}) {
		widthAt(w);
		// from well above the rising threshold (x tops out near +4 V; the narrow's is near +2.8 V)
		c.setInput(inX, 4.0);
		c.solveDc();
		double fall = 0, rise = 0, last = c.output(oRect);
		const int n = 20000;
		for (int k = 1; k <= n; ++k) { // 4 V to -5 V
			const double x = 4.0 - 9.0 * k / n;
			const double r = stepTo(x);
			if (fall == 0 && r < last - 1.0)
				fall = x;
			last = r;
		}
		if (w == Vco::Square)
			rectOn = c.output(oRect);
		for (int k = 1; k <= n; ++k) { // and back
			const double x = -5.0 + 9.0 * k / n;
			const double r = stepTo(x);
			if (rise == 0 && r > last + 1.0)
				rise = x;
			last = r;
		}
		rectFall[size_t(w)] = fall;
		rectRise[size_t(w)] = rise;
	}
}

namespace {

// The reset against Qa's current: oscold.cir in ngspice with models-dynamic.cir (the switching
// parts' charge storage from their data sheets), oscillator 1 at 8' and 2', the sawtooth selected
// (docs/model.md, "Oscillators"; the runs agree across ranges to 0.5 ns). Per run: Qa's current
// (uA), the dead time (us), C1 at the trip and at the top (V), C1's step as Q10 lets go (mV).
struct ResetPoint {
	double ua, td, trip, top, step;
};
constexpr ResetPoint kReset[] = {
	{1.0, 1.380, -3.9858, 0.0223, 0.686},  {3.4, 1.307, -3.9869, 0.0222, 0.672},
	{13.5, 1.230, -3.9897, 0.0216, 0.624}, {53.7, 1.153, -3.9967, 0.0195, 0.452},
	{108.7, 1.111, -4.0037, 0.0170, 0.249}, {220.4, 1.081, -4.0153, 0.0125, 0.119},
	{457.2, 1.055, -4.0355, 0.0040, -1.110}, {1207.3, 0.666, -4.0861, -0.0079, -1.110},
};

// One of the table's columns at a current, interpolated in log2 of the current, held at the ends.
template <typename F>
double resetAt(double ia, F column)
{
	const double l = std::log2(std::max(ia * 1e6, 1e-3));
	constexpr int n = int(sizeof kReset / sizeof kReset[0]);
	if (l <= std::log2(kReset[0].ua))
		return column(kReset[0]);
	for (int i = 1; i < n; ++i) {
		const double l1 = std::log2(kReset[i].ua);
		if (l <= l1) {
			const double l0 = std::log2(kReset[i - 1].ua);
			const double f = (l - l0) / (l1 - l0);
			return column(kReset[i - 1]) + (column(kReset[i]) - column(kReset[i - 1])) * f;
		}
	}
	return column(kReset[n - 1]);
}

} // namespace

double VcoShape::rampTrip(double ia, int wave) const
{
	// the table's trip for the sawtooth; another position's x transfer reaches the trip Schmitt's
	// level at another C1 voltage
	const double saw = resetAt(ia, [](const ResetPoint &p) { return p.trip; });
	const int w = std::clamp(wave, 0, 5);
	return saw + (xTrip - xOffset[w]) / xGain[w] - (xTrip - xOffset[2]) / xGain[2];
}

double VcoShape::rampTop(double ia) const { return resetAt(ia, [](const ResetPoint &p) { return p.top; }); }
double VcoShape::deadTime(double ia) const { return 1e-6 * resetAt(ia, [](const ResetPoint &p) { return p.td; }); }
double VcoShape::releaseStep(double ia) const { return 1e-3 * resetAt(ia, [](const ResetPoint &p) { return p.step; }); }

double VcoShape::tri(double x) const
{
	const double p = (x - m_triX0) / m_triDx;
	if (p <= 0)
		return m_tri.front();
	const size_t i = size_t(p);
	if (i + 1 >= m_tri.size())
		return m_tri.back();
	const double f = p - double(i);
	return m_tri[i] + (m_tri[i + 1] - m_tri[i]) * f;
}

void Vco::prepare(double rate)
{
	m_dt = 1.0 / rate;
	BlepTable::get(); // made at its first use: here, off the audio thread
	reset();
}

void Vco::reset()
{
	m_ramp = m_s.rampTop(0);
	m_dead = 0;
	m_ia = 0;
	m_low = false;
	m_rise = -1;
	const double x = m_s.xGain[2] * m_ramp + m_s.xOffset[2];
	m_cSaw.reset(m_s.sawGain * x);
	m_cTri.reset(m_s.tri(x));
	m_cRect.reset(0);
	m_saw = m_s.sawGain * x;
	m_tri = m_s.tri(x);
	m_rect = 0;
}

double Vco::x() const { return m_s.xGain[2] * m_ramp + m_s.xOffset[2]; }

double Vco::tick(double ia, int wave, double loadOhms)
{
	const auto &s = m_s;
	const double T = m_dt;
	const int w = std::clamp(wave, 0, 5);
	const double g = s.xGain[w], o = s.xOffset[w];
	const double cur = std::max(ia, 0.0);
	const double r = -cur / s.c1; // the ramp's slope, V/s
	const double xs = g * r;      // x's
	// The rectangle's falling threshold at this WAVEFORM position (square, wide, narrow: the width
	// voltage from the panel's divider); the other positions leave the rectangle unused.
	const double xFall = s.rectFall[size_t(w >= Square ? w : Square)];
	const double trip = s.rampTrip(cur, w);
	constexpr double inf = std::numeric_limits<double>::infinity();
	auto xOf = [g, o](double ramp) { return g * ramp + o; };

	double t = 0;
	int events = 0;
	for (; t < T; ++events) {
		if (events == kMaxEvents) {
			++m_overflows;
			break;
		}
		const double x = xOf(m_ramp);
		const double tDead = m_dead > 0 ? m_dead : inf;
		const double tRise = m_rise >= 0 ? m_rise : inf;
		const double tTrip = m_dead > 0 || r >= 0 ? inf : std::max(0.0, (m_ramp - trip) / -r);
		const double tFold = m_dead > 0 || xs >= 0 || x <= s.xFold ? inf : (x - s.xFold) / -xs;
		const double tRect = m_dead > 0 || xs >= 0 || m_low || x <= xFall ? inf : (x - xFall) / -xs;
		const double next = std::min({tDead, tRise, tTrip, tFold, tRect});
		const double span = std::min(next, T - t);
		if (m_dead <= 0)
			m_ramp += r * span;
		if (m_dead > 0)
			m_dead -= span;
		if (m_rise >= 0)
			m_rise -= span;
		t += span;
		if (next > span) // the sample ends first
			break;
		const double ago = (T - t) / T;
		if (next == tDead) {
			// Q10 lets go: C1 takes its release step and the ramp (and x, above the fold) starts
			// down again
			m_dead = 0;
			const double x0 = xOf(m_ramp);
			m_ramp -= s.releaseStep(m_ia);
			const double x1 = xOf(m_ramp);
			m_cSaw.step(s.sawGain * (x1 - x0), ago);
			m_cTri.step(s.tri(x1) - s.tri(x0), ago);
			m_cSaw.ramp(s.sawGain * xs * T, ago);
			m_cTri.ramp((x1 > s.xFold ? s.triSlopeHi : s.triSlopeLo) * xs * T, ago);
		} else if (next == tRise) {
			m_rise = -1;
			if (m_low) {
				m_low = false;
				m_cRect.step(-s.rectOn, ago);
			}
		} else if (next == tFold) {
			// the triangle's lower corner: x crosses the fold, the slope turns
			m_cTri.ramp((s.triSlopeLo - s.triSlopeHi) * xs * T, ago);
			m_ramp -= 1e-12; // past it
		} else if (next == tRect) {
			m_low = true;
			m_cRect.step(s.rectOn, ago);
			m_ramp -= 1e-12;
		} else {
			// the trip: Q10 dumps C1 to its top and holds it for the dead time; x jumps back
			// (with the glitches the jump doesn't have), and the rectangle's rising edge follows
			m_ia = cur;
			const double x0 = xOf(m_ramp);
			m_ramp = s.rampTop(cur);
			const double x1 = xOf(m_ramp);
			m_cSaw.step(s.sawGain * (x1 - x0), ago);
			m_cTri.step(s.tri(x1) - s.tri(x0), ago);
			m_cSaw.ramp(-s.sawGain * xs * T, ago);
			m_cTri.ramp(-(x0 < s.xFold ? s.triSlopeLo : s.triSlopeHi) * xs * T, ago);
			m_cSaw.impulse(s.sawGlitch / T, ago);
			m_cTri.impulse(s.triGlitch / T, ago);
			if (m_low)
				m_rise = s.rectLag;
			m_dead = s.deadTime(cur);
		}
	}
	const double x = xOf(m_ramp);
	m_saw = m_cSaw.process(s.sawGain * x);
	m_tri = m_cTri.process(s.tri(x));
	m_rect = m_cRect.process(m_low ? s.rectOn : 0.0);

	// The WAVEFORM switch's common: the saw and triangle pins with the panel's R30P 47K / R31P 10K
	// between them (the shark-tooth at their junction), or the rectangle pin, loaded by loadOhms.
	const double gS = 1.0 / s.sawOhms, gT = 1.0 / s.triOhms, g47 = 1.0 / 47e3, g10 = 1.0 / 10e3, gL = 1.0 / loadOhms;
	wave = w;
	if (wave >= Square) {
		const double rr = m_low ? s.rectOnOhms : s.rectOffOhms;
		return m_rect * loadOhms / (rr + loadOhms);
	}
	if (m_third) {
		// no network between the pins; the sawtooth pin's R171 into Q37's base
		constexpr double g171 = 1.0 / 33e3, vBase = 0.58;
		if (wave == Sawtooth)
			return (gS * m_saw + g171 * vBase) / (gS + g171 + gL);
		if (wave == Triangle)
			return gT * m_tri / (gT + gL);
		return 0.0; // the reverse sawtooth: the board's
	}
	// nodes S (saw pin), H (junction), T (triangle pin); the load on the selected one
	const double lS = wave == Sawtooth ? gL : 0, lH = wave == SharkTooth ? gL : 0, lT = wave == Triangle ? gL : 0;
	// G v = i: [gS+g47+lS, -g47, 0; -g47, g47+g10+lH, -g10; 0, -g10, gT+g10+lT] [S H T] = [gS saw, 0, gT tri]
	const double a11 = gS + g47 + lS, a12 = -g47, a22 = g47 + g10 + lH, a23 = -g10, a33 = gT + g10 + lT;
	const double b1 = gS * m_saw, b3 = gT * m_tri;
	// eliminate S and T into H
	const double h = (-a12 * b1 / a11 - a23 * b3 / a33) / (a22 - a12 * a12 / a11 - a23 * a23 / a33);
	if (wave == SharkTooth)
		return h;
	if (wave == Sawtooth)
		return (b1 - a12 * h) / a11;
	return (b3 - a23 * h) / a33;
}

} // namespace minimoog
