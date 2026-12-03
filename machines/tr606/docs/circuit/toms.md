# TR-606 LOW TOM and HIGH TOM (sub board): transcription

Netlist: `core/netlists/toms.cir`. Source: service notes (S1) p.5, the "SUB BOARD" box (OP3126-060,
PCB 291-494C, p.8 parts list), rows I-O, columns 5-21, plus VR5 and R108 on the main board just right
of the box (O-20). Crop: `private/tr606/docs/schematic/crops/toms.png` (the whole box; VR5/R108 lie just
past its right edge). Second look: the archive/synthfool scan of the same drawing
(`tr606-roland-archive-item.pdf` p.7 = synthfool sheet 6, bilevel, lower resolution); it agrees on
every value below. Grid references are p.5's (columns 1-41 across, rows A-V down), to the nearest
cell.

Conventions as `machines/tr808/docs/circuit.md`: "x/y" capacitors are µF/volts; **COMPUTED** is my
arithmetic; **SIM** is `tr606circuitrun` on the netlist (96 kHz); **UNCERTAIN** marks anything not
settled by the sources. Node names are the netlist's.

## 1. Connector (box edge)

Outer numbers are the main board's, inner the sub board's.

| Main | Sub | Signal | Main-board source | Grid |
|---|---|---|---|---|
| 17 | 2 | LT instrument line | "LT" input arrow, H-3, down the main board to the box | K-5 |
| 16 | 1 | TRIG (common trigger) | "TRIG" arrow N-3; the vertical bus at column 6 that also feeds the SD, BD and CY triggers | M-5 |
| 18 | 3 | HT instrument line | "HT" arrow J-3 | N-5 |
| 21 | 5 | white noise, DC coupled | IC10b pin 7 (noise generator, `noise.md`); its line crosses the mix bus without a dot | K-19 |
| 15 | 4 | tom mix out | VR5 L,H TOM LEVEL top | N-19 |

+15V reaches the sub board without a pin number drawn (beside R352, N-17); ground likewise.

