# Sources

The documents and recordings are kept in the private folder (`machines/ry30/private`, i.e.
`private/ry30/`). ROMs are given by whose dump they are and their SHA1, never where to get them.

## ROMs

| File | Chip | Size | CRC32 | SHA1 | Dump |
|---|---|---|---|---|---|
| yamaha_ry30_prog.bin | program EPROM XJ850A0 (DIP32, 1 Mbit), v1.10 '91.03.16 | 131072 | 806fa547 | b7e00547c73b626ba2b775168cacc80ec2b5933b | d-tech (2020) |
| yamaha_ry30_wave_XJ293A00.bin | wave mask ROM XJ293A0 (Hitachi HN62408, DIP42) | 1048576 | af86b7c3 | 896fe53da12590f3f0bbd002f85721bc2c820f8f | d-tech (2020) |
| yamaha_ry30_wave_XJ294B00.bin | wave mask ROM XJ294B0 (DIP42) | 1048576 | 6db60a90 | 54610aabb4b8ad1ccc826665034e7d98671ea1ee | d-tech (2020) |

The version string is in the program ROM ("'91.03.16 [ ver 1.10 ]", shown by the ALL CLEAR screen).
No other program version is known dumped. MAME has no RY30 driver.

## Documents (`private/ry30/docs/`)

| File | What | URL | SHA1 |
|---|---|---|---|
| RY30_owners_manual_archive_synthmanual.pdf | Owner's manual, 1991 (English), 117 pp | https://archive.org/details/synthmanual-yamaha-ry-30-owners-manual | 3b23dbc28f2d361bb6874608795e8e61ce64929a |
| RY30_owners_manual_archive_synthmanual.txt | its OCR text | same item, `_djvu.txt` | 73caf6e96719dcc1bca79afe30f6c8b22a54fbd1 |
| RM50_service_manual_EN.pdf | RM50 service manual (the rack cousin: different board, see research.md) | https://archive.org/details/yamaha-rm50 | 02330d86904d31fac5fd8afae99e1c38b60778d4 |
| RM50_service_manual_EN_djvu.txt | its OCR text | same item | f395e7f6c2cc701062747db7be4feab8722a8055 |
| RM50_waveform_card_IDs.txt | wave card ID list | same item | b5b723f90842369fde6e3a7538905e9a1c9ed12d |

No RY30 service manual is free: the archive.org and ManualsLib RY30 items are owner's manuals; the
one service-manual listing found is paid (not used).

## Photos (`private/ry30/docs/photos/`)

From https://www.polynominal.com/repair/yamaha-ry30/ (a repair blog):

| File | What | SHA1 |
|---|---|---|
| polynominal_yamaha-ry30-open-1600x1200.jpg | main board XI709 "DM" and the panel board, open | 4d150f7b0d73b888b1f507a97eba5fd0cdd407da |
| polynominal_yamaha-ry30-pad-1600x1200.jpg | pad rubber and piezos | 668abb399e91e76946282d5824f5f91dc7c5364e |
| polynominal_yamaha-ry30-pot-1600x1200.jpg | sliders | 35cd3257a7ad57cc318623d1fe60350761e5d32a |
| polynominal_yamaha-ry30-wash2-1600x1200.jpg | top panel, cleaned | 72c85345fba90d45edf6325baacdffb4dcf2bb16 |
| polynominal_yamaha-ry30-battery-replacement-1600x1200.jpg | battery | 1c0ad937ed123d1fd3d54431fc6d3169771e9ee9 |
| polynominal_yamaha-ry30-advertising-1233x1600.jpg | Yamaha advertisement | 06c3cc50a672056bae233a627cb28844b881e4be |
| polynominal_ry30-repair-1076x808.jpg | the unit | 911cff53e4e51e39f40a6743d1ca28d94b5afaf1 |
| polynominal_whatsapp-image-2025-11-18-at-00.10.56-1076x807.jpg | the unit | d889356ec84f7807c680e65b51d5c7a3774b13d2 |

## Reference recordings (`private/ry30/reference/`)

Each folder has a README (whose, what). YouTube audio, lossy.

| Folder | What | URL | SHA1 (as downloaded) |
|---|---|---|---|
| yt-aVtCQr4a-nI | every preset pattern and both demo songs, one unit | https://www.youtube.com/watch?v=aVtCQr4a-nI | 222a842f0a988e99cdf491f656d42492d109f7ea |
| yt-wQKSjtX9Cto | sound test, one unit | https://www.youtube.com/watch?v=wQKSjtX9Cto | 9a18eacec77e63a7e698e641de14c8e11bbb427f |
| yt-ZDdXT_egsXc | review (talking over parts) | https://www.youtube.com/watch?v=ZDdXT_egsXc | 1fbdce346732f538ced3a5d571ee0c159c11be48 |
| yt-5V9nyi2_d1M | menus and basics (LCD screens) | https://www.youtube.com/watch?v=5V9nyi2_d1M | 807ad81d68834f980da3e2ffb3a9ef6b124355fb |

## Sample pack (`private/ry30/reference/polynominal/`)

| File | What | URL | SHA1 |
|---|---|---|---|
| ry30-free.zip | Polynominal's RY30 pack, free edition (fetched 2026-12-16): 49 WAVs named by number, 16-bit 44.1 kHz mono, each one wave through one plain voice, peaks normalised; from an overhauled unit | https://www.polynominal.com/sample-packs/yamaha-Ry30/ | 4b061cd103482106ddc37d0b98ed55ff0f9f7856 |

Its readme forbids sharing it: kept private. The full edition (24-bit, more sounds and velocities)
is paid: not used.

Found and not used: a commercial sample-library track on YouTube.

## Code

- MAME `src/devices/cpu/m6800` (m6800.cpp, m6801.cpp, 6800ops.hxx, 6800dasm.cpp; BSD-3-Clause,
  Aaron Giles), commit in `private/ry30/reference/mame/COMMIT`: the CPU core (via
  `machines/tr707/core/hd6303x.*`, extended to the HD6303Y in `core/hd6303y.*`) and the
  disassembler's opcode table.
