#pragma once

#include "circuit.h"
#include "oversampler.h"
#include "solver_stats.h"

#include <array>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace minimoog {

// The panel, as pot rotations (0 fully anticlockwise .. 1 fully clockwise) and switch positions.
struct Controls {
	// CONTROLLERS
	double tune = 0.5;       // TUNE (R1)
	double glide = 0;        // GLIDE (R2)
	double modMix = 0;       // MODULATION MIX (R3): 0 OSC. 3, 1 NOISE
	bool oscMod = false;     // OSCILLATOR MODULATION
	bool osc3Kbd = true;     // OSC. 3 CONTROL (on: the keyboard controls oscillator 3)
	// OSCILLATOR BANK
	std::array<int, 3> range{3, 3, 3}; // RANGE: 0 LO, 1 32', 2 16', 3 8', 4 4', 5 2'
	std::array<int, 3> wave{2, 2, 2};  // WAVEFORM: 0 triangle, 1 shark tooth (osc 3: reverse saw), 2 saw, 3 square, 4 wide, 5 narrow
	double freq2 = 0.5, freq3 = 0.5;   // OSCILLATOR-2/3 FREQUENCY
	// MIXER
	std::array<double, 3> vol{1, 0, 0};
	std::array<bool, 3> on{true, false, false};
	double volNoise = 0, volExt = 0;
	bool onNoise = false, onExt = false;
	bool noisePink = false; // NOISE: off WHITE, on PINK
	// MODIFIERS
	double cutoff = 0.5, emphasis = 0, amount = 0;
	bool filterMod = false, kbd1 = false, kbd2 = false;
	double fAttack = 0, fDecay = 0.5, fSustain = 0.5;
	double lAttack = 0, lDecay = 0.5, lSustain = 1;
	// OUTPUT
	double volume = 0.7;
	bool mainOut = true;
	bool a440 = false;
	double phones = 0.5; // PHONES VOLUME
	// A cable from PHONES into EXT SIGNAL INPUT (not a panel control: the owners' feedback patch,
	// through EXTERNAL INPUT VOLUME and the MIXER's EXT into the filter).
	bool phonesToExt = false;
	// The circuits' own noise (the filter board's hiss; docs/model.md, "Noise"). Always on in the
	// plugin, as on the unit (no setting); off only for tools (noiseless runs against ngspice and
	// the service checks: minimoogrender hiss=0).
	bool hiss = true;
	// The oscillators' slow drift (temperature: a common and a per-oscillator wander of a cent or
	// two over minutes, from tuned at power-on; docs/model.md). Always on in the plugin, as on the
	// unit (no setting); off only for tools (the service checks hold the oscillators where tuned:
	// minimoogrender drift=0).
	bool drift = true;
	// LEFT-HAND CONTROLLER
	bool decay = false; // DECAY
	bool glideOn = false; // GLIDE
};

