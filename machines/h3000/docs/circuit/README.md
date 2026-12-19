# H3000 circuit

What we read off the H3000's main board schematics, drawing 132072 rev M (all sheets 07/25/89),
and what the emulation takes from it.

- **`analog.md`** - the audio path per channel: the balanced receiver, the input level MDAC,
  pre-emphasis, the anti-alias filter and the A/D's sample/hold, the D/A, deglitcher and output
  filter, sin x/x, the feedback and mix MDACs, de-emphasis, the drivers, the bypass relay, the
  INPUT LEVELS meter and the supplies.
- **`digital.md`** - the clocks and the sample period, the brain's decode, the PELs and their boot
  PROMs, the global bus, the converters' logic, the front panel, MIDI and the fader latches.

## The sheets

The technical reference has each sheet on two pages, `p-(45 + 2n)` and the page after it. Where
its scan lost a strip between the two halves we read the service manual's one-page copy of the
sheet (`sources.md`).

| Sheet | Name | Has |
|---|---|---|
| 2 | CLOCKSH | the crystal's dividers, CLK1-CLK10, CLK1S, the pulse PAL U103 |
| 3 | BRAINSH | the 68A09, its EPROM, SRAM, decode PAL U56, NMI |
| 4 | PERIFSH | I/O decoders U60/U61, the bit latch U62, the fader latches, MIDI, the relay drive |
| 5 | FRONTSH | the front panel: keys, knob, LCD, contrast, meters, LINE |
| 6-8 | PEL1SH-PEL3SH | the three TMS32010s, their RAM and boot PROMs |
| 9 | GLOBALSH | the global bus |
| 10 | INTSH | the status word, the host registers, PEL reset, BIO, FIRQ |
| 11 | MEMORYSH | the delay DRAM, its address counter and refresh |
| 12 | FSYNSH | the two frequency synthesizers |
| 13 | CONVRTSH | the A/D's shift register and offset logic, the DAC latches, the DAC clock select |
| 14 | INPUTSH | the inputs to the A/D |
| 15 | OUTPUTSH | the D/As to the outputs |
| 16 | POWERSH | supplies and reset |

## Tags

- **[read]** - printed on the schematic.
- **[text]** - from the technical reference or service manual prose.
- **[ds]** - a data-sheet fact, not on the schematic.
- **[calc]** - worked out from read values.
- **[guess]** - inferred, with the reason.

The schematic's font draws zero as a slashed Ø and "A" with a flat top ("AD7524" looks like
"RD7524"). We write them normally.
