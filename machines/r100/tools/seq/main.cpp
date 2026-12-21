// r100seq: runs the R-100 headless from a script, logging the LCD and the LEDs and writing the
// outputs to WAV files. For mapping the firmware's I/O by running it and for scripted renders.
//
//   r100seq [--rev c|b] [--kit kaa|kab|kac] [--roms DIR] SCRIPT [OUT.wav] [--rate HZ] [--native]
//           [--ind OUT.wav] [--ports] [--pcm] [--pcmw] [--latch] [--ram FILE] [--factory] [--demo] [--roundtrip]
// (--native: the analog stage's own rate, 125 kHz, no resampler; --ind: OUTPUTS 1-8 as an 8-channel
//  file; --ports: every change of the CPU's port pins; --pcm: every voice start; --pcmw: every PCM
//  register write; --ram FILE: the SRAM
//  from a file before power-on, and the script's "ram FILE" writes it; --factory: a new instance's
//  state, the memory erased; --demo: with Kawai's factory memory from R100.syx in the ROM folder)
//
// SCRIPT lines (seconds from power-on; # comments; "-" reads the script from the arguments after it,
// a line per argument):
//   1.0 press START        (a key down 60 ms, up; names below)
//   1.0 down ERASE / 1.2 up ERASE
//   1.0 pad BD 0.8         (a pad hit, 40 ms, velocity 0-1; or "pad 1 0.8": pads 1-8)
//   1.0 volume 0.8         (STEREO VOLUME)
//   1.0 midi 99 24 64      (bytes into MIDI IN, hex)
//   1.0 voice 0 1 -2 100 8 (the PCM chips directly, as the firmware writes them: voice 0-7, sound 0-23,
//                           TUNE -8..+7, level 0-127, pan 1-15 (8 centre), routed BOTH; the pages and
//                           pitch steps from the program ROM's tables)
//   1.0 power off / on
//   1.0 lcd                (print the LCD now)
//   1.0 ram FILE           (the SRAM to a file)
//   5.0 end
// Keys: START STOP GROUP MULTI INST ERASE TEMPO TIMING TAP INC DEC 0-9, the COMMAND SELECT rockers
// 1U 1D .. 8U 8D (top, bottom half).
#include "r100/core/machine.h"
#include "r100/tools/romdir.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace r100;

namespace {

std::map<std::string, int> keyNames()
{
	std::map<std::string, int> k = {{"START", kStart}, {"STOP", kStop}, {"GROUP", kGroup}, {"MULTI", kMulti},
	                                {"INST", kInst}, {"ERASE", kErase}, {"TEMPO", kTempo}, {"TIMING", kTiming},
	                                {"TAP", kTap}, {"INC", kInc}, {"DEC", kDec}, {"8", kNum8}, {"9", kNum9}};
	for (int i = 0; i < 8; ++i)
		k[std::to_string(i)] = kNum0 + i;
	for (int i = 0; i < 8; ++i) {
		const int base = i < 4 ? kCmd1Down + i : kCmd5Down + i - 4;
		k[std::to_string(i + 1) + "D"] = base;
		k[std::to_string(i + 1) + "U"] = base + 4;
	}
	return k;
}

const std::map<std::string, int> kPadNames = {{"BD", 0}, {"SD", 1}, {"HITOM", 2}, {"MIDTOM", 3},
                                              {"LOTOM", 4}, {"HH", 5}, {"RIDE", 6}, {"CRASH", 7}};

void writeWav(const std::string &path, const std::vector<std::vector<float>> &ch, int rate)
{
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t n = uint32_t(ch[0].size()), c = uint32_t(ch.size());
	f.write("RIFF", 4);
	u32(36 + n * c * 4);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3);
	u16(uint16_t(c));
	u32(uint32_t(rate));
	u32(uint32_t(rate) * c * 4);
	u16(uint16_t(c * 4));
	u16(32);
	f.write("data", 4);
	u32(n * c * 4);
	for (uint32_t i = 0; i < n; ++i)
		for (uint32_t k = 0; k < c; ++k)
			f.write(reinterpret_cast<const char *>(&ch[k][i]), 4);
}

struct Event {
	double t;
	std::string cmd;
	std::vector<std::string> args;
};

