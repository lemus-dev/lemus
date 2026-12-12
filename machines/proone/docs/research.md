# Sequential Circuits Pro-One: research

Phase 0 and 1, 2026-11-12. Everything downloaded is listed with URL and SHA1 in `sources.md`; the
files live in the private folder (`private/`, linked by `tools/link-private.sh`).

**Decided (2026-11-12):** target **Rev 1.2** as TM100A draws it (SD121 rev B, SD112 rev D); plugin
**se-mono-p1**, code **Sp1m**; firmware our own, written to §3.2, on a board that a real 1-039 dump
would run on unchanged. The recommendation per block is at the end of each section (§1.6, §2.3,
§3.4, §4.4).

Marks used below:
- **[V]** verified this session: I read the document, the page or the code.
- **[I]** inferred from the circuit or the documents. It needs solving or measuring.
- **[N]** not checked: from a search snippet or a single secondary source.

## Summary

| Part | Where it stands | How close we can get |
|---|---|---|
| Circuit (whole voice and control) | **Public and complete.** TM100A (Dec 1981) has theory, both schematic sheets (SD121 rev B, SD112 rev D), the parts list, calibration and data sheets. The 150 dpi scan is legible to the component value. [V] | Component level, the way the SH-101 and Minimoog are done. |
| VCOs, 2 × CEM3340 | Data-sheet level. Our SH-101 `Cem3340` model exists. No transistor-level decode is public. | Very close. Same standing as the SH-101 VCO. |
| VCF, CEM3320 + ×3.4 buffer | Data-sheet level. The cell circuit is not public; patent 4,004,141 gives the principle of the gain cell. MAME's model admits its drive constant is a guess. | Cutoff law, pole caps, resonance loop and buffer: close. **Overdrive, resonance level and self-oscillation amplitude: uncertain.** This is the biggest risk. |
| Envelopes, 2 × CEM3310 | Data sheet with phase equations (AS3310). TM gives timing check points. | Close. |
| VCA and glide, CA3280 | RCA data sheet has the functional diagram at transistor level. | Close to exact. |
| Noise | A reverse-biased 2N4250 E-B junction, ×3, then a ×214 preamp. | Spectrum and level fitted to recordings. The batch-dependent level is a parameter. |
| LFO (3rd CEM3340), modulation buses, wheels, DAC, CV | Op-amp and switch networks, all on SD121. | Exact from the schematic. |
| Firmware (Intel 8021, SCI 1-039, 1 KB mask ROM) | **No dump anywhere.** The CPU core is public (MAME `i8021`, BSD-3). Behaviour is documented unusually well (TM, owner's manual). | Own firmware: everything documented is exact; a list of details (below) is guessed or measured from video. With a dump: exact. |
| Reference recordings | **Thin.** Talk-over comparison videos, a few demos, no isolated raw notes with settings, no measured filter plots. | Spec checks from TM §1 and §5, plus a spread from 4–6 units in videos. |

**Tier: 2, with the firmware leg at 3 until someone reads an 8021.** Circuit and chip data are
public. The chip models are ours from data sheets, as on the SH-101. The firmware would be our own
work, written from documented behaviour, not code. The reference is the weakest input. What moves
it:
- A read of U113. The chip is socketed, Intel's test mode dumps the ROM, and other 8021 mask ROMs
  are already in MAME. That makes the firmware exact.
- A few raw recordings from one owner, which lift the reference input.
- A CEM3320 die photo would retire the filter risk.

**Target unit:** Rev 1.2 (fuseholder on the back panel), as drawn in TM100A 12/81: SD121 rev B,
SD112 rev D (R1120 = 200K). One unverified source places this at about serial 1500 to 8500, the
J-wire keyboard units.

**Plugin name:** `se-mono-p1` (a short form of the panel name "Pro-One"). The official model number
is **Model 100**, not 101 (section 6).

---

## 1. Circuit

### 1.1 Documents found

| Document | Where | State |
|---|---|---|
| TM100A *Pro-One Synthesizer Technical Manual*, S. Jungleib, "Issued: December, 1981", "MODEL 100" | archive.org `Sequential_Pro_One_Technical_Manual`. PDF of 85 pages at 150 dpi grey (JPX), plus djvu.txt | [V] downloaded; SHA1 matches archive.org's metadata |
| SD121 *Microcomputer, Keyboard, LFO, Modulation, Power Supply*, rev B, model no. **100.1.2**, drawn 12/15/80 | TM100A p. 40 (fold-out, 2657 × 1827 px) | [V] read |
| SD112 *Osc, Filter, Amp, Env Gen*, rev D, model no. 100 | TM100A p. 41 | [V] read |
| PP13E parts placement (PCB overlay), Fig. 3-0 interconnect, Fig. 3-1 control ID | TM100A pp. 36–39 | [V] seen (p. 38 = PCB overlay) |
| The same two schematic sheets as a 1-bit scan, 3188 × 2084 and 3204 × 2100 | synthfool `SCI_Pro1-schematics.pdf`. polynominal `service.zip` holds the same images (identical pixel sizes) | [V] |
| Owner's manual CM100 (2/81) / CM100B (5/81), "MODEL 100 S/N 1 and up" | archive.org `synthmanual-sequential-circuits-pro-1-owners-manual` (54 pp.); archive.org `Sequential_Pro_One_Manual` (jet's annotated transcription, 41 pp., page 6 missing); polynominal `manual.zip` (image-only CM100B, Acrobat 2001) | [V] |
| soundprogramming.net schematic PDF | Returns an HTML page to scripts, and a retry was blocked as bot-check circumvention. **Not obtained.** It is probably the same scan. | not checked |

