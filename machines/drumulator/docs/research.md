# E-mu Drumulator: research

The unit: E-mu Systems' Drumulator (1983), a Z-80 drum machine with twelve 8-bit companded sounds
in 64 KB of mask ROM, played through one multiplexed DAC into eight output channels. Sources:
`docs/sources.md` (SM = the service manual, schematic page numbers as printed).

**Target unit:** a Revision 2 board (SM schematics Revision 2; PCB Rev 2 from serial 3000, ECO 047),
the factory sound ROMs 32401/32412/32403/32404, OS 3.00 (840917) with the MIDI IN board on 13F.
OS 830405 runs too (an alternative ROM), without the MIDI mode.

## CPU and memory (SM p.11-12, schematic p.1-3)

- Z-80A at 2.5 MHz (PHI: the 5 MHz crystal through 74LS161 9E), CLK 833.33 kHz (5 MHz / 6).
- 2764 OS EPROM at 12K: selected by A14 low, A13 not decoded: 0x0000-0x1FFF, mirrored at
  0x2000-0x3FFF. A15 is not decoded anywhere.
- Two 6116 battery-backed RAMs (13K, 15K) in 28-pin sockets: 13K by A14 and A11 (0x4800-0x4FFF),
  15K by A14 and A12 (0x5000-0x57FF), through a 4023 gated by PWROK. The firmware uses 0x4800-0x57FF.
- Two 2114s (14J, 15J): 1 KB scratchpad, by A14 and A13 (0x6000, mirrored to 0x7FFF). SP = 0x6400.
- Interrupts: one Z-80 CTC (16K), IM 2, I = 0x60; the vector table is copied from ROM 0x003A to
  0x6000. Channel 0: the display/key scan and the slider (timer, prescaler 16); channel 1: the sync
  input; channel 2: the slider's counter; channel 3: the sequencer timer, or in OS 3.00's MIDI mode
  the MIDI line's start bits.

**Recommendation:** MAME's Z-80 and CTC (BSD-3, `core/z80/`), memory decoded exactly as drawn.

## I/O (schematic p.1-2, 4-6)

- CTC: CE = A3, CS0/CS1 = A0/A1: ports 0x00-0x03.
- 74LS138 13J (A4 with IORQ and WR), A0-A2: 0x18 input register low byte, 0x19 its high byte (sets
  the request latch), 0x1A CSWAD (13H takes D0-D3: the register the CPU writes; the level RAM takes
  D4-D7 for channel D1-D3), 0x1B CSWPBL (15H: key bus D0-D2, display anode D3-D5, FILT0 D6,
  FILT1 D7), 0x1C CSWDISP (the display's segments), 0x1D CSWPOT (the slider's one-shot), 0x1E
  CSWCLICK (the metronome one-shot), 0x1F CSWSYNC (the sync/cassette output latch).
- CSRPB (A5 with IORQ and RD, port 0x28): the selected bus's four return lines on D0-D3 (low =
  pressed), 13F's output on D4 (the RDY pins of the 28-pin RAM sockets, where the MIDI board
  connects).
- Keys: 74LS42 9J drives BUS0-7, the four CON lines return. GATE A-D are in parallel with PLAY A-D;
  the footswitches read "pressed" until closed (SM p.12). Matrix: `core/board.h`, `Key`.
- Display: four TIL312 digits (ANOD3 leftmost .. ANOD0) and seven LEDs on ANOD4, 74LS145 13D and
  2N4403s; the cathodes through a 74LS273 11K and a ULN2803. Segment bits from the firmware's font
  at 0x190E; LED bits by running it (`docs/firmware.md`).
- Slider: RT5 100k with a select-on-test resistor across it, plus R86 2.0k, into 74LS221 15E with
  C77 6800 pF; the pulse gates CLK into CTC channel 2 (13F). SM: "about 10 to 400 usec".
- Metronome: 15E's other half, R85 100k and C76 0.02 uF: about 1.4 ms (SM: 2 ms) into CLICK.V.

## The sound generator (SM p.13-15, schematic p.7-10)

