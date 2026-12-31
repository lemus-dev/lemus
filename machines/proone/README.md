# Sequential Circuits Pro-One

This is the Sequential Circuits Pro-One, as machine `proone` in Lemus and as its own plugin,
**se-mono-p1**. We're not affiliated with Sequential.

We model the Pro-One (Model 100, 1981) at Rev 1.2, the revision the technical manual TM100A draws,
with the CPU board SD121 rev B and the voice board SD112 rev D. We copied the voice board block by
block from the schematics (`docs/circuit/`), and the model solves each block from its circuit
equations at four times the host's rate. The Curtis chips (the CEM3340 oscillators, the CEM3320
filter and the CEM3310 envelopes) follow their data sheets rather than a transistor-level
circuit (`docs/model.md`). We set the trims with TM100A's own calibration steps, run on the model.

## ROMs

It doesn't need one. The real program sits in mask ROM inside the Intel 8021 (SCI part 1-039), so
the machine runs our own firmware in its place. We wrote it to what the technical manual and the
owner's manual say the unit does (`docs/firmware.md`), and it works the board through the same
ports the real chip does.

## Artwork

We can't ship Sequential's logos, so the badge on the deck and the names on the rear stay blank
unless you add your own artwork. Each of the three places takes its own SVG or PNG, named after the
plugin and the place and put anywhere in the ROM folder (`se-mono-p1-name.png`, say).
`artwork/proone/name.png` and `artwork/proone.zip` work too, and they win over the plain name.

| Place | What goes there | Box |
|---|---|---|
| `name` | the Pro-One badge on the deck | 116.5 x 26.1 mm |
| `rear_maker` | SEQUENTIAL CIRCUITS INC, printed on the rear | 224.0 x 14.2 mm |
| `rear_name` | Pro-One, printed on the rear | 212.5 x 30.0 mm |

Draw each file as you want it to look. We fit what it draws into its box, centred and with its
proportions kept, so a page's margins or a PNG's transparent border don't count, and the panel shows
through anything transparent. A PNG at 6.8 px/mm stays sharp in the largest window. Artwork on the
bar opens the folder, and its Rescan picks up a change without a restart.

## Use

