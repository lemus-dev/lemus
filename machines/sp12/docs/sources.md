# SP-12: sources

The documents and recordings here are kept in the private folder (`private/sp12/`); the repo
has only text written for it. Paths are relative to `private/sp12/`.

## ROM images

Found by SHA1; the driver's names are the chips' as the service manual places them. No MAME set
exists for the SP-12. Where to get them is not said here (the project's rule).

| Driver name | Chip | Size | SHA1 | CRC32 | Whose dump |
|---|---|---|---|---|---|
| sp12_a_v26.ic114 | IC114 27128, "SP12 A", OS 2.6 | 16384 | 3824b5b2f557bc57147b688731341c12ca5c3726 | 2613c928 | a community dump of E-mu's OS 2.6 EPROMs, with E-mu's 2.6 release note |
| sp12_b2_v26.ic115 | IC115 2764, "SP12 B2", OS 2.6 | 8192 | 6bb648b9eddf63778ea7eb7adbb218dbbea4fc13 | c63bef0e | the same set |
| sp12_ms1.ic9 | IC9 23256, sound MS1 | 32768 | 9e57aca435d472bb97f48494bcb3c6d8cd9f8e1c | 0e7684ad | a community dump of the factory sound ROMs; the 16-bit byte sums (MS1 E918, MS2 E4F6, MS3 91FD, MS4 0850, LS12 D48C, LS34 CCC7) match a published, independently verified list |
| sp12_ms2.ic27 | IC27 23256, sound MS2 | 32768 | 99859040a30cae197ee80ac292588daf1525b449 | 028ff94a | the same set |
| sp12_ms3.ic10 | IC10 23256, sound MS3 | 32768 | 21e4465681bcd4e3ab817b18b94889828a7b0d61 | ae57940e | the same set |
| sp12_ms4.ic28 | IC28 23256, sound MS4 | 32768 | 281b1a659a3e9d339fcb7d51fbdf2ad3c72d8843 | ca8dc3bd | the same set |
| sp12_ls12.ic58 | IC58 23256, sound LS12 | 32768 | ed75f46969ea60e6eb1d70b6fe83aaa0412dfbb3 | 5adf93ef | the same set |
| sp12_ls34.ic59 | IC59 23256, sound LS34 | 32768 | b9751364a2040cbbe6bee0ea4cf057b5e7f46c08 | 2e672fe6 | the same set |
| sp12_d2log.ic88 | IC88 74S288, "D2LOG" | 32 | 584c81b5351e37fbfc797be56ad07f5a3cc270c2 | d7ff7d93 | an owner's read of an SP-1200's IC88; its label (SP12LOGRI) names the part both machines use |

Not used by the plugin: the SP-12 debug EPROM v1.6 (32768,
SHA1 60e8fb93cdf9157d21c2ca460b9c066ebd71d33e), the subject of the service manual's section 6;
a third-party GAL re-creation of the Turbo kit's IC62 PAL (`docs/SP12_IC62_from_PAL12H6.jed`, SHA1
5fe51fb8b80854c97b31f5e2d951f4148daf87d6), decoded in `circuit/cpu.md` 3.2.

## Documents

