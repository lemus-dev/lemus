// proonebench: the workloads every round measures, their cost and golden renders.
//
//   proonebench time [N]          cost per workload: share of one core at its rate, the worst
//                                 64-sample block against its own duration, time asleep; best of N
//   proonebench golden DIR [CASE] render every workload (or CASE) into DIR (mono float 32 WAV)
//   proonebench check DIR [CASE]  render again and compare: the largest difference per workload in
//                                 dB re full scale ("exact" when bit-identical)
//   proonebench list
//   proonebench run NAME          one workload only, for /usr/bin/time -l's instruction count
//
// Each workload is the machine as the plugin runs it (core/machine.h): powered on, its controls,
// keys pressed and let go on a script, in 64-sample blocks.
#include "proone/core/machine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

namespace {

using namespace proone;
constexpr int kBlock = 64;

struct Key {
	int key;
	double on, off;
};
struct Case {
	const char *name;
	double rate, seconds;
	std::function<void(Controls &)> set;
	std::vector<Key> keys;
};

std::vector<Key> melody(double from, double step, int n, const std::vector<int> &notes, double len = 0.8)
{
	std::vector<Key> k;
	for (int i = 0; i < n; ++i)
		k.push_back({notes[size_t(i) % notes.size()], from + i * step, from + i * step + step * len});
	return k;
}

std::vector<Case> cases()
{
	const std::vector<int> riff = {12, 12, 24, 19, 15, 12, 22, 17};
	return {
		{"idle-48k", 48000, 4, [](Controls &) {}, {}},
		{"note-48k", 48000, 3, [](Controls &) {}, {{12, 0.1, 2.0}}},
		{"bass-48k", 48000, 4,
		 [](Controls &c) {
			 c.oscAPulse = true;
			 c.resonance = 6;
			 c.filtEnvAmt = 6;
			 c.filtD = 3;
		 },
		 melody(0.05, 0.25, 15, riff)},
		{"sync-sweep-48k", 48000, 4,
		 [](Controls &c) {
			 c.oscASync = true;
			 c.mixB = 0;
			 c.modFiltEnvAmt = 7;
			 c.routeFiltEnv = Route::Direct;
			 c.destOscAFreq = Dest::Direct;
			 c.filtA = 6;
			 c.filtD = 7;
			 c.cutoff = 8;
		 },
		 melody(0.1, 1.0, 3, {7, 12, 0})},
		{"everything-44k", 44100, 5,
		 [](Controls &c) {
			 c.oscAPulse = true;
			 c.oscBSaw = c.oscBTri = c.oscBPulse = true;
			 c.mixB = 7;
			 c.mixNoise = 4;
			 c.resonance = 9;
			 c.glide = 4;
			 c.lfoSquare = true;
			 c.modLfoAmt = 5;
			 c.destOscBPw = Dest::Direct;
			 c.routeLfo = Route::Direct;
			 c.modOscBAmt = 3;
			 c.destFilter = Dest::Direct;
			 c.arp = Arp::UpDown;
			 c.lfoFreq = 7;
		 },
		 {{12, 0.1, 4.5}, {16, 0.1, 4.5}, {19, 0.1, 4.5}, {24, 0.1, 4.5}}},
		{"drone-res-48k", 48000, 3,
		 [](Controls &c) {
			 c.drone = true;
			 c.mixA = 0;
			 c.resonance = 10;
			 c.cutoff = 5;
		 },
		 {}},
	};
}

struct Result {
	std::vector<float> out;
	double seconds = 0, took = 0, worstBlock = 0, asleep = 0;
};

Result run(const Case &c)
{
	Machine m;
	Controls ctl;
	c.set(ctl);
	m.setControls(ctl);
	m.prepare(c.rate);
	m.powerOn();
	Result r;
	const int total = int(c.seconds * c.rate);
	r.out.assign(size_t(total), 0.0f);
	r.seconds = c.seconds;
	int asleep = 0;
	const auto t0 = std::chrono::steady_clock::now();
	for (int pos = 0; pos < total; pos += kBlock) {
		const int n = std::min(kBlock, total - pos);
		const double t = pos / c.rate, t1 = (pos + n) / c.rate;
		for (const auto &k : c.keys) {
			if (k.on >= t && k.on < t1)
				m.setKey(k.key, true);
			if (k.off >= t && k.off < t1)
				m.setKey(k.key, false);
		}
		const auto b0 = std::chrono::steady_clock::now();
		m.render(r.out.data() + pos, n, nullptr);
		const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count();
		r.worstBlock = std::max(r.worstBlock, took / (n / c.rate));
		if (m.asleep())
			asleep += n;
	}
	r.took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	r.asleep = double(asleep) / total;
	return r;
}

void writeWav(const std::string &path, const std::vector<float> &x, int rate)
{
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t bytes = uint32_t(x.size() * 4);
	f.write("RIFF", 4);
	u32(36 + bytes);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3);
	u16(1);
	u32(uint32_t(rate));
	u32(uint32_t(rate * 4));
	u16(4);
	u16(32);
	f.write("data", 4);
	u32(bytes);
	f.write(reinterpret_cast<const char *>(x.data()), std::streamsize(bytes));
}

std::vector<float> readWav(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (d.size() < 44)
		return {};
	std::vector<float> x((d.size() - 44) / 4);
	std::memcpy(x.data(), d.data() + 44, x.size() * 4);
	return x;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "proonebench time [N] | golden DIR [CASE] | check DIR [CASE] | list | run NAME\n");
		return 1;
	}
	const std::string mode = argv[1];
	const auto all = cases();
	if (mode == "list") {
		for (const auto &c : all)
			std::printf("%s\n", c.name);
		return 0;
	}
	if (mode == "run" && argc > 2) {
		for (const auto &c : all)
			if (c.name == std::string(argv[2]))
				run(c);
		return 0;
	}
	if (mode == "time") {
		const int n = argc > 2 ? std::atoi(argv[2]) : 3;
		std::printf("%-18s %8s %10s %8s\n", "workload", "core %", "worst blk", "asleep");
		for (const auto &c : all) {
			Result best;
			for (int i = 0; i < n; ++i) {
				auto r = run(c);
				if (i == 0 || r.took < best.took)
					best = std::move(r);
			}
			std::printf("%-18s %7.2f%% %9.1f%% %7.0f%%\n", c.name, 100 * best.took / best.seconds, 100 * best.worstBlock, 100 * best.asleep);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 2) {
		const std::string dir = argv[2];
		const std::string only = argc > 3 ? argv[3] : "";
		int bad = 0;
		for (const auto &c : all) {
			if (!only.empty() && only != c.name)
				continue;
			const auto r = run(c);
			const std::string path = dir + "/" + c.name + ".wav";
			if (mode == "golden") {
				writeWav(path, r.out, int(c.rate));
				std::printf("%s\n", path.c_str());
				continue;
			}
			const auto ref = readWav(path);
			if (ref.size() != r.out.size()) {
				std::printf("%-18s missing or different length\n", c.name);
				++bad;
				continue;
			}
			double worst = 0;
			for (size_t i = 0; i < ref.size(); ++i)
				worst = std::max(worst, double(std::fabs(ref[i] - r.out[i])));
			if (worst == 0)
				std::printf("%-18s exact\n", c.name);
			else
				std::printf("%-18s %7.1f dB\n", c.name, 20 * std::log10(worst));
		}
		return bad;
	}
	std::fprintf(stderr, "unknown mode\n");
	return 1;
}
