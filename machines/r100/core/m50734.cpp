// license:BSD-3-Clause
// copyright-holders:Olivier Galibert, AJR
// The M50734: MAME's m6502.cpp and m740.cpp (Olivier Galibert) for the CPU, m50734.cpp (AJR) for
// the peripherals (MAME commit 2f06cdd2), with MAME's timers counted in bus cycles, plus what the
// data sheet adds (m50734.h). Comments marked "port:" say where this differs from MAME.
#include "m50734.h"

#include <algorithm>

namespace r100 {

M50734::M50734()
{
	std::fill(std::begin(m_ev), std::end(m_ev), NEVER);
}

void M50734::mapRead(u16 first, u16 last, const u8 *mem)
{
	for (int page = first >> 8; page <= last >> 8; page++)
		m_rmap[page] = mem ? mem + ((page << 8) - (first & 0xff00)) : nullptr;
}

void M50734::mapWrite(u16 first, u16 last, u8 *mem)
{
	for (int page = first >> 8; page <= last >> 8; page++)
		m_wmap[page] = mem ? mem + ((page << 8) - (first & 0xff00)) : nullptr;
}

// ---------------------------------------------------------------------------------------------
// The bus helpers the instruction bodies call. Each access is one bus cycle. The interrupt line
// is sampled before every access but the opcode fetch (read_sync), as MAME's generator places
// sample_interrupt(); the peripherals are brought up to the cycle of each access first, so an
// interrupt raised during an instruction is seen at the access it falls before.
// ---------------------------------------------------------------------------------------------

inline M50734::u8 M50734::mem_read(u16 a)
{
	if (a < 0x100 && a >= 0xda)
		return sfr_read(u8(a));
	if (const u8 *p = m_rmap[a >> 8])
		return p[a & 0xff];
	return m_bus->read(a);
}

inline void M50734::mem_write(u16 a, u8 v)
{
	if (a < 0x100 && a >= 0xda) {
		sfr_write(u8(a), v);
		return;
	}
	if (u8 *p = m_wmap[a >> 8]) {
		p[a & 0xff] = v;
		return;
	}
	m_bus->write(a, v);
}

inline void M50734::sample_interrupt()
{
	if (m_cycles >= m_nextEvent)
		update_peripherals();
	m_irq_sampled = m_irq_state;
}

inline M50734::u8 M50734::read(u16 a)
{
	sample_interrupt();
	const u8 v = mem_read(a);
	m_cycles++;
	return v;
}

inline M50734::u8 M50734::read_arg(u16 a) { return read(a); }
inline M50734::u8 M50734::read_pc() { return read(m_PC); }

inline M50734::u8 M50734::read_pc_noirq()
{
	if (m_cycles >= m_nextEvent)
		update_peripherals();
	const u8 v = mem_read(m_PC);
	m_cycles++;
	return v;
}

inline M50734::u8 M50734::read_sync(u16 a)
{
	if (m_cycles >= m_nextEvent)
		update_peripherals();
	const u8 v = mem_read(a);
	m_cycles++;
	return v;
}

// MAME m50734: "outputs RD and WR strobes rather than R/W, so dummy accesses should do nothing"
inline void M50734::read_dummy(u16)
{
	sample_interrupt();
	m_cycles++;
}

inline void M50734::write(u16 a, u8 v)
{
	sample_interrupt();
	mem_write(a, v);
	m_cycles++;
}

inline M50734::u8 M50734::read_data(u16 a)
{
	sample_interrupt();
	const u8 v = dme_active() ? m_bus->dmeRead(a) : mem_read(a);
	m_cycles++;
	return v;
}

inline void M50734::write_data(u16 a, u8 v)
{
	sample_interrupt();
	if (dme_active())
		m_bus->dmeWrite(a, v);
	else
		mem_write(a, v);
	m_cycles++;
}

inline void M50734::prefetch_start()
{
	m_sync = true;
	m_NPC = m_PC;
}

// m50734_device::prefetch_end: the requests raised during the instruction become visible in the
// interrupt control registers at its end; then m6502_device::prefetch_end (no NMI on this chip).
inline void M50734::prefetch_end()
{
	for (int reg = 0; reg < 3; reg++) {
		m_interrupt_control[reg] |= m_ic_pending[reg];
		m_ic_pending[reg] = 0;
	}
	m_sync = false;
	if (m_irq_sampled && !(m_P & F_I)) {
		m_irq_taken = true;
		m_IR = 0x00;
	} else
		m_PC++;
}

inline void M50734::prefetch_end_noirq()
{
	for (int reg = 0; reg < 3; reg++) {
		m_interrupt_control[reg] |= m_ic_pending[reg];
		m_ic_pending[reg] = 0;
	}
	m_sync = false;
	m_PC++;
}

inline void M50734::set_nz(u8 v)
{
	m_P &= ~(F_Z | F_N);
	if (v & 0x80)
		m_P |= F_N;
	if (!v)
		m_P |= F_Z;
}

// m6502.cpp
inline void M50734::do_adc_d(u8 val)
{
	u8 c = m_P & F_C ? 1 : 0;
	m_P &= ~(F_N | F_V | F_Z | F_C);
	u8 al = u8((m_A & 15) + (val & 15) + c);
	if (al > 9)
		al += 6;
	u8 ah = u8((m_A >> 4) + (val >> 4) + (al > 15));
	if (!u8(m_A + val + c))
		m_P |= F_Z;
	else if (ah & 8)
		m_P |= F_N;
	if (~(m_A ^ val) & (m_A ^ (ah << 4)) & 0x80)
		m_P |= F_V;
	if (ah > 9)
		ah += 6;
	if (ah > 15)
		m_P |= F_C;
	m_A = u8((ah << 4) | (al & 15));
}

inline void M50734::do_adc_nd(u8 val)
{
	u16 sum = u16(m_A + val + (m_P & F_C ? 1 : 0));
	m_P &= ~(F_N | F_V | F_Z | F_C);
	if (!u8(sum))
		m_P |= F_Z;
	else if (int8_t(sum) < 0)
		m_P |= F_N;
	if (~(m_A ^ val) & (m_A ^ sum) & 0x80)
		m_P |= F_V;
	if (sum & 0xff00)
		m_P |= F_C;
	m_A = u8(sum);
}

inline void M50734::do_adc(u8 val)
{
	if (m_P & F_D)
		do_adc_d(val);
	else
		do_adc_nd(val);
}

inline void M50734::do_cmp(u8 val1, u8 val2)
{
	m_P &= ~(F_N | F_Z | F_C);
	u16 r = u16(val1 - val2);
	if (!r)
		m_P |= F_Z;
	else if (int8_t(r) < 0)
		m_P |= F_N;
	if (!(r & 0xff00))
		m_P |= F_C;
}

inline void M50734::do_sbc_d(u8 val)
{
	u8 c = m_P & F_C ? 0 : 1;
	m_P &= ~(F_N | F_V | F_Z | F_C);
	u16 diff = u16(m_A - val - c);
	u8 al = u8((m_A & 15) - (val & 15) - c);
	u8 ah = u8((m_A >> 4) - (val >> 4) - (int8_t(al) < 0));
	if (!u8(diff))
		m_P |= F_Z;
	else if (diff & 0x80)
		m_P |= F_N;
	if ((m_A ^ val) & (m_A ^ diff) & 0x80)
		m_P |= F_V;
	if (!(diff & 0xff00))
		m_P |= F_C;
	if (int8_t(al) < 0)
		al -= 6;
	if (int8_t(ah) < 0)
		ah -= 6;
	m_A = u8((ah << 4) | (al & 15));
}

inline void M50734::do_sbc_nd(u8 val)
{
	u16 diff = u16(m_A - val - (m_P & F_C ? 0 : 1));
	m_P &= ~(F_N | F_V | F_Z | F_C);
	if (!u8(diff))
		m_P |= F_Z;
	else if (int8_t(diff) < 0)
		m_P |= F_N;
	if ((m_A ^ val) & (m_A ^ diff) & 0x80)
		m_P |= F_V;
	if (!(diff & 0xff00))
		m_P |= F_C;
	m_A = u8(diff);
}

inline void M50734::do_sbc(u8 val)
{
	if (m_P & F_D)
		do_sbc_d(val);
	else
		do_sbc_nd(val);
}

inline void M50734::do_bit(u8 val)
{
	m_P &= ~(F_N | F_Z | F_V);
	u8 r = m_A & val;
	if (!r)
		m_P |= F_Z;
	if (val & 0x80)
		m_P |= F_N;
	if (val & 0x40)
		m_P |= F_V;
}

inline M50734::u8 M50734::do_asl(u8 v)
{
	m_P &= ~(F_N | F_Z | F_C);
	u8 r = u8(v << 1);
	if (!r)
		m_P |= F_Z;
	else if (int8_t(r) < 0)
		m_P |= F_N;
	if (v & 0x80)
		m_P |= F_C;
	return r;
}

inline M50734::u8 M50734::do_lsr(u8 v)
{
	m_P &= ~(F_N | F_Z | F_C);
	if (v & 1)
		m_P |= F_C;
	v >>= 1;
	if (!v)
		m_P |= F_Z;
	return v;
}

inline M50734::u8 M50734::do_ror(u8 v)
{
	bool c = m_P & F_C;
	m_P &= ~(F_N | F_Z | F_C);
	if (v & 1)
		m_P |= F_C;
	v >>= 1;
	if (c)
		v |= 0x80;
	if (!v)
		m_P |= F_Z;
	else if (int8_t(v) < 0)
		m_P |= F_N;
	return v;
}

inline M50734::u8 M50734::do_rol(u8 v)
{
	bool c = m_P & F_C;
	m_P &= ~(F_N | F_Z | F_C);
	if (v & 0x80)
		m_P |= F_C;
	v = u8(v << 1);
	if (c)
		v |= 0x01;
	if (!v)
		m_P |= F_Z;
	else if (int8_t(v) < 0)
		m_P |= F_N;
	return v;
}

// m740.cpp: the T-flag forms work on m_TMP (the byte at zero page X)
inline void M50734::do_sbc_dt(u8 val)
{
	u8 c = m_P & F_C ? 0 : 1;
	m_P &= ~(F_N | F_V | F_Z | F_C);
	u16 diff = u16(m_TMP - val - c);
	u8 al = u8((m_TMP & 15) - (val & 15) - c);
	if (int8_t(al) < 0)
		al -= 6;
	u8 ah = u8((m_TMP >> 4) - (val >> 4) - (int8_t(al) < 0));
	if (!u8(diff))
		m_P |= F_Z;
	else if (diff & 0x80)
		m_P |= F_N;
	if ((m_TMP ^ val) & (m_TMP ^ diff) & 0x80)
		m_P |= F_V;
	if (!(diff & 0xff00))
		m_P |= F_C;
	if (int8_t(ah) < 0)
		ah -= 6;
	m_TMP = u16((ah << 4) | (al & 15));
}

inline void M50734::do_sbc_ndt(u8 val)
{
	u16 diff = u16(m_TMP - val - (m_P & F_C ? 0 : 1));
	m_P &= ~(F_N | F_V | F_Z | F_C);
	if (!u8(diff))
		m_P |= F_Z;
	else if (int8_t(diff) < 0)
		m_P |= F_N;
	if ((m_TMP ^ val) & (m_TMP ^ diff) & 0x80)
		m_P |= F_V;
	if (!(diff & 0xff00))
		m_P |= F_C;
	m_TMP = diff;
}

inline void M50734::do_sbct(u8 val)
{
	if (m_P & F_D)
		do_sbc_dt(val);
	else
		do_sbc_ndt(val);
}

inline void M50734::do_adc_dt(u8 val)
{
	u8 c = m_P & F_C ? 1 : 0;
	m_P &= ~(F_N | F_V | F_Z | F_C);
	u8 al = u8((m_TMP & 15) + (val & 15) + c);
	if (al > 9)
		al += 6;
	u8 ah = u8((m_TMP >> 4) + (val >> 4) + (al > 15));
	if (!u8(m_TMP + val + c))
		m_P |= F_Z;
	else if (ah & 8)
		m_P |= F_N;
	if (~(m_TMP ^ val) & (m_TMP ^ (ah << 4)) & 0x80)
		m_P |= F_V;
	if (ah > 9)
		ah += 6;
	if (ah > 15)
		m_P |= F_C;
	m_TMP = u16((ah << 4) | (al & 15));
}

inline void M50734::do_adc_ndt(u8 val)
{
	u16 sum = u16(m_TMP + val + (m_P & F_C ? 1 : 0));
	m_P &= ~(F_N | F_V | F_Z | F_C);
	if (!u8(sum))
		m_P |= F_Z;
	else if (int8_t(sum) < 0)
		m_P |= F_N;
	if (~(m_TMP ^ val) & (m_TMP ^ sum) & 0x80)
		m_P |= F_V;
	if (sum & 0xff00)
		m_P |= F_C;
	m_TMP = sum;
}

inline void M50734::do_adct(u8 val)
{
	if (m_P & F_D)
		do_adc_dt(val);
	else
		do_adc_ndt(val);
}

inline void M50734::irq_acknowledge()
{
	const unsigned line = unsigned(0xfffc - m_irq_vector) / 2;
	if (line < 5)
		irqTaken[line]++;
}

void M50734::jam()
{
	m_halt = HALT_JAM;
	m_jamPc = m_PPC;
}

#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wconversion"
#endif
#include "m740_ops.inc"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// ---------------------------------------------------------------------------------------------
// Reset and the run loop
// ---------------------------------------------------------------------------------------------

void M50734::io(StateIo &s)
{
	u32 tag = 0x4d353001; // "M50", version 1
	s.io(tag);
	if (tag != 0x4d353001) {
		s.fail();
		return;
	}
	// CPU
	s.all(m_PPC, m_NPC, m_PC, m_SP, m_TMP, m_TMP2, m_A, m_X, m_Y, m_P, m_IR);
	s.all(m_inst_state_base, m_state, m_irq_state, m_irq_sampled, m_irq_taken, m_sync);
	s.all(m_irq_multiplex, m_irq_vector, m_halt, m_jamPc, m_cycles);
	s.all(irqTaken, brkTaken);
	// peripherals
	s.all(m_ev, m_nextEvent);
	s.all(m_port_latch, m_port_direction, m_port_out, m_p1_latch, m_p0_function, m_p2_p3_function);
	s.all(m_ad_control, m_ad_register, m_prescaler_reload, m_timer_reload, m_step_counter);
	s.all(m_phase_counter, m_smcon, m_tx_count, m_tx_reload, m_cntr_out, m_timer_w_count);
	s.all(m_timer_w_base, m_wdout, m_sio_data, m_sio_counter, m_int_state, m_cntr_state);
	s.all(m_interrupt_control, m_ic_pending);
	// UART: the queued bytes in order, from the next one to receive
	s.all(m_ucon, m_usts, m_utx, m_urx, m_timerB, m_txPhase, m_rxBusy, m_rxCur, m_rxLineFree);
	u32 queued = u32((m_rxHead - m_rxTail) & (kRxQueue - 1));
	s.io(queued);
	if (!s.saving() && queued >= u32(kRxQueue)) {
		s.fail();
		return;
	}
	for (u32 i = 0; i < queued; i++) {
		u8 b = m_rxQueue[(m_rxTail + int(i)) & (kRxQueue - 1)];
		s.io(b);
		if (!s.saving())
			m_rxQueue[i] = b;
	}
	if (!s.saving()) {
		m_rxTail = 0;
		m_rxHead = int(queued);
		// a blob that would send execute() or run() off its tables
		if (m_state < 0 || m_state > STATE_RESET || (m_state != STATE_RESET && (m_state & 0xff) != m_IR) ||
		    (m_inst_state_base != 0 && m_inst_state_base != 0x100) || m_halt > HALT_JAM)
			s.fail();
		// or that would make it work off an age of timer events
		schedule(EV_COUNT, NEVER);
		if ((m_cycles >> 62) != 0 || (m_nextEvent < m_cycles && m_cycles - m_nextEvent > 1 << 20))
			s.fail();
	}
}

void M50734::reset(bool powerOn)
{
	if (powerOn) {
		// m6502_device::init and m50734_device's constructor
		m_PPC = m_NPC = m_PC = 0;
		m_A = 0;
		m_X = 0x80;
		m_Y = 0;
		m_P = 0x36 & ~F_T; // port: MAME's 0x36 has T set while the decode starts in the normal state
		m_TMP = 0;
		m_TMP2 = 0;
		m_IR = 0;
		std::fill(std::begin(m_ev), std::end(m_ev), NEVER);
		std::fill(std::begin(m_port_latch), std::end(m_port_latch), 0);
		m_p1_latch = 0;
		m_ad_control = 0;
		m_ad_register = 0;
		std::fill(std::begin(m_prescaler_reload), std::end(m_prescaler_reload), 0xff);
		std::fill(std::begin(m_timer_reload), std::end(m_timer_reload), 0xff);
		m_step_counter[0] = m_step_counter[1] = 0;
		m_phase_counter = 0;
		m_tx_count = 0;
		m_tx_reload = 0xffff;
		m_sio_data = 0;
		m_timerB = 0;
		m_utx = m_urx = 0;
		std::fill(std::begin(irqTaken), std::end(irqTaken), 0);
		brkTaken = 0;
	}

	// m6502_device::device_reset, m740_device::device_reset
	m_state = STATE_RESET;
	m_inst_state_base = 0;
	m_P &= ~F_T; // port: keep T in step with the normal-state decode
	m_irq_taken = false;
	m_irq_sampled = false;
	m_sync = false;
	m_irq_state = false;
	m_irq_multiplex = 0;
	m_irq_vector = 0xfffc;
	m_halt = HALT_NONE;

	// m50734_device::device_reset
	m_SP = 0x01ff;
	std::fill(std::begin(m_port_direction), std::end(m_port_direction), 0);
	m_p0_function = 0;
	m_p2_p3_function = 0;
	m_cntr_out = false;
	m_ad_control |= 0x04;
	m_ev[EV_AD] = NEVER;
	m_smcon[0] = m_smcon[1] = 0;
	std::fill(std::begin(m_interrupt_control), std::end(m_interrupt_control), 0);
	std::fill(std::begin(m_ic_pending), std::end(m_ic_pending), 0);
	m_int_state[0] = m_int_state[1] = false;
	m_cntr_state = false;
	m_sio_counter = 0;
	m_ev[EV_SIO] = NEVER;
	m_ev[EV_TS] = NEVER;
	m_timer_w_count = 0xff;
	m_timer_w_base = m_cycles;
	m_ev[EV_TW] = m_cycles + u64(m_timer_w_count) * 4096;
	if (m_wdout && m_bus)
		m_bus->wdOut(false);
	m_wdout = false;

	// UART (data sheet Fig. 22: UART control register 00 at reset; TE 0 clears TI)
	m_ucon = 0;
	m_usts = 0;
	m_ev[EV_UTX] = NEVER;
	m_ev[EV_URX] = NEVER;
	m_rxHead = m_rxTail = 0;
	m_rxBusy = false;
	m_rxLineFree = m_cycles;

	m_ev[EV_TX] = NEVER;
	set_timer_x(0x0200);
	schedule(EV_COUNT, NEVER);
	set_irq_lines();
	for (int n = 0; n < 4; n++)
		port_update(n, true);
}

int M50734::run(int cycles)
{
	const u64 start = m_cycles;
	const u64 end = start + u64(cycles > 0 ? cycles : 0);
	while (m_cycles < end) {
		if (m_halt != HALT_NONE) {
			if (m_halt != HALT_JAM && m_irq_state) {
				// port: WIT and STP end when an interrupt is requested; the interrupt is taken at
				// once (MAME's fetch after the wait doesn't sample, so it takes one more instruction)
				m_halt = HALT_NONE;
				m_irq_sampled = true;
				prefetch_start();
				m_IR = read_sync(m_PC);
				prefetch_end();
				m_state = m_IR | m_inst_state_base;
				continue;
			}
			m_cycles = std::min(end, std::max(m_cycles, m_nextEvent));
			if (m_cycles >= m_nextEvent)
				update_peripherals();
			continue;
		}
		if (m_state != STATE_RESET) {
			m_PPC = m_NPC;
			if (m_trace)
				m_trace(m_traceCtx, m_NPC, m_IR);
		}
		execute(m_state);
		m_state = m_IR | m_inst_state_base;
	}
	return int(m_cycles - start);
}

// ---------------------------------------------------------------------------------------------
// Interrupts (m740_device::set_irq_line, m50734_device::request_interrupt etc.)
// ---------------------------------------------------------------------------------------------

// The M740 lines and their vectors: 0 FFFC, 1 FFFA, 2 FFF8, 3 FFF6, 4 FFF4. MAME drives them from
// m50734_device::update_interrupt_lines; here they are worked out again from the registers on
// every change (each request bit is paired with the enable bit below it).
void M50734::set_irq_lines()
{
	u8 act[3];
	for (int reg = 0; reg < 3; reg++) {
		const u8 eff = m_interrupt_control[reg] | m_ic_pending[reg];
		act[reg] = eff & (eff >> 1);
	}
	// port: the UART's receive interrupt (RIE, UCON bit 4, and RI, USTS bit 0) shares FFFA with
	// _INT1 (data sheet Table 1 and Fig. 1, Fig. 3)
	const bool ri = BIT(m_ucon, 4) && BIT(m_usts, 0);
	u32 mux = 0;
	if (act[0] & 0x04) mux |= 1 << 0;          // _INT2
	if ((act[0] & 0x01) || ri) mux |= 1 << 1;  // _INT1, RI
	if (act[1] & 0x15) mux |= 1 << 2;          // timers 1-3
	if (act[0] & 0x50) mux |= 1 << 3;          // horizontal, vertical counter empty
	if (act[2] & 0x50) mux |= 1 << 4;          // timer X, CNTR
	m_irq_multiplex = mux;
	m_irq_state = mux != 0;
	if (m_irq_state) {
		int i = 0;
		while (!(mux & (1u << i)))
			i++;
		m_irq_vector = u16(0xfffc - 2 * i);
	}
}

// MAME: "Request bits are set by hardware and cleared by software. The 740 family writes a
// hardware request into the register at the end of the instruction during which it was raised
// [...] The interrupt line is driven at once; only the bit's visibility to software waits."
void M50734::request_interrupt(int reg, u8 mask)
{
	m_ic_pending[reg] |= mask;
	set_irq_lines();
}

void M50734::interrupt_control_w(int offset, u8 data)
{
	if (offset == 1)
		data &= 0x3f;

	// Request bits (ICON1 7,5,3,1; ICON2 5,3,1; ICON3 7,5) can be cleared but not set by software
	static constexpr u8 REQUEST_BITS[3] = {0xaa, 0x2a, 0xa0};
	const int reg = 2 - offset;
	const u8 req = REQUEST_BITS[reg];
	data = u8((data & ~req) | (data & m_interrupt_control[reg] & req));

	m_interrupt_control[reg] = data;
	if (offset == 0) {
		const bool tx_run = timer_x_running();
		if (!tx_run && m_ev[EV_TX] != NEVER) {
			m_tx_count = get_timer_x();
			schedule(EV_TX, NEVER);
		} else if (tx_run && m_ev[EV_TX] == NEVER && (m_tx_count != 0 || m_tx_reload != 0))
			schedule(EV_TX, m_cycles + 4 * u64(m_tx_count != 0 ? m_tx_count : m_tx_reload + 1));
	}
	set_irq_lines();
}

void M50734::setInt1(bool level)
{
	const bool asserted = !level;
	if (m_int_state[0] == asserted)
		return;
	if (m_cycles >= m_nextEvent)
		update_peripherals();
	m_int_state[0] = asserted;
	if (!asserted) {
		m_p1_latch = m_bus->portIn(1);
		return;
	}
	// port: the data sheet (page 2-626) sets BUSYout on _INT1's falling edge; MAME on its rising edge
	if (BIT(m_p0_function, 3) && !BIT(m_port_latch[0], 3)) {
		m_port_latch[0] |= 0x08;
		port_update(0);
	}
	request_interrupt(0, 0x02);
}

void M50734::setInt2(bool level)
{
	const bool asserted = !level;
	if (m_int_state[1] == asserted)
		return;
	if (m_cycles >= m_nextEvent)
		update_peripherals();
	m_int_state[1] = asserted;
	if (asserted)
		request_interrupt(0, 0x08);
}

void M50734::setCntr(bool level)
{
	if (m_cntr_state == level)
		return;
	if (m_cycles >= m_nextEvent)
		update_peripherals();
	m_cntr_state = level;
	if (level != BIT(m_interrupt_control[2], 3))
		return;
	request_interrupt(2, 0x80);
	timer_x_event_count();
}

// ---------------------------------------------------------------------------------------------
// Peripheral events
// ---------------------------------------------------------------------------------------------

void M50734::schedule(int ev, u64 when)
{
	if (ev < EV_COUNT)
		m_ev[ev] = when;
	u64 next = NEVER;
	for (u64 t : m_ev)
		next = std::min(next, t);
	m_nextEvent = next;
}

void M50734::update_peripherals()
{
	while (m_nextEvent <= m_cycles) {
		int ev = 0;
		for (int i = 1; i < EV_COUNT; i++)
			if (m_ev[i] < m_ev[ev])
				ev = i;
		const u64 t = m_ev[ev];
		m_ev[ev] = NEVER;
		fire(ev, t);
		schedule(EV_COUNT, NEVER);
	}
}

void M50734::fire(int ev, u64 t)
{
	switch (ev) {
	case EV_T1: case EV_T2: case EV_T3:
		timer_interrupt(ev - EV_T1, t);
		break;
	case EV_TX:
		timer_x_underflow(t);
		break;
	case EV_TS:
		// terminal count sets the P04 latch, ending the strobe the program began by clearing it
		if (BIT(m_p0_function, 4) && !BIT(m_port_latch[0], 4)) {
			m_port_latch[0] |= 0x10;
			port_update(0);
		}
		break;
	case EV_TW:
		// port: WDout goes high when timer W reaches 00 and stays so until reset (data sheet,
		// page 2-635 and 2-647); MAME has no WDout
		if (!m_wdout) {
			m_wdout = true;
			m_bus->wdOut(true);
		}
		break;
	case EV_AD:
		m_ad_register = m_bus->analogIn(m_ad_control & 0x03);
		m_ad_control |= 0x04;
		break;
	case EV_SIO:
		sio_clock(t);
		break;
	case EV_UTX:
		m_usts |= 0x02; // TI
		if (BIT(m_p0_function, 6))
			m_bus->txByte(m_utx);
		break;
	case EV_URX:
		uart_rx_done(t);
		break;
	}
}

// ---------------------------------------------------------------------------------------------
// Ports
// ---------------------------------------------------------------------------------------------

M50734::u8 M50734::phase_output(int which) const
{
	// MAME: Figure 11 of the M50734SP/FP data sheet; 1-2 phase 9,1,3,2,6,4,c,8, 2-2 phase 9,3,6,c
	static constexpr u8 PHASE_2_2[4] = {0x9, 0x3, 0x6, 0xc};
	static constexpr u8 PHASE_1_2[8] = {0x9, 0x1, 0x3, 0x2, 0x6, 0x4, 0xc, 0x8};
	const u8 phase = (m_phase_counter >> (which * 4)) & 7;
	return BIT(m_smcon[which], 0) ? PHASE_1_2[phase] : PHASE_2_2[phase & 3];
}

M50734::u8 M50734::port_pins(int n) const
{
	u8 data = u8((m_port_latch[n] & m_port_direction[n]) | (m_pull[n] & ~m_port_direction[n]));
	if (n == 0) {
		// port: P0's function outputs (data sheet Fig. 23, 25); BUSYout and STBout are the latch,
		// set by hardware, as MAME has them
		if (BIT(m_p0_function, 2) && BIT(m_port_direction[0], 2))
			data = u8((data & ~0x04) | (m_cntr_out ? 0x04 : 0));
		if (BIT(m_p0_function, 5) && BIT(m_port_direction[0], 5))
			data |= 0x20; // _DME, high between data accesses
		if (BIT(m_p0_function, 6))
			data |= 0x40; // TxD idle (bytes go out through Bus::txByte)
	} else if (n == 2) {
		// the stepper motor phase outputs replace the port latch when selected
		if (BIT(m_p2_p3_function, 6))
			data = u8((data & 0xf0) | phase_output(0));
		if (BIT(m_p2_p3_function, 7))
			data = u8((data & 0x0f) | (phase_output(1) << 4));
	}
	return data;
}

void M50734::port_update(int n, bool force)
{
	const u8 data = port_pins(n);
	if (data == m_port_out[n] && !force)
		return;
	m_port_out[n] = data;
	if (m_bus)
		m_bus->portOut(n, data);
}

M50734::u8 M50734::port_r(int n, int offset)
{
	if (offset & 1)
		return m_port_direction[n];
	if (m_port_direction[n] == 0xff)
		return m_port_latch[n];
	return u8((m_bus->portIn(n) & ~m_port_direction[n]) | (m_port_latch[n] & m_port_direction[n]));
}

void M50734::port_w(int n, int offset, u8 data)
{
	if (offset & 1)
		m_port_direction[n] = data;
	else
		m_port_latch[n] = data;
	port_update(n);
}

// ---------------------------------------------------------------------------------------------
// Timers 1-3 and the stepper counters
// ---------------------------------------------------------------------------------------------

void M50734::step_motor(int which)
{
	if (BIT(m_smcon[which], 2))
		clock_motor(which);
}

void M50734::clock_motor(int which)
{
	if (--m_step_counter[which] == 0)
		request_interrupt(0, u8(0x20 << (which * 2)));
	m_phase_counter = u8((m_phase_counter + ((BIT(m_smcon[which], 1) ? 7 : 1) << (which * 4))) & 0x77);
	port_update(2);
}

void M50734::timer_interrupt(int n, u64 t)
{
	request_interrupt(1, u8(1 << (n * 2 + 1)));
	if (n == 2)
		step_motor(0); // timer 3 steps HC
	else if (n == 0)
		step_motor(1); // timer 1 steps VC
	// reload timer and prescaler
	m_ev[EV_T1 + n] = t + 4 * u64(m_prescaler_reload[n] + 1) * (m_timer_reload[n] + 1);
}

M50734::u8 M50734::timer_r(int offset)
{
	const int n = offset >> 1;
	if (m_ev[EV_T1 + n] == NEVER)
		return 0;
	const u64 ticks = (m_ev[EV_T1 + n] - m_cycles) / 4;
	const u8 pre = m_prescaler_reload[n];
	if (offset & 1)
		return u8(std::min<u64>(ticks / (pre + 1), 0xff));
	return u8(ticks % (pre + 1));
}

void M50734::timer_w(int offset, u8 data)
{
	const int n = offset >> 1;
	const u64 ticks = m_ev[EV_T1 + n] != NEVER ? (m_ev[EV_T1 + n] - m_cycles) / 4 : 0x10000;
	const u8 pre = m_prescaler_reload[n];
	if (offset & 1) {
		// port: MAME has data * pre here, which drops a prescaler count per timer count from the
		// first period
		m_timer_reload[n] = data;
		schedule(EV_T1 + n, m_cycles + 4 * (u64(data) * (pre + 1) + ticks % (pre + 1) + 1));
	} else {
		m_prescaler_reload[n] = data;
		schedule(EV_T1 + n, m_cycles + 4 * u64(data + 1) * (std::min<u64>(ticks / (pre + 1), 0xff) + 1));
	}
}

// ---------------------------------------------------------------------------------------------
// Timer X
// ---------------------------------------------------------------------------------------------

bool M50734::timer_x_running() const
{
	const u8 c = m_interrupt_control[2];
	return (c & 3) != 2 && !BIT(c, 2); // MAME: modes other than event count, count stop bit clear
}

M50734::u16 M50734::get_timer_x() const
{
	if (m_ev[EV_TX] != NEVER) {
		const u64 count = (m_ev[EV_TX] - m_cycles) / 4;
		return count > m_tx_reload ? 0 : u16(count);
	}
	return m_tx_count;
}

void M50734::set_timer_x(u16 count)
{
	m_tx_reload = count;
	if (timer_x_running())
		schedule(EV_TX, m_cycles + 4 * u64(count));
	else
		m_tx_count = count;
}

void M50734::timer_x_underflow(u64 t)
{
	request_interrupt(2, 0x20);
	if ((m_interrupt_control[2] & 3) == 1) {
		// port: pulse output mode, CNTR changes polarity at every underflow (data sheet page 2-634)
		m_cntr_out = !m_cntr_out;
		port_update(0);
	}
	if (m_tx_reload != 0)
		m_ev[EV_TX] = t + 4 * u64(m_tx_reload + 1);
	else
		m_tx_count = 0;
}

// port: event count mode counts the CNTR edges (data sheet page 2-634); MAME doesn't count them
void M50734::timer_x_event_count()
{
	if ((m_interrupt_control[2] & 3) != 2 || BIT(m_interrupt_control[2], 2))
		return;
	if (m_tx_count == 0) {
		m_tx_count = m_tx_reload;
		return;
	}
	if (--m_tx_count == 0)
		request_interrupt(2, 0x20);
}

// ---------------------------------------------------------------------------------------------
// Timer W (watchdog), the clocked serial I/O
// ---------------------------------------------------------------------------------------------

// free-running 8-bit counter behind a 10-bit prescaler on f(Xin)/16
M50734::u8 M50734::timer_w_r() const
{
	return u8(m_timer_w_count - u8((m_cycles - m_timer_w_base) / (4 * 1024)));
}

void M50734::timer_w_w(u8 data)
{
	m_timer_w_count = data;
	m_timer_w_base = m_cycles;
	if (!m_wdout)
		schedule(EV_TW, m_cycles + u64(data ? data : 256) * 4096);
}

// port: f(Xin)/4 per bit (data sheet page 2-643), one bit per bus cycle; MAME's half-periods of
// 2 Xin clocks are rounded to the cycle
void M50734::sio_w(u8 data)
{
	m_sio_data = data;
	m_sio_counter = 8;
	m_bus->sioOut(BIT(data, 7));
	m_bus->sclkOut(false);
	schedule(EV_SIO, m_cycles + 1);
}

void M50734::sio_clock(u64 t)
{
	// MSB out first, the level on Sio re-enters at the LSB
	const int in = m_bus->sioIn() ? 1 : 0;
	m_bus->sclkOut(true);
	m_sio_data = u8((m_sio_data << 1) | in);
	if (--m_sio_counter == 0)
		return;
	m_bus->sclkOut(false);
	m_bus->sioOut(BIT(m_sio_data, 7));
	m_ev[EV_SIO] = t + 1;
}

// ---------------------------------------------------------------------------------------------
// UART (not in MAME: data sheet pages 2-639 to 2-642)
// ---------------------------------------------------------------------------------------------

// UCON (00E6): 7 RE, 6 TE, 4 RIE, 3 MUX (timer B on f(Xin)/8 or /32), 2 EP/OP, 1 PEN, 0 CH7/8.
void M50734::uart_control_w(u8 data)
{
	const u8 old = m_ucon;
	m_ucon = data & 0xdf;
	if (BIT(old, 6) && !BIT(m_ucon, 6)) {
		// TE 0: the transmitter goes to its initial state and TI is cleared
		m_usts &= ~0x02;
		schedule(EV_UTX, NEVER);
	} else if (!BIT(old, 6) && BIT(m_ucon, 6)) {
		// port: TE 1 with nothing written: the transmitter is empty, TI set at once (the data
		// sheet doesn't say; programs wait for TI before writing the transmit register)
		m_usts |= 0x02;
		m_txPhase = m_cycles;
	}
	if (BIT(old, 7) && !BIT(m_ucon, 7))
		m_usts &= ~0x1d; // RE 0 clears RI, PE, FE and OE
	set_irq_lines();
}

// a write to the transmit shift register (00E4) clears TI; the frame starts at the next edge of
// the transmit clock (timer B / 16, running from when TE was set) and TI is set as its stop bit ends
void M50734::uart_tx_w(u8 data)
{
	m_utx = data;
	if (!BIT(m_ucon, 6))
		return;
	m_usts &= ~0x02;
	const u64 bit = uart_bit_cycles();
	const u64 into = (m_cycles - m_txPhase) % bit;
	const u64 begin = m_cycles + (into ? bit - into : 0);
	schedule(EV_UTX, begin + bit * u64(uart_frame_bits()));
}

void M50734::rxByte(u8 data)
{
	if (((m_rxHead + 1) & (kRxQueue - 1)) == m_rxTail)
		return; // full
	m_rxQueue[m_rxHead] = data;
	m_rxHead = (m_rxHead + 1) & (kRxQueue - 1);
	if (!m_rxBusy)
		uart_rx_start(m_cycles);
}

void M50734::uart_rx_start(u64 t)
{
	if (m_rxHead == m_rxTail) {
		m_rxBusy = false;
		return;
	}
	m_rxCur = m_rxQueue[m_rxTail];
	m_rxTail = (m_rxTail + 1) & (kRxQueue - 1);
	m_rxBusy = true;
	const u64 begin = std::max(t, m_rxLineFree);
	const u64 bit = uart_bit_cycles();
	const int frame = uart_frame_bits();
	m_rxLineFree = begin + bit * u64(frame);
	// RI as the stop bit is sampled, half a bit into it (Fig. 15)
	schedule(EV_URX, begin + bit * u64(frame) - bit / 2);
}

void M50734::uart_rx_done(u64 t)
{
	if (BIT(m_ucon, 7)) {
		if (BIT(m_usts, 0))
			m_usts |= 0x10; // OE: the next byte reached the buffer while RI was still set
		m_urx = BIT(m_ucon, 0) ? m_rxCur : (m_rxCur & 0x7f);
		m_usts |= 0x01; // RI (byte-level input: no parity or framing errors)
		set_irq_lines();
	}
	m_rxBusy = false;
	uart_rx_start(t);
}

// ---------------------------------------------------------------------------------------------
// Special function registers (MAME's internal_map, plus 00E4-00E7 and 00FB)
// ---------------------------------------------------------------------------------------------

M50734::u8 M50734::sfr_read(u8 a)
{
	if (m_cycles >= m_nextEvent)
		update_peripherals();
	switch (a) {
	case 0xda: return u8(get_timer_x());
	case 0xdb: return u8(get_timer_x() >> 8);
	case 0xdc: case 0xdd: case 0xde: case 0xdf: case 0xe0: case 0xe1: return timer_r(a - 0xdc);
	case 0xe2: case 0xe3: return m_step_counter[a - 0xe2];
	case 0xe4: return m_utx;
	case 0xe5: return m_urx;
	case 0xe6: return m_ucon;
	case 0xe7: return m_usts;
	case 0xe8: return m_sio_data;
	case 0xe9: return m_ad_control;
	case 0xea: return m_ad_register;
	case 0xeb: return m_bus->portIn(4) & 0x0f; // P4 has only 4 pins and no output drivers
	case 0xec: return m_phase_counter;
	case 0xed: return m_p2_p3_function;
	case 0xee: case 0xef: return port_r(3, a - 0xee);
	case 0xf0: case 0xf1: return port_r(2, a - 0xf0);
	case 0xf2: return m_int_state[0] ? m_bus->portIn(1) : m_p1_latch; // transparent while _INT1 is low
	case 0xf3: case 0xf4: return port_r(1, a - 0xf3);
	case 0xf5: return m_p0_function;
	case 0xf6: case 0xf7: return port_r(0, a - 0xf6);
	case 0xf8: case 0xf9: return m_smcon[a - 0xf8];
	case 0xfa:
		if (m_ev[EV_TS] == NEVER)
			return 0;
		return u8(std::min<u64>((m_ev[EV_TS] - m_cycles) / timer_s_divider(), 0xff));
	case 0xfb: return m_timerB;
	case 0xfc: return timer_w_r();
	case 0xfd: case 0xfe: case 0xff: return interrupt_control_r(a - 0xfd);
	}
	return 0xff;
}

void M50734::sfr_write(u8 a, u8 d)
{
	if (m_cycles >= m_nextEvent)
		update_peripherals();
	switch (a) {
	case 0xda: set_timer_x(u16(d | (m_tx_reload & 0xff00))); break;
	case 0xdb: set_timer_x(u16((d << 8) | (m_tx_reload & 0x00ff))); break;
	case 0xdc: case 0xdd: case 0xde: case 0xdf: case 0xe0: case 0xe1: timer_w(a - 0xdc, d); break;
	case 0xe2: case 0xe3: m_step_counter[a - 0xe2] = d; break;
	case 0xe4: uart_tx_w(d); break;
	case 0xe5:
		m_usts &= ~0x1d; // a write to the receive buffer clears RI, PE, FE and OE
		set_irq_lines();
		break;
	case 0xe6: uart_control_w(d); break;
	case 0xe7: break; // the status register can only be read
	case 0xe8: sio_w(d); break;
	case 0xe9:
		m_ad_control = d & 0x03;
		schedule(EV_AD, m_cycles + 72); // 36 us at 8 MHz
		break;
	case 0xec:
		m_phase_counter = d & 0x77; // HPHC and VPHC are 3-bit counters
		port_update(2);
		break;
	case 0xed:
		m_p2_p3_function = d & 0xc7;
		port_update(2);
		break;
	case 0xee: case 0xef: port_w(3, a - 0xee, d); break;
	case 0xf0: case 0xf1: port_w(2, a - 0xf0, d); break;
	case 0xf3: case 0xf4: port_w(1, a - 0xf3, d); break;
	case 0xf5:
		m_p0_function = d;
		port_update(0);
		break;
	case 0xf6: case 0xf7: port_w(0, a - 0xf6, d); break;
	case 0xf8: case 0xf9:
		// bit 3 triggers a single shot and is not stored (MAME)
		m_smcon[a - 0xf8] = d & 0x07;
		port_update(2);
		if (BIT(d, 3))
			clock_motor(a - 0xf8);
		break;
	case 0xfa: schedule(EV_TS, m_cycles + timer_s_divider() * (u64(d) + 1)); break;
	case 0xfb: m_timerB = d; break;
	case 0xfc: timer_w_w(d); break;
	case 0xfd: case 0xfe: case 0xff: interrupt_control_w(a - 0xfd, d); break;
	}
}

} // namespace r100
