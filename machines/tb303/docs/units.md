# Units: SERVICE's UNIT row

TB-303s differ from one another more than the schematic says. Trimmed differently, with parts at
different ends of their tolerance, and some of them modded. The UNIT row in SERVICE picks which
one is on the bench:

- **Factory** - the unit Lemus plays: model 4's unit (`core/voice.h`, `unitCalibration`) at the
  service notes' trims (TM3 2.0 ms, 110 Hz) and FULL CUT OFF 2.3 kHz.
- **Factory v3, v2 and v1** - Factory as the released models 3, 2 and 1 had it: v1 as 0.2.8 and
  earlier shipped it (TM3 at a 2.5 ms ring), v2 as 0.3.0 and 0.3.1 did, v3 as 0.4.0 and 0.4.1 (CUT
  OFF dead over its first 18 %).
- **The measured units** - Adolf, AV-RE303 (acidvoice.com's RE-303), Din Sync and Kai Tracid, listed by name: real TB-303s (and one replica) whose owners recorded them, each one fitted to its own recordings (`core/units.h`), on model 3's circuit without the click a note starts
  with; each has the factory's BA662 turn-on (that click) on top.

AV (acidvoice.com's TB-303) was in the list in 0.4.0 and 0.4.1. It came out on 2026-12-23: it has three
recordings, all with RESONANCE and ACCENT full, and a refit on two of them didn't bring the third closer, so
most of what it plays is a guess. A session saved with it still loads with it, by its name; the arrows and
the list leave it for another unit, and don't go back.

Choosing one turns TM3, TM4, TM5 and FULL CUT OFF to where that unit has them, so they show on
their rows and can be turned from there. The parts SERVICE doesn't show come with the unit, and
with UNIT picked the scope's screen lists the ones that differ from Factory's. Factory puts the
factory's trims back.

A session keeps its unit. One saved with Factory by an older version loads with that version's
Factory row, so it sounds as it did, and a change to Factory's sound adds a row for the Factory it
replaces once it has been released (2026-12-15: the hidden model number became these rows). The
measured units play on the latest model: each is the closest fit we have of that unit, so a refit or a model change moves it.

## How a unit is fitted

Each unit is scored on its own A/B scenes (`private/tb303/reference/scenes/`): every scene is
rendered from its notes and knobs by `tb303render` with the unit's values, then measured the way
`tools/host/abscan.py` measures the A/B scenes (the long-term spectrum's distance from the
recording, and frame by frame). The score is the long-term distance plus 0.3 times the frame by
frame one, averaged over the scenes, plus 3 times the mean of how far any scene stands further from
its recording than at Factory (a unit may not buy most scenes with a few), and a coordinate descent
moves one value at a time
(`private/tb303/reference/units/tools/`: `unitscan.py` scores, `fit.py` fits, `try.py` tries one
change). `tb303render --unitfit N` renders a unit as the plugin plays it.

The values it moves, each held within its part's tolerance or its trimmer's travel:

- **TM3 and VR3** - the ring at cutoff centre, how high full CUT OFF reaches, and where CUT OFF's
  track starts and ends under the knob.
- **VR4** - where RESONANCE's track starts and ends under the knob, and VR4-B, its second gang in
  the accent sweep (50k, ±25 %).
- **R72** - the accent sweep's way into the cutoff.
- **IC15** - where the BA662's output saturates, which sets how soon loud accents flatten.
- **R119 and R120** - the accent's current into the VCA (with C36 and D27).
- **VR7 and VR2 on the turn** - where ACCENT's and ENV MOD's tracks start and end under the knob.
- **C13** - how fast the accent sweep charges.
- **Q21 and Q20** - the filter's output amp, its gain and tail current: how hard RESONANCE rings (since 2026-12-23).
- **The MEG's peak, VR6** - the envelope's top and DECAY's pot.
- **Pin 1 of the BA662** - how fast the VCA opens (below, "How notes open").

Two things are held rather than fitted:

- **The hiss** stays at model 3's 16 nV/sqrt(Hz). Every fit pushed it to the top of its range,
  which is the recordings' own noise floor, not the unit's.
- **RESONANCE's stop** stays at 97 % of its track on the units whose full-RESONANCE ring was
  measured cycle by cycle (Din Sync's, Adolf's). Left free, Din Sync's fit took it to the end of
  the track for the whistle at the top of the range, which made its plain notes ring 7 % longer
  than the recording's (model 3: within 1 %).

## The units

Distance from each unit's own recordings (dB, the long-term spectrum, the mean over its scenes), at
Factory and with the unit on the bench:

| Unit | Recordings | Scenes | Factory | Unit | Closer / further | What moved most |
|---|---|---|---|---|---|---|
| Din Sync | every knob at 0, 25, 50, 75 and 100 %, note by note, saw and square | 168 | 3.68 | 1.25 | 150 / 4 | TM3 2.94 ms, CUT OFF's track 21-93.5 % of the turn with FULL CUT OFF 1939 Hz, its pot's stop 3 % up the track, RESONANCE's 20-86 %, Q21's gain 385 and tail current 5 % up, C11 0.87 µF (its square a 46.6 % pulse at C2) |
| Adolf | the record set: bass lines, sweeps and accents at stated knobs | 34 | 3.69 | 1.71 | 26 / 1 | TM3 2.80 ms, its accent sweep slower, the MEG's peak higher, Q21's gain 363 |
| AV (not in the list) | three clips: CUT OFF 0, 60 and 100 %, RESONANCE and ACCENT full | 3 | 3.74 | 2.66 | 2 / 0 | its octave 25 cents wide, its accent sweep reaching higher, its loud accents flattening sooner, TM3 2.97 ms, R63 219k |
| Kai Tracid | every CUT OFF, RESONANCE, ACCENT and ENV MOD position 0-10, ACCENT's also at RESONANCE 0, VOLUME 5 and 10 (its CUT OFF range modded) | 58 | 6.32 | 0.77 | 58 / 0 | CUT OFF's track 0-93 % with R47 6.8k, loud accents flatten later, RESONANCE's track 8-91 %, its stop at 98 %, Q21's gain 342, ENV MOD's 15-93 % with R63 212k, TM3 2.35 ms (its owner's setting) |
| AV-RE303 | one pattern at 16 knob settings, saw and square | 32 | 2.71 | 0.77 | 29 / 0 | CUT OFF's and RESONANCE's tracks 13-93 and 9-84 %, ENV MOD's law its own, VR4-B 21 % under, C11 0.9 µF and C10 7 nF (its square a 45.8-49.6 % pulse over 55-147 Hz) |

(Each note at its recording's phase and timing, below, Factory as well; acidvoice.com's clips sit
too far from their timeline for that, and are scored at the render's own phases. Closer or further:
by more than 0.5 dB. On model 4, 2026-12-23, `unitcheck.py`.) Din Sync's worst are every knob 25 % with ENV MOD 50 %
(+1.1 dB) and every knob 100 % with RESONANCE 25 % (+0.8 dB), the square both times, the rest within
0.65 dB. A user's unit, fitted on half its clips (before the phases), brought the other half from
0.77 to 0.54 dB, so the parts it moves are the unit's, not the recordings'. On the A/B sets (scenes
1072-1111, through the plugin) the anomaly cells, where ours stands 10 dB over the recording, drop
from 3942 to 235 on Din Sync's and from 4349 to 1609 on Adolf's. The rest sit at note starts,
the same with and without a unit.

Adolf's row (2026-12-14) is scored on his scenes with each note held as long as his unit holds it
(his gates run 0.15-0.32 of a step past the 3-clock gate; the frames distance 10.3 → 4.5 dB). Its
TM3 and CUT OFF's law are no longer fitted: they are the ones his full-RESONANCE notes measure, the
resonant peak note by note (`private/tb303/reference/units/tools/respeak.py`: the loudest harmonic
in 300 Hz-5 kHz, tuned to the take and at its notes' phases). Fitted with the rest, they put the
peak 2-2.5 semitones over his at CUT OFF 8-10 (2.72 ms, full CUT OFF 1.57 kHz) for 0.035 dB of
long-term spectrum; held at 2.80 ms and 1.42 kHz, with the rest refitted around them, the peak
comes within ~90 cents at CUT OFF 0-10, and blind the two rows can't be told apart. Din Sync's
row puts its peak 1.5-2 semitones high at CUT OFF 100 % with ENV MOD 25-50 % as well; with its
measured trims that comes ~1 semitone closer and CUT OFF 50 % goes ~1 semitone further, so its
row stays (improvements.md, "ENV MOD at 25-50 % with CUT OFF high").

acidvoice.com's TM4 and TM5 (2026-12-14) are measured, not fitted: its clips play A#1 to A#2 as
1225 cents in all three (an octave 25 cents wide), so TM5 is 2.032 and TM4 -2.5 cents; both notes
then sit within 1.5 cents of its clips (they were 4 and 22 cents off). The score left them at the
factory's because the scenes are tuned per note before scoring, which hides an octave error.
Its C13, RESONANCE's stop, VR4-B, R72, TM3 and CUT OFF's law (2026-12-14) are refitted to the
resonance's frequency and prominence through each note of its CUT OFF 60 and 100 clips, at the
notes' own times with our onsets aligned to the clip's: the long-term spectrum had left its accent
sweeps at CUT OFF 100 topping out 3 semitones under the clip's and ringing 7-10 dB less proud. The
plain notes are taken in groups: those an accent's sweep still lifts (110, 220 and 330 ms after it)
apart from those it doesn't (the first three). C13 1.09 uF, VR4-B 44.3k, R72 90.3k, the MEG's peak
9.64 V, RESONANCE's wipers stopping at 98.55 % of the track (97.75 before), FULL CUT OFF 2.86 kHz,
and the clips' DECAY, which they don't state, 8.7 (from the plain notes' slide); TM3 2.91 ms, 0.12
semitone under the fit's, because by ear the first notes still sat a hair high. The first notes
within ~0.1 semitone of the clip's, the ones an accent lifts 0.15-0.3 under, the accents within
~0.5 from 20 ms on. Long-term spectrum 2.77 -> 2.62 dB. Left: at CUT OFF 60 the plain notes ring 3-5 dB prouder than the clip's, which RESONANCE's
stop can't take without costing the CUT OFF 100 accents as much.

Three first passes went wrong, each found by ear. The scan rounded the clip's notes to the 32nd
grid (they start 0.02 beats in, 9 ms), so our notes were read 9 ms further into their sweep than
the clip's; frames compared at the notes' times without aligning onsets (ours start 3-7 ms later)
misread the prominence by 2 dB; and one median over all plain notes let the base sit 0.3 semitones
high to make up for the accent's sweep letting go too soon on the notes after it.

The RE-303's CUT OFF and ENV MOD laws (2026-12-15) are refitted together, to the resonance note by
note (onsets aligned) in its six ENV MOD 0 saw clips, where at CUT OFF 31-80 % it sat 0.7-2.3
semitones off (now within 0.5), and to the long-term spectrum of all 16 saw clips: TM3 2.53 ms,
FULL CUT OFF 2.63 kHz, CUT OFF's track 13-93 % of the turn, ENV MOD's 23-86 % with 24 % of its track
at mid. The same check on a user's unit found nothing to change.

Kai Tracid's ENV MOD law (2026-12-16) comes from a second set: ENV MOD 0-10 at RESONANCE and ACCENT
10, ACCENT 0-10 at RESONANCE 0, VOLUME 5 and 10. The first had ENV MOD at 0 throughout, so the row
played the model's own law, and ENV MOD 6-9 came out 2.4-3.8 dB off. Only that law moved: its track
20-95 % of the turn (16-90 before), 18 % at mid (15). ENV MOD 0-10: 1.45 -> 0.74 dB; the other 36
clips as they were. The best score is flat around it (a track from 25 % scores 3 % better and puts
ENV MOD 3 0.45 dB further off; this one puts no clip more than 0.13 further). ENV MOD 7 and 9 pull
opposite ways (1.65 and 1.98 dB), each by 2 % of the turn, about how closely a knob is set by hand.
The ACCENT sweep at RESONANCE 0 lands on the law fitted at RESONANCE 10: ACCENT 7, 8, 9 and 10 come
closest at 7.0, 8.2, 9.0 and 9.6 up. Five of the new clips (ENV MOD 8-10, ACCENT 9 and 10 at RESONANCE 0)
have their accents' peaks cut flat at the same level, -0.5 to -0.7 dBFS, which looks like the
recording's input and not the unit, so the BA662's limit is not refitted to them.

Kai Tracid's CUT OFF law (2026-12-17) comes from a third set: CUT OFF 0-10 at RESONANCE and ACCENT
10, ENV MOD 0. The row had model 2's track, starting 18 % into the turn, so CUT OFF 0 and 1 played
the same and 1.2-1.6 semitones high. Its pot measured note by note (the resonant peak of each plain
note): the track from the start of the turn to 93 %, its two segments meeting at 78 % and bent half
way to the A law's curve, and R47 6.8k (10k printed: the mod that takes its range lower), with TM3
2.42 ms and FULL CUT OFF 2.43 kHz refitted. Each dial position plays within 0.07 of the turn of
where the unit's does. 0 first played 0.07 lower, 1.4 semitones under the unit's peak, and was heard
so (2026-12-18): the unit's peak moves only a semitone from 0 to 1 (254 to 265 Hz on the plain notes),
less than its track's slope there allows. So at its stop the pot sits 7.8 % up its track, and the first
tenth of the turn runs from there to where the track is at 1 (`cutoffStopTrack`, `cutoffDialStart`
0.1). 0 now plays the unit's peak to the cent; 1-10 render bit for bit as before. The CUT OFF set: 2.47 -> 1.20 dB; the 47 earlier
clips as they were (0.51). Those were set at CUT OFF 0.063, where the old law put the resonance
recorded at the dial's 2; they are now set at 2, as the knob stood. At Factory they score further off
than before (6.32 dB, 4.26 at 0.063): Factory now opens from 0 (model 4, `model.md`, "CUT OFF from
the start"), and the unit's mod takes the bottom of its range far under a stock unit's.

KT's ENV MOD law was fitted again on model 4's MEG (2026-12-18), after a listen to ENV MOD 8 found
the plain notes darker than the unit's and the accent right. On the old MEG, which peaked alike on
every note, no law fitted both: one that brought the plain notes in put the accents 0.3-1.1 semitones
high at 5-9. The circuit's MEG peaks higher in a run of notes than on an accent or a note after a
gap, as the unit does. Fitted to the plain notes' and the accent's resonant peaks together over
ENV MOD 0-10: the track 17-93 % of the turn, 18 % at mid, its two segments meeting 56 % of the way
round (`envModKnee`). Plain notes 80 -> 61 cents from the unit's (mean abs), the accent 78 -> 46.
What's left swings from one position to the next (ENV MOD 6 -60 cents, 7 +81, 8 +9), as a knob
set by hand does.

At ENV MOD 10, the knob's end stop, the plain notes still played 84 cents under the unit's: at the end
of its track the law has no say, and R63 220k (ENV MOD's wiper into the summing node) ran out of depth
before the unit did. R63 is a 5 % part, and 1 % of it moves the peak at full ENV MOD about 40 cents.
KT has R63 216k (2026-12-19), with the law fitted again and the end stops counted three times, as the
only marks a hand sets exactly: ENV MOD 10 -84 -> -5 cents, 7 +81 -> -1, 9 -54 -> -5; the plain notes
61 -> 36 cents (mean abs), the accent 46 -> 44. Its 47 earlier clips 0.485 -> 0.483 dB, the CUT OFF set
0.963 -> 0.952.
Those, and RESONANCE's stop at 98 % (below), were fitted on the ENV MOD sweep and put the CUT OFF sweep
30-50 cents sharp (CUT OFF 0 and 10 both +53), though the unit's own clips at the same knobs from the two
days agree within 1 Hz. Refitted on both sweeps together (2026-12-19): TM3 2.418 -> 2.491 ms, R63 214k,
VR4-B 42.8k, ENV MOD from 14.75 % of the turn with its knee at 61.6 %. The ENV MOD sweep's plain notes
35.8 -> 28.5 cents (mean abs; ENV MOD 0 +37 -> +6, 10 +9 -> -3), the accent 36.6 -> 37.6; the CUT OFF
marks 62.6 -> 44.1 (0 +65 -> -5, 10 +53 -> +4). CUT OFF 3-5 stay 105-174 cents under: on ours, knobs at
3.16, 4.25 and 5.36 match them, and the unit's own step from 5 to 6 is half its neighbours', so they follow
where its knob sat. Its 47 earlier clips 0.536 -> 0.479 dB, the CUT OFF set 0.881 -> 0.852.

KT's resonance climbs with the cutoff faster than the model's. At RESONANCE 10 with ENV MOD 0 its plain
notes' peak stands as far over the octave below it as ours up to CUT OFF 3 (within 0.5 dB), then pulls
ahead: 1-1.7 dB at 5-7, 3.7-4.5 at 9-10, and ENV MOD 9 and 10 rang more on a listen. No single part gives
the shape: Q21's beta lowers the resonance alike everywhere, Q20's tail current moves the level and the
47 clips go 0.48 -> 0.60 dB, R62's drive and the loss at the top of the range barely tilt it. RESONANCE's
stop 96 -> 98 % (2026-12-19) splits it: ENV MOD 7-10 within ~1 dB (were 1-2.6 dB short), the low
cutoffs ~1 dB hotter; the CUT OFF set 0.952 -> 0.881 dB, the 47 clips 0.483 -> 0.500, the accents' peaks
44 -> 37 cents.

That unit's TM3 and FULL CUT OFF are its owner's own (2026-12-25): 2.35 ms and 2300 Hz, set by ear against
the unit, where the fit had 2.49 ms and 2429 Hz (0.55 dB over the 58 clips, 0.77 now). The owner heard the row too
dark, and at CUT OFF 3-5 the recordings agree: the resonant peak at CUT OFF 0-10, cents from the unit's,
-20, -8, +10, -97, -92, -165, +25, +68, -12, +22, +13 before and +19, +14, +50, -3, -24, -64, +112, +133, +12, +15, -1
now. So 3-5 were not only where the knob sat, as read on 2026-12-19. The cost is everywhere the two trims
lift with them: CUT OFF 6 and 7, and the clips at CUT OFF 2 (the first set 8 -> 44 cents, the ENV MOD sweep 13 -> 61, mean abs).
Reshaping CUT OFF's law instead (knee, shape, ends, TM3 and FULL CUT OFF free, 180 tries on the CUT OFF set alone)
put 6-10 within 7 cents and left 3-5 at -59, -68 and -155: two segments can't rise as the unit does
from 2 to 3 and then nearly stop from 5 to 6.

On model 4's MEG the other units' MEG peaks went up 0.1-0.3 V (the faster fall now solved), with
ENV MOD's start and Adolf's DECAY pot moving a little; each scores as close as before or closer
(improvements.md, 2026-12-18).

### What the score can't see

At a low CUT OFF the loudest thing above 700 Hz in a scene is the click a note starts with, in its
first frame. The VCO runs free, so where its cycle falls when the VCA opens is chance, and the
click swings 10-20 dB from note to note on the real unit (Din Sync's CUT OFF 0 notes: -24 to -6 dB
above 700 Hz); ours lands in the same range, but not on the same notes. In a scene of two notes
that one frame decides the upper bands' long-term level, and an unweighted fit bends the filter
to chase it: that was most of Din Sync's further scenes before the penalty. Leaving each note's
first 25 ms out of the long-term spectrum hides the click and the accent's sweep with it (a fit
that way took Din Sync's accents at ACCENT 50-75 % 6-15 dB too bright at 1-4 kHz in their first
moments), so the score keeps them and the penalty holds the scenes the click dominates.

The same chance sets a two-note scene's score: the plugin and `tb303render` start their VCOs at
different points, and on Din Sync's accented scenes their long-term distances differ by up to
1.6 dB, while without the notes' first 25 ms they agree within 0.15 dB.

### Each note at its recording's phase

So the fit compares like with like, each recorded note's phase is read off the recording and the
render plays the note there: a note's `phase` in a `tb303render` spec sets where the VCO's cycle
stands shortly before it (`Voice::setVcoPhase`, which the plugin never calls), and its `shift`
moves it by a few ms. `private/tb303/reference/units/tools/phases.py` renders a unit's scenes at
32 phases. Each note's timing is the recording's onset against ours, and its phase the one whose
first 25 ms best match the recording's waveform. A second pass at 1/128 of a cycle matches the
waveform's slope, which pins the saw's resets. The phase is plain to see: the best matches
correlate 0.86-0.99 (median, per unit), the worst phase -0.6. The recordings sit 1-3 ms after the
renders' timeline, within about ±0.5 ms from note to note. Left free, the timing bends to fit the
waveform (Din Sync's accented notes wanted 6 ms), so it is held to the onsets within 0.5 ms. Ours
opens an accented note's VCA early (improvements.md), so an accented note's onset is taken from
its clip's plain notes.

With the phases matched the frame by frame distance halves on a user's unit (5.8 → 2.5 dB) and
drops on the RE-303's (7.2 → 5.6). Two faults show that a random phase had hidden:
- **The click is weak.** At the recording's phase, Din Sync's plain notes at a low CUT OFF come out
  2-8 dB weak at 0.5-1 kHz: ours opens the VCA more softly. The render's own phases happened to
  land on louder clicks. Model 3 adds the click at the onset itself (the VCA chip's turn-on,
  docs/model.md).
- **Accents start early.** Accented notes open the VCA early (improvements.md).

Refitted with the phases, Adolf's, a user's and the RE-303's units come closer both at the
recordings' phases and at the render's own. Din Sync's moved its accent parts to stand in for the
two faults: 0.05 dB closer at the recordings' phases, but 0.17 dB further at the render's own, 30
accented scenes by over 0.5 dB. It was not kept. Pin 1 is held where it was: the fits pushed it
20 mV lower, for the click, which lets more of the accent through early.

**How notes open.** Measured as an envelope, note by note at each recording's phase (each 0.5 ms
window's gain against the same point of the wave later in the note), Din Sync's, Adolf's and the
RE-303's VCAs open over ~5 ms, as the schematic does: Q31 starts each note saturated, with C42 just
emptied. Their rows' pin 1 (0.11-0.135 V low) opens ours at once. At the Factory's -0.08 V the
note starts measure closer, but in a blind listen plain notes sound the same and Din Sync's
accented note sounds closer with the rows' value, so the rows keep it (improvements.md, 23).

Adolf's loud accents flatten at 0.7 V, measured on them. Left free, the fit took that to 0.5 V with
20 % less accent current, 0.13 dB closer, which goes past both parts' tolerance.

## What a unit can't tell

- **A unit is only fitted where it was recorded.** acidvoice.com's TB-303 has three clips, so
  most of its values are model 3's.
- **The recording chain is in the fit.** A chain's level and tone end up in the unit's trims and
  parts as far as they can reach.
- **Knob positions come from the owners.** The RE-303's were read off drawings, good to about half
  a tick.
