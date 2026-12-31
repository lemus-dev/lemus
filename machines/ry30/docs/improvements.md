# Yamaha RY30: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the firmware (`docs/firmware.md`), the tone
generator's decode (`core/tg.h`) and the comparisons with the real unit found it, and what is
planned. "Real" is the unit in YouTube aVtCQr4a-nI (both demo songs and the preset patterns)
unless it says otherwise.

## Known inaccuracies

### Sound

- **Timing.** The firmware plays the demo songs note for note as the real unit did: aligned over
  136 s and 148 s, the residual is 4 ms rms (10 ms frames). The real unit's CPU runs 0.7096 %
  fast against the firmware's 3.0 MHz (the songs, both, at 1/0.992954 of the nominal speed) while
  its tone generator's pitch matches the ROM within a few cents: the model runs that clock, so
  "120" plays at 120.85 BPM as on that unit (`core/board.h`). A second unit playing both demo
  songs (YouTube lqrLPPQta8U, 2026-12-19) runs fast too: +0.79 % (demo 1 +0.796, demo 2 +0.789,
  6 ms rms), its pitch within 0.5 cent of ours, so its video runs at the right speed. Neither unit
  plays the nominal tempo. Decided 2026-12-19: the measured unit's clock stays (the unit-spread
  rule's default, no spec to hold it to; both units run fast).
- **Envelopes, filter sweeps and levels.** The decay, attack and filter-sweep time scales, the
  resonance gain and the level step are fitted to both demo songs by band envelopes
  (`tools/fit/envfit.py`: 16 bands, 80 Hz to 11 kHz, 10 ms frames, each band's median offset
  removed): 6.06 dB rms with the first guesses, 3.58 now. The fit can't see the damp time (key off,
  0.12 ms) or the attack (0.26 and 1.6 ms fit alike): the 10 ms frames don't resolve them. Per hit
  in 0.25 ms frames (`tools/fit/voiceenv.py`), attack 64 matches within 0.3 dB from 1 to 21 ms after
  the lift (Done, 2026-12-15) and 0.6 dB under at 22-23 ms, where it falls; attack 57-60 and 62
  match; attack 61 and 63 (26 hits in all) look about 1.4 ms slower on the unit, too few to change.
- **Low tails.** The kicks' peaks are within a median 1.2 dB of the recording across the 22 scenes
  (35-110 Hz), and their tails 0.3-0.5 s on within 1.7 dB (40-300 Hz). Regg1V's and Latn1V's
  scenes show +6 to +8 dB on two tails each; over their whole chapters (6 and 7 kicks) the median
  is +1.6 and +2.6 dB, inside the spread.
- **Jazz1V (p175):** between the hits ours carries 6-10 dB more at 80-320 Hz than the recording
  (the ride, near -90 dBFS): 8.8 % of its cells are 10 dB or more over, against a median of 0.2 %
  for the other scenes. The ride's two high-pass stages (E2 = 13, cutoff code 18CD, about 670 Hz)
  may be steeper on the unit, or the recording's codec dropped it: at -90 dBFS it is at the
  recording's own floor (its dither, -94 dBFS). Waits on data: a lossless recording.
- **Spectral tilt.** Against the recording, across the 22 scenes, ours is about 1 dB heavier at
  50-80 Hz, level from 125 Hz to 1.6 kHz, then falls to 1.3 dB light at 4 kHz and 3.1 dB at 10-12.7
  kHz. Holding each wave word instead of interpolating would fill most of it, but the fit says no
  (Tried and dropped). The rest could be the output stage or the recording's chain (the codec cuts
  near 13-16 kHz): waits on data, a second unit's recording of single hits at known voices. Since
  the 2026-12-13 filter round, 3.2-12.7 kHz averages 1.7 dB light over the 22 scenes (was 1.9).
  Hit by hit (`tools/fit/hitspec.py`: each voice in the bands it holds alone, 1,396 hits), the gap
  is smaller: 0.2-0.5 dB at 2.5-10 kHz on the plain voices, 0-40 ms and 40-160 ms after the onset
  alike; the voices with four low-pass stages at the open cutoff 1-3 dB, at onsets only.
  A second unit, wave by wave (the Polynominal pack, 2026-12-16 in Done; `tools/fit/wavepack.py`),
  agrees to 9 kHz: ours is within 0.5 dB of it (0.2-0.5 dB light at 3.5-7 kHz, median of 18 waves).
  Above, the two sources part: the pack is darker than ours, 1.0 dB at 11.3 kHz and 4.0 at 14.3
  (1.9 and 8.3 on the waves played at half rate, so the chip leaves fewer images than linear
  interpolation does), where the demo recording is brighter. Ours sits between them: unchanged.
