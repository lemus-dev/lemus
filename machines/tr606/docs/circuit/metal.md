# TR-606 metallic source (IC16 oscillators, mixer, IC15 band-passes): transcription

Netlist: `core/netlists/metal.cir`. Source: service notes (S1) p.5, rows P-U, columns 28-36 (the
IC16 box and IC15 to its left, under "O,C HIHAT LEVEL"). Crop: `private/tr606/docs/schematic/crops/hats.png`
(S1p p.5 at +2300+2300, 2400x1050; the oscillators are its right third, IC15 just left of them).
Values were read on S1's own 600 dpi page image (9921x7015; regions x 6800-8800, y 4600-6600),
then checked on the second scan, S2 p.7. S2 p.7 and synthfool's sheet 6 (S3) are the same bitmap
(an ImageMagick compare gives 0 differing pixels), so they are one second look, not two; they show
the same drawing as S1 and agree on every value below.

Grid references are p.5's (columns 1-41 across, rows A-V down), worked out from each part's
position against the printed scale; they are good to about one cell.

Kinds of number: plain values are read from the drawing; COMPUTED is my arithmetic (formula
given); SIM is `tr606circuitrun` (the voices' solver) or ngspice on these netlists. UNCERTAIN marks
anything not settled.

## 1. The six oscillators (IC16 HD14584BP; not in the netlist)

IC16 is a hex Schmitt inverter, "14 PIN: +5V, 7 PIN: GND" (p.5 U-34). Each gate is an RC relaxation
oscillator: R from the output to the input, C from the input to ground. The drawing turns the
gates round (input on the right, output with its bubble on the left), and the pin numbers agree
with the HD14584's pinout (in 1/out 2, in 3/out 4, in 5/out 6, in 9/out 8, in 11/out 10, in 13/out 12).

| Input | IC16 in → out | R (output to input) | C (input to ground) | Mix resistor (output to bus) | Grid |
|---|---|---|---|---|---|
| o1 | 1 → 2 | **R226 680K** (target); drawn "330K (84 lot ~ 680K)" | C99 0.015 | R229 150K | P-33 / Q-32..33 |
| o2 | 3 → 4 | R225 470K | C98 0.01 | R228 150K | Q-33 / R-32..33 |
| o3 | 5 → 6 | R224 330K | C97 0.01 | R227 150K | S-33 / T-32..33 |
| o4 | 13 → 12 | R244 560K | C107 0.015 | R232 150K | P-35 / Q-35..36 |
| o5 | 11 → 10 | R245 560K | C108 0.012 | R231 150K | Q-35 / R-35..36 |
| o6 | 9 → 8 | R246 470K | C109 0.012 | R230 150K | S-35 / T-35..36 |

- R226: S1 p.5 prints "330K (84 lot ~ 680K)"; S1 p.8 ENGINEERING CHANGES gives 680k from S/N
  148400, "to shift the generator's frequency relative to others' for better CY sound". The target
  (S/N 161000 on) has 680k.
- The squares are 0 to +5 V: HD14584B at V_DD = 5 V, V_OH 4.95 V min / 5.0 typ, V_OL 0.05 max / 0 typ
  (Hitachi HD14584B data sheet p.323, ELECTRICAL CHARACTERISTICS; `private/tr808/docs/datasheets/hitachi-hd14584b.pdf`).
  The loads (R ≥ 330k, 150k) are far below the drive rating (I_OH -2.1 mA min at V_OH 2.5 V, same
  table), so the output's own resistance (about 1 kΩ, COMPUTED from that line) changes the period by
  under 0.3 % and the level by under 1 %; the board's squares can ignore it.

**Frequency and duty.** While the output is high, C charges from V_T- to V_T+ through R; while it
is low, C discharges from V_T+ to V_T-:

t_high = RC·ln((V−V_T−)/(V−V_T+)),  t_low = RC·ln(V_T+/V_T−),  T = t_high + t_low.

Thresholds at V_DD = 5.0 V, 25 °C (Hitachi HD14584B data sheet p.323): V_T+ 1.8 min, **2.7 typ**,
3.4 max; V_T− 1.6 min, **2.1 typ**, 3.2 max; hysteresis 0.10 min, 0.55 typ, 1.0 max. Motorola's
MC14584B sheet gives the same V_T± figures (`private/tr808/docs/datasheets/motorola-mc14584b.pdf`).
These are the typical thresholds the TR-808's model uses for its six-oscillator source after
Werner, Abel and Smith 2014 (`machines/tr808/docs/circuit.md` §3.2).

COMPUTED with the typical thresholds: t_high = 0.23180·RC, t_low = 0.25131·RC, T = 0.48312·RC,
duty (output high) **0.480**.

| Input | R, C | RC | T | **f** | t_high / t_low |
|---|---|---|---|---|---|
| o1 (target) | 680k, 0.015 µF | 10.20 ms | 4.928 ms | **202.9 Hz** | 2.364 / 2.563 ms |
| o1 (before S/N 148400) | 330k, 0.015 µF | 4.95 ms | 2.391 ms | **418.2 Hz** | 1.147 / 1.244 ms |
| o2 | 470k, 0.01 µF | 4.70 ms | 2.271 ms | **440.4 Hz** | 1.090 / 1.181 ms |
| o3 | 330k, 0.01 µF | 3.30 ms | 1.594 ms | **627.2 Hz** | 0.765 / 0.829 ms |
| o4 | 560k, 0.015 µF | 8.40 ms | 4.058 ms | **246.4 Hz** | 1.947 / 2.111 ms |
| o5 | 560k, 0.012 µF | 6.72 ms | 3.247 ms | **308.0 Hz** | 1.558 / 1.689 ms |
| o6 | 470k, 0.012 µF | 5.64 ms | 2.725 ms | **367.0 Hz** | 1.307 / 1.417 ms |

- With 330k, o1 (418 Hz) sat 22 Hz from o2 (440 Hz), a slow beat in both bands; with 680k it moves to
  203 Hz, an octave down. That is the "better CY sound" change.
- **Spread.** All six gates are on one die, so their thresholds move together: the ratios between
  the six frequencies are set by the R and C tolerances, the common scale by the chip. The data
  sheet's limits allow a lot: with the hysteresis at its minimum (0.10 V about the typical 2.4 V
  centre) T = 0.080·RC, at its maximum (1.0 V) T = 0.81·RC (COMPUTED), i.e. 6x to 0.6x the typical
  frequencies; the duty stays near 0.48 while the hysteresis is centred and moves to 0.34-0.66 at the
  threshold corners. Real parts sit much nearer typical: the TR-808's four fixed oscillators, the
  same formula on the same part, came out 3-7 % off it against recordings (`machines/tr808/docs/circuit.md`,
  calibration).
