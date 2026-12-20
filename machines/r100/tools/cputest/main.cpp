// r100cputest: checks the M50734 core (core/m50734.*) and boots the R-100 firmware on it.
//
// Build and run from the repository root:
//   clang++ -std=c++17 -O2 -Wall -Wextra -I machines/r100/core \
//       machines/r100/tools/cputest/main.cpp machines/r100/core/m50734.cpp -o build/r100cputest
//   build/r100cputest                 # CPU self-check, state save/load check, 3 s of rev C
//   build/r100cputest --seconds 10 --rev b --init --roms ../private/roms/r100 --trace --midi 4
//
// --init holds bit 5 of the touch sensor's 4186 at power-on: the firmware then rewrites its MIDI
// key tables (a13c-a1b3), the errata's "ERASE held at power-on", so that bit is likely ERASE.
// --midi T sends a note on (key 36) on each channel from T s; --trace prints the first 2000
// instructions; --quiet leaves out the LCD and PCM byte logs.
//
// The boot run maps the R-100 board as MAME's r100.cpp and the service manual have it: RAM
// 0000-3FFF (two 8 KB battery RAMs), the PCM voice registers 4000-403F (written), the MB63H158
// touch sensor 4100-41FF (read; stubbed: no pad, no key), the LCD 4200 (HD44780 data; RS = P03,
// E = P04), a latch 4300 (written), ROM 4400-FFFF (6P13 at 0000-7FFF of the image, 6P14 at
// 8000-FFFF). It logs the LCD bytes and the text the 2x16 display shows, the PCM register writes,
// the port changes, the interrupts by vector, and any instruction outside the ROM or undefined
// opcode.
#include "m50734.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using r100::M50734;
using r100::StateIo;

static constexpr double kCyclesPerSecond = 2'000'000.0; // Xin 8 MHz / 4

// ---------------------------------------------------------------------------------------------
// CPU self-check: short programs in RAM, results against the 6502/740 behaviour
// ---------------------------------------------------------------------------------------------

