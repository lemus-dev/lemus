# Research

The Lexicon Vortex (1994): a half-rack stereo "audio morphing processor" for guitar and keyboards.
Sixteen effects (REFLEXION to FRACTAL), each a pair of presets A and B, morphed by the A/B button,
a footswitch or an expression pedal; 16 registers a bank for the user's own; tap tempo; an envelope
follower. Plugin `lx-fx-v`, an effect. Sources: `sources.md`.

**Target:** main board 022-09904 Rev 0 (schematics of 10/7/93), stock DRAM (four 4464s, 64K x 16,
2.1 s at 31.25 kHz), firmware v1.1 (the only version known dumped; the parts list names V1.20). No serial
ranges or later revisions are documented.

## Summary

| Block | Source | Recommendation |
|---|---|---|
| CPU | ADSP-2105 (U8), 10 MHz (Y1); MAME's ADSP-21xx core | MAME's instruction set, ported by script, with the multiplier fixed; the chip's on-chip peripherals written from the User's Manual (`core/adsp2105.*`) |
| Board | Sheets 2 and 3 | As drawn: decode from A10-A12 and RD/WR alone, the banked EPROM, DRAM behind an address latch, the panel latches and multiplexers, 93C66, TLC549 (`core/board.*`) |
| Codec, serial side | CS4216 data sheet; sheet 1 | SM3 master, 64 bits a frame, alternate SSYNC; the DSP's SPORT1 driven word by word at the frame's 80-cycle slots |
| Codec, converters | CS4216 data sheet | 16-bit delta-sigma A/D and D/A at 31.25 kHz: their decimation and interpolation filters (passband 0.45 Fs), the input gain and output attenuation steps (1.5 dB) |
| Input stage | Sheet 1, service manual p. 4-1 | Linear: R86 (dual 50K log pot), U34 non-inverting gain 21 with the 15/50 us pre-emphasis (C71/R83) and anti-alias R88/C58; DC blocking C74; clamp diodes only past the rails |
| Output stage | Sheet 1, p. 4-1 | Linear: R70/C50 low pass, the 15/50 us de-emphasis (C49/R66), U32 inverting gain 2 (R79/(R70+R75)), C52/C48 coupling; max +8.13 dBu |
| Panel | Owner's manual p. 2; photos to collect | Measured from straight-on photos (`panel.json`): two 7-segment digits, the LEDs, four knobs (INPUT pot, three 16-detent switches), five buttons |
| Reference | Three free YouTube recordings (`sources.md`) | Per-preset character first (the JX-8P walk), drum hits for echo timing |

## CPU

ADSP-2105: 1K x 24 program RAM and 512 x 16 data RAM inside, SPORT1 only (SPORT0's interrupts must
stay masked), the timer, boot from a byte-wide EPROM. CLKIN is the 10 MHz crystal Y1: one
instruction a cycle, 320 cycles a codec frame. MMAP is grounded: a reset boots page 0. PMS, DMS
and BMS go nowhere.

MAME's core (BSD-3) has the instruction set, the stacks, the DAGs and the condition codes. Its
drivers supply the rest, so here the chip adds (User's Manual chapters 3, 5, 6, 10, 11):
- the memory-mapped control registers 3FE0h-3FFFh: System Control (BWAIT, PWAIT, BPAGE, BFORCE,
  SPORT1 configure and enable), DWAIT0-4, the timer (TSCALE, TCOUNT, TPERIOD), SPORT1's control and
  autobuffer registers;
- wait states (PWAIT, DWAITn, BWAIT, one more cycle for a second external access in an
  instruction), the autobuffer's overhead cycle, and the interrupt's vector fetch;
- the boot loader (byte order upper, lower, middle from the last word down; the page length from the
  fourth byte) and BFORCE reboots;
- SPORT1 as a serial port (16-bit words, alternate framing, frame sync on the first word only) or as
  IRQ0/IRQ1/FI/FO (System Control bit 10), with autobuffering into DM;
- the timer, and IFC's timer bits (MAME leaves them out).

The multiplier, fixed in the port (`tools/port_adsp2100.py`, `fix_mac`): MAME forms the 16 x 16
product in an int32 (unsigned x unsigned, and the shift of a mixed product, overflow), reads MR as
64 bits whose top word a move to MR1 or MR2 doesn't update, and rounds on the product's low word
rather than the result's (the manual's unbiased rounding looks at MR0 after the sum). The Vortex's
effects use US, SU and UU products and double-precision moves throughout; with MAME's forms every
negative result set MV and `IF MV SAT MR` pinned the output at -32768.

