# TB-303: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription, the SPICE runs and the
comparisons with the real units found it (`docs/circuit.md`, `docs/model.md`), and what is planned.
"Real" is Din Sync's unit (400 single notes, 2010; `docs/model.md`, "Real TB-303 single notes"),
the one the plugin's unit is fitted to, unless it says otherwise; "acidvoice" is acidvoice.com's
unit (its shootout clips); "the RE-303" is acidvoice.com's RE-303, a replica of the TB-303's boards
(`tools/compare/re303.py`). The figures against Din Sync's unit are with VR3 CUT OFF (SERVICE,
PARTS) at the measured unit's own law (model 1: 1.35 kHz, not the 2.3 kHz it shipped at; model 2:
1.37 kHz, where it ships).

ro-mono-303 has shipped (0.1.5, 2026-11-01). A change to the sound bumps `kModelVersion` (now 2)
and keeps the old behaviour for sessions saved before it (`plugin/PluginProcessor.h`); such a change is
agreed before it ships.

## Known inaccuracies

### Sound

- **Every knob near half: 0.6-3.2 kHz** (the A/B scan, 2026-12-03). The long-term spectrum against
  the recording, mean over 0.63-3.2 kHz, since ENV MOD's dial (Done, 2026-12-05; before it): Din
  Sync's every knob 50 % +1.6 / +0.7 dB saw / square (+4.9 / +3.7), ADSR Sounds' "half" takes +2.0 to
  +4.7 (+5.5 to +8.3), #275000's E2 (every knob 5) −1.1 (+2.0); his S1 (the same knobs, a bass line
  with slides) −4.5 (−1.3): darker against E2 by ~3.4 dB before and after, so S1's own (plan 18).
  A/B 774, 775, 667, 664, 417, 415, 686.
- **The accent sweep at high RESONANCE** (the A/B scan, 2026-12-03). With CUT OFF, RESONANCE, ACCENT
  and DECAY at 100 % and ENV MOD 25 %, Din Sync's accents ring 1.2-2.6 semitones high over their
  first 50 ms (5.5-7.5 before VR4-B and C13's change, 2.2-4 before ENV MOD's dial; both 2026-12-05),
  and 1.5-2.3 at 80-150 ms (0.5-1.2 before the dial). #275000's A7 (ENV MOD 0, RESONANCE and ACCENT
  10, CUT OFF 5) 1.5-4 semitones high (was 4-6.5): at ENV MOD 0, the sweep itself. A/B 909, 910,
  913, 914; 845, 847, 849, 427, 683.
- **ENV MOD at 25-50 % with CUT OFF high.** Din Sync's plain notes at CUT OFF, RESONANCE and DECAY
  100 %, ENV MOD 25 %: the resonant peak ~2 semitones over the recording's (2.4 kHz) at TM3 2.5 ms
  (4.5 before ENV MOD's dial, 2026-12-05). Left over at full RESONANCE: the error depends on CUT OFF
  and DECAY as well (at ENV MOD 100 %: CUT OFF 25-50 % +2.5 semitones, 75 % −0.5, 100 % +1),
  which no single pot law gives. Only Din Sync's unit has these settings. A/B 909, 910.
- **The top octave on Din Sync's unit:** 12.7-16 kHz 1.6-3.4 dB under the recording (0.2.8 +2.4 to
  +0.3). The other recordings stop below it, so one unit only; may be its recording chain.
- **Brightness in the first 100 ms.** Against Din Sync's notes, mean over saw / square: 242 / 272
  cents from the real unit's (the unit against its own retakes: 41 / 60; model 1: 388 / 410); later
  in the note (0.6-1.2 s) 84 / 94 cents (33 / 30; model 1: 184 / 174). The whole spectrum:
  log-spectral distance 2.6 / 2.6 dB (2.5 / 2.2; model 1: 2.9); level 0.4 dB (0.1; model 1: 0.8).
  The knobs' dials took about half of it (below); the rest not located.
- **Resonant peak.** 152 / 98 cents from Din Sync's on average (retakes 95 / 43; model 1: 148 / 135);
  the sets with the other knobs at 25 % +121 cents (model 1: +258), at 75 % −142.
- **The resonance near the top of the range: fitted, not explained.** On both measured units the
  whistle at 10-16 kHz (every knob 100 %) stands 4-6 dB under what the schematic gives, and SPICE
  of the schematic rings as hard there as the model (at RESONANCE 0.9 its decay per cycle within
  0.15 dB of the model's at 3-15 kHz). At low cutoffs full RESONANCE matches Din Sync's unit within
  0.1 dB. Model 2 takes it out with a loss growing with the ladder current (`resLossI` 1.1 mA,
  fitted to Din Sync's note: now within 0.5 dB of it; #275000's, a clipped take, still +2.5 to
  +3.3 dB). Both units' sweep also starts ~2 semitones higher than ours (15.4 / 16 kHz against
  13.9). Heard first on acidvoice.com's RE-303 setting 11 (A/B 628): model 1 had the same excess at
  17-20 kHz (0.2.8 at FULL CUT OFF 1.35 kHz whistles as loud: A/B 660-662).
  Model 3's RESONANCE stop (Done, 2026-12-11) takes it further down: with every knob at 100 %,
  4-16 kHz now stands 3-5 dB under Din Sync's (was within 0-2). Without the loss it comes back ~1 dB
  but the A/B scan moves away elsewhere (Tried and dropped, 2026-12-11).
- **The accent at CUT OFF 0, ACCENT 7.5-8.** Measured in whole periods from each note's own start
  (band-passed energy, over the plain note's), both measured units' accents at CUT OFF 0 and
  RESONANCE 0 open further than ours at ACCENT 75 % (Din Sync) and 8 (#275000): 0.5-4 kHz 2-9 dB
  short over the first ~60 ms, and a little quieter (A/B scan: #275000's A4 4.9 dB from the
  recording, Din Sync's 75 % 2.7 / 3.1). At ACCENT 25-50 % and 10 it is within ~3 dB (ACCENT 10's
  first period 1-5 dB bright, from the VCA's flattening: without it 5 dB dark); with the other
  knobs at 25-100 % (Din Sync's B5-E5, D2, E2) and at RESONANCE 10 (#275000's A6-A7) within ~2-3 dB.
  The model agrees with SPICE there (the ladder current within 1 semitone at every ACCENT position:
  +4, +16 and +36 semitones at 50, 75 and 100 % of the track); what the units differ in isn't
  known. A law or a part that lifts ACCENT 7.5-8 at RESONANCE 0 costs a user's unit at RESONANCE 10
  or ACCENT 10 (Tried and dropped, 2026-12-12). acidvoice.com's "303_0_0" (A/B scan 3.5 dB) isn't
  measured this way. The earlier reading, every accent's first ~15 ms short, came from windows that
  started up to 4 ms late on ours (Done, 2026-12-12).
- **The filter ships ~5 semitones above both measured units, by choice.** TM3 at the service
  notes' 2.0 ms, a unit calibrated as Roland set it (decided 2026-12-06: the measured units are
  older and trimmed past the notes' 2.5 ms limit, at 2.65 and 2.8 ms; from 2026-12-03 to 12-06 it
  shipped at that limit). Full CUT OFF 2.3 kHz (decided 2026-12-07): the recorded units' own pots,
  set to the notes' 2.0 ms, would reach 2.0-2.7 kHz (mean 2.28). A unit's trims are its own, so
  the shipped defaults aren't scored against the recordings: the model is, with TM3 and FULL CUT
  OFF dialled in to each unit (Done, 2026-12-07). The comparisons below are the unit as fitted, or
  at 2.5 ms and 1.46 kHz where they say "as it ships".
- **The knobs against their dials: fitted, not explained.** On both measured units CUT OFF's,
  RESONANCE's, ACCENT's and ENV MOD's tracks start ~16-18 % into the knob's turn, DECAY's at
  once; RESONANCE's, ENV MOD's and ACCENT's end at 90, 90 and 84 % (model 3: ACCENT's 5-95 %,
  Done 2026-12-09; a third unit's RESONANCE at every position fits model 2's) (`Calibration::cutoffDialLow` ...;
  model 2; ENV MOD's from 2026-12-05, with the A law's printed 15 % at mid against CUT OFF's 24 %).
  Din Sync's 25 % ACCENT gives no accent at all, both units' 75-80 % ~3 dB more than the dial-as-
  track model's, at 50 and 100 % the same; #275000's CUT OFF fits it at tick 3 (+180 cents
  without). Fitted to Din Sync's 400 notes (score 4.89 → 3.75, with CUT OFF and ENV MOD's law,
  DECAY's and TM3 refitted: 2.65 ms at the knob's centre) and to both units' accents
  (`owner.py accent`, the lift over 5-150 ms: 1.34 → ~0.9 dB RMS). Whether it is the pots' travel
  past their tracks or the knobs' scales against the pots isn't known: a knob's travel measured
  against its scale on a unit would say.
- **CUT OFF against two measured units.** #275000's L3-L7 (RESONANCE full, ENV MOD 0;
  `tools/compare/owner.py ring`), the resonant peak per note: with the plugin's own SERVICE settings
  alone (`owner.py cutoff`: TM3 2.80 ms, FULL CUT OFF 1.42 kHz; Din Sync's unit 2.65 ms, 1.37 kHz)
  44 cents RMS, per tick 0 / 3 / 5 / 8 / 10 −97 / −2 / −7 / +29 / +44 (model 1 with its shape
  free: 79, tick 3 +180; with TM3 and FULL CUT OFF alone −165 to +262 at every tick; as it shipped,
  2.3 kHz, 6-9 semitones high except at mid). Tick 0 ~100 cents low: the bottom of the track. At
  full CUT OFF and ENV MOD (E1, a 1.31 s note) his and Din Sync's notes fall together within ~100
  cents from 300 ms to 1.2 s; at every knob at 5 (E2) the three are within ~100-280 cents (model 1).
- **ACCENT against both units: within ~2 dB.** The accent's lift (an accented note's first 150 ms
  against a plain C2's; `owner.py accent`), Din Sync's set A5 (C2, all 0) at 25 / 50 / 75 / 100 %:
  real −0.0 / +3.5 / +10.6 / +13.9 dB, ours −0.1 / +2.6 / +10.4 / +13.6 (model 1 as shipped: +0.5 /
  +2.4 / +6.3 / +10.5). #275000 at CUT OFF, RESONANCE and ENV MOD 0 (A#1, C2, G2), ticks 0 / 3 / 5 /
  8 / 10: his −1.6..−2.8 / −0.7..−1.6 / +1.4..+2.2 / +8.6..+9.2 / +10.2..+11.4, ours −1.6..−3.3 /
  −1.1..−2.8 / −0.3..+1.1 / +10.0..+10.8 / +11.2..+12.3. Model 1's shortfall was mostly its
  shipped 2.3 kHz FULL CUT OFF (a brighter CUT OFF 0, so the accent's sweep lifts less; at the
  measured unit's law it matched Din Sync's at 50 and 100 %), the rest the dial. Model 3's ACCENT
  law (5-95 %, Done 2026-12-09) trades some of this for the accents at high RESONANCE: Din Sync's
  saw at every knob 0, 25 / 50 / 75 / 100 %, real −0.0 / +3.5 / +10.6 / +13.9 dB, model 3 +0.7 /
  +3.2 / +9.7 / +14.5 (with model 2's law +0.1 / +3.2 / +11.9 / +14.5), and the accent at 75 % 480
  cents brighter against the plain notes than the unit's (model 2's law 290); #275000's ticks at
  RESONANCE 0, RMS error 1.00 → 0.93 dB.
- **Accented low notes: acidvoice's notch isn't in #275000.** acidvoice's accented A#1s at CUT
  OFF 0: the 5th harmonic (291 Hz) 16 dB under ours, the 10th-11th 7-8 dB under (Din Sync's
  accented C2 dips at the 4th-5th harmonic, ours at the 6th). #275000's A1-A5 (the same A#1, CUT
  OFF, RESONANCE and ENV MOD 0, ACCENT 0 to 10): no notch; its harmonics follow its plain notes',
  ours above his by a steady tilt (+2 dB at the 4th, +5 at the 10th: CUT OFF 0 brighter, above).
  Unit or recording, not the model.
