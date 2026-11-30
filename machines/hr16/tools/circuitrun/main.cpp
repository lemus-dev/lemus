// hr16circuitrun: the output stage as the model builds it, for tools/spice/suite.py: the parts, the
// filter's held-input discretisation (core/analog.h Discrete) and the steps' rate, as JSON.
#include "hr16/core/analog.h"

#include <cstdio>

int main()
{
	hr16::Analog a;
	const auto &p = a.params();
	const auto &d = a.discrete();
	std::printf("{\"r\": %.9g, \"c\": %.9g, \"gain\": %.9g, \"filtergain\": %.9g, \"hold\": %.9g, \"rate\": %.9g, \"cutoff\": %.9g, \"q\": %.9g,\n", p.r, p.c, p.gain, p.filterGain, p.holdCharge,
	            hr16::Analog::kRate, a.cutoffHz(), a.q());
	std::printf(" \"phi\": [%.17g, %.17g, %.17g, %.17g], \"gamma\": [%.17g, %.17g], \"k\": %.17g}\n", d.phi[0][0], d.phi[0][1], d.phi[1][0], d.phi[1][1],
	            d.gamma[0], d.gamma[1], d.gain);
	return 0;
}
