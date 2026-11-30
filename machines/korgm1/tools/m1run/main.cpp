// Boot the Korg M1's OS headless and print the LCD and the I/O it does (development tool).
// usage: korgm1run OS_LO OS_HI [seconds] [--io] [options: see main()]
#include "korgm1/core/board.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace korgm1;

static std::vector<uint8_t> load(const char *path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

int main(int argc, char **argv)
{
	if (argc < 3) { std::fprintf(stderr, "usage: %s OS_LO OS_HI [seconds] [--io]\n", argv[0]); return 1; }
	auto lo = load(argv[1]), hi = load(argv[2]);
	std::vector<uint8_t> os(0x20000);
	for (size_t i = 0; i < 0x10000 && i < lo.size() && i < hi.size(); i++) { os[2 * i] = lo[i]; os[2 * i + 1] = hi[i]; }
	const double secs = argc > 3 ? std::atof(argv[3]) : 2.0;
	bool io = false;
	struct Ev { double t; std::vector<uint8_t> bytes; };
	std::vector<Ev> evs;
	struct Poke { double t; unsigned a, v; };
	std::vector<Poke> pokes;
	struct Key { double on, off; int row, col; bool down; };
	std::vector<Key> keys;
	struct Adc { double t; int ch, val; bool done; };
	std::vector<Adc> adcs;
	bool quiet = false, dry = false;
	float wavGain = 1.0f;
	const char *wavPath = nullptr, *pcmDir = nullptr, *progPath = nullptr, *mdeDump = nullptr, *ramPath = nullptr;
	bool progsLoaded = false;
	double logFrom = 1e9, logTo = 1e9;
	for (int i = 3; i < argc; i++)
	{
		if (!std::strcmp(argv[i], "--io")) io = true;
		else if (!std::strcmp(argv[i], "--note") && i + 1 < argc)
		{
			double t; int k, v, d;
			if (std::sscanf(argv[++i], "%lf,%d,%d,%d", &t, &k, &v, &d) == 4)
			{
				evs.push_back({ t, { 0x90, uint8_t(k), uint8_t(v) } });
				evs.push_back({ t + d / 1000.0, { 0x80, uint8_t(k), 0x40 } });
			}
		}
		else if (!std::strcmp(argv[i], "--chord") && i + 1 < argc)
		{
			double t; int k1, k2, v, d;
			if (std::sscanf(argv[++i], "%lf,%d,%d,%d,%d", &t, &k1, &k2, &v, &d) == 5)
			{
				evs.push_back({ t, { 0x90, uint8_t(k1), uint8_t(v), 0x90, uint8_t(k2), uint8_t(v) } });
				evs.push_back({ t + d / 1000.0, { 0x80, uint8_t(k1), 0x40, 0x80, uint8_t(k2), 0x40 } });
			}
		}
		else if (!std::strcmp(argv[i], "--syx") && i + 1 < argc)
		{
			// --syx T,FILE: a file of MIDI bytes (a SysEx dump) into MIDI IN from T, at MIDI's rate
			double t; char path[1024];
			if (std::sscanf(argv[++i], "%lf,%1023s", &t, path) == 2)
			{
				auto bytes = load(path);
				evs.push_back({ t, std::vector<uint8_t>(bytes.begin(), bytes.end()) });
			}
		}
		else if (!std::strcmp(argv[i], "--ram") && i + 1 < argc)
			ramPath = argv[++i];   // a 64 KB RAM image (M1_RAM_DUMP's) in the battery RAM before power-on
		else if (!std::strcmp(argv[i], "--pc") && i + 1 < argc)
		{
			double t; int n;
			if (std::sscanf(argv[++i], "%lf,%d", &t, &n) == 2)
				evs.push_back({ t, { 0xc0, uint8_t(n) } });
		}
		else if (!std::strcmp(argv[i], "--poke") && i + 1 < argc)
		{
			double t; unsigned a, v;
			if (std::sscanf(argv[++i], "%lf,%x,%x", &t, &a, &v) == 3)
				pokes.push_back({ t, a, v });
		}
		else if (!std::strcmp(argv[i], "--key") && i + 1 < argc)
		{
			// --key T,ROW,COL,MS: a panel switch (row 0-7, column 0-5) held MS milliseconds from T
			double t; int r, c, ms;
			if (std::sscanf(argv[++i], "%lf,%d,%d,%d", &t, &r, &c, &ms) == 4)
				keys.push_back({ t, t + ms / 1000.0, r, c, false });
		}
		else if (!std::strcmp(argv[i], "--adc") && i + 1 < argc)
		{
			// --adc T,CH,VAL: an analog input (0-7) set to VAL (0-255) from T
			double t; int ch, val;
			if (std::sscanf(argv[++i], "%lf,%d,%d", &t, &ch, &val) == 3)
				adcs.push_back({ t, ch, val, false });
		}
		else if (!std::strcmp(argv[i], "--wav-gain") && i + 1 < argc)
			wavGain = float(std::pow(10.0, std::atof(argv[++i]) / 20.0));
		else if (!std::strcmp(argv[i], "--mde-dump") && i + 1 < argc)
			mdeDump = argv[++i];
		else if (!std::strcmp(argv[i], "--wav") && i + 1 < argc)
			wavPath = argv[++i];
		else if (!std::strcmp(argv[i], "--pcm") && i + 1 < argc)
			pcmDir = argv[++i];
		else if (!std::strcmp(argv[i], "--programs") && i + 1 < argc)
			progPath = argv[++i];
		else if (!std::strcmp(argv[i], "--dry"))
			dry = true;   // effects left out (Board::setDry)
		else if (!std::strcmp(argv[i], "--quiet"))
			quiet = true;
		else if (!std::strcmp(argv[i], "--log") && i + 1 < argc)
			std::sscanf(argv[++i], "%lf,%lf", &logFrom, &logTo);
	}
	Board b(os);
	if (pcmDir)
	{
		std::vector<int16_t> pcm(0x200000);
		for (int c = 0; c < 4; c++)
		{
			auto lo = load((std::string(pcmDir) + "/ic" + std::to_string(36 + c) + ".bin").c_str());
			auto hi = load((std::string(pcmDir) + "/ic" + std::to_string(40 + c) + ".bin").c_str());
			for (size_t i = 0; i < 0x80000 && i < lo.size() && i < hi.size(); i++)
				pcm[c * 0x80000 + i] = int16_t(lo[i] | (hi[i] << 8));
		}
		b.setSoundRoms(std::move(pcm), load((std::string(pcmDir) + "/ic30.bin").c_str()));
	}
	std::vector<int16_t> wav;
	std::map<uint16_t, int> counts;
	double now = 0;
	b.on_io = [&](bool w, uint16_t p, uint16_t v, bool word) {
		counts[p]++;
		if ((io && counts[p] <= 4) || (now >= logFrom && now < logTo && w))
			std::printf("%8.4f %s %04x %04x%s at %05x\n", now, w ? "out" : "in ", p, v, word ? "w" : "", b.cpu().pc());
	};
	// the events in time order (a note's note-off is pushed with it, before later notes' note-ons)
	std::stable_sort(evs.begin(), evs.end(), [](const Ev &a, const Ev &c) { return a.t < c.t; });
	if (ramPath)
	{
		auto r = load(ramPath);
		for (size_t i = 0; i < r.size() && i < b.ram().size(); i++)
			b.ram()[i] = r[i];
	}
	b.setDry(dry);
	b.powerOn();
	const int slice = kCpuClock / 3125;   // 320 us, one MIDI byte
	std::string last0, last1;
	std::vector<uint8_t> midiq;
	size_t ev = 0;
	for (int t = 0; t < int(secs * 3125); t++)
	{
		now = t / 3125.0;
		while (ev < evs.size() && evs[ev].t <= now)
		{
			midiq.insert(midiq.end(), evs[ev].bytes.begin(), evs[ev].bytes.end());
			ev++;
		}
		if (progPath && !progsLoaded && now >= 2.5)
		{
			// the 100 programs (143 bytes each) into battery RAM, as a preload dump leaves them
			auto pr = load(progPath);
			for (size_t i = 0; i < pr.size() && i < 14300; i++)
				b.ram()[0xc820 + i] = pr[i];
			progsLoaded = true;
		}
		for (auto &pk : pokes)
			if (pk.t >= 0 && pk.t <= now) { b.ram()[pk.a & 0xffff] = uint8_t(pk.v); pk.t = -1; }
		for (auto &a : adcs)
			if (!a.done && now >= a.t) { b.adc[size_t(a.ch & 7)] = uint8_t(a.val); a.done = true; }
		for (auto &k : keys)
		{
			const bool down = now >= k.on && now < k.off;
			if (down != k.down)
			{
				k.down = down;
				auto &row = b.switches[size_t(k.row & 7)];
				row = down ? uint8_t(row & ~(1 << k.col)) : uint8_t(row | (1 << k.col));
			}
		}
		if (!midiq.empty()) { b.midiIn(midiq.front()); midiq.erase(midiq.begin()); }
		if (wavPath)
		{
			for (int n = 0; n < 10; n++)
			{
				float o[4];
				b.sampleOut(o);
				if (b.muted())   // the DAC board's MUTE (Machine applies it after the board's filters)
					o[0] = o[1] = 0;
				for (int c = 0; c < 2; c++)
					wav.push_back(int16_t(std::max(-32768.0f, std::min(32767.0f, o[c] * wavGain * 32767.0f))));
			}
		}
		else
			b.run(slice);
		const std::string l0 = b.lcd().text(0), l1 = b.lcd().text(1);
		if (!quiet && (l0 != last0 || l1 != last1))
		{
			std::printf("[%6.2f s] |%s|\n           |%s|\n", now, l0.c_str(), l1.c_str());
			last0 = l0; last1 = l1;
		}
	}
	if (wavPath)
	{
		std::ofstream f(wavPath, std::ios::binary);
		auto w32 = [&](uint32_t x) { f.write(reinterpret_cast<const char *>(&x), 4); };
		auto w16 = [&](uint16_t x) { f.write(reinterpret_cast<const char *>(&x), 2); };
		f.write("RIFF", 4); w32(36 + wav.size() * 2); f.write("WAVEfmt ", 8); w32(16); w16(1); w16(2);
		w32(31250); w32(31250 * 4); w16(4); w16(16); f.write("data", 4); w32(wav.size() * 2);
		f.write(reinterpret_cast<const char *>(wav.data()), wav.size() * 2);
	}
	std::printf("pc %05x\n", b.cpu().pc());
	auto &ram = b.ram();
	for (int a = 0; a + 9 < 0x10000; a++)
		if (!std::memcmp(&ram[a], "Init Prog", 9))
			std::printf("\"Init Prog\" in RAM at %04x (DS:%04x)\n", a, (a + 0x10000 - 0x8a40) & 0xffff);
	if (const char *dump = std::getenv("M1_RAM_DUMP"))
	{
		std::ofstream f(dump, std::ios::binary);
		f.write(reinterpret_cast<const char *>(ram.data()), ram.size());
	}
	for (int v = 8; v < 16; v++)
		std::printf("IR%d vector %02x -> %04x:%04x\n", v - 8, v, ram[v * 4 + 2] | (ram[v * 4 + 3] << 8), ram[v * 4] | (ram[v * 4 + 1] << 8));
	std::printf("I/O ports touched: %zu\n", counts.size());
	if (mdeDump)
	{
		// the 128 MDE words as the OS left them, 6 bytes each in port order
		if (std::FILE *f = std::fopen(mdeDump, "wb"))
		{
			for (const auto &w : b.mde_prog)
				std::fwrite(w.data(), 1, 6, f);
			std::fclose(f);
		}
	}
	return 0;
}
