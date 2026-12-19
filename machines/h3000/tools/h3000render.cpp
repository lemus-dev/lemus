// Renders the whole unit (core/unit.h) from a ROM folder: the factory reinitialization, then a sine
// or a WAV through the program it loads (or program N, loaded from the keypad); prints the levels
// per second and writes the output.
//   h3000render [--program N] [--keys STEPS] [--gain dB] [--mono] ROMDIR seconds (sine:<Hz>,<dBFS> | in.wav) [out.wav] [rate]
//   h3000render --stages HZ...   each analog stage's response from the model's coefficients
//   h3000render --dac [--program N] ROMDIR seconds sine:<Hz>,<dBFS> out.txt   the board alone: the
//     A/D codes of the sine (dBFS of the converter's full scale) in, each D/A update out as
//     "period channel clk1 value" (the PELs' own output, before the D/A and analog models)
// --gain scales the WAV; --mono feeds its left channel to the left input only (a mono source into
// the left XLR, as the plugin takes a mono bus).
#include "../core/unit.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace h3000;

static std::vector<uint8_t> load(const std::filesystem::path &p)
{
	std::ifstream f(p, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

static std::vector<float> readWav(const char *path, int &channels)
{
	// 16-bit PCM or 32-bit float, any rate (taken as the render's)
	std::ifstream f(path, std::ios::binary);
	std::vector<char> d((std::istreambuf_iterator<char>(f)), {});
	channels = 1;
	int bits = 16, format = 1;
	size_t p = 12;
	std::vector<float> out;
	while (p + 8 <= d.size()) {
		uint32_t len;
		std::memcpy(&len, &d[p + 4], 4);
		if (!std::memcmp(&d[p], "fmt ", 4)) {
			uint16_t v;
			std::memcpy(&v, &d[p + 8], 2);
			format = v;
			std::memcpy(&v, &d[p + 10], 2);
			channels = v;
			std::memcpy(&v, &d[p + 22], 2);
			bits = v;
		} else if (!std::memcmp(&d[p], "data", 4)) {
			const size_t n = std::min<size_t>(len, d.size() - p - 8) / size_t(bits / 8);
			for (size_t i = 0; i < n; ++i) {
				if (format == 3) {
					float v;
					std::memcpy(&v, &d[p + 8 + 4 * i], 4);
					out.push_back(v);
				} else {
					int16_t v;
					std::memcpy(&v, &d[p + 8 + 2 * i], 2);
					out.push_back(v / 32768.0f);
				}
			}
			break;
		}
		p += 8 + len + (len & 1);
	}
	return out;
}

static const int kDigit[10] = {0 * 8 + 4, 3 * 8 + 0, 3 * 8 + 4, 3 * 8 + 1, 5 * 8 + 0, 5 * 8 + 4, 5 * 8 + 1, 4 * 8 + 0, 4 * 8 + 4, 4 * 8 + 1};
static constexpr int kEnt = 0 * 8 + 5;

static void press(Unit &u, int k)
{
	u.board().setKey(k, true);
	u.runSilent(0.12);
	u.board().setKey(k, false);
	u.runSilent(0.3);
}

static void loadProgram(Unit &u, int n)
{
	press(u, Board::kKeyProgram);
	for (const char c : std::to_string(n))
		press(u, kDigit[c - '0']);
	press(u, kEnt);
	u.runSilent(1.5);
}

// --keys: comma-separated steps, each printed with the LCD after it: PROGRAM, PARAMETER, FUNCTION,
// LEVELS, ENT, S1-S4 (the soft keys, left to right), a digit, or knob:N (counts, + clockwise)
static bool runKeys(Unit &u, const std::string &seq)
{
	size_t p = 0;
	while (p <= seq.size()) {
		const size_t q = std::min(seq.find(',', p), seq.size());
		const std::string k = seq.substr(p, q - p);
		p = q + 1;
		if (k.empty())
			continue;
		if (k.rfind("knob:", 0) == 0) {
			u.board().turnKnob(std::atoi(k.c_str() + 5));
			u.runSilent(0.5);
		} else if (k == "PROGRAM" || k == "PARAMETER" || k == "FUNCTION" || k == "LEVELS" || k == "ENT") {
			press(u, k == "PROGRAM" ? Board::kKeyProgram : k == "PARAMETER" ? Board::kKeyParameter : k == "FUNCTION" ? Board::kKeyFunction
			         : k == "LEVELS" ? Board::kKeyLevel : kEnt);
		} else if (k.size() == 2 && k[0] == 'S' && k[1] >= '1' && k[1] <= '4') {
			static const int soft[4] = {Board::kKeySoft1, Board::kKeySoft2, Board::kKeySoft3, Board::kKeySoft4};
			press(u, soft[k[1] - '1']);
		} else if (k.size() == 1 && k[0] >= '0' && k[0] <= '9') {
			press(u, kDigit[k[0] - '0']);
		} else {
			std::fprintf(stderr, "--keys: unknown step %s\n", k.c_str());
			return false;
		}
		std::printf("%-10s |%s|%s|\n", k.c_str(), u.board().lcd().text(0).c_str(), u.board().lcd().text(1).c_str());
	}
	u.runSilent(1.0);
	return true;
}

int main(int argc, char **argv)
{
	if (argc > 1 && std::strcmp(argv[1], "--stages") == 0) {
		// each modelled analog stage's response (tools/spice/suite.py): hz name dB degrees
		for (int i = 2; i < argc; ++i)
			for (const auto &r : Unit::stageResponses(std::atof(argv[i])))
				std::printf("%s %s %.6f %.6f\n", argv[i], r.name, r.db, r.deg);
		return 0;
	}
	bool dacDump = false;
	if (argc > 1 && std::strcmp(argv[1], "--dac") == 0) {
		dacDump = true;
		argv += 1, argc -= 1;
	}
	int program = -1;
	double gainDb = 0;
	bool mono = false;
	std::string keys;
	while (argc > 1 && std::strncmp(argv[1], "--", 2) == 0) {
		const std::string o = argv[1];
		if (o == "--program" && argc > 2) {
			program = std::atoi(argv[2]);
			argv += 2, argc -= 2;
		} else if (o == "--gain" && argc > 2) {
			gainDb = std::atof(argv[2]);
			argv += 2, argc -= 2;
		} else if (o == "--keys" && argc > 2) {
			keys = argv[2];
			argv += 2, argc -= 2;
		} else if (o == "--mono") {
			mono = true;
			argv += 1, argc -= 1;
		} else
			break;
	}
	if (argc < 4) {
		std::fprintf(stderr, "usage: h3000render [--program N] [--keys STEPS] [--gain dB] [--mono] ROMDIR seconds (sine:<Hz>,<dBFS> | in.wav) [out.wav] [rate]\n");
		return 2;
	}
	const std::filesystem::path dir = argv[1];
	const double seconds = std::atof(argv[2]);
	const std::string src = argv[3];
	const char *outPath = argc > 4 ? argv[4] : nullptr;
	const double rate = argc > 5 ? std::atof(argv[5]) : 44100.0;

	Board::Roms roms;
	roms.os = load(dir / "h3000se_216_rom1.bin");
	roms.app[0] = load(dir / "h3000se_216_rom2.bin");
	roms.app[1] = load(dir / "h3000se_216_rom3.bin");
	if (std::filesystem::exists(dir / "h3000se_216_sv.bin"))
		roms.app[2] = load(dir / "h3000se_216_sv.bin");
	Unit u(roms);
	u.reinitialize();
	if (program >= 0)
		loadProgram(u, program);
	if (!keys.empty() && !runKeys(u, keys))
		return 2;
	if (dacDump) {
		if (src.rfind("sine:", 0) != 0 || !outPath)
			return 2;
		const double f = std::atof(src.c_str() + 5), a = std::pow(10.0, std::atof(std::strchr(src.c_str(), ',') + 1) / 20);
		std::FILE *o = std::fopen(outPath, "w");
		const long periods = long(seconds * kSampleRate);
		for (long i = 0; i < periods; ++i) {
			const auto c = int16_t(std::lround(32767.0 * a * std::sin(2 * M_PI * f * double(i) / kSampleRate)));
			u.board().runSample(c, c);
			for (const auto &e : u.board().dacEvents())
				std::fprintf(o, "%ld %d %d %d\n", i, e.channel, e.clk1, int(e.value));
		}
		std::fclose(o);
		return 0;
	}
	u.prepare(rate);
	u.setIdleSleep(false);
	std::printf("LCD |%s|\n    |%s|\nfaders in %d/%d wet %d/%d dry %d/%d fb %d/%d relay %d latency %d fsel %d\n",
	            u.board().lcd().text(0).c_str(), u.board().lcd().text(1).c_str(), u.board().fader(2),
	            u.board().fader(4), u.board().fader(0x16), u.board().fader(3), u.board().fader(6), u.board().fader(0x13),
	            u.board().fader(5), u.board().fader(7), u.board().relay(), u.latency(), u.board().freqSelect());

	const long n = long(seconds * rate);
	std::vector<float> in(size_t(2 * n), 0.0f), out(size_t(2 * n));
	if (src.rfind("sine:", 0) == 0) {
		const double f = std::atof(src.c_str() + 5), a = std::pow(10.0, std::atof(std::strchr(src.c_str(), ',') + 1) / 20);
		for (long i = 0; i < n; ++i)
			in[size_t(2 * i)] = in[size_t(2 * i + 1)] = float(a * std::sin(2 * M_PI * f * double(i) / rate));
	} else {
		int ch = 1;
		const auto w = readWav(src.c_str(), ch);
		const float g = float(std::pow(10.0, gainDb / 20));
		for (long i = 0; i < n && size_t(i) * size_t(ch) < w.size(); ++i) {
			in[size_t(2 * i)] = g * w[size_t(i) * size_t(ch)];
			in[size_t(2 * i + 1)] = mono ? 0.0f : g * w[size_t(i) * size_t(ch) + (ch > 1 ? 1 : 0)];
		}
	}
	std::vector<float> l(256), r(256), ol(256), orr(256);
	for (long i = 0; i < n; i += 256) {
		const int k = int(std::min<long>(256, n - i));
		for (int j = 0; j < k; ++j) {
			l[size_t(j)] = in[size_t(2 * (i + j))];
			r[size_t(j)] = in[size_t(2 * (i + j) + 1)];
		}
		u.process(l.data(), r.data(), ol.data(), orr.data(), k);
		for (int j = 0; j < k; ++j) {
			out[size_t(2 * (i + j))] = ol[size_t(j)];
			out[size_t(2 * (i + j) + 1)] = orr[size_t(j)];
		}
	}
	for (long s = 0; s + long(rate) <= n; s += long(rate)) {
		double ei = 0, el = 0, er = 0;
		for (long i = s; i < s + long(rate); ++i) {
			ei += double(in[size_t(2 * i)]) * in[size_t(2 * i)];
			el += double(out[size_t(2 * i)]) * out[size_t(2 * i)];
			er += double(out[size_t(2 * i + 1)]) * out[size_t(2 * i + 1)];
		}
		auto db = [&](double e) { return 10 * std::log10(e / rate + 1e-30); };
		std::printf("%3ld s  in %6.1f  out L %6.1f  R %6.1f dBFS rms\n", s / long(rate), db(ei), db(el), db(er));
	}
	if (outPath) {
		std::ofstream f(outPath, std::ios::binary);
		auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
		auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
		const uint32_t bytes = uint32_t(out.size() * 4);
		f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16); u16(3); u16(2);
		u32(uint32_t(rate)); u32(uint32_t(rate) * 8); u16(8); u16(32); f.write("data", 4); u32(bytes);
		f.write(reinterpret_cast<const char *>(out.data()), std::streamsize(bytes));
	}
	return 0;
}
