// korgm1bench: the workloads every round measures, their cost and golden renders.
//
//   korgm1bench ROMDIR time [N]          cost per workload: share of one core at its rate, the worst
//                                        512-sample block against its own duration, time asleep;
//                                        best of N runs (default 3)
//   korgm1bench ROMDIR golden DIR [CASE] render every workload (or CASE) into DIR (stereo float WAV)
//   korgm1bench ROMDIR check DIR [CASE]  render again and compare: the largest difference per
//                                        workload in dB re full scale ("exact" when bit-identical)
//   korgm1bench ROMDIR list
//   korgm1bench ROMDIR run NAME          one workload, for /usr/bin/time -l's instruction count
//
// ROMDIR holds the M1's ROMs by their names (private/roms/korgm1) and, for the factory programs
// every workload uses, M1preld.syx. Each workload is a new unit as the plugin makes one (Korg's
// factory data in, booted, program 00), then a program change and MIDI, in 512-sample blocks split at each
// event.
#include "korgm1/tools/common/roms.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr int kBlock = 512;

struct Event {
	double t;
	std::vector<uint8_t> bytes;
};

struct Case {
	const char *name;
	double rate;
	int program;
	double seconds;
	std::vector<Event> events;
};

void note(std::vector<Event> &e, double t, double len, int key, int vel = 100, int ch = 0)
{
	e.push_back({t, {uint8_t(0x90 | ch), uint8_t(key), uint8_t(vel)}});
	e.push_back({t + len, {uint8_t(0x80 | ch), uint8_t(key), 64}});
}

std::vector<Case> cases()
{
	std::vector<Case> c;
	c.push_back({"idle-48k", 48000, 0, 6, {}});
	{
		Case k{"p00-note-48k", 48000, 0, 7, {}};
		note(k.events, 0.5, 2.0, 60);
		c.push_back(k);
	}
	{
		Case k{"p01-chord6-48k", 48000, 1, 10, {}};
		for (int key : {48, 55, 60, 64, 67, 72})
			note(k.events, 0.5, 6.0, key);
		c.push_back(k);
	}
	{
		// Universe is a double program: eight notes take all sixteen voices
		Case k{"p00-busy16-48k", 48000, 0, 12, {}};
		for (int r = 0; r < 4; r++)
			for (int i = 0; i < 8; i++)
				note(k.events, 0.5 + r * 1.6 + i * 0.05, 1.5, 36 + i * 5 + r, 90 + i * 4);
		c.push_back(k);
	}
	{
		Case k{"p09-drums-48k", 48000, 9, 8, {}};
		const int keys[] = {36, 42, 38, 42, 36, 36, 38, 46};
		for (int i = 0; i < 48; i++)
			note(k.events, 0.5 + i * 0.125, 0.1, keys[i % 8], 70 + (i * 13) % 57);
		c.push_back(k);
	}
	{
		Case k{"p27-strings-44k", 44100, 27, 9, {}};
		for (int key : {45, 52, 57, 60, 64})
			note(k.events, 0.5, 5.0, key);
		c.push_back(k);
	}
	{
		// playing while the programs change (the OS rebuilds the voices and the effects)
		Case k{"progchange-48k", 48000, 0, 9, {}};
		const int progs[] = {5, 13, 20, 42, 60, 83, 88, 99};
		for (int i = 0; i < 8; i++)
		{
			k.events.push_back({0.4 + i * 0.8, {0xc0, uint8_t(progs[i])}});
			note(k.events, 0.5 + i * 0.8, 0.6, 52 + i * 2);
			note(k.events, 0.55 + i * 0.8, 0.6, 59 + i * 2);
		}
		c.push_back(k);
	}
	for (auto &k : c)
		std::stable_sort(k.events.begin(), k.events.end(), [](const Event &a, const Event &b) { return a.t < b.t; });
	return c;
}

const korgm1tools::RomSet *g_roms = nullptr;

struct Result {
	std::vector<float> l, r;
	double seconds = 0, took = 0, worstBlock = 0, worstAt = 0, asleep = 0;
};

Result run(const Case &c)
{
	auto m = g_roms->newMachine(c.rate);
	if (c.program != 0)
	{
		m->midiIn(0xc0);
		m->midiIn(uint8_t(c.program));
	}
	const size_t n = size_t(c.seconds * c.rate);
	Result res;
	res.l.resize(n);
	res.r.resize(n);
	size_t next = 0;
	for (size_t at = 0; at < n;)
	{
		while (next < c.events.size() && size_t(c.events[next].t * c.rate) <= at)
		{
			for (const uint8_t b : c.events[next].bytes)
				m->midiIn(b);
			++next;
		}
		size_t len = std::min<size_t>(kBlock - at % kBlock, n - at);
		if (next < c.events.size())
			len = std::min(len, std::max<size_t>(1, size_t(c.events[next].t * c.rate) - at));
		const auto t0 = std::chrono::steady_clock::now();
		m->process(&res.l[at], &res.r[at], int(len));
		const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		res.took += dt;
		if (dt / (double(len) / c.rate) > res.worstBlock && len >= 64)
		{
			res.worstBlock = dt / (double(len) / c.rate);
			res.worstAt = double(at) / c.rate;
		}
		if (m->asleep())
			res.asleep += double(len) / c.rate;
		at += len;
	}
	res.seconds = double(n) / c.rate;
	return res;
}

