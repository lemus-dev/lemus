# Alesis HR-16 (al-drums-16)

An emulation of the Alesis HR-16 drum machine (1987), running its firmware v2.00 (or v1.09, v1.07,
v1.06). Not affiliated with Alesis. The HR-16:B is `machines/hr16b` (al-drums-16b), the same code
with the :B's firmware and sounds.

The real firmware runs on an 80C31 (MAME's core) and drives our model of the board. Alesis's DM3AG
chip plays the 16 voices from the two sound ROMs, one sample of each voice every 127 cycles of its
6 MHz clock (47,244 Hz), and an 18-bit DAC shares them out to four hold capacitors, one for each
side of OUT 1 and OUT 2. After those come the output stage's buffer and filter.

## Status

We think it's really close. It passes the service manual's checks, and on recordings of real units
the hits line up with ours almost exactly. The gaps we know about are under "Known differences"
below, and `docs/improvements.md` has the details.

- **The service manual's checks** run in `tools/service/check.py` and all pass on both models: the
  self test (RAM, EPROM, the LEDs, MIDI and tape), DAC adjust and clearing the memory.
- **The output stage** matches ngspice running the same circuit within 0.0018 dB
  (`tools/spice/suite.py`).
- **Against real units** we only have free recordings, since there's no unit here. On an HR-16's dry
  one-shots, six hits match ours at a correlation of 0.94 to 0.997, and their bands sit within
  0.3 dB of ours from 1 to 19 kHz. An HR-16 and an HR-16:B both play within about a cent of our 47,244 Hz.
  There are 12 A/B scenes for listening.
- **CPU.** We measure at 48 kHz on an M5 Max (`hr16bench`), on one thread. A kit playing takes about
  1.3 % of a core and all 16 voices with OUT 2 on 1.7 %. Nearly all of it is the 80C31, which runs
  all the time, so an idle unit still takes 1.2 %.

### Known differences

- **Pan 2** (the second step from the centre) is our guess, half of pan 1 in dB. Pan 1 comes from a
  real unit (14.1 dB down on the far side), but no recording we have shows pan 2.
- **Hard pans** leave nothing on the far side, where one real unit leaks about -67 dB into it. That
  may be its recording.
- **TUNE** follows the firmware's steps on a straight line, and it agrees within about 2 % with an
  HR-16:B's TUNE run, though that recording clips.
- **The levels** follow the firmware, but we haven't compared them with a real unit because the one
  level run we found doesn't show its settings.
- **The output level** is Lemus's standard, not the unit's: the default kit's loudest sound peaks
  around -6 dBFS at the default VOLUME. No calibrated recording gives the unit's own. A project saved
  before 0.1.3 keeps its old level, 16.3 dB lower.
- **The panel's size** rests on the LCD, taking its characters at the standard 3.55 mm apart, and
  everything on the panel scales with that.

### Not emulated

- The START/STOP footswitch, because we haven't found where the firmware reads it.
- The cassette interface. TAPE OUT and TAPE IN only loop back for the self test.
- The DAC's MSB trim (R90), so our DAC is perfectly linear.
- Hiss, hum and the digital board's noise. The outputs are exact zeros when nothing plays.
- Lifting the lid. Under it is Alesis's instruction card, and that's their text, so the lid stays
  shut.
- Part tolerances, so every HR-16 here is the same unit.

## ROMs

We can't include ROMs because Alesis still owns the copyright, so you'll need your own dumps. These
are MAME's hr16 set and the LCD's font. The plugin finds each one by its SHA1 anywhere in the ROM
folder.

| Name | Size | SHA1 | CRC32 | |
|---|---|---|---|---|
| `hr16-v2.0.bin` | 32768 | `4c94be7e94e5a1d86443571cd4d375158a6e7b65` | `a3fcba12` | the firmware, v2.00 |
| or `2-19-0256-v109.u11` | 32768 | `229b4230c7b5380efbfd42fa95645723d3fd6d55` | `a9bdbf20` | v1.09 |
| or `2-19-0256-v107.u11` | 32768 | `f1f135335578c938be63b37ed207e82b7a0e13be` | `2582b6a2` | v1.07 |
| or `hr16-v1.06.bin` | 32768 | `f21cd87af15ad5a0bfec992e38131c4f4e4c5102` | `f0cdb899` | v1.06 |
| `2-27-0004.u16` | 524288 | `092e1cf649fbef171cfaf91e20707d89998b7a1e` | `8e103536` | sound ROM (U16) |
| `2-27-0003.u15` | 524288 | `89728cb38ae172b5e347a03018617c94a087dce0` | `82e9b78c` | sound ROM (U15) |
| `hd44780_a00.bin` | 4096 | `65cf075a988cdcbb316b9afdd0529b374a1a65ec` | `e459877c` | the LCD's font |

All of them are needed, because the drums, the sequencer and the panel all run on the firmware.

## Artwork

The panel draws no brand marks of its own, so its two places for them stay blank until you add your
own files, SVG or PNG, anywhere in the ROM folder. Name them `al-drums-16-name` (the HR-16 logo
with its stripes, 211.3 x 12.9 mm) and `al-drums-16-maker` (the Alesis wordmark, 40.4 x 7.15 mm, on the
badge the panel draws). `artwork/hr16/name.svg`
and `maker.svg` work too.

## Use

- **The panel** works like the unit's, and the owner's manual is the guide. A new instance is a unit
  that's been set up once (RECEIVE MIDI DRUM NOTES on, so MIDI plays it), and a session reopens the
  whole unit as you left it, patterns and songs included.
- **MIDI** plays the drums through the firmware, on any channel, with its default note map: 35 kick,
  38 snare, 39 claps, 41 tom 3, 42 closed hat, 44 mid hat, 45 tom 2, 46 open hat, 48 tom 1,
  49 crash, 51 ride, 62 perc 2, 63 tom 4, 65 perc 1, 67 perc 3 and 68 perc 4. The kick is on 35
  (B1), not 36, because the HR-16 is older than General MIDI. You can change them on the unit,
  and what the unit sends from its MIDI OUT comes out of the plugin.
- **SYNC: HOST** (SYNC is off by default) sends the host's transport to the unit as MIDI clock, with Start, Stop
  and the song position, and the unit follows it as it comes (its clock source is MIDI & INTERNAL).
  In pattern mode it takes no song position: a start waits for the host's next bar line and plays the
  pattern from its step 1.
- **SYNC: PATTERN**: MIDI notes 24 to 123 play patterns 00 to 99, each from its start, for as long as the note is held, at the
  host's tempo whether it plays or not (at the unit's own TEMPO in the app). The plugin runs the unit for you
  (`core/patternplayer.h`): on MIDI clock it stops it, sets it to the pattern and starts it. That takes 15 ms, reported to the
  host as latency. A note that starts while another is held changes the pattern at its end, as the unit does. Too late for that,
  the new one starts at once from its start. No note plays a drum by itself. Between the notes the panel is yours, and the unit
  is at the pattern you left it at.