What arrives (from the trigger agent's trace of p.4 and my look at it): TRIG is Q11's emitter (accent
driver, R44 4.7k to ground), a positive pulse about as wide as the CPU's PI2 (≈1.15 ms), ≈4.7 V
unaccented and up to ≈14 V accented (AC LEVEL at max). The accent is TRIG's height; the toms have
no other accent wire. LT and HT are CMOS lines at +B (≈6 V) straight from the CPU ports.

## 2. Parts

| Part | Value | Nodes (netlist) | Grid | Note |
|---|---|---|---|---|
| R352 | 100 | b15 (+15V) - b15av | N-17 | makes +15AV |
| C324 | 47/16 | b15av - 0 | N-17 | |
| R303 | 22k | datalt - q303b | K-6 | printed "R203" (§5) |
| R306 | 10k | q303b - 0 | L-6 | |
| Q303 | 2SC945 | C q303c, B q303b, E 0 | K-7 | |
| R307 | 10k | q303c - q304b | K-7 | |
| R308 (CR308) | 4.7k | trig - q304b | J-7 | target: EXR-P R-C network |
| C329 (CR308) | 0.001 | trig - q304b | J-7 | "(SURFACE MOUNTING → 0.001)", "*2 R308∥C329 → CR308 for 100 lot" |
| Q304 | 2SA733 | C tl, B q304b, E trig | J-8 | |
| R301 | 22k | dataht - q301b | N-6 | printed "R201" (§5) |
| R302 | 10k | q301b - 0 | O-6 | |
| Q301 | 2SC945 | C q301c, B q301b, E 0 | N-7 | |
| R304 | 10k | q301c - q302b | N-7 | |
| R305 (CR305) | 4.7k | trig - q302b | M-7 | target: EXR-P |
| C330 (CR305) | 0.001 | trig - q302b | M-7 | "*3 R305∥C330 → CR305 for 100 lot" |
| Q302 | 2SA733 | C th, B q302b, E trig | N-8 | |
| R322 | 10k | b15av - vb | J-9 | |
| C306 | 47/16 | vb - 0 | K-9 | |
| R320 | 22k | vb - p9a | K-9 | |
| R329 | 47k | p9a - 0 | L-9 | |
| R328 | 22k | vb - p9b | N-9 | |
| R330 | 47k | p9b - 0 | O-9 | |
| R312 | 10k | tl - t1 | K-8 | |
| R311 | 1k | t1 - 0 | L-8 | |
| C301 | 0.0047 | t1 - p9a | K-9 | |
| R309 | 10k | th - t2 | N-8 | |
| R310 | 1k | t2 - 0 | O-8 | |
| C307 | 0.0039 | t2 - p9b | N-8 | |
| IC9A | JRC2904 | + p9a (pin 3), − n9a (pin 2), out reslt (pin 1) | K-11 | pin 8 +15AV (drawn at IC9B), pin 4 ground |
| C304 | 0.027 | n9a - m9a | I-10 | |
| C305 | 0.027 | m9a - reslt | I-11 | |
| R324 | 1M | n9a - r9a | I-10 | |
| R325 | 1M | r9a - reslt | I-11 | |
| R323 | 180 | m9a - q307c | J-11 | |
| R318 | 820 | q307c - 0 | J-11 | |
| Q307 | 2SC945 | C q307c, B q307b, E 0 | J-11 | |
| R317 | 680k | env - q307b | K-12 | |
| R319 | 39k | q307b - 0 | J-12 | |
| IC9B | JRC2904 | + p9b (pin 5), − n9b (pin 6), out resht (pin 7) | N-11 | |
| C310 | 0.018 | n9b - m9b | M-10 | |
| C311 | 0.018 | m9b - resht | M-11 | |
| R335 | 1M | n9b - r9b | L-10 | |
| R336 | 1M | r9b - resht | L-11 | |
| R334 | 100 | m9b - q308c | M-11 | |
| R333 | 820 | q308c - 0 | N-11 | |
| Q308 | 2SC945 | C q308c, B q308b, E 0 | M-11 | |
| R331 | 680k | env - q308b | M-13 | |
| R332 | 22k | q308b - 0 | M-13 | |
| R313 | 100k | tl - q305b | L-8 | |
| R314 | 100k | th - q305b | M-8 | |
| Q305 | 2SC945 | C q305c, B q305b, E 0 | L-10 | |
| R315 | 100k | q305c - e306 | L-11 | |
| R316 | 10k | q305c - q306b | L-11 | |
| Q306 | 2SA733 | C env, B q306b, E e306 | L-12 | |
| R321 | 100 | b15av - e306 | K-12 | |
| C302 | 47/16 | e306 - 0 | L-13 | |
| C303 | 0.47/50 | env - 0 | M-12 | |
| R326 | 15k | reslt - c308a | K-13 | |
| C308 | 1/50 | c308a (+) - out4 | K-14 | |
| R327 | 15k | resht - c309a | N-14 | |
| C309 | 1/50 | c309a (+) - out4 | N-15 | |
| R341 | 22k | wn - n1 | K-17 | |
| R342 | 22k | n1 - q309b | J-17 | |
| C315 | 0.018 | q309b - 0 | J-18 | |
| Q309 | 2SC945 | C b15av, B q309b, E q309e | J-17 | drawn upside down; NPN (arrow out) |
| C314 | 0.039 | n1 - q309e | J-16 | |
| R346 | 10k | q309e - nf | J-16 | |
| R347 | 4.7k | nf - 0 | J-15 | |
| C312 | 0.047 | nf - nj | L-15 | its lead crosses the LT output line without a dot |
| D302 | 1S2473 | tl (anode) - tn | L-8 | |
| D301 | 1S2473 | th (anode) - tn | M-9 | |
| R337 | 2.2k | tn - c313a | L-13 | |
| C313 | 0.068 | c313a - 0 | M-14 | |
| R338 | 1M | c313a - nj | L-14 | |
| R339 | 33k | nj - q310b | L-15 | |
| Q310 | 2SC945 | C q310c, B q310b, E 0 | L-16 | |
| R350 | 4.7k | vc - q310c | L-16 | |
| R351 | 10k | b15av - vc | K-17 | |
| C318 | 47/16 | vc - 0 | L-16 | |
| C316 | 0.047 | q310c - h1 | L-17 | |
| R340 | 22k | h1 - 0 | L-17 | |
| R348 | 10k | h1 - noise | L-17 | |
| C317 | 0.01 | noise - 0 | L-18 | |
| R349 | 100k | noise - out4 | L-18 | |
| VR5 | 50k B | top out4 (pin 15), wiper out, bottom 0 | O-20 | p.8: K161B0023-50KB, "L/HT" level |
| R108 | 22k | out - mix bus | O-20 | the bus is IC14a's virtual ground through C56; in the netlist to ground |

## 3. How it works (part values as above; COMPUTED unless marked)

**Trigger gates.** The instrument line (6 V) saturates Q303 (base ≈180 µA through R303/R306), which
pulls Q304's base down through R307; R308/C329 (CR308) hold Q304 off otherwise and speed it up. With
the line high and TRIG low nothing happens: Q304's emitter is at 0 V (SIM: dataht held high, TRIG
low: every node quiet, out within 20 µV). When TRIG rises, Q304 saturates and `tl` follows TRIG
(SIM 4.79 V for TRIG 4.8 V). HT is the same with Q301/Q302 and `th`. Each gated trigger drives three
things: its resonator (through a divider and a capacitor), Q305 (through 100k) and, through its diode,
the noise envelope C313.

