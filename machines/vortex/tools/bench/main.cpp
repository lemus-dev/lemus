// vortexbench: the workloads every round measures, their cost and golden renders.
//
//   vortexbench ROM time [N]          cost per workload: share of one core at its rate, the worst
//                                     block against its own duration, time asleep; Mins/s and Mcyc/s
//                                     (Apple Silicon: the instructions and CPU cycles a second of
//                                     audio took, the fewest of the N); best of N runs
//   vortexbench ROM golden DIR [CASE] render every workload (or CASE) into DIR (stereo float 32 WAV)
//   vortexbench ROM check DIR [CASE]  render again and compare: the largest difference per workload in
//                                     dB re full scale ("exact" when bit-identical)
//   vortexbench ROM list
//
// Each workload is the unit as the plugin runs it (core/unit.h): its registers as the factory
// loaded them, powered on, a preset on the knob (bank B with the A/B button), then a deterministic
// input in 512-sample blocks.
#include "vortex/core/unit.h"
#include "vortex/tools/common/wav.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <libproc.h>
#include <unistd.h>
#endif

namespace {

constexpr int kBlock = 512;

struct Lcg {
	uint32_t s = 12345;
	double next()
	{
		s = s * 1664525u + 1013904223u;
		return double(s >> 8) / double(1u << 24) * 2 - 1;
	}
};

// Plucked strings (Karplus-Strong), one note every `every` seconds, peak `peakDb` dBFS.
std::vector<float> plucks(double rate, double seconds, double every, double peakDb)
{
	static const double notes[] = {196.0, 246.94, 293.66, 392.0, 329.63, 220.0};
	Lcg rng;
	std::vector<double> out(size_t(seconds * rate), 0.0);
	for (size_t k = 0; double(k) * every < seconds - 0.2; ++k) {
		const double f = notes[k % 6];
		const size_t n = size_t(rate / f);
		std::vector<double> buf(n);
		for (auto &b : buf)
			b = rng.next();
		const size_t start = size_t(double(k) * every * rate);
		for (size_t i = 0; start + i < out.size() && i < size_t(1.5 * rate); ++i) {
			const size_t j = i % n;
			out[start + i] += buf[j];
			buf[j] = 0.996 * 0.5 * (buf[j] + buf[(j + 1) % n]);
		}
	}
	double peak = 1e-9;
	for (const double x : out)
		peak = std::max(peak, std::abs(x));
	const double g = std::pow(10.0, peakDb / 20) / peak;
	std::vector<float> f(out.size());
	for (size_t i = 0; i < out.size(); ++i)
		f[i] = float(out[i] * g);
	return f;
}

struct Workload {
	const char *name;
	int preset; // 1-16
	bool b;
	double rate;
	double seconds; // of input; then the same again of silence (idle: five times)
	const char *what;
};

const std::vector<Workload> &workloads()
{
	static const std::vector<Workload> w = {
		{"idle", 1, false, 48000, 2, "1A Reflexion, silence: the DSP running, then asleep"},
		{"reflexion", 1, false, 48000, 6, "1A Reflexion: plucks, a note every 0.5 s at -12 dBFS"},
		{"reflexion-44k", 1, false, 44100, 6, "the same at 44.1 kHz"},
		{"atmosphere", 2, true, 48000, 6, "2B Atmosphere"},
		{"dejavu", 9, false, 48000, 6, "9A Deja Vu"},
		{"shimmer", 11, false, 48000, 6, "11A Shimmer"},
		{"fractal", 16, true, 48000, 6, "16B Fractal"},
	};
	return w;
}

double cyclesNow(double *instructions)
{
#if defined(__APPLE__)
	rusage_info_v4 r{};
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&r)) == 0) {
		*instructions = double(r.ri_instructions);
		return double(r.ri_cycles);
	}
#endif
	*instructions = 0;
	return 0;
}

void pick(vortex::Unit &u, int preset, bool b)
{
	u.board().setKnob(vortex::Board::kProgram, preset - 1);
	u.runSilent(0.4);
	if (b) {
		u.board().setSwitch(vortex::Board::kAB, true);
		u.runSilent(0.15);
		u.board().setSwitch(vortex::Board::kAB, false);
		u.runSilent(0.4);
	}
}

struct Result {
	double share = 0, worst = 0, asleep = 0, ins = 0, cyc = 0;
	std::vector<float> l, r;
};

