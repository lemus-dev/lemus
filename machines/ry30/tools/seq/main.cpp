// ry30seq: runs the board headless from a script (research and checks).
//   ry30seq [--rom DIR] [--state FILE] [--save FILE] [--wav FILE] [--fit K=V,...] [--solo HEX] CMD...
// --fit sets the tone generator's fitted constants (core/tg.h, Tg::Fit): decay, decaysteps,
// attack, attacksteps, damp, sweep, sweepsteps, resonance, lift, liftframes, liftfall, mix, levelstep,
// interpolate. --solo: only the voices playing the wave that starts at that word address sound (as the
// keys command prints it).
// Commands (arguments separated by ':'):
//   run:MS              run the unit MS milliseconds
//   key:ROW:COL:MS      close a matrix switch MS milliseconds, then open it
//   hold:ROW:COL        close a switch (until release)
//   release             open every switch the script holds
//   pad:N:VEL:MS        a pad (0-11) with velocity 0-1, held MS
//   midi:HEX...         MIDI bytes (e.g. midi:90:24:64)
//   data:V  wheel:V     the sliders (0-1)
//   sel:N               the PARAMETER selector (0-4)
//   lcd                 print the LCD
//   lcdraw              the custom characters' places and a hash of the CGRAM
//   allclear            power on holding the ALL CLEAR keys, then YES
//   power               power on (the SRAM kept)
//   tg                  print each channel's registers
//   keymap              press each matrix switch from the power-on screen and print the LCD
//   clocks              from here on print the frame of each MIDI clock (F8) sent
//   keys                from here on print each channel's key-on: the time (s, from here),
//                       channel, wave start, pitch (semitones from one word a frame), level,
//                       cutoff code, the filter stages' modes, the resonance code (0: none), the
//                       attack and decay rates, the cutoff the filter EG sweeps to and its rate
#include "board.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace ry30;

