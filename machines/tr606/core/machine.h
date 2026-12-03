#pragma once

#include "lines.h"
#include "ucom43.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace tr606 {

// The TR-606's CPU board (service notes p.2 and p.4): the original uPD650C-128 firmware on the
// uCOM-43 core, the two uPD444C RAMs with their decoder (IC6) and address gate (Q12), the switch
// board's matrix (the 16 step keys, CLEAR, BAR, PATTERN GROUP I/II, and the MODE, PRE SCALE and
// INSTRUMENT switches through their encoding diodes), the step LEDs, the status buffer and gate
// (IC3), and the ports that carry the instrument data and the trigger to the voice board. See
// docs/firmware.md for the map.
class Machine : private ucom43::Bus {
public:
	// MODE (SW4) by its diode code: PP 0, PW 1, TP 2, TW 3 (pattern play and write, track play and
	// write).
	enum class Mode : uint8_t { PatternPlay, PatternWrite, TrackPlay, TrackWrite, Count };
	// The keys outside the step keys, on PH3's column: CLEAR (SW5), BAR (SW7), PATTERN GROUP I/II
	// (SW25).
	enum class Key : uint8_t { Clear, Bar, Group, Count };
	// The status lines, as the status buffer and gate (IC3) puts them on PA while no column is
	// selected (PA0-3 in this order, found by running the firmware: docs/firmware.md): RUN (a level:
	// the RUN/STOP flip-flop or DIN pin 1), TAP (the TAP key or DIN pin 4), INTERNAL (SYNC at OUT:
	// PA2, its use not yet known: the internal clock and DIN both give the firmware 24 clocks a quarter note) and the tempo CLOCK (24 a quarter note).
	enum class Status : uint8_t { Run, Tap, Pa2, Clock, Count };

	static constexpr double kCpuHz = 454545.0;     // T1/IFT1 LC oscillator, 2.2 us (TP-1)
	static constexpr double kCycleHz = kCpuHz / 4; // machine cycles per second
	static constexpr double kIrqSeconds = 0.0018;  // INT clock (TM-1, TP-2)
	static constexpr int kRamNibbles = 2 * 1024;

	Machine();
	bool setRom(const uint8_t *data, size_t size);
	bool romLoaded() const { return m_rom.size() == 2048; }
	void powerOn(); // CPU reset; the RAM is battery backed and kept
	void setIntClock(double seconds) { m_irqSeconds = seconds; }
	// The CPU clock (T1, the IFT coil's LC oscillator, trimmed for 2.2 us at TP-1), in Hz.
	void setCpuClock(double hz) { m_cycleHz = hz / 4; }

	// Panel
	void setStepKey(int step, bool down) { if (step >= 0 && step < 16) m_step[size_t(step)] = down; } // 0-15 = 1-16
	bool stepKey(int step) const { return step >= 0 && step < 16 && m_step[size_t(step)]; }
	void setKey(Key k, bool down) { m_keys[size_t(k)] = down; }
	bool key(Key k) const { return m_keys[size_t(k)]; }
	void setMode(Mode m) { m_mode = m; }
	Mode mode() const { return m_mode; }
	void setInstrument(int position) { m_instrument = position < 0 ? 0 : position > 7 ? 7 : position; } // 0-7 = AC ... CH
	int instrument() const { return m_instrument; }
	void setPrescale(int position) { m_prescale = position < 0 ? 0 : position > 3 ? 3 : position; } // 0-3 = 1-4
	int prescale() const { return m_prescale; }

	// Status inputs, as levels at the gate: true is the active state.
	void setStatus(Status s, bool active) { m_status[size_t(s)] = active; }
	bool status(Status s) const { return m_status[size_t(s)]; }

	// Runs the board for one sample period of `rate`. Returns true if the trigger lines changed in
	// it (stepPulses() or instrumentData()).
	bool tick(double rate);

