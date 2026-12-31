# Alesis HR-16:B (al-drums-16b)

An emulation of the Alesis HR-16:B drum machine (1989), running its firmware v2.00. Not affiliated
with Alesis. The :B is the HR-16's board with its own firmware and sounds, so the code, docs and tools
are all in `machines/hr16` and its README covers both. This folder holds the :B's driver and host
test.

## Status

We think it's really close. It passes the service manual's checks, and on recordings of a real
HR-16:B the hits line up with ours closely. The HR-16's README has the rest, since the two share
every part of the model, and its "Known differences" and "Not emulated" apply here too.

- **Against a real unit.** On nine of SampleRadar's free HR-16:B hits, the bands sit within 0.6 dB
  of ours from 1 to 19 kHz, and the unit plays within about a cent of our 47,244 Hz. There are 3 A/B
  scenes for listening.
- **The output stage** is the HR-16's, except that the :B's hold capacitors take 0.43 of each step
  where the HR-16's take 0.50. That's what each unit's recording shows, though it could be their
  recording chains.
- **CPU** is about what the HR-16 takes: 1.35 % of a core at 48 kHz with a kit playing
  (`hr16bench --model hr16b`).

## ROMs

We can't include ROMs because Alesis still owns the copyright, so you'll need your own dumps. These
are MAME's hr16b set and the LCD's font. The plugin finds each one by its SHA1 anywhere in the ROM
folder, and all of them are needed.

| Name | Size | SHA1 | CRC32 | |
|---|---|---|---|---|
| `2-19-0256-v200.u11` | 32768 | `f8b3786b32d68e3627a654b8b3916befbe9bc540` | `19cf0fce` | the firmware, v2.00 |
| `2-27-0008.u16` | 524288 | `2f57fdd02f9b2146a551370a74cab1fa800145ab` | `11ca930e` | sound ROM (U16) |
| `2-27-0007.u15` | 524288 | `46b32a3ab2fbad67fb4566f607f578a2e9defd63` | `319746db` | sound ROM (U15) |
| `hd44780_a00.bin` | 4096 | `65cf075a988cdcbb316b9afdd0529b374a1a65ec` | `e459877c` | the LCD's font |

## Artwork

The panel draws no brand marks of its own, so its two places for them stay blank until you add your
own files, SVG or PNG, anywhere in the ROM folder. Name them `al-drums-16b-name` (the HR-16:B logo
with its stripes, 211.3 x 12.9 mm) and `al-drums-16b-maker` (the Alesis wordmark, 40.4 x 7.15 mm, on the
badge the panel draws).
`artwork/hr16b/name.svg` and `maker.svg` work too.

## Use

As the HR-16's README says, with the same keys, MIDI notes, SYNC (HOST and PATTERN) and outputs. To hear the demo
song, hold PATT and press PLAY, as the sticker by the display says.
