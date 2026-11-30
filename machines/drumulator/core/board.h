// The Drumulator's digital board: the Z-80 and its CTC, the program ROM, the scratchpad and
// battery-backed RAM, the I/O latches (keys, display, slider, metronome click, sync out), and the
// sound generator's register file controller with the sound ROMs, the main DAC's input and the
// level RAM. Service manual (SM) section 3 and schematic pages 1-10; docs/circuit.md has the
// part-by-part reading.
//
// Time runs in "slots": the controller serves one of the 8 channels every 6 us (5 states of the
// 833.33 kHz CLK, SM p.13-15), so a sample period is 48 us (20,833.33 Hz) and the Z-80 (PHI,
// 2.5 MHz) runs 15 T-states a slot. Each slot leaves its channel's new sample/hold value
// (sampleHold()) for the analog board (core/analog.h).
#pragma once

#include "z80/z80.h"
#include "z80/z80ctc.h"

#include <array>
#include <cstdint>
#include <vector>

namespace drumulator {

constexpr double kPhiHz = 2.5e6;                    // 5 MHz crystal / 2 (SM p.11)
constexpr int kPhiPerSlot = 15;                     // 6 us: 5 CLK states of 1.2 us
constexpr int kChannels = 8;                        // the controller's output channels
constexpr double kSlotHz = kPhiHz / kPhiPerSlot;    // 166,666.67 Hz
constexpr double kSampleHz = kSlotHz / kChannels;   // 20,833.33 Hz, each channel's rate
constexpr int kNvRamBytes = 4096;                   // two 6116s, 0x4800-0x57FF
constexpr int kScratchBytes = 1024;                 // two 2114s, 0x6000-0x63FF (mirrored)

// The panel's keys as the button matrix wires them (SM schematic p.6): bus (the 74LS42's output
// the CPU selects, 0-7) * 4 + the return line (CON0-3) it reads back.
enum Key : int {
	kPlayA = 7 * 4 + 0, kPlayB = 0 * 4 + 0, kPlayC = 3 * 4 + 0, kPlayD = 1 * 4 + 0,
	kFoot1 = 6 * 4 + 0, kFoot2 = 5 * 4 + 0, kCassette = 4 * 4 + 0, kExtClock = 2 * 4 + 0,
	kClaveBass = 7 * 4 + 1, kHhcMidTom = 0 * 4 + 1, kRideLoTom = 3 * 4 + 1, kSaveMem = 1 * 4 + 1,
	kClapRim = 6 * 4 + 1, kCowSnare = 5 * 4 + 1, kHhoHiTom = 4 * 4 + 1, kLoadMetTrig = 2 * 4 + 1,
	kSongSegment = 7 * 4 + 2, kPercDrums = 0 * 4 + 2, kRunStop = 1 * 4 + 2, kAccent = 6 * 4 + 2,
	kTempo = 5 * 4 + 2, kLevel = 4 * 4 + 2,
	kSelectAuto = 7 * 4 + 3, kSegLength = 0 * 4 + 3, kInsertErase = 3 * 4 + 3, kEnter = 1 * 4 + 3,
	kEndCopy = 6 * 4 + 3, kRepeatSwing = 5 * 4 + 3, kMeasLength = 4 * 4 + 3, kDeleteRecord = 2 * 4 + 3,
	kKeyCount = 32
};

class Board : public Z80Bus {
public:
	Board();

	// program: the 8 KB OS EPROM (12K), or empty for none (voice mode: no CPU, MIDI plays the
	// sounds). sound: the 64 KB of the four sound ROMs, 1E 3E 4E 5E in address order.
	void load(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound);
	bool hasProgram() const { return !m_program.empty(); }

	// Power-on: the Z-80 and the CTC reset, the register file and level RAM as they come up
	// (cleared here; the firmware clears them first thing). The battery-backed RAM is kept.
	void reset();

	// Runs one slot (6 us): the Z-80 for 15 T-states, then the controller for this slot's channel.
	// Returns the channel served (0-7).
	int runSlot();
	// The channel's sample/hold value now, in units of the main DAC's full scale times the level
	// DAC's gain (-1..1 before the analog board's scaling).
	float sampleHold(int channel) const { return m_hold[size_t(channel)]; }
	// FILT0/FILT1 (port 0x1B bits 6-7): the tom filters' transient lines, true = high (decaying).
	bool filt(int tom) const { return (m_pbl >> (6 + tom)) & 1; }
	// The metronome one-shot (15E, ~1.4 ms): true while its pulse is high.
	bool click() const { return m_clickLeft > 0; }
	bool syncOut() const { return m_syncOut; }