// The trimmers' positions (the service manual's calibration) and the parts a unit's build leaves
// open. A new board takes them from its calibration; the tools set them to fit.
struct Trims {
	// The filter board's, set by tools/service/calibrate.py (SM 5.12-5.14, three rounds):
	double rng = 0.3917;   // R39 RANGE: EMPHASIS 10 at CUTOFF -1.1 zero-beats 440 Hz
	double scale = 0.3794; // R49 SCALE: the keyboard (KEYBOARD CONTROL 1+2) tracks 1 V/octave
	double regen = 0.6113; // R73 REGEN CAL: regeneration from EMPHASIS 7.75
	// R14 1ST VCA BAL, R12 2ND VCA BAL: SM 5.25 and 5.24's nulls of a 1 kHz square into EXT LOUDNESS
	// (-74.9 and -75.3 dB; the manual asks for -55 and -60)
	double bal1 = 0.5496, bal2 = 0.5445;
	double a440adj = 0.6204; // R68 A-440 ADJ: SM 5.7, 440.00 Hz at -7.6 dB (-8 +- 2)
	double noiseLevel = 0.9390; // R26 NOISE LEVEL: SM 5.27, white -2.8 dB and pink -7.3 dB (-5 +- 3)
	// The oscillator board's (old board), set by the calibration (SM Table 5-3): each oscillator's
	// RANGE (R11, R62, R109: frequency) and SCALE (R8, R60, R107) trimmers, and the shared octave
	// range trimmer R168. Positions as oscctl.cir's controls.
	// tools/service/calibrate.py --osc (two rounds): at 4' the A's 220.01 / 439.53 / 878.55 / 1760.16
	// Hz (oscillator 2, its FREQUENCY at mid: 220.01 / 439.53 / 878.55 / 1760.17; 3, its FREQUENCY at
	// mid and OSC. 3 CONTROL on: 220.01 / 439.49 / 878.46 / 1759.96).
	std::array<double, 3> oscFrq{0.5760, 0.5043, 0.6190};
	std::array<double, 3> oscScl{0.1427, 0.1427, 0.1425};
	double octave = 0.4567;
};

// The keyboard's 44 keys, F (key 0) to C (key 43); at 8' the low F is F2, MIDI note 41.
constexpr int kKeys = 44;
constexpr int kLowKeyNote = 41;

// The Minimoog's analog boards, each running from its netlist (core/netlists/, docs/circuit/),
// at an internal rate of 176.4-192 kHz (4x a 44.1/48 kHz host), decimated to the host rate:
// the keyboard circuit with the left-hand controller, the contour generators, the noise
// generator, the modulation mix amplifier, the filter board with the panel's mixer and control
// sum, and the oscillators. Mono: one output, HIGH OUTPUT's jack, volts / kVoltsFullScale.
class Board {
public:
	Board();
	~Board();
	void prepare(double hostRate);
	void setControls(const Controls &c);
	const Controls &controls() const { return m_controls; }
	void setTrims(const Trims &t);
	const Trims &trims() const { return m_trims; }
	// Keys, by key number (any integer: below 0 and above 43 extend the string past the keyboard's
	// ends, as MIDI notes off the 44 keys play). Contact timing as keyboard.md: the pitch contact,
	// then the trigger contact kContactDelay later; on release the reverse.
	void keyDown(int key);
	void keyUp(int key);
	void allKeysUp();
	void setPitchWheel(double w); // 0..1, 0.5 the detent
	void setModWheel(double w);   // 0..1
	// The rear's control inputs, for tools: a plug in FILTER CONTROL (volts at its tip), and in EXT
	// LOUDNESS (volts; NaN: no plug, the jack's normal contact feeds +10 V through R56).
	void setFilterControlIn(double volts);
	void setLoudnessIn(double volts);
	// The S-TRIG jack's contacts shorted (the service manual's shorting plug): the contour
	// generators triggered and held with no key down.
	void setSTrigger(bool shorted);
	// For tools (the service manual's checks), none of them in the plugin: a plug in the rear's
	// OSCILLATOR control input, the three oscillators' 1 V/octave jack (volts at its tip; 0 as
	// with no plug, the jack grounded); a sine source in EXT SIGNAL INPUT (peak volts at its tip,
	// behind 600 ohm, and frequency; a peak of 0 pulls the plug); a plug in PHONES (the manual's
	// monitor plug, unloaded: the headphone amplifier runs, signal("phones")).
	void setOscillatorIn(double volts);
	void setExtSignalIn(double peakVolts, double hz);
	// The host's audio in EXT SIGNAL INPUT (the plugin's side-chain, while the host routes something
	// to it): a plug in the jack, unless the PHONES cable is in (one jack, one plug: the cable wins).
	// render()'s `in` then carries it at the host rate, 0 dBFS = 1 V at the jack's tip (as the other
	// machines' audio inputs), raised to the board's rate by half-band interpolators.
	void setHostIn(bool plugged);
	void setPhonesPlugged(bool plugged);
	// Tools (MOOG_PROFILE=1): the seconds each partition has stepped for, every board together:
	// kbd, contour, noise, osc, modmix, vcf, vca, a440
	static void profileTotals(double out[8]);
	// The OVERLOAD lamp (the external input's pre-amplifier driven past about 1.2 V): 0..1.
	double overload() const;
	// Every circuit at its operating point (a unit that has been on a while), keys up.
	void reset();
	// The board's random streams (the hiss, the oscillators' noise and drift, the noise source) from
	// this seed, at the next reset() (the noise source at once): 0, the default, the tools' fixed
	// streams, so renders repeat; the plugin gives each instance and each power-on its own, so no two
	// units hiss or wander alike.
	void setSeed(uint64_t seed);
	// Asleep (the host not rendering, docs/model.md "Sleep"): the oscillators' drift goes on for n
	// host samples, in closed form, so a unit left a while comes back where its wander has taken it.
	void idle(int n);
	// The unit switched on: as reset(), then the oscillators' control paths and the filter board
	// start from discharged capacitors (docs/model.md, "Power").
	void powerOn();
	// The same when reset() has already run, with nothing else done to the board since (the
	// processor works the operating points out on another thread while POWER is off: they are
	// most of a power-on's cost, 150 million instructions, several blocks' time). The same to the
	// bit as powerOn().
	void powerOnPrepared();
	// True until the oscillators' -5 V reference has settled after powerOn() (about 2 s): the host
	// shouldn't sleep the board before that, or the power-on would resume later.
	bool poweringOn() const;
	// For tests: the host samples run so far, so one can start hours in.
	void setSampleCount(int64_t samples);
	// The contours' outputs (volts), as signal("fout") and signal("lout") without the lookup.
	double filterContour() const;
	double loudnessContour() const;


