# Roland TR-707: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the circuit (`docs/circuit/`), the firmware
(`docs/firmware.md`), the model (`docs/model.md`) and the comparisons with the real units found it,
and what is planned. "Real" is the five one-shot packs in `private/tr707/reference/` unless it says
otherwise; `tools/compare/hits.py` compares a render with one.

## Known inaccuracies

### Sound

- **R73 (the ride's EG)** is 1M, not the printed 2.2M: the CC0 recording's ride gain curve and the
  ride's fall times in four of five packs need the faster decay (2.2M: 8 dB rms off the curve;
  1M: 2.5 dB). A misprint or a different part on the units recorded; kept over the print
  (decided 2026-12-03). Waits on data: a later board's schematic or parts list, or more ride
  recordings with their settings.
- **R58 (the crash's EG)** is 470k, not the printed 47k: 47k decays 30 dB in 0.3 s, where the CC0
  recording and all five packs ring for over a second; 470k fits the curve to 0.5 dB rms. Kept
  over the print (decided 2026-12-03).
- **The VCA gains** of the hat (kQ 1000), the crash (880) and the ride (440) are fitted: the
  transistors' base-current-to-conductance factor, which the schematic can't give. Hats within
  0.8 / 0.5 dB rms of five units (closed / open), crash 0.19 dB of the CC0 curve.
- **Fall times** (MIX OUT, accent code 40, against samplivor's normal hits): every sound within the
  five packs' spread. Largest gaps to samplivor alone: crash -20 dB at 678 ms against 458; ride -10
  dB at 172 ms against 90; the toms -30 dB 5-15 % late; the mid tom -20 dB at 168 against 228.
- **Spectral centroid** (same renders against each pack): every sound within the five packs'
  spread except the mid tom, 1 % above the brightest (2324 Hz against 1972-2292). Against
  samplivor alone the toms are 5-10 % high, the bass drums 7-8 % low.
- **The upper octaves:** from the MIX OUT, every multiplexed voice within 0-1 dB of samplivor from
  4 to 16 kHz; the other packs sit 1-5 dB lower above 10 kHz (their chains; YouTube's codecs cut
  above 16 kHz). The preset-pattern video (0tWJfklSewU, scenes A1-A4) is far brighter than all
  of them: its cowbell +3, +7, +10, +14 dB at 3, 6, 10 and 14 kHz against samplivor's (matched on
  0.3-3 kHz), where the five packs sit -0.3 to +4.8 dB from ours; its bass drum and snare the
  same, and its noise floor 50 dB down, so not hiss. Its chain, not a unit's; it is used for the
  firmware's timing, accents and steps, not for tone (2026-12-13).
- **Pans** (the schematic's, MAME's orientation: the hats and the high tom right, the low tom and
  the ride left): SynthMania's stereo demo songs lean right above 8 kHz (-3.4 dB L-R), ours on
  demo song 1 -2.2 dB. The archive.org demo's stereo half leans left (+5.1 dB): its channels
  swapped, or its mix. Waits on data: single hits from a known stereo MIX OUT.
- **The crash at high accents** (codes over 43, MIDI velocity over 86) has no recording to check
  against: SynthMania's demo songs reach 43, and every pack's crash is at a low accent (Done,
  2026-12-13). Waits on data: a crash recorded at a known high accent.
- **IC3's (4584) lower threshold** is 2.75 V, inside its data-sheet range, so TEMPO spans the
  spec's 38-250 with TM-1 trimmed (MAME's typical 2.1 V gives 27 at SLOW); kept (decided
  2026-12-03).
- **RA3/RA4/RA5** (the DAC and accent ladders) are taken as linear R-2R ladders.
- **The VCA transistors** are linear in the collector signal; at the tap the hat's and cymbals'
  signals reach ±50 mV, where a real one is a little asymmetric.
- **The sequencer's accent** comes from the firmware's tables (normal 0x14-0x23, accented
  0x14-0x38 by the slider; docs/firmware.md): accented over normal is +1.1 dB at MIN and +4.6 dB
  at MAX on the cowbell (pattern A1). The preset-pattern recording (0tWJfklSewU, A1 at 128.8 ms a
  step) gives -0.4 dB by 30 ms RMS, its cowbell hits spreading ±1 dB, where ours repeat within 0.2
  dB: consistent with its slider near MIN, too noisy to check the law. Waits on data: a pattern
  recorded with the slider's position known.

