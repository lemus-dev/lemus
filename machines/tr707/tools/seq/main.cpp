// tr707seq: the TR-707's board headless, driven by a script, logging what it shows and triggers.
//
//   tr707seq [--roms DIR] [--quiet] [script lines...]
//
// Script (one command per argument or line on stdin with -):
//   wait MS             run the unit for MS milliseconds
//   key NAME [MS]       press a key (pad1-pad16, start, stop, enter, shift, clear, scale, last,
//                       inst, tempo, track, pattern, shuffle, groupa-d) for MS ms (default 100)
//   hold NAME / rel NAME  press / release a key and leave it
//   tempo POS / accent POS   the knob / slider, 0-1
//   midi HEX...         bytes into MIDI IN
//   lcd                 print the LCD (digits, words, the 16 x 10 matrix)
//   leds                print the lit LEDs
//   trig on|off         log trigger, accent and voice-select writes
//   power               a power-on
//   save FILE / load FILE   the board state
#include "board.h"
#include "lcdmap.h"
#include "resampler.h"
#include "voices.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace tr707;

namespace {

std::vector<uint8_t> readFile(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

const std::map<std::string, int> kKeys = {
	{"pad1", kPad1}, {"pad2", kPad2}, {"pad3", kPad3}, {"pad4", kPad4}, {"pad5", kPad5}, {"pad6", kPad6},
	{"pad7", kPad7}, {"pad8", kPad8}, {"pad9", kPad9}, {"pad10", kPad10}, {"pad11", kPad11}, {"pad12", kPad12},
	{"pad13", kPad13}, {"pad14", kPad14}, {"pad15", kPad15}, {"pad16", kPad16}, {"start", kStart},
	{"stop", kStopCont}, {"enter", kEnter}, {"shift", kShift}, {"clear", kPatternClear}, {"scale", kScale},
	{"last", kLastStep}, {"inst", kInstSelect}, {"tempo", kTempo}, {"track", kTrack}, {"pattern", kPattern},
	{"shuffle", kShuffle}, {"groupa", kGroupA}, {"groupb", kGroupB}, {"groupc", kGroupC}, {"groupd", kGroupD},
};

const char *kTrigNames[10] = {"BD", "SD", "LT", "MT", "HT", "HH", "RIM", "HCP", "CRASH", "RIDE"};

void writeWav(const std::string &path, const std::vector<float> &interleaved, int channels, int rate)
{
	std::ofstream f(path, std::ios::binary);
	const auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	const auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t bytes = uint32_t(interleaved.size() * 4);
	f.write("RIFF", 4);
	u32(36 + bytes);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3);
	u16(uint16_t(channels));
	u32(uint32_t(rate));
	u32(uint32_t(rate * channels * 4));
	u16(uint16_t(channels * 4));
	u16(32);
	f.write("data", 4);
	u32(bytes);
	f.write(reinterpret_cast<const char *>(interleaved.data()), std::streamsize(bytes));
}

struct Runner {
	Board &b;
	Voices voices;
	Resampler rs;
	bool trig = false;
	bool recording = false;
	int recChannels = 12; // L, R, then the 10 channels (volts)
	std::vector<float> rec;
	uint16_t lastTrig = 0x3ff;
	explicit Runner(Board &board) : b(board) { rs.prepare(kSlotRate, 48000, recChannels); }
	void run(double ms)
	{
		const int slots = int(ms * 1e-3 * kSlotRate + 0.5);
		Slot s{};
		float ch[kChannelCount], in[12], out[12];
		for (int i = 0; i < slots; ++i) {
			b.runSlot(s);
			float l, r;
			voices.slot(s, ch, l, r);
			if (recording) {
				in[0] = l;
				in[1] = r;
				for (int c = 0; c < kChannelCount; ++c)
					in[2 + c] = ch[c];
				if (rs.push(in, out))
					rec.insert(rec.end(), out, out + recChannels);
			}
			if (trig) {
				for (const auto &w : b.takeIoLog()) {
					const double t = double(w.cycle) / kECycleHz * 1000.0;
					if (std::getenv("TR707_IODUMP"))
						std::printf("%10.3f ms  io %04x %02x pc %04x\n", t, w.addr, w.data, w.pc);
					if ((w.addr & 0xf000) == 0x6000) {
						const uint16_t tr = w.addr & 0x3ff;
						if (tr != lastTrig) {
							std::string on;
							for (int k = 0; k < 10; ++k)
								if (!(tr & (1 << k)))
									on += std::string(" ") + kTrigNames[k];
							std::printf("%10.3f ms  trig %03x pc %04x%s%s\n", t, tr, w.pc, on.empty() ? " (release)" : "", on.c_str());
							lastTrig = tr;
						}
					} else if ((w.addr & 0xf000) == 0x5000) {
						std::printf("%10.3f ms  accent %02x\n", t, w.data);
					} else if ((w.addr & 0xf000) == 0x7000) {
						std::printf("%10.3f ms  select %02x\n", t, w.data);
					}
				}
			}
		}
		for (uint8_t m : b.takeMidiOut())
			if (!std::getenv("TR707_NO_MIDI_OUT"))
				std::printf("midi out %02x\n", m);
	}
};

void printLcd(const Board &b)
{
	const LcdMarks m = lcdMarks(b.lcd());
	std::printf("LCD %s\n", lcdText(m).c_str());
	static const char *kRows[10] = {"CY ", "HH ", "HCP", "RIM", "HT ", "MT ", "LT ", "SD ", "BD ", "AC "};
	for (int r = 0; r < 10; ++r) {
		std::printf("  %c%s ", m.triangles[r] ? '>' : ' ', kRows[r]);
		for (int s = 0; s < 16; ++s)
			std::printf("%c", m.dots[s][r] ? '#' : '.');
		std::printf("\n");
	}
}

void printLeds(const Board &b)
{
	static const char *kNames[kLedCount] = {"1", "2", "3", "4", "SCALE1", "SCALE2", "5", "6", "7", "8", "SCALE3", "SCALE4",
	                                        "9", "10", "11", "12", "A", "B", "13", "14", "15", "16", "C", "D"};
	std::printf("LEDs:");
	for (int i = 0; i < kLedCount; ++i)
		if (b.ledLit(i))
			std::printf(" %s", kNames[i]);
	std::printf("  cart %d\n", b.cartLed());
}

} // namespace

