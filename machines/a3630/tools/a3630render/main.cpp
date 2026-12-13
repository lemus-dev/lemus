// a3630render: the 3630 model from the command line (channel A unless said; both with --link or a
// stereo file).
//
//   a3630render wav IN.wav OUT.wav [controls]         a file through it (first channel into A)
//   a3630render sine HZ DBU SECONDS [controls] [--out OUT.wav] [--every S]
//                                                     a sine: output level, THD, gain reduction over time
//   a3630render static [controls] [--hz HZ]           the static curve: output against input, -50 to +20 dBu
//   a3630render response [controls] [--dbu D]         small-signal response, 20 Hz - 20 kHz
//   a3630render noise [controls] [--seconds S]        the output's noise, 22 Hz - 22 kHz, unweighted
//   a3630render gate [controls]                       a tone burst: when the gate opens and closes
//
// controls (knob rotations 0-1): --thr --ratio --att --rel --out --gthr --grate; switches: --peak
// --hard --bypass --input (I/O display on INPUT) --minus10 --link; --rate HZ (host, default 48000),
// --os N (default 2)
#include "a3630/core/unit.h"
#include "../wav.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

struct Args {
	a3630::Controls c;
	double rate = 48000, dbu = 4, seconds = 2, every = 0.25, hz = 1000;
	int os = 2;
	std::string out;
};

