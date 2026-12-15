# Teletronix LA-2A: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription and the comparisons with a real unit
found it (`docs/circuit.md`, `docs/research.md`), and what is planned. "Real" is SignalTrain's unit (a
Universal Audio reissue, research.md) unless it says otherwise; the target is the 1966 Teletronix
drawing S-1014-1J.

## Known inaccuracies

### Sound

- **The cell under heavy reduction.** 10 ms envelopes (after a 100 Hz high-pass) against the real
  unit over five excerpts, Limit (`la2afit --report`, round 9): 0.83 dB rms overall, 1.29 over the
  80 ms after each hit; PEAK REDUCTION 40 within 0.4-0.8 dB, 55 within 0.5-0.7, 70 within 0.4-0.7, 85
  within 0.5-1.3, 100 within 0.6-1.8. Held out of the fit, the Compress recordings: 1.26 dB (hits
  1.52; but see LIMIT / COMPRESS below). What is left:
  - The release after loud passages, under a dB. The static curve (median reduction against level,
    100 ms windows, `tools/fit/static.py`) is within 0.1-0.3 dB rms at PEAK REDUCTION 40-70 and 0.5-1.1
    at 75-100, where windows under -40 dBFS keep about 1 dB more reduction than the real unit's. But a
    100 ms window of drums is measured by the hit inside it: at 10 ms (zero-phase) the tails between
    the hits after s2's long loud passage are within 0.4 dB (ours the less reduced), and over the
    whole 20-minute files ours is the more reduced 0.1-0.7 s after a loud passage at 100 (0.5-1.3 dB)
    while in the fit's excerpts it is the less (0.9-1.4 dB): it changes with the passage, under a dB
    either way. The cell's memory is under a second (an excerpt's render matches the whole file's
    within 0.1 dB a second in), so longer pre-rolls don't change the fit.
  - At a hit at PEAK REDUCTION 100 the gain swings 5.7-10.4 dB where the real unit's swings 7.5-11.3
    (`tools/fit/onsets.py`, the A/B scenes; at 70, 4.0-6.7 against 3.3-6.5). The real cell clamps
    faster: at s1's synthetic hits (a 17 dB step) its gain falls 9 dB in 4 ms, ours in about 10 ms,
    and freeing the fit of the 63 Hz distortion and the release limits doesn't change that (Tried and
    dropped), so it is the cell's form. In a snare roll (s3, 13.5-13.9 s; round 7's figures) the gain
    between the hits is the real unit's within 0.2 dB, but each hit is reduced about 2.5 dB less
    (-10.5 dB in its first 20 ms against -13.2). Hits and passages mostly above 3 kHz: modelled since
    round 9 (the panel's brightening, core/t4.h); frames at 100 whose input is mostly above 3 kHz were
    0.8-1.0 dB less reduced than the real unit's, now 0.0-0.4.
  - Bass-heavy passages: modelled since round 6 (the EL panel's light falls at low frequencies,
    core/t4.h). Ours against the real unit in the bass-heaviest quarter of 50 ms frames: 0.0 to +1.0 dB
    at PEAK REDUCTION 100 (round 5: -0.1 to -4.5), within 0.7 at 70. At 40 one excerpt (s3) is +1.0 dB
    (round 7: +1.6, most of it PEAK REDUCTION's taper) where there is little reduction: the output's low end (T1, T2), or a low end that
    depends on the level (the panel's charge does that, if fast: Tried and dropped).
  - The top octave: SignalTrain's unit rises 0.2 dB at 8 kHz, 0.4 at 12 kHz and 0.6-0.7 from 16 to
    20 kHz against 1 kHz with no reduction (its PEAK REDUCTION 0 recordings); the model is flat to
    10 kHz, -0.3 dB at 20 kHz. Past the manual's +-0.1 dB to 15 kHz, so the default stays at the
    manual's (the measured unit is past spec there).
- **The recordings' level is fitted, not known.** SignalTrain doesn't give its interface's level.
  Rounds 1-4 took +18 dBu at 0 dBFS; rounds 5-9 fit it, +3.7 dBu (round 8: +3.0, round 7: +2.9, round 6: +2.2, round 5: +0.8; from a 600-ohm source; about 5 dB
  less from a low-impedance one). What shows it is the side chain's headroom: at +18 dBu the 6AQ5A
  would be clipping at every level where the real unit still reduces along a straight line (0.72 dB a
  dB to 20 dB) and takes a hit down 10 dB in 10-15 ms. A side chain 17 dB less sensitive than the
  drawing's (R3 turned down, weak tubes) would look the same, so the absolute sensitivity is good to
  several dB. With it: a 0 dBu tone is reduced 4 dB at PEAK REDUCTION 40, 7 dB at 50, 13 dB at 70;
  the most reduction, at +16 dBu and 100, is 31 dB (the manual: up to 40).
- **The release.** 81 ms to half, 0.91 s to a tenth at PEAK REDUCTION 70; at 100, 39 ms and 0.49 s
  (`la2afit`; the service check, at 48 kHz: 79 ms and 0.91 s; the manual: about 60 ms to half, 0.5-5 s
  to complete; Moore's units 0.45-1.67 s to stabilise). It remembers: a -40 dBFS tone under a -10 dBFS
  burst at PEAK REDUCTION 70 (19 dB of reduction) gets half its gain back 55 ms after a 0.1 s burst,
  120-125 ms after a 1 s or 5 s one.
- **Gain.** 40.7 dB at full GAIN, dBm to dBm with 600 ohms in and out as the manual gives it (40 dB
  +-1 dB); 41.2 dB from the input's terminals to the output's. The check used to take the output into
  10k against the source's open-circuit voltage (36.5 dB): the source and the input's 526 ohms halve
  that voltage at the terminals, and a 600-ohm load takes 1.9 dB more. The plugin assumes the manual's
  600-ohm source (decided 2026-11-25): 0 dBFS is that source's open-circuit +18 dBu.
- **V3's operating point.** Its cathode at 0.87 V, the drawing's 0.75 V. Both halves feed R33 (220k)
  from 275 V into R31 (1k), so the stage is held by its load line, not the tube: a 12AX7A 20 % weak
  (which puts V1's plates on the drawing's 115 and 120 V) still gives 0.85 V. For 0.75 V each half
  must draw 0.375 mA at -0.75 V and 109 V, about half what a 12AX7A does there: what one half alone
  gives (0.78 V; 0.76 V with the weak tube). So the drawing's figure looks like one half's, perhaps
  carried from an earlier V3 or from a unit with a dead half. The drawing's figures aren't one
  self-consistent set either: its 205 V node needs 1.03 mA through R16, and V1's plate drops account
  for 0.80 mA. The model keeps the data sheet's tube and the drawing's circuit (decided 2026-11-25).
  Another drawing (UREI's) or a measured unit would settle it.
- **The response.** 0.62 dB across 30 Hz-15 kHz with the manual's 600-ohm source, all of it at the
  low end (T1's corner: -0.6 dB at 30 Hz, -1.1 dB at 20 Hz); the top is set by C4 (calibrated, 15 kHz
  level with 1 kHz). Moore's Teletronix units 2 and 6 fall 2.2-2.3 dB "below 30 Hz" (the frequency
  isn't given): a steeper low end than the model's, if that's 20 Hz. The real unit
  at PEAK REDUCTION 0: -0.25 dB at 30 Hz, +0.6 dB at 15 kHz, +0.7 dB at 20 kHz (its transfer function
  from the 20-minute file, through its interface). With a 50-ohm source the model gives -0.8 dB and
  +37 degrees at 10 Hz against the real unit's -1.1 dB and +38. Moore's six units span 0.50-1.34 dB.
  T1's and T2's leakage and capacitances are guesses (research.md), and T2's core loss (200k) is
  provisional; fit them to the real unit's response.
- **High frequencies under heavy drive.** At the plugin's 96 kHz a 5 kHz burst into full PEAK
  REDUCTION differs from ngspice by 2.4 % of its range, falling four times each doubling of the rate
  (0.2 % at 384 kHz): the trapezoidal rule's warping in the side chain's loop. 4x would cost about
  twice the CPU (a CPU/accuracy decision).
- **Transformers' cores.** Linear. Nickel-core hysteresis and saturation (Holters and Zolzer,
  DAFx-16) are an accuracy item; the low-frequency distortion they make is small at normal levels.
- **Tubes.** Our own Koren fits to the data sheets (research.md): 12AX7A 9 % rms, 12BH7A 7 %, 6AQ5A
  4 %. Grid current is a diode and resistor with provisional values.
- **The photocell's own distortion.** A cubic, 1 + 0.064 V^2, fitted to Moore's unit 4 (Teletronix):
  at 6 dB of reduction with +4 dBu in, the 3rd harmonic -37.5 to -37.6 dBc at 500 Hz and 1 kHz, -36.9 at
  250 Hz, -34.2 at 125 Hz and -31.5 at 63 Hz, where the side chain's ripple adds to it, 0.2 dB over the
  reissues' highest (2nd -53.4 there since round 7's panel charge, -46.9 before; Moore's three reissues: 3rd
  -31.7 to -35.2, 2nd at 63 Hz -47.2 to -71.3)
  (`tools/fit/moore_thd.py`, round 9's cell) (unit
  4: -37.4 to -37.5; units 2 and 6, the other Teletronix: -28 to -31 and -40 to -43). The model's 2nd
  harmonic is lower than the real units': -93 dBc at 1 kHz against -51 to -75 (an asymmetry in the
  cell, or the tubes at Moore's unknown GAIN). The cubic is a fit at one point: with no reduction and
  +18 dBu in, the dark cell gives 0.5 % THD, with no data either way.

### Behaviour and features

- **The heaters' warm-up.** At POWER on the tubes conduct as their cathodes reach emission: silent for
  about 5 s from cold, up by 6.5 s. The heater time constants (7 s warming, 20 s cooling) and each
  cathode's emission are estimates (research.md); no recording of a real unit's warm-up. B+ comes up
  in about 20 ms; the grid currents aren't limited by the cold cathodes (they flow only into the next
  stage's grid while it's cold).
- **STEREO PARALLEL.** Two units' TB2-6 joined share node Q, V3's output. Q is linear and the units'
  networks there the same, so the joined Q is the average of the two units' own; each linked unit's
  R3 and V4 are driven by it a step behind (10 us at 96 kHz), and V4's grid current, when its grid is
  driven positive, doesn't load the other unit's Q as it would. A linked unit alone is within 85 dB of
  an unlinked one. Joining or parting while playing settles both units again (a thump, as plugging
  the link would).
- **Not emulated:** the meter's own cell and bridge (the meter reads the
  gain cell's reduction; the drawing's GAIN REDUCTION wiring is an open question, circuit.md); the
  cell's minutes-long training (UA's notes, research.md).
