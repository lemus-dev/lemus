# H3000 digital side

Sheets 2-13 of drawing 132072 rev M. `core/board.cpp` models what's here, and `../firmware.md` has
the same thing as the OS sees it.

## Clocks

Crystal Y1, 73.3824 MHz (printed on INPUTSH), runs the CX20018, which halves it to MCLK [read].

| Clock | From | Frequency |
|---|---|---|
| CLK1 | U200 (74F04), MCLK inverted | 36.6912 MHz, to the frequency synthesizers |
| CLK2 | U201 (74F74), CLK1 / 2 | 18.3456 MHz, the PELs' CLKIN |
| CLK3-CLK6 | U100 (74ALS163) | CLK2 / 2, / 4, / 8, / 16 |
| CLK4 | U100 QB | 4.5864 MHz: the PEL instruction rate, and BRAINCLK |
| CLK7-CLK10 | U101 (74ALS163), loaded with 3 | 13 states of 16 CLK2 each |
| CLK1S | U102 QA | 44 100.0 Hz (73 382 400 / 1664) |
| CLK2S | U102 QB | 22 050 Hz |
| E, Q | U50 (68A09) from BRAINCLK | 1.1466 MHz |
| CLK1KS | U144 (HC4040) from CLK1S | 689.06 Hz, the NMI |

[read, calc]

**The sample period** is 416 CLK2, so 104 CLK4 (104 PEL instruction cycles) and 26 E cycles.
CLK1S changes when U101 reloads and U100 wraps on the same edge, so each half is 52 PEL cycles.
CLK10 is high for PEL cycles 20-51 of each half [calc].

**The pulse generator** U103, a socketed PAL16L8, makes CAS*, RAS*, BRAIN STROBE, REFRESH SELECT,
BRAIN TIME, WRITE STROBE and ALT STROBE from CLK3-CLK10, CLK1S and CLK2S, re-timed by U104 on CLK2.
Its equations aren't on the drawing, so where the brain's slot and the four refresh slots fall in
the period isn't known [read]. The drawing pairs two of U104's pins against the 74F374's pinout,
so RAS* and CAS* may be the other way round. That only matters for a PAL reconstruction.

**BRAIN SYNC** is CLK5 and not CLK6 (U222), through U139 to the 68A09's MRDY. It repeats every
16 CLK2, one E cycle, which locks E to the counter chain. The technical reference says it marks
the start of an input sample period, which the drawing doesn't support [read, text].

**PEL clock correction.** U129 compares each PEL's CLKOUT with CLK4 (XOR) and U139 re-times it
into PELnCLKCORRECT. While it is high the PEL's NOR gate holds CLKIN low, dropping one CLKIN
cycle, so the three PELs stay in step with CLK4 [read].

## PELs

Three TMS32010s, U110, U120 and U130, wired the same way. Per PEL [read]:

- **Mode** - MC/MP* grounded, microprocessor mode, so every fetch is external.
- **Program RAM** - two 2K × 8 SRAMs (U111/U112), selected when PA11 = 1, so 800h-FFFh. Their
  pin 20, drawn CE2*, has to work as OE* for TBLW to write them.
- **Boot PROMs** - two 74S288s (U113/U114), enabled when MEN* = 0 and PA11 = 0. Only PA0-PA4 go
  to them, so the 32 words repeat every 32 up to 7FFh, and reset (PC = 0) fetches the first.
- **Lines from INTSH** - RS* is RESET TO PELS, INT* is INTERRUPT and BIO* is SAMPLE CLOCK, shared
  by all three.
- **Global bus** - an IN or OUT with PEL ENABLE low makes PEL ACCESS. U118 (74F244) then drives
  GR/W from WE* and GA0-GA2 from PA0-PA2 (the port), and U115/U116 (74HC245) join PD to GD
  straight, writing when it is an OUT. An OUT with PA11 = 1 (TBLW to the RAM) stays off the bus.

The boot PROMs' address and data lines are scrambled, the same on all three PELs:

- **Address** - PROM A4-A0 = PA4, PA0, PA3, PA1, PA2.
- **Data** - U114's outputs DO1-DO8 drive PD6, PD14, PD2, PD15, PD3, PD7, PD4, PD5, and U113's drive
  PD11, PD12, PD0, PD9, PD13, PD10, PD1, PD8.

Only the PROM contents differ between the PELs (labels PROMSL1A/B to PROMSL3A/B). A dump would need
this unscrambling, assuming the programmer stores DO1 as bit 0.

## INTSH

- **RESET TO PELS** - U220's Q. Writing 0 to PEL RESET (U62 Q2) clears it at once, and writing 1
  lets it go at the next CLK1S rising edge [read].
- **SAMPLE CLOCK (BIO*)** - U221, re-timed on CLK4, is NOT(CLK1S OR BIOZ), where U221's other half
  latches BIOZ ENABLE (U62 Q3) at CLK1S. So BIO* is low while CLK1S is high, or all the time once
  BIOZ ENABLE has been latched [read].
