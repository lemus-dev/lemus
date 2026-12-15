// la2arender: the LA-2A model from the command line.
//
//   la2arender wav IN.wav OUT.wav [controls]          a file through it (mono; stereo files: left)
//   la2arender sine HZ DBFS SECONDS [controls] [--out OUT.wav] [--el EL.wav] [--every S]
//                                                      a sine: output level, THD, gain reduction over time
//   la2arender response [controls] [--dbfs D]         small-signal response, 20 Hz - 20 kHz
//   la2arender bench [controls] [--seconds S]         time against real time, 48 kHz, a busy signal
//
// controls: --gain R --peak R --r37 R --stereo R (rotations 0-1), --compress (the later rear switch),
// --rate HZ (host, default 48000),
// --os N (oversampling, default 2), --level DBU (0 dBFS, default +18)
#include "la2a/core/unit.h"
#include "wav.h"

#include <cinttypes>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace {

struct Args {
	la2a::Controls c;
	double rate = 48000, level = la2a::kDefaultLevelDbu, dbfs = -30, seconds = 10, every = 0.5;
	int os = 2;
	std::string out, el, t4; // --el FILE (sine): the EL panel's voltage, each host sample; --t4 FILE: the cell's constants (la2afit's output); net.<param>= lines for the netlist's .params
	std::map<std::string, double> net; // --net NAME=VALUE: the netlist's .param values
};

bool option(Args &a, int &i, int argc, char **argv)
{
	const std::string s = argv[i];
	auto next = [&]() { return i + 1 < argc ? std::atof(argv[++i]) : 0.0; };
	if (s == "--gain") a.c.gain = next();
	else if (s == "--peak") a.c.peak = next();
	else if (s == "--r37") a.c.r37 = next();
	else if (s == "--stereo") a.c.stereo = next();
	else if (s == "--compress") a.c.compress = true;
	else if (s == "--rate") a.rate = next();
	else if (s == "--os") a.os = int(next());
	else if (s == "--level") a.level = next();
	else if (s == "--dbfs") a.dbfs = next();
	else if (s == "--seconds") a.seconds = next();
	else if (s == "--every") a.every = next();
	else if (s == "--out" && i + 1 < argc) a.out = argv[++i];
	else if (s == "--el" && i + 1 < argc) a.el = argv[++i];
	else if (s == "--t4" && i + 1 < argc) a.t4 = argv[++i];
	else if (s == "--net" && i + 1 < argc) {
		const std::string kv = argv[++i];
		const auto eq = kv.find('=');
		a.net[kv.substr(0, eq)] = la2a::circuit::parseValue(kv.substr(eq + 1)); // SPICE suffixes, as the netlist's
	}
	else return false;
	return true;
}

// The amplitude and phase of `hz` in x (a whole number of cycles is best), and the RMS of the rest's
// harmonics 2-9 against it.
std::complex<double> tone(const std::vector<double> &x, size_t from, size_t n, double hz, double rate)
{
	std::complex<double> s = 0;
	for (size_t i = 0; i < n; ++i)
		s += x[from + i] * std::polar(1.0, -2 * M_PI * hz * double(i) / rate);
	return s * 2.0 / double(n);
}

double thd(const std::vector<double> &x, size_t from, size_t n, double hz, double rate)
{
	const double f = std::abs(tone(x, from, n, hz, rate));
	double h = 0;
	for (int k = 2; k <= 9 && k * hz < rate / 2; ++k)
		h += std::norm(tone(x, from, n, k * hz, rate));
	return std::sqrt(h) / f;
}

