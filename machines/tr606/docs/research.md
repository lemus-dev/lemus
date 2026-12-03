# TR-606 emulation research digest

Phase 1 of the machine (CONTRIBUTING.md): what the TR-606 is, block by block, from the sources
in `docs/sources.md`, with a recommendation for each block and the open questions. Page and grid
references are to the service notes (S1): "p5 G-12" is page 5, row G, column 12. Values marked
*nominal* are worked out here from part values and are checked against ngspice in phase 4;
`docs/circuit/` holds the part-by-part transcription.

## 1. The unit and the target

- Roland TR-606 Drumatix, 1981-84. Seven voices (BD, SD, LT, HT, CY, OH, CH) plus accent, a
  16-step sequencer with 32 patterns (16 in each of two pattern groups), 7 tracks of 64 measures
  or one of 256; tempo 40-300 BPM (S1 p1, specifications).
- Controls: MODE (pattern write, pattern play, track write, track play), TRACK/INSTRUMENT
  selector (AC, BD, SD, LT, HT, CY, OH, CH), TEMPO, six level knobs (AC, BD, SD, L/H TOM, CY,
  O/C HIHAT), POWER/VOLUME, CLEAR/RESET, RUN/STOP, FUNCTION, PATTERN GROUP, TAP, 16 step keys
  with LEDs, SCALE (1-4) (S1 p1).
- Jacks: OUTPUT (1 kΩ), stereo headphones (LA4140), TRIGGER OUT x2 (LT, HT: +14 V, 20 ms),
  SYNC (DIN: 1 RUN/STOP, 2 GND, 3 CLOCK; p4 adds 4 TAP), INPUT/OUTPUT selector, RUN/STOP
  footswitch jack, DC 9 V. Power: four C cells (6 V) or a 9 V adaptor (S1 p1, p4 R-1).
- **Target (agreed 2026-11-27):** the last revision S1 documents, S/N 161000 on, with every
  engineering change (S1 p8): R9/R10 150k (S/N 087000), power-on reset parts (091500, 092000),
  TM-2 220k and R12 47k (114700, 148400), TC4011BP/MN4013B logic (148400), Q45 omitted, D40
  RD6.8EB2, R239 27k (148400), **R226 680k** ("to shift the generator's frequency relative to
  others' for better CY sound", 148400), **IC10 uPC4558C** (noise amp, "more NOISE gain margin",
  159500), and R-C networks EXR-P 4.7k/0.001 for R97/C110, R308/C329, R305/C330 (161000). Only
  R226 and IC10 change the sound; earlier units can be a switch later (as the 808's EARLY/LATE).
  The schematic's own notes give the same changes by production lot (p5: "84 lot ~ 680k",
  "IC10 2904 → 4558 for 95 lot ~", "for 100 lot" R-C networks).

## 2. Architecture (S1 p3 block diagram, p4 CPU board, p5 voice board)

- **CPU board (p4):** uPD650C-128 (IC4), two uPD444C 1024x4 CMOS RAMs (IC7, IC8, battery
  backed), the switch board's key matrix and LEDs through boosters Q403-Q410, a status buffer
  and gate (IC3 HD14001BP, Q5, Q7, Q8) for TEMPO CLOCK, RUN/STOP and TAP, the mode/scale/
  instrument encoder diodes, the tempo oscillator (IC1 HD14584B, VR1, TM-2, IC2 HD14013BP), the
  CPU's LC clock (T1, IFT1) and the interrupt clock (IC1, TM-1), the common trigger
  (IC6 HD14011BP, Q412) and the accent driver (Q9, Q10, Q11, VR2 AC LEVEL).
- **Voice board (p5):** BD, SD, CY, OH/CH, the noise generator, the mixer and output, the
  trigger outputs and the power supply; the sub board carries LT, HT and the headphone amp.
- All NPN on the main and sub boards are 2SC945(P), PNP 2SA733(P); switch board 2SC2021(R) and
  2SA937(Q); diodes 1S2473; op-amps JRC2904 except IC15 uPC4558 (p5 N-36).

## 3. CPU and firmware

