# Pro-One VCF: CEM3320 U111, cutoff CV summer U115-8, resonance loop

Sheet SD112 rev D (TM100A PDF p. 41). Conventions and sources: `README.md`. Values are **Read**
from SD112 and agree with the parts list (PL) unless marked. Crops: `private/docs/schematic/crops/`.
Data-sheet facts are from the CEM3320 sheet printed in TM100A's appendix (text in
`private/docs/manuals/tm100a/tm100a_layout.txt`, around line 2470).

---

## 1. U111 CEM3320 (crops `sd112-vcf.png`, `sd112-mixer-bus.png`)

### 1.1 Pins

| Pin | SD112 label | Connection |
|---|---|---|
| 1 | IN A | mixer bus (R1147, R1148, R1152, `mixer-noise.md`); **R1159 100K** from pin 7 |
| 7 | OUT A | R1159; **R1161 91K** → pin 2 |
| 5 | CAP A | **C148 150 pF** to ground |
| 2 | IN B | R1161; **R1160 100K** from pin 6; **R1151 240K** to −15 V |
| 6 | OUT B | R1160; **R1158 91K** → pin 17 |
| 4 | CAP B | **C147 150 pF** to ground |
| 17 | IN C | R1158; **R1154 100K** from pin 15; **R1149 240K** to −15 V |
| 15 | OUT C | R1154; **R1153 91K** → pin 18 |
| 16 | CAP C | **C144 150 pF** to ground |
| 18 | IN D | R1153; **R1156 100K** from pin 10; **R1150 240K** to −15 V |
| 10 | OUT D | R1156; **C143** (§3) |
| 11 | CAP D | **C145 150 pF** to ground |
| 8 | Q IN (resonance signal in) | **R1162 51K** from U110-7; **R1163 3K** to ground |
| 9 | Q CNTL (resonance control current) | **R1157 200K** ← RESONANCE wiper |
| 12 | Fc CNTL | U115-8 directly (§2) |
| 13 | Iee (V_EE through a resistor) | **R1155 1.5K** to −15 V |
| 14 | Vcc | +15 V; **C146 .1** to ground |
| 3 | GND | ground |

The four pole caps: "4 × 150 PF disk" on SD112; PL C144/45 and C147/48 "C-049 150 pF DISC".

### 1.2 Stage networks (summary)

| Stage | R_F (out → own in) | R_C (prev out → in) | R_B (in → −15 V) | C_P |
|---|---|---|---|---|
| A | R1159 100K | — (the mixer resistors) | none | C148 |
| B | R1160 100K | R1161 91K | R1151 240K | C147 |
| C | R1154 100K | R1158 91K | R1149 240K | C144 |
| D | R1156 100K | R1153 91K | R1150 240K | C145 |

Stage A has no R_B. That follows the data sheet's 4-pole low-pass: stage 1 takes its whole
quiescent current through R_F; stages 2–4 take 63 µA through R_F and 70 µA through R_C, and R_B sinks
70 µA. COMPUTED with the data sheet's 6.9 V quiescent output and 0.65 V input: R_B current
(0.65 + 15)/240K = 65 µA; R_C current 6.25/91K = 69 µA; R_F 6.25/100K = 62.5 µA. R (research digest)
compares these with the data sheet's 220K R_B and 300 pF C_P; not re-checked here.

---

## 2. Cutoff CV summer U115-8 (¼ LM348) (crops `sd112-cutoff-cv.png`, `sd112-kbd-amount.png`, `sd112-env-filt.png`)