namespace selftest {

struct RamBus : M50734::Bus {
	u8 mem[0x10000]{};
	std::vector<u8> tx;
	u64 txCycle = 0;
	M50734 *cpu = nullptr;
	u8 read(u16 a) override { return mem[a]; }
	void write(u16 a, u8 d) override { mem[a] = d; }
	void txByte(u8 d) override { tx.push_back(d); txCycle = cpu->cycles(); }
};

int failures = 0, checks = 0;

void check(bool ok, const char *what, unsigned got, unsigned want)
{
	checks++;
	if (!ok) {
		failures++;
		std::printf("  FAIL %s: got %02X, want %02X\n", what, got, want);
	}
}

// Loads `code` at 0400 with the reset vector there, runs to the JMP * the code must end with (or
// `maxCycles`), and returns the cycles spent after the reset sequence.
u64 runProgram(M50734 &cpu, RamBus &bus, const std::vector<u8> &code, u64 maxCycles = 100000)
{
	std::memset(bus.mem, 0, sizeof bus.mem);
	std::memcpy(bus.mem + 0x400, code.data(), code.size());
	const u16 stop = u16(0x400 + code.size() - 3);
	bus.mem[0xfffe] = 0x00;
	bus.mem[0xffff] = 0x04;
	cpu.reset();
	cpu.run(1); // the reset sequence
	const u64 start = cpu.cycles();
	while (cpu.pc() != stop && cpu.cycles() - start < maxCycles)
		cpu.run(1);
	return cpu.cycles() - start;
}

std::vector<u8> withEnd(std::vector<u8> code)
{
	const u16 at = u16(0x400 + code.size());
	code.insert(code.end(), {0x4c, u8(at), u8(at >> 8)}); // JMP *
	return code;
}

// one instruction's cycles: the program is the instruction then JMP *
unsigned cyclesOf(M50734 &cpu, RamBus &bus, std::vector<u8> code)
{
	return unsigned(runProgram(cpu, bus, withEnd(std::move(code))));
}

int run()
{
	M50734 cpu;
	RamBus bus;
	bus.cpu = &cpu;
	cpu.setBus(&bus);
	enum : u8 { N = 0x80, V = 0x40, T = 0x20, D = 0x08, Z = 0x02, C = 0x01 };
	const u8 flagMask = N | V | Z | C;
	auto adcsbc = [&](const char *name, bool dec, bool carry, u8 op, u8 a, u8 m, u8 wantA, u8 wantF) {
		std::vector<u8> code = {u8(dec ? 0xf8 : 0xd8), u8(carry ? 0x38 : 0x18), 0xa9, a, op, m, 0xd8};
		runProgram(cpu, bus, withEnd(code));
		char what[64];
		std::snprintf(what, sizeof what, "%s A", name);
		check(cpu.a() == wantA, what, cpu.a(), wantA);
		std::snprintf(what, sizeof what, "%s NVZC", name);
		check((cpu.p() & flagMask) == wantF, what, cpu.p() & flagMask, wantF);
	};
	// binary
	adcsbc("ADC 50+50", false, false, 0x69, 0x50, 0x50, 0xa0, N | V);
	adcsbc("ADC FF+01", false, false, 0x69, 0xff, 0x01, 0x00, Z | C);
	adcsbc("ADC 7F+00+C", false, true, 0x69, 0x7f, 0x00, 0x80, N | V);
	adcsbc("SBC 50-B0", false, true, 0xe9, 0x50, 0xb0, 0xa0, N | V);
	adcsbc("SBC 00-01", false, true, 0xe9, 0x00, 0x01, 0xff, N);
	adcsbc("SBC 05-05-!C", false, false, 0xe9, 0x05, 0x05, 0xff, N);
	// decimal (NMOS 6502: N and V from the high nibble before its correction, Z from the binary sum)
	adcsbc("ADC d15+27", true, false, 0x69, 0x15, 0x27, 0x42, 0);
	adcsbc("ADC d99+01", true, false, 0x69, 0x99, 0x01, 0x00, N | C);
	adcsbc("ADC d58+46+C", true, true, 0x69, 0x58, 0x46, 0x05, N | V | C);
	adcsbc("SBC d42-15", true, true, 0xe9, 0x42, 0x15, 0x27, C);
	adcsbc("SBC d00-01", true, true, 0xe9, 0x00, 0x01, 0x99, N);
	adcsbc("SBC d32-02-!C", true, false, 0xe9, 0x32, 0x02, 0x29, C);

	// SEB/CLB on zero page and A, LDM, RRF, COM, TST, INC A, DEC A
	runProgram(cpu, bus, withEnd({0x3c, 0x81, 0x10,  // LDM #$81,$10
	                              0x6f, 0x10,        // SEB 3,$10
	                              0x1f, 0x10,        // CLB 0,$10
	                              0x3c, 0x5a, 0x11,  // LDM #$5A,$11
	                              0x82, 0x11,        // RRF $11
	                              0x3c, 0x0f, 0x12,  // LDM #$0F,$12
	                              0x44, 0x12,        // COM $12
	                              0xa9, 0x40,        // LDA #$40
	                              0xeb,              // SEB 7,A
	                              0xdb,              // CLB 6,A
	                              0x3a,              // INC A
	                              0x1a, 0x1a}));     // DEC A, DEC A
	check(bus.mem[0x10] == 0x88, "SEB 3/CLB 0 zp", bus.mem[0x10], 0x88);
	check(bus.mem[0x11] == 0xa5, "RRF", bus.mem[0x11], 0xa5);
	check(bus.mem[0x12] == 0xf0, "COM", bus.mem[0x12], 0xf0);
	check(cpu.a() == 0x7f, "SEB 7,A CLB 6,A INC DEC DEC", cpu.a(), 0x7f);
	check((cpu.p() & (N | Z)) == 0, "DEC A flags", cpu.p() & (N | Z), 0);
	runProgram(cpu, bus, withEnd({0x3c, 0x00, 0x13, 0x64, 0x13})); // LDM #0,$13; TST $13
	check((cpu.p() & (N | Z)) == Z, "TST 00", cpu.p() & (N | Z), Z);

	// BBS/BBC on zero page and A: each taken branch skips an INX
	runProgram(cpu, bus, withEnd({0xa2, 0x00,             // LDX #0
	                              0x3c, 0x24, 0x20,       // LDM #$24,$20
	                              0x47, 0x20, 0x01, 0xe8, // BBS 2,$20,+1 (taken)
	                              0x67, 0x20, 0x01, 0xe8, // BBS 3,$20,+1 (not taken: INX)
	                              0x77, 0x20, 0x01, 0xe8, // BBC 3,$20,+1 (taken)
	                              0x37, 0x20, 0x01, 0xe8, // BBC 1,$20,+1 (taken)
	                              0xa9, 0x80,             // LDA #$80
	                              0xe3, 0x01, 0xe8,       // BBS 7,A,+1 (taken)
	                              0xd3, 0x01, 0xe8,       // BBC 6,A,+1 (taken)
	                              0x13, 0x01, 0xe8}));    // BBC 0,A,+1 (taken)
	check(cpu.x() == 1, "BBS/BBC", cpu.x(), 1);

	// T flag: ADC/LDA/ORA work on zero page X, A untouched
	runProgram(cpu, bus, withEnd({0xa9, 0x77,       // LDA #$77
	                              0xa2, 0x30,       // LDX #$30
	                              0x3c, 0x05, 0x30, // LDM #$05,$30
	                              0x3c, 0x40, 0x31, // LDM #$40,$31
	                              0x18,             // CLC
	                              0x32,             // SET
	                              0x69, 0x03,       // ADC #$03 -> (X) = 08
	                              0x09, 0x10,       // ORA #$10 -> (X) = 18
	                              0xe8,             // INX
	                              0xa5, 0x30,       // LDA $30 -> (X=31) = 18
	                              0x12}));          // CLT
	check(bus.mem[0x30] == 0x18, "T: ADC/ORA (X)", bus.mem[0x30], 0x18);
	check(bus.mem[0x31] == 0x18, "T: LDA zp to (X)", bus.mem[0x31], 0x18);
	check(cpu.a() == 0x77, "T: A untouched", cpu.a(), 0x77);
	check((cpu.p() & T) == 0, "CLT", cpu.p() & T, 0);
	// PLP restores the T state (and its decoding)
	runProgram(cpu, bus, withEnd({0xa2, 0x40, 0x3c, 0x00, 0x40, 0x32, 0x08, 0x12, 0x28, 0xea, // SET PHP CLT PLP NOP
	                              0xa9, 0x99, 0x12}));                                         // LDA #$99 (to $40), CLT
	check(bus.mem[0x40] == 0x99, "PLP into T state", bus.mem[0x40], 0x99);

	// JSR \$FFnn (special page), BRA, JMP (zp)
	std::vector<u8> code = withEnd({0x22, 0x80,        // JSR \$FF80
	                                0x80, 0x02,        // BRA +2
	                                0xa2, 0xee,        // (skipped)
	                                0x3c, 0x00, 0x50,  // LDM #<target,$50
	                                0x3c, 0x05, 0x51,  // LDM #>target,$51
	                                0xb2, 0x50});      // JMP ($50)
	runProgram(cpu, bus, code, 0); // load only
	bus.mem[0xff80] = 0xa0; bus.mem[0xff81] = 0x5a; bus.mem[0xff82] = 0x60; // LDY #$5A, RTS
	const u16 endAt = u16(0x400 + code.size() - 3);
	bus.mem[0x500] = 0x4c; bus.mem[0x501] = u8(endAt); bus.mem[0x502] = u8(endAt >> 8);
	cpu.reset();
	for (int i = 0; i < 200 && !(cpu.pc() == endAt && i > 2); i++)
		cpu.run(1);
	check(cpu.y() == 0x5a, "JSR \\$FF80", cpu.y(), 0x5a);
	check(cpu.x() != 0xee, "BRA", cpu.x(), 0x80);
	check(cpu.pc() == endAt, "JMP (zp) low", cpu.pc() & 0xff, endAt & 0xff);

	// cycles, as MAME's microcode counts them (one bus access a cycle; the 740's stores read
	// their target first, so STA abs is 5)
	struct { const char *name; std::vector<u8> code; unsigned want; } cyc[] = {
		{"NOP", {0xea}, 2}, {"LDA #", {0xa9, 0}, 2}, {"LDA zp", {0xa5, 0x10}, 3},
		{"LDA abs", {0xad, 0, 0x20}, 4}, {"STA abs", {0x8d, 0, 0x20}, 5}, {"LDM", {0x3c, 1, 0x10}, 4},
		{"SEB zp", {0x0f, 0x10}, 5}, {"RRF", {0x82, 0x10}, 8}, {"BBC zp taken", {0x17, 0x10, 0}, 7},
		{"BBS zp not", {0x07, 0x10, 0}, 5}, {"JSR \\$", {0x22, 0x80}, 5},
	};
	for (auto &c : cyc) {
		// a JSR doesn't come back to JMP *: count it alone
		unsigned got;
		if (c.code[0] == 0x22) {
			runProgram(cpu, bus, {0xea, 0xea, 0xea, 0x4c, 0, 0}, 0);
			bus.mem[0x400] = 0x22; bus.mem[0x401] = 0x80;
			cpu.reset();
			cpu.run(1);
			const u64 t0 = cpu.cycles();
			cpu.run(1);
			got = unsigned(cpu.cycles() - t0);
		} else
			got = cyclesOf(cpu, bus, c.code); // the instruction ends with the fetch of the JMP *
		check(got == c.want, c.name, got, c.want);
	}

	// interrupts: timer 1 every 4 * 1 * 10 = 40 cycles, vector FFF8; the handler clears the
	// request (CLB 1,ICON2) and counts in $60
	{
		std::vector<u8> prog = withEnd({0x3c, 0x00, 0xdc, // LDM #0,PRE1
		                                0x3c, 0x09, 0xdd, // LDM #9,T1
		                                0x3c, 0x01, 0xfe, // LDM #1,ICON2 (timer 1 enable)
		                                0x58});           // CLI
		runProgram(cpu, bus, prog, 0);
		const u8 isr[] = {0xe6, 0x60, 0x3f, 0xfe, 0x40}; // INC $60; CLB 1,$FE; RTI
		std::memcpy(bus.mem + 0x600, isr, sizeof isr);
		bus.mem[0xfff8] = 0x00; bus.mem[0xfff9] = 0x06;
		cpu.reset();
		cpu.run(4000);
		const unsigned n = bus.mem[0x60];
		check(n >= 95 && n <= 100, "timer 1 IRQs in 4000 cycles (~99)", n, 99);
		check(cpu.irqTaken[2] == n, "irqTaken[FFF8]", unsigned(cpu.irqTaken[2]), n);
	}

	// UART: 31250 baud (timer B 1, f(Xin)/8), 8N1: a byte out after 10 bits of 64 cycles; a byte
	// in sets RI and the FFFA interrupt 9.5 bits after its start bit
	{
		std::vector<u8> prog = withEnd({0x3c, 0x01, 0xfb, // LDM #1,TB
		                                0x3c, 0xd1, 0xe6, // LDM #$D1,UCON (RE TE RIE, 8 bit)
		                                0x3c, 0x40, 0xf5, // LDM #$40,P0FN (TxD)
		                                0x37, 0xe7, 0xfd, // BBC 1,USTS,* (TI)
		                                0xa9, 0xf8,       // LDA #$F8
		                                0x85, 0xe4,       // STA UTX
		                                0x58});           // CLI
		runProgram(cpu, bus, prog, 0);
		const u8 isr[] = {0xa5, 0xe5, 0x85, 0x61, 0x85, 0xe5, 0x40}; // LDA URX; STA $61; STA URX; RTI
		std::memcpy(bus.mem + 0x600, isr, sizeof isr);
		bus.mem[0xfffa] = 0x00; bus.mem[0xfffb] = 0x06;
		cpu.reset();
		u64 sent = 0;
		const u64 t0 = cpu.cycles();
		for (bool seenTi = false; !sent && cpu.cycles() - t0 < 1000;) {
			cpu.run(1);
			if (cpu.uartStatus() & 2)
				seenTi = true;
			else if (seenTi)
				sent = cpu.cycles(); // the write to the transmit register
		}
		cpu.run(800);
		check(bus.tx.size() == 1 && bus.tx[0] == 0xf8, "UART tx byte", bus.tx.empty() ? 0 : bus.tx[0], 0xf8);
		const unsigned txTime = unsigned(bus.txCycle - sent);
		check(txTime >= 600 && txTime <= 720, "UART tx frame cycles/4 (~160)", txTime / 4, 160);
		const u64 rxStart = cpu.cycles();
		cpu.rxByte(0x99);
		u64 irqAt = 0;
		for (int i = 0; i < 2000 && !irqAt; i++) {
			cpu.run(1);
			if (cpu.irqTaken[1])
				irqAt = cpu.cycles();
		}
		cpu.run(40); // the handler
		check(bus.mem[0x61] == 0x99, "UART rx byte", bus.mem[0x61], 0x99);
		const unsigned rxTime = unsigned(irqAt - rxStart);
		check(rxTime >= 608 && rxTime <= 640, "UART RI interrupt cycles/4 (~152)", rxTime / 4, 152);
		check((cpu.uartStatus() & 1) == 0, "RI cleared by writing the buffer", cpu.uartStatus() & 1, 0);
	}

	// BRK: lowest priority, through FFF4 (the timer X/CNTR vector)
	{
		runProgram(cpu, bus, withEnd({0x00, 0xea, 0xa0, 0x11}), 0); // BRK, (padding), LDY #$11
		const u8 isr[] = {0xa2, 0x22, 0x40}; // LDX #$22; RTI
		std::memcpy(bus.mem + 0x600, isr, sizeof isr);
		bus.mem[0xfff4] = 0x00; bus.mem[0xfff5] = 0x06;
		cpu.reset();
		cpu.run(60);
		check(cpu.x() == 0x22 && cpu.y() == 0x11, "BRK via FFF4 and back", cpu.x(), 0x22);
		check(cpu.brkTaken == 1 && cpu.irqTaken[4] == 0, "BRK counted as BRK", unsigned(cpu.brkTaken), 1);
	}

	std::printf("CPU self-check: %d checks, %d failed\n", checks, failures);
	return failures;
}

} // namespace selftest

