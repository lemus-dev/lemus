# Noise generator (noise.cir)

Circuit No. 3 of the power supply board (PCB No. 3, Moog 996-041931-001): the avalanche noise
source, its amplifier, the white, pink and red outputs, and the front panel's NOISE switch SW14
that picks one for the audio mixer and one for the MODULATION MIX. Sources:

| Key | What | Where (all under `private/docs/`) |
|---|---|---|
| **SM** | Service manual (Norlin, model 204D), Figure 9-8, "Circuit No. 3 - Board No. 3 Noise Generator" | `schematic/sm-fig9-08-power-supply-board3-schematic.png`; crops (fractions of the image, x0 y0 x1 y1): 0.03 0.48 0.30 0.93 (source, Q12, Q4), 0.26 0.48 0.45 0.93 (pinking network, Q3), 0.42 0.48 0.62 0.93 (red, Q6, pins), 0.50 0.60 0.58 0.80 at 2x (C22 at the scan fold) |
| **SM text** | §2.5 NOISE GENERATOR, Table 5-4 "Noise Level", §5.24, §5.27 | `service/minimoog-204d-service-manual-norlin-ocr.pdf` (text layer) |
| **PL** | Table 7-7, board 3 replacement parts | `service/fjp-parts-lists-150dpi/replacement-parts-708.gif`, `-709.gif` |
| **RAM** | R. A. Moog dwg 1431 "Random Signal Generator (for the Mini Syn.)", 11/3/70, board #3 connector 3 | `schematic/ram-09-board3-random-signal-generator-dwg1431.png`; crops 0.03 0.15 0.36 0.62, 0.30 0.25 0.62 0.62, 0.60 0.25 0.92 0.62, 0.22 0.63 0.62 0.80 (its switch) |
| **IC** | Figure 9-17, interconnecting wiring (SW14, R50, R24, R3) | `schematic/sm-fig9-17-interconnecting-wiring.png`, crop 0.075 0.17 0.17 0.36 at 2x |
| **FP** | Figure 9-16, front panel wiring (SW14's terminals and wire colours) | `schematic/sm-fig9-16-front-panel-assembly-wiring.png`, crop 0.36 0.30 0.56 0.62 |

Designators are board 3's (SM); "board 3 R24" (10 k, Q6's collector) and "panel R24" (24 k, the
modulation feed, `modmix.md`) are different parts, as are board 3 R23 (2.2 M) and panel R23.

## 1. How it works, as drawn

