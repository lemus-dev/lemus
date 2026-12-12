// The Z80 core against an instruction exerciser (zexdoc or zexall, CP/M programs run here as
// test data): a CP/M shell with BDOS functions 2 and 9 at 0005h. Usage: sp12z80test <file.com>
#include "sp12/core/z80/z80.h"

#include <cstdio>
#include <vector>

namespace {

struct Cpm : sp12::Z80::Bus {
	std::vector<uint8_t> mem = std::vector<uint8_t>(65536, 0);
	uint8_t read(uint16_t a) override { return mem[a]; }
	void write(uint16_t a, uint8_t d) override { mem[a] = d; }
	uint8_t in(uint16_t) override { return 0xff; }
	void out(uint16_t, uint8_t) override {}
};

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: %s file.com\n", argv[0]);
		return 2;
	}
	Cpm bus;
	FILE *f = std::fopen(argv[1], "rb");
	if (!f) {
		std::perror(argv[1]);
		return 2;
	}
	const size_t n = std::fread(&bus.mem[0x100], 1, 0xfe00, f);
	std::fclose(f);
	std::printf("loaded %zu bytes\n", n);
	bus.mem[0] = 0x76;  // HALT at 0: the program's exit
	bus.mem[5] = 0xc9;  // RET at the BDOS entry; the call is served below
	bus.mem[6] = 0x00;
	bus.mem[7] = 0xf0;  // top of the TPA, which zex reads for its stack
	sp12::Z80 cpu;
	cpu.setBus(&bus);
	cpu.reset();
	// start at 0100h with a return address of 0000h on the stack
	struct Jump : sp12::Z80::Bus {};
	auto s = cpu.state();
	s.pc = 0x100;
	s.sp = 0xf000;
	cpu.setState(s);
	bus.mem[0xf000] = 0;
	bus.mem[0xf001] = 0;
	bool failed = false;
	std::string line;
	for (;;) {
		cpu.run(1);
		const uint16_t pc = cpu.pc();
		if (pc == 0x0000 || cpu.halted())
			break;
		if (pc == 0x0005) {
			const uint8_t c = uint8_t(cpu.bc() & 0xff);
			if (c == 2) {
				std::putchar(cpu.de() & 0xff);
			} else if (c == 9) {
				for (uint16_t a = cpu.de(); bus.mem[a] != '$'; a++) {
					std::putchar(bus.mem[a]);
					line.push_back(char(bus.mem[a]));
				}
			}
			if (line.find("ERROR") != std::string::npos)
				failed = true;
			if (line.size() > 200)
				line.clear();
			std::fflush(stdout);
		}
	}
	std::printf("\n%s after %llu T-states\n", failed ? "FAILED" : "done", (unsigned long long)cpu.cycles());
	return failed ? 1 : 0;
}
