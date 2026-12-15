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
// with it (applyUnitParts). Factory v1 and v2 are Factory as the released models 1 and 2 had it
// (unitCalibration(1-2)): a session saved with Factory by one loads with its Factory vN, so it keeps
// its sound, and a released change to Factory's sound adds a row for the one it replaces. The real
// units play on the latest model: each is the closest fit we have of that unit, so it may move.
// Indices are the "unit" parameter's (and tb303render --unitfit's): new rows go at the end; the
// list shows them in kUnitOrder: the Factory rows, then the measured units by name.
enum class Unit : int { Factory = 0, DinSync, Adolf, AcidvoiceTb303, KT, AcidvoiceRe303, FactoryV2, FactoryV1, Count };
constexpr int kUnitCount = int(Unit::Count);
constexpr Unit kUnitOrder[kUnitCount] = {Unit::Factory,        Unit::FactoryV2, Unit::FactoryV1,
                                         Unit::Adolf,          Unit::AcidvoiceTb303 /* AV */,
                                         Unit::AcidvoiceRe303 /* AV-RE303 */, Unit::DinSync, Unit::KT};

// The model of the voice a unit plays on: Factory vN on model N, every other on the latest.
constexpr int unitModel(Unit u)
{
	return u == Unit::FactoryV1 ? 1 : u == Unit::FactoryV2 ? 2 : kLatestModel;
}
// Factory as model `model` had it: Factory vN for a released older model, else Factory itself.
constexpr Unit factoryOfModel(int model)
{
	return model <= 1 ? Unit::FactoryV1 : model == 2 ? Unit::FactoryV2 : Unit::Factory;
}
static_assert(kLatestModel == 3, "a new model, once the one before it is released, adds a Factory row for it");

struct UnitDef {
	const char *name;    // as the UNIT row shows it
	const char *about;   // one line: what the unit is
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
		{"Din Sync", "Din Sync's TB-303. Trims and parts as measured, the rest as Factory.",
		 2.875, 2088, 0, 2},
		{"Adolf", "Adolf's TB-303. Trims and parts as measured, the rest as Factory.",
		 2.800, 2069, -3.1, 2.00146},
		{"AV", "AV's TB-303. Trims and parts as measured, the rest as Factory.",
		 2.908, 2856, -2.5, 2.0319},
		{"KT", "A user's TB-303, its CUT OFF range modded lower. Trims and parts as measured, the rest as Factory.",
		 2.388, 2329, 0, 2},
		{"AV-RE303", "AV's RE-303, a replica of the TB-303's boards. Trims and parts as measured, the rest as Factory.",
		 2.532, 2635, 3.1, 2},
		{"Factory v2", "Factory as 0.3.0 and 0.3.1 had it. Sessions saved with those versions load with it.", 2.0, 2300, 0, 2},
		{"Factory v1", "Factory as 0.2.8 and earlier had it, TM3 at a 2.5 ms ring. Sessions saved with those versions load with it.", 2.5, 2300, 0, 2},
	};
	return defs[std::clamp(int(u), 0, kUnitCount - 1)];
}

