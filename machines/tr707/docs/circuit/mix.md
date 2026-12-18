# Volume board mixer, individual outputs and master outputs

Each voice's level stage is the same, on the Volume board (p9, the general circuit diagram,
right-hand side; read rotated 90° clockwise):

1. A band-pass input network into an op-amp's virtual ground (IC201-IC206; the op-amp type is
   not printed in the p9 boxes and was not looked up in the parts lists).
2. Its fader as the feedback resistor (inverting).
3. A 1K / 0.01 µF low-pass into the voice's own jack.
4. The jack's switch contact. Only when no plug is in does it feed two pan resistors into the L
   and R mix buses.

IC206a/b sum the buses through the dual MASTER VOLUME as feedback. The outputs then go back to
the Voicing board for muting and the jacks (p13 F-H 26-27).

**Sources**: p9 (Volume board; per p9 only red-printed parts differ on the TR-727; values the
drawing does not repeat are equal to the box above); p13 (outputs); MAME `device_add_mconfig`
(second reader).

## 1. Per-voice stage

Box order on p9, top to bottom: RIDE, CRASH, H.H, HCP/TAMB, RIM/COW, HT, MT, LT, SD, BD. The
inputs come from the Voicing board via CN201/CN2.

**Tom/BD/SD type** (BD, SD, LT, MT, HT): two input paths in parallel into node n.

```
Rhi    in  n   22K                 ; R231/R232/R235/R236/R239
Rlo    in  p   2.2K-10K            ; R255..R259
Dx,Dy  p   n   antiparallel pair   ; D201/202 ... D209/210
Cs     n   0   470P or 0.01µ       ; shunt (C213, C216, C217, C220, C221)
Cc     n   m   1µ/50               ; series (C214, C215, C218, C219, C222)
R2     m   vg  33K-47K             ; R234, R233, R238, R237, R242
XIC    vg -> out, feedback VR (50K B), out -> Rout 1K -> j, Cout 0.01µ j->0
```

**Plain RC type** (RIM, HCP, HH, CRASH, RIDE):

```
R1 in n ; C1 n 0 (470P) ; C2 n m (series) ; R2 m vg ; feedback VR 50K(B)
```

| Voice | R1 | Diode branch | Shunt C | Series C | R2 | Op-amp | Fader | Out R/C | Jack | Pan L / R |
|---|---|---|---|---|---|---|---|---|---|---|
| BD | R231 22K | R255 10K + D201/D202 | C213 0.01µ | C214 1µ | R234 33K | IC201a | VR202 | R201 / C201 | J201 | R202 22K / R203 22K |
| SD | R232 22K | R256 2.2K + D203/D204 | C216 470P | C215 1µ | R233 33K | IC201b | VR203 | R204 / C202 | J202 | R205 33K / R206 33K |
| LT | R235 22K | R257 4.7K + D205/D206 | C217 0.01µ | C218 1µ | R238 47K | IC202a | VR204 | R209 / C203 | J203 | R208 22K / R207 47K |
| MT | R236 22K | R258 4.7K + D207/D208 | C220 0.01µ | C219 1µ | R237 47K | IC202b | VR205 | R210 / C204 | J204 | R211 33K / R212 33K |
| HT | R239 22K | R259 4.7K + D209/D210 | C221 0.01µ | C222 1µ/50 | R242 47K | IC203a | VR206 50K(B) | R213 1K / C205 0.01µ | J205 | R214 47K / R215 22K |
| RIM/COW | R240 22K | — | C224 470P | C223 0.01µ | R241 47K | IC203b | VR207 | R216 / C206 | J206 | R217 33K / R218 33K |
| HCP/TAMB | R243 22K | — | C225 470P | C226 0.01µ | R246 33K | IC204a | VR208 | R219 / C207 | J207 | R221 33K / R220 33K |
| HH | R244 22K | — | C228 470P | C227 0.01µ | R245 22K | IC204b | VR209 | R222 / C208 | J208 | R224 47K / R223 22K |
| CRASH | R247 10K | — | C229 470P | C230 0.01µ | R250 22K | IC205a | VR210 | R225 / C209 | J209 | R227 33K / R226 22K |
| RIDE | R248 10K | — | C232 470P | C231 0.01µ | R249 22K | IC205b | VR211 50K(B) | R228 1K / C210 0.01µ | J210 | R229 22K / R230 47K |

