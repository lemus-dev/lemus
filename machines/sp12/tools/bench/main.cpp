// sp12bench: the workloads every round measures, their cost and golden renders.
//
//   sp12bench time [N]          cost per workload at 44.1 and 48 kHz: share of one core, the worst
//                               512-sample block against its own duration, time asleep; best of N
//   sp12bench golden DIR [CASE] render every workload (or CASE) into DIR: the mix and the eight
//                               channel outputs, float 32 WAV, 48 kHz
//   sp12bench check DIR [CASE]  render again and compare: the largest difference per workload in dB
//                               re full scale ("exact" when bit-identical)
//   sp12bench list
//   sp12bench mins              instructions per second of audio for each workload's render loop
//                               alone (the process's counter around it: no boot, no prepare)
//   sp12bench run NAME          one workload only (none: the boot alone), for /usr/bin/time -l's
//                               instruction count (tools/bench/mins.sh)
//
// Each workload is the unit as the plugin runs it (core/unit.h): a new unit (memory cleared by the
// firmware), the pots at the plugin's defaults, then pads hit on a deterministic pattern.
#include "sp12/tools/romdir.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#ifdef __APPLE__
#include <libproc.h>
#include <unistd.h>
#endif
#include <functional>
#include <string>
#include <vector>

namespace {

constexpr int kBlock = 512;

struct Hit {
	double t;
	int pad;
	double force;
};

struct Case {
	std::string name;
	double seconds;
	std::vector<Hit> hits;
	bool channels; // the eight channel outputs on (each leaves the mix, as a plugged jack)
};

std::vector<Hit> pattern(double seconds, double step, const std::vector<int> &pads, double force)
{
	std::vector<Hit> h;
	int k = 0;
	for (double t = 0.25; t < seconds - 0.5; t += step, ++k)
		h.push_back({t, pads[size_t(k) % pads.size()], force});
	return h;
}

std::vector<Case> cases()
{
	std::vector<Case> c;
	c.push_back({"idle", 10, {}, false});
	c.push_back({"one", 10, pattern(10, 0.5, {0}, 1.0), false});
	// sixteenths at 120 BPM over all eight pads, softer and harder
	std::vector<Hit> busy = pattern(10, 0.125, {0, 1, 2, 3, 4, 5, 6, 7}, 1.0);
	for (size_t i = 0; i < busy.size(); ++i)
		busy[i].force = 0.4 + 0.6 * double((i * 7) % 5) / 4.0;
	c.push_back({"busy", 10, busy, false});
	c.push_back({"channels", 10, busy, true});
	// two pads at once, every 32nd: the eight voices kept full
	std::vector<Hit> dense;
	int k = 0;
	for (double t = 0.25; t < 9.5; t += 0.0625, ++k) {
		dense.push_back({t, k % 8, 1.0});
		dense.push_back({t + 0.002, (k + 3) % 8, 0.8});
	}
	c.push_back({"dense", 10, dense, false});
	return c;
}

// The process's instructions retired so far (0 where the system doesn't count them).
uint64_t instructionsRetired()
{
#ifdef __APPLE__
	rusage_info_v4 ri{};
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&ri)) == 0)
		return ri.ri_instructions;
#endif
	return 0;
}

struct Render {
	std::vector<float> mix;
	std::vector<std::vector<float>> ch;
	double seconds = 0, worst = 0, asleep = 0;
	uint64_t instructions = 0; // retired by the render loop (macOS)
};

Render render(const sp12::Unit &booted, const Case &c, double rate, bool keep)
{
	sp12::Unit u = booted;
	u.prepare(rate);
	u.analog().mixPot = 0.85; // the plugin's default
	const auto total = size_t(c.seconds * rate);
	Render r;
	if (keep) {
		r.mix.resize(total);
		r.ch.assign(8, std::vector<float>(c.channels ? total : 0));
	}
	std::vector<float> mix(kBlock), ch(size_t(8 * kBlock));
	float *chp[8];
	for (int j = 0; j < 8; ++j) {
		chp[j] = ch.data() + j * kBlock;
		u.analog().plugged[size_t(j)] = c.channels;
	}
	struct Ev {
		double t;
		int pad;
		bool down;
		double force;
	};
	std::vector<Ev> ev;
	for (const auto &h : c.hits) {
		ev.push_back({h.t, h.pad, true, h.force});
		ev.push_back({h.t + 0.06, h.pad, false, 0});
	}
	std::stable_sort(ev.begin(), ev.end(), [](const Ev &a, const Ev &b) { return a.t < b.t; });
	size_t next = 0, asleepBlocks = 0, blocks = 0;
	const uint64_t i0 = instructionsRetired();
	const auto t0 = std::chrono::steady_clock::now();
	for (size_t at = 0; at < total; at += kBlock) {
		const int n = int(std::min<size_t>(kBlock, total - at));
		const double t = double(at) / rate;
		while (next < ev.size() && ev[next].t <= t) {
			const auto &e = ev[next++];
			u.pad(e.pad, e.down, e.force);
		}
		const auto b0 = std::chrono::steady_clock::now();
		u.process(nullptr, mix.data(), c.channels ? chp : nullptr, nullptr, n);
		const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count();
		r.worst = std::max(r.worst, dt / (double(n) / rate));
		if (u.asleep())
			++asleepBlocks;
		++blocks;
		if (keep) {
			std::copy(mix.begin(), mix.begin() + n, r.mix.begin() + std::ptrdiff_t(at));
			if (c.channels)
				for (int j = 0; j < 8; ++j)
					std::copy(chp[j], chp[j] + n, r.ch[size_t(j)].begin() + std::ptrdiff_t(at));
		}
	}
	r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	r.instructions = instructionsRetired() - i0;
	r.asleep = double(asleepBlocks) / double(std::max<size_t>(1, blocks));
	return r;
}

