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

- **One user's unit's CUT OFF 5-7** (2026-12-25): on its owner's TM3 and FULL CUT OFF the resonant peak sits 64 cents
  under the unit's at CUT OFF 5 and 112-133 over at 6-7. The pot's two-segment law can't follow the unit's own steps
  (`docs/units.md`); a third segment is the next thing to try, against all 58 clips and the owner's ear.
- **One user's unit's resonance climbs with the cutoff faster than the model's** (2026-12-19): the stop at
  98 % splits it, low cutoffs ~1 dB hot and the top (CUT OFF 9-10) ~1 dB short. No part tried gives the
  shape (Done, 2026-12-19); the next thing to look at is what in the loop gains with the ladder current.
- **Note attacks brighter than one user's unit.** The first ~10 ms of each note carry 1.5-5 dB more 0.5-8 kHz
  than that unit's at ENV MOD 3-10, while the note body is within about 1 dB (2026-12-19, measured by time
  since note-on, so the unit's notes starting ~2 ms late don't count). Not the MEG: model 4's C62, C55 and
  MEG follow SPICE within 0.02 V from 0.3 ms after note-on, one sample (~25 us) ahead before that
  (model 3's MEG does rise about twice as fast: `TB303_CIRCUIT=3` for `tools/spice`'s comparisons).
- **That unit's resonance starts low over a run's first notes.** After silence its ringing sits 200-240 cents
  under the run's own level on the first note and 50-95 under on the second at ENV MOD 8-10 (ours 150-185 and
  0-15); at ENV MOD 0 the first note alone, 215 (ours 90). SPICE's MEG is full by the second note at DECAY
  0.9, as ours is. Neither a shorter Q38 pulse (C54) nor a slower C62 charge (R152) gives the pattern: what
  moves the second note 60 cents drops the first 300-600. Waits on data: a note repeated after a long rest
  at ENV MOD 0 and 10 would show whether the first note's dip is the unit's or the recording's.
- **Every knob near half: 0.6-3.2 kHz** (the A/B scan, 2026-12-03). The long-term spectrum against
  the recording, mean over 0.63-3.2 kHz, since ENV MOD's dial (Done, 2026-12-05; before it): Din
  Sync's every knob 50 % +1.6 / +0.7 dB saw / square (+4.9 / +3.7), ADSR Sounds' "half" takes +2.0 to
  +4.7 (+5.5 to +8.3), Adolf's E2 (every knob 5) −1.1 (+2.0); his S1 (the same knobs, a bass line
  with slides) −4.5 (−1.3): darker against E2 by ~3.4 dB before and after, so S1's own (plan 18).
  A/B 774, 775, 667, 664, 417, 415, 686.
- **The accent sweep at high RESONANCE** (the A/B scan, 2026-12-03). With CUT OFF, RESONANCE, ACCENT
  and DECAY at 100 % and ENV MOD 25 %, Din Sync's accents ring 1.2-2.6 semitones high over their
  first 50 ms (5.5-7.5 before VR4-B and C13's change, 2.2-4 before ENV MOD's dial; both 2026-12-05),
  and 1.5-2.3 at 80-150 ms (0.5-1.2 before the dial). Adolf's A7 (ENV MOD 0, RESONANCE and ACCENT
  10, CUT OFF 5) 1.5-4 semitones high (was 4-6.5): at ENV MOD 0, the sweep itself. A/B 909, 910,
  913, 914; 845, 847, 849, 427, 683.
- **ENV MOD at 25-50 % with CUT OFF high.** Din Sync's plain notes at CUT OFF, RESONANCE and DECAY
  100 %, ENV MOD 25 %: the resonant peak ~2 semitones over the recording's (2.4 kHz) at TM3 2.5 ms
  (4.5 before ENV MOD's dial, 2026-12-05). Left over at full RESONANCE: the error depends on CUT OFF
  and DECAY as well (at ENV MOD 100 %: CUT OFF 25-50 % +2.5 semitones, 75 % −0.5, 100 % +1),
  which no single pot law gives. Only Din Sync's unit has these settings. A/B 909, 910.
  On its row (2026-12-14, `units/tools/respeak.py`, each note tuned and at its phase) the peak
  stands 150-210 cents high there and 2-5 dB under the fundamental's level against the unit's;
  neither model 2's loss (`resLossI` 0: no change) nor moving the peak 50 cents changes the
  height. Below 1 kHz both units' full-RESONANCE peaks match within ~1 dB.
- **The top octave on Din Sync's unit:** 12.7-16 kHz 1.6-3.4 dB under the recording (0.2.8 +2.4 to
  +0.3). The other recordings stop below it, so one unit only; may be its recording chain.
- **Brightness in the first 100 ms.** Against Din Sync's notes, mean over saw / square: 242 / 272
  cents from the real unit's (the unit against its own retakes: 41 / 60; model 1: 388 / 410); later
  in the note (0.6-1.2 s) 84 / 94 cents (33 / 30; model 1: 184 / 174). The whole spectrum:
  log-spectral distance 2.6 / 2.6 dB (2.5 / 2.2; model 1: 2.9); level 0.4 dB (0.1; model 1: 0.8).
  The knobs' dials took about half of it (below). Much of the rest near mid RESONANCE was the wiper's load (Done,
  2026-12-23): over the first 50 ms, note by note, Din Sync's 117 -> 59 cents on its row; what is left, plain notes
  ~40-65 cents dark at RESONANCE 5-10, is ~0.1-0.2 dB on the fundamental, not located.
- **KT's ENV MOD sweep is slightly bright.** At RESONANCE and ACCENT 10, CUT OFF 2, ENV MOD 9 stands 1.2-1.7 dB
  over the unit's recording at 2.4-3 kHz, just over the resonant peak, and 0.5 dB over 1 kHz in a note's first 40 ms;
  ENV MOD 5-8 0.9-1.3 dB over 1-4 kHz. Heard as slightly brighter (2026-12-23), the same before and after the
  converter was put right. Not general: over KT's 58 clips brightness is within 1 cent (median). Not located.
- **Resonant peak.** 152 / 98 cents from Din Sync's on average (retakes 95 / 43; model 1: 148 / 135);
  the sets with the other knobs at 25 % +121 cents (model 1: +258), at 75 % −142.
- **The resonance near the top of the range: fitted, not explained.** On both measured units the
  whistle at 10-16 kHz (every knob 100 %) stands 4-6 dB under what the schematic gives, and SPICE
  of the schematic rings as hard there as the model (at RESONANCE 0.9 its decay per cycle within
  0.15 dB of the model's at 3-15 kHz). At low cutoffs full RESONANCE matches Din Sync's unit within
  0.1 dB. Model 2 takes it out with a loss growing with the ladder current (`resLossI` 1.1 mA,
  fitted to Din Sync's note: now within 0.5 dB of it; Adolf's, a clipped take, still +2.5 to
  +3.3 dB). Din Sync's sweep now starts where its unit's does with every knob at 100 % (16.1 / 17.7 kHz on
  the first two notes against 16.4 / 17.8; 15.3 / 16.6 before the converter was put right, Done, 2026-12-23).
  Adolf's starts 250 cents over his with every knob at 10 (120-150 before): his MEG's peak, 10.17 V against
  the schematic's 9.96, was fitted on the old converter's droop, and what takes the top down (the MEG, R63)
  takes his other settings away with it. Heard first on acidvoice.com's RE-303 setting 11 (A/B 628): model 1 had the same excess at
  17-20 kHz (0.2.8 at FULL CUT OFF 1.35 kHz whistles as loud: A/B 660-662).
  Model 3's RESONANCE stop (Done, 2026-12-11) takes it further down: with every knob at 100 %,
  4-16 kHz now stands 3-5 dB under Din Sync's (was within 0-2). Without the loss it comes back ~1 dB
  but the A/B scan moves away elsewhere (Tried and dropped, 2026-12-11).
- **The accent at CUT OFF 0, ACCENT 7.5-8.** Measured in whole periods from each note's own start
  (band-passed energy, over the plain note's), both measured units' accents at CUT OFF 0 and
  RESONANCE 0 open further than ours at ACCENT 75 % (Din Sync) and 8 (Adolf's): 0.5-4 kHz 2-9 dB
  short over the first ~60 ms, and a little quieter (A/B scan: Adolf's A4 4.9 dB from the
  recording, Din Sync's 75 % 2.7 / 3.1). At ACCENT 25-50 % and 10 it is within ~3 dB (ACCENT 10's
  first period 1-5 dB bright, from the VCA's flattening: without it 5 dB dark); with the other
  knobs at 25-100 % (Din Sync's B5-E5, D2, E2) and at RESONANCE 10 (Adolf's A6-A7) within ~2-3 dB.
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
  track model's, at 50 and 100 % the same; Adolf's CUT OFF fits it at tick 3 (+180 cents
  without). Fitted to Din Sync's 400 notes (score 4.89 → 3.75, with CUT OFF and ENV MOD's law,
  DECAY's and TM3 refitted: 2.65 ms at the knob's centre) and to both units' accents
  (`owner.py accent`, the lift over 5-150 ms: 1.34 → ~0.9 dB RMS). Whether it is the pots' travel
  past their tracks or the knobs' scales against the pots isn't known: a knob's travel measured
  against its scale on a unit would say.
- **CUT OFF against two measured units.** Adolf's L3-L7 (RESONANCE full, ENV MOD 0;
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
  +2.4 / +6.3 / +10.5). Adolf's at CUT OFF, RESONANCE and ENV MOD 0 (A#1, C2, G2), ticks 0 / 3 / 5 /
  8 / 10: his −1.6..−2.8 / −0.7..−1.6 / +1.4..+2.2 / +8.6..+9.2 / +10.2..+11.4, ours −1.6..−3.3 /
  −1.1..−2.8 / −0.3..+1.1 / +10.0..+10.8 / +11.2..+12.3. Model 1's shortfall was mostly its
  shipped 2.3 kHz FULL CUT OFF (a brighter CUT OFF 0, so the accent's sweep lifts less; at the
  measured unit's law it matched Din Sync's at 50 and 100 %), the rest the dial. Model 3's ACCENT
  law (5-95 %, Done 2026-12-09) trades some of this for the accents at high RESONANCE: Din Sync's
  saw at every knob 0, 25 / 50 / 75 / 100 %, real −0.0 / +3.5 / +10.6 / +13.9 dB, model 3 +0.7 /
  +3.2 / +9.7 / +14.5 (with model 2's law +0.1 / +3.2 / +11.9 / +14.5), and the accent at 75 % 480
  cents brighter against the plain notes than the unit's (model 2's law 290); Adolf's ticks at
  RESONANCE 0, RMS error 1.00 → 0.93 dB.
- **Accented low notes: acidvoice's notch isn't in Adolf's.** acidvoice's accented A#1s at CUT
  OFF 0: the 5th harmonic (291 Hz) 16 dB under ours, the 10th-11th 7-8 dB under (Din Sync's
  accented C2 dips at the 4th-5th harmonic, ours at the 6th). Adolf's A1-A5 (the same A#1, CUT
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
  ~0.6 V, Adolf's 0.64-0.75 V, Din Sync's 0.88-1.02 V, and a user's unit played at VOLUME 10 not
  at all up to its loudest spikes (~1.3 V). So ours flatten later than three units and sooner than
  one: an accent's spikes in its first 60 ms stand 1.2 dB over Din Sync's and 2.9 dB over Adolf's
  (0.1 and 0.6 dB with each unit's own limit), and 1.0 dB under the fourth's. From model 3 VOLUME
  doesn't move it (Done, 2026-12-08). Waits on data: which part sets it (in the circuit as
  transcribed nothing limits there). No SERVICE row for it (Declined, 2026-12-12); which unit the
  default follows is plan 21.
- **Full RESONANCE, unit to unit.** The plain notes' ring Q at RESONANCE 100 %, ours with its ring
  at the unit's frequency (model 3, Done 2026-12-11): a user's unit -3 %, Din Sync's -1 %, Adolf's
  -12 to +13 % from CUT OFF 0 to 8 (model 2: +5 %, +8 %, +9 to +41 %). What is left on Adolf's
  moves sign with CUT OFF and note: spread. Which part stops the real units short isn't known.
  The peak's height over the passband (2026-12-15: plain notes 30-100 ms in, onsets aligned, the
  harmonics against a saw's, the peak's against the first two) matches on all four units at every
  CUT OFF measured, ENV MOD at 0 or half, ours if anything the less proud: acidvoice.com's within
  0.3 dB, a user's 0.6, Din Sync's 1.1, Adolf's 2.6.
- **The accent's level at its start, unit to unit.** With each unit's own VCA limit, an accent's
  first 60 ms (each 15 ms's RMS over the same take's plain note) stand 0.2 dB under ours on Din
  Sync's unit and 0.6 dB under on Adolf's; on a user's unit its first 30 ms stand 1.1 dB over ours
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
  electrolytic's tolerance), fitted to Din Sync's and Adolf's accents at high RESONANCE (Done,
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
  matches it). Both measured units sit low (Din Sync's 1.37 kHz, Adolf's 1.42).
- **Against SPICE of the schematic** (`docs/model.md`, "SPICE"; `tools/spice/suite.py` holds each of these to its size,
  `tools/spice/accepted.json` says why it is left): the square's duty 0.5 % under, which moves single harmonics
  by up to 1.9 dB next to its nulls; full CUT OFF with full RESONANCE 1.3 dB of spectral distance (the
  self-oscillation threshold); a hard accent's first ms at full CUT OFF and ENV MOD 39 cents low; a note held
  2 s 0.6 dB loud; with Q21 at the top of its F rank (gain 435) SPICE's ring at the top of the range decays
  ~5 dB per 100 ms, ours 26; the whole voice's harmonics within 0.2-1.4 dB RMS.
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
  which SERVICE's TM5 can set); Adolf's, uncalibrated, C1-C4 at −5.5 / −5.3 / −3.4 / −1.4 cents
  with TUNING at 5, octaves 1200.2-1201.9 cents (`owner.py pitch`), drifting ~3 cents between takes.
