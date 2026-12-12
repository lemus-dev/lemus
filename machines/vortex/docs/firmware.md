# Firmware 1.1

What the ADSP-2105's program does with the board as `core/board.*` draws it, checked against the
owner's manual and the service manual's diagnostics (chapter 3) by `vortexfirmware ROM`
(`tools/checks/firmware.cpp`). Every line below is a check it runs; all pass.

## Image

64 KB EPROM (U5), banked into the DSP's boot pages by U2 Q2 (A14) and Q6 (A15). The service
manual's ROM test (8) passes on it.

## Power-up

| Time | Panel |
|---|---|
| 0 to 0.4 s | display test: "88." and every LED, OVL included |
| 0.650 s | "01" (the knob's effect), A lit |

OVL during the display test: the CS4216 drives its digital outputs low while in reset (0 to 0.446
s), and DO1 low lights OVL. The service manual says OVL stays dark. Kept as the parts behave (open
item 1).

## Diagnostics

Hold REGISTER/PRESET and A/B through power-on: "d". REGISTER/PRESET opens the list, the knob picks
a test, REGISTER/PRESET runs it and comes back.

| Test | What the firmware does here |
|---|---|
| 0 encoders | " 0"; a detent of PRESET, PARAMETER or VALUE shows " 1." / " 1" |
| 1 switches | PEDAL/TAP 1, STORE 2, CLEAR 3, A/B 4, REGISTER/PRESET 5, STEP 6, BYPASS 7, footswitch A/B 8, TAP 9; "A" with a pedal in; A/B with REGISTER/PRESET leaves |
| 2 footpedal | the TLC549's code in hex, "00" heel down; "PA" once swept to the toe with no code missed |
| 3 relay | with the loop-back cable (relay out to STEP/BYPASS): A at rest, B while A/B is held |
| 4 LEDs | blank with LVL lit; each detent lights one of the 7 LEDs and 15 segments alone |
| 5, 6 | audio I/O and loop (need cables; not checked) |
| 7 DRAM | "PA" after several seconds |
| 8 ROM | "PA" |
| 9 | out of the diagnostics: the knob's effect |
| A, b | a sine on the left (A) or right (b) output; REGISTER/PRESET's 16 frequencies, 122 Hz to 14038 Hz; PARAMETER's 16 levels, -60 -54 -48 -42 -36 -30 -27 -24 -21 -18 -15 -12 -9 -6 -3 0 dB re full scale; both exact |
| C | EEPROM initialize: the 16 presets into the 16 registers, A and B; "PA" after about a second |
| d | EEPROM read/write (non-destructive), "PA" |
| E | EEPROM checksum: "70" after the initialize |
| F | resonator, "PA" |

The service manual's knob table puts the initialize on C; its descriptions call the read/write C
and the initialize D. The firmware does what the table says.

## Operation

- **A new unit** has the registers the factory shipped (owner's manual, "Using Registers": a
  duplicate of the presets). The plugin makes one by running test C, as the service manual does
  it, before the first power-on of a new instance (`Unit::factoryInitialize`, 0.35 s on M5 Max).
  A blank 93C66 (all ones) reads as every register cleared: their numbers flash.
- **REGISTER/PRESET knob**: the number shows at once; the effect loads about 0.5 s after the knob
  stops (the display blanks for one flash). VALUE and PEDAL/TAP do nothing until about 0.8 s.
- **A/B** pulls the relay in for B (the B LED), and morphs.
- **VALUE**: the first detent shows the value (VALUE LED), the next ones change it and light the
  dot; 3.0 s after the last detent the display goes back to the effect's number, dot still lit.
  Every parameter runs 1 to 64.
- **STORE** in preset mode: register mode at once (the REG LED), stored on release into the
  register the knob and A/B name; the display flashes for about 1.5 s and the dot goes out. The
  preset is unchanged.
- **CLEAR**: the register pair's number flashes; CLEAR again restores it.
- **STEP** (footswitch), the owner's manual's own example with 4, 9, 10 and 14 cleared: knob on 7
  steps 8 5 6 7; knob on 1 steps every register left and back to 1; knob on the cleared 9 steps the
  next chain, 11 12 13.
- **BYPASS** (footswitch): "bP"; an effect picked meanwhile loads when BYPASS lets go.
- **PEDAL/TAP**, no pedal: its LED after the first tap, out after the second. With a pedal plugged
  in and an effect loaded since, it assigns the parameter (the LED, the dot).
- **LVL and OVL**, a 1 kHz sine at the A/D: LVL from -29 dBFS, OVL from -5 dBFS (the manual: LVL 6
  to 30 dB below overload).
- **The 93C66** holds across a power cycle; CLEAR of register 3 sets bit 3 of word 32.

## What the firmware settled about the board

- PEDAL_THERE (mux bit 8) is 1 with a pedal plugged in: the switch test shows "A" only then. J4's
  switch grounds it with no plug.
- The TLC549's I/O clock is EEPCLK (U2 Q4), shared with the 93C66's SK: the firmware clocks the
  pedal's 8 bits there. The drawing's line could be read as EEPCS_A15.
- The A and B LEDs: D3 (on LSD) is A, D2 (on MSD) is B. The relay test lights A with A/B let go.

## Open items

1. OVL during the power-up display test: lit here (the codec's reset), dark in the service manual.
2. Firmware 1.2 exists (a programmed EPROM was offered for sale); not known dumped. The target stays
   1.1.
3. Tests 5 and 6 need the audio loop-back; the audio path is checked in phase 4 instead.