**Legibility [V].**
- At 150 dpi (TM100A p. 40 and p. 41) every reference designator, value and pin number I cropped
  was readable. That covers the 3320 block, the VCA, the noise preamp, the CPU matrix and both
  title blocks.
- The synthfool and polynominal copy is 1-bit and slightly sharper on thin lines, but drops grey
  detail.
- Use both. TM100A is the primary, synthfool the cross-check.
- The parts list (pp. 53–59) is OCR'd badly but reads fine as images (pp. 57 and 58 rendered).
- The semiconductor list is on p. 58, page 6-6, printed rotated.

### 1.2 Revisions [V unless marked]

From the title blocks and TM100A §2-15, §4-0 to §4-3:

| Rev / ECN | Date | Change |
|---|---|---|
| Rev 1.0 (prototype), Rev 1.1 (production) | 1981 | Whole power supply, primary side included, on the PCB. The transformer broke off and power switches failed. The service fix is a bracket kit Z-204. |
| SD121 rev A, ECR 94A | 5-13-81 | Primary circuitry "MOVED TO CHASSIS" (back panel). This is **Rev 1.2**, identified by the back-panel fuseholder. SD121's model no. reads 100.1.2. |
| SD121 rev B, ECR 106 | 8-5-81 | "J1 WAS NOT KEYED", the 5-pin power connector. TM §4-3: the old 3- or 4-pin connector could put the AC line on ground. |
| SD112 rev A, ECN 73 | 3-18-81 | R1196/R1206 were 2M, now 1.8M: filter and amp ATTACK range. |
| SD112 rev B, ECN 79 | (date illegible) -81 | R124/R144 were 1.5M, now 1M: OSC A and B OFFSET trimmer summing. |
| SD112 rev C, ECN 79 | 4-8-81 | R1212 was 1M, now 820K. I could not find R1212 on the sheet; the parts list gives 820K. |
| SD112 rev D, ECN 103 | 8-4-81 | **R1120 was 100K, now 200K**. This is the noise transistor's bias. TM §2-4: "to increase the noise output with certain later batches of transistors". |

Other changes:
- **Keyboard [N]:** early units have J-wire contacts and later ones membrane switches. A single
  source (MatrixSynth, serial 2437 post) gives "membrane above 8500" and "power supply on the
  board below 1500". Not confirmed elsewhere.
- **No document after 12/81 found.** Production ran to 1984 (about 10,000 units, [N], Vintage
  Synth Explorer). Changes in 1982–84 production, if any, are unknown.
- **"Early units sound warmer" [N]:** no source found. The only audio-path changes documented are
  minor:
  - the noise level (R1120);
  - the attack range (R1196/R1206);
  - the offset trim range (R124/R144).

  None changes tone. Chip date codes, part spread and aging are the likelier causes. Treat it as an
  anecdote.

### 1.3 The voice [V, from SD112 and TM100A §2]

**OSC A / OSC B (U102, U103, CEM3340)**
- Pin-15 sum of initial R123, FREQUENCY (R119 via R131), OFFSET trim (R120 via R124), MASTER TUNE
  (+7.5 V centred, R126), OCTAVE (an R-2R "2-bit DAC" into U104, 1 V steps), PITCH wheel (R127,
  with a D101/D102 ±0.7 V deadband), KYBD CV (R121, matched to R133) and MOD (R125).
- Trims: SCALE (R128/R148, the TC multiplier gain), HI TRIM (R135/R157, the pin-7 HF track) and
  OFFSET.
- Pulse width: summer U104, 0 to +5 V into pin 5.
- OSC A sync: S108 couples OSC B's saw falling edge through C122/R188 into Q101 (2N4250), which
  pulls U102-10, the "internal sawtooth buffer", to −5 V and resets it. The sync input pin 9 is
  only biased. So sync is an external transistor reset, **not** the 3340's own hard-sync input.
  The model must reproduce that path.
- OSC B: LO FREQ (S116, to −15 V), KYBD on/off (S117). Its saw and pulse go through a differential
  buffer U105-1. Its triangle is offset by R197 to sit symmetric about ground.
- Timing caps C105/C113 are 1000 pF polystyrene.

**Mixer**
- OSC A: saw (0–10 V) and pulse (attenuated by R171) are summed in U105-7, then the MIX OSC A pot,
  then R1147 150K into 3320 pin 1 (a virtual-ground current input).
- OSC B goes through R1148 120K, and noise/EXT through R1152 220K.
- Electric Druid: "the virtual ground node at Pin 1 to sum signals from the two oscillators and
  the noise source".
- How hard the mixer drives the 3320's input cell is part of the Pro-One sound [I].

**Noise and external input**
- Source: Q103 2N4250, E-B junction reverse-biased above breakdown through R1120 (200K, rev D) from
  +15 V.
- C131 then U107-14 (×3, R1116 200K / R1117 100K), then the J7 tip switch, then the MIX NOISE/EXT
  pot (100K lin), then C137 into U108-1, a 5532 "NOISE/EXT PREAMP".
- The preamp is non-inverting: R1123 1M feedback, R1121 4.7K plus 2 × 2.2 µF bipolar to ground,
  R1124 2.7K + C136 10 pF for the HF roll-off. **AC gain ≈ 1 + 1M/4.7K ≈ 214** [V values, I gain].
  It also feeds the envelope follower U107-8 and the AGATE comparator U107-1.
