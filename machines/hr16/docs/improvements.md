# Alesis HR-16 and HR-16:B: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the firmware (`docs/firmware.md`), the DM3AG's decode
(`docs/dm3ag.md`), the output stage's inference (`docs/circuit.md`) and the comparisons with real units
found it, and what is planned. One tracker for both models (machines/hr16b is the same code). "Unit
1" is the dry one-shots in YouTube ei1EJjGN4DE (an HR-16) unless it says otherwise.

## Known inaccuracies

### Sound

- **The frame rate** is 6 MHz / 127 = 47,244 Hz (round 2). Two units, matched against the ROM's own
  samples at candidate rates: the HR-16 of unit 1 (three broadband one-shots at 47,210 Hz within 10
  Hz) and the HR-16:B of SampleRadar's hits (ten at 47,250-47,280 Hz), both read 15 Hz low on the
  model's own output by the same estimator: about 47,225 and 47,275 Hz, within a cent of 47,244 either
  way and 0.75-0.85 % above the 46,875 Hz of 128 clocks. A frame of 127 clocks fits both; one fast
  resonator wouldn't put two units there. The 80C31 runs 127/6 machine cycles a frame.
- **The output stage** fits both units within 0.6 dB from 1 to 19 kHz (rounds 1-2): the hold
  capacitor taking 0.50 of each step on the HR-16 (unit 1), 0.43 on the HR-16:B (its unit); the
  buffer's gain of 1.5 and a unity-gain Sallen-Key at the parts list's 12.9 kHz (Q 0.5). Free fits:
  0.45, 12.75 kHz, Q 0.58 (unit 1, 0.54 dB RMS) and 0.44, 12.88 kHz, Q 0.49 (the :B, 0.16 dB RMS).
  Unity gain in the filter fits the :B to 0.16 dB RMS against 0.37 with the gain in it (Q 0.67).
  The two hold shares are the units' (or their recording chains'): each model takes its own.
- **Pan 2** ("1>") is a guess (-7.0 dB, half pan 1's in dB); pan 1 is unit 1's (-14.1 dB). Hard
  pans: the far side at -67 dB on unit 1 (crosstalk or the recording), off in the model.
- **The TUNE law** ((TUNE + 16)/32 of the rate, linear) agrees within about 2 % with the HR-16:B's TUNE
  run (hjIDqm-Yswo 208.9-213 s, 15 hits matched at 0.65-0.72: clipped), which can't tell it from an
  exponential law; the linear law matches the review's "down an octave, up about a fifth" where an
  exponential one over 1.5 octaves wouldn't. Waits on data: a clean TUNE run.
- **The level law** (mantissa/16 x 2^-exponent) isn't compared: the one level run (hjIDqm-Yswo
  245-247 s) doesn't show its settings. Waits on data: a level run with its values.
- **Unit 1's fourth hit** (13.04 s, a hat at pan 1) matches no ROM sound at TUNE 0 (normalised
  correlation under 0.1): a sound at another TUNE, or not the default kit's.
- **The DAC's MSB (R90's trim)** isn't modelled: the DAC is linear.
- **Output level:** one full-scale voice reaches a quarter of the DAC's 18-bit range (two bits of
  headroom), 1.1 V peak at the jack after the filter's gain: about -19 dBFS on Lemus's scale (10 V =
  0 dBFS). Not compared with a real unit's level (no calibrated recording).

### Behaviour and features

- **Not emulated:** the START/STOP footswitch (its input isn't in the key matrix, on P1, or among the
  firmware's port reads found so far); the cassette interface (TAPE OUT/IN work as a loopback for the
  self test only).