| Part | Connection |
|---|---|
| U115-10 (+) | ground |
| **R1174 2K** | **feedback**, U115-8 → U115-9 |
| U115-8 | → U111-12 directly (the line from pin 8 joins R1174's top at a dot and runs to pin 12) |
| **R1171 100K** | ← **R1188 CUTOFF 100K LIN** wiper (top +15 V, bottom ground) |
| **R1170 39K** | ← S121 MOD TO FILTER common (WH / OFF / DIR, `lfo-mod.md`) |
| **R1173 75K** | ← **R1191 KEYBOARD AMOUNT 100K LIN** wiper. R1191 top ← J6's tip (§2.1), bottom ground |
| **R1172 47K** | ← **R1190 ENVELOPE AMOUNT 100K LIN** wiper. R1190 top ← U116-2 (FILT ENV), bottom ground |
| **R1175 200K** | U115-9 → −15 V (offset) |

CORRECTED against R §1.3, which has "R1174 2K into pin 12": R1174 is the summer's feedback
resistor; pin 12 is driven by the op-amp output with no series resistor.

### 2.1 J6 FILTER CV IN (crop `sd112-volume.png`)

Mono PCB jack with switch (PL J2-6 "MONO PHONE JACK, PCB, SHORTING"): tip → R1191's top;
normally-closed contact ← "CV ⟨A⟩ FROM J2 CV IN" (the BD CV line, `glide-cv.md`); sleeve ground.
With no plug the keyboard CV (or J2's input) reaches KEYBOARD AMOUNT; a plug replaces it.

### 2.2 Laws (COMPUTED)

- V12 = −2K × ΣI, with I = V/R into the virtual ground. Data sheet: 18 mV/octave (60 mV/decade);
  "an increasing positive control voltage lowers the pole frequencies"; keep pin 12 between −25 mV
  and +155 mV for a 1000:1 range.
- Offset: R1175 gives +15 × 2K/200K = **+0.150 V** at pin 12 (lowest cutoff, everything at 0).
- CUTOFF: 0…−0.300 V over the knob (unloaded). With the wiper loaded by 100K into the virtual
  ground, I = 15x/(100K + 100K·x(1 − x)): 60 µA instead of 75 µA at half travel. Pin 12 spans
  +0.150 → −0.150 V, 16.7 octaves; the data sheet's top limit (−25 mV, i.e. 87.5 µA) is reached at
  0.70 of the travel (loaded). TM §1-7: with RES at 10 "the superaudio range is encountered at
  about 7".
- KEYBOARD AMOUNT: at full, 2K/75K = 26.7 mV/V = 1.48 octave/V. With the pot's Thevenin
  resistance, x = 0.8 gives 2K·0.8/(16K + 75K) = 17.6 mV/V ≈ **0.98 octave/V**. TM §1-7: at 8 "the
  scale should be fairly accurate".
- ENVELOPE AMOUNT: the 3310's 0…+5 V (TM §2-7) × 2K/47K = up to −0.213 V, 11.8 octaves at full.
- MOD (R1170 39K): 51 mV/V, 2.85 octaves per volt of mod bus.
- No tempco resistor in this path (the data sheet suggests a +3300 ppm one); R1174 is a plain 5 %
  resistor (PL R-010 2K).

---

## 3. Output buffer U110-7 and the resonance loop (crops `sd112-vcf.png`, `sd112-vca-out.png`)

| Part | Connection |
|---|---|
| **C143 2.2 µF 15 V** (PL C-052 electrolytic) | U111-10 (+ end) → U110-5 |
| **R1145 68K** | U110-5 to ground |
| **R1144 240K** | U110-7 → U110-6 |
| **R1146 100K** | U110-6 to ground |
| U110-7 (½ TL082 "B"; supplies drawn on SD121: pin 8 +15 V with C140 .1, pin 4 −15 V with C142 .1) | → **R1162 51K** → U111-8; → **R1142 20K** → the VCA (`vca-output.md`) |
| **R1163 3K** | U111-8 to ground |

- Buffer gain **1 + 240K/100K = 3.4** (COMPUTED). CORRECTED: TM §2-5 says "a gain of 2.4
  (R1144/R1146)"; that is the feedback ratio, not the non-inverting gain (R §1.5 already notes it).
- C143 into R1145: 1/(2π·2.2 µF·68K) = **1.06 Hz** high-pass, inside the resonance loop.
- Resonance feedback: U110-7 → R1162 51K → pin 8 with R1163 3K to ground. The data sheet gives the
  resonance input "an impedance of 3.6K (±50%)", referenced to ground. COMPUTED ratio:
  (3K ∥ 3.6K)/(51K + 3K ∥ 3.6K) = **0.031** (0.056 unloaded). U110-7 sits at about 0 V DC
  (AC-coupled input), so the data sheet's coupling capacitor isn't needed.
- TM §2-5: the buffer drives the VCA and, through R1162/R1163, the resonance cell, "which actually
  feeds filter output back to the input of stage A".

### 3.1 RESONANCE control

- **R1189 RESONANCE 100K LIN**: top +15 V, bottom ground; wiper → **R1157 200K** → U111-9.
- Pin 9 is a low-impedance current input near ground (data sheet). COMPUTED: 0…75 µA, with up to
  −11 % sag mid-travel from the 25K wiper resistance.
- TM §1-7: oscillation stops between 5 and 6 on the dial (with KEYBOARD AMOUNT 8, CUTOFF 3, ENV AMT
  2).

---

## 4. Notes for the netlist

- U111-12 is driven by an LM348 output directly; R1174 sets the gain. The 3320's control input
  current loads that output only slightly.
- IN A's DC current changes with the mixer settings (the oscillator paths are DC-coupled).
- The cell itself is a data-sheet-level model (R §2.2); this file gives only its external parts.
