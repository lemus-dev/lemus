// a3630bench: the 3630's workloads, for CPU rounds and for keeping the sound fixed.
//
//   a3630bench time                     each workload: CPU % of a core (48 and 44.1 kHz), worst block,
//                                       seconds per second of audio, and (Apple Silicon) instructions
//                                       per second of audio and in the costliest 256-sample block
//   a3630bench golden DIR               renders every workload into DIR (float WAV, A then B)
//   a3630bench check DIR                renders again and prints the largest difference against DIR
//
// The workloads are synthetic (no recordings): both channels through the circuit at the plugin's own
// rates (2x oversampled), at the standard level (-18 dBFS = +4 dBu).
#include "a3630/core/unit.h"
#include "../wav.h"

#include <chrono>
#include <cmath>
#if defined(__APPLE__)
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace {

struct Workload {
	const char *name;
	a3630::Controls c;
	double seconds;
	std::function<double(double t, int ch)> signal; // the host's input at time t (dBFS scale)
	std::function<void(a3630::Controls &, double share)> automate = nullptr;
};

double saw(double t, double hz)
{
	const double p = t * hz;
	return 2 * (p - std::floor(p)) - 1;
}

double drums(double t)
{
	const double b = std::fmod(t, 0.5);
	const double kick = std::sin(2 * M_PI * (50 + 100 * std::exp(-b * 40)) * b) * std::exp(-b * 12);
	const double s = std::fmod(t + 0.25, 0.5);
	const double snare = std::sin(2 * M_PI * 1777 * s * (1 + s)) * std::exp(-s * 25);
	return 0.5 * kick + 0.3 * snare;
}

a3630::Controls both(std::function<void(a3630::ChannelControls &)> f, bool link = false)
{
	a3630::Controls c;
	f(c.ch[0]);
	f(c.ch[1]);
	c.link = link;
	return c;
}

std::vector<Workload> workloads()
{
	const double vu = std::pow(10.0, -18 / 20.0) * std::sqrt(2.0); // a 0 VU sine's peak
	return {
		{"idle", a3630::Controls{}, 2, [](double, int) { return 0.0; }},
		// 1 kHz at +4 dBu into THRESHOLD -10, 4:1, RMS, soft knee
		{"sine-0vu-4to1", both([](auto &c) { c.threshold = 0.5; }), 2,
		 [vu](double t, int) { return vu * std::sin(2 * M_PI * 1000 * t); }},
		// drums hard into PEAK, fast attack, 10:1, hard knee
		{"drums-peak", both([](auto &c) {
			 c.threshold = 0.333;
			 c.ratio = 0.833;
			 c.peak = true;
			 c.softKnee = false;
			 c.attack = 0.2;
			 c.release = 0.3;
		 }),
		 3, [](double t, int ch) { return drums(t + 0.1 * ch); }},
		// a bass line in bursts, RMS, the gate closing between them
		{"bass-gate", both([](auto &c) {
			 c.threshold = 0.4;
			 c.ratio = 0.6;
			 c.gateThreshold = 0.35;
			 c.gateRate = 0.3;
		 }),
		 4,
		 [](double t, int) {
			 const double env = std::fmod(t, 1.0) < 0.5 ? 0.3 : 0.002;
			 return env * saw(t, 55) * std::exp(-std::fmod(t, 0.25) * 3);
		 }},
		// a stereo pad, linked, under heavy reduction
		{"stereo-link", both(
			 [](auto &c) {
				 c.threshold = 0.25;
				 c.ratio = 1.0;
				 c.output = 0.75;
			 },
			 true),
		 4,
		 [](double t, int ch) {
			 const double f = ch == 0 ? 180 : 270;
			 double v = 0;
			 for (int h = 1; h <= 10; ++h)
				 v += std::sin(2 * M_PI * f * h * t) / (h * h) * (1 + 0.5 * std::sin(2 * M_PI * 3 * t));
			 return 0.25 * v;
		 }},
		// THRESHOLD swept while a tone plays (automation)
		{"threshold-sweep", a3630::Controls{}, 4, [vu](double t, int) { return 2 * vu * std::sin(2 * M_PI * 220 * t); },
		 [](a3630::Controls &c, double share) { c.ch[0].threshold = c.ch[1].threshold = 1.0 - share; }},
	};
}

// The process's instructions retired so far (Apple Silicon; 0 elsewhere).
double instructions()
{
#if defined(__APPLE__)
	rusage_info_v4 r{};
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&r)) == 0)
		return double(r.ri_instructions);
