# Matrix-1000: circuit

Read from Kiwitechnics' redraw (vector, legible) and checked against Oberheim's factory sheets
(scans 1005 px wide: topology and the values that are legible). Designators are voice 1's (U1xx);
voices 2-6 repeat it (U2xx-U6xx on the factory sheets). Sheet names are the redraw's.

## Voice (sheet "Oberheim Matrix 1000 Voice 1")

| Part | Value | Where | Notes |
|---|---|---|---|
| U101 | CEM3396 | the voice | +12 V (pin 24), -12 V (pin 12) |
| C105 | 3.3 nF | CT A (pin 4) | osc A's timing capacitor |
| C106 | 3.3 nF | CT B (pin 8) | osc B's |
| R105, R106 | 36k, 510k | RT A (pin 3) | R106 to ground; R105 shorted to ground by Q102 when RA1 is high: 33.6k or 510k |
| R111, R112 | 36k, 510k | RT B (pin 9) | the same with Q104 and RB1 |
| R104, R110 | 10k | Q102, Q104 bases from RA1, RB1 | |
| C101, R101 | 470 pF, 3.3k | CLKA1 into U104:D (74HC32) | the rising edge's pulse: under the HC threshold after 1.55 us x ln 2 = 1.07 us |
| R102, Q101 | 4.7k, 2SC2785 | U104:D into the base; collector on CT A | discharges and holds C105 while the pulse lasts |
| C104, R108 | 1 nF, 10k | CLKB1 | the rising edge into Q103 through R109 |
| R109, Q103 | 3.3k, 2SC2785 | collector on CT B, emitter on NOISE | Q103 on while the base node is over about 0.65 V: about 7.5 us (1 nF into 10k // 3.3k) |
| R124 | 3.3k | ND1 into Q103's base | ND1 high holds Q103 on: CT B follows NOISE |
| U104:A | 74HC32 | SYNC1 OR node -> GATEA1 | node: R107 10k to +5 V, C103 470 pF from CLKB1 |
| U104:B, C102, R103 | 74HC32, 470 pF, 3.3k | SYNC2 OR node, differentiated into U104:D | osc A's ramp reset 3.3 us after CLKB1 falls |
| R107, C103 | 10k, 470 pF | the sync node | low for 4.7 us x ln 2 = 3.26 us after CLKB1 falls |
| U103 | 4051 | ANG to the eight hold capacitors | INH = SH1* |
| U102 | 4051 | ANG to the eight smoothed nodes | INH = SH1* OR FAST* (U104:C) |
| C114/C116/.../C128 | 33 nF | hold capacitors, channels 0-7 | |
| R115-R122 | 1M | hold -> smoothed node | |
| C115/.../C129 | 6.8 nF | smoothed nodes | factory C415 ".0068"; the redraw reads .0058 (not a standard value) |
| R114, C108 | 1M, 1 nF | channel 4 -> LINEAR GAIN (pin 22) | |
| R113, C107 | 1M, 1 nF | channel 2 -> LOG GAIN (pin 1) | |
| R123, C109 | 10k, 4.7 uF | GAIN SET (pin 21) | C109's negative end grounded (DS p. 10) |
| C110-C112 | 33 nF | FCAP1-3 (pins 16-18) | |
| C113 | 470 pF | FCAP4 (pin 19) | the fourth cell runs at 70x (DS p. 2) |

Pins from the S&H: WAVE SHAPE A (2) channel 0, FILTER FREQ (20) channel 1, LOG GAIN (1) channel 2,
PW A (5) channel 3, LINEAR GAIN (22) channel 4, PW B (7) channel 5, MOD AMOUNT (11) channel 6,
WAVE SHAPE B (10) channel 7, RESONANCE (15) RES1, BALANCE (14) BAL1, WAVE SELECT (6) WAVE.

## DCO timers (sheet "CPU RAM ROM DECODE")

U813 (T1*), U812 (T2*): CLK0-2 = E, GATE0-2 = GATEA1-6, OUT0-2 = CLKA1-6. U811 (T3*), U810 (T4*):
CLK = E, GATE high, OUT = CLKB1-6. U808: CLK0 = TUNE PULSE, GATE0 high; CLK1 = E, GATE1 = TUNE
PULSE; CLK2 = E, GATE2 high, OUT2 = IRQ*.

## DAC and ranges (sheet "M1000 A/D MUX, OUTPUT, NOISE GEN")

| Part | Value | Notes |
|---|---|---|
| U711 | uPC6012C | 12-bit current DAC (AM6012 class, I_FS = 4 I_REF) |
| U706:B, R719, R720 | TL072, 14k, 10k | VREF = 12 x 10/24 = 5.0 V (GREF) |
| R726, R728 | 10k, 10k | VREF+ from VREF (I_REF 0.5 mA), VREF- to ground |
| U707, R732, C733, R744 | TL071, 2.49k (the redraw's 2k4 is a misread: board photos, Kiwi-1000 manual v140 p. 38; R738 1.24k = 2.49k parallel 2.49k), 33 pF, 2.49k | the DAC's current against R732; R744 from VREF the offset; RV701 (100k, offset null) the service DAC zero |
| R730 | 1.2k | IOut+ to GREF, U707's + input |
| U706:A, R722, R723, C700 | TL072, 10k, 11.8k, 50 pF | inverting: ANG |
| U710 | 4053 | X: R725 182k from VREF (RANGE1); Y: R724 20k from VREF (RANGE2), else R725' 133k from ANG (feedback) |
| D702 | diode | ANG to +5 V |
| U712, U713, U709 | 74HC374, 74HC174, 74HC374 | the DAC's data and address latches (firmware.md) |
| U715 | 74HC138 | SH1*-SH8*; E2* from U713 Q1 (the second byte's D2), R741 4.7k pull-up |
| U701, U702 | 4051 | the global cells: 33 nF, 1M, 0.0056/0.0068 uF (redraw/factory) |

Ranges, with the offset trimmed (code c of 4096): 00: 5.203 c/4096 V; 01: 5.203 c/4096 - 0.298; 10:
5.664 c/4096 - 2.95; 11: 5.664 c/4096 - 3.27.

## WAVE network (sheet "M1000 A/D MUX...")

U705 Q4 through R715 82k and Q5 through R717 43k into Q701's base (2SC2785, collector +5 V); emitter
through R746 5.1k to WAVE, R701 33k to -5 V. Levels: -1.25 V (both off), +0.24 (Q4), +1.58 (Q5),
+3.07 (both): both sloped waves, B only, none, A only (DS table thresholds -0.30, +1.3, +2.6 V).

## Noise, output, tune comparator

| Part | Value | Notes |
|---|---|---|
| Q703, R745 | 150k from +12 V | reverse-biased junction |
| U714, R738, R739, C742, R737, C739 | LM301, 4.7M, 100k, 0.1 uF, 4.7M, 0.01 uF | the amplifier |
| D704, C737, R735 | diode, 0.01 uF, 1k | |
| Q702, R733 | 2SC2785, 22k from ND1 | |
| U716, R734 | TL081, 4.7k | NOISE |
| U3 | 4053 | MUTE: the voices to U2:A (play) or to the tune path |
| U2:A, R4, C6 | TL072, 10k, 470 pF | the summer (pole 34 kHz) |
| VR1, U1 | 10k, TL081 | Volume, buffer |
| C4, R1, FL1, C829, C1 | 4.7 uF, 100R, 20 mH, 1 nF, 1 nF | to the jack |
| U2:B, R2, C5 | TL072, 100k, 470 pF | the tune amplifier (muted path) |
| C7, R6, R7, C6' | 33 nF, 10k, 220k, 1 nF | into U4 |
| U4, R8 | LM311, 4.7k | TUNE PULSE; D999 to MUTE "not in early models" |

## Drawing errors

- Redraw U820: outputs labelled 1C00, 1C08...; the decode is A7-A9 (1C00, 1C80, 1D00...): firmware.md.
- Redraw S&H smoothing capacitors .0058 (voices) / .0056 (global); factory .0068 on the voice sheets.
- Redraw U706:A drawn with + and - as a comparator would be; it is inverting (the range network only
  works so).
