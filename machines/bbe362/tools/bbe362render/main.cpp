// bbe362render: the BBE 362 model from the command line.
//
//   bbe362render wav IN.wav OUT.wav [controls]     a file through it (stereo files: both sides)
//   bbe362render sine HZ DBU SECONDS [controls]    a sine at the input jack: the output's level and
//                                                  THD, the VCA's gain, over time (--every S)
//   bbe362render response [controls] [--dbu D]    steady sines, 20 Hz - 20 kHz: gain (dB), no hiss
//   bbe362render noise [controls]                  the output's hiss with no input: IEC-A (dBV) and
//                                                  unweighted to 20 kHz (dBu)
//   bbe362render clip [controls]                   the CLIP LED against a 1 kHz sine's level
//   bbe362render bypass [controls]                 FUNCTION pressed and released: when the sound moves
//   bbe362render bench [controls] [--seconds S]    time against real time, 48 kHz, stereo
//
// controls: --lo R --process R (rotations 0-1), --out (FUNCTION out: bypass), --level DBU (0 dBFS,
// default +8), --rate HZ (host, default 48000), --os N (default 2), --nohiss, --seed N,
// --chipgain DB (the calibration's)
#include "bbe362/core/unit.h"
#include "wav.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using bbe362::Unit;

struct Args {
	bbe362::Controls c;
	bbe362::Calibration cal;
	double rate = 48000, level = bbe362::kDefaultLevelDbu, dbu = -10, seconds = 10, every = 0.5;
	int os = 2;
	bool hiss = true;
	uint64_t seed = 0;
};

bool option(Args &a, int &i, int argc, char **argv)
{
	const std::string s = argv[i];
	auto next = [&]() { return i + 1 < argc ? std::atof(argv[++i]) : 0.0; };
	if (s == "--lo") a.c.lo = next();
	else if (s == "--process") a.c.process = next();
	else if (s == "--out") a.c.in = false;
	else if (s == "--level") a.level = next();
	else if (s == "--rate") a.rate = next();
	else if (s == "--os") a.os = int(next());
	else if (s == "--dbu") a.dbu = next();
	else if (s == "--seconds") a.seconds = next();
	else if (s == "--every") a.every = next();
	else if (s == "--nohiss") a.hiss = false;
	else if (s == "--seed") a.seed = uint64_t(next());
	else if (s == "--chipgain") a.cal.chipGainDb = next();
	else return false;
	return true;
}

Args parse(int from, int argc, char **argv)
{
	Args a;
	for (int i = from; i < argc; ++i)
		if (!option(a, i, argc, argv))
			std::fprintf(stderr, "ignored: %s\n", argv[i]);
	return a;
}

Unit make(const Args &a)
{
	Unit u;
	u.setControls(a.c);
	u.setCalibration(a.cal);
	u.setLevelDbu(a.level);
	u.prepare(a.rate, a.os);
	u.setSeed(a.seed);
	u.setHiss(a.hiss);
	return u;
}

// Runs a mono signal through channel A (B gets the same); returns A's output.
std::vector<double> run(Unit &u, const std::vector<double> &in)
{
	std::vector<double> out(in.size());
	std::vector<float> l(512), r(512);
	for (size_t at = 0; at < in.size(); at += 512) {
		const int n = int(std::min<size_t>(512, in.size() - at));
		for (int i = 0; i < n; ++i)
			l[size_t(i)] = r[size_t(i)] = float(in[at + size_t(i)]);
		float *io[2] = {l.data(), r.data()};
		u.process(io, 2, n);
		for (int i = 0; i < n; ++i)
			out[at + size_t(i)] = l[size_t(i)];
	}
	return out;
}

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

// dBu of a sine whose peak is `fs` of full scale at `level`.
double dbuOf(double fsPeak, double level) { return level + 20 * std::log10(std::max(fsPeak, 1e-12)); }

// A sine at the input jack, `dbu`; its level out after `settle` seconds, over whole cycles.
double sineOut(const Args &a, double hz, double dbu, double settle, double *thdOut = nullptr)
{
	Unit u = make(a);
	const double amp = std::pow(10.0, (dbu - a.level) / 20);
	const size_t total = size_t((settle + 0.2) * a.rate);
	std::vector<double> in(total);
	for (size_t i = 0; i < total; ++i)
		in[i] = amp * std::sin(2 * M_PI * hz * double(i) / a.rate);
	const auto out = run(u, in);
	const size_t cycles = std::max<size_t>(1, size_t(0.2 * hz));
	const size_t n = size_t(std::round(double(cycles) * a.rate / hz));
	const size_t from = total - n;
	if (thdOut)
		*thdOut = thd(out, from, n, hz, a.rate);
	return dbuOf(std::abs(tone(out, from, n, hz, a.rate)), a.level);
}

