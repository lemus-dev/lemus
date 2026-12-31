# TR-909: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription and the comparisons with the real
units found it (`docs/circuit/*.md`, `docs/reference.md`, `docs/model.md`), and what is planned.
"Real" is the AudioRealism unit (`private/reference/real909/packs/audiorealism_tr909_ultimate`,
a late board, played at DAC code 21) unless it says otherwise; "RR" is Rob Roy's 1995 unit (an
early board).

## Known inaccuracies

### Sound

The calibration (`docs/model.md`, "Calibration") fitted the AudioRealism unit; what it leaves:

- **BD.** The body's 2nd harmonic (-21.5 dB against AR's -28, RR's -29 and a third unit's -24.5 to
  -27: perhaps 3-6 dB high; the 3rd and the half-cycles' ratio are spread between units, the model
  inside: AR -26 / 0.95, scherer.de's unit -31 to -33 / 0.77, the model -33 / 0.84); DECAY 0 (t-20 93 against 106 ms, tail τ 21 against 29: Q3/
  Q4's release or the VCA's law near its threshold); the click's real cause (R44 36k stands for it);
  the accent 0.7 dB low around code 35 (`circuit/bd.md`, "Calibration").
- **SD.** The snappy's burst at the trigger's end 2.5 dB weak at SNAPPY 0-0.5 against the AudioRealism
  unit (right at 0.75-1); the pitch bend's first milliseconds 3-10 % high (C66 -25 % would fit it, outside its
  tolerance and worse elsewhere); the drum 1-1.5 dB hot against the snappy; the drum's t-20 8-12 %
  short and t-40 5-10 % long (`circuit/sd.md`, "Calibration"). The noise's top octave was the board's
  rate (fixed 2026-10-22, below).
- **Toms.** The far tail 0.04-0.14 octave short at -40 dB (0.07-0.16 before the tantalum capacitors'
  dielectric absorption, 2 %): the unit's tail has another shape, its VCAs closing as the envelope
  nears V_BE; the accent's top 0.4-0.7 dB short; the tom noise's
  attack up to 1.3 dB strong; HT's held-out TUNE settings 25 cents low (`circuit/toms.md`).
- **RS.** The output taken from IC50a rather than the drawn IC50b (the evidence is strong: five
  units' flat tops at half the negative peaks); the board's copper (SN p.10) wires IC50b as drawn,
  so the units' difference would be values (C121, C122, R421), not wiring; the accent's top 0.5 dB
  short.
- **HC.** The fourth tooth a spike where AR's, Regebro's and RR's units have a full tooth (C64, C62,
  Q86 don't do it; scherer.de's unit has it mostly 3-12 dB down, so units differ), and with it the
  tail at 60-250 ms (120 ms against 94); the first tooth's interval longer than the
  second, the units' shorter (comparator d's hold on the first slam); the late tail: ISC 1e-11 on
  the (S) part fits it within 2 dB but the shared card is left without it.
- **HH.** The OH's t-40 at full DECAY 544-555 ms against 520; RR's 5-8 % longer decays and its
  OH law; the early board's low end (RR has 6-14 dB less below 150 Hz than the model's rectified
  pedestal, though RR's waveforms are its sampler's).
- **Crash, ride.** The 4011UB gates' drive x1.72 is above every published typical (the level-1
  MOSFET may stand for the gates' transition speed rather than their drive); a ripple of ±20-35
  cents along TUNE; the crash's VCA bends 2.3 dB more at its envelope's end on AR (not on RR).
- **The (S) transistors.** A selected 2SC2603, fitted as `2SC2603S` (BR 6.5) on the snare's
  snappy; if the AudioRealism unit's clap TM is at the service notes' spec, BR 2.2 instead
  (`circuit/s-transistors.md`).
