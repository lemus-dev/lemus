// The HR-16's main board (AQ revision), its digital side: the 80C31 with its EPROM and the 32 KB
// battery-backed SRAM, the HD44780 LCD, the LED latch, the key matrix with the pads, the
// successive-approximation reads of the data slider and the pads' piezo, MIDI, and the DM3AG. No
// JUCE. The HR-16 and the HR-16:B are this board with other ROMs.
//
// Code: 0000h-7FFFh the 27C256 (U11), its A0-A7 wired in reverse order (as on the QuadraVerb);
// the firmware reads it descrambled.
// XDATA (service manual 3.2 and the firmware, docs/firmware.md):
//   8000h-FFFFh  SRAM (U12), selected by A15
//   reads below 8000h: the key matrix's rows (U22)
//   writes below 8000h go to the latches on A1-A3:
//     0000h DM3AG STRES, 0002h DM3AG STB (a command byte), 0004h the LEDs (U23), 0006h/0007h the
//     LCD (A0 = RS), 0008h the key matrix's columns (U14)
// P1: an 8-bit DAC for the slider's and the piezo's reads (service manual 5.2); P3.4 the slider's
// comparator, P3.5 the piezo's; P3.0/P3.1 MIDI; P3.2 tape out, P3.3 tape in.
#pragma once

#include "byte_fifo.h"
#include "dm3ag.h"
#include "i8031.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace hr16 {

constexpr double kCrystal = 12e6;  // Z1, the 80C31's clock: 1 MHz machine cycles
constexpr double kAsicClock = 6e6; // the DM3AG's CLOCK (service manual 4.0); its frame: dm3ag.h
constexpr size_t kProgramSize = 0x8000;
constexpr size_t kRamSize = 0x8000;

// The LCD's controller (2 x 16), as far as the firmware uses it.
struct Hd44780 {
	uint8_t ddram[128]{};
	uint8_t cgram[64]{};
	int addr = 0;
	bool cgMode = false, incr = true, displayOn = false, cursorOn = false, blinkOn = false;
	void write(bool rs, uint8_t v);
	void reset();
	// One of the two 16-character lines as character codes.
	void line(int n, uint8_t out[16]) const;
	std::string text(int n) const; // printable, for logs: custom characters as '#'
	// The cursor's position on the screen (0-15 line 1, 16-31 line 2), -1 off or not on screen.
	int cursor() const;
};

// The panel keys as the matrix wires them: key = column * 8 + row (U14's columns 0-3). The pads are
// columns 4 and 5 (Pad below).
enum Key : int {
	kCopy, kOffset, kSwing, kQuant, kLength, kPatt, kMidiUtil, kTempo,
	kDelete, kInsert, kSong, kNum1, kNum2, kNum3, kNum4, kNum5,
	kErase, kTape, kFill, kNum6, kNum7, kNum8, kNum9, kNum0,
	kPlay, kStop, kRecord, kMinus, kPlus, kVoice, kTune, kMix,
	kKeyCount
};

// The pads in the firmware's drum order (pattern data, the MIDI note table, the voice records).
enum Pad : int {
	kKick, kSnare, kClosedHat, kMidHat, kOpenHat, kClaps, kPerc3, kPerc4,
	kTom1, kTom2, kTom3, kTom4, kRide, kCrash, kPerc1, kPerc2,
	kPadCount
};

// The LED latch's bits (active low). Bit 0 lights PATT when high, SONG when low.
enum Led : int { kLedPattSong, kLedPlay, kLedRecord, kLedVoice, kLedTune, kLedMix, kLedTempo, kLedMidi };

class Board : private I8031::Bus {
public:
	// The 27C256's image as read from the chip (A0-A7 reversed) or descrambled; false if it isn't an
	// HR-16's firmware. `rom` comes back descrambled.
	static bool prepareRom(std::vector<uint8_t> &rom);
	// Whether the firmware is the HR-16:B's (its banner says so).
	static bool isHr16b(const std::vector<uint8_t> &descrambled);
	// The firmware's version as its power-on screen prints it ("1.09", "2.00"), empty if unknown.
	static std::string firmwareVersion(const std::vector<uint8_t> &descrambled);

	// rom: descrambled (prepareRom), or empty: no firmware (voice mode). sound: U16 then U15 (1 MB).
	Board(std::vector<uint8_t> rom, std::vector<uint8_t> sound);
	Board(const Board &) = delete;
	Board &operator=(const Board &) = delete;

	bool hasProgram() const { return m_hasProgram; }

	// The POWER switch on: the 80C31 from reset, the SRAM as the battery kept it.
	void powerOn();
	// One DM3AG frame: the 80C31's share of machine cycles, then the chip's four output codes.
	void runFrame(int32_t out[Dm3ag::kOutputs]);
	// The 80C31 alone for `frames` frames (tools: boots), the chip running too, its output dropped.
	void runFrames(int frames);

