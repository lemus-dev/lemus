# Common gotchas

Bugs that hit two or more machines, and how to check a machine for each. Every plugin in a
release is checked against every entry (`tools/release/README.md`, step 2), and a new machine at
its ship gate (`CONTRIBUTING.md`). A bug that turns up in a second machine goes in here, whoever
finds it, without asking first. A new entry means checking every existing machine for it; each one
that fails gets its own entry in Lemus's bug list.

`RULES.md` has what every plugin does the same and the traps that bit one machine.

Entry: **the bug.** What to do, and the plugins it hit. Check: how to find it in a machine.

## Behaviour

- **Typed text lands somewhere else.** Typed text is read on the scale the readout shows: a
  parameter whose text isn't its raw value needs a `withValueFromStringFunction` inverting it, and
  a test that every readout types back (a typed 5 sent knobs to their top on the SP-12,
  Drumulator, Bass Station Rack, SH-101, 808, 606).
  Check: the machine's own test types each readout's text back into it and gets the same value.
- **A new kind of bar control, unasked.** Ask before introducing a new type of button in the bar
  (RULES.md). te-comp-2a's LEVEL (what 0 dBFS is in dBu) went into bb-exciter-362 and ap-exciter-104
  too, for the job the RAT's INPUT already did; bb-exciter-362 has the RAT's INPUT since 2026-12-12.
  ap-exciter-104 and te-comp-2a too since 2026-12-13.
  Check: each control in the machine's bar is one a released plugin's bar already has, by the same
  name, or was asked about.
- **POWER comes back at once.** POWER doesn't share the load's warm path: a load that runs the boot
  ahead makes POWER come back at once. Time a power cycle against the unit's own boot
  (ob-poly-1000, em-digital-p1; al-fx-quad2; on 2026-12-12 eight more: al-fx-quad, al-fx-quadgt,
  ac-digital-vc, ob-poly-xp, ko-digital-1 and three unreleased).
  Check: the machine's plugin test cycles POWER and times the first sound and display against the
  unit's boot (`qv2plugintest`). In the code, `setPower` or `setPowered` reaches nothing that runs
  the boot off-line (a `runSilent`, `idle` or `boot` of a fixed number of seconds).

## Real time

