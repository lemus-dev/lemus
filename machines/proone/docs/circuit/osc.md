# Pro-One OSC A and OSC B: circuit transcription

Sheet SD112 rev D (TM100A PDF p. 41). Sources, symbols and labels are in `README.md`. Unless a
line says otherwise, every value here is **Read** from SD112 (the crop is named in each heading)
and agrees with the parts list (PL, TM §6). Crops are in `private/docs/schematic/crops/`.

Both oscillators are CEM3340s on +15 V / −5 V. All pin-15 inputs meet at the 3340's summing input,
which sits at virtual ground, so a resistor R from a voltage V injects V/R. With the 100K inputs,
**10 µA = 1 V = one octave** once SCALE is trimmed (COMPUTED, below).

---

## 1. U102 OSC A (crops `sd112-osc-a-vco.png`, `sd112-osc-a-wave-sync.png`, `sd112-q101-sync-zoom.png`)

### 1.1 Pins

Pin names are SD112's labels; the functions in brackets are the AS3340 data sheet's.

| Pin | SD112 label | Connection |
|---|---|---|
| 1 | TCO (scale 1, R_Z) | **R129 26.7K 1%** to the wiper-and-top of **R128 OSC A SCALE 5K trim**; R128's other end to −5 V. R128 is a rheostat, so R_Z = 26.7K + 0…5K |
| 2 | TCO (scale 2, R_T) | **R130 5.62K 1%** to −5 V |
| 3 | V− | −5 V; **C107 .1** to ground |
| 4 | pulse out | **R168 10K** to node PA. PA: **R177 20K** to −15 V; S107's ON contact. SD112 annotates PA "+4 / −8" |
| 5 | PW MOD | U104-8 (OSC A PW summer, §4) |
| 6 | H SYNC (hard sync in) | NC |
| 7 | HI FREQ (HF track out) | one end of **R135 OSC A HI TRIM 25K trim**; R135's other end to ground; R135's wiper ← **R132 820K** ← pin 15 |
| 8 | saw out | S106's ON contact. Annotated "0 to +10" |
| 9 | S SYNC (soft sync in) | **C108 .1** to ground; **R138 47K** to Q101's base |
| 10 | triangle out | **Q101**'s emitter |
| 11 | CF (timing cap) | **C105 1000 pF polystyrene** ("poly"; PL C-039 1000 pF POLY) to ground |
| 12 | GND | ground |
| 13 | LFM (reference current in) | **R137** from +15 V: SD112 "2.2M 1%", PL R-116 **2.21M** (the 1 % series value; use 2.21M). **R136 470** + **C106 .01** (series) to ground |
| 14 | EXP CV (scale resistor R_S) | **R134 1.82K 1%** to ground |
| 15 | SUM | summing node, §1.2 |
| 16 | V+ | +15 V; **C104 .1** to ground |

TM §2-2 assigns the parts: R128 the scale (tempco multiplier gain), R122/C103 compensate the
multiplier, R134 converts its output current to the expo drive, R137 sets the expo's reference
current, R136/C106 compensate the generator, C105 is the timing capacitor, R132/R135 feed back the
high-frequency tracking correction.

### 1.2 Pin-15 summing network, OSC A and OSC B

