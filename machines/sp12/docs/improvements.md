# SP-12: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription (`docs/circuit/`) and the
comparisons with the real units found it, and what is planned. "Real" is an SP-12 or SP-12 Turbo
heard in the recordings listed under Reference data; no unit is known by serial.

## Known inaccuracies

### Sound

- **The µC's step order inside a slot** is inferred (docs/circuit/uc.md 4.6): the IC67 sequencer
  PROM is unread. Rates, pitch, level, bank and the loop mechanism follow from the drawing; a loop
  point or a sound's first sample may be one step off. The CPU's register write is offered in every
  slot (the firmware's timing needs it: accuracy round 4).
- **The dynamic filters (ch1-2).** Against D1HaElftAKo (whose fixed-filter channels match within
  ±1 dB per band) the ch1-2 toms match at the onset (0-30 ms, ±0.7 dB per band to 9.6 kHz) and are
  still 4-5 dB darker than the real ones at 4.8-9.6 kHz 50-150 ms after the hit (it was 9-12 dB
  before the trim was run on the model; lI0LTmcoc8Q now within ±2 dB). Open: the SSM2044's output
  scale (taken as unity overall), its FREQ law (the SSI2144's -18 mV/oct), its feedback structure
  under the trim's heavy Q drive (which sets the rest pole, docs/circuit/analog.md 3.1).
- **D1HaElftAKo's unit has odd tom filters** (its hardware hits; the video also plays an app,
  whose hits are left out): ch1's barely closes, fitting a rest pole of 10.1 kHz (rms 1.5 dB over
  0-300 ms, against 10.3 dB at the trim's 1556 Hz), beyond what RT6 can reach (about 0.6-4.2
  kHz); ch2's fits 1.08 kHz (rms 3.6 dB, 4.8 at the trim), within RT5's range, and comes out
  inverted against ch1 playing the same sample (first 30 ms: -0.93 to -0.98), which the drawn
  circuit (sheet 20, S-7600) doesn't do. lI0LTmcoc8Q's unit sits within about 3 dB of the trim on
  both channels with no such split. So the model keeps the service manual's trim and the drawn
  polarity; that unit's ch1 looks modified or faulty. The firmware keys each channel's own GAIN
  line (a 9.5 ms low pulse a hit, sp12run --gain), as the model does.
- **One recording is brighter throughout:** lI0LTmcoc8Q (the A/B scene's) is +2-4 dB from 2 kHz
  up on every channel, the unfiltered ch7 and ch8 included, against D1HaElftAKo and rDpvKBoJjug,
  which are flat there. That's its recording chain or its owner's setup, not modelled.
- **The sampling path:** the LF398's droop is not modelled (under a frame, 38 µs, it is far below
  a step); the coupling caps, the anti-alias filter, the preamp (its ~31 kHz poles left out) and
  the SAMPLE GAIN pot's loading are.
- **The hi-hats' level** may be low: against the other sounds they are 5.5 dB louder in
  lI0LTmcoc8Q and 2 dB louder in D1HaElftAKo than in the model (OS 2.6's defaults, level 21). Those
  two units' snares and toms differ from each other by 6-7 dB, so their owners' mix settings
  differ; waits on data (a recording of a unit just after Clear All Memory, or the channel outputs).
- **The hiss** is from data sheets, not measured (`core/hiss.h`): the recordings either gate their
  silence or sit at -86 dB re the loudest hit with 60 Hz hum on top. Not modelled: the DAC's
  glitches, the 4051's charge injection, hum. The hold caps' charging is (CD4051B on-resistance
  125 ohm typ.).
- **The 4051's signal range** near its supply (VDD not drawn) is not modelled.
- **Mix amp clipping** is a hard clip at ±13.5 V.

### Behaviour and features

- **Not emulated:** the cassette, SMPTE and sync interface (SIO channel B and its bi-phase
  circuits: the firmware sees no signal), the Commodore 1541 disk drive (no drive answers), the
  footswitches' bounce, the LCD's own timing (never busy).
- **Voice mode** plays the OS's defaults after Clear All Memory (its note map, levels, decays), not a
  session's own settings: those live in the RAM the OS reads. A session opened in voice mode keeps
  its memory untouched.
- **Host sync** starts the SP-12 from its top only (OS 2.6 takes no song position): a host start
  mid-bar waits for the next bar line, a loop not starting on a bar line restarts at its first bar
  line. The first step after the host's own start is about 5 ms late (the start can't lead it).
- **SYNC: PATTERN** (2026-12-31; `research.md`, "Playing segments from notes"). A note within about 50 ms of the last key's (a strummed chord,
  live) can start up to 60 ms late, once. While the unit samples, up to 5 s, it hears no notes. A project saved in the very moment a
  step starts opens with that one step, and one saved right after SYNC leaves PATTERN under a note, or with the plugin bypassed then,
  can open as the note had it, playing, on MIDI sync or with a key down: SYNC to PATTERN and back puts it right.
- **No power-up key combinations:** the manuals give none (the debug tests are a separate EPROM,
  memory clear is SET-UP 23), and OS 2.6 booted with each of the 40 keys held from reset comes up
  as usual (the arrows only auto-repeat once it runs; checked 2026-11-30 with sp12run). So POWER
  boots with every key up.
- **The standard (non-Turbo) unit** is not offered: the model is the Turbo (40K CPU RAM, banks 6 and
  7, the Turbo IC62).
- In blocks of more than 4096 samples the first one takes memory on the audio thread, once (found 2026-12-25).
- SYNC (found in a review, 2026-12-25): a loop shorter than a 16th with none in it, in a DAW whose bars are off the
  clock's grid, stays silent.

