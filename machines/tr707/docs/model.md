# How the voicing board is modelled

`core/voices.cpp` runs the analog side at the slot rate (200 kHz, one step per 5 µs MAC slot);
`core/board.cpp` hands it each slot's DAC voice and data, the cymbal latches, the trigger, accent
and voice-select latches. Circuit references are to docs/circuit/. MAME's driver
(roland_tr707.cpp, BSD-3-Clause, AJR and m1macrophage) was the first model; where this one departs
from it, it says why.

The reference for every fit below is the real units' one-shots in `private/tr707/reference/`
(five packs, 15 sounds each; samplivor also has the accented set) and the CC0 Commons recording of
the raw cymbal ROMs against a unit's output. `tools/compare/hits.py` compares our one-shots
(`tr707hits`) with a pack: fall times to -10/-20/-30/-40 dB, spectral centroid, 1/3-octave bands.
The gain curves (output envelope over the raw ROM sample's envelope through the channel's
network) were measured with the same method.

## Envelopes and the accent CV (eg.md)

- ACCENT CV: V = 5·code/63 − Vbe at Q19's emitter (RA5 taken as a linear 6-bit DAC, as MAME).
  The firmware writes 0x14-0x23 for a normal step and 0x14-0x38 for an accented one, both by
  the ACCENT slider (its tables at FF1E, docs/firmware.md); a MIDI note writes velocity/2.
- The eight multiplexed EGs and both cymbal EGs charge through R79 from that CV, every triggered
  cap in parallel (MAME's way); the mux EGs discharge through their own R (exact exponentials).
- **Departure: the EG buffers' swing.** IC38/IC39 (TL064) run from +5 V / −10 V and reach about
  3.6 V: an EG above it reaches the DAC as 3.6 V. Accent codes above about 53 (MIDI velocities
  above 106, the ACCENT slider's top) give the same peak, and the decay starts flat until the cap
  falls under 3.6 V. MAME passes the full 4.4 V.

## The multiplexed DAC and sample-and-holds (dac.md)

- MAME's `mux_dac_v()` as the circuit gives it, including R156's EG-independent reference current
  (dac.md flag 1): with the EG under one Vbe the wave still leaves at about 18 % of full level.
  MAME's sound path drops this term; it stays here because the real units' gain curves need it:
  the toms' output over the raw ROM sample falls -6 dB at 120 ms and -11 dB at 300 ms
  (samplivor, normal hits) where a pure EG would be at -30 dB. The broken-print resistor that
  would cancel it (dac.md flag 2) is taken as TR-727 only.
- Ideal S/Hs (the hold caps settle well inside the slot).

## The hat (hihat.md)

- **Departure: two capacitors.** C70 charges from +5 V through Q20 and R128 while the HH trigger
  is low (Q20's base taken from the trigger, as MAME; hihat.md flag 1), shares through R127 into
  C71; C71 discharges through R126, Q32's base (R124) and, closed, R123 + D12 + Q31. MAME drops
  C71; with it the decay doubles, which the real units need (closed: -10 dB at 34 ms in all five
  packs; MAME's model gives 14 ms). The firmware's trigger pulse is 1.1-1.5 ms (measured), which
  sets C71's peak.
- **Departure: a transistor VCA.** Q32 is a conductance g = kQ·Ib from the tap of R125/R121 into
  IC42a's virtual ground, the base current solved through R124 against the junction (so the gain
  dies smoothly under ~0.6 V), and the divider loaded by g (it saturates at R120/R125). kQ = 1000
  per volt fits five units' closed and open hats to 0.8 and 0.5 dB rms with every printed value.

## The cymbals (cymbals.md)

- 6-bit DAC (linear), the HPF, then the same transistor VCA (Q14/Q15 at the R59/R63 tap, R62).
- The EG: the crash's C50 discharges only into Q14's base, the ride's C49 into Q15's base and R73;
  the ride charges through D17 (germanium, 0.25 V).
- **R58 = 470k, not the printed 47k** (cymbals.md flag 1): with kQ = 440 it fits the CC0
  recording's crash gain curve to 0.5 dB rms (47k decays 30 dB in 0.3 s).
- **The crash's Q14 at kQ = 880, the ride's Q15 at 440** (each its own 2SD1469, hFE 120-560):
  every recorded crash's decay (CC0, BOLT, Chalk Sonics, hyperreal, samplivor's two) fits 880
  better than 440 (improvements.md, Done 2026-12-13); the ride stays at 440, where samplivor's
  accented ride fits to 1.1 dB rms (1000: 1.9).
- **R73 = 1M, not the printed 2.2M**: the ride's gain curve in the CC0 recording and its fall
  times in four of five packs need the faster decay (2.2M: 8 dB rms off; 1M: 2.5 dB). A misprint
  or a different part on the units measured; waits on data (a schematic of a later board, or
  more recordings of the ride).

## The level stages (mix.md)

- **Departure: the diode branches.** Each input network is solved per slot (trapezoidal, two
  Newton steps): R1 with, on BD/SD/toms, Rd and two antiparallel 1N4148-like diodes across it,
  C1 to ground, C2 + R2 into the inverting stage. Small signals see R1 = 22k (a 720 Hz corner on
  the toms), large ones Rd ‖ R1 (4.1 kHz): the toms were +7-10 dB too bright above 2 kHz with the
  diodes always on (MAME's large-signal case); now +1-4 dB.
- The fader is the feedback resistor (50k B, linear), the output into 1k / 0.01 µF.
- **Departure: op-amp swing.** The level, VCA and master stages run from +5 V / −10 V; their
  outputs clip at +3.7 V / −8.7 V. A full fader on an accented bass or snare reaches it.
- Pan resistors into the two summing stages, VOLUME as their feedback, then the output network
  as MAME's rc_rr band-pass (R114, R112, C76), its capacitor C79 in series with C211 (nothing
  holds the node between them): one 3.6 Hz high-pass where MAME has 0.33 Hz.

## Known gaps (improvements.md has the plan)

- The packs were recorded from the mix out: rendered there (one more 1k / 0.01 µF on the output
  board), ours matches samplivor within 0-1 dB from 4 to 16 kHz on every mux voice; from the
  individual outs it is 2-3 dB brighter above 10 kHz, as the circuit says it should be.
- The VCA transistors are linear in the collector signal; the hat's and cymbals' signals at the
  tap reach ±50 mV, where a real one is a little asymmetric.