- **The VCA's swing.** Fitted, not explained, and it differs from unit to unit: the BA662's output
  saturating at a fifth of the reverse-engineered chip's swing (1.09 V over its bias) gives Din
  Sync's loud accents' peak against RMS 14.4 dB (real 14.1) and their spikes +10.4 dB (real +10.9);
  acidvoice's accents 5.9 / 12.5 dB at CUT OFF 0 / 60 % against 6.2 / 9.6. In the circuit as
  transcribed nothing nears a limit there (the chip's output peaks at ~1.3 V on a full accent).
  Accent by accent (each 15 ms of an accent's spikes against the same take's plain note, in the
  model's volts at the VCA; 2026-12-08) the four units flatten at different heights: acidvoice's
  ~0.6 V, #275000's 0.64-0.75 V, Din Sync's 0.88-1.02 V, and a user's unit played at VOLUME 10 not
  at all up to its loudest spikes (~1.3 V). So ours flatten later than three units and sooner than
  one: an accent's spikes in its first 60 ms stand 1.2 dB over Din Sync's and 2.9 dB over #275000's
  (0.1 and 0.6 dB with each unit's own limit), and 1.0 dB under the fourth's. From model 3 VOLUME
  doesn't move it (Done, 2026-12-08). Waits on data: which part sets it (in the circuit as
  transcribed nothing limits there). No SERVICE row for it (Declined, 2026-12-12); which unit the
  default follows is plan 21.
- **Full RESONANCE, unit to unit.** The plain notes' ring Q at RESONANCE 100 %, ours with its ring
  at the unit's frequency (model 3, Done 2026-12-11): a user's unit -3 %, Din Sync's -1 %, #275000's
  -12 to +13 % from CUT OFF 0 to 8 (model 2: +5 %, +8 %, +9 to +41 %). What is left on #275000's
  moves sign with CUT OFF and note: spread. Which part stops the real units short isn't known.
- **The accent's level at its start, unit to unit.** With each unit's own VCA limit, an accent's
  first 60 ms (each 15 ms's RMS over the same take's plain note) stand 0.2 dB under ours on Din
  Sync's unit and 0.6 dB under on #275000's; on a user's unit its first 30 ms stand 1.1 dB over ours
  (its own pattern, the knobs fitted to its ring and its accent's sweep; from ~60 ms on it matches).
  Unit spread, not changed (Tried and dropped, 2026-12-08). That unit's knob positions aren't known.
  What reaches it (2026-12-08, `tb303render --cal r119Ohms= r120Ohms=`): 15 % more accent current
  into the VCA's control pin (R119 and R120 both 15 % low) with the VCA's limit out of reach. The
  accent's first five cycles' spikes over the plain notes' then read 11.1, 11.1, 10.5, 10.2, 9.9 dB
  against the unit's 11.2, 11.2, 10.6, 10.3, 9.9 (as it ships 10.0, 10.0, 9.6, 9.4, 9.1), and the
  filter's sweep doesn't move. Not the ACCENT knob: refitted with it free, a higher ACCENT takes the
  sweep ~0.9 semitones too high. Not the MEG's peak either (+10 %: the sweep 3 semitones high).
  15 % is three times those resistors' tolerance, so no one part is named: the plain note's own VCA
  current (R131) and the chip set the same ratio. The same unit's later set (2026-12-09, VOLUME low
  by its panel photo, model 3's ACCENT law) doesn't have it: with IC15 at 3 V (its accents don't
  flatten) the accent's first five cycles stand within −0.4 to +0.2 dB of the unit's on average at
  ACCENT 7-10 (as at 1.09 V) and −0.6 dB at RESONANCE 5 (first cycle −0.4; at 1.09 V −0.9, first
  cycle −1.4); 15 % more accent current adds 0.5-0.8 dB to that. So the extra 1 dB is in its VOLUME
  10 take only (its VOLUME, or the recording). At RESONANCE 0 the accent's first cycles stand 3 dB
  under the unit's at 1.09 V (they flatten) and 1.5-3 dB over at 3 V. Decision: a part in SERVICE
  for it, or leave it (the later set says leave it). The A/B scenes of its pattern had D2 for C2 on
  the four slid-into notes until 2026-12-10 (the glide's target, read mid-glide); the measures here
  use the plain and accented notes, which that doesn't touch.
- **The accent sweep.** Model 2: VR4-B at its printed 50k, C13 1.2 µF (20 % over its 1 µF, an
  electrolytic's tolerance), fitted to Din Sync's and #275000's accents at high RESONANCE (Done,
  2026-12-05). Model 1: VR4-B 37.5k (25 % under its 50k), fitted to acidvoice's accents (within
  −70 to +30 cents of the real ones then); at high RESONANCE that rang 4-7.5 semitones over both
  measured units in an accent's first 50 ms.
- **The attack.** Fitted: BA662 pin 1 80 mV lower against Q31's V_EB, both within their spreads.
  RMS error over the first 5 ms 1.7 dB against Din Sync's plain notes with a still filter. The sound
  starts ~6 ms after the gate and reaches half level 1.7 ms later (Whittle: "a typical 4 ms delay
  and then a 3 ms attack").
- **CUT OFF's upper half: units differ.** The fitted unit's law reaches 1.37 kHz of ring at full
  CUT OFF (model 1: 1.35), and Din Sync's cutoff sweep with everything else at 0 matches it within
  50 cents at every position (model 1). The plugin ships VR3 CUT OFF there since model 2 (model 1
  shipped 2.3 kHz, a typical unit's: Whittle ~2.5 kHz; the RE-303, a replica, 2.0). One two-segment
  law sets the top and the whole upper half: at 2.5 kHz, CUT OFF 60 % (RESONANCE full, no env mod)
  rings ~1040 Hz where acidvoice's unit rings ~700 Hz at 60 % (the fitted law: 622 Hz; ours at 54 %
  matches it). Both measured units sit low (Din Sync's 1.37 kHz, #275000's 1.42).
- **Against SPICE of the schematic** (`docs/model.md`, "SPICE"): the square's 4-8 kHz content
  +2.8 dB at C5 (junction capacitances soften the real edges); full CUT OFF with full RESONANCE
  ~3.5 dB of spectral distance (the self-oscillation threshold); with Q21 at the top of its F rank
  (gain 435) SPICE's ring at the top of the range decays ~5 dB per 100 ms, ours 26; the resonant
  peak's frequency within ~6 %; the whole voice's harmonics within 0.2-1.4 dB RMS.
- **Against the RE-303** (32 clips, one pattern at 16 knob settings, saw and square;
  `tools/compare/re303.py`, third-octave bands in three slices a step, at the clip's own pitch).
  RMS distance 4.79 dB as the plugin ships; 4.54 with its trims fitted (FULL CUT OFF 2.0 kHz, TM3
  where it ships); 4.14 with its CUT OFF / ENV MOD pot law fitted as well (more of the track by 3
  o'clock than the two-segment law); 4.07 with its DECAY law and MEG peak (within 3 % of the
  shipped unit's). Its pot law makes Din Sync's score worse (4.89 → 5.11-5.25), so it is that
  unit's (the replica's pots, or the knob positions read off a drawing); its DECAY and MEG values
  leave Din Sync's unchanged (4.886), so the envelope agrees with both units. Left over, not
  explained by any trim or part value: ENV MOD 8 with DECAY 3 (setting 10) ~7 semitones darker
  than the RE-303 from the start of each note; all knobs at 5 (setting 07) and DECAY 5 with ENV
  MOD 5 (setting 15) 3-4 semitones darker; full ACCENT sweeps ~2 semitones higher than the RE-303's
  (acidvoice's TB-303 sat 1.3-2.3 semitones above ours before VR4-B was fitted: spread).
- **The BA662's unknowns.** No Rohm data sheet: modelled from Open Music Labs' reverse engineering
  of an original chip and its clones' data sheets (`docs/circuit.md` 6.1). Pin 1's drop (±0.04 V)
  moves the accent ±0.5 dB. Real chips have 30-250 µV of input offset, either sign (two originals
  measured), which steps the output −2 to −8 mV at a note's start in SPICE's chip; the model's has
  none (unit-specific). Q32's β (the 2SC945's rank isn't known) sets how long the VEG holds.
- **Pitch.** No gap: A 110.03 Hz, low C to high C 2.0006 : 1 (`tools/service/check.py`). Din Sync's
  unit plays C2 + 5 cents (TUNING not stated); acidvoice's octave is ~2.03 : 1 (its TM5 out of trim,
  which SERVICE's TM5 can set); #275000, uncalibrated, C1-C4 at −5.5 / −5.3 / −3.4 / −1.4 cents
  with TUNING at 5, octaves 1200.2-1201.9 cents (`owner.py pitch`), drifting ~3 cents between takes.
- **The MEG's discharge isn't solved to convergence.** C62's current into DECAY and the diode string
  is four damped fixed-point steps a sample, a fixed count: it comes out 2-5 % under the string's own
  solution over most of the MEG's fall (C62 from its top down to ~3 V), so the MEG falls a few %
  slower than the circuit as transcribed. The unit's DECAY and MEG were fitted with it; converging it means fitting them
  again (a sound change). Found by the solver check, 2026-11-16.
- **Pin 1's current near zero.** The BA662's I_ABC solve stops within 1e-11 A, absolute: under a
  nanoamp (a note's first ~0.2 ms, the end of its release) that leaves the VCA's current good to
  tens of per cent only, and where in that band it lands depends on the iterations' path. Against
  a solve to 1e-10 of the current the golden renders differ by up to −51 dBFS, in events of 4-9
  samples as the VCA opens (RMS 79 dB under the signal). A relative tolerance changes every note's
  first samples (a sound change). Found by the solver check, 2026-11-16.

Against Roland's TB-303 software (not a real unit; `docs/model.md`, "Roland TB-303 software"): mean
log-spectral distance 2.8 dB over 56 tests. Where they differ the model follows the schematic: half
ACCENT +4.1 dB against ~+11.5, VOLUME at full ~4.5 dB louder, TUNING ±700 cents against ±1 octave,
the peak at CUT OFF 0 and full RESONANCE +7.4 against +11.0 dB.

### Behaviour and features

- **Not emulated:** MIX IN, CV and GATE OUT, the headphone amp, the battery (its LED, and the
  random memory a flat one leaves: a new instance has every pattern as PATTERN CLEAR leaves it), the
  DIN socket's unofficial sync out with a half-inserted plug (`docs/sequencer.md`).
- **Firmware:** status input PA2 (Q7, 1.5 MΩ base resistor) isn't identified (`docs/firmware.md`).
- **SERVICE:** which trimmers TM1 and TM2 are (47k or 220k), the ranges of TM1, TM2 and TM6, and
  where 2 ms falls in TM3's travel are assumptions; TM6 moves only the pitch side, not the VCF and
  VCA biases that also hang off the 5.333 V reference (`docs/model.md`, "Service trimmers").
- **Slid accents** are weak (+3-4 dB, no sweep: the MEG isn't retriggered), as on the real unit;
  the firmware's and MIDI's renders of accented slides agree to 44 dB (2026-10-31). Not a gap.
- **SERVICE's UNIT row** picks which TB-303 is on the bench: Factory, or one of five measured units
  (four TB-303s and an RE-303) fitted to their owners' recordings, with their trims and hidden parts
  (`docs/units.md`, `core/units.h`). The real unit has no such switch: it stands for opening a
  different unit. A unit's values are fitted, within its parts' tolerances, not measured on it.
- **SERVICE's tracks are made up.** The pads are where the service notes' board drawing puts them,
  but the tracks joining them are generated (`makeCopper`: each pad to its nearest neighbours of
  other parts, a spanning forest), not the board's own. Real or none (decided 2026-12-03): trace the
  tracks from the drawing, or draw none, as the TR-606's SERVICE does.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Din Sync's TB-303 (2010; serial, revision and trims unknown) | `private/tb303/reference/dinsync/` | 400 single low Cs (C2), plain and accented, saw and square: 25 sets, each sweeping one of CUT OFF, RESONANCE, ENV MOD, DECAY, ACCENT; 16-bit, 44.1 kHz | the five knobs at 0/25/50/75/100 % (approximate); TUNING, VOLUME, tempo unknown |
| acidvoice.com's TB-303 | `private/tb303/reference/shootout/roland_tb-303_real/` (mp3) | three accent tests (`303_60`, `303_0_0`, `303_100`: A#1 and A#2, 136.04 BPM); pattern clips, saw and square, dry and through a distortion pedal | accent tests: saw, ACCENT 100 %, CUT OFF / RESONANCE 60/100, 0/0, 100/100 %, ENV MOD 0 (from the clips); the rest unknown |
| acidvoice.com's RE-303 (a replica of the TB-303's boards; sent 2026-11-10) | `private/tb303/reference/acidvoice-re303/`; A/B scenes in `private/tb303/reference/scenes/acidvoice-re303/` | one 16-step pattern (A1-E3, three accents, four ties, no slides) at 130 BPM, at 16 knob settings, saw and square: 32 clips, 24-bit, 44.1 kHz | the five knobs from a drawing per setting (clock positions, good to about half a tick); TUNING read from the clips (10-32 cents flat, varying by clip); VOLUME unknown |
| ADSR Sounds' TB-303 (YouTube, 2016) | `private/tb303/reference/shootout/adsr-303/` | 12 two-bar takes, cut and transcribed step by step; AAC 128 kb/s | knobs "closed", "half", "open" only; not compared yet |
| Whittle's unit(s) (Devil Fish docs) | `private/tb303/docs/papers/forums/` (S10 in `docs/research.md`) | published figures: release ~16 ms, typical full CUT OFF ~2.5 kHz, 4 ms delay and 3 ms attack | as published |
| TB-303 #275000 (an owner's, sent 2026-11-30; uncalibrated, no known mods) | `private/tb303/reference/owner-275000/` (`<take>-<bpm>.wav`); A/B scenes in `private/tb303/reference/scenes/owner-275000/` | lemusdev.org/ro-mono-303/record's 17 takes (L1-L7, E1-E2, A1-A7, S1), each at 120 and 40 BPM over DIN sync, 4 passes; 32-bit float, 44.1 kHz. The input gain moved twice (L1-L2, L3-A3, A4-S1: levels compare within a group); E1, L6 and L7 clip at the interface (negative peaks); no knob photos, no noise take | the page's knob ticks; TUNING at 5 (plays C2 −5 cents); VOLUME not stated |
| Roland's TB-303 software (not a real unit) | `private/tb303/reference/roland-vst/` | 61 test renders (Simple Saw), the plugin state | same MIDI and pot positions as the model |
| SPICE of the transcribed schematic | `tools/spice/` (community models in `private/tb303/reference/spice/`) | every block and the whole voice, typical parts and both ends of their spread | |
| BA662 sources | `private/tb303/reference/ba662/` | Open Music Labs' reverse engineering, Alfa AS662 and Rohm BA6110 data | |

No paid sets, and no real unit here to measure.

## Budget

- **CPU:** `tb303bench`'s `midi` (the acid line from MIDI: three octaves, accents and slides) under
  13 % of a core at 48 kHz, and no other playing workload over it (proposed, to be confirmed): the last
  measured top plus about 10 %, under the ~15 % the README's Idle paragraph still states.
  Last measured: `midi` 6.8 % of a core at 48 kHz, `sequencer` 6.5 %, `idle` 0.9 % (`tb303bench
  time 3`, 2026-12-03; model 1 and 2 alike).
- **Check set baseline:** 2026-12-03, model 2. Golden renders `build/tb303-golden-10` (model 2) and
  `build/tb303-golden-2` (model 1, 0.2.8's sound: `TB303_MODEL=1 tb303bench check` bit-exact);
  `tb303corners` 0 of 226 cases failing at each of 44.1, 48 and 96 kHz; service checks 16 of 16
  (`docs/model.md`, "Service notes"); `tb303plugintest` and `lemustest_tb303` pass; SPICE per
  block as in `docs/model.md`'s table (2026-10-07; the schematic, which the dials don't touch).
  The A/B scan over all 249 scenes with a recording (long-term spectrum, dB from the recording; 0.2.8
  in brackets): Din Sync's 168 2.44 (4.39), #275000's 28 clean takes 1.67 (2.66), ADSR Sounds' 12
  4.34 (6.10), acidvoice.com's TB-303 4.03 (5.14), its RE-303 3.66 (3.47).
- **Check set:** there: `tb303corners` (the controls' extremes at 44.1, 48 and 96 kHz: unconverged
  solves, noise, bounds; `tools/corners`), `tb303plugintest` (ROM, sync with the host's transport,
  MIDI and accents, sleep, wake and the same sound after, internal clock, power off and on,
  random-settings stress, TM3's ring, FULL CUT OFF, long-run stability at both ends of TM3, each
  trimmer, state with the model version); `lemustest_tb303` (`tests/host.cpp`: ROMs, the ROM
  folder, artwork pack and places, editor, MIDI); `tb303bench time|golden|check` (CPU % per
  workload at 44.1 and 48 kHz, max difference against golden renders); the SPICE checks
  (`tools/spice/compare_slide.py`, `compare_vco.py`, `compare_vcf.py`, `compare_env.py`,
  `compare_out.py`, `compare_voice.py`, through `tb303blocks`); `tools/service/check.py`;
  `tools/compare/` (`dinsync.py` note by note, `acidvoice_check.py`, `compare.py` against Roland's
  software); `tools/host/abscan.py` over the A/B scenes (each recording against the shipped and
  the next version, frame by frame); the A/B scenes (`host/scenes/tb303-sweep.json`;
  `private/tb303/reference/scenes/acidvoice-real/`, the three accent tests against Lemus;
  `voice-ab/`, 21 against Roland's software); `auval -v aumu R303 Lmus`. Missing: the bench's
  worst block, time asleep, Mins/s and instruction counts; one SPICE run with pass or fail
  (`tools/spice/suite.py`); `tb303plugintest --panel`. The ship gate needs none of them.

## Plan, in order

1. **Baseline** (tooling): the whole check set on today's code, golden renders kept as
   `build/tb303-golden-0`, the bench re-run against the budget. Every round starts from it.
2. **Decision:** confirm the CPU budget above (cpu).
3. **The check set's missing pieces** (tooling): `tb303bench` with the worst block, time asleep,
   Mins/s and instruction counts, as `tr909bench` has; `tools/spice/suite.py` running the six
   comparisons with pass or fail bounds from `docs/model.md`'s table; `tb303plugintest --panel`.
4. **README status** (tooling), for the next release: the Idle paragraph's "about 15 %" predates
   2026-10-09's CPU pass; Roland's software as a section of its own, apart from the real units
   (it is one of the Status list's four checks now).
5. **Decision:** take acidvoice.com's full-CUT-OFF figure out of the README's "Units differ" (and out
   of `docs/model.md` and the FULL CUT OFF comment in `plugin/PluginProcessor.cpp`), as the site did
   on 2026-10-14? (tooling)
6. **Brightness in the first 100 ms** (accuracy): 242 / 272 cents against Din Sync's (model 2);
   which sets carry it, note by note, and a mechanism rather than a part pinned at its tolerance.
7. **The resonant peak with the other knobs at 25 % and 75 %** (accuracy): +121 and −142 cents
   against Din Sync's (model 2; model 1 +258 at 25 %).
8. **Near self-oscillation against SPICE** (accuracy): full CUT OFF with full RESONANCE 3.5 dB; the
   ring's decay with Q21 at the top of its rank 26 against 5 dB per 100 ms.
9. **A third unit** (accuracy): ADSR Sounds' takes against Lemus, note by note, to tell unit spread
   from model error (lossy, knobs only roughly known).
10. **The square's top** (accuracy): 4-8 kHz +2.8 dB at C5 against SPICE (Q8's junction
    capacitances).
11. **SERVICE's TM6** (accuracy): its range from the IC16b network (`docs/circuit.md` §1), and the
    VCF and VCA biases moving with the reference.
12. **PA2** (accuracy): what drives Q7, from the schematic, and what the firmware does with it.
13. **ENV MOD with DECAY between 3 and 5 against the RE-303** (accuracy): ~7 semitones darker at
    ENV MOD 8 / DECAY 3 from the note's start, 3-4 at DECAY 5; DECAY 0 and 10 match. No trim or
    part value closes it. Compare Din Sync's ENV MOD and DECAY sets at 25-75 % note by note; if they
    show it too, it's the model.
14. **sources.md** (tooling): every source file with its URL and SHA1; `docs/research.md` §0 lists
    the papers with URLs, without hashes, and the recordings' indexes are in the private folder.
15. **Decision: the solver check's sound changes** (accuracy). The square shaper now converges at
    the saw's resets, which moves square notes from C5 up a little (RMS −61 to −80 dB re the note
    at C5, −50 to −62 dB above; Done, 2026-11-16): `kModelVersion` 2 with the old cap for older
    sessions, or not? Then: solve C62's current to convergence (and fit DECAY and the MEG again)
    and give pin 1 a relative tolerance (Known inaccuracies); both change the sound slightly, so
    both go behind `kModelVersion`.
16. **Drift** (accuracy): the oscillators' slow wander with temperature, always on with no setting
    (no machine has a drift or noise-off switch, decided 2026-11-24), as the Minimoog's
    (`machines/minimoog/docs/model.md`, "Oscillators' noise and drift"): cents per kelvin from this
    circuit's parts (the VCO's exponential converter and its reference; one oscillator, so it is the
    note's pitch that moves, not a beat), a few kelvin over a session as slow random walks pulled
    back to tuned, checked against a long held note of a warmed-up unit if a recording has one.
    Added 2026-11-24; not scheduled yet.
17. **The accent at CUT OFF 0, ACCENT 7.5-8** (accuracy): 2-9 dB dark at RESONANCE 0 on both units
    (Known inaccuracies). Waits on data: an ACCENT sweep at RESONANCE 0 from the unit that set
    model 3's law at RESONANCE 10, or another unit's ACCENT sweep at RESONANCE 10, would tell
    whether one side is unit spread or the sweep depends on RESONANCE in a way the schematic doesn't.
    Each unit on the bench (UNIT, 2026-12-12) narrows it without closing it: the accent's 0.5-4 kHz
    in its second period, Din Sync's ACCENT 75 % saw -8.8 → -4.9 dB, #275000's ACCENT 8 -7.9 → -3.9;
    all lines RMS 3.31 → 2.79 (Din Sync's unit) and 2.75 (#275000's).
18. **#275000's E2 and S1 note by note** (accuracy): the filter envelope at every knob 5 (within
    100-280 cents in model 1) and the bass line, with model 2 at his TM3 and FULL CUT OFF; and
    CUT OFF 0, ~100 cents low on him.
19. **Every knob near half: what is left** (accuracy): ENV MOD's dial took most of it (Done,
    2026-12-05); ADSR Sounds' half takes +2-4.7 dB at 0.6-3.2 kHz, and the CUT OFF and DECAY
    dependence at full RESONANCE (Known inaccuracies, ENV MOD at 25-50 %). DECAY's law refitted with
    it helped Din Sync's plain notes a little and cost #275000's (not taken).
20. **The accent sweep** (accuracy): #275000's A6-A7 at ENV MOD 0 still 1.5-4 semitones high in an
    accent's first 50 ms; model how much of the MEG reaches C13, against A6-A7 and Din Sync's
    RESONANCE 75-100 % accents. ACCENT's law (Done, 2026-12-09) brought Din Sync's accents at
    ACCENT 75 % and a fourth unit's ACCENT sweep in line; A6-A7 didn't move (+0.6 / +1.8 semitones).
    #275000's unit fits C13 at 1.45 µF (printed 1 µF, model 3 1.2), a slower sweep.
21. **Decision: the VCA's swing's default** (accuracy): four units flatten their loud accents at
    ~0.6, ~0.7, ~0.95 V and not at all (Known inaccuracies); the plugin ships at the fitted 1.09 V.
    Which unit the default follows is open. (A SERVICE row reaching each was declined, 2026-12-12;
    SERVICE's UNIT row brings each measured unit's limit with the rest of it, docs/units.md.)
22. **Accented notes open the VCA early** (accuracy): ACCENT and GATE come from the CPU together
    (the firmware strobes the accent latch and raises GATE within 40 µs, tools/tb303seq); the MEG
    fires on the gate edge at once, so the accent current reaches I_ABC ~5 ms before GATE_INT opens
    the VEG. Ours lets most of it through: before GATE_INT, Din Sync's accented notes at ACCENT 50,
    75 and 100 % stand -12, -9 and -7 dB under the note's body, and start 4.6 ms before its plain
    ones. SPICE with data-sheet parts lets 10-20 µA through at half ACCENT (`env.cir`), so the
    schematic as read does it too. Din Sync's unit doesn't (-61 to -66 dB, its floor; accented and
    plain notes start together), nor do acidvoice.com's or the RE-303's; #275000's starts its
    accented notes 2.3 ms early and a user's 1.3 ms (2026-12-13, the recordings' onsets against
    each note's place). How much of the accent current Q31's base-collector junction takes into
    C42 (Q32 holding it near 0.05 V then) rests very steeply on pin 1's voltage against C42's;
    the shift that gives plain notes the real attack (pin 1 80 mV low) lets the accent through.
    The mechanism that holds it back on most units while plain notes open fast isn't found: the
    real unit's pin 1, Q31's reverse gain, C42 at the gate.
23. **The note-start click is weak** (accuracy): each note played at its recording's VCO phase
    (docs/units.md), Din Sync's plain notes at CUT OFF 0-25 % come out 2-8 dB weak at 0.5-1 kHz
    (c025, every other knob 0: the long-term spectrum 0.4 dB from the recording at the render's
    own phases, 2.9 at the recording's). Ours opens the VCA more softly than the unit. Pin 1 lower
    speeds it (the units' fits went 20 mV lower) but lets more accent through early (22): the two
    want one mechanism.

The UNIT row's unit named after its owner for testing is renamed (KT's, ab0327ef). Sleep, the model version, artwork places and the plugin name
are in, and the ship gate's checks (`tools/service/check.py`, `tb303bench time`) exist. Any item above that changes
the sound bumps `kModelVersion` first.

Waits on data:
- **The dials' mechanism:** a TB-303 knob's travel measured against its scale (where each pot's
  track starts and ends under the knob's pointer), or the pots' rotation angles, would tell the
  pots from the scales; model 2's dials are fitted.
- **CUT OFF's top across more units:** two measured units agree (1.37 and 1.42 kHz); a third
  unit's L3-L7, ideally one calibrated to the service notes, would say whether Whittle's ~2.5 kHz
  is a calibrated unit's (acidvoice.com's full-CUT-OFF clip isn't used: those recordings may be
  distorted, 2026-10-14).
- **The VCA's swing and pin 1:** an original BA662's output stage and pin 1 measured, or Rohm's
  data.
- **TM1 and TM2's values, TM3's travel:** a clear photo of a board's trimmers.

## Tried and dropped

- 2026-12-13, four ways to bring the units' further scenes back (docs/units.md), scored on each unit's
  own scenes: the recording's own noise floor added to ours before comparing (abscan's 70 dB floor
  already sits above it: no change); the BA662's input offset (30-250 µV, docs/model.md) as a part
  (±200 µV moved Din Sync's 0.01-0.02 dB: its step is far smaller than the click a note starts
  with); Q8's gain (hFE 120-500) and C10 (±10 %) in the square shaper (the RE-303's squares within
  0.02 dB); and each note's first 25 ms left out of the long-term spectrum (hides the click and the
  accent's sweep alike: Din Sync's fit that way took its accents at ACCENT 50-75 % 6-15 dB too
  bright at 1-4 kHz in their first moments). None kept.
- 2026-12-12, the accent at CUT OFF 0, ACCENT 7.5-8 (plan 17). Scored on Din Sync's ACCENT sweeps
  (A5; B5-E5, D2 and E2 as a guard), #275000's A3-A7 at his trims and VCA side, the earlier
  three-unit accent score and the A/B scan of ten scenes (private/tb303/reference/scenes/
  accent-cutoff0/). ACCENT's track at 5-90 % lifts the RESONANCE 0 scenes (#275000's A4 4.9 → 3.0 dB
  from the recording, Din Sync's 75 % 2.7 / 3.1 → 2.0 / 2.0, A3 2.5 → 2.2; ACCENT 10 unchanged), but
  a user's unit at RESONANCE 10 moves away (ACCENT 7 / 8 / 9 3.7 / 3.5 / 4.0 → 4.2 / 4.5 / 7.3 dB,
  its sweep peak 3.3 semitones high at 9); 5-92 % about halves both; 10-90, 12-88 and 8-92 % the
  same way. R72 70k with C13 1.5 uF (VR4-B 50 or 60k): ACCENT 7.5-8 ~2 dB closer and the user's
  sweep kept, but ACCENT 10's first period brighter (Din Sync's 100 % 2.6 → 4.8 dB, #275000's A5
  2.0 → 2.7). R72 alone takes the user's RESONANCE 10 sweep up to 3 semitones high; C13, VR4-B or
  R119 alone hardly move ACCENT 7.5-8; the MEG's peak at 10.5 V lifts it and ACCENT 10 with it
  (+5 dB). A softer knee on the VCA's saturation (v / (1 + |v/lim|^k)^(1/k), k 3-8 for 16): ACCENT
  10's first period closer on Din Sync, but #275000's A7 (RESONANCE 10) loses the highs of its
  flattened accents (4-8 kHz 7 → 18 dB under; 4.2 → 7.9 dB from the recording).
- 2026-12-11, full RESONANCE by other parts (the round that gave model 3's stop). Q21's β 300 / 250
  (within the 2SC1583 F's range): the top of the range keeps its whistle, but a user's RESONANCE 7
  rings 33 / 51 % under its unit and Din Sync's 75 % 40 / 51 %; #275000's high cutoffs hardly move.
  The loop's gain cut flat (×0.985 / ×0.97) or Q21's tail at 0.48 mA: the same at 7 (-8 to -20 %),
  #275000's still +10 to +16 %. A stop at 94 %: 12 % under all three. With the stop, model 2's loss at
  the top removed (`resLossI` 0): the whistle at every knob 100 % ~1 dB closer, Din Sync's 400 notes
  3.801, but the A/B scan's Din Sync 168 scenes 3.80 → 3.85 dB (21 further) and ADSR Sounds' 5.86 →
  6.09. Refitting the loss (1.3-3.5 mA) moves nothing.
- 2026-12-10, the accent's brightness at low RESONANCE. A user's unit at ACCENT 10, RESONANCE 0-5,
  with its own VCA side (IC15 at 3 V): over the accent's first 30 ms, 1-4 kHz against 0.1-1 kHz,
  set against the plain note's same window, ours stands 0.9-3.9 dB brighter (growing with
  RESONANCE) and 1-3.5 dB darker at 60-100 ms. The same measure on Din Sync's every-knob-0 takes
  (ACCENT 25-100 %, saw and square) and #275000's A2-A5 scatters ±5 dB around 0, no direction (a
  single note a take; 15 ms windows swing ±10-20 dB between neighbouring settings and aren't
  usable). Tried, RMS over the three units (dB; the user / Din Sync / #275000): as it ships 2.55
  (2.16 / 2.63 / 2.90); C13 1.5 µF 2.55, 2.0 µF 2.76; VR4-B 70k 2.83, 100k 3.36, 35k 2.79 (1.78 /
  2.91 / 3.67); R72 at its printed 100k 2.69 (1.72 / 2.78 / 3.55), 75k 3.05; the MEG's peak 9.0 V
  3.12. What fits the user's unit (a weaker sweep: R72 100k, or VR4-B lower) moves #275000's away
  and undoes R72's fit to the two units' accents at CUT OFF 0 (model 2). Unit spread, or the unit's
  modified CUT OFF range; waits on what that modification is.
- 2026-12-08, a stronger accent at its start. A user's unit's accent stands 1.1 dB (RMS, each
  cycle over the plain notes') over ours in its first 30 ms and falls to ours by ~60 ms, with the
  knobs fitted to that unit's ring and accent sweep and no VCA limit (its waveform's shape then
  matches: spike over RMS within 0.2 dB). Measured the same way, Din Sync's accents (7 settings at
  ACCENT 75-100 %) start 0.6 dB under ours and #275000's (A4, A5, A7) 1.3-1.6 dB under; with each
  unit's own VCA limit 0.2 and 0.6 dB under. Raising the accent's current or the MEG's peak for the
  one unit takes the other two further off, and neither shows the faster fall. Nothing changed;
  the spread is in Known inaccuracies.
- 2026-12-04, a third unit's accents (acidvoice.com's TB-303 at ENV MOD 0, RESONANCE and ACCENT
  full; A/B 897, 898) matched by ear and note by note with three part changes: C13 1.4 µF (the
  sweep peaks lower and falls slower), the VCA's swing 0.12 (its accents squash sooner, their dips
  flatten) and RESONANCE's track ending past the dial (its ring dies ~20 % faster at CUT OFF 60,
  3x at 100). Tried on the two measured units (tb303render as the plugin ships, every scene with a
  recording): the swing makes both worse (Din Sync's 2.57 -> 3.09 dB long-term, #275000's accents
  2.86 -> 4.40 note by note), the resonance is mixed (Din Sync's RESONANCE 75 %+ scenes 2.77 ->
  2.94, #275000's 3.63 -> 3.53), C13 helps both long-term (2.57 -> 2.46, 2.50 -> 2.39) but not Din
  Sync's accents note by note (2.91 -> 3.04). That unit's spread, not the model's. (C13 1.2 µF with
  VR4-B back at 50k went in instead, 2026-12-05: Done.)