- **Allocation on the audio thread.** No allocation, string work or lookups by name on the audio
  thread for a control change, a note, a MIDI byte or falling asleep (the MS-20 lowered every
  control's name on each knob move, 34-62 % of its cost; te-comp-2a allocated 128 KB going to
  sleep; ob-poly-xp's MIDI deque every 4 KB; al-fx-quad2 swapped its MIDI out buffer away each
  block, so the next byte reallocated). A part a control moves is set in the parsed netlist,
  never parsed again (ro-drums-909's BD PITCH, 8.9 M instructions a move).
  Check: no shared test yet. Read the paths a control change, a note, a MIDI byte and falling
  asleep take in `processBlock` for `new`, containers that grow, `juce::String` and lookups by
  name; the paced deadline test shows the cost of the ones its workloads reach.
- **One-off work in a block.** One-off work goes off the audio thread before it is needed: a POWER
  switch's operating points are solved while the unit is off (mo-mono-mmd's were 146 M
  instructions, 11 blocks), and a recompiler is warmed at the first boot on a board thrown away,
  its code kept across the reset to the exact power-on state (ac-digital-vc compiled 3-9 ms on a
  knob's first move).
  Check: POWER on and each control's first move, measured paced (`lemusdeadline_instrument|fx
  <id> --paced`, at 128 and 1024): no block misses.
- **NaN input.** Input from the host can be NaN or infinite: take it as silence before it reaches
  any state, and test it at the converter or meter, where a reverb's tail can't hide a dead input
  (a NaN in a filter state silenced al-fx-quad and al-fx-quad2 until reset).
  Check: the machine's plugin test feeds NaN and infinity, then silence, and reads the converter
  or meter coming back.
- **A boot thread under an offline render or a rate change.** A firmware that boots on its own
  thread is waited for in `processBlock` when `isNonRealtime()`, or an offline render starts silent
  (al-fx-quad2 in lemus-render); it prepares at the newest rate, again if `prepareToPlay` changed it
  meanwhile, and the latency reported meanwhile is that rate's (al-fx-quad, al-fx-quadgt,
  al-fx-quad2).
  Check: lemus-render renders a fresh instance with sound from the start; the plugin test prepares
  at a second rate during the boot and reads the rate and latency it ends on.

## The shell

- **A sequencer that stops in Bitwig and Cubase.** A machine whose own sequencer or arpeggiator
  plays with no notes coming in reports an endless tail (`getTailLengthSeconds()` infinity, JUCE's
  kInfiniteTail): Bitwig's default suspend ("Trust plugin") and Cubase stop calling a plugin once
  its tail has passed with no notes in, except on the selected track, and the sequencer stops for
  good (ro-mono-303, a user in Bitwig; ro-drums-606).
  Check: every machine with its own sequencer or arpeggiator returns infinity from
  `getTailLengthSeconds()` through the shell.
- **A panel that does nothing until Play.** Some hosts don't call a plugin while they're stopped or
  while it's silent, and a panel whose keys wait for the next block is dead meanwhile (al-fx-quad2 in
  Reaper; every machine whose panel needs its firmware or sequencer to run). While an editor is open
  and the host isn't calling, the shell runs the machine itself, on silence
  (`LemusProcessor::runIdle`), so a machine's `processBlock` is called from a thread of the shell's
  too, never at the same time as the host's.
  Check: the machine's own plugin test (`tests/plugin.cpp`, "The host stops calling").

## Circuits

- **A thump after a reset.** A reset (power-on, session load, sleep) lands on the DC operating
  point with the inputs' averages in it, or the first note thumps through the coupling capacitors
  (se-mono-p1's C143, 0.28 of full scale); the averages from the controls as they are at the wake,
  not as they were at the sleep (ro-poly-j8's HPF, 5.5 dB loud chord onsets).
  Check: the first note after a power-on, a session load and a wake (with a control moved while
  asleep) starts as a later note does.

- **A converged Newton step refused.** A Newton solve kept inside a bracket replaces a step that
  isn't strictly inside it with the midpoint, and only then tests the step's size. At the root the
  step lands on the bracket's end (the last residual's sign put the end there) and is refused, and
  the solve bisects from scratch: an unreleased compressor's side chain took 22-40 iterations on
  5 % of the samples of a drum loop, its worst block 4 times its mean (2026-12-19); ob-poly-xp's
  CEM3374 events stopped up to 0.14 us short until its retry (2026-11-16). Test the step's size
  first.
  Check: in each bracketed Newton solve, a step under the tolerance is taken before the bracket test
  (or a step on or a hair past the bracket's end is clamped to it, as ob-poly-xp's retry does); a
  histogram of its iterations over a loud workload has no tail at the bisection count.

## Firmware

- **A long SysEx cut off at MIDI IN.** A host hands a whole SysEx (and a whole .syx file's
  messages) to the plugin at once, and the emulated cable then takes 3,125 bytes a second, so the
  queue in between holds everything the unit's biggest data dump sends, or the rest is dropped and
  the unit shows an error or loses data. Size it from the unit's own biggest dump, with room for
  two (ka-drums-100 held 1 KB, a full memory is ~29 KB; ya-drums-30 8 KB against up to ~64 KB;
  em-digital-p1 64 KB against E-mu's 67,840-byte factory bank). One message can't pass 65,535
  bytes: JUCE's MidiBuffer keeps an event's size in 16 bits.
  Check: a test sends the machine's biggest dump (or that many bytes of its maker's SysEx) in one
  block, then a note, and the note sounds only once the cable has carried every byte.
- **A long SysEx lost at MIDI OUT.** The plugin gathers the UART's bytes into whole messages for
  the host. A SysEx over 4 KB was thrown away (al-drums-16, ev-fx-3000, al-fx-quad, al-fx-quad2,
  al-fx-quadgt, ya-drums-30, ka-drums-100, ro-drums-707, em-drums-12) or sent as a broken 4 KB piece
  (ro-poly-aj2, ka-digital-5m, ko-digital-1, em-digital-p1), and the rest of it was then read as
  running status, a flood of made-up messages. ac-digital-vc lost any SysEx whose F7 came in a later
  block than its F0: none of its dumps got out. So the unit's own memory dump never reached the DAW.
  Hold a SysEx up to 65,535 bytes, the most one JUCE MidiBuffer event carries (reserved ahead, so
  nothing allocates on the audio thread); past that, drop it and skip to its F7.
  Check: a test makes the unit send its biggest dump and the host gets it as one message, F0 to F7,
  every byte, and so does one that spans many blocks; where no message the unit sends is over
  4 KB, say which is its biggest.
- **MIDI IN slower than the cable.** A byte every 320 us is the cable's pace. The board that waits
  for the firmware to read a byte before putting the next on the line leaves an idle bit after
  each (ro-drums-707, 10 % slow; ya-drums-30, 4 %), and one that offers a byte slot only where the
  CPU has run since the last gets one byte in two (ka-digital-5m, half speed). Every note and chord
  comes late, not only SysEx.
  Check: the long-SysEx check above times the note after the SysEx: it should sound at
  bytes x 320 us plus its own latency, within a few percent.
- **LCD line 2 stale.** An HD44780 in 2-line mode counts its address 27h → 40h and 67h → 00h (and
  back): an OS that writes both lines in one run of 80 leaves line 2 stale otherwise (ko-digital-1,
  ev-fx-3000; em-drums-12).
  Check: the machine's HD44780 model wraps both ways, in a test.

## Drawing

- **Blurred LCD dots.** Draw dot-matrix LCDs in whole screen pixels: an image at the screen's
  resolution put down 1:1, with a clear margin (the renderer softens an image's outer pixels off the
  pixel grid), touching dots rounded from each character's corner. Look at 100, 125, 150 and 200 %
  (float rectangles blurred in seven machines: both QuadraVerbs, QuadraVerb 2, M1, SP-12, HR-16,
  Virus).
  Check: the editor's snapshot (`lemustest_instrument|fx --snapshot <id> <png>`) at each scale.
- **Uneven LCD dots.** A dot whose edges are rounded to whole pixels on their own comes out one
  pixel wide here and two there wherever a dot isn't a whole number of pixels: a T's stem looked
  bold (ya-drums-30); a glyph's columns went one and two pixels wide in turn at 1x
  (ka-digital-5m); at 1x ev-fx-3000's dots also left a pixel row empty through its whole top line,
  hard to read (2026-12-16); ka-drums-100 had it at 1x and uneven spacing at 2x. Where whole
  pixels keep a character's width within a pixel, every dot the same whole number of pixels, every
  character the same whole number of pixels from the next, a pixel clear of it, inside the glass
  (machines/ry30), with a pixel between dots only from 4 a dot (at 3 the gap takes over half a
  dot and the text goes pale: machines/r100). Otherwise (under 2 pixels a dot, where whole pixels
  can't keep the shapes and a dot's gap beats against the pixels, stripes at 1.6-1.9 on the K5m;
  or a width rounded more than a pixel off), each lit dot fills its cell by area in the ink its
  dot and gap average to, (dot / pitch)^2 of the way from the glass, each character from a whole
  pixel (machines/k5m; machines/h3000 and machines/r100 do both). With "Blurred LCD dots" above.
  On 2026-12-16 only ro-poly-aj2, ya-drums-30, ka-drums-100 and ev-fx-3000 held at every scale;
  al-drums-16/16b, ko-digital-1, em-digital-p1, al-fx-quad, al-fx-quadgt, al-fx-quad2, em-drums-12
  and ac-digital-vc failed at 1x, ka-digital-5m at 2x; all fixed the same day.
  Check: the editor's snapshot at 100, 125, 150 and 200 % (the machine's plugin test `--scale`),
  the LCD zoomed: along a line every dot is the same size, the same character looks the same
  wherever it stands, and no pixel row or column runs empty through a line.
- **The whole panel redrawn at rest.** An open panel at rest draws nothing: its timer compares what
  it shows with the last tick and repaints only what changed, the whole panel only when all of it
  did (POWER, a boot, the ROMs) (al-fx-quad, al-fx-quadgt, al-drums-16/16b: a user's report of high
  CPU with the window open on Linux; al-fx-quad2, em-drums-12, se-mono-p1, ro-drums-909 and others
  after them).
  Check: `lemustest_instrument --idle <id>` or `lemustest_fx --idle <id>`.
- **The whole panel redrawn at every mouse move.** Moving the mouse redraws the panel only when the
  control under it changes: compare the hover with the last one before `repaint()` (al-fx-quad,
  al-fx-quadgt, al-drums-16/16b: a user's report of high CPU while the mouse moves, 2026-12-22).
  Check: `checkHoverRepaints` in machines/qv/tools/plugintest sweeps the panel and counts.
- **A lamp's flash missed.** The view looks 30 times a second, so a firmware's flash under about 35 ms
  can come and go between two looks: the board keeps what was lit since the last look, and the view
  takes that (em-digital-p1's MIDI LED, ko-digital-1's START/STOP).
  Check: count the flashes the view would see against the firmware's own.
- **A cable you can't see.** Every rear jack wired to the DAW is drawn as ro-drums-909's REAR draws
  it: the plug end on over the jack (its metal ring and black boot), its cable hanging below the
  panel, and at the cable's end a tag naming the plugin output it reaches ("BD output"; "BD: off in
  DAW", dashed, when the host has that output off). The main outputs are always plugged and tagged
  ("Main L out", "Main R out"). A ring round the socket alone went unnoticed (ro-drums-707,
  2026-12-16). On 2026-12-16 only ro-drums-909 and ro-drums-808 drew all of it; em-drums-12's tags
  never say "off in DAW", and every other plugin with a REAR had no tags.
  Check: the REAR snapshot with a cable in an output the host has on, one in an output it has off,
  and one in every individual out: each shows its plug, cable and tag, the tags name the outputs as
  the DAW lists them, and none overlap.

## Platforms

- **Silent on Windows after hours.** `long` is 32 bits on Windows: sample counters, and anything
  shifted past bit 31, are `int64_t` (both QuadraVerbs and the M1 went silent for good after hours;
  em-drums-d's `1L << 40` constant wouldn't compile there, and its saved resampler phase changed
  size). Grep a machine for `long` before its first Windows build (al-drums-16 had the same
  resampler and constant).
  Check: `grep -rnw long machines/<id>`: no counter or shift that can pass bit 31.
- **Linux builds break on a missing include.** Include what you use: Apple's headers pull in
  `<cstddef>`, `<cstdint>`, `<string>` and `<algorithm>` that Linux's don't, so `size_t` and friends
  break only there (ko-mono-20's vco.h, em-drums-d's analog.h, GitHub #9 and #10; ro-drums-707's
  hd61602.h, caught by the pre-tag Linux build, 2026-12-16).
  Check: before the tag, the Linux build in Docker with libstdc++ 13 installed, as GitHub's
  ubuntu-22.04 runner has it (`build/linux/rel-707b-build.sh`): gcc 11's headers, the image's own,
  let the 707's `std::begin` without `<iterator>` through, and the public tag run then failed.
- **A Mac VST3 that Live doesn't list.** A bundle is signed last: a file that goes in after the
  signature (the licence, the notices, JUCE's moduleinfo.json) breaks it, and Ableton Live skips a
  VST3 whose signature is broken ("a sealed resource is missing or invalid" in its PluginScanner.txt)
  while the AU still loads. macOS and most hosts load it, so nothing here showed it (nearly every Mac
  release up to 2026-12-13).
  Check: `codesign --verify --strict` passes on each bundle in the .pkg (`pkgutil --expand-full`);
  `tools/release/mac.sh` stops if one doesn't.
- **A tagged source that doesn't build.** Several sessions share one working tree, so a path commit
  (`git commit -- machines/<id>`) takes in whatever else is uncommitted in those files, such as
  another session's include of a header that isn't in git yet (bb-exciter-362 and ap-exciter-104
  took in `#include "host/Rack.h"`, and bb-exciter-362's first tag failed its Mac build).
  Check: before tagging, build the machine from `git archive` of the commit, not from the working
  tree.

## The website

- **An effect's card plays the dry source.** The home page's card plays the first clip on the
  plugin's page (`cardClips` in website/src/data/cards.ts), so an effect whose page lists the dry
  source first plays nothing of the effect there. The dry takes always go last (al-fx-quad,
  al-fx-quad2, al-fx-quadgt, lx-fx-v, al-comp-3630 and bb-exciter-362 all opened on the dry source
  until 2026-12-13).
  Since 2026-12-19 an effect's clips carry their dry take (`dry` in the page's clips; the player's
  Wet/Dry switch plays it from the same point), so no dry take is a clip of its own.
  Check: on each effect's page every clip with the effect names its dry take, none of the clips is
  a dry take, and its `cardClips` entry is the first clip.
- **A clip of the ROM's sounds.** A demo that plays a machine's ROM sounds one by one (each pad,
  each factory sound, each hit plain then accented) hands out the maker's samples, which are its
  copyrighted recordings: anyone can cut the hits back out. Demos are music played on the plugin,
  never the sounds in turn (decided 2026-12-16; em-drums-12's "The factory sounds" and al-drums-16
  and al-drums-16b's "The 16 pads" came off the site that day, and ro-drums-707's never went up).
  An analog voice's own hit or sweep is the circuit's output, not sample data (ro-drums-606's "The
  seven voices", ro-mono-303's cutoff sweeps).
  Check: no clip on a sample-based machine's page or in its brief to Codex plays its sounds one at
  a time; `grep -n "file: '" website/src/pages/*.astro` and read each title.