## Board (sheets 2 and 3)

Memory decode, data and program memory alike (U7, 74AC139 x 2, on A10-A12, RD/, WR/):

| Access | Address | Device |
|---|---|---|
| read | A12 low | EPROM U5 (CE = A12, OE = RD/), its byte on D8-D15 |
| read | A12 high, A11 low | DRAM at the address latch (DRAM_RD/), DWAIT4 = 1 for 3400h |
| read | A12 high, A11 high | U3/U4/U29 74HC257s (REG_RD/), SEL = A10: 1801h, 1C01h |
| write | A12 high, A11-A10 = 00 | DRAM address latch U13 (D0-D7, rows) and U12 (D8-D15, columns): 1000h |
| write | 01 | DRAM (DRAM_WR/): 3400h |
| write | 10 | display latches U24 (D0-D7) and U23 (D8-D15): 1800h |
| write | 11 | addressable latch U2 (74HC259): output A9-A7 takes A6, 1C00h + 80h n + 40h v |

EPROM address: A15 = U2 Q6 (shared with the 93C66's CS), A14 = Q2,
A13 = DSP A13, A12 = Q1, A11-A0 = DSP A11-A0. Program memory 0800h-0FFFh and 2000h-2FFFh are the
firmware's windows; the EPROM's 64K hold one boot page (0000h) and the overlays the firmware copies
into program RAM (the run-time interrupt at EPROM 6000h is a template of NOPs patched per effect).

U2 (cleared by RESET/): Q0 the A/B relay (RY1 through Q1), Q1 EPROM A12, Q2 EPROM A14, Q3 EEPDI,
Q4 EEPCLK, Q5 ADCCS/, Q6 EEPCS/A15, Q7 CODEC RST/.

Display latch: U24 bits 0-7 the segments a-g and dp (low lights, 270 R each); U23 bit 8 A/B_DISP,
9 LSD (Q2, low on), 10 MSD (Q3), 11 PRESET/ (LED1 red, REGISTER), 12 PEDAL (LED2 green), 13 PRES
(LED4 green "LVL", C83 10u across it), 14 DIAG (read back on U4), 15 not connected. The display
board: the B and A LEDs (D2, D3) sit on the MSD and LSD commons with their cathodes on A/B_DISP
(D3 is A: the firmware lights it with the relay at rest, and the service manual's relay test lights
A with A/B let go);
the VALUE LED (D1) on the MSD common with its cathode on the dp line (the MSD's own dp pin is not
connected); the LSD's dp is the edit dot. The OVL LED (LED3) hangs off the codec's DO1 through two
74HCU04s: lit when DO1 is low (so lit while the codec is in reset).

Inputs (all pulled up by 47K, closed to ground):

| Bit | 1801h (A10 low) | 1C01h (A10 high) |
|---|---|---|
| 0-3 | VALUE S3: A, B, E, F | REGISTER/PRESET S1: A, B, E, F |
| 4 | DIAG (U23 bit 14) | footswitch A/B (J3 ring) |
| 5 | REGISTER/PRESET button S2 | footswitch BYPASS (J2 tip) |
| 6 | A/B button S4 | footswitch STEP (J2 ring) |
| 7 | footswitch TAP (J3 tip) | serial data in: the 93C66's DO and the TLC549's DO (R16) |
| 8 | PEDAL_THERE (J4's switch) | PARAMETER S6: A |
| 9 | PEDAL/TAP button S7 | B |
| 10 | CLEAR S5 | E |
| 11 | STORE S5 | F |

The 16-detent switches read a Gray code; the firmware's table at program memory 02F0h (page 0)
turns a reading into a detent (and holds the hex digit's segments for its diagnostics).

93C66 (U1): PE high, PRE low: 256 x 16, the 32 registers. TLC549 (U6): CS/ = ADCCS/, I/O CLOCK =
EEPCLK (the firmware clocks the pedal's 8 bits on U2 Q4; the drawing's line could be read as
EEPCS_A15), AIN from the pedal's wiper through R14/R15 (4.7K each) with C9; the pedal's ring is fed
from the A/D's 5 V through R17 (150 R): ratiometric.

## Codec, serial side

CS4216 (U30) in SM3 (SMODE3-1 = 010), master (MF4:MA high), 64 bits a frame (MF8:SFS2 low),
alternate SSYNC (MF7:SFS1 high: high for Word A, low for Word B), F3-F1 = 000: CLKIN / 256. CLKIN is
the 8 MHz resonator Y2: 31.25 kHz, SCLK 2 MHz (5 DSP cycles a bit). DO2 is wired to DI2; DI1 is
grounded. SSYNC goes to both RFS1 and TFS1; SDOUT to DR1, DT1 to SDIN (through W2), SCLK to SCLK1.

A frame, in the DSP's 16-bit words: left audio, control/status A, right audio, control/status B.
Into the codec: A = 0000, EXP, MUTE, ISL, ISR, LG3-0, RG3-0; B = 00, LA4-0, RA4-0, DO1-4. Out:
A = reserved, 0, ADV, LCL, RCL, ER3-0, Ver3-0 (0001); B = reserved (49-60), DI1-4.

What the firmware does (page 0): holds the codec in reset while it tests the EPROM and DRAM,
releases it, waits for SSYNC's falling edge in the IRQ mode (ICNTL = 2, IMASK = 4, IDLE), then
switches SPORT1 to serial with autobuffering (receive I5 = 38B8h, L5 = 5; transmit I6 = 38C0h,
L6 = 16) and unmasks the receive interrupt. After 1000 frames it checks status A's error bits,
status B's bits 53-60 for 0001 0000 and DI2 against DO2 ("Er." otherwise). Its interrupt reloads
TCOUNT with 1BFh each frame and checks the count it finds (320 cycles, the resonator against the
crystal).

**SPORT1 start (a model choice).** The receive buffer starts five words long and the interrupt
makes it four: the left sample lands at 38B8h only if the first word written is one before Word A.
Transmit does start at Word A (control B sits at 38C3h). So at the switch to serial the model hands
one receive word over at once, the stale RX1 (`core/adsp2105.cpp`); nothing else fits the firmware.

**Status B's reserved bits.** The data sheet says they "can be 0 or 1"; v1.1 requires bit 56 set and
53-55, 57-60 clear. The model outputs that.

## Codec, converters (to do, phase 4)

Delta-sigma, 64x oversampling, 16 bits. The data sheet's A/D and D/A passbands to 0.45 Fs (14 kHz
at 31.25 kHz: the service manual's frequency response limit), stopband and ripple figures, the input
PGA (0 to 22.5 dB) and output attenuator (0 to -46.5 dB) in 1.5 dB steps (gain changes at zero
crossings or after 512 frames), full scale 2.8 Vpp out. The firmware leaves LG/RG at 0 and LA/RA at
0 after start-up.

## Analog stages (to do, phase 4)

Input (per channel; right designators, left in parentheses): J11 (J10), C70 150p to ground, C74
10u, R86 (dual 50K), R90 470 R, D16/D18 clamps, U34 TLC2272 non-inverting: gain (R84 + R89)/R84 =
21 at DC, C77 100p across R89, C71 0.1u + R83 174 R from the inverting input to VREF (pre-emphasis,
15/50 us), R88 150 R + C58 0.01u into the codec, centred on REFBUF (2.1 V) through U33. Output:
R70 820 + C50 0.01u, C49 0.047u + R66 316 R (de-emphasis), C52 10u, U32 MC34072 inverting, R75
4.22K in, R79 10K + C60 560p feedback, centred at 3.5 V (8 V supply), R78 510 R out, C48 10u, R64
47K. Service manual: inputs -30 dBu minimum, 50K; outputs -2 dBu nominal, +8 dBu maximum, 600 R;
response 20 Hz-14 kHz +1/-3 dB; THD+N < 0.03 % at 1 kHz; dynamic range 83 dB.

## Constants

| What | Value | Where |
|---|---|---|
| Sample rate | 31.25 kHz (8 MHz / 256) | sheet 1 (Y2), CS4216 table 3 |
| DSP clock | 10 MHz, 320 cycles a frame | sheet 2 (Y1) |
| Delay memory | 65536 words, 2.097 s | sheet 2 (4464 x 4) |
| EEPROM | 256 x 16 | sheet 3 (93C66, PE high) |
| Codec calibration | 194 frames | CS4216 data sheet |

## Open questions

1. Which firmware is in which units (v1.1 here; V1.20 in the parts list): differences unknown.
2. The expression pedal's pot value (the manual names no pedal): 10K assumed.
3. PEDAL_THERE's sense: settled by the firmware (docs/firmware.md): J4's switch grounds it with no
   plug in; the switch test shows "A" (a pedal connected) only with the line high.
4. The relay output (J1) does nothing in a plugin; not modelled beyond the latch bit.
