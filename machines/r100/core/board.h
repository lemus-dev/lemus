// The R-100's digital side (service manual p6 CPU board, p7 SY-100, p11 SP-100; MAME r100.cpp; the
// firmware: docs/firmware.md): the M50734SP with its two EPROMs and two battery-backed 8 KB SRAMs,
// the MB63H158 touch sensor scanning the panel, the HD44780 LCD, the LEDs on the CPU's ports, the
// latch at 4300h, MIDI on the CPU's UART, and the PCM chips. No JUCE.
//
// Memory (program space):
//   0000h-3FFFh  SRAM (U11, U12; the CPU's own registers sit at 00DAh-00FFh)
//   4000h-40FFh  the PCM chips' voice registers (writes; core/pcm.h)
//   4100h-41FFh  the touch sensor (reads)
//   4200h-42FFh  the LCD's data latch (RS on P0 bit 3, E on P0 bit 4)
//   4300h-43FFh  a latch (U23, HC374) to the SY-100
//   4400h-7FFFh  U18 (6P13), 8000h-FFFFh U16 (6P14)
// The data space (_DME) maps the cartridge (CS-100) over 0000h-3FFFh.
//
// The touch sensor as the firmware reads it (docs/firmware.md, "Touch sensor"): it scans the panel's
// matrix (SP-100: seven rows from a 74HC138, eight returns KS1-KS4, KT1-KT4) and keeps
//   4180h + row  the row's eight contacts, bit 0 KS1 .. bit 7 KT4, 1 closed
//   4100h + pad  the pad's velocity, 0-127 (127 hardest), from the time between its two contacts
// Every read is made twice by the firmware, the second one used.
#pragma once

#include "hd44780.h"
#include "m50734.h"
#include "pcm.h"
#include "stateio.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace r100 {

constexpr double kCrystal = 16e6;             // Y1; Xin = 8 MHz through an HC74
constexpr double kCpuCycleRate = kCrystal / 8; // bus cycles: 2 MHz
constexpr int kCyclesPerFrame = 64;            // 2 MHz / 31,250 Hz, exactly
constexpr size_t kRamSize = 0x4000;

// The panel's keys and pads as the SP-100's matrix wires them: row * 8 + bit.
enum Key : int {
	// row 0: the pads 1-4, their first contacts (KS1-KS4) and second (KT1-KT4)
	kPadBdA = 0, kPadSdA, kPadHiTomA, kPadMidTomA, kPadBd, kPadSd, kPadHiTom, kPadMidTom,
	// row 1: the pads 5-8
	kPadLoTomA = 8, kPadHhA, kPadRideA, kPadCrashA, kPadLoTom, kPadHh, kPadRide, kPadCrash,
	// row 2: COMMAND SELECT 1-4, each a rocker: its lower half (KS1-KS4), its upper half (KT1-KT4)
	kCmd1Down = 16, kCmd2Down, kCmd3Down, kCmd4Down, kCmd1Up, kCmd2Up, kCmd3Up, kCmd4Up,
	// row 3: COMMAND SELECT 5-8
	kCmd5Down = 24, kCmd6Down, kCmd7Down, kCmd8Down, kCmd5Up, kCmd6Up, kCmd7Up, kCmd8Up,
	// row 4: the keypad 0-7
	kNum0 = 32, kNum1, kNum2, kNum3, kNum4, kNum5, kNum6, kNum7,
	// row 5
	kNum8 = 40, kNum9, kDec, kInc, kTempo, kTiming, kTap,
	// row 6
	kStart = 48, kStop, kGroup, kMulti, kInst, kErase,
	kKeyCount = 56
};
constexpr int kPads = 8; // BD, SD, TOM HI, TOM MID, TOM LO, HH, RIDE, CRASH (the firmware's order)

class Board : private M50734::Bus {
public:
	// program: U18 then U16 (64 KB); sound: U24 (512 KB). Empty program: no firmware (voice mode).
	Board(std::vector<uint8_t> program, std::vector<uint8_t> sound);
	Board(const Board &) = delete;
	Board &operator=(const Board &) = delete;

	bool hasProgram() const { return m_hasProgram; }
	// The firmware's revision from its image ("B", "C"), empty if unknown.
	static std::string revision(const std::vector<uint8_t> &program);

