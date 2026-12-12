// The Pro-One's CPU board as the Intel 8021 (U113) sees it (docs/circuit/cpu.md): the 37-key
// matrix on P00-P04 (row strobes) and P10-P17 (columns), the switch row read with P21 low, the
// AD558 DAC (U112) on P00-P05 latched by P20, GATE on P22, TRIG on P23, and the clock on T1. The
// firmware (core/firmware.h, ours; a real 1-039 one day) sees the unit only through this.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace proone {

class Board {
public:
	static constexpr int kKeys = 37; // C0 to C3
	static constexpr int kRows = 5;  // C0-G0, G#0-D#1, E1-B1, C2-G2, G#2-C3

	// The switch row (P21 low): the bits the firmware reads, active low on the port. Which column
	// each switch is on: docs/circuit/cpu.md.
	enum SwitchBit : uint8_t {
		kSeq1 = 1 << 0,
		kSeq2 = 1 << 1,
		kArpUp = 1 << 2,
		kArpUpDown = 1 << 3,
		kRetrig = 1 << 4,
		kRecord = 1 << 5,
		kD103 = 1 << 7, // the optional diode that makes the arpeggio DOWN only (TM100A 2-11)
	};

	// The CPU's reset (power-off, power-on). The keys are the keyboard's contacts, not the CPU's:
	// a key held through POWER is down when the firmware starts.
	void reset()
	{
		m_switches = 0;
		m_dac = 0;
		m_gate = m_trig = false;
	}

	// The keyboard: key 0 is C0, 36 is C3.
	void setKey(int k, bool down)
	{
		if (k >= 0 && k < kKeys)
			m_keys[size_t(k)] = down;
	}
	bool key(int k) const { return k >= 0 && k < kKeys && m_keys[size_t(k)]; }
	void setSwitches(uint8_t bits) { m_switches = bits; }

	// P1 with row r strobed (its P0 line low): a key down pulls its column low through its diode;
	// the internal pull-ups hold the rest high. Holding D0 reads FBh on row 0 (TM100A 2-11).
	uint8_t readRow(int r) const
	{
		uint8_t v = 0xff;
		for (int c = 0; c < 8; ++c) {
			const int k = r * 8 + c;
			if (k < kKeys && m_keys[size_t(k)])
				v = uint8_t(v & ~(1u << c));
		}
		return v;
	}
	// P1 with P21 low: the closed switches pull their bits low.
	uint8_t readSwitches() const { return uint8_t(~m_switches); }

	// Outputs: the DAC's code as latched (P00-P05 into DB2-DB7 on P20's rising edge), GATE (P22)
	// and TRIG (P23, high while the firmware pulses it).
	void latchDac(int code)
	{
		m_dac = code & 63;
		++m_dacWrites;
	}
	int dacWrites() const { return m_dacWrites; } // tests: the DAC is written only on a change
	int dac() const { return m_dac; }
	void setGate(bool on) { m_gate = on; }
	bool gate() const { return m_gate; }
	void setTrig(bool on) { m_trig = on; }
	bool trig() const { return m_trig; }

	// T1: the clock through U114 (the LFO's square, GATE/CLK IN, or -AGATE), as the voice puts it.
	void setT1(bool level) { m_t1 = level; }
	bool t1() const { return m_t1; }

private:
	std::array<bool, kKeys> m_keys{};
	uint8_t m_switches = 0;
	int m_dac = 0, m_dacWrites = 0;
	bool m_gate = false, m_trig = false, m_t1 = false;
};

} // namespace proone
