# Sources

Everything here but the ROMs is in the private folder (`private/r100/`, linked as
`machines/r100/private`); the repo holds only these paths.

## ROMs

Found by SHA1 in the user's ROM folder; MAME's names. None is in the repo, and nothing here says
where to get one.

| File | Whose dump | Size | CRC32 | SHA1 |
|---|---|---|---|---|
| `kawai_6p13c.u18` | MAME set r100 (BIOS c): program EPROM U18, revision C | 32,768 | 3d7ed644 | d47d6c866d19390d781287ae7a69962c4503ce8e |
| `kawai_6p14c.u16` | MAME set r100 (BIOS c): program EPROM U16, revision C | 32,768 | 61757eca | 24331ed8d5842d65ad1b2a472fb708e8c5a140c7 |
| `kawai_6p13b.u18` | MAME set r100 (BIOS b): U18, revision B | 32,768 | 53d288a0 | 25d5bcaf4b5146d13c9d75313d3110776dd4e237 |
| `kawai_6p14b.u16` | MAME set r100 (BIOS b): U16, revision B | 32,768 | 777889bb | 30fb93afcc2e8738bcc6f991081f269953e49b15 |
| `kawai_mn234001kaa.u20` | MAME set r100: sound mask ROM U24 (the schematic's U20; KAA, the stock acoustic kit) | 524,288 | aaf1805e | 5894b4cb03e17a5aa8c2b0c9b1b3d9285009a1c3 |
| `hd44780_a00.bin` | MAME's HD44780 A00 character ROM | 4,096 | e459877c | 65cf075a988cdcbb316b9afdd0529b374a1a65ec |

Kawai's two optional kits for the same socket (CP-2 "electronic", ROM code KAB; CP-3
"jazz/fusion", KAC) are not in MAME. Dumps of both exist (KAB SHA1
15a5d3923180ce98f8b6c8ff18b47429e2dd774a, KAC SHA1 36f556ee27744ac3f193adac203f38e6979ac817,
524,288 bytes each); SERVICE fits them. Which is which is checked against va3-FGkqRgs,
which plays the three kits in turn: each kit's stretches fit its own ROM and not the other two.

## Manuals

| File | What | SHA1 |
|---|---|---|
| `docs/manual/r100-service-manual.pdf` | Kawai R-100 Service Manual (issued Oct 1986, 18 pages, scanned: board guide, specifications, semiconductor list, block diagram, schematics of the CPU, SY-100, PA-100, SP-100, PW-100 and CS-100 boards with timing diagrams, board layouts, troubleshooting guide). From polynominal.com (`/Kawai-r-100/kawai-r100-service--manual.pdf`) | e3cef35caf5a74b51cc2ee932a66e0e42461a087 |
| `docs/manual/sm300/p-NN.png` | its pages rendered at 300 dpi (`pdftoppm -r 300`) | |
| `docs/manual/r100-owners-manual.pdf` | R-100 Owner's Manual (92 pages), archive.org item `synthmanual-r-100-owners-manual` | f6dcaf1ac8e9ce7fa345823345a05a6919617108 |
| `docs/manual/r100-owners-manual.txt` | its OCR (archive.org) | e0fb38cef12c5521159522be8cbcdccf2701190f |
| `docs/manual/r100-owners-manual-errata.pdf` | R100 Owner's Manual Errata (4 pages), archive.org item `r-100-owners-manual-errata` | 732a65ed7c0038e5b8c749f06f66d5513d9c19cf |
| `docs/manual/r50-r50e-service-manual.pdf` | Kawai R50 & R50E Service Manual (the cut-down models; same sound engine), archive.org item `kawai-r-50-r-50-e-service-manual` | cd8721d4aae038afa556098ab40e473f2cfd0796 |

## Data sheets

| File | What | SHA1 |
|---|---|---|
| `docs/datasheets/mitsubishi-1989-single-chip-8bit.pdf` | 1989 Mitsubishi Single-Chip 8-Bit Microcomputers data book (bitsavers, archive.org item `bitsavers_mitsubishiSingleChip8BitMicrocomputers_54200624`); the M50734SP/FP is book pages 2-625 to 2-662 | |
| `docs/datasheets/m50734-ocr.txt` | the M50734 section of its OCR | 12e30e4f90b4f762f6bf0cfed712c2575bad9668 |

## Photos

`docs/photos/` and its README (URL, credit, size, SHA1 of each).

## Reference recordings

`reference/youtube/`: the audio of free videos (Opus, as YouTube serves it; `.info.json` beside
each): GmokQA0A7cE and u19EKW4UNs8 (an R-100 with the CP-2 electronic kit: every sound one at a
time, and patterns), jbr9KAT-Lik (a tour: the stock kit at 2:25, the electronic kit at 3:03, the
individual outputs at 7:45), va3-FGkqRgs (the electronic, jazz and stock kits in turn),
wgPwWYagYQc, hULyNERdSpk, r7Gns8EhL1U, 1EiZHMutltA, wRa2Dk7C2GQ, GBBVZbRrToA (a pitch mod: not a
stock unit). SHA1 of each file:

| Video | SHA1 |
|---|---|
| GmokQA0A7cE | 8b9602efa7e3fa94aa2bbfdbd29be5ab485f8db7 |
| u19EKW4UNs8 | acdf15cfd62790d5a315454611ed4cda6fbe1f1c |
| va3-FGkqRgs | eb6d6795772a1a9db9d2856029c591a2e58a1047 |
| jbr9KAT-Lik | c78af772582c7c2d954e31da94c6dcbde95729bc |
| wgPwWYagYQc | 4ef358ea441ace0362778526f21e79e34e26a65b |
| hULyNERdSpk | 3c7bbda278ba48c4f5b6b7903d2bf98fe8180b3e |
| r7Gns8EhL1U | 8f536173ba006d0a0007e47ab2c741768e508708 |
| 1EiZHMutltA | 26d119aa73ccb1b0cf8a905ce253ad07617e0a7a |
| wRa2Dk7C2GQ | dbcb69508870989d7dc8abd8be686d66a689ca21 |
| GBBVZbRrToA | aa7ba02c2146d2faf2587078e0a446e6e3ac1b09 |

## Code consulted

- MAME (commit 2f06cdd2) `src/mame/kawai/r100.cpp` and `mb63h158.cpp` (skeleton driver and a
  stub, BSD-3-Clause, AJR): the ROM sets, the memory map, the clocks.
- MAME `src/devices/cpu/m6502/` `m6502.cpp`, `m740.cpp`, `m50734.cpp`, `om740.lst`,
  `om6502.lst`, `dm740.lst`, `m6502make.py` (BSD-3-Clause, Olivier Galibert; m50734 AJR): the CPU
  core, ported (`core/`, `tools/port_m740.py`).
- Kept in `private/r100/reference/mame/`, not copied.

## Reviews

International Musician & Recording World, Nov 1986, "Kawai R-100 Digital Drum Machine" (Tony
Reed); Making Music, May 1987, "Kawai R100 drum machine" (Paul Colbert); both on muzines.co.uk
(articles 11196 and 11419).
