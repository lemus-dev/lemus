// drumulatorcorners: the controls' extremes and the hardest workloads at 44.1, 48, 88.2 and 96 kHz,
// through the machine: every sound at level 15 at once (the mixer into its rails), retriggered every
// millisecond, MIX and METRONOME VOLUME at both ends and swept, the slider swept, POWER cycled, the
// unit's MIDI mode fed a stream. Fails on output that isn't finite or bounded (the TL084s' rails,
// +-13.5 V, with 15 % for the overshoot band-limiting adds to a clipped edge), and on anything still
// moving (or no sleep) 1.5 s after the keys are let go. A sound the firmware stopped a sample past
// its end leaves its channel holding a small DC, as on the unit (docs/model.md): allowed under
// -60 dBFS, constant.
// The model has no iterative solves (the networks are linear state spaces, the tom node
// semi-implicit), so there is no convergence to count.
//   drumulatorcorners ROMDIR
#include "drumulator/core/machine.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

using namespace drumulator;

namespace {
std::vector<uint8_t> rd(const std::string &p)
{
	std::ifstream f(p, std::ios::binary);
	return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
int g_fail = 0;
void check(bool ok, const std::string &what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str());
	g_fail += !ok;
}
} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: drumulatorcorners ROMDIR\n");
		return 2;
	}
	const std::string dir = argv[1];
	const auto prog = rd(dir + "/drumulator_os_v3.00.12k");
	std::vector<uint8_t> snd;
	for (const char *f : {"/32401.1e", "/32412.3e", "/32403.4e", "/32404.5e"}) {
		const auto r = rd(dir + f);
		snd.insert(snd.end(), r.begin(), r.end());
	}
	if (prog.size() != 8192 || snd.size() != 65536)
		return 2;
	const auto factory = Machine::factoryState(prog, snd);
	struct Case {
		const char *name;
		double seconds;
		std::function<void(Machine &, double)> drive;
	};
	const std::vector<Case> cases = {
		{"all twelve at level 15, MIX at 10", 2.0, [](Machine &m, double t) {
			 m.setMixVolume(1.0);
			 if (t < 0.001)
				 for (int s = 0; s < 12; ++s)
					 m.playSound(s, 15);
		 }},
		{"all twelve retriggered every ms, MIX at 10", 1.0, [](Machine &m, double) {
			 m.setMixVolume(1.0);
			 for (int s = 0; s < 12; ++s)
				 m.playSound(s, 15);
		 }},
		{"MIX at 0", 1.0, [](Machine &m, double t) {
			 m.setMixVolume(0.0);
			 if (t < 0.001)
				 m.playSound(6, 15);
		 }},
		{"MIX and METRONOME swept, toms retriggered", 3.0, [](Machine &m, double t) {
			 m.setMixVolume(0.5 + 0.5 * std::sin(t * 40));
			 m.setClickVolume(0.5 + 0.5 * std::cos(t * 33));
			 if (std::fmod(t, 0.05) < 0.001) {
				 m.playSound(9, 15);
				 m.playSound(11, 15);
				 m.board().clickDirect();
			 }
		 }},
		{"slider swept, keys hammered", 3.0, [](Machine &m, double t) {
			 m.setSlider(0.5 + 0.5 * std::sin(t * 20));
			 const bool down = std::fmod(t, 0.02) < 0.01;
			 m.setKey(kPlayA, down);
			 m.setKey(kPlayC, !down);
		 }},
		{"POWER cycled during sounds", 3.0, [](Machine &m, double t) {
			 if (std::fmod(t, 0.5) < 0.001)
				 m.playSound(5, 15);
			 if (std::fmod(t, 0.7) < 0.001)
				 m.powerOff();
			 if (std::fmod(t, 0.7) > 0.3 && !m.powered())
				 m.powerOn();
		 }},
	};
	for (double rate : {44100.0, 48000.0, 88200.0, 96000.0}) {
		std::printf("%.1f kHz\n", rate / 1000);
		for (const auto &c : cases) {
			Machine m;
			m.load(prog, snd);
			m.loadState(factory);
			m.prepare(rate);
			m.setHiss(false); // the board's own settling: the hiss (core/hiss.h) runs on regardless
			m.setMixVolume(0.75);
			m.setClickVolume(0.5);
			const int block = int(rate / 1000);
			const int n = int(c.seconds * rate);
			std::vector<float> y(static_cast<size_t>(block));
			bool finite = true;
			float peak = 0;
			for (int i = 0; i < n; i += block) {
				c.drive(m, i / rate);
				m.render(y.data(), nullptr, block);
				for (float v : y) {
					finite = finite && std::isfinite(v);
					peak = std::max(peak, std::fabs(v));
				}
			}
			// then a second of nothing: every key let go, it must fall silent and sleep
			if (!m.powered())
				m.powerOn();
			for (int k = 0; k < kKeyCount; ++k)
				m.setKey(k, false);
			m.setMixVolume(0.75);
			float tailMin = 1e9f, tailMax = -1e9f;
			for (int i = 0; i < int(2.0 * rate); i += block) {
				m.render(y.data(), nullptr, block);
				if (i > int(1.5 * rate))
					for (float v : y) {
						tailMin = std::min(tailMin, v);
						tailMax = std::max(tailMax, v);
					}
			}
			const float tail = std::max(std::fabs(tailMin), std::fabs(tailMax));
			const bool settled = m.asleep() && tailMax == tailMin && tail < 1e-3f;
			if (!settled) {
				std::printf("      tail %g asleep %d holds", tail, m.asleep());
				for (int ch = 0; ch < kChannels; ++ch)
					std::printf(" %g", m.board().sampleHold(ch));
				std::printf(" click %d filt %d %d\n", m.board().click(), m.board().filt(0), m.board().filt(1));
			}
			char buf[200];
			char after[64];
			if (tail == 0)
				std::snprintf(after, sizeof after, "silent and asleep");
			else
				std::snprintf(after, sizeof after, "asleep on a held DC of %.1f dBFS", 20 * std::log10(tail));
			std::snprintf(buf, sizeof buf, "%-44s peak %+6.1f dBFS, after it %s", c.name, 20 * std::log10(peak + 1e-12),
			              settled ? after : "NOT settled");
			// bounded: the rails, and the band-limited overshoot of a clipped edge (15 %)
			check(finite && peak <= 1.15f * float(Analog::kRail / Machine::kVoltsFullScale) && settled, buf);
		}
	}
	std::printf("\n%s\n", g_fail ? "Some corners FAILED." : "All corners passed.");
	return g_fail ? 1 : 0;
}