### Behaviour and features

- **Not emulated:** the cassette interface (MEMORY SAVE/LOAD), TAPE SYNC, the SYNC (DIN) jacks and
  RIM TRIG OUT: the core runs their ports, the plugin connects none (SYNC to a DAW goes through
  MIDI). PHONES is the mix.
- **MIDI:** a new instance takes notes on any channel (OMNI ON), played in TRACK PLAY only
  (owner's manual p.43: in PATTERN PLAY the firmware takes none); velocity sets the ACCENT code
  (velocity / 2). The firmware's own start, when its memory has no mark (D941), is channel 10 with
  OMNI off, which would leave a DAW's track (channel 1) silent, so a new instance has had OMNI
  switched on with the unit's own keys (decided 2026-12-13; Roland's MIDI implementation chart
  gives Mode 1, OMNI ON, as the default recognised). SHIFT + MIDI CH shows the channel (a bar
  over it: OMNI ON); with ENTER it switches OMNI, with a pad it sets the channel; controllers 124 and 125 on the
  unit's channel switch it too. All of it is kept in the unit's memory, so in the session. MIDI
  OUT sends what the firmware sends. Voice mode (no program ROM) takes any channel.
- **The individual outs:** a cable per jack on REAR (click to plug in), saved in the session,
  none on a new instance. A cable takes the voice out of the mix, as the jack's switch does, to
  the DAW's output of that name if the DAW has it on; into an output it has off the voice goes
  nowhere. The DAW's bus alone is not the plug: an AU host has every bus on.
- **SYNC: HOST** is MIDI sync (S-M, set with the unit's own keys): Start 5 ms before the first
  clock, on the DAW's next bar line; a jump or a loop's wrap is a Stop and a Start. A start up to
  5 clocks past a bar line (its first 16th: 104 ms at 120 BPM, 50 ms at 250) starts that bar at
  once, the clocks it missed sent at once, so the next 16th is in time; further past, the 707
  waits for the next bar line. The firmware
  needs 4 ms between Start and the clock to play step 1 on it; it plays a step 1.4-4.3 ms after
  its clock. The 7.85 ms (clock delay and average step lag) are reported as latency.
- **The tail** is reported endless: the sequencer plays with no notes coming in.
- **TEMPO's readout** is the BPM the oscillator clocks the sequencer at, with TM-1 as the service
  procedure leaves it; the LCD's TEMPO window shows the firmware's own reading of it, an integer
  0-1 % above (120.0 BPM reads 121; FAST 247.8 reads 250).
- **A new instance** is warm: the unit after its factory load (TRACK + GROUP A at power-on), in
  TRACK PLAY. POWER (REAR) boots it.
- **The LCD blinks at rest,** as the owner's manual says: the grid shows the pattern (A1 in a new
  instance, the preset patterns the factory load copies from the program ROM); where a row holds
  two voices (BD 1/2, SD 1/2, RIM/COW, HCP/TAMB, closed/open hat, ride/crash) the second voice's dots
  flash, the first's glow; the AC row's weak accents flash, the strong ones glow; the mark left of
  the selected voice flashes. The firmware writes it; the view only draws it.
- **The firmware's version** (Ver.0 or Ver.1) can't be told from the dump; the notes list no
  differences.

### UX

- **The panel's scale:** photo 01 rectified onto 380 x 250 mm at 4 px/mm, the rear on photo 11 at
  5.80 px/mm (`docs/panel.json`). The rear (380 x 40 mm) is drawn flat in one strip at its own
  proportions, across the view's width (3.1 px/mm) and centred down the panel's area.
- **SERVICE** is the voicing board from its component side (`docs/boards.md`), with no panel
  beside it. 314 of the circuit diagram's 380 parts are placed from the board drawing (SN p.14).
  The other 66 are listed in boards.md: the CPU and the gate array, flat packs on the foil side,
  and parts in areas of the scan that can't be read. Those wait on data: a sharper scan, or a
  photo of a real board.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| samplivor | `private/tr707/reference/samplivor/` | 15 sounds, normal and accented (UAD Apollo Solo, mono) | output, faders unknown; normal = accent code 40, accented = 63 by their peaks |
