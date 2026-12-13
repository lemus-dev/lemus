// bbe362bench: the 362's workloads, for CPU rounds and for keeping the sound fixed.
//
//   bbe362bench time                    each workload: CPU % of a core (48 and 44.1 kHz), worst block,
//                                       and (Apple Silicon) instructions per second of audio and in
//                                       the costliest 256-sample block
//   bbe362bench golden DIR              renders every workload into DIR (stereo float WAV)
//   bbe362bench check DIR               renders again and prints the largest difference against DIR
//
// Synthetic workloads (no recordings), stereo, through Unit at the plugin's rate (2x oversampled),
// with the hiss on (fixed seeds).
#include "bbe362/core/unit.h"
#include "../bbe362render/wav.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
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

constexpr double kPi = 3.14159265358979323846;

struct Workload {
	const char *name;
	bbe362::Controls c;
	double seconds;
	std::function<double(double t, int ch)> signal; // the host's input (dBFS scale)
	std::function<void(bbe362::Unit &, double t)> automate = {};
	bool asleep = false; // the plugin's asleep path (Unit::idle): the hiss alone
};

double drums(double t)
{
	const double b = std::fmod(t, 0.5);
	const double kick = std::sin(2 * kPi * (50 + 100 * std::exp(-b * 40)) * b) * std::exp(-b * 12);
	const double s = std::fmod(t + 0.25, 0.5);
	const double snare = std::sin(2 * kPi * 1777 * s * (1 + s)) * std::exp(-s * 25);
	const double h = std::fmod(t, 0.125);
	const double hat = std::sin(2 * kPi * 7919 * h * (1 + 3 * h)) * std::exp(-h * 90);
	return 0.5 * kick + 0.3 * snare + 0.1 * hat;
}

bbe362::Controls ctl(double lo, double process, bool in = true)
{
	bbe362::Controls c;
	c.lo = lo;
	c.process = process;
	c.in = in;
	return c;
}

std::vector<Workload> workloads()
{
	return {
		{"idle", ctl(0.5, 0.5), 2, [](double, int) { return 0.0; }},
		{"asleep", ctl(0.5, 0.5), 2, [](double, int) { return 0.0; }, {}, true},
		{"sine-1k-18", ctl(0.5, 0.5), 2, [](double t, int) { return 0.125 * std::sin(2 * kPi * 1000 * t); }},
		{"drums-noon", ctl(0.5, 0.5), 4, [](double t, int ch) { return 0.25 * drums(t + 0.01 * ch); }},
		// both knobs full and a hot input: the outputs at their limit, CLIP lit
		{"drums-max-hot", ctl(1, 1), 3, [](double t, int ch) { return 0.9 * drums(t + 0.01 * ch); }},
		// PROCESS and LO CONTOUR swept while music plays (automation)
		{"knob-sweep", ctl(0, 0), 4, [](double t, int ch) { return 0.25 * drums(t + 0.01 * ch); },
		 [](bbe362::Unit &u, double t) {
			 auto c = u.controls();
			 c.process = std::min(1.0, t / 3.5);
			 c.lo = 1 - std::min(1.0, t / 3.5);
			 u.setControls(c);
		 }},
		// FUNCTION in and out every 0.75 s (the bypass ramp both ways)
		{"function-toggle", ctl(0.7, 0.7), 4, [](double t, int) { return 0.2 * std::sin(2 * kPi * 330 * t) + 0.1 * drums(t); },
		 [](bbe362::Unit &u, double t) {
			 auto c = u.controls();
			 c.in = std::fmod(t, 1.5) < 0.75;
			 u.setControls(c);
		 }},
	};
}

double instructions()
{
#if defined(__APPLE__)
	rusage_info_v4 r{};
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&r)) == 0)
		return double(r.ri_instructions);
#endif
	return 0;
}

struct Out {
	std::vector<double> l, r;
	double worst = 0, seconds = 0, ins = 0, worstIns = 0;
};