// ---------------------------------------------------------------------------------------------
// The R-100 board, as far as the boot needs it
// ---------------------------------------------------------------------------------------------

// The HD44780 as the firmware drives it: writes only.
struct Lcd {
	u8 ddram[0x80];
	u8 ac = 0;
	bool inc = true, shiftDisplay = false, eightBit = true, twoLines = false, on = false, cgram = false;
	int shift = 0;
	bool haveNibble = false;
	u8 nibble = 0;
	u64 writes = 0;
	Lcd() { std::memset(ddram, 0x20, sizeof ddram); }

	void exec(bool rs, u8 d)
	{
		writes++;
		if (rs) {
			if (cgram) {
				ac = u8((ac + (inc ? 1 : -1)) & 0x3f);
				return;
			}
			ddram[ac & 0x7f] = d;
			ac = u8((ac + (inc ? 1 : -1)) & 0x7f);
			if (shiftDisplay)
				shift += inc ? 1 : -1;
			return;
		}
		if (d & 0x80) { ac = d & 0x7f; cgram = false; }
		else if (d & 0x40) { ac = d & 0x3f; cgram = true; }
		else if (d & 0x20) { eightBit = d & 0x10; twoLines = d & 0x08; }
		else if (d & 0x10) {
			if (d & 0x08) shift += (d & 0x04) ? 1 : -1;
			else ac = u8((ac + ((d & 0x04) ? 1 : -1)) & 0x7f);
		}
		else if (d & 0x08) on = d & 0x04;
		else if (d & 0x04) { inc = d & 0x02; shiftDisplay = d & 0x01; }
		else if (d & 0x02) { ac = 0; shift = 0; cgram = false; }
		else if (d & 0x01) { std::memset(ddram, 0x20, sizeof ddram); ac = 0; shift = 0; inc = true; cgram = false; }
	}
	// one E strobe with the data bus; in 4-bit mode two strobes make a byte (D7-D4 first)
	void strobe(bool rs, u8 bus)
	{
		if (eightBit) {
			exec(rs, bus);
			return;
		}
		if (!haveNibble) {
			nibble = bus & 0xf0;
			haveNibble = true;
		} else {
			haveNibble = false;
			exec(rs, u8(nibble | (bus >> 4)));
		}
	}
	static std::string glyph(u8 c)
	{
		if (c >= 0x20 && c < 0x7e && c != 0x5c)
			return std::string(1, char(c));
		char b[8];
		std::snprintf(b, sizeof b, "{%02x}", c);
		return b;
	}
	std::string line(int n) const
	{
		std::string s;
		for (int i = 0; i < 16; i++) {
			const int a = twoLines ? ((n ? 0x40 : 0x00) + ((i + shift) % 40 + 40) % 40) : ((i + shift) % 80 + 80) % 80;
			s += glyph(ddram[a]);
		}
		return s;
	}
	std::string text() const { return on ? "[" + line(0) + "] [" + line(1) + "]" : "(display off)"; }
};

