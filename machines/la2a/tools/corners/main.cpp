// la2acorners: the controls' extremes. Every combination of GAIN, PEAK REDUCTION, R37 and R3 at their
// ends and middle, with a loud low tone, a loud high one, a slammed square and silence, at 44.1 and
// 48 kHz: no implicit solve left unconverged, the output finite and bounded (the real unit's output
// can't pass about +30 dBu: 2 x the output stage's swing), and silence in, only the hiss and hum out
// (under -60 dBFS: no oscillation; the hiss is about -90 dBFS at full GAIN). INPUT at +24 dB at the
// knobs' ends, with each signal: converged, finite and bounded. Then POWER on from cold and from a
// short break, at the knobs' ends, with each signal: the same, through the warm-up.
#include "la2a/core/unit.h"

#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

int main()
{
	struct Sig {
		const char *name;
		std::function<double(double)> f;
	};
	const std::vector<Sig> sigs = {
		{"silence", [](double) { return 0.0; }},
		{"40 Hz 0 dBFS", [](double t) { return std::sin(2 * M_PI * 40 * t); }},
		{"9 kHz -6 dBFS", [](double t) { return 0.5 * std::sin(2 * M_PI * 9000 * t); }},
		{"square 0 dBFS", [](double t) { return std::fmod(t * 110, 1.0) < 0.5 ? 1.0 : -1.0; }},
	};
	const double ends[] = {0, 0.5, 1};
	long failures = 0, problems = 0, runs = 0;
	for (double rate : {44100.0, 48000.0})
		for (double gain : ends)
			for (double peak : ends)
				for (double r37 : {0.0, 1.0})
					for (double stereo : {0.0, 1.0})
						for (const auto &s : sigs) {
							la2a::Unit u;
							la2a::Controls c;
							c.gain = gain;
							c.peak = peak;
							c.r37 = r37;
							c.stereo = stereo;
							u.setControls(c);
							u.prepare(rate, 2);
							const size_t n = size_t(0.6 * rate);
							double peakOut = 0, tail = 0;
							bool finite = true;
							for (size_t i = 0; i < n; ++i) {
								const double y = u.processSample(s.f(double(i) / rate));
								finite = finite && std::isfinite(y);
								peakOut = std::max(peakOut, std::abs(y));
								if (i > n / 2)
									tail = std::max(tail, std::abs(y));
							}
							++runs;
							const auto st = u.stats();
							failures += st.failures;
							const bool silentOk = std::string(s.name) != "silence" || tail < 1e-3;
							const bool bounded = peakOut < std::pow(10.0, 14.0 / 20); // +32 dBu at the default level
							if (st.failures > 0 || !finite || !bounded || !silentOk) {
								++problems;
								std::printf("%5.0f Hz gain %.1f peak %.1f r37 %.0f stereo %.0f %-14s: %" PRId64 " unconverged, peak %.2f, %s%s\n", rate, gain,
								            peak, r37, stereo, s.name, st.failures, peakOut, finite ? "finite" : "NOT FINITE",
								            silentOk ? "" : ", noise in silence");
							}
						}
	// INPUT at its top (+24 dB in front: a 0 dBFS square is +42 dBu at the input) at the knobs' ends
	for (double gain : ends)
		for (double peak : ends)
			for (const auto &s : sigs) {
				la2a::Unit u;
				la2a::Controls c;
				c.gain = gain;
				c.peak = peak;
				u.setControls(c);
				u.setInputGainDb(24);
				u.prepare(48000, 2);
				double peakOut = 0;
				bool finite = true;
				for (int i = 0; i < 28800; ++i) {
					const double y = u.processSample(s.f(double(i) / 48000));
					finite = finite && std::isfinite(y);
					peakOut = std::max(peakOut, std::abs(y));
				}
				++runs;
				const auto st = u.stats();
				failures += st.failures;
				if (st.failures > 0 || !finite || peakOut >= std::pow(10.0, 14.0 / 20)) {
					++problems;
					std::printf("INPUT +24 gain %.1f peak %.1f %-14s: %" PRId64 " unconverged, peak %.2f, %s\n", gain, peak, s.name, st.failures, peakOut,
					            finite ? "finite" : "NOT FINITE");
				}
			}
	// COMPRESS (later units' rear switch, R7 shorted) at the knobs' ends
	for (double gain : ends)
		for (double peak : ends)
			for (const auto &s : sigs) {
				la2a::Unit u;
				la2a::Controls c;
				c.gain = gain;
				c.peak = peak;
				c.compress = true;
				u.setControls(c);
				u.prepare(48000, 2);
				const size_t n = size_t(0.6 * 48000);
				double peakOut = 0;
				bool finite = true;
				for (size_t i = 0; i < n; ++i) {
					const double y = u.processSample(s.f(double(i) / 48000));
					finite = finite && std::isfinite(y);
					peakOut = std::max(peakOut, std::abs(y));
				}
				++runs;
				const auto st = u.stats();
				failures += st.failures;
				if (st.failures > 0 || !finite || peakOut >= std::pow(10.0, 14.0 / 20)) {
					++problems;
					std::printf("compress, gain %.1f peak %.1f %-14s: %" PRId64 " unconverged, peak %.2f, %s\n", gain, peak, s.name, st.failures, peakOut,
					            finite ? "finite" : "NOT FINITE");
				}
			}
	// STEREO PARALLEL: a linked pair at the knobs' ends, each signal on the left and the right silent
	for (double gain : ends)
		for (double peak : ends)
			for (const auto &s : sigs) {
				la2a::Unit a({}, true), b({}, true);
				a.setSeed(0);
				b.setSeed(1);
				la2a::Controls c;
				c.gain = gain;
				c.peak = peak;
				for (auto *u : {&a, &b}) {
					u->setControls(c);
					u->prepare(48000, 2);
				}
				const int n = int(0.6 * 48000);
				std::vector<float> inA(static_cast<size_t>(n)), inB(static_cast<size_t>(n), 0.0f), outA(static_cast<size_t>(n)), outB(static_cast<size_t>(n));
				for (int i = 0; i < n; ++i)
					inA[size_t(i)] = float(s.f(i / 48000.0));
				la2a::Unit::processLinked(a, b, inA.data(), inB.data(), outA.data(), outB.data(), n);
				double peakOut = 0;
				bool finite = true;
				for (int i = 0; i < n; ++i)
					for (float y : {outA[size_t(i)], outB[size_t(i)]}) {
						finite = finite && std::isfinite(y);
						peakOut = std::max(peakOut, double(std::abs(y)));
					}
				++runs;
				const long fails = a.stats().failures + b.stats().failures;
				failures += fails;
				if (fails > 0 || !finite || peakOut >= std::pow(10.0, 14.0 / 20)) {
					++problems;
					std::printf("linked, gain %.1f peak %.1f %-14s: %ld unconverged, peak %.2f, %s\n", gain, peak, s.name, fails, peakOut,
					            finite ? "finite" : "NOT FINITE");
				}
			}
	// POWER on: from cold (a minute off: the cathodes at 5 %; 30 s, all the way warm) and after a second
	// off (still warm; 14 s)
	for (double offSeconds : {60.0, 1.0})
		for (double gain : {0.0, 1.0})
			for (double peak : {0.0, 1.0})
				for (const auto &s : sigs) {
					la2a::Unit u;
					la2a::Controls c;
					c.gain = gain;
					c.peak = peak;
					u.setControls(c);
					u.prepare(48000, 2);
					u.powerOff();
					u.cool(int(offSeconds * 48000));
					u.powerOn();
					const size_t n = size_t((offSeconds > 10 ? 30 : 14) * 48000);
					double peakOut = 0;
					bool finite = true;
					for (size_t i = 0; i < n; ++i) {
						const double y = u.processSample(s.f(double(i) / 48000));
						finite = finite && std::isfinite(y);
						peakOut = std::max(peakOut, std::abs(y));
					}
					++runs;
					const auto st = u.stats();
					failures += st.failures;
					const bool bounded = peakOut < std::pow(10.0, 14.0 / 20);
					if (st.failures > 0 || !finite || !bounded || u.warming()) {
						++problems;
						std::printf("power on after %.0f s off, gain %.1f peak %.1f %-14s: %" PRId64 " unconverged, peak %.2f, %s%s\n", offSeconds, gain,
						            peak, s.name, st.failures, peakOut, finite ? "finite" : "NOT FINITE", u.warming() ? ", still warming" : "");
					}
				}
	std::printf("%ld runs, %ld unconverged samples, %ld with a problem\n", runs, failures, problems);
	return problems == 0 ? 0 : 1;
}