- **INTERRUPT** - U220's other half on CLK4. Its source wasn't traced.
- **FIRQ** - a set/reset latch in U216: a PEL's PELFIRQ sets it and the brain's RESET PELFIRQ
  (8055h) clears it [read].
- **The status word** - U80/U81 put the flags, the STAT bits, FASTHAND and the PELFIRQ latch on
  GD for a read of port 0. U81 pin 8 (GD5) is drawn open (`../firmware.md` has the bits).

## Brain decode

U60 (74LS138) splits 8000h-80FFh into 32-byte blocks with BA9 low and IO ENABLE from PAL U56 [read]:

| Block | U60 output | Goes to |
|---|---|---|
| 8000h | Q0* | BRAIN PORT ENABLE (INTSH) |
| 8020h | Q1* | U64 (fader data) and, through U215, U63 |
| 8040h | Q2* | U61 |
| 8060h | Q3* | DISPLAY STROBE: U223 and, through U215, U63 |
| 8080h | Q4* | FASTHAND |
| 80A0h | Q5* | U62's enable |
| 80C0h | Q6* | not connected |
| 80E0h | Q7* | EXPANSION IO ENABLE |

U61 (74LS138) decodes 8050h-8057h: READ PEL HIGH, READ PEL LOW, PAGE LATCH, READ STATUS QUICK,
ANGLE ENABLE (the LCD contrast), RESET PELFIRQ, SWITCH ENABLE A (key read) and SWITCH ENABLE B
(key drive). U62 (74LS259) is the bit latch at 80A0h-80A7h, D from BD0, cleared by RESET. Its
Q0 is a bare stub. The tech-ref text says the MDAC is selected "when that line goes low", but the
drawing has U62 Q6 on U65's active-high enable, so the MDAC's CS* is low while Q6 = 1 [read,
text].

The MIDI UART needs IO ENABLE low and BA9 = BA8 = 1, with RS = BA0, so it sits at 8300h/8301h if
IO ENABLE covers 8000h-83FFh. U56's equations aren't on the drawing, so that range is inferred
from U60's use of it.

## Front panel (FRONTSH)

The panel's J1 meets the main board's J12 with BD0-BD7, the switch enables, ANGLE ENABLE, the
display lines, the BYPASS LAMP, the two meter signals, +5 V and +10 V. BD0-7 go straight through
with no buffer on the panel [read].

**Key drive.** U4 (74LS174) latches BD0-BD5 at the end of a write to 8057h. Each Q drives a
74LS05 open-collector inverter (U9), so a 1 pulls its line low and selects it. Bit 0 is the
keypad's bottom row, 1 the soft keys, 2 the other four keys, 3 the keypad's top row, 4 its third
row and 5 its second row [read].

**Key sense.** U5 (74LS244) puts the sense lines on BD at a read of 8056h, each with a 100K
pull-up, so a key that's down on a selected line reads 0. There are no diodes, so several keys
on several lines can ghost [read].

| Bit | Connected to |
|---|---|
| 0 | keypad column 1, S3 SOFT 2, S8 PARAMETER |
| 1 | keypad column 3, S5 SOFT 4, S6 FUNCTION |
| 2 | S10 BYPASS, to ground, outside the matrix |
| 3 | nothing, always 1 |
| 4 | keypad column 2, S4 SOFT 3, S7 PROGRAM |
| 5 | keypad column 4, S2 SOFT 1, S1 LEVEL |
| 6 | the knob's VOB |
| 7 | the knob's VOA |

The OS answers line 2's bits 0, 1 and 4 as PROGRAM, PARAMETER and FUNCTION, not as the switch
names above say (`../research.md`, "Front panel"). The keypad's legends aren't on the drawing.

**LINE.** S10's lamp has its anode on +5 V and its cathode through R2 220 Ω to BYPASS LAMP, which
is Q20's collector on the main board. So it is lit exactly while RELAY DRIVE is 1 and the relay
is energized [read, guess].

**Knob.** U2, a Sharp GP1A33R (or GP1A13R) dual photo-interrupter. Its two outputs go straight
to U5 bits 6 and 7, with no counter or edge logic, so the OS decodes them [read].

**LCD.** U1, "LM035LT (ORIG. EL LCD DISPLAY)" or "OPTREX DMC40267-YU-NEG", 40 × 2, on the HD44780
bus, its LED backlight 3.9 V at 0.2 A through R23 5.6 Ω. DISPLAY ENABLE (E) is U223's Q*, set to
NOT BA0 at the end of each 8060h-807Fh access. RS is BA1 and R/W the brain's, both latched by U63
at the start of an access [read].

**Contrast.** U3 (74HC174) latches BD at a write to 8054h. Bits 5-1 drive R4 511 Ω, R5 1K, R6 2K,
R7 3.9K and R8 8.2K into V0, with R10 220 Ω to ground. Bit 0's resistor (R9) isn't fitted. All
ones gives about 2.29 V [read, calc].

