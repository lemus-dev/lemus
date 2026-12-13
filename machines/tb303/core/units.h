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
enum class Unit : int { Factory = 0, DinSync, Adolf, AcidvoiceTb303, KT, AcidvoiceRe303, Count };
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
		 2.875, 2088, 0, 2},
		{"Adolf's", "Adolf's TB-303, played through the record set: bass lines, knob sweeps and accents at stated knobs.",
		 2.721, 2218, -3.1, 2.00146},
		{"acidvoice.com's", "acidvoice.com's TB-303, from its test clips: plain and accented notes at CUT OFF 0, 60 and 100 %.",
		 2.493, 2410, -3.9, 2},
		{"KT's", "A user's TB-303 (its CUT OFF range modded lower), recorded at every RESONANCE and ACCENT position 0-10.",
		 2.388, 2329, 0, 2},
		{"acidvoice.com's RE-303", "acidvoice.com's RE-303, a replica of the TB-303's boards: one pattern at 16 knob settings, saw and square.",
		 2.205, 2299, 3.1, 2},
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
		// 168 scenes (every knob at 0-100 %, saw and square): 4.00 -> 1.75 dB at Factory, 142 closer, 6 further
		// (the worst +1.4). CUT OFF's track 22-96 % of the turn, RESONANCE's 20-86 %, ACCENT's 11-89 % and ENV
		// MOD's 13-89 %, its loud accents flattening a little sooner with 14 % less accent current, the accent
		// sweep's VR4-B and R72 within their tolerance, the VCA quicker to open.
		// RESONANCE's stop held at model 3's (its full-RESONANCE ring measured; docs/units.md).
		c.vcaSatV = 0.9083;
		c.r119Ohms = 54408;
		c.r120Ohms = 25468;
		c.accentDialLow = 0.11;
		c.accentDialHigh = 0.89;
		c.c13UF = 1.197;
		c.megPeakV = 9.607;
		c.decayPotOhms = 866.4e3;
		c.envModDialLow = 0.13;
		c.envModDialHigh = 0.8925;
		c.pin1ShiftV = -0.13;
		c.cutoffDialLow = 0.225;
		c.cutoffDialHigh = 0.955;
		c.resDialLow = 0.195;
		c.resDialHigh = 0.855;
		c.vr4bOhms = 42.87e3;
		c.r72Ohms = 91.16e3;
		break;
	case Unit::Adolf:
		// 34 scenes (the record set's bass lines, sweeps and accents): 3.84 -> 1.61 dB at Factory with each note at
		// its recording's phase (docs/units.md; 1.72 at the tool's own); CUT OFF's track ends at 97 % of the turn,
		// ACCENT's starts at once, 9 % less accent current. Its loud
		// accents flatten at 0.7 V (measured on them; the fit went to 0.5 V with 20 % less accent current,
		// 0.13 dB closer), its accent sweep slower, the MEG's peak higher, the VCA quicker to open.
		// RESONANCE's stop held at model 3's (its full-RESONANCE ring measured; docs/units.md).
		c.vcaSatV = 0.7;
		c.r119Ohms = 51848;
		c.r120Ohms = 24269;
		c.accentDialLow = 0.0075;
		c.accentDialHigh = 0.9425;
		c.c13UF = 1.452;
		c.megPeakV = 9.872;
		c.decayPotOhms = 800e3;
		c.envModDialLow = 0.065;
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
	case Unit::KT:
		// 23 clips (every RESONANCE and ACCENT position 0-10): 4.20 -> 0.43 dB at Factory with each note at its
		// recording's phase, all closer (docs/units.md). Its loud accents flatten later, RESONANCE's track from 8 %
		// of the turn and its stop at 96 %, ACCENT's from 11 %, VR4-B 11 % under its 50k, 10 % more accent
		// current, the MEG's peak lower, the VCA quicker.
		c.r119Ohms = 42604;
		c.r120Ohms = 19942;
		c.c13UF = 1.196;
		c.vcaSatV = 1.57;
		c.accentDialLow = 0.11;
		c.accentDialHigh = 0.9463;
		c.resTrackMax = 0.9625;
		c.megPeakV = 9.209;
		c.pin1ShiftV = -0.11;
		c.resDialLow = 0.08;
		c.vr4bOhms = 44.52e3;
		c.r72Ohms = 91.24e3;
		c.megCapUF = 1.04;
		break;
	case Unit::AcidvoiceRe303:
		// 32 clips (one pattern at 16 knob settings, saw and square): 2.72 -> 1.11 dB at Factory with each note at
		// its recording's phase, 28 closer, none further (docs/units.md). A replica's own pots: CUT OFF's track
		// 12-96 % of the turn, RESONANCE's 9-84 %, ACCENT's and ENV MOD's end sooner, DECAY's runs short; 12 % less
		// accent current, VR4-B 21 % under its 50k.
		c.vcaSatV = 0.7633;
		c.r119Ohms = 53113;
		c.r120Ohms = 24861;
		c.accentDialLow = 0;
		c.accentDialHigh = 0.86;
		c.resTrackMax = 0.9944;
		c.megPeakV = 9.489;
		c.decayPotOhms = 811.3e3;
		c.envModDialLow = 0.17;
		c.envModDialHigh = 0.8925;
		c.pin1ShiftV = -0.13;
		c.cutoffDialLow = 0.12;
		c.cutoffDialHigh = 0.955;
		c.resDialLow = 0.09;
		c.resDialHigh = 0.84;
		c.vr4bOhms = 39.69e3;
		c.r72Ohms = 96.63e3;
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
