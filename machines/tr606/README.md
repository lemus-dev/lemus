# Roland TR-606 Drumatix

Emulation of the Roland TR-606 Drumatix: machine `tr606` in Lemus, the instruments host, and its
own plugin, **ro-drums-606** (AU, VST3 and a standalone app; plugin code `R606`).

- **The sequencer is the real thing:** the original NEC uPD650C-128 firmware runs on an emulated
  uCOM-43 CPU with the 606's two pattern RAMs and their address gate, the switch matrix, the step
  LEDs, the status gate and the trigger and accent lines (`docs/firmware.md`).
- **The voice board is modelled from the service notes part by part** (`docs/circuit/`): the
  trigger and accent driver, the bass drum's two resonators, the snare, the toms and their shared
  noise, the six-oscillator metallic source and its two band-passes, the cymbal, the open and
  closed hats with the tempo-clocked shut-off, the noise generator and the mixer. Each runs sample
  by sample from its netlist (`core/netlists/`) on the circuit solver the TR-808 uses.

The target is the last revision the service notes document, S/N 161000 on: every engineering
change applied, including R226 680k (the cymbal's oscillator) and IC10 uPC4558C (the noise amp).

## ROM

The CPU's mask ROM is `d650c-128.ic4` (2 KB, CRC eee88f80, SHA1
ae605ce2b95adc2e0bacde3cd7ed0f39ac88b981), the image in MAME's `tr606` set. Put it, or MAME's
`tr606.zip`, anywhere in your Lemus ROM folder. Lemus ships no ROM data.

Without it the TR-606 runs in **voice mode**: MIDI plays the voice board, with no CPU, so no
sequencer, and the panel's keys do nothing. A session keeps its patterns in voice mode and gets the
full 606 back when it is reopened with the ROM in the folder.

The panel's brand marks come from your own artwork; Lemus ships none. Each place takes an SVG or
PNG named after the plugin and the place, anywhere in the ROM folder (`ro-drums-606-maker.png`;
`artwork/tr606/maker.png` or `artwork/tr606.zip` also work, and win). The places are `maker` (the
Roland logo, 51.3 x 7.8 mm), `name` (Drumatix, 56.4 x 7.7 mm), `model` (TR-606, 28.8 x 6.5 mm)
and `tagline` (Computer Controlled, 57.0 x 6.7 mm), the panel's logo boxes in `docs/panel.json`.

## Building and tools

The machine builds into Lemus from the repo root (see the top-level README). Its own targets:

    cmake --build build/tr606 -j --target tr606plugintest tr606bench tr606corners tr606seq tr606voicerun tr606circuitrun

- `tr606plugintest [DIR]` runs the processor headless: MIDI and accent for every voice, the owner's
  manual's first pattern written through the panel's keys and played on the internal clock and from
  a host's transport, tracks on the CPU board alone (chains, D.C., D.S., bar selection, DEL, INS, a
  70-bar track 8), sleep (exact zeros, and a hit after it as before), state, POWER, random
  settings. `--panel OUT.png [SCALE] [running|off]` renders the editor.
- `tr606bench time [S]` times the processor on fixed workloads at 44.1 and 48 kHz; `golden DIR` and
  `check DIR` keep renders to show speed work leaves the sound alone.
- `tr606corners` renders the controls' extremes and fails on any circuit step the solver didn't
  converge on, or output that isn't finite or bounded.
- `tr606seq ROM SCRIPT` scripts the panel against the firmware and logs every trigger with its
  instrument data, the LEDs and the RAM: how `docs/firmware.md` was worked out.
- `tr606voicerun OUT.wav --hit TIME:VOICE[+ac] ...` renders the voice board alone, with board signals
  as extra channels (`--probe`).
- `tr606circuitrun` runs netlists through the solver and writes the same circuit as an ngspice
  deck; `tools/spice/suite.py` compares every netlist with ngspice.
- `tools/service/check.py` runs the service notes' checks (the clocks, the noise level, the output
  level) and says pass or fail.
- `tools/compare/units.py` puts every voice against the free recordings of real units, per hit.

## Using it

The editor is the 606's top panel; the bar under it has SYNC (HOST: the host's transport as the DIN
sync input; PATTERN: notes play the stored patterns), SERVICE, the status line and `?` (key list).

- **MODE** (rotary): TRACK WRITE, TRACK PLAY, PATTERN PLAY, PATTERN WRITE.
- **TRACK / INSTRUMENT** (rotary): AC, BD, SD, LT, HT, CY, OH, CH, or tracks 1-8.
- **SCALE** (slide, 1-4), **TEMPO**, the six level knobs and **VOLUME**, whose fully anticlockwise
  end is the POWER switch.
- **Keys:** the 16 SELECTOR keys, CLEAR/RESET, FUNCTION, PATTERN GROUP, TAP, RUN/STOP.

Programming is as the owner's manual says. A short version: stop, set MODE to PATTERN WRITE, press a
SELECTOR key to pick the pattern, hold it and press CLEAR to clear it; press RUN/STOP, set SCALE and
press FUNCTION, hold FUNCTION and press the last step's key; then pick an instrument and press the
steps it plays (or TAP them in time).

