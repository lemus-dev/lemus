# Front panel, left-hand controller and interconnect wiring

Everything of the Minimoog Model D that is not on a printed circuit board: the panel's pots,
switches, jacks and loose resistors, the left-hand controller (LHC), the keyboard's plug, and which
board pin carries what. This is the net list the block netlists take their inputs, controls and
loads from; each board's own circuit is in its own note (`contour.md`, `keyboard.md`, `noise.md`,
`modmix.md`, `power.md`, the filter and oscillator notes).

## 0. Sources, conventions

| Key | What | File (all under `private/minimoog/docs/`) |
|---|---|---|
| **IC** | Service manual fig 9-17, *Interconnecting Wiring Diagram*: the schematic-style net list | `schematic/sm-fig9-17-interconnecting-wiring.png` (5958 × 3084) |
| **FP** | Fig 9-16, *Front Panel Assembly Wiring Diagram*: the pictorial harness, every lug numbered, crossings drawn as hops; its connector tables CO1A, CO1B, CO2A, CO2B, CO3, CO4 (each board connector pin: wire colour and the lug it goes to) and the Board 5 distribution list | `schematic/sm-fig9-16-front-panel-assembly-wiring.png` (5988 × 3131) |
| **LHC** | Fig 9-12, *Left Hand Controller Schematic* | `schematic/sm-fig9-12-left-hand-controller-schematic.png` |
| **LHA** | Fig 9-15, *LHC Assembly and Transformer Wiring*: the LHC's physical wiring, the SO4 (keyboard) and SO5 (LHC) socket tables | `schematic/sm-fig9-15-lhc-assembly-transformer-wiring.png` |
| **B2** | Fig 9-7, board 2 schematic (contour generators, keyboard circuit, the keyboard's reference wiring) | `schematic/sm-fig9-07-contour-keyboard-board2-schematic.png` |
| **B3** | Fig 9-8, board 3 schematic | `schematic/sm-fig9-08-power-supply-board3-schematic.png` |
| **RAM** | R. A. Moog drawings: 1449 LHC (`ram-08`), 1448 waveform switching (`ram-12`), 1429 block diagram (`ram-13`) | `schematic/ram-*.png` |
| **PL** | Parts lists: Table 7-2 *Front Panel Assembly* (resistors) and Table 7-3 *Front Panel and LHC* (pots, switches, jacks) | `service/fjp-parts-lists-150dpi/replacement-parts-700.gif`, `schematic/sm82-p40-table7-2-fig7-1-front-panel-parts.png` |
| **SM** | Service manual text (theory §2, adjustment §5) | `service/minimoog-204d-service-manual-norlin-ocr.pdf` |
| **OM** | Operation manual | `papers/general/moog_minimoog_owners_manual_original.txt` |
| **ERR** | Lightner's errata to the service manual | `papers/general/lightner_minimoog_service_manual_errata.txt` |

Crop positions are fractions of the image, `x0-x1, y0-y1`. Every connection below was read on IC
and checked against FP's lugs and connector tables; where they differ, §9 says which is taken and
why.

**Designators.** Panel parts (R1-R59, SW1-SW21, J1-J7, SO1-SO5, B1, B2, F1-F3) and LHC parts
(R1401-R1403, SW1401, SW1402, J1401, J1402) are as FP, LHC and PL print them. Boards reuse the same
numbers (board 2 has its own R13, R16, R17, R19, R1, R2 …), so a board part is always written with
its board: "board 2 R13" is the 4.7K on Q8's base, "R13" alone is the panel's LOUDNESS ATTACK pot.
Board pins are written "board 2 pin 14B" or `B2-14B`; the panel's connectors are CO1A/CO1B (board 1,
rows A and B), CO2A (board 2, keyboard circuit, 14 ways), CO2B (board 2, contour circuit, 22 ways),
CO3 (board 3), CO4 (board 4).

**Pot terminals.** Moog numbers a pot's lugs 1 (CCW end), 2 (wiper), 3 (CW end): LHC prints it on
both wheels ("CW (3)", "CCW (1)"). FP's panel pots use the same lug numbers. Taking 3 = CW for the
panel pots gives every control the direction the manuals describe (SUSTAIN, AMOUNT, VOLUME and the
mixer levels rise clockwise; ATTACK, DECAY and GLIDE get longer clockwise; MODULATION MIX is OSC 3
at the left, noise at the right, OM line 523, SM 5.37; CUTOFF rises clockwise, SM 5.18), so it is
taken throughout.

**Controls** in the netlists: rotation 0 = fully anticlockwise (the lowest dial number) to 1 = fully
clockwise; a switch element closes at ≥ 0.5 (`!name` closes below). Names are in §8.

