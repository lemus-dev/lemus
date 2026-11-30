# E-mu Drumulator: the model

How `core/` runs the unit, and the choices where the sources stop.

## Time

One step is a controller slot: 6 us (5 states of the 833.33 kHz CLK), 166,666.67 Hz. In each, the
Z-80 runs 15 T-states (instruction by instruction, the CTC brought up to the bus cycle of each I/O
access), then the controller serves that slot's channel, then the analog board steps. Each channel's
sample/hold therefore changes on its own instant, 6 us after the one before it, as the SM's timing
diagram has it. `core/resampler.h` takes the analog board's outputs to the host's rate (a Kaiser
windowed sinc, passband to 20 kHz, whatever folds landing above 20 kHz).

## The controller (core/board.cpp, controllerSlot)

The SM's microcode order: the channel's size counts up toward zero and its location steps on (the
memory address register takes the incremented value, which is why every table entry is a sound's
first address - 1), the ROM byte at the location goes through the DAC and the level, the hold takes
it; then a word the CPU wrote (the request latch set by its high byte) goes to the register 13H
names. A finished sound holds its last address.

The firmware restarts a sound by writing its size 0xFFFF (one more step), then the location, then
the size, 22 us apart. A channel steps once in 48 us, so the location can land before the stop's
last step: the sound then starts a sample late and ends a sample past its end, and the channel holds
whatever byte follows it, about -90 dBFS of DC for the bass. The SM's order gives this race; the
model keeps it.

## DAC and level

The Am6072's mu-255 table (half-steps, 0..8031, sign bit positive), times the log PROM's code / 256
(the PROM: 2 dB a step, chosen), times 5 V: the hold voltage (inverted by 6C).

## The analog board (core/analog.cpp)

- **Fixed filters:** each a five-state network (C37, C41, C45, C49, C53 and their kin), discretised
  exactly for an input held between steps (the matrix exponential of the augmented system): the
  sample/hold's staircase changes only on slot instants, so the steps are the circuit's own values.
  `tools/spice/suite.py`: within 0.0001 dB of ngspice (times the hold's sinc) to 20 kHz.
- **Toms:** the transient node by its parts (R30, R29 into pin 13's network, R25 and the diode into
  FILT), semi-implicit in the discharge. Pin 13 from its resistors; the cutoff
  10^(-(Vp - Vrest) / 60 mV) about its rest. The SSM2044 as an input pair (tanh over 2 kT/q), three
  one-pole stages at the cutoff and a fourth at 12.2 times it (C17 820 pF against 0.01 uF), each a
  zero-delay one-pole. The Q path is open in use; jumpered (the SM's trim procedure) its current
  (R33 from +15 V into pin 2's 900 ohm, above its 0.5 V threshold) over the data sheet's 500 uA
  scales the loop gain the poles need to oscillate, fed back from the last step. The default trim
  is the procedure's: the trimmer bisected until the jumpered filter reads 1.2 kHz (wiper 0.469;
  rest cutoff 795 Hz). Overall gain unity against the channel, inverted [chosen].
- **Mixer:** 10k inputs into RT2 (audio taper, 10 % at the middle) || 680 pF; the metronome
  through RT1's tap and R3; the TL084s' rails as a soft limit at +-13.5 V.

## Sleep

When no hold has moved for 100 ms, there is no click, the toms' nodes are at rest and nothing on the
analog board moves by 1 nV a step, the analog board stops. Silence becomes exact zeros (the board
reset to rest, the resampler's history zeros); a held DC (the race above) stays as it stood. The
CPU keeps running, and the resampler keeps its timing, so waking changes nothing.

The hiss (`core/hiss.h`) is added at the host's rate on top of the board's outputs, asleep or not:
each sample/hold's noise held for a frame, the followers', the fixed filters' parts through the
filters, the SSM2044's through poles at its cutoff, and the mixer's at its noise gain, all from the
data sheets. MIX OUT hisses at about -116 dBFS at the default MIX VOLUME.

## Not modelled

The DAC's settling and the demultiplexer's crosstalk, the op-amps' slew and noise, the power supply.
