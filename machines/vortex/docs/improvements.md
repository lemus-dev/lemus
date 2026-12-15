# Lexicon Vortex: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription (`docs/research.md`,
`docs/circuit.md`, `docs/firmware.md`), the checks (`tools/spice/ac.py`, `tools/service/check.py`,
`vortexfirmware`, `vortexcorners`) and the comparisons with real units found it, and what is
planned. "Real" is a recording of a real unit; there is no unit to measure. The target: firmware
v1.1, main board 022-09904 Rev 0, stock 4464 DRAM.

## Known inaccuracies

### Sound

- **Per-preset level against the drum demo (yjO6z8lzD8A).** Each preset's level re preset 1:
  the demo's segments (the preset read off the display in its video) against the model on the
  bank its echo taps share, with a drum loop on the demo's step whose spectrum is matched to the
  demo's (third-octave bands within -2.4 to +1.5 dB). Twelve presets settle a bank: within 0.8 dB
  on average, worst 2.5 dB (15B Bleen: real -0.5, model +2.0), then 11A Shimmer (+1.9), 13B
  Shadow (-1.4) and 7B Maze (-1.2); the rest within 0.8 dB. The real spread is -2.6 to +1.8 dB,
  the model's -2.9 to +2.6. Left as is: the drum pattern itself (pitch shift and resonances
  pick out its partials) and the recorder's gain control (a Zoom Q4, unknown) are the same size,
  and 2, 5 and 16 share no tap from 35 ms up with either bank (`tools/compare/drumdemo.py`).
- **Echo taps against the drum demo.** Where a segment shows a fixed delay, the model has it to
  0.2 ms: 1A 75.8 and 114.8 ms, 3B 35.9 and 57.4, 4B and 7B 114.8, 6A and 8B 151.6 and 229.5,
  9A 229.5, 10A 41.0, 11A 114.8, 12A 36.9 and 57.4, 13B and 14B 229.5, 15B 459.0. The
  modulated presets (2, 5, 16) give no stable peak, so they aren't checked this way
  (`tools/compare/drumdemo.py`).
- **Stereo width against the drum demo.** Not comparable: the R-50e is a stereo drum machine
  with panned voices (a hit at 1.38 s sits about 20 dB to the left), so the demo's L/R correlation
  (0.34-0.95) is the drum machine's as much as the effect's. The model with a mono loop: 9A and
  9B are mono, as the manual says of Deja Vu A's preset ("the panner and the stereo glide are
  turned off"); 11A too.
- **Decays, per preset.** Not compared: the drum demo never stops between presets (its end is
  9B, below), and the JX-8P walk (H3upwxPuhkA) gives no preset timeline (Tried and dropped).
  Waits on data: a recording with clean stops on a known preset.
- **The codec's clock (Y2).** The drum demo's unit runs 0.04-0.05 % fast against the model: taps
  459.0 against 459.2 ms and 229.5 against 229.6, 9B's loop 0.9180 against 0.9185 s. Y2 is an
  8 MHz ceramic resonator (typically +-0.5 %), so about 8.004 MHz on that unit, if the recorder's
  own clock is right. The model runs at the printed 8 MHz (decided 2026-12-12: Declined); the
  difference is under a cent and 0.5 ms a second.
- **The codec's filters between 0.45 and 0.55 Fs.** The data sheet gives a mask; the model's
  Kaiser-windowed sinc follows it, the real chip's shape there is unknown (`docs/circuit.md`).
  The response: 14 kHz -1.3 dB, 15 kHz -4.0 dB, 16 kHz -15.8 dB.
- **INPUT's taper.** An audio taper (10 % at mid) is assumed; the drawing and the parts list give
  only 50K. It sets INPUT's scale, not the sound at a given gain. Kept (decided 2026-12-12).
- **The TLC2272's gain-bandwidth** (2.18 MHz, typical) sets the pre-emphasis's top octave's last
  few tenths of a dB.

