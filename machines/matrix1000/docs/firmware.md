# Matrix-1000: firmware

OS v1.11 (U804, SHA1 85a880161586c6fcdb52089520acf7667ce48cbb) on the 68B09 at E = 2 MHz. Found by
running it (`tools/fwrun`, `tools/render --trace-cal/--trace-timers`) and reading it with a 6809
disassembler; the address decode is the redraw's (research.md 2), corrected where the firmware
disagrees.

## Memory map

| Range | What | Notes |
|---|---|---|
| 0000-03FF | T1* (U813): osc A of voices 1-3 | 82C54, A1-A0; RD wired but never read |
| 0400-07FF | T2* (U812): osc A of voices 4-6 | |
| 0800-0BFF | T3* (U811): osc B of voices 1-3 | |
| 0C00-0FFF | T4* (U810): osc B of voices 4-6 | |
| 1000-13FF | DAC* | A0 = 0: U712 (data) and U709 (A1-A8 latched); A0 = 1: U713 |
| 1400-15FF | ACIA (U809), registers at 1406/1407 | CS0 = A2, CS1 = A1, RS = A0 |
| 1600-17FF | U808 (82C54) | counter 2 the IRQ timer; 0 and 1 the tune counters |
| 1800-1BFF | SW*: key rows | read 1800 (column 0) and 1801 (column 1) |
| 1C00 | L1* (U703, 74HC259): RA1-RA6 on Q0-Q5, ND1 on Q6 | bit = A2-A0, value = D0 |
| 1C80 | L2* (U704, 74HC259): RB1-RB6 | |
| 1D00 | L3* (U705, 74HC174) | D3 SYNC1, D1 MUTE, D2 SYNC2, D4/D5 the WAVE network (R715, R717) |
| 1D80 | MISC (U818): VA13-VA15 | the banks of the patch ROM (8) and the RAM (4) |
| 1E00, 1E80, 1F00 | LED1*-LED3*: the three digits (U902, U904, U903) | segments active low |
| 1F80 | LED4* (U901): the mode LEDs | active low |
| 2000-3FFF | patch ROM (U803), 8 KB banks | |
| 6000-7FFF | battery RAM (U801), 8 KB banks | bank 0 the firmware's own state (and the calibration), banks 1-3 the stored patches |
| 8000-FFFF | OS EPROM | vectors: RESET 8003, IRQ 85E3, FIRQ 84B4 |

The redraw labels U820's outputs 1C00, 1C08, 1C10...; OS 1.11 writes 1C87, 1D00 and 1D80, and the
74HC259/174 sheets carry 1C0x, 1C8x, 1D00: U820 decodes A7-A9 (steps of 0x80).

## Interrupts and timing

- IRQ: U808 counter 2 on E. The handler reloads it in mode 1 (count 1, forcing OUT2 high) and then
  mode 3 with 40000 (0x9C40): the next IRQ 20000 cycles (10 ms) after the reload plus the handler's
  latency, about 68 a second measured.
- FIRQ: the ACIA (control 95h: RX interrupt, 8N1, /16 of 500 kHz = 31.25 kbaud).
- The CV refresh runs in the main loop: each S&H about 62 times a second (16 ms), the linear-gain VCA
  CVs twice as often (8 ms).

## The DAC and the S&H

Each CV is three writes: the second byte with D2 = 1 (U715 disabled: the last S&H let go), the first
byte at 1000 + (S&H address << 1) (U712: D6-D0 = DAC bits 11-5, D7 = FAST*; U709: A1 SHA, A2 SHB, A3
SHC, A4-A6 the group SH1*-SH8*, A7 RANGE1, A8 RANGE2), then the second byte with D2 = 0 (U713: D7-D3
= bits 4-0; the S&H connected until the next CV). FAST* = 0 also connects the smoothed node directly
(U102). The range is chosen per value: RANGE1 where a CV must go slightly negative (pulse widths off,
modulation off), RANGE2 for the filter frequency and the balance (bipolar).

