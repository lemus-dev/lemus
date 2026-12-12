// vortexcorners: the controls' extremes. Every preset, A and B, at INPUT 0, its default (3.0) and
// 10, with silence, a 40 Hz sine at 0 dBFS, a 9 kHz sine at -6 dBFS and a 110 Hz square at 0 dBFS,
// each for 1.5 s and then 3 s of silence, at 44.1 and 48 kHz; then every parameter of every preset
// (A) at VALUE's ends, 1 and 64, with the square. Checked: the output finite; bounded by the output
// stage's swing (U32 clips 3.4 V from its 3.5 V bias, -0.11 dB to the jack: 1.94 of full scale; the
// host-rate filter's overshoot on a clipped wave up to 13 % more: 2.2); silence in, only the hiss
// out (under -60 dBFS); and no runaway: the last 0.5 s of each silence no louder than the first 0.5
// s after the signal stopped (+1 dB). Each silence run starts 10 s after the last signal. The two
// loopers, 9B Deja Vu and 16B Fractal, hold what they were played (owner's manual, "Deja Vu B":
// "repeated indefinitely"; "About the Fractal Presets": "looping indefinitely"): bounds only, and
// the level they hold printed. The model solves nothing implicitly (docs/circuit.md): no solve to
// leave unconverged.
//
//   vortexcorners ROM [--quick]      --quick: 48 kHz only, INPUT's ends and default, presets on A
#include "vortex/core/unit.h"
#include "vortex/tools/common/wav.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

using vortex::Board;
using vortex::Unit;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kBound = 2.2;
constexpr int kBlock = 256;

struct Sig {
	const char *name;
	std::function<double(double)> f;
};

const std::vector<Sig> &signals()
{
	static const std::vector<Sig> s = {
	    {"silence", [](double) { return 0.0; }},
	    {"40 Hz 0 dBFS", [](double t) { return std::sin(2 * kPi * 40 * t); }},
	    {"9 kHz -6 dBFS", [](double t) { return 0.5 * std::sin(2 * kPi * 9000 * t); }},
	    {"square 0 dBFS", [](double t) { return std::fmod(t * 110, 1.0) < 0.5 ? 1.0 : -1.0; }},
	};
	return s;
}

struct Run {
	double peak = 0, after = 0, late = 0; // peak; RMS of the first and last 0.5 s of the silence after
	bool finite = true;
};

struct Rig {
	Unit u;
	double rate;
	std::vector<float> in, l, r;
	Rig(const std::vector<uint8_t> &rom, double hostRate) : u(rom), rate(hostRate), in(kBlock), l(kBlock), r(kBlock) {}

	void process(const std::function<double(double)> &f, double seconds, Run *res, double from = 0, double to = 0)
	{
		const int n = int(seconds * rate);
		double s1 = 0, s2 = 0;
		int n1 = 0, n2 = 0;
		for (int i = 0; i < n; i += kBlock) {
			const int m = std::min(kBlock, n - i);
			for (int k = 0; k < m; ++k)
				in[size_t(k)] = float(f(double(i + k) / rate));
			u.process(in.data(), in.data(), l.data(), r.data(), m);
			if (res == nullptr)
				continue;
			for (int k = 0; k < m; ++k) {
				const double a = l[size_t(k)], b = r[size_t(k)];
				res->finite = res->finite && std::isfinite(a) && std::isfinite(b);
				res->peak = std::max({res->peak, std::abs(a), std::abs(b)});
				const double t = double(i + k) / rate;
				if (t >= from && t < from + 0.5)
					s1 += a * a + b * b, n1 += 2;
				if (t >= to - 0.5 && t < to)
					s2 += a * a + b * b, n2 += 2;
			}
		}
		if (res != nullptr) {
			res->after = std::sqrt(s1 / std::max(1, n1));
			res->late = std::sqrt(s2 / std::max(1, n2));
		}
	}
	void idle(double seconds) { process([](double) { return 0.0; }, seconds, nullptr); }
	void setKnob(Board::Knob k, int d)
	{
		u.board().setKnob(k, d & 15);
		idle(0.03);
	}
	void press(Board::Switch s)
	{
		u.board().setSwitch(s, true);
		idle(0.15);
		u.board().setSwitch(s, false);
		idle(0.4);
	}
	void turn(Board::Knob k, int detents)
	{
		for (int i = 0; i < std::abs(detents); ++i)
			setKnob(k, u.board().knob(k) + (detents > 0 ? 1 : -1));
		idle(0.2);
	}
	// a signal for 1.5 s, then 3 s of silence
	Run play(const Sig &s)
	{
		Run res;
		process([&](double t) { return t < 1.5 ? s.f(t) : 0.0; }, 4.5, &res, 1.5, 4.5);
		return res;
	}
};

double db(double x) { return 20 * std::log10(x + 1e-30); }