- **LIMIT / COMPRESS.** S-1014-1J has no switch (R7 is always in: LIMIT). Units from Revision 2A on
  (Babcock, about 1965-67, from about serial 573, by Vintage King's history; some later units without
  it) have one on the rear, in place of an octal socket; it shorts R7 in COMPRESS. It is on the REAR
  view in J1's place (the octal jumper socket), LIMIT by default. The model matches SignalTrain's COMPRESS recordings, held out of
  the fit, at 1.26 dB rms (its LIMIT ones 0.83), but they test UA's switch, not this one: their two
  positions differ by under half what shorting R7 does here (loud passages: 0.5 dB at PEAK
  REDUCTION 85 and 1.1 at 100, against the model's 1.3 and 2.5; `tools/fit/knob.py --compress`: the
  model needs about 3 dB more drive in COMPRESS than in LIMIT at the same setting to match them), as if
  UA's R7 were about 1k. The model keeps the drawing's 2.7k and the vintage switch.
  A/B scenes of the five excerpts in both positions (2026-12-15): over the scored parts ours comes
  out louder than the recording by 0.9, 0.9 and 1.1 dB at PEAK REDUCTION 40, 70 and 100 in LIMIT
  (0.4 at 0: the scenes' gain), and by 1.3, 1.4 and 2.6 dB in COMPRESS (-0.3 at 0): the switch's
  extra 1.5 dB at 100 is the same gap as above.
- **The pots' tapers.** PEAK REDUCTION's is measured from the real unit's recordings
  (`tools/fit/knob.py`, round 8): everything after the pot sees its share of the input, so each of
  SignalTrain's Limit settings has one rotation on the model whose static curve matches it (within
  0.1-0.5 dB rms), and the share there is the real pot's. It comes out a track of three films with a
  dead zone (nothing to 23 % of rotation, 0.111 of the track at 66 %, 0.277 at 80 %), within 0.3 dB
  rms of the settings 40-95 (100 is the top); rounds 5-7's log law missed them by 1.6 dB rms. The recorded
  settings aren't evenly spaced (65 to 70 is 3.3 dB of drive, 50 to 55 1.0), as a knob set by hand by
  its scale would give, which the law averages. GAIN's is a log law at round 5's fit of PEAK
  REDUCTION's (5.5 %), as nothing measures it, so GAIN 30 is about unity gain, 50 +11 dB, 100 +36.5
  dB. Neither is on the drawing or in the manual. One owner's report (research.md): unity at GAIN 15
  with +4 dBm in, +14 dB at 37, which a 10 % law would give.
- **The defaults.** GAIN 29.75 (unity with a -18 dBFS input) and PEAK REDUCTION 0. At 0 dBFS = +18 dBu
  PEAK REDUCTION reduces that input from about 29 up (0.2 dB; 4 dB at 40), so a default above that
  would not be unity (the level standard). Decided 2026-12-15: PEAK REDUCTION starts at 0 (the
  unit has no default; the other compressor here, al-comp-3630, opens with its threshold fully up),
  COMPRESS stays the vintage switch (R7 shorted, as the Teletronix and UREI drawings; only UA's
  reissue does less), and INPUT stays on the bar: the send level into the unit is set in a studio
  and changes its sound, and a DAW track comes in at whatever level it has.

### UX

- **Walked three times** (UX rounds 1-3, below): the frame, the controls, the unit's life and the
  host's view against the RAT, the QuadraVerb GT and the Aphex 104. The rear's settings are on a REAR
  view since round 3 (R37 and R3 turn, TB2-6 and COMP / LIM click), so the bar holds only INPUT; the
  key list's common lines speak of keys, as every machine's do (host/PanelFrame.h).
  A session reopens the settings; the cell's memory starts dark, as a plugin load is warm.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| SignalTrain LA-2A (a Universal Audio reissue) | `private/reference/signaltrain/` | 20-minute pairs at 44.1 kHz, PEAK REDUCTION 0-100 in 5s, both switch positions; excerpts in `fit/` | GAIN fixed, unknown (its overall gain +0.69 dB); interface level unknown (fitted: 0 dBFS = +0.8 dBu from a 600-ohm source); R37 unknown (taken as flat; its reduction is the same within 1 dB from 250 Hz to 4 kHz) |
| Moore 2025, three Teletronix and three UA units | `private/docs/papers/moore-la2a-objective-analysis-AAM.pdf` | summary tables: response spread, THD at 6 dB of reduction, tone-burst attack and release | +4 dBu in, 6 dB of reduction |
| The manual | `private/docs/teletronix-la2a-instruction-manual-1966.pdf` | specifications, the static curve (Figure 1) | Figure 1 at a gain of 30 dB |

## Budget

- **CPU:** `la2abench`'s `voice-heavy` under 22 % of a core at 48 kHz. Last measured: 17.1 % (round 9's
  cell, 2026-12-13; 3838 Mins/s against round 8's 3841). Compare rounds in Mins/s (`la2abench time` prints them) unless a change
  trades instructions for cycles, as the column solve does: then time the two builds in turn. The worst
  block is `drums-overload`'s (52 % of a core in a 256-sample block, 2.3 times its average). The
  bench's `idle` runs the circuit through silence; the plugin sleeps there. The workloads' GAIN is
  28.55 since round 5 (the same gain as 50 on the old taper); their reduction is the new cell's.
