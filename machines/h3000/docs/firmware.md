# Firmware and board map

How the H3000-SE's OS 2.16 sees its board, as `core/board.h` and `core/board.cpp` model it. The
wiring behind each address is in `circuit/digital.md`. Addresses in the OS are written as the
6809 sees them (for example 94CFh).

## Images

- **OS EPROM, U53** - 64 KB (SEROM1). Its low 32K sits at 8000h-FFFFh, but 8000h-83FFh is blank
  in the EPROM because the I/O is there. The vectors are at ROM 7FF0h and RESET is 8400h. Page 0
  starts with an AA55h module header. The plugin takes an image as an H3000 OS when it has AA 55
  at 0 and 84 00 at 7FFEh.
- **Application EPROMs, U250-U253** - SEROM2 and SEROM3 (128 KB each) with the algorithms and the
  factory programs, and the optional S-V EPROM (64 KB) with the presets from 700 on. The service
  manual says the four sockets take them in any order. The OS finds its modules by scanning the
  pages for AA55h headers (894Bh). A 64 KB image in a socket shows up twice.
- **Without the S-V EPROM** the unit runs the same, and programs from 700 on are empty.

## Brain memory map

| Address | What |
|---|---|
| 0000h-3FFFh | the page window, set by the page byte (U51, written at 8052h, write-only, so the OS keeps a copy at 600Bh) |
| 4000h-5FFFh | nothing |
| 6000h-7FFFh | SRAM (U54), cleared at reset |
| 8000h-83FFh | I/O (below) |
| 8400h-FFFFh | the OS EPROM |

The page byte:

| Page | Window |
|---|---|
| 00h-3Fh | an application EPROM: bits 5-4 the socket (U250-U253), bits 3-0 its 16K page |
| 40h-7Fh | nothing (reads FFh) |
| 80h-8Fh | the host interface to the PELs, writes only: bits 3-0 the PEL select |
| A0h | the NVRAM, 8K |
| C0h | nothing fitted (the module scan finds no AA55h there) |
| E0h-E3h | the OS EPROM's four 16K pages |

## I/O

