// proteusbench: the Proteus's check-set workloads (docs/improvements.md).
//   proteusbench time [ROM_DIR]          CPU % of one core per workload at 44.1 and 48 kHz, worst block
//   proteusbench golden DIR [ROM_DIR]    renders every workload to DIR (32-bit float stereo WAVs)
//   proteusbench check DIR [ROM_DIR]     renders again and prints the largest difference in dB
// Workloads, each from a new (factory-initialized) unit on its power-on preset (000 Stereo Piano),
// hiss seed 1:
//   idle       nothing played (sleep)
//   note       C4 held 2 s
//   chord      C4 E4 G4 C5 at velocity 100 (the level standard), held 2 s
//   busy       32 notes held: every voice
//   multi      MIDI MODE Multi (set from the panel), channels 1-4 on presets 000, 012, 040, 050,
//              a chord each
//   subs       the chord with SUB 1 and SUB 2 plugged (six DAC channels)
#include "proteus/core/machine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace proteus;

namespace {

std::vector<uint8_t> readFile(const std::string &p)
{
	std::ifstream f(p, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

struct Event {
	double t;
	std::vector<uint8_t> bytes;
};

struct Workload {
	const char *name;
	double seconds;
	std::vector<Event> events;
	bool subs = false;
	bool multi = false;
};

std::vector<Workload> workloads()
{
	std::vector<Workload> w;
	w.push_back({"idle", 4.0, {}});
	w.push_back({"note", 4.0, {{0.3, {0x90, 60, 100}}, {2.3, {0x80, 60, 64}}}});
	auto chord = [](Workload x) {
		for (int k : {60, 64, 67, 72})
		{
			x.events.push_back({0.3, {0x90, uint8_t(k), 100}});
			x.events.push_back({2.3, {0x80, uint8_t(k), 64}});
		}
		return x;
	};
	w.push_back(chord({"chord", 4.0, {}}));
	{
		Workload b{"busy", 5.0, {}};
		for (int i = 0; i < 32; i++)
			b.events.push_back({0.3 + 0.005 * i, {0x90, uint8_t(36 + 2 * i), 110}});
		for (int i = 0; i < 32; i++)
			b.events.push_back({4.0, {0x80, uint8_t(36 + 2 * i), 64}});
		w.push_back(b);
	}
	{
		Workload m{"multi", 6.0, {}};
		m.multi = true;
		const int presets[4] = {0, 12, 40, 50};
		for (int c = 0; c < 4; c++)
			m.events.push_back({0.0, {uint8_t(0xc0 | c), uint8_t(presets[c])}});
		const int chordKeys[4] = {48, 55, 60, 64};
		for (int c = 0; c < 4; c++)
			for (int i = 0; i < 4; i++)
			{
				m.events.push_back({0.3 + 0.8 * c, {uint8_t(0x90 | c), uint8_t(chordKeys[i] + 2 * c), 100}});
				m.events.push_back({4.5, {uint8_t(0x80 | c), uint8_t(chordKeys[i] + 2 * c), 64}});
			}
		w.push_back(m);
	}
	{
		Workload s = chord({"subs", 4.0, {}});
		s.subs = true;
		w.push_back(s);
	}
	for (auto &x : w)
		std::stable_sort(x.events.begin(), x.events.end(), [](const Event &a, const Event &b) { return a.t < b.t; });
	return w;
}

struct Roms {
	std::vector<uint8_t> low, high, font;
	std::vector<std::vector<uint8_t>> waves;
	const uint8_t *w[8];
};

std::unique_ptr<Machine> unit(const Roms &r, const std::vector<uint8_t> &ram, double rate)
{
	auto m = std::make_unique<Machine>(r.low.data(), r.high.data(), r.w, r.font.data());
	m->setSeed(1);
	std::copy(ram.begin(), ram.end(), m->board().ram.begin());
	m->boot();
	m->prepare(rate);
	return m;
}

// MASTER, five slow detents to MIDI MODE, CURSOR, two detents (Omni, Poly, Multi), MASTER: as a
// player sets it
std::vector<uint8_t> multiMode(const Roms &r, const std::vector<uint8_t> &ram)
{
	Machine m(r.low.data(), r.high.data(), r.w, r.font.data());
	std::copy(ram.begin(), ram.end(), m.board().ram.begin());
	m.boot();
	Board &b = m.board();
	const int s = int(Lsi::kRate);
	auto press = [&](Board::Key k) {
		b.setKey(k, true);
		b.runSamples(s / 10);
		b.setKey(k, false);
		b.runSamples(s / 3);
	};
	press(Board::kMaster);
	for (int i = 0; i < 5; i++)
	{
		b.turnKnob(1);
		b.runSamples(int(0.4 * s));
	}
	press(Board::kCursor);
	for (int i = 0; i < 2; i++)
	{
		b.turnKnob(1);
		b.runSamples(int(0.4 * s));
	}
	char t[17];
	b.lcd().text(1, t);
	if (std::string(t).rfind("Multi", 0) != 0)
		std::fprintf(stderr, "MIDI MODE: [%s], not Multi\n", t);
	press(Board::kMaster);
	b.runSamples(s);
	return std::vector<uint8_t>(b.ram.begin(), b.ram.end());
}

// renders a workload (interleaved stereo, the main outputs); CPU seconds per second of audio into cpu
std::vector<float> render(const Roms &r, const std::vector<uint8_t> &ram, const Workload &w, double rate, double *cpu = nullptr,
                          double *worst = nullptr)
{
	auto m = unit(r, ram, rate);
	const int block = 128;
	std::vector<float> out;
	size_t ev = 0;
	double spent = 0, worstBlock = 0;
	float l[block], rr[block], s[4][block];
	float *subs[4] = {s[0], s[1], s[2], s[3]};
	for (double t = 0; t < w.seconds; t += block / rate)
	{
		while (ev < w.events.size() && w.events[ev].t <= t)
		{
			for (uint8_t b : w.events[ev].bytes)
				m->midiIn(b);
			ev++;
		}
		const auto a = std::chrono::steady_clock::now();
		m->process(l, rr, block, w.subs ? subs : nullptr);
		const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
		spent += sec;
		worstBlock = std::max(worstBlock, sec / (block / rate));
		for (int i = 0; i < block; i++)
		{
			out.push_back(l[i]);
			out.push_back(rr[i]);
		}
	}
	if (cpu)
		*cpu = spent / w.seconds;
	if (worst)
		*worst = worstBlock;
	return out;
}

bool writeWav(const std::string &path, const std::vector<float> &x, int rate)
{
	FILE *f = std::fopen(path.c_str(), "wb");
	if (f == nullptr)
		return false;
	const uint32_t data = uint32_t(x.size() * 4), riff = 36 + data, fmt = 16, br = uint32_t(rate * 8);
	const uint16_t tag = 3, ch = 2, align = 8, bits = 32;
	std::fwrite("RIFF", 1, 4, f);
	std::fwrite(&riff, 4, 1, f);
	std::fwrite("WAVEfmt ", 1, 8, f);
	std::fwrite(&fmt, 4, 1, f);
	std::fwrite(&tag, 2, 1, f);
	std::fwrite(&ch, 2, 1, f);
	std::fwrite(&rate, 4, 1, f);
	std::fwrite(&br, 4, 1, f);
	std::fwrite(&align, 2, 1, f);
	std::fwrite(&bits, 2, 1, f);
	std::fwrite("data", 1, 4, f);
	std::fwrite(&data, 4, 1, f);
	std::fwrite(x.data(), 4, x.size(), f);
	std::fclose(f);
	return true;
}

std::vector<float> readWav(const std::string &path)
{
	const auto b = readFile(path);
	if (b.size() < 44)
		return {};
	std::vector<float> x((b.size() - 44) / 4);
	std::memcpy(x.data(), b.data() + 44, x.size() * 4);
	return x;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: proteusbench time|golden DIR|check DIR [ROM_DIR]\n");
		return 1;
	}
	const std::string mode = argv[1];
	const bool dirArg = mode != "time";
	const std::string romDir = argc > (dirArg ? 3 : 2) ? argv[dirArg ? 3 : 2] : std::string(LEMUS_PRIVATE_DIR) + "/roms/proteus";
	Roms r;
	r.low = readFile(romDir + "/ip485_901101.ic37");
	r.high = readFile(romDir + "/ip486_901101.ic38");
	r.font = readFile(romDir + "/hd44780_a00.bin");
	const char *names[8] = {"ip402_b0msb.bin", "ip382_b0lsb.bin", "ip403_b1msb.bin", "ip383_b1lsb.bin",
	                        "ip404_b2msb.bin", "ip384_b2lsb.bin", "ip405_b3msb.bin", "ip385_b3lsb.bin"};
	for (const char *n : names)
		r.waves.push_back(readFile(romDir + "/" + n));
	bool ok = r.low.size() == 0x10000 && r.high.size() == 0x10000 && r.font.size() == 4096;
	for (int i = 0; i < 8; i++)
	{
		ok = ok && r.waves[size_t(i)].size() == 0x80000;
		r.w[i] = r.waves[size_t(i)].data();
	}
	if (!ok)
	{
		std::fprintf(stderr, "missing ROMs in %s\n", romDir.c_str());
		return 1;
	}
	// the factory state, once
	std::vector<uint8_t> ram;
	{
		Machine m(r.low.data(), r.high.data(), r.w, r.font.data());
		if (!m.factoryInitialize())
		{
			std::fprintf(stderr, "the diagnostics' Initialize didn't finish\n");
			return 1;
		}
		ram.assign(m.board().ram.begin(), m.board().ram.end());
	}
	const auto multiRam = multiMode(r, ram);
	if (mode == "time")
	{
		for (const double rate : {44100.0, 48000.0})
			for (const auto &w : workloads())
			{
				double cpu = 0, worst = 0;
				render(r, w.multi ? multiRam : ram, w, rate, &cpu, &worst);
				std::printf("%-6s %5.1f kHz  CPU %6.2f %%  worst block %6.2f %%\n", w.name, rate / 1000, cpu * 100, worst * 100);
			}
		return 0;
	}
	const std::string dir = argv[2];
	if (mode == "golden")
		std::filesystem::create_directories(dir);
	double maxDb = -400;
	bool missing = false;
	for (const auto &w : workloads())
	{
		const auto x = render(r, w.multi ? multiRam : ram, w, 48000.0);
		const std::string path = dir + "/" + w.name + ".wav";
		if (mode == "golden")
		{
			if (!writeWav(path, x, 48000))
			{
				std::fprintf(stderr, "can't write %s\n", path.c_str());
				return 1;
			}
			std::printf("%s written\n", path.c_str());
			continue;
		}
		const auto g = readWav(path);
		if (g.size() != x.size())
		{
			std::printf("%-6s no golden render of the same length in %s\n", w.name, dir.c_str());
			missing = true;
			continue;
		}
		double d = 0;
		for (size_t i = 0; i < g.size(); i++)
			d = std::max(d, double(std::abs(g[i] - x[i])));
		const double db = 20 * std::log10(d + 1e-30);
		maxDb = std::max(maxDb, db);
		std::printf("%-6s largest difference %.1f dB\n", w.name, db);
	}
	if (mode == "check")
	{
		if (missing)
			return 1;
		std::printf("largest difference over all: %.1f dB%s\n", maxDb, maxDb < -300 ? " (bit-exact)" : "");
	}
	return 0;
}
