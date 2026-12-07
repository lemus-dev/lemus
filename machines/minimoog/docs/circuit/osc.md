# Oscillator board No. 1, new board (osc1.cir)

The "D" or "stabilized" oscillator board, fitted from serial 10175 and sold as a plug-in
replacement for the earlier one. The circuit runs from oscillator 1's control inputs at the edge
connector to its sawtooth, triangle and rectangle at the pins where they leave for the WAVEFORM
switch. It includes:
- the primary summer IC1A and the -5 V reference, which the three oscillators share
- the panel's RANGE string, the octave buffer (board 6) and the WAVEFORM switch

The old board (below 10175, most units) is [osc-old.md](osc-old.md), the primary target. §7
below lists what differs.

## 0. Sources

As [osc-old.md](osc-old.md) §0, with:

| Key | What | Where |
|---|---|---|
| **F2** | Service manual Fig. 9-2, "Oscillator printed circuit board No. 1 schematic (serial number 10175 and above)", 4406 x 3078 (the same render as `service/fjp-section9-300dpi/902-osc-print-schem-above.gif`) | `schematic/sm-fig9-02-osc-board1-new-schematic-sn10175-up.png` |
| **F1** | Fig. 9-1, its assembly | `schematic/sm-fig9-01-osc-board1-new-assembly-sn10175-up.png` |
| **SM** | Norlin 204D text §2.3 ("D" oscillator board, described on oscillator 3's designators), §5.3 (tuning, 10175 and above), Table 7-4 (parts) | as osc-old.md |

Crops are fractions of F2 (x0 y0 x1 y1); the scratch crop names are in brackets. Panel parts
carry a **P** suffix where they repeat the board's numbers.

## 1. How it works, as drawn

SM §2.3 describes oscillator 3 ("all three oscillators are identical from this point on").
Oscillator 1's designators, and oscillator 3's in brackets:

**Primary summer IC1A** (1458 half) [n_q1 0.18 0.00 0.34 0.17]. It is shared, and is the one
summing point for the controls common to all three oscillators. "This summing (as opposed to
individual summing … in the old Minimoog oscillator printed circuit board) guarantees that when
the oscillators track the keyboard input, they also track these other common drive signals."
Network N1 (949-042330-001):

| Pin | Signal | Resistor | IC1A output |
|---|---|---|---|
| 4A | BEND | R1 301K 1 % | -0.332 V/V |
| 5A | TUNE | R3 1.24M 1 % | -0.081 V/V |
| 6A | KBD (1.02 V/oct) | R4 102K 1 % | -0.980 V/V: -1.00 V/oct |
| 7A | MOD | R5 100K 1 % | -1.00 V/V |
| 8A | EXT | R6 100K 1 % | -1.00 V/V |

The feedback is **R2 100K 1 %**, with **R7 22K** from the + input to ground. F2 annotates the
output "-1.00V/OCT, +2.10V @ LO F (OTHER INPUTS = NOM. VALUE)". With the nominal 5 V at BEND and
7.5 V at TUNE (F2's own labels) the parts give -2.27 V, so the label's sign and value don't
follow from the drawing (§3).

**Secondary summer IC1B [IC3B]** (1458 half), network N2 (949-042331-001) [n_q2 0.24 0.10 0.44
0.30, n_q3 0.16 0.27 0.42 0.42]. The bus is N2's pin 6, at IC1B's - input. Into it:
- **OSC 1 SCALE**: IC1A's output through **R16 10K** (trimmer, a rheostat: wiper tied to the
  IC1A end) then **R17 90.9K 1 %**.
- **OSC 1 OCT ADJ**: 14A through **R18 5K** (rheostat) then **R19 53.6K 1 %**.
- **OSC 1 SHIFT**: +10 V through **R13 69.8K 1 %** then **R14 10K** (rheostat).
- Feedback **R21 50K 1 %**, + input on **R22 15K** to ground.
- N2's **R12 82.5K**, **R15 402K** and **R20 121K** have one end on the bus and the other open
  on oscillators 1 and 2. Oscillator 3 uses them for its shift and its OSC 3 frequency inputs.

