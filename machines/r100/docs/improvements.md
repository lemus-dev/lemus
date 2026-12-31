# Kawai R-100: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the firmware (`docs/firmware.md`), the PCM chips'
reading (`docs/pcm.md`), the audio stage (`docs/circuit.md`) and the comparisons with real units
found it, and what is planned. "Unit E" is the R-100 with the electronic kit in YouTube GmokQA0A7cE
(every sound struck one at a time, dry, mono); "unit S" is va3-FGkqRgs's, playing the stock kit.

## Known inaccuracies

### Sound

- **The highs** match within about 1 dB to 15 kHz (accuracy 3). C41 in the stereo mix is 22 pF where
  the service manual draws 100: fitted to three units (docs/circuit.md, 8), so between 19 and 33 pF,
  0.7 dB at 14 kHz either way.
- **The stereo pair's timing.** Whether the DGU pairs L with the same frame's R (28.8 us apart, as
  modelled) or the next frame's (3.2 us) is open: the schematic can't say, and the recordings show
  about 0 us between their channels, which fits neither (they may be one jack on both channels, and
  Opus's high-band stereo coding loses the phase anyway). It matters only to L/MONO with nothing in
  OUTPUT R, which carries (L + R) / 2: with 28.8 us a mono capture loses 7 dB at 8 kHz and has a
  null at 17.36 kHz. Waits on data: a capture of the L/MONO jack alone, or of L and R uncompressed.
- **The level law** is linear (level / 127), from 176 of unit E's hits (`docs/pcm.md`, "Level";
  fitted under the earlier sample reading, but a hit's level against its own sound's loudest doesn't
  depend on it).
  The firmware's clamp leaves no level between 7Fh and 6Eh, but unit E has hits 0.3-1.1 dB under its
  loudest. Waits on data: hits at known LEVEL and velocity.
- **KAB BD1 and BD3** come out 5-11 dB fuller at 300-630 Hz than unit E's. Nothing in the audio
  stage shapes that band (docs/circuit.md): the recording chain or the voice fit.
- **The audio stage's guesses** (docs/circuit.md, "Modelled, guessed, left out"): METRONOME VOLUME
  50K linear, the HC123 A inputs taken low, F1 read as 222, U45's 13 V swing, the gates taken as
  buffered (12.5 and 10.2 kHz; unbuffered would be about 5-7 kHz). Not modelled: crosstalk in the
  switches' INH window, the I-V converter's settling, the power-on thump. L/R crosstalk through SG
  (-23.8 dB at METRONOME VOLUME half) follows from the drawing and is unchecked.

### Behaviour and features

- **SYNC:** the unit misses a clock that follows a Start or another clock too soon: 4 ms after,
  24 of 100 starts just past a bar line played a clock late; 5 ms after, none, nor of 200 at 6 ms.
  A start's first clocks go out 6 ms apart.
- **SYNC: PATTERN** (2026-12-31; `firmware.md`, "Playing patterns from notes"). A pattern another note's follows right away loses the steps in its
  last 50 ms, as digits count only once the unit has stopped. A note within about 50 ms of the last key's (a strummed chord, live) can start up to 15 ms late, once,
  and one let go within 60 ms of coming that close may not sound. With the panel left at another page the first step comes up to
  50 ms late, after an ERASE's message up to 1.5 s. About 1 start in 30,000 plays a clock or two early: the unit's own.
  A key of the panel held down as a note begins is let go for it and pressed again after it, which the unit takes as a second press. The keys
  that count only as POWER comes on (ALL CLEAR) do nothing with SYNC on PATTERN. A new tempo in the 50 ms before a note that comes over a held one can start
  it up to 26 ms early, once. A project saved right after SYNC leaves PATTERN under a note, or with the plugin bypassed then, can open as the note had it (playing, on MIDI clock): SYNC to
  PATTERN and back puts it right.
