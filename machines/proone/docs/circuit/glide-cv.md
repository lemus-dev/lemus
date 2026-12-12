# Pro-One keyboard CV: DAC, glide, 1 V subtractor, CV OUT / CV IN

Sheet SD121 rev B (TM100A PDF p. 40). Conventions and sources: `README.md`. Values are **Read**
from SD121 and agree with the parts list (PL) unless marked. Crops: `private/docs/schematic/crops/`.
The circled voltages on SD121 ("4.3V", "0–0.3V", ".62V", "1–4V", "0–3V") are quoted where they
appear.

---

## 1. U112 AD558 DAC (crops `sd121-dac.png`, `sd121-glide.png`, `sd121-dac-scale-zoom.png`)

| Pin | SD121 label | Connection |
|---|---|---|
| 1, 2 | DB0, DB1 | ground |
| 3 | DB2 | P00 (U113-4), the first matrix row line |
| 4 | DB3 | P01 (U113-5) |
| 5 | DB4 | P02 (U113-6) |
| 6 | DB5 | P03 (U113-7) |
| 7 | DB6 | P04 (U113-8) |
| 8 | DB7 | P05 (U113-9) |
| 9 | "Ct" with a bubble (CE, active low) | ground |
| 10 | CS (bubble, active low) | **DAC EN** = P20 (U113-26); J101-8; optional **(R1182) 10K** to ground (⚠1, digital interface only) |
| 11 | Vcc | +15 V; **C152 .1** to ground |
| 12, 13 | GND, GND | ground |
| 16 | V OUT | → **R1180 1.5K 1%** → top of **R1181 DAC SCALE 1K trim**; → **R1135 10K** (glide, §2) |
| 15, 14 | V SENSE, V SEL | joined; → R1181's wiper |

- R1181's third terminal is drawn as an open stub (`sd121-dac-scale-zoom.png`): R1181 is a
  rheostat, so 1.5K…2.5K sits between V OUT and the sense/select node. TM §2-12: R1181 alters "the
  gain of the DAC's internal amplifier".
- Data: P00–P05 carry both the matrix row drive and the DAC's 6 bits; the DAC latches on the
  rising edge of DAC EN (TM §2-12).
- Scale (TM §2-12): 83.3 mV per step (1/12 V), "by no accident". Key numbers 1–37 plus 12 are sent,
  so the untransposed DAC output runs 1.083…4.083 V (C0…C3); transposition moves it within
  0…5.25 V (63 × 83.3 mV).
- UNCERTAIN: the AD558's internal feedback resistors (not in our sources) set how R1180/R1181 map to
  gain. COMPUTED requirement: DB2 is 4 LSB, 40 mV on the 2.56 V range, so the gain must be 2.083.
- Calibration (TM §5-1): C3 − C0 at CV OUT = exactly 3.000 V. CORRECTED (R §1.5): C0 reads about
  **0.083 V**, not 0.883 V; the pdftotext layer misreads it, the djvu OCR has 0.083, and
  13 × 83.3 mV − 1 V = 0.083 V.

---

## 2. Glide (crops `sd121-glide.png`, `sd121-glide-rate-zoom.png`)

### 2.1 OTA integrator: U109 amplifier A1 (CA3280) and U110-1

| Part | Connection |
|---|---|
| U109-16 (+IN, A1) | **R1135 10K** ← U112-16 (V OUT) |
| U109-15 (−IN, A1) | **R1136 10K** ← U110-1 (buffer output) |
| **D110**, **D111** (1N914) | anti-parallel between U109-16 and U109-15 (TM: protect the inputs) |
| U109-1 (I_D, A1) | NC: no linearising diodes on this OTA |
| U109-2 (EMITTER, A1) | NC |
| U109-3 (I_ABC, A1) | Q105's collector |
| U109-14 (V+, A1) | +15 V; **C138 .1** to ground |
| U109-13 (OUT, A1) | **C141 .01 mylar** (PL C-012 .01 mylar) to ground; U110-3 |
| U110-3 (+) / U110-2 (−) / U110-1 | follower (½ TL082 "B"); pin 8 +15 V with **C140 .1**, pin 4 −15 V with **C142 .1** |
| U110-1 | "1–4V"; → R1136 (feedback) and **R1176 10K 1%** (§3) |

### 2.2 Current source Q105/Q106 and GLIDE RATE

