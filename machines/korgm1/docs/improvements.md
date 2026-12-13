# Korg M1: improvements

The one tracker for this machine: what is modelled, the gaps, the plan, the CPU budget, what was
tried and dropped. Item tags: **verified** (checked against the OS or its data), **hypothesis**
(structure from the OS, behaviour assumed), **behavioural** (stands in for an undecoded part).

## Target unit

M1 keyboard, OS Rev 19, the stock 2 M-word PCM, main board KLM-1266 with DAC board KLM-1261.

## What runs

- **CPU and OS** (verified): the V50 (MAME's NEC core, `tools/port_nec.py`) with its interrupt
  controller, timers and serial unit (`core/v50.*`); the OS boots to its Program screen; the 1.3 ms
  tick is TCU counter 2 on INTP2; MIDI in through the serial unit.
- **TG** (verified registers, `core/tg.*`): pitch (a 4.12 phase step at 31.25 kHz), start, loop,
  end, key on/off, from the OS's writes; address bit 20 (the PCM's upper million words) is bit 4 of
  the end address's top byte, for the whole voice (verified: those loops are seamless only so). TG II's 8-tap interpolation from IC30 (4096 phases; lane
  weights 1,1,2,8,8,2,1,1 a hypothesis, backed by every phase summing to 1226): a windowed-sinc
  lowpass, -1.5 dB at 6 kHz, -2.8 dB at 12.5 kHz, -10.5 dB at Nyquist, -70 dB at 0.6 fs.
- **VDF I/II** (`core/vdf.*`): the cutoff and amplitude ramps and the pan word (verified against the
  OS's pan table); the filter (hypothesis: two one-pole stages per chip from the chip's two tables),
  stepped twice per output sample, the chips at 62.5 kHz (fit to the real recordings).
- **MDE** (`core/mde.*`, `docs/mde.md`): the instruction set decoded from the OS. Verified by
  behaviour: EQ shelves ±12 dB exact, Hall RT60 tracking its parameter, Stereo Delay times and
  feedback, tremolo depth and rate. The frame (from word 126), the four output strobes and the
  router (serial/parallel, Out 3/4 Pan) run as the OS sets them; all four outputs exist.
- **Level** (inferred, 2026-11-25): the TG II's sum shifted right by 11 (a gain of 1226/2048), the
  buses at an eighth of a voice, the router's x4, the DACs' full scale at 0 dBFS, where the converter
  clips. Neither internal scaling is drawn anywhere; they are the highest level of power-of-two
  steps at which Korg's six demo songs stay under full scale. The measurements (`korgm1run` with
  Korg's factory dump loaded over MIDI), before -> after: the demos peak at +4.7..+7.4 -> -5.7..-3.1
  dBFS (over full scale for 22-111 ms each before); single notes (C4, velocity 100) at a median of
  -9.7 -> -20.1 dBFS; four-note chords at velocity 100 at -2.4 -> -12.9 dBFS for the programs and
  -3.5 -> -14.0 for the combinations, 17 of each over full scale before, none after (the loudest,
  Hammer, -3.5 dBFS). The TG II's shift: the PCM is normalised to full scale (1,728 samples at
  +-32767 or beyond), so 1226/1024 would overflow its 16 bits.
- **Converter** (`core/dac.h`, from the schematic): the PCM54's 16-bit mantissa and the gain range
  (x1, x0.4995, x0.2498: one of the 1 k / 499 / 499 divider's taps), so quiet signals get the steps
  of an 18-bit converter, and the taps' 0.1 % shortfall puts a small step where a signal crosses half
  or a quarter of full scale; it clips at full scale. Hypotheses: the MDE picks the smallest range
  that holds the word, truncates the mantissa and saturates it.
- **MUTE** (`core/board.h`): port 0x80E bit 0, the DAC board's output JFETs.

## Gaps (sound)

1. **VDF topology**: the two-stage filter per chip is a hypothesis; corner frequencies and the ramp
   step rate (128 steps per 650 samples) are open. The chips' rate (twice the output rate) is a fit
   to the recordings ("Reference units"), not a measurement of the chip.
   Known: the OS writes the same cutoff to both chips (two stages of one filter); tables 0/1 (the
   same in both chips) have the shape of a bilinear one-pole's coefficient, sweeping about 0-15 kHz
   at 31.25 kHz (0-30 kHz at 62.5 kHz); tables 2/3 differ between the chips. Against TubaFlugel C3
   (the one clean single-oscillator recording) the topology candidates differ by under 1 dB up to
   1.7 kHz, where its harmonics end: it settles the rate, not the topology. KORG Collection M1's
   dry notes agree the chips run faster than the output rate but can't settle the topology (its
   VDF isn't the chips'). Waits on data: dry recordings of a real unit across the cutoff range.
