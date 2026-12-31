# E-mu Drumulator: the firmware

The unit runs its own OS on the Z-80 (`core/z80/`, MAME's), so this file is what was found running
and disassembling it (OS 3.00, `drumulator_os_v3.00.12k`; addresses are that ROM's).

## Start

`0x006A`: SP 0x6400, IY 0x6080, IM 2, I = 0x60, the CTC vector 0; the vector table (48 bytes at
0x003A) to 0x6000; CTC channel 0 0x87 (timer, prescaler 16, interrupt), channel 3 0xA5 (timer,
prescaler 256, interrupt); the 16 controller registers to 0xFFFF (sizes, done) and 0xFFFE
(locations: ROM D's last bytes are zeros). Then about 1.65 s with every segment and point lit (the
SM says "about four seconds"), then the battery RAM's check: "bAd" if it fails (a new board), else
song 01. The POOF routine (SM p.17: segment mode, ERASE held, CASSETTE, ENTER) clears it; the plugin
makes a new instance's memory that way (core/machine.h, `factoryState`).

## Display

Segment bits (the font at 0x190E: 0 = 0xF5 .. 9 = 0xDD): bit 0 d, 1 the point, 2 c, 3 g, 4 b, 5 e,
6 a, 7 f. The LED group (anode 4), found by toggling the modes (the unit starts in PERC. mode: SM
p.17, "PERC/DRUM: LED changes from PERC to DRUM mode"): bit 0 RUN/STOP, 1 DRUMS, 2 PERC.,
3 SEGMENT, 5 EXTERNAL CLOCK, 6 SONG, 7 CASSETTE (bit 4 unused).

## The slider

CTC channel 2 in counter mode (0x47, time constant 0 = 256) counts the gated CLK while 15E's pulse
lasts; the scan reads the remainder. The firmware takes the slider over only once it passes the
stored value (pick-up). Tempo runs 40 BPM at 8 pulses to 240 BPM at about 255.

## Sound table

At 0x1EBC (830405: 0x1EAC) the 12 sounds' channels (x 2), then at 0x1EC8 their (start - 1,
-length), in the external computer interface's order (SM p.9):

| # | Sound | Channel | Start - 1 | Length (samples, ms) |
|---|---|---|---|---|
| 0 | clave | 2 | 0xB84E | 1968, 94 |
| 1 | cowbell | 2 | 0xF548 | 2741, 132 |
| 2 | claps | 3 | 0xE6B4 | 3733, 179 |
| 3 | open hi-hat | 5 | 0x800B | 8673, 416 |
| 4 | closed hi-hat | 5 | 0xA1EB | 2513, 121 |
| 5 | ride | 4 | 0x000B | 16372, 786 |
| 6 | bass | 7 | 0xD78D | 1544, 74 |
| 7 | snare | 6 | 0xABBB | 3220, 155 |
| 8 | rim | 6 | 0xDD94 | 2337, 112 |
| 9 | hi tom | 1 | 0xC00B | 6019, 289 |
| 10 | mid tom | 1 | 0x400B | 7190, 345 |
| 11 | low tom | 0 | 0x5C20 | 9148, 439 |

Each sound's first and last sample is 0x00 and the byte before it (its start - 1) is not (the
ROMs' header `U`, or another sound's last byte): the controller increments the location before it
reads, and holds the last one.

## Starting a sound (MIDI mode's routine, 0x181E)

OUT 0x1A with the size register's address and level 0; the size 0xFFFF (stop); OUT 0x1A with the
location's; the location from the table; OUT 0x1A with the size's address and the level in D4-D7;
the size from the table. The toms' FILT line goes low for the attack.

## MIDI (OS 3.00)

Entered with EXT CLOCK held and RUN/STOP (0x1749): the channel's status byte expected at 0x604D
(complemented, rotated), CTC channel 3 in counter mode on a rising edge with time constant 1
(0xDF, 1), its vector 0x178C (status), 0x17C1 (note), 0x17EE (velocity). Each handler reads eight
bits from port 0x28 bit 4 at 80 T-states apart (32 us), the first 46 us after the start edge. A
byte whose last bit reads as a status byte is checked as one. The main loop (0x176A) plays the
queued pairs: note 35-60 through the table at 0x18A3, level = velocity >> 3 (none under 8), note
60 the metronome.