- [I] With a few tens of mV of junction noise × 3 × 214, high MIX NOISE settings probably clip the
  5532 (±13 V). Noise would then be clipped and level-compressed, not clean white. Check with SPICE
  and recordings; it matters for "noise" patches.

**VCF (U111, CEM3320)**
- Four stages exactly as in the data sheet: R_F 100K (R1159 etc.), R_C 91K, R_B 240K to −15 V
  (the data sheet uses 220K). Pole caps are **4 × 150 pF disc**, half the data sheet's 300 pF.
- Cutoff: CV summer U115-8, then R1174 2K into pin 12, with R1155 1.5K from pin 13 (Iee) to −15 V.
- Resonance control: RESONANCE pot (100K lin, 0–15 V) through R1157 200K into pin 9. That is
  0–75 µA. TM: oscillation stops between 5 and 6 on the dial.
- Out D (pin 10), then C143 2.2 µF, then U110-7 (TL082) non-inverting.
- U110-7's output feeds the VCA (R1142 20K) and the resonance input pin 8 through R1162 51K /
  R1163 3K.
- The **external buffer sits inside the resonance loop**, AC-coupled (C143 with R1145 68K,
  ≈1 Hz). Electric Druid: it evens out the oscillation level across frequency and keeps the
  resonance OTA's input level down.

**Final VCA (U109-12, ½ CA3280)**
- Input R1142 20K with R1140 20K to ground. Id through R1141 68K from +15 V. VCA BALANCE trim
  R1138 through R1137 200K.
- Iabc: amp EG (U117 3310), then VOLUME R1211 (it scales the VCA control, not the audio), then
  summer U115-14 (R1168 offset), then Q104 2N4250 and R1143 3.9K.
- Output current into R1122 10K, then U108-7 5532 follower, then R1125/R1126 1K to the stereo
  AUDIO OUT jack (headphone use).

**Envelopes (U116 filter, U117 amp, CEM3310)**
- A, D and R pots wired −5 V to ground; S pot ground to +15 V.
- Attack 1.8M, decay 2.0M, release 1.8M timing resistors. Rx 24K, Ct .039 µF, comp .02 µF.
- Output 0 to +5 V.
- Trigger: the TRIG line through C157 (AC-coupled).

**Glide (U109-13, the other ½ CA3280)**
- An OTA integrator into C141, with the current source Q105/Q106 setting Iabc from the GLIDE pot.
  Buffer U110-1.
- AUTO glide: C149 couples −GATE into Q105's base and disables glide on a fresh gate.
- [I] Shape: an OTA with a current limit slews **linearly** for large steps (Iabc-limited) and
  approaches **exponentially** near the target. It is neither purely linear nor purely exponential,
  and the 2026-10-06 note ("exponential, not linear") is incomplete. Solve it from the circuit.
- TM: GLIDE 10 takes at least 3 s for 3 octaves.

### 1.4 Control side [V, SD121 and TM100A §2-8 to §2-14]

**Keyboard CV**
- U112 AD558 8-bit DAC. P00–P05 drive DB2–DB7 (6 MSBs); DB0/DB1 are grounded. 83 mV per step.
- Then the glide circuit, then U115-7 "1 V SUBT'R", then U115-1 to CV OUT (0.083–3.083 V), and to
  OSC A/B and the filter through J2 CV IN's switch.
- DAC SCALE trim R1181: C3 − C0 = exactly 3 V.

**LFO (U106, CEM3340)**
- FREQUENCY pot through R191. Pin 5 is fixed at 50 % by R1108/R1107. R1106 feedback sharpens the
  square.
- Outputs: saw, triangle, square, switched by S122–S124 into summer U101-8.
- TM range: "about 1/4 to about 25 Hz". The owner's manual says ".1 to 30 Hz" (disagreement).
- In SEQ or ARP mode, S125B/S127B route GATE to Q102 (2N3904), which discharges the LFO timing cap
  on each GATE rising edge. **The LFO is hard-synced to the gate.**

**Modulation**
- Three sources: LFO, FILT ENV and OSC B. Each has an AMOUNT pot and a DPDT ROUTE switch that puts
  the source on one bus and grounds its input on the other.
- DIRECT bus: U101-14, gain 2.
- WHEEL bus: U101-1, ×6, then the MOD wheel R2, then the U101-7 buffer.
- Five destinations: OSC A FREQ, OSC A PW, OSC B FREQ, OSC B PW, FILTER. Each has a 3-position
  WH/OFF/DIR switch.

**Gate and trigger logic**
- U114, a 4049.
- REPEAT/EXT (S129) routes the clock (LFO square, GATE/CLK IN, or −AGATE when EXT is plugged) to
  the envelopes **in hardware**. The same clock reaches the CPU's T1.
- DRONE (S130) holds GATE and TRIG high.
- GATE LED.

**Power:** 78M15, 79M15, 78M05 and 7905 regulators. A 36 VCT transformer.

### 1.5 Calibration and spec check points (TM100A §1, §5) [V]

These replace missing measurements as acceptance tests.

**DAC and oscillators**
- C3 − C0 at CV OUT = 3.000 V. C0 reads about 0.883 V.
- OSC FREQ knob: more than one octave; it reaches the octave at 7–8 on the dial and is at least a
  whole step past it at 10.