	std::array<uint8_t, kRamSize> &ram() { return m_sram; }
	const std::array<uint8_t, kRamSize> &ram() const { return m_sram; }
	const Hd44780 &lcd() const { return m_lcd; }
	uint8_t leds() const { return m_leds; }
	bool ledLit(int led) const;
	I8031 &cpu() { return m_cpu; }
	Dm3ag &dm3ag() { return m_dm3ag; }
	const Dm3ag &dm3ag() const { return m_dm3ag; }
	uint8_t program(uint16_t a) const { return a < m_rom.size() ? m_rom[a] : 0xff; }
	// Where the CPU's own RAM has the ticks left of the beat (96 to 1), then the beat and the pattern's last one plus 1, two bytes of
	// BCD each: 56h in v2.00, 50h before it.
	int counters() const { return m_counters; }

	// The panel.
	void setKey(int key, bool down);
	bool key(int key) const;
	// A pad: down with the piezo's peak for velocity 0-1 (what the firmware reads once it sees the
	// switch closed); up releases it.
	void setPad(int pad, bool down, double velocity = 1.0);
	bool pad(int pad) const;
	// The data slider, 0 bottom .. 1 top. Its knob travels there at a hand's speed (a full stroke in
	// about 50 ms): the firmware ignores a reading that jumps too far from the last one.
	void setSlider(double position);
	double slider() const { return m_slider; }
	// The rear's START/STOP footswitch jack (tip to sleeve: closed).
	void setFootswitch(bool closed);
	// The tape jacks: TAPE OUT's level (P3.2), and TAPE IN as the threshold detector hands it to P3.3
	// (INT1). Loopback (tools, the self test): TAPE OUT wired to TAPE IN.
	bool tapeOut() const { return (m_p3Out & 0x04) != 0; }
	void setTapeIn(bool level);
	bool midiLoop = false;
	int tapeLoop = 0; // 0 off, 1 TAPE OUT into TAPE IN, 2 the same inverted (tools)
	// Tools: a switch in the matrix by column (0-7) and row (0-7).
	void setMatrix(int column, int row, bool closed);

	// MIDI in, as bytes on the serial line at 31,250 baud; out, as the UART sends them.
	void midiIn(uint8_t byte) { m_midiIn.push_back(byte); }
	bool midiInIdle() const { return m_rxBits == 0 && m_midiIn.empty(); }
	std::vector<uint8_t> takeMidiOut();
	// The same, for the audio thread: f(bytes, count), and the room is kept, so nothing allocates.
	template <typename F> void takeMidiOut(F &&f)
	{
		if (m_midiOut.empty())
			return;
		f(m_midiOut.data(), m_midiOut.size());
		m_midiOut.clear();
	}

	// Tools: every write below 8000h (address, data) since the last call.
	struct IoWrite {
		uint16_t addr;
		uint8_t data;
		uint64_t cycle;
	};
	bool logIo = false;
	std::vector<IoWrite> takeIoLog();

	// The whole board as it stands (CPU, SRAM, LCD, chip, panel), and back.
	void saveState(std::vector<uint8_t> &into) const;
	bool loadState(const uint8_t *data, size_t size);
	static size_t stateSize();
	// The SRAM inside a saved state (saveState), or null.
	static const uint8_t *ramIn(const std::vector<uint8_t> &state);

private:
	uint8_t xread(uint16_t addr) override;
	void xwrite(uint16_t addr, uint8_t data) override;
	uint8_t portIn(int port) override;
	void portOut(int port, uint8_t data) override;
	bool rxd() override;
	bool rxIdle() override;
	void txByte(uint8_t data) override
	{
		if (midiLoop)
			m_midiIn.push_back(data);
		else
			m_midiOut.push_back(data);
	}

	std::vector<uint8_t> m_rom; // 64 KB: the EPROM mirrored (A15 is not decoded for code)
	std::vector<uint8_t> m_sound;
	bool m_hasProgram = false;
	int m_counters = 0x56;
	lemus::ByteFifo m_midiIn;
	std::vector<uint8_t> m_midiOut;
	std::vector<IoWrite> m_ioLog;

	// The board's state (saveState): plain data.
	I8031 m_cpu;
	Dm3ag m_dm3ag;
	std::array<uint8_t, kRamSize> m_sram{};
	Hd44780 m_lcd;
	uint8_t m_leds = 0xff, m_columns = 0xff;
	std::array<uint8_t, 8> m_matrix{}; // rows closed, by column (0-3 keys, 4-5 pads, 6 the footswitch)
	uint8_t m_sliderCode = 128, m_piezoCode = 0xff; // what the comparators compare P1 with
	uint8_t m_sliderTarget = 128;
	int m_sliderClock = 0;
	double m_slider = 0.5;
	bool m_footswitch = false;
	uint8_t m_p3Out = 0xff;
	bool m_tapeIn = true;
	int m_frameCycles = 0; // machine cycles owed, in sixths (a frame is 127/6 machine cycles)
	uint64_t m_cycleTarget = 0;
	// the serial line: the byte on the wire (start, 8 data, stop: 32 cycles a bit)
	int m_rxBits = 0;
	uint64_t m_rxStart = 0;
	uint8_t m_rxByte = 0;
};

} // namespace hr16
