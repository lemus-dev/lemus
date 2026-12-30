# Eventide H3000-SE

Emulation of the Eventide H3000-SE Ultra-Harmonizer (1989), OS 2.16: plugin `ev-fx-3000`, an effect
(Lemus FX). Not affiliated with Eventide.

The real OS runs from reset on the 68A09 (MAME's m6809 core), and it loads the algorithms into the
three TMS32010 signal processors (MAME's tms32010 core) the way the unit does, through the host
interface and each processor's boot PROM. Nobody has dumped those PROMs, so the PELs boot from a
14-word loader we wrote from the manual's description of them (`docs/firmware.md`). The first
time it loads, the unit is reinitialized as the manual does it (FUNCTION held at power-up, then
Yes twice), and after that its battery-backed RAM is saved with the session. The analog side, from the
input receivers to the output drivers, is modelled from the 1989 schematics (drawing 132072 rev M):
the input and output level MDACs, the pre- and de-emphasis, the anti-alias and output filters, the
sample/hold and the converters, the bypass relay and the INPUT LEVELS bars. **Status: beta,
0.1.0 (2026-12-19); the known gaps and the plan are in `docs/improvements.md`.**

## ROMs

The four EPROMs of an H3000-SE on OS 2.16 and the LCD's character ROM. We can't include them
because Eventide still owns the copyright, so you'll need your own dumps.

| File | Size | SHA1 | What |
|---|---|---|---|
| `h3000se_216_rom1.bin` | 64 KB | `dfe9f8f31f1b8292963e61a9769f5c51f64e3594` | SEROM1, the OS 2.16 (U53) |
| `h3000se_216_rom2.bin` | 128 KB | `bd0eba2985a16c1ca0a06b40605aef13594a1f43` | SEROM2, the algorithms |
| `h3000se_216_rom3.bin` | 128 KB | `db6f46e71077e006519b369b5fc0022b67d752a9` | SEROM3, the algorithms and the factory programs |
| `h3000se_216_sv.bin` | 64 KB | `860dc49b35640208736e5c23c718e44abad5259e` | the S-V EPROM, optional: the 106 presets from 700 on (AIR, ANGEL HAIR and the rest), in one of the algorithm sockets |
| `hd44780_a00.bin` | 4 KB | `65cf075a988cdcbb316b9afdd0529b374a1a65ec` | the LCD controller's character ROM, as MAME has it |

Without the S-V EPROM everything else works the same, and programs 700 on are empty.

## Artwork

The panel has no brand marks of its own. Three places take your own files (SVG or PNG) in
`artwork/h3000/` in the ROM folder, or named `ev-fx-3000-<place>` anywhere in it:

- **maker** - the Eventide logo, 36.7 x 7.9 mm.
- **model** - the "H3000 SE" mark over the LCD, 77.6 x 6.2 mm.
- **name** - "ULTRA-HARMONIZER" under the keypad, 126.3 x 7.9 mm.

## Use

The panel works the way the unit does. Programs load from the keypad (PROGRAM, the number, ENT),
the soft keys answer what the LCD's second line shows, and the knob turns by dragging it or with
the mouse wheel. LEVELS sets the input and output levels, which the unit keeps for every program,
and LINE is the bypass relay (its lamp lit when the unit is in). POWER switches it off, and then
the relay rests and the input goes straight through, as on the unit. Switched on again, it boots in
its own time, and the relay closes when the program is in.

With SYNC on (on the bar, and on by default) we send the unit your DAW's tempo as MIDI clock, and the programs that use a clock
follow it. When the tempo changes, the echoes take about 7 s to get there.

A mono input goes to the left input only, the way a mono cable would. Most of the H3000's
mono-in algorithms (the reverbs, the flangers, Ultra-Tap) read only the left input.

`?` lists the computer keys:

| Key | Does |
|---|---|
| 0-9 . - | the keypad |
| Return | ENT |
| Backspace, Delete | CXL |
| Up, Down | the keypad's arrows |
| Q W E R | the soft keys, left to right |
| P, F, M, L | PROGRAM, FUNCTION, PARAMETER, LEVELS |
| B | LINE (bypass) |
| Left, Right | turn the knob |

## Code from other projects

- `core/m6809/`: MAME's m6809 core (BSD-3-Clause, Nathan Woods), ported by `tools/port_m6809.py`.
- `core/tms32010.*`: MAME's TMS320C1x core (BSD-3-Clause, Tony La Porta), the TMS32010 only.
- `core/resampler.h`, `core/noise.h`: `machines/qvgt`'s.

## Status

- The OS boots, reinitializes and loads every factory program, and the PELs run them in lockstep
  with the brain as the board's timing has it (104 cycles a sample). Pitch shifts land on their
  intervals against a real H3000 D/SE (642 CRYSTAL ECHOES +1195 cents on both, 724 HELL -885 on
  both).
- At the reinitialized levels (-8 dB in and out) a sine at -18 dBFS comes out at -18.0 dBFS.
- Against a real D/SE's drum mixes, ours is as wet on its room programs 213 and 248 (within
  0.2 dB) and 2 dB drier on 230. On guitar, through 22 of the SE's programs, the spectrum is within about 1 dB an octave from 125 Hz
  to 8 kHz on most of them, though the levels spread by up to 7 dB (`docs/improvements.md`).
- CPU: about 14 % of one M5 Max core at 48 kHz, so 0.14 s of work for each second of audio.
- Not emulated: the -10 dBm input jumpers (it runs at the factory's +4), MIDI THRU, and the
  expansion ports later units have on the back.
