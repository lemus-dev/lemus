// drumulatorcircuitrun: the analog board's linear networks as the model runs them, for
// tools/spice/suite.py: each fixed filter's parts and its discretised state space (JSON).
#include "drumulator/core/analog.h"
#include "drumulator/core/board.h"

#include <cstdio>

int main()
{
	drumulator::Analog a;
	const char *names[4] = {"clave_cowbell", "claps", "snare_rim", "bass"};
	std::printf("{\"rate\": %.6f, \"filters\": [\n", drumulator::kSlotHz);
	for (int k = 0; k < 4; ++k) {
		const auto &p = drumulator::Analog::fixedParts(k);
		const auto &s = a.fixedFilter(k);
		std::printf(" {\"name\": \"%s\", \"parts\": {\"ra\": %g, \"ca\": %g, \"r1\": %g, \"r2\": %g, \"c1\": %g, \"c2\": %g, \"r3\": %g, \"r4\": %g, \"c3\": %g, \"c4\": %g},\n", names[k],
		            p.ra, p.ca, p.r1, p.r2, p.c1, p.c2, p.r3, p.r4, p.c3, p.c4);
		std::printf("  \"a\": [");
		for (int i = 0; i < 25; ++i)
			std::printf("%s%.17g", i ? ", " : "", s.a[size_t(i)]);
		std::printf("], \"b\": [");
		for (int i = 0; i < 5; ++i)
			std::printf("%s%.17g", i ? ", " : "", s.b[size_t(i)]);
		std::printf("], \"c\": [");
		for (int i = 0; i < 5; ++i)
			std::printf("%s%.17g", i ? ", " : "", s.c[size_t(i)]);
		std::printf("]}%s\n", k < 3 ? "," : "");
	}
	std::printf("], \"tomTrim\": %.6f, \"tomOscillationHz\": %.3f, \"tomRestCutoffHz\": %.3f}\n", a.tomTrim(0),
	            drumulator::Analog::oscillationHz(a.tomTrim(0)), a.tomCutoff(0));
	return 0;
}
