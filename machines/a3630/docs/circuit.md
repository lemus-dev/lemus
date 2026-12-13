# Circuit: Alesis 3630

Part by part, master (channel A) designators, from the service manual 1.00 (12/11/02,
`private/docs/3630-service-manual-uncropped.pdf`):

- **Master schematic:** PDF page 26 (sheet 1, MSTRSKE rev D).
- **Slave schematic:** page 27 (SLVSKE).
- **Power supply:** page 28 (PWRSKE rev C).
- **3630 parts list:** section 7.10, pages 17-18.
- **ECOs:** section 6.10, pages 14-16.

"Crop" gives the region of `private/docs/service-manual/hires/schematic-master.png` (600 dpi, 5700 x
4050, upright) as x0,y0-x1,y1. The slave sheet is the same circuit with its own designators, and
section 3.40's table gives the links between the two sheets (T1-T10). `core/circuit.h` holds the
values the model uses. `tools/spice/suite.py` checks each control-path stage against ngspice, and
`tools/service/check.py` runs the manual's checks.

Pages 19-20 of the PDF are the NanoCompressor's parts list (TL084, TL082, different designators), not
the 3630's.

## Errors in the documents

| Where | Printed | Evidence | Used |
|---|---|---|---|
| Master sheet, C43 (RMS timing cap) | 0.22 uF | the parts list gives 22 uF electrolytic with C11/29/55, and the slave's C55 is drawn 22 uF | 22 uF |
| QC 4.10, first trim | "Channel B-R49" | Figures 2 and 3 put R66 beside B's output as R24 is beside A's; R49 is B's 2252 trim (the second step) | R24/R66 VCA, R7/R49 detector |
| Master sheet, U9 pin 1 | "+10V = OPEN" | R92 4.7k pulling up against R88 18k into the R84/R124 node gives 11.0 V (ngspice: the gate THRESHOLD deck) | the divider |

## Supply (page 28)

| Part | Value | Notes |
|---|---|---|
| J1, S1 | 9 V AC adapter, POWER | S1 switches the AC |
| D1-D4 | 1N4003 | two half-wave doublers |
| C2-C5 | 1000 uF 25 V | the reservoirs (C3/C4 positive, C2/C5 negative) |
| VR1 / VR2 | 7815 / 7915 | the +-15 V rails |
| C6, C7 | 4.7 uF | regulator outputs; more 4.7 uF bypass caps through the board |

The model's supply (`kUnregOn`, `kUnregTau`, `kUnregDropPerS`, `kDropout`) is estimated, not taken from
the sheet [EST]. It shapes only POWER on and off: the rails rise with the reservoirs, and fall after
the switch.

## Input (crop 200,50-1500,700)

| Part | Value | Notes |
|---|---|---|
| J2 | input | R12 100k to ground |
| C12 | 150 pF | input to ground |
| R14 | 1k | into U2 pin 10 (+) |
| U2 (8,9,10) | LF347 | non-inverting buffer |
| R15 | 6.2k | feedback |
| S2 (rear) | -10/+4 | at -10, R13 (2.2k) from pin 9 to ground: gain 1 + R15/R13 = 3.82 (+11.6 dB) |

U2 pin 8 feeds three places:

- the side-chain send (J3 ring, through R11 2k);
- the VCA (C16);
- T7, the input side of the I/O meter.

J3's tip returns into the detector and the gate, and is normalled to U2 pin 8 when no plug is in.

## VCA and output (crop 2150,30-4300,950)