- 2026-12-03, for the accent sweep at high RESONANCE (A/B scan): a refit of C13, VR4-B, R72 and the
  MEG's peak with CUT OFF's and DECAY's tapers and ENV MOD's law, on the scan's measure plus the
  accent at CUT OFF 0 and the sweep (C13 1.57 µF, VR4-B 43.6k, R72 78k, taper 0.263, DECAY 0.240,
  ENV MOD's dial 4 %): the sweep's scenes 7.4 -> 1.7 dB, but every knob near half brighter (Din Sync
  50 % 3.1 -> 3.9, #275000's E2 1.6 -> 2.2) and the RE-303 3.66 -> 4.32. The same with the tapers
  and dial as they were (C13, VR4-B and R72 only): ENV MOD 25-50 % 7.4 -> 2.2, ENV MOD 75 % 1.6 ->
  5.1; Din Sync 2.44 -> 2.46. No part value fixes all three (Known inaccuracies).
- 2026-12-03: a pole in the resonance feedback path (15-70 kHz; the Q21 stage's bandwidth) to
  take the resonance near the top of the range down to Din Sync's unit's: its lag moves the loop
  nearer oscillation instead, the resonance up ~2.5 dB more and 270-740 cents lower. A loss with
  no lag (or lead) would be needed; what in the circuit gives it isn't known.

- Before the port (2026-10-07): a fit with Q21 at β 1000 and a 0.44 mA tail, outside the parts'
  ranges: at high resonance a ~6 Hz oscillation built up over several loops ("bubbling"), which the
  short tests didn't show. Fits now keep to the parts' ranges and reject an unstable calibration
  (`specs/stability.json`; plugintest at both ends of TM3).
- 2026-10-08: the switch between two calibrations (service notes: 2.0 ms ring, β 300; Roland's
  software: 2.47 ms, β 435), replaced by the unit fitted to Din Sync's notes (score 9.76 / 7.11 /
  4.89 fitted).
- 2026-10-12: a larger C62 for the accent sweep's shortfall: closes it but slows every short decay
  (score 4.97-5.50 at 1.15-1.45 µF). VR4-B 37.5k shipped instead.
- 2026-10-12, for the notch on accented low notes: the filter's cutoff and resonance (matched), a
  hotter VCO into the ladder, BA662 input overdrive (squashes plain notes 1-3.6 dB), the BA662's
  swing (fits the accents' peaks, not this), IC12-A's on-resistance (2 kΩ takes the accent's
  brightness at full ACCENT from +98 to +20 cents, not the notch, and the score gets worse).
- 2026-10-12: a soft clip, then a hard clip, on the plugins, standing in for acidvoice's recording
  chain: Din Sync's clean recordings flatten their accents the same way, so it is the unit's VCA
  (The VCA's swing, above).
- 2026-10-12: ACCENT drive on the bar (x0.5 to x3 the MEG fed to the ACCENT pot), an experiment,
  removed the same day (320a425).
- 2026-10-31: artwork packs with white shapes left out and stray marks fitted into their slots
  (652c630), reverted the same day (c6d78c5): leaving out white shapes is a guess that breaks
  white-on-black marks. A file per place replaced it (2026-11-01).

## Declined

- 2026-10-08: a second, Onyx-style view beside the hardware panel. The hardware panel is the only
  view. Don't offer again.
- 2026-10-09: a replacement ROM bundled as the default, and a ROM-less panel keyboard: without the
  user's ROM the 303 loads in voice mode. Don't offer again.
- 2026-11-01: for artwork, file choosers, JPG (keying out a background is a guess), a "shape only"
  kind, and artwork saved in sessions or State files: a file per place in the ROM folder, drawn as
  it looks, per computer. Don't offer again.
- 2026-12-12: the VCA's swing as a SERVICE part (PARTS, IC15 BA662 "output swing", 0.6-5.4 V; added
  2026-12-08, never released, taken out). It doesn't change enough to keep: on a user's unit (whose report
  started it) its own setting sounds about the same as the default, and the part that sets the limit
  isn't known (the circuit as transcribed has no limit there), so the row named a guessed mechanism.
  Where it did move things (#275000's and acidvoice.com's units: loud accents' peaks 3.5-5 dB over the
  recordings at 1.09 V, within ~1 dB at each unit's own) nobody setting up the plugin knows their
  unit's value. Model 3 keeps the limit at 1.09 V whatever VOLUME. A/B 1034-1043 (scenes/vca-swing/).

## Done

- 2026-12-13, tooling and accuracy, **each note at its recording's VCO phase.** `tb303render` takes a
  note's `phase` (where the free-running VCO's cycle stands shortly before it, through
  `Voice::setVcoPhase`, a tools-only hook) and `shift` (ms); `phases.py` (private/tb303/reference/
  units/tools) reads both off each recorded note (docs/units.md), and unitscan plays them. The
  phase is plain to see (best match 0.86-0.99, worst -0.6). Factory → unit with the phases: Din
  Sync's 3.75 → 1.63 (unchanged parts), #275000's 3.84 → 1.61 (30 closer, none further; refitted:
  ACCENT's track from 1 %, ENV MOD's from 6.5 %, 9 % less accent current), a user's 4.20 → 0.43
  (refitted: RESONANCE's track from 8 %, its stop 96 %, 10 % more accent current, C62 4 % over),
  the RE-303's 2.72 → 1.11 (28 closer; refitted: RESONANCE's track 9-84 %, ENV MOD's from 17 %).
  The three are closer at the render's own phases too, and on the A/B sets through the plugin
  (1.85 → 1.79, 0.75 → 0.70, 1.07 → 1.06 dB). Din Sync's refit was not kept (closer only at the
  recordings' phases). Two faults showed: the note-start click is weak (23), and accented notes open
  the VCA ~5 ms early on ours, not on three of the five units (22). Factory and models 1-3
  bit-exact; plugintest, the host test and auval pass. Lesson: left free, a note's timing bends to
  fit its waveform (6 ms on accented notes): take the timing from the onsets, the phase from the
  waveform.
- 2026-12-13, accuracy, **more parts in the units' fit.** Nine candidates screened one step either way
  on four units (private/tb303/reference/units/tools/screen.py): RESONANCE's track ends (VR4), VR4-B,
  R72 and C62 helped; ENV MOD's and DECAY's laws, Q21's gain and the top-of-range loss
  (`resLossI`, no known mechanism, not used) didn't. Refitted with the four: Din Sync's 1.84 → 1.75
  dB (142 / 6), a user's 0.70 → 0.46 (23 / 0; fitted on half its clips, the other half 0.77 → 0.54,
  so not the recordings' quirks), the RE-303's 1.29 → 1.11 (30 / 0, was 21 / 0); #275000's gained
  nothing (unchanged). Factory and models 1-3 bit-exact; plugintest, the host test and auval pass. A/B
  1072-1111 re-rendered. On Din Sync's two-note scenes the plugin's and tb303render's scores differ by
  up to 1.6 dB with where each VCO starts (0.15 dB without the notes' first 25 ms): a scene's figure
  is good to ~±1.5 dB there (docs/units.md).
- 2026-12-13, accuracy, **the units refitted: no scene bought with others.** The units' fit now adds
  3 × the mean of how far any scene stands further from its recording than at Factory, and CUT OFF's
  track ends on the turn are fitted parts (VR3, as ACCENT's and ENV MOD's). Long-term distance,
  Factory → unit (closer / further by 0.5 dB): Din Sync's 4.00 → 1.84 (141 / 5; was 1.97, 133 / 10),
  #275000's 3.81 → 1.75 (26 / 1; was 1.76), a user's 4.30 → 0.70 (23 / 0; was 0.77), the RE-303's
  2.68 → 1.29 (21 / 0; was 1.53, 20 / 2); acidvoice.com's unchanged. Din Sync's further scenes were
  mostly one frame: the click a note starts with, which swings 10-20 dB from note to note with where
  the free-running VCO's cycle falls when the VCA opens, and decides a two-note scene's upper bands at
  a low CUT OFF (docs/units.md, "What the score can't see"); its worst left is every knob 75 % with
  ENV MOD 100 % (+1.5 dB, the whistle). `tb303render --unitfit` read FULL CUT OFF with the unit's own
  CUT OFF track ends, which move the reading; the plugin reads it on the model's unit (potMidForTop),
  so the tool does too now. Factory and models 1-3 bit-exact (golden-2, golden-14, golden-17);
  plugintest, the host test and auval pass. A/B 1072-1111 re-rendered. Lesson: a measure that drops
  what can't be matched (the onset click) can drop what must be (the accent's sweep) with it; a
  penalty against Factory per scene kept both.
- 2026-12-12, accuracy + ux, **SERVICE's UNIT row: five measured units on the bench.** Each unit's
  trims (TM3, TM4, TM5, FULL CUT OFF) and up to twelve hidden parts within tolerance (IC15's limit,
  R119/R120, ACCENT's and ENV MOD's tracks on the turn, C13, the MEG's peak, DECAY's pot, pin 1)
  fitted to its own A/B scenes by coordinate descent on abscan's distance (long-term spectrum plus
  0.3 × frame by frame; private/tb303/reference/units/tools/). The hiss held at 16 nV (every fit
  took it to the recordings' floor) and RESONANCE's stop at 97 % on the two units whose ring was
  measured (Din Sync's free fit went to 99.6 %: its plain notes rang 7 % long). Long-term distance,
  Factory → unit: Din Sync's 4.00 → 1.97 dB (168 scenes, 133 closer, 10 further by up to 1.5),
  #275000's 3.81 → 1.76 (34), acidvoice.com's 3.70 → 2.63 (3), a user's 4.30 → 0.77 (23, all
  closer), the RE-303's 2.68 → 1.53 (32, 20 closer, 2 further). Choosing a unit turns the trimmers
  (parameter `unit`, not automatable, last in the list); Factory restores them. `tb303render
  --unitfit N` renders a unit as the plugin plays it and reproduces the fits. Factory bit-exact:
  models 1-3 (golden-2, golden-14, golden-17); plugintest (a UNIT case), the host test and the
  SERVICE self-test (a UNIT case) pass; auval passes. CPU unchanged (parts are calibration values).
  A/B 1072-1111 (each unit: the real recording, ro-mono-303 now, with the unit). docs/units.md.
  Lessons: a free fit pushes the hiss and RESONANCE's stop to their limits for reasons that aren't
  the unit's (the recording's floor; the whistle at the range's top), so hold what has its own
  measurement; and `lemus-render --only` splits its labels at commas, so a source label carries
  none (one with ".com" in it failed the same way through abscan).
- 2026-12-12, accuracy, **the accent at CUT OFF 0 measured again** (plan 17); the voice unchanged.
  owner.py's windows on ours started up to 4 ms late on takes with loud accents (first_onset, a
  tenth of the take's peak, falls late on the quieter first note, and the onset search starts
  10 ms before the line), and 10-15 ms windows of a C2 swing 10-25 dB with where the free-running
  VCO's reset falls. Measured instead in whole periods from each note's own start, band-passed
  (private/tb303/reference/owner-kt/tools/: cycbands.py, grid.py, acc_score.py, acc_try.py;
  spice_acc.py against SPICE), the gap is ACCENT 7.5-8 at RESONANCE 0, not every accent's first
  ~15 ms (Known inaccuracies); what was tried is under Tried and dropped.
- 2026-12-12, ux, **the VCA's swing row taken out of SERVICE** before release (Declined,
  2026-12-12): parameter `vcaswing`, the PARTS row, its ring on IC15, its key-list line and its
  checks gone; PARTS is VR3 alone again. Models 1-3 bit-exact (golden-2, golden-14, golden-17).
- 2026-12-11, accuracy, **full RESONANCE in model 3** (unreleased, so changed in place). A user's
  unit rang shorter than ours at RESONANCE 10 (7 %), and so did Din Sync's and #275000's once ours'
  ring was matched to theirs (first read at CUT OFF 0, where ours rings 2 semitones under #275000's and
  Q climbs ~12 % a semitone: it passed for spread). Scored with a new measure, each note's ring Q
  with ours rendered at four TM3 rings and read at the unit's ring: model 3 before, a user's unit +5 %,
  Din Sync's +8 %, #275000's +9 to +41 % (L3-L6), RMS 22 %. **Model 3:** RESONANCE's wipers stop at
  97 % of their track (`Calibration::resTrackMax`), both gangs: -3 %, -1 %, -12 to +13 %, RMS 7 %;
  the user's 7-9 unchanged or closer. Accent check 0.69 → 0.61; Din Sync's 400 notes 3.795 → 3.806;
  #275000's resonant peak 77 → 76 cents RMS; A/B scan: Din Sync's 168 scenes 3.89 → 3.80 dB, #275000's
  3.56 → 3.42 and 4.32 → 4.05, acidvoice.com's 3.79 → 3.55, the RE-303's 2.79 → 2.69, ADSR Sounds'
  5.94 → 5.86; the whistle at every knob 100 % 3-5 dB under Din Sync's (whistle-check 2.54 → 3.08).
  docs/model.md, "Full RESONANCE". The plugin test's stability case read -29.8 dB against its -30
  limit: its energy under 12 Hz is unchanged (-11.4 → -11.3 dB, flat loop to loop), the total 1.1 dB
  lower; unstable calibrations (Q21 β 600-1000) read -7 to -11 there, so the limit is -20 dB now.
  Models 1 and 2 bit-exact (golden-2, golden-14); model 3's golden renders build/tb303-golden-17. CPU
  unchanged. A/B 1029-1033 (a user's RESONANCE 10 and 9, Din Sync's every knob 0 at RESONANCE 100 %,
  #275000's L4 and L5: real, before, now). Lesson: compare a resonance's Q only with the ring at the
  same frequency; below the knob's top, check what a fix does to the positions under it.
- 2026-12-10, fix (GitHub #9, a user's report; Chris's go, unreleased): **the panel draws nothing
  at rest** but a blinking LED. Its timer repainted the whole editor 30 times a second: CPU on the
  message thread in every open window. It now repaints an LED and the bar's readings on their own,
  the whole panel only for POWER, the ROM, a parameter, and once a resized window settles (the
  still parts drawn again at its scale); SERVICE still sweeps its scope every tick. That showed
  the LEDs' readings wandered: the 30 ms persistence read at block ends ripples with the matrix's
  scan (a lit LED 0.83-0.96 from one look to the next). `Machine::led` now gives the average over
  the last whole scan cycle (0.88-0.92), and an LED redraws only past 1/32 of full or when its
  glow comes or goes: the LEDs on PC0-3 move a percent or two with the firmware's bus traffic, as
  their 47k/1 uF drivers average it. Sound unchanged (the LEDs feed nothing). Lesson: a timer
  compares what it draws with the last tick before it repaints; a multiplexed LED is read over
  whole scan cycles. `lemustest_instrument --idle tb303` (17.9 small repaints a second, 5 % of
  the editor) and tb303plugintest pass.
- 2026-12-09, accuracy, ACCENT's law in model 3 (unreleased, so changed in place). A user's second
  set: one pattern recorded at every RESONANCE position with ACCENT at 10, and at every ACCENT
  position with RESONANCE at 10, with a photo of the panel. RESONANCE: the plain notes' ring Q 1.31 /
  2.55 / 3.85 / 5.03 / 5.17 at 6-10, within 0.06 of model 2's track at each, and as flat from 9 to
  10, so its law stays. ACCENT: the unit's accent sweep peaks at 434 / 477 / 570 / 663 Hz at 7-10,
  model 3's at 471 / 609 / 696 / 696 (+4.2 semitones at 8): model 2's law (16-84 %) was fitted at
  RESONANCE 0 with every unit at the shipped VCA, and Din Sync's RESONANCE 75 and 100 % sets
  disagree with it the same way. **Model 3:** ACCENT's track from 5 to 95 % of the turn
  (`Calibration::accentDialLow`/`High`), fitted to the three units' accents together with each
  unit's own VCA side held: RMS error 1.48 → 0.69 (dB and semitones). The user's sweep 0.3 / 0.3 /
  1.0 semitones over at 7 / 8 / 9; Din Sync's accent at ACCENT 75 % with the other knobs at 75 / 100
  %: brightness −636 / −1560 cents against the unit's −598 / −1572 (was −364 / −1339). The knobs
  fitted to the same user's dry clip read ACCENT 9.3 under the new law (8.3 under the old); the
  photo shows ~9.5-10. Costs: Din Sync's 400 notes score 3.71 → 3.80; at every knob 0 its accent at
  75 % lifts 0.9 dB less than the unit's (was 1.3 more) and is brighter (Known inaccuracies, ACCENT
  against both units). The A/B scan over all scenes with a recording (long-term spectrum, dB from
  the recording, model 3 before → after): Din Sync's 175 4.12 → 3.88 (27 scenes closer by > 0.5
  dB, none further), #275000's 34 4.17 → 4.03, the RE-303's 32 2.77 → 2.79 (its settings 05 and 13
  at ACCENT 8 1.0-1.6 dB further, still closer than 0.2.8), acidvoice.com's and ADSR Sounds'
  unchanged. Scenes with anomalies: Din Sync's 90 → 82, the RE-303's 17 → 13; three of Din Sync's
  at ACCENT 25 % gained 1-3 cells (+10 to +13 dB, its accent at 3.24 s: stronger at 25 % than the
  unit's). The user's dry scene's ACCENT moved from 8.3 to 9.3 with it (0.4 dB
  from the recording either way). Check set: models 1 and 2 bit-exact against `build/tb303-golden-2`
  and `build/tb303-golden-14`; model 3's golden renders `build/tb303-golden-16`; corners 0 failing
  of 226 at each rate; `tb303plugintest`, `lemustest_tb303`, service checks 16 of 16, the
  standalone's `--service-test`, auval pass; CPU unchanged (6.2-8.0 % of a core per playing
  workload at 48 kHz, idle 0.9 %); paced deadline test: worst block 10 % of its time at 128, 30 % at
  1024.
