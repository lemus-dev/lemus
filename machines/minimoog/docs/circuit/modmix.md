# Modulation mix amplifier (modmix.cir)

Circuit No. 15 of the power supply board (PCB No. 3): the amplifier that sums OSCILLATOR-3 and the
modulation noise as the front panel's MODULATION MIX pot pans between them, and drives the
modulation bus through the left-hand controller's MODULATION wheel to the OSCILLATOR MODULATION and
FILTER MODULATION switches. Sources:

| Key | What | Where (all under `private/docs/`) |
|---|---|---|
| **SM** | Figure 9-8, "Circuit No. 15 - Board No. 3 Modulation Mix Amplifier", and the "Amount of modulation of left hand controller" sketch beside it | `schematic/sm-fig9-08-power-supply-board3-schematic.png`, crops 0.58 0.00 0.88 0.47 and 0.585 0.33 0.66 0.45 at 2.5x |
| **SM text** | §2.4 MODULATION MIX AMPLIFIER; §5.19, §5.36-5.37 | `service/minimoog-204d-service-manual-norlin-ocr.pdf` |
| **LHC** | Figure 9-12, left-hand controller schematic | `schematic/sm-fig9-12-left-hand-controller-schematic.png` (whole page) |
| **IC** | Figure 9-17 (R3, R23, R24, SW14 and board 3's pins) | `schematic/sm-fig9-17-interconnecting-wiring.png`, crop 0.075 0.17 0.17 0.36 at 2x |
| **PL** | Table 7-7 (board 3), Table 7-2 (R23, R24, R50 24k), Table 7-3 (R3 25k linear, R1402 50k audio) | `service/fjp-parts-lists-150dpi/replacement-parts-708.gif`, `-709.gif`; text layer of the Norlin PDF |
| **RAM** | R. A. Moog dwg 1444 "Mini D Modulation Mix Amp", 12/31/70 | `schematic/ram-02-board3-modulation-mix-amp-circuit15-dwg1444.png`, crop 0.55 0.14 0.82 0.52 |

Panel parts are named "panel R23" etc. where board 3 has a part of the same number (board 3's R23
is the noise generator's 2.2M).

## 1. How it works, as drawn

- **Panel side.** OSCILLATOR-3's waveform (SW8's common, `wiring.md`) through **panel R23 24k**
  and the modulation noise (SW14's common: pink in WHITE, red in PINK, `noise.md`) through
  **panel R24 24k** reach the two ends of **MODULATION MIX R3** (25k linear), whose wiper is
  grounded. SM text: "The wiper of R3 is connected to ground and, therefore, when the MODULATION MIX
  potentiometer is rotated, it pans between the two modulation signals. The two ends of R3 feed the
  input resistors of the Modulation Mix amplifier." Fully counterclockwise is OSC. 3 (§5.37:
  "Return MODULATION MIX potentiometer control to OSC. 3 position (counterclockwise)"; §5.36:
  "Rotate MODULATION MIX control slowly clockwise ... gradual change over to pure noise
  modulation"): there the wiper sits on the noise end and shorts it.
- **Board 3.** Pin 3 (the OSC 3 end) through **R64 43k** and pin 4 (the noise end) through **R62
  43k** into the base of **Q18** (2N3392), the inverting input. **Q17** (2N3392), its base on
  ground (pin 9), is the other side of the pair; their emitters share **R54 43k** to -10 V
  (0.22 mA). Q18's collector is on +10 V; Q17's collector on **R42 6.2k** from +10 V drives the base
  of **Q7** (2N4058, PNP, emitter on +10 V), and **R38 390 + C14 0.022 µF** from that node to ground
  compensate the loop. Q7's collector, pulled down by **R30 10k** to -10 V, is the output: **R60
  91k** back to Q18's base and **R57 1k** to **pin 1 MOD**. Gain from each pin -91/43 = -2.12 (SM
  text: "an invertor with a gain of 2").
- **The bus.** Pin 1 goes to the left-hand controller's plug pin 2 ("modulation mix in from card
  no. 3"), which the LHC joins to its pin 1 ("modulator mix out to oscillator & filter") and to the
  wiper of **MODULATION R1402** (50k audio; "90° rotation used from counterclockwise stop to
  center"; CCW end to ground (pin 5), CW end unconnected; "1.2K when fully forward"). So the wheel
  is a variable shunt to ground after R57: 0 Ω at its back stop (no modulation; the calibration
  turns the pot fully counterclockwise with the wheel down), 1.2 kΩ fully forward. Past it the bus
  goes to the OSCILLATOR MODULATION switch (board 1) and the FILTER MODULATION switch SW15 (panel
  R52 33k into the filter's control node, `filter.md`).
- **The output can't sink.** Q7 only sources current; pulling the output negative is R30's job,
  and R30 sinks (V + 10 V) / 10k. Into R57 and the wheel the negative swing ends where the load
  takes all of it: about -1.74 V at Q7's collector with the wheel forward, -1.2 V at half, -0.97 V
  at a tenth (§4). OSC. 3's positive peaks above +1.2 to +2.2 V (depending on the wheel) are
  clipped flat on the bus; the negative ones aren't.

## 2. Parts

| Part | Value / type | Nets (netlist node names) |
|---|---|---|
| panel R23 | 24k (PL Table 7-2) | `osc3` (SW8's common), `m3` (pin 3) |
| panel R24 | 24k | `nz` (SW14's terminal 2), `m4` (pin 4) |
| panel R3 MODULATION MIX | 25k linear (PL Table 7-3) | ends `m3`, `m4`; wiper ground. `P3 m3 0 m4 25k modmix` (0: wiper at `m4`) |
| R64, R62 | 43k | `m3`, `m4` to `sj` |
| R60 | 91k | `out`, `sj` |
| Q18 | 2N3392 | C +10 V, B `sj`, E `tail` |
| Q17 | 2N3392 | C `q17c`, B ground, E `tail` |
| R54 | 43k | `tail`, -10 V |
| R42 | 6.2k | +10 V, `q17c` |
| R38, C14 | 390; 0.022 µF polyester | `q17c` - `c14a` - ground |
| Q7 | 2N4058 (PNP) | C `out`, B `q17c`, E +10 V |
| R30 | 10k | `out`, -10 V |
| R57 | 1k | `out`, `mod` (pin 1) |
| LHC R1402 MODULATION | 50k audio, used from CCW to centre; wiper on the bus, CCW end ground | `P1402 mod mod 0 1.41k modwheel j0.316/0.99/0.99` |
| (load) | FILTER MODULATION on: R52 33k into the filter's control node | `RLMOD mod 0 {rlmod}`, 35k |

Board 3 pins: 3 (OSC 3 end of R3), 4 (noise end), 1 (MOD out), 17/18 (-10 V), 9/10 (ground; Q17's
base and C14 return here), +10 V (drawn as an unnumbered circle; pins 11, 12).

## 3. Reading notes

- **Q17's base** goes right to a dot on the vertical that carries C14 down to the GND line (pin 9):
  it is grounded. C14's top is R38, whose top is the Q17-collector / Q7-base node.
- **R60 and R57** meet at Q7's collector: the line from R57's board end runs right along the
  bottom and up to R30's top / Q7's collector; R60 drops from the summing node to that line. The
  feedback is taken before R57.
- **The AMOUNT sketch** on the SM sheet draws the 50k audio pot with its top end unconnected, the
  bus on its wiper and its bottom on ground, which agrees with the LHC drawing; it names the
  destination "TO OSC FILTER CONTROL INPUTS".
- **R3's sense** (which end is OSC. 3) comes from the calibration text, not the drawings: the SM and
  IC draw R3 between pins 4 (noise) and 3 (OSC 3) without CW/CCW marks.
- **The wheel's law.** The LHC gives only the end value (1.2k fully forward) and the 90° used.
  The shape of an audio track (10 % at half rotation) over its first 30 % of rotation, scaled
  to the LHC's 1.2k, is R(u) = 1.2k (3.73^u - 1) / 2.73 for wheel travel u: 34 % of 1.2k at half
  travel, so `a0.34` (two straight segments), until 159ea56; since then the type J law over the
  wheel's 90 degrees (`j0.316/0.99/0.99`: nothing for its first 32 %, then straight to 1.41K;
  `docs/model.md`, "Pots"). PROVISIONAL.
- All values legible. Pin 1's "+10V" label in the noise section of the same sheet conflicts with
  pin 1 MOD here; Figure 9-17 has pin 1 MOD (`noise.md` §3).

## 4. Measurements (the netlist; ours vs ngspice 47)

DC (inputs at 0 V): ours / ngspice, Q7's collector +41.1 / +41.1 mV, the bus +22.1 / +22.1 mV,
the summing node -0.740 / -0.741 mV (Q18's base current and the pair's V_BE).

Gains (the bus loaded by the wheel fully forward and 35k; 0.1 V steps; ours):

| modmix | from osc3: out | bus | from noise: out | bus |
|---|---|---|---|---|
| 0 (CCW, OSC. 3) | -0.829 | -0.445 | 0 | 0 |
| 0.5 | -0.601 | -0.323 | -0.601 | -0.323 |
| 1 (CW, noise) | 0 | 0 | -0.829 | -0.445 |

Ideal: through 24k into R3's 25k in parallel with 43k, ×0.397, then ×(-91/43): -0.840 at the ends,
-0.608 at the centre; the loop's finite gain takes 1.3 %. From the pin, -2.09 (ideal -2.12).

The wheel (modmix 0, osc3 ramped -4 → +4 V over 1 s), bus per volt of osc3 and the clip:

| modwheel | R1402 | bus / osc3 | out's negative limit | osc3 above which it clips |
|---|---|---|---|---|
| 1 | 1.2k | -0.445 | -1.742 V | +2.18 V |
| 0.5 | 0.41k | -0.237 | -1.214 V | +1.52 V |
| 0.25 | 0.20k | -0.139 | -1.061 V | +1.32 V |
| 0.1 | 0.08k | -0.062 | -0.965 V | +1.20 V |

ngspice on the same ramps (modmix 0 / wheel 1, modmix 1 / wheel 0.25 with the noise input ramped
the other way, modmix 0 / wheel 0.1): within 0.002-0.004 % of each output's range, clipping
included.

Bandwidth (a 10 mV step on osc3, modmix 0): flat to 2 kHz; -0.06 dB at 5 kHz, -0.21 at 10 kHz,
-0.53 at 20 kHz (ngspice -0.03, -0.12, -0.29: the trapezoidal rule's warping at 96 kHz). The model's
transistors have no capacitances, so this is C14's loop only; OSC. 3 at audio rates (the "magic"
cross-modulation sounds) passes almost untouched, except the clip above.

## 5. Trimmers

None in this block.

## 6. SM against RAM (dwg 1444, 1970)

| Part (SM / RAM) | SM | RAM |
|---|---|---|
| R42 / R1504 | 6.2k (PL 6.2k) | 680 |
| C14 / C1501 | 0.022 µF (PL 0.022 µF polyester) | 2200 pF |

RAM's numbering: Q1501 = Q18, Q1502 = Q17, Q1503 = Q7, R1501/R1502 43k = R62/R64, R1503 91k = R60,
R1505 43k = R54, R1506 390 = R38, R1507 10k = R30, R1508 1k = R57; panel R023, R024 24k, R023
(sic, the pot) 25k "MOD MIX", R1402 50k AUDIO. With RAM's 680 Q7 could not turn on (the tail's
0.22 mA through 680 Ω is 0.15 V): the SM's 6.2k (0.68 V for half the tail) is the working value,
and its C14 is ten times RAM's C1501. Everything else is as SM.

## 7. The netlist

**Interface.** Inputs `osc3` (V at SW8's common, an ideal source) and `noise` (V at SW14's
terminal 2: in `noise.cir` that is `mod`, which has pink's C20 / Q3 3.3k or red's C28 / Q6 10k
behind it; run separately, the source impedance is missing). Controls `modmix`, `modwheel`
(default 1). Outputs `out` (Q7's collector), `mod` (the bus), `sj`. Param `rlmod`.

The load past the wheel is the FILTER MODULATION path only (R52 33k plus the filter's control
node, about 2k: 35k); OSCILLATOR MODULATION adds board 1's input resistor in parallel when on
(the oscillator board's transcription). Neither switch is modelled here: the bus's level barely
depends on them (the wheel's 1.2k is in parallel), but the clip point does, a little.

No op-amps: Q18/Q17/Q7 are discrete; the solver solves the loop each sample (no partition cut
inside it).
