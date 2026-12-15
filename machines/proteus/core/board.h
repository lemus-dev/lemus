// The Proteus/1 XR's main board as the firmware sees it (SCH 2-5, docs/research.md): the 68000,
// the program EPROMs, the 64 KB battery-backed RAM, the MFP (panel switches, data entry knob,
// MIDI, timers), the LED latch with the LCD's viewing-angle ladder, the LCD module, the volume
// pot's one-shot, the sub-out jacks' plug sensing, and LSI #1 feeding the six DACs.
//
// Memory map (MAME's proteusxr, checked by running the firmware):
//   000000-01FFFF  program (IC37 low bytes, IC38 high bytes)
//   400001         written 0D each pass of the main loop (nothing on SCH 2-5 found for it yet)
//   500009+2v      voice v's output pair and pan (LSI #2)
//   700001/700003  LCD module: instruction, data
//   800000-8003FF  LSI #1, 32 voices x 16 words
//   900001+2n      MFP register n
//   A00000         read: fires the volume pot's one-shot into the MFP's TBI
//   B00001         the LED latch: bits 0-3 MASTER, EDIT, ENTER, MIDI (0 lit), 4-7 the LCD's
//                  viewing-angle ladder
//   C00001         read: sub jacks plugged (bit 0 sub 1 left, 1 sub 1 right, 2 sub 2 left, 3 right)
//   D00001/D00003  factory serial port (ACIA), not fitted to the panel
//   FF0000-FFFFFF  RAM (IC27, IC28: 2 x 32 KB, battery-backed by the DS1210)
#pragma once

#include "cpu.h"
#include "hd44780.h"
#include "lsi.h"
#include "mfp.h"
#include "stateio.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace proteus {

constexpr double kCpuClock = 10e6;      // 40 MHz / 4
constexpr int kCyclesPerSample = 256;   // 10 MHz / 39,062.5 Hz

class Board : public CpuBus {
public:
	// the panel's switches, as GPIP bits
	enum Key { kMaster = 0, kEdit = 1, kCursor = 2, kEnter = 3 };

	Board();
	~Board() override;

	// the two program EPROMs (64 KB each) and the wave ROMs (2 M words, in the chip's order)
	void setRoms(const uint8_t *low, const uint8_t *high, std::vector<int16_t> waves);
	// the LCD module's character ROM (hd44780_a00.bin, 4 KB)
	void setFont(const uint8_t *font);
	// power on: everything resets, the RAM keeps what the battery kept; keys held now are held
	// from reset (MASTER + EDIT: the diagnostics)
	void powerOn();
	// one output sample: the CPU runs its 256 cycles, then LSI #1 makes the six DAC words
	void runSample(int16_t out[Lsi::kOutputs]);
	// run the CPU for whole samples with the sound discarded (boot, tools)
	void runSamples(int n);

	// MIDI IN: a whole byte arrives at the USART now; ready = the last one has been read
	void midiIn(uint8_t b) { m_mfp.receive(b, m_cpu.clock()); updateIrq(); }
	bool midiInReady() const { return !m_mfp.rxFull(); }
	std::function<void(uint8_t)> onMidiOut;

	// the panel
	void setKey(Key k, bool down);
	bool keyDown(Key k) const { return (m_keys >> k) & 1; }
	void turnKnob(int detents) { m_knobPending += detents; }
	void setVolume(double v) { m_volume = v < 0 ? 0 : v > 1 ? 1 : v; }   // the pot, 0-1 (fully clockwise 1)
	void setSubJacks(bool sub1, bool sub2) { m_jacks = uint8_t((sub1 ? 0x03 : 0) | (sub2 ? 0x0c : 0)); }

	// the LED latch: bit 0 MASTER, 1 EDIT, 2 ENTER, 3 MIDI (lit = 1); the viewing angle -8..+7
	uint8_t leds() const;
	// the LEDs lit at any moment since the last call: the firmware lights MIDI for 1-3 ms a message
	uint8_t takeLedsLit() { return uint8_t(std::exchange(m_ledsLit, uint8_t(0)) | leds()); }
	int viewingAngle() const;
	Hd44780 &lcd() { return m_lcd; }
	const Hd44780 &lcd() const { return m_lcd; }
	Lsi &lsi() { return m_lsi; }
	const Lsi &lsi() const { return m_lsi; }
	Cpu &cpu() { return m_cpu; }
	Mfp &mfp() { return m_mfp; }
	uint8_t latch400() const { return m_latch400; }
	uint8_t latchB00() const { return m_latchB00; }

	std::array<uint8_t, 0x10000> ram{};   // battery-backed: the session keeps it

	// tools: every access outside the ROM and RAM
	std::function<void(bool write, uint32_t addr, uint16_t v, int size)> onAccess;

	void serialize(StateIo &io);

	// CpuBus
	uint8_t read8(uint32_t a) override;
	uint16_t read16(uint32_t a) override;
	void write8(uint32_t a, uint8_t v) override;
	void write16(uint32_t a, uint16_t v) override;
	int vector(int level) override;

private:
	void updateIrq() { m_cpu.setIpl(m_mfp.irq() ? 1 : 0); }
	void runTo(int64_t target);
	void stepPanel();
	void advanceLcd();
	uint8_t gpip() const;
	uint8_t ioRead8(uint32_t a);
	void ioWrite8(uint32_t a, uint8_t v);

	Cpu m_cpu;
	Mfp m_mfp;
	Hd44780 m_lcd;
	Lsi m_lsi;
	std::vector<uint8_t> m_rom;   // 128 KB, big-endian words
	std::array<uint8_t, 4096> m_font{};
	uint8_t m_latch400 = 0, m_latchB00 = 0;
	uint8_t m_ledsLit = 0;        // for the panel only (takeLedsLit): not in the state
	uint8_t m_keys = 0;           // held keys (bit = Key)
	uint8_t m_jacks = 0;
	double m_volume = 1.0;
	int64_t m_sampleCycle = 0;    // CPU cycle the next output sample is due at
	int64_t m_pulseEnd = -1;      // the volume one-shot's end (CPU cycle), -1 idle
	int64_t m_lcdCycle = 0;       // CPU cycle the LCD's clock is at
	double m_lcdFrac = 0;
	// the data entry knob: detents waiting, its phase lines, the debounce one-shot
	int m_knobPending = 0;
	int m_knobState = 0;          // 0 idle, then the steps of one detent
	int m_knobTimer = 0;          // samples left in this step
	bool m_phaseA = true, m_phaseB = true, m_oneShot = true;   // GP6 (-REB), GP5, GP4 (-DBREB): high = idle
	int m_oneShotLeft = 0;        // samples left in the debounce pulse
};

} // namespace proteus