- **Resonance** (a ladder since 2026-12-13, Done). Demo song 1's 16th hat (wave 0D1300, resonance
  99, scene `demo1-intro` from 8 s): its ticks now match the recording within 3.3 dB rms over 3-12
  kHz (they were 8.1), but our peak rings at 7.4 kHz, where the unit's energy sits on the wave's own
  partial at 6.3 kHz, 3 dB stronger than ours. The demo songs hold three resonant voices (resonance
  99, 49 and 14), too few to pin the resonance law and the peak's place apart: the law is the
  straight one, feedback 5.0 times the code's value (3.75 at 99). Presets 124's and 127's snare
  (wave 016300, resonance 14, the cutoff open) is brighter on the unit by the same shape through
  its first 150 ms: 0.5 dB at 2-4 kHz, 1.2-2.2 dB at 5-9 kHz, back to 0 at 12.7 kHz (12 hits, each
  normalised at 0.5-3 kHz), its level within 0.4 dB of the recording against the scene's other
  voices. A ladder fits that shape with feedback about 1.0 and its stages near 13 kHz (0.58 and
  15.3 kHz now), but that feedback takes 2 dB off the snare's level, which the recording doesn't
  show (Tried and dropped). The hat and the bass (wave 0FF800, resonance 49) are 1-2 dB light at
  5-10 kHz too against the plain voices. The Polynominal pack holds the snare's wave alone, with no
  filter and no decay: it plays as ours does within 0.2 dB to 7 kHz (1.5 dB darker at 9 kHz), so
  the brighter top in the demo recording is the voice's filter or that recording's chain. Waits on
  data: single hits of a resonant voice at known cutoffs and resonances.
- **Pitch** matches: the long-term spectrum of each demo against ours lines up at 0 cents.
- **The output stage** (`core/analog.h`): the DAC's 48 kHz, a 17 kHz low-pass (Q 0.707) and a 3 Hz
  coupling high-pass, all assumed (no schematic, DAC part unknown).
- **Hiss**: 30 µV RMS at the outputs, assumed. The recording's idle floor (0.3-7.5 s, the unit on
  and silent) is its own 16-bit dither at -94 dBFS, white, half the samples zero: the unit's hiss
  is under it, at least 77 dB below the music (the 95th percentile of 100 ms RMS). Ours is 70.5 dB
  below at VOLUME 8 and 78.6 at the top (VOLUME's taper: -8.1 dB at 8): consistent if the video ran
  VOLUME at the top. Waits on data: a recording of the unit's floor at a known VOLUME. (The RM50's
  service manual passes OUTPUT L at under -80 dBm, 77 µV.)
- **Level standard:** the default kit's bass drum (pad L, Kik Dry2: note 1 at velocity 127)
  peaks at -6.0 dBFS at VOLUME 8, the standard since 2026-12-19 (before, the loudest voice). The
  volts at 0 dBFS (`Machine::kVoltsFullScale`, 0.3063) set it, after the DAC and the output stage,
  so nothing inside the model moves; the toms are the unit's hottest voices (Tom Dry4, note 37,
  -0.7 dBFS). The mix gain into the DAC (`Tg::Fit::mixGain`) stays where it was set: the loudest
  voice where it was before the level step, so no voice is louder into the DAC than then (60 notes
  in 0.6 s peak at -3.8 dB of its range, demo song 1 at -5.7). The unit's levels between voices are
  the firmware's own.
- **Not emulated:** the cassette interface (TAPE IN/OUT), the card slot (wave cards and RAM data
  cards), the test mode (DEC + PATTERN + PERC 2 at power on).
- **SYNC** sends the host's transport as MIDI clock, Start, Stop, Song Position and Continue; the
  unit follows only with its own SYNC CLOCK set to MIDI (UTILITY, JOB 01), as on the unit. The
  firmware's 3 ms step lag is reported as latency. A start mid-song locates as the unit does, in
  song mode only: in pattern mode the pattern goes on from where it stopped (docs/firmware.md).
  A Stop, a Start and a clock sent together lose the clock at about one jump in three (18 of 60),
  and the pattern plays 21 ms late until the next one: in pattern mode a jump's Start waits until
  the unit has stopped, a millisecond or two, and until 10 ms after the last Start.
- **SYNC: PATTERN** (2026-12-31; `firmware.md`, "Playing patterns from notes"). A pattern another note's follows right away loses the steps in its
  last 32 ms, as the unit has to be stopped to be set to the next. A note within about 30 ms of the last key's (a strummed chord, live) can start up to
  30 ms late, once. With the panel left at another page the first step comes up to 50 ms late, after a message (Illegal Input) up to 0.5 s. During a
  tape save or a bulk dump notes wait until it is done, as the panel does. A key of the panel held down as a note begins is let go for it and pressed again after it, which the unit takes as a second press.
  The keys that count only as POWER comes on do nothing with SYNC on PATTERN. With POWER off, SYNC turned from PATTERN to OFF and the project saved like that, it
  opens on MIDI clock: SYNC to HOST and back puts it right. A project saved right after SYNC leaves PATTERN under a note, or with the plugin bypassed then, can open as the note had it (playing, on MIDI clock): SYNC to
  PATTERN and back puts it right.

### UX

- Walked against CONTRIBUTING.md's UX list (round 1, 2026-12-05): the frame, the controls, the
  unit's life, the ROMs (the HD44780's font required), the host side and the brand marks hold.
- **The rear's YAMAHA RY30 isn't drawn:** the manual's drawing of the rear (pp. 11-12) shows the
  marks in outline at the top left, where a line drawing outlines print and moulding alike. Waits
  on data: a photo of the rear.
- The host's key list footer says "drag the knobs" (`host/PanelFrame.h`): the RY30 has sliders and
  a wheel. A host change, for all machines.
- **The panel's colours** come from two photos with flash and colour casts (`colours_about` in
  `docs/panel.json`). Waits on data: a photo under even light.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Unit 1 (YouTube aVtCQr4a-nI) | `private/ry30/reference/yt-aVtCQr4a-nI/` | power-on, both demo songs, every preset pattern by chapter; Opus, band-limited near 13-16 kHz | factory state; VOLUME unknown |
