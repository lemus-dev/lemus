// hr16bench: the machine on fixed workloads, from a new instance's state (Machine::factoryState).
//   hr16bench [--model hr16|hr16b] time            CPU % of a core at 44.1 and 48 kHz, worst block, time asleep,
//                                                   and Mins/s (the 80C31's instructions a second)
//   hr16bench [--model hr16|hr16b] golden DIR      writes each workload's render (OUT 1 and OUT 2, 48 kHz)
//   hr16bench [--model hr16|hr16b] check DIR       the largest difference against them, in dB
// Workloads: idle (the 80C31 running, the outputs asleep), hit (a snare a second), kit (a busy 16th
// pattern from MIDI), demo (the firmware's own demo song: PATT held, PLAY), all16 (every voice kept
// sounding, OUT 2 on), sliders (VOLUME and the data slider moving while the kit plays).
#include "hr16/core/machine.h"
#include "hr16/tools/romdir.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

using namespace hr16;

namespace {

std::vector<uint8_t> g_rom, g_sound, g_factory;

struct Workload {
	const char *name;
	double seconds;
	bool out2;
	std::function<void(Machine &, double t, double dt)> drive; // each 1 ms block
};

void note(Machine &m, int n, int v)
{
	m.board().midiIn(0x99);
	m.board().midiIn(uint8_t(n));
	m.board().midiIn(uint8_t(v));
	m.wake();
}

bool crossed(double t, double dt, double period, double phase = 0)
{
	return std::floor((t - phase) / period) != std::floor((t - phase - dt) / period) && t >= phase;
}

void kit(Machine &m, double t, double dt)
{
	const double sixteenth = 0.125;
	if (crossed(t, dt, sixteenth)) {
		const int step = int(std::floor(t / sixteenth + 1e-9)) % 16;
		note(m, 42, step % 2 ? 70 : 110); // closed hat
		if (step % 4 == 0)
			note(m, 35, 127); // kick
		if (step % 8 == 4)
			note(m, 38, 120); // snare
		if (step == 14)
			note(m, 46, 100); // open hat
		if (step == 15)
			note(m, 49, 127); // crash
		if (step == 11 || step == 13)
			note(m, 45 + step % 3, 100); // toms
	}
}

std::vector<Workload> workloads()
{
	return {
		{"idle", 10.0, false, [](Machine &, double, double) {}},
		{"hit", 10.0, false, [](Machine &m, double t, double dt) {
			 if (crossed(t, dt, 1.0, 0.1))
				 note(m, 38, 127);
		 }},
		{"kit", 10.0, false, kit},
		{"demo", 12.0, false, [](Machine &m, double t, double dt) {
			 // the demo song: hold PATT, press PLAY (the HR-16:B's sticker: "Press and hold PATT, Press PLAY")
			 if (crossed(t, dt, 100.0, 0.1))
				 m.board().setKey(kPatt, true);
			 if (crossed(t, dt, 100.0, 0.2))
				 m.board().setKey(kPlay, true);
			 if (crossed(t, dt, 100.0, 0.3)) {
				 m.board().setKey(kPlay, false);
				 m.board().setKey(kPatt, false);
			 }
		 }},
		{"all16", 6.0, true, [](Machine &m, double t, double dt) {
			 static const int notes[16] = {35, 38, 42, 44, 46, 39, 54, 56, 48, 47, 45, 43, 51, 49, 37, 70};
			 if (crossed(t, dt, 0.02))
				 note(m, notes[int(std::floor(t / 0.02)) % 16], 127);
		 }},
		{"sliders", 10.0, false, [](Machine &m, double t, double dt) {
			 kit(m, t, dt);
			 m.setVolume(0.5 + 0.5 * std::sin(t * 3.0));
		 }},
	};
}

struct Result {
	std::vector<float> out[4];
	double seconds = 0, worstBlock = 0, asleep = 0;
	uint64_t cycles = 0;
};

Result run(const Workload &w, double rate)
{
	Machine m(g_rom, g_sound);
	m.loadState(g_factory);
	m.prepare(rate);
	Result r;
	const int block = int(rate / 1000);
	std::vector<float> buf[4];
	for (auto &b : buf)
		b.resize(size_t(block));
	const int blocks = int(w.seconds * 1000);
	const uint64_t c0 = m.board().cpu().cycles();
	const auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < blocks; ++i) {
		const double t = (i + 1) / 1000.0;
		w.drive(m, t, 0.001);
		float *o[4] = {buf[0].data(), buf[1].data(), w.out2 ? buf[2].data() : nullptr, w.out2 ? buf[3].data() : nullptr};
		const auto b0 = std::chrono::steady_clock::now();
		m.render(o, block);
		const double dtb = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count();
		r.worstBlock = std::max(r.worstBlock, dtb / 0.001);
		r.asleep += m.asleep() ? 0.001 : 0;
		for (int k = 0; k < 4; ++k)
			if (o[k])
				r.out[k].insert(r.out[k].end(), buf[k].begin(), buf[k].end());
	}
	r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	r.cycles = m.board().cpu().cycles() - c0;
	return r;
}

