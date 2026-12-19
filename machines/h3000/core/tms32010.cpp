// license:BSD-3-Clause
// copyright-holders:Tony La Porta
/**************************************************************************

    Texas Instruments TMS320C1x DSP Emulator

    Copyright Tony La Porta

    Notes:
    * The term 'DMA' within this document, is in reference to Direct
      Memory Addressing, and NOT the usual term of Direct Memory Access.
    * This is a word based microcontroller, with addressing architecture
      based on the Harvard addressing scheme.

**************************************************************************/
// Redistribution and use in source and binary forms, with or without modification, are permitted
// provided that the following conditions are met:
// 1. Redistributions of source code must retain the above copyright notice, this list of
//    conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright notice, this list of
//    conditions and the following disclaimer in the documentation and/or other materials provided
//    with the distribution.
// 3. Neither the name of the copyright holder nor the names of its contributors may be used to
//    endorse or promote products derived from this software without specific prior written
//    permission.
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR
// IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND
// FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
// IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
// OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Ported from MAME (src/devices/cpu/tms320c1x/tms320c1x.cpp); see tms32010.h for what changed.
#include "tms32010.h"

namespace h3000 {

namespace {
constexpr uint16_t kOv = 0x8000, kOvm = 0x4000, kIntm = 0x2000, kArp = 0x0100, kDp = 0x0001;
inline uint16_t lo(uint32_t v) { return uint16_t(v); }
inline uint16_t hi(uint32_t v) { return uint16_t(v >> 16); }
inline uint32_t withLo(uint32_t v, uint16_t l) { return (v & 0xffff0000u) | l; }
inline uint32_t withHi(uint32_t v, uint16_t h) { return (v & 0xffffu) | (uint32_t(h) << 16); }
} // namespace

void Tms32010::setBootRom(const uint16_t words[kBootWords])
{
	for (int a = 0; a < 0x800; ++a)
		m_prog[a] = words[a & (kBootWords - 1)];
}

void Tms32010::reset()
{
	m_pc = 0;
	m_acc = 0;
	m_intPending = false;
	m_str = 0;
	clrFlag(kOv | kArp | kDp);
	setFlag(kOvm | kIntm);
}

void Tms32010::setInt(bool asserted)
{
	if (asserted && !m_intLine)
		m_intPending = true;
	m_intLine = asserted;
}

void Tms32010::addOverflow(uint32_t addval)
{
	if (int32_t(~(m_oldAcc ^ addval) & (m_oldAcc ^ m_acc)) < 0) {
		setFlag(kOv);
		if (m_str & kOvm)
			m_acc = int32_t(m_oldAcc) < 0 ? 0x80000000u : 0x7fffffffu;
	}
}

void Tms32010::subOverflow(uint32_t subval)
{
	if (int32_t((m_oldAcc ^ subval) & (m_oldAcc ^ m_acc)) < 0) {
		setFlag(kOv);
		if (m_str & kOvm)
			m_acc = int32_t(m_oldAcc) < 0 ? 0x80000000u : 0x7fffffffu;
	}
}

uint16_t Tms32010::pop()
{
	const uint16_t v = m_stack[3];
	m_stack[3] = m_stack[2];
	m_stack[2] = m_stack[1];
	m_stack[1] = m_stack[0];
	return v & 0x0fff;
}

void Tms32010::push(uint16_t v)
{
	m_stack[0] = m_stack[1];
	m_stack[1] = m_stack[2];
	m_stack[2] = m_stack[3];
	m_stack[3] = v & 0x0fff;
}

void Tms32010::updateAr()
{
	if (m_op & 0x30) {
		uint16_t t = m_ar[arp()];
		if (m_op & 0x20)
			++t;
		if (m_op & 0x10)
			--t;
		m_ar[arp()] = uint16_t((m_ar[arp()] & 0xfe00) | (t & 0x01ff));
	}
}

void Tms32010::updateArp()
{
	if (~m_op & 0x08) {
		if (m_op & 0x01)
			setFlag(kArp);
		else
			clrFlag(kArp);
	}
}

uint32_t Tms32010::getData(int shift, bool signExt)
{
	m_memAccess = (m_op & 0x80) ? (m_ar[arp()] & 0xff) : (dpBase() | (m_op & 0x7f));
	uint32_t v = rdData(m_memAccess);
	if (signExt)
		v = uint32_t(int32_t(int16_t(v)));
	v <<= shift;
	if (m_op & 0x80) {
		updateAr();
		updateArp();
	}
	m_alu = v;
	return v;
}

void Tms32010::putData(uint16_t v)
{
	m_memAccess = (m_op & 0x80) ? (m_ar[arp()] & 0xff) : (dpBase() | (m_op & 0x7f));
	if (m_op & 0x80) {
		updateAr();
		updateArp();
	}
	wrData(m_memAccess, v);
}

int Tms32010::takeInterrupt()
{
	m_intPending = false;
	setFlag(kIntm);
	push(m_pc);
	m_pc = 0x0002;
	return 3;
}

template <int Site> int Tms32010::exec7f()
{
	switch (m_op & 0x1f) {
	case 0x00: return 1; // NOP
	case 0x01: setFlag(kIntm); return 1; // DINT
	case 0x02: clrFlag(kIntm); return 1; // EINT
	case 0x08: // ABS
		if (int32_t(m_acc) < 0) {
			m_acc = uint32_t(-int64_t(int32_t(m_acc)));
			if ((m_str & kOvm) && m_acc == 0x80000000u)
				--m_acc;
		}
		return 1;
	case 0x09: m_acc = 0; return 1; // ZAC
	case 0x0a: clrFlag(kOvm); return 1; // ROVM
	case 0x0b: setFlag(kOvm); return 1; // SOVM
	case 0x0c: push(m_pc); m_pc = lo(m_acc) & 0x0fff; return 2; // CALA
	case 0x0d: m_pc = pop(); return 2; // RET
	case 0x0e: m_acc = m_preg; return 1; // PAC
	case 0x0f: m_oldAcc = m_acc; m_acc += m_preg; addOverflow(m_preg); return 1; // APAC
	case 0x10: m_oldAcc = m_acc; m_acc -= m_preg; subOverflow(m_preg); return 1; // SPAC
	case 0x1c: push(lo(m_acc)); return 2; // PUSH
	case 0x1d: m_acc = pop(); return 2; // POP
	default: return 1; // illegal
	}
}

template <int Site> int Tms32010::stepAt()
{
	if (m_intPending && !(m_str & kIntm)) {
		// Not after MPY, MPYK or EINT (MAME).
		const int h = m_op >> 8;
		if (h != 0x6d && (h & 0xe0) != 0x80 && m_op != 0x7f82)
			return takeInterrupt();
	}

	m_op = m_prog[m_pc & 0x0fff];
	m_pc = (m_pc + 1) & 0x0fff;
	const int h = m_op >> 8;

	auto branch = [this](bool cond) {
		if (cond)
			m_pc = m_prog[m_pc & 0x0fff] & 0x0fff;
		else
			m_pc = (m_pc + 1) & 0x0fff;
		return 2;
	};

	switch (h) {
	case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07:
	case 0x08: case 0x09: case 0x0a: case 0x0b: case 0x0c: case 0x0d: case 0x0e: case 0x0f: // ADD
		m_oldAcc = m_acc;
		getData(h & 0x0f, true);
		m_acc += m_alu;
		addOverflow(m_alu);
		return 1;
	case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
	case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c: case 0x1d: case 0x1e: case 0x1f: // SUB
		m_oldAcc = m_acc;
		getData(h & 0x0f, true);
		m_acc -= m_alu;
		subOverflow(m_alu);
		return 1;
	case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
	case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c: case 0x2d: case 0x2e: case 0x2f: // LAC
		m_acc = getData(h & 0x0f, true);
		return 1;
	case 0x30: case 0x31: { // SAR: the register as it is after the address update, as MAME has it
		m_memAccess = (m_op & 0x80) ? (m_ar[arp()] & 0xff) : (dpBase() | (m_op & 0x7f));
		if (m_op & 0x80) {
			updateAr();
			updateArp();
		}
		wrData(m_memAccess, m_ar[h & 1]);
		return 1;
	}
	case 0x38: m_ar[0] = lo(getData(0, false)); return 1; // LAR
	case 0x39: m_ar[1] = lo(getData(0, false)); return 1;
	case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47: { // IN
		const uint16_t v = m_bus->in(h & 7);
		m_alu = withLo(m_alu, v);
		putData(v);
		return 2;
	}
	case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f: // OUT
		getData(0, false);
		m_bus->out(h & 7, lo(m_alu));
		return 2;
	case 0x50: putData(lo(m_acc)); return 1; // SACL
	case 0x58: case 0x59: case 0x5a: case 0x5b: case 0x5c: case 0x5d: case 0x5e: case 0x5f: // SACH
		m_alu = m_acc << (h & 7);
		putData(hi(m_alu));
		return 1;
	case 0x60: { // ADDH
		m_oldAcc = m_acc;
		getData(0, false);
		m_acc = withHi(m_acc, uint16_t(hi(m_acc) + lo(m_alu)));
		if (int16_t(~(hi(m_oldAcc) ^ lo(m_alu)) & (hi(m_oldAcc) ^ hi(m_acc))) < 0) {
			setFlag(kOv);
			if (m_str & kOvm)
				m_acc = withHi(m_acc, int16_t(hi(m_oldAcc)) < 0 ? 0x8000 : 0x7fff);
		}
		return 1;
	}
	case 0x61: m_oldAcc = m_acc; getData(0, false); m_acc += m_alu; addOverflow(m_alu); return 1; // ADDS
	case 0x62: m_oldAcc = m_acc; getData(16, false); m_acc -= m_alu; subOverflow(m_alu); return 1; // SUBH
	case 0x63: m_oldAcc = m_acc; getData(0, false); m_acc -= m_alu; subOverflow(m_alu); return 1; // SUBS
	case 0x64: { // SUBC
		m_oldAcc = m_acc;
		getData(15, false);
		m_alu = uint32_t(int32_t(m_acc) - int32_t(m_alu));
		if (int32_t((m_oldAcc ^ m_alu) & (m_oldAcc ^ m_acc)) < 0)
			setFlag(kOv);
		if (int32_t(m_alu) >= 0)
			m_acc = (m_alu << 1) + 1;
		else
			m_acc = m_acc << 1;
		return 1;
	}
	case 0x65: getData(0, false); m_acc = uint32_t(lo(m_alu)) << 16; return 1; // ZALH
	case 0x66: getData(0, false); m_acc = lo(m_alu); return 1; // ZALS
	case 0x67: // TBLR
		m_alu = m_prog[lo(m_acc) & 0x0fff];
		putData(lo(m_alu));
		m_stack[0] = m_stack[1];
		return 3;
	case 0x68: // LARP / MAR
		if (m_op & 0x80) {
			updateAr();
			updateArp();
		}
		return 1;
	case 0x69: getData(0, false); wrData(m_memAccess + 1, lo(m_alu)); return 1; // DMOV
	case 0x6a: m_treg = lo(getData(0, false)); return 1; // LT
	case 0x6b: // LTD
		m_oldAcc = m_acc;
		getData(0, false);
		m_treg = lo(m_alu);
		wrData(m_memAccess + 1, lo(m_alu));
		m_acc += m_preg;
		addOverflow(m_preg);
		return 1;
	case 0x6c: // LTA
		m_oldAcc = m_acc;
		getData(0, false);
		m_treg = lo(m_alu);
		m_acc += m_preg;
		addOverflow(m_preg);
		return 1;
	case 0x6d: // MPY
		getData(0, false);
		m_preg = uint32_t(int32_t(int16_t(lo(m_alu))) * int32_t(int16_t(m_treg)));
		if (m_preg == 0x40000000u)
			m_preg = 0xc0000000u;
		return 1;
	case 0x6e: if (m_op & 1) setFlag(kDp); else clrFlag(kDp); return 1; // LDPK
	case 0x6f: getData(0, false); if (m_alu & 1) setFlag(kDp); else clrFlag(kDp); return 1; // LDP
	case 0x70: m_ar[0] = m_op & 0xff; return 1; // LARK
	case 0x71: m_ar[1] = m_op & 0xff; return 1;
	case 0x78: getData(0, false); m_acc = withLo(m_acc, lo(m_acc) ^ lo(m_alu)); return 1; // XOR
	case 0x79: getData(0, false); m_acc &= m_alu; return 1; // AND
	case 0x7a: getData(0, false); m_acc = withLo(m_acc, lo(m_acc) | lo(m_alu)); return 1; // OR
	case 0x7b: { // LST
		if (m_op & 0x80)
			m_op |= 0x08; // no next-ARP in indirect mode
		getData(0, false);
		const uint16_t v = uint16_t(lo(m_alu) & ~kIntm);
		m_str &= kIntm;
		m_str |= v;
		m_str |= 0x1efe;
		return 1;
	}
	case 0x7c: { // SST: direct addressing always on page 1
		m_memAccess = (m_op & 0x80) ? (m_ar[arp()] & 0xff) : (0x80 | (m_op & 0xff));
		if (m_op & 0x80)
			updateAr();
		wrData(m_memAccess, m_str);
		return 1;
	}
	case 0x7d: { // TBLW: the RAM answers from 800h (PA11 high)
		getData(0, false);
		const int a = lo(m_acc) & 0x0fff;
		if (a & 0x800)
			m_prog[a] = lo(m_alu);
		m_stack[0] = m_stack[1];
		return 3;
	}
	case 0x7e: m_acc = m_op & 0xff; return 1; // LACK
	case 0x7f: return exec7f<Site>();
	case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: case 0x86: case 0x87:
	case 0x88: case 0x89: case 0x8a: case 0x8b: case 0x8c: case 0x8d: case 0x8e: case 0x8f:
	case 0x90: case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
	case 0x98: case 0x99: case 0x9a: case 0x9b: case 0x9c: case 0x9d: case 0x9e: case 0x9f: // MPYK
		m_preg = uint32_t(int32_t(int16_t(m_treg)) * (int32_t(int16_t(uint16_t(m_op << 3))) >> 3));
		return 1;
	case 0xf4: { // BANZ
		const bool take = (m_ar[arp()] & 0x01ff) != 0;
		const int c = branch(take);
		const uint16_t t = uint16_t(m_ar[arp()] - 1);
		m_ar[arp()] = uint16_t((m_ar[arp()] & 0xfe00) | (t & 0x01ff));
		return c;
	}
	case 0xf5: { // BV
		const bool take = (m_str & kOv) != 0;
		if (take)
			clrFlag(kOv);
		return branch(take);
	}
	case 0xf6: return branch(m_bus->bioLow()); // BIOZ
	case 0xf8: { // CALL
		const uint16_t target = m_prog[m_pc & 0x0fff] & 0x0fff;
		m_pc = (m_pc + 1) & 0x0fff;
		push(m_pc);
		m_pc = target;
		return 2;
	}
	case 0xf9: return branch(true); // B
	case 0xfa: return branch(int32_t(m_acc) < 0); // BLZ
	case 0xfb: return branch(int32_t(m_acc) <= 0); // BLEZ
	case 0xfc: return branch(int32_t(m_acc) > 0); // BGZ
	case 0xfd: return branch(int32_t(m_acc) >= 0); // BGEZ
	case 0xfe: return branch(m_acc != 0); // BNZ
	case 0xff: return branch(m_acc == 0); // BZ
	default: return 1; // illegal
	}
}

template int Tms32010::stepAt<0>();
template int Tms32010::stepAt<1>();
template int Tms32010::stepAt<2>();

} // namespace h3000
