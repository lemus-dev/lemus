# Pro-One circuit transcription: index, conventions, controls, errors

The Sequential Circuits Pro-One (Model 100, Rev 1.2) as drawn in TM100A (12/81): **SD121 rev B**
(microcomputer, keyboard, LFO, modulation, power supply; model no. 100.1.2) and **SD112 rev D**
(oscillators, filter, amplifier, envelope generators). Each file below lists every part of its
block with designator, value and connections, so a netlist can be written from it without the
drawing.

| File | Block | Sheet |
|---|---|---|
| `osc.md` | OSC A/B (CEM3340 U102/U103), pin-15 sums, octave switches and −1 V reference, pitch wheel, PW summers, OSC A sync, OSC B LO FREQ/KYBD, wave summers, trims | SD112 |
| `mixer-noise.md` | Mixer into the 3320, noise source, AUDIO IN, NOISE/EXT preamp, envelope follower, AGATE comparator | SD112 |
| `vcf.md` | CEM3320 U111, cutoff CV summer U115-8, output buffer U110-7, resonance loop | SD112 |
| `vca-output.md` | CA3280 VCA U109 (A2), VOLUME and I_ABC path, output driver, J8 | SD112 |
| `env.md` | CEM3310 U116/U117, their controls; gate/trigger logic (U114 4049, REPEAT/EXT, DRONE) | SD112, SD121 |
| `glide-cv.md` | AD558 DAC, glide OTA and current source, AUTO glide, 1 V subtractor, CV OUT / CV IN | SD121 |
| `lfo-mod.md` | LFO (CEM3340 U106), wave switches and summer, LFO reset Q102, mod sources, ROUTE switches, buses, MOD wheel, destination switches | SD121, SD112 |
| `cpu.md` | 8021 U113 pins, 37-key matrix, switch row, D103, J101 | SD121 |
| `power.md` | Transformer, regulators, rail users | SD121 |

---

## 1. Sources

Paths are relative to the machine's `private/` link (`tools/link-private.sh`).

