// Tests for the Drumulator's Z80 and Z80 CTC (core/z80):
//
//   z80test timing                    every opcode's T-states against MAME 0.250's cycle tables,
//                                     plus interrupt acknowledge, HALT, EI delay, NMI, RETI/RETN
//   z80test ctc                       CTC unit tests, alone and with the Z80 in IM 2
//   z80test zex <file.com> [...]      runs ZEXDOC / ZEXALL (CP/M programs) to completion
//
// With no arguments it runs timing and ctc. Exit status 0 = everything passed.

#include "z80/z80.h"
#include "z80/z80ctc.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

using namespace drumulator;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond, ...) \
	do { \
		++checks; \
		if (!(cond)) { \
			++failures; \
			std::printf("  FAIL line %d: ", __LINE__); \
			std::printf(__VA_ARGS__); \
			std::printf("\n"); \
		} \
	} while (0)

// A flat 64 KB machine. Port writes are logged; port reads return 0xff unless a hook is set.
struct RamBus : Z80Bus {
	uint8_t mem[65536] = {};
	std::vector<std::pair<uint16_t, uint8_t>> outs;
	uint8_t vector = 0xff;
	int retis = 0;
	uint8_t read(uint16_t a) override { return mem[a]; }
	void write(uint16_t a, uint8_t v) override { mem[a] = v; }
	uint8_t in(uint16_t) override { return 0xff; }
	void out(uint16_t p, uint8_t v) override { outs.push_back({p, v}); }
	uint8_t irqAck() override { return vector; }
	void reti() override { ++retis; }
};

void setPc(Z80 &cpu, uint16_t pc)
{
	Z80::State s = cpu.state();
	s.pc = pc;
	cpu.setState(s);
}

//==========================================================================
//  timing: every opcode against MAME 0.250's cc_* tables
//==========================================================================

// MAME 0.250 src/devices/cpu/z80/z80.cpp (BSD-3-Clause, Juergen Buchmueller): the cycle tables
// that release counted instructions with. The ported core (MAME 0.266) counts T-states per bus
// cycle instead, so these are an independent check of the totals.
const uint8_t cc_op[0x100] = {
	4,10, 7, 6, 4, 4, 7, 4, 4,11, 7, 6, 4, 4, 7, 4,
	8,10, 7, 6, 4, 4, 7, 4,12,11, 7, 6, 4, 4, 7, 4,
	7,10,16, 6, 4, 4, 7, 4, 7,11,16, 6, 4, 4, 7, 4,
	7,10,13, 6,11,11,10, 4, 7,11,13, 6, 4, 4, 7, 4,
	4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
	4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
	4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
	7, 7, 7, 7, 7, 7, 4, 7, 4, 4, 4, 4, 4, 4, 7, 4,
	4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
	4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
	4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
	4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,
	5,10,10,10,10,11, 7,11, 5,10,10, 4,10,17, 7,11, /* cb -> cc_cb */
	5,10,10,11,10,11, 7,11, 5, 4,10,11,10, 4, 7,11, /* dd -> cc_xy */
	5,10,10,19,10,11, 7,11, 5, 4,10, 4,10, 4, 7,11, /* ed -> cc_ed */
	5,10,10, 4,10,11, 7,11, 5, 6,10, 4,10, 4, 7,11  /* fd -> cc_xy */
};

const uint8_t cc_cb[0x100] = {
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4, 8, 4, 4, 4, 4, 4, 4, 4, 8, 4,
	4, 4, 4, 4, 4, 4, 8, 4, 4, 4, 4, 4, 4, 4, 8, 4,
	4, 4, 4, 4, 4, 4, 8, 4, 4, 4, 4, 4, 4, 4, 8, 4,
	4, 4, 4, 4, 4, 4, 8, 4, 4, 4, 4, 4, 4, 4, 8, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4,
	4, 4, 4, 4, 4, 4,11, 4, 4, 4, 4, 4, 4, 4,11, 4
};

const uint8_t cc_ed[0x100] = {
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	8, 8,11,16, 4,10, 4, 5, 8, 8,11,16, 4,10, 4, 5,
	8, 8,11,16, 4,10, 4, 5, 8, 8,11,16, 4,10, 4, 5,
	8, 8,11,16, 4,10, 4,14, 8, 8,11,16, 4,10, 4,14,
	8, 8,11,16, 4,10, 4, 4, 8, 8,11,16, 4,10, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	12,12,12,12,4, 4, 4, 4,12,12,12,12, 4, 4, 4, 4,
	12,12,12,12,4, 4, 4, 4,12,12,12,12, 4, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4
};

/* ix/iy: with the exception of (i+offset) opcodes, for total add t-states from main_opcode_table[DD/FD] == 4 */
const uint8_t cc_xy[0x100] = {
	 4,10, 7, 6, 4, 4, 7, 4, 4,11, 7, 6, 4, 4, 7, 4,
	 8,10, 7, 6, 4, 4, 7, 4,12,11, 7, 6, 4, 4, 7, 4,
	 7,10,16, 6, 4, 4, 7, 4, 7,11,16, 6, 4, 4, 7, 4,
	 7,10,13, 6,19,19,15, 4, 7,11,13, 6, 4, 4, 7, 4,
	 4, 4, 4, 4, 4, 4,15, 4, 4, 4, 4, 4, 4, 4,15, 4,
	 4, 4, 4, 4, 4, 4,15, 4, 4, 4, 4, 4, 4, 4,15, 4,
	 4, 4, 4, 4, 4, 4,15, 4, 4, 4, 4, 4, 4, 4,15, 4,
	15,15,15,15,15,15, 4,15, 4, 4, 4, 4, 4, 4,15, 4,
	 4, 4, 4, 4, 4, 4,15, 4, 4, 4, 4, 4, 4, 4,15, 4,
	 4, 4, 4, 4, 4, 4,15, 4, 4, 4, 4, 4, 4, 4,15, 4,
	 4, 4, 4, 4, 4, 4,15, 4, 4, 4, 4, 4, 4, 4,15, 4,
	 4, 4, 4, 4, 4, 4,15, 4, 4, 4, 4, 4, 4, 4,15, 4,
	 5,10,10,10,10,11, 7,11, 5,10,10, 7,10,17, 7,11, /* cb -> cc_xycb */
	 5,10,10,11,10,11, 7,11, 5, 4,10,11,10, 4, 7,11, /* dd -> cc_xy again */
	 5,10,10,19,10,11, 7,11, 5, 4,10, 4,10, 4, 7,11, /* ed -> cc_ed */
	 5,10,10, 4,10,11, 7,11, 5, 6,10, 4,10, 4, 7,11  /* fd -> cc_xy again */
};

