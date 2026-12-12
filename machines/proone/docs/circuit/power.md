# Pro-One power supply and rails: circuit transcription

Sheet SD121 rev B (TM100A PDF p. 40). Conventions and sources: `README.md`. Values are **Read**
from SD121 and agree with the parts list (PL) unless marked. Crops: `private/docs/schematic/crops/`
(`sd121-power-a.png`, `sd121-power-b.png`).

---

## 1. Primary and transformer (Rev 1.2)

- **P1** AC cord (PL E-037) → **F1** (1/4 A slow-blow for 115 V, 1/8 A slow-blow for 230 V; PL E-021
  1/4A 3AG, E-093 1/8A 3AG) → **S2** LINE VOLTAGE (115 / 230, DPDT, box A) and **S1 POWER** (box A)
  → **T1** (PL E-102 "36 VCT TRANSFORMER") primary pins 1–4 (two windings, paralleled for 115 V,
  in series for 230 V).
- Box A on SD121: ECR 94A, 5-13-81, primary "MOVED TO CHASSIS" (Rev 1.2). The inset "REV. 1.1 POWER
  SUPPLY PRIMARY" shows the earlier on-board version (T101, S101, S102); not modelled.
- T1 secondaries: 18 V on pins 8–7 and 18 V on pins 6–5; 7 and 6 joined as the centre tap.
- **J1 / P101** (box B: ECR 106, 8-5-81, "J1 WAS NOT KEYED"): 3 ← T1-8; 4 ← T1-5; 1 ← centre tap,
  and ground on the PCB; 5 keyed; 2 NC.

## 2. Rectifier and regulators

| Part | Connection |
|---|---|
| **D119–D122** (4 × 1N4002) | bridge across J1-3 and J1-4; + output to the positive raw rail, − output to the negative raw rail |
| **C168 2200 µF 25 V** | positive raw rail to ground |
| **C167 2200 µF 25 V** | negative raw rail to ground |
| **U121 78M15** | in (1) ← positive raw; GND (2); out (3) → **+15 V**; **C166 2.2 µF 25 V tant** |
| **U120 78M05** | in (1) ← positive raw (not from +15 V); out (3) → **+5 V**; **C165 2.2 µF 10 V tant** |
| **U119 7905** | in (2) ← negative raw; GND (1); out (3) → **−5 V**; **C164 2.2 µF 10 V tant** |
| **U118 79M15** | in (2) ← negative raw; out (3) → **−15 V**; **C163 2.2 µF 25 V tant** |

COMPUTED: raw rails ≈ ±(18 × √2 − 1) ≈ ±24.5 V unloaded at 115 V mains, under C167/C168's 25 V
rating (tight at high mains). Nominal outputs are the regulators' 15.0 / 5.0 V (±4 % for the
78Mxx/79xx class); no rail is trimmed. TM §2-15: "The slightest change in supply voltage will
affect all tuning adjustments".

## 3. Who uses which rail

| Rail | Users |
|---|---|
| **+15 V** | V+ of U102, U103, U106 (3340, pin 16), U111 (3320, pin 14), U116, U117 (3310, pin 11), U109 (3280, pins 11, 14), U112 (AD558 Vcc); op-amps U101, U104, U105, U107, U108, U110, U115. Bias and pot tops: R123, R1212, R137, R159, R189, R190, R118 (pitch wheel), R119, R139, R160, R1188, R1189, R1210 tops, R120/R140 and R1138 tops, R1199/R1209 (sustain), R1120 (noise), R1112, R1141, R1164, R1167, R1108 |
| **−15 V** | op-amp V− (pin 11 of the LM348s, pin 4 of TL082/5532), U109 V− (pin 4), U111 Iee via R1155 1.5K, the 3320 R_B resistors R1149–R1151, R177 (OSC A pulse), R197 and R1104 (triangle offsets), R1175, R1168, R1177, R117 (pitch wheel), R1111/R1110 (−1 V divider), S116 LO FREQ, R1138's bottom |
| **+5 V** | U113 (8021), U114 (4049, C154), DS101 anode, R1183, S118 NORMAL, D112, S130 DRONE |
| **−5 V** | V− of U102, U103, U106 (3340, pin 3) and their scale resistors (R128–R130, R148–R150, R192, R193); V− of U116, U117 (3310, pin 6); the ATTACK/DECAY/RELEASE dividers (R1196, R1198, R1200, R1206–R1208); PULSE WIDTH pot tops (R165, R187); R120/R140 bottoms; Q101's collector; Q102's emitter and R1101 |

Decoupling drawn: C101/C102 (U101), C104, C107 (U102), C111, C112 (U103), C120/C121 (U105), C123,
C124 (U106), C134/C135 (U108), C138, C139 (U109), C140/C142 (U110), C146 (U111), C150/C151 (U115),
C152 (U112), C154 (U114), C159, C160 (U116); all .1 µF (PL C-045 .1 50V).

## 4. Notes

- SD121's "LAST" table lists R1211 as the last resistor; R1212 (OSC B initial frequency, SD112
  ECN C) came later and is not in the table. "NOT USED: R1000–1009".
- Ground: one ground symbol (▽) throughout; the sheets don't separate analog and digital grounds.