struct R100Bus : M50734::Bus {
	M50734 *cpu = nullptr;
	u8 rom[0x10000]{};
	u8 ram[0x4000]{};
	Lcd lcd;
	u8 lcdBus = 0;
	u8 p0 = 0x00;
	bool initKey = false;
	bool quiet = false;
	int lcdLogged = 0, pcmLogged = 0, portLogged = 0, oddLogged = 0;
	u64 pcmWrites = 0, latchWrites = 0, cntrEdges = 0, txCount = 0;
	u64 firstCntr = 0, lastCntr = 0;
	std::map<u16, u64> sensorReads;
	std::map<int, u64> pcmPerReg;
	std::vector<std::pair<u64, u8>> latchLog;
	std::vector<u8> txBytes;
	std::string lastText;
	bool silent = false;
	// everything the chip does to the board, with its cycle, while `record` (the state check)
	bool record = false;
	std::vector<std::pair<u64, u32>> events;
	enum : u32 { EvPcm = 1u << 24, EvLcd = 2u << 24, EvLatch = 3u << 24, EvTx = 4u << 24, EvPort = 5u << 24,
	             EvWd = 6u << 24, EvSensor = 7u << 24 };
	void ev(u32 what)
	{
		if (record)
			events.push_back({cpu->cycles(), what});
	}
	void mute()
	{
		quiet = silent = true;
		lcdLogged = pcmLogged = portLogged = oddLogged = 1 << 30;
	}

