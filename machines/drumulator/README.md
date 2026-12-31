# E-mu Drumulator (em-drums-d)

An emulation of the E-mu Drumulator (1983), with E-mu's MIDI IN board and its operating system 3.00.
Not affiliated with E-mu Systems.

The real operating system runs on a Z-80 (MAME's core) and drives our model of the board, built from
the service manual's schematics (`docs/circuit.md`). E-mu's microcoded sound generator reads the
twelve 8-bit sounds from the sound ROMs at 20,833 Hz, and one DAC shares them out to eight
sample/holds. After those come the filters (five-pole ones on four channels, and an SSM2044 with its
own sweep on each of the two tom channels) and the mixer.

## Status

We think it's really close. It passes the service manual's checks, and on recordings of two real
units each sound's hits are very close to ours. The gaps we know about are under "Known differences"
below, and `docs/improvements.md` has the details.

- **The service manual's checks** run in `tools/service/check.py` and all pass, from the power-up
  and the button table to the metronome and the toms' 1.2 kHz trim.
- **The fixed filters** match ngspice running the same circuit within 0.0001 dB
  (`tools/spice/suite.py`). The SSM2044 has no SPICE model, so the toms' filters aren't in that
  check.
- **Against real units** we only have free recordings, since there's no unit here. On two units
  recorded dry, ours accounts for all but 1-4 % of each hit's energy (one unit's low tom leaves
  8.6 %), and the octave bands sit within 1 dB up to 4 kHz. There are 14 A/B scenes for listening.
- **CPU.** We measure at 48 kHz on an M5 Max (`drumulatorbench`), on one thread. A kit playing takes
  about 2.2 % of a core, all nine outputs on 3.6 %, and the Z-80 on its own with the hiss 1 %.

### Known differences

- **The level steps** come from one unit's LEVEL sweep, 2.31 dB a step, because nobody has dumped the
  PROM that holds them (9H). Every level we could hear in recordings sits within 0.4 dB of that.
- **The hats and the ride** match real ones band by band within 1.5 dB, but we couldn't compare
  their waveforms, because every recording of them we have went through a lossy encode.
- **The toms' filters** trim the way the service manual says, but parts of our SSM2044 (its fourth
  pole, how hard its input can be driven and its gain) are our choice, since no recording we have
  pins them down.
- **The sound generator's microcode** comes from the service manual's description, because its PROM
  (8D) hasn't been dumped.
- **The hiss** comes from the parts' data sheets, not from a real unit, because in every recording
  we have the noise of the gear it went through is louder than the Drumulator's. Ours is about
  -107 dBFS at the default MIX VOLUME.
- **The output level** is Lemus's standard: the kit's loudest sound peaks around -6 dBFS at the
  default MIX VOLUME. A project saved before 0.1.4 keeps its old level, 8.9 dB lower.
- **The panel's size** rests on a guess. We couldn't find a published dimension, so we took the keys
  as 0.9 in apart, and everything on the panel scales with that.

### Not emulated

- The cassette interface, CLK/CASS OUT, the external computer interface and the pad programmer.
- Hum, and the noise from the digital board.
- The DAC's settling and the crosstalk between its eight channels.
- Part tolerances, so every Drumulator here is the same unit (apart from the toms' trimmers, which
  you can turn in SERVICE).

## ROMs

We can't include ROMs because E-mu still owns the copyright, so you'll need your own dumps. The
plugin finds each one by its SHA1 anywhere in the ROM folder.

| Name | Size | SHA1 | CRC32 | |
|---|---|---|---|---|
| `drumulator_os_v3.00.12k` | 8192 | `ba412a5eaafbf7a5eacd44954368edda7f8e9aaf` | `8b0ef497` | the OS, 3.00 (optional) |
| or `drumulator_os_830405.12k` | 8192 | `6616a9865ea82ef9a654bc39c66fd9f2357760d6` | `469aecfb` | the first OS (no MIDI mode) |
| `32401.1e` | 16384 | `2ec46910571f5474dd7c66b2b0af60c39a90463e` | `ddbbccb7` | sound ROM A |
| `32412.3e` | 16384 | `e109ee600072a41906cb9996df742cd88932272a` | `ebb5d6fd` | sound ROM B |
| `32403.4e` | 16384 | `aae8551910b37f814552ad5f95dbb6f3838a2b78` | `0cb56bbd` | sound ROM C |
| `32404.5e` | 16384 | `59c957edb41c6777789e6f27ffefc586af222251` | `30f70081` | sound ROM D |
| `Drumulator Save3.wav` | 4011640 | `6689301cae44974932961a9e36c3f931ffc5ac39` | `e1ec9b9e` | the factory's segments: a recording of E-mu's tape (optional) |

Without the OS ROM the Drumulator loads in **voice mode**: its sound generator, played from MIDI,
with no sequencer, and the panel's keys do nothing.

With the tape, a new instance starts the way a unit left the factory. The unit's own LOAD reads the
recording into memory, so the segments hold E-mu's demonstration patterns. Without it the memory
starts cleared.

## Artwork

The panel draws no brand marks of its own, so its two places for them stay blank until you add your
own files, SVG or PNG, anywhere in the ROM folder. Name them `em-drums-d-name` (the Drumulator logo,
83.0 x 12.5 mm) and `em-drums-d-maker` (E-mu Systems, Inc., 93.2 x 12.1 mm).
`artwork/drumulator/name.png` and `maker.png` work too.

## Use

- **The panel** works like the unit's, and the owner's manual is the guide. The slider only takes
  over TEMPO, LEVEL or ACCENT once you move it past the value they hold, as on the unit. A new
  instance is a unit that's been on a while, holding E-mu's segments if you have the tape (or
  cleared, as its own POOF leaves it), and a session reopens the whole unit as you left it.