void writeRaw(const std::string &path, const std::vector<float> &v)
{
	std::ofstream f(path, std::ios::binary);
	f.write(reinterpret_cast<const char *>(v.data()), std::streamsize(v.size() * sizeof(float)));
}

std::vector<float> readRaw(const std::string &path)
{
	const auto b = tools::loadFile(path);
	std::vector<float> v(b.size() / sizeof(float));
	std::memcpy(v.data(), b.data(), v.size() * sizeof(float));
	return v;
}

} // namespace

int main(int argc, char **argv)
{
	std::string model = "hr16";
	int a = 1;
	if (argc > 2 && std::strcmp(argv[1], "--model") == 0) {
		model = argv[2];
		a = 3;
	}
	if (argc <= a) {
		std::fprintf(stderr, "usage: hr16bench [--model hr16|hr16b] time | golden DIR | check DIR\n");
		return 2;
	}
	const std::string mode = argv[a];
	const auto roms = tools::loadRoms(tools::defaultRomDir(model), model);
	if (!roms.complete()) {
		std::fprintf(stderr, "hr16bench: no %s ROMs\n", model.c_str());
		return 2;
	}
	g_rom = roms.program;
	g_sound = roms.sound;
	g_factory = Machine::factoryState(g_rom, g_sound);
	if (mode == "time") {
		std::printf("%-8s %8s %8s %9s %8s %8s\n", "workload", "44.1 %", "48 %", "worst %", "asleep", "Mins/s");
		for (const auto &w : workloads()) {
			const auto r44 = run(w, 44100), r48 = run(w, 48000);
			// the 80C31's instructions a second: machine cycles / 1.6 cycles an instruction on average is
			// a guess; report cycles a second of host time instead (millions)
			std::printf("%-8s %8.2f %8.2f %9.1f %7.0f%% %8.0f\n", w.name, 100 * r44.seconds / w.seconds, 100 * r48.seconds / w.seconds, 100 * r48.worstBlock,
			            100 * r48.asleep / w.seconds, double(r48.cycles) / r48.seconds / 1e6);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > a + 1) {
		const std::string dir = argv[a + 1];
		double worst = -400;
		for (const auto &w : workloads()) {
			const auto r = run(w, 48000);
			for (int k = 0; k < 4; ++k) {
				if (r.out[k].empty())
					continue;
				const std::string path = dir + "/" + model + "-" + w.name + "-" + std::to_string(k) + ".f32";
				if (mode == "golden")
					writeRaw(path, r.out[k]);
				else {
					const auto g = readRaw(path);
					double d = g.size() == r.out[k].size() ? 0 : 1;
					for (size_t i = 0; i < g.size() && i < r.out[k].size(); ++i)
						d = std::max(d, double(std::fabs(g[i] - r.out[k][i])));
					const double db = d > 0 ? 20 * std::log10(d) : -400;
					worst = std::max(worst, db);
					std::printf("%-8s out %d: %s\n", w.name, k, d == 0 ? "bit-exact" : (std::to_string(db) + " dBFS").c_str());
				}
			}
		}
		if (mode == "check")
			std::printf("worst difference: %s\n", worst <= -400 ? "none (bit-exact)" : (std::to_string(worst) + " dBFS").c_str());
		return 0;
	}
	std::fprintf(stderr, "hr16bench: unknown mode %s\n", mode.c_str());
	return 2;
}