namespace {

std::vector<uint8_t> load(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

std::vector<std::string> split(const std::string &s, char sep = ':')
{
	std::vector<std::string> v;
	std::stringstream ss(s);
	std::string t;
	while (std::getline(ss, t, sep))
		v.push_back(t);
	return v;
}

struct Wav {
	FILE *f = nullptr;
	uint32_t frames = 0;
	void open(const char *path)
	{
		f = std::fopen(path, "wb");
		if (f == nullptr) {
			std::fprintf(stderr, "can't write %s\n", path);
			std::exit(1);
		}
		uint8_t h[44] = {};
		std::fwrite(h, 1, 44, f);
	}
	void add(const float *v)
	{
		if (!f)
			return;
		for (int c = 0; c < 2; ++c) {
			const float x = std::max(-1.0f, std::min(1.0f, v[c]));
			const int16_t s = int16_t(std::lround(x * 32767));
			std::fwrite(&s, 2, 1, f);
		}
		++frames;
	}
	void close()
	{
		if (!f)
			return;
		auto u32 = [&](uint32_t x) { std::fwrite(&x, 4, 1, f); };
		auto u16 = [&](uint16_t x) { std::fwrite(&x, 2, 1, f); };
		std::fseek(f, 0, SEEK_SET);
		std::fwrite("RIFF", 1, 4, f);
		u32(36 + frames * 4);
		std::fwrite("WAVEfmt ", 1, 8, f);
		u32(16); u16(1); u16(2); u32(48000); u32(48000 * 4); u16(4); u16(16);
		std::fwrite("data", 1, 4, f);
		u32(frames * 4);
		std::fclose(f);
		f = nullptr;
	}
};

struct Runner {
	Board &b;
	Wav wav;
	bool clocks = false; // print the frame of each MIDI clock (F8) the unit sends
	bool keys = false;   // print each key-on
	uint64_t frame = 0, keysFrom = 0;
	uint32_t keyOnsSeen = 0;
	void run(double ms)
	{
		const int n = int(ms * 48.0);
		float out[Tg::kOutputs];
		for (int i = 0; i < n; ++i) {
			b.runFrame(out);
			wav.add(out);
			++frame;
			if (keys && b.tg().keyOns() != keyOnsSeen) {
				keyOnsSeen = b.tg().keyOns();
				for (int c = 0; c < Tg::kChannels; ++c) {
					const auto &ch = b.tg().channel(c);
					const uint32_t from = ch.reverse ? ch.loopEnd : uint32_t(ch.start) << 8;
					const uint32_t moved = ch.reverse ? from - ch.pos : ch.pos - from;
					if (ch.egPhase != 1 || moved > uint32_t(ch.pitch >> 12) + 1 || ch.env > 0.5f)
						continue;
					const unsigned res = (ch.fPage & 0x04) ? 0 : ((unsigned(ch.fCtl[0]) << 8) | ch.fCtl[2]) & 0x1fff;
					std::printf("%9.4f ch%2d start %06x pitch %+7.2f level %02x cut %04x f %02x%02x%02x%02x res %04x eg %02x %02x sweep %04x %02x%s\n", double(frame - keysFrom) / 48000.0, c,
					            unsigned(ch.start) << 8, 12.0 * std::log2(std::max(1, int(ch.pitch)) / 4096.0), ch.level, ch.cutoff,
					            ch.fMode[0], ch.fMode[1], ch.fMode[2], ch.fMode[3], res, ch.eg[0] & 0x7f, ch.eg[3] & 0x3f, ch.cutoffTarget & 0x1fff, ch.fRate, ch.reverse ? " rev" : "");
				}
			}
			if (clocks)
				for (uint8_t m : b.takeMidiOut())
					if (m == 0xf8)
						std::printf("F8 %llu\n", static_cast<unsigned long long>(frame));
		}
	}
	void lcd()
	{
		std::printf("|%s|\n|%s|\n", b.lcd().text(0).c_str(), b.lcd().text(1).c_str());
	}
};

} // namespace

int main(int argc, char **argv)
{
	std::string romDir = LEMUS_RY30_PRIVATE_ROMS "/ry30";
	std::string stateIn, stateOut, wavOut, fitArg;
	uint32_t solo = 0;
	int i = 1;
	for (; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc)
			romDir = argv[++i];
		else if (a == "--state" && i + 1 < argc)
			stateIn = argv[++i];
		else if (a == "--save" && i + 1 < argc)
			stateOut = argv[++i];
		else if (a == "--wav" && i + 1 < argc)
			wavOut = argv[++i];
		else if (a == "--fit" && i + 1 < argc)
			fitArg = argv[++i];
		else if (a == "--solo" && i + 1 < argc)
			solo = uint32_t(std::strtoul(argv[++i], nullptr, 16));
		else
			break;
	}
	auto rom = load(romDir + "/yamaha_ry30_prog.bin");
	auto w1 = load(romDir + "/yamaha_ry30_wave_XJ293A00.bin");
	auto w2 = load(romDir + "/yamaha_ry30_wave_XJ294B00.bin");
	if (rom.size() != kProgramSize || w1.size() != 0x100000 || w2.size() != 0x100000) {
		std::fprintf(stderr, "ROMs missing in %s\n", romDir.c_str());
		return 1;
	}
	w1.insert(w1.end(), w2.begin(), w2.end());
	auto board = std::make_unique<Board>(rom, w1);
	Runner r{*board};
	for (const auto &kv : split(fitArg, ',')) {
		const auto eq = kv.find('=');
		if (eq == std::string::npos)
			continue;
		const std::string k = kv.substr(0, eq);
		const double v = std::atof(kv.c_str() + eq + 1);
		auto &f = board->tg().fit;
		if (k == "decay") f.decayDbPerSecAt63 = v;
		else if (k == "decaysteps") f.decayStepsPerDoubling = v;
		else if (k == "attack") f.attackMsAt64 = v;
		else if (k == "attacksteps") f.attackStepsPerDoubling = v;
		else if (k == "damp") f.dampMs = v;
		else if (k == "sweep") f.sweepMsAt63 = v;
		else if (k == "sweepsteps") f.sweepStepsPerDoubling = v;
		else if (k == "resonance") f.resonanceGain = v;
		else if (k == "lift") f.liftDb = v;
		else if (k == "liftframes") f.liftFrames = v;
		else if (k == "liftfall") f.liftFallFrames = v;
		else if (k == "mix") f.mixGain = v;
		else if (k == "levelstep") f.levelOctavesPerStep = v;
		else if (k == "interpolate") f.interpolate = v != 0;
		else std::fprintf(stderr, "unknown fit constant %s\n", k.c_str());
	}
	board->tg().soloWave = solo;
	if (!stateIn.empty()) {
		auto s = load(stateIn);
		if (!board->loadState(s.data(), s.size())) {
			std::fprintf(stderr, "bad state %s\n", stateIn.c_str());
			return 1;
		}
	} else {
		std::fill(board->ram().begin(), board->ram().end(), uint8_t(0xff));
		board->powerOn();
	}
	if (!wavOut.empty())
		r.wav.open(wavOut.c_str());
	std::vector<std::pair<int, int>> held;
	for (; i < argc; ++i) {
		auto t = split(argv[i]);
		const std::string &c = t[0];
		auto num = [&](size_t k, double d = 0) { return k < t.size() ? std::atof(t[k].c_str()) : d; };
		if (c == "run")
			r.run(num(1, 100));
		else if (c == "clocks")
			r.clocks = true;
		else if (c == "keys") {
			r.keys = true;
			r.keysFrom = r.frame;
			r.keyOnsSeen = r.b.tg().keyOns();
		}
		else if (c == "key") {
			board->setMatrix(int(num(1)), int(num(2)), true);
			r.run(num(3, 60));
			board->setMatrix(int(num(1)), int(num(2)), false);
			r.run(60);
		} else if (c == "hold") {
			board->setMatrix(int(num(1)), int(num(2)), true);
			held.push_back({int(num(1)), int(num(2))});
		} else if (c == "release") {
			for (auto [row, col] : held)
				board->setMatrix(row, col, false);
			held.clear();
		} else if (c == "pad") {
			board->setPad(int(num(1)), true, num(2, 1));
			r.run(num(3, 30));
			board->setPad(int(num(1)), false);
		} else if (c == "midi") {
			for (size_t k = 1; k < t.size(); ++k)
				board->midiIn(uint8_t(std::strtol(t[k].c_str(), nullptr, 16)));
		} else if (c == "data")
			board->setData(num(1));
		else if (c == "wheel")
			board->setWheel(num(1));
		else if (c == "sel")
			board->setSelector(int(num(1)));
		else if (c == "lcd") {
			r.lcd();
			std::printf("leds %d%d p5=%02x cursor=%d keyOns %u\n", board->led(0), board->led(1), board->port5(), board->lcd().cursor(), board->tg().keyOns());
		}
		else if (c == "lcdraw") {
			// the custom characters on screen and the CGRAM, for changes the text hides
			const auto &l = board->lcd();
			for (int line = 0; line < 2; ++line)
				for (int i = 0; i < kLcdColumns; ++i)
					if (l.ddram[line * 0x40 + i] < 0x10)
						std::printf("[%d,%d]=%d ", line, i, l.ddram[line * 0x40 + i]);
			uint32_t h = 2166136261u;
			for (uint8_t b : l.cgram)
				h = (h ^ b) * 16777619u;
			std::printf("cgram %08x\n", h);
		}
		else if (c == "power") {
			board->powerOn();
		} else if (c == "allclear") {
			std::fill(board->ram().begin(), board->ram().end(), uint8_t(0xff));
			board->setMatrix(2, 0, true);
			board->setMatrix(2, 6, true);
			board->powerOn();
			r.run(2500);
			board->setMatrix(2, 0, false);
			board->setMatrix(2, 6, false);
			r.run(300);
			board->setMatrix(4, 3, true);
			r.run(300);
			board->setMatrix(4, 3, false);
			r.run(3000);
		} else if (c == "ram" && t.size() > 1) { // ram:FILE writes the 32 KB SRAM
			std::ofstream f(t[1], std::ios::binary);
			f.write(reinterpret_cast<const char *>(board->ram().data()), std::streamsize(board->ram().size()));
		} else if (c == "tg") {
			for (int ch = 0; ch < Tg::kChannels; ++ch) {
				const auto &k = board->tg().channel(ch);
				std::printf("ch%2d eg%d env=%.3f pitch=%04x start=%04x fl=%02x ls=%06x end=%06x lvl=%02x pan=%02x/%02x as=%02x f=%02x%02x%02x%02x pg=%d ctl=%02x%02x%02x%02x cut=%04x>%04x r%02x egr=%02x %02x %02x %02x\n",
				            ch, k.egPhase, k.env, k.pitch, k.start, k.flags, k.loopStart, k.end, k.level, k.panL, k.panR,
				            k.assign[0], k.fMode[0], k.fMode[1], k.fMode[2], k.fMode[3], k.fPage, k.fCtl[0], k.fCtl[1], k.fCtl[2], k.fCtl[3], k.cutoff, k.cutoffTarget,
				            k.fRate, k.eg[0], k.eg[3], k.eg[1], k.eg[2]);
			}
		} else if (c == "p5trace") {
			// port 5 every ms for MS ms: runs of equal values
			const int ms = int(num(1, 1000));
			int last = -1, since = 0;
			for (int m = 0; m < ms; ++m) {
				r.run(1);
				const int v = board->port5() & 0x60;
				if (v != last) {
					if (last >= 0)
						std::printf("p5&60=%02x for %d ms\n", last, m - since);
					last = v;
					since = m;
				}
			}
			std::printf("p5&60=%02x for %d ms (end)\n", last, ms - since);
		} else if (c == "keymap") {
			std::vector<uint8_t> base;
			board->saveState(base);
			for (int row = 2; row < 7; ++row)
				for (int col = 0; col < 7; ++col) {
					board->loadState(base.data(), base.size());
					board->setMatrix(row, col, true);
					r.run(150);
					board->setMatrix(row, col, false);
					r.run(400);
					std::printf("%d:%d |%s|%s|\n", row, col, board->lcd().text(0).c_str(), board->lcd().text(1).c_str());
				}
			board->loadState(base.data(), base.size());
		} else {
			std::fprintf(stderr, "unknown command %s\n", c.c_str());
			return 1;
		}
	}
	r.wav.close();
	if (!stateOut.empty()) {
		std::vector<uint8_t> s;
		board->saveState(s);
		std::ofstream(stateOut, std::ios::binary).write(reinterpret_cast<const char *>(s.data()), std::streamsize(s.size()));
	}
	return 0;
}
