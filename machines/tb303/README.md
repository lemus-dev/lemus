# Roland TB-303

Emulation of the Roland TB-303 Bass Line: machine `tb303` in Lemus, the instruments host. The sequencer is the real thing: the original NEC uPD650C-133 firmware runs
on an emulated uCOM-43 CPU with the 303's pattern RAM, key matrix, LEDs, DIN-sync inputs and
CV/gate/accent/slide latches. The voice is modelled from the service-notes schematic part by
part: pitch DAC and slide, expo VCO with its saw core and the Q8 square shaper, the
four-capacitor transistor ladder with the Q21 output amp in the resonance loop, MEG, VEG,
accent sweep, gate conditioning, the BA662 VCA and the output stage.

## ROM

The sequencer needs the CPU's mask ROM, `d650c-133.ic8` (2 KB, CRC 268a8d8b, SHA1
7a4236b2bc9a5cd4c80c63ca1a193e03becfcb4c), the image in MAME's `tb303` set. Put it, or MAME's
`tb303.zip`, anywhere in your Lemus ROM folder. Lemus ships no ROM data.

Without the ROM the TB-303 loads in **voice mode**: the voice, played from MIDI, with no CPU, so
no sequencer, and the panel's keys do nothing. A session keeps its patterns in voice mode, and
gets the full 303 back when it is reopened with the ROM in the folder.

The panel's brand marks come from your own artwork; Lemus ships none. Each of the
four places has a file of its own, an SVG or PNG named after the plugin and the place, anywhere in
the ROM folder (`ro-mono-303-maker.png`; `artwork/tb303/maker.png` or `artwork/tb303.zip` also work,
and win). The places are `maker` (the Roland logo), `name` (Bass Line), `model` (TB-303) and
`tagline` (Computer Controlled). The places are the
panel's logo boxes in `docs/panel.json`. Each file is drawn as it looks, fitted to its box with its
proportions kept and centred; only what it draws counts (not a page's margins or a PNG's
transparent border), and transparent parts show the panel. A PNG at 16 px/mm stays sharp in the
largest window. Artwork on the bar lists the places with their sizes and what each has, opens the
folder, and reads it again (Rescan), so the panel changes without a restart. The older single-SVG
pack, `tb303.svg` (or an SVG in `tb303.zip`) anywhere in the folder with the ids `roland`,
`bass_line`, `tb303`, `computer_controlled` in panel millimetres, still fills the places without a
file, as outlines in the print colour. Releases up to 0.1.4 wrote a blank one (`blank_artwork.h`)
into the ROM folder; an untouched copy is taken out when the 303 loads.

## Building and tools

The machine builds into Lemus from the repo root (see the top-level README). Its own tools:

    cmake --build build/cmake -j --target tb303plugintest tb303render tb303seq tb303bench

- `tb303plugintest` runs the machine's processor headless: host-synced sequencer, MIDI, internal
  clock, random-settings stress, state round trip. It reads the ROM from
  `../private/roms/tb303/`.
- `tb303render` renders test specs through the voice model to WAV, for `tools/compare/`.
- `tb303seq` scripts the panel against the firmware and logs CV/gate/accent/slide and LEDs.
- `tb303bench` times the machine (processor, voice and CPU board) on fixed workloads at 44.1 and
  48 kHz, best of N runs: the internal sequencer, an acid line from MIDI, knob extremes, knob
  automation, waveform switching, a 20 s run at full resonance, and idle. `golden DIR` writes the
  renders, `check DIR` compares a later build's with them (max difference in dBFS): speed work
  must leave them unchanged to float precision. `time [RUNS [NAME]]` only times.
- `tools/compare/dinsync.py` compares the voice (nominal parts and the unit Lemus plays) with
  400 single notes from a real TB-303 at documented knob positions (Din Sync's reference set, in
  the private folder): `specs`, `real`, `render`, then `compare`. `dinsync_fit.py` fits the unit's open part values to them;
  `acidvoice_check.py` checks the cutoff against a second real unit.
- `tools/service/check.py` runs the service notes' adjustments and specifications against the
  emulation (CV through the firmware, VCO and VCF through the voice) and says pass or fail for each:
  `../../.venv/bin/python tools/service/check.py`.

## Using it

