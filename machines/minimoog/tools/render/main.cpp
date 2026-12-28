// minimoogrender: plays notes on the Board (the analog boards' model) and writes the output to a
// WAV file, with the time it took.
//
//   minimoogrender OUT.wav [--rate HZ] [--seconds S] [--note KEY,ON,OFF]... [--set NAME=VALUE]...
//                  [--trim NAME=VALUE]... [--pitch W] [--mod W] [--probe NAME]
//                  [--filter-cv VOLTS] [--loudness-cv VOLTS] [--loudness-square VOLTS,HZ] [--strig]
//                  [--osc-cv VOLTS] [--ext-sine VOLTS,HZ] [--phones] [--power-on]
//
// KEY is a key number (0 = the low F, 43 = the top C; others extend the keyboard), ON and OFF
// in seconds. --set takes the Controls' names (cutoff, emphasis, amount, vol1, on1, wave1, range1,
// lattack, ...; switches 0/1); --trim the Trims'. --probe writes a board signal instead of the
// output (volts / 10). --filter-cv and --loudness-cv plug the rear's FILTER CONTROL and EXT LOUDNESS
// inputs (volts); --loudness-square plugs a square of that peak and frequency into EXT LOUDNESS;
// --strig shorts the S-TRIG jack (the contours on with no key, as the service manual's plug does);
// --osc-cv plugs the rear's OSCILLATOR control input (volts); --ext-sine plugs a sine of that peak
// and frequency into EXT SIGNAL INPUT (from 600 ohm); --phones plugs the service manual's monitor
// plug into PHONES (the headphone amplifier runs: --probe phones);
// --power-on starts from the unit switched on instead of warmed up.
#include "minimoog/core/board.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

using minimoog::Board;
using minimoog::Controls;
using minimoog::Trims;

namespace {

void writeWav(const std::string &path, const std::vector<float> &x, int rate)
{
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t bytes = uint32_t(x.size() * 4);
	f.write("RIFF", 4);
	u32(36 + bytes);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3); // float
	u16(1);
	u32(uint32_t(rate));
	u32(uint32_t(rate * 4));
	u16(4);
	u16(32);
	f.write("data", 4);
	u32(bytes);
	f.write(reinterpret_cast<const char *>(x.data()), std::streamsize(bytes));
}

bool setControl(Controls &c, const std::string &name, double v)
{
	const bool b = v >= 0.5;
	std::map<std::string, std::function<void()>> m = {
		{"tune", [&] { c.tune = v; }}, {"glide", [&] { c.glide = v; }}, {"modmix", [&] { c.modMix = v; }},
		{"oscmod", [&] { c.oscMod = b; }}, {"osc3kbd", [&] { c.osc3Kbd = b; }},
		{"range1", [&] { c.range[0] = int(v); }}, {"range2", [&] { c.range[1] = int(v); }}, {"range3", [&] { c.range[2] = int(v); }},
		{"wave1", [&] { c.wave[0] = int(v); }}, {"wave2", [&] { c.wave[1] = int(v); }}, {"wave3", [&] { c.wave[2] = int(v); }},
		{"freq2", [&] { c.freq2 = v; }}, {"freq3", [&] { c.freq3 = v; }},
		{"vol1", [&] { c.vol[0] = v; }}, {"vol2", [&] { c.vol[1] = v; }}, {"vol3", [&] { c.vol[2] = v; }},
		{"on1", [&] { c.on[0] = b; }}, {"on2", [&] { c.on[1] = b; }}, {"on3", [&] { c.on[2] = b; }},
		{"volnoise", [&] { c.volNoise = v; }}, {"onnoise", [&] { c.onNoise = b; }}, {"pink", [&] { c.noisePink = b; }},
		{"volext", [&] { c.volExt = v; }}, {"onext", [&] { c.onExt = b; }},
		{"cutoff", [&] { c.cutoff = v; }}, {"emphasis", [&] { c.emphasis = v; }}, {"amount", [&] { c.amount = v; }},
		{"fmod", [&] { c.filterMod = b; }}, {"kbd1", [&] { c.kbd1 = b; }}, {"kbd2", [&] { c.kbd2 = b; }},
		{"fattack", [&] { c.fAttack = v; }}, {"fdecay", [&] { c.fDecay = v; }}, {"fsustain", [&] { c.fSustain = v; }},
		{"lattack", [&] { c.lAttack = v; }}, {"ldecay", [&] { c.lDecay = v; }}, {"lsustain", [&] { c.lSustain = v; }},
		{"volume", [&] { c.volume = v; }}, {"mainout", [&] { c.mainOut = b; }}, {"a440", [&] { c.a440 = b; }},
		{"decay", [&] { c.decay = b; }}, {"glideon", [&] { c.glideOn = b; }},
		{"phones", [&] { c.phones = v; }}, {"feedback", [&] { c.phonesToExt = b; }}, {"hiss", [&] { c.hiss = b; }}, {"drift", [&] { c.drift = b; }},
	};
	const auto it = m.find(name);
	if (it == m.end())
		return false;
	it->second();
	return true;
}

