# H3000 analog audio path

Sheets 13-16 (CONVRTSH, INPUTSH, OUTPUTSH, POWERSH) and the relay drive on sheet 4. Values are
the left channel's, with the right's designators in brackets. `core/unit.cpp` models every stage
here at 176.4 kHz (`../model.md`).

## Summary

| Stage | Parts | Gain or response | Tag |
|---|---|---|---|
| Balanced receiver | U1, U2A (TL072) [U8, U9B] | 0.893 with the +4 jumpers, 4.75 without, inverting | read, calc |
| Input level | U3 AD7524 + U2B [U10, U9A] | -D/256, 0 to -48 dB | read, ds |
| Pre-emphasis | U4A [U11B] | -0.8 at LF, shelf +12.4 dB from 2442 Hz to 10153 Hz | read, calc |
| Dry buffer | U4B [U11A] | +7.8, to the mix MDAC and the meter | read |
| Anti-alias filter | U5 Murata [U12], no part number | "9th order" | read, text |
| Summer | U6A [U13] | -3.3 from the filter, -0.22 from the feedback | read, calc |
| Sample/hold | U6B, Q1 2SK152, U7A, C19 1800 pF [U13B, Q2, U14A, C45] | -1 plus the offset | read, calc |
| A/D | U15 CX20018, both channels | 16 bits, 44.1 kHz | read |
| D/A | U25 PCM53 [U35] | 20 V p-p, data inverted | read, text |
| Deglitcher | U26 AD7512, U27B, C96 1200 pF [U36A, C125] | -1, pole 60.3 kHz, holds 4 µs at each clock | read, calc |
| Attenuator | U27A [U36B] | -0.47, 20 V p-p to 9.4 V p-p | read, calc |
| Output filter | U28 Murata AFL811WF [U34] | "9th order" | read, text |
| AC coupling | C102 10 µF, R95 10K [C132, R116] | high-pass 1.59 Hz | read, calc |
| sin x/x | U29A (TL074) [U38D] | +12.44 dB at DC, +4.71 dB more at 20 kHz | read, calc |
| Feedback MDAC | U31 AD7524 + U29C, C109 1000 pF [U39, U38B, C138] | -D/256, pole near 16 kHz | read, guess |
| Mix MDAC | U32 AD7528 + U29B [U41, U38C] | -(D_dry dry + D_wet wet)/256 | read, ds |
| De-emphasis | R101, R102, C113, R108 [R122, R123, C142, R129] | 0.524 at LF, shelf -12.7 dB from 2334 Hz to 10073 Hz | read, calc |
| Drivers | U33 NE5532 [U42] | +2.613 hot, -2.727 cold, 82 Ω each, no coupling caps | read, calc |
| Bypass | K1 4PDT, Q20 | at rest: input XLR to output XLR | read, manual |
| Meter | U29D, D25, R88, C100 [U38A, D26, R130, C139] | peak of 10/28 of the dry mix, 10 µs attack | read, calc |

## Input

**XLR and receiver.** Pin 3 is +IN, pin 2 -IN, pin 1 ground. Each leg has R1 1M to ground, C1
10 µF in series, R2 10K into R3 100K and C2 10 pF to ground, then a TL072 follower (U1A, U1B). The
taps to the relay are taken before the capacitors. U2A is a difference amp: R4 10K in, R5 47.5K
with C5 22 pF in feedback, and R6 11K through Jmp1 across R5 (the + side the same with R11, R12,
R13 and Jmp2). So the gain is (47.5K ∥ 11K) / 10K = 0.893 with the jumpers fitted (+4 dBm, the
factory's) and 4.75 without (-10 dBm), 14.5 dB apart. The output is inverted against pin 3.
Input high-pass 0.145 Hz (10 µF into 110K), about 99K a leg [read, calc].

**Level MDAC.** U3 AD7524 with the receiver on Vref, OUT1 into U2B's inverting input, the chip's
own Rfb as U2B's feedback, C10 33 pF across. V = -Vref D/256, linear in code, so D = 255 is
-0.034 dB and D = 1 is -48.2 dB [read, ds].

**Pre-emphasis.** U4A: R14 15K in parallel with R15 4.75K plus C12 3.3 nF in the input arm, R16
12K with C13 100 pF in feedback.

H(s) = -(R16 / R14) (1 + s (R14 + R15) C12) / ((1 + s R15 C12)(1 + s R16 C13))

That is -0.8 (-1.94 dB) at LF and -3.326 (+10.44 dB) at HF, a zero at 2442 Hz, a pole at
10153 Hz and C13's pole at 132.6 kHz. The drawing's "theoretical" values (R15 4.822K, R14 15.9K)
centre the shelf on 10 kHz. The right channel has an optional R60 "L-R LEVEL MATCH" across R46,
with no value printed [read, calc].

**Dry buffer.** U4B, non-inverting, R10 1K to ground and R80 6.8K feedback: +7.8. Its output is
"L MIX OUT (ALSO VU)" to the mix MDAC and the meter [read].

**Anti-alias filter.** U5, a 7-pin Murata module marked only "LPF". Pin 2 in, 6 out, 7 +15 V,
4 -15 V. The text: "the 9th order Murata anti-aliasing filters need a low impedance source (and
a high impedance load)" [read, text].