The generator runs between the +10 V rail (drawn as pin 1; see §6) and the **-10 V rail** (pins
17, 18): every part the drawing returns to "the bottom line" goes to -10 V, not ground. Only R59
(the red output's 100 k) goes to ground (pins 9, 10). The outputs are AC coupled.

- **Source.** R47 75k from +10 V and C25 10 µF to -10 V make a quiet bias node (SM text: "a
  noise-free bias supply"); R67 470k feeds Q15's emitter. Q15 (2N3392, "selected, burned in and
  retested for uniform noise clear of pops and clicks") has its base on -10 V and its collector
  open: its base-emitter junction is held in reverse breakdown, a few µA, and its avalanche is the
  noise ("white noise in the range of -60 dB").
- **Amplifier Q12.** C12 5.6 µF couples the emitter into Q12's base. Q12 (2N3392): collector on
  R17 100k from +10 V, R29 4.7M from collector to base (its only bias), C11 100 pF from collector
  to -10 V, emitter to -10 V through the NOISE LEVEL trimmer R26 (2.5k, drawn as a rheostat:
  wiper tied to its emitter end; no bypass capacitor). Its gain is set by R26: 51.8 dB at
  R26 = 0, 35.0 dB at mid-track, 29.6 dB at 2.5k (model, 1 kHz).
- **White, Q4.** Q4 (2N3392) follows Q12's collector: collector on R9 470 to +10 V, emitter on
  R19 3.3k to -10 V, C5 100 pF from its base to its emitter. Its emitter is the white noise:
  through C18 0.15 µF to **pin 5 WHITE**.
- **Pink.** From Q4's emitter, R16 10k into node `pk`, shunted to -10 V by C3 0.12 µF + R8 3.3k and
  by C2 0.033 µF + R13 220, the -3 dB/octave network; C1 2.5 µF couples it into **Q3** (2N3392:
  R1 120 emitter resistor, R3 3.3k collector load, bias from its collector through R6 560k and
  R7 560k with C4 2.5 µF from their junction to -10 V, so the feedback is DC only; gain about
  R3/R1). Q3's collector through C20 2.5 µF is **pin 6 PINK**.
- **Red.** From Q3's collector, R12 10k and C7 0.15 µF (to -10 V) low-pass it; C8 2.5 µF into
  **Q6** (2N3392: R15 3.9k unbypassed emitter resistor, R24 10k collector load, C22 0.15 µF from its
  collector to -10 V, the second low-pass pole; bias R28 2.2M + R23 2.2M from the collector with
  C10 0.1 µF at their junction). RAM calls it the "100 Hz lowpass filter". Q6's collector through
  C28 10 µF, with R59 100k to ground, is **pin 2 RED**.
- **SW14 NOISE** (front panel, DPDT rocker; IC, FP): the commons are terminals 5 and 2. Terminal 5
  (blue wire) goes to the mixer's NOISE pot R10 (25k lin, the audio path, `wiring.md`); terminal 2
  through **panel R24 24k** to board 3 pin 4, the noise end of MODULATION MIX (`modmix.md`). The
  throws: 6 white (pin 5, W/BRN), 4 pink through **R50 24k** (from pin 6), 3 pink (pin 6, W/BLUE),
  1 red (pin 2, BRN). In **WHITE** the switch joins 5-6 and 2-3: audio white, modulation pink. In
  **PINK** it joins 4-5 and 1-2: audio pink through R50, modulation red. (SM text: "selects white
  or pink noise for audio and pink or red noise for modulation".) R50 brings pink down to white's
  level: into the 25k pot it costs pink 5.8 dB, and the audio band levels of the two positions
  then differ by 0.7 dB (§4).

## 2. Parts

| Part | Value / type | Nets (netlist node names) |
|---|---|---|
| Q15 | 2N3392 selected (PL: "2N3392 Selected", its part number misprinted as the TIS93's) | B -10 V, E `e15`, C open. Netlist: VBR15 `vbr` + VNZ (the input) + RZ15 `rz15` from -10 V to `e15` |
| R47 | 75k | +10 V, `c25` |
| C25 | 10 µF electrolytic (+ at `c25`) | `c25`, -10 V |
| R67 | 470k | `c25`, `e15` |
| C12 | 5.6 µF (PL: polyester, ±10 %, 50 V; drawn polarised, + at `e15`) | `e15`, `q12b` |
| Q12 | 2N3392 | C `q12c`, B `q12b`, E `q12e` |
| R29 | 4.7M (PL ±10 %) | `q12b`, `q12c` |
| R17 | 100k | +10 V, `q12c` |
| C11 | 100 pF ceramic | `q12c`, -10 V |
| R26 | 2.5k trimmer NOISE LEVEL, as a rheostat | `q12e`, -10 V; `.param r26` |
| R9 | 470 | +10 V, `q4c` |
| Q4 | 2N3392 | C `q4c`, B `q12c`, E `wh` |
| C5 | 100 pF ceramic | `q12c`, `wh` |
| R19 | 3.3k | `wh`, -10 V |
| C18 | 0.15 µF polyester | `wh`, `p5` (pin 5 WHITE) |
| R16 | 10k | `wh`, `pk` |
| C3, R8 | 0.12 µF; 3.3k | `pk` - `c3b` - -10 V |
| C2, R13 | 0.033 µF; 220 | `pk` - `c2b` - -10 V |
| C1 | 2.5 µF electrolytic (PL 2.2 µF), + at `pk` | `pk`, `q3b` |
| R7, C4, R6 | 560k; 2.5 µF (PL 2.2), + at `c4`; 560k | `q3b` - `c4` - `q3c`; C4 `c4` to -10 V |
| Q3 | 2N3392 | C `q3c`, B `q3b`, E `q3e` |
| R1 | 120 | `q3e`, -10 V |
| R3 | 3.3k | +10 V, `q3c` |
| C20 | 2.5 µF (PL 2.2), + at `q3c` | `q3c`, `p6` (pin 6 PINK) |
| R12, C7 | 10k; 0.15 µF | `q3c` - `rd`; C7 `rd` to -10 V |
| C8 | 2.5 µF (PL 2.2), + at `rd` | `rd`, `q6b` |
| R28, C10, R23 | 2.2M; 0.1 µF; 2.2M (PL ±10 %) | `q6b` - `c10` - `q6c`; C10 `c10` to -10 V |
| R24 | 10k | +10 V, `q6c` |
| C22 | 0.15 µF | `q6c`, -10 V |
| Q6 | 2N3392 | C `q6c`, B `q6b`, E `q6e` |
| R15 | 3.9k | `q6e`, -10 V |
| C28 | 10 µF, + at `q6c` | `q6c`, `p2` (pin 2 RED) |
| R59 | 100k | `p2`, ground |
| panel R50 | 24k | `p6`, `sw4` (SW14 terminal 4) |
| panel SW14 | DPDT: S14A 5-6, S14B 4-5, S14C 2-3, S14D 1-2 | `sw5` audio common, `sw2` modulation common |

The netlist's loads (not board 3 parts), controls in megohms that `board.cpp` sets from the panel:
- `aload`, on the audio common: the mixer's NOISE pot R10 (25k linear, lug 1 grounded) with its
  wiper's R48 11k into the mixer bus (an AC ground: Q29's base on R54 470) or, switched off, to
  ground: (1 - k) 25k + (k 25k || 11k) at NOISE VOLUME k. That is 25k at 0, 18.4k at 5 and 7.9k at
  10.
- `mload`, on the modulation common: panel R24 24k plus what board 3 pin 4 shows. That is
  MODULATION MIX's noise end (mix x 25k to its grounded wiper) in parallel with R62 43k into the mix
  amplifier's virtual ground: 24k at OSC. 3, 39.8k at NOISE. `modmix.cir` runs that side itself.

Until 2026-10-26 both loads were fixed, at 25k and 39.8k. That put white's high-pass (C18 into the
load) at 41 Hz at every NOISE setting, where 10 puts it at 134 Hz. It also put pink (through R50
24k) 1.6 dB above white at full NOISE, where the real loading puts it 4.5 dB below.

Against real units (octave bands re the 1-2 kHz band, 31 Hz to 16 kHz; the recordings in
private/minimoog/recordings, measured 2026-10-26):

| | 31 | 62 | 125 | 250 | 500 | 2k | 4k | 8k |
|---|---|---|---|---|---|---|---|---|
| model, white, NOISE 10 | -9.5 | -4.5 | -1.8 | -0.3 | +0.1 | -0.1 | -0.6 | -3.0 |
| Freesound 101199 / 717301 (white, settings unknown) | -9.1 / -7.4 | -4.4 / -4.1 | -1.4 / -1.5 | -0.3 / +0.3 | 0.0 / +0.4 | -0.4 / -0.5 | -2.2 / -1.3 | (MP3) |
| model, white, NOISE 5 | -4.1 | -1.1 | -0.4 | +0.2 | +0.2 | -0.1 | -0.7 | -3.0 |
| SN 5055 (Doty), white | -4.7 | -1.3 | -0.2 | +0.5 | +0.2 | -0.3 | -0.9 | -3.6 |
| model, pink (any NOISE) | +13.5 | +12.1 | +8.2 | +4.7 | +2.2 | -3.1 | -8.0 | -15.1 |
| SN 5055, pink | +13.4 | +11.9 | +8.1 | +4.6 | +2.0 | -3.3 | -8.2 | -15.3 |

SN 5055's white and pink, a second apart at one setting, have the same level (-19.4 and -19.3
dBFS). The model gives that at NOISE 5 (white -41.0, pink -40.6 dBFS), the setting its white
spectrum points to as well; at NOISE 10, pink is 4.5 dB below white. SM 5.27 asks for the NOISE
LEVEL trim "so that both white and pink fall within specification" (-5 +- 3 dB at full NOISE):
recalibrated to white -2.8, pink -7.3.

## 3. Reading notes

- **The bottom rail is -10 V.** The noise section's bottom line ends at pins 17, 18 "-10V" (crop
  0.42 0.48 0.62 0.93, lower right); the grounded pins (9, 10 GND) carry only R59. RAM agrees (its
  bottom line is "-10V", R919 100K to ground). So Q15's base, R26, C11, R19 and every filter
  capacitor return to -10 V.
