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

| Unit | Recordings | Scenes | Factory | Unit | What moved most |
|---|---|---|---|---|---|
| Unit | Recordings | Scenes | Factory | Unit | Closer / further | What moved most |
|---|---|---|---|---|---|---|
| Din Sync's | every knob at 0, 25, 50, 75 and 100 %, note by note, saw and square | 168 | 4.00 | 1.75 | 142 / 6 | TM3 2.88 ms, CUT OFF's track 22-96 % of the turn, RESONANCE's 20-86 % |
| Adolf's (#275000) | the record set: bass lines, sweeps and accents at stated knobs | 34 | 3.81 | 1.75 | 26 / 1 | TM3 2.72 ms, its accent sweep slower, the MEG's peak higher |
| acidvoice.com's | three clips: CUT OFF 0, 60 and 100 %, RESONANCE and ACCENT full | 3 | 3.70 | 2.63 | 3 / 0 | its loud accents flatten sooner, its accent sweep slower |
| A user's | every RESONANCE and ACCENT position 0-10 (its CUT OFF range modded) | 23 | 4.30 | 0.46 | 23 / 0 | loud accents flatten later, RESONANCE's track 9-87 % |
| acidvoice.com's RE-303 | one pattern at 16 knob settings, saw and square | 32 | 2.68 | 1.11 | 30 / 0 | CUT OFF's and RESONANCE's tracks 12-96 and 12-86 %, VR4-B 21 % under |

(Closer or further: by more than 0.5 dB.) Din Sync's worst is every knob 75 % with ENV MOD 100 %
(+1.4 dB: its whistle at 2.5-6 kHz under the recording's), the rest within 0.9 dB; #275000's is A3
at 120 BPM (+0.7). A user's unit, fitted on half its clips, brings the other half from 0.77 to
0.54 dB (all of them: 0.48), so the parts it moves are the unit's, not the recordings'. On the A/B
sets (scenes 1072-1111) the anomaly cells, where ours stands 10 dB over the recording, drop from
3942 to 235 on Din Sync's and from 4349 to 1586 on #275000's. The rest sit at note starts, the
same with and without a unit.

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
1.6 dB, while without the notes' first 25 ms they agree within 0.15 dB. A scene's figure there is
good to about ±1.5 dB; the mean over 168 scenes is much steadier. Rendering each scene at several
VCO phases and scoring the mean would take the chance out of the fit.

Adolf's loud accents flatten at 0.7 V, measured on them. Left free, the fit took that to 0.5 V with
20 % less accent current, 0.13 dB closer, which goes past both parts' tolerance.

## What a unit can't tell

- **A unit is only fitted where it was recorded.** acidvoice.com's TB-303 has three clips, so
  most of its values are model 3's.
- **The recording chain is in the fit.** A chain's level and tone end up in the unit's trims and
  parts as far as they can reach.
- **Knob positions come from the owners.** The RE-303's were read off drawings, good to about half
  a tick.
