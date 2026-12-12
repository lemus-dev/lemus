// The QuadraVerb 2's board headless: boots firmware 2.01, presses keys, turns the data wheel, and
// renders a WAV through DSP1 at 48 kHz.
//
//   qv2run ROM [-s seconds] [-k time:key[:hold]]... [-w time:detents]... [-p time]...
//          [--preset n] [-m time:hexbytes]... [--lcd] [--prog] [--load ram.bin] [--save ram.bin]
//          [-i in.wav] [-o out.wav] [--tail seconds] [--gain dB]
//
// -k presses key k (core/board.h, Board::Key) at `time` for `hold` seconds (0.15); -w turns the
// wheel by `detents` (negative: down), one every 30 ms from `time`; -p pushes the wheel (0.15 s).
// --preset n: from the boot program, n detents up from 1.5 s, then push (deferred selection).
// -m sends MIDI bytes. The script runs -s seconds (or to its last event + 1 s). --lcd logs the LCD
// as it changes; --prog prints the running program and the LFO registers at the end. -i/-o render
// a WAV (48 kHz, mono or stereo, 16/24-bit or float) after the script, plus --tail seconds of
// silence (2 by default); --gain scales the input. --load/--save: the SRAM (both chips, 64 KB).
#include "qv2/core/board.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace qv2;

namespace {

struct Event {
	double at;
	int kind; // 0 key down, 1 key up, 2 wheel up, 3 wheel down, 4 push down, 5 push up, 6 midi
	int arg;
	std::vector<uint8_t> bytes;
};

bool readFile(const char *path, std::vector<uint8_t> &out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f)
		return false;
	out.assign(std::istreambuf_iterator<char>(f), {});
	return true;
}

uint32_t le32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }

// left and right as floats, full scale 1
bool readWav(const char *path, std::vector<float> &l, std::vector<float> &r, int &rate)
{
	std::vector<uint8_t> d;
	if (!readFile(path, d) || d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) != 0)
		return false;
	size_t p = 12;
	int channels = 0, bits = 0, format = 0;
	while (p + 8 <= d.size()) {
		const uint32_t len = le32(&d[p + 4]);
		if (std::memcmp(&d[p], "fmt ", 4) == 0) {
			format = le16(&d[p + 8]);
			channels = le16(&d[p + 10]);
			rate = int(le32(&d[p + 12]));
			bits = le16(&d[p + 22]);
			if (format == 0xfffe)
				format = le16(&d[p + 32]);
		} else if (std::memcmp(&d[p], "data", 4) == 0 && channels > 0) {
			const int bytes = bits / 8;
			const size_t frames = std::min<size_t>(len, d.size() - p - 8) / size_t(bytes * channels);
			for (size_t i = 0; i < frames; ++i) {
				float v[2] = {0, 0};
				for (int c = 0; c < channels && c < 2; ++c) {
					const uint8_t *s = &d[p + 8 + (i * size_t(channels) + size_t(c)) * size_t(bytes)];
					if (format == 3 && bits == 32) {
						float f;
						std::memcpy(&f, s, 4);
						v[c] = f;
					} else if (bits == 16)
						v[c] = float(int16_t(le16(s))) / 32768.0f;
					else if (bits == 24)
						v[c] = float(int32_t(uint32_t(s[0]) << 8 | uint32_t(s[1]) << 16 | uint32_t(s[2]) << 24) >> 8) / 8388608.0f;
					else if (bits == 32)
						v[c] = float(int32_t(le32(s))) / 2147483648.0f;
				}
				l.push_back(v[0]);
				r.push_back(channels > 1 ? v[1] : v[0]);
			}
			return true;
		}
		p += 8 + len + (len & 1);
	}
	return false;
}