**Meters.** U6 and U7, LM3915s in bar mode, their inputs from J1-1 and J1-2 through optional
47K / 0.33 µF filters. The reference is set by R11 1K and R12 1.5K, so full scale is 1.25 V ×
(1 + 1.5K / 1K) = 3.125 V, 3 dB a step. They drive the 10-LED arrays U10 and U11. They are
analog only [read, calc].

## Converters (CONVRTSH)

**A/D data.** The shift clock is CLK5 gated by CLK10, so 16 pulses while CLK10 is high, twice a
period, which also go to the CX20018 as BCLK. U180/U181 (74LS164) shift the data in MSB first.
U182/U183 latch the 16 bits on CLK10's falling edge, the end of each burst, and drive GD at
READ ADC. No bits are inverted [read].

**Channel phase.** U201's other half samples CLK1S on CLK5, one CLK5 edge late, and its Q drives
the CX20018's CC input and gates LEFT OFFSET LATCH, its Q* RIGHT OFFSET LATCH. By those names the
burst in the CLK1S-high half is the left, latched at CLK1S's falling edge, so READ ADC would give
the left while CLK1S is low. The firmware has it the other way, and we follow the firmware
(`../firmware.md`, "Converters").

**DAC latches.** WRITE LEFT DAC and WRITE RIGHT DAC clock the first-rank latches (U184/U185 and
U188/U189). U204 inverts GD15 into both. Each output clock's 74HC123 (U194 left, U193 right)
clocks the second rank (U186/U187, U190/U191) at the end of its 0.5 µs pulse, and holds the
deglitcher for 4 µs with its other half. U192 makes LEFT and RIGHT FSYN STAT: set by the output
strobe, cleared by the PEL's write [read].

**Output clock select.** U195 (74LS153) picks each DAC's clock [read]:

| Input | Right DAC | Left DAC |
|---|---|---|
| I0 | LEFT OFFSET LATCH | RIGHT OFFSET LATCH |
| I1 | RIGHT CLOCK | RIGHT CLOCK |
| I2 | RIGHT CLOCK | LEFT CLOCK |
| I3 | EXTERNAL CLOCK (J11, optional) | EXTERNAL CLOCK |

At I0 the two DACs update half a period apart from the input side's strobes, crossed. The sheet
notes: "This compensates for non-simultaneous input sampling". The drawing puts FREQ SELECT A on
S0 and B on S1, and the programs use them the other way round (`../firmware.md`). The technical
reference: code 1 for same-rate shifts, 2 for Dual Shift and Diatonic, 3 not implemented.

**The auto-offset logic** is on this sheet too (`analog.md`).

## MIDI and faders (PERIFSH)

**UART.** U66, a 68A50: CS0 BA9, CS1 BA8, CS2* IO ENABLE, RS BA0, IRQ* to the brain, CTS* and DCD*
grounded. Its clock is U67 (74LS163) dividing BRAINCLK by 9, "divide by 10 for 48KHZ, for
44.1KHZ DIVIDE BY 9", so 509.6 kHz, and with the ACIA's divide by 16, 31 850 baud. MIDI IN goes
through a 6N137 optocoupler. THRU is that signal buffered back out [read, calc].

**Faders.** U64 (74C374) latches the data at the end of a write to 8020h-803Fh. U63 (74C174)
latches BA0-BA4 and R/W at the start of it. U65 (74C138) decodes the latched BA0-BA2 into the
MDACs' CS*, enabled when the latched R/W and BA3 are 0 and FADER STROBE (U62 Q6) is 1. The latched
BA4 picks the dual MDACs' A/B half. With WR* grounded, each MDAC loads on the rising edge of its
CS*, as FADER STROBE goes back to 0 [read].

| Latched BA2-BA0 | MDAC |
|---|---|
| 2 | U3, left input level |
| 3 | U41, right output (A wet, B dry) |
| 4 | U10, right input level |
| 5 | U31, left feedback |
| 6 | U32, left output (A dry, B wet) |
| 7 | U39, right feedback |
| 0, 1 | not connected |

A display access while FADER STROBE is 1 would latch U63 again and move the select.

**NMI.** U213 (74LS74) on BRAINSH: each CLK1KS rising edge pulls NMI low, and NMI RESET (U62 Q7)
at 0 presets it, so the handler writes 0 then 1 to release and re-arm it [read].

## Open items

- U103's equations: where the brain's slot and the refresh slots fall.
- U56's equations: IO ENABLE's range, so the UART's address is inferred.
- The INTERRUPT source on INTSH, and PEL ENABLE's source on GLOBALSH.
- Whether the A/D's channel phase is as the net names say (`../firmware.md`, "Converters").
- U201 is drawn as a 74F74 on CLOCKSH and a 74LS74 on CONVRTSH.