2. **MDE LFO unit**: the program interpolates a coarse table itself ((1-f) T[i] + f T[i+1], the
   coefficient register carrying f), and the speed (A = byte + 1, f = A x 31250 / 2^20) and depth
   match the OS's parameters. Open: H bits 3 and 4, word 71's value in the flanger, and the
   modulation scale: 256 samples per unit, confirmed for Chorus 1 against KORG Collection M1. The
   sweep is stopped at a line's start, where the behavioural LFO overshoots on the zero-delay
   flangers. Symphonic Ensemble: its slow (0.12 Hz) and fast (2.56 Hz, word A 0x56 H 0x1F) LFOs
   are right (KORG's M1 wobbles at twice each, as its taps' sums do); the open part is the exact
   LFO shapes (KORG's strongest wobble is 5.1 Hz, ours 3.5 Hz). Waits on data: the
   effects one at a time on a known input (KORG Collection M1).
3. **MDE output section**: decoded (`mde.md`): the frame starts at word 126, Q words other than the
   slot are the DACs' strobes, and words 114-127 are the router (serial and parallel, the Out 3/4
   panpots). Nothing known open.
4. **Word widths**: the MDE runs in float with a clamp; the 20-bit RAM, accumulator width,
   rounding and saturation are not modelled. The TG/VDF arithmetic is float too.
5. **DAC board** (KLM-1261): the converter (16 bits, three ranges), the sample-and-holds and the
   4-pole filters are modelled (dac.h). Open: the PCM54's own linearity and the divider's 1 %
   tolerances (a unit's spread; the printed values are used), the MDE's rounding and its choice of
   range.
6. **Output level**: inferred from Korg's demo songs ("Level"), not measured: the TG II's shift and
   the VDF II's alignment are not drawn. Waits on data: a real M1's output at a known setting
   against its clipping point (KORG Collection M1 if it models the converter).

7. **Overdrive and Distortion** (effect types 21, 22; hypothesis, one constant fitted): decoded
   (docs/mde.md, "The sign step"). The program's plain words build a polynomial soft clipper, and
   the special words make it symmetric: an H 4 word latches its operand's sign, an H 8 word
   multiplies its operand by it (H C does both), so the clipper works on |x| and the level word
   puts the sign back. One constant is fitted to KORG Collection M1: up to the level word the
   slot runs with its limit 22 times under the data path's (CR's scale follows it). Raising the
   input instead puts the wet/dry level 26 dB off. A 4-bit shift in the H 4/H 8 words would be the
   same thing at 16, which would need our bus 2.8 dB higher to drive it as hard (gap 6). Against KORG (Voices through
   each alone, 15 notes): harmonics within 0.58 / 0.53 dB rms, wet/dry level within -0.30 / -1.40
   dB with no output level fitted; the slot alone matches KORG's waveforms to -37 / -46 dB
   (per note at velocity 64 and up, -41 to -52). PickGuitar 2.4 dB and DistGuitar 2.9 dB from
   KORG's factory renders, both symmetric like a real M1's (skew +0.07 / -0.07; the real
   recordings +0.00 / +0.02). Waits on data: what sets the factor of 22 (a real M1's output at a
   known setting would settle it with gap 6).

## Gaps (behaviour)

- The 61 keys play into MIDI IN (the SCAN chip at 0x800, which reads the real keyboard and its
  aftertouch, is not decoded); the panel's own keys, VALUE slider and joystick go through the OS.
- INT and CARD: their matrix positions (row 0, columns 2/3) follow the mode keys' order; without a
  card neither does anything visible, so they are unconfirmed. Their lamps never light (the photo
  shows INT lit): not found in the port C rows.
- The joystick's Y axis: up is the high ADC value (hypothesis; programs pick its destinations).
- The card slot (PE3) reads as a card present (so the OS skips its card wait).
- MIDI THRU, the pedal and damper jacks (MIDI CC 64 does the damper), PHONES.

## Reference units

