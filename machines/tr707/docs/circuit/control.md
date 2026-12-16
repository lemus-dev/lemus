# Control section (brief)

The CPU, its decoding, the trigger and voice latches, the tempo clock, the accent ADC, sync/MIDI
and reset. The emulator runs the real firmware (firmware.md, core/hd6303x), so this page lists
only what the firmware's I/O depends on.

**Sources**: p12 (grid in eg.md); p15 (HD6303X port table); MAME (memory map, tempo and ADC
models).

## CPU and decoding

- **IC5** HD6303X, clocked by a 4.0 MHz crystal (p3 parts list). p12 C-H 6-12.
- **IC11** 40H138 decoder (p12 H 12):
  - A, B, C on pins 1, 2, 3. G1 on pin 6 via a 100 Ω (R16?). G2A on pin 4, G2B (pin 5) to ground.
  - Y0: key scan (IC12). Y5: accent latch IC31. Y6: trigger latches IC27/IC28 and the gate
    array's XSTA. Y7: voice select IC32.
- Memory map, as in MAME (core/board.h holds the table):

| Address | What |
|---|---|
| 0800 | keys |
| 1000 | LCD (HD61602) |
| 2000-2FFF | RAM |
| 3000 | cartridge |
| 4000 | LEDs |
| 5000 | accent latch IC31 (6 bits → RA5, eg.md) |
| 6000 | triggers: the address bits are the triggers (IC27/IC28, with RA1 RGSD 10K×8 and RA2 10K×4 pull-ups). Bit 10 is the cartridge bank / red LED, bit 11 the green LED |
| 7000 | voice select IC32 (bits 0 BD, 1 SD, 5 HH closed, 6 RIM/COW, 7 HCP/TAMB) |
| 8000 | program ROM |

- Triggers are active low (eg.md Flag 5).

## Tempo clock (p12 C-E 1-4)

- Timing cap **C10 0.047µ** discharges through **TM1 200K** (trim), R318 47K (via grid R-11) and
  the TEMPO pot **VR301 1M**.
- When **IC3b** (4584, pins 3 → 4) switches, **Q3** recharges C10. **R6 47K** and **R7 47K** sit
  in Q3's base drive.
- **IC3c** (5 → 6) and **IC4a** (½ 4013) divide by 2 to give the 24-per-quarter-note clock.
- The firmware can restart the cycle: C13 220P, a 470K, D7 and IC4a set/reset.
- Clock source select: **IC2** 4011 (a, b, c, d) with D4, D5, R8 47K and C9 10µ/16 picks
  internal, DIN-sync or tape-sync from the CPU's P64-P66 (pins 29-31). The result goes to P20
  (TIN).
- MAME's model: the period is the time for C10 to discharge through (R318 + TM1 + VR301) to the
  4584 threshold, then ÷2.

## Accent ADC (p12 E-F 13-16)

- **C15 0.27µ** discharges through R159 1K + **TM2 50K** (series trim) + (**TM3 200K** ∥ the
  ACCENT slider VR201 50K).
- **IC3e** (4584) and **IC4b** (½ 4013) raise IRQ2 when the threshold is crossed.
- The firmware times the discharge and shows 1-16 in test mode (service.md).

## Reset (p12 F 1-4)

- A low-voltage reset from **Q5** and **Q4**:
  - R16 1M, C16 1µ/50, R15 6.8K? and R14 2.2K on Q5
  - R13 10K and R11 10K on Q4
  - R12 3.3K as Q4's collector load
- C17 1µ/50 and C18 22µ/10 (with 47µ/10 in broken print) feed the CPU's RES.

## Sync, MIDI, trigger out

- **MIDI IN J2**: R18 220 (or 270; illegible), R19 1K and a reverse diode across a PC900-type
  opto (p12 A-B 7-9).
- **DIN sync**: one socket for both directions, per p0:
  - pins: 1 Run/Stop, 2 GND, 3 Clock, 4 NC, 5 Continue
  - output stage Q9-Q11, input stage Q7/Q12 (MAME's reading; not checked here)
- **Trigger out**: +5 V, 20 ms, fired by the Rim Shot on the TR-707 (Hi Agogo on the TR-727; p0).

## Flags

1. **VR301 taper.** The taper letter is not legible in my crops. MAME's port comment says 1M(B),
   but its code applies a C (reverse audio) taper. Check the parts list or the panel photo.
2. **Test-mode keys.** The service notes call the keys CLEAR + INSTRUMENT. firmware.md reads the
   reset code as PATTERN CLEAR + INST SELECT, which are the same keys.
3. **R16 and R15.** Their designators and values on the reset and IC11 paths are low-confidence.
