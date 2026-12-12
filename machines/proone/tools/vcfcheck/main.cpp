// The CEM3320 model alone: the pole frequency against pin 12, the low-pass's response, where the
// resonance starts to oscillate (TM100A: between 5 and 6 on the RESONANCE dial), the oscillation's
// level and pitch.
#include "proone/core/cem3320.h"

#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

using namespace proone;

namespace {
constexpr double kRate = 192000, kPi = 3.14159265358979323846;
// the mixer's three inputs at 0 V: 150k, 120k, 220k
constexpr double kGIn = 1 / 150e3 + 1 / 120e3 + 1 / 220e3;

// rms of OUT D's response to a sine of amplitude a (volts at a 150k input) at hz, after settling
double response(double vC, double hz, double a, double iCr)
{
	Vcf3320 f;
	f.prepare(kRate);
	f.reset();
	const int n = int(kRate * 0.25);
	double s2 = 0, dc = 0;
	int m = 0;
	std::vector<double> y;
	for (int i = 0; i < n; ++i) {
		const double v = a * std::sin(2 * kPi * hz * i / kRate);
		f.tick(v / 150e3, kGIn, vC, iCr);
		if (i > n / 2) {
			y.push_back(f.outD());
			dc += f.outD();
			++m;
		}
	}
	dc /= m;
	for (double v : y)
		s2 += (v - dc) * (v - dc);
	return std::sqrt(s2 / m);
}

// an oscillation from a kick: its level (V peak at OUT D) and frequency
void oscillation(double vC, double iCr, double &peak, double &hz)
{
	Vcf3320 f;
	f.prepare(kRate);
	f.reset();
	const int n = int(kRate * 1.0);
	peak = 0;
	int crossings = 0;
	double last = 0, first = -1, lastCross = 0, mean = 0;
	for (int i = 0; i < n; ++i) {
		f.tick(i < 20 ? 1e-5 : 0.0, kGIn, vC, iCr);
		const double v = f.outD();
		if (i == int(kRate * 0.5))
			mean = v;
		if (i > n / 2) {
			peak = std::max(peak, std::fabs(v - mean));
			if (i > n / 2 + 1 && (last - mean) < 0 && (v - mean) >= 0) {
				const double t = i / kRate;
				if (first < 0)
					first = t;
				lastCross = t;
				++crossings;
			}
		}
		last = v;
	}
	hz = crossings > 1 ? (crossings - 1) / (lastCross - first) : 0;
}
} // namespace

int main()
{
	Vcf3320 f;
	std::printf("pin 12 (mV)  pole (Hz)\n");
	for (double mv = 60; mv >= -120; mv -= 20)
		std::printf("%8.0f  %10.1f\n", mv, f.poleHz(mv * 1e-3));
	const double vC = 0.020;
	const double fp = f.poleHz(vC);
	std::printf("\nresponse at pin 12 = 20 mV (pole %.0f Hz), 1 V in, no resonance:\n", fp);
	const double ref = response(vC, 20, 1.0, 0);
	for (double r : {0.25, 0.5, 1.0, 2.0, 4.0})
		std::printf("  %6.0f Hz  %6.2f dB\n", fp * r, 20 * std::log10(response(vC, fp * r, 1.0, 0) / ref));
	std::printf("  passband gain (20 Hz): %.3f\n", ref / (1.0 / std::sqrt(2.0)));
	// the onset: the I_CR where a kick grows instead of dying away, by bisection
	{
		double lo = 10e-6, hi = 80e-6;
		for (int it = 0; it < 14; ++it) {
			const double mid = (lo + hi) / 2;
			double pk, hz;
			oscillation(vC, mid, pk, hz);
			(pk > 0.5 ? hi : lo) = mid;
		}
		std::printf("\nonset: I_CR = %.2f uA\n", (lo + hi) / 2 * 1e6);
	}
	// the control feedthrough: OUT D's DC over pin 12's range (data sheet: 60 mV typical untrimmed,
	// -25..+155 mV), settled from rest at each end; and the reset's rest point is that DC
	{
		auto dcAt = [](double v) {
			Vcf3320 g;
			g.prepare(kRate);
			g.reset(0, kGIn);
			g.tick(0, kGIn, v, 0); // the rest point solved for this pin 12, one sample on
			const double start = g.outD();
			for (int i = 0; i < int(kRate * 2); ++i)
				g.tick(0, kGIn, v, 0);
			return std::make_pair(g.outD(), start);
		};
		const auto lo = dcAt(-0.025), hi = dcAt(0.155), floor = dcAt(0.150), past = dcAt(0.400);
		std::printf("\ncontrol feedthrough: OUT D %.4f V at -25 mV, %.4f V at +155 mV: %.1f mV (data sheet 60 typical)\n",
		            lo.first, hi.first, 1e3 * (hi.first - lo.first));
		std::printf("  at the Pro-One's floor (+150 mV) %.1f mV over the top; past the range (+400 mV) held: %.1f mV\n",
		            1e3 * (floor.first - lo.first), 1e3 * (past.first - lo.first));
		std::printf("  rest point against settled: %.3f, %.3f mV\n", 1e3 * (lo.second - lo.first), 1e3 * (hi.second - hi.first));
	}
	std::printf("\nresonance: the RESONANCE dial (pot 0-15 V into R1157 200k, the wiper's resistance)\n");
	for (double dial = 4.0; dial <= 10.01; dial += 0.5) {
		const double x = dial / 10, icr = 15 * x / (200e3 + 100e3 * x * (1 - x));
		double pk, hz;
		oscillation(vC, icr, pk, hz);
		std::printf("  dial %4.1f  I_CR %5.1f uA  osc %6.3f V pk  %7.1f Hz\n", dial, icr * 1e6, pk, pk > 1e-3 ? hz : 0.0);
	}
	return 0;
}