	// The panel.
	void setKey(int key, bool down) { m_keys[size_t(key)] = down; }
	bool key(int key) const { return m_keys[size_t(key)]; }
	// The slider (RT5), 0 = bottom .. 1 = top.
	// SEL. VAL. RES. (select on test, across RT5; value not printed): chosen so the top of the
	// travel gives the CTC's channel 2 about 245 of the 833 kHz clock's pulses, just under the 256
	// its count wraps at (docs/circuit.md, "Slider").
	static constexpr double kSelValRes = 165e3;
	void setSelValRes(double ohms) { m_selValRes = ohms; }
	double selValRes() const { return m_selValRes; }
	void setSlider(double position) { m_slider = position; }
	double slider() const { return m_slider; }
	// GATE A-D inputs: a level above the threshold "presses" PLAY A-D (they are wired in parallel).
	void setGate(int i, bool high) { m_gates[size_t(i & 3)] = high; }
	// The footswitch jacks: closed (pressed) or open. With nothing plugged in a jack reads open.
	void setFootswitch(int i, bool closed) { m_foot[size_t(i & 1)] = closed; }

	// CLK/CASS IN, squared up (the TL084's comparator, SM p.12): CTC channel 1's trigger.
	void setSyncIn(bool high)
	{
		if (high != m_syncIn) {
			m_syncIn = high;
			sync();
			m_ctc.trigger(1, high);
		}
	}
	// The unit is listening on its MIDI IN: CTC channel 3 counts the line's edges with its interrupt
	// on (OS 3.0's MIDI mode; otherwise channel 3 is the sequencer's timer).
	bool midiListening() const
	{
		const auto c = m_ctc.state().ch[3];
		return (c.mode & 0xC0) == 0xC0 && c.running;
	}
	// The metronome one-shot fired directly (MIDI note 60 in direct play, as OS 3.0's MIDI mode does).
	void clickDirect();

	// The MIDI IN board (OS 3.0, wired to 13F pins 12-13): a byte to send at 31,250 baud, queued.
	void midiIn(uint8_t byte);
	bool midiBusy() const { return !m_midiQueue.empty() || m_midiBitsLeft > 0; }

	// The display as the multiplex last lit it: digits 0-3 left to right (segment bits as the
	// display latch drives them, see segmentBits()), and the LED group. Each is the latch value
	// with how long ago (in slots) its anode was last selected with it.
	uint8_t displayLatch(int anode) const { return m_anodeData[size_t(anode)]; }
	uint32_t displayAge(int anode) const { return m_slots - m_anodeSeen[size_t(anode)]; }

	// Direct play (MIDI notes, voice mode): starts `sound` (0-11, the firmware's own order, SM p.9)
	// at `level` (0-15) on its channel, as the firmware does (its sound table, docs/firmware.md).
	// Written straight into the register file and the level RAM, so it never splits a sequence of
	// writes the CPU is in the middle of.
	void playDirect(int sound, int level);
	// The toms' filter transient for a direct play: FILT low for 9.8 ms, as OS 3.00's MIDI mode holds
	// it (docs/firmware.md).
	bool directFilt(int tom) const { return m_directFilt[size_t(tom)] > 0; }

	// Tools: called before each instruction with its address (null: none).
	void (*onStep)(void *ctx, Board &b, uint16_t pc) = nullptr;
	void *onStepCtx = nullptr;

	// The whole board as it stands (CPU, CTC, both RAMs, the controller, the latches), for a session
	// that reopens the unit exactly as it was. loadState returns false (and changes nothing) for a
	// blob of another layout.
	std::vector<uint8_t> saveState() const;
	void saveState(std::vector<uint8_t> &into) const; // into a buffer it reuses
	bool loadState(const std::vector<uint8_t> &blob);

	// The RAMs, for the session (the battery-backed one) and the tools.
	std::vector<uint8_t> nvRam() const { return {m_nv.begin(), m_nv.end()}; }
	void setNvRam(const std::vector<uint8_t> &ram);
	const std::array<uint8_t, kScratchBytes> &scratch() const { return m_scratch; }
	Z80 &cpu() { return m_cpu; }
	Z80CTC &ctc() { return m_ctc; }
	uint64_t slots() const { return m_slots; }