// IEC A-weighting as one-poles (the analog poles, prewarped), 0 dB at 1 kHz.
struct AWeight {
	struct P {
		double g = 0, s = 0;
		void set(double fc, double rate)
		{
			const double t = std::tan(M_PI * std::min(fc, 0.49 * rate) / rate);
			g = t / (1 + t);
		}
		double lp(double x)
		{
			const double v = (x - s) * g, y = v + s;
			s = y + v;
			return y;
		}
	};
	P hp[4], lp[2];
	double k = 1;
	explicit AWeight(double rate)
	{
		const double f[4] = {20.6, 20.6, 107.7, 737.9};
		for (int i = 0; i < 4; ++i)
			hp[i].set(f[i], rate);
		lp[0].set(12194, rate);
		lp[1].set(12194, rate);
		// 0 dB at 1 kHz
		AWeight t(*this);
		double s2 = 0, x2 = 0;
		const int n = int(rate);
		for (int i = 0; i < 2 * n; ++i) {
			const double x = std::sin(2 * M_PI * 1000 * i / rate);
			const double y = t.run(x);
			if (i >= n) {
				s2 += y * y;
				x2 += x * x;
			}
		}
		k = std::sqrt(x2 / s2);
	}
	AWeight(const AWeight &) = default;
	double run(double x)
	{
		for (auto &h : hp)
			x = x - h.lp(x);
		for (auto &l : lp)
			x = l.lp(x);
		return x * k;
	}
};

int cmdWav(int argc, char **argv)
{
	if (argc < 4)
		return 2;
	Args a = parse(4, argc, argv);
	std::vector<double> l, r;
	double rate = 0;
	int channels = 1;
	if (!bbe362wav::read(argv[2], l, rate, 0, &channels)) {
		std::fprintf(stderr, "can't read %s\n", argv[2]);
		return 1;
	}
	if (channels > 1)
		bbe362wav::read(argv[2], r, rate, 1);
	else
		r = l;
	a.rate = rate;
	Unit u = make(a);
	std::vector<float> bl(512), br(512);
	for (size_t at = 0; at < l.size(); at += 512) {
		const int n = int(std::min<size_t>(512, l.size() - at));
		for (int i = 0; i < n; ++i) {
			bl[size_t(i)] = float(l[at + size_t(i)]);
			br[size_t(i)] = float(r[at + size_t(i)]);
		}
		float *io[2] = {bl.data(), br.data()};
		u.process(io, 2, n);
		for (int i = 0; i < n; ++i) {
			l[at + size_t(i)] = bl[size_t(i)];
			r[at + size_t(i)] = br[size_t(i)];
		}
	}
	return bbe362wav::write(argv[3], l, rate, channels > 1 ? &r : nullptr) ? 0 : 1;
}

int cmdSine(int argc, char **argv)
{
	if (argc < 5)
		return 2;
	const double hz = std::atof(argv[2]), dbu = std::atof(argv[3]), seconds = std::atof(argv[4]);
	Args a = parse(5, argc, argv);
	Unit u = make(a);
	const double amp = std::pow(10.0, (dbu - a.level) / 20);
	const size_t every = size_t(a.every * a.rate), total = size_t(seconds * a.rate);
	std::vector<double> in(every);
	std::printf("%8s %10s %8s %10s %8s\n", "t (s)", "out (dBu)", "THD %", "VCA gain", "CLIP");
	for (size_t at = 0; at < total; at += every) {
		for (size_t i = 0; i < every; ++i)
			in[i] = amp * std::sin(2 * M_PI * hz * double(at + i) / a.rate);
		const auto out = run(u, in);
		const size_t cycles = std::max<size_t>(1, size_t(0.1 * hz));
		const size_t n = std::min(every, size_t(std::round(double(cycles) * a.rate / hz)));
		const size_t from = every - n;
		std::printf("%8.3f %10.2f %8.4f %10.4f %8.3f\n", double(at + every) / a.rate, dbuOf(std::abs(tone(out, from, n, hz, a.rate)), a.level),
		            100 * thd(out, from, n, hz, a.rate), u.channel(0).vcaGain(), u.clipLed(0));
	}
	return 0;
}

int cmdResponse(int argc, char **argv)
{
	Args a = parse(2, argc, argv);
	a.hiss = false;
	const double f[] = {20, 30, 50, 70, 100, 150, 200, 300, 500, 700, 1000, 1500, 2000, 2500, 3000, 5000, 7000, 10000, 15000, 20000};
	std::printf("# lo %.3f process %.3f %s, %.1f dBu in\n", a.c.lo, a.c.process, a.c.in ? "IN" : "OUT (bypass)", a.dbu);
	for (double hz : f)
		std::printf("%8.0f Hz %+8.3f dB\n", hz, sineOut(a, hz, a.dbu, 1.5) - a.dbu);
	return 0;
}