A new instance holds the owner's manual's sample rhythms (pp.34-40), the tracks empty
(`core/factory.cpp`). Group I: 1 TANGO, 2 ENKA, 3 HABANERA, 4 MAMBO, 5 DISCO, 6 ROCK'N ROLL, 7 and 8
INTRO/FILLIN, 9 and 10 BOSSA NOVA, 11-12 and 13-14 ROCK, 15-16 INTRO/FILLIN. Group II: 1 SLOW ROCK,
2-3 ROCK 7/4, 4 SHUFFLE, 5 and 6 ROCK 5/4, 7-8 and 9-10 ROCK, 11-12 RHYTHM used over 2 scales,
13 BOOGIE, 14-16 RHYTHM used over 2 scales. A dash is a chain: press its first and last keys
together. Rhythm 19's second chart doesn't fit in the 32 patterns. The RAM is saved with the
session; the State pop-up's Reset brings the sample rhythms back.

MIDI plays the voices directly (General MIDI drum notes: 36 BD, 38 SD, 43 LT, 50 HT, 49 CY, 46 OH,
42 CH), velocity 100 and up accented. With SYNC on HOST, the host's transport runs the sequencer (24
clocks a quarter note, as DIN sync). The open hat's length follows TEMPO even when synced, as on the
real unit (its shut-off is clocked by the internal tempo oscillator).

**SYNC: PATTERN**: MIDI notes 24 to 55 play the 32 stored patterns (PATTERN GROUP I's 1-16, then II's), each from its step 1, for as
long as the note is held, at the host's tempo whether it plays or not (at TEMPO in the app). The plugin works the panel for you
(`core/patternplayer.h`): it stops the 606, turns MODE to PATTERN PLAY, presses PATTERN GROUP and the key and starts it, which takes
26.5 ms, reported to the host as latency. A note that starts while another of its group is held changes the pattern at its end, as
pressing its key on the unit does; one of the other group, or too late for that, starts at once from its step 1. No note plays a
voice. Between the notes the panel is yours.

**SERVICE** takes the panel off: the sub, main and switch boards as the service notes draw them
(component side, `docs/boards.md`), the knobs on their pots and the keys on their switches, still
played. On the right, the four trimmers of the notes' ADJUSTMENT, each with what its procedure reads
(TM1 INT CLOCK at TP2, TM2 TEMPO CLOCK at TP3, TM3 NOISE GENERATOR at TP, T1 CPU CLOCK at TP1; each
turns on its board too). A dot on SERVICE: a trimmer is off the factory's trim. The way back is the
State pop-up's Reset.

## Layout

    tr606.cpp           driver: id, name, the ROM, artwork places
    machine.cmake       targets
    core/               the CPU board (machine, ucom43, factory rhythms), patterns from notes, tempo oscillator, voice board, solver, netlists
    plugin/             processor, editor, hardware view
    tests/host.cpp      through Lemus
    tools/              plugintest, bench, corners, tr606seq, voicerun, circuitrun, spice, service, compare
    docs/               sources, research, firmware, circuit/, panel, improvements

## Private material

`private/tr606/` (linked as `machines/tr606/private`): the service notes and owner's manual,
schematic renders and crops, data sheets, photos, the reference recordings
(`reference/real606/`, with their index), MAME's driver. Never in this repo.

## Status

Beta, 0.1.0 (2026-12-03): fourteen accuracy rounds, five CPU rounds and three UX rounds
(`docs/improvements.md`). The firmware is the unit's own, on an emulated uCOM-43; every voice is its
circuit from the service notes, solved as it plays.

Validated against real units (five free sets, per hit; `tools/compare/units.py`):
- bass drum: pitch 71 falling to 60 Hz, its 10 ms envelope within 1-2 dB of four units to 0.25 s;
- snare: the attack at 268 Hz (the units 255-285), resting at 198 Hz (196.5-208.6), the tone dying
  away in 20.7 ms (17.7-20.8);
- toms: LT 175 to 150 Hz, HT 204 Hz, every band's share of the attack within about 1 dB;
- cymbal: its six oscillators read off Alex Ball's unit, the tail's loudest lines his (3.32, 6.60,
  6.73, 7.00, 7.76 kHz); band by time within 3.0 dB rms of his median;
- hats: the open hat's centroid 8.61 kHz against his 8.65; the closed hat's decay as the units';
- how the accent changes each voice's decay, against DS-606's plain and accented hits.

Every netlist matches ngspice at the board's rates (worst 5 %, RMS under 0.6 %); every service-notes
check passes (the three clocks, the noise at 130 mV rms, the output level). CPU: a busy pattern takes
about 36 % of a core at 48 kHz, on one thread (`tr606bench busy`, Apple M5 Max); the worst
128-sample block about two thirds of its time.

Known differences:
- the cymbal's and hats' low hit: the units carry 1-7 % of the hit's peak at 200-1000 Hz in the first
  10-20 ms, ours 0.5 %;
- the snare's tail from 0.2 s: one unit's is 7-15 dB over ours above 2 kHz;
- the snare's accent above AC LEVEL 0.5: the target's IC10 (uPC4558C, from S/N 159500) stops the tone
  at +2.4 dB; earlier units' JRC2904 reaches +6.5;
- the cymbal's top octave: 1-3 dB under Alex Ball's at 14-20 kHz;
- unchecked, as no recording states its settings: the open hat's length against TEMPO, the accent's
  level per voice, TEMPO's knob law.

Not emulated: the TRIGGER OUT jacks (LT and HT, +14 V pulses: a plugin has no such output), the
headphone amplifier, battery sag, the rear SYNC switch (the bar's SYNC does its job).
