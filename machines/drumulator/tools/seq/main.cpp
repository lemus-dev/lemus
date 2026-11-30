// drumulatorseq: runs the Drumulator headless from a script, logging what the display shows and
// writing MIX OUT (and the jacks) to WAV files. For mapping the firmware's I/O by running it and
// for scripted renders.
//
//   drumulatorseq ROMDIR SCRIPT [OUT.wav] [--rate HZ] [--jacks PREFIX] [--trace] [--factory]
// (--factory: start as a new instance does, warm, the memory cleared by POOF; else a power-on;
//  --tape WAV with it: the factory's segments loaded from that recording of the tape, core/tape.h)
//
// SCRIPT lines (seconds from power-on; # comments):
//   1.0 press RUN          (a key down, 50 ms, up; names below)
//   1.0 down PLAYA / 1.2 up PLAYA
//   1.0 slider 0.75        (0 bottom .. 1 top)
//   1.0 mix 0.8 / click 0.5
//   1.0 sound 6 15         (direct play: sound number, level)
//   1.0 midi 90 3C 64      (bytes into the MIDI IN board, hex)
//   1.0 gate A 1           (GATE A-D high or low)
//   1.0 foot 1 1           (footswitch 1 or 2 closed or open)
//   1.0 power off / on
//   0 trim 0 0.47           (a tom filter's IF trimmer, 0 low tom RT4, 1 mid/hi RT3: its wiper 0-1)
//   2.0 tape FILE.wav [CH [GAIN]]  (a recording, 16-bit PCM, channel CH (0) times GAIN (1; negative
//                            inverts), into CLK/CASS IN from here, squared up by the comparator; the
//                            unit loads it in cassette mode)
//   5.0 end
#include "drumulator/core/machine.h"
#include "drumulator/core/tape.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <array>
#include <cstdlib>
#include <vector>

using namespace drumulator;

