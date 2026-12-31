# Roland TR-707 Rhythm Composer

Emulation of the Roland TR-707: machine `tr707` in Lemus, the instruments host, and its own
plugin, **ro-drums-707** (AU, VST3 and a standalone app; plugin code `R707`).

- **The sequencer is the real thing:** the original program runs on an emulated HD6303X CPU with
  the 707's RAM, its keys, LEDs and LCD (HD61602), MIDI, the cartridge slot and the MB63H114 that
  counts through the voice ROMs (`docs/firmware.md`).
- **The voicing board is modelled from the service notes** (`docs/circuit/`, `docs/model.md`):
  the multiplexed DAC and its sample-and-holds, the ten envelopes and the accent CV, the hat's
  envelope and transistor VCA, the crash's and ride's 6-bit DACs and VCAs, each voice's filter and
  the mixer, run at the board's own slot rate (200 kHz).

The target is the TR-707 of the service notes' first edition (July 1985), with the program EPROM of
MAME's `tr707` set: a 27128, so Ver.0 or Ver.1 by the notes' table (serials 460100-519599).

## ROMs

Five ROM images from MAME's `tr707` set. Put them, or MAME's `tr707.zip`, anywhere in your Lemus
ROM folder. Lemus ships no ROM data.

| File | What | Size | CRC32 | SHA1 |
|---|---|---|---|---|
| `os_rom_firmware.ic13` | program (IC13) | 16 KB | 3517ea00 | f5d57a79abf49131bd9832ae4e2dbced914ea523 |
| `hn61256p_c71_15179694.ic34` | voices (IC34) | 32 KB | a196489b | fd2bfe67d4d03d2b2134aa7feebe9167c44b1f8d |
| `hn61256p_c72_15179695.ic35` | voices (IC35) | 32 KB | b05302e5 | 5cc866f345906d817147ae2a61bc36d7be926511 |
| `hn61256p_c73_15179696.ic19` | crash (IC19) | 32 KB | b0bea07f | 965e23ad71e1f95d56307fa67272725dff46ba67 |
| `hn61256p_c74_15179697.ic22` | ride (IC22) | 32 KB | 9411943a | 6c7c0f002ed66e4ccf182a4538d9bb239623ac43 |

The four sound ROMs are needed. Without the program the 707 runs in **voice mode**: MIDI plays the
voicing board on any channel, with no sequencer, and the panel's keys do nothing. (MAME's file
names carry the TR-727's part numbers; the TR-707's are 15179661-664 in the service notes.)

The panel's brand marks come from your own artwork; Lemus ships none. Each place takes an SVG or
PNG named after the plugin and the place, anywhere in the ROM folder (`ro-drums-707-maker.png`;
`artwork/tr707/maker.png` or `artwork/tr707.zip` also work, and win). The places are `maker` (the
Roland logo, 63.4 x 10.1 mm), `name` (Rhythm Composer, 102.1 x 5.7 mm), `model` (TR-707,
69.0 x 10.6 mm) and `rear_maker` (the rear panel's Roland logo, 63.4 x 10.1 mm), the boxes in
`docs/panel.json`.

## Building and tools

The machine builds into Lemus from the repo root (see the top-level README). Its own targets:

    cmake --build build/tr707 -j --target tr707plugintest tr707bench tr707corners tr707seq tr707hits

- `tr707plugintest [--panel [--snapshot DIR]]` runs the processor headless: every voice from MIDI,
  the factory patterns on the internal clock and from a host's transport, the individual outs and
  their cables, sleep (exact zeros), state, POWER and test mode, the cartridge, the trimmers and
  the resonator, every readout typing back. `--panel` renders the editor (REAR, SERVICE, the
  tooltips) as PNGs.
- `tr707bench` times the processor on fixed workloads at 44.1 and 48 kHz, and keeps golden
  renders so speed work can be shown to leave the sound alone.
- `tr707corners` renders the controls' extremes, several sample rates and the resonator's ends,
  and fails on output that isn't finite or bounded.
- `tr707seq [script]` scripts the panel against the firmware and logs the LCD, the LEDs and every
  trigger: how `docs/firmware.md` was worked out.
- `tr707hits` renders one-shots of every voice at a given accent; `tools/compare/hits.py` puts them
  against the free recordings of real units (fall times, spectral centroid, third-octave bands).
- `tools/service/check.py` runs the service notes' checks and adjustments (the tempo clock, the
  accent's ends in test mode) and says pass or fail; `tools/spice/suite.py` compares the voice
  networks with ngspice.

## Using it

The editor is the 707's top panel; the bar under it has SYNC (OFF: the 707's own clock; HOST: MIDI
sync from the DAW's transport; PATTERN: notes play the stored patterns), REAR, SERVICE, the status line and `?` (the key list).

- **The keys:** START, STOP/CONT, SHIFT, the 16 step keys, the PATTERN and TRACK keys, PATTERN
  GROUP A-D, ENTER, and the cartridge slot (click it to put an M-64C in or take it out).
- **The sliders:** ACCENT, the ten voice levels and VOLUME; **TEMPO** is the knob.
- **The LCD** is the firmware's own: the 16 x 10 grid, TEMPO/MEASURE, TRACK and the mode words.

Programming is as the owner's manual says. A new instance is a 707 after its factory load (TRACK and
GROUP A held at power-on), with the preset patterns, in TRACK PLAY. The RAM is saved with the
session; the State pop-up's Reset brings the factory load back.

