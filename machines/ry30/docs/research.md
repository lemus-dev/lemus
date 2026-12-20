# Yamaha RY30: research

Target: the RY30 with program v1.10 ('91.03.16, XJ850A0) and wave ROMs XJ293A0 + XJ294B0
(`sources.md`). Tier 2: the tone generator is decoded here from the firmware and the wave ROMs;
there is no free schematic, so the analog stage after the DAC is fitted to recordings.

"Verified" means read in a source, in the ROM, or seen by running the firmware on the CPU core
(`tools/probe`). Inferences are marked *(inference)*.

## 1. The unit

Owner's manual, Specifications (PDF p.104-105):

| Item | Value |
|---|---|
| Tone generator | "16-bit AWM2, 48 kHz sampling frequency, with digital filter" |
| Polyphony | 15 notes |
| Pads | 12, velocity controlling filter, volume, EG and pitch |
| Patterns, songs | 100 preset + 100 user; 20 songs; resolution 1/96 note; tempo 40-250 |
| Voices | 96 internal, 32 card/internal |
| Pad banks | 12 internal, 4 card/internal, 1 pitch multi; 4 MIDI note tables |
| Controllers | Realtime Parameter Wheel (filter, pitch, balance, decay, pan), 33 function keys, linear volume, linear parameter selector, data entry slider |
| Display | backlit 24 x 2 character LCD |
| Connectors | audio out x 4, headphones, MIDI in/out, tape data, foot switch; AC adapter |

Voice edit (manual p.79-93): LEVEL, WAVE ASSIGN, WAVE LEVEL, PAN, PITCH, DECAY, FILTER (TYPE,
CUTOFF, RESONANCE, FILTER EG), SENSITIVITY (LEVEL, PITCH, EG, FILTER), PITCH EG, POLY ON/OFF,
ALTERNATE GROUP, OUTPUT ASSIGN, INDIVIDUAL LEVEL. A voice is two waves layered: a note-on sets up two
tone-generator channels (verified, section 4).

Board: main board "XI709 DM" (photo). Pads are piezos (12) read by an 8-channel ADC0808CCN
(National; photo marking read upside down near IC108). The tone generator is a large QFP whose
marking the photo can't resolve.

**Recommendation:** model the whole board: firmware on the CPU, the tone generator at register
level, the ADC for pads, wheel and sliders, the LCD from its font ROM, the analog output fitted.

## 2. CPU and memory map

Verified from the ROM and by running it:
- CPU: Hitachi HD6303Y (ROM-less HD6301Y). The reset code writes TRCSR2 (0x1e) and P5DDR (0x20),
  registers only the Y series has; the vector table at 1FFEA-1FFFF has the X/Y layout (RES = C000).
  MAME's m6801 core (BSD-3) covers it: `core/hd6303y.*` is the TR-707's HD6303X port extended to
  the Y (256 bytes of RAM at 0040-013F, 8-bit DDR2, port 5 DDR, P6CSR, TRCSR2).
- E clock 3.0 MHz: MIDI runs from timer 2 (RMCR 0x24, TCONR 2), one bit per 32 timer-2
  matches, so 31250 baud needs E = 31250 x 3 x 32 = 3.0 MHz, a 12 MHz crystal (an HD63C03Y-class
  part). Confirmed by the tempo (docs/firmware.md); the measured unit runs 0.71 % fast.
- ROM banking: CPU 8000-BFFF is a 16 KB window, CPU C000-FFFF is fixed at ROM 1C000-1FFFF. Port 2
  bits P22, P25, P27 drive ROM A14, A15, A16 (found from the far-call helpers at EA3D/EA63 and their
  call sites: bank value 00 -> ROM 0000, 04 -> 4000, 20 -> 8000, 24 -> C000, 80 -> 10000, A0 ->
  18000).
- Stack at 03FF; RAM 0300-7FFF (32 KB, battery-backed *(inference: the SRAM size)*), plus the
  CPU's internal RAM.
- I/O page 0200-02FF:
  - 0200 write: key matrix row; columns read on port 6 (active low, bit 7 unused).
  - 0240-0243: the ADC0808 (0242 write selects the channel, 0240 reads the conversion; 0241 and
    0243 written too) *(inference: matches the photo's ADC0808)*.
  - 0280/0281: LCD controller, HD44780 command set (function set 38, display 0E, clear, entry 06,
    CGRAM writes for the boot logo, DDRAM 80/C0 lines). The firmware polls the busy flag at 0280.
  - 02C0-02FF: the tone generator (section 4).
- Interrupts: SCI (MIDI in/out) at E7E7, output compare at E690 (the sequencer clock), overflow at
  E9E7.

Boot verified on the core: "YAMAHA RHYTHM PROGRAMMER" with a CGRAM logo, then "PTN 01". With power
held on two keys (row 3B, columns 0 and 6) the firmware asks "RY30 ALL CLEAR ?" and shows
"'91.03.16 [ ver 1.10 ]"; a key in row 2F column 3 confirms and the factory data is written (MIDI
receive and channel modes at 1854-1857 among it). A fresh unit's RAM must be that cleared state.
Test entry: DEC + PATTERN + PERC 2 at power on (repair blog), to be found in the matrix.

**Recommendation:** run the firmware as is on `core/hd6303y`; the board maps the I/O page; the
default state is the RAM after ALL CLEAR (generated at first start, kept in the plugin state).

## 3. Wave ROMs

Verified: the two 1 MB ROMs are one 1 M-word space of 16-bit big-endian linear PCM; word address
A reads ROM A >> 19 at byte (A & 7FFFF) x 2. The program ROM holds a table of 90 wave records at
bank 0 A269, 17 bytes apart (record i at A269 + 17 i; the firmware reads +06..+11, so the last two
bytes overlap the next record's first). For each wave:

| Offset | Meaning |
|---|---|
| +06,+07 | start address bits 23-8 (starts are 256-word aligned) |
| +08 | flags (02 on the single-cycle waves 84-89 and on 69, 77) |
| +09, +0A..+0B | loop start (bank byte, low 16 bits) |
| +0C..+0D | end (low 16 bits, same bank) |
| +0E, +0F | bank bytes |
| +10..+11 | loop end / end again |
| +01..+05 | per-wave constants, e.g. 00 30 00 13 AB (13AB on drums, 13BF/13AF on the synth waves) *(open: a base frequency number?)* |

Waves 0-83 are one-shot drum waves (a few thousand to 47,000 words), 84-89 single-cycle synth
waves of 256 or 512 words with loops. Each starts right after the previous one ends, rounded up to
256 words, through 0FFBFF.

Polynominal's pack page says "most of the waveforms are at 22 or 33 kHz according to ROM waves dump":
the playback rate per wave is a pitch-register value to fit (section 4).

**Recommendation:** read the waves straight from the ROM images; the voice's wave record and the
registers the firmware writes set start, loop and end.

## 4. Tone generator (02C0-02FF)

Seen by running the firmware (a MIDI note on channel 1 after ALL CLEAR):
- 02CE-02CF: a 16-bit channel-select mask (one bit per channel, 16 channels); the registers that
  follow apply to the selected channels. Power-on clears each channel in turn (mask then 02D0=0000).
- A note sets up two channels (masks 2000 and 0020 for one note), the voice's two waves.
- 02C6-02C7: written just before a note's channels are set up (key-off/dump of the channels
  *(inference)*); read at init with 02C4-02C5.
- 02D2-02DD: the wave record's +06..+11 (start, flags, loop start, end, loop end).
- 02D0-02D1: a 16-bit value per note (0ADB for the test note) *(open: pitch or level)*.
- 02E0-02E3: an indexed group, 02E0 page (00, 04), 02E1 sub-address (0-3), 02E2/02E3 data (11,
  6000 + table, FF): the per-channel filter *(inference: four coefficient slots)*.
- 02EA-02ED, 02EF, 02F0-02F7, 02F8-02FD: per-channel values (EG rates and levels, pitch, level, pan,
  key-on) *(open: the exact map)*.
- 02D5-02D7 with reads of 02C2-02C3: reading wave memory through the chip; at power-on the
  firmware reads 800000 + n (the card's ID area).

The RM50 service manual (a different board: H8/520 CPU, YM7119 "AWM tone generator & digital
filter", 6.144 MHz, PCM56 DAC and a YM3029 floating-point converter to six outputs) gives the
family's character: time-variant IIR filter, one per element; 16 channels; 48 kHz. Its pin list
(PCM56 latch enable, individual outputs in 8-channel groups) is a cousin's, not the RY30's.

No data sheet, MAME device or community decode exists for this chip. MAME's AWM2 devices (SWP00,
SWP20, SWP30 in the MU series) are later parts with a different register interface; their
envelope and filter code (BSD-3) are worth reading for the family's arithmetic.

**Recommendation:** decode the register map from the firmware (every write path, the tables it
reads, what each voice parameter and the wheel change) into a register-level model: 16 channels,
16-bit samples read through the wave space, pitch as a phase increment with interpolation, the
per-channel EG and IIR filter, pan into the mix and the individual outputs. Fit what the code can't
settle (EG time scale, filter curve, interpolation) to the recordings.

## 5. Output stage

Four audio outputs (L/MONO, R and two individual outs *(inference: "audio out x 4"; the manual's
OUTPUT ASSIGN)*), headphones, a linear volume slider. DAC part unknown. No schematic.

**Recommendation:** a DAC at 48 kHz with the output filters fitted to the recordings (frequency
response from the factory patterns); the volume slider as the panel control.

## 6. Panel, keys, display

12 velocity pads, 33 function keys, the wheel, volume and parameter sliders, data entry slider;
24 x 2 backlit LCD on an HD44780-type controller: the font ROM (`hd44780_a00.bin`) is a required
ROM per RULES.md, once the firmware's codes above 7D are checked against the A00 table.

**Recommendation:** measure `panel.json` from straight-on photos (to find: the panel photos so far
are angled); map the matrix by running the firmware's key scan.

## 7. Reference

Free: four YouTube recordings (`sources.md`); the best is every preset pattern and both demo songs
from one unit, which the firmware plays the same. No open emulator, no oracle.

**Recommendation:** first comparisons per hit on the preset patterns and the demo songs, aligned by
the firmware's own timing.

## Constants

| Constant | Value | Source |
|---|---|---|
| E clock | 3.0 MHz nominal; the measured unit 3.0213 MHz | MIDI timing and tempo; the demo songs (firmware.md) |
| Sample rate | 48 kHz | owner's manual, Specifications |
| Channels | 16 (15 notes) | channel mask width; manual |
| Wave space | 1 M words, 16-bit BE | ROM sizes, the wave table |
| Wave records | 90 at bank 0 A269, 17 bytes | firmware read path 8C2E |

## Open questions

As of phase 1. Answered since in `docs/firmware.md` (1, 2, 4, 6, 7's matrix, 9) and
`docs/improvements.md` (3, 5: fitted); 7's test mode and 8 are still open.

1. The tone generator's register map: pitch, level, pan, EG, filter, key on/off, outputs.
2. Pitch: how a channel's rate follows the register (the 13AB constants), and interpolation.
3. EG time scale and curve; filter type and coefficient format (02E0-02E3).
4. The E clock (tempo check) and the tone generator's clock.
5. The DAC and the analog output filters; which outputs carry what.
6. The ADC channels: pads (12 piezos on 8 channels: a multiplexer?), wheel, sliders.
7. The key matrix; the test-mode combination (DEC + PATTERN + PERC 2).
8. Wave cards (RY30 cards, some SY/TG cards) and data RAM cards: optional ROMs later.
9. A straight-on panel photo for `panel.json`.