- **MIDI** plays the sounds the way OS 3.00's MIDI mode does: 36 bass, 37 rim, 38 and 40 snare,
  39 claps, 41/43 low tom, 42/44 closed hi-hat, 45/47 mid tom, 46 open hi-hat, 48/50 hi tom,
  49/51 cymbal, 56 cowbell, 59 clave and 60 the metronome. The level is the velocity divided by 8,
  so velocities under 8 don't play. In the unit's own MIDI mode (hold EXTERNAL CLOCK and press
  RUN/STOP, and ENTER leaves it) the host's MIDI goes into its MIDI IN and the firmware plays it.
- **SYNC: HOST** (SYNC is off by default) sends the host's transport into CLK/CASS IN as a 24 ppqn clock, and the
  unit follows it in its EXTERNAL CLOCK mode (press EXTERNAL CLOCK, then RUN/STOP). The firmware
  starts a step's sound about 0.7 ms after its clock pulse. The plugin reports that as latency,
  along with the resampler's 0.4 ms, and holds MIDI notes back by as much so both land on the
  host's grid.
- **SYNC: PATTERN**: MIDI notes 24 to 59 play the 36 segments (11 to 16, then 21 to 26 and on to 66), each from its start, for as
  long as the note is held, at the DAW's tempo whether it plays or not (at the unit's own TEMPO in the app). The plugin works the
  panel for you (`core/patternplayer.h`): on EXTERNAL CLOCK it stops the unit, presses the segment's two digits and RUN/STOP. That
  takes 58 ms, reported to the DAW as latency. A note that starts while another is held changes the segment at its end, as its digits
  do. Where the unit has already settled on another one, it is stopped there and goes on with the right one at that end; too late for
  that, the new one starts at once from its start. The unit has to stop before it can start another segment, so for the last 30 to 50 ms
  before a note starts one afresh it goes quiet. An empty segment is silent. No note plays a sound by itself. Between the notes the panel is
  yours.
- **SERVICE** on the bar opens the main board as you'd see it inside the case, every chip with its
  grid code. Point at one, on the board or in the PART list, to see its type and what it does.
  Under the board are a scope and the service manual's procedure for the toms' filters. RT4 and RT3,
  the filters' trimmers, start where the procedure leaves them. SET UP clips a filter's test point
  across so it rings, and the scope's probe goes to that tom's output. Then you turn the trimmer
  until it reads 1200 Hz.
- **Outputs.** MIX OUT is the main output, and the eight channel jacks and MET/TRIG come after it
  (LO TOM, H/M TOMS, CLAVE/COWB, CLAP, RIDE, HATS, SNARE/RIM, BASS, MET/TRIG). Each one is on when
  the host turns it on, and REAR shows a cable in each jack that is. As on the unit, a sound stays in
  MIX OUT whatever is plugged in.

## Keys

`?` lists them. Z X C V play the pads and B is RUN/STOP. 1-8 are the sound keys and Q-I the top
row. A is SONG/SEGMENT, S PERC./DRUMS, J K L TEMPO, ACCENT and LEVEL, O CASSETTE and P EXTERNAL
CLOCK, and Up and Down move the slider. The knobs and the slider drag up and down (Shift for fine),
a double-click puts them back to their default, and the mouse wheel works too.

## Tools

- `drumulatorplugintest [--panel [--snapshot DIR]]`: the processor headless: every sound from MIDI,
  velocity, the unit's MIDI mode, the pads and the sequencer, sleep (only the hiss, and the same hit
  after), state, POWER, the jacks, SYNC, random settings. ROMs from `../private/roms/drumulator`. `--patterns` runs the
  SYNC: PATTERN checks alone.
- `drumulatorbench ROMDIR time | golden DIR | check DIR`: the workloads (idle, one hit, kit,
  sequencer, everything, slider).
- `drumulatorseq ROMDIR SCRIPT [OUT.wav]`: the unit from a script (keys, slider, MIDI, direct play),
  logging the display (`--trace` logs each sound started).
- `drumulatorz80test`: the Z-80 and CTC (ZEXDOC, ZEXALL, timing, interrupts).
- `drumulatorcorners ROMDIR`: the controls' extremes at 44.1, 48, 88.2 and 96 kHz (every sound at
  once into the rails, retriggers, sweeps, POWER): finite, bounded, settled after.
- `tools/spice/suite.py BUILD_DIR`: the fixed filters against ngspice (decks written from the parts, and
  `drumulatorcircuitrun` gives the model's networks).
- `tools/service/check.py BUILD_DIR ROMDIR`: the service manual's checks: power-up, POOF, the button
  table, the scan, the sound check, the metronome, the tom filters' 1.2 kHz trim.
- `tools/compare/single.py TEMPLATES RECORDING HITS.json`: each sound's isolated hits on a real unit
  against the model's.
- `tools/compare/commons.py`, `tools/compare/joint.py`: the sounds found in the Commons recordings of
  a real unit, alone and by a joint fit of every hit.
- `host/scenes/`: every sound at two velocities and a beat, for `lemus-render` and Lemus AB.

## Docs

- `docs/research.md`: the sources for each block, and what we recommended for each.
- `docs/sources.md`: every file used, with its SHA1 (the files are in the private folder).
- `docs/circuit.md`: the analog board, part by part.
- `docs/firmware.md`: the firmware's I/O, memory and MIDI.
- `docs/model.md`: how the model runs.
- `docs/panel.json`, `docs/panel.md`, `docs/board.json`: the panel, the rear and the main board,
  as measured.
- `docs/improvements.md`: what we know is wrong, and the plan.