IC1B's output goes through **R23 2.32K 1 %** to **Vo1**, with **R24 100 1 %** and **C4 100 pF** to
ground. That divides by 0.0413 to **21.0 mV an octave**, F2's "0.00 mV = 2' LO F = 350 Hz".

**The exponential converter IC5 [IC15]**, a Fairchild µA726: a matched pair with an on-chip
temperature regulator [n_e1 0.40 0.26 0.55 0.40].
- **Q7** (pin 1 base = Vo1, pin 9 collector) and **Q8** (pin 2 base grounded, pin 4 collector)
  have their emitters joined at pins 3 and 10 (drawn "-.55V").
- The chip holds itself at 78.4 °C, set by **R27 49.9K 1 %** from pin 6 to ground. Table 7-4:
  "selected for oscillator tuning. Value may also be 75K or 100K". At 78.4 °C,
  V_T ln 2 = 21.0 mV, which is where the 21.0 mV an octave comes from. Pin 8 is +10 V with
  **C5 .01**, pin 5 -10 V.
- **IC6 [IC16]** (TL081) holds Q8's collector at its virtual ground (+ input grounded).
  **R30 2.0M 1 %** from +10 V puts exactly 5.0 µA into it ("I_R 5.0µA").
- IC6's output drives the joined emitters through **R28 100K**, so Q8 always carries 5.0 µA:
  "a precision temperature compensated base emitter reference subtraction voltage for the
  exponentiating transistor".
- **R29 1K + C8 .001** in series from IC6's - input to its output compensate it. **CR2**
  (1N4148) from its output to ground keeps it from swinging positive.
- Q7's collector current is 5.0 µA × exp(Vo1 / 30.3 mV), **200 Hz/µA**.
- R28 limits the top: IC6's output reaches about -8.5 V at 80 µA, about 16 kHz.

**The core** [n_p5 0.46 0.13 0.60 0.32].
- **IC4A [IC14A]** follows **R25 / R26** (10K 1 % each from +10 V to ground): **+5 V**, with
  **C6 1.5 µF** Ta to ground.
- **C7 .001 [C29]** (polycarbonate) hangs from +5 V. Q7's collector draws current out of its
  lower plate (the ramp) through **R31 10K [R109]**, OSC 1 HI END COMP, a rheostat. The ramp
  falls from +5 V toward 0 V.