- **Outputs.** OUT 1 is the main stereo output and OUT 2 comes after it, on when the host turns it
  on. As on the unit, each drum's output, level and pan are set on the MIX page, and VOLUME only
  turns OUT 1 up and down.
- **POWER** is the ON/OFF switch on REAR, and turning it on boots the firmware.

## Keys

`?` lists them. Z to comma play the bottom row of pads and A to K the top row, with Shift for a soft
hit. The digits are the keypad, minus and equals are - and +, Return is PLAY and Backspace
STOP/CONTINUE, and Up and Down move SELECT. The other keys go by their names (R RECORD, P PATT, O
SONG, T TEMPO and so on). The sliders drag up and down (Shift for fine), a double-click puts them
back to their default, and the mouse wheel works too.

## Tools

- `hr16plugintest [--panel [--snapshot DIR [--scale S]]]`: the processor headless, both models: MIDI,
  the pads and keys, sleep, POWER, state, OUT 2, SYNC, random settings and long runs.
- `hr16bench [--model hr16|hr16b] time | golden DIR | check DIR`: the workloads (idle, one hit, kit,
  the demo song, all 16 voices, sliders).
- `hr16seq [--model hr16|hr16b] [--fw 200|109|107|106] SCRIPT [OUT.wav]`: the unit from a script,
  logging the LCD and the LEDs.
- `hr16corners`: the controls' extremes at 44.1, 48 and 96 kHz (every sound at both ends of TUNE,
  hard left and right, all 16 voices at once): finite, bounded, and exact zeros after.
- `tools/spice/suite.py BUILD_DIR`: the output stage against ngspice (`hr16circuitrun` gives the
  model's parts).
- `tools/service/check.py BUILD_DIR`: the service manual's checks on both models.
- `tools/compare/unit1.py`, `tools/compare/sampleradar.py`: each hit of a real HR-16 and HR-16:B
  against ours. `tools/compare/rate.py` finds a unit's frame rate from its hits.
- `tools/panel/measure.py`: the panel measured from two photos.

## Docs

- `docs/research.md`: the sources for each block, and what we recommended for each.
- `docs/sources.md`: every file used, with its SHA1 (the files are in the private folder).
- `docs/firmware.md`: the firmware's I/O, the key matrix, MIDI and the service modes.
- `docs/dm3ag.md`: the sound chip, as decoded.
- `docs/circuit.md`: the DAC and the output stage.
- `docs/panel.json`, `docs/panel.md`: the panel and the rear, as measured.
- `docs/improvements.md`: what we know is wrong, and the plan.