The editor is the top panel drawn from measurements of a straight-on photo (every legend,
keyline and control placed to about 0.3 mm), brand marks from your own artwork when your ROM folder has some, knurled knobs,
bar-knob rotary switches, key caps and LEDs driven by the firmware. Drag knobs (shift for
fine, double-click resets), click or drag the MODE and TRACK/PATT.GROUP switches, press the
keys. The WAVEFORM switch, which is on the rear of the real unit, sits at the rear edge above
its legend. The bar has SYNC, SERVICE and `?` (key list).

Programming works as on the hardware (see the owner's manual, `private/docs/tb303-owners-manual.pdf`): PATTERN WRITE, pick
section A/B (ACCENT/SLIDE) and a pattern key, hold it and press PATTERN CLEAR, PITCH MODE to
enter notes, TIME MODE for note/tie/rest, TAP+ACCENT/SLIDE in pitch mode for accents and slides.
For the two-key steps with the mouse, a right-click (ctrl-click on a Mac) holds a panel key
down until it is clicked again; Escape lets go of all.
Like the original, there are no factory patterns: a new instance has every pattern as PATTERN
CLEAR leaves it (16 steps, all rest). Pattern memory is saved with the session.

- **Sync** (off by default): with SYNC on HOST and the host playing, the host transport is the DIN
  sync input (run level and a 24 ppqn clock), so the pattern starts with the transport. The
  firmware's steps come about 1.6 ms after the host's grid, as on a real 303 on DIN sync; the
  plugin reports that as its latency, so the host lines them up with the grid, and holds MIDI
  back by as much. The host is a careful sync master: RUN rises when it starts, and the first
  clock is that of the 16th the song is in, at least ~2 ms after RUN (a 303 can miss a clock
  that comes with RUN and play the whole run a clock late). A start past a 16th, as a host that
  compensates latency gives, plays that 16th's step at once and the clocks it missed in a burst;
  in a 16th's last clock the pattern starts on the next one. So the steps sit on the host's
  16ths wherever it starts; a start right on a 16th plays its first step up to ~5 ms late. Leave it
  off when you play the voice from MIDI, or the 303's own pattern runs alongside your notes.
  With SYNC off, RUN/STOP and TEMPO (40-300 BPM) run the internal clock.
- **SYNC: PATTERN**: MIDI notes 24 to 87 play the 64 stored patterns (I A 1-8, I B 1-8, II A ...), each from its first
  step, for as long as the note is held, at the host's tempo whether it plays or not (at TEMPO in the app). The plugin
  works the panel for you (`core/patternplayer.h`): it stops the 303, turns GROUP and MODE, holds the pattern's keys and
  starts it, which takes 18 ms, reported to the host as latency. A note that starts while another of its group is held
  changes the pattern at its end, a slide on the last step carried over, as pressing its key on the unit does; one of
  another group, or too late for that, starts at once from its step 1. No note plays the voice. Between the notes the panel
  is yours, and RUN/STOP runs it on its own clock.
- **The unit:** the part values the schematic leaves open are fitted to a real TB-303 (Din Sync's
  400 reference notes): Q21 β 385, the MEG peaking at 9.6 V, an 860k DECAY pot, the A-taper pots
  as two straight segments (24 % of the track at mid rotation for CUT OFF, 15 % for ENV MOD, 18 %
  for DECAY), and each knob against its scale as the measured units have it: CUT OFF, RESONANCE
  and ENV MOD start acting ~16-18 % into their turn, and ACCENT's pot runs from 5 to 95 % of it
  (three units' accents at every RESONANCE). RESONANCE stops at 97 % of its track (three units'
  ring at full RESONANCE). TM3 is at the service notes' 2 ms ring;
  the measured units, older, are trimmed slower (2.65 and 2.8 ms, past the notes' 2.5 ms limit), so
  the filter sits ~5 semitones above theirs. Notes carry the faint hiss both measured
  units have (the VCA's input noise). Sessions saved with 0.2.8 or earlier keep that version's unit. It is checked for long-run loop stability at both ends of TM3's tolerance (no slow
  "bubbling" build-up at high resonance).
- **SERVICE** takes the panel off: the main board and the switch board, every part where the
  service notes' board drawing puts it (p.6, digitised into `docs/boards.json`), with its
  designator printed where the board prints it, the knobs left on their pots as they are when the
  panel comes off. On the right is a control for each of the six trimmers, named as the board
  prints them (TM1, TM2 INT, TM3 FREQ, TM4 TUNE, TM5 WIDTH, TM6) with what each one sets. Click
  one (or the trimmer itself, or up/down) and it lights up on the board, and the scope, the
  frequency counter on the VCO and the meter on CV OUT are hooked onto its check point with the
  notes' procedure underneath. Drag along a control to turn its trimmer (shift: a tenth as far;
  left/right keys; the wheel), or the trimmer on the board; green on the track is where it is in
  spec, the tick is the factory's trim and a double-click puts it back (the host's State: Reset puts
  the whole instance back, as new). A dot on SERVICE shows a unit out of its factory trim, or with
  its part (below) moved. The pots, switches and keys work on the boards too, and the trims are
  saved with the session. How each trimmer acts is in `docs/model.md` ("Service trimmers").
  - **PARTS**, under the trimmers: where units differ. **VR3 CUT OFF** (FULL CUT OFF): CUT OFF
    FREQ's pot, whose law sets how high full CUT OFF reaches (the ring at full RESONANCE, no env
    mod), 1.2 to 3 kHz; cutoff centre stays where TM3 puts it. Picked like a trimmer (its row,
    or up/down), VR3's knob lights up on the board and the scope's caption says what it is; drag
    along its row (shift: a tenth as far; left/right keys; the wheel); a tick marks the printed
    part's value (2.4 kHz) and a caret the measured unit's pot (1.85 kHz at the factory's TM3; the
    measured units themselves, trimmed slower, reach 1.4-1.5 kHz). It ships at 2.3 kHz, where a
    double-click goes back: about where the recorded units' own pots land once calibrated to the
    notes' 2 ms (2.0-2.7 kHz). A typical unit reaches ~2.5 kHz (Whittle). Raising it
    brightens the whole upper half of CUT OFF, not only the top. Saved with the session. With it picked, the scope stays on TM3's TP6, the filter.
  - **UNIT**, at the top of the instruments: which TB-303 is on the bench. Factory; Factory v3, v2
    and v1, as earlier versions had it (a session saved with Factory by one of them loads with its row);
    or one of four measured units, Adolf, AV-RE303, Din Sync and Kai Tracid, each fitted to
    its own recordings (`docs/units.md`). Choosing one turns the
    trimmers and VR3 to where it has them, and with UNIT picked the scope's screen lists what else
    differs from Factory, the unit's value beside Factory's. Kai Tracid's panel is drawn as that unit's is: blue
    LEDs, its tracid sticker, and no cap on TUNING (the shaft still turns).
