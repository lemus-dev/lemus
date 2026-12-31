# TR-707 firmware

The program is the unit's own: MAME's `tr707` set, `os_rom_firmware.ic13` (a 27128, 16 KB, CRC
3517ea00, SHA1 f5d57a79abf49131bd9832ae4e2dbced914ea523), an EPROM, so Ver.0 or Ver.1 by the
service notes' table (serials 460100-519599). It runs on core/hd6303x (MAME's 6801 family core,
BSD-3, ported with the HD6303X's extra registers: port 5, port 6, timer 2, the second output
compare). `tools/dasm/dasm.py` disassembles it (the opcode table read from MAME's 6800dasm.cpp).

## Memory map and ports

As MAME's driver and the service notes give them (core/board.h has the table). Two details the
port settled:

- 0000-07FF reads 0 (the data bus is pulled low); the CPU's own registers and RAM win at 0000-00FF.
- A read in 6000-6FFF latches a trigger as a write does, with the data bus at 0.

## Vectors

| Vector | Address | Use |
|---|---|---|
| RESET | C000 | |
| NMI, SWI, IRQ1, TRAP | C000 | unused (back to reset) |
| ICI (input capture) | E71F | the tempo clock on P20 (TIN), 24 per quarter note |
| OCI | E998 | |
| TOI | E9A0 | |
| SCI | ED61 | MIDI in and out |
| IRQ2 | ED54 | the ACCENT slider's timing ADC (IC4b) |
| CMI | C000 | unused |

## Power-on keys

The reset code reads the key matrix three times and then:

| Keys held while POWER goes on | What it does |
|---|---|
| PATTERN CLEAR + INST SELECT | test mode (the service notes' TEST 1-3: LEDs, LCD, keys, ACCENT reading); with a cartridge in, it jumps to the cartridge (3000) instead |
| TRACK + GROUP A | factory load: clears 2000-2EFF, copies the ROM's F319-FB18 to 2000-27FF, FB19-FE18 to 2800-2AFF, FE19-FE98 to 2E40-2EBF, writes tempo and shuffle defaults (2DE6-2DED) and the mark 707A at 2E00 |

The factory load is the unit's own reset of its patterns: the preset patterns come from the
program ROM. The plugin's first state is a unit after it (core/machine.h `factoryState`). On a
blank RAM (all zero) every pattern's last step reads 0, so a pattern plays its first step over and
over: a unit whose memory was lost needs the factory load or its patterns programmed again.

## Sequencer timing

The tempo clock (IC4a's /Q, P20, input capture) counts in $5E; at the scale's count per step
(table at FE99, 6 for sixteenths) $5D, the step, goes on, wrapping after the pattern's last step
(D9F6). A step's trigger word is built at DD4D-DD67 from the pattern RAM (2000 + pattern * 512 +
step, and +256 for the second byte) and written at EBA7 (`sta 0,x` with X = 6000 + lines): the
ACCENT CV (5000) first, then the triggers, then the voice select (7000); the triggers are released
about 1.3 ms later (EB9D).

The ACCENT CV's code comes from two tables at FF1E (DD18-DD2B), indexed by the ACCENT slider's
reading n ($9D, 0-15; the test mode shows n + 1): a step with a sound and no accent writes
FF1E + n (14, 15 ... 23: the normal level rises with the slider too, at half the accent's
slope), an accented one FF2E + n (14 16 18 1A 1C 1E 20 22 24 26 28 2B 2E 31 34 38), an empty
step 14. With the service adjustment putting MIN and MAX on the 1/2 and 15/16 edges, the
reading can step by one between steps at the slider's ends.

With TM-1 trimmed as the service notes say (250 at FAST: 33.75 % of its travel), the knob's SLOW
end reads 38, the spec's figure, with IC3's lower threshold at 2.75 V (MAME's 2.1 V gives 27;
core/board.cpp, tools/service/check.py).

## MIDI

The channel is at 2F00 (0-15) and OMNI at 2F01 (1 = on), outside what the factory load clears. At
power-on, when the mark 707A at 2E00 is missing or a track's check fails, the firmware sets
channel 10 and OMNI off (D941) and the default note map. SHIFT + MIDI CH (the SHUFFLE key) shows
the channel in the TEMPO window, a bar over it with OMNI on; with ENTER it switches OMNI, with a
pad it sets the channel (owner's manual p.42-43). Controllers 124 and 125 on the unit's channel
switch OMNI off and on (EAD0). The plugin's new instance has OMNI on (`Machine::factoryState`).
The note map (Fig. d-1 in the owner's manual, checked by sending
every note): 35 BD1, 36 BD2, 37 RIM, 38 SD1, 39 HCP, 40 SD2, 41 and 43 LT, 42 and 44 closed hat,
45 and 47 MT, 46 open hat, 48 and 50 HT, 49 crash, 51 ride, 54 tambourine, 56 cowbell. The
velocity sets the ACCENT CV: 7F gives 3F, 40 gives 20. MIDI clock (F8) goes out all the time.

## Sync

SHIFT + TEMPO (the SYNC MODE function) in TRACK PLAY, stopped, steps through: S-d (DIN sync
slave), S-t (tape sync), S-M (MIDI sync slave), then the tempo (internal). P64-P66 pick the clock
the firmware counts: the tempo oscillator, DIN sync or tape sync; MIDI clock comes in through the
SCI.

In S-M a Start (FA) arms the sequencer and the next clock (F8) plays step 1, 1.4-4.3 ms after it.
The firmware takes the Start for that clock only when it comes 4 ms or more before it: sooner,
step 1 alone plays on the second clock (the clock count is right, so the rest of the bar is in
time). Over 72 phases of the firmware: all late under 2 ms, 27 at 3.0 ms, 2 at 3.75, none from
4.0 to 20 ms. A Stop (FC) 1 ms before the next Start is taken (48 phases). Clocks sent back to
back (320 us apart on the line) are all counted: up to four after step 1's clock leave the next
16th in time.

## Playing patterns from notes

SYNC: PATTERN (`core/patternplayer.h`) does what a hand on the panel and a MIDI clock master would: S-M, PATTERN PLAY, a Stop, GROUP
if it is on another one, the pad, a Start, the first clock 100 ms after the note. What the firmware needs for that, measured on it
with random patterns of every length, scale, SHUFFLE and tie at 60-300 BPM, from ten states of the panel (2026-12-31; 28,600 sessions of ten
notes, 3.1 million steps: 21 sessions with a late first step, nothing else wrong, nothing stored changed). In addresses of the CPU's own RAM:

- **State.** 50-53: the keys down, a bit each; 54-57: those newly down; 5D: the step; 5E: the clocks it has had of it; 60, 61, 75: the
  group, the number and the range of tied patterns that play; 82, 83, 84: the ones picked to come next; 6D: the mode (04 PATTERN PLAY,
  00 and 01 WRITE, 0C TRACK PLAY, 0A TRACK WRITE); 7F bit 0: it runs; 8E: the clocks SHUFFLE makes this step longer; 8F bit 3: the
  next clock goes over to the pattern picked; A9: the cartridge's patterns; BB bit 3: it is counting a clock; C0 bits 5 and 7: a Stop
  and a Start put off.
- **Keys.** A row is scanned every 11.2 ms, and a key counts as down until 44.8 ms after it was last seen. The main loop looks at the
  new ones once a pass: 0.4 ms mostly, up to 26 ms stopped and 33 ms running when it draws the LCD. A pad does nothing while another
  key counts as down, so GROUP and pad take up to 95 ms, the pad alone 50. GROUP keeps the number. The pad has to come second: the first
  of a row of tied patterns is looked up as it is pressed, in the group picked by then.
- **Start, clock, Stop.** A Start while it runs is ignored. A Stop right after a Start is lost, and a Start right after a Stop only half
  taken: it takes the count back a clock too late. The player leaves 6 ms between them.
- **Clocks.** One sent while it still counts the last (BB bit 3) can lock the firmware up or make it write into the patterns. The player
  waits for that bit, and at least 2 ms.
- **SHUFFLE** makes every other step 1-4 clocks longer and the next as much shorter. Stopped in a longer one, 8E stays as it was and
  makes the first step of the next pattern longer; the player sends those clocks at once, after the first.
- **While it runs** a pad picks the next pattern, which starts at the end of the one that plays, or of the last one tied to it. Stopped,
  the pattern picked is there at once. One picked as it ran is dropped by a Stop and a Start.
