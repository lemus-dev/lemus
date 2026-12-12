# Pro-One envelope generators and the gate/trigger logic: circuit transcription

Sheets SD112 rev D (the two CEM3310s, TM100A PDF p. 41) and SD121 rev B (U114 and the MODE
switches, p. 40). Conventions and sources: `README.md`. Values are **Read** and agree with the
parts list (PL) unless marked. Crops: `private/docs/schematic/crops/`.

---

## 1. The two CEM3310s (crops `sd112-env-filt.png`, `sd112-env-amp.png`, `sd112-u117-pins-zoom.png`)

U116 is FILT ENV GEN, U117 AMP ENV GEN. Same circuit, own parts:

| Pin | SD112 label | U116 (filter) | U117 (amp) |
|---|---|---|---|
| 15 | Va (attack CV) | wiper of **R1192 FILTER ATTACK 100K LIN** | wiper of **R1202 AMP ATTACK 100K LIN** |
| 12 | Vd (decay CV) | wiper of **R1193 FILTER DECAY 100K LIN** | wiper of **R1203 AMP DECAY 100K LIN** |
| 9 | Vs (sustain level) | wiper of **R1194 FILTER SUSTAIN 100K LIN** | wiper of **R1204 AMP SUSTAIN 100K LIN** |
| 13 | Vr (release CV) | wiper of **R1195 FILTER RELEASE 100K LIN** | wiper of **R1205 AMP RELEASE 100K LIN** |
| 4 | G (gate) | GATE line | GATE line ("DRONE SWITCH S130 ⟨A⟩ GATE") |
| 5 | T (trigger) | TRIG node (after C157) | TRIG node |
| 2 | OUT | FILT ENV: → R1190 ENV AMOUNT top (`vcf.md`), → "⟨A⟩ TO R101 MOD FILT ENV AMT" (`lfo-mod.md`) | → R1211 VOLUME top (`vca-output.md`) |
| 10 | Rx | **R1197 24K** to pin 2 | **R1201 24K** to pin 2 |
| 1 | Cx | **C156 .039** (PL mylar) to ground | **C161 .039** (PL mylar) to ground |
| 8 | COMP | **C158 .02** (PL mylar) to ground | **C162 .02** (PL mylar) to ground |
| 3 | REF | NC | NC |
| 11 | V+ | +15 V; **C159 .1** | +15 V (no cap drawn at U117) |
| 6 | V− | −5 V; **C160 .1** | −5 V |
| 7, 14 | GND, GND | ground | ground |

Pin 16 is not drawn on either chip.

### 1.1 The control pots (all PL R-228 100K pot lin)

Each pot's bottom is grounded; its top goes through a fixed resistor to a rail:

| Control | Filter (U116) | Amp (U117) | Rail | COMPUTED wiper range |
|---|---|---|---|---|
| ATTACK | R1192, **R1196 1.8M** | R1202, **R1206 1.8M** | −5 V | 0 to −263 mV |
| DECAY | R1193, **R1198 2.0M** | R1203, **R1207 2.0M** | −5 V | 0 to −238 mV |
| SUSTAIN | R1194, **R1199 200K** | R1204, **R1209 200K** | +15 V | 0 to +5.00 V |
| RELEASE | R1195, **R1200 1.8M** | R1205, **R1208 1.8M** | −5 V | 0 to −263 mV |

- R1196 and R1206 carry box A: ECN 73, 3-18-81, "R1196/R1206 WERE 2M".
- CORRECTED (PL): "R1196 R-086 43K" is wrong. The schematic, the ECN and TM §2-7 give 1.8M (R-089);
  R-086 is R104's 43K. The lines around it in PL are right, so it is not a shifted line (R §1.5
  suggested a shift).
- CORRECTED (R §1.3): the 1.8M/2.0M/200K resistors are the top legs of CV dividers, not timing
  resistors. The 3310 sets its times exponentially from these CVs, with C156/C161 and
  R1197/R1201.
- TM §2-7 (PDF p. 29, crop `tm-p29-env-text.png`) names the 1.8M resistors to change for longer
  ATTACK/RELEASE as "R1196, R1200, R1206, R1205"; R1205 is the AMP RELEASE pot, the resistor is
  R1208 (TM typo). The TM says to decrease them **to 1.6M**, which "will extend the range to 20
  seconds". CORRECTED: R §1.6 has "1.8M → 1M"; the pdftotext layer garbles the value, the page
  reads 1.6M.
- The wipers drive the 3310's CV inputs only, so the laws are linear in rotation (input currents
  UNCERTAIN, assumed negligible).
- TM §1-7/1-8: ATTACK, DECAY or RELEASE at 6 ≈ 1 s; RELEASE at 10 ≥ 15 s; output 0 to +5 V
  (TM §2-7).

### 1.2 Trigger and gate into the 3310s (crops `sd112-osc-b-wave.png`, `sd112-volume.png`)

- "FROM S130 ⟨A⟩ TRIG" → **C157 .01** (PL mylar) → the TRIG node → U117-5 and, along the TRIGGER
  line, U116-5. Nothing else is on the node: no DC return is drawn (the 3310's input bias is
  internal; UNCERTAIN).
- "DRONE SWITCH S130 ⟨A⟩ GATE" → the GATE line → U117-4 and U116-4. TM §2-7: "C157 forms the
  needed pulse for the trigger".

---

## 2. Gate and trigger logic on SD121 (crops `sd121-cpu-bottom.png`, `sd121-mode-gate.png`, `sd121-s129-s130-zoom.png`, `sd121-repeat-ext.png`, `sd121-lfo-reset-j3.png`)

