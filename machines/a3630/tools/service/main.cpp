// a3630service: the service manual's QC procedure (sections 4.10-4.40) and the reference manual's
// specifications (1.10) run on the model, one line each: ok or FAIL, the figure, the manual's.
// tools/service/check.py runs it.
//
//   a3630service [--rate HZ] [--verbose]
//
// The QC's levels are the distortion analyzer's output in volts rms into the input jack; its knob
// settings are Figures 2 and 3 (page 5-6): THRESHOLD and RATIO fully clockwise, ATTACK, RELEASE,
// gate THRESHOLD and RATE fully counter-clockwise, OUTPUT at its centre. A switch's arrow on the
// figures is its position: on the main board up = in; the LED board is drawn from its other side
// (down = in), as the text's "press ... OUT" steps that follow each figure confirm.
#include "a3630/core/unit.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace {

using a3630::Controls;
using a3630::Unit;

double g_rate = 48000;
bool g_verbose = false;
int g_fail = 0, g_known = 0;

// known: a miss docs/improvements.md already carries as out of tolerance, with its evidence; it is
// printed as KNOWN and doesn't fail the run (it fails again if it starts passing, so the note goes).
void check(const char *name, bool ok, const std::string &got, const char *manual, const char *known = nullptr)
{
	if (known != nullptr) {
		g_known += !ok;
		g_fail += ok;
		std::printf("%s  %s: %s (%s)%s%s\n", ok ? "PASS" : "KNOWN", name, got.c_str(), manual, ok ? " -- passes now: take it off the known list" : "  -- ",
		            ok ? "" : known);
		return;
	}
	g_fail += !ok;
	std::printf("%s  %s: %s (%s)\n", ok ? "ok  " : "FAIL", name, got.c_str(), manual);
}

constexpr const char *kKnownGr = "improvements.md, \"QC 4.30: all GR LEDs\"";
constexpr const char *kKnownIo = "improvements.md, \"QC 4.20: GREEN at 0.3 and 0.1 V\"";

std::string fmt(const char *f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char *f, ...)
{
	char b[512];
	va_list ap;
	va_start(ap, f);
	std::vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	return b;
}

// Volts rms at the jack to a sample (0 dBFS peak = +22 dBu).
double sampleOfVolts(double vrms) { return vrms * std::sqrt(2.0) / a3630::dbuToPeakVolts(a3630::kFullScaleDbu); }
double voltsOfDbu(double dbu) { return 0.7746 * std::pow(10, dbu / 20); }

// One channel of the unit on the bench: a sine into it, the other input silent.
struct Bench {
	Unit u;
	Controls c;
	int ch = 0;
	double hz = 1000, vrms = 0, phase = 0;
	std::vector<double> out; // the driven channel's output, kept when recording

	Bench()
	{
		u.setSeed(1);
		u.prepare(g_rate, 2);
		u.setControls(c);
	}
	void set(const std::function<void(Controls &)> &f)
	{
		f(c);
		u.setControls(c);
	}
	void run(double seconds, bool record = false)
	{
		const int n = int(seconds * g_rate);
		std::vector<float> in[2] = {std::vector<float>(256, 0.0f), std::vector<float>(256, 0.0f)}, o[2] = {std::vector<float>(256), std::vector<float>(256)};
		const double a = sampleOfVolts(vrms), w = 2 * M_PI * hz / g_rate;
		if (record)
			out.clear();
		for (int i = 0; i < n; i += 256) {
			const int m = std::min(256, n - i);
			for (int k = 0; k < m; ++k) {
				in[ch][size_t(k)] = float(a * std::sin(phase));
				phase = std::fmod(phase + w, 2 * M_PI);
			}
			u.process(in[0].data(), in[1].data(), o[0].data(), o[1].data(), m);
			if (record)
				for (int k = 0; k < m; ++k)
					out.push_back(o[ch][size_t(k)]);
		}
	}
	const a3630::Lamps &lamps(int c2 = -1) const { return u.lamps(c2 < 0 ? ch : c2); }
	static int count(const std::array<float, 12> &v, int from = 0, int to = 12)
	{
		int n = 0;
		for (int i = from; i < to; ++i)
			n += v[size_t(i)] > 0.5f;
		return n;
	}
	int io(int from = 0, int to = 12) const { return count(lamps().io, from, to); }
	int greens() const { return io(0, 6); }
	int yellows() const { return io(6, 9); }
	int reds() const { return io(9, 12); }
	int gr(int c2 = -1) const { return count(lamps(c2).gr); }

