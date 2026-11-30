# Korg M1: sources

Files kept in the private folder (`private/korgm1/`), never in the repo.

| What | Where from | SHA1 |
|---|---|---|
| M1 service manual (PDF and OCR text) | ManualsLib 695708 and an archive.org scan | see private/korgm1/docs/sources.md |
| M3R service manual and 300 dpi schematic (same chipset; covers the M1 scan's missing CPU/TG half) | archive.org | see private notes |
| M1 owner's manual (PDF) | archive.org | see private notes |
| MAME korgm1.cpp, NEC core (nec/), pit8253, pic8259, i8251, cxd1095 | github.com/mamedev/mame at 17acd58f58484843a40bfcb8956116ab88ee3589 | (git) |
| M1 factory preload (M1_Preload.zip: M1preld.syx, M1preld.mid) | Korg's own factory reload for the M1 | zip dfd8875383943031698af7cc04908ea0508b9684 |

ROMs: MAME's korgm1 set (OS Rev 19) and korgm1p1 set (PCM, tables); SHA1s in `korgm1.cpp`.
