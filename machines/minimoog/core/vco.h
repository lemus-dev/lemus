#pragma once

#include "blep.h"

#include <array>
#include <vector>

namespace minimoog {

// The old oscillator board's core and waveshapers (docs/circuit/osc-old.md) as a block: Qa's
// current discharges C1 from its top (Q10 saturated) to the Schmitt trigger's trip, Q10 dumps it
// back and holds it for the dead time, and the outputs are the static functions of the ramp the
// netlist gives (the FET-input amplifier's x; the sawtooth divider, the triangle's fold, the
// rectangle's Schmitt trigger on x and the width voltage). Each event (the trip, the fold, the
// rectangle's edges, the end of the dead time) is placed at its exact time within the sample and
// band-limited (blep.h); the outputs are kHalf samples late.
//
// The static parts come from the netlist itself: VcoShape::get() runs oscamp.cir and oscshape.cir
// through the solver once (their DC transfers, the Schmitt trigger's thresholds by slow sweeps).
// The reset (the trip level's top, the dead time) is a characterisation of the netlist in ngspice
// (docs/model.md, "Oscillators"). Qa's current comes from oscctl.cir, which takes the ramp back.
struct VcoShape {
	// x = xGain ramp + xOffset, the FET-input amplifier, with what it drives: per WAVEFORM position
	// (the OSC VOLUME pot's track on the selected pin; they differ by about 24 uV)
	double xGain[6] = {2.0345, 2.0345, 2.0345, 2.0345, 2.0345, 2.0345};
	double xOffset[6] = {3.9062, 3.9062, 3.9062, 3.9062, 3.9062, 3.9062};
	double c1 = 0.01e-6;
	// The reset, against Qa's current (amperes): C1 where the Schmitt trigger's reaction has let it
	// get to, C1's top with Q10 on, the dead time from the trip until the ramp starts down again,
	// and the step C1 takes as Q10 lets go (ngspice with the parts' charge storage,
	// models-dynamic.cir; docs/model.md "Oscillators"), for the sawtooth position: the others shift
	// the trip by the x transfer's difference.
	double rampTrip(double ia, int wave) const;
	double rampTop(double ia) const;
	double deadTime(double ia) const;
	double releaseStep(double ia) const;
	// The glitches at each reset that the block's instant jump doesn't have (volt-seconds): the
	// sawtooth pin's (x's overshoot and its settling), the triangle pin's (its dip through the fold).
	double sawGlitch = -0.740e-6, triGlitch = -0.213e-6;
	// The rectangle's rising edge comes this long after the trip (Q11/Q12's switching; with the
	// square selected, 4.31-4.51 us from 1 to 457 uA; 4.7 us with the sawtooth selected).
	double rectLag = 4.45e-6;
	// Sawtooth (9B): sawGain x behind R34 || R33.
	double sawGain = 0.5222, sawOhms = 2246;
	// Triangle (21B): tri(x), a table, behind Q1's emitter through R28 (with R23).
	double triOhms = 690;
	double xFold = 0, triSlopeLo = -0.9, triSlopeHi = 0.9, triAtFold = -1.9; // the fold's asymptotes
	double xTrip = -4.125; // where the trip Schmitt's Q5 conducts (the trip netlist's static level)
	double tri(double x) const;
	// Rectangle (20B): low (Q12 on) while x is below the falling threshold until x rises past the
	// rising one; the thresholds in x by WAVEFORM position (square, wide, narrow: the width voltage
	// from the panel's divider, behind its own resistance; the other positions don't use them).
	std::array<double, 6> rectFall{0, 0, 0, 0.002, 1.457, 2.398}, rectRise{0, 0, 0, 0.415, 1.869, 2.81};
	double rectOn = -4.31, rectOnOhms = 2668, rectOffOhms = 4700;

	static const VcoShape &get();
	// Steps of the rectangle's Schmitt-trigger sweeps (build) that neither the step's solve nor the
	// operating point there converged on: the thresholds would be off (Board::solverStats counts
	// them as failures).
	long failures = 0;

private:
	double m_triX0 = -8, m_triDx = 0.01;
	std::vector<double> m_tri;
	void build();
};

// One oscillator's core, waveshapers and WAVEFORM switch, run at the board's rate.
class Vco {
public:
	enum Wave { Triangle, SharkTooth, Sawtooth, Square, Wide, Narrow };
	void prepare(double rate);
	void reset(); // the ramp at its top, the dead time over
	// Oscillator 3: its WAVEFORM switch has no shark-tooth resistors (the panel's R30/R31 and R36/R37
	// are oscillators 1's and 2's: Table 7-2), its second position is the reverse sawtooth (Q37's
	// stage, revsaw.cir: the board runs it and switches its output in; tick() gives 0 there), and its
	// sawtooth pin also feeds Q37's base through R171 33K (the base held near 0.58 V).
	void setThird(bool on) { m_third = on; }

	// One sample: Qa's current (amperes, flowing out of C1) and the WAVEFORM switch. Returns the
	// switch's common, loaded by `loadOhms` (the VOLUME pot and the mixer behind it), kHalf
	// samples late.
	double tick(double ia, int wave, double loadOhms);
	double ramp() const { return m_ramp; } // C1, for Qa's collector
	// Samples with more events (trips, folds, the rectangle's edges, dead times' ends) than tick()
	// takes in one (kMaxEvents): the rest of such a sample is dropped. Counted for tools
	// (Board::solverStats); a sample is at most 5.9 us at the board's rate (170 kHz or more), a
	// cycle at least the dead time (about 1 us) long, so it takes far fewer.
	long overflows() const { return m_overflows; }
	double x() const;
	// The unloaded outputs at the board's pins, band-limited (for the modulation mix: oscillator
	// 3's waveform switch feeds it too).
	double saw() const { return m_saw; }
	double tri() const { return m_tri; }
	double rect() const { return m_rect; }

private:
	const VcoShape &m_s = VcoShape::get();
	double m_dt = 1 / 192000.0;
	double m_ramp = 0, m_dead = 0;
	double m_ia = 0;      // Qa's current at the last trip
	bool m_low = false;   // the rectangle is low (Q12 on)
	double m_rise = -1;   // the rectangle's pending rising edge, seconds from now (< 0: none)
	Corrector m_cSaw, m_cTri, m_cRect;
	double m_saw = 0, m_tri = 0, m_rect = 0;
	bool m_third = false;
	long m_overflows = 0;
};

} // namespace minimoog
