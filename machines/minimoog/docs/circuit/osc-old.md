# Oscillator board No. 1, old board (oscold.cir)

The Minimoog's oscillator board as fitted below serial 10175: the "tempco" board with the CA3046
(SG3821) exponential converters and the 741 summers. That covers most Minimoogs and the classic
1970s sound. The circuit runs from oscillator 1's control inputs at the board's edge connector to
its sawtooth, triangle and rectangle at the pins where they leave for the panel's WAVEFORM switch.
The shared -5 V and -4 V references, the panel's RANGE string, the octave buffer (board 6) and the
WAVEFORM switch are included. The later board, from serial 10175, is [osc.md](osc.md). Its
"Old board, new board" section lists what differs.

## 0. Sources

All under `private/minimoog/docs/` (never in the repo). Crops are fractions of the image
(x0 y0 x1 y1). The scratch crops these notes were read from are named in brackets.

| Key | What | Where |
|---|---|---|
| **F3** | Service manual Fig. 9-3, "Oscillator printed circuit board No. 1 schematic diagram (serial numbers below 10175)", 4422 x 3078 | `schematic/sm-fig9-03-osc-board1-old-schematic-below-sn10175.png` |
| **F4** | Fig. 9-4, its assembly (part placement) | `schematic/sm-fig9-04-...` |
| **M72** | Moog drawing 08-001, "Mini D oscillator PC brd. assy. schematic", 1972-04-10 (the same board, earlier issue) | `schematic/mm-14-board1-osc-pcb-assy-schematic-dwg08-001-1972-04-10.png` |
| **RAM** | R.A. Moog drawings: 1441 (discrete triple oscillator, 1970-12-21), 1448 (front panel waveform switching) | `schematic/ram-00-...`, `schematic/ram-12-...` |
| **F12, F16, F17** | Left-hand controller, front panel wiring, interconnecting wiring | `schematic/sm-fig9-12-...`, `sm-fig9-16-...`, `sm-fig9-17-...` |
| **F86** | Fig. 8-6, octave buffer (board 6) | `schematic/sm82-p58-fig8-6-octave-buffer-schematic.png` |
| **SM** | Norlin 204D service manual text: §2.13-2.18 (old board), Table 5-3 (tuning below 10175), Table 7-5 (old board parts list), Table 7-2/7-3 (panel parts) | `service/minimoog-204d-service-manual-norlin-ocr.pdf`, parts lists `service/fjp-parts-lists-150dpi/replacement-parts-70[0-6].gif` |
| **FSM73** | 1973 field service manual (transcription): tuning, "Octave range trimmer", Section XII modifications | `service/minimoog-field-service-manual-1973-transcription.pdf` |

Every value below was read on F3 at full resolution and agrees with Table 7-5 unless a note says
otherwise. Designators are Moog's. The panel's parts repeat the board's numbers (R25-R29, R30-R34),
so the netlist and these notes give the panel's a **P** suffix (R25P, R30P). Grid: F3 has none, so
places are given as crop fractions.

## 1. How it works, as drawn

**Signal order.** The control inputs (pitch wheel, TUNE, keyboard, modulation, external input,
RANGE) are summed by **IC1** (741). The summing node is a virtual -5 V, the inverting input with
pin 3 on the -5 V bus through R10. A divider (R9/R8/R19) scales IC1's output to the base of
**Qb**. Qb and **Qa** are a matched pair in the CA3046 array **IC2**, with their emitters joined on
**Qc**. **IC3** holds Qb's collector current at 103 uA. **Qa**'s collector current, 103 uA ×
exp(-ΔV_B / V_T), discharges the timing capacitor **C1** (0.01 µF polystyrene) from 0 V toward -4 V.
A FET-input amplifier (Q7, Q9, Q8, Q3) copies the ramp to **x** at ×2.04 + 3.9 V. A Schmitt
trigger (**Q5/Q6**) fires when x reaches -4.1 V. It turns on **Q10**, which dumps C1 back to 0 V,
and the cycle restarts. x is the master sawtooth: R34/R33 divide it to the **sawtooth** output.
**Q2** folds it into the **triangle**, buffered by Q1. A second Schmitt trigger (**Q11/Q12**)
compares it with the width voltage to make the **rectangle**.

**The summer, IC1** (o_s2 0.15 0.02 0.32 0.20). It is an inverting summer with its + input at -5 V
(R10 1K to the -5 V bus), its feedback **R20 1K T.C.** (a 1 W ±3 % temperature-compensating
resistor, Table 7-5), its supply pin 7 at ground and pin 4 at -10 V. Inputs into the summing node:

| Pin | Signal | Resistor | Gain at IC1's output |
|---|---|---|---|
| 4A | BEND (pitch wheel) | R12 150K 1 % | -6.67 mV/V |
| 5A | TUNE | R21 560K | -1.79 mV/V |
| 6A | KEYBOARD | R27 51.1K 1 % (matched set of 3 with R80, R129) | -19.6 mV/V |
| 7A | MOD | R32 51.1K 1 % | -19.6 mV/V |
| 8A | EXT (rear OSCILLATOR control input) | R38 51.1K 1 % | -19.6 mV/V |
| 14A | OSC 1 RNG (octave) | R43 15K 1 % (matched set of 3 with R52, R179) | -66.7 mV/V |
| | frequency trim | R11 1K WW rheostat + R37 11.8K 1 % to -10 V | |
| | high-end feedback | R42 160K from Qc's emitter | |

The service text gives 20 mV at IC1's output per keyboard volt, one octave. R20 is the
temperature compensation: "the exponential characteristic of Qa is not perfect since there is a
scale factor change with temperature. TC resistor R20 changes the gain of IC1 with temperature to
compensate for this effect" (SM §2.16). The netlist holds R20 at its 25 °C value (`r20`). Its
temperature coefficient isn't printed. To track V_T it would need +3300 ppm/K.

**The scale divider.** IC1's output → **R9 33** → **R8 100 WW** (the OSC 1 SCALE trimmer) →
**R19 1K** → the -5 V bus. R8's wiper is Qb's base (pin 2). So Qb's base moves 0.906 of IC1's
output, 17.8 mV a volt at the keyboard, which is V_T ln 2 at 25 °C. **C2 100 pF** couples Qa's
base to Qb's base.

**The exponential converter** (o_s2, o_c1 0.26 0.01 0.42 0.12, o_c2 0.26 0.10 0.42 0.22).
- **Qa**: IC2 pins 4 (base), 5 (collector), 3 (emitter). The base is held at -5 V by **R7 100**.
  The collector is the oscillator's charging node.