- **Paced deadline** (`lemusdeadline_fx la2a --paced`, the riff at both inputs): 128 samples, worst
  46-50 % (GAIN), none over, 27 % on average (2026-12-13; round 8's cell measures the same on the
  day, 21 % earlier: the machine's state).
- **Check set baseline:** 2026-12-13, golden renders `build/la2a-golden-16`; service checks 14/15 (V3's
  cathode: a known difference); SPICE suite all within 0.26 % at 384 kHz; corners 428 runs (32 POWER
  on, 36 COMPRESS, 36 linked pairs, 36 at INPUT +24), none unconverged; plugin test and host tests pass; auval passes.
  Against the real unit: `la2afit --report` (envelopes, the hits' profile by PEAK REDUCTION, release,
  63 Hz distortion), `tools/fit/static.py`, `tools/fit/knob.py` (PEAK REDUCTION's taper), and `tools/fit/onsets.py` and `tools/fit/bass.py` on the
  A/B scenes' renders (each hit's gain swing; the gain in bass-light and bass-heavy passages).

## Plan, in order

Nothing open: what's left waits on data (below) or a decision.

Waits on data:
- the hits at PEAK REDUCTION 100 (the gain's swing 5.7-10.4 dB against the real unit's 7.5-11.3; the
  real cell clamps a step in 4 ms, ours in about 10; in s3's snare roll each hit 2.5 dB less
  reduced): the cell's form, not its limits, and neither a fast panel charge nor the panel's
  brightening above 3 kHz closes it (round 9). A T4 cell's own step response at known light (a
  measured reissue or vintage cell, out of the circuit) would show what its first milliseconds do;
- the bass at light reduction (+1.0 dB in s3 at PEAK REDUCTION 40): the output's low end (T1, T2:
  below) or a level-dependent low end;
- COMPRESS: UA's reissue schematic (its R7 and switch), or COMPRESS and LIMIT recordings of a Teletronix
  or UREI unit (SignalTrain's positions differ by under half what the drawing's R7 gives: above);
- the recordings' level and the side chain's sensitivity: a recording at a known level, or SignalTrain's
  own figure;
- the 2nd harmonic at 1 kHz, and how far a T4A differs from the reissue's cell: vintage Teletronix
  recordings with known settings;
- the low end: a vintage unit's response plot (T1's and T2's inductances and leakage);
- the meter's own cell and bridge: the drawing's GAIN REDUCTION wiring (another copy of the drawing);
- GAIN's taper: a photo of the part or a measurement (PEAK REDUCTION's is measured since round 8);
- the warm-up's timing: a recording of a real unit switched on.

## Tried and dropped

- 2026-12-13, round 9, the panel's light as its conduction current: the charge fast (started at 1e9
  V/s, as round 7's trial) with the light law's b free to 150 and the new shelf: the fit took the
  charge back to 9e7 V/s and b to 64, envelopes 0.862 dB rms and hits 1.297 against the shipped
  0.830 and 1.294, s1's hits 3.06 against 3.04.

- 2026-12-13, round 9 (Done), the hits at PEAK REDUCTION 100: refits without the 63 Hz distortion
  limit (`--lf-weight 0`: envelopes 0.839 dB rms, hits 1.319, s1's hits 3.15, 2nd -51.4 dBc) and
  without it and the release limits (also `--release-weight 0`: 0.823, 1.333, 3.30, release to half
  22 ms at 100) against round 8's 0.855, 1.326, 3.15: the limits aren't what holds the hits.

- 2026-12-13, round 8 (Done), the release after loud passages. 30 s pre-rolls in the fit: not needed,
  the cell's memory is under a second (an excerpt's render and the whole file's agree within 0.1 dB a
  second in), so the excerpts' 6 s already warm it. A recovery term in the fit (quiet frames by the
  time since the last loud one): not added, as the sign of the error changes with the passage (10 ms
  frames: ours more reduced 0.1-0.7 s after a loud passage over the whole files at 100, less in the
  fit's excerpts), so no one slower state is called for; the 100 ms static curves that pointed to one
  measure the hit inside each window.

- 2026-12-12/13, round 7 (Done), on the way to a faster cell for the snare roll's movement:
  conductance in proportion to the free carriers (`--gamma 1`), so that bimolecular recombination makes
  the cell fast when bright and slow when dim (Clairex). Refitted, it was worse than round 6 on every
  score (envelopes 1.143 dB rms against 1.035, movement 0.541 against 0.498, the hits at 100 further
  off), and swung the roll 6.8 dB only with a 5 ms release. b allowed up to 150 (`--b-max`), for a
  steeper light law: no better than round 6 after 51 runs, b 115 worse. Faster capture into the traps
  (kTrap 10-80), so a short hit's carriers would go quickly: no change, as the traps are full by then.
  Four times the carriers per light: the hits go deeper, but the gaps between them as much. An EL
  afterglow of 1 ms against the 63 Hz 2nd harmonic: the hits' first 5 ms 1.1 dB later and the harmonic
  unchanged (it is the ripple at 63 Hz, not 126). The panel's charge as the panel's whole low end, the
  shelf off (refitted: 1.3e9 V/s): its 2nd harmonic -62 dBc, but heavy drive chokes the panel at every
  frequency, and s3 at 100 went from 0.79 to 1.15 dB rms; kept slow, after the shelf, instead.
  The roll's band levels rule out an HF emphasis in the side chain: the gain matches band for band from
  20 Hz to 21 kHz.
- 2026-12-07, round 5, the hits at PEAK REDUCTION 100 with the level held at +18 dBu (`la2afit`'s onset
  term, 2.85 dB rms to start): an EL lag of 1 ms (2.74, the 63 Hz 2nd harmonic at -43.5 dBc), four
  times the carriers (over-compresses, 3.47 dB overall), bimolecular recombination in four regimes
  (2.80-3.30, the release broken in two), gentler light laws at the same ceiling (b 60-70: 2.83-3.21),
  a refit of every constant (2.75), R35 at 100k and 47k (more swing, the reduction still topping out
  near 18 dB). None gives the side chain headroom, which is what a hit needs.
- 2026-12-07, a second, fast photocell in parallel (UREI's T4B has a CL-705HL): not built. UA's own
  account of its reissue cell is one gain cell and one for the meter (research.md), and one cell fits
  once the level is right.
- 2026-12-07, R3 turned down in place of a lower level (R3 at 10-50 % with the light law scaled to
  match): the same shape at the hits, but R3 is "clockwise" as shipped (UA's manual), so the level
  carries it.
- 2026-12-07, the fit with b and gamma free: b 90, gamma 0.22, the traps empty (no memory), the level
  -3.7 dBu, for 0.01 dB of the envelopes (1.636 against 1.648 dB rms with the output's level fixed).
  Held to the published ranges instead.
- 2026-12-07, the fit without the manual's release in its error: the same constants (66 ms to half
  either way), so the manual's figure isn't what holds the slow passages back.
- 2026-12-07, the EL panel's light in proportion to frequency (Sylvania: about linear to 1 kHz): the
  real unit's reduction is the same within 1 dB for spectral centroids from 250 Hz to 4 kHz at equal
  level, so not as a whole law; only the lowest band differs (above).

- 2026-11-29: exp, log, log1p and pow as polynomials accurate to about 1e-13 in the tubes' laws (outputs
  within the last float bit, -162 dBFS): no faster than the C library's (Apple's), 3 % more
  instructions. Only cruder approximations could save, at a larger difference.
- 2026-11-29: luSolve's vector in a local copy (so the compiler could keep it in registers): bit-exact,
  no faster; its time is the back substitution's dependency chain.

- 2026-11-25: wider linear-mode windows (`LA2A_LINWINDOW`): slower, as the tubes leave any window at
  audio levels and each exit costs a linearisation (`voice-heavy` 21.3 % -> 22.7 % at 10 mV, 23.0 % at
  50 mV), and not bit-exact (-112 and -91 dBFS).

- 2026-11-25: T2's magnetising inductance at 1560 H (an LCR meter's reading at 100 Hz). With C5 it rang
  at 1.3 Hz, Q about 7, each time the cell let go: a subsonic thump 4 dB over the program after a loud
  passage stopped, which the real unit doesn't make. 97 H (UTC's curve) and a 200k core loss: gone
  (-89 dB).
