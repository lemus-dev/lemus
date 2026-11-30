# Korg M1: research

What the M1 is made of, what each part is known from, and how it is modelled. The decode notes
are in `mde.md` (the effect DSP); the gaps and the plan in `improvements.md`; the sources in
`sources.md`.

## The unit

M1 keyboard (1988), OS Rev 19, the stock 2 M-word PCM. Main board KLM-1266, DAC board KLM-1261,
panel KLM-1262 (service manual). An NEC V50 (uPD70216) at 8 MHz runs the OS from two 64 KB EPROMs;
64 KB of battery-backed RAM; four Korg/Fujitsu custom chips make the sound:

| Block | Part | Known from | Modelled |
|---|---|---|---|
| CPU | NEC V50 (uPD70216) | MAME's NEC core (BSD-3); the V50's own ICU, TCU and SCU from NEC's data | `core/nec`, `core/v50.*`: the OS runs as on the unit |
| Wave addressing | TG I, MB87402 | the OS's register writes | `core/tg.*`: pitch 4.12, start 20.4, loop and end, address bit 20 in the end's top byte |
| Interpolation | TG II, MB87403A | its 32 KB kernel ROM (IC30) | 8 taps from the kernel, 4096 phases |
| Filter and amplifier | VDF I / VDF II, MB87404 x 2 | the OS's writes (cutoff and amplitude ramps, pan) and their 16 KB tables | `core/vdf.*`: the ramps and pan from the OS; the filter a hypothesis (two stages per chip) |
| Effects | MDE, MB87405 | its 128-word programs as the OS builds them, decoded (`mde.md`) | `core/mde.*`: the instruction set, the frame, the router, the output strobes; the LFO and the Overdrive/Distortion unit behavioural |
| Converter | PCM54 with 3-bit gain ranging, uPD4053 sample-and-holds | the DAC board's schematic | `core/dac.h`: the holds and the two Sallen-Key filters per output; the converter's quantisation not |
| Panel | switch matrix on the CXD1095 PIO, lamps on its port C, LCD (HD44780, 40 x 2), ADC | the OS, by pressing each switch position and reading the LCD | `core/board.*`, `plugin/HardwareView.*` |

## Recommendations per block

- **CPU, OS:** done; the OS is the reference for everything the chips are told.
- **TG:** done from the OS and the kernel ROM; checked by pitch against a recording (TubaFlugel C3
  at 130.77 Hz against 130.71).
- **VDF:** the filter's topology needs a dry reference across the cutoff range (KORG Collection
  M1's voices with the effects off).
- **MDE:** the instruction set, the frame and the router are settled; the LFO unit's details and
  the Overdrive/Distortion unit need the same reference (the effects on, one at a time).
- **DAC:** done from the schematic.

## Open questions

1. The VDF's filter: stages, tables 2/3 (they differ between the two chips), the ramp rate.
2. The MDE's LFO: H bits 3 and 4, word 71's value in the flanger, the modulation scale.
3. The MDE's special unit (H 4, 8, C outside an LFO block).
4. Word widths and rounding in the TG, VDF and MDE; the converter's gain ranging.
5. INT and CARD's matrix positions (no card to test with).