- **Qb**: pins 2 (base, R8's wiper), 1 (collector), 3 (emitter).
- **Qc**: pins 14 (collector, on pin 3), 12 (base), 13 (emitter). It is the tail: emitter on
  **R79 1K** to -10 V, and on **R42 160K** back to IC1's summing node.
- **IC3** (741) sets the reference. Its + input (pin 3) is Qb's collector, which has **R50 39K**
  from ground. Its - input (pin 2) is the -4 V reference. Its output drives Qc's base through
  **R69 15K**, with **R78 2K** from that base to -10 V. Across R78 is the RC network 65-032
  (Table 7-5 "Resistance Capacitance Network"), drawn in a dash-dot box as **220 Ω + 0.01 µF**, a
  phase compensation.
- The loop holds Qb's collector at -4 V, so Qb carries 4 V / 39K = 103 uA whatever the
  temperature. Qa then carries 103 uA × exp((V_Qa,B - V_Qb,B) / V_T). The pair's V_BE
  difference is temperature-free; only V_T's scale moves with temperature, which R20 corrects.
  There is no heater and no matched V_BE subtraction beyond the pair itself.
- **R42, the high-end compensation.** Qc's emitter rises 1 mV per µA of Qa's current. R42 feeds
  that rise back into IC1's summing node, lowering IC1's output and raising the frequency, by
  0.32 octave per mA of Qa's current: +0.07 octave at 5.6 kHz. SM §2.16: "because of base
  resistance in the transistors, the exponential relationship tends to flatten at higher
  frequencies. Resistor R42 applies positive feedback around IC1 to compensate for this effect."
  The old board has no high-end trimmer: R42 is fixed.

**The core** (o_t1 0.43 0.03 0.60 0.29, o_d3 0.58 0.03 0.74 0.17, o_d4 0.58 0.15 0.74 0.29).
- **C1 0.01** (polystyrene ±2 %) runs from ground to the **ramp** node, Qa's collector. Qa pulls
  current out of it, so the ramp runs from 0 V down toward -4 V. Drawn: "0V / -4V".
- **The FET-input amplifier** is a non-inverting amplifier with gain set by a divider.
  - **Q7 (E402 dual N-JFET)**: one gate on the ramp, the other on the divider node **y**. The
    sources are joined and fed through **R47 100** from **Q4** (2N3392, base on the -4 V line
    through **R49 1K**, emitter on **R48 12K** to -10 V): 0.45 mA.
  - The drains load into **R46 5.6K** and **R5 5.6K** from +10 V, and drive the bases of the PNP
    pair **Q9/Q8** (2N4058). Their emitters are joined on **R45 1.2K** from +10 V. Q9's collector
    goes to -10 V. Q8's collector is on **R36 2.7K** to -10 V and drives **Q3** (2N3392, emitter at
    -10 V, collector on **R15 2.2K** from +10 V): node **x**.
  - Feedback: **R24 10.7K 1 %** from x to y, **R4 33.2K 1 %** from +10 V to y, **R25 15K 1 %** from
    y to -10 V. With y = ramp: **x = 2.036 ramp + 3.91 V**, 3.9 V at the top and -4.1 V at the trip.
  - **C3 100 pF** (47 pF before the 94-001 kit, FSM73) runs from Q8/Q9's emitters to x.
    **C\* 10 pF** across R24 is etched on the board ("C* etched on P.C. board", M72).
- **The Schmitt trigger Q5/Q6** (2N4402 PNP on F3 and M72; 2N3906 in Table 7-5). Both emitters
  are at ground.
  - Q5's base, node s5, gets **R30 10.7K 1 %** from x, **R16 33.2K 1 %** from +10 V, and
    **R17 10K** from the node pn.
  - Q5's collector has **R31 10K** to -10 V and drives Q6's base.
  - Q6's collector: **R6 56** to pn, **R26 1K** from pn to -10 V, and **R41 910** to Q10's base.
  - During the ramp Q5 is off and Q6 saturated: pn is at -0.6 V (drawn "-.7V"), Q10's base near
    ground. When x falls to -4.1 V, s5 reaches -0.64 V and Q5 conducts. Q6 lets go, pn falls to
    -5.3 V (drawn "-5V") and pulls s5 down a further 2.1 V through R17: the regeneration.
    R41 pulls **Q10**'s base down.
  - On the stated thresholds the trigger lets go when x is back above +1.0 V.
- **Q10** (2N4402: emitter at ground, collector on the ramp) dumps C1 to ground. SM §2.16: "Q5
  and Q6 to fire, turning on transistor Q10 which resets C1 to zero."

**The sawtooth** (o_d4). **R34 4.3K** runs from x to the SAWTOOTH #1 line and **R33 4.7K** from
that line to ground: 0.522 x, +2.03 to -2.15 V unloaded, to **9B**. SM: "The amplitude of
sawtooth generator is divided by R33 and R34".

**The triangle** (o_d5 0.72 0.03 0.88 0.17, o_d6 0.72 0.15 0.88 0.29).
- **Q2** (2N3392): base at x, emitter on **R29 10K 1 %** to -10 V, collector (node tc) on
  **R3 10.7K 1 %** from +10 V and **R14 150K** to -10 V.
- While x is above about +0.3 V, Q2's base-collector junction conducts and tc follows x
  (drawn "+3.3V").
- Below that, Q2 is an inverter with gain -R3/R29 = -1.07. The fold is the triangle's lower
  corner (drawn "-0.5V").
- **Q1** (2N3392) follows tc. **R28 750** and **R23 8.2K** to -10 V shift it to **21B**, drawn
  "TRIANGLE #1 (+1.7 To -1.7V)".
- The upper corner is the reset itself. SM §2.16: "Q2 switches state causing the base-to-emitter
  junction to forward bias forming an inverter."

**The rectangle** (o_d5, o_d7 0.84 0.03 0.97 0.17, o_d8 0.84 0.15 0.97 0.29).
- **Q11** (2N4058 PNP, emitter at ground) has its base node b11 fed by **R40 43K** from x,
  **R1 43K** from the width input **22B**, **R44 390K** to -10 V, and **R2 910K** from Q12's
  collector (the hysteresis).
- Q11's collector → **R39 100K** → **Q12**'s base (2N3392), which has **R35 100K** to -10 V.
  Q12's emitter is at -10 V.
- Q12's collector → **R13 6.2K** → **20B**, with **R22 4.7K** from 20B to ground: 0 / -4.3 V
  unloaded (drawn "RECTANGULAR #1 (3.5V)").
- The width: 0 V at 22B gives 50 %, -2.5 V about 15 % (SM: "from a 50 percent to a 15 percent
  duty cycle").
- M72 and F3 annotate Q11 with "+12V @ 50% D.C / -0.7V". SM: "The sawtooth is summed with a bias
  voltage by R1 and R40".

**The shark-tooth, the WAVEFORM switch** (RAM dwg 1448, F17).
- The panel's **R30 47K** (saw side) and **R31 10K** (triangle side) sit permanently between the
  sawtooth and triangle outputs. Their junction is the shark-tooth position. SM: "Resistors R36
  and R37 on the WAVEFORM select switch sum the sawtooth and triangle to generate another
  waveform" (those are oscillator 2's numbers).
- **SW6** (2-pole 6-position) deck A selects triangle, shark-tooth, sawtooth, and the rectangle
  on positions 4-6, into **OSC 1 VOLUME** (R6P 25K lin, Table 7-3). Its wiper goes through the
  panel's R45 33K (F17) and SW9 into the filter board's mixer.
- Deck B puts the width voltage on 22B from the panel's divider, behind its own resistance (1.275K
  at tap a, 1.875K at tap b, in series with R1: the width moves Q11's thresholds 1.471 and 2.417 V
  rather than 1.5 and 2.5; the block model takes them so since 2026-11-24): **R34 1.5K** (ground to tap a),
  **R33 1K** (a to b) and **R32 7.5K** (b to -10 V):
  - position 1 (triangle): -10 V
  - positions 2-3: open
  - position 4 (square): 0 V
  - position 5: -1.5 V
  - position 6: -2.5 V