int cmdNoise(int argc, char **argv)
{
	Args a = parse(2, argc, argv);
	Unit u = make(a);
	const size_t n = size_t(6 * a.rate), skip = size_t(1 * a.rate);
	const auto out = run(u, std::vector<double>(n, 0.0));
	AWeight w(a.rate);
	double sa = 0, sf = 0;
	// unweighted: to Nyquist (at 48 kHz, white noise from 20 to 24 kHz adds 0.8 dB to 20 kHz's)
	for (size_t i = 0; i < n; ++i) {
		const double v = out[i] * bbe362::dbuToPeakVolts(a.level); // volts
		const double y = w.run(v);
		if (i >= skip) {
			sa += y * y;
			sf += v * v;
		}
	}
	const double m = double(n - skip);
	std::printf("IEC-A %.2f dBV   unweighted (to Nyquist) %.2f dBu\n", 10 * std::log10(sa / m), 10 * std::log10(sf / m / 0.6));
	return 0;
}

int cmdClip(int argc, char **argv)
{
	Args a = parse(2, argc, argv);
	a.hiss = false;
	std::printf("%10s %12s %8s\n", "in (dBu)", "pin 15 pk V", "CLIP");
	for (double dbu = 0; dbu <= 18.01; dbu += 1) {
		Unit u = make(a);
		const double amp = std::pow(10.0, (dbu - a.level) / 20);
		std::vector<double> in(size_t(a.rate * 0.5));
		for (size_t i = 0; i < in.size(); ++i)
			in[i] = amp * std::sin(2 * M_PI * 1000 * double(i) / a.rate);
		const auto out = run(u, in);
		double pk = 0;
		for (size_t i = in.size() / 2; i < in.size(); ++i)
			pk = std::max(pk, out[i] * bbe362::dbuToPeakVolts(a.level));
		std::printf("%10.1f %12.3f %8.3f\n", dbu, pk, u.clipLed(0));
	}
	return 0;
}

int cmdBypass(int argc, char **argv)
{
	Args a = parse(2, argc, argv);
	a.hiss = false;
	for (bool toIn : {false, true}) {
		Args b = a;
		b.c.in = !toIn;
		Unit u = make(b);
		b.c.in = toIn;
		u.setControls(b.c);
		std::printf("FUNCTION %s:", toIn ? "pressed in (bypass to BBE)" : "released (BBE to bypass)");
		std::vector<float> l(1), r(1);
		double t50 = -1, t10 = -1, t90 = -1;
		for (int i = 0; i < int(2 * a.rate); ++i) {
			float *io[2] = {l.data(), r.data()};
			l[0] = r[0] = 0;
			u.process(io, 2, 1);
			const double m = toIn ? 1 - u.bypassMix() : u.bypassMix();
			const double t = i / a.rate;
			if (t10 < 0 && m >= 0.1) t10 = t;
			if (t50 < 0 && m >= 0.5) t50 = t;
			if (t90 < 0 && m >= 0.9) t90 = t;
		}
		std::printf(" 10 %% at %.1f ms, 50 %% at %.1f ms, 90 %% at %.1f ms\n", t10 * 1e3, t50 * 1e3, t90 * 1e3);
	}
	return 0;
}

int cmdBench(int argc, char **argv)
{
	Args a = parse(2, argc, argv);
	Unit u = make(a);
	const size_t n = size_t(a.seconds * a.rate);
	std::vector<float> l(256), r(256);
	double t = 0;
	const auto start = std::chrono::steady_clock::now();
	for (size_t at = 0; at < n; at += 256) {
		for (int i = 0; i < 256; ++i, t += 1 / a.rate) {
			const double env = std::fmod(t, 0.5) < 0.25 ? 0.2 : 0.02;
			l[size_t(i)] = float(env * std::sin(2 * M_PI * 220 * t) + 0.05 * std::sin(2 * M_PI * 3100 * t));
			r[size_t(i)] = float(env * std::sin(2 * M_PI * 330 * t));
		}
		float *io[2] = {l.data(), r.data()};
		u.process(io, 2, 256);
	}
	const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("%.2f s of audio in %.4f s: %.5f s per second (%.3f %% of a core)\n", a.seconds, s, s / a.seconds, 100 * s / a.seconds);
	return 0;
}

} // namespace

int main(int argc, char **argv)
{
	const std::string cmd = argc > 1 ? argv[1] : "";
	int r = 2;
	if (cmd == "wav") r = cmdWav(argc, argv);
	else if (cmd == "sine") r = cmdSine(argc, argv);
	else if (cmd == "response") r = cmdResponse(argc, argv);
	else if (cmd == "noise") r = cmdNoise(argc, argv);
	else if (cmd == "clip") r = cmdClip(argc, argv);
	else if (cmd == "bypass") r = cmdBypass(argc, argv);
	else if (cmd == "bench") r = cmdBench(argc, argv);
	if (r == 2)
		std::fprintf(stderr, "usage: see the top of tools/bbe362render/main.cpp\n");
	return r;
}