- **Power:** VOLUME is ganged with the POWER switch, as on the unit: turned to OFF, the 303 is
  off (silent, every LED dark, no keys or MIDI notes). The knob rests at the end until it is pulled
  past the switch, off and on. Switched on, the panel stays dark for 0.66 s while the reset circuit
  holds the CPU, then it starts afresh, stopped, with its pattern memory kept (battery backed).
  MIDI notes play at once: they go straight to the voice. Automating VOLUME to 0 does the same.
- **MIDI** plays the voice directly (but with SYNC on PATTERN), as the TB-03 and the TD-3 do:
  velocity 100 or more is an accent, a note started while another is held slides to it.
  CC 74 cutoff, 71 resonance, 12 env mod, 75 (or 13) decay, 16 accent, 104 tuning, 11 volume.
- Computer keyboard: A W S E D F T G Y H U J K are the note keys, Z X C V are
  DOWN UP ACCENT SLIDE, Q PITCH MODE, R TIME MODE, I FUNCTION, Backspace PATTERN CLEAR,
  `,` BACK, Return TAP, 1-7 the track/group switch, F1-F4 the mode switch. Space is RUN/STOP
  in the standalone app only; in a DAW it goes on to the DAW's transport.

In Onyx Tracker a plugin is only mixed once a track has played a note on it, so a song that
only runs the 303's own sequencer needs one note (e.g. a short note at the end) on its track.

**Idle.** Once a note has died away (gate closed, output under −120 dB for 100 ms, envelopes
settled) the voice sleeps: it puts out exact zeros and skips the circuit model, about 0.1 % of a
core instead of about 7 % while it plays (M5 Max, 48 kHz). Any change on its lines (a note, from MIDI or the sequencer) or a
knob wakes it. The CPU keeps running, so the sequencer and LEDs carry on. Its tail is 0.5 s
(under −120 dB within 0.34 s). A host should leave it awake rather than suspend it: suspended,
the 303 can't run its own sequencer.

## Layout

