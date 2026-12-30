# Access Virus C: what we know is wrong, and the plan

What the emulation gets wrong or hasn't checked, and what is planned. The firmware runs as it is
(OS 6.6) on an emulated 80C515 and on the dsp56300 engine for the DSP56362 (`docs/firmware.md`,
`docs/research.md`). There is no real unit to measure: recordings other people made are the
reference, and none with isolated notes has been found yet.

## Known inaccuracies

### Sound

- **Not compared with a real unit.** The DSP engine is the one Gearmulator's Osirus uses, so Osirus
  can't check the sound; only recordings of real units can. What there is (Reference data, below):
  phrases on known factory programs, lossy, notes unknown. First comparison (E73 PowerStrnJ, three
  sustained chords, the notes read from the spectrum): 3.5-5.3 dB mean difference per third octave,
  100 Hz-8 kHz, with no direction the chords agree on; below 600 Hz the guessed voicing dominates.
  Against Osirus on the same notes, 0.5-1.0 dB. Isolated notes on known programs would settle it.
- **Against Osirus, the firmware paths agree** (2026-11-11, see Done): the same DSP program, the same
  upload for all 768 flash programs but two bytes that change nothing, the same words for notes and
  every kind of channel message; sysex parameter changes on pages A, B and C, a single dump into the
  edit buffer, multi mode (15 of 16 parts: Osirus loads part 10's program wrong); banks A and B
  (a fresh memory's, copies of C and D) all 256 the same through the RAM window. Osirus has no panel, so the knobs and menus are checked against the manual instead.
- **The output stage, half of it.** The DACs (three CS4390s) are modelled from their datasheet:
  filter, noise floor, auto-mute (see Done; `docs/firmware.md`, "Audio in and out"). Not modelled:
  their distortion (THD+N -98 dB), and the op-amp stage between them and the jacks (gain, filter, the
  coupling capacitors' low cut), which the photos don't show. Waits on data: sharper photos of that
  corner of the board. **Assumption:** the DACs' auto-mute is wired on.
- **Sample rate 46,875 Hz (12 MHz / 256)**, from Gearmulator's notes, not checked against the
  firmware. The resampler to the host's rate isn't measured for quality; its peaks pass full scale
  by up to 0.2 dB (chord workload, 1.022).
- **Input converter not modelled.** The side-chain reaches the DSP as it is: no input circuit or ADC,
  and the DSP reads it 0.68 ms ahead of what it sends; the real converter isn't known (not in the
  photos). Waits on data, as the op-amp stage.
- **The inputs need a host that feeds an instrument's side-chain.** Onyx DAW does (`set_sidechain`,
  tried, see Done). Logic, Live, Cubase, Reaper, Bitwig and FL Studio (VST3) do, from their
  documentation and forums, not tried here; GarageBand doesn't seem to. An effect build of the plugin would work in all of them but breaks one
  plugin per machine.

### Behaviour and features

- **Firmware against the manual: checked** for every key and LED, STORE, LED MODE, category search,
  every menu's pages, MIDI DUMP TX, MIDI out and the power-on keys (`docs/firmware.md`). Open:
  - **STORE TO FLASH: the DSP's part is stood in for.** The program the DSP runs at P:$1000xx to hold
    the sector while the flash is written isn't in what this board has; the board does what the
    firmware asks of it (`docs/firmware.md`, "Store to flash"). Erases finish at once, where the chip
    takes about a second a sector.
  - After a MIDI program change, VALUE steps from the program last chosen on the panel until the
    program view is entered again. Taken as the firmware's own; not confirmed on a unit.
- **Fresh memory.** A new instance starts with banks A and B (battery RAM) as copies of flash banks
  9-11. **Assumption:** what Access put in RAM at the factory isn't known.
- **LEDs.** 12 are placed by wiring order only (LFO 2's and LFO 3's destinations, BPM): they never
  changed in the tests. Four lines that are always on (bits 5-6 of each latch) aren't identified,
  and scan positions 6B2-6B4 light nothing. The two LFO RATE LEDs are drawn as bright as the scanned
  ones, assuming the same current.
- **Panel.** How light the knobs and buttons are is a judgement between photos: they range from near
  the plate (daylight, top down) to light slate (studio light). The rear panel's MIDI THRU isn't
  emulated: the plugin's MIDI output is MIDI OUT.
- **A note sent with a program change** was once seen lost while the patch uploads
  (`docs/firmware.md`, "Sleep"); not seen again since the HREQ fix, not proven gone.
- **The recompiler's first use.** Code met for the first time compiles on the audio thread. An
  instance's first boot rehearses unheard on a board that is thrown away (every knob, four programs a
  bank) and keeps the compiled code, so what's left is code the rehearsal didn't meet: on a first pass
  over 16 programs a bank the worst 128-sample block is 1.3 ms, none over 2.67 ms (`viruscbench <rom>
  spikes 125 16 2`); a DSP mode not met before, past the four made ahead, about 1 ms
  (`docs/firmware.md`, "The recompiler at run time").
- **Windows: built, not played.** The VST3 and the standalone app build and package with MSVC and
  clang-cl (`windows-machine.yml`), and the host test passes there, but without the ROM, which the
  runner doesn't have: the Virus's own checks haven't run on Windows.

- **Its tests on an overloaded Mac.** Rendering offline, a block waits for the boot, 20 s at most. A boot takes 7 s on
  the Mac, more than 20 with several other tests running. Then `lemustest_virusc` can say "a block never came back" (its
  limit is 20 s too: `LEMUS_HANG_MS`) or that Reset doesn't make a new instance (the first of three boots wasn't
  waited out, the others were). Both made to happen on 2026-12-30: load, not faults.
