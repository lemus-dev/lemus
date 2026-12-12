// qv2bench: the workloads every round measures, their cost and golden renders.
//
//   qv2bench ROM time [N]          cost per workload: share of one core at its rate, the worst 512-
//                                  sample block against its own duration, time asleep; best of N runs
//   qv2bench ROM golden DIR [CASE]  render every workload (or CASE) into DIR (stereo float 32 WAV)
//   qv2bench ROM check DIR [CASE]   render again and compare: the largest difference per workload in
//                                  dB re full scale ("exact" when bit-identical)
//   qv2bench ROM list
//
// Each workload is the unit as the plugin runs it (core/unit.h): reinitialized as at the factory, a
// preset picked with the wheel and loaded with its push, then a deterministic input in 512-sample
// blocks.
#include "qv2/core/unit.h"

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

constexpr double kPi = 3.14159265358979323846;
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
	int preset;          // the factory preset
	double rate;
	double seconds;      // of input; then the same again of silence
	const char *what;
};

const std::vector<Workload> &workloads()
{
	static const std::vector<Workload> w = {
		{"idle", 0, 48000, 2, "Concert Hall, silence: the 80C31 and DSP1 running, then asleep"},
		{"hall", 0, 48000, 6, "00 Concert Hall: plucks, a note every 0.5 s at -12 dBFS"},
		{"hall-44k", 0, 44100, 6, "the same at 44.1 kHz (two resamplers)"},
		{"chorus", 32, 48000, 6, "32 Stereo Chorus"},
		{"pitch", 57, 48000, 6, "57 + Perfect 5th"},
		{"phaser", 40, 48000, 6, "40 Phasor #5 (the firmware rewrites its coefficients 2,400 times a second)"},
		{"delay", 41, 48000, 6, "41 5 Second Delay"},
		{"busy", 56, 48000, 6, "56 A cappella: four pitch voices"},
	};
	return w;
}

std::vector<uint8_t> readFile(const char *path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}

void selectPreset(qv2::Unit &u, int n)
{
	for (int i = 0; i < n; ++i) {
		u.board().turnWheel(1);
		u.runSilent(0.03);
	}
	u.runSilent(0.3);
	u.board().setWheelPush(true);
	u.runSilent(0.15);
	u.board().setWheelPush(false);
	u.runSilent(0.6);
}

struct Result {
	double share = 0, worst = 0, asleep = 0;
	std::vector<float> l, r;
};

Result render(const std::vector<uint8_t> &rom, const Workload &w, bool keep)
{
	qv2::Unit u(rom);
	u.reinitialize();
	selectPreset(u, w.preset);
	u.prepare(w.rate);
	const auto in = plucks(w.rate, w.seconds, 0.5, -12);
	const size_t total = in.size() * (w.name == std::string("idle") ? 6 : 2);
	Result res;
	if (keep) {
		res.l.resize(total);
		res.r.resize(total);
	}
	std::vector<float> bl(kBlock), br(kBlock), ol(kBlock), orr(kBlock);
	double busy = 0;
	size_t asleep = 0;
	for (size_t at = 0; at < total; at += kBlock) {
		const size_t len = std::min<size_t>(kBlock, total - at);
		for (size_t i = 0; i < len; ++i) {
			const bool silent = w.name == std::string("idle");
			bl[i] = br[i] = !silent && at + i < in.size() ? in[at + i] : 0.0f;
		}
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
	res.share = busy / (double(total) / w.rate);
	res.asleep = double(asleep) / double(total);
	return res;
}

void writeWav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, double rate)
{
	std::ofstream f(path, std::ios::binary);
	const uint32_t frames = uint32_t(l.size()), data = frames * 8;
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	f.write("RIFF", 4);
	u32(36 + data);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3);
	u16(2);
	u32(uint32_t(rate));
	u32(uint32_t(rate) * 8);
	u16(8);
	u16(32);
	f.write("data", 4);
	u32(data);
	for (uint32_t i = 0; i < frames; ++i) {
		f.write(reinterpret_cast<const char *>(&l[i]), 4);
		f.write(reinterpret_cast<const char *>(&r[i]), 4);
	}
}

bool readWav(const std::string &path, std::vector<float> &l, std::vector<float> &r)
{
	const auto d = readFile(path.c_str());
	if (d.size() < 44)
		return false;
	const size_t n = (d.size() - 44) / 8;
	l.resize(n);
	r.resize(n);
	for (size_t i = 0; i < n; ++i) {
		std::memcpy(&l[i], &d[44 + i * 8], 4);
		std::memcpy(&r[i], &d[44 + i * 8 + 4], 4);
	}
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 3) {
		std::fprintf(stderr, "usage: qv2bench ROM time [N] | golden DIR [CASE] | check DIR [CASE] | list\n");
		return 1;
	}
	const auto rom = readFile(argv[1]);
	if (!qv2::Board::checkRom(rom)) {
		std::fprintf(stderr, "qv2bench: %s is not firmware 2.01\n", argv[1]);
		return 1;
	}
	const std::string mode = argv[2];
	if (mode == "list") {
		for (const auto &w : workloads())
			std::printf("%-10s %s\n", w.name, w.what);
		return 0;
	}
	if (mode == "time") {
		const int runs = argc > 3 ? std::atoi(argv[3]) : 3;
		std::printf("%-10s %8s %8s %8s\n", "workload", "core %", "worst %", "asleep %");
		for (const auto &w : workloads()) {
			Result best;
			best.share = 1e9;
			for (int k = 0; k < runs; ++k) {
				const auto r = render(rom, w, false);
				if (r.share < best.share)
					best = r;
			}
			std::printf("%-10s %8.2f %8.2f %8.1f\n", w.name, 100 * best.share, 100 * best.worst, 100 * best.asleep);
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
				writeWav(path, r.l, r.r, w.rate);
				std::printf("%-10s written\n", w.name);
				continue;
			}
			std::vector<float> gl, gr;
			if (!readWav(path, gl, gr) || gl.size() != r.l.size()) {
				std::printf("%-10s no golden render\n", w.name);
				++bad;
				continue;
			}
			double worst = 0;
			for (size_t i = 0; i < gl.size(); ++i)
				worst = std::max({worst, double(std::abs(gl[i] - r.l[i])), double(std::abs(gr[i] - r.r[i]))});
			if (worst == 0)
				std::printf("%-10s exact\n", w.name);
			else
				std::printf("%-10s %.1f dB\n", w.name, 20 * std::log10(worst));
		}
		return bad ? 1 : 0;
	}
	std::fprintf(stderr, "qv2bench: unknown mode %s\n", mode.c_str());
	return 1;
	(void)kPi;
}