| Chalk Sonics | `chalksonics-707-free/` | 15 sounds, one hit each, "clean and direct" | unknown |
| BØLT | `bolt-707clean/` | 15 sounds, one hit each, "high-end DI" | unknown |
| hyperreal (1999) | `hyperreal-tr707zip/` | 15 sounds, one hit each | unknown |
| Aminet "tek" | `aminet-tek/` | 15 sounds, one hit each (GUSMax line in) | unknown |
| Commons (CC0) | `commons-rom-cymbals-vs-output/` | the raw crash and ride ROM samples against a unit's output | unknown |
| YouTube and archive.org | `yt-*`, `archive-*` | demos, all sounds, the factory demo songs, the 64 preset patterns | per README |

## Budget

- **CPU:** `tr707bench`'s `pattern` workload (factory pattern A1 from the sequencer) under 3.4 %
  of a core at 48 kHz on an M5 Max (0.034 s of CPU a second of audio). Last measured: 2.6 % with
  the computer quiet, 3.3 % with other builds running (2026-12-07; CPU round 1 measured 3.05 %).
  Where it goes (sampled): the diode networks' solves about 30 %, the firmware's CPU and timers
  25 %, the resampler 20 %, the rest of the slot 15 %.
- **Paced deadline test** (`lemusdeadline_instrument tr707 --paced`): no block missed at 128 or
  1024 (2026-12-07, other builds running): at 128 the average block 7.9 % of its deadline, notes
  18 % at worst, the worst block 66 % while X2's resonator moves (each move prepares the machine
  again; SERVICE, not automatable); at 1024 the worst 27 %. The figures of 2026-12-03 (27 % and
  18 %, notes 1.3 %) were of a silent machine: the test plays on channel 1, which the unit then
  ignored.
- **The open panel:** at rest it draws 0.4 % of its area a second (a step LED and LCD dots
  blinking), a pattern playing 1 % (`tr707plugintest`, "The open panel's repaints").
- **Check set baseline:** 2026-12-13, golden renders `build/tr707-golden-5`; service checks
  (`tools/service/check.py`) pass; SPICE suite (`tools/spice/suite.py`) passes, largest error
  0.010 % of peak; `tr707corners` passes, no unconverged solves.

## Plan, in order

**Planned, not started: changing patterns from the DAW** (decided 2026-12-12, every machine with a
sequencer). Asked on ro-mono-303 (GitHub #12): its pattern keys as host parameters, so a DAW can
record and play back pattern changes. One way for every machine, in the host; how is not decided.

1. A/B scenes: the listen (samplivor one-shots 487-502 and 1189-1190, preset patterns A1-A4
   503-506). 500, the crash at velocity 46 and 48, heard and approved 2026-12-15.

Waits on data: R73 (above); the firmware's version; the real unit's hit-to-hit spread (±1 dB
by 30 ms RMS on A1's cowbell in 0tWJfklSewU, ours 0.2 dB: the firmware's trigger pulses,
1.1-1.56 ms, move the EG's peak only ±0.25 dB, the ACCENT reading flickering at the MIN edge
another ±0.35 dB; a second clean pattern recording would tell the unit from the recording).

## Tried and dropped

## Declined

## Done

- 2026-12-15, ux: SERVICE as the voicing board. It was the front panel shrunk, with a drawer of
  trimmer rows; read as a second panel. Now the board alone, its component side, every part the
  drawing shows where the service notes' board drawing (p.14) puts it, drawn as what it is (values
  from p.12-13), TM-1 to TM-3 turning on it; zoom 1-6x (wheel, pinch), drag to move,
  double-click for the whole board; the drawer keeps the trimmers, X2, the LCD's TEMPO window as
  a reading, and the procedure. Placement and what's missing: `docs/boards.md`. Plugin tests pass
  (snapshots whole, zoomed, a trimmer's hover); auval OK. Sound unchanged (the view only).
- 2026-12-16, ux: REAR's cables as the TR-909 draws them (decided 2026-12-16 for every machine,
  `common_gotchas.md`, "A cable you can't see"). A cable was only a lighter ring round the socket,
  missed when looked at. Now each plug is end on over its jack (ring and boot), its cable hangs
  below the panel to a tag naming the plugin output ("BD output"; "BD: off in DAW", dashed, when
  the host has it off), L and R(MONO) always in, tagged "Main L out" and "Main R out"; the tags
  take two rows, so ten never overlap. The cable is a shade lighter than the view behind it, or
  it can't be seen there. Plugin tests pass (a new snapshot with every out cabled); auval OK.
  Sound unchanged (the view only).