- **SYNC: HOST:** about 1 stop in 600 is lost (the unit's own, the same place in `firmware.md`): it plays on until the DAW starts and stops again.
- **Not emulated:** the RAM cartridge (RC-16), the tape interface, the HH and START/STOP
  footswitches, and the SYNC IN/OUT, TAPE/CLK IN, TRIG.OUT and CLK OUT jacks.
- **Kits:** SERVICE puts Kawai's electronic (KAB) or jazz/fusion (KAC) sound ROM in U24's socket, if
  it's in the ROM folder. On the unit that was a chip swap with the power off; here the
  sounds playing stop and the pattern goes on, with the memory as it was.
- **The factory memory:** with Kawai's factory settings SysEx (R100.syx) in the ROM folder, a new
  instance's memory holds the factory demo (patterns, songs 00-04, chain 0, KAWAI R-100 DEMO),
  received through MIDI IN as the firmware takes a dump; without it, the memory starts erased.
  Kawai's file has a fault the firmware answers with ERROR (docs/firmware.md, "Data dumps"), so
  song 04 loses its last step (pattern FF) and the stale bytes after it. What song 04 held on a
  unit that left the factory waits on data: a dump of one that still has it.

### UX

- SAVE/LOAD's LED isn't traced. P2 bit 0 pulses around the tape or cartridge routine.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Unit E (GmokQA0A7cE) | `private/r100/reference/youtube/` | every electronic-kit sound one at a time, over velocities and TUNE settings; dry, mono; Opus | kit KAB; TUNE, level fitted per hit |
| Unit E (u19EKW4UNs8) | same | its patterns | kit KAB |
| Unit S (va3-FGkqRgs) | same | the electronic, jazz and stock kits in patterns (stock from about 8:15) | unknown |
| Ice Station Studio | `private/r100/reference/oneshots/icestation` | all 24 stock sounds alone, 44.1 kHz 16-bit, uncompressed; 4 ms fade-in, end fades; the bass drums, SD1 and TOM MID clip | stock kit; TUNE 0, BD3 at -2; output not stated |
| jbr9KAT-Lik | same | a tour: the stock kit at 2:25, the electronic at 3:03, editing sounds at 6:27 (a TUNE sweep at 403 s, a PAN sweep at 410 s), the outputs at 7:45; voice over | unknown |

## Budget

- **CPU:** `r100bench`'s `outs` (all eight voices, the eight OUTPUTS on) under 3.5 % of a core at
  48 kHz. Last measured: 2.5 % (2026-12-16, load average 11).
- **Check set baseline (2026-12-13):** golden renders `build/r100-golden-7` (after the 2026-12-19 level); `r100corners` PASS
  at 44.1/48/96 kHz; SPICE suite 48/48; service checks 22/22; paced deadline worst 6.3 % at B=128,
  5.4 % at B=1024, none over.

## Plan, in order

Waits on data: the level law (hits at known LEVEL and velocity); the stereo pair's timing (the
L/MONO jack alone, or L and R uncompressed); whether hard pan is the chip's full gain (a centred
sound against the same sound panned, on one recording with known gain).

## Tried and dropped

## Declined

- **Revision B as a choice beside C** (2026-12-15): C loads, and B's files only if C's are missing.
- **Another panel depth** (2026-12-15): the drawing keeps the photos' 288.8 mm.

## Done

- 2026-12-31, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the 100 stored patterns.** SYNC's list has OFF, HOST, PATTERN; the
  app has it too, OFF and PATTERN. What it does: `README.md`; what the firmware needs of it, measured: `firmware.md`, "Playing patterns from
  notes". The notes and the DAW's clock under them are shared (`host/PatternNotes.h`), the hand on the panel is the R-100's own
  (`core/patternplayer.h`). PATTERN is a new parameter, "patterns", not automatable since it changes the latency (0.4 -> 50.4 ms); "sync"
  stays the switch it was. With it off the sound is the same to the bit (14 sessions of 9 s, hashed). It costs 0.06 % of a core. The
  checks every machine with it has are in `tests/patterns.h`. Lesson: 17,835 pages reached by up to four keys were tried, and three kinds kept the
  hand waiting for ever (a message over the page, a step recording, START and ERASE pressed at once).
