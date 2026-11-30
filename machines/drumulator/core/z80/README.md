# Z80 and Z80 CTC

The Drumulator's CPU (Z80A, 2.5 MHz) and its one Z80 CTC, as standalone C++17 classes in
`namespace drumulator`: no JUCE, no MAME device framework, no globals, no mutable static state.

## Source

Ported from MAME 0.266 (git tag `mame0266`), BSD-3-Clause:

| File here | From MAME | Copyright holders |
|---|---|---|
| `z80.h`, `z80.cpp` | `src/devices/cpu/z80/z80.h`, `z80.cpp` | Juergen Buchmueller |
| `z80ctc.h`, `z80ctc.cpp` | `src/devices/machine/z80ctc.h`, `z80ctc.cpp` (two masks from `z80daisy.h`) | Wilbert Pol (after Tatsuyuki Satoh); Juergen Buchmueller |

0.266 is the last release with the hand-written core; 0.267 replaced it with code generated from
`z80.lst` by `z80make.py`. Its timing is counted bus cycle by bus cycle (`T()` on each access,
`nomreq_*` for internal cycles), and it has the Q latch for the X/Y flags of SCF/CCF. The opcode
bodies in `z80.cpp` are MAME's, unchanged. The MAME files used are kept outside the repo, in
`private/drumulator/mame/` (0.266, and 0.250 for its cycle tables).

## Interface

```cpp
struct Z80Bus {                        // implemented by the machine
    virtual uint8_t read(uint16_t addr) = 0;            // memory, opcode fetch too
    virtual void write(uint16_t addr, uint8_t v) = 0;
    virtual uint8_t in(uint16_t port) = 0;              // full 16-bit port address
    virtual void out(uint16_t port, uint8_t v) = 0;
    virtual uint8_t irqAck() = 0;                       // INT acknowledge: IM 2 vector / IM 0 opcode
    virtual void reti() {}                              // CPU ran RETI (ED 4D)
};

Z80 cpu(bus);
cpu.reset();
int t = cpu.step();      // one instruction, or an NMI/INT acceptance, or one HALT cycle: T-states
cpu.setIrq(bool);        // /INT level, sampled before each step
cpu.nmi(); cpu.setNmi(bool);
cpu.cycles();            // T-states so far; inside a bus callback, the T-state that bus cycle starts
cpu.state(); cpu.setState(s);

Z80CTC ctc;
ctc.write(ch, v); ctc.read(ch);        // CS1:CS0 = ch
ctc.clock(phiCycles);                  // CLK = the CPU clock: pass the T-states the CPU ran
ctc.trigger(ch, level);                // CLK/TRG inputs, edges detected inside
ctc.intAsserted(); ctc.irqAck(); ctc.reti();
ctc.zcto(ch); ctc.onZcTo = ...; ctc.onInt = ...;
ctc.state(); ctc.setState(s);
```

Wiring for one CTC (IEI high), the way `tools/z80test` does it:

```cpp
uint8_t irqAck() override { catchUp(); return ctc.irqAck(); }   // vector, channel goes under service
void reti() override      { catchUp(); ctc.reti(); }             // channel in service is done
// loop:
cpu.setIrq(ctc.intAsserted());
cpu.step();
catchUp();                 // ctc.clock(cpu.cycles() - ctcClockedTo)
```

Clocking the CTC by whole instructions is enough for it to count right; to have a CTC read or
write land on its exact T-state, call `catchUp()` (bring the CTC to `cpu.cycles()`) in the bus
callbacks that touch it before the access, as above. Interrupt acceptance costs, as MAME counts
them: IM 2 19 T-states, IM 1 13, IM 0 with RST 13, NMI 11; a HALTed CPU runs 4 per step.

## What changed from MAME

Z80:

- The device framework is gone: memory and I/O go through `Z80Bus` (MAME's separate opcode,
  argument and data spaces all use `read()`); the refresh, NOMREQ, HALT and IRQ-acknowledge
  callbacks, the WAIT and BUSRQ inputs, the debugger and logging are dropped. M1/MEMRQ/IORQ
  lengths are fixed at MAME's defaults (4/3/4).
- The flag tables (`SZ`, `SZHVC_add`, ...) are built once into a read-only object shared by all
  instances, instead of MAME's static arrays filled in `device_start`.
