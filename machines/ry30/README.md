# Yamaha RY30

Emulation of the Yamaha RY30 drum machine (1991): machine `ry30` in Lemus, the instruments host,
and its own plugin, **ya-drums-30** (AU, VST3 and a standalone app; plugin code `Y30d`).

- **The firmware is the real thing:** the RY30's program v1.10 ('91.03.16, XJ850A0) runs on an
  emulated HD6303Y with the board around it: the 32 KB battery-backed RAM, the 24 x 2 LCD, the key
  matrix, the pads' velocity, the DATA slider and the control wheel, the LEDs and MIDI
  (`docs/firmware.md`). The sequencer, the voices, the pad banks and every page on the LCD are the
  firmware's.
- **The tone generator is decoded from what the firmware writes to it** (`core/tg.h`): each wave's
  addresses and loop, the pitch, the level and pan, the attack and decay, and the four-stage filter
  with its resonance and its sweep. What the code can't settle (the envelopes' and the sweep's time
  scales, the resonance's strength) we fitted to recordings of a real unit
  (`docs/improvements.md`).
- **The waves are the unit's own,** played from the two wave ROMs the firmware addresses.

The target is program v1.10, the only version dumped.

## ROM

All four ROMs are needed, because the drums, the sequencer and the panel are all the firmware:

- `yamaha_ry30_prog.bin` - the program EPROM, XJ850A0 (128 KB, CRC 806fa547, SHA1
  b7e00547c73b626ba2b775168cacc80ec2b5933b).
- `yamaha_ry30_wave_XJ293A00.bin` - the first wave ROM, XJ293A0 (1 MB, CRC af86b7c3, SHA1
  896fe53da12590f3f0bbd002f85721bc2c820f8f).
- `yamaha_ry30_wave_XJ294B00.bin` - the second wave ROM, XJ294B0 (1 MB, CRC 6db60a90, SHA1
  54610aabb4b8ad1ccc826665034e7d98671ea1ee).
- `hd44780_a00.bin` - the LCD controller's character ROM, which the LCD is drawn from (4 KB, CRC
  e459877c, SHA1 65cf075a988cdcbb316b9afdd0529b374a1a65ec), as in MAME.

The three RY30 images are the 2020 dump, under its own names (MAME has no RY30 driver). Put them
anywhere in your Lemus ROM folder. Lemus ships no ROM data.

The panel's brand marks come from your own artwork, and Lemus ships none. Each place takes an SVG
or PNG named after the plugin and the place, anywhere in the ROM folder (`ya-drums-30-maker.png`;
`artwork/ry30/maker.png` or `artwork/ry30.zip` also work, and win). The places are `maker` (the
YAMAHA logo, 35.1 x 8.6 mm) and `model` (the RY30 logo, 64.2 x 8.6 mm), the boxes in
`docs/panel.json`.

## Building and tools

The machine builds into Lemus from the repo root (see the top-level README). Its own targets:

    cmake --build build/ry30 -j --target ry30plugintest ry30bench ry30seq ry30probe

- `ry30plugintest` runs the processor headless: boot, MIDI on every voice, the pads and keys, the
  INDIV OUTs, sleep (exact zeros, and a note after it as before), POWER, the LCD, state, a host's
  SysEx at Play, SYNC (SYNC CLOCK set by it, a pattern following the host, a song
  started at measure 40 and a loop's wrap) and random settings. `--panel OUT.png` renders the
  editor, and `--make-state FILE KEYS...` writes a session state after pressing keys (the A/B
  scenes use it).
- `ry30bench time` times the machine on fixed workloads at 44.1 and 48 kHz; `golden DIR` and
  `check DIR` keep renders to show speed work leaves the sound alone.
- `ry30seq` scripts the panel and MIDI against the firmware and logs every key-on with what it
  writes to the tone generator, the LCD and the RAM: how `docs/firmware.md` was worked out.
- `ry30probe` and `tools/dasm/dasm.py` read the firmware without the board: vectors, tables, code.
- `tools/fit/envfit.py` fits the tone generator's constants to both demo songs on a real unit;
  `tools/fit/scenes.py` builds the A/B scenes, each a stretch of the recording against the plugin
  started from the same keys.
- `tools/panel/measure.py` measures the panel and its print from the owner's manual's drawing;
  `tools/panel/photo.py` the brand marks' boxes from a photo of a real unit.

## Using it

The editor is the RY30's top panel, and the bar under it has SYNC (the host's transport as MIDI
clock, or its notes as patterns), REAR (the jacks, POWER and the footswitch), the status line and `?` (key list).

- **Pads:** the 12 pads, A-L. A click hits them hard and a Shift-click softly.
- **Keys:** the panel's keys, as printed, and the PARAMETER selector (PITCH, DECAY, PAN, FILTER,
  BALANCE).
- **DATA** slider, the control wheel (it springs back to its centre) and **VOLUME**.

