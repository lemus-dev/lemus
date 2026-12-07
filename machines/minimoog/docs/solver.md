# The filter board's Newton: the sparse nodal solve

The vcf partition of `filter.cir` (the MIXER and control sum, the expo converter Q26/Q28, the ladder
Q2-Q30 with its bias string, the buffer Q5-Q8 and the emphasis loop: 73 MNA unknowns, 15 states, 32
BJT ports) costs 1.6 us a step while the solver stays in linear mode, but driven hard (a loud, bright
oscillator into the mixer, the Minimoog's normal overdriven sound) every step is a full Newton solve:
2.2 iterations and 8.1 us a step at 192 kHz, 150 % of a core for that partition alone. Most of it was
the dense port algebra: factoring M = I - F G over up to 32 active ports (3.5 us, 1.16 times a step)
and solving with it (0.93 us, 2.2 times a step).

`Circuit::setSparse(true)` (`core/circuit.h`; "The sparse Newton" in `core/circuit.cpp`) does the
same Newton iterations on the sparse nodal system instead. The Board turns it on for the vcf and vca
partitions; `MOOG_SOLVER=dk` turns it off (A/B), and `minimoogcircuitrun` takes `MOOG_SOLVER=sparse`.

## Method

The DK solver's Newton step on the port voltages is M dv = r, M = I - F G', with G' the devices'
Jacobian blocks (the columns `factor()` counts as inactive zero) and F = -V S^-1 V^T, S the step
size's MNA matrix with the capacitors' companions and V picking each port's plus minus minus node. By
the Woodbury identity M^-1 = I - V (S + V^T G' V)^-1 V^T G', so

    dv = r - V z,   (S + V^T G' V) z = V^T G' r,

the nodal Newton system with the devices stamped. Its right side lives on the devices' nodes and only
their z is wanted, so the network's other unknowns are eliminated once per step size (when the
matrices are built), leaving Y = S_DD - S_DL S_LL^-1 S_LD on the devices' nodes; nodes a grounded
source holds (the rails, the inputs) drop out (their z is 0). Each Newton factorisation is then of
K = Y + the device stamps:

| | unknowns | K's nodes | entries after fill | multiply-adds a factorisation |
|---|---|---|---|---|
| vcf | 73 | 25 | 165 | 304 (the dense one: up to 32^3/3 = 11000, and 2000 for its columns) |
| vca | 54 | 25 | 125 | 184 |

K is factored without pivoting in a fixed order worked out once from the pattern (minimum degree,
ties to the node with the shorter chain of eliminations before it: the ladder is taken from both
ends, 13 dependent steps instead of 17), its entries packed, each pivot's updates a precomputed list,
unrolled for the row lengths that occur. A pivot under 1e-9 of its column falls back to a dense
factorisation with partial pivoting for that once (none in the test set's 4.5 million). The
factorisation solves its own iteration's step as it goes (the forward substitution in its pivot
loop); the chord iterations after it run two flat passes over the factors (`spRowPass`).

Everything that decides the iterates is the dense solver's: the residual (F i over every current),
which device columns count as active (`factorSparse` reproduces `factor()`'s test, with cheap bounds
before its search: F's entries at the rows where a column peaks, and a lower bound from F's two
columns' smallest singular value), when to factor afresh (the chord method), the junction limiting,
the convergence tests, linear mode, substeps and edges, the DC solve. So the sparse solve follows the
dense one's iterations to rounding. That matters: the dense solver's results are only as exact as its
1e-5 V tolerance (tightened tenfold over the whole board, the hard case's output moves by 0.1 mV
RMS), and a different but equally valid sequence of iterations (another predictor choice, a column
counted otherwise) lands somewhere else within that.

Smaller changes made with it, in both modes and exact (the dense mode's output is byte-identical
to the solver before them): Newton's convergence maxima four at a time, the step's column products
in one pass for up to 32 rows, the outputs and next states in one product (an odd last row no longer
alone), the transistors' equations shared by `deviceEvalRaw` and the sparse mode's device pass
(`bjtEval`, which walks a list of transistors instead of dispatching on each model).

## The test set (`minimoogsolvercheck`)

`tools/solvercheck` renders each case on two Boards, `MOOG_SOLVER=dk` and `sparse`, and compares the
vcf's output (o) and the board's (out, HIGH OUTPUT) sample by sample in double precision. 38 cases at
44.1 and 48 kHz hosts (176.4 and 192 kHz inside):

- the two measuring cases (`hard`, at both rates; `light`);
- sawtooth and square at three pitches (32' low F, 8', 2' high) and three levels (0.2, 0.6, 1), with
  EMPHASIS 0, 7.5 and 10 and CUTOFF 0, 0.35, 0.7 and 1 stepped through them;
- the mixer fully driven (three oscillators at full level, detuned, and the noise) at CUTOFF 0, 0.5
  and 1, each at EMPHASIS 0, 7.5 and 10;
- self-oscillation with no input, CUTOFF low and high;
- contour sweeps (AMOUNT full, the filter contour's attack and decay to a low sustain, released) at
  EMPHASIS 0, 7.5 and 10, a fast one on a loud square, and keyboard tracking over two notes.

Every counted case is within 1e-6 of its range: the largest RMS difference 8.0e-9 V
(`mixer-full-e10.0-c0.50`, out), the others 1.5e-11 to 6.4e-9 V; the largest single sample 6.0e-8 V;
the largest RMS per range 2.3e-7 (a closed filter's 4 mV of output). The tool prints the table. The
dense mode against the solver before this work, on the same cases: the same to the bit.

`--spread` adds, per case, the dense solver against itself with FILTER CONTROL at 1e-12 V instead of
0 (a nudge only the vcf sees): how far the case's result is defined at all. It comes out the size of
the two solvers' difference throughout (`hard` 2.2e-11 V both, `light` 2.2e-10 and 2.4e-10, the 2'
square at EMPHASIS 10 and CUTOFF 1 2.0e-7 against 1.5e-9).

One case is chaotic and is shown but not counted: the fast contour sweep on the loud square at
EMPHASIS 8.5 (`contour-fast-sq-e8.5`), past the regeneration's onset at 7.75, where the filter's own
oscillation runs against the square. It amplifies any difference a millionfold within 0.2 s: the
sparse solve against the dense one 3.4e-6 V RMS (1.1e-6 of the range), the dense one nudged as above
6.8e-7 V, the dense one with its vcf residual scaled by 1 + 1e-15 at every iteration 3.1e-5 V. No
arithmetic that rounds differently, the same solver built otherwise included, matches it closer.

## ngspice

`tools/spice/compare_circuit.py` on the whole `filter.cir` (60 ports; the sparse solve on 59 of its
128 unknowns), 192 kHz, 20 ms, in both modes: a 200 Hz 1 V sine into osc1 with the loudness contour
stepping to 5 V at 2 ms, pin 10 at 5 V and EMPHASIS 5 (o within 0.503 % of its range, out 0.185 %),
and a 1.5 kHz 4 V sawtooth at EMPHASIS 7.5 and CUTOFF 0.8 (o 7.95 %, out 8.55 %: the solver's own
agreement with such edges): every figure the same to the printed digit in both modes, and the two
modes' outputs within 2e-9 V of each other.

## Speed

`MOOG_PROFILE=1 minimoogrender out.wav --seconds 1 --note 40,0.02,1 --set range1=5 --set cutoff=1
--set lsustain=1` (hard) and `--note 12,0.1,1 --set cutoff=0.6 --set emphasis=0.5` (light), Apple
Silicon with other work running: the least of 7 runs, the solver before this work against the sparse
mode, seconds for one second of audio.

| case | vcf before | vcf after | | vca before | vca after | |
|---|---|---|---|---|---|---|
| hard, 48 kHz (192 kHz) | 1.556 (8.1 us/step) | 0.375 (1.95 us) | 4.15x | 0.887 | 0.335 | 2.65x |
| hard, 44.1 kHz (176.4 kHz) | 1.444 | 0.344 | 4.2x | 0.820 | 0.310 | 2.65x |
| light, 48 kHz | 0.216 | 0.185 | 1.17x | 0.236 | 0.161 | 1.47x |

The whole board: hard 2.75 s of CPU for a second of audio before, 0.98 after; light 0.57 and 0.46.
Both modes take the same 2.20 Newton iterations a step (vcf, hard) and 2.99 (vca). Moving a control
(a rebuild) costs the same: vcf 105 us, vca 37 us before and 41 after.

Where the vcf's 1.95 us a step go now, from sampling: the devices' currents 24 % (libm's exp, 2.2
times a step), the factorisations with their steps 37 %, the chord solves 12 %, the residual's F i
12 % (reused when a step starts from the last one's currents, most steps), the step's products and
the rest 15 %.

`oscctl.cir` stays on the dense solve: driven hard it is in linear mode for all but a handful of
steps (0.14 us a step), so there is nothing for this to win. Tried and dropped, no faster here: an
inline or NEON exp (within an ulp of libm's), Accelerate's vvexp, the exps batched out of the device
equations, F i through a dense Y^-1 on the nodes, the triangular passes accumulating in memory, in
fixed four-term chunks or in runs of equal rows.

Left: what remains is spread thin (libm's exp, the factorisation's chain down the ladder, the dense
F i). Plain Newton (`MOOG_PLAIN=24` or `100`: a fresh factorisation every iteration) takes the vca
from 3.05 to 2.44 iterations a step driven hard, but the whole board's time moves within the runs'
spread (2026-10-26), so the chord method stays.

**Linear mode's threshold** (2026-10-26). Between full-Newton runs a partition linearises itself and
steps on the linearisation, with rank updates as devices leave their windows. A run longer than
`kLinPays` samples counts as paying for its linearisation and earns a quick return. At 16, three
oscillators at full VOLUME with EMPHASIS 10 cost 127 % of a core: the vcf (77 nodes, 32 ports)
linearised 16,800 times in 3 s, about 80 us each (40 of its Newton steps), for runs of about 20
samples that took 2.2 rank updates a step (3.4 us a linear step against 2.0 us for Newton's). At 48
the vcf stays on Newton there. The whole board, least of two runs, seconds of CPU for 3 s of audio:

| kLinPays | held note | hard | 3 osc, EMPHASIS 10 | filter contour run | osc 3 sweeping the filter | noise sweeping it | PHONES to EXT |
|---|---|---|---|---|---|---|---|
| 16 | 1.61 | 2.79 | 3.83 | 3.10 | 1.93 | 3.03 | 2.11 |
| 48 | 1.39 | 2.65 | 2.35 | 2.63 | 1.58 | 2.58 | 1.90 |
| 64 | 1.51 | 2.74 | 2.42 | 2.77 | 1.59 | 2.63 | 1.90 |
| 96 | 1.39 | 2.69 | 2.48 | 2.61 | 1.65 | 2.74 | 2.02 |
| 128 | 1.47 | 2.77 | 2.56 | 2.91 | | | 3.57 |

## Samples that don't converge (`minimoogcorners`, 2026-11-17)

Every iterative solve on the board counts the ones that don't converge (`core/solver_stats.h`:
`Board::solverStats`, the processor's `solverStats()`), and `tools/corners` (`minimoogcorners`)
renders the controls' extremes and fails on any of them. An unconverged sample is silent in every
other check: on the SH-101 one turned the filter's self-oscillation into white noise.

- **A circuit's sample** (`Circuit::step`, every block): Newton (40 iterations; 8 for the trial
  step of a circuit with a comparator), then the sample in quarters, sixteenths and 64ths
  (`advanceSplit`), the comparators softened at the 64ths. A sample that failed all of it was taken
  as it stood (the failed part not advanced) and counted in `Stats::failures`, which nothing read.
  Now it is done again from its start (`Circuit::retry`, as the TR-909's solver): in 64ths with
  damped Newton (a step that doesn't lower the residual halves the next, down to 1/1024; 400
  iterations, a fresh factorisation each), a 64th that still fails split into 256ths and 1024ths,
  then the whole sample in 256ths and in 1024ths. Only a sample that fails that too is taken as it
  stands and counted. Every sample that converged before is computed as before, to the bit;
  `MOOG_NORETRY=1` brings the old behaviour back.
- **Operating points** (`Circuit::solveDc`: Newton, then gmin, gain and source stepping and softened
  comparators): one that fails leaves its block as it was. Counted (`Stats::dcFailures`); the
  callers ignore the result.
- **The filter board's cut at a reset** (`Board::reset`): the vcf and vca partitions' operating
  points passed back and forth, four rounds, unchecked. Each round moves the cut about 70 times less
  than the last (2.83 V, 39 mV, 0.54 mV, 7.4 uV, then 0.1 uV): now four rounds at least and on while
  one moves it by 10 uV (the Newton tolerance), up to 16, counted if not (`cutFailures`). It stops
  at four.
- **The oscillators' events** (`Vco::tick`, not a solve): up to 64 a sample (trips, folds, the
  rectangle's edges, the dead time's end), the rest of the sample dropped past that; counted
  (`vcoOverflows`). A sample holds a few.
- **The rectangle's Schmitt trigger** (`VcoShape::build`, once at start-up): `oscshape.cir` has no
  capacitance, so past each threshold the state the trigger was in stops existing (a fold) and
  Newton from it doesn't find the other state at any step size, retries included: 3 and 4 steps of
  the slow sweeps went unconverged and the flips were seen late, the thresholds 1.35 mV (falling,
  0.0004 V) and 0.9 mV (rising, 0.4162 V) past the folds. Such a step is now the operating point,
  the only one past the fold: 0.00175 and 0.4153 V (the sweep's 0.45 mV steps; the header's
  defaults, 0.002 and 0.415, agree). The oscillators use the falling one: a rectangle's falling edge
  comes 1.7e-4 of a period earlier. The circuit's retry is off there (`Circuit::setRetry`): it
  can't help, and cost 10 ms at start-up.
- Not deciding a sample's result: linear mode's windows (`deviceWindow`, e^u - 1 - u = q for the
  window's edges: Newton on a convex, monotone function, at most 7 of its 12 iterations, residuals
  3e-13 relative; for q >= 3 six rounds of a contraction, 1.7e-5 relative, nanovolts at the edge),
  and linear mode's rank updates (two rounds of up to four devices, then Newton's step).

What the corners found (716 renders: 307 cases at 44.1 and 48 kHz, 34 of them at 32, 96 and 192
kHz too, where the board runs at 8x, 2x and 1x; 43 s on 16 threads). Before: every render failed,
as the Schmitt trigger's 7 unconverged steps count in every board. Past those (`MOOG_NORETRY=1`),
35 failed: the contour generator (`contour.cir`, at the host rate) at a trigger, one sample in 6
cases at 44.1 kHz and 1-67 in 29 at 32 kHz, where a failed sample put the next 32 into quarters that
failed too and the contours stood still for about a millisecond (an envelope step -41 dB under the
note in the 20 ms after it, -55 dB over the render). Now every such sample converges in its retry
(250-650 Newton iterations; 6 retried at 44.1 kHz, 90 at 32, none at 48, 96 or 192). The ladder at
full EMPHASIS and the top of CUTOFF, with the keyboard and the contour pushing it past 30 kHz, holds
its self-oscillation as a tone at every rate (median flatness 0.05 at most; the MS-20's KORG35 had
0.44-0.48 before its holds): the board takes shorter steps in 0.01-0.02 % of its steps there and
never in the MS-20's pattern (no holds were needed). No operating point, cut or oscillator
overflowed. A crippled solver (3 Newton iterations, quarters only, no retry) fails all 716.

The flatness check doesn't apply everywhere (`tools/corners`, `Case::unflat`): noise in the mixer
or the modulation, the PHONES-to-EXT cable, contours at 0 (each note a 3 ms click), and oscillator 3
sweeping a self-oscillating filter (EMPHASIS 9) at an audio rate with a triangle or sawtooth while
oscillators 1 and 2 drive it. That last one measured 0.3-0.5, and it is the circuit, not the solver:
over a 0.68 s window it stays 0.3-0.45 at a 1e-8 V tolerance, without linear mode, and at 32, 96
and 192 kHz; with nothing driving the filter it is periodic (0.005 over that window), driven it
isn't: a forced self-oscillator. At EMPHASIS 7, under the oscillation, the same modulation is
checked and passes (0.10 at most).

## A converged sample on the wrong side: the contour generators (2026-11-24)

Converged isn't right. The contour generators (`contour.cir`, at the host rate) are two R-S
flip-flops on shared nodes: the +9.3 V rail (Q26's follower), `t1` and `vtrig` (the set through C1
and C4), `rst` (the reset through CR1 and CR8). At a few exact settings a key left one contour at
rest: the note silent (the loudness contour) or its filter sweep missing (the filter's). Every solve
converged; the step's equations have a root with the other flip-flop switched too, and the solver
found it. Three ways in, each seen in a trace (`--probe contour@NODE`, `MOOG_TRACE`):

- **A chord step thrown wide.** At the filter contour's peak (its flip-flop resetting, the decay
  switch Q7 taking a 0.2 A spike with DECAY at 0) the first iteration, on the last step's
  factorisation, raised the residual 300 times; plain Newton from there converged with the loudness
  flip-flop reset. With plain Newton everywhere (`MOOG_PLAIN=1000`) that key sounded, but at 88.2 kHz
  a fresh step blew up as well.
- **The trapezoidal rule ringing.** The flip-flops' collector-base stand-ins (10 pF into 10k, 0.1 us)
  are far below a step: the rule's factor for them is -1, a mode that alternates sample to sample,
  undamped. After the loudness peak at DECAY 0 its flip-flop went off, on, off on three samples, and
  the filter's fell over in between.
- **One switch inside a 22 us step.** A flip-flop switching regeneratively within one step is
  resolved in a single solve, the other flip-flop's state decided by that solve as well.

The fixes, the contour's circuit only (`Circuit::setGuarded`, on in `Board`):

- **Newton guarded:** a chord step that raises the residual is undone and taken again on a fresh
  factorisation; a fresh step that raises it more than 10 times is halved, up to 8 times. (A strict
  line search, halving any rise, stalled Newton on its way into a junction's knee, where the
  residual rises before it converges: renders at 22.05 kHz ran 100 times slower.)
- **The stand-ins by backward Euler** (`CQ1_be` and the others; a capacitor named `..._be`).
- **The junctions watched:** a sample in which any of the circuit's junctions switches (moves 0.3 V,
  conducting at one end), or whose trial step takes more than 8 iterations, is done again in
  sixteenths, as a comparator's flip is.
- **On the sparse nodal solve** (`Circuit::setSparse`, as the filter board's; `MOOG_CONTOURSOLVER=dk`
  the dense one): the sixteenths of a switch's sample cost a fifth of the dense solve's. The two
  aren't within 1e-6 of each other here, as they are on the filter board (`minimoogsolvercheck`):
  whether a sample is done again in sixteenths turns on its rounding, and a contour's peak moves by
  up to 1e-3 of its range with it (the peak's spread across rates was 7e-3 before).
- **Two steps a sample at 22.05 and 24 kHz** (`Board::prepare`): at 42 us a step two keys in 22,624
  stayed at rest even so.
- **A failed 64th split on** (2026-11-29, cpu 5; `docs/improvements.md`): where the flip-flops
  regenerate, a 64th (0.33 us at 48 kHz) is about their own time constant (cob into 10k, 0.3 us),
  and Newton failed on it, so about one key in eight went to the retry and the 32 quarter steps after
  it. A smallest step that fails in this circuit now splits into 256ths and 1024ths first, where it
  converges in 4-11 iterations; no sample in the corners or the deadline test needs the retry.
  Linear mode also waits 2.7 ms after a switch, where it used to end within a few samples.

Each alone falls short. The render-path sweep (`tools/corners/triggers.py`: 11,312 keys at
22.05-96 kHz a run) with the keys at 0.05 and 0.07 s, while the contours still settle from the
reset: 127 silent before; the guard alone 127 (its three known fixed, others not); backward Euler
alone 46; the two 30; the watch with backward Euler 5, with the guard 29; all three with Newton's
full 40 iterations on the trial 5; all three 0. Watching only the flip-flops' four transistors, or
every transistor but no diode, left 3; the guard only inside the sixteenths 9-12. With the keys at
0.3 and 1 s, the contours settled, the dense solver without the guard and the watch left 45. The
final set: 0 of 22,624 (keys at 0.05, 0.07, 0.3 and 1 s). `MOOG_NOUNDO=1` turns the guard and the
watch off (the stand-ins stay backward Euler: that is the netlist).

The plugin's own sweep (`minimoogcorners`, from a power-on, keys at 0.3 s) never showed it, before or
after; minimoogrender's warm reset did. Side effect: the contours' peaks no longer depend on the
rate (the trip is resolved in sixteenths): filter 4.490-4.494 V, loudness 5.275-5.276 V at 32-192
kHz, where they ranged 4.460-4.497 and 5.245-5.281 V; at 48 kHz 0.66 % and 0.59 % higher than
before.
