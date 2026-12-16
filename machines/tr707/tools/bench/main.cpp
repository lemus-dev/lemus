// tr707bench: the machine on fixed workloads, from a new instance's state (Machine::factoryState).
//   tr707bench [--roms DIR] time          seconds of CPU per second of audio at 44.1 and 48 kHz, the
//                                         worst 1 ms block, time asleep, and Mcyc/s (HD6303X E cycles
//                                         emulated per second of host time)
//   tr707bench [--roms DIR] golden DIR    writes each workload's render (L, R, 48 kHz, float)
//   tr707bench [--roms DIR] check DIR     the largest difference against them, in dBFS
// Workloads: idle (the firmware running, the outputs asleep), hit (a snare a second), kit (a busy
// 16th pattern from MIDI), pattern (the firmware playing factory pattern A1), all (every voice
// every 20 ms, accented), sliders (kit with VOLUME and the BD fader moving).
#include "machine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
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

std::vector<uint8_t> g_program, g_voices, g_crash, g_ride, g_factory;

struct Workload {
	const char *name;
	double seconds;
	std::function<void(Machine &, double t, double dt)> drive; // each 1 ms block
};

void note(Machine &m, int n, int v)
{
	m.midiIn(0x99);
	m.midiIn(uint8_t(n));
	m.midiIn(uint8_t(v));
	m.wake();
}

bool crossed(double t, double dt, double period, double phase = 0)
{
	return t >= phase && std::floor((t - phase) / period) != std::floor((t - phase - dt) / period);
}

void kit(Machine &m, double t, double dt)
{
	const double sixteenth = 0.125;
	if (crossed(t, dt, sixteenth, 1.5)) {
		const int step = int(std::floor((t - 1.5) / sixteenth + 1e-9)) % 16;
		note(m, 42, step % 2 ? 70 : 110);
		if (step % 4 == 0)
			note(m, 35, 127);
		if (step % 8 == 4)
			note(m, 38, 120);
		if (step == 14)
			note(m, 46, 100);
		if (step == 15)
			note(m, 49, 127);
		if (step == 11 || step == 13)
			note(m, step == 11 ? 45 : 48, 100);
		if (step == 7)
			note(m, 51, 90);
	}
}

std::vector<Workload> workloads()
{
	return {
		{"idle", 10.0, [](Machine &, double, double) {}},
		{"hit", 10.0, [](Machine &m, double t, double dt) {
			 if (crossed(t, dt, 1.0, 1.5))
				 note(m, 38, 127);
		 }},
		{"kit", 10.0, kit},
		{"pattern", 10.0, [](Machine &m, double t, double dt) {
			 if (crossed(t, dt, 100.0, 1.5))
				 m.board().setKey(kStart, true);
			 if (crossed(t, dt, 100.0, 1.6))
				 m.board().setKey(kStart, false);
			 m.wake();
		 }},
		{"all", 6.0, [](Machine &m, double t, double dt) {
			 static const int notes[15] = {35, 36, 37, 38, 39, 40, 41, 42, 45, 46, 48, 49, 51, 54, 56};
			 if (crossed(t, dt, 0.02, 1.5))
				 note(m, notes[int(std::floor((t - 1.5) / 0.02)) % 15], 127);
		 }},
		{"sliders", 10.0, [](Machine &m, double t, double dt) {
			 kit(m, t, dt);
			 m.voices().setVolume(0.5 + 0.5 * std::sin(t * 3.0));
			 m.voices().setLevel(kChBass, 0.5 + 0.5 * std::sin(t * 5.0));
		 }},
	};
}

struct Result {
	std::vector<float> l, r;
	double seconds = 0, worstBlock = 0, asleep = 0;
	uint64_t cycles = 0;
};

Result run(const Workload &w, double rate)
{
	Machine m(g_program, g_voices, g_crash, g_ride);
	m.loadState(g_factory);
	m.prepare(rate);
	Result r;
	const int block = int(rate / 1000);
	std::vector<float> l(static_cast<size_t>(block)), rr(static_cast<size_t>(block));
	const int blocks = int(w.seconds * 1000);
	const uint64_t c0 = m.board().cycle();
	const auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < blocks; ++i) {
		const double t = (i + 1) / 1000.0;
		w.drive(m, t, 0.001);
		float *o[kOutputs]{};
		o[0] = l.data();
		o[1] = rr.data();
		const auto b0 = std::chrono::steady_clock::now();
		m.render(o, block);
		const double dtb = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count();
		r.worstBlock = std::max(r.worstBlock, dtb / 0.001);
		r.asleep += m.asleep() ? 0.001 : 0;
		r.l.insert(r.l.end(), l.begin(), l.end());
		r.r.insert(r.r.end(), rr.begin(), rr.end());
	}
	r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	r.cycles = m.board().cycle() - c0;
	return r;
}

