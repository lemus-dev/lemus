# TR-606 mixer, output and rails (mix.cir)

The voice board's summing bus, mixer IC14A, POWER & SW VOLUME VR8, output amplifier IC14B and the
OUTPUT jack (service notes S1 p.5, grid F-J 24-36), plus the decoupled +15 V rails (p5 J-O
30-34). Netlist: `core/netlists/mix.cir`.

Conventions are those of hats.md:

- Grid "p5 G-25"; brackets are pixels of the 300 dpi `sn-p-5.png`.
- The crop is `crops/power-noise-mix.png` (sn-p-5 x ≈2160-4560, y ≈245-1345) unless another is
  named.
- Both scans checked.
- Op-amps run with `{gbw29} {sat29} {sr29}` = 0.6 MHz, 13.5 V, 0.5 V/µs (NJM2904 data sheet).

## 1. Interface

| Netlist node | What | Level |
|---|---|---|
| `bd`, `sd`, `toms`, `cy`, `hats` (inputs) | The voltage at each LEVEL pot's wiper: VR3 BD LEVEL, VR4 SD LEVEL, VR5 L,H TOM LEVEL (one wiper for both toms), VR6 CY LEVEL, VR7 O,C HIHAT LEVEL (one wiper for both hats) | The voices' `out` |
| `out` (output) | The OUTPUT jack's tip, after R218 1k | Loaded by RLOAD 100k (a line input; 10k would cost 0.8 dB) |
| `volume` (control) | VR8 50kA, POWER & SW VOLUME | `a0.15`, the 808 netlists' audio taper |

Debug outputs: `o14a`, `o14b` (the op-amp outputs).

## 2. The summing bus and the mixing resistors

| Part | Value | From → to | Grid [px] | Crop |
|---|---|---|---|---|
| R57 | 47k | VR3 wiper → bus | p5 C-16 [2100,570] | bd.png |
| R102 | 10k | VR4 wiper → bus | p5 H-17 [2150,1235] | sd.png |
| R108 | 22k | VR5 wiper → bus | p5 O-20 [2520,2285] | none (just right of toms.png) |
| R109 | 10k | VR6 wiper → bus | p5 R-17 [2175,2750] | cy.png |
| R149 | 22k | VR7 wiper → bus | p5 P-31 [3800,2400] | hats.png |

Values read on S1's 600 dpi page and on the second scan: R57 "47K", R102 "10K", R108 "22K", R109
"10K", R149 "22K".

**Routing.**

- R57's right end runs right to column 17 [2200] and down to R102's dot (p5 H-17 [2195,1237]).
- From there the bus runs right along row I [y 1300] to column 20 [2580]. One branch goes right
  along row I to column 24 and up to C56 (p5 G-24).
- The other branch goes down column 20 to R108's dot (p5 O-20 [2580,2287]). A second dot just below
  [2580,2310] takes the line right along row O/P to column 31 and down to R149.
- The bus continues down and left to R109 at p5 R-17.
- A 4-way crossing with C51's line at p5 E-17 [2200,890] has no dot: no connection.

No other part touches the bus.

## 3. Mixer IC14A (p5 F-H 24-27)

| Part | Value | Nodes | Grid [px] | Notes |
|---|---|---|---|---|
| C56 | 2.2/50 | sum – n14a | p5 G-24 [2987,1157] | "+" on pin 2's side |
| IC14A | JRC2904 | +3 p14a, −2 n14a, out 1 o14a | p5 G-25 [3140,1180] | Supply +15B (pin 8 shown on IC14B) |
| R189 | 47k | n14a – o14a | p5 G-25 [3145,1065] | |
| C86 | 220p | n14a – o14a | p5 G-25 [3145,1105] | |
| R188 | 100k | b15b – p14a | p5 H-24 [3005,1300] | |
| R187 | 100k | p14a – 0 | p5 H-25 [3107,1300] | |
| C85 | 1/50 | p14a – 0 | p5 H-25 [3105,1257] | |
| C87 | 2.2/50 | o14a – vr8 | p5 G-27 [3285,1180] | "+" on IC14A's side |
| VR8 | 50kA | vr8 – vw – 0 | p5 H-27 [3320,1245] | POWER & SW VOLUME (the switch is the power switch) |

**Gain.** IC14A is an inverting summer: gain −R189/R_mix.

| Input | COMPUTED gain | SIM |
|---|---|---|
| BD | 1 | |
| SD, CY | 4.7 | |
| toms, hats | 2.14 | |
| Whole chain, volume max, into 100k, at 1 kHz: BD | 1.485 | 1.466 |
| Same, SD and CY | 6.98 | 6.89 |
| Same, toms and hats | 3.17 | 3.13 |

**Bias.** IC14A's + input sits at half of +15B, decoupled by C85. SIM: o14a = 7.4999 V, o14b =
7.4998 V at rest.

**The bus is a virtual ground only above about 20 Hz.**

