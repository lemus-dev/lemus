// license:BSD-3-Clause
// copyright-holders:Tony La Porta
/**************************************************************************

    Texas Instruments TMS320C1x DSP Emulator

    Copyright Tony La Porta

**************************************************************************/
// Ported from MAME (src/devices/cpu/tms320c1x, the TMS32010 only). MAME's licence and copyright
// notice are kept above; the licence text is in tms32010.cpp. Changes for Lemus: the device
// framework is replaced by plain members (a Bus for the I/O ports and the BIO pin, the program
// memory as the H3000's PEL wires it); one instruction per step(); every branch takes 2 cycles, as
// the TMS32010 data manual lists them (MAME counts a branch not taken as 1).
#pragma once

#include <cstdint>

namespace h3000 {

class Tms32010 {
public:
	struct Bus {
		virtual ~Bus() = default;
		virtual uint16_t in(int port) = 0;           // IN: the global bus read port (0-7)
		virtual void out(int port, uint16_t v) = 0;  // OUT
		virtual bool bioLow() = 0;                   // the BIO pin, low (BIOZ branches)
	};

	// A PEL's program space (sheet 5): the 32-word boot PROM pair on PA0-PA4 below 800h (PA11 low,
	// so it repeats up to 7FFh), the 2K-word RAM (U111/U112, CE1* = PA11 inverted) from 800h.
	static constexpr int kProgramWords = 4096;
	static constexpr int kBootWords = 32;

	explicit Tms32010(Bus &bus) : m_bus(&bus) {}
	void setBootRom(const uint16_t words[kBootWords]);
	void reset();
	// Runs one instruction (or takes the interrupt); returns its cycles. Site: which copy of the
	// dispatch runs it (the board gives each PEL its own, so each indirect branch follows one
	// program's stream: 0-2).
	template <int Site> int stepAt();
	int step() { return stepAt<0>(); }
	// INT: latched on the falling edge, as MAME does (a pending interrupt can't be cleared).
	void setInt(bool asserted);

	uint16_t pc() const { return m_pc; }
	uint32_t acc() const { return m_acc; }
	uint16_t data(int a) const { return m_dmem[a & 0xff]; }
	uint16_t *program() { return m_prog; }
	const uint16_t *program() const { return m_prog; }
	// The processor's state, both ways (Io: core/stateio.h): the program RAM (and the boot PROM's
	// copy below it), the data RAM and the registers.
	template <class Io> void serialize(Io &io)
	{
		io.all(m_prog, m_dmem, m_pc, m_str, m_treg, m_acc, m_preg, m_alu, m_oldAcc, m_ar, m_stack, m_op, m_memAccess,
		       m_intPending, m_intLine);
	}

private:
	uint16_t rdData(int a) const { return a < 0x90 ? m_dmem[a] : 0; }
	void wrData(int a, uint16_t v)
	{
		if (a < 0x90)
			m_dmem[a] = v;
	}
	int arp() const { return (m_str >> 8) & 1; }
	int dpBase() const { return (m_str & 1) << 7; }
	void setFlag(uint16_t f) { m_str |= f; m_str |= 0x1efe; }
	void clrFlag(uint16_t f) { m_str &= uint16_t(~f); m_str |= 0x1efe; }
	void updateAr();
	void updateArp();
	uint32_t getData(int shift, bool signExt);
	void putData(uint16_t v);
	void addOverflow(uint32_t addval);
	void subOverflow(uint32_t subval);
	uint16_t pop();
	void push(uint16_t v);
	int takeInterrupt();
	template <int Site> int exec7f();

	Bus *m_bus;
	uint16_t m_prog[kProgramWords]{};
	uint16_t m_dmem[256]{};
	uint16_t m_pc = 0, m_str = 0x7efe, m_treg = 0;
	uint32_t m_acc = 0, m_preg = 0, m_alu = 0, m_oldAcc = 0;
	uint16_t m_ar[2]{};
	uint16_t m_stack[4]{};
	uint16_t m_op = 0;
	int m_memAccess = 0;
	bool m_intPending = false, m_intLine = false;
};

} // namespace h3000
