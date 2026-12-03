# TR-606 snare drum, SD: circuit transcription

Netlist: `core/netlists/sd.cir`. Board: main board OP3126-050 (the voice board), service notes
p.5, rows D-H, columns 2-17, and the noise take-off at F-18. Target revision: S/N 161000 on.
Two engineering changes touch the SD:

- **R97/C110 → CR97.** The footnote "※1 R97 // C110 → CR97 … for 100 Lot" (p.5 U 2-7) and the
  R-C network note (EXR-P 4.7k/0.001, S/N 161000) replace the pair with one R-C network of the
  same values. The netlist keeps the two parts.
- **IC10 NJM2904D → uPC4558C at S/N 159500** (p.8 ENGINEERING CHANGES; p.5 H-18 "IC10 2904 → 4558
  for 95 Lot ~"). IC10A, the SD's resonator, is the other half of the noise amplifier IC10B, so
  it changes too.

## Sources and conventions

As in `bd.md`: SN = the service notes renders, SN2 = the second scan (archive PDF page 7 =
synthfool schem-6), crops in `private/tr606/docs/schematic/crops/` (`sd.png` is p.5 +350+700,
`power-noise-mix.png` is p.5 +2150+250). Grid "F-7" is p.5 row F, column 7. Every value was read
in SN and SN2, and they agree; none is uncertain. VR4 50kB is linear (p.8 parts list,
K161B0023-50KB). Transistors are 2SC945(P)/2SA733(P) and diodes 1S2473 (p.5 N-36). Netlist nodes
are in brackets.

## Signals in and out

- **data** (p.5 F-2, the "SD" arrow): CMOS high at about +B (6 V) on SD steps.
- **trig**: the common TRIG line (see `bd.md`, "Signals"). It is 0 V idle, ≈ 4.7 V during PI2's
  ≈ 1.15 ms pulse, and up to ≈ 14.2 V with the accent at AC LEVEL max. The SD reaches it by the
  row-E wire from the TRIG vertical (p.5 E-5) to Q18's emitter. **The accent is TRIG's height;
  the SD has no other accent input.**
- **wn**: the white noise. C51's right end runs right along row E and down at column 18 to the
  "(TP)" (p.5 F-18, marked "NOISE LEVEL 1VP-P"), which is IC10B's output pin 7 (G-19). From pin
  7 the noise also continues down column 18 to the sub board's tom noise. IC10B is the noise
  generator's amplifier (Q31's junction noise, TM3; the noise block). So **wn = IC10B pin 7**. Its
  DC level (IC10B is biased by R119/R148, 680k each, from +15F, i.e. near 7.5 V) is blocked by
  C51 and does not matter here. The p.8 ADJUSTMENT sets it to 130 mV rms at TP-4.
- **out**: VR4's wiper, with R102 10k to the mix bus. That is the same column-17 vertical as the
  BD's R57, into IC14A pin 2 through C56 2.2/50 (p.5 G-24). The netlist ends R102 at ground.

## Part by part

### Trigger gate (p.5 E-G 2-7; crop sd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| R91 | 22k | data – [q19b] | G-5 | |
| R96 | 10k | [q19b] – ground | G-5 | |
| Q19 | 2SC945 | C [q19c], B [q19b], E ground | G-6 | NPN |
| R95 | 10k | [q18b] – [q19c] | F-6 | |
| R97 | 4.7k | trig – [q18b] | F-6 | drawn "(R97) 4.7K" in the dashed CR97 box |
| C110 | 0.001 | trig – [q18b] | F-7 | "(C110) 0.001", SURFACE MOUNTING; R97 ∥ C110 = CR97 |
| Q18 | 2SA733 | C [t], B [q18b], E trig | F-7 | PNP, emitter on the row-E TRIG wire |

This is the BD's gate with C110 across Q18's base-emitter, which holds Q18 off through the TRIG
edges when the SD isn't selected. With data high and TRIG low (the PF lines' RAM-read bursts),
Q18's emitter is at 0 V and nothing happens. SIM: out moves by under 1 µV; with TRIG at 14 V and
data low it moves by under 1 µV too.

### Pulse into IC10A (p.5 F-H 7-9; crop sd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| R98 | 10k | [t] – [a] | G-7 | |
| R99 | 1k | [a] – ground | G-7 | |
| C34 | 0.0033 | [a] – [n] | G-8 | |
| R118 | 47k | [n] – ground | G-9 | |
| R113 | 22k | [n] – [c28] | G-9 | |
| R101 | 100k | +15F – [c28] | F-8 | |
| C28 | 47/16 | [c28] – ground | G-8 | + at [c28] |