la2a::Unit make(const Args &a)
{
	std::map<std::string, double> params = a.net;
	la2a::T4Params t4;
	double level = a.level;
	la2a::Controls controls = a.c;
	if (!a.t4.empty()) {
		std::ifstream in(a.t4);
		std::string line;
		while (std::getline(in, line)) {
			const auto eq = line.find('=');
			if (eq == std::string::npos)
				continue;
			const std::string k = line.substr(0, eq);
			const double v = std::atof(line.substr(eq + 1).c_str());
			if (k == "level") level = v; // a fit's: the recordings' input level (tools/fit/la2afit)
			else if (k == "r3") controls.stereo = v;
			else if (k.rfind("net.", 0) == 0) params[k.substr(4)] = la2a::circuit::parseValue(line.substr(eq + 1));
			else if (k == "bEl") t4.bEl = v;
			else if (k == "kGen") t4.kGen = v;
			else if (k == "tauFree") t4.tauFree = v;
			else if (k == "kTrap") t4.kTrap = v;
			else if (k == "tauTrap") t4.tauTrap = v;
			else if (k == "gLit") t4.gLit = v;
			else if (k == "gamma") t4.gamma = v;
			else if (k == "tauPhosphor") t4.tauPhosphor = v;
			else if (k == "elCornerHz") t4.elCornerHz = v;
			else if (k == "elLowDepth") t4.elLowDepth = v;
			else if (k == "elCharge") t4.elCharge = v;
			else if (k == "elHfCornerHz") t4.elHfCornerHz = v;
			else if (k == "elHfGain") t4.elHfGain = v;
			else if (k == "gDark") t4.gDark = v;
			else if (k == "kBi") t4.kBi = v;
		}
	}
	la2a::Unit u(params);
	if (!a.t4.empty())
		u.setT4(t4);
	u.setLevelDbu(level);
	u.setControls(controls);
	u.prepare(a.rate, a.os);
	return u;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: la2arender wav|sine|response|bench ... (see the source)\n");
		return 2;
	}
	const std::string cmd = argv[1];
	Args a;
	std::vector<std::string> pos;
	for (int i = 2; i < argc; ++i)
		if (!option(a, i, argc, argv))
			pos.push_back(argv[i]);

	if (cmd == "wav" && pos.size() == 2) {
		std::vector<double> x;
		double rate = 0;
		if (!wav::read(pos[0], x, rate)) {
			std::fprintf(stderr, "can't read %s\n", pos[0].c_str());
			return 1;
		}
		a.rate = rate;
		auto u = make(a);
		std::vector<double> y(x.size());
		for (size_t i = 0; i < x.size(); ++i)
			y[i] = u.processSample(x[i]);
		wav::write(pos[1], y, rate);
		const auto s = u.stats();
		std::fprintf(stderr, "%zu samples, %" PRId64 " substepped, %" PRId64 " failures\n", x.size(), s.substepped, s.failures);
		return 0;
	}
	if (cmd == "sine" && pos.size() == 3) {
		const double hz = std::atof(pos[0].c_str()), dbfs = std::atof(pos[1].c_str()), secs = std::atof(pos[2].c_str());
		auto u = make(a);
		const double amp = std::pow(10.0, dbfs / 20);
		const size_t n = size_t(secs * a.rate);
		std::vector<double> x(n), y(n), el(a.el.empty() ? 0 : n);
		const size_t win = size_t(std::round(a.rate / hz * std::max(1.0, std::round(0.1 * hz)))); // whole cycles, ~0.1 s
		const size_t every = size_t(a.every * a.rate);
		double elPeak = 0;
		for (size_t i = 0; i < n; ++i) {
			x[i] = amp * std::sin(2 * M_PI * hz * double(i) / a.rate);
			y[i] = u.processSample(x[i]);
			elPeak = std::max(elPeak, std::abs(u.elVoltage()));
			if (!el.empty())
				el[i] = u.elVoltage();
			if ((i + 1) % every == 0 && i + 1 >= win) {
				const size_t from = i + 1 - win;
				const double lv = std::abs(tone(y, from, win, hz, a.rate));
				std::printf("t %6.2f s  out %7.2f dBFS (gain %6.2f dB)  THD %6.3f %%  cell %8.2f uS  GR %5.2f dB  traps %.3f  EL %.0f V peak\n",
				            double(i + 1) / a.rate, 20 * std::log10(lv), 20 * std::log10(lv / amp), 100 * thd(y, from, win, hz, a.rate),
				            u.conductance(), u.gainReductionDb(), u.cell().trapFill(), elPeak);
				elPeak = 0;
			}
		}
		if (!a.out.empty())
			wav::write(a.out, y, a.rate);
		if (!el.empty())
			wav::write(a.el, el, a.rate); // volts, as they are (a float WAV)
		const auto s = u.stats();
		std::fprintf(stderr, "%" PRId64 " substepped, %" PRId64 " failures\n", s.substepped, s.failures);
		return 0;
	}
	if (cmd == "response") {
		const double amp = std::pow(10.0, a.dbfs / 20);
		std::printf("small-signal response at %.0f dBFS:\n", a.dbfs);
		double ref = 0;
		std::complex<double> refc = 1;
		for (double hz : {1000.0, 5.0, 10.0, 20.0, 30.0, 50.0, 100.0, 200.0, 500.0, 2000.0, 5000.0, 10000.0, 15000.0, 20000.0}) {
			auto u = make(a);
			const size_t settle = size_t((hz < 50 ? 3.0 : 0.5) * a.rate);
			const size_t win = size_t(std::round(a.rate / hz * std::max(4.0, std::round(0.2 * hz))));
			std::vector<double> y(settle + win);
			for (size_t i = 0; i < y.size(); ++i)
				y[i] = u.processSample(amp * std::sin(2 * M_PI * hz * double(i) / a.rate));
			// the input's own phase over the same window, for the response's phase
			std::vector<double> xin(settle + win);
			for (size_t i = 0; i < xin.size(); ++i)
				xin[i] = amp * std::sin(2 * M_PI * hz * double(i) / a.rate);
			const auto h = tone(y, settle, win, hz, a.rate) / tone(xin, settle, win, hz, a.rate);
			const double g = std::abs(h);
			if (hz == 1000.0) {
				ref = g;
				refc = h;
			}
			std::printf("  %7.0f Hz  %7.2f dB  (%+.2f against 1 kHz, phase %+6.1f deg)\n", hz, 20 * std::log10(g), 20 * std::log10(g / ref),
			            std::arg(h) * 180 / M_PI);
		}
		return 0;
	}
	if (cmd == "bench") {
		auto u = make(a);
		const size_t n = size_t(a.seconds * a.rate);
		double phase = 0;
		const auto t0 = std::chrono::steady_clock::now();
		double sink = 0;
		for (size_t i = 0; i < n; ++i) {
			// a 110 Hz saw-ish tone in 250 ms bursts, -10 dBFS: compression moving all the time
			const double t = double(i) / a.rate;
			phase += 110 / a.rate;
			phase -= std::floor(phase);
			const double env = std::fmod(t, 0.5) < 0.25 ? 0.316 : 0.03;
			sink += u.processSample(env * (2 * phase - 1));
		}
		const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		const auto s = u.stats();
		std::printf("%.2f s of audio in %.3f s: %.1f %% of a core (%.0f x real time), %" PRId64 " substepped, %" PRId64 " failures (%g)\n", a.seconds, el,
		            100 * el / a.seconds, a.seconds / el, s.substepped, s.failures, sink);
		return 0;
	}
	std::fprintf(stderr, "usage: la2arender wav|sine|response|bench ... (see the source)\n");
	return 2;
}