- C56 couples it into pin 2. At low frequency C56's reactance competes with all five mixing
  resistors in parallel, which shunt the bus to the other voices' wipers.
- COMPUTED corner: 1/(2π · (47k∥10k∥22k∥10k∥22k = 3.2k) · 2.2 µF) = 22.6 Hz.
- SIM, hats input with the other four at 0 V: gain 2.69 at 40 Hz and 1.95 at 20 Hz, against 3.13 at
  1 kHz (−1.3 and −4.1 dB). The bus moves 0.11 V per volt in at 20 Hz.
- Two consequences:
  - The 606's low end rolls off around 20 Hz (BD at 60 Hz: about −0.6 dB).
  - The voices' netlists load their wipers with the mixing resistor to ground. That is exact only
    while the bus stays at 0 V. The pots' own source impedance, up to 12.5k at mid rotation, is in
    series with each mixing resistor in the real circuit, and the corner moves a little lower.
- Taking each voice as a Thevenin source would be exact; the board's voltage interface is within a
  fraction of a dB above 40 Hz.

**Top end.**

- C86 with R189: COMPUTED 15.4 kHz.
- C88 with R190: 21.9 kHz.
- The 2904's 0.6 MHz over IC14A's noise gain (≈15.7): ≈38 kHz.
- SIM, hats input, volume max: 9.91 dB at 1 kHz, 8.89 at 5 kHz, 6.41 at 10 kHz, 3.52 at 15 kHz,
  0.68 at 20 kHz. So −3.5 dB at 10 kHz, which takes some top off the hats.

## 4. Output amplifier IC14B and the jack (p5 F-J 27-35)

| Part | Value | Nodes | Grid [px] | Notes |
|---|---|---|---|---|
| R191 | 22k | vw – r191 | p5 H-28 [3492,1235] | |
| C83 | 2.2/50 | r191 – n14b | p5 H-29 [3555,1235] | "+" on pin 6's side |
| IC14B | JRC2904 | +5 p14b, −6 n14b, out 7 o14b | p5 H-30 [3685,1260] | Pin 8 on +15B |
| R190 | 33k | n14b – o14b | p5 G-30 [3690,1137] | |
| C88 | 220p | n14b – o14b | p5 G-30 [3690,1182] | |
| R194 | 100k | b15b – p14b | p5 I-29 [3528,1372] | |
| C82 | 1/50 | b15b – p14b | p5 H-29 [3530,1330] | Across R194 |
| R192 | 100k | p14b – 0 | p5 I-30 [3647,1372] | |
| C84 | 1/50 | p14b – 0 | p5 H-30 [3650,1330] | Across R192 |
| D36 | 1S2473 | o14b → b15b | p5 G-31 [3860,1195] | Clamp to +15B |
| D37 | 1S2473 | 0 → o14b | p5 H-31 [3860,1325] | Clamp to ground |
| C89 | 2.2/50 | o14b – c89 | p5 H-32 [3902,1250] | "+" on IC14B's side |
| R219 | 47k | c89 – 0 | p5 H-32 [3940,1310] | |
| R218 | 1k | c89 – out | p5 H-33 [3997,1255] | The specifications' 1 kΩ output impedance (S1 p.1) |
| OUTPUT | jack | out – 0 | p5 H-34 [4165,1290] | Tip via R218, sleeve to ground |

**Gain and corners.** IC14B is inverting: −R190/R191 = −1.5. Its + input (half of +15B) is
decoupled by C82 and C84. COMPUTED low corners:

- C87 into VR8 ∥ R191 at full volume: 4.7 Hz.
- C83 with R191: 3.3 Hz.
- C89 into R219 ∥ (R218 + load): 2.3 Hz.

**Volume taper (SIM, hats input, 1 kHz).** The wiper drives R191 into a virtual ground, so VR8 is
loaded by 22k:

| volume | gain | relative to full |
|---|---|---|
| 0.25 | 0.203 | −23.7 dB |
| 0.5 | 0.364 | −18.7 dB |
| 0.75 | 1.158 | −8.6 dB |
| 1 | 3.13 | 0 dB |

**Headphones (note only, not modelled).**

- VR8's wiper also goes out on sub-board connector 24/8 (p5 L-22), then C327 2.2/50, then R354
  33k, then IC13 LA4140 pin 2 (sub board, p5 L-24).
- IC13's supply comes from +6V through the HEADPHONE jack's switch contact (p5 I-33) and connector
  25/9. So the amplifier runs only with phones plugged in.