| Input | OSC A (U102-15) | OSC B (U103-15) |
|---|---|---|
| Initial frequency | **R123** from +15 V: SD112 and SF **220K**; PL R-044 **270K**. UNCERTAIN, see §7.1 | **R1212 820K** from +15 V (box C: ECN 79, 4-8-81, "R1212 WAS 1M") |
| FREQUENCY knob | **R131 1.2M** ← R119 wiper (§1.3) | **R153 300K 5%** ← R139 wiper; **C110 .01** wiper to ground (§3.2) |
| OFFSET trim | **R124 1M** (box B: "R124/R144 WERE 1.5M") ← wiper of **R120 OSC A OFFSET 100K trim**, +15 V to −5 V | **R144 1M** (box B) ← wiper of **R140 OSC B OFFSET 100K trim**, +15 V to −5 V |
| MASTER TUNE | **R126 4.7M** ← MASTER TUNE bus | **R146 4.7M** ← MASTER TUNE bus |
| OCTAVE | **R133 100K 1% △A** ← U104-14 | **R155 100K 1% △B** ← U104-1 |
| PITCH WHEEL | **R127 100K 1%** ← PITCH WHEEL bus | **R145 100K 1%** ← PITCH WHEEL bus |
| KYBD CV | **R121 100K 1% △A** ← KYBD CV ("FROM J2 CV IN", the BD CV line, `glide-cv.md`) | **R142 100K 1% △B** ← S117's common (§3.3) |
| MOD | **R125 100K** ← S104's common | **R147 100K** ← S111's common |
| HF track | **R132 820K** ← R135 wiper | **R154 820K** ← R157 wiper |
| Compensation | **R122 470** + **C103 .01** (series) to ground | **R143 470** + **C109 .01** (series) to ground |

△A / △B: "MATCHED TO .01%" (note beside U117, crop `sd112-env-amp.png`). The A set is R121,
R133, R162, R163, R164, R167; the B set R142, R155, R173–R176.

COMPUTED, per input at the virtual ground: initial 68.2 µA (220K) or 55.6 µA (270K) for OSC A,
18.3 µA for OSC B; FREQUENCY 0…12.5 µA for OSC A (15 V / 1.2M); OFFSET −5…+15 µA (centre +5);
MASTER TUNE 0…3.19 µA (centre 1.60); OCTAVE 0/10/20/30 µA.

### 1.3 FREQUENCY, MASTER TUNE

- **R119 OSC A FREQUENCY 100K LIN** (PL R-228 pot lin): top +15 V, bottom ground, wiper → R131.
- **R1210 MASTER TUNE 100K LIN** (crop `sd112-pitchwheel-mastertune.png`): top +15 V, bottom
  ground, wiper → the MASTER TUNE bus → R126 and R146. TM §2-2: +7.5 V when centred.

### 1.4 Expo constants (COMPUTED from the AS3340 equations; UNCERTAIN for the CEM part)

AS3340: I_ref = R137's current, V_B = R_S·I_OM, I_OM = I_T − I_C·I_T/I_Z, I_T = 572 mV/R_T,
I_Z = 2.7 V/R_Z, f = I_EG/(10 V·C_F), I_EG = I_ref·exp(−V_B/V_T).

- I_T = 572 mV/5.62K = 102 µA; I_Z = 2.7 V/(26.7K…31.7K) = 101…85 µA, so I_T/I_Z = 1.01…1.20.
- Per 10 µA of input: ΔV_B = 1.82K × 10 µA × I_T/I_Z = 18.4…21.9 mV, i.e. 0.72…0.85 nepers
  (0.693 is one octave). R128 sets exactly 1 octave/10 µA near R_Z ≈ 27.0K.
- f at V_B = 0: I_ref/(10 V × 1 nF) = 6.79 µA → **679 Hz** (pin 13 taken at 0 V).

---

## 2. OSC A octave switch S105, −1 V reference and the octave summer (crops `sd112-osc-a-octave.png`, `sd112-s105-octave-zoom.png`, `sd112-osc-b-octave.png`)

### 2.1 −1 V reference, U107-7 (¼ LM348 "−1V BUFFER")

- **U107-5 (+)** ← divider: −15 V → **R1111 −1 VOLT TRIM** (rheostat: wiper tied to its ground-side
  end) → **R1110 90.9K 1%** → node → **R1109 7.5K 1%** → ground. The node is pin 5.
  R1111: SD112 and SF **20K**; PL R-225 **25K** trim (UNCERTAIN, §7.3).
- U107-6 (−) tied to U107-7: a follower. U107-7 is the **−1 V bus** (the left-hand vertical line
  feeding R162–R164 and R174–R176).