### Checked, nothing to change

- **The service manual's audio tests (3-14, 3-15)** in test 5, INPUT fully clockwise: gain +0.46
  dBm into 600 ohms (+0.5 +-1), S/N -79.3 dBV (-76 to -100), THD+N 0.0083 % at 1 kHz (0.001 to
  0.03), 0.034 % at 10 kHz (0.005 to 0.1), response re 1 kHz 20 Hz -0.14, 11 kHz -0.50, 14 kHz
  -1.31 dB (`tools/service/check.py`).
- **Each analog stage against ngspice**, 20 Hz to 14 kHz: worst 0.041 dB and 1.20 degrees (the
  pre-emphasis) (`tools/spice/ac.py`).
- **The diagnostics and the owner's manual's operation**, every one `docs/firmware.md` lists
  (`vortexfirmware`).
- **The loopers.** 9B Deja Vu and 16B Fractal hold what they were played with nothing in, at up
  to -2.9 dBFS: the manual's "Whatever you play will be repeated indefinitely" and "input signals
  looping indefinitely" (`vortexcorners`).
- **9B at the drum demo's end** (229-238 s, preset 9 reselected on the display): after the drums
  stop (231.9 s) the unit repeats a 0.9180 s loop at a constant level, within 0.3 dB over four
  passes, until the video fades out. The model's 9B loops 0.9185 s, whatever the input, at a
  constant level (`vortexcorners`; A/B 545).