	double thd() const
	{
		const size_t n = size_t(std::round(std::max(4.0, 0.2 * hz) / hz * g_rate));
		const size_t from = out.size() - n;
		auto tone = [&](double f) {
			std::complex<double> s = 0;
			for (size_t i = 0; i < n; ++i)
				s += out[from + i] * std::polar(1.0, -2 * M_PI * f * double(i) / g_rate);
			return std::abs(s);
		};
		double h = 0;
		for (int k = 2; k <= 9 && k * hz < g_rate / 2; ++k)
			h += std::pow(tone(k * hz), 2);
		return std::sqrt(h) / tone(hz);
	}
};

// Figure 2 (4.10) and Figure 3 (4.20 on) for one channel.
void figure(Controls &c, int ch, bool fig3)
{
	auto &k = c.ch[ch];
	k.threshold = 1;
	k.ratio = 1;
	k.attack = 0;
	k.release = 0;
	k.output = 0.5;
	k.gateThreshold = 0;
	k.gateRate = 0;
	k.peak = fig3;          // S4: out on Figure 2, in on Figure 3
	k.softKnee = !fig3;     // S5: out (soft) on Figure 2, in (hard) on Figure 3
	k.monitorOutput = false; // S9: in (INPUT) on both
	k.bypass = fig3;        // S10: out on Figure 2, in on Figure 3
	k.minus10 = false;
}

// The lowest level (dBu, to 0.05 dB) for which pred holds, pred false below it.
double lowestLevel(Bench &b, double lo, double hi, const std::function<bool()> &pred)
{
	for (int i = 0; i < 12; ++i) {
		const double mid = 0.5 * (lo + hi);
		b.vrms = voltsOfDbu(mid);
		b.run(0.4);
		(pred() ? hi : lo) = mid;
	}
	return hi;
}

// The knob position where pred turns true as knob rises (pred false at lo, true at hi).
double knobWhere(Bench &b, double lo, double hi, double settle, const std::function<void(double)> &set, const std::function<bool()> &pred)
{
	for (int i = 0; i < 12; ++i) {
		const double mid = 0.5 * (lo + hi);
		set(mid);
		b.run(settle);
		(pred() ? hi : lo) = mid;
	}
	return hi;
}

// How long until pred holds, run in 10 ms steps (seconds; -1 if not within limit).
double timeUntil(Bench &b, double limit, const std::function<bool()> &pred)
{
	for (double t = 0; t <= limit; t += 0.01) {
		if (pred())
			return t;
		b.run(0.01);
	}
	return -1;
}

// The gain reduction that lights the last GR LED (-30): N at the top tap, through R80 into the EC+
// node with nothing else moving it.
double grForAll()
{
	Bench b;
	b.set([](Controls &c) {
		figure(c, 0, true);
		c.ch[0].bypass = false;
		c.ch[0].threshold = 0;
	});
	b.vrms = 0.05;
	for (int i = 0; i < 40 && b.gr() < 12; ++i) {
		b.vrms *= 1.122;
		b.run(0.4);
	}
	return b.u.gainReductionDb(0);
}

// "Set Distortion Analyzer to 1KHz, 1V output. Adjust the output level ... until all of the YELLOW
// INPUT/OUTPUT LEDs are ON": from 1 V, the least change that lights all three steadily (0.3 dB past
// the last one's edge), in dBu.
double allYellow(Bench &b)
{
	b.vrms = 1.0;
	b.run(0.4);
	if (b.yellows() == 3 && b.reds() == 0)
		return 20 * std::log10(1.0 / 0.7746);
	const double lo = lowestLevel(b, -10, 15, [&] { return b.yellows() == 3; });
	return lo + 0.3;
}

void qc410()
{
	std::printf("-- 4.10 Distortion Adjustments (Figure 2)\n");
	Bench b;
	b.set([](Controls &c) { figure(c, 0, false); });
	const double l1 = allYellow(b);
	b.vrms = voltsOfDbu(l1);
	b.run(1.0, true);
	const double thd = 100 * b.thd();
	check("1 kHz THD, all YELLOW lit, R24 trimmed", thd <= 0.08, fmt("%.4f %% at %.2f V (%+.1f dBu)", thd, voltsOfDbu(l1), l1), "<= 0.08 %");
	b.hz = 100;
	b.set([](Controls &c) { c.ch[0].peak = true; });
	const double thr = 1 - knobWhere(b, 0, 1, 0.6, [&](double x) { b.set([&](Controls &c) { c.ch[0].threshold = 1 - x; }); }, [&] { return b.gr() >= 7; });
	b.set([&](Controls &c) { c.ch[0].threshold = thr; });
	b.run(1.0, true);
	const double thd100 = 100 * b.thd();
	check("100 Hz THD, PEAK, 7 red GR LEDs, R7 trimmed", thd100 <= 0.6, fmt("%.3f %% (THRESHOLD %.3f, %d LEDs, %.1f dB GR)", thd100, thr, b.gr(), b.u.gainReductionDb(0)),
	      "<= 0.6 %");
}

