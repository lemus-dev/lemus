# Roland TR-707: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the circuit (`docs/circuit/`), the firmware
(`docs/firmware.md`), the model (`docs/model.md`) and the comparisons with the real units found it,
and what is planned. "Real" is the five one-shot packs in `private/tr707/reference/` unless it says
otherwise; `tools/compare/hits.py` compares a render with one.

## Known inaccuracies

### Sound

- **R58 (the crash's EG)** is 470k, not the printed 47k: 47k decays 30 dB in 0.3 s, where the CC0
  recording and all five packs ring for over a second; 470k fits the curve to 0.5 dB rms. Kept
  over the print (decided 2026-12-03). Photos of an early TR-707 board and a TR-727's read 470k.
- **The VCA gains** of the hat (kQ 1000), the crash (2030) and the ride (1220) are fitted: the
  transistors' base-current-to-conductance factor, which the schematic can't give. Hats within
  0.8 / 0.5 dB rms of five units (closed / open); the cymbals to decays and levels together
  (Done 2026-12-17, the accent law).
- **The ride's accent law.** samplivor's normal ride decays as ours does at code 26 and its
  accented one as ours at 50 to 63, but the two are 3 dB apart, where ours at those codes are
  9 dB apart. At codes 40 and 63, the other voices' codes in that pack, ours is +2.1 and +3.1 dB
  against the other voices and the accented decay fits to 1.2 dB rms, but the normal one rings
  too long (3.3 dB rms; scene 501). With R73 1M the normal hit fits and every free-code ride
  doesn't (Done 2026-12-17). The accent bus charges every EG the same way, so the circuit gives
  no flatter law for the ride alone. samplivor's two crash files are the same hit (0.6 dB apart
  at the peak, the same decay). Waits on data: ride recordings with their accent settings.
- **The crash at the lowest accent codes.** In the factory-pattern video, A2's four crashes
  (codes 20-21) are 6-10 dB under ours against the rest of the kit (heard 2026-12-18, scene
  504); at the same codes D15's ride matches ours within 1 dB, and samplivor's crash at codes 40
  and 63 matches too. Every crash in the 64 factory patterns is at codes 20-22 (the slider at
  MIN), so the video can't tell a crash fader set low from a steeper accent law; the circuit
  gives the crash no steeper law than the ride's. Waits on data: a crash recorded at a low
  accent with the faders known.
- **The cymbal stage of later boards** (10k/470, a later TR-707's and a TR-727's, cymbals.md flag
  6) is not modelled: no recording of one. With the same transistors its cymbals would peak up to
  about 10 dB lower and ring the same.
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
- **SYNC: PATTERN** (2026-12-31; `firmware.md`, "Playing patterns from notes"). Before a note that starts its pattern afresh the one before
  goes quiet, 50 ms early in the same group and up to 100 in another: the 707 has to stop before it can be set. At 120 BPM that is
  less than a 16th, above 150 it can cost the last one. A note within about 50 ms of the last key's (a strummed chord, live), and the
  first one after the panel was used, or as a track plays by itself, can start up to 65 ms late, once. Set to PATTERN, the 707 takes about 3 s to go to
  S-M, and plays no notes before. Of notes less than 100 ms apart (16ths above 150 BPM, a pattern each) only the last is heard. A project saved right after SYNC leaves PATTERN under a note, or with the plugin bypassed then, can open as the note had it (playing, in S-M): SYNC to
  PATTERN and back puts it right. Several hundred control changes just before the DAW stops, on HOST, then PATTERN and a note within the same 0.3 s: HOST's Stop
  still waits behind them at MIDI IN and stops the note's pattern (read from the code, not made to happen).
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
- **Check set baseline:** 2026-12-17, golden renders `build/tr707-golden-7`; service checks
  (`tools/service/check.py`) pass; SPICE suite (`tools/spice/suite.py`, the ride's deck with R73
  2.2M) passes, largest error 0.010 % of peak; `tr707corners` passes, no unconverged solves.

## Plan, in order

