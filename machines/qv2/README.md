# Alesis QuadraVerb 2

Emulation of the Alesis QuadraVerb 2 multi-effects processor (1994), firmware 2.01: plugin
`al-fx-quad2`, an effect (Lemus FX). Not affiliated with Alesis.

The real firmware runs from reset on an 80C31 (MAME's mcs51 core), loading its programs into a model
of Alesis's DSP1 effects processor, decoded in this project from what the firmware writes to it
(`docs/dsp1.md`): 128 instructions a sample, 256K words of delay memory, four LFOs with interpolated
and crossfaded reads. The first time it loads, the unit is reinitialized as the service manual does
it (power up holding PROGRAM, COMPARE and BLOCK left); after that its battery-backed RAM is saved
with the session. The input and output stages and the converters are modelled from the service
manual (`docs/research.md`). **Status: beta, 0.1.0 (2026-12-12); the known gaps and the plan in
`docs/improvements.md`.**

## ROMs

Both are needed, and neither is included:

| File | Size | SHA1 | What |
|---|---|---|---|
| `qv2_v201e.bin` | 128 KB | `daaca3559326aef5af1a0982e35d7c918ec23de2` | the 27C010 EPROM (U2): firmware 2.01, Alesis's copyrighted work. The effects, the programs and the panel are the firmware. |
| `hd44780_a00.bin` | 4 KB | `65cf075a988cdcbb316b9afdd0529b374a1a65ec` | the LCD controller's character ROM, as MAME has it: the display's characters are drawn from it. |

## Artwork

The panel draws no brand marks of its own. Three places take the user's files (SVG or PNG) in
`artwork/qv2/` in the ROM folder, or named `al-fx-quad2-<place>` anywhere in it: `maker` (the Alesis
logo, 23.0 x 4.0 mm), `name` (the QuadraVerb 2 logo, 51.3 x 8.5 mm) and `adat` (the adat OPTICAL
mark, 7.6 x 4.1 mm).

## Use

The panel works as the unit's: the function keys, PAGE and BLOCK, the VALUE/ENTER wheel (drag it or
use the mouse wheel to turn it, click to push it: programs are picked by turning and loaded by
pushing, as a reinitialized unit's DEFERRED selection mode has it), the concentric INPUT LEVEL knobs
(the ring is LEFT, the centre RIGHT) and OUTPUT, POWER; the LCD's routing diagram as the firmware
lights it. REAR turns it round: click the BYPASS or ADVANCE jack for a footswitch press. `?` lists the
computer keys. Keys held with a right-click stay down through POWER on: PROGRAM and BLOCK right for
the service manual's self-test (the two together step to each next test), PROGRAM, COMPARE and BLOCK
left for its reinitialization (every program and setting back to the factory's).

With SYNC on (on the bar, and on by default) we send the unit your DAW's tempo as MIDI clock, so the tap tempo delays follow it.
The real unit ignores small changes, so from 120 BPM you have to go to 122 before the delay moves. A delay you pick while the
clock is running also keeps its own time until the tempo changes, and that's how the unit does it too.

## Code from other projects

- `core/i8031.*`: MAME's mcs51 core (BSD-3-Clause, Steve Ellenoff, Manuel Abadia, Couriersud), as
  `machines/qvgt` ports it (`tools/port_i8031.py`), with an external T0 count added for the data
  wheel.
- `core/resampler.h`, `core/noise.h`: `machines/qvgt`'s.

## Status

- DSP1: every factory preset runs; delays land on the sample, the pitch shifters on their intervals,
  reverbs decay with their damping (`docs/research.md`, "DSP1"). Against a real unit (on firmware
  1.0x) through 87 presets: the level within -0.4 to +0.6 dB, the spectrum within 0.2 dB from 40 Hz
  to 12.7 kHz, for the median preset (`docs/research.md`, "Line 47's video"). Reverb tails match it
  on 13 of 18 reverb presets; Concert Hall, Large Hall, Medium Hall and Vocal Plate ring longer
  there, probably set differently on its firmware.
- CPU: 2-3 % of a core (`docs/improvements.md`, "Budget").
- Not emulated: the optical I/O, the word clock input, the converters' group delay, the DIG.IN flag.
  MIDI program changes are off after a reinitialization, as on the unit (MIDI page 2 turns them on).