- 2026-12-08, ux, the VCA's swing as a part in SERVICE (plan 21's row). PARTS has a second row,
  IC15 BA662 "output swing": 0.6 to 5.4 V (1.8 V mid-bar), 1.09 V as it ships (a double-click
  goes back), carets at the three recorded units' own limits (0.6, 0.7, 0.95 V). Picked
  (its row, or down from VR3), the chip is ringed on the board and the scope's caption says what it
  is; the dot on SERVICE follows it; the key list has its line. Parameter `vcaswing`, saved with
  the session. At its default nothing changes (a model 2 session still follows VOLUME there);
  moved, the output saturates that far over its bias whatever VOLUME, and 0.83 times as far under
  it, as the fitted pair (1.09 / 0.9 V). The plugin test's full accent over a plain note at VOLUME
  10: +4.1 dB at 0.7 V, +7.5 at 1.09, +10.9 at 2 V; from ~3 V up nothing flattens. To fit the row
  the scope's screen is 20 px lower (96) and a row 34 px (was 35). Bit-exact against the golden
  renders of models 1, 2 and 3 (`build/tb303-golden-2`, `-14`, `-15`); corners 0 failing of 226
  per rate; CPU unchanged (6.7-7.4 % of a core per playing workload at 48 kHz, idle 0.9 %); paced
  deadline test: worst block 15 % of its time at 128, 32 % at 1024, as on 2026-12-07 (the model 3
  round's 26 / 24 % didn't repeat). The standalone's
  `--service-test` ring check compared the scope's reading with model 1's 2.5 ms and failed since
  model 2's 2.0 ms factory trim: it now compares with what the trims say.
