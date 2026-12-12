# Pro-One microcomputer, keyboard matrix and digital interface: circuit transcription

Sheet SD121 rev B (TM100A PDF p. 40). Conventions and sources: `README.md`. Values are **Read**
from SD121 and agree with the parts list (PL) unless marked. Crops: `private/docs/schematic/crops/`.
The firmware's use of these ports is in `../firmware.md`.

---

## 1. U113 Intel 8021 (PL I-039 "8021 PRO-ONE MICROCOMPUTER") (crops `sd121-cpu-top.png`, `sd121-cpu-bottom.png`)

| Pin | Name | Connection |
|---|---|---|
| 28 | Vcc | +5 V |
| 14 | Vss | ground |
| 15 | XTAL 1 | **L101 470 µH** (PL E-094) to pin 16. TM §2-10: "about 3 MHz" |
| 16 | XTAL 2 | L101 |
| 17 | RESET | **C153 1.0 µ 10 V** (PL C-050 1 µF 10 V electrolytic) from +5 V, + toward +5 V; **D114 1N914**, anode ground, cathode on RESET (discharges C153 at power-off, TM) |
| 3 | PROG | not connected (stub) |
| 12 | ALE | not connected (stub) |
| 4–9 | P00–P05 | matrix rows and DAC data, §2 and `glide-cv.md` |
| 10, 11 | P06, P07 | not connected |
| 18–25 | P10–P17 | matrix columns (inputs, internal pull-ups) |
| 26 | P20 | **DAC EN** → U112-10 (CS) and J101-8 |
| 27 | P21 | the switch row (§3) |
| 1 | P22 | **GATE** (`env.md`); J101-7 |
| 2 | P23 | **TRIG**, **R1183 10K** to +5 V (`env.md`) |
| 13 | T1 | **CLOCK IN** ← U114-2 (REPEAT/EXT driver, `env.md`) |

TM §2-10: 1 K × 8 mask ROM, 64 bytes of RAM; RESET is pulled high by C153 at power-on.

---

## 2. Keyboard matrix SA1 (37 keys) (crops `sd121-keymatrix.png`, `sd121-switchrow.png`)

The keyboard (chassis SA1, PL S-050) connects through J109 (16-pin DIP socket, PL J-007) and the
ribbon W1 (11", 16-wire). Each key is a contact from its row line to a diode whose other end is the
column (diode cathode toward the key, anode on the column). Rows are driven low one at a time
(negative logic, TM §2-11); a held key pulls its column low.

| Row (U113 pin, J109/W1 pin) | Keys on columns P10 … P17 |
|---|---|
| P00 (4, 16) | C0, C♯0, D0, D♯0, E0, F0, F♯0, G0 |
| P01 (5, 2) | G♯0, A0, A♯0, B0, C1, C♯1, D1, D♯1 |
| P02 (6, 15) | E1, F1, F♯1, G1, G♯1, A1, A♯1, B1 |
| P03 (7, 1) | C2, C♯2, D2, D♯2, E2, F2, F♯2, G2 |
| P04 (8, 14) | G♯2, A2, A♯2, B2, C3 (columns P10–P14) |

| Column | U113 pin | J109/W1 pin |
|---|---|---|
| P10 | 18 | 10 |
| P11 | 19 | 9 |
| P12 | 20 | 6 |
| P13 | 21 | 8 |
| P14 | 22 | 7 |
| P15 | 23 | 5 |
| P16 | 24 | 4 |
| P17 | 25 | 3 |

- P05 (U113-9, J109 pin not drawn) passes under the matrix with no contacts: it is DB7 only.
- Check against TM §2-11: row P00 driven low (1EH), "key D0 is held ... pulls receiver line P12
  low" (D0 is row P00, column 3 = P12). The lowest key, C0, is key number 1; D0 is 3.
- 8 + 8 + 8 + 8 + 5 = **37 keys**, C0–C3 (TM). R §1.5's "36 keys" (Vintage Synth Explorer) is wrong.
- The key diodes have no designators (they belong to SA1). Early units have J-wire contacts, later
  ones membrane switches (R §1.2); the circuit is the same.

---

## 3. Switch row on P21 (crop `sd121-switchrow.png`)

P21 (U113-27) is the sixth row. Each panel switch contact connects P21 through a diode (cathode
toward the switch, anode on the column) to one column:

| Switch section | Position that closes | Diode | Column |
|---|---|---|---|
| **S125A** SEQUENCER | SEQ 1 | **D105** | P10 |
| **S125A** SEQUENCER | SEQ 2 | **D104** | P11 |
| **S127A** ARPEGGIATOR | UP | **D107** | P12 |
| **S127A** ARPEGGIATOR | UP/DOWN | **D108** | P13 |
| **S128** MODE RETRIG | on | **D113** | P14 |
| **S126** RECORD | on | **D106** | P15 |
| (D103, optional) | S127A UP/DOWN | **(D103) (1N914)** "(ARP DOWN)" | P16 |
| — | — | — | P17: nothing |

- D103 is drawn dashed in brackets: its cathode on S127A's UP/DOWN contact (the D108 side), anode
  on column P16. Fitted, the UP/DOWN position reads on P13 and P16 together. TM §2-11: "If it is
  desired to change the ARPEGGIATE UP/DOWN function to DOWN, add D103." Not fitted in the standard
  unit.
- S125 and S127 are 3-position DP3T slides (PL S-047): the A sections are here, the B sections
  reset the LFO (`lfo-mod.md` §3). S126 and S128 are DPDT slides (PL S-046) with one section drawn.
- TM §2-11: the diodes give n-key rollover.

---

## 4. Gate and trigger outputs

- **GATE** (P22) and **TRIG** (P23, R1183 pull-up) go to the S129/S130/U114 network; the envelope
  GATE and TRIG, J5 GATE OUT and the GATE LED come from there (`env.md` §2). The CPU's outputs are
  not buffered before S129: P22 drives U114-14 (CMOS input) through S129, and P23 drives C157
  through S129 and S130.
- J5 GATE OUT = U114-12 (0 / +5 V).

---

## 5. J101 digital interface (crops `sd121-dac.png`, `sd121-lfo.png`)

J101 is a 16-pin DIP socket (PL J-007, "J101/09").

| J101 pin | Signal |
|---|---|
| 1 | D5 = DB7 = P05 |
| 2 | D4 = DB6 = P04 |
| 3 | D3 = DB5 = P03 |
| 4 | D2 = DB4 = P02 |
| 5 | D1 = DB3 = P01 |
| 6 | D0 = DB2 = P00 |
| 7 | GATE (P22 line) |
| 8 | −DAC EN (P20, U112-10) |
| 9–14 | ground (drawn joined, "SEE ALSO U113-1") |
| 15, 16 | not drawn |

- Use (TM §5-4): remove U113, fit **R1182 10K** (dashed, DAC EN to ground, ⚠1) and a jumper
  U113-2 (TRIG) to J101-7 (the dotted TRIG–GATE link on SD121). Data latches on −DAC EN's rising
  edge; 6 bits give 64 key numbers ("over five octaves").
- Nothing on J101 matters for the emulation unless the interface is modelled.
