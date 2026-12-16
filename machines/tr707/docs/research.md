# TR-707 research

## Target

The TR-707 as the service notes (First Edition, Jul 1985) draw it: Voicing board 7313604000, the
program EPROM of MAME's `tr707` set (a 27128: Ver.0 or Ver.1, serials 460100-519599 by the notes'
table; later units have a mask ROM, Ver.2, which is not dumped). The TR-727 (other sound ROMs, a
few parts in red on the same schematic) is out.

## Per block: what it is and how it is done

| Block | What | How |
|---|---|---|
| CPU | HD6303X, 4 MHz crystal (1 MHz E) | `core/hd6303x` (MAME's 6801 core, ported with the X's ports 5/6, timer 2) runs the program ROM |
| Address counters | RD63H114 (MAME: MB63H114), 8 counters, 1.6 MHz resonator X2 | `core/board.cpp`, per slot; XCK strapping traced (B: BD, SD, RIM, HCP; C: HH; D: toms) |
| LCD | HD61602 | `core/hd61602.h` (BSD-3 port of MAME's) |
| Tempo | IC4a 555-like RC oscillator (C10, R318, TM-1, VR301) into P20 | event-timed RC model; IC3's thresholds put the range at the spec's 38-250 once TM-1 is trimmed for 250 (0.3375) |
| ACCENT slider | timing ADC on IRQ2 (C15, R159, TM-2, TM-3 ‖ VR201) | RC model; TM-2 0.6631 and TM-3 0.3486 as the service adjustment sets them (tools/service/check.py) |
| Sound | the voicing board | `core/voices.cpp`, docs/model.md |
| MIDI, sync, tape, cartridge | SCI, DIN sync, tape sync, M-64C | in `core/board.cpp`; docs/firmware.md |

## Constants that matter

- Slot rate 200 kHz (1.6 MHz / 8), sample rates 25 kHz (BD, SD, RIM, HCP, HH, cymbals) and 12.5 kHz
  (toms).
- ACCENT CV: normal steps 0x14-0x23 (0.99-2.10 V on the EGs), accented 0x14-0x38, both by the
  slider (the firmware's tables at FF1E); MIDI velocity/2.
- Trigger pulses 1.1-1.5 ms (released by a 2.8 ms periodic routine).

## Open questions

The circuit's are in docs/circuit/README.md; the fits that answered some of them in
docs/model.md. Left:

- R73 (ride): printed 2.2M, the recordings want 1M.
- RA3/RA4/RA5 taken as linear R-2R ladders.
- The firmware's version (Ver.0 or Ver.1): the dump doesn't say, the notes list no changes.