- **Measured (2026-11-29): the 606s' run 1.7 times faster.** Alex Ball's unit, from the line spectra
  of his 12 cymbal and 12 open-hat takes, each oscillator with its fundamental and every odd
  harmonic present: 312.2, 389.2, 538.4, 600.15, 747.7 and 1108.2 Hz. In order they sit within 7 %
  of T = 0.291·RC (o1, o4, o5, o6, o2, o3), inside the capacitors' 10 %: the thresholds about
  0.35 V apart (data sheet 0.10-1.0 V), centred on the 4.8 V rail, so high half the period (the
  units' even harmonics are 7-24 dB under a 48 % square's). DS-606's readable ones (338, 404, 558,
  683, 1105 Hz) agree. Round 3's first fit (200.1, 249.2 Hz and later 369.4) had found a third of
  600, 748 and 1108 Hz: their odd harmonics are a subset, so they explained every peak it used,
  but their own fundamentals and the harmonics that aren't multiples of 3 are missing. The table
  above is the data sheet's typical; the model's nominal is T = 0.291·RC, high 50 %.
- Frequencies here are period-exact; the board makes band-limited squares at them (as the 808).

## 2. Mixer (R227-R232, R210)

Each output feeds the bus through 150K (R229, R228, R227, R232, R231, R230); the bus has R210 1K
to ground (U-31) and feeds both band-passes' input networks (C92 at R-31, C96 at T-31).

| Part | Value | Nodes | Grid |
|---|---|---|---|
| R229 | 150K | o1, mix | Q-32 |
| R228 | 150K | o2, mix | R-32 |
| R227 | 150K | o3, mix | T-32 |
| R232 | 150K | o4, mix | Q-35 |
| R231 | 150K | o5, mix | R-35 |
| R230 | 150K | o6, mix | T-35 |
| R210 | 1K | mix, 0 | U-31 |

