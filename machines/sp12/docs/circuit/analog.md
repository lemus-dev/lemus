# SP-12 analog audio path — transcription

Source: E-mu SP-12 Service Manual (Emu_SP-12_Service_Manual.pdf), schematic doc S-7600-001.
Sheets read: 18 (DACs and Demux, p.7-32, PDF p.80), 19 (Output Channels, 7-33, PDF 81),
20 (Dynamic filters, 7-34, PDF 82), 21 (Power Supply, 7-35, PDF 83), 5 (PB and Slider
Interface: metronome, GAIN bits, PDF 67), 6 (sample input, PDF 68), 8 (level register + log
PROM, PDF 70), front panel S-7601-001 "page 2 of 4" (PDF 60, current rev) and "page 2 of 2"
(PDF 57, early piggyback rev), AC harness 7-36 (PDF 84), audio cable 7-37 (PDF 85).
Cross-checked against the parts list (PDF 108-117), trim/test text (PDF 32-47), ECOs (PDF 88-107),
net list (PDF 51-55). Read from 300 dpi sheets and 600 dpi re-renders.

Conventions
- "as drawn" = read off the schematic. "INFERENCE" = my deduction, evidence given.
- Channel numbers: the panel/manual calls them 1..8; the schematic nets are 0-based
  (CNLSH0..7, CNL0..CNL7 OUT). User channel n = schematic channel n-1.
  - ch1, ch2 = CNL0, CNL1: "dynamic" filters (SSM2044), sheet 20.
  - ch3..ch6 = CNL2..CNL5: fixed 5-pole low-pass filters, sheet 19.
  - ch7, ch8 = CNL6, CNL7: direct, sheet 18.
  (Debug test 13 text, PDF 44: "Channels 1 and 2 are the dynamic filters. Channels 3 thru 6 are
  fixed filters. Channels 7 and 8 are direct outputs." Owner's manual p.20 agrees.)
- Node names below are mine; schematic net names (e.g. +DACOUT.V) are kept where they exist.
- GND = analog ground (slash symbol). V+15 / V-15 / V+5 = rails.
- Netlist lines: `designator  value  nodeA  nodeB  [notes]`.

---------------------------------------------------------------------------------------------

## 0. Signal chain overview

```
sound RAM/ROM 12-bit (SDB0..11)
 -> IC100 AD7541 12-bit MDAC, VREF = +10.0 V (IC101 TL084 inverter from -15 V)
 -> IC99 LF356 I-to-V, bipolar offset from -15 V via R43 + RT4  => +DACOUT.V (about +-5 V)
 -> IC97 AD7524 8-bit MDAC (VREF = DACOUT; code LD0..7 from IC88 74S288 "D2LOG" PROM)
 -> IC98 NE5534 I-to-V                                              => 4051 COM
 -> IC112 4051B demux (CNLS0..2, strobe +SHSTB.D)
 -> 8 hold caps 4700 pF poly (C95..C102) + TL084 unity buffers     => CNLSH0..7
 -> ch1-2: 33k/200R pad -> SSM2044 4-pole VCF -> TL084 transimpedance (15k||470p) -> CNLO0/1
    ch3-6: 5th-order unity-gain Sallen-Key low-pass (TL084 x2 per channel)
    ch7-8: none
 -> 1.0k series -> individual out jack (switched/normalled, J11..J18)
 -> jack normal contact -> 22k -> mix summing node -> TL084 mix amp, MIX VOL 10k log pot as
    feedback rheostat -> 1.0k -> MIX OUT J19
 metronome: IC31 74LS273 QH -> 1N914 -> 1.0k -> METR OUT J10; and -> 100k -> MET VOL 10k log
    pot (to GND) -> wiper -> 4.7k -> mix summing node
```

---------------------------------------------------------------------------------------------

## 1. DAC section (sheet 18, 7-32)

### 1.1 Parts (part numbers confirmed by parts list PDF 111)
- IC100 = AD7541, "7541 12 Bit MDAC" (E-mu II337). Schematic label "IC100 AD7541".
- IC101 = TL084 (one section used here: pins 1,2,3; other sections are on sheets 6 and 17).
- IC99 = LF356 (E-mu IL301).
- IC97 = AD7524, "7524 MDAC" (E-mu II331).
- IC98 = NE5534 (E-mu IL108).

### 1.2 Reference (IC101 section A, inverting amp from -15 V)
```
R52   15.0K 1%   V-15      REF_SUM        (R52 pin1 at -15 V)
R53   10.0K 1%   REF_SUM   VREF           (feedback)
IC101 TL084      pin2(-)=REF_SUM  pin3(+)=GND  pin1(out)=VREF
```
VREF = -(R53/R52) x (-15 V) = **+10.0 V** (computed). Feeds IC100 pin 17 VREF.
Tolerance chain: 1 % resistors, rail -15 V (VR2 LM337, computed -14.99 V, spec 14.25..15.75).

### 1.3 12-bit DAC + output amp
```
IC100 AD7541: pin17 VREF=VREF, pin16 +V=V+15, pin3 GND=GND,
              pin1 OUT1=DAC_SUM, pin2 OUT2=GND, pin18 FB(RFB)=DACOUT,
              pin4 MSB=SDB11, pin5=SDB10, pin6=SDB9, pin7=SDB8, pin8=SDB7, pin9=SDB6,
              pin10=SDB5, pin11=SDB4, pin12=SDB3, pin13=SDB2, pin14=SDB1, pin15 LSB=SDB0
IC99  LF356:  pin2(-)=DAC_SUM, pin3(+)=GND (tied to OUT2), pin6(out)=DACOUT (+DACOUT.V),
              pin1 / pin5 = balance (RT3)
C83   33pF       DAC_SUM   DACOUT         (feedback cap; ECO 180: was 3.3 pF; parts list still says 3.3 pF)
R43   15.0K 1%   DAC_SUM   RT4_A          (bipolar offset current from -15 V)
RT4   50K 1T     RT4_A     V-15           (trimpot as rheostat: pin1=RT4_A, pin3 wiper tied to pin2 = V-15; CW toward pin1 = less R)
RT3   25K 1T     IC99 pin1 (RT3 pin2) .. IC99 pin5 (RT3 pin1), wiper pin3 = V+15   (LF356 offset null)
```
Data wiring is straight binary, no inverter drawn on sheet 18 (SDB11 -> MSB pin 4 ... SDB0 -> LSB pin 15).

Transfer (INFERENCE from topology; R_fb is the AD7541's internal feedback resistor, value not
in the manual — matched to its ladder per the part's function):
```
DACOUT = 15 V * Rfb/(R43 + RT4) - 10 V * D/4096        (D = 12-bit code 0..4095)
```
- Unipolar part: 0 .. -9.9976 V; the R43/RT4 current shifts it up. RT4 is trimmed so that
  IC99 pin 6 < 1 mV (trim table) -> with the idle code at mid-scale that sets
  15*Rfb/(R43+RT4) = 5.000 V, i.e. DACOUT = +5 V at D=0, 0 V at D=0x800, -4.9976 V at D=0xFFF.
  Evidence for 0x800 = 0 V: debug test 15 "Trim RT1 until the display reads 800" (sampling ADC
  zero, PDF 45) reads like hex mid-scale. Not stated explicitly — see section 7.
- LSB = 10 V / 4096 = 2.441 mV.
- DACOUT polarity is inverted w.r.t. code (higher code -> more negative).
- +DACOUT.V also goes to sheet 17 (IC91 LF311 comparator of the sampling SAR; parts list calls
  IC91 "LF311", sheet 17 draws "LM311").

### 1.4 Level MDAC (IC97 AD7524) + IC98 NE5534
```
IC97 AD7524:  pin15 VREF=DACOUT, pin14 +V=VDD24, pin3 GND=GND,
              pin13 WR and pin12 CE tied to GND (latch transparent, always enabled),
              pin1 OUT1=LVL_SUM, pin2 OUT2=GND, pin16 FB(RFB)=LVLOUT,
              pin4 MSB=LD7, pin5=LD6, pin6=LD5, pin7=LD4, pin8=LD3, pin9=LD2, pin10=LD1, pin11 LSB=LD0
R39   100R 5%     V+5      VDD24          (supply filter)
C86   10uF 16V    VDD24(+) GND            (tantalum, CT316)
IC98  NE5534: pin2(-)=LVL_SUM, pin3(+)=GND (tied to OUT2), pin6(out)=LVLOUT, pins 1/8 balance, 5/8 comp
C82   10pF        LVL_SUM  LVLOUT         (feedback cap)
RT2   100K 1T     IC98 pin1 (RT2 pin2) .. IC98 pin8 (RT2 pin1), wiper pin3 = V+15   (NE5534 offset null)
C?    22pF "kluge" IC98 pin5  IC98 pin8   (compensation; parts list: 22 pF CC302 "ECO 127"; ECO 127 sheet not in manual)
```
LVLOUT goes straight to IC112 (4051) COM pin 3 — no series resistor drawn.

Transfer: `LVLOUT = -DACOUT * L / 256` (L = 8-bit code on LD7..0; AD7524 unipolar
multiplying mode, Rfb matched internally). So the channel signal = +(10 V*D/4096 - Voff)*L/256:
higher sample code -> more positive channel voltage, about +-5 V * L/256 peak.

Where LD0..7 come from (sheet 8, 7-22; digital, given for completeness):
IC88 74S288 32x8 PROM labelled "D2LOG" (parts list "74S288 Log PROM IC88"), /OE grounded.
Address A4..A1 = QD..QA of the 74HCT670 register files IC87/IC86 (written from Z-80 D7..D4),
A0 = QD of IC84/IC85 (written from D3); the other three lower outputs are bank bits SMA18..16.
Register files are read by channel address CNLS0..2. So the level is a 5-bit value per channel
mapped through a log PROM to the 8-bit MDAC code. **PROM contents are not in the manual and not
in private/sp12/dl** — needed for the model.

Supply note (as drawn): pin 14 of IC97 carries both the R39/C86 node and a "+5V" flag; read
literally R39 would be shorted. INFERENCE: the flag names the filtered +5 V at the pin. No audio effect.

---------------------------------------------------------------------------------------------

## 2. Demultiplexer and sample/holds (sheet 18)

```
IC112 4051B: pin3 COM=LVLOUT, pin6 "ENB" (drawn with inversion bubble) = +SHSTB.D,
             pin11 A0=+CNLS0.D, pin10 A1=+CNLS1.D, pin9 A2=+CNLS2.D, pin7 Vee=V-15
             pin16 VDD, pin8 VSS: NOT DRAWN (see section 7)
             X0 pin13=HOLD0, X1 pin14=HOLD1, X2 pin15=HOLD2, X3 pin12=HOLD3,
             X4 pin1=HOLD4,  X5 pin5=HOLD5,  X6 pin2=HOLD6,  X7 pin4=HOLD7
```
Hold caps (all "4700pF poly", parts list "4700 pf Poly CP108 C95-102"), pin 2 to a common GND bus:
```
C102  4700pF poly  HOLD0  GND
C101  4700pF poly  HOLD1  GND
C100  4700pF poly  HOLD2  GND
C99   4700pF poly  HOLD3  GND
C98   4700pF poly  HOLD4  GND
C97   4700pF poly  HOLD5  GND
C96   4700pF poly  HOLD6  GND
C95   4700pF poly  HOLD7  GND
```
Buffers: two TL084s, each section a unity-gain follower (out tied to -in), no per-channel resistor
between switch and cap or cap and buffer:
```
buffer A sec(12+,13-,14out): HOLD0 -> SH0 = +CNLSH0.V  (-> sheet 20, ch1)
buffer A sec(10+, 9-, 8out): HOLD1 -> SH1 = +CNLSH1.V  (-> sheet 20, ch2)
buffer A sec( 3+, 2-, 1out): HOLD2 -> SH2 = +CNLSH2.V  (-> sheet 19, ch3)
buffer A sec( 5+, 6-, 7out): HOLD3 -> SH3 = +CNLSH3.V  (-> sheet 19, ch4)
buffer B sec(12+,13-,14out): HOLD4 -> SH4 = +CNLSH4.V  (-> sheet 19, ch5)
buffer B sec(10+, 9-, 8out): HOLD5 -> SH5 = +CNLSH5.V  (-> sheet 19, ch6)
buffer B sec( 3+, 2-, 1out): HOLD6 -> SH6 -> R76 (ch7 direct)
buffer B sec( 5+, 6-, 7out): HOLD7 -> SH7 -> R75 (ch8 direct)
```
Buffer designators: printed as "IC11?" with the last digit hidden under the triangle.
INFERENCE: IC111 and IC113 (parts list TL084 = IC76, IC92, IC101, IC111, IC113, IC121-122, IC124;
ECO 180 board drawing shows IC111, IC112, IC113 in a row beside IC97-99; power-spec test points
IC113 pin 4 / pin 11 are TL084 supply pins). Which one is "A" vs "B" is not readable.

Direct outs ch7/ch8 (sheet 18):
```
R76   1.0K 5%   SH6     J12_T        (J12 = "CNL6 OUT", 1/4" phone, N/C switched, parts list J11-18 "N/C")
J12   tip pin2 = J12_T, sleeve pin1 = GND, normal pin6 = +CNLSH6.V  (tip-to-normal closed with no plug)
R75   1.0K 5%   SH7     J11_T        (J11 = "CNL7 OUT")
J11   tip pin2 = J11_T, sleeve pin1 = GND, normal pin6 = +CNLSH7.V
```
+CNLSH6.V / +CNLSH7.V go to the mix bus on sheet 19 (R56 / R54).
(Checked at 600 dpi: R76 pin 1 joins only SH6; it does not touch the +CNLSH5.V node above it.)

Strobe sense: the 4051's pin 6 is INH (high = all switches off) per the part's function; the
schematic draws it as an active-low "ENB" driven by a net called +SHSTB.D (source sheet 4 per
net list). Timing of SHSTB vs CNLS is digital (sheets 4/7), not covered here.

---------------------------------------------------------------------------------------------

## 3. Output filters per channel

### 3.1 ch1 and ch2 — "dynamic" filters (sheet 20, 7-34)

Chip: **SSM2044** ("SSM2044 4 pole filter", E-mu IL303, IC123 and IC125 — parts list PDF 111).
- ch1 (CNLSH0 -> +CNLO0.V): IC125, trim RT6, Q test points TP12/TP13 ("CNL 0 OSC"),
  cutoff driven by +GAIN1.D.
- ch2 (CNLSH1 -> +CNLO1.V): IC123, trim RT5, Q test points TP10/TP11 ("CNL 1 OSC"),
  cutoff driven by -GAIN2.D.

SSM2044 pins as drawn: 1 +SIG, 15 -SIG, 13 FREQ, 2 Q, 3 OUT, 16 +V, 9 V-, 8 GND,
14 C1a, 12 C1b, 11 C2a, 10 C2b, 7 C3a, 6 C3b, 5 C4a, 4 C4b.

Netlist ch1 (IC125); ch2 (IC123) in brackets:
```
R114 [R123]  33K 5%       +CNLSH0.V      F0_SIG     (ECO 132: R114 39K -> 33K "document error"; parts list R114,R123 = 33k)
R117 [R126]  200R 5%      F0_SIG         GND
R103 [R132]  200R 5%      F0_NSIG        GND
IC125 pin1 +SIG = F0_SIG, pin15 -SIG = F0_NSIG, pin16 = V+15, pin9 = V-15, pin8 = GND
C143 [C136]  0.01uF cer   IC pin14 (C1a)  IC pin12 (C1b)   (parts list .01 uF 20 %)
C131 [C125]  0.01uF cer   IC pin11 (C2a)  IC pin10 (C2b)   (.01 uF 20 %)
C118 [C124]  0.01uF cer   IC pin7  (C3a)  IC pin6  (C3b)   (.01 uF 20 %)
C119 [C130]  820pF cer    IC pin5  (C4a)  IC pin4  (C4b)   (parts list 820 pf CC307 C119,C130 — confirmed, not 0.01)
-- output, current-to-voltage --
IC pin3 OUT = F0_OUT
R?  "kluge" 3.3K 5%       F0_OUT         GND        (no designator; not in parts list)
C?  "kluge" 10uF 16V      F0_OUT(-)      F0_IV(+)   (electrolytic/tant, + toward op-amp; no designator)
R124 [R127]  15K 5%       F0_IV          +CNLO0.V   (feedback)
C142 [C137]  470pF cer    F0_IV          +CNLO0.V   (feedback)
IC124 TL084 sec (13-,12+,14out) [sec (2-,3+,1out)]: -in = F0_IV, +in = GND, out = +CNLO0.V [+CNLO1.V]
-- resonance (Q) --
R111 [R116]  4.7K 5%      IC pin2 (Q)    TP12 [TP10]
TP13 [TP11]  = V+15
   Normal operation: TP12 open -> nothing else on pin 2 (as drawn) -> Q input floating.
   Trim: short TP12-TP13 -> pin 2 fed from +15 V via 4.7k -> self-oscillation.
-- cutoff (FREQ) control --
D9  [D8]     1N914        +GAIN1.D (cathode, pin1) [-GAIN2.D]   F0_D (anode, pin2)
R98 [R96]    100R 5%      F0_D           F0_VC
C111 [C109]  10uF 16V     F0_VC(+)       GND        (tantalum CT316)
R135 [R101]  30K 5%       V+15           F0_VC
R125 [R97]   15K 5%       F0_VC          F0_FREQ
R118 [R113]  390R 5%      F0_FREQ        GND
R112 [R102]  39K 5%       F0_FREQ        V-15
R104 [R89]   220K 5%      F0_W           F0_FREQ
RT6  [RT5]   10K 1T       pin1 (CW end) = V-15, pin2 = V+15, pin3 wiper = F0_W
IC pin13 FREQ = F0_FREQ
```
IC124 designator: ch1 section printed "IC124"; ch2 section printed "IC12?" with the digit hidden —
INFERENCE IC124 (third TL084 section on this sheet pair, see mix amp).

**How the cutoff is driven (as drawn + computed):**
The control is NOT from the level DAC or from another S/H. It is an RC envelope keyed by a
digital latch bit:
- +GAIN1.D = IC31 74LS273 QF (pin 15, data bit D5) and -GAIN2.D = IC31 QE (pin 12, D4), sheet 5.
  IC31 is the push-button row latch (clock -CSWPBL.D); the same latch carries the metronome bit
  (QH), -INPUT.D (QG), +SMPTE.D (QD) and the button-row decoder bits (QA-QC).
- The same two nets also select the sample-preamp gain on sheet 6 (IC102 4053 A/B inputs). The
  net list (PDF 52) lists only page 6 as destination; sheet 20 uses them too. Sheet 6 labels the
  second one "+GAIN2.D", sheets 5 and 20 "-GAIN2.D".
- GAIN line low: D9 conducts, C111 is pulled down through R98 (100 R) to about
  V_OL + V_diode; tau ~ 10 uF x 100 R = 1 ms (+ diode/driver resistance, not given).
- GAIN line high: D9 off (as long as the pin sits above ~V_C - 0.6 V), C111 recharges from +15 V
  through R135 toward the divider value ~ +4.99 V; tau = 10 uF x (30k || (15k + 376 R)) = 0.10 s.
- FREQ pin voltage (computed, exact node equation, R_par = 375.8 R):
  ```
  V_FREQ = 0.025053*V_C + 0.0017082*V_W - 0.14454 V     (V_W = RT wiper, -15..+15 V)
  ```
  V_C high (~4.99 V): V_FREQ = -0.020 V (RT centred); V_C low (0.6..0.9 V): -0.130..-0.122 V.
  Swing between the two GAIN states ~ 102..110 mV. RT5/RT6 full travel moves V_FREQ by 51 mV
  (+-25.6 mV).
- So each strike of the GAIN bit gives a fast jump of the FREQ voltage and a 0.1 s exponential
  return. Which direction raises cutoff, and the volts/octave, depend on the SSM2044 FREQ-input
  law, which the manual does not give (section 7). Owner's manual p.20: "Channels 1 and 2 have
  dynamic filters whose bandwidth varies in time".

Signal levels: the 33k/200R pad is x0.00602 (-44.4 dB): +-5 V at CNLSH0 -> +-30 mV at +SIG.
-SIG sees 200 R to ground (matching). Output is taken as a current: the 10 uF couples it into
the TL084 virtual ground; the 3.3 k only sets the OUT pin's DC (AC-wise it is in parallel with
0 ohm). Transimpedance 15 k, with 470 pF -> pole at 22.6 kHz; coupling HPF corner 1/(2 pi 3.3k 10u)
= 4.8 Hz. INFERENCE: the "kluge" 3.3 k + 10 uF were added later; before them OUT was probably
direct into the summing node. INFERENCE from the cap's "+" being on the op-amp side: the OUT
pin was expected to sit below 0 V DC. Overall gain ch1/2 needs the SSM2044 transconductance —
not in the manual.

C4 = 820 pF vs 10 nF on C1..C3: as drawn and as listed. With equal stage currents the 4th
section would sit ~12x (10n/820p) above the other three — INFERENCE, depends on the chip's
internal structure (datasheet). Self-oscillation trim target 1.3 kHz is set with this network.

### 3.2 ch3..ch6 — fixed filters (sheet 19, 7-33)

Topology (all four identical, values scale): unity-gain all-pole low-pass, **5th order**:
stage 1 = passive RC + 2-pole unity-gain Sallen-Key (3 poles, one op-amp);
stage 2 = 2-pole unity-gain Sallen-Key (one op-amp). Op-amps are TL084 followers (out tied to -in).
Caps are ceramic (parts list CC311 .01 uF, CC324 1000 pF) except the 4700 pF (CP108 plastic), 10 %.

Generic netlist (n = 2..5, i.e. ch3..ch6):
```
Ra   (in)   +CNLSHn.V  Fn_A
C1   4700pF Fn_A       GND
Rb          Fn_A       Fn_B
C2   0.01uF Fn_B       Fn_M        (feedback to stage-1 output)
Rc          Fn_B       Fn_C
C3   1000pF Fn_C       GND
OPA  TL084 follower    +in = Fn_C, -in = out = Fn_M
Rd          Fn_M       Fn_D
C4   0.01uF Fn_D       Fn_O        (feedback to stage-2 output)
Re          Fn_D       Fn_E
C5   1000pF Fn_E       GND
OPB  TL084 follower    +in = Fn_E, -in = out = Fn_O
Rout 1.0K 5% Fn_O      Jn_T        (jack tip)
Jack tip pin2 = Jn_T, sleeve pin1 = GND, normal pin6 = Jn_N
Rmix 22K 5% Jn_N       MIXSUM
```
Values per channel (schematic, all confirmed against parts list):

| ch | net | Ra | C1 | Rb | C2 | Rc | C3 | OPA sec | Rd | C4 | Re | C5 | OPB sec | Rout | jack | Rmix |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 3 | CNLSH2 | R81 7.5k | C115 | R88 3.6k | C129 | R110 6.2k | C123 | IC122 (10+,9-,8) | R95 6.2k | C141 | R122 6.2k | C135 | IC122 (12+,13-,14) | R131 | J16 "CNL2 OUT" | R62 |
| 4 | CNLSH3 | R80 6.2k | C114 | R87 3.0k | C128 | R109 5.1k | C122 | IC122 (5+,6-,7) | R94 5.1k | C140 | R121 5.1k | C134 | IC122 (3+,2-,1) | R130 | J15 "CNL3 OUT" | R60 |
| 5 | CNLSH4 | R79 5.1k | C113 | R86 2.4k | C127 | R108 4.3k | C121 | IC12? (10+,9-,8) | R93 4.3k | C139 | R120 4.3k | C133 | IC12? (12+,13-,14) | R129 | J14 "CNL4 OUT" | R59 |
| 6 | CNLSH5 | R78 4.3k | C112 | R85 2.2k | C126 | R107 3.9k | C120 | IC12? (5+,6-,7) | R92 3.9k | C138 | R119 3.9k | C132 | IC12? (3+,2-,1) | R128 | J13 "CNL5 OUT" | R58 |

C1 = 4700 pF 10 %, C2 = C4 = 0.01 uF, C3 = C5 = 1000 pF 10 % in every channel. All R 5 %.
ch5/ch6 op-amp printed "IC12?" (digit hidden); INFERENCE IC121 (only remaining TL084 in the
parts list; ch3/ch4 read "IC122").

Computed response (exact nodal solution of the drawn network, ideal op-amps):

| ch | stage-1 poles | stage-2 SK | -3 dB | -6 dB | @10 kHz | @15 kHz | @20 kHz | -40 dB at |
|---|---|---|---|---|---|---|---|---|
| 3 | real 7.41 kHz + pair 8.32 kHz Q 0.62 | 8.12 kHz Q 1.58 | **7.94 kHz** | 8.94 kHz | -10.0 dB | -27.0 dB | -39.5 dB | 20.2 kHz |
| 4 | real 8.81 kHz + pair 10.13 kHz Q 0.62 | 9.87 kHz Q 1.58 | **9.64 kHz** | 10.85 kHz | -3.8 dB | -18.7 dB | -31.1 dB | 24.5 kHz |
| 5 | real 11.65 kHz + pair 11.83 kHz Q 0.61 | 11.70 kHz Q 1.58 | **11.56 kHz** | 12.96 kHz | -1.1 dB | -11.3 dB | -23.3 dB | 29.5 kHz |
| 6 | real 15.27 kHz + pair 12.34 kHz Q 0.64 | 12.91 kHz Q 1.58 | **13.11 kHz** | 14.57 kHz | +0.1 dB | -7.0 dB | -18.6 dB | 32.9 kHz |

Stage-2 SK: f0 = 1/(2 pi R sqrt(C4 C5)), Q = 0.5 sqrt(C4/C5) = 1.581 (equal R). The pole set is
close to a 5th-order Butterworth (Q 0.618 / 1.618 + real pole); ch6 shows +0.33 dB ripple at
7.8 kHz. DC gain 1. Asymptotic slope 30 dB/oct. Owner's manual p.20 calls ch3/4 "muted by a
constant amount" and ch5/6 "somewhat less muted" — consistent with the corners.

Measured units: three recorded units' ch3-6 cut less above the corners than the drawn values
give, each channel alike, and fit one scale on the ceramic caps C2-C5 (0.93, 0.87, 0.89 of their
printed values; ch7 flat in all three). The model uses 0.90 (core/analog.h,
`Calibration::ceramicScale`): -3 dB at 8.64, 10.51, 12.64 and 14.35 kHz.

### 3.3 ch7, ch8 — direct (sheet 18): no filter; S/H buffer -> 1.0 k -> jack (section 2).

---------------------------------------------------------------------------------------------

## 4. Output stage and mix (sheets 19, 5, front panel, audio cable)

### 4.1 Individual outputs
All eight: op-amp output -> 1.0 k 5 % -> tip of a switched (N/C) 1/4" jack; sleeve to GND;
the normal (switch) contact feeds the mix through 22 k. Plugging a cable opens the switch and
removes the channel from the mix (functional test PDF 33: "Plugging into the separate outputs
will remove that sound from the mix output").
```
ch1: R134 1.0K  +CNLO0.V  J18_T ; J18 "CNL0 OUT" normal -> R65 22K -> MIXSUM
ch2: R133 1.0K  +CNLO1.V  J17_T ; J17 "CNL1 OUT" normal -> R63 22K -> MIXSUM
ch3: R131 1.0K  F2_O      J16_T ; J16 normal -> R62 22K -> MIXSUM
ch4: R130 1.0K  F3_O      J15_T ; J15 normal -> R60 22K -> MIXSUM
ch5: R129 1.0K  F4_O      J14_T ; J14 normal -> R59 22K -> MIXSUM
ch6: R128 1.0K  F5_O      J13_T ; J13 normal -> R58 22K -> MIXSUM
ch7: R76  1.0K  SH6       J12_T ; J12 normal = +CNLSH6.V -> R56 22K (sheet 19) -> MIXSUM
ch8: R75  1.0K  SH7       J11_T ; J11 normal = +CNLSH7.V -> R54 22K (sheet 19) -> MIXSUM
```
Output impedance 1.0 k. Each channel sees 1.0 k + 22 k = 23 k into the mix virtual ground.
Levels: no voltage spec in the manual; "THE INDIVIDUAL CHANNEL AND METRONOME OUTPUTS ARE ALWAYS AT
FULL LEVEL" (PDF 32) i.e. not after the MIX pot. From section 1: ch3..ch8 peak ~ +-5 V x L/256
(unloaded, filters unity).

### 4.2 Mix amp
```
MIX AMP  TL084 sec (9-, 10+, 8out): -in = MIXSUM, +in = GND, out = MIXOUT
CN5 (6-pin Molex, main board) pin3 = MIXSUM, pin6 = MIXOUT, pin1 = GND (the +in/ground line), pin2 = MET_POT, pin4 = SMPL jack, pin5 = sample in
R68   1.0K 5%  MIXOUT  J19_T ; J19 "MIX OUT" 1/4" phone (mono, parts list J19-20), sleeve GND
```
Designator printed "IC12?" (digit hidden). INFERENCE: IC124 (TL084 list has IC124; sheet 20 uses
IC124 sections 12-14 and 1-3, leaving 8-10 for the mix).

Front panel (current rev, S-7601-001 page 2 of 4, PDF 60; connector CN3 on the panel = CN5 on
the main board, straight pin-for-pin per audio-cable drawing 7-37):
```
RT10 MIX VOL 10K Log:  pin3 (CW end) = CN3-3 (MIXSUM), wiper pin2 = CN3-3, pin1 = CN3-6 (MIXOUT)
       -> feedback rheostat R_fb = R(pin1..wiper): 10 k at full CW, 0 at full CCW.
       Mix gain per channel = -R_fb / 23 k; max -0.435 (-7.2 dB).
RT9  METRONOME VOL 10K Log: pin3 = CN3-2 (MET_POT), pin1 = CN3-1 (GND), wiper pin2 -> R1
R1   4.7K 5%   RT9 wiper   CN3-3 (MIXSUM)          (front-panel parts list: 4.7 kohm R1)
RT12 SAMPLE GAIN 10K Log: pin3 = CN3-4 (sample jack J20 tip), pin1 = CN3-1 (GND), wiper -> C7(+)
C7   10uF tant  RT12 wiper(+)   C7_C6(-)
C6   10uF tant  C7_C6(-)        CN3-5(+)               (back-to-back = non-polar; to IC102 on sheet 6)
```
Early piggyback-rev panel (page 2 of 2, PDF 57) has the same circuit with designators swapped
(RT9 = MIX, RT10 = MET, RT11 = SAMPLE) and the metronome series resistor 10K (designator
unreadable, "R3"/"R9") instead of 4.7 k. Front-panel parts list matches the current rev (R1 4.7 k).

### 4.3 Metronome (sheet 5, 7-19)
```
IC31  74LS273 QH pin19 = MET_Q     (data bit D7 of the -CSWPBL.D latch; ECO 147: IC31 must be LS, not HCT)
D12   1N914    MET_Q (anode, pin2)  MET (cathode, pin1)
R?    "KLUGE" 1K 5%    MET   GND
R106  1.0K 5%  MET     J10_T       (J10 "METR OUT", 1/4" phone, mono — not switched)
R?    "KLUGE" 100K 5%  MET   MET_POT (CN5-2, "TO MET ATTEN")
```
Theory text (PDF 16): "The metronome pot is connected from the metronome output to ground. The
wiper is then summed into the mix out with the rest of the output channels."
Click waveform = software pulse on D7 (debug test 08: a click every 600 ms). Amplitude ~ 74LS273
V_OH - V_D12 into 1 k || ... (not specified in the manual). Ideal small-signal gain MET -> MIXOUT
with both pots full CW: -(3.197k/103.2k)/4.7k x 10k = -0.066 (computed).
Plugging into METR OUT does not remove the click from the mix (plain jack).

---------------------------------------------------------------------------------------------

## 5. Power rails (sheet 21, 7-35; AC harness 7-36)

Transformer secondaries -> CN6 (6-pin Molex, main board). Harness colours (7-36): pin2 orange =
diode-bridge (+) of the 12 V winding, pin3 violet = bridge (-), pins 4 / 5 grey = ends of the
36 V CT winding, pin1 green = centre tap, pin6 green = chassis stud (ECO 136). On sheet 21:
CN6-3 and CN6-6 join a ground symbol; CN6-1 = C153(-), TP1, TP2, ground.
```
+-15 V (analog):
D3,D4,D5,D6  1N4002  bridge on CN6-4 / CN6-5
C85   470uF 40V  +raw   GND           C77  470uF 40V  GND  -raw
VR1   7815        in=+raw  out=V+15  gnd=GND        (TP5 = +15 V)
VR2   LM337       in=-raw  out=V-15  adj=VR2_ADJ    (TP6 = -15 V)
R30   121R 1%     VR2_ADJ  V-15
R29   1.33K 1%    VR2_ADJ  GND        -> V-15 = -1.25*(1+1330/121) = -14.99 V (computed)
C78   10uF 25V on V+15;  C79 10uF 25V on V-15;  0.1uF decouplers C52,C64,C80,C93,C92,C117 (+15) / C50,C63,C75,C90,C89,C11x (last digit overprinted) (-15)
TP3, TP4 = ground (rail midpoint / VR1 gnd)
+5 V:
CN6-2 -> C153 4700uF 15V (to CN6-1) -> VR4 LM350 ("Wire Mounted", on the back panel)
R137  121R 1%   VR4_ADJ  V+5 ;  R136 365R 1%  VR4_ADJ  GND  -> +5.02 V (computed)
C152 10uF 16V + 0.1 uF decouplers. VR3 7805 + D11/D13/D7 + battery BA1 = +5 V non-volatile (not audio).
```
Audio-path rail use (as drawn): AD7541 VDD +15 V; AD7524 VDD +5 V (via R39 100 R / C86);
4051 Vee -15 V (VDD not drawn); SSM2044 +15/-15/GND; reference from -15 V (R52); RT2/RT3 null
wipers to +15 V; RT4 rheostat to -15 V; dynamic-filter CV from +15 (R135/R101), -15
(R112/R102), RT5/RT6 across +-15. TL084/LF356/NE5534 supply pins not drawn (IC113 pins 4/11 =
+15/-15 per the power spec test points).
Theory (PDF 30): 36 V CT -> D3-D6 -> C85/C77 -> VR1/VR2 = +-15; 12 V -> bridge -> C153 -> VR4 = +5;
power-OK circuit Q2-Q4/D1 trips when unregulated +5 < 6.2 V.

---------------------------------------------------------------------------------------------

## 6. Calibration and test checks (service section PDF 32-47)

Trim conditions (PDF 36): six trimmers on the main board; RT2, RT3, RT4 with a DVM to analog
ground, in this order: RT2 -> RT3 -> RT4, then RT1 (debug EPROM). RT5/RT6 any time, scope or
counter "connected to the mix out". Warm-up >= 15 minutes.

| # | Trim / test | Where | Expected | Notes for automation |
|---|---|---|---|---|
| T1 | RT2 (IC98 NE5534 offset null, 100k) | IC98 pin 2 | \|V\| < 5 mV | 1st. Pin 2 is the summing node; DAC state during trim not stated |
| T2 | RT3 (IC99 LF356 offset null, 25k) | **not given** (blank in the table) | \|V\| < 1 mV | 2nd. Test point missing in the manual |
| T3 | RT4 (bipolar offset, 50k rheostat) | IC99 pin 6 (+DACOUT.V) | \|V\| < 1 mV | 3rd. Implies the idle DAC code gives 0 V (mid-scale, see 1.3) |
| T4 | RT1 (sample-input offset, ECO 128: 100k trim + 1.5M kluge, now "next to C65", sheet 17) | debug EPROM test 15 "DAC Trim" | display reads **800** | sampling path; INFERENCE hex 0x800 = mid-scale |
| T5 | RT6 (ch1 / CNL0, IC125 FREQ) | short TP12-TP13 ("CNL 0 OSC"), measure at mix out | oscillation **1.3 kHz** ("760 microseconds") | 1/1.3 kHz = 769 us; manual's 760 us -> 1.316 kHz. GAIN1 state during trim not stated |
| T6 | RT5 (ch2 / CNL1, IC123 FREQ) | short TP10-TP11 ("CNL 1 OSC"), at mix out | 1.3 kHz (760 us) | as T5, GAIN2 |
| P1 | +15 V analog | IC113 pin 4 | 14.25 .. 15.75 V | |
| P2 | -15 V analog | IC113 pin 11 | -14.25 .. -15.75 V | |
| P3 | +5 V digital | IC18 pin 20 | 4.75 .. 5.25 V | |
| P4 | +5 V non-volatile | IC1 pin 2 | 4.75 .. 5.25 V; power off >= 2.5 V | |
| D13a | Debug test 13 "Sound" | chosen output channel 1..8 | 1 kHz sine | per-channel filter/gain check: ch3-6 should read the section-3.2 attenuation at 1 kHz (~0 dB) |
| D13b | Debug test 13 "Bit" | DAC output (IC99 pin 6) | 4096-step staircase, all 12 bits | DAC linearity / missing bits |
| D08 | Debug test 08 metronome | mix out and METR OUT | click every 600 ms | METR OUT "always at full level" |
| D16 | Debug test 16 dynamic buttons (front-panel trimmer) | display | 20 .. 200 from light to hard hit | not audio path (velocity) |
| D02 | Debug test 02 sliders | display | 0 .. 255, jitter <= +-2 | level source |
| F4 | Functional: plug into an individual out | mix out | that channel leaves the mix | jack normal contacts J11-J18 |
| F4b | Functional: individual/metronome outs | | always full level (independent of MIX pot) | |
| F6 | Functional pot test: metronome pot at minimum | mix out | no metronome heard | RT9 fully CCW puts the wiper at GND, so no current flows through R1 into MIXSUM |
| F6b | Functional sample pot sweep max -> min while sampling | User 1 playback | steadily decreasing level, no clicks | sampling path |
| S17 | Debug test 17 SMPTE pulse width (not audio) | IC94 pin 12 | 250..305 us; with play 5 held 300..370 us | |

Derived checks I computed (not in the manual; use as model sanity tests):
- VREF (IC101 pin 1 / IC100 pin 17) = +10.00 V.
- DACOUT span: +5 V (code 0) .. -4.9976 V (code 0xFFF) once T3 holds; LSB 2.441 mV.
- LVLOUT = -DACOUT x L/256.
- Fixed filter -3 dB: ch3 7.94 k, ch4 9.64 k, ch5 11.56 k, ch6 13.11 kHz.
- Mix gain max -0.435 per channel; metronome -> mix max -0.066 x V(MET).
- VR2 -14.99 V, VR4 +5.02 V.
- Dynamic filter FREQ node: ~108 mV step between GAIN states, 0.10 s recovery, 1 ms attack.

---------------------------------------------------------------------------------------------

## 7. ECOs touching the audio path (PDF 88-107)

- ECO 127 (sheet not in the manual; referenced by the parts list): 22 pF on IC98 ("kluge 22pF",
  drawn) and 1N34A germanium diodes. ECO 180/181 (12-17-85, PDF 105-106) says R65 and R63 must
  NOT have "2 diodes klueged onto them" and "reattach 22k resistors" — "to eliminate distortion
  on tom channels in mix out". So pre-ECO-180 units had a diode at each of the ch1/ch2 mix
  resistors (R65, R63); schematics show the post-ECO plain 22 k. (Also says toms sit on ch1/ch2.)
- ECO 180/181: C83 3.3 pF -> 33 pF (IC99 feedback). The ECO gives two reasons together ("eliminate
  distortion on tom channels in mix out", "improve sound quality of sampling"); pairing the C83
  change with the sampling reason is my reading. Schematic shows 33 pF; parts list still 3.3 pF.
- ECO 132 (7-23-85): R114 39K -> 33K (dynamic filter ch1 input), "document error". Schematic 33K.
- ECO 128 (7-8-85): RT1 5K removed from sheet 17, 100K trimmer + 1.5M added (sample filter DC
  offset; first ~30 machines); IC91 pins 5-6 jumpered. Sampling path only.
- ECO 152: two 10 uF tantalums back-to-back in series with R36 (anti-alias filter DC block, sheet 17).
- ECO 136: chassis ground wire to CN6 pin 6. ECO 155: ferrite toroid (16 turns) in the
  switch-to-fuse AC wire. ECO 147: IC31 74HCT273 -> 74LS273 (the latch that drives GAIN1/GAIN2
  and the metronome).

---------------------------------------------------------------------------------------------

## 8. Uncertain / unreadable / inferred

1. **SSM2044 behaviour**: FREQ input law (V/oct, sign, temperature coefficient), Q-pin current
   law, signal-input range, output transconductance and OUT DC level are not in the manual.
   Needed for ch1/ch2 cutoff vs time, resonance, and output level. Get the SSM2044 datasheet.
   (If its FREQ input is a standard exponential converter of ~18 mV/octave the 108 mV GAIN step
   would be ~6 octaves — unverified, do not use without the datasheet.)
2. **When the firmware toggles GAIN1/GAIN2 during playback** (and their idle state) is not in
   the manual. Look in SP12A26/SP12B26 for writes to the -CSWPBL.D latch (bits D5 = GAIN1,
   D4 = GAIN2, D7 = metronome). Also unknown: which GAIN state applies during the RT5/RT6 trim.
3. **IC88 74S288 "D2LOG" PROM contents** (5-bit level -> 8-bit MDAC code) — not dumped.
4. **AD7541 / AD7524 internal Rfb** and the exact bipolar offset: depends on the part's Rfb and
   RT4 setting; I assumed RT4 nulls DACOUT at code 0x800 (from T3 + the "800" of T4). The sound
   data format (offset binary vs two's complement) is not stated on sheets 16-18; no inverter on
   SDB11 is drawn on sheet 18.
5. **RT3 test point** blank in the trim table (PDF 36, also blank in the OCR and the image).
6. **4051 (IC112) VDD (pin 16) and VSS (pin 8)** not drawn. If VDD = +5 V the switch only just
   passes the +5 V peak of LVLOUT; on-resistance (sets S/H acquisition with 4700 pF) unknown.
7. **S/H buffer designators**: "IC11?" digit hidden; IC111 / IC113 inferred, assignment of
   channels 0-3 vs 4-7 between them unknown. ch5/ch6 filter op-amp "IC12?" -> IC121 inferred;
   mix amp "IC12?" and ch2 transimpedance "IC12?" -> IC124 inferred.
8. **+SHSTB.D polarity**: drawn as active-low ENB bubble on a "+" net; S/H timing vs channel
   address (sheets 4, 7) not transcribed here.
9. **IC97 pin 14**: both R39/C86 node and a "+5V" flag drawn on the same node (R39 would be
   shorted as drawn).
10. **Kluge parts without designators**: sheet 20 3.3 k (x2) and 10 uF 16 V (x2) coupling caps;
    sheet 5 metronome 1 k and 100 k. Not in the parts list (parts list C144/C152 10 uF are on
    sheet 21). ECO for them not in the manual. D8/D9/D12 1N914 also absent from the parts list
    (it lists only D13 under main-board diodes).
11. **Pre-ECO-180 diode mod on R63/R65**: exact connection (series or shunt) not readable from the
    ECO drawing; only "diodes kluged onto" the resistors.
12. **Pot tapers**: "10K Log" for MIX, METRONOME, SAMPLE GAIN — taper curve not specified.
    Slider pots RT1-RT8 10K linear (ADC, not audio).
13. **74LS273 output levels** (metronome amplitude, GAIN-low clamp voltage V_OL + V_D) and the
    click pulse width are not given. If the GAIN pin's high level is below ~4.4 V, D9/D8 may
    clamp C111/C109 a little below the computed 4.99 V high value (an LS high output cannot sink
    much, so likely negligible — unverified).
14. **Net list vs drawings**: net list (PDF 51) says CNLSH0..7 all go to page 19 (0/1 actually go
    to 20; 6/7 are the jack-normal nets); CNLS1/2 listed to pages 8,17 (drawn on 18 too);
    GAIN1/2 listed to page 6 only (also used on 20). Drawings followed.
15. **Value legibility**: all resistor/capacitor values above were read at 600 dpi and match the
    parts list, except: C126-C129 / C138-C141 tolerance text ("0.01uF 10%") is overprinted;
    parts list gives no tolerance for them. R29 1.33K 1% (sheet 21) is not in the parts list.
16. **Level / output voltages**: the manual states no nominal output level for any jack.