COMPUTED:
- Bias: [n] = 15 × 47/169 = **4.172 V**; [c28] = 15 × 69/169 = 6.12 V.
- The trig at [a] is TRIG/11. C34 differentiates it into [n] (source 909 Ω, load R118 ∥ R113 =
  14.98 kΩ) with τ = 3.3 nF × 15.9 kΩ = **52 µs**. The result is a spike of 0.94 × [a] on each
  edge, + on the rise and − on the fall: 0.40 V at TRIG 4.7 V, 1.2 V at 14 V. These are the
  808 SD's input arrangement in a different form (the 808 has R189 ∥ C57 into R190).

### IC10A resonator with the attack switch (p.5 E-G 9-11; crop sd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| IC10A | uPC4558C (target) | + [n] (pin 3), − [v] (pin 2), out [o] (pin 1) | G-10 | pin 8 to +15F drawn here; NJM2904D before S/N 159500 |
| C33 | 0.027 | [v] – [m] | E-10 | |
| C32 | 0.027 | [m] – [o] | E-11 | |
| R112 | 820k | [v] – [o] | E-10 | bridge |
| R107 | 330 | [m] – [k] | F-10 | centre leg, upper |
| R115 | 680 | [k] – ground | F-10 | centre leg, lower |
| Q17 | 2SC945 | C [k], B [q17b], E ground | F-11 | NPN (emitter arrow out); shorts R115 |

COMPUTED (the formulas of `bd.md`; R_s is the centre leg):

| Q17 | R_s | f0 | Q | τ = R112·C | gain at f0 |
|---|---|---|---|---|---|
| off | 1010 Ω | **204.8 Hz** | 14.2 | 22.1 ms (−20 dB 50.9 ms) | 407 |
| saturated | 330 Ω | **358.3 Hz** | 24.9 | 22.1 ms | 1243 |

The decay rate depends on R112 and C alone, so Q17 moves the pitch and the gain but not the
decay. DC: [o] sits at [n] = 4.17 V.

The netlist adds C32's and C33's own loss, RDF32/RDF33 7.2 M across each (a polyester film's
dissipation factor, 0.4 % at the tone): τ 20.7 ms rather than 22.3, as the real units' 17.7-20.8 ms
(improvements.md, accuracy round 10). Q17 has its own model (`Q17M`, inverse gain `q17br`), and
C32/C33 are parameters, for the unit's calibration.

### Attack: Q16, C31 (p.5 D-F 11-12; crop sd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| R106 | 100k | [t] – [q16b] | E-11 | from the row D-E wire that carries [t] over from Q18's collector |
| R104 | 18k | +15F – [q16c] | D-12 | its vertical crosses the [t] wire at D-12 without a dot: see "Crossings" |
| Q16 | 2SC945 | C [q16c], B [q16b], E [e16] | E-12 | NPN emitter follower |
| C31 | 0.47/50 | [e16] – ground | F-12 | + at [e16] |
| R105 | 27k | [e16] – [q17b] | F-12 | |
| R114 | 47k | [q17b] – ground | F-12 | |

During TRIG, Q16 charges C31 with a current that R104 limits to about (15 − V)/18k ≈ 0.75 mA,
i.e. ≈ 1.6 V/ms (COMPUTED). Q17 starts to conduct once C31 passes about
0.65 × 74/47 ≈ 1.0 V. After the trigger C31 runs down R105 and R114 (τ ≈ 0.47 µF × 74 kΩ =
35 ms with Q17 off, faster while its base conducts), and Q17 lets go of R115 over the next
tens of milliseconds. SIM at 1.05 ms into a 4.7 V trig: C31 1.75 V, Q17's base 0.60 V, [k]
≈ 0 V. The pitch then falls from about 307 Hz at 2 ms to 205 Hz by 25 ms (4.7 V), or from 311 Hz
to 205 Hz (14 V); see "Checks".

### Noise envelope and the swing VCA (p.5 D-F 13-17; crop sd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| R100 | 1k | [t] – [d26a] | D-13 | the row D-E wire from Q18's collector |
| D26 | 1S2473 | A [d26a], K [e0] | E-13 | |
| C35 | 0.47/50 | [e0] – ground | F-13 | + at [e0] |
| R120 | 27k | [e0] – [e1] | E-14 | |
| C37 | 0.056 | [e1] – ground | F-14 | |
| R121 | 15k | [e1] – [e2] | E-14 | |
| C38 | 0.0015 | [e2] – ground | F-15 | on the row-F branch that also feeds C52 |
| D27 | 1S2473 | A [e2], K [x] | E-15 | |
| C39 | 0.0022 | [x] – ground | F-15 | |
| Q30 | 2SC945 | C [x], B [q30b], E [q30e] | E-16 | NPN (emitter arrow out) |
| R146 | 100 | [q30e] – ground | F-16 | |
| R147 | 1M | +15F – [q30b] | E-17 | |
| C51 | 0.047 | wn – [q30b] | E-17 | |