Out render(const Workload &w, double rate, bool count)
{
	bbe362::Unit u;
	u.setControls(w.c);
	u.setSeed(0);
	u.prepare(rate, 2);
	const size_t n = size_t(w.seconds * rate);
	Out o;
	o.l.resize(n);
	o.r.resize(n);
	constexpr int kBlock = 256;
	std::vector<float> a(kBlock), b(kBlock);
	for (size_t i = 0; i < n; i += kBlock) {
		const int m = int(std::min<size_t>(kBlock, n - i));
		if (w.automate)
			w.automate(u, double(i) / rate);
		for (int k = 0; k < m; ++k) {
			const double t = double(i + size_t(k)) / rate;
			a[size_t(k)] = float(w.signal(t, 0));
			b[size_t(k)] = float(w.signal(t, 1));
		}
		float *io[2] = {a.data(), b.data()};
		const double i0 = count ? instructions() : 0;
		const auto t0 = std::chrono::steady_clock::now();
		if (w.asleep)
			u.idle(io, 2, m);
		else
			u.process(io, 2, m);
		const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		if (count) {
			const double d = instructions() - i0;
			o.ins += d;
			o.worstIns = std::max(o.worstIns, d);
		}
		o.seconds += el;
		o.worst = std::max(o.worst, el / (m / rate));
		for (int k = 0; k < m; ++k) {
			o.l[i + size_t(k)] = a[size_t(k)];
			o.r[i + size_t(k)] = b[size_t(k)];
		}
	}
	return o;
}

} // namespace

int main(int argc, char **argv)
{
	const std::string cmd = argc > 1 ? argv[1] : "";
	if (cmd == "time") {
		for (const auto &w : workloads()) {
			std::printf("%-16s", w.name);
			double insS = 0, insWorst = 0;
			for (double rate : {48000.0, 44100.0}) {
				const auto o = render(w, rate, rate == 48000.0);
				std::printf("  %5.0f Hz: %5.2f %% of a core, worst block %5.1f %%", rate, 100 * o.seconds / w.seconds, 100 * o.worst);
				if (rate == 48000.0) {
					insS = o.ins / w.seconds;
					insWorst = o.worstIns;
				}
			}
			if (insS > 0)
				std::printf("  %6.1f Mins/s, worst block %5.3f Mins", insS / 1e6, insWorst / 1e6);
			std::printf("\n");
		}
		return 0;
	}
	if ((cmd == "golden" || cmd == "check") && argc > 2) {
		const std::string dir = argv[2];
		if (cmd == "golden")
			std::filesystem::create_directories(dir);
		double worstDb = -400;
		for (const auto &w : workloads()) {
			const auto o = render(w, 48000, false);
			const std::string path = dir + "/" + w.name + ".wav";
			if (cmd == "golden") {
				if (!bbe362wav::write(path, o.l, 48000, &o.r)) {
					std::fprintf(stderr, "can't write %s\n", path.c_str());
					return 1;
				}
				continue;
			}
			std::vector<double> gl, gr;
			double rate = 0;
			if (!bbe362wav::read(path, gl, rate, 0) || !bbe362wav::read(path, gr, rate, 1) || gl.size() != o.l.size()) {
				std::printf("%-16s no golden render\n", w.name);
				worstDb = 0;
				continue;
			}
			double d = 0;
			for (size_t i = 0; i < gl.size(); ++i)
				d = std::max({d, std::abs(double(float(o.l[i])) - gl[i]), std::abs(double(float(o.r[i])) - gr[i])});
			const double db = d > 0 ? 20 * std::log10(d) : -400;
			worstDb = std::max(worstDb, db);
			std::printf("%-16s largest difference %s\n", w.name, d > 0 ? (std::to_string(db) + " dBFS").c_str() : "none (bit-exact)");
		}
		if (cmd == "check")
			std::printf("worst %s\n", worstDb > -400 ? (std::to_string(worstDb) + " dBFS").c_str() : "none: bit-exact");
		return 0;
	}
	std::fprintf(stderr, "usage: bbe362bench time | golden DIR | check DIR\n");
	return 2;
}