- `step()` is one pass of MAME's `execute_run()` loop, except that accepting an interrupt ends the
  step (MAME runs the handler's first instruction in the same pass). T-state totals are the same.
- The daisy chain is the bus's `irqAck()` / `reti()`. `irqAck()` returns one byte, so IM 0 takes
  RST n, EI or NOP; MAME's three-byte CALL/JP vectors cannot occur.
- ED 5D, 6D and 7D run as RETN: only ED 4D calls `reti()`, since the peripherals decode those two
  bytes. MAME signals RETI to the daisy chain for all four. The CPU does the same either way.
- `reset()` also sets IM 0, as the /RESET pin does (MAME's `device_reset` keeps the mode).
- Save/restore through `State`. The LD A,I / LD A,R P/V quirk stays off, as in MAME.

CTC:

- MAME times channels with `emu_timer` periods; here each channel has a prescaler and
  down-counter clocked by `clock()`. A timer reaches zero TC x prescaler PHI cycles after it
  starts (TC write, or the CLK/TRG edge), as in MAME, with no extra start-up delay.
- A time constant written to a counting channel (control word without reset) is loaded at the
  next zero count, as Zilog's manual says; MAME restarts the count at once.
- A control word without reset keeps a channel that is waiting for its CLK/TRG start waiting
  (MAME drops the flag and leaves the channel stopped), and a prescaler change applies to the
  running count.
- Counter mode counts `trigger()` edges only (no channel clocks as in MAME's `set_clk`), and not
  while the channel is reset (MAME decrements regardless).
- `read()` returns the down-counter; MAME computes it from the timer's remaining time, which agrees
  except at the instant of a decrement.
- ZC/TO for channels 0-2 only (MAME's fourth output is for the TMPZ84C015); hardware reset also
  drops ZC/TO. `onInt` is called on changes of /INT, MAME's callback on every check.

- **A zero count while the channel's own interrupt is under service** does not set its pending
  latch: Zilog's Z80 peripherals hold the interrupt-pending latch reset while the under-service latch
  is set. MAME latches it and services it after RETI. The Drumulator's OS 3.00 MIDI handler depends
  on it (`docs/firmware.md`, "MIDI").

## Tests

`tools/z80test/main.cpp`, built straight with clang++ (from the repo root):

```sh
mkdir -p ../build/drumulator-z80test
clang++ -std=c++17 -O2 -Wall -Wextra -I machines/drumulator/core \
  machines/drumulator/core/z80/z80.cpp machines/drumulator/core/z80/z80ctc.cpp \
  machines/drumulator/tools/z80test/main.cpp -o ../build/drumulator-z80test/z80test
../build/drumulator-z80test/z80test                          # timing + CTC checks
../build/drumulator-z80test/z80test zex <zexdoc.com> <zexall.com>
```

Results (2026-11-25, Apple M5 Max, Apple clang 21, -O2):

- ZEXDOC and ZEXALL (Frank Cringle's exercisers; ZEXALL checks the undocumented X/Y flags):
  67 of 67 tests OK each, no ERROR. Each runs 5,764,169,610 instructions / 46,734,977,142
  T-states, ZEXDOC in 21.0 s and ZEXALL in 22.5 s: 2.1-2.2 GHz of Z80, 830-890 times a 2.5 MHz
  Z80. ZEXDOC also passes under AddressSanitizer and UndefinedBehaviorSanitizer (47 s).
- Timing: all 3,560 opcode/flag cases (unprefixed, CB, ED, DD, FD, DD CB, FD CB; 82 with a taken
  branch or repeating block op) match the cycle tables of MAME 0.250, the last release that
  counted with tables. Interrupt acceptance, HALT, EI delay, NMI, RETI/RETN, bus-cycle timing of
  OUT, save/restore: checked.
- CTC: timer /16 and /256 (interrupt every TC x prescaler cycles, TC 0 = 256), down-counter reads,
  counter mode on rising and falling edges, CLK/TRG-started timer, software and hardware reset,
  a new TC while counting, ZC/TO pulse and a channel 0 -> 1 cascade, vector and daisy-chain
  priority with nesting and RETI; with the Z80 in IM 2: each channel reaches its own handler,
  RETI goes back to the CTC, a 1280 T-state timer stays on its grid. 71 checks, all pass, also
  under AddressSanitizer and UndefinedBehaviorSanitizer.