	double t() const { return double(cpu->cycles()) / kCyclesPerSecond; }

	u8 read(u16 a) override
	{
		if (a >= 0x4100 && a < 0x4200) {
			sensorReads[a]++;
			ev(EvSensor | (a & 0xff));
			if (a == 0x4186 && initKey && cpu->cycles() < 2000)
				return 0x20;
			return 0x00; // no pad, no key: the flags are active high
		}
		if (oddLogged++ < 40)
			std::printf("%10.6f  read of unmapped %04X at pc %04X\n", t(), a, cpu->ppc());
		return 0xff;
	}
	void write(u16 a, u8 d) override
	{
		if (a >= 0x4000 && a < 0x4100) {
			pcmWrites++;
			ev(EvPcm | u32(a & 0xff) << 8 | d);
			pcmPerReg[a & 0xff]++;
			if (pcmLogged++ < 120 && !quiet)
				std::printf("%10.6f  PCM %04X = %02X (voice %d reg %d) cycle %llu\n", t(), a, d, (a >> 3) & 7, a & 7,
				            (unsigned long long)cpu->cycles());
			return;
		}
		if (a >= 0x4200 && a < 0x4300) {
			lcdBus = d;
			return;
		}
		if (a >= 0x4300 && a < 0x4400) {
			latchWrites++;
			ev(EvLatch | d);
			if (latchLog.empty() || latchLog.back().second != d)
				latchLog.push_back({cpu->cycles(), d});
			return;
		}
		if (oddLogged++ < 40)
			std::printf("%10.6f  write of unmapped %04X = %02X at pc %04X\n", t(), a, d, cpu->ppc());
	}
	u8 dmeRead(u16 a) override
	{
		if (oddLogged++ < 40)
			std::printf("%10.6f  cartridge (DME) read %04X at pc %04X\n", t(), a, cpu->ppc());
		return 0xff; // no cartridge
	}
	void dmeWrite(u16 a, u8 d) override
	{
		if (oddLogged++ < 40)
			std::printf("%10.6f  cartridge (DME) write %04X = %02X at pc %04X\n", t(), a, d, cpu->ppc());
	}
	u8 portIn(int port) override
	{
		(void)port;
		return 0xff;
	}
	void portOut(int port, u8 pins) override
	{
		ev(EvPort | u32(port) << 8 | pins);
		if (port == 0) {
			const u8 old = p0;
			p0 = pins;
			if ((old ^ pins) & 0x04) {
				cntrEdges++;
				if (!firstCntr) firstCntr = cpu->cycles();
				lastCntr = cpu->cycles();
			}
			if ((old & 0x10) && !(pins & 0x10)) { // E falls: the HD44780 takes the bus
				const bool rs = pins & 0x08;
				if (lcdLogged++ < 300 && !quiet)
					std::printf("%10.6f  LCD %s %02X %s\n", t(), rs ? "data" : "cmd ", lcdBus, rs ? Lcd::glyph(lcdBus).c_str() : "");
				ev(EvLcd | u32(rs) << 8 | lcdBus);
				lcd.strobe(rs, lcdBus);
			}
			if (((old ^ pins) & ~0x1c) == 0)
				return; // only CNTR, RS or E moved
		}
		if (portLogged++ < 60)
			std::printf("%10.6f  P%d pins = %02X (latch %02X dir %02X)\n", t(), port, pins, cpu->portLatch(port), cpu->portDir(port));
	}
	void txByte(u8 d) override
	{
		txCount++;
		ev(EvTx | d);
		if (txBytes.size() < 64)
			txBytes.push_back(d);
	}
	void wdOut(bool level) override
	{
		ev(EvWd | u32(level));
		if (!silent)
			std::printf("%10.6f  WDout %d\n", t(), level ? 1 : 0);
	}
};

