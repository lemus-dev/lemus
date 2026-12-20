# The audio path: DAC to jacks, and the metronome

SM = service manual (`docs/sources.md`), pages as printed, the 300 dpi render's file page in
brackets: p5 [p-06] the CPU board's schematic with its timing diagram (TP1-TP9, CH, TP100, TP101),
p6 [p-07] its layout and connector pin names, p7 [p-08] SY-100, p9 [p-09] PA-100, p2 [p-03] the
specifications (no output levels printed), p15 [p-16] troubleshooting. Values are read by eye from
the scans; a value that can't be read is marked so. The model is `core/analog.h/.cpp` and
`core/metronome.h/.cpp`; `tools/spice/suite.py` checks it against ngspice, `tools/service/check.py`
runs the service checks.

## 1. DAC and I-V converter (SM p5)

U40 DAC312, IREF = 15 V / R54 15K = 1 mA, full scale 3.999 mA. U45 (TL072): R52 3.9K from TP100
to the summing node, R46 220 ohm between U45's output and TP100, C78 47 pF. TP100 = I x 3.9K,
0 to 15.6 V; silence (code 0) sits at mid-scale, 7.8 V (`kDacVolts`). Codes are the ROM's samples
inverted (`docs/pcm.md`).

U45's own output is I x 4.12K, so it reaches its swing before TP100 reaches full scale. The swing
is a guess: 13 V (`kIvSwing`; a TL072 on +/-15 V). Past it, from code -1184 down, TP100 =
13 V - I x 220 (12.31 V at -1184, 12.12 V at -2048). Not modelled: the DAC's settling and C78
(47 pF x 3.9K = 0.18 us, inside a slot).

## 2. The hold capacitors (SM p5)

Two 4051s (U38, U39), switched by the AGU/DGU, give the I-V output in turn to ten 100 pF hold
capacitors with TL072 followers (U37, U41-U44), each through 100 ohm to its test point
(TP101-TP110) and J10. The timing diagram: a 32 us frame of ten 3.2 us slots, CH = R, 1-8, L.

Model: each output is a staircase that steps at its own slot's instant: R at 0, OUTPUT n at
n x 3.2 us, L at 28.8 us of the frame (`frame()`). The filters run at 4 x 31.25 kHz (8 us steps)
and are discretised exactly for a held input with the step landing on a 1.6 us grid inside the
step. The hold settles in about 22 ns (220 ohm x 100 pF): taken as instant. Not modelled: crosstalk
in the switch's INH window, charge injection, droop.

## 3. INDIVIDUAL 1-8 (PA-100, SM p9)

For each (IND 1 drawn): R17 3.3K, C2 5,600 pF ("562") to U1's output, R18 3.3K, C6 2,700 pF
("272") to ground, U1 (TL072) follower: a unity-gain Sallen-Key low-pass, f0 12.4 kHz, Q 0.72.
Then C1 10 uF, R2 47K to ground, R1 560 ohm, F1 2,200 pF ("222", an EMI filter; the reading is
uncertain) to ground, the jack. Taken unloaded. Response: -0.08 dB at 5 kHz, -1.49 at 10k, -5.03
at 15k, -9.09 at 20k; C1/R2 couple at 0.34 Hz.

## 4. The stereo mix (PA-100, SM p9)

Per side (L: R36, R37, C35, C37, U5A, C34, R43, R44, C44, R50, U6A, R48, R49, C41; R: R41, R38,
C38, C36, U5B, C40, R42, R45, C45, R52, U6B, R53, R51, C43):