#endif
	return 0;
}

struct Timing {
	double worst = 0, seconds = 0, ins = 0, insWorst = 0;
};

std::vector<double> render(const Workload &w, double rate, Timing *timing = nullptr)
{
	a3630::Unit u;
	u.setControls(w.c);
	u.prepare(rate, 2);
	const size_t n = size_t(w.seconds * rate);
	std::vector<double> y(2 * n);
	constexpr int kBlock = 256;
	std::vector<float> inL(kBlock), inR(kBlock), outL(kBlock), outR(kBlock);
	Timing t;
	for (size_t i = 0; i < n; i += kBlock) {
		const int m = int(std::min<size_t>(kBlock, n - i));
		if (w.automate) {
			auto c = w.c;
			w.automate(c, double(i) / double(n));
			u.setControls(c);
		}
		for (int k = 0; k < m; ++k) {
			inL[size_t(k)] = float(w.signal(double(i + size_t(k)) / rate, 0));
			inR[size_t(k)] = float(w.signal(double(i + size_t(k)) / rate, 1));
		}
		const double i0 = timing ? instructions() : 0;
		const auto t0 = std::chrono::steady_clock::now();
		u.process(inL.data(), inR.data(), outL.data(), outR.data(), m);
		const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		if (timing) {
			const double d = instructions() - i0;
			t.ins += d;
			t.insWorst = std::max(t.insWorst, d);
		}
		t.seconds += el;
		t.worst = std::max(t.worst, el / (m / rate));
		for (int k = 0; k < m; ++k) {
			y[i + size_t(k)] = outL[size_t(k)];
			y[n + i + size_t(k)] = outR[size_t(k)];
		}
	}
	if (timing)
		*timing = t;
	return y;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: a3630bench time | golden DIR | check DIR\n");
		return 2;
	}
	const std::string cmd = argv[1];
	if (cmd == "time") {
		double total = 0, audio = 0;
		for (const auto &w : workloads()) {
			std::printf("%-16s", w.name);
			Timing at48;
			for (double rate : {48000.0, 44100.0}) {
				Timing t;
				render(w, rate, &t);
				std::printf("  %5.0f Hz: %5.1f %% of a core, worst block %5.1f %%", rate, 100 * t.seconds / w.seconds, 100 * t.worst);
				if (rate == 48000.0) {
					at48 = t;
					total += t.seconds;
					audio += w.seconds;
				}
			}
			if (at48.ins > 0)
				std::printf("  %6.0f Mins/s, worst block %5.2f Mins", at48.ins / w.seconds / 1e6, at48.insWorst / 1e6);
			std::printf("\n");
		}
		std::printf("all workloads at 48 kHz: %.4f s per second of audio\n", total / audio);
		return 0;
	}
	if ((cmd == "golden" || cmd == "check") && argc > 2) {
		const std::string dir = argv[2];
		if (cmd == "golden")
			std::filesystem::create_directories(dir);
		double worstDb = -400;
		for (const auto &w : workloads()) {
			const auto y = render(w, 48000);
			const std::string path = dir + "/" + w.name + ".wav";
			if (cmd == "golden") {
				if (!wav::write(path, y, 48000)) {
					std::fprintf(stderr, "can't write %s\n", path.c_str());
					return 1;
				}
				continue;
			}
			std::vector<double> g;
			double rate = 0;
			if (!wav::read(path, g, rate) || g.size() != y.size()) {
				std::printf("%-16s no golden render\n", w.name);
				worstDb = 0;
				continue;
			}
			double d = 0;
			for (size_t i = 0; i < y.size(); ++i)
				d = std::max(d, std::abs(double(float(y[i])) - g[i])); // the files are 32-bit float
			const double db = d > 0 ? 20 * std::log10(d) : -400;
			worstDb = std::max(worstDb, db);
			std::printf("%-16s largest difference %s\n", w.name, d > 0 ? (std::to_string(db) + " dBFS").c_str() : "none (bit-exact)");
		}
		if (cmd == "check")
			std::printf("worst %s\n", worstDb > -400 ? (std::to_string(worstDb) + " dBFS").c_str() : "none: bit-exact");
		return 0;
	}
	std::fprintf(stderr, "usage: a3630bench time | golden DIR | check DIR\n");
	return 2;
}
