# BBE 362 Sonic Maximizer: research

The target is the original 362: schematic Rev A, 23 February 1993 (two sheets: the audio, and the
supply with the CLIP circuits), one Exar XR-1071 for both channels. Later units (the 362NR, the 362XL,
the 362SW) are other circuits and are not modelled. Sources: `sources.md`.

## What the unit is

A two-channel unbalanced processor at -10 dBu nominal. Each channel: an input network, one half of
the XR-1071 "BBE II" chip, an output network. The front has LO CONTOUR and PROCESS (each a dual pot
turning both channels), FUNCTION (a push switch: in, the BBE path; out, bypass), a CLIP LED per
channel, a red and green LED for FUNCTION, and POWER. The rear has the four jacks and the mains inlet.
No ROM, no CPU.

## The chip

The XR-1071's data sheet (Sept 1996, Rev 1.00) gives the block diagram (Figure 1) and the response
families (Figure 2: phase; Figure 3: the high band's gain against DEF; Figure 5: the bass boost
against the G-pin resistance), not the internal values. Its blocks, as the model has them:

- a buffered input X;
- a low-pass L: an internal resistor with the external 0.47 uF on pin 9;
- a high-pass H: the All Pass output through the external 4.7 nF into pin 10;
- the summer: weights on L, H and X (the mid band is L + H - X with the weights), with the 220 pF
  from the Sum Node to the output across its feedback resistor: a pole high in the band;
- the VCA on H, its gain DEF times the detector's law, coupled to the Sum Node through 47 nF;
- the bass boost outputs G1 and G2 (tied on the 362) into the Sum Node through LO CONTOUR.

Fitted to the digitized figures (`tools/research/digitize_xr1071.py`, `fit_xr1071.py`; the digitized
curves are in the private folder):

| Constant | Value | Gives |
|---|---|---|
| R in the low-pass, with C17 | 1877.7 ohm | 180 Hz |
| R into the high-pass, with C15 | 13041 ohm | 2.60 kHz |
| The summer's feedback, with C11 | 23369 ohm | a pole at 31.0 kHz |
| The VCA into C13 | 14122 ohm | 240 Hz |
| Weights L, H, X | 2.325, 2.395, 1.265 | |
| The VCA at full DEF | 2.0615 | Figure 3's top curve; linear in DEF |
| Bass: K, Rth | 2.009, 4078 ohm | Figure 5's path 4, rms 0.042 dB |

Figure 3's five curves fit to 0.06-0.08 dB rms each (worst point 1.4 dB, on the steepest slope of the
lowest curve, where the digitizing is least sure). Figure 2's phase falls inside its bundle. Figure
5's separate paths add to the same boost (0.708 with 11.8k, 1.301 with 6.36k): Norton currents into
the virtual ground.

### The detector

The XR-1071's data sheet gives neither the detector's law nor its times. NJR's NJM2153, which NJR's
cross-reference lists as the XR1071's replacement, gives both: the high band's gain 12 / 9.2 / 0 dB at
0 / -35 / -50 dBV, attack 100 us, recovery 500 ms. The model takes its law's shape and its times, with
the floor 15 dB lower:

- a full-wave peak detector on X, attack 100 us, recovery 50 dB in 500 ms (exponential);
- the law f = 1 - r^(-20 / (15 ln 10)) with r the envelope over a -65 dBV floor (a sine's peak), zero
  under the floor: 63 % of the full boost 15 dB over it;
- the VCA's gain 2.0615 x DEF x f, DEF linear in PROCESS's rotation.

The floor: in a real 362's passages (SynthMania's, below) the high band's boost holds within 0.3 dB
from the loudest 10 ms frames of a drum loop to frames 28 dB quieter, and it sits 0.4-0.9 dB over
the model's at full (fitted LO CONTOUR, PROCESS MAX). With the NJM2153's -50 dBV floor the model's
boost fell 1.2 dB over the same frames and the median gap was 0.95 dB with 0 dBFS at +8 dBu (0.54 at +20); at
-65 dBV, 0.47 dB. The 362's calibration procedure points the same way: its 5 kHz check at PROCESS MAX
(-2 dBu from -10 dBu in) read -2.22 dBu with the old floor (the detector at 92 %), -1.92 now. Floors
from -65 dBV down all fit the passages within 0.3 dB of each other, and the unit's level in the video
is unknown, so the law's shape stays open: a recording of a 362 with a tone at several levels at
PROCESS MAX would settle it (improvements.md). The hiss stays under the floor (no change to the
noise figures).

