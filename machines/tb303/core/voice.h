#pragma once

#include "midi.h"
#include "oversampler.h"
#include "solver_stats.h"

#include <memory>
#include <vector>

namespace tb303 {

// Front-panel knobs as pot rotations, 0 (fully anticlockwise) to 1.
struct Controls {
	double tuning = 0.5;
	double cutoff = 0.5;
	double resonance = 0.5;
	double envMod = 0.5;
	double decay = 0.5;
	double accent = 0.5;
	double volume = 0.7;
	bool square = false;
};

// Unit-to-unit and calibration constants: the trimmers and the parts whose values the
// schematic leaves open. Defaults are a calibrated unit (docs/circuit.md, docs/model.md).
struct Calibration {
	double vcfRingHz = 500;     // TM3: ring frequency at cutoff centre, res max (service notes 400-667)
	double q21Beta = 300;       // sets the in-loop high-pass of the C25/C27 output coupling (data-sheet typical)
	double q21TailmA = 0.52;    // Q20 tail current: output amp gain and limiting (the bias network, SPICE)
	double vcoScale = 1.0;      // TM5 WIDTH (1.000 = exactly 1 V/oct)
	double tuneCents = 0;       // TM4 offset
	double tuningRangeCents = 700; // TUNING knob end to end /2 (service notes: about a fifth)
	double megPeakV = 10.0;     // MEG output at the top of the attack
	double decayPotOhms = 1e6;  // VR6 DECAY end to end (1M A)
	double megCapUF = 1.0;      // C62, the MEG's hold capacitor (1 uF electrolytic)
	// How C62 charges on each note (§5.1-5.2). 0 (models 1-3): through D37 and R152 from an ideal
	// 11.2 V for 1.3 ms, so every note's MEG peaks at megPeakV. 1: the circuit: Q38 (2SA733) driven
	// through C54 and R148 against R149, its emitter on C55 47 uF behind R150 22R, its collector
	// loaded by R151 22k and D36/R134 as well as D37/R152 into C62. The peak then depends on what C62
	// still holds from the note before (C55 sags as it refills it), on DECAY and on the accent (both
	// load C62 while D37's drop falls), as tools/spice/env.cir gives it. With 1 C62's fall into DECAY
	// and the diode string is solved each sample, where 0 takes four fixed-point steps that leave the
	// current 2-5 % short (the MEG falling a few % slower than the circuit); and the MEG is the
	// Darlington Q41/Q40 into J39 (2SK30A) with the ENV MOD pot's 60k to node E and, on an accent,
	// VR7's 50k (its base current drawn from C62), where 0 takes C62 less 1.25 V, floored at 0. The
	// MEG is then scaled so that the buffer's output at C62 11.2 V is megPeakV, as with 0.
	int megCircuit = 0;
	double taperAMid = 0.15;    // CUT OFF and ENV MOD (one part, 50k A): share of the track at mid rotation
	double taperAShape = 0;     // their law: 0 exponential, 1 two straight segments meeting at mid
	double cutoffTaperMid = 0;  // CUT OFF's own share at mid when > 0 (a unit whose CUT OFF pot differs:
	                            // with TM3 holding cutoff centre, it sets how high full CUT OFF reaches)
	double envModTaperMid = 0;  // ENV MOD's own share at mid when > 0 (a unit whose ENV MOD pot differs)
	double envModKnee = 0.5;    // ENV MOD's two straight segments meet this far into its track's turn (as cutoffKnee)
	double envModTaperShape = -1; // ENV MOD's own law when >= 0 (as taperAShape; a unit whose ENV MOD pot differs)
	double cutoffKnee = 0.5;    // CUT OFF's two straight segments (taperAShape 1) meet this far into its track's turn
	double cutoffTaperShape = -1; // CUT OFF's own law when >= 0 (as taperAShape; a unit whose CUT OFF pot differs)
	double r47Ohms = 10e3;      // R47, CUT OFF pot's pin 1 to node E (a unit modded to reach lower has it smaller)
	double decayTaperMid = 0.15; // DECAY (1M A): the same
	double decayTaperShape = 0;
	double pin1ShiftV = 0;      // the BA662's I_ABC input (pin 1) against Q31's V_EB, from nominal: how deep Q31
	                            // starts each note in saturation, which sets how fast the VCA opens
	double vcaSwing = 1;        // the BA662 output's swing either side of its bias, against the reverse-engineered chip's
	double vcaSatV = 0;         // > 0: how far over its bias the BA662's output goes before it saturates, whatever
	                            // its load (model 3). 0: vcaSwing of the top its load allows, so it follows VOLUME
	double r119Ohms = 47e3, r120Ohms = 22e3; // R119 and R120, the ACCENT wiper's way to the VCA's control pin (through C36, D27)
	double c13UF = 1.0;         // C13, the accent sweep's capacitor (1 uF electrolytic)
	double vr4bOhms = 50e3;     // VR4-B, RESONANCE's second gang in the accent sweep (50k B)
	double c11UF = 1.0;         // C11, the square shaper Q8's emitter capacitor (1 uF electrolytic): with R45 it sets
	                            // where Q8 switches on the saw, so the square's duty
	double r45Ohms = 22e3;      // R45, Q8's emitter resistor from +12 V
	double c10UF = 0.01;        // C10, the saw's path into Q8's base through R34: the ramp's slope through it moves where
	                            // Q8 switches with pitch, so how the square's duty follows the note
	// The knobs against their dials: each pot's track runs from <knob>DialLow to <knob>DialHigh of
	// the knob's turn (0 and 1: the dial is the track), before its law (taperA, taperB).
	double cutoffDialLow = 0, cutoffDialHigh = 1, resDialLow = 0, resDialHigh = 1;
	// CUT OFF's first segment: the turn up to cutoffDialStart, where that is past cutoffDialLow, runs
	// straight from the pot's stop to where its track is at cutoffDialStart, so no part of the turn is
	// dead. 0: none (models 2 and 3 left the turn dead up to cutoffDialLow).
	double cutoffDialStart = 0;
	// Where on its track CUT OFF's pot is at its stop (share of the track's turn): the first segment starts
	// there, not at the track's end (a unit whose pot has resistance left at the stop). 0: the end.
	double cutoffStopTrack = 0;
	double envModDialLow = 0, envModDialHigh = 1, decayDialLow = 0, decayDialHigh = 1;
	double accentDialLow = 0, accentDialHigh = 1;
	// The top of the range. ladderIMax: where Q11's saturation soft-limits the ladder current (its
	// collector nearing node E, ~0.65 mA estimated). resLossI: a loss in the resonance loop growing
	// with the ladder current, the loop's gain over 1 + (I / resLossI)^2 (0: none).
	double ladderIMax = 0.65e-3, resLossI = 0;
	double r72Ohms = 100e3;     // R72, the accent sweep's wiper into the cutoff summing node
	double r63Ohms = 220e3;     // R63, ENV MOD's wiper into the cutoff summing node: how far ENV MOD at 10 opens the filter
	double resTrackMax = 1;     // RESONANCE at the end of its turn: the share of its track both gangs' wipers reach
	// What VR4-A's wiper is loaded by. 0 (models 1-3): 50k at every frequency, its two loads at the highs.
	// 1: the circuit: Q18's ~98k through C15 (1.6 Hz) and the VCA's R122 through C22 (156 Hz), which lets go
	// of the wiper at the lows, so with RESONANCE part way up it sits higher there and the loop takes more
	// of the fundamental away (tools/spice/vcf.cir).
	int resWiperLoads = 0;
	// The cutoff converter's own transistors. 0 (models 1-3): the ladder current bends from ~60 uA (ladderIMax's
	// soft curve) and Q9's base current lowers its base. 1: the circuit: Q11 gives its full current until R69's
	// drop brings its collector to node E (~0.63 mA), and Q9, a PNP, lifts its base (tools/spice/env.cir).
	// Q10's base current also lifts the summing node, as it does there (15 cents at full CUT OFF).
	int converterCircuit = 0;
	// The saw's 1 us flyback, where it ends between two samples. 0 (models 1-3): the ramp starts again on the sample,
	// so a note whose period is just over a whole number of samples plays that whole number: up to 1.4 cents sharp
	// (A5 at 48 kHz). 1: what is left of the flyback is carried into the ramp: the pitch exact.
	int resetCarried = 0;
	// Q12's bias node (R68 2.2k from the reference, C16 10 uF). 0 (models 1-3): a perfect ground. 1: the
	// circuit: C16 is 530 ohms at 30 Hz, so the resonance loop takes less of the lowest octave away
	// (tools/spice/vcf.cir).
	int q12BiasNode = 0;
	// The hiss a note carries: the BA662's input noise (nV/sqrt(Hz), white; 0: none). It goes through
	// the VCA with the signal, so it comes and goes with each note.
	double vcaNoiseNv = 0;
	// The BA662's turn-on (model 3): the capacitance on the input nodes of its Wilson mirrors (pF, each of
	// the two lateral-PNP mirrors' and the NPN mirror's; 0: none, the mirrors follow at once) and a leak on
	// each (GOhm). A node sits two V_BE up while its mirror conducts and leaks down between notes; while the
	// -IN side's mirrors charge theirs again at a note's start, the +IN side sources into pin 6 unopposed:
	// the click at each note's start.
	double vcaPnpNodePf = 0, vcaNpnNodePf = 0, vcaNodeLeakGOhm = 0;
};

// The unit Lemus plays: the defaults above with the trims and open part values fitted to a real
// TB-303 (Din Sync's reference recordings, 400 notes; tools/compare/dinsync_fit.py, docs/model.md).
// `model` is the plugin's model version (plugin/PluginProcessor.h): Factory as model N had it is
// SERVICE's Factory vN (core/units.h), where a session saved by model N loads. 1: as fitted 2026-10 (to 0.2.8). 2 (2026-12): the knobs against their dials. 3
// (2026-12): VOLUME no longer moves where the VCA saturates, ACCENT runs 5-95 % of its turn,
// RESONANCE stops at 97 % of its track and the VCA clicks as each note starts. From
// model 2 the plugin ships this unit with TM3 at the service notes' 2.0 ms (its factory trims), not at
// the fitted ring below; tb303render --unit is the unit as fitted.
constexpr int kLatestModel = 4;
inline Calibration unitCalibration(int model = kLatestModel)
{
	Calibration c;
	c.vcfRingHz = 400;        // TM3 at a 2.5 ms ring, the slow end of the service tolerance
	c.q21Beta = 385;
	c.megPeakV = 9.3;
	c.decayPotOhms = 860e3;   // within a 1M pot's tolerance
	// The A-taper pots as two straight segments: CUT OFF and ENV MOD 21.5 % of the track at mid
	// rotation, DECAY 14 %.
	c.taperAMid = 0.215;
	c.taperAShape = 1;
	c.decayTaperMid = 0.14;
	c.decayTaperShape = 1;
	// Pin 1 80 mV lower against Q31's V_EB (both within their spreads): the VCA opens within
	// ~1.5 ms of the sound starting, as on Din Sync's and acidvoice.com's units, not over ~8 ms.
	c.pin1ShiftV = -0.08;
	// The VCA's output saturates ~1 V either side of its bias, a fifth of the reverse-engineered
	// chip's swing: both real units flatten their loudest accents so (plain notes don't reach it).
	c.vcaSwing = 0.2;
	// VR4-B, RESONANCE's second gang, 25 % under its 50k (a carbon track's tolerance): the accent
	// sweep charges C13 faster and reaches as high as acidvoice.com's unit's (it was 1.3-2.3
	// semitones short), and Din Sync's accented notes' first 150 ms come closer too.
	c.vr4bOhms = 37.5e3;
	if (model >= 2) {
		// Every knob against its dial, fitted to both measured units (docs/model.md, "The knobs
		// against their dials"): CUT OFF's, RESONANCE's and ACCENT's tracks start ~16-18 % into the
		// knob's turn, DECAY's at once (ENV MOD's: below); RESONANCE's and ACCENT's end at 90 and 84 %.
		// Refitted with them (Din Sync's 400 notes, score 4.89 -> 3.75): CUT OFF's law (and ENV MOD's
		// until its own, below), DECAY's, and TM3 at a 2.65 ms ring at the knob's centre (Adolf's: 2.7 ms).
		c.vcfRingHz = 376.7;
		c.taperAMid = 0.2424;
		c.decayTaperMid = 0.178;
		c.cutoffDialLow = 0.18;
		c.resDialLow = 0.18;
		c.resDialHigh = 0.90;
		c.accentDialLow = 0.16;
		c.accentDialHigh = 0.84;
		// The resonance near the top of the range: both measured units' whistle at 10-16 kHz (every
		// knob 100 %) stands 4-6 dB under the schematic's, which SPICE and the model agree on, while
		// at low cutoffs full RESONANCE matches within 0.1 dB. Fitted to Din Sync's note (score
		// 3.75 -> 3.69); mechanism not known.
		c.resLossI = 1.1e-3;
		// The accent at CUT OFF 0, too dark on all three real units: refitted with Din Sync's 400 notes
		// and both units' accents (score 3.69 -> 3.64, the accent's brightness 13.9 -> 12.7 dB RMS):
		// the sweep's R72 14 % under its 100k, the MEG's peak 9.58 V. What is left (its 30-120 ms, 10-18 dB dark) no part on the schematic gives.
		c.r72Ohms = 86e3;
		c.megPeakV = 9.583;
		// The hiss a note carries: both units' notes hiss white, 14 dB over the recordings' floor between
		// notes (Adolf's; the VCA lets it through with the note), at the same level against the note on
		// both (within 1 dB at 2-16 kHz) with 16 nV/sqrt(Hz) at the BA662's input.
		c.vcaNoiseNv = 16;
		// ENV MOD against its dial, apart from CUT OFF's (Din Sync's plain notes at full RESONANCE rang 3-4.5
		// semitones high at ENV MOD 25-50 % and every knob near half was 4-8 dB too bright at 0.6-3.2 kHz on
		// Din Sync's and ADSR Sounds' units): fitted to the A/B scan's measures on Din Sync's and Adolf's
		// scenes, its track starts 16 % into the knob's turn and ends at 90 %, as CUT OFF's, RESONANCE's and
		// ACCENT's do, with the A law's printed 15 % at mid.
		c.envModTaperMid = 0.15;
		c.envModDialLow = 0.16;
		c.envModDialHigh = 0.90;
		// The accent sweep at high RESONANCE, too high on both measured units with model 1's VR4-B
		// (Din Sync's accents at RESONANCE 100 % 5.5-7.5 semitones over the recording in their first
		// 50 ms): VR4-B back at its printed 50k and C13 20 % over its 1 uF (an electrolytic's
		// tolerance) bring them to 2.2-4 semitones, and Adolf's from 4-6.5 to 1.5-4.
		c.vr4bOhms = 50e3;
		c.c13UF = 1.2;
	}
	if (model >= 3) {
		// Where the VCA saturates no longer follows VOLUME. Models 1 and 2 took a fifth of the top the
		// output's load allows, and that top falls with VOLUME's load (5.4 V at VOLUME 7 and under, 4.7 V
		// at 10): accents flattened at 1.08 V up to VOLUME 7 and at 0.94 V at 10, so a loud accent stood
		// ~1 dB less over the plain notes at full VOLUME. No unit shows that, and one played at VOLUME 10
		// doesn't flatten at all. It is the chip's own now, ahead of its load: 1.09 V, where it was fitted
		// (Din Sync's unit, VOLUME 6).
		c.vcaSatV = 1.09;
		// ACCENT's track from 5 to 95 % of the knob's turn (model 2: 16 to 84 %). Model 2's law was fitted
		// to the accents' level at RESONANCE 0 with every unit at the shipped VCA; with each unit's own
		// (where it flattens, its accent current) it was too steep near the top: a fourth unit's ACCENT
		// sweep, every position at RESONANCE 10, has its accent's sweep peak 3.5-4 semitones under
		// model 2's at 8 and 9, as Din Sync's at every knob 75 and 100 % (ACCENT 75 % 2.7-2.9 semitones
		// under). Fitted to the three units' accents together (docs/model.md, "ACCENT's law").
		c.accentDialLow = 0.05;
		c.accentDialHigh = 0.95;
		// RESONANCE's wipers stop at 97 % of their track at the end of the turn. Model 2 went to the end:
		// full RESONANCE rang longer than on all three measured units (the plain notes' Q, cycle by cycle,
		// with the ring matched: a user's unit +5 %, Din Sync's +8 %, Adolf's +9 to +41 % from CUT OFF 0
		// to 8). With the stop: -3 %, -1 %, -12 to +13 %. Which part does it isn't known (a 50k pot's end
		// at 1.5k would; docs/model.md, "Full RESONANCE (model 3)"). It costs the whistle at the top of
		// the range: with every knob at 100 %, 4-16 kHz stands 3-5 dB under Din Sync's (was within 0-2).
		// Model 2's loss there stays: without it that wins back ~1 dB, but Din Sync's 168 A/B scenes and
		// ADSR Sounds' 12 move further from their recordings.
		c.resTrackMax = 0.97;
		// The click at each note's start. The units' plain notes open with a 0.2 ms burst, 5-16 kHz, at every
		// CUT OFF, even where the filter passes no highs; Whittle found it "inside the VCA chip when there is a
		// sudden positive change in its control signal on pin 1" (his ECO-07). A static OTA can't make it. The
		// chip's mirrors turning on from rest do: SPICE's transistor-level BA662 (tools/spice/ba662.lib) gives
		// the same spike at the same moment, ~20 dB smaller with its generic devices. Sized to the units: the
		// burst against the note within ~3 dB on Din Sync's, Adolf's and the RE-303's (docs/model.md, "The
		// VCA's turn-on click"); the leak (about a nanoamp) empties the nodes between a pattern's
		// notes, as the units click as much in a pattern as on a single note.
		c.vcaPnpNodePf = 20;
		c.vcaNpnNodePf = 7;
		c.vcaNodeLeakGOhm = 1;
	}
	if (model >= 4) {
		// CUT OFF opens from the start of its turn. Models 2 and 3 left its first 18 % dead: fitted to the
		// measured units at CUT OFF 0, 25, 50, 75 and 100 %, which can't tell a dead start from a slow
		// one, while a unit recorded at every dial position (0-10) opens from 0. The pot's first quarter
		// is a segment of its own, straight from the stop to where the track is at 25 %: every recorded
		// position unchanged, the filter rising over the first quarter instead of standing still.
		c.cutoffDialStart = 0.25;
		// C62 charged as the circuit charges it (megCircuit above): the MEG's peak follows the note
		// before. Within ~0.5 % of SPICE's peak on a first note, in a run, after and on an accent.
		c.megCircuit = 1;
		// VR4-A's wiper with its two loads (resWiperLoads above): the lows at mid RESONANCE stood 0.1-0.5 dB
		// over SPICE's, and a note's start that much too dark on the units recorded there; now within 0.15 dB at
		// 65 Hz and up.
		c.resWiperLoads = 1;
		// Q11's limit and Q9's base current as the circuit has them (converterCircuit above): the filter opened up
		// to 2.6 semitones short of SPICE's at the top of ENV MOD and accent sweeps.
		c.converterCircuit = 1;
		// The saw's flyback carried over the sample it ends in (resetCarried above).
		c.resetCarried = 1;
		// Q12's bias node with its capacitor (q12BiasNode above): 0.2-0.5 dB more at 30 Hz, as SPICE has it.
		c.q12BiasNode = 1;
	}
	return c;
}

// How high CUT OFF reaches with calibration c: the ladder's ring at full CUT OFF, at rest (no env
// mod, MEG or accent), TM3 set as c calibrates it. The plugin's probe reads the same.
double fullCutOffHz(const Calibration &c);

// The 303's main board from the CPU latch onwards: pitch DAC and slide, VCO and wave
// shaper, VCF, the envelope and accent circuits, VCA and output stage. Runs internally at
// 2, 4 or 8 times the host rate (whichever lands at or above 176.4 kHz) and decimates.
class Voice {
public:
	Voice();
	~Voice();
	void prepare(double hostRate);
	void reset();
	void setControls(const Controls &c) { m_controls = c; }
	const Controls &controls() const { return m_controls; }
	void setCalibration(const Calibration &c);
	const Calibration &calibration() const { return m_cal; }

