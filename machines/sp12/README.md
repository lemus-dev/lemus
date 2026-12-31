# E-mu SP-12 (em-drums-12)

An emulation of the E-mu SP-12 Turbo (1985), with its operating system 2.6. Not affiliated with
E-mu Systems.

The real operating system runs on a Z-80 (MAME's core) and drives our model of the board, built from
the service manual's 21 schematic sheets (`docs/circuit/`). E-mu's playback microcontroller, a
sequencer built from TTL chips, plays eight channels from the factory sound ROMs and the sample RAM
at 26,041.67 Hz each, through one 12-bit DAC and eight sample/holds. After those come the filters
(an SSM2044 on each of the two tom channels, swept by the firmware on every hit, and five-pole
low-passes on four more) and the mixer. Sampling works too, from the plugin's side-chain input.

## Status

Beta, 0.1.0 (2026-12-12). We think it's really close. It passes E-mu's own debug tests, and on
recordings of real units the sounds come out at the right pitch and very close in tone. The gaps we
know about are under "Known differences" below, and `docs/improvements.md` has the details.

- **E-mu's debug EPROM** runs on our board and passes all 24 of its tests, along with the service
  manual's trim for the tom filters (`tools/service/check.py`).
- **The fixed filters** match ngspice running the same circuit within 0.08 dB up to 20 kHz
  (`tools/spice/suite.py`).
- **Against real units** we only have free recordings, since there's no unit here. Thirty hits from
  real units put the playback rate at 26,041.67 Hz within 0.4 %, which rules out the owner's
  manual's 27.5 kHz. On the one recording with clean single hits, the channels with fixed filters
  match within 1 dB per band, and the toms within 0.7 dB for the first 30 ms of each hit.
- **Sampling** goes through the operating system as on the unit, and a 440 Hz sine fed into the
  side-chain comes back at 440.00 Hz.
- **CPU.** We measure at 48 kHz on an M5 Max (`sp12bench`), on one thread. Sixteenths on all eight
  pads take about 1.2 % of a core, the same with all nine outputs on 1.4 %, and the unit sitting
  idle 0.6 %.

### Known differences

- **The tom filters** match at the start of a hit, but 50-150 ms in ours are still 4-5 dB darker
  than the one recording we can measure, from 4.8 kHz up. Parts of our SSM2044 are our choice,
  because no data we have pins them down.
- **The microcontroller's step order** comes from the schematics, because its sequencer PROM
  (IC67) hasn't been read. A loop point or a sound's first sample could be one step off.
- **The hi-hats** may be a little quiet. Against the other sounds they're 2 and 5.5 dB louder in two
  recordings than in ours, but those two owners' mixes differ from each other as much, so we can't
  tell yet.
- **The hiss** comes from the parts' data sheets, because the recordings we have either gate their
  silences or carry hum.

### Not emulated

- The cassette, SMPTE and sync jacks, and the Commodore 1541 disk drive.
- The standard SP-12, as only the Turbo is modelled.
- Hum, the DAC's glitches and the footswitches' bounce.

## ROMs

We can't include ROMs because E-mu still owns the copyright, so you'll need your own dumps. The
plugin finds each one by its SHA1 anywhere in the ROM folder.

| Name | Size | SHA1 | CRC32 | |
|---|---|---|---|---|
| `sp12_a_v26.ic114` | 16384 | `3824b5b2f557bc57147b688731341c12ca5c3726` | `2613c928` | OS 2.6, lower half ("SP12 A", optional) |
| `sp12_b2_v26.ic115` | 8192 | `6bb648b9eddf63778ea7eb7adbb218dbbea4fc13` | `c63bef0e` | OS 2.6, upper half ("SP12 B2", optional) |
| `sp12_ms1.ic9` | 32768 | `9e57aca435d472bb97f48494bcb3c6d8cd9f8e1c` | `0e7684ad` | factory sounds |
| `sp12_ms2.ic27` | 32768 | `99859040a30cae197ee80ac292588daf1525b449` | `028ff94a` | factory sounds |
| `sp12_ms3.ic10` | 32768 | `21e4465681bcd4e3ab817b18b94889828a7b0d61` | `ae57940e` | factory sounds |
| `sp12_ms4.ic28` | 32768 | `281b1a659a3e9d339fcb7d51fbdf2ad3c72d8843` | `ca8dc3bd` | factory sounds |
| `sp12_ls12.ic58` | 32768 | `ed75f46969ea60e6eb1d70b6fe83aaa0412dfbb3` | `5adf93ef` | factory sounds |
| `sp12_ls34.ic59` | 32768 | `b9751364a2040cbbe6bee0ea4cf057b5e7f46c08` | `2e672fe6` | factory sounds |
| `sp12_d2log.ic88` | 32 | `584c81b5351e37fbfc797be56ad07f5a3cc270c2` | `d7ff7d93` | the level curve ("D2LOG") |
| `hd44780_a00.bin` | 4096 | `65cf075a988cdcbb316b9afdd0529b374a1a65ec` | `e459877c` | the LCD's character ROM |

The two OS ROMs go together. Without them the SP-12 loads in **voice mode**: MIDI notes 36-59 play
its 24 factory sounds the way OS 2.6 plays them by default, with no sequencer or sampling, and the
panel's keys do nothing.

## Artwork

The panel draws no brand marks of its own, so its two places for them stay blank until you add your
own files, SVG or PNG, anywhere in the ROM folder. Name them `em-drums-12-model` (the "SP-12
sampling percussion" title, 133.0 x 16.9 mm) and `em-drums-12-maker` (E-mu Systems, Inc., 102.4 x
13.8 mm). `artwork/sp12/model.png` and `maker.png` work too.

## Use

- **The panel** works like the unit's, and the owner's manual is the guide. A new instance is a unit
  that's just had its memory cleared (SET-UP 23), and a session reopens the whole unit as you left
  it, sequences, settings and samples included. POWER on the rear starts it again from scratch, and
  then the firmware takes its own two seconds to boot.
- **MIDI** notes 36-59 play the 24 factory sounds as OS 2.6 maps them by default, with the velocity
  setting the level.
- **Sampling** takes the plugin's side-chain input ("Sample In") into the SAMPLE INPUT jack, and the
  panel's GAIN sets its level. Whether you can send audio to an instrument's side-chain is up to
  your DAW. In the standalone app, click SAMPLE INPUT under the panel (or the jack on the REAR) to
  plug in your audio input, and again to pull it out. Options, Audio/MIDI Settings picks which
  input.
- **SYNC: HOST** (SYNC is off by default) puts the SP-12 in its MIDI sync (SYNC 2) and runs it from your DAW's transport. OS
  2.6 can't start mid-song, so the SP-12 always starts from its top on a bar line: where the DAW
  starts on one (or just past one, as a DAW does when it compensates latency), otherwise at the
  next. A loop that starts on a bar line restarts it each time round. The plugin reports the
  firmware's 2.2 ms lag as latency, so the steps land on the grid, though the very first one after
  you press play comes about 5 ms late.
- **SYNC: PATTERN**: MIDI notes 24 to 122 play segments 1 to 99, each from its start, for as long as the note is held, at the DAW's
  tempo whether it plays or not (at the unit's own TEMPO in the app). The plugin works the panel for you (`core/patternplayer.h`): in the
  SP-12's MIDI sync it presses the segment's two digits, then sends a stop and a start. That takes 52 ms, reported to the DAW as
  latency. A note that starts while another is held changes the segment at its end, as its digits do. Where the unit has already
  settled on another one, it is stopped and started on the right one at that end; too late for that, the new one starts at once from its
  start. An empty segment is silent. No note plays a sound by itself. Between the notes the panel is yours.
- **Outputs.** MIX OUT is the main output (mono, on both sides), and the eight channel outputs and
  MET OUT come after it ("Out 1" to "Out 8", then "Metronome"). Click a jack on the REAR to plug a
  cable in. As on the unit, that channel then leaves the mix and plays on its own output, if your
  DAW has that output on.

## Keys

`?` lists them. Z X C V B N M and comma play PLAY 1-8 (Shift for a soft hit), 0-9 are the keypad (7
is NO and 9 is YES), Left and Right are the arrows, Return is ENTER, R is RECORD/EDIT and T
TAP/REPEAT. Space is RUN/STOP in the standalone app only. A click on a pad is a full hit and a
Shift-click a soft one, because the pads sense how hard they're hit. The sliders and knobs drag
(Shift for fine), a double-click puts them back to their default, and the mouse wheel works too.

## Tools

- `sp12plugintest [--panel FILE] | --session IN OUT SCRIPT SECONDS [MIX]`: the processor headless
  (boot, MIDI, the pads, the outputs and cables, state, POWER, SYNC over many starts, voice mode),
  the editor drawn to a PNG, or keys pressed in a DAW session for checks through the AU. ROMs from
  `../private/roms/sp12`. `--patterns` runs the SYNC: PATTERN checks alone.
- `sp12bench time | golden DIR | check DIR`: the workloads (idle, one, busy, channels, dense).
- `sp12run`: the board headless, with the LCD and port logs.
- `sp12render`: to WAV from a script (keys, pads, MIDI, a sine at the SAMPLE input).
- `sp12z80test`: the Z-80 against the zexdoc and zexall exercisers.
- `sp12corners`: the controls' extremes: finite, bounded, settled after.
- `tools/spice/suite.py` with `sp12circuitrun`: the fixed filters against ngspice.
- `tools/service/check.py`: E-mu's debug EPROM's tests on our board, and the tom filters' trim.
- `tools/compare/match.py`: each hit against recordings of real units.
- `host/scenes/`: scenes for `lemus-render` and Lemus AB.

## Code from other projects

- `core/z80/`: MAME 0.250's Z-80 core (BSD-3-Clause, Juergen Buchmueller). `tools/port_z80.py`
  generates the opcode bodies (`core/z80/z80_ops.inc`) from MAME's `src/devices/cpu/z80/z80.cpp`.
- `core/ctc.h`, `core/sio.h`: the CTC and SIO, written after MAME's `z80ctc.cpp` and `z80sio.cpp`
  (BSD-3-Clause).

## Docs

- `docs/research.md`: the target unit and the sources for each block.
- `docs/sources.md`: every file used, with its SHA1 (the files are in the private folder).
- `docs/circuit/`: the CPU board, the sound memory, the playback microcontroller and the analog
  path, part by part.
- `docs/panel.json`, `docs/panel.md`: the panel and the rear, as measured from photos.
- `docs/improvements.md`: what we know is wrong, and the plan.
