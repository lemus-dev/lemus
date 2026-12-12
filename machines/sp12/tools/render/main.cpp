// The unit headless to WAV: a new unit (memory cleared by the firmware), then a script of pad
// hits, keys, sliders and MIDI. Usage:
//   sp12render out.wav [--rate 48000] [--seconds 4] [--channels] [--script "t:p<n>:<force> t:k<key>:<0|1> t:s<n>:<v> t:m<hex>"]
// p<n>: play button n (0-7) pressed at t for 50 ms with force 0-1. --channels also writes
// out-ch1.wav ... out-ch8.wav.
#include "sp12/core/unit.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> load(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

void writeWav(const std::string &path, const std::vector<float> &x, int rate)
{
	FILE *f = std::fopen(path.c_str(), "wb");
	if (!f)
		return;
	const uint32_t data = uint32_t(x.size() * 4);
	auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
	auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
	std::fwrite("RIFF", 1, 4, f);
	u32(36 + data);
	std::fwrite("WAVEfmt ", 1, 8, f);
	u32(16);
	u16(3);
	u16(1);
	u32(uint32_t(rate));
	u32(uint32_t(rate * 4));
	u16(4);
	u16(32);
	std::fwrite("data", 1, 4, f);
	u32(data);
	std::fwrite(x.data(), 4, x.size(), f);
	std::fclose(f);
}

struct Event {
	double t;
	char kind;
	int index;
	double value;
	std::vector<uint8_t> bytes;
};

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: %s out.wav [--rate R] [--seconds S] [--channels] [--script ...]\n", argv[0]);
		return 2;
	}
	const std::string outPath = argv[1];
	int rate = 48000;
	double seconds = 4;
	bool channels = false;
	double sineHz = 0, sineAmp = 0, sineFrom = 0, sineTo = 0;
	double rest[2] = {0, 0}; // --rest1/--rest2 HZ: a dynamic filter's rest pole in place of the trim's (fits)
	std::vector<Event> events;
	for (int i = 2; i < argc; ++i) {
		if (!std::strcmp(argv[i], "--rate") && i + 1 < argc)
			rate = std::atoi(argv[++i]);
		else if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc)
			seconds = std::atof(argv[++i]);
		else if (!std::strcmp(argv[i], "--channels"))
			channels = true;
		else if (!std::strcmp(argv[i], "--rest1") && i + 1 < argc)
			rest[0] = std::atof(argv[++i]);
		else if (!std::strcmp(argv[i], "--rest2") && i + 1 < argc)
			rest[1] = std::atof(argv[++i]);
		else if (!std::strcmp(argv[i], "--sine") && i + 4 < argc) { // --sine HZ AMP FROM TO: at the SAMPLE input
			sineHz = std::atof(argv[++i]);
			sineAmp = std::atof(argv[++i]);
			sineFrom = std::atof(argv[++i]);
			sineTo = std::atof(argv[++i]);
		}
		else if (!std::strcmp(argv[i], "--script") && i + 1 < argc) {
			std::istringstream ss(argv[++i]);
			std::string item;
			while (ss >> item) {
				Event e{};
				const auto c1 = item.find(':');
				e.t = std::atof(item.substr(0, c1).c_str());
				const std::string rest = item.substr(c1 + 1);
				e.kind = rest[0];
				if (e.kind == 'm') {
					for (size_t k = 1; k + 1 <= rest.size() - 1; k += 2)
						e.bytes.push_back(uint8_t(std::strtol(rest.substr(k, 2).c_str(), nullptr, 16)));
				} else {
					const auto c2 = rest.find(':');
					e.index = std::atoi(rest.substr(1, c2 - 1).c_str());
					e.value = c2 == std::string::npos ? 1.0 : std::atof(rest.substr(c2 + 1).c_str());
				}
				events.push_back(e);
				if (e.kind == 'p') { // release 50 ms later
					Event r = e;
					r.t += 0.05;
					r.kind = 'P';
					events.push_back(r);
				}
			}
		}
	}
	std::stable_sort(events.begin(), events.end(), [](const Event &a, const Event &b) { return a.t < b.t; });
	const std::string dir = SP12_ROM_DIR;
	sp12::Roms roms;
	if (!std::getenv("SP12_VOICE_MODE")) { // SP12_VOICE_MODE=1: without the program ROMs
		roms.program = load(dir + "/sp12a26.bin");
		const auto b = load(dir + "/sp12b26.bin");
		roms.program.insert(roms.program.end(), b.begin(), b.end());
	}
	roms.sound = {load(dir + "/sp12ms1.bin"), load(dir + "/sp12ms2.bin"), load(dir + "/sp12ms3.bin"),
	              load(dir + "/sp12ms4.bin"), load(dir + "/sp12ls12.bin"), load(dir + "/sp12ls34.bin")};
	roms.logProm = load(dir + "/sp12logri_ic88.bin");
	sp12::Unit unit(roms);
	unit.clearAllMemory();
	unit.prepare(rate);
	for (int n = 0; n < 2; ++n)
		if (rest[n] > 0)
			unit.analog().dynamicFilter(n).restPoleHz = rest[n];
	const int block = 256;
	const auto total = size_t(seconds * rate);
	std::vector<float> mix(total);
	std::vector<std::vector<float>> ch(8, std::vector<float>(channels ? total : 0));
	size_t next = 0;
	for (size_t at = 0; at < total; at += block) {
		const int n = int(std::min<size_t>(block, total - at));
		const double t = double(at) / rate;
		while (next < events.size() && events[next].t <= t) {
			const auto &e = events[next++];
			switch (e.kind) {
			case 'p': unit.pad(e.index, true, e.value); break;
			case 'P': unit.pad(e.index, false); break;
			case 'k': unit.key(e.index, e.value != 0); break;
			case 's': unit.slider(e.index, e.value); break;
			case 'm':
				for (auto x : e.bytes)
					unit.midi(x);
				break;
			default: break;
			}
		}
		float *chp[8];
		for (int c = 0; c < 8; ++c)
			chp[c] = channels ? ch[size_t(c)].data() + at : nullptr;
		std::vector<float> in(size_t(n), 0.0f);
		for (int k = 0; k < n; ++k) {
			const double tt = double(at + size_t(k)) / rate;
			if (tt >= sineFrom && tt < sineTo)
				in[size_t(k)] = float(sineAmp * std::sin(2 * 3.14159265358979323846 * sineHz * tt));
		}
		unit.process(in.data(), mix.data() + at, channels ? chp : nullptr, nullptr, n);
	}
	writeWav(outPath, mix, rate);
	if (channels)
		for (int c = 0; c < 8; ++c) {
			auto p = outPath;
			p.insert(p.size() - 4, "-ch" + std::to_string(c + 1));
			writeWav(p, ch[size_t(c)], rate);
		}
	double peak = 0;
	for (float v : mix)
		peak = std::max(peak, double(std::fabs(v)));
	std::printf("%s: %zu samples, peak %.4f (%.1f dBFS), LCD [%s] [%s], unconverged %llu\n", outPath.c_str(), total, peak,
	            20 * std::log10(peak + 1e-30), unit.board().lcd().text(0).c_str(), unit.board().lcd().text(1).c_str(),
	            (unsigned long long)unit.unconverged());
	return 0;
}