### Noise

Input-referred white densities fitted to the data sheet's three noise figures (IEC-A, 22 kHz): the
buffer 20.1 nV/sqrt(Hz) (both paths), the band-splitter 162 nV (the BBE path), the bass amplifiers
72 nV (scaled by the boost). The model reads -94.8 dBA with LO CONTOUR MIN, -92.9 at MAX, -113.0 in
bypass (the data sheet: -95, -93, -113); unweighted to 20 kHz at noon, -90.9 dBu (the manual: -90
dBu). Hum is not modelled: none of the sources gives a figure.

### Distortion

The data sheet gives THD figures for the whole chip at 1 V rms (0.01-0.02 %); the VCA's own
distortion isn't given, so the VCA is linear. The swing is modelled: the output to 10.5 V from the
12 V rails (the NJM2153's headroom), the input buffer to 11 V, soft at the knee.

## The unit around the chip (schematic sheet 1)

| Part | Value | Role |
|---|---|---|
| R6, R7 | 1k | input series |
| C21, C22 | 2.2 uF | input coupling into the chip's 50k (the manual's input impedance) |
| C17, C18 | 0.47 uF | pin 9, the low-pass |
| C15, C16 | 4.7 nF | pins 8-10, the high-pass |
| C13, C14 | 47 nF | pin 11 to 14, the VCA's coupling |
| C11, C12 | 220 pF | pin 14 to 15, the output pole |
| C9, C10 | 1 uF | output coupling |
| R4, R5 | 1k | output series |
| R14, R15 | 100k | output to ground at the jack |
| VR1A/B | 100k dual, audio | LO CONTOUR, between the G pins and the Sum Node |
| VR2 | 5k linear | PROCESS, DEF (pin 6) from ground to V- |
| C8, R1 | 2.2 uF, 100k | pin 16 (BBE): the bypass ramp |
| 7812, 7912 | +-12 V | the rails, off 2200 uF reservoirs |

LO CONTOUR's taper: the data sheet asks for "two ganged audio-taper 100 kOhm potentiometers"; the
362XL's parts list marks it 100KC. The model reads it from the clockwise end, 10 % of the track at
mid-rotation. Open: the 362's own pot (a C taper at 15 % or a log at 10 % would move noon by about
1 dB at 50 Hz).

