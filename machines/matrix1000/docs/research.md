# Oberheim Matrix-1000: research

Target: the black-faced Matrix-1000 with OS v1.11 and patch ROM C2DB (sources.md). Paths are in
`private/matrix1000/`. "Redraw" is Kiwitechnics' vector schematic, "factory" Oberheim's scanned
sheets (both in sources.md); the factory scans are 1005 pixels wide, so values are read from the
redraw and checked against the factory sheet where the scan is legible. "DS" is the CEM3396 data
sheet (June 1984), page numbers as printed.

## 1. The unit

A 1U rack, six voices, 1000 patches: 000-199 in battery RAM, 200-999 in the patch ROM (owner's
manual p. 3, p. 17). No editing from the panel: patches are edited over MIDI (Matrix-6 SysEx).
The panel: a three-digit LED display, six mode LEDs (Patch, Channel, Fine Tune, Units, Data Dump,
Ext. Funct.), keys 0-9, Select, Bank Lock, +, -, Enter, a Volume knob, the power switch (manual
pp. 15-17; redraw sheet "LED & SWITCH SCAN"). Rear: MIDI In/Out/Thru, one audio out, AC in.

The voice is the Matrix-6's: six CEM3396s, each two waveform converters, a VC mixer, a 4-pole
low-pass VCF and two VCAs (DS p. 1; MAME `matrix6.cpp` header). What differs from the Matrix-6:
the DCO timers are clocked from the 6809's E (2 MHz), not from three 3.5 MHz HFOs (redraw sheet 1:
every 82C54 CLK is "E (2MHZ)"; Matrix-6 service manual p. 2, HFO calibration), and the board has
no VIA, no keyboard and no VFD.

## 2. Processor board (redraw sheet 1 "CPU RAM ROM DECODE")

Facts:
- HD68B09 (U805), 8 MHz crystal, E = 2 MHz. NMI and HALT tied high; FIRQ from the ACIA, IRQ from a
  timer (below).
- Decode (U815:B 74HC139 on A13-A15, U819/U820 74HC138): 0000-1FFF I/O; 2000-3FFF the patch ROM
  (U803 27C512), its A13-A15 from the MISC latch (VA13-VA15, U818 74HC174 at 1C18: eight 8 KB
  banks); 4000-5FFF a second 27C512 socket, not fitted (U802); 6000-7FFF the 62256 battery RAM
  (U801), A13-A14 from VA13-VA14 (four 8 KB banks, 32 KB); 8000-FFFF the OS EPROM (U804 27C256).
- I/O (U819 on A10-A12): 0000 T1* (U813, osc A clocks of voices 1-3), 0400 T2* (U812, osc A of
  voices 4-6), 0800 T3* (U811, osc B of voices 1-3), 0C00 T4* (U810, osc B of voices 4-6), 1000
  DAC* (with WRITE*), 1400 UDRV* (ACIA at A9 = 0, the fifth 82C54 U808 at A9 = 1), 1800 SW* (key
  rows), 1C00 to U820 on A7-A9: 1C00 L1* (U703 74HC259: RA1-RA6, ND1), 1C08 L2* (U704: RB1-RB6),
  1C10 L3* (U705 74HC174: SYNC1, MUTE, SYNC2, the WAVE level), 1C18 MISC* (U818: VA13-VA15), 1C20-
  1C38 LED1*-LED4* (the three digit latches and the mode LED latch).
- ACIA (U809, 82C50/6850 type): RS = A0, CS0 = A2, CS1 = A1, CS2* from UDRV* and A9; TX/RX clock
  500 kHz (E divided by four in U807) = 31.25 kBd at /16; CTS* = TUNE PULSE; IRQ to FIRQ.
- U808 (82C54 at 1600 with A9): counter 2 clocked by E, gate high, OUT2 = IRQ* (the firmware's
  periodic interrupt); counter 0 with TUNE PULSE (the tune comparator) for measuring. To confirm
  by running the firmware.
- Power-up reset (Q801, U814) and memory power (+5VM) switching for the battery RAM.

Recommendation: the 6809 from `machines/xpander` (MAME core, BSD-3), the 8253 class from there
extended to 82C54 (read-back is not used: the DCO timers' RD is tied high on the Matrix-6; check
here). The board maps above, built from the redraw and checked by running OS 1.11 (firmware.md).

## 3. The DCOs