**Bias.** +15AV (14.92 V SIM) → R322 → vb (C306 47 µ; 11.57 V) → R320/R329 and R328/R330 (each
22k/47k): IC9's + inputs at 7.88 V, outputs 7.90 V (SIM; the 24 mV is the solver's 1 nS node shunt
through the 2M feedback, the same in ngspice).

**Trigger into the resonators.** `tl` / 11 (R312/R311) is differentiated by C301 into pin 3, whose
source is R320∥R329 = 15k (vb is an AC ground): a spike of ≈ TRIG/11·15/15.9 (0.41 V at 4.7 V, 1.2 V at
14 V), τ = 0.0047 µ × 15.9k = 75 µs; a negative one at TRIG's fall 1.15 ms later. HT: C307 0.0039,
τ = 62 µs.

**Resonators.** Each op-amp has a bridged T from output to − input: two equal capacitors with a shunt
Rs from their junction to ground, bridged by Rf = 2M; the + input carries the bias and the spike. The
T's zeros are the loop's poles: ω0 = 1/(C√(Rf·Rs)), envelope e^(−t/(C·Rf)), Q = √(Rf/Rs)/2.

| | C | Rs | f0 | f0, Rs's 820 shorted | Q | τ = C·Rf | −20 dB = τ·ln10 |
|---|---|---|---|---|---|---|---|
| LT (IC9A) | 0.027 | 180 + 820 | 131.8 Hz | 310.7 Hz (180) | 22.4 | 54 ms | 124 ms |
| HT (IC9B) | 0.018 | 100 + 820 | 206.1 Hz | 625 Hz (100) | 23.3 | 36 ms | 83 ms |

The decay doesn't depend on Rs, so the pitch bend leaves it alone.

