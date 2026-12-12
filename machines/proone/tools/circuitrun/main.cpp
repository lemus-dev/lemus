// The model's blocks alone, for tools/spice/suite.py to hold against ngspice:
//   proonecircuitrun vcf-ac VC F1 F2 ...   OUT D's level at each frequency, dB re 20 Hz (1 V at 150k)
//   proonecircuitrun vcf-onset VC [S]      the I_CR (uA) where a kick still rings, S seconds on, at 0.2 V p-p
//   proonecircuitrun vcf-osc VC ICR        the oscillation's frequency (Hz) and OUT D's p-p (V)
#include "proone/core/cem3320.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace proone;

namespace {
constexpr double kRate = 192000 * 4, kPi = 3.14159265358979323846; // well above the model's own rate
constexpr double kGIn = 1 / 150e3 + 1 / 120e3 + 1 / 220e3;

double level(double vC, double hz)
{
	Vcf3320 f;
	f.prepare(kRate);
	f.reset(0, kGIn);
	const int n = int(kRate * std::max(0.1, 40 / hz));
	double s2 = 0, mean = 0;
	std::vector<double> y;
	for (int i = 0; i < n; ++i) {
		f.tick(0.01 * std::sin(2 * kPi * hz * i / kRate) / 150e3, kGIn, vC, 0);
		if (i > n / 2) {
			y.push_back(f.outD());
			mean += f.outD();
		}
	}
	mean /= double(y.size());
	for (double v : y)
		s2 += (v - mean) * (v - mean);
	return std::sqrt(s2 / double(y.size()));
}

void oscillate(double vC, double icr, double seconds, double &hz, double &pp)
{
	Vcf3320 f;
	f.prepare(kRate);
	f.reset(0, kGIn); // from the DC operating point, as ngspice starts
	const int n = int(kRate * seconds);
	std::vector<double> y;
	for (int i = 0; i < n; ++i) {
		f.tick(i < int(50e-6 * kRate) ? 0.3 / 150e3 : 0.0, kGIn, vC, icr); // 0.3 V for 50 us at 150k, as the deck's kick
		if (i > n * 3 / 4)
			y.push_back(f.outD());
	}
	double mean = 0;
	for (double v : y)
		mean += v;
	mean /= double(y.size());
	const auto mm = std::minmax_element(y.begin(), y.end());
	pp = *mm.second - *mm.first;
	int ups = 0, first = -1, last = 0;
	for (size_t i = 1; i < y.size(); ++i)
		if (y[i - 1] < mean && y[i] >= mean) {
			if (first < 0)
				first = int(i);
			last = int(i);
			++ups;
		}
	hz = ups > 1 ? (ups - 1) * kRate / (last - first) : 0;
}
} // namespace

int main(int argc, char **argv)
{
	if (argc < 3)
		return 1;
	const double vC = std::atof(argv[2]);
	if (!std::strcmp(argv[1], "vcf-ac")) {
		const double ref = level(vC, 20);
		for (int a = 3; a < argc; ++a)
			std::printf("%s %.3f\n", argv[a], 20 * std::log10(level(vC, std::atof(argv[a])) / ref));
	} else if (!std::strcmp(argv[1], "vcf-onset")) {
		double lo = 5e-6, hi = 100e-6;
		const double seconds = argc > 3 ? std::atof(argv[3]) : 0.25;
		for (int it = 0; it < 16; ++it) {
			const double mid = (lo + hi) / 2;
			double hz, pp;
			oscillate(vC, mid, seconds, hz, pp);
			(pp > 0.2 ? hi : lo) = mid;
		}
		std::printf("%.3f\n", (lo + hi) / 2 * 1e6);
	} else if (!std::strcmp(argv[1], "vcf-osc") && argc > 3) {
		double hz, pp;
		oscillate(vC, std::atof(argv[3]) * 1e-6, 0.3, hz, pp);
		std::printf("%.2f %.4f\n", hz, pp);
	}
	return 0;
}