- **Q15** is drawn with its emitter (arrow) up, to R67 and C12, its base on the -10 V line and its
  collector lead ending under "NOISE SOURCE", unconnected; RAM the same.
- **R29 / C11 / C5.** Q12's base is the C12/R29 node; R29's far end and C11's top are on Q12's
  collector node, and C11's other plate on -10 V (not ground); C5 joins Q4's base and emitter.
- **C18 to pin 5.** The vertical from Q4's emitter through C5, the junction with R16 and C18 crosses
  the -10 V line without a dot and ends at pin 5: C18 is the white output's coupling capacitor.
  Likewise C20 (pin 6).
- **C22.** At the scan fold (x 0.55) a dot on Q6's collector line 1 mm below C28's junction takes
  C22 0.15 µF to the -10 V rail (2x crop): C22 is on the collector, the red filter's second pole.
- **Pin 1 "+10V".** The noise section labels its +10 V pin "1", but pin 1 is the MODULATION MIX's
  output on the same drawing and in Figure 9-17 (`modmix.md`); the regulator section has +10 V on
  pins 11, 12. Read as the board's +10 V rail; "1" is a drafting slip (or RAM's "connector 3" pin
  numbering, whose legend reads [1] +10, [2] GRND, [3] -10).
- **SW14** is drawn three ways that agree: IC as a 2x3 slide-switch symbol (rows 4 5 6 / 1 2 3,
  bars across 5-6 and 2-3), FP as the rocker's 3x2 terminal block with wire colours (CO3-2 BRN to
  1, CO3-6 W/BLUE to 3, CO3-5 W/BRN to 6, R50 from 3 to 4, 5 to R10 blue), RAM as a DPDT with
  "TO R3/3 MOD. MIX PAN POT" on the left common and "TO R10/3 AUDIO NOISE VOL. POT" on the right.