- PW 50 % (second harmonic gone) between 5 and 6 on the dial. Near 0 % or 99 % at the ends: silent.

**Filter**
- With RES at 10, the CUTOFF sweep self-oscillates and goes super-audio at about 7.
- Oscillation stops at RESONANCE between 5 and 6.
- With KEYBOARD AMOUNT at 8, the oscillation tracks the scale "fairly accurately".

**Envelopes**
- ATTACK, DECAY or RELEASE at 6 ≈ 1 s.
- RELEASE at 10 ≥ 15 s.
- At ATTACK = DECAY = 0 with FILTER ENV AMOUNT raised, a transient is audible.

**LFO and modulation**
- LFO square to OSC A: an octave at AMOUNT 4–5, two octaves at about 8.

**Wheels and glide**
- PITCH wheel ≥ a fourth up and down.
- GLIDE 10 ≥ 3 s over 3 octaves.

**Disagreements in the documents [V]**
- **Filter buffer gain.** TM §2-5 says "gain of 2.4 (R1144/R1146)". The circuit is non-inverting,
  so 1 + 240K/100K = **3.4**. Electric Druid also says ×3.4. Use 3.4.
- **R1120.** Schematic rev D and TM text: 200K. The 12/81 parts list still says "R1119/20 100K".
- **R1196.** Parts list p. 58 reads "R1196 R-086 43K". The schematic and TM §2-7 say 1.8M (attack).
  The parts-list line is probably shifted. Check against the PCB photo or a unit.
- **Keys.** TM: 37 keys, C0–C3. Vintage Synth Explorer: "36 keys".
- **LFO range.** TM: ¼–25 Hz. Owner's manual: 0.1–30 Hz.

### 1.6 Recommendation (target unit)

**Rev 1.2, as drawn in TM100A 12/81: SD121 rev B, SD112 rev D (R1120 200K, R1196/R1206 1.8M,
R124/R144 1M).**
- It is the documented state and the bulk of production.
- Rev 1.0/1.1 differ only in power-supply mechanics, which are not audible.
- Membrane-keyboard units differ in key contacts only, as far as anything documents.
- Serial range, single source [N]: about 1500 and up. If the membrane change is ever shown to
  matter, cap the target at about 8500.
- Switches later (realism over convenience):
  - R1120 100K, the pre-rev D noise level;
  - D103 fitted, the documented ARP DOWN mod;
  - the TM's long-attack mod (1.8M → 1M timing resistors, ≈20 s).

---

## 2. Chips

### 2.1 What is public