- 2026-12-08, accuracy, a user's report with recordings of one pattern on their TB-303 and on 0.2.8
  and 0.3.0: an accent peaks higher at VOLUME 7 than at VOLUME 10, and the unit's higher still.
  Reproduced. Models 1 and 2 took the fitted VCA limit as a fifth of the top the output's load
  allows, and that top falls with VOLUME's load: 1.08 V at VOLUME 7 and under, 0.94 V at 10. A loud
  accent stood ~1 dB less over the plain notes at full VOLUME (the plugin test's full accent's
  spikes: +7.65 dB at 7, +6.36 at 10), and plain notes at full CUT OFF flattened there too. No unit
  shows it. **Model 3:** the limit is the chip's own, 1.09 V whatever VOLUME
  (`Calibration::vcaSatV`; +7.75 / +7.61 dB). On the user's pattern at VOLUME 10, the accent's first
  five cycles' spikes over the plain notes': the unit 11.2-9.9 dB, model 2 9.1-8.8, model 3 10.0-9.1
  (RMS error 1.69 → 1.03 dB; at VOLUME 7 1.05 → 1.02); the A/B scan's long-term distance from that
  recording 2.83 → 0.40 dB at VOLUME 10 (0.46 → 0.39 at 7). At VOLUME 10 a new instance's loud
  accents peak 1.0-1.3 dB higher at the output than 0.3.1's; a session saved by model 2 keeps its
  own. The A/B scan over all 294 scenes with a recording (long-term spectrum, dB from the recording,
  0.3.1 → model 3): #275000's 34 scenes (rendered at VOLUME 10; its VOLUME isn't stated) 4.20 →
  4.17, acidvoice.com's 3 3.85 → 3.79, ADSR Sounds' 12 5.94 → 5.94, the RE-303's 64 2.75 → 2.77, Din
  Sync's 175 (VOLUME 6) 4.12 → 4.12; no new anomalies, no more bands worse than the shipped clip.
  The cost, accent by accent: #275000's unit flattens at ~0.7 V, so its accents' spikes in their
  first 60 ms stood 2.2 dB under ours and stand 2.9 dB under now (Known inaccuracies, The VCA's
  swing; plan 21). The accent's level at its start was looked at in the same round (Tried and
  dropped). Check set: models 1 and 2 bit-exact against `build/tb303-golden-2` and
  `build/tb303-golden-14` (`TB303_MODEL=1|2 tb303bench check`); corners 0 failing of 226 at each
  rate; `tb303plugintest` (two new checks: VOLUME doesn't move how far an accent stands over a plain
  note; a session saved by model 2 stays model 2), `lemustest_tb303` pass; service checks 16 of 16;
  CPU unchanged (6.1-7.4 % of a core per playing workload, idle 0.9 %); paced deadline test: worst
  block 26 % of its time at 128, 24 % at 1024. Golden renders `build/tb303-golden-15`. A/B 1005-1013
  (the recording, 0.3.1, model 3).
