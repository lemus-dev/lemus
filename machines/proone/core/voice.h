// The Pro-One's analog board (SD112 and the analog half of SD121): from the DAC, GATE and TRIG to
// the AUDIO OUT jack. docs/model.md describes the model block by block; docs/circuit/ the circuit.
#pragma once

#include "board.h"
#include "controls.h"
#include "solver_stats.h"

#include <cstdint>
#include <memory>

namespace proone {

class Voice {
public:
	Voice();
	~Voice();
	void prepare(double hostRate);
	void reset();
	// Asleep (core/machine.h): reset() but for the filter envelope, which on the unit goes on
	// releasing behind the closed VCA and sets where the next note's filter starts; slept() takes
	// it through the time asleep on waking.
	void sleep();
	void slept(double seconds);
	void setControls(const Controls &c);
	void setWheels(const Wheels &w);
	void setJacks(const Jacks &j);
	// Drift (core/machine.h): each oscillator's frequency off tuned, in cents, and the board's
	// temperature, kelvin from where it was tuned (the filter's control scale). Kept across reset().
	void setDrift(double centsA, double centsB, double kelvin);
	// For tools: the CEM3320's own noise off (proonecorners: noise from the model's intended sources
	// isn't a solver's failure).
	void setFilterNoise(bool on);
	// The noise sources' streams (the noise generator's, the CEM3320's), reseeded now and at each
	// reset(); 0 gives the fixed streams the tools use.
	void setSeed(uint64_t seed);

	// One host-rate sample: reads the board's DAC code, GATE and TRIG; puts the clock on its T1;
	// takes AUDIO IN's voltage; returns the AUDIO OUT jack's voltage times kOutputScale.
	float tick(Board &board, double audioIn, bool clkIn = false); // clkIn: GATE/CLK IN is high

	// AUDIO OUT volts to sample value [chosen: no recording gives the unit's absolute level]: 0 dBFS
	// = 7 V peak, the Lemus level for a monophonic instrument (RULES.md): a note of the default sound
	// (C4, velocity 100) at -18.3 dBFS RMS over its first second, its peaks at -10.9 dBFS (a
	// filtered saw's crest is 7.4 dB: the RMS is the measure). A full saw at MIX 10 and VOLUME 10
	// (about 4.7 V peak) peaks near -3.4 dBFS; the loudest A/B scenes (self-oscillation) at
	// -2.4 dBFS; every source at 10 with the filter open passes full scale (+1.3 dBFS), as the
	// output stage's +-13 V does.
	static constexpr double kOutputScale = 1 / 7.0;

	// Settled to silence: the gate low, both envelopes run down, the output quiet. The machine then
	// skips the model and puts out exact zeros until something changes.
	bool quiet() const;
	double latencySamples() const;

	struct Probe {
		double cv = 0, oscAHz = 0, oscBHz = 0, cutoffHz = 0, filtEnv = 0, ampEnv = 0, lfo = 0;
		double pwA = 0, pwB = 0, lfoHz = 0, glide = 0, v12 = 0, iCr = 0, vcaIn = 0;
		SolverStats solver; // every iterative solve since prepare() (solver_stats.h)
	};
	Probe probe() const;

	struct Impl;

private:
	std::unique_ptr<Impl> m;
};

} // namespace proone