- Values in plain text are printed in that box. The others are the "same as above" values: the 1K
  output resistors, the 0.01 µF output caps and the 50K(B) faders.
- Every TR-707 value here agrees with MAME's `bpf_comps`, `TR707_COMPONENTS` and its pan
  lists.
- The pan columns assume the upper resistor at each jack goes to the L bus, as MAME has it.

**ACCENT slider:** VR201 50K(B), on the Volume board. It is part of the accent timing ADC
(control.md).

## 2. Master summing (p9, top of the Volume board)

- **IC206a**: input = L bus (pin 1 in the scan's numbering). Feedback **VR212a 50K(B)** ∥ **C237
  47P**. Output → **C211 1µ/50**.
- **IC206b**: R bus, **VR212b 50K(B)** ∥ **C238 47P**, output → **C212 1µ/50**.
- ±B5 supply filters:
  - +B5: R251 100 and C233
  - −B5: R252 100 and C234
  - IC206: R254 100 / C236 and R253 100 / C235
  - The caps are 47µ/16 in solid print, with 100µ/16 in broken print.

## 3. Output stage on the Voicing board (p13 F-H 24-27)

```
* L
C79   Lin   l1   10µ/16
R114  l1    L    1K
Q29   coll=L base=mb emit=0   2SD1469-R      ; mute shunt
R110  mb    m    47K
R112  L     0    47K
C76   L     0    0.01µ
J10   tip = L; its switch contact joins L to the R(MONO) node when no plug is in
* R (MONO)
C80   Rin   r1   10µ/16
R113  r1    R    1K
Q30   coll=R base=mb2 emit=0  2SD1469-R
R10?  mb2   m    47K          ; designator reads "R109", which clashes with the phones R109 (Flag 3)
R111  R     0    47K
C77   R     0    0.01µ
J11   tip = R
* phones (J9, stereo)
C45   Lin'  p1   47µ/16 (solid) / 100µ/16 (broken)
R109  p1    0    1K
R108  p1    J9tip   100
C46   Rin'  p2   47µ/16 (solid) / 100µ/16 (broken)
R107  p2    0    1K
R106  p2    J9ring  100
* power-on/off mute drive (p13 G-H 24)
C75   +5V   m    10µ/16
R118  m     -10V 100K
D13 / R119 1K   from m to -10 V (clamp)
```

- MONO: with nothing in L, J10's switch ties the two 1K outputs together, so R(MONO) carries
  (L + R)/2.
- Mute at power-on:
  - C75 lifts node m when +5 V rises, so Q29/Q30 shunt both outputs.
  - m then decays toward −10 V through R118, τ ≈ 1 s, and the outputs open.
- Output band-pass, as MAME models it: about 3.4 Hz high-pass (10 µF into 47K), and 1K with
  0.01 µF low-pass (about 16 kHz).
- Spec (p0): MASTER OUT L, R/MONO, 8 Vp-p into 1 kΩ.

## Flags

1. **MAME comment typo.** MAME labels HH's R1 as "R224" in a comment. By the sequence and the p9
   box it is R244; R224 is HH's L pan resistor. The value is right either way (22K).
2. **L/R bus identity.** Not traced through CN2 to IC206a/b. MAME's L/R assignment is taken.
3. **Q30's base resistor designator.** It reads R109, which clashes with the phones R109 1K. One
   of them is probably R105. Both values read 47K and 1K.
4. **Broken-print capacitor values.** C45, C46 and C233-C236 show two values. Solid 47µ/16 is
   taken as the TR-707 value. A sharper scan (cymbals.md, Flag 6) shows C45/C46's 100µ/16 struck
   through: the earlier value, as the cymbal stage's struck 47K and 100 are.
5. **Diodes not modelled by MAME.** The diode branches in BD, SD and the toms make the input
   resistance drop at large signal (2.2K-10K in parallel with 22K). MAME models only the
   large-signal case and says so.
