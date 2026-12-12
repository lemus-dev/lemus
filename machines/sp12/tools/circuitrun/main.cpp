// sp12circuitrun: the analog path's linear blocks as the model discretises them, for
// tools/spice/suite.py. `sp12circuitrun fixed CH F1 F2 ...` prints the fixed filter of channel CH
// (3-6) at each frequency, in dB.
#include "sp12/core/analog.h"
#include "sp12/core/sampling.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

int main(int argc, char **argv)
{
	if (argc >= 2 && std::strcmp(argv[1], "trim") == 0) {
		// the dynamic filters' trim, run on the calibrated model
		sp12::Analog a;
		std::printf("rest pole %.1f Hz, trim oscillation %.2f Hz\n", a.restPoleHz(), sp12::Analog::trimOscillation(a.restPoleHz()));
		return 0;
	}
	if (argc >= 2 && std::strcmp(argv[1], "aaf") == 0) {
		// the sampling path's anti-alias filter, as discretised: DC gain, then dB at each frequency given
		sp12::SampleInput in;
		std::printf("dc %.4f\n", in.filterDcGain());
		for (int i = 2; i < argc; ++i)
			std::printf("%.6g %.6f\n", std::atof(argv[i]), in.filterDb(std::atof(argv[i])) - 20 * std::log10(std::fabs(in.filterDcGain())));
		return 0;
	}
	if (argc < 4 || std::strcmp(argv[1], "fixed") != 0) {
		std::fprintf(stderr, "usage: sp12circuitrun fixed CH F...\n");
		return 2;
	}
	const int ch = std::atoi(argv[2]) - 1;
	sp12::Analog a;
	for (int i = 3; i < argc; ++i) {
		const double f = std::atof(argv[i]);
		std::printf("%.6g %.6f\n", f, a.fixedFilterDb(ch, f));
	}
	return 0;
}
