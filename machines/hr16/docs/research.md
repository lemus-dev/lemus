# Alesis HR-16 and HR-16:B: research

The HR-16 (1987, grey) and the HR-16:B (1989, black, another sound set) are one board: an 80C31
running the firmware, the DM3AG sample-player ASIC reading two 512 KB mask ROMs, one PCM54HP DAC
shared by four outputs through a CD4052, and per output a filter and buffer (service manual 1.00,
sections 1-5). The two models differ in the EPROM, the mask ROMs and the case colour.

Sources are listed in `sources.md`. "SM" is the service manual (HR-16/HR16B Service Manual 1.00),
"OM" the owner's manual.

## Target

The AQ main board (SM 1.1: A, CA, AQ; the SM's designators are AQ's). The revisions differ in reset,
RF and MIDI fixes (SM 7.x); none of the updates touches the audio path except 7.10 (the PCM54's
linearity) and 7.19 (the VOLUME slider's wiring). HR-16 firmware v2.00 (MAME's hr16 BIOS v200, the
newest dumped; v1.09, v1.07 and v1.06 also run), HR-16:B v2.00 (MAME's hr16b, the only one dumped;
the SM's parts list names v2.02, and the history in SM 10.0 runs to 2.03, neither dumped).

## Blocks

### 80C31 and the board

- Facts: 12 MHz ceramic resonator Z1 (parts list), so 1 MHz machine cycles. EPROM U11 (27C256), SRAM
  U12 (32K x 8, battery-backed), 74HC138 U13 for the write latches, U14 (74HC574) the key columns,
  U23 the LEDs (SM 3.2, 3.3). The program EPROM has A0-A7 in reverse order: the firmware only
  makes sense descrambled (as on the QuadraVerb).
- Running the firmware (tools/seq, `--io`): writes below 8000h go to 0000h (DM3AG STRES), 0002h
  (STB), 0004h (LEDs), 0006h/0007h (LCD instruction/data), 0008h (key columns); reads below 8000h
  return the key rows. The SM says U13 decodes A8-A10; the firmware writes on A1-A3, so that is
  what the model decodes (`docs/firmware.md`).
- Recommendation: MAME's mcs51 core (BSD-3) as `machines/qv/core/i8031.*` ports it, with the
  board around it. Battery RAM in the state.

### DM3AG

- Facts: SM 4.0 gives pins only: MD0-7 data in, CLOCK (6 MHz in the HR-16), DAC0-DAC16 out, A0-A19
  and D0-D7 to the mask ROMs, SNH0/SNH1 (the sample-and-hold select), SNHIN (its inhibit),
  STRES/STB (strobes). Mask ROM select: A19 through Q15 (SM 4.1).
- MAME (`src/mame/alesis/alesis_a.cpp`, BSD-3): one voice at 48 kHz, flagged MACHINE_NO_SOUND. Its
  note on the sample format (a single 80h shifts the scale) agrees with what the ROMs show.
- Decoded from the firmware and the ROMs (`docs/dm3ag.md`): the five-byte command, the sample
  format, the end marker. Not decodable from the firmware: the frame rate, the tune law, the level
  law, the pan law, the mix's headroom.
- Recommendation: the five-byte command and sample format as decoded; frame = 128 clocks of 6 MHz
  (16 voices x 8 clocks, 46,875 Hz); tune steps the read pointer by (tune + 16)/32 a frame with no
  interpolation (OM: "32 increments over an octave and a half"; Music Technology Sep 1987: "up
  about a fifth and down about an octave" in substance); level = mantissa/16 x 2^-exponent; pan in
  6 dB steps on the far side; two bits of headroom. Each to be checked against recordings.

### DAC, the 4052 and the hold capacitors

- Facts: PCM54HP (U18), 16 bits; the DM3AG's output is 18 bits, the two extra LSBs through a binary
  weighted network (R63 300K, R73/R74 100K, R75 100 ohm) (SM 5.1). R90 trims the PCM54's MSB
  (SM 6.3: a DAC out of adjustment "buzzes", most at the end of a sound). The DAC's output goes
  through R68 (470 ohm) to the CD4052 (U19), which the ASIC switches between OUT 1 L/R and OUT 2
  L/R; "stereo panning is achieved by sending the same signal to the left and right sides
  separately" (SM 5.1).
- Not public: the board's schematic (searched 2026-11-28: the SM refers to one; no copy found).
  The hold capacitors' value isn't named in the text. The parts list has four 1000 pF film
  capacitors (C48, C49, C57, C58) and four 0.022 uF (C26-C29) that could be them.
- Recommendation: each output's hold capacitor charges toward the DAC's output in its quarter of
  the frame (an RC through R68 and the switch); its share of the step is a parameter
  (`core/analog.h`, `holdCharge`), 0.955 for 1000 pF (time constant about 0.7 us against about
  2.3 us of slot after the DAC settles). If C26-C29 (22 nF) were the hold capacitors the share
  would be about 0.15 and the unit dull above 1.5 kHz, which no recording suggests. To be fitted
  against recordings.

### Output filters

- Facts: "Each output section (1/4 of U20, 1/4 of U21, and misc. resistors and capacitors) serves
  the dual purposes of filtering and buffering (with a little gain added in)" (SM 5.1). U20/U21:
  TL084 (LF347). OUT 1 then goes through the VOLUME slider (J11) to the jacks.
- Parts list counts that come in fours or eights: R55-R62 5.6K (8), 2,200 pF film (8: C30, C31, C34,
  C41, C42, C44-C46), R64/R67/R69/R72 1K and R65/R66/R70/R71 2K (4 each), C26-C29 0.022 uF (4),
  C48/C49/C57/C58 1000 pF (4).
- Recommendation: per output a follower on the hold capacitor (one TL084 section) and an
  equal-component Sallen-Key low-pass (5.6K, 5.6K, 2,200 pF, 2,200 pF) with gain 1 + 1K/2K = 1.5:
  f0 = 12.9 kHz, Q = 0.67. An inference from the counts, flagged as such; the fit against
  recordings decides.

### VOLUME and the jacks

- Facts: VOLUME acts on OUT 1 only (OM p.8). A 10K linear stereo slide pot (parts list "10KB SLIDE
  POT STER"). "If only one side of an output is connected, the stereo mix assigned on that stereo
  output becomes a mono mix on that single output" (OM p.4).
- Recommendation: the wiper straight to the jack (no load modelled); a mono main bus takes (L+R)/2.

### Panel, keys, pads, slider

- Facts: key matrix, six columns driven low by U14, rows read through U22 (SM 3.3). Pads are
  switches in columns 4 and 5; one piezo under the pads, its peak read once a pad is seen (SM 5.2).
  The data slider and the piezo are read by successive approximation: P1 drives an 8-bit DAC
  through an inverting buffer, P3.4 and P3.5 read the comparators (SM 5.2). The firmware ignores a
  slider reading that jumps too far.
- Recommendation: as the old standalone project had it (`~/src/au/hr16`, worked out by running the
  firmware): key = column x 8 + row.

### LCD

- Facts: 2 x 16 character LCD on an HD44780 (the firmware's instruction writes). Its font is the
  controller's A00 character ROM.
- Recommendation: drawn from MAME's hd44780_a00.bin, a required ROM (as every Lemus character LCD).

### MIDI

- Facts: 80C31 UART at 31,250 baud (SM 3.4). The firmware has the drum note map, clock in and out,
  Song Position, program changes, SysEx (v2.00: MIDI/UTIL page 15).
- Recommendation: the host's MIDI as bytes on the line, the UART's bytes out. RECEIVE MIDI DRUM
  NOTES is off after the firmware's first power-on; a new instance is a unit someone has set up
  once, with it turned on from the panel (`PluginProcessor.cpp`, `factoryFor`).

### Tape and footswitch

- Facts: tape out on P3.2, in on P3.3 (SM 5.3-5.5). START/STOP footswitch jack (OM). Where the
  footswitch is read isn't in the SM.
- Recommendation: not emulated at first (listed in improvements.md).

## Constants

| Constant | Value | Source |
|---|---|---|
| CPU clock | 12 MHz | parts list Z1 |
| DM3AG clock | 6 MHz | SM 4.0 |
| Frame rate | 46,875 Hz (6 MHz / 128) | inferred (16 voices x 8 clocks); reviews: "47 kHz" |
| Voices | 16 | voice field of the command (4 bits) |
| DAC | PCM54HP, +/-3 V, 16 + 2 bits | SM 5.1, parts list |
| Tune | 32 steps, 16 = original | firmware, OM |
| Pan | 7 positions, 0 = hard right | firmware's labels |
| Output filter | Sallen-Key, 12.9 kHz, Q 0.67, gain 1.5 | inferred from the parts list |
| Hold capacitor share | 0.955 | inferred (1000 pF) |

## Open questions

1. The frame rate: 46,875 Hz exactly? (A recording of a hit against the ROM sample settles it.)
2. The tune law: linear in rate, (tune + 16)/32? Interpolation?
3. The level law and the mix's headroom (where the DAC clips with many loud voices).
4. The pan law.
5. The output stage: which capacitors hold, the filter's corner and Q.
6. The output's polarity (inverted or not).
7. Where the START/STOP footswitch and the tape input are read.
8. The PCM54's MSB error with R90 at its factory setting (the "buzz").
