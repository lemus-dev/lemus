// xpanderbench: the workloads every round measures, their cost and golden renders.
//
//   xpanderbench time [N]          cost per workload: share of one core at its rate, the worst
//                                  block against its own duration; best of N; on Apple Silicon the
//                                  instructions and cycles per second of audio (Mins/s, Mcyc/s:
//                                  steady where the time moves with other work, the numbers to
//                                  compare) and the worst block's at that block's rate
//   xpanderbench blocks CASE [K]   the K blocks with the most instructions (10), each with what
//                                  happened in it: notes, voices woken, the solvers' iterations
//   xpanderbench golden DIR [CASE] render every workload (or CASE) into DIR (stereo float 32 WAV)
//   xpanderbench check DIR [CASE]  render again and compare: the largest difference per workload in
//                                  dB re full scale ("exact" when bit-identical)
//   xpanderbench list | run NAME
//
// XPANDER_PATCHES=1: every mode from the factory patches' state instead (patch 00, as the plugin
// starts; the plugin's cache of it must be there).
//
// Each workload starts from the factory state (the cached RAM of a reset, tuned unit; made first if
// missing, which takes a while), booted, then MIDI on a script in 64-sample blocks (in 128-sample
// blocks: deadline-48k, tests/deadline.cpp's notes and chords; wake6-48k, six-note chords on
// sleeping voices).
#include "xpander/core/warm.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace {

using namespace xpander;
constexpr int kBlock = 64;

std::vector<uint8_t> g_main, g_voice, g_factory;

std::vector<uint8_t> load(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

struct Note {
	int note, vel;
	double on, off;
};
struct Case {
	const char *name;
	double rate, seconds;
	std::vector<Note> notes;
	int block = kBlock;
};

// The process's instructions and cycles so far (Apple Silicon; 0 elsewhere).
struct Counts {
	double ins = 0, cycles = 0;
};
Counts counts()
{
#if defined(__APPLE__)
	rusage_info_v4 r{};
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&r)) == 0)
		return {double(r.ri_instructions), double(r.ri_cycles)};
#endif
	return {};
}

std::vector<Case> cases()
{
	std::vector<Case> c;
	c.push_back({"idle-48k", 48000, 3, {}});
	c.push_back({"note-48k", 48000, 3, {{60, 100, 0.1, 2.5}}});
	c.push_back({"note-44k", 44100, 3, {{60, 100, 0.1, 2.5}}});
	c.push_back({"chord6-48k", 48000, 4, {{48, 100, 0.1, 3.5}, {55, 100, 0.1, 3.5}, {60, 100, 0.1, 3.5},
	                                      {64, 100, 0.1, 3.5}, {67, 100, 0.1, 3.5}, {72, 100, 0.1, 3.5}}});
	std::vector<Note> seq;
	for (int i = 0; i < 16; ++i)
		seq.push_back({36 + (i * 7) % 36, 60 + (i * 13) % 60, 0.1 + i * 0.25, 0.1 + i * 0.25 + 0.2});
	c.push_back({"seq-48k", 48000, 4.5, seq});
	// tests/deadline.cpp's notes: over C2-C6 with jumps every 0.25 s, held 0.2 s, its velocities; then
	// three-note chords.
	std::vector<Note> dl;
	for (int i = 0; i < 64; ++i) {
		const int base = 36 + (i * 7 + (i / 5) * 5) % 49, vel = 40 + (i * 37) % 88;
		const double on = 0.1 + i * 0.25;
		for (int d : i < 32 ? std::vector<int>{0} : std::vector<int>{0, 4, 7})
			dl.push_back({std::min(base + d, 108), vel, on, on + 0.2});
	}
	c.push_back({"deadline-48k", 48000, 16.5, dl, 128});
	// Six-note chords struck on six sleeping voices (the worst block: every voice wakes at once).
	std::vector<Note> w6;
	for (int i = 0; i < 4; ++i)
		for (int n : {48, 55, 60, 64, 67, 72})
			w6.push_back({n + i, 100, 0.6 + i * 1.0, 0.8 + i * 1.0});
	c.push_back({"wake6-48k", 48000, 4.5, w6, 128});
	return c;
}

// One block as `blocks` lists it.
struct BlockInfo {
	double ins = 0, cycles = 0, at = 0;
	int notes = 0, wakes = 0, awake = 0;
	long vcfIt = 0, vcoIt = 0;
};

struct Result {
	std::vector<float> l, r;
	double took = 0, seconds = 0, worstBlock = 0, ins = 0, worstIns = 0, cycles = 0, worstCycles = 0;
	std::vector<BlockInfo> blocks; // blocks mode
};

bool g_blocks = false; // count each block's instructions and what happened in it
std::vector<uint8_t> g_patches; // XPANDER_PATCHES=1: the factory patches' state

