#pragma once

#include "circuit.h"
#include "lines.h"
#include "oversampler.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace tr606 {

// The voice board's sections, each one netlist: the toms share theirs (their noise VCA is
// common), as do the open and closed hats (one high-pass and LEVEL).
enum class Section : uint8_t { BD, SD, Toms, CY, Hats, Count };
constexpr int kSections = int(Section::Count);
constexpr Section sectionOf(Voice v)
{
	switch (v) {
	case Voice::BD: return Section::BD;
	case Voice::SD: return Section::SD;
	case Voice::LT:
	case Voice::HT: return Section::Toms;
	case Voice::CY: return Section::CY;
	default: return Section::Hats;
	}
}

// The panel's knobs as pot rotations, 0 (fully anticlockwise) to 1.
struct Controls {
	double accent = 0.5;   // VR2 AC LEVEL
	double bdLevel = 0.7;  // VR3
	double sdLevel = 0.7;  // VR4
	double tomLevel = 0.7; // VR5 L,H TOM
	double cyLevel = 0.7;  // VR6
	double hatLevel = 0.7; // VR7 O,C HIHAT
	double volume = 0.7;   // VR8 POWER/VOLUME
};

// The trims and the part values a unit's schematic leaves open or its production changed. The
// defaults are the service notes' nominal unit at the target revision (docs/research.md, S/N
// 161000 on); unitCalibration() is the one Lemus plays.
struct Calibration {
	// The six metal oscillators (IC16: R226/C99, R225/C98, R224/C97, R244/C107, R245/C108,
	// R246/C109): T = 0.291 RC, high half the period, as both reference units' line spectra show
	// (the HD14584B's thresholds about 0.35 V apart, centred on its 4.8 V rail: inside the data
	// sheet's 0.10-1.0 V; its typical 2.7 and 2.1 V would give T = 0.483 RC, high 48 %: docs/circuit/metal.md).
	std::array<double, 6> metalHz{336.9, 731.2, 1041.3, 409.1, 511.4, 609.3};
	double metalDuty = 0.5;
	double noiseRms = 0.130; // the noise trim: TP-4 at 130 mV rms (S1 p8), with TM3 at tm3
	// TM3's rotation (the noise generator's gain trimmer, 10k B), 0-1: the factory's trim, where
	// TP-4 reads noiseRms. Turned off it, IC10b's gain moves (1 + 1M / (22k + TM3)) and TP-4 with it.
	double tm3 = 0.5;
	bool lateCymbal = true;  // R226 680k (from S/N 148400); false: 330k
	bool lateNoise = true;   // IC10 uPC4558C (from S/N 159500); false: NJM2904D
	// Part values a netlist takes as .param, by "section.param" ("bd.r59"): a fitted unit's values
	// where they differ from the schematic's (docs/model.md, "Calibration").
	std::map<std::string, double> parts;
};
Calibration unitCalibration();

// The TR-606's voice board: the common trigger and accent, the noise generator and the metallic
// source, the five sections and the mixer, each run sample by sample from its netlist
// (core/netlists/; tools/spice for the SPICE comparisons). Runs at the host rate times 2 (88.2 or
// 96 kHz), times 1 at 88.2 kHz and up, and decimates; the metallic source, the cymbal, the hats,
// the snare and the mixer twice as fast again below 150 kHz.
class VoiceBoard {
public:
	VoiceBoard();
	~VoiceBoard();
	void prepare(double hostRate);
	void reset(); // every circuit at its operating point, warmed up (a new instance: a 606 that is on)
	// POWER switched on: every capacitor discharged.
	void coldStart();

	void setControls(const Controls &c);
	const Controls &controls() const { return m_controls; }
	void setCalibration(const Calibration &c);
	const Calibration &calibration() const { return m_cal; }

	// The CPU's lines: its trigger port (PI2) and the instrument data held on PE/PF (kBit*), from
	// the next sample.
	void setLines(bool trigger, uint16_t data);

	// Renders n host-rate samples of the OUTPUT jack, in volts / kVoltsFullScale. tclk: per host
	// sample, nonzero where the tempo oscillator gives its pulse to the open hat's shut-off (IC1
	// pin 10, once a period), or null for none. 1.41 V is full scale: the loudest voice at the
	// default knobs (the cymbal, plain) peaks at -6 dBFS (RULES.md, the level standard).
	static constexpr double kVoltsFullScale = 1.41;
	void render(float *out, int n, const uint8_t *tclk = nullptr);

	// Each section's output (its LEVEL pot's wiper) at the last internal sample, and whether its
	// circuit is running.
	double sectionOut(Section s) const;
	bool sectionAwake(Section s) const;
	bool asleep() const; // nothing running: the output is the settled mixer's
	// Any board signal by name ("trig", "acc", "hi", "jack.bd", "bd.res"), for tools; -1e9 if none.
	double signal(const std::string &name) const;
	double internalRate() const { return m_rate; }
	int factor() const { return m_factor; }
	// What TP-4 reads (volts rms) for a noiseRms of 1, with TM3 at the factory's trim.
	double tp4PerNoiseRms() const;
	// What TP-4 reads (volts rms) with TM3 where the calibration has it (SERVICE's procedure).
	double tp4Rms() const;

	// What each circuit's solver did since prepare(), for tools: one entry per netlist, with its
	// section (or kCommonUnit for the trigger, noise and metal source, kMixUnit for the mixer). A
	// step whose Newton solve fails at every step size is accepted as it stands and counted
	// (stats.failures): tools/corners checks there are none over the controls' extremes.
	static constexpr int kCommonUnit = kSections, kMixUnit = kSections + 1;
	struct SolverStats {
		int unit = 0;
		std::string name;
		circuit::Circuit::Stats stats;
	};
	std::vector<SolverStats> solverStats() const;
	std::string blockReport() const; // tools: each circuit's steps, Newton iterations, linear steps
	// tools (TR606_PROFILE): each circuit's name and its stepping time so far, in seconds
	std::vector<std::pair<std::string, double>> profile() const;

	struct Impl;

private:
	Controls m_controls;
	Calibration m_cal;
	double m_hostRate = 48000, m_rate = 96000;
	int m_factor = 2;
	Decimator m_decimator;
	std::vector<float> m_work;
	std::unique_ptr<Impl> m_impl;
};

} // namespace tr606
