// a3630corners: the controls' extremes. THRESHOLD and RATIO at their ends and middle, OUTPUT, GATE
// THRESHOLD, ATTACK and RELEASE at their ends, PEAK and STEREO LINK both ways, with a loud low tone, a
// loud high one, a slammed square and silence on channel A and a tone on B, at 44.1 and 48 kHz: the
// output finite and bounded (the output stage's swing: about +22 dBu, 0 dBFS; checked at +6 dB over
// it), and silence in, only the hiss out (under -60 dBFS: no oscillation). The model solves nothing
// implicitly (docs/circuit.md), so there is nothing to leave unconverged. Then POWER: off and on
// again at the knobs' ends with each signal, off for a moment and for a minute: the same, and the
// output silent once the rails are down.
#include "a3630/core/unit.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace {

struct Sig {
	const char *name;
	std::function<double(double)> f;
};

struct Result {
	double peak = 0, tail = 0;
	bool finite = true;
};

Result run(a3630::Unit &u, const Sig &s, double rate, double seconds)
{
	Result r;
	const int n = int(seconds * rate);
	std::vector<float> a(256), b(256), oa(256), ob(256);
	for (int i = 0; i < n; i += 256) {
		const int m = std::min(256, n - i);
		for (int k = 0; k < m; ++k) {
			const double t = double(i + k) / rate;
			a[size_t(k)] = float(s.f(t));
			b[size_t(k)] = float(0.3 * std::sin(2 * M_PI * 330 * t));
		}
		u.process(a.data(), b.data(), oa.data(), ob.data(), m);
		for (int k = 0; k < m; ++k) {
			const double y = oa[size_t(k)];
			r.finite = r.finite && std::isfinite(y) && std::isfinite(ob[size_t(k)]);
			r.peak = std::max({r.peak, std::abs(y), double(std::abs(ob[size_t(k)]))});
			if (i + k > n / 2)
				r.tail = std::max(r.tail, std::abs(y));
		}
	}
	return r;
}

} // namespace

int main()
{
	const std::vector<Sig> sigs = {
		{"silence", [](double) { return 0.0; }},
		{"40 Hz 0 dBFS", [](double t) { return std::sin(2 * M_PI * 40 * t); }},
		{"9 kHz -6 dBFS", [](double t) { return 0.5 * std::sin(2 * M_PI * 9000 * t); }},
		{"square 0 dBFS", [](double t) { return std::fmod(t * 110, 1.0) < 0.5 ? 1.0 : -1.0; }},
	};
	const double bound = 2.0; // +6 dB over full scale
	long problems = 0, runs = 0;
	for (double rate : {44100.0, 48000.0})
		for (double thr : {0.0, 0.5, 1.0})
			for (double ratio : {0.0, 0.5, 1.0})
				for (double out : {0.0, 1.0})
					for (double gate : {0.0, 1.0})
						for (double att : {0.0, 1.0})
							for (double rel : {0.0, 1.0})
								for (int peak = 0; peak < 2; ++peak)
									for (int link = 0; link < 2; ++link)
										for (const auto &s : sigs) {
											a3630::Controls c;
											for (auto &cc : c.ch) {
												cc.threshold = thr;
												cc.ratio = ratio;
												cc.output = out;
												cc.gateThreshold = gate;
												cc.attack = att;
												cc.release = rel;
												cc.peak = peak != 0;
											}
											c.link = link != 0;
											a3630::Unit u;
											u.setControls(c);
											u.prepare(rate, 2);
											const auto r = run(u, s, rate, 0.4);
											++runs;
											const bool silentOk = std::string(s.name) != "silence" || r.tail < 1e-3;
											if (!r.finite || r.peak >= bound || !silentOk) {
												++problems;
												std::printf("%5.0f Hz thr %.1f ratio %.1f out %.0f gate %.0f att %.0f rel %.0f %s%s %-14s: peak %.2f, %s%s\n",
												            rate, thr, ratio, out, gate, att, rel, peak ? "PEAK" : "RMS", link ? " LINK" : "", s.name, r.peak,
												            r.finite ? "finite" : "NOT FINITE", silentOk ? "" : ", noise in silence");
											}
										}
	// POWER: off for a moment and for a minute, then on, at the knobs' ends
	for (double offSeconds : {0.2, 60.0})
		for (double thr : {0.0, 1.0})
			for (double out : {0.0, 1.0})
				for (const auto &s : sigs) {
					a3630::Controls c;
					for (auto &cc : c.ch) {
						cc.threshold = thr;
						cc.output = out;
					}
					a3630::Unit u;
					u.setControls(c);
					u.prepare(48000, 2);
					u.powerOff();
					const auto off = run(u, s, 48000, offSeconds);
					const bool darkOk = offSeconds < 1 || u.dark();
					u.powerOn();
					const auto on = run(u, s, 48000, 2.0);
					++runs;
					if (!off.finite || !on.finite || off.peak >= bound || on.peak >= bound || !darkOk || u.rail() < 14.9) {
						++problems;
						std::printf("power on after %.1f s off, thr %.0f out %.0f %-14s: peak %.2f / %.2f, rail %.2f%s\n", offSeconds, thr, out, s.name,
						            off.peak, on.peak, u.rail(), darkOk ? "" : ", rails still up after a minute");
					}
				}
	std::printf("%ld runs, %ld with a problem\n", runs, problems);
	return problems == 0 ? 0 : 1;
}