Facts:
- Each voice's osc A and osc B is one 82C54 counter clocked at 2 MHz (U810-U813), so the pitch is
  2 MHz / N: at 4 kHz N = 500, steps of 3.5 cents. The firmware picks N; nothing analog sets pitch.
- The counter output is differentiated (C101 470 pF / R101 3.3k for A, C104 1 nF / R108 10k for B)
  into the base of a 2SC2785 (Q101, Q103) that discharges the timing capacitor (C105, C106 3.3 nF)
  at each rising edge (redraw voice sheet; DS p. 6: "quickly discharged back to 0 volts every time
  the external computer-generated timing signal makes a low to high transition").
- Sync: osc A is the slave. SYNC1 gates osc A's counter (GATEA1 = SYNC1 OR CLKB1 through U104:A);
  SYNC2 adds CLKB1's edges to osc A's discharge (U104:B, C102/R103). SYNC1 and SYNC2 are global
  lines from U705 (one patch plays on all voices).
- Range: RA1 / RB1 (U703, U704) switch the conversion resistor Rt between 510k (R106) and
  36k || 510k = 33.6k (R105 through Q102) (DS p. 7: one resistor per five octaves).
- Noise: ND1 turns Q103 on through R124 and feeds NOISE (the generator on sheet 2) to osc B's Ct:
  osc B becomes the noise source (DS p. 11, "External Signal Inputs").

Recommendation: the counters run exactly (each period an integer number of E cycles); the ramp and
its discharge are computed at those exact instants with BLEP/BLAMP corrections, as the Xpander's
VCO cores are. The discharge itself is a transistor saturating into 3.3 nF for the length of the
differentiated pulse (about R101·C101 = 1.6 µs): modelled as a ramp reset with a finite discharge
time constant measured from the transistor's saturation resistance; check its effect on the top
octave.

## 4. CEM3396 (the custom chip)

Facts (DS pp. 1-12):
- Waveform converter: a linear V/I converter charges Ct with I = Vwf / Rt; the ramp's peak is
  Vp = Vwf / (Rt · Ct · f). Input range -2.5 to +10 V, offset ±3 mV typ., linearity ±0.3 %
  (5-250 µA).
- Waveform shaper (DS p. 6): from 0 to 5/24 Vcc (2.5 V at 12 V) the output rises from minimum to
  maximum; from 5/24 to 5/12 Vcc (5.0 V) it falls back to minimum; beyond, it stays at minimum.
  A peak of 2.5 V gives a sawtooth, 5 V a triangle, between them a "sawed-off" triangle, above
  5 V a triangle with a flattened bottom. The waveshape factor α (1/2 saw, 1 triangle, 2 clipped
  triangle) needs Vwf = F · Rt · Ct · 5/12 Vcc · α: the firmware sends a Vwf for each note.
- Pulse: a comparator between the ramp and Vpw; duty = Vpw / Vp. Off with Vpw slightly negative.
- Waveform select (DS p. 3, p. 8): one CV, four levels: < -0.45 V both converters' sloped waves
  on; about -0.3 V (-1.5 to +0.5 V) B only; +1.3 V (0.5 to 2 V) none; +2.6 V (2 to 5 V) A only.
  The pulses are on whenever their duty is above 0. On the Matrix-1000 the WAVE line is global
  (U705 Q4/Q5 through Q701, DS p. 7 figure 2's network).
- Mixer (BALANCE): -1.8 to -2.2 V gives 80 dB down on A and full B; +1.8 to +2.2 V full A, 80 dB
  down on B.
- Filter (DS p. 4): four transconductance stages with grounded capacitors 33 nF, 33 nF, 33 nF
  and 470 pF (the fourth stage's gm is 70 times the others: block diagram p. 2), "open loop";
  -0.50 V/octave (−0.47 to −0.53), 700 Hz at 0 V (500-980 Hz), sweep 14 octaves over
  −2.5 to +5 V; resonance 0 at 0 V, oscillation at +4.0 V (3.5-4.5); output level held within
  ±2 dB from no to full resonance ("constant output vs. resonance"). Filter FM: osc A through a VCA
  (MOD AMOUNT 0-4.5 V) into the frequency control, up to 2x.
- Output VCAs in series: linear (0 to +4.5 V for full gain) and audio taper (exponential, 22 dB/V
  from 0 to 3.3 V, then linear to +4.5 V); output a current, 4.0 Vpp times Rf / Rgain; signal to
  noise -96 dB. The GAIN SET pin carries a DC that moves with pulse width (+2.6 V at 0 %, +1.3 V
  at 50 %, 0 V at 100 %): isolated by C109 4.7 µF.
- Supplies on the Matrix-1000: +12 V / -12 V (voice sheet).

Models found: none published (no SPICE model, no decap). The chip is our own model from the data
sheet: the tier-2 input.

Recommendation:
- Converters: exact ramps per section 3, the shaper as the data sheet's piecewise transfer with
  rounded corners (a differential pair's tanh at each break, width from the data sheet's
  "minimum output" thresholds ±20 mV), the comparator with BLEP.
- Mixer: a differential-pair crossfade fitted to the ±2 V / 80 dB points.
- Filter: four one-pole OTA-C stages (tanh in each), an exponential converter at −0.5 V/oct with
  700 Hz at 0 V, resonance as feedback from the fourth stage's output to the input, the input gain
  raised with resonance so the output stays level as the data sheet states; solved per sample
  implicitly (Newton), as the Xpander's CEM3372. Constants from the data sheet's typical values;
  spread within its min-max.
- VCAs: the linear VCA as a multiplier with the 0-150 mV "on" threshold, the audio-taper VCA as
  the data sheet's curve, the GAIN SET DC through C109 / R123 (the pulse-width thump).

## 5. CV generation (redraw sheet 2, voice sheets)

Facts:
- DAC: µPC6012C 12-bit current DAC (U711), latched by two writes to 1000 (U712 74HC374 at A0 = 0:
  the top bits and FAST* (D7), U713 74HC174 at A0 = 1: the rest), I/V in U707 (TL071) with
  VR701's offset (the service "DAC zero"), then U706:A with gain resistors switched by U710 (4053:
  RANGE1, RANGE2): R724 20k, R725 182k, R723 11.8k. Output ANG, clamped by D702.
- The DAC write's address carries the destination: U709 (74HC374 clocked with the first byte)
  latches A1-A8 as SHA, SHB, SHC (the 4051 channel), RANGE1, RANGE2 and U715's select (SH1*-SH8*:
  voices 1-6, then the global BAL/RES muxes).
- Per voice, two 4051s. U103 (enabled by SHn*) charges a 33 nF hold capacitor; a 1M into 6.8 nF
  (factory C415 ".0068"; the redraw reads .0058, not a standard value) smooths it into the CEM3396
  pin: τ ≈ 6.8 ms. U102 (enabled by SHn* and FAST*) connects the DAC to the smoothed node directly,
  so a FAST write jumps the CV at once. Linear and log gain have a further 1M/1 nF (1 ms).
- Global muxes U701 (SH7*: BAL1-BAL6 in a scrambled order, RES1, RES2) and U702 (SH8*: RES3-RES6):
  the same 33 nF / 1M / 6.8 nF cells (redraw: .0056).
- CEM3396 inputs: bias ±0.5 nA typical (DS p. 3): droop on 33 nF of about 15 mV/s between refreshes.

Recommendation: model the DAC, its ranges, the mux windows and every cell's charge exactly as the
Xpander's S&Hs are (charge through the select window, then the RC), the FAST path, the droop.
The firmware's refresh order and timing come from running it.

## 6. Noise, output, tune comparator (redraw sheet 2)

Facts:
- Noise: a reverse-biased junction (Q703) amplified by U714 (LM301, 4.7M feedback), AC coupled,
  switched by ND1 through Q702, buffered by U716 (TL081): NOISE to every voice's osc B.
- Output: the six CEM3396 current outputs summed by U2:A (TL072) with R4 10k || C6 470 pF (pole
  at 34 kHz); muting by U3 (4053, MUTE from U705); the Volume pot VR1 10k; U1 (TL081) buffer; C4
  4.7 µF, R1 100 Ω, FL1 20 mH, C829/C1 1 nF to the jack. At Rf = Rgain = 10k each voice gives up
  to 4 Vpp (DS p. 10).
- Tune: U2:B, C7 33 nF / R6 10k / R7 220k / C6 1 nF into U4 (LM311): TUNE PULSE to the ACIA's
  CTS* and U808. D999 to MUTE "not in early models" (redraw note).

Recommendation: the summing amp and output filter as netlists on the shared solver (checked
against ngspice); the noise as filtered random telegraph/shot noise fitted to the recordings'
noise patches (as the Xpander's); the comparator as the Xpander's OSC comparator.

## 7. Firmware

Facts: OS v1.11, 32 KB at 8000-FFFF. Matrix-6 heritage (string table in the Matrix-6 ROMs: "SOFTWARE
BY JAMES S. LETTS, CHRIS PETTUS"). Ext. Funct. 7 test 0 runs the auto-calibrate (oscillators,
filters, VCAs; display "CAL", several seconds), test 2 the DAC zero (manual p. 38). Holding Enter
at power-on re-initializes the system settings, not the patches (manual p. 39). Patch parameter
list and SysEx: manual pp. 43-60.

Recommendation: run it as the Xpander's firmware runs: headless boot, a new unit = power on with
Enter held, then test 0 (the calibrate stores its corrections in battery RAM), cached as the
factory state. Which RAM patches a new unit carries (000-199) is open (below).

## 8. Reference

Recordings: `private/matrix1000/reference/youtube/SOURCES.md` (25 videos and two freesound
previews, collected 2026-11-27; all lossy at source, YouTube Opus 130-160 kbps). No open emulator
and no vendor plugin exist, so the reference is recordings only; the Matrix-6/6R share the voice and
count as further units. The most useful:
- mBGFXwXAOKQ: a black-faced Matrix-1000, 22 patches with times (ROM 235, 237, 241, 247, 248, 250,
  274, 420, 422, 431 among them), mono, direct, the notes on a piano roll in shot.
- KE2MGqazzjI: patches 100-230 in order, about 6 s each, the display in shot (100-199 are RAM:
  factory only if the owner kept them).
- AAgEEu-jTXo: stated dry (straight into an audio interface), about 27 patch numbers read off the
  display.
- KTdu598JMXo: a Matrix-6R, dry and mono, the display showing the filter frequency as it is swept
  0-127, and envelope edits.
- ljmocXWNVR4: ROM patch 696 alone, 29 s.
- gzVSwz7uT6M (a Matrix-6's factory patches, dry), uMei2LjwwDo (Matrix-6R, flat, user patches),
  0TE5L2WbG98 / R4LAqvKkmUk (parameter sweeps, OS 1.20).
Nobody plays the factory patches in order; the ROM patches heard with their numbers are the ones
the model is checked on.

## Constants

| Constant | Value | Source |
|---|---|---|
| E clock | 2 MHz (8 MHz crystal / 4) | redraw sheet 1, XL1 |
| DCO clock | E | redraw sheet 1, U810-U813 CLK0-2 |
| Timing capacitors | 3.3 nF (C105, C106) | redraw voice sheet |
| Rt | 510k or 33.6k (36k ‖ 510k) | R105, R106, R111, R112 |
| Discharge pulse | C101 470 pF · R101 3.3k (A), C104 1 nF · R108 10k (B) | redraw voice sheet |
| Shaper breaks | 5/24 Vcc = 2.5 V, 5/12 Vcc = 5.0 V | DS p. 6 |
| Filter caps | 33, 33, 33 nF, 470 pF | C110-C113 |
| Filter scale | −0.50 V/oct, 700 Hz at 0 V | DS p. 4 |
| Resonance | oscillation at +4.0 V | DS p. 4 |
| VCA gain set | R123 10k, C109 4.7 µF; Rf R4 10k | voice sheet, sheet 2 |
| S&H | 33 nF, then 1M into 6.8 nF; VCA CVs + 1M/1 nF | factory voice sheet, redraw |
| Supplies | +12 V, −12 V (CEM3396) | voice sheet |

## Open questions

1. The IRQ rate (U808 counter 2) and the CV refresh order: from the firmware.
2. Which DAC ranges serve which CVs (U710: R724, R725, R723).
3. The WAVE network's four levels (U705 Q4/Q5, R715 82k, R717 43k, Q701, R746 5.1k, R701 33k to
   −5 V) against DS p. 7 figure 2.
4. A new unit's RAM patches 000-199: does the firmware copy them from the patch ROM on a blank RAM,
   or did the factory load them (a SysEx set)?
5. The S&H cell values: 6.8 nF (factory, legible) against 5.8/5.6 nF (redraw); check every cell on
   the factory sheets.
6. The CEM3396's internal constants the data sheet gives only as ranges (filter at 0 V 500-980 Hz,
   resonance threshold 3.5-4.5 V): spread between units; fit within the ranges from recordings.
7. The front panel's exact geometry: from straight-on photos of a black-faced unit (phase 5).
