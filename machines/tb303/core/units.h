#pragma once

#include "trims.h"
#include "voice.h"

#include <algorithm>
#include <cmath>

namespace tb303 {

// The units SERVICE's UNIT row puts on the bench. Factory is the unit Lemus plays (unitCalibration,
// at the service notes' trims). The others are real TB-303s (and one replica) whose owners recorded
// them, each fitted to its own recordings: the trimmers as the unit was found, and the parts the
// schematic leaves open, each within its tolerance (docs/units.md, private/tb303/reference/units/).
// Choosing one turns the trimmers to where that unit had them; its parts SERVICE doesn't show come
// with it (applyUnitParts). A session keeps its unit: a change to a fitted unit's parts goes in a
// new model version, as any change to the sound does.
enum class Unit : int { Factory = 0, DinSync, Adolf, AcidvoiceTb303, Kai, AcidvoiceRe303, Count };
constexpr int kUnitCount = int(Unit::Count);

struct UnitDef {
	const char *name;    // as the UNIT row shows it
	const char *about;   // one line: what the unit is and what its owner recorded
	double ringMs;       // TM3: its ring at cutoff centre (the service notes' 2.0 ms trimmed)
	double fullCutOffHz; // VR3's law, as the plugin's FULL CUT OFF reads it (at the factory's TM3)
	double tuneCents;    // TM4: TUNING centre against 110 Hz
	double octave;       // TM5: C' against C (2.000 trimmed)
};

inline const UnitDef &unitDef(Unit u)
{
	static const UnitDef defs[kUnitCount] = {
		{"Factory", "A TB-303 as Roland trimmed it: the service notes' 2.0 ms ring and 110 Hz, every part as printed or typical.",
		 2.0, 2300, 0, 2},
		{"Din Sync's", "Din Sync's TB-303, recorded note by note at every knob 0, 25, 50, 75 and 100 %, saw and square (400 notes).",
		 2.875, 2144, 0, 2},
		{"Adolf's", "TB-303 #275000, played through the record set: bass lines, knob sweeps and accents at stated knobs.",
		 2.721, 2218, -3.1, 2.00146},
		{"acidvoice.com's", "acidvoice.com's TB-303, from its test clips: plain and accented notes at CUT OFF 0, 60 and 100 %.",
		 2.493, 2410, -3.9, 2},
		{"Kai's", "A user's TB-303 (its CUT OFF range modded lower), recorded at every RESONANCE and ACCENT position 0-10.",
		 2.388, 2329, 0, 2},
		{"acidvoice.com's RE-303", "acidvoice.com's RE-303, a replica of the TB-303's boards: one pattern at 16 knob settings, saw and square.",
		 2.205, 2243, 3.1, 2},
	};
	return defs[std::clamp(int(u), 0, kUnitCount - 1)];
}

// The unit's own parts over c, the model's unit: everything SERVICE doesn't turn. Factory leaves c
// as it is.
inline void applyUnitParts(Unit u, int model, Calibration &c)
{
	(void)model; // every fitted unit is fitted on model 3's circuit
	switch (u) {
	case Unit::Factory:
	case Unit::Count:
		break;
	case Unit::DinSync:
		// 168 scenes (every knob at 0-100 %, saw and square): 4.00 -> 1.84 dB at Factory, 141 closer, 5 further
		// (the worst +1.5). CUT OFF's track 22-96 % of the turn, ACCENT's 11-90 % and ENV MOD's 13-89 %, its
		// loud accents flattening a little sooner with 14 % less accent current, the VCA quicker to open.
		// RESONANCE's stop held at model 3's (its full-RESONANCE ring measured; docs/units.md).
		c.vcaSatV = 0.9083;
		c.r119Ohms = 54408;
		c.r120Ohms = 25468;
		c.accentDialLow = 0.11;
		c.accentDialHigh = 0.905;
		c.c13UF = 1.257;
		c.megPeakV = 9.607;
		c.decayPotOhms = 866.4e3;
		c.envModDialLow = 0.13;
		c.envModDialHigh = 0.8925;
		c.pin1ShiftV = -0.12;
		c.cutoffDialLow = 0.225;
		c.cutoffDialHigh = 0.955;
		break;
	case Unit::Adolf:
		// 34 scenes (the record set's bass lines, sweeps and accents): 3.81 -> 1.75 dB at Factory, 26 closer, 1
		// further (+0.7); CUT OFF's track ends at 97 % of the turn. Its loud
		// accents flatten at 0.7 V (measured on them; the fit went to 0.5 V with 20 % less accent current,
		// 0.13 dB closer), its accent sweep slower, the MEG's peak higher, the VCA quicker to open.
		// RESONANCE's stop held at model 3's (its full-RESONANCE ring measured; docs/units.md).
		c.vcaSatV = 0.7;
		c.accentDialLow = 0.0525;
		c.accentDialHigh = 0.9425;
		c.c13UF = 1.452;
		c.megPeakV = 9.872;
		c.decayPotOhms = 800e3;
		c.envModDialLow = 0.05;
		c.envModDialHigh = 0.885;
		c.pin1ShiftV = -0.135;
		c.cutoffDialHigh = 0.97;
		break;
	case Unit::AcidvoiceTb303:
		// Three clips (CUT OFF 0, 60 and 100 %, RESONANCE and ACCENT full): the long-term spectrum 3.70 ->
		// 2.63 dB from them at Factory. Its loud accents flatten sooner, its accent sweep runs slower.
		c.vcaSatV = 0.6089;
		c.c13UF = 1.492;
		c.resTrackMax = 0.9775;
		break;
	case Unit::Kai:
		// 23 clips (every RESONANCE and ACCENT position 0-10): 4.30 -> 0.70 dB at Factory, all closer. Its loud
		// accents flatten much later, with 9 % less accent current into the VCA (R119 / R120 together with
		// C36 / D27), ACCENT's track from 8 % of the turn, the MEG's peak lower, the VCA quicker to open.
		c.r119Ohms = 51817;
		c.r120Ohms = 24255;
		c.c13UF = 1.196;
		c.vcaSatV = 2.072;
		c.accentDialLow = 0.08;
		c.accentDialHigh = 0.9463;
		c.resTrackMax = 0.9775;
		c.megPeakV = 9.209;
		c.pin1ShiftV = -0.11;
		break;
	case Unit::AcidvoiceRe303:
		// 32 clips (one pattern at 16 knob settings, saw and square): 2.68 -> 1.29 dB at Factory, 21 closer, none
		// further. A replica's own pots: CUT OFF's track 14-96 % of the turn, ACCENT's and ENV MOD's end sooner,
		// DECAY's runs short; 12 % less accent current.
		c.vcaSatV = 0.7633;
		c.r119Ohms = 53113;
		c.r120Ohms = 24861;
		c.accentDialLow = 0;
		c.accentDialHigh = 0.875;
		c.resTrackMax = 0.9944;
		c.megPeakV = 9.489;
		c.decayPotOhms = 811.3e3;
		c.envModDialLow = 0.065;
		c.envModDialHigh = 0.8925;
		c.pin1ShiftV = -0.13;
		c.cutoffDialLow = 0.135;
		c.cutoffDialHigh = 0.955;
		break;
	}
}

namespace trims {
// The trimmers' rotations that give a unit's readings (TM5 and TM6 trimmed, TM4 then for its tuning).
inline double tm5For(double octave)
{
	double lo = 0, hi = 1; // width rises clockwise
	for (int i = 0; i < 60; ++i) {
		const double m = 0.5 * (lo + hi);
		Trims t;
		t.tm5 = m;
		(std::exp2(vcoScale(t)) < octave ? lo : hi) = m;
	}
	return 0.5 * (lo + hi);
}
inline double tm4For(double cents, double tm5)
{
	double lo = 0, hi = 1; // pitch rises clockwise
	for (int i = 0; i < 60; ++i) {
		const double m = 0.5 * (lo + hi);
		Trims t;
		t.tm5 = tm5;
		t.tm4 = m;
		(tuneCents(t) < cents ? lo : hi) = m;
	}
	return 0.5 * (lo + hi);
}
} // namespace trims

} // namespace tb303