The handler leaves channel 3 counting the line's edges while it reads a byte. With MAME's CTC
(an interrupt latched while its own is under service, taken after RETI) the handler runs again at
once and misreads the next byte. The firmware works on the unit, so the model's CTC holds the
interrupt-pending latch reset while the channel is under service, as Zilog's peripherals do
(`core/z80/z80ctc.cpp`, `zeroCount`).

## Cassette (OS 3.00)

LOAD (0x14B3) and CHEK set CTC channel 3 running free (0x87, time constant 256: a count every 16
T-states, 6.4 us) and channel 1, CLK/CASS IN, counting its rising edges (0xDF, time constant 1) with
the handler at 0x159A. The handler reads channel 3, takes the time since the last edge, and flips
channel 1 to the other edge (0xC9 or 0xD9), so it sees every half-cycle: under 0x2F counts (300 us)
is short. A bit cell (about 390 us on a tape the unit saved) is one long half or two short ones; the
data starts after a leader of long halves, at the byte 0xD3. The handler sets channel 1 to the
other edge only at its end (0x1653). In the model LOAD takes short pairs of 195 + 195 us but fails
("bAd") on pairs as uneven as 230 + 160 us; a recording of the factory's tape has 272 + 136 us after
a long half (its baseline wanders), so `core/tape.h` reads a recording into its halves and plays
them back even.

## Playing segments from notes

SYNC: PATTERN (`core/patternplayer.h`) does what a hand on the panel, a foot on RUN/STOP's jack and a clock into CLK/CASS IN would:
segment mode, EXTERNAL CLOCK, RUN/STOP, the segment's two digits, RUN/STOP, the first clock 58 ms after the note. What the firmware
needs for that, measured on it with random segments (a 16th to four quarters long, events on any clock, some empty) at 60-300 BPM,
from five states of the panel (2026-12-31; 14,000 sessions of ten notes, a million steps: every one right but 145 up to 30 ms late,
nothing stored changed). Addresses are OS 3.00's; 830405 has the same bytes one to three places later from 0x6016 on, and passes too.

- **State.** 0x600C bit 5: EXTERNAL CLOCK is on. 0x6016-0x6019: the keys as last dealt with, a bit each, low down (bus 2k in byte k's
  high half, 2k - 1 in its low). 0x601B: 0xFF while no PLAY button is held; digits count only then. 0x6020: what the panel is at (08
  segment mode, 09 running, 40 a first digit typed, 10-17 song mode, 58 EXTERNAL CLOCK held, 60 CASSETTE, 0 starting up). 0x6022 bit 0:
  it runs. 0x6023: the segment (0-35). 0x602B, 0x602C: the clock it is at and the next event's, in the high half. 0x604D: the first digit.
  0x604E: the next event. 0x6050 bit 0: that is the next segment's first. 0x6035: the tempo's place in the table at 0x229.
- **Segments.** A directory at 0x4802, five bytes each; the first two (high, low), 0 for an empty one, plus 0x4802 are where its events
  start. An event is three bytes, its clock in the high half of the first; F low there is a filler of one byte for gaps over 16
  clocks, 3 the end. A clock is a 24th of a quarter (0x57FD: external clocks for each, 1 as it comes).
- **Keys.** A bus of four is read every 1.64 ms, all eight in 13.1 ms, with no debounce, and the main loop deals with a change at
  once. RUN/STOP and its footswitch do the same on two buses, so one can stop the unit and the other start it without waiting to see the
  first let go. A first digit typed outlives a stop. That is why 58 ms are enough: stop and first digit together, second digit, start.
- **Clocks.** A start sets the count to one before the segment's first clock, and with EXTERNAL CLOCK on it listens on CLK/CASS IN 40 us after it
  says it runs. A step sounds 0.2-0.7 ms after its clock; the event after it is there 2.2-2.6 ms after the clock.
- **The next segment** is settled as the last event before the end is dealt with, up to 16 clocks early: digits typed after that wait for
  another round. The player stops the unit then, before its end, and has it start on the right one there. With an empty one next the
  unit stops at the end; RUN/STOP on an empty one only beeps.
