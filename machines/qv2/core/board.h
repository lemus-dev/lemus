// The QuadraVerb 2's main board, its digital side (service manual V2.00, sheet 1 of the rev C
// schematic): the 80C31 with its banked EPROM and two battery-backed SRAMs, the LCD, the LED and key
// latches, the data wheel, the footswitches, MIDI, and DSP1 with its delay memory. No JUCE.
//
// Code: the 27C010 (U2), A16 = ROMP, a 74HC74 (U20A, D = DATA0) clocked by the 74HC138's Y4.
// XDATA (docs/firmware.md):
//   0000h-7FFFh  SRAM U1 or U13, P1.5 (RAMP) picks one
//   8010h-801Fh  DSP1's registers (FX-CS: A15 and A4), read and write
//   writes 8000h-800Fh, A4 low: the 74HC138 on A1-A3
//     Y0 8000h  U10, LEDs
//     Y1 8002h  U11, LEDs (bits 0-3) and the key columns (bits 4-7, low to scan)
//     Y2 8004h  the LCD, A0 = RS
//     Y3 8006h  U25, the VU meter LEDs
//     Y4 8008h  ROMP (bit 0)
// Ports: P1.0-P1.3 the key rows, P1.4 the wheel's direction (high: down), P1.5 RAMP, P1.6 ADVANCE
// and P1.7 BYPASS footswitches; P3.0/P3.1 MIDI; P3.2 (INT0) DSP1's 48 kHz; P3.4 (T0) the wheel's
// pulses, counted by TL0; P3.5 the wheel's push switch.
#pragma once

#include "byte_fifo.h"
#include "dsp1.h"
#include "i8031.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace qv2 {

constexpr double kSampleRate = 48000.0;      // the sample VCO, 24.576 MHz / 512
constexpr double kCpuCyclesPerSecond = 1e6;  // 12 MHz / 12
constexpr size_t kRomSize = 0x20000;
constexpr size_t kRamSize = 0x10000;

constexpr int kLcdColumns = 40; // the 2 x 40 backlit LCD

// The LCD's controller, as far as the firmware uses it.
struct Hd44780 {
	uint8_t ddram[128]{};
	uint8_t cgram[64]{};
	int addr = 0;
	bool cgMode = false, incr = true, displayOn = false, twoLine = false;
	Hd44780();
	void write(bool rs, uint8_t v);
	void step(bool up);
	void line(int n, uint8_t out[kLcdColumns]) const;
	std::string text(int n) const; // printable, for logs: custom characters as '#'
};

class Board : private I8031::Bus {
public:
	// The front panel's keys by their matrix position, 4 x column + row (column: U11 bit 4 + c low,
	// row: P1.r), named as printed (docs/firmware.md).
	enum Key {
		kKeyBlockRight = 0, kKeyBlockLeft = 1, kKeyCompare = 2, kKeyProgram = 3, kKeyPageRight = 4, kKeyPageLeft = 5,
		kKeyBypass = 6, kKeyStore = 7, kKeyType = 8, kKeyRouting = 9, kKeyParameter = 10, kKeyMix = 11, kKeyGlobal = 12,
		kKeyName = 13, kKeyMidi = 14, kKeyModulation = 15
	};

	// The 27C010's image (128 KB, not scrambled); false if it isn't a QuadraVerb 2's firmware.
	static bool checkRom(const std::vector<uint8_t> &rom);

	explicit Board(std::vector<uint8_t> rom);
	Board(const Board &) = delete;
	Board &operator=(const Board &) = delete;

	// POWER on: the 80C31 from reset, DSP1 cleared, the SRAM as the battery kept it.
	void powerOn();
	// One word clock: the 80C31 runs to the sample's end (48 kHz on INT0), then DSP1 runs its
	// program. in/out: the converters' 18-bit codes.
	void runSample(int32_t inL, int32_t inR, int32_t &outL, int32_t &outR);
	// Many samples of silence (boot, tools).
	void runSilent(int samples);
	// One word clock with DSP1 held (asleep): the 80C31 runs on.
	void runSampleHeld();

	std::array<uint8_t, kRamSize> &ram() { return m_sram; }
	const Hd44780 &lcd() const { return m_lcd; }
	uint8_t latch(int y) const { return m_latch[size_t(y & 7)]; }
	I8031 &cpu() { return m_cpu; }
	Dsp1 &dsp() { return m_dsp; }
	int romBank() const { return m_bank; }

	void setKey(int k, bool down) { m_keys[size_t(k & 15)] = down; }
	// The data wheel: one detent up (dir > 0) or down; the firmware needs a few ms between detents
	// (its timer 0 interrupt reloads TL0). The push switch.
	void turnWheel(int dir);
	void setWheelPush(bool down) { m_push = down; }
	// 0 ADVANCE (P1.6), 1 BYPASS (P1.7); down: the jack's contact closed.
	void setFootswitch(int which, bool down);

	void midiIn(uint8_t byte) { m_midiIn.push_back(byte); }
	size_t midiInQueued() const { return m_midiIn.size(); } // bytes the UART hasn't taken yet
	// The self-test is on, from its first screen to its last (0059 in the second bank, the screen's number).
	bool selfTest() const { return m_sram[0x8059] == 0x10; }
	// The MIDI bytes sent since the last call, appended to `into` (no allocation once both have room).
	void takeMidiOut(std::vector<uint8_t> &into);
	// The same, for the audio thread: f(bytes, count), and the room is kept, so nothing allocates.
	template <typename F> void takeMidiOutTo(F &&f)
	{
		if (m_midiOut.empty())
			return;
		f(m_midiOut.data(), m_midiOut.size());
		m_midiOut.clear();
	}

private:
	uint8_t xread(uint16_t addr) override;
	void xwrite(uint16_t addr, uint8_t data) override;
	uint8_t portIn(int port) override;
	void portOut(int, uint8_t) override {}
	bool rxd() override;
	bool rxIdle() override;
	void txByte(uint8_t data) override { m_midiOut.push_back(data); }
	void runCpuTo(double cycle);
	void runCpuSample();
	uint8_t *sram(uint16_t addr) { return &m_sram[size_t(((m_cpu.p(1) >> 5) & 1) * 0x8000 + (addr & 0x7fff))]; }

	std::vector<uint8_t> m_rom;
	I8031 m_cpu;
	Dsp1 m_dsp;
	std::array<uint8_t, kRamSize> m_sram{};
	Hd44780 m_lcd;
	std::array<uint8_t, 8> m_latch{};
	int m_bank = 0;
	std::array<bool, 16> m_keys{};
	bool m_wheelDown = false, m_push = false;
	uint8_t m_foot = 0; // bit 0 ADVANCE, bit 1 BYPASS
	bool m_int0 = true;

	lemus::ByteFifo m_midiIn;
	int m_rxBits = 0;
	uint64_t m_rxStart = 0;
	uint8_t m_rxByte = 0;
	std::vector<uint8_t> m_midiOut;

	double m_cycleTarget = 0;
};

} // namespace qv2
