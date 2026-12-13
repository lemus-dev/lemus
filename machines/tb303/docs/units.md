# Units: SERVICE's UNIT row

TB-303s differ from one another more than the schematic says. Trimmed differently, with parts at
different ends of their tolerance, and some of them modded. The UNIT row in SERVICE picks which
one is on the bench:

- **Factory** - the unit Lemus plays: model 3's unit (`core/voice.h`, `unitCalibration`) at the
  service notes' trims (TM3 2.0 ms, 110 Hz) and FULL CUT OFF 2.3 kHz.
- **The measured units** - real TB-303s (and one replica) whose owners recorded them, each one
  fitted to its own recordings (`core/units.h`).

Choosing one turns TM3, TM4, TM5 and FULL CUT OFF to where that unit has them, so they show on
their rows and can be turned from there. The parts SERVICE doesn't show come with the unit. Factory
puts the factory's trims back. A session keeps its unit, and a change to a fitted unit's parts
goes in a new model version, as any change to the sound does.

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
- **The MEG's peak, VR6** - the envelope's top and DECAY's pot.
- **Pin 1 of the BA662** - how fast the VCA opens.

Two things are held rather than fitted:

- **The hiss** stays at model 3's 16 nV/sqrt(Hz). Every fit pushed it to the top of its range,
  which is the recordings' own noise floor, not the unit's.
- **RESONANCE's stop** stays at 97 % of its track on the units whose full-RESONANCE ring was
  measured cycle by cycle (Din Sync's, #275000). Left free, Din Sync's fit took it to the end of
  the track for the whistle at the top of the range, which made its plain notes ring 7 % longer
  than the recording's (model 3: within 1 %).

## The units

Distance from each unit's own recordings (dB, the long-term spectrum, the mean over its scenes), at
Factory and with the unit on the bench:

| Unit | Recordings | Scenes | Factory | Unit | Closer / further | What moved most |
|---|---|---|---|---|---|---|
| Din Sync's | every knob at 0, 25, 50, 75 and 100 %, note by note, saw and square | 168 | 3.75 | 1.63 | 135 / 6 | TM3 2.88 ms, CUT OFF's track 22-96 % of the turn, RESONANCE's 20-86 % |
| Adolf's (#275000) | the record set: bass lines, sweeps and accents at stated knobs | 34 | 3.84 | 1.61 | 30 / 0 | TM3 2.72 ms, its accent sweep slower, the MEG's peak higher |
| acidvoice.com's | three clips: CUT OFF 0, 60 and 100 %, RESONANCE and ACCENT full | 3 | 3.70 | 2.63 | 3 / 0 | its loud accents flatten sooner, its accent sweep slower |
| A user's | every RESONANCE and ACCENT position 0-10 (its CUT OFF range modded) | 23 | 4.20 | 0.43 | 23 / 0 | loud accents flatten later, RESONANCE's track from 8 %, its stop at 96 % |
| acidvoice.com's RE-303 | one pattern at 16 knob settings, saw and square | 32 | 2.72 | 1.11 | 28 / 0 | CUT OFF's and RESONANCE's tracks 12-96 and 9-84 %, VR4-B 21 % under |

(Each note at its recording's phase and timing, below, Factory as well; acidvoice.com's clips sit
too far from their timeline for that, and are scored at the render's own phases. Closer or further:
by more than 0.5 dB.) Din Sync's worst are ACCENT 75 % at CUT OFF 0 (+1.6 dB) and every knob 75 %
with ENV MOD 100 % (+1.4 dB: its whistle at 2.5-6 kHz under the recording's), the rest within
0.9 dB. A user's unit, fitted on half its clips (before the phases), brought the other half from
0.77 to 0.54 dB, so the parts it moves are the unit's, not the recordings'. On the A/B sets (scenes
1072-1111, through the plugin) the anomaly cells, where ours stands 10 dB over the recording, drop
from 3942 to 235 on Din Sync's and from 4349 to 1609 on #275000's. The rest sit at note starts,
the same with and without a unit.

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
  land on louder clicks.
- **Accents start early.** Accented notes open the VCA early (improvements.md).

Refitted with the phases, #275000's, a user's and the RE-303's units come closer both at the
recordings' phases and at the render's own. Din Sync's moved its accent parts to stand in for the
two faults: 0.05 dB closer at the recordings' phases, but 0.17 dB further at the render's own, 30
accented scenes by over 0.5 dB. It was not kept. Pin 1 is held where it was: the fits pushed it
20 mV lower, for the click, which lets more of the accent through early.

Adolf's loud accents flatten at 0.7 V, measured on them. Left free, the fit took that to 0.5 V with
20 % less accent current, 0.13 dB closer, which goes past both parts' tolerance.

## What a unit can't tell

- **A unit is only fitted where it was recorded.** acidvoice.com's TB-303 has three clips, so
  most of its values are model 3's.
- **The recording chain is in the fit.** A chain's level and tone end up in the unit's trims and
  parts as far as they can reach.
- **Knob positions come from the owners.** The RE-303's were read off drawings, good to about half
  a tick.
