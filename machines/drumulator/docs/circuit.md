# E-mu Drumulator: the circuit, part by part

From the service manual's schematics (Revision 2, April 1983, `private/docs/sm_hi/` at 300 dpi). Page
numbers are the schematic's own.

## Clocks (p.2)

Y1 5 MHz with two 74LS14 (8H) gates; 74LS161 9E counts it, loaded to divide by 6: Q0 is PHI
(2.5 MHz), CLK is 833.33 kHz. 7E (74LS74) makes SHSTB, the sample/hold strobe.

## The slider (p.1)

RT5 (100k slider, its wiper to the +5 V end) with SEL. VAL. RES. across it, in series with R86 2.0k,
times C77 6800 pF 10 % on 74LS221 15E. CSWPOT fires it; its Q and -CLK into 13F (74LS00) clock CTC
CLK/TRG2. Pulse: 0.7 R C. The select-on-test resistor's value isn't printed; the model takes 165k,
which puts the top of the travel at 255 CLK pulses (just under the 8-bit count's wrap) and 240 BPM,
the firmware's top tempo; the bottom (R86 alone) gives 8 pulses and 40 BPM.

## The metronome (p.2)

15E's other half, R85 100k, C76 0.02 uF: 1.4 ms (SM p.11: "a 2 msec pulse"). +CLICK.V: TTL high
(the model: 3.4 V). CLICK OUT through R2 1k; into the mix through CLICK VOL RT1 (10k log) and R3 10k.

## DAC, level (p.7)

- 3D Am6072: SD0-SD6 on B7..B1 (SD6 the chord's MSB), SD7 on SB (1 = positive). VR+ from +15 V
  through R79 15k with R78 10k, R80 27k; outputs D+/D- into 2D LF356, R76 2.49k 1 % (|| C63 22 pF),
  R77 2.49k 1 %. The SM gives the result as +-5 V.
- 10H/11H 74LS670: written by CSWAD with D4-D7 (D7 to the PROM's A3), address D1-D2, D3 picking
  the chip (8E, 13F, 6D); read by CNLS0-1, CNLS2 picking the chip.
- 9H 74S288 "programmed as log": A0-A3 the level, A4 grounded; D0-D7 into 5D AD7523 (D7 the MSB).
  5D's VREF is 2D's output; 6C LF356 with the AD7523's own feedback resistor: MUXIN = -VREF x code /
  256.

## Sample/holds (p.11)

7C DMX-88, E = SHSTB, A0-A2 = CNLS0-2; each output into 2000 pF polystyrene (C29-C36), buffered by a
TL084 follower (9C, 10C): CNL0-CNL7.

## Fixed filters (p.12)

An RC into two unity-gain Sallen-Key stages (TL084s 13B, 15C); the first stage's feedback capacitor
from its middle node to its output, the second capacitor to ground. Output to the mix (CNLxOUT) and
through 1k to the RCA jack.

| Channel | RC | First stage (R, R, C fb, C gnd) | Second stage |
|---|---|---|---|
| CNL2 clave/cowbell | R47 15k, C37 4700 pF | R51 16k, R55 16k, C41 0.01 uF, C45 330 pF | R59 20k, R63 20k, C49 0.01 uF, C53 82 pF |
| CNL3 claps | R49 10k, C39 4700 pF | R53 11k, R57 11k, C43 0.01 uF, C47 330 pF | R61 13k, R65 13k, C51 0.01 uF, C55 82 pF |
| CNL6 snare/rim | R48 9.1k, C38 4700 pF | R52 10k, R56 10k, C42 0.01 uF, C46 330 pF | R60 13k, R64 13k, C50 0.01 uF, C54 82 pF |
| CNL7 bass | R50 22k, C40 4700 pF | R54 24k, R58 24k, C44 0.01 uF, C48 330 pF | R62 3.0k, R66 3.0k, C52 0.1 uF, C56 820 pF |

CNL4 (ride) and CNL5 (hi-hats) go straight to the mix and through 1k (R24, R27) to their jacks.
ECO 044 (4/26/83, SM p.58-59) changed the bass filter (82 pF to 820 pF at C56); the Revision 2 page
has the new value.

## Tom filters (p.13)

| Part | Low tom (16A) | Mid/hi toms (14A) |
|---|---|---|
| Input | R43 33k from CNL0, R42 200 to ground; -SIG R41 200 | R40 33k, R39 200; R38 200 |
| Capacitors | C16, C18, C19 0.01 uF; C17 820 pF (C4) | C11, C13, C14 0.01 uF; C12 820 pF |
| Q control | R33 4.7k to the LT OSC test point (open) | R21 4.7k to MT OSC |
| Pin 13 | R28 390 to ground, R29 15k from the node, R31 39k to -15 V, R32 330k from RT4 (10k, +-15 V) | R23 390, R18 15k, R17 39k, R22 330k from RT3 |
| Node | C9 10 uF; R30 30k from +15 V; R25 100 and D9 1N914 to FILT0 (pulled up by R26 4.7k) | C7, R19 30k, R14 100, D8, R15 4.7k, FILT1 |
| Output | 12A I/V, R37 15k || C5 470 pF; R16 1k to LO TOM | 12A, R35 15k || C3 470 pF; R20 1k to MID/HI TOM |

ECO 042 (4/6/83, SM p.54-55) changed the Q network (R33 10k to 4.7k); the page has the new value.
At rest pin 13 sits near -20 mV; FILT low takes the node from 4.99 V to about 0.8 V, 104 mV less at
pin 13: at the SSM2044's 60 mV a decade, the cutoff rises 1.7 decades, then falls back with the
node's 0.1 s time constant (30k || 15k into 10 uF).

## Mixer (p.13)

12B, eight 10k into 12A's inverting input; RT2 10k log (MIX VOL) || C2 680 pF from output to
input; R13 1k to MIX OUT. Supplies +-15 V: TL084 outputs swing to about +-13.5 V.

## Sync in (p.13)

CN8 through C1 0.1 uF, R12 22k, R104 100k, R11 22k into 12A with hysteresis (R36 10M, C4 10 pF),
R34 10k to SYNCI (CTC CLK/TRG1, clamped by D48/D49).

## Drawing errors and questions

None found against the theory of operation. Not on the pages: the select-on-test resistor's value,
the two PROMs' contents (8D microcode, 9H log).
