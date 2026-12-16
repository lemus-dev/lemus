# Hi-hat VCA and its open/closed EG (p13 P-R 22-27)

The hi-hat is a multiplexed voice. Its output from the sample-and-hold (Q35) does not change
between open and closed. After the S/H it gets an HPF, a single-transistor VCA (Q32, into an
inverting stage IC42a) and a second EG (Q20, C70/C71). This EG's decay is switched short (closed)
or long (open) by Q31, from bit 5 of the voice-select latch IC32.

**Sources**: p13 (grid in eg.md); p7 (hi-hat text); p4 (block diagram, "S/H VCA Q35 Q32"); MAME
`update_hat_eg()`.

## Netlist

Supplies: +5 V is the up arrow, −10 V the down arrow (eg.md). The op-amp rails are ±B3
(power.md).

```
* input: HH S/H output (JFET Q35 source, dac.md)
C69   hh   a      1µ/50          ; + toward a (as drawn)
R125  a    c      10K
R121  c    0      220            ; c = attenuated signal, ~1/46
Q32   coll=c base=bq emit=vg     NPN 2SD1469-R ; signal on the collector, emitter into virtual ground
XIC42A in-=vg(2) in+=0(3) out=hho(1)   "1/2 5218L" (a dual op-amp; M5218L by its marking)
R120  vg   hho    4.7K
C72   vg   hho    47P
* EG
Q20   emit=+5V base=bz coll=e1   PNP (arrow on the emitter, pointing in; p13 P 23)
R??   bz   ACCBUS?   10K         ; designator illegible (reads like R63/R83); see Flag 1
R128  e1   n1     100
C70   n1   0      1µ/50
R127  n1   n2     4.7K
C71   n2   0      1µ/50
R124  n2   bq     220K           ; Q32 base drive
R126  n2   0      1M
R123  n2   n3     10K
D12   n3 -> n4                   ; anode n3, cathode Q31 collector
Q31   coll=n4 base=bs emit=0     NPN
R122  bs   HHSEL  47K            ; "OPEN/CLOSED HIHAT SELECT SIGNAL", from IC32 (bit 5)
* output hho -> volume board H.H LEVEL (mix.md)
```

**How it works**

- Q20 conducts while its base line is low. C70 charges to near +5 V through R128 (τ = 0.1 ms) and
  shares its charge with C71 through R127.
- If C70 is charged for only a short time, both caps settle at about half the voltage, with
  τ = R127 · (C70·C71)/(C70 + C71) ≈ 2.4 ms. That gives a soft two-pole attack.
- Decay:
  - **Open**: through R126 1M and through R124 into Q32's base. The τ is a few hundred ms, and
    not linear, because R124's current depends on V(n2) − VBE.
  - **Closed**: Q31 is on, so R123 + D12 discharge n2 with τ of about 10 ms, down to roughly one
    diode drop.
- The VCA: Q32 passes current from the attenuated input into IC42a's virtual ground, in
  proportion to its base drive. Its gain is set by R120 4.7K. Once n2 falls below about 0.6 V,
  Q32 stops conducting.
- HPF from C69 into (R125 + R121): about 15.6 Hz.

## Flags

1. **Q20's base is drawn on the accent bus.** The connection runs from the bus that feeds the PNP
   emitters (p13 Q 15-24, around the ENV GEN boxes) to Q20's base through a 10K, not from the HH
   trigger line.
   - Q20 is a PNP with its emitter at +5 V. On the accent bus (0 to about 4.4 V) it would be on
     almost all the time, whatever the accent value.
   - MAME reads the drawing the same way and assumes the HH trigger instead. I agree: the drawing
     as printed cannot work, and the trigger line is the only nearby signal that idles high.
     Confidence the drawing is wrong: high. That the trigger is the intended line: medium.
2. **C70 + R127 + C71.** MAME drops C71 and treats C70 as the only cap, because the pair "would
   only reach a fraction" of the level.
   - I see no drawing error here. A two-cap charge-share EG is a sound design: a soft, ~2.4 ms
     attack and about half the peak if the trigger is short.
   - Disagreement with MAME: keep both caps, and find the HH trigger pulse width from the
     firmware. The peak depends on it.
   - MAME's comments also disagree with its own code: the cap is tagged "C71" in
     `device_add_mconfig` but called C70 in `update_hat_eg`. The value is 1 µF in both.
3. **D12** (closed only) sets a floor for the fast discharge. MAME does not model it.
4. **The p7 English text names the wrong parts.** It names the VCA as Q22 and the select
   transistor as Q21; on the schematic Q21 and Q22 are EG switches (RIM and HT). The schematic and
   p7's Japanese text say Q32 and IC42a, and the select goes to Q31.
5. **IC42 marking.** It is printed "1/2 5218L"; IC26 carries the same marking. The parts lists I
   read (p3) do not settle the maker. M5218L (a Mitsubishi dual op-amp in an 8-pin SIP) fits the
   marking and the standard pin numbers drawn (2−, 3+, 1 out, 8 V+, 4 V−).
6. **R122.** It reads 47K. MAME does not use it.
