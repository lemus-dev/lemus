// r100corners: the controls' extremes at 44.1, 48 and 96 kHz. Every sound in the stock kit (the
// firmware's page table) at the lowest and highest pitch step TUNE reaches and full level, hard left
// and hard right, routed BOTH; all eight voices at full level at once on the loudest sounds; STEREO
// VOLUME at both ends. Each: the output finite and within what the DAC and the filters can reach,
// and exact zeros once everything has ended (no noise where nothing makes it). The model has no
// iterative solves: nothing to leave unconverged.
#include "r100/core/machine.h"
#include "r100/tools/romdir.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace r100;

namespace {

int g_fail = 0;
void check(bool ok, const std::string &what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str());
	g_fail += ok ? 0 : 1;
}

// The 24 sounds' first and last pages (the firmware's tables at E4E1h/E4F9h; tools/compare/romsounds.py).
constexpr int kStart[24] = {0x01, 0x17, 0x40, 0x46, 0x4d, 0xfc, 0xc0, 0x80, 0x05, 0x20, 0xed, 0x6d,
                            0x3a, 0x57, 0xb1, 0xa3, 0x13, 0x30, 0xf2, 0xf5, 0xe8, 0x73, 0x36, 0xd8};
constexpr int kEnd[24] = {0x05, 0x20, 0x46, 0x4d, 0x57, 0x00, 0xd8, 0xa3, 0x13, 0x30, 0xf2, 0x73,
                          0x40, 0x6d, 0xc0, 0xb1, 0x17, 0x36, 0xf5, 0xfc, 0xed, 0x80, 0x3a, 0xe8};

// The largest output the stage can make: the DAC's full scale through the filters' gain and
// overshoot (Q 0.72: under 1 %), with margin, in plugin units (10 V = 1). The mix is held inside
// its op-amps' rails.
double bound() { return Analog::kDacVolts * 1.1 / Machine::kVoltsFullScale; }

struct Stats {
	double peak = 0;
	bool finite = true;
};

Stats render(Machine &m, double seconds, double rate)
{
	Stats s;
	const int block = int(rate / 1000);
	std::vector<float> buf[Machine::kOutputs];
	for (auto &b : buf)
		b.resize(size_t(block));
	for (int i = 0; i < int(seconds * 1000); ++i) {
		float *o[Machine::kOutputs];
		for (int k = 0; k < Machine::kOutputs; ++k)
			o[k] = buf[k].data();
		m.render(o, block);
		for (auto &b : buf)
			for (const float x : b) {
				s.finite = s.finite && std::isfinite(x);
				s.peak = std::max(s.peak, double(std::fabs(x)));
			}
	}
	return s;
}

// Starts voice v on a sound: pan (1-15), routed BOTH, at `step` (4.12) and `level`.
void play(Machine &m, int v, int sound, int pan, int step, int level)
{
	auto &pcm = m.board().pcm();
	const uint8_t base = uint8_t(8 * v);
	pcm.write(base + 1, uint8_t(kStart[sound]));
	pcm.write(base + 2, uint8_t(kEnd[sound]));
	pcm.write(base + 3, uint8_t(level));
	pcm.write(base + 4, uint8_t(step & 0xff));
	pcm.write(base + 5, uint8_t(step >> 8));
	pcm.write(base + 6, base);
	pcm.write(base + 0, uint8_t(pan << 4));
	pcm.write(base + 0, uint8_t((pan << 4) | 0x0c | 1));
	m.wake();
}

} // namespace

int main()
{
	const auto roms = tools::loadRoms(tools::defaultRomDir());
	if (!roms.complete()) {
		std::printf("no ROMs: skipped\n");
		return 0;
	}
	for (const double rate : {44100.0, 48000.0, 96000.0}) {
		// without the firmware: the PCM chips alone, every sound at the extremes
		Machine m({}, roms.sound);
		m.prepare(rate);
		Stats all;
		for (const double volume : {0.0, 1.0}) {
			m.setVolume(volume);
			// TUNE -8 and +7: the ends of the step table at E4C1h
			for (const int step : {0x0a14, 0x17f9})
				for (const int pan : {1, 15})
					for (int s = 0; s < 24; ++s) {
						play(m, s % 8, s, pan, step, 0x7f);
						if (s % 8 == 7) {
							const auto st = render(m, 0.3, rate);
							all.finite = all.finite && st.finite;
							all.peak = std::max(all.peak, st.peak);
						}
					}
		}
		// all eight voices at once at full level on the bass drums and snares, centred
		m.setVolume(1.0);
		for (int v = 0; v < 8; ++v)
			play(m, v, (v % 2) ? 1 : 0, 8, 0x1000, 0x7f);
		const auto s8 = render(m, 0.5, rate);
		all.finite = all.finite && s8.finite;
		all.peak = std::max(all.peak, s8.peak);
		render(m, 4.0, rate);
		const auto quiet = render(m, 0.5, rate);
		char buf[220];
		std::snprintf(buf, sizeof buf, "%.1f kHz: every sound at both pitch ends, hard left and right, both volume ends, 8 voices at once: finite, peak %.3f (bound %.3f)",
		              rate / 1000, all.peak, bound());
		check(all.finite && all.peak <= bound(), buf);
		check(quiet.peak == 0.0 && m.asleep(), std::to_string(int(rate)) + " Hz: then exact zeros, asleep");
	}
	std::printf("unconverged solves: none (the model has no iterative solve)\n");
	std::printf("%s\n", g_fail == 0 ? "PASS" : "FAIL");
	return g_fail == 0 ? 0 : 1;
}
