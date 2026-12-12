# Pro-One LFO and modulation: circuit transcription

Sheet SD121 rev B (TM100A PDF p. 40) for the LFO, the source buffers and the MOD wheel; SD112 rev D
(p. 41) for the five destination switches. Conventions and sources: `README.md`. Values are
**Read** and agree with the parts list (PL) unless marked. Crops: `private/docs/schematic/crops/`.

---

## 1. U106 LFO, CEM3340 (crops `sd121-lfo.png`, `sd121-lfo-outputs.png`, `sd121-lfo-pulse-routing.png`)

| Pin | SD121 label | Connection |
|---|---|---|
| 1 | TCO | **R193 30K** to −5 V (fixed: no SCALE trim) |
| 2 | TCO | **R192 5.1K** to −5 V |
| 3 | V− | −5 V; **C124 .1** to ground |
| 15 | SUM | **R191 200K** ← wiper of **R160 LFO FREQUENCY 100K LIN** (top +15 V, bottom ground); **R190 820K** from +15 V; **R195 470** + **C125 .01** (series) to ground |
| 13 | LFM | **R189 2.2M** (PL R-030, 5 %) from +15 V; **R194 470** + **C126 .01** (series) to ground |
| 14 | EXP CV | **R198 1.8K** to ground |
| 11 | CF | **C127 .01** (PL C126/27 .01 mylar) to the ground node |
| 12 | GND | ground node |
| 7 | HI FREQ | the ground node (tied to pin 12 and C127's low end) |
| 5 | PW MOD | **R1108 62K** from +15 V; **R1107 12K** to ground; **R1106 820K** from the square line |
| 4 | pulse | **R1103 10K** to ground; the square line (below) |
| 8 | saw | S122's common |
| 10 | triangle | **R1105 100K** → node LT; **R1100 820** → Q102's collector (§3) |
| 9 | S SYNC | **C128 .1** to ground |
| 6 | H SYNC | NC (open stub) |
| 16 | V+ | +15 V; **C123 .1** to ground |

- Node LT: R1105; **R1104 560K** to −15 V; S123's common.
- Square line: U106-4 → R1106 (back to pin 5) → down and left as **"LFO ⊓"** to J3 GATE/CLK IN's
  normally-closed contact (`env.md`), and to S124's common.
- TM §2-9: R1108/R1107 fix the pulse width at 50 %; R1106 "sharpens" the square's edges. COMPUTED:
  pin 5 = 15 × 12K/74K = 2.43 V; R1106's positive feedback shifts it ±(0…13 V)/820K × (62K∥12K) =
  up to +0.16 V with the square high.
- COMPUTED range: R191 gives 0…75 µA (a little less mid-travel: the wiper's 25K in series with
  200K), R190 18.3 µA. With the AS3340 equations (`osc.md` §1.4): I_T = 572 mV/5.1K = 112 µA,
  I_Z = 2.7 V/30K = 90 µA, so V_B = 1.8K × (112 µA − 1.244·I_C), 0.126 octave per µA (steeper than
  the VCOs' 0.1, since there is no SCALE trim); I_ref = 15 V/2.2M = 6.8 µA and C_F = 10 nF give
  68 Hz at V_B = 0. That makes **0.13 Hz to 91 Hz** over the knob. UNCERTAIN: these are the Alfa
  part's constants. TM §2-9 gives "about 1/4 to about 25 Hz", the owner's manual 0.1–30 Hz
  (R §1.5). Fit the end points to those and to recordings.

---

## 2. LFO waveform switches and summer U101-8 (crops `sd121-lfo-summer.png`, `sd121-lfo-wave-switches-zoom.png`)

| Switch (PL S-046 DPDT slide, poles parallel) | Common | ON contact | OFF contact |
|---|---|---|---|
| **S122** LFO saw | U106-8 | **R151 100K** | not connected |
| **S124** LFO square | the square line | **R152 200K** | not connected |
| **S123** LFO triangle | node LT | U101-9 (−) | ground |

- **U101-10 (+)** ← R151, R152; **R115 33K** to ground.
- **U101-9 (−)** ← **R114 100K** from U101-8; **R116 100K** to ground; node LT when S123 is on.
- U101-8 ("¼ U101 LFO SUMMER", LM348) → top of R103 (MOD LFO AMT).

Same topology as OSC B's summer (`osc.md` §6.2), with the same consequences (COMPUTED): gain 2,
or 3.18 with the triangle on; triangle inverted with +2.68 V offset; S122/S124 leave R151/R152
open when off, so the saw and square levels depend on each other.

---

## 3. LFO reset on GATE: Q102 (crops `sd121-lfo-reset.png`, `sd121-lfo-reset-j3.png`)

| Part | Connection |
|---|---|
| **Q102 2N3904** (NPN, PL T-002) | collector → **R1100 820** → U106-10; emitter −5 V; base node |
| **R1101 47K** | base → −5 V |
| **R1102 10K** | base ← C129 |
| **C129 200 pF** (PL disc) | ← the commons of S125B and S127B |
| **S125B** (SEQUENCER, 3-position) | SEQ 1 and SEQ 2 contacts ← GATE (U114-10, `env.md`); OFF: open |
| **S127B** (ARPEGGIATOR, 3-position) | UP and UP/DOWN contacts ← the same GATE; OFF: open |

- TM §2-14: in sequencer or arpeggiator mode the GATE's rising edge turns Q102 on and resets the
  LFO "in the same manner as OSC A is synced to OSC B". CORRECTED wording (R §1.4: "discharges the
  LFO timing cap"): Q102 pulls the triangle output, U106-10, toward −5 V through 820 Ω, as Q101 does
  for OSC A.
- UNCERTAIN (drawing): S125B's and S127B's contacts are drawn with the slider bars beside the SEQ 1
  / UP contacts while labelled OFF in the middle; the reading above (either active position
  connects GATE) is the TM's. PL lists S125 and S127 as S-047 DP3T slides; their A sections are in
  the switch matrix (`cpu.md`).
- COMPUTED: the 5 V edge through 200 pF into R1102 + Q102's base: a pulse of a few µs; R1101 holds
  Q102 off between edges.

---

## 4. Modulation sources, ROUTE switches and buses (crops `sd121-mod.png`, `sd121-s120-route-zoom.png`, `sd121-wmod-direct-buffers.png`)

### 4.1 AMOUNT pots (PL R101–R103, R-228 100K pot lin)

| Pot | Top | Bottom | Wiper → |
|---|---|---|---|
| **R103 MOD LFO AMT** | U101-8 (LFO summer) | ground | S120 |
| **R101 MOD FILT ENV AMT** | "U116-2 ⟨B⟩ FILT ENV" | ground | S103 |
| **R102 MOD OSC B AMT** | "U105-1 ⟨B⟩ OSC B" | ground | S110 |

### 4.2 ROUTE switches (PL S-046 DPDT slide; drawn in DIRECT)

Each pole has its common in the middle, the WHEEL throw on top and the DIRECT throw below
(`sd121-s120-route-zoom.png`):

| Switch | Pole 1: common → wheel resistor | Pole 2: common → direct resistor |
|---|---|---|
| **S120 LFO ROUTE** | **R107 100K**: WHEEL ← R103 wiper; DIRECT ← ground | **R108 100K**: WHEEL ← ground; DIRECT ← R103 wiper |
| **S103 FILT ENV ROUTE** | **R105 100K**, same pattern with R101 | **R111 100K** |
| **S110 OSC B ROUTE** | **R106 100K**, same with R102 | **R110 100K** |

TM §2-8: each switch "connects a source to one modulation buss while grounding the input to the
other".

### 4.3 Buses (all ¼ LM348, U101; supplies pin 4 +15 V with **C101 .1**, pin 11 −15 V with **C102 .1**)

| Stage | Inputs | Gain parts | Output |
|---|---|---|---|
| **U101-1** "W-MOD SOURCE BUFFER" | pin 3 (+) ← R107, R105, R106 | **R109 220K** pin 1 → 2; **R104 43K** pin 2 → ground | → P102-3 / J10-3, top of R2 |
| **R2 MOD WHEEL 100K LIN** (chassis, PL R-207) | top ← U101-1; bottom ground (via J10); wiper → J10-2 / P102 | | U101-5 |
| **U101-7** "W-MOD FOLLOWER" | pin 5 (+) ← R2 wiper; pin 6 tied to 7 | | **WH bus**: "⟨B⟩ S119 (OSC A/B)", "⟨B⟩ S121 (FILT)" |
| **U101-14** "DIRECT SOURCE BUFFER" | pin 12 (+) ← R108, R111, R110 | **R112 68K** pin 14 → 13; **R113 68K** pin 13 → ground | **DIR bus**: same two destinations |

COMPUTED:
- The three 100K resistors into each buffer form a passive average: a source on its bus
  contributes 1/3 of its wiper voltage (the others' resistors are grounded by their switches).
- WHEEL bus: 1/3 × (1 + 220K/43K) = **2.04 ×** each source × the MOD wheel. TM: "amplifies ... by
  about 6".
- DIRECT bus: 1/3 × (1 + 68K/68K) = **0.667 ×** each source. TM: "This buffer has a gain of 2".
- Each AMOUNT wiper sees 150K to ground (100K + 100K ∥ 100K): about −13 % sag at half travel.
- Check against TM §1-9 step 4 (R §1.5): LFO square, DIRECT to OSC A FREQ. Square at U101-8 with
  S124 alone: 13 V × 0.142 × 2 = 3.7 V p-p; × 0.667 = 2.47 V p-p × AMOUNT. At 4.5 that is ≈1.1 V =
  1.1 octaves; at 8, ≈2.0 octaves. TM: an octave at 4–5, two octaves at about 8.
- MOD wheel (TM §4-4 step 8): trimmed so the wiper is at ground with the wheel fully down. The
  top stop's position is not documented (UNCERTAIN).

### 4.4 Destination switches (SD112; PL S-047 DP3T slide, poles parallel; crops `sd112-mod-dest-a.png`, `sd112-s109-dest-switch-zoom.png`, `sd112-osc-b-pw-dest.png`, `sd112-cutoff-cv.png`)

Each has four contacts per pole in a column: WH, two middle contacts tied together as the common,
DIR. The slider bridges WH–common, common–common (OFF: the input resistor floats) or common–DIR.

| Switch | Panel | Common → | Into |
|---|---|---|---|
| **S104** | MOD TO OSC A FREQ | **R125 100K** | U102-15 |
| **S109** | MOD TO OSC A PW | **R166 100K** | U104-9 (PW summer, inverting) |
| **S111** | MOD TO OSC B FREQ | **R147 100K** | U103-15 |
| **S119** | MOD TO OSC B PW | **R185 100K** | U104-6 |
| **S121** | MOD TO FILTER | **R1170 39K** | U115-9 (cutoff summer, `vcf.md`) |

WH contacts ← "U101-7 ⟨A⟩ WH"; DIR contacts ← "U101-14 ⟨A⟩ DIR". In OFF nothing grounds the
resistor; it floats into a virtual ground, so it adds nothing.

COMPUTED sensitivities: 1 V of bus = 1 octave at an oscillator (10 µA into pin 15); −1 V of PW CV
per volt of bus (inverting summer: the PW CV is −(V_wiper + V_mod), so a positive mod lowers it);
2.85 octaves of cutoff per volt (`vcf.md`).