| Chip | Data sheets | Internals | Models | Verdict |
|---|---|---|---|---|
| **CEM3340** (OSC A, OSC B, LFO) | Curtis long sheet (1980/81, in TM100A appendix and from curtiselectromusic.com via Wayback). AS3340, AS3340-HYB, V3340, OnChip 2016 reissue. Already in `private/sh101/docs/papers/vco_cem3340/`. | Block diagram only. Stromeko: the die is an Interdesign/Ferranti **Monochip MOH** bipolar array (confirmed against Ferranti's *201 Analog IC Designs*). A 32 KB die photo exists, too small to trace. Patent: the data sheet cites US 4,004,141. | MAME `cem3340.cpp` (data-sheet law). **Our SH-101 `Cem3340`**: expo law on pin-15 current, comparator delay, pin-7 HF track, triangle core, PWM. | **Data-sheet / behavioural.** Same standing as on the SH-101. Transistor level is possible only from a high-resolution die photo plus the Monochip layout sheet (Stromeko is looking for them). |
| **CEM3320** (VCF) | Curtis long sheet, 6 pp. (data sheet, figures 1–8 of applications, figure 6 = resonance g_m vs control current). AS3320 (Alfa 2023 v10: same specs, 0.1 % passband distortion, "predominantly second harmonic", clipping 12 Vpp, max gain cell 3, res input 3.6K). | Block diagram and Figure 1: "one of four stages". The input is a forward-biased diode (current input, ≈650 mV), the "ΔA" variable gain cell has a high-Z output into C_P, then a buffer. Data sheet: "a novel variable gain cell which, unlike the traditional cell, is fully temperature compensated … generates its low distortion predominantly in the second harmonic". **It is not a tanh differential pair.** Resonance is an internal OTA (pin 8 in, pin 9 control). Covered by **US 4,004,141** (Curtis, filed 1975-08-04, granted 1977-01-18, *Linear/logarithmic analog multiplier*). Fig. 3 of the patent is a multichannel version (four gain cells sharing one control), which looks like the filter's control scheme. No die photo found: Stromeko's column says "coming soon". | MAME `cem3320.cpp` (BSD-3): data-sheet cutoff law, resonance curve "eyeballed" from figure 6, "drive … settled on 1/5 after experimentation". Electric Druid's application notes. | **Data-sheet level, with the cell nonlinearity unknown.** A candidate cell can be built from the patent's topology and checked against the specs (0.1 % H2 at −3 dB below clip, 12 Vpp clip, 0.5 % sine-oscillation distortion). Not a decode. |
| **CEM3310** (2 EGs) | Curtis long sheet (4 pp.); AS3310 (Alfa 2023 v7) **with phase equations** (attack: RC toward a 7.0 V asymptote, terminated at the 5.0 V peak; decay and release exponential). | Block diagram. Stromeko: **Monochip MOE**, die photo (24 KB). Mod Wiggler 2013 "CEM3310 equivalent circuit" is a functional discrete replacement, not a decode. | MAME `cem3310.cpp` (used by `prophet5.cpp`). | **Data-sheet level, but well specified.** Its curves are equations, and TM gives timing check points. Low risk. |
| **CA3280** (VCA, glide OTA) | RCA 1979 sheet (in TM100A appendix p. 67) with **"Fig. 1 – Functional diagram of ½ CA3280" drawn at transistor level** (input pair with 2K emitter resistors, linearizing diodes, current mirrors). Intersil FN1174 (2000) adds Figs. 4 and 5 (linearized VOA equivalent circuits). | Transistor level, from the maker. | Generic OTA models, SPICE. | **Transistor level.** As good as our IR3109 standing, without needing a decode. |

Searches that found nothing [V]:
- No SPICE subcircuit for CEM3320, CEM3340, CEM3310 or AS33xx on GitHub code search.
- No transistor-level CEM3320 reconstruction found on the web.
- No Stinchcombe analysis of the 3320 found.
- Google Patents and Justia refused automated fetches. USPTO ppubs served US 4,004,141.
- Other Curtis patents found:
  - US 4,514,704, *Variable filter circuit* (Curtis, Los Gatos; diode small-signal resistance
    set by a current source; filed about 1983). It probably relates to later CEM parts, not the
    3320 [N].
  - US 5,214,321 (1993) cites 4,004,141.

### 2.2 Which chip matters most audibly

1. **CEM3320 plus its ×3.4 buffer loop.** These set:
   - the resonance character, peak level and self-oscillation amplitude across the range;
   - the overdrive of the input cell when the mixer is high (three sources into a current input
     through 150K, 120K and 220K);
   - the second-harmonic colour.

   Repro-1 reviews and the Starsky Carr comparisons [N] point at the filter and its drive as where
   clones and plugins differ. MAME's author says the drive constant is a guess.
2. **CEM3340 waveshapes and sync.**
   - Saw and pulse edges, pulse-width-to-pitch interaction, HF tracking.
   - The external-transistor sync reset (Q101) shapes the sync sweep.

   Urs Heckmann (KVR, 2017-03-22) [N] noted the real Pro-One's edge ripples are symmetric top and
   bottom. Our SH-101 3340 model covers most of this.
3. CEM3310 curve shapes (snappiness), then the CA3280 (clean, low risk).

### 2.3 Recommendation

- Reuse the SH-101 `Cem3340` class for all three oscillators.
- Model the 3320 as four current-input gain cells with the data-sheet constants (A_IO 0.9, R_EQ =
  R_F‖1 MΩ, the cell's ≈1 MΩ output impedance, 3.6K resonance input, figure 6 g_m curve).
  - Give the cell a nonlinearity whose leading term is second-order, from the patent's topology.
    Fit it to the AS3320 typical figures and to whatever filter audio the references give.
  - Solve the external loop (C143, U110 ×3.4, R1162/R1163) at component level, like the SH-101's
    resonance loop.
  - Keep the cell's nonlinearity as one named, documented parameter set so a die decode can
    replace it later.
- Model the 3310 from the AS3310 equations and the CA3280 at transistor level from RCA's Fig. 1.

---

## 3. Firmware

### 3.1 Dump search, 2026-11-12 [V]

**Pro-One-specific sources: nothing found.**
- MAME master `src/mame/sequential/` still holds only prophet5, prophet600 and sixtrak. No Pro-One.
- archive.org advanced search: only the manuals.
- GitHub repository and code search ("pro-one 8021", "proone synth", "pro-one firmware",
  "8021 dump"):
  - one empty repo, `sinelanguage/pro-one-clone` ("Sequential Circuits Pro One Emulation",
    created 2026-02, no content);
  - nothing else.
- Web search: no dump, disassembly, decap or die shot of the Pro-One's 8021 or of an SCI 1-039.
- EEVblog "How to dump an Intel MCS-48 8021 ROM?":
  - opened 2021-05-08 about "an old processor from a Pro One synth";
  - a reply gave the method;
  - follow-up questions on 2021-05-26 got no answer;
  - single page, no file posted, no success reported.
- Gearspace "Pro One chip fail.. Anyone have a spare?" returned 403; the search snippet only
  points to suppliers [N].

**Replacement CPUs: none uses the original code.**
- MTG **TurboCPU** / TurboCPU+MIDI: a "newly developed" drop-in with 256-step sequences, retention
  and MIDI, adding "arpeggio gate time" and clock-start options. That suggests the original's gate
  time is fixed.
- Kenton MIDI retrofit.
- PRO2021 DIY kit (Devin Weston, 2019): AS3320/AS3310/CEM3340, CA3280 or AS3280, LM13700 glide,
  "circuits … for the most part identical". Its CPU source was not found; the Mod Wiggler thread is
  blocked and its Wayback copy unreadable.
- Wine Country Sequential / Zarg Pro One for Creamware Scope: the arpeggiator and
  sequencer were "enhanced … using the stock modules available in the current Scope library". Not
  the original code.

**The 8021 is dumpable; others have done it.**
- MAME carries several 1 KB 8021 mask ROMs:
  - TRS-80 Model II keyboard `65-1991.z4`;
  - Macintosh M0110 keyboard `ip8021h_2173.bin`;
  - Tiger K28 `p8021_7-230-itl`;
  - Heath/Zenith Z-29 keyboard `p8021h-2155_444-100.z1`;
  - Victor 9000 keyboard (P8021 2137);
  - Microvision cartridges.

  So reading an 8021 is a solved problem for this community. The method each used is not
  documented in the files.
- Intel's test modes (MCS-48 User's Manual 1980, §2.20, for the 8022; the 8021 data sheet on the
  EEVblog thread is said to match):
  - Mode 1a: RESET, PROG and TEST1 raised to 15 V. "On each cycle internal ROM is dumped to Port 0
    sequentially after ALE leading edge."
  - Mode 1b: "On every TEST 1 falling edge the program counter increments, dumps Internal ROM to
    Port 0".
  - Mode 2 runs from external memory; Mode 3 accepts opcodes into Port 1.
- **U113 is socketed.** The parts list has a "28-PIN DIP (FOR U113)" socket, and TM §5-4 has the
  owner pull U113 for the digital interface. A dump needs no desoldering: pull the chip, read it in
  a small Mode-1b rig (an Arduino, a level shifter for the 15 V lines, Port 0 read), put it back.
  Decap and optical read is the fallback for a dead chip (Sean Riddle, John McMaster, siliconpr0n).

**CPU core.**
- MAME `mcs48.h` declares `I8021` (1K ROM, 64 B RAM), and `mcs48.cpp` has `s_i8021_opcodes`
  (BSD-3).
- Our `machines/sh101/core/mcs48.cpp` says it keeps "only the MCS-48 opcode set (no UPI-41, 8021
  or 8022…)". Adding the 8021 table is a small port:
  - IN A,P0 and OUTL P0,A;
  - the T1 counter;
  - the removed instructions;
  - no interrupts.