Result render(const std::vector<uint8_t> &rom, const Workload &w, bool keep)
{
	vortex::Unit u(rom);
	u.factoryInitialize();
	u.powerOn();
	pick(u, w.preset, w.b);
	u.prepare(w.rate);
	const bool silent = w.name == std::string("idle");
	const auto in = plucks(w.rate, w.seconds, 0.5, -12);
	const size_t total = in.size() * (silent ? 6 : 2);
	Result res;
	if (keep) {
		res.l.resize(total);
		res.r.resize(total);
	}
	std::vector<float> bl(kBlock), br(kBlock), ol(kBlock), orr(kBlock);
	double busy = 0, ins0 = 0;
	const double cyc0 = cyclesNow(&ins0);
	size_t asleep = 0;
	for (size_t at = 0; at < total; at += kBlock) {
		const size_t len = std::min<size_t>(kBlock, total - at);
		for (size_t i = 0; i < len; ++i)
			bl[i] = br[i] = !silent && at + i < in.size() ? in[at + i] : 0.0f;
		const auto t0 = std::chrono::steady_clock::now();
		u.process(bl.data(), br.data(), ol.data(), orr.data(), int(len));
		const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		busy += s;
		res.worst = std::max(res.worst, s / (double(len) / w.rate));
		if (u.asleep())
			asleep += len;
		if (keep)
			for (size_t i = 0; i < len; ++i) {
				res.l[at + i] = ol[i];
				res.r[at + i] = orr[i];
			}
	}
	double ins1 = 0;
	const double cyc1 = cyclesNow(&ins1), seconds = double(total) / w.rate;
	res.share = busy / seconds;
	res.asleep = double(asleep) / double(total);
	res.ins = (ins1 - ins0) / seconds / 1e6;
	res.cyc = (cyc1 - cyc0) / seconds / 1e6;
	return res;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 3) {
		std::fprintf(stderr, "usage: vortexbench ROM time [N] | golden DIR [CASE] | check DIR [CASE] | list\n");
		return 1;
	}
	const auto rom = vortex::wav::readFile(argv[1]);
	if (!vortex::Board::checkRom(rom)) {
		std::fprintf(stderr, "vortexbench: %s is not firmware v1.1\n", argv[1]);
		return 1;
	}
	const std::string mode = argv[2];
	if (mode == "list") {
		for (const auto &w : workloads())
			std::printf("%-14s %s\n", w.name, w.what);
		return 0;
	}
	if (mode == "time") {
		const int runs = argc > 3 ? std::atoi(argv[3]) : 3;
		std::printf("%-14s %8s %8s %8s %9s %9s\n", "workload", "core %", "worst %", "asleep %", "Mins/s", "Mcyc/s");
		for (const auto &w : workloads()) {
			Result best;
			best.share = 1e9;
			double ins = 1e18, cyc = 1e18;
			for (int k = 0; k < runs; ++k) {
				const auto r = render(rom, w, false);
				if (r.share < best.share)
					best = r;
				ins = std::min(ins, r.ins);
				cyc = std::min(cyc, r.cyc);
			}
			std::printf("%-14s %8.2f %8.2f %8.1f %9.0f %9.0f\n", w.name, 100 * best.share, 100 * best.worst, 100 * best.asleep, ins, cyc);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 3) {
		const std::string dir = argv[3], only = argc > 4 ? argv[4] : "";
		int bad = 0;
		for (const auto &w : workloads()) {
			if (!only.empty() && only != w.name)
				continue;
			const auto r = render(rom, w, true);
			const std::string path = dir + "/" + w.name + ".wav";
			if (mode == "golden") {
				std::filesystem::create_directories(dir);
				if (!vortex::wav::write(path, r.l, r.r, w.rate)) {
					std::printf("%-14s can't write %s\n", w.name, path.c_str());
					++bad;
					continue;
				}
				std::printf("%-14s written\n", w.name);
				continue;
			}
			std::vector<float> gl, gr;
			double rate = 0;
			if (!vortex::wav::read(path, gl, gr, rate) || gl.size() != r.l.size()) {
				std::printf("%-14s no golden render\n", w.name);
				++bad;
				continue;
			}
			double worst = 0;
			for (size_t i = 0; i < gl.size(); ++i)
				worst = std::max({worst, double(std::abs(gl[i] - r.l[i])), double(std::abs(gr[i] - r.r[i]))});
			if (worst == 0)
				std::printf("%-14s exact\n", w.name);
			else {
				std::printf("%-14s %.1f dB\n", w.name, 20 * std::log10(worst));
				++bad;
			}
		}
		return bad ? 1 : 0;
	}
	std::fprintf(stderr, "vortexbench: unknown mode %s\n", mode.c_str());
	return 1;
}