PROCESS: VR2 sets DEF linearly. Open: whether DEF is ratiometric to the rails (it would move with a
sagging supply; the rails here are regulated, so it doesn't matter while powered).

### FUNCTION and pin 16

FUNCTION out lets R1 charge C8 from V+; in, the chip's 72 uA sink pulls pin 16 down. The chip's
switches cross where the pin passes a threshold just over V- (two diode drops assumed, -10.6 V), with
a differential pair's crossfade (0.05 V). The model: BBE to bypass, 50 % at 18.7 ms; bypass to BBE,
50 % at 0.47 s. From cold, C8 starts at 0 V, so a power-on holds bypass for about 0.32 s. Open: the
threshold; a video where the LED and the sound both show a press would date it.

FUNCTION's LED: S1's other pole lights it green for IN and red for OUT, straight from the switch.

### CLIP

Sheet 2's CLIP circuit as drawn can't light (C35's connection; a drawing fault): real units do (SynthMania's lights both at 571.8 s, on the vocal). The model uses the
362XL's topology, the same parts: a half-wave peak detector off the output (R9 10k, D13), C33 1 uF
across R11 100k, a Darlington, the red LED through 2.2k. At noon with 1 kHz it comes on between +13
and +14 dBu in (full at +14 dBu, 5.2 V peak at the output). The manual says the LED lights 3 dB below
clipping, about +15 dBu at the output. The model keeps the circuit's point (decided 2026-12-03).

### POWER

The regulators hold off their reservoirs for about 0.15 s after POWER goes off (the chip's 15 mA and
the LEDs out of 2200 uF), then the rails fall over about 0.08 s; on, they rise within a few mains
cycles (0.03 s). Estimated, not measured.

## Level

The 362 is a -10 dBu unit with +8 dBu of headroom over its nominal to CLIP. 0 dBFS, a sine's peak, is +8
dBu at the jacks, so -10 dBu comes in at -18 dBFS (the level standard). INPUT (the bar, the RAT's) is a
gain in front of the unit, -12 to +24 dB; the output isn't made up for it. At noon the unit's own gain at 1 kHz is -0.5 dB; that is kept.

## Calibration

The 362's calibration procedure (the service manual's test points, -10 dBu in) against the model:

| Check | Model | Procedure |
|---|---|---|
| 5 kHz, PROCESS MIN | -10.12 dBu | -10.5 |
| 5 kHz, PROCESS MAX | -2.22 dBu | -2 |
| 50 Hz, LO CONTOUR MIN | -9.74 dBu | -10 |
| 50 Hz, LO CONTOUR MAX | -1.34 dBu | -1.5 |
| 500 Hz, both MAX | -10.86 dBu | -11 |
| 500 Hz, bypass | -10.26 dBu | -10.5 |

All within the procedure's +-0.5 dB, with the fixed paths 0.5 dB under the data sheet's typical chip
(inside the data sheet's spread: A_LB1 0.0-1.0 dB, A_HB -0.4-1.6 dB).

The data sheet's A_MB (the mid band, 1.6 dB typical) disagrees with its own Figure 3 (about 0 dB at
1 kHz with DEF at zero). The model follows the figure.

## Panel

`panel.md`. Two production colours of the end caps are seen: blue (the measured unit) and red. Which
went with Rev A isn't known; the view draws blue.

## Reference recordings

YouTube demonstrations of real units (`sources.md`, Recordings). SynthMania's (U14ELP7j_No) toggles
FUNCTION through each loop: its FUNCTION LED is read frame by frame (red out, green in), and each
passage with FUNCTION in is paired with the same loop bypassed, aligned by cross-correlation
(0.96-0.99 in the low band). Seven pairs, drums, rhythm guitar and a vocal, are the A/B scenes; the
knobs can't be read reliably from the video, so the plugin's are the settings whose in/out ratio fits
the unit's best. With the detector at full, the model's in/out response fits them to 0.49 dB rms
(third octaves, 40 Hz-10 kHz) with LO CONTOUR free per passage; freeing the VCA's gain or the high
band's corner gains under 0.05 dB, so the chip's bands stay as Figure 3 has them.

The others don't settle anything yet:

- MUSICIAN GeeK's 362 (FU6G5yQ89gs): FUNCTION and PROCESS read from the video (noon, MAX, the second
  dot), LO CONTOUR not (a replacement knob with no pointer). The guitar is played live, so no passage
  repeats: the in and out takes' long-term spectra differ by up to 30 dB in the mids from the playing
  alone.
- Prologue Studio's Sonic Maximizer (K279oEihzgs): white noise bypassed and processed, a clean
  response, but the unit isn't shown and it isn't a 362 Rev A: at its "extreme" setting 500 Hz sits
  2.9 dB under bypass, where the 362's calibration procedure asks 0.5 dB at both MAX, and 50 Hz 11 dB
  over (the procedure: 9). No 362 setting fits it better than 1.5 dB rms.
- Eric Harbauer's phase measurement (K7irhEwMtV8): the plot is on a laptop filmed at an angle, too
  small to read.
