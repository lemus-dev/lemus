# TR-606 bass drum, BD: circuit transcription

Netlist: `core/netlists/bd.cir`. Board: main board OP3126-050 (the voice board), service notes
p.5, rows A-D, columns 2-17. Target revision: S/N 161000 on (no engineering change touches the
BD; p.8 ENGINEERING CHANGES).

## Sources and conventions

| Key | Source |
|---|---|
| SN | Roland TR-606 Service Notes, Jan. 6 1982: 300 dpi page renders `private/tr606/docs/schematic/sn-p-{3,4,5,8}.png`, 600/1200 dpi renders from `private/tr606/docs/tr606-service-notes.pdf` |
| SN2 | The second, independent scan of the same drawing: `private/tr606/docs/tr606-roland-archive-item.pdf` page 7 (the same image as synthfool's `roland.TR-606.schem-6.gif`) |
| crop | `private/tr606/docs/schematic/crops/`: `bd.png` (p.5 +350+220), `trigout.png` (p.5 +3200+300), `power-noise-mix.png` (p.5 +2150+250), `p4-trig-accent.png` (p.4 +3150+1500) |

- Grid: "C-6" is p.5 row C, column 6 (the page's own letters down, numbers across), unless another
  page is named.
- Every value below was read in both SN and SN2; they agree everywhere in this block. None is
  uncertain.
- Capacitors: "x/y" is µF/volts; a bare decimal is µF. Electrolytics are plain C in the netlist,
  with the polarity the drawing gives noted.
- VR3 50kB: B = linear. The parts list (SN p.8, POTENTIOMETER) gives K161B0023-50KB for "BD, SD,
  L/HT, CY, O/C HI HAT level".
- Transistors and diodes: 2SC945(P), 2SA733(P) (SN p.5 N-36 note); op-amps JRC2904 (same note).
  IC5 is a 2904 with pin 8 on +15G and pin 4 at ground.
- Netlist node names are given in brackets, e.g. [n].

## Signals in and out

- **data** (p.5 D-2, the "BD" input arrow): the BD instrument line from the CPU board, CMOS high
  at about +B (6 V) while the step has a BD.
- **trig** (p.5 N-2, the "TRIG" arrow): the common TRIG line. It runs right and then up the
  vertical at x ~ 720 px (p.5 column 5, rows B-P) that feeds every voice's gate. On p.4 it is
  Q11's emitter (p.4 T-35, R44 4.7k to ground, collector on +15H through R53 100 / C14 47/16):
  0 V idle; during the CPU's PI2 pulse (about 1.15 ms) D6 (p.4 P-28) lifts Q11's base to about
  PI2 − 0.6 V, so TRIG ≈ 6 − 0.6 − 0.65 ≈ **4.7 V**. With the AC data line also high, the diode
  AND D7/D12/R41 turns Q10 on, Q10 turns Q9 on, and Q9's collector through VR2 (AC LEVEL 10kB,
  wired as a rheostat) and R43 4.7k lifts the base further: up to about 14.9 V at VR2 = 0 Ω, so
  TRIG ≈ **14.2 V** at AC LEVEL max (≈ 6.6 V at mid; at the other end, 10k, Q9's share 4.8 V is
  below D6's and the accent adds nothing). COMPUTED from p.4 values. **The accent reaches the BD
  only as the height of TRIG**: no accent line enters the BD.
- **out**: VR3's wiper, with R57 47k from the wiper to the mix bus. The bus is the vertical at
  x ~ 2200 px (p.5 column 17, rows B-H) shared with SD's R102; it reaches IC14A pin 2 through C56
  2.2/50 (p.5 G-24), so it is a virtual ground at audio but not at DC. Following the board
  interface, the netlist ends R57 at ground and the mix netlist repeats R57 into the bus.

## Part by part

### Trigger gate (p.5 B-D 4-7; crop bd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| R69 | 22k | data – Q14 base [q14b] | C-5 | |
| R68 | 10k | [q14b] – ground | D-5 | |
| Q14 | 2SC945 | C [q14c], B [q14b], E ground | C-6 | NPN (emitter arrow out) |
| R67 | 10k | Q15 base [q15b] – [q14c] | C-6 | |
| R62 | 4.7k | trig – [q15b] | B-6 | Q15's base to its emitter |
| Q15 | 2SA733 | C [t], B [q15b], E trig | B-7 | PNP (emitter arrow in); emitter on the TRIG vertical via the row-B wire |

With data high (6 V), Q14's base gets (6 − 0.65)/22k − 0.65/10k ≈ 0.18 mA and Q14 saturates.
Q15's base is then pulled through R67, and when TRIG rises Q15 saturates (base drive
(TRIG − 0.75)/10k against a collector load of R63 + R64 = 11k), so [t] ≈ TRIG − V_CE(sat). With
data low, R62 holds Q15's base at its emitter and TRIG does nothing; with data high and TRIG low
(the firmware's RAM-read bursts on the PF lines), Q15's emitter is at 0 V and nothing happens
either. SIM: both cases move out by under 5 µV.

### Pulse into the resonators (p.5 B-D 7-9; crop bd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| R63 | 10k | [t] – [a] | C-7 | |
| R64 | 1k | [a] – ground | D-7 | R63/R64 = 1/11 |
| C25 | 0.47/50 | [a] – [n] | D-8 | + at [n] (8.9 V side) |
| R65 | 47k | [n] – ground | D-9 | |
| R51 | 22k | [n] – [c18] | C-8 | |
| R52 | 10k | +15G – [c18] | B-8 | |
| C18 | 47/16 | [c18] – ground | C-8 | + at [c18] |

[n] is both op-amps' + input (IC5A pin 3, IC5B pin 5): the wire along row C from C25/R65/R51 to
pin 3 and on to pin 5.

COMPUTED:
- Bias: [n] = 15 × 47/(10 + 22 + 47) = **8.924 V**; [c18] = 15 × 69/79 = 13.10 V.
- The trig pulse at [a] is (TRIG − V_CE(sat))/11. Into [n] the source is R63 ∥ R64 = 909 Ω and
  the load R65 ∥ R51 = 14.99 kΩ (C18 is an AC ground), so [n] steps by 0.943 × [a]: **0.40 V**
  at TRIG 4.7 V, **1.2 V** at 14.2 V. The coupling time constant, 0.47 µF × 15.9 kΩ = 7.5 ms, is
  long against the 1.15 ms pulse, so [n] sees a near-rectangular pulse with a small undershoot
  after it.

### IC5A, the 60 Hz resonator (p.5 A-C 9-11; crop bd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| IC5A | JRC2904 | + [n] (pin 3), − [v1] (pin 2), out [o1] (pin 1) | C-10 | |
| C20 | 0.056 | [v1] – [m1] | B-9 | |
| C19 | 0.056 | [m1] – [o1] | B-10 | |
| R58 | 3.3k | [m1] – ground | B-10 | centre leg |
| R59 | 680k | [v1] – [o1] | B-10 | bridge |

### IC5B, the 129 Hz resonator (p.5 A-C 12-14; crop bd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| IC5B | JRC2904 | + [n] (pin 5), − [v2] (pin 6), out [o2] (pin 7) | C-13 | pin 8 to +15G drawn here |
| C24 | 0.015 | [v2] – [m2] | B-12 | |
| C23 | 0.015 | [m2] – [o2] | B-13 | |
| R66 | 12k | [m2] – ground | B-13 | centre leg |
| R61 | 560k | [v2] – [o2] | B-13 | bridge |

Both are the bridged T driven at the + input (the 808 BD's arrangement): with no current into the
− input, [v] = T(s)·[o], where T is the bridged-T notch, so [o] = [n]/T(s) peaks at the notch
frequency. For equal C, R_f the bridge and R_s the centre leg (COMPUTED):

- T(s) = (s²C² + 2sC/R_f + 1/(R_f R_s)) / (s²C² + sC(2/R_f + 1/R_s) + 1/(R_f R_s));
- poles of [o]/[n]: f0 = 1/(2πC√(R_f R_s)), decay rate σ = 1/(R_f C), Q = ½√(R_f/R_s);
- gain at f0 = (2R_s + R_f)/(2R_s).

| | f0 | Q | τ = R_f C | −20 dB (τ ln 10) | gain at f0 |
|---|---|---|---|---|---|
| IC5A (680k, 3.3k, 0.056 µF) | **60.0 Hz** | 7.18 | **38.1 ms** | 87.7 ms | 104 (40.3 dB) |
| IC5B (560k, 12k, 0.015 µF) | **129.4 Hz** | 3.42 | **8.4 ms** | 19.3 ms | 24.3 (27.7 dB) |

DC: the bridges carry no current, so both outputs sit at [n] = 8.92 V.

### Sum and LEVEL (p.5 A-C 11-17; crop bd.png)

| Part | Value | Nodes | Grid | Note |
|---|---|---|---|---|
| R56 | 10k | [o1] – [s1] | C-11 | [s1] runs up and along row A/B to C16 |
| C16 | 1/50 | [s1] – [lv] | B-15 | + at [s1] |
| R60 | 18k | [o2] – [s2] | C-14 | |
| C22 | 1/50 | [s2] – [lv] | C-15 | + at [s2] |
| C21 | 0.01 | [lv] – ground | B-16 | |
| VR3 | 50kB | top [lv], wiper [out], bottom ground | C-16 | BD LEVEL |
| R57 | 47k | [out] – mix bus (netlist: ground) | C-17 | |

COMPUTED: IC5A's share against IC5B's is 18k/10k = 1.8 (by the resistors alone). C21 with the
source R56 ∥ R60 = 6.43 kΩ is a pole near 2.5 kHz (slightly higher with VR3 and R57 across it):
it rounds the trigger click. C16/C22 into VR3 put the high-pass near 3 Hz. At level 0.8 the
wiper sees 10k above it and 40k ∥ 47k below.

## Not part of the BD: Q20

The research digest (§6) and the brief list Q20 (R122 6.8k, R94 47k, R92 33k, R93 10k, p.5 B-C
2-4) as the BD's accent. It is not. Traced in SN and SN2:

- Q20 (NPN, emitter to ground) takes its base from the TRIG vertical through R92 33k, with R93
  10k to ground.
- Its collector is the junction of R94 47k (to ground) and R122 6.8k.
- R122's other end is the long wire along row A (no junction dot from column 2 to column 31). At
  column 31 it turns down to IC11 (AN6912) pins 7 and 5, the reference inputs of the two TRIG OUT
  comparators, where R123 47k pulls it up to +15C (crop trigout.png; p.5 B-C 31-33).

So Q20 is the TRIG OUT gate: its reference is 15 × 53.8/100.8 = 8.0 V between triggers and
15 × 6.8/53.8 = 1.9 V while TRIG is high (COMPUTED), so the LT/HT lines fire the trigger outputs
only during TRIG. It belongs to the trigger-out block, and the BD netlist leaves it out. It also
loads the TRIG line by about 0.1-0.3 mA, which the ideal trig source ignores.

## Drawing notes and discrepancies

- The block diagram (SN p.3, the BD box) labels the two oscillators "IC 15 A" and "IC 15 B". The
  schematic's are IC5A and IC5B; IC15 is the metal-source band-pass pair (p.5 Q-T 29-31).
- The research digest (§6) puts the bias "from +15G through R52 10k, R51 22k, R65 47k, C18 47
  µF". That matches the drawing. Its accent claim for Q20 does not (above).
- No crossing in this block is ambiguous. The wire from IC5A's R56 to C16 and the R122 wire run
  parallel along rows A and B without meeting.

## Netlist notes

- Rail +15G is an ideal 15 V source [b15g]. On the board it is +15V through R55 100 Ω with C17
  47/16 (the decoupling ladder, p.5 J-O 30-31). The BD draws about 0.2 mA from the bias chain
  plus IC5's supply current, so the sag is a few millivolts.
- IC5 is `opamp {gbw29} 1e5 {sat29} {sr29}`. Its outputs sit at 8.9 V. An unaccented hit swings
  them from about 7.0 to 11.4 V. A full accent (TRIG 14 V) drives both into the top, where the
  model's soft clip begins at 12 V and the 2904 itself stops near 13.5 V (V+ − 1.5 V): **IC5A and
  IC5B clip at the top on strong accents.** Their lowest point stays near 4.7 V, so the
  single-supply bottom (0 V) is never reached.
- The solver and ngspice both put the op-amp outputs at 8.930 V rather than 8.924 V. That is the
  1 GΩ leak each puts on every node, in series with R59 and R61 (a 0.07 % error). It is not in the
  circuit.

## Checks (SIM)

Run: `tr606circuitrun models.cir,bd.cir --rate 96000 --seconds 0.5 --edge-substeps 8 --edge-be 8`
with data = 6 V from 9 ms, trig 0 → V at 10 ms for 1.146 ms (110 samples), level 0.8.

DC operating point: [n] 8.924 V, [c18] 13.10 V, IC5A/IC5B outputs 8.930/8.929 V. Q14 and Q15 are
off; [t], [a] and out are 0.

| trig | out peak | out body | IC5A | IC5B |
|---|---|---|---|---|
| 4.7 V | +1.29 V (the click at the end of the pulse); first body swing ≈ 0.6 V | 60.4 Hz, τ 38.0 ms, −20 dB in 87.5 ms by its own envelope (62 ms counted from the click) | 59.7 Hz, +2.51/−1.89 V, τ 38.1 ms | 128.0 Hz, +2.11/−1.67 V, τ 8.4 ms |
| 14 V | +2.56 V | 60.5 Hz, τ 37.9 ms | +4.57/−4.21 V: clips at 13.5 V | +4.57/−4.26 V: clips |

Against ngspice (`tools/spice/compare_circuit.py`, same arguments):

| trig | out max / rms | res1 (IC5A) max / rms | res2 (IC5B) max / rms |
|---|---|---|---|
| 4.7 V | 0.58 mV (0.03 %) / 14 µV | 0.37 mV (0.008 %) / 27 µV | 0.32 mV (0.009 %) / 23 µV |
| 14 V | 3.7 mV (0.09 %) / 0.11 mV | 15 mV (0.17 %) / 0.26 mV | 18 mV (0.21 %) / 0.22 mV |

Without the edge substeps the 4.7 V case differs by 1.1 % at out (the trig edges).