- **FEEDBACK 1 at 64** ("infinite repeat") on every preset: bounded, no growth after the input
  stops (`vortexcorners`, every parameter at VALUE's ends).

### Behaviour and features

- **OVL during the power-up display test.** Lit here, as the parts behave (the CS4216 drives its
  outputs low in reset, 0 to 0.446 s, and DO1 low lights OVL); the service manual says it stays
  dark (`docs/firmware.md`, open item 1). Kept as the parts behave (decided 2026-12-12); a video
  of a unit powering up would settle it (none found, 2026-12-03).
- **Firmware 1.2** exists (the service manual's parts list names V1.20); not known dumped. The
  target stays 1.1.
- **The expression pedal's track** is assumed 10K (the manual names no pedal): heel down reads 0,
  toe down 252 of the TLC549's 255. A 25K or 50K pedal reads further toward 255. Kept (decided
  2026-12-12).
- **Not emulated:** the A/B relay output (J1): drawn on the rear; in a plugin it drives nothing.
  The diagnostics' audio loop test (6) needs a cable from the outputs to the inputs.

### UX

- **The front's legends** are Helvetica Neue Bold Italic, each fitted to its measured box; the
  printed face is a bold oblique grotesque, not identified.
- **The knobs** are drawn from straight on: skirt, cap and pointer, their centres from the ladder
  lines; the photos are taken from above, so the caps there sit about 5 mm lower.
- **REAR:** POWER, the two footswitch jacks and FOOTPEDAL take a click; the relay and audio jacks
  are drawn only (the audio is the host's).

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| A Vortex with a Kawai R-50e (YouTube yjO6z8lzD8A, 240 s) | `private/vortex/reference/recordings/yt-yjO6z8lzD8A` | each preset for about 8 s (0-120 s), then parameter edits (the display shows values), preset 9 at the end | the preset per second from the video's display; the bank and INPUT unknown |
| A Vortex with a Roland JX-8P (YouTube H3upwxPuhkA, 661 s) | `private/vortex/reference/recordings/yt-H3upwxPuhkA` | every preset, A and B morphs, synth notes with gaps | none: the video is stills |
| A Vortex stepped through its presets, a seller's check (YouTube fQtGBSiS1sU, 142 s) | `private/vortex/reference/recordings/yt-fQtGBSiS1sU` | the display and LEDs in use, a STORE; no power-up | the preset on the display |
| A Vortex, a register morphed between edited 16B and 11B (YouTube 8U4kXzrMLCM, 626 s) | `private/vortex/reference/recordings/yt-8U4kXzrMLCM` | ring-modulator-like sounds | not given: character only |

No recording gives the unit's input: every demo found (about 20 more searched 2026-12-12) is the
unit's output alone, or played with live edits or the owner's own registers. So the listening A/B
against recordings is skipped for this machine (decided 2026-12-12); the comparisons above are by
measurement (echo taps, levels, the loopers), and a dry file run through a real unit would settle
the rest.

## Budget

- **CPU:** `vortexbench`'s `shimmer` (11A, the busiest) under 6.5 % of a core at 48 kHz (an M5 Max
  performance core; agreed 2026-12-12). Last measured: 5.75 % (2026-12-03, CPU round 1; 7.86 % before);
  idle 1.1 %, asleep 81 % of it. Paced in Lemus FX: worst block 8.2 % of its deadline at 128
  samples, 26.4 % at 1024, none missed.
- **Check set baseline:** 2026-12-03, golden renders `build/vortex-golden-1` (CPU round 1 bit-exact
  against them); service checks all pass; the SPICE checks within 0.041 dB and 1.20 degrees to
  14 kHz; `vortexcorners` 1280 runs, no problem; `vortexplugintest --panel` all pass.

## Plan, in order

1. CPU: the interpreter loop is about 70 % of the cost (10 M DSP instructions a second, about 130
   host instructions each), the analog stages and resamplers about 10 %. Next: decode the 1K words
   of internal program memory once per boot instead of each instruction (a large change; perhaps
   a third off) (cpu).

Waits on data: the bank of the drum demo's 2, 5 and 16 (a sharper copy of the video); the codec's
filter shape past 0.45 Fs (a sweep through a real unit).

## Tried and dropped

- A preset timeline for the JX-8P walk from its echo taps (2026-12-03): the synth's low notes give
  a 36.6 ms peak in most windows and only 1A (128 s), 6A (208 s) and 10A (292, 400 s) show as
  the model's taps, so the per-note decays had nothing to be compared with.

## Declined

- Y2 at the drum demo unit's 8.004 MHz (decided against, 2026-12-12): the printed 8 MHz stays.
  The 0.05 % is inaudible, and the recorder's own clock could account for it as well.

## Done

- 2026-12-15, ux: **no maker's or model names drawn.** VORTEX, LEXICON, INC. and the LEXICON of
  USE LEXICON MSA AC ADAPTER on the rear are no longer lettered by the panel but left for the
  user's artwork (`rear_name` and `rear_adapter`), as the logos are. The places' boxes are the
  ink the panel drew.
- 2026-12-03, phases 0-5: firmware v1.1 on the ADSP-2105 (MAME's instruction set, the multiplier
  fixed; the chip's peripherals from the User's Manual), the board as drawn, the CS4216, the analog
  stages at 125 kHz from sheet 1, the panel measured from photos (`docs/panel.json`), the rear's
  power, footswitch and pedal jacks. Service tests, SPICE checks, firmware checks and corners
  pass; first comparison: per-preset levels within 1.0 dB on average (worst 3.5 dB).
- 2026-12-03, accuracy round 1: the drum demo per preset (`tools/compare/drumdemo.py`). The bank of
  each segment from its echo taps (cepstral peaks from 35 ms up, to 0.2 ms): 13 of 16 settle, every
  fixed tap the demo shows is the model's. Levels re preset 1 with the loop's spectrum matched to
  the demo's, on the settled banks: within 0.8 dB on average, worst 2.5 dB (15B), from 1.0 and
  3.5 dB with an unmatched loop and the nearer bank. No change to the model. A/B scenes 529-544
  (`private/vortex/reference/scenes/drumdemo`): each segment against the model on its bank (both
  banks where unsettled), the same loop as input. CPU: no change.
- 2026-12-03, accuracy round 2: the drum demo's end and the JX-8P walk. 9B holds the demo's last
  loop as the model does (0.9180 against 0.9185 s, level constant within 0.3 dB); the loop length
  is fixed in the firmware (a burst and a slower loop give the same). Every fixed tap runs 0.04
  to 0.05 % short on the real unit: Y2's tolerance (Declined: 8 MHz stays). The JX-8P walk gives no
  timeline (Tried and dropped). A/B 545 (the end). No model change; CPU: no change.
- 2026-12-03, CPU round 1, bit-exact against `build/vortex-golden-1`: the interrupt checks skipped
  while IMASK masks them all (most of the frame runs in the handler; they took a quarter of the
  time), the timer call only while it runs, the run loop flattened (the instruction decoder inlined
  into it). `shimmer` 7.86 -> 5.75 % of a core (338 -> 245 Mcyc/s), `reflexion` 6.33 -> 4.55 %,
  idle 1.56 -> 1.12 %; paced worst 11.3 -> 8.2 % at 128, 31.8 -> 26.4 % at 1024. Budget tightened
  to 6.5 %. `vortexbench golden` now makes its folder and says when a file can't be written (the
  phase-5 renders had never been written). Check set all pass.