struct Tracer {
	R100Bus *bus;
	M50734 *cpu;
	u64 instructions = 0;
	int outside = 0;
	int traceLeft = 0;
	bool histogram = false;
	std::map<u16, u64> pcs;
};

static void traceFn(void *ctx, u16 pc, u8 op)
{
	auto *tr = static_cast<Tracer *>(ctx);
	tr->instructions++;
	if (pc < 0x4400 && tr->outside++ < 20)
		std::printf("%10.6f  instruction outside the ROM: %04X (op %02X, last %04X)\n", tr->bus->t(), pc, op, tr->cpu->ppc());
	if (tr->traceLeft > 0) {
		tr->traceLeft--;
		std::printf("  %04X  %02X  A=%02X X=%02X Y=%02X P=%02X S=%02X  %llu\n", pc, op, tr->cpu->a(), tr->cpu->x(),
		            tr->cpu->y(), tr->cpu->p(), tr->cpu->s(), (unsigned long long)tr->cpu->cycles());
	}
	if (tr->histogram)
		tr->pcs[pc]++;
}

// the board's wiring of the chip
static void wire(R100Bus &bus, M50734 &cpu)
{
	bus.cpu = &cpu;
	cpu.setBus(&bus);
	cpu.mapRead(0x0000, 0x3fff, bus.ram);
	cpu.mapWrite(0x0000, 0x3fff, bus.ram);
	cpu.mapRead(0x4400, 0xffff, bus.rom + 0x4400);
	// MAME's r100.cpp: P0 floats to 20 (P05 pulled up), P3 to 02
	cpu.setPortPull(0, 0x20);
	cpu.setPortPull(1, 0x00);
	cpu.setPortPull(2, 0x00);
	cpu.setPortPull(3, 0x02);
}

