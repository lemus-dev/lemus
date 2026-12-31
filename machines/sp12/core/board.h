// The SP-12's main board, its digital side (no JUCE): the Z-80A with the program EPROMs and the
// battery-backed RAM, the CTC and SIO, the 2 x 16 LCD, the slider ADC, the key matrix, LEDs and
// latches, the playback microcontroller (µC: register file, adder, sequencer) and the sound
// memory (the factory ROMs, the sample RAM). Each frame it hands the analog side the eight
// channels' sample-and-hold inputs. docs/circuit/*.md is the transcription it follows.
//
// Clocks (docs/circuit/cpu.md 1.1): 20 MHz / 3 = 6.667 MHz drives the µC counter; the Z-80, CTC
// and SIO run at 3.333 MHz. One µC state = 2 Z-80 clocks, one channel slot = 8 states = 16 Z-80
// clocks, one frame = 8 slots = 128 Z-80 clocks = 38.4 µs: 26 041.67 Hz per channel.
#pragma once

#include "byte_fifo.h"
#include "sp12/core/ctc.h"
#include "sp12/core/sio.h"
#include "sp12/core/z80/z80.h"

#include <cstddef>
#include <array>
#include <memory>
#include <cstdint>
#include <string>
#include <vector>

namespace sp12 {

constexpr double kMasterClock = 20e6;              // Y1
constexpr double kCpuClock = kMasterClock / 6;      // 3.3333 MHz
constexpr int kClocksPerSlot = 16;                  // Z-80 clocks
constexpr int kClocksPerFrame = 8 * kClocksPerSlot; // 128
constexpr double kFrameRate = kCpuClock / kClocksPerFrame; // 26 041.67 Hz
constexpr size_t kProgramSize = 0x6000;             // SP12 A (16 KB) + SP12 B (8 KB)
constexpr size_t kRamSize = 0xA000;                 // 6000h-FFFFh, battery backed (Turbo: all of it)
constexpr size_t kSoundRomSize = 0x8000;            // each of the six 23256s
constexpr size_t kBankWords = 0x10000;              // one sound-memory bank: 64K samples

// The LCD module's controller (an HD44780-type, 8-bit bus, 2-line mode), as far as the firmware uses it.
struct Lcd {
	uint8_t ddram[128]{};
	uint8_t cgram[64]{};
	int addr = 0;
	bool cgMode = false, incr = true, displayOn = false, cursor = false, blink = false;
	void command(uint8_t v);
	void writeData(uint8_t v);
	uint8_t readData();
	uint8_t status() const { return uint8_t(addr & 0x7f); } // never busy
	void line(int n, uint8_t out[16]) const;
	std::string text(int n) const; // printable, for logs
};

// The µC's 64 x 24-bit register file and its latches (docs/circuit/uc.md 3).
struct Microcontroller {
	std::array<uint32_t, 64> words{};  // 24 bits: 16.8 fixed point
	std::array<uint8_t, 8> levelBank{}; // the 74HCT670 bytes, port 80h + channel: level 7..3, bank 2..0
	uint8_t address = 0;               // IC63, port 94h
	uint8_t lo = 0, hi = 0;            // IC32, IC12, ports 98h, 9Ch
	bool request = false;              // IC60: a 9Ch write waiting for its slot
	uint32_t cpuAddress = 0;           // SMA16..0 latched for the CPU's access slot (bank:address)
};

// What a frame left on the eight sample-and-hold inputs: the 12-bit sample (offset binary, 800h =
// 0 V) and the 8-bit level DAC code (the log PROM's output) each channel had in its slot.
struct FrameOut {
	std::array<uint16_t, 8> sample{};
	std::array<uint8_t, 8> level{};
};

class Board : private Z80::Bus {
public:
	// program: SP12 A then SP12 B (24 KB); soundRoms: MS1, MS2, MS3, MS4, LS12, LS34 (32 KB each,
	// any may be empty: its bank reads as erased); logProm: IC88's 32 bytes.
	Board(std::vector<uint8_t> program, std::array<std::vector<uint8_t>, 6> soundRoms, std::vector<uint8_t> logProm);
	// A copy runs on its own: the CPU's bus and the peripherals' callbacks are bound to it.
	Board(const Board &other);
	Board &operator=(const Board &other);

	// POWER: a power-on from reset, the battery-backed RAM kept.
	void powerOn();
	// Without the program ROMs no CPU runs (voice mode, core/voicemode.h): the µC plays what is
	// set on it directly.
	bool cpuRuns() const { return m_cpuRuns; }
	void setRegister(int address, uint16_t value) { m_uc.words[size_t(address & 63)] = uint32_t(value) << 8; }
	void setLevelBank(int channel, uint8_t value) { m_uc.levelBank[size_t(channel & 7)] = value; }
	void setLatch88(uint8_t value) { m_latch88 = value; }
	// Runs one frame (128 Z-80 clocks): the CPU, the peripherals, the µC's eight slots.
	const FrameOut &runFrame();
	uint64_t frames() const { return m_frames; }