const uint8_t cc_xycb[0x100] = {
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
	 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
	 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
	 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,
	12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12
};

/* extra cycles if jr/jp/call taken and 'interrupt latency' on rst 0-7 */
const uint8_t cc_ex[0x100] = {
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* DJNZ */
	5, 0, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, /* JR NZ/JR Z */
	5, 0, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, /* JR NC/JR C */
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	5, 5, 5, 5, 0, 0, 0, 0, 5, 5, 5, 5, 0, 0, 0, 0, /* LDIR/CPIR/INIR/OTIR LDDR/CPDR/INDR/OTDR */
	6, 0, 0, 0, 7, 0, 0, 2, 6, 0, 0, 0, 7, 0, 0, 2,
	6, 0, 0, 0, 7, 0, 0, 2, 6, 0, 0, 0, 7, 0, 0, 2,
	6, 0, 0, 0, 7, 0, 0, 2, 6, 0, 0, 0, 7, 0, 0, 2,
	6, 0, 0, 0, 7, 0, 0, 2, 6, 0, 0, 0, 7, 0, 0, 2
};

enum class Prefix { None, CB, ED, DD, FD, DDCB, FDCB };

const char *prefixName(Prefix p)
{
	switch (p)
	{
	case Prefix::None: return "";
	case Prefix::CB: return "CB ";
	case Prefix::ED: return "ED ";
	case Prefix::DD: return "DD ";
	case Prefix::FD: return "FD ";
	case Prefix::DDCB: return "DD CB d ";
	case Prefix::FDCB: return "FD CB d ";
	}
	return "";
}

// Runs one instruction at 0x1000 with the given flags; returns its T-states and whether a branch
// was taken (PC went to one of the planted targets).
int runOne(Prefix p, int op, uint8_t flags, bool &taken)
{
	RamBus bus;
	// operand bytes 0x40: JR/DJNZ go to 0x1042+, JP/CALL to 0x4040; (SP) holds 0x5050
	for (int a = 0x1000; a < 0x1010; a++)
		bus.mem[a] = 0x40;
	int n = 0;
	switch (p)
	{
	case Prefix::None: break;
	case Prefix::CB: bus.mem[0x1000 + n++] = 0xcb; break;
	case Prefix::ED: bus.mem[0x1000 + n++] = 0xed; break;
	case Prefix::DD: bus.mem[0x1000 + n++] = 0xdd; break;
	case Prefix::FD: bus.mem[0x1000 + n++] = 0xfd; break;
	case Prefix::DDCB: bus.mem[0x1000 + n++] = 0xdd; bus.mem[0x1000 + n++] = 0xcb; break;
	case Prefix::FDCB: bus.mem[0x1000 + n++] = 0xfd; bus.mem[0x1000 + n++] = 0xcb; break;
	}
	if (p == Prefix::DDCB || p == Prefix::FDCB)
		bus.mem[0x1000 + n++] = 0x05; // displacement
	bus.mem[0x1000 + n] = uint8_t(op);
	bus.mem[0x8000] = 0x50;
	bus.mem[0x8001] = 0x50;

	Z80 cpu(bus);
	Z80::State s = cpu.state();
	s.pc = 0x1000;
	s.sp = 0x8000;
	s.af = uint16_t(0x0100 | flags);
	s.bc = 0x0202; // DJNZ and the block repeats go round again
	s.de = 0x3100;
	s.hl = 0x3000;
	s.ix = 0x3200;
	s.iy = 0x3300;
	s.im = 1;
	cpu.setState(s);
	const int t = cpu.step();
	const uint16_t pc = cpu.pc();
	taken = pc == 0x1000 || pc == 0x1042 || pc == 0x1043 || pc == 0x4040 || pc == 0x5050;
	return t;
}

int expected(Prefix p, int op, bool taken)
{
	int t = 0;
	switch (p)
	{
	case Prefix::None: t = cc_op[op]; break;
	case Prefix::CB: t = cc_op[0xcb] + cc_cb[op]; break;
	case Prefix::ED: t = cc_op[0xed] + cc_ed[op]; break;
	case Prefix::DD:
	case Prefix::FD: t = cc_op[0xdd] + cc_xy[op]; break;
	case Prefix::DDCB:
	case Prefix::FDCB: t = cc_op[0xdd] + cc_xy[0xcb] + cc_xycb[op]; break;
	}
	// MAME 0.250 adds cc_ex for a taken DJNZ / JR cc / CALL cc / RET cc and a repeating block op
	// (the RST entries of cc_ex are for IM 0 only)
	if (taken && (op & 0xc7) != 0xc7)
		t += cc_ex[op];
	return t;
}

