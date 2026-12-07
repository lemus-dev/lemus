# Semiconductors (models.cir)

Every netlist's transistors and diodes come from `core/netlists/models.cir`, which the tools put in
front of each netlist (`circuitrun models.cir,<netlist>.cir`; `tools/spice/suite.py`). The solver's
devices (`core/circuit.h`): Gummel-Poon DC without charge storage (IS BF BR NF NR VAF ISE NE ISC NC;
no RB, RE, RC, IKF: ohmic drops and the high-current fall of h_FE are not modelled), diodes (IS N
RS, no breakdown), JFETs Shichman-Hodges (VTO BETA LAMBDA IS N), op-amps as X elements.

Data sheets: `private/minimoog/docs/datasheets/` (**DS**). The TI 1973 databook pages, the Siliconix
1977 FET pages, the CA3046, uA726, 2N4360 and 1N821 sheets are listed in `private/minimoog/docs/
SOURCES.md`; the sheets added for this fit (2N3415, 1N34A, 1N914, 1N4004, 1N458A, 741) in
`datasheets/SOURCES.md`, with URL and SHA1.

**Method.** Each model gives its sheet's 25 °C typical figures at the sheet's test conditions, out
of the solver's equations at its nominal 27 °C (`kVt` = 25.864 mV, as SPICE's TNOM). Where a sheet
gives only a min-max range, the target is the range's geometric middle. Every number in the
"Model gives" columns below was checked in ngspice 47 on the same `.model` lines (a V_BE sweep at
the stated V_CE, a forced I_C / I_B for saturation, a current into each diode); the solver's
equations give the same to 0.1 %.

## 1. Which part where

