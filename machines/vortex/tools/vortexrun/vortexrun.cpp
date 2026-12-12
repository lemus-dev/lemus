// vortexrun: boots the Vortex's firmware headless and reports what the panel shows.
//
//   vortexrun ROM [--seconds S] [--trace N] [--press SWITCH@T[:DUR]] [--knob K=D@T] [--watch]
//
// Prints the two digits and the lamps every 50 ms while they change, and the DSP's state at the end.
// --trace N prints the first N instructions' program counters (with cycles). Switches: store clear
// pedal preset ab tap fab bypass step; knobs: program parameter value.
#include "../../core/board.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace vortex;

namespace {
std::vector<uint8_t> readFile(const char *path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

char digitChar(const float seg[8])
{
	// a b c d e f g as bits 0-6
	int m = 0;
	for (int s = 0; s < 7; ++s)
		if (seg[s] > 0.2f) m |= 1 << s;
	static const struct {
		int mask;
		char c;
	} table[] = {{0x3f, '0'}, {0x06, '1'}, {0x5b, '2'}, {0x4f, '3'}, {0x66, '4'}, {0x6d, '5'}, {0x7d, '6'},
	             {0x07, '7'}, {0x7f, '8'}, {0x6f, '9'}, {0x77, 'A'}, {0x7c, 'b'}, {0x39, 'C'}, {0x5e, 'd'},
	             {0x79, 'E'}, {0x71, 'F'}, {0x00, ' '}, {0x40, '-'}, {0x76, 'H'}, {0x38, 'L'}, {0x73, 'P'},
	             {0x50, 'r'}, {0x54, 'n'}, {0x5c, 'o'}, {0x1c, 'u'}, {0x3e, 'U'}, {0x6e, 'y'}, {0x08, '_'},
	             {0x01, '~'}, {0x58, 'c'}, {0x74, 'h'}, {0x30, 'I'}, {0x78, 't'}};
	for (const auto &t : table)
		if (t.mask == m) return t.c;
	return '?';
}

struct Event {
	double t, dur;
	int kind; // 0 switch, 1 knob
	int which, value;
};

int switchIndex(const std::string &n)
{
	static const char *names[] = {"store", "clear", "pedal", "preset", "ab", "tap", "fab", "bypass", "step"};
	for (int i = 0; i < Board::kSwitchCount; ++i)
		if (n == names[i]) return i;
	return -1;
}
} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: vortexrun ROM [--seconds S] [--trace N] [--press SW@T[:DUR]] [--knob K=D@T]\n");
		return 2;
	}
	auto rom = readFile(argv[1]);
	if (!Board::checkRom(rom)) {
		std::fprintf(stderr, "not a Vortex firmware image (%zu bytes)\n", rom.size());
		return 1;
	}
	double seconds = 3.0;
	long trace = 0;
	std::vector<Event> events;
	for (int i = 2; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
		else if (a == "--trace" && i + 1 < argc) trace = std::atol(argv[++i]);
		else if (a == "--press" && i + 1 < argc) {
			const std::string v = argv[++i];
			const auto at = v.find('@');
			const auto colon = v.find(':');
			Event e{};
			e.kind = 0;
			e.which = switchIndex(v.substr(0, at));
			e.t = std::atof(v.substr(at + 1).c_str());
			e.dur = colon == std::string::npos ? 0.15 : std::atof(v.substr(colon + 1).c_str());
			if (e.which < 0) {
				std::fprintf(stderr, "unknown switch %s\n", v.c_str());
				return 2;
			}
			events.push_back(e);
		} else if (a == "--knob" && i + 1 < argc) {
			const std::string v = argv[++i];
			const auto eq = v.find('='), at = v.find('@');
			Event e{};
			e.kind = 1;
			const std::string k = v.substr(0, eq);
			e.which = k == "program" ? 0 : k == "parameter" ? 1 : 2;
			e.value = std::atoi(v.substr(eq + 1).c_str());
			e.t = at == std::string::npos ? 0 : std::atof(v.substr(at + 1).c_str());
			events.push_back(e);
		}
	}

	Board board(rom);
	if (trace > 0) {
		// instruction by instruction through the boot
		auto &cpu = board.cpu();
		uint32_t last = 0xffffffff;
		for (long n = 0; n < trace; ++n) {
			const uint64_t c = cpu.cycles();
			cpu.run(c + 1);
			if (cpu.pc() != last) std::printf("%10llu  %04X\n", (unsigned long long)cpu.cycles(), cpu.pc());
			last = cpu.pc();
		}
		return 0;
	}

	const int frames = int(seconds * kSampleRate);
	const int step = int(0.05 * kSampleRate);
	std::string lastLine;
	float seg[2][8], lamps[Board::kLampCount];
	board.takeLit(seg, lamps);
	for (int f = 0; f < frames; f += step) {
		const double t = f / kSampleRate;
		for (const auto &e : events) {
			if (e.kind == 0) {
				const bool down = t >= e.t && t < e.t + e.dur;
				board.setSwitch(Board::Switch(e.which), down);
			} else if (t >= e.t) {
				board.setKnob(Board::Knob(e.which), e.value);
			}
		}
		board.runSilent(step);
		board.takeLit(seg, lamps);
		char line[200];
		std::snprintf(line, sizeof line, "[%c%c%c]  A %.2f B %.2f VAL %.2f REG %.2f PED %.2f LVL %.2f OVL %.2f",
		              digitChar(seg[0]), digitChar(seg[1]), seg[1][7] > 0.2f ? '.' : ' ', lamps[0], lamps[1], lamps[2],
		              lamps[3], lamps[4], lamps[5], lamps[6]);
		if (line != lastLine) {
			std::printf("%7.3f s  %s  pc %04X%s\n", t + step / kSampleRate, line, board.cpu().pc(),
			            board.cpu().idle() ? " idle" : "");
			lastLine = line;
		}
	}
	const auto &c = board.codec();
	std::printf("codec: reset %d calibrate %d ctrlA %04X ctrlB %04X (LG %d RG %d LA %d RA %d)\n", c.inReset, c.calibrate,
	            c.ctrlA, c.ctrlB, c.gainL(), c.gainR(), c.attenL(), c.attenR());
	std::printf("u2 %02X  display %04X  instructions %llu  cycles %llu\n", board.u2(), board.displayLatch(),
	            (unsigned long long)board.cpu().instructions(), (unsigned long long)board.cpu().cycles());
	std::printf("DM 3880 = %04X  38B8-BB = %04X %04X %04X %04X\n", board.cpu().dmInternal(0x80),
	            board.cpu().dmInternal(0xb8), board.cpu().dmInternal(0xb9), board.cpu().dmInternal(0xba),
	            board.cpu().dmInternal(0xbb));
	return 0;
}