**Summer.** U6A: the filter through R17 10K and the analog feedback through R66 150K into R18
33K, so V = -3.3 V(filter) - 0.22 V(feedback) [read, calc]. On the tech-ref scan this part of the
sheet is missing, so we read it from the service manual's copy.

## A/D sample/hold

U6B follows node C, then R24 680 Ω, the 2SK152 (gate from the CX20018's SH1), and U7A as an
integrator with C19 1800 pF polystyrene and the CX20018's Iout1 into the same node. R25 10K from
the output back to node C closes the loop. In track the loop holds node C at virtual ground:

V(SH) = -V(sum) - 0.2674 V(B)

where B is the gross offset node: a 1N757 zener and the R22 20K DC BIAS ADJUST trim, plus the
auto-offset integrator U16A through R67 33K [read, calc]. The fine stage U7B amplifies about
16.7 into VL1, with CR3 clipping the low side and R28 the DISTORTION ADJUST trim.

The integration reference is a 1N753 zener (6.2 V) through R71 39K into Iset, shared by both
channels. With the data book's full scale, Iset To (2^16 - 1) / (32 C_SH), and To = 1 / 36.69 MHz,
that gives 4.93 V p-p at the integrator, taking the Iset pin at ground [ds, calc].

**Auto-offset.** U178 (74LS85) compares the code's low 4 bits with jumper links, drawn as B = 11,
and U179/U218 make the OFFSET bit: 1 when the code's top bit is 0 (zero or positive), or when
it is all ones above bit 4 and the low bits are 11 or more. U58 latches it per channel and U16 integrates it (1M, 4.7M,
2.2 µF, τ 2.2 s). If the codes are two's complement it parks the idle code between -6 and -5 LSB,
the text's "quiet spot" [read, guess]. The text: "The ratio of resistors keeps the auto-offset
from affecting high level signals."

## Output

**D/A.** U25, a PCM53 (the suffix reads "PCM53B" but could be an 8), pin 17 out to TP1. U204
inverts the MSB going into both first-rank latches. The text: "The MSB must be inverted to get
2's compliment numbers. This inverts the digital data in the process. Phase is reinverted by the
following circuitry." "The DAC outputs a 20V p-p stepped analog signal." [read, text]

**Deglitcher.** The DAC through R90 2.2K to the AD7512's common pin, which switches between U27B's
inverting input and ground. R91 2.2K and C96 1200 pF are U27B's feedback, C95 100 pF and R92 1K
"alleviate charge ejection". In track the stage is -1 with a pole at 60.3 kHz (-0.45 dB at
20 kHz). In hold the switch grounds the DAC's glitch and C96 keeps the output. The 74HC123's
second half holds it for 4 µs (8.8K, 1 nF) from each output clock edge, and its first half
clocks the DAC's second latch 0.5 µs (10K, 100 pF) after the edge [read, calc].

**Attenuator.** U27A, R93 10K and R94 4.7K: -0.47, so 20 V p-p becomes 9.4 V p-p into the output
filter. The text says 9 V p-p [read, text].

**Output filter.** U28, Murata AFL811WF, the same pinout as U5, its Vee on "-V" [read].

**sin x/x.** C102 10 µF into R95 10K (1.59 Hz), then U29A non-inverting with R97 4.3K to ground,
R96 13.7K feedback, and a T across R96 of C104 1 nF, R98 2.2K to ground and C105 1 nF.

H(s) = [s²C² + sC(2G96 + 2G97 + G98) + G98(G96 + G97)] / [s²C² + 2sC G96 + G96 G98]

That gives 4.186 (+12.44 dB) at DC and 1 at HF, poles at 28.99 kHz with Q 1.25, and relative to
DC +1.40 dB at 10 kHz, +4.71 dB at 20 kHz and +5.93 dB at 25 kHz. A zero-order hold at 44.1 kHz
droops 0.75 dB at 10 kHz and 3.17 dB at 20 kHz, so this boosts more than plain sin x/x, maybe
for the filter's droop too. It doesn't change with the output rate (22-88 kHz) [read, calc].

**Feedback MDAC.** U31 AD7524, Vref from the wet signal (U29A), into U29C with C109 1000 pF
across its Rfb. The output goes back to the summer through R66 150K. With Rfb about 10K (the
AD7524's typical, not printed) C109 makes a pole near 16 kHz in the analog feedback [read,
guess]. The text: "One MDAC (U31) sends this preemphasized, processed signal back to the A/D for
'feedback' control."

**Mix MDAC.** U32 AD7528: VREFA from the dry buffer, VREFB from the wet signal, both outputs into
U29B with RFB as its feedback (RFA open) and C112 33 pF. So V = -(D_A V_dry + D_B V_wet) / 256.
On the right, U41 has them the other way: VREFA wet, VREFB dry, RFA used. BA4, latched in U63,
picks the half [read, ds].

**De-emphasis.** U29B's output through R101 10K to a node with R102 1.58K plus C113 10 nF to
ground, into U33A's + input and through R108 11K into U33B's virtual ground, so R108 is part of
it. Rth = R101 ∥ R108 = 5.238K.

V(DE) / V(mix) = (R108 / (R101 + R108)) (1 + s R102 C113) / (1 + s (Rth + R102) C113)

That is 0.5238 at LF, a pole at 2334 Hz and a zero at 10073 Hz, a -12.70 dB shelf, which undoes
the pre-emphasis to within about 0.3 dB [read, calc].

**Drivers.** U33A non-inverting, R104 6.2K to ground and R103 10K with C114 33 pF in feedback:
+2.613, pole 482 kHz. U33B inverting from the de-emphasis node through R108 11K, R107 30K with
C115 33 pF: -2.727, pole 161 kHz. Each through 82 Ω to the relay, with optional 10K loads. From
the mix to the balanced output at LF that's 2.797 (+8.93 dB). No output coupling capacitors
[read, calc].

## Bypass relay

K1, 4PDT. In the drawn position each output XLR pin connects to the matching input XLR pin (pin 3
to +IN, pin 2 to -IN, on both channels), and the other throws are the drivers.
Output XLR pin 1 goes to chassis ground. Q20 (2N2219) drives the coil from "+10V UNREG" through
R160 33 Ω, with D20 across it, and its collector also drives the LINE lamp. Its base comes from
RELAY DRIVE, U62 Q1, which RESET clears [read]. The manual says the unit is bypassed with the
power off, so the drawn position is the rest position [manual]. There is no mute circuit beyond
the relay and MDAC codes of 0.

## Meter

R99 18K over R100 10K from the dry buffer into U29D, a precision half-wave peak detector with D25
1N914 in its loop, then R88 100 Ω into C100 0.1 µF, to the front panel's J12. So the meter sees
2.79 × the pre-emphasized input, with a 10 µs attack. The release depends on the front panel's
load, which isn't on these sheets. The text: "This prevents the user from clipping emphasized
high frequencies." On the front panel two LM3915s in bar mode, full scale 3.125 V, 3 dB a LED
(`digital.md`) [read, calc].

## Supplies

T1 has a 30 VAC and a 14 VAC centre-tapped secondary. The 30 V one makes ±18 V unregulated, then
LM7815 and LM7915 for ±15 V, 78M05 and 79L05 for ±5 V analog (the MDACs and the CX20018), and a
79M05 for the CX20018's -5 V ECL rail. The 14 V one makes +7 V for an LT1084 at +5 V, 5.2 A for
the logic. Every op-amp runs on ±15 V. The PCM53 and the output Murata use "+V" and "-V", which
these sheets don't define (±15 V is the likely reading) [read, guess].

## Level budget

The text gives 9 V p-p full scale out of the pre-emphasis, 20 V p-p from the DAC attenuated to
9 V p-p, and for the distortion test: "Use a 1 kHz sine wave of approximately 4 dBm ... Set all
input and output levels to 0 dB ... The H3000 should have an output of approximately +20 dBm."
With the read gains:

- **Unity-gain Muratas don't fit.** U29A would need 39 V p-p at full scale and U6A 30 V p-p, so
  the modules must lose level. Each one is followed by a gain stage (3.3 in, 4.19 out), which
  looks like level restored after a lossy LC filter.
- **The dry path's 7.8 clips first.** U4B clips once the pre-emphasis passes about 3.4 V p-p.
  Dry XLR to XLR at full code is 15.4 (+23.8 dB), so the OS must run small dry codes.
- **What the model takes.** 6 dB loss in, and an output loss fitted so +4 dBm in comes out at
  +20 dBm with the levels at 0 dB on a unity program. That makes the reinitialized levels (-8 dB
  in and out) unity (`../research.md`, "Murata filter modules").

Polarity: the dry path is non-inverting from XLR to XLR, as the text says. From the DAC's volts
to the output it inverts, which the inverted MSB turns back. The analog feedback's sign against
the input depends on the Muratas' polarity, which is unknown.

## Left and right

The right channel is the mirror of the left apart from the mix MDAC's swapped halves, the
optional R60, a few bypass capacitors, and which op-amp sections are used. The text: "Channel B is
identical in operation ... usually the mirror image."

## Open items

- The input Murata's part number, and both modules' gain, response and polarity.
- The AD7524/AD7528 ladder and Rfb values, which set the 33 pF and 1000 pF poles.
- The CX20018's full scale, Iset pin voltage and output coding (the text's "maximum count of
  32,148" is as printed in both OCRs).
- R150/R152 read 8.8K, though the second digit could be a slashed 0. The "4us" note fits 8.8K.
- Where "+10V UNREG" for the relay is made.
- The auto-offset links drawn as B = 11 aren't stated to be the factory setting.
- The technical reference's designators (U47B, C27, CR9) are older than rev M's.