| Unit 2 (YouTube wQKSjtX9Cto) | `private/ry30/reference/yt-wQKSjtX9Cto/` | its owner's own playing; Opus | unknown voices, edits and settings: no per-hit use. Checked 2026-12-16: none of the 100 presets plays in it (best band-envelope match 0.46; 0.93-0.99 in unit 1's), nor the snare's wave 016300 at any pitch (no hit over 0.38; 0.92-0.99 in unit 1's) |
| Unit 3 (Polynominal pack, free edition) | `private/ry30/reference/polynominal/` | 49 of the 90 waves, each through one plain voice; 16-bit 44.1 kHz, normalised | no filter, no decay, each wave at its stored rate (2026-12-16 in Done) |
| Unit 4 (YouTube lqrLPPQta8U) | `private/ry30/reference/yt-lqrLPPQta8U/` | both demo songs, "no external effects"; AAC | factory state: its clock (Timing, above) |
| YouTube ZDdXT_egsXc | same | a review, talking over parts | |
| YouTube 5V9nyi2_d1M | same | menus and basics: LCD screens | |

A/B scenes: `private/ry30/reference/scenes/ab/` (22: four stretches of each demo song, 15 preset
patterns), each the recording's stretch against the plugin started from the same keys, aligned to
the sample (`tools/fit/scenes.py`). Approved by ear, 2026-12-19.

## Budget

- **CPU:** `ry30bench`'s `kit` under 2.1 % of a core at 48 kHz. Last measured: 1.91 % (best of
  four on a loaded machine, 2026-12-13; 1.91 %, idle 1.30 %, on 2026-12-05). On 2026-12-15 under a
  load average of 34: 2.77 % against 2.75 % for the build before, best of fourteen alternating
  runs. The paced deadline test: no block missed at 128 or 1024 (worst 11.9 % and 9.2 % of a block).
- **Check set baseline:** 2026-12-15: ry30plugintest and the host checks pass; auval passes;
  golden renders in `build/ry30-golden-4`.

## Plan, in order

1. CPU, if wanted: what's left is the HD6303Y's own work (a third of `kit`: its timers and
   interrupt checks after every instruction, as MAME does them, as much again), the tone
   generator's frame (about a quarter) and the output stage (a tenth). Fidelity-neutral trimming
   is used up short of a different CPU core design (cpu).

Waits on data:
- the damp time (key off): a recording of a voice choked by its alternate group, or of a note
  stolen, at a known voice;
- the top above 9 kHz: the demo recording and the Polynominal pack disagree by several dB there
  (Known inaccuracies, Spectral tilt): a third unit recorded losslessly, or the output stage's parts;
- the hiss: the unit's floor recorded at a known VOLUME;
- the rear's YAMAHA RY30, print or moulding: a photo of the rear; the colours: a photo under even
  light;
- Jazz1V's ride under 320 Hz, near -90 dBFS: a lossless recording;
- the filter EG's sweep law away from rate 29: refitted with the ladder it trades its slope (5.39
  to 3.74 steps a doubling) for 0.065 dB on the songs and 0.03 per voice, as the demos pin the
  time near rate 29 only: a voice's sweep recorded at two known rates;
- the resonance law and the resonant peak's place: single hits of a resonant voice (Known
  inaccuracies);
- the attack below 64: more hits of voices with attack 61 and 63.

## Tried and dropped

- **Holding each wave word (no interpolation), 2026-12-05.** It brings demo song 1's long-term
  spectrum within 0.8 dB of the recording up to 9 kHz (linear runs 0.9-1.5 dB dark from 3.5 to 9
  kHz), and the low voice 47 semitones down (wave 0DB300, 118 hits) 0.5-0.8 dB closer at 0.8-5
  kHz. But the band-envelope fit gets worse on both songs (3.88 to 4.14 dB rms): the images
  between the hits fill what the unit leaves empty. Kept as `Tg::Fit::interpolate` for tools.
- **One scale on every cutoff coefficient, 2026-12-13.** An octave up opens the default code
  1F9F fully and flattens the tilt above 3 kHz (1.11 to 0.50 dB rms), but the band-envelope fit
  gets worse (3.80 to 4.32 dB rms; 4.16 on the low-pass stages alone), and refitted with the sweep,
  resonance and decay constants free it puts the scale back at 0 (-0.03 octave, 3.79).
- **Resonance fed back a frame late, 2026-12-13.** The plain digital ladder: the hat's ticks gain
  10 dB at 8-12 kHz, but their peak lands at 10-14 kHz, not 6-8; 4-8 kHz stays 14-19 dB light.
  With each low-pass stage also fed its predecessor a frame late, the peak drops to 3-4 kHz and
  from a resonance gain of 3 the cascade runs away.
- **A prewarped ladder, 2026-12-13.** Its peak exactly at the stage's -3 dB point puts the hat's
  at 8.1 kHz, its 8.5 kHz band 20 dB over the unit's; tuned 8 % low it fits, which is what leaving
  the ladder unwarped does at 8 kHz while it moves the bass's 1.8 kHz by 0.4 %. Kept unwarped.
  The chip's own stages with the feedback two frames late instead: song 2's resonant voices run
  away.