bool option(Args &a, int &i, int argc, char **argv)
{
	const std::string s = argv[i];
	auto next = [&]() { return i + 1 < argc ? std::atof(argv[++i]) : 0.0; };
	auto &c = a.c.ch[0];
	auto knob = [&](double a3630::ChannelControls::*m) {
		const double v = next();
		a.c.ch[0].*m = a.c.ch[1].*m = v;
	};
	auto flag = [&](bool a3630::ChannelControls::*m, bool v) { a.c.ch[0].*m = a.c.ch[1].*m = v; };
	(void)c;
	if (s == "--thr") knob(&a3630::ChannelControls::threshold);
	else if (s == "--ratio") knob(&a3630::ChannelControls::ratio);
	else if (s == "--att") knob(&a3630::ChannelControls::attack);
	else if (s == "--rel") knob(&a3630::ChannelControls::release);
	else if (s == "--out") knob(&a3630::ChannelControls::output);
	else if (s == "--gthr") knob(&a3630::ChannelControls::gateThreshold);
	else if (s == "--grate") knob(&a3630::ChannelControls::gateRate);
	else if (s == "--peak") flag(&a3630::ChannelControls::peak, true);
	else if (s == "--hard") flag(&a3630::ChannelControls::softKnee, false);
	else if (s == "--bypass") flag(&a3630::ChannelControls::bypass, true);
	else if (s == "--input") flag(&a3630::ChannelControls::monitorOutput, false);
	else if (s == "--minus10") flag(&a3630::ChannelControls::minus10, true);
	else if (s == "--link") a.c.link = true;
	else if (s == "--rate") a.rate = next();
	else if (s == "--os") a.os = int(next());
	else if (s == "--dbu") a.dbu = next();
	else if (s == "--hz") a.hz = next();
	else if (s == "--seconds") a.seconds = next();
	else if (s == "--every") a.every = next();
	else if (s == "--wav" && i + 1 < argc) a.out = argv[++i];
	else return false;
	return true;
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

// dBu of a sample value (the standard level: 0 dBFS peak = +22 dBu sine)
double fsOfDbu(double dbu) { return a3630::dbuToPeakVolts(dbu) / a3630::dbuToPeakVolts(a3630::kFullScaleDbu); }
double dbuOfRms(double rms) { return 20 * std::log10(std::max(rms, 1e-12) * std::sqrt(2.0)) + a3630::kFullScaleDbu; }

struct Run {
	a3630::Unit u;
	explicit Run(const Args &a)
	{
		u.setControls(a.c);
		u.prepare(a.rate, a.os);
	}
	// x into A (and B), A's output back
	std::vector<double> play(const std::vector<double> &x, std::vector<double> *grDb = nullptr)
	{
		std::vector<double> y(x.size());
		std::vector<float> in(256), outL(256), outR(256);
		for (size_t i = 0; i < x.size(); i += 256) {
			const int m = int(std::min<size_t>(256, x.size() - i));
			for (int k = 0; k < m; ++k)
				in[size_t(k)] = float(x[i + size_t(k)]);
			u.process(in.data(), in.data(), outL.data(), outR.data(), m);
			for (int k = 0; k < m; ++k) {
				y[i + size_t(k)] = outL[size_t(k)];
				if (grDb != nullptr)
					grDb->push_back(u.gainReductionDb(0));
			}
		}
		return y;
	}
};

std::vector<double> sine(double hz, double dbu, double seconds, double rate)
{
	std::vector<double> x(size_t(seconds * rate));
	const double a = fsOfDbu(dbu);
	for (size_t i = 0; i < x.size(); ++i)
		x[i] = a * std::sin(2 * M_PI * hz * double(i) / rate);
	return x;
}

double rmsOf(const std::vector<double> &x, size_t from, size_t n)
{
	double s = 0;
	for (size_t i = from; i < from + n && i < x.size(); ++i)
		s += x[i] * x[i];
	return std::sqrt(s / double(n));
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: a3630render wav|sine|static|response|noise|gate ... (see the source)\n");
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
		Run r(a);
		const auto y = r.play(x);
		return wav::write(pos[1], y, rate) ? 0 : 1;
	}
	if (cmd == "sine" && pos.size() == 3) {
		const double hz = std::atof(pos[0].c_str()), dbu = std::atof(pos[1].c_str()), secs = std::atof(pos[2].c_str());
		Run r(a);
		std::vector<double> gr;
		const auto x = sine(hz, dbu, secs, a.rate);
		const auto y = r.play(x, &gr);
		const size_t step = size_t(a.every * a.rate), win = size_t(std::max(1.0, std::round(0.1 * hz)) / hz * a.rate);
		for (size_t i = step; i + win <= y.size(); i += step)
			std::printf("t %6.3f s  out %+7.2f dBu  GR %5.2f dB  THD %.4f %%\n", double(i) / a.rate, dbuOfRms(rmsOf(y, i, win)), gr[i],
			            100 * thd(y, i, win, hz, a.rate));
		if (!a.out.empty())
			wav::write(a.out, y, a.rate);
		return 0;
	}
	if (cmd == "static") {
		std::printf("# in dBu   out dBu   gain dB   model staticGainDb\n");
		for (double dbu = -50; dbu <= 20.01; dbu += 2) {
			Run r(a);
			const auto y = r.play(sine(a.hz, dbu, 1.5, a.rate));
			const size_t n = size_t(std::round(0.25 * a.hz) / a.hz * a.rate);
			const double out = dbuOfRms(rmsOf(y, y.size() - n, n));
			std::printf("%6.1f  %8.2f  %7.2f  %7.2f\n", dbu, out, out - dbu, a3630::staticGainDb(a.c.ch[0], dbu));
		}
		return 0;
	}
	if (cmd == "response") {
		std::printf("# Hz   gain dB   phase deg\n");
		for (double hz : {20.0, 30.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 15000.0, 20000.0}) {
			Run r(a);
			const auto x = sine(hz, a.dbu - 20, 1.0, a.rate);
			const auto y = r.play(x);
			const size_t n = size_t(std::max(1.0, std::round(0.2 * hz)) / hz * a.rate);
			const auto h = tone(y, y.size() - n, n, hz, a.rate) / tone(x, x.size() - n, n, hz, a.rate);
			std::printf("%6.0f  %7.3f  %7.2f\n", hz, 20 * std::log10(std::abs(h)), std::arg(h) * 180 / M_PI);
		}
		return 0;
	}
	if (cmd == "noise") {
		Run r(a);
		const auto y = r.play(std::vector<double>(size_t(a.seconds * a.rate), 0.0));
		const size_t from = y.size() / 4;
		double mean = 0;
		for (size_t i = from; i < y.size(); ++i)
			mean += y[i];
		mean /= double(y.size() - from);
		double s = 0;
		for (size_t i = from; i < y.size(); ++i)
			s += (y[i] - mean) * (y[i] - mean);
		const double rms = std::sqrt(s / double(y.size() - from));
		std::printf("noise %.2f dBu (%.2f dBFS rms), DC %.3g of full scale\n", dbuOfRms(rms) - 3.0103, 20 * std::log10(rms), mean);
		return 0;
	}
	if (cmd == "gate") {
		// 1 kHz at a.dbu for 1 s, then -60 dBu for 1 s, then a.dbu again
		Run r(a);
		std::vector<double> x;
		for (int seg = 0; seg < 3; ++seg) {
			const auto s = sine(1000, seg == 1 ? -60 : a.dbu, 1.0, a.rate);
			x.insert(x.end(), s.begin(), s.end());
		}
		bool open = r.u.gateOpen(0);
		std::vector<float> in(1), o(1), o2(1);
		for (size_t i = 0; i < x.size(); ++i) {
			in[0] = float(x[i]);
			r.u.process(in.data(), in.data(), o.data(), o2.data(), 1);
			if (r.u.gateOpen(0) != open) {
				open = r.u.gateOpen(0);
				std::printf("t %7.4f s  gate %s  VCA %+.2f dB\n", double(i) / a.rate, open ? "opens" : "closes", r.u.vcaGainDb(0));
			}
		}
		std::printf("end: VCA %+.2f dB\n", r.u.vcaGainDb(0));
		return 0;
	}
	std::fprintf(stderr, "usage: a3630render wav|sine|static|response|noise|gate ... (see the source)\n");
	return 2;
}
