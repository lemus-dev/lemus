# The PCM chips

Two Mitsubishi M60009 (AGU, DGU), undecoded: what they do is read from what the firmware writes to
them (`docs/firmware.md`, "PCM chips") and from recordings of real units. `core/pcm.h` is the model.

## Frame and slots

A frame is 160 clocks of 5 MHz: 32 us, 31,250 Hz. Its ten DAC slots, 3.2 us apart, go R, OUTPUT
1-8, L (the service manual's timing diagram, p. 6). Measured on GmokQA0A7cE: BD1 at 31,270 Hz, SD1
at 31,240 Hz.

## Samples

12-bit words, two bytes little-endian: bit 11 the sign, bits 10-0 the magnitude's log2 in 1/128
octave steps, 2^((w & 7FFh) / 128) (16 octaves; the chip's linear value is up to 65,280). Fitted to
the recordings' hits (docs/research.md, "Evidence for the format"): residual 0.7-2.4 % on the drums,
against 7-15 % for the floating-point reading first taken (bits 10-8 an exponent, 7-0 a mantissa
with a hidden bit), which made every drum decay 6 dB too slowly by 100 ms. The output is inverted
against the word's sign.

A voice plays from its start page to its end page (1024 words a page), stepping by its pitch step
(4.12) a frame with no interpolation: the next word is the one under the position.

## Level

The level register is 0-7Fh. The firmware's levels: LEVEL and SENS against the velocity, 6Fh and up
forced to 7Fh, under 10h to silence (`docs/firmware.md`). The model takes it as linear, level / 127.

The evidence, GmokQA0A7cE (an electronic kit, sounds struck one at a time over a range of
velocities): 176 hits matched to their sound and TUNE step (residual under 0.15), each one's level
against its sound's loudest at the same step. They fill 0 to -18 dB, densest from 0 to -4, a few
outliers at -23 to -26 (misfits or another LEVEL). The firmware's floor of 10h is -18.1 dB in a
linear law, where the quietest cluster ends; in a log law at 0.75 dB a step it is -83 dB, and with
the 6Fh clamp a log law leaves nothing between full level and -12.75 dB (16 steps), where most of
the hits are. A linear law's clamp leaves a gap of 1.25 dB below full level; the recording has hits
at -0.3 to -1.1 dB there (repeated hits agree within 0.07 dB), which no law with the clamp gives:
a limiter in the recording's chain, or something the chips do that isn't known. Waits on data: hits
at known LEVEL and velocity.

## Pan

The pan nibble, 1-15 for -7..+7 (left to right), centre 8. Each side's gain, measured from one sound
swept across in YouTube jbr9KAT-Lik (410-416 s, out and back: every step within 0.3 dB of the other
pass), in dB against hard toward that side:

| Steps toward the side | -7 | -6 | -5 | -4 | -3 | -2 | -1 | 0 | +1 | +2 | +3 | +4 | +5 | +6 | +7 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Gain (dB) | off | -20.38 | -10.48 | -7.43 | -5.44 | -3.97 | -2.92 | -2.14 | -1.83 | -1.46 | -1.25 | -0.95 | -0.65 | -0.28 | 0 |

Hard toward a side is taken as the chip's full gain, so a centred sound is 2.14 dB under it on each
side. Which way the sweep went isn't known, so the table is taken as the same for both sides.

## Routing

Register +0 bit 3 sends the voice to the stereo mix (STEREO), bit 2 to its own OUTPUT (INDIV); the
sound's OUTPUT setting gives BOTH (both bits), STEREO or INDIV. A sound plays on voice (sound mod 8), its pad's place in any group (DCE0), so OUTPUT n carries pad n's sounds; a new hit on a pad cuts the last.