- **A curved resonance law, 2026-12-13.** Feedback 3.96 times the code's value to the 0.41 (the
  hat's top end held): the songs' band-envelope fit 3.65 dB rms against 3.70 for the straight law,
  but the per-voice check worse (1.50 against 1.34 dB), and preset 124's resonance-14 voice (wave
  016300, the cutoff open) 4 dB quieter where it was already 2-5 dB under the recording.
- **Makeup gain under resonance, 2026-12-13.** The ladder's input times (1 + feedback) to a power,
  as some digital ladders keep their level: the per-voice check worse at each power tried (on the
  curved law: 0.5, 1.63 dB; 0.7, 1.87 dB; 1.50 without).
- **Resonance fed back two frames late, at a lower gain, 2026-12-15.** It gives preset 124's
  resonance-14 snare its 6-8 kHz bump (gain 0.42-0.46 times the straight law's), but the demo hat's
  ticks go 5.9-11 dB rms from the recording over 3-12 kHz (3.3 now).
- **The ladder retuned for the snare, 2026-12-15.** Its bump at the open cutoff needs feedback of
  about 1.2 with the peak near 13 kHz, where resonance 14 gives 0.06 on the straight law.
- **The decay law refitted with the attack-64 lift, 2026-12-15.** 3.582 to 3.580 dB rms on the
  songs' band envelopes: kept as it was.
- **Four-point interpolation between wave words, 2026-12-15.** Hit by hit, the unfiltered voices'
  top rises against ours with the playback step as a four-point (Lagrange) interpolator's would
  (0.37 dB rms against 0.70 for linear), but rendered it overshoots: the 712 hits with two low-pass
  stages at the open cutoff go from 0.2-0.5 dB under the unit at 4-10 kHz to 0.2-1.1 over.
  Fitted with the open filter and a fixed EQ, the unit sits a quarter of the way from linear to
  Lagrange, which no plain interpolator does; Catmull-Rom overshoots further. Linear kept.
- **A curved resonance law, the ladder's top at 13.4 kHz, 2026-12-15.** Feedback 4.59 times the
  code's value to the 0.7 (3.75 at resonance 99 as now, 1.0 at 14 instead of 0.58), the ladder's
  stages at most 13.4 kHz: the snare of presets 124 and 127 comes 0.7-0.9 dB closer at 7-10 kHz, the
  per-voice check 1.18 to 1.16 dB, the songs 3.54 to 3.50, the hat unchanged. But the ladder's loss
  under its feedback (1/(1 + feedback) at low frequencies) puts the snare 2.4 dB under the
  recording against the scene's other voices (0.4 now), and scene `p124-hous3v`'s long-term
  spectrum goes 1.01 to 1.56 dB rms. Makeup gain (the input times (1 + feedback) to 0.3 or 0.5)
  brings the level back but makes the bass 1-2 dB peaky at 1-1.6 kHz (per-voice 1.30 and 1.44).
- **The chip's own stages in the ladder, 2026-12-15.** Zero-delay feedback around the one-poles the
  plain path uses (y += G (x - y)): at the hat's high cutoffs they can't make a peak (its ticks
  8.1-8.9 dB rms from the recording, 3.3 now), and the resonant voices' 5-10 kHz comes no closer.

- **The levels between voices, 2026-12-19 (no change).** Asked whether the kit is too quiet: at
  the level standard the default kit's loudest voice is Tom Dry4 (note 37, -6.0 dBFS at velocity
  127), whose two elements play one wave from one start, 2 semitones apart, so they add near
  +6 dB at the hit; Kik Dry1 and Snr Dry1 peak at -12.7, and a kick, snare and hat beat at
  velocity 100 sits 6 dB under ro-drums-707's. Against the 22 A/B scenes, each hit's level (real
  over our mix, 40 Hz-4 kHz, its first 30 ms, where that voice is the mix) with one gain per scene
  and one offset per voice fitted together: Kik Dry1's wave 091 +1.3 dB (58 hits), Kik Dry2/3's
  +0.7 (32), the clave +3.4 (12), the hats -1.2 (31), the rest within 0.7; the one tom hit in the
  scenes within 0.4. Inside the known tilt and the spread between waves, with no one law behind
  it (the level codes don't order the offsets). Measured against the voice alone instead of our
  mix, the kicks come out 3-4 dB light: that counts the voice's other element as the unit's.

## Declined

## Done

- 2026-12-31, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the stored patterns.** SYNC's list has OFF, HOST, PATTERN; the app
  has it too, OFF and PATTERN. The keys play the hundred the unit is on, its own or the presets (Chris, 2026-12-24). What it does: `README.md`;
  what the firmware needs of it, measured: `firmware.md`, "Playing patterns from notes". The notes and the DAW's clock under them are shared
  (`host/PatternNotes.h`), the hand on the unit is the RY30's own (`core/patternplayer.h`). PATTERN is a new parameter, "patterns", not
  automatable since it changes the latency (3.4 -> 35.4 ms); "sync" stays the switch it was. With it off the sound is the same to the bit
  (14 sessions of 9 s, hashed). It costs 0.05 % of a core. The checks every machine with it has are in `tests/patterns.h`. Lessons: the pads and
  PARAMETER are rows of the same matrix as the keys, and a hand that lets go of all keys lets go of those too; and a pick the unit is still busy with
  is not undone by asking for the pattern it is at.
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`,
  `host/MidiClock.h`), as every machine that waits for a bar line; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  A start in a song from just before a 16th is no longer earlier than that. A loop is started at its wrap also inside a block, and makes
  the same choice every time round; a stop always reaches the unit, also when the DAW changes its block size. The rules are played
  against a DAW at random in `tests/follow.cpp`, and on the unit in `lemustest_ry30`.
- 2026-12-25, fix (found in a review; unreleased): **a session opened at another rate than it was
  saved at played up to 1.5 ms late, and one load in twenty with its tone changed** (up to 3 dB down at
  1 kHz), where the DAW loads it after it has set the rate. The resampler wrote its ring at the old
  rate's place and read it by its count; the place comes from the count now (`core/resampler.h`,
  `setCount`). `ry30plugintest`, "at its speed and in place".
- 2026-12-25, fix (found in a review; unreleased): **with the DAW's bars off the clock's grid, a loop
  could stay silent for good**: its only bar line rounded to a clock past the loop's end, and the
  start waited for it every time round. The rounded one is looked at now (`host/BarLine.h`).
  `lemustest_ry30`, "a loop whose one bar line is just before its end".
- 2026-12-25, fix (found in a review; unreleased): **a long block and then a short one still left a
  one-bar loop silent some times round.** How late the start may be was taken from the short block,
  not from the one the loop wrapped in, and was lost where the start came a block later. It is kept
  from the jump to its start now. `lemustest_ry30`, "a loop of a bar at 240 BPM".
- 2026-12-25, fix (found in a review; unreleased): **a save in the very first block** of a session
  that fell back to its copy of the memory read the running unit. It is saved as loaded now.
  `ry30plugintest`, "saved again at once, keeps its SRAM".
- 2026-12-25, fix (found in a review; unreleased): **a loop that ends just past a bar line** (less
  than half a clock) lost that bar's first step: the bar line was taken for the loop's end
  (`host/BarLine.h`). `lemustest_ry30`, "a loop's end just past a bar line".
- 2026-12-25, fix (found in a review; unreleased): **in blocks of 4096 or more a loop of one bar was
  silent some times round.** A DAW that doesn't cut its block at the loop's end gives the next one
  well past its start, and the pattern waited for the next bar line, the loop's end. After a jump a
  start up to a block late is still on its bar. `lemustest_ry30`, "a loop of a bar at 240 BPM in
  blocks of 1 to 4096 samples".
- **2026-12-22, looking for a freeze in Windows DAWs (a user's report, not reproduced): four faults on
  the way.** About 40 simulated hours (demo songs, the panel open, SYNC with jumps and loops, MIDI
  OUT fed back in, random keys, MIDI and states) ran with no hang and flat memory, on a Mac only.
  - MIDI OUT gave the host wrong notes while a song played: the firmware sends its clock between a
    note's bytes, and the clock was taken as the note's data. A real-time byte now goes out on its
    own, ahead of the message, and a message cut short by a new status is dropped.
  - SYNC, a start past measure 1024: a Song Position holds no more than 16,383 16ths, and every clock
    since then went out at once, so the unit stopped on "MIDI Buffer Full". Only the clocks of the
    16th it starts in are owed now. A host's tempo or place that isn't a number is ignored.
  - The LCD's image is a software one: on Windows a native one is drawn on the graphics card and
    copied back at every redraw. Its pixels are within 3 levels of 255 of what they were.
  - The panel redraws when the control under the mouse changes, not at every move.
  Checks: ry30plugintest's "MIDI OUT" (a clock at any place in a message, however the blocks cut it;
  60 s of demo song 1), "SYNC" (a start at measure 2001) and "Mouse over the panel".

- **2026-12-21, tried and kept as it was: MIDI IN at cable speed.** The board puts the next byte on
  the line once the firmware has read the last, so a long stream runs about 4 % slower than the
  cable (20,000 bytes in 6.64 s against 6.4). Letting the next byte follow with no gap, as the
  TR-707 now does, put a SYNC start 60 ms past a bar 1 ms off the grid (match 0.885 against 0.958),
  so it was put back. Worth another look with the SYNC tests as the guide.

- **2026-12-21, 0.1.1: a long SysEx from the host was cut off at 8 KB.** MIDI IN's queue held
  8,192 bytes and the plugin hands a host's SysEx over at once, so the rest of a longer one was
  dropped (an all-data bulk dump sends the 32 KB memory as two ASCII nibbles a byte, so up to about
  64 KB). The queue now holds 128 KB; it isn't in the state. Found on the R-100, which had the same
  fault. Check: ry30plugintest's "SysEx at Play" (a note after 20 KB of SysEx sounds 6.6 s in; with
  the old queue it came 2.7 s in, the SysEx cut short).

- **2026-12-20, release checks: the common gotchas.** Checked against `common_gotchas.md` before
  the first release; three LCD items failed and are fixed, the rest pass.
  - LCD line 2 stale: the HD44780 model already wrapped 27h/40h and 67h/00h both ways, but no test
    held it. ry30plugintest now checks both wraps and a run of 80 writes.
  - Blurred and uneven LCD dots: the dot image had no clear margin (its outer pixel row and column
    came out paler at 125 and 150 %), and a dot of 3 pixels kept a pixel's gap (an empty row and
    column through every line at 150 and 175 %). Drawn now as machines/r100 draws its LCD: a
    2-pixel margin, a gap only from 4 pixels a dot, and under 2 pixels a dot (the half-size window)
    each dot fills its cell by area. Checked at 50, 100, 125, 150, 175 and 200 %.
  - Linux missing include: `std::begin`/`std::end` in hd6303y.cpp, board.cpp and tg.cpp now
    include `<iterator>` (libstdc++ 13 failed without it). Bit-exact against build/ry30-golden-5.

- **2026-12-19, level: the standard set on the kick.** At the old standard (the default kit's
  loudest voice, Tom Dry4, at -6 dBFS) a kick, snare and hat beat at velocity 100 sat 6 dB under
  ro-drums-707's (RMS -41.5 against -35.3 dBFS). The standard is now the default kit's bass drum
  at full velocity: `kVoltsFullScale` 0.564 to 0.3063 V (+5.3 dB, every output and the hiss alike).
  The beat now -36.2 dBFS RMS; Kik Dry2 -6.0, Tom Dry4 -0.7, demo songs about +5 dB. Golden
  build/ry30-golden-5 (every render 5.3 dB up; nothing else differs). ry30plugintest checks the
  kick at -6 and that no voice passes +0.5 dBFS. The A/B loops re-rendered at both rates.

- **2026-12-16, ux: the window's size, the LCD's dots, the rear from the manual.**
  - The panel is drawn at 3.3 px/mm, not 2.2: it opens 1221 x 872 px (was 814 x 595), about as wide
    as the other drum machines (1200-1221).
  - The LCD: every dot the same whole number of screen pixels and every cell the same number of
    pixels from the next. At 1x and 2.2 px/mm each dot was rounded on its own, one pixel wide in
    some columns and two in others: a T's stem looked bold. A character keeps a pixel clear of the
    next; the 24 x 2 cells stay inside the glass.
  - The rear, measured from the owner's manual's drawing of it ("Rear Panel", pp. 11-12;
    `tools/panel/rear.py`, 8.884 px/mm, the halves agreeing within 0.2 mm where they overlap) in
    place of a schematic: seen from behind, so WAVE CARD is at the left and POWER at the right (it
    had the top's order); the print in two lines with its rules, the ON/OFF and polarity marks; the
    hex nuts, the mini jack for CASSETTE, the square DC jack, POWER a round push switch; the screws,
    the side brackets and their slots, the recessed jack panel, the feet.
  - A cable in each output, as ro-drums-909's REAR draws them (common_gotchas "A cable you can't
    see"): OUTPUT L/MONO and R always ("Main L out", "Main R out"), INDIV OUT 1 and 2 with a tag
    naming the DAW output, dashed "off in DAW" when the host has it off. The tags stay clear of the
    cables hanging past them. Snapshots: rear.png (both INDIV OUTs off), rear-indiv1.png (1 on),
    rear-indiv.png.
  - The top's band prints the ON/OFF and polarity marks too (measured on the drawing of the top,
    p. 7): they were gaps.
  - The view and the panel data only: the sound code is untouched. All checks pass; auval passes.

- **2026-12-16, accuracy: a second unit, wave by wave (no sound change).** The free edition of
  Polynominal's RY30 pack (docs/sources.md): 49 of the 90 waves, each played once through one plain
  voice (no filter, no decay, each at the rate it is stored at: 12, 6 or 3 semitones under a word a
  frame), 16-bit 44.1 kHz mono, every file normalised to 0 dBFS with its tail faded, named by
  number only. `tools/fit/wavepack.py` finds each file's wave and pitch from the ROM (18 clear; the
  hats', cymbals' and toms' waves are too alike for the rest) and compares it with the same wave
  played as we play it.
  - The spectrum: within 0.2 dB to 2.8 kHz, 0.2-0.5 dB light at 3.5-7 kHz, 0.1 at 9 kHz. Above, the
    pack is darker: 1.0 dB at 11.3 kHz and 4.0 at 14.3 (1.9 and 8.3 on the waves played at half
    rate). The demo recording is brighter than ours there (Known inaccuracies, Spectral tilt): the
    output stage stays.
  - The attack-64 lift: the pack's voice starts 2.1-3.4 dB over the raw wave for 20 ms (2.8 on
    average), 1.1 at 20-22.5 ms, then level, as the demo songs' unit does (2.65 dB for 20.5 ms).
  - The snare's wave (016300; matched over 100 ms and by its envelope) plays as ours within 0.2 dB
    to 7 kHz, 1.5 dB darker at 9 kHz: the demo recording's brighter snare isn't the wave or the
    chip's playback of it.
  - Not in it: levels (normalised), envelopes and filters (one plain voice), the preset voices.

- **2026-12-15, accuracy: the attack-64 lift.** A listen to scene `p124-hous3v` (1.63-1.95 s)
  found the unit's snare (wave 016300) brighter. Measured per hit (`tools/fit/voiceenv.py`: the
  recording projected on our render of that voice alone, `ry30seq --solo`, in 0.25 ms frames),
  every voice with attack rate 64, the most the firmware writes (781 hits over the 22 scenes),
  starts 2.65 dB louder on the unit for 20.5 ms (984 frames), then falls to its level over 2.6 ms
  (126-132 frames), whatever its decay rate, holding voices too; the 52 hits at attack 61-63 show
  none. The firmware writes nothing to the channel after the key-on, so it is the chip's: a gain on
  the voice (`Tg::Fit::liftDb`, `liftFrames`, `liftFallFrames`). Each channel's frames since key-on
  are kept in the state (board tag 2; a tag-1 state still loads, its sounding voices then unlifted).
  - Per hit at attack 64: the unit 2.65 dB over ours for the first 21 ms, now within 0.3 dB to 21
    ms (0.6 under at 22-23 ms).
  - Both demo songs' band-envelope fit 3.70 to 3.58 dB rms; the per-voice check 1.34 to 1.18 dB.
  - The 22 scenes (abscan): the long-term spectrum to 12.8 kHz 1.36 to 0.98 dB rms (closer in 20,
    further in none), frame by frame 2.52 to 2.07 dB (closer in all 22), the distance 5.65 to 5.44.
  - The mix gain re-trimmed to keep the level standard (0.3492 to 0.2574: the lift raised the
    loudest voice's peak from -6.01 to -3.36 dBFS; it is -6.01 again).
  - The snare's top end: 4-10 kHz still 1.8 dB light (Known inaccuracies, Resonance).
  - Renders: all differ (the lift and the trim; sliders by -10.9 dBFS at worst). CPU: none
    measurable (above, Budget). ry30plugintest, the host checks and auval pass; the paced deadline
    test misses no block.

- **2026-12-13, accuracy round 2: the filter's resonance and high-pass.** A listen to scene
  `demo1-intro` found the unit brighter. The cause was demo song 1's 16th hat (wave 0D1300,
  resonance 99): the resonance, fed back around the chip's one-pole stages, couldn't make a peak at
  high cutoffs, so the ticks ran 10-17 dB light at 4-10 kHz. Two changes:
  - Resonance: the low-pass stages become a ladder of trapezoidal one-poles under zero-delay
    feedback, their cutoff the stage's -3 dB point (the frequency the firmware's display table
    shows for the code), not prewarped, so the peak sits 8 % under it at 8 kHz, as on the unit's
    hat. Feedback 5.0 times the resonance code's value (3.75 at resonance 99). Voices without
    resonance run the stages as before.
  - High-pass: each stage at unity gain at Nyquist. Its -3 dB points now match the firmware's HPF
    display table within 0.4 % (the plain x minus low-pass was 0.26 octave off on average, with no
    -3 dB point at all on 20 of the 115 steps). High-pass voices at high cutoffs get louder, up to
    15 dB at the top step.

  Before and after: the hat's ticks against the recording over 3-12 kHz, 8.1 to 3.3 dB rms
  (sixth-octave bands, level-matched at 0.5-2.5 kHz); both demo songs' band-envelope fit, 3.80 to
  3.70 dB rms; each resonant voice's hits against the recording, normalised by the scene's plain
  voices, 1.38 to 1.34 dB. Over the 22 scenes (abscan): the long-term spectrum to 12.7 kHz 1.48
  to 1.36 dB rms (closer in 11, further in none), frame by frame 5.71 to 5.65 dB. Above 16 kHz
  ours gained energy the recording's codec has cut. Renders: hit, kit and sliders bit-exact, demo
  differs at -22 dBFS, all at -82. CPU: none measurable (kit 1.88 to 1.91 %, demo 1.80 to 1.82 %,
  best of four alternating runs). A first cut cost 12 % on kit, which has no resonant voice: one
  stage loop served both paths; the plain path is back in its old shape. ry30plugintest, the host
  checks and auval pass. `ry30seq`'s key-on lines now print the resonance code.

- **2026-12-12, UX: POWER boots as the unit does, with no battery warning.** POWER off and on runs
  the firmware's own boot from reset, not the load's head start: the logo, WELCOME, then the
  pattern screen 3.65 s after. Timing it showed "Change Battery" for a second at every power-on:
  the ADC's channel 3, noted as read by the test mode only, is the backup cell, and the power-on
  check (bank 1 BEC2) wants 84-B2; ours read B3. It now reads a good 3 V cell on a 5 V reference
  (inference): 99. `ry30plugintest` (POWER) times the boot and checks no warning shows. The
  factory state is now saved a second further into its boot, so events land up to 40 samples
  (0.8 ms) from where they did; each hit is within 0.07 dB, the demo's level within 0.01 dB.

- **2026-12-09, UX: the panel at rest draws nothing.** The panel drew itself whole 30 times a
  second, changed or not: on Linux, where the CPU does the drawing, that is a share of a core
  (GitHub #9). Its timer now draws again only what changed: the LCD, an LED with its glow, a key
  or pad, the bar's status line, and the whole panel only for the power, the ROMs or a setting
  from the host. At rest: 0 % of the panel a second (it was 3000 %), with preset 100 playing and
  pads hit 0.3 %. `ry30plugintest` ("Panel repaints") paints only the areas it asked for, tick by
  tick, and checks they come to the panel drawn whole: 0 pixels differ. Renders bit-exact.

- **2026-12-07, UX: SYNC starts over many starts.** The check other machines' late starts called
  for, now in `ry30plugintest` (`--sync` runs it alone), in pattern mode from the top and in song
  mode from measure 40:
  - 40 starts from a bar, the host stopped 0.37 ms longer before each: the first step 9.2 to
    10.7 ms after the host's start in pattern mode and 16.7 to 18.6 ms in song mode (the unit
    locating the measure first), the later steps within 1 ms of each other. None a clock late.
  - the steps after the first: 5 to 8 ms after their 16ths by a 1 ms onset detector, against the
    3.4 ms reported latency.
  - **Found and fixed:** a start 2 to 60 ms past a bar, as a host that compensates latency gives
    (it runs the track ahead of its timeline). The start went to the next 16th: in song mode the
    bar's own step never played (the first sound 450 to 500 ms in), and in pattern mode a start
    from the top was a Continue from wherever the pattern had stopped. A start now begins with
    the 16th the song is in (in its last sync clock, with the next), and the clocks owed since go
    at once: the bar's step plays 9 to 10 ms after the start (17 to 19 ms in song mode) and the
    later steps fall on the grid. Starts on a bar are unchanged; renders bit-exact.

- **2026-12-05, accuracy round 2.** The plan's two per-voice items checked. Regg1V's and Latn1V's
  long kick tails (+6 to +8 dB in their scenes, two tails each) come to a median +1.6 and +2.6 dB
  over their whole chapters (6 and 7 kicks): spread, not a voice's fault. Jazz1V's ride under 320
  Hz sits at the recording's floor: waits on a lossless recording. Nothing in the model changed;
  `ry30seq`'s key-on log now prints each voice's attack and decay rates.

- **2026-12-05, CPU round 1.** Bit-exact against the golden renders (every workload, every
  output); ry30plugintest, the host checks and auval pass. At 48 kHz, % of a core: idle 1.86 to
  1.30, hit 2.19 to 1.82, kit 2.24 to 1.91, demo 2.18 to 1.82, all 2.76 to 2.35. The paced
  deadline test: no block missed at 128 or 1024 (worst 12.0 % and 11.0 %).
  - The resampler skips its filter while the machine sleeps (the output is zeros then, and its
    clock goes on) and works out each output's kernel once for all four outputs.
  - Timer 2 jumps from match to match instead of counting each E cycle.
  - After each instruction, the timer check runs only its interrupt check when nothing but timer
    2's match is due (what MAME's check_timer_event comes to then).

- **2026-12-05, UX round 1.** Walked CONTRIBUTING.md's UX list; bit-exact against the golden
  renders, ry30plugintest, the host checks and auval pass.
  - The print measured instead of set by hand: `tools/panel/measure.py` now reads the print's
    places and cap heights from the drawing (the legends 1.89 mm, not 1.2; the keys 2.1, not 1.3;
    the keypad's digits 2.94 and letters 1.89; the pads' names 2.73 and letters 2.31; the band's
    print 1.89 and its lines 1.5 and 1.0 mm lower), the sliders' scales (16 even ticks, not 11
    with long ones every fifth), the selector's dashes and the band's rules.
  - The RY30 mark's box from a photo rectified onto the panel (`tools/panel/photo.py`, 1.3 mm rms
    over 63 points): 64.2 x 8.6 mm, not 60.0 x 8.4. YAMAHA's box holds (within 0.2 mm).
  - The wheel's centre mark is gone: neither the drawing nor the photos show one.
  - `docs/panel.json`'s notes agree with each other; the rear is stated as schematic.
  - The PARAMETER selector drags as well as clicks.
  - The key list: VOLUME and DATA on their own line with the slot click and double-click, and the
    control wheel's spring back on its own.
  - The parameters "Control Wheel" and "Parameter Selector", as the owner's manual names them, and
    the tooltips take their names from the parameters.
  - The SYNC tooltip says where to set the unit's SYNC CLOCK; the INDIV OUTs' tooltips name the
    jack; MIDI IN and OUT say they are the host's MIDI, CASSETTE and DC IN that they aren't
    connected; the status line names a latched pad by its letter and name.

- **2026-12-05, accuracy round 1.** Against the 22 scenes of the real unit (aVtCQr4a-nI):
  - the time scales fitted (decay 10240 dB/s at rate 63, halving every 4.73 steps; the sweep 0.94
    ms an octave at 63, halving every 5.39; resonance gain 6.08): the band-envelope fit 6.06 to
    4.65 dB rms;
  - the level step 1/16 octave (0.375 dB) instead of 1/32: 4.65 to 3.88 dB rms, best of 1/32 to
    3/32; the intro's roll on demo 1 now fades as the unit's (12 dB over 30 steps);
  - the kicks' tails 0.3-0.5 s on: from 35-45 dB over the recording (Tek1 V, demo 2) to a median
    1.7 dB; cells 10 dB or more over the recording (80 Hz-13 kHz): a median 1.5 % of a scene
    to 0.2 %; scene matches 0.81-0.99 to 0.89-0.99;
  - Latn1V's cut moved inside its chapter (it caught the pattern before);
  - Euro1V's hat cells at 8 kHz went with the sweep fit (now at most 16 dB over, at 7.3 kHz);
  - the hiss checked against the recording's floor (Sound, above).
  The mix gain re-trimmed to keep the level standard (-6.01 dBFS). CPU unchanged: `kit` 2.28 %.

- **2026-12-05, UX: SYNC.** Checked with SYNC CLOCK = MIDI set from the panel
  (`ry30plugintest`, SYNC): a pattern waits, plays and stops with the host, its first step 8 ms
  after the host's start. The firmware's lag measured: 3.0 ms a step, 3.1 ms a MIDI note; the
  latency now includes 3 ms, and host MIDI needs no holding back. A start mid-song sent Song
  Position and Continue back to back, and the unit lost the Continue; now the Continue waits
  until the firmware has located (RAM 07E0 clear: 5-31 ms), and the clocks owed since go at once.
  A playhead jump (a loop's wrap) is a Stop and a start at the new place. Checked on a 95-measure
  song: a start at measure 40 and a wrap back to it play as the song does there (envelope match
  1.000 and 0.999). Only the plugin wrapper changed; core/ is untouched by it.