This is the 808 SD's snappy section (808 Q48, R194, C56, D54, R188, C54) without the SNAPPY pot.
Here the trig charges the envelope directly through R100 and D26 instead of through an emitter
follower.

COMPUTED:
- C35 charges through R100 with τ = 0.47 ms, to about TRIG − 1 V by the end of the pulse.
- C37 with R120 is 1.5 ms; C38 with R121 is 22 µs.
- R147 gives Q30 a base current of (15 − 0.6)/1M = 14 µA, so Q30 sits saturated, and through
  D27 it holds [e2] near 0.5 V.
- The noise, coupled by C51 at up to some hundreds of µA, drives Q30's base below V_BE on its
  troughs. Each trough lets [x] and [e2] rise toward [e1], so [e2] is the envelope chopped by
  the noise.

SIM: with wn = 0, [e2] peaks at only 0.49 V. With 130 mV rms noise it peaks at 2.1 V (TRIG 4.7 V)
or 7.1 V (14 V), and the snap's −20 dB comes at about 66 ms (4.7 V) or 82 ms (14 V). With
TRIG 4.7 V, C35 reaches 3.57 V at 1.05 ms.

### Noise high-pass and follower (p.5 F-H 13-14; crop sd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| C52 | 0.0018 | [e2] – [hp1] | G-13 | |
| C58 | 0.0018 | [hp1] – [q32b] | G-13 | |
| R153 | 22k | [hp1] – [e32] | G-13 | to Q32's emitter: see "Crossings" |
| R155 | 100k | +15F – [q32b] | F-14 | |
| R152 | 100k | [q32b] – ground | H-13 | |
| Q32 | 2SC945 | C +15F, B [q32b], E [e32] | G-14 | NPN emitter follower |
| R154 | 22k | [e32] – ground | H-14 | |

COMPUTED:
- A unity-gain Sallen-Key high-pass with C = 1.8 nF, R_a = R153 22k (bootstrapped) and R_b =
  R155 ∥ R152 = 50k: f = 1/(2πC√(R_a R_b)) = **2.67 kHz**, Q = √(R_a R_b)/(2R_a) = **0.75**.
- DC: Q32's base 7.5 V less the base-current drop (7.45 V), emitter 6.83 V.

### Sum and LEVEL (p.5 G-H 11-17; crop sd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| C57 | 0.01 | [e32] – [r111a] | G-15 | |
| R111 | 10k | [r111a] – [lv] | G-15 | |
| R110 | 68k | [o] – [r110b] | G-11 | |
| C30 | 1/50 | [r110b] – [lv] | G-11 | + at [r110b] (4.2 V side); its far end runs along row H to VR4's top |
| VR4 | 50kB | top [lv], wiper [out], bottom ground | H-16 | SD LEVEL |
| R102 | 10k | [out] – mix bus (netlist: ground) | H-17 | |

COMPUTED at level 0.8: [lv] sees 10k + (40k ∥ 10k) = 18 kΩ. The tone path therefore gives
18/86 × 8/18 = 0.093 from IC10A's output to out. The noise path is a high-pass at
1/(2π × 0.01 µF × 28 kΩ) = 570 Hz on top of the 2.67 kHz one, and 0.64 × 0.44 = 0.29 in band.

## Crossings (dots checked at 1200 dpi in SN, and in SN2)

- **R104 (D-12).** R104's vertical from +15F down to Q16's collector crosses the row D-E wire from
  Q18's collector to R100. There is no dot (SN at 1200 dpi; SN2 likewise). If it were a junction,
  R104 would hold [t] at 15 × 11/29 = 5.7 V between triggers, so the SD would fire all the time.
  Netlist: R104 feeds Q16's collector only.
- **R153 (G-13).** R153's wire to Q32's emitter crosses the vertical that joins R155, Q32's base
  and R152. There is no dot at the crossing; there are dots at the base node and at the emitter
  node. If it were a junction, R153 would sit across C58. Netlist: R153 bootstraps from the
  emitter, as the 808's R201 does.

## Discrepancies with the research digest

- §7 gives the resonance "with R115 alone 250 Hz (Q ≈ 17)". The centre leg is R107 330 in series
  with R115 680, and Q17 shorts R115, not R107. So the pitch is **204.8 Hz** with Q17 off and
  **358 Hz** with it saturated (SIM settles at 204.5 Hz). 250 Hz is the figure for 680 Ω alone,
  as in the 808's IC14a (249.6 Hz).
