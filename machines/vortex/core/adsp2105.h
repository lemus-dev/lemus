// license:BSD-3-Clause
// copyright-holders:Aaron Giles, Lemus
//
// The Analog Devices ADSP-2105 (U8 on the Vortex main board, 10 MHz). The instruction set, the
// stacks, the DAGs and the condition codes are MAME's ADSP-21xx core (src/devices/cpu/adsp2100,
// BSD-3-Clause, Aaron Giles), ported by tools/port_adsp2100.py into adsp2105_ops.inc and
// adsp2105_exec.inc. What MAME leaves to its drivers is written here from the ADSP-2100 Family
// User's Manual (3rd ed., 1995): the memory-mapped control registers, SPORT1 with autobuffering,
// the timer, wait states, the boot loader and software reboots, and cycle counting.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace vortex {

class Adsp2105 {
public:
	// The pins and buses outside the chip: the board.
	struct Bus {
		virtual ~Bus() = default;
		// External data memory, 0x0000-0x37FF: 16 bits on D23-D8.
		virtual uint16_t dmRead(uint32_t addr) = 0;
		virtual void dmWrite(uint32_t addr, uint16_t data) = 0;
		// External program memory, 0x0400-0x3FFF: 24 bits on D23-D0.
		virtual uint32_t pmRead(uint32_t addr) = 0;
		virtual void pmWrite(uint32_t addr, uint32_t data) = 0;
		// Boot memory: the byte at a 16-bit boot address (A13-A0 on the address bus, the two MSBs
		// on D23-D22), read on D15-D8 (User's Manual 10.4.3).
		virtual uint8_t bootRead(uint32_t addr) = 0;
	};

	explicit Adsp2105(Bus &bus);

	// The RESET pin: the chip's reset state, then (MMAP low) boot page 0.
	void reset();

	// Runs instructions until the cycle count reaches `until` (or a little past: an instruction
	// with wait states finishes).
	void run(uint64_t until);
	uint64_t cycles() const { return m_cycles; }

	// SPORT1 at a 16-bit word boundary of its serial clock, driven by the board's codec model
	// (the codec masters SCLK and the frame sync). `fs` is the frame-sync pin's level for the
	// word starting now (both RFS1 and TFS1 are wired to the codec's SSYNC); `rxWord` is the word
	// that has just finished on DR1. Returns the word DT1 sends from now. In the alternate
	// configuration (System Control bit 10 low) the pins are IRQ0/IRQ1, FI and FO instead: the
	// frame sync's falling edge latches the interrupts, and the word sent is FO's level.
	uint16_t serialWord(bool fs, uint16_t rxWord);

	// For the tools.
	uint32_t pc() const { return m_pc; }
	bool idle() const { return m_idle != 0; }
	bool booting() const { return m_cycles < m_bootUntil; }
	uint32_t pmInternal(uint32_t a) const { return m_pmInt[a & 0x3ff]; }
	uint16_t dmInternal(uint32_t a) const { return m_dmInt[a & 0x1ff]; }
	uint16_t controlReg(uint32_t a) const { return m_ctrl[a & 0x1f]; }
	uint64_t instructions() const { return m_instructions; }

	// The whole chip's state, for the plugin's sessions (no pointers: the register tables are
	// rebuilt on load).
	std::vector<uint8_t> saveState() const;
	void saveState(std::vector<uint8_t> &appendTo) const; // no allocation once it has the room
	bool loadState(const uint8_t *data, size_t size);

private:
	// MAME's register layout (adsp2100.h)
	union adsp_reg16 {
		uint16_t u;
		int16_t s;
	};
	union adsp_shift {
		struct {
			adsp_reg16 sr0, sr1;
		} srx;
		uint32_t sr;
	};
	union adsp_mac {
		struct {
			adsp_reg16 mr0, mr1, mr2, mrzero;
		} mrx;
		struct {
			uint32_t mr0, mr1;
		} mry;
		uint64_t mr;
	};
	struct adsp_core {
		adsp_reg16 ax0, ax1;
		adsp_reg16 ay0, ay1;
		adsp_reg16 ar;
		adsp_reg16 af;
		adsp_reg16 mx0, mx1;
		adsp_reg16 my0, my1;
		adsp_mac mr;
		adsp_reg16 mf;
		adsp_reg16 si;
		adsp_reg16 se;
		adsp_reg16 sb;
		adsp_shift sr;
		adsp_reg16 zero;
	};