### 3.2 What is documented [V: TM100A §1-2, §2-10 to §2-14, §5-4; owner's manual CM100B §1-4 to §1-6, §3]

**Hardware interface**

| Pins | Function |
|---|---|
| P00–P05 | Data driver: 5 row strobes (active low: 1EH, 1DH, …) and 6 DAC bits (DB2–DB7) |
| P10–P17 | 8 column inputs, internal pull-ups. A held D0 reads FBH on row 1. |
| P20 | DAC EN: pulled low briefly; the AD558 latches on the rising edge |
| P21 | Strobes the switch row: SEQ 1 (S125A), SEQ 2, ARP UP (S127A), ARP UP/DOWN, MODE RETRIG (S128), RECORD (S126) |
| D103 position (optional diode, P17 side) | Makes the arp DOWN-only |
| P22 | GATE |
| P23 | TRIG, pulled low briefly; AC-coupled by C157 |
| T1 | The clock: LFO square, GATE/CLK IN, or −AGATE, through U114 |

- RESET is C153 1 µF, with D114 to discharge it.
- The clock is about 3 MHz from L101 470 µH.
- The matrix has diodes for n-key rollover. Rows: C0–G0, G♯0–D♯1, E1–B1, C2–G2, G♯2–C3.

**Scanning**
- 5 rows, then the map in RAM; two successive maps are compared for key-down and key-up.
- Scan period [I]: the Fig. 2-6 scope photo (P12, D0 held, 5 ms/div) shows the row-1 strobe
  repeating about every **10 ms**, reading the graticule as 10 divisions across.

**Pitch**
- Lowest key number (1–37), plus 12, to the DAC. Untransposed range 1–4 V.
- The DAC is only refreshed when the CV changes, so a repeated note doesn't write it.

**Modes**
- NORMAL: **low-note priority, single trigger**. A new GATE comes only after all keys are released.
- RETRIG: **last-note priority**. Every new key gives a GATE and TRIG.
- REPEAT/EXT and DRONE are hardware. In REPEAT/EXT the clock also advances the arp and sequencer
  through T1.

**Arpeggiator**
- UP or UP/DOWN, at the LFO/CLOCK rate. No limit on the number of keys.
- Latch: switch SEQUENCER to RECORD while holding keys. After all held keys have sounded once,
  hands can come off. PLAY unlatches it.
- A direction change waits until the current pass ends.
- Keys held while latched join only while held.
- The sequencer memory is untouched by latching.
- Hardware: the LFO is reset on every GATE (S127B).

**Sequencer**
- 40 notes and rests in total, shared by SEQ 1 and SEQ 2 "in any proportion". The bank being
  recorded steals from the other.
- Step recording; every step is the same length. Notes must be played detached.
- A rest is inserted by flicking RECORD, PLAY, RECORD. A sequence cannot start with a rest.
- The 41st entry clears the bank to one note.
- The sequence loops until the bank switch is turned OFF. Proper end of recording: bank OFF first,
  then PLAY.
- Transpose in playback: hit C0–C2; the shift is the interval from C1.
- Transposition and contents are cleared at power-off. The arp must be off to record.

**Power-up and outputs**
- At power-up, SEQ 1 holds a 20-note ascending scale and SEQ 2 a 20-note descending one.
- GATE OUT is +5 V while any note plays (keyboard, arp or sequencer).
- Digital interface (§5-4): pull U113, fit R1182, jumper U113-2 to J101-7. Codes 0–43 on D0–D5
  give "over five octaves". Allow 20 µs DAC settling before GATE.

### 3.3 What is not documented

Measure these from video where possible, otherwise choose:
- Arp and sequencer GATE length per step: a fixed fraction, or following T1's level?
- Which T1 edge advances a step.
- TRIG pulse width.
- Latency from key to DAC and GATE.
- Debounce.
- Arp order with notes added mid-pass. Whether UP/DOWN repeats the top and bottom notes.
- The exact notes of the power-up scales (20 ascending and 20 descending, probably chromatic from C0
  or C1, not stated).
