#!/usr/bin/env python3
"""Port MAME's NEC V20/V30 instruction core (src/devices/cpu/nec, BSD-3-Clause, Bryan McPhail) to a
standalone class for the Korg M1's V50.

Copies the instruction files verbatim apart from the class name (nec_common_device -> nec_cpu) and
a header naming this script. The class itself (core/nec/nec.h, nec.cpp) and the V50's internal
peripherals (core/v50.*) are written by hand.

usage: port_nec.py MAME_NEC_DIR OUT_DIR
"""
import os
import sys

FILES = ['necinstr.h', 'necinstr.hxx', 'nec80inst.hxx', 'necmacro.h', 'necmodrm.h', 'necea.h', 'necpriv.ipp']
NOTE = ('// Ported from MAME (src/devices/cpu/nec) by tools/port_nec.py; MAME\'s licence and copyright\n'
        '// notice are kept above. Changes: nec_common_device renamed nec_cpu.\n')


def port(src, dst):
    for f in FILES:
        text = open(os.path.join(src, f)).read()
        text = text.replace('nec_common_device', 'nec_cpu')
        lines = text.split('\n')
        # keep the licence/copyright lines first, then the note
        i = 0
        while i < len(lines) and lines[i].startswith('// '):
            i += 1
        out = '\n'.join(lines[:i]) + '\n' + NOTE + '\n'.join(lines[i:])
        name = f.replace('.ipp', '.inc') if f.endswith('.ipp') else f
        open(os.path.join(dst, name), 'w').write(out)
        print('wrote', name)


