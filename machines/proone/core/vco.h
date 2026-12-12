// The CEM3340's waveform core, band-limited (from machines/sh101): the phase of its triangle core,
// the saw (pin 8), the triangle (pin 10), the pulse (pin 4), with a 4-point B-spline BLEP at every
// step, and the hard reset the Pro-One does from outside (Q101 pulling pin 10 down, docs/circuit/
// osc.md). Outputs lag the phase by two samples.
#pragma once

#include <cstdint>

namespace proone {

class Blep {
public:
	void reset(double level);
	// Adds a step of height h at fraction `frac` (0..1] of the interval ending at the sample about
	// to be pushed, measured from its start.
	void step(double h, double frac);
	// Adds a change of slope of `dSlope` (per sample) at `frac`: a corner (BLAMP, first order).
	void corner(double dSlope, double frac);
	// Pushes the naive value of the current sample; returns the band-limited one, two samples late.
	double push(double naive);
	static double residual(double x); // B(x) - H(x) for the B-spline kernel, x in samples
	static double residualRamp(double x); // its integral: the ramp's residual

private:
	double m_buf[4] = {0, 0, 0, 0};
	int m_pos = 0;
};

class Vco3340 {
public:
	void prepare(double rate) { m_rate = rate; }
	void reset(double phase = 0);
	// One sample at hz. pw: the pulse's width, 0-1 (the pulse is high from the wrap while the saw is
	// below it: the chip's pin 5 / 5 V). sync: where in this interval (0..1] an external reset
	// lands, 0 for none.
	void tick(double hz, double pw, double sync = 0);
	// Band-limited, 0 to 1: the saw ramps up over the period; the triangle is low at the wrap and
	// high at mid-period; the pulse 1 while high.
	double saw() const { return m_saw; }
	double tri() const { return m_tri; }
	double pulse() const { return m_pulse; }
	double phase() const { return m_phase; }
	// Where in the last interval the saw wrapped or was reset (0: neither): OSC B's falling saw edge
	// syncs OSC A.
	double wrapFrac() const { return m_wrapFrac; }

private:
	static double triOf(double p) { return p < 0.5 ? 2 * p : 2 - 2 * p; }
	double m_rate = 192000;
	double m_phase = 0, m_saw = 0, m_tri = 0, m_pulse = 0, m_wrapFrac = 0, m_dp = 0;
	bool m_high = true;
	Blep m_sawBlep, m_triBlep, m_pulseBlep;
};

} // namespace proone
