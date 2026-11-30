# Sources

Everything here is in the private folder (`private/hr16/`, linked as `machines/hr16/private`); the
repo holds only these paths. The HR-16:B (machines/hr16b) uses the same sources.

## ROMs

Found by SHA1 in the user's ROM folder; MAME's names. None is in the repo, and nothing here says
where to get one.

| File | Whose dump | Size | CRC32 | SHA1 |
|---|---|---|---|---|
| `hr16-v2.0.bin` | MAME set hr16 (BIOS v200): HR-16 firmware v2.00, U11, 27C256 as read (A0-A7 reversed) | 32,768 | a3fcba12 | 4c94be7e94e5a1d86443571cd4d375158a6e7b65 |
| `2-19-0256-v109.u11` | MAME set hr16 (BIOS v109): v1.09 | 32,768 | a9bdbf20 | 229b4230c7b5380efbfd42fa95645723d3fd6d55 |
| `2-19-0256-v107.u11` | MAME set hr16 (BIOS v107): v1.07 | 32,768 | 2582b6a2 | f1f135335578c938be63b37ed207e82b7a0e13be |
| `hr16-v1.06.bin` | MAME set hr16 (BIOS v106): v1.06 | 32,768 | f0cdb899 | f21cd87af15ad5a0bfec992e38131c4f4e4c5102 |
| `2-27-0004.u16` | MAME set hr16: sound mask ROM U16 | 524,288 | 8e103536 | 092e1cf649fbef171cfaf91e20707d89998b7a1e |
| `2-27-0003.u15` | MAME set hr16: sound mask ROM U15 | 524,288 | 82e9b78c | 89728cb38ae172b5e347a03018617c94a087dce0 |
| `2-19-0256-v200.u11` | MAME set hr16b: HR-16:B firmware v2.00 | 32,768 | 19cf0fce | f8b3786b32d68e3627a654b8b3916befbe9bc540 |
| `2-27-0008.u16` | MAME set hr16b: sound mask ROM U16 | 524,288 | 11ca930e | 2f57fdd02f9b2146a551370a74cab1fa800145ab |
| `2-27-0007.u15` | MAME set hr16b: sound mask ROM U15 | 524,288 | 319746db | 46b32a3ab2fbad67fb4566f607f578a2e9defd63 |
| `hd44780_a00.bin` | MAME's HD44780 A00 character ROM | 4,096 | e459877c | 65cf075a988cdcbb316b9afdd0529b374a1a65ec |

An older dump of U16 (kept in `private/roms/hr16/archive/`, SHA1
f2319e0323b301312c38d2abfc9f15017de7cf65) differs from MAME's in 13 bytes, all at 64 KB boundaries
(00000h, 30000h-30003h, 50000h-50001h, 70000h-70005h); MAME's runs smoothly through them, the old
one jumps: MAME's is the good read.

## Manuals

| File | What | SHA1 |
|---|---|---|
| `docs/manual/hr16-service-manual.pdf` | HR-16/HR16B Service Manual 1.00 (40 pages: text, block diagrams, parts list, software history, MIDI implementation; no schematic) | 3fcf98a1c384801c9d4beaf81a81ba9467ca1b36 |
| `docs/manual/hr16-service-manual.txt` | its OCR | c84d102ea7296c557b9c7cbe3e30d1c068000630 |
| `docs/manual/hr16-owners-manual.pdf` | HR-16 owner's manual (with the MMT-8's) | 8343133d3eb2b47151fac56ea9d302d7d7215d6d |
| `docs/manual/hr16-owners-manual.txt` | its OCR | 7d0a12388594e12a5236e37436e3481c24479685 |

## Photos

`docs/photos/` and its README (URL, credit, size, SHA1 of each). The panel is measured from
`hr16-top-mess.png` and `hr16-top-afz6533805.jpg` (`tools/panel/measure.py`, `docs/panel.md`), the
rear from `hr16-rear-afz6618034.jpg`; the HR-16:B's colours from `hr16b-top-afz3134517.jpg`.

## Reference recordings

`reference/` and its README (each folder's has the URLs, terms and the SHA1 of every file):

- `reference/kb6/`: KB6's free "Alesis HR-16A" one-shots (56, 48 kHz 24-bit, normalised and trimmed;
  archive SHA1 3896be14921e7040884aaa32210654f41c342a23). Measurement only (its terms bar use in
  plugins).
- `reference/sampleradar/`: the HR-16:B part of MusicRadar SampleRadar's free "493 hardware drum
  machine samples" (61 hits, 21 loops, 44.1 kHz 24-bit, normalised; zip SHA1
  b8dc3dfc436cafd570272c48a1930ca3140276a3).
- `reference/youtube/`: seven videos' audio (Opus, 48 kHz): ei1EJjGN4DE, uP1JhBbkThM, SaUqdbrB2Jw,
  BX9sC6_OEdc, lZgXwkPrVzQ (HR-16), X16M7lvimZo, hjIDqm-Yswo (HR-16:B).

## Code consulted

- MAME `src/mame/alesis/alesis.cpp` and `alesis_a.cpp` (BSD-3-Clause, Sandro Ronco): the ROM sets
  and the DM3AG stub's notes on the sample format. Kept in the session's scratch, not copied.
- MAME's mcs51 core (BSD-3), as `machines/qv/core/i8031.*` ports it (copied into `core/`).
- The old standalone project `~/src/au/hr16` (2026-10-04, our own): the board's map, the DM3AG's
  command and sample format, the key matrix, as worked out there by running the firmware.