void testTiming()
{
	std::printf("timing: every opcode against MAME 0.250's tables\n");
	const Prefix prefixes[] = {Prefix::None, Prefix::CB, Prefix::ED, Prefix::DD, Prefix::FD, Prefix::DDCB, Prefix::FDCB};
	int tested = 0, mismatches = 0, extra = 0;
	for (Prefix p : prefixes)
	{
		for (int op = 0; op < 256; op++)
		{
			// a prefix after a prefix chains into the next instruction: covered separately
			if ((p == Prefix::None || p == Prefix::DD || p == Prefix::FD) && (op == 0xdd || op == 0xfd || op == 0xed || op == 0xcb))
				continue;
			for (uint8_t flags : {uint8_t(0x00), uint8_t(0xff)})
			{
				bool taken = false;
				const int t = runOne(p, op, flags, taken);
				const int e = expected(p, op, taken);
				++tested;
				if (e != expected(p, op, false))
					++extra;
				if (t != e)
				{
					++mismatches;
					std::printf("  %s%02X (F=%02X%s): %d T-states, MAME 0.250 table %d\n", prefixName(p), op, flags, taken ? ", taken" : "", t, e);
				}
			}
		}
	}
	CHECK(mismatches == 0, "%d of %d opcode timings differ from MAME 0.250", mismatches, tested);
	std::printf("  %d opcode/flag cases (%d with a taken branch's extra T-states), %d differ\n", tested, extra, mismatches);

	// prefixed prefixes: DD CB d op and plain chains
	{
		bool taken;
		// DD DD 21 nn nn: the first DD is a 4 T-state NOP-like prefix, then LD IX,nn (14)
		RamBus bus;
		const uint8_t prog[] = {0xdd, 0xdd, 0x21, 0x34, 0x12};
		std::memcpy(&bus.mem[0x1000], prog, sizeof prog);
		Z80 cpu(bus);
		setPc(cpu, 0x1000);
		const int t = cpu.step();
		CHECK(t == 18 && cpu.state().ix == 0x1234 && cpu.pc() == 0x1005, "DD DD 21: %d T-states, IX=%04X PC=%04X", t, cpu.state().ix, cpu.pc());
		(void)taken;
	}
}

