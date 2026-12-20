// r100bench: the machine on fixed workloads, from a new instance's state (Machine::factoryState).
//   r100bench time         CPU % of a core at 44.1 and 48 kHz, worst block, time asleep, and the
//                          M50734's bus cycles a second of host time (millions)
//   r100bench golden DIR   writes each workload's render (the stereo pair, and OUTPUTS 1-8 where on; 48 kHz)
//   r100bench check DIR    the largest difference against them, in dB
// Workloads: idle (the CPU running, the outputs asleep), hit (SD1 a second), kit (a busy 16th
// pattern from MIDI), all8 (every voice kept sounding), outs (the kit with OUTPUTS 1-8 on), knobs
// (STEREO VOLUME moving while the kit plays).
#include "r100/core/machine.h"
#include "r100/tools/romdir.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

using namespace r100;

namespace {

std::vector<uint8_t> g_rom, g_sound, g_factory;

struct Workload {
	const char *name;
	double seconds;
	bool outs;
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
		// the factory note map (the owner's manual, 13.6 and 13.8)
		note(m, 44, step % 2 ? 70 : 110); // HH CLOSE
		if (step % 4 == 0)
			note(m, 38, 127); // BD1
		if (step % 8 == 4)
			note(m, 40, 120); // SD1
		if (step == 14)
			note(m, 46, 100); // HH OPEN
		if (step == 15)
			note(m, 49, 127); // CRASH 1
		if (step == 11 || step == 13)
			note(m, step == 11 ? 45 : 48, 100); // TOM HI, TOM MID
	}
}

std::vector<Workload> workloads()
{
	return {
		{"idle", 10.0, false, [](Machine &, double, double) {}},
		{"hit", 10.0, false, [](Machine &m, double t, double dt) {
			 if (crossed(t, dt, 1.0, 0.1))
				 note(m, 40, 127);
		 }},
		{"kit", 10.0, false, kit},
		{"all8", 6.0, true, [](Machine &m, double t, double dt) {
			 static const int notes[8] = {38, 40, 45, 48, 52, 44, 54, 49};
			 if (crossed(t, dt, 0.02))
				 note(m, notes[int(std::floor(t / 0.02)) % 8], 127);
		 }},
		{"outs", 10.0, true, kit},
		{"knobs", 10.0, false, [](Machine &m, double t, double dt) {
			 kit(m, t, dt);
			 m.setVolume(0.5 + 0.5 * std::sin(t * 3.0));
		 }},
	};
}

struct Result {
	std::vector<float> out[Machine::kOutputs];
	double seconds = 0, worstBlock = 0, asleep = 0;
	int worstAt = 0;
	uint64_t cycles = 0;
};

Result run(const Workload &w, double rate)
{
	Machine m(g_rom, g_sound);
	m.prepare(rate);
	m.loadState(g_factory);
	Result r;
	const int block = int(rate / 1000);
	std::vector<float> buf[Machine::kOutputs];
	for (auto &b : buf)
		b.resize(size_t(block));
	const int blocks = int(w.seconds * 1000);
	const uint64_t c0 = m.board().cpu().cycles();
	const auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < blocks; ++i) {
		const double t = (i + 1) / 1000.0;
		w.drive(m, t, 0.001);
		float *o[Machine::kOutputs];
		for (int k = 0; k < Machine::kOutputs; ++k)
			o[k] = k < 2 || w.outs ? buf[k].data() : nullptr;
		const auto b0 = std::chrono::steady_clock::now();
		m.render(o, block);
		const double dtb = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count();
		if (dtb / 0.001 > r.worstBlock) {
			r.worstBlock = dtb / 0.001;
			r.worstAt = i;
		}
		r.asleep += m.asleep() ? 0.001 : 0;
		for (int k = 0; k < Machine::kOutputs; ++k)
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
	if (argc < 2) {
		std::fprintf(stderr, "usage: r100bench time | golden DIR | check DIR\n");
		return 2;
	}
	const std::string mode = argv[1];
	const auto roms = tools::loadRoms(tools::defaultRomDir());
	if (!roms.complete()) {
		std::fprintf(stderr, "r100bench: no ROMs\n");
		return 2;
	}
	g_rom = roms.program;
	g_sound = roms.sound;
	g_factory = Machine::factoryState(g_rom, g_sound);
	if (mode == "time") {
		std::printf("%-8s %8s %8s %9s %7s %8s %8s\n", "workload", "44.1 %", "48 %", "worst %", "at ms", "asleep", "Mcyc/s");
		for (const auto &w : workloads()) {
			const auto r44 = run(w, 44100), r48 = run(w, 48000);
			std::printf("%-8s %8.2f %8.2f %9.1f %7d %7.0f%% %8.0f\n", w.name, 100 * r44.seconds / w.seconds, 100 * r48.seconds / w.seconds, 100 * r48.worstBlock,
			            r48.worstAt, 100 * r48.asleep / w.seconds, double(r48.cycles) / r48.seconds / 1e6);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 2) {
		const std::string dir = argv[2];
		if (mode == "golden")
			std::filesystem::create_directories(dir);
		double worst = -400;
		int missing = 0;
		for (const auto &w : workloads()) {
			const auto r = run(w, 48000);
			for (int k = 0; k < Machine::kOutputs; ++k) {
				if (r.out[k].empty())
					continue;
				const std::string path = dir + "/r100-" + w.name + "-" + std::to_string(k) + ".f32";
				if (mode == "golden")
					writeRaw(path, r.out[k]);
				else {
					const auto g = readRaw(path);
					if (g.empty()) {
						std::printf("%-8s out %d: no golden render (%s)\n", w.name, k, path.c_str());
						++missing;
						continue;
					}
					double d = g.size() == r.out[k].size() ? 0 : 1;
					for (size_t i = 0; i < g.size() && i < r.out[k].size(); ++i)
						d = std::max(d, double(std::fabs(g[i] - r.out[k][i])));
					const double db = d > 0 ? 20 * std::log10(d) : -400;
					worst = std::max(worst, db);
					std::printf("%-8s out %d: %s\n", w.name, k, d == 0 ? "bit-exact" : (std::to_string(db) + " dBFS").c_str());
				}
			}
		}
		if (mode == "check") {
			std::printf("worst difference: %s\n", worst <= -400 ? "none (bit-exact)" : (std::to_string(worst) + " dBFS").c_str());
			if (missing)
				std::printf("%d golden renders missing\n", missing);
			return missing ? 1 : 0;
		}
		std::printf("golden renders in %s\n", dir.c_str());
		return 0;
	}
	std::fprintf(stderr, "r100bench: unknown mode %s\n", mode.c_str());
	return 2;
}