- **SYNC (host/TempoSync.h).** Known, none of them reported yet:
  - While the DAW plays the unit stays awake with no note playing (3.6 % of a core instead of 1.1 %): the
    firmware tells the DSP of every clock, and a held DSP would lose its LFOs' place in the bar.
  - A new tempo in the middle of a song takes the firmware up to a beat: where a Start comes with it, one
    step is up to 55 ms off. The same at the first Play after a load, in a DAW that doesn't run a plugin
    before that (Reaper).
  - More than a clock past a 16th at Play (a track run ahead for other plugins' latency too), the first
    beat runs up to 9 ms early: where a chord ends then, a step of it may still come.
  - A chord held over a bar line where another Start goes out can play a step twice, 3 ms apart.
  - GarageBand's wrong first place after Play is put right within the 6 ms the clocks go late: at its 128
    samples a block, as recorded. In blocks longer than that the steps might be up to a clock late.
  - In bars that aren't whole 16ths (7/32), or a loop off the 16ths' grid, a Start can come inside a step.
  - The test that plays the DAWs' recordings doesn't listen inside a tempo ramp.
  - An Access dump sent as the DAW plays holds the clocks behind it back, as on one MIDI cable: 85 ms for a
    single.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Access's own Virus C (web demos, 2002) | `private/virusc/reference/access-demos` | 41 preset phrases, 13 filter demos, 3 arpeggiator demos; MP3 at 22.05 kHz | programs unknown; the filter demos' patch names aren't in the ROM |
| A Virus C (YouTube, 2008) | `private/virusc/reference/youtube/wjplLpYF7go` | played phrases on E73, C40, D19, F10 | factory programs, notes unknown; AAC 128 kbps |
| A Virus KC (YouTube, 2017) | `private/virusc/reference/youtube/DZKK5s1scdw` | bank A 0-50 played in turn | factory programs, notes unknown; AAC 128 kbps |
| Other Virus C demos (YouTube) | `private/virusc/reference/youtube` | demos, the factory demo songs | `SOURCES.md` there |

None has isolated notes. The factory demo songs can't be replayed: this ROM has none ("NO DEMOSONG
but 1024 Sounds!"). The panel's layout and colours come from photos (`docs/panel.md`).

## Budget

- **CPU:** `viruscbench time`'s busiest workload (`program changes`, `cutoff sweep`) under 8 % of a
  core at 48 kHz (M5 Max), OUT 1 only. Last measured (2026-11-11, after the idle skip): `cutoff sweep`
  5.4-5.6 %, 1,306 million instructions a second of audio; every workload 1.2-5.6 %; with every jack on
  5.6 %, 1,394 million. The bench now counts instructions too (`Minstr/s`), steady to about 1 % where
  the time moved 3 % under load: compare those. 2026-11-29, with the rehearsal: `cutoff sweep` 5.5-5.7 %,
  1,428 million; `knob sweeps` (new) 7.1-7.3 %, 1,835 million.
- **The worst block:** `tests/deadline.cpp` at 128 samples, paced, under 100 % (2026-11-29: 42-63 %, free-running 32 %).
- **Check set baseline:** 2026-11-29. Golden renders `build/virusc-golden-5` (seven workloads at 44.1
  and 48 kHz: golden-4's six, rendered again identical, and `knob sweeps`; rendered with
  `VIRUSC_COLD_BOOT=1`, the boot as before the rehearsal; `VIRUSC_NO_DAC=1` renders golden-3);
  `viruscplugintest` 32 checks; host test passes; `auval` passes; `viruscbench <rom> spikes 125 16 2`
  none over 2.67 ms on the first pass, worst 1.3 ms; all 768 flash programs the same with and without
  the idle skip (2026-11-11).
- **Oracle replay** (`tools/compare/replay.py`, against Gearmulator's Osirus console with local
  patches; private/virusc/reference): uploads identical for 768 of 768 flash programs but page A
  bytes 1-2 and the last word's stale low bytes; note bytes 768 of 768; `controllers` 50 of 50 words.
  Sound, each program on a fresh board: level median +0.00 dB, band shape median 1.31 dB, against
  1.45 dB for Osirus against itself with the note 0.34 s later; the 72 programs that move least
  in time within 0.49 dB and 0.67 dB.

## Plan, in order

1. More of the real recordings: C40, D19 and F10 from the same video, the KC's bank A 0-50; better
   still, isolated notes on known programs (accuracy, waits on data).
2. Oracle replay: the sound with the note at the same time since boot on both, which the fresh boots
   don't give (accuracy).
3. CPU: what is left of the audio path (cutoff sweep): recompiled DSP code 49 %, the 80C515 22 % (its
   timers, ADC and UART every machine cycle), the DSP's peripherals 12 %, the idle skip's checks 8 %,
   the board 7 % (cpu).
4. CPU: the boot. 2.2 s of each boot's 2.4 s is the DSP's loader polling the host port for the 80C515's
   words at $30032, 200 million instructions a second of the unit's time; skipped as exactly as the idle
   loop is, an instance's first boot (two boots and the rehearsal, about 7 s) would come near 2.5 s, and
   POWER's boot would stop taking about 70 % of a core for 4 s on its worker (47 M instructions every 128
   samples, too much for the audio thread) (cpu).