namespace {

std::vector<uint8_t> readFile(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

const std::map<std::string, int> kKeys = {
	{"PLAYA", kPlayA}, {"PLAYB", kPlayB}, {"PLAYC", kPlayC}, {"PLAYD", kPlayD}, {"RUN", kRunStop},
	{"CASS", kCassette}, {"EXTCLK", kExtClock}, {"1", kClaveBass}, {"2", kCowSnare}, {"3", kClapRim},
	{"4", kHhoHiTom}, {"5", kHhcMidTom}, {"6", kRideLoTom}, {"7", kLoadMetTrig}, {"8", kSaveMem},
	{"SONGSEG", kSongSegment}, {"PERCDRUM", kPercDrums}, {"ACCENT", kAccent}, {"TEMPO", kTempo},
	{"LEVEL", kLevel}, {"SELECT", kSelectAuto}, {"REPEAT", kRepeatSwing}, {"END", kEndCopy},
	{"LT", kMeasLength}, {"GT", kSegLength}, {"INSERT", kInsertErase}, {"DELETE", kDeleteRecord},
	{"ENTER", kEnter}};

char segChar(uint8_t s)
{
	// bit 0 d, 2 c, 3 g, 4 b, 5 e, 6 a, 7 f (the firmware's font at 0x190E)
	const uint8_t v = s & 0xFD;
	static const std::map<uint8_t, char> m = {
		{0xF5, '0'}, {0x14, '1'}, {0x79, '2'}, {0x5D, '3'}, {0x9C, '4'}, {0xCD, '5'}, {0xED, '6'}, {0x54, '7'},
		{0xFD, '8'}, {0xDD, '9'}, {0xFC, 'A'}, {0xAD, 'b'}, {0xE1, 'C'}, {0x3D, 'd'}, {0xE9, 'E'}, {0xE8, 'F'},
		{0xE5, 'G'}, {0xBC, 'H'}, {0xA1, 'L'}, {0xF8, 'P'}, {0x28, 'r'}, {0xCD, 'S'}, {0x2D, 'o'}, {0x08, '-'},
		{0xB5, 'U'}, {0x35, 'u'}, {0x2C, 'n'}, {0xA9, 't'}, {0x01, '_'}, {0x00, ' '}, {0x9D, 'y'}, {0x29, 'c'},
		{0xF4, 'M'}, {0x3C, 'h'}, {0x24, 'i'}, {0xFF, '8'}, {0xE0, 'T'}, {0x25, 'u'}, {0xE5, 'G'}};
	const auto it = m.find(v);
	return it != m.end() ? it->second : '?';
}

std::string showDisplay(const Machine::Display &d)
{
	std::string s;
	for (int i = 0; i < 4; ++i) {
		s += segChar(d.digits[size_t(i)]);
		if (d.digits[size_t(i)] & 2)
			s += '.';
	}
	char buf[64];
	std::snprintf(buf, sizeof buf, " [%02X %02X %02X %02X] leds %02X", d.digits[0], d.digits[1], d.digits[2], d.digits[3], d.leds);
	return s + buf;
}

void writeWav(const std::string &path, const std::vector<float> &x, double rate)
{
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t bytes = uint32_t(x.size() * 4);
	f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16); u16(3); u16(1);
	u32(uint32_t(rate)); u32(uint32_t(rate) * 4); u16(4); u16(32); f.write("data", 4); u32(bytes);
	f.write(reinterpret_cast<const char *>(x.data()), std::streamsize(bytes));
}

// One channel of a 16-bit PCM WAV, -1..1, and its rate.
std::vector<float> readWav16(const std::string &path, int channel, double &rate)
{
	const auto b = readFile(path);
	auto u16 = [&](size_t o) { return uint32_t(b[o] | b[o + 1] << 8); };
	auto u32 = [&](size_t o) { return u16(o) | u16(o + 2) << 16; };
	std::vector<float> x;
	if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4))
		return x;
	int chans = 1, bits = 16;
	for (size_t o = 12; o + 8 <= b.size();) {
		const uint32_t len = u32(o + 4);
		if (!std::memcmp(b.data() + o, "fmt ", 4)) {
			chans = int(u16(o + 10));
			rate = u32(o + 12);
			bits = int(u16(o + 22));
		} else if (!std::memcmp(b.data() + o, "data", 4) && bits == 16) {
			const size_t frames = std::min<size_t>(len, b.size() - o - 8) / size_t(2 * chans);
			for (size_t i = 0; i < frames; ++i)
				x.push_back(float(int16_t(u16(o + 8 + (i * size_t(chans) + size_t(std::min(channel, chans - 1))) * 2))) / 32768.0f);
		}
		o += 8 + len + (len & 1);
	}
	return x;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 3) {
		std::cerr << "usage: drumulatorseq ROMDIR SCRIPT [OUT.wav] [--rate HZ] [--jacks PREFIX] [--os 830405] [--nv FILE] [--save-nv FILE]\n";
		return 2;
	}
	std::string romDir = argv[1], scriptPath = argv[2], outPath, jackPrefix, nvIn, nvOut, os = "v30", tapePath;
	double rate = 48000;
	bool trace = false, factory = false;
	for (int i = 3; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rate" && i + 1 < argc) rate = std::atof(argv[++i]);
		else if (a == "--jacks" && i + 1 < argc) jackPrefix = argv[++i];
		else if (a == "--os" && i + 1 < argc) os = argv[++i];
		else if (a == "--nv" && i + 1 < argc) nvIn = argv[++i];
		else if (a == "--save-nv" && i + 1 < argc) nvOut = argv[++i];
		else if (a == "--trace") trace = true;
		else if (a == "--factory") factory = true;
		else if (a == "--tape" && i + 1 < argc) tapePath = argv[++i];
		else outPath = a;
	}
	std::vector<uint8_t> program = os == "none" ? std::vector<uint8_t>{} :
		readFile(romDir + (os == "830405" ? "/drumulator_os_830405.12k" : "/drumulator_os_v3.00.12k"));
	std::vector<uint8_t> sound;
	for (const char *f : {"/32401.1e", "/32412.3e", "/32403.4e", "/32404.5e"}) {
		const auto r = readFile(romDir + f);
		sound.insert(sound.end(), r.begin(), r.end());
	}
	if (sound.size() != 65536) {
		std::cerr << "sound ROMs missing in " << romDir << "\n";
		return 1;
	}

	struct Ev {
		double t;
		std::string cmd;
		std::vector<std::string> args;
	};
	std::vector<Ev> evs;
	{
		std::ifstream f(scriptPath);
		std::string line;
		while (std::getline(f, line)) {
			if (auto h = line.find('#'); h != std::string::npos)
				line.resize(h);
			std::istringstream ss(line);
			Ev e;
			if (!(ss >> e.t >> e.cmd))
				continue;
			std::string a;
			while (ss >> a)
				e.args.push_back(a);
			if (e.cmd == "press") {
				evs.push_back({e.t, "down", e.args});
				evs.push_back({e.t + 0.08, "up", e.args});
			} else
				evs.push_back(e);
		}
	}
	std::stable_sort(evs.begin(), evs.end(), [](const Ev &a, const Ev &b) { return a.t < b.t; });
	double end = 5;
	for (const auto &e : evs)
		if (e.cmd == "end")
			end = e.t;

	Machine m;
	m.load(program, sound);
	if (!nvIn.empty())
		m.setNvRam(readFile(nvIn));
	m.prepare(rate);
	if (factory)
		m.loadState(Machine::factoryState(program, sound, tapePath.empty() ? std::vector<bool>{} : tape::halves(readFile(tapePath))));
	else
		m.powerOn();

	const int n = int(end * rate);
	std::vector<float> mix(static_cast<size_t>(n));
	std::vector<std::vector<float>> jacks(kJacks, std::vector<float>(jackPrefix.empty() ? 0 : size_t(n)));
	size_t ev = 0;
	std::string last;
	std::vector<float> tape;
	double tapeRate = 44100, tapeStart = 0, tapeGain = 1;
	bool tapeHigh = false;
	const int block = int(rate / 1000); // 1 ms
	for (int i = 0; i < n; i += block) {
		const double t = i / rate;
		while (ev < evs.size() && evs[ev].t <= t) {
			const Ev &e = evs[ev++];
			auto arg = [&](size_t k) { return k < e.args.size() ? e.args[k] : std::string(); };
			if (e.cmd == "down" || e.cmd == "up") {
				const auto k = kKeys.find(arg(0));
				if (k == kKeys.end())
					std::cerr << "unknown key " << arg(0) << "\n";
				else
					m.setKey(k->second, e.cmd == "down");
			} else if (e.cmd == "slider") m.setSlider(std::atof(arg(0).c_str()));
			else if (e.cmd == "mix") m.setMixVolume(std::atof(arg(0).c_str()));
			else if (e.cmd == "click") m.setClickVolume(std::atof(arg(0).c_str()));
			else if (e.cmd == "sound") m.playSound(std::atoi(arg(0).c_str()), std::atoi(arg(1).c_str()));
			else if (e.cmd == "midi") for (const auto &b : e.args) m.midiByte(uint8_t(std::stoi(b, nullptr, 16)));
			else if (e.cmd == "gate") m.setGate(arg(0)[0] - 'A', arg(1) == "1");
			else if (e.cmd == "foot") m.setFootswitch(std::atoi(arg(0).c_str()) - 1, arg(1) == "1");
			else if (e.cmd == "power") { if (arg(0) == "off") m.powerOff(); else m.powerOn(); }
			else if (e.cmd == "trim") m.analog().setTomTrim(std::atoi(arg(0).c_str()), std::atof(arg(1).c_str()));
			else if (e.cmd == "tape") {
				tape = readWav16(arg(0), std::atoi(arg(1).c_str()), tapeRate);
				tapeStart = e.t;
				tapeGain = e.args.size() > 2 ? std::atof(arg(2).c_str()) : 1.0;
				if (tape.empty())
					std::cerr << "no 16-bit PCM in " << arg(0) << "\n";
			}
		}
		const int len = std::min(block, n - i);
		float *jp[kJacks];
		for (int j = 0; j < kJacks; ++j)
			jp[j] = jackPrefix.empty() ? nullptr : jacks[size_t(j)].data() + i;
		if (tape.empty())
			m.render(mix.data() + i, jp, len);
		else
			for (int k = 0; k < len; ++k) {
				// the comparator, a little hysteresis about 0 V
				const size_t at = size_t(std::max(0.0, ((i + k) / rate - tapeStart) * tapeRate));
				const float v = at < tape.size() ? float(tapeGain) * tape[at] : 0.0f;
				if (tapeHigh ? v < -0.02f : v > 0.02f)
					tapeHigh = !tapeHigh;
				m.board().setSyncIn(tapeHigh);
				float *jk[kJacks];
				for (int j = 0; j < kJacks; ++j)
					jk[j] = jp[j] ? jp[j] + k : nullptr;
				m.render(mix.data() + i + k, jk, 1);
			}
		if (trace) {
			// a sound started: a channel's size went from done to counting, or back to a start while it played
			static std::array<uint16_t, 8> lastSize{};
			for (int c = 0; c < 8; ++c) {
				const uint16_t sz = m.board().reg(2 * c), loc = m.board().reg(2 * c + 1);
				if (sz != 0 && sz != 0xFFFF && (lastSize[size_t(c)] == 0 || sz < lastSize[size_t(c)])) { // counts up to 0: a drop is a restart (FFFF: the firmware clearing it first)
					int snd = -1;
					for (int k = 0; k < 12; ++k)
						if (m.board().sounds()[size_t(k)].channel == c && std::abs(int(loc) - int(m.board().sounds()[size_t(k)].start)) < 64)
							snd = k;
					std::printf("%8.3f  start ch%d sound %2d level %2d (loc %04X size %04X)\n", t, c, snd, m.board().levelRam(c), loc, sz);
				}
				lastSize[size_t(c)] = sz;
			}
		}
		const std::string d = showDisplay(m.display());
		if (d != last) {
			std::printf("%8.3f  %s%s\n", t, d.c_str(), m.asleep() ? "  (asleep)" : "");
			last = d;
		}
	}
	float peak = 0;
	for (float v : mix)
		peak = std::max(peak, std::fabs(v));
	std::printf("peak %.4f (%.1f dBFS)\n", peak, 20 * std::log10(peak + 1e-12));
	if (!outPath.empty())
		writeWav(outPath, mix, rate);
	if (!jackPrefix.empty()) {
		const char *names[kJacks] = {"lotom", "midhitom", "clavecowbell", "claps", "ride", "hihat", "snarerim", "bass", "click"};
		for (int j = 0; j < kJacks; ++j)
			writeWav(jackPrefix + names[j] + ".wav", jacks[size_t(j)], rate);
	}
	if (!nvOut.empty()) {
		const auto nv = m.nvRam();
		std::ofstream(nvOut, std::ios::binary).write(reinterpret_cast<const char *>(nv.data()), std::streamsize(nv.size()));
	}
	return 0;
}