bool writeWav(const std::string &path, const std::vector<std::vector<float>> &chans, int rate)
{
	FILE *f = std::fopen(path.c_str(), "wb");
	if (!f)
		return false;
	const size_t frames = chans.empty() ? 0 : chans[0].size();
	const uint16_t nch = uint16_t(chans.size());
	const uint32_t data = uint32_t(frames * nch * 4);
	auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
	auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
	std::fwrite("RIFF", 1, 4, f);
	u32(36 + data);
	std::fwrite("WAVEfmt ", 1, 8, f);
	u32(16);
	u16(3);
	u16(nch);
	u32(uint32_t(rate));
	u32(uint32_t(rate) * nch * 4);
	u16(uint16_t(nch * 4));
	u16(32);
	std::fwrite("data", 1, 4, f);
	u32(data);
	for (size_t i = 0; i < frames; ++i)
		for (const auto &c : chans)
			std::fwrite(&c[i], 4, 1, f);
	return std::fclose(f) == 0;
}

std::vector<std::vector<float>> readWav(const std::string &path)
{
	FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return {};
	char hdr[44];
	if (std::fread(hdr, 1, 44, f) != 44) {
		std::fclose(f);
		return {};
	}
	uint16_t nch;
	uint32_t data;
	std::memcpy(&nch, hdr + 22, 2);
	std::memcpy(&data, hdr + 40, 4);
	const size_t frames = data / 4 / std::max<uint16_t>(1, nch);
	std::vector<std::vector<float>> out(nch, std::vector<float>(frames));
	for (size_t i = 0; i < frames; ++i)
		for (auto &c : out)
			if (std::fread(&c[i], 4, 1, f) != 1)
				break;
	std::fclose(f);
	return out;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: sp12bench time [N] | golden DIR [CASE] | check DIR [CASE] | list | run NAME\n");
		return 2;
	}
	const std::string mode = argv[1];
	const auto all = cases();
	if (mode == "list") {
		for (const auto &c : all)
			std::printf("%s\n", c.name.c_str());
		return 0;
	}
	const auto roms = sp12::tools::loadRoms(SP12_ROM_DIR);
	if (!sp12::tools::complete(roms)) {
		std::fprintf(stderr, "the SP-12 ROMs are not all in %s\n", SP12_ROM_DIR);
		return 1;
	}
	sp12::Unit booted(roms);
	booted.clearAllMemory();
	if (mode == "mins") {
		for (const auto &c : all) {
			const auto r = render(booted, c, 48000, false);
			std::printf("%-10s %6.1f M instructions a second of audio\n", c.name.c_str(), double(r.instructions) / c.seconds / 1e6);
		}
		return 0;
	}
	if (mode == "run") {
		const std::string name = argc > 2 ? argv[2] : "none";
		for (const auto &c : all)
			if (c.name == name) {
				render(booted, c, 48000, false);
				std::printf("%s %.3f\n", c.name.c_str(), c.seconds);
			}
		if (name == "none")
			std::printf("none 0\n");
		return 0;
	}
	if (mode == "time") {
		const int runs = argc > 2 ? std::max(1, std::atoi(argv[2])) : 3;
		std::printf("%-10s %8s %8s %8s %8s %7s\n", "workload", "44.1 %", "48 %", "worst44", "worst48", "asleep");
		for (const auto &c : all) {
			double best[2] = {1e9, 1e9}, worst[2] = {0, 0}, asleep = 0;
			for (int r = 0; r < runs; ++r)
				for (int k = 0; k < 2; ++k) {
					const auto res = render(booted, c, k ? 48000 : 44100, false);
					best[k] = std::min(best[k], res.seconds / c.seconds);
					worst[k] = std::max(worst[k], res.worst);
					asleep = res.asleep;
				}
			std::printf("%-10s %7.2f%% %7.2f%% %7.1f%% %7.1f%% %6.0f%%\n", c.name.c_str(), 100 * best[0], 100 * best[1], 100 * worst[0],
			            100 * worst[1], 100 * asleep);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 2) {
		const std::string dir = argv[2];
		int bad = 0;
		if (mode == "golden")
			std::filesystem::create_directories(dir);
		for (const auto &c : all) {
			if (argc > 3 && c.name != std::string(argv[3]))
				continue;
			const auto r = render(booted, c, 48000, true);
			std::vector<std::vector<float>> chans{r.mix};
			if (c.channels)
				for (const auto &x : r.ch)
					chans.push_back(x);
			const std::string path = dir + "/" + c.name + ".wav";
			if (mode == "golden") {
				const bool ok = writeWav(path, chans, 48000);
				std::printf("%-10s %s\n", c.name.c_str(), ok ? "written" : "NOT WRITTEN");
				bad += ok ? 0 : 1;
				continue;
			}
			const auto ref = readWav(path);
			if (ref.size() != chans.size() || ref[0].size() != chans[0].size()) {
				std::printf("%-10s no matching golden render\n", c.name.c_str());
				++bad;
				continue;
			}
			double maxd = 0;
			for (size_t k = 0; k < chans.size(); ++k)
				for (size_t i = 0; i < chans[k].size(); ++i)
					maxd = std::max(maxd, double(std::fabs(chans[k][i] - ref[k][i])));
			if (maxd == 0)
				std::printf("%-10s exact\n", c.name.c_str());
			else {
				std::printf("%-10s max difference %.1f dBFS\n", c.name.c_str(), 20 * std::log10(maxd));
				++bad;
			}
		}
		return bad ? 1 : 0;
	}
	std::fprintf(stderr, "unknown mode %s\n", mode.c_str());
	return 2;
}