// Interrupt acceptance, HALT, EI delay, NMI, RETI/RETN.
void testInterrupts()
{
	std::printf("interrupts: acknowledge T-states, HALT, EI delay, NMI, RETI/RETN\n");

	// IM 1: 13 T-states, pushes PC, goes to 0x38
	{
		RamBus bus;
		bus.mem[0x1000] = 0x00; // NOP
		Z80 cpu(bus);
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.sp = 0x8000; s.im = 1; s.iff1 = s.iff2 = 1;
		cpu.setState(s);
		cpu.setIrq(true);
		const int t = cpu.step();
		s = cpu.state();
		CHECK(t == 13 && s.pc == 0x0038 && s.sp == 0x7ffe && bus.mem[0x7ffe] == 0x00 && bus.mem[0x7fff] == 0x10 && !s.iff1 && !s.iff2,
			"IM 1: %d T-states, PC=%04X SP=%04X", t, s.pc, s.sp);
	}
	// IM 2: 19 T-states, vector from irqAck, table at I:vector
	{
		RamBus bus;
		bus.vector = 0x44;
		bus.mem[0x2044] = 0x78;
		bus.mem[0x2045] = 0x56;
		Z80 cpu(bus);
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.sp = 0x8000; s.im = 2; s.i = 0x20; s.iff1 = s.iff2 = 1;
		cpu.setState(s);
		cpu.setIrq(true);
		const int t = cpu.step();
		s = cpu.state();
		CHECK(t == 19 && s.pc == 0x5678 && s.sp == 0x7ffe && bus.mem[0x7fff] == 0x10, "IM 2: %d T-states, PC=%04X", t, s.pc);
	}
	// IM 0 with RST 28h on the bus: 13 T-states
	{
		RamBus bus;
		bus.vector = 0xef;
		Z80 cpu(bus);
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.sp = 0x8000; s.im = 0; s.iff1 = s.iff2 = 1;
		cpu.setState(s);
		cpu.setIrq(true);
		const int t = cpu.step();
		CHECK(t == 13 && cpu.pc() == 0x0028, "IM 0 RST 28: %d T-states, PC=%04X", t, cpu.pc());
	}
	// NMI: 11 T-states to 0x66, IFF1 cleared, IFF2 kept; RETN restores IFF1
	{
		RamBus bus;
		bus.mem[0x0066] = 0xed; bus.mem[0x0067] = 0x45; // RETN
		Z80 cpu(bus);
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.sp = 0x8000; s.iff1 = s.iff2 = 1;
		cpu.setState(s);
		cpu.nmi();
		int t = cpu.step();
		s = cpu.state();
		CHECK(t == 11 && s.pc == 0x0066 && !s.iff1 && s.iff2, "NMI: %d T-states, PC=%04X IFF1=%d IFF2=%d", t, s.pc, s.iff1, s.iff2);
		t = cpu.step();
		s = cpu.state();
		CHECK(t == 14 && s.pc == 0x1000 && s.iff1 && bus.retis == 0, "RETN: %d T-states, PC=%04X IFF1=%d", t, s.pc, s.iff1);
		// setNmi takes the edge only
		cpu.setNmi(true);
		cpu.step();
		CHECK(cpu.pc() == 0x0066, "setNmi edge: PC=%04X", cpu.pc());
		cpu.step(); // RETN
		const int t2 = cpu.step(); // line still asserted: no second NMI
		CHECK(cpu.pc() == 0x1001 && t2 == 4, "setNmi held: PC=%04X", cpu.pc());
	}
	// RETI calls the bus, ED 5D does not
	{
		RamBus bus;
		const uint8_t prog[] = {0xed, 0x4d};
		std::memcpy(&bus.mem[0x1000], prog, sizeof prog);
		bus.mem[0x8000] = 0x00; bus.mem[0x8001] = 0x30;
		bus.mem[0x3000] = 0xed; bus.mem[0x3001] = 0x5d;
		bus.mem[0x8002] = 0x00; bus.mem[0x8003] = 0x40;
		Z80 cpu(bus);
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.sp = 0x8000; s.iff2 = 1;
		cpu.setState(s);
		int t = cpu.step();
		CHECK(t == 14 && cpu.pc() == 0x3000 && bus.retis == 1 && cpu.state().iff1, "RETI: %d T-states, PC=%04X retis=%d", t, cpu.pc(), bus.retis);
		t = cpu.step();
		CHECK(t == 14 && cpu.pc() == 0x4000 && bus.retis == 1, "ED 5D: %d T-states, PC=%04X retis=%d", t, cpu.pc(), bus.retis);
	}
	// EI delay: INT is not taken after EI until one more instruction has run
	{
		RamBus bus;
		const uint8_t prog[] = {0xfb, 0x00, 0x00}; // EI, NOP, NOP
		std::memcpy(&bus.mem[0x1000], prog, sizeof prog);
		Z80 cpu(bus);
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.sp = 0x8000; s.im = 1;
		cpu.setState(s);
		cpu.setIrq(true);
		int t = cpu.step(); // EI
		CHECK(t == 4 && cpu.pc() == 0x1001, "EI: %d T-states", t);
		t = cpu.step(); // the NOP after EI runs
		CHECK(t == 4 && cpu.pc() == 0x1002, "after EI: PC=%04X (INT taken too early)", cpu.pc());
		t = cpu.step(); // now the interrupt
		CHECK(t == 13 && cpu.pc() == 0x0038 && bus.mem[0x7ffe] == 0x02 && bus.mem[0x7fff] == 0x10, "INT after EI+1: %d T-states, PC=%04X", t, cpu.pc());
	}
	// HALT: 4 T-states per step, PC stays after HALT, INT resumes with the address after HALT
	{
		RamBus bus;
		bus.mem[0x1000] = 0x76;
		Z80 cpu(bus);
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.sp = 0x8000; s.im = 1; s.iff1 = s.iff2 = 1;
		cpu.setState(s);
		int t = cpu.step();
		CHECK(t == 4 && cpu.halted() && cpu.pc() == 0x1001, "HALT: %d T-states, PC=%04X", t, cpu.pc());
		const uint8_t r0 = cpu.state().r;
		bool all4 = true;
		for (int i = 0; i < 10; i++)
			all4 = all4 && cpu.step() == 4;
		CHECK(all4 && cpu.pc() == 0x1001 && uint8_t(cpu.state().r - r0) == 10, "halted steps: PC=%04X R+%d", cpu.pc(), uint8_t(cpu.state().r - r0));
		cpu.setIrq(true);
		t = cpu.step();
		CHECK(t == 13 && !cpu.halted() && cpu.pc() == 0x0038 && bus.mem[0x7ffe] == 0x01 && bus.mem[0x7fff] == 0x10, "INT from HALT: %d T-states", t);
	}
	// DI holds INT off; reset clears IFFs and IM, PC = 0
	{
		RamBus bus;
		bus.mem[0x1000] = 0xf3; // DI
		Z80 cpu(bus);
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.im = 2; s.iff1 = s.iff2 = 1;
		cpu.setState(s);
		cpu.setIrq(true);
		cpu.step(); // INT accepted before DI runs (it was enabled)
		CHECK(cpu.pc() != 0x1001, "INT with IFF1 set should be taken before DI");
		cpu.reset();
		s = cpu.state();
		CHECK(s.pc == 0 && s.im == 0 && !s.iff1 && !s.iff2 && s.i == 0 && s.r == 0, "reset state");
	}
	// cycles() is the T-state of the bus cycle in a callback: OUT (n),A writes after M1 + operand
	{
		struct TimedBus : RamBus {
			Z80 *cpu = nullptr;
			uint64_t at = 0;
			void out(uint16_t p, uint8_t v) override { at = cpu->cycles(); RamBus::out(p, v); }
		} bus;
		bus.mem[0x1000] = 0xd3; bus.mem[0x1001] = 0x12; // OUT (12h),A
		Z80 cpu(bus);
		bus.cpu = &cpu;
		Z80::State s = cpu.state();
		s.pc = 0x1000; s.af = 0x3400;
		cpu.setState(s);
		const uint64_t c0 = cpu.cycles();
		const int t = cpu.step();
		CHECK(t == 11 && bus.at - c0 == 7 && bus.outs.size() == 1 && bus.outs[0].first == 0x3412,
			"OUT (n),A: %d T-states, port write at T+%d, port %04X", t, int(bus.at - c0), bus.outs.empty() ? 0 : bus.outs[0].first);
	}
	// save/restore round trip
	{
		RamBus bus;
		Z80 a(bus), b(bus);
		Z80::State s = a.state();
		s.pc = 0x1234; s.sp = 0xfedc; s.af = 0x1fd7; s.bc = 0x2345; s.de = 0x3456; s.hl = 0x4567;
		s.ix = 0x5678; s.iy = 0x6789; s.wz = 0x789a; s.af2 = 0x89ab; s.bc2 = 0x9abc; s.de2 = 0xabcd;
		s.hl2 = 0xbcde; s.i = 0x3f; s.r = 0xa5; s.im = 2; s.iff1 = 1; s.iff2 = 1; s.halted = 1;
		s.afterEi = 1; s.q = 0x28; s.qtemp = 0; s.irqLine = 1; s.nmiLine = 0; s.nmiPending = 1; s.cycles = 123456789;
		a.setState(s);
		b.setState(a.state());
		const Z80::State x = a.state(), y = b.state();
		const bool same = x.pc == y.pc && x.sp == y.sp && x.af == y.af && x.bc == y.bc && x.de == y.de && x.hl == y.hl &&
			x.ix == y.ix && x.iy == y.iy && x.wz == y.wz && x.af2 == y.af2 && x.bc2 == y.bc2 && x.de2 == y.de2 &&
			x.hl2 == y.hl2 && x.prvpc == y.prvpc && x.i == y.i && x.r == y.r && x.im == y.im && x.iff1 == y.iff1 &&
			x.iff2 == y.iff2 && x.halted == y.halted && x.afterEi == y.afterEi && x.afterLdair == y.afterLdair &&
			x.q == y.q && x.qtemp == y.qtemp && x.irqLine == y.irqLine && x.nmiLine == y.nmiLine &&
			x.nmiPending == y.nmiPending && x.cycles == y.cycles;
		CHECK(same && x.pc == 0x1234 && x.r == 0xa5 && x.af == 0x1fd7 && x.hl2 == 0xbcde && x.cycles == 123456789,
			"save/restore round trip");
	}
}