	// HIGH OUTPUT's volts at 0 dBFS: the level standard (RULES.md, "Behaviour"), the default sound's
	// C4 at -18 dBFS rms over its first second (-18.02; at 10 V it was -22.17, until 2026-12-03)
	static constexpr double kVoltsFullScale = 6.2;
	// the host's audio in EXT SIGNAL INPUT: 0 dBFS = 1 V peak at the jack's tip
	static constexpr double kHostInVolts = 1.0;
	// n host samples into out; in: the host's audio for setHostIn (n samples, or nullptr: silence)
	void render(float *out, int n, const float *in = nullptr);

	double internalRate() const { return m_rate; }
	int factor() const { return m_factor; }
	// A signal by name for tools ("kbd", "fout", "lout", "o", "out", "s", ...); NaN if none.
	double signal(const std::string &name) const;
	// What the iterative solves did since the board was made (solver_stats.h): every block's, and
	// the board's own (the reset's cut agreement, the oscillators' events); for tools, between
	// render()s. blockStats: each circuit's own statistics, by name ("filter.vcf", "oscctl2", ...).
	SolverStats solverStats() const;
	std::vector<std::pair<std::string, circuit::Circuit::Stats>> blockStats() const;
	// Each block's circuit, by the same names, for tools (tools/sparsegen).
	std::vector<std::pair<std::string, const circuit::Circuit *>> blockCircuits() const;

	struct Impl;

private:
	void setOscInputs(int k, double kbdV); // an oscillator's control inputs at its board pins
	void hostStep();                       // all that feeds the filter board, a host sample
	void driftStep(long n);                // the drift's random walks over n host samples
	void switchOn();                       // powerOn() after reset(): the capacitors that start discharged
	Controls m_controls;
	Trims m_trims;
	double m_hostRate = 48000, m_rate = 192000;
	int m_factor = 4;
	Decimator m_dec;
	std::vector<float> m_work;
	std::unique_ptr<Impl> m_impl;
};

} // namespace minimoog
