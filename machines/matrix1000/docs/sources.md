# Oberheim Matrix-1000: sources

Every document downloaded on 2026-11-27, with its URL and SHA1. Paths are relative to
`private/matrix1000/` (linked as `machines/matrix1000/private` by `tools/link-private.sh`). ROMs are
given by size and hashes only. All downloads are untrusted data. No file came from a
purchase, an account or a request to anyone. Recordings are listed in
`private/matrix1000/reference/youtube/SOURCES.md` (summary in `research.md`, "Reference").

## ROMs

Found by SHA1 in your ROM folder. None is in the repo, and nothing here says where to get one.
The Matrix-1000 is not in MAME. The OS dumps are labelled with the EPROM type the unit carries (CAT27256P-17).

| Image | Size | SHA1 | CRC32 | What |
|---|---|---|---|---|
| OS v1.11 | 32768 | 85a880161586c6fcdb52089520acf7667ce48cbb | 0b56bf5c | Oberheim's last OS; the target. Two independent dumps match |
| OS v1.03 | 32768 | d9a554c454e2084bcbb1fdb1372b0dd8bad28dad | 1d263c62 | Oberheim's earlier OS; two dumps match. A later switch |
| Patch ROM C2DB | 65536 | 20f413653f597313766f24d4e369c6b7768b6872 | 63cafe10 | 27C512, patches 200-999. Three dumps match; the dumper's note says black- and white-faced units carry the same image |

| Factory banks 0-1 (m1000_banks01.syx) | 55012 | c77773fdafaad1809cc4603b28cdffd1d9b5e443 | 374e8545 | Optional. Patches 000-199 as a new unit held them: Set Bank 0, 100 single patches (01H), Set Bank 1, 100 more; every checksum valid; named by place ("BNK0: 00") as the firmware's own dump names them |

Not targets: v1.13 (6193076a1477f48161556b070ebe05da85e05cca) and v1.14
(e6302842b50b92c922f7c415310917b80f2053f3) are v1.11 with third-party byte patches (the v1.14
dump's notes list them: VCA 2 setting, VCF frequency update, NRPN, ENV 1 sustain over MIDI); v1.16
(8a5de396975173edb3b05fc90e8ee4b27433f468) and v1.20 (4c39f955e9bed110e25805cf076537634ff1ac7a)
are third-party firmware. For reference only: Matrix-6 v2.13 (8cf86af681c6b01a337e8202b57beb1626ba5372,
MAME `matrix6r` 2.13) and Matrix-6R v2.11 (34a470fc14586922c545f7b5df03d4a9d3d25b45, MAME
`matrix6r` 2.11).

## Circuit

| File | URL | SHA1 | What |
|---|---|---|---|
| docs/schematics/Oberheim Matrix 1000 Schematics (archive.org b).pdf | https://archive.org/details/OberheimMatrix1000Schematics | d5784eb8d5d7e087ae094cf58a630372e37892a2 | Oberheim's factory schematics, 13 sheets, scan with a text layer: line filter (B, "use after serial number 850000"), power supply, front panel, voices 1-6, DAC and S&H, timers, processor and MIDI |
| docs/schematics/Oberheim_Matrix_1000_Schematics (archive.org a).pdf | https://archive.org/details/oberheim_Oberheim_Matrix_1000_Schematics | 2633f4ca1a9a96cae7bc256967f0dfc91421dd87 | A second scan of the same 13 sheets |
| docs/schematics/Oberheim M1000 Schematic Redrawn.pdf | https://www.kiwitechnics.com/downloads/Kiwi-1000/Oberheim%20M1000%20Schematic%20Redrawn.PDF | 31ebd013583f35f13d7e48c42aa170d3c5d5f5a7 | Kiwitechnics' vector redraw of the factory set, 10 sheets, with the address map written in. Checked against the factory sheets part by part (circuit.md) |
| docs/schematics/oberheim_matrix_6_sch.pdf | https://archive.org/details/oberheim_matrix_6_sch | 70ddcefc25585d0e13941f78c678cd6d25909f03 | Matrix-6 schematics (14 sheets): the same voice, clocked from three 3.5 MHz HFOs instead of E |
| docs/cem3396/cem3396_datasheet.pdf | https://github.com/ekosynth/CEM3396 (cem3396_datasheet.pdf) | a17891f81fb61194a56fd9e83822f99668512b0d | Curtis CEM3396 data sheet, preliminary, June 1984, 16 pages: block diagram, specifications 05/15/84, application hints, a six-voice application schematic |
| docs/cem3396/cheetah_ms6_schematic.pdf | https://github.com/ekosynth/CEM3396 (cheetah_ms6_schematic.pdf) | 46b74c56adf8acf82e059395bd4a8ed6965ad36d | Cheetah MS6 schematics, another CEM3396 application |

## Service and manuals

| File | URL | SHA1 | What |
|---|---|---|---|
| docs/service/Oberheim Matrix-6 Service Manual - Preliminary (1986-02).pdf | https://archive.org/details/JL11377 | 55691883e82693e22816b1994e623e1f11a888fc | Part 950060: TUNE, CALIBRATE and its failure codes, DAC zero, HFO adjustment, power supply table, memory voltage |
| docs/service/Oberheim_Matrix-6r_Service_Manual.pdf | https://archive.org/details/Oberheim_Matrix-6r_Service_Manual | 0ef06f33668b578d2fa635be1ea738eccd91f851 | Matrix-6R service manual (scan) |
| docs/manuals/oberheim-matrix-1000-om-2nd-edition-uk-ocr.pdf | https://medias.audiofanzine.com/files/oberheim-matrix-1000-om-2nd-edition-uk-ocr-472950.pdf | 97e1c993cd999d19ba9675da45126dc390346b1e | Owner's manual, 2nd edition, 64 pages, OCR text layer (`.txt` beside it from `pdftotext -layout`): modes, Ext. Funct. (test 0 = calibrate, test 2 = DAC zero), re-initialization, MIDI summary, patch parameter list |
| docs/manuals/Oberheim Matrix-1000 Owner's Manual (1988-07).pdf | https://archive.org/details/JL11364 | e06098abd72db66afeb45cd26d89c288f6dd3e9e | Owner's manual, July 1988 (16-page scan) |

## Firmware

| File | URL | SHA1 | What |
|---|---|---|---|
| docs/mame/matrix6.cpp | https://raw.githubusercontent.com/mamedev/mame/35122a75888f4d6bdf6210bd3b8dbffb3174a700/src/mame/oberheim/matrix6.cpp | 9cccee0dfd5e65f2b2a32ee10e02f214b362c7eb | MAME's Matrix-6/6R driver (BSD-3, no sound): memory map and signal names of the Matrix-6 processor board, for comparison only. The Matrix-1000 board differs (decoder, clocks, no VIA) |

The 6809 core is MAME's, already ported for `machines/xpander` (`core/m6809/`, BSD-3 notice kept).