**RANGE** (F17 0.40 0.34 0.53 0.62 [p17_rng], F16, F3 o_f1 0.03 0.76 0.22 0.95, o_r1 0.10 0.76 0.32 0.84).
- The string sits on the panel at SW3's lugs, and SW4 and SW5 are wired to the same lugs. From
  the -5 V reference down: **R25P-R28P 1K** (matched to ±0.1 %, F17's asterisks; Table 7-2
  "matched set") and **R29P 4.75K 1 %**.
- **R59P 90.9** is across the whole string. F17 reads "R59 90.9"; F16's box is too blurred to
  read. F16's note: "R59 deleted on serial numbers above 10175 and when new stabilized oscillator
  is installed … cut lead but secure in place for possible reconnection if older oscillator board
  is used."
- The string's foot is "OCTAVE ADJ", pin **20A**. On the board it continues through **R169 68.1
  1 %** and **R168 25 WW** (a rheostat, the octave range trimmer) to -10 V.
- R59 makes the string a low-impedance tap of the 5 V between -5 V and -10 V. The string gets
  5 V × 90 / (158 + R168) = 2.57 V at R168 = 16 Ω: **0.29 V a step**, which through R43 15K is one
  octave (0.2935 V = 1 V × 15K / 51.1K).
- The 2' tap is the sensed -5 V, which sends nothing into IC1's summing node. Lower ranges pull
  current out of it.
- SW3's wiper goes to board 6's IC1 (741 follower, F86). Its output drives **14A**. The buffer
  was added from about serial 5000 and retrofitted (see "Production changes"). Before it, the
  three wipers loaded the shared string with 15K each into -5 V.
- SM §2.15: "Current from the -5 volt supply flows through the octave resistors, R25 to R26
  [sic], and then through R169 and R168 to ground [-10 V on F3 and M72]. Resistor R168 varies the
  voltage drop across the octave resistors which adjust the octave scaling."

**The -5 V and -4 V references** (o_f1, o_f2 0.20 0.76 0.40 0.95, o_r1).
- **-5 V**: **R177 10K 1 %** (ground) and **R173 10K 1 %** (-10 V) divide into **IC9** (741)'s
  + input, with **C13 27 µF** across R177. IC9 → **R167 4.7K** → **Q38** (2N3392, collector at
  ground): its emitter is **17A** "-5V OUT". It feeds the RANGE string's top.
  - **18A** "-5 SENSE", taken at the string's top, returns through **R178 5.1K** into IC9's
    - input.
  - **19A** "-5V IN" is the board's -5 V bus: the summers' + inputs, the scale dividers' feet,
    and Qa's bases through R7.
  - The netlist makes 17A, 18A and 19A one node.
  - C13 slows the reference: τ = 27 µF × 5K = 135 ms, so a cold start takes about half a second
    to bring the oscillators up.
- **-4 V**: **R166 6.2K** from -10 V and **R174 3.9K** to ground, with **C14 0.12 µF**
  (polyester, Table 7-5; ".1mfd" on M72). That gives -3.86 V, for the IC3s' references and the
  Q4s' bases.
- Supply pins: **1A** +10 V (**1B/2B** sense), **2A** ground (**3B/4B** sense), **3A** -10 V
  (**5B/6B** sense). **C11, C12 5.6/35 V** Ta decouple the rails. **C10 2.2/50 V**, R164 330 and
  R165 2.2K feed the reverse-saw stage (see "Oscillators 2 and 3").

## 2. Part by part (oscillator 1 and the shared parts)

Nets are the netlist's node names. "o_xx" are the scratch crops, fractions of F3.