`tools/compare/notes.py`: 14 single notes from freewavesamples.com (source not stated;
peak-normalised, effects on, velocity and key time unknown), 7 of them factory programs. The files
are named by the pitch heard: on the four programs whose oscillators are at 16' (Angels,
Digital 5, Harpsicord, WindBells) the key played was an octave above the name. The first
comparison played the named key, and those four came out "darker" (centroid 163-1938 Hz against
278-4183) because the OS picks the zone an octave down there.

Since accuracy round 2 (2026-11-25), at the right keys, as the rms difference of the energy around
harmonics 2-16 (dB, at the velocity of 40/64/100/127 that fits best), with the VDF stepped once /
twice per output sample: TubaFlugel 2.5 / 0.6, Harpsicord 7.7 / 0.8, Drop 6.2 / 4.7, Digital 5
2.6 / 2.5, Angels 0.6 / 0.8, WindBells 1.8 / 1.9, Nimbus 4.2 / 5.3 (two voices with their own
cutoffs and a +-20 cent vibrato). Pitch: TubaFlugel +0.8, Drop -0.5, Angels -0.3, Harpsicord +0.1,
Digital 5 -7.4 (its detuned second oscillator), WindBells -2.0, Nimbus +20 cents (the tracker takes
one oscillator of a double program with vibrato). An independent fit (picofacem1's notes, against
recordings of Pan Wave and RockGuitar) also found the VDF at twice the output rate.

**KORG Collection M1** (2026-11-25, KORG's software M1, demo; a reference, not the hardware: its VDF
uses its own cutoff law, not the chips' tables). `private/tools/kchost` keeps one instance open (the demo
restores no saved state, so Program mode is clicked once in its window; a session lasts about 20
minutes) and renders jobs from it; the IFX switch, set after each program change, takes the
effects out. Its program order is the factory one (88 of 100 match ours by sound; the rest are
similar sounds). `private/tools/compare/kc.py`, renders in the private folder (`kc/`):
- VDF, 256 dry notes (88 programs at C2, C4, C6) against ours with the VDF stepped once / twice /
  three times a sample: rms difference of harmonics 2-24, median 7.1 / 2.4 / 2.8 dB; ours minus
  KORG at 0.8-1.6 kHz -5.1 / -1.2 / -0.2 dB, at 3.2-6.4 kHz -11.8 / -3.2 / -1.3 dB. KORG agrees the
  chips run faster than the output rate; between two and three steps the real recordings decide
  for two (Nimbus 5.3 / 10.3, Drop 4.7 / 6.0, Digital 5 2.5 / 2.9 dB), and KORG's M1 probably
  leaves out the TG II's kernel (-1.5 dB at 6 kHz), which would account for much of its extra top.
- Effects' modulation depth (how far a held C4's harmonics are smeared, Hz, at harmonics 2/4/8/12/16):
  Chorus 1 confirms 256 samples per unit of MOD (Voice Wave: KORG 1.7/3.9/6.8/12.2/16.0, ours at
  256 1.8/3.4/7.3/12.6/15.6, at 32 0.7/1.1/2.1/3.8/4.3; Organ 2, Soft Horns, Pan Wave, Lore,
  Symphonic agree likewise). Symphonic Ensemble does not: ours is far wider at either scale (Pipe
  Organ: KORG 1.0/2.4/3.8/7.4/15.8, ours 5-60), a gap of its own (Gaps, 2).
- Level: KORG's M1 clamps its own output at 0 dBFS, after its mixer and master volume (with the
  master at half, a chord that clamps at full no longer does), so it says nothing about where the
  M1's converter clips; the level stays as inferred ("Level").
- Overdrive and Distortion: PickGuitar and DistGuitar rendered wet and dry (keys 40/52/64,
  velocity 64/127, a chord), for decoding the effects chip's special unit against.

Otherwise: free recordings of real units (factory programs, all with effects) are listed in the
private research notes.

## CPU budget

`build/korgm1/korgm1bench private/roms/korgm1 time 5` (Apple M-series, one core, 2026-11-30,
after CPU round 2): sixteen voices (p00-busy16-48k) 2.9 %, idle 1.6 %. Budget: **3.5 % of a core
at 48 kHz** for p00-busy16-48k (was 5 % at 4.1 %).

## Plan

**Decision: an endless tail.** The plugin lets the M1's own sequencer play (no notes coming in), so by
RULES.md, "The shell", `getTailLengthSeconds()` should return infinity (JUCE's kInfiniteTail; 12 s
now): Bitwig's default suspend and Cubase stop calling a plugin once its tail has passed with no
notes in, except on the selected track. But the M1 doesn't sleep by itself yet, so with an endless
tail those hosts would never suspend an idle M1 either. Left at 12 s on 2026-12-07 (the other
machines with a sequencer got the endless tail then): either with the cost, or once it sleeps.