- Every other value is legible on the SM at the crops' scale.

## 4. Measurements (the netlist; ours vs ngspice 47)

`circuitrun` against `compare_circuit.py`, 96 kHz, `noise` stepped by 10 µV at 0.1 s (2 s run); the
responses are the step responses' derivatives' spectra (tapered), so they are |output / noise
input|. R26 = 1 Ω (§5). Agreement over the 2 s from 0.2 ms after the step: white 0.004 %, pink
0.008 %, red 0.008 % RMS of each output's range (largest 0.13 / 0.23 / 0.07 %). The single sample
at the step itself differs (ngspice ramps the input over 0.1 µs; the solver steps it).

DC operating point (2N3392 at the provisional BF 220), ours / ngspice: Q12 collector -5.9247 /
-5.9246 V, Q4 emitter -6.5769 / -6.5769, Q3 collector +2.1715 / +2.1715, Q6 collector +4.1085 /
+4.1085, Q15 emitter -2.9762 (VBR15 7 V). RAM marks 0 V on Q902's collector, -0.7 V on Q903's
emitter, +3.8 V on Q904's and Q905's collectors, "all D.C. voltages ±3 V". Q12's collector sits low
because the SM's R29 is 4.7M where RAM has 13.6M (§7): with 13.6M the model gives -2.24 V. Q3's
collector follows the transistors' β (+3.73 V at BF 150, +0.85 V at BF 300).

