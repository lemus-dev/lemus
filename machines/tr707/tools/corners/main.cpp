// tr707corners: the machine at its controls' extremes. For each case: the outputs stay finite and
// inside the op-amps' swing, the diode networks' Newton solves converge (Voices::unconverged), and
// after the sound dies the machine sleeps with exact zeros.
//   tr707corners [--roms DIR]
// Cases: every voice at once with the ACCENT CV at 63, every fader and VOLUME at the top, at
// 44.1, 48, 96 and 192 kHz, the MB63H114's resonator at 0.95 and 1.05, and every fader at zero.
#include "machine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace tr707;

namespace {

std::vector<uint8_t> load(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

struct Case {
	const char *name;
	double rate, mac, level, volume;
};

} // namespace

int main(int argc, char **argv)
{
	std::string roms = std::string(LEMUS_TR707_PRIVATE_ROMS) + "/tr707";
	if (argc > 2 && std::strcmp(argv[1], "--roms") == 0)
		roms = argv[2];
	auto program = load(roms + "/os_rom_firmware.ic13");
	auto voices = load(roms + "/hn61256p_c71_15179694.ic34");
	const auto v2 = load(roms + "/hn61256p_c72_15179695.ic35");
	voices.insert(voices.end(), v2.begin(), v2.end());
	const auto crash = load(roms + "/hn61256p_c73_15179696.ic19");
	const auto ride = load(roms + "/hn61256p_c74_15179697.ic22");
	if (program.size() != kProgramSize || voices.size() != kVoiceRomSize) {
		std::fprintf(stderr, "tr707corners: ROMs missing in %s\n", roms.c_str());
		return 2;
	}
	const auto factory = Machine::factoryState(program, voices, crash, ride);
	const Case cases[] = {
		{"all, top, 44.1k", 44100, 1.0, 1.0, 1.0},
		{"all, top, 48k", 48000, 1.0, 1.0, 1.0},
		{"all, top, 96k", 96000, 1.0, 1.0, 1.0},
		{"all, top, 192k", 192000, 1.0, 1.0, 1.0},
		{"all, top, MAC 0.95", 48000, 0.95, 1.0, 1.0},
		{"all, top, MAC 1.05", 48000, 1.05, 1.0, 1.0},
		{"all, faders 0", 48000, 1.0, 0.0, 1.0},
		{"all, default", 48000, 1.0, 0.75, 0.75},
	};
	bool ok = true;
	const double swing = 8.7 / Machine::kVoltsFullScale; // the op-amps' larger rail
	for (const Case &c : cases) {
		Machine m(program, voices, crash, ride);
		m.loadState(factory);
		m.setMacClockRatio(c.mac);
		m.prepare(c.rate);
		for (int ch = 0; ch < kChannelCount; ++ch)
			m.voices().setLevel(ch, c.level);
		m.voices().setVolume(c.volume);
		const int block = int(c.rate / 1000);
		std::vector<std::vector<float>> buf(kOutputs, std::vector<float>(size_t(block)));
		float *o[kOutputs];
		for (int k = 0; k < kOutputs; ++k)
			o[k] = buf[size_t(k)].data();
		double peak = 0;
		bool finite = true;
		double asleepAt = -1;
		bool nonzeroAsleep = false;
		static const int notes[15] = {35, 36, 37, 38, 39, 40, 41, 42, 45, 46, 48, 49, 51, 54, 56};
		for (int i = 0; i < 8000; ++i) {
			const double t = i / 1000.0;
			// every voice at once, four times, then silence
			if (i >= 1500 && i < 3500 && i % 500 == 0) {
				for (int n : notes) {
					m.midiIn(0x99);
					m.midiIn(uint8_t(n));
					m.midiIn(0x7f);
				}
				m.wake();
			}
			const bool wasAsleep = m.asleep();
			m.render(o, block);
			for (int k = 0; k < kOutputs; ++k)
				for (float x : buf[size_t(k)]) {
					if (!std::isfinite(x))
						finite = false;
					peak = std::max(peak, double(std::fabs(x)));
				}
			if (m.asleep() && asleepAt < 0 && i > 3500)
				asleepAt = t;
			if (wasAsleep && m.asleep()) {
				for (int k = 0; k < kOutputs; ++k)
					for (float x : buf[size_t(k)])
						if (x != 0.0f)
							nonzeroAsleep = true;
			}
		}
		const uint64_t unconverged = m.voices().unconverged();
		if (std::getenv("TR707_CORNERS_DEBUG")) {
			const auto &st = m.voices().state();
			std::printf("  soundIdle %d triggers %03x outL1 %.3g outR1 %.3g lp", int(m.board().soundIdle()), st.triggers, st.outL1, st.outR1);
			for (double v : st.lp)
				std::printf(" %.2g", v);
			std::printf("\n");
		}
		const bool pass = finite && peak <= swing * 1.05 && unconverged == 0 && asleepAt > 0 && !nonzeroAsleep;
		ok &= pass;
		std::printf("%s %-20s peak %.3f (%.2f V)  unconverged %llu  asleep %s%s\n", pass ? "ok  " : "FAIL", c.name, peak, peak * Machine::kVoltsFullScale,
		            (unsigned long long)unconverged, asleepAt > 0 ? (std::to_string(asleepAt - 3.5) + " s after the last hits").c_str() : "never",
		            nonzeroAsleep ? " (non-zero output while asleep)" : "");
	}
	std::printf("%s\n", ok ? "all pass" : "FAILURES");
	return ok ? 0 : 1;
}
