// proteusrun: the board headless. Boots the firmware from the ROMs, prints the LCD whenever it
// changes, and optionally presses keys, turns the knob, sends MIDI, logs the I/O it touches and
// writes the main outputs to a WAV.
//
//   proteusrun --roms DIR [--seconds S] [--log] [--hold master,edit] [--at T key|knob|midi ARG]...
//              [--wav out.wav] [--rate 48000] [--events FILE]
//   --events FILE: more --at events, one a line: "T key|knob|midi|volume ARG" (# starts a comment)
//   key: master|edit|enter|cursor (pressed for 100 ms); knob: detents (+ clockwise); midi: hex bytes
//   --sleep: the machine sleeps when idle, as in the plugin (off by default: renders hold every sample)
//   --preset N: selects preset N (0-511, past MIDI's 0-127) on the knob after boot, a detent every
//   30 ms (faster, the firmware accelerates), in a pre-roll: the events and the WAV start after it,
//   as if the preset came up at power-on
#include "proteus/core/machine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace proteus;

namespace {
std::vector<uint8_t> readFile(const std::string &p)
{
	std::ifstream f(p, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void writeWav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, int rate)
{
	FILE *f = std::fopen(path.c_str(), "wb");
	if (!f)
		return;
	const uint32_t n = uint32_t(l.size()), bytes = n * 2 * 4;
	auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
	auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
	std::fwrite("RIFF", 1, 4, f); w32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
	w32(16); w16(3); w16(2); w32(uint32_t(rate)); w32(uint32_t(rate) * 8); w16(8); w16(32);
	std::fwrite("data", 1, 4, f); w32(bytes);
	for (uint32_t i = 0; i < n; i++)
	{
		std::fwrite(&l[i], 4, 1, f);
		std::fwrite(&r[i], 4, 1, f);
	}
	std::fclose(f);
}

struct Event { double t; std::string kind, arg; };
} // namespace

int main(int argc, char **argv)
{
	std::string roms, wav;
	double seconds = 5, rate = 48000;
	bool log = false;
	double traceFrom = -1, traceTo = -1;
	std::string hold, saveRam, loadRam;
	int preset = -1;
	bool sleep = false;
	std::vector<Event> events;
	for (int i = 1; i < argc; i++)
	{
		const std::string a = argv[i];
		if (a == "--roms" && i + 1 < argc) roms = argv[++i];
		else if (a == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
		else if (a == "--log") log = true;
		else if (a == "--trace" && i + 2 < argc) { traceFrom = std::atof(argv[i + 1]); traceTo = std::atof(argv[i + 2]); i += 2; log = true; }
		else if (a == "--hold" && i + 1 < argc) hold = argv[++i];
		else if (a == "--wav" && i + 1 < argc) wav = argv[++i];
		else if (a == "--save-ram" && i + 1 < argc) saveRam = argv[++i];
		else if (a == "--load-ram" && i + 1 < argc) loadRam = argv[++i];
		else if (a == "--rate" && i + 1 < argc) rate = std::atof(argv[++i]);
		else if (a == "--preset" && i + 1 < argc) preset = std::atoi(argv[++i]);
		else if (a == "--sleep") sleep = true;
		else if (a == "--at" && i + 3 < argc)
		{
			events.push_back({std::atof(argv[i + 1]), argv[i + 2], argv[i + 3]});
			i += 3;
		}
		else if (a == "--events" && i + 1 < argc)
		{
			std::ifstream f(argv[++i]);
			std::string line;
			while (std::getline(f, line))
			{
				if (line.empty() || line[0] == '#')
					continue;
				std::istringstream ls(line);
				double t;
				std::string kind, arg;
				if (ls >> t >> kind >> arg)
					events.push_back({t, kind, arg});
			}
		}
	}
	double preroll = 0;
	if (preset > 0)
	{
		preroll = preset * 0.03 + 0.3;
		for (auto &e : events)
			e.t += preroll;
		for (int i = 0; i < preset; i++)
			events.push_back({2.4 + i * 0.03, "knob", "1"});
		seconds += preroll;
	}
	std::stable_sort(events.begin(), events.end(), [](const auto &x, const auto &y) { return x.t < y.t; });
	for (int i = 1; i < argc; i++)
		if (std::string(argv[i]) == "--filter-table")
		{
			// for tools/spice/suite.py: frequency, the filter's dB re DC, the main output's
			for (double f = 10; f <= 100000; f *= std::pow(10.0, 1.0 / 50))
				std::printf("%.4f %.6f %.6f\n", f, DacKernel::filterResponseDb(f), DacKernel::filterResponseDb(f, true));
			return 0;
		}
	for (int i = 1; i < argc; i++)
		if (std::string(argv[i]) == "--filter")
		{
			// the output filter: the circuit's response (nodal solve) against what the kernel does
			// at the host's rate (a sine of DAC words through DacChannel, after the ZOH's sinc)
			for (double host : {44100.0, 48000.0, 96000.0})
			{
				auto k = DacKernel::make(Lsi::kRate, host);
				std::printf("host %.0f Hz: latency %d chip samples, %d taps\n", host, k->half, k->taps);
				for (double f : {100.0, 1000.0, 5000.0, 10000.0, 12000.0, 15000.0, 18000.0, 19500.0, 21000.0})
				{
					if (f >= host / 2)
						continue;
					DacChannel ch(k);
					std::vector<float> out;
					const int n = int(Lsi::kRate * 0.5);
					for (int j = 0; j < n; j++)
						ch.push(float(16384.0 * std::sin(2 * 3.14159265358979 * f * j / Lsi::kRate)), out);
					double s2 = 0, c2 = 0;
					const size_t from = out.size() / 2;
					for (size_t j = from; j < out.size(); j++)
					{
						s2 += out[j] * std::sin(2 * 3.14159265358979 * f * double(j) / host);
						c2 += out[j] * std::cos(2 * 3.14159265358979 * f * double(j) / host);
					}
					const double amp = 2 * std::sqrt(s2 * s2 + c2 * c2) / double(out.size() - from);
					const double full = 16384.0 * 3.0 / 32768.0 * 0.5;   // volts after the divider at DC
					const double zoh = std::abs(std::sin(3.14159265358979 * f / Lsi::kRate) / (3.14159265358979 * f / Lsi::kRate));
					std::printf("  %7.0f Hz  circuit %6.2f dB  ZOH %6.2f dB  kernel %6.2f dB\n", f, DacKernel::filterResponseDb(f),
					            20 * std::log10(zoh), 20 * std::log10(amp / full));
				}
			}
			return 0;
		}
	if (roms.empty())
	{
		std::fprintf(stderr, "usage: proteusrun --roms DIR ...\n");
		return 1;
	}
	const auto lo = readFile(roms + "/ip485_901101.ic37"), hi = readFile(roms + "/ip486_901101.ic38");
	const char *names[8] = {"ip402_b0msb.bin", "ip382_b0lsb.bin", "ip403_b1msb.bin", "ip383_b1lsb.bin",
	                        "ip404_b2msb.bin", "ip384_b2lsb.bin", "ip405_b3msb.bin", "ip385_b3lsb.bin"};
	std::vector<std::vector<uint8_t>> w(8);
	const uint8_t *wp[8];
	for (int i = 0; i < 8; i++)
	{
		w[size_t(i)] = readFile(roms + "/" + names[i]);
		if (w[size_t(i)].size() != 0x80000)
		{
			std::fprintf(stderr, "missing %s\n", names[i]);
			return 1;
		}
		wp[i] = w[size_t(i)].data();
	}
	const auto font = readFile(roms + "/hd44780_a00.bin");
	if (lo.size() != 0x10000 || hi.size() != 0x10000 || font.size() != 4096)
	{
		std::fprintf(stderr, "missing program or font ROM\n");
		return 1;
	}
	Machine m(lo.data(), hi.data(), wp, font.data());
	m.setIdleSleep(sleep);
	m.setSeed(1);
	Board &b = m.board();
	std::map<uint32_t, int> counts;
	bool logPan = false;
	for (int i = 1; i < argc; i++)
		if (std::string(argv[i]) == "--log-pan")
			logPan = true;
	if (logPan)
		b.onAccess = [&](bool write, uint32_t a, uint16_t v, int size) {
			if (write && a >= 0x500008 && a < 0x500048 && (a & 1))
				std::printf("%10.6f PAN voice %2u = %02x (pair %d, position %2d)\n", double(b.cpu().clock()) / kCpuClock,
				            unsigned((a - 0x500008) >> 1), v & 0xff, (v >> 4) & 3, v & 15);
		};
	else if (log)
		b.onAccess = [&](bool write, uint32_t a, uint16_t v, int size) {
			if (a >= 0x500000 && a < 0x500050)
				return;
			const uint32_t key = (a & 0xfffffe) | (write ? 0x1000000u : 0);
			const double now = double(b.cpu().clock()) / kCpuClock;
			const bool inTrace = now >= traceFrom && now < traceTo;
			if (traceFrom >= 0 && !inTrace)
				return;
			if (inTrace || ++counts[key] <= 4)
				std::printf("%10.6f %s%d %06x %04x  pc %06x\n", double(b.cpu().clock()) / kCpuClock, write ? "W" : "R", size, a, v, b.cpu().pc());
		};
	b.onMidiOut = [&](uint8_t v) { std::printf("%10.6f MIDI OUT %02x\n", double(b.cpu().clock()) / kCpuClock, v); };
	auto keyOf = [](const std::string &s) {
		if (s == "master") return Board::kMaster;
		if (s == "edit") return Board::kEdit;
		if (s == "enter") return Board::kEnter;
		return Board::kCursor;
	};
	if (!hold.empty())
	{
		size_t p = 0;
		while (p < hold.size())
		{
			size_t q = hold.find(',', p);
			if (q == std::string::npos) q = hold.size();
			b.setKey(keyOf(hold.substr(p, q - p)), true);
			p = q + 1;
		}
	}
	if (!loadRam.empty())
	{
		const auto r = readFile(loadRam);
		if (r.size() == b.ram.size())
			std::copy(r.begin(), r.end(), b.ram.begin());
		else
			std::fprintf(stderr, "bad RAM file\n");
	}
	if (loadRam.empty() && hold.empty() && m.ramBlank())
	{
		const bool ok = m.factoryInitialize();
		std::printf("factory initialize: %s\n", ok ? "done" : "FAILED");
	}
	b.powerOn();
	for (int i = 1; i + 2 < argc; i++)
		if (std::string(argv[i]) == "--disasm")
		{
			uint32_t a = uint32_t(std::strtoul(argv[i + 1], nullptr, 16));
			const int count = std::atoi(argv[i + 2]);
			for (int k = 0; k < count; k++)
			{
				int len = 2;
				const std::string text = b.cpu().disassemble(a, &len);
				std::printf("%06x  %s\n", a, text.c_str());
				a += uint32_t(len > 0 ? len : 2);
			}
			return 0;
		}
	m.prepare(rate);
	std::vector<float> L, R;
	const int block = 64;
	std::string last[2];
	std::vector<std::pair<double, Board::Key>> releases;
	double t = 0;
	bool released = hold.empty();
	uint8_t lastLeds = 0xff;
	int lastAngle = 99;
	uint8_t last400 = 0, lastB00 = 0;
	while (t < seconds)
	{
		if (!released && t >= 1.5)
		{
			for (auto k : {Board::kMaster, Board::kEdit, Board::kEnter, Board::kCursor})
				b.setKey(k, false);
			released = true;
		}
		for (auto it = events.begin(); it != events.end();)
		{
			if (it->t <= t)
			{
				if (it->kind == "key")
				{
					b.setKey(keyOf(it->arg), true);
					releases.push_back({t + 0.1, keyOf(it->arg)});
				}
				else if (it->kind == "knob")
					b.turnKnob(std::atoi(it->arg.c_str()));
				else if (it->kind == "midi")
				{
					for (size_t p = 0; p + 1 < it->arg.size(); p += 2)
						m.midiIn(uint8_t(std::strtol(it->arg.substr(p, 2).c_str(), nullptr, 16)));
				}
				else if (it->kind == "volume")
					b.setVolume(std::atof(it->arg.c_str()));
				it = events.erase(it);
			}
			else
				++it;
		}
		for (auto it = releases.begin(); it != releases.end();)
			if (it->first <= t) { b.setKey(it->second, false); it = releases.erase(it); }
			else ++it;
		float l[block], r[block];
		m.process(l, r, block);
		if (!wav.empty())
		{
			L.insert(L.end(), l, l + block);
			R.insert(R.end(), r, r + block);
		}
		t += block / rate;
		for (int line = 0; line < 2; line++)
		{
			char txt[17];
			b.lcd().text(line, txt);
			for (auto &c : txt)
				if (c && (c < 32 || c > 126)) c = '?';
			if (last[line] != txt)
			{
				last[line] = txt;
				std::printf("%10.6f LCD%d [%s]\n", t, line + 1, txt);
			}
		}
		if (b.leds() != lastLeds || b.viewingAngle() != lastAngle || b.latch400() != last400 || b.latchB00() != lastB00)
		{
			lastLeds = b.leds();
			lastAngle = b.viewingAngle();
			last400 = b.latch400();
			lastB00 = b.latchB00();
			std::printf("%10.6f latch400 %02x latchB00 %02x\n", t, last400, lastB00);
		}
	}
	std::printf("pc %06x sr %04x halted %d\n", b.cpu().pc(), b.cpu().sr(), int(b.cpu().halted()));
	std::printf("LCD at the end: cursor %d, blink %d, address %02x\n", b.lcd().cursorOn(), b.lcd().blinkOn(), b.lcd().address());
	if (!wav.empty())
	{
		const size_t skip = std::min(L.size(), size_t(std::lround(preroll * rate)));
		L.erase(L.begin(), L.begin() + long(skip));
		R.erase(R.begin(), R.begin() + long(skip));
		writeWav(wav, L, R, int(rate));
	}
	if (!saveRam.empty())
	{
		std::ofstream f(saveRam, std::ios::binary);
		f.write(reinterpret_cast<const char *>(b.ram.data()), std::streamsize(b.ram.size()));
	}
	return 0;
}