Facts:
- NEC uPD650C-128, a uCOM-43 like the 808's uPD650C-085 and the 303's uPD650C-133; 2048-byte
  mask ROM (MAME `tr606`). Clock: LC oscillator, IFT1 adjusted for 2.2 µs a cycle at TP-1
  (S1 p8 ADJUSTMENT), 454,545 Hz in MAME.
- Interrupt clock: an HD14584 RC oscillator, TM-1 adjusted for 1.8 ms at TP-2 (S1 p8).
- Pin functions (S1 p2 "uPD650C FUNCTIONAL DESCRIPTION"; the table's title says -085, a
  carry-over from the 808's notes): PH0-3 switch scan and status-gate select; PA0-3 switch
  inputs and STATUS (TEMPO CLOCK, START/STOP, TAP); PB0-3 step switches; PG0-3 step LED drive;
  PE0-3 memory bank select / instrument data CH, OH, CY, HT; PD0-3 memory addresses; PF0-3 step
  numbers / instrument data LT, SD, BD, AC; PC0-3 RAM data; PI0 memory WE, PI1 memory CE (with
  PE2-3 at the address decoder), PI2 the instrument trigger pulse.
- The board is the 808's in miniature: two RAMs where the 808 has four, the same dual use of
  address lines as instrument data, the same status gate and common trigger.

Recommendation: port the 808's uCOM-43 core and board wrapper (`machines/tr808/core/ucom43.*`,
`machine.*`) into the machine's namespace; map the I/O by running the ROM with a scripted driver
(`tools/tr606seq`, from `tr808seq`), checking each line against the owner's manual (S4). RAM is
plugin state.

## 4. Tempo, sync and the open hat's tempo link

Facts:
- Tempo oscillator: IC1 HD14584B gates with VR1 1MC (TEMPO), TM-2 (220kB from lot 84; 22kB
  with R12 100k for lots 1-46) and C8 0.039 µF, divided by IC2a/IC2b (HD14013BP) (p4 A-2..H-9).
  Adjustment: TM-2 for 8 ms a cycle at TP-3 with TEMPO at FAST, and 65 ms at SLOW (S1 p8).
  At 24 clocks a quarter note that is 312 BPM and 38 BPM *nominal*, against the 40-300 of the
  specifications.
- SYNC IN/OUT switch SW1 with Q3/Q4 (p4 M-3..Q-8); the DIN's TEMPO CLOCK, RUN/STOP and TAP
  reach the status gate through Q5, Q7, Q8 and IC3.
- The open hat's envelope has an "ENVELOPE SHUT OFF" (Q24, Q25) fed with the tempo clock
  (p3 Q-34, p5 "to p.4 4-D" through R6 15k), from the internal oscillator, not the sync input.
  Roland: the TEMPO knob sets the open hat's length, even when synced (S6).

Recommendation: model the tempo oscillator as its circuit (Schmitt RC, VR1's taper), since its
output reaches the sound through the open hat; DIN sync from the host as on the 808 (24 ppqn),
host sync off by default.

## 5. Common trigger and accent

Facts (corrected by the transcription, `docs/circuit/trig.md`): TRIG is Q11's emitter, driven by
PI2 through D6; the accent (PF3 and PI2 together, the diode AND D7/D12 with R41) turns Q10 and Q9
on, which raise Q11's base through VR2 (AC LEVEL, a rheostat): TRIG is 4.76 V plain and up to
14.3 V accented, and its height is the accent (there is no separate accent line). IC6 only decodes
the RAMs' chip enable and Q412 inverts PI0 into their /WE. Specifications: output 2 Vp-p with AC at
MIN and 6 Vp-p at MAX (volume max, mix knobs centre).

Recommendation: netlist the trigger and accent stage with each voice, as the 808 does.

## 6. Bass drum (p5 A-3..D-17)

Facts: BD trigger through Q14 (R69 22k, R68 10k) and Q15 (R62 4.7k, R67 10k, R63 10k, R64 1k)
into C25 0.47 µF. (Q20 beside it, with R122, R92-R94, is the trigger outputs' comparator reference,
not an accent stage: `docs/circuit/bd.md`.) The pulse drives
**two op-amp bridged-T resonators in parallel**: IC5A (C20, C19 0.056 µF, R59 680k, R58 3.3k)
and IC5B (C24, C23 0.015 µF, R61 560k, R66 12k), bias from +15G through R52 10k, R51 22k, R65
47k, C18 47 µF; summed through R56 10k/C16 and R60 18k/C22 at VR3 (BD LEVEL, 50kB).
Nominal resonances 1/(2πC√(R_f R_s)): IC5A 60 Hz (Q ≈ 7.2), IC5B 129 Hz (Q ≈ 3.4).

Recommendation: one netlist, both resonators, op-amps as the 2904's macromodel (slew, output
swing at +15 V single supply, crossover).

