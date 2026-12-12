# Sources

What the QuadraVerb 2 emulation is built and checked against. The documents and recordings are
private (`private/`, linked as `machines/qv2/private`); paths below are relative to it. Retrieved
2026-11-27.

## ROMs

Found by SHA1 in your ROM folder. None is in the repo, and nothing here says where to get one.

| File | Whose dump | Size | CRC32 | SHA1 |
|---|---|---|---|---|
| `qv2_v201e.bin` | QuadraVerb 2 firmware 2.01 (27C010, U2), dumper unknown. Its byte sum, D9ABh, is the checksum the service manual's software history gives for 2.01 (10/23/95, the last release) | 131072 | da6cfd54 | daaca3559326aef5af1a0982e35d7c918ec23de2 |
| `hd44780_a00.bin` | HD44780 A00 character ROM, MAME's (the LCD's font) | 4096 | e459877c | 65cf075a988cdcbb316b9afdd0529b374a1a65ec |

## Documents (`docs/manual/`)

| File | What | From | SHA1 |
|---|---|---|---|
| `quadraverb2-service-manual.pdf` | QuadraVerb II Service Manual V2.00 (12/12/95, printed 07/19/06), 82 pp.: circuit description (§5), updates and modifications (App. 1), self test, software history 1.00-2.01, MIDI and sysex, parts lists for rev C and rev E, schematics of rev C (pp. 75-76, H-1/H-2) and rev A (pp. 77-78), component layouts | archive.org item `manualzilla-id-6879311` (QuadraVerb II service manual) | 4f66240a3000d1b33f5821d3c104e484362bd390 |
| `qv2-reference-manual.pdf` | QuadraVerb 2 Reference Manual, 103 pp.: every function and parameter, the effects and their resources (DSP, memory, LFOs), specifications | archive.org item `manualzilla-id-7387809`, file `7387809.pdf` | 166d3016507ba1835f73bda564e2fbee4861d2bf |
| `../../qv/docs/manual/al3201.pdf` | Alesis Semiconductor AL3201 data sheet (DS3201-0802): a later Alesis reverb DSP with the same LFO and chorus scheme as DSP1; its program model is the closest published reference for the decode | kept with the QuadraVerb's research | ccf692235a12614b2c6a6a16bc81a3ef0f097bb9 |
| `datasheets/saa7360.pdf` | Philips SAA7360 bitstream conversion ADC, product specification (1995-04-24), 14 pp.: input scaling, the decimation and DC filters, dynamic range | dtsheet.com's copy (model 3277961) | 676c7d04983edb818740f228aaee9605b4e2c16c |

Text extractions (`pdftotext -layout`) sit beside each PDF.

## Schematic renders (`docs/schematic/`)

`pdftoppm -r 300` of the service manual: `sheet1_revC_300dpi.png` (p. 75: 80C31, EPROM, SRAMs,
decoders, latches, MIDI, power), `sheet2_revC_300dpi.png` (p. 76: inputs, SAA7360, AK4318A,
outputs, DSP1, DRAM, VCOs, reset), `p77_300dpi.png` and `p78_300dpi.png` (rev A, sheets 1 and 2).
No rev E drawing is in this copy; the rev E parts list is (App. "X.XX Revision E Service Parts
List").

## Reference recordings

Free recordings of real units, in `reference/recordings/` (a README per folder). Found so far
(2026-11-27): YouTube 4X1cvoZA0ts (every preset on a drum machine), uV1mB8_09xY (presets with a
synthesizer), fbT1UR9fpTY. No free impulse responses of a QuadraVerb 2 were found (one commercial
pack exists, locked to its own player).