//==========================================================================
//  CTC
//==========================================================================

// Clocks the CTC one PHI cycle at a time until /INT asserts; returns the cycles taken (or -1).
int cyclesToInt(Z80CTC &ctc, int limit)
{
	for (int n = 1; n <= limit; n++)
	{
		ctc.clock(1);
		if (ctc.intAsserted())
			return n;
	}
	return -1;
}

void testCtcTimer(int prescaler, int tc)
{
	Z80CTC ctc;
	ctc.write(0, 0x40);                                         // vector 0x40 (channel 0 only)
	const uint8_t cw = uint8_t(0x85 | (prescaler == 256 ? 0x20 : 0)); // int on, timer, auto, TC follows
	ctc.write(2, cw);
	ctc.write(2, uint8_t(tc & 0xff));
	const int period = (tc ? tc : 256) * prescaler;
	int first = cyclesToInt(ctc, period * 2);
	CHECK(first == period, "timer /%d TC %d: first interrupt after %d cycles, want %d", prescaler, tc, first, period);
	bool ok = true;
	for (int k = 0; k < 5; k++)
	{
		const uint8_t v = ctc.irqAck();
		ok = ok && v == 0x44 && !ctc.intAsserted();
		ctc.reti();
		const int n = cyclesToInt(ctc, period * 2);
		ok = ok && n == period;
	}
	CHECK(ok, "timer /%d TC %d: interrupts every %d cycles with vector 0x44", prescaler, tc, period);

	// the down-counter reads TC, TC-1, ... one prescaler period at a time
	Z80CTC c2;
	c2.write(1, uint8_t(0x05 | (prescaler == 256 ? 0x20 : 0)));
	c2.write(1, uint8_t(tc & 0xff));
	bool readOk = c2.read(1) == uint8_t(tc);
	c2.clock(prescaler - 1);
	readOk = readOk && c2.read(1) == uint8_t(tc);
	c2.clock(1);
	readOk = readOk && c2.read(1) == uint8_t(tc - 1);
	CHECK(readOk, "timer /%d TC %d: down-counter reads", prescaler, tc);
}