- 2026-12-03, UX round 1, bit-exact: CONTRIBUTING.md's list walked against the QuadraVerb, QV GT,
  3630 and RAT panels. The key list now in their layout (keys in a column, then what they turn or
  press; the frame's own Mouse line covers the knobs, so no copy of it), drawn over the whole view
  as theirs are; the REAR pill's tip says what to click. Held as they are: the bar and keys from
  `host/PanelFrame.h`, drag/Shift/double-click/wheel and the hover readout as on the others,
  computer keys by place, Space to the host, a load warm (the boot runs off-line), POWER boots,
  the session reopens the board, no MIDI (the unit has none), readouts as printed and typed back,
  art measured. `vortexplugintest --panel` all pass.
- 2026-12-09, UX round 2, bit-exact against `build/vortex-golden-1` (GitHub #9, panels that redraw
  unchanged): the panel redrew itself 30 times a second; now only when something on it moves (a
  segment or LED past 1/128 of full, a knob, a plug, the bar's text). That showed the display's
  readings wandered: each covered 20 ms or more, cut at block ends rather than at the scan's, so
  a lit segment read 93 to 100 % and redrew twice a second at rest (up to a quarter of full at
  some block sizes). The board now reads up to the last scan cycle's start and carries the rest
  over (all of it when the scan has stopped: the display test, one digit held): at rest the
  readings move under 0.4 % at every block size from 17 to 1365 frames, and the panel at rest
  redraws nothing (the host test's new repaint check: 165 % of the editor a second before,
  passing now). Check set all pass; `shimmer` 5.80 % of a core; paced worst 11.3 % at 128,
  25.6 % at 1024, none missed.
- 2026-12-12, UX round 3, bit-exact against `build/vortex-golden-1`: POWER reset the unit and ran
  the firmware's first second ahead, unheard, as a load does, so it came back at once. Now POWER
  only resets it: the start runs on the audio thread in real time (the display test, then the
  preset at 0.65 s; buttons held through it as a person holds them). A load stays warm. The panel
  reads the unit once as it opens, so its first tick has nothing to redraw (the idle check passed
  one run in three before: 0 redraws a second in six runs now). `vortexplugintest` checks the
  display test at 0.2 s after POWER and the preset at 1.2 s, and times a power cycle block by block:
  the display lit from the first block (10 ms), the preset at 0.65 s, the output meanwhile at the
  noise floor (peaks -75 dBFS, about -87 dBFS RMS); a fresh load is on its preset 0.1 s in.
  Check set all pass.
- 2026-12-12, 0.1.0 beta: the ship gate's gotchas walked (`common_gotchas.md`): the tail reported
  endless (was 20 s), as 9B and 16B hold a loop with no input for as long as the unit runs and a host
  that stops calling a plugin once its tail has passed (Bitwig, Cubase) would cut it; the rest held.