- 2026-12-15, ux: the rear in one strip. It was cut in two rows, the left part over the right, to
  make its print bigger; seen, that read as no real 707. Now the whole rear at its proportions
  (380 x 40 mm at 3.1 px/mm, the front panel's 3.2) across the view, centred, as the TR-808's,
  TR-909's and R-100's are; its print at the front panel's size. Plugin tests pass (a jack's hover
  and click land on it, the cables drawn); auval OK. Sound unchanged (the view only).
- 2026-12-13, A/B: scene 500's accented crash was compared at the wrong accent. Heard: the real
  accented crash less blurred than ours. samplivor's two crash files decay alike: fitted together
  (the decay's shape against the model's by code, and their level difference) they are 1-3 codes
  apart at every transistor factor tried (440: 40 and 43; 880: 23 and 24), never 63. The crash's
  scenes (500, 502, 1189, 1190) now play velocity 46 and 48: ours within 0.3 dB of the normal hit
  in every window over the hit, the accented +0.6 to -0.7 dB (were +1.0 to -1.8 and +2.0 to
  -3.8). Aligned, the two waveforms correlate 0.93-0.98 over the whole hit (ours runs 0.12 %
  fast, 2 cents). SynthMania's crashes, isolated from the voices sounding with them (ours
  rendered crash alone and the rest alone; hits where the crash is 12 dB over the rest): from
  code 20 to 30 the real rises as ours does (real less ours 15.4 and 15.4 dB at 30-100 ms), from
  30 to 40 1.5 dB less, as that unit's bass drum does (1.9), so its slider sat a step lower. Every
  recorded crash's decay fits the transistor factor 880 better than 440 (dB rms: CC0 0.31 / 0.36,
  BOLT 0.16 / 0.17, Chalk Sonics 0.20 / 0.32, hyperreal 0.92 / 1.03, samplivor 0.13 / 0.22 and
  0.17 / 0.35). No model change; the samplivor figures in the entry below were against the wrong
  accent. Lesson: a pack's "accent" file says nothing about the level it was played at; read the
  level from the sound (the crash's decay gives its accent code) before reading a difference as
  the model's.
- 2026-12-13, accuracy: the crash's transistor factor (Q14's kQ) 440 to 880, the ride's kept at
  440. Heard: samplivor's accented crash brighter in ours (A/B). Measured, the tone of each hit
  already matched; the accented hit was louder over the normal one than that unit's. Against
  three real crashes: samplivor's accent over normal +1.9 to +4.1 dB by window (was +2.8 to
  +4.6; real +0.7 to -0.3), 2.9 dB rms off (was 3.6); SynthMania's 88 demo-song crashes, real
  against ours by accent code, the first 150 ms spread over codes 20-40 2.0 dB (was 4.0), the
  150-500 ms 0.9 dB (was 0.7); the CC0 crash curve 0.19 dB rms (was 0.27). The normal crash's
  decay 0.9 dB rms from samplivor's (was a match), and the crash about 2 dB louder at the same
  settings. Golden renders golden-5 (only the crash moves); CPU 3.15 % of a core on `pattern`,
  other builds running (budget 3.4 %); plugin tests, corners and service checks pass, auval OK.