5. Decided 2026-11-29: the first boot rehearses every knob and four programs a bank, as committed. First boot
   about 7 s instead of 2.6 s, 6-9 % more instructions a second of audio, worst first-use block 1.3 ms.
   Knobs only: 2-3 % more, A3's first patch change 7.1 ms. None: as before, EFFECTS TYPE/MIX's first move
   past 87 over the deadline at 128 samples.

Waits on data: the op-amp stage and the input converter (sharper board photos), the factory RAM (a dump of a unit never
stored to), the sound against a real unit (recordings).

## Tried and dropped

- 2026-11-29: while keeping compiled code across a reset, a write over a kept block making its address
  volatile, the engine's rule for code patched as it runs: the boot's second loader at $30030, written
  over blocks kept from the rehearsal, then ran an instruction at a time, the boot took 1.4 s longer and
  the DSP's instruction count after it was 36,564 short. During the boot such writes don't count now.
- 2026-11-29: the rehearsal with knobs only: A3's first patch change still compiled for 7.1 ms. Four
  programs a bank were added.
- 2026-11-11: the oracle replay as one long run through each bank. What the program before left
  (delay and reverb tails, free-running phases) moved notes by up to 24 dB of band shape against
  Osirus, which starts each program fresh. Replaced by one fresh boot per program.
- 2026-11-09: compiling DSP code ahead from a list of addresses, to avoid the recompiler's
  first-use blocks. What a block compiles to depends on the DSP's state when it first runs, so a
  chord played unheard at the end of boot does it instead (`Machine::warmUp`).
- 2026-11-10: panel colours from the straight-on master photo: lamp-lit, they came out brown.
  Replaced by values from four photos with neutral surroundings.

## Declined

None yet.

## Done