void testCtc()
{
	std::printf("ctc: timer, counter, trigger start, reset, vector, daisy chain, IM 2\n");

	testCtcTimer(16, 10);
	testCtcTimer(256, 3);
	testCtcTimer(16, 0);   // 0 = 256
	testCtcTimer(256, 125);

	// a big clock() span gives the same events as single cycles
	{
		Z80CTC ctc;
		int ints = 0;
		ctc.onInt = [&](bool a) { if (a) { ++ints; } };
		ctc.write(0, 0x85);
		ctc.write(0, 7); // 112 cycles
		for (int i = 0; i < 1000; i++)
		{
			ctc.clock(13);
			if (ctc.intAsserted()) { ctc.irqAck(); ctc.reti(); }
		}
		CHECK(ints == 13000 / 112, "batched timer: %d interrupts in 13000 cycles, want %d", ints, 13000 / 112);
	}

	// counter mode: rising edges counted, interrupt on the 5th, down-counter readable
	{
		Z80CTC ctc;
		ctc.write(0, 0x60);
		ctc.write(3, 0xd5); // int on, counter, rising edge, TC follows
		ctc.write(3, 5);
		bool ok = true;
		for (int e = 1; e <= 4; e++)
		{
			ctc.trigger(3, true);
			ctc.trigger(3, false);
			ok = ok && ctc.read(3) == 5 - e && !ctc.intAsserted();
		}
		ctc.trigger(3, true);
		ok = ok && ctc.intAsserted() && ctc.read(3) == 5;
		CHECK(ok, "counter mode: 5 rising edges to an interrupt");
		CHECK(ctc.irqAck() == 0x66, "counter mode: vector for channel 3");
		// falling edge selection
		ctc.reti();
		ctc.write(3, 0xc5); // falling edge
		ctc.write(3, 2);
		ctc.trigger(3, false); // high -> low: active edge
		ctc.trigger(3, true);
		CHECK(ctc.read(3) == 4 && !ctc.intAsserted(), "counter keeps counting old TC until zero: read %d", ctc.read(3));
	}

	// counter mode ignores edges while the channel is reset
	{
		Z80CTC ctc;
		ctc.write(1, 0xd7); // counter, reset, TC follows
		for (int e = 0; e < 10; e++) { ctc.trigger(1, true); ctc.trigger(1, false); }
		ctc.write(1, 3);
		CHECK(ctc.read(1) == 3 && !ctc.intAsserted(), "counter in reset: no counting");
	}

	// timer started by CLK/TRG: waits for the edge, then TC*16
	{
		Z80CTC ctc;
		ctc.write(0, 0x00);
		ctc.write(1, 0x9d); // int, timer /16, rising edge, CLK/TRG start, TC follows
		ctc.write(1, 4);
		ctc.clock(1000);
		CHECK(!ctc.intAsserted() && ctc.read(1) == 4, "trigger-start timer waits");
		ctc.trigger(1, true);
		const int n = cyclesToInt(ctc, 1000);
		CHECK(n == 64, "trigger-start timer: %d cycles after the edge, want 64", n);
		CHECK(ctc.irqAck() == 0x02, "trigger-start timer vector");
	}

	// software reset stops the count; read keeps the present value; a new TC restarts
	{
		Z80CTC ctc;
		ctc.write(2, 0x05); // timer /16, no int
		ctc.write(2, 10);
		ctc.clock(16 * 3 + 5);
		CHECK(ctc.read(2) == 7, "running count %d", ctc.read(2));
		ctc.write(2, 0x07); // reset + TC follows
		ctc.clock(1000);
		CHECK(ctc.read(2) == 7, "reset holds the count: %d", ctc.read(2));
		ctc.write(2, 20);
		CHECK(ctc.read(2) == 20, "new TC after reset loads at once: %d", ctc.read(2));
	}

	// a time constant written while counting loads at the next zero count
	{
		Z80CTC ctc;
		ctc.write(0, 0x85);
		ctc.write(0, 10); // 160 cycles
		ctc.clock(100);
		ctc.write(0, 0x85); // no reset, TC follows
		ctc.write(0, 2);
		const int n = cyclesToInt(ctc, 1000);
		CHECK(n == 60, "TC while running: first zero after %d more cycles, want 60", n);
		ctc.irqAck(); ctc.reti();
		const int m = cyclesToInt(ctc, 1000);
		CHECK(m == 32, "TC while running: then every %d cycles, want 32", m);
	}

	// ZC/TO: high at the zero count, low one PHI cycle later; channel 0 cascaded into channel 1
	{
		Z80CTC ctc;
		std::vector<std::pair<int, int>> edges; // (cycle, level) of ZC/TO0
		int now = 0;
		ctc.onZcTo = [&](int ch, bool level) {
			if (ch == 0)
				edges.push_back({now, level ? 1 : 0});
			if (ch == 0)
				ctc.trigger(1, level);
		};
		ctc.write(0, 0x10);
		ctc.write(0, 0x05); // ch0 timer /16, TC follows, no int
		ctc.write(0, 3);    // 48 cycles
		ctc.write(1, 0xd5); // ch1 counter, rising edge, int, TC follows
		ctc.write(1, 4);    // every 4th ZC/TO0
		int firstInt = -1;
		for (now = 1; now <= 48 * 4 + 10; now++)
		{
			ctc.clock(1);
			if (firstInt < 0 && ctc.intAsserted())
				firstInt = now;
		}
		CHECK(edges.size() >= 8 && edges[0] == std::make_pair(48, 1) && edges[1] == std::make_pair(49, 0) && edges[2] == std::make_pair(96, 1),
			"ZC/TO0 pulse: %s", edges.empty() ? "none" : "wrong times");
		CHECK(firstInt == 192, "cascade: channel 1 interrupt at %d, want 192", firstInt);
		CHECK(ctc.irqAck() == 0x12, "cascade vector");
	}

	// daisy chain: priority, in-service blocking, RETI, nesting
	{
		Z80CTC ctc;
		ctc.write(0, 0xa0);
		for (int ch = 0; ch < 4; ch++)
		{
			ctc.write(ch, 0xc5); // int, counter, falling edge, TC follows
			ctc.write(ch, 1);    // every edge
		}
		auto fire = [&](int ch) { ctc.trigger(ch, true); ctc.trigger(ch, false); };
		fire(2);
		fire(3);
		CHECK(ctc.intAsserted(), "INT with 2 and 3 pending");
		CHECK(ctc.irqAck() == 0xa4, "highest pending first (channel 2)");
		CHECK(!ctc.intAsserted(), "channel 3 waits while 2 is under service");
		fire(0); // higher priority: may nest
		CHECK(ctc.intAsserted(), "channel 0 interrupts the channel 2 service");
		CHECK(ctc.irqAck() == 0xa0, "nested vector channel 0");
		CHECK(!ctc.intAsserted(), "nothing more while 0 is in service");
		ctc.reti(); // ends channel 0
		CHECK(!ctc.intAsserted(), "channel 2 still in service blocks channel 3");
		ctc.reti(); // ends channel 2
		CHECK(ctc.intAsserted(), "RETI lets channel 3 through");
		CHECK(ctc.irqAck() == 0xa6, "then channel 3");
		ctc.reti();
		CHECK(!ctc.intAsserted(), "all served");
		// clearing the enable drops a pending request
		fire(1);
		CHECK(ctc.intAsserted(), "channel 1 pending");
		ctc.write(1, 0x45); // int off, TC follows
		ctc.write(1, 1);
		CHECK(!ctc.intAsserted(), "interrupt-off control word clears the pending request");
		// vector writes to other channels are not vectors
		ctc.write(2, 0x10); // D0 = 0 on channel 2: ignored
		fire(3);
		CHECK(ctc.irqAck() == 0xa6, "vector unchanged by a channel 2 write");
		ctc.reti();
	}

	// hardware reset
	{
		Z80CTC ctc;
		ctc.write(0, 0x85);
		ctc.write(0, 1);
		ctc.clock(16);
		CHECK(ctc.intAsserted(), "pending before reset");
		ctc.reset();
		CHECK(!ctc.intAsserted(), "reset clears interrupts");
		ctc.clock(10000);
		CHECK(!ctc.intAsserted(), "reset stops the channels");
	}

	// state round trip mid-count
	{
		Z80CTC a, b;
		a.write(0, 0x48);
		a.write(1, 0xa5);
		a.write(1, 50);
		a.clock(1234);
		b.setState(a.state());
		a.clock(20000);
		b.clock(20000);
		CHECK(a.read(1) == b.read(1) && a.intAsserted() == b.intAsserted(), "CTC save/restore");
	}
}