| Group | Channel | CV |
|---|---|---|
| SH1*-SH6* (voices 1-6) | 0 | WAVE SHAPE A |
| | 1 | FILTER FREQ |
| | 2 | LOG GAIN (VCA 2) |
| | 3 | PW A |
| | 4 | LINEAR GAIN (VCA 1, refreshed twice) |
| | 5 | PW B |
| | 6 | MOD AMOUNT (filter FM) |
| | 7 | WAVE SHAPE B |
| SH7* (U701) | 0-5 | BALANCE, voices 1-6 |
| | 6, 7 | RESONANCE, voices 1, 2 |
| SH8* (U702) | 0-3 | RESONANCE, voices 3-6 |

The channel order follows the redraw's voice sheet; the global cells' order follows the lines from
U701/U702 to their cells (the labels are in drawing order), confirmed by the firmware's ranges (the
balance channels bipolar, the resonance ones not).

## DCOs

The DCO counters run in mode 3 (control 36h/76h/B6h), loaded with the period in E cycles: 2 MHz / N.
The waveshape CV tracks the note (Vwf = F Rt Ct 5/12 Vcc alpha, data sheet p. 7) from a table
(A752) interpolated by the pitch and offset by the calibration; RA/RB switch Rt (510k / 33.6k) at
note 60.5 of the firmware's numbering (its C4.5, 0x3C80). The counters' 16 bits set a floor of
30.52 Hz (65536 cycles).

## Calibration

Holding Enter at power-on re-initializes the settings (manual p. 39) and, on OS 1.11, runs the
auto-calibrate of Ext. Funct. 7 test 0 (p. 38), then restarts. About 43 s of the firmware's time on
the model. It runs muted (L3 = 2Eh: MUTE, sloped waves off), listening through U2:B and the LM311
(TUNE PULSE on the ACIA's CTS* and U808's counters):
1. Waveshape per voice and range (B416-B48F): osc A's pulse alone (balance +2.7 V, PW at a fixed
   2.4 V), the timers at the firmware's note 3C (C5, N = 3822) and 3D; the comparator's high time over
   two periods trimmed to N (50 % duty) by successive approximation within 8 cycles, up to 100 tries.
   The firmware times the high half as the pulse's low part: only with the CEM3396's output current
   sinking (the model's sense) does the trim converge.
2. Resonance per voice (B21D-B2B8): the oscillators at 440 Hz, every wave off; the resonance CV
   stepped down by 0400h until the oscillation stops (the comparator stops toggling: ten stable
   measurements or not, B2C7), back 0100h, then up by 0050h until it starts again; stored less 0030h.
   With the filter's own noise alone the LM311 must not toggle (its 2 mV offset); the CV's
   feedthrough kicks the loop at each step.
3. Filter per voice (B6D8-B6EC): six points (DAC start bytes 6F..1F, targets 24268..15289 cycles over
   1..64 periods), the filter self-oscillating, trimmed within 30 cycles.
Failures set bits in RAM $7225-$7227 ("BAD WAVE", "BAD RES", "BAD VCF" in the ROM's strings).
The results are kept per voice, in 20 bytes at $62A8 and every $300 on. The re-initialization fills
them with the ROM's defaults (DD4C-DD84) before the calibration trims them, and they are never blank
again: all six blank is a memory that was never calibrated (`core/warm.*`, neverStarted).

## Panel

Keys (U905, active high after the 74HC240): column 0 = 0-7, column 1 = 8, 9, Enter, -, +, Bank Lock,
Select (bits 0, 1, 2, 3, 4, 5, 6). The digits' and LEDs' latches take CPU bit 0-7 to outputs Q3, Q4,
Q2, Q5, Q1, Q6, Q0, Q7; digit outputs Q0-Q7 are segments c, a, dp, b, e, g, d, f; U901's outputs Q0
Channel, Q1 Units, Q2 Data Dump, Q3 Ext. Funct., Q6 Fine Tune, Q7 Patch. OS 1.11 shows "111" for
4 s at power-on.

## MIDI

As the owner's manual (pp. 41-50); used by the tools: F0 10 06 0A <bank> F7 (bank and bank lock),
F0 10 06 0D 00 <268 nybbles> <sum> F7 (a single patch to the edit buffer; its Mix 0 is DCO 2 alone).
