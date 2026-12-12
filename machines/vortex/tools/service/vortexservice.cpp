// vortexservice: the service manual's audio performance tests (3-14 to 3-15) through the unit as the
// plugin runs it, at 96 kHz.
//
//   vortexservice ROM [--verbose]
//
// Setup as the manual's: INPUT fully clockwise, powered on holding A/B and REGISTER/PRESET, test 5
// (the audio test: the display reads "5"). The oscillator into one input (the jacks' switches feed
// it to both), the analyzer on that side's output: 100K, except the gain test's 600 ohms; its 22 Hz
// to 22 kHz band for the noise and THD+N tests, off for the gain and the response. Levels in dBV (1 V
// rms) at the jacks: the host's scale is the unit's (core/unit.h, 0 dBFS = +4 dBu, a sine's peak).
//
//   gain              1 kHz at -28 dBV: ".5dBV +/- 1dBm" into 600 ohms; read in dBm, as its
//                     tolerance (0.775 V rms: in dBV the window would sit 2.2 dB higher)
//   signal to noise   no signal: under -76 dBV, over -100 dBV
//   THD+N 1 kHz       -30 dBV: under 0.03 %, over 0.001 %
//   THD+N 10 kHz      -42 dBV: under 0.1 %, over 0.005 %
//   response          -42 dBV re 1 kHz: 20 Hz +1/-3, 100 Hz, 3, 8, 11 kHz +-1, 14 kHz +1/-3
#include "vortex/core/unit.h"
#include "vortex/tools/checks/panel.h"
#include "vortex/tools/common/wav.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace vortex;

namespace {

constexpr double kRate = 96000, kPi = 3.14159265358979323846;
int g_failed = 0;

void check(bool ok, const std::string &what)
{
	std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
	if (!ok)
		++g_failed;
}

// The analyzer's 22 Hz to 22 kHz: second-order Butterworth high-pass and low-pass (bilinear).
struct Band {
	analog::Biquad hp, lp;
	Band()
	{
		auto butter = [](analog::Biquad &f, double fc, bool high) {
			const double k = std::tan(kPi * fc / kRate), q = std::sqrt(0.5), d = 1 + k / q + k * k;
			if (high) {
				f.b0 = 1 / d, f.b1 = -2 / d, f.b2 = 1 / d;
			} else {
				f.b0 = k * k / d, f.b1 = 2 * k * k / d, f.b2 = k * k / d;
			}
			f.a1 = 2 * (k * k - 1) / d, f.a2 = (1 - k / q + k * k) / d;
		};
		butter(hp, 22, true);
		butter(lp, 22000, false);
	}
	double operator()(double x) { return lp(hp(x)); }
};

struct Bench {
	Unit &u;
	explicit Bench(Unit &unit) : u(unit) {}

	// `seconds` of a sine at `dbv` (under -900: silence) into both inputs, the side's output after
	// 1.5 s, through the analyzer's band if `band`, in volts at the jack (open)
	std::vector<double> run(int side, double hz, double dbv, double seconds, bool filtered)
	{
		const double amp = dbv > -900 ? std::pow(10.0, dbv / 20) * std::sqrt(2.0) / Unit::kVoltsFS : 0.0;
		const int settle = int(1.5 * kRate), total = settle + int(seconds * kRate);
		std::vector<float> in(512), l(512), r(512);
		std::vector<double> out;
		Band band;
		int at = 0;
		while (at < total) {
			const int n = std::min(512, total - at);
			for (int i = 0; i < n; ++i)
				in[size_t(i)] = float(amp * std::sin(2 * kPi * hz * double(at + i) / kRate));
			u.process(in.data(), in.data(), l.data(), r.data(), n);
			for (int i = 0; i < n; ++i) {
				const double v = double(side == 0 ? l[size_t(i)] : r[size_t(i)]) * Unit::kVoltsFS;
				const double y = filtered ? band(v) : v;
				if (at + i >= settle)
					out.push_back(y);
			}
			at += n;
		}
		return out;
	}
};

double rms(const std::vector<double> &x)
{
	double s = 0;
	for (const double v : x)
		s += v * v;
	return std::sqrt(s / double(x.size()));
}
double dbv(double volts) { return 20 * std::log10(volts + 1e-30); }

// The sine at hz fitted (least squares, with DC) and taken out: what's left over the whole, as the
// analyzer's THD+N
double thdn(const std::vector<double> &x, double hz)
{
	double ss = 0, cc = 0, sc = 0, sx = 0, cx = 0, s1 = 0, c1 = 0, x1 = 0;
	const double n = double(x.size());
	for (size_t i = 0; i < x.size(); ++i) {
		const double w = 2 * kPi * hz * double(i) / kRate, s = std::sin(w), c = std::cos(w);
		ss += s * s, cc += c * c, sc += s * c, sx += s * x[i], cx += c * x[i], s1 += s, c1 += c, x1 += x[i];
	}
	// normal equations for a s + b c + d
	const double m[3][4] = {{ss, sc, s1, sx}, {sc, cc, c1, cx}, {s1, c1, n, x1}};
	double a[3][4];
	std::memcpy(a, m, sizeof a);
	for (int i = 0; i < 3; ++i)
		for (int j = i + 1; j < 3; ++j) {
			const double f = a[j][i] / a[i][i];
			for (int k = i; k < 4; ++k)
				a[j][k] -= f * a[i][k];
		}
	double sol[3];
	for (int i = 2; i >= 0; --i) {
		double v = a[i][3];
		for (int k = i + 1; k < 3; ++k)
			v -= a[i][k] * sol[k];
		sol[i] = v / a[i][i];
	}
	double res = 0, tot = 0;
	for (size_t i = 0; i < x.size(); ++i) {
		const double w = 2 * kPi * hz * double(i) / kRate;
		const double e = x[i] - (sol[0] * std::sin(w) + sol[1] * std::cos(w) + sol[2]);
		res += e * e;
		tot += x[i] * x[i];
	}
	return std::sqrt(res / tot);
}

// The open jack's voltage into the analyzer's 600 ohms: U32's output through R78 + R69 and C48 into
// R64 || 600, against into R64 alone
double into600(double hz)
{
	using namespace analog;
	const std::complex<double> zc(0, -1 / (2 * kPi * hz * C48));
	const double rs = R78 + R69, rp = R64 * 600 / (R64 + 600);
	const auto loaded = rp / (rs + zc + rp), open = R64 / (rs + zc + R64);
	return std::abs(loaded / open);
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: vortexservice ROM [--verbose]\n");
		return 2;
	}
	const auto rom = wav::readFile(argv[1]);
	if (!Board::checkRom(rom)) {
		std::fprintf(stderr, "vortexservice: %s is not firmware v1.1\n", argv[1]);
		return 2;
	}
	const bool verbose = argc > 2 && std::strcmp(argv[2], "--verbose") == 0;

