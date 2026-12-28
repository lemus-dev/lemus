# E-mu Proteus/1 XR: research

Target: the Proteus/1 XR (model 9010 with the XR's 32 K x 8 RAMs), firmware v2.30, the stock
4 MB Pop/Rock wave ROMs, and the ProtoLogic expansion's 4 MB (InVision; words 0x200000 on, MAME's
`proteusxrpl`) if the user has it: v2.30 is the program of a unit with it fitted and lists its 70
instruments (126-195) and presets (384-511) either way. MIDI's bank select takes 0-2 only, so 384-511
come up by DATA. The plain Proteus/1 (v2.05, 8 K x 8 RAMs) runs the same
waves and could be a switch later.

Page references: SCH = proteus1_schematics.pdf page, TM = tech_manual.pdf page, OM =
proteus_manual.pdf page.

## CPU and memory

Facts:
- MC68000P10 at 10 MHz, from a 40 MHz crystal (Y1) divided in LSI #2 (IC367), which also makes
  20 MHz, 2.5 MHz and 500 kHz, the chip selects and the interrupt acknowledge (TM 46, SCH 2).
- Program: two 27512 EPROMs, IC37 (low bytes) and IC38 (high bytes), 64 K words (TM 45, SCH 4).
- RAM: two 32 K x 8 SRAMs (IC27, IC28) on the XR, battery-backed by a DS1210 and a 3 V lithium
  cell (TM 45, SCH 4). The plain Proteus/1 has two 6264s.
- Interrupts: the MFP's IRQ drives IPL0 only, so it is level 1; VPA is tied high, so the MFP
  supplies the vector (SCH 4).
- MAME's map for the XR: 000000 program, 400001 and b00001 latches written by the firmware,
  500009 + 2 x voice per-voice output/pan byte, 700000 LCD, 800000 sound chip, 900000 MFP,
  a00000 volume pot strobe, c00001 jack sense, d00000 factory serial ACIA, ff0000 RAM (64 KB).

Recommendation: Moira (MIT) for the 68000, cycle-exact; map as MAME does and confirm each address
by running the firmware (which latch drives the LEDs and LCD angle).

## MC68901 MFP (IC21)

Facts (SCH 5, TM 46):
- Clock 2.5 MHz on XTAL1 (+C2.5M); timers count 2.5 MHz through their prescalers. MAME notes
  timer D at /100 with data 25 gives the firmware's 1 kHz tick.
- GPIP: GP0 MASTER, GP1 EDIT, GP2 CURSOR, GP3 ENTER (momentary switches to ground, 470 ohm
  series); GP4 the data entry knob's debounced pulse (-DBREB, a 74HCT221 one-shot, 10 us from
  0.01 uF and 100 k) that interrupts; GP5 and GP6 the knob's two phases (GP6 = -REB, which also
  fires the one-shot); GP7 through 10 k to the factory "NMI" switch SW1.
- Timer B input (TBI) from the volume pot's one-shot (74HCT221, C41 0.1 uF, R59 2 k + RT1
  50 k): MAME reads it in pulse-width mode at /50. Width 0.7 RC: 0.14-3.6 ms, 7-182 counts.
- USART: MIDI in (PC900) and out; RC and TC from LSI #2's 500 kHz, x16 mode = 31,250 baud.

Recommendation: write the MFP from the data sheet (timers in delay, pulse-width and event modes,
the interrupt controller with in-service bits and both end-of-interrupt modes, the USART).

## Panel

Facts (SCH 5, TM 46, OM):
- Four buttons: MASTER, EDIT, ENTER, CURSOR; a detented quadrature data entry knob; a VOLUME pot
  read through timer B; a 2 x 16 character LCD; four LEDs on a 74HCT273 latch (IC46): QA MASTER,
  QB EDIT, QC ENTER, QD MIDI. QE-QH drive an R-2R ladder (R86 3.9 k, R85 7.5 k, R84 15 k, R79 30 k)
  to the LCD's contrast pin: the Master menu's VIEWING ANGLE (+7 to -8).
