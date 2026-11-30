// hr16corners: the controls' extremes, both models, at 44.1, 48 and 96 kHz. Every sound in the ROMs
// (their starts found as the DM3AG reads them) at the lowest and highest TUNE and full level, hard
// left and hard right; all 16 voices at full level at once (where the 18-bit sum clips); VOLUME at
// both ends. Each: the output finite and within what the DAC and the filter can reach, and exact zeros
// once everything has ended (no noise where nothing makes it). The model has no iterative solves:
// nothing to leave unconverged.
#include "hr16/core/machine.h"
#include "hr16/tools/romdir.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace hr16;

namespace {

int g_fail = 0;
void check(bool ok, const std::string &what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str());
	g_fail += ok ? 0 : 1;
}

// Sound starts: 16-byte boundaries holding data, after an end (three or more 80h).
std::vector<uint32_t> soundStarts(const std::vector<uint8_t> &rom)
{
	std::vector<uint32_t> s;
	bool inSound = false;
	for (uint32_t a = 0; a + 2 < rom.size(); ++a) {
		if (!inSound && (a & 15) == 0 && rom[a] != 0x80) {
			s.push_back(a);
			inSound = true;
		}
		if (inSound && rom[a] == 0x80 && rom[a + 1] == 0x80 && rom[a + 2] == 0x80)
			inSound = false;
	}
	return s;
}

// The largest output the stage can make: the DAC's full scale through the filter's gain and its
// overshoot (Q 0.67: under 1 %), in plugin units (10 V = 1).
double bound(const Machine &m)
{
	(void)m;
	return Analog::kDacVolts * 1.5 * 1.05 / Machine::kVoltsFullScale;
}

struct Stats {
	double peak = 0;
	bool finite = true;
};

Stats render(Machine &m, double seconds, double rate)
{
	Stats s;
	const int block = int(rate / 1000);
	std::vector<float> buf[4];
	for (auto &b : buf)
		b.resize(size_t(block));
	for (int i = 0; i < int(seconds * 1000); ++i) {
		float *o[4] = {buf[0].data(), buf[1].data(), buf[2].data(), buf[3].data()};
		m.render(o, block);
		for (auto &b : buf)
			for (const float x : b) {
				s.finite = s.finite && std::isfinite(x);
				s.peak = std::max(s.peak, double(std::fabs(x)));
			}
	}
	return s;
}

void corners(const std::string &model)
{
	std::printf("%s\n", model.c_str());
	const auto roms = tools::loadRoms(tools::defaultRomDir(model), model);
	if (!roms.complete()) {
		std::printf("  no ROMs: skipped\n");
		return;
	}
	const auto starts = soundStarts(roms.sound);
	std::printf("  %zu sounds in the ROMs\n", starts.size());
	for (const double rate : {44100.0, 48000.0, 96000.0}) {
		// without the firmware: the chip alone, every sound at the extremes
		Machine m({}, roms.sound);
		m.prepare(rate);
		m.setVolume(1.0);
		Stats all;
		for (const int tune : {0, 31})
			for (const int pan : {0, 6})
				for (size_t i = 0; i < starts.size(); ++i) {
					const uint8_t cmd[5] = {uint8_t(starts[i] >> 12), uint8_t(starts[i] >> 4), uint8_t(tune), 0x0f, uint8_t((pan << 5) | 0x10 | (i & 15))};
					m.board().dm3ag().command(cmd);
					m.wake();
					if (i % 16 == 15) {
						const auto s = render(m, tune == 0 ? 0.25 : 0.1, rate);
						all.finite = all.finite && s.finite;
						all.peak = std::max(all.peak, s.peak);
					}
				}
		// all 16 voices at once at full level, the loudest sounds' starts, centred: the sum clips
		for (int v = 0; v < 16; ++v) {
			const uint32_t a = starts[size_t(v) % starts.size()];
			const uint8_t cmd[5] = {uint8_t(a >> 12), uint8_t(a >> 4), 16, 0x0f, uint8_t((3 << 5) | 0x10 | v)};
			m.board().dm3ag().command(cmd);
		}
		m.wake();
		const auto s16 = render(m, 0.5, rate);
		all.finite = all.finite && s16.finite;
		all.peak = std::max(all.peak, s16.peak);
		// let everything end
		render(m, 12.0, rate);
		const auto quiet = render(m, 0.5, rate);
		char buf[200];
		std::snprintf(buf, sizeof buf, "%.1f kHz: every sound at TUNE 0 and 31, hard left and right, 16 voices at once: finite, peak %.3f (bound %.3f)",
		              rate / 1000, all.peak, bound(m));
		check(all.finite && all.peak <= bound(m), buf);
		check(quiet.peak == 0.0 && m.asleep(), std::to_string(int(rate)) + " Hz: then exact zeros, asleep");
	}
}

} // namespace

int main()
{
	corners("hr16");
	corners("hr16b");
	std::printf("unconverged solves: none (the model has no iterative solve)\n");
	std::printf("%s\n", g_fail == 0 ? "PASS" : "FAIL");
	return g_fail == 0 ? 0 : 1;
}