// The CTC on the Z80's bus in IM 2: each channel's interrupt reaches its own handler, RETI goes
// back to the CTC, and timer interrupts arrive every TC*prescaler T-states.
struct CtcMachine : Z80Bus {
	uint8_t mem[65536] = {};
	Z80CTC ctc;
	Z80 cpu{*this};
	uint64_t ctcAt = 0; // the T-state the CTC has been clocked to
	std::vector<std::pair<uint64_t, uint8_t>> marks; // (T-state, value) of OUT (0xff)

	// bring the CTC up to the CPU's current bus cycle before it is touched
	void catchUp()
	{
		const uint64_t now = cpu.cycles();
		if (now > ctcAt)
		{
			ctc.clock(int(now - ctcAt));
			ctcAt = now;
		}
	}
	uint8_t read(uint16_t a) override { return mem[a]; }
	void write(uint16_t a, uint8_t v) override { mem[a] = v; }
	uint8_t in(uint16_t p) override
	{
		if ((p & 0xfc) == 0x10) { catchUp(); return ctc.read(p & 3); }
		return 0xff;
	}
	void out(uint16_t p, uint8_t v) override
	{
		if ((p & 0xfc) == 0x10) { catchUp(); ctc.write(p & 3, v); }
		else if ((p & 0xff) == 0xff) marks.push_back({cpu.cycles(), v});
	}
	uint8_t irqAck() override { catchUp(); return ctc.irqAck(); }
	void reti() override { catchUp(); ctc.reti(); }

	void run(uint64_t until)
	{
		while (cpu.cycles() < until)
		{
			cpu.setIrq(ctc.intAsserted());
			cpu.step();
			catchUp();
		}
	}
};

void testCtcWithZ80()
{
	std::printf("ctc + z80: IM 2 vectors, RETI, timer period through the CPU\n");
	CtcMachine m;
	// 0x0000: LD SP,0xF000 / LD A,0x20 / LD I,A / IM 2 / CTC setup / EI / loop: HALT, JR loop
	const uint8_t prog[] = {
		0x31, 0x00, 0xf0,       // LD SP,F000
		0x3e, 0x20,             // LD A,20
		0xed, 0x47,             // LD I,A
		0xed, 0x5e,             // IM 2
		0x3e, 0x48,             // LD A,48   vector
		0xd3, 0x10,             // OUT (10),A
		0x3e, 0xa5,             // LD A,A5   ch1: int, timer /256, auto, TC follows
		0xd3, 0x11,             // OUT (11),A
		0x3e, 0x05,             // LD A,5    TC 5 -> 1280 T-states
		0xd3, 0x11,             // OUT (11),A
		0x3e, 0xd5,             // LD A,D5   ch3: int, counter, rising, TC follows
		0xd3, 0x13,             // OUT (13),A
		0x3e, 0x02,             // LD A,2
		0xd3, 0x13,             // OUT (13),A
		0xfb,                   // EI
		0x76,                   // loop: HALT
		0x18, 0xfd,             // JR loop
	};
	std::memcpy(m.mem, prog, sizeof prog);
	// vector table at 0x2048: ch0 0x2048, ch1 0x204a, ch2 0x204c, ch3 0x204e
	auto vec = [&](int ch, uint16_t handler) { m.mem[0x2048 + ch * 2] = handler & 0xff; m.mem[0x2049 + ch * 2] = handler >> 8; };
	vec(0, 0x3000); vec(1, 0x3100); vec(2, 0x3200); vec(3, 0x3300);
	for (int ch = 0; ch < 4; ch++)
	{
		// handler: PUSH AF / LD A,ch+1 / OUT (FF),A / POP AF / EI / RETI
		const uint8_t h[] = {0xf5, 0x3e, uint8_t(ch + 1), 0xd3, 0xff, 0xf1, 0xfb, 0xed, 0x4d};
		std::memcpy(&m.mem[0x3000 + ch * 0x100], h, sizeof h);
	}
	m.cpu.reset();
	m.run(100000);
	// channel 1 timer marks: every 1280 T-states
	std::vector<uint64_t> t1;
	for (auto &mk : m.marks)
		if (mk.second == 2) t1.push_back(mk.first);
	bool even = t1.size() >= 70;
	for (size_t i = 1; i < t1.size(); i++)
	{
		const int64_t d = int64_t(t1[i] - t1[i - 1]);
		// the CPU takes INT at an instruction boundary: HALT steps are 4 T-states, so the handler
		// entry may move by up to 3 T-states either way around the exact 1280
		even = even && d >= 1280 - 3 && d <= 1280 + 3;
	}
	uint64_t span = t1.size() > 1 ? t1.back() - t1.front() : 0;
	CHECK(even, "channel 1 handler ran %zu times, spacing about 1280", t1.size());
	const int drift = int(span % 1280) <= 640 ? int(span % 1280) : int(span % 1280) - 1280;
	CHECK(t1.size() > 1 && drift >= -3 && drift <= 3, "channel 1 handler entries stay on the 1280 grid (span %llu, off by %d)", (unsigned long long)span, drift);
	CHECK(std::count_if(m.marks.begin(), m.marks.end(), [](auto &mk) { return mk.second != 2; }) == 0, "only channel 1 interrupted");

	// channel 3 counter through the CPU: two edges -> handler 4
	m.marks.clear();
	m.ctc.trigger(3, true); m.ctc.trigger(3, false);
	m.run(m.cpu.cycles() + 200);
	const bool none = std::none_of(m.marks.begin(), m.marks.end(), [](auto &mk) { return mk.second == 4; });
	m.ctc.trigger(3, true);
	m.run(m.cpu.cycles() + 200);
	const bool one = std::count_if(m.marks.begin(), m.marks.end(), [](auto &mk) { return mk.second == 4; }) == 1;
	CHECK(none && one, "channel 3 counter: handler after the 2nd edge only");

	// in-service: a channel 1 interrupt during a long channel 3 handler waits for its RETI
	{
		CtcMachine n;
		std::memcpy(n.mem, prog, sizeof prog);
		const uint8_t h1[] = {0xf5, 0x3e, 0x02, 0xd3, 0xff, 0xf1, 0xfb, 0xed, 0x4d};
		std::memcpy(&n.mem[0x3100], h1, sizeof h1);
		// channel 3 handler: EI then a long delay loop, then mark 4 and RETI. Channel 1 has the
		// higher priority, so it may nest inside channel 3's handler.
		const uint8_t h3[] = {0xf5, 0xc5, 0xfb, 0x06, 0x00, 0x10, 0xfe, 0x3e, 0x04, 0xd3, 0xff, 0xc1, 0xf1, 0xed, 0x4d};
		std::memcpy(&n.mem[0x3300], h3, sizeof h3);
		n.mem[0x2048 + 2] = 0x00; n.mem[0x2049 + 2] = 0x31;
		n.mem[0x2048 + 6] = 0x00; n.mem[0x2049 + 6] = 0x33;
		n.cpu.reset();
		n.run(200);
		n.ctc.trigger(3, true); n.ctc.trigger(3, false); n.ctc.trigger(3, true);
		n.run(20000);
		// expect a channel 1 mark (2) between the start of handler 3 and its end mark (4)
		int first4 = -1, nestedBefore4 = 0;
		for (size_t i = 0; i < n.marks.size(); i++)
		{
			if (n.marks[i].second == 4 && first4 < 0) first4 = int(i);
			if (n.marks[i].second == 2 && first4 < 0) nestedBefore4++;
		}
		CHECK(first4 >= 0 && nestedBefore4 >= 1, "channel 1 nests inside channel 3's handler (%d marks before its RETI)", nestedBefore4);
	}
}

