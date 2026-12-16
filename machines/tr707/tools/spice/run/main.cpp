// tr707spicerun: the voicing board's nonlinear blocks alone, for tools/spice/suite.py.
//
//   tr707spicerun net CHANNEL AMP FREQ RATE SECONDS   input -2.1 V + AMP sin(2 pi FREQ t) exp(-t/0.1)
//   tr707spicerun hat CLOSED PULSE RATE SECONDS       Q32's base current, trigger PULSE seconds
//   tr707spicerun cym WHICH V0 RATE SECONDS           Q14's (0) / Q15's (1) base current from V0
//
// Prints "t value" lines (seconds, amps): the network's output at its input's time, an envelope's
// at the end of its step.
#include "voices.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace tr707;

int main(int argc, char **argv)
{
	if (argc < 2)
		return 1;
	const std::string mode = argv[1];
	const auto arg = [&](int i) { return i < argc ? std::atof(argv[i]) : 0.0; };
	std::vector<double> out;
	double rate = 0;
	if (mode == "net") {
		const int ch = int(arg(2));
		const double amp = arg(3), f = arg(4);
		rate = arg(5);
		const int n = int(arg(6) * rate);
		std::vector<double> in(size_t(n), 0.0);
		for (int k = 0; k < n; ++k) {
			const double t = k / rate;
			in[size_t(k)] = -2.1 + amp * std::sin(2 * M_PI * f * t) * std::exp(-t / 0.1);
		}
		out.resize(size_t(n));
		Voices::runNetwork(ch, in.data(), out.data(), n, rate);
	} else if (mode == "hat") {
		rate = arg(4);
		out.resize(size_t(arg(5) * rate));
		Voices::runHatEnvelope(arg(2) != 0, arg(3), out.data(), int(out.size()), rate);
	} else if (mode == "cym") {
		rate = arg(4);
		out.resize(size_t(arg(5) * rate));
		Voices::runCymbalEnvelope(int(arg(2)), arg(3), out.data(), int(out.size()), rate);
	} else {
		return 1;
	}
	for (size_t k = 0; k < out.size(); ++k)
		std::printf("%.9g %.9g\n", double(mode == "net" ? k : k + 1) / rate, out[k]);
	return 0;
}