- With phones in, R354 (33k plus IC13's input) loads VR8's wiper in parallel with R191. That slightly
  changes the volume taper and level at the OUTPUT jack.

## 5. Swing limits (single supply)

Both IC14 halves are 2904s on +15B biased at 7.5 V. The real outputs swing from about 0 V to about
13.5 V (the NJM2904 data sheet: input common mode 0 to V+ − 1.5 V; output 3.5 V p-p min into 2k at
5 V). That is about −7.5 V and +6 V around the bias. The netlist's op-amp clips at ±13.5 V about
ground, so:

- **IC14A** clips in reality once the summed bus current times 47k exceeds about 6 V positive or
  7.5 V negative. SD or CY at their full gain of 4.7 reach that with ≈1.3 V peak at the wiper. The
  model clips much later on the negative side.
- **IC14B** at gain 1.5 clips at volume max when IC14A's output passes about ±4-5 V. The model goes
  on to the diode clamps D36/D37 (−0.6 V and +15.6 V).
- In an overdriven ngspice test (volume max, o14a swinging 12.7 V), the netlist and ngspice differ
  by 3.6 % at the clamps (§7).
- The specifications' 6 Vp-p at AC MAX (volume max, mix knobs centre) is within the range.
- research.md's DS-606 "Saturated" set (VOLUME max) is this stage driven into its real limits. The
  single-supply option is needed to match it.

## 6. Rails (p5 J-O 30-34; no stock crop: sn-p-5 x 3500-3800, y 1650-2250)

All seven are fed from +15V (the MC102C converter's output, p5 B-27; the feed line comes down
column 30 [3707]). Each rail is a series resistor and a 47 µF/16 V capacitor to ground ("47/16 × 7",
p5 O-30). Values read on S1 600 dpi and on the second scan:

| Rail | Series R | Capacitor | Grid [px] | Users seen on the drawings |
|---|---|---|---|---|
| +15B | R193 **1k** | C81 47/16 | p5 K-31 [3765,1725] | IC14 (mixer and output): R188, R194/C82, pin 8 |
| +15C | R199 100 | C80 47/16 | p5 L-31 [3765,1803] | IC11 AN6912 and Q33/Q34 (TRIG OUT): R123, R143-R145, R156 |
| +15D | R217 100 | C93 47/16 | p5 L-31 [3765,1882] | IC15 (metal source band-passes): pin 8, R214, R215 |
| +15E | R216 **160?** | C72 47/16 | p5 M-31 [3765,1960] | Hats (Q36, R173, R175, IC12) and cymbal (Q35, Q40, R180, R196, R202, R207) |
| +15F | R103 100 | C29 47/16 | p5 M-31 [3765,2037] | SD and the noise generator (R101, R104, R147, R119, R151) |
| +15G | R55 100 | C17 47/16 | p5 N-31 [3765,2115] | BD (IC5, R62, R82) |
| +15H | R54 **160?** | C15 47/16 | p5 N-31 [3765,2192] | The accent and TRIG driver on p.4 (R39, Q9, R53/C14, Q11: trig.md) |

Each capacitor sits directly under its resistor; the pairs above follow the wiring (each cap's "+"
goes up to the rail node of the resistor above it). The left-hand labels C93, C72, C29, C17, C15
match.

Readings:

- **R216 and R54** read "160" on S1's 600 dpi page: the middle digit has a 6's ascender, unlike
  R199's, R217's and R103's "100". The second scan is too coarse to tell. Both are rail decoupling,
  so 100 vs 160 Ω makes no difference to an ideal-rail model.
- R193 is clearly "1K". +15B, the mixer's rail, has ten times the others' filtering (COMPUTED
  1k · 47 µF = 47 ms against 4.7 ms).
- **+15AV** (the sub board's toms) is decoupled separately on the sub board: R352 100 and C324 47/16
  from +15V, p5 N-17.

Like the 808's netlists, mix.cir models +15B as an ideal 15 V source. The rail RC matters only if the
battery supply's sag or ripple is modelled.

## 7. Checks (SIM)

**DC point.** o14a 7.4999 V, o14b 7.4998 V, out 0 V.

**Gains and response.** As §3 and §4.

**ngspice** (`compare_circuit.py`, 96 kHz, five decaying sines: BD 60 Hz 2 V, SD 250 Hz 0.6 V,
toms 150 Hz 0.8 V, CY 3.5 kHz 0.4 V, hats 8 kHz 0.6 V):

| Volume | out | o14a | o14b | Note |
|---|---|---|---|---|
| 0.7 | 53 mV max / 5.1 mV RMS (0.9 % of range) | 113 / 10 mV (0.9 %) | 54 / 5.2 mV | |
| 1 | 0.54 V / 18 mV (3.6 %) | | | Overdriven into the clamps, §5 |

## 8. Open questions

1. R216 and R54: 160 Ω or 100 Ω (§6). They don't matter with ideal rails.
2. The single-supply clipping of IC14A and IC14B (§5) needs the solver's single-supply option for
   loud mixes and the DS-606 "Saturated" set.
3. The headphone amplifier's load on VR8 with phones plugged in (§4) is left out.
4. The voltage interface ignores the bus's movement below ≈40 Hz and the pots' source impedance
   (§3).