bool setTrim(Trims &t, const std::string &name, double v)
{
	if (name == "rng") t.rng = v;
	else if (name == "scale") t.scale = v;
	else if (name == "regen") t.regen = v;
	else if (name == "bal1") t.bal1 = v;
	else if (name == "bal2") t.bal2 = v;
	else if (name == "a440adj") t.a440adj = v;
	else if (name == "frq1") t.oscFrq[0] = v;
	else if (name == "frq2") t.oscFrq[1] = v;
	else if (name == "frq3") t.oscFrq[2] = v;
	else if (name == "scl1") t.oscScl[0] = v;
	else if (name == "scl2") t.oscScl[1] = v;
	else if (name == "scl3") t.oscScl[2] = v;
	else if (name == "oct") t.octave = v;
	else if (name == "noise") t.noiseLevel = v;
	else return false;
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2 || argv[1][0] == '-') {
		std::fprintf(stderr, "usage: minimoogrender OUT.wav [--rate HZ] [--seconds S] [--note KEY,ON,OFF]... [--set N=V]... [--trim N=V]... [--pitch W] [--mod W] [--probe NAME] [--filter-cv V] [--loudness-cv V] [--loudness-square V,HZ] [--strig] [--osc-cv V] [--ext-sine V,HZ] [--phones] [--power-on]\n");
		return 2;
	}
	const std::string outPath = argv[1];
	int rate = 48000;
	double seconds = 2;
	struct Note {
		int key;
		double on, off;
	};
	std::vector<Note> notes;
	Controls c;
	Trims t;
	double pitch = 0.5, mod = 0;
	double filterCv = 0, loudnessCv = std::nan("");
	double sqAmp = 0, sqHz = 0; // a square into EXT LOUDNESS: peak volts about 0, frequency
	bool strig = false;   // the S-TRIG jack shorted: the contours held on
	double oscCv = 0, extAmp = 0, extHz = 0; // the rear's OSCILLATOR input; a sine into EXT SIGNAL INPUT
	bool phones = false;                      // a plug in PHONES
	bool powerOn = false; // start as the unit switched on (Board::powerOn)
	std::string probe;
	for (int i = 2; i < argc; ++i) {
		const std::string a = argv[i];
		auto next = [&]() -> std::string {
			if (i + 1 >= argc) {
				std::fprintf(stderr, "%s needs a value\n", a.c_str());
				std::exit(2);
			}
			return argv[++i];
		};
		if (a == "--rate")
			rate = std::atoi(next().c_str());
		else if (a == "--seconds")
			seconds = std::atof(next().c_str());
		else if (a == "--note") {
			Note n{};
			if (std::sscanf(next().c_str(), "%d,%lf,%lf", &n.key, &n.on, &n.off) != 3) {
				std::fprintf(stderr, "--note KEY,ON,OFF\n");
				return 2;
			}
			notes.push_back(n);
		} else if (a == "--set" || a == "--trim") {
			const std::string kv = next();
			const auto eq = kv.find('=');
			if (eq == std::string::npos) {
				std::fprintf(stderr, "%s NAME=VALUE\n", a.c_str());
				return 2;
			}
			const std::string name = kv.substr(0, eq);
			const double v = std::atof(kv.c_str() + eq + 1);
			if (!(a == "--set" ? setControl(c, name, v) : setTrim(t, name, v))) {
				std::fprintf(stderr, "unknown %s %s\n", a.c_str() + 2, name.c_str());
				return 2;
			}
		} else if (a == "--pitch")
			pitch = std::atof(next().c_str());
		else if (a == "--mod")
			mod = std::atof(next().c_str());
		else if (a == "--probe")
			probe = next();
		else if (a == "--filter-cv")
			filterCv = std::atof(next().c_str());
		else if (a == "--loudness-cv")
			loudnessCv = std::atof(next().c_str());
		else if (a == "--loudness-square") {
			if (std::sscanf(next().c_str(), "%lf,%lf", &sqAmp, &sqHz) != 2) {
				std::fprintf(stderr, "--loudness-square VOLTS,HZ\n");
				return 2;
			}
		} else if (a == "--strig")
			strig = true;
		else if (a == "--osc-cv")
			oscCv = std::atof(next().c_str());
		else if (a == "--ext-sine") {
			if (std::sscanf(next().c_str(), "%lf,%lf", &extAmp, &extHz) != 2) {
				std::fprintf(stderr, "--ext-sine VOLTS,HZ\n");
				return 2;
			}
		} else if (a == "--phones")
			phones = true;
		else if (a == "--power-on")
			powerOn = true;

		else {
			std::fprintf(stderr, "unknown argument %s\n", a.c_str());
			return 2;
		}
	}

	Board board;
	board.setControls(c);
	board.setTrims(t);
	board.setPitchWheel(pitch);
	board.setModWheel(mod);
	board.prepare(rate);
	board.setFilterControlIn(filterCv);
	board.setLoudnessIn(loudnessCv);
	board.setSTrigger(strig);
	board.setOscillatorIn(oscCv);
	board.setExtSignalIn(extAmp, extHz);
	board.setPhonesPlugged(phones);
	if (powerOn)
		board.powerOn();

	const long total = long(seconds * rate);
	std::vector<float> out(static_cast<size_t>(total));
	struct Event {
		long at;
		int key;
		bool down;
	};
	std::vector<Event> events;
	for (const auto &n : notes) {
		events.push_back({long(n.on * rate), n.key, true});
		events.push_back({long(n.off * rate), n.key, false});
	}
	std::sort(events.begin(), events.end(), [](const Event &a, const Event &b) { return a.at < b.at; });
	size_t e = 0;
	const auto t0 = std::chrono::steady_clock::now();
	const int block = 64;
	for (long s = 0; s < total;) {
		while (e < events.size() && events[e].at <= s) {
			if (events[e].down)
				board.keyDown(events[e].key);
			else
				board.keyUp(events[e].key);
			++e;
		}
		long n = std::min<long>(block, total - s);
		if (e < events.size())
			n = std::min(n, std::max<long>(1, events[e].at - s));
		if (sqHz > 0) {
			for (long k = 0; k < n; ++k) {
				const double ph = std::fmod(double(s + k) * sqHz / rate, 1.0);
				board.setLoudnessIn(ph < 0.5 ? sqAmp : -sqAmp);
				board.render(out.data() + s + k, 1);
			}
		} else if (probe.empty()) {
			board.render(out.data() + s, int(n));
		} else {
			for (long k = 0; k < n; ++k) {
				float y;
				board.render(&y, 1);
				out[size_t(s + k)] = float(board.signal(probe) / Board::kVoltsFullScale);
			}
		}
		s += n;
	}
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	timespec cpu{};
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu);
	const double cpuSeconds = double(cpu.tv_sec) + 1e-9 * double(cpu.tv_nsec);
	writeWav(outPath, out, rate);
	std::fprintf(stderr, "%.2f s of audio in %.2f s (%.0f %% of a core in CPU time, start-up included), internal rate %.0f Hz\n",
	             seconds, took, 100 * cpuSeconds / seconds, board.internalRate());
	return 0;
}