	// To the voice board: the trigger pulses (rising edges of the trigger port bit) and the
	// instrument data on PE/PF (kBit*).
	unsigned stepPulses() const { return m_pulses; }
	uint16_t instrumentData() const { return m_data; }
	bool triggerLevel() const { return (m_portI & kTriggerBit) != 0; }

	// LED brightness 0-1: the 16 step LEDs, averaged over the multiplex, and PATTERN GROUP I and II.
	float stepLed(int step) const { return step >= 0 && step < 16 ? m_stepLevel[size_t(step)] : 0.0f; }
	float groupLed(int group) const { return group == 0 ? 1.0f - m_groupII : m_groupII; } // 0 = I, 1 = II
	uint16_t stepLedsNow() const { return m_ledNow; }

	// The battery-backed RAM: IC7 then IC8, 1024 nibbles each, by the address pins' lines (the
	// firmware's own address bits, docs/firmware.md).
	const std::array<uint8_t, kRamNibbles> &ram() const { return m_xram; }
	void setRam(const uint8_t *data, size_t n);
	// The factory rhythms (factory.cpp): the owner's manual's sample rhythms, the tracks empty.
	// writeFactoryRhythms puts them in the RAM; factoryRhythms lists them, each step's instrument
	// data in kBit order.
	struct Factory {
		int group, key, scale; // 0-1 = I, II; 0-15 = 1-16; 1-4
		std::vector<uint16_t> steps; // as many as the pattern's last step
	};
	static std::vector<Factory> factoryRhythms();
	void writeFactoryRhythms();
	// The board: the battery-backed RAM, then the CPU and the ports' latches.
	std::vector<uint8_t> saveState() const;
	bool loadState(const std::vector<uint8_t> &data);

	// Tools: the CPU, the ports, the RAM traffic.
	const ucom43::Cpu &cpu() const { return m_cpu; }
	ucom43::Cpu &cpu() { return m_cpu; }
	uint8_t port(int p) const { return m_cpu.portOut(p); }
	long ramWrites() const { return m_ramWrites; }
	// The RAM cell the ports select now (-1: no chip enabled).
	int ramAddress() const;

	// Which PA bit carries each status line (tools can move them: TR606_STATUS=run,tap,internal,clock).
	static const int *statusBits();
	// The port bits for the RAM's /WE, its chip enable and the trigger (PI0, PI1, PI2 by the service
	// notes' p.2 table; TR606_PI=we,ce,trig moves them).
	static int weBit();
	static int ceBit();
	static constexpr uint8_t kTriggerBit = 4;

private:
	uint8_t read(int port) override;
	void write(int port, uint8_t data) override;
	uint8_t columnA(int column) const;
	uint8_t columnB(int column) const;
	void updateLeds(double dt);
	void updateData();

	ucom43::Cpu m_cpu;
	std::vector<uint8_t> m_rom;
	std::array<uint8_t, kRamNibbles> m_xram{};

	std::array<bool, 16> m_step{};
	std::array<bool, size_t(Key::Count)> m_keys{};
	std::array<bool, size_t(Status::Count)> m_status{};
	Mode m_mode = Mode::PatternPlay;
	int m_instrument = 0, m_prescale = 0;

	uint8_t m_portC = 0, m_portD = 0, m_portE = 0, m_portF = 0, m_portG = 0, m_portH = 0xf, m_portI = 1;
	double m_cycleAcc = 0, m_irqAcc = 0;
	double m_irqSeconds = kIrqSeconds;
	double m_cycleHz = kCycleHz;
	unsigned m_pulses = 0;
	uint16_t m_data = 0;
	bool m_changed = false;
	long m_ramWrites = 0;

	uint16_t m_ledNow = 0;
	std::array<float, 16> m_stepOn{}, m_stepLevel{};
	float m_holdPe0 = 0, m_groupII = 0; // Q413's base capacitor C402 (volts), and PATTERN GROUP II's LED
};

} // namespace tr606