void qc420()
{
	std::printf("-- 4.20 Input/Output Level Test (Figure 3)\n");
	Bench b;
	b.set([](Controls &c) { figure(c, 0, true); });
	const double l1 = allYellow(b);
	b.vrms = voltsOfDbu(l1);
	b.run(0.5);
	const int in = b.io();
	b.set([](Controls &c) { c.ch[0].monitorOutput = true; });
	b.run(0.5);
	check("INPUT/OUTPUT switch OUT, in bypass: the LEDs stay the same", b.io() == in, fmt("%d LEDs -> %d at %.2f V", in, b.io(), voltsOfDbu(l1)), "the same");
	for (double hz : {20000.0, 20.0}) {
		b.hz = hz;
		b.run(1.0);
		check(hz > 1000 ? "20 kHz at that level" : "20 Hz at that level", b.yellows() >= 2 && b.yellows() <= 3, fmt("%d YELLOW", b.yellows()), "2 or 3 YELLOW");
	}
	b.hz = 1000;
	b.set([](Controls &c) { c.ch[0].bypass = false; });
	// "Rotate the OUTPUT knob until all of the YELLOW LEDs are on": from its centre, the least turn
	// that does it (none if they are on already).
	const auto setOut = [&](double x) { b.set([&](Controls &c) { c.ch[0].output = x; }); };
	b.run(0.4);
	double out = 0.5;
	if (b.yellows() < 3)
		out = knobWhere(b, 0.5, 0.8, 0.4, setOut, [&] { return b.yellows() == 3; }) + 0.002;
	else if (b.reds() > 0)
		out = 0.5 - knobWhere(b, 0.0, 0.3, 0.4, [&](double x) { setOut(0.5 - x); }, [&] { return b.reds() == 0; }) - 0.002;
	setOut(out);
	// how many dB more the input needs for `want` GREEN LEDs (0 if it has them)
	const auto shortBy = [&](double vrms, int want) {
		const double at = 20 * std::log10(vrms / 0.7746);
		b.vrms = vrms;
		b.run(0.6);
		const int got = b.greens();
		if (got == want)
			return 0.0;
		const double need = got < want ? lowestLevel(b, at, at + 6, [&] { return b.greens() >= want; }) - at
		                               : at - lowestLevel(b, at - 6, at, [&] { return b.greens() >= want + 1; });
		return need;
	};
	const double s3 = shortBy(0.3, 5), s1 = shortBy(0.1, 3);
	check("0.3 V: 5 GREEN, 0.1 V: 3 GREEN", s3 == 0 && s1 == 0, fmt("off by %.2f and %.2f dB (OUTPUT %.3f)", s3, s1, out), "5 and 3", kKnownIo);
}