Everything else is as the owner's manual says. A new instance is a unit after ALL CLEAR: the
preset voices, pad banks and patterns, and the demo songs as songs 20 and 21 (SONG, 2, 0, START).
The RAM is saved with the session, and the State pop-up's Reset brings that state back.

MIDI plays the voices on channel 1 through the unit's own note table. After ALL CLEAR (a new
instance) note N plays voice 100 + N, notes 0-95 (Yamaha's C-2 to B5, C3 = note 60): the kicks at
0-14, the snares and rims 15-33, the toms 34-49, the hi-hats 50-58, the cymbals 59-64, the
percussion 65-84 and the effects 85-95. It isn't the General MIDI drum map. UTILITY page 3, jobs
05-08, edits the unit's four note tables.

**SYNC: HOST** (SYNC is off by default): the host's
transport sends MIDI clock, Start, Stop and Song Position. The plugin sets the RY30's own SYNC CLOCK
(UTILITY, page 4, JOB 01) to MIDI for it once the sequencer is stopped, and back to INTERNAL when SYNC
goes off. A start mid-song locates as the
unit does, in song mode only. In pattern mode a start waits for the host's next bar line and plays
the pattern from its step 1 (`host/BarLine.h`): the unit's Continue would go on from where it
stopped, off the host's bars. The firmware plays a step 3 ms after its clock, and the plugin reports that as latency.

**SYNC: PATTERN**: MIDI notes 24 to 123 play a hundred patterns, each from its start, for as long as the note is held, at the host's
tempo whether it plays or not (at the unit's own TEMPO in the app). They are the hundred the unit is on: its own, 000 to 099 (empty on a
new unit), or the presets, 100 to 199, once you pick one of those on the panel; 000 to 099 again with one of its own picked. The plugin
runs the unit for you (`core/patternplayer.h`): on MIDI clock it stops it, has it pick the pattern, as a MIDI program change does, and starts
it. That takes 32 ms, reported to the host as latency. A note that starts while another is held changes the pattern at its end, as the unit
does. Too late for that, the new one starts at once from its start. No note plays a voice by itself. Between the notes the panel is
yours.

## Layout

    ry30.cpp            driver: id, name, the ROMs, artwork places
    machine.cmake       targets
    core/               the board (HD6303Y, LCD, keys, ADC, MIDI), the tone generator, the output stage, hiss
    plugin/             processor, editor, hardware view
    tests/host.cpp      through Lemus
    host/sources.json   the A/B source template
    tools/              plugintest, bench, seq, probe, dasm, fit, panel
    docs/               sources, research, firmware, panel, improvements

## Private material

`private/ry30/` (linked as `machines/ry30/private`): the owner's manual, the RM50's service manual,
photos, the reference recordings and the A/B scenes. Never in this repo.

## Status

The phases, three accuracy rounds, a CPU round and two UX rounds (`docs/improvements.md`).

Validated against a real unit (YouTube aVtCQr4a-nI: both demo songs and the preset patterns, per
stretch, aligned to the sample):
- the firmware plays both demo songs note for note as that unit did, to 4 ms rms over 136 and 148 s;
- that unit's CPU runs 0.71 % fast, a second unit's 0.79 % (YouTube lqrLPPQta8U), and ours runs
  the first one's clock, so "120" plays at 120.85 BPM;
- pitch matches to the cent on the long-term spectrum;
- the band envelopes of both demo songs (16 bands, 80 Hz to 11 kHz, 10 ms frames) are within
  3.6 dB rms of the recording;
- each voice's level against the rest of the kit, hit by hit over the 22 scenes, within about 1 dB
  (the clave 3.4 dB);
- the kicks' peaks are within a median 1.2 dB of the recording, and their tails within 1.7 dB.

Level: the default kit's bass drum (pad L, note 1) at full velocity peaks at -6 dBFS at VOLUME 8;
the toms are the unit's hottest voices, near 0 dBFS.

CPU: 1.9 % of an M5 Max performance core at 48 kHz on a busy pattern (`ry30bench kit`), and 1.3 %
idle, since the unit's CPU never stops.

Known differences:
- the spectral tilt: against the recording ours is about 1 dB heavier at 50-80 Hz, 1.3 dB lighter
  at 4 kHz and 3.1 dB at 10-12.7 kHz; a second unit's waves (a sample pack) agree with ours to
  9 kHz and are darker above, so the recording's chain may be part of it;
- the resonant voices: a resonant hat's peak rings at 7.4 kHz where the unit's sits at 6.3 kHz, and
  a resonant snare is 1-2 dB brighter at 5-9 kHz on the unit;
- the release when a voice is cut off (a choke, a stolen note): its time is a guess, since no
  recording shows it;
- the output stage (the DAC's low-pass, the coupling) and the hiss (30 µV) are our guesses,
  because there's no schematic and the recording's floor hides the unit's hiss;
- the rear is drawn from the owner's manual's drawing; its YAMAHA RY30 mark isn't drawn, since no
  photo shows whether it's printed or moulded.

Not emulated: the cassette interface (TAPE IN/OUT), the card slot (wave and data cards) and the
test mode.