|H| in dB, NOISE in WHITE (`noisesel` 0: pin 5 loaded by the 25k NOISE pot, pin 6 by the
modulation path, pin 2 by R59 only), ours / ngspice:

| f (Hz) | white (pin 5) | pink (pin 6) | red (pin 2) |
|---|---|---|---|
| 10 | 38.89 / 38.89 | 75.86 / 75.86 | 82.93 / 82.93 |
| 20 | 44.49 / 44.48 | 76.12 / 76.12 | 82.91 / 82.91 |
| 50 | 49.57 / 49.57 | 75.17 / 75.17 | 80.63 / 80.64 |
| 100 | 51.15 / 51.15 | 72.80 / 72.80 | 74.77 / 74.77 |
| 200 | 51.62 / 51.62 | 69.03 / 69.03 | 63.68 / 63.68 |
| 500 | 51.75 / 51.75 | 64.55 / 64.56 | 45.23 / 45.23 |
| 1000 | 51.76 / 51.76 | 62.52 / 62.53 | 31.48 / 31.48 |
| 2000 | 51.73 / 51.73 | 60.25 / 60.27 | 17.22 / 17.24 |
| 5000 | 51.54 / 51.59 | 54.77 / 54.88 | -4.29 / -4.21 |
| 10000 | 50.95 / 51.15 | 49.11 / 49.56 | -22.46 / -22.07 |
| 20000 | 48.68 / 49.80 | 42.34 / 44.27 | -43.02 / -41.11 |

Above 5 kHz the solver's trapezoidal rule at 96 kHz warps the high corners (C11/C5 near 20 kHz):
1.1 dB at 20 kHz on white. NOISE in PINK (`noisesel` 1), the audio common (pink through R50 into
the 25k pot) and the modulation common (red into 39.8k), ours / ngspice: 1 kHz 56.88 / 56.88 and
31.65 / 31.65 dB; 10 kHz 43.47 / 43.90 and -22.26 / -21.86.

Shapes (ours):

| Output | Corners | Slope |
|---|---|---|
| White, pin 5 into the NOISE pot | high-pass -3 dB at 40.6 Hz (C18 into the 25k pot; 3 Hz unloaded); low-pass -3 dB at 19.7 kHz (C11, C5) | flat ±0.05 dB 200 Hz-2 kHz |
| Pink, pin 6 | rises to a peak at 18 Hz (the coupling capacitors below) | -2.4 dB/octave 300 Hz-3 kHz, -5.0 dB/octave 2-10 kHz; re white: +21.6 dB at 100 Hz, +10.8 dB at 1 kHz, -1.8 dB at 10 kHz |
| Red, pin 2 | peak at 14 Hz, -3 dB at 56 Hz | -14 dB/octave 300 Hz-3 kHz (pink's slope plus two poles near 100 Hz: R12/C7 with Q3's 3.3k, and R24/C22), -17 dB/octave 2-10 kHz; -20 dB re white at 1 kHz |

Band levels (RMS gain over 20 Hz-20 kHz for a flat input): white 50.8 dB, pink 57.1, red 56.6
(WHITE position); PINK position: audio (pink through R50) 51.5, modulation (red) 55.3.

## 5. Trimmer

**R26 NOISE LEVEL** (2.5k, PL 925-040279-005). SM Table 5-4: "Noise level is factory-set to yield
-5dB maximum in the white position. If the level becomes low it may be increased by
counterclockwise rotation of the Noise Level trimpot"; §5.27: "Noise level should be -5 ± 3dB",
checked at the main output with the mixer's noise switch on. RAM marks -4 dBm at pins 5, 6 and 2.

Q12's gain falls as R26 grows, from 51.8 dB (R26 0) to 29.6 dB (2.5k). With the SM's source at
"-60 dB" (0.775 mV RMS over the audio band) the white output is -9.2 dBu at R26 = 0, below RAM's
-4 dBm and the SM's -5 dB at every position: a typical source leaves the trimmer at its
counterclockwise end (SM: increase by counterclockwise rotation; forum owners report the same
sense). The netlist puts it there: `.param r26=1`. A louder source (a "selected" transistor
varies) would put it further clockwise; the source's level is the input's scale, so for another
setting change both: at mid-track (1.25k) white is -5 dBu for a 9 mV RMS input.