Result run(const Case &c)
{
	Machine m(g_main.data(), g_voice.data());
	m.prepare(c.rate);
	const auto &ram = !g_patches.empty() ? g_patches : g_factory;
	std::copy(ram.begin(), ram.end(), m.main().ram().begin());
	boot(m);
	Result r;
	r.seconds = c.seconds;
	const int total = int(c.seconds * c.rate);
	r.l.resize(size_t(total));
	r.r.resize(size_t(total));
	const int B = c.block;
	const double blockSeconds = B / c.rate;
	const Counts c0 = counts();
	for (int pos = 0; pos < total; pos += B) {
		const int n = std::min(B, total - pos);
		const double t0 = pos / c.rate, t1 = (pos + n) / c.rate;
		BlockInfo bi;
		bi.at = t0;
		for (const auto &e : c.notes) {
			if (e.on >= t0 && e.on < t1) {
				m.main().midiIn(0x90);
				m.main().midiIn(uint8_t(e.note));
				m.main().midiIn(uint8_t(e.vel));
				++bi.notes;
			}
			if (e.off >= t0 && e.off < t1) {
				m.main().midiIn(0x80);
				m.main().midiIn(uint8_t(e.note));
				m.main().midiIn(64);
			}
		}
		Solvers s0;
		long w0 = 0;
		Counts i0;
		if (g_blocks) {
			s0 = m.solverStats();
			w0 = m.wakes();
			i0 = counts();
		}
		const auto a = std::chrono::steady_clock::now();
		m.process(r.l.data() + pos, r.r.data() + pos, n);
		const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
		r.took += dt;
		r.worstBlock = std::max(r.worstBlock, dt / blockSeconds);
		if (g_blocks) {
			const Counts i1 = counts();
			bi.ins = i1.ins - i0.ins;
			bi.cycles = i1.cycles - i0.cycles;
			const auto s1 = m.solverStats();
			bi.vcfIt = s1.vcf.iterations - s0.vcf.iterations;
			bi.vcoIt = s1.vco.iterations - s0.vco.iterations;
			bi.wakes = int(m.wakes() - w0);
			bi.awake = Machine::kVoices - m.voicesAsleep();
			r.worstIns = std::max(r.worstIns, bi.ins / blockSeconds);
			r.worstCycles = std::max(r.worstCycles, bi.cycles / blockSeconds);
			r.blocks.push_back(bi);
		}
	}
	const Counts c1 = counts();
	r.ins = c1.ins - c0.ins;
	r.cycles = c1.cycles - c0.cycles;
	return r;
}

void writeWav(const std::string &path, const Result &r, int rate)
{
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t frames = uint32_t(r.l.size());
	f.write("RIFF", 4);
	u32(36 + frames * 8);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3);
	u16(2);
	u32(uint32_t(rate));
	u32(uint32_t(rate) * 8);
	u16(8);
	u16(32);
	f.write("data", 4);
	u32(frames * 8);
	for (uint32_t i = 0; i < frames; ++i) {
		f.write(reinterpret_cast<const char *>(&r.l[i]), 4);
		f.write(reinterpret_cast<const char *>(&r.r[i]), 4);
	}
}

