# Lexicon Vortex

Emulation of the Lexicon Vortex audio morphing processor (1994), firmware v1.1: plugin `lx-fx-v`,
an effect (Lemus FX). Not affiliated with Lexicon.

The real firmware runs from reset on an ADSP-2105 (MAME's ADSP-21xx instruction set, ported), with
its 64K words of delay memory, the 93C66 that keeps the registers, the panel's encoders and the
footswitch and pedal inputs (`docs/research.md`). The CS4216's converters and the input and output
stages are modelled from the schematics and the service manual. **Status: beta, 0.1.0 (2026-12-12);
the known gaps and the plan in `docs/improvements.md`.**

## ROM

Needed, not included:

| File | Size | SHA1 | What |
|---|---|---|---|
| `vortex_u5_v1.1.bin` | 64 KB | `c50543fbb67fc8406072f448a7a6b601ea63aa01` | the 27C512 EPROM (U5): firmware v1.1, Lexicon's copyrighted work. The effects, the presets and the panel are the firmware. |

## Artwork

The panel draws no brand marks of its own. Five places take the user's files (SVG or PNG) in
`artwork/vortex/` in the ROM folder, or named `lx-fx-v-<place>` anywhere in it: `maker` (the
Lexicon logo, 29.1 x 10.4 mm), `name` (the VORTEX logo with AUDIO MORPHING PROCESSOR, 37.2 x
31.0 mm), `rear_maker` (the Lexicon logo on the rear, 33.5 x 11.0 mm), `rear_name` (VORTEX over
LEXICON, INC. on the rear, 17.1 x 6.55 mm) and `rear_adapter` (LEXICON in USE LEXICON MSA AC
ADAPTER, 10.2 x 1.75 mm).

## Use

The panel works as the unit's: INPUT, the PARAMETER, VALUE and REGISTER/PRESET knobs (16 detents,
endless: drag or use the mouse wheel), PEDAL/TAP, STORE, CLEAR, A/B and REGISTER/PRESET. REAR turns it
round: the power, the two footswitch jacks (click the tip's switch, right-click the ring's) and the
pedal. `?` lists the computer keys. Buttons held with a right-click stay down through a power-on:
REGISTER/PRESET and A/B for the user diagnostics.

## Code from other projects

- `core/adsp2105.*`, `core/adsp21xx_dasm.*`: MAME's ADSP-21xx core and disassembler (BSD-3-Clause,
  Aaron Giles), ported by `tools/port_adsp2100.py`.
- `core/noise.h`: `machines/qv2`'s.

## Status

- The firmware: every check of the service manual's user diagnostics and power-up tests passes
  (`tools/checks/firmware.cpp`), and the audio tests' levels and response
  (`tools/service/check.py`). Against a real unit (a drum machine through it, preset by preset, on
  YouTube): every fixed echo it shows within 0.2 ms, the level within 0.8 dB on average (2.5 dB
  at worst, 15B), 9B holding its last loop as the unit does. No recording gives the unit's input,
  so there is no like-for-like comparison of the sound (`docs/improvements.md`, "Reference data").
- CPU: under 6 % of a core at 48 kHz, the busiest preset (`docs/improvements.md`, "Budget").
- Known differences: the converters' filters between 0.45 and 0.55 of the sample rate follow the
  data sheet's mask; INPUT's taper and the pedal's track are assumed (audio, 10K); OVL lights during
  the power-up display test, as the parts behave (the service manual says it stays dark).
- Not emulated: the A/B relay output (drawn on the rear, it drives nothing).