// The checks on one run; a line for each problem
std::string judge(const Run &r, const Sig &s, const std::string &where, bool looper)
{
	const bool silence = std::strcmp(s.name, "silence") == 0 && !looper;
	std::string why;
	if (!r.finite)
		why += " NOT FINITE";
	if (r.peak >= kBound)
		why += " past the swing";
	if (silence && r.peak >= 1e-3)
		why += " noise in silence";
	if (!looper && r.late > r.after * 1.122 && r.late > 1e-4)
		why += " growing after the signal";
	if (why.empty())
		return {};
	char line[256];
	std::snprintf(line, sizeof line, "%s %-14s: peak %+.1f dBFS, after %+.1f, late %+.1f dB:%s\n", where.c_str(), s.name, db(r.peak),
	              db(r.after), db(r.late), why.c_str());
	return line;
}

struct Job {
	double rate;
	int preset; // 1-16
	bool b;
	int parameter; // -1: the INPUT pass; 0-15: VALUE's ends on that parameter
};

struct Out {
	std::string problems;
	int runs = 0;
	double peak = 0, quiet = 0, held = 0; // the loudest output; with silence in; a looper's, silence in
};

Out work(const std::vector<uint8_t> &rom, const Job &j, const std::vector<double> &inputs)
{
	Out o;
	Rig g(rom, j.rate);
	g.u.factoryInitialize();
	g.u.powerOn();
	g.u.prepare(j.rate);
	g.idle(0.3);
	g.setKnob(Board::kProgram, j.preset - 1);
	g.idle(0.8);
	if (j.b)
		g.press(Board::kAB);
	char where[96];
	const bool looper = j.b && (j.preset == 9 || j.preset == 16);
	if (j.parameter < 0) {
		for (const double input : inputs) {
			g.u.inputPot = input;
			for (const auto &s : signals()) {
				if (std::strcmp(s.name, "silence") == 0)
					g.idle(10.0); // the last run's tail gone first (Shadow's lasts about 5 s)
				const auto r = g.play(s);
				++o.runs;
				o.peak = std::max(o.peak, r.peak);
				if (std::strcmp(s.name, "silence") == 0)
					(looper ? o.held : o.quiet) = std::max(looper ? o.held : o.quiet, r.peak);
				std::snprintf(where, sizeof where, "%5.0f Hz %2d%c INPUT %4.1f", j.rate, j.preset, j.b ? 'B' : 'A', input * 10);
				o.problems += judge(r, s, where, looper);
			}
		}
		return o;
	}
	g.u.inputPot = 0.3;
	g.setKnob(Board::kParameter, j.parameter);
	g.idle(0.3);
	const auto &square = signals()[3];
	for (const int end : {64, 1}) {
		g.turn(Board::kValue, end == 64 ? 70 : -70);
		const auto r = g.play(square);
		++o.runs;
		o.peak = std::max(o.peak, r.peak);
		std::snprintf(where, sizeof where, "%5.0f Hz %2d%c parameter %2d at %2d", j.rate, j.preset, j.b ? 'B' : 'A', j.parameter + 1, end);
		o.problems += judge(r, square, where, false);
	}
	return o;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: vortexcorners ROM [--quick]\n");
		return 2;
	}
	const auto rom = vortex::wav::readFile(argv[1]);
	if (!Board::checkRom(rom)) {
		std::fprintf(stderr, "vortexcorners: %s is not firmware v1.1\n", argv[1]);
		return 2;
	}
	const bool quick = argc > 2 && std::strcmp(argv[2], "--quick") == 0;
	const std::vector<double> inputs = {0.0, 0.3, 1.0};
	std::vector<Job> jobs;
	for (const double rate : quick ? std::vector<double>{48000} : std::vector<double>{44100, 48000})
		for (int preset = 1; preset <= 16; ++preset)
			for (const bool b : quick ? std::vector<bool>{false} : std::vector<bool>{false, true})
				jobs.push_back({rate, preset, b, -1});
	for (int preset = 1; preset <= 16; ++preset)
		for (int parameter = 0; parameter < 16; ++parameter)
			jobs.push_back({48000, preset, false, parameter});
	std::vector<Out> outs(jobs.size());
	std::atomic<size_t> next{0};
	std::vector<std::thread> pool;
	const unsigned threads = std::max(1u, std::thread::hardware_concurrency());
	for (unsigned t = 0; t < threads; ++t)
		pool.emplace_back([&] {
			for (size_t i; (i = next++) < jobs.size();)
				outs[i] = work(rom, jobs[i], inputs);
		});
	for (auto &t : pool)
		t.join();
	int runs = 0, problems = 0;
	double peak = 0, quiet = 0, held = 0;
	for (const auto &o : outs) {
		std::fputs(o.problems.c_str(), stdout);
		runs += o.runs;
		problems += int(std::count(o.problems.begin(), o.problems.end(), '\n'));
		peak = std::max(peak, o.peak);
		quiet = std::max(quiet, o.quiet);
		held = std::max(held, o.held);
	}
	std::printf("loudest output %+.1f dBFS (bound %+.1f); silence in: at most %+.1f dBFS out", db(peak), db(kBound), db(quiet));
	if (held > 0)
		std::printf(" (the loopers 9B and 16B: holding at most %+.1f dBFS)", db(held));
	std::printf("\n");
	std::printf("%d runs, %d with a problem\n", runs, problems);
	return problems == 0 ? 0 : 1;
}