- **Pin 1's current near zero.** The BA662's I_ABC solve stops within 1e-11 A, absolute: under a
  nanoamp (a note's first ~0.2 ms, the end of its release) that leaves the VCA's current good to
  tens of per cent only, and where in that band it lands depends on the iterations' path. Against
  a solve to 1e-10 of the current the golden renders differ by up to −51 dBFS, in events of 4-9
  samples as the VCA opens (RMS 79 dB under the signal). A relative tolerance changes every note's
  first samples (a sound change). Found by the solver check, 2026-11-16.
- **What 0.5.0's voice still misses** (moved here from roadmap card #31, 31 Dec 2026; measured 22 Dec,
  checked again 24 Dec with `unitcheck.py`). Clips closer / same / further than 0.4.1: Din Sync
  117/27/24, Kai 51/3/4, AV-RE303 20/5/7, AV 3/0/0, Adolf 9/16/9.
  - Kai's accents start too high and fall too soon: 70-150 cents or more high in the first 22 ms
    at ENV MOD 0-8, too low by 45-90 ms (150 cents or more at ENV MOD 10), and about 4 dB too
    bright at 3-6 kHz for 20 ms. Likely cause: the accent circuit, VR4-B and C62. VR4-B at its
    printed 50k (the row has 42.8k) with C62 10 % larger helps at every RESONANCE, where five
    refits of C13 and R72 failed (each made low RESONANCE 1-2 dB too bright), but makes ENV MOD 8-10
    and plain notes there worse, since C62 also sets their decay. Next: fit only VR4-B, C62 and
    DECAY's pot, scored at 2-24, 22-44 and 45-89 ms, with the RESONANCE 0-4 clips held out. Heard
    by the listening measure: 1.1-2.0.
  - Kai's unit at CUT OFF 3, 4 and 5: 72-166 cents low, though the filter is right (within 34
    cents) where ENV MOD takes it to the same pitches, so it is the knob or its pot. Settles with
    fresh clips at CUT OFF 3, 4 and 5 from Kai.
  - Din Sync at CUT OFF 5: mean error 43 -> 64 cents, all 14 saws high (+74 cents mean); the pot's
    law there. Below the listening measure's line (0.6-1.0), so left alone.
  - AV-RE303: mean error 40 -> 49 cents; within 2 cents at CUT OFF 0, 5 and 10 with ENV MOD at 0,
    97 low at 8 and 47-184 low at 2 (a replica's pot). Heard: 0.9-2.2.
  - Never judge a refit by one average.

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
- Known (card #273): a session saved with a key held lets go of that key after it loads, unless the DAW
  holds it again then. This machine ignores the MIDI channel, so the note-off can stop the same note
  held live on another channel. With the pedal down, the note-off waits for the pedal-up, which can then
  stop a note played after the load. The bypass release does the same. Nothing done: no DAW or user
  shows it.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Din Sync's TB-303 (2010; serial, revision and trims unknown) | `private/tb303/reference/dinsync/` | 400 single low Cs (C2), plain and accented, saw and square: 25 sets, each sweeping one of CUT OFF, RESONANCE, ENV MOD, DECAY, ACCENT; 16-bit, 44.1 kHz | the five knobs at 0/25/50/75/100 % (approximate); TUNING, VOLUME, tempo unknown |
| acidvoice.com's TB-303 | `private/tb303/reference/shootout/roland_tb-303_real/` (mp3) | three accent tests (`303_60`, `303_0_0`, `303_100`: A#1 and A#2, 136.04 BPM); pattern clips, saw and square, dry and through a distortion pedal | accent tests: saw, ACCENT 100 %, CUT OFF / RESONANCE 60/100, 0/0, 100/100 %, ENV MOD 0 (from the clips); the rest unknown |
| acidvoice.com's RE-303 (a replica of the TB-303's boards; sent 2026-11-10) | `private/tb303/reference/acidvoice-re303/`; A/B scenes in `private/tb303/reference/scenes/acidvoice-re303/` | one 16-step pattern (A1-E3, three accents, four ties, no slides) at 130 BPM, at 16 knob settings, saw and square: 32 clips, 24-bit, 44.1 kHz | the five knobs from a drawing per setting (clock positions, good to about half a tick); TUNING read from the clips (10-32 cents flat, varying by clip); VOLUME unknown |
| ADSR Sounds' TB-303 (YouTube, 2016) | `private/tb303/reference/shootout/adsr-303/` | 12 two-bar takes, cut and transcribed step by step; AAC 128 kb/s | knobs "closed", "half", "open" only; not compared yet |
| Whittle's unit(s) (Devil Fish docs) | `private/tb303/docs/papers/forums/` (S10 in `docs/research.md`) | published figures: release ~16 ms, typical full CUT OFF ~2.5 kHz, 4 ms delay and 3 ms attack | as published |
| Adolf's TB-303 (sent sent 2026-11-30; uncalibrated, no known mods) | `private/tb303/reference/owner-275000/` (`<take>-<bpm>.wav`); A/B scenes in `private/tb303/reference/scenes/owner-275000/` | lemusdev.org/ro-mono-303/record's 17 takes (L1-L7, E1-E2, A1-A7, S1), each at 120 and 40 BPM over DIN sync, 4 passes; 32-bit float, 44.1 kHz. The input gain moved twice (L1-L2, L3-A3, A4-S1: levels compare within a group); E1, L6 and L7 clip at the interface (negative peaks); no knob photos, no noise take. Its gates run longer than the 3-clock gate: notes held over 2 steps let go ~0.27 of a step later, over 4 steps ~0.19, at both tempos (the other units within a few ms of ours); the scenes carry the measured lengths since 2026-12-14 (`units/tools/gateoff.py`, `adolf_gates.py`) | the page's knob ticks; TUNING at 5 (plays C2 −5 cents); VOLUME not stated |
| SPICE of the transcribed schematic | `tools/spice/` (community models in `private/tb303/reference/spice/`) | every block and the whole voice, typical parts and both ends of their spread | |
| BA662 sources | `private/tb303/reference/ba662/` | Open Music Labs' reverse engineering, Alfa AS662 and Rohm BA6110 data | |

No paid sets, and no real unit here to measure.

## Budget

- **CPU:** `tb303bench`'s `midi` (the acid line from MIDI: three octaves, accents and slides) under
  13 % of a core at 48 kHz, and no other playing workload over it (proposed, to be confirmed): the last
  measured top plus about 10 %, under the ~15 % the README's Idle paragraph still states.
  Last measured: `midi` 7.1 % of a core at 48 kHz, `sequencer` 7.0 %, `idle` 1.0 % (`tb303bench
  time 3`, 2026-12-13, model 3 with the click; without it 6.8 / 6.7 / 1.0, models 1 and 2 as that).
- **Check set baseline:** 2026-12-03, model 2. Golden renders `build/tb303-golden-10` (model 2) and
  `build/tb303-golden-2` (model 1, 0.2.8's sound: `TB303_MODEL=1 tb303bench check` bit-exact);
  `tb303corners` 0 of 226 cases failing at each of 44.1, 48 and 96 kHz; service checks 16 of 16
  (`docs/model.md`, "Service notes"); `tb303plugintest` and `lemustest_tb303` pass; SPICE per
  block as in `docs/model.md`'s table (2026-10-07; the schematic, which the dials don't touch).
  The A/B scan over all 249 scenes with a recording (long-term spectrum, dB from the recording; 0.2.8
  in brackets): Din Sync's 168 2.44 (4.39), Adolf's 28 clean takes 1.67 (2.66), ADSR Sounds' 12
  4.34 (6.10), acidvoice.com's TB-303 4.03 (5.14), its RE-303 3.66 (3.47).
- **Check set:** there: `tb303corners` (the controls' extremes at 44.1, 48 and 96 kHz: unconverged
  solves, noise, bounds; `tools/corners`), `tb303plugintest` (ROM, sync with the host's transport,
  MIDI and accents, sleep, wake and the same sound after, internal clock, power off and on,
  random-settings stress, TM3's ring, FULL CUT OFF, long-run stability at both ends of TM3, each
  trimmer, state with the model version); `lemustest_tb303` (`tests/host.cpp`: ROMs, the ROM
  folder, artwork pack and places, editor, MIDI); `tb303bench time|golden|check` (CPU % per
  workload at 44.1 and 48 kHz, max difference against golden renders); the SPICE check, pass or fail
  (`tools/spice/suite.py`, through `tb303blocks`; the `compare_*.py` scripts to look into a figure); `tools/service/check.py`;
  `tools/compare/` (`dinsync.py` note by note, `acidvoice_check.py`, `compare.py`); `tools/host/abscan.py` over the A/B scenes (each recording against the shipped and
  the next version, frame by frame); the A/B scenes
  (`private/tb303/reference/scenes/acidvoice-real/`, the three accent tests against Lemus); `auval -v aumu R303 Lmus`. Missing: the bench's
  worst block, time asleep, Mins/s and instruction counts; `tb303plugintest --panel`. The ship gate needs none of them.

## Plan, in order

1. **Baseline** (tooling): the whole check set on today's code, golden renders kept as
   `build/tb303-golden-0`, the bench re-run against the budget. Every round starts from it.
2. **Decision:** confirm the CPU budget above (cpu).
3. **The check set's missing pieces** (tooling): `tb303bench` with the worst block, time asleep,
   Mins/s and instruction counts, as `tr909bench` has; `tb303plugintest --panel`. (`tools/spice/suite.py`:
   done 2026-12-23.)
4. **README status** (tooling), for the next release: the Idle paragraph's "about 15 %" predates
   2026-10-09's CPU pass.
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
10. **The square's top** (accuracy; closed 2026-12-23): the +2.8 dB at C5 against SPICE was
    `compare_vco.py` measuring over a window that wasn't whole periods. Measured right it is within 0.2 dB.
11. **SERVICE's TM6** (accuracy): its range from the IC16b network (`docs/circuit.md` §1), and the
    VCF and VCA biases moving with the reference.
12. **PA2** (accuracy): what drives Q7, from the schematic, and what the firmware does with it.
13. **ENV MOD with DECAY between 3 and 5 against the RE-303** (accuracy): ~7 semitones darker at
    ENV MOD 8 / DECAY 3 from the note's start, 3-4 at DECAY 5; DECAY 0 and 10 match. No trim or
    part value closes it. Compare Din Sync's ENV MOD and DECAY sets at 25-75 % note by note; if they
    show it too, it's the model.
    2026-12-20, on a listen to its CUT OFF 8 / ENV MOD 8 / DECAY 0 square (setting 13): the plain
    notes' filter comes down a little further than the unit's over each note. On the resonant peak
    note by note (saw), ours lands 100-190 cents under from ~90 ms to the note's end, within ~40 at
    the start. Part of it is CUT OFF 8 (below); the rest is the fall's shape at ENV MOD 8: ENV MOD
    at 7.7 meets the note's end (within 20 cents) but sits a semitone under at 30-70 ms, DECAY a
    touch up meets the end but goes 1-1.5 semitones over in the middle, C13 hardly moves it. At ENV
    MOD 10 / DECAY 0 (setting 16) ours follows the unit; at ENV MOD 8 / DECAY 3.2 (setting 10) it
    stays 3-4 semitones over late in the note. **CUT OFF 8:** its plain notes at ENV MOD 0 (setting
    05) sit ~90 cents under the unit's all through the note (CUT OFF 5 and 10 on it), while its
    accents there are 0.5-1.5 semitones over. See Tried and dropped (CUT OFF's track to 91 %).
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
    **Answered 2026-12-16** by that unit's ACCENT sweep at RESONANCE 0: ACCENT 7, 8, 9 and 10 come
    closest at 7.0, 8.2, 9.0 and 9.6 up on the law fitted to its sweep at RESONANCE 10, so ACCENT's law
    doesn't change with RESONANCE there (ours ~2 dB short at 8 is those 2 % of the turn). What is
    left on Din Sync's and Adolf's is taken as their units' own. Nothing to do.
    Each unit on the bench (UNIT, 2026-12-12) narrowed it without closing it: the accent's 0.5-4 kHz
    in its second period, Din Sync's ACCENT 75 % saw -8.8 → -4.9 dB, Adolf's ACCENT 8 -7.9 → -3.9;
    all lines RMS 3.31 → 2.79 (Din Sync's unit) and 2.75 (Adolf's).
18. **Adolf's E2 and S1 note by note** (accuracy): the filter envelope at every knob 5 (within
    100-280 cents in model 1) and the bass line, with model 2 at his TM3 and FULL CUT OFF; and
    CUT OFF 0, ~100 cents low on him.
19. **Every knob near half: what is left** (accuracy): ENV MOD's dial took most of it (Done,
    2026-12-05); ADSR Sounds' half takes +2-4.7 dB at 0.6-3.2 kHz, and the CUT OFF and DECAY
    dependence at full RESONANCE (Known inaccuracies, ENV MOD at 25-50 %). DECAY's law refitted with
    it helped Din Sync's plain notes a little and cost Adolf's (not taken).
