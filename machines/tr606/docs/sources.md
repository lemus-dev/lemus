# TR-606: sources

What the TR-606 emulation is built and checked against. The files themselves are private
(`private/tr606/`, never in this repo). Every download went into its own empty directory and was
checked before it was copied in. Nothing from a download was run. Fetched 2026-11-27 unless dated
otherwise.

## The ROM

`d650c-128.ic4`, the NEC uPD650C-128 CPU's 2048-byte mask ROM, the image in MAME's `tr606` set
(MAME's `roland_tr606.cpp`, which dates the unit early 1982). SHA1
ae605ce2b95adc2e0bacde3cd7ed0f39ac88b981, CRC32 eee88f80. MAME's driver is a skeleton (CPU and
clock only, "TODO: everything"), so the I/O map is this project's own (`docs/firmware.md`).

## Documents

Paths are under `private/tr606/docs/`.

| # | Source | URL(s) | Local copy | SHA1 |
|---|---|---|---|---|
| S1 | Roland, *TR-606 Service Notes*, First Edition, 6 Jan 1982; this printing lists engineering changes to S/N 159500 and the R-C networks from S/N 161000. 8 A3 pages, 600 dpi | https://archive.org/download/RolandTR606ServiceNotesJAN.61982600Dpi_201608/Roland%20TR606%20Service%20Notes%20JAN.6%2C%201982%28600%20dpi%29.pdf | `tr606-service-notes.pdf` | 17e5333abe6df026674fd3d415e8d1870600dbd6 |
| S1t | archive.org's OCR text of S1 (text search only; values are read from the page images) | same item, `..._djvu.txt` | `tr606-service-notes.txt` | d3c08c09ade5ce474b27ad4aab1a368c3b4dfb17 |
| S1p | S1 pages 1-8 rendered at 300 dpi (`pdftoppm -r 300`), 4961x3508 | derived from S1 | `schematic/sn-p-1.png` ... `sn-p-8.png` | p1 ad935f08d11c8dd091dd25ce2e5f812ade8e76e3, p2 fc1218466f50ad5918394857e64c0fe6bf563f17, p3 8fcca5004eff11f2875e191c0c5af1f48fea8600, p4 5e19c1ba878965e09619781bd29af0ecca6b4034, p5 3eb73495fe5a9206d4a0eaa9b726af8522491f11, p6 c5612cfbc64701e5f53017eb29f5a387364fef69, p7 1e30cabdc724bcf5231a41b979655a96e5d1b71d, p8 8015205c673f5ccc75e1ceb11a06064f8f3f920d |
| S1c | Crops of S1p (per voice and block) | derived from S1p | `schematic/crops/*.png` | |
| S2 | A second, independent scan of the same service notes (7 A4 pages, lower resolution), for checking hard-to-read values | https://archive.org/download/roland_Roland_TR606/Roland_TR606.pdf | `tr606-roland-archive-item.pdf` | 81c58cb5a2aea892729b0d0b89a948c8f5b14ff8 |
| S3 | synthfool's schematic scans of the TR-606 (six GIFs, 1200x1500) | https://synthfool.com/docs/Roland/TR_Series/Roland_TR-606_Schematics/ | `schematic/synthfool/roland.TR-606.schem-1.gif` ... `-6.gif` | 1 be45e795932d6988ac944476cd376b467e660d1a, 2 14d4c6e90d1984e95dd98385d9b4c70890167552, 3 ec5d0a3d56879959f94b2781c65d4f6d2dba90c0, 4 d80efd7b1bfffa6b0de1f3bcb2fdb5471970b43b, 5 d2944007e607fcbf13f2960ef63d7c58347e45eb, 6 f1e02f60617456755ac09942213d57a324776c68 |
| S4 | Roland, *TR-606 Owner's Manual* (Roland's own scan, 48 pages) | https://cdn.roland.com/assets/media/pdf/TR-606_OM.pdf | `tr606-owners-manual.pdf` | 29a0a88aa59814e25c353a205c9c963e8b8c8257 |
| S4t | OCR text of an owner's manual scan (text search only) | https://archive.org/download/manual_TR606_OM_ROLAND_EN/TR606_OM_ROLAND_EN_djvu.txt | `tr606-owners-manual.txt` | ce900f9deacd44ccb9e83fc8ab9aca654f0b1a32 |
| S5 | synthfool's copy of the owner's manual (44 pages) | https://synthfool.com/docs/Roland/TR_Series/Roland%20TR-606%20Owners%20Manual.pdf | `tr606-owners-manual-synthfool.pdf` | 5f97dd897a67962c17a52f30e214744e8528ba0d |
| S6 | Roland, "Roland Engineering: Exploring the TR-06" (2023 article; facts about the original: the TEMPO knob sets the open hi-hat's length, even when synced) | https://articles.roland.com/?p=9258 | (web page, not kept) | |
| S7 | MAME `src/mame/roland/roland_tr606.cpp` (BSD-3-Clause, hap): CPU type, clock (LC, TI S74230, 2.2 us) and the ROM set | https://github.com/mamedev/mame/blob/master/src/mame/roland/roland_tr606.cpp | `../reference/mame/roland_tr606.cpp` | |

## Reference recordings

Recordings of real units are listed, with whose they are, their terms and every file's SHA1, in
`private/tr606/reference/real606/index.md` and `index.json`.