- **IC7 [IC17]** (TL081) and **Q5** (2N3904, collector at +10 V) buffer the voltage at R31's far
  end (Q7's collector) to **node 10**: the ramp plus R31's drop. That drop grows with the
  frequency, so the comparator trips at a higher ramp voltage: the high-end compensation for
  the finite reset. SM: "It is possible to set R109 so that the effect of non-linearities due to
  a finite reset time of the capacitor C29 are compensated for by this additional residual
  voltage."
- **IC8B [IC18B]** (LM393, open collector, pin 4 at -10 V) compares node 10 (- input) with
  ground through **R35 100**. **R34 1M** from its output and **C12 18 pF** across R34 give a
  1 mV static hysteresis and a kick of regeneration (SM: "R112 and C34 provide for a small
  amount of positive regeneration"). Its output has **R33 2K** to +10 V.
- **Q4 [Q14]** (E112 N-JFET switch) has its source at +5 V and its drain on the ramp. Its gate
  has **R32 100K** to +5 V (on), and **CR1** (1N4148, anode at the gate) to IC8B's output, which
  holds it at -9.4 V (off) while the output sinks. **C9 100 pF** from the gate to the output
  speeds it.
- When node 10 reaches ground, IC8B lets go and its output rises (drawn "+10 / .5µS / -10").
  C9 lifts the gate. The JFET, whose drain at 0 V now acts as its source, empties C7 back to
  +5 V. Node 10 follows, and IC8B sinks again.

**The sawtooth**, network N5 (949-042332-001) [n_p1 0.58 0.12 0.76 0.26]. Node 9 is fed by:
- **R36 1K 1 %** from node 10
- **R37 5.6K** to ground
- **R38 4.02K 1 %** to -10 V
- **R135 220K [R137]** from +10 V, "selected" for the symmetry that makes the square 50 % (F2
  note 4)

Node 9 goes to **9B** (and 10B), drawn "+1.75V / -1.75V".

**The triangle** [n_p3 0.54 0.25 0.66 0.40]. **Q6 [Q16]** (2N3904) shares Q5's base, with its
emitter on **R42 10K 1 %** to ground and its collector (node 1) on **R40 10K 1 %** from +5 V.
- While node 10 is under 2.5 V, Q6 is an inverter: node 1 = 5 V - node 10.
- Above that it saturates and its collector follows node 10.
- So node 1 is a triangle from 2.5 to 5 V: "during half of the cycle the triangular conversion
  circuit acts as a precision inverter and during the second half … as a precision voltage
  follower".
- **R41 10K / C13 500 pF** take the reset's glitch off (τ 5 µs).
- **IC4B [IC14B]**: + input on node 3, **R44 4.99K 1 %** feedback, **R43 8.25K 1 %** from its
  - input to +10 V. Gain 1.605, offset -6.05 V, to **21B** (drawn "±1.75V").

**The rectangle** [n_p2 0.62 0.24 0.82 0.36].
- **IC8A [IC18A]** (LM393) takes the sawtooth on its + input through **R39 1K**, with
  **R46 2.2M** from its output for hysteresis.
- Its - input is half the width voltage at **22B**, via **R47 100K 1 %** and **R45 100K 1 %**
  to ground, with **C14 .01** to ground.
- Its open collector feeds **R48 5.1K** to **20B**, with **R49 2.7K** from 20B to ground: 0 V
  off, -3.5 V sinking (drawn "0 / -3.5V").
- 22B at 0 V gives a square; at -2.5 V, "a 15 percent duty cycle should appear on pin 1".

**WAVEFORM switch** [n_r1 0.80 0.10 1.00 0.36].
- Deck A as on the old board: triangle, shark-tooth (the 10K/47K junction between "Δ1 OUT" and
  the saw), sawtooth, and the rectangle three times. It feeds OSC 1 VOLUME (25K lin).
- Deck B, as F2 draws it, from the same 1.5K / 1K / 7.5K divider between ground and -10 V:
  - triangle: **-2.5 V**
  - shark-tooth, saw: open
  - square: 0 V
  - wide: -1.5 V
  - narrow: -2.5 V

**RANGE** [n_k0 0.02 0.24 0.20 0.44, n_k1 0.02 0.40 0.20 0.60, n_k2 0.02 0.58 0.20 0.78, n_k4
0.14 0.62 0.30 0.78].
- The panel string: 1K, 1K, 1K, 1K, 4.75K (1 %) from -5 V at 2' to the LO end. The LO end goes
  to **20A-22A**, which this board grounds.
- So the steps are 5 V / 8.75K = **0.571 V**: F2's "-571mV/OCT, 2'=-5V" at 14A. Through
  R18 + R19 (about 55K) against R16 + R17 (about 96K, carrying IC1A's 1 V/oct) that is one
  octave.
- F2 draws three 741 followers (the octave buffer, board 6) between the switch wipers and
  14A/13A/11A. It also still draws the old board's R59 ("909Ω 1%" as printed, the decimal point
  possibly lost; F17 has 90.9) from the LO end to the -5 V line. With the LO end grounded, 90.9 Ω
  would load the reference with 55 mA; F16 says R59 is cut on these units, and the netlist
  leaves it out.

**-5 V reference** [n_ic2 0.15 0.21 0.27 0.33].
- **R9 / R10** (4.99K 1 % each) halve -10 V into **IC2** (741)'s + input, with **C3 27 µF**
  Ta across R9.
- IC2 drives **Q1** (2N3906, collector at -10 V) through **R11 4.7K**.
- Q1's emitter is **17A**, sensed back through **18A** and **R8 4.7K** into IC2's - input.
  19A is the board's -5 V. SM: "remote sense via pin 18A".

## 2. Part by part (oscillator 1 and the shared parts)

| Part | Value / type | Nets (netlist) | Read on |
|---|---|---|---|
| C1, C2 | 5.6/35 V Ta | +10 - ground, ground - -10 V | n_q1 |
| R1, R3, R4, R5, R6 | 301K, 1.24M, 102K, 100K, 100K (1 %; N1) | bend/tune/kbd/mod/ext - s1 | n_q1 |
| R2 | 100K 1 % (N1) | s1 - o1a | n_q1 |
| R7 | 22K | p1a - ground | n_q1 |
| IC1 | MC1458 | A: + p1a, - s1, out o1a; B: + p1b, - bus, out o1b | n_q1, n_q3 |
| R13 | 69.8K 1 % (N2 9-10) | +10 - n2_9 | n_q2 |
| R14 | 10K trim, rheostat | n2_9 - bus | n_q2 (OSC 1 SHIFT) |
| R16 | 10K trim, rheostat | o1a - n2_8 | n_q2 (OSC 1 SCALE) |
| R17 | 90.9K 1 % (N2 8) | n2_8 - bus | n_q2 |
| R18 | 5K trim, rheostat | rng (14A) - n2_7 | n_q3 (OSC 1 OCT ADJ) |
| R19 | 53.6K 1 % (N2 7) | n2_7 - bus | n_q3 |
| R12, R15, R20 | 82.5K, 402K, 121K (N2 3, 2, 1) | bus - open | n_q2, n_q3 |
| R21 | 50K 1 % (N2 5) | bus - o1b | n_q2 |
| R22 | 15K | p1b - ground | n_q3 |
| R23, R24 | 2.32K 1 %, 100 1 % | o1b - vo1 - ground | n_q3 |
| C4 | 100 pF | vo1 - ground | n_q3 |
| IC5 | µA726 | Q7 B vo1 C q7c E e5; Q8 B ground C q8c E e5 | n_e1 |
| R27 | 49.9K 1 % (selected) | IC5 pin 6 - ground (heater set; not in the netlist) | n_e1 |
| C5 | .01 | IC5 pin 8 (+10) - ground (not in the netlist) | n_e1 |
| R30 | 2.0M 1 % | +10 - q8c | n_e1, n_p5 |
| IC6 | TL081 | + ground, - q8c, out o6 | n_e1 |
| R28 | 100K | o6 - e5 | n_e1 |
| R29, C8 | 1K, .001 polyester | q8c - c8n - o6 | n_e1 |
| CR2 | 1N4148 | o6 (anode) - ground | n_e1 |
| R25, R26 | 10K 1 % each | +10 - p4a - ground | n_q2, n_p5 |
| IC4 | MC1458 | A: + p4a, out = - = v5; B: + n3, - n4, out tri | n_p5, n_p3 |
| C6 | 1.5/20 V Ta | v5 - ground | n_p5 |
| C7 | .001 polycarbonate | v5 - ramp | n_p5 |
| R31 | 10K trim, rheostat (5K on Table 7-4's second page) | ramp - q7c | n_p5 (OSC 1 HI END COMP) |
| Q4 | E112 | D ramp, G g4, S v5 | n_p5 |
| R32 | 100K | v5 - g4 | n_p5 |
| CR1 | 1N4148 | g4 (anode) - cmp | n_p5 |
| C9 | 100 pF | g4 - cmp | n_p5 |
| IC7 | TL081 | + q7c, - n10, out o7 | n_p5 |
| Q5 | 2N3904 | C +10, B o7, E n10 | n_p5, n_p3 |
| IC8 | LM393 | B: + p8b, - n10, out cmp; A: + n11, - n2a, out c8a | n_p1, n_p2 |
| R33 | 2K | +10 - cmp | n_p5 |
| R34, C12 | 1M, 18 pF | cmp - p8b | n_s1 0.56 0.04 0.68 0.15 |
| R35 | 100 | p8b - ground | n_s1 |
| R36, R37, R38 | 1K 1 %, 5.6K, 4.02K 1 % (N5) | n10 - saw, saw - ground, saw - -10 V | n_p1 |
| R135 | 220K (selected) | +10 - saw | n_m1 for oscillator 3's R137 |
| R39 | 1K (N5) | saw - n11 | n_p1 |
| R46 | 2.2M | c8a - n11 | n_p1, n_p2 |
| R47, R45 | 100K 1 % each | pw (22B) - n2a - ground | n_p2 |
| C14 | .01 | n2a - ground | n_p2 |
| R48, R49 | 5.1K, 2.7K | c8a - rect (20B) - ground | n_p2 |
| Q6 | 2N3904 | C n1, B o7, E e6 | n_p3 |
| R42 | 10K 1 % | e6 - ground | n_p3 |
| R40, R41 | 10K 1 % each (N5) | v5 - n1, n1 - n3 | n_p3 |
| C13 | 500 pF | n3 - ground | n_p3 |
| R44, R43 | 4.99K 1 %, 8.25K 1 % (N5) | n4 - tri, n4 - +10 | n_p3 |
| R9, R10 | 4.99K 1 % each | ground - p2 - -10 V | n_ic2 |
| C3 | 27/10 V Ta | ground - p2 | n_ic2 |
| IC2 | 741 | + p2, - n2, out o2 | n_ic2 |
| R11, R8 | 4.7K each | o2 - q1b, m5 (18A) - n2 | n_ic2 |
| Q1 | 2N3906 | C -10 V, B q1b, E m5 (17A) | n_ic2 |
| panel string | 1K ×4, 4.75K | m5 - t5 - t4 - t3 - t2 - ground | n_k1, n_k2 |
| SW6 decks, 10K/47K, 1.5K/1K/7.5K | | see §1 | n_r1 |

## 3. What was hard to read, and how it was settled

- **C12 18 pF** across R34 [n_s1]. My first netlist omitted it, and without it the ramp parked at
  0 V. It is drawn, and SM names its oscillator-3 twin (C34).
- **Q5 and Q6's bases** [n_p5, n_p3]. The +5 V line runs horizontally through the core and is
  crossed, with no dots, by IC7's output and - input lines. Q5's and Q6's bases are both IC7's
  output; Q5's emitter is IC7's - input and node 10.
- **14A and IC1A's output** [n_q3]. The vertical from IC1A's output crosses the 14A line with no
  dot. 14A goes only to R18.
- **R31: 10K or 5K.** F2 has "R31 10K". Table 7-4 lists R31, R71, R109 both among the 10K
  trimmers and on their own as "Trim Pot, 5K Ohm". The netlist's fitted value (517 Ω) is inside
  either.
- **"+2.10V @ LO F"** at IC1A's output [n_q1] is clear on the page, but the drawn parts give
  -2.27 V with the drawn nominal inputs (BEND 5 V, TUNE 7.5 V). The sign and value don't follow
  from the drawing. The netlist follows the parts.
- **Deck B's triangle position**: -2.5 V on F2 [n_r1], -10 V on R.A. Moog dwg 1448. The netlists
  follow their own drawings (osc1.cir F2, oscold.cir dwg 1448). It only changes what the idle
  pulse comparator does while the triangle is selected.
- **Section 5.3.1's targets** ("8': low A 55 Hz, high A 440 Hz") contradict §5.3.2 (2': low A
  440, high A 3520) and §5.3.3 (32': high A 220). Those put 8' at 110 / 880 Hz; 55 / 440 is 16'.
  The fit uses 110 / 880 at 8'.
- **The comparator's response time.** As drawn with a delay-free comparator, the reset doesn't
  complete in ngspice. IC8B lets go of the FET as soon as node 10 rises a few millivolts. Without
  C12 the ramp parks at 0 V; with C12 it climbs only to 0.5 V; with a slew-limited op-amp in its
  place, the loop settles into a linear equilibrium with the FET half on.
  - The real LM393 has a 0.3-1.3 µs response time, and the drawing's reset pulse is 0.5 µs.
  - The netlist stands for that with a second comparator stage and an RC (B8BD, RDLY 10K, CDLY
    `cdly` 50 pF), marked as not on the schematic. IC8B releases at once at the trip and sinks
    again 0.35 µs after node 10 rises. The pulse is then 0.38 µs.
  - IC8A, the pulse comparator, is left delay-free: its edges would move by the same fraction of
    a microsecond.

## 4. Trimmers and calibration

Section 5.3 (10175 and above): TUNE centre, PITCH wheel centre, 30 minutes' warm-up. Note 1:
OSC 1 on, A-440 on, RANGE 8'.

| Step | Setting | Key, target | Trimmer |
|---|---|---|---|
| 5.3.1 scale | 8' | low A → 110 Hz (printed 55) | R14 SHIFT |
| | 8' | high A → 880 Hz (printed 440) | R16 SCALE |
| 5.3.2 high end | 2' | low A → 440 Hz | R14 SHIFT |
| | 2' | high A → 3520 Hz | R31 HI END COMP |
| 5.3.3 octave | 32' | high A → 220 Hz | R14 SHIFT |
| | 2' | high A → 3520 Hz | R18 OCT ADJ |
| 5.3.4 shift | 8' | A3 → 440 Hz | R14 SHIFT |

The four trimmers were fitted together in ngspice to the four conditions: 8' low A 110, 8' high A
880, 2' high A 3520, 32' high A 220. The keyboard is 1.02 V/oct at 6A (F2), so low A is 0.34 V
and high A 3.40 V. BEND is at the detent, 5.66 V: 15K of the 25K pot to ground, loaded by three
301K inputs at 0 V. TUNE is 7.5 V. Result in rheostat ohms:

| R14 SHIFT | R16 SCALE | R31 HI END | R18 OCT ADJ |
|---|---|---|---|
| 6905 Ω of 10K | 7457 Ω of 10K | 517 Ω | 2605 Ω of 5K |

R135 stays at the printed 220K; its job is the square's symmetry. Oscillators 2 and 3 have the
same set: R52/R55/R57/R71 and R90/R91/R92/R109.

## 5. Oscillators 2 and 3

- **Oscillator 2** (secondary summer IC3A, network N3, expo IC10, TL081s IC11/IC12 around it,
  LM393 IC13, oscillator network N6). It adds its own frequency control: the panel's
  OSCILLATOR 2 FREQUENCY pot (5K lin, +10 V to 5.1K to ground: "7.5V ± 2.5V, ±5TH") on
  **12A** into one of N3's spare inputs. Its trimmers: R52 shift, R55 scale (10K), R57 oct adj
  (5K, with R58 53.6K), R71 high end.
- **Oscillator 3** (IC3B, N4, IC15, IC16/IC17, IC18, N7). SM §2.3:
  - "Oscillator 3 has two additional inputs which are both driven by the OSCILLATOR-3
    FREQUENCY CONTROL providing ± a musical fifth … when the OSCILLATOR-3 CONTROL is on
    (namely, when the keyboard control voltage is applied to oscillator 3 by the switching FET
    Q2) or providing ± 3 octaves of control when the OSCILLATOR-3 CONTROL is off. When this
    control is off, both feed resistors R96 and R97 are connected to the OSCILLATOR-3 FREQUENCY
    front panel potentiometer."
  - N4's R96 402K and R97 121K are the spare inputs oscillator 1 leaves open: 9A (the pot) and
    10A (the pot through the switch when off: F2's "±2.75 OCT").
  - **Q2** (E101 N-JFET) passes IC1A's primary sum to oscillator 3's summer, switched by
    **Q3** (2N3904) through **R61 100K** from **16A**, with **R60 1M** gate-source
    [n_l1 0.20 0.52 0.36 0.68].
  - **Q19** (2N3904) with **R98 69.8K** changes oscillator 3's offset with the same switch
    [n_l3 0.18 0.80 0.36 0.96]. Its shift is R90 10K + R93 82.5K, not R13's 69.8K.
  - These connections weren't traced to the end (§10).
- **Oscillator 3's reverse sawtooth** [n_m1 0.62 0.67 0.82 0.80]. **Q20** (2N3904, emitter at
  ground) inverts node 9:
  - base fed by **R130 33K** from the saw and **R128 390K** to -10 V; the rail decoupled by
    **R123 330**, **C37 5.6/35 V** Ta and **R124 2.2K**
  - collector on the R124/R129/R133 node itself (the decoupled rail: a dot at about 3281,2095 on
    Fig. 9-2), **R129 68K** its feedback to the base; **R133 7.5K** from that node to the output
    and **R134 18K** to -10 V
  - output to **7B**, "+1.75 to -1.75 VDC (unloaded)" (a shunt stage, as the old board's Q37:
    osc-old.md §5)
  - The old board's Q37 has the same values (osc-old.md §5).

## 6. The board's pins

As the old board's (osc-old.md §6), except:
- **4A** BEND is "5V±2V, ±5TH". **5A** TUNE is "7.5V±2.5V, ±2ST". **6A** KBD is "0 to 3.64V
  (LO F to HI C), 1.02V/OCT". **7A** MOD is the OSC MOD switch's output (the mod wheel's 50K
  audio rheostat after a 1K from the modulation mix, "1.75 P-P MAX"). **8A** EXT is "1V/OCT".
- **9A/10A** are oscillator 3's frequency inputs (above). **15A** is -10 V for the OSC 3
  CONTROL switch. **16A** is Q3's control.
- **14A/13A/11A** come from the three octave buffers. **17A/18A/19A** are -5 V out/sense/in.
  **20A-22A** are grounded on the board: the RANGE string's foot.
- **9B (and 10B)** saw, **20B** rectangle, **21B** triangle, **22B** width in. **7B** is
  oscillator 3's reverse saw.

## 7. New board against old board

| | Old (osc-old.md) | New (this) |
|---|---|---|
| Summing | one 741 per oscillator, every input on each | IC1A sums the common inputs once; a 1458 half per oscillator adds shift, scale, octave |
| Expo | CA3046 pair, Qb's current held by IC3 at 103 µA, R20 1K T.C. in the summer | µA726 heated to 78.4 °C, Q8 held at 5.0 µA by IC6 |
| Scale at the pair | 17.8 mV/oct (25 °C) | 21.0 mV/oct (78.4 °C) |
| Timing | C1 0.01 µF polystyrene, 0 → -4 V | C7 0.001 µF polycarbonate, +5 → 0 V |
| Ramp buffer | discrete JFET-input amplifier ×2.04 | TL081 + emitter follower ×1 |
| Reset | discrete Schmitt Q5/Q6 driving a PNP (Q10) | LM393 driving a JFET (Q4) |
| High end | R42 160K fixed positive feedback | R31 HI END COMP trimmer (comparator threshold) |
| Saw out | ±2 V unloaded (R34/R33 from x) | ±1.75 V (N5 from node 10), R135 selected for symmetry |
| Triangle | Q2 fold, +1.6/-1.95 V | Q6 fold + IC4B, +1.74/-1.92 V |
| Rectangle | discrete Schmitt Q11/Q12, 0 / -4.3 V, the 0 V part narrows (17.6 % at -2.5 V) | LM393, 0 / -3.5 V, the -3.5 V part narrows (12.7 % at -2.5 V) |
| RANGE string | -5 V to -10 V through R169/R168 with R59 90.9 across: 0.29 V/oct into 15K | -5 V to ground, R59 cut: 0.571 V/oct into ~55K |
| Trimmers per oscillator | range (R11 1K), scale (R8 100), plus R168 for all | shift, scale, oct adj, high end |

## 8. The netlist

`osc1.cir`, read after `models.cir`.

- **Inputs**: `bend tune kbd mod ext`.
- **Controls**: `rng32`-`rnglo`, `w1`-`w6`.
- **Outputs**: `saw tri rect out` and probes `ramp n10 vo1 rng`.
- **Params**: the trimmers `r14 r16 r18 r31`, `r135`, `cdly`, and the op-amps' `gbw1458 sr1458
  gbwtl srtl gain vsat`. The two 741s take `models.cir`'s `gbw741 gain741 vsat741 sr741`.

The LM393s are the solver's open-collector comparator element (`B ... comparator`).

**Provisional models** are in the netlist for the four types `models.cir` doesn't have (it has the
TIS92/TIS93, which it calls alternates for the 2N3904/2N3906, not those): 2N3904, 2N3906, E112,
and `UA726`, the pair at 78.4 °C
in a solver whose V_T is 27 °C's: NF = NR = 351.55 / 300.15, IS scaled to 8.5e-12. The 726's
heater and R27 aren't modelled.

**Not in it**: oscillators 2 and 3, the mixer's load, the supply decoupling, and IC8A's response
time.

## 9. ngspice, and our solver

Same method as osc-old.md §9: `.ic V(ramp)=4`, 50-100 ns steps, `calnew.py`, `measnew.py`,
`shapenew.py`.

**Frequency against the keyboard input**, 2', saw:

| kbd (V) | 0 | 1.02 | 2.04 | 3.06 | 4.08 |
|---|---|---|---|---|---|
| f (Hz) | 349.24 | 698.49 | 1396.96 | 2793.85 | 5587.51 |
| octaves from the previous step | | 1.00001 | 0.99998 | 0.99997 | 0.99995 |

**RANGE** (second A, 16 semitones):

| | 2' | 4' | 8' | 16' | 32' | LO |
|---|---|---|---|---|---|---|
| f (Hz) | 880.03 | 440.00 | 219.99 | 110.00 | 55.000 | 2.048 |
| octaves under 2' | 0 | 1.00005 | 2.00009 | 3.00009 | 4.00006 | 8.747 |

**Shapes** (2', kbd 1.02 V, 698.49 Hz, T = 1431.7 µs):

| Node | Level | Notes |
|---|---|---|
| ramp (C7) | 4.870 → 0.007 V | drawn +5 / 0 V. The reset leaves it 0.13 V short |
| node 10 | 4.868 → 0.005 V | |
| saw (9B), on the 25K pot | +1.648 → -1.618 V | drawn ±1.75 V |
| node 1 | 4.88 → 2.569 V at 0.498 T → 4.86 V | the fold at half the period |
| tri (21B) | +1.74 / -1.922 V, corner at 0.5016 T | drawn ±1.75 V. C13 rounds the top corner by 5 µs |
| rect (20B), unloaded / on the pot | 0.002 / -3.457 V; -3.229 V loaded | drawn 0 / -3.5 V |
| rect, fraction at its low level | square 0.508, wide (-1.5 V) 0.273, narrow (-2.5 V) 0.127 | SM: 15 % at -2.5 V |
| shark-tooth (out) | +1.30 / -1.20 V | |

**The reset**: IC8B's output is high 0.38 µs a cycle (drawn 0.5 µs). The ramp goes from 0.001 to
within 50 mV of its top in 0.33 µs. Node 10 follows at IC7's slew; IC8B sinks again when CDLY
crosses.

**Our solver: it does not run this netlist yet either.**
- At 1.536 MHz from a cold start every sample fails Newton (240 iterations a sample) and the ramp
  never moves.
- At 6.144 MHz it runs the -5 V reference up and the ramp down without a failure (0.11 iterations
  a sample). From the first reset on, every sample fails and the ramp stays at 0.56 V.
- For these runs C3 was cut to 0.27 µF in a scratch copy so the reference settles in
  milliseconds. With the drawn 27 µF it takes about 0.3 s, and a 0.6 s run at 6.144 MHz didn't
  finish in 25 minutes.
- The reset loop (IC8B's two stages, CR1/C9, the JFET, C7, IC7/Q5) is the same kind of event the
  old board's Schmitt trigger is: the solver's flip handling doesn't get through it.

## 10. Open questions

- The LM393's response time: the netlist's stand-in sets the reset pulse (0.38 µs) and, with R31,
  the high end. A comparator element with a delay would replace it.
- Oscillator 3's switching (Q2, Q3, Q19, R96-R98, 15A/16A) and oscillator 2's 12A input, traced
  to the end.
- IC1A's "+2.10V @ LO F".
- R31 5K or 10K.
- The 726's temperature (R27 "selected": 49.9K, 75K or 100K) and the pair's model.