bool readWav(const std::string &path, std::vector<float> &l, std::vector<float> &r)
{
	const auto d = load(path);
	if (d.size() < 44)
		return false;
	const size_t n = (d.size() - 44) / 8;
	l.resize(n);
	r.resize(n);
	for (size_t i = 0; i < n; ++i) {
		std::memcpy(&l[i], &d[44 + 8 * i], 4);
		std::memcpy(&r[i], &d[44 + 8 * i + 4], 4);
	}
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "xpanderbench time [N] | golden DIR [CASE] | check DIR [CASE] | list | run NAME\n");
		return 1;
	}
	const std::string dir = XPANDER_ROM_DIR;
	for (const char *n : {"exp1.2-0.u8", "exp1.2-1.u7", "exp1.2-2.u6", "exp1.2-3.u5"}) {
		auto r = load(dir + "/" + n);
		g_main.insert(g_main.end(), r.begin(), r.end());
	}
	for (const char *n : {"ca1.4-0.u912", "ca1.4-1.u914"}) {
		auto r = load(dir + "/" + n);
		g_voice.insert(g_voice.end(), r.begin(), r.end());
	}
	if (g_main.size() != 0x8000 || g_voice.size() != 0x4000) {
		std::fprintf(stderr, "ROMs not found in %s\n", dir.c_str());
		return 1;
	}
	// The factory state: the plugin's cache if it is there, else made here.
	const char *home = std::getenv("HOME");
	const std::string cache = std::string(home ? home : ".") + "/Library/Application Support/Lemus/xpander/" + kFactoryFile;
	g_factory = load(cache);
	if (g_factory.size() != size_t(MainBoard::kRamSize)) {
		std::fprintf(stderr, "making the factory state (reset and TUNE ALL)...\n");
		Machine m(g_main.data(), g_voice.data());
		m.prepare(48000);
		const auto w = warmUp(m, g_main.data());
		std::fprintf(stderr, "%s\n", w.message.c_str());
		g_factory.assign(m.main().ram().begin(), m.main().ram().end());
	}

	if (const char *e = std::getenv("XPANDER_PATCHES"); e != nullptr && std::atoi(e) != 0) {
		g_patches = load(std::string(home ? home : ".") + "/Library/Application Support/Lemus/xpander/" + kFactoryPatchesFile);
		if (g_patches.size() != size_t(MainBoard::kRamSize)) {
			std::fprintf(stderr, "no factory patches' state (%s)\n", kFactoryPatchesFile);
			return 1;
		}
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
		g_blocks = true; // the worst block's instructions too
		std::printf("%-14s %8s %10s %10s %13s %10s %13s\n", "workload", "core %", "worst blk", "Mins/s", "worst Mins/s", "Mcyc/s",
		            "worst Mcyc/s");
		for (const auto &c : all) {
			Result best;
			double ins = 0, worstIns = 0, cyc = 0, worstCyc = 0;
			for (int i = 0; i < n; ++i) {
				auto r = run(c);
				ins = i == 0 ? r.ins : std::min(ins, r.ins);
				worstIns = i == 0 ? r.worstIns : std::min(worstIns, r.worstIns);
				cyc = i == 0 ? r.cycles : std::min(cyc, r.cycles);
				worstCyc = i == 0 ? r.worstCycles : std::min(worstCyc, r.worstCycles);
				if (i == 0 || r.took < best.took)
					best = std::move(r);
			}
			std::printf("%-14s %7.2f%% %9.1f%% %10.1f %13.1f %10.1f %13.1f\n", c.name, 100 * best.took / best.seconds,
			            100 * best.worstBlock, ins / best.seconds / 1e6, worstIns / 1e6, cyc / best.seconds / 1e6, worstCyc / 1e6);
		}
		return 0;
	}
	if (mode == "blocks" && argc > 2) {
		g_blocks = true;
		const int k = argc > 3 ? std::atoi(argv[3]) : 10;
		for (const auto &c : all) {
			if (c.name != std::string(argv[2]))
				continue;
			const auto r = run(c);
			auto order = r.blocks;
			std::sort(order.begin(), order.end(), [](const BlockInfo &a, const BlockInfo &b) { return a.ins > b.ins; });
			std::vector<double> v, vc;
			for (const auto &b : r.blocks) {
				v.push_back(b.ins);
				vc.push_back(b.cycles);
			}
			std::sort(v.begin(), v.end());
			std::sort(vc.begin(), vc.end());
			const double bs = c.block / c.rate;
			auto p99 = [](const std::vector<double> &x) { return x[std::min(x.size() - 1, size_t(0.99 * double(x.size())))]; };
			std::printf("%s: %.1f Mins/s, %.1f Mcyc/s; blocks of %d: median %.2f Mins (%.1f Mins/s), p99 %.2f, worst %.2f (%.1f Mins/s); "
			            "cycles median %.2f M, p99 %.2f, worst %.2f\n",
			            c.name, r.ins / r.seconds / 1e6, r.cycles / r.seconds / 1e6, c.block, v[v.size() / 2] / 1e6,
			            v[v.size() / 2] / bs / 1e6, p99(v) / 1e6, v.back() / 1e6, v.back() / bs / 1e6, vc[vc.size() / 2] / 1e6,
			            p99(vc) / 1e6, vc.back() / 1e6);
			for (int i = 0; i < std::min(k, int(order.size())); ++i) {
				const auto &b = order[size_t(i)];
				std::printf("  %6.3f s  %6.2f Mins  %6.2f Mcyc  notes %d  woken %d  awake %d  vcf it %5ld  vco it %5ld\n", b.at, b.ins / 1e6,
				            b.cycles / 1e6, b.notes, b.wakes, b.awake, b.vcfIt, b.vcoIt);
			}
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 2) {
		const std::string out = argv[2];
		const std::string only = argc > 3 ? argv[3] : "";
		int bad = 0;
		for (const auto &c : all) {
			if (!only.empty() && only != c.name)
				continue;
			const auto r = run(c);
			const std::string path = out + "/" + c.name + ".wav";
			if (mode == "golden") {
				writeWav(path, r, int(c.rate));
				std::printf("%-14s written\n", c.name);
				continue;
			}
			std::vector<float> l, rr;
			if (!readWav(path, l, rr) || l.size() != r.l.size()) {
				std::printf("%-14s no golden render\n", c.name);
				++bad;
				continue;
			}
			double worst = 0;
			for (size_t i = 0; i < l.size(); ++i)
				worst = std::max({worst, double(std::fabs(l[i] - r.l[i])), double(std::fabs(rr[i] - r.r[i]))});
			if (worst == 0)
				std::printf("%-14s exact\n", c.name);
			else
				std::printf("%-14s %.1f dB\n", c.name, 20 * std::log10(worst));
		}
		return bad;
	}
	return 1;
}
