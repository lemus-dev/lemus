# Pro-One mixer, noise source, AUDIO IN and audio gate: circuit transcription

Sheet SD112 rev D (TM100A PDF p. 41). Conventions and sources: `README.md`. Values are **Read**
from SD112 and agree with the parts list (PL) unless marked. Crops: `private/docs/schematic/crops/`.

---

## 1. Mixer into the 3320 (crops `sd112-osc-a-wave-sync.png`, `sd112-osc-b-wave.png`, `sd112-noise.png`, `sd112-mixer-bus.png`)

Three level pots, each 100K LIN (PL R-228), feed three resistors that meet at **U111-1 (IN A)**.
The 3320's input is a forward-biased diode to ground, a low-impedance summing node about 650 mV
above ground (CEM3320 data sheet, TM appendix), so each resistor sets a current.

| Pot | Top | Bottom | Wiper → | Into U111-1 |
|---|---|---|---|---|
| **R1132 MIX OSC A** | U105-7 (OSC A summer) | ground | **R1147 150K** | yes |
| **R1133 MIX OSC B** | U105-1 (OSC B summer) | ground | **R1148 120K** | yes |
| **R1134 MIX NOISE/EXT** | J7's tip (noise normalled through the tip switch, §3) | ground | **C137 .01** (PL mylar) → U108-3 | through the preamp: U108-1 → **R1152 220K** |

- The mixer bus is a separate wire from IN A down past the VCF (`sd112-mixer-bus.png`). It crosses
  the R1156 feedback line and the −EXT line without junction dots.
- **R1159 100K** (U111-7 → U111-1) is stage A's feedback; there is no bias resistor to −15 V on IN A
  (the data sheet gives stage 1 its whole quiescent current through R_F). See `vcf.md`.
- Nothing AC-couples the oscillator paths: their DC (the saws are 0…+10 V before the summers)
  reaches IN A and shifts stage A's quiescent current. The 3320's output is AC-coupled later (C143).
- COMPUTED, full-scale currents into IN A (pot at 10, ignoring the 0.65 V node): OSC A saw alone
  0…6.25 V / 150K = 0…42 µA; OSC B saw alone 0…4.96 V / 120K = 0…41 µA (TM §1-5: "OSC B should be as
  loud as OSC A"). The pot wipers see 150K or 120K loads, so their laws sag mid-travel (a 100K pot
  into 120K: −14 % at half travel).

---

## 2. Noise source (crop `sd112-noise.png`)

- **Q103 2N4250** (PNP, PL T-003): emitter to ground; collector **NC**; base = node NB.
- NB: **R1120 200K** from +15 V (box D: ECN 103, 8-4-81, "R1120 WAS 100K"; PL still lists
  "R1119/20 100K", stale); **C131 2.2 µF 15 V** (electrolytic, + toward NB) → node NA.
- So the emitter-base junction is reverse-biased into breakdown, fed with
  (15 V − V_breakdown)/200K. TM §2-4: R1120 was raised "to increase the noise output with certain
  later batches of transistors". COMPUTED: about 35 µA at an assumed 8 V breakdown (UNCERTAIN: the
  2N4250's V_EBO rating is the only data; the real zener knee varies by batch, hence the ECN).
- NA → **U107-12 (+)**, with **R1118 68K** to ground.
- **U107-14** (¼ LM348): **R1116 200K** from 14 to 13; **R1117 100K** from 13 to ground. Gain
  1 + 200K/100K = **3** (TM). COMPUTED: C131 into R1118: 1.06 Hz high-pass.
- U107's supplies: pin 4 +15 V, pin 11 −15 V (drawn at the AGATE section).

---

## 3. J7 AUDIO IN (MONO ONLY) and −EXT (crop `sd112-noise.png`)

J7 is a stereo PCB jack with switch contacts (PL J7/8 "STEREO PHONE JACK, PCB, SHORTING"):

| J7 contact | Net |
|---|---|
| Tip | top of R1134 (MIX NOISE/EXT) |
| Tip's normally-closed contact | U107-14 (noise ×3) |
| Ring | **−EXT** (to the AGATE comparator here, and to SD121 D115, `cpu.md`) |
| Sleeve | ground |