- POWER switch on the left of the front panel (TM 4). Power-up with MASTER and EDIT held enters the
  diagnostics; diagnostic 13 initialises (TM 29-30).
- The LCD is an HD44780 module (MAME), 2 x 16, 5 x 8 dots.

Recommendation: the panel as measured from a straight-on photo; LEDs and the viewing angle from the
latch; MASTER + EDIT held at POWER on reaches the diagnostics.

## Sound chip (LSI #1, IC357)

Facts:
- 32 voices, a 16-bit word per sample, four banks of 1 M words in two ROMs each (high and low
  bytes); output rate 39,062.5 Hz = 20 MHz / (32 voices x 16 cycles) (MAME, from the firmware's
  test-tone pitches).
- MAME's model (BSD-3), read from the firmware and E-mu's patent US 5,111,727: per-voice
  registers (address, signed 18-bit pitch with 12 fraction bits, envelope target/rate/mode, loop
  start, NOT loop end, a ROM read port); 7-point interpolation with the patent's Table 1 kernel
  for tone 0 and designed kernels for tones 1-5; a 12-bit float level (3-bit exponent, 9-bit
  mantissa, 0x200 per 6 dB); a pan byte per voice (bits 5-4 output pair, bits 3-0 position).
- Marked as inferred there: the envelope's slew, the pan law (linear), the mix's scaling into the
  DACs, tones 1-7's kernels.
- The dumper says the IC357 and IC367 models come from watching the program ROM, not die images:
  not a 1:1 sonic clone.

Recommendation: port MAME's model as it is, split per output pair into the six DACs; the inferred
parts are accuracy items against the recordings.

## DACs and outputs

Facts (SCH 2-3, TM 47-48):
- Six Burr-Brown PCM56P 16-bit DACs (IC7-IC12), one per output channel, loaded serially by
  LSI #2 through a 74HCT138; no deglitcher (the PCM56 holds its output: a zero-order hold).
  +-5 V analog supplies from 7805/7905.
- Each channel: 13.3 k / 13.3 k divider (gain 0.5), 2200 pF to ground, then a unity Sallen-Key
  (5.36 k, 5.11 k, 0.01 uF to the output, 220 pF to ground) on a 5532: a 3-pole 0.5 dB Chebyshev.
  Computed: flat within 0.1 dB to 12 kHz, -0.9 dB at 15 kHz, -3 dB at 18.0 kHz, -22 dB at 39 kHz.
- Sub 1 (A) and Sub 2 (B) outputs come straight from the filter through 100 ohm. The main
  outputs go through an inverting summer (10 k / 10 k, 100 pF: a pole at 159 kHz) that also sums
  the sub jacks' ring returns: the mains are inverted against the subs.
- Plug sensing on the sub jacks (IC14, read at c00001): presets routed to an empty sub jack play
  from the mains (TM 46). The main jacks: left alone gives L+R (mono) through IC51's summer.
- PCM56P full scale +-3 V, so +-1.5 V at the jacks.

Recommendation: per channel, the DAC word held for a sample, the 3-pole filter solved exactly for
a held input at 4x the chip's rate, then resampled to the host's; mains inverted. The sub jacks
plugged when the host enables their buses.

## MIDI

Facts: MFP USART at 31,250 baud; MIDI in, out and thru (SCH 5). The XR answers SysEx with E-mu's
ID 0x18 (OM 5873+).