**Envelope and pitch bend.** Q305 (base fed from either gated trigger through R313/R314) turns Q306 on
through R316 (≈1.4 mA base); Q306 dumps C302's charge into C303 0.47 µ in tens of µs (SIM: 14.77 V,
held while TRIG is high). C303 runs down through R317+R319 (719k) ∥ R331+R332 (702k) = 355k:
τ ≈ 0.167 s (SIM 15 → 8.15 V in 100 ms, τ ≈ 0.164 s). It drives the two "attack" transistors, whose
collectors sit at 0 V DC (the T's centre is DC-grounded through Rs) and which act as variable
resistors across R318/R333 (inverse and forward conduction on the ±signal):
- Q307: Thevenin 14.8 V × 39/719 = 0.80 V through 36.9k: a few µA of base current, ≈0.8k across R318
  at the start: Rs ≈ 575 Ω, f ≈ 174 Hz, sliding to 132 Hz as C303 runs down (SIM below).
- Q308: 14.8 V × 22/702 = 0.46 V through 21.3k: below conduction; the HT barely bends (SIM).
- Both bases hang on the one C303, so an LT hit also bends a ringing HT and vice versa.

**Noise path.** IC10b's output (7.52 V DC + noise) feeds a unity-gain Sallen-Key low-pass built on
emitter follower Q309: R341 = R342 = 22k, C314 0.039 (to the emitter), C315 0.018 (to ground):
f0 = 1/(2π·22k·√(39n·18n)) = 273 Hz, Q = √(39·18)/(2·18) = 0.74 (the 808's pink filter, same values).
Q309's bias is the noise line's DC (base 7.45 V, emitter 6.82 V, 0.46 mA; SIM), so the line must stay
DC coupled. R346/R347 divide by 0.32 (nf: 2.18 V DC); C312 0.047 puts the filtered noise on nj.
The envelope: D302/D301 charge C313 0.068 from the gated trigger through R337 2.2k (τ = 150 µs: to
≈TRIG − 0.4 V within the pulse; SIM 4.36 V at TRIG 4.7 V), and C313 runs down through R338 1M + R339
33k into Q310's base (≈70 ms). Q310 is a swing VCA: its collector current (R350 4.7k from vc, which
R351 10k / C318 47 µ feed from +15AV) follows the base current, and the noise on nj adds to it; at
TRIG 14 V Q310 starts near saturation, so the noise swells a little after the hit. C316/R340 high-
pass (154 Hz), R348/C317 low-pass (1.59 kHz), R349 100k into pin 4. Q310's DC step at turn-on comes
through C316 as a thump (SIM at `noise`: −0.77 V at TRIG 4.7 V, −3.3 V at 14 V; ≈ −30 / −120 mV at
the wiper).

**Mix.** Pin 4 (out4) sums the LT (R326 15k + C308), the HT (R327 15k + C309) and the noise (R349
100k) passively into VR5 (50k B) and R108 22k from its wiper. At level 0.8 the wiper carries ≈0.21 of
the resonator's swing (COMPUTED from the loads; SIM 0.534 V out for 2.5 V at reslt).

## 4. Netlist notes

- Every part above is in the netlist. Rails: +15V ideal (VB15); +15AV through R352/C324 as drawn.
- CR308 and CR305 are written as R + C (4.7k ∥ 1000p), the R-C network's own values (p.8 parts list
  "EXR-P (1000P, 4.7K)").
- IC9 is JRC2904 (p.5 note "ALL OP AMP'S ARE JRC2904"): `opamp {gbw29} 1e5 {sat29} {sr29}`.
- Outputs: `out` (VR5's wiper), debugging `reslt`, `resht` (IC9's outputs), `env` (C303), `noise`
  (before R349).
- The board must give `wn` with IC10b's DC (≈7.5 V): with wn at 0 V Q309 is off and the toms lose
  their noise.
- No `acc` input: the accent is TRIG's height.

## 5. Drawing errors and ambiguities

1. **"R203" and "R201"** label Q303's and Q301's base resistors (K-6, N-6), in both scans (the same
   drawing). R201 (100 Ω at Q39's emitter, S-11) and R203 (18k at IC12b, T-15) are main-board
   cymbal parts, and R303/R301 are otherwise missing from the sub board's R301-R352: read as R303
   and R301, 22k as printed.
2. The archive scan loses a stretch of the pin-1 (TRIG) line between the pin and CR305's top (M-5..7);
   the service-notes scan draws it continuous. Not a real ambiguity.
3. Crossings without dots, checked at 600 dpi in both scans: the C303/env line crosses the D301/D302
   cathode line (L-13) and IC9A's output (K-12); the Q305 base line crosses the diode line (L-10);
   C312's lead crosses the LT output line (K-15); the noise line (pin 21) crosses the mix bus on the
   main board (J-19).
4. **R332 22k vs R319 39k** (both scans clear): the HT's attack transistor gets too little base drive
   to bend its pitch. If the real HT bends, these are the parts to look at. UNCERTAIN only as design
   intent; the values are legible.
5. "(SURFACE MOUNTING → 0.001)" over C329/C330: the speed-up capacitors were first added on the foil
   side, then replaced with CR308/CR305 ("for 100 lot"); the target has the networks, electrically
   the same.

## 6. Checks (SIM; 96 kHz; datalt/dataht 6 V from 9 ms; TRIG at 10 ms, 1.15 ms wide; wn 7.52 V DC
unless noted; `--edge-substeps 4`)

DC operating point: b15av 14.920, vb 11.567, p9a = p9b 7.879, reslt = resht 7.903, e306 14.920,
Q305/Q306 off (q306b 14.917), env 0, Q310 off (q310c 14.920), Q309 base 7.451 / emitter 6.820,
nf 2.181, out 0.