- What NORMAL mode does to the DAC on a legato change to a lower note: it re-writes the DAC without
  a new gate, which is where AUTO glide comes in.
- Whether the first sequencer step waits for the clock.
- Behaviour with ARP and SEQ both on.
- RAM layout.

None of these affect the voice; all affect sequenced and arpeggiated playing.

### 3.4 Recommendation

- Build the CPU board exactly (matrix, switch row, DAC, P2 lines, T1 path) around an
  `Mcs48`-family core with the 8021 opcode table.
- Run **our own 1 KB-class firmware** written to §3.2, with each §3.3 choice documented.
- Keep the interface identical, so a real 1-039 dump drops in unchanged. This is the SH-101 plan
  ("build on own firmware and swap in real code if a dump appears").
- Make the outward ask for a dump now, because the chip is socketed.

---

## 4. Reference

### 4.1 Free recordings of real units

The ones worth using, best first. [D] = page and description read, not watched. [O] = file opened
or downloaded.

1. Starsky Carr, *Behringer Pro-1 vs The Original: The Definitive Comparison*, 36:58:
   https://www.youtube.com/watch?v=T4LN3BZGrog [D]
   - Chapters for sawtooth, pulse, triangle, sync, noise, filter, envelopes, LFO, mod/FM and glide.
   - Talk-over. Real unit, no serial given.
2. Starsky Carr, *U-he Repro-1 vs Pro-One*, 29:45, 2017-03:
   https://www.youtube.com/watch?v=_0m4_5P4xFM [D]
   - Oscillators, filters, FM, sync.
   - The source of the Synthtopia and Synth Anatomy 2017 posts, which host no audio of their own.
3. Starsky Carr, *Sequential Fourm vs Vintage Pro-One // Deep Dive*, 25:29, 2026:
   https://www.youtube.com/watch?v=qVz97c_4ywU [D]
   - Oscillators, sync, PWM, FM, filter at the resonance extremes, envelopes.
   - Probably the same unit as 1 and 2, so it counts once for spread.
4. Gearjunkies, *Behringer Pro 1 comparison with the Sequential Circuits Pro One*, 13:14:
   https://www.youtube.com/watch?v=gmggShFrKFU [D]. A second unit.
5. RetroSound, *Pro-One Hard-Sync*, 5:09: https://www.youtube.com/watch?v=GeL_GvYxbWQ [D]
   - Settings and routings shown on screen.
   - A TR-808 plays along; a Memory Man delay is added.
6. soitgoesmusic, *Pro-One Custom Sound Demo (No Talking)*, 6:24:
   https://www.youtube.com/watch?v=-0P_bdel2x0 [D]. "No effects … direct from the synth".
7. Sean C, *Bleepy Raw Audio Demo*, 4:56: https://www.youtube.com/watch?v=V_8IFGkCWDg [D]
   - Raw audio, recorded right after calibration.
8. Under the Big Tree, Pro-One tutorial, 36:01: https://www.youtube.com/watch?v=uDYKXtQ7CAk [D]
   - Goes through every control on a restored unit.
9. once upon a synth, tutorial, 24:15: https://www.youtube.com/watch?v=8T-moFbZ0tI [D]
   - Every knob in turn.
10. Telefunkian, *Calibrate and Tune Your Pro One*, 32:30:
    https://www.youtube.com/watch?v=qE-lNb4Upvk [D]
    - Calibration on an **oscilloscope**: the only scope footage of a real unit found.
11. Telefunkian, *A Look Inside*, 27:16: https://www.youtube.com/watch?v=lbIfWF1Kgcc [D]
    - A board tour.
12. polynominal MP3s, downloaded [O] to `private/recordings/polynominal/` (demo1, demo3–8):
    - resonance (demo3), sync (demo4), smooth filter (demo7), others;
    - no settings or serial.
13. Wine Country Sequential `compare1.wav`, downloaded [O]: 4 hardware and 4 Creamware-software
    notes alternated blind. Isolated notes, but which are which is unpublished.
14. Freesound (licences read from page markup; check before use):
    - druidbloke 167424 *Saw sequencer with filter* (CC0);
    - allofdrab 184952 *Pro One Sound Texture* (CC0);
    - keston 61802 *Pro_One_Raygun* (CC BY-NC 4.0).
15. Others [D/S]:
    - Perfect Circuit https://www.youtube.com/watch?v=hxq0m3SccDg (partly through an MF-104M);
    - AnalogAudio1 https://www.youtube.com/watch?v=ai2LoTEAi9Y (reverb/delay);
    - RetroSound sound demo https://www.youtube.com/watch?v=GgSCZTckcqk;
    - search-only: K's Music Lounge zQGFYcww0gQ, synthpro service demo lCwSWwl0FyU.

No isolated raw oscillator notes with stated settings. No clean filter sweeps without talk-over. No
archive.org audio. No free sample pack with a clear licence. The Waveformless 2009 free Pro-One drum
pack has no licence stated [N].

**Spread:**
- Starsky's unit appears in items 1–3 and 5 (Clubbing TV).
- Others: Gearjunkies, RetroSound, soitgoesmusic, Sean C, Under the Big Tree, once upon a synth,
  Telefunkian, polynominal, WCS.

That is roughly 8–10 distinct units, but almost all through talk-over, music or effects.

### 4.2 Measurements