| Part | Value / type | Nets | Read on | Notes |
|---|---|---|---|---|
| R12 | 150K 1 % | bend - sj1 | o_s1 0.00 0.00 0.17 0.24 | |
| R21 | 560K | tune - sj1 | o_s1 | |
| R27 | 51.1K 1 % (matched set) | kbd - sj1 | o_s1 | |
| R32 | 51.1K 1 % | mod - sj1 | o_s1 | |
| R38 | 51.1K 1 % | ext - sj1 | o_s1 | |
| R43 | 15K 1 % (matched set) | rng - sj1 | o_s1 | "R43, 15K!%" |
| R11 | 1K WW trim, rheostat (wiper to the sj end) | sj1 - r11b | o_s2 0.15 0.02 0.32 0.20 | OSC 1 RANGE ("frequency") |
| R37 | 11.8K 1 % | r11b - -10 V | o_s2, o_s3 0.15 0.17 0.42 0.27 | |
| R42 | 160K | qce - sj1 | o_s2, o_s3 | high-end feedback, via the bus's lower return |
| R20 | 1K T.C. (1 W ±3 %) | sj1 - o1 | o_s2 | |
| R10 | 1K | IC1 pin 3 - -5 V | o_s2 | |
| IC1 | 741 | + p1, - sj1, out o1; V+ ground, V- -10 V | o_s2 | |
| R9 | 33 | o1 - r9b | o_s2 | |
| R8 | 100 WW trim, wiper qb | r9b - qb - r8b | o_s2 | OSC 1 SCALE |
| R19 | 1K | r8b - -5 V | o_s2 | |
| R7 | 100 | qab - -5 V | o_s2 | |
| C2 | 100 pF | qab - qb | o_s2 | |
| IC2 | CA3046 (SG3821 on M72) | Qa B4 C5 E3, Qb B2 C1 E3, Qc C14 B12 E13 | o_s2, o_c1 | shared with oscillator 2 |
| R50 | 39K | ground - qbc | o_c1 0.26 0.01 0.42 0.12 | |
| IC3 | 741 | + qbc, - -4 V, out o3 | o_c2 0.26 0.10 0.42 0.22, o_t2 0.34 0.15 0.48 0.31 | "2 -4V" at pin 2 |
| R69 | 15K (6.8K before the 94-001 kit) | o3 - qcb | o_c2 | |
| R78 | 2K + network 65-032 (220 Ω + 0.01 µF) | qcb - -10 V | o_s3, o_c2 | dash-dot box |
| R79 | 1K | qce - -10 V | o_s3 | |
| C1 | 0.01 polystyrene ±2 % | ground - ramp | o_t1 0.43 0.03 0.60 0.29 | |
| Q10 | 2N4402 | C ramp, B rst, E ground | o_t1 | |
| Q7 | E402 dual N-JFET (LS3954 on M72) | J7A D d7a G ramp S js; J7B D d7b G y S js | o_t1 | |
| R46, R5 | 5.6K each | +10 - d7a, +10 - d7b | o_t1 | |
| R47 | 100 | js - q4c | o_t1 | |
| Q4 | 2N3392 | C q4c, B q4b, E q4e | o_t1 | |
| R49 | 1K | -4 V - q4b | o_t1, o_t2 | the "-4V" line, not -10 V (o_t2) |
| R48 | 12K | q4e - -10 V | o_t1 | |
| Q9 | 2N4058 | C -10 V, B d7a, E e89 | o_t1 | |
| Q8 | 2N4058 | C c8, B d7b, E e89 | o_t1 | |
| R45 | 1.2K | +10 - e89 | o_t1 | |
| R36 | 2.7K | c8 - -10 V | o_t1, o_d4 | |
| Q3 | 2N3392 | C x, B c8, E -10 V | o_d4 0.58 0.15 0.74 0.29 | |
| R15 | 2.2K | +10 - x | o_d3 0.58 0.03 0.74 0.17 | |
| C3 | 100 pF (47 pF before the kit) | e89 - x | o_d3 | |
| R4 | 33.2K 1 % | +10 - y | o_d3 | |
| R24 | 10.7K 1 % | x - y | o_d4 | |
| C* | 10 pF, etched | x - y | o_d3 | "C*" on F3, "C° etched on P.C. board" on M72 |
| R25 | 15K 1 % | y - -10 V | o_d4 | |
| R16 | 33.2K 1 % | +10 - s5 | o_d3 | |
| R30 | 10.7K 1 % | x - s5 | o_d3 | |
| R17 | 10K | s5 - pn | o_d4 | |
| Q5, Q6 | 2N4402 (2N3906 in Table 7-5) | Q5 C c5 B s5 E ground; Q6 C c6 B c5 E ground | o_d3 | |
| R31 | 10K | c5 - -10 V | o_d4 | |
| R6 | 56 | c6 - pn | o_d4 | |
| R26 | 1K | pn - -10 V | o_d4 | |
| R41 | 910 | c6 - rst | o_d3, o_t1 | the second line from the top |
| R34 | 4.3K | x - saw | o_d4 | |
| R33 | 4.7K | ground - saw | o_d4 | |
| Q2 | 2N3392 | C tc, B x, E q2e | o_d6 0.72 0.15 0.88 0.29 | |
| R29 | 10K 1 % | q2e - -10 V | o_d6 | |
| R3 | 10.7K 1 % | +10 - tc | o_d5 0.72 0.03 0.88 0.17 | |
| R14 | 150K | tc - -10 V | o_d6 | |
| Q1 | 2N3392 | C +10, B tc, E q1e | o_d5 | |
| R28 | 750 | q1e - tri | o_d6 | |
| R23 | 8.2K | tri - -10 V | o_d6 | |
| R40 | 43K | x - b11 | o_d6 | |
| R1 | 43K | pw (22B) - b11 | o_d5 | |
| R44 | 390K | b11 - -10 V | o_d6 | |
| R2 | 910K | c12 - b11 | o_d7 0.84 0.03 0.97 0.17 | |
| Q11 | 2N4058 | C c11, B b11, E ground | o_d8 0.84 0.15 0.97 0.29 | |
| R39 | 100K | c11 - b12 | o_d8 | |
| R35 | 100K | b12 - -10 V | o_d8 | |
| Q12 | 2N3392 | C c12, B b12, E -10 V | o_d8 | |
| R13 | 6.2K | c12 - rect | o_d7 | |
| R22 | 4.7K | ground - rect | o_d7 | |
| R177, R173 | 10K 1 % each | ground - p9, p9 - -10 V | o_f1 | |
| C13 | 27 µF Ta | ground - p9 | o_f1 | |
| R178 | 5.1K | 18A (m5) - n9 | o_f1, o_r1 | |
| IC9 | 741 | + p9, - n9, out o9; V- -10 V | o_r1 | the output crosses the -10 V vertical with no dot |
| R167 | 4.7K | o9 - q38b | o_r1 | |
| Q38 | 2N3392 | C ground, B q38b, E m5 (17A) | o_f2 | |
| R169 | 68.1 1 % | t1 (20A) - a168 | o_f1, o_r1 | |
| R168 | 25 WW trim, rheostat | a168 - -10 V | o_r1 | the octave range trimmer |
| R166 | 6.2K | -10 V - m4 | o_f2 | |
| R174 | 3.9K | m4 - ground | o_f2 | |
| C14 | 0.12 µF | m4 - ground | o_f2 | |
| R25P-R28P, R29P | 1K ×4, 4.75K | m5 - t5 - t4 - t3 - t2 - t1 | F17 0.40 0.34 0.53 0.62 | panel |
| R59P | 90.9 | m5 - t1 | F17 0.385 0.47 0.42 0.62 | panel, old boards only |
| SW3 | 2-pole 6-position | lugs 6..1 = 2', 4', 8', 16', 32', LO → wiper | F17, F16 | |
| board 6 IC1 | 741 follower | wiper → 14A | F86 | |
| R30P, R31P | 47K, 10K | saw - shk - tri | RAM 1448, F17 | panel |
| R34P, R33P, R32P | 1.5K, 1K, 7.5K | ground - pwa - pwb - -10 V | RAM 1448, F17 | panel; Table 7-2 lists R34 as 3.3K |
| SW6 | 2-pole 6-position | see §1 | RAM 1448 | |
| R6P | 25K lin | out - ground | Table 7-3 | OSC 1 VOLUME |

## 3. What was hard to read, and how it was settled

- **R59: 90.9, not 909.** F16's box is a blur ("9090" at best). The new board's schematic (F2)
  prints "909Ω 1%" at the LO end, its decimal point unclear. F17 reads **"R59 90.9"** clearly,
  drawn across the whole string from the -5 V line to the string's foot. The arithmetic decides
  it.
  - Without R59, the string runs from -5 V to -10 V at 0.57 V a step: 1.9 octaves a step through
    R43 15K.
  - With 90.9 Ω across it, R168 at 16 Ω gives 0.2935 V, one octave, and R168's 25 Ω covers
    ±7 % of the step size.
- **The -10 V and -4 V lines around IC3** (o_t2). Two horizontals run at y = 0.208 and 0.223 of F3.
  The "-10V" label belongs to the upper one; the "-4V" label sits under it, just above the lower
  one. Q9's collector and the bottom line (R48, R36, R25, R26, R29, R14, R23, R44, Q12's emitter)
  are on -10 V. R49 and IC3's - input are on -4 V.
- **IC9's output and the -10 V vertical** (o_r1). The vertical from the -10 V line down to IC9's
  pin 4 crosses the output line with no dot. The output goes only to R167.
- **R168's far end** is on the -10 V line (o_r1 and M72). SM §2.15 says "to ground"; the drawings
  win, and only -10 V makes R59 and R168's range work.