- 2026-11-25: PEAK REDUCTION as a two-segment taper. It can't move the threshold 18 dB between 65 and
  100, as the real unit does; a log law can. (Round 8 measured the pot from the recordings: three
  segments and a dead zone, which do.)

- 2026-11-25: the emission limit's knee as (I^-4 + Is^-4)^-1/4: a few samples left unconverged as the
  tubes came off the limit with the output slammed. The softer (I^-2 + Is^-2)^-1/2 converges.

- 2026-11-25: fitting the cell's constants to the envelopes alone. It settled on a 10 ms release
  (the manual's is about 60 ms to half), at 4.0 dB rms; holding the time constants to the manual
  gives the same error, so the envelopes alone don't decide them.

## Declined

## Behaviour noted

- A stereo pair fed the same signal on both sides runs one unit for both (lockstep), so its hiss is the
  same on both sides until the sides differ; two real units' hiss would differ. At about -90 dBFS.

## Done

- 2026-11-25, build: phases 0-5 (first playable), a738c6c.
- 2026-11-25, accuracy round 1, heavy reduction. The model's reduction topped out at about 9 dB (the
  6AQ5A runs out of swing into the EL panel and the light law was too shallow), while the real unit's
  reaches 20 dB; and it compressed from 18 dB too low at PEAK REDUCTION 65. A steeper light law (b 93)
  with many more carriers to it, a log law for the pots, bimolecular recombination, and the manual's
  release in the fit's error; T2 at 97 H with a core loss (above). Envelopes 4.0 -> 1.84 dB rms (PEAK
  REDUCTION 70: 3.7-6.1 -> 1.1-1.8 dB; 100: 5.4-7.2 -> 2.4-4.6); static curves 3.5 -> 1.17 dB rms;
  Compress recordings (held out) 1.85 dB; release 55 ms to half, 0.83 s to a tenth. CPU 20.2 -> 21.4 %
  of a core (`voice-heavy`). Service checks 12/14 (unchanged); golden renders `build/la2a-golden-6`.
