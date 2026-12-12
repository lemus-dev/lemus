// vortexrender: a WAV through the unit at the file's rate (core/unit.h), no JUCE.
//
//   vortexrender ROM IN.wav OUT.wav [--preset N] [--b] [--input X] [--parameter N --value-turns D]...
//                [--tail S]
//
// The unit powers on with its registers as the factory loaded them; --preset picks 1-16 on the
// knob, --b presses A/B; --input the INPUT knob on its 0-10 scale (3.0 otherwise); --parameter and
// --value-turns turn VALUE by D detents with PARAMETER on N; --tail adds S seconds of silence after
// the file (2 otherwise).
#include "vortex/core/unit.h"
#include "vortex/tools/common/wav.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

int main(int argc, char **argv)
{
	if (argc < 4) {
		std::fprintf(stderr, "usage: vortexrender ROM IN.wav OUT.wav [--preset N] [--b] [--input X] [--parameter N --value-turns D]... [--tail S]\n");
		return 1;
	}
	const auto rom = vortex::wav::readFile(argv[1]);
	if (!vortex::Board::checkRom(rom)) {
		std::fprintf(stderr, "vortexrender: %s is not firmware v1.1\n", argv[1]);
		return 1;
	}
	std::vector<float> l, r;
	double rate = 0;
	if (!vortex::wav::read(argv[2], l, r, rate)) {
		std::fprintf(stderr, "vortexrender: can't read %s\n", argv[2]);
		return 1;
	}
	vortex::Unit u(rom);
	u.factoryInitialize();
	u.powerOn();
	double tail = 2;
	for (int i = 4; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--preset" && i + 1 < argc) {
			u.board().setKnob(vortex::Board::kProgram, std::atoi(argv[++i]) - 1);
			u.runSilent(0.4);
		} else if (a == "--b") {
			u.board().setSwitch(vortex::Board::kAB, true);
			u.runSilent(0.15);
			u.board().setSwitch(vortex::Board::kAB, false);
			u.runSilent(0.4);
		} else if (a == "--input" && i + 1 < argc)
			u.inputPot = std::atof(argv[++i]) / 10.0;
		else if (a == "--parameter" && i + 1 < argc) {
			u.board().setKnob(vortex::Board::kParameter, std::atoi(argv[++i]) - 1);
			u.runSilent(0.3);
		} else if (a == "--value-turns" && i + 1 < argc) {
			const int d = std::atoi(argv[++i]);
			for (int k = 0; k < std::abs(d); ++k) {
				u.board().setKnob(vortex::Board::kValue, (u.board().knob(vortex::Board::kValue) + (d > 0 ? 1 : -1)) & 15);
				u.runSilent(0.01);
			}
			u.runSilent(0.3);
		} else if (a == "--tail" && i + 1 < argc)
			tail = std::atof(argv[++i]);
	}
	u.prepare(rate);
	const size_t n = l.size() + size_t(tail * rate);
	l.resize(n, 0.0f);
	r.resize(n, 0.0f);
	std::vector<float> ol(n), orr(n);
	for (size_t at = 0; at < n; at += 512) {
		const int len = int(std::min<size_t>(512, n - at));
		u.process(l.data() + at, r.data() + at, ol.data() + at, orr.data() + at, len);
	}
	// the unit's latency taken off, as a host's compensation does
	const size_t lat = size_t(u.latency());
	ol.erase(ol.begin(), ol.begin() + long(std::min(lat, ol.size())));
	orr.erase(orr.begin(), orr.begin() + long(std::min(lat, orr.size())));
	vortex::wav::write(argv[3], ol, orr, rate);
	std::printf("%s: %zu samples at %.0f Hz\n", argv[3], ol.size(), rate);
	return 0;
}