| Part | Connection |
|---|---|
| **R1164 30K** | +15 V → node E (".62V") |
| **Q106 2N4250** (PNP) | emitter at E; base and collector joined, to ground (a diode). Drawn thermally coupled to Q105 ("t°", dashed, "CURRENT SOURCE") |
| **Q105 2N4250** (PNP) | emitter at E; base = node B ("0–0.3V"); collector → U109-3 |
| **R1167 390K** | +15 V → node N ("4.3V") |
| **R1166 160K** | N → B |
| **R1165 13K** | B → ground |
| **R1139 GLIDE RATE 100K LIN** | CW end and wiper both on B, CCW end to ground: a rheostat B–ground, 0 at GLIDE 0, 100K at 10 |
| **D112 1N914** | anode at N, cathode +5 V |
| **C149 .1** | N → S118's common |

COMPUTED:
- Node B: 0 V at GLIDE 0; at 10, N = 15 × 171.5K/561.5K = 4.58 V and B = 4.58 × 11.5K/171.5K =
  **0.307 V** (SD121: "4.3V", "0–0.3V").
- E ≈ 0.62 V with 0.48 mA in R1164. At GLIDE 0, Q105 and Q106 have equal V_EB, so I_ABC ≈ 0.24 mA.
  As B rises, I_ABC ≈ 0.48 mA·exp(−V_B/V_T): about 3 nA at 0.307 V (V_T = 25.7 mV).
- Shape: the OTA's input difference is clamped to ±0.6 V by D110/D111; beyond ≈±100 mV it gives
  ±I_ABC, so the CV slews linearly at I_ABC/C141, then settles exponentially for the last ~50 mV
  with τ = C141·2V_T/I_ABC (generic OTA, no linearising diodes). At GLIDE 10: 0.3 V/s, so 3 V
  takes ≈10 s; at GLIDE 0, 24 V/ms. TM §1-6: at 10 "a minimum of 3 seconds to skew 3 octaves".
  The 3 nA end depends exponentially on matching and temperature (UNCERTAIN).

### 2.3 S118 GLIDE (AUTO / NORMAL) and AUTO glide

S118 (DPDT slide, poles drawn parallel): common ← C149; AUTO contact ← the **−GATE** line (U114-15,
`env.md`); NORMAL contact → +5 V. Drawn in NORMAL.

- NORMAL: C149 sits between N and a fixed +5 V; nothing happens.
- AUTO: −GATE falls at each new gate. C149 pulls N down by up to 5 V, which drags B negative
  through R1166, turns Q105 hard on and makes the glide fast; when −GATE rises, D112 clamps N and
  discharges C149 (TM §2-13). COMPUTED recovery: C149 × (390K ∥ ~170K) ≈ 12 ms.
- CORRECTED (R §1.3: "C149 couples −GATE into Q105's base"): C149 drives node N; it reaches the base
  through R1166 160K.
- TM §1-6: with AUTO, legato notes glide and detached notes don't.

---

## 3. 1 V subtractor U115-7 and CV OUT driver U115-1 (crop `sd121-cv-out.png`)

| Part | Connection |
|---|---|
| **R1176 10K 1%** | U110-1 → U115-5 (+) |
| **R1177 150K 1%** | U115-5 → −15 V |
| **R1179 150K 1%** | U115-6 (−) → ground |
| **R1178 10K 1%** | U115-7 → U115-6 |
| U115-7 | "0–3V"; → U115-3 (+); → J2's normally-closed contact |
| U115-1 / U115-2 | follower ("CV OUT DRIVER", ¼ LM348): pin 2 tied to pin 1 |
| U115 supplies | pin 4 +15 V, **C150 .1**; pin 11 −15 V, **C151 .1** |
| U115-1 | → **J4 CV OUT** tip; sleeve ground |

COMPUTED: V5 = (150K·V_g − 10K·15)/160K; V7 = V5·(1 + 10K/150K) = **V_g − 1.000 V** exactly with
these ratios. 1 % parts (PL R-108 10K, R-150 150K): ±1 % ratio errors give ±10 mV of offset.

---

## 4. J2 CV IN and the keyboard CV to the voice (crop `sd121-cv-out.png`)

- **J2 CV IN** (mono, switched): tip → the **BD CV** line; normally-closed contact ← U115-7; sleeve
  ground. A plug replaces the internal CV for the voice but not for CV OUT (J4 always carries the
  internal CV).
- BD CV → "⟨B⟩ R121" (OSC A's KYBD input, `osc.md`) and "⟨B⟩ J6" (FILTER CV IN's normally-closed
  contact, `vcf.md`). On SD112 the same line ("KYBD CV, FROM J2 CV IN ⟨A⟩") also feeds S117 for
  OSC B.
- TM §1-10: a cable from CV OUT to CV IN plays normally; a plug in J6 disables KEYBOARD AMOUNT's
  keyboard source.
- Levels: 0.083…3.083 V over C0…C3 untransposed (COMPUTED from §1 and §3).