void writeWav24(const char *path, const std::vector<int32_t> &l, const std::vector<int32_t> &r, int rate)
{
	std::ofstream f(path, std::ios::binary);
	const uint32_t frames = uint32_t(l.size()), data = frames * 6;
	auto u32 = [&](uint32_t v) { f.put(char(v)).put(char(v >> 8)).put(char(v >> 16)).put(char(v >> 24)); };
	auto u16 = [&](uint16_t v) { f.put(char(v)).put(char(v >> 8)); };
	f.write("RIFF", 4);
	u32(36 + data);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(1);
	u16(2);
	u32(uint32_t(rate));
	u32(uint32_t(rate) * 6);
	u16(6);
	u16(24);
	f.write("data", 4);
	u32(data);
	for (uint32_t i = 0; i < frames; ++i)
		for (const int32_t v18 : {l[i], r[i]}) {
			const int32_t v = v18 * 64; // 18-bit code to 24 bits
			f.put(char(v)).put(char(v >> 8)).put(char(v >> 16));
		}
}

void printProgram(Board &b)
{
	Dsp1 &d = b.dsp();
	for (int i = 0; i < Dsp1::kWords; ++i)
		if (d.word(i))
			std::printf("%3d %08X\n", i, d.word(i));
	for (int n = 0; n < 4; ++n)
		std::printf("LFO%d rate %04X depth %04X%s\n", n, d.lfoRate(n), d.lfoDepth(n), ((d.lfoRampMask() >> n) & 1) ? " ramp" : "");
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: qv2run ROM [-s seconds] [-k t:key[:hold]] [-w t:detents] [-p t] [--preset n] [-m t:hex] [--lcd] [--prog] [-i in.wav -o out.wav] [--tail s] [--gain dB] [--load f] [--save f]\n");
		return 1;
	}
	std::vector<uint8_t> rom;
	if (!readFile(argv[1], rom) || !Board::checkRom(rom)) {
		std::fprintf(stderr, "qv2run: %s is not a QuadraVerb 2 firmware image\n", argv[1]);
		return 1;
	}
	double seconds = -1, tail = 2, gainDb = 0;
	bool logLcd = false, prog = false, raw = false;
	const char *inPath = nullptr, *outPath = nullptr, *loadPath = nullptr, *savePath = nullptr;
	std::vector<Event> ev;
	auto addWheel = [&](double t, int n) {
		for (int i = 0; i < std::abs(n); ++i)
			ev.push_back({t + 0.03 * i, n > 0 ? 2 : 3, 0, {}});
	};
	auto addPush = [&](double t) {
		ev.push_back({t, 4, 0, {}});
		ev.push_back({t + 0.15, 5, 0, {}});
	};
	for (int i = 2; i < argc; ++i) {
		const std::string a = argv[i];
		auto next = [&]() -> const char * { return i + 1 < argc ? argv[++i] : ""; };
		if (a == "-s")
			seconds = std::atof(next());
		else if (a == "-k") {
			double t = 0, hold = 0.15;
			int k = 0;
			if (std::sscanf(next(), "%lf:%d:%lf", &t, &k, &hold) >= 2) {
				ev.push_back({t, 0, k, {}});
				ev.push_back({t + hold, 1, k, {}});
			}
		} else if (a == "-w") {
			double t = 0;
			int n = 0;
			if (std::sscanf(next(), "%lf:%d", &t, &n) == 2)
				addWheel(t, n);
		} else if (a == "-p")
			addPush(std::atof(next()));
		else if (a == "--preset") {
			const int n = std::atoi(next());
			addWheel(1.5, n);
			addPush(1.5 + 0.03 * n + 0.3);
		} else if (a == "-m") {
			const std::string s = next();
			const size_t c = s.find(':');
			Event e{std::atof(s.substr(0, c).c_str()), 6, 0, {}};
			for (size_t j = c + 1; j + 1 < s.size(); j += 2)
				e.bytes.push_back(uint8_t(std::strtol(s.substr(j, 2).c_str(), nullptr, 16)));
			ev.push_back(e);
		} else if (a == "--lcd")
			logLcd = true;
		else if (a == "--prog")
			prog = true;
		else if (a == "--raw")
			raw = true;
		else if (a == "-i")
			inPath = next();
		else if (a == "-o")
			outPath = next();
		else if (a == "--tail")
			tail = std::atof(next());
		else if (a == "--gain")
			gainDb = std::atof(next());
		else if (a == "--load")
			loadPath = next();
		else if (a == "--save")
			savePath = next();
	}
	std::sort(ev.begin(), ev.end(), [](const Event &x, const Event &y) { return x.at < y.at; });
	if (seconds < 0)
		seconds = ev.empty() ? 2.0 : ev.back().at + 1.0;

	Board board(rom);
	if (loadPath) {
		std::vector<uint8_t> ram;
		if (readFile(loadPath, ram) && ram.size() == kRamSize)
			std::copy(ram.begin(), ram.end(), board.ram().begin());
		board.powerOn();
	}
	std::string lastLcd;
	size_t next = 0;
	const int scriptSamples = int(seconds * kSampleRate);
	int32_t l = 0, r = 0;
	for (int n = 0; n < scriptSamples; ++n) {
		const double t = n / kSampleRate;
		while (next < ev.size() && ev[next].at <= t) {
			const Event &e = ev[next++];
			switch (e.kind) {
			case 0: board.setKey(e.arg, true); break;
			case 1: board.setKey(e.arg, false); break;
			case 2: board.turnWheel(1); break;
			case 3: board.turnWheel(-1); break;
			case 4: board.setWheelPush(true); break;
			case 5: board.setWheelPush(false); break;
			case 6:
				for (uint8_t byte : e.bytes)
					board.midiIn(byte);
				break;
			}
		}
		board.runSample(0, 0, l, r);
		if (logLcd && (n % 480) == 0) {
			char led[32];
			std::snprintf(led, sizeof led, " U10 %02X U11 %02X U25 %02X", board.latch(0), board.latch(1), board.latch(3));
			const std::string s = board.lcd().text(0) + "|" + board.lcd().text(1) + led;
			if (s != lastLcd) {
				std::printf("%7.3f [%s]\n", t, s.c_str());
				lastLcd = s;
			}
		}
	}
	if (inPath) {
		std::vector<float> inL, inR;
		int rate = 0;
		if (!readWav(inPath, inL, inR, rate)) {
			std::fprintf(stderr, "qv2run: can't read %s\n", inPath);
			return 1;
		}
		if (rate != 48000)
			std::fprintf(stderr, "qv2run: %s is %d Hz, played at 48 kHz\n", inPath, rate);
		const float g = float(std::pow(10.0, gainDb / 20.0));
		const size_t total = inL.size() + size_t(tail * kSampleRate);
		int lastMeter = -1;
		std::vector<int32_t> outL(total), outR(total);
		for (size_t i = 0; i < total; ++i) {
			auto code = [&](const std::vector<float> &v) {
				const double x = i < v.size() ? double(v[i]) * g : 0.0;
				return int32_t(std::clamp(std::floor(x * 131072.0), -131072.0, 131071.0));
			};
			board.runSample(code(inL), code(inR), outL[i], outR[i]);
			if (logLcd && i % 480 == 0 && board.latch(3) != lastMeter) {
				lastMeter = board.latch(3);
				std::printf("%7.3f render: U25 %02X\n", double(i) / kSampleRate, lastMeter);
			}
		}
		if (outPath)
			writeWav24(outPath, outL, outR, 48000);
		std::printf("rendered %zu samples, DSP overflow %s\n", total, board.dsp().overflow ? "yes" : "no");
	}
	if (logLcd)
		std::printf("LCD [%s|%s]\n", board.lcd().text(0).c_str(), board.lcd().text(1).c_str());
	if (prog)
		printProgram(board);
	if (raw) {
		std::printf("DDRAM 40-67:");
		for (int i = 0x40; i < 0x68; ++i)
			std::printf(" %02X", board.lcd().ddram[i]);
		std::printf("\nCGRAM:");
		for (int i = 0; i < 64; ++i)
			std::printf("%s%02X", (i % 8) ? " " : " | ", board.lcd().cgram[i]);
		std::printf("\n");
	}
	if (savePath) {
		std::ofstream f(savePath, std::ios::binary);
		f.write(reinterpret_cast<const char *>(board.ram().data()), std::streamsize(board.ram().size()));
	}
	return 0;
}