// Warm load: chip A boots, takes MIDI bytes, and is saved at 3.56 s with a byte half received and
// more queued, just before the firmware redraws the display. Chip B, every byte of it set to A5
// and then wired again (so whatever a load misses stays garbage), loads that save onto a copy of
// A's board (RAM, LCD, ports). Both
// then run 0.25 s in step, with more MIDI bytes sent to both on the way: every bus event with its
// cycle, the cycle counts and a final save of each must be equal.
static int stateCheck(const R100Bus &roms)
{
	auto busA = std::make_unique<R100Bus>(), busB = std::make_unique<R100Bus>();
	std::memcpy(busA->rom, roms.rom, sizeof busA->rom);
	std::memcpy(busB->rom, roms.rom, sizeof busB->rom);
	busA->mute();
	busB->mute();
	busA->initKey = true; // factory MIDI key tables, so the notes play
	M50734 cpuA, cpuB;
	wire(*busA, cpuA);
	wire(*busB, cpuB);
	auto note = [](M50734 &c, u8 channel) {
		c.rxByte(u8(0x90 | channel));
		c.rxByte(36);
		c.rxByte(100);
	};
	std::memset(static_cast<void *>(&cpuB), 0xa5, sizeof cpuB);
	cpuB.mapRead(0x0000, 0xffff, nullptr);
	cpuB.mapWrite(0x0000, 0xffff, nullptr);
	cpuB.setTrace(nullptr, nullptr);
	wire(*busB, cpuB);

	cpuA.reset();
	while (cpuA.cycles() < u64(3.56 * kCyclesPerSecond))
		cpuA.run(2000);
	note(cpuA, 0);
	note(cpuA, 9);
	cpuA.run(500);
	std::vector<u8> blob;
	{
		StateIo out(blob);
		cpuA.io(out);
	}
	const int queuedAtSave = cpuA.rxQueued();
	*busB = *busA;
	busB->cpu = &cpuB;
	StateIo in(blob.data(), blob.size());
	cpuB.io(in);
	int failures = in.ok() ? 0 : 1;

	busA->record = busB->record = true;
	const u64 start = cpuA.cycles(), end = start + u64(0.25 * kCyclesPerSecond), again = start + 100000;
	bool sent = false;
	while (cpuA.cycles() < end) {
		if (!sent && cpuA.cycles() >= again) {
			note(cpuA, 1);
			note(cpuB, 1);
			sent = true;
		}
		cpuA.run(2000);
		cpuB.run(2000);
	}
	std::vector<u8> endA, endB;
	{
		StateIo a(endA), b(endB);
		cpuA.io(a);
		cpuB.io(b);
	}
	size_t firstDiff = 0;
	while (firstDiff < busA->events.size() && firstDiff < busB->events.size() &&
	       busA->events[firstDiff] == busB->events[firstDiff])
		firstDiff++;
	const bool sameEvents = busA->events == busB->events;
	failures += !sameEvents + (cpuA.cycles() != cpuB.cycles()) + (endA != endB);
	// a short blob must fail
	M50734 cpuC;
	StateIo shortIn(blob.data(), blob.size() - 1);
	cpuC.io(shortIn);
	failures += shortIn.ok();

	std::map<u32, int> kinds;
	for (auto &e : busA->events)
		kinds[e.second >> 24]++;
	std::printf("State save/load: %zu-byte save at cycle %llu (%d MIDI bytes queued), load %s; then %llu cycles: "
	            "%zu events (PCM %d, LCD %d, sensor %d, port %d, latch %d) %s, cycles %s, final saves %s, short save %s\n",
	            blob.size(), (unsigned long long)start, queuedAtSave, in.ok() ? "ok" : "FAILED",
	            (unsigned long long)(end - start), busA->events.size(), kinds[1], kinds[2], kinds[7], kinds[5], kinds[3],
	            sameEvents ? "equal" : "DIFFER", cpuA.cycles() == cpuB.cycles() ? "equal" : "DIFFER",
	            endA == endB ? "equal" : "DIFFER", shortIn.ok() ? "LOADED" : "refused");
	if (!sameEvents && firstDiff < busA->events.size() && firstDiff < busB->events.size())
		std::printf("  first difference, event %zu: A %08X at %llu, B %08X at %llu\n", firstDiff, busA->events[firstDiff].second,
		            (unsigned long long)busA->events[firstDiff].first, busB->events[firstDiff].second,
		            (unsigned long long)busB->events[firstDiff].first);
	return failures;
}

static bool loadFile(const std::string &path, u8 *dst, size_t size)
{
	FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return false;
	const size_t n = std::fread(dst, 1, size, f);
	std::fclose(f);
	return n == size;
}