- 2026-12-31, fix (found on the way; unreleased): **after SYNC: HOST and OFF again, START ran and nothing played** until POWER was switched off and on.
  The plugin set only the unit's INT/EXT bit; its own clock, a timer's interrupt, stayed off. `Board::setMidiSync` now does all the
  unit's SYNC page does.
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`,
  `host/MidiClock.h`), as every machine that waits for a bar line; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  The firmware itself counts a clock too many at about one jump of the DAW's in 300 (the same bytes to the sample play right the other times): left. A loop is started at its wrap also inside a block, and makes
  the same choice every time round; a stop always reaches the unit, also when the DAW changes its block size. The rules are played
  against a DAW at random in `tests/follow.cpp`, and on the unit in `lemustest_r100`.
- 2026-12-25, fix (found in a review; unreleased): **a session opened at another rate than it was
  saved at began too slowly**: its first 55 samples or so, 96 kHz to 48. The resampler took its count
  from the old rate's place in the ring; the place comes from the count now (`core/resampler.h`,
  `setCount`). `r100plugintest`, "at its speed from the first sample".
- 2026-12-25, fix (found in a review; unreleased): **with the DAW's bars off the clock's grid, a loop
  could stay silent for good**: its only bar line rounded to a clock past the loop's end, and the
  start waited for it every time round. The rounded one is looked at now (`host/BarLine.h`).
  `lemustest_r100`, "a loop whose one bar line is just before its end".
- 2026-12-25, fix (found in a review; unreleased): **a long block and then a short one still left a
  one-bar loop silent some times round.** How late the start may be was taken from the short block,
  not from the one the loop wrapped in, and was lost where the start came a block later. It is kept
  from the jump to its start now. `lemustest_r100`, "a loop of a bar at 240 BPM".
- 2026-12-25, fix (found in a review; unreleased): **a session saved at 176.4 or 192 kHz and opened
  at a lower rate played far too slowly**, for longer the longer it had played. The resampler had
  counted more in than its position told and made that up a sample at a time. A load drops it now
  (`core/resampler.h`, `setCount`); at the same rate it plays on as before. `r100plugintest`,
  "opened at 48 kHz".
- 2026-12-25, fix (found in a review; unreleased): **a save in the very first block** of a session
  that fell back to its copy of the memory read the running unit. It is saved as loaded now.
  `r100plugintest`, "saved again at once, keeps its SRAM".
- 2026-12-25, fix (found in a review; unreleased): **a loop that ends just past a bar line** (less
  than half a clock) lost that bar's first step: the bar line was taken for the loop's end
  (`host/BarLine.h`). `lemustest_r100`, "a loop's end just past a bar line".
- 2026-12-25, fix (found in a review; unreleased): **in blocks of 4096 or more a loop of one bar was
  silent some times round.** A DAW that doesn't cut its block at the loop's end gives the next one
  well past its start, and the pattern waited for the next bar line, the loop's end. After a jump a
  start up to a block late is still on its bar. `lemustest_r100`, "a loop of a bar at 240 BPM in
  blocks of 1 to 4096 samples".
- **2026-12-21, 0.1.2: a data dump from the host, and the factory memory.** MIDI IN's queue held
  1,024 bytes and the plugin hands a host's SysEx over at once, so a dump over about 1 KB lost the
  rest and the unit showed ERROR. The queue now holds 64 KB (a full memory is about 29 KB on the
  line); a state saves only the queued bytes, so sessions load as before. Found loading Kawai's
  factory settings SysEx, which is now an extra: with it, a new instance starts with the factory
  demo (above, "The factory memory"). The first instance takes about 0.1 s more to open. Checks:
  r100plugintest's "factory memory" (the tables, chain 0 plays, SYSTEM EXCLUSIVE left OFF, a 14 KB
  dump from the host goes in whole).
  Lesson: a buffer between the host and an emulated serial port has to hold the largest message
  the unit takes, since the host doesn't pace it; size it from the unit's biggest dump.

- **2026-12-21, 0.1.1: deleting the track froze the host on Windows.** Reported by users the day
  after 0.1.0 (Cubase 15 and Studio One on Windows: deleting the track or closing the project hung
  the host, or hung then crashed it). The case's grain was a function-local static `juce::Image`
  (plugin/PanelDraw.h). On Windows a native image is a Direct2D one, and it holds JUCE's shared
  DirectX object, so the Direct3D device outlived every editor and was released in the DLL's static
  destructors, under the loader lock. No other machine keeps a static image. The grain is a
  software image now: it holds no DirectX, and Direct2D converts it as it draws it, which happens
  only when a still layer is redrawn. Every panel, REAR and SERVICE snapshot is identical to
  0.1.0's on macOS, where the whole delete sequence (state, editor, processing, release, delete,
  twice) also ran clean before the fix. Lesson: nothing that holds a native graphics resource goes
  in a static; Windows can't be checked here (the runners have no ROMs, and without them the panel
  is never made).

- **2026-12-20, the ship gate.** Played in Test DAW and approved. Every check in common_gotchas.md
  holds: two tests added (the LCD's address wraps both ways, every readout types back), and the
  board's MIDI out buffer is reserved, so TxD never grows it on the audio thread (bit-exact against
  `build/r100-golden-7`). The first note after a power-on matches a later one to -112 dB. From a
  clean archive of the release commit: r100plugintest, lemustest_r100 and lemustest_instrument pass
  on macOS (auval arm64 and x86_64, every bundle's signature verified), on Linux in Docker with
  libstdc++ 13, and on Windows (lemus-build run 50690342622).

- **2026-12-19, the level standard by the kick.** The standard now measures a drum machine by its
  default kit's bass drum (RULES.md). The stock kit has three; BD3, the loudest, peaked at -7.5 dBFS
  (BD1 -7.9, BD2 -7.8), so 0 dBFS is 4.8 V (was 5.7 V): BD3 at velocity 127 peaks at -6.0 dBFS and
  TOM LO at -4.5. Everything is 1.49 dB up, a gain and nothing else: `build/r100-golden-7` is
  `build/r100-golden-6` times 5.7/4.8 on all 24 renders (residual under 1e-6 of the peak).
  Plugin test, corners, service 22/22, `lemustest_instrument`, auval pass. CPU unchanged.

- **2026-12-16, ux 4: the LCD's dots are even.** At 1x each dot was rounded to whole pixels on its
  own, so stems came out one pixel wide here and two there, and at 2x the spaces between characters
  varied (common_gotchas.md, "Uneven LCD dots"). Drawn by area now at 1x to 2x, in whole pixels
  where they keep a character's width within a pixel (3x). Snapshots checked at 75 to 300 %.
- **2026-12-16, ux 3: REAR, METRONOME's output, SERVICE.** REAR is measured again (three photos
  fitted together, the jacks' spacing from the service manual: docs/panel.md) and drawn as the unit:
  the labels were up to 8 mm out. Its cables are the 909's, plug, lead and tag: L and R always in,
  OUTPUTS 1-8 where the host has that output on. A click on METRO. plugs a cable in: the click leaves
  the stereo mix for a new METRONOME output, as the jack's switch does (the cable is saved with the
  session). SERVICE shows the R-100CPU board and takes over from KIT: a click on U24, or on a ROM
  under the board, changes the sounds. The front's print is straightened and its case, keys, knobs and
  cartridge slot drawn closer to the photos. The sound is bit-exact against `build/r100-golden-5`;
  METRONOME makes an eleventh output, so `build/r100-golden-6` is the new baseline. CPU unchanged:
  `outs` 3.2 % at 44.1 kHz, 2.5 % at 48 (load average 11). Corners, SPICE, service 22/22, plugin and
  host tests, auval pass.
- **2026-12-15, ux 2: the two other kits.** KIT in the bar (STOCK, ELECTRONIC, JAZZ), a host
  parameter, saved with the session; a click goes to the next kit whose ROM is there, and a session
  on a kit without its ROM plays the stock one and says so. Each kit is bit-exact with a unit that
  has that ROM in the socket; the stock kit is bit-exact against `build/r100-golden-4`. Then the
  level: the stock kit's loudest voice is TOM LO (-4.5 dBFS), not BD3, so 0 dBFS is 5.7 V (was
  4.8 V) and TOM LO peaks at -6.0 dBFS, 1.5 dB down on everything, a gain and nothing else (golden
  renders `build/r100-golden-5`). CPU unchanged: `outs` 3.0 % (load average 14).

- **2026-12-15, accuracy 3: the stereo outputs' highs.** The stereo mix rolled off from 7.2 kHz, as
  the manual draws it (C41 100 pF); three units' recordings have about 22 pF (docs/circuit.md, 8),
  now the model's. Ours against the real unit over the A/B set, median: 4-8 kHz -2.1 to -0.6 dB,
  8-12 kHz -4.5 to -0.9, 12-16 kHz -6.8 to -1.1. A set of uncompressed single hits of the stock kit
  nulls against the model to 0.04-2 % of the energy for all but BD3 (TUNE -2, clipped: 6 %).
  `r100seq` events now land on their own sample: they were held to the next 64, so the earlier A/B
  scenes' hits sat up to 1.3 ms off. The A/B set is remade (12 scenes): the single hits, and
  patterns with every layered hit transcribed. SPICE suite, service checks 22/22, corners,
  r100plugintest and host tests pass; golden renders `build/r100-golden-4`; CPU unchanged.

- **2026-12-13, ux 1.** Walked CONTRIBUTING.md's UX list against the shipped drum machines'
  code (HR-16, TR-707, Drumulator, SP-12): the bar, status line, keys (click, right-click latch,
  Escape, keys by place, Space to the host), key list, knob handling (drag, Shift, double-click,
  wheel, tooltip) and parameter names come from host/PanelFrame.h or match them; warm load, POWER,
  sessions and the outputs pass r100plugintest. Fixed: the no-ROM status line now says revision B's
  firmware also works, as the HR-16's names its earlier firmware. Added: changing patterns from the
  DAW to the plan, as every sequencer machine has it. Bit-exact against the golden renders.

- **2026-12-13, cpu 1: nothing to trim.** Bench at 48 kHz (load average 15): idle 1.0 %, hit 1.7 %,
  kit 1.7 %, all8 3.3 %, outs 3.2 %, knobs 3.4 %; paced deadline worst 6.3 % at B=128 and 5.4 % at
  B=1024, none over. A profile of the bench: the audio stage's rebuild while a pot moves (`build`,
  `hold`, `discretise`: about 65 us every 4 ms, 1.6 % of a core, only while STEREO or METRONOME
  VOLUME moves), then the frame, the resampler and the CPU. An unchanged value already rebuilds
  nothing. What's left: the rebuild could take precomputed pot positions (not bit-exact: it would
  step the pot), about 1.5 % of a core while a pot moves.

- **2026-12-13, accuracy 2: the pan law.** Measured from one sound swept across in jbr9KAT-Lik (the
  sound-editing part of the tour, 410-416 s): each side falls from full at hard toward it, through
  -2.14 dB at centre, to -20.4 dB one step from hard away and nothing at hard away; every step
  repeats within 0.3 dB on the way back (docs/pcm.md, "Pan"). The guess it replaces (the near side
  full, the far side linear) was off by up to 2.1 dB on the near side and 3.4 dB on the far. A
  centred sound is now 2.14 dB lower, so 0 dBFS is 4.8 V (was 6.2 V) and BD3 at velocity 127 still
  peaks at -6.0 dBFS. CPU unchanged.

- **2026-12-13, accuracy 1: the sample format.** The words are log2 amplitudes in 1/128 octave
  steps, 2^((w & 7FFh) / 128), not floating point with a hidden bit (docs/research.md, "Evidence
  for the format"). Found from the A/B scenes: every drum decayed slower than the real units, +3 dB
  by 50 ms and +6 dB by 100 ms, the same in every band, and the same for loud and soft hits (so not
  the recording's chain). The firmware writes nothing to a voice after its start, so it had to be
  the chips. A waveform fit over 120 ms against 20 sounds: residual 12.7 % -> 4.9 % (drums 7-15 %
  -> 0.7-2.4 %); the log's slope fits at 2.0 octaves an exponent step on almost every sound. The
  decay difference is now -0.1 to +0.2 dB from 25 to 400 ms (median of 24 scenes). One channel of
  ours against the real clips: spectrum 4.1 -> 3.6 dB, frame by frame 15.6 -> 13.7 dB. The stock
  kit's loudest voice still peaks at -6.1 dBFS. CPU unchanged (outs 3.2 % at 48 kHz).
  - The stock kit agrees, on two more units: va3-FGkqRgs's hits fit with a median residual of 11.2 %
    against 23.4 % (better in 1342 of 1428 hits), jbr9KAT-Lik's at 3.6 % against 12-13 %. With the
    hits refitted under the log law the A/B set has 36 scenes, 10 of them the stock kit (was 3); the
    stock kit's decays agree within 0.6 dB.
  - Lesson: a fit over each hit's first 100 ms with a free gain can't see a law that bends the
    envelope slowly; compare each hit's decay against the recording over its whole length. The
    floating-point reading fitted 8-12 % and looked settled.

- **2026-12-13, phase 4 (audio stage) and the level standard.** The audio stage is rebuilt from the
  CPU board's and the PA-100's netlists (nodal analysis, exact discretisation, each output stepped
  at its slot): STEREO VOLUME with its loading, U6 (gain 11, C41 100 pF, the rails), C48/R47, the
  jacks' divider, the mono normal, the INDIVIDUAL outputs' filters. The metronome is in: the latch's
  MET.1 (accent) and MET.2 (beat) fire HC123 one-shots that gate HC00 oscillators (12.5, 10.2 kHz)
  into the mix through METRONOME VOLUME. The 4300h latch's bits are traced on the schematic: the
  TEMPO LED is bit 7, as the firmware suggested. SPICE suite 48/48 (every section within 0.0000 dB
  to 20 kHz; oscillators within 1.1 %), service checks 22/22. 0 dBFS is now 6.2 V, so BD3 at
  velocity 127 peaks at -6.1 dBFS (it was -10.2 at 10 V). CPU at 44.1 kHz: kit 3.7 -> 1.8 %, outs
  8.1 -> 3.6 %, on the same run. The A/B scenes' clips are remade: one channel of ours closer to the
  recording in 17 of 24, further in none.
  - Lesson: a model with coupling capacitors (22 ms to 0.6 s) can't hold every state to the sleep
    threshold: a full hit then runs 4.7 s before sleeping, and corners fail. `steady(eps)` holds the
    held voltages to eps and the rest to 100 eps; what a reset drops is under 1e-5 V.
  - Lesson: compare one channel of a stereo model against a mono recording. Folding L and R adds
    the slot offset's comb, which looked like a 9-15 dB loss of highs.