| Model | Board / netlist | Designators |
|---|---|---|
| **TIS97** | 4 filter.cir | ladder Q2, Q3, Q10, Q11, Q19, Q20, Q23, Q24, Q29, Q30; buffer Q5-Q8; VCA Q13-Q16, Q18, Q21; A-440 Q22 (pre-amp Q27, Q32 not in a netlist yet) |
| | 2 contour.cir | Q4_18 (board 4's Q18 as the loudness output's load) |
| **TIS92** | 4 filter.cir | Q28 (expo, matched to Q26) (lamp driver Q34 not yet) |
| | 2 keyboard.cir | Q11 (current source, with Q9) |
| **TIS93** | 4 filter.cir | Q26 (expo) (Q31 not yet) |
| | 2 keyboard.cir | Q9 |
| | 2 contour.cir | Q5, Q16 (attack switches), Q8, Q19 (sustain followers), Q21 (output follower) |
| **2N3392** | 2 contour.cir | Q1, Q4, Q15, Q25 (flip-flops), Q6, Q7, Q17, Q18 (decay), Q20 (trigger), Q22, Q3, Q2 (followers) |
| | 2 keyboard.cir, kbd.cir | Q23, Q14 (track-and-hold pair) |
| | 3 noise.cir | Q12, Q4, Q3, Q6 (Q15, the source, is a stand-in: breakdown voltage + noise, no .model) |
| | 3 modmix.cir | Q18, Q17 |
| | 4 filter.cir | Q4 (A-440 buffer) (Q25 not yet) |
| | 1 oscold.cir | Q1, Q2, Q3, Q4, Q12, Q38 |
| **2N3415** | 2 contour.cir | Q12 (V-TRIG switch; the schematic says 2N3392, the parts list 2N3415), Q26 (+9.3 V follower) |
| **2N4058** | 4 filter.cir | output stage Q1, Q12, Q17; A-440 Q9 (pre-amp Q33 not yet) |
| | 2 keyboard.cir, kbd.cir | Q24 |
| | 3 modmix.cir | Q7 |
| | 1 oscold.cir | Q8, Q9, Q11 |
| **2N4402** | 1 oscold.cir | Q5, Q6 (Schmitt), Q10 (reset) |
| **CA3046** | 1 oscold.cir | IC2 (QA, QB, QC); SG3821 on dwg 08-001 |
| **E402** | 1 oscold.cir | Q7 (J7A, J7B); LS3954 on dwg 08-001 |
| **2N4303** | 2 keyboard.cir, kbd.cir | Q13 (sampling switch), Q10 (follower) |
| **1N34A** | 2 contour.cir | CR1, CR3, CR6, CR8, CR10 |
| **1N4004** | 2 contour.cir | CR2, CR4, CR7, CR9 (dwg 1437: CL-1) |
| | 2 keyboard.cir, kbd.cir | CR5 |
| **1N914** | 4 filter.cir | CR3, CR4 (drawn "SG3246"; the 1N914 is the stand-in) |
| | 2 contour.cir | DBV20 (not a part: the stand-in for Q20's emitter-base breakdown) |
| **1N458A** | 4 filter.cir | CR1, CR2 (CL1 the alternate) |
| **741** | 1 oscold.cir | IC1, IC3, IC9 |

Not models: `KEYSW` (keyboard.cir, kbd.cir), the key contacts' MOSFET stand-in, stays in those
netlists. The power supply board (MPS-U55, MPS-U05, 1N821, TIS93, 1N458A) has no netlist yet.

**Netlist bug found on the way (filter.cir, not changed here):** `CR1 0 k 1N458A`, `CR2`, `CR3`,
`CR4` start with C, so the parser reads them as capacitors of "1N" = 1 nF (the exported SPICE deck
shows `cr1 n_k n_p10 1e-09`). The output clamps and the A-440's amplitude-limiting diodes are
missing; contour.cir's convention (DCR1 ...) fixes it.

## 2. Bipolar transistors

The TI 1973 sheets print each type's die: chip
**N21** is the TIS94-TIS99 and A5T3391/3392, sold in beta selections; **P20** the TIS93 and 2N4402;
**N24** the TIS92; **P18** the 2N4058. Types on one die share IS and ISE here, with BF (and VAF,
§3) from their own selection.

| Model | Parameters | Sheet figures used | Model gives | Assumed |
|---|---|---|---|---|
| **TIS97** NPN | IS 5.47e-14, BF 1005, BR 4, **VAF 70**, ISE 1.40e-13, NE 1.5 | DS TI pp. 4-518/519 (TIS94-TIS99): at 5 V, 100 µA h_FE 250 / **340** / 700, h_fe 250 / **440** / 800, V_BE 0.45-0.65 V (no typ), h_ie 115 kΩ, y_fe 3.8 mmho, h_re 30e-4, h_oe 11 µmho; C_cb 1-4 pF; V(BR)CEO 40 V | V_BE **0.550** V, h_FE **340**, h_fe **440** at 100 µA; h_FE 98 / 190 / 535 / 730 at 1 µA / 10 µA / 1 mA / 10 mA; g_m at 100 µA 3.87 mS (y_fe 3.8: NF 1) | NE 1.5 (SPICE's default; NE 2 fits the same two figures with BF 590 and h_FE 67 at 1 µA); V_BE the range's middle; BR (nothing on the sheet; no TIS97 here saturates); VAF §3 |
| **2N3392** NPN | IS 5.47e-14, BF 247, BR 4, **VAF 170**, ISE 1.40e-13, NE 1.5 | DS TI pp. 4-206/207 (A5T3392, "plug-in replacement for 2N3392", chip N21): h_FE 150-300 at 4.5 V, 2 mA; h_fe 150-500; V(BR)CEO 25 V; I_CBO ≤ 100 nA | h_FE **212** at 2 mA (h_fe 224); V_BE 0.629 V at 2 mA; h_FE 166 / 119 at 100 / 10 µA | IS, ISE the TIS97's (same die; no V_BE on the sheet); VAF by §3's h_FE × V_A |
| **TIS92** NPN | IS 7.05e-15, BF 158, BR 3.26, VAF 100 | DS TI pp. 4-516/517: at 2 V, 50 mA h_FE 100 / **160** / 300, V_BE 0.6 / **0.77** / 1.0; V_CE(sat) **0.04** / 0.25 V at 50 / 5 mA | V_BE **0.765** V, h_FE **160** at 50 mA; V_CE(sat) **0.040** V (V_BE(sat) 0.774) | one IS with the TIS93 (below); VAF, no ISE: nothing on the sheet |
| **TIS93** PNP | IS 7.05e-15, BF 158, BR 1.30, VAF 100 | same sheet: h_FE **160**, V_BE **-0.76** V at -2 V, -50 mA; V_CE(sat) **-0.06** V | V_BE 0.765 V, h_FE 160; V_CE(sat) **0.060** V | as the TIS92 |
| **2N4402** PNP | IS 7.05e-15, BF 85.6, BR 1.30, VAF 100 | DS TI pp. 4-340/341 (JEDEC min-max; "uses chip P20"): h_FE 50-150 at 2 V, 150 mA; ≥ 30 at 1 mA, ≥ 50 at 10 mA (1 V); V_BE(sat) 0.75-0.95, V_CE(sat) ≤ 0.4 at 150 / 15 mA; f_T ≥ 150 MHz | h_FE **87** at 150 mA (87 at 1 and 10 mA); V_BE(sat) 0.80, V_CE(sat) 0.06 V | IS, BR, VAF the TIS93's (same die) |
| **2N3415** NPN | IS 7.05e-15, BF 300, BR 3.26, VAF 100 | DS Central 2N3414-17 (no GE sheet found): h_FE 180-540 at 4.5 V, 2 mA; h_fe ≥ 180; V_CE(sat) ≤ 0.3, V_BE(sat) ≤ 0.85 V at 50 / 3 mA; 500 mA | h_FE **312** at 2 mA; V_CE(sat) 0.050, V_BE(sat) 0.771 V | IS, BR the TIS92's (the same 25-40 V, 400-500 mA epoxy class); VAF |
| **2N4058** PNP | IS 1.155e-14, BF 339, BR 4, VAF 80, ISE 5.49e-14, NE 1.5 | DS TI pp. 4-311/312 (JEDEC min-max, chip P18): h_FE 100-400, h_fe 100-550 at -5 V, -100 µA; V_BE -0.5 to -1 V at -1 mA; V_CE(sat) ≤ -0.7 V at -10 / -0.5 mA | h_FE **199**, h_fe **233** at 100 µA; V_BE 0.650 V at 1 mA; h_FE 132 / 261 at 10 µA / 1 mA; V_CE(sat) 0.05 V | V_BE 0.65 V at 1 mA (the sheet's window is useless: an estimate for a low-level die smaller than P20); VAF, BR: typical small-signal PNP values |
| **CA3046** NPN | IS 9.55e-16, BF 144, BR 0.1, VAF 99, ISE 7.50e-15, NE 1.39 | DS Intersil 2001: V_BE **0.715** V at I_E 1 mA and 0.800 at 10 mA (3 V); h_FE **54** at 10 µA, **100** at 1 mA and 10 mA; h_fe **110**, h_ie 3.5 kΩ, h_oe 15.6 µS, h_re 1.8e-4 at 1 mA; V_CE(sat) 0.23 V at 10 / 1 mA; f_T 550 MHz | V_BE **0.715** V at 1 mA, 0.775 at 10 mA; h_FE **54 / 100** at 10 µA / 1 mA, h_fe **110**; h_FE 118 at 10 mA; V_CE(sat) 0.12 V | BR (an integrated NPN's; the sheet's V_CE(sat) is mostly RC). The 10 mA V_BE and h_FE miss by the ohmic drop and the roll-off the solver lacks; the expo pair runs at tens of µA |

**V_BE at the stated current.** The TIS92/TIS93 sheets give V_BE only at 50 mA, which includes the
ohmic drop of RE and RB/β; with no RE/RB the fit counts it as junction voltage, so at 1 mA the
models (0.664 V) are probably 20-40 mV high. Where these parts sit in pairs (Q26/Q28, Q11/Q9) the
error cancels.

**One IS for the TIS92 and TIS93.** Their typicals are 0.77 and 0.76 V. Fig. 9-11 note 3 has Q26
and Q28 (the filter's expo pair) matched to ±3 mV at 20 mA, and the keyboard's Q11/Q9 are a
matched pair; TI sold them as matched complementary pairs (TIS92M/TIS93M). Fitting each to its own
typical would leave a 10 mV mismatch, which in the expo pair scales the ladder current by 0.68
(0.56 octave of cutoff). Both models take 0.765 V at 50 mA, within 5 mV of each sheet.

**BR from V_CE(sat).** Without RC, the TIS92/TIS93 V_CE(sat) typicals give BR 3.26 / 1.30 (a lower
bound: any collector resistance would leave less of the 40 / 60 mV to the junctions). It matters
where they saturate: the contour's attack switches Q5/Q16 at up to 90 mA (ATTACK fully
anticlockwise, R7 100 Ω). For the 2N3415 and 2N4402 BR is their die-mate's; for the 2N3392 and 2N4058
no sheet constrains it beyond a loose maximum and BR 4 is a typical value. It sets V_CE(sat) where
they saturate: the contour's flip-flops (Q1/Q4, Q25/Q15) and Q20, oscold.cir's Schmitt Q12.

**h_FE rising with current (ISE).** Where a sheet gives h_fe beside h_FE at one current (TIS97,
2N4058, CA3046), h_fe > h_FE says the static gain still rises there: with I_B = I_C/BF + ISE
exp(V_BE/NE V_T), the pair fixes BF and ISE for a chosen NE (h_FE⁻¹ − h_fe⁻¹ = x (1 − 1/NE), x the
ISE share of I_B). The CA3046's third figure (54 at 10 µA) fixes NE too: 1.39. For the TIS97 and
2N4058, NE 1.5 is assumed. Types without such a figure have no ISE (flat h_FE).

## 3. The TIS97's Early voltage

**The question.** At 100 µA, 5 V the TIS97 sheet gives h_oe 11 µmho and h_re 30e-4. Read as
1/r_o, h_oe gives V_A + V_CE = I_C/h_oe = 9.1 V; read as base-width modulation, h_re = V_T/V_A gives
8.6 V. The same die as the TIS98 (1 mA: h_oe 6 µmho, h_re 1.5e-4) gives about 170 V by the same
readings.

**Why neither reading is the Early voltage.** h_oe is measured with the base open to AC (i_b = 0).
Then v_ce drives the collector-base feedback z_μ, whose current flows into the base and is
multiplied by the transistor: h_oe = 1/r_o + (1 + h_fe)/z_μ, and h_re = h_ie/z_μ. So
(1 + h_fe)·h_re/h_ie is the base-feedback part of h_oe, whatever z_μ is:

| Type, point | h_fe | h_ie | h_re | (1 + h_fe)·h_re/h_ie | h_oe (sheet) | 1/r_o left | z_μ = h_ie/h_re |
|---|---|---|---|---|---|---|---|
| TIS97, 100 µA | 440 | 115 kΩ | 30e-4 | **11.5 µmho** | 11 | ≈ 0 | 38 MΩ |
| TIS98, 1 mA | 240 | 6.4 kΩ | 1.5e-4 | **5.7 µmho** | 6 | ≈ 0.3 | 43 MΩ |
| TIS99, 10 mA | 130 | 0.5 kΩ | 0.9e-4 | 23.6 µmho | 50 | **26.4** | 5.6 MΩ |
| CA3046, 1 mA | 110 | 3.5 kΩ | 1.8e-4 | 5.7 µS | 15.6 | **9.9** | 19 MΩ |

At 100 µA and 1 mA the whole of h_oe is base feedback, so it says nothing about r_o (the output
conductance VAF models). And z_μ is the same 38-43 MΩ at both currents: a capacitance, not base-width
modulation (whose r_μ ∝ β r_o ∝ 1/I_C would be ten times smaller at 1 mA). 40 MΩ is the 1 kHz
reactance of 4.0 pF, the top of the sheet's C_cb 1-4 pF. The TIS97's 11 µmho and 30e-4 are its
collector-base capacitance seen at 1 kHz through a 115 kΩ input; "9 V" is an artefact. Only at
10 mA (TIS99), where r_π is 500 Ω and the capacitance no longer dominates, is an r_o left: 26.4 µmho,
V_A ≈ 10 mA / 26.4 µS − 4.3 V = **370 V** (195 V if all of h_oe were r_o). Its h_re part (r_μ =
5.6 MΩ ≈ 148 r_o, about β r_o as base-width modulation should be) agrees.

**Decision: VAF 70.** One die sold as beta selections (TIS97 40 V and TIS99 65 V V(BR)CEO, the
higher-beta part the lower-voltage one) differ in base Gummel number, which sets both β (∝ 1/Q_B)
and V_A (∝ Q_B): h_FE × V_A is roughly constant. TIS99: 125 × 195-370 V ≈ 25 000-46 000 V;
about 35 000 V, the middle, over the TIS97's h_FE of 535 at 1 mA gives 65 V: **VAF 70**. The same
product gives the 2N3392 (h_FE 212) **VAF 170**. Defensible range for the TIS97: about 40-120 V.
Not 9 V.

**What it changes** (solver, filter.cir with these models, 200 Hz, CUTOFF fully open; EMPHASIS
threshold by bisection at CUTOFF 0.5, REGEN CAL mid; scratch scripts, not in the repo):

| TIS97 VAF | buffer gain, ladder (t1−t2) → o | o at rest | self-oscillation from EMPHASIS | HIGH OUTPUT at vcont 5 V |
|---|---|---|---|---|
| 100 | 37.83 dB | 2.74 V | 0.9409 | — |
| **70** | **37.83 dB** | **2.87 V** | **0.9412** | **1.441 V** |
| 40 | 37.75 dB | 3.16 V | — | — |
| 9 | 36.60 dB | 4.30 V | 0.9631 | 1.266 V |

Between 40 and 100 V the buffer's gain moves under 0.1 dB (and between 70 and 100 V the threshold
by 0.0003 of the pot's rotation); 9 V would cost 1.2 dB of buffer gain, move the emphasis threshold by 0.022 of rotation,
the buffer's rest point by 1.4 V, and the VCA's output by 1.1 dB.

## 4. JFETs

| Model | Parameters | Sheet figures used | Model gives | Assumed |
|---|---|---|---|---|
| **E402** N dual | VTO -1.54, BETA 0.583 mA/V², LAMBDA 0.01 | DS Siliconix p. 3-81 (JEDEC-style min-max): I_DSS 0.5-5 mA; g_fs 1-4 mS at V_GS 0 and 0.6-1.6 mS at 200 µA (V_DG 20 V); V_GS(off) -1 to -4.5 V; V_GS -0.2 to -4 V at 200 µA; g_os ≤ 35 / ≤ 10 µmho; I_G ≤ 200 pA; |V_GS1 − V_GS2| ≤ 20 mV | I_DSS **1.66** mA, g_fs **2.15** / 0.75 mS, V_GS -1.00 V at 200 µA, g_os 1.7 µmho there (least squares in log over the five middles) | square law (the sheet's V_GS(off) at 1 nA is not the square-law VTO); gate IS 1e-14; the two halves identical. The 2N3954 / LS3954 (dwg 08-001's part, DS `2n3954-family-p49.pdf`) has the same I_DSS and V_GS(off) ranges |
| **2N4303** N | VTO -3.5, BETA 0.478 mA/V², LAMBDA 0.004 | DS Siliconix p. 3-26: I_DSS 4-10 mA, g_fs ≥ 2 mS, g_os ≤ 50 µmho (20 V, V_GS 0); V_GS(off) ≤ 6 V in magnitude (no minimum on this sheet); I_GSS ≤ 1 nA | I_DSS **6.32** mA, g_fs **3.61** mS, g_os 23 µmho; V_GS -1.04 V at 3 mA (Q10, the follower) | VTO -3.5 V (the middle of the -2 to -6 V usually quoted); LAMBDA for half the g_os limit |

## 5. Diodes

| Model | Parameters | Sheet figures used | Model gives | Assumed |
|---|---|---|---|---|
| **1N914** | IS 5.26e-9, N 1.934, RS 0.356 | DS Vishay 1N914 Fig. 1 (25 °C forward curve, digitised 2 µA-100 mA); V_F ≤ 1 V at 10 mA; I_R ≤ 25 nA at 20 V | within **2.7 mV** of the curve: 0.263 / 0.493 / **0.608** / **0.727** / 0.874 V at 1 µA / 100 µA / 1 mA / 10 mA / 100 mA | — (also the stand-in for the SG3246 and the 1N458A) |
| **1N458A** | as the 1N914 | DS NTE 1N456A-1N459A: V_F ≤ 1.0 V at 100 mA, BV ≥ 150 V (no curve found) | 0.874 V at 100 mA; reverse current IS = 5 nA | the 1N914's curve |
| **1N4004** | IS 9.34e-8, N 2.07, RS 0.036 | DS Vishay 1N4001-7 Fig. 4 (25 °C, 300 µs pulses, digitised 12 mA-1.3 A); V_F ≤ 1.1 V at 1 A | within **3.6 mV** over 12 mA-1.3 A: **0.620** V at 10 mA, 0.747 at 100 mA, 0.903 at 1 A | below 10 mA an extrapolation: 0.497 V at 1 mA, 0.374 at 100 µA. Diodes Inc.'s curve (DS) runs about 0.08 V higher at 10 mA: the vendors differ |
| **1N34A** | IS 2e-7, N 1.45, RS 59 | DS MCC 1N34A: V_F ≤ 1.0 V at 5 mA (I_F ≥ 4-5 mA at 1 V), I_R ≤ 30 µA at 10 V, ≤ 500 µA at 50 V, C_J 0.8 pF | 0.174 V at 20 µA, 0.378 at 1 mA, **0.675** at 5 mA, 1.0 V at 10 mA | no typical curve found: IS, N germanium point-contact values (0.17 V at 20 µA, inside the 0.1-0.25 V such diodes show); RS so 1 V passes 10 mA, twice the minimum. The reverse leakage is contour.cir's RLK10 (2 MΩ: 5 µA at 10 V, a sixth of the maximum), not the model |

## 6. Op-amps (X elements)

Only oscold.cir uses them (IC1, IC3, IC9, 741). models.cir defines `gbw741=1meg gain741=2e5
vsat741=9 sr741=0.5`; oscold.cir still sets its own `gbw741 gain741 vsat741` (the later definition
wins) and passes no slew rate (`{sr741}` would be the fourth argument).

| Param | Value | DS TI uA741 (SLOS094H, and its revision history for the classic figures) |
|---|---|---|
| gbw741 | 1 MHz | rise time 0.3 µs at unity gain (f_T ≈ 0.35/t_r ≈ 1.2 MHz; the classic 1 MHz) |
| gain741 | 2e5 | A_VD 200 V/mV typ (20 min) |
| vsat741 | 9 V | V_OM ±14 V typ into 10 kΩ from ±15 V (the classic figure; Rev H prints ±14.95): 1 V inside each rail, ±9 V on the Minimoog's ±10 V. The solver clips symmetrically about ground (IC1 and IC9 run from 0 and -10 V: oscold.cir's note) |
| sr741 | 0.5 V/µs | SR 0.5 V/µs typ at unity gain |

## 7. What changed against the provisional models

Same netlists, provisional (generic) models against these (48 kHz):

- **Filter:** cutoff +0.03 octave at CUTOFF 0.2-0.8 (the ladder's tail current +1.5-2.3 %; the
  shared TIS92/TIS93 IS keeps the expo pair balanced as before); buffer gain 37.49 → 37.83 dB; the
  buffer's rest point (o) 2.98 → 2.87 V; EMPHASIS threshold 0.948 → 0.941 (CUTOFF 0.5); **HIGH
  OUTPUT +0.9 dB at vcont 5 V, +1.4 dB at vcont 1 V** (lower TIS97 V_BE in the VCA's tail
  transistors, plus the buffer gain).
- **Contour:** peaks 4.53 → 4.46 V (filter) and 5.32 → 5.25 V (loudness); the resting floor
  -0.13 → -0.22 V (filter) and -0.75 → -0.80 V (loudness): the 1N4004 now drops 0.50 V at 1 mA
  (0.60 before) and the 2N3392's V_BE is 44 mV lower. Attack t90 within 1 %.
- **Keyboard:** the string current 8.418 → 8.412 mA (-0.08 %: 2.7 mV at the top key, which
  `kbd.cir`'s Keyboard::tapVolts may want); C6 sits 0.85 V below the output instead of 1.1 V (the
  2N4303's V_GS at Q10's 3 mA), which shifts the glide's up/down asymmetry (keyboard.md §7).
- **Noise:** white and pink gains unchanged (< 0.01 dB); red -0.25 dB at 100 Hz. Q12's collector
  rests at -5.43 V (was -5.92).
- **Modmix:** the output's offset at zero input 41 → 59 mV.
- **oscold.cir** overrides CA3046, 2N4402 and E402 with its own provisional lines until they go;
  its 2N3392 and 2N4058 come from here.

## 8. Open questions

- The TIS97's VAF rests on an argument (§3), not a figure: a curve-tracer measurement of a real
  TIS97 (or any measured Model D filter's buffer gain) would settle it.
- 2N4058 V_BE, the 1N34A's and 1N458A's forward curves, the 1N4004 below 10 mA: no typical figure
  found. The SG3246 (filter CR3/CR4) and SG3821 have no sheet.
- No RE/RB/RC/IKF in the solver: V_BE at tens of mA, h_FE above a few mA and V_CE(sat) are
  junction-only.