// The unit's own parts over c, the model's unit: everything SERVICE doesn't turn. Factory leaves c
// as it is.
inline void applyUnitParts(Unit u, int model, Calibration &c)
{
	(void)model; // every unit is fitted on model 3's circuit without the BA662's turn-on; each has the factory's on top
	switch (u) {
	case Unit::Factory:
	case Unit::FactoryV2:
	case Unit::FactoryV1:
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
		// 34 scenes (the record set's bass lines, sweeps and accents): 3.78 -> 1.67 dB at Factory with each note at
		// its recording's phase and held as long as the unit holds it (docs/units.md). TM3 and CUT OFF's law are
		// the ones its full-RESONANCE notes measure (2.80 ms, 1.42 kHz at the track's 97 %), the rest refitted around
		// them: CUT OFF's track runs to the end of the turn (1.45 kHz), ACCENT's starts at once, 9 % less accent
		// current; the resonant peak per note within ~90 cents at CUT OFF 0-10 (fitted with the rest, 2.72 ms and
		// 1.57 kHz put it 2-2.5 semitones high at 8-10, for 0.035 dB of long-term spectrum). Its loud accents flatten at 0.7 V (measured on them; the fit went to 0.5 V with 20 % less accent
		// current, 0.13 dB closer), its accent sweep slower, the MEG's peak higher, the VCA quicker to open.
		// RESONANCE's stop held at model 3's (its full-RESONANCE ring measured; docs/units.md).
		c.vcaSatV = 0.7;
		c.r119Ohms = 51848;
		c.r120Ohms = 24269;
		c.accentDialLow = 0;
		c.accentDialHigh = 0.9425;
		c.c13UF = 1.452;
		c.megPeakV = 10.12;
		c.decayPotOhms = 898.9e3;
		c.envModDialLow = 0.065;
		c.envModDialHigh = 0.885;
		c.pin1ShiftV = -0.135;
		c.cutoffDialHigh = 1.0;
		break;
	case Unit::AcidvoiceTb303:
		// Three clips (CUT OFF 0, 60 and 100 %, RESONANCE and ACCENT full): the long-term spectrum 3.70 ->
		// 2.63 dB from them at Factory. Its loud accents flatten sooner. C13, RESONANCE's stop, TM3 and
		// CUT OFF's law refitted to the resonance's frequency and prominence 8-100 ms into each note of
		// its CUT OFF 60 and 100 clips (2026-12-14): at C13 1.49 uF and the stop at 97.75 % its accent
		// sweeps topped out 3 semitones under the clip's and rang 7-10 dB less proud. Fitted with each
		// note at its own time and our onsets aligned to the clip's (an earlier fit had every note 9 ms
		// early and left the plain notes and the accents' onsets 0.7-2.4 semitones high), with the
		// clips' DECAY, which they don't state, fitted to the plain notes' slide: 8.7. The plain notes an
		// accent's sweep still lifts (110-330 ms after it) apart from the ones it doesn't: one median over
		// both had set the base 0.3 semitones high. VR4-B and R72 within their tolerance; the MEG's peak
		// fitted with them. TM3 then 0.12 semitones under the fit's: by ear the first notes (no accent
		// before them) still sat a hair high; it costs the notes an accent lifts 0.1 semitone.
		c.vcaSatV = 0.6089;
		c.c13UF = 1.088;
		c.resTrackMax = 0.9855;
		c.vr4bOhms = 44.34e3;
		c.r72Ohms = 90.26e3;
		c.megPeakV = 9.639;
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
		// accent current, VR4-B 21 % under its 50k. CUT OFF's and ENV MOD's laws refitted together (2026-12-15) to
		// the resonance note by note, onsets aligned, in its six ENV MOD 0 settings (at CUT OFF 31-80 % it sat 0.9-2.3
		// semitones off; now within 0.5) and the long-term spectrum of all 16: CUT OFF's track 13-93 % of the turn,
		// ENV MOD's 23-86 % with 24 % at mid, TM3 2.53 ms; 32 clips 1.09 -> 0.81 dB, 15 closer, 8 further.
		c.vcaSatV = 0.7633;
		c.r119Ohms = 53113;
		c.r120Ohms = 24861;
		c.accentDialLow = 0;
		c.accentDialHigh = 0.86;
		c.resTrackMax = 0.9944;
		c.megPeakV = 9.489;
		c.decayPotOhms = 811.3e3;
		c.envModTaperMid = 0.2356;
		c.envModDialLow = 0.2297;
		c.envModDialHigh = 0.8647;
		c.pin1ShiftV = -0.13;
		c.cutoffDialLow = 0.1268;
		c.cutoffDialHigh = 0.9339;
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