| Address | Read | Write |
|---|---|---|
| 8000h-801Fh | the odd byte of port n (8001h + 2n) asks for a global bus read of port n | `STD 8000h + 2n`: the even byte is the high byte, the odd byte sends the word to port n |
| 8020h-803Fh | | fader latch: the data to U64, A0-A4 to U63 (the MDAC and the dual MDAC's half) |
| 8050h / 8051h | the global bus read's result, high / low | |
| 8052h | | the page byte |
| 8053h | status quick (below) | |
| 8054h | | LCD contrast (bits 5-1, ANGLE ENABLE) |
| 8055h | resets the PELFIRQ latch | resets the PELFIRQ latch |
| 8056h | front panel: key sense lines, BYPASS, the knob | |
| 8057h | | front panel: key drive lines |
| 8060h-8063h | LCD (A1 is RS, each access toggles E) | LCD |
| 8080h / 8081h | FASTHAND := A0 | FASTHAND := A0 |
| 80A0h-80A7h | | the bit latch U62, D0 (below) |
| 8300h / 8301h | 68A50 status / receive data | 68A50 control / transmit data |

The bit latch U62, cleared by RESET:

| Address | Bit | Does |
|---|---|---|
| 80A0h | Q0 | nothing (not connected) |
| 80A1h | Q1 | RELAY DRIVE: 1 energizes K1 (processed audio) and lights the LINE lamp |
| 80A2h | Q2 | PEL RESET: 0 resets the PELs at once, 1 lets them go at the next CLK1S edge |
| 80A3h | Q3 | BIOZ ENABLE: 1 holds every PEL's BIO* low (latched at CLK1S) |
| 80A4h | Q4 | FREQ SELECT A |
| 80A5h | Q5 | FREQ SELECT B |
| 80A6h | Q6 | FADER STROBE: the selected MDAC loads when it falls |
| 80A7h | Q7 | NMI RESET: 0 clears and holds off NMI, 1 arms it |

## The global bus

The PELs reach each other, the delay memory, the converters and the host registers through the
global bus, with IN and OUT on ports 0-7. The brain gets one access a period, in the BRAIN TIME
slot: a write to its port (8000h-801Fh) or a read request waits there, and 8053h bit 5 stays set
until it has gone. We put that slot at cycle 0 of the period because PAL U103, which decodes it,
isn't dumped.

| Port | Read (IN) | Write (OUT) |
|---|---|---|
| 0 | the status word | the extended register |
| 1-3 | mailbox 1-3 | mailbox 1-3 |
| 4 | the delay memory at the address, then the address counts up (see below) | the delay memory at the address (no count) |
| 5 | the host address, sets ADDRESS STAT | the left DAC's first latch, clears LEFT FSYN STAT |
| 6 | the host data, sets DATA STAT | the right DAC's first latch, clears RIGHT FSYN STAT |
| 7 | READ ADC (`Converters`) | the delay address |

The delay memory is 64K words. A delay address (OUT 7) reaches a write at once, but a read in the
next cycle still gets the old count's word and counts it; the new address takes over after that.
The firmware is written for it: each tap is a pair of words (the address and the one after, for
the interpolation), read one and three cycles after its address write, and the next tap's address
goes out between them. Read at once, a moving tap's pair was the second word of one tap and the
first of the next, so the output jumped from tap to tap as the fraction wrapped (a flanger's or a
chorus's grit 20 dB over a sine's level from 9 kHz up). The PAL that times the DRAM cycles isn't
drawn, so this is from the firmware's accesses, not the circuit.

A write (OUT 4) is a read-modify-write cycle: the output latch (U156/U157, clocked by RAS) takes
the word it replaces, and the next read, if it is of that address, gets that old word. Reverb
Factory (213 DARK ROOM, 230 LOCKER ROOM, 248 SMALL ROOM) lays its delay lines end to end, walks
them down a word a period, and for each line sends the address of its head, writes the new word
there a cycle later and reads a cycle after that: the word it read is the oldest of the line
before. Two PELs reading in one cycle (213 has PEL1 and PEL3 at cycle 70) take the bus's one word,
and the address counts once. Read back as the new word, every line was no delay at all, and the
rooms gave the input and their predelay tap with no reverb after them.

The extended register (port 0, written) is split by GD15-13:

| GD15-13 | Register | Does |
|---|---|---|
| 000 | WRITE DELAY PAGE | nothing on this board (the brain writes 1000h at reset) |
| 001 | WRITE FSYN | GD12 the synthesizer (0 left, 1 right), GD11-0 its N, taken at its next edge |
| 100 | WRITE FLAGS | flag GD12-10 of U83 := GD0 |
| 101 | FASTHAND | sets FASTHAND |
| 110 | PELFIRQ | sets the PELFIRQ latch, which is the brain's FIRQ |

Flag 0 is the brain's IRQ (with the ACIA's), and flag 7 low is the PELs' INT.

The status word (port 0, read):

| Bit | Is |
|---|---|
| 15 | odd/even: the parity of the PEL cycle |
| 14, 13, 12, 11, 10, 9, 8 | flags 6, 4, 7, 5, 0, 2, 3 |
| 7 | DATA STAT |
| 6 | ADDRESS STAT |
| 5 | open on the drawing |
| 4 | FASTHAND |
| 3 | LEFT FSYN STAT |
| 2 | RIGHT FSYN STAT |
| 1 | the PELFIRQ latch |
| 0 | flag 1 |

Status quick (8053h, read by the brain):

| Bit | Is |
|---|---|
| 7 | flag 0 |
| 6 | ADDRESS STAT |
| 5 | the brain's global bus access still waiting |
| 4 | the PELFIRQ latch |
| 3 | FASTHAND |
| 0 | DATA STAT |

## Host interface and PEL loading

The brain writes to a PEL through the page window at pages 80h-8Fh (U75-U78). An even byte
latches the host address, bits 15-12 the page's low 4 bits (the PEL select) and bits 11-0 the
window address over 2, and clears ADDRESS STAT. The odd byte after it latches the data word, the
even byte high, and clears DATA STAT. A PEL reading port 5 or 6 sets the STAT bit again, and the
brain can wait for both (8053h & 41h).

The OS loads the PEL programs this way:

- **BIOZ ENABLE** goes to 1 (C4DB), which holds every PEL's BIO* low.
- **Each word** goes out with a reset pulse (C58Eh's loop): PEL RESET to 0, `STU ,Y++` in the
  window at page 80h + the PEL, PEL RESET to 1. The loop doesn't poll the status, so its own
  instruction times pace the words, and the board has to run the brain and the PELs side by
  side for this to work.
- **Patch lists** (C5E8, C5FA) are pairs of (PEL × 1000h + address, word), ended by FFFFh, each
  word with its reset pulse.
- **Modules** call the loader through `JSR [FD30h]` with B the PEL (1-3) and X a file id. The OS
  keeps a jump table for modules at FD2Ah-FD50h.
- **Running** - BIOZ ENABLE goes back to 0 and the PELs start their programs at 800h.

## Our PEL boot loader

Each PEL boots from a pair of 74S288 PROMs (32 × 8), six in all: U113/U114, U123/U124 and
U133/U134. Nobody has dumped them. The technical reference describes what they do: read the
address and the data from the host, keep the word if it is for its own PEL, and repeat.

`bootRom()` in `core/board.cpp` is our own loader, written from that description and from the
OS's load routine above. It is not Eventide's code. Each PEL gets the same 14 words with its own
number n (1-3), and NOPs fill the rest of the 32:

| Address | Word | Instruction | Does |
|---|---|---|---|
| 000 | 4500 | `IN 0,PA5` | the host address |
| 001 | 4601 | `IN 1,PA6` | the host data |
| 002 | 6600 | `ZALS 0` | |
| 003 | 5C02 | `SACH 2,4` | the PEL select, bits 15-12 |
| 004 | 7E0n | `LACK n` | |
| 005 | 1002 | `SUB 2` | |
| 006 | FE00 000A | `BNZ 00Ah` | not this PEL's word |
| 008 | 6600 | `ZALS 0` | |
| 009 | 7D01 | `TBLW 1` | the word into program RAM at the address's low 12 bits |
| 00A | F600 000A | `BIOZ 00Ah` | wait while BIO* is low (loading) |
| 00C | F900 0800 | `B 800h` | the program |

While BIOZ ENABLE is set the PEL waits at 00Ah until the next reset brings the next word. Once
it is clear, BIO* goes high in the second half of the period and the PEL jumps to 800h. If an
owner dumps the PROMs, they go in its place.

## Converters

READ ADC (port 7) returns the left channel in the first half of the sample period, while CLK1S
is high and BIO* low, and the right channel in the second half.

The firmware says so. The mono-in algorithms (Flanger, Reverb Factory, Ultra-Tap) read the first
half's word, and the manual draws them on the left input. Dual Shift's left input comes out on
the left. CONVRTSH's net names read the other way: by them the left burst is latched at CLK1S's
falling edge, so READ ADC would return the left in the second half (`circuit/digital.md`,
"Converters"). We had it that way at
first, and every mono-in program then listened to the right input. Fixed 2026-12-03.

The DAC clocks come from U195, its select from FREQ SELECT A and B as the programs use them (A is
the high bit):

| A B | Left DAC | Right DAC |
|---|---|---|
| 0 0 | the period's start | mid-period (the ADC's offset strobes, crossed) |
| 0 1 | RIGHT CLOCK | RIGHT CLOCK |
| 1 0 | LEFT CLOCK | RIGHT CLOCK |
| 1 1 | the external clock (not fitted, so none) | the same |

Diatonic Shift sets only FREQ SELECT A, and the technical reference lists it as an "I2" program.
A clock edge sets that side's FSYN STAT at once, loads the second latch 0.5 µs later, and the
output follows when the track/hold lets go, 4 µs after the edge.

## Faders (MDACs)