## 7. Snare drum (p5 E-6..H-17)

Facts: trigger Q19, Q18 (R97 4.7k with C110 0.001, the R-C network CR97 in the target); one
bridged-T resonator IC10A (C33, C32 0.027 µF, R112 820k, shunt R115 680 with R107 330 and Q17,
the "attack" switch); envelope Q16 and VCA Q30 for the noise, which is high-passed by Q32
(C52, C58 0.0018 µF); the tone (R110 68k, C30) and the noise (R111 10k) meet at VR4 (SD LEVEL).
Nominal resonance with R107 + R115 in the centre leg 205 Hz (Q ≈ 14), 358 Hz with Q17 shorting
R115 (`docs/circuit/sd.md`).

Recommendation: one netlist; Q17's action on the shunt resistor is what moves the pitch at the
attack and needs the transistor model, not a switch.

## 8. Toms (sub board, p5 I-7..O-20)

Facts: LT trigger Q303/Q304 (R308/C329, CR308 in the target), HT trigger Q301/Q302 (R305/C330,
CR305). LT resonator IC9A: C304, C305 0.027 µF, R324 + R325 2 MΩ, shunt R323 180 + R318 820
with Q307 across R318 (attack); HT resonator IC9B: C310, C311 0.018 µF, R335 + R336 2 MΩ,
shunt R334 100 + R333 820 with Q308. A shared noise path (LPF Q309, VCA Q310, envelope Q305/
Q306) adds noise to both toms; L/H TOM LEVEL VR5. Nominal resonances with the full shunt:
LT 132 Hz, HT 206 Hz; with the attack transistor fully on: LT 311 Hz.

Recommendation: one netlist for the sub board's two toms and their shared noise, since the
noise VCA is common.

## 9. Metallic source, cymbal and hi-hats (p5 O-24..U-37)

Facts:
- Six HD14584BP Schmitt-trigger RC oscillators (IC16, +5 V): R226 680k/C99 0.015 µF, R225
  470k/C98 0.01, R224 330k/C97 0.01, R244 560k/C107 0.015, R245 560k/C108 0.012, R246 470k/
  C109 0.012; each output through 150k (R227-R232) to a common node with R210 1k. RC products
  10.2, 4.7, 3.3, 8.4, 6.72, 5.64 ms; before the change R226's was 4.95 ms, next to R225's 4.7.
- Two bandpass filters from the common node: IC15B (C90, C91 0.0068 µF, R220 82k, R222 560;
  nominal 3.45 kHz, Q ≈ 6) and IC15A (C94, C95 0.0033 µF, R212 82k, R223 560; nominal 7.1 kHz).
  The cymbal takes both (the low band through the ✱ flags into Q39, the high into Q38), the hats
  the high band only (`docs/circuit/metal.md`, `cy.md`).
- Cymbal: trigger Q28/Q29 (R89, R125-R127, R141 220), envelope Q35 (C49, C47, C48 2.2 µF), two
  VCAs Q38, Q39 and high-pass Q40 and IC12B, CY LEVEL VR6 (p5 O-6..U-24).
- Hats: OH trigger Q26/Q27, envelope Q36 with the shut-off pair Q24/Q25 (tempo clock via R6
  15k); CH trigger Q21/Q22, envelope C42 0.47 µF, VCA Q37; common high-pass IC12A, O/C HIHAT
  LEVEL VR7. CH chokes OH through R135 and Q25, which drain the open hat's envelope (a fast fade,
  about 23 dB; D33 is the open hat's feed into Q37: `docs/circuit/hats.md`).