//==========================================================================
//  ZEXDOC / ZEXALL
//==========================================================================

struct CpmBus : Z80Bus {
	uint8_t mem[65536] = {};
	uint8_t read(uint16_t a) override { return mem[a]; }
	void write(uint16_t a, uint8_t v) override { mem[a] = v; }
	uint8_t in(uint16_t) override { return 0xff; }
	void out(uint16_t, uint8_t) override {}
	uint8_t irqAck() override { return 0xff; }
};

bool runZex(const char *path)
{
	std::ifstream f(path, std::ios::binary);
	if (!f)
	{
		std::printf("cannot open %s\n", path);
		return false;
	}
	std::vector<char> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	auto bus = std::make_unique<CpmBus>();
	if (data.size() > 0x10000 - 0x100)
		return false;
	std::memcpy(&bus->mem[0x100], data.data(), data.size());
	bus->mem[0x0000] = 0x76; // warm boot: the program is done
	bus->mem[0x0005] = 0xc9; // BDOS: RET (calls are handled before it runs)
	bus->mem[0x0006] = 0x00; // top of the TPA, which the program loads into SP
	bus->mem[0x0007] = 0xf0;

	std::printf("%s\n", path);
	Z80 cpu(*bus);
	setPc(cpu, 0x100);
	std::string out;
	const auto t0 = std::chrono::steady_clock::now();
	uint64_t instructions = 0;
	for (;;)
	{
		const uint16_t pc = cpu.pc();
		if (pc == 0x0000)
			break;
		if (pc == 0x0005)
		{
			const Z80::State s = cpu.state();
			const int fn = s.bc & 0xff;
			std::string text;
			if (fn == 2)
				text += char(s.de & 0xff);
			else if (fn == 9)
				for (uint16_t a = s.de; bus->mem[a] != '$'; a++)
					text += char(bus->mem[a]);
			for (char c : text)
				if (c != '\r')
					std::putchar(c);
			std::fflush(stdout);
			out += text;
		}
		cpu.step();
		++instructions;
	}
	const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	const uint64_t tstates = cpu.cycles();
	size_t errors = 0, oks = 0;
	for (size_t p = 0; (p = out.find("ERROR", p)) != std::string::npos; p++)
		errors++;
	for (size_t p = 0; (p = out.find("OK", p)) != std::string::npos; p++)
		oks++;
	const bool complete = out.find("Tests complete") != std::string::npos;
	std::printf("\n%s: %zu tests OK, %zu ERROR, %s; %.1f s, %llu instructions, %llu T-states = %.0f MHz Z80 (%.0fx a 2.5 MHz Z80)\n",
		path, oks, errors, complete ? "complete" : "INCOMPLETE", secs, (unsigned long long)instructions,
		(unsigned long long)tstates, tstates / secs / 1e6, tstates / secs / 2.5e6);
	return errors == 0 && complete && oks > 0;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc >= 2 && std::strcmp(argv[1], "zex") == 0)
	{
		if (argc < 3)
		{
			std::printf("usage: z80test zex <zexdoc.com|zexall.com> [...]\n");
			return 2;
		}
		bool ok = true;
		for (int i = 2; i < argc; i++)
			ok = runZex(argv[i]) && ok;
		std::printf("%s\n", ok ? "ZEX: PASS" : "ZEX: FAIL");
		return ok ? 0 : 1;
	}

	const bool all = argc < 2;
	const bool timing = all || std::strcmp(argv[1], "timing") == 0;
	const bool ctc = all || std::strcmp(argv[1], "ctc") == 0;
	if (!timing && !ctc)
	{
		std::printf("usage: z80test [timing|ctc|zex <file.com>...]\n");
		return 2;
	}
	if (timing)
	{
		testTiming();
		testInterrupts();
	}
	if (ctc)
	{
		testCtc();
		testCtcWithZ80();
	}
	std::printf("%d checks, %d failed: %s\n", checks, failures, failures ? "FAIL" : "PASS");
	return failures ? 1 : 0;
}