MIDI plays the voices on any channel (OMNI ON) in TRACK PLAY, with velocity setting the accent; in
PATTERN PLAY the firmware takes no notes, as on the real unit. The 707's own MIDI channel and OMNI
are set with its own keys (SHIFT + MIDI CH) and kept with the session. MIDI OUT sends what the
firmware sends. With SYNC on HOST, the DAW's transport runs the sequencer as MIDI clock, starting on
the DAW's next bar line; the 7.85 ms the 707 takes to play a step after its clock is reported as
latency.

**SYNC: PATTERN**: MIDI notes 24 to 87 play the 64 stored patterns (PATTERN GROUP A's 1-16, then B's, C's and D's), each from its
step 1, for as long as the note is held, at the DAW's tempo whether it plays or not (at TEMPO in the app). Patterns tied together play
from the first of them, as on the unit. The plugin works the panel for you (`core/patternplayer.h`): in MIDI sync and PATTERN PLAY it
stops the 707, presses GROUP and the pad and starts it. That takes 100 ms, reported to the DAW as latency. A note that starts while
another is held changes the pattern at its end, as its pad does; too late for that, it starts at once from its step 1. The 707 can't be
set to a pattern while it plays another's steps, so up to 100 ms before a note starts one afresh (50 ms in the same group) it goes
quiet. No note plays a voice. Between the notes the panel is yours.

**REAR** shows the back panel. Click an individual out (BD to RIDE) to plug a cable in: the voice
leaves the mix and plays on the plugin's output of the same name, if the DAW has that output on.
Each cable hangs to a tag saying where it goes. POWER switches the 707 off and on, and START/STOP is
the footswitch jack (hold the mouse on it).

**SERVICE** shows the voicing board from its component side (`docs/boards.md`): 314 of the
schematic's 380 parts where the service notes' board drawing puts them, the trimmers TM-1 (tempo
clock), TM-2 and TM-3 (the accent's two ends) turning on the board. On the right are the trimmers,
the resonator X2 (its ±0.5 % sets every drum's pitch and length), the LCD's TEMPO window as a
reading, and the service procedure. Double-click a trimmer to put it back where the factory left
it.

## Layout

    tr707.cpp           driver: id, name, the ROMs, artwork places, the individual outs
    machine.cmake       targets
    core/               the CPU board (board, HD6303X, HD61602, MB63H114), patterns from notes, the voicing board, resampler
    plugin/             processor, editor, hardware view, SERVICE board
    tests/host.cpp      through Lemus
    tools/              plugintest, bench, corners, seq, hits, compare, service, spice, dasm
    docs/               sources, research, firmware, circuit/, model, service, panel, boards, improvements

## Private material

`private/tr707/` (linked as `machines/tr707/private`): the service notes and owner's manuals,
the photos, the reference recordings (`reference/`, each folder with its README) and the SERVICE
board's working files. Never in this repo.

## Status

Beta, 0.1.0 (2026-12-16): the build and its fits to the recordings, an accuracy round, a CPU
round and six UX changes (`docs/improvements.md`). The program is the unit's own, on an emulated
HD6303X; the voicing board is its circuit from the service notes, run at the board's slot rate.

Validated against real units (five free one-shot packs, per hit; `tools/compare/hits.py`):
- every sound's fall times (to -10, -20, -30 and -40 dB) and spectral centroid inside the five
  packs' spread, except the mid tom's centroid, 1 % above the brightest;
- the hats within 0.8 dB rms (closed) and 0.5 dB rms (open) of five units' envelopes;
- the crash within 0.19 dB rms of a unit's output against its raw ROM (CC0 recording), and the ride
  within 2.5 dB;
- the upper octaves of every multiplexed voice within 1 dB of the cleanest pack from 4 to 16 kHz;
- the firmware's timing, steps and accents against recordings of the preset patterns and the
  factory demo songs.

Every service-notes check passes (the tempo clock trims to 250 at FAST and reads 38 at SLOW, the
accent reads 1 to 16 in test mode), and every voice network matches ngspice (largest error 0.01 %
of peak). CPU: factory pattern A1 takes about 2.6 % of a core at 48 kHz, on one thread
(`tr707bench`, Apple M5 Max).

Known differences:
- R73 (the ride's envelope) is 1M and R58 (the crash's) 470k, not the printed 2.2M and 47k: the
  printed values decay far faster than every recording;
- the hat's, crash's and ride's VCA gains are fitted to the recordings (the schematic can't give
  them);
- against the cleanest pack alone, the toms come out 5-10 % brighter and the bass drums 7-8 %
  darker;
- unchecked, as no recording states its settings: the crash at high accents, the stereo pans, the
  ACCENT slider's law.

Not emulated: the cassette interface (MEMORY SAVE/LOAD) and TAPE SYNC, the DIN SYNC jacks and RIM
TRIG OUT (a plugin has no such ports; SYNC to a DAW goes through MIDI). PHONES is the mix.