- §7 and the brief call Q19 and Q18 the trigger: correct. R97/C110 = CR97 in the target: correct.

## Netlist notes

- Rail +15F is an ideal 15 V source [b15f]. On the board it is +15V through R103 100 Ω with C29
  47/16 (p.5 J-O 30-31). The largest local draw is R104's ≈ 0.8 mA for 1 ms, so the sag is under
  0.1 V.
- TRIG loading, not modelled (ideal trig source): during an SD hit Q18 also charges C35 through
  R100 1k. That is up to ≈ 4 mA at 4.7 V and ≈ 13 mA at 14 V, falling with τ 0.47 ms. Q11's
  emitter (≈ 10-20 Ω) and C14 (47 µF on its collector) supply it with a drop of a few tenths of
  a volt at most. The trigger netlist should carry this load if the SD and the others are wired
  to one TRIG node.
- IC10A is `opamp {gbw} 1e5 {opsat} {sr}` (uPC4558C). Its output sits at 4.17 V on a single 15 V
  supply.
  - An unaccented hit swings it from 2.1 to 6.1 V. A 4558's output stops about 1.5 V above
    ground (models.cir), so that is close to its floor.
  - **With TRIG 14 V the model takes it from −1.1 V to 9.1 V.** The real part would clip at the
    bottom, near 1.5 V. A 2904 (units before S/N 159500) would go to near 0 V.
  - The solver's symmetric ±13.5 V clip cannot show this: the single-supply option is needed
    for IC10A on accented hits.
  - Its + input at 4.17 ± 1.3 V stays in the common-mode range.
- Outputs for debugging: `res` (IC10A out), `env` ([e2], the chopped envelope), `snap` (Q32's
  emitter).

## Checks (SIM)

Run: `tr606circuitrun models.cir,sd.cir --rate 96000 --edge-substeps 8 --edge-be 8`, data = 6 V
from 9 ms, trig 0 → V at 10 ms for 1.146 ms (110 samples), level 0.8. wn is a 130 mV rms random
PWL at 24 kHz for the hit figures, and the suite's four sines (317, 1123, 2203, 3571 Hz, 90 mV
each) for ngspice.

DC operating point:

| Node | Voltage |
|---|---|
| [n], IC10A out | 4.171 V, 4.175 V |
| [c28] | 6.12 V |
| Q32 base / emitter | 7.45 V / 6.83 V |
| Q30 base, [x] | 0.594 V, 5 mV (saturated, no collector current) |
| [e0] to [e2] | 3 mV |

Q16, Q17, Q18 and Q19 are off.

| trig | out peak | tone (IC10A) | noise |
|---|---|---|---|
| 4.7 V | ±0.35 V (noise-led), −20 dB at 64 ms; tone alone ±0.165 V | 307 Hz at 2 ms → 205 Hz by 25 ms; 220.8 Hz averaged over 5-60 ms; +1.93/−2.08 V; τ 22.1 ms (−20 dB 50.9 ms) | [e2] peak 2.1 V; snap −20 dB at 66 ms |
| 14 V | −1.05/+0.96 V, −20 dB at 76 ms; tone alone ±0.42 V | 311 → 205 Hz; +4.91/−5.28 V (would clip at the bottom, above) | [e2] peak 7.1 V; snap −20 dB at 82 ms |

Against ngspice (`tools/spice/compare_circuit.py`, sine noise, 0.3 s):

| trig, rate | out max / rms | res max / rms | env max / rms | snap max / rms |
|---|---|---|---|---|
| 4.7 V, 96 kHz | 14 mV (2.1 %) / 0.59 mV | 3.8 mV (0.10 %) / 0.74 mV | 57 mV (2.8 %) / 2.3 mV | 54 mV (3.2 %) / 2.3 mV |
| 14 V, 96 kHz | 99 mV (5.0 %) / 1.6 mV | 19 mV (0.19 %) / 2.4 mV | 417 mV (6.6 %) / 7.2 mV | 378 mV (6.4 %) / 5.9 mV |
| 14 V, 192 kHz | 16 mV (0.8 %) / 0.43 mV | 8.5 mV (0.08 %) / 0.93 mV | 62 mV (1.0 %) / 1.8 mV | 59 mV (1.0 %) / 1.6 mV |

The 96 kHz peaks are single samples where Q30 switches; they shrink at 192 kHz, so they are a
time-step effect. With a trig whose falling edge lies between samples (1.15 ms), `res` differs by
1.4 % at that edge. That is the PWL being sampled, not the circuit.