- The register file controller: 16 registers (2114s) plus the input register (1J/2J), the memory
  address register and the sum register, run by a 74S288 microcode PROM (8D) through 5 states of
  CLK for each of 8 channels: 48 us a sample period, **20,833.33 Hz** (SM p.15's timing diagram;
  the debug PROM's 81.3 Hz sine = 256 samples). Channel c's size is register 2c, its location
  2c + 1. Each channel cycle: if the size is not done, it counts up (sizes are written negative) and
  the location steps on; the location goes to the sound ROMs; a pending CPU word goes into the
  register 13H names. A finished sound holds its last address, whose data is zero.
  The microcode PROM is not dumped; the description is complete enough to model what it does.
- Sound ROMs: four 128 Kbit mask ROMs, 1E 3E 4E 5E at 0x0000, 0x4000, 0x8000, 0xC000 (MA14/MA15,
  schematic p.10). Each starts with a 12-byte `(C)1982 E-MU`.
- The sound table in the OS (0x1EBC in 3.00, 0x1EAC in 830405): 12 channel bytes (channel x 2),
  then 12 entries of (start - 1, -length). Every sound starts and ends with a zero byte, which says
  the controller increments before it reads (`docs/firmware.md`, "Sound table").
- Main DAC: Am6072 (3D), Bell mu-255: sign bit SD7, three chord bits SD6-4, four step bits SD3-0;
  2^chord (33 + 2 step) - 33 half-steps (Am6072 data sheet; MAME's dac76.cpp has the same table).
  Into LF356 2D (R76/R77 2.49k): +-5 V (SM p.15).
- Level: the level RAM (two 74LS670s, 10H 11H), four bits a channel, through the log PROM 9H (a
  74S288, "a logarithmic (dB) coding", not dumped) into an AD7523 multiplying DAC (5D) with LF356
  6C: MUXIN. Level 0 is off (owner's manual 1D).
- Demultiplexer: a PMI DMX-88 (7C) into eight 2000 pF polystyrene holds and TL084 followers.
- Fixed filters: five-pole 1 dB Chebyshev (an RC into two unity-gain Sallen-Key stages) on CNL2
  clave/cowbell, CNL3 claps, CNL6 snare/rim, CNL7 bass; none on CNL4 ride and CNL5 hi-hats
  (schematic p.12, `docs/circuit.md`).
- Toms: CNL0 low tom, CNL1 mid/hi toms, each through an SSM2044 (16A, 14A): 33k/200 ohm into the
  input, C1-C3 0.01 uF and C4 820 pF, out into a TL084 I/V (15k || 470 pF). Q control open (the test
  point jumper only for trimming). The cutoff's AR transient: FILT low about 5 ms pulls a 10 uF node
  down through 100 ohm and a diode (attack); high, it charges back through 30k (decay); 15k into
  pin 13's 390 ohm with 39k from -15 V and the IF trimmer (330k from RT4/RT3). Trimmed resonating at
  1.2 kHz (SM p.18).
- Mixer: 8 x 10k (12B) into 12A with MIX VOL (RT2, 10k log) || 680 pF as feedback; the metronome
  through CLICK VOL (RT1) and R3 10k. Each channel jack through 1k; MIX OUT through 1k.

## MIDI (OS 3.00; Ohio Sound Labs' guide)

The MIDI IN board drives 13F pins 12-13. Its output reaches the CPU as D4 of port 0x28 and as CTC
channel 3's trigger. EXT CLOCK held with RUN/STOP enters the mode (the display goes dark); the
handlers read each byte by timing (80 T-states, one 32 us bit), complemented and rotated. Channel
from EXT CLOCK's display (01-16). Notes 35-60 map through a table at 0x18A3 to the twelve sounds
(36 bass, 37 rim, 38/40 snare, 39 claps, 41/43 low tom, 42/44 closed hat, 45/47 mid tom, 46 open
hat, 48/50 hi tom, 49/51 ride, 56 cowbell, 59 clave, 60 the metronome); level = velocity / 8.

## Constants

| What | Value | Source |
|---|---|---|
| PHI | 2.5 MHz | SM p.11, schematic p.2 |
| CLK | 833.33 kHz | SM p.11 |
| Sample rate | 20,833.33 Hz (48 us) | SM p.15, p.24 |
| Sound ROM | 4 x 16 KB | SM p.14, schematic p.10 |
| DAC | mu-255, +-5 V | SM p.15, Am6072 |
| Hold capacitors | 2000 pF polystyrene | schematic p.11 |
| Tom filter rest | resonating at 1.2 kHz | SM p.18 |
| Tom transient | 100 ohm, 10 uF attack; 30k decay | SM p.15, schematic p.13 |
| Metronome pulse | 2 ms (SM), 1.4 ms (0.7 x 100k x 0.02 uF) | SM p.11, schematic p.2 |
| Slider pulse | 10-400 us (SM) | SM p.12 |
| Tempo | 40-240 BPM | SM p.18, p.67 |

## Open questions

- The log PROM 9H's contents (the level steps). Chosen: 2 dB a step (`docs/improvements.md`).
- The SSM2044's input range and gain against the other channels (the toms' level and saturation).
- The select-on-test resistor across the slider (chosen 165k: the top of the travel at 240 BPM).
- The factory's demonstration segments (loaded from tape at E-mu; not found).
- The panel's absolute size (no published dimension; `docs/panel.md`).