	static constexpr int PC_STACK_DEPTH = 16;
	static constexpr int CNTR_STACK_DEPTH = 4;
	static constexpr int STAT_STACK_DEPTH = 4;
	static constexpr int LOOP_STACK_DEPTH = 4;

	static constexpr int SSFLAG = 0x80;
	static constexpr int MVFLAG = 0x40;
	static constexpr int QFLAG = 0x20;
	static constexpr int SFLAG = 0x10;
	static constexpr int CFLAG = 0x08;
	static constexpr int VFLAG = 0x04;
	static constexpr int NFLAG = 0x02;
	static constexpr int ZFLAG = 0x01;

	// interrupt lines, in MAME's 2101 numbering
	static constexpr int IRQ0 = 0;  // SPORT1 receive or IRQ0
	static constexpr int IRQ1 = 1;  // SPORT1 transmit or IRQ1
	static constexpr int IRQ2 = 2;
	static constexpr int SPORT0_RX = 3;
	static constexpr int SPORT0_TX = 4;
	static constexpr int TIMER = 5;

	static int32_t sext(int32_t v, int bits) { return int32_t(uint32_t(v) << (32 - bits)) >> (32 - bits); }
	// MAME's BIT(): any width (a MAC result's bits 31-39 are read from an int64)
	template <typename T> static uint32_t BIT(T x, int n) { return uint32_t((uint64_t(x) >> n) & 1u); }
	template <typename T> static uint32_t BIT(T x, int n, int w)
	{
		return uint32_t((uint64_t(x) >> n) & ((uint64_t(1) << w) - 1u));
	}
	// MR as the chip holds it: 40 bits, MR2 sign-extended
	int64_t mr40() const { return int64_t(m_core.mr.mr << 24) >> 24; }
	void set_mr(int64_t v) { m_core.mr.mr = uint64_t(int64_t(uint64_t(v) << 24) >> 24); }

	void create_tables();
	void setup_pointers();
	void chip_reset();     // the state a reset gives (User's Manual table 9.2)
	void context_clear();  // the state a software reboot gives
	void boot(int page);   // loads a boot page; execution starts at 0 when it is done

	// MAME's helpers (adsp2105_ops.inc)
	inline void update_mstat();
	inline uint32_t pc_stack_top();
	inline void set_pc_stack_top(uint32_t top);
	inline void pc_stack_push();
	inline void pc_stack_push_val(uint32_t val);
	inline void pc_stack_pop();
	inline uint32_t pc_stack_pop_val();
	inline uint32_t cntr_stack_top();
	inline void cntr_stack_push();
	inline void cntr_stack_pop();
	inline uint32_t loop_stack_top();
	inline void loop_stack_push(uint32_t value);
	inline void loop_stack_pop();
	inline void stat_stack_push();
	inline void stat_stack_pop();
	int slow_condition();
	inline void modify_address(uint32_t ireg, uint32_t mreg);
	inline void data_write_dag1(uint32_t op, int32_t val);
	inline uint32_t data_read_dag1(uint32_t op);
	inline void data_write_dag2(uint32_t op, int32_t val);
	inline uint32_t data_read_dag2(uint32_t op);
	inline void pgm_write_dag2(uint32_t op, int32_t val);
	inline uint32_t pgm_read_dag2(uint32_t op);
	void alu_op_ar(uint32_t op);
	void alu_op_ar_const(uint32_t op);
	void alu_op_af(uint32_t op);
	void alu_op_af_const(uint32_t op);
	void alu_op_none(uint32_t op);
	void mac_op_mr(uint32_t op);
	void mac_op_mr_xop(uint32_t op);
	void mac_op_mf(uint32_t op);
	void mac_op_mf_xop(uint32_t op);
	void shift_op(uint32_t op);
	void shift_op_imm(uint32_t op);
	inline void update_i(int which);
	inline void update_l(int which);
	inline void update_dmovlay();
	inline void write_reg0(int regnum, int32_t val);
	inline void write_reg1(int regnum, int32_t val);
	inline void write_reg2(int regnum, int32_t val);
	inline void write_reg3(int regnum, int32_t val);
	inline int32_t read_reg0(int regnum);
	inline int32_t read_reg1(int regnum);
	inline int32_t read_reg2(int regnum);
	inline int32_t read_reg3(int regnum);
	void execute_op(uint32_t op); // adsp2105_exec.inc

