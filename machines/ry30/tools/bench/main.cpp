// ry30bench: the machine on fixed workloads, from a new instance's state (Machine::factoryState).
//   ry30bench time         CPU % of a core at 44.1 and 48 kHz, worst block, time asleep, and Mcyc/s
//                          (the HD6303Y's E cycles a second of host time, millions)
//   ry30bench golden DIR   writes each workload's render (the four outputs, 48 kHz)
//   ry30bench check DIR    the largest difference against them, in dB
// Workloads: idle (the CPU running, the outputs asleep), hit (a snare a second), kit (a busy 16th
// pattern from MIDI), demo (the firmware's demo song 1: SONG, 2 0, START), all (a note every 10 ms
// over the kit, both INDIV OUTs on: every channel sounding), sliders (VOLUME, DATA and the wheel
// moving while the kit plays).
#include "ry30/core/machine.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

using namespace ry30;

namespace {

std::vector<uint8_t> g_rom, g_wave, g_factory;

std::vector<uint8_t> load(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

struct Workload {
	const char *name;
	double seconds;
	bool indiv;
	std::function<void(Machine &, double t, double dt)> drive; // each 1 ms block
};

void note(Machine &m, int n, int v)
{
	m.board().midiIn(0x90);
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
			note(m, 36, 127); // kick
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

// A key on the panel for 80 ms at `at` seconds.
void key(Machine &m, double t, double dt, double at, int k)
{
	if (crossed(t, dt, 1000.0, at))
		m.board().setKey(k, true);
	if (crossed(t, dt, 1000.0, at + 0.08))
		m.board().setKey(k, false);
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
			 key(m, t, dt, 0.1, kSong);
			 key(m, t, dt, 0.5, kNum2);
			 key(m, t, dt, 0.7, kNum0);
			 key(m, t, dt, 1.0, kStart);
		 }},
		{"all", 6.0, true, [](Machine &m, double t, double dt) {
			 static const int notes[15] = {36, 38, 42, 46, 49, 51, 45, 47, 48, 50, 37, 39, 40, 41, 43};
			 if (crossed(t, dt, 0.01))
				 note(m, notes[int(std::floor(t / 0.01)) % 15], 127);
		 }},
		{"sliders", 10.0, false, [](Machine &m, double t, double dt) {
			 kit(m, t, dt);
			 m.setVolume(0.5 + 0.5 * std::sin(t * 3.0));
			 m.board().setData(0.5 + 0.5 * std::sin(t * 2.0));
			 m.board().setWheel(0.5 + 0.5 * std::sin(t * 5.0));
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
	Machine m(g_rom, g_wave);
	m.loadState(g_factory);
	m.prepare(rate);
	m.setVolume(0.8);
	Result r;
	const int block = int(rate / 1000);
	std::vector<float> buf[4];
	for (auto &b : buf)
		b.resize(size_t(block));
	const int blocks = int(w.seconds * 1000);
	const uint64_t c0 = m.board().cycles();
	const auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < blocks; ++i) {
		const double t = (i + 1) / 1000.0;
		w.drive(m, t, 0.001);
		float *o[4] = {buf[0].data(), buf[1].data(), w.indiv ? buf[2].data() : nullptr, w.indiv ? buf[3].data() : nullptr};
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
	r.cycles = m.board().cycles() - c0;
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
	if (argc < 2) {
		std::fprintf(stderr, "usage: ry30bench time | golden DIR | check DIR\n");
		return 2;
	}
	const std::string mode = argv[1];
	const char *env = std::getenv("RY30_ROMS");
	const std::string dir = std::string(env != nullptr ? env : LEMUS_RY30_PRIVATE_ROMS) + "/ry30";
	g_rom = load(dir + "/yamaha_ry30_prog.bin");
	g_wave = load(dir + "/yamaha_ry30_wave_XJ293A00.bin");
	const auto w2 = load(dir + "/yamaha_ry30_wave_XJ294B00.bin");
	if (g_rom.size() != kProgramSize || g_wave.size() != 0x100000 || w2.size() != 0x100000) {
		std::fprintf(stderr, "ry30bench: no ROMs in %s\n", dir.c_str());
		return 2;
	}
	g_wave.insert(g_wave.end(), w2.begin(), w2.end());
	g_factory = Machine::factoryState(g_rom, g_wave);
	if (mode == "time") {
		std::printf("%-8s %8s %8s %9s %8s %8s\n", "workload", "44.1 %", "48 %", "worst %", "asleep", "Mcyc/s");
		for (const auto &w : workloads()) {
			const auto r44 = run(w, 44100), r48 = run(w, 48000);
			std::printf("%-8s %8.2f %8.2f %9.1f %7.0f%% %8.0f\n", w.name, 100 * r44.seconds / w.seconds, 100 * r48.seconds / w.seconds, 100 * r48.worstBlock,
			            100 * r48.asleep / w.seconds, double(r48.cycles) / r48.seconds / 1e6);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 2) {
		const std::string out = argv[2];
		double worst = -400;
		for (const auto &w : workloads()) {
			const auto r = run(w, 48000);
			for (int k = 0; k < 4; ++k) {
				if (r.out[k].empty())
					continue;
				const std::string path = out + "/ry30-" + w.name + "-" + std::to_string(k) + ".f32";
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
	std::fprintf(stderr, "ry30bench: unknown mode %s\n", mode.c_str());
	return 2;
}