| Hit | f, first cycle → settled | 1/e | −20 dB (cycle peak) | peak at out | IC9 output swing |
|---|---|---|---|---|---|
| LT, TRIG 4.7 V | 172.7 → 131.2 Hz (132.7 Hz at 83 ms) | 53.8 ms | 120.6 ms | 0.534 V | 5.43-10.40 V |
| LT, TRIG 14 V | 175.5 → 131.2 Hz | 53.6 ms | 120.4 ms | 1.203 V | 2.43-13.50 V (top clipped) |
| HT, TRIG 4.7 V | 205.9 → 204.3 Hz at resht; out reads 200-211 Hz with the noise thump under it | 37.2 ms | 86.1 ms | 0.473 V | 5.84-9.83 V |
| HT, TRIG 14 V | 206.5 → 204.3 Hz (resht) | 37.1 ms | 86.0 ms | 1.386 V | 1.56-13.50 V (top clipped) |

Crosstalk through the shared envelope: an HT hit steps C303, and Q307's base current, partly
leaving by its collector into the LT's T centre, rings the LT at 175 Hz with 0.16 V at reslt (−24 dB
against a direct LT hit at TRIG 4.7 V); an LT hit rings the HT with 0.03 V (Q308 barely conducts).

Noise (wn from `noise.cir`, 130 mV rms at its output): the noise's share of `out`, rms by window after
an LT hit at TRIG 4.7 V: 3.3 mV (11-100 ms), 2.5 mV (100-150), 1.5 mV (150-200), 0.7 mV (200-300)
against the tone's 532 / 191 / 87 / 34 / 14 mV peaks: a quiet tail that outlasts the tone. At TRIG
14 V: 2.5 mV (11-30 ms), 3.9 mV (60-100), 2.6 mV (150-200).

ngspice (`tools/spice/compare_circuit.py`, same inputs), max / rms difference:

| Run | out | reslt | resht | env | noise |
|---|---|---|---|---|---|
| LT 4.7 V | 9.6 / 0.91 mV (0.9 %) | 44 / 4.3 mV | 1.1 / 0.06 mV | 0.36 V / 1.8 mV | 1.2 / 0.29 mV |
| HT 4.7 V | 17.7 / 0.93 mV (1.9 %) | 1.3 / 0.27 mV | 82 / 4.4 mV | 0.36 V / 1.8 mV | 1.4 / 0.25 mV |
| LT 14 V | 27 / 2.3 mV (1.1 %) | 127 / 11 mV | 1.1 / 0.06 mV | 0.43 V / 2.2 mV | 2.7 / 0.70 mV |
| HT 14 V | 53 / 2.1 mV (2.1 %) | 1.3 / 0.26 mV | 246 / 9.8 mV | 0.43 V / 2.2 mV | 3.8 / 0.56 mV |
| both, 14 V, with noise | 80 / 3.3 mV (1.8 %) | 127 / 11 mV | 246 / 10 mV | 0.42 V / 2.2 mV | 6.5 / 0.94 mV |

The env maxima are one sample at the attack. Without edge substeps the solver's trapezoid rings as
Q306 charges C303 in ≈20 µs: env overshoots to 17.9 V (above the rail), and out differs from ngspice
by 5.9 % (LT, TRIG 4.8 V); with `--edge-substeps 4` env peaks at 15.1 V and out differs by 0.24 %;
with 32 substeps of which 8 backward Euler, env stays at 14.77 V. The board needs edge substepping on
TRIG's edges for this voice.

## 7. Open questions

- TRIG's exact height and width come from the trigger netlist (Q11 and the accent stage). Unaccented
  4.7 V, accented to 14 V is what the hits above use.
- The 2904's single-supply output: on accented hits IC9's outputs reach the model's +13.5 V limit
  (a real 2904 on 14.92 V tops out about 1.5 V under it, ≈13.4 V) and come down to 1.6-2.4 V, close to
  where a symmetric-about-ground model and a real single-supply one start to differ. Unaccented hits
  stay within 5.4-10.4 V.
- Not modelled: the 2904's crossover (its output sinks through a weak pull-down; IC9 drives ≈21k
  through C308/C309 at ±5 V, ≈0.25 mA), op-amp input bias currents through the 2M feedback.