	// memory, with wait states counted into m_extra
	inline uint16_t data_read(uint32_t addr);
	inline void data_write(uint32_t addr, uint16_t data);
	inline uint32_t program_read(uint32_t addr);
	inline void program_write(uint32_t addr, uint32_t data);
	uint16_t io_read(uint32_t) { return 0; }   // ADSP-218x only
	void io_write(uint32_t, uint16_t) {}
	uint16_t control_read(uint32_t addr);
	void control_write(uint32_t addr, uint16_t data);
	int dm_waits(uint32_t addr) const;

	// interrupts and peripherals
	bool generate_irq(int which, int indx);
	void check_irqs();
	void ifc_written(uint32_t val);
	void timer_enable_changed(bool) {}
	void sport_tx_written(int port, uint16_t data);
	uint16_t sport_rx_read(int port);
	void timer_advance(uint64_t n);
	void autobuffer_transfers();

	Bus &m_bus;

	// MAME's state
	uint32_t m_pc = 0, m_ppc = 0, m_loop = 0, m_loop_condition = 0, m_cntr = 0;
	uint32_t m_astat = 0, m_sstat = 0, m_mstat = 0, m_mstat_prev = 0, m_astat_clear = 0, m_idle = 0;
	adsp_core m_core{}, m_alt{};
	uint32_t m_i[8]{};
	int32_t m_m[8]{};
	uint32_t m_l[8]{}, m_lmask[8]{}, m_base[8]{};
	uint8_t m_px = 0;
	uint32_t m_pmovlay = 0, m_dmovlay = 0;
	uint32_t m_loop_stack[LOOP_STACK_DEPTH]{};
	uint32_t m_cntr_stack[CNTR_STACK_DEPTH]{};
	uint32_t m_pc_stack[PC_STACK_DEPTH]{};
	uint16_t m_stat_stack[STAT_STACK_DEPTH][3]{};
	int32_t m_pc_sp = 0, m_cntr_sp = 0, m_stat_sp = 0, m_loop_sp = 0;
	uint8_t m_flagout = 0, m_flagin = 0, m_fl0 = 0, m_fl1 = 0, m_fl2 = 0;
	uint16_t m_imask = 0;
	uint8_t m_icntl = 0;
	uint16_t m_ifc = 0;
	uint8_t m_irq_state[6]{}, m_irq_latch[6]{};
	int m_mstat_mask = 0x7f, m_imask_mask = 0x3f;

	int16_t *m_read0_ptr[16]{};
	uint32_t *m_read1_ptr[16]{};
	uint32_t *m_read2_ptr[16]{};
	void *m_alu_xregs[8]{}, *m_alu_yregs[4]{}, *m_mac_xregs[8]{}, *m_mac_yregs[4]{}, *m_shift_xregs[8]{};
	uint8_t m_condition_table[0x1000]{};
	uint16_t m_mask_table[0x4000]{};
	uint16_t m_reverse_table[0x4000]{};

	// memory
	uint32_t m_pmInt[1024]{}; // 0x0000-0x03FF
	uint16_t m_dmInt[512]{};  // 0x3800-0x39FF
	uint16_t m_ctrl[32]{};    // 0x3FE0-0x3FFF as last written

	// time
	uint64_t m_cycles = 0, m_bootUntil = 0, m_instructions = 0;
	int m_extra = 0;    // wait-state cycles of the instruction being executed
	int m_external = 0; // its external accesses (one bus: a second one waits a cycle)

	// timer (User's Manual chapter 6)
	uint16_t m_tcount = 0, m_tperiod = 0, m_tscale = 0;
	uint16_t m_tprescale = 0;

	// SPORT1
	uint16_t m_rx1 = 0, m_tx1 = 0;
	bool m_txFull = false, m_rxStarted = false, m_txStarted = false;
	bool m_fsPrev = false, m_rxPending = false, m_txPending = false;
};

} // namespace vortex
