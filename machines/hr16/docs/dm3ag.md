# The DM3AG

No data sheet; the service manual (4.0) lists its pins. Decoded from the firmware's writes and the
sample ROMs (and the old standalone project), checked against MAME's stub (`alesis_a.cpp`, one voice,
which agrees on the sample format).

## The command (certain)

STRES (a write to 0000h) restarts the byte count; each STB (0002h) latches a byte; the fifth starts a
voice:

| Byte | Bits | |
|---|---|---|
| 0, 1 | | the start address A19-A12, A11-A4 (sounds start on 16-byte boundaries) |
| 2 | 0-4 | tune 0-31 (16: the sound's own pitch) |
| 3 | 7-4 / 3-0 | level: exponent (0 loudest) / mantissa |
| 4 | 7-5 | pan 0-6 (0 hard right: the firmware's labels 3> 2> 1> <> <1 <2 <3) |
| 4 | 4 | 1 OUT 1, 0 OUT 2 |
| 4 | 3-0 | the voice (16) |

The firmware silences a voice with level F8h. A19 picks the mask ROM (U16 0-7FFFFh, U15 80000h-;
SM 4.1).

## Samples (certain)

Signed bytes. A sound starts at full scale (byte << 8); a single 80h halves the scale (an 8-bit
mantissa with a falling exponent: every sound has a handful); three or more 80h end it. The HR-16's
ROMs hold 50 sounds by this (49 the firmware names and the click), the HR-16:B's 47.

## Guesses (docs/improvements.md)

- The frame: 128 clocks of 6 MHz (16 voices x 8) would be 46,875 Hz; unit 1 plays at 47,210 Hz, which
  the model takes (`kFrameRate`).
- Tune: the read pointer steps (tune + 16) / 32 bytes a frame, no interpolation (OM: "32 increments
  over an octave and a half"; Music Technology, Sep 1987: up about a fifth, down about an octave).
- Level: mantissa / 16 x 2^-exponent.
- Pan: the far side 14.1 dB down at pan 1 (unit 1), 7.0 dB at pan 2 (a guess), off at the ends.
- Polarity: the output is inverted against the samples (both units).
- The mix: the voices summed into the 18-bit output with two bits of headroom, saturating.
- The output order to the 4052: OUT 1 L, OUT 1 R, OUT 2 L, OUT 2 R, a quarter frame each.