- 2026-12-09, ux: the open panel redrew itself whole 30 times a second, changed or not: 3000 %
  of its area a second at rest, a share of a core where drawing isn't done by the GPU (Linux).
  Now each tick draws only what changed on the unit: an LED and its glow, an LCD dot or
  triangle, the readouts under the grid, a key the plugin presses; a click, the host or a
  session (power, cables, parameters, SYNC) still draws it all. After: 0.4 % a second at rest,
  1 % with a pattern playing. A screen that redraws only the areas repainted, over two seconds
  of a pattern, its stop and two seconds at rest (124 frames), stays pixel for pixel the view
  drawn whole (with an LED's area cut to its box, 343 pixels go stale, so the check sees it).
  Golden renders bit-exact.
- 2026-12-07, ux round 2, five faults a DAW would have met:
  - **Silent in every AU host.** A channel left the mix whenever the host had its bus on, and
    JUCE's AU wrapper switches every bus on, so the mix was empty: the installed AU, hosted
    directly (AVAudioEngine, stereo out), gave exact zeros. Now a cable per jack on REAR is the
    plug (above). After: note 36 peaks at 0.50 through the same host, auval passes.
  - **Silent from a DAW's track.** The firmware starts on channel 10 with OMNI off; a new instance
    now has OMNI ON, set with the unit's keys in `Machine::factoryState` (above). Voice mode takes
    any channel.
  - **SYNC: step 1 a MIDI clock late in a third of the starts** (16-28 ms; the rest of the bar in
    time). Start went out 3 ms before the first clock; the firmware takes it for that clock only
    from 4 ms (headless, 72 phases of the firmware each: 27 late at 3.0 ms, 2 at 3.75, none at 4.0
    to 20; under 2 ms all are late). Start now leads by 5 ms, the clocks follow the grid by 5 ms,
    the latency reported is 7.85 ms (5.85). After: 48 starts from inside the bar before at 90-160
    BPM, 12 on the bar line itself and a two-bar loop four times round: each first step -1.5 to
    +1.0 ms from its bar line, every step -1.7 to +1.4 ms from the DAW's 16ths. A Stop can come
    1 ms before the next Start (48 phases).
  - **SYNC: a bar late when the DAW starts past a bar line.** A host that compensates latency
    (Logic) runs the track ahead of its timeline, so a start from a bar comes with the first block
    that far past it: by the plugin's own 8 ms and any plugin's after it. More than one clock past
    (21 ms at 120 BPM, 16 ms at 160) the 707 waited for the next bar line: 9 of 18 starts 2 to 60
    ms past a bar at 90, 120 and 160 BPM. Now a start within the bar's first 5 clocks starts that
    bar at once and the missed clocks follow at once (the firmware counts them 320 us apart).
    After: all 18 play the bar, the first step -1.2 to +1.7 ms after the start, the later steps
    -1.5 to +1.4 ms from the 16ths.
  - **The tail** is endless (it was 2 s): Bitwig's default suspend and Cubase stop calling a
    plugin once its tail has passed with no notes in, and the sequencer would stop for good.
  No change to the sound: with the factory state as it was, bit-exact against golden-3. The new
  instance's state is 1.3 s older (the OMNI keys), so the firmware answers the bench's notes at
  another phase: against golden-3 each hit moves by up to 4 ms, the RMS by under 0.07 dB;
  golden-4 is the new baseline. Checks added to `tr707plugintest`: every bus on as an AU host has
  them, the cables (in, out, saved, into an output that is off), any channel and OMNI off with
  the keys, the SYNC starts (before, on and past a bar line) and the loop, the tail. The A/B scenes were made again (487-506).
  What hid them: the tests host the processor, never the AU, and send on channel 10; the deadline
  test sends on channel 1 and measured a silent machine. Host the installed AU and play it on
  channel 1 before a release.

- 2026-12-03, UX round 1: TEMPO's readout in BPM (the oscillator's tempo; typed BPM goes back) at
  120 by default, as the other drum machines (it was 0-10 at the knob's middle, 166 on the LCD);
  SYNC's tooltip in the other machines' words; every output channel written each block (an
  output bus the host had off carried whatever was in its memory, up to 1e35 in lemus-render's
  aux channels). Bit-exact against golden-3. The A/B template sends on channel 10.

- 2026-12-03, cpu round 1: the resampler computes each tap's coefficient once for L and R; a
  channel's input network at an exact fixed point (same input, state unchanged by its last step)
  skips its solve. `pattern` 0.0388 -> 0.0305 s/s at 48 kHz, `kit` 0.0337 -> 0.0301; bit-exact
  against golden-2 (fa6f5fb).

- 2026-12-03, phases 1-5: the firmware on the HD6303X and the MB63H114 counters; the voicing
  board as `docs/model.md` gives it (the diode networks, the hat's two capacitors, the transistor
  VCAs, the EG buffers' swing, the op-amps' rails); the service adjustments scripted; the level
  standard (BD2 at velocity 100 and the default levels peaks at -6 dBFS).