MIDI notes C2-C5 play the 37 keys (C0-C3 on the unit's keyboard), and notes outside that fold in by
octaves. They go through the firmware just as the keys do, so NORMAL (low-note priority, single
trigger), RETRIG, the arpeggiator and the sequencer all behave as on the unit. That also means each
note sounds 5-10 ms after it comes in, as a key does after the firmware's key scan, so the plugin
reports the 7.5 ms average as latency and the host puts the notes back on the grid. Pitch bend
moves the PITCH wheel and CC 1 the MOD wheel.

Route a side-chain into the plugin and it plays into AUDIO IN, as a cable in the rear's jack would.
It takes the noise's place in the mixer, and its gate clocks the sequencer and arpeggiator.

SYNC on the bar (off by default) is the DAW's clock as a cable in GATE/CLK IN. The sequencer and
arpeggiator take a step per 1/16, 1/8, 1/4, 1/32, 1/16T or 1/8T while the DAW plays (the list a click
on SYNC opens), and with REPEAT/EXT on it gates the envelopes. The LFO no longer clocks them, as with
any plug in that jack, and while the DAW is stopped nothing does. As on a real one,
the sequence goes on from the step it stopped at, and the first time it starts with its second note.

The list's last line is PATTERN (in the app it has OFF and PATTERN): MIDI note 24 (C1) plays SEQ 1 and 25 plays SEQ 2, from the
first step, for as long as it's held, at the DAW's tempo whether it plays or not (at the LFO's in the app). The plugin turns the
bank switch and gives GATE/CLK IN its clock (`core/patternplayer.h`), with no more latency than a key has. A step is a 16th; the
Sync Clock parameter sets another. A note under a held one takes over at the end of the sequence playing, and one that starts just
as that ends goes straight on. The other notes are silent, and none presses a key: to play or record from a MIDI keyboard, set SYNC
to OFF. The bank switch and RECORD on the panel do nothing meanwhile; the wheels and everything else work as always.

## Status

Beta, 0.1.0 (2026-12-12). It passes all 26 of TM100A's service checks, its filter and noise preamp agree with
ngspice, and its firmware does everything the two manuals say the unit does. The gaps we know about
are under "Known differences" below, and `docs/improvements.md` has the full list and the plan.

- **TM100A's service checks** run in `tools/service/check.py`, taken from the manual's functional
  tests (section 1) and its calibration (section 5). OSC A tunes to 440.01 Hz, and three octaves of
  keys span 3600.0 cents at OCTAVE 1 and at OCTAVE 3. FREQUENCY reaches the octave between 7 and 8
  as the manual says, and PULSE WIDTH crosses 50 % between 5 and 6. The filter starts to oscillate
  between RESONANCE 5 and 6, goes past hearing from CUTOFF 7.2 (the manual says about 7) and tracks
  0.98 octave per octave at KEYBOARD AMOUNT 8. The LFO runs from 0.10 to 33.5 Hz, the PITCH wheel
  bends 8 semitones each way and GLIDE 10 takes 11.7 s over three octaves, where the manual asks
  for at least 3. The envelopes at 6 take 0.54 s to attack, 0.71 s to decay and 1.27 s to
  release, against the manual's "about 1 s".
- **The circuits against ngspice** (`tools/spice/suite.py`): the filter's response comes out within
  0.08 dB, its resonance onset within 0.2 % and its oscillation within 1.1 cents, and the noise
  preamp within 0.02 dB.
- **The firmware** passes all 31 of `proonefwcheck`'s checks of what the manuals state. Where they
  say nothing (the arpeggiator's gate length, its first step, UP/DOWN's ends, when a transposition
  lands),
  what we chose matches a restored unit's arpeggiator and sequencer takes step by step.
- **Against real units** we only have free recordings, since there's no unit here
  (`docs/improvements.md`, "Reference data"). The main one is a restored unit taken through every
  section dry. Against it, the oscillators' FREQUENCY range (1488 cents, ours 1500), the saw's and
  the pulse's harmonics, the CUTOFF's 7.4-octave span at full RESONANCE, GLIDE's steady rate in
  pitch and the amplifier's decay all agree, and we set the LFO's range from it. We also built 29 A/B scenes from
  its takes for listening.
- **Some things are still our best guess**, because nothing we have shows them - the noise's level
  and spectrum, the PITCH wheel's range (the manual only asks for at least a fourth), the
  triangle's level and AUDIO IN's level.
- **CPU.** We measure on one thread of an M5 Max (`proonebench`). A held note takes about 2 % of a
  core at 48 kHz and a resonant bass line about 4.5 %. The heaviest workload, at 44.1 kHz, has all
  of OSC B's waves, the noise and the arpeggiator going at RESONANCE 9 with the LFO on the filter,
  and it takes about 5.6 % of a core, with its slowest 64-sample block at about 18 % of its
  duration. Left alone, it goes to sleep and costs almost nothing.

### Known differences

- **Self-oscillation at full RESONANCE** comes out cleaner than on the restored unit, whose third
  harmonic sits 20 dB under the fundamental where ours sits 45 dB under. The drawn circuit can't
  make that much, though, and two other units are as clean as ours nearer the onset, so we think
  it's that recording's preamp.
- **The self-oscillation's lowest note** is 32 Hz here, where the restored unit bottoms out at
  45 Hz. That's within the parts' spread, so we kept the printed values.
- **The open filter's top end** comes out 2-3 dB under the restored unit's at 10-16 kHz, though we
  don't know that recording chain's own top end.
- **The CUTOFF knob's middle** sits 0.4-1 octave higher than the restored unit's, with the ends
  matching. The video's knobs are hard to read, so the taper stays as drawn until a clearer
  recording settles it.
- **The filter's overdrive** follows the CEM3320's data sheet, and we haven't checked it against a
  recording with all three MIX knobs up.

### Not emulated

- On the rear, AUDIO OUT is the plugin's output, AUDIO IN its side-chain and GATE/CLK IN its SYNC, but
  FILTER CV IN, CV IN, CV OUT and GATE OUT are drawn and not wired.
- The digital interface that TM100A's section 5-4 describes.
- The power rails are ideal, so there's no ripple or hum, and the unit doesn't warm up from cold.

## Keys

`?` shows them. A W S E D F T G Y H U J K O L P ; ' play from C (C4 is the unit's C2 at octave 0),
and Z and X move the octave. Knobs drag up and down. A switch moves a position per click above or
below (left or right of) its lever, OCTAVE steps clockwise per click (shift- or right-click goes
back), and the PITCH wheel springs back. REAR shows the jacks and POWER. The DAW's side-chain is
the cable in AUDIO IN: it goes in once sound comes in on the side-chain, and comes out when the DAW
turns the side-chain off.

## Docs

- `docs/research.md`: sources, revisions, chips, firmware, references, open questions.
- `docs/sources.md`: every file used, with URL and SHA1 (the files are in the private folder).
- `docs/circuit/`: the schematics transcribed, block by block.
- `docs/firmware.md`: the firmware's behaviour, documented and chosen.
- `docs/model.md`: what the model does block by block, every constant and what was fitted.
- `docs/panel.json`, `docs/panel.md`: the panel as measured.
- `docs/improvements.md`: what we know is wrong, the plan, and every round's numbers.

## Building and tools

    cmake -S . -B build/proone -DLEMUS_MACHINES=proone
    cmake --build build/proone -j --target plugin_proone_All prooneplugintest proonerender proonebench proonecorners proonefwcheck proonevcfcheck proonecircuitrun

- **`prooneplugintest`** runs the processor headless and checks pitch, the level, sleep (exact
  zeros once idle), state, AUDIO IN and the editor's controls. `--panel --snapshot DIR` saves the
  panel, the rear with and without the DAW's cable, and the tooltips and key list.
- **`proonebench`** runs the workloads every round measures. `time [N]` gives the share of a core,
  the worst block and the time asleep, `golden DIR` writes the renders and `check DIR` gives the
  largest difference from them.
- **`proonecorners`** renders 309 cases of the controls' extremes at 44.1 and 48 kHz, and fails on
  any solve that didn't converge, on noise where nothing makes it, or on output out of bounds.
- **`proonerender`** plays the boards' model to a WAV from a script of keys, settings and wheel
  moves, and `--probe` writes the board's signals. `tools/service/check.py` runs the service
  checks through it.
- **`proonefwcheck`** drives the firmware's ports by script and checks every behaviour the manuals
  state.
- **`proonevcfcheck`** checks the CEM3320 model alone: its cutoff law, response and resonance onset.
- **`proonecircuitrun`** runs the model's blocks alone, and `tools/spice/suite.py` holds them
  against ngspice.