void qc430()
{
	std::printf("-- 4.30 Function Test (Figure 3)\n");
	Bench b;
	b.set([](Controls &c) {
		figure(c, 0, true);
		c.ch[0].bypass = false;
		c.ch[0].monitorOutput = true;
	});
	b.vrms = 0.3;
	b.set([](Controls &c) { c.ch[0].output = 1; });
	b.run(0.6);
	check("0.3 V, OUTPUT fully clockwise: every I/O LED on", b.io() == 12, fmt("%d", b.io()), "12");
	int prev = b.io(), worstStep = 0;
	for (int k = 1; k <= 400; ++k) {
		b.set([&](Controls &c) { c.ch[0].output = 1 - k / 400.0; });
		b.run(0.03);
		worstStep = std::max(worstStep, prev - b.io());
		prev = b.io();
	}
	check("OUTPUT slowly counter-clockwise: the LEDs go off one at a time", worstStep <= 1 && prev == 0, fmt("most at once %d, %d left", worstStep, prev), "one at a time");
	b.set([](Controls &c) {
		c.ch[0].output = 0.5;
		c.ch[0].threshold = 0;
	});
	b.run(1.0);
	check("THRESHOLD counter-clockwise: every GR LED on, every I/O LED off", b.gr() == 12 && b.io() == 0,
	      fmt("GR %d (%.1f dB; the -30 LED wants %.1f), I/O %d", b.gr(), b.u.gainReductionDb(0), grForAll(), b.io()), "12 and 0", kKnownGr);
	b.set([](Controls &c) {
		c.ch[0].ratio = 1;
		c.ch[0].release = 1;
	});
	b.run(0.5);
	b.set([](Controls &c) { c.ch[0].threshold = 1; });
	const double slow = timeUntil(b, 10, [&] { return b.gr() == 0; });
	b.set([](Controls &c) {
		c.ch[0].peak = false;
		c.ch[0].threshold = 0;
	});
	b.run(1.0);
	const bool allOn = b.gr() == 12;
	b.set([](Controls &c) { c.ch[0].threshold = 1; });
	const double quick = timeUntil(b, 10, [&] { return b.gr() == 0; });
	check("RELEASE clockwise, PEAK: the GR LEDs slowly turn off", slow >= 1.0, fmt("all off after %.2f s", slow), "slowly");
	check("RMS: every GR LED on", allOn, fmt("%d", allOn ? 12 : 11), "12", kKnownGr);
	check("RMS: then THRESHOLD clockwise, quickly off", quick >= 0 && quick <= 0.5, fmt("all off after %.2f s", quick), "quickly");
	b.set([](Controls &c) { c.ch[0].release = 0; });
	const double thr = 1 - knobWhere(b, 0, 1, 0.8, [&](double x) { b.set([&](Controls &c) { c.ch[0].threshold = 1 - x; }); }, [&] { return b.gr() >= 1; });
	b.set([&](Controls &c) { c.ch[0].threshold = thr; });
	b.run(1.0);
	const int hard = b.gr();
	b.set([](Controls &c) { c.ch[0].softKnee = true; });
	b.run(1.0);
	const int soft = b.gr();
	check("1 GR LED on HARD KNEE, then SOFT KNEE: 5 or 6", hard == 1 && soft >= 5 && soft <= 6,
	      fmt("%d -> %d (%.1f dB GR)", hard, soft, b.u.gainReductionDb(0)), "5 or 6");
	b.vrms = 0.1;
	b.run(0.5);
	const bool openBefore = b.lamps().open > 0.5f;
	b.set([](Controls &c) { c.ch[0].gateThreshold = 1; });
	const double fast = timeUntil(b, 5, [&] { return b.lamps().open < 0.5f && b.lamps().close > 0.5f; });
	check("0.1 V, gate THRESHOLD clockwise: OPEN quickly off, CLOSE quickly on", openBefore && fast >= 0 && fast <= 0.1,
	      fmt("%s, after %.2f s", openBefore ? "was open" : "was closed", fast), "quickly");
	b.set([](Controls &c) {
		c.ch[0].gateRate = 1;
		c.ch[0].gateThreshold = 0;
	});
	b.run(3.0);
	b.set([](Controls &c) { c.ch[0].gateThreshold = 1; });
	const double slowGate = timeUntil(b, 10, [&] { return b.lamps().open < 0.1f && b.lamps().close > 0.9f; });
	check("RATE clockwise: OPEN slowly off, CLOSE slowly on", slowGate >= 0.5, fmt("after %.2f s", slowGate), "slowly");
}

void qc440()
{
	std::printf("-- 4.40 Stereo Mode Test (Figure 3, channel B driven)\n");
	Bench b;
	b.ch = 1;
	b.set([](Controls &c) {
		figure(c, 0, true);
		figure(c, 1, true);
		c.ch[0].bypass = c.ch[1].bypass = false;
		c.link = true;
	});
	b.vrms = 0.3;
	b.run(0.5);
	b.set([](Controls &c) { c.ch[0].threshold = 0; });
	b.run(1.0);
	check("STEREO LINK, A's THRESHOLD counter-clockwise: every A and B GR LED on", b.gr(0) == 12 && b.gr(1) == 12, fmt("A %d, B %d", b.gr(0), b.gr(1)), "12 and 12",
	      kKnownGr);
	b.vrms = 0.1;
	b.run(0.5);
	b.set([](Controls &c) { c.ch[0].gateThreshold = 1; });
	b.run(0.5);
	const auto &la = b.lamps(0), &lb = b.lamps(1);
	check("A's gate THRESHOLD clockwise: A and B OPEN off, CLOSE on", la.open < 0.5f && la.close > 0.5f && lb.open < 0.5f && lb.close > 0.5f,
	      fmt("A open %.2f close %.2f, B open %.2f close %.2f", la.open, la.close, lb.open, lb.close), "both closed");
}

