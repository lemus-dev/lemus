// vortexanalog: the unit's linear analog stages (core/analog.h) as the model runs them, their
// frequency response at the analog rate (125 kHz), for tools/spice/ac.py to compare with ngspice.
//
//   vortexanalog BLOCK [--exact] < frequencies    one frequency (Hz) a line in; "f re im" a line out
//
// Blocks: coupling (C74 into R86's track), preemphasis (U34), antialias (R88, C58), output (R70 to
// U32's output), outcoupling (R78, R69, C48 into R64). --exact: the s-domain transfer itself.
#include "vortex/core/analog.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace vortex::analog;

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: vortexanalog coupling|preemphasis|antialias|output|outcoupling [--exact] < freqs\n");
		return 2;
	}
	const std::string block = argv[1];
	const bool exact = argc > 2 && std::strcmp(argv[2], "--exact") == 0;
	Poly num, den;
	if (block == "coupling")
		inputCoupling(num, den);
	else if (block == "preemphasis")
		preEmphasis(num, den);
	else if (block == "antialias")
		antiAlias(num, den);
	else if (block == "output")
		output(num, den);
	else if (block == "outcoupling")
		outputCoupling(num, den);
	else {
		std::fprintf(stderr, "vortexanalog: no block %s\n", block.c_str());
		return 2;
	}
	Cascade c;
	c.design(num, den, kRate);
	double f;
	while (std::scanf("%lf", &f) == 1) {
		const auto h = exact ? analogResponse(num, den, f) : c.response(f, kRate);
		std::printf("%.9g %.12g %.12g\n", f, h.real(), h.imag());
	}
	return 0;
}
