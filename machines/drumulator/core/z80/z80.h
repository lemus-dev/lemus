// license:BSD-3-Clause
// copyright-holders:Juergen Buchmueller
// Ported from MAME 0.266 (tag mame0266) src/devices/cpu/z80/z80.h and z80.cpp: a standalone Z80
// (Zilog NMOS) for the Lemus Drumulator, without MAME's device framework. See README.md.
#pragma once

#include <cstdint>

namespace drumulator {

// Everything the CPU does to the outside world. The core calls these from inside step(); at each
// call Z80::cycles() is the T-state at which that bus cycle starts.
struct Z80Bus {
	virtual ~Z80Bus() = default;
	virtual uint8_t read(uint16_t addr) = 0;          // memory read (opcode fetch too)
	virtual void write(uint16_t addr, uint8_t v) = 0;
	virtual uint8_t in(uint16_t port) = 0;            // full 16-bit port address as the Z80 puts it on the bus
	virtual void out(uint16_t port, uint8_t v) = 0;
	virtual uint8_t irqAck() = 0;                     // data bus during interrupt acknowledge (IM 2 vector low byte, IM 0 opcode)
	virtual void reti() {}                            // the CPU executed RETI (ED 4D), for the daisy chain
};

class Z80 {
public:
	explicit Z80(Z80Bus &bus);

	// The /RESET input: PC = 0, I = R = 0, IFF1 = IFF2 = 0, IM 0, out of HALT. Other registers keep
	// their values (the constructor sets them the way MAME's device_start does).
	void reset();

	// Executes one instruction, or accepts a pending NMI / INT (and returns without running the
	// handler's first instruction), or runs one 4 T-state HALT cycle. Returns the T-states used.
	int step();

	// The /INT line, level-sensitive (asserted = low on the pin). Sampled before each step().
	void setIrq(bool asserted) { m_irq_state = asserted ? 1 : 0; }
	// /NMI: nmi() is one falling edge; setNmi() drives the line and takes the edge itself.
	void nmi() { m_nmi_pending = 1; }
	void setNmi(bool asserted)
	{
		if (!m_nmi_state && asserted)
			m_nmi_pending = 1;
		m_nmi_state = asserted ? 1 : 0;
	}

	// T-states run since construction. It advances bus cycle by bus cycle inside step(), so a bus
	// callback can read the exact T-state of its access.
	uint64_t cycles() const { return m_cycles; }
	uint16_t pc() const { return m_pc.w.l; }
	bool halted() const { return m_halt != 0; }

	// The whole CPU, for plugin save/restore.
	struct State {
		uint16_t pc, sp, af, bc, de, hl, ix, iy, wz;
		uint16_t af2, bc2, de2, hl2;
		uint16_t prvpc;     // PC of the last instruction started
		uint8_t i, r;       // r: all 8 bits as LD A,R reads them
		uint8_t im, iff1, iff2;
		uint8_t halted;
		uint8_t afterEi;    // the instruction just run was EI (INT not accepted before the next)
		uint8_t afterLdair; // the instruction just run was LD A,I / LD A,R
		uint8_t q, qtemp;   // the flag-change latch SCF/CCF read for X/Y
		uint8_t irqLine, nmiLine, nmiPending;
		uint64_t cycles;
	};
	State state() const;
	void setState(const State &s);

private:
	using u8 = uint8_t;
	using u16 = uint16_t;
	using u32 = uint32_t;
	using s8 = int8_t;

	// MAME's PAIR (emu/emucore.h): a 32-bit register with byte and word views.
	union PAIR {
#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
		struct { u8 h3, h2, h, l; } b;
		struct { u16 h, l; } w;
#else
		struct { u8 l, h, h2, h3; } b;
		struct { u16 l, h; } w;
#endif
		u32 d;
	};