- No plug: the noise reaches R1134 through the tip switch; −EXT floats (pulled up through R1114 by
  the comparator's divider, §5).
- A mono plug: the tip carries the external signal and the noise is cut off; the plug's sleeve
  shorts the ring to ground, so **−EXT goes low** (TM §2-4).

---

## 4. NOISE/EXT preamp, U108-1 (½ NE5532) (crops `sd112-noise.png`, `sd112-u108-preamp-zoom.png`)

| Part | Connection |
|---|---|
| **C137 .01** | R1134 wiper → U108-3 (+) |
| **R1127 1M** | U108-3 to ground |
| **R1121 4.7K** | U108-2 (−) → node NC |
| **C132 2.2 µF 50 V**, **C133 2.2 µF 50 V** | NC → ground, in series back to back (drawn − + + −): a 1.1 µF non-polar cap. PL lists C131–C133 as "2.2 15V ELECT" (rating only) |
| **R1123 1M** | U108-1 → U108-2 |
| **R1124 2.7K** + **C136 10 pF** (PL disc) | in series, U108-1 → U108-2 |
| Supplies | pin 8 +15 V, **C135 .1**; pin 4 −15 V, **C134 .1** |
| Output U108-1 | **R1152 220K** → U111-1; the envelope follower (§5); nothing else |

COMPUTED:
- Mid-band gain 1 + 1M/4.7K = **214**.
- High end: Z_f = R1123 ∥ (R1124 + 1/sC136). The roll-off pole is 1/(2π·1M·10 pF) = **15.9 kHz**,
  flattening at 1 + (1M∥2.7K)/4.7K = 1.57 above 5.9 MHz. TM §2-4: "a frequency roll-off just above
  20 kHz". The 5532's 10 MHz GBW at a noise gain of 214 adds a pole near 47 kHz.
- Low end: R1121 with 1.1 µF: **30.8 Hz** (the gain falls toward 1 below). C137 into R1127:
  15.9 Hz (plus R1134's wiper resistance).
- Level: noise at U107-14 (a few tens of mV, UNCERTAIN) × 214 means the 5532 (±13 V swing) clips at
  high MIX NOISE settings (R §1.3). Model the clipping.

---

## 5. Envelope follower U107-8 and AUDIO GATE comparator U107-1 (crop `sd112-envfollow-agate.png`)

### 5.1 Full-wave rectifier, U107-8 (¼ LM348)

| Part | Connection |
|---|---|
| **D118 1N914** | cathode at U108-1, anode → **R1129 47K** → U107-9 (−) |
| **D117 1N914** | anode at U108-1, cathode → **R1128 27K** → U107-10 (+) |
| **R1130 47K** | U107-9 to ground |
| **R1131 47K** | U107-10 to ground |
| **R1119 100K** | U107-8 → U107-9 |
| **D109 1N914** | anode at U107-8, cathode → node ENV |
| **C130 .01** (PL mylar) and **R1115 3.9M** | ENV to ground, in parallel |

COMPUTED: for x > 0 (D117 on), pin 10 = 47/(27 + 47)·(x − V_D) and the stage gain is
1 + 100K/47K = 3.13: about 2.0·(x − V_D). For x < 0 (D118 on), the inverting gain is
−100K/47K = −2.13. So ENV ≈ 2·|x| minus diode drops, peak-held by D109/C130 with a 39 ms decay
(R1115·C130). TM: "rectifies the external audio amplitude from 0 to +15 Vdc".

### 5.2 AGATE comparator, U107-1 (¼ LM348)

| Part | Connection |
|---|---|
| U107-2 (−) | ENV |
| **R1112 100K** | +15 V → U107-3 (+) |
| **R1114 5.6K** | U107-3 → −EXT |
| **R1113 120K** | U107-1 → U107-3 (hysteresis) |
| Output U107-1 | **−AGATE** → SD121 D116 (`cpu.md`) |
| Supplies | pin 4 +15 V, pin 11 −15 V |

COMPUTED, output swing ±13 V assumed:
- **−EXT low** (plug in J7): the threshold is 1.31 V while −AGATE is high and 0.21 V once it is
  low. So −AGATE goes low when ENV passes 1.31 V (input peaks of roughly 0.65 V + a diode drop)
  and comes back when ENV falls below 0.21 V. TM: C130 "briefly retains the peak voltage" against
  chatter.
- **−EXT open** (no plug): pin 3 sits at about 14.1 V, which ENV can't reach, so −AGATE stays high.