The OS writes a level to 8020h + n (+10h for a dual MDAC's B half), then sets and clears 80A6h.
The MDAC loads as FADER STROBE falls.

| n | MDAC | Is |
|---|---|---|
| 02h | U3 AD7524 | left input level |
| 04h | U10 AD7524 | right input level |
| 05h | U31 AD7524 | left feedback |
| 07h | U39 AD7524 | right feedback |
| 06h / 16h | U32 AD7528, A / B | left dry / left wet |
| 03h / 13h | U41 AD7528, A / B | right wet / right dry (the halves are swapped) |

Each is linear in its code, -D/256.

## Keys

The front panel is a 6 × 4 matrix. The OS writes a drive line's bit to 8057h and reads the sense
bits at 8056h, where a key that's down reads 0. A key's code is drive line × 8 + sense bit.

| Drive line | Keys |
|---|---|
| 0 | keypad bottom row |
| 1 | soft keys |
| 2 | PROGRAM, PARAMETER, FUNCTION, LEVELS |
| 3 | keypad top row |
| 4 | keypad third row |
| 5 | keypad second row |

The keypad's columns, left to right, are sense bits 0, 4, 1 and 5.

| Key | Code | Key | Code | Key | Code | Key | Code |
|---|---|---|---|---|---|---|---|
| 1 | 24 | 2 | 28 | 3 | 25 | ↑ (UP) | 29 |
| 4 | 40 | 5 | 44 | 6 | 41 | ↓ (DOWN) | 45 |
| 7 | 32 | 8 | 36 | 9 | 33 | CXL | 37 |
| . | 0 | 0 | 4 | - | 1 | ENT | 5 |

| Key | Code |
|---|---|
| SOFT KEY 1 | 13 |
| SOFT KEY 2 | 8 |
| SOFT KEY 3 | 12 |
| SOFT KEY 4 | 9 |
| PROGRAM | 16 |
| PARAMETER | 17 |
| FUNCTION | 20 |
| LEVELS | 21 |

These are the codes the OS answers. The drawing's switch names put PROGRAM and PARAMETER the
other way round on line 2 (`research.md`, "Front panel"). LINE (BYPASS, S10) is outside the
matrix: it pulls 8056h bit 2 low on its own. Bit 3 always reads 1.

## Knob and NMI

The knob's photo-interrupters read raw on 8056h, VOB on bit 6 and VOA on bit 7. The OS decodes
them in its NMI handler (94CFh), where the Gray sequence 00, 01, 11, 10 (bits 7-6) runs
counter-clockwise. NMI comes from CLK1KS, the sample clock divided by 64 (689.06 Hz). Each NMI
holds until the handler writes 0 then 1 to 80A7h. In the plugin each knob count is two edges,
and the board sends them one every two NMIs so the handler sees each state.

## LCD

An HD44780 2 × 40 module at 8060h-8063h. A1 is RS, so 8060h/8061h is the instruction register and
8062h/8063h the data register. U63 latches RS and R/W at the start of an access and U223 sets E
to NOT A0 at its end, so an even address raises E and the odd one after it does the transfer as E
falls. Line 2 starts at DDRAM address 40h (the command C0h). The characters come from the controller's A00 character ROM,
which is a required ROM. 8054h sets the contrast: bits 5-1 drive a resistor ladder into V0, and
bit 0 has no resistor fitted.

## MIDI

A 68A50 at 8300h (control and status) and 8301h (data). Its clock is BRAINCLK divided by 9, so
with the ACIA's divide by 16 MIDI runs at 31 850 baud, 1.9 % fast, and the model spaces received
bytes ten bits (360 E cycles) apart. It receives on an interrupt. Eventide's SysEx ID is 1Ch, and
a dump request starts F0 1C 60 followed by the device number. The plugin keeps SysEx that isn't
Eventide's away from the OS, because a host's tuning dump (about 420 bytes at each Play in Logic
and GarageBand) would hold program changes back for about 130 ms.

**MIDI clock** sets the delays of the programs made for it (694 and 233 MIDI 3 ON 2, 696 and 235 MIDIPLEX), a program
chosen while it runs too. After a new tempo the brain is within a few per cent in two beats, within 1 % after about 7 s,
and has moved the last half per cent by 32 s at 60 BPM. MIDIPLEX's loop is 1400 ms at most: below 43 BPM it stays there, and
below 26 the OS's count of a beat runs over and the time is wrong. The delay stays when the clock stops. A steady tone through it
doesn't move with the clock.

## NVRAM

8K of battery-backed RAM at page A0h. It holds the user programs and the OS's settings. A new unit
has it erased (FFh), and the reinitialization formats it. The plugin saves it in the session and
puts it back before the OS starts, and it stays across POWER off and on, as the battery keeps it.

## Power-up

**Warm boot.** The OS runs from reset with the NVRAM as the session left it. The banner and the
program load run without audio, 6 s of the unit's time, as fast as the computer can run them.

**Factory reinitialization**, the first time an instance loads (no NVRAM in the session), as the
manual does it:

- **Hold FUNCTION through power-on** - 1 s from reset, then let go.
- **"Remove all presets ?"** - wait until the LCD shows "presets", wait 0.5 s more (a key the
  moment the question shows isn't taken), then press the second soft key (Yes) for 0.1 s.
- **"Reset the Operating System ?"** - wait until the LCD shows "Operating", wait 0.5 s, then the
  second soft key again.
- **The OS restarts** and loads program 100 DIATONIC SHIFT. We let it run 2 s more.

On the panel, a key held through POWER on is down from reset, so you can do the same by hand:
right-click FUNCTION to hold it, then switch POWER off and on.