	// The panel. Keys by matrix position: row * 5 + column (column 0 = D7 ... 4 = D3), 0-39
	// (docs/circuit/cpu.md 5.2); footswitches 0-2 (FOOT1-3).
	void setKey(int key, bool down);
	bool key(int key) const { return m_keyDown[size_t(key)]; }
	void setFootswitch(int n, bool closed) { m_foot[size_t(n)] = closed; }
	bool footswitch(int n) const { return m_foot[size_t(n)]; }
	// The ADC's eight inputs, 0-1 of its 5 V reference: sliders 1-8 (IN0-6, and slider 8 on
	// IN7 when the 4053 selects it) and the dynamic buttons' peak detector.
	void setSlider(int n, double v) { m_slider[size_t(n)] = v; }
	void setDynamic(double v) { m_dynamic = v; }
	// The sampling SAR's word this frame (the sample input as converted, offset binary).
	void setSar(uint16_t word) { m_sar = uint16_t(word & 0xfff); }
	bool sampling() const { return !(m_latch88 & 0x40); }
	uint8_t latch88() const { return m_latch88; }
	uint8_t leds8C() const { return m_leds8C; }
	uint8_t leds90() const { return m_leds90; }
	const Lcd &lcd() const { return m_lcd; }
	// MIDI in, by the byte; MIDI out as the SIO sends it.
	void midiIn(uint8_t b) { m_midiIn.push_back(b); }
	std::vector<uint8_t> takeMidiOut();
	// The same, for the audio thread: f(bytes, count), and the room is kept, so nothing allocates.
	template <typename F> void takeMidiOut(F &&f)
	{
		if (m_midiOut.empty())
			return;
		f(m_midiOut.data(), m_midiOut.size());
		m_midiOut.clear();
	}
	bool midiInIdle() const { return m_midiIn.empty() && m_rxLeft <= 0; }

	// The running machine apart from the RAMs (the CPU's registers, the CTC, SIO, LCD, the µC's
	// register file and latches, the board's latches): a session reopens the unit as it was. False
	// from loadState if the bytes aren't this version's.
	std::vector<uint8_t> saveState() const;
	bool loadState(const std::vector<uint8_t> &bytes);
	static constexpr uint32_t kStateVersion = 1;

	// The battery-backed state: CPU RAM, sample RAM (banks 6 and 7, high bytes then low bytes).
	std::vector<uint8_t> &ram() { return m_ram; }
	std::vector<uint8_t> &sampleRam(int bank) { return m_sampleRam[size_t(bank)]; }
	static constexpr size_t kSampleRamSize = kBankWords + kBankWords / 2;

	// Tools.
	Z80 &cpu() { return m_cpu; }
	Ctc &ctc() { flushCtc(); return m_ctc; }
	Sio &sio() { return m_sio; }
	Microcontroller &uc() { return m_uc; }
	uint16_t soundSample(int bank, uint32_t addr) const;
	uint8_t soundByte(int bank, uint32_t addr, bool ms) const;
	uint8_t peekMemory(uint16_t addr) { return read(addr); }
	// Called on every CPU sound-memory access (tools): bank, address, high byte (else low), write, value.
	void (*traceSound)(void *, int bank, uint32_t addr, bool ms, bool write, uint8_t value) = nullptr;
	// Called on every OUT (tools: port logs).
	void (*traceOut)(void *, uint16_t port, uint8_t data) = nullptr;
	void *traceArg = nullptr;

private:
	// Z80::Bus
	uint8_t read(uint16_t addr) override;
	void write(uint16_t addr, uint8_t data) override;
	uint8_t in(uint16_t port) override;
	void out(uint16_t port, uint8_t data) override;
	int irqAck() override;
	void reti() override;

	void bind();
	void runCpu(int clocks);
	void slot(int s);
	void updateIrq();
	void writeSound(uint8_t byte, bool ms);
	uint8_t readSound(bool ms);
	void cpuSoundWait();
	uint16_t sarWord() const;

	std::vector<uint8_t> m_program;
	bool m_cpuRuns = true;
	std::array<std::vector<uint8_t>, 6> m_soundRom;
	// Banks 0 and 1 (the ROMs) as the 12-bit words soundSample makes, worked out once and shared by
	// copies: a slot reads one a channel.
	std::shared_ptr<const std::vector<uint16_t>> m_romWords;
	std::vector<uint8_t> m_logProm;
	std::vector<uint8_t> m_ram;
	std::array<std::vector<uint8_t>, 8> m_sampleRam; // only banks 6 and 7 are fitted

	Z80 m_cpu;
	Ctc m_ctc;
	Sio m_sio;
	Lcd m_lcd;
	Microcontroller m_uc;
	FrameOut m_out;

	int m_clock = 0;   // Z-80 clocks into the frame
	int m_owed = 0;    // clocks the CPU ran past the last slot boundary
	// The CTC ticked lazily: the clocks since it last ran, and how many more bring a timer to zero.
	// It catches up there (the same instruction as ticking it every one) and before the CPU or a
	// state save looks at it. The IRQ line is worked out again only when the CTC or SIO may have
	// changed. Both only save time: the unit runs the same.
	int m_ctcAcc = 0, m_ctcDue = 0;
	bool m_irqDirty = true;
	void flushCtc();
	uint64_t m_frames = 0;

	uint8_t m_latch88 = 0xff, m_leds8C = 0xff, m_leds90 = 0xff;
	std::array<bool, 40> m_keyDown{};
	std::array<bool, 3> m_foot{};
	std::array<double, 8> m_slider{};
	double m_dynamic = 0;
	uint8_t m_adcResult = 0;
	int m_adcInput = 0;

	lemus::ByteFifo m_midiIn;
	double m_rxLeft = 0; // CPU clocks until the MIDI byte on the wire has arrived
	uint8_t m_rxByte = 0;
	bool m_rxBusy = false;
	std::vector<uint8_t> m_midiOut;
	int m_waitClocks = 0;   // -WAIT clocks the current instruction spent
	uint16_t m_sar = 0x800; // the SAR's last conversion
	uint8_t m_nibbleLatch = 0; // IC89: the low nibble of the previous sampled word
};

} // namespace sp12
