// license:BSD-3-Clause
// copyright-holders:Aaron Giles, Lemus
//
// The ADSP-2105: MAME's ADSP-21xx instruction set (adsp2105_ops.inc, adsp2105_exec.inc) with the
// chip's on-chip peripherals written from the ADSP-2100 Family User's Manual (3rd ed., 1995).
#include "adsp2105.h"

namespace vortex {

namespace {
inline int countl_zero32(uint32_t v) { return v ? __builtin_clz(v) : 32; }
inline int countl_one32(uint32_t v) { return countl_zero32(~v); }
} // namespace

#include "adsp2105_ops.inc"

#include "adsp2105_exec.inc"

namespace {
// System Control Register, 0x3FFF (User's Manual figures 5.2 and 10.17)
constexpr uint16_t SYS_PWAIT = 0x0007, SYS_BWAIT = 0x0038, SYS_BPAGE = 0x01c0, SYS_BFORCE = 0x0200,
	SYS_SPORT1_SERIAL = 0x0400, SYS_SPORT1_ENABLE = 0x0800;
// SPORT control register (figures 5.5-5.8)
constexpr uint16_t SP_SLEN = 0x000f, SP_INVRFS = 0x0040, SP_INVTFS = 0x0080, SP_IRFS = 0x0100,
	SP_ITFS = 0x0200, SP_TFSW = 0x0400, SP_TFSR = 0x0800, SP_RFSW = 0x1000, SP_RFSR = 0x2000;
// Autobuffer control (figure 5.23)
constexpr uint16_t AB_RBUF = 0x0001, AB_TBUF = 0x0002;
} // namespace

Adsp2105::Adsp2105(Bus &bus) : m_bus(bus)
{
	create_tables();
	setup_pointers();
	chip_reset();
}

void Adsp2105::create_tables()
{
	// MAME's tables (adsp2100.cpp, create_tables)
	for (int i = 0; i < 0x4000; i++) {
		uint16_t data = 0;
		data |= (i >> 13) & 0x0001;
		data |= (i >> 11) & 0x0002;
		data |= (i >> 9) & 0x0004;
		data |= (i >> 7) & 0x0008;
		data |= (i >> 5) & 0x0010;
		data |= (i >> 3) & 0x0020;
		data |= (i >> 1) & 0x0040;
		data |= (i << 1) & 0x0080;
		data |= (i << 3) & 0x0100;
		data |= (i << 5) & 0x0200;
		data |= (i << 7) & 0x0400;
		data |= (i << 9) & 0x0800;
		data |= (i << 11) & 0x1000;
		data |= (i << 13) & 0x2000;
		m_reverse_table[i] = data;
	}
	for (int i = 0; i < 0x4000; i++) {
		if (i > 0x2000) m_mask_table[i] = 0x0000;
		else if (i > 0x1000) m_mask_table[i] = 0x2000;
		else if (i > 0x0800) m_mask_table[i] = 0x3000;
		else if (i > 0x0400) m_mask_table[i] = 0x3800;
		else if (i > 0x0200) m_mask_table[i] = 0x3c00;
		else if (i > 0x0100) m_mask_table[i] = 0x3e00;
		else if (i > 0x0080) m_mask_table[i] = 0x3f00;
		else if (i > 0x0040) m_mask_table[i] = 0x3f80;
		else if (i > 0x0020) m_mask_table[i] = 0x3fc0;
		else if (i > 0x0010) m_mask_table[i] = 0x3fe0;
		else if (i > 0x0008) m_mask_table[i] = 0x3ff0;
		else if (i > 0x0004) m_mask_table[i] = 0x3ff8;
		else if (i > 0x0002) m_mask_table[i] = 0x3ffc;
		else if (i > 0x0001) m_mask_table[i] = 0x3ffe;
		else m_mask_table[i] = 0x3fff;
	}
	for (int i = 0; i < 0x100; i++) {
		int az = ((i & ZFLAG) != 0);
		int an = ((i & NFLAG) != 0);
		int av = ((i & VFLAG) != 0);
		int ac = ((i & CFLAG) != 0);
		int mv = ((i & MVFLAG) != 0);
		int as = ((i & SFLAG) != 0);
		m_condition_table[i | 0x000] = az;
		m_condition_table[i | 0x100] = !az;
		m_condition_table[i | 0x200] = !((an ^ av) | az);
		m_condition_table[i | 0x300] = (an ^ av) | az;
		m_condition_table[i | 0x400] = an ^ av;
		m_condition_table[i | 0x500] = !(an ^ av);
		m_condition_table[i | 0x600] = av;
		m_condition_table[i | 0x700] = !av;
		m_condition_table[i | 0x800] = ac;
		m_condition_table[i | 0x900] = !ac;
		m_condition_table[i | 0xa00] = as;
		m_condition_table[i | 0xb00] = !as;
		m_condition_table[i | 0xc00] = mv;
		m_condition_table[i | 0xd00] = !mv;
		m_condition_table[i | 0xf00] = 1;
	}
}

void Adsp2105::setup_pointers()
{
	// MAME's register pointers (adsp2100.cpp, the constructor)
	m_read0_ptr[0x00] = &m_core.ax0.s;
	m_read0_ptr[0x01] = &m_core.ax1.s;
	m_read0_ptr[0x02] = &m_core.mx0.s;
	m_read0_ptr[0x03] = &m_core.mx1.s;
	m_read0_ptr[0x04] = &m_core.ay0.s;
	m_read0_ptr[0x05] = &m_core.ay1.s;
	m_read0_ptr[0x06] = &m_core.my0.s;
	m_read0_ptr[0x07] = &m_core.my1.s;
	m_read0_ptr[0x08] = &m_core.si.s;
	m_read0_ptr[0x09] = &m_core.se.s;
	m_read0_ptr[0x0a] = &m_core.ar.s;
	m_read0_ptr[0x0b] = &m_core.mr.mrx.mr0.s;
	m_read0_ptr[0x0c] = &m_core.mr.mrx.mr1.s;
	m_read0_ptr[0x0d] = &m_core.mr.mrx.mr2.s;
	m_read0_ptr[0x0e] = &m_core.sr.srx.sr0.s;
	m_read0_ptr[0x0f] = &m_core.sr.srx.sr1.s;
	for (int index = 0; index < 4; index++) {
		m_read1_ptr[0x00 + index] = &m_i[0 + index];
		m_read1_ptr[0x04 + index] = (uint32_t *)&m_m[0 + index];
		m_read1_ptr[0x08 + index] = &m_l[0 + index];
		m_read1_ptr[0x0c + index] = &m_l[0 + index];
		m_read2_ptr[0x00 + index] = &m_i[4 + index];
		m_read2_ptr[0x04 + index] = (uint32_t *)&m_m[4 + index];
		m_read2_ptr[0x08 + index] = &m_l[4 + index];
		m_read2_ptr[0x0c + index] = &m_l[4 + index];
	}
	m_alu_xregs[0] = &m_core.ax0;
	m_alu_xregs[1] = &m_core.ax1;
	m_alu_xregs[2] = &m_core.ar;
	m_alu_xregs[3] = &m_core.mr.mrx.mr0;
	m_alu_xregs[4] = &m_core.mr.mrx.mr1;
	m_alu_xregs[5] = &m_core.mr.mrx.mr2;
	m_alu_xregs[6] = &m_core.sr.srx.sr0;
	m_alu_xregs[7] = &m_core.sr.srx.sr1;
	m_alu_yregs[0] = &m_core.ay0;
	m_alu_yregs[1] = &m_core.ay1;
	m_alu_yregs[2] = &m_core.af;
	m_alu_yregs[3] = &m_core.zero;
	m_mac_xregs[0] = &m_core.mx0;
	m_mac_xregs[1] = &m_core.mx1;
	m_mac_xregs[2] = &m_core.ar;
	m_mac_xregs[3] = &m_core.mr.mrx.mr0;
	m_mac_xregs[4] = &m_core.mr.mrx.mr1;
	m_mac_xregs[5] = &m_core.mr.mrx.mr2;
	m_mac_xregs[6] = &m_core.sr.srx.sr0;
	m_mac_xregs[7] = &m_core.sr.srx.sr1;
	m_mac_yregs[0] = &m_core.my0;
	m_mac_yregs[1] = &m_core.my1;
	m_mac_yregs[2] = &m_core.mf;
	m_mac_yregs[3] = &m_core.zero;
	m_shift_xregs[0] = &m_core.si;
	m_shift_xregs[1] = &m_core.si;
	m_shift_xregs[2] = &m_core.ar;
	m_shift_xregs[3] = &m_core.mr.mrx.mr0;
	m_shift_xregs[4] = &m_core.mr.mrx.mr1;
	m_shift_xregs[5] = &m_core.mr.mrx.mr2;
	m_shift_xregs[6] = &m_core.sr.srx.sr0;
	m_shift_xregs[7] = &m_core.sr.srx.sr1;
}

// ---------------------------------------------------------------- reset and boot

void Adsp2105::context_clear()
{
	// MAME's device_reset, less what the 2181 has
	m_core.zero.u = m_alt.zero.u = 0;
	for (int r = 0; r < 4; r++) {
		write_reg1(0x08 + r, int32_t(m_l[r]));
		write_reg1(0x00 + r, int32_t(m_i[r]));
		write_reg2(0x08 + r, int32_t(m_l[4 + r]));
		write_reg2(0x00 + r, int32_t(m_i[4 + r]));
	}
	m_pc = 0;
	m_ppc = 0;
	m_loop = 0xffff;
	m_loop_condition = 0;
	m_astat = 0;
	m_astat_clear = ~(CFLAG | VFLAG | NFLAG | ZFLAG);
	m_sstat = 0x55;
	m_idle = 0;
	m_pc_sp = m_cntr_sp = m_stat_sp = m_loop_sp = 0;
	m_imask = 0;
	m_ifc = 0;
	for (int irq = 0; irq < 6; irq++)
		m_irq_latch[irq] = 0;
	// autobuffering stops and must be enabled again (User's Manual 5.11.1)
	m_ctrl[0x0f] &= uint16_t(~(AB_RBUF | AB_TBUF));
}

void Adsp2105::chip_reset()
{
	// User's Manual table 9.2, the reset column
	std::memset(m_ctrl, 0, sizeof m_ctrl);
	m_ctrl[0x1f] = uint16_t(SYS_SPORT1_SERIAL | (3 << 3) | 7); // BWAIT 3, PWAIT 7, BPAGE 0
	m_ctrl[0x1e] = 0x7fff;                                       // DWAIT0-4 = 7
	m_mstat = 0;
	m_mstat_prev = 0;
	update_mstat();
	m_flagout = 0;
	m_flagin = 0;
	m_fl0 = m_fl1 = m_fl2 = 0;
	m_icntl = 0;
	for (int irq = 0; irq < 6; irq++)
		m_irq_state[irq] = 0;
	m_rxStarted = m_txStarted = m_txFull = false;
	m_rxPending = m_txPending = false;
	m_tprescale = 0;
	context_clear();
}

void Adsp2105::reset()
{
	chip_reset();
	boot(0); // MMAP is tied low: the reset boots page 0
}

void Adsp2105::boot(int page)
{
	// User's Manual 10.4: the page length is read first (the fourth byte of the page), then each
	// word's upper, lower and middle bytes from the last word down; each byte takes 1 + BWAIT
	// cycles. Interrupts are masked and autobuffering is off meanwhile; the serial port and the
	// timer run on. The latches outside the chip don't move during a boot, so the bytes are read
	// at once and the time is spent after.
	const uint32_t base = uint32_t(page & 7) << 13;
	const int len = (m_bus.bootRead(base + 3) + 1) * 8;
	const int words = len > 1024 ? 1024 : len;
	for (int w = words - 1; w >= 0; --w) {
		const uint32_t a = base + uint32_t(w) * 4;
		const uint32_t hi = m_bus.bootRead(a), lo = m_bus.bootRead(a + 2), mid = m_bus.bootRead(a + 1);
		m_pmInt[w] = (hi << 16) | (mid << 8) | lo;
	}
	const int bwait = (m_ctrl[0x1f] & SYS_BWAIT) >> 3;
	m_bootUntil = m_cycles + uint64_t(1 + 3 * words) * uint64_t(1 + bwait);
	m_pc = 0;
}

// ---------------------------------------------------------------- memory

int Adsp2105::dm_waits(uint32_t addr) const
{
	// Data Memory Waitstate Control Register, 0x3FFE: DWAIT0 0x0000-0x03FF, DWAIT1 0x0400-0x07FF,
	// DWAIT2 0x0800-0x2FFF, DWAIT3 0x3000-0x33FF, DWAIT4 0x3400-0x37FF (figure 10.11)
	const uint16_t w = m_ctrl[0x1e];
	int field;
	if (addr < 0x0400) field = 0;
	else if (addr < 0x0800) field = 1;
	else if (addr < 0x3000) field = 2;
	else if (addr < 0x3400) field = 3;
	else field = 4;
	return (w >> (3 * field)) & 7;
}

inline uint16_t Adsp2105::data_read(uint32_t addr)
{
	addr &= 0x3fff;
	if (addr >= 0x3800) {
		if (addr < 0x3a00) return m_dmInt[addr - 0x3800];
		if (addr >= 0x3fe0) return control_read(addr);
		return 0;
	}
	m_extra += dm_waits(addr) + (m_external++ ? 1 : 0);
	return m_bus.dmRead(addr);
}

inline void Adsp2105::data_write(uint32_t addr, uint16_t data)
{
	addr &= 0x3fff;
	if (addr >= 0x3800) {
		if (addr < 0x3a00) m_dmInt[addr - 0x3800] = data;
		else if (addr >= 0x3fe0) control_write(addr, data);
		return;
	}
	m_extra += dm_waits(addr) + (m_external++ ? 1 : 0);
	m_bus.dmWrite(addr, data);
}

inline uint32_t Adsp2105::program_read(uint32_t addr)
{
	addr &= 0x3fff;
	if (addr < 0x0400) return m_pmInt[addr];
	m_extra += (m_ctrl[0x1f] & SYS_PWAIT) + (m_external++ ? 1 : 0);
	return m_bus.pmRead(addr) & 0xffffff;
}

inline void Adsp2105::program_write(uint32_t addr, uint32_t data)
{
	addr &= 0x3fff;
	if (addr < 0x0400) {
		m_pmInt[addr] = data & 0xffffff;
		return;
	}
	m_extra += (m_ctrl[0x1f] & SYS_PWAIT) + (m_external++ ? 1 : 0);
	m_bus.pmWrite(addr, data & 0xffffff);
}

uint16_t Adsp2105::control_read(uint32_t addr)
{
	const uint32_t r = addr & 0x1f;
	if (r == 0x1c) return m_tcount;
	if (r == 0x1d) return m_tperiod;
	if (r == 0x1b) return m_tscale;
	return m_ctrl[r];
}

void Adsp2105::control_write(uint32_t addr, uint16_t data)
{
	const uint32_t r = addr & 0x1f;
	switch (r) {
	case 0x1b: m_tscale = data & 0xff; m_ctrl[r] = m_tscale; return;
	case 0x1c: m_tcount = data; m_ctrl[r] = data; return;
	case 0x1d: m_tperiod = data; m_ctrl[r] = data; return;
	case 0x1f: {
		const uint16_t old = m_ctrl[r];
		const bool wasOn = (old & SYS_SPORT1_SERIAL) && (old & SYS_SPORT1_ENABLE);
		m_ctrl[r] = data & uint16_t(~SYS_BFORCE);
		const bool on = (data & SYS_SPORT1_SERIAL) && (data & SYS_SPORT1_ENABLE);
		if (on != wasOn) {
			// A port that starts waits for its first frame sync; its transmit register starts empty,
			// which asks the autobuffer (or the program) for the first word. The receive side also
			// hands over one word at once (the stale RX1): the Vortex's firmware sizes its first
			// receive buffer one word longer (L5 = 5, then 4 in the interrupt) so that the frames
			// land in place, which only works with that word (docs/research.md, "SPORT1 start").
			m_rxStarted = m_txStarted = false;
			m_txFull = false;
			m_rxPending = on;
			m_txPending = on;
		}
		if (data & SYS_BFORCE) {
			context_clear();
			boot((data & SYS_BPAGE) >> 6);
		}
		return;
	}
	default: m_ctrl[r] = data; return;
	}
}

// ---------------------------------------------------------------- interrupts

bool Adsp2105::generate_irq(int which, int indx)
{
	// MAME's adsp2101_device::generate_irq
	if (!(m_imask & (0x20 >> indx)))
		return false;
	m_irq_latch[which] = 0;
	pc_stack_push();
	stat_stack_push();
	m_pc = uint32_t(0x04 + indx * 4);
	m_idle = 0;
	if (m_icntl & 0x10) m_imask &= uint16_t(~(0x3f >> indx));
	else m_imask &= uint16_t(~0x3f);
	m_extra += 1; // the NOP executed while the vector is fetched (User's Manual 3.4.3)
	return true;
}

void Adsp2105::check_irqs()
{
	// MAME's adsp2101_device::check_irqs; SPORT1's interrupts latch like edges
	if (m_cycles < m_bootUntil) return; // masked during a boot
	// In serial mode SPORT1's interrupts are internal and always latched; as IRQ0/IRQ1 pins,
	// ICNTL picks edge (latched) or level.
	const bool serial = (m_ctrl[0x1f] & SYS_SPORT1_SERIAL) != 0;
	uint8_t check;
	check = (m_icntl & 4) ? m_irq_latch[IRQ2] : m_irq_state[IRQ2];
	if (check && generate_irq(IRQ2, 0)) return;
	check = m_irq_latch[SPORT0_TX];
	if (check && generate_irq(SPORT0_TX, 1)) return;
	check = m_irq_latch[SPORT0_RX];
	if (check && generate_irq(SPORT0_RX, 2)) return;
	check = (serial || (m_icntl & 2)) ? m_irq_latch[IRQ1] : m_irq_state[IRQ1];
	if (check && generate_irq(IRQ1, 3)) return;
	check = (serial || (m_icntl & 1)) ? m_irq_latch[IRQ0] : m_irq_state[IRQ0];
	if (check && generate_irq(IRQ0, 4)) return;
	check = m_irq_latch[TIMER];
	if (check && generate_irq(TIMER, 5)) return;
}

void Adsp2105::ifc_written(uint32_t val)
{
	static const int order[6] = {TIMER, IRQ0, IRQ1, SPORT0_RX, SPORT0_TX, IRQ2};
	for (int b = 0; b < 6; b++) {
		if (BIT(val, b)) m_irq_latch[order[b]] = 0;
		if (BIT(val, b + 6)) m_irq_latch[order[b]] = 1;
	}
	check_irqs();
}

// ---------------------------------------------------------------- SPORT1

void Adsp2105::sport_tx_written(int port, uint16_t data)
{
	if (port != 1) return;
	m_tx1 = data;
	m_txFull = true;
}

uint16_t Adsp2105::sport_rx_read(int port)
{
	return port == 1 ? m_rx1 : 0;
}

uint16_t Adsp2105::serialWord(bool fs, uint16_t rxWord)
{
	const uint16_t sys = m_ctrl[0x1f], ctl = m_ctrl[0x12];
	const bool fell = m_fsPrev && !fs;
	m_fsPrev = fs;
	if (!(sys & SYS_SPORT1_SERIAL)) {
		// RFS1 and TFS1 as IRQ0 and IRQ1 (active low), DR1 as FI, DT1 as FO
		m_irq_state[IRQ0] = m_irq_state[IRQ1] = !fs;
		if (fell) m_irq_latch[IRQ0] = m_irq_latch[IRQ1] = 1;
		m_flagin = uint8_t(rxWord >> 15);
		return m_flagout ? 0xffff : 0x0000;
	}
	if (!(sys & SYS_SPORT1_ENABLE)) return 0;
	const int slen = (ctl & SP_SLEN) + 1;
	const uint16_t mask = uint16_t((1u << slen) - 1);
	// a word has finished: it goes to RX1, and from there to memory or an interrupt
	if (m_rxStarted) {
		m_rx1 = uint16_t((rxWord >> (16 - slen)) & mask); // MSB first, right-justified, no companding
		m_rxPending = true;
	}
	// framing (5.7): alternate framing samples the sync with the word's first bit; normal framing
	// one bit before it, which on these word boundaries is the previous word's level
	const bool rfs = (ctl & SP_INVRFS) ? !fs : fs;
	const bool tfs = (ctl & SP_INVTFS) ? !fs : fs;
	if (!m_rxStarted || (ctl & SP_RFSR)) m_rxStarted = rfs;
	bool sending = m_txStarted;
	if (!m_txStarted || (ctl & SP_TFSR)) sending = m_txStarted = tfs;
	uint16_t out = 0;
	if (sending) {
		out = uint16_t(m_tx1 << (16 - slen));
		m_txFull = false;
		m_txPending = true; // the register is empty again
	}
	(void)SP_IRFS;
	(void)SP_ITFS;
	(void)SP_TFSW;
	(void)SP_RFSW;
	return out;
}

void Adsp2105::autobuffer_transfers()
{
	// One overhead cycle each, between instructions (5.11); SPORT1 transmit before receive.
	const uint16_t ab = m_ctrl[0x0f];
	if (m_txPending) {
		m_txPending = false;
		if (ab & AB_TBUF) {
			const uint32_t ireg = BIT(ab, 9, 3), mreg = (ireg & 4) | BIT(ab, 7, 2);
			const uint32_t i0 = m_i[ireg];
			m_extra = 0;
			m_tx1 = data_read(i0);
			m_txFull = true;
			modify_address(ireg, mreg);
			m_cycles += uint64_t(1 + m_extra);
			if (m_i[ireg] <= i0 && m_l[ireg] != 0) // the pointer wrapped: the buffer is done
				m_irq_latch[IRQ1] = 1;
		} else {
			m_irq_latch[IRQ1] = 1; // SPORT1 transmit: the register is free for the next word
		}
	}
	if (m_rxPending) {
		m_rxPending = false;
		if (ab & AB_RBUF) {
			const uint32_t ireg = BIT(ab, 4, 3), mreg = (ireg & 4) | BIT(ab, 2, 2);
			const uint32_t i0 = m_i[ireg];
			m_extra = 0;
			data_write(i0, m_rx1);
			modify_address(ireg, mreg);
			m_cycles += uint64_t(1 + m_extra);
			if (m_i[ireg] <= i0 && m_l[ireg] != 0)
				m_irq_latch[IRQ0] = 1;
		} else {
			m_irq_latch[IRQ0] = 1; // SPORT1 receive
		}
	}
}

// ---------------------------------------------------------------- timer

void Adsp2105::timer_advance(uint64_t n)
{
	if (!(m_mstat & 0x20) || n == 0) return;
	// TCOUNT decrements every TSCALE + 1 cycles; at zero the interrupt latches and TCOUNT
	// reloads from TPERIOD at the next decrement (chapter 6)
	while (n) {
		if (m_tprescale >= n) {
			m_tprescale = uint16_t(m_tprescale - n);
			return;
		}
		n -= uint64_t(m_tprescale) + 1;
		m_tprescale = m_tscale;
		if (m_tcount == 0) {
			m_tcount = m_tperiod;
		} else if (--m_tcount == 0) {
			m_irq_latch[TIMER] = 1;
		}
	}
}

// ---------------------------------------------------------------- the loop

#if defined(__clang__) || defined(__GNUC__)
__attribute__((flatten))
#endif
void Adsp2105::run(uint64_t until)
{
	while (m_cycles < until) {
		if (m_cycles < m_bootUntil) {
			// booting: only the timer moves (the serial port is the board's)
			const uint64_t to = m_bootUntil < until ? m_bootUntil : until;
			timer_advance(to - m_cycles);
			m_cycles = to;
			continue;
		}
		if (m_txPending || m_rxPending) {
			const uint64_t c0 = m_cycles;
			autobuffer_transfers();
			timer_advance(m_cycles - c0);
		}
		m_extra = 0;
		// with every interrupt masked nothing can be taken (generate_irq), so skip the checks: most
		// of the frame runs in the handler, IMASK cleared
		if (m_imask & 0x3f)
			check_irqs();
		if (m_idle) {
			// IDLE: nothing runs until an interrupt; the timer is the only source inside the chip
			uint64_t to = until;
			if ((m_mstat & 0x20) && (m_imask & 1)) {
				const uint64_t toZero = m_tcount ? uint64_t(m_tcount - 1) * (uint64_t(m_tscale) + 1) + m_tprescale + 1
				                                 : uint64_t(m_tperiod) * (uint64_t(m_tscale) + 1) + m_tprescale + 1;
				if (m_cycles + toZero < to) to = m_cycles + toZero;
			}
			timer_advance(to - m_cycles);
			m_cycles = to;
			continue;
		}
		m_ppc = m_pc;
		const uint32_t op = m_pmInt[m_pc & 0x3ff]; // the program runs from internal memory
		if (m_pc != m_loop)
			m_pc++;
		else {
			if (condition(m_loop_condition))
				m_pc = pc_stack_top();
			else {
				loop_stack_pop();
				pc_stack_pop_val();
				m_pc++;
			}
		}
		m_external = 0;
		execute_op(op);
		const uint64_t n = uint64_t(1 + m_extra);
		m_cycles += n;
		if (m_mstat & 0x20)
			timer_advance(n);
		++m_instructions;
	}
}

// ---------------------------------------------------------------- state

namespace {
template <typename T> void put(std::vector<uint8_t> &v, const T &x)
{
	const auto *p = reinterpret_cast<const uint8_t *>(&x);
	v.insert(v.end(), p, p + sizeof(T));
}
template <typename T> bool get(const uint8_t *&p, const uint8_t *end, T &x)
{
	if (size_t(end - p) < sizeof(T)) return false;
	std::memcpy(&x, p, sizeof(T));
	p += sizeof(T);
	return true;
}
constexpr uint32_t kStateTag = 0x32313035; // "2105"
} // namespace

std::vector<uint8_t> Adsp2105::saveState() const
{
	std::vector<uint8_t> v;
	saveState(v);
	return v;
}

void Adsp2105::saveState(std::vector<uint8_t> &v) const
{
	put(v, kStateTag);
	put(v, m_pc); put(v, m_ppc); put(v, m_loop); put(v, m_loop_condition); put(v, m_cntr);
	put(v, m_astat); put(v, m_sstat); put(v, m_mstat); put(v, m_mstat_prev); put(v, m_astat_clear); put(v, m_idle);
	put(v, m_core); put(v, m_alt);
	put(v, m_i); put(v, m_m); put(v, m_l); put(v, m_lmask); put(v, m_base);
	put(v, m_px);
	put(v, m_loop_stack); put(v, m_cntr_stack); put(v, m_pc_stack); put(v, m_stat_stack);
	put(v, m_pc_sp); put(v, m_cntr_sp); put(v, m_stat_sp); put(v, m_loop_sp);
	put(v, m_flagout); put(v, m_flagin); put(v, m_fl0); put(v, m_fl1); put(v, m_fl2);
	put(v, m_imask); put(v, m_icntl); put(v, m_ifc); put(v, m_irq_state); put(v, m_irq_latch);
	put(v, m_pmInt); put(v, m_dmInt); put(v, m_ctrl);
	put(v, m_cycles); put(v, m_bootUntil);
	put(v, m_tcount); put(v, m_tperiod); put(v, m_tscale); put(v, m_tprescale);
	put(v, m_rx1); put(v, m_tx1); put(v, m_txFull); put(v, m_rxStarted); put(v, m_txStarted);
	put(v, m_fsPrev); put(v, m_rxPending); put(v, m_txPending);
}

bool Adsp2105::loadState(const uint8_t *data, size_t size)
{
	const uint8_t *p = data, *end = data + size;
	uint32_t tag = 0;
	if (!get(p, end, tag) || tag != kStateTag) return false;
	bool ok = get(p, end, m_pc) && get(p, end, m_ppc) && get(p, end, m_loop) && get(p, end, m_loop_condition) &&
	          get(p, end, m_cntr) && get(p, end, m_astat) && get(p, end, m_sstat) && get(p, end, m_mstat) &&
	          get(p, end, m_mstat_prev) && get(p, end, m_astat_clear) && get(p, end, m_idle) && get(p, end, m_core) &&
	          get(p, end, m_alt) && get(p, end, m_i) && get(p, end, m_m) && get(p, end, m_l) && get(p, end, m_lmask) &&
	          get(p, end, m_base) && get(p, end, m_px) && get(p, end, m_loop_stack) && get(p, end, m_cntr_stack) &&
	          get(p, end, m_pc_stack) && get(p, end, m_stat_stack) && get(p, end, m_pc_sp) && get(p, end, m_cntr_sp) &&
	          get(p, end, m_stat_sp) && get(p, end, m_loop_sp) && get(p, end, m_flagout) && get(p, end, m_flagin) &&
	          get(p, end, m_fl0) && get(p, end, m_fl1) && get(p, end, m_fl2) && get(p, end, m_imask) &&
	          get(p, end, m_icntl) && get(p, end, m_ifc) && get(p, end, m_irq_state) && get(p, end, m_irq_latch) &&
	          get(p, end, m_pmInt) && get(p, end, m_dmInt) && get(p, end, m_ctrl) && get(p, end, m_cycles) &&
	          get(p, end, m_bootUntil) && get(p, end, m_tcount) && get(p, end, m_tperiod) && get(p, end, m_tscale) &&
	          get(p, end, m_tprescale) && get(p, end, m_rx1) && get(p, end, m_tx1) && get(p, end, m_txFull) &&
	          get(p, end, m_rxStarted) && get(p, end, m_txStarted) && get(p, end, m_fsPrev) &&
	          get(p, end, m_rxPending) && get(p, end, m_txPending);
	setup_pointers(); // the tables point into this object
	return ok;
}

} // namespace vortex
