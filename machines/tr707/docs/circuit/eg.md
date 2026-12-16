# Envelope generators and accent CV (Voicing board)

Ten amplitude EGs: eight for the multiplexed voices (they set the DAC's reference, dac.md), two for
the cymbals (cymbals.md). The hi-hat's second EG, in its VCA, is in hihat.md. All ten charge from
one accent bus through one 100 Ω resistor (R79).

**Sources** (private, `private/tr707/docs/service/`). "p12" = `Roland_TR707_0012.png`, and so on.

| Key | What |
|---|---|
| p12, p13 | Main schematic, left and right halves. They share one grid: columns 1-16 on p12, 12-28 on p13 (the p13 header skips 25), rows A-S. Every value here was read on both halves where they overlap |
| p5, p6 | Circuit description: EG text and the multiplex timing |
| p4 | Block diagram |
| MAME | `reference/mame/roland_tr707.cpp`, a second reader only |

## 1. Accent CV (p12 L-M 13-15)

- **IC31** 40H174, a hex D latch at 5000h (MAME). D inputs come from the data bus. CK is pin 9,
  from IC11 Y5. CL (pin 1) is tied high and VDD is +5 V.
- Q0-Q5 (pins 2, 5, 7, 10, 12, 15) go to **RA5 RKM7LW502** pins 2-7. The common pin 1 drives the
  base of Q19.
  - The drawing shows six resistors into one common pin. The network inside is not given (see Flags).
- **Q19** NPN, an emitter follower:
  - collector: **R77 100** to +5 V, decoupled by **C51 47µ/16** to ground
  - emitter: **R78 10K** to −10 V, and **R79 100** to the *accent bus*
- Accent bus: one line that feeds the emitters of every EG switch (Q21-Q28, Q17, Q18).
- MAME model: V(Q19 emitter) = 5·code/63 − VBE, with code = data & 3Fh. It assumes RA5 is linear.

**Supply arrows.** p12 B 5 has a legend: an up arrow is +5 V and a down arrow is −10 V. That
legend applies throughout this file.

## 2. Multiplexed-voice EG cell

The cells are identical except for C and R_dis. Each is drawn in full for BD (p12 L-M 14-16) and
as a dashed box with values for the rest (p12/p13 L-Q, cols 15-18, "ENV GEN").

Netlist for one cell (`trig` is the voice's trigger line from IC27/IC28; it idles high and goes
low to fire):

```
Qn   coll=eg  base=b  emit=accbus   PNP 2SA1115-F (common parts list p3)
Rb   b trig   10K
Rpu  b n10    220K           ; to −10 V
C    eg 0     <C>            ; electrolytic for HH only
Rdis eg 0     <R_dis>
Xbuf eg -> TL064 follower (+in = eg, −in tied to out)
```

- At idle, with trig high (+5 V), b sits at about 5 − 15·10/230 = 4.35 V. That holds the PNP off
  for any accent bus voltage up to about 4.4 V.
- With trig low, b sits at about −0.65 V. The PNP saturates and C charges from the accent bus
  through R79.
- The charge time constant is 100 Ω × 0.047 µF ≈ 4.7 µs. Each cell then decays through its own
  R_dis.

| Voice | Switch | C | R_b / R_pu | R_dis | Buffer (+, −, out) | To IC40 (MUX) | Grid |
|---|---|---|---|---|---|---|---|
| BD | Q26 | C53 0.047µ | R97 10K / R98 220K | **R96** 4.7M (see Flags) | IC39d (12, 13, 14) | CH1 pin 14 | p12 L 14-16 |
| SD | Q27 | C48 0.047µ | R99 10K / R103 220K | R102 2.2M | IC39b (5, 6, 7) | CH2 pin 15 | p12 M 15-16 |
| LT | Q24 | C54 0.047µ | R89 10K / R88 220K | R92 4.7M | IC38a (3, 2, 1) | CH3 pin 12 | p12 M-N 15-16 |
| MT | Q25 | C52 0.047µ (designator unclear: C52 or C57) | R90? 10K / R94 220K | R93 4.7M | IC39c (10, 9, 8) | CH4 pin 1 | p13 N 15-17 |
| HT | Q22 | C58 0.047µ | R87 10K / R86 220K | R85 4.7M | IC38d (12, 13, 14) | CH5 pin 5 | p13 N-O 15-17 |
| RIM/COW | Q21 | C57 0.047µ | R83 10K / R84 220K | R82 2.2M | IC38c (10, 9, 8) | CH7 pin 4 | p13 O 15-17 |
| HCP/TAMB | Q23 | C55 0.047µ | R81 10K / R80 220K | R91 4.7M | IC38b (5, 6, 7) | CH0 pin 13 | p13 O-P 15-17 |
| HH | Q28 | C47 1µ/50 | R100 10K / R101 220K | R104 4.7M | IC39a (3, 2, 1) | CH6 pin 2 | p13 P-Q 15-17 |

- IC38 and IC39 are TL064 quad op-amps. Their supplies are +B2 and −B2 (power.md).
- Decay time constants at τ = R·C:
  - BD, LT, MT, HT, HCP: 0.22 s
  - SD, RIM: 0.10 s
  - HH: 4.7 s. The audible hat decay comes from its second EG (hihat.md).
- The IC40 channels are offset by one from the voice codes on purpose: the DAC works one 5 µs
  slot behind the ROM read (dac.md).

**Several voices at once.** A trigger byte can fire several cells together. Their caps then all
charge in parallel through the shared R79, and the bus droops while they charge. MAME models this
by putting the caps and the R_dis of every triggered cell in parallel.

## 3. Cymbal EG cells (p13 B-E 24-26)

Same idea, but each cell drives a transistor VCA (cymbals.md):

| Voice | Switch | C | R_b / R_pu | Discharge | Charge path |
|---|---|---|---|---|---|
| Crash | Q18 (PNP; emitter on the accent bus, p13 B 24) | C50 1µ/50 | R75 10K / R74 220K to −10 V | **R58 47K** into Q14's base only | direct to C50 |
| Ride | Q17 (PNP, p13 D-E 24) | C49 1µ/50 | R71 10K / R72 220K to −10 V | R61 470K into Q15's base, and R73 2.2M to ground | through **D17** (labelled "Ge Di", a germanium diode) |

## Flags

1. **BD discharge resistor designator.** p12 L 15 prints R96 (4.7M). The Japanese text on p6
   says R96. The English text on p6 says R59, which is the crash HPF resistor, so that is a text
   error. MAME calls it R95. The value, 4.7M, is the same everywhere.
2. **MT cap designator.** It is illegible in the MT box (C52 or C57). C57 is already RIM's cap, so
   C52 (MAME's reading) is the consistent choice. Confidence: medium.
3. **RA5 network type.** RKM7LW502 is drawn as six resistors to a common pin. A plain bussed
   network would sum the bits equally, giving the count of set bits rather than a binary value.
   Only an R-2R ladder makes a linear 6-bit DAC. MAME assumes a linear DAC; no data sheet has
   been found. Which latch bit reaches which RA5 pin is also not legible at every pin.
4. **R_pu rail.** The 220K resistors and R78 end on down arrows. Per the p12 legend that is
   −10 V. An earlier note read them as +5 V. The 220K-to-−10 V reading is the one under which
   the PNP is off at idle.
5. **Trigger polarity.** Idle high, low to fire. This follows from the PNP switches and agrees
   with MAME (`!BIT(m_triggers, i)` is the attack).
6. **Crash R58.** See cymbals.md Flag 1.