void specs()
{
	std::printf("-- Reference manual 1.10 specifications\n");
	using namespace a3630;
	check("Compression threshold range", std::abs(thresholdDbu(0) + 40) <= 3 && std::abs(thresholdDbu(1) - 20) <= 3,
	      fmt("%.1f to %+.1f dBu", thresholdDbu(0), thresholdDbu(1)), "-40 to +20 dBu");
	check("Compression ratio", std::abs(ratioValue(0) - 1) < 0.05 && ratioValue(1) > 50, fmt("%.2f:1 to %.0f:1", ratioValue(0), std::min(ratioValue(1), 1e6)),
	      "1:1 to inf:1");
	check("Output gain control range", outputDb(0) <= -20 && outputDb(1) >= 20, fmt("%+.1f to %+.1f dB", outputDb(0), outputDb(1)), "-20 to +20 dB, nominal");
	const double gOff = gateThresholdDbu(0.0), gTop = gateThresholdDbu(1.0);
	check("Gate threshold range", std::isinf(gOff) || gOff < -60, fmt("%s to %+.1f dBu", std::isinf(gOff) ? "open" : fmt("%.1f dBu", gOff).c_str(), gTop),
	      "continuously open to -10 dBu");
	// Frequency response at +4 dBu, nothing compressing.
	double worst = 0;
	std::string at;
	for (double hz : {10.0, 20.0, 1000.0, 20000.0}) {
		Bench b;
		b.set([](Controls &c) { figure(c, 0, false); });
		b.hz = hz;
		b.vrms = voltsOfDbu(-6);
		b.run(std::max(1.0, 20 / hz), true);
		double s = 0;
		const size_t n = size_t(std::round(std::max(4.0, 0.2 * hz) / hz * g_rate));
		for (size_t i = b.out.size() - n; i < b.out.size(); ++i)
			s += b.out[i] * b.out[i];
		const double db = 20 * std::log10(std::sqrt(s / double(n)) / (sampleOfVolts(b.vrms) / std::sqrt(2.0)));
		at += fmt("%s%.0f Hz %+.2f", at.empty() ? "" : ", ", hz, db);
		worst = std::min(worst, db - 0.83);
	}
	check("Frequency response (re +0.83 dB at 1 kHz)", worst >= -0.5, at, "10 Hz-30 kHz 0/-0.5 dB");
	// Distortion: +4 dBu, 6 dB of compression, nominal (centre) attack and release.
	for (bool peak : {false, true}) {
		Bench b;
		b.set([&](Controls &c) {
			figure(c, 0, false);
			c.ch[0].attack = c.ch[0].release = 0.5;
			c.ch[0].ratio = 0.5;
			c.ch[0].peak = peak;
		});
		b.vrms = voltsOfDbu(4);
		const double thr = 1 - knobWhere(b, 0, 1, 1.0, [&](double x) { b.set([&](Controls &c) { c.ch[0].threshold = 1 - x; }); },
		                                 [&] { return b.u.gainReductionDb(0) >= 6; });
		b.set([&](Controls &c) { c.ch[0].threshold = thr; });
		b.run(2.0, true);
		const double thd = 100 * b.thd();
		check(peak ? "THD at +4 dBu, 6 dB GR, PEAK" : "THD at +4 dBu, 6 dB GR, RMS", thd < 0.05, fmt("%.4f %% (%.1f dB GR)", thd, b.u.gainReductionDb(0)), "< 0.05 %");
	}
}

} // namespace

int main(int argc, char **argv)
{
	for (int i = 1; i < argc; ++i) {
		const std::string s = argv[i];
		if (s == "--rate" && i + 1 < argc)
			g_rate = std::atof(argv[++i]);
		else if (s == "--verbose")
			g_verbose = true;
	}
	qc410();
	qc420();
	qc430();
	qc440();
	specs();
	if (g_fail)
		std::printf("%d failed%s\n", g_fail, g_known ? fmt(", %d known", g_known).c_str() : "");
	else
		std::printf(g_known ? "all pass but %d known (improvements.md)\n" : "all pass\n", g_known);
	return g_fail ? 1 : 0;
}