	Unit u(rom);
	u.factoryInitialize();
	Board &b = u.board();
	b.setSwitch(Board::kPresetReg, true);
	b.setSwitch(Board::kAB, true);
	u.powerOn(1.0);
	b.setSwitch(Board::kPresetReg, false);
	b.setSwitch(Board::kAB, false);
	checks::Panel p(b);
	p.run(0.2);
	p.press(Board::kPresetReg);
	p.turnTo(Board::kProgram, 5); // 6 MOSAIC: test 5
	p.press(Board::kPresetReg);
	p.look();
	std::printf("Setup\n");
	check(p.digits().find('5') != std::string::npos, "test 5, the audio test: the display reads \"5\" (|" + p.digits() + "|)");
	u.inputPot = 1.0;
	u.setIdleSleep(false);
	u.prepare(kRate);
	Bench bench(u);
	char line[256];

	for (int side = 0; side < 2; ++side) {
		const char *name = side == 0 ? "Left" : "Right";
		std::printf("\n%s\n", name);

		const auto g = bench.run(side, 1000, -28, 1.0, false);
		const double open = dbv(rms(g)), loaded = open + 20 * std::log10(into600(1000));
		const double dbm = loaded - 20 * std::log10(0.7746);
		std::snprintf(line, sizeof line, "gain: 1 kHz at -28 dBV gives %+.2f dBm into 600 ohms (%+.2f dBV; %+.2f dBV open): +0.5 +-1",
		              dbm, loaded, open);
		check(std::abs(dbm - 0.5) <= 1.0, line);

		const auto q = bench.run(side, 1000, -1000, 2.0, true);
		const double noise = dbv(rms(q));
		std::snprintf(line, sizeof line, "signal to noise: the floor %.1f dBV, under -76 and over -100", noise);
		check(noise < -76 && noise > -100, line);

		const auto t1 = bench.run(side, 1000, -30, 1.0, true);
		const double d1 = 100 * thdn(t1, 1000);
		std::snprintf(line, sizeof line, "THD+N, 1 kHz at -30 dBV: %.4f %% (%+.1f dBV out), under 0.03, over 0.001", d1, dbv(rms(t1)));
		check(d1 < 0.03 && d1 > 0.001, line);

		const auto t10 = bench.run(side, 10000, -42, 1.0, true);
		const double d10 = 100 * thdn(t10, 10000);
		std::snprintf(line, sizeof line, "THD+N, 10 kHz at -42 dBV: %.4f %%, under 0.1, over 0.005", d10);
		check(d10 < 0.1 && d10 > 0.005, line);

		const double ref = dbv(rms(bench.run(side, 1000, -42, 0.5, false)));
		struct Point {
			double hz, lo, hi;
		};
		const Point points[] = {{20, -3, 1}, {100, -1, 1}, {3000, -1, 1}, {8000, -1, 1}, {11000, -1, 1}, {14000, -3, 1}};
		std::string all;
		bool ok = true;
		for (const auto &pt : points) {
			const double d = dbv(rms(bench.run(side, pt.hz, -42, pt.hz < 50 ? 1.0 : 0.5, false))) - ref;
			char item[64];
			std::snprintf(item, sizeof item, " %g Hz %+.2f", pt.hz, d);
			all += item;
			ok = ok && d >= pt.lo && d <= pt.hi;
		}
		check(ok, "frequency response re 1 kHz at -42 dBV:" + all);
		if (verbose) {
			std::printf("    response, 20 Hz to 20 kHz:");
			for (const double hz : {20.0, 50.0, 100.0, 1000.0, 3000.0, 5000.0, 8000.0, 10000.0, 11000.0, 12000.0, 13000.0,
			                        14000.0, 15000.0, 16000.0, 18000.0})
				std::printf(" %g:%+.2f", hz, dbv(rms(bench.run(side, hz, -42, hz < 50 ? 1.0 : 0.5, false))) - ref);
			std::printf("\n");
		}
	}
	std::printf(g_failed ? "\n%d FAILED\n" : "\nAll passed.\n", g_failed);
	return g_failed ? 1 : 0;
}
