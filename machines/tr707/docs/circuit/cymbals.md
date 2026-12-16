# Single sound section: crash and ride cymbals (p13 A-F 16-27)

Each cymbal has its own parts:

- a 32 KB ROM, a 15-bit address counter and a 6-bit latch
- a resistor-network DAC
- an HPF, a single-transistor VCA into an inverting op-amp
- an EG of its own (eg.md §3)

Unlike the multiplexed voices, the EG acts on the analogue signal after the DAC (p7).

**Sources**: p13 (grid in eg.md); p7 (single-sound text and the TR-707/TR-727 cymbal ROM
tables); MAME (second reader).

## 1. Digital part

| Part | Crash | Ride | Grid |
|---|---|---|---|
| Address counter, low 12 bits | IC18 TC4040: CK̄ pin 10, CL pin 11, Q1-Q12 to ROM A0-A11 | IC23 TC4040 (same pins) | p13 A-B 19 / D-E 19 |
| Address counter, top bits | IC20a ½ TC4520: CE pin 2 from IC18 Q12 (pin 1); R pin 7; CK held so it counts on CE falling; Q0-Q2 (3, 4, 5) to A12-A14; Q3 (6) is bit 15 | IC20b: CE 10, R 15, CK 9 to ground; Q0-Q2 (11, 12, 13) to A12-A14; Q3 (14) | p13 A-B 21 / D-E 21 |
| ROM | IC19 HN61256PC73 (15179663) | IC22 HN61256PC74 (15179664) | p13 C 21 / F 19 |
| ROM select | CE = H, CS = L (p7 table), CS̄ driven by the stop flag | same | |
| Data latch | IC21 40H174: D from ROM D2-D7, Q to RA3; CK pin 9; R tied high | IC24 40H174, to RA4 | p13 C 22 / F 22 |
| Clock divider and stop flip-flop | IC25a ½ 4013 (D 9, CK 11, Q 13, Q̄ 12, S 8, R 10) | IC25b (D 5, CK 3, Q 1, Q̄ 2, S 6, R 4), with IC29d (40H000 NAND, 12, 13 → 11) in its clock path | p13 C 17 / D-F 17 |
| Trigger edge | CRASH TRIGGER via **C33 100P**, with **R45 100K** to ground | ride trigger via a 100P and R44 (value illegible) | p13 C-D 16-17 |

**Function**

This combines the parts traced on p13 with MAME's model; not every gate was followed (Flag 4).

- The rising edge of the trigger, through the 100 pF / 100K differentiator, resets the counter.
- The counter is clocked from B (50 kHz) divided by 2 in the 4013, so 25 kHz.
- The TC4040 steps on the falling edge. IC21/IC24 latch the new byte on the rising edge.
- When bit 15 (the TC4520's Q3) goes high, the flip-flop is set and the clock stops. The counter
  and the DAC then hold.
- One cymbal is 32768 samples at 25 kHz: 1.31 s.

## 2. DAC, HPF, VCA (netlist, crash; ride designators in brackets)

```
* RA3 [RA4] RKM7LW502: pins 2..7 from IC21 [IC24] Q outputs (pins 15, 2, 12, 5, 7, 10),
* common pin 1 = dacout. Bits: ROM D2..D7 (top two rows' order not legible; see Flag 3)
C35 [C34]   dacout a     1µ/50          ; + toward the DAC side
R59 [R60]   a      c     22K
R63 [R64]   c      0     470            ; broken-print alternative above the value (TR-727?)
Q14 [Q15]   coll=c base=bq emit=vg      NPN 2SD1469-R
R58 [R61]   eg     bq    47K [470K]     ; base drive from the EG cap
C50 [C49]   eg     0     1µ/50
[R73]       eg     0     2.2M           ; ride only
XIC26B [IC26A]  in-=vg (6 [2]) in+=0 (5 [3]) out (7 [1])   "1/2 5218L"
R62 [R65]   vg  out  10K                ; broken-print alternative above (TR-727?)
C3? [C38]   vg  out  47P                ; crash designator illegible (C36 or C37)
* EG charge: Q18 [Q17] PNP, emitter = accent bus, collector -> eg [-> D17 Ge diode -> eg],
*            base: R75 [R71] 10K from the trigger, R74 [R72] 220K to -10 V
```

- HPF: 1 µF into 22.47K, about 7 Hz. The input is attenuated about 48 times (22K : 470).
- Gain: about R62/(Q14's on-resistance). MAME fits it as 0.0043 A/V × 10K.

## Flags

1. **R58 reads 47K** (p13 B 26; zoomed; two digits before the K; confidence medium-high).
   - It is the only discharge path for C50, giving τ ≈ 47 ms against a 1.31 s sample. That is far
     too short for a crash.
   - MAME uses 470K, matching the ride's R61. I agree it is probably a drawing error, but the
     right value is unproven. Fit it to recordings, starting from 470K.
2. **Ride D17** ("Ge Di") sits in the ride EG's charge path only. The crash has none.
   - It lowers the ride's charge target by about 0.2-0.3 V and blocks reverse discharge.
   - MAME does not model it.
   - The ride also has R73 2.2M (TR-707; MAME's TR-727 value is 4.7M) to ground. The crash has no
     equivalent.
3. **RA3/RA4 network.** Drawn as six resistors into a common pin, like RA5 (eg.md Flag 3).
   - MAME assumes an R-2R ladder with D7 as the MSB.
   - The network inside and which ROM bit reaches which pin cannot be confirmed: the ROM-side pin
     numbers of the top two rows (D6/D7) are ambiguous in the scan.
4. **Ride clock path.** IC29d's inputs and output (to IC23's clock and, through a vertical line,
   to IC22) were not fully followed. MAME's B/2 timing for both cymbals is taken as given.
5. **VCA linearity.** Q14/Q15 are used as variable conductances with the signal on the collector.
   MAME models them as linear (its own note says they are not).