	// The flag tables MAME builds in device_start, shared read-only by every instance.
	struct Tables;
	static const Tables &tables();

#define DRUMULATOR_Z80_PROTOTYPES(prefix) \
	void prefix##_00(); void prefix##_01(); void prefix##_02(); void prefix##_03(); \
	void prefix##_04(); void prefix##_05(); void prefix##_06(); void prefix##_07(); \
	void prefix##_08(); void prefix##_09(); void prefix##_0a(); void prefix##_0b(); \
	void prefix##_0c(); void prefix##_0d(); void prefix##_0e(); void prefix##_0f(); \
	void prefix##_10(); void prefix##_11(); void prefix##_12(); void prefix##_13(); \
	void prefix##_14(); void prefix##_15(); void prefix##_16(); void prefix##_17(); \
	void prefix##_18(); void prefix##_19(); void prefix##_1a(); void prefix##_1b(); \
	void prefix##_1c(); void prefix##_1d(); void prefix##_1e(); void prefix##_1f(); \
	void prefix##_20(); void prefix##_21(); void prefix##_22(); void prefix##_23(); \
	void prefix##_24(); void prefix##_25(); void prefix##_26(); void prefix##_27(); \
	void prefix##_28(); void prefix##_29(); void prefix##_2a(); void prefix##_2b(); \
	void prefix##_2c(); void prefix##_2d(); void prefix##_2e(); void prefix##_2f(); \
	void prefix##_30(); void prefix##_31(); void prefix##_32(); void prefix##_33(); \
	void prefix##_34(); void prefix##_35(); void prefix##_36(); void prefix##_37(); \
	void prefix##_38(); void prefix##_39(); void prefix##_3a(); void prefix##_3b(); \
	void prefix##_3c(); void prefix##_3d(); void prefix##_3e(); void prefix##_3f(); \
	void prefix##_40(); void prefix##_41(); void prefix##_42(); void prefix##_43(); \
	void prefix##_44(); void prefix##_45(); void prefix##_46(); void prefix##_47(); \
	void prefix##_48(); void prefix##_49(); void prefix##_4a(); void prefix##_4b(); \
	void prefix##_4c(); void prefix##_4d(); void prefix##_4e(); void prefix##_4f(); \
	void prefix##_50(); void prefix##_51(); void prefix##_52(); void prefix##_53(); \
	void prefix##_54(); void prefix##_55(); void prefix##_56(); void prefix##_57(); \
	void prefix##_58(); void prefix##_59(); void prefix##_5a(); void prefix##_5b(); \
	void prefix##_5c(); void prefix##_5d(); void prefix##_5e(); void prefix##_5f(); \
	void prefix##_60(); void prefix##_61(); void prefix##_62(); void prefix##_63(); \
	void prefix##_64(); void prefix##_65(); void prefix##_66(); void prefix##_67(); \
	void prefix##_68(); void prefix##_69(); void prefix##_6a(); void prefix##_6b(); \
	void prefix##_6c(); void prefix##_6d(); void prefix##_6e(); void prefix##_6f(); \
	void prefix##_70(); void prefix##_71(); void prefix##_72(); void prefix##_73(); \
	void prefix##_74(); void prefix##_75(); void prefix##_76(); void prefix##_77(); \
	void prefix##_78(); void prefix##_79(); void prefix##_7a(); void prefix##_7b(); \
	void prefix##_7c(); void prefix##_7d(); void prefix##_7e(); void prefix##_7f(); \
	void prefix##_80(); void prefix##_81(); void prefix##_82(); void prefix##_83(); \
	void prefix##_84(); void prefix##_85(); void prefix##_86(); void prefix##_87(); \
	void prefix##_88(); void prefix##_89(); void prefix##_8a(); void prefix##_8b(); \
	void prefix##_8c(); void prefix##_8d(); void prefix##_8e(); void prefix##_8f(); \
	void prefix##_90(); void prefix##_91(); void prefix##_92(); void prefix##_93(); \
	void prefix##_94(); void prefix##_95(); void prefix##_96(); void prefix##_97(); \
	void prefix##_98(); void prefix##_99(); void prefix##_9a(); void prefix##_9b(); \
	void prefix##_9c(); void prefix##_9d(); void prefix##_9e(); void prefix##_9f(); \
	void prefix##_a0(); void prefix##_a1(); void prefix##_a2(); void prefix##_a3(); \
	void prefix##_a4(); void prefix##_a5(); void prefix##_a6(); void prefix##_a7(); \
	void prefix##_a8(); void prefix##_a9(); void prefix##_aa(); void prefix##_ab(); \
	void prefix##_ac(); void prefix##_ad(); void prefix##_ae(); void prefix##_af(); \
	void prefix##_b0(); void prefix##_b1(); void prefix##_b2(); void prefix##_b3(); \
	void prefix##_b4(); void prefix##_b5(); void prefix##_b6(); void prefix##_b7(); \
	void prefix##_b8(); void prefix##_b9(); void prefix##_ba(); void prefix##_bb(); \
	void prefix##_bc(); void prefix##_bd(); void prefix##_be(); void prefix##_bf(); \
	void prefix##_c0(); void prefix##_c1(); void prefix##_c2(); void prefix##_c3(); \
	void prefix##_c4(); void prefix##_c5(); void prefix##_c6(); void prefix##_c7(); \
	void prefix##_c8(); void prefix##_c9(); void prefix##_ca(); void prefix##_cb(); \
	void prefix##_cc(); void prefix##_cd(); void prefix##_ce(); void prefix##_cf(); \
	void prefix##_d0(); void prefix##_d1(); void prefix##_d2(); void prefix##_d3(); \
	void prefix##_d4(); void prefix##_d5(); void prefix##_d6(); void prefix##_d7(); \
	void prefix##_d8(); void prefix##_d9(); void prefix##_da(); void prefix##_db(); \
	void prefix##_dc(); void prefix##_dd(); void prefix##_de(); void prefix##_df(); \
	void prefix##_e0(); void prefix##_e1(); void prefix##_e2(); void prefix##_e3(); \
	void prefix##_e4(); void prefix##_e5(); void prefix##_e6(); void prefix##_e7(); \
	void prefix##_e8(); void prefix##_e9(); void prefix##_ea(); void prefix##_eb(); \
	void prefix##_ec(); void prefix##_ed(); void prefix##_ee(); void prefix##_ef(); \
	void prefix##_f0(); void prefix##_f1(); void prefix##_f2(); void prefix##_f3(); \
	void prefix##_f4(); void prefix##_f5(); void prefix##_f6(); void prefix##_f7(); \
	void prefix##_f8(); void prefix##_f9(); void prefix##_fa(); void prefix##_fb(); \
	void prefix##_fc(); void prefix##_fd(); void prefix##_fe(); void prefix##_ff();