Recommendation: the 808's metallic source (BLEP squares from Schmitt thresholds at 5 V, from the
HD14584 data sheet) feeding netlists of the filters, envelopes and VCAs.

## 10. Noise, mixer and output

Facts: noise from the junction of Q31 amplified by IC10B (uPC4558C in the target), level trim
(drawn TM3 on p5 F-21, "NOISE LEVEL 1 Vp-p"; the adjustment text calls it TM-4: 130 mV rms at
TP-4). Mixer IC14A (R189 47k, C86 220 pF), POWER/VOLUME VR8 50kA, output stage IC14B (R190 33k,
R191 22k, C88 220 pF), C89 and R218 1k to OUTPUT; headphones IC13 LA4140.

Recommendation: noise as band-limited Gaussian at the measured level (as the 808), the mixer
and output stage as a netlist with the op-amp model.

## 11. Trigger outputs and power

TRIG OUT: AN6912 comparators (IC11) and Q33/Q34, +14 V for 20 ms on LT and HT. Power: four
C cells or the adaptor, a DC-DC converter (MC102C T2, Q43, Q44) to +15 V, Q46 to +5 V for the
HD14584s, Q42 6 V; rails split into +15B..+15H through decoupling.

Recommendation: rails ideal at their nominal voltages (no battery sag) in the first build; TRIG
OUT has no audio and no plugin jack: not emulated, written down in the README.

## 12. Panel

Facts: 300 x 146 x 55 mm, 1.2 kg (S1 p1). Measure `docs/panel.json` from a straight-on photo
with a stated scale (phase 5).

## 13. Reference

The 606 has no tone or decay knobs, so a clean one-shot is the voice at its only setting (level
and accent aside): several free sets of several units give the spread. Sets, whose they are and
their terms: `private/tr606/reference/real606/index.md`. Not references: the TR-06 Boutique and
Roland's software TR-606 (not original hardware; paid).

## 14. Constants (from S1)

| Constant | Value | Source |
|---|---|---|
| CPU clock | 2.2 µs a cycle (454,545 Hz) | p8 ADJUSTMENT, MAME |
| Interrupt clock | 1.8 ms | p8 ADJUSTMENT |
| Tempo clock at TP-3 | 8 ms at FAST, 65 ms at SLOW | p8 ADJUSTMENT |
| Noise at TP-4 | 130 mV rms | p8 ADJUSTMENT |
| Output level | 2 Vp-p (AC MIN), 6 Vp-p (AC MAX); volume max, mix knobs centre | p1 specifications |
| Output impedance | 1 kΩ | p1 |
| Trigger out | +14 V, 20 ms | p1 |
| Tempo range | 40-300 BPM | p1 |
| R226 | 680k (target), 330k before S/N 148400 | p8, p5 |
| IC10 | uPC4558C (target), NJM2904D before S/N 159500 | p8, p5 |

## 15. Open questions

1. How Q24/Q25 cut the open hat with the tempo clock, and the open hat's length against TEMPO
   (phase 4; recordings at known tempos would settle it).
2. Which voice and accent the 2/6 Vp-p output check means (all at once, or the loudest).
3. The six oscillators' frequencies: HD14584 thresholds at 5 V from the data sheet, checked
   against the spectral lines of the recordings.
4. Noise trim: TM3 (p5) or TM-4 (p8), 1 Vp-p or 130 mV rms; the same setting if the noise is
   near Gaussian (about 0.9 Vp-p for 130 mV rms).
5. The recorded units' serials are unknown: which side of the R226 change each set is (the
   cymbal's spectrum should show it).
6. The firmware's I/O details beyond S1 p2 (key codes, LED rows, mode encoder, scale, the
   pattern group LEDs Q413/Q414), from runs of the ROM.
7. MIDI mapping (notes, the accent as velocity) and CC numbers: from Roland's later gear where
   they exist.