- 2026-12-29, feature (card #269, unreleased): **SYNC, the DAW as the unit's MIDI clock**, for its
  arpeggiator, clocked LFOs and delay (host/TempoSync.h). On in a new instance: a clock starts no note
  here. A session from before it had SYNC loads with it off, as it played then. Measured on the
  firmware first (`private/midi-clock`), and each of these is a constant in `PluginProcessor.cpp`:
  - **The clocks go 6 ms after the notes.** The firmware works out the steps between two clocks ahead of
    time. With both sent together, a chord changing on a step had the last chord's next note played too:
    46 of 48 changes with 3 keys, 30 at 2 ms, 5 at 4 ms, 2 from 5 ms, 5 keys from 6 ms.
  - **24 clocks at the DAW's tempo before Play**, whenever it is a new one: with none, the first two beats
    were up to 25 ms off, and from 24 it has the tempo within 1 %. So the arpeggiator plays at the DAW's
    tempo while the DAW is stopped too, and the unit can go back to sleep.
  - **At Play the Start and its clock go at once, ahead of the notes, wherever in a 16th that is,** and hold
    the line for 2.6 ms (eight FD bytes, undefined in MIDI, which the firmware ignores). A key already down
    when a Start comes plays its first step twice, 3 ms apart; so, 0 of 20. The clocks since the 16th
    follow, and from 1 clock before it to 2.5 after it no step is lost or doubled. (Tried first: a Start on
    the next 16th. A DAW that makes up for the latency starts a little past the bar, as Logic did on
    ro-drums-909, and then the arpeggio ran a 16th late for a bar; and in GarageBand, which starts 8 ms
    before the bar, half the Plays had the first step twice.)
  - **No Start round a loop of whole bars:** the clocks go on evenly. A Start there plays an old step 3 ms
    before the first, at 30 of 50 loops.
  - **No Start again with no clock in between:** it left the arpeggiator half a clock or a whole one late for
    good. GarageBand tells a wrong place in the first block after Play; the clocks go on from the right one.
  - A note sounds 8.6 ms after its message, a step 8.5 ms after its clock: with SYNC on 11.6 ms of latency
    are reported, halfway, so notes come 3 ms early and steps 3 ms late. With SYNC off none, as before. A
    timer tells the DAW, as it may change SYNC on the audio thread.
  - In the DAWs recorded (`lemustest_virusc --daws`) the steps are within 3 ms of that, but for the first
    beat of a new tempo.
  - The arpeggiator only looks at Song Position and Continue at the next bar: Start it is.
- 2026-12-16, ux: **the LCD's dots even.** Each dot's edges were rounded to whole pixels on their
  own, so at 1x, 1.5x and 2x the dots came out 1-2, 2-3 and 3-4 pixels wide in turn, and at 2x the
  spaces between characters varied (common_gotchas.md, "Uneven LCD dots"). Drawn by area now at 1x
  to 1.5x, each character from a whole pixel, in the ink a 0.55 x 0.65 mm dot in its 0.60 x 0.70 mm
  cell averages to; in whole pixels at 2x (3 x 4 a dot, every character 18 pixels from the next),
  as machines/r100 draws its LCD. Snapshots checked at 100, 125, 150 and 200 %. View only; plugin
  test passes.
- 2026-12-12, POWER boots in real time (ux): POWER on reused the load's path, which runs the boot ahead
  on a thread as fast as the emulator goes (about 2.4 s), then half a second and the warm-up chord. Now
  a worker runs a new board from reset (the battery's RAM, the last board's DSP engine with its compiled
  code), never past the frames the audio thread has played since POWER: the LCD blank, OS 6.6 at 3.46 s,
  VIRUS C at 5.0 s, and at 7.22 s, when the firmware opens its UART, the worker makes the kept-code
  calls and hands the board over. Until then the output is exact zeros and MIDI is lost (a note sent at
  6.5 s never sounds); then the DACs' floor (-95.4 dBFS), and a note sent at once sounds. No warm-up
  chord. Keys held when POWER is switched on are down from reset: ARP EDIT, DELAY EDIT and EFFECTS
  SELECT clear the RAM ("Illegal RAM", a restart, banks A and B from the flash, playable at 14.5 s if
  let go when "Illegal RAM" shows; held on, the firmware's RAM and key tests, `docs/firmware.md`). The
  audio thread's most CPU in a block during the boot 0.004-0.005 ms (it clears the buffer), in the first
  second after it 0.58 ms in 128 samples. The worker takes 69-71 % of a core through the loader's
  polling (its CPU time over the unit's time, on a shared machine), which is why it isn't on the audio
  thread: there it was 47 M instructions every 128-sample block for 4 s, then blocks of 87 M and 130 M
  (plan item 4). The board settles at the UART's opening, not 0.5 s later as a load does: the same
  output either way (board alone, 14 s of notes, knob sweeps and program changes). Offline the processor
  waits for the worker each block: the same boot to the block. A boot cut short ends the keeping first
  (`Machine::finishKeptCode`, `Jit::abortKeepCode`). A plugin load and a session reload still boot
  ahead, warm (2.9-5.4 s on a loaded machine, before any block); so does an instance's first rehearsal
  if POWER is switched on again during it, the board's boot starting after it. The deadline test can't
  drive POWER, so `viruscplugintest` checks the times, the silence, the worker never ahead, the audio
  thread's cost, the bounce, a load still warm and the RAM reset. Lesson: time a power cycle against the
  firmware's own boot.

- 2026-12-10, fix (GitHub #9, a user's report; Chris's go, unreleased): **the panel draws nothing
  at rest** (the LFO RATE LEDs redraw alone while an LFO runs). Its timer repainted the whole
  editor 30 times a second: CPU on the message thread in every open window. It now repaints the
  LCD and an LED (past 1/32 of full, or when its glow comes or goes) on their own, and the whole
  panel only for POWER, the boot, the ROM, a jack or a parameter. Lesson: a timer compares what it
  draws with the last tick before it repaints. `lemustest_instrument --idle virusc` and
  viruscplugintest pass.
- 2026-12-07, fix: an endless tail (`getTailLengthSeconds`: JUCE's kInfiniteTail; 8 s before), for
  the next version. Its arpeggiator on HOLD plays on with no notes coming in, and a host that stops
  calling a plugin once its tail has passed with no notes in (Bitwig's default suspend, Cubase)
  stopped it for good unless its track was selected (found on ro-mono-303, a user in Bitwig). Idle,
  it still sleeps by itself. No sound change; a check in `viruscplugintest`, which passes. Not tried
  in Bitwig.
- 2026-12-04, behaviour, for the next version: SysEx not Access's (00 20 33), nor a universal identity
  request, stays out of the firmware (RULES.md). Logic and GarageBand send about 420 bytes of tuning
  SysEx at each Play; through the UART at MIDI speed it delayed the first note from 8.1 ms to 141.9 ms
  (the shared check in `tests/plugin.cpp`, new, found it). Plugintest and host test pass, auval OK. Golden renders identical (golden-4, `VIRUSC_COLD_BOOT=1`; the program changes workload's own SysEx still reaches the firmware).
- 2026-11-29, CPU round (crackles): **the recompiler meets the code at boot instead of on the audio
  thread.** The deadline test (`tests/deadline.cpp`) found one block at 101-130 % of a 128-sample block
  when EFFECTS TYPE/MIX was swept: on its first move past 87 the firmware patches a jump in its own
  program (P:$2AE0F, $2AE44), and the routine it then reaches compiled on the audio thread, 43 blocks in
  3 ms. The next worst blocks (Effects Send, Effects Delay Time, Filters Balance, Effects Intensity,
  22-80 %) were the same thing, smaller, and so were A3's first patch change (8.6 ms) and the first
  notes on new programs (up to 4.5 ms). Now an instance's first boot rehearses unheard on a board that
  is then thrown away (every knob swept while notes play, the first four programs of each bank), and the
  board that plays boots with its DSP engine, the recompiler keeping its code across the reset; four
  spare chains for DSP modes not met yet are made at the end of the boot. Later boots take the engine of
  the board before. Changes to the engine (README; `docs/firmware.md`, "The recompiler at run time").
  - Exact: after the boot the board's state is a new engine's, bit for bit (the DSP's memories,
    registers, instruction and cycle counts, the battery RAM, the 80C515); then the same frames through
    12 s of notes, chords, every knob swept, program changes and a SysEx parameter (a new
    `viruscplugintest` check: the slowest frame 5.75 ms with a new engine, 0.36 ms rehearsed). Golden
    renders identical to `build/virusc-golden-5`, rendered with `VIRUSC_COLD_BOOT=1` (golden-4's six
    workloads, identical to the 2026-11-27 renders, and a new `knob sweeps`).
  - The worst block at 128 samples, CPU time (`lemusdeadline_instrument virusc --block 128`, after the
    deadline test's fix a796723): free-running, 90-130 % before (EFFECTS TYPE/MIX, three runs), 32 % after
    (two runs: a chord, Filters Env Amount); paced, 110-136 % before (four runs), 42-63 % after (four
    runs). EFFECTS TYPE/MIX is out of the six worst after, under 11 %. Effects Send (62-80 % before),
    Effects Delay Time (40-77 %), Filters Balance (35-61 %), Effects Intensity (22-52 %) and LFOs Rate
    compile nothing over 0.22 ms when swept on the board now; the paced runs' worst blocks after (one an
    Effects Send block) are this shared machine's noise, which the cold boot's paced runs show as well
    (Master Volume 76 %, Soft Knob 2 69 %). Paced, the test doesn't wait for a firmware's boot, so the
    rehearsed instance's notes and chords are partly before it; its knobs come after. At 1024 samples,
    paced: 42.5 % before, 38.1 % after.
  - `viruscbench <rom> spikes 125 16`, first pass: 3 blocks over 2.67 ms, worst 8.6 ms (A3's patch
    change), with the warm-up chord only; none over, worst 1.29 ms (E10's first note), rehearsed.
    Second pass 0.74 ms and 0.59 ms.
  - What it costs: an instance's first boot about 7 s instead of 2.6 s; later boots as before. 6-9 % more
    instructions a second of audio (one note 996 to 1,059 million, cutoff sweep 1,308 to 1,428, knob
    sweeps 1,678 to 1,835): the kept blocks were compiled around every word the rehearsal saw patched.
    About 19 MB more memory an instance (the spare chains).
  - The bench gained `knob sweeps`, `spikes`' warm-up 2 (as the plugin boots) and `VIRUSC_COLD_BOOT`;
    the board gained `stateHash` for tools.

- 2026-11-28, UX (a QuadraVerb user's report; every LCD fixed on its own): **the LCD's
  dots in whole screen pixels.** Each dot was a float rectangle, so at 100-125 % and in resized
  windows they blurred into uneven greys. They are now drawn into an image at the screen's
  resolution with a clear margin and put down 1:1: same-sized dots where they fit with a pixel
  between characters and lines (the glass gap rounded to whole pixels), touching dots rounded from
  each character's corner below that. `VC_SNAPSHOT_SCALE=S` sets the plugintest snapshot's scale.
- 2026-11-27, Linux port: STORE TO FLASH crashed the DSP engine on Linux (x86-64 and arm64), in
  `JitBlockChain::getChildBlock` after the firmware swaps RAM in as code. `dsp56kBase/mmuarray.h`
  took its MMU path (blocks remapped from one shared default page) everywhere but macOS; it now takes
  the fallback on every platform, as the macOS builds always have, and viruscplugintest passes on
  Linux. Windows took the MMU path too and has never run viruscplugintest with ROMs, so it most
  likely crashed there as well: the next ac-digital-vc release carries the fix to Windows.
- 2026-11-27, UX: the panel's print. Each legend was fitted to its own measured box, so print that is
  one size on the unit came out at uneven sizes and widths (the boxes scatter by 0.1-0.25 mm). Each
  print class (`fonts.classes` in `docs/panel.json`) now has one cap height and one squeeze for words
  and one for figures, the medians over its measured legends against Michroma's ink: legend 2.30 mm,
  0.66 (figures 0.95), number 1.91 mm, 0.86 (the knob figures, the transpose figures, OSC SHAPE's
  WAVE, SATURATION), small 1.67 mm, 0.65, title 3.20 mm, 0.81, and the four arrows one size. Six
  legends changed class: the transpose figures and OSC SHAPE's WAVE to number, VALUE's and SOFT KNOB's
  - and + to legend (their + measures as the legend size's). The lists beside a column of LEDs (LFO
  select, the three LFO destination lists, WAVE over the MOD list, the effect types) start on one left
  edge each and the filter modes share one centre, the medians of the measured edges
  (`legend_columns`), as in the master photo. SATURATION's letters go along the arc by their advance
  widths, squeezed so the word spans the measured arc, where equal angles had them overlapping. The
  rear view's legends and the switch's I and O are in the panel's face at the legend size, as the
  rear photo has them, instead of the system font. Left as it is: the panel's 1 is a bare stem and
  Michroma's isn't, so a legend with a 1 is wider than on the unit (a 12 by about 1 mm). Golden
  renders identical; `viruscplugintest` 31 checks.
- 2026-11-27, UX: the PARAMETER keys. Their recess sat 0.96 mm above the keys and hid half of DEMO
  under the PART keys: the measured cut-out read 1.9 mm high, and the keys' y (the mean of cut-out
  and cap) went up half as much. The keys now come from the caps alone, in a standard recess centred
  on them, so the three rows of that column are evenly spaced as in the master photo and DEMO shows.
- 2026-11-27, fix: a save during the boot keeps the memory. A project saved within about 2.4 s of
  opening it, of loading a state or of switching POWER on held no banks A and B and no flash changes,
  because only a booted board was asked for its RAM. While it boots, the state now holds the RAM and
  flash the boot started from, as the QuadraVerb GT's does. Checks in `viruscplugintest`: a session,
  the STORE TO FLASH sector and a switch-on, each saved during its boot.
- 2026-11-27, fix: offline renders wait for the boot. The firmware boots on its own thread (about
  2.4 s) and the blocks before it are silent, so a bounce right after loading came out silent.
  Offline, `processBlock` now waits for the boot (up to 20 s), as the SP-12 does. Found and fixed by
  Marcus Horndt (lemus-dev/lemus PR #6), done here the SP-12's way. Checks: `viruscplugintest` and
  the host test render a note offline straight after loading and hear it within 100 ms; the golden
  renders are identical.
- 2026-11-11, accuracy round: the DACs. Three Cirrus Logic CS4390s, read off a repair shop's board
  photos; modelled from the datasheet (`core/dac.h`, `docs/firmware.md`, "Audio in and out"): the
  filter as the resampler's kernel from 48 kHz up (fitted to the datasheet's plots within 0.16 dB rms,
  flat to 21.26 kHz, 25 samples of delay), the noise floor 103 dB under a full-scale sine, the
  auto-mute after 8,192 still frames. Against golden-3, at 48 kHz: level 0.000 dB on every workload,
  under 18 kHz within 0.03 dB; the top as the DAC has it, where the old resampler was -0.4 dB at
  20 kHz, -2.8 dB at 21 kHz and -9.9 dB at 22 kHz (the DAC: flat, flat, -0.27 dB). At 44.1 kHz only
  the noise changes. Idle: the noise until the DACs mute (0.27 s), then exact zeros. With
  `VIRUSC_NO_DAC=1` golden-3 again (one sample at -228 dB: a filter coefficient now computed at run
  time). CPU at 48 kHz, run alternately: cutoff sweep 5.05-5.12 % without, 5.09-5.16 % with; idle
  1.11-1.12 % and 1.11-1.16 %. New golden renders `build/virusc-golden-4`; `viruscplugintest` 27
  checks, host test, `auval` pass.

- 2026-11-11, accuracy and CPU: the rest of the plan.
  - **The host port's select.** The sysex replay found part 1 going to the DSP with its first bytes
    wrong in multi mode: its edit buffer is in the RAM at $0400-$0407, where the board had the host port
    answer whatever the 80C515 did. P3.3 low selects the port (49,120 reads and 150,366 writes there
    with it low, 30 and 27 with it high, in an 18 s sysex run); high, it's RAM. The flash programmer's
    copy goes there with P3.3 high too, so the write to the RAM under the port is gone (it was an
    assumption). New golden renders `build/virusc-golden-3`: level within 0.01 dB of golden-2, the
    residual -39 to -45 dB, peaks up to -6.5 dB apart.
  - **RESET resets the port's host side** (ICR, CVR, IVR as at power-on). Without it, after STORE TO
    FLASH the firmware booted the DSP with the byte order its other routines left swapped, and the
    boot words arrived reversed: the plugin test crashed there once the select was in.
  - **Oracle replay, the rest** (`replay.py sysex`, `--banks AB`): sysex parameter changes on pages A,
    B and C and the note after them, the same words; a single dump into the edit buffer, the same;
    multi mode, 15 of 16 parts the same, Osirus loading part 10's program wrong (13 asked, 10 loaded).
    Banks A and B against Osirus's C and D, which they copy: 256 of 256 uploads and notes the same, the
    sound level median +0.02 dB, band shape 1.32 dB against 1.44 for the control. The 768 flash
    programs again after the select: unchanged.
  - **The menus against the manual:** every EDIT-type key's pages (oscillators, filters, LFOs, effects,
    delay, arpeggiator with ARP on, EDIT, SYSTEM), the names as the manual's.
  - **The rear panel:** REAR in the bar shows it, from `panel.json`: MIDI IN/OUT/THRU, OUT 1-3, the
    inputs, DC, the ON/OFF switch. Cables hang from MIDI IN, DC, OUT 1, and OUT 2, OUT 3 and the inputs
    while the host has them on. The switch works: off, silent and dark, the RAM and the flash kept for
    the session; on, a boot from them. `viruscplugintest`: "switched off it is silent (0); switched on
    it boots with bank A as stored".
  - **First-use blocks**, measured with the warm-up as the plugin runs: 3 blocks over 2.67 ms on the
    first pass (worst 8.4 ms), none on the second. Kept (`docs/firmware.md`).
  - **Several instances:** two on two threads render what one renders alone, sample for sample
    (`viruscplugintest`).
  - **Windows:** the VST3 and the standalone app (now declared, as the other machines have it) build
    and package with MSVC and clang-cl. MSVC needed `/permissive-` for the engine, as upstream builds
    it; the resampler's `M_PI` became a constant.
  - Checks: golden renders identical to golden-3; `viruscplugintest` 27 checks; host test, `auval`
    pass; all 768 programs the same with and without the idle skip.

- 2026-11-11, CPU round: the DSP's idle loop. Between blocks of frames the program goes round
  $2C087-$2C0A7 waiting for the next block: 89 % of its instructions with one note on "- Init -", 64 %
  with an eight-note pad. Once a pass found what it reads as the pass before and no interrupt waits,
  the board counts the passes up to the next time the peripherals run as run, landing where the run
  would have them run (`docs/firmware.md`, "Running the DSP"). Also: the 80C515's UART no longer samples
  a line that stays high while it waits for a start bit. Bit-identical: golden renders identical at
  44.1 and 48 kHz, all 768 flash programs rendered with and without (`VIRUSC_NO_IDLE_SKIP=1`) the
  same, `viruscplugintest` 25 checks pass. Instructions a second of audio at 48 kHz, before and after:
  idle 341 to 287 million, one note 1,853 to 992, chord 1,819 to 1,054, 32 notes 1,842 to 1,079,
  cutoff sweep 2,132 to 1,306, program changes 2,091 to 1,114 (39-46 % fewer); CPU, cutoff sweep 7.9 %
  to 5.4-5.6 %, every jack on 8.1-8.5 % to 5.6 %. `viruscbench spikes`, the same with and without the
  skip under the same load (4-5 blocks over 2.67 ms on the first pass, worst 9.4-9.8 ms; mean block
  0.146 ms against 0.226). The bench gained an instruction count per workload.

- 2026-11-11, accuracy round: STORE TO FLASH writes the flash. Traced in the firmware: it parks the
  64 KB sector in the DSP (which it sends to its bootstrap ROM and on to a program at P:$1000xx), copies
  its flash programmer from bank 7 into RAM, and runs it with P1.0 low, which swaps code and data below
  $8000: code from the RAM, data to the flash. Modelled: P1.0's swap; the Am29F040B's commands
  (unlock, program, sector and chip erase, IDs, reset), a program answering one read with its status;
  the written sectors in the session, over the ROM file. Stood in for: the DSP program, from the
  firmware's side of its protocol. Bank A over E: "programming OK! 00 00 00" (with programs done at
  once it read 00 00 02: the firmware polls the bank's last byte), E0 then "AutoBendBC", F as it was,
  and so after reloading the session (state 299 KB with the sector). `viruscplugintest` checks all of
  it, 25 checks. Golden renders identical; CPU at 48 kHz against the build before, run alternately
  under the same load: cutoff sweep 7.9-8.0 % before, 7.9-8.2 % after, program changes 7.7-7.8 % and
  7.7-8.1 % (both above this morning's 7.1-7.2 %, run with the machine quieter); host test and `auval`
  pass. The flash programmer's place in bank 7 came from the dsp563c-tools notes (README).

- 2026-11-11, accuracy round: the firmware against the manual (`docs/firmware.md`, "Panel keys",
  "MIDI out", "Store to flash"; `viruscrun` gained `dump`, `dasm`, `VC_WATCH`, `VC_P4FIRST`,
  `VC_MIDIOUT`, `VC_DSPPC` and `VC_PINS` for it).
  - **STORE TO FLASH crashed the host.** Confirmed from the SYSTEM menu, the firmware sends the DSP
    to its bootstrap ROM, which the engine doesn't have: the recompiler compiled on through empty
    memory, each block inside the one before, until the stack overflowed (`viruscrun` exit 139, the
    stack 8 MB deep). Now the recompiler stops past the end of P memory (one guard in the engine,
    README) and the board stands in for the ROM. The unit shows "wait...", initialises its global
    memory, boots the DSP again 11 s after the confirm and plays (C126 at -22.5 dB, a new
    `viruscplugintest` check). The flash isn't written (Known inaccuracies).
  - **PART - and PART + in SINGLE mode are the category search**, not a fault: with Bass chosen
    (hold SINGLE, step PARAMETER) PART + went A0, A2, A5, A9, exactly the Bass programs; with Off,
    the programs without a category (C126, C127).
  - **The "program 127 to 1" wrap was a MIDI program change.** VALUE steps from the panel's copy of
    the program number ($441B), which a MIDI program change doesn't refresh until the program view
    is entered again. With the panel alone, VALUE stops at 0 and 127.
  - **Power-on keys:** this OS reads them once, 30 ms in: ARP EDIT, DELAY EDIT and EFFECTS SELECT
    clear the battery RAM, and the firmware refills banks A and B from the flash. MAME's test modes
    are the Virus A and B's.
  - **MIDI out** matches the controller map (knobs as CCs, page B keys as sysex, at 31,250 baud);
    MIDI DUMP TX sends a valid single dump, the flash's bytes but for page A bytes 1-2.
  - Program changes over MIDI every 0.2 s, by CC 0 or CC 32: all taken.
  - Check set: golden renders identical; CPU at 48 kHz, busiest workload 7.1-7.2 % (the PC check
    after each DSP step costs nothing measurable); `viruscplugintest` passes, 24 checks with the
    new one; host test passes; `auval` passes.

- 2026-11-11, accuracy round: the oracle replay against Osirus (Gearmulator's console with local
  patches, which replaces the 80C515 with C++ and runs the same DSP engine). `tools/compare/replay.py`
  plays each of the 768 flash programs (banks C-H) on a freshly booted board, C4 at velocity 100 for
  1 s, and the same on Osirus, then compares the words each sends the DSP and the sound of the note.
  - **The DSP program:** the 47,233 words of the command stream are the same; here they come after
    the 83-word bootloader the firmware sends, which Osirus loads directly.
  - **Program uploads:** identical word for word for all 768, but for two things. Page A bytes 1-2
    (named Modulation Wheel and Breath Controller): the firmware sends 0 and the bank it was
    told (C = 2), Osirus the stored bytes, which run 0-126 in steps of 2 and 0-1 like storage
    metadata. Osirus with a ROM whose bytes 1-2 were set to what the firmware sends rendered all 768
    programs bit-identically: they change nothing. And the last word's two low bytes are whatever
    the host port's registers held (07 00 here), as on the real HI08; Osirus sends 00 00.
  - **Notes and controllers:** the firmware passes channel messages to the DSP one byte a word, as
    Osirus does; identical for the note on and off of all 768 programs and for 17 messages of
    every kind (`replay.py controllers`: mod wheel, volume, CC 40 and 74, pitch bend, channel and
    poly pressure, sustain, pan, expression, breath, sound off, reset, notes off).
  - **Globals:** the firmware sends 23 global settings at boot, Osirus 7; the one both send that
    differs is the device ID (0 here, 16 on Osirus). Osirus given all 23 rendered the seven most
    different programs bit-identically: no audible global differs.
  - **Sound:** level ours minus Osirus median +0.00 dB; band shape (third octaves 100 Hz-12.7 kHz,
    mean |difference| where either is within 40 dB of its peak) median 1.31 dB, against 1.45 dB for
    Osirus against itself with the note 0.34 s later. The 72 programs that hardly move in time
    agree within 0.49 dB in level and 0.67 dB in shape. The ones that differ most (F52, C63, F81,
    D107, F90, F26, F51, C79, F77, F12, H102, H114, F33) depend on time since boot on Osirus too:
    with the note 13.5 s after its start instead of 0.5 s, Osirus differs from itself by up to
    21.8 dB (C63), and here the note comes 13.5 s after power-on. What they have: free-running
    LFOs, noise, a phaser at rate 0 left where its LFO stood (D107), the arpeggiator on its
    free-running clock (F90).
  - **Onset:** the note sounds 1.73 ms later here (median): the MIDI bytes take about 1 ms on the
    UART at 31,250 baud and the firmware passes them on; Osirus hands them to the DSP at once.
  - No change to the machine; CPU as before. In a single run through a bank, what the program before
    left (tails, phases) moved each note by up to 24 dB of band shape, so each program now plays on
    a fresh board.

- 2026-11-11: the inputs in a host. Onyx DAW gained side-chains for instruments (`set_sidechain track
  source`: the source track after its effects and EQ, before its mute and fader, into the
  instrument's audio input; the instrument reloads with its input on, keeping its state). In Onyx,
  on a state from `viruscplugintest`'s `VC_SHELL_IN` tool with the new `VC_ROUTE=input` (C126
  "- Init -", INPUT Static on IN L+R): a -12 dB 1 kHz sine from an audio track came out of OUT 1 at
  -14.2 dB peak both sides (the plugin test: -17.2 dB RMS, the same level); with the source muted and
  its fader down, unchanged; with the side-chain off, silent; on again, back to -14.2 dB.

- 2026-11-10, accuracy round: the rear panel's other jacks. OUT 2 and OUT 3 are stereo outputs (off
  until the host turns them on), the two inputs a stereo side-chain, read only while the host has it
  on (with nothing routed, Live leaves an instrument's own last output there). The ESAI's
  transmitters 0-2 are OUT 1-3 and receiver 0 the inputs, as Gearmulator maps them; the firmware's
  routing agrees (`docs/firmware.md`, "Audio in and out"). New `viruscplugintest` checks, 24/24:
  SECOND OUTPUT to OUT 2 and MULTI part 0 to OUT 3 put a note on that pair only; INPUT Static plays a
  side-chain sine on OUT 1 (100 % at its frequency); with the side-chain off, a sine left in the
  buffer isn't heard. In Onyx DAW (routing set by a state from `viruscplugintest`'s `VC_SHELL_IN` tool,
  Onyx having no sysex): MULTI part 0 to OUT 3 sounds on OUT 3's channel only, SECOND OUTPUT on OUT 1
  and OUT 2; Onyx feeds no instrument an input, so the side-chain wasn't tried there. The host's
  `MachineInfo` gained `stereoOutputs` and `sideChain`, opt-in (the
  808's host tests unchanged). Golden renders identical. CPU at 48 kHz, against the code before,
  run alternately: OUT 1 only, busiest workload 7.3-7.6 % before and 7.5-8.0 % after, within the
  runs' spread; every jack on (`VC_BENCH_JACKS=1`), 8.1-8.5 %, over the budget.

- 2026-11-10, accuracy round: everything played flat, a semitone and more under load. The DSP had one
  frame period to hand over each frame; when it ran late it fell behind real time and the frames it
  hadn't made repeated the last sample (13 % of frames under a six-note chord). Now it may run 16
  periods (`docs/firmware.md`, "Running the DSP"). A4 on C126 "- Init -": 419.6 Hz before, 440.65 Hz
  after, Osirus 440.53 Hz. E73 PowerStrnJ against Osirus, same notes, third octaves 100 Hz-8 kHz: mean
  difference 1.8-5.1 dB before (ours darker), 0.5-1.0 dB after. Against the real recording, after:
  3.5-5.3 dB mean, voicing guessed. CPU: busiest workload 7.0 % before, 7.1 % after; worst block 1.8
  to 2.6 ms. New golden renders `build/virusc-golden-2`. Found by listening to the A/B against the
  real recording and Osirus (`private/virusc/reference/scenes/e73-chords.json`).

- 2026-11-10, accuracy round: the first comparison with a real unit, E73 PowerStrnJ from a 2008
  recording (`private/virusc/reference/youtube/wjplLpYF7go`), three sustained chords against the
  same notes rendered by `viruscrun`, spectral shape in third octaves (`tools/compare/bands.py`).
  Ours minus real, 1-5 kHz: chord 2 -3 to 0 dB, chord 3 -3 to +2, chord 4 -5 to 0; 6-10 kHz -1 to
  +6. No consistent tilt; put down to the guessed voicing and velocity, the recording chain and the
  AAC encoding. (Ours was a semitone flat then, see the entry above: the comparison missed it.)

- 2026-11-09 to 2026-11-10, build (phases 1-5): research and sources (dd4c688, 90a31ac); the
  firmware on an 80C515 and the DSP56362 engine (5fe1e84); block timing and the warm-up (85330eb);
  battery RAM, STORE, sleep holding only the DSP (33020e5); the panel (07c796d) and its colours
  (a8349ae); steady LEDs and the LFO RATE LEDs from the DSP's timers (3aa3ed8); HREQ on P3.2, which
  ended a hang after about 20 program changes from the panel (cd27ac7); this file and the check
  set's bench.
