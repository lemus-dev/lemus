# TR-606: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription (`docs/circuit/`) and the
comparisons with the real units (`tools/compare/units.py`) found it, and what is planned. "Real" is
the five free sets of real units below unless it says otherwise; figures are medians per set, per
hit (first comparison, 2026-11-27).

## Known inaccuracies

### Sound

- **The metal voices' low hit.** Every set's cymbal and hats carry some 200-1000 Hz in their first
  10-20 ms: under 1.5 kHz, about 2-3 % of the hit's peak on Alex Ball's cymbal, about 1 % on bonedo's
  closed hats, 4.5 % (plain) to 7 % (accented, 600-800 Hz for 20 ms) on DS-606's; ours 0.5 %. By ear
  DS-606's accented cymbal has "more of a hit" than ours. Not the +15E rail (accuracy round 13, "Tried
  and dropped": the same by ear), nor the internal rate (four times as high: the same). The units
  spread widely here. Waits on data: accented metal hits from a second unit. The cymbal's attack is
  otherwise as Alex Ball's by ear (accuracy round 12).
- **The snare's tail.** From 0.2 s Alex Ball's has a second, slower part (2-14 kHz about 2 dB per
  100 ms, the noise path's shape) 7-15 dB over ours to 1.0 s; his chain's floor is under it, his
  closed hat has none. Not C35's dielectric absorption, the noise trim, D27 (the drain sets its
  current: its saturation current moves C35's voltage, not the tail), Q30's gain, saturation or
  series resistances, R147, C51, C35's value or a spikier noise (2-5 dB). Only Q30's emitter side
  shapes it (R146 220-470 ohms: the tail as his, the snap 2-6 dB weak; printed 100). The TR-808's
  snappy (the same circuit) has the same open gap (its improvements.md, S2). The other sets end or
  are gated by 0.2 s (there Ed Vargo's is 2-3 dB over ours).
- **The snare's snappy against its tone.** Over the first 10 ms Alex Ball's snappy is 2-3 dB stronger
  against the tone than ours (tone/noise 0-50 ms -3.0 dB against +0.4), and his tone 2 dB weaker from
  20 ms; by ear "maybe a little more body" in ours, maybe identical. The units spread 14 dB here:
  DS-606's plain hit (+11.5 dB) is ours with the noise trim at 40-50 mV (its snappy's decay and
  crackle, kurtosis 6-12, match there), not the notes' 130; Ed Vargo's +6.9, vstplanet +3.9, bonedo
  +0.5. Ours stays at the notes' trim.
- **The snare's accent, above AC LEVEL 0.5.** IC10A (a uPC4558C from S/N 159500, the target) can't
  swing under 1.5 V, so the tone stops growing at +2.4 dB over the plain hit while the snappy goes
  on to +11.3 dB at MAX; bonedo's unit: tone +7.2, snappy +13.2 (at a setting not stated). With the
  JRC2904 of the earlier units (down to near ground) the tone reaches +6.5. The recordings' units'
  serial numbers aren't known. Decision: whether the target's IC10 stays the uPC4558C.
- **DS-606's metal tuning.** Its oscillators (338, 404, 558, 683, 1105 Hz read) sit 4-14 % from Alex
  Ball's, which the unit's calibration takes: its cymbal and hats play a different chord (unit spread).
- **The cymbal's top octave.** Against the 6.2-8.5 kHz band, ours has 1-3 dB less at 14-20 kHz than
  Alex Ball's through the whole hit, and 1-1.5 dB more at 4.5-6.2 kHz (power-weighted centroid over
  the first 20 ms 7.79 kHz against 8.12-8.20 on the three cleanest sets). The hats had the same and
  their calibration took it up (accuracy round 14); the cymbal's IC12B capacitors 10 % low (C62,
  C63, C73) lift its 14-20 kHz but overshoot 11-14 kHz by 2-3 dB and raise 2-4.5 kHz, so not those.
  Not the mixer or the output (the snare matches his within 0.7 dB to 20 kHz), the decimation, IC12's
  slew rate or the swing VCAs' charge storage. Most of it is in the first 30 ms (14-20 kHz -2.7 dB,
  -1.5 to 150 ms, -0.4 to -1.1 after), where round 12's test lifted it and was "smear turned up too
  much" by ear: the attack stays. IC12B's capacitors or bandwidth lift every part alike (the tail
  then 2 dB over at 11-14 kHz). Declined by ear for now.
- **Open hat length against TEMPO.** Alex Ball's twelve open hats all fall to -20 dB at 0.63-0.66 s
  and are cut to -30 dB by 0.71 s: ours at TEMPO 0.43 (the A/B scenes render his set there).
  DS-606's ring longer than ours can at any tempo (-20 dB at 0.95 s plain, 1.69 s accented; ours
  0.88 and 1.20 at most): its own spread. Model: about a quarter note at any tempo (0.5 s at 120 BPM)
  from the shut-off's charge per tempo pulse (2.2 us, an estimate: 1.4-3.4 us over the part
  spread, `docs/circuit/hats.md`). Real: 0.6-1.2 s to -20 dB at tempos nobody stated. Waits on
  data: open hats recorded at known tempos.
- **Accent level per voice.** At AC LEVEL MAX the model accents BD +6.1 dB, SD +7.2, LT +6.8, HT +9.5,
  CY +10.7, OH +13.8, CH +11.7 (peak over the plain hit). bonedo's modded unit: BD +7.7, SD +9.8 at
  a setting not stated; DS-606's files are each normalised. Waits on data: accents at a known
  ACCENT setting.
- **TEMPO's law.** VR1 1MC as a two-segment C taper, 15 % of its track at mid rotation (12 o'clock
  152 BPM): a guess. Waits on data: tempos at known knob positions.