1. Accuracy (optional, waits on data): Overdrive and Distortion's internal level (gap 7), fitted
   at 22. Settles with the output level (gap 6). The 03R/W's Distortion is no witness yet: its
   signal dies in its resonant filter, before the special words (docs/mde.md).
3. CPU (under budget, optional). By the profile after CPU round 2 (busy workload):
   - The MDE, 35 %: the words off the short path (LFO, register coefficient, latches, strobes; 27
     of Universe's 128) take the general path's branches, and the LFO's table is a cosine per word.
   - MAME's V50 core, 18 %, of which the bus's virtual call for every byte is about 5 %.
   - The resampler, 11 % (96 taps, two inputs per M1 sample).
   - The V50's 16-cycle slices, 9 %.
   - The VDF, 11 %, including its steps for voices that are off (about 4 %).
   - TG II, 8 %.

## Done

- 2026-12-12, POWER boots in real time (ux): POWER on reused the load's path, which runs the OS's
  start-up (`Machine::boot`, 2.6 s) before the unit is handed over, so the unit came back at once on
  its Program screen. POWER now only resets the board, and the audio thread runs the start-up: the
  boot screen (KORG Music Workstation M1) from 0.05 s, then the Program screen on program 00 at
  2.07 s (2.11 s with notes coming in), the output exact zeros until then though notes come in all
  along (the first is heard at 2.05 s). A plugin load and a session reload still boot ahead (a load
  is not a power-on), and so does a new unit's first start: Korg's programs go in once the OS has
  started, and only a load makes a new unit (POWER always has the battery RAM). Keys held through
  POWER on are down from the reset, since the switches are set before each block runs; no power-up
  combination is modelled. korgm1plugintest checks the times, the silence, that it then plays on
  program 00, and that a load shows the Program screen in its first block. The paced deadline test
  can't drive POWER, so the plugin test times the start-up's blocks: the slowest is 5 % of its time
  (thread CPU time, 480-sample blocks at 48 kHz). On its own workload the paced test misses none
  (worst 5.3 % at 128, 11.5 % at 1024). Golden renders `build/korgm1-golden-12` exact (the core is
  unchanged); host test and auval pass.
- 2026-12-10, fix (GitHub #9's check; Chris's go, unreleased): **a parameter the host moves now
  shows.** The panel already drew nothing at rest, but the timer looked only at the LCD, the lamps,
  the sliders' A/D readings and POWER: CONTRAST or a slider's parameter moved by the host or a
  session load left the panel as it was (the new stale-pixel half of the idle check: 8030 stale
  pixels over the LCD band). A parameter change now repaints the whole panel. `lemustest_instrument
  --idle korgm1` and korgm1plugintest pass.
- 2026-11-30, released as ko-digital-1 0.1.0 beta (tag ko-digital-1-v0.1.0): macOS universal
  (AU, VST3, standalone; auval on arm64 and x86_64) and Windows x64 (VST3, standalone; the public
  tag's clang-cl build and host test passed). Before it: the README's status, NOTICES for MAME's
  NEC core and the V50's peripherals, `korgm1mdegain` without M_PI (MSVC), and
  `korgm1plugintest --snapshot ... --clean` for the website's shots.

- 2026-11-30, UX round 2 (bit-exact against the golden renders): CONTRIBUTING.md's UX list and
  RULES.md, item by item. Fixed:
  - System exclusive that isn't Korg's (0x42) no longer reaches MIDI IN. Logic and GarageBand
    send about 420 bytes of tuning at every Play, which held the first notes back 134 ms. The
    plugintest checks the first note's time with and without it (189.2 ms both).
  - Nothing allocates on the audio thread for MIDI or the LCD:
    - MIDI IN's queue is a fixed 256 KB ring (a whole factory dump fits).
    - MIDI OUT's buffers are swapped pairs that keep their memory.
    - The block's MIDI OUT list and a mono output's right side are sized ahead.
    - The LCD's text (for the tests) is built from the panel's codes when asked, not as two
      strings a block.

  These hold:
  - The panel frame from `host/PanelFrame.h`: the bar, held keys, the key list, keys by place.
  - The controls: drag, Shift, the wheel, a double-click on MASTER VOLUME, tooltips.
  - The unit's life: a load is warm (the OS boots at construction), POWER boots, a session keeps
    the whole board.
  - Readouts and typed text, with the round-trip test.
  - Outputs 3/4 leave the main mix alone, so a stereo bus there is fine.
  - The shell releases notes held across a host's bypass.
  - MIDI goes into the serial port at 31,250 baud, and only once the OS has read the last byte.

  Checks: plugintest, host test, corners, paced deadline (worst 7.5 % at 128, 12.2 % at 1024,
  none missed), auval.
- 2026-11-30, CPU round 2 (bit-exact against the golden renders, build/korgm1-golden-12, all
  seven workloads). The OS runs the TCU's counter 1 as the SCU's clock (mode 3, reload 4, a
  toggle every two TCU clocks: 7.5 M edges each way in the 12 s busy workload), and each edge set
  the ICU's lines again. Changes:
  - The ICU skips its update when a line stays where it was: every call that changes its state
    ends in one already.
  - Counter 1's square wave is stepped in one go, not clock by clock.
  - A run of TOUT1 edges with the SCU idle and TOUT1 not on IR2 takes one interrupt update:
    nothing between the edges changes what it reads.
  - The timer calls the V50 through an inlined handler, not a `std::function`.
  - The MDE's short-path words jump once on their shape (operand, op, write), not through a
    branch per field: the biggest single gain.
  - The resampler's history is a ring written twice, not a rotated vector.

  Busy (p00-busy16-48k): 13,051 M -> 9,666 M instructions, 2,544 M -> 1,654 M cycles (-35 %),
  4.1 % -> 2.9 % of a core. Idle: 5,590 M -> 3,691 M instructions, 1,074 M -> 711 M cycles,
  2.5 % -> 1.6 %. Paced (`tests/deadline.cpp`): the worst block is 7.0 % of its time at 128
  samples and 12.1 % at 1024, and none is missed. Checks: corners, plugintest (with MIDI OUT, the
  SCU's busy path), host test, auval.
- 2026-11-29, ux: MASTER VOLUME's readout (the panel's and the host's) and the rear CONTRAST's
  show their 0-10 scale to two decimals, as every scale readout does (CONTRAST's host text too, on
  the same scale; the parameter stays 0-1, which saved sessions hold). VALUE keeps the 8-bit
  count the OS reads. No test compares the text. Checks: plugintest, host test, auval.
- 2026-11-28, ux (bug fix): the LCD's dots are whole screen pixels. Each dot was a float
  rectangle at a fractional position, so at 100 %, 125 %, a resized window or the close-up's
  zoom the dots blurred into uneven greys. They now go into an image at the screen's
  resolution, put down 1:1:
  - Where same-sized dots within a fifth of the pitch fit (the close-up at 150 % and 200 %,
    the whole unit at 125 % and 200 %), every dot is the same size, with a pixel between dots
    from a 4-pixel pitch.
  - Elsewhere (the close-up at 100 % and 125 %, the whole unit at 150 %) the dots touch, rounded
    from each character's corner, so a character looks the same in every cell, and a character
    is at most a cell less a pixel wide, so a pixel always stays between characters (at a pitch
    near 1.3 pixels, e.g. the whole unit at 140 %, neighbours touched).
  - Under a pixel a dot (the whole unit at 100 %) they go down by area, as before.

  The image has a clear margin, since the renderer softens an edge that doesn't start on a whole
  pixel. The plugintest's `--snapshot` takes `--scale S`; checked at 1, 1.25, 1.5 and 2 in both
  views. Sound unchanged. Checks: plugintest, host test, auval.
- 2026-11-28, accuracy: Overdrive and Distortion decoded, in place of the fitted curves. The sign
  step (H 4 latches the operand's sign, H 8 multiplies the operand by it) makes the program's
  own soft clipper symmetric. Up to the level word the slot's limit sits 22 times under the data
  path's, the one constant fitted to KORG. src 3 there is the held table value (1), and the b10
  words that add a product's low part are 0. Against KORG (15 notes each): harmonics, Overdrive
  2.63 -> 0.58 dB rms and Distortion 1.06 -> 0.53; wet/dry level -0.02 -> -0.30 and -0.01 ->
  -1.40 dB, now with no level fitted; the slot alone, waveform residual -22.2 -> -36.8 and
  -37.5 -> -45.8 dB; PickGuitar 3.6 -> 2.4 dB and DistGuitar 2.9 -> 2.9 dB from KORG's factory
  renders, both still symmetric. Golden renders exact (no workload uses them). CPU: bench
  unchanged (busy 3.9 %); a drive slot's words take the general path. Checks: corners,
  plugintest, host tests, auval.
- 2026-11-25, accuracy: Overdrive and Distortion play (they passed the sound through). The words
  before the level word are a curve fitted to KORG Collection M1 (Voices through each alone at
  drive 80, velocities 16-127, three keys; the effect set by hand in KORG's window), the gain
  following the OS's drive law; the program's level, EQ, mix and output delays run as built.
  Harmonics against KORG: Overdrive 24.8 -> 2.6 dB rms, Distortion 33.6 -> 1.1 dB; wet/dry level
  within 0.02 dB; the factory PickGuitar 15.6 -> 3.6 dB, DistGuitar 11.1 -> 2.9 dB. Golden
  renders exact (no workload uses them) but progchange-48k (as before). CPU: busy 13,133 M
  instructions. Checks: corners, plugintest, host tests, auval.

- 2026-11-25, accuracy (KORG Collection M1, Voices through Symphonic Ensemble alone at depth 99):
  two of its three taps lost their linear interpolation. The word adding a tap's second sample
  (ACC += f x MR) also carries the next LFO block's phase offset (H 2), and the interpreter zeroed
  every b10 coefficient on such words; now a b10 on a delay read is always the read's fraction.
  The level stepped each time a delay crossed a sample: 23-25 dB of junk above 300 Hz (ours -14.3 /
  -22.7 dB at 0.3-2 / 2-20 kHz re the whole, KORG's -34.8 / -42.3, now ours -34.9 / -46.0), which
  read as a 6-10 times too wide pitch wobble (now 5-7 Hz, KORG's 3.3-11.5). Golden renders exact
  but progchange-48k (-20.3 dB: it passes Symphonic Ensemble programs). Checks: corners,
  plugintest, host tests.

- 2026-11-25, accuracy against KORG Collection M1 (Reference units): the VDF at two steps a sample
  kept (KORG agrees it runs faster than once; the recordings prefer two to three); Chorus 1's
  modulation scale (256) confirmed; Symphonic Ensemble found too wide (Plan); KORG's M1 has no
  converter clip to calibrate against (the level stays). Tools: `private/tools/kchost` (one live KORG M1
  instance rendering jobs), `korgm1run --dry`, `private/tools/compare/kc.py`. Golden renders exact.

- 2026-11-25, accuracy (decided: the level from the demos): 10.5 dB lower (the TG II's 1226/2048,
  the buses at an eighth of a voice) and the converter clipping at full scale. Korg's demos peak at
  -5.7..-3.1 dBFS, none of the factory programs or combinations clips on a four-note chord at
  velocity 100 ("Level"); sixteen notes at velocity 127 still clip, as they would on the unit.
  Golden renders: the level moves everywhere. CPU unchanged (13,220 M instructions).

- 2026-11-25, accuracy: the DAC board's MUTE (port 0x80E bit 0, from the OS's writes: it mutes
  from power-on until the first program's effects are in, and for the ~65 ms of every effect-program
  upload; the JFETs F1-F4 after the filters). Before it, an effect change mid-note (a program change,
  or a song changing programs) let the half-written effect program through: a ~20 ms burst to the
  MDE's saturation (+12 dBFS) in each of the factory demo songs. Sessions keep it (state version 2;
  version 1 loads unmuted). Golden renders exact but progchange-48k (-12.2 dB, its muted gaps).
  `korgm1run`: events in time order (a note-off was pushed before later notes' note-ons, so chords
  sounded one note at a time), `--syx` (a dump into MIDI IN) and `--ram` (a RAM image at power-on).

- 2026-11-25, fix (heard in the A/B): Nimbus had a burst in its release, once per sweep of its
  Cross Flanger (about 20 dB over the tail, 2.7 s after the note). The behavioural LFO took the
  zero-delay flanger's read up to ten samples below its line's start, into the EQ's state cells.
  A modulated read now stops at the line's start (`docs/mde.md`); it binds only on the zero-delay
  flangers (Nimbus, MagicOrgan, Stratos). Golden renders exact but progchange-48k (-32.7 dB, it
  passes Stratos). CPU +0.1 % instructions.

- 2026-11-25, accuracy round 2. (1) The "brightness gap" was the comparison's keys: the
  recordings of the four 16' programs were played an octave above their names (`notes.py` fixed;
  the A/B scenes too). (2) The VDF chips step twice per output sample (the chips at 62.5 kHz,
  input held), from the recordings: harmonics 2-16 of TubaFlugel 2.5 -> 0.6 dB rms, Harpsicord
  7.7 -> 0.8 dB; Nimbus 4.2 -> 5.3 dB (see "Reference units"). (3) The converter: the PCM54's
  16-bit mantissa and the three gain ranges from the schematic. A sine below -6 dBFS: noise and
  distortion -113 dBFS (a plain 16-bit converter: -101); above it the 0.1 % short taps give
  -75 dBFS; the gain below a quarter of full scale is -0.009 dB. Golden renders: the VDF moves the
  sound (-3.8 to -21.9 dB difference by workload), the converter alone -65 dB. CPU:
  p00-busy16-48k 12,694 M -> 13,201 M instructions (+4.0 %: the VDF 3.9, the converter 0.1),
  3.8 % -> 4.1 % of a core. Checks: corners, plugintest, host tests, auval.

- 2026-11-25, accuracy: TG II's 8-tap kernel from IC30 replaces linear interpolation. CPU: the
  13 s six-note workload 0.49 → 0.50 s. Sound: highs above 6 kHz down 1.5-3 dB, images above
  Nyquist down 70 dB (linear left them at -10 to -20 dB).

- 2026-11-25, accuracy: MDE frame from word 126, output strobes by Q, the router run as the OS
  sets it (was: words 114-127 run as if the frame started at 0, effects summed by their output
  addresses). Fixes Stratos (a DC lock at full scale) and gives effect 2 its stereo input. Bus scale
  1/4 and DAC full scale 0 dBFS replace the 0.18 output gain. CPU unchanged (bench).
- 2026-11-25, sleep: once every voice is silent, the outputs under -120 dB for 100 ms and the MDE's
  memory under -120 dB, the sound chips stop (exact zeros) and the V50 runs on; idle costs 2.5 %.

- 2026-11-25, behaviour: the LCD's two-line address wrap (0x27 to 0x40, 0x67 to 0x00; the OS writes
  a screen as one 80-character stream), and its reads once per E pulse. The Program page reads as on
  the unit after a program change.
- 2026-11-25, sessions: a session keeps the whole board (V50 registers and peripherals, the TG, VDF
  and MDE registers, the LCD, the RAM; not the MDE's delay memory) and a load carries on without a
  boot: on the program, page and mode it was on. Older states (RAM only) boot with their RAM.
- 2026-11-25, check set: `korgm1plugintest` (boot, playing, sleep, sessions bit for bit, no
  preload, 30 s random MIDI stress, mono, `--snapshot`).

- 2026-11-25, accuracy: the TG's address bit 20. Programs whose samples are in the PCM's upper
  half played the lower half's data from their start and ran past their loop (TubaFlugel C3 at
  ~500 Hz; now 130.77 Hz against the recording's 130.71). CPU unchanged.

- 2026-11-25, phase 5 panel: `docs/panel.json` measured from a straight-on photo (Commons,
  CC BY 2.0; 1.887 x 1.862 px/mm from the body's 1058 x 356 mm; `tools/panel/measure.py`), drawn at
  1.5 px/mm: 34 panel keys through the switch matrix (decoded by pressing each position and reading
  the LCD: digits rows 4/5, UP/DOWN and cursor A-D row 2, E-H and PAGE -/+ row 6, BANK HOLD,
  COMPARE, REC, START/STOP row 3, the mode keys rows 0/1), their lamps from port C (rows E, 5, 3 by
  the low nibble, four lamps in the high one), VALUE on ADC 5, the joystick on ADC 0/1 (X bends
  +-2 semitones), MASTER VOLUME, the 61 keys, the brand marks as artwork places.

- 2026-11-25: outputs 3 and 4 as the plugin's two optional mono buses (off until the host turns
  them on; outputs 1/2 bit-identical either way). `korgm1corners`: every factory program under 16
  notes at velocity 127, MIDI notes 0 and 127, velocity 1, bend, joystick and mod wheel at their
  ends, VALUE at both ends, a program change every 50 ms, idle zeros: all pass at 44.1 and 48 kHz
  (worst peak +12.4 dBFS, Drum #3 at the MDE's saturation).

- 2026-11-25, accuracy: the DAC board's sample-and-hold and two Sallen-Key low-passes per output
  (from the schematic: 10 k, 10 k, 1 nF, 470 pF; f0 23.2 kHz, Q 0.73), as an FIR at 62.5 kHz on
  the zero-stuffed stream (within 0.07 dB of the board's response to 20 kHz, its images included),
  then the resampler from 62.5 kHz. Sound: -1.6 dB at 10 kHz, -4.7 dB at 15 kHz, and the images of
  the top octave at 15.6-21 kHz (a 14 kHz tone's image at 17.25 kHz about 4 dB under it), where the
  resampler took everything above 14 kHz away before. CPU: busy 3.9 % (unchanged).

- 2026-11-25, accuracy: Overdrive/Distortion bypassed (see the gap): PickGuitar (74) and
  DistGuitar (14) held a constant tone (-12 / -4 dBFS) from before their first note. Bench golden
  renders exact (no workload uses them).

- 2026-11-25, UX round 1 (bit-exact against the golden renders): REAR in the bar shows the rear
  panel measured from a second photo (Commons, CC BY 2.0; 1.852 px/mm, docs/panel.json "rear"):
  POWER (off stops the unit, silent with the LCD dark; on boots it from its memory, on program 00
  as the OS does; a session keeps it), the LCD's CONTRAST trimmer (a non-automated parameter: low
  fades the characters, high shows the unlit dots), the jacks with what each is connected to, the
  rear M1 and KORG marks as artwork places. The parameter is named Master Volume, as printed; the
  sliders take the wheel. Checks: plugintest POWER, host tests, auval.

- 2026-11-25: MIDI OUT (the serial port's bytes, as messages, at the sample they left on: a
  program picked on the panel goes out as a program change; the sequencer's playback too), and the
  standalone app (the M1 has its own sequencer). Golden renders exact.

- 2026-11-25: the artwork places' list moves to `plugin/ArtworkPlaces.h` (the driver and the
  tools share it); `korgm1plugintest --snapshot` draws the places' files from the private folder
  (`korgm1/artwork/<place>.svg`) when they are there.
- 2026-11-25, UX (decided: close-up by default): the panel opens on a close-up of the controls
  (MASTER VOLUME to the numeric keys and the keys' upper half, 675 x 227 mm, 1.57x), since the
  whole 1058 mm body left the LCD's characters about 4 px tall. WHOLE UNIT in the bar shows the
  whole unit (the joystick, all 61 keys); REAR is unchanged. Golden renders exact; plugintest
  `--snapshot` takes `--whole`.
- 2026-11-25, UX: the LCD is drawn from the HD44780's character ROM (MAME's hd44780_a00.bin, now
  a required ROM; the OS's 0x7E is A00's right arrow, as in "Tr2 --> Tr1"), dot by dot as CGRAM
  was; the IBM Plex Mono stand-in is gone. Golden renders exact; plugintest, host tests, auval.
- 2026-11-25, text (bit-exact against the golden renders): the README now follows
  website/COPY.md and describes the panel as it is (it still said "the LCD only"). The MIDI OUT
  jack's tooltip said "not connected" although MIDI OUT works, and now names the plugin's MIDI output.
  The joystick and REAR tooltips are reworded. The DAC response's float compare is gone (no warning).
- 2026-11-25, CPU round 1 (bit-exact against the golden renders): the V50's timer steps a
  counter by a whole slice when no event falls in it; the MDE takes a short path for its plain
  words (no LFO, latch, strobe or register coefficient). Instructions (`/usr/bin/time -l
  korgm1bench run`): p00-busy16-48k 13,762 M -> 12,694 M (-7.8 %), idle 5,617 M -> 5,446 M. Time:
  busy 3.9 % -> 3.8 % of a core, idle 2.6 % -> 2.4 %. Left, by the profile: the MDE (now about a
  quarter), the V50 core (13 %), its interrupt update each 16-cycle slice (about 1.5 %; skipping it
  when nothing changed would need care: the core takes a pending interrupt on every call), the
  resampler (5 %), the VDF ramps (4 %).

## Tried and dropped

- Overdrive and Distortion, plain rules (2026-11-27): a half-wave soft clipper, against KORG's
  symmetric waveforms and a real M1's (docs/mde.md).
- Overdrive and Distortion, the sign step with the input raised 22 times instead of the limit
  lowered (2026-11-28): the harmonics fit, the wet/dry level comes out 25-26 dB high.
- MDE operand from the previous word for all fields (`tools/mde/mdesim2.py`): gave delay echoes but
  broke the EQ and the reverbs; the OS's own patching pairs operand and coefficient in one word.