	DRUMULATOR_Z80_PROTOTYPES(op)
	DRUMULATOR_Z80_PROTOTYPES(cb)
	DRUMULATOR_Z80_PROTOTYPES(dd)
	DRUMULATOR_Z80_PROTOTYPES(ed)
	DRUMULATOR_Z80_PROTOTYPES(fd)
	DRUMULATOR_Z80_PROTOTYPES(xycb)
#undef DRUMULATOR_Z80_PROTOTYPES

	void illegal_1();
	void illegal_2();

	void halt();
	void leave_halt();
	u8 in(u16 port);
	void out(u16 port, u8 value);
	u8 rm(u16 addr);
	u8 rm_reg(u16 addr);
	void rm16(u16 addr, PAIR &r);
	void wm(u16 addr, u8 value);
	void wm16(u16 addr, PAIR &r);
	void wm16_sp(PAIR &r);
	u8 rop();
	u8 arg();
	u16 arg16();
	void eax();
	void eay();
	void pop(PAIR &r);
	void push(PAIR &r);
	void jp(void);
	void jp_cond(bool cond);
	void jr();
	void jr_cond(bool cond, u8 opcode);
	void call();
	void call_cond(bool cond, u8 opcode);
	void ret_cond(bool cond, u8 opcode);
	void retn();
	void reti();
	void ld_r_a();
	void ld_a_r();
	void ld_i_a();
	void ld_a_i();
	void rst(u16 addr);
	u8 inc(u8 value);
	u8 dec(u8 value);
	void rlca();
	void rrca();
	void rla();
	void rra();
	void rrd();
	void rld();
	void add_a(u8 value);
	void adc_a(u8 value);
	void sub(u8 value);
	void sbc_a(u8 value);
	void neg();
	void daa();
	void and_a(u8 value);
	void or_a(u8 value);
	void xor_a(u8 value);
	void cp(u8 value);
	void exx();
	void ex_sp(PAIR &r);
	void add16(PAIR &dr, PAIR &sr);
	void adc_hl(PAIR &r);
	void sbc_hl(PAIR &r);
	u8 rlc(u8 value);
	u8 rrc(u8 value);
	u8 rl(u8 value);
	u8 rr(u8 value);
	u8 sla(u8 value);
	u8 sra(u8 value);
	u8 sll(u8 value);
	u8 srl(u8 value);
	void bit(int bit, u8 value);
	void bit_hl(int bit, u8 value);
	void bit_xy(int bit, u8 value);
	u8 res(int bit, u8 value);
	u8 set(int bit, u8 value);
	void ldi();
	void cpi();
	u8 ini();
	u8 outi();
	void ldd();
	void cpd();
	u8 ind();
	u8 outd();
	void ldir();
	void cpir();
	void inir();
	void otir();
	void lddr();
	void cpdr();
	void indr();
	void otdr();
	void ei();
	void set_f(u8 f);
	void block_io_interrupted_flags(u8 data);