## 6. Board pins

| Pin | Signal |
|---|---|
| 5 | WHITE (C18) to SW14 terminal 6 |
| 6 | PINK (C20) to SW14 terminal 3 and R50 |
| 2 | RED (C28, R59) to SW14 terminal 1 |
| "1" | +10 V as this section labels it (§3) |
| 17, 18 | -10 V |
| 9, 10 | ground (R59 only) |

## 7. SM against RAM (dwg 1431, 1970)

| Part (SM / RAM) | SM | RAM |
|---|---|---|
| R67 / R920 + R921 | 470k | 75k + 240k in series (315k) |
| C12 / C901 | 5.6 µF | 2.5 µF |
| R29 / R901 + R902 | 4.7M, nothing at the middle; C11 100 pF collector to -10 V | 6.8M + 6.8M with C902 0.1 µF from their junction to -10 V (DC feedback only), no C11 |
| R13 / R909 | 220 | 240 |
| C2 / C905 | 0.033 µF | ".035" |
| Output levels | - | -4 dBm at pins 5, 6, 2 |

Everything else matches value for value (RAM's Q901-Q905 and R903-R919 map one to one: R922 the
2.5k OUTPUT LEVEL rheostat, C903 the 100 pF base-emitter capacitor, C910 0.15 µF on Q905's
collector, C913 10 µF and R919 100k on the red output). RAM's AC feedback around Q902 is removed
by C902; the SM's R29 4.7M feeds the collector's signal back to the base (a shunt-feedback stage
whose input impedance is about R29 / gain, 10 kΩ), with C11 limiting its bandwidth to 20 kHz.

**Parts list (Table 7-7) against the SM drawing**: C1, C4, C8, C19, C20 2.2 µF (drawn 2.5); C25,
C28 10 µF; C12 5.6 µF polyester; C2 0.033, C3 0.12, C7/C18/C22 0.15, C10 0.1 µF polyester; R23, R28
2.2M ±10 %; R29 4.7M ±10 %; the other values agree. The netlist keeps the drawn 2.5 µF (all of
them are coupling or bias capacitors, corners below 5 Hz).

## 8. The netlist

**Interface.** Input `noise` (V): the junction's open-circuit noise voltage, a white sequence of
the level the SM gives (0.775 mV RMS) or whatever the level calibration sets (§5). Control
`noisesel` (0 WHITE, 1 PINK). Outputs `white`, `pink`, `red` (pins 5, 6, 2), `audio` and `mod`
(SW14's commons), and probes `q12c`, `q4e`, `q3c`, `q6c`, `e15`. Params `vbr`, `rz15` (Q15,
provisional), `r26` (the trimmer), `rl10`, `rlmod` (the loads).

**Q15** has no model of avalanche: a 7 V source (2N3392's BV_EBO is 5 V minimum; 7 V a typical
small-signal NPN's) plus the input, behind 1k. The DC value only sets C12's charge; the 1k
(the junction's dynamic resistance at a few µA, unknown) works against Q12's input (R29 over the
stage's gain, about 10 kΩ) and changes the gain by about 1 dB. Avalanche noise is not white at low
frequencies (popcorn, 1/f), which the SM's "selected" refers to; the input carries whatever
spectrum is wanted.

The block is linear at the levels it runs at (for the SM's 0.775 mV source Q12's collector
swings 0.3 V RMS, Q3's and Q6's about 0.5 V RMS); the solver stays in its linear mode (no Newton
iterations per sample).

## 9. Open questions

- Q15's breakdown voltage, dynamic resistance, noise level and spectrum: no data; a recording of a
  real unit's white output would fix the level and the low-frequency content.
- The NOISE LEVEL position on real units (§5).
- The pink network gives -2.4 dB/octave, not -3, with the 2N3392 at BF 220 (Q3's input loads it).