- 2026-11-25, accuracy round 2, response and noise. C4 (the factory trim across R22) calibrated for a
  flat top, 203.4 pF (tools/service/calibrate.py): 15 kHz 0.00 dB against 1 kHz, from -0.34 dB at the
  guessed 150 pF. Hiss: thermal noise of the source and T1's primary, R5, R6 and GAIN, and V1a's own
  (the 12AX7A's 1.8 uV, RCA/GE), as sources in the netlist. Hum: the supply's full-wave ripple (2.9 V
  peak to peak at 120 Hz into C7A) through R29 and C7B. Full GAIN, no input: -72.2 dBu (the manual's
  limit -65), 120 Hz at -91 dBu. Asleep, the hiss and hum play on from a model of the idle output (one
  60 Hz period of hum, an AR(16) hiss), within 0.6 dB of the circuit's. Service checks 12/14 -> 13/15
  (the noise check new); envelopes 1.84 -> 1.83 dB rms; CPU 21.4 -> 22.1 % (`voice-heavy`).
- 2026-11-25, accuracy round 3, the cell's distortion and the warm-up. With a linear cell the model's
  distortion under 6 dB of reduction was the side chain's ripple alone: 1.1 % THD at 63 Hz, 0.01 % at
  1 kHz, where Moore's Teletronix units give 0.8-4.2 %, flat. The cell is now slightly non-ohmic (1 +
  0.064 V^2, fitted to unit 4; tools/fit/moore_thd.py): 3rd harmonic -37.4 to -38.7 dBc from 63 Hz to
  1 kHz (unit 4: -37.4 to -37.5). Moore's 63 Hz figures went into la2afit's error (2nd harmonic -43.6
  -> -54.6 dBc, the real units -55 to -81), and the refit took an 8 ms EL afterglow (from 1 ms);
  envelopes 1.83 -> 1.86 dB rms, static curves 1.17 -> 1.25 dB, release 60 ms to half (55). The
  release is now measured at GAIN 0.6, its crossing interpolated, as the service check does. The
  heaters' warm-up at POWER on: each tube's cathode current limited by Richardson emission as it
  warms (circuit.h, setEmission; off when warm, so the golden renders are untouched by it), B+ up in
  20 ms; silent for about 5 s from cold, up by 6.5 s; a plugin load is warm. The 6AQ5A's model was
  discontinuous at a screen near 0 V, which locked the solver when B+ came up under a slammed side
  chain: continuous now. Service checks 13/15 (THD at +10 dBm 0.12 %, from 0.05: the cell's own);
  corners 288 -> 320 runs (POWER on), none unconverged; CPU 22.1 -> 21.3 % (`voice-heavy`, run to
  run); golden renders `build/la2a-golden-8`.
- 2026-11-25, accuracy round 4, STEREO PARALLEL. The bar's STEREO PARALLEL joins the two units'
  TB2-6 (above): a pair whose left side is loud reduces its quiet right side with it (4.4 dB under the
  left's bursts at PEAK REDUCTION 70, none apart). Unlinked units are the drawing's netlist as before
  (bit-exact against `build/la2a-golden-8`); a linked pair costs what two units cost. Corners 320 ->
  356 runs (36 linked pairs), none unconverged.
- 2026-11-25, CPU round 1. The busy workloads' time (`sample` on `la2abench time`): Newton's loop with
  the devices' laws inlined 41 %, the LU factor and solve 22 %, the C library's `pow`, `log1p` and
  `exp` 16 %, matrix-vector products 9 %, the devices' currents 5 %; linear mode almost never runs
  (the tubes leave its windows at any audio level). The solver is the MS-20's, already trimmed; no
  bit-exact change of any size was left here, and wider linear windows were slower (Tried and
  dropped). `voice-heavy` 21.3 % of a core, inside its 22 % budget; what's left needs a decision (the
  plan).
- 2026-11-25, UX round 1. Walked CONTRIBUTING.md's list against the RAT and the QuadraVerb GT. Fixed:
  the meter's needle rose from the pin each time the plugin opened (a load is warm: it rests at 0 VU
  in GAIN REDUCTION); the meter selector took only clicks (now drag and the wheel, a position each,
  and double-click for GAIN REDUCTION, as the key list's common line says of every control); the
  status line said nothing while the tubes warmed up ("POWER on: the tubes warming up"); LEVEL's
  name and value in a host now read as the mixer's ("Level (dBu at 0 dBFS)", "+18.0 dBu"). Bit-exact
  against `build/la2a-golden-8`.
- 2026-11-25, the rear LIMIT / COMPRESS switch on the bar (decided 2026-11-25: on the back, as on
  later units), LIMIT by default, so the default sound is unchanged (bit-exact). At PEAK REDUCTION 70
  a 0 dBFS tone is reduced 11.7 dB in COMPRESS against 13.4 in LIMIT. The two service checks that fail
  (gain 36.5 dB against 40, V3's cathode 0.87 V against 0.75) are the drawing's own values with the
  manual's 600-ohm source: kept as known differences (decided 2026-11-25).
- 2026-11-25, the gain check measured as the manual gives it (dBm in, dBm out, 600 ohms): 40.7 dB,
  inside its 40 +-1 dB (the check had compared the output into 10k with the source's open-circuit
  voltage: 36.5 dB). Service checks 13/15 -> 14/15; V3's cathode explained (above). LEVEL's text
  corrected: it is the 600-ohm source's open-circuit level, not the terminals'. Bit-exact.
- 2026-11-29, GAIN and PEAK REDUCTION read to two places of their printed 0-100, in 0.01 steps (one
  rule for every machine's scale readouts); R3, LEVEL and R37 keep theirs (a percentage, dBu, k).
  plugintest checks the readout and that every number's text typed back sets what it shows.
  Sound untouched.
- 2026-11-29, CPU round 2, the worst blocks. What varies block to block is Newton's iterations. On the
  deadline test's riff a block averages 2.3 a step, on a factorisation kept from long before (chord
  steps); a note's attack takes 4.1 (the worst block 1.6 times the average). The bench's overload
  (`drums-overload`) takes 6.3 and factors afresh 4.7 times a step at each kick (2.7 times its
  average). One-off costs are small: a control's rebuild 0.13 of a block, falling asleep 0.16, POWER on
  or STEREO PARALLEL's settle about 0.1. About a third of the time went to the active ports' solve, a
  dependency chain: its back substitution sums each row from its newest term. The survey's paced overs
  at 128 (99 of 8025) were the test's own start: its unpaced warm-up got the real-time thread demoted
  for about a second (fixed in the test, a796723); since, no version has had a block over.
  Bit-exact (757c817): Newton's residual summed down F's columns with every row in flight, M_IA's rows
  laid out contiguously, the LU compiled for 17-24 active ports (luSolveAny's loop written out as clang
  vectorizes it: eight rounded products at a time, the rest fused). Allocation-free (29bc878): a
  control's rebuild (5 allocations a unit each block a knob moves) and falling asleep (8, two of 128
  KB) allocate nothing in the audio thread; POWER, STEREO PARALLEL and the lockstep split still do
  (about 20 each, on a user's action). `la2abench time` prints Mins/s and each workload's costliest
  block in instructions. The riff, one unit in 128-sample blocks: 8.57 -> 7.00 Mins a block on
  average, 13.69 -> 11.17 in the worst (-18 %). Bench Mins/s: `voice-heavy` 4482 -> 3753,
  `drums-overload` 5737 -> 4893 (worst block 78.9 -> 71.2 Mins), `sine-1k-20` 3463 -> 2803,
  `bass-bursts` 3419 -> 2794, `peak-sweep` 4003 -> 3285, `idle` 2638 -> 2618. Paced deadline (a796723's
  test, three runs each): 128 average 32.5-33.6 % -> 28.8-29.5 %, p99.9 50-54 % -> 44-49 %, worst
  58-66 % -> 53-63 %; 1024 average 32-36 % -> 29-32 %, worst 47-52 % -> 42-48 %; none over before or
  after. Free-running at 128: average 38.5-40.1 % -> 28.4-34.4 %, worst 68-71 % -> 50-59 %. With the
  plan's options 1 and 2: 128 average 23.6-24.3 %, worst 42-45 %; 1024 average 23-28 %, worst 36-43 %
  (option 1 alone: 128 average 25-26 %, worst 44-54 %). Bit-exact against `build/la2a-golden-9` and ten
  more renders (the riff at four settings, control sweeps every block, power-on from cold, a linked
  pair, 44.1 and 96 kHz, sleep and waking); service checks 14/15 as before, SPICE suite within 0.25 %,
  corners 392 runs none unconverged, plugin test and host tests pass, auval passes. Left: the plan's
  options 1-3 (not bit-exact); the C library's exp, log1p and pow are about 20 % of the time and the
  active solve's chain can't shorten in the bit-exact order.
- 2026-11-29, Newton's policy (decided 2026-11-29; cpu, not bit-exact). A chord step that doesn't shrink
  the residual 100-fold now ends the chord method for the rest of the solve (was 10-fold: a note's
  attack ran about four chord iterations a step on a factorisation kept from long before), and linear
  mode is off (its linearisations rarely paid: 243 in 4 s of the riff for 108 linear samples).
  `LA2A_CHORD` and `LA2A_LINEAR=1` bring either back for tools; the build renders exactly what the one
  before did under `LA2A_CHORD=0.01 LA2A_NOLINEAR=1`. The sound: Newton converges to the same 10 uV by
  another path. Largest difference against `build/la2a-golden-9`: `idle` -160.6 dBFS, `sine-1k-20`
  -135.7, `bass-bursts` -124.5, `voice-heavy` -136.1, `drums-overload` -115.6, `peak-sweep` -125.2;
  golden renders now `build/la2a-golden-10`. On the deadline test's riff (one unit, 128-sample blocks,
  instructions, measured on the trial build): PEAK REDUCTION 50 -8 % on average and -33 % in the worst
  block (worst/average 1.62 -> 1.19), at 0 -15 % and -40 %, at 100 -18 % and -5 %. Bench Mins/s:
  `idle` 2615 -> 1437, `sine-1k-20` 2800 -> 2606, `bass-bursts` 2790 -> 2530, `voice-heavy` 3749 ->
  3627, `drums-overload` 4884 -> 4888, `peak-sweep` 3284 -> 2935; their worst blocks (Mins) 16.5 ->
  9.6, 18.1 -> 15.9, 26.3 -> 22.7, 26.6 -> 27.8, 71.2 -> 72.2, 21.2 -> 20.3. Deadline test, the two
  builds run in turn: free-running at 128, average 27.5 % -> 24.5 %, worst 48 % -> 43 %; paced at 128
  (13 runs before, 15 after), average 27.2-31.6 % -> 24.5-29.5 %, p99.9 45-50 % -> 40-45 %, worst 49-65
  % (STEREO PARALLEL's switch) -> 42-57 % (GAIN, PEAK REDUCTION); paced at 1024 (3 runs each), average
  27.8-28.1 % -> 25.8-26.0 %, p99.9 40-44 % -> 37-38 %, worst 50-54 % -> 50-55 % (POWER's switch in
  both). No block over, but in 3 of the 15 paced runs at 128 after (none of the 13 before), 110-210
  blocks over in the timed part's first half second, each taking about 4 times its own CPU time of
  the other runs: the plugin's work is the same every run (its hiss seeds are fixed), so the thread
  ran slow there, as the test's start did before a796723 (the test's, not the machine's; untouched).
  Service checks 14/15 with the same figures, SPICE suite the same figures (within 0.25 %), corners
  392 runs none unconverged, plugin test and host tests pass, auval passes. Left: the plan's two
  options (not bit-exact); the C library's exp, log1p and pow.
- 2026-11-30, the column solve and the hiss pairs (decided 2026-11-29; cpu, not bit-exact). The active
  ports' back substitution now runs by columns from the last (M_IA's rows updated as each value comes,
  so a row waits only for its last term), and the hiss's Box-Muller uses both values of each pair.
  The sound: against `build/la2a-golden-10`, the column solve alone differs at -162.6 dBFS at most
  (the last float bit: the same Newton iterations); with the hiss pairs the hiss is another random
  sequence (largest difference -77.3 dBFS, the hiss's own level) with the same level and spectrum
  (`idle` -96.48 -> -96.47 dBFS; 20-200 Hz -0.10 dB, 200-2000 -0.13, 2-8 kHz +0.05, 8-20 kHz +0.03).
  Golden renders now `build/la2a-golden-11`. The two builds timed in turn (% of a core at 48 kHz, three
  runs each, steady to 0.2): `idle` 7.6 -> 7.0, `sine-1k-20` 13.9 -> 12.7, `bass-bursts` 13.3 -> 11.2,
  `voice-heavy` 18.6 -> 17.7, `drums-overload` 24.1 -> 23.4, `peak-sweep` 15.5 -> 14.3; worst blocks
  about the same (drums-overload 62.7 -> 63.0). Mins/s rise where the column solve's extra
  instructions outweigh the hiss's savings (`voice-heavy` 3628 -> 3911, `bass-bursts` 2530 -> 2381), so
  they can't show this round. Paced deadline at 128: worst 47 %, none over (3 runs). Service checks
  14/15 with the same figures, corners 392 runs none unconverged, plugin test and host tests pass,
  auval passes. `la2abench golden` now makes its folder (it wrote nothing, silently, into a missing
  one). Left: the C library's exp, log1p and pow (about 20 % of the time; a polynomial set was no
  faster, Tried and dropped).
- 2026-11-30, the key list (?) leaves out the lines about playing keys, which the LA-2A doesn't have
  (host/PanelFrame.h's drawHelp, 23d1004). plugintest also snapshots the key list. Sound untouched.
- 2026-12-04, the level standard (RULES.md, decided 2026-12-04): GAIN starts at 50.97, where a -18
  dBFS input comes out at -18.00 dBFS (it was 0.73 dB under at 50); PEAK REDUCTION's 50 doesn't reduce
  that level. LEVEL stays +18 dBu, EBU R68 as the standard names it. plugintest checks unity at the
  default knobs. A saved session keeps its own GAIN; the A/B scenes set theirs.
- 2026-12-07, accuracy round 5, the hits. Heard in the A/B scenes at PEAK REDUCTION 100: a kick comes
  through where the real unit limits it. At each hit the real unit's gain falls about 10 dB within
  10-15 ms; the model's fell 0.3-1.6 dB and took 100 ms to follow, with 4 dB more reduction than the
  real unit just before the hit. The cause was the recordings' input level, which SignalTrain doesn't
  give and rounds 1-4 took as +18 dBu: at that level the model's 6AQ5A is at full swing wherever the
  cell reduces, so a hit can't light the panel any brighter than the level before it did. Fitted with
  the level free (0 dBFS = +0.8 dBu), the cell works well below the 6AQ5A's swing and a hit flashes
  the panel. With it the light law and the photocell come back inside their published ranges (b 95 ->
  63, gamma 0.90 -> 0.55, both held there), the EL lag goes (7.9 ms -> 17 us, as Sylvania has it), the
  pots' law is an ordinary log one (1.3 % -> 5.5 % at half rotation, GAIN with it), and the cell has
  its memory (the release to half 60 ms after a 0.1 s burst, 141 ms after 5 s; none before). Numbers,
  before -> after, the output's level fixed at the no-reduction excerpts' (rounds 1-4 fitted it over
  all of them, which hid 0.1 dB): envelopes 2.15 -> 1.65 dB rms, the 80 ms after each hit 2.98 -> 2.14;
  the Compress recordings, held out, 2.58 -> 2.29 (hits 3.30 -> 2.41). Each hit's gain swing in the A/B
  scenes (`tools/fit/onsets.py`), real / before / after: s3 at 100: 10.0 / 0.3 / 6.1 dB; s0 at 100:
  10.7 / 1.6 / 8.7; s1, s2, s4 at 100: 5.6-6.8 / 0.3-1.2 / 3.8-4.4; s3 at 70: 5.5 / 1.8 / 3.9; s0 at
  70: 5.0 / 2.7 / 5.8. Static curves 0.50, 1.24, 0.64, 1.12, 2.01 -> 0.38, 0.48, 0.25, 1.45, 2.78 dB
  rms at 40, 55, 65, 85, 100: better to 65, worse above, where a long loud passage is still reduced
  too little (above). Release 60 ms and 0.90 s -> 66 ms and 1.81 s (PEAK REDUCTION 70). 63 Hz at 6 dB
  of reduction: 2nd harmonic -54.6 -> -49.6 dBc, 3rd -38.5 -> -34.1 (Moore's reissues -47 to -71 and
  -32 to -34: la2afit's bound is theirs now, and it finds the setting that reduces 6 dB itself). Most
  reduction 21 -> 32 dB (+16 dBu in). CPU 17.7 -> 16.6 % of a core (`voice-heavy`), worst block 63 ->
  52 %. Service checks 14/15 (release 73 ms and 2.27 s), SPICE suite within 0.26 %, corners 392 runs
  none unconverged, plugin test and host tests pass, auval passes; golden renders
  `build/la2a-golden-12`. Defaults: GAIN 50.97 -> 29.75 (the same gain on the new taper), PEAK
  REDUCTION 50 -> 0 (50 now reduces a -18 dBFS input 7 dB, and the level standard is unity at the
  default knobs), LEVEL's range from 0 dBu (it was +4) so the A/B scenes can sit at the recordings'.
  What the checks missed: they compared averages (10 ms envelopes over whole excerpts, static curves),
  and a 6 dB miss lasting 60 ms at a few dozen hits moves an average by tenths of a dB. `la2afit` now
  scores the 80 ms after each onset and prints the hits' profile by PEAK REDUCTION, and
  `tools/fit/onsets.py` gives each scene's gain swing against the real unit's. And an assumed number
  (the level) sat in the fit for four rounds while the constants bent around it: b at 95 against a
  published 50-63 and a pot at 1.3 % were the signs.
- 2026-12-09, ux: the editor at rest. In OUTPUT the needle followed the hiss by about 0.0002 px at
  its tip, and every change repainted the whole panel, 30 times a second with nothing to see. Now a
  control's change repaints the panel, a needle move of a twentieth of a pixel or more only the meter's
  face, and anything less nothing. The plugin test checks both meter modes hold still at rest. Sound
  unchanged (the editor only).
- 2026-12-12, accuracy round 6, the bass. Heard in the A/B scene at PEAK REDUCTION 100 (s3): the real
  unit's attacks come through where ours don't. Per hit the model was already letting more through at
  the kicks (onsets.py), so the measure was looking at the wrong hits: the ones that differ are the
  snare and cymbal after a bass line. Split by how bass-heavy the input is, every PEAK REDUCTION 100
  excerpt showed it: ours reduced the bass-heaviest quarter of the frames 2-5 dB more than the real
  unit and the bass-light quarter 0.5-2 dB less, so a hit after a bass line started from a gain 3 dB
  too low; at PEAK REDUCTION 40 the split is gone, so it is the side chain, and its circuit is flat to
  30 Hz. An EL panel lights once each half cycle, so it gives less light at low frequencies; the cell
  now shelves the voltage its light law sees below a corner (core/t4.h; fitted: 100 Hz, depth 0.64, so
  50 Hz lights it as a 1 kHz tone 5 dB quieter would), and the fit moved the rest with it (the level to
  +2.2 dBu, PEAK REDUCTION's taper to 5.7 %). `la2afit --report`: envelopes 1.65 -> 1.04 dB rms, hits
  2.14 -> 1.50, the Compress recordings (held out) 1.85 -> 1.42; static curves 2.78 -> 1.62 at 100,
  1.45 -> 0.57 at 85, 0.48 -> 0.14 at 55, 0.25 -> 0.66 at 65; the plugin's own renders of the 15 A/B
  scenes 1.41 -> 0.93 (s3 at 100: 1.81 -> 0.72), its kicks' gain swing 6.1 -> 8.5 dB (the real unit's
  10.0). Release 59-65 ms to half (manual about 60); 63 Hz's 2nd harmonic -46.9 dBc, 0.3 dB over the
  reissues' highest. CPU: none measurable (3773 Mins/s against 3777). Check set as in the budget; the
  A/B scan's low-band flags as before (658 cells against 676).
  Also found on the way, in the shared player (3a2e9b99): at a 48 kHz output Lemus AB fed the 44.1 kHz
  input to the plugin unconverted, so ours played 9 % fast against the recording.
  The lesson: a hit's attack is decided by the gain before it, and a per-onset median over the input's
  biggest steps is mostly kicks; splitting the frames by spectrum (how bass-heavy) found in minutes what
  four per-hit measures missed. `tools/fit/onsets.py` measures hits; `tools/fit/bass.py` (new) splits
  the frames by spectrum, the check for what a passage does to the hits after it.
- 2026-12-13, the bar's LEVEL is the RAT's INPUT (decided 2026-12-13: a new kind of bar control needs an
  OK first). A gain in front of the unit, -12 to +24 dB, default 0, gliding over about 10 ms; the output
  isn't made up for it, and 0 dBFS stays +18 dBu at the jacks. Bit-exact against `build/la2a-golden-13`
  at the default; corners 392 -> 428 runs (36 at INPUT +24), none unconverged; the plugin test (INPUT
  +12 dB: 12.00 dB louder out at PEAK REDUCTION 0, 8.5 dB at 60) and auval pass. The A/B scenes carry
  the recordings' level in their input files (-15.8 dB) and output (gainDb +15.8): the fitted +2.17 dBu
  in place of LEVEL's +2.0 step, within 0.12 dB of round 6's renders.
- 2026-12-13, accuracy round 7, the cell's speed. Heard in the A/B scene at PEAK REDUCTION 100 (s3,
  13.2-13.9 s, a snare roll): the real unit is much brighter. Each hit takes its gain to -13 dB and
  it is back at -6 dB before the next, 60 ms later, so the cymbals under the roll come through
  between the hits; ours sat near -10 dB throughout (-10.3 at the hits, -9.5 between). A cell a third
  faster at the same steady state (the free carriers' lifetime 27 -> 18 ms) gave the gaps back and
  fitted the recordings better, but its 63 Hz 2nd harmonic went to -43.5 dBc, past the reissues'
  -47.3 (Moore), which held every refit at round 6's speed. The cause: the 6AQ5A drives the EL
  panel 0.5 dB harder one way than the other, and the light law, as steep as it is, made 40 % more
  light in one half cycle than the other, a ripple at the signal's own frequency. A real panel's
  phosphor conducts through insulating layers, so what one half cycle moves the next brings back:
  the panel's charge (core/t4.h, elCharge) evens its half cycles out within milliseconds. With it,
  every constant refitted, with the gain's movement from hit to hit in the error (`la2afit
  --fast-weight 4`: the 5 ms gain less its 100 ms average) and the release to half anywhere in UA's
  40-80 ms (`--half`; the Teletronix manual's "approximately 0.06" sits inside it): envelopes 1.035 ->
  0.958 dB rms, hits 1.497 -> 1.391, movement 0.498 -> 0.402; the Compress recordings (held out)
  1.420 -> 1.441, their movement 0.453 -> 0.372; the plugin's renders of the 15 A/B scenes 0.93 ->
  0.85 (s3 at 100: 0.71 -> 0.64); in the roll the gaps -41.5 -> -40.6 dB (the real unit's -40.4) and
  the swing in 3-12 kHz 4.4 -> 5.9 dB (8.1); the hits' profile at 100 -1.3/+0.8 -> -1.0/+0.3 dB
  (before/first 5 ms). 63 Hz: 2nd -46.8 -> -54.0 dBc, 3rd -33.0 -> -31.3 (0.4 dB over the reissues'
  highest). Release to half 59/65 -> 80/49 ms (after PEAK REDUCTION 70/100's tone; the service
  check's 61 ms). Static curves 0.65 -> 0.62 dB rms over five settings: 100 1.62 -> 0.80 (a long loud
  passage now reduced as the real unit's), 65 0.66 -> 0.98 and 85 0.57 -> 0.91 (the gaps after loud
  passages hold too much). Recordings' level +2.2 -> +2.9 dBu, PEAK REDUCTION's taper 5.7 -> 6.0 %.
  CPU: 3773 -> 3783 Mins/s (17.2 % of a core). Check set as in the budget: golden renders
  `build/la2a-golden-14`, service checks 14/15, SPICE suite, corners 428 runs, plugin and host tests,
  auval. The A/B scenes at the new level (gainDb +15.1).
  The lesson: when the fit won't take a better fit of the recordings because a side measure says no,
  find what in the model makes that measure; here a voltage-only light law made a distortion a
  real panel can't, and that distortion held the cell slow. Measuring at a hit's own timescale needs
  zero-phase bands over whole windows: 2 ms frames showed gains above the unit's own.
- 2026-12-13, accuracy round 8, PEAK REDUCTION's taper and the release. The plan's item: gaps after
  loud passages holding about 1 dB too much at 85-100, and 65 reduced too much throughout (the static
  curves). At 65 it was the pot: across all 12 Limit settings from 40 to 100 the loud-level error ran
  too little at 40-50, too much at 60-85, too little at 90-95, the shape of a log law against a
  segmented track. Everything after the pot sees its share of the input, so the rotation at which the
  model's static curve matches each recording gives the real pot's share there (`tools/fit/knob.py`,
  new): a track of three films with a dead zone (la2a.cir; the j law takes five values now,
  core/circuit.h), within 0.31 dB rms of the settings 40-95 against the log law's 1.57. The cell refitted with
  it (the taper no longer fitted): bimolecular recombination 40 times round 7's, the rest within 10 %.
  Envelopes 0.958 -> 0.855 dB rms (the taper alone: 0.893), hits 1.391 -> 1.326, movement 0.402 ->
  0.387; the Compress recordings (held out) 1.441 -> 1.307, hits 1.68 -> 1.57; the plugin's renders of
  the 15 A/B scenes 0.85 -> 0.76 (PEAK REDUCTION 40 and 70 the most: s0 at 70 0.58 -> 0.35, s3 at 40
  0.94 -> 0.59; s3 at 100 0.64 -> 0.66); s3 at 40's bass +1.6 -> +0.9 dB. Static curves over 12
  settings 0.84 -> 0.63 dB rms: 40-70 0.07-0.38 (65 0.98 -> 0.24), 75-100 0.6-1.2. The release after
  loud passages: under a dB, its sign depending on the passage (above; Tried and dropped). 63 Hz: 2nd
  -54.2, 3rd -31.4 dBc. Release to half 80/49 -> 75/40 ms (PEAK REDUCTION 70/100's tone; the service
  check's 73 ms). Recordings' level +2.9 -> +3.0 dBu. CPU: 3783 -> 3841 Mins/s (17.6 % of a core).
  Check set as in the budget: golden renders `build/la2a-golden-15`, service checks 14/15, SPICE suite,
  corners 428 runs, plugin test (INPUT's check now asks for 1 dB more reduction at PEAK REDUCTION 60,
  not a fixed 3: the new taper drives 60 less), host tests, auval, paced deadline. The A/B scenes at
  the new level (gainDb +14.97).
  The lesson: a 100 ms window of percussive audio is measured by the hit inside it, so a static
  curve's low end says little about the gaps between hits; check a release at 10 ms. And a pot's
  taper can be measured from one unit's recordings at several settings, given a model of what follows
  the pot: fit the rotation, not the cell.
- 2026-12-13, accuracy round 9, the panel's brightening. The plan's item: the hits at PEAK REDUCTION
  100. Freed of the 63 Hz distortion and release limits, refits got no better at them (Tried and
  dropped). What the hits shared was their spectrum: at 100, frames whose input is mostly above 3 kHz
  were 0.8-1.0 dB less reduced than the real unit's, the rest within 0.2 (s1's hit at 264.1 s, mostly
  above 3 kHz, 2 dB short for 30 ms). An EL panel lights once each half cycle, so it brightens with
  frequency until its phosphor saturates (Sylvania); the model's light was flat above its low shelf.
  In a feedback limiter that hardly moves the static curve, but it acts in full at a hit. Now a high
  shelf on the voltage the light law sees (core/t4.h, elHfCornerHz, elHfGain; fitted: 3.0 kHz, +2.1
  dB, about twice the light), the rest refitted (`la2afit` fits it by default; `--hf-held`, and
  `--lf-weight` for trials). Envelopes 0.855 -> 0.830 dB rms, hits 1.326 -> 1.294, movement 0.387 ->
  0.379; the Compress recordings (held out) 1.307 -> 1.261, hits 1.571 -> 1.516; the HF frames at 100
  0.8-1.0 -> 0.0-0.4 dB; the plugin's renders of the A/B scenes 0.76 -> 0.73 (s3 at 100 0.66 -> 0.55);
  the swing at each hit, summed over the 15 scenes against the real unit's, 12.8 -> 10.1 dB (one hit
  set; s1 at 100 5.0 -> 5.7, real 7.7; s4 at 100 7.9 -> 7.4, real 8.1). Static curves 0.63 -> 0.62 dB
  rms over 12 settings. PEAK REDUCTION's taper re-measured on the new cell: within 0.27 dB rms, kept.
  63 Hz: 2nd -53.4, 3rd -31.5 dBc; 1 kHz 3rd -37.5 (unit 4: -37.4, the cubic kept). Release to half
  75/40 -> 81/39 ms (PEAK REDUCTION 70/100's tone; the service check's 79 ms). Recordings' level +3.0 ->
  +3.7 dBu. CPU: 3841 -> 3838 Mins/s (17.1 % of a core). Check set as in the budget: golden renders
  `build/la2a-golden-16`, service checks 14/15, SPICE suite, corners 428 runs, plugin and host tests,
  auval, paced deadline. The A/B scenes at the new level (gainDb +14.27). Also found: SignalTrain's
  COMPRESS position does under half what shorting R7 does here (LIMIT / COMPRESS above), so their
  Compress recordings test UA's switch; that item waits on data.
  The lesson: when a gap survives every refit, sort its frames by what the input is like (level,
  spectrum, what came before): here the misses lined up with the input's top octaves, which no envelope
  or static curve shows in a feedback limiter.
- 2026-12-13, CPU round 3. A profile (`sample` on `la2abench time`) after accuracy rounds 6-9: the cell
  (core/t4.h: the shelves, the panel's charge, the carriers) is 0.2 % of the time; the rest is the
  circuit's solve as CPU rounds 1 and 2 left it (the LU factor 15 %, Newton's loop with the devices'
  laws inlined about 33 %, matrix-vector products 13 %, the C library's pow, log1p and exp 15 %). No
  bit-exact change is left there (CPU round 2); a faster pow, log1p and exp wouldn't be bit-exact,
  and at 17.1 % of a core against the 22 % budget there is no case for asking. Paced deadline: 27 %
  on average, worst 46-50 %, none over, for round 8's cell and round 9's alike on the day.
- 2026-12-13, UX round 2, after the bar's INPUT (c22601e9) and the meter's repaint (6cbf41aa). Walked
  CONTRIBUTING.md's list: INPUT does what the RAT's and the Aphex 104's do (tooltip, click to set,
  drag, Shift for a tenth, the wheel's step, double-click to 0 dB, its key-list line), the key list's
  common lines are host/PanelFrame.h's, the bar's order (INPUT, R37, R3, STEREO PARALLEL, LIMIT, the
  status, ?) reads in the snapshots (`la2aplugintest DIR`: view.png, view-help.png); a load is warm,
  POWER boots, a session reopens INPUT with the rest (plugin test), the window reopens with the
  machine's editor (host tests). The forum since UX round 1: no report that applies here (a VST3
  bundle not found on three drum machines, an HR-16 artwork file). No change; every item holds.
- 2026-12-15, UX round 3, the view made more like the unit. The bar had four pills for the rear's
  settings (R37, R3, STEREO PARALLEL, LIMIT), which the unit has on its back. Now:
  - **REAR**, a view of the back drawn from serial 286's straight photo (docs/panel.md, "The rear"),
    flat: the fuse, the filter can, the power transformer and cord, the type plate, the maker's plate
    (artwork place `rear_maker`), TB2 and TB1 with the wired terminals' lugs, the tubes' ends, R3, the
    cans. R3 and R37 are screwdriver pots (drag or scroll, double-click: as shipped; R37's FLAT is
    fully clockwise), TB2-6 takes the stereo link's wire on a click, the COMP / LIM toggle sits in
    J1's place. R37 and the switch are hidden on #286, so they are placed from serials 1560 and 425.
    The bar: INPUT, REAR, the status, ?.
  - **The knobs** at their measured size (31.1 mm; they were drawn at 62 %), knurled, domed, with
    the white pointer line; the scales' numbers in URW Gothic Demi at their measured 4.2 mm.
  - **The meter's face** remeasured: the arc 43.06 mm from (241.54, 95.83) (it was drawn through the
    numbers, 45.2 out), each mark's angle read off the face, the percentage dots and their numbers,
    the minor marks, each number's ink box. The needle follows the marks (the face's scale crowds at
    the low end, which the straight law missed by up to 6 degrees at -5 VU). The bevelled bezel and
    the paper in serial 425's colours (#286's bezel is a replacement).
  - **The legends** re-measured by pixel: their capitals are 3.1 mm tall (round 1's eye readings had
    3.8-4.5), their strokes 0.18-0.22 of that, so URW Gothic Demi instead of Book. The artwork places'
    boxes are now their marks' measured ink (the maker's stripes and the meter logo's lower stripe had
    been left out, so a file fitted to them sat up to 2.6 mm off).
  - **The rear, a second pass** (the first looked flat and toy-like): its colours brought to the
    front's exposure (the plate was 1.2 times too dark), the metals' textures (the plate's brushed
    grain, the filter can's spun end, T4A's can), the power transformer drawn as its parts (frame,
    straps, core, bells; it was one block), the tubes' ends as the 6AQ5 measures (skirt, lip, inside,
    glass, tip; they were black holes), the cans' rounded corners and lips, the mains cord curving out,
    the fuse's scalloped cap, and UTC's embossed mark on the cans (artwork place `utc`).
  Bit-exact against `build/la2a-golden-16` (the core is untouched); plugin test (with REAR snapshots:
  `view-rear.png`, `view-rear-set.png`) and host tests pass; auval passes.
- 2026-12-15, ux: **no model name drawn on the rear.** LA2A, stamped in the type plate's TYPE field, is
  left for the user's artwork (`rear_model`), as the front's MODEL LA-2A is; the place is the box the
  view drew it in.
- 2026-12-15, the first Windows build: `M_PI` (MSVC has none) is a constant of our own now, and the
  solvers' counters were `long`, 32 bits there, so the steps of linear mode would have wrapped after
  hours of playing: `int64_t`. Bit-exact against `build/la2a-golden-16`. The ship gate's grep for `long`
  had looked at the plugin's code and not the core's.
- 2026-12-15, the ship gate's checks (common_gotchas.md). Two failed and are fixed:
  - **NaN and infinity in** reached the circuit and left the output NaN for good. A host's NaN or
    infinity is now silence at the top of `processBlock`, and the plugin test feeds 0.3 s of NaN,
    +inf and -inf mid-tone: the output is finite and the same, sample for sample, as with the stretch
    silent.
  - **Allocation in the audio thread** (round CPU 1 had left POWER, STEREO PARALLEL and the lockstep's
    split allocating, "on a user's action"): POWER on 50 allocations, TB2-6 joined 56 and parted 50,
    the sides parting 3. `solveDc`'s working vectors and its level now live in scratch kept between
    solves (not copied with a circuit), and `factor`'s working matrices are sized as a level is built
    rather than at its first factor (a pair that hasn't run, or a unit copied from another, sized them
    in the audio thread): none now. The plugin test counts allocations in `processBlock` while every
    control moves, the sides part, TB2-6 joins and parts, POWER cycles, and it sleeps and wakes.
  - The host test's artwork check still expected three places; UX round 3 added `rear_maker` and
    `utc` (its "host tests pass" had missed this one): five now.
  The rest hold: typed text (the plugin test's round trip), INPUT is a released bar control (the
  RAT's), POWER from cold times the cathodes' warm-up, the paced deadline (128: 21.9 % on average,
  worst 53 % on GAIN, TB2-6 39 %, none over; 1024: 23.5 %, worst 47 %, none over), the panel at rest
  redraws nothing (`lemustest_fx --idle`), the host's stopped-panel check (`lemustest_la2a`), no
  `long` in the plugin's code, the core under gcc's libstdc++ (`-fsyntax-only`), the VST3's signature.
  Bit-exact against `build/la2a-golden-16`; corners 428 runs, none unconverged; plugin test (48
  checks), host tests and auval pass.
