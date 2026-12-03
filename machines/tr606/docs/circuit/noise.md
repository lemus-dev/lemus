# TR-606 noise generator: transcription

Netlist: `core/netlists/noise.cir`. Source: service notes (S1) p.5, main board, "Noise Generator",
rows E-I, columns 17-24; the adjustment text and the board layout on p.8. Crop:
`private/tr606/docs/schematic/crops/power-noise-mix.png` (the generator; C51 at its left edge; the
pin-21 run down to the sub board is in `toms.png`'s top right). Second look: the archive/synthfool
scan (`tr606-roland-archive-item.pdf` p.7), which agrees on every value. Grid references are p.5's.
Conventions as `toms.md`.

## 1. Parts

| Part | Value | Nodes (netlist) | Grid | Note |
|---|---|---|---|---|
| Q31 | 2SC945 "Selected (NOISE)" | E nz, B ground, C unconnected | H-21 | p.8 parts list: "15129108A 2SC945(P) Selected (NOISE)"; label "NOISE" under it |
| R151 | 100 | +15F - C54 node | G-23 | not in the netlist |
| C54 | 47/16 | C54 node - 0 | H-23 | not in the netlist |
| R150 | 1M | C54 node - nz (Q31's emitter) | G-22 | not in the netlist |
| C53 | 1/50 | nz (+) - p10b | G-21 | |
| R119 | 680k | b15f (+15F) - p10b | G-20 | |
| R148 | 680k | p10b - 0 | H-20 | |
| IC10B | uPC4558C (target) | + p10b (pin 5), − n10b (pin 6), out wn (pin 7) | G-19 | "IC10 2904 → 4558 for 95 lot ~" (p.5 H-19); p.8: S/N 159500 NJM2904D → uPC4558C |
| R116 | 1M | wn - n10b | F-19 | |
| C36 | 22p | wn - n10b | F-19 | value printed "(22P)" in broken brackets (§4) |
| R117 | 22k | n10b - tm3a | F-21 | |
| TM3 | 10k B, rheostat | tm3a - c55a | F-22 | drawn as a two-terminal variable resistor; "10KB" |
| C55 | 1/50 | c55a (+) - 0 | G-22 | |
| (TP) | | wn | F-18 | dashed circle at IC10b's output with "NOISE LEVEL 1VP-P", dashed to TM3 |

## 2. How it works (COMPUTED unless marked)

- **Source.** Q31's base is grounded and its collector unconnected; +15F → R151 100 (C54 47 µ) →
  R150 1M reverse-biases the emitter-base junction into breakdown. Its noise leaves the emitter
  through C53 into IC10b's + input, biased to 15 × 680/1360 = 7.5 V by R119/R148 (340k: with C53 a
  0.47 Hz high-pass).
- **Gain.** IC10b is non-inverting: R116 1M (C36 22p across it) from the output to pin 6, and
  R117 22k + TM3 + C55 1µ from pin 6 to ground. Midband gain 1 + 1M/(22k + TM3): 46.5 (TM3 at 0) to
  32.3 (10k); 38.0 at mid. Low corner C55 with 22k + TM3: 5.9 Hz at mid (6.1-4.8 Hz). The gain falls
  to 1 above the R116/C36 pole, 7.23 kHz. DC gain 1: the output sits at 7.5 V.
- **Level.** p.5: "NOISE LEVEL 1VP-P" at the TP. p.8 ADJUSTMENT: "Connect AC voltmeter to TP-4.
  Adjust TM-4 so that the reading is 130mV (rms)". Gaussian noise of 130 mV rms reads about 0.85-1 V
  peak to peak on a scope (6.5-8 σ), so the two agree. For the board: 130 mV rms at the TP needs a
  white density at Q31's emitter of 0.13 / (38 × √(7230 × π/2)) = 32 µV/√Hz with TM3 at mid (the
  808's `noiseScaleFor` uses that formula with IC24a's 91.9; the 606's gain is 38.0).
- **Where it goes.** IC10b's output feeds exactly two voices:
  - **Snare:** up from the TP to **C51 0.047** (F-17), into **Q30**'s base, which **R147 1M** biases
    from +15F (Q30's emitter R146 100 to ground, collector from D27: the snare's noise VCA). C51
    blocks the DC.
  - **Toms:** down and across to the sub board, main pin 21 → sub pin 5 (K-19), **DC coupled** into
    R341 22k: the toms' Q309 low-pass takes its bias from the 7.5 V (`toms.md`).
  - Nothing else: the cymbal and hats use the metallic oscillators only. The output's run to pin 21
    crosses the mix bus (R102 / R108 line) without a dot (J-19).
- **Supply.** R119 halves +15F's ripple onto pin 5 and IC10b amplifies it by 38: any ripple on +15F
  reaches the noise ×19. The rails are ideal in the netlist.

## 3. Netlist

- The breakdown noise is an input `nz`, a voltage at Q31's emitter, as in the 808's noise.cir. With
  an ideal source there, Q31, R150, R151 and C54 change nothing and are left out (written in the
  header).
- +15F is an ideal 15 V source (VB15F).
- IC10b: `opamp {gbw} 1e5 {opsat} {sr}` (uPC4558C, the target). Units before S/N 159500 had an
  NJM2904D: `{gbw29} {sat29} {sr29}`, whose 0.6 MHz would put a second pole at 0.6M/38 ≈ 16 kHz (p.8:
  changed "for more NOISE gain margin (higher, distortion-free output) at the sacrifice of battery
  drain").
- TM3 is `P3 tm3a tm3a c55a 10k tm3` (wiper tied to one end), control `tm3` 0.5. As on the 808, the
  level is meant to be set by the white source's scale, not by the trimmer.
- Output `wn` = IC10b's output with its DC (7.5 V nominal; SIM 7.52 V). The snare's C51 removes the
  DC; the toms need it.

## 4. Drawing errors and ambiguities

1. **Test point and trimmer names.** The schematic draws one unnamed "(TP)" at IC10b's output with
   TM3. The p.8 board layout shows only TM1, TM2, TM3; its **TP5** points at a resistor marked "1M
   R116" beside **TM3**, i.e. the schematic's TP. Its **TP4** points at a 4.7k resistor whose
   designator is illegible in the scan (it reads like "R44": R44 4.7k is the accent driver's
   emitter resistor, the TRIG line, p.4). The adjustment text's "TP-4" and "TM-4" don't match:
   there is no TM-4 on the 606. Read as **TP-5 (R116 at IC10b's output) and TM-3**, 130 mV rms. The
   TP-4/TM-4 wording looks carried over from the 808's notes (TP-4 and TM-4 are the 808's noise test
   point and trim).
2. **C36 "(22P)"**: the value sits in broken brackets in both scans (F-19), the way the notes mark
   added or surface-mounted parts (compare "(SURFACE MOUNTING → 0.001)" at C329/C330 on the sub
   board). No lot note says when. Fitted in the netlist (the target is the last revision); without
   it the noise would run to the op-amp's bandwidth (3 MHz / 38 ≈ 80 kHz). UNCERTAIN.
3. 1 Vp-p (p.5) vs 130 mV rms (p.8): consistent for Gaussian noise (§2).

## 5. Checks

SIM (96 kHz): DC output 7.520 V. Response to a 1 mV, one-sample triangle at nz (TM3 at mid): 37.5
(31.5 dB) at 100 Hz-1 kHz, 34.5 at 3 kHz, 25.2 at 7.23 kHz (−3.5 dB), 20.4 at 10 kHz, 10.5 at
20 kHz; 33.1 dB at 6 Hz rising into the C55 corner (the window is too short below that).

Noise run: nz Gaussian, piecewise linear at 48 kHz, scaled for 130 mV rms at wn: SIM wn 7.520 V DC,
130.1 mV rms, 1.05 V peak to peak over 0.43 s.

ngspice (`tools/spice/compare_circuit.py`, nz Gaussian at 96 kHz, 0.15 s): wn max difference 8.6 mV
(0.94 % of its 0.91 V range), rms 2.1 mV.

## 6. Open questions

- The real junction's spectrum (flat? any 1/f or popcorn component?) and the unit-to-unit level
  spread: the TP is trimmed to 130 mV rms, so the level is fixed; the recordings' noise tails can
  check the spectrum.
- Whether C36 was fitted on every unit (§4.2).
