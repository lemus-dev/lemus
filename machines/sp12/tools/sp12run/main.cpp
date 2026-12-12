// The board headless: boot the firmware, show the LCD and the LEDs as they change, press keys and
// move sliders on a script, log ports. Usage:
//   sp12run [--seconds S] [--trace] [--gain] [--script "t:key:down ..."]
// --gain: the latch at 88h's GAIN1 (bit 5, ch1's filter) and GAIN2 (bit 4, ch2's) as they change.
// Script items: <second>:k<key>:<0|1> (matrix key, docs/circuit/cpu.md 5.2), <second>:s<n>:<0-1>
// (slider n), <second>:m<hex bytes> (MIDI in).
#include "sp12/core/board.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> load(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

void traceOut(void *, uint16_t port, uint8_t data)
{
	const uint8_t p = uint8_t(port);
	if (p == 0xa0 || p == 0xa1 || p == 0x58 || p == 0x88 || p == 0xc0)
		return;
	std::printf("  OUT %02x <- %02x\n", p, data);
}

struct Event {
	double t;
	char kind;
	int index;
	double value;
	std::vector<uint8_t> bytes;
};

} // namespace

int main(int argc, char **argv)
{
	const std::string dir = SP12_ROM_DIR;
	double seconds = 3;
	bool trace = false, gain = false;
	std::vector<Event> events;
	for (int i = 1; i < argc; ++i) {
		if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc)
			seconds = std::atof(argv[++i]);
		else if (!std::strcmp(argv[i], "--trace"))
			trace = true;
		else if (!std::strcmp(argv[i], "--gain"))
			gain = true;
		else if (!std::strcmp(argv[i], "--script") && i + 1 < argc) {
			std::istringstream ss(argv[++i]);
			std::string item;
			while (ss >> item) {
				Event e{};
				const auto c1 = item.find(':');
				e.t = std::atof(item.substr(0, c1).c_str());
				const std::string rest = item.substr(c1 + 1);
				e.kind = rest[0];
				if (e.kind == 'm') {
					for (size_t k = 1; k + 1 < rest.size() + 1; k += 2)
						e.bytes.push_back(uint8_t(std::strtol(rest.substr(k, 2).c_str(), nullptr, 16)));
				} else {
					const auto c2 = rest.find(':');
					e.index = std::atoi(rest.substr(1, c2 - 1).c_str());
					e.value = std::atof(rest.substr(c2 + 1).c_str());
				}
				events.push_back(e);
			}
		}
	}
	std::vector<uint8_t> program = load(dir + "/sp12a26.bin");
	const auto b = load(dir + "/sp12b26.bin");
	program.insert(program.end(), b.begin(), b.end());
	std::array<std::vector<uint8_t>, 6> snd{load(dir + "/sp12ms1.bin"), load(dir + "/sp12ms2.bin"), load(dir + "/sp12ms3.bin"),
	                                        load(dir + "/sp12ms4.bin"), load(dir + "/sp12ls12.bin"), load(dir + "/sp12ls34.bin")};
	sp12::Board board(program, snd, load(dir + "/sp12logri_ic88.bin"));
	if (trace)
		board.traceOut = traceOut;
	for (int i = 0; i < 8; ++i)
		board.setSlider(i, 0.5);
	std::string last[2];
	uint8_t lastLeds[2] = {0, 0};
	uint8_t lastGain = 0xff;
	size_t next = 0;
	const uint64_t total = uint64_t(seconds * sp12::kFrameRate);
	double peak = 0;
	for (uint64_t f = 0; f < total; ++f) {
		const double t = double(f) / sp12::kFrameRate;
		while (next < events.size() && events[next].t <= t) {
			const auto &e = events[next++];
			if (e.kind == 'k')
				board.setKey(e.index, e.value != 0);
			else if (e.kind == 's')
				board.setSlider(e.index, e.value);
			else if (e.kind == 'd')
				board.setDynamic(e.value);
			else if (e.kind == 'm')
				for (auto x : e.bytes)
					board.midiIn(x);
			std::printf("%8.3f  event %c%d %g\n", t, e.kind, e.index, e.value);
		}
		const auto &out = board.runFrame();
		if (gain && (board.latch88() & 0x30) != (lastGain & 0x30)) {
			std::printf("%8.4f  GAIN1 %d  GAIN2 %d\n", t, (board.latch88() >> 5) & 1, (board.latch88() >> 4) & 1);
			lastGain = board.latch88();
		}
		for (int c = 0; c < 8; ++c) {
			const double v = (double(out.sample[size_t(c)]) - 2048.0) / 2048.0 * out.level[size_t(c)] / 255.0;
			peak = std::max(peak, std::abs(v));
		}
		for (int l = 0; l < 2; ++l) {
			const auto s = board.lcd().text(l);
			if (s != last[l]) {
				last[l] = s;
				std::printf("%8.3f  LCD%d [%s]  pc=%04x\n", t, l, s.c_str(), board.cpu().pc());
			}
		}
		if (board.leds8C() != lastLeds[0] || board.leds90() != lastLeds[1]) {
			lastLeds[0] = board.leds8C();
			lastLeds[1] = board.leds90();
			std::printf("%8.3f  LEDs 8C=%02x 90=%02x\n", t, lastLeds[0], lastLeds[1]);
		}
		const auto midi = board.takeMidiOut();
		if (!midi.empty()) {
			std::printf("%8.3f  MIDI out", t);
			for (auto x : midi)
				std::printf(" %02x", x);
			std::printf("\n");
		}
	}
	std::printf("done: %llu frames, pc=%04x, peak %.3f\n", (unsigned long long)board.frames(), board.cpu().pc(), peak);
	return 0;
}