- **R20's tempco** isn't printed anywhere (Table 7-5: "1K Ohm, ±3%, 1W, Temperature
  Compensating"). The netlist uses 1K, its value at 25 °C.
- **Q5, Q6**: 2N4402 on F3 and M72; Table 7-5 lists 2N3906 for Q5, Q6, Q16, Q17, Q28, Q29. Both
  are PNP small-signal switches; the netlist uses the drawing's.
- **The panel's R34**: dwg 1448 and F17 have 1.5K. Table 7-2 lists "R22, R34, R35, R41 3.3K" and
  "R40, R44 1.5K" (the other two oscillators' equivalents). The parts list has the panel's R34
  wrong, or uses another numbering; the drawings agree with each other.
- **R156 and R171**: Table 7-5 lists them as 33 Ω; F3 has R156 33K, and M72 has R171 33K. Both are
  oscillator 3's (not in the netlist).
- **The reverse saw's 7.5K** is labelled "R175" on F3 like the 68K next to it. Table 7-5 lists
  R172 7.5K and R175 68K: the 7.5K is R172.
- **Q7's type**: E402 on F3 and Table 7-5, LS3954 on M72. Both are matched dual N-channel JFETs.

## 4. Trimmers and calibration

| Trimmer | Value | Function | Procedure | Netlist (fitted in ngspice) |
|---|---|---|---|---|
| R11 | 1K WW | OSC 1 "Range" (frequency) | Table 5-3 / FSM73: TUNE centre, RANGE 2', saw, OSC 2/3 FREQ mid, OSC 3 CONTROL on, MOD off: **high A → 3520 Hz** | `r11` 456.4 Ω (rheostat) |
| R8 | 100 WW | OSC 1 "Scale" | same: **low A → 440 Hz**; repeat R11/R8 | `r8a` 71.76 Ω (R9 side) / `r8b` 28.24 Ω |
| R168 | 25 WW | octave range (all three oscillators) | FSM73 "Octave Range Trimmer": RANGE 2', second A from the bottom, TUNE for zero beat with A-440; RANGE 8', same key, R168 for zero beat (8' exactly 2 octaves under 2') | `r168` 15.89 Ω |

The fit was done in ngspice on this netlist with `models.cir`'s data-sheet models (2026-10-23,
after its CA3046/2N4402/E402 entries landed). It is the netlist's calibration, not a unit's. The
saw was selected, as the procedure says, so the 25K VOLUME pot loads it (§9: this matters). The keyboard is taken as 1.000 V/oct with low F at 0 V:
low A 1/3 V, high A 10/3 V, the second A 4/3 V. Bend is at the detent: the 25K pitch pot's wiper
is 15K above ground (F12), loaded by the three 150K inputs at -5 V, so 4.8 V. TUNE is at centre,
7.5 V: the 5K pot between +10 V and 5.1K to ground (F16, F17). A real unit is trimmed against its
own keyboard (F2 says 1.02 V/oct), which R8 absorbs.

Oscillators 2 and 3 have their own "Range" (R62, R109, 1K WW) and "Scale" (R60, R107, 100 WW)
trimmers, tuned the same way (Table 5-3).

## 5. Oscillators 2 and 3

The cores are the same circuit with other designators. M72's oscillator-2 and -3 blocks repeat
oscillator 1's part for part: R101 390K for R44, R91 100K for R35, Q22 2N3392 for Q4, and so on.

**Oscillator 2** (o_g1 0.03 0.22 0.20 0.38, o_h3 0.15 0.30 0.32 0.42, o_i1 0.15 0.20 0.30 0.32,
o_i2 0.27 0.25 0.42 0.37):
- **Summer IC4**: R71 1K T.C. feedback, R94 1K (+ input to -5 V), R62 1K WW range trimmer,
  R61 11.8K 1 %.
- **Inputs**: R96 150K 1 % (bend), R88 560K (tune), R80 51.1K 1 % (keyboard), R72 51.1K 1 %
  (mod), R63 51.1K 1 % (ext), R52 15K 1 % (13A, OSC 2 RNG).
- **Its own frequency control**: **12A "OSC 2 TUNE"** (the panel's OSCILLATOR 2 FREQUENCY pot:
  R4P 5K, +10 V on lug 1 (counterclockwise), R35P 5.1K to ground under lug 3; Fig. 9-16) through
  **R95 220K** into **IC4's + input (pin 3)**, where **R94 1K** comes from -5 V, with **R87 91K**
  from there to -10 V. Traced on Fig. 9-3 (08-001 agrees): the R95/R87 line crosses IC4's
  summing-node line with no dot and turns down into pin 3; R87's foot runs down to the -10 V line
  (dots at R61's foot and IC4's pin 4). At 7.09 V on 12A pin 3 sits at -5 V; a higher 12A lowers
  the pitch.
- **Scale divider and expo**: R51 33, R60 100 WW scale, R70 1K, R18 100 (Qa's base), C4 100 pF,
  IC2's second pair (pins 6-11), IC5 741 with R59 39K, R105 15K, R106 2K + RC network,
  R93 160K (high end), R127 1K (tail).

**Oscillator 3** (o_g4 0.00 0.36 0.30 0.80, o_h1 0.13 0.44 0.30 0.58, o_h4 0.12 0.61 0.31 0.78,
o_j2 0.26 0.44 0.42 0.62):
- **Summer IC6**: R119 1K T.C., R135 1K (+ to -5 V), R109 1K WW range, R108 11.8K 1 %,
  R100 33, R107 100 WW scale, R118 1K, R154 100, C9 100 pF.
- **Expo**: IC7 (a second CA3046), IC10 741 with R149 39K, R141 15K, R128 2K + RC network,
  R142 160K, R117 1K.
- **Inputs**: R110 150K 1 %, R120 560K, R129 51.1K 1 % (keyboard), R136 51.1K 1 %,
  R144 51.1K 1 %, R179 15K 1 % (11A, OSC 3 RNG).
- **OSC 3 CONTROL** (SW2 on the panel):
  - The keyboard, bend, mod and ext inputs' common node leaves the board at **16A "OSC 3 SUM"**
    and returns at **15A "OSC 3 CONTROL SW"**, so SW2 can break it. SM §2.18: "A switch, SW2,
    interrupts the keyboard, modulation, external, and pitchbend voltage on oscillator three and
    also increases the range of the oscillator three's tune control."
  - The wider tune range comes from **IC8** (741): 9A "OSC 3 TUNE" through **R181 51K**
    (56K before the kit), 10A "OSC 3 CONTROL" through **R180 15K**, **R163 33K** and
    **R156 33K** into its - input, **R162 3K** (3.01K 1 % after the kit), **R170 15K 1 %**
    feedback, **R150 1K** / **R155 3.01K 1 %** on its + input. Its output reaches IC6's summing
    node through **R143 51.1K 1 %**.
  - Traced (Fig. 9-3, enlarged; 08-001 agrees): 16A is the bus where R110, R120, R129, R136 and
    R144 meet, with R109 (1K WW, the oscillator's RANGE trimmer) and R108 11.8K from it to -10 V
    (R108's foot runs up past IC6's pin-2 line and R119, no dots, to oscillator 2's -10 V line).
    15A is IC6's pin 2, with R119, R179 (11A), R142 and R143. SW2 (lugs 5, 6) joins them when on.
  - IC8's + input: R150 1K from +10 V and R155 3.01K 1 % to ground (R155's foot is the line that
    also feeds IC9's pin 7 and meets ground at Q38's collector, C14 and R174; IC8's pin 4 crosses
    it without a dot to -10 V): 7.51 V. R162's top is the +10 V line to IC8's pin 7, as are R163's
    and R156's right ends: those two take +10 V onto the MOD and EXT lines.
- **Reverse sawtooth** (o_j3 0.46 0.82 0.60 0.94):
  - **Q37** (2N3392, emitter grounded), a shunt stage: its collector **is** the decoupled rail's
    node (**R164 330** from +10 V and **C10 2.2/50 V** to ground, then **R165 2.2K** to the
    collector; the collector's line runs up to a dot on R165's foot, about 2320,2647 on F3).
  - **R175 68K** from the collector back to the base; **R171 33K** from the saw (both drawings
    print 33K; Table 7-5's "33 Ω" line groups it wrongly); **R182 390K** base to -10 V.
  - **7B** ("REVERSE SAWTOOTH (+1.7 To -1.7V) LOADED") is tapped off the collector by **R172
    7.5K** (F3's "R175 7500" label is R172: Fig. 9-4 places R172 by R165/R176) with **R176 18K**
    to -10 V.
  - 08-001 and the new board's Q20 (Fig. 9-2: its collector on the R124/R129/R133 node) draw the
    same. (The first reading put the collector on 7B through R172 from the rail: a common-emitter
    stage that saturates over the whole sawtooth.)
  - ngspice: 7B -2.39 to +2.52 V unloaded, -1.73 to +1.80 V into 14.4K; the base stays at
    0.53-0.64 V and the collector over 0.78 V, Q37's current 0.08-3.5 mA, so the ramp bows 1.4-2 %.
    R171 loads the saw pin: 1.97 V instead of 2.06 V at its top.
  - SM: "Transistor Q37 inverts the sawtooth of oscillator three and applies that to the
    WAVEFORM select switch so this waveform can also be used for modulation."
  - Oscillator 3's WAVEFORM switch (SW8) has the reverse saw where the others have the
    shark-tooth (F17, RAM 1448: "#3 REV SAW").
- **LO**: every oscillator's RANGE has a LO position, the 4.75K step: 4.75 octaves under 32'.
  For oscillator 3 with OSC 3 CONTROL off it is the LFO range.

## 6. The board's pins

| Pin | Signal | Driven by |
|---|---|---|
| 1A, 1B/2B | +10 V, sense | board 3's regulator |
| 2A, 3B/4B | ground, sense | |
| 3A, 5B/6B | -10 V, sense | board 3 |
| 4A | BEND | left-hand controller pin 3: PITCH R1403 25K lin, +10 V to ground over 90°, 15K to ground at the detent (F12): about 4.8 V loaded |
| 5A | TUNE | panel R1P 5K lin from +10 V with R22P 5.1K to ground: 5.05-10 V |
| 6A | KEYBOARD | board 2's track-and-hold (keyboard CV, with GLIDE): 0 V at low F, 1 V/oct |
| 7A | MOD | the OSCILLATOR MODULATION switch (SW1): the MOD WHEEL's output (board 3's modulation mix through R1402 50K audio, F12) or ground |
| 8A | EXT | the rear OSC CONTROL input jack (J1P), normalled to ground (F17) |
| 9A, 10A | OSC 3 TUNE, OSC 3 CONTROL | the OSCILLATOR 3 FREQUENCY pot through SW2 |
| 11A, 13A, 14A | OSC 3, 2, 1 RNG | board 6's three followers (SW5, SW4, SW3 wipers) |
| 12A | OSC 2 TUNE | the OSCILLATOR 2 FREQUENCY pot (R4P 5K, R35P 5.1K) |
| 15A, 16A | OSC 3 CONTROL SW, OSC 3 SUM | SW2 |
| 17A, 18A, 19A | -5 V out, sense, in | the RANGE string's top |
| 20A | OCTAVE SW | the RANGE string's foot ("OCTAVE ADJ") |
| 9B, 20B, 21B, 22B | osc 1 saw, rectangle, triangle, width in | SW6 |
| 8B, 19B, 17B, 18B | osc 2 saw, pulse, triangle, width in | SW7 (F17) |
| 7B, 13B-16B | osc 3 reverse saw, saw, triangle, pulse, width | SW8 |

Glide doesn't reach this board: it is the keyboard track-and-hold's slew (board 2, GLIDE pot
between its pins 7 and 8, SM §2.19).

## 7. Old board, new board, earlier drawings

- **M72 (1972) against F3**: the same board. F3 carries the 94-001 modification kit (FSM73
  Section XII, "boards above 1300"): R69, R105, R141 6.8K → 15K; R78, R106, R128 → the RC
  network 65-032; R181 56K → 51K; R170 → 15K 1 %; R162 3K → 3.01K 1 %; C3, C5, C7 47 pF →
  100 pF. M72 still has the old values: "R69 6.8K", "C3 47pf", "R181 56K". M72 calls Q7 LS3954
  and IC2/IC7 SG3821, and draws C14 as 0.1 µF.
- **RAM dwg 1441** (1970) is the first, discrete board: matched PNP pairs as the exponential
  element, no op-amps. It is not transcribed here.
- **The new board** ([osc.md](osc.md)) shares nothing in the core. Its differences:
  - one primary summer for the common inputs and a secondary summer per oscillator
  - a heated µA726 pair with a reference-current loop instead of R20's tempco
  - TL081/LM393 and a JFET reset instead of discrete Schmitt triggers
  - a ramp from +5 V to 0 V on a 0.001 µF capacitor instead of 0 to -4 V on 0.01 µF
  - a high-end trimmer (R31) instead of the fixed R42
  - op-amp waveshapers with ±1.75 V outputs and a 0 / -3.5 V rectangle
  - the RANGE string fed from -5 V to ground, so R59 is cut
- **Production changes** that matter here:
  - serial ~1300: the 3046 board replaces the discrete one
  - the 94-001 kit (above)
  - the octave buffer, board 6: "ALL above #5000, retrofitted on many earlier" (Lightner's notes,
    via `scratchpad digest_vco_noise_kbd.md`); F16/F17 show it
  - serial 10175: the new board
  - Before board 6 the three RANGE wipers took 15K each straight into the summers. Two
    oscillators on low ranges then loaded the string's taps by a few percent.

## 8. The netlist

`oscold.cir`, read after `models.cir`.

- **Inputs** (volts at the pins): `bend`, `tune`, `kbd`, `mod`, `ext`.
- **Controls**: `rng32 rng16 rng8 rng4 rng2 rnglo` (SW3), `w1`-`w6` (SW6). Close one of each.
- **Outputs**: `saw` (9B), `tri` (21B), `rect` (20B), `out` (SW6's wiper across the 25K volume
  pot), and probes `ramp`, `x`, `tc`, `rng`.
- **Params**: the trimmers `r11 r8a r8b r168`, `r20`, and the 741s' `gbw741 gain741 vsat741`
  (single pole, 1 MHz, ±9 V limit).

**Models**: every semiconductor comes from `models.cir`: CA3046, 2N4402, E402, 2N3392, 2N4058.
The netlist carried provisional CA3046/2N4402/E402 until `models.cir` gained them. None has
charge storage. The reset's speed comes only from C1, C3, C*, C2 and the solver's/ngspice's node
capacitance.

**Not in it**:
- oscillators 2 and 3, and the other two wipers on the RANGE string (board 6 isolates them)
- the mixer's load on the volume pot's wiper
- R20's tempco
- the supply decoupling
- the IC3 loop's RC network is in, as drawn

## 9. ngspice, and our solver

`circuitrun --spice` exports the deck. ngspice 47 runs it at a 0.1-0.2 µs step, with the deck's
`.ic`/`.nodeset` lines replaced by `.ic V(ramp)=-1` (the free-running core has no operating
point). `.ic V(ramp)=0` can park it at the reset's boundary: the 0 V point did. Models are
`models.cir`'s, 741s included (0.5 V/µs). Scripts are in `scratchpad/osc/tools/`: `spicerun.py`
(export, run, load), `calold2.py`, `measold2.py`, `shapeold3.py`.

**Frequency against the keyboard input**, 2', saw, calibrated as §4:

| kbd (V) | 0 | 1 | 2 | 3 | 4 |
|---|---|---|---|---|---|
| f (Hz) | 349.80 | 696.43 | 1389.73 | 2786.33 | 5642.25 |
| octaves from the previous volt | | 0.99346 | 0.99675 | 1.00356 | 1.01791 |

The bow is R42: +0.32 octave per mA of Qa's current, with nothing in these charge-free models for
it to cancel. The reset takes 0.1 µs, and the CA3046 model has no ohmic resistance. The
calibration's scale (R8) splits the difference between 440 and 3520 Hz. A real board's bulk
resistances and reset time pull the top down by about what R42 adds; that is the design.

**RANGE** (the second A, 4/3 V):

| | 2' | 4' | 8' | 16' | 32' | LO |
|---|---|---|---|---|---|---|
| f (Hz) | 876.49 | 437.93 | 219.13 | 109.72 | 54.957 | 2.061 |
| octaves under 2' | 0 | 1.0010 | 2.0000 | 2.9979 | 3.9954 | 8.732 |

The steps are equal voltages into a slightly bowed converter, so 4', 16' and 32' miss by up to
0.005 octave once R168 makes 8' exact.

**Shapes** (2', kbd 1 V, saw selected: 696.43 Hz, T = 1435.9 µs; "after the reset" is 2 µs on):

| Node | Level | Notes |
|---|---|---|
| ramp (C1) | -0.083 → -3.979 V | drawn 0 / -4 V. The reset leaves C1 80 mV short of ground (Q10 lets go first) |
| x | +3.737 → -4.190 V | drawn +4 / -4 V |
| saw (9B), loaded by the 25K pot | +1.779 → -1.879 V | unloaded 0.522 x |
| tc (Q2's collector) | 3.10 V after the reset, -0.588 V at 0.479 T, 3.41 V before the next | drawn +3.3 / -0.5 V |
| tri (21B) | 1.44 V → -1.912 V at 0.4789 T → 1.68 V | drawn +1.7 / -1.7 V. The lower corner is at 47.9 % of the period: the inverter's slope is 1.07 the follower's. The upper corner is the reset, with a 0.24 V step |
| rect (20B), unloaded / on the 25K pot | 0.012 / -4.296 V; 0.005 / -3.881 V | drawn 3.5 V |
| rect, fraction at 0 V | square 0.4895, wide (-1.5 V) 0.2858, narrow (-2.5 V) 0.1506 | SM: 50 % to 15 % |
| shark-tooth (out, loaded) | +1.09 / -1.18 V | |
| triangle through SW6 (loaded) | +1.63 / -1.86 V | |

**The reset**: the ramp is back from -3.985 V to within 40 mV of its top in **0.099 µs**. x dips
to -5.46 V (C3 and C* couple the step backwards into the FET amplifier) and is back above +3.5 V
**0.38 µs** after the ramp's bottom. These are charge-free models' times.

**The waveform switch moves the pitch.** With the saw selected, the 25K VOLUME pot loads x through
R34/R33. With the triangle, shark-tooth or rectangle selected, the saw output is unloaded, and the
same settings give:

| Position | saw | triangle | shark-tooth | square | wide | narrow |
|---|---|---|---|---|---|---|
| f (Hz) | 696.43 | 701.72 | 701.93 | 701.57 | 701.59 | 701.61 |
| cents re saw | 0 | +13.1 | +13.6 | +12.7 | +12.8 | +12.8 |

x's load changes how far the reset gets before the Schmitt trigger lets go (the ramp's top level),
and so the period. With the earlier provisional models (Q10 dumping C1 completely) the positions
agreed within 0.01 Hz. So the size of this effect depends on the switching models; it is a
property of the circuit to check against a unit.

**Our solver: it does not run this netlist.**
- At 1.536 MHz (the requested rate) from the DC operating point, the ramp runs down correctly but
  the first reset never completes. Every sample from the trip on fails Newton at the 64th-step
  level: 233 iterations a sample, 5933 failures in 4 ms. The same happened at 6.144 and
  24.576 MHz with the earlier models. The failing ports are Q6's base-collector and Q10's
  base-emitter.
- The reset is a regenerative loop of discrete transistors (Q5, Q6, R17, Q10, C1, the FET
  amplifier) with no capacitance of its own. ngspice resolves it in a few nanoseconds of
  timestep. The solver's comparator handling recognises op-amps used as comparators, not a
  transistor Schmitt trigger.
- With data-sheet junction capacitances added to Q5, Q6, Q10, Q11 and Q12 (diagnostic, earlier
  models), it ran at 6.144 MHz but with irregular periods and the ramp overshooting to +0.76 V
  (C1's trapezoidal companion ringing). At 1.536 MHz it still failed.
- A cold start (`--cold`) shows nothing in 50 ms: C13 holds the -5 V reference near 0 V, and
  with it the expo.
- The oscillator is to be a block model (control path as netlist, core and shapers characterised
  from ngspice), so the solver isn't asked to run this core.

## 9a. The reset with switching dynamics (ngspice only)

`core/netlists/models-dynamic.cir` holds the switching parts' charge storage, each value from a
data-sheet figure. The solver can't take these models, so they are ngspice only. Its header
names the figure behind each value:

| Model | Values | Fixed by |
|---|---|---|
| 2N4402 (Q5, Q6, Q10) | CJE 35.5p, CJC 20.5p, TF 0.96n, TR 288n | C_eb ≤ 30 pF, C_cb ≤ 8.5 pF; f_T ≥ 150 MHz; the sheet's storage-time test simulated to t_s 225 ns (it then gives t_d 9.9, t_r 21.9, t_f 20.9 ns against ≤ 15, 20, 30) |
| 2N3392 (Q1-Q4, Q12, Q38) | CJC 6p, CJE 10p (assumed), TF 0.74n, TR 100n (assumed) | C_obo 2-10 pF at 10 V (A5T3392) and C_cb 1-4 pF at 5 V (TIS97, same chip); f_T ≥ 200 MHz (TIS97) |
| 2N4058 (Q8, Q9, Q11) | CJC 6p, CJE 10p, TF 1n, TR 100n | all assumed: the sheet has none |
| CA3046 (IC2) | CJE 1.02p, CJC 0.99p, CJS 4.77p, TF 0.27n, TR 50n (assumed) | C_EB 0.6, C_CB 0.58, C_CI 2.8 pF at 3 V; f_T 550 MHz |
| E402 (Q7) | CGS 3.3p, CGD 5.5p | C_iss 4.5, C_rss 1.2 pF at 20 V |

The 2N4402's values are the sheet's limits (JEDEC maxima and minimum f_T), so this is the type's
slow edge.

`scratchpad/osc/tools/dynreset.py RANGE KBD...` exports oscold.cir's deck and swaps in these
models, checking their DC parts are still `models.cir`'s. It runs ngspice (10 ns print step,
adaptive timestep) with the saw selected and measures the third and later resets. Definitions:
- **trip**: the ramp's minimum.
- **top**: its maximum after the reset.
- **t_d**: top time minus trip time. The ramp turns down again when Q10's current falls to Qa's.
- **I_Qa**: C1 × the ramp's slope over 20-80 % of the period.
- **T_lin**: (V_top − V_trip) / slope, the ideal ramp with no dead time.
- **release step**: how far below V_top a line fitted 5-15 % of the period after the top sits at
  the top instant.

| Range, kbd | f (Hz) | I_Qa (µA) | V_trip (V) | V_top (V) | t_d (µs) | step (mV) | slope top/trip | T − T_lin (µs) | cents | rect edge (µs) | x settles (µs) |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 8' -1.8 | 24.777 | 0.993 | -3.9858 | +0.0223 | 1.380 | +0.686 | 1.0279 | -4.893 | -0.21 | 4.74 | 0.96 |
| 8' -1.0 | 42.910 | 1.720 | -3.9862 | +0.0223 | 1.347 | +0.682 | 1.0279 | -2.522 | -0.19 | 4.72 | 0.95 |
| 8' 0 | 85.252 | 3.418 | -3.9869 | +0.0222 | 1.307 | +0.672 | 1.0279 | -0.966 | -0.14 | 4.72 | 0.95 |
| 8' +1 | 169.40 | 6.793 | -3.9880 | +0.0220 | 1.268 | +0.653 | 1.0280 | -0.200 | -0.06 | 4.74 | 0.93 |
| 8' +2 | 336.74 | 13.509 | -3.9897 | +0.0216 | 1.230 | +0.624 | 1.0280 | +0.395 | +0.23 | 4.82 | 0.90 |
| 2' 0 | 339.88 | 13.635 | -3.9897 | +0.0216 | 1.230 | +0.618 | 1.0280 | +0.388 | +0.23 | 4.85 | 0.91 |
| 8' +3 | 669.91 | 26.899 | -3.9924 | +0.0209 | 1.192 | +0.561 | 1.0281 | +0.781 | +0.91 | 4.82 | 0.80 |
| 2' +1 | 676.17 | 27.151 | -3.9924 | +0.0208 | 1.192 | +0.556 | 1.0281 | +0.790 | +0.92 | 4.82 | 0.80 |
| 8' +4 | 1335.09 | 53.689 | -3.9967 | +0.0195 | 1.153 | +0.452 | 1.0284 | +0.972 | +2.25 | 4.75 | 0.77 |
| 2' +2 | 1347.61 | 54.194 | -3.9967 | +0.0195 | 1.153 | +0.446 | 1.0284 | +0.968 | +2.26 | 4.75 | 0.77 |
| 2' +3 | 2696.26 | 108.71 | -4.0037 | +0.0170 | 1.111 | +0.249 | 1.0288 | +1.033 | +4.83 | 4.79 | 2.11 |
| 2' +4 | 5440.29 | 220.38 | -4.0153 | +0.0125 | 1.081 | +0.119 | 1.0297 | +1.043 | +9.85 | 4.71 | 2.56 |
| 2' +5 | 11188.2 | 457.24 | -4.0355 | +0.0040 | 1.055 | -1.110 | 1.0303 | +1.036 | +20.18 | 4.62 | 2.79 |
| 2' +6.2 | 28531.9 | 1207.3 | -4.0861 | -0.0079 | 0.666 | -40.1 | 1.0317 | +1.269 | +63.8 | 4.53 | 2.90 |

**Only Qa's current matters, not the range.** 8' and 2' at the same current agree to 0.5 ns in
t_d and 0.1 mV in the levels.

**How the reset goes** (2' +1 V, `reset_rng2_+1.00.csv`, t from the trip):
- Q10 empties C1 from -3.99 V to -0.12 V in 0.2 µs.
- Q10 stays saturated on its stored charge (2N4402, BR 1.3) and pulls the ramp on past ground to
  +0.021 V.
- The ramp turns down at 1.19 µs, when Q10's decaying current meets Qa's.
- x crosses zero at 0.2 µs, overshoots to 4.39 V at 0.3 µs, rings (3.65 V at 0.5 µs) and settles
  by 0.6-0.9 µs. Above 100 µA a slower tail lasts 2-3 µs.

**t_d against the current.** From 1 to 110 µA, **t_d = 1.378 µs − 0.0392 µs × log2(I_Qa / 1 µA)**,
within 2 ns. That is 39 ns less per octave of pitch: Q10's current decays exponentially
(τ ≈ 57 ns) and meets a larger Qa current sooner. Above that it flattens (1.081 µs at 220 µA,
1.055 at 457 µA). At 1.2 mA the ramp no longer creeps above ground: its top is rounded and comes
at 0.67 µs.

**The trip level** falls with the current, V_trip = -3.987 V − I_Qa × 1.66 µs / C1 (1-110 µA).
The ramp keeps falling for the trigger's delay (Q6's storage among it) after x crosses Q5's
threshold. Above that the delay shrinks: -4.036 V at 457 µA, -4.086 V at 1.2 mA.

**The period.** T − T_lin is positive at audio rates: +0.4 to +1.04 µs from 13 µA up, which is
+0.23 to +20 cents and +64 cents at 1.2 mA. It is negative below 7 µA: -4.9 µs at 1 µA, -0.2
cents. Two terms besides t_d explain it:
- **The release step.** As Q10's base returns from about -0.7 V to ground, its C_jc couples
  0.6-0.7 mV out of C1 at low currents, 0.1-0.5 mV at 50-220 µA. At high currents the "step"
  turns negative: the rounded top.
- **The ramp's curvature.** Qa's V_CE goes from about 5.6 to 1.6 V across the ramp, and with the
  CA3046's VAF of 99 V its current is 2.8-3.2 % higher at the top than at the trip. The saw is
  that much bowed.

A block model of:
- a ramp from V_top − step, its slope linear in its voltage through the measured top and trip
  slopes,
- down to V_trip,
- then t_d back to V_top,

gives ngspice's period within 30 ns from 3 to 220 µA (0.46 µs of 40 ms at 1 µA, 0.08 µs at
457 µA, 0.25 µs at 1.2 mA). The table's `model_err_us` is in `scratchpad/osc/dyn/summary.csv`.

**The other waveforms through the reset**:
- **Triangle**: x passes through Q2's fold on its way up, so it dips from 1.70 V to -0.19 V,
  0.15 µs wide, at every top corner.
- **Rectangle**: its rising edge (to 0 V) lags the trip by **4.5-4.9 µs** at every current.
  Q11/Q12 come out of saturation through R40 43K and R39/R35 100K, so the low part is 4.7 µs
  longer than the threshold makes it. At 28 kHz that is 13 % of the period.
- **Sawtooth**: follows x (0.52 x).

**Sensitivity.** The 2N4402's TR is the sheet's maximum storage time. With it halved (144 ns), t_d
falls from 1.19 to 0.91 µs at 27 µA and from 1.08 to 0.80 µs at 220 µA, V_top from 0.021 to
0.012 V, and the pitch rises 5-8 cents. t_d is mostly the 2N4402s' storage. A real unit's
2N4402s are faster than the JEDEC limit, so these t_d values are upper bounds.

**Against the charge-free models (§9).** At the same trimmer settings the pitch is 50 cents lower
(676.2 against 696.4 Hz at 2' +1 V). The reset now overshoots ground (top +0.02 V, not -0.08), so
the swing is 4.01 V against 3.90. R11/R8 would retune it. The waveform switch's 13 cents (§9)
was a charge-free result and wasn't rechecked here.

**Files** (scratch, not in the repo):
- `scratchpad/osc/dyn/reset_<range>_<kbd>.csv`: ramp, x, saw, tri, rect and tc, -2 to +20 µs
  around the trip on a 10 ns grid.
- `summary.csv`: the table, plus the slopes and the block-model check.
- `tr144_*`, `summary-tr144.csv`: the sensitivity runs.

## 10. Open questions

- The switching transistors' charge storage (models-dynamic.cir, ngspice only) and the CA3046's
  ohmic resistances: they set the reset time, the reset's completeness (and so the waveform
  switch's pitch shift) and the high end that R42 compensates.
- R20's temperature coefficient.
- (Settled: both FREQUENCY pots have +10 V on lug 1, counterclockwise (Fig. 9-16); SM 5.36's
  "FREQUENCY counterclockwise to minimum" agrees.) Open: the panel's R35/R41, 5.1K on Fig. 9-17
  and in the part number, 3.3K on Fig. 9-16; 5.1K taken.
- (Settled: the panel's R34 is 1.5K, as every drawing has it and the -1.5/-2.5 V widths need;
  Table 7-2's 3.3K line, whose part number encodes 5.1K, lists it in error.)