U114 is a CD4049 hex inverter (PL I-209) on **+5 V**: pin 1 V_DD with **C154 .1**, pin 8 V_SS
ground. All logic levels here are 0 / +5 V (TM §1-10: GATE OUT "goes from 0 to +5V").

### 2.1 Sources

- **GATE**: U113-1 (P22). No external pull-up drawn (the 8021's quasi-bidirectional port has
  one). Also to J101-7 (`cpu.md`).
- **TRIG**: U113-2 (P23), with **R1183 10K** to +5 V. The CPU pulls it low briefly to trigger
  (TM §2-14); R1183 "speeds up the rising edge". An optional jumper TRIG–GATE (dotted, ⚠1
  "OPTIONAL FOR DIGITAL INTERFACE") ties them for the digital interface.
- **CLOCK**: U114-2 (§2.3); also the 8021's T1 (U113-13) through the "CLOCK IN" line.

### 2.2 S129 MODE REPEAT/EXT and S130 MODE DRONE (DPDT slides, PL S-046)

Each pole has a common between two throws. Drawn: S129 in NORM, S130 in OFF.

| Switch, pole | Common | NORM / OFF throw | REPEAT / DRONE throw |
|---|---|---|---|
| S129 pole 1 | U114-14 (INV input) | GATE (P22) | CLOCK |
| S129 pole 2 | S130 pole 1's OFF throw | TRIG (P23, R1183) | CLOCK |
| S130 pole 1 | TRIG out "TO C157 ⟨B⟩ ENV GENS" | S129 pole 2's common | +5 V |
| S130 pole 2 | GATE out "⟨B⟩ U117-4" (and U114-7) | U114-10 (GATE DRIVER) | +5 V |

### 2.3 U114 gates

| Gate (in → out) | SD121 label | Input | Output |
|---|---|---|---|
| 14 → 15 | "3/6 U114 INV" | S129 pole 1 common | **−GATE**: to U114-11, U114-9, and the "−GATE" line to S118 AUTO glide (`glide-cv.md`) |
| 11 → 12 | (GATE OUT) | −GATE | **J5 GATE OUT** tip (sleeve ground) |
| 9 → 10 | "GATE DRIVER" | −GATE | S130 pole 2's OFF throw |
| 7 → 6 | "1/6 U114 GATE LED DRIVER" | GATE line to the envelopes | **R1187 330** → **DS101 GATE** LED cathode; LED anode +5 V |
| 5 → 4 | "1/6 U114" | node X (below) | → **R1185 10K** → node Y |
| 3 → 2 | "1/6 U114 REPEAT/EXT DRIVER" | node Y | **CLOCK** (S129's REPEAT throws and T1) |

- Node X: J3 GATE/CLK IN's tip through **R1184 24K**; **C155 .001** (PL mylar) to ground; **D115
  1N914**, anode at X, cathode on −EXT (from J7, `mixer-noise.md`).
- J3 GATE/CLK IN (mono, switched): tip → R1184; normally-closed contact ← **LFO ⊓** (U106-4, the
  LFO square, `lfo-mod.md`); sleeve ground. With no plug the LFO square is the clock.
- Node Y: R1185 from U114-4; **R1186 15K** → **D116 1N914** (anode at R1186, cathode on −AGATE from
  U107-1, `mixer-noise.md`).

### 2.4 What it does (COMPUTED from the wiring; agrees with TM §2-14)

- **NORM, DRONE off**: envelope GATE = NOT(−GATE) = P22. Envelope TRIG = P23 through C157. J5 =
  P22 re-inverted. The GATE LED follows the envelope GATE.
- **DRONE on**: both the envelope GATE and the TRIG line are held at +5 V. TRIG is AC-coupled, so
  only the switch-on edge reaches the 3310s (TM: "holds both the TRIGGER and GATE signals high").
  J5 and −GATE still follow the CPU (DRONE switches after U114-10).
- **REPEAT/EXT**: U114-14's input and the trigger line both take CLOCK, so each clock high is a
  gate and each rising edge a trigger; the CPU's GATE/TRIG are disconnected from the envelopes.
  CLOCK also reaches T1 in every mode, so the sequencer/arpeggiator are clocked from it
  (`cpu.md`).
- **CLOCK**: node Y low → CLOCK high. Node Y is pulled low by U114-4 (= NOT node X) or by −AGATE
  low through D116/R1186. With −AGATE at about −13 V and U114-4 high, Y = (5·15K + (−12.4)·10K)/25K
  ≈ −2 V, clamped by the 4049's input diode: low. So **CLOCK = (J3 or LFO square) OR AGATE**, and
  a plug in J7 forces node X low through D115, leaving **CLOCK = AGATE** (TM: "−EXT is low,
  grounding pin 5 through D115 and forcing U114 high").
- **TRIG polarity**: the CPU's pulse is low-going, so C157 delivers a negative spike at its start
  and a positive one at its end; the 3310 acts on the positive edge (UNCERTAIN: the 3310's trigger
  threshold isn't in our sources). In REPEAT the CLOCK's rising edge gives the positive spike at
  gate-on.

### 2.5 Other gate users

- **S125B / S127B** reset the LFO on each GATE rising edge in SEQ or ARP modes: `lfo-mod.md` §3.
  Their GATE is U114-10's output (the long line from "GATE DRIVER" to S125B, crop
  `sd121-gate-driver-line.png`): after S129, before DRONE.
- **−GATE** drives the AUTO glide (S118): `glide-cv.md` §2.3.