| File | What | From | SHA1 |
|---|---|---|---|
| docs/Emu_SP-12_Service_Manual.pdf | Service manual (S-7800-001 schematics, 21 sheets; theory, calibration, debug EPROM, ECOs, parts list), 122 pages | archive.org item `emu-sp-12-service-manual` | 7c1d989f535226b75edee99100a9d195647f007b |
| docs/Emu_SP-12_Service_Manual_djvu.txt | its OCR text | the same item | 7899fd557cf30ddee5c589abbd5c405bb9edc626 |
| docs/SP-12_owners_7319536.pdf, _djvu.txt | Owner's manual | archive.org item `manualzilla-id-7319536` | 05e87a6629dc1de80852845182d4404851e37110, f8e8093b34e655dfe17972c4cbc8004f074c58fd |
| docs/SP-12_owners_7344907_djvu.txt | Owner's manual (another scan, OCR) | archive.org item `manualzilla-id-7344907` | 8c75e856049c1d6f0dbcf984addf4e304b5c0dbe |
| docs/SP12_Rev_2.6_software.pdf | E-mu's OS 2.6 release note | with the OS set | e32fbbe7c9508de1fc4cfaf2aa5266df26adc795 |
| docs/datasheets/SSM2044.pdf | Solid State Micro Technology SSM2044 data sheet (1981) | bitsavers.org components/solidStateMusic | b342e572e5baa0f9d34ba140df2bd127561c2d32 |
| docs/datasheets/SSI2144.pdf | Sound Semiconductor SSI2144 data sheet (the SSM2044's reissue; its FREQ law, -18..-20 mV/oct) | soundsemiconductor.com | 22ddf20dfa6b57c58104b64920960aaaaa692adf |
| docs/photos/reverb/*.jpg | A used-unit listing's photos (65; the panel measurement uses 94782811-1, a near straight-on view, and the rear views) | reverb.com listings | 94782811-1: a83340fcaa515a6b014667b7cc3be218bcdae9ba |
| docs/photos/sp12-commons.svg | A vector illustration of the panel (legend wording only), CC BY-SA 3.0 | Wikimedia Commons, File:E-mu SP-12.svg | 6e00b4fd703a39341419486617d27fbbf778cd92 |
| reference/mame/z80.cpp, z80.h | MAME 0.250's Z80 core (BSD-3-Clause), ported by tools/port_z80.py | github.com/mamedev/mame tag mame0250 | bc092119ccc455f323fe28eca0c9b167773faf5d, 170eb1932dca4c6dd9e6d3e0fa79c7d99e85dbee |
| reference/mame/z80ctc.cpp, z80sio.cpp (+ .h) | MAME 0.250's CTC and SIO, the behaviour core/ctc.h and core/sio.h follow | the same tag | 6e18be86a27c7bba47388290952c487c4240d62b, 4917621f192ada4ee451a3efb9c110779179f898 |
| reference/zex/zexdoc.com, zexall.com | Frank Cringle's Z80 instruction exercisers, run as test data by sp12z80test | the z80emu project's test files | 2b91e88db9460567e23c1bc2b9903b6cd004ceae, 1dbdf5c84c262e83cafacd26db787fba68b9605d |
| reference/lytrix/ | An SP-1200 repair project's notes (signal definitions, PAL and PROM retrieval plans); the SP-1200's µC is the SP-12's | github.com/Lytrix/EMU-SP1200 | README 532412e66191540bcafbc1a981ce6113d22be363 |

## Recordings of real units (free)

YouTube audio, kept as WAV in `reference/youtube/<id>/` with the video's info file.

| Id | Title | Length | SHA1 (wav) |
|---|---|---|---|
| lI0LTmcoc8Q | EMU SP-12 DRUM MACHINE Default Sounds Demo | 4:46 | 21935ae13ed0954d3188a3481e1e9a5da99627cf |
| D1HaElftAKo | E-mu SP-12 Turbo vs. PTF SP-12 App, sound for sound | 6:32 | 600aff8ac50f92928414ec438f6da752e4405620 |
| rDpvKBoJjug | E-MU SP-12 Turbo, HD demo | 8:21 | 6ad953033df50983a9d49af5781458833b4ffed7 |
| 23nV0NpJliU | SP-12 functionality test | 2:27 | 0e4c4e13709b0828cd8db82e1c24d082447f9fa2 |
| QpQw7XI5Sa4 | SP-12 Turbo audio and visual demo | 1:09 | ad7106b6360e7fe53af97b687421797ea866837c |
| 4tZUAl-sD5w | SP-12 Turbo first beat / workflow (clean audio) | 11:39 | 7caf5d12a67898b4616d815e4af25d955560c755 |