**Planned, not started: changing patterns from the DAW** (decided 2026-12-12, every machine with a
sequencer). Asked on ro-mono-303 (GitHub #12): its pattern keys as host parameters, so a DAW can
record and play back pattern changes. One way for every machine, in the host; how is not decided.

1. A/B scenes: the listen (samplivor one-shots 487-502 and 1189-1190, preset patterns A1-A4
   503-506). The cymbals (Done 2026-12-17, both entries): 500, 501, 502, 1189, 1190 (the crash
   now at velocity 81 and 127, as the other sounds) and 1385, each with the 0.1.1 sound beside
   it.

Waits on data: the ride's accent law (above); the video's tom fills D5-D8 against ours (below, 2026-12-18); the firmware's version; the real unit's hit-to-hit spread (±1 dB
by 30 ms RMS on A1's cowbell in 0tWJfklSewU, ours 0.2 dB: the firmware's trigger pulses,
1.1-1.56 ms, move the EG's peak only ±0.25 dB, the ACCENT reading flickering at the MIN edge
another ±0.35 dB; a second clean pattern recording would tell the unit from the recording).

## Tried and dropped

## Declined

## Done

- 2026-12-31, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the 64 stored patterns.** SYNC's list has OFF, HOST,
  PATTERN; the app has it too, OFF and PATTERN. What it does: `README.md`; what the firmware needs of it, measured:
  `docs/firmware.md`, "Playing patterns from notes". The notes and the DAW's clock under them are shared (`host/PatternNotes.h`),
  the hand on the panel is the 707's own (`core/patternplayer.h`). PATTERN is a new parameter, "patterns", not automatable since it
  changes the latency (8.2 -> 103.2 ms); "sync" stays the switch it was. With it off the sound and MIDI OUT are the same to the bit
  (six sessions of 64 s, hashed). The checks every machine with it has are in `tests/patterns.h`. Lesson: stopping the 707 on the
  note itself cost up to 100 ms of the pattern before; it now plays on until the keys have to go down.
- 2026-12-31, fix (unreleased): **SYNC on and POWER off and on: the 707 came up on its own tempo and stayed there,** SYNC still
  lit. It is set to S-M again a second after POWER.
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`,
  `host/MidiClock.h`), as every machine that waits for a bar line; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  A Stop just after a loop's wrap no
  longer leaves the next Play's first bar silent. Clocks sent at once go 2 ms apart (`kClockGapSeconds`): with more than five after a Start
  at 1 ms or less, the firmware can lock up, and play nothing until the power goes off. The rules are played
  against a DAW at random in `tests/follow.cpp`, and on the unit in `lemustest_tr707`.
- **2026-12-25, fix (found in a review; unreleased): with the DAW's bars off the clock's grid, a loop could stay
  silent for good.** Its only bar line rounded to a clock past the loop's end, and the start waited for it every time
  round. The rounded one is looked at now (`host/BarLine.h`). `lemustest_tr707`, "a loop whose one bar line is just
  before its end".

- **2026-12-25, fix (found in a review; unreleased): a session saved while SYNC pressed its keys opened
  with one of them still down.** The unit's state holds the keys, not who pressed them; the save now says it was
  SYNC ("syncKeys") and the load releases them. A key held by hand stays down. Sessions from older versions don't
  say, and open as before. `tr707plugintest`, "saved while SYNC presses its keys".

- **2026-12-21: MIDI IN at cable speed.** The board put the next byte on the line only once the
  firmware had read the last one, which left an idle bit after each byte: 352 us a byte instead of
  320, about 10 % slow on a long stream (an 8,000-byte SysEx took 2.84 s, not 2.57). Now the next
  byte follows the last with no gap, as on a cable, read or not; the UART holds at most one waiting.
  Found by the long-SysEx check (common_gotchas.md). Check: tr707plugintest "a host's SysEx at
  Play" (2.58 s against 2.57 expected); every other check passes, SYNC included.

- 2026-12-18, the factory-pattern scenes: the D7 and D15 clips were cut at the wrong places in
  0tWJfklSewU (heard: the real side played other patterns). D15's first 2.3 s were D14's end;
  D7 started 3 steps late and ran into D8. D15 rebuilt from 490.48 s, four cycles of 2.331 s,
  one overall offset (per-step lag search did not settle): each cycle's onsets correlate 0.69-
  0.70 with ours; abscan against 0.1.1, 5.4 / 11.0 to 4.7 / 9.4 dB. D7 taken out: the video's
  tom fills (D5-D8, 409-421 s) line up with ours nowhere better than 0.55 (that unit's fills
  differ from our firmware's, or the toms' onsets don't lock); the clip and scene are in
  private/tr707/reference/scenes/presets-unmatched. The video figures in the two 2026-12-17
  entries below (D7, D15, the ride against the crash) came from those clips: D7's don't hold,
  D15's are from a clip one cycle off at the start.
  Each preset scene (A1-A4, D15) also has ours through the video's chain as measured ("video
  EQ"): the video's long-term third-octave spectrum against ours on A1, A3 and A4 (no cymbals),
  median, +4 dB at 3 kHz, +9 at 6.3, +14 at 10, +16 at 13, -9 below 25 Hz; one linear-phase
  filter. Through it D15, not in the fit and ride-heavy, is within 0.8 dB rms of the video from
  40 Hz to 16 kHz, the ride's bands within 1 dB; A2 (four crashes, not in the fit) 2.7 dB rms,
  ours 2-6 dB over the video from 1.6 to 5 kHz.
- 2026-12-17, accuracy: the cymbals' accent law, after the cymbal stage below. Fitted together
  to samplivor's decays at the other voices' codes (40, 63) and its levels against the other
  voices, with the CC0 gain curve, four packs (accent code left free) and the factory-pattern
  video (codes the firmware writes) as checks. Now the crash's kQ 2030 (was 4068), the ride's
  1220 (was 2034), R73 the printed 2.2M (was 1M), D17's drop 0.1 V (was 0.25: a germanium
  junction at the few uA a 1 uF charge ends on, after the 1.1-1.6 ms trigger). samplivor's crash,
  decay dB rms and level against the other voices (normal / accented): 0.87 / 1.74 dB and +1.5 /
  +2.7 dB to 0.31 / 0.87 and -1.3 / +0.9; its two files no longer need velocity 46 and 48 (the
  scenes play 81 and 127). The rides at their best codes, dB rms: CC0 5.8 to 2.2, BOLT 6.0 to
  0.3, Chalk Sonics 0.9 to 0.3, hyperreal 1.3 to 1.1, aminet 0.9 to 0.9. Crashes unchanged
  (0.71 dB rms on average). samplivor's ride at 40 / 63: level +4.4 / +5.0 to +2.1 / +3.1 dB, the
  accented decay 3.9 to 1.2 dB rms, the normal one 0.9 to 3.3 (known inaccuracies, the ride's
  accent law). The factory-pattern video (codes near 21): the ride 0.8 dB quieter, D15 +1.7 and
  D7 -3.1 dB against the other voices, and 5.7 dB under the crash (was 9.5; the video has them
  close). abscan, ours against 0.1.1, dB rms off the recording (spectrum, frame by frame): crash
  (500) 1.4 / 3.2 to 1.0 / 2.7; ride (501) 0.5 / 4.7 to 0.6 / 6.1 (the normal hit's tail); all
  fifteen (502) 3.7 / 5.4 to 0.8 / 4.3; crash alone (1189, 1190) 1.0 / 2.4 to 0.9 / 1.9 and 1.6 /
  3.5 to 1.0 / 2.4; D7 (1384) 6.5 / 10.2 to 3.7 / 8.9; D15 (1385) 5.3 / 11.9 to 4.5 / 10.6; no
  band worse by over 3 dB. Constants only, no CPU cost. `tr707plugintest`: the OMNI check pressed
  SHIFT and MIDI CH in the same instant, which the key scan reads in either order (the ride's
  longer tail moved the test's timing): SHIFT now goes first, as a player's hand does, and the
  note-map check keeps its 0.6 s between notes before waiting for quiet. The SPICE suite's ride
  deck has R73 2.2M. Golden renders `build/tr707-golden-7`; corners, SPICE suite, service checks,
  plugin and host tests pass; auval OK. Lesson: fit decays and levels together; a value fitted
  to one recording's decays (R73 1M) moved away from the print to make up for gains fitted
  alone.
- 2026-12-17, accuracy: the cymbal stage, R62/R65 47k and R63/R64 100 (were 10k and 470).
  Reported: the ride far too quiet against the other voices (every other fader at 2 to hear it).
  Cause: the archive scan prints a second value above each of the four in broken print, read as
  TR-727 alternatives and skipped; a sharper scan of the same notes shows them black and struck
  through, the earlier values (cymbals.md flag 6). Photos: an early TR-707 board has 47k/100, a
  later one and a TR-727 10k/470. Every recording has the cymbals where 47k/100 put them. Both
  transistor factors × 4.62 (the tap's source resistance, 460 to 99.5 Ω), which keeps every
  fitted decay and accent law: +13.4 dB on both cymbals at every accent, nothing else changed.
  Against the other voices (ours less real, the other voices' median; + is ours louder):
  samplivor's ride -8.9 / -8.4 to +4.6 / +5.1 dB (normal / accented); 0tWJfklSewU's factory
  patterns (slider at MIN), matched-filtered per hit, the ride in D15 -11.0 to +2.5 dB, in D7
  -14.3 to -2.3; samplivor's crash at its decay's codes (23, 24) -30 to -16.7 dB, at code 40
  -11.9 to +1.5 (known inaccuracies, the cymbals' accent law); D7's crash +2.4 to +14.5 (most
  likely that unit's crash fader set low). IC26 reaches its +3.7 V swing on 26 slots of
  an accented crash (the first peaks), nothing else. abscan: all fifteen (502) 4.2 to 1.3 dB rms
  off the recording's spectrum, D7 (1384) 6.5 to 4.2, D15 (1385) 5.3 to 4.6; no band worse by
  over 3 dB. CPU unchanged (old and new benched in turn on a busy machine: the same time per
  emulated cycle within 1 %). `tr707plugintest`'s note-map check waited 0.6 s between notes,
  and the louder ride's tail after note 51 was taken for note 52: it now waits for every output
  to go quiet. Golden renders `build/tr707-golden-6`; corners, SPICE suite, service checks,
  plugin and host tests pass; auval OK. SERVICE's board: R62/R65 now read 47K. Not modelled: the
  later boards' 10k/470 (known inaccuracies). Lesson: a value printed twice is a revision until a
  sharper scan or a photo says otherwise; check its level against the recordings before skipping
  it.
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
