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
// list shows them in kUnitOrder: the Factory rows, then the measured units by name. AV isn't in it
// (2026-12-23: three recordings are too few to fit a unit by); it stays for the sessions saved with it.
enum class Unit : int { Factory = 0, DinSync, Adolf, AcidvoiceTb303, KaiTracid, AcidvoiceRe303, FactoryV2, FactoryV1, FactoryV3, Count };
constexpr int kUnitCount = int(Unit::Count);
constexpr int kUnitsListed = kUnitCount - 1;
constexpr Unit kUnitOrder[kUnitsListed] = {Unit::Factory, Unit::FactoryV3, Unit::FactoryV2, Unit::FactoryV1,
                                           Unit::Adolf, Unit::AcidvoiceRe303 /* AV-RE303 */, Unit::DinSync, Unit::KaiTracid};
// A unit's place in the list, or -1 for one that isn't in it.
constexpr int unitPlace(Unit u)
{
	for (int i = 0; i < kUnitsListed; ++i)
		if (kUnitOrder[i] == u)
			return i;
	return -1;
}

// The model of the voice a unit plays on: Factory vN on model N, every other on the latest.
constexpr int unitModel(Unit u)
{
	return u == Unit::FactoryV1 ? 1 : u == Unit::FactoryV2 ? 2 : u == Unit::FactoryV3 ? 3 : kLatestModel;
}
// Factory as model `model` had it: Factory vN for a released older model, else Factory itself.
constexpr Unit factoryOfModel(int model)
{
	return model <= 1 ? Unit::FactoryV1 : model == 2 ? Unit::FactoryV2 : model == 3 ? Unit::FactoryV3 : Unit::Factory;
}
static_assert(kLatestModel == 4, "a new model, once the one before it is released, adds a Factory row for it");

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
		 2.94, 1939, 0, 2},
		{"Adolf", "Adolf's TB-303. Trims and parts as measured, the rest as Factory.",
		 2.800, 2069, -3.1, 2.00146},
		{"AV", "AV's TB-303, for sessions saved with it. Trims and parts as measured, the rest as Factory.",
		 2.966, 2856, -2.5, 2.0319},
		{"Kai Tracid", "Kai Tracid's TB-303, its CUT OFF range modded lower. Trims and parts as measured, the rest as Factory.",
		 2.35, 2300, 0, 2},
		{"AV-RE303", "AV's RE-303, a replica of the TB-303's boards. Trims and parts as measured, the rest as Factory.",
		 2.532, 2635, 3.1, 2},
		{"Factory v2", "Factory as 0.3.0 and 0.3.1 had it. Sessions saved with those versions load with it.", 2.0, 2300, 0, 2},
		{"Factory v1", "Factory as 0.2.8 and earlier had it, TM3 at a 2.5 ms ring. Sessions saved with those versions load with it.", 2.5, 2300, 0, 2},
		{"Factory v3", "Factory as 0.4.0 and 0.4.1 had it. Sessions saved with those versions load with it.", 2.0, 2300, 0, 2},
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
	case Unit::FactoryV3:
	case Unit::Count:
		break;
	case Unit::DinSync:
		// 168 scenes (every knob at 0-100 %, saw and square): 4.00 -> 1.75 dB at Factory, 142 closer, 6 further
		// (the worst +1.4). CUT OFF's track 22-96 % of the turn, RESONANCE's 20-86 %, ACCENT's 11-89 % and ENV
		// MOD's 14.5-89 %, its loud accents flattening a little sooner with 14 % less accent current, the accent
		// sweep's VR4-B and R72 within their tolerance, the VCA quicker to open.
		// RESONANCE's stop held at model 3's (its full-RESONANCE ring measured; docs/units.md). The MEG's peak and
		// ENV MOD's start refitted on model 4's MEG (2026-12-18): 1.62 -> 1.59 dB (1.71 before the refit).
		// CUT OFF's top (2026-12-19): at CUT OFF 10 the row rang 1.5-2 semitones above the unit once each note's
		// envelope had decayed (median +145 cents on the resonant peak, every RESONANCE 75-100 % scene), CUT OFF 7.5
		// on pitch. FULL CUT OFF 2088 -> 1939 Hz with the track 21-93.5 % of the turn (was 22.5-95.5 %): CUT OFF 10
		// -11 cents, 7.5 -26; long-term spectrum 1.537 -> 1.550 dB, frames 3.285 -> 3.173 (model 4).
		c.vcaSatV = 0.9083;
		c.r119Ohms = 54408;
		c.r120Ohms = 25468;
		c.accentDialLow = 0.11;
		c.accentDialHigh = 0.89;
		c.c13UF = 1.197;
		c.megPeakV = 9.946;
		c.decayPotOhms = 866.4e3;
		c.envModDialLow = 0.145;
		c.envModDialHigh = 0.8925;
		c.pin1ShiftV = -0.13;
		c.cutoffDialLow = 0.21;
		c.cutoffDialHigh = 0.935;
		// Its pot's stop 3 % up the track (2026-12-19): the top's refit above (FULL CUT OFF 1939 Hz, the track 21-93.5 %)
		// took CUT OFF 0 down with it, 1-2.4 semitones under the unit's resonance at RESONANCE 75-100 % (0.4.1 within
		// 10 cents; a whole-set median hid it). The stop alone moves only CUT OFF 0 (model 4's first segment ends at 2.5,
		// a recorded position): its clips back to 0.4.1's, resonant peak 99 -> 7 cents, height 2.8 -> 0.3 dB.
		c.cutoffStopTrack = 0.03;
		c.resDialLow = 0.195;
		c.resDialHigh = 0.855;
		c.vr4bOhms = 44.58e3;
		c.r72Ohms = 91.16e3;
		// C11 0.87 uF (2026-12-20, within a 1 uF electrolytic's 20 %): the unit's square is a 46.6 % pulse at C2
		// (its even harmonics 6-14 dB under the odd, the 15th nulled; the square over the saw at the same knobs), the
		// model's 47.8 % at 1 uF, so the 9th-15th harmonics stood 3-25 dB over the unit's (heard on a listen). Over the
		// 84 square scenes each harmonic against the fundamental 2.86 -> 1.05 dB mean abs (unitcheck's harm), all 84
		// closer, as close as its saw (1.01, unchanged).
		c.c11UF = 0.87;
		// With RESONANCE's wiper loaded as the circuit loads it (resWiperLoads, 2026-12-23), refitted: Q21's gain 408
		// and its tail current 4 % up (Q20's bias, 0.5425 mA), so the loop rings a little harder, with TM3 2.875 -> 2.94
		// ms, the MEG's peak 9.897 -> 9.946 V and VR4-B 42.87k -> 44.58k around them. A note's first 50 ms, its
		// brightness (mean abs over the 168 clips) 97 -> 59 cents (117 before the wiper), at RESONANCE 10 270 -> 114;
		// long-term spectrum 1.41 -> 1.29 dB. Fitted on either half of the clips, the other half comes closer too.
		// 408 and 0.5425 mA then; on Q12's bias node with its capacitor (2026-12-23), which gives a note a little more
		// of its fundamental, 385 and 0.5475: fitted on three quarters of its settings, the rest come closer
		// all four times, and its averages are back within a few % of where they stood before the node (CUT OFF 5's
		// late resonant peak 6 cents further). With every knob at 100 % the whistle starts at 16.1 / 17.7 kHz, the unit's 16.4 / 17.8 (15.3 /
		// 16.6 before the converter was put right).
		c.q21Beta = 385;
		c.q21TailmA = 0.5475;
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
		// The MEG's peak, DECAY's pot and ENV MOD's start refitted on model 4's MEG (2026-12-18): 1.68 -> 1.67 dB
		// (1.69 before).
		c.vcaSatV = 0.7;
		c.r119Ohms = 51848;
		c.r120Ohms = 24269;
		c.accentDialLow = 0;
		c.accentDialHigh = 0.9425;
		c.c13UF = 1.452;
		c.megPeakV = 10.17;
		c.decayPotOhms = 847.3e3;
		c.envModDialLow = 0.05;
		c.envModDialHigh = 0.9;
		c.pin1ShiftV = -0.135;
		c.cutoffDialHigh = 1.0;
		// Refitted on model 4's converter and Q12's bias node (2026-12-23), fitted on three quarters of its settings and
		// scored on the rest: Q21's gain 363 and tail current 0.53 mA, the MEG's peak 10.22 -> 10.17 V and ENV MOD's end
		// 88.5 -> 90 %. The resonant peak 44 -> 37 cents, a note's first 50 ms ~7 cents darker. With every knob at 10
		// its whistle is now 250 cents over the unit's (120-150 before: the old converter's droop at the top hid it), and no
		// part that takes it down (the MEG, R63) leaves its other settings where they are.
		c.q21Beta = 363;
		c.q21TailmA = 0.53;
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
		// The MEG's peak and the accent sweep's parts refitted on model 4's MEG (2026-12-18), which feeds it: 2.62 ->
		// 2.56 dB (2.67 before; ENV MOD and DECAY don't move its three clips).
		// 2026-12-19: refitted on model 4 note by note over all its recordings (unitcheck.py's score: each note's pitch,
		// level, brightness and resonant peak, and the spectrum), after the MEG refit of 2026-12-18, scored on the
		// spectrum alone, had moved its resonant peak away from the unit's: TM3 2.908 -> 2.966 ms, R63 219k,
		// C13, R72 and VR4-B: peaks 22 -> 1.5 cents (0.4.1 4.9), height 0.9 -> 0.3 dB, spectrum 2.68 -> 2.63 dB.
		c.vcaSatV = 0.5799;
		c.c13UF = 1.065;
		c.resTrackMax = 0.9855;
		c.vr4bOhms = 41.79e3;
		c.r72Ohms = 94.27e3;
		c.r63Ohms = 218.9e3;
		c.megPeakV = 9.817;
		break;
	case Unit::KaiTracid:
		// 23 clips (every RESONANCE and ACCENT position 0-10): 4.20 -> 0.43 dB at Factory with each note at its
		// recording's phase, all closer (docs/units.md). Its loud accents flatten later, RESONANCE's track from 8 %
		// of the turn and its stop at 96 %, ACCENT's from 11 %, VR4-B 11 % under its 50k, 10 % more accent
		// current, the MEG's peak lower, the VCA quicker. ENV MOD's law from a second set (2026-12-16: ENV MOD and
		// ACCENT 0-10, the latter at RESONANCE 0, and VOLUME 5 and 10): its track 20-95 % of the turn, 18 % at mid.
		// CUT OFF's law from a third set (2026-12-17: CUT OFF 0-10 at RESONANCE and ACCENT 10, ENV MOD 0), the resonant
		// peak of each plain note: the track from the start of the turn (Factory's dead first 18 % isn't there: the
		// filter opens from 0) to 93 %, its two segments meeting at 78 % of the turn and half way to the exponential
		// A law, and R47 6.8k (10k printed: the mod that takes it lower). TM3 2.42 ms and FULL CUT OFF 2429 Hz refitted
		// with it. Every dial within 0.07 of the owner's knob but 0; the 47 earlier clips at CUT OFF 2 (now played at 2)
		// unchanged. At its stop the pot sits 7.8 % up its track, and the first segment runs from there to where the
		// track is at 1 (2026-12-18, after a listen to CUT OFF 0, which played 1.4 semitones under the unit's peak): 0
		// to 1 moves the peak a semitone, as on the unit, and 1 up is unchanged. ENV MOD refitted on model 4's MEG
		// (2026-12-18, after a listen to ENV MOD 8, whose plain notes played darker than the unit's) to the plain notes'
		// and the accent's resonant peaks together: its track 17-93 % of the turn, its two segments meeting 56 % of the
		// way round; the peaks 80 -> 61 cents from the unit's (plain notes, mean) and 78 -> 46 (the accent). Then R63 216k
		// (2026-12-19: at ENV MOD 10, the knob's end stop, the plain notes played 84 cents under the
		// unit's: 220k ran out of depth before the unit did), with the law refitted, the end stops counted three times
		// (the only marks a hand sets exactly): ENV MOD 10 -84 -> -5 cents, the plain notes 61 -> 36 (mean), the accent
		// 46 -> 44. R63 is a 5 % part, and 1 % of it moves the peak at full ENV MOD about 40 cents.
		// RESONANCE's stop 96 -> 98 % (2026-12-19, after a listen to ENV MOD 9 and 10, where the unit's plain
		// notes rang more): the unit's resonant peak climbs with the cutoff faster than the model's (CUT OFF
		// 0-10 at RESONANCE 10: within 0.5 dB up to 3, 1-1.7 dB short at 5-7, 3.7-4.5 at 9-10). No one part
		// gives its shape (Q21's beta, the tail current, R62's drive and the loss at the top all tried); the
		// stop splits it: the low cutoffs ~1 dB hotter, ENV MOD 7-10 within ~1 dB (were 1-2.6 short).
		// Those two, fitted on the ENV MOD sweep, put the CUT OFF sweep 30-50 cents sharp (2026-12-19: CUT OFF 0
		// +53, 10 +53; the unit's own CUT OFF 2 and ENV MOD 0 clips, from different days, agree within 1 Hz). TM3,
		// R63, VR4-B and ENV MOD's law refitted on both sweeps together (resonant peaks: ENV MOD's plain notes and
		// accent, each CUT OFF mark's median): TM3 2.418 -> 2.491 ms, R63 214k, VR4-B 42.8k, ENV MOD from 14.75 %
		// with its knee at 61.6 %. ENV MOD plain notes 35.8 -> 28.5 cents (mean abs; 0 +37 -> +6, 10 +9 -> -3), the
		// accent 36.6 -> 37.6, CUT OFF marks 62.6 -> 44.1 (0 +65 -> -5, 10 +53 -> +4). What's left at CUT OFF 3-5
		// (-105, -105, -174) follows the unit's own knob: its 5 -> 6 step is half its neighbours'.
		// TM3 2.491 -> 2.35 ms and FULL CUT OFF 2429 -> 2300 Hz (2026-12-25): the owner's own settings, by ear against
		// the unit, who heard the row too dark. CUT OFF 3-5 play 3-64 cents dark (92-165 before); what it costs is in
		// docs/units.md. The parts below stay as fitted at 2.491 ms and 2429 Hz.
		c.r119Ohms = 42604;
		c.r120Ohms = 19942;
		c.c13UF = 1.196;
		c.vcaSatV = 1.57;
		c.accentDialLow = 0.11;
		c.accentDialHigh = 0.9463;
		c.resTrackMax = 0.98;
		c.megPeakV = 9.209;
		c.pin1ShiftV = -0.11;
		c.resDialLow = 0.08;
		c.vr4bOhms = 42.81e3;
		c.r72Ohms = 91.24e3;
		c.megCapUF = 1.04;
		c.envModDialLow = 0.1475;
		c.envModDialHigh = 0.9275;
		c.envModTaperMid = 0.225;
		c.envModKnee = 0.61625;
		// 214.1k until 2026-12-23, when the cutoff converter's node E and Q10's base current were put right: with those
		// ENV MOD at 10 came out 17 cents lower, and 1 % off R63 takes it back up. Every measure's average is as
		// before the change but the brightness of a note's first 50 ms, 12-15 -> 8-9 cents (ENV MOD 8-9 peaks 15 sharper).
		c.r63Ohms = 212e3;
		c.cutoffDialLow = 0;
		c.cutoffDialHigh = 0.927;
		c.cutoffKnee = 0.778;
		c.cutoffTaperShape = 0.5;
		c.r47Ohms = 6.8e3;
		c.cutoffDialStart = 0.1;
		c.cutoffStopTrack = 0.078;
		// With RESONANCE's wiper loaded as the circuit loads it (resWiperLoads, 2026-12-23), refitted: Q21's gain 342,
		// its tail current 1.5 % up (0.5275 mA) and RESONANCE's track to 90.75 % of the turn: a note's first 50 ms, its
		// brightness 23-67 -> 12-47 cents over the three sets (RESONANCE 8-9 still ~35 bright). Fitted on either half
		// of the clips, the other half comes closer too.
		c.q21Beta = 342;
		c.q21TailmA = 0.5275;
		c.resDialHigh = 0.9075;
		break;
	case Unit::AcidvoiceRe303:
		// 32 clips (one pattern at 16 knob settings, saw and square): 2.72 -> 1.11 dB at Factory with each note at
		// its recording's phase, 28 closer, none further (docs/units.md). A replica's own pots: CUT OFF's track
		// 12-96 % of the turn, RESONANCE's 9-84 %, ACCENT's and ENV MOD's end sooner, DECAY's runs short; 12 % less
		// accent current, VR4-B 21 % under its 50k. CUT OFF's and ENV MOD's laws refitted together (2026-12-15) to
		// the resonance note by note, onsets aligned, in its six ENV MOD 0 settings (at CUT OFF 31-80 % it sat 0.9-2.3
		// semitones off; now within 0.5) and the long-term spectrum of all 16: CUT OFF's track 13-93 % of the turn,
		// ENV MOD's 23-86 % with 24 % at mid, TM3 2.53 ms; 32 clips 1.09 -> 0.81 dB, 15 closer, 8 further.
		// The MEG's peak and ENV MOD's start refitted on model 4's MEG (2026-12-18): 0.86 -> 0.84 dB (0.93 before).
		c.vcaSatV = 0.7633;
		c.r119Ohms = 53113;
		c.r120Ohms = 24861;
		c.accentDialLow = 0;
		c.accentDialHigh = 0.86;
		c.resTrackMax = 0.9944;
		c.megPeakV = 9.583;
		c.decayPotOhms = 811.3e3;
		c.envModTaperMid = 0.2356;
		c.envModDialLow = 0.235;
		c.envModDialHigh = 0.8647;
		c.pin1ShiftV = -0.13;
		c.cutoffDialLow = 0.1268;
		c.cutoffDialHigh = 0.9339;
		c.cutoffDialStart = 0.2; // CUT OFF's first segment to 2, the lowest it is recorded at on its track
		c.resDialLow = 0.09;
		c.resDialHigh = 0.84;
		c.vr4bOhms = 39.69e3;
		c.r72Ohms = 96.63e3;
		// C11 0.9 uF and C10 7 nF (2026-12-20): the replica's square is a 45.8/47.8/49.6/48.0 % pulse at 55/73/110/
		// 147 Hz, the model's 46.3/48.4/48.6/47.0 % at 1 uF and 10 nF (C11 sets the low notes' duty, C10 how it
		// follows the pitch); now 45.2/47.8/49.5/48.0 %. Over the 16 square scenes each harmonic against the
		// fundamental 3.62 -> 1.64 dB mean abs (unitcheck's harm), 15 closer; the saws unchanged; closer on a listen.
		// C10 30 % under its printed 0.01 uF is past a film capacitor's 10 % (the replica's parts list wasn't found):
		// held to 9 nF, the 147 Hz note fits but 55 Hz falls to a 43.8 % pulse.
		c.c11UF = 0.9;
		c.c10UF = 0.007;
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