std::string lcdText(const Board &b)
{
	char l0[17], l1[17];
	b.lcd().text(0, l0);
	b.lcd().text(1, l1);
	for (auto *s : {l0, l1})
		for (int i = 0; i < 16; ++i)
			if (uint8_t(s[i]) < 0x20 || uint8_t(s[i]) > 0x7e)
				s[i] = '#';
	return std::string("[") + l0 + "] [" + l1 + "]";
}

} // namespace

int main(int argc, char **argv)
{
	std::string rev = "c", kit = "kaa", romDir, script, outPath, indPath, ramPath;
	double rate = 48000;
	bool native = false, logPorts = false, logPcm = false, logPcmWrites = false, logLatch = false, factory = false, demo = false, roundtrip = false;
	std::vector<std::string> inline_;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rev" && i + 1 < argc)
			rev = argv[++i];
		else if (a == "--kit" && i + 1 < argc)
			kit = argv[++i];
		else if (a == "--roms" && i + 1 < argc)
			romDir = argv[++i];
		else if (a == "--rate" && i + 1 < argc)
			rate = std::atof(argv[++i]);
		else if (a == "--native")
			native = true;
		else if (a == "--ind" && i + 1 < argc)
			indPath = argv[++i];
		else if (a == "--ports")
			logPorts = true;
		else if (a == "--pcmw")
			logPcmWrites = true;
		else if (a == "--pcm")
			logPcm = true;
		else if (a == "--ram" && i + 1 < argc)
			ramPath = argv[++i];
		else if (a == "--latch")
			logLatch = true;
		else if (a == "--factory")
			factory = true;
		else if (a == "--demo")
			factory = demo = true;
		else if (a == "--roundtrip")
			roundtrip = true;
		else if (a == "-") {
			script = "-";
			for (++i; i < argc; ++i)
				inline_.push_back(argv[i]);
		} else if (script.empty())
			script = a;
		else if (outPath.empty())
			outPath = a;
	}
	if (script.empty()) {
		std::fprintf(stderr, "usage: r100seq [--rev c|b] [--kit kaa|kab|kac] SCRIPT [OUT.wav] ...\n");
		return 2;
	}
	if (romDir.empty())
		romDir = tools::defaultRomDir();
	auto roms = tools::loadRoms(romDir, rev, kit);
	if (!roms.complete()) {
		std::fprintf(stderr, "r100seq: ROMs missing in %s\n", romDir.c_str());
		return 1;
	}

	std::vector<std::string> lines = inline_;
	if (script != "-") {
		std::ifstream f(script);
		for (std::string l; std::getline(f, l);)
			lines.push_back(l);
	}
	std::vector<Event> events;
	for (auto l : lines) {
		if (auto h = l.find('#'); h != std::string::npos)
			l.resize(h);
		std::istringstream ss(l);
		Event e;
		if (!(ss >> e.t >> e.cmd))
			continue;
		for (std::string w; ss >> w;)
			e.args.push_back(w);
		events.push_back(e);
	}
	// key and pad releases as their own events
	std::vector<Event> all;
	for (const auto &e : events) {
		if (e.cmd == "press" && !e.args.empty()) {
			all.push_back({e.t, "down", e.args});
			all.push_back({e.t + 0.06, "up", e.args});
		} else if (e.cmd == "pad" && !e.args.empty()) {
			all.push_back(e);
			all.push_back({e.t + 0.04, "padup", e.args});
		} else
			all.push_back(e);
	}
	std::stable_sort(all.begin(), all.end(), [](const Event &a, const Event &b) { return a.t < b.t; });
	double end = 0;
	for (const auto &e : all)
		end = std::max(end, e.t);

	Machine m(roms.program, roms.sound);
	m.prepare(rate);
	if (!ramPath.empty()) {
		const auto ram = tools::loadFile(ramPath);
		if (ram.size() == kRamSize)
			std::copy(ram.begin(), ram.end(), m.board().ram().begin());
	}
	std::vector<std::array<uint8_t, 2>> portLog;
	std::vector<std::array<uint8_t, 9>> pcmLog;
	std::vector<std::array<uint8_t, 2>> pcmWrites;
	if (logPcmWrites)
		m.board().pcm().writeLog = &pcmWrites;
	if (logPorts)
		m.board().portLog = &portLog;
	if (logPcm)
		m.board().pcm().startLog = &pcmLog;
	if (factory) {
		// as a plugin opens: the factory state, warm (no power-on)
		const auto st = Machine::factoryState(roms.program, roms.sound, demo ? Machine::factoryDump(roms.factory) : std::vector<uint8_t>{});
		if (st.empty() || !m.loadState(st)) {
			std::fprintf(stderr, "r100seq: factory state failed\n");
			return 1;
		}
	} else
		m.powerOn();

	const auto keys = keyNames();
	const int outRate = native ? int(Machine::kNativeRate) : int(rate);
	std::vector<std::vector<float>> mix(2), ind(8);
	std::string lastLcd;
	size_t next = 0;
	const int block = native ? kAnalogOversample : 64;
	double t = 0;
	int lastLatch = -1;
	auto flushLogs = [&]() {
		if (logLatch && int(m.board().latch4300()) != lastLatch) {
			lastLatch = m.board().latch4300();
			std::printf("%8.4f latch 4300 = %02X\n", t, lastLatch);
		}
		for (const auto &p : portLog)
			std::printf("%8.4f port P%d = %02X\n", t, p[0], p[1]);
		portLog.clear();
		for (const auto &p : pcmLog)
			std::printf("%8.4f voice %d: %02X %02X %02X %02X %02X %02X %02X %02X\n", t, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8]);
		pcmLog.clear();
		for (const auto &w : pcmWrites)
			std::printf("%8.4f pcm %02X = %02X (voice %d +%d)\n", t, w[0], w[1], w[0] >> 3, w[0] & 7);
		pcmWrites.clear();
		const std::string lcd = lcdText(m.board());
		if (lcd != lastLcd) {
			std::printf("%8.4f lcd %s\n", t, lcd.c_str());
			lastLcd = lcd;
		}
	};
	while (t <= end || next < all.size()) {
		while (next < all.size() && all[next].t <= t) {
			const auto &e = all[next++];
			auto arg = [&](size_t i) { return i < e.args.size() ? e.args[i] : std::string(); };
			if (e.cmd == "down" || e.cmd == "up") {
				auto k = keys.find(arg(0));
				if (k == keys.end())
					std::fprintf(stderr, "r100seq: no key %s\n", arg(0).c_str());
				else
					m.board().setKey(k->second, e.cmd == "down");
			} else if (e.cmd == "pad" || e.cmd == "padup") {
				int pad = -1;
				if (auto p = kPadNames.find(arg(0)); p != kPadNames.end())
					pad = p->second;
				else
					pad = std::atoi(arg(0).c_str()) - 1;
				const double vel = e.args.size() > 1 ? std::atof(arg(1).c_str()) : 1.0;
				m.board().setPad(pad, e.cmd == "pad", vel);
			} else if (e.cmd == "volume")
				m.setVolume(std::atof(arg(0).c_str()));
			else if (e.cmd == "voice") {
				// the firmware's tables (rev B and C alike): start and end pages at E4E1h/E4F9h, the
				// pitch steps at E4C1h
				const int v = std::atoi(arg(0).c_str()) & 7, snd = std::atoi(arg(1).c_str()) % 24;
				const int tune = std::clamp(std::atoi(arg(2).c_str()), -8, 7) + 8;
				const int level = std::clamp(std::atoi(arg(3).c_str()), 0, 127);
				const int pan = e.args.size() > 4 ? std::clamp(std::atoi(arg(4).c_str()), 1, 15) : 8;
				const auto &p = roms.program;
				auto &pcm = m.board().pcm();
				const uint8_t b = uint8_t(8 * v);
				pcm.write(b + 3, uint8_t(level));
				pcm.write(b + 1, p[0xe4e1 + size_t(snd)]);
				pcm.write(b + 2, p[0xe4f9 + size_t(snd)]);
				pcm.write(b + 4, p[0xe4c1 + size_t(2 * tune)]);
				pcm.write(b + 5, p[0xe4c1 + size_t(2 * tune) + 1]);
				pcm.write(b + 6, b);
				pcm.write(b + 0, uint8_t(pan << 4));
				pcm.write(b + 0, uint8_t((pan << 4) | 0x0c | 1));
				m.wake();
			} else if (e.cmd == "midi") {
				for (const auto &b : e.args)
					m.board().midiIn(uint8_t(std::strtol(b.c_str(), nullptr, 16)));
			} else if (e.cmd == "power") {
				if (arg(0) == "off")
					m.powerOff();
				else
					m.powerOn();
			} else if (e.cmd == "lcd") {
				std::printf("%8.4f LCD %s\n", t, lcdText(m.board()).c_str());
				if (arg(0) == "hex") {
					char l[2][17];
					m.board().lcd().text(0, l[0]);
					m.board().lcd().text(1, l[1]);
					for (int r = 0; r < 2; ++r) {
						std::printf("         ");
						for (int i = 0; i < 16; ++i)
							std::printf(" %02X", uint8_t(l[r][i]));
						std::printf("\n");
					}
				}
			} else if (e.cmd == "ram") {
				std::ofstream f(arg(0), std::ios::binary);
				f.write(reinterpret_cast<const char *>(m.board().ram().data()), kRamSize);
			}
		}
		float bufs[Machine::kOutputs][256];
		float *outs[Machine::kOutputs];
		for (int k = 0; k < Machine::kOutputs; ++k)
			outs[k] = (k < 2 || !indPath.empty()) ? bufs[k] : nullptr;
		int n = block;
		if (!native && next < all.size()) // up to the next event, so it lands on its sample
			n = int(std::clamp(std::ceil((all[next].t - t) * outRate - 1e-6), 1.0, double(block)));
		if (native)
			m.renderNative(outs, 1);
		else
			m.render(outs, n);
		for (int i = 0; i < n; ++i) {
			mix[0].push_back(bufs[0][i]);
			mix[1].push_back(bufs[1][i]);
			if (!indPath.empty())
				for (int k = 0; k < 8; ++k)
					ind[size_t(k)].push_back(bufs[2 + k][i]);
		}
		t += double(n) / outRate;
		flushLogs();
	}
	if (!outPath.empty())
		writeWav(outPath, mix, outRate);
	if (!indPath.empty())
		writeWav(indPath, ind, outRate);
	if (roundtrip) {
		// a warm load: the state saved now into a second unit, then both run 3 s with pads struck on
		// the way: every sample the same
		std::vector<uint8_t> st;
		m.saveState(st);
		Machine m2(roms.program, roms.sound);
		m2.prepare(rate);
		if (!m2.loadState(st)) {
			std::printf("roundtrip: load FAILED\n");
			return 1;
		}
		double worst = 0;
		long first = -1;
		float a[Machine::kOutputs][64], b[Machine::kOutputs][64];
		float *oa[Machine::kOutputs], *ob[Machine::kOutputs];
		for (int k = 0; k < Machine::kOutputs; ++k) {
			oa[k] = a[k];
			ob[k] = b[k];
		}
		const int blocks = int(3 * rate / 64);
		for (int i = 0; i < blocks; ++i) {
			if (i % 150 == 10)
				for (auto *u : {&m, &m2})
					u->board().setPad((i / 150) % kPads, true, 0.8f);
			if (i % 150 == 14)
				for (auto *u : {&m, &m2})
					u->board().setPad((i / 150) % kPads, false, 0.8f);
			m.render(oa, 64);
			m2.render(ob, 64);
			for (int k = 0; k < Machine::kOutputs; ++k)
				for (int j = 0; j < 64; ++j) {
					const double d = std::abs(double(a[k][j]) - double(b[k][j]));
					if (d > 0 && first < 0)
						first = long(i) * 64 + j;
					worst = std::max(worst, d);
				}
		}
		std::vector<uint8_t> s1, s2;
		m.saveState(s1);
		m2.saveState(s2);
		std::printf("roundtrip: %zu bytes; worst difference %g, first at sample %ld; final states %s\n", st.size(), worst, first,
		            s1 == s2 ? "equal" : "DIFFER");
		return worst == 0 && s1 == s2 ? 0 : 1;
	}
	return 0;
}