| Path | What |
|---|---|
| `tb303.cpp` | The driver: ID, name, ROM, and how Lemus creates the machine |
| `core/ucom43.*` | uCOM-43 CPU, ported from MAME's ucom4 core (BSD-3-Clause, hap) |
| `core/machine.*` | The CPU board: pattern RAM, key matrix, LEDs, status inputs, latches, pattern writer |
| `core/voice.*` | The voice board model (see `docs/model.md`) |
| `core/midi.h`, `patterns.h` | MIDI-to-CV/gate logic; pattern text format and the tools' test pattern |
| `core/patternplayer.h` | SYNC: PATTERN: the keys, switches and clock that play a stored pattern from a note |
| `plugin/` | JUCE processor, editor, `HardwareView` (the panel) and `HardwareService.cpp` (SERVICE), generated `PanelData.h` and `BoardData.h` |
| `tools/tb303render`, `tb303seq`, `plugintest` | See above |
| `tools/compare/` | Test suite, comparison and analysis scripts |
| `tools/panel/` | `gen_panel.py` (panel.json to PanelData.h), `gen_boards.py` (boards.json to BoardData.h) |
| `tools/service/check.py` | The service notes' checks, pass or fail |
| `tools/dis650.py` | Disassembler |
| `docs/` | `research.md`, `circuit.md`, `firmware.md`, `sequencer.md`, `model.md`, `panel.md`/`panel.json`, `boards.json` |
| `private/` | Not in the repo; see below |

## Private material

The docs and tools refer to material this repo can't contain: the service notes and owner's
manual, schematic renders, papers and forum threads, photos, real-303 recordings and MAME
sources. It lives in the Lemus private
folder (`~/src/lemus/private/tb303`) at the paths the docs give, and `tools/link-private.sh`
links it in here as `private/`. The tools read the ROM from `roms/tb303/` in the private folder,
where your own dump goes.

## Status

Checked three ways; the numbers are in `docs/model.md`, "Validation".

- **Service notes:** every adjustment and specification passes (`tools/service/check.py`, 16 of
  16): CV through the firmware, VCO tuning and octave ratios, TUNING range, the VCF ring, the
  clocks.
- **The schematic, in SPICE:** every block of the voice matches a simulation of the transcribed
  schematic (`tools/spice`), with typical parts and across their spread: the DAC and slide
  exactly; the saw and square within 0.03 dB; the filter's passband within 0.5 dB and its
  resonant peaks within 0.7 dB; the envelopes, accent and cutoff converter within a few percent;
  the VCA (with a transistor-level BA662) and output within 0.4 dB; and the whole voice, all the
  blocks joined into one circuit, within 0.1-0.3 dB in level and 0.2-1.4 dB in its harmonics.
  The SPICE work corrected the
  saw's levels, the resonance loop's gain, the gate release, the cutoff converter, the output
  stage, and the VCA and its envelope (Q31 and Q32 as real transistors: accent +4 dB at half
  ACCENT, a slower start to the VEG's decay).
- **A real TB-303** (Din Sync's 400 single notes, `tools/compare/dinsync.py`): log-spectral
  distance 2.6 dB (the unit against its own retakes: 2.4 dB), resonant peak within 125 cents
  on average, level within 0.4 dB.
- **A second real TB-303** (Adolf's, his recordings of the takes on
  lemusdev.org/ro-mono-303/record): CUT OFF's five ticks within 44 cents RMS with TM3 and FULL CUT
  OFF set to it, the accent within ~2 dB at every ACCENT tick. Both units' knobs act later in
  their turn than their scales say, the accent and resonance more steeply: the model's knobs do
  too (fitted; `docs/model.md`, "Model 2"). These figures are the unit as fitted to Din Sync's
  (score 3.71; 0.2.8's unit fitted the same way 4.89). It ships calibrated as the service notes
  say, brighter than that unit's own trims.

Known differences and approximations:
- The BA662 VCA has no Rohm data sheet: it is modelled from Open Music Labs' reverse
  engineering of an original chip and its clones' data sheets (`docs/circuit.md` 6.1).
- Units differ: the measured units top out at 1.4-1.5 kHz of resonant peak at full CUT OFF with
  their own trims, and Whittle gives ~2.5 kHz as typical.
  Brightness in the first 100 ms of a note is still ~25 % off the real unit's.
- Not emulated: MIX IN, CV/GATE out, headphone amp, battery LED behaviour.
