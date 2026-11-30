// hr16seq: runs the HR-16 headless from a script, logging the LCD and the LEDs and writing the
// outputs to WAV files. For mapping the firmware's I/O by running it and for scripted renders.
//
//   hr16seq [--model hr16|hr16b] [--fw 200|109|107|106] [--roms DIR] SCRIPT [OUT.wav] [--rate HZ]
//           [--native] [--out2 OUT2.wav] [--io] [--cmds] [--state FILE]
// (--native: the analog stage's own rate, 187.5 kHz, no resampler; --io: every write below 8000h;
//  --cmds: every DM3AG command; --state FILE: start from a saved whole-unit state; the script's
//  "save FILE" writes one)
//
// SCRIPT lines (seconds from power-on; # comments; "-" reads the script from the arguments after it,
// a line per argument):
//   1.0 press PLAY         (a key down 60 ms, up; names below)
//   1.0 down PLAY / 1.2 up PLAY
//   1.0 pad KICK 0.8       (a pad hit, 25 ms, velocity 0-1; or "pad 1 0.8": pads 1-16 as the panel
//                           numbers them)
//   1.0 slider 0.75        (the data slider, 0 bottom .. 1 top)
//   1.0 volume 0.8         (OUT 1's VOLUME)
//   1.0 midi 99 24 64      (bytes into MIDI IN, hex)
//   1.0 foot 1             (the START/STOP footswitch closed (1) or open (0))
//   1.0 power off / on
//   1.0 voice 39AE0 16 0F 3  (a DM3AG command straight to the chip: address, tune, level, pan)
//   1.0 lcd                (print the LCD now)
//   1.0 save FILE          (the whole unit's state)
//   5.0 end
#include "hr16/core/machine.h"
#include "hr16/tools/romdir.h"

#include <array>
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

using namespace hr16;

namespace {

const std::map<std::string, int> kKeys = {
	{"COPY", kCopy}, {"OFFSET", kOffset}, {"SWING", kSwing}, {"QUANT", kQuant}, {"LENGTH", kLength}, {"PATT", kPatt},
	{"MIDI", kMidiUtil}, {"TEMPO", kTempo}, {"DELETE", kDelete}, {"INSERT", kInsert}, {"SONG", kSong}, {"1", kNum1},
	{"2", kNum2}, {"3", kNum3}, {"4", kNum4}, {"5", kNum5}, {"ERASE", kErase}, {"TAPE", kTape}, {"FILL", kFill},
	{"6", kNum6}, {"7", kNum7}, {"8", kNum8}, {"9", kNum9}, {"0", kNum0}, {"PLAY", kPlay}, {"STOP", kStop},
	{"RECORD", kRecord}, {"MINUS", kMinus}, {"PLUS", kPlus}, {"VOICE", kVoice}, {"TUNE", kTune}, {"MIX", kMix}};

const std::map<std::string, int> kPads = {
	{"KICK", kKick}, {"SNARE", kSnare}, {"CLOSED", kClosedHat}, {"MIDHAT", kMidHat}, {"OPEN", kOpenHat},
	{"CLAPS", kClaps}, {"PERC3", kPerc3}, {"PERC4", kPerc4}, {"TOM1", kTom1}, {"TOM2", kTom2}, {"TOM3", kTom3},
	{"TOM4", kTom4}, {"RIDE", kRide}, {"CRASH", kCrash}, {"PERC1", kPerc1}, {"PERC2", kPerc2}};

void writeWav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, int rate)
{
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t n = uint32_t(l.size());
	f.write("RIFF", 4);
	u32(36 + n * 8);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3); // float
	u16(2);
	u32(uint32_t(rate));
	u32(uint32_t(rate) * 8);
	u16(8);
	u16(32);
	f.write("data", 4);
	u32(n * 8);
	for (uint32_t i = 0; i < n; ++i) {
		f.write(reinterpret_cast<const char *>(&l[i]), 4);
		f.write(reinterpret_cast<const char *>(&r[i]), 4);
	}
}

std::string ledString(const Board &b)
{
	static const char *names[] = {"PATT/SONG", "PLAY", "RECORD", "VOICE", "TUNE", "MIX", "TEMPO", "MIDI"};
	std::string s = b.ledLit(kLedPattSong) ? "PATT" : "SONG";
	for (int i = 1; i < 8; ++i)
		if (b.ledLit(i))
			s += std::string(" ") + names[i];
	return s;
}

struct Event {
	double t;
	std::vector<std::string> w;
};

} // namespace