	// POWER on: the CPU from reset, the SRAM as the battery kept it.
	void powerOn();
	// One PCM frame: the CPU's 64 bus cycles, then the ten DAC codes (slot order).
	void runFrame(int32_t out[Pcm::kOutputs]);
	void runFrames(int frames);

	// The panel.
	void setKey(int key, bool down);
	bool key(int key) const { return key >= 0 && key < kKeyCount && (m_rows[size_t(key >> 3)] >> (key & 7)) & 1; }
	// A pad: down with its velocity 0-1 (the time between its contacts as the sensor turns it into
	// 0-127), up releases it.
	void setPad(int pad, bool down, double velocity = 1.0);
	bool pad(int pad) const { return key(pad < 4 ? kPadBd + pad : kPadLoTom + pad - 4); }

	// LEDs: the CPU's port pins as they stand (docs/firmware.md, "LEDs").
	uint8_t portPins(int port) const { return m_ports[size_t(port & 3)]; }
	uint8_t latch4300() const { return m_latch4300; }

	// MIDI: bytes in at MIDI IN; out: what left TxD since the last call.
	void midiIn(uint8_t byte) { m_cpu.rxByte(byte); }
	void takeMidiOut(std::vector<uint8_t> &out)
	{
		out.insert(out.end(), m_midiOut.begin(), m_midiOut.end());
		m_midiOut.clear();
	}
	// The same, for the audio thread: f(bytes, count), and the room is kept, so nothing allocates.
	template <typename F> void takeMidiOutTo(F &&f)
	{
		if (m_midiOut.empty())
			return;
		f(m_midiOut.data(), m_midiOut.size());
		m_midiOut.clear();
	}
	bool midiLoop = false; // MIDI OUT wired to MIDI IN (tools)

	Hd44780 &lcd() { return m_lcd; }
	const Hd44780 &lcd() const { return m_lcd; }
	M50734 &cpu() { return m_cpu; }
	Pcm &pcm() { return m_pcm; }
	const Pcm &pcm() const { return m_pcm; }
	std::array<uint8_t, kRamSize> &ram() { return m_ram; }
	const std::array<uint8_t, kRamSize> &ram() const { return m_ram; }

	// The unit's own SYNC set from outside while its sequencer is stopped, as its SYNC command does (docs/firmware.md, "SYNC"):
	// EXT on MIDI, or INT.
	static constexpr size_t kSyncAddr = 0x00b8;
	bool midiSync() const { return (m_ram[kSyncAddr] & 0x8f) == 0x81; }
	bool ownSync() const { return (m_ram[kSyncAddr] & 0x80) == 0; }
	void setMidiSync(bool on);
	uint8_t program(uint16_t a) const { return m_program[a]; }
	uint64_t frames() const { return m_frames; }

	// Tools: every port write (port, pins) as it happens, if set.
	std::vector<std::array<uint8_t, 2>> *portLog = nullptr;

	// The whole digital side (CPU, RAM, LCD, PCM, panel) as bytes, and back (false: not a state of
	// this build; the unit is left as it was).
	void saveState(std::vector<uint8_t> &out) const;
	bool loadState(const uint8_t *data, size_t size);
	// The SRAM inside a saved state (saveState), or null.
	static const uint8_t *ramIn(const uint8_t *data, size_t size);
	void io(StateIo &s);

private:
	uint8_t read(uint16_t addr) override;
	void write(uint16_t addr, uint8_t data) override;
	uint8_t dmeRead(uint16_t addr) override;
	void dmeWrite(uint16_t addr, uint8_t data) override;
	uint8_t portIn(int port) override;
	void portOut(int port, uint8_t pins) override;
	void txByte(uint8_t data) override;

	std::vector<uint8_t> m_program, m_sound;
	bool m_hasProgram = false;
	M50734 m_cpu;
	Pcm m_pcm;
	Hd44780 m_lcd;
	std::array<uint8_t, kRamSize> m_ram{};
	std::array<uint8_t, 16> m_rows{};      // the sensor's rows
	std::array<uint8_t, kPads> m_velocity{}; // the sensor's pad velocities
	std::array<uint8_t, 4> m_ports{0x20, 0x00, 0x00, 0x02};
	uint8_t m_lcdData = 0, m_latch4300 = 0;
	std::vector<uint8_t> m_midiOut;
	uint64_t m_frames = 0;
	int m_cycleDebt = 0; // cycles run past the last frame's share

	friend class Machine;
};

} // namespace r100