	// CPU lines. `triggers` increases when a note starts with GATE raised; if it changed
	// without GATE falling in between, the gate is dropped for one control step so the
	// envelopes restart (two MIDI notes touching end to start).
	void setLines(const CpuLines &lines, unsigned triggers);

	// Renders n host-rate samples. Output is the OUTPUT jack voltage / 2.72 V. Given tap buffers
	// (n samples each), also the volts at two check points, one sample per host sample: s1 the
	// WAVEFORM switch's common (the saw at Q28's source, or the square), tp6 the VCF output (AC).
	void render(float *out, int n, float *s1 = nullptr, float *tp6 = nullptr);

	// For the tools only (tb303render's per-note "phase"): moves the free-running VCO to p (0-1 through
	// its falling ramp) at once. The plugin never calls it: on the unit where the cycle stands when a
	// note starts is chance.
	void setVcoPhase(double p);

	double internalRate() const { return m_rate; }
	double latencySamples() const;

	// Probes for the editor and tests, updated each render.
	struct Probe {
		double cvVolts = 0, vcoHz = 0, vcfHz = 0, meg = 0, veg = 0, gate = 0, accentSweep = 0;
		// Every iterative solve since prepare(), by solver (solver_stats.h) and all together, and
		// how many times a non-finite output made the voice restart its circuit (render()).
		SolverStats solvers[kSolverCount];
		SolverStats solver;
		long restarts = 0;
	};
	Probe probe() const;

	struct Impl;

private:
	Controls m_controls;
	Calibration m_cal;
	CpuLines m_lines;
	unsigned m_triggers = 0;
	bool m_retrigger = false;
	bool m_needsReset = false, m_inWarmup = false;
	long m_restarts = 0;
	double m_hostRate = 44100, m_rate = 176400;
	int m_factor = 4;
	Decimator m_decimator;
	std::vector<float> m_work;
	std::unique_ptr<Impl> m_impl;
};

} // namespace tb303
