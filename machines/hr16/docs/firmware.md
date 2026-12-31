# Firmware

The HR-16's 80C31 runs the unit's own EPROM (MAME's hr16 BIOS v1.06, v1.07, v1.09, v2.00; the
HR-16:B's hr16b v2.00). Everything below was found by running it (`tools/seq`, `--io`, `--cmds`)
and reading its disassembly (the old project's `dis8051.py`, our own).

## The image

The 27C256's A0-A7 are wired in reverse order: a byte at CPU address A is at chip address
`(A & 0xFF00) | reverse8(A & 0xFF)`. `Board::prepareRom` takes either form (an LJMP at 0000h and
"ALESIS HR-16" in the descrambled image). The banner "* ALESIS HR-16 ** VERSION 2.00 *" names the
version. v2.00 (both models) has a demo song (hold PATT, press PLAY) and SysEx (MIDI/UTIL 15).

## Memory and I/O

| Address | Read | Write |
|---|---|---|
| 0000h | the key matrix's rows (U22), active low | DM3AG STRES: the command's byte count restarts |
| 0002h | | DM3AG STB: a command byte |
| 0004h | | the LEDs (U23), active low; bit 0 high lights PATT, low SONG |
| 0006h / 0007h | | the LCD, instruction / data |
| 0008h | | U14: bits 0-5 the matrix's columns (low = driven); bit 7 the tape input's integrator ("TAPE SYNC IN", SM 5.5) |
| 8000h-FFFFh | SRAM | SRAM |

The service manual says U13 decodes A8-A10; the firmware writes these latches on A1-A3, which the
model decodes. The firmware scans with 80h (every column driven at once, bit 7 high) and FFh, and
column by column only once a key is seen.

| Port | |
|---|---|
| P1 | the successive-approximation DAC (U2, R16-R22) for the slider and the piezo; read back as the result |
| P3.0 / P3.1 | MIDI in / out (the UART, 31,250 baud from timer 1) |
| P3.2 | TAPE OUT |
| P3.3 | TAPE IN, from the threshold detector (inverting: the self test's loopback passes inverted), INT1 |
| P3.4 | the data slider's comparator (low: at or under the DAC) |
| P3.5 | the piezo's comparator |

## The key matrix

key = column x 8 + row: column 0 COPY OFFSET SWING QUANT LENGTH PATT MIDI/UTIL TEMPO; 1 DELETE INSERT
SONG 1-5; 2 ERASE TAPE FILL 6-0; 3 PLAY STOP RECORD - + VOICE TUNE MIX; 4 the pads TOM 1 .. PERC 2;
5 KICK .. PERC 4 (the firmware's drum order). The START/STOP footswitch is not in columns 0-7.

## Pads

The pads are switches; the piezo under them is read once a pad is seen closed, through the inverting
buffer (a hard hit reads low). The firmware's three PAD DYNAMICS curves use readings 255-213 (the
default), 252-160 and 240-132. The model's piezo: `255 - 123 v^2.5` for velocity v (chosen so each
curve gets a span; MIDI velocity doesn't go through it).

## MIDI

The note map (default kit, both models; each note matched against each pad): 35 kick, 38 snare, 39
claps, 41 tom 3, 42 closed hat, 44 mid hat, 45 tom 2, 46 open hat, 48 tom 1, 49 crash, 51 ride, 62
perc 2, 63 tom 4, 65 perc 1, 67 perc 3, 68 perc 4. Channel OMNI after the first power-on; RECEIVE
MIDI DRUM NOTES off (MIDI/UTIL page 2; the data slider picks the page).

## Playing patterns from notes

SYNC: PATTERN (`core/patternplayer.h`) does what a sequencer on MIDI IN would: Stop, Start, and the first clock 15 ms after the note, with
the pattern set as the unit takes the two. Measured with random patterns at 60-300 BPM, from ten states of the panel (2026-12-31, 1,500
sessions on each version, 1.06, 1.07, 1.09 and 2.00, and on the HR-16:B; 1,072,000 steps right, none missing, nothing stored changed). The SRAM's places
are the same in all of them.

- **State.** `84CA`: the pattern it is at, `84CB`: the one its memory is laid out for, `84CC`: the one before the songs. `84D3`: the next while one
  plays. `84D8`: the tempo, `82DE`: the clock source, `84E2`: the LEDs, `84E3`: the page (0 patterns, 1 songs, 2-6 the others).
  `82C6`: a program change's number, FF none. `82E3` bit 0 clear: a drum set comes with its pattern. In the CPU: `23.0` PLAY or a
  Start, `23.1` STOP or a Stop, `2C.0` load the drum set, `2D.7` it plays, `2E.3` songs, `2E.7` MIDI clock.
- **Why not a program change.** The free memory is kept beside the pattern it is at, so a pick on the panel or by program change moves every pattern
  between the old one and the new: 113 to 130 ms, up to 295, and it hears no MIDI meanwhile. So does a Stop after it went over to
  another. Only editing needs that; playing doesn't. The player sets `84CA` back to `84CB` as a Stop is taken, so nothing moves, and to the note's as a Start
  is, with `2C.0` for its drum set. Ready in 12.4 ms at most (14.2 on 1.07 and 1.09). At the note's end the unit is at its own again. A pattern
  with nothing stored must not be written to `84CA` at any other time: SOFTWARE ERROR 01.
- **Patterns.** A table at `8400`, two bytes each, 100 for the patterns and one for songs. A pattern: its size (2), beats + 1 in BCD
  (2), 48 bytes of drum set, the events, FF. An event is a delay in 96ths (bit 7 set) or a hit (velocity and pad). An `80` comes before a hit at the
  start. Nothing stored: 8 beats, empty.
- **Ways out.** PATT leads back to the patterns from most pages. A tape save takes no keys until it is done.
- **SOFTWARE ERROR 01 is 2.00's own** in two places, with no notes involved: SONG and then PATT, about once in 250 (its MIDI interrupt comes between two
  instructions that belong together; none in 800 on 1.09), and STOP or a Stop after the demo song started from the SONG page with the memory full. The
  player leaves the songs as a program change does, which doesn't meet the first.
- **Steps** come 0.6 to 7.8 ms after their clock, as on MIDI clock.

## Service

SM 6.2: power up with ERASE + DELETE + RECORD (clear memory), QUANT + MIDI/UTIL (self test: RAM,
EPROM, the LEDs, MIDI, tape, then DAC adjust); PATT + VOICE (DAC adjust: a tom, voice 0, level 78h,
every 0.79 s; STOP ends it). `tools/service/check.py` runs all three on both models.
