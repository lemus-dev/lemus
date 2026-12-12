# E-mu Proteus/1 XR: the analog outputs (SCH 3)

Transcribed from the schematic set's page 2 of SK116 ("PROTEUS: MixChip, DACs and Outputs", AB106,
rev 0, 890502; `private/docs/img/hi-03.png`, the 220 dpi scan). Part references as printed; the
first output's in full, the other five are the same with their own designators.

## DACs

- Six PCM56P 16-bit DACs, fed serially by LSI #2 from LSI #1's six outputs (MAIN L/R, SUB A L/R,
  SUB B L/R) at 39,062.5 Hz. Each holds its word for the whole sample (no deglitcher on the
  sheet): a zero-order hold. +-3 V full scale (data sheet, voltage output through the internal
  feedback resistor).

## The filter after each DAC

Channel 1 (STEREO/LEFT), with the others' parts in brackets in channel order:

- R46 13.3 k 1 % from the DAC, R38 13.3 k 1 % to ground (R45/R37, R44/R36, R43/R35, R42/R34,
  R41/R33): a divider of 0.5, with C26 2200 pF 5 % to ground at its centre (C25, C24, C23, C22, C21).
- IC4 (5532) as a unity-gain Sallen-Key: R28 5.36 k 1 % (R27, R26, R25, R24, R23), R21 5.11 k 1 %
  (R20, R19, R18, R17, R16), C19 0.01 uF 5 % from their junction to the output (C18, C17, C16, C15,
  C14), C13 220 pF 5 % from the non-inverting input to ground (C12, C11, C10, C9, C8).
- Together a 3-pole low-pass, a 0.5 dB Chebyshev: flat to 12 kHz (+0.04 dB at 10 kHz), -0.94 dB at
  15 kHz, -3.0 dB at 18.0 kHz, -4.4 dB at 19.5 kHz, -22 dB at the sample rate. With the hold's own
  sinc (-3.9 dB at 19.5 kHz) the outputs are -8.3 dB at 19.5 kHz, and the images above it come out
  of the jacks: -22 dB filter plus the sinc at 39 kHz less the image's frequency.

## MAIN

- STEREO/LEFT: IC4 out -> R13 10 k 5 % into IC5 (5532) inverting, R32 10 k 5 % and C30 100 pF
  across it (a pole at 159 kHz: -0.07 dB at 19.5 kHz), out through R7 100 ohm to J6's tip.
- MONO/RIGHT: the same with R12, R22, C20, R56, to J5's tip.
- So MAIN is inverted against the SUB outputs, at unity: +-1.5 V at the jacks for a full-scale
  word (the manual's "+4 dB into 600 ohm" maximum is 1.74 V peak).
- J6 STEREO/LEFT is a switched stereo jack. With nothing in it its tip-normal contact takes the
  left output (after R7) through IC5's other half, an inverter (R30, R29 10 k), and R83 10 k into
  the right summer: MONO/RIGHT then carries left and right summed at unity (the manual: "The Right
  Main output jack serves as a mono output when the left jack is not plugged in"). With
  headphones in J6, its ring carries the right output.

## SUB A, SUB B

- IC3 (SUB A L), and the others' op-amps, straight out through R11 100 ohm (R10, R9, R8) to the
  jack's tip (J4 SUB A LEFT, J3 SUB A RIGHT, J2 SUB B LEFT, J1 SUB B RIGHT): not inverted.
- Each SUB jack is a send and return. Its tip-normal contact (pin 7) goes through R48 10 k 5 %
  (R14, R52, R15) into the MAIN summer of its side: with nothing plugged the send returns into MAIN
  at unity; a plain plug opens the contact; a TRS insert cable returns its ring.
- Pin 6, the jack's sense switch, pulls +JSWX3-6 (R54, R50, R47, R39 10 k to +5 V, R55, R51, R49,
  R40 1 k in series) to the firmware's input at C00001: 1 = a plug (research.md, "Jacks"). L1 to
  the ground bus.

## What this means for the model (core/dacout.cpp, core/machine.cpp)

- Each output is linear from the DAC word to the jack, so it is one kernel from the chip's rate to
  the host's: the hold, the filter's response to it (state-space, RK4 at 1/1024 of a sample), the
  summer's pole on MAIN, band-limited at the host's Nyquist frequency (Kaiser-windowed sinc, 0.5 ms
  either side: 20 chip samples of latency, 0.42 ms). 128 phases with linear interpolation, 66 taps.
- `tools/spice/suite.py` runs `tools/spice/output.cir` (these parts) in ngspice against the model's
  own nodal solve: under 0.001 dB to 90 kHz. `proteusrun --filter` measures the kernel with sines:
  circuit plus hold within 0.1 dB to 18 kHz at 44.1 and 48 kHz.
- The six DAC channels are summed where the circuit sums them: an empty SUB jack's words go into the
  MAIN kernel of its side (the same filter, so summing before it is exact). The SUB kernels run only
  when their buses are on (plugs in).
- A mono MAIN bus is MONO/RIGHT with STEREO/LEFT empty: left plus right.
- Not modelled: the 5532s' own limits (slew 9 V/us, far above +-1.5 V at 20 kHz), output
  impedance (100 ohm), the parts' tolerances (1 % on the filter: up to +-0.3 dB near 18 kHz).
- The hiss: the 13.3 k / 13.3 k source (6.65 k, 10.5 nV/rtHz) and the 5532 (5 nV/rtHz) over the
  filter's 18 kHz, about 1.6 uV rms at each jack (-105 dBFS with the level constant).