- **RECEIVE MIDI DRUM NOTES** is off after the firmware's first power-on; a new instance is a unit set
  up once, with it on (the firmware's MIDI/UTIL page 2, turned on from the panel by the processor),
  so MIDI notes play. It can be turned off on the unit.
- **The output's level** is Lemus's standard since 2026-12-16 (16.3 dB in the plugin, over the
  circuit's level above).
- At 192 kHz (found in a review, 2026-12-25): a session saved at 48 kHz can open with a few samples of old sound, as the
  resampler's ring is too short for its lead there. Goes with the speed at 176.4 and 192 kHz (the board's #241).
- **SYNC: PATTERN** (2026-12-31; `firmware.md`, "Playing patterns from notes"). A pattern another note's follows right away loses the steps in its
  last 15 ms, as the unit has to be stopped to be set to the next. During a tape save notes wait until it is done, as the panel does. POWER
  turned off as a note is held leaves the unit at that note's pattern once it is on again. SOFTWARE ERROR 01 on
  2.00 after SONG and then PATT, or as the demo song stops with the memory full, is the unit's own, notes or not. A key of the panel held down as a note begins is let go for it and pressed again after it, which the unit takes as a second press.
  The keys that count only as POWER comes on do nothing with SYNC on PATTERN. A note sets CLOCK to MIDI & INTERNAL, and it stays there: another setting (TAPE)
  has to be made again. A project saved right after SYNC leaves PATTERN under a note, or with the plugin bypassed then, can open as the note had it (playing, or at its pattern): SYNC to
  PATTERN and back puts it right.

### UX

- **The panel's scale** rests on the LCD's standard 3.55 mm character pitch (`docs/panel.md`); every
  size and position scales with it. The rear's scale is approximate (its housing taken as 245 mm).

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Unit 1: GEAR IN RACK (YouTube ei1EJjGN4DE), HR-16 | `private/hr16/reference/youtube/` | 8 dry one-shots of the default kit at its pans (6-25 s), a dry pattern; Opus | default kit (TUNE 0 presumably), levels unknown |
| Unit 2: AnalogAudio1 (uP1JhBbkThM), HR-16 | same | stock patterns, "no effects used" | the patterns' kits (TUNE unknown) |
| Synth Universe (SaUqdbrB2Jw), HR-16 | same | most sounds in patterns; heavily clipped | |
| Alesis's 1988 VHS tour (lZgXwkPrVzQ), HR-16 | same | MIX and TUNE sections under speech | VHS speed unknown |
| Nostalgic Explorer (hjIDqm-Yswo), HR-16:B | same | a TUNE run (200.9-213 s), a level run (245-247 s); clipped | |
| Synth Universe (X16M7lvimZo), HR-16 with :B chips | same | every :B sound in patterns; clipped | |
| KB6 "HR-16A" | `private/hr16/reference/kb6/` | 56 one-shots, 48 kHz 24-bit, normalised, trimmed | unknown TUNE: their rates scatter 38-51 kHz, not usable for the rate |
| SampleRadar (Future Music), HR-16:B | `private/hr16/reference/sampleradar/` | 61 one-shots, 21 loops, 44.1 kHz 24-bit, normalised | unknown |

## Budget

- **CPU:** `hr16bench`'s `kit` under 1.5 % of a core at 48 kHz (agreed 2026-11-30). Last
  measured: 1.32 % (2026-11-28, after CPU round 1; `all16` 1.67 %, `idle` 1.20 %: the 80C31 is
  nearly all of it).
- **Check set baseline:** 2026-11-28 (after accuracy round 2), golden renders `build/hr16-golden-3`;
  plugintest, host tests, corners pass; SPICE within 0.0018 dB; service checks 20/20; auval passes.

## Plan, in order

1. Pan 2 from a recording if one has it (accuracy; waits on data)
2. The START/STOP footswitch's input (behaviour)
3. The README and the plugin's text in `website/COPY.md`'s voice, before ship (ux)

Waits on data: a second HR-16's dry one-shots at TUNE 0 (the frame rate, the response); a calibrated
recording (the output level); the board's schematic (the hold capacitors and the output stage).

## Tried and dropped

## Declined

- The lid opening onto the instruction card: the card's text is the maker's, and our own wording
  in its place wouldn't be the unit; the lid stays closed (declined 2026-11-30).
- A two-stage resampler (a half-band first), to trim the output stage and resampler's 0.48 % of a
  core: it moves rounding, and the plugin is already at 1.32 % (declined 2026-11-30).

## Done

- 2026-12-31, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the stored patterns**, on the HR-16 and the HR-16:B. SYNC's list has OFF,
  HOST, PATTERN; the app has it too, OFF and PATTERN. What it does: `README.md`; what the firmware needs of it, measured: `firmware.md`, "Playing
  patterns from notes". The notes and the DAW's clock under them are shared (`host/PatternNotes.h`), the hand on the unit is the HR-16's own
  (`core/patternplayer.h`). PATTERN is a new parameter, "patterns", not automatable since it changes the latency (0.4 -> 15.4 ms); "sync" stays the
  switch it was. With it off the sound is the same to the bit (16 sessions of 11 s, hashed). It costs 0.05 % of a core. The
  checks every machine with it has are in `tests/patterns.h`. Lessons: a pick, or a program change, takes up to 295 ms as the unit moves its memory for
  editing, which playing doesn't need; and START or STOP pressed between notes is one more thing the next note has to take over from
  (now checked on every machine; the 909 failed it too).
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`,
  `host/MidiClock.h`), as every machine that waits for a bar line; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  A loop is started at its wrap also inside a block, and makes
  the same choice every time round; a stop always reaches the unit, also when the DAW changes its block size. The rules are played
  against a DAW at random in `tests/follow.cpp`, and on the unit in `lemustest_hr16`.
- 2026-12-25, fix (found in a review; unreleased): **a session opened at another rate than it was
  saved at began too slowly**: its first 40 samples or so, 96 kHz to 48. The resampler took its count
  from the old rate's place in the ring; the place comes from the count now (`core/resampler.h`,
  `setCount`). `hr16plugintest`, "at its speed from the first sample".
- 2026-12-25, fix (found in a review; unreleased): **with the DAW's bars off the clock's grid, a loop
  could stay silent for good**: its only bar line rounded to a clock past the loop's end, and the
  start waited for it every time round. The rounded one is looked at now (`host/BarLine.h`).
  `lemustest_hr16`, "a loop whose one bar line is just before its end".
- 2026-12-25, fix (found in a review; unreleased): **a long block and then a short one still left a
  one-bar loop silent some times round.** How late the start may be was taken from the short block,
  not from the one the loop wrapped in, and was lost where the start came a block later. It is kept
  from the jump to its start now. `lemustest_hr16` and `lemustest_hr16b`, "a loop of a bar at 240 BPM".
- 2026-12-25, fix (found in a review; unreleased): **a session saved at 192 kHz and opened at a
  lower rate played far too slowly**, for longer the longer it had played. The resampler had counted
  more in than its position told and made that up a sample at a time. A load drops it now
  (`core/resampler.h`, `setCount`); at the same rate it plays on as before. `hr16plugintest`,
  "opened at 48 kHz".
- 2026-12-25, fix (found in a review; unreleased): **a save in the very first block** of a session
  that fell back to its copy of the memory read the running unit. It is saved as loaded now.
  `hr16plugintest`, "saved again at once, keeps its SRAM".
- 2026-12-25, fix (found in a review; unreleased): **a loop that ends just past a bar line** (less
  than half a clock) lost that bar's first step: the bar line was taken for the loop's end
  (`host/BarLine.h`). `lemustest_hr16`, "a loop's end just past a bar line".
- 2026-12-25, fix (found in a review; unreleased): **in blocks of 4096 or more a loop of one bar was
  silent some times round.** A DAW that doesn't cut its block at the loop's end gives the next one
  well past its start, and the pattern waited for the next bar line, the loop's end. After a jump a
  start up to a block late is still on its bar. `lemustest_hr16` and `lemustest_hr16b`, "a loop of a
  bar at 240 BPM in blocks of 1 to 4096 samples".
- 2026-12-22, ux: the mouse over the panel redraws it only when the control under it changes, not at every
  move (GitHub #9: CPU up and the frame rate down while the mouse moves). The plugin test sweeps the panel
  and counts: 86 redraws in 12,348 moves on each model. Not measured on Linux.

- 2026-12-16, fix (al-drums-16 and al-drums-16b): **the LCD's dots even.** At 1x, 1.5x and 2x
  each dot was rounded to whole pixels on its own, so stems came out one pixel wide here and two
  there (3 or 4 tall at 2x); at 1.25x every dot was 2 px but each character's corner was rounded
  on its own, so the spaces between characters varied (common_gotchas.md, "Uneven LCD dots").
  Drawn by area now at 1x to 1.5x, each character from a whole pixel, in the ink a 0.55 x 0.65 mm
  dot in its 0.60 x 0.70 mm cell averages to; in whole pixels where they keep a character's width
  within a pixel (2x: 3 x 4 a dot, every character 18 px from the next), as machines/r100 draws its
  LCD. Snapshots checked at 100, 125, 150 and 200 %. View only; plugin test and auval pass.
- 2026-12-16, 0.1.3 (al-drums-16 and al-drums-16b): **the output at the level standard** (RULES.md), Chris's go.
  The plugin adds 16.3 dB after the machine (`kLevelDb`), on every output: the default kit's loudest sound now peaks at -6.1 dBFS (HR-16) and -5.9 (HR-16:B); it was
  about -22. A user had said the volume was low.
  This is model 2; a session saved with model 1 keeps its level exactly, and is saved again as model 1
  (plugintest checks both).
- 2026-12-10, fix (GitHub #9, a user's report; Chris's go, unreleased): **the panel draws nothing
  at rest**, both models. Its timer repainted the whole editor 30 times a second: CPU on the message
  thread in every open window. It now repaints the LCD (and only while the cursor blinks, at its
  1.9 Hz phase changes), an LED, a key or pad, a slider the host moved and the bar, each alone; the
  whole panel only for POWER or the ROM. Lesson: a timer compares what it draws with the last tick
  before it repaints. `lemustest_instrument --idle hr16 hr16b` checks it, and that the parts
  repainted still show what changed.
- 2026-12-07, fix: an endless tail (`getTailLengthSeconds`: JUCE's kInfiniteTail; 6 s before), for
  the next version. Its own sequencer (al-drums-16 and al-drums-16b) plays with no notes coming in,
  and a host that stops calling a plugin once its tail has passed with no notes in (Bitwig's default
  suspend, Cubase) stopped it for good unless its track was selected (found on ro-mono-303, a user
  in Bitwig). Idle, it still sleeps by itself. No sound change; a check in `hr16plugintest`, which
  passes. Not tried in Bitwig.
- 2026-11-30, release 0.1.0 beta (bit-exact against golden `build/hr16-golden-3`): before the first
  Windows build, the resampler's sample counter and saved phase and the processor's SYNC tick were
  `long` (32 bits on Windows: the `1L << 40` constants wouldn't compile, and a saved session's size
  would differ between platforms), now `int64_t`. plugintest, host tests, corners and auval pass.

- 2026-11-30, ship checks: `lemusdeadline_instrument hr16 hr16b --paced`, no block missed at 128 or
  1024 samples (worst 4.8 and 5.1 % of a block's time at 128, 5.9 and 6.0 % at 1024). `hr16bench`
  `kit` at 48 kHz: 1.32 % (the HR-16), 1.35 % (the HR-16:B), under the 1.5 % budget, agreed today.
  Both READMEs have their status, known differences and what isn't emulated.

- 2026-11-30, UX (bit-exact against golden `build/hr16-golden-3`; drawing only): the case and the keys
  as the photos show them. Reported: the panel looked unreal, the top above all. The top plate was
  drawn pale inside dark rails, a box pasted on, because its colour came from the museum photo's
  plate alone; in both photos the whole upper face (rails, VOLUME strip and plate) is one lighter
  tone down to the fold, and the lower face one darker tone. Now two faces, each shaded back to
  front as measured, the plates as seams. The hood over the display was a flat box 81 mm wide: now
  74 mm, as wide as the opening, with its lip, the shadow under it and its lit inner face. The keys'
  legends were half size (1.25 mm cap height against 2.45) and white on PLAY and RECORD: now the
  measured size, black, condensed and heavy as printed. The rear's plate keeps its colour. Measures
  in `panel.md`; plugintest, host tests and auval pass.

- 2026-11-29, UX (bit-exact against golden `build/hr16-golden-3`): VOLUME and SELECT read out on their
  0-10 scale to two decimals ("VOLUME 8.00"), the rule every machine's scale readouts now follow (a
  report on another machine: a pitch knob too coarse to tune in tenths). plugintest, host tests and
  auval pass.

- 2026-11-28, UX (bit-exact against golden `build/hr16-golden-3`; drawing only): the LCD's dots in
  whole screen pixels, as machines/qv's (a report there: the font looked uneven where pixels didn't
  line up). Each 5 x 8 dot was a rectangle at a fractional position, so at 100 %, 125 % or a resized
  window the dots blurred into uneven greys. Now drawn into an image at the screen's resolution and
  put down 1:1: same-sized dots centred in each cell where they fit with a pixel between characters
  and rows, a pixel between dots once both pitches are 3 or more, else touching dots with each edge
  on the nearest pixel; the cursor's underline and blink as before. Checked at 1, 1.25, 1.5 and 2
  screen pixels a view pixel (`hr16plugintest --panel --snapshot DIR --scale S`, new). plugintest,
  host tests and auval pass. Then, as the other machines refined it: a clear 2-pixel margin round the
  image (the renderer softens an image's outer pixels when its corner is off the pixel grid), and
  touching dots rounded from each character's own corner, so a letter is the same in every cell.

- 2026-11-28, UX round 1 (bit-exact against golden `build/hr16-golden-3`), the README's "Machine
  panels" and the shipped machines walked item by item:
  - the bar's SYNC pill reads SYNC: OFF / SYNC: HOST, its tooltip "OFF: the HR-16's own clock. HOST:
    MIDI sync, run from the DAW's transport", as the TR-909's and SP-12's (it said SYNC alone);
  - the data slider's parameter is "Select", as the panel prints it (it was "Data Slider");
  - the key list: the shared lines were there twice, and long lines were cut off: short lines now.
  Held as they are: the frame, keys, latch and Escape from host/PanelFrame.h; the sliders' drag,
  Shift, click on the slot, double-click and wheel, each with its tooltip (name and value); the keys'
  and pads' tooltips with their computer keys; pads and digits by place (host/KeyPlace.h); a warm
  plugin load, POWER on the rear booting the firmware, a session reopening the whole unit (page and
  LEDs included); the ROM prompt naming each image; parameter names as printed; OUT 2 as a stereo
  output after OUT 1; the panel measured from photos with a stated scale; brand marks only from the
  user's artwork. Snapshots: `hr16plugintest --panel --snapshot DIR`.

- 2026-11-28, CPU round 1 (bit-exact against golden `build/hr16-golden-3`): OUT 2's filters stand
  still while the host has OUT 2 off: 0.48 % fewer instructions over `hr16bench check` (19.24 to
  19.15 billion); timing within its noise (`kit` 1.31-1.32 % of a core at 48 kHz). Where it goes,
  one voice sounding: the 80C31 and the chip 0.84 %, the output stage and the resampler 0.48 %. The
  80C31 run once a frame against once for 20 s: 0.84 against 0.77 % (the per-frame calls cost 0.07
  %; batching them needs the chip's writes timestamped: not worth it). The firmware has no tight
  wait loop to skip (its program counter spreads evenly over its main loop). Fidelity-neutral
  trimming is used up: what's left is MAME's core itself (already inlined) and the resampler
  (a two-stage one would move rounding: declined). plugintest, host tests and corners pass.

- 2026-11-28, accuracy round 2 (baseline: golden `build/hr16-golden-2`; after: `build/hr16-golden-3`):
  - the frame 47,210 Hz to 6 MHz / 127 = 47,244 Hz (the HR-16:B's unit put beside unit 1);
  - the output stage's gain moved from the Sallen-Key (Q 0.67) to the buffer before it (the filter
    unity gain, Q 0.5), the hold capacitor's share 0.40 to 0.50 on the HR-16 and 0.43 on the
    HR-16:B (the model told by the firmware's banner).
  Unit 1 per hit (`tools/compare/unit1.py`): six hits now match at 0.94-0.997 (were four at
  0.80-0.92), band levels against the model -0.2, -0.3, -0.2, -0.2, +0.1, -0.1 dB (1-2 .. 16-19 kHz;
  were -0.1 .. +0.4). The HR-16:B against its unit (`tools/compare/sampleradar.py`, nine hits):
  +0.1, +0.3, +0.4, +0.6, +0.5, 0.0 dB. SPICE within 0.0018 dB on the new topology. CPU: `kit` 1.31 %
  of a core at 48 kHz (1.26 % before; the 80C31's share moves with the frame). Golden-2 against
  golden-3: -22.4 dBFS (the HR-16), -22.7 dBFS (the HR-16:B). plugintest (the sleep check by level, 2
  ms at a time: within 0.14 dB; frame-exact at the core), host tests, corners, service checks and
  auval pass. Listen: `private/hr16/reference/scenes/ab` (unit 1) and `ab-b` (the HR-16:B).

- 2026-11-28, accuracy round 1 (baseline: golden `build/hr16-golden-1`; after: `build/hr16-golden-2`):
  - the frame rate 46,875 to 47,210 Hz (unit 1's), the 80C31 kept at 1 MHz;
  - the output inverted (both units' matches are);
  - the hold capacitor's share 0.955 to 0.40;
  - pan 1's far side -12.0 to -14.2 dB (unit 1: -14.1), pan 2 -6.0 to -7.0 dB (a guess).
  Against unit 1 per hit (`tools/compare/unit1.py`, the four hits that match at a normalised
  correlation over 0.8): the recording's band levels against the model's, 1-2, 2-4, 4-8, 8-12, 12-16,
  16-19 kHz, from -1.0, -1.7, -3.9, -7.8, -9.5, -10.2 dB to -0.1, +0.3, +0.4, 0.0, +0.1, +0.3 dB; the
  polarity now matches. The pitch: the model's own tom 3 reads 47,195 Hz on the estimator that read
  the unit's at 47,210, so the unit is about 47,225 Hz and the model within a cent (the per-event
  tool's pitch column is only good to about 5 cents). CPU: `kit` 1.29 to 1.26 % of a core at 48 kHz,
  `all16` 1.66 % either way. Golden-1 against golden-2: -10.5 dBFS (the HR-16), -8.1 dBFS (the
  HR-16:B): the sound moved, as intended. plugintest (the sleep check now aligns the hits: the 80C31
  takes a note a frame earlier or later, and the hit lands at another fraction of the host's
  sample; a new frame-exact check at the core is bit for bit), host tests, corners, SPICE (0.0018
  dB), service checks and auval pass. Listen: A/B scenes in `private/hr16/reference/scenes/ab`.
