# E-mu Drumulator: sources

Every file is kept in the private folder (`private/drumulator/`, linked as `machines/drumulator/private`).

## ROMs

No MAME set exists. The names are the board's (the IC location after the part number).

| Name | Size | SHA1 | CRC32 | What |
|---|---|---|---|---|
| `drumulator_os_v3.00.12k` | 8192 | `ba412a5eaafbf7a5eacd44954368edda7f8e9aaf` | `8b0ef497` | OS 3.00, 840917, the 2764 at 12K (E-mu's last, with the MIDI IN mode) |
| `drumulator_os_830405.12k` | 8192 | `6616a9865ea82ef9a654bc39c66fd9f2357760d6` | `469aecfb` | the stock OS, 830405 (no MIDI) |
| `32401.1e` | 16384 | `2ec46910571f5474dd7c66b2b0af60c39a90463e` | `ddbbccb7` | sound ROM A, AM92128 mask ROM, date code 8324 |
| `32412.3e` | 16384 | `e109ee600072a41906cb9996df742cd88932272a` | `ebb5d6fd` | sound ROM B, date code 8320 |
| `32403.4e` | 16384 | `aae8551910b37f814552ad5f95dbb6f3838a2b78` | `0cb56bbd` | sound ROM C, date code 8323 |
| `32404.5e` | 16384 | `59c957edb41c6777789e6f27ffefc586af222251` | `30f70081` | sound ROM D, date code 8323 |

The sound ROMs are reads of a unit's factory mask ROMs; each starts with `(C)1982 E-MU`.

## Documents

| File (`private/drumulator/`) | SHA1 | What |
|---|---|---|
| `docs/service_manual.pdf` | `6305fe2e586af40b56a139a0e54983b038bc79c9` | E-mu Systems, *Drumulator Service Manual* version 1.0 (11 April 1983), 87 pages: functions, the external computer interface, theory of operation, test and debug procedures, schematics (Revision 2), signal names, specifications, ECOs, the panel's print (p.73), the pad programmer. archive.org item `emu-drumulator-service-manual`. OCR in `docs/service_manual_ocr.txt` (macOS Vision, `tools/ocr`). |
| `docs/owners_manual.pdf`, `docs/owners_manual.txt` | `2b1a4e6f9d7fbd178ff3d55f2a835ab5264c4bff` | E-mu, *Drumulator Owner's Manual*. archive.org item `manualzilla-id-5988361` (with its OCR text). |
| `docs/midi_guide_v3.pdf`, `docs/midi_guide_v3.txt` | `409c954b46daccab6525ca229c94cd321e7f1f86` | Ohio Sound Labs, *MIDI IN Installation Guide for the EMU Drumulator* (OS 3.00, the MIDI board on 13F). archive.org item `midi-install-guide-emu-drumulator`. |
| `docs/datasheets/amd_1983_analog.pdf` | `a784106feb870bcd249e8091f0bad39e400c8615` | AMD, *1983 Analog and Communications Products Data Book* (bitsavers): Am6072 companding D/A converter, Bell mu-255. |
| `docs/datasheets/pmi_1982_linear.pdf` | `e18bc30aaa17d006cc6fe08fc5dfa6678e079557` | PMI, *1982 Linear Integrated Circuits Product Catalog* (bitsavers): DMX-88 eight-channel demultiplexer. |
| `docs/datasheets/ssm2044.pdf` | `c58343ad22541ea35ac3d436c05fa0c88faeb2be` | PMI/SSM, SSM2044 four-pole voltage-controlled filter data sheet (Electric Druid's copy). |
| `docs/photos/drumulator_front_commons.png` | `493fb5047b558f36d1fe3bd85a54603b73797404` | Wikimedia Commons, *Drumulator Vorderseite.png*, User:Superandi321, CC BY-SA 4.0: the top panel, 2500 x 1900. Measured for `docs/panel.json` (`docs/panel.md`). |
| `docs/photos/drumulator_rear_commons.png` | `430537e065ef111d6351a00ee1465ef24cabad05` | Wikimedia Commons, *Drumulator Hinterseite.png*, same author and licence: the rear. |
| `mame/dmx.cpp`, `mame/dac76.cpp/.h`, `mame/linndrum.cpp` | `aec9bfd2...`, `1470aea4...` | MAME (BSD-3): the Oberheim DMX driver and the DAC76 device (the AM6070 family's transfer). Read, not ported. |
| `mame/mame0266/`, `mame/mame0250/` | | MAME's Z80 and Z80 CTC at those tags (BSD-3), the source of `core/z80/` (its README). |
| `reference/zex/` | | ZEXDOC and ZEXALL (Frank Cringle's Z80 instruction exercisers), run by `tools/z80test`. |

## Reference recordings

| File (`private/drumulator/reference/`) | SHA1 | What |
|---|---|---|
| `commons/beispiel1.ogg` | `19d782c7103a38622a91c2f6de84d3b8d47b8ded` | Wikimedia Commons, *Drumulator Beispiel1.ogg* (User:Superandi321, CC BY-SA 4.0): a pattern sequenced on a real Drumulator, 17 s, 44.1 kHz stereo Vorbis. |
| `commons/beispiel2.ogg` | `cf1563f082531401eb0b4c932dcda9d74a5afa77` | *Drumulator Beispiel2.ogg*, same: the Drumulator in a piece with other synthesizers (excerpt). |
