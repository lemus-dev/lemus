# Pro-One final VCA and audio output: circuit transcription

Sheet SD112 rev D (TM100A PDF p. 41). Conventions and sources: `README.md`. Values are **Read**
from SD112 and agree with the parts list (PL) unless marked. Crops: `private/docs/schematic/crops/`.
CA3280 pin names: Intersil FN1174 (`private/docs/datasheets/rca/CA3280_intersil_FN1174.pdf`).

---

## 1. U109 CA3280, amplifier A2 "FIN VCA" (crop `sd112-vca-out.png`)

U109 is a dual OTA; A2 is the VCA and A1 the glide integrator (`glide-cv.md`).

| Pin | FN1174 name | Connection |
|---|---|---|
| 9 | +IN, A2 | **R1142 20K** ← U110-7 (filter buffer, `vcf.md`) |
| 10 | −IN, A2 | **R1140 20K** to ground; **R1137 200K** ← wiper of **R1138 VCA BAL 100K trim** (+15 V to −15 V) |
| 8 | I_D, A2 (linearising-diode bias) | **R1141 68K** from +15 V |
| 6 | I_ABC, A2 | Q104's collector (§2) |
| 12 | OUT, A2 | **R1122 10K** to ground; U108-5 |
| 11 | V+, A2 | +15 V |
| 4 | V− (both) | −15 V; **C139 .1** to ground |
| 7 | EMITTER, A2 | NC (drawn "NC") |

CORRECTED against R §1.3 ("Input R1142 20K with R1140 20K to ground"): R1140 is on the inverting
input, pin 10, not on pin 9. The input current enters pin 9 through R1142, crosses the
linearising-diode pair (low impedance once I_D flows), and leaves pin 10 through R1140 to ground.
TM §2-6: R1141 sets I_D, "which determines the input impedance"; R1138 cancels the OTA's offset
(trim for minimum envelope bleed-through, TM §5-3); R1122 develops the output voltage.

COMPUTED: I_D ≈ (15 − ~1.3 V)/68K ≈ 0.2 mA (the diode node's voltage is UNCERTAIN). VCA BAL
injects ±15 V/200K = ±75 µA into pin 10's node, against R1140.

---

## 2. I_ABC path: VOLUME, U115-14, Q104 (crops `sd112-volume.png`, `sd112-vca-out.png`, `sd112-env-amp.png`)

| Part | Connection |
|---|---|
| U117-2 (amp ENV, `env.md`) | top of **R1211 VOLUME 100K LIN** (PL R1210/11 R-228 lin); R1211's bottom to ground |
| R1211 wiper | **U115-12 (+)** (¼ LM348) |
| **R1168 47K** | U115-13 (−) → −15 V |
| **R1169 1K** | U115-14 → U115-13 |
| U115-14 | → **R1143 3.9K** → Q104's emitter |
| **Q104 2N4250** (PNP, PL T-003) | base to ground; collector → U109-6 |

VOLUME scales the envelope CV, not the audio (TM §2-7).

COMPUTED:
- U115-14 = V12·(1 + 1K/47K) + 15·1K/47K = **1.0213·V12 + 0.319 V**. TM §2-7: R1168 "creat[es] a
  positive offset required to compensate for the drop across ... Q104 and R1143".
- Q104 is a common-base stage: its emitter sits V_EB (≈0.6 V) above ground, so
  I_ABC ≈ α·(V14 − V_EB)/3.9K. At V12 = 0 the offset (0.32 V) is below V_EB: off. At the envelope's
  5 V with VOLUME at 10: (5.43 − 0.6)/3.9K ≈ **1.24 mA**.
- The wiper sees only the op-amp input, so VOLUME is linear in rotation.

---

## 3. Output driver U108-7 and J8 (crop `sd112-vca-out.png`)

| Part | Connection |
|---|---|
| U108-5 (+) | U109-12 / R1122 |
| U108-6 (−) | tied to U108-7 (follower, ½ NE5532; supplies on U108-1's half: pin 8 +15 V with C135 .1, pin 4 −15 V with C134 .1) |
| **R1125 1K** | U108-7 → J8 ring (TM §2-6: a mono plug grounds R1125) |
| **R1126 1K** | U108-7 → J8 tip |
| J8 AUDIO OUT | stereo PCB jack (PL J7/8); sleeve ground |

SD112 doesn't label J8's contacts; the tip/ring assignment comes from TM §2-6 (PDF p. 29, crop
`tm-p29-vca-text.png`): the 5532 "can drive 600-Ohm loads, so is not bothered when R1125 is
grounded by a mono plug connected to J8". So the output is the same signal on tip and ring through
1K each (headphones get both sides); a mono plug's sleeve shorts the ring's 1K to ground.
COMPUTED: into a mono 10K load the output loses 0.8 dB; the 5532 then also drives 1K to ground
through R1125.

There is no output coupling capacitor and no mute circuit: the jack is DC-coupled to the 5532
follower, so the VCA's offset (trimmed by R1138) appears at the jack.