- 2026-12-07, fix, found porting the SYNC start to ro-drums-606 (0.3.0, released that day, had it):
  a start that came even 1.6 ms past a 16th played the whole pattern a 16th late, the next bar
  starting on step 16. The first clock waited for a 16th to begin, and a host that compensates
  latency runs the track ahead of its timeline, so a start from a bar comes with the first block
  already past it, by the 303's own 1.6 ms and by any plugin after it on the track (Logic: the
  TR-909's forum t/67). 0.2.8 started within that clock. Reproduced first (`--synclab` I: starts
  0 to 100 ms past a beat; 1.6 ms and more: step 1 +120 ms, the next bar on note 50). Now the first
  clock is that of the 16th the song is in, and each of the song's clocks goes out once, at its own
  time or as soon after as the firmware can take it (high and low for 1.15 interrupt periods each):
  step 1 comes 3.3 to 5 ms after the start, the clocks missed in a burst, the next steps within
  1.2 ms of the grid and the next bar on step 1, for starts 1.6 to 60 ms past a beat at 125 BPM. In
  a 16th's last clock (5 of 6 begun; 100 ms past at 125 BPM) there is no time to catch up and the
  pattern starts on the next 16th, as before. With a burst the first step's gate is as short as the
  burst. A loop of whole 16ths counts on from the new place; a start on a 16th, and the clock while
  it runs, are sample for sample as in 0.3.0. `--synclab` A to H as before; `tb303plugintest`
  passes with two new checks (a start past a bar; a start in a 16th's last clock) in place of "a
  start between two 16ths begins on the next one"; host test passes; golden renders bit-exact,
  models 1 and 2. Not tried in Logic.
- 2026-12-07, a user's report: with SYNC, the timing "drifting or slightly unstable" against a
  hardware 303 on DIN sync. Reproduced (`tb303plugintest --synclab`: every step of a 16-step pattern
  against a fake host's 16ths, over starts, starts inside the song, long runs, position jitter, a
  tempo ramp, loops and a host that stops calling): about every other start played the whole run
  one clock late (20 ms at 125 BPM), because RUN and the first clock rose on the same sample and
  a 303 can miss a clock that comes with RUN (`docs/sequencer.md` 7.3, Whittle; which starts
  missed went with the internal clock's phase). And a start between two 16ths left the 303's
  16ths up to a few clocks off the song's. Now the host is a careful DIN master: RUN when it
  starts, the clock line low until the song's next 16th and at least 1.15 interrupt periods
  (TM2; ~2.1 ms) after RUN; a jump off the 16ths, or a host that paused the plugin, drops RUN for
  3 periods and starts again on the next 16th. After: 40 starts each way, every step within −0.7
  to +1.2 ms of the grid (the first after a start on a 16th +1.6 to +4.8 ms); two minutes at five
  tempos and block sizes, no step gained or lost; both ends of TM2 hold. Loops of whole bars
  unchanged (seamless). No sound change: golden renders bit-exact, models 1 and 2. Four checks
  in `tb303plugintest`. Not tried in the user's host; the same report's "doesn't start until the
  track is clicked" is the endless tail of 2026-12-03.
- 2026-12-07, FULL CUT OFF's default (model 2): 2.3 kHz, from the measured unit's own law at the
  factory's TM3 (1.85 kHz at 2.0 ms). Decided 2026-12-07 from each recorded unit's own pot set to
  the notes' 2.0 ms: Din Sync's 2.03 kHz, #275000's 2.06, ADSR Sounds' 2.16, the two others 2.4
  and 2.7 (mean 2.28); it is also where model 1 shipped. SERVICE's row: the caret stays on the
  measured unit's pot (1.85 kHz), the tick on the printed part's (2.4), a double-click goes to
  2.3. Din Sync's 400-note score as it ships 10.25 (against that unit's own darker trims; fitted
  3.71). Check set: model 1 bit-exact against `build/tb303-golden-2`; corners 0 failing of 226;
  `tb303plugintest` (a new instance at 2.3 kHz), `lemustest_tb303` pass; service checks 16 of 16;
  CPU 6.5-7.4 % of a core per playing workload (unchanged over the week's rounds); paced deadline
  test: worst block 14 % of its time at 128, 31 % at 1024. Golden renders `build/tb303-golden-14`.
- 2026-12-07, model 1 against model 2 with TM3 and FULL CUT OFF dialled in to each recorded unit
  (no sound change): a grid of 7 TM3 rings x 8 tops for each model over all 249 scenes, then a finer
  pass around each unit's best, on the A/B scan's measures (mean of long-term, plain notes and
  accents note by note, dB). Din Sync's 6.00 -> 2.45 (146 scenes closer with model 2, 3 with model
  1; best at TM3 2.8 ms, 1.42 kHz), #275000's 3.71 -> 2.66 (12 / 2; 2.65 ms, 1.53 kHz), ADSR Sounds'
  3.19 -> 2.62 (4 / 2; 3.0 ms, 1.42 kHz; its plain notes 3.82 -> 4.04), acidvoice's TB-303 4.35 ->
  2.65 (3 scenes), the RE-303 4.18 -> 3.18 (18 / 6). Every TB-303 dials in at or past the notes'
  2.5 ms limit; the RE-303, built new, between the notes' nominal and the limit. A unit's trims are
  its own: the model is judged with them dialled in, the shipped defaults are a separate choice.
  SERVICE's printed-part tick on FULL CUT OFF moved to 2.4 kHz (VR3 at the A law's printed 15 % at
  the factory's TM3; 2.2 was the whole nominal schematic's top in model 1's terms).
- 2026-12-06, the factory's TM3 (model 2): 2.0 ms, the service notes' own, from 2.5 ms (decided
  2026-12-06: model a unit calibrated as Roland set it; the measured units are older, trimmed past
  the notes' limit). Full CUT OFF at default 1.85 kHz (from 1.46), the PARTS row's measured-unit
  mark with it; model 1 keeps 2.5 ms and 2.3 kHz. As it ships, the A/B scan (2.5 -> 2.0 ms): Din Sync
  2.12 -> 3.56 dB long-term, #275000 2.40 -> 3.43, ADSR Sounds' 1.68 -> 3.16, acidvoice's TB-303
  3.05 -> 2.20, the RE-303 4.19 -> 2.46; Din Sync's 400-note score 3.99 -> 7.61 (0.2.8 as shipped
  9.88). Check set: model 1 bit-exact against `build/tb303-golden-2`; corners 0 failing of 226;
  `tb303plugintest` (a new instance at 1.85 kHz), `lemustest_tb303` pass; service checks 16 of 16
  (TM3's ring 1.99 ms). Golden renders `build/tb303-golden-13`.
- 2026-12-05, accuracy round: ENV MOD against its dial (model 2; plan 19 and 20's ENV MOD). Din
  Sync's plain notes at full RESONANCE rang 3-4.5 semitones high at ENV MOD 25-50 % and up to 3.5 low
  at 75 %; every knob near half was 4-8 dB too bright at 0.6-3.2 kHz on Din Sync's and ADSR Sounds'
  units. ENV MOD's track now starts 16 % into the knob's turn and ends at 90 % (like CUT OFF's,
  RESONANCE's and ACCENT's), with the A law's printed 15 % at mid on a field of its own
  (`Calibration::envModTaperMid`; CUT OFF keeps 24 %). Fitted by coordinate search on the A/B
  scan's measures (long-term distance, plain notes and accents note by note, as the plugin ships)
  over Din Sync's 168 scenes and #275000's 34; the optimum is flat within ±0.02 of the dial ends.
  As it ships, dB, before -> after: Din Sync long-term 2.53 -> 2.12 (66 scenes better by >0.3 dB, 18
  worse), plain notes 3.19 -> 2.74, accents 2.99 -> 3.01; #275000 2.38 -> 2.40, 3.61 -> 3.53, 2.73
  -> 2.58; ADSR Sounds' (not in the fit) 2.40 -> 1.68, 5.29 -> 4.52, 3.61 -> 3.29; acidvoice's
  TB-303 unchanged; the RE-303 4.07 -> 4.19 (a replica). 910's first note +4.5 -> +2 semitones.
  Din Sync's 400-note score (`dinsync_fit`) 3.639 -> 3.714 (level and resonant-peak terms; it is
  the score that missed the half-knob gap). Check set: model 1 bit-exact against
  `build/tb303-golden-2`; corners 0 failing of 226; `tb303plugintest`, `lemustest_tb303` pass;
  service checks 16 of 16; CPU: no new work per sample (one comparison), the bench not readable
  under the machine's load. Golden renders `build/tb303-golden-12`.
- 2026-12-05, accuracy round: the accent sweep at high RESONANCE (model 2). VR4-B back at its
  printed 50k (model 1's 37.5k was fitted to acidvoice's accents) and C13 1.2 µF, chosen from four
  candidates (as it was, C13 1.4, VR4-B 50k, both) on every recording through tb303render as the
  plugin ships. Din Sync's accents at RESONANCE 100 %, ENV MOD 25 %, first 50 ms: 5.5-7.5 ->
  2.2-4 semitones over the recording; #275000's A7 4-6.5 -> 1.5-4 (heard: lower, not yet as low
  as the real one). The median over Din Sync's accents at RESONANCE and ACCENT 75-100 % +163 ->
  +21 cents (an average that hides the full-RESONANCE notes). Din Sync's 400-note score 3.679 ->
  3.639. Long-term, dB: Din Sync 2.57 -> 2.53 (RESONANCE 75 %+ 2.77 -> 2.59), #275000 2.50 ->
  2.38 (3.63 -> 3.37), ADSR Sounds' 2.39 -> 2.40. Accents note by note: Din Sync 2.91 -> 2.99,
  #275000 2.86 -> 2.73, ADSR Sounds' 3.81 -> 3.61. The accent at CUT OFF 0, first 30 ms against
  the recording: Din Sync +0.3 -> +1.2 dB, #275000 −1.7 -> −0.6. A/B 909-922. Check set: model 1
  bit-exact against `build/tb303-golden-2`; corners 0 failing of 226; `tb303plugintest`,
  `lemustest_tb303` pass; service checks 16 of 16; CPU unchanged (`tb303bench` 6.0-7.6 % of a core
  per playing workload). Golden renders `build/tb303-golden-11`.
- 2026-12-03, the deep dive (no sound change): every recording against model 2 and 0.2.8 with
  `tools/host/abscan.py`, 249 scenes (new A/B sets: Din Sync's 168 settings 696-863, #275000's
  other takes 675-695, ADSR Sounds' 12 663-674). Model 2 is closer on all four TB-303s (Din Sync
  4.39 -> 2.44 dB, #275000 2.66 -> 1.67, ADSR Sounds' 6.10 -> 4.34, acidvoice.com's 5.14 -> 4.03);
  the RE-303, a brighter replica, 3.47 -> 3.66. Gaps ranked: every knob near half (plan 19), the
  accent sweep against ENV MOD (plan 20), the accent's first peak (17), the top octave on one unit.
  Not gaps: #275000's top octaves (L6, L7 clip; his clean takes within ±1.7 dB at 4-10 kHz), his
  frame-by-frame distance (10.4 dB: his notes land 5-25 ms off the grid), ADSR's and acidvoice's
  above 16 kHz (band-limited recordings). Two refits tried and dropped. Golden renders
  `build/tb303-golden-10` (golden-8 predated the hiss commit's final value).
- 2026-12-03, the hiss a note carries: both measured units' notes hiss white, ~14 dB over their
  recordings' floor between notes (#275000), so it comes with the VCA; ours had none. The BA662's
  input noise, 16 nV/sqrt(Hz) (`Calibration::vcaNoiseNv`, model 2): within 1 dB of both units at
  2-16 kHz against the note. It was the accent's "dark tail" at CUT OFF 0: the accent's energy above
  1.5 kHz now within ±2 dB of both units through its first 120 ms (it was 10-18 dB short). The A/B
  scan: Din Sync 2.5 -> 2.3 dB (frame by frame 4.1 -> 3.7), the rest within 0.1 dB. Din Sync's
  score 3.64 -> 3.68 (its recordings' own floor). Seeded, so renders repeat; asleep it costs
  nothing (idle 0.77 % of a core). Golden renders `build/tb303-golden-8`; model 1 bit-exact.
- 2026-12-03, the accent at CUT OFF 0 (plan 17, found by the A/B scan): a joint refit with Din
  Sync's 400 notes and both units' accents at CUT OFF 0 (`accjoint`: R72, VR4-B, C13, the MEG's peak
  and C62, DECAY's pot, ENV MOD's law): R72 86k, the MEG's peak 9.58 V, ENV MOD acting from the start
  of its turn (its dial 0, was 12 %). Score 3.69 -> 3.64 (as it ships 4.04 -> 3.96); the accent
  term 13.9 -> 12.7 dB. The A/B scan against the recordings (long-term spectrum): #275000 1.9 ->
  1.7 dB (0.2.8 2.8), Din Sync 2.8 -> 2.5 (4.4), acidvoice.com's TB-303 5.0 -> 4.0 (5.1), its
  RE-303 4.9 -> 3.7 (3.5). The accent's lift on both units unchanged within 0.3 dB. Golden renders
  `build/tb303-golden-7`; model 1 bit-exact; corners 0 of 226.
- 2026-12-03, the resonance near the top of the range (A/B 628): ~3.5-6 dB too strong against both
  measured units at 10-16 kHz, the schematic's own (SPICE agrees with the model there), there in
  model 1 too but at 17-20 kHz. Model 2's loss in the loop growing with the ladder current
  (`Calibration::resLossI` 1.1 mA; `ladderIMax`, the current's soft limit, now a value too, 0.65 mA
  unchanged): Din Sync's every-knob-100 % note within 0.5 dB, its score 3.75 -> 3.69 (as it ships
  4.08 -> 4.04); on 628 the 10.9-18.4 kHz band 7.5 dB lower. Golden renders `build/tb303-golden-6`;
  model 1 still bit-exact; corners 0 of 226.
- 2026-12-03, bug (a user, by email, in Bitwig): the 303's own sequencer didn't play when its track
  was soloed while another track was selected. Bitwig's default suspend ("Trust plugin") stops
  calling a plugin once its reported tail (0.5 s) has passed with no notes coming in, except on the
  selected track, and the sequencer runs inside process(). The tail is endless now
  (`getTailLengthSeconds`: JUCE's kInfiniteTail; the plugin still sleeps by itself). Not tried in
  Bitwig here; `tb303plugintest` checks the tail.
- 2026-12-03, the filter errs high (decided 2026-12-03): model 2 ships TM3 at 2.5 ms, the
  service notes' slow limit, not the fitted 2.65 ms, and FULL CUT OFF at the measured unit's law
  there (1.46 kHz): every CUT OFF ~1 semitone above both measured units. Din Sync's score as it
  ships 4.08 (the fitted unit 3.75, 0.2.8 as shipped 9.88); the accent within ~1.5 dB of both
  units. Tried first and dropped: the notes' own 2.0 ms (1.85 kHz, score 7.25), too bright
  against #275000 (CUT OFF 5 +5.5 semitones; heard in A/B 415). Golden renders
  `build/tb303-golden-5` (then golden-6, below); model 1 still bit-exact against golden-2. A/B: the acidvoice.com
  scenes rebuilt the same way (604-606 its TB-303's accent tests, 607-638 its RE-303), 0.2.8 in
  every set rendered through the released 0.2.8 plugin. About credits the recordings (`MachineInfo::credits`): Din Sync's
  set, and those contributed (#275000's owner, acidvoice.com's TB-303 and RE-303).
- 2026-12-03, accuracy round, model 2 (`kModelVersion` 2; sessions saved before keep model 1, bit-
  exact against 0.2.8: `TB303_MODEL=1 tb303bench check build/tb303-golden-2`). FULL CUT OFF ships
  at the measured unit's own law (decided 2026-12-03; 1.37 kHz at the fitted TM3, 2.3 before). Then the
  accent: model 1's 2.5-4.3 dB shortfall was mostly the 2.3 kHz FULL CUT OFF (at the measured
  unit's law it matched Din Sync's at 50 and 100 %), the rest an S-shaped law against the dial on
  both units (25 % gives no accent, 75-80 % ~3 dB more). The same shape on every knob: each pot's
  track against its dial (`Calibration::cutoffDialLow` ...), fitted with the unit refitted around
  it. Din Sync's 400 notes: score 4.89 → 3.75; log-spectral distance 2.9 → 2.6 dB, early
  brightness 388 / 410 → 242 / 272 cents, late 184 / 174 → 84 / 94, level 0.8 → 0.4 dB,
  resonant peak 148 / 135 → 152 / 98 cents. #275000: CUT OFF with TM3 and FULL CUT OFF alone
  44 cents RMS (−165 to +262 per tick before); the accent within ~2 dB at every tick (2.5-3 dB
  short at 8 before). Per-model factory trims (TM3 2.5 ms in model 1, 2.65 in model 2) and FULL
  CUT OFF's law; `tb303render --model N`; `tb303bench` `TB303_MODEL=N`; plugin tests for the
  versions. CPU: three clamps a block, none measurable. A/B: 415-427 (#275000) and 592-596 (Din
  Sync's: ACCENT 25 and 75 %, RESONANCE 50 %, every knob at 25 and 50 %), each the real unit,
  0.2.8 and the next version. Tried and dropped on the way: one law for RESONANCE and ACCENT
  together (they want different ends).
- 2026-11-30, accuracy round: a fourth unit, TB-303 #275000 (an owner's recordings of the record
  page's 17 takes at 120 and 40 BPM). No change to the sound; what it found waits on decisions
  (plan 17-20). `tools/compare/owner.py` (grid, pitch, ring, cutoff, harm, sweep, env, accent):
  each take cut on its step grid (every note within ~10 ms of it), each note measured on its own,
  against tb303render at the same knobs and the unit's pitch (TM4 −3.1 cents, TM5 1.00105). Found:
  CUT OFF 6-9 semitones high against it except at mid, its full CUT OFF 1.45 kHz beside Din Sync's
  1.35 (the two units within ~100 cents through a full-ENV MOD note); ACCENT 2.5-4.3 dB short above
  half on both units; acidvoice's notch not in it; pitch no gap. A/B scenes 415-427 (his take,
  ro-mono-303 as it ships, and at his TM3 and FULL CUT OFF). Check set unchanged (no code change).

- 2026-11-29, UX (Chris's rule): the knobs read their 0-10 scale to two decimals (a tenth was too
  coarse to tune by, ko-mono-20's VCO 2 PITCH); TEMPO's BPM and the trimmers keep theirs.
- 2026-11-24, UX: the PARTS row marks both values: a tick at the printed parts' 2.2 kHz, a caret at the
  measured unit's 1.35 kHz; the caption is their legend (as the 909's and 808's).
- 2026-11-24, CUT OFF MAX leaves the bar for SERVICE (with the 909's BD PITCH and the 808's BD
  DECAY MAX, the same day): under the trimmers, PARTS, where units differ, with one row, VR3 CUT
  OFF (the "fullcutoff" parameter, unchanged: sessions keep their value, the sound doesn't
  change). Picked like a trimmer (its row, up/down past TM6), it rings VR3's knob on the board
  with a tag, the scope's caption says what it is (a typical unit 2.30 kHz, the printed parts 2.2,
  the measured unit 1.35), and the instruments stay on TM3's TP6; dragged along its row, shift
  finer, the wheel, a double-click back to 2.3 kHz; the tick is the printed parts'. The trimmer
  rows went from 45 to 35 px to make room. The dot on SERVICE now also shows the part moved. The
  bar is SYNC, SERVICE, `?`. Check: the editor's `--service-test` (a PARTS line).
- 2026-11-17, session load keeps the selected pattern (a user's email report, in Bitwig): a session
  restored the pattern RAM but then cold-booted the CPU, whose own RAM holds the selected pattern,
  so it reopened on pattern 1. It now loads the whole board as saved (CPU, its RAM, the latches),
  as the 909 does: a loaded session is a unit that has been on a while; only the POWER switch
  boots. The state is also saved and loaded under
  the processor's callback lock now, which its processBlock takes (a host may load a state while
  playing). Check: `tb303plugintest` 6d.
- 2026-11-16, solver check (tooling): every iterative solve of the voice now counts what it did
  (`core/solver_stats.h`, by solver, in the voice's probe: solves, retried, unconverged, the most
  iterations), and `tb303corners` (`tools/corners`) renders 226 cases of the controls' extremes
  (CUT OFF, RESONANCE, ENV MOD, ACCENT and DECAY at their ends, both waveforms, MIDI notes 0-127
  with accents and slides, TM3 and FULL CUT OFF at their ends, knobs swept, jumped and set at
  random every block) at 44.1, 48 and 96 kHz, and fails on any unconverged solve, broadband noise
  (median spectral flatness over 0.2: the 303 has no noise source), output out of bounds, or a
  restart after a non-finite sample (20-30 s). On an SH-101 one such solve, accepted unconverged,
  had turned a self-oscillation into white noise, and no other check could see it. On the 303 as
  it shipped (0.2.3) it found:
  - the Q8 square shaper's Newton stopped at 8 iterations; where the saw resets, the jump through
    C10 needs up to 29 (its steps are limited), and about one VCO sample in a thousand, one at
    nearly every reset, went on unconverged (161 299 of 163 million at 48 kHz). Now up to 40;
  - D36 (the one-shot into C41) started its solve from 0 V at every sample of the pulse and needed
    34 iterations against a cap of 30 (the C41 solve around it converged regardless); it starts
    from its last drop now. D24 needed up to 38 when an accent's drive jumps (184 samples at
    48 kHz); the diodes' cap is 50;
  - pin 1's current under a nanoamp: Newton's slope, from a difference step a third of the current,
    bounced between the bracket's ends ~2e-11 A apart for good (4 samples at 48 kHz, the knobs
    jumping); bisection finishes it now.
  The ladder converges within 5 iterations everywhere (cap 6, now 8) and gets the SH-101's safety
  net anyway: a sample that doesn't converge is done again from its start in 2, 4, 8 and 16 steps
  with its inputs held (with the cap cut to 4, the 1669 samples that need 5 at 44.1 kHz all
  converge in halves, no noise). The accent node, Q36, C41, C42 and the expo converter converge
  with room to spare; no case has noise (the noisiest flatness 0.046). The check fails every case
  with the shaper's old cap, and every case with the ladder's cut to 2 and no retry. Two solves
  that stop short by design are left as they are (Known inaccuracies: the MEG's discharge, pin 1's
  current near zero).
  The sound: `tb303bench` bit-exact against golden-0 with the counting and the safety net alone.
  With the fixes, at most −67.8 dBFS (`resmax-cutmax`, 44.1 kHz) and the difference's RMS 96 dB or
  more under the signal; its peaks are events under a millisecond (under 0.09 % of the samples)
  where a note's VCA opens or closes and pin 1's absolute tolerance lets a change far down the
  digits move its current; `idle` identical. The shaper's fix changes the square's edges at high
  notes: through the whole voice (a held note, CUT OFF full) RMS −98 dB re the note at C4 and
  under, −61 to −80 dB at C5 (the top of the unit's range, TRANSPOSE UP), −50 to −62 dB at C6 and
  above (MIDI only), harmonics within 0.3 dB to C6. Against SPICE the square at C1-C5 is as
  before (C5's 8th-16th harmonics +2.79 dB, `compare_vco.py`); at C6-C7, outside the script's
  notes, neither version is consistently closer. `kModelVersion` stays 1: whether the high square
  notes' change needs version 2 (with the old cap for older sessions) is open. New golden renders
  `build/tb303-golden-1`. Instructions +1.2 % (`tb303bench time`, 135.5 → 137.1 G; the counting
  is most of it). `tb303plugintest` and `lemustest_tb303` pass, service checks 16 of 16; the
  control circuits' model side (`tb303blocks env`, every `compare_env.py` scenario) within 1.3e-8 A
  of I_ABC and 0.16 mV of GATE_INT of before.
- 2026-11-11, accuracy round: a third unit, the RE-303 (32 clips at 16 knob settings). No change
  to the sound: its trims, pot law and envelope fitted within the parts' ranges explain all but
  ENV MOD at mid DECAY (plan item 13); the pot law is the unit's (worse on Din Sync's notes), the
  envelope agrees with Din Sync's fit. The shipped FULL CUT OFF (2.3 kHz) sits beside its 2.0 kHz;
  Din Sync's 1.35 kHz scores far worse on it (6.90 dB against 4.79). Tools: `tools/compare/re303.py`
  (compare, fit, pitch), `tb303render --top HZ` and `--fullcutoff`, `dinsync.py` taking
  `TB303RENDER` from the environment. Check set before and after the same (no sound change):
  `tb303plugintest` and `lemustest_tb303` pass, golden renders in `build/tb303-golden-0`, bench
  6.5-7.4 % of a core per playing workload at 48 kHz (`tb303bench`, this Mac), asleep 0.8 %.
- 2026-11-01: 0.1.5 (1b3e733). Artwork: a file per place (`maker`, `name`, `model`, `tagline`) in
  `artwork/tb303/` in the ROM folder, drawn as it looks; one ROMs pop-up; no blank pack written,
  untouched ones taken out (c200671).
- 2026-10-31: MIDI: an overlapping note of the same pitch slides (ties) rather than going silent; the
  sustain pedal (CC 64) makes every note slide; the firmware's and MIDI's renders of accented slides
  agree to 44 dB (26aa5a2).
- 2026-10-29: 0.1.4 (eb1f4fe): keys held by a right-click named in the status bar; what's new on
  update (8c5f7cf).
- 2026-10-15: 0.1.2 and 0.1.3: a right-click latches a panel key (c34e047); no CLEAR MEMORY in the bar
  (ecf8135); AGPL notices, the publish script, the clean-room note on `docs/firmware.md` and
  `tools/dis650.py` (52b65e7).
- 2026-10-14: 0.1.0 and 0.1.1 (4f9d54b): POWER on VOLUME, as the unit's ganged switch; CUT OFF MAX
  ships at 2.3 kHz rather than the fitted unit's 1.35; SERVICE's boards part by part from the service
  notes' drawing (3bc1fcb); the first-start ROM prompt (0fbffd2).
- 2026-10-13: SERVICE: the boards, the six trimmers (`core/trims.h`), a scope, a counter on the VCO
  and a meter on CV OUT at the notes' check points; TM3 replaces VCF TRIM; trims saved (ec7cecc).
- 2026-10-12, accuracy round: the accent sweep (VR4-B 37.5k): acidvoice's accents had topped out
  1.3-2.3 semitones short, now within −70 to +30 cents (mean error over the first 60 ms 160 → 68
  cents, plain notes 108 → 86); Din Sync's accented notes' first 150 ms 200 → 180 cents; score
  4.885 → 4.890 (419a9d6).
- 2026-10-12, accuracy round: the attack (pin 1 −80 mV): half level 1.7 ms after the sound starts,
  was 7.5 (RMS error over the first 5 ms 4.1 → 1.7 dB), release, accent level and score unchanged;
  the VCA's swing (a fifth of the chip's): Din Sync's accents' peak against RMS 16.5 → 14.4 dB (real
  14.1), spikes 15.1 → 10.4 dB (real 10.9); CUT OFF MAX a slider, 1.2-3 kHz (b7566a9).
- 2026-10-11: ships as its own plugin, ro-mono-303, code R303 (7e229bf).
- 2026-10-10: no factory patterns, as the original; Space goes to the DAW in a plugin (959e651);
  release builds, the model version in sessions, the update check (074551f).
- 2026-10-09, CPU round: the voice 38 % less, the same sound: 17-19 % → 10.5-11.7 % of a core at
  48 kHz playing; worst difference −138.5 dBFS against the previous renders, not growing over 20 s at
  full resonance; the service checks pass (0837561). Sleep when idle: about 0.1 % of a core asleep,
  against 15 % (443f49d).
- 2026-10-09: voice mode without the CPU ROM (d7e1e0d); the tempo clock runs while stopped and RUN
  restarts it in phase (about 1 start in 10 had lost its first step) (9d9a146); `tools/probe`, a
  black-box harness (c3a6b2a).
- 2026-10-08, accuracy round: the unit fitted to Din Sync's 400 notes (TM3 2.5 ms, Q21 β 385, MEG
  9.3 V, DECAY 860k, two-segment pot laws): score 9.76 → 4.89; log-spectral distance 3.0 dB (Roland's
  software 3.3, the unit's retakes 2.4), resonant peak within ~140 cents (360), level within 0.8 dB
  (1.7). The hardware panel the only view (8fc14d8).
- 2026-10-07, accuracy round: every block against ngspice of the transcribed schematic and the BA662
  at transistor level (b7b58f0): accent at half ACCENT +4.1 dB (SPICE +4.1), note start 6.7 ms
  (7.0), the release ~6 → 13.8 ms (SPICE 14.1); gain ranks from the data sheets (7f46628); Q21's stage
  2.5 % less gain (f3a8015); the whole voice within 0.1-0.3 dB in level, 0.2-1.4 dB in harmonics
  (3f6f8a9). Service checks 16 of 16.
- 2026-10-07: the port into Lemus's shared host (6a5b11d).
