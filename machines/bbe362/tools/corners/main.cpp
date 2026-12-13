// bbe362corners: the controls' extremes. Every corner of LO CONTOUR, PROCESS, FUNCTION and INPUT with
// loud, quiet, DC-stepped and full-scale square inputs: the output finite and within the jacks'
// swing, silence in giving exact zeros without the hiss, NaN and inf taken as silence, and the hiss
// alone (no input) at its level.
//   bbe362corners
#include "bbe362/core/unit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <limits>
#include <vector>

namespace {
constexpr double kPi = 3.14159265358979323846;
int g_fail = 0;

void check(bool ok, const char *what, double v = 0)
{
	std::printf("  [%s] %s (%.4g)\n", ok ? "ok" : "FAIL", what, v);
	if (!ok)
		++g_fail;
}

struct Result {
	double peak = 0;
	bool finite = true;
	double hissDb = -400;
};

Result run(const bbe362::Controls &c, double inputDb, bool hiss, double seconds, const std::function<float(double)> &gen)
{
	bbe362::Unit u;
	u.setControls(c);
	u.setInputGainDb(inputDb);
	u.setSeed(7);
	u.setHiss(hiss);
	u.prepare(48000, 2);
	const int n = int(seconds * 48000);
	std::vector<float> a(256), b(256);
	Result r;
	for (int i = 0; i < n; i += 256) {
		const int m = std::min(256, n - i);
		for (int k = 0; k < m; ++k)
			a[size_t(k)] = b[size_t(k)] = gen((i + k) / 48000.0);
		float *io[2] = {a.data(), b.data()};
		u.process(io, 2, m);
		for (int k = 0; k < m; ++k)
			for (float v : {a[size_t(k)], b[size_t(k)]}) {
				r.finite = r.finite && std::isfinite(v);
				r.peak = std::max(r.peak, double(std::abs(v)));
			}
	}
	return r;
}
} // namespace

int main()
{
	const double knobs[] = {0, 1};
	const double inputs_db[] = {-12, 0, 24}; // INPUT's ends and its default
	struct Input {
		const char *name;
		std::function<float(double)> f;
	};
	const Input inputs[] = {
		{"full-scale square 40 Hz", [](double t) { return std::fmod(t * 40, 1.0) < 0.5 ? 1.0f : -1.0f; }},
		{"full-scale sine 12 kHz", [](double t) { return float(std::sin(2 * kPi * 12000 * t)); }},
		{"quiet sine 1 kHz (-60 dBFS)", [](double t) { return float(0.001 * std::sin(2 * kPi * 1000 * t)); }},
		{"DC step to full scale", [](double t) { return t > 0.1 ? 1.0f : 0.0f; }},
	};
	std::printf("Corners: bounded and finite\n");
	double worstPeak = 0;
	bool allFinite = true;
	for (double lo : knobs)
		for (double pr : knobs)
			for (bool in : {true, false})
				for (double lv : inputs_db)
					for (const auto &x : inputs) {
						bbe362::Controls c;
						c.lo = lo;
						c.process = pr;
						c.in = in;
						const auto r = run(c, lv, true, 0.5, x.f);
						allFinite = allFinite && r.finite;
						// Pin 15 swings 10.5 V; C9 can hold a swing's charge after a lopsided burst, so the jack
						// reaches twice that at most; and a clipped edge band-limited back to the host's rate
						// rings over it (the half-band filters' overshoot): 10 % more.
						const double vfs = bbe362::dbuToPeakVolts(bbe362::kDefaultLevelDbu); // 0 dBFS out
						const double limit = 2 * 10.5 * 1.1 / vfs;
						if (r.peak > limit) {
							std::printf("    over: lo %.0f process %.0f %s input %+.0f dB %s: %.3f > %.3f\n", lo, pr, in ? "IN" : "OUT", lv, x.name, r.peak, limit);
							++g_fail;
						}
						worstPeak = std::max(worstPeak, r.peak * vfs);
					}
	check(allFinite, "every corner finite");
	check(worstPeak < 2 * 10.5 * 1.1, "every corner within the jacks' reach (worst, volts)", worstPeak);

	std::printf("Silence\n");
	{
		bbe362::Controls c;
		c.lo = 1;
		c.process = 1;
		const auto r = run(c, 0, false, 1.0, [](double) { return 0.0f; });
		check(r.peak == 0, "silence in, no hiss: exact zeros", r.peak);
		const auto n = run(c, 0, false, 1.0, [](double t) {
			return t < 0.5 ? (int(t * 1000) % 2 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity()) : 0.0f;
		});
		check(n.finite && n.peak == 0, "NaN and inf in: taken as silence", n.peak);
	}

	std::printf("Hiss\n");
	{
		for (bool in : {true, false}) {
			bbe362::Controls c;
			c.in = in;
			bbe362::Unit u;
			u.setControls(c);
			u.setSeed(3);
			u.prepare(48000, 2);
			std::vector<float> a(48000, 0.0f), b(48000, 0.0f);
			float *io[2] = {a.data(), b.data()};
			u.process(io, 2, 48000);
			double s = 0;
			for (int i = 24000; i < 48000; ++i)
				s += double(a[size_t(i)]) * a[size_t(i)];
			const double dbfs = 10 * std::log10(s / 24000);
			const double dbu = dbfs + 20 * std::log10(bbe362::dbuToPeakVolts(8) / 0.7745966692414834);
			std::printf("    FUNCTION %s: %.1f dBFS rms, %.1f dBu (unweighted, to 24 kHz)\n", in ? "IN " : "OUT", dbfs, dbu);
			check(in ? dbu > -95 && dbu < -85 : dbu > -115 && dbu < -100, in ? "IN: the hiss near the manual's -90 dBu" : "OUT: the buffer's hiss alone", dbu);
		}
	}
	std::printf(g_fail == 0 ? "\nAll corners hold.\n" : "\n%d corners failed.\n", g_fail);
	return g_fail == 0 ? 0 : 1;
}