### Behaviour and features

- **Not emulated:** TRIGGER OUT (LT and HT, +14 V for 20 ms: a plugin has no such jack), the headphone
  amplifier (IC13), battery sag, the SYNC IN/OUT switch on the rear (the bar's SYNC does its job).
- **PA2** (the status gate's third line, from Q7) is held inactive: its use isn't known
  (`docs/firmware.md`).
- **Earlier revisions** (R226 330k before S/N 148400, IC10 NJM2904D before S/N 159500) are in
  `Calibration` but not offered; add them if users ask.
- **Tracks, D.C./D.S. and the bar functions** do what the owner's manual says (checked 2026-12-03:
  `docs/firmware.md`, `tr606plugintest`'s track checks). In TRACK WRITE, PATTERN GROUP pressed before
  FUNCTION switches the track's pattern group (the firmware acts on its press); FUNCTION first shows
  the D.S. bar.
- SYNC (found in a review, 2026-12-25, old): about 1 jump of the playhead in 100 leaves the steps a clock (21 ms at 120
  BPM) early. Cause not looked for; the clock gap isn't it (none lost in 3000 bursts).

- **SYNC: PATTERN** (2026-12-30; `firmware.md`, "Playing patterns from notes"). A note that comes within about 35 ms of the last key's (a
  strummed chord, live) can start up to 20 ms late, once. Under a held note a pattern of one step can't go over to the next at its end, so that starts
  at once. A step that has begun as a note lets go or another comes is cut off. More than 256 control changes within 29 ms can leave a
  knob at an older one, and so can one sent within 29 ms of SYNC leaving PATTERN. A tempo that jumps up between a note and the end of the pattern before it
  can cost the change its place: that pattern plays another round. With TM2 turned up in the app, patterns run at 389 BPM at most.

### UX

- **SERVICE:** the boards (285 of the drawing's small parts placed where it prints their designators,
  the rest left out: `docs/boards.md`) and the four trimmers. No PARTS rows: every calibrated part is
  inside its tolerance, so the measured unit is simply the default (RULES: a PARTS row is for a
  past-spec unit); no CIRCUIT rows (the target only). T1's
  reach (the CPU clock's coil) isn't given anywhere: taken as 10 % either way; where TM1's factory
  trim falls on its track depends on IC1's thresholds: taken as the middle.
- **REAR:** none on the bar. The rear has no working jack in a plugin (TRIGGER OUT isn't emulated) and
  its SYNC INPUT/OUTPUT switch is the bar's SYNC.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Alex Ball's 606 (not normalised) | `private/tr606/reference/real606/alexball_606` | 12 takes of every voice (LT 11), 12 of both hats at once | none stated; probably unaccented |
| Don Solaris' stock unit ("DS-606") | `.../ds606_donsolaris` | every voice plain and accented, VOLUME medium and max | ACCENT not stated |
| Ed Vargo's kit (1995) | `.../hyperreal_tr606kit` | one hit of every voice, open/closed hats | none |
| Reverb's pack | `.../reverb_audiocom` | 3 of each voice, "Hat Accent", loops | none; tails gated |
| vstplanet (1998) | `.../vstplanet_1998` | one hit of every voice | none; low confidence |
| bonedo.de (modded: individual outs, tom pots) | `.../bonedo_2016` | plain and accented BD, SD, toms, hats | toms modded |
| anderson303's Exfade-modded unit | `.../bpb_cassette606` | 72 clean hits | modded (BD 0.7 s): not a stock reference |

No set states a serial number. Not obtained: ef.'s pack (7 hits of every voice at ACCENT 0, 50 and
100 %: its free download now has a £4.18 minimum, 2026-11-27), Wave Alchemy's 606 Drums (an account
whose password only the user can set).

## Budget

- **CPU:** `tr606bench`'s `busy` at 48 kHz, on one thread (every Lemus machine renders on the host's
  audio thread alone): under 48 % of a core (the last measurement plus about 10 %). Last measured
  36.0 % (2026-12-03, after cpu round 5; 34.0 at 44.1 kHz, `all` 47.5, `sequencer` 30.0); before it
  43.2 % (2026-12-02; 41.1 at 44.1 kHz, `all` 61.2, `sequencer` 34.7). The worst block, paced at
  128 samples (`lemusdeadline_instrument tr606 --block 128 --paced`): 65-66 % of its time, none over
  (2026-12-03, cpu round 5).
- **Check set baseline:** 2026-11-27. tr606plugintest passes; host tests pass; tr606corners passes at
  44.1, 48 and 88.2 kHz (no unconverged step); SPICE suite every netlist within 5 % max, under 0.6 %
  RMS at the board's rates; service checks 7/7.

## Plan, in order

Accuracy rounds first, then the A/B against the recordings, then the CPU and UX rounds (the usual
order). A busy pattern plays in real time on one thread since cpu round 3.

Nothing left that the free recordings settle and the ear hears: the snare's tail is a measured gap
whose one test was the same by ear (round 10's, "Tried and dropped"), the cymbal's top octave and the
metal voices' low hit are declined by ear or wait on data, the rest is unit spread.

Waits on data: the open hat's length at known tempos (tiergrinder's 16 minutes of a dry unit,
`reference/real606/youtube_tiergrinder`, hold only two uninterrupted open-hat tails); TEMPO's law at known knob positions; accents
at known ACCENT settings.

## Tried and dropped