- the same Sallen-Key as the individuals (3.3K, 3.3K, 5,600 pF, 2,700 pF, U5 TL072);
- C34 10 uF, R43 10K to the junction; R44 22K from SG (the metronome) to the same junction;
- STEREO VOLUME (VR1, dual 50KB: the value from the R-50 service manual's parts list; linear) from
  the junction to ground, its wiper through C44 1 uF with R50 22K to ground (7.2 Hz);
- U6 (uPC4556) non-inverting: R48 22K to ground, R49 220K with C41 across it: gain 11, falling to 1
  above its corner. C41 is drawn 100 pF ("101", 7.2 kHz); the model has 22 pF (33 kHz), because real
  units do (section 8). Clipped at +/-14 V (`kRail`, the uPC4556's typical swing on
  +/-15 V);
- C48 10 uF, R47 47K to ground, R33/R35 10K/10K to the jack (halving it); R34 1K to L/MONO, R39
  to R: with no plug in R its normally closed contact ties the two, and L/MONO carries
  (L + R) / 2 (`setRightPlugged`);
- PHONES: R46/R54 220 ohm from the 47K nodes: twice the jacks' level, unloaded
  (`kPhonesPerJack`).

The volume pot is modelled with its loading: the junction is the pot (50K) and R44 in parallel
under R43, so the level at full volume is about half what gain 11 alone would give. L jack / held
voltage at 1 kHz: 2.76 (+8.8 dB) at full volume and METRONOME VOLUME at half, 1.006 (+0.1 dB) at
half volume, 0.677 (-3.4 dB) at a quarter. C48 is a separate trapezoid step after U6's clip
(tau = 10 uF x (47K || 20K)).

L and R share SG through R44/R45, so they cross through its source impedance: -23.8 dB at
METRONOME VOLUME half, -98 dB at zero, -16.1 dB with a plug in METRONOME (SG then floats and the
two junctions meet through 44K). That follows from the drawing; no recording has checked it.

## 5. The metronome (SY-100, SM p7)

MET.1 and MET.2 (J7 pins 1, 2; U23 bits 4 and 5, section 6) each go to the B input of one half
of U5 (HC123; pins 10 and 2): MET.1 with R35 100K and C9 0.1 uF, MET.2 with R28 100K and C8
0.1 uF, tW = 0.45 x R x C = 4.5 ms (TI CD74HC123 data sheet's K for these values); retriggerable,
on the rising edge. The A inputs (pins 9, 1) are drawn unconnected: taken as low. Each one-shot gates an HC00 (U6) relaxation oscillator: gate A's
output P (pin 11) through R30 560 ohm to T, gate A's input (pin 13); T through R29 220 ohm to M;
C10 82 nF from M to Q, gate B's output (pin 8); gate B's input from P through R33 220 ohm. The
second: R31 560, R32 220, C11 0.1 uF, R34 220. D1/D2 (1SS133) with R36/R37 22K (and R38, drawn a
second time as "R34 22K") move gate B's input by under 40 mV: not modelled.

Model (`Metronome`, an event solver): the gates switch at 2.5 V, their inputs clamp at -0.6 V and
VCC + 0.6 V through R29. MET.1: C10 82 nF, 12,470 Hz (first half cycle 64.1 us through the
clamp, then 40.1 us); MET.2: C11 0.1 uF, 10,225 Hz (78.2 us, then 48.9 us). A burst ends when its
one-shot does (Q held low). On the bar's first beat both lines fire: the accent is both tones.

Output: C12/C13 3,900 pF + R40/R41 10K from the two oscillators to S, R42 10K to ground,
METRONOME VOLUME (J2; its value isn't printed: 50K linear assumed), L16, the METRONOME jack
(JK7). Its normally closed contact goes to SG (J1), into the mix through R44/R45. The two equal
branches are merged (the gates' mean through 7,800 pF and 5K). The gates' edges reach the network
as exact step responses at their times, through a 4-pole Butterworth at 32 kHz that is not in the
circuit (the band-limit for the 125 kHz model rate). METRONOME jack at half volume: 0.78 V peak;
the mix then gets 0.62 V peak at full STEREO VOLUME.

The physics behind 12.5/10.2 kHz is an assumption: R30 is negative feedback round gate A, and a
soft (unbuffered) gate would sit at its threshold and run at about 5-7 kHz (ngspice with
tanh gain 40: 4.6 kHz). TI lists the SN74HC00 as buffered (high gain), which snaps at the first
crossing; the model and the suite take that.

## 6. U23 (HC374 at 4300h), traced on SM p5

| Bit | U23 pin | Goes to | Firmware (r100seq --latch, 120 BPM, REC) |
|---|---|---|---|
| 0 | 2 | R12 10K to Q1 (2SC536F; R17 220, R16 10K pull-up), most likely J7-10 TR.OUT to the SY-100's TAPE OUT (C14, R43, R44, C15, JK2) | toggles with bits 1-2 at 24 per beat while running |
| 1 | 16 | J8-3 D.OUT: DIN sync clock | toggles with 0-2 while running; alone (about 10.9 ms) while stopped |
| 2 | 19 | C36 0.22 uF, R20 1K, R22 100K / C41 100 pF (CPU board), most likely J7-4 CL.OUT to the SY-100's CLOCK OUT (JK3) | toggles with 0-1 while running |
| 3 | 15 | J8-4 S.OUT: DIN sync start/stop | high while running |
| 4 | 9 | J7-1 MET.1: the accent click (12.5 kHz) | with bit 5 on each bar's first beat, 10-17 ms |
| 5 | 6 | J7-2 MET.2: the beat click (10.2 kHz) | each beat, 14-17 ms |
| 6 | 5 | J7-3 TRIG: TRIG OUT (JK6) | a 4-tick pulse (from the firmware; not in this run) |
| 7 | 12 | U32 (HC04, pin 3 in, pin 4 out) to J6-14 TEMPO: the TEMPO LED on SP-100, lit while the bit is 1 | about 62 ms from 2.3 ms before each bar's first beat |

J8-5 CS.OUT (CONT OUT) comes from U25 pin 11, not U23. The traces to TR.OUT and CL.OUT run under
other lines and are marked "most likely"; the rest are certain.

Analog takes the metronome as `frame(..., met = (latch >> 4) & 3, metro)`: bit 0 of `met` is
MET.1, bit 1 MET.2; a rising edge fires the one-shot.

## 7. Modelled, guessed, left out

Modelled from the drawing: every part named in sections 1-5 except as listed below; the loading of
STEREO VOLUME and METRONOME VOLUME; the mono normal; the METRONOME jack's switch.

Guessed: the pots' values and laws (STEREO 50KB from the R-50 manual, METRONOME 50K linear); U45's
swing (13 V); U6's rails (+/-14 V); the gates as ideal buffered switches (section 5); F1 "222".

Left out: the ferrites (B1, B2) and L16; D1/D2 and their 22K; the jacks' loads (taken open); the
I-V converter's settling and the switches' INH-window crosstalk; the power-on thump (the coupling
capacitors start at rest); U6 as anything but ideal (C41 takes its noise gain toward 1 above
33 kHz; whether the uPC4556 is stable there isn't checked); TAPE OUT, CLOCK OUT, TRIG OUT and the DIN outputs' levels.

Settling: `steady(eps)` holds the held voltages to eps and every other state to eps x 100. What
is left once a sound ends is the coupling capacitors' charge (22 ms to 0.6 s) and what it drives;
for eps 1e-7 a reset drops at most 1e-5 V of it (-120 dBFS at 10 V full scale), where at eps
itself a full-level hit's tail runs about 4.5 s.

## 8. What the recordings say about it

**C41 is not the 100 pF drawn.** With it the stereo outputs come out 4-5 dB too dull at 8-15 kHz.
Each clean hit of a recording against the model's own render of it, power over 5-15 kHz re
1.5-4 kHz, the OUTPUT path as the yardstick (it has no U6):

| Unit | Hits | Best C41 | rms error there | at 100 pF |
|---|---|---|---|---|
| jbr9KAT-Lik, the PAN sweep (so the stereo jacks for certain) | 28 | 33 pF | 0.16 dB | 3.4 dB |
| va3-FGkqRgs, stock kit | 265 | 26 pF | 0.14 dB | 3.7 dB |
| GmokQA0A7cE, electronic kit | 176 | 21 pF | 0.08 dB | 3.9 dB |

22 pF is the standard value there (the last is the cleanest recording; cables and cameras only take
highs away, so the others read high). R48/R49 a tenth of the drawn values with a larger C41 would
look the same. The manual's board layout prints no values, and the R-50's stage is another design
(33K, 390 pF, gain 2.5). An earlier reading here, that the corners were right and the recordings
less bright than an OUTPUT, compared long-term spectra of passages with other sounds in them.

**The rest of the path is confirmed** by a set of clean single hits of the stock kit (Ice Station
Studio's free samples, 44.1 kHz, uncompressed, output not stated): after the editor's fades, a 40 Hz
low cut and a 150 ppm clock difference, what is left over is 0.04-0.5 % of the energy for 14 of the
24 sounds (CHINA 0.06 %, TIMBALE 0.05 %, CLAVES 0.04 %), 0.8-2 % for most others, where their file
clips (the bass drums, SD1, TOM MID; BD3, recorded at TUNE -2, 6 %). The bands follow the model to
19 kHz within 1 dB, so the extra energy over the YouTube clips above 17 kHz is their coding.

L + R folded to mono is one channel times cos(pi f 28.8 us): R is held 28.8 us before L in the same
frame, which nulls 17.36 kHz. The real clips are dual mono (L/R correlation 0.9999) with no null.
Either they are one jack, or the DGU pairs L with the next frame's R (3.2 us apart, no audible
null). The schematic can't decide which.

KAB BD1/BD3 +5-11 dB at 300-630 Hz: nothing in the analog stage shapes that band (C1/R2 0.34 Hz,
C48 1.1 Hz, C44/R50 7.2 Hz, C34 about 1 Hz; the filters are flat there). It is the recording
chain or the voice's fit.

## 9. The suite (tools/spice/suite.py, ngspice)

- AC, each section's state space against ngspice's .ac (individual; the mix at STEREO/METRONOME
  1/0.5, 0.5/0, 0.25/1 with a plug): every path within 0.0000 dB and 0.000 degrees to 20 kHz.
- Code steps through `frame()` against .tran with the held staircase (IND1, L, R, L with
  METRONOME plugged, L with R unplugged): within 0.0017 % of the peak.
- Metronome bursts through `frame()` (both lines, MET.2, MET.1, three settings): within
  0.0040 %.
- The oscillators against behavioural gates (tanh gain 400, clamping diodes): first half cycle
  63.73/77.73 us (model 64.09/78.15), steady 12,599/10,332 Hz (model 12,470/10,225): within 1.1 %.

`tools/service/check.py`: TP100's levels and clip, the slot order (R and IND1 move in frame 1's
first step, L in its fourth), BD on INDIVIDUAL 1 alone as a decaying sine (59 Hz), the levels and
mono normal, U23's bits against the firmware (section 6), the one-shots and the burst lengths:
22/22.