- KVR, 2017-03-22, Urs Heckmann [N, opened by a subagent]: on the real unit the waveform-edge
  ripples are symmetric top and bottom. Another poster notes the "square" is not exactly 50 %.
- audiodiwhy, April 2026: a VCF clone, not a real unit. The filter input expects about 10 Vpp.
- No published filter response plot, spectrum or measured envelope time of a real Pro-One was
  found. TM100A §1 and §5 (section 1.5 above) are the hard numbers.

### 4.3 Third-party models

- **u-he Repro-1** (beta 2016, v1.1.3 in 2024): component-level, commercial. A free demo exists; not
  installed. Its sequencer (32 steps) and arp differ from the original.
- **Behringer PRO-1** (2019): a hardware clone. Its schematic is Behringer's, not SCI's; not checked
  in detail.
- **Wine Country Sequential / Zarg Pro One** for Creamware Scope (~2005):
  - a modelled CEM3340, "envelope curves … matched … using several original … Pro One keyboards";
  - a stock arp and sequencer;
  - DSP-card only.
- **EFM Pro-1** (old freeware, behavioural).
- **MAME's** CEM3340/3320/3310 device models (BSD-3, data-sheet level) as a second opinion.
- **Sequential Fourm** (2025): a new 4-voice poly "notably inspired by the Pro-One" in its
  modulation matrix. Not a reissue.
- No open-source Pro-One circuit model found.

### 4.4 Recommendation

The reference input is the weakest.
- Plan accuracy rounds around:
  1. the TM spec check points (exact);
  2. per-section audio cut from items 1–4 (filter sweeps, sync sweeps, envelope snaps), measured
     per note in the SH-101 way, accepting talk-over gaps;
  3. compare1.wav and polynominal for spectra.
- Repro-1's demo stays a sanity check only, since it is a model.
- The outward ask for raw owner recordings is worth more than anything else on this list.

---

## 5. Size versus our machines

| | SH-101 (`machines/sh101`) | Minimoog (`machines/minimoog`) | Pro-One (estimate) |
|---|---|---|---|
| Core code | 4,879 lines, 27 files (CPU + firmware, IR3109 at transistor level, CEM3340, env, VCA) | 7,756 lines, 10 files (discrete ladder, sparse Newton, three discrete VCOs) | **≈4–6k lines** |
| New chip models | IR3109 (decode), CEM3340, BA662 | none (discrete) | CEM3320 (new, the hard one), CEM3310 ×2 (new, small), CA3280 (new, small) |
| Reused | — | — | CEM3340 ×3 (SH-101), noise, MCS-48 core (+8021 table), half-band decimation, host |
| Firmware | real ROM | none | own (≈1 KB-class behaviour) until a dump |

The voice is about the SH-101's size:
- one more VCO and an LFO on the same chip;
- a simpler VCA;
- two envelope chips instead of a discrete ENV;
- a filter equal in effort to the IR3109, but without a decode to lean on.

The control side is smaller than the SH-101's, since the firmware is small and well specified. No
discrete ladder-sized solver is needed. First playable: one session after the name and target are
agreed. Accuracy is limited by references, not by circuit knowledge.

---

## 6. Policy and name

- **Discontinued [V].** Production ran 1981–1984 [N, VSE]. Sequential's product page (2026-11-12)
  lists the Prophet-5 reissue, Fourm, Trigon-6, Prophet-6, Take 5, Pro 3 and Prophet Rev2; no
  Pro-One. Fourm (2025) is a new poly, not a reissue. The recent-machines rule allows it.
- **Model number [V]:** SCI's own documents say **Model 100**: the TM100A cover, the CM100B title
  page ("MODEL 100, S/N 1 and up"), SD112's title block (100) and SD121's (100.1.2, model 100 rev
  1.2). An earlier note's "Model 101" was wrong.
- **Name:** `se-mono-p1`, a short form of "Pro-One" (README, "Plugin names"); code `Sp1m`.

---

## 7. Open questions

1. Is there any 1982–84 production change (VCF, VCO, CEM chip revisions, keyboard) beyond the 1981
   ECNs? No document after TM100A 12/81 was found.
2. R1212: where is it, and what does it do (SD112 rev C)?
3. R1196 in the parts list (43K) versus 1.8M on the schematic.
4. Noise path: does the ×214 preamp clip at high MIX NOISE on a real unit? Check with SPICE and
   recordings.
5. The CEM3320 cell's large-signal behaviour (the second-harmonic mechanism, input diode current
   limits, how hard the mixer drives it). Needs a die decode or owner measurements.
6. The firmware details in §3.3.
7. Where the J-wire to membrane cut really is, and whether it matters at all (contact bounce
   against the scan).
8. The exact 8021 test-mode pin table: the 8021 data sheet, attached to the EEVblog thread, was not
   downloaded.

## 8. Data that would settle the open questions

- **A read of U113** (SCI 1-039). The 8021 is socketed and Intel's test mode 1b clocks the ROM out
  on Port 0; a dead chip can be decapped and read optically. With it the firmware is exact.
- **Raw recordings of a unit**, direct, no effects, serial stated: saw and pulse per octave; a PW
  sweep; a sync sweep; CUTOFF sweeps at RES 0, 5 and 10; self-oscillation pitch per key; noise at
  MIX 2, 5 and 10; envelope snaps at 0 and 6; a short arp and sequence for the gate length.
- **A CEM3320 die photo**, for the gain cell's large-signal behaviour.
