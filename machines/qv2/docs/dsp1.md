# DSP1: the instruction set

Alesis's effects processor in the QuadraVerb 2 (2-27-0022, "ASIC DIG FX PROCESSOR 84-PIN DSP1"),
also in the QuadraSynth Plus and QS series. Decoded in this project (2026-11-27) by running firmware
2.01 (`core/board.*`), capturing what it writes to the chip for all 100 factory presets and for
edits through the panel, and checking candidate semantics against what each program fragment must
compute. The AL3201 data sheet (a later Alesis Semiconductor reverb chip, DS3201-0802) describes the
same LFO and chorus scheme, and its four LFO formulas matched the pitch shifters to 0.02 %.

Status: a hypothesis that runs every factory preset sensibly (`research.md`, "DSP1"). Not checked
against hardware.

## Host port

16 registers at XDATA 8010h-801Fh (FX-CS = A15 and A4, A0-A3):

| Reg | Write | Read |
|---|---|---|
| 0-3 | a program word's bytes, 0 the lowest | |
| 4 | the word's index (0-127): the bytes written since the last index replace the word's, at the next word clock; status bit 4 is set until then | the left input's peak (meter) |
| 5 | | the right input's peak |
| 6, F | clock source and output setup (F = 0Dh, 6 = FEh at power-up; F = 0Eh, 6 = FCh for the internal clock) | |
| 7 | bit 0 comes back inverted in status bit 0 at the next word clock (the firmware's sample clock check) | |
| 8 | LFO register select | |
| 9, A | the LFO register's low and high bytes; the write to A sets it | |
| B | | status: bit 0 the register 7 echo, bit 4 busy; bits 1-2 errors (never set here) |
| C | FFh then 7Fh after each program load | |

Byte writes: a load writes all four bytes and the index; a coefficient change writes register 3
alone and the index (the Phaser rewrites four allpass coefficients 2,400 times a second this way); an
address change writes 0-2 alone (the sampler). Every program is loaded twice.

## Word format

| Bits | Field |
|---|---|
| 31-24 | C: the coefficient's magnitude, C/256 (FFh = 0.996); in chorus mode, the LFO control byte |
| 23 | latch B: B takes this instruction's multiplicand |
| 22-20 | addend select (below) |
| 19 | W: write |
| 18 | N: negate the coefficient |
| 17-0 | A: the delay address |

Bits 23-21 all set select chorus mode (below).

Addend select (bits 22-20): 000 none; 001 ACC; 010 ACC >> 8 (the previous product's low part: two
instructions on one address make a 16-bit coefficient, high byte second); 011 B; 100 C; 101 none, and
C takes the multiplicand. 110 and 111 occur only in chorus mode.

The programs reach gains above 1 by repeating an instruction or by adding ACC to itself (C = FFh,
addend ACC).

## Execution

- Delay memory: 256K words; address = (pointer + A) mod 2^18; the pointer steps down by one each
  word clock, so a word written at A is read d samples later at A + d. A = 0 and 1 are the left and
  right inputs (reads) and outputs (writes), not memory.
- Multiplicand X: the memory word for a read, the incoming ACC for a write (which stores ACC at A).
- ACC = (N ? -C : C) / 256 x X + addend, saturated (24 bits here).
- Memory words are ACC's top 16 bits; the inputs are the A/D's 18-bit codes in the top of 24, the
  outputs ACC's top 18 bits.
- Writes to an otherwise unused address (F0h-F2h) serve as "ACC = k ACC".

Idioms:

| Words | Effect |
|---|---|
| `-a +ACC latchB @end`, `W +a +B @start` | allpass section: B holds the delayed sample |
| `+lo @A`, `+hi +ACC>>8 @A` | ACC = (hi + lo/256)/256 x mem[A] |
| `W +0 C<-X`, then `+k +C` | inject a stored value (the reverbs' input into each tank section) |
| `W +FF +ACC @F0` | ACC = 2 ACC |

## LFOs

Four, set through register 8 then 9 and A:

- Register 8: bits 2 and 0 the LFO (00h/02h LFO 0, 04h/06h LFO 1, 01h/03h LFO 2, 05h/07h LFO 3),
  bit 1 rate (1) or depth (0), bits 7-4 a shared mask: bit 4 + n puts LFO n in ramp mode (each
  write carries the mask so far).
- Rate: bit 15 the sign, bits 14-0 F. Depth: bits 13-0 A; bit 15 set on ramp LFOs (pitch,
  tremolo).
- Sine: A sin(n F / M), M = 2^18 (the AL3201's formula, f = F fs / (2 pi M)). Reverbs use F = 17
  (0.50 Hz).
- Ramp: a sawtooth over 24 bits stepping 16 F a sample; bit 15 clear makes it fall (pitch up).
  Checked: + Perfect 5th (F = 8Eh, A = 3982h) and - One Fourth (F = 78h, falling, A = 2242h) give
  slopes F A / 2^22 = 0.4983 and -0.2508 samples a sample, the intervals 1.4983 and 0.7492.
- Two outputs per LFO: sin and cos, or ramp A and ramp B (half a period on).
- The address offset is +-A/8 samples at full scale; its integer part moves the address, its
  fraction is the interpolation coefficient (8 bits here).
- The crossfade coefficient of a ramp: 0 where the ramp wraps, full scale half a period away.

## Chorus mode (bits 23-21 set)

The coefficient byte steers the LFO block:

| Bit | Meaning |
|---|---|
| 7 | addend ACC (else none) |
| 6 | crossfade: the address stays put and the coefficient is the crossfade; else the address moves by the LFO and the coefficient is the interpolation fraction |
| 5 | complement the coefficient (1 - k) |
| 4 | complement the address offset |
| 3 | latch the LFO pair's outputs (0/1 or 2/3) for this and the next instructions |
| 2-1 | the LFO |
| 0 | sin/cos (ramp A/B) |

W and N keep their meaning. Bit 6 here differs from the AL3201's bit 7 ("pass LFO address, chorus
coefficient"); bit 7 is the addend.

Idioms: a chorus voice is `28 @d` then `80 @d+1` (complemented fraction, latch; then the fraction,
add): linear interpolation at d + offset; `18`/`B0` the same with the offset negated. A pitch shifter
reads ramp A's voice, stores it, reads ramp B's, then `60 W` (B's voice times 1 - crossfade) and `C8`
(A's stored voice times the crossfade, add). The tremolo is `48 W`: ACC times the crossfade of a
ramp.

## Open questions

`research.md`, "Open questions" 2-4.