### UX

- UX round 1 (2026-11-25): every item of CONTRIBUTING's list holds (below, Done).

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| An SP-12 (demo of the default sounds) | `private/sp12/reference/youtube/lI0LTmcoc8Q` | each factory sound in turn, some patterns | unknown; recording chain unknown |
| An SP-12 Turbo (sound-for-sound against an app) | `.../D1HaElftAKo` | each factory sound twice on the app, then twice on the hardware (the second pair) | unknown |
| An SP-12 Turbo (HD demo) | `.../rDpvKBoJjug` | patterns | unknown |
| An SP-12 (functionality test) | `.../23nV0NpJliU` | pads, sampling | unknown |
| An SP-12 Turbo (audio and visual demo) | `.../QpQw7XI5Sa4` | a pattern | unknown |
| An SP-12 Turbo (first beat, clean audio) | `.../4tZUAl-sD5w` | programming, a beat | unknown |

The match tool is `tools/compare/match.py` (per event: time scale, level, bands), the model's
sounds `private/sp12/reference/model-notes/noteNN.wav` (sp12render, MIDI notes 36-59).

## Budget

- **CPU:** `sp12bench`'s `dense` (two pads every 32nd, all eight voices busy) under 2.7 % of a core
  at 48 kHz. Last measured: 1.56 % (2026-11-25, after CPU round 2; busy 1.53 %, channels
  1.53 %, one 1.08 %, idle 0.89 %). In instructions a second of audio (`sp12bench mins`, the
  render loop alone), 2026-12-02 after CPU round 4: dense 299, busy 295, channels 306, one 190,
  idle 147 M; paced (lemusdeadline_instrument sp12 --paced) the worst block 6.5 % of its time at
  128 samples, 17.4 % at 1024 (after round 3). Where it goes (scratch timings, 48 kHz): the board 0.50 %, the hiss 0.28 %, each
  decimator 0.22 %, the analog path 2.9 % with all eight channels sounding, of which the two
  SSM2044s 5.4 % when both sound without a break (a long sample on ch1 and ch2). Left: the SSM2044
  stages' tanh (about 2.8 a stage solve), the fixed filters' four steps a slot; both fidelity
  choices, not trimming. After CPU round 4 (2026-12-02) the bit-exact trimming is used up; the
  time goes to the analog path (the SSM2044s' Newton solves, the fixed filters' four steps a slot),
  the decimators and the Z-80. What's left needs a sound change: half-band decimators, a cheaper
  tanh, fewer fixed-filter steps (1.3 dB at 15-20 kHz at one step). The first playable's figures (1.25 %) were of a silent unit: the bench's copy of the
  booted unit ran its CPU on the original board (fixed: Board's copy binds its own bus).
- **Check set baseline:** 2026-12-02, golden renders `build/sp12-golden-8` (CPU round 4's hiss); golden-7 (the level standard); 2026-11-30, golden-6; 2026-11-25, golden-5 (exact on recheck);
  plugintest all ok; corners all ok (no unconverged solve); SPICE suite (the four fixed filters
  against ngspice) within 0.08 dB to 20 kHz; service checks 24/24 (`tools/service/check.py`: the
  debug EPROM's tests on the emulated unit, and the RT5/RT6 trim run on the model); zexdoc and
  zexall pass; host tests pass; auval passes.

## Plan, in order

**Planned, not started: changing patterns from the DAW** (decided 2026-12-12, every machine with a
sequencer). Asked on ro-mono-303 (GitHub #12): its pattern keys as host parameters, so a DAW can
record and play back pattern changes. One way for every machine, in the host; how is not decided.

1. The dynamic filters' remaining 4-5 dB at 50-150 ms (accuracy): more events from other
   recordings first (one recording is not a gap).
2. A/B listening: `private/sp12/reference/scenes/youtube/sp12-default-sounds.json` (one real
   SP-12's 24 sounds, each struck twice, against the model at the same times and levels). Seen so
   far only in numbers: the hi-hats 5-7 dB louder in that recording than the model, against the
   rest (that unit's mix, or ch7-8's level: one recording can't tell).
3. A CPU round (cpu), if wanted: what is left needs a sound change (Decision): half-band stages
   for the decimators (278 taps an output sample at 48 kHz), a cheaper tanh for the SSM2044 stages,
   a cheaper noise generator. Exact trimming is used up (CPU round 2).
4. A UX round after any panel change (ux).

Waits on data: the IC67 sequencer PROM (a read settles the step order); the IC69 PAL (the CPU's
access slot); the stock IC62 (only the Turbo GAL is known); the dynamic filters' remaining 4-5 dB
at 50-150 ms (one recording, D1HaElftAKo, shows it: isolated recordings of the toms on ch1-2 from
other units, ideally from the channel outputs, would settle it; the other four recordings here are
beats with overlapping sounds and user tunings, tom correlations 0.5-0.75).

## Tried and dropped

- 2026-11-25: BASS 1/2 "22-34 cents flat" against two recordings (four events): a measurement
  artifact. A 20 Hz high-pass alone moves the model kick's time-scale estimate by +51 cents (its
  energy is a chirp below 100 Hz); sounds without low-frequency weight match at 1.0000.
- 2026-11-25: the fixed filters at one step a slot (208 kHz): the bilinear warping cost 1.3 dB at
  15-20 kHz against ngspice; four steps a slot (833 kHz) brings it to 0.08 dB.

- 2026-12-02: the decimator on exact phases (the ratio 625/144 at 48 kHz: 144 rows, one dot
  product an output in place of two blended): the output moved by -114 dBFS at most, but dense
  saved 1 % of its instructions, idle lost 2 %, the wall time didn't move, and the rows take 1.5 MB
  at 44.1 kHz. Dropped.

## Declined

(none yet)

## Done

- 2026-12-31, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the 99 stored segments.** SYNC's list has OFF, HOST, PATTERN; the
  app has it too, OFF and PATTERN. What it does: `README.md`; what the firmware needs of it, measured: `research.md`, "Playing segments from
  notes". The notes and the DAW's clock under them are shared (`host/PatternNotes.h`), the hand on the panel is the SP-12's own
  (`core/patternplayer.h`). PATTERN is a new parameter, "patterns", not automatable since it changes the latency (2.9 -> 54.9 ms); "sync"
  stays the switch it was. With it off the sound is the same to the bit (14 sessions of 9 s, hashed). It costs 0.15 % of a core. The
  checks every machine with it has are in `tests/patterns.h`. Lesson: a hand that waits for the unit has to get out of whatever it can be
  waiting in. A tape load without a tape would have kept the panel dead (found by trying every menu's numbers, 11,100 of them).
- 2026-12-28, fix (the board's #248; unreleased): **on Windows the VST3 crashed the DAW as it was added, where the DAW had an older
  copy of Microsoft's C++ library** (MSVCP140.dll). Reported with REAPER 7.19 and FL Studio on Windows 10. Seen here in REAPER
  with a 2021 copy of the DLL in its folder; with the system's own it never happened. The library is in the plugin now, for
  every machine (`CMakeLists.txt`). Whether the user's PC has such a copy isn't known.
- 2026-12-28, fix (the board's #247; unreleased): **the metronome was silent unless a drum was sounding.** With the eight
  channels at rest the frame was taken as silence, and the click, which has no channel, went with them. A frame with the
  click high counts as sound now, in MIX OUT and at METR OUT. So a segment played back clicks all through, as the owner's
  manual says (page 21): METRONOME VOLUME down, or the metronome set to Off, for the drums alone. The tests that time the
  drum's hits turn METRONOME VOLUME down.
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`,
  `host/MidiClock.h`), as every machine that waits for a bar line; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  Fixed with it: a DAW's blocks of more than 4096 samples took memory on the audio thread, the first one after the boot too. The rules are played
  against a DAW at random in `tests/follow.cpp`, and on the unit in `lemustest_sp12`.
- 2026-12-25, fix (found in a review; unreleased): **SYNC turned off by the DAW between a session's settings
  and its unit still left the unit on MIDI clock** (the fix below covered the other half of that moment).
  The session's own setting is looked at too now. (No test: the moment is too short to hit.)
- 2026-12-25, fix (found in a review; unreleased): **SYNC turned off by the DAW in the very moment a
  session loaded could leave the unit on MIDI clock**, waiting for one that doesn't come: the setting was
  read three times. It is read once now. (No test: the moment is a few ns long. Forced, with SYNC turned
  off between the readings, it stayed on MIDI before and goes back now.)
- 2026-12-25, fix (found in a review; unreleased): **with the DAW's bars off the clock's grid, a loop
  could stay silent for good**: its only bar line rounded to a clock past the loop's end, and the
  start waited for it every time round. The rounded one is looked at now (`host/BarLine.h`).
  `lemustest_sp12`, "a loop whose one bar line is just before its end".
- 2026-12-25, fix (found in a review; unreleased): **POWER off and on in voice mode saved an empty memory.** Without
  the program ROMs nothing clears the board's, and POWER off kept it as it was. With the ROMs added later the session
  then started with it uncleared, every pad on the same wrong sound. A new instance saves none now, as before POWER
  (`sp12plugintest`).
- 2026-12-25, fix (found in a review; unreleased): **SYNC turned off by the DAW before the unit was
  ready, then on again, left it on its own clock** for good; it now follows the setting however it
  changed. And the keys SYNC presses are held for their 150 ms whatever the blocks: counted with the
  wrong block, a short one before a long one made the OS miss them. `sp12plugintest`, "SYNC turned
  off before a session's first block" and "SYNC's keys reach the OS".
- 2026-12-25, fix (found in a review; unreleased): **the first block of 4096 samples took memory on
  the audio thread**, its output queues being just too short for one. They are twice as long now.
  `lemustest_sp12`, "memory on the audio thread meanwhile".
- 2026-12-25, fix (found in a review; unreleased): **POWER pressed in the first moment of a new instance left the
  memory uncleared**, and every pad played the same wrong sound. The first start clears it through the firmware; POWER
  off stopped that start, and the next one didn't clear it. A start with no memory to load always clears it now
  (`sp12plugintest`).
- 2026-12-16, the LCD's dots even (ux). Each dot's edges were rounded to whole pixels on their own,
  so strokes came out one pixel wide here and two there from 1x to 2x, and in a 120 % window on a
  2x screen the dots were 2 pixels with a pixel between them, pale (common_gotchas.md, "Uneven LCD
  dots"). Drawn by area now under 2 pixels a dot and at 2x, each character from a whole pixel, in
  whole pixels where they keep a character's width within a pixel (a 120 % window on a 1.5x or 2x
  screen), as machines/r100 draws its LCD. Snapshots checked at 100 and 120 % windows on 1x,
  1.25x, 1.5x and 2x screens; view only, plugin test passes.
- 2026-12-12, the sequencer runs on its own clock, at its tempo (accuracy). With SYNC off, a
  segment never moved past its first step: recording put every hit on step 0, playback was one
  hit, then silence. HOST sync worked (MIDI clock drives it there) and nothing tested the internal
  clock (the SYNC test's pattern had kept a single hit for the same reason). Two faults. The
  firmware times its tick with the CTC's ch 1 -> ch 2 -> ch 1 cascade, ch 2 started by a CLK/TRG2
  edge, and CLK/TRG2 is a stub on the drawing: now ZC/TO1 drives it (docs/circuit/cpu.md U9, an
  inference that makes the firmware's time constants give its tempo exactly). And the CTC was
  stepped in batches up to the next zero, so a timer that another channel's zero started was
  credited with the whole batch: now every running timer steps to each zero before that zero's
  effects. Tempo on the internal clock: 120.008, 104.000, 92.003, 85.494 BPM at 120.0, 104.0,
  92.0, 85.5 (before: never past step 0). plugintest records a hit on a segment's top and plays it
  on the internal clock (every 3.9997 s at 120 BPM, within 0.1 %), and the SYNC checks run on that
  real pattern. Golden renders move (golden-10): a single hit 0.46 ms later, busier renders' hits
  by -2 to +3 ms, as the firmware's tick interrupts now run as on a unit. Service checks 24/24,
  corners ok, host tests pass.

- 2026-12-12, POWER takes the unit's own boot: switching it on ran the firmware's start-up ahead
  on the load's thread (2.5 s of its time, as fast as it runs), so the unit came back at once.
  Now POWER starts the firmware from reset as the host plays: the LCD is blank, and Song 01 comes
  up after 2.15 s, the firmware's own time; a session load still carries on warm. plugintest
  checks it. Golden renders exact.

- 2026-12-12, the panel's faces built in, so Windows and Linux draw the same as macOS: Nimbus Sans
  Bold and Regular for the legends (URW's base 35, as machines/rat and jp8 carry; its bold is
  1.00 of the measured legend widths, so they draw at their own width) and P052, URW's Palatino,
  for the section titles (from URW's repository, tag 20200910, byte for byte). Each face's cap
  height is measured from the font. The view only.

- 2026-12-12, a new instance opens at 120 % (about 1205 px wide, as the other drum machines; at
  100 % the legends are about 4 px tall on a 1x screen), or, where the screen it opens on hasn't
  room for that with the bar and a DAW's window around it, at the largest size that fits, never
  under 100 %. A session keeps its own size, now saved as "zoom" (the old "scale", saved by every
  open at 100 %, is no longer read). The view only.

- 2026-12-12, the keys flat and matte, and lighter: #58a4d5, the median of the lit key tops over
  7 listings (it was #228fe7, the mean of 3 units, two of them saturated by their processing);
  the glossy band across the top taken off, the cap's edge a shade darker. The section titles in
  Palatino (Palatino Linotype on Windows), a lighter old-style serif than Georgia, closer to the
  close-ups' light, low-contrast face; its cap height is measured from the font, and each title
  keeps its measured width. The view only.

- 2026-12-12, the top panel's legends bold, at one width: close-ups (94782811-9, 96216915-5) show
  a bold Helvetica (a stroke about a fifth of the cap height); they were drawn regular, which read
  thin. Each legend was also stretched to its own measured ink width, blur-limited (0.88-1.05 in
  the middle 80 %, 0.63-2.2 for single digits), so words had uneven letter widths; now one width
  for all, Helvetica Neue Bold at 0.97 (the median over the 109 legends of three letters or
  more). The long arrows keep their measured length. The rear plate's legends stay regular, as
  its close-ups show. The view only.

- 2026-12-12, the REAR drawn from the photos (docs/panel.json "rear"): the case's colour from two
  units' rear photos, balanced on a neutral reference (#484b54; it was the top's mauve grey) and
  the plate's (#3c4a62); the flat panel set into the case with its edge, the screws and feet; the
  power rocker black with ON and OFF printed on it (it was red), the fuse a red square cap with
  FUSE on it, the voltage switch with its "115", the mains inlet with its recess and pins; the
  jacks as hex nuts on their bushings, the DIN sockets with their pins; the plate's white rule,
  its CHANNEL OUTPUTS bracket with the numbers 1-8 and the CASS/SYNC/SMPTE box; the labels at the
  photo's size and spacing (2.3 mm, 4.8 mm a line; they were 1.9 and 2.8). Taken off: labels
  printed above the fuse, the rocker and the switch, which the unit doesn't have. The view only:
  the sound doesn't change.

- 2026-12-12, SYNC starts over many starts (found on ro-mono-303 and five other released
  machines, 2026-12-07). 40 starts from a bar, the host stopped 0.37 ms longer before each: every
  first step 4.08-5.48 ms after its bar line, every next step -0.42 to +1.04 ms off the grid (it
  passed before the change too). A start past a bar, as a host that compensates latency gives
  (Logic): up to 20 ms (one clock at 120 BPM) it started that bar, from 30 ms on it waited for
  the next bar line (2 s late at 120 BPM, the step after it 1 s off the grid). Now a transport
  start up to 5 clocks past a bar line starts that bar at once, the clocks it missed following
  at once, as on ro-drums-707; loops keep one clock. Starts 2-60 ms past: the bar's step 4.4-5.2 ms
  after the start, the next -0.33 to +0.94 ms off the grid; 20 starts 45 ms past, the stop varied:
  up to 5.56 ms and 0.96 ms. All in `sp12plugintest`, "SYNC (HOST)". The plugin's code only:
  golden renders (the core) unchanged.

- 2026-12-12, an endless tail: `getTailLengthSeconds()` returns infinity (was 3 s; JUCE's
  kInfiniteTail): its own sequencer plays with no notes coming in, and Bitwig's default suspend
  and Cubase stop calling a plugin once its tail has passed with no notes in, except on the
  selected track. No sound change; plugintest checks it.

- 2026-12-12, sampling through the installed AU, end to end: a session saved armed for sampling
  (`sp12plugintest --session`, which presses keys in a session, as nothing does through an AU),
  loaded into the AU by a host of its own (every bus as the AU gives it, 48 kHz), a 440 Hz sine
  fed to its side-chain input: the OS records it, and played back from the session after, it
  comes out at 440.00 Hz. With no sine in, the same run records nothing. So the AU passes the
  side-chain "Sample In" to the OS; which DAWs let a user route audio to an instrument's
  side-chain is up to each DAW.

- 2026-12-09, the panel repaints only what changed: the LCD, an LED, a slider or a knob the host
  moved; what the bar or the rear shows (the ROMs, POWER, the boot, SYNC, the DAW's outputs)
  repaints it all. Before, the 30 Hz timer repainted the whole editor every tick, changed or not
  (30 editors' worth a second), which takes a share of a core where drawing isn't done by the
  GPU (Linux, GitHub #9). At rest, past the boot, it now repaints 6 times a second, 7 % of the
  editor a second (`lemustest_instrument --idle sp12`). The sound doesn't change (the view
  only).

- 2026-12-05, the artwork places: the maker's box in docs/panel.json was too short (10.38 mm; the
  ink's aspect on two units' photos is 7.33-7.45, so 13.8 mm at its measured 102.4 width, the
  bottom edge kept), and "sampling percussion" is 8.6 mm high, not 7.88 (against "SP-12" on a
  unit's photo). The driver's place sizes follow. A host check puts a file in each place under
  artwork/sp12/ and sees the panel draw it.

- 2026-12-05, the output jacks take cables on the REAR panel, as on ro-drums-808: a click plugs a
  cable in or pulls it out, the cable hangs to a tag naming the DAW output (dashed while the DAW
  has it off), and the cables are saved with the session (none on a new instance). A channel
  leaves the mix only with a cable in. Before, a channel output the host had on counted as
  plugged, and JUCE's AU wrapper switches every bus on (`juce_audio_plugin_client_AU_1.mm`,
  `enableAllBuses`), so in every AU host (Logic, GarageBand, Test DAW) all eight channels left
  the mix and MIX OUT gave only hiss: a note was silent. Found playing it in Test DAW; the tests
  had all hosted the processor itself, never the AU. Checked with an AU host of its own (note 48
  at -15.7 dBFS, was hiss at -105 dBFS); plugintest covers every bus on with no cable, a cable
  in, and the cables through a session. Golden renders exact; auval passes.

- 2026-12-03, the LCD's address counter in 2-line mode: 27h steps to 40h and 67h to 00h (and back),
  as the HD44780 does, in place of a plain +1. OS 2.6 sets the address for each line, so nothing
  shown changes (no wrap in the boot, the service walk or the plugin tests). Golden renders exact.

- 2026-12-02, CPU round 4, the hiss with no channel output taken: MIX OUT's white parts (the
  channels' buffers, the transimpedance amps, the mix amp) drawn as one, 3 draws a sample in
  place of 11 (OK'd that day; not bit-exact, the noise is). The hiss the same by measure: RMS
  -103.70 against -103.66 dBFS, its spectrum within 0.07 dB above 100 Hz (0.23 dB at 20-100 Hz,
  the estimate's own spread). Dense 313.0 -> 299.2 M instructions a second, idle 158.9 -> 146.7. Golden
  renders differ by the hiss (-87.1 dBFS; the channels workload exact): new `build/sp12-golden-8`.
  CPU round 1's float order (2026-11-25, at -134 dBFS and below) was OK'd on 2026-12-02 too.
  `sp12bench mins`: instructions a second of audio for each workload's render loop alone.

- 2026-12-02, CPU round 3, bit-exact against golden-7 on every workload, and the board's trace
  (every port write, GAIN pulse, LCD and LED change over 11 s of MIDI clock, notes, SysEx and
  keys) identical to the committed code's. In instructions a second of audio (`sp12bench mins`,
  the render loop alone; the first figures taken counted the decimators' tables built by each
  run's prepare): dense 376.7 -> 313.0 M (-17 %), busy 369.9 -> 307.5, one 250.0 -> 202.2, idle
  198.8 -> 158.9 (-20 %); the boot 1172 -> 972 M. Paced, the worst block 9.3 -> 6.5 % at 128 samples, 18.4 -> 17.4 % at 1024
  (under other sessions' load, so rough). What went: the SAMPLE input shifted its history and
  cleared its filters every frame (a read offset now, compacted once a block); the tom filters'
  cutoff took an exp every slot (only when the control voltage moves now); the CTC ticked and the
  IRQ line was worked out after every Z-80 instruction (the CTC catches up at its next zero or
  when the CPU looks, the line when the CTC or SIO may have changed); the output queues inserted
  and erased (rings); constant coefficients took two exps a frame; the decimator's ring index a
  modulo a sample; the ROM samples are a table of 12-bit words.

- 2026-12-02, accuracy round 7, the tom filters against D1HaElftAKo's hardware hits: no model
  change (Known inaccuracies, "D1HaElftAKo's unit"). Tools: `sp12run --gain` logs the GAIN lines,
  `sp12render --rest1/--rest2 HZ` sets a tom filter's rest pole for fits; sp12run's usage line
  said --frames for --seconds.

- 2026-12-02, the A/B scenes. `sp12-each-sound` cut some real hits short (a tom's own wobble was
  taken for the next hit, E TOM 2 ended at 0.17 s): only onsets within 15 dB of the loudest hit
  count now. Ranked per hit against the model (bands over 150 ms, time to fall 20 dB): only the
  toms differ. The ch2 toms (TOM 2, TOM 4, E TOM 2, E TOM 4) are darker in the real unit by 1.5-3
  dB at 4 kHz and 4.6-5.8 dB at 8 kHz; the ch1 toms by about 2-2.6 dB at 8 kHz; their decays match
  (E TOM 3: real 0.29 s to -20 dB, model 0.23 s). Everything else is within about 1 dB. A third
  scene, `sp12-bad-boys`, holds the 17 tom hits alone.

- 2026-12-02, the level standard (RULES.md, Behaviour): the outputs' 0 dBFS is 2 V, was 10 V
  (+13.98 dB), so the default kit's loudest voice by peak, TOM 4 at its default level with MIX
  VOLUME at the plugin's default, peaks at -5.9 dBFS (was -19.9). The loudest by RMS, SNARE 2,
  reads -28.5 dBFS over its first second; a busy layered beat (a crash on both basses, snares with
  claps, hi-hats, tom fills) peaks at -2.4 dBFS, +3.4 with MIX VOLUME full. The channel jacks and
  METR OUT take the same scale, so they keep their level against the mix (a snare on its jack
  peaks near +4 dBFS, as the jacks are 13 dB hotter than the mix). The SAMPLE input keeps 10 V
  (0 VU at -18 dBFS is about +4 dBu, its line level). Renders are exactly 5x golden-6 (within
  3.3e-7); new golden `build/sp12-golden-7`. Corners and plugintest bound the rails and the hiss
  in volts now (13.5 V, 0.3 mV), not in dBFS. Not released, so no kModelVersion bump. The A/B
  scenes' gainDb come down by the same 14 dB.

- 2026-11-30, a second A/B scene, `sp12-each-sound`: D1HaElftAKo's 49 hardware hits (all 24
  sounds), each cut from the recording and placed one after another, the model on the same notes
  at each hit's level step. Telling the hardware from the app in that video: the second pair of
  each sound matches the model at ncc 0.67-0.99, the first at 0.1-0.7, and the app's cymbals and
  hi-hats are 7-44 dB darker above 2 kHz. Found on the way: ch2's polarity and the ch2 toms
  (Known inaccuracies).

- 2026-11-30, accuracy round 6, the fixed filters' ceramic caps (heard on the A/B: the real is
  brighter on every sound). Per hit, against the unfiltered ch7 of the same recording, three
  recordings have ch3-6 brighter above 8 kHz than the model, most on the lowest corner: in
  D1HaElftAKo ch3 +1.3/+2.5/+3.2 dB at 8/10/12 kHz, ch5-6 +1.7 dB at 12 kHz; lI0LTmcoc8Q about
  twice that; rDpvKBoJjug's ch4-6 alike. One scale on the ceramic caps (C2-C5) fits each
  recording, every channel alike: 0.93 (rms 0.4 dB), 0.87, 0.89. The model takes 0.90
  (`Calibration::ceramicScale`): -3 dB at 8.64, 10.51, 12.64, 14.35 kHz (were 7.94, 9.64, 11.56,
  13.11). After: D1HaElftAKo within ±1.2 dB in every band 2-14 kHz on every channel; rDpvKBoJjug's
  ch4-6 within ±1.4 dB; in the A/B, ch3-6's excess at 12 kHz from +6-9 to +4-5 dB, the
  recording's own tilt (the unfiltered channels +2-3 dB). What's left in the A/B is that tilt
  (Known inaccuracies). Check set: golden renders differ only where the fixed filters play (one
  -43, busy -38.7, channels -25.6, dense -37.6 dBFS; idle exact), new `build/sp12-golden-6`;
  SPICE suite, with the same scale, within 0.08 dB to 20 kHz; corners, plugintest, host tests and
  service checks 24/24 pass. CPU: dense 0.25 % fewer instructions (5.142 G against 5.155 G; the
  filters idle a little sooner). The wall-time bench read high under other sessions' load (idle
  1.46 % against 0.89 %), so instructions are the comparison.

- 2026-11-29, checked against RULES.md, which turned up two host-input traps. SysEx from the host
  is dropped before the OS's UART: OS 2.6 has none (its manual lists none), and the ~420 bytes of
  tuning SysEx Logic and GarageBand send at every Play held the note behind them 148 ms (plugintest:
  0.352 s against 0.204 s alone, now 0.203 s). NaN or Inf on the SAMPLE input is silence before it
  reaches the input's filters. Two plugintest checks cover them.

- 2026-11-29, the three pots (MIX VOLUME, METRONOME VOLUME, GAIN) read 0-10 to two decimals, as
  every scale readout in Lemus does, and a value typed into the host is on the same 0-10 scale
  (it was taken as 0-1 before). The sliders keep their %. A plugintest check covers both.

- 2026-11-28, the LCD's dots sit on whole screen pixels. They were float rectangles at fractional
  positions, so at 100 %, 125 % or a resized window they blurred into uneven greys. Now they're
  drawn into an image at the screen's resolution and put down 1:1: same-sized dots with a pixel
  between them where they fit (300 % and up), touching dots below that, each edge on the nearest
  pixel counted from the character's own corner, so a letter is the same in every cell. The image
  has a clear margin, since the renderer softens an image's outer pixels when its corner is off
  the pixel grid. Checked with `sp12plugintest --panel --scale S` at 1, 1.25, 1.5, 2 and 3. The
  audio is unchanged.

- 2026-11-27, the channel outputs and METR OUT take a mono bus only, as the jacks are mono. A
  host that asks for stereo on every output (Lemus AB, lemus-render) had switched on all nine,
  and a plugged jack takes its channel out of the mix, so the A/B heard only hiss from MIX OUT.
  Now such a host keeps them off. A plugintest check covers it; the audio is otherwise unchanged.

- 2026-11-25, the LCD from its controller's character ROM: `hd44780_a00.bin` (4 KB) is a required
  ROM, and the LCD's characters are drawn dot by dot from it (codes 0-15 from CGRAM, now also 8-15
  as the controller mirrors them), instead of the IBM Plex Mono stand-in. The A00 variant is
  checked against everything OS 2.6 shows (research.md, "Panel"). Audio unchanged (the core is
  untouched); plugintest, the host tests and auval pass. `sp12plugintest --panel F --keys 20,38,26`
  snapshots a page after matrix keys.

- 2026-11-25, accuracy round 5: the sampling input's coupling, two 10 µF tantalums back to back
  (5 µF) into R36 10.0k at the filter's virtual ground (soundmem.md 4.3): a 3.18 Hz high-pass
  before the anti-alias filter. Checked: DC falls to e^-1 in 50 ms, 3.18 Hz at -3.0 dB, 440 Hz
  unchanged. Golden renders exact (they don't sample); CPU unchanged. The two reference recordings'
  levels per sound compared (the hi-hats, above).

- 2026-11-25, UX round 1 (golden renders exact): CONTRIBUTING's list walked against the shipped
  machines' panels in the code. Held: the bar from `host/PanelFrame.h` (SYNC: HOST / OFF, REAR, ?;
  their tooltips in the shipped wording), the status line, keys (click, right-click latch,
  Escape), computer keys by place (`usKey`), the key list (`byPlace`), Space only standalone; the
  sliders and knobs (drag, Shift, double-click, wheel, a tooltip with name and value); the unit's
  life (warm load, POWER boots, the session's whole unit, no reset button); ROMs (the host's prompt
  from the driver's list, the voice-mode line, checked by the host test); in a host (parameter
  names as printed, bus layouts as the 909's, MIDI on its sample, the step lag as latency, the
  forum's "bounce late" fix built in); the panel's art (measured, docs/panel.md; marks only from
  the artwork pack). Fixed: an offline render of a just-loaded instance (a DAW's bounce,
  lemus-render) began in silence while the firmware started on its thread; offline, the block now
  waits for it (up to 20 s). Added: the A/B source template `host/sources.json` (`sp12.lemus`), a
  public scene of the 24 sounds at two velocities, and a private scene of one real SP-12's sounds
  (`private/sp12/reference/scenes/youtube/`, built by its `make_scenes.py`).

- 2026-11-25, CPU round 2 (bit-exact against golden-5 on every workload): dense 2.42 -> 1.56 % of a
  core at 48 kHz, busy 2.41 -> 1.53, channels 2.49 -> 1.53, one 1.51 -> 1.08, idle 1.04 -> 0.89.
  - A silent channel's filter (the two SSM2044s, the four fixed low-passes) once it has rung out to
    exact zeros: the step is skipped, since zeros in from a zero state give zeros out.
  - A decimator whose ring holds only zeros, fed zeros: the zeros out without the ring's writes.
  - The hiss's filter pole for the dynamic filters recomputed only when their cutoff moves (an exp
    a sample each before).
  - Left (each needs a sound change, so a decision): half-band decimation, a cheaper tanh, a cheaper
    noise source; the board's Z-80 stepping (about 0.5 %) as it is. Check set: corners all ok,
    service 24/24, plugintest all ok, host tests pass, auval.

- 2026-11-25, host sync (behaviour): the SYNC pill (SYNC: HOST / OFF, in the bar before REAR, the
  shipped machines' wording) and the "Sync to Host" parameter. A click sets the OS's own sync mode
  with the panel's keys (SYNC, 2 or 1, ENTER, once the sequencer is stopped); the host's transport
  goes to MIDI IN as start, clock and stop (the host's own realtime messages dropped, the OS's echo
  of them kept off MIDI out). What OS 2.6 does with them was measured on it (`docs/research.md`,
  "Sync"): no song position or continue, a step 1.7-2.6 ms after its clock, step 0 after a stop
  waiting for the clock after the start. So the start goes 4.5 ms ahead of its bar line's clock and
  a loop's wrap is a stop and start together 4.5 ms before its end. MIDI now lands on its sample
  (the block is processed in pieces; it was all applied at the block's start, up to a block late),
  and the latency reports the 2.2 ms step lag with the decimators' (0.68 -> 2.88 ms at 48 kHz).
  Through a simulated host (plugintest): from the top, steps at the bar lines within 1 ms of the
  latency (the first 5.6 ms late); from beat 3, the next bar line, +0.6 ms; a 2-bar loop at 140 BPM,
  each wrap within 1.3 ms; stop stops; SYNC off restores SYNC 1. Golden renders exact (the unit is
  untouched); host tests pass.

- 2026-11-25, voice mode and the warm session (behaviour, the voice-mode release blocker):
  - Voice mode (`core/voicemode.h`): without the two program ROMs no CPU runs; MIDI notes 36-59 start
    the 24 factory sounds on the µC from the sound ROMs' own directory (the last 19-byte records of
    MS2 and MS4, decoded in `docs/research.md`, "Voice mode"), with the OS's defaults measured on the
    emulated OS: the note map, each sound's level and the velocity law, the hi-hats' and cymbals'
    decays on the OS's 1.2288 ms tick, the serial and tick timing, the dynamic filters' GAIN pulse.
    Against the OS-driven unit, all 24 notes at velocities 127 and 64: level within 0.22 dB,
    lengths alike, onsets -1.15 to +0.85 ms (mean -0.07; the OS's own spread is 1.3 ms). The panel's
    keys do nothing; the status line says voice mode in the host's wording. The host's first-start
    prompt test runs on it (all pass).
  - The warm session: the running unit's state (Z-80, CTC, SIO, LCD, µC, analog latches:
    `Board::saveState`) is saved with the RAM, so a reopened session carries on where it was (the
    LCD's page, the mode and bank LEDs) instead of booting; POWER still boots. A new instance, or
    a session without the state, boots as before.
  - Check set: golden renders `build/sp12-golden-5` exact (the OS path untouched by either);
    plugintest all ok (with voice-mode and session checks); host tests pass.
- 2026-11-25, accuracy round 4: the µC took a CPU register write only in slots without a carry, so
  when two carries met a waiting write was replaced by the firmware's next one (it writes a
  voice's fields 37 T-states apart and never checks). On a busy unit (two notes every 32nd, all 24
  sounds) 277 of 2560 writes were lost, which silenced voices or started them wrong (a hi-hat after
  a bass and a tom played nothing). Every slot now offers the write (uc.md 4.6, the 74LS670s' own
  write port): 0 lost. Renders against golden-4: idle exact, the others up to -10.8 dBFS (the
  notes that now play); new golden `build/sp12-golden-5`. CPU unchanged (dense 2.42 %); service
  checks 24/24; corners all ok.

- 2026-11-25, CPU round 1: dense 3.25 -> 2.44 % of a core at 48 kHz (busy 3.17 -> 2.40, all nine
  outputs 4.15 -> 2.41); both dynamic filters sounding without a break 31.6 -> 5.4 %.
  - The SSM2044 stage solve: its bracket safeguard bisected after Newton had converged (a step
    landing on the bracket end it had just set), 10.2 iterations a solve; now 1.8. The stored
    f(u - v) from the last tanh, corrected to first order (saves one a solve).
  - The decimator's two dot products in eight partial sums (vectorised): 0.60 -> 0.22 % each.
  - Not bit-exact: against round 2's golden renders the largest difference per workload is
    -147.7 (one), -145.7 (busy), -133.6 (channels), -140.3 (dense) dBFS, idle exact: the float
    sums' order and the solver's 1e-12 V tolerance, under the unit's own hiss (-110 to -131 dBFS).
- 2026-11-25, accuracy round 3: four more recordings searched for isolated ch1-2 toms; none (beats,
  user tunings). The dynamic filters' remaining gap waits on data (above).
- 2026-11-25, accuracy round 2: the outputs' hiss from data sheets (`core/hiss.h`), always on and
  running while the unit sleeps: the SSM2044's input noise (its 90 dB S/N: 5.7 nV/√Hz) filtered at
  the filter's cutoff, the TL084 followers, the mix amp with its noise gain. Idle levels: ch1-2
  -110 dBFS RMS (filter at rest), ch3-6 -127, ch7-8 -131, MIX OUT -121 (MIX 7.5). Renders against
  round 1's golden: -105 dBFS (the hiss alone). CPU +0.3 % (dense 2.97 -> 3.25 %).
- 2026-11-25, accuracy round 1:
  - Service checks: `tools/service/check.py`, 24/24. E-mu's debug EPROM (v1.8) runs on the emulated
    unit: CTC R/W and interrupts, SIO, buttons, sliders 0/255, footswitches, MIDI loopback, the
    1 kHz sound test on all eight outputs (1001.60 Hz, 26 samples a cycle; 4.87 V on ch3-8), the
    DAC trim reading 800, the metronome every 594 ms, the dynamic buttons (trimmed: a hard hit reads
    200), the Turbo sound memory and the NV RAM across a power cycle. The last two first failed: a
    CPU sound-memory access just after an address write used the old address (the -WAIT lets the
    µC take the write first; fixed).
  - The pads were mirrored (PLAY 1 played PLAY 8's sound): the B2 program ROM reads the Rev 2
    panel's play switches the other way round (cpu.md 5.2, the manual's B1/B2 note). Now PLAY 1 is
    BASS 1 on the BASS output, and a sample lands on USER 1.
  - The dynamic filters' rest pole: 828 Hz (a linear estimate of the 1.3 kHz trim) to 1555.9 Hz, by
    running the trim procedure on the model (Q from +15 V through R111 4.7k, 2.55 mA: the saturated
    oscillation runs at 0.84 of the pole). The ch1-2 toms at 6.4-9.6 kHz, 50-150 ms: D1HaElftAKo
    +12.1 -> +5.2 dB, +11.9 -> +4.6 dB; lI0LTmcoc8Q +9.1 -> +2.1, +6.4 -> -0.6 (real minus model).
  - The sampling path's anti-alias filter (soundmem.md 4.3) from its transfer function: DC gain
    1.1545, -3 dB 13.3 kHz, notches 17.5/19.3/22.5 kHz, as the transcription's own solver; the
    preamp's gain paths and the pot's loading. A 440 Hz sine sampled through the OS comes back at
    440.00 Hz, 2.50 s, at the level the chain predicts (0.086 V, 0.092 V computed).
  - CPU: the round's cost is the anti-alias filter while sampling only; the figures above are the
    first true ones (the bench's copy bug).
- 2026-11-25, build: phases 0-5, first playable. OS 2.6 boots on MAME's Z80 (zexdoc, zexall clean),
  "Clear All Memory" through the firmware's own SET-UP 23/12 makes a new unit, the 24 factory sounds
  play from the pads (with the dynamic buttons' velocity) and from MIDI notes 36-59 on their default
  channels; first comparison: 26 041.67 Hz confirmed against the recordings (owner's manual 27.5 kHz
  ruled out).