20. **The accent sweep** (accuracy; Adolf's done 2026-12-13, Din Sync's left as unit spread): the
    resonant peak's path from each note's onset at RESONANCE 75-100 %, ours against the recording
    (`private/tb303/reference/units/tools/sweepcmp.py`, each note at its recording's phase). Adolf's
    A6-A7 at ENV MOD 0, once 1.5-4 semitones high in an accent's first 50 ms, are now within 0.3 on
    its row (C13 1.452 µF): A6 -0.34, A7 0.00, A7 +0.45 / +0.79 at 50-100 / 100-150 ms. Din Sync's
    68 accents -0.43 / 0.00 / +0.24 semitones (0-50 / 50-100 / 100-150 ms), but by group: ACCENT
    75-100 % at CUT OFF 25-75 % -1.68 / -0.64 / -0.13 (its plain notes in the same scenes within
    ±1), and at CUT OFF 100 % 0.00 / +0.93 / +1.30 (plain 0.00). C13 at the printed 1 µF on its row
    would take the first group to -0.74 and all 68 to 0.00 / +0.10 / +0.10, but not by the
    both-phases rule (Tried and dropped). The RE-303 pulls the other way (its mid-CUT OFF accents
    +1.5 to +2.3, they want a larger C13; at CUT OFF 100 % a smaller one): C13 is each unit's own.
21. **Decision: the VCA's swing's default** (accuracy): four units flatten their loud accents at
    ~0.6, ~0.7, ~0.95 V and not at all (Known inaccuracies); the plugin ships at the fitted 1.09 V.
    Which unit the default follows is open. (A SERVICE row reaching each was declined, 2026-12-12;
    SERVICE's UNIT row brings each measured unit's limit with the rest of it, docs/units.md.)
22. **Accented notes open the VCA early** (accuracy; parked 2026-12-13, waits on data, below): ACCENT and GATE come from the CPU together
    (the firmware strobes the accent latch and raises GATE within 40 µs, tools/tb303seq; the
    x0xb0x's firmware does the same within 10 µs); the MEG fires on the gate edge at once, so the
    accent current reaches I_ABC ~5 ms before GATE_INT opens the VEG. Nothing diverts it while C42
    still holds R123's charge from the last note (Q32 empties it in ~1.5 ms), and Q31's
    base-collector junction takes at most ~20 dB of it after that (no parts give more without
    slowing plain notes: a fit of Q31, Q32, the one-shot and pin 1, 2026-12-13). Ours and SPICE
    (`env.cir`) both let it through. The units don't (2026-12-13): each Din Sync scene's accented
    note lands within 0.3 ms of six beats after its plain one at every ACCENT (at ACCENT 0 too, so
    the tempo is exact), where ours comes 3.7-4.8 ms early (but see the correction below: Adolf's
    unit leads like ours); KT's and the RE-303's accented notes start 0-0.8 ms before their plain
    ones; none of Din Sync's sounds before (-63 to -67 dB under
    the note, the floor). Each note from its own onset, accented against plain notes in the same
    scene, ours and the units agree within 2-4 dB. Two trials get the timing and keep that: R119's
    current into C36 held back until GATE_INT, or the whole accented note 4.5 ms later (frames
    3.13 to 2.88 dB on Din Sync, 10.35 to 10.16 on Adolf's). Neither is in either printing of the
    service notes (1982, 1986): Q35's emitter is grounded, R139 pulls ACCENT up from the rail, D34
    only feeds the GATE jack, and no part ties the accent path to GATE_INT. The RE-303, built to
    the schematic, doesn't sound early either. Waits on the cause. The notes' shapes (2026-12-13,
    `onsetcurve.py --shapes`, each from its own onset) allow another reading: the units' accented
    notes step up 3-4 dB about 5 ms after their onset (ACCENT 50-79 %: -13 to -9 dB against the
    body; 80 % and up: -7 to -4), as ours do when the VEG arrives 4.5 ms after the accent current,
    and their plain notes rise from 4 to 8 ms (-8 to -4, item 23). So the accent may lead the VEG in
    the units as in the schematic, the units' plain notes then sounding ~5 ms before their VEG (from
    what isn't known); or the step is the VEG's own, in plain and accented notes alike. The step's
    size against ACCENT would tell them apart (with the accent leading, about +2.7 dB at the
    accent current 2.7 x the VEG's; the VEG's own rise, about +1.4): measured +3, but on medians of
    18-84 notes. After gate-off Adolf's accented notes ring 13 ms longer than its plain ones, ours
    1 ms longer (`onsetcurve.py --ends`).
    Unit spread, not every unit (2026-12-13, later; corrects the paragraph's first version). Per
    accented note against its own scene's plain notes
    (`private/tb303/reference/units/tools/acclead.py`: phases.py's shifts, ours rendered at nominal
    timing), after rests of 300 ms or more: Din Sync's unit +0.2 ms (ours -4.5), Adolf's -2.9 (ours
    -4.3; A2-A7 at 40 and 120 BPM all -2.5 to -5.0, A1 at ACCENT 0 +0.1 to +0.7 as the control). So
    Adolf's unit lets the accent through early about as drawn, and Din Sync's holds it. KT's (-0.5,
    ours -1.5) and the RE-303's (-0.4, ours -0.1) patterns rest too briefly to tell; acidvoice.com's
    clips hold one note each. The gate delay matches ours: KT's 22 clean slides (`slidetime.py`: a
    slide's pitch moves at the strobe with no VCA event) put its plain notes' onsets within 0.4 ms
    of ours against the strobe (10-90 %: -2.4 to +0.6), after ~60 ms rests. Din Sync's MEG fires
    ~4.5 ms before its notes sound, as ours does: with our one-shot 4.5 ms late (`sweepcmp.py`), its
    accents' resonant peak runs 0.8 semitones high 50-100 ms in (as is: within 0.1). Its raw
    waveforms show plain notes opening in one step, like ours, with nothing before. So in Din Sync's
    unit the accent's filter sweep starts at the gate edge but its VCA current waits for GATE_INT.
    The hold sits between C36 and pin 1, where Q31 is the only part that sees GATE_INT. Nothing
    drawn holds it: ACCENT is latched before GATE rises, the ACCENT line has no capacitor, and C54
    hangs off Q37's collector as modelled. Its accented notes open with a transient ~20 units over
    the wave's own level, peaking 1.1 ms in and gone by 3 ms (Din Sync, CUT OFF 0). D27 held shut
    until GATE_INT and let go over its rise, with C36 charging meanwhile (`trialAccentWaitsGate`
    6-11.6 V), gives that time and shape at half the size. Holding R119 instead gives no transient.
    As a behaviour the hold scores mixed: frames 3.09 to 2.74 dB on Din Sync, 2.36 to 2.32 on KT's,
    10.32 to 10.35 on Adolf's, 5.42 to 5.60 on the RE-303; spectrum 0.02-0.25 dB worse on all four.
    With Adolf's unit leading as drawn, Factory keeps the schematic's timing; a unit trait for Din
    Sync's needs the part that holds it. Would settle the cause: one unit recorded on three
    channels, CV OUT, GATE OUT (GATE_INT through R137 and D34) and the audio, plain and accented
    notes after a 1 s rest.
23. **Notes open differently** (accuracy; the rows kept, by ear, 2026-12-14): the units' VCA opens over ~5 ms,
    ours on their rows within 1 ms. Measured as an envelope
    (`private/tb303/reference/units/tools/openenv.py`): ours at each note's recorded VCO phase and
    timing (phases.py), each 0.5 ms window's gain against the same waveform phase 25 ms on, the
    alignment free within 15 % of a period (so pitch settling can't fake it). The RE-303's 815 plain
    notes -5.4 / -4.0 / -2.9 / -2.0 / -1.3 / -0.9 dB at 0.5 / 1 / 2 / 3 / 4 / 5 ms, smooth; ours
    -3.9 / -0.8 / -0.5 / -0.4 / -0.3 / -0.2. Din Sync's and Adolf's alike (Din Sync's with a ~2 dB dip
    at 2 ms); a user's opens as fast as ours. The schematic opens this way: Q31 starts each note
    saturated (C42 near 0 V after Q32's reset), so pin 1 gets ~25 % of the VEG current at first and
    the rest as C42 charges (`env.cir`: model and SPICE within 0.1 dB over the first 8 ms). The rows'
    pin 1 (-0.11 to -0.135 V, fitted to the long-term spectrum) takes Q31 out of saturation; at the
    Factory's -0.08 V the openings match (ours minus real, RMS over 0.5-8 ms: the RE-303 1.60 → 0.58
    dB, Adolf's 1.53 → 0.74, Din Sync's 2.74 → 2.08; with C42 at 1.5 µF 0.54 / 0.52 / 1.81). But the
    long-term spectrum then goes 0.15-0.2 dB further at both phases on all three (Tried and dropped),
    all of it from the opening. Note by note it's the other way (`notespec.py`, `onsetspec.py`: five
    bands per window, real / ours, medians): at -0.08 V plain and accented notes' first 5 ms come
    within ~1 dB in every band on the RE-303 and Adolf's (the rows: 1-2.5 dB too bright in all of
    them; at the RE-303's CUT OFF 0-0.2 the rows +1.7 to +3.5 dB in the first 2 ms, -0.08 V within
    ±0.4 dB in four of five bands), and nothing after 5 ms moves. The long-term score's loss is in
    the closed-filter scenes (the RE-303's CUT OFF 0, RESONANCE 0: +1.2 and +1.0 dB; CUT OFF 0.5 and
    up mostly closer), whose 2.5-16 kHz bands sit ~60 dB under the note: the units' VCA-gated hiss
    there, rising toward 16 kHz, 15 dB over the gaps; the rows' too-bright onsets filled those bands.
    Refitting the rows with pin 1 held at -0.08 V (MEG peak and C62, DECAY, the dials, the VCA's
    saturation, Q21, `rowrefit.py`) gets part of it back, not all (Tried and dropped); more hiss
    helps both settings alike. Tried with the click in and reverted by ear (Tried and dropped, 2026-12-14):
    plain notes sound the same either way, and Din Sync's accented note at CUT OFF 0 is closer with
    the rows' faster opening. What could still move it: the accent parts (R119, R120, C13) refitted
    around -0.08 V, then a blind listen. The earlier reading here (a ~3.5 dB sag at 2-3 ms) was each window's RMS, which
    carries the waveform's shape. The click at the onset itself is model 3's (Done, 2026-12-13).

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
- **Why Din Sync's unit holds the accent until GATE_INT and Adolf's doesn't (plan 22, parked
  2026-12-13):** a unit recorded with GATE
  OUT (GATE_INT through R137 and D34) and the audio together, and CV OUT and the audio together,
  plain and accented notes after a 1 s rest. Whether an accent sounds before GATE OUT rises says
  where the hold is; CV OUT gives the CPU's strobe.
- **Why Adolf's gates run long (2026-12-14):** measured from each note's steepest fall against ours,
  his tied notes end 0.15-0.32 of a step after the 3-clock gate. KT's, acidvoice.com's and ADSR
  Sounds' units and the RE-303 release 0.59-0.66 into the note's last step, as ours does. His
  takes are the only ones clocked by DIN sync from a DAW. Another unit recorded the same way, or
  his own unit on its internal clock, would tell the sync from the unit. Until then the
  sequencer keeps the logic analysers' 3 of 6 clocks (`docs/sequencer.md` §8.1).

## Tried and dropped

- 2026-12-23, voice model 4: **refits on the corrected converter and bias node that didn't hold** (Done, 2026-12-23;
  each fitted on part of a unit's knob settings and scored on the rest, in turn). AV's (six parts, three clips):
  4.58 -> 4.58 on all, the held-out clip no closer in any round and further in two. The RE-303's: nine parts 5.07 -> 4.66 on all its clips,
  the held-out settings 0.42 further, all four times; Q21's two alone, no gain. Din Sync's with ENV MOD's law, the
  MEG, the sweep's parts and the loss at the top free as well as Q21: 3.92 -> 3.83 on all, but it took ENV MOD's law
  up again (16.2 % at mid) and with it the resonant peak away at every knob's 5 (CUT OFF 5 68 -> 84 cents), and the
  first held-out quarter further; Q21's two alone hold (Done). **Adolf's every knob at 10** (above): the MEG at
  9.96 V and R63 at 225-231k bring its whistle from 250 to within 60 cents, and put the rest of his settings 0.17-0.62
  further on average.

- 2026-12-23, voice model 4: **the other rows refitted on RESONANCE's real wiper load** (Done, 2026-12-23).
  Adolf's: RESONANCE's and ENV MOD's tracks from 17 and 7 % of the turn and VR4-B 51k, J 4.93 -> 4.83 on all its
  clips, but fitted on half of them ENV MOD's start ran to 12.5 % and the other half went further (4.69 -> 5.20): not
  the unit's. AV's: Q21's gain 408, 4.61 -> 4.59, three clips. The RE-303's: nine values, 4.96 -> 4.68, with CUT OFF
  5's notes 25 -> 81 cents off in brightness; held from moving any position away, 4.81 with CUT OFF 5 still further
  (40). Q21's tail current alone at 0.49 and 0.55 mA (0.52) takes Adolf's and the RE-303's further both ways.
  **ENV MOD's law** (+3 and +6 % at mid) for the dark starts: brighter, but it moves the resonant peak away on Din
  Sync (56 -> 62 and 72 cents) and Adolf (44 -> 61 and 75).

- 2026-12-20, the RE-303: **CUT OFF's track ending at 91 % of the turn** (93.4 %), for its CUT OFF 8 plain
  notes ~90 cents under (plan 13). It puts them on the unit's (setting 05 within ±40 cents over the note; setting
  13's first 70 ms within ±40, its end still 40-100 under) and heard very close on setting 13's square, but it
  lifts the accents at CUT OFF 8, already over the unit's (long-term spectrum of setting 05 1.3 -> 2.8 dB), and on a
  listen setting 05's saw sounded further. A refit of CUT OFF's top with the accent sweep (R72, VR4-B, C13) left
  CUT OFF where it was and R72 +6 % (J 5.01 -> 4.97, CUT OFF 10 and ACCENT 10 further): not taken. Needs the
  plain notes up at CUT OFF 8 without the accents, which no part does on its own.

- 2026-12-19, voice model 4: **R63 in the other rows.** With R63 a unit part, every other row refitted on
  model 4 with its MEG peak, DECAY's pot, ENV MOD's ends and law and R63 (220k, 5 %) free (`rowrefit.py`,
  long-term spectrum + 0.3 x frames over each unit's scenes at their recordings' phases): Adolf's and the
  RE-303's don't move (2.905, 2.559); AV's 4.207 -> 4.148 with C13 +5 % (three clips); Din Sync's, with its
  new CUT OFF top held, 2.502 -> 2.485 with DECAY's pot +6 %. R63 stays at 220k in every row, and the gains,
  under 0.06 dB, aren't taken. (A first scan without `--unitfit` scored model 3's fitted units, not the rows,
  and read 185-210k as better for all four; `rowrefit.py` itself scored model 3 until this day, below.)
- 2026-12-14, voice model 4 (58309c07, reverted): **Din Sync's, Adolf's and the RE-303's rows at the
  Factory's pin 1** (-0.08 V), so their VCA opens over ~5 ms as the units' does (plan 23). The
  opening, ours minus real, RMS over 0.5-8 ms (`openenv.py`): 1.59 → 0.77 dB, 1.82 → 0.87, 1.50 →
  0.47; unitscan at the recordings' phases, long-term / frame by frame: 1.624 → 1.812 / 3.094 →
  3.081, 1.588 → 1.794 / 10.322 → 10.299, 1.101 → 1.259 / 5.418 → 5.393. The long-term loss is in
  the closed-filter scenes, energy the recordings hold where ours has none (the RE-303's gaps, 22-34
  % of its 0.9-3.5 kHz at CUT OFF 0, 10-15 dB over ours; Din Sync's recording floor), which the rows'
  bright onsets filled. By ear, blind (the real unit, then both versions in a random order; nine
  scenes, the low CUT OFF ones picked): seven no difference; Din Sync's accented note at CUT OFF 0
  closer with the rows, in two orders (the first clipped), and to a second blind listener (Codex) the same, the new
  opening's accented attack ~4 dB weaker at 500-1200 Hz than the real's; Din Sync's every knob at
  50 % no difference. Reverted: the rows keep their pin 1 at model 4 too. Lesson: blind clips
  matched to one RMS clip a loud accent (the first ones here did, 6-11 ms of it): one gain per scene,
  the loudest peak at -1 dBFS.
- 2026-12-14, for the units' slow opening (plan 23), on Din Sync's, Adolf's and the RE-303's rows:
  pin 1 at -0.08 V, the long-term spectrum at the recordings' phases / the render's own 1.632 /
  1.751 → 1.828 / 1.781 dB (Din Sync's), 1.609 / 1.721 → 1.832 / 1.882 (Adolf's), 1.112 / 1.091 →
  1.297 / 1.256 (the RE-303), frames within 0.03 dB; -0.06 V further still; C42 at 1.5 µF with it
  no better; Din Sync's VCA saturation refitted with it (0.75-1.1 V) 1.80 at best. A shape on the
  VEG current alone (55 % at the start, the rest with a 4 ms time constant), which fits the
  openings as well (0.48 / 0.59 / 1.17 dB), costs the spectrum the same, and at model 4 too: the
  opening's speed is what moves it. The rows refitted with pin 1 held at -0.08 V (11 parts free:
  MEG peak and C62, DECAY, ENV MOD's, CUT OFF's and RESONANCE's dials, the VCA's saturation, Q21),
  long-term spectrum + 0.3 x frames at the recordings' phases against the rows': Din Sync's 2.571
  → 2.621 (spectrum 1.705), Adolf's 4.713 → 4.847 (1.753), the RE-303 2.779 → 2.937 (1.258). The
  BA662's noise at 22 or 30 nV (fit's top) helps both pin 1 settings by the same 0.03-0.1 dB
  (Adolf's frames 10.35 → 9.88 at 30 nV: worth its own look).
- 2026-12-13, for the units' VCA sag (plan 23), at Din Sync's plain notes: GATE_INT rising linearly
  over 1-5 ms, or fast then slow (a power 0.2-0.5 over 4-8 ms): 3 dB too quiet at 0.5-1 ms and still
  1-1.6 dB loud at 3-4 ms; pin 1 0.08-0.18 V higher (Q31's base-collector junction taking pin 1's
  current until C42 charges): deepest at the onset, -5 to -22 dB, and gone in ~1.5 ms; Q32's β 5 or
  30 (C42 isn't emptied before the onset, so Q31 never saturates): the same sag-less shape; the
  BA662's mirror nodes 20-200 pF with a 0.1-10 GΩ leak: only the first 0.5 ms moves. (Judged by
  each window's RMS, which carries the waveform's shape; plan 23 has the envelope.)
- 2026-12-13, Din Sync's C13 at its printed 1 µF (plan 20): its accents' resonant peak in line
  (above) and its 168 scenes at the recordings' phases a little closer (frames 3.094 → 3.088 dB,
  spectrum 1.624 → 1.619), but at the render's own phase the spectrum further (1.750 → 1.811; 1.05,
  1.1 and 1.15 µF: 1.792, 1.767, 1.754), so the row keeps the fit's 1.197.