COMPUTED: each 5 V square adds 5 × (1/150k)/(6/150k + 1/1k) = 32.1 mV to the bus; all six high give
0.192 V (SIM 0.1923 V). The bus's source resistance is 1k ∥ 25k = 962 Ω.

## 3. Band-passes IC15A (high) and IC15B (low)

IC15 is a µPC4558 (p.5 N-36: "ALL OP AMP'S ARE JRC2904, IC15 µPC4558"), pin 8 on **+15D**, pin 4
ground. Each half is the bridged T of the TR-808's metallic band-passes: the input goes through a
series C and R into the inverting input, the T (two equal Cs, a 560 Ω centre leg to ground, 82K
across) is the feedback, and the + input sits at half of +15D through two 100K resistors, with no
capacitor at the divider. Both outputs therefore idle at **7.5 V** (SIM 7.5008 V).

**IC15A, high band (T-29 .. T-31):**

| Part | Value | Nodes | Grid |
|---|---|---|---|
| C96 | 0.001 | mix, c96 | T-31 |
| R211 | 22K | c96, n15a (pin 2) | T-31 |
| C95 | 0.0033 | n15a (pin 2), m15a | T-30 |
| C94 | 0.0033 | m15a, hi (pin 1) | T-29 |
| R223 | 560 | m15a, 0 | T-29 |
| R212 | 82K | n15a (pin 2), hi (pin 1) | S-30 |
| R215 | 100K | +15D, p15a (pin 3) | T-30 |
| R209 | 100K | p15a (pin 3), 0 | U-30 |
| IC15A | µPC4558 | + pin 3, − pin 2, out pin 1 | T-29 |

**IC15B, low band (Q-29 .. S-31):**

| Part | Value | Nodes | Grid |
|---|---|---|---|
| C92 | 0.0033 | mix, c92 | R-31 |
| R221 | 33K | c92, n15b (pin 6) | R-31 |
| C91 | 0.0068 | n15b (pin 6), m15b | Q-30 |
| C90 | 0.0068 | m15b, lo (pin 7) | Q-29 |
| R222 | 560 | m15b, 0 | R-29 |
| R220 | 82K | n15b (pin 6), lo (pin 7) | Q-30 |
| R214 | 100K | +15D, p15b (pin 5) | R-30 |
| R213 | 100K | p15b (pin 5), 0 | S-30 |
| IC15B | µPC4558 | + pin 5, − pin 6, out pin 7 | R-29 |

Connections checked:
- R214's lead runs down past R221's wire to R213: no dot at the crossing (S1 and S2), a dot where
  pin 5's wire meets it. Same for R215 / R211 / pin 3. So the dividers bias the + inputs, and R221
  and R211 reach the − inputs only.
- C90 and C94 are the T's capacitors on the output side, C91 and C95 on the − input side (the
  centre resistor sits between them); the values are equal, so the order doesn't matter.
- The drawing marks no + / − on IC15; the pin numbers are the µPC4558's (1 out A, 2 −A, 3 +A,
  5 +B, 6 −B, 7 out B).

Nominal figures (S1 p.5 gives none; the TR-808 notes' Fig. 11 formula, f = 1/(2π√(R1·R2·C1·C2)),
Q = √(R2/R1)/(√(C1/C2) + √(C2/C1)), R1 the centre leg, R2 the bridge):

| | Fig. 11 (COMPUTED) | SIM, ngspice AC with the bus's 962 Ω and the input RC, ideal op-amp |
|---|---|---|
| IC15A (hi) | 7117 Hz, Q 6.05 | peak **7093 Hz**, −3 dB 6510-7679 Hz (Q 6.07); 23.8 dB from the bus node; one square's input (150k) to hi −20.2 dB |
| IC15B (lo) | 3454 Hz, Q 6.05 | peak **3434 Hz**, −3 dB 3141-3711 Hz (Q 6.01); 22.8 dB from the bus; one input to lo −21.2 dB |

The input networks' own corners (COMPUTED): C96/R211 7.2 kHz, C92/R221 1.46 kHz; they tilt the
skirts but move the peaks by under 0.5 %. Crosstalk: lo is −46.4 dB at 7117 Hz, hi −37.8 dB at
3454 Hz (one input, SIM).