- 2026-12-02, accuracy round 13 (the metal voices' low hit): the +15E rail in the board, R216 (100
  ohms) onto C72 (47 uF) for the netlists' ideal 15 V, drawn by the cymbal's and the hats' sections
  (1 ohm senses), IC12's outputs while they source and its 0.7 mA. IC12's + inputs sit on uncapped
  dividers from it, so a hit's 20-30 mV dip comes out of both voices at unity: 200-1000 Hz at 2-5 ms
  against the band later, CY -24 to -8 dB, OH -46 to -21, CH -40 to -28 (inside the units' spread).
  The same as before by ear on all three; it would have woken the hats on every cymbal hit and the
  cymbal on every hat. The patch is not kept in the repo.
- 2026-12-02, accuracy round 12 (the cymbal's attack): its first 35 ms carry 3-8 dB too much
  1-4.5 kHz against the 7 kHz band (the high path's; -29 dB at 1-2.5 kHz, the units -29 to -39,
  Alex Ball's -34 to -37), the reading behind its spectral flatness being low. A resistor at C62/C63's
  junction, 12k as the hats' R172 in the same place (every sibling high-pass has one, the drawing
  none), with the low band at its printed level (cy.loscale 1) and R181 47k: -32 to -34 dB, the
  band-by-time grid against his 2.06 to 1.43 dB rms. By ear the cymbal as it was is closer to his,
  the test "smear turned up too much". Flatness is the wrong measure here: the gap "a little too
  clean" is closed. C64 doubled (the old candidate) adds 1-2.5 kHz; the squares hold their pitch
  through the attack (within 4 cents), so no supply sag on them.
- 2026-12-02, accuracy (the toms): their resonators' capacitors (C304/C305, C310/C311) given the
  snare's loss (dissipation 0.3 %): tau LT 51.7 to 45.4 ms, HT 35.6 to 31.5, Alex Ball's 46.0/31.1,
  DS-606's 48.7/32.7. The same as before against Alex Ball's by ear; against DS-606's, before was the
  same as his and the test lost bass and body. The toms stay as they are.
- 2026-12-02, accuracy (the snare): its tail by Q30's emission coefficient 1.3 and the noise trim at
  170 mV (the tail 1-4 dB short of Alex Ball's, its texture Gaussian as his): the same as before by
  ear. Alex Ball's snares taken as accented hits (AC LEVEL 0.8, where his pitch, brightness and
  tone/noise numbers all match): the snappy then holds 3-4 dB too loud from 20 to 100 ms, "sloppier"
  by ear; his are plain.
- 2026-11-30, cpu: Newton and the step compiled for 17, 19, 26 and 28 ports (the sections' counts):
  1.6 % fewer cycles (5.5 % fewer instructions), and not bit-exact (the snare -138 dBFS). The
  residual's and the inactive rows' loops down F's columns (contiguous): no faster, not bit-exact.
- 2026-11-30, cpu (plan 3's partitions): IC12A's and IC12B's Sallen-Key high-passes cut from their
  VCAs at the op-amp's input and output: the loop through R174/R203 a sample late moved the cymbal
  and hats 3-6 dB. The toms' resonators cut from their gates at R312/R309 (the gate's output floats
  between hits: 0.25 dB off) or at C301/C307 (the edge drives them hard: worse). The cymbal's VCAs
  sleeping on their own: woken from a stale bias, the attack 26 dB off. The noise generator in
  linear mode (old plan 4): 0.7 % of `busy`, not worth it.

## Declined

## Done

- 2026-12-30, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the 32 stored patterns.** SYNC's list has OFF, HOST,
  PATTERN; the app has it too, OFF and PATTERN. What it does: `README.md`; what the firmware needs of it, measured:
  `docs/firmware.md`, "Playing patterns from notes". The notes and the DAW's clock under them are shared (`host/PatternNotes.h`),
  the hand on the panel is the 606's own (`core/patternplayer.h`). PATTERN is a new parameter, "patterns", not automatable since it
  changes the latency (2.7 -> 29.2 ms); "sync" stays the switch it was. With it off the renders of `tr606plugintest` are the same to
  the bit. The checks every machine with it has are in `tests/patterns.h`. Lesson: the 606 loses keys pressed just after another came
  up, or just after RUN fell, so the player watches the CPU's RAM for both.
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`, `host/DinClock.h`), as
  every machine with it; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  Fixed with it: with SYNC on and the host stopped the unit's own clock reached the CPU, which took it for the host's first at
  about one Play in 300, the whole run then 21 ms early. `tests/follow.cpp`, `lemustest_tr606`.
- 2026-12-10, fix (GitHub #9, a user's report; Chris's go, unreleased): **the panel draws nothing
  at rest** but a lit LED's small moves. Its timer repainted the whole editor 30 times a second:
  CPU on the message thread in every open window. It now repaints an LED (past 1/32 of full, or
  when its glow comes or goes) and the bar on their own, and the whole view only for POWER, the
  ROM, a parameter or SERVICE's trimmers. Lesson: a timer compares what it draws with the last
  tick before it repaints. `lemustest_instrument --idle tr606` (18.9 small repaints a second, 5 %
  of the editor) and tr606plugintest pass.
- 2026-12-07, fix, for the next version (found on ro-mono-303, a user's report of unsteady SYNC
  timing): with SYNC, about every other start played the whole run one sync clock late (25 ms at 100
  BPM). RUN and the first clock rose on the same sample, and the firmware can miss a clock that
  comes with RUN and start on the one after. Reproduced first: 40 starts from the top, the host
  stopped 0.37 ms longer before each: 19 had their first step 27-29 ms after the start, the others
  4-7 ms. And a start between two 16ths began on the next clock, the pattern off the host's 16ths.
  Now the host is a careful DIN master, as ro-mono-303's (`plugin/PluginProcessor.h`, kSyncGap): RUN
  when it starts; the first clock that of the 16th the song is in, at least 1.15 interrupt periods
  (TM-1; ~2.1 ms) after RUN; each of the song's clocks once, at its own time or as soon after as the
  firmware can take it. So a host that starts past a 16th (one that compensates latency runs the
  track ahead of its timeline: Logic, the TR-909's forum t/67) gets step 1 at once and the clocks it
  missed in a burst, the next steps on the grid; in a 16th's last clock the pattern starts on the
  next 16th. A jump off the 16ths drops RUN for 3 periods and starts again; a loop of whole 16ths
  goes on. After: 16 starts all 4-7 ms (the 2.1 ms gap and the firmware's 2.1-3.3); starts 2.7 and
  30 ms past a bar play step 1 5-6 ms after the start and step 3 3.0-3.7 ms after its 16th (the
  reported latency is 2.7). Three checks in `tr606plugintest`; it and the host test pass; golden
  renders identical on all 12 workloads (`build/tr606-golden-12`). Not tried in a DAW.
- 2026-12-03, before the first Windows build (RULES: `long` is 32 bits there): the solver's counters
  (`Circuit::Stats`) and linear mode's run length (`lin.since`) are `int64_t`. At 96 kHz a voice
  left alone in linear mode would have wrapped `since` after about six hours, and leaving linear mode
  would then have restarted from the wrong state. Bit-exact on every workload (golden-12); plugintest,
  host tests and corners pass. README's Status brought up to date.

- 2026-12-03, factory rhythms: a new instance holds the owner's manual's 21 sample rhythms (pp.34-40,
  read off the step charts by dot detection on the 300-dpi scan, every dot matched, some charts
  checked against their notation),
  34 patterns less 19's second chart (two bars), in the 32 places by number with the chains inside
  their blocks of four (17 BOOGIE on II-13, the one place left); the tracks empty
  (`core/factory.cpp`, README). The manual says neither where they go nor that units left the
  factory with them. `tr606plugintest` plays every pattern through the firmware and finds its chart
  step by step, at its scale, to its last step; `tr606seq --factory` starts from them. The RAM's
  scale codes (5, 2, 7, 3) and the step nibbles went into `docs/firmware.md`. The bench's sequencer
  workload starts from a cleared RAM, as its renders always have (a CLEARed pattern keeps its old
  scale and last step until FUNCTION, which moved the firmware's phase at the render's start);
  every render bit-exact against build/tr606-golden-12.
- 2026-12-03, ux round 3: SERVICE. The bar's SERVICE takes the panel off: the sub, main and switch
  boards as the service notes draw them (p.6, component side), registered to the panel by the six
  level pots (11.56 px/mm), every part whose designator the drawing prints where it prints it (read
  off by text recognition, 285 small parts; misreads left out), the ICs, pots, switches, jacks,
  trimmers and the CPU clock's coil placed by hand; values and colour bands from the netlists; the
  boards plain mask (no tracks: real or none, none made up, decided 2026-12-03) and no legend (no photo of a real board
  shows one: the part under the mouse reads in the status line). The knobs stay on their pots and the keys on their switches, played as on the panel, the
  LEDs lit by the firmware; the view zooms and pans. On the right: TRIMMERS, the notes' ADJUSTMENT
  with what each procedure reads (TM1 INT CLOCK 1.8 ms at TP2, `Machine::setIntClock`; TM2 TEMPO
  CLOCK 8 ms at TP3 at FAST, `TempoOsc`'s R12 + TM-2; TM3 NOISE GENERATOR 130 mV at TP, IC10b's gain
  in `noise.cir`, the source scaled at the factory's trim; T1 CPU CLOCK 2.2 us at TP1,
  `Machine::setCpuClock`), each turned on its board or its row. A dot on SERVICE while a trimmer is
  off the factory's trim; the trimmers saved with the session, a session saved before them loading
  at the factory's. PARTS and CIRCUIT cards were built and taken out the same day (decided: every
  calibrated part is inside its tolerance, and no one asks for other revisions). Bit-exact at the
  defaults (golden-12 -600 dB on every workload). The p.8 text's "TM-4" and "TP-4" for the noise are
  the board's TM3 and TP5 (`noise.cir`). `tr606plugintest` checks it (the defaults to the bit; each
  trimmer's reading and what it moves: TM3 the snare's noise +0.8 dB end to end, TM2 120 to 97.9 BPM
  at TM-2 0.8; the session; a drag along a row) and draws it (`--panel OUT.png 1 service
  [zoomZ,X,Y] [offdefault]`).

- 2026-12-03, cpu round 5: plain Newton (a fresh factorisation each iteration after a step's first)
  for every circuit, not only those up to 6 ports (the TR-808's limit): the hats' VCA (9 ports), the
  mixer (8) and the toms (13) took 3.5, 2.5 and more iterations a step on a stale factorisation (the
  hats' VCA 3.48 to 2.94, the mixer 2.46 to 0.96). At 48 kHz `busy` 8040 to 7631 Mins/s, `all` 10552
  to 9881, `sequencer` 6808 to 6530; paced at 128 samples the worst block 68-70 % to 65-66 % of its
  time, 1 in 1000 blocks 51 to 47 %. Every golden render within -111 dBFS of golden-11 (the solver's
  tolerance); same by ear (scenes 597, 598: before against after only). Where the busy pattern's
  stepping goes now: the hats' VCA, high-pass and output 29 %, the cymbal's high band 13 % and low band
  10.5 %, the mixer 13 %, the snare's noise 8 % (`TR606_PROFILE`'s whole-run shares). Those can't be
  cut further: the VCAs' bases are swung by the metal all the time (no linear steps, no sleep), and
  their filters meet them through capacitors and a Sallen-Key loop, not at a held node. Tried and
  dropped: a looser linear-mode tolerance (3e-5 / 1e-4 V: 1.6 / 5 % fewer instructions, renders off by
  -79 / -57 dBFS); a fresh factorisation on a step's first iteration too (fewer iterations, 6-12 % more
  instructions); an inline exp (more instructions than the library's). Corners, plugintest, host tests,
  service checks (7/7) and the SPICE suite (unchanged) pass; golden renders build/tr606-golden-12.

- 2026-12-03, an endless tail (`getTailLengthSeconds`: JUCE's kInfiniteTail; 2.5 s before): the
  sequencer runs inside processBlock, and a host that stops calling a plugin once its tail has passed
  with no notes coming in (Bitwig's "Suspend: Trust plugin", found on ro-mono-303) would never start
  it again. The plugin still sleeps by itself when settled. `tr606plugintest` checks it.

- 2026-12-03, behaviour: tracks, D.C./D.S. and the bar functions checked against the manual, on the
  CPU board alone (the real firmware through our switch matrix and RAM wiring, `tools/tr606seq`):
  TRACK WRITE (bar reset, WRITE/NEXT, a chain of four written with one TAP, the D.C. and D.S. bars,
  one of each a track, the track's pattern group), TRACK PLAY (the D.C. bar back to bar 1, TAP to the
  D.S. bar when the bar playing ends, the group chosen by itself), FUNCTION (the bar number: hundreds
  and tens lit, units flashing; bar entry, "100", "1", "5" for bar 115; the D.C. and D.S. bars shown;
  DEL and INS), a song past 64 bars running on into the next track, track 8 holding 132 bars written
  and read back with the other tracks and the patterns untouched, and FUNCTION's SCALE and last step
  in PATTERN WRITE (the four step lengths, the first step of each beat lit). All as the manual says;
  nothing in our wiring or panel needed a change. `tr606plugintest` checks tracks now (chain, D.C.,
  D.S., bar selection, DEL, INS, 70 bars in track 8); `tr606seq` has `ledscan` (steady and flashing
  LEDs). (008ce34)

- 2026-12-03, cpu round 4: the worst block at 128 samples (a chord's trigger edges, every gate and
  envelope in Newton). The toms as the low tom with the envelope, the high tom, the output and the
  noise (the high tom's gate takes TRIG through its own sense resistor, RTRIGSENSEH; the board sums a
  section's second sense, `itrig2`); the hats' closed hat apart from the open hat with the shut-off
  (RTRIGSENSEC); the snare's gate apart from its resonator. The low tom keeps the envelope: Q307 bends
  its pitch from the edge of conduction, and a sample-late envelope moved its first cycles by up to
  1.4 dB in a band (-18 dB off the whole circuit); the snare's Q16/Q17 stay with its resonator for the
  same reason. Against the whole circuit each hit within -44 dB (SD) to -80 dB (OH) of itself, the toms
  -49 to -56, every band of a band-by-time grid within 0.04 dB, the toms' pitch within 0.2 cent, the
  snare's 0.8. Same by ear (scenes 472, 473). A chord's worst block: the toms 1013 to 427 us, the
  snare's resonator 466 to 315, the hats' envelopes 307 to 240. Paced at 128 samples the worst block
  85-90 % to 73-76 % of its time, 1 in 1000 blocks 59-62 % to 51 %. At 48 kHz `busy` 8354 to 8040
  Mins/s, `all` 11599 to 10553, `lt` 4421 to 3616, `ht` 3997 to 3615, `sd` 4465 to 4263. Corners,
  plugintest, host tests, service checks (7/7) and the SPICE suite pass; golden renders
  build/tr606-golden-11 (against golden-10 the snare -44.6 dB of its render, the patterns -53 to -58,
  the others under -62).

- 2026-12-02, cpu: the worst block at 128 samples re-measured, paced as a host's audio thread runs
  it: 85.2-90.4 % of its time over four runs of 13200 blocks (one with four threads of other work
  beside it), none over; a chord's trigger edges set it (old plan 2: 106.2 % once in 13200 after cpu
  round 3, not seen again). `busy` 43.2 % of a core at 48 kHz.

- 2026-12-02, accuracy round 14: the hats' top octave. By ear Alex Ball's open hat was "slightly
  brighter"; against the 6.2-8.5 kHz band his hats have 1.2-2.0 dB more at 14-20 kHz and 1 dB less at
  4.5-6.2 kHz, on every set. The cause isn't the mixer or the output (the snare matches within 0.7 dB
  to 20 kHz), the decimation (a 44.1 kHz render is a 192 kHz one's to 0.1 dB), IC12A's slew rate, the
  swing VCAs' charge storage (ngspice with junction capacitances and storage: under 0.1 dB) or IC15A's
  band (moving it takes the top down with the skirt). IC12A's C69/C70 10 % low (0.0009 uF, inside
  their tolerance; calibration hats.c69/hats.c70): OH centroid 0-150 ms 8.23 to 8.61 kHz (his 8.65),
  band rms against his 1.20 to 0.71 dB (OH 30-150 ms), 1.11 to 0.45 (CH 0-30 ms). As bright as his by
  ear (scenes 470, 471). The solver itself is 0.3-0.5 dB darker than ngspice at 14-20 kHz (backward
  Euler on the op-amps' poles; trapezoidal gains 0.1-0.2). CPU unchanged (`busy` 41.1 % of a core at
  44.1 kHz, bench noise). Corners, plugintest, host tests, service checks (7/7) and the SPICE suite
  pass; golden renders build/tr606-golden-10 (the hats and the patterns move; BD to CY -119 dBFS).

- 2026-12-02, accuracy round 10: the snare's tuning and ring. On the A/B its pitch was off and Alex
  Ball's brighter. (1) Every unit's tone dies away faster than ours: tau 17.7-20.8 ms (seven units,
  his 20.8) against 22.3, at any pitch. C32/C33's own loss (a polyester film's dissipation factor,
  0.4 % at the tone, RDF32/RDF33 7.2 M across them in sd.cir) gives 20.7 ms, the pitch unchanged.
  (2) The attack swept higher than every unit's plain hit (2-12 ms 291 Hz against 255-285, his
  268): Q17 on its own model with the unit's calibration's inverse gain 3.75 (`sd.q17br`, the generic
  2SC945's 6; fitted) lets go sooner: 268 Hz, 12-30 ms 209 against his 205. (3) C32/C33 3.4 % high in
  the calibration (`sd.c32`, `sd.c33` 0.0279 uF, inside their tolerance): his resting 198 Hz (the
  units 196.5-208.6, ours 204.6). Centroid 0-20/20-80 ms 1.77/3.00 to 2.11/3.61 kHz (his 2.96/4.09),
  tone/noise +2.1 to +0.4 dB (his -3.0). By ear (focused scenes 444, 445): "extremely close" to his,
  "very close" to DS-606's. Only the snare and the mixes holding it move (the others under -128 dB).
  CPU: `sd` 20.0 to 19.8 % of a core, `busy` 40.3 to 40.2 %. Corners, plugintest, host tests, service
  checks (7/7) pass; the SPICE suite's snare cases within 0.09 % rms. Golden renders
  build/tr606-golden-9.

- 2026-12-01, the level standard (RULES.md, "Behaviour"): 1.41 V at the OUTPUT jack is full scale
  (10 V before), so the loudest voice at the default knobs, the cymbal plain, peaks at -6.0 dBFS
  (-23.0 before); every voice and setting keeps its level against the others (the renders are the
  old ones times 10/1.41 to 1e-7). Accented hits peak 2-4 dB higher, a busy accented beat about +3
  dBFS (the rule lets denser playing go over 0 dBFS). The checks that bounded output by full scale
  bound it by the board in volts instead: corners and the plugin test's stress inside the +15 V
  supply, the sleep test's difference under 0.1 mV; the service check reads volts
  (`tr606voicerun --volts`). Golden renders build/tr606-golden-8. `tr606circuitrun` reads an
  input from a file (`NAME=@FILE`, for a noise run against ngspice).

- 2026-11-30, accuracy round 9: the cymbal's late tail. Against Alex Ball's 12 takes it stayed bright
  from 0.6 s (5-13 dB over his above 5.5 kHz at 0.8-1.0 s), and Ed Vargo's and vstplanet's darken
  as his do (DS-606's doesn't). The high band's VCA diode D34 has its own model (`VCAH`, `cy.d34is`,
  the 1S2473's 2.52 nA by default) and the unit's calibration takes 0.25 nA: conducting less at low
  voltage, it stops passing the band sooner as the envelope runs down. 5-8 kHz at 0.8/1.0 s -50/-61
  dB re the hit's peak against his -50/-60 (-44/-55 before), 8-14 kHz -50/-61 against -53/-63; 2-5
  kHz and everything before 0.6 s unchanged. Band-by-time grid against his median 3.9 to 3.0 dB rms;
  DS-606 plain 3.0 to 3.85, accented 7.8 to 8.6 (its tail is the brightest). Fitted: both VCA diodes
  at 0.25 nA darken the low band's tail 1-3 dB too, so the cause isn't the 1S2473 model alone. Better
  by ear on the A/B (scenes 274, 275). CPU unchanged (`busy` 8365 Mins/s). Corners, plugintest, host
  tests, service checks (7/7) pass; golden renders build/tr606-golden-7 (only the cymbal moves; the
  others by -119 dBFS, its leak at rest). `tr606voicerun --noise` sets the noise trim.

- 2026-11-30, cpu round 3: the snare, toms, cymbal and hats in partitions (their netlists' `.part`
  lines): the cymbal as its envelopes, each band's VCA and the output; the hats as their gates and
  envelopes, then Q36, the VCA, IC12A and the output; the snare as its gate, resonator and the noise
  envelope's first stage, then the rest of the noise path and the output; the toms as everything but
  their noise, then the filtered supply, the noise envelope, filter and VCA. Each cut is a resistor
  whose far node a capacitor or an op-amp's output holds (the ones that weren't are under "Tried and
  dropped"). Against the whole circuit, both warmed up for the same 2 s, each hit (plain and
  accented) differs by -54 dB (CY) to -102 dB (BD) of itself, the toms -50 to -56, the CH -60, and
  every band of a band-by-time grid within 0.16 dB; the toms' pitch within 0.5 cent. Same by ear on
  the A/B (scenes 274, 275). CPU at 48 kHz: `busy` 104.0 to 41.4 % of a core (23486 to 8399 Mins/s,
  4497 to 1759 Mcyc/s), `all` 124.5 to 61.1 %, `sequencer` 85.4 to 34.5 %, the cymbal alone 59.8 to
  24.2 %; paced (tests/deadline.cpp) at 1024 samples the worst block 75.5 %, at 128 106.2 % once in
  13200 (a chord's edges: plan 3). Corners (no unconverged step), plugintest, host tests and service
  checks (7/7) pass; the SPICE suite takes the whole netlists, unchanged. Golden renders
  build/tr606-golden-6.

- 2026-11-30, cpu round 2: what the rounds need, bit-exact on every workload. `tr606bench` counts the
  instructions and cycles a second of audio takes (Mins/s, Mcyc/s: instructions move 0.2 % where
  time moves 10 % with the machine's load), and the worst block's (`TR606_BLOCK`, `TR606_ONLY`, and
  per circuit with `TR606_PROFILE`). The voice board runs a section from the partitions its
  netlist's `.part` lines declare (the TR-808's runner: a section sleeps on its jack, a partition
  marked sleep on its own; their DC operating point in rounds until the cuts agree to a nanovolt),
  whole where there are none (`TR606_FULL`: always). A block is loaded again into the one there, as
  before: the solver keeps what it learnt (its Newton predictor), and renders depend on it at
  -69 dBFS. `TR606_WARMFIXED` (tools) warms the board up for a fixed time, so that renders whose
  sections sleep at other times meet the metal squares at the same phase. Baseline at 48 kHz:
  `busy` 104.0 % of a core, 23486 Mins/s, 4497 Mcyc/s, worst 512-sample block 135.6 %; `all` 124.5
  %, 27640 Mins/s; `sequencer` 85.4 %, 19514 Mins/s; the cymbal alone 59.8 %, 12124 Mins/s. Where it
  goes (`busy`): the cymbal 38 %, the hats 34 %, the snare 12 %, the toms 10 %, the mixer 4 %; the
  cymbal and the hats run Newton at 192 kHz on every step (their swing VCAs' bases swing with the
  metal band at rest), and the cymbal and toms wake at every hit's end (the CPU leaves their lines
  high between steps). Goldens build/tr606-golden-5 unchanged.

- 2026-11-29, accuracy round 8: the metal oscillators. On the A/B the cymbal's main note was
  higher than Alex Ball's: his loudest line in the tail, 3.32 kHz in all 12 takes (DS-606's too), was
  missing. A harmonic sieve over his 12 cymbal and 12 open-hat takes, keeping only fundamentals that
  are present themselves with every odd harmonic: 312.2, 389.2, 538.4, 600.15, 747.7 and 1108.2 Hz
  (DS-606: 338, 404, 558, 683, 1105 and one not read). Round 3's 200.1 and 249.2 Hz (and 369.4, read
  later) were a third of 600, 748 and 1108: their harmonics are a subset, so they explained every
  peak the fit used. In order the six are T = 0.291 RC within 7 % (the HD14584's thresholds about
  0.35 V apart, inside its data sheet; the typical figures' 0.483 RC is 1.7 times slower), high half
  the period (the units' even harmonics are 7-24 dB under a 48 % square's). The nominal calibration
  takes T = 0.291 RC at 50 %, the unit Alex Ball's six. Two earlier fits had compensated the wrong
  oscillators: IC15A's C94/C95 are back at their printed 0.0033 uF (the hats' third-octave bands
  within 2 dB of his, up to 6 dB off before), and the cymbal's swing VCAs are as smooth as the units'
  at their printed bias (envelope fluctuation 0.34/0.37/0.27 at 2.5-4.5/6-9/9-16 kHz against his
  0.35/0.36/0.27; 0.49/0.43/0.38 before). Fitted, cause not found: R181 68k (33k printed) and the low
  band 1.3 times into Q39 (`cy.r181`, `cy.loscale`). The cymbal's band-by-time grid against his
  median 5.7 to 3.9 dB rms, DS-606 plain 4.7 to 3.0, accented 8.4 to 7.8; the tail's loudest lines
  are his (3.32, 6.60, 6.73, 7.00, 7.76 kHz). Matches by ear on the A/B (scenes 274, 275). CPU:
  `busy` 104.2 % of a core at 48 kHz (104.6). Corners, plugintest, host tests, service checks (7/7)
  and the SPICE suite pass; golden renders build/tr606-golden-5 (BD to HT move by -114 dBFS, the
  squares' leak at rest).

- 2026-11-29, UX (the project's rule): the knobs read their printed 0-10 to two decimals (a tenth was
  too coarse to set by). TEMPO had no inverse for typed text, so a host took typed "120" as the
  top: it now sets the rotation that reads that BPM.
- 2026-11-28, one thread (decided: every Lemus machine renders on the host's audio thread
  alone). The worker pool is gone: core/parallel.*, `VoiceBoard::setParallel` and the block-wise
  jobs path, the processor's workers and audio workgroup, `TR606_WORKERS` and `TR606_INTERLEAVED`.
  Every block now runs sample by sample, as triggers and short blocks always did. Bit-exact against
  golden renders of the code before on every workload (build/tr606-golden-1t-pre, written on one
  thread; the four-worker build matched them too). CPU at 48 kHz, the machine busy with other builds:
  `busy` 58.6 % on four workers, 109.7 on one thread before, 104.6 after (worst block 106.6, 180.6,
  178.3); `all` 64.2, 132.6, 140.0; `sequencer` 48.7, 86.1, 86.1; the cymbal alone 55.9, 63.5, 60.7.
  The one-thread figures are the same code path, so before and after differ only by noise. Real time
  waits on the CPU rounds (plan 3 and 4), which come later.

- 2026-11-27, ux round 2: the rest of CONTRIBUTING's list holds. The unit's life: a plugin load is
  warm (the CPU and board as they were, no power-on), a session reopens the whole unit (the RAM,
  the CPU and its ports: the pattern, group and mode as left), the State pop-up's Reset is the only
  reset; the ROM prompt names d650c-128.ic4 with its size, SHA1 and CRC (host test); parameter names
  and values as the panel prints them (levels 0-10, TEMPO in BPM, MODE and TRACK/INSTRUMENT by
  their legends, SCALE 1-4); OFF shows the LEDs dark and VOLUME at its OFF slash, "POWER OFF" on the
  bar. No change.

- 2026-11-27, ux round 1. POWER is VOLUME's fully anticlockwise end however it gets there (the panel,
  automation, a session: one saved at OFF reopens off), as the knob's switch is; it had followed
  only the panel's drags. Host sync on the grid, as the shipped machines: the firmware raises its
  trigger 2.1-3.3 ms after its step's clock edge (2.7 on average, its 1.8 ms interrupt), reported as
  the plugin's latency, MIDI notes held back as much. Checked with the shared frame: the bar, help,
  tooltips, keys by place and the wheel come from host/PanelFrame.h as on the TR-808. The renders
  move only by the latency (130 samples at 48 kHz; the free-running noise, squares and tempo
  oscillator then meet each hit at another phase): golden renders build/tr606-golden-3. The host
  test's beat starts 0.1 s in (the CPU's first 4 ms walk the CH and OH lines high); voice mode then
  matches the ROM's to -163 dBFS.

- 2026-11-27, cpu round 1: the sections as jobs on worker threads (core/parallel.h, the TR-808's
  scheme): between triggers the trigger circuit, the noise and the metal source run through the
  block first, each section through it on its own copy of the signals, then the mixer; a trigger's
  stretch (its TRIG load couples the sections to the trigger circuit) and short blocks stay
  interleaved. Bit-exact against the golden renders on every workload. `busy` 109.6 to 46.9 % of a
  core at 48 kHz (`all` 132.3 to 57.0, the cymbal alone 60.8 to 52.1: the heaviest job sets the
  block). Up to four workers, at audio priority, in the host's audio workgroup. Release blocker
  (real time) cleared. Undone 2026-11-28 (one thread, above).

- 2026-11-27, accuracy round 7: the metal squares swing to 4.8 V, IC16's "+5V" being +6V through D44
  and D45 (the 4.8 V the TR-808's IC1 also runs on). The cymbal's plateau gap 3.4 to 2.7 dB (-15.3 dB
  at 0.1 s, target -18.0); centroids unchanged. That ends the accuracy rounds for now: the cymbal's
  plateau and the last 2-3 % of the metal voices' brightness both come down to the swing VCAs (Q37,
  Q38: their drive and where they stop passing), which the free recordings can't separate further;
  the open hat against TEMPO and the accent's level wait on recordings at known settings.

- 2026-11-27, accuracy round 6: the TRIG line's load. Each section draws TRIG through a 1 ohm sense
  resistor (`itrig`), summed into `trig.cir` as a current a sample later while the trigger port is
  high (Q11 driving; between triggers R44 alone holds the line, and the delayed loop rang against
  the gates the idle data lines leave open, so it isn't applied there). Every voice accented at AC
  LEVEL MAX: TRIG 14.28 to 14.15 V by 1 ms (about 0.1 dB); one voice: unchanged. A small effect,
  kept as the circuit's. CPU: `busy` 102.2 to 109.6 % (rounds 3 and 6). Corners, plugintest, host
  tests, service checks pass.

- 2026-11-27, accuracy round 5: the bass drum's tail is spread. Its 10 ms envelope from 0.01 to
  0.25 s is within 1-2 dB of DS-606's, Ed Vargo's, vstplanet's and Reverb's units at every point
  (-44.7 dB at 0.21 s against -42.6 to -46.0); only Alex Ball's rings longer (-38.1). No change.

- 2026-11-27, accuracy round 4: the accent per voice. How the accent changes each voice's decay
  matches DS-606 (time to -20 and -40 dB, plain against accented): BD 0.10/0.10 and 0.19/0.19 s on
  both; LT 0.12/0.12, 0.25/0.25 against 0.12/0.12, 0.24/0.24; HT 0.09/0.09, 0.18/0.18 against
  0.08/0.08, 0.16/0.16; CY 0.34/0.94, 0.87/1.71 against 0.26/1.06, 0.96/1.92; CH 0.04/0.05,
  0.07/0.08 against 0.04/0.05, 0.07/0.09. The snare's accented tail is a little long (0.08 against
  0.05 s to -20 dB). The open hat (0.49/0.76 against 0.96/1.69) is the tempo shut-off at the
  model's 151 BPM; DS-606's tempo isn't known. No model change.

- 2026-11-27, accuracy round 3: the metal voices' brightness. The oscillators, from the open hats'
  line spectra on Alex Ball's 12 takes (a fit of the fundamentals whose odd harmonics explain the
  peaks, checked on the model's own hit first): 200.1, 249.2, 312.4 and 389.3 Hz, the first three
  within 1.4 % of the data sheet's (202.9, 246.4, 308.0), so the HD14584's typical thresholds stand;
  the other two have too few lines in the band to read. The gap was IC15A's band-pass: C94/C95 8 %
  low in the unit's calibration (inside 10 %), its centre 7.09 to 7.71 kHz. Centroid over 12 hits:
  CH 8.09 to 8.34 kHz, OH 8.06 to 8.28, CY 7.66 to 7.94 (units above). C96 (the band's input
  high-pass) within 20 % moved nothing. The snare's top end is within the units' spread, so the
  mixer isn't the cause. Single hits vary about 2 dB a band with the squares' phases: compare 12.
  CPU unchanged. Corners, plugintest, host tests, service checks (7/7) pass.

- 2026-11-27, accuracy round 2: the toms' "upper content" was the measure. Every band's share of
  their first 30 ms is within about 1 dB of the units' (60 Hz-16 kHz); the amplitude-weighted
  centroid was decided by the recordings' noise floors in thousands of high bins. With a
  power-weighted centroid over the first 20 ms (tools/compare/units.py): LT 173 Hz against
  164-170, HT 205 against 202-206, BD 56 against 52-60. No model change.

- 2026-11-27, accuracy round 1: the cymbal's tail. C49 (1 uF / 50 V) leaking 2 M in the unit's
  calibration (within a 50 V electrolytic's allowed leakage; `cy.c49leak`). Against the median of
  the four typical sets, over 0.05-1.3 s: 4.9 to 3.5 dB rms; -40 dB at 0.90 s (1.57 before; units
  0.77-0.96); -46.4 dB at 1.0 s against -45.7 (-26.2 before). CPU: the cymbal sleeps sooner, `busy`
  121.9 to 102.2 % of a core at 48 kHz. The tagline's artwork place is 6.7 mm tall (5.05): the
  measure had stopped at the baseline. Corners, plugintest, host tests pass.