void writeWav(const std::string &path, const Result &r, double rate)
{
	std::ofstream f(path, std::ios::binary);
	auto w32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto w16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t bytes = uint32_t(r.l.size() * 8);
	f.write("RIFF", 4);
	w32(36 + bytes);
	f.write("WAVEfmt ", 8);
	w32(16);
	w16(3);
	w16(2);
	w32(uint32_t(rate));
	w32(uint32_t(rate) * 8);
	w16(8);
	w16(32);
	f.write("data", 4);
	w32(bytes);
	for (size_t i = 0; i < r.l.size(); ++i)
	{
		f.write(reinterpret_cast<const char *>(&r.l[i]), 4);
		f.write(reinterpret_cast<const char *>(&r.r[i]), 4);
	}
}

bool readWav(const std::string &path, std::vector<float> &l, std::vector<float> &r)
{
	std::ifstream f(path, std::ios::binary);
	std::vector<char> d((std::istreambuf_iterator<char>(f)), {});
	if (d.size() < 44)
		return false;
	const size_t n = (d.size() - 44) / 8;
	l.resize(n);
	r.resize(n);
	for (size_t i = 0; i < n; ++i)
	{
		std::memcpy(&l[i], &d[44 + 8 * i], 4);
		std::memcpy(&r[i], &d[44 + 8 * i + 4], 4);
	}
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: korgm1bench ROMDIR time [N] | golden DIR [CASE] | check DIR [CASE] | list | run NAME\n");
		return 2;
	}
	const std::string mode = argv[2];
	if (mode == "list")
	{
		for (const auto &c : cases())
			std::printf("%s\n", c.name);
		return 0;
	}
	const korgm1tools::RomSet roms(argv[1]);
	if (!roms.ok)
		return 1;
	if (roms.factory.empty())
		std::fprintf(stderr, "no M1preld.syx in %s: the workloads need the factory programs\n", argv[1]);
	g_roms = &roms;

	if (mode == "time")
	{
		const int runs = argc > 3 ? std::max(1, std::atoi(argv[3])) : 3;
		std::printf("%-20s %8s %10s %8s %8s\n", "workload", "CPU %", "worst blk", "at", "asleep");
		for (const auto &c : cases())
		{
			Result best;
			for (int k = 0; k < runs; ++k)
			{
				auto r = run(c);
				if (k == 0 || r.took < best.took)
					best = std::move(r);
			}
			std::printf("%-20s %7.1f%% %9.1f%% %7.2fs %7.1fs\n", c.name, 100 * best.took / best.seconds, 100 * best.worstBlock, best.worstAt, best.asleep);
		}
		return 0;
	}
	if (mode == "run" && argc > 3)
	{
		for (const auto &c : cases())
			if (c.name == std::string(argv[3]))
				std::printf("%s %.3f s of audio\n", c.name, run(c).seconds);
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 3)
	{
		const std::string dir = argv[3];
		int failed = 0;
		for (const auto &c : cases())
		{
			if (argc > 4 && c.name != std::string(argv[4]))
				continue;
			const auto r = run(c);
			const std::string path = dir + "/" + c.name + ".wav";
			if (mode == "golden")
			{
				writeWav(path, r, c.rate);
				float peak = 0;
				for (size_t i = 0; i < r.l.size(); ++i)
					peak = std::max({peak, std::abs(r.l[i]), std::abs(r.r[i])});
				std::printf("%-20s %zu samples, peak %.1f dBFS\n", c.name, r.l.size(), 20 * std::log10(peak + 1e-12));
				continue;
			}
			std::vector<float> l, rr;
			if (!readWav(path, l, rr) || l.size() != r.l.size())
			{
				std::printf("%-20s MISSING or a different length\n", c.name);
				++failed;
				continue;
			}
			double worst = 0;
			for (size_t i = 0; i < l.size(); ++i)
				worst = std::max({worst, double(std::abs(l[i] - r.l[i])), double(std::abs(rr[i] - r.r[i]))});
			if (worst == 0)
				std::printf("%-20s exact\n", c.name);
			else
				std::printf("%-20s %.1f dB\n", c.name, 20 * std::log10(worst));
		}
		return failed ? 1 : 0;
	}
	std::fprintf(stderr, "unknown mode %s\n", mode.c_str());
	return 2;
}