| Part | Value | Notes |
|---|---|---|
| C16, R23 | 10 uF, 20k 1 % | into U3 (2150A) pin 1 |
| U3 | THAT 2150A | C17 1 uF on pin 7 (V+); R25 5.1k from V- to pin 5 |
| R209 | 33 | EC- (pin 3) to ground |
| R28 | 47 | SYM (pin 4) to the EC+ node |
| R24 | 50k trim | the factory's symmetry trim (QC 4.10), through R27 150k into pin 4 and R208 150k into pin 3 |
| R29, C18 | 100, 1500 pF | the EC+ node to ground: a corner near 800 kHz; not modelled |
| R79 | 33 | the EC+ node to ground |
| U2 (12,13,14) | LF347 | current-to-voltage; R22 22k 1 % with C15 56 pF across it |
| R26 | 470 | output series (the manual's 470 ohm output impedance) |
| S2 (rear), R41, R42 | 6.2k, 2.2k | at -10, the output pad R42/(R41 + R42) |

R22/R23 = 1.1, so the unit passes +0.83 dB with the VCA at 0 dB: the same in bypass, where S10
grounds EC+.

## Detector (crop 300,850-1500,2150)

| Part | Value | Notes |
|---|---|---|
| C11, R8 | 22 uF, 10k | U2 pin 8 (or the side-chain return) into U1 (2252) pin 1 |
| R3 | 560k | pin 2 (IBIAS) to ground; pin 2 sits at V- + 2.1 V (data sheet), so IBIAS = 23 uA |
| R2, C9 | 1k, 10 uF | V+ filter |
| C8 | 1 uF | pin 2 to V- |
| R10 | 1M | pin 6 (CAP) to V- (RT): IT = (1.5 V + 15 V) / 1M = 16.5 uA |
| R4 | 22M | pin 7 to pin 1 (Rf, the data sheet's) |
| R7 | 50k trim | between the rails, through R6 22k into SYM (pin 4); R9 47k from V+ and R5 20 ohm to ground set its centre (the factory's 4.10 trim) |
| S4, first pole | | PEAK: C42 0.1 uF on pin 6 (tau 0.16 ms); RMS: C43 22 uF (tau 35 ms) |
| T1 | | to the slave's S6: linked, the slave 2252's pin 6 joins this one |

Iin0 = sqrt(IBIAS IT) / 2.9 = 6.7 uA. That is -21 dBu at the jack through R8.

## Threshold, knee and ratio (crop 1300,850-2650,1650)

| Part | Value | Notes |
|---|---|---|
| R1, R119, R74 | 6.8k, 10k B (THRESH), 6.2k | +V to -V; the wiper through R18 100k into U2 pin 6 |
| R17 | 3k | U1 pin 7 into U2 pin 6 |
| U2 (5,6,7) | LF347 | inverting; R16 20k with C10 56 pF |
| D8 | 1N4148 | from node A (anode) to U2 pin 7, outside the loop |
| S5, R83 | 1k | SOFT KNEE puts R83 across D8; HARD KNEE leaves it open |
| R120 | 1k B (RATIO) | node A to ground; the wiper to U2 pin 3 |
| R213 | 470 | node A to the wiper, across R120's upper section |
| U2 (1,2,3) | LF347 | non-inverting, 1 + R20/R21 = 1 + 2.2k/1k = 3.2 |

The ngspice deck in `suite.py` ("knee") is this stage.

## Envelope (crop 2200,1050-4700,1750)

All the U8 sections are LM339 comparators wired as followers. Each output is open collector and fed
back to the inverting input, so it pulls its node down to the input and never pushes it up.

| Part | Value | Notes |
|---|---|---|
| R19, R121, C39 | 470, 1M A (ATTACK, rheostat), 0.047 uF | from U2 pin 1 |
| U8 (1,6,7) | LM339 | onto C40 0.47 uF; R78 30k + R122 2M A (RELEASE, rheostat) to ground |
| R82 | 1M | C40's node to S4's second pole |
| S4, second pole | | PEAK joins U8 pin 5 to C40's node (R82 shorted); RMS joins it to U2 pin 1, leaving R82 from U2 pin 1 on C40 |
| U8 (2,4,5) | LM339 | onto C71 0.047 uF, which R76 1.5k + R75 3k pull up to the R215 150 / R214 10k bias (0.22 V); ECO 6.11 |
| R77, C37 | 100k, 0.22 uF | from U8 pin 2 to node N |
| U8 (10,11,13) | LM339 | pulls N down to the R76/R75 tap: two thirds of a gain-reduction step is at once |
| U8 (8,9,14) | LM339 | follows N onto C38 0.047 uF; R80 620 into the EC+ node |

The decks in `suite.py` ("envelope") are this stage, with the EC+ node and the gate idle.

## EC+ node and OUTPUT (crop 4500,550-5650,1450)

| Part | Value | Notes |
|---|---|---|
| R80 | 620 | from the envelope (U8 pin 14) |
| R81, R123 | 3.3k, 10k B (OUTPUT) | R123 across the rails, its wiper through R81 |
| R30 | 560 | from the gate (C19's node) |
| R79 | 33 | to ground |
| S10 | BYPASS | one pole grounds EC+ (bypass); the other grounds N for the GR LEDs (T6) |
| R205 | 4.7k | DUAL: the master's EC+ into the slave's |
| ECO 6.13 | 1k | from U7 pin 2 (the slave VCA's EC+) to ground |

## Gate (crop 1200,1650-4200,2400)

| Part | Value | Notes |
|---|---|---|
| C24, R39 | 1 uF, 4.7k | from J3's return (34 Hz high-pass) into U4 (8,9,10) |
| U4 (8,9,10) | LF347 | inverting, R37 100k: x 21.3 |
| U9 (8,9,14) | LM339 | follower |
| U9 (10,11,13) | LM339 | with R90 10k / R91 10k: the two pull C44 0.1 uF to -\|u4\|; R90 + R91 bring it back |
| T2 | | to the slave's S6: linked, the rectifiers' outputs join |
| U9 (1,6,7) | LM339 | comparator: pin 6 C44's node, pin 7 the R124 wiper |
| R85, R86 | 10k, 100 | the R124 10k A (THRESH) bottom end |
| R84 | 8.2k | from V- to R124's top |
| R88 | 18k | hysteresis, from the output to R124's top |
| R92 | 4.7k | pull-up |
| R93, D9, C45 | 4.7k, 1N4148, 0.1 uF | the hold: the output charges C45 |
| R89 | 1M | C45 to V- |
| D10 | 1N4148 | holds C45 a diode under ground |
| U9 (2,4,5) | LM339 | C45 against ground; R94 20k pull-up, R31 4.7k into Q1 (2N4403) |
| Q1, R33 | 270 | holds C20 1 uF at ground while open |
| R125, R95, R87 | 1M A (RATE, rheostat), 10k, 30k | take C20 to -11.25 V when closed |
| U4 (5,6,7) | LF347 | buffers C20; D5 (1N4148), R32 1k, C19 1 uF and R30 560 into EC+ |
| T3 | | linked, the slave's gate LEDs show this gate |

The gate decks in `suite.py` are this stage: "gate THRESHOLD comparator", "gate detector" and "gate
mix".

## Metering (LED board; crop 100,2550-5650,3500)

| Part | Value | Notes |
|---|---|---|
| GR ladder | R146 ... R134 (2k x 6, 6.2k x 3, 10k x 3) from ground; R133 8.2k to ground and R135 20k from V- at its top | 12 comparators (U12-U14) read N: -1 ... -30 |
| S9 | INPUT/OUTPUT | IN = U2 pin 8 (T7), OUT = the output before S2 (T8) |
| R206 | 100k | S9's common to ground |
| U18 (two sections) | LM339 | one follows x, the other, through R168 10k / R167 10k, -x: they pull C66 4.7 uF to -\|x\|, and R168 + R167 bring it back to x |
| I/O ladder | R151 ... R162 (680, 560, 1k, 2k, 3.3k, 4.7k, 3.3k, 3.9k, 5.1k, 6.2k, 8.2k, 10k); R163 20k, R164 47k | 12 comparators (U15-U17) read C66: -30 ... +6; 0 lights at a sine's peak of 1.745 V, +4.0 dBu |
| GATE LEDs | R165 2k, D21 (1N5231B 5.1 V), R166 2k | U4 pin 7 to OPEN (green) and CLOSE (red) |
| Q3-Q6 | 2N4403 | constant-current LED strings; ECO 6.12 adds 0.1 uF from Q6's collector to -15 V (power-up oscillation) |

The ladders are an ngspice deck in `suite.py` ("ladders").

## Not modelled

- R29/C18 on the EC+ node (its corner is near 800 kHz), C10/C15 56 pF across the op-amps' feedback
  (corners above 100 kHz), C12 150 pF at the input.
- The LM339s' 1.3 us response, and the LF347s' slew (13 V/us).
- J3's send (the ring, through R11): no output. Its return (the tip) is the plugin's side-chain
  where a plug is in (improvements.md), otherwise the normalled U2 pin 8.