int main(int argc, char **argv)
{
	std::string roms = std::string(LEMUS_TR707_PRIVATE_ROMS) + "/tr707";
	std::vector<std::string> script;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--roms" && i + 1 < argc)
			roms = argv[++i];
		else if (a == "-") {
			std::string line;
			while (std::getline(std::cin, line))
				if (!line.empty() && line[0] != '#')
					script.push_back(line);
		} else
			script.push_back(a);
	}
	Board board(readFile(roms + "/os_rom_firmware.ic13"), [&] {
		auto v = readFile(roms + "/hn61256p_c71_15179694.ic34");
		auto w = readFile(roms + "/hn61256p_c72_15179695.ic35");
		v.insert(v.end(), w.begin(), w.end());
		return v;
	}(), readFile(roms + "/hn61256p_c73_15179696.ic19"), readFile(roms + "/hn61256p_c74_15179697.ic22"));
	if (!board.hasProgram()) {
		std::fprintf(stderr, "no program ROM in %s\n", roms.c_str());
		return 1;
	}
	board.logIo = true;
	Runner run(board);
	for (const auto &line : script) {
		std::istringstream in(line);
		std::string cmd;
		in >> cmd;
		if (cmd == "wait") {
			double ms = 0;
			in >> ms;
			run.run(ms);
		} else if (cmd == "key" || cmd == "hold" || cmd == "rel") {
			std::string name;
			double ms = 100;
			in >> name >> ms;
			auto it = kKeys.find(name);
			if (it == kKeys.end()) {
				std::fprintf(stderr, "unknown key %s\n", name.c_str());
				return 1;
			}
			if (cmd == "rel") {
				board.setKey(it->second, false);
			} else {
				board.setKey(it->second, true);
				if (cmd == "key") {
					run.run(ms);
					board.setKey(it->second, false);
				}
			}
		} else if (cmd == "tempo") {
			double p = 0.5;
			in >> p;
			board.setTempo(p);
		} else if (cmd == "accent") {
			double p = 0.5;
			in >> p;
			board.setAccent(p);
		} else if (cmd == "midi") {
			std::string h;
			while (in >> h)
				board.midiIn(uint8_t(std::strtoul(h.c_str(), nullptr, 16)));
		} else if (cmd == "lcd") {
			printLcd(board);
		} else if (cmd == "leds") {
			printLeds(board);
		} else if (cmd == "trig") {
			std::string on;
			in >> on;
			run.trig = on == "on";
			board.takeIoLog();
		} else if (cmd == "rec") { // start recording (48 kHz: L, R, then the 10 channels, volts)
			run.rec.clear();
			run.rs.reset();
			run.recording = true;
		} else if (cmd == "wav") { // write what was recorded: wav FILE [all]
			std::string f, all;
			in >> f >> all;
			if (all == "all") {
				writeWav(f, run.rec, run.recChannels, 48000);
			} else {
				std::vector<float> st;
				for (size_t i = 0; i + 1 < run.rec.size(); i += size_t(run.recChannels)) {
					st.push_back(run.rec[i]);
					st.push_back(run.rec[i + 1]);
				}
				writeWav(f, st, 2, 48000);
			}
			run.recording = false;
		} else if (cmd == "level") { // level CH POS (0-9 BD..RIDE), volume POS
			int c = 0;
			double p = 0.75;
			in >> c >> p;
			run.voices.setLevel(c, p);
		} else if (cmd == "volume") {
			double p = 0.75;
			in >> p;
			run.voices.setVolume(p);
		} else if (cmd == "trim") { // trim TM1 TM2 TM3 (0-1 of their travel)
			double a = 0.62, b2 = 0.45, c = 0.15;
			in >> a >> b2 >> c;
			board.setTrimmers(a, b2, c);
		} else if (cmd == "echo") {
			std::string rest;
			std::getline(in, rest);
			std::printf("#%s\n", rest.c_str());
		} else if (cmd == "power") {
			board.powerOn();
		} else if (cmd == "save") {
			std::string f;
			in >> f;
			std::vector<uint8_t> st;
			board.saveState(st);
			std::ofstream(f, std::ios::binary).write(reinterpret_cast<const char *>(st.data()), std::streamsize(st.size()));
		} else if (cmd == "load") {
			std::string f;
			in >> f;
			const auto st = readFile(f);
			if (!board.loadState(st.data(), st.size()))
				std::fprintf(stderr, "bad state %s\n", f.c_str());
		} else if (cmd == "iram") { // the CPU's own RAM, 0040-00FF
			std::printf("iram");
			for (int i = 0x40; i < 0x80; ++i)
				std::printf("%s%02x", (i & 15) == 0 ? (i == 0x40 ? " " : " | ") : " ", board.cpu().ram()[i - 0x40]);
			std::printf("\n");
		} else if (cmd == "pc") {
			std::printf("PC %04x  cycle %llu  trap %d\n", board.cpu().pc(), (unsigned long long)board.cycle(), board.cpu().trapCount());
		} else {
			std::fprintf(stderr, "unknown command %s\n", cmd.c_str());
			return 1;
		}
	}
	return 0;
}
