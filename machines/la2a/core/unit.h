// One LA-2A: the circuit (core/netlists/la2a.cir) run sample by sample at twice the host's rate, its
// optical cell (core/t4.h) between the EL panel's voltage and the photocell's conductance.
//
//   host in -> volts across TB1 (0 dBFS = +18 dBu, a sine's peak) -> 2 x the rate -> the circuit
//   -> TB2's volts across the load -> back to the host's scale
//
// The output transformer is on its primary side in the netlist, so its turns ratio (5:1) comes
// back here; the input transformer's is the netlist's own (Ein).
#pragma once

#include "la2a/core/circuit.h"
#include "la2a/core/oversampler.h"
#include "la2a/core/solver_stats.h"
#include "la2a/core/t4.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace la2a {

// 0 dBFS, a sine's peak, at the output's terminals and from the 600-ohm source at the input (open
// circuit): +18 dBu, EBU R68 (a studio interface's), the level Moore's measurements of six units were
// calibrated to (research.md).
constexpr double kDefaultLevelDbu = 18;
inline double dbuToPeakVolts(double dbu) { return 0.7745966692 * std::sqrt(2.0) * std::pow(10.0, dbu / 20); }

struct Controls {
	double gain = 0.5; // R1 GAIN, rotation 0-1
	double peak = 0;   // R2 PEAK REDUCTION, rotation 0-1
	double r37 = 1;    // rear R37, the gain reduction's frequency response: 1 flat (0 ohm), 0 all 1 MEG
	double stereo = 1; // rear R3, STEREO ADJ.: full on (clockwise), as the manual's stereo set-up starts
	bool compress = false; // R7 shorted: later units' rear COMPRESS switch, not on this drawing (LIMIT)
	bool operator==(const Controls &o) const
	{
		return gain == o.gain && peak == o.peak && r37 == o.r37 && stereo == o.stereo && compress == o.compress;
	}
	bool operator!=(const Controls &o) const { return !(*this == o); }
};

class Unit {
public:
	// params: the netlist's .param values to override (the fit's). linked: one of a pair whose TB2-6
	// (STEREO PARALLEL) are joined: its V3 output, node Q, is shared with the other unit's. Q is linear
	// and the two units' networks there are the same, so the joined Q is the average of the two Q's
	// each would have alone; a linked unit's R3 and V4 are driven by that average, a step behind
	// (10 us at 96 kHz, under the cell's milliseconds), and its own Q keeps R3's load as a 1 MEG.
	// processLinked runs a pair; alone (processSample) a linked unit is joined to itself. An unlinked
	// unit's netlist is the drawing's as it is.
	explicit Unit(const std::map<std::string, double> &params = {}, bool linked = false);
	bool linked() const { return m_linked; }
	static void processLinked(Unit &a, Unit &b, const float *inA, const float *inB, float *outA, float *outB, int n);
	// Another unit's cell, heaters and noise state, for a pair taking over from an unlinked one (or back),
	// then settled: the coupling capacitors start again at rest, a thump, as plugging the link would.
	void takeStateFrom(const Unit &o);

	// The host's rate; the circuit runs at oversample times it.
	void prepare(double hostRate, int oversample = 2);
	// 0 dBFS at the jacks, in and out (the tools' --level; the plugin keeps the default).
	void setLevelDbu(double dbu) { m_vfs = dbuToPeakVolts(dbu); }
	// INPUT: a gain in front of the unit, the output not made up for it, gliding over about 10 ms
	// (the RAT's). reset() lands on it.
	void setInputGainDb(double db) { m_inTarget = std::pow(10.0, db / 20); }
	void setControls(const Controls &c);
	const Controls &controls() const { return m_controls; }
	void setT4(const T4Params &p) { m_cell.setParams(p); }
	const T4Params &t4() const { return m_cell.params(); }

	// Warm and settled with no signal: the operating point, the cell dark.
	void reset();
	// The operating point again with the cell, heaters and B+ as they are (a control the solver can't
	// follow smoothly, or a pair taking over: takeStateFrom).
	void settle();

