# Research

The Alesis QuadraVerb 2 (software 1.00 of 07/26/94 to 2.01 of 10/23/95): a 1U stereo multi-effects
unit with eight routable blocks (EQ, pitch, delay, reverb; overdrive, sampling and more from 2.00),
four LFOs per program, 5.5 s of delay memory, a custom LCD that draws the routing, and ADAT optical
I/O. Plugin `al-fx-quad2`, an effect. Sources: `sources.md`.

**Target:** main board rev E (9-79-0147, the last; the rev C schematic plus the rev E parts list),
firmware 2.01. One circuit only. The serial range of rev E boards is not documented.

## Summary

| Block | Source | Recommendation |
|---|---|---|
| CPU, board, firmware | 2.01 dump; service manual sheet 1 (rev C); `machines/qvgt`'s 80C31 | The GT's 80C31 (MAME's mcs51) with the QV2's memory map, keys, wheel, LEDs, LCD port, MIDI (`core/board.*`, `firmware.md`) |
| DSP1 | Decoded here from what 2.01 writes (`dsp1.md`); AL3201 data sheet for the LFO and chorus scheme | `core/dsp1.*`: 128 instructions a word clock, 256K x 16 delay memory, four LFOs |
| A/D | SAA7360 (U14), service manual §4.10 | The converter's decimation filter (its data sheet, to get) and 18-bit output; the input buffer's RC (R43/C69, R45/C74) |
| D/A | AK4318A (U12), §4.20 | Its interpolation filter (data sheet, to get), 18-bit input; the differential output stage (R58/R65, R55/R59, C28/C46) |
| Input stage | Sheet 2: U22, U26A/C, the INPUT LEVEL pots (gain 0 to 10, R56/R62 1K) | Linear: each pot's exact transfer; DC blocking; the clamp diodes as a soft limit only where the A/D's range ends |
| Output stage | Sheet 2: U26D differential amp (gain 2), the OUTPUT LEVEL pots, U18 balanced drivers (+6 dB single-ended) | Linear transfer per pot setting |
| Panel and LCD | Reference manual ch. 5 (front panel drawing, display chart); photos to collect | Measure from straight-on photos (`panel.json`); the LCD as a character display (line 1, 32 characters) plus the custom glass's icons, mapped from the controller's line 2 (open question 1) |
| Reference | Free recordings (`sources.md`) | Per-preset comparisons where the input is known; the all-presets video first |

## CPU, board and firmware

Facts (service manual §5.10-5.50, sheet 1; checked by running the firmware, `firmware.md`):
- 80C31 (U8) at 12 MHz (M2). 27C010 EPROM (U2) of 128 KB: A16 is ROMP, a 74HC74 (U20A) whose D is
  DATA0, clocked by the 74HC138's Y4 (a write to 8008h). The two halves share 0000h-17C1h.
- Two 32K SRAMs (U1, U13), battery-backed, at XDATA 0000h-7FFFh; P1.5 (RAMP) picks one.
- 74HC138 (U5) on A1-A3 for writes with A15 high and A4 low: Y0 8000h U10 (LEDs), Y1 8002h U11 (LEDs
  and the key columns), Y2 8004h/8005h the LCD (A0 = RS), Y3 8006h U25 (the meter's LEDs), Y4
  ROMP. FX-CS is A15 and A4 (8010h-801Fh), DSP1's 16 registers.
- Keys: a 4 x 4 matrix, columns on U11 bits 4-7, rows on P1.0-P1.3. The data wheel (J17) is decoded
  by U27/U20B (§5.40): a pulse per detent on T0 (P3.4), counted by TL0 in mode 3 (preset FFh), the
  direction on P1.4; its push switch on P3.5. Footswitches ADVANCE on P1.6, BYPASS on P1.7.
- DSP1's 48 kHz word clock on P3.2 (INT0): the firmware's sampling code counts it.
- MIDI on the UART at 31,250 baud (timer 1 mode 2, TH1 = FFh).
- The firmware times DSP1's acknowledgement of register 7 writes from its ~3.9 kHz tick (timer 0's
  TH0, mode 3): a failure shows "BAD SAMPLE CLOCK... NEW=INTERNAL".

Recommendation: as built (`core/board.*`). The keys' names are taken from what each brings up on the
display; the panel legends confirm them at phase 5.

## DSP1

The 84-pin custom (2-27-0022, "ASIC DIG FX PROCESSOR 84-PIN DSP1"), also in the QuadraSynth and QS
series. Service manual §5.20: programmed by the 80C31 through an 8-bit bus and 4 address lines,
256K x 16 DRAM (HM514260, U21) for about 5 s at 48 kHz, optical I/O, A/D and D/A timing. No data
sheet or public decode. Decoded here (`dsp1.md`) from the programs 2.01 builds for all 100 factory
presets: 128 32-bit instructions a word clock (coefficient byte, 6 control bits, 18-bit delay
address), a delay pointer stepping down each sample, B and C registers, double-precision
multiplies, and an LFO block (four LFOs: sine, or ramp for pitch shifting) whose chorus
instructions interpolate between adjacent samples or crossfade, as the AL3201's data sheet
describes for that later chip.

Checks so far (`tools`, 2026-11-27): delays land on the sample (5 Second Delay: 240,000 samples);
the pitch shifters land on their intervals (+ Perfect 5th: 440 Hz to 661 Hz, an FFT bin from
659.3 Hz; - One Fourth: 330 Hz), the crossfade's sidebands 50 dB down; reverbs decay
exponentially with high damping; no preset blows up; only presets that drive their gain stages on
purpose overflow (the overdrives).

Recommendation: `core/dsp1.*` as decoded. Not checked against hardware: the accumulator and memory
word formats, rounding, saturation, the LFOs' exact waveforms and interpolation precision.

## A/D and D/A

- SAA7360 (U14): stereo sigma-delta, 128x oversampling; 16-bit by the reference manual, run in
  18-bit mode since software 1.02 (software history). Its decimation filter sets the top end.
- AK4318A (U12): stereo 18-bit delta-sigma, 64x; differential outputs into U26's differential amps
  (gain 2, C28/C46 high-frequency roll-off).
- Specifications (reference manual p. 99): ±1 dB 20 Hz-20 kHz, >90 dB dynamic range (A), THD+N
  < 0.009 % at -12 dBFS.

- The SAA7360's data sheet (Philips, 1995-04-24): 1 V rms at its input buffer amplifier's output is
  "0 dB" and reads -1 dBFS (with VDACP - VDACN = VDDA = 5 V); the buffer here inverts at R43/R80 =
  10K/12K (R45/R81), so the A/D's full scale is 1.904 V peak at U26A/C's outputs. Decimation flat
  (ripple < 0.0002 dB) to 0.454 fs, > 93 dB down from 0.544 fs; group delay 1.25 ms; dynamic range
  97 dB typical (18-bit), 93 dB minimum (16-bit); gain -1 dB; a first-order 1.7 Hz DC filter when
  HPEN is high (it is, on rev C). WSEL is tied high on rev C (16-bit words), though the firmware
  reads 18 bits from 1.02.
- The AK4318A's data sheet wasn't found (AKM's AK4317 and AK4319A are its relatives).

Recommendation: the A/D from its data sheet; the D/A's full scale from the maximum output until its
sheet turns up; the analog RCs from the schematic.

## Input and output stages

- Inputs: 1/4" TRS, balanced or not (U22A/B), 510K to ground; J7 (right) normals to J6 (left). The
  INPUT LEVEL pots (dual?) give a gain up to 10 (R56, R62 1K into U26A/C); C10/C16 4.7u block DC
  into the A/D through R81/R80; D16/D17 clamp the A/D's input. -20 dBV to +4 dBu nominal, +19 dBu
  maximum.
- Outputs: U26D/B differential (gain 2), C26/C30 4.7u, the OUTPUT LEVEL pots, U18 servo-balanced
  drivers, +17.5 dBu maximum, 500 ohms.
- Modification 6.15 (rev A and C): 3K across C33 and C75 so the outputs don't invert when the A/D
  clips; rev E is assumed to have it (parts list to check).

Recommendation: linear models of both stages with each pot's taper; the A/D's clipping as the
converter does it.

## Panel

Front (reference manual ch. 5): INPUT and OUTPUT LEVEL knobs, the input meter (U25's LEDs), the LCD,
the VALUE/ENTER knob (a wheel with a push switch), the function keys with LEDs (PROGRAM, STORE,
COMPARE?, PAGE < >, BYPASS, block, routing, MIDI, global...; the gray stencils PRESET, USER, 0-9),
POWER on the rear. Rear: power, MIDI in/out-thru, footswitches ADVANCE and BYPASS, 48 kHz in (BNC),
optical in/out, outputs, inputs.

The LCD (§5.10, reference manual p. 57) is custom: a 32-character alphanumeric section, the program
number, page indicators, PRESET/EDITED, DIG. IN and MIDI flags, and the eight blocks with their
types and "patch cords". The firmware writes it through one HD44780-type port: the 32 characters on
line 1 (DDRAM 00h-1Fh), custom-character codes on line 2.

Recommendation: measure the panel from photos (`panel.json`, to collect); the icons from the
CGRAM bitmaps line 2 shows, mapped to the glass by running the firmware's routing pages.

## Reference

Recordings: see `sources.md`. No open emulator exists to compare against.

### Line 47's video: every preset on an RD-8 (accuracy round 1)

YouTube 4X1cvoZA0ts plays, for each preset, about 5 s of the RD-8 dry, a cut, then the same 4-bar
phrase through the unit with its tail; the LCD is in shot and an editor's caption names the preset.

- **The unit:** firmware 1.0x. Eight presets carry other names (4 Flanging Echos, 17 Dark Hall,
  40 Phasor #4, 43 Dotted8PngPong, 65 8va LezlieGtr, 88 L=Lezl;R=Room2, 92 L=Room/R=Hall,
  95 WahWah Ctrl#07): the presets were set in 1.03 and 2.00 replaced these (sampling, the Leslie,
  the overdrives came in 2.00). The other 92 share 2.01's names; their settings may still differ.
- **The channel:** the recording is one output, L and R identical (correlation 0.9998). It is the
  RIGHT output, the reference manual's mono hookup (R in, R out): on the presets whose taps differ by
  side the real envelope matches our right output (Ducking Delay 1.00, Dynamic Delay 0.99, 120bpm
  0.99) and not our left (0.57-0.88).
- **The takes:** each preset's dry take is a separate pass of the RD-8 (two dry takes differ by
  -5 dB rms), so comparisons are statistical: each dry take through the model against the wet take
  that follows it.
- **87 presets compared** (the 92 less the cut-short 41 and the renamed eight): the level re the
  dry take sits 2.2 dB from ours for the median preset (the chain's gain), interquartile range
  -0.4 to +0.6 dB; the 1/3-octave spectrum of wet over dry agrees within 0.2 dB in every band from
  40 Hz to 12.7 kHz (the median over presets), so the converters' flat model holds below the
  codec's edge; the 10 ms envelope correlates at 0.91 (median).
- **Outliers:** the Leslies (81, 89: lows +7 to +14 dB, highs -3 to -28 dB; improved in 2.00), the
  hard overdrive of 62 (new in 2.00), the ducking flanger 38 (7 dB quieter in ours: the ducker
  reacts to the unknown input level), BiAmp Choruses 35 (5 dB louder, hit for hit the same shape:
  a mix setting), the modulated presets' envelopes (37, 38, 63, 82: the LFOs' phase at the start
  is free).
- **Reverb decay:** the tail after the last hit (T60, 500 Hz-2 kHz) matches ours on 13 of 18 reverb
  presets: median ratio 1.00, most within 10 % (Bright Room 1.22/1.20 s, Goldfoil Plate 1.72/1.73,
  Warm Med Hall 2.68/2.63, Spacehall 1.99/2.02, Ballad Snare 2.15/2.29). Concert Hall (3.93/2.17),
  Large Hall (3.54/2.22), Medium Hall (2.62/1.90) and Vocal Plate (2.76/1.90) ring longer:
  probably the video's presets differ there (inferred from 2.01's twins, not confirmed). Large Hall and Ballad Snare load the same
  decay coefficient in 2.01 (40h, 3Eh), as Vocal Plate and Long Plate do (Large Plate, decay 2.64
  and 2.68 s), yet on the video each pair decays differently. Rechecked 2026-12-12, per octave band
  (250 Hz-8 kHz) over the tail: the real Large Hall decays at 17-19 dB/s in every band to 2 kHz,
  ours at 28-30; Ballad Snare 30/29, Warm Med Hall 23/22, Hardwood Room 39/42; Vocal Plate 22/34
  against Long Plate 32/31. All the reverb pages of these presets (decay, damping, density,
  diffusion, input roll-off, predelay and its mix, reflections, level, the modulations) were read
  from 2.01: no setting sets the four apart from the matching ones, and no coefficient changes while
  audio plays. 2.00 did change hall presets: the video's preset 17 is "Dark Hall", 2.01's "Warm Hall".
  On ours, 25-30 more DECAY detents give the video's rates (Large Hall 4.2 s on the readout against
  2.64). The delays' feedback agrees too (Tape
  Delay 2.03/2.14, 3 Against 2 1.72/1.75, 120bpm 2.14/2.04). The DECAY readout is nominal: the real
  unit decays in 0.6-0.9 of it, as ours does (0.52-0.80 from a noise burst). A gain law fitted to
  the readouts (0.25 + 0.75 C/256) would match them but make the 13 matching presets 24 % too long.
