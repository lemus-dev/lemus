// vortexdasm: disassembles the Vortex EPROM's ADSP-2105 boot pages.
//   vortexdasm ROM [page-offset-hex ...]   (default: every page whose 4th byte gives a length)
// A boot page holds 4 bytes per 24-bit word (high, middle, low, spare); the first word's
// spare byte is the page length in groups of 8 words, less one (ADSP-2100 Family User's
// Manual, 10.4.4).
#include "../../core/adsp21xx_dasm.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

int main(int argc, char **argv)
{
	if (argc < 2) { std::fprintf(stderr, "usage: vortexdasm ROM [offset ...]\n"); return 2; }
	std::ifstream f(argv[1], std::ios::binary);
	std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), {});
	if (rom.size() != 65536) { std::fprintf(stderr, "expected 64 KB\n"); return 1; }
	std::vector<uint32_t> pages;
	for (int i = 2; i < argc; i++) pages.push_back(uint32_t(std::strtoul(argv[i], nullptr, 16)));
	vortex::adsp21xx_disassembler d;
	for (uint32_t base : pages) {
		int len = (rom[base + 3] + 1) * 8;
		std::printf("; page %04X, %d words\n", base, len);
		for (int i = 0; i < len; i++) {
			uint32_t op = (rom[base + i * 4] << 16) | (rom[base + i * 4 + 1] << 8) | rom[base + i * 4 + 2];
			std::ostringstream s;
			d.disassemble(s, uint32_t(i), op);
			std::printf("%04X  %06X  %s\n", i, op, s.str().c_str());
		}
	}
	return 0;
}
