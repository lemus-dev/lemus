// h3000bench: the workloads every round measures, their cost and golden renders.
//
//   h3000bench time [N]           cost per workload: share of one core at its rate, the worst 512-
//                                 sample block against its own duration, time asleep; best of N runs
//   h3000bench golden DIR [CASE]  render every workload (or CASE) into DIR (stereo float 32 WAV)
//   h3000bench check DIR [CASE]   render again and compare: the largest difference per workload in
//                                 dB re full scale ("exact" when bit-identical)
//   h3000bench list
//
// Each workload is the unit as the plugin runs it (core/unit.h): reinitialized as at the factory, a
// program loaded from the keypad (PROGRAM, its number, ENT), then a deterministic input in 512-sample
// blocks. The ROMs from H3000_ROM_DIR (or $H3000_ROMS).
#include "h3000/core/unit.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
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
	int program;
	double rate;
	double seconds; // of input; then the same again of silence
	const char *what;
};

const std::vector<Workload> &workloads()
{
	static const std::vector<Workload> w = {
		{"idle", 100, 48000, 2, "100 Diatonic Shift, silence: the brain and the PELs running, then asleep"},
		{"diatonic", 100, 48000, 6, "100 Diatonic Shift: plucks, a note every 0.5 s at -12 dBFS"},
		{"diatonic-44k", 100, 44100, 6, "the same at 44.1 kHz"},
		{"flanger", 222, 48000, 6, "222 Flanger"},
		{"reverse", 104, 48000, 6, "104 Reverse Shift"},
		{"angel", 704, 48000, 6, "704 Angel Hair (the presets EPROM)"},
	};
	return w;
}

std::vector<uint8_t> readFile(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}

void loadProgram(h3000::Unit &u, int n)
{
	static const int digit[10] = {0 * 8 + 4, 3 * 8 + 0, 3 * 8 + 4, 3 * 8 + 1, 5 * 8 + 0, 5 * 8 + 4, 5 * 8 + 1, 4 * 8 + 0, 4 * 8 + 4, 4 * 8 + 1};
	auto press = [&](int k) {
		u.board().setKey(k, true);
		u.runSilent(0.12);
		u.board().setKey(k, false);
		u.runSilent(0.3);
	};
	press(h3000::Board::kKeyProgram);
	for (const char c : std::to_string(n))
		press(digit[c - '0']);
	press(0 * 8 + 5); // ENT
	u.runSilent(1.5);
}

struct Result {
	double share = 0, worst = 0, asleep = 0;
	std::vector<float> l, r;
};

Result render(const h3000::Board::Roms &roms, const Workload &w, bool keep)
{
	h3000::Unit u(roms);
	u.reinitialize();
	if (w.program != 100)
		loadProgram(u, w.program);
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
	double busy = 0;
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
	res.share = busy / (double(total) / w.rate);
	res.asleep = double(asleep) / double(total);
	return res;
}

bool writeWav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, double rate)
{
	std::ofstream f(path, std::ios::binary);
	if (!f)
		return false;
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
	return bool(f);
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
	if (argc < 2) {
		std::fprintf(stderr, "usage: h3000bench time [N] | golden DIR [CASE] | check DIR [CASE] | list\n");
		return 1;
	}
	const std::string dirRoms = std::getenv("H3000_ROMS") != nullptr ? std::getenv("H3000_ROMS") : H3000_ROM_DIR;
	h3000::Board::Roms rom;
	rom.os = readFile(dirRoms + "/h3000se_216_rom1.bin");
	rom.app[0] = readFile(dirRoms + "/h3000se_216_rom2.bin");
	rom.app[1] = readFile(dirRoms + "/h3000se_216_rom3.bin");
	rom.app[2] = readFile(dirRoms + "/h3000se_216_sv.bin");
	if (!h3000::Board::checkOs(rom.os) || rom.app[0].empty() || rom.app[1].empty()) {
		std::fprintf(stderr, "h3000bench: no H3000-SE 2.16 ROMs in %s\n", dirRoms.c_str());
		return 1;
	}
	const std::string mode = argv[1];
	if (mode == "list") {
		for (const auto &w : workloads())
			std::printf("%-10s %s\n", w.name, w.what);
		return 0;
	}
	if (mode == "time") {
		const int runs = argc > 2 ? std::atoi(argv[2]) : 3;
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
	if ((mode == "golden" || mode == "check") && argc > 2) {
		const std::string dir = argv[2], only = argc > 3 ? argv[3] : "";
		if (mode == "golden")
			std::filesystem::create_directories(dir);
		int bad = 0;
		for (const auto &w : workloads()) {
			if (!only.empty() && only != w.name)
				continue;
			const auto r = render(rom, w, true);
			const std::string path = dir + "/" + w.name + ".wav";
			if (mode == "golden") {
				if (!writeWav(path, r.l, r.r, w.rate)) {
					std::printf("%-10s can't write %s\n", w.name, path.c_str());
					++bad;
					continue;
				}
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
	std::fprintf(stderr, "h3000bench: unknown mode %s\n", mode.c_str());
	return 1;
	(void)kPi;
}