- 2026-12-13, for the click a note starts with (Done, model 4): the BA662's input offset turning
  I_ABC's rise into a step (an OTA's control feedthrough): at the data sheets' 3 mV maximum the
  burst came up 3-8 dB but 1 ms after the onset (I_ABC takes ~1 ms to rise) and ~10 dB short, and a
  TB-303's selected BA662A measures 30 µV; the NPN mirror's node alone (15 pF): right at CUT OFF
  0, ~0.3 ms wide and lost at high CUT OFF; the nodes without a leak: a pattern's notes find them
  still charged and click 4-7 dB under the units' (Adolf's, the RE-303), which click as on a single
  note.
- 2026-12-13, four ways to bring the units' further scenes back (docs/units.md), scored on each unit's
  own scenes: the recording's own noise floor added to ours before comparing (abscan's 70 dB floor
  already sits above it: no change); the BA662's input offset (30-250 µV, docs/model.md) as a part
  (±200 µV moved Din Sync's 0.01-0.02 dB: its step is far smaller than the click a note starts
  with); Q8's gain (hFE 120-500) and C10 (±10 %) in the square shaper (the RE-303's squares within
  0.02 dB); and each note's first 25 ms left out of the long-term spectrum (hides the click and the
  accent's sweep alike: Din Sync's fit that way took its accents at ACCENT 50-75 % 6-15 dB too
  bright at 1-4 kHz in their first moments). None kept.
- 2026-12-12, the accent at CUT OFF 0, ACCENT 7.5-8 (plan 17). Scored on Din Sync's ACCENT sweeps
  (A5; B5-E5, D2 and E2 as a guard), Adolf's A3-A7 at his trims and VCA side, the earlier
  three-unit accent score and the A/B scan of ten scenes (private/tb303/reference/scenes/
  accent-cutoff0/). ACCENT's track at 5-90 % lifts the RESONANCE 0 scenes (Adolf's A4 4.9 → 3.0 dB
  from the recording, Din Sync's 75 % 2.7 / 3.1 → 2.0 / 2.0, A3 2.5 → 2.2; ACCENT 10 unchanged), but
  a user's unit at RESONANCE 10 moves away (ACCENT 7 / 8 / 9 3.7 / 3.5 / 4.0 → 4.2 / 4.5 / 7.3 dB,
  its sweep peak 3.3 semitones high at 9); 5-92 % about halves both; 10-90, 12-88 and 8-92 % the
  same way. R72 70k with C13 1.5 uF (VR4-B 50 or 60k): ACCENT 7.5-8 ~2 dB closer and the user's
  sweep kept, but ACCENT 10's first period brighter (Din Sync's 100 % 2.6 → 4.8 dB, Adolf's A5
  2.0 → 2.7). R72 alone takes the user's RESONANCE 10 sweep up to 3 semitones high; C13, VR4-B or
  R119 alone hardly move ACCENT 7.5-8; the MEG's peak at 10.5 V lifts it and ACCENT 10 with it
  (+5 dB). A softer knee on the VCA's saturation (v / (1 + |v/lim|^k)^(1/k), k 3-8 for 16): ACCENT
  10's first period closer on Din Sync, but Adolf's A7 (RESONANCE 10) loses the highs of its
  flattened accents (4-8 kHz 7 → 18 dB under; 4.2 → 7.9 dB from the recording).
- 2026-12-11, full RESONANCE by other parts (the round that gave model 3's stop). Q21's β 300 / 250
  (within the 2SC1583 F's range): the top of the range keeps its whistle, but a user's RESONANCE 7
  rings 33 / 51 % under its unit and Din Sync's 75 % 40 / 51 %; Adolf's high cutoffs hardly move.
  The loop's gain cut flat (×0.985 / ×0.97) or Q21's tail at 0.48 mA: the same at 7 (-8 to -20 %),
  Adolf's still +10 to +16 %. A stop at 94 %: 12 % under all three. With the stop, model 2's loss at
  the top removed (`resLossI` 0): the whistle at every knob 100 % ~1 dB closer, Din Sync's 400 notes
  3.801, but the A/B scan's Din Sync 168 scenes 3.80 → 3.85 dB (21 further) and ADSR Sounds' 5.86 →
  6.09. Refitting the loss (1.3-3.5 mA) moves nothing.
- 2026-12-10, the accent's brightness at low RESONANCE. A user's unit at ACCENT 10, RESONANCE 0-5,
  with its own VCA side (IC15 at 3 V): over the accent's first 30 ms, 1-4 kHz against 0.1-1 kHz,
  set against the plain note's same window, ours stands 0.9-3.9 dB brighter (growing with
  RESONANCE) and 1-3.5 dB darker at 60-100 ms. The same measure on Din Sync's every-knob-0 takes
  (ACCENT 25-100 %, saw and square) and Adolf's A2-A5 scatters ±5 dB around 0, no direction (a
  single note a take; 15 ms windows swing ±10-20 dB between neighbouring settings and aren't
  usable). Tried, RMS over the three units (dB; the user / Din Sync / Adolf's): as it ships 2.55
  (2.16 / 2.63 / 2.90); C13 1.5 µF 2.55, 2.0 µF 2.76; VR4-B 70k 2.83, 100k 3.36, 35k 2.79 (1.78 /
  2.91 / 3.67); R72 at its printed 100k 2.69 (1.72 / 2.78 / 3.55), 75k 3.05; the MEG's peak 9.0 V
  3.12. What fits the user's unit (a weaker sweep: R72 100k, or VR4-B lower) moves Adolf's away
  and undoes R72's fit to the two units' accents at CUT OFF 0 (model 2). Unit spread, or the unit's
  modified CUT OFF range; waits on what that modification is.
- 2026-12-08, a stronger accent at its start. A user's unit's accent stands 1.1 dB (RMS, each
  cycle over the plain notes') over ours in its first 30 ms and falls to ours by ~60 ms, with the
  knobs fitted to that unit's ring and accent sweep and no VCA limit (its waveform's shape then
  matches: spike over RMS within 0.2 dB). Measured the same way, Din Sync's accents (7 settings at
  ACCENT 75-100 %) start 0.6 dB under ours and Adolf's (A4, A5, A7) 1.3-1.6 dB under; with each
  unit's own VCA limit 0.2 and 0.6 dB under. Raising the accent's current or the MEG's peak for the
  one unit takes the other two further off, and neither shows the faster fall. Nothing changed;
  the spread is in Known inaccuracies.
- 2026-12-04, a third unit's accents (acidvoice.com's TB-303 at ENV MOD 0, RESONANCE and ACCENT
  full; A/B 897, 898) matched by ear and note by note with three part changes: C13 1.4 µF (the
  sweep peaks lower and falls slower), the VCA's swing 0.12 (its accents squash sooner, their dips
  flatten) and RESONANCE's track ending past the dial (its ring dies ~20 % faster at CUT OFF 60,
  3x at 100). Tried on the two measured units (tb303render as the plugin ships, every scene with a
  recording): the swing makes both worse (Din Sync's 2.57 -> 3.09 dB long-term, Adolf's accents
  2.86 -> 4.40 note by note), the resonance is mixed (Din Sync's RESONANCE 75 %+ scenes 2.77 ->
  2.94, Adolf's 3.63 -> 3.53), C13 helps both long-term (2.57 -> 2.46, 2.50 -> 2.39) but not Din
  Sync's accents note by note (2.91 -> 3.04). That unit's spread, not the model's. (C13 1.2 µF with
  VR4-B back at 50k went in instead, 2026-12-05: Done.)
