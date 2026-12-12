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
frame one, averaged over the scenes, and a coordinate descent moves one value at a time
(`private/tb303/reference/units/tools/`: `unitscan.py` scores, `fit.py` fits, `try.py` tries one
change). `tb303render --unitfit N` renders a unit as the plugin plays it.

The values it moves, each held within its part's tolerance or its trimmer's travel:

- **TM3 and VR3** - the ring at cutoff centre and how high full CUT OFF reaches.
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
| Din Sync's | every knob at 0, 25, 50, 75 and 100 %, note by note, saw and square | 168 | 4.00 | 1.97 | ACCENT's track 8-90 % of the turn, ENV MOD's 13-89 %, TM3 2.79 ms |
| Adolf's (#275000) | the record set: bass lines, sweeps and accents at stated knobs | 34 | 3.81 | 1.76 | TM3 2.72 ms, its accent sweep slower, the MEG's peak higher |
| acidvoice.com's | three clips: CUT OFF 0, 60 and 100 %, RESONANCE and ACCENT full | 3 | 3.70 | 2.63 | its loud accents flatten sooner, its accent sweep slower |
| A user's | every RESONANCE and ACCENT position 0-10 (its CUT OFF range modded) | 23 | 4.30 | 0.77 | loud accents flatten later, 14 % less accent current |
| acidvoice.com's RE-303 | one pattern at 16 knob settings, saw and square | 32 | 2.68 | 1.53 | ACCENT's and ENV MOD's tracks end sooner, DECAY's pot short |

Din Sync's unit brings 133 of its 168 scenes closer and takes 10 further (by up to 1.5 dB), a
user's all 23 closer, and the RE-303's 20 of 32 closer and 2 further. On the A/B sets (scenes
1072-1111) the anomaly cells, where ours stands 10 dB over the recording, drop from 3942 to 243 on
Din Sync's and from 4349 to 1440 on #275000's. The rest sit at note starts, the same with and
without a unit.

Adolf's loud accents flatten at 0.7 V, measured on them. Left free, the fit took that to 0.5 V with
20 % less accent current, 0.13 dB closer, which goes past both parts' tolerance.

## What a unit can't tell

- **A unit is only fitted where it was recorded.** acidvoice.com's TB-303 has three clips, so
  most of its values are model 3's.
- **The recording chain is in the fit.** A chain's level and tone end up in the unit's trims and
  parts as far as they can reach.
- **Knob positions come from the owners.** The RE-303's were read off drawings, good to about half
  a tick.