	// n samples, in and out in the host's scale (may be the same buffer).
	void process(const float *in, float *out, int n);
	double processSample(double x);
	// Asleep (the input silent, the cell dark): no circuit. The output is the idle unit's hiss and hum,
	// learnt from its last output when it fell asleep (beginSleep: the hum as one period of the 60 Hz
	// mains, averaged; the hiss as an AR(16) model of what's left), and the cell goes on releasing in
	// the dark. idle() writes n host samples of it into out (may be null).
	void beginSleep();
	void idle(int n, float *out = nullptr);
	// The cell has let go: its conductance within 20 % of dark (sleep waits for it, so a long release
	// isn't cut short).
	bool dark() const { return m_cell.conductance() < 1.2 * m_cell.params().gDark; }
	// Each channel's own noise (a stereo pair is two units): 0, 1, ...
	void setSeed(uint64_t seed);

	// POWER. Off: no circuit, the heaters cool (cool() for each block off) and the cell goes on
	// releasing in the dark. On: B+ comes up in a few mains cycles (the rectifier into C7A) and the
	// cathodes warm again from where they cooled to, the tubes conducting as they reach emission:
	// about 6 s from cold, all there by about 25 s. prepare() starts warm (a plugin load isn't a
	// power-on); setCold() makes it cold and off (a session that loads with POWER off).
	void powerOff();
	void powerOn();
	void cool(int n);
	void setCold();
	bool warming() const { return m_heat < 1 || m_rawUp < 1; }
	double heat() const { return m_heat; } // the cathodes' temperature, 0 (room) to 1 (working)

	// The photocell's conductance (uS) and the gain reduction it makes at node B, against the dark
	// cell, in dB (positive), as the meter's own cell would show it (core/meter.h comes later).
	double conductance() const { return m_cell.conductance(); }
	double gainReductionDb() const;
	const T4Cell &cell() const { return m_cell; }
	double elVoltage() const { return m_el; } // the EL panel's voltage, the last step's

	SolverStats stats() const;
	double hostRate() const { return m_hostRate; }

private:
	void applyControls();
	void beginSample(double x);
	void stepAt(int k);
	double endSample();
	static double linkedQ(const Unit &a, const Unit &b) { return 0.5 * (a.m_q + b.m_q); }

	circuit::Circuit m_c;
	int m_inIn = -1, m_inG = -1;
	int m_outOut = -1, m_outEl = -1;
	int m_ctlGain = -1, m_ctlPeak = -1, m_ctlR37 = -1, m_ctlStereo = -1, m_ctlComp = -1;
	Controls m_controls;
	T4Cell m_cell;
	Oversampler m_os;
	std::vector<double> m_buf;
	double m_hostRate = 48000, m_vfs = dbuToPeakVolts(kDefaultLevelDbu), m_inGain = 1, m_inTarget = 1;
	double m_el = 0;
	// noise and hum (core/unit.cpp, step)
	uint64_t m_rng[4] = {1, 2, 3, 4};
	double m_spare = 0; // Box-Muller's second value, unused yet
	bool m_hasSpare = false;
	double gauss();
	double m_ripplePhase = 0; // 0-1, a 120 Hz period
	int m_inRaw = -1, m_inNsrc = -1, m_inN5 = -1, m_inN6 = -1, m_inN1 = -1, m_inNg1 = -1;
	double m_sigNsrc = 0, m_sigN5 = 0, m_sigN6 = 0, m_sigN1 = 0, m_sigNg1 = 0;
	// the last host-rate outputs, and the idle model learnt from them
	std::vector<float> m_recent;
	size_t m_recentPos = 0;
	std::vector<double> m_hum; // one 60 Hz period at the host's rate
	size_t m_humPos = 0;
	std::vector<double> m_ar, m_arHist; // AR coefficients and the last outputs of the hiss filter
	double m_arGain = 0;
	// beginSleep's working room (the residual it models), sized in prepare; not copied with the unit
	struct SleepScratch {
		std::vector<double> v;
		SleepScratch() = default;
		SleepScratch(const SleepScratch &) {}
		SleepScratch &operator=(const SleepScratch &) { return *this; }
	} m_sleep;
	// the heaters (0 room temperature, 1 working; 1 exactly when warm) and B+ coming up (0-1)
	double m_heat = 1, m_rawUp = 1;
	int m_heatCount = 0;
	void applyHeat();
	// the stereo link: this unit's Q at the last step, and the input that drives its R3
	bool m_linked = false;
	int m_inQlink = -1, m_outQ = -1;
	double m_q = 0;
	// a sample's step: the ripple's phase increment and B+'s rise
	double m_dPhase = 0, m_rawStep = 1;
	double m_outDc = 0; // TB2 at rest (none through a transformer, but the solver's own offsets)
	int64_t m_dcFailures = 0;
};

} // namespace la2a