HEADER_TOP = '''// license:BSD-3-Clause
// copyright-holders:Bryan McPhail
// Ported from MAME (src/devices/cpu/nec/nec.h) by tools/port_nec.py; MAME's licence and copyright
// notice are kept above. Changes: the device framework replaced by a bus interface (emu.h); the
// member declarations from "inline void prefetch();" to the end of the class are MAME's, verbatim.
#ifndef LEMUS_KORGM1_NEC_H
#define LEMUS_KORGM1_NEC_H

#pragma once

#include "emu.h"
#include "../stateio.h"

namespace korgm1 {

// The board's side of the CPU's buses (20-bit memory, 16-bit I/O), little-endian.
struct nec_bus
{
	virtual ~nec_bus() = default;
	virtual u8 read_byte(offs_t a) = 0;
	virtual void write_byte(offs_t a, u8 v) = 0;
	virtual u16 read_word(offs_t a) { return u16(read_byte(a) | (read_byte((a + 1) & 0xfffff) << 8)); }
	virtual void write_word(offs_t a, u16 v) { write_byte(a, v & 0xff); write_byte((a + 1) & 0xfffff, v >> 8); }
	virtual u8 io_read_byte(offs_t a) = 0;
	virtual void io_write_byte(offs_t a, u8 v) = 0;
	virtual u16 io_read_word(offs_t a) { return u16(io_read_byte(a) | (io_read_byte((a + 1) & 0xffff) << 8)); }
	virtual void io_write_word(offs_t a, u16 v) { io_write_byte(a, v & 0xff); io_write_byte((a + 1) & 0xffff, v >> 8); }
	// interrupt acknowledge: the vector number
	virtual u8 irq_ack() { return 0xff; }
};

// MAME's program space as necpriv.inc uses it.
struct nec_program_space
{
	nec_bus *bus = nullptr;
	u8 read_byte(offs_t a) { return bus->read_byte(a & 0xfffff); }
	u16 read_word_unaligned(offs_t a) { return bus->read_word(a & 0xfffff); }
	void write_byte(offs_t a, u8 v) { bus->write_byte(a & 0xfffff, v); }
	void write_word_unaligned(offs_t a, u16 v) { bus->write_word(a & 0xfffff, v); }
};

class nec_cpu
{
public:
	// a V30-type core (16-bit bus, V30 cycle counts and quirks), as MAME configures the V50's
	explicit nec_cpu(nec_bus &bus);
	virtual ~nec_cpu() = default;

	void reset();
	// runs until at least `cycles` CPU clocks have elapsed; returns the clocks used
	int run(int cycles);
	void set_int_line(int state);
	void set_nmi_line(int state);

	u16 pc_seg() const { return m_sregs[1]; }
	u16 pc_off() const { return m_ip; }
	u32 pc() const { return (u32(m_sregs[1]) << 4) + m_ip; }
	bool halted() const { return m_halted != 0; }
	// the registers and the core's internal state (core/stateio.h)
	void serialize(korgm1::StateIo &io);

protected:
	virtual u8 io_read_byte(offs_t a) { return m_bus.io_read_byte(a); }
	virtual u16 io_read_word(offs_t a);
	virtual void io_write_byte(offs_t a, u8 v) { m_bus.io_write_byte(a, v); }
	virtual void io_write_word(offs_t a, u16 v);
	virtual u8 standard_irq_vector() { return m_bus.irq_ack(); }

	nec_bus &m_bus;
	nec_program_space m_program_space;
	nec_program_space *m_program = &m_program_space;

	union necbasicregs
	{
		uint16_t w[8];
		uint8_t  b[16];
	};

	necbasicregs m_regs;
	uint16_t  m_sregs[4];
	uint16_t  m_ip;
	uint16_t  m_prev_ip;
	uint16_t  m_rep_ip;
	int32_t   m_SignVal;
	uint32_t  m_AuxVal;
	uint32_t  m_OverVal;
	uint32_t  m_ZeroVal;
	uint32_t  m_CarryVal;
	uint32_t  m_ParityVal;
	uint8_t   m_TF;
	uint8_t   m_IF;
	uint8_t   m_DF;
	uint8_t   m_MF;
	uint32_t  m_pending_irq;
	uint32_t  m_nmi_state;
	uint32_t  m_irq_state;
	uint32_t  m_poll_state;
	uint8_t   m_no_interrupt;
	uint8_t   m_halted;
	uint32_t  m_rep_params;
	bool      m_io_retry = false;
	bool      m_io_word_pending = false;
	uint8_t   m_io_word_latch = 0;
	int       m_icount = 0;
	int32_t   m_cur_cycles = 0;
	uint8_t   m_prefetch_size = 6;
	int32_t   m_prefetch_cycles = 2;
	int32_t   m_prefetch_count = 0;
	uint8_t   m_prefetch_reset = 0;
	const uint32_t m_chip_type;
	const bool m_has_v30_quirks = true;
	bool      m_has_div_quirk = true;
	uint32_t  m_prefix_base = 0;
	uint8_t   m_seg_prefix = 0;
	uint32_t  m_EA = 0;
	uint16_t  m_EO = 0;
	uint16_t  m_E16 = 0;
	uint8_t   m_em = 1;
	bool      m_xa = false;

	typedef void (nec_cpu::*nec_ophandler)();
	typedef uint32_t (nec_cpu::*nec_eahandler)();
	static const nec_ophandler s_nec_instruction[256];
	static const nec_ophandler s_nec80_instruction[256];
	static const nec_eahandler s_GetEA[192];

	offs_t v33_translate(offs_t addr) { return addr & 0xfffff; }
	bool access_to_be_redone() { return false; }
	bool access_to_be_redone_noclear() { return false; }
	template <typename... T> void logerror(T &&...) {}
	u32 standard_irq_callback(int, u32) { return standard_irq_vector(); }
	void debugger_exception_hook(int) {}
'''

HEADER_BOTTOM = '''
} // namespace korgm1

#endif
'''


def port_header(src, dst):
    lines = open(os.path.join(src, 'nec.h')).read().replace('nec_common_device', 'nec_cpu').split('\n')
    start = next(i for i, l in enumerate(lines) if l.strip() == 'inline void prefetch();')
    end = next(i for i in range(start, len(lines)) if lines[i].startswith('};'))
    body = ['private:'] + lines[start:end + 1]
    open(os.path.join(dst, 'nec.h'), 'w').write(HEADER_TOP + '\n'.join(body) + HEADER_BOTTOM)
    print('wrote nec.h')


if __name__ == '__main__':
    port(sys.argv[1], sys.argv[2])
    port_header(sys.argv[1], sys.argv[2])