- **One unit.** The calibration is the AudioRealism unit's; RR's differs (its toms 14-92 cents
  higher, its BD's decay shorter, its VCOs unlocked).
- **Rates.** The sample voices' 15-20 kHz band 0.5-0.7 dB low against ngspice at 192 kHz. The
  analog voices at 88.2-96 kHz: the noisy ones (SD, HC) 0.4-1.2 dB low at their jacks over 10-16
  kHz and about 2.5 dB at the master out over 16-24 kHz, against the board at 384 kHz (`docs/model.md`,
  "Rates"); a board at four times the rate takes most of it, inaudibly, for 1.5 times the CPU
  (tried, out).

### Behaviour and features

- **CPU.** The busy kit (`tr909bench`'s `kit`) costs about 2.28 G cycles a second at 48 kHz on
  an Apple M1 Max, all on the host's audio thread (1.85 G on an M5 Max, its worst 512-sample block
  74 %, every voice's 95 %; with the Newton island since 2026-11-29 1.72 G, 69 % and 89 %): over
  half a core, against the half (1.6 G) planned. Of the solver's time on the busy kit (`tr909replay`): the
  comparator VCOs (the snare's two, the low tom's three, the BD's) about 40 %, two thirds of it
  their flips, each redone in sixteenths over three or four samples; relinearisation about 17 %;
  the hi-hat's and crash's VCAs and output stages, at 192 kHz, about 20 %. The worst blocks
  (`lemusdeadline_instrument tr909 --paced`; 2026-11-29, Done): at 128 samples, a trigger's edge
  on top of the voices already ringing (a tom's edge costs about 40 % of a block, as much as three
  toms ringing for one), up to 107-113 %, one or two blocks in 13,200 past the deadline; without an
  edge, the bass drum, snare and three toms ringing together cost about 85 % of a block (their
  twelve comparator VCOs' flips). At 1024 samples those dense passages set the worst block, 67-70 %,
  and the edges don't matter.
- **Not emulated:** the tape interface (SAVE, LOAD, VERIFY, TAPE SYNC's input), the cartridge
  (detected as absent), TRIGGER OUT (modelled in `rs.cir`, not an output of the plugin), the MIDI
  out's clock, start/stop and song select (its channel messages go out), the analog voices' own
  power-on transients (they start at their operating points: from 0 V they measure the same,
  `circuit/power.md` §5), the supply rails' ramp (so the serial number's D701 change, a brown-out
  reset, does nothing).
- **SYNC: PATTERN** (2026-12-30; `firmware.md`, "Playing patterns from notes"). The first note after track write, SAVE or LOAD,
  or after SHIFT + TEMPO MODE by hand, is up to 45 ms late, once. While the tape interface runs the 909 reads no MIDI, so
  notes are silent. A step that has begun as a note lets go or another comes can still sound, up to 8 ms later; one due within
  18 ms before a note that starts another pattern isn't played. A bank dump sent as notes play holds a start back, past the
  note's end too (the next note puts it right). A step key latched with a right-click picks its pattern again under a held note.
  A control change just before SYNC leaves PATTERN holds the next note back up to 18 ms, once. A note held as SYNC goes to PATTERN
  isn't let go on MIDI OUT (Chris, 2026-12-30: listed, not fixed).
- **SERVICE:** the power supply's and transformer's places are assumed (`boards.md`); the boards'
  colours and where they print the designators are a guess (no photograph found); R114 and R115
  aren't placed; a diode's band and a transistor's flat face aren't from the drawing; the switch
  board, the DIN board and the power supply aren't probeable (the model has no netlist for them).
- **Accent DAC labels.** p.11 reads as RA1 (IC2) into the snare's IC34b and RA2 into the BD,
  against `interface.md`'s reading and RES's table; which IC decodes 4001 and 4002 is untraced.
  The board follows the firmware's addresses (4001 with the BD's trigger, 4002 with the snare's), so
  only the labels are in question.
- **Production changes** are `.param`s of the netlists (`circuit/*.md`), set from the unit's serial
  number in SERVICE (`core/revisions.h`); the default is the late board.
- **SERVICE's tracks are made up.** The pads are where the service notes' board drawing puts them,
  but the tracks joining them are generated (`makeCopper`: each pad to its nearest neighbours of
  other parts, a spanning forest), not the board's own. Real or none (decided 2026-12-03): trace the
  tracks from the drawing, or draw none, as the TR-606's SERVICE does.

### Reference data

- One unit on a fine knob grid (AudioRealism), a second (RR) on four dial marks, a third
  (scherer.de: his hats, and since 2026-10-22 his `909.rar`, every voice with the knobs turned
  during the takes, knobs and outputs unknown: only knob-free measures). No paid sets.
- No measurements of a real unit's parts or nodes (no real hardware here).

## Plan, in order

1. **CPU**: the busy kit under half a core, with a golden-render bench showing the sound unchanged.
   2026-10-22 took it 17 % lower (Done); what is left needs a decision (the two below) or
   another treatment of the flips:
   - `TR909_AHEADZONE=0` (a comparator's flip is found by the sample's trial step rather than
     predicted a sample ahead): 5 % less, the snare's VCOs 25-60 ppm further from ngspice (-120 to
     -145 ppm; 0.04 cent), the CMOS test VCO closer (+71 to -22 ppm), the others unchanged; the
     busy kit's envelopes within 0.1 dB of now, its spectra 0.01 dB.
   - The sample voices at 96 kHz rather than 192 (`TR909_GROUP=1`): 11-12 % less on the busy kit,
     the hats' and cymbals' highs lower: -0.3 dB at 10 kHz, -0.8 at 16, -1.5 at 18, -2 to -2.5 at 20.
   - A flip's substeps in quarters rather than sixteenths (tried 2026-10-23): 3.3 % less on the
     busy kit, 5 % on every voice, the VCOs 150-250 ppm further from ngspice; out. Coarse only
     after the flip keeps the pitch and saves nothing.
   - 2026-11-01 research (`build/tr909-research/report-flips.md`, `report-rates.md`; prototypes
     in `flips.patch`, `rates.patch` there, env-gated): nothing found keeps today's accuracy for
     less. What is left, each a decision:
     - The Newton island: kept 2026-11-29 (below; Done, 2026-11-29).
     - The sample voices at the board rate with their op-amps' poles by the trapezoidal rule
       (`TR909_GROUP=1 TR909_GROUP_TRAP=1`): 7.0 % off the busy kit (ch/oh/cr/rd 25-27 %).
       Against ngspice: better than today below about 15 kHz on the hat and crash. Above that,
       the crash's 18-20 kHz is -1.36 dB (today -0.77), the phase-counting difference is 10-13 dB
       worse and the incoherent part 2-4.5 dB worse; the ride's incoherent part is 2-6 dB worse in
       every band. That's the VCA partition at the board rate, the limit. A trade: by ear (hat,
       crash, ride loops) or not at all.
     - The same with a fitted 24-tap FIR (the solver at 96k against itself at 768k, not against a
       recording): 6.5-6.9 % off. The total difference beats today's in every band but the
       cymbals' 0-2 kHz. A fit, so a decision first.
   - 2026-11-29, the worst blocks on one thread (Done, 2026-11-29): nothing found cuts them for the
     same sound. The patches are in `build/tr909-spike-options/`. Neither of the two below reaches
     the goal of the worst 128-sample block under about 70 % and the busy kit's worst 512-sample
     block under 60 %; each is a decision:
     - Decision: trigger edges with the backward-Euler quarters alone, without the jump and the
       eight samples in quarters (`edges-without-jump-or-substeps.patch`): the largest 128-sample
       block's instructions 59 to 52 M (-13 %), the busy kit's worst 512-sample block -3.5 %, the
       averages unchanged; the clap's envelope moves 0.8 dB and its spectrum 1.9 dB, the bass
       drum's spectrum 0.4-0.75 dB, the rest within 0.1 dB. Not recommended.
     - Decision: a knob moves only the partitions whose parts follow it
       (`knob-rebuilds-only-its-partitions.patch`): a voice's partitions all take its controls, so
       a knob rebuilds every one of them (6-10 a block while it turns) and throws each out of linear
       mode. -1.9 % over the deadline test's knob sweeps (-2 to -9 % for most knobs), the worst
       blocks within 1 %; renders differ only while a knob moves, -73 dB re RMS, envelopes and
       spectra 0.00 dB (the bench's `automation`). Inaudible; small.
     - The declined trades stay declined.
   - Decided 2026-11-29: kept; no difference heard in Lemus AB 399-405 (the factory patterns: the
     real unit, the plugin before it as a WAV, the island live). The Newton island (Done,
     2026-11-29): flips 18-41 % cheaper, the busy kit 9789 to 9012 Mins/s (-7.9 %), every voice
     11474 to 10123 (-11.8 %), the deadline test's p99.9 13-16 % fewer instructions; the VCOs'
     pitch against ngspice within 9.4-11.9 ppm of before, the size of that measure's own noise.
     Left on the dense passages and edges: the declined trades stay declined.
2. **The remaining gaps above**, one by one, where a mechanism can be found (not by fitting parts
   to measures they don't drive). Found 2026-11-01 (`report-rates.md` §2): an op-amp's internal
   pole is integrated by backward Euler (first order; the comparators' by the trapezoidal rule).
   That is most of the sample voices' top-band loss. With trapezoidal poles at today's 2x
   (`TR909_GROUP_TRAP=1`), the hats, crash and ride come 1-10 dB closer to ngspice in every band,
   for +0.3 % CPU. On the hat, no ringing near Nyquist at 96 or 192 kHz. Backward Euler was kept
   because the trapezoidal rule maps a MHz closed loop near z = -1 and rings
   (`circuit/solver-mosfet.md`), so other voices (and the mix board) need checking voice by voice
   before it goes further. It changes the sound (towards the circuit): a decision.
3. **More units** from free recordings (scherer.de's `909.rar` came 2026-10-22; others as they are
   found) to tell unit differences from model errors.

## Budget

- **CPU:** `tr909bench`'s `kit` under half a core at 48 kHz (1.6 G cycles a second, Apple M1
  Max) is plan item 1's goal. Measured there (2026-11-01): 2.41 G over all threads, 2.28 G on
  one, about 75 % of a core taking 1.6 G as half; its worst block about 55 %, every voice at once
  about 97 % of a block, with two worker threads. On one thread since 2026-11-28 (Done), on an M5
  Max: 1.85 G, its worst block 74 %, every voice at once 95 %. Nothing measured so far reaches the goal without a
  declined trade (plan item 1, Tried and dropped). For the ship gate (decided 2026-11-02: ship as it is), the last
  measurement plus about 10 %: `kit` under 2.65 G cycles a second over all threads at 48 kHz, its
  worst block under 60 %. Half a core stays plan item 1's goal. Decision: the worst block's 60 %
  was the two workers' measurement (41 %) plus margin; on one thread the same work measures
  72-74 % (169 M instructions in the worst block, BD, SD and clap struck together with the low tom
  ringing), and 2026-11-29's round found nothing that brings it back for the same sound: the
  budget the one-thread measurement plus about 10 % (80 %), or one of plan item 1's options. Paced
  (`lemusdeadline_instrument tr909 --paced`, an Apple M5 Max under other work): at 128 samples
  average 33 %, p99.9 83-85 %, worst 107-113 %; at 1024 samples worst 67-70 %.
- **Check set:** there: `tr909corners` (2026-11-16: the controls' extremes, 84 cases at 44.1, 48
  and 88.2 kHz, about 30 s; fails on any circuit step that didn't converge, broadband noise on the
  BD, toms or rim shot, or output that isn't finite or bounded; `--each`, `--wav`),
  `tr909plugintest` (MIDI and voice mode, accents, sync, sleep and wake,
  state, power-on; `--panel`; `--service`: the serial number's revisions, TM, the scope's probes),
  `lemustest_instrument` (`tests/host.cpp`), `tr909bench golden|check|time` (CPU %, cycles, worst
  block, Mins/s; envelope and spectrum against golden renders), `tr909replay`,
  `tools/spice/suite.py`, `tools/tr909seq/tests.py` (54 firmware checks), `tools/compare/` (per
  voice against the units, `sequencer_timing.py`), the A/B scenes
  (`private/tr909/reference/scenes/`: ar, factory-patterns, video). Service checks:
  `tools/service/check.py` (2026-11-02, about 7 s), every service-notes figure the model can run
  (p.1 specs, p.5-6 firmware, hi-hat and snare figures, p.9's traces against their pairs, p.11's TM
  and rim-shot sketches, p.12 rails), on the notes' parts and the unit's: 62 of 75 pass. The 13
  fails: the unit's TM (4.1 Vp-p, not 2), the snare's V_DD peak (4.1 V, not 5), and from p.9 the
  LT and CH accent ratios, the snare's spike as its trigger ends, the CH-accent and OH
  lopsidedness; each on both calibrations but TM. Missing: a random-settings stress and a long-run
  case in plugintest. Golden renders of the current code: `build/tr909-golden-island` (2026-11-29, the Newton
  island; `build/tr909-golden-spike` before it, 2026-11-29;
  `build/tr909-golden-solver`, 2026-11-16, after the failed samples' retry, and
  `build/tr909-golden-pre` the code before it). `TR909_BLOCKLOG` and `lemusdeadline_instrument
  tr909 --paced` (128 and 1024) for the worst blocks.

## Tried and dropped

- 2026-10-17: located-event flips (a comparator's flip located inside the step): slower and less
  accurate.
- 2026-10-22, CPU: relinearised devices as corrections to fixed matrices (12 % slower), a predictor
  and fresh factorisations in a flip's substeps, linear mode on a comparator's approach, a
  column-major LU for Newton (3.6 % slower), the solved devices (1.2 %, the sound moved): Done,
  2026-10-22's CPU pass. Also a refactorisation on a change of the Jacobian.
- 2026-10-22, accuracy: dielectric absorption for the BD at DECAY 0, the 4011UB's input clamp for
  the cymbals' clocks (Done, 2026-10-22).
- 2026-11-01, the flips research (`build/tr909-research/report-flips.md`); nothing saves at today's
  accuracy:
  - quarters with sixteenths only where a corner falls: slower (a quarter costs its four
    sixteenths' iterations);
  - the comparator linear over 10 ranges rather than 2: -1.8 % on the busy kit, one VCO 13 ppm
    further from ngspice (over the 10 ppm bar);
  - Newton started from the last flip's trajectory or a straight line: lands on the comparator's
    second solution;
  - a fresh LU at every sixteenth: 6-9 % slower;
  - re-using linearisations (plan item 1's untried idea): at most 1.7 % of the kit.
- 2026-11-29, the Newton island's forms that didn't pay (the one that did: Done, 2026-11-29):
  - each device linearised once per sample and kept while its ports stay in windows at the
    island's tolerance (linear mode's way): through a flip's sixteen substeps most devices leave
    their windows (3.5 rank-k updates a substep), and the windows sized from the sensitivity
    where the island was built let the comparator's input stage err up to 90 times Newton's
    tolerance once it regenerates: the snare's VCO 10-60 % slower;
  - every device linearised afresh at each substep's start and M factored again: the island is
    right, but the factorisation costs what it saves (a flip's sample 24 µs against 15);
  - the island corrected until Newton's own test holds (iterated, its residual on every device):
    1.7-3 corrections a substep, slower than Newton;
  - the correction including what the island's Newton left on the active ports (a step nearer the
    exact solution): the VCOs 14.7 ppm further from ngspice.
  - at the edges of circuits under 20 ports (the VCOs, the BD's trigger partition): 3-14 % more
    instructions there, so left out.
- 2026-11-01, the sample voices' rate research (`build/tr909-research/report-rates.md`):
  - an exact (matrix-exponential, ZOH) discretisation: not viable, since the stage the D/A steps
    enter is nonlinear with fast dynamics of its own, and the partitions relinearise 60-70k times
    a second;
  - the bilinear rule prewarped (every capacitor, or the out stage): the top band right, the
    0-10 kHz total difference 10-20 dB worse (the coupling capacitors' corners move);
  - the VCA at the board rate, the out stage at 2x: about 3 % off, the same incoherent limit, 83 µs
    later.
- 2026-11-01: more than two worker threads: more cycles, no shorter block (Done, 2026-11-01).
- 2026-11-29, the worst blocks (Done, 2026-11-29):
  - rendering ahead (`build/tr909-spike-options/render-ahead.patch`): the board renders up to 128
    or 256 samples before its output is due, the latency reported that much longer (2.7 or 5.3 ms
    at 48 kHz), each block rendering what is due and then on while under 50-70 % of its time, cut
    at fixed places so every run is the same (the sound the same but for the noise generator's
    phase). Paced at 128, the worst block 110-125 % against 107-113 % without, p99.9 81-89 %
    against 83-85 %: the dense passages are over that share for many blocks running, and three
    voices' edges in one 32-sample step don't split. The largest block's instructions 59 to 50 M,
    for nothing on the clock. The 512-sample bench's worst block doesn't move either;
  - trigger edges only into the partitions the board's lines enter (the trigger, accent, D/A
    lines), not the VCOs and shapers the trigger reaches through them: -0.2 % on the busy kit,
    -1.5 % on the worst block of `everything`, and the clap's spectrum moves 2.3 dB. The VCOs'
    extra cost at an edge is their CV moving, not the substeps;
  - Newton's LU solve unrolled for 17-24 ports as the decomposition is: not bit for bit (the
    plain loop's products are vectorised unfused, its remainder fused), so left as it is;
  - a trigger's edge with no aids at all (no jump, substeps or backward-Euler quarters): costs
    the low tom's trigger partition 9.1 M instructions against 10.5 M (Newton fails at full steps
    and splits on its own), the bass drum's 5.6 M against 8.4 M; not tried in the voices;
  - the edges' step-size systems built ahead after a knob move: done once the knob stops (Done,
    2026-11-29, the knobs' blocks); while it turns they are built again each block it moves.

## Declined

- 2026-10-22: `TR909_AHEADZONE=0`: 5 % less on the busy kit, the snare's VCOs 25-60 ppm further
  from ngspice (plan item 1). Don't offer again.
- 2026-10-22: the sample voices at 96 kHz rather than 192 (`TR909_GROUP=1`): 11-12 % less, the
  hats' and cymbals' highs -0.8 dB at 16 kHz, -2 to -2.5 at 20 (plan item 1). Don't offer again.
- 2026-10-22: HQ, the board at four times the rate, offered twice: 1.5 times the CPU for most of
  the noisy voices' 10-24 kHz shortfall (Rates, above); not heard in the plugin or in Lemus AB
  loops, removed. Don't offer it again, nor as HQ for bounces.
- 2026-10-22: TRIG OUT as a plugin output, the cartridge, the tape interface (Not emulated, above).
- 2026-10-22: a MULTI OUT plugged by the host turning its bus on (Onyx and Logic turn every bus on):
  a cable clicked into the rear panel's jack instead.
- 2026-10-23: a flip's substeps in quarters: 3.3 % less on the busy kit, the VCOs 150-250 ppm
  further from ngspice (they move pitch; plan item 1). Don't offer again.
- 2026-11-02: widening the crash's TUNE range for a unit whose crash goes lower. The unit in a
  factory-song video plays its crash's sample clock at 26.35 kHz for a minute, 109 cents under
  the model's TUNE 0 (28.06 kHz, the AudioRealism unit's; Rob Roy's 27.6); its hi-hat clock is
  within 6 cents of the model's, so it isn't the video's speed. VR25 near its printed 10k (the
  fit has 8.36k) would reach it (TUNE 0 at 25.7 kHz, the top unchanged), but it would move the
  lower half of TUNE away from the calibrated unit. Unit spread: kept as the calibrated unit.

## Done

- 2026-12-30, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the 96 stored patterns.** SYNC's list has OFF, HOST,
  PATTERN; the app has it too, OFF and PATTERN. What it does: `README.md`; what the firmware needs of it, measured:
  `docs/firmware.md`, "Playing patterns from notes". The notes and the DAW's clock under them are shared (`host/PatternNotes.h`),
  the hand on the panel is the 909's own (`core/patternplayer.h`). PATTERN is a new parameter, "patterns", not automatable since it
  changes the latency (3.2 -> 21.7 ms); "sync" stays the switch it was. Its steps come as HOST's do, within 0.2 ms on average.
  The checks every machine with it has are in `tests/patterns.h`: DAWs' own notes, recorded, are played to it there. A first try
  pressed TRACK and the bank's keys for the bank, 57 ms; song select does it in 2.
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`,
  `host/MidiClock.h`), as every machine that waits for a bar line; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  A Play finds the firmware's loop one of two ways, about as often each, now as before: the whole run's steps are 2.4 or 4.5 ms after
  their clocks.
  Fixed with it (every version had it): in track play a jump of the DAW's sooner than about 0.4 of a clock after a clock (8 ms at 120 BPM) was lost, and the track
  played on from where it was. The firmware still plays that clock's step when the Stop comes, and takes no song position until it has stopped. The Stop now waits
  half a clock after the last one (`kStopAfter`); pattern play was fine. A session saved in track play as it played, and opened with the DAW stopped,
  gets two clocks after its Stop for the same reason (`tr909plugintest`, "a session saved as it played"). The rules are played
  against a DAW at random in `tests/follow.cpp`, and on the unit in `lemustest_tr909`.
- 2026-12-25, fix (found in a review; unreleased): **a session loaded within 150 ms after SYNC's own key
  presses let go of a SHIFT the player held.** Only the keys SYNC holds are released now.
  `tr909plugintest`, "SHIFT held by the player stays down".
- 2026-12-25, fix (found in a review; unreleased): **a session loaded in the 140 ms that SYNC presses
  its keys left SHIFT down for good.** The keys it holds are released before the load forgets them. And
  an empty block presses none, nor sends anything: all of it waits for the next. `tr909plugintest`,
  "a session loaded while SYNC presses its keys" and "in an empty block".
- 2026-12-25, fix (found in a review; unreleased): **with the DAW's bars off the clock's grid, a loop
  could stay silent for good**: its only bar line rounded to a clock past the loop's end, and the
  start waited for it every time round. The rounded one is looked at now (`host/BarLine.h`).
  `lemustest_tr909`, "a loop whose one bar line is just before its end".
- 2026-12-25, fix (found in a review; unreleased): **240 KB of SysEx in two short blocks took memory
  on the audio thread** when it came out of the latency's ring at once. The buffer and MIDI IN's
  queue have the room from the start; past 42 s of MIDI's line the queue takes no more.
  `lemustest_tr909`, "240 KB of SysEx in 64 samples".
- 2026-12-25, fix (found in a review; unreleased): **a session that stops as it loads could play
  on**: how long its STOP was held was counted with the wrong block, and a first block of 0 or 1
  sample before a long one held it for no time. The samples played with the key down count now.
  `tr909plugintest`, "it stops too, the key held for".
- 2026-12-10, fix (GitHub #9, a user's report; Chris's go, unreleased): **the panel at rest draws
  only STEP 5's blink** (39.8 small repaints a second, 12 % of the editor: the key and its glow).
  The timer already repainted only on a change, but any LED change repainted the whole panel, and
  the LEDs changed every tick: the 60 ms persistence read at block ends ripples with the dim LEDs'
  four-scan cycle. `Machine::ledLevel` now gives the average over the last four whole scans, an
  LED (and the key it sits in) and the display repaint on their own, past 1/32 of full or when the
  glow comes or goes; the whole panel for POWER, a knob, and once a resized window settles (the
  still parts drawn again at its scale: before, only the next change did it). Sound unchanged (the
  LEDs feed nothing). Lesson: a multiplexed LED is read over whole scan cycles, and repaints only
  its own area. `lemustest_instrument --idle tr909` and tr909plugintest pass.
- 2026-12-07, fix: an endless tail (`getTailLengthSeconds`: JUCE's kInfiniteTail; 2 s before), for
  the next version. Its own sequencer plays with no notes coming in, and a host that stops calling a
  plugin once its tail has passed with no notes in (Bitwig's default suspend, Cubase) stopped it for
  good unless its track was selected (found on ro-mono-303, a user in Bitwig). Idle, it still sleeps
  by itself. No sound change; a check in `tr909plugintest`, which passes. Not tried in Bitwig.
- 2026-11-30, fix (forum t/94: a drum part played from a piano roll, SYNC off, in REAPER and FL
  Studio on Windows; now and then a beat went silent, or one seemed to come extra): the firmware
  lost MIDI bytes. The receive interrupt (162F) ranks below the A/D's and the tempo tick's, and
  the panel scan holds all three off (012B-01A9, 137 us). A byte that landed just as a transmit
  interrupt started (the firmware echoes every byte to MIDI OUT and sends its own F8 in INT), with
  the scan and a tempo tick falling due behind it, was read 1358 states (340 us) after it came, and
  the next byte, 1280 states behind it, had replaced it in RXB. A DAW sends a step's note-offs and
  note-ons back to back, so this lost about one note in 1,200 of a busy part (`tr909plugintest
  --notes`: 28 of 44,160 notes over 30 loops at 100-174 BPM; among them the downbeat's BD at a
  loop's wrap, after the last step's note-offs). A lost byte loses its message; and as the
  firmware takes running status (`tr909seq`), a note-off whose status is lost right after a
  note-on becomes a note-on, a stray hit if the host's note-offs carry a velocity (FL Studio's
  can). Not new: the emulation has had it since the first beta.
  `Machine` now hands the receiver a byte only once the firmware has read the last (MOV A,RXB
  clears the CPU's `rx_unread`; the core and `tools/port_upd7810.py` both), as a sender that waits
  would send it: the bytes keep their times otherwise, and in 20 of those loops a byte waited 0-3
  times a loop, 144-176 states (44 us at most); after four bytes' time it would go in anyway
  (`midiOverruns`; the tape interface reads no MIDI). Whether a real 909 loses bytes this way is
  not known: the margin is 6 % of a byte, and the emulation doesn't model the overrun's ER flag,
  on which the firmware drops the byte it read too (16F4). Ruled out on the
  way: transport messages with SYNC off (a VST3 host can't send them; FA and FB would start the
  909's own sequencer at once in INT), host resets at a wrap (control changes never reach the
  firmware; 16 channels' pitch bends would hold a loop's first notes back 15 ms), block sizes
  (random 1-16 and 1-1024 samples: the same notes), sleep (sparse loops, the board asleep between
  hits: every hit at its jack within 5 ms), and 0.2.11's voice workers (no timeout: the block waits
  for them). Check: `tr909plugintest --pianoroll` (in the full run), two passes of a 4-bar loop at
  140 and 128 BPM, 48 and 44.1 kHz, fixed and random blocks, each of which lost the downbeat's BD at
  the wrap before; every note now plays within 7.4 ms (the step's own bytes).

- 2026-11-29, CPU: the Newton island (multilevel Newton with latency, Rabbat et al. 1979; SPICE's
  device bypass, built on linear mode's machinery: `Circuit::islandStep`), kept after the A/B
  (Lemus AB 399-405: no difference heard). In a substep (a flip's sixteenths and quarters, the
  steps after an edge, and an edge's own backward-Euler steps in circuits of 20 ports or more),
  Newton runs on the active devices' ports alone: those whose linearisation erred by over 10 µV at
  the ports in the last substep (the comparator's input stage and output, the inverter's MOSFETs
  in their swing, Q45 after a snare hit: 3-4 ports of 12-15 on average). The others keep their
  slopes from substep to substep, their currents linearised where each substep starts; M = I - F G
  over them, its inverse and M^-1 F are kept and changed by rank-k steps (Woodbury) as devices come
  and go. Every device is then evaluated at the island's ports and the linear ones' errors
  corrected to first order through the island's Jacobian, the step taken when that correction is
  under 10 µV, otherwise done again with the culprits active. `TR909_ISLAND=0` gives the solver as
  before. Instructions (which other work doesn't move): a flip's sample 290k to 239k on the
  snare's VCOs (-18 %), 317k to 212k on the BD's (-33 %), 354k to 210k on the toms' (-41 %); a low
  tom's rising edge 20.0 to 16.7 M over its partitions; the busy kit 9789 to 9012 Mins/s (-7.9 %;
  cycles 1867 to 1723 M a second, its worst 512-sample block 73 to 69 %), every voice 11474 to
  10123 (-11.8 %; worst block 96 to 89 %); the deadline test at 128 samples average 16.1 to 13.8 M,
  p99.9 42.5 to 36.9 M, the largest block (the chords' edges) 58.6 to 52.0 M; at 1024 samples
  p99.9 291.5 to 246.1 M, the largest 296.3 to 268.7 M. Paced (three runs each, an Apple M5 Max
  under other work): at 1024 samples average 25-26 %, p99.9 58-60 %, worst 60-61 % (66-67 %
  before), none over; at 128 samples average 27-29 %, p99.9 78-81 %, worst 113 % in 2-3 of 25,200
  blocks, knob blocks of 5-14 M instructions (the machine's stalls, not the work: the chords' edges,
  the largest by instructions, measured 100-104 %; a third run, under a load spike, 132 %). The
  sound: the VCOs' pitch against ngspice (the SPICE suite) within 9.4-11.9 ppm of before, mean
  +2 ppm further, where moving Newton's own tolerance by 1 % (9.9 µV) moves it 10.9 ppm and
  halving it 33 ppm, so the 10 ppm bar is that measure's own noise for any change of the solver's
  path; against the golden renders before it envelopes within 0.06 dB, spectra within 0.53 dB (the
  clap at 44.1 kHz, its comparators' teeth; the rest 0.18 dB or less), waveforms -63 dB re peak on
  a factory pattern. At 100 µV 0.4-0.5 % more was saved for 12.5-14.5 ppm; without the correction
  (latency proper) about 2.5 % more, 30 ppm at 100 µV, and at 10 µV the snare at TUNE 0 slipped
  3240 ppm, as Newton at 20 µV does. New golden renders `build/tr909-golden-island`;
  `tr909corners` 0 failing (fewer retried samples), `tr909plugintest` 0 failed (sleep and wake
  among them), `lemustest_instrument` passed, the service checks 62 of 75 as before. The forms
  that didn't pay are in Tried and dropped.

- 2026-11-29, CPU (the knobs' blocks, bit for bit): BD PITCH no longer reads and parses the BD's
  netlist at each move. Each voice keeps its partitions parsed from its first load, and a load
  with other parameters sets the values of the resistors and capacitors whose value field is a
  parameter (C14, R27) as the parser would (written as text and read back), parsing again only
  where a changed parameter is used anywhere else (`Netlist::reparam`). The BD's circuits are
  still built afresh at each move, their state carried over, as before. Rebuilding the BD for a
  move: 8.9 M instructions down to 1.0 M (a drag over a ringing kick, the output identical to the
  bit); the deadline test's BD Pitch block 58.2 to 50.2 M. And the step sizes' systems a knob's
  move throws away (an edge's quarters and sixteenths) are built again once that voice's knobs
  stop, a few a block (`Circuit::prebuild`, `VoiceBoard::spare`: one per 64 samples of the
  host's block), rather than in the next trigger edge's block; the same matrices either way (a
  sweep, a hold and hits on each knob: output identical with none, 2 or 8 a block). Over the
  deadline test (unpaced, by instructions): p99 35.7 to 35.1 M, p99.9 43.3 to 42.5 M, the largest
  block 58.6 M as before (the chords' edges); an LT edge right after its knob stopped 49.1 to
  47.7 M. `tr909bench check` against `build/tr909-golden-spike`: all 69 identical;
  `tr909plugintest` 0 failed, `tr909corners` 0 failing, `lemustest_instrument` passed. Paced (the
  harness as of 8c4f781, two runs each, an Apple M5 Max under other work): at 128 samples average
  29-30 %, p99.9 78-80 %, worst 110 % (the chords' edges, 2-3 of 25,200 blocks over), knobs'
  worst SD Snappy 99-101 % (a note's edge as it turns); at 1024 samples worst 66 %, none over.

- 2026-11-29, CPU (the worst blocks, after one thread put the busy kit's worst block past the ship
  gate): measured where they come from, in instructions per block (the clock moves 10-30 % with
  other work, the instructions don't). Tools: `TR909_BLOCKLOG=FILE` on any run through the
  processor (`tr909bench`, `lemusdeadline_instrument`) writes each block's instructions by job (the
  toms, SD, BD, HH, the cymbals, HC, RS, the jack board, the rest), the voices with an edge and
  those awake, and the circuits rebuilt, step-size systems built and linearisations tried;
  `tr909replay`'s `STEPCOST` (each step's instructions), `EDGEREPEAT` (a partition's steps after
  a chosen trigger edge, repeated from the state before it) and `EDGEFLAGS` (which of the edge's
  aids to make). What sets the worst blocks:
  - A trigger's edge, on top of what rings. A tom's rising edge costs about 21 M instructions over
    its first 150 board samples (1.6 ms): the trigger partition (84 nodes, 24 ports) 11 M, of which
    the jump sample alone, in sixteenths, 3.9 M, the next nine in quarters 5 M; the three VCOs
    7.9 M; the VCA 1.3 M. About 40 % of a 128-sample block, as much as three toms ringing for one.
    The bass drum's edge 12 M (its trigger partition 8.9 M), the snare's 11.6 M, the clap's 3.3 M;
    the falling edge 2 ms later a fifth of that. The edge's aids (the jump, the substeps, the
    backward-Euler quarters) are 15-35 % of a trigger partition's edge; the rest is Newton through
    the transient (5-6 iterations a sixteenth, an LU of up to 24 ports each).
  - The voices' own steady cost when several ring: the bass drum, snare and three toms together
    about 45 M a 128-sample block (85 %) with no edge, their twelve comparator VCOs' flips (each
    about 0.4 M). At 1024 samples these passages are the worst block (296 M, about 70 %).
  - Knobs: a voice's partitions all take its controls, so a knob rebuilds every partition of its
    voice each block it turns (6-10), and the next edge builds their substeps' systems again (the
    low tom's trigger partition +4 M). BD PITCH reads the BD's netlist again at each move (9.6 M a
    block while it is dragged). The deadline test's "knobs' worst" are notes' edges during a sweep.
  Bit for bit: Newton's LU decomposition unrolled up to 24 active ports (it was up to 16): the
  trigger partitions' edges 5-6 % fewer instructions; the busy kit 9779 to 9778 Mins/s,
  `everything` 11475 to 11460, at 48 kHz. `tr909bench check` against `build/tr909-golden-spike`
  (written first): all 68 identical; `tr909plugintest` 0 failed, `tr909corners` 0 failing,
  `lemustest_instrument` passed. By instructions, which other work doesn't move: the deadline
  test's largest 128-sample block 59.2 to 58.6 M, p99.9 43.4 to 43.3 M, the average 16.8 M both;
  at 1024 samples the largest block 296 M (in the chords). The deadline test paced (two runs each,
  the harness as of a796723: before it the first two seconds of the timed part ran slow and set
  the worst block, 118 % at 128), now: at 128 samples average 33 %, p99.9 83-85 %, worst 107-113 %
  (a chord's edges), 1-2 of 13,200 blocks over; knobs' worst Crash Tune 100-105 % (a note's edge
  during its sweep), Ride Tune 91-92 %; at 1024 samples average 31 %, worst 67-70 %, none over.
  The options measured (edges without their jump and substeps, a knob rebuilding only its
  partitions) are plan item 1's decisions; rendering ahead and the rest are in Tried and dropped. What is
  left: the trigger partitions' Newton through an edge, and the VCOs' flips (plan item 1).

- 2026-11-29, UX (a rule for every Lemus plugin): the knobs read their printed 0-10 to two decimals (a tenth was
  too coarse to set by). Typed text already set the rotation it reads as; `tr909plugintest` now
  checks "5.00" -> 0.5 -> "5.00".
- 2026-11-28: one thread. The voices' jobs run one after another on the host's audio thread; the
  worker pool (`core/parallel.h`, two threads in the host's audio workgroup) is gone, with
  `TR909_WORKERS`, `TR909_JOBORDER_FIXED` and voicerun's `--threads`. The rule for every Lemus
  machine: threads of a plugin's own, outside the host's audio workgroup, miss their deadlines
  (the MS-20 crackled in Logic). Bit for bit the same (`tr909bench check` against
  `build/tr909-golden-1t-pre`, written with the workers: all 68 identical). `tr909bench time`,
  Apple M5 Max, 48 kHz, before (two workers) and after; CPU % was the rendering thread's alone
  before, the cycles the whole process's:

  | workload | CPU % | Mcyc/s | worst % |
  |---|---|---|---|
  | kit | 19.7 -> 43.3 | 2018 -> 1848 | 41.0 -> 73.8 |
  | everything | 34.7 -> 52.9 | 2423 -> 2268 | 59.4 -> 95.0 |
  | long-decays | 25.6 -> 31.7 | 1393 -> 1341 | 61.7 -> 94.2 |
  | automation | 19.7 -> 47.6 | 2067 -> 2020 | 38.6 -> 83.8 |
  | sd | 16.5 -> 15.9 | 700 -> 679 | 25.2 -> 24.5 |
  | idle | 2.1 -> 2.2 | 96 -> 95 | 13.1 -> 13.1 |

  At 44.1 kHz the kit 1900 -> 1752 Mcyc/s, worst 34.4 -> 72.6 %; every voice 2288 -> 2159, worst
  60.1 -> 89.0 %. 7-8 % fewer cycles on the busy workloads (no waking or waiting on workers), the
  same on one voice (the old code with `TR909_WORKERS=0` measured the same as now), and the worst
  block about twice as long: every job in it rather than the heaviest. The busy kit's worst block
  is now past the ship gate's 60 % (Budget). `tr909plugintest` 116 checks passed, `tr909corners`
  0 failing, `lemustest_tr909` and `lemustest_instrument` passed.

- 2026-11-27, fix (forum t/67, still late in 0.2.11 with Logic's Plug-in Latency Compensation on):
  the host's system exclusive at Play held the start back. Logic and GarageBand send an
  instrument a master fine tuning (F0 7F 00 04 03 00 40 F7) and a MIDI tuning dump (F0 7E 7F 08
  01 "Logic Tuning", 408 bytes) in the first block of every Play; the host's MIDI goes into the
  firmware at MIDI's 0.32 ms a byte, so the start and the first clocks, sent after it, reached the
  CPU about 130 ms late (the firmware's echoed FA came 127.7 ms after the grid in GarageBand), then
  the clocks in a burst: the first steps late, then a catch-up, the same time at any tempo. Seen in
  GarageBand 10.4.14 with a sync log (no Logic here): GarageBand sends the SysEx in its pre-roll,
  343 samples before the top. With a latent plugin after the 909 (AUNewPitch, 93 ms) GarageBand
  also gives the first block after Play a stale position far ahead (ppq 15-44) and the right one
  from the next block; the continue, stop and start that makes (4 ms apart) then queued behind the
  SysEx, reached the CPU back to back, and the 909 played nothing for two starts. System exclusive
  other than Roland's (the bank dump) now stays out of the firmware, which ignores it. Reproduced
  first (`tr909plugintest --load`, "sync sysex": the first step silent), then fixed. In GarageBand,
  factory pattern 1's first hit was 1.07 16ths after the grid before, 0.04 after (the firmware's
  own 3 ms); with AUNewPitch after it, five starts in five in time, the two with a stale first
  block too. Left: that stale block's continue can play one stray hit about 1 ms before step 1.

- 2026-11-27, fix (forum t/67, Logic's Bounce in Place with Plug-in Latency Compensation on): a
  start from the top no longer comes a 16th late when the host runs the track ahead. A host that
  compensates the 909's latency, and that of any plugin after it on the track, runs the track that
  far ahead of its timeline (Logic shifts such tracks forward; a JUCE forum log shows a plugin on
  a track with a 3809-sample instrument told sample 3809 at the top), so the first block of a start
  from the top is already past it. More than a clock past (21 ms at 120 BPM) a start waited for
  the next 16th: the whole pattern a 16th late in pattern play, or from where it last stopped
  (pattern play ignores the song position). planStart now starts on the 16th the playhead is in
  unless it is in that 16th's last clock (kStartLate, 5 clocks), late by that much, with the clocks
  since sent at once: the firmware counts them as they come and the next step is on the grid.
  Reproduced first (`tr909plugintest --load`, "sync ahead"): 25, 60 and 100 ms ahead at 512 and
  4096 samples were a 16th late (+125-127 ms) or lost the first step; now each plays its first
  step that late and the rest in time. The 909's own 3.2 ms was in time before and after. Not
  fixed, seen on the way: Logic sometimes gives a start's first blocks a wrong position far ahead
  (JUCE forum "Strange playhead timestamps in Logic Pro", buffers of 256 or less); at 64 samples a
  block of that, then the right position, spoils the first bar (the start, a stop and a start
  4 ms apart each).
- 2026-11-27, fix (forum t/67, GitHub #4): a session reopens the 909 as it was saved, and follows
  the host from its first block. Three bugs, each reproduced first (`tr909plugintest --load`):
  - A session load booted the CPU from the battery RAM, so the mode, the pattern or track, the
    sync mode and the panel's MIDI channels (the CPU's own RAM) came back as at power-on: track
    play, track 1, INT, channel 10. The session now holds the whole board (`Machine::saveState`:
    the RAM, the CPU with its registers, timers and internal RAM, the DAC, trigger and display
    latches; `upd7810_device::save_state`, also in `tools/port_upd7810.py`), as the 303, 808 and
    101 did on 2026-11-18. It keeps the firmware's tempo as saved too (the tempo heard, rather
    than the knob's BPM). A session saved while the host played reopens stopped when the host
    is; one saved running on INT plays on, as the 101's arpeggio does. Sessions of 0.2.9 and
    before (RAM only) still boot; older versions read the new ones (the RAM, then a boot).
  - With SYNC on, the sync mode was stepped back to MIDI by runSync's key macro, which runs only
    while the host processes the track. Logic doesn't while stopped, so a bounce made right
    after a project opened ran it during the bounce: every step a 16th late (two with
    4096-sample blocks), looking like a slow first step. warmStart now runs the macro in its own
    warm run, and runSync counts the 909 in sync only once a macro is over.
  - A stop went out with no start before it (Play and Stop inside the 16th the start waits for,
    or a host stopping before the first one), and every later start then played one step and
    stopped. A stop now goes out only after a start.
  plugintest: the panel's mode, pattern, track and channel round-trip; RAM-only sessions boot;
  a load then play at once at 512 and 4096 samples is in time; Play/Stop before the first step;
  a session saved playing.
- 2026-11-24, UX: CIRCUIT is three ages, EARLY (SN 360100-371499), MIDDLE (371500-381499) and LATE
  (426700 up, the measured unit), each with every part as it then was, after an A/B of the serial
  ranges (private/tr909/reference/scenes/circuits; the BD tells all three apart by ear). The six
  serial rows go; the serials between stay in the model and a session saved with one plays on as
  it was until an age is picked. plugintest --state writes a unit's state for A/B scenes; a check
  clicks the rows. Each row says what you hear against the others, voice by voice (the kick's
  attack and TUNE range, hats and cymbals, the rim shot's high ring, the toms' attack, measured
  on the A/B set: private/tr909/reference/scenes/ages); the parts are in the hover text.
- 2026-11-24, UX: the PARTS row marks both values: a tick at the printed part, a caret at the measured
  unit's; the card's caption is their legend. The same on the 808 and the 303.
- 2026-11-24, UX: BD PITCH leaves the bar for SERVICE, as PARTS under TM: the row "C14 R27  BD pitch"
  (dot, value in Hz, a tick at the printed parts), dragged across, double-click back to the measured
  unit, the wheel; under the mouse C14 and R27 are ringed and named on the board and the scope's
  caption says what they do. The bar is SYNC, REAR, SERVICE and `?` again, with a dot on SERVICE
  when TM or a part is off the unit's own (as the 303's). CIRCUIT's rows are 36 px to make room.
  The same on the 808 (VR6) and the 303 (VR3). Wording: "the measured unit" in what users see.
- 2026-11-23, feature (a user's report): BD PITCH on the bar, the pitch the kick settles on, from
  the calibrated unit's 49.35 Hz to the printed C14/R27's 54.19 Hz, which a long-time 909 owner
  picked blind as their unit's at full TUNE (`circuit/bd.md`, "Calibration"). The default is the
  calibrated unit. `VoiceBoard::setCalibration` now builds again only the voices whose parts moved
  (not the hi-hat's, crash's or ride's), carrying their state over; the bar's slider is the host's
  (`host/PanelFrame.h` `drawBarSlider`, the 303's CUT OFF MAX's).
- 2026-11-20, fix (forum t/40): with SYNC on and the host looping, the 909 stopped at the loop's
  end and stayed silent (Cubase, Bitwig and others). The plugin sent the host's 24 ppqn clocks
  after the last one it had sent, so when the playhead went back it sent none until it passed
  the old place again: never, in a loop. A click back on the timeline while playing did the
  same; a click forward sent every clock between at once; a start off a 16th or from a pre-roll
  (a negative position) put the 909 out of phase with the host by up to a 16th (a pre-roll of a
  beat started it a beat early). Now a jump of the playhead is a stop and a start at the new
  place, as a sequencer's MIDI clock out sends it, and a start is on a 16th: FA at the top,
  otherwise F2 and FB (pattern play ignores F2 and continues), the clock from there. The
  firmware mixes a start and a stop that come within a panel scan of each other (`firmware.md`,
  "Sync"), so they are kept 4 ms apart: a loop's end, when the host tells its loop points, is
  stopped 4 ms before it and the 909 starts again on the wrap, in time; a jump not seen coming
  (a click, a host that tells no loop points) starts 4 ms late, and without the points a wrap
  inside a block is seen at the next block. `tr909plugintest` (`--hostloop` alone): pattern 1
  in a one-bar loop, each pass against the first by envelope, after a click back and after a
  beat of pre-roll, with the loop points told, not told, and with blocks split at the loop as
  Cubase does; 105 of 105 at 87-199 BPM, all failing before.
- 2026-11-16, fix: a circuit step that failed in quarters, sixteenths and 64ths (even with the
  comparators softened) was accepted as it stood, half advanced, and counted in
  `Circuit::Stats::failures`, which nothing outside the tools read. A new check, `tr909corners`
  (`tools/corners`), renders the controls' extremes through the plugin's processor (each voice with
  every knob at both ends, velocities 1 and 127, rolls at 30 and 6 ms, flams at the shortest and
  longest intervals, the kit with every knob at either end, swept, jumping, on the earliest board
  and in voice mode; 84 cases at 44.1, 48 and 88.2 kHz) and fails on any unconverged step, on
  broadband noise from the BD, the toms or the rim shot (median spectral flatness over 0.2), or on
  output that isn't finite or past 4.0. The board's solver statistics reach it per partition
  (`VoiceBoard::solverStats`, `TR909Processor::solverStats`). On the old solver it fails 96 of
  252 cases: 339, 97 and 169 failed steps at the three rates, all in the toms' VCOs (`lt/mt/ht:vco1-3`,
  at a retrigger: rolls, flams, a hit while one rings, and in the warm-up before the first block)
  and the clap's envelope (`hc:env`, at its sawtooth's restarts, most at TM 10); never noise. The
  bench's own workloads had four, all at 44.1 kHz: the clap at its default knobs, alone (`hc`), in
  the busy kit (`kit`) and in `automation`, and HT with TUNE and DECAY at 10 (`ht-up`).
  Newton went round a cycle on a comparator's input stage, stepping from one side of its tanh's
  knee to the other and back, at every step size. The effect: one VCO flip or clap tooth slightly
  mistimed, a transient 30-60 dB under the hit (-32 dB re the busy kit over 5 ms at every knob 10,
  44.1 kHz), no click and no noise; then the VCO's phase runs on from there.
  Now a failed sample is done again from where it started (`Circuit::retry`): in 64ths, Newton
  damped (a step that doesn't lower the residual halves the next one), a fresh factorisation each
  iteration, 400 iterations; a 64th that still fails splits into 256ths and 1024ths before the comparators are
  softened (6 of the 436 retried at the corners need that). `tr909corners`: 0 failing, 159, 100
  and 177 samples retried at 44.1, 48 and 88.2 kHz out of 266, 289 and 266 million steps (30 s),
  each retry 70-820 Newton iterations; with the solver crippled (2 iterations, no substeps, no retry)
  all 84 cases fail at 48 kHz. Converged samples are computed as before, to the bit: `tr909bench check`
  against `build/tr909-golden-pre` identical in 64 of 68 workloads, and the 4 that move (`kit`,
  `hc`, `automation`, `ht-up`, 44.1 kHz) each hold one retried sample (envelope within 0.03 dB,
  spectrum 0.05 dB); `TR909_NORETRY=1` (the old behaviour, for tools) gives all 68 identical. The
  SPICE suite: 78 of 82 cases' outputs identical; the four LT cases each had one failed step at
  the trigger (20 ms), now converged and a little closer to ngspice (max 0.13 -> 0.12 %, rms
  0.040 -> 0.037 % on `lt_10`; `lt_21_tune1_decay0` max 0.12 -> 0.14 %, rms 0.012 -> 0.010 %).
  Instructions +0.2-0.35 % (`tr909bench time`, `TR909_WORKERS=0`: the kit 9170 -> 9201 Mins/s at
  44.1 kHz). New golden `build/tr909-golden-solver`. `tr909plugintest` 0 failed, the service
  checks 62 of 75 as before. Inventory: the netlist solver is the only iterative solve in the
  voices (Newton in `Circuit::newtonT`; linear mode falls back to it, never accepts a step it
  couldn't take); the cymbals' clocks are timed with it at 100 MHz when prepared (no failures at
  any TUNE point, on either board), and `solveDc`'s failures (the free-running VCOs) are expected
  and warmed through. The firmware, the noise generator, the hi-hat's and cymbals' counters and
  the oversamplers have no iterations.
- 2026-11-03: the TEMPO readout (the knob's tooltip, the bar, the parameter's text) is what the
  firmware runs at. The firmware follows the knob with a dead band (13FC: 128 at power-on, then a
  count short of the knob whenever it is two counts away), which the readout left out: the
  default showed 120.6 BPM but ran at 121.7 (122 on the display). The parameter's text is now the
  BPM after a load with the knob there; the bar and the tooltip read the firmware's own value
  (VV:30), so a knob turned later, a step either side, and a recalled tempo memory show right; in
  MIDI and DIN sync the bar shows no tempo. A warm start now boots with the pots where the knobs
  are, so a session load runs at the same tempo whatever the knob was before. The default now runs
  at 120.6 BPM, 121 on the display (`tr909plugintest`, "tempo"). Also: song position into a track
  counts each measure at its own length, and pattern play ignores it (`tests.py`, "song position:
  measure lengths, pattern play"; `docs/firmware.md` corrected).
- 2026-11-02: the bar's MEMORY pill is gone (decided 2026-11-02: no memory clear or factory reload on
  any machine unless the unit has a control for it). A new instance holds the factory patterns (with
  the v1.0 ROM), and the host's State: Reset, on every machine, makes the 909 a new instance.
  The bar: SYNC, REAR, SERVICE, `?`.

- 2026-11-02: SERVICE's FACTORY TRIM pill is gone: it put TM back to its default, as a double-click on
  the trimmer does, and its name read as the notes' 2 Vp-p adjustment, which it isn't. TM's default
  stays the calibrated unit's 0.30 (the clap +0.3 dB against the other voices, against AR's; the
  notes' 0.255 leaves it 6.1 dB under, `docs/circuit/rshc.md` 9.3). The voice-mode prompt now also
  says what the other missing ROMs take away (the host lists every missing image's losses), and the
  program ROM's list adds sync, MIDI out and the factory patterns.

- 2026-11-02: Windows. The plugin builds with MSVC and with clang-cl (`.github/workflows/windows-machine.yml`,
  run by hand), the host test passes (the ROM checks are skipped on the runner), and the zip is
  made as a release's. Two fixes on the way: the netlists' names reach the header step with commas
  (the Visual Studio generator kept the backslash of `\;`), and `NOMINMAX` before `windows.h`;
  tr909bench measures on Windows too. On the runner (two virtual cores, so no worker threads; voice
  mode) the busy kit costs 2.72 G cycles a second at 48 kHz with clang-cl and 3.21 G with MSVC
  (2.31-2.41 G on the Mac), and doesn't keep up there; a real PC is still to be tried. Built for
  x86_64 and run under Rosetta, the sound matches the ARM build (envelopes within 0.29 dB, spectra
  0.19 dB over the bench's workloads); one plugintest check fails there: a SERVICE probe on the
  clap's `hc.env1` moves its envelope 1.63 dB in a 5 ms frame (0.08 on ARM, 0.5 allowed).
- 2026-11-02: the service checks, `tools/service/check.py`: 62 of 75 pass (README, "Status").
  The snare's "spike" (p.9's first swing positive, not negative) is the snappy's high-passed noise
  bursting as Q43 lets go of Q47 at the trigger's end; with SNAPPY at 0 it's gone. The AudioRealism
  unit has the same burst: over its 144 snare clips, model against clip at the same knobs and code
  (the burst's 4 kHz high-pass RMS in the 0.6 ms before the main swing, re the hit's peak), -0.3 dB
  median at SNAPPY 0.75-1 (IQR -2.3 to +2.1), -2.5 to -2.7 dB at SNAPPY 0-0.5. p.9's traces leave it
  out; the model is left as it is. The low-SNAPPY shortfall is a new gap (below).

- 2026-11-02: artwork places, as the 303's: a file per place in `artwork/tr909/` (`maker`, `model`,
  `name`, and `rear_maker` for the rear panel's Roland logo, its own place), drawn as it looks; the
  older `tr909.svg` pack fills the places without a file (the rear takes its `roland`, as before).
  The blank pack is no longer written, and an untouched copy is taken out. The host test checks the
  places against the panel's logo boxes.

- 2026-11-02: SERVICE's copper generated, as the 303's: a land at every pad of `docs/boards.json`
  and tracks from each pad to its nearest neighbours of other parts (a spanning forest, 0/45/90
  degrees), drawn faintly through the boards (`makeCopper`; `docs/boards.md`). The copper traced from
  the service notes' foil views is out of the artwork pack, which now holds the three panel marks
  alone (43.5 kB rather than 1.77 MB). plugintest and the host test pass.

- 2026-11-02: a new instance, a session load and MEMORY start warm, as a 909 that has been on a
  while (decided 2026-11-02): the board at its operating points, the CPU from RESET run through its 0.6 s boot at
  once with its latch writes dropped (`TR909Processor::warmStart`, 1 s of the firmware in about
  7 ms; the boot's one pulse on the HH, crash and ride trigger lines unheard), so a hit 20 ms after
  loading comes out at its full level (+0.3 dB re one 40 s after a power-on, the BD VCO's phase) and
  the board sleeps 4 s after loading rather than about a minute. Only the rear's POWER switch going
  on runs the power-on (`VoiceBoard::powerOn`: the boot, the 2 s master mute, the thumps at the
  MULTI OUTs). A session loaded while switched off loads on and warm. plugintest: the warm start,
  and the power-on's checks now after POWER off and on.

- 2026-11-01: two worker threads rather than up to six (bit for bit the same): the toms' and the
  snare's jobs decide the block and the rest fit beside them, so the other threads only cost
  cycles (waking, the caller waiting on them, colder or slower cores). `tr909bench` at 48 kHz, six
  against two: the busy kit 2.80 against 2.41 G cycles a second (-14 %), every voice 3.29 / 3.07,
  automation 2.93 / 2.59; the worst block the same (54-55 %, every voice 96-98 %).
  `TR909_WORKERS` sets the count for the tools.

- 2026-10-26: the netlists' doubts checked on the board's copper (SN p.10, now read part by part):
  the clap's R221 and R222 wired as NAVA has them (the schematic's junction dot is its slip), the
  BD's R8 to the supply strip, the rim shot's IC50b wired as drawn (`circuit/rshc.md`,
  `circuit/bd.md`). No netlist changed.

- 2026-10-24: SERVICE: the top panel off, as the 303's: the voicing and switch boards' component
  sides with every part where the service notes' drawings put them (p.9, p.10, p.12 read off into
  `docs/boards.json`, placed on the panel's knobs and the rear's jacks, 1227 parts checked against
  the netlists; `docs/boards.md`), the knobs and keys on them working, the copper faint through from
  the artwork pack. The serial number puts SN p.7's production changes
  on the board (`core/revisions.h`; each heard on its voice and no other, plugintest), TM is a
  parameter with the notes' procedure, and a two-channel scope probes any pin of any part the
  netlists draw (a probe reloads its partition with the node as an output: the snare unchanged, the
  clap's envelope within 0.16 dB, its comparators a fraction of a sample apart once).

- 2026-10-23: a second CPU pass, small: the uPD7810's timers step straight to their next match
  (bit for bit; the emulator 22 % less, about 0.3 % of the busy kit), the noise generator's
  sub-samples in one pass (within -100 dB). Measured directly rather than from the profiler, which
  over-counts the emulator (10.8 %, really 1.5 %) and the output decimators (3.8 %, really under
  1 %): what is left is the solver itself. The worker jobs already go heaviest first. `tr909bench`
  starts past the power-on and counts instructions.

- 2026-10-22: dielectric absorption and leakage in the netlist format (`da=`, `leak=`; Dow's model as
  R and C elements, matching ngspice as before). The tantalum capacitors (toms, BD) at 2 %: the toms'
  far tails 0.01-0.03 octave longer, the BD's t-40 and tail a little closer, t-20 unchanged, about
  1 % more CPU on the toms. Tried and not it: absorption for the BD at DECAY 0 (no change at 2-10 %),
  the 4011UB's input clamp for the cymbals' clocks (under 1.5 %, the ratio to the hi-hat's clock
  unchanged). The BD's harmonics stay level-free through the decay in both, which doesn't locate them.

- 2026-10-22: the rear's POWER switch works: off, no sound or MIDI, the panel dark, the CPU and the
  board stopped (no CPU), the memory kept; on, a power-on as a new instance's. Not saved: a session
  loads switched on.

- 2026-10-22: power-on. A new instance, a session load and MEMORY are the 909 switched on
  (`VoiceBoard::powerOn`): the latches cleared, the noise generator's start, and the master outputs
  muted while C143 charges, from mix.cir's own network (its `pon` stepped from -15 to +15 V). A BD hit
  at 1.0 / 1.5 / 1.8 / 2.0 / 2.5 s comes out -49 / -24 / -3.2 / -0.9 / -0.1 dB (SN: -9 dB at 1.8 s, -2 dB
  at 2.0 s: the netlist's mute lets go a little early); the DC restorer then holds the outputs'
  negative half-waves for up to half a minute, and the board sleeps about a minute after power-on.
  The firmware's power-up trigger (HH, crash, ride) is heard only at the MULTI OUTs, as on the unit,
  and the hi-hat's, crash's and ride's analog stages start from 0 V: their jacks thump (about
  −12 dBFS, settled by 2.5 s). The other voices measure the same from 0 V (`circuit/power.md` §5).

- 2026-10-22: MULTI OUT. REAR (the bar) shows the rear panel (panel.json's rear_panel); a click
  plugs a cable into a MULTI OUT jack: its voice leaves the mix (mix.cir's switching contacts,
  `VoiceBoard::setPlugged`) for that output, the jack loaded by the cable. No cable: in the mix,
  the output silent, whatever the host turns on. The jacks reach hosts at last: the plugin's shell
  (host/LemusProcessor) declared one output; it now declares the machine's (`MachineInfo::outputs`),
  mono or stereo. Tested: a cable in BD, the mix has no BD left (−41 dB, its floor), the SD the
  same; the cables saved with the session.

- 2026-10-22: MIDI out. The plugin sends the firmware's MIDI OUT (the EXT INST notes and the merge
  of what comes in), each message at its own sample (`lemus_plugin(... MIDI_OUT)`, a new option of
  the shared CMakeLists). Tested: notes in on channel 3 come out 2.1 ms later; the factory
  pattern sends nothing (the internal voices never go out).

- 2026-10-22: accuracy. scherer.de's `909.rar` fetched (324 MB, every voice of a third unit,
  catalogued in `private/.../scherer_909_2009/README.md`). The snare's noise was 1.4-3.6 dB dark
  over 10-16 kHz from the board's rate, not the circuit: its filter (IC40a) and the clap's (IC26b)
  run at twice the rate (`.part ... over=2`, on the noise generator's half-samples), within 0.6 dB
  of four times; three units agree with the faster render (`circuit/sd.md` §11, §15). Every voice's
  partitions checked against its whole netlist (`docs/model.md`, "Rates"): within 0.3 dB of
  envelope but for the toms' and ride's, which differ by their VCOs' phase drift and frame levels
  only. The third unit: BD harmonics and the clap's fourth tooth are spread between units, the rim
  shot's output stage IC50a's as on the other four.

- 2026-10-22: the CPU pass, 17 % off the busy kit (`tr909bench` at 48 kHz 3451 to 2852 M cycles a
  second, 44.1 kHz 3232 to 2657; every voice 3776 to 3483; golden renders `build/tr909-golden-k2`).
  Bit for bit the same: the linear steps' products with K and M in one pass down shared columns,
  the states and inputs read where they are kept, the windows checked two ports at a time, a fast
  path for a linear step; relinearisation compiled for each device's port count, its update of K,
  M and Zf (now by columns) as T first and then multiply-adds down the columns; Newton's LU rows
  two at a time and its ports grouped by how they are limited; a block that doesn't sleep on its
  own skips the quiet checks. Not bit for bit: the rule sending a small circuit that relinearises
  most steps to Newton is gone (1.6 %; linear mode's 100 uV against Newton's 10: the clap's teeth
  move, one frame of `everything` 0.17 dB, about the partitions' own difference from the whole
  netlist), and the switch to the stale rows comes at twice the rate (1.1 %, measured). The SPICE
  suite is unchanged (largest change 0.004 % rms). Dropped: the solved devices (`TR909_SOLVED`,
  1.2 %, the sound moved). Tried and dropped: relinearised devices as corrections to fixed
  matrices (12 % slower at these sizes), a predictor and fresh factorisations in a flip's
  substeps, linear mode on a comparator's approach to its flip, a column-major LU for Newton.
  `tr909replay` (with `TR909_RECORD`) measures one partition on recorded inputs.

- 2026-10-17: the port into Lemus: the firmware on the uPD7811 (with fixes to the CPU core: serial
  transmit, interrupt acknowledge, short slices; the cartridge sense, the DIN inputs), every voice a
  netlist checked against ngspice, the sample voices' logic, the jack board, the panel and editor,
  the factory patterns from the v1.0 ROM, voice mode, sleep, the A/B scenes, the solver's MOSFET
  element, its node-shunt fix and its comparator VCOs (pitch within 0.01 % of ngspice); the (S)
  transistors; the calibration to the AudioRealism unit, every voice checked on held-out settings
  and on RR (`docs/model.md`).
