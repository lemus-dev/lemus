# Oberheim Matrix-1000

Emulation of the Oberheim Matrix-1000, the black-faced unit with OS 1.11 and its factory patch ROM,
as the plugin **ob-poly-1000**. Not affiliated with Oberheim.

The real firmware runs on an emulated 68B09; the four DCO timers, the DAC and its sample-and-holds,
the voice latches and the six CEM3396 voice chips are modelled from the schematics and the CEM3396
data sheet. A new unit calibrates itself as the real one does (the firmware's auto-calibrate), once
per computer.

## ROMs

Needed, found by SHA1 in the ROM folder:

| File | Size | SHA1 | CRC32 | What |
|---|---|---|---|---|
| m1000_1.11.u804 | 32768 | 85a880161586c6fcdb52089520acf7667ce48cbb | 0b56bf5c | OS 1.11 (U804) |
| m1000_c2db.u803 | 65536 | 20f413653f597313766f24d4e369c6b7768b6872 | 63cafe10 | Patch ROM (U803), patches 200-999 |

Optional: `m1000_banks01.syx` (55012 bytes, SHA1 c77773fdafaad1809cc4603b28cdffd1d9b5e443, CRC32
374e8545), the factory patches 000-199 as a SysEx dump of single patches. A new unit receives them
through MIDI IN at its first start; without it banks 0-1 start blank.

## Artwork

Optional, from the user, in `artwork/matrix1000/`: `maker` (the Oberheim mark with its emblem,
84.2 x 13.7 mm) and `name` (the Matrix-1000 wordmark, 78.4 x 11.8 mm).

## Use

Patches 000-999 from the keys (three digits, or + and -), from MIDI program changes (with Bank Lock
or the Set Bank SysEx for the bank), as the owner's manual says. Patches 000-199 are the unit's
memory: a new unit holds the factory banks (with the optional file), and patches sent over MIDI
(Matrix-6 SysEx) replace them.
Select steps the modes (Patch, Channel, Fine Tune, Units, Data Dump, Ext. Funct.); Bank Lock goes
back to the patch. POWER is the front rocker.

## Keys

0-9 the number keys (the numeric keypad's too), - and = for - and +, S Select, B Bank Lock, Return
Enter. `?` shows the list.

## Status

Beta. Checked: the firmware's calibration passes on the model; tuning C2-C7 within 0.12 cents (the
counters' rounding); the SPICE suite (DAC, WAVE network, S&H, filter, converter); the controls'
extremes with no unconverged solve. Against one real unit's recordings (ten ROM patches), harmonics
2-8 within 3.3 dB in the median over all patches, single patches up to 20 dB apart
(`docs/improvements.md`). CPU: a six-note chord about 9 % of a core at 48 kHz.

Level: patch 000's chord C4 E4 G4 C5 at velocity 100 at about -18 dBFS RMS over its first second,
peaks about -8 dBFS (Lemus's standard); the unit's levels between patches are kept, so the loudest
patches played hard reach 0 dBFS.

SysEx: Oberheim's own goes into the firmware as on the unit (patch dumps, parameter edits, requests
answered on MIDI OUT), and so does the universal Device Inquiry, which OS 1.11 answers; other SysEx,
such as a DAW's tuning messages at Play, is left out.

## Known differences

`docs/improvements.md`.