void writeRaw(const std::string &path, const std::vector<float> &v)
{
	std::ofstream f(path, std::ios::binary);
	f.write(reinterpret_cast<const char *>(v.data()), std::streamsize(v.size() * sizeof(float)));
}

std::vector<float> readRaw(const std::string &path)
{
	const auto b = load(path);
	std::vector<float> v(b.size() / sizeof(float));
	std::memcpy(v.data(), b.data(), v.size() * sizeof(float));
	return v;
}

} // namespace

int main(int argc, char **argv)
{
	std::string roms = std::string(LEMUS_TR707_PRIVATE_ROMS) + "/tr707";
	int a = 1;
	if (argc > 2 && std::strcmp(argv[1], "--roms") == 0) {
		roms = argv[2];
		a = 3;
	}
	if (argc <= a) {
		std::fprintf(stderr, "usage: tr707bench [--roms DIR] time | golden DIR | check DIR\n");
		return 2;
	}
	const std::string mode = argv[a];
	g_program = load(roms + "/os_rom_firmware.ic13");
	g_voices = load(roms + "/hn61256p_c71_15179694.ic34");
	const auto v2 = load(roms + "/hn61256p_c72_15179695.ic35");
	g_voices.insert(g_voices.end(), v2.begin(), v2.end());
	g_crash = load(roms + "/hn61256p_c73_15179696.ic19");
	g_ride = load(roms + "/hn61256p_c74_15179697.ic22");
	if (g_program.size() != kProgramSize || g_voices.size() != kVoiceRomSize || g_crash.size() != kCymbalRomSize || g_ride.size() != kCymbalRomSize) {
		std::fprintf(stderr, "tr707bench: ROMs missing in %s\n", roms.c_str());
		return 2;
	}
	g_factory = Machine::factoryState(g_program, g_voices, g_crash, g_ride);
	if (mode == "time") {
		std::printf("%-8s %9s %9s %9s %8s %8s\n", "workload", "44.1 s/s", "48 s/s", "worst", "asleep", "Mcyc/s");
		for (const auto &w : workloads()) {
			const auto r44 = run(w, 44100), r48 = run(w, 48000);
			std::printf("%-8s %9.4f %9.4f %9.3f %7.0f%% %8.0f\n", w.name, r44.seconds / w.seconds, r48.seconds / w.seconds, r48.worstBlock,
			            100 * r48.asleep / w.seconds, double(r48.cycles) / r48.seconds / 1e6);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > a + 1) {
		const std::string dir = argv[a + 1];
		double worst = -400;
		for (const auto &w : workloads()) {
			const auto r = run(w, 48000);
			const std::vector<float> *outs[2] = {&r.l, &r.r};
			for (int k = 0; k < 2; ++k) {
				const std::string path = dir + "/tr707-" + w.name + "-" + std::to_string(k) + ".f32";
				if (mode == "golden") {
					writeRaw(path, *outs[k]);
					continue;
				}
				const auto g = readRaw(path);
				const auto &o = *outs[k];
				double d = g.size() == o.size() ? 0 : 1;
				for (size_t i = 0; i < g.size() && i < o.size(); ++i)
					d = std::max(d, double(std::fabs(g[i] - o[i])));
				const double db = d > 0 ? 20 * std::log10(d) : -400;
				worst = std::max(worst, db);
				std::printf("%-8s out %d: %s\n", w.name, k, d == 0 ? "bit-exact" : (std::to_string(db) + " dBFS").c_str());
			}
		}
		if (mode == "check")
			std::printf("worst difference: %s\n", worst <= -400 ? "none (bit-exact)" : (std::to_string(worst) + " dBFS").c_str());
		return 0;
	}
	std::fprintf(stderr, "tr707bench: unknown mode %s\n", mode.c_str());
	return 2;
}