	void execute_cycles(u8 icount);
	void take_nmi();
	void take_interrupt();
	void nomreq_ir(s8 cycles);
	void nomreq_addr(u16 addr, s8 cycles);

	u8 data_read(u16 addr);
	void data_write(u16 addr, u8 value);
	u8 opcode_read();
	u8 arg_read();

	// MAME's z80_set_m1_cycles / memrq / iorq defaults: a plain Z80 without wait states.
	static constexpr u8 m_m1_cycles = 4;
	static constexpr u8 m_memrq_cycles = 3;
	static constexpr u8 m_iorq_cycles = 4;

	Z80Bus &m_bus;

	// MAME's static flag tables, as pointers into tables() so the opcode bodies read unchanged.
	const u8 *SZ;
	const u8 *SZ_BIT;
	const u8 *SZP;
	const u8 *SZHV_inc;
	const u8 *SZHV_dec;
	const u8 *SZHVC_add;
	const u8 *SZHVC_sub;

	PAIR m_prvpc;
	PAIR m_pc;
	PAIR m_sp;
	PAIR m_af;
	PAIR m_bc;
	PAIR m_de;
	PAIR m_hl;
	PAIR m_ix;
	PAIR m_iy;
	PAIR m_wz;
	PAIR m_af2;
	PAIR m_bc2;
	PAIR m_de2;
	PAIR m_hl2;
	u8 m_qtemp;
	u8 m_q;
	u8 m_r;
	u8 m_r2;
	u8 m_iff1;
	u8 m_iff2;
	u8 m_halt;
	u8 m_im;
	u8 m_i;
	u8 m_nmi_state;   // nmi line state
	u8 m_nmi_pending; // nmi pending
	u8 m_irq_state;   // irq line state
	u8 m_after_ei;    // are we in the EI shadow?
	u8 m_after_ldair; // same, but for LD A,I or LD A,R
	u32 m_ea;

	uint64_t m_cycles; // MAME's m_icount, counting up
};

} // namespace drumulator