int main(int argc, char **argv)
{
	double seconds = 3.0;
	std::string roms = "../private/roms/r100", rev = "c";
	bool init = false, trace = false, quiet = false;
	double midiAt = -1;
	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		if (a == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
		else if (a == "--roms" && i + 1 < argc) roms = argv[++i];
		else if (a == "--rev" && i + 1 < argc) rev = argv[++i];
		else if (a == "--init") init = true;
		else if (a == "--trace") trace = true;
		else if (a == "--quiet") quiet = true;
		else if (a == "--midi" && i + 1 < argc) midiAt = std::atof(argv[++i]);
		else {
			std::fprintf(stderr, "usage: %s [--seconds S] [--roms DIR] [--rev b|c] [--init] [--trace] [--quiet] [--midi T]\n", argv[0]);
			return 2;
		}
	}

	const int selfFailures = selftest::run();

	static R100Bus bus;
	M50734 cpu;
	bus.cpu = &cpu;
	bus.initKey = init;
	bus.quiet = quiet;
	if (!loadFile(roms + "/kawai_6p13" + rev + ".u18", bus.rom, 0x8000) ||
	    !loadFile(roms + "/kawai_6p14" + rev + ".u16", bus.rom + 0x8000, 0x8000)) {
		std::fprintf(stderr, "can't read the ROMs in %s\n", roms.c_str());
		return 2;
	}
	const int stateFailures = stateCheck(bus);
	wire(bus, cpu);
	Tracer tracer{&bus, &cpu, 0, 0, 0, false, {}};
	tracer.traceLeft = trace ? 2000 : 0;
	cpu.setTrace(traceFn, &tracer);
	cpu.reset();

	std::printf("\nR-100 rev %s boot, %.1f s (%s)\n", rev.c_str(), seconds, init ? "init key held" : "no key");
	const u64 total = u64(seconds * kCyclesPerSecond);
	const u64 slice = 2000; // 1 ms
	u64 irqAtHalf[5]{};
	int midiSent = 0;
	while (cpu.cycles() < total) {
		cpu.run(int(slice));
		// --midi T: from T seconds, a note on (key 36, velocity 100) on each channel 1-16, 50 ms apart
		if (midiAt >= 0 && midiSent < 16 && bus.t() >= midiAt + 0.05 * midiSent) {
			const u64 before = bus.pcmWrites;
			cpu.rxByte(u8(0x90 | midiSent));
			cpu.rxByte(36);
			cpu.rxByte(100);
			std::printf("%10.6f  MIDI in %02X 24 64 (PCM writes so far %llu)\n", bus.t(), 0x90 | midiSent, (unsigned long long)before);
			midiSent++;
		}
		const std::string text = bus.lcd.text();
		if (text != bus.lastText) {
			std::printf("%10.6f  DISPLAY %s\n", bus.t(), text.c_str());
			bus.lastText = text;
		}
		if (!tracer.histogram && cpu.cycles() >= total - total / 4) {
			tracer.histogram = true; // the last quarter: where the main loop runs
			for (int i = 0; i < 5; i++)
				irqAtHalf[i] = cpu.irqTaken[i];
		}
		if (cpu.jammed()) {
			std::printf("%10.6f  JAMMED: undefined opcode at %04X\n", bus.t(), cpu.jamPc());
			break;
		}
	}

	std::printf("\nsummary after %.3f s, %llu instructions\n", bus.t(), (unsigned long long)tracer.instructions);
	std::printf("  display: %s\n", bus.lcd.text().c_str());
	std::printf("  LCD writes %llu, function set: %s, %s\n", (unsigned long long)bus.lcd.writes,
	            bus.lcd.eightBit ? "8-bit" : "4-bit", bus.lcd.twoLines ? "2 lines" : "1 line");
	static const char *vec[5] = {"FFFC (_INT2)", "FFFA (_INT1/RI)", "FFF8 (timers 1-3)", "FFF6 (HE/VE)", "FFF4 (timer X/CNTR)"};
	const double lastQuarter = double(total / 4) / kCyclesPerSecond;
	for (int i = 0; i < 5; i++)
		std::printf("  IRQ %-20s %8llu taken, %8.1f /s over the last quarter\n", vec[i], (unsigned long long)cpu.irqTaken[i],
		            double(cpu.irqTaken[i] - irqAtHalf[i]) / lastQuarter);
	std::printf("  BRK %llu, PC %04X, ICON1 %02X ICON2 %02X ICON3 %02X, P0FN %02X, UCON %02X USTS %02X, timer B %02X\n",
	            (unsigned long long)cpu.brkTaken, cpu.pc(), cpu.icon(1), cpu.icon(2), cpu.icon(3), cpu.p0Function(),
	            cpu.uartControl(), cpu.uartStatus(), cpu.timerB());
	std::printf("  timers: 1 pre %02X t %02X, 2 pre %02X t %02X, 3 pre %02X t %02X, X reload %04X\n", cpu.prescalerReload(0),
	            cpu.timerReload(0), cpu.prescalerReload(1), cpu.timerReload(1), cpu.prescalerReload(2), cpu.timerReload(2),
	            cpu.timerXReload());
	if (bus.cntrEdges > 1)
		std::printf("  CNTR (P02) toggles %llu, %.1f Hz square wave\n", (unsigned long long)bus.cntrEdges,
		            double(bus.cntrEdges - 1) / 2.0 / (double(bus.lastCntr - bus.firstCntr) / kCyclesPerSecond));
	std::printf("  PCM writes %llu:", (unsigned long long)bus.pcmWrites);
	for (auto &[r, n] : bus.pcmPerReg)
		std::printf(" %02X:%llu", r, (unsigned long long)n);
	std::printf("\n  latch 4300 writes %llu, values:", (unsigned long long)bus.latchWrites);
	for (size_t i = 0; i < bus.latchLog.size() && i < 24; i++)
		std::printf(" %02X@%.3f", bus.latchLog[i].second, double(bus.latchLog[i].first) / kCyclesPerSecond);
	std::printf("\n  sensor reads:");
	for (auto &[a, n] : bus.sensorReads)
		std::printf(" %04X:%llu", a, (unsigned long long)n);
	std::printf("\n  MIDI out %llu bytes:", (unsigned long long)bus.txCount);
	for (u8 b : bus.txBytes)
		std::printf(" %02X", b);
	std::printf("\n  instructions outside the ROM: %d, jammed: %s\n", tracer.outside, cpu.jammed() ? "yes" : "no");
	std::vector<std::pair<u64, u16>> top;
	for (auto &[pc, n] : tracer.pcs)
		top.push_back({n, pc});
	std::sort(top.rbegin(), top.rend());
	std::printf("  busiest instructions over the last quarter:");
	for (size_t i = 0; i < top.size() && i < 16; i++)
		std::printf(" %04X:%llu", top[i].second, (unsigned long long)top[i].first);
	std::printf("\n");
	return selfFailures || stateFailures ? 1 : 0;
}