**Rails** (from Board 5's distribution, §7.5): `+10` and `-10` are the regulated ±10 V of board 3,
`+15` the raw positive supply, GND. The panel's +10 V for pots comes from Board 5 lug 1A (RED).

## 1. Panel pots

| Pot | Panel name | Value, taper (PL) | Lug 3 (CW) | Lug 2 (wiper) | Lug 1 (CCW) | Read at |
|---|---|---|---|---|---|---|
| R1 | TUNE | 5K linear | +10 (RED[BRN]; R56 also starts here) | → board 1 pin 5A (CO1A-5 GRN) | → R22 5.1K → GND | IC 0.34-0.44, 0.15-0.36; FP 0.73-1.0, 0.34-0.70 |
| R2 | GLIDE | 5M, "No. 1 taper" (PL); "5M AUDIO" (IC) | open | ↔ SO5-7 (VIO) = board 2 pin 8A (output to glide) | ↔ SO5-6 (BLUE) = board 2 pin 7A (input from glide) | IC 0.77-0.93, 0.66-0.77; FP same |
| R3 | MODULATION MIX | 25K linear | ↔ board 3 pin 3 (CO3-3 ORN) and R23 24K ← OSC 3 waveform | GND (WHT[RED]) | ↔ board 3 pin 4 (CO3-4 GRY) and R24 24K ← SW14 lug 2 (modulation noise) | IC 0.075-0.16, 0.18-0.33; FP 0.795-0.89, 0.42-0.58 |
| R4 | OSCILLATOR-2 FREQUENCY | 5K linear | lug 1 +10 (RED[BRN], counterclockwise), lug 3 R35 5.1K → GND (FP, Fig. 9-16) | → board 1 pin 12A (CO1A-12) | | IC 0.48-0.76, 0.34-0.70; oscillator note |
| R5 | OSCILLATOR-3 FREQUENCY | 5K linear | lug 1 +10 (RED[BRN], counterclockwise), lug 3 BLUE → R41 5.1K → GND (FP, Fig. 9-16) | → board 1 pin 9A (CO1A-9 W/ORN) | | same |
| R6 | OSCILLATOR-1 VOLUME (mixer) | 25K linear | ← SW6 output (OSC 1 waveform) | → R45 33K → SW9 | GND | IC 0.655-0.77, 0.36-0.52; FP 0.54-0.64, 0.27-0.40 |
| R7 | OSCILLATOR-2 VOLUME | 25K linear | ← SW7 output | → R47 33K → SW11 | GND | IC 0.655-0.77, 0.06-0.30; FP 0.53-0.60, 0.30-0.68 |
| R8 | OSCILLATOR-3 VOLUME | 25K linear | ← SW8 output (also R23 → R3) | → R49 33K → SW13 | GND (shielded) | same |
| R9 | EXTERNAL INPUT VOLUME | 1M audio | ← J6 tip | → board 4 pin 11 (CO4-11 BLK, shielded) | GND and the shield, → board 4 pin 12 (CO4-12) | FP 0.42-0.56, 0.04-0.21 and CO4; IC 0.745-0.84, 0.18-0.35 (§9 item 3) |
| R10 | NOISE VOLUME | 25K linear | ← SW14 lug 5 (audio noise, BLUE) | → R48 11K → SW12 | GND | FP 0.48-0.56, 0.47-0.62 |
| R11 | CUTOFF FREQUENCY | 5K linear | +10 (RED[BRN]) | → R55 200K → filter control sum (§4) | −10 (BLK, Board 5 lug 3B) | FP 0.24-0.51, 0-0.38; IC 0.64-0.78, 0.60-0.80 |
| R12 | FILTER ATTACK TIME | 1M audio | open | ↔ board 2 pin 10B (CO2B-10 W/VIO) and R15's wiper (C5) | ↔ board 2 pin 14B (CO2B-14 W/YEL): "to attack", Q5 through board 2 R7 100 | FP 0.24-0.51, 0.34-0.70; IC 0.77-0.93, 0.66-0.77 |
| R13 | LOUDNESS ATTACK TIME | 1M audio | open | ↔ board 2 pin 9B (CO2B-9 BLUE) and R16's wiper (C2) | ↔ board 2 pin 18B (CO2B-18 W/GRY): Q16 through board 2 R42 100 | same; IC 0.76-0.92, 0.53-0.64 |
| R14 | EMPHASIS | 50K reverse audio | ↔ board 4 pin 6 (CO4-6 W/YEL) | ↔ board 4 pin 7 (CO4-7 VIO) | open | FP 0.24-0.51, 0-0.38; IC 0.75-0.88, 0.34-0.56 |
| R15 | FILTER DECAY TIME | 1M audio | open | ↔ board 2 pin 10B (from R12's wiper, BLUE) | ↔ board 2 pin 13B (CO2B-13 W/ORN): "to decay", Q7's collector | as R12 |
| R16 | LOUDNESS DECAY TIME | 1M audio | open | ↔ board 2 pin 9B (from R13's wiper, BLUE) | ↔ board 2 pin 17B (CO2B-17 GRY): Q18's collector | as R13 |
| R17 | AMOUNT OF CONTOUR | 5K linear (IC writes "56", §9 item 5) | ← board 2 pin 11B (CO2B-11 W/BRN, filter contour out) | → board 4 pin 16 (CO4-16 W/BLUE) | GND | FP 0.08-0.27, 0.24-0.36; IC 0.80-0.86, 0.47-0.53 |
| R18 | FILTER SUSTAIN LEVEL | 5K linear | +10 (RED[BRN]) | → board 2 pin 12B (CO2B-12 W/GRN) | GND | FP 0-0.27, 0.34-0.70; IC 0.77-0.93, 0.66-0.77 |
| R19 | LOUDNESS SUSTAIN LEVEL | 5K linear | +10 (Board 5 lug 1A, RED) | → board 2 pin 16B (CO2B-16 ORN) | GND | FP same; IC 0.76-0.92, 0.53-0.64 |
| R20 | VOLUME (main) | 5K linear | ← board 4 pin 21 (CO4-21 BRN, VCA out) | → MAIN OUTPUT switch SW19 (§5) | GND | FP 0.08-0.27, 0.24-0.36; IC 0.745-0.86, 0.07-0.20 |
| R21 | PHONES VOLUME | 5K linear | ← board 4 pin 22 (CO4-22 W/VIO) | → board 3 pin 7 (CO3-7 VIO, headphone amp in) | GND | FP 0-0.27, 0.34-0.70; IC 0.73-1.0, 0-0.38 |
| R1402 | MOD wheel | 50K audio, "90° rotation used from counterclockwise stop to center", "1.2K when fully forward" | open | ↔ the modulation line (LHC pins 1 and 2) | GND (LHC pin 5) | LHC; LHA 0.02-0.36, 0.50-0.66; RAM 1449 |
| R1403 | PITCH wheel | 25K linear, "90° rotation used", "15K to ground at detent" | +10 (LHC pin 4) | → LHC pin 3, PITCH BEND OUT → board 1 pin 4A | GND (LHC pin 5) | same |

Notes:

- **ATTACK and DECAY** are rheostats: the track from lug 1 to the wiper, lug 3 left open (FP draws
  no wire on it; IC draws a stub). The resistance between the transistor switch and the timing
  capacitor is 0 at dial 0 and the full 1M at dial 10, along the audio taper. Both wipers of a
  contour generator are tied (R12-2 to R15-2 and R13-2 to R16-2 by a BLUE jumper on the panel) and go
  to the board on one wire each (10B, 9B).
- **GLIDE** likewise: R(1–2) between board 2 pins 7A and 8A, shorted when the GLIDE switch is off
  (§6).
- **MODULATION MIX** pans by grounding: its wiper is grounded, so at CCW (0) board 3 pin 4 (noise
  side) is shorted and only OSC 3 reaches the amplifier, at CW (1) pin 3 (OSC 3 side) is shorted
  and only noise does; each input sees 24K in series and the pot's two halves to ground.
- **MOD wheel** is a variable shunt, not a divider: board 3's output (through its R57 1K) arrives on
  LHC pin 2, pins 1 and 2 are joined in the LHC, and R1402's wiper shunts that line to ground
  through R(1–2): 0 Ω wheel down (no modulation), about 1.2 kΩ fully forward. SM table 5-4 sets it:
  "Rotate the modulation potentiometer fully counterclockwise. Turn MOD. wheel down to its physical
  limit".
- **PITCH wheel** detent: SM table 5-4, "Adjust the pitch potentiometer for a reading of 15.3k ohms"
  between the orange (wiper) and green (ground) wires, 15-15.6K in the detent: the wiper sits at
  61 % of the track, 6.12 V unloaded. "90° rotation used": the electrical rotation of the pot is
  not given (with 300° the wheel covers ±15 % of the track around the detent, ±3.75 kΩ; with 270°,
  ±4.2 kΩ).
- **Loose resistors on the panel** (PL Table 7-2, all ±5 % ½ W unless said): R22 5.1K (TUNE's
  bottom; PL's description says 3.3K but its part number 852-512512 is 5.1K, and IC and FP both
  print 5.1K), R23 and R24 24K (mod mix feeds), R50 24K (pink noise to the audio side of SW14),
  R45, R46, R47, R49 33K and R48 11K (mixer), R51 100K, R52 33K, R53 300K, R54 150K, R55 200K
  (filter control), R56 33K (J3's bias), R57 33K and R58 1K (LOW OUT divider, not in PL). The
  waveform and range switch resistors (R25-R44, R59) belong to the oscillator note.

## 2. Panel switches

All the rocker switches are DPDT (PL: S1, S2, S15, S16, S17 orange; S18, S19 blue; S20 black;
S1401, S1402 white) with lugs 1-2-3 and 4-5-6, 2 and 5 the commons. Except SW14 (two different
poles) and SW16 (one pole used), FP wires both poles in parallel (jumpers 1–4, 2–5, 3–6), so each
acts as one SPDT: common = 2/5, "OFF" throw = 1/4, "ON" throw = 3/6 (IC's OFF/ON labels).

| Switch | Panel name | Common (2/5) | OFF throw (1/4) | ON throw (3/6) | Read at |
|---|---|---|---|---|---|
| SW1 | OSCILLATOR MODULATION | → board 1 pin 7A, MOD (CO1A-7 VIO) | GND (also R22's ground end) | ← the modulation line, SO5-1 (BRN); lug 6 carries it on (BLUE) to SW15-6 | FP 0.73-1.0, 0.34-0.70 (IC omits SW1, §9 item 13) |
| SW2 | OSC. 3 CONTROL | board 1 pins 10A, 15A, 16A (CO1A-10 → SW2-1, CO1A-15 → SW2-6, CO1A-16 → SW2-5): the oscillator note | | | FP; IC 0.42-0.53, 0.31-0.52 |
| SW3, SW4, SW5 | OSC 1, 2, 3 RANGE (rotary, 2 pole 6 position) | wipers (lug 13) → board 6 pins 5, 8, 2; CO1A-17, -18, -19 → SW3-6, SW4-6, SW5-6, CO1A-20 → SW5-1; the oscillator note | | | FP, IC |
| SW6, SW7, SW8 | OSC 1, 2, 3 WAVEFORM (rotary) | wiper (lug 13) → R6, R7, R8 lug 3 (SW8 also → R23); lug 14 = pulse width to board 1 22B, 18B, 16B; the oscillator note | | | FP, IC, RAM 1448 |
| SW9 | MIXER OSCILLATOR-1 | ← R45 33K ← R6 wiper | GND | mixer bus → board 4 pin 4 | §3 |
| SW10 | MIXER EXTERNAL INPUT | ← R46 33K ← board 4 pin 17 (preamp out) | board 4 pin 17 itself (R46 shorted) | mixer bus | §3 |
| SW11 | MIXER OSCILLATOR-2 | ← R47 33K ← R7 wiper | GND | mixer bus | §3 |
| SW12 | MIXER NOISE | ← R48 11K ← R10 wiper | GND | mixer bus | §3 |
| SW13 | MIXER OSCILLATOR-3 | ← R49 33K ← R8 wiper | GND | mixer bus; lug 3 → board 4 pin 4 (CO4-4 BLK, shielded) | §3 |
| SW14 | NOISE WHITE / PINK | two poles, §3.2 | | | IC 0.075-0.16, 0.18-0.33; FP 0.42-0.52, 0.47-0.60 |
| SW15 | FILTER MODULATION | → R52 33K → filter control sum | GND | ← modulation line (from SW1-6) | §4 |
| SW16 | KEYBOARD CONTROL 1 | one pole: lug 5 = R53 300K's far end | lug 4: keyboard CV (R53 shorted) | lug 6: filter control sum | §4 |
| SW17 | KEYBOARD CONTROL 2 | R54 150K's far end (R54 from lug 1 to lug 2) | keyboard CV, board 2 pin 5A (CO2A-5 → SW17-1; R54 shorted) | filter control sum; lug 3 → board 4 pin 5 (CO4-5 BLK, shielded) | §4 |
| SW18 | A-440 | → board 4 pin 14 (CO4-14 W/YEL to lugs 2 and 5) | open | +10 (RED[BRN]) | FP 0-0.27, 0.34-0.70; IC 0.73-1.0, 0-0.38 |
| SW19 | MAIN OUTPUT (IC calls it SW18 too) | → J4 tip (HI OUT) | GND | ← R20 wiper | FP 0.08-0.20, 0.24-0.36; §5, §9 item 4 |
| SW20 | POWER | mains; `power.md` | | | |
| SW21 | 115/230 selector | mains; `power.md` | | | |
| SW1401 | DECAY (LHC) | §6 | | | |
| SW1402 | GLIDE (LHC) | §6 | | | |

## 3. The MIXER

### 3.1 Sources, levels, switches, the bus

```
OSC 1 wave (SW6 lug 13) ── R6 25K lin (3)─(1) GND ; wiper (2) ── R45 33K ── SW9  common ──ON── bus
EXT  (board 4 pin 17)   ── R46 33K ─────────────────────────────────── SW10 common ──ON── bus  (OFF: R46 shorted to pin 17)
OSC 2 wave (SW7 lug 13) ── R7 25K lin ; wiper ── R47 33K ──────────── SW11 common ──ON── bus
NOISE (SW14 lug 5)      ── R10 25K lin ; wiper ── R48 11K ─────────── SW12 common ──ON── bus
OSC 3 wave (SW8 lug 13) ── R8 25K lin ; wiper ── R49 33K ──────────── SW13 common ──ON── bus
bus (SW9..SW13 lugs 3/6) ── shielded ── board 4 pin 4 (the filter board's audio input)
OFF throws of SW9, SW11, SW12, SW13 (lugs 1/4) ── GND
```

- Values: R45, R46, R47, R49 33K and R48 11K (IC, FP, PL Table 7-2: 852-512333 / 852-512113).
  Every level pot is 25K linear (PL), lug 3 the source, lug 1 ground, the wiper into the series
  resistor (IC 0.655-0.77, 0.06-0.52; FP 0.53-0.64, 0.27-0.68 and 0.48-0.56, 0.47-0.62).
- A source switched ON puts its series resistor on the bus; switched OFF, it puts that resistor's
  end to ground, so the level pot's wiper keeps the same 33K (11K) load either way. The bus itself
  is a plain node on the panel: what it is summed into (its input resistance, the base of Q29 per
  SM 2.8) is board 4's, in the filter note. Each ON source therefore drives board 4 pin 4 through
  R_wiper + 33K (11K for noise), with R_wiper the pot's wiper resistance, up to 6.25 kΩ at mid
  rotation.
- EXT INPUT is different: its series resistor is between the preamp's output (board 4 pin 17, CO4-17
  ORN → SW10-4) and the switch common; OFF shorts R46 and leaves the bus open. Nothing grounds the
  preamp output.
- The noise source has a third of the others' series resistance (11K), and its own 24K before the
  switch on the PINK side (§3.2).

### 3.2 NOISE switch SW14 (two different poles)

| Lug | Wire | IC | FP |
|---|---|---|---|
| 1 | ← board 3 pin 2, RED noise (CO3-2 BRN) | ✓ | ✓ |
| 2 | common of pole A → R24 24K → R3 lug 1 (board 3 pin 4): the MODULATION noise | ✓ | ✓ |
| 3 | ← board 3 pin 6, PINK noise (CO3-6 W/BLUE) | ✓ | ✓ |
| 4 | ← R50 24K ← lug 3 (pink) | ✓ | ✓ |
| 5 | common of pole B → R10 lug 3: the AUDIO noise (BLUE) | ✓ | ✓ |
| 6 | ← board 3 pin 5, WHITE noise (CO3-5 W/BRN) | ✓ | ✓ |

WHITE position: 5–6 (audio = white) and 2–3 (modulation = pink). PINK position: 5–4 (audio = pink
through R50 24K) and 2–1 (modulation = red). SM 2.2.3: "White or pink noise is used for audio and
pink or red for modulation". Read at IC 0.075-0.16, 0.18-0.33 (zoom 0.08-0.14, 0.24-0.33) and FP
0.42-0.52, 0.47-0.60. Which slider position is WHITE is not drawn; the panel legend has WHITE at the
top, PINK at the bottom (PL fig 7-1). Control `noisesel`: 0 = WHITE, 1 = PINK.

## 4. Filter control sum (board 4 pin 5) and the modulation routing

All on the panel, summed on one node, the lug-6 side of SW16 = lugs 3/6 of SW17, and carried to
board 4 pin 5 ("FILTER CONT. IN") on a shielded wire (CO4-5 BLK → SW17-3). Read at IC 0.64-0.78,
0.50-0.80 (zoom 0.66-0.77, 0.50-0.72) and FP 0.355-0.43, 0.26-0.49.

| Into the sum | Through | From | Switch |
|---|---|---|---|
| FILTER EXT CONTROL IN (J2) | R51 100K | J2 tip; J2's normal contact grounds the tip with no plug (J2 lugs 2–3 jumpered). R51 is soldered between SW16 lug 2 (used as a tie point: SW16's second pole has nothing on lugs 1 and 3) and SW16 lug 6 | none |
| Modulation | R52 33K | the modulation line | SW15 FILTER MODULATION: ON = line, OFF = R52's input grounded |
| Keyboard × 1/3 | R53 300K | board 2 pin 5A (keyboard CV) | SW16 KEYBOARD CONTROL 1: ON = R53 into the sum, OFF = R53 shorted (both ends on the CV) |
| Keyboard × 2/3 | R54 150K | board 2 pin 5A | SW17 KEYBOARD CONTROL 2, likewise |
| CUTOFF FREQUENCY | R55 200K | R11 wiper, R11 across −10 (CCW) … +10 (CW) | none |

Scale: board 4's control input is 1 V/octave through 100K (SM 5.16: +2.00 V on the FILTER CONTROL
jack takes 440 Hz to 1760 Hz). Both KEYBOARD switches on give 300K ∥ 150K = 100K, full tracking;
switch 1 alone a third (SM 5.15: three octaves of keyboard move the filter one octave, 440 → 880
Hz); switch 2 alone two thirds. CUTOFF's ±10 V through 200K is ±5 V at the 100K scale: ±5 octaves,
one dial division per octave (SM 5.18: two octaves take "approximately 2 divisions"; the dial reads
−5 … +5). The modulation enters 3× as strongly as a 100K input.

**The modulation line.** Board 3 pin 1 (mod mix out, CO3-1 YEL) → SO5-2 → LHC pin 2, joined in the
LHC to pin 1, shunted to ground by the MOD wheel (§1) → SO5-1 (BRN) → SW1 lugs 3/6 (OSCILLATOR
MODULATION) and on, from SW1-6 (BLUE), to SW15 lugs 6/3 (FILTER MODULATION). SW1's common → board 1
pin 7A. IC 0.2-0.32, 0.75-0.95 for the LHC wires (traced across the sheet to board 1 7A and board 3
pin 1), FP 0.73-1.0, 0.34-0.70 for SW1 (the BLUE from SW1-6 runs left at FP y 0.21 to SW15-6).

## 5. Outputs, external inputs, jacks

| Jack | Name | Wiring | Read at |
|---|---|---|---|
| J1 | EXT OSC CONT. IN | tip → board 1 pin 8A (CO1A-8 GRY); normal contact and sleeve to ground (via SO1-1) with no plug | IC 0.34-0.44, 0.15-0.36; FP 0.78-0.98, 0.06-0.18 |
| J2 | FILTER EXT CONTROL IN | tip → R51 100K → filter sum; normal contact = sleeve = GND | IC 0.66-0.77, 0.50-0.72; FP same as J1 |
| J3 | EXT LOUDNESS CONTROL IN | tip → board 4 pin 10 (CO4-10 W/ORN); normal contact → R56 33K → +10: with no plug, pin 10 is fed +10 V through 33K ("This shorting jack applies a positive bias which keeps the VCA stage ON", SM 2.9) | IC 0.745-0.84, 0.18-0.35; FP 0.78-0.98, 0.06-0.18 |
| J4 | HIGH OUTPUT (HI OUT) | tip ← SW19 common; R57 33K from J4 tip to J5 tip; sleeve GND | IC 0.745-0.86, 0.07-0.20; FP 0.42-0.56, 0.04-0.21 |
| J5 | LOW OUTPUT (LO OUT) | tip = R57/R58 junction; R58 1K to GND: HI × 1/34 (−30.6 dB) behind 970 Ω (spec: "15 millivolts typical, with 1K ohm output impedance") | same |
| J6 | EXT SIGNAL INPUT | tip → R9 lug 3; normal contact = sleeve = GND (no plug: R9's top grounded) | same |
| J7 | PHONES | tip and ring joined ← board 3 pin 8 (CO3-8 YEL, headphone amp out); sleeve → GND (Board 5 lug 2A) | FP 0-0.27, 0.34-0.70 (IC differs, §9 item 1) |
| SO1 | S-TRIG (2-pin Cinch-Jones) | pin 2 → board 2 pin 19B (CO2B-19 VIO); pin 1 → GND. A switch closure (S-trigger) between them grounds board 2's R49 220 Ω | FP 0.78-0.98, 0.06-0.18; IC 0.76-0.92, 0.53-0.64 |
| SO2, SO3 | REGULATED DC POWER OUT | pin 1 +10, pin 2 GND, pin 3 −10 (SM 5.6) | FP 0-0.27, 0-0.38 |
| J1401, J1402 | DECAY, GLIDE jacks (LHC) | §6 | |

- **Main output.** board 4 pin 21 → R20 VOLUME lug 3, lug 1 GND; R20's wiper → SW19 lugs 3/6
  (ON); SW19's common → J4; SW19 lugs 1/4 (OFF) → GND. MAIN OUTPUT off grounds HI OUT and LO OUT
  and leaves VOLUME's wiper unloaded (FP). The phones are on their own path and keep playing.
- **Phones.** board 4 pin 22 → R21 lug 3, lug 1 GND, wiper → board 3 pin 7 (headphone amp in, AC
  coupled there), board 3 pin 8 → J7.
- **EXTERNAL INPUT.** J6 → R9 1M audio (lug 3; lug 1 GND) → wiper → board 4 pin 11 on a shielded
  wire whose shield is board 4 pin 12 → the preamp (SM: "a 200 gain amplifier") → board 4 pin 17 →
  R46/SW10 (§3). The OVERLOAD lamp B1 (16ESB) is between +15 (Board 5 lug 4, W/RED) and board 4
  pin 19 (CO4-19 YEL), which board 4's lamp driver sinks.
- **A-440.** SW18 ON puts +10 on board 4 pin 14 (the reference oscillator's supply).

## 6. Left-hand controller and its 12-pin connector

PL-2 on the LHC (12-pin Cinch-Jones plug) mates with SO5 under the panel. Pin functions are LHC's
labels; the panel side is LHA's SO5 table (0.38-1.0, 0.50-0.66) and FP's CO tables; the routes were
also traced pin by pin across IC (0.2-0.32, 0.75-0.95 to the boards).

| Pin | LHC label | Inside the LHC (LHC, LHA, RAM 1449) | Panel side (SO5) |
|---|---|---|---|
| 1 | MODULATOR MIX OUT TO OSCILLATOR & FILTER | joined to pin 2; R1402 wiper | → SW1 lug 3 (BRN): OSC MOD, and on to SW15 (FILTER MOD) |
| 2 | MODULATION MIX IN FROM CARD NO. 3 | joined to pin 1 | ← board 3 pin 1 (CO3-1 YEL) |
| 3 | PITCH BEND OUT | R1403 wiper ("15K to ground at detent") | → board 1 pin 4A, BEND (CO1A-4 ORN) |
| 4 | +10 | R1403 lug 3 (CW) | ← Board 5 lug 1A (RED) |
| 5 | GROUND | R1402 lug 1, R1403 lug 1, J1401/J1402 sleeves | ← Board 5 lug 2A (WHT) |
| 6 | GLIDE OUT | SW1402 common (lug 2) | ↔ board 2 pin 7A (CO2A-7 BLUE) and R2 lug 1 |
| 7 | GLIDE RETURN | J1402 lug 3 (tip spring) | ↔ board 2 pin 8A (CO2A-8 VIO) and R2 lug 2 (wiper) |
| 8 | FINAL FILTER DECAY | joined to 9 and 12 (PL-2 jumpers) | ← board 2 pin 6B (CO2B-6 W/GRY): filter sustain node through CR2 |
| 9 | FINAL LOUDNESS DECAY | joined to 8 and 12 | ← board 2 pin 15B (CO2B-15 W/VIO): loudness sustain node through CR9 |
| 10 | CONTOUR GEN. DUMP | SW1401 lug 3 and R1401 1.5K (§6.1) | ← board 2 pins 2B and 8B (CO2B-2, CO2B-8, both W/BLU): C5 through CR7 and C2 through CR4 |
| 11 | CONTOUR GEN. "V" TRIG OUT (drawn 9.3 V high, 0.2 V low) | J1401 lug 3 (tip spring) | ← board 2 pin 21B (CO2B-21 W/GRN): Q12's collector |
| 12 | CONTOUR GEN. "V" TRIG OUT (9.3 / 0.1 V) | joined to 8 and 9 | ← board 2 pin 22B (CO2B-22 W/YEL): Q12's collector |

### 6.1 DECAY (SW1401, R1401 1.5K, J1401)

As built (LHA 0.02-0.36, 0.64-0.98): pin 10 → SW1401 lug 3; R1401 1.5K from lug 3 to lug 2 (the
common); lug 1 → J1401 lug 2 (its normally closed contact, tied to lug 4, the ring spring); J1401
lug 3 (tip spring, resting on lug 2) → pin 11; lug 1 (sleeve) GND.

- DECAY **ON** (common to lug 3): R1401 shorted, lug 1 open: pin 10 is connected to nothing. The
  timing capacitors' dump diodes CR7/CR4 float, and on release C5/C2 fall through the DECAY pots
  to the sustain nodes, which pins 8/9 → 12 (Q12) pull down: the final decay equals the initial one
  (SM 2.10).
- DECAY **OFF** (common to lug 1): pin 10 → R1401 1.5 kΩ → J1401 normal contact → pin 11 →
  Q12's collector: on release Q12 dumps C5 and C2 through CR7/CR4 and 1.5 kΩ. SM 2.10: "In the
  final DECAY OFF position, CR7 is coupled through a 1.5K resistor to the collector of Q12".
- A plug in J1401 lifts the tip spring off lug 2: the dump path opens (decay as if ON) unless the
  plug's tip and ring are joined (a footswitch between them restores the OFF behaviour). SM 5.22:
  "Turn DECAY switch off and insert a plug in the DECAY jack receptacle. The operation should be
  the same as having the DECAY switch on."
- LHC and RAM 1449 draw pin 10 to the switch's common instead, which would leave R1401 shorted in
  both positions and dump with 0 Ω; ERR: "Pin 10 actually goes to pin 3 of switch". LHA's assembly
  drawing agrees with ERR (W/BLU from PL-2 pin 10 to SW1401 lug 3, the 1.5K across lugs 3 and 2),
  and so does SM 2.10. Taken: ERR/LHA.
- Netlist (pins 10 and 11 on board 2's 2B/8B and 21B nets): `R1401 dump d1401 1.5k`,
  `SDECAY d1401 vtrig !decaysw` (closed when DECAY is off); `decaysw` 1 = ON.

### 6.2 GLIDE (SW1402, J1402)

Pin 6 → SW1402 common (lug 2); lug 1 → J1402 lug 2 (normally closed, tied to lug 4); J1402 lug 3
(tip spring) → pin 7; lug 3 of SW1402 open; J1402 lug 1 GND (LHC; LHA 0.02-0.36, 0.64-0.98; RAM
1449). GLIDE **OFF**: pins 6 and 7 shorted through the switch and the jack's normal contact, R2
bypassed: no glide. GLIDE **ON**: open, R2 (5M, between the same two nets on the panel) sets the
glide. A plug in J1402 opens the short (glide on) unless the plug joins tip and ring. Netlist:
`SGLIDE b2_7a b2_8a !glidesw` in parallel with `P2 r2cw b2_8a b2_7a 5meg glide <taper>` (lug 3 open:
any otherwise unconnected node); `glidesw` 1 = ON.

### 6.3 Wheels

R1402 and R1403 are in §1. PITCH: pin 4 (+10) → R1403 lug 3, lug 1 → pin 5, wiper → pin 3 → board
1 pin 4A. MOD: §1 and §4.

## 7. Board pins

### 7.1 Board 1, oscillators (only the pins; the circuit is the oscillator note's)

| Pin | Signal | To | | Pin | Signal | To |
|---|---|---|---|---|---|---|
| 1A | +10 | Board 5 1B | | 1B | +10 SENSE | board 3 pin 13 (CO3-13) |
| 2A | GND | Board 5 2B | | 2B | +10 SENSE | board 3 pin 14 |
| 3A | −10 | Board 5 3A | | 3B | GND SENSE | board 3 pin 15 |
| 4A | BEND | SO5-3 | | 4B | GND SENSE | board 3 pin 16 |
| 5A | TUNE | R1 wiper | | 5B | −10 SENSE | board 3 pin 19 |
| 6A | KBD PITCH | board 2 pin 4A | | 6B | −10 SENSE | board 3 pin 20 |
| 7A | MOD | SW1 common | | 7B | OSC 3 REV SAW (Fig. 9-17 labels it SAW) | SW8 lug 2 |
| 8A | EXT (osc control) | J1 tip | | 8B | OSC 2 SAW | SW7 lug 3 |
| 9A | OSC 3 FREQ | R5 wiper | | 9B | OSC 1 SAW | SW6 lug 3 |
| 10A | OSC 3 CONTROL | SW2 lug 1 (FP; IC draws lug 2) | | 13B | OSC 3 SAW (Fig. 9-17: REV SAW; the board drawings: 7B is the reverse saw, 13B the saw) | SW8 lug 3 |
| 11A | OSC 3 octave (buffered) | board 6 pin 6 | | 14B | OSC 3 PULSE | SW8 lug 6 |
| 12A | OSC 2 FREQ | R4 wiper | | 15B | OSC 3 TRI | SW8 lug 1 |
| 13A | OSC 2 octave (buffered) | board 6 pin 4 | | 16B | OSC 3 PULSE WIDTH IN | SW8 lug 14 |
| 14A | OSC 1 octave (buffered) | board 6 pin 1 | | 17B | OSC 2 TRI | SW7 lug 1 |
| 15A, 16A | OSC 3 CONTROL | SW2 lugs 6, 5 | | 18B | OSC 2 PULSE WIDTH | SW7 lug 14 |
| 17A, 18A, 19A | −5 V OUT, SENSE, IN | range switch ladder (R25-R29) | | 19B | OSC 2 PULSE | SW7 lug 6 |
| 20A, 21A, 22A | octave adjust (joined; IC prints "ACTAVE ADJ", ERR) | range switches | | 20B, 21B, 22B | OSC 1 PULSE, TRI, PULSE WIDTH (by the lugs: RAM 1448 has lug 1 = triangle in, lug 14 = pulse width out) | SW6 lugs 6, 1, 14 |

(CO1A, CO1B tables at FP 0.82-0.98, 0.84-0.95 and 0.57-0.71, 0.79-0.92; IC 0.41-0.56, 0-0.52.
Lugs 17-20 of CO1A go to SW3-SW5 lug 6 and SW5 lug 1. The B-row labels are IC's; the lug numbers
FP's.)

### 7.2 Board 2: contour generators (connector CO2B, the "B" pins of fig 9-7's circuit 8)

IC 0.72-0.93, 0.53-0.77 shows board 2 with the contour pins numbered B and the keyboard pins A;
FP's CO2B (22 ways) and CO2A (14 ways, 11-14 unused) agree, and board 2's assembly (fig 9-6) has two
finger groups. So fig 9-7's clashing numbers are two connectors: circuit 8's "pin 4" is 4B (+15),
circuit 1's "pin 4" is 4A (the CV).

| Pin | Board 2 net (fig 9-7) | Panel / other end | Wire |
|---|---|---|---|
| 1B | +10 (R62 → Q26 base) | Board 5 1B | RED |
| 2B | "to decay switch": CR7 cathode (C5 dump) | SO5-10 | W/BLU |
| 3B | −10 | Board 5 3A | BLK |
| 4B | +15 (R63 → Q26 collector) | Board 5 lug 4 | W/RED |
| 5B | GND | Board 5 lug 5 (dirty GND) | GRY |
| 6B | "to pin 22 (trigger) thru LHC": CR2 cathode (filter sustain node) | SO5-8 | W/GRY |
| 7B | loudness contour out | board 4 pin 9 (CO4-9) | GRN |
| 8B | "to decay switch": CR4 cathode (C2 dump) | SO5-10 | W/BLU |
| 9B | loudness attack and decay wipers (C2) | R13 lug 2 (R16 lug 2 by jumper) | BLU |
| 10B | filter attack and decay wipers (C5) | R12 lug 2 (R15 lug 2 by jumper) | W/VIO |
| 11B | filter contour out | R17 lug 3 | W/BRN |
| 12B | filter sustain (board 2 R13 4.7K → Q8) | R18 wiper | W/GRN |
| 13B | "to decay" (Q7 collector) | R15 lug 1 | W/ORN |
| 14B | "to attack" (board 2 R7 100 → Q5) | R12 lug 1 | W/YEL |
| 15B | "to pin 22 thru LHC": CR9 cathode (loudness sustain node) | SO5-9 | W/VIO |
| 16B | loudness sustain (board 2 R57 4.7K → Q19) | R19 wiper | ORN |
| 17B | "to decay" (Q18 collector) | R16 lug 1 | GRY |
| 18B | "to attack" (board 2 R42 100 → Q16) | R13 lug 1 | W/GRY |
| 19B | EXT S-TRIG (board 2 R49 220) | SO1 pin 2 | VIO |
| 20B | KEYBOARD TRIG (CR10 → R60) | SO4 pin 5 (§7.7) | GRN |
| 21B | V-TRIG (Q12 collector) | SO5-11 | W/GRN |
| 22B | V-TRIG (Q12 collector) | SO5-12 | W/YEL |

### 7.3 Board 2: keyboard circuit (connector CO2A, fig 9-7's circuit 1)

| Pin | Board 2 net | Other end | Wire |
|---|---|---|---|
| 1A | +10 | Board 5 1B | RED |
| 2A | GND | Board 5 2B | WHT |
| 3A | −10 | Board 5 3A | BLACK |
| 4A | CV out (Q10 source), "output to osc and filter" | board 1 pin 6A (CO1A-6) | BRN |
| 5A | the same CV (4 and 5 joined on the board) | SW17 lug 1 → the KEYBOARD CONTROL switches | W/GRN |
| 6A | TRIGGER (R65 5.1K → the track-and-hold gate) | SO4 pin 6 (keyboard trigger bus) | W/ORN |
| 7A | input from glide (Q13 source) | SO5-6 and R2 lug 1 | BLU |
| 8A | output to glide (board 2 R61 330 from Q24) | SO5-7 and R2 wiper | VIOLET |
| 9A | keyboard pitch bus input (Q23 base) | SO4 pin 2 | W/BRN |
| 10A | current source out (Q9 collector; "8.33 ma" fig 9-7, "8.48 ma" IC) | SO4 pin 1 → the top of the 43-resistor string | GRAY |

### 7.4 Board 3 (CO3; the circuit is in `noise.md`, `modmix.md`, `power.md`)

| Pin | Signal | To | | Pin | Signal | To |
|---|---|---|---|---|---|---|
| 1 | mod mix out (through board 3 R57 1K) | SO5-2 | | 12 | (+10, unused) | — |
| 2 | RED noise | SW14 lug 1 | | 13, 14 | +10 SENSE | board 1 1B, 2B |
| 3 | mod mix in, OSC 3 side | R3 lug 3 (R23 24K ← OSC 3) | | 15, 16 | GND SENSE | board 1 3B, 4B |
| 4 | mod mix in, noise side | R3 lug 1 (R24 24K ← SW14 lug 2) | | 17 | −10 out | Board 5 F |
| 5 | WHITE noise | SW14 lug 6 | | 18 | (−10, unused) | — |
| 6 | PINK noise | SW14 lug 3 (and R50) | | 19, 20 | −10 SENSE | board 1 5B, 6B |
| 7 | headphone amp in | R21 wiper | | 21 | −UNREG (raw −) | F2 (¼ A SLO) |
| 8 | headphone out | J7 tip+ring | | 22 | +UNREG (raw +) | F1 (½ A SLO) |
| 9, 10 | GND | Board 5 C, E | | 11 | +10 out | Board 5 D |

(CO3 at FP 0.24-0.37, 0.74-0.87; IC 0-0.27, 0-0.38.)

### 7.5 Board 4, filter/VCA (CO4; pins only)

| Pin | Signal | To | | Pin | Signal | To |
|---|---|---|---|---|---|---|
| 1 | +10 | Board 5 1B | | 12 | GND (shield of pin 11) | R9 lug 1 |
| 2 | GND | Board 5 2B | | 13 | NC | — |
| 3 | −10 | Board 5 3A | | 14 | A-440 supply | SW18 common (+10 when on) |
| 4 | audio in: the mixer bus | SW13 lug 3 (shielded) | | 15 | +15 | Board 5 lug 4 |
| 5 | filter control in: the sum of §4 | SW17 lug 3 (shielded) | | 16 | filter contour (AMOUNT) | R17 wiper |
| 6 | EMPHASIS | R14 lug 3 | | 17 | preamp out | SW10 lug 4 |
| 7 | EMPHASIS | R14 wiper | | 18 | — | — |
| 8 | NC | — | | 19 | OVERLOAD lamp return | B1 lug 2 |
| 9 | loudness contour | board 2 pin 7B | | 20 | dirty GND | Board 5 lug 5 |
| 10 | EXT LOUDNESS control | J3 tip (+10 through R56 33K with no plug) | | 21 | VCA out (main) | R20 lug 3 |
| 11 | preamp in | R9 wiper (shielded) | | 22 | VCA out (phones) | R21 lug 3 |

(CO4 at FP 0.33-0.49, 0.82-0.95; IC 0.73-1.0, 0-0.56.)

### 7.6 Board 5, rectifier and distribution (FP 0.04-0.24, 0.70-0.98; IC 0-0.27, 0.34-0.70)

Inputs: lugs 6, 8 the transformer's secondary ends (RED, GRN), 7 its centre tap (YEL, also the
dirty ground); A, B the raw +/− to board 3 pins 22, 21 through F1, F2; C ← board 3 pin 9 (GND); D ←
board 3 pin 11 (+10); E ← board 3 pin 10 (GND); F ← board 3 pin 17 (−10). Outputs:

| Lug | Rail | Goes to |
|---|---|---|
| 1A | +10 | R19 lug 3 (and on to the panel's other +10 users), SO2-1, SO4-4 (keyboard +10 bar), SO5-4 (pitch wheel) |
| 1B | +10 | CO1A-1, CO2A-1, CO2B-1, CO4-1 |
| 2A | GND | J7 sleeve, SO2-2, SO4-3 (bottom of the key string), SO5-5 |
| 2B | GND | CO1A-2, CO2A-2, CO4-2 |
| 3A | −10 | CO1A-3, CO2A-3, CO2B-3, CO4-3 |
| 3B | −10 | SO2-3, R11 lug 1 (CUTOFF) |
| 4 | +15 | CO4-15, CO2B-4, B1 lug 1 |
| 5 | dirty GND | CO2B-5, CO4-20 |

### 7.7 Keyboard plug (PL-1 on the keyboard, SO4 on the chassis)

| SO4 pin | Keyboard side (fig 9-7 reference diagram) | Chassis side (LHA, FP) |
|---|---|---|
| 1 | CURRENT IN: top of the 43 × 10 Ω 1 % string | ← board 2 pin 10A (GRY) |
| 2 | PITCH: the normally open pitch bar | → board 2 pin 9A (W/BRN) |
| 3 | GROUND: bottom of the string | ← Board 5 2A (WHT) |
| 4 | +10: the bar the trigger contacts close to | ← Board 5 1A (RED) |
| 5 | NOT USED (NC bar) | → board 2 pin 20B, the contour generators' KEYBOARD TRIG (GRN) |
| 6 | TRIG. OUT: trigger bus | → board 2 pin 6A, the track-and-hold's TRIGGER (W/ORN) |

IC (zoom 0.93-0.955, 0.61-0.645) joins SO4 pins 5 and 6 with a junction dot, so the trigger bus
reaches both 6A and 20B; ERR: "Pin 5 not used. In earlier models it's tied to pin 6". Either way
both board 2 inputs see the trigger bus: +10 V while any key is down. Fig 9-7 numbers the
current-source pin "9"; IC, LHA and FP have pin 1 (ERR: "Should be pin 1").

### 7.8 Board 6, octave buffer (FP shaded area; sm82-p57 §8.8.9)

5 ← SW3 lug 13 (OSC 1 range wiper, W/GRN); 8 ← SW4-13 (OSC 2, VIO); 2 ← SW5-13 (OSC 3, W/RED);
1 → board 1 pin 14A (W/YEL); 4 → 13A (ORN); 6 → 11A (W/BRN); 7 +10 (RED); 3 −10 (BLK). Without
board 6, CO1A-14, -13, -11 go straight to SW3-13, SW4-13, SW5-13 (LHA note 5). The oscillator note
covers it.

## 8. Control names for the netlists

Rotation 0 = fully anticlockwise (dial 0, or −5 on CUTOFF), 1 = fully clockwise. `P` elements are
written `P<name> lug3 lug2 lug1 <ohms> <control> [taper]` (the solver moves the wiper from the third
node, rotation 0, to the first, rotation 1), so lug 1 is always the last node. Tapers: PL's "audio"
as the type J law `j0.098/0.61/0.068` (from the printed TIME scale, `docs/model.md`, "Pots"; the
MOD wheel's 90 degrees of it as `j0.316/0.99/0.99`), "reverse audio" (EMPHASIS) as `r0.1`, "No. 1
taper" (GLIDE) as `a0.15`, "linear" plain. (Until 159ea56 all the audio pots were `a0.15`, the
909's placeholder, and EMPHASIS `c0.15`.)

| Control | Part | Notes |
|---|---|---|
| `tune` | R1 5K lin | |
| `glide` | R2 5M audio / "No. 1" | rheostat 7A–8A, lug 3 open |
| `modmix` | R3 25K lin | 0 = OSC 3 only, 1 = noise only |
| `osc2freq`, `osc3freq` | R4, R5 5K lin | oscillator note |
| `osc1vol`, `osc2vol`, `osc3vol`, `noisevol` | R6, R7, R8, R10 25K lin | |
| `extvol` | R9 1M audio | |
| `cutoff` | R11 5K lin | −10 V at 0, +10 V at 1 (dial −5 … +5) |
| `fattack`, `lattack` | R12, R13 1M audio | rheostats lug 1 – wiper |
| `emphasis` | R14 50K rev audio | rheostat lug 3 – wiper (board 4 pins 6, 7) |
| `fdecay`, `ldecay` | R15, R16 1M audio | rheostats lug 1 – wiper |
| `amount` | R17 5K lin | AMOUNT OF CONTOUR (the name filter.cir already uses) |
| `fsustain`, `lsustain` | R18, R19 5K lin | +10 at 1 |
| `volume`, `phonesvol` | R20, R21 5K lin | |
| `pitch` | R1403 25K lin | 0.5 = detent (wiper at 15.3K from lug 1); the span per unit is open (§1) |
| `modwheel` | R1402 50K audio | 0 = wheel down (0 Ω), 1 = fully forward (≈1.2 kΩ, LHC) |
| `oscmod` | SW1 | 1 = ON |
| `osc3ctl` | SW2 | 1 = ON (keyboard controls OSC 3); oscillator note |
| `osc1on`, `exton`, `osc2on`, `noiseon`, `osc3on` | SW9-SW13 | 1 = ON; each an `S` from the common to the bus and a `!` one to ground (to the preamp out for SW10) |
| `noisesel` | SW14 | 0 = WHITE, 1 = PINK |
| `fmodsw` | SW15 | 1 = ON (the name filter.cir already uses) |
| `kbd1`, `kbd2` | SW16, SW17 | KEYBOARD CONTROL 1 (1/3), 2 (2/3) |
| `a440` | SW18 | 1 = ON |
| `mainout` | SW19 | 1 = ON |
| `decaysw` | SW1401 | 1 = ON (no dump); OFF closes pin 10 → 1.5K → V-trig |
| `glidesw` | SW1402 | 1 = ON (R2 in circuit); OFF shorts 7A–8A |
| `decayjack`, `glidejack` | J1401, J1402 | 1 = plug in (opens the normal contact) |
| `strig` | SO1 S-TRIG | 1 = its two contacts shorted (the shorting plug, or an S-trigger closed) |
| `range1`-`range3`, `wave1`-`wave3` | SW3-SW8 | 6-position rotaries, oscillator note |

## 9. Hard to read, and where the drawings disagree

1. **J7's sleeve.** IC draws the PHONES sleeve (which has a ground symbol) to a junction dot on the
   board 3 pin 11 "+10" line (zoom 0.205-0.24, 0.21-0.25: the dot is on the +10 line, the GND line
   beside it crosses without one). FP wires J7 lug 3 to Board 5 lug 2A (GND) and to R21's ground
   lug, and board 3's own schematic returns the phones to GND. IC's line is a drafting error; taken:
   GND.
2. **The mixer's OFF throws.** IC ties SW13, SW12, SW11 and SW9's OFF lugs into a bus that ends at
   SW9 and goes nowhere (zoom 0.69-0.73, 0.07-0.13). FP shows the same bus as WHT[RED] (the panel's
   ground colour) joined at SW13 lug 1 to R10 lug 1, which is on the ground chain from R9 lug 1 and
   CO4-12 (FP 0.48-0.56, 0.47-0.62). Taken: OFF = ground.
3. **R9.** IC draws J6's tip on R9's wiper arrow and R9's top end to board 4 pin 11. FP's lugs (J6 tip
   → R9-3, R9-2 → CO4-11 BLK, R9-1 → CO4-12 shield and WHT) and the SM text ("fed into J6 to
   EXTERNAL INPUT VOLUME control R9. The output of R9 is fed through R78 and C23 to the base of
   Q27") make it an ordinary volume pot. Taken: FP.
4. **MAIN OUTPUT.** IC labels it SW18 (the A-440 is also SW18) and wires R20's wiper to the common, J4
   to the ON throw and ground to the OFF throw, so OFF grounds the wiper. FP (SW19, PL "S18, S19
   rocker blue") has the wiper on the ON throw and J4 on the common, so OFF grounds J4 and leaves the
   wiper free. HI and LO OUT are 0 V when off in both; the difference is only the load on board 4
   pin 21 through R20's lower part. Taken: FP.
5. **R17's value.** IC writes "R17 56" (zoom 0.80-0.86, 0.47-0.53, clearly "56") and labels it
   "AMOUNT OF CONTROL". PL: "R17 thru R21 … Rotary Pot, Linear, 5K Ohm". Taken: 5K linear.
6. **GLIDE's taper.** IC "5M AUDIO", PL "No. 1 Taper, 5 Megohm" (moogforum `glide_pot_5M_audio_taper`
   agrees with audio). The curve itself is not given anywhere.
7. **R22.** PL Table 7-2 lists R22, R34, R35, R41 as "3.3K" under part number 852-512512, which in
   Moog's numbering (852-512 + value code, as every other line of the table) is 5.1K; IC and FP print
   R22 = 5.1K. Taken: 5.1K. FP's 3.3K R35 and R41 are the same resistors (R35 from SW6 lug 10,
   ground, to R4 lug 3; R41 from SW7 lug 10 to R5 lug 3), so their value is open: 5.1K taken (the
   part number, Fig. 9-17, Fig. 9-2's "7.5V +- 2.5V" on 12A). R34 belongs on the 1.5K line (every
   drawing, and the -1.5/-2.5 V widths).
8. **PL's switch list** gives "S3 thru S14 … Rotary, 2 Pole, 6 Position, qty 12"; S9-S14 are rockers on
   the panel (PL's own fig 7-1). Only S3-S8 are rotaries.
9. **LHC designators.** PL fig 7-1's inset labels the GLIDE jack and switch J1401/S1401 and DECAY
   J1402/S1402; LHC, LHA and RAM 1449 have DECAY = SW1401/J1401 (with R1401 1.5K) and GLIDE =
   SW1402/J1402. Taken: the schematics.
10. **DECAY switch.** §6.1: LHC and RAM 1449 put pin 10 on the switch common; ERR, LHA and SM 2.10 put
    the 1.5K in series when DECAY is off. RAM 1449 notes "ECN 0028 REV B" by R1401: the resistor was
    added in a revision that the drawing's wiring may not show.
11. **SO4 pin 5** (§7.7): fig 9-7 says "not used"; FP/LHA wire it to 20B; IC joins it to pin 6.
12. **The current source pin** "9" on fig 9-7 is pin 1 (ERR, LHA, IC). Its current: fig 9-7 "8.33 ma",
    IC "8.48 ma", SM 2.19 "8.5 milliamperes" (5 V / 590 Ω = 8.47 mA; 83.3 mV per key needs 8.33).
13. **OSCILLATOR MODULATION switch.** IC has no SW1: it wires LHC pin 1 straight to board 1 7A (ERR:
    "No osc modulation switch included in drawing"). FP and CO1A-7 have it (§2).
14. **Board 3 pin 1.** Fig 9-8 labels pin 1 both the mod mix output and the noise generator's "+10V";
    CO3-1 goes to SO5-2 only. For `noise.md`/`power.md`.
15. **SW2** lug for CO1A-10: FP's table says lug 1, IC draws 10A to lug 2. For the oscillator note.
16. The 1973 field service manual's board 2 change "add a 10 pF capacitor from pin 4B to pin 5B"
    would, in this numbering, be +15 to dirty ground: probably an older pin numbering.
17. IC's fold seam (x ≈ 0.368) hides a stretch of LHC pin 3's wire; it was followed on FP (CO1A-4
    ORN → SO5-3) and LHA's SO5 table.

## 10. SM vs R. A. Moog

- RAM 1449 (LHC) matches LHC part for part, including the drafting of pin 10 (§6.1). Its pins 11
  and 12 are drawn 3.3 V / 0.2 V where LHC has 9.3 V.
- RAM 1429 (block diagram) has the same structure: each source → level → switch → one bus → VCF; OSC
  3 and noise → "PAN" (MODULATION MIX) → "AMP" → "MODL. ROLLER" → the oscillators and the VCF;
  keyboard → filter through 1/3 and 2/3 switches; GLIDE switch and jack, DECAY switch and jack.
- RAM 1448 (waveform switching): "OSC #3 OUTPUT TO R3 & R8" (the mod mix feed and the mixer level),
  as IC.

## 11. Open questions

- The pots' actual curves: "audio" (1M, 50K) is the type J law read off the panel's printed TIME
  scale (`docs/model.md`, "Pots"); "reverse audio" (EMPHASIS, `r0.1`) and "No. 1 taper" (GLIDE,
  `a0.15`) are fitted or guessed, not read.
- The MOD wheel's law over its 90°: only the end point (≈1.2 kΩ) is given.
- The PITCH wheel's electrical rotation, so the bend per unit of `pitch`.
- Which way up the NOISE switch is WHITE (assumed from the panel legend).
- Whether 3 = CW holds for every panel pot (taken from LHC's labels; consistent with every behaviour
  the manuals describe).