	// The controller's registers (16 x 16 bits: channel c's size at 2c, its location at 2c + 1)
	// and the level RAM, for tools.
	uint16_t reg(int i) const { return m_reg[size_t(i & 15)]; }
	int levelRam(int channel) const { return m_level[size_t(channel & 7)]; }

	// The sound table in the OS ROM (or the factory values without one): start - 1, length, channel.
	struct Sound {
		uint16_t start;  // the address before the first sample (the controller increments first)
		uint16_t length; // samples
		int channel;
	};
	const std::array<Sound, 12> &sounds() const { return m_sounds; }

	// The log PROM 9H (74S288, not dumped): the level DAC's code for each 4-bit level.
	static int levelCode(int level);
	static constexpr double kLevelStepDb = 2.31;

	// I/O ports (the Z-80's low address byte; SM schematic p.1-2).
	static constexpr uint8_t kPortWriteLo = 0x18, kPortWriteHi = 0x19, kPortAddress = 0x1A, kPortSelect = 0x1B,
	                         kPortDisplay = 0x1C, kPortSlider = 0x1D, kPortClick = 0x1E, kPortSync = 0x1F,
	                         kPortKeys = 0x28;

	// Z80Bus
	uint8_t read(uint16_t addr) override;
	void write(uint16_t addr, uint8_t v) override;
	uint8_t in(uint16_t port) override;
	void out(uint16_t port, uint8_t v) override;
	uint8_t irqAck() override { sync(); return m_ctc.irqAck(); }
	void reti() override { sync(); m_ctc.reti(); }

private:
	void advance(int phi);   // the CTC and the timed lines by phi cycles
	void sync();             // brings them up to the CPU's current bus cycle
	void controllerSlot(int channel);
	bool keyLine(int bus, int con) const;
	void setMidiLine(bool level);
	void readSoundTable();

	Z80 m_cpu;
	Z80CTC m_ctc;
	std::vector<uint8_t> m_program;            // 8 KB, mirrored over 0x0000-0x3FFF
	std::vector<uint8_t> m_sound;              // 64 KB
	std::array<uint8_t, kNvRamBytes> m_nv{};   // 0x4800-0x57FF
	std::array<uint8_t, kScratchBytes> m_scratch{};

	// the controller (SM p.13-14)
	std::array<uint16_t, 16> m_reg{};   // channel c: size (2c, counts up to 0), location (2c + 1)
	std::array<uint8_t, kChannels> m_level{}; // 74LS670s 10H, 11H
	std::array<float, kChannels> m_hold{};    // the demultiplexer's hold capacitors
	uint16_t m_input = 0;      // input register 1J/2J
	uint8_t m_address = 0;     // 13H: the register the CPU writes (bits 0-3 of port 0x1A)
	bool m_request = false;    // 11D: set by the high byte's write, cleared when transferred
	int m_slot = 0;            // the next slot's channel

	// I/O latches
	uint8_t m_pbl = 0;         // 15H (port 0x1B): bits 0-2 key bus, 3-5 display anode, 6-7 FILT0/1
	uint8_t m_disp = 0;        // 11K (port 0x1C)
	bool m_syncOut = false;
	std::array<uint8_t, 5> m_anodeData{};
	std::array<uint64_t, 5> m_anodeSeen{};

	// timed lines (PHI cycles left)
	int m_clickLeft = 0;       // 15E metronome one-shot
	int m_potLeft = 0;         // 15E slider one-shot: CLK gated into CTC channel 2 while high
	int m_clkPhase = 0;        // CLK = PHI / 3
	bool m_trg2 = false;
	bool m_syncIn = false;
	std::array<int, 2> m_directFilt{}; // slots

	// the panel
	std::array<bool, kKeyCount> m_keys{};
	std::array<bool, 4> m_gates{};
	std::array<bool, 2> m_foot{};
	double m_slider = 0.5;
	double m_selValRes = kSelValRes;

	// the MIDI IN line
	std::vector<uint8_t> m_midiQueue;
	size_t m_midiHead = 0;
	int m_midiBitsLeft = 0;    // of the byte being sent (10: start, 8 data, stop)
	uint16_t m_midiShift = 0;
	int m_midiBitPhi = 0;      // PHI cycles left in this bit
	bool m_midiLine = true;    // idle high

	std::array<Sound, 12> m_sounds{};
	uint64_t m_slots = 0;
	int m_cpuDebt = 0;         // T-states the last instruction ran past its slot
	uint64_t m_synced = 0;     // the CPU T-state the CTC and the timed lines have reached
};

} // namespace drumulator
