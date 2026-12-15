// la2abench: the LA-2A's workloads, for CPU rounds and for keeping the sound fixed.
//
//   la2abench time [--rate HZ]          each workload: CPU % of a core (48 and 44.1 kHz), worst block,
//                                       and (Apple Silicon) instructions per second of audio and in
//                                       the costliest 256-sample block, which a loaded machine
//                                       doesn't move
//   la2abench golden DIR                renders every workload into DIR (float WAV)
//   la2abench check DIR                 renders again and prints the largest difference against DIR
//
// The workloads are synthetic (no recordings): the unit through the circuit at the plugin's own
// rates (2x oversampled), the cell with its default constants.
#include "la2a/core/unit.h"
#include "../la2arender/wav.h"

#include <chrono>
#include <cmath>
#if defined(__APPLE__)
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace {

struct Workload {
	const char *name;
	la2a::Controls c;
	double seconds;
	std::function<double(double t)> signal; // the host's input at time t (dBFS scale)
};

double saw(double t, double hz)
{
	const double p = t * hz;
	return 2 * (p - std::floor(p)) - 1;
}

std::vector<Workload> workloads()
{
	auto ctl = [](double gain, double peak) {
		la2a::Controls c;
		c.gain = gain;
		c.peak = peak;
		return c;
	};
	return {
		{"idle", ctl(0.2855, 0.5), 2, [](double) { return 0.0; }},
		{"sine-1k-20", ctl(0.2855, 0), 2, [](double t) { return 0.1 * std::sin(2 * M_PI * 1000 * t); }},
		// a bass line in bursts, hitting the cell and letting go
		{"bass-bursts", ctl(0.2855, 0.7), 4,
		 [](double t) {
			 const double env = std::fmod(t, 1.0) < 0.5 ? 0.3 : 0.02;
			 return env * saw(t, 55) * std::exp(-std::fmod(t, 0.25) * 3);
		 }},
		// a vocal-ish tone, swept, under heavy reduction
		{"voice-heavy", ctl(0.2855, 1), 4,
		 [](double t) {
			 const double f = 180 + 60 * std::sin(2 * M_PI * 0.7 * t);
			 double v = 0;
			 for (int h = 1; h <= 10; ++h)
				 v += std::sin(2 * M_PI * f * h * t) / (h * h) * (1 + 0.5 * std::sin(2 * M_PI * 3 * t));
			 return 0.25 * v;
		 }},
		// a loud drum loop at full gain: the amplifier overloads
		{"drums-overload", ctl(1, 0.3), 3,
		 [](double t) {
			 const double b = std::fmod(t, 0.5);
			 const double kick = std::sin(2 * M_PI * (50 + 100 * std::exp(-b * 40)) * b) * std::exp(-b * 12);
			 const double s = std::fmod(t + 0.25, 0.5);
			 const double snare = std::sin(2 * M_PI * 1777 * s * (1 + s)) * std::exp(-s * 25);
			 return 0.7 * kick + 0.4 * snare;
		 }},
		// PEAK REDUCTION swept while a tone plays (automation)
		{"peak-sweep", ctl(0.2855, 0), 4, [](double t) { return 0.2 * std::sin(2 * M_PI * 220 * t); }},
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

std::vector<double> render(const Workload &w, double rate, double *worstBlock = nullptr, double *seconds = nullptr, double *ins = nullptr,
                           double *worstIns = nullptr)
{
	la2a::Unit u;
	u.setControls(w.c);
	u.prepare(rate, 2);
	const size_t n = size_t(w.seconds * rate);
	std::vector<double> y(n);
	constexpr int kBlock = 256;
	double worst = 0, total = 0, insTotal = 0, insWorst = 0;
	for (size_t i = 0; i < n; i += kBlock) {
		if (std::string(w.name) == "peak-sweep") {
			auto c = w.c;
			c.peak = std::min(1.0, double(i) / double(n) * 1.2);
			u.setControls(c);
		}
		const double i0 = ins ? instructions() : 0;
		const auto t0 = std::chrono::steady_clock::now();
		for (size_t k = i; k < std::min(n, i + kBlock); ++k)
			y[k] = u.processSample(w.signal(double(k) / rate));
		const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		if (ins) {
			const double d = instructions() - i0;
			insTotal += d;
			insWorst = std::max(insWorst, d);
		}
		total += el;
		worst = std::max(worst, el / (kBlock / rate));
	}
	if (worstBlock)
		*worstBlock = worst;
	if (seconds)
		*seconds = total;
	if (ins)
		*ins = insTotal;
	if (worstIns)
		*worstIns = insWorst;
	return y;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: la2abench time | golden DIR | check DIR\n");
		return 2;
	}
	const std::string cmd = argv[1];
	if (cmd == "time") {
		for (const auto &w : workloads()) {
			std::printf("%-16s", w.name);
			double insS = 0, insWorst = 0;
			for (double rate : {48000.0, 44100.0}) {
				double worst = 0, secs = 0, ins = 0, wi = 0;
				render(w, rate, &worst, &secs, rate == 48000.0 ? &ins : nullptr, rate == 48000.0 ? &wi : nullptr);
				std::printf("  %5.0f Hz: %5.1f %% of a core, worst block %5.1f %%", rate, 100 * secs / w.seconds, 100 * worst);
				if (rate == 48000.0) {
					insS = ins / w.seconds;
					insWorst = wi;
				}
			}
			if (insS > 0)
				std::printf("  %6.0f Mins/s, worst block %5.2f Mins", insS / 1e6, insWorst / 1e6);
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
	std::fprintf(stderr, "usage: la2abench time | golden DIR | check DIR\n");
	return 2;
}