- **Searched for a 1.0x reference (2026-12-07), none found:** the public EPROM archives hold only
  2.01 for this unit (the image in hand); the Quadraverb fan sites carry its manuals (the reference
  manual is 2.00's) but no firmware or preset bank; the SysEx collections hold only dump requests.
  A second real unit on video (Gearfacts, YouTube fbT1UR9fpTY, 2018) runs 2.x (its preset 65 is
  "Wack Stack") and plays Warm Med Hall, Wack Stack and L=Dubl;R=Hall2, but over continuous guitar
  with no clean tail, and its wet takes aren't replays of its clean clips (correlation under 0.2).
  Three pages refused automated reading and weren't read: an unofficial QuadraVerb 2 home page and
  two forum threads, one said to carry a user-bank SysEx.

## Open questions

1. The custom glass: which CGRAM pixel lights which icon.
2. DSP1's number formats: accumulator width, the 16-bit delay word (linear or floating), rounding
   and saturation; the I/O words (18-bit).
3. The LFOs: the sine generator's exact form, the ramp's crossfade shape (the AL3201's X field),
   the meaning of the rate's and depth's top bits beyond the sign and the pitch mode.
4. Registers 6, C and F (clock source, output muting) and status bits 1-3.
5. The serial range of rev E boards; whether rev E carries modification 6.15.