- COMPUTED: −15 × 7.5/(98.4K + R1111) = −1.143 V (R1111 = 0) to −0.942 V (20K) or −0.902 V
  (25K); −1.000 V needs R1111 = 14.1K. Tuning: TM §5-2 steps 10–14.

### 2.2 S105 OSC A OCTAVE (PL S-052 "DP4T ROTARY", positions 0 1 2 3)

The drawing has ten contacts in a ring, numbered 1–10, and two ganged wipers drawn as bars that
each bridge two neighbouring contacts (shown at position 0: 10–1 and 5–6). Nets (Read):

| Contact | Net |
|---|---|
| 1, 10 | not connected |
| 2, 4, 6, 9 | U104-13, the summing junction (SJ) |
| 3 | right ends of **R163 100K 1% △A** and **R164 100K 1% △A**, joined (left ends on the −1 V bus): a 50K, "2 V" leg |
| 7, 8 | **R162 100K 1% △A** (left end on the −1 V bus): the "1 V" leg |
| 5 | **R161 100K** to ground |

Feedback: **R167 100K 1% △A** and **C117 .001** (PL mylar) from U104-14 to U104-13; U104-12 to
ground. U104 is ¼ LM348.

Reading (COMPUTED; UNCERTAIN as a drawing convention, but it is the only reading that gives 1 V
steps): wiper A bridges 10–1, 1–2, 2–3, 3–4 and wiper B 5–6, 6–7, 7–8, 8–9 in positions 0–3.

| Position | Wiper A | Wiper B | Legs on the SJ | U104-14 |
|---|---|---|---|---|
| 0 | 10–1: none | 5–6: R161 to SJ | none | 0 V |
| 1 | 1–2: none | 6–7: R162 | 1 V | +1 V |
| 2 | 2–3: R163∥R164 | 7–8: R162 to itself | 2 V | +2 V |
| 3 | 3–4: R163∥R164 | 8–9: R162 | 1 V + 2 V | +3 V |

TM §2-2 calls it a "2-bit DAC" with "R-2R" resistors (it is binary-weighted, 100K and 2×100K in
parallel). R161 only loads the SJ in position 0 (noise gain 2 instead of 1; no DC effect). C117
with R167: 1.6 kHz low-pass against switching clicks (TM).

### 2.3 S112 OSC B OCTAVE and U104-1 (crop `sd112-osc-b-octave.png`)

The same circuit: contact 3 ← **R174** and **R175 100K 1% △B** joined; contacts 7, 8 ← **R176 100K
1% △B**; contacts 2, 4, 6, 9 → U104-2; contact 5 → **R184 100K** to ground. Feedback **R173 100K 1%
△B** and **C116 .001**; U104-3 to ground; output U104-1 → R155. U104's supplies are drawn here:
pin 4 +15 V, pin 11 −15 V.

### 2.4 PITCH wheel and deadband (crops `sd112-osc-a-octave.png`, `sd112-pitchwheel-mastertune.png`)

