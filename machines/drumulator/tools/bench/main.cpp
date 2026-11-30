// drumulatorbench: the machine on fixed workloads.
//   drumulatorbench ROMDIR time            CPU % of a core at 44.1 and 48 kHz, worst block, time asleep
//   drumulatorbench ROMDIR golden DIR      writes each workload's render (MIX OUT and the jacks)
//   drumulatorbench ROMDIR check DIR       the largest difference against them, in dB
// Workloads: idle (the CPU running, the analog board asleep), one hit (the snare), kit (a busy
// pattern from MIDI, every channel), sequencer (a recorded segment playing on the unit), everything
// (kit with the nine jacks on), slider (automation while the kit plays).
#include "drumulator/core/machine.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

using namespace drumulator;

namespace {

std::vector<uint8_t> readFile(const std::string &p)
{
	std::ifstream f(p, std::ios::binary);
	return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

std::vector<uint8_t> g_prog, g_sound, g_factory;

struct Workload {
	const char *name;
	double seconds;
	bool jacks;
	std::function<void(Machine &, double t, double dt)> drive; // called each 1 ms block
};

void kit(Machine &m, double t, double dt)
{
	// 16ths at 120 BPM: bass on quarters, snare on 2 and 4, closed hat on 16ths, a tom fill, ride
	const double step = 0.125;
	const int64_t a = int64_t(std::floor(t / step)), b = int64_t(std::floor((t + dt) / step));
	if (b == a && t > 0)
		return;
	const int s = int(b % 16);
	m.playSound(4, 9 + (s % 4 == 0 ? 4 : 0)); // closed hat
	if (s % 4 == 0)
		m.playSound(6, 13);
	if (s == 4 || s == 12)
		m.playSound(7, 12);
	if (s == 14)
		m.playSound(9, 12);
	if (s == 15)
		m.playSound(11, 12);
	if (s == 0)
		m.playSound(5, 9);
	if (s == 10)
		m.playSound(2, 11);
	if (s == 6)
		m.playSound(1, 8);
}

std::vector<Workload> workloads()
{
	return {
		{"idle", 4.0, false, [](Machine &, double, double) {}},
		{"one-hit", 2.0, false, [](Machine &m, double t, double) { if (t == 0) m.playSound(7, 15); }},
		{"kit", 8.0, false, kit},
		{"sequencer", 8.0, false, [](Machine &m, double t, double dt) {
			 // segment mode, record four pads, play it back
			 auto at = [&](double x) { return t <= x && x < t + dt; };
			 if (at(0.0)) m.setKey(kSongSegment, true);
			 if (at(0.1)) m.setKey(kSongSegment, false);
			 if (at(0.4)) m.setKey(kDeleteRecord, true);
			 if (at(0.5)) m.setKey(kRunStop, true);
			 if (at(0.6)) { m.setKey(kRunStop, false); m.setKey(kDeleteRecord, false); }
			 for (int i = 0; i < 4; ++i) {
				 if (at(0.8 + 0.5 * i)) m.setKey(i % 2 ? kPlayB : kPlayA, true);
				 if (at(0.88 + 0.5 * i)) m.setKey(i % 2 ? kPlayB : kPlayA, false);
			 }
			 if (at(3.0)) m.setKey(kRunStop, true);
			 if (at(3.1)) m.setKey(kRunStop, false);
			 if (at(3.5)) m.setKey(kRunStop, true);
			 if (at(3.6)) m.setKey(kRunStop, false);
		 }},
		{"everything", 8.0, true, kit},
		{"slider", 8.0, false, [](Machine &m, double t, double dt) {
			 kit(m, t, dt);
			 m.setSlider(0.5 + 0.5 * std::sin(t * 3));
			 m.setMixVolume(0.6 + 0.3 * std::sin(t * 1.7));
		 }},
	};
}

struct Result {
	std::vector<float> mix;
	std::vector<std::vector<float>> jacks;
	double seconds = 0, worstBlock = 0, asleep = 0;
};

Result runOne(const Workload &w, double rate)
{
	Machine m;
	m.load(g_prog, g_sound);
	if (!g_factory.empty())
		m.loadState(g_factory);
	m.prepare(rate);
	m.setMixVolume(0.75);
	m.setClickVolume(0.5);
	m.setSlider(0.5);
	const int block = int(rate / 1000);
	const int n = int(w.seconds * rate);
	Result r;
	r.mix.assign(size_t(n), 0);
	if (w.jacks)
		r.jacks.assign(kJacks, std::vector<float>(size_t(n), 0));
	const auto t0 = std::chrono::steady_clock::now();
	int asleepBlocks = 0, blocks = 0;
	for (int i = 0; i < n; i += block) {
		const int len = std::min(block, n - i);
		w.drive(m, i / rate, len / rate);
		float *jp[kJacks];
		for (int j = 0; j < kJacks; ++j)
			jp[j] = w.jacks ? r.jacks[size_t(j)].data() + i : nullptr;
		const auto b0 = std::chrono::steady_clock::now();
		m.render(r.mix.data() + i, w.jacks ? jp : nullptr, len);
		const double dtb = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count();
		r.worstBlock = std::max(r.worstBlock, dtb / (len / rate));
		asleepBlocks += m.asleep();
		++blocks;
	}
	r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	r.asleep = double(asleepBlocks) / blocks;
	return r;
}

void writeRaw(const std::string &path, const std::vector<float> &x)
{
	std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(x.data()), std::streamsize(x.size() * 4));
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 3) {
		std::fprintf(stderr, "usage: drumulatorbench ROMDIR time | golden DIR | check DIR\n");
		return 2;
	}
	const std::string dir = argv[1], mode = argv[2];
	g_prog = readFile(dir + "/drumulator_os_v3.00.12k");
	for (const char *f : {"/32401.1e", "/32412.3e", "/32403.4e", "/32404.5e"}) {
		const auto r = readFile(dir + f);
		g_sound.insert(g_sound.end(), r.begin(), r.end());
	}
	if (g_prog.size() != 8192 || g_sound.size() != 65536) {
		std::fprintf(stderr, "ROMs missing in %s\n", dir.c_str());
		return 1;
	}
	g_factory = Machine::factoryState(g_prog, g_sound);
	if (mode == "time") {
		std::printf("%-12s %9s %9s %12s %8s\n", "workload", "44.1k %", "48k %", "worst blk %", "asleep");
		for (const auto &w : workloads()) {
			double pct[2], worst = 0, asleep = 0;
			const double rates[2] = {44100, 48000};
			for (int k = 0; k < 2; ++k) {
				Result best;
				double bestS = 1e9;
				for (int rep = 0; rep < 3; ++rep) {
					auto r = runOne(w, rates[k]);
					if (r.seconds < bestS) {
						bestS = r.seconds;
						best = std::move(r);
					}
				}
				pct[k] = 100.0 * bestS / w.seconds;
				if (k == 1) {
					worst = 100.0 * best.worstBlock;
					asleep = best.asleep;
				}
			}
			std::printf("%-12s %9.2f %9.2f %12.1f %7.0f%%\n", w.name, pct[0], pct[1], worst, 100 * asleep);
		}
		return 0;
	}
	if (argc < 4) {
		std::fprintf(stderr, "golden/check need a DIR\n");
		return 2;
	}
	const std::string out = argv[3];
	double worstDb = -400;
	for (const auto &w : workloads()) {
		const auto r = runOne(w, 48000);
		std::vector<std::pair<std::string, const std::vector<float> *>> parts{{std::string(w.name) + "-mix", &r.mix}};
		for (size_t j = 0; j < r.jacks.size(); ++j)
			parts.push_back({std::string(w.name) + "-jack" + std::to_string(j), &r.jacks[j]});
		for (const auto &[name, data] : parts) {
			const std::string path = out + "/" + name + ".f32";
			if (mode == "golden") {
				std::system(("mkdir -p '" + out + "'").c_str());
				writeRaw(path, *data);
			} else {
				std::ifstream f(path, std::ios::binary);
				std::vector<float> g((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
				std::vector<float> ref(g.size() / 4);
				if (!g.empty())
					std::memcpy(ref.data(), reinterpret_cast<const char *>(g.data()), g.size() / 4 * 4);
				// (read as bytes above; reinterpret)
				std::ifstream f2(path, std::ios::binary | std::ios::ate);
				const auto bytes = size_t(f2.tellg());
				f2.seekg(0);
				ref.assign(bytes / 4, 0);
				f2.read(reinterpret_cast<char *>(ref.data()), std::streamsize(bytes));
				double d = 0;
				for (size_t i = 0; i < std::min(ref.size(), data->size()); ++i)
					d = std::max(d, double(std::fabs(ref[i] - (*data)[i])));
				const double db = d > 0 ? 20 * std::log10(d) : -400;
				worstDb = std::max(worstDb, db);
				std::printf("%-22s %s\n", name.c_str(), d == 0 ? "bit-exact" : (std::to_string(db) + " dB").c_str());
			}
		}
	}
	if (mode == "check")
		std::printf("largest difference: %s\n", worstDb <= -400 ? "none (bit-exact)" : (std::to_string(worstDb) + " dBFS").c_str());
	else
		std::printf("golden renders in %s\n", out.c_str());
	return 0;
}