Recommendation: host MIDI paced into the USART a byte at a time once the firmware has read the
last; SysEx not starting F0 18 dropped (Logic's tuning at each Play).

## References

- Dry recordings: polynominal's preset clips and factory demo; Synthmania's demo; YouTube.
- MAME as an oracle shares this decode, so it checks our port, not the chip.

## Constants

| What | Value | From |
|---|---|---|
| Crystal | 40 MHz | SCH 2 |
| CPU clock | 10 MHz | SCH 2 |
| MFP clock | 2.5 MHz | SCH 5 |
| MIDI clock | 500 kHz, x16 | SCH 5, MAME |
| Sound chip clock | 20 MHz | SCH 2 |
| Output rate | 39,062.5 Hz | MAME, firmware |
| DAC | PCM56P, 16 bit, +-3 V | SCH 2, data sheet |
| Filter | R 13.3 k/13.3 k, C 2200 p; R 5.36 k, 5.11 k; C 0.01 u, 220 p | SCH 3 |
| Output level | +-1.5 V full scale | computed |

## What running the firmware showed

- **Boot.** The v2.30 program comes up in about 2.3 s: "Proteus/1+I XR" and "1990 E-mu v2.30"
  typed out, then the preset screen. A blank battery RAM boots too, with every channel at volume 0
  and no sound: a real unit leaves the factory initialized, so a new instance runs the diagnostics'
  13 Initialize first (MASTER + EDIT held at power-on, the knob to 13, ENTER, ENTER for "Yes";
  about 0.1 s of firmware time), as a technician would. After it: channel 1 on 000 Stereo Piano,
  volume 127, MIDI MODE Omni, VIEWING ANGLE -5, user presets 064-127 "--Default--".
- **LEDs.** The latch at B00001 (not 400001): bits 0-3 MASTER, EDIT, ENTER, MIDI, a 0 lights one
  (the MIDI LED blinks on each byte); bits 4-7 the LCD's R-2R ladder, VIEWING ANGLE + 8. The
  firmware keeps a copy of the latch in RAM and writes it every pass; after Initialize the copy
  holds 8 (angle 0) while the setting reads -5, until the page is edited (the firmware's own
  mismatch, kept). 400001 is written 0D each pass (09 in one routine at 0x3182): nothing on the
  sheets found for it yet.
- **DATA knob.** GP4 (-DBREB) interrupts on its falling edge (AER bit 4 clear, IERB bit 6); the
  handler (0x23F2) reads GP5: phase B low is a step up, high a step down, and masks its own
  interrupt. A poll (0x2424, from a timer at about 1.7 kHz) shifts GP4-GP6 into a history word and
  only when all three lines have read idle for four polls does it act on the step and unmask the
  interrupt, so detents closer than about 3 ms merge. The step is shifted left by a speed byte
  (0xF98F, set to 0x24 after each step and decaying): fast turns step by 4.
- **VOLUME.** Timer B in pulse-width mode (TBCR 0x0C, /50 = 50 kHz) counts down from 0xFF while
  TBI is high; the firmware reads TBDR every ~20 ms and restarts the one-shot with a read of
  A00000. Fully clockwise reads 0x49: 182 counts, 3.64 ms, as 0.7 x 52 k x 0.1 uF gives.
- **Jacks.** C00001 bits 0-3 read 1 for a plug (SubA L, SubA R, SubB L, SubB R). The voice
  routine (0x38BC) sends a voice routed to Sub 1 to MAIN when bits 0-1 are both 0, Sub 2 when bits
  2-3 are; the diagnostics' audio page (0x7850) prints the four bits.
- **MFP set-up.** VR 0x48 (vectors 0x40-0x4F, software end of interrupt), DDR 0 (all inputs),
  AER 0x08 (TBI high = active), timer C /100 count 15 (1.67 kHz) and D /100 count 25 (1 kHz), UCR
  0x88 (/16, 8 bits, 1 stop), IERA 0x9C (GP7, receive full and error, transmit empty), IERB 0x70
  (GP4, timers C and D).

## Open questions

1. What 400001 drives.
2. How the chip scales the 32-voice sum into each 16-bit DAC (MAME: >> 6 after the pan weights)
   and whether it clips or wraps. The level standard is met with it; the real unit's headroom
   against recordings decides.
3. The pan law and the envelope slew (inferred in MAME): against the recordings.
4. The volume pot's taper (RT1 50 k, taken as linear) and how the firmware maps the count.
