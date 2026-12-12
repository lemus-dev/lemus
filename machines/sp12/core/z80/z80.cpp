// license:BSD-3-Clause
// copyright-holders:Juergen Buchmueller
// The Z-80A: MAME 0.250's z80 core, standalone (core/z80/z80.h). The opcode bodies are in
// z80_ops.inc, generated from MAME's source by tools/port_z80.py; the table set-up, reset, run loop
// and interrupt check below are MAME's device_start(), device_reset(), execute_run() and
// check_interrupts() without the device plumbing.
#include "sp12/core/z80/z80.h"

#ifdef SP12_Z80_LOG
#include <cstdio>
#define Z80_LOG(...) std::fprintf(stderr, __VA_ARGS__)
#else
#define Z80_LOG(...) do {} while (0)
#endif

namespace sp12 {

using u8 = uint8_t;
using u16 = uint16_t;
using s8 = int8_t;
#define LOG(x) do {} while (0)

#include "sp12/core/z80/z80_ops.inc"

namespace {

void initTables()
{
	if (tables_initialised)
		return;
	uint8_t *padd = &SZHVC_add[0 * 256];
	uint8_t *padc = &SZHVC_add[256 * 256];
	uint8_t *psub = &SZHVC_sub[0 * 256];
	uint8_t *psbc = &SZHVC_sub[256 * 256];
	for (int oldval = 0; oldval < 256; oldval++) {
		for (int newval = 0; newval < 256; newval++) {
			// add or adc w/o carry set
			int val = newval - oldval;
			*padd = (newval) ? ((newval & 0x80) ? SF : 0) : ZF;
			*padd |= (newval & (YF | XF)); // undocumented flag bits 5+3
			if ((newval & 0x0f) < (oldval & 0x0f)) *padd |= HF;
			if (newval < oldval) *padd |= CF;
			if ((val ^ oldval ^ 0x80) & (val ^ newval) & 0x80) *padd |= VF;
			padd++;
			// adc with carry set
			val = newval - oldval - 1;
			*padc = (newval) ? ((newval & 0x80) ? SF : 0) : ZF;
			*padc |= (newval & (YF | XF));
			if ((newval & 0x0f) <= (oldval & 0x0f)) *padc |= HF;
			if (newval <= oldval) *padc |= CF;
			if ((val ^ oldval ^ 0x80) & (val ^ newval) & 0x80) *padc |= VF;
			padc++;
			// cp, sub or sbc w/o carry set
			val = oldval - newval;
			*psub = NF | ((newval) ? ((newval & 0x80) ? SF : 0) : ZF);
			*psub |= (newval & (YF | XF));
			if ((newval & 0x0f) > (oldval & 0x0f)) *psub |= HF;
			if (newval > oldval) *psub |= CF;
			if ((val ^ oldval) & (oldval ^ newval) & 0x80) *psub |= VF;
			psub++;
			// sbc with carry set
			val = oldval - newval - 1;
			*psbc = NF | ((newval) ? ((newval & 0x80) ? SF : 0) : ZF);
			*psbc |= (newval & (YF | XF));
			if ((newval & 0x0f) >= (oldval & 0x0f)) *psbc |= HF;
			if (newval >= oldval) *psbc |= CF;
			if ((val ^ oldval) & (oldval ^ newval) & 0x80) *psbc |= VF;
			psbc++;
		}
	}
	for (int i = 0; i < 256; i++) {
		int p = 0;
		for (int b = 0; b < 8; b++)
			if (i & (1 << b))
				++p;
		SZ[i] = i ? i & SF : ZF;
		SZ[i] |= (i & (YF | XF));
		SZ_BIT[i] = i ? i & SF : ZF | PF;
		SZ_BIT[i] |= (i & (YF | XF));
		SZP[i] = SZ[i] | ((p & 1) ? 0 : PF);
		SZHV_inc[i] = SZ[i];
		if (i == 0x80) SZHV_inc[i] |= VF;
		if ((i & 0x0f) == 0x00) SZHV_inc[i] |= HF;
		SZHV_dec[i] = SZ[i] | NF;
		if (i == 0x7f) SZHV_dec[i] |= VF;
		if ((i & 0x0f) == 0x0f) SZHV_dec[i] |= HF;
	}
	tables_initialised = true;
}

} // namespace

Z80::Z80()
	: m_cc_op(cc_op), m_cc_cb(cc_cb), m_cc_ed(cc_ed), m_cc_xy(cc_xy), m_cc_xycb(cc_xycb), m_cc_ex(cc_ex)
{
	initTables();
	// device_start(): everything zero, IX and IY FFFF, Z set
	IX = IY = 0xffff;
	F = ZF;
	reset();
}

void Z80::reset()
{
	leave_halt();
	PC = 0x0000;
	m_i = 0;
	m_r = 0;
	m_r2 = 0;
	m_im = 0;
	m_nmi_pending = false;
	m_after_ei = false;
	m_after_ldair = false;
	m_iff1 = 0;
	m_iff2 = 0;
	WZ = PCD;
}

void Z80::check_interrupts()
{
	if (m_nmi_pending)
		take_nmi();
	else if (m_irq_state && m_iff1 && !m_after_ei)
		take_interrupt();
}

int Z80::run(int cycles)
{
	m_icount = cycles;
	do {
		check_interrupts();
		m_icount_executing = 0;
		m_after_ei = false;
		m_after_ldair = false;
		PRVPC = PCD;
		uint8_t opcode = rop();
		// when in HALT state, the fetched opcode is not dispatched (aka a NOP)
		if (m_halt) {
			PC--;
			opcode = 0;
		}
		EXEC(op, opcode);
	} while (m_icount > 0);
	const int ran = cycles - m_icount;
	m_total += uint64_t(ran);
	return ran;
}

Z80::State Z80::state() const
{
	return {m_pc.w.l, m_sp.w.l, m_af.w.l, m_bc.w.l, m_de.w.l, m_hl.w.l, m_ix.w.l, m_iy.w.l, m_wz.w.l,
	        m_af2.w.l, m_bc2.w.l, m_de2.w.l, m_hl2.w.l, m_r, m_r2, m_iff1, m_iff2, m_halt, m_im, m_i,
	        m_nmi_state, m_nmi_pending, m_irq_state, m_after_ei, m_after_ldair};
}

void Z80::setState(const State &s)
{
	m_pc.d = s.pc; m_sp.d = s.sp; m_af.d = s.af; m_bc.d = s.bc; m_de.d = s.de; m_hl.d = s.hl;
	m_ix.d = s.ix; m_iy.d = s.iy; m_wz.d = s.wz; m_af2.d = s.af2; m_bc2.d = s.bc2; m_de2.d = s.de2;
	m_hl2.d = s.hl2; m_r = s.r; m_r2 = s.r2; m_iff1 = s.iff1; m_iff2 = s.iff2; m_halt = s.halt;
	m_im = s.im; m_i = s.i; m_nmi_state = s.nmi_state; m_nmi_pending = s.nmi_pending;
	m_irq_state = s.irq_state; m_after_ei = s.after_ei; m_after_ldair = s.after_ldair;
}

} // namespace sp12
