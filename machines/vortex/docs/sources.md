# Sources

What the Vortex emulation is built and checked against. The documents and recordings are private
(`private/`, linked as `machines/vortex/private`); paths below are relative to it. Retrieved
2026-12-03.

## ROMs

Found by SHA1 in your ROM folder. None is in the repo, and nothing here says where to get one.

| File | Whose dump | Size | CRC32 | SHA1 |
|---|---|---|---|---|
| `vortex_u5_v1.1.bin` | Vortex firmware v1.1 (27C512, U5), dumper not credited. No other version is known dumped; the service manual's parts list names V1.20 | 65536 | ec595f22 | c50543fbb67fc8406072f448a7a6b601ea63aa01 |

## Documents (`docs/`)

| File | What | From | SHA1 |
|---|---|---|---|
| `vortex_sm.pdf` | Vortex service manual: specifications, performance verification, power-up and user diagnostics, troubleshooting, theory of operation, parts lists | archive.org item `lexicon_lexicon_vortex_sm` | 88fc29d6e22c78264f88411eff8bdf8162c0a66f |
| `vortex_schematics.pdf` | Main board 022-09904 Rev 0 (10/7/93), sheets 1-4 (codec and I/O, DSP and DRAM, user interface, power), the display board, placement | archive.org item `lexicon_Vortex` | b30bfa3fe1c0865868640557c0cffbf3e0bb0e78 |
| `ug/vortex-ug.pdf` | Owner's manual (multi-language): front panel, presets, parameters, pedal, registers, footswitches | polynominal.com (sample-pack page's user guide) | 36ef09cb53ec645460a1497f34073e78f36003fd |
| `datasheets/ADSP-2100_Users_Manual_3ed_Sep95.pdf` | ADSP-2100 Family User's Manual, 3rd edition (1995): the ADSP-2105's SPORT, autobuffering, timer, boot, registers | bitsavers mirror (`components/analogDevices/dsp/`) | e2f1b7cebf89ff8b5b54348d3cbe9f83f382de76 |
| `datasheets/1994_Crystal_Audio_Databook.pdf` | Crystal Semiconductor Audio Databook 1994 | bitsavers mirror (`components/crystalSemiconductor/_dataBooks/`) | b2d1f82c0bc2583db0d2b1b7c2a2319b42cdbe93 |
| `datasheets/CS4216_DS83F2.pdf` | CS4216 data sheet DS83F2 (pp. 341-380 of the databook) | cut from the databook | e8ad0125f3d70d9e9c30dbb13002dc022e36054c |

Text: `sm/sm_djvu.txt` (archive.org's OCR of the service manual), `ug/plain.txt`,
`datasheets/adsp2100_um.txt`, `datasheets/CS4216.txt` (`pdftotext -layout`).

## Schematic renders (`docs/schem/`)

`pdftoppm -r 300` of the schematics (`s-1.png` to `s-7.png`), the native 400 dpi pages
(`hi-*.png`), overviews (`v*.png`) and crops used here (`c1_*`, `c2_*`, `c3_*`).

## Code

| File | What | From | SHA1 |
|---|---|---|---|
| `reference/mame/adsp2100.cpp` | MAME's ADSP-21xx core (BSD-3-Clause, Aaron Giles) | github.com/mamedev/mame, `src/devices/cpu/adsp2100/`, master | 55fbc52c338c0f658068bd9a6d82c9aeb9f9a7e2 |
| `reference/mame/2100ops.hxx` | its operations | same | 22314e9c92906b78b4ff9167f827a761ab4ee491 |
| `reference/mame/adsp2100.h` | its declarations | same | d064f2c011195e4b5d2415b1e6b9d4205397d136 |
| `reference/mame/2100dasm.cpp`, `.h` | its disassembler | same | bab5a98e568dd1986df429cc7f3ae4ad5b4b7708, 0fcf76221459d7ade5c8067b6d175d2f5abc8678 |

`tools/port_adsp2100.py` turns the first two into `core/adsp2105_ops.inc` and
`core/adsp2105_exec.inc`; `core/adsp21xx_dasm.*` is the disassembler's port.

## Reference recordings

Free recordings of real units, in `reference/recordings/` (a README per folder): YouTube
H3upwxPuhkA (a preset walk), 8U4kXzrMLCM, yjO6z8lzD8A. No free impulse responses of a Vortex were
found.
