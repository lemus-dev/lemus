# Kawai R-100 (ka-drums-100)

An emulation of the Kawai R-100 drum machine (1987), running its firmware, revision C (or B). Not
affiliated with Kawai.

The real firmware runs on the M50734 CPU (MAME's core) and drives our model of the board. Kawai's two
M60009 chips play eight voices from the 12-bit sound ROM, 31,250 frames a second, and one DAC shares
each frame out to ten hold capacitors: the stereo mix and the eight separate outputs. After those come
the output stage's filters.

## Status

The phases, three accuracy rounds, a CPU round and four UX rounds are done (`docs/improvements.md`).

We checked it against recordings of three real units (YouTube GmokQA0A7cE, va3-FGkqRgs and
jbr9KAT-Lik) and a set of the stock kit's hits recorded one at a time:
- **Single hits** - ours and the real ones null to 0.04-2 % of the energy, all but BD3 (recorded at
  TUNE -2 and clipped: 6 %).
- **Decays** - within 0.6 dB of the real units on the stock kit, and -0.1 to +0.2 dB from 25 to
  400 ms across 24 scenes.
- **Pan** - every pan step within 0.3 dB of a sound swept across on a real unit.
- **Highs** - within about 1 dB up to 15 kHz.
- **The audio stage** - every section matches ngspice to 20 kHz, and the service manual's 22 checks
  pass.

Level: the stock kit's loudest bass drum, BD3, peaks at -6 dBFS at full velocity. TOM LO is the
kit's hottest voice, at -4.5 dBFS.

CPU: 2.5 % of an M5 Max performance core at 48 kHz with all eight voices playing and every output
on (`r100bench outs`).

Known differences:
- **The level law** - we play a hit's level as level / 127 (176 hits fitted), though one real unit
  has loud hits that come out 0.3-1.1 dB under its loudest, which the firmware's numbers don't
  explain.
- **The stereo pair's timing** - we don't know which frame the right channel shares with the left.
  That only matters if you take a mono signal from L/MONO with nothing in OUTPUT R.
- **The electronic kit's BD1 and BD3** - they come out 5-11 dB fuller at 300-630 Hz than one real
  unit's, and nothing in the circuit shapes that band.
- **The audio stage's guesses** - a few parts the service manual doesn't make clear are guesses
  (`docs/circuit.md`), and we leave out the power-on thump.

Not emulated: the RAM cartridge (RC-16), the tape interface, the HH and START/STOP footswitches,
and the SYNC IN/OUT, TAPE/CLK IN, TRIG.OUT and CLK OUT jacks.

## ROMs

We can't include ROMs because Kawai still owns the copyright, so you'll need your own dumps. These
are MAME's r100 set and the LCD's font. The plugin finds each one by its SHA1 anywhere in the ROM
folder.

| Name | Size | SHA1 | CRC32 | |
|---|---|---|---|---|
| `kawai_6p13c.u18` | 32768 | `d47d6c866d19390d781287ae7a69962c4503ce8e` | `3d7ed644` | the firmware, revision C (U18) |
| `kawai_6p14c.u16` | 32768 | `24331ed8d5842d65ad1b2a472fb708e8c5a140c7` | `61757eca` | the firmware, revision C (U16) |
| or `kawai_6p13b.u18` | 32768 | `25d5bcaf4b5146d13c9d75313d3110776dd4e237` | `53d288a0` | revision B (U18) |
| and `kawai_6p14b.u16` | 32768 | `30fb93afcc2e8738bcc6f991081f269953e49b15` | `777889bb` | revision B (U16) |
| `kawai_mn234001kaa.u20` | 524288 | `5894b4cb03e17a5aa8c2b0c9b1b3d9285009a1c3` | `aaf1805e` | the sound ROM, the stock kit |
| `hd44780_a00.bin` | 4096 | `65cf075a988cdcbb316b9afdd0529b374a1a65ec` | `e459877c` | the LCD's font |

All of them are needed, because the drums, the sequencer and the panel all run on the firmware.

Kawai also sold two other sound ROMs for the same socket. They're optional, and with them in the ROM
folder the SERVICE button under the panel shows the main board, where you can swap the sound ROM.

| Name | Size | SHA1 | CRC32 | |
|---|---|---|---|---|
| `r50e-kab.bin` | 524288 | `15a5d3923180ce98f8b6c8ff18b47429e2dd774a` | `61b94714` | the electronic kit |
| `r50-kac.bin` | 524288 | `36f556ee27744ac3f193adac203f38e6979ac817` | `8d0934f8` | the jazz/fusion kit |

Kawai's factory settings are optional too. They're a SysEx file that puts the memory back the way
it left the factory, and with it in the ROM folder a new instance starts with Kawai's demo: the
patterns, songs 00 to 04 and chain 0, KAWAI R-100 DEMO. Song 04 in Kawai's file ends on a step the
firmware won't take, so we leave that step out.

| Name | Size | SHA1 | CRC32 | |
|---|---|---|---|---|
| `R100.syx` | 18811 | `8ea0435d318fc4edeae743b24f4b4b3e66805fdb` | `2149f41e` | Kawai's factory settings (a SysEx data dump) |

## SYNC

- **SYNC: HOST** (SYNC is off by default) puts the R-100 on MIDI clock (its own SYNC on EXT, MIDI) and runs it from your DAW's
  transport: a pattern from its step 1 at a bar line, a song or a chain from where the DAW is.
- **SYNC: PATTERN**: MIDI notes 24 to 123 play patterns 00 to 99, each from its start, for as long as the note is held, at the DAW's
  tempo whether it plays or not (at the unit's own TEMPO in the app). The plugin works the panel for you (`core/patternplayer.h`): on
  MIDI clock it stops the unit, presses the pattern's two digits and starts it. That takes 50 ms, reported to the DAW as latency.
  A note that starts while another is held changes the pattern at its end, as the digits do. Where the unit has already settled on
  another one, it is stopped and started on the right one at that end; too late for that, the new one starts at once from its start.
  No note plays a sound by itself. Between the notes the panel is yours.

## Outputs

The plugin's main output is the unit's stereo pair. After it come nine mono outputs, all off until you
turn them on in your DAW: OUTPUTS 1-8, and METRONOME. As on the unit, the metronome stays in the stereo
mix until you plug a cable into its jack: click METRO. on the REAR view.