int main(int argc, char **argv)
{
	std::string model = "hr16", fw = "200", romDir, script, out, out2, stateFile;
	double rate = 48000;
	bool native = false, io = false, cmds = false;
	std::vector<std::string> inlineScript;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--model" && i + 1 < argc)
			model = argv[++i];
		else if (a == "--fw" && i + 1 < argc)
			fw = argv[++i];
		else if (a == "--roms" && i + 1 < argc)
			romDir = argv[++i];
		else if (a == "--rate" && i + 1 < argc)
			rate = std::atof(argv[++i]);
		else if (a == "--out2" && i + 1 < argc)
			out2 = argv[++i];
		else if (a == "--state" && i + 1 < argc)
			stateFile = argv[++i];
		else if (a == "--native")
			native = true;
		else if (a == "--io")
			io = true;
		else if (a == "--cmds")
			cmds = true;
		else if (a == "-") {
			for (++i; i < argc; ++i)
				inlineScript.push_back(argv[i]);
		} else if (script.empty())
			script = a;
		else
			out = a;
	}
	if (romDir.empty())
		romDir = tools::defaultRomDir(model);
	const auto roms = tools::loadRoms(romDir, model, fw);
	if (!roms.complete()) {
		std::fprintf(stderr, "hr16seq: the %s ROMs aren't all in %s\n", model.c_str(), romDir.c_str());
		return 1;
	}
	std::vector<std::string> lines = inlineScript;
	if (!script.empty() && script != "-") {
		std::ifstream f(script);
		for (std::string l; std::getline(f, l);)
			lines.push_back(l);
	}
	std::vector<Event> events;
	for (auto l : lines) {
		if (const auto h = l.find('#'); h != std::string::npos)
			l.resize(h);
		std::istringstream ss(l);
		Event e{};
		if (!(ss >> e.t))
			continue;
		for (std::string w; ss >> w;)
			e.w.push_back(w);
		if (!e.w.empty())
			events.push_back(e);
	}

	Machine m(roms.program, roms.sound);
	m.prepare(rate);
	if (!stateFile.empty() && !m.loadState(tools::loadFile(stateFile))) {
		std::fprintf(stderr, "hr16seq: %s isn't a state of this build\n", stateFile.c_str());
		return 1;
	}
	std::printf("firmware %s\n", Board::firmwareVersion([&] {
		            std::vector<uint8_t> r = roms.program;
		            Board::prepareRom(r);
		            return r;
	            }()).c_str());
	m.board().logIo = io;
	std::vector<std::array<uint8_t, 5>> cmdLog;
	if (cmds)
		m.board().dm3ag().commandLog = &cmdLog;

	const double outRate = native ? Machine::kNativeRate : rate;
	std::vector<float> l1, r1, l2, r2;
	std::string lastLcd, lastLed;
	struct Release {
		double t;
		int key, pad;
	};
	std::vector<Release> releases;
	double t = 0, end = events.empty() ? 1.0 : events.back().t;
	size_t next = 0;
	auto showLcd = [&](bool force) {
		const auto &lcd = m.board().lcd();
		const std::string s = "|" + lcd.text(0) + "|" + lcd.text(1) + "|";
		const std::string led = ledString(m.board());
		if (force || s != lastLcd || led != lastLed)
			std::printf("%8.3f %s  %s%s\n", t, s.c_str(), led.c_str(), lcd.displayOn ? "" : " (dark)");
		lastLcd = s;
		lastLed = led;
	};
	const int block = native ? 4 : std::max(1, int(outRate / 1000));
	std::vector<float> buf[4];
	for (auto &b : buf)
		b.resize(size_t(block));
	while (t < end + 1e-9) {
		while (next < events.size() && events[next].t <= t + 1e-9) {
			const auto &w = events[next].w;
			const std::string &c = w[0];
			auto arg = [&](size_t i) { return i < w.size() ? w[i] : std::string(); };
			if (c == "press" || c == "down" || c == "up") {
				const auto it = kKeys.find(arg(1));
				if (it == kKeys.end())
					std::fprintf(stderr, "hr16seq: no key %s\n", arg(1).c_str());
				else {
					m.board().setKey(it->second, c != "up");
					if (c == "press")
						releases.push_back({t + 0.06, it->second, -1});
				}
			} else if (c == "pad") {
				int p = -1;
				if (const auto it = kPads.find(arg(1)); it != kPads.end())
					p = it->second;
				else if (const int n = std::atoi(arg(1).c_str()); n >= 1 && n <= 16)
					p = n - 1;
				const double v = w.size() > 2 ? std::atof(arg(2).c_str()) : 1.0;
				if (p >= 0) {
					m.board().setPad(p, true, v);
					releases.push_back({t + 0.025, -1, p});
				}
			} else if (c == "voice") { // voice ADDR(hex) [TUNE LEVEL(hex) PAN VOICE]: a DM3AG command, OUT 1
				const uint32_t a = uint32_t(std::strtol(arg(1).c_str(), nullptr, 16));
				const int tune = w.size() > 2 ? std::atoi(arg(2).c_str()) : 16, pan = w.size() > 4 ? std::atoi(arg(4).c_str()) : 3;
				const int lvl = w.size() > 3 ? int(std::strtol(arg(3).c_str(), nullptr, 16)) : 0x0f, v = w.size() > 5 ? std::atoi(arg(5).c_str()) : 15;
				const uint8_t cmd[5] = {uint8_t(a >> 12), uint8_t(a >> 4), uint8_t(tune), uint8_t(lvl), uint8_t((pan << 5) | 0x10 | v)};
				m.board().dm3ag().command(cmd);
				m.wake();
			} else if (c == "matrix") // matrix COLUMN ROW 0|1 (tools)
				m.board().setMatrix(std::atoi(arg(1).c_str()), std::atoi(arg(2).c_str()), arg(3) == "1");
			else if (c == "slider")
				m.board().setSlider(std::atof(arg(1).c_str()));
			else if (c == "volume")
				m.setVolume(std::atof(arg(1).c_str()));
			else if (c == "midi") {
				for (size_t i = 1; i < w.size(); ++i)
					m.board().midiIn(uint8_t(std::strtol(w[i].c_str(), nullptr, 16)));
				m.wake();
			} else if (c == "loop") { // loop midi|tape on|off: the self test's cables
				if (arg(1) == "midi")
					m.board().midiLoop = arg(2) != "off";
				else
					m.board().tapeLoop = arg(2) == "off" ? 0 : arg(2) == "inv" ? 2 : 1;
			} else if (c == "foot")
				m.board().setFootswitch(arg(1) == "1");
			else if (c == "power") {
				if (arg(1) == "off")
					m.powerOff();
				else
					m.powerOn();
			} else if (c == "lcd")
				showLcd(true);
			else if (c == "save") {
				const auto s = m.saveState();
				std::ofstream(arg(1), std::ios::binary).write(reinterpret_cast<const char *>(s.data()), std::streamsize(s.size()));
			}
			++next;
		}
		for (size_t i = 0; i < releases.size();) {
			if (releases[i].t <= t + 1e-9) {
				if (releases[i].key >= 0)
					m.board().setKey(releases[i].key, false);
				else
					m.board().setPad(releases[i].pad, false);
				releases.erase(releases.begin() + std::ptrdiff_t(i));
			} else
				++i;
		}
		float *o[4] = {buf[0].data(), buf[1].data(), buf[2].data(), buf[3].data()};
		int n = block;
		if (native)
			m.renderNative(o, 1), n = 4;
		else
			m.render(o, block);
		if (!out.empty()) {
			l1.insert(l1.end(), buf[0].begin(), buf[0].begin() + n);
			r1.insert(r1.end(), buf[1].begin(), buf[1].begin() + n);
		}
		if (!out2.empty()) {
			l2.insert(l2.end(), buf[2].begin(), buf[2].begin() + n);
			r2.insert(r2.end(), buf[3].begin(), buf[3].begin() + n);
		}
		t += n / outRate;
		showLcd(false);
		if (io)
			for (const auto &e : m.board().takeIoLog())
				std::printf("%8.3f io %04X <- %02X\n", t, e.addr, e.data);
		for (const auto &c : cmdLog) {
			const uint8_t *k = c.data();
			std::printf("%8.4f cmd %02X %02X %02X %02X %02X  voice %d addr %05X tune %d level %02X pan %d out %d\n", t, k[0], k[1], k[2],
			            k[3], k[4], k[4] & 15, (k[0] << 12) | (k[1] << 4), k[2] & 31, k[3], k[4] >> 5, (k[4] & 0x10) ? 1 : 2);
		}
		cmdLog.clear();
		for (const uint8_t b : m.board().takeMidiOut())
			std::printf("%8.3f midi out %02X\n", t, b);
	}
	if (!out.empty())
		writeWav(out, l1, r1, int(std::lround(outRate)));
	if (!out2.empty())
		writeWav(out2, l2, r2, int(std::lround(outRate)));
	return 0;
}