These are the TR-808's IC3 band-passes part for part (808 high band: C11 .001, R55 22K, C15/C16
.0033, R58 560, R59 82K; low band: C10 .0033, R52 33K, C13/C14 .0068, R56 560, R57 82K;
`machines/tr808/core/netlists/metal.cir`), except that the 606 mixes through 150K instead of 120K and
biases the op-amps at 7.5 V on a single supply.

**Rail +15D.** +15V → R217 100 Ω → +15D, with a 47 µF/16 V capacitor to ground (the rail ladder at
p.5 K..N-30..32: "+15D 100 R217"; the ladder's capacitors C81, C80, C93, C72, C29, C17, C15 are "47/16 x 7";
which designator sits on +15D is UNCERTAIN from their placement, C93 by position). COMPUTED sag:
IC15 (a 4558, a few mA) drops 0.3-0.5 V, so +15D ≈ 14.6 V and the outputs idle at ≈ 7.3 V; the
netlist uses an ideal 15 V (VB15D) as the brief asks. The divider has no filter capacitor, so half
of any rail ripple reaches both outputs (at about the bands' gain, since the + input carries it).

**Op-amp swing.** SIM with all six squares: hi 7.25-7.70 V, lo 7.25-7.75 V (about ±0.25 V around
7.5 V). Neither half comes near 0 V or 13.5 V; the symmetric ±13.5 V clip of the solver's model
never acts.

## 4. Where the bands go

Traced on S1 and S2:
- **hi (IC15A pin 1)** runs left at T-28 to a node feeding **C66 1/50 (+ toward IC15A)** into **Q37's
  base** (the closed/open hat VCA, U-27), and from the same node down to the long wire along the
  bottom of the page (row U) to the cymbal's **C65 1/50 (+ toward IC15A)** into **Q38's base** (U-10).
- **lo (IC15B pin 7)** goes to the off-sheet flag marked "✱" (S-28, pointing left). The only other
  ✱ flag on p.5 is in the cymbal (S-17), whose wire runs down and along row U to **C76 0.047** into
  **Q39's base** (S-12). (The "to p.4 4-D" flag above R6, O-23, is a different symbol, a box with a
  cross: the tempo clock.)

So the **cymbal takes both bands** (hi through Q38, lo through Q39) and **the hats take the high band
only** (Q37). This corrects research.md §9, which assigns IC15B to the cymbal and IC15A to the hats.

## 5. Drawing errors and ambiguities

1. **C66 is used twice on p.5**: Q37's base coupling capacitor (U-27, "C66 1/50", fed from hi) and
   IC12A's gain-leg capacitor (P-27, "C66 1/50", under R177). Both scans show it. Not in this
   netlist; the hats' transcription has to name one of them differently.
2. The rail label at IC15 reads "+150" in both scans (R214, R215, pin 8): the rail ladder has
   +15B..+15H and no "+150", so it is **+15D**.
3. C109's label is written "0109" (T-36); the value 0.012 is clear.
4. An ink blot sits on the bus wire between R228 and R231 (S-34); it is on a wire that is one node
   anyway and changes nothing.
5. Not an error, but easy to misread: the gates are drawn input-right, output-left; following the
   bubble, R goes output → input and C sits on the input.

## 6. Checks

All runs: `tr606circuitrun models.cir,metal.cir`, six PWL squares at the frequencies and duty of §1
(5 µs edges, arbitrary phases), and `tools/spice/compare_circuit.py` against ngspice.

- DC: hi = lo = 7.5008 V; bus 0.128 V with four of the six squares high at t = 0.
- Spectra (0.03-0.1 s): hi's lines cluster at 5.3-7.5 kHz (centroid 6.3 kHz), lo's at 3.1-3.7 kHz
  (centroid 3.0 kHz, with the squares' low harmonics leaking through).
- ngspice, 0.1 s: at 96 kHz hi max 0.021 V (5.3 % of its 0.40 V range), RMS 0.0046 V; lo max
  0.0079 V (1.6 %), RMS 0.0019 V. At 192 kHz: hi 0.0035 V (0.87 %), lo 0.0009 V (0.18 %); at 384 kHz
  hi 0.35 %, lo 0.07 %. The difference is the trapezoidal rule's frequency warping at a Q-6
  resonance: at 96 kHz the 7.1 kHz peak lands about 2 % low (COMPUTED, f_d = (f_s/π)·atan(πf/f_s) =
  6976 Hz for 7117). The board should run this netlist at 192 kHz or more, or prewarp.