- 2026-12-03, for the accent sweep at high RESONANCE (A/B scan): a refit of C13, VR4-B, R72 and the
  MEG's peak with CUT OFF's and DECAY's tapers and ENV MOD's law, on the scan's measure plus the
  accent at CUT OFF 0 and the sweep (C13 1.57 µF, VR4-B 43.6k, R72 78k, taper 0.263, DECAY 0.240,
  ENV MOD's dial 4 %): the sweep's scenes 7.4 -> 1.7 dB, but every knob near half brighter (Din Sync
  50 % 3.1 -> 3.9, Adolf's E2 1.6 -> 2.2) and the RE-303 3.66 -> 4.32. The same with the tapers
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
- 2026-10-08: the switch between two calibrations, replaced by the unit fitted to Din Sync's notes
  (score 9.76 nominal, 4.89 fitted).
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
  Where it did move things (Adolf's and acidvoice.com's units: loud accents' peaks 3.5-5 dB over the
  recordings at 1.09 V, within ~1 dB at each unit's own) nobody setting up the plugin knows their
  unit's value. Model 3 keeps the limit at 1.09 V whatever VOLUME. A/B 1034-1043 (scenes/vca-swing/).

## Done

- 2026-12-30, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the stored patterns.** Asked for on
  GitHub (#12) and the forum. SYNC's list has OFF, HOST, PATTERN; the app has it too, OFF and PATTERN. What it does: `README.md`;
  what the firmware needs of it, measured: `docs/firmware.md`, "Playing patterns from notes". The notes and the DAW's
  clock under them are shared (`host/PatternNotes.h`), the hand on the panel is the 303's own (`core/patternplayer.h`).
  PATTERN is a new parameter, marked not automatable since it changes the latency (1.6 -> 19.7 ms); the host's slots drop
  that mark, as they do the trimmers' (the board's #280). "sync" stays the switch it was. Without the ROM PATTERN does nothing.
  OFF and HOST sound as before, to the sample. Known: a note while the unit was left in PITCH or TIME MODE, or within
  0.2 s of the panel going back to a WRITE setting after one (a second after it ends, the DAW stopped), starts up to 0.1 s
  late and catches up (0.15 s with TM2 at its slowest). A note within a few ms of another's, or let go within a few ms,
  starts up to 18 ms late (32 with TM2 at its slowest, where every first step can be 13 ms late). One let go before its
  pattern can start plays as long as it was held, late; but of the first two notes after PITCH or TIME MODE or a WRITE setting,
  within ~0.12 s of each other, one let go before the other comes isn't played. A pedal or a knob's MIDI as SYNC leaves PATTERN holds the next
  note back up to 18 ms, once. A step due within 18 ms before a note that starts another pattern isn't played. In REAPER
  a tempo set as it plays ends the note under it, and so the pattern (it sends a note-off and no new note); Bitwig, Live
  and GarageBand hold it. Play pressed inside a note: Live and REAPER send it, Bitwig and GarageBand don't, so it is
  silent there until the next note. With the DAW stopped, a new tempo reaches a held pattern 18 ms early. A pattern
  saved in PITCH or TIME MODE gets its tied steps' accents put right as the note leaves that mode, as FUNCTION does.
  Checks: `tb303plugintest` (`--patterns` for these alone), with the notes REAPER, Bitwig, Live and GarageBand sent
  (`tests/daws/notes`: 1,595 steps, each within 1 ms); `private/tools/pattern-change/player.cpp`, against the firmware.
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`, `host/DinClock.h`), as
  every machine with it; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  The sound is the same, to the sample. `tests/follow.cpp`, `lemustest_tb303`.
- 2026-12-25, accuracy (unreleased): **UNIT's KT gets its owner's own TM3 and FULL CUT OFF.** 2.491 -> 2.35 ms and
  2429 -> 2300 Hz, asked for by the owner after setting them by ear against the unit. CUT OFF 3-5's resonant peak 97, 92
  and 165 cents dark -> 3, 24 and 64; CUT OFF 6-7 25 and 68 bright -> 112 and 133, the clips at CUT OFF 2 8-13 -> 44-61
  off; the spectrum over its 58 clips 0.55 -> 0.77 dB, all still closer than Factory's (6.32). A reshaped CUT OFF law was
  tried first and left 3-5 dark (`docs/units.md`). Only a newly picked KT moves: a session keeps the TM3 and FULL CUT OFF
  it was saved with. No other row or part changed. Checks: plugin tests pass.
- 2026-12-23, UX (unreleased, no sound change): **AV is off UNIT's list.** Decided 2026-12-23. It has three recordings,
  all with RESONANCE and ACCENT full; its last refit brought the held-out one closer in none of three rounds (Tried and
  dropped), and on the website's pattern it plays within 0.4 dB of Adolf's (third octaves, mean). The row stays in `core/units.h` at its index, so a session
  saved with it (0.4.0, 0.4.1) loads with it, its name on the row; `kUnitOrder` no longer has it, so the list and the
  arrows don't offer it. A DAW's own parameter list still shows it, as the choices' order can't change. Checks: two new
  (a saved AV session keeps AV; the arrows from it go to Factory and to the last unit); the voice is bit-exact.

- 2026-12-23, accuracy (unreleased, model 4): **The cutoff converter and Q12's bias node, as the schematic has them,
  and a SPICE check that passes or fails.** Every block was held against the full netlists through its knobs' range,
  and three things in the model weren't the circuit's:
  The converter. Q9's base current had the wrong sign: it is a PNP, so the current lifts its base, and node E with it,
  where ours pulled it down. The ladder current's limit was a curve that already took 100 cents at half of Q11's
  saturation, and Q10's base current was left out. At the top
  of the range the cutoff was up to 500 cents under the circuit's (every knob full), 262 with ENV MOD and CUT OFF full.
  Now within 25 cents at 61 knob settings through five notes, but for the first ms of a hard accent (39 low), and
  within 7 at rest (`Calibration::converterCircuit`).
  Q12's bias node. R68 2.2k and C16 10 uF hold it, not a fixed voltage: 0.2-0.5 dB more at 30 Hz, up to 0.15 at C2,
  the most with RESONANCE part way up (`q12BiasNode`). The filter's gain is within 0.2 dB of the netlist's, 30 Hz-8 kHz.
  The saw's reset. What was left of its 1 us at the next sample was dropped, so a note whose period sat just over a
  whole number of samples played that number: up to 1.4 cents sharp (A5 at 48 kHz). Carried now, within 0.2 cents at 44.1,
  48 and 96 kHz (`resetCarried`).
  **`tools/spice/suite.py`** runs it all: ~6000 figures over the VCO, the pitch heard at the OUTPUT jack, the filter,
  the control circuits, the converter and the VCA, one limit each, both sides at 25 C (SPICE's side ran at 27 before).
  What we know and leave is in `accepted.json` with its reason and may not grow. Mistakes planted to try it: the
  wiper's load, the old converter, bias node, reset and MEG, and 0.1 % on the octave all fail it; R63 2 % off passes,
  since TM3 is set after it as on the bench. Models 1-3's circuit fails 12 of its 20 figures. `compare_*.py` are for
  looking into a figure: they run the latest model's circuit (`TB303_CIRCUIT=3` for the older; it replaces
  `TB303_MEGCIRCUIT` and `TB303_WIPERLOADS`), and `compare_vco.py` measures over whole periods (its +2.8 dB at C5 was
  the window).
  **The rows.** On the corrected circuit with the old rows every unit but AV's scored a little further (J 3.84 -> 3.92,
  4.93 -> 5.04, 3.43 -> 3.47, 4.96 -> 5.07; AV's 4.61 -> 4.58), so each was fitted again, on three quarters of its knob
  settings and scored on the quarter it hadn't seen, four times over; kept only if the unseen ones came closer by more
  than the standard error in at least three. Three held. Din Sync's: Q21's gain 385 and tail current 0.5475 mA, 0.070 +-
  0.019 closer unseen, four of four. Adolf's: Q21 363 and 0.53 mA, the MEG's peak 10.17 V, ENV MOD's end 90 %, 0.073 +-
  0.042, three of four; its resonant peak 44 -> 37 cents, its settings at 5 darker in a note's first 50 ms (33 -> 53).
  KT's: R63 212k, 0.043 +- 0.028, three of four. AV's and the RE-303's stay (Tried and dropped). J against before the
  round: Din Sync 3.84 -> 3.85, Adolf 4.93 -> 4.91, AV 4.61 -> 4.58, KT 3.43 -> 3.43, the RE-303 4.96 -> 5.07 (0.05 +-
  0.06 a setting). So by that score nothing is won or lost; it reads peaks to 5.5 kHz only. What moved is the top:
  over a note's first 8 ms in Din Sync's seven saw scenes with RESONANCE, CUT OFF and ENV MOD at 100 %, the whistle was
  116 cents under the unit's (median of 14 notes; mean abs 139) and is now 31 (77). Adolf's went further (Known
  inaccuracies). The extra bass is the schematic's, and Din Sync's, Adolf's and
  the RE-303's recordings score a little further for it (0.11, 0.10 and 0.12 a setting with the old rows), as if they
  had less; a recorder's own low cut would do that, so it isn't taken out of the voice.
  Checks: models 1 and 2 within -198 dBFS of before (rounding), 3 bit-exact, model 4's goldens now
  `build/tb303-golden-29`; plugin and host tests pass, corners 0 unconverged at 44.1/48/96 kHz, service 11 of 11, no
  block late at 128 or 1024 (worst 23 and 37 %), auval passes; no CPU cost (midi 7.0-7.1 % of a core before and after).

- 2026-12-23, accuracy (unreleased, model 4): **RESONANCE's wiper, loaded as the board loads it.** With the knobs
  near 5 every measured unit's notes started brighter than ours. Harmonic by harmonic the error was the fundamental:
  0.3-0.7 dB strong against the rest at RESONANCE part way up, nothing at 0 and little at 10, in 0.4.1 as well. The
  model loaded VR4-A's wiper with a fixed 50k. On the board half of that load is the VCA's R122 through C22 (10 nF,
  156 Hz), which lets go of the wiper at the lows, so the wiper sits higher there and the loop takes more of the
  fundamental away. Now solved with both loads (`Calibration::resWiperLoads`, 1 from model 4; models 1-3 bit-exact).
  Against SPICE at VCF OUT, 65 Hz, RESONANCE 0.25-0.85: +0.12 to +0.52 dB before, -0.06 to -0.15 now; the whole
  voice with every knob at 0.5, the waveform's error -23.9 / -25.3 -> -27.2 / -29.8 dB. A plain saw's first 50 ms at
  RESONANCE 5, brightness against the unit's: Din Sync -119 -> -59 cents, Adolf -100 -> -51, the RE-303 -33 -> -3,
  KT (RESONANCE 5-7) -28 -> +23. No fitted value in it.
  The rows then refitted on it (`q21Beta`, `q21TailmA`, TM3, RESONANCE's track, the MEG, ENV MOD's track and the
  accent sweep's parts free, scored on every set), and each fitted again on half its clips and scored on the other
  half. Two hold and are taken. Din Sync: Q21's gain 408 and tail current 0.5425 mA, TM3 2.94 ms, the MEG's peak
  9.95 V, VR4-B 44.6k: brightness over its 168 clips 97 -> 59 cents (117 before the wiper; RESONANCE 10 270 -> 114),
  spectrum 1.41 -> 1.29 dB, J 4.26 -> 3.84 (4.71); held-out halves 4.12 -> 3.92 and 4.61 -> 4.41 (those two
  fits stopped in their first pass); five positions 5-13
  cents further on resonant peaks 57-111 cents off before. KT: Q21's gain 342 and 0.5275 mA, RESONANCE's track to
  90.75 %: brightness 27 / 23 / 67 -> 15 / 12 / 47 cents over its three sets, J 3.60 -> 3.43 (3.58); held-out halves 3.73 ->
  3.58 and 3.45 -> 3.29. Adolf's, AV's and the RE-303's rows stay (Tried and dropped). Every unit's J against before the
  round: Din Sync 4.71 -> 3.84, Adolf 5.05 -> 4.93, AV 4.61, KT 3.58 -> 3.43, the RE-303 5.01 -> 4.96. SERVICE's WHAT
  DIFFERS lists Q21/Q20, and R63 and R72 on one line (KT's 18 parts fit). `tb303blocks vcf` runs the VCA's input too, or
  C22 never charges; `TB303_WIPERLOADS=1` for `tools/spice`'s comparisons, with `TB303_MEGCIRCUIT=1`. Checks: goldens
  of models 1-3 bit-exact (model 4's now `build/tb303-golden-28`), plugin and host tests pass, corners 0 unconverged at
  44.1/48/96 kHz, SERVICE self-test 0 FAIL, auval passes, no block late at 128 or 1024; no CPU cost.

- 2026-12-21, UX (unreleased): **The panel's legends, one width per typeface.** Each legend was fitted to the
  width measured off the photo (0.78-1.25x), so letters of one typeface came out different widths: C#, D#, F#, G#
  and A# stretched 10-25 % beside a plain C and D, where on the panel the C of C# is a plain C (reported by a
  user). Now the legends of one font and cap height share the median of their words' measured/natural widths
  (the medium legends' median is 1.00: the font's own width), and a single character or a note with its sharp
  takes its set's width. The sharp is drawn as the photo's: 1.17x the cap height (0.64x before), from 0.16 cap
  above the baseline to 0.33 cap over the letters, 0.2-0.3 mm from the letter. Other legends moved 3-16 % (PLAY
  -16 %, SLOW +11 %, DEL +8 % and INS -7 %, now alike). Sound bit-exact (drawing only). The same per-legend fit is
  in the SH-101, TR-606, TR-808, TR-909 and DX7 panels, not changed here.

- 2026-12-20, accuracy (unreleased, model 4): **The RE-303's square.** With squares in the note-by-note check, the
  RE-303's sat 3.62 dB per harmonic off against 0.95 for its saws. The square over the saw at the same knobs gives
  its duty note by note: a 45.8/47.8/49.6/48.0 % pulse at 55/73/110/147 Hz, the model's 46.3/48.4/48.6/47.0 %, so
  its duty follows pitch more steeply. C11 sets the low notes' duty; C10 (0.01 uF, the saw's path into Q8's base
  through R34) how it follows the pitch, made a unit part for this (Factory 10 nF; models 1-4 bit-exact). At C11
  0.9 uF and C10 7 nF: 45.2/47.8/49.5/48.0 %, each harmonic against the fundamental 3.62 -> 1.64 dB, 15 of 16
  closer, long-term spectrum 0.87 -> 0.82 dB; the saws unchanged. C10 is 30 % under its printed value, past a
  film capacitor's 10 %, and the replica's parts list wasn't found: held to 9 nF, 55 Hz falls to a 43.8 % pulse.
  Two scenes (ACCENT, CUT OFF and ENV MOD) measure darker in their first 50 ms (the centroid 21 -> 155 and 43 -> 68
  cents) while their harmonics come closer; on a listen the new parts sounded closer in all six, though still not
  the same.

- 2026-12-20, accuracy (unreleased, model 4): **Din Sync's square, and squares in the note-by-note check.** On a
  listen to the two Din Sync clips `unitcheck.py` scored furthest on the resonant peak, the first (square, CUT OFF,
  RESONANCE, DECAY and ACCENT 5, ENV MOD 10: +709 cents) sounded the same as the recording and the second (CUT OFF
  7.5, ENV MOD 5: +689) didn't. The first was one 40 ms window of one note: on a C2 square read on its odd harmonics
  only (131 Hz apart), at RESONANCE 5, the picked peak jumps between them. The second wasn't the resonance at all: at
  the same knobs the saw matches within 1-3 dB per harmonic, the square's 9th-15th harmonics stood 3-25 dB over the
  unit's. The square over the saw at the same knobs (the filter cancels) gives each unit's square: Din Sync's at C2 is
  a 46.6 % pulse (even harmonics 6-14 dB under the odd, the 15th nulled; within ~1 dB of a pure pulse), ours 47.8 %.
  The model's duty follows the other units' squares across pitch (Adolf's C1-C4 40-48 %, within 0.1-1.1 %; the
  RE-303's within 0.5-1 %), so it's that unit's part: C11, the shaper Q8's emitter capacitor (1 uF electrolytic), at
  0.87 uF (R45 22k moves it too, but past its 5 % only). Its 84 square scenes, each harmonic against the
  fundamental: 2.86 -> 1.05 dB mean abs, every one closer, as close as its saw (1.01, which doesn't move); long-term
  spectrum 1.81 -> 1.60 dB, frames 3.16 -> 3.05. The first 50 ms' centroid goes 122 -> 139 cents darker: the square's
  excess 600 Hz-1 kHz had hidden a 1-2 dB shortfall at its 3rd-11th harmonics there that the saw shows too (Known
  inaccuracies, the brightness in the first 100 ms). C11 and R45 are unit parts now (Factory 1 uF, 22k; models 1-4
  bit-exact), C11 on SERVICE's WHAT DIFFERS. The check itself: a `harm` measure (above), the centroid on every
  harmonic, the resonant peak the median over three windows and on the saw only; it ranks those two clips as heard
  (2.6 and 3.9 dB). Read that way, Din Sync's resonant peak is 56 cents off its unit (69.6 in 0.4.1), not the 131
  the odd-only reading gave. Against 0.4.1, now: Din Sync J 5.49 -> 4.71 (harm 1.99 -> 1.03 dB, late 85 -> 66 cents,
  spectrum 1.56 -> 1.42), CUT OFF 5's saws 15-21 cents further on the peak; AV and KT nothing moved away; Adolf's and
  the RE-303's as before (resonance ~10 cents, excepted after a listen). Goldens bit-exact (models 4 and 3), plugin
  and host tests, corners 0 unconverged at 44.1/48/96 kHz, auval, SERVICE self-test 0 FAIL; no CPU cost.
- 2026-12-20, release gate (unreleased, model 4): **0.5.0 against 0.4.1.** Adolf and the RE-303, model 4 against
  model 3 as released, on a listen over their recordings (Adolf's S1, E2 and L3 at 120 BPM and E2 at 40, five RE-303
  clips; slides at recorded timing): both sound right, so both stay on model 4 with their rows, and the gate excepts
  their resonant peak (Adolf's first set 52 -> 63 cents, late 23 -> 31; the RE-303's 56 -> 64), spectra the same.
  `unitcheck.py` over every set, the released 0.4.1's renderer against now: AV and KT nothing moved away (J 5.12 ->
  4.88, 6.94 -> 3.87); Din Sync's set closer on every measure but its pitch (4.64 -> 4.82 cents), the five positions
  above 9-16 cents further; Adolf's second set the same. Factory closer over Din Sync's, Adolf's, AV's and the
  RE-303's clips (spectrum 3.78 -> 3.68, 3.38 / 4.02 -> 3.34 / 3.97, 3.75 -> 3.72, 2.72 -> 2.68 dB; the RE-303's
  ACCENT 0 / 8, CUT OFF 8, ENV MOD 8 and RESONANCE 10 peaks 10-19 cents further), further over the modded unit's
  (CUT OFF opening from the start, excepted). The plugin is unchanged since the last check set.
- 2026-12-19, tools: **`tb303render`'s slides at recorded timing.** A note's `shift` (its recorded timing) moved its
  key-up with it, so a slide whose next note was recorded later let the key go first and played a new note: 8 of
  the 22 slides in Adolf's two S1 takes (heard in the A/B, 1.4-2.1 s into S1 at 120 BPM). A slide now holds its key
  until the next note's own start. Those slides follow the unit's within 0.3 semitones; the unit's other recordings
  have no slides with shifts. The note-by-note checks over Adolf's sets barely move (0.4.1 against now, both
  rendered again: resonant peak 52 -> 63 and 33 -> 35 cents, as before). The plugin plays MIDI, so it never had this.
- 2026-12-19, accuracy (unreleased, model 4): **Every unit against 0.4.1, by knob position.** `unitcheck.py` run
  against the released 0.4.1's renderer (built from its tag) found that not every unit was closer: Din Sync's CUT OFF
  0 at RESONANCE 75-100 % rang 1-2.4 semitones under the unit (0.4.1 within 10 cents), AV's resonant peak 5 -> 22
  cents off, Adolf's 55 -> 65 and the RE-303's 56 -> 64, with their spectra the same. Two causes, both scores that
  averaged a set: Din Sync's CUT OFF top refit (below) lowered FULL CUT OFF and moved the track's ends, and with TM3
  held at the dial's centre that took the bottom down too (a whole-set median of the peaks hid it: 6 of 168 clips);
  the MEG refit of 2026-12-18 was scored on the spectrum alone, and on model 3. The check now also cuts each set by
  knob position (CUT OFF 0, 2.5 ... RESONANCE 0 ...; 3 or more clips), flags a position that moved away, and adds the
  resonant peak at 200-240 ms (the 10-50 ms reading swings with a few ms of timing when the envelope is up);
  `rowrefit.py`'s score weights each knob's positions alike.
  Din Sync: its pot's stop 3 % up the track (`cutoffStopTrack`, model 4's first segment ends at 2.5, a recorded
  position, so only CUT OFF 0 moves): those clips back to 0.4.1's (resonant peak 99 -> 7 cents, height 2.8 -> 0.3 dB,
  brightness 43 -> 17 cents), the CUT OFF 10 fix kept. Against 0.4.1 over its 168 clips: resonant peak 135 -> 131
  cents, late 100 -> 85, spectrum 1.56 -> 1.52 dB, frames 3.25 -> 3.18; five positions 9-16 cents further on readings
  70-180 cents off in both (ACCENT 5, CUT OFF 5 late, DECAY 2.5 late, ENV MOD 5, ACCENT 2.5's height). A refit of its
  CUT OFF law instead traded positions against each other.
  AV: refitted on model 4 (TM3 2.908 -> 2.966 ms, R63 219k, C13 1.065 uF, R72 94.3k, VR4-B 41.8k): against 0.4.1
  resonant peak 4.9 -> 1.6 cents, height 0.72 -> 0.30 dB, brightness 25 -> 19 cents, spectrum 2.69 -> 2.63 dB.
  Adolf and the RE-303 keep their rows: refits found trade the resonance readings against the spectrum and move other
  positions away; none beats 0.4.1 on every measure on model 4. What's left against 0.4.1: Adolf's first set peaks
  55 -> 65 cents, late 21 -> 31 (its second set the same), the RE-303's peaks 56 -> 64, spectra the same.
  Factory against the four stock units' clips: closer (Din Sync 3.78 -> 3.68 dB, Adolf 3.40 / 4.02 -> 3.35 / 3.97,
  AV 3.75 -> 3.72, the RE-303 2.72 -> 2.68); against the modded unit's further, all from CUT OFF opening from the
  start (518 against 468 Hz at its CUT OFF 2). KT: closer on every set. Checks: goldens bit-exact (models 4 and 3,
  `build/tb303-golden-24`), plugin and host tests pass, corners 0 unconverged at 44.1/48/96 kHz, auval passes,
  SERVICE self-test 0 FAIL; no CPU cost.
- 2026-12-19, process: **Every set, note by note, before and after.** One user's R63 216k and RESONANCE stop at
  98 % were fitted on his ENV MOD sweep alone and rechecked on his other sets only by the long-term spectrum, which
  went closer (his CUT OFF sweep 0.96 -> 0.88 dB) while that sweep's resonant peak went 45 -> 60 cents off (CUT OFF 0
  +1 -> +51) and his first set's 16 -> 27; the refit on both sweeps (below) was spent undoing it.
  `private/tb303/reference/units/tools/unitcheck.py UNIT|all` now renders a unit's row over every recording set it
  has (Din Sync's 168 clips, Adolf's 34, AV's 3, that user's three sets, 58 clips, the RE-303's 32) and measures each
  note against the recording: the VCO's pitch, the level (the set's gain matched once), the attack's brightness, the
  resonant peak's frequency and height, plus abscan's spectrum and frames per scene. `--cal` compares the row with
  candidate values, `--save` / `--against` across a build; a scene or set that moved away by more than its tolerance
  (5 c pitch, 10 c peak, 25 c brightness, 0.5 dB level and height, 0.2 / 0.3 dB spectrum and frames) is flagged and the
  exit code is 2. On that change it flags the CUT OFF sweep and the first set; the day's KT changes together move no
  set away (resonant peak 16 -> 10, 46 -> 11, 45 -> 44 cents mean abs over the three sets), with a few low-cutoff
  attacks ~25 cents brighter, the 98 % stop's known cost. `rowrefit.py` scores with its J (mean abs over every set
  and measure, in tolerances; `--spectrum` for the old one-set score) and ends with its report, best against the row.
  Any one number can fall while a set moves away (J did, 6.21 -> 6.06, on that change), so the flags are the guard.
- 2026-12-19, accuracy (unreleased, model 4): **One user's unit on both its sweeps.** That unit's R63 216k and
  RESONANCE stop at 98 % (the entries below), fitted on its ENV MOD sweep, put its CUT OFF sweep 30-50
  cents sharp on the resonant peak (each mark's median over its 28 notes, 10-50 ms): CUT OFF 0 +65, 10 +53,
  where both had been within ~10. The unit's own CUT OFF 2 and ENV MOD 0 clips (same knobs, different
  days) agree within 1 Hz, so it was ours. TM3, R63, VR4-B and ENV MOD's law refitted on both sweeps
  together (`kfit.py`-style coordinate descent; score the ENV MOD sweep's plain and accent peaks, ENV MOD 0
  and 10 weighted 3, plus the CUT OFF marks' mean abs): TM3 2.418 -> 2.491 ms, R63 216k -> 214k, VR4-B
  44.5k -> 42.8k, ENV MOD from 17.75 -> 14.75 % of the turn, its law's share at mid 0.21 -> 0.225 and knee
  59.75 -> 61.6 %. Score 104.8 -> 82.1: ENV MOD plain notes 35.8 -> 28.5 cents (ENV MOD 0 +37 -> +6, 7 +27
  -> +5, 10 +9 -> -3), the accent 36.6 -> 37.6, the CUT OFF marks 62.6 -> 44.1 (0 +65 -> -5, 10 +53 -> +4).
  R63 alone can't take it: 1 % moves ENV MOD 10 about 17 cents and the low end too, so TM3 moves with it.
  CUT OFF 3-5 stay -105, -105, -174: ours matches them with the knob at 3.16, 4.25, 5.36 (1-9 all within
  0.41 of a mark), and the unit's 5 -> 6 step is +221 cents against ~400 for its neighbours, so they follow
  its knob. Long-term spectrum: 47 clips 0.536 -> 0.479 dB, the CUT OFF set 0.881 -> 0.852; resonance
  height within ~1 dB as before (CUT OFF 0 -1.6 -> +0.1, 4-5 -0.4 -> -1.2). Checks: goldens bit-exact
  (models 4 and 3), plugin and host tests pass, corners 0 unconverged at 44.1/48/96 kHz, auval passes,
  SERVICE self-test 0 FAIL; no CPU cost.
- 2026-12-19, accuracy (unreleased, model 4): **Din Sync's CUT OFF top.** On a listen, Din Sync's scene at
  CUT OFF 10 and ENV MOD 5 was wrong. Its resonant peak note by note (spectrum whitened by the saw's 1/k,
  every RESONANCE 75-100 % scene): at CUT OFF 10 the row rang 1.5-2 semitones above the unit once each
  note's envelope had decayed (median +145 cents, as in 0.4.1), at CUT OFF 7.5 on pitch (+13). Ending its
  track sooner on the turn lowers CUT OFF 10 but brightens 7.5 by 2-5 dB at 1.5-4 kHz (TM3 holds the
  dial's centre, so the track's ends move the whole range); a lower FULL CUT OFF lowers both. The two
  together: FULL CUT OFF 2088 -> 1939 Hz (full CUT OFF's ring at its TM3 1450 -> 1304 Hz) with the track
  21-93.5 % of the turn (was 22.5-95.5 %). The peak's median CUT OFF 10 +145 -> -11 cents (mean abs 148 ->
  84), 7.5 +13 -> -26 (116 -> 118), 2.5 0 -> 0 (98 -> 112); all 131 -> 111. Its 168 scenes: long-term
  spectrum 1.537 -> 1.550 dB, frames 3.285 -> 3.173 (model 4). Checks: goldens bit-exact (models 4 and
  3), plugin and host tests pass, corners 0 unconverged at 44.1/48/96 kHz, auval passes, SERVICE self-test
  0 FAIL; no CPU cost. A session saved with Din Sync keeps the FULL CUT OFF it stored.
  Found on the way: `rowrefit.py` called `unitscan.score` without a model, whose default is 3, so it
  scored model 3's MEG. The 2026-12-18 refit ("every unit refitted to the circuit's MEG", below) was fitted
  and scored there: its figures (Din Sync 1.59 dB, Adolf 1.67, AV-RE303 0.84, AV 2.56) are model 3's. On
  model 4 the same rows score Din Sync 1.537, Adolf 1.673, the RE-303 0.831, AV 2.676, and a refit there
  (the entry under Tried and dropped) moves them by under 0.06 dB. `rowrefit.py` now scores the plugin's
  model (`--model`, default tb303render's pick).
- 2026-12-19, accuracy (unreleased): **One user's unit's resonance at high cutoffs.** On a listen to ENV MOD 9
  and 10 the unit's plain notes rang more than ours. Measured as the resonant peak's height over the octave
  below it: within 0.5 dB at ENV MOD 0-6 and CUT OFF 0-3 (RESONANCE 10, ENV MOD 0), then short as the cutoff
  climbs, 1-1.7 dB at CUT OFF 5-7 and 3.7-4.5 at 9-10, with the bass 4.5 dB strong against the peak there.
  Tried: Q21's beta (lowers it alike at every cutoff), Q20's tail current (fits the shape, but the level
  moves: the 47 clips 0.48 -> 0.60 dB), R62's drive (as the stop, no more), the loss at the top (0.1 dB).
  The unit's RESONANCE stop 96 -> 98 %: ENV MOD 7-10 within ~1 dB (were 1-2.6 short), CUT OFF 0-3 ~1 dB
  hot; the CUT OFF set 0.952 -> 0.881 dB, the 47 clips 0.483 -> 0.500, ENV MOD's accent peaks 44 -> 37 cents.
  The A/B of ENV MOD 6-10 all closer (0.5/1.7/1.0/1.9/0.8 -> 0.3/0.5/1.1/1.3/0.8 dB, against 0.5.0 as held).
  Other units and models bit-exact; tests, corners, SERVICE self-test and auval pass.
- 2026-12-19, accuracy (unreleased, model 4): **R63 a unit part; one user's ENV MOD 10.** At ENV MOD 10, the
  knob's end stop, one user's unit's plain notes played 84 cents over ours: past the end of ENV MOD's track
  only the circuit sets the depth, and R63 (ENV MOD's wiper into the summing node, 220k) was fixed in the code.
  It's a 5 % part, and 1 % of it moves the peak at full ENV MOD about 40 cents. `Calibration::r63Ohms`
  (220k; `tb303render` key `r63Ohms`; a WHAT DIFFERS row): that unit's R63 216k, its ENV MOD law refitted
  with it (`envfit5.py`: plain notes' and the accent's resonant peaks, the end stops counted three times as
  the only marks a hand sets exactly). ENV MOD 10 -84 -> -5 cents, 7 +81 -> -1, 9 -54 -> -5; the plain notes
  61 -> 36 cents from the unit's (mean abs over 0-10), the accent 46 -> 44. Its other sets: the 47 clips
  0.485 -> 0.483 dB, the CUT OFF set 0.963 -> 0.952. Every other unit and model bit-exact (golden-21,
  golden-20-m3 at model 3), so no CPU cost; plugin and host tests pass, corners 0 unconverged at 44.1/48/96
  kHz, SERVICE self-test 0 FAIL (that unit's 18 parts fit the scope's screen), auval passes. The note body
  (10-60 ms) at ENV MOD 10 comes within 0.5 dB at 2.8-3.6 kHz (the old row 1 dB under), but the attack there
  gains 3 dB on an attack already too bright (Known inaccuracies), so the loop's long-term spectrum reads
  0.7 -> 1.1 dB at ENV MOD 10.
- 2026-12-18, accuracy (unreleased, model 4): **Every unit refitted to the circuit's MEG.** Each row had been
  fitted on the old MEG, and on the new one every unit but one scored slightly further from its recordings
  (long-term spectrum, mean over its scenes): Din Sync 1.62 -> 1.71 dB, Adolf 1.68 -> 1.69, AV 2.62 -> 2.67,
  AV-RE303 0.86 -> 0.93; one user's unit 0.51 -> 0.50. Din Sync lost most at full ENV MOD with accents.
  Refitted with the rest of each row held (`rowrefit.py`: the MEG's peak, DECAY's pot, ENV MOD's ends): Din
  Sync 1.59 dB (MEG peak 9.61 -> 9.90 V, ENV MOD from 14.5 % of the turn), Adolf 1.67 (10.12 -> 10.22 V,
  VR6 899k -> 847k, ENV MOD from 5 %), AV-RE303 0.84 (9.49 -> 9.58 V, ENV MOD from 23.5 %), AV 2.56 (9.64 ->
  9.82 V with its accent sweep's C13, R72 and VR4-B and its BA662 limit, the MEG feeding the sweep; its three
  clips don't move with ENV MOD or DECAY): every unit closer than before. The faster fall now solved is why
  the peaks went up.
  The user's unit at ENV MOD 8 played its plain notes darker than its recording, with the accent right: on
  the old MEG no ENV MOD law fitted both. On the new one its law was fitted to the plain notes' and the
  accent's resonant peaks together over the ENV MOD 0-10 sweep (the peak read on the spectrum whitened by
  the saw's 1/k, so a weak resonance isn't taken for the 2nd harmonic): its track 17-93 % of the turn,
  its two segments meeting 56 % of the way round (`envModKnee`, listed under WHAT DIFFERS as "ENV MOD
  knee"). Plain notes 80 -> 61 cents from the unit's (mean abs), the accent 78 -> 46; at ENV MOD 8 the plain
  notes' level above 1 kHz against 250-500 Hz went from 1.2-1.7 dB under the unit's to within 0.3 (0-80 ms
  of each note). What's left swings with the position (ENV MOD 6 -60 cents, 7 +81, 8 +9), as a knob set by
  hand does, and no smooth law follows it. Its 58 clips 0.60 dB on the old MEG, 0.58 now. Checks: plugin and host
  tests, corners (none unconverged), SERVICE's self-test, auval; models 1-3 bit for bit; bench 108.2 ->
  111.6 % summed over 18 workloads against model 3 (~0.2 % of a core each); goldens `build/tb303-golden-21`.

- 2026-12-18, accuracy (unreleased, model 4): **The MEG as the circuit makes it.** At ENV MOD 8 a unit's
  plain notes played darker than its recording while its accents matched, and a refit of ENV MOD's law
  that brought the plain notes in put the accents 0.3-1.1 semitones high at 5-9. Against
  `tools/spice/env.cir` the model departed the same way, more with ENV MOD: plain notes 16 cents low at
  ENV MOD 0 to 65 at 10, an accent's rise over them 17 to 82 cents too high (12-25 ms; 37 to 118 at
  25-55 ms). Three simplifications, all three now the circuit in model 4 (`Calibration::megCircuit`):
  C62 charged from an ideal 11.2 V for 1.3 ms (every note peaked alike: SPICE's first note 11.19 V, in a
  run 11.31, after an accent 11.23, on an accent 11.26, at DECAY 0.9), now Q38 with C54, C55 and the
  collector's loads; the fall's four fixed-point steps (2-5 % short, C62 up to 0.22 V high), now solved;
  the Darlington as 1.25 V with a floor at 0, now Q41/Q40 into J39 with the ENV MOD and accent pots'
  loads (node E holds the MEG ~20 mV up at the bottom, as in SPICE). After: C62's peaks within 20 mV of
  SPICE's, 6 between note contexts; C62's fall within ~0.03 V; plain notes 7-12 cents low at every ENV
  MOD (node E and the MEG's scale, both calibration); an accent's rise within 8 cents of SPICE's in
  both windows; the MEG to 10 % 176 / 536 / 2459 ms against 174 / 530 / 2437. Models 1-3 bit for bit
  (`TB303_MODEL=3 tb303bench check`); the plugin sleeps once a quiet MEG is under 0.25 V on model 4 (it
  never quite reaches 0). Three solves more (Q38 at most 7 iterations, the fall 8, the buffer 22); corners
  none unconverged; bench +3.4 % summed over 18 workloads against model 3, back to back (~0.2 % of a core each). Golden
  renders `build/tb303-golden-20` (before) and `-20-m3`. The units refitted to it in the entry above.

- 2026-12-18, accuracy (unreleased): **UNIT's KT at CUT OFF 0.** Heard against the unit's recording,
  KT at CUT OFF 0 was darker: its resonant peak sat 1.4 semitones low (-139 cents, plain notes, median),
  about 6 dB short at 500-630 Hz. The unit's peak moves only a semitone from 0 to 1. A row can now
  start CUT OFF's first segment some way up the track (`cutoffStopTrack`); KT's starts 7.8 % up and
  reaches the track's place at 1 a tenth of the way round. CUT OFF 0: -139 -> 0 cents; 1-10, Factory
  and the other units render bit for bit as before (`docs/units.md`). WHAT DIFFERS lists it as "CUT OFF
  stop" (the track's share at the stop, as RESONANCE's), and a list longer than 15 takes six rows a column
  (KT's is 16). Checks: plugin and host tests, corners (none unconverged), SERVICE's self-test, auval.

- 2026-12-17, accuracy (unreleased): **CUT OFF opens from the start of its turn: model 4.** A user's
  report: CUT OFF did nothing from 0 to about 2, where a real unit's opens from 0. Model 2's track
  started 18 % into the turn, fitted to recordings at 0 and 25 % that can't tell a dead start from a
  slow one. Model 4 (a new one: the model 4 of 2026-12-15, the click, was folded into model 3 before
  it shipped) gives the pot's first quarter a segment of its own, from the stop to where the track is
  at 25 % (`docs/model.md`, "CUT OFF from the start"). Factory at CUT OFF 0, 1, 2: 449, 484, 518 Hz
  (model 3: 449, 449, 468); from 2.5 up, the same to the hertz. Every measured unit's score as it was.
  UNIT's Factory v3 is model 3 (0.4.0, 0.4.1), and sessions saved with it load with it. Kai Tracid's
  row refitted to its CUT OFF 0-10 set: its own pot law and R47 6.8k, 2.47 -> 1.20 dB, its other clips
  as they were (`docs/units.md`). WHAT DIFFERS lists a dead CUT OFF start, CUT OFF's knee and R47;
  R119 and R120 share a line, so the longest list (Kai Tracid's, 15) fits. CPU: one comparison a
  block; `tb303bench time 3` at 48 kHz: midi 7.35 %, sequencer 7.13 %, idle 1.01 % of a core (7.1 / 7.0 /
  1.0 on 2026-12-13, before this and the other work since). Checks: plugin test (2 new: CUT OFF 0 -> 1.5 brightens a note 0.89 dB, model 3 none), host
  tests, SERVICE's self-test, auval. Open: with Kai Tracid's unit on the bench the scope times TP6's
  ring at 2.73 ms where TM3 says 2.42 (2.66 against 2.39 before this change), the only unit off by
  more than 0.15 ms.

- 2026-12-16, accuracy and UX (unreleased): **POWER holds its knob and takes its time.** VOLUME swept
  into OFF with nothing to stop it, and the CPU started the moment it came back up. Now a drag rests
  at the OFF end until it is pulled 16 px past it, off and on (the wheel likewise, and a coasting
  scroll never switches it), and switch-on keeps the panel dark for the reset circuit's 0.66 s
  (`firmware.md`, Power-up). In SYNC, RUN and the clocks wait for the CPU, so a 303 switched on under
  a playing host starts on step 1 and on the 16ths. A loaded session still opens as it was saved.
  Cost: a song that automates VOLUME to 0 and back has the sequencer silent 0.65 s longer. Waits on
  data: the delay timed on a unit. Checks: plugin test (4 new), host tests, SERVICE's self-test, auval.
- 2026-12-16, UX (unreleased): **the knobs and selectors have their real shapes**, on every unit and
  in SERVICE. They were drawn as full circles and an even bar. Two photos from above show each cap
  cut straight on the pointer's side, with a grooved face sloping from the cut to the foot, and the
  bar knobs cut straight and grooved at the pointer end and curved at the tail. Fitted: the cut at
  0.7 of the small caps' radius and 0.6 of the large ones', about 30 and 50 ridges (64 and 90 were
  drawn). The line across VOLUME's cap was that groove misread, and is gone. Sizes in `panel.md`,
  section 6. Drawing only: SERVICE's self-test and auval pass.
- 2026-12-16, accuracy and UX (unreleased): **UNIT's KT is Kai Tracid, with its ENV MOD law and its
  own panel.** Accuracy: 24 more clips from the unit (ENV MOD 0-10, ACCENT 0-10 at RESONANCE 0, VOLUME 5
  and 10). ENV MOD's track 20-95 % of the turn with 18 % at mid: ENV MOD 0-10 1.45 -> 0.74 dB (frame by
  frame 2.99 -> 2.62), all 47 clips 0.68 -> 0.52, none more than 0.13 dB further (docs/units.md). The
  ACCENT sweep answers plan 17. Factory and the other units are untouched. UX: with that unit on the
  bench the panel is drawn as a photo of it shows (`plugin/TracidPanel.h`): blue LEDs, on the panel
  and in SERVICE, the tracid sticker above TB-303, and no cap on TUNING, whose shaft still turns. The
  name changed with its owner's OK; a session keeps its unit (it stores the index). Checks: plugin and
  host tests, corners (none unconverged), SERVICE's self-test, auval.

- 2026-12-15, by ear (unreleased): **model 3 heard against the units before release: all as the
  real ones.** Five scenes (`private/tb303/reference/scenes/release-check/`), each the real
  recording, then that unit's UNIT row, then Factory: KT's pattern at VOLUME 10 (the accents stand
  out as much), ACCENT 10 at RESONANCE 10 (the accents' sweep), RESONANCE 10 (the whistle's
  strength and length), Din Sync's unit at CUT OFF 0 (the tick at each note's start) and Adolf's S1
  with every knob at 5 (overall). Each one's changes in this release were heard as on the unit.
  This settles the listens the VOLUME, ACCENT, RESONANCE and click entries below waited on.

- 2026-12-15, tooling (unreleased, bit-exact): **voice models 3 and 4 are one, model 3.** Model 3
  was never released, so only the next release's sound needs a number: what was model 4 (model 3
  and the VCA's turn-on click) is model 3 now, bit-exact (build/tb303-golden-19 for it, -19-m1 and
  -19-m2 for models 1 and 2); a session saved by an unreleased build as model 4 loads as 3. In the
  entries below dated before this one, "model 4" is today's model 3 and "model 3" is it without the
  click.

- 2026-12-15, UX (unreleased, bit-exact): **PATT.GROUP's numerals sit in their brackets.** Reported
  by a user (GitHub #12: "the curve lines unifying 1 and 2 are offset"). On the unit each numeral
  is about 2 mm tall and centred in a break in its bracket line, about 0.5 mm clear each side. Ours
  had I at 1.3 mm, 0.5 mm low, on a line with almost no break; II and III at 1.5-1.6 mm, 0.2-0.4 mm
  under their line, touching it. Measured again from the Sims top-down photo (dark-pixel extents
  less the blur): I 1.90 mm at y 51.72, its line broken 50.10-53.20; II and III 2.08 mm, centred on
  the line, the line stopping at 75.35/78.45 and 100.30/103.35 (docs/panel.json, PanelData.h
  regenerated). IV was already right.

- 2026-12-15, UX (unreleased, bit-exact): **UNIT on top; short names; what each unit is.** UNIT has
  its own case at the top of SERVICE's right column, above the scope and WHAT DIFFERS (which unit is
  on the bench comes before what's measured on it); the cases below moved down 32 px and the
  trimmers' panel lost the row, so the trimmers stay where they were. The rows are named Din Sync,
  Adolf, AV (acidvoice.com's), KT and AV-RE303, and each one's line under the screen says what the
  unit is, not what was recorded. The list's second heading reads MEASURED UNITS. The names are the
  Unit parameter's choices: a session keeps its unit (it stores the index). The measured units are
  listed by name (Adolf, AV, AV-RE303, Din Sync, KT; kUnitOrder, which the arrows follow too), and
  the AV rows' lines say "AV's", not the site's name.

- 2026-12-15, UX (unreleased, bit-exact): **UNIT's list drawn in the panel.** A click on the
  unit's name opened the system's stock menu, which looked nothing like SERVICE. The list now opens
  under the row, drawn like the rest of the right-hand side: FACTORY (Factory, v2 with the versions
  that had it, v1) and MEASURED (the five units), a dot on the unit on the bench; up/down go
  through it, return or a click puts one on the bench, esc or a click outside closes it. The name
  sits in a box with a caret, the arrows are one pair. WHAT DIFFERS puts Factory's values at the
  right of each column so they line up, and its caption names the colours (the unit's, Factory).
  Checks: a new SERVICE self-test (open, click, keys, esc, a click outside); `--unit-list` opens it
  for a snapshot.

- 2026-12-15, UX (unreleased, bit-exact): **Factory v1 and v2 in UNIT; the hidden model number
  gone.** A session saved by an older version kept its sound through a model number nobody could
  see or change. Factory as each released model had it is now a row in UNIT, after Factory: v1
  (0.2.8 and earlier, TM3 at 2.5 ms) and v2 (0.3.0-0.3.1); model 3 never shipped, so it has no row
  and a session saved with it loads with Factory. A session saved with Factory by an older version
  loads with its row (one from before UNIT has no
  unit: Factory), so it sounds as it did, now visibly, and Factory is one click away. The model a
  unit plays on comes from the unit: Factory vN on model N, every other unit on the latest, so the
  measured units follow refits and model changes (each is the closest fit we have). A change to
  Factory's sound adds a row for the one it replaces, once that one has been released. The scope's list shows what each Factory row
  differs in (v1 15 items: the knobs' tracks, the laws, C13, VR4-B, R72, the BA662's limit, which
  followed VOLUME then, no hiss, no click, no whistle loss). The unit parameter's indices stay
  (tb303render --unitfit, scenes by name); the list shows them in kUnitOrder. Renders of models 1-4
  through old sessions bit-exact; plugin tests check that sessions saved by models 1 and 2 load as
  Factory v1 and v2 and one with a real unit keeps it; SERVICE's self-test steps the list in order.
  Model 3 is now reachable only through tb303render --model 3, so the bench's model 3 check goes
  (models 1, 2 and 4 stay).
- 2026-12-15, UX (unreleased, bit-exact): **SERVICE lists what a unit changes.** Picking a unit
  in UNIT moved only TM3-TM5 and VR3 on screen, and the other parts its row sets (where each
  knob's track lies in its turn, C13, VR4-B, R72, R119/R120, VR6, C62, the MEG's peak, the
  BA662's limit and pin 1) showed nowhere. With UNIT picked, the scope's screen (which has nothing
  to measure for it) lists the ones that differ from Factory's, the unit's value in orange beside
  Factory's in grey, up to 15 in three columns (the most, the RE-303's, 14); Factory keeps the
  scope. Kept out of SERVICE as controls: no real unit turns a knob's track, and the parts were
  fitted together, so one turned alone moves away from every recording. SERVICE's self-test
  checks the list (Din Sync's 12, Factory none, every unit's fits).
- 2026-12-15, accuracy, UNIT rows (unreleased, no model change): **the other units checked as
  acidvoice.com's was** (note by note, notes at their own times, onsets aligned, plain notes after
  an accent apart from the rest). A user's unit: no fault of that kind (plain notes with no accent
  before them -0.04 semitone at their start, -0.2 later; those after an accent within 0.2); row
  unchanged. The RE-303: the same check found its CUT OFF law off in the middle of the turn (its
  ENV MOD 0 saw clips: +0.7 semitone at CUT OFF 31 %, +2.3 at 50 %, -1.6 at 80 %, within 0.2 at 0
  and 100). CUT OFF's law alone fixed those and cost the ENV MOD clips (32 clips 1.09 -> 1.21 dB),
  so CUT OFF's and ENV MOD's laws were refitted together, to the resonance in the six ENV MOD 0 saw
  clips and the long-term spectrum of all 16 saw clips: TM3 2.53 ms (FULL CUT OFF reads 2.63 kHz),
  CUT OFF's track 13-93 % of the turn (12-96), ENV MOD's 23-86 % (17-89) with its own law at 24 %
  of the track at mid. The six within 0.5 semitone; all 32 clips 1.09 -> 0.81 dB, frames 7.07 ->
  6.95, 15 closer and 8 further (the worst, 16 saw: 0.41 -> 0.92). Model 3's VCA limit (1.09 V) was
  fitted on Din Sync's notes and checked on a user's pattern, both on the grid, so the rounding
  never reached it; acidvoice.com's own limit (0.61 V, fitted with its notes 9 ms early) holds with
  them aligned: its accents' RMS over the plain notes within 0.2 dB on all three clips, any other
  value further on at least one. Lesson: a resonant peak's height over the median harmonic reads
  the recording's floor wherever most harmonics lie under it (a low CUT OFF), which made full
  RESONANCE look 2-5 dB too proud on two units; against the passband (the first two harmonics) it
  isn't.
- 2026-12-14, accuracy, UNIT row (unreleased, no model change): **acidvoice.com's accent sweep**
  (docs/units.md). Its CUT OFF 100 clip sounded wrong against the row, too high and not as wet: the
  accent sweeps topped out at ~6 kHz where the clip's reach ~7.2 (3 semitones) and rang 7-10 dB less
  proud, from C13 at 1.49 uF and RESONANCE's stop at 97.75 %, fitted to the long-term spectrum.
  Refitted to the resonance's frequency and prominence through each note of the CUT OFF 60 and 100
  clips: C13 1.09 uF, VR4-B 44.3k, R72 90.3k, the MEG's peak 9.64 V, the stop at 98.55 %, FULL CUT
  OFF 2.86 kHz, the clips' DECAY 8.7 (unstated; from the plain notes' slide), TM3 2.91 ms (0.12
  semitone under the fit's: by ear the first notes still sat a hair high). The first notes within
  ~0.1 semitone, those an accent lifts 0.15-0.3 under, accents within ~0.5 from 20 ms on; long-term
  spectrum 2.77 → 2.62. Left: the plain notes
  at CUT OFF 60 ring 3-5 dB prouder than the clip's. It took four passes, each wrong in a way the ear
  found: the scan rounded the clip's notes to the 32nd grid (9 ms early), so the fit read our notes
  later into their sweep, which looked like a 2.4-semitone accent onset no part in spec could close;
  frames compared without aligning onsets (ours 3-7 ms later) misread the prominence by 2 dB; DECAY
  was a guess (6.5) and made the plain notes slide too steeply; and one median over all plain notes
  let the base sit 0.3 semitones high to make up for the notes an accent's sweep still lifts, which
  ours let go of too soon. Lessons: the long-term spectrum barely sees an accent sweep's top or how
  proud it rings; measure the resonance's track at the notes' own times, onsets aligned, and keep
  notes riding an accent's sweep apart from the rest; when a fit leaves a gap no part in spec
  closes, check the measurement first.
- 2026-12-14, accuracy, UNIT row (unreleased, no model change): **acidvoice.com's octave and
  tuning measured** (docs/units.md). Its clips play A#1 to A#2 as 1225 cents in all three, an
  octave 25 cents wide; the row kept the factory's TM5, so its A#1 played 22 cents sharp and
  its A#2 4 cents flat. TM5 2.032 and TM4 -2.5 cents put both within 1.5 cents. A
  scene check found what hid it: unitscan and the A/B pitch-matching tune by the median note, which
  takes a wrong octave as a small offset. At the same time the A/B unit sets were tuned per version
  (`units/tools/tune_unit_scenes.py`, called by `make_unit_scenes.py`): Din Sync's versions had
  played ~6 cents flat and Adolf's row ~4 cents flat, because the scene's TUNING and the row's TM4
  both carried his tuning. Adolf's S1 scenes now play his steps 9 and 14 as rests, as his takes
  have them, not the page's ties. Models 1-4 bit-exact at Factory.
- 2026-12-14, accuracy, UNIT row (unreleased, no model change): **Adolf's TM3 and CUT OFF's law
  from his resonant peaks** (docs/units.md). Fitted to the long-term spectrum, his row's trims
  (2.72 ms, full CUT OFF 1.57 kHz) put the resonant peak 2-2.5 semitones over his at CUT OFF 8-10
  (L6, L7: +245 / +208 cents); his measured ones (2.80 ms, 1.42 kHz; `owner.py ring`) with the
  rest refitted around them (`rowrefit.py`: MEG peak 9.87 → 10.12 V, DECAY's pot 800k → 899k,
  ACCENT's track from 0.75 % to 0, CUT OFF's track end 97 % → the full turn) bring it to +52 /
  +86, CUT OFF 0-5 within ±15 cents, heights within ~1 dB. Long-term spectrum 1.64 → 1.67 dB
  (frames 4.48 → 4.54), 28 of 34 scenes closer than Factory; the clean L1-L2 0.89 → 0.35, A5-A6
  at 120 BPM ~0.3 further. Blind (Astra, L7-120, L6-40, L1-120, A5-120) the two rows can't be told
  apart (ABX 7-10 of 16); by measurement the new one rings at the real pitch. The plugin's loop
  (unit-adolf, remade with the row's new trims): L7 +211 → +90 cents. Models 1-4 bit-exact at
  Factory; plugin tests pass. The old row's loops are kept in
  `private/tb303/reference/unit-adolf-before-2026-12-14/`.
- 2026-12-14, reference data, no sound change: **Adolf's scenes hold each note as long as his unit
  does** (Reference data above; Waits on data, "Why Adolf's gates run long"). Each take's offset
  comes from its own notes where they measure tightly, else the median for its held length; S1's
  one-step notes sit beside slides and take the 2-step figure. After the change the takes' ends
  come within ±3 ms of the real ones (the installed plugin's loop: -5 ms median, from +38).
  Against his recordings his row's frames go from 10.3 to 4.5 dB, Factory's from 11.4 to 6.7, and
  the long-term spectrum stays put (1.59 → 1.64, Factory 3.82 → 3.78). Refitting the row on the
  corrected scenes (`rowrefit.py`: MEG peak and C62, DECAY, the dials, the VCA's saturation, the
  accent current) moved three dials by 0.015 or less for 0.018 dB, so the row was not leaning on
  the short notes and stays. A blind check found the cause: with ours tuned to each recording
  and at its notes' phases, the versions under test sounded alike in every scene, and the real
  unit still apart. Lesson: tune ours to the recording before any A/B, or the pitch is all that
  is heard.
- 2026-12-13, accuracy, voice model 4: **the VCA's turn-on click** (plan 23, the click at the onset).
  Every unit's plain notes open with a ~0.2 ms burst at 5-16 kHz, at every CUT OFF; model 3 had
  none. The BA662's mirrors now turn on as the chip's do: a node on the lateral-PNP Wilson mirrors
  (20 pF) and one on the NPN mirror (7 pF), each passing I_S(e^{V/2V_T} - 1), with a 1 GΩ leak
  (docs/model.md, "The VCA's turn-on click"); Whittle's ECO-07 places the click in the chip, and
  SPICE's transistor-level BA662 makes it at the same moment, about a tenth the size. The burst
  against the note's whole band (`private/tb303/reference/units/tools/clickscan.py`), real / model 3
  / model 4: Din Sync's CUT OFF 0 -41.6 / -55.8 / -40.7 dB, 50 % -44.2 / -54.4 / -42.4, 75-100 %
  -38.9 / -57.0 / -40.2; Adolf's -44.8 / -55.9 / -42.6 at 0, -46.3 / -53.1 / -46.5 at 75-100 %; the
  RE-303's -43.1 / -53.1 / -42.5 at 0, -40.4 / -49.0 / -43.5 at 75-100 %. Onset timing and attack
  unchanged. Each unit's scenes at the recordings' phases (unitscan, long-term / frame by frame dB,
  model 3 → 4): Din Sync's 168 2.220 → 2.201 / 3.241 → 3.196, Adolf's 34 2.511 → 2.463 / 10.359 →
  10.328, a user's 23 1.586 → 1.558 / 2.688 → 2.481, the RE-303's 32 4.393 → 4.318 / 7.022 → 6.856.
  The A/B scan through the plugin: no scene further, none with a worse band or a new anomaly;
  frame by frame Din Sync's 168 6.07 → 6.04, a user's 23 4.78 → 4.59, the RE-303's 9 8.10 → 8.00.
  CPU: `midi` +3.6 % (6.84 → 7.10 % of a core at 48 kHz). Factory and every unit change; models 1-3
  bit-exact (golden-2, -14, -17), golden-18 is model 4's; corners 0 unconverged (the new solver
  at most 7 iterations), plugintest, the host test and auval pass. A/B: the click scenes (Din Sync's
  CUT OFF 0 and 25 %, saw and square; Adolf's A3; the RE-303's) against model 3 as recorded. Lesson:
  a click a part makes at a note's start is a charge, so a band's energy over the burst, not its
  peak, is what to size it by.
- 2026-12-13, tooling and accuracy, **each note at its recording's VCO phase.** `tb303render` takes a
  note's `phase` (where the free-running VCO's cycle stands shortly before it, through
  `Voice::setVcoPhase`, a tools-only hook) and `shift` (ms); `phases.py` (private/tb303/reference/
  units/tools) reads both off each recorded note (docs/units.md), and unitscan plays them. The
  phase is plain to see (best match 0.86-0.99, worst -0.6). Factory → unit with the phases: Din
  Sync's 3.75 → 1.63 (unchanged parts), Adolf's 3.84 → 1.61 (30 closer, none further; refitted:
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
  so not the recordings' quirks), the RE-303's 1.29 → 1.11 (30 / 0, was 21 / 0); Adolf's gained
  nothing (unchanged). Factory and models 1-3 bit-exact; plugintest, the host test and auval pass. A/B
  1072-1111 re-rendered. On Din Sync's two-note scenes the plugin's and tb303render's scores differ by
  up to 1.6 dB with where each VCO starts (0.15 dB without the notes' first 25 ms): a scene's figure
  is good to ~±1.5 dB there (docs/units.md).
- 2026-12-13, accuracy, **the units refitted: no scene bought with others.** The units' fit now adds
  3 × the mean of how far any scene stands further from its recording than at Factory, and CUT OFF's
  track ends on the turn are fitted parts (VR3, as ACCENT's and ENV MOD's). Long-term distance,
  Factory → unit (closer / further by 0.5 dB): Din Sync's 4.00 → 1.84 (141 / 5; was 1.97, 133 / 10),
  Adolf's 3.81 → 1.75 (26 / 1; was 1.76), a user's 4.30 → 0.70 (23 / 0; was 0.77), the RE-303's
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
  Adolf's 3.81 → 1.76 (34), acidvoice.com's 3.70 → 2.63 (3), a user's 4.30 → 0.77 (23, all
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
  unit rang shorter than ours at RESONANCE 10 (7 %), and so did Din Sync's and Adolf's once ours'
  ring was matched to theirs (first read at CUT OFF 0, where ours rings 2 semitones under Adolf's and
  Q climbs ~12 % a semitone: it passed for spread). Scored with a new measure, each note's ring Q
  with ours rendered at four TM3 rings and read at the unit's ring: model 3 before, a user's unit +5 %,
  Din Sync's +8 %, Adolf's +9 to +41 % (L3-L6), RMS 22 %. **Model 3:** RESONANCE's wipers stop at
  97 % of their track (`Calibration::resTrackMax`), both gangs: -3 %, -1 %, -12 to +13 %, RMS 7 %;
  the user's 7-9 unchanged or closer. Accent check 0.69 → 0.61; Din Sync's 400 notes 3.795 → 3.806;
  Adolf's resonant peak 77 → 76 cents RMS; A/B scan: Din Sync's 168 scenes 3.89 → 3.80 dB, Adolf's
  3.56 → 3.42 and 4.32 → 4.05, acidvoice.com's 3.79 → 3.55, the RE-303's 2.79 → 2.69, ADSR Sounds'
  5.94 → 5.86; the whistle at every knob 100 % 3-5 dB under Din Sync's (whistle-check 2.54 → 3.08).
  docs/model.md, "Full RESONANCE". The plugin test's stability case read -29.8 dB against its -30
  limit: its energy under 12 Hz is unchanged (-11.4 → -11.3 dB, flat loop to loop), the total 1.1 dB
  lower; unstable calibrations (Q21 β 600-1000) read -7 to -11 there, so the limit is -20 dB now.
  Models 1 and 2 bit-exact (golden-2, golden-14); model 3's golden renders build/tb303-golden-17. CPU
  unchanged. A/B 1029-1033 (a user's RESONANCE 10 and 9, Din Sync's every knob 0 at RESONANCE 100 %,
  Adolf's L4 and L5: real, before, now). Lesson: compare a resonance's Q only with the ring at the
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
  dB, none further), Adolf's 34 4.17 → 4.03, the RE-303's 32 2.77 → 2.79 (its settings 05 and 13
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
  0.3.1 → model 3): Adolf's 34 scenes (rendered at VOLUME 10; its VOLUME isn't stated) 4.20 →
  4.17, acidvoice.com's 3 3.85 → 3.79, ADSR Sounds' 12 5.94 → 5.94, the RE-303's 64 2.75 → 2.77, Din
  Sync's 175 (VOLUME 6) 4.12 → 4.12; no new anomalies, no more bands worse than the shipped clip.
  The cost, accent by accent: Adolf's unit flattens at ~0.7 V, so its accents' spikes in their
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
  the notes' 2.0 ms: Din Sync's 2.03 kHz, Adolf's 2.06, ADSR Sounds' 2.16, the two others 2.4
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
  1; best at TM3 2.8 ms, 1.42 kHz), Adolf's 3.71 -> 2.66 (12 / 2; 2.65 ms, 1.53 kHz), ADSR Sounds'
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
  2.12 -> 3.56 dB long-term, Adolf's 2.40 -> 3.43, ADSR Sounds' 1.68 -> 3.16, acidvoice's TB-303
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
  over Din Sync's 168 scenes and Adolf's 34; the optimum is flat within ±0.02 of the dial ends.
  As it ships, dB, before -> after: Din Sync long-term 2.53 -> 2.12 (66 scenes better by >0.3 dB, 18
  worse), plain notes 3.19 -> 2.74, accents 2.99 -> 3.01; Adolf's 2.38 -> 2.40, 3.61 -> 3.53, 2.73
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
  2.2-4 semitones over the recording; Adolf's A7 4-6.5 -> 1.5-4 (heard: lower, not yet as low
  as the real one). The median over Din Sync's accents at RESONANCE and ACCENT 75-100 % +163 ->
  +21 cents (an average that hides the full-RESONANCE notes). Din Sync's 400-note score 3.679 ->
  3.639. Long-term, dB: Din Sync 2.57 -> 2.53 (RESONANCE 75 %+ 2.77 -> 2.59), Adolf's 2.50 ->
  2.38 (3.63 -> 3.37), ADSR Sounds' 2.39 -> 2.40. Accents note by note: Din Sync 2.91 -> 2.99,
  Adolf's 2.86 -> 2.73, ADSR Sounds' 3.81 -> 3.61. The accent at CUT OFF 0, first 30 ms against
  the recording: Din Sync +0.3 -> +1.2 dB, Adolf's −1.7 -> −0.6. A/B 909-922. Check set: model 1
  bit-exact against `build/tb303-golden-2`; corners 0 failing of 226; `tb303plugintest`,
  `lemustest_tb303` pass; service checks 16 of 16; CPU unchanged (`tb303bench` 6.0-7.6 % of a core
  per playing workload). Golden renders `build/tb303-golden-11`.
- 2026-12-03, the deep dive (no sound change): every recording against model 2 and 0.2.8 with
  `tools/host/abscan.py`, 249 scenes (new A/B sets: Din Sync's 168 settings 696-863, Adolf's
  other takes 675-695, ADSR Sounds' 12 663-674). Model 2 is closer on all four TB-303s (Din Sync
  4.39 -> 2.44 dB, Adolf's 2.66 -> 1.67, ADSR Sounds' 6.10 -> 4.34, acidvoice.com's 5.14 -> 4.03);
  the RE-303, a brighter replica, 3.47 -> 3.66. Gaps ranked: every knob near half (plan 19), the
  accent sweep against ENV MOD (plan 20), the accent's first peak (17), the top octave on one unit.
  Not gaps: Adolf's top octaves (L6, L7 clip; his clean takes within ±1.7 dB at 4-10 kHz), his
  frame-by-frame distance (10.4 dB: his notes land 5-25 ms off the grid), ADSR's and acidvoice's
  above 16 kHz (band-limited recordings). Two refits tried and dropped. Golden renders
  `build/tb303-golden-10` (golden-8 predated the hiss commit's final value).
- 2026-12-03, the hiss a note carries: both measured units' notes hiss white, ~14 dB over their
  recordings' floor between notes (Adolf's), so it comes with the VCA; ours had none. The BA662's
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
  term 13.9 -> 12.7 dB. The A/B scan against the recordings (long-term spectrum): Adolf's 1.9 ->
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
  against Adolf's (CUT OFF 5 +5.5 semitones; heard in A/B 415). Golden renders
  `build/tb303-golden-5` (then golden-6, below); model 1 still bit-exact against golden-2. A/B: the acidvoice.com
  scenes rebuilt the same way (604-606 its TB-303's accent tests, 607-638 its RE-303), 0.2.8 in
  every set rendered through the released 0.2.8 plugin. About credits the recordings (`MachineInfo::credits`): Din Sync's
  set, and those contributed (Adolf's owner, acidvoice.com's TB-303 and RE-303).
- 2026-12-03, accuracy round, model 2 (`kModelVersion` 2; sessions saved before keep model 1, bit-
  exact against 0.2.8: `TB303_MODEL=1 tb303bench check build/tb303-golden-2`). FULL CUT OFF ships
  at the measured unit's own law (decided 2026-12-03; 1.37 kHz at the fitted TM3, 2.3 before). Then the
  accent: model 1's 2.5-4.3 dB shortfall was mostly the 2.3 kHz FULL CUT OFF (at the measured
  unit's law it matched Din Sync's at 50 and 100 %), the rest an S-shaped law against the dial on
  both units (25 % gives no accent, 75-80 % ~3 dB more). The same shape on every knob: each pot's
  track against its dial (`Calibration::cutoffDialLow` ...), fitted with the unit refitted around
  it. Din Sync's 400 notes: score 4.89 → 3.75; log-spectral distance 2.9 → 2.6 dB, early
  brightness 388 / 410 → 242 / 272 cents, late 184 / 174 → 84 / 94, level 0.8 → 0.4 dB,
  resonant peak 148 / 135 → 152 / 98 cents. Adolf's: CUT OFF with TM3 and FULL CUT OFF alone
  44 cents RMS (−165 to +262 per tick before); the accent within ~2 dB at every tick (2.5-3 dB
  short at 8 before). Per-model factory trims (TM3 2.5 ms in model 1, 2.65 in model 2) and FULL
  CUT OFF's law; `tb303render --model N`; `tb303bench` `TB303_MODEL=N`; plugin tests for the
  versions. CPU: three clamps a block, none measurable. A/B: 415-427 (Adolf's) and 592-596 (Din
  Sync's: ACCENT 25 and 75 %, RESONANCE 50 %, every knob at 25 and 50 %), each the real unit,
  0.2.8 and the next version. Tried and dropped on the way: one law for RESONANCE and ACCENT
  together (they want different ends).
- 2026-11-30, accuracy round: a fourth unit, Adolf's TB-303 (his recordings of the record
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
  9.3 V, DECAY 860k, two-segment pot laws): score 9.76 → 4.89; log-spectral distance 3.0 dB (the
  unit's retakes 2.4), resonant peak within ~140 cents, level within 0.8 dB. The hardware panel the only view (8fc14d8).
- 2026-10-07, accuracy round: every block against ngspice of the transcribed schematic and the BA662
  at transistor level (b7b58f0): accent at half ACCENT +4.1 dB (SPICE +4.1), note start 6.7 ms
  (7.0), the release ~6 → 13.8 ms (SPICE 14.1); gain ranks from the data sheets (7f46628); Q21's stage
  2.5 % less gain (f3a8015); the whole voice within 0.1-0.3 dB in level, 0.2-1.4 dB in harmonics
  (3f6f8a9). Service checks 16 of 16.
- 2026-10-07: the port into Lemus's shared host (6a5b11d).