| Key | Document | Local file(s) |
|---|---|---|
| **SD121**, **SD112** | The two schematic sheets in TM100A, PDF pp. 40 and 41 (150 dpi grey, 2657 × 1827 px) | `docs/manuals/tm100a/Sequential_Pro_One_Technical_Manual.pdf`; renders at 300 dpi `docs/schematic/crops/tm-40.png`, `tm-41.png` (5313 × 3654); block crops `docs/schematic/crops/sd121-*.png`, `sd112-*.png` (§6) |
| **SF** | The same sheets, 1-bit scan (synthfool; polynominal's `service.pdf` is identical) | `docs/schematic/synthfool/sf-000.png` (SD121), `sf-001.png` (SD112); checks `docs/schematic/crops/synthfool-check-*.png` |
| **PL** | TM100A §6 parts list, pp. 6-1 to 6-7 (PDF pp. 53–59), read as images | `docs/schematic/crops/parts-53.png` … `parts-59.png` (200 dpi), column crops `partslist-p5*.png` |
| **TM** | TM100A text: §1 functional check, §2 theory of operation, §4 mechanical, §5 calibration | `docs/manuals/tm100a/tm100a_layout.txt` (pdftotext), `..._djvu.txt` (archive.org OCR) |
| **DS3320** | CEM3320 data sheet, printed in TM100A's appendix | text in `tm100a_layout.txt` (around line 2470) |
| **DS3280** | CA3280 pinout, Intersil FN1174 | `docs/datasheets/rca/CA3280_intersil_FN1174.pdf` |
| **DS3340** | AS3340 data sheet (pin names, equations); the Curtis sheet is image-only | `../sh101/docs/papers/vco_cem3340/alfa_2020_as3340_as3345_datasheet_v7.txt`; `docs/datasheets/curtis/CEM_3340-3345_Long.pdf` |
| **TRIM** | Trimmer locations | `docs/schematic/synthfool/SCI_Pro_One_trim_locations.jpg` |
| **R** | `docs/research.md`, the phase 0 digest | |

## 2. Conventions

Each number is labelled with how it was obtained, as in the SH-101's circuit files:

- **Read**: from the drawing, with a citation. Tables are Read unless a cell says otherwise; "PL"
  marks a parts-list value.
- **COMPUTED**: derived here, with the arithmetic.
- **CORRECTED**: the drawing, the TM text or R is wrong; the evidence is given.
- **UNCERTAIN**: illegible, conflicting, or an inference about how the circuit works.

Symbols on both sheets:

| Symbol | Meaning |
|---|---|
| Arrow with "+15V", "−15V", "+5V", "−5V" | that rail (regulated, `power.md`) |
| Open triangle pointing down (▽) | ground. U104-12, the + input of an inverting summer, goes to it; so does J1-1, the transformer's centre tap |
| Rake symbol | earth, in SD121's Rev 1.1 primary inset only |
| ⟨A⟩, ⟨B⟩ flags | signal continued on sheet A (SD121) or B (SD112); TM §3-1 |
| △A, △B | resistors "MATCHED TO .01%" (SD112 note) |
| Boxed letter (A, B, C, D) beside a part | changed by that revision (title-block ECN table) |
| Circled voltages ("4.3V", ".62V", "1–4V") | nominal node voltages printed on SD121 |
| Dashed part in brackets, ⚠1 | optional, for the digital interface |

- Unless marked, resistances in ohms and capacitances in µF (TM §3-1). Resistor tolerance from the
  PL part number: R-001…R-092 are 5 %, R-101…R-177 1 %, R-200…R-228 pots and trims (PL note, p. 6-3).
- Pots: every panel pot is "R-228 100K POT LIN" (PL), including VOLUME. "Top" below is the end
  drawn at the top, toward the arrowed rail; I take it as the clockwise (10) end. Only R1139 is
  marked "CW" on the drawing; the others are UNCERTAIN as to direction, but every one makes sense
  with top = 10.
- Slide switches: drawn as columns of contacts with the slider as two thick bars. DPDT (PL S-046):
  per pole a common between two throws; Sequential parallels the two poles on most of them. DP3T
  (PL S-047): four contacts per pole, the slider bridging neighbours. The position drawn is noted
  per switch.
- V_T = 25.7 mV (25 °C) in all calculations.

## 3. ICs

| U | Part (PL) | Sections |
|---|---|---|
| U101 | LM348 quad (741-type) | 1-2-3 W-MOD source buffer; 5-6-7 W-MOD follower; 8-9-10 LFO summer; 12-13-14 direct source buffer |
| U102, U103 | CEM3340 | OSC A, OSC B |
| U104 | LM348 | 12-13-14 OSC A octave; 8-9-10 OSC A PW; 1-2-3 OSC B octave; 5-6-7 OSC B PW |
| U105 | TL082 | 5-6-7 OSC A summer (follower); 1-2-3 OSC B summer |
| U106 | CEM3340 | LFO |
| U107 | LM348 | 12-13-14 noise ×3; 5-6-7 −1 V buffer; 8-9-10 envelope follower; 1-2-3 AGATE comparator |
| U108 | NE5532 | 1-2-3 NOISE/EXT preamp; 5-6-7 audio driver |
| U109 | CA3280 dual OTA | A1 (1, 2, 3, 13–16) glide; A2 (6–12) final VCA |
| U110 | TL082 | 1-2-3 glide buffer; 5-6-7 filter buffer |
| U111 | CEM3320 | VCF |
| U112 | AD558 | 8-bit DAC, 6 bits used |
| U113 | 8021 (SCI I-039) | microcomputer |
| U114 | CD4049 hex inverter, on +5 V | gate/trigger logic |
| U115 | LM348 | 1-2-3 CV OUT driver; 5-6-7 1 V subtractor; 8-9-10 filter CV summer; 12-13-14 VCA CV |
| U116, U117 | CEM3310 | filter and amp envelopes |
| U118–U121 | 79M15, 7905, 78M05, 78M15 | −15, −5, +5, +15 V |

Transistors: Q101, Q103–Q106 2N4250 (PNP); Q102 2N3904 (NPN). Diodes D101–D118 1N914 (D103
optional), D119–D122 1N4002.

---

## 4. Panel controls

### 4.1 Pots (all 100K linear: PL R-228, wheels R-207)

| Panel name | Ref | Top | Bottom | Wiper → | File |
|---|---|---|---|---|---|
| OSC A FREQUENCY | R119 | +15 V | ground | R131 1.2M → U102-15 | osc |
| OSC A PULSE WIDTH | R165 | −5 V | ground | R169 100K → U104-9 | osc |
| OSC B FREQUENCY | R139 | +15 V | R141 47K → S116: −15 V (LO FREQ) or open (NORMAL) | R153 300K → U103-15; C110 .01 to ground | osc |
| OSC B PULSE WIDTH | R187 | −5 V | ground | R186 100K → U104-6 | osc |
| MASTER TUNE | R1210 | +15 V | ground | R126 4.7M → U102-15, R146 4.7M → U103-15 | osc |
| MIXER OSC A | R1132 | U105-7 | ground | R1147 150K → U111-1 | mixer-noise |
| MIXER OSC B | R1133 | U105-1 | ground | R1148 120K → U111-1 | mixer-noise |
| MIXER NOISE/EXT | R1134 | J7 tip (noise normalled) | ground | C137 .01 → U108-3 | mixer-noise |
| FILTER CUTOFF | R1188 | +15 V | ground | R1171 100K → U115-9 | vcf |
| FILTER RESONANCE | R1189 | +15 V | ground | R1157 200K → U111-9 | vcf |
| FILTER ENVELOPE AMOUNT | R1190 | U116-2 | ground | R1172 47K → U115-9 | vcf |
| FILTER KEYBOARD AMOUNT | R1191 | J6 tip (KYBD CV normalled) | ground | R1173 75K → U115-9 | vcf |
| FILTER ATTACK | R1192 | R1196 1.8M → −5 V | ground | U116-15 | env |
| FILTER DECAY | R1193 | R1198 2.0M → −5 V | ground | U116-12 | env |
| FILTER SUSTAIN | R1194 | R1199 200K → +15 V | ground | U116-9 | env |
| FILTER RELEASE | R1195 | R1200 1.8M → −5 V | ground | U116-13 | env |
| AMP ATTACK | R1202 | R1206 1.8M → −5 V | ground | U117-15 | env |
| AMP DECAY | R1203 | R1207 2.0M → −5 V | ground | U117-12 | env |
| AMP SUSTAIN | R1204 | R1209 200K → +15 V | ground | U117-9 | env |
| AMP RELEASE | R1205 | R1208 1.8M → −5 V | ground | U117-13 | env |
| VOLUME | R1211 | U117-2 | ground | U115-12 | vca-output |
| LFO FREQUENCY | R160 | +15 V | ground | R191 200K → U106-15 | lfo-mod |
| GLIDE RATE | R1139 | CW end tied to the wiper, on Q105's base node | ground | (rheostat, 0 at GLIDE 0) | glide-cv |
| MOD LFO AMOUNT | R103 | U101-8 | ground | S120 | lfo-mod |
| MOD FILT ENV AMOUNT | R101 | U116-2 | ground | S103 | lfo-mod |
| MOD OSC B AMOUNT | R102 | U105-1 | ground | S110 | lfo-mod |
| PITCH wheel | R1 | R118 82K → +15 V | R117 82K → −15 V | D101/D102 deadband → R127, R145 | osc |
| MOD wheel | R2 | U101-1 | ground | U101-5 | lfo-mod |

26 panel pots (PL: R101–103, R119, R139, R160, R165, R187, R1132–34, R1139, R1188–95, R1202–05,
R1210/11) plus the two wheels. The wheels' travel is limited by molded stops (TM §4-4): the MOD
wheel is trimmed to ground at its bottom stop; the PITCH wheel to 0 V at its centre detent.

### 4.2 Trims

| Ref | Name | Value | Wiring | File |
|---|---|---|---|---|
| R120 / R140 | OSC A / B OFFSET | 100K | +15 V to −5 V; wiper → R124 / R144 1M → pin 15 | osc |
| R128 / R148 | OSC A / B SCALE | 5K | rheostat with R129 / R149 26.7K from pin 1 to −5 V | osc |
| R135 / R157 | OSC A / B HI TRIM | 25K | pin 7 to ground; wiper → R132 / R154 820K → pin 15 | osc |
| R1111 | −1 VOLT TRIM | 20K (PL 25K) | rheostat in −15 V → R1111 → R1110 90.9K → R1109 7.5K | osc |
| R1138 | VCA BALANCE | 100K | +15 V to −15 V; wiper → R1137 200K → U109-10 | vca-output |
| R1181 | DAC SCALE | 1K | rheostat (third pin open), V OUT → R1180 1.5K → R1181 → V SENSE/V SEL | glide-cv |

### 4.3 Switches

| Ref | Panel | Type (PL) | Positions (drawn position in bold) | File |
|---|---|---|---|---|
| S105 | OSC A OCTAVE | DP4T rotary | 0 / 1 / 2 / 3 (**0**) | osc |
| S106 | OSC A sawtooth | DPDT slide | on / **off** | osc |
| S107 | OSC A pulse | DPDT slide | on / **off** | osc |
| S108 | OSC A SYNC | DPDT slide | SYNC / **OFF** | osc |
| S112 | OSC B OCTAVE | DP4T rotary | 0 / 1 / 2 / 3 (**0**) | osc |
| S113 | OSC B sawtooth | DPDT slide | on / **off** | osc |
| S114 | OSC B triangle | DPDT slide | on / **off** | osc |
| S115 | OSC B pulse | DPDT slide | on / **off** | osc |
| S116 | OSC B LO FREQ | DPDT slide | LO FREQ / **NORMAL** | osc |
| S117 | OSC B KEYBOARD | DPDT slide | KYBD / **OFF** | osc |
| S104 | MOD TO OSC A FREQ | DP3T slide | WH / **OFF** / DIR | lfo-mod |
| S109 | MOD TO OSC A PW | DP3T slide | WH / **OFF** / DIR | lfo-mod |
| S111 | MOD TO OSC B FREQ | DP3T slide | WH / **OFF** / DIR | lfo-mod |
| S119 | MOD TO OSC B PW | DP3T slide | WH / **OFF** / DIR | lfo-mod |
| S121 | MOD TO FILTER | DP3T slide | WH / **OFF** / DIR | lfo-mod |
| S120 | LFO ROUTE | DPDT slide | WHEEL / **DIRECT** | lfo-mod |
| S103 | FILT ENV ROUTE | DPDT slide | WHEEL / **DIRECT** | lfo-mod |
| S110 | OSC B ROUTE | DPDT slide | WHEEL / **DIRECT** | lfo-mod |
| S122 | LFO sawtooth | DPDT slide | on / **off** | lfo-mod |
| S123 | LFO triangle | DPDT slide | on / **off** | lfo-mod |
| S124 | LFO square | DPDT slide | on / **off** | lfo-mod |
| S118 | GLIDE | DPDT slide | AUTO / **NORMAL** | glide-cv |
| S125 | SEQUENCER | DP3T slide (A: matrix, B: LFO reset) | SEQ 1 / OFF / SEQ 2 | cpu, lfo-mod |
| S126 | RECORD | DPDT slide | on / off | cpu |
| S127 | ARPEGGIATOR | DP3T slide (A: matrix, B: LFO reset) | UP / OFF / UP/DOWN | cpu, lfo-mod |
| S128 | MODE RETRIG | DPDT slide | on / off | cpu |
| S129 | MODE REPEAT/EXT | DPDT slide | REPEAT / **NORM** | env |
| S130 | MODE DRONE | DPDT slide | DRONE / **OFF** | env |
| S1, S2 | POWER, LINE VOLTAGE 115/230 | chassis | | power |

28 PCB switches (PL S103–S130).

### 4.4 Jacks

| Ref | Panel | Type (PL) | Wiring | File |
|---|---|---|---|---|
| J2 | CV IN | mono, switched | tip → BD CV; NC ← U115-7 | glide-cv |
| J3 | GATE/CLK IN | mono, switched | tip → R1184 24K; NC ← LFO square | env |
| J4 | CV OUT | mono | tip ← U115-1 | glide-cv |
| J5 | GATE OUT | mono | tip ← U114-12 | env |
| J6 | FILTER CV IN | mono, switched | tip → R1191; NC ← BD CV | vcf |
| J7 | AUDIO IN (mono only) | stereo, switched | tip → R1134; tip NC ← noise; ring → −EXT | mixer-noise |
| J8 | AUDIO OUT | stereo | tip ← R1126 1K, ring ← R1125 1K (TM §2-6), both from U108-7 | vca-output |

---

## 5. Drawing errors and disagreements

| # | Item | Sources | Evidence and decision | File |
|---|---|---|---|---|
| 1 | **R123** (OSC A initial frequency) | SD112, SF: 220K. PL: 270K | With 270K OSC A's fixed current (55.6 µA) equals OSC B's (R1212 + FREQ floor, 55.8 µA), the point ECN C's R1212 change lands on; and A2 = 440 Hz needs OFFSET at the end of its range with 270K but far outside it with 220K (AS3340 constants). **270K, UNCERTAIN** | osc §7.1 |
| 2 | **R170, R178** (PW summer feedback) | SD112, SF: 100K. PL: 110K | TM §2-2: "R170 sets the summer gain to 1". **100K, UNCERTAIN** | osc §7.2 |
| 3 | **R1111** (−1 V trim) | SD112, SF: 20K. PL: 25K | Range only | osc §7.3 |
| 4 | **R1196** | SD112 1.8M (ECN A), TM §2-7. PL: "R-086 43K" | PL wrong (R-086 is R104's 43K; not a shifted line). **1.8M** | env §1.1 |
| 5 | **R1120** | SD112 rev D 200K (ECN 103), TM §2-4. PL: 100K | PL predates ECN 103. **200K** | mixer-noise §2 |
| 6 | R137, R159 | SD112 "2.2M 1%", PL 2.21M | Same part (1 % series). **2.21M** | osc §1.1 |
| 7 | C132, C133 | SD112 2.2 µF 50 V; PL "2.2 15V ELECT" | Rating only | mixer-noise §4 |
| 8 | Filter buffer gain | TM §2-5 "2.4 (R1144/R1146)" | Non-inverting: 1 + 240K/100K = **3.4** (also R §1.5) | vcf §3 |
| 9 | `tm100a_layout.txt` (pdftotext) misreads part numbers and values | e.g. §2-5 "R1173 sets the basic control range" (djvu OCR and the page: R1175); §2-7 "ta l&M" (page: 1.6M) | Check TM quotes against the djvu text or the page image | — |
| 10 | TM §2-7 "R1196, R1200, R1206, R1205" (the 1.8M resistors); "decrease ... to 1.6M ... 20 seconds" | page image `tm-p29-env-text.png` | R1205 is a pot; the resistor is **R1208** (TM typo). CORRECTED R §1.6: the long-attack mod is **1.6M**, not 1M | env §1.1 |
| 11 | TM §5-1 C0 at CV OUT "approximately 0.883V" (pdftotext; copied into R §1.5) | djvu OCR: 0.083 V | 13 × 83.3 mV − 1 V = **0.083 V** | glide-cv §1 |
| 12 | R §1.3 "R1212 not found" | | R1212 820K is OSC B's initial-frequency resistor, +15 V → U103-15 (box C) | osc §1.2 |
| 13 | R §1.3 "R1174 2K into pin 12" | | R1174 is U115-8's feedback; pin 12 is driven directly | vcf §2 |
| 14 | R §1.3 "R1142 20K with R1140 20K to ground" (VCA input) | | R1140 is on U109-10 (−IN), with R1137 from VCA BAL | vca-output §1 |
| 15 | R §1.3 "C149 couples −GATE into Q105's base" | | C149 drives node N (R1167/R1166); the base is reached through R1166 | glide-cv §2.3 |
| 16 | R §1.3 "Attack 1.8M, decay 2.0M, release 1.8M timing resistors" | | CV-divider resistors; timing is the 3310's C156/C161 and R1197/R1201 | env §1.1 |
| 17 | R §1.4 "Q102 discharges the LFO timing cap" | TM §2-14 says the same | Q102 pulls U106-10 (triangle out) through R1100 820, like Q101 on OSC A | lfo-mod §3 |
| 18 | S113, S115, S122, S124 open their resistor when off | SD112, SD121 | OSC A's S106/S107 ground theirs. As drawn on two sheets: transcribed as the circuit; their wave levels interact (UNCERTAIN) | osc §6.2, lfo-mod §2 |
| 19 | S116 NORMAL contact open | SD112, SF | Deliberate: makes R139 a rheostat with OSC A's 12.5 µA span | osc §3.2 |
| 20 | S125B / S127B contact drawing | SD121 | Slider bars drawn beside SEQ 1 / UP but labelled OFF; read functionally from TM §2-14 | lfo-mod §3 |
| 21 | SD121 "LAST" table: R1211 | | R1212 (ECN C, SD112) is missing from it | power §4 |
| 22 | R §1.5 "36 keys" (Vintage Synth Explorer) | SD121 matrix, TM | **37 keys**, C0–C3 | cpu §2 |

## 6. Crops

All in `private/docs/schematic/crops/`; geometry in the 300 dpi renders `tm-41.png` (SD112) and
`tm-40.png` (SD121), as W×H+X+Y.

| Crop | Geometry | Crop | Geometry |
|---|---|---|---|
| sd112-osc-a-octave | 1195x1233+94+284 | sd121-cpu-top | 1062x1100+189+341 |
| sd112-osc-a-vco | 1214x1081+910+322 | sd121-cpu-bottom | 1062x1138+189+1328 |
| sd112-osc-a-wave-sync | 1214x1461+1897+322 | sd121-keymatrix | 1555x1138+683+455 |
| sd112-osc-a-pw | 1214x607+683+1214 | sd121-switchrow | 1593x834+683+1442 |
| sd112-osc-b-octave | 1195x1593+94+1518 | sd121-dac | 910x1138+2239+303 |
| sd112-osc-b-vco | 1138x1024+1138+1669 | sd121-glide | 1024x1062+2960+303 |
| sd112-osc-b-wave | 1214x910+2049+1745 | sd121-cv-out | 1138x607+3795+683 |
| sd112-osc-b-pw-dest | 1328x1100+721+2125 | sd121-lfo | 1366x986+2239+1290 |
| sd112-mod-dest-a | 721x645+721+948 | sd121-lfo-summer | 1138x948+3605+1328 |
| sd112-noise | 1252x645+2163+1252 | sd121-mod | 1404x1100+3529+2125 |
| sd112-envfollow-agate | 1176x569+3225+1252 | sd121-mode-gate | 1328x607+189+2201 |
| sd112-vcf | 1252x1062+2960+303 | sd121-repeat-ext | 1290x493+1442+2239 |
| sd112-vca-out | 1328x834+3984+303 | sd121-lfo-reset | 872x569+3111+2428 |
| sd112-cutoff-cv | 1138x834+4174+1062 | sd121-power-a | 1366x815+227+2732 |
| sd112-volume | 1062x645+3415+1821 | sd121-power-b | 1518x815+1518+2732 |
| sd112-kbd-amount | 1214x569+4098+1897 | sd121-titleblock | 1404x360+3908+3225 |
| sd112-env-amp | 1062x1252+2428+2277 | | |
| sd112-env-filt | 1593x1138+3415+2201 | | |
| sd112-titleblock | 2314x360+2998+3225 | | |

Zooms (enlarged sub-crops): `sd112-s105-octave-zoom`, `sd112-q101-sync-zoom`,
`sd112-s109-dest-switch-zoom`, `sd112-s116-lofreq-zoom`, `sd112-mixer-bus`,
`sd112-u108-preamp-zoom`, `sd112-u117-pins-zoom`, `sd112-oscb-wave-switches-zoom`,
`sd112-pitchwheel-mastertune`, `sd121-glide-rate-zoom`, `sd121-lfo-outputs`,
`sd121-lfo-pulse-routing`, `sd121-lfo-reset-j3`, `sd121-s120-route-zoom`,
`sd121-wmod-direct-buffers`, `sd121-s129-s130-zoom`, `sd121-lfo-wave-switches-zoom`,
`sd121-dac-scale-zoom`, `sd121-gate-driver-line`. TM text checked on the page image:
`tm-p29-env-text`, `tm-p29-vca-text` (PDF p. 29).

## 7. Open points for the netlist author

- R123 (270K or 220K), R170/R178 (100K or 110K): choose, and keep the other as a switch for
  checks. The tuning script trims OFFSET and SCALE either way.
- The DAC's gain network: the AD558's internal resistors are not in our sources; set the gain to
  83.33 mV per step (TM §5-1) and model R1181 as the trim.
- CEM3340/3320/3310 internals and constants are data-sheet level (R §2); the LFO's range from the
  AS3340 equations (0.13–91 Hz) disagrees with TM's ¼–25 Hz.
- The wheels' mechanical travel (stops) is undocumented; the pitch-bend range needs a measurement
  or a recording.
- The 3310's trigger input: no DC return is drawn after C157.
- Q103's breakdown voltage and noise level: fit to recordings (R1120 was changed for this).
