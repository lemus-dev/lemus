# Matrix-1000: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription and the comparisons with the real
units found it (`docs/circuit.md`, `docs/model.md`), and what is planned. "Real" is the black-faced
Matrix-1000 of mBGFXwXAOKQ unless it says otherwise.

## Known inaccuracies

### Sound

- **Brightness per patch.** `tools/compare/notes.py` (2026-11-27, with each note's velocity set to
  match its level, round 1), harmonics 2-8
  against the fundamental, ours minus real, median over each clip's notes (60-350 ms after each
  onset): patches 235, 241, 420, 422, 237, 247 within about 2-5 dB; 250 brighter by 13-20 dB; 274
  and 248 brighter by 5-10 dB in harmonics 5-8; 431 darker by up to 16 dB. Over all ten clips the
  median is within 2.7 dB in every harmonic. Ruled out: the transposition of each patch (basic-pitch
  hears ours the same way), the players' velocities (fitted per note by level: 250 and 431 moved
  under 3 dB). The outliers are patches whose sound hangs on what the recording doesn't show: 250's
  filter and VCA follow the keyboard through the tracking generator (an octave error in the
  transcription moves it), 431's resonance follows Lever 3 and 248's envelope 2 release Pedal 2 (MIDI
  controllers whose values on the player's keyboard are unknown). Waits on data: recordings with the
  patch's controllers known, or of init patches. Not yet separated: the filter's cut-off law and its tracking (the
  filter calibration's targets fix six points, the slope between them is the chip's), the cells'
  input level (their saturation), the waveshaper's corners, the transcription's octave errors.
- **The cells' input level.** Chosen (a unit wave is 2 V_T p-p at the cells), not measured; it sets
  how hard full-level patches drive the filter. A recording of an init patch at full level across
  resonance would settle it (the Matrix-6R sweep KTdu598JMXo holds 0-127 of VCF FREQ at one patch).
- **Noise above 4 kHz.** Against freesound 835192 (a Matrix-1000's noise oscillator, filter open; MP3
  preview), relative to 1 kHz: real 0, -1.5, -4.8, -9.6 dB at 50 Hz, 4, 8, 12 kHz; ours 0.3, -2.3,
  -8.1, -14.8. The rest of ours' drop is the filter: VCF 127 with no keyboard tracking puts the
  cut-off at 17.2 kHz on the model (the firmware's extrapolation above its calibrated points on the
  chip's typical -0.50 V/oct). Waits on data: the clip's patch settings (tracking, note).
- **Spread.** Every CEM3396 is typical (the data sheet's ranges are wide: the filter at 0 V from 500
  to 980 Hz, the resonance threshold 3.5-4.5 V); the calibration takes most of it out on a real unit.
  The mixer's centre is typical too (0 V): the recorded unit's Mix 31 tilt (2.1 dB toward DCO 2,
  fitted from scene 364's comb) is the board's, R732 at 2.49k putting the DAC's bipolar zero at code
  2056, so Mix 31 sits at -57 mV, 2.3 dB (Done, 2026-12-12).
- **The DCOs' relative phase in the A/B scenes.** The firmware carries each voice's DCO phase across
  notes, so a clip's starts from what the unit played before. Scene 364 (patch 235) has it fitted
  (`tools/compare/notes.py --fit-history`, about 1,500 renders a clip); the other nine start from
  power-on, so their two DCOs' combs (most of these patches detune DCO 2) sweep at other times than
  the recordings'.

### Behaviour and features

- **Patches 000-199.** A factory unit had banks 0 and 1 loaded; with the optional
  m1000_banks01.syx a new unit receives them through MIDI IN at its first start (cached as
  factory-r2-patches.ram); without it banks 0-1 start blank (patch 000 silent).
- **Below 30.52 Hz** the DCO counters (16 bits on E) run out: the firmware's floor, as the unit.
- **Not emulated:** the power supply, memory protect's hardware (none on this unit: Ext. Funct. 6 is
  the firmware's), the rear panel view.

### UX

- No rear view: the rear has MIDI In/Out/Thru, the audio out and AC, nothing to set.
- A session reopens through the firmware's start from the battery RAM: the unit comes back on its
  patch in Patch mode (a mode left in Channel or Ext. Funct. isn't kept), as machines/xpander's.
  Keeping the CPU's whole state across a session would make it exact.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Matrix-1000, black face (mBGFXwXAOKQ) | `private/matrix1000/reference/youtube/mBGFXwXAOKQ` | 22 patches, ROM 235-431 among them, mono, direct | patch numbers on the display |
| Matrix-1000 (KE2MGqazzjI) | `.../KE2MGqazzjI` | patches 100-230 in order | patch numbers; audio source unknown |
| Matrix-1000 (AAgEEu-jTXo) | `.../AAgEEu-jTXo` | about 27 patches of bank 1, dry | patch numbers (RAM: the owner's) |
| Matrix-1000 (ljmocXWNVR4) | `.../ljmocXWNVR4` | ROM patch 696, chords | patch number |
| Matrix-6R (KTdu598JMXo) | `.../KTdu598JMXo` | VCF FREQ swept 0-127, envelope edits, dry, mono | values on the display |
| Matrix-6 (gzVSwz7uT6M) | `.../gzVSwz7uT6M` | factory patches, dry | patch numbers |

## Budget

- **CPU:** `matrix1000bench`'s chord6 under 10 % of a core at 48 kHz. Last measured: 9.0 %
  (2026-12-13, the analog side at 2x; idle 2.5 %, busy 7.3 %, resonant 11.5 %).
- **Check set baseline:** 2026-12-13, golden renders `build/matrix1000-golden-9` (the analog side at 2x,
  calibrated by the firmware at 2x, warm-up cache r3); service checks 3/3 (calibration passes, DAC
  zero, tuning C2-C7 within 0.12 cents); SPICE suite 6/6; corners 38/38 (no retried solve); host test
  and plugintest pass; paced deadline at 128 and 1024 none over (worst 17.9 % and 37.7 %); auval passes.

## Plan, in order

No cpu item left that keeps the sound bit-exact: what's left is the model (the filter's solve and
its five tanh, about half the time; the converters, about a tenth; the 6809, about a twelfth; the
S&H cells' relaxing, the noise and the output stage inside the machine's loop). The filter's tanh
was tried as a rational fraction (Tried and dropped, 2026-11-27): no gain.

Waits on data: the outlier patches' controller states; an init patch at full level across
resonance (the cells' input level); the noise clip's patch. The Matrix-6R sweep (KTdu598JMXo) tests
the firmware's map of VCF FREQ more than the chip (the calibration fixes six points); kept for when
the filter's scale is in question.

## Tried and dropped

- 2026-11-27, CPU: a better first guess for the filter's Newton: nothing to cut, the secant guess
  already converges in 1.20 iterations a solve on average (four notes of patch 235); the solve's cost
  is its five tanh. A rational tanh (Lambert's fraction, 7 terms, clamped at 5) in their place: no
  gain (chord6 15.3 % either way: libm's tanh is as fast) and the resonant workload's self-oscillation
  diverges in phase (its difference 0.1 dB under the peak); the other workloads stayed bit-exact at
  the output. Dropped, reverted.

- 2026-11-27: the patches' brightness compared with velocities from basic-pitch's amplitudes: the
  players' velocities are unknown and most patches route velocity to the VCA; replaced by
  velocities fitted to each note's level.

- 2026-12-12, scene 364: a reset of the DCOs at each note (to fit their phase): there is none, the
  firmware carries the phase on (a pause of DCO B before the first note changed nothing). A re-strike
  hidden in the transcription's tied note (a fresh voice: rotate mode): every time 0-2.2 s fitted
  worse than the tied note. Mix 32 or 33 without the history: worse, the comb was out of line. A
  general fine-structure measure (1/24-octave bands less their neighbours) for the history: 0.98 for
  every history, blind to the notches; replaced by the held note's harmonics against their neighbours.

## Declined

## Done

- 2026-12-25, sessions (found in a review; bugs): two loaded at once from two threads could each start a
  thread for the first start, which ends the DAW; they load one at a time now. And one loaded while the
  DAW was at 96 or 192 kHz was still booting at its first notes, which didn't sound: the unit boots at
  48 kHz, as in a new instance, and is then set to the DAW's rate. Plugintest: "opened over another at
  96000 Hz" and "from two threads at once".
- 2026-12-25, a session with no memory in it, or one from before the calibration, loaded over another in
  the same instance (a DAW's undo, a preset; a bug): the unit kept the other's memory, and the session
  was then saved with its patches. It becomes a new unit now, as in a new instance, on the calibration
  kept in Lemus's folder or, with none there, through a first start of its own; one still in its first
  start goes on with it. Plugintest: a stored patch of the session before it was saved again, now it isn't.
- 2026-12-25, POWER pressed just as the first start's calibration ends (a bug): POWER on built its
  unit on the memory from before it, and that unit replaced the calibrated one. It is built again if
  the calibration came in meanwhile. Plugintest: 7 of 7 lost the calibration, now none.
- 2026-12-25, a session saved while the first start still calibrates (a bug, in every version up to
  0.1.3): it kept the memory from before the calibration, and opened all but silent for good. That
  memory stays out of the session now, which opens as a new unit. A session that already has it does
  too: no voice has a calibration in it (docs/firmware.md) and no patch is stored. Plugintest: C4 on
  patch 235 peaked at 0.007 after opening, now 0.181 as before saving.
- 2026-12-15, the universal Device Inquiry reaches the firmware (editors look for the unit with it,
  and timed out). The filter that keeps a DAW's tuning dumps out dropped it too. OS 1.11 answers it
  itself, on any channel: F0 7E 00 06 02 10 06 00 02 00 20 31 31 31 F7 (OS 1.03 doesn't answer).
  The lone F7 the firmware sends ahead of it no longer goes out as a message of its own. plugintest
  checks the reply, and that nothing else is sent. No sound change.

- 2026-12-13, CPU (0.1.1): the analog side at 2x the host rate instead of 4x. Asked after a crackle
  report on a 2014 i7 (chords, buffer 256): the cost was steady, not spiky (six CEM3396 solves at
  4x), so the lever was the rate. Instructions over the bench set -38 % (66.2 -> 40.8 G); chord6 15.3
  -> 9.0 % of a core at 48 kHz. Plain 2x (-46 %) failed three ways, each fixed: the firmware's wave
  calibration failed on every voice (BAD WAVE: it trims to 8 cycles, 4 us, against comparator edges
  timed to the sample, 10.4 us; now the LM311's edge falls at the crossing's instant inside the
  sample, linear between samples, handed on one sample late); a filter self-oscillating near the top
  whistled 2.4 semitones flat and 3-6 dB loud (16.0 vs 18.4 kHz at 8x: the cells' saturation near
  Nyquist, out of the tan prewarp's reach; now the filter steps in halves above 8 kHz cutoff, its
  input interpolated: within 1 cent of 4x); the B-spline edges' sinc^4 droop at 96 kHz (-1.4 dB at
  15 kHz, -2.5 at 20; now [-a, 1+2a, -a], a = 0.225, on each converter's sum, osc B's noise left
  alone: within 0.25 dB of an 8x render to 18 kHz). Against an 8x render: note, chord6, automation
  within 0.25 dB per band to 18 kHz (-0.4 at 20-24 kHz; 4x -0.3); dark patches' top two octaves, 66-92
  dB under the total, up to 4 dB lower (4x 1.3). abscan over the ten ROM scenes: within 0.5 dB of 4x
  in every one, no band worse by > 3 dB. Warm-up cache r2 -> r3 (the calibration tables move a few
  counts at 2x). The SPICE suite's DAC deck still had R732 at 2.4k (since a8d42c9c): now 2.49k, 6/6.
  A/B (4x vs 2x, same MIDI): private/matrix1000/reference/scenes/cpu-2x, approved. Golden-9.
  The release build's own calibration (r3, the same bytes at every fresh start) lands elsewhere
  than the A/B's 2x trial in the filter and resonance tables (64 bytes, six voices: the firmware
  trims the filter within 30 cycles, so a small change in the model moves where it stops); the
  release on the trial's cache matches the trial's clips to -63 dB and better. Tuning is the same on
  either (within 0.00 cents of 0.1.0, worst 0.14). On r3, patch 420's long-term spectrum moves up to
  1.8 dB at 31-157 Hz (30 dB under the peak), within 0.5 dB elsewhere; abscan against the recording:
  420 3.7 -> 3.5 dB, the rest unchanged. Calibrating again does the same on a real unit.

- 2026-12-12, release checks (`common_gotchas.md`): MIDI IN's queue and the tune pulse's edges were
  `std::deque`s, which allocate on the audio thread every 4 KB passing through (the Xpander's board,
  where this came from, had the same): now a FIFO over one buffer that only grows (`Fifo`, as
  machines/xpander's ByteFifo). The solver's counters were `long`, 32 bits on Windows, wrapping in
  about half an hour of playing: int64_t. A swapped-in machine (POWER, a state load) freed the old
  one on the audio thread: it's kept, and the message thread frees it. An offline render waits for a
  first start's calibration instead of starting silent. The warm-up's cache was renamed r1 -> r2: r1
  held the calibration tables an older model made (171 bytes differ from today's warm-up), and the
  bench, the scenes and this computer's plugin had played with them; a new install calibrates on the
  current model either way. On r2: levels within 0.05 dB of golden-7, patch 000's chord -17.64 dBFS
  RMS. Scenes rebuilt on r2; abscan against the recordings (long-term spectrum, dB; before R732 and
  the new cache in brackets): 364 2.4 (2.4), 365 1.5 (1.4), 366 7.2 (6.6), 367 2.1 (2.2), 368 13.6
  (13.2), 369 2.1 (2.2), 370 4.7 (4.9), 371 2.6 (2.4), 372 4.7 (4.4), 373 3.8 (3.5). Golden renders to
  golden-8; renders bit-exact with the fixes otherwise; check set passes.
- 2026-12-12, accuracy: R732 (U707's feedback, the DAC's I/V) is 2.49k, not the redraw's 2k4. No
  document prints it legibly (the factory scans cut sheet 12's top where it sits; their visible
  2.49K-1% is R744), but two real boards photographed in Kiwitechnics' free Kiwi-1000 manual (v140,
  p. 38) show it banded as R744 is (red yellow white brown brown, the third band the brightest where
  2.4k needs black), and R738 on U707's other input is 1.24k, 2.49k in parallel with 2.49k. Every
  DAC output is 3.75 % larger, and RANGE2's zero moves from code 2133 to 2056: Mix 31 sits at
  -57 mV, 2.3 dB toward DCO 2 with the chip's typical centre, so the mixer's fitted centre (-0.11 V,
  2.1 dB) goes back to 0. The calibrations pass (tuning C2-C7 within 0.12 cents, 0.27 before).
  Against golden-6: levels within 0.12 dB, long-term spectra within 0.25 dB but busy's 3.2-12.8 kHz
  (-1.0 dB); patch 000's level chord -17.74 dBFS RMS (-17.94). Golden renders to golden-7; check set passes;
  auval passes. (The scenes were first measured for this on the old calibration cache: see the
  release checks entry for the numbers on a fresh one.) Other misreads in the redraw against the factory sheet, unchecked: R730
  "1k2" (factory 1.24K-1%), R744 "1k2" at VR701's wiper (factory R721 1.5K), R744 and R725 used twice.
- 2026-12-12, CPU round 2, bit-exact on golden-6 (all six workloads): the machine's per-sample
  bookkeeping. A timer chip with nothing due in a sample (no write, gate change or counter edge)
  returns at once instead of building and sorting an empty event list (four chips a sample); the
  S&H charge keeps its two exp factors while the interval repeats; VOLUME's taper (two exp) once a
  block instead of every sample; a voice's reset list sorted only when it holds two or more. The
  whole bench's user time 5.50 -> 5.13 s (mean of three interleaved runs each, about 7 % less). The
  bench's own table could not be measured cleanly that day (the machine at a load of 45-55 from other
  builds). Check set passes; auval passes.
- 2026-12-12, behaviour: POWER on runs the firmware's start live, as the unit: OS 1.11 shows its
  version (111) for about 0.35 s with the battery RAM, silent, then the patch (4 s from blank RAM, at
  a first start). Before, POWER on ran that start ahead and swapped in a unit already on its patch.
  A plugin load and a session reload still start ahead (not a power-on). Plugintest: 111 shown and
  silent 0.2 s after POWER on, the patch by 0.7 s. POWER off stays instant silence (the supply isn't
  modelled: no data for how the sound dies).
- 2026-12-12, sound (a bug): a thump on every voice waking from sleep. A sleeping voice wasn't
  computed at all, so C109 (4.7 uF, the GAIN SET coupling) and the filter kept the values they had
  when it fell asleep; on the chip C109 follows GAIN SET's DC all the while. At a note whose VCAs
  open at once (envelope attack 0), the stale difference went through them: scene 366 (patch 250)
  had pops of up to 18 times the music at 2.49 and 2.62 s, heard first on the A/B and named, with
  their times, by a listening model given the clips and no hint. A build that never sleeps has
  none. Now a sleeping voice runs its two converters (C109 follows the DC their mix puts at GAIN
  SET; the filter's loop passes DC at unity) and the filter wakes at that DC. Against the never-
  sleeping build: scene 366's render 6.9 dB -> -34.1 dB apart; bench note +3.6 -> -9.5 dB under the
  peak, chord6 -2.1 -> -22.1, busy -12.1 -> -20.0, automation -39 -> -60 (resonant self-oscillates
  either way); what's left is the waking note's first half cycle (the filter filling from DC).
  The level standard had been measured on those thumps (patch 000's chord wakes four voices: its
  -5.55 dBFS peak was one): without them the chord is -19.10 dBFS RMS, and 0 dBFS from 3.6 to 3.15 V
  puts it at -17.94 (peak -7.63). Idle CPU 4.1 -> 6.1 % (the converters of six sleeping voices);
  chord6 15.3 %. Golden renders to golden-6; check set passes; auval passes.
  The A/B scenes' aligner (`notes.py`) shifted ours with a wrap-around, so a clip's last (or first)
  35-60 ms held the render's other end: scene 366's ended in 35 ms of silence and a +5 dBFS pop. It
  now renders 0.1 s either side and shifts within that; notes held past a clip are released after
  it, not at its end. All ten scenes rebuilt.
- 2026-12-12, accuracy: the mixer's centre, and the DCOs' phase in scene 364. Scene 364 (patch 235)
  sounded different in its first 3 s: on the real unit a phaser-like sweep rises behind the held C2
  for 2.2 s (its two pulse DCOs, 1.5 cents apart, drifting into line: their comb's notches climb from
  about 265 Hz to 2.5 kHz); ours fell from the start. Two causes.
  The DCOs' relative phase: the firmware carries it across notes (at a note it reads each counter and
  shortens the first period to carry on), so a clip's is the unit's history, not the patch's.
  `notes.py --fit-history` fits a chord on all six voices HIST s before the first note together with
  the notes' delay after power-on (the voices' LFOs move with the history too): 16.8 s and 1.2 s.
  The combs' correlation (harmonics 12-60 of the held note over its first 3.3 s) 0.11 -> 0.80, the
  envelope's 0.69 -> 0.80, the per-note level spread 2.1 -> 1.1 dB.
  The mixer: Mix 31 puts BALANCE at -0.163 V (the DAC's bipolar zero at code 2133), 6.5 dB toward
  DCO 2 with the chip's centre at 0, and the comb's notches came out about 3 dB shallower than the
  recording's. With the sweep in line, the centre swept -0.18 to +0.06 V: the notch depth matches at
  -0.11 V (3rd/10th percentile -9.7/-4.9 dB; the recording -9.5/-4.5), combs 0.80 (0.83 at best,
  -0.15 V), against 0.60 at 0 V. The CEM3396's centre (`balOffset`) is now -0.11 V: Mix 31 sits 2.1 dB
  toward DCO 2. It moves every patch that mixes the DCOs: patch 000's level chord fell 0.46 dB, and 0
  dBFS from 3.8 to 3.6 V puts it back (-17.86 dBFS in matrix1000render, as before).
  All ten scenes rebuilt (LEAD 24 s, room for the history; only 364 has one, see Sound). Harmonics 2-8
  over all clips within 3.4 dB median (2.7 before); abscan, against the recordings: within 0.5 dB of
  before but 364 (long-term spectrum 1.9 -> 2.4 dB; its third-octave frames don't see the comb) and
  366 (patch 250, the known outlier, 10.4 -> 11.9 dB). Golden renders to golden-5 (note, chord6,
  busy, automation differ 10-15 dB under the peak, resonant 2.8); check set passes; auval passes.

- 2026-12-02, behaviour: SysEx not Oberheim's (manufacturer 10H) stays out of the firmware, as
  RULES.md says. Before, everything went through the ACIA at MIDI speed, and the ~420-byte tuning
  SysEx Logic and GarageBand send at each Play delayed the first note from 7.4 ms to 142.3 ms
  (plugintest, now a check; Oberheim's own requests are still answered). The banks file's prompt
  names its chip as the shared check wants ("IC U801"). Renders bit-exact against golden-4; check
  set passes.
- 2026-12-01: level to the final standard (RULES.md: the default sound's four-note chord at about
  -18 dBFS RMS, no fallback): 0 dBFS from 4.2 V to 3.8 V (+0.9 dB). Patch 000's C4 E4 G4 C5 at
  velocity 100: -17.99 dBFS RMS over its first second, peak -6.05. Golden renders to
  build/matrix1000-golden-4; check set passes.
- 2026-12-01: level to Lemus's standard (first draft, superseded the same day). Before: patch 000's C4 at velocity 100 -34.2 dBFS RMS over
  its first second; a four-note chord at velocity 127 over all 1000 patches peaked at -8.6 dBFS
  (patch 717), median -21.6. The standard's -18 dBFS would put that chord at +7.4, so the machine
  sits lower: 0 dBFS from 10 V to 4.2 V at the output (+7.5 dB), the loudest chord at -1.07 dBFS,
  the default note at -26.7 dBFS RMS. The corners' bound (under full scale, at full VOLUME) is now
  the output stage's rails: at full VOLUME the extremes reach +5.3 dBFS, 7.8 dB lower at the default.
  Golden renders rewritten to build/matrix1000-golden-3 (bench now makes its folder; it wrote nothing
  to a missing one). Check set passes; chord6 14.3 % at 48 kHz.
- 2026-11-30: keys held through POWER on are down from the firmware's reset. POWER built the new
  unit with every key up and ran its power-on before the held keys reached it, so Enter's
  re-initialization (owner's manual p. 39) couldn't be reached; with keys held the power-on now runs
  live from the reset (with none, as before). Panel input queued while off is dropped. Plugintest:
  Enter held through POWER on comes back on patch 000, stored patches kept. Bit-exact otherwise.
- 2026-11-29: VOLUME's readout to two decimals (its printed 0-10 scale), as every Lemus knob on a
  printed scale; plugintest and host test pass.
- 2026-11-27, comparison: a held note whose level dips (patch 235's pulse widths swept to their
  ends) was heard by the transcription as notes end to end, so ours retriggered where the player
  held, and notes sounding at a clip's start were dropped. tools/compare/notes.py now ties a pitch's
  pieces (no gap, or a gap the recording's fundamental plays through), plays held notes from their
  start, and matches a free-running LFO's phase (the notes 0-1.5 s later after power-on). Patch 235:
  envelope correlation 0.12 -> 0.69, its long-term spectrum within 2.5 dB to 8 kHz. Scenes 364-373
  rebuilt.
- 2026-11-27: the factory banks 0-1 as an optional ROM (m1000_banks01.syx, 200 single patches),
  loaded by the warm-up through MIDI IN; patches 000 and 199 play on a new unit (plugintest).
- 2026-11-27, UX round 1: the CONTRIBUTING list against the shipped machines' panels: the bar,
  latch, Escape, key list by place, the knob's drag/Shift/double-click/wheel and tooltip, the keys'
  tooltips with their computer keys, Return for Enter (as qv, xpander, tr909 and others), Space left
  to the host, a warm load, POWER, measured art: all hold. The session's mode: written down under UX.
  No change (bit-exact).
- 2026-11-27, CPU round 1, bit-exact on golden-2: one prewarp for the three identical cells, the
  resonance pair's tanh skipped at zero resonance, the VCA gain computed once, the DCO counters
  brought up to date only at their edges, writes and gates: chord6 16.8 -> 15.3 % at 48 kHz, idle
  3.9 -> 3.1 %, busy 16.4 -> 14.7 %. Left: the filter's Newton (about 40 %, a rounding change) and
  the per-sample bookkeeping (about 10 %).
- 2026-11-27, accuracy round 1: the noise generator against freesound 835192 (telegraph corner 6.2
  kHz, the one-pole at 20 kHz, C740/R739's 16 Hz coupling for the guessed 70 Hz): at 50 Hz -3.2 ->
  +0.3 dB (real +0.1), 8 kHz -10.4 -> -8.1 (real -4.8, the rest the filter); the comparison now fits
  each note's velocity to its level and hears each patch's transposition; no other model change.
  CPU unchanged (chord6 15.4-16.8 %); golden renders exact (no workload uses noise).
- 2026-11-27, build: phases 0-5, first playable (commits c7b148c, a9f4685, 9ed6992, 24883f2).
