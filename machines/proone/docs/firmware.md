# Pro-One firmware

The real program is 1 KB of mask ROM inside the Intel 8021 (U113, SCI part 1-039). Nobody has read
it (research.md §3.1), so this machine runs its own: `core/firmware.{h,cpp}`, written to what
TM100A and the owner's manual (CM100/CM100B) say the unit does. It sees the unit only through the
8021's ports as `core/board.h` models them, so a dump would run on the same board unchanged (with
the 8021 opcode table added to an MCS-48 core).

`tools/fwcheck` (`proonefwcheck`) drives the ports by script and checks every behaviour below that
the manuals state.

Marks: **[D]** documented (with the source), **[C]** chosen where the manuals are silent, to check
against recordings (the video segments listed in `private/reference/youtube/SOURCES.md`; the
sequencer, arpeggiator, NORMAL against RETRIG and REPEAT are at uDYKXtQ7CAk 10:53-17:59).

## Ports (TM100A 2-10, 2-11; docs/circuit/cpu.md)

| Pins | Use |
|---|---|
| P00-P04 | Row strobes, active low: C0-G0, G♯0-D♯1, E1-B1, C2-G2, G♯2-C3 [D] |
| P00-P05 | The DAC's six bits (DB2-DB7 of the AD558) [D] |
| P10-P17 | Columns, internal pull-ups; a key down reads low (D0 on row 0 reads FBh) [D] |
| P20 | DAC latch: low briefly, the AD558 latches on the rising edge [D] |
| P21 | Low: the switch row on P1 (SEQ 1, SEQ 2, ARP UP, ARP UP/DOWN, RETRIG, RECORD, D103) [D] |
| P22 | GATE [D] |
| P23 | TRIG, pulsed, AC-coupled by C157 [D] |
| T1 | The clock: the LFO's square, GATE/CLK IN, or −AGATE through U114 [D] |

## Timing

| What | Value | |
|---|---|---|
| Scan pass | 10 ms | [D] approximately: Fig. 2-6 shows row 0's strobe about every 10 ms |
| Key accepted | when two scans in a row agree (two per pass) | [D] "rows are scanned twice and the two maps compared"; the 5 ms spacing is [C] |
| T1 polled | every 1 ms | [C] |
| TRIG width | 200 µs | [C]; only its edge matters through C157 |

So a key reaches GATE 5-10 ms after it goes down.

## Pitch

- The lowest held key's number (C0 = 1) plus 12 goes to the DAC: C0 is code 13, 1.083 V at the
  DAC, 0.083 V at CV OUT [D: TM100A 2-12].
- The DAC is written only when the note changes; a repeated note doesn't rewrite it [D].

## Keyboard modes

- **NORMAL:** low-note priority, single trigger. A new GATE (and TRIG) only after every key has
  been let go; a change of the lowest held key moves the DAC without a trigger (where AUTO glide
  comes in) [D: TM100A 2-11, owner's manual 2-9].
- **RETRIG:** last-note priority; every new key gives a TRIG, GATE staying high [D]. Letting go of
  the sounding key returns to the newest key still held, without a trigger [C].
- **REPEAT/EXT** and **DRONE** are hardware (U114, S129, S130); the firmware doesn't see them [D].

## Arpeggiator (owner's manual 2-9)

- UP or UP/DOWN through every held key, in pitch order, a step per clock [D]. UP/DOWN doesn't
  repeat the top and bottom notes (C E G E C E …) [C].
- The first key plays at once; its GATE resets the LFO (S127B), so the steps follow a whole LFO
  period apart [D: the reset; C: that the first note doesn't wait for the clock].
- A step on the clock's rising edge, GATE off on its falling edge: the gate is the clock's square
  (50 % with the LFO) [C]. MTG's replacement CPU adds an "arpeggio gate time" option, which
  suggests the original's is fixed.
- Latch: RECORD while holding keys; hands can then come off; keys held meanwhile join in only while
  held; PLAY lets go [D]. A change of direction waits for the end of the pass [D].
- Keys up (and not latched): it stops [D].

## Sequencer (owner's manual 2-10)

- 40 places shared by SEQ 1 and SEQ 2 "in any proportion"; recording into one takes the other's
  last places when they run out [D]. The 41st entry clears the bank to that one note [D].
- Recording: RECORD first, then the bank (a new sequence); each key adds a note and sounds while
  held; flicking RECORD-PLAY-RECORD adds a rest; a sequence can't start with a rest [D]. A flick
  that stays at PLAY for 0.5 s ends the recording instead [C]. Proper end: the bank OFF, then
  PLAY [D].
- Playback: the bank in PLAY plays it at the clock, looping until the bank is OFF; every step the
  same length; a rest takes a step [D]. The first step plays at once (its GATE resets the LFO,
  S125B) [C: at once]. An outside clock then never plays it, as Vince Clarke found stepping a Pro-One
  from an MC-4 (One Two Testing, November 1982).
- Transposition: in playback, C0-C2 transpose by their interval from C1 [D]. It lasts until the
  sequence stops [C].
- The arpeggiator must be off to record [D]. With a bank in PLAY and the arpeggiator on, the
  sequencer plays [C].
- Power-on: SEQ 1 holds a 20-note ascending scale and SEQ 2 a 20-note descending one [D]. SEQ 2
  is chromatic from C2 down to F0: a restored unit plays exactly that (uDYKXtQ7CAk 11:20, at a fast
  clock: C, B, A♯ … F, twenty steps, looping; the keys' octave taken from OCTAVE 0) [measured].
  SEQ 1 holds the same notes upwards [C].
- Power-off loses the sequences and the transposition [D]. A session saves them, as the unit keeps
  them while it stays on. A recording that was going on is over when it opens [C].

### The sequences from notes

SYNC: PATTERN (`core/patternplayer.h`, 2026-12-31): a hand on the bank switch, RECORD at PLAY, and a clock in GATE/CLK IN.

- The scan that sees a bank on plays its first step at once, as long as T1 is high: then its gate lasts to the clock's fall. So a note
  turns the bank off, waits 5.1 ms (a scan has seen it off), and turns it on with the clock high. The step sounds 5-10 ms after the note, as
  a key does, 7.6 on average. The later ones come from the clock, 7.1 ms after they are due by the note, which the CPU polls each ms.
- From one bank straight to the other the scan sets the sequence to its start and leaves T1 alone, and the next clock plays step 1.
  That is how a sequence follows another: the switch goes over during the last step, on time to the millisecond.
- RECORD on as a bank goes on would empty it. In PATTERN the machine is told PLAY whatever the panel shows, and for the first 20 ms
  after it, while the clock is held low too: the CPU polls that five times as often as the switch, and would play a step more.
- Measured over 18,000 sessions of twelve notes (random sequences of 1-19 steps with rests, 40-300 BPM, every step size, UP and RETRIG
  on or not): 1.7 million steps, each the right one; the first within 2.0 ms before to 3.0 after its time, the others 0.2 before to 1.2
  after; nothing between notes, no sequence changed.

## Not modelled

- The digital interface (TM100A 5-4: U113 pulled, J101 driving the DAC and GATE/TRIG directly).
- The 8021's own quirks a dump would bring: exact scan order, debounce, latencies, RAM layout.