- +15 V → **R118 82K** → P102-4 / J10-4 → **R1 PITCH WHEEL 100K LIN** (chassis, PL R-207 "100K WHEEL
  POT") → J10-5 / P102-5 → **R117 82K** → −15 V. Wiper → J10-6 / P102-6 → node W.
- **D101** and **D102** (1N914, anti-parallel, "DEADBAND") from W to the PITCH WHEEL bus, which
  feeds R127 (OSC A) and R145 (OSC B). Nothing else loads the bus: it sees 100K ∥ 100K = 50K to
  the two virtual grounds.
- TM §2-2: the wiper can move ±700 mV before the oscillators are affected. TM §4-4: the wheel's
  rotation is limited by two molded stops, and step 7 trims the pot shaft for 0 V at the centre
  detent.
- COMPUTED: unloaded wiper ±5.68 V at the pot's ends. At the end of the pot's travel the bus
  current is (5.68 − 0.6)/(56.5K + 50K) = 48 µA, 24 µA per oscillator, ±2.4 octaves. That is an
  upper bound: the stops keep the wheel off the pot's ends, and their angle isn't documented
  (UNCERTAIN). TM §1-6 asks for "at least a fourth above and below".

---

## 3. OSC B specifics, U103 (crops `sd112-osc-b-vco.png`, `sd112-osc-b-pw-dest.png`, `sd112-s116-lofreq-zoom.png`)

### 3.1 Pins

As U102 with these parts: pin 1 **R149 26.7K 1%** + **R148 OSC B SCALE 5K trim** (rheostat) to
−5 V; pin 2 **R150 5.62K 1%** to −5 V; pin 3 −5 V, **C111 .1**; pin 16 +15 V, **C112 .1**;
pin 7 **R157 OSC B HI TRIM 25K trim** to ground, wiper ← **R154 820K**; pin 11 **C113 1000 pF
polystyrene**; pin 13 **R159 2.21M 1%** (SD112 "2.2M 1%") from +15 V, **R158 470** + **C114 .01** to
ground; pin 14 **R156 1.82K 1%** to ground; pin 6 NC; pin 12 ground.

Differences:
- **Pin 9 S SYNC: C115 .1 to ground only** (TM: "bypassed ... to prevent synchronization to
  noise").
- **Pin 4 pulse: R199 10K to ground** (not to −15 V); annotated "0 / +13".
- **Pin 8 saw** (0 / +10) also feeds S108 (OSC A SYNC, §5).
- **Pin 10 triangle → R196 100K** to node TB (§6.2).

### 3.2 FREQUENCY and S116 LO FREQ

- **R139 OSC B FREQUENCY 100K LIN**: top +15 V; wiper → R153 300K, with C110 .01 to ground;
  bottom → **R141 47K** → S116's LO FREQ contact.
- **S116** (DPDT slide, both poles drawn in parallel): common → −15 V; LO FREQ contact ← R141;
  NORMAL contact **not connected** (Read on SD112 and SF, crop `synthfool-check-r1111-s116.png`).
- So in NORMAL the pot's bottom is open and R139 is a rheostat from +15 V in series with R153.
  COMPUTED: I = 15 V/(300K + (1 − x)·100K), x = rotation 0…1: 37.5 µA at 0, 50 µA at 10. The span,
  12.5 µA, equals OSC A's (15 V/1.2M); the law is slightly convex instead of linear. This looks
  deliberate, not a drawing error: grounding the bottom would give 50 µA, five octaves.
- LO FREQ: the bottom goes to −15 V through 47K. COMPUTED with R153 loading: −16.3 µA at 0 to
  +50 µA at 10, i.e. 6.6 octaves, of which 5.4 below NORMAL's bottom. TM §1-4: at 10 the switch
  "will appear to have no effect" (both reach 50 µA).

### 3.3 S117 OSC B KEYBOARD (KYBD / OFF)

DPDT slide, poles in parallel. Common → the OSC B KYBD line → R142; KYBD contact ← the KYBD CV
line; OFF contact → ground. Drawn in OFF.

---

## 4. Pulse-width summers, U104-8 and U104-7 (crops `sd112-osc-a-pw.png`, `sd112-osc-b-pw-dest.png`)

| Part | OSC A (U104-8/9/10) | OSC B (U104-7/6/5) |
|---|---|---|
| PULSE WIDTH pot | **R165 100K LIN**: top −5 V, bottom ground, wiper → **R169 100K** → pin 9 | **R187 100K LIN**: top −5 V, bottom ground, wiper → **R186 100K** → pin 6 |
| MOD input | **R166 100K** ← S109's common | **R185 100K** ← S119's common |
| Feedback | **R170**: SD112 and SF **100K**, PL R-092 **110K** (UNCERTAIN, §7.2); **C118 .001** across | **R178**: SD112 100K, PL 110K; **C119 .001** |
| + input | pin 10 to ground | pin 5 to ground |
| Output | U104-8 → U102-5 | U104-7 → U103-5 |

COMPUTED: V_PW = −(R_f/100K)·(V_wiper + V_mod) = 0 to +5.0 V over the knob (R_f 100K), 0 to
+5.5 V with 110K. TM §2-2: "a basic control range of 0 to +5V", "R170 sets the summer gain to 1".
TM §1-3: 50 % duty "between dial markings 5 and 6"; near-silent at both ends. C118/C119 with
100K: 1.6 kHz low-pass ("filters noise ... generated by rotating R165").

---

## 5. OSC A SYNC: Q101 (crop `sd112-q101-sync-zoom.png`)

- **Q101 2N4250** (PNP; PL T-003): emitter → U102-10 (triangle); collector → −5 V; base node QB.
- QB: **R138 47K** from U102-9 (with **C108 .1** from pin 9 to ground); **R188 10K** → **C122 200 pF**
  (PL C-005 disc) → S108's SYNC contact.
- **S108 OSC A SYNC** (DPDT slide, poles parallel): common ← U103-8 (OSC B saw); SYNC contact →
  C122; OFF contact not connected. Drawn OFF.
- TM §2-2: pin 9 is a 5 V source that biases Q101's base through R138; when S108 is on, the
  falling edge of OSC B's saw, through C122/R188, turns Q101 on and pulls the "internal sawtooth
  buffer" at U102-10 down to −5 V, resetting it. The 3340's own hard-sync input (pin 6) is unused.
- COMPUTED: the 10 V saw step into 200 pF with R188 + the base: a pulse of roughly
  R188·C122 = 2 µs (plus Q101's base charge); C122 recharges through R138 (47K·200 pF = 9.4 µs).

---

## 6. Waveform outputs and the oscillator summers

### 6.1 OSC A: S106, S107, U105-7 (crop `sd112-osc-a-wave-sync.png`)

| Switch (DPDT slide, poles parallel) | Common | ON contact | OFF contact |
|---|---|---|---|
| **S106** OSC A saw | **R172 120K** | U102-8 | ground |
| **S107** OSC A pulse | **R171 200K** | node PA (R168/R177) | ground |

R171 and R172 meet at **U105-5 (+)**; U105-6 tied to U105-7 (follower; ½ TL082). No other
resistor on pin 5: the OFF switch grounds its own resistor. U105-7 is annotated with a saw-plus-
pulse wave, "+6 / +1 / −4".

COMPUTED: pin 5 = (V_saw·200K + V_PA·120K)/320K when both are on: 0.625·saw + 0.375·PA. Saw only:
0…6.25 V. Pulse only (PA +3.7/−8.3 V): +1.4/−3.1 V. U105-7 → **R1132 MIX OSC A** (`mixer-noise.md`).

### 6.2 OSC B: S113, S115, S114, U105-1 (crops `sd112-osc-b-wave.png`, `sd112-oscb-wave-switches-zoom.png`)

| Switch (DPDT slide, poles parallel) | Common | ON contact | OFF contact |
|---|---|---|---|
| **S113** OSC B saw | **R180 100K** | U103-8 | **not connected** |
| **S115** OSC B pulse | **R183 200K** | U103-4 | **not connected** |
| **S114** OSC B triangle | node TB | U105-2 (−) | ground |

- **U105-3 (+)** ← R180, R183; **R182 33K** to ground.
- **U105-2 (−)** ← **R179 100K** from U105-1 (feedback); **R181 100K** to ground; node TB when S114
  is on.
- Node TB: **R196 100K** from U103-10; **R197 560K** to −15 V.
- U105 supplies: pin 8 +15 V, **C121 .1**; pin 4 −15 V, **C120 .1**.
- U105-1 → **R1133 MIX OSC B**, and → SD121 "⟨A⟩" as the OSC B modulation source (`lfo-mod.md`).

COMPUTED (as drawn):
- Non-inverting gain: 1 + 100K/100K = **2** with S114 off; 1 + 100K/(100K∥100K∥560K) = **3.18**
  with S114 on. Turning the triangle on raises the saw and pulse by 4.0 dB.
- Pin 3 divider: saw only 0.248 (R183 open), pulse only 0.142, both on 0.221 (saw) and 0.110
  (pulse). So saw only, triangle off: 0…4.96 V; both, triangle off: saw 0…4.42 V plus pulse
  0/2.87 V.
- Triangle: gain −R179/R196 = −1; offset +15 V × 100K/560K = +2.68 V. With the 3340's 0…+5 V
  triangle (UNCERTAIN level), the output is +2.68…−2.32 V, about symmetric (TM §2-3: R197 makes the
  triangle "symmetrical about ground").
- Because S113 and S115 leave their resistor **open** when off (unlike S106/S107), the level of
  whichever wave stays on depends on the other switch. UNCERTAIN whether the real board grounds
  them; SD112 draws both open and the LFO's S122/S124 the same way (`lfo-mod.md`), so treat it as
  the circuit.

---

## 7. Disagreements found in this block

### 7.1 R123: 220K (SD112, SF) or 270K (PL)

The drawing and the synthfool scan both read 220K (crop `synthfool-check-r123-r170-r178.png`); the
12/81 parts list has "R123 R-044 270K". No ECN mentions R123. COMPUTED evidence for 270K:

- At FREQUENCY 0, OSC A's fixed current is 55.6 µA with 270K. OSC B's is R1212 + R139's floor =
  18.3 + 37.5 = **55.8 µA**. With 270K the two oscillators match with both OFFSET trims at the same
  setting; ECN C (R1212 1M → 820K) moved OSC B to within 0.2 µA of exactly that.
- Tuning (TM §5-2 step 32): A2 = 440 Hz with OCTAVE 1, FREQUENCY 0, KYBD CV 2.833 V (key 34 + 12
  steps − 1 V), MASTER TUNE centred. With the AS3340 constants (§1.4: 679 Hz at 101.8 µA), 440 Hz
  needs 95.5 µA in total, so the initial resistor plus OFFSET must give 50.6 µA. 270K gives 55.6 µA
  and needs OFFSET at −5.0 µA, the end of its −5…+15 µA range. 220K gives 68.2 µA and would need
  −17.6 µA, far outside. The constants are the Alfa part's, so this only ranks the two: 270K is
  plausible, 220K is not. The OSC A/B match above is the stronger argument.

Recommendation: **270K**, as UNCERTAIN; keep 220K as the drawn alternative. The netlist's tuning
script trims OFFSET either way.

### 7.2 R170 and R178: 100K (SD112, SF) or 110K (PL)

PL lists both as R-092 110K. TM §2-2 says R170 sets the gain to 1, which supports 100K. With 110K
the PW CV reaches 5.5 V, past 100 % duty for the top ~9 % of the knob. UNCERTAIN; use 100K.

### 7.3 R1111: 20K (SD112, SF) or 25K (PL R-225)

Only the trim range changes; both reach −1.000 V.

### 7.4 R137 and R159: "2.2M 1%" (SD112) and 2.21M (PL)

Not a conflict: 2.21M is the 1 % series value. Use 2.21M.

---

## 8. Trims (TM §5-2; locations in `private/docs/schematic/synthfool/SCI_Pro_One_trim_locations.jpg`)

| Trim | Value | Wiring | Sets |
|---|---|---|---|
| R120 OSC A OFFSET | 100K | +15 V to −5 V, wiper → R124 1M → U102-15 | initial pitch (A2 = 440 Hz) |
| R128 OSC A SCALE | 5K | rheostat in series with R129 to −5 V (pin 1) | volts per octave |
| R135 OSC A HI TRIM | 25K | pin 7 to ground, wiper → R132 820K → pin 15 | tracking above ~3 kHz |
| R140 OSC B OFFSET | 100K | as R120, via R144 | OSC B against OSC A |
| R148 OSC B SCALE | 5K | as R128, with R149 | |
| R157 OSC B HI TRIM | 25K | as R135, with R154 | |
| R1111 −1 VOLT TRIM | 20K (PL 25K) | rheostat in the −1 V divider | octave step size |
