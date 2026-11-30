// korgm1mdegain WORDS [FREQ]: the MDE running a program as the OS left it (korgm1run --mde-dump),
// a 0.1 full-scale sine on buses A and B (or C/D with --cd): the gain to each output in dB, at
// steady state, and the outputs' peaks 1 s after the input stops.
#include "korgm1/core/mde.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

constexpr double kPi = 3.14159265358979323846; // MSVC has no M_PI

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: korgm1mdegain WORDS [FREQ] [--cd]\n");
		return 2;
	}
	std::FILE *f = std::fopen(argv[1], "rb");
	if (!f)
		return 1;
	uint8_t w[128][6];
	if (std::fread(w, 6, 128, f) != 128)
		return 1;
	std::fclose(f);
	const double freq = argc > 2 && argv[2][0] != '-' ? std::atof(argv[2]) : 1000.0;
	bool cd = false;
	for (int i = 2; i < argc; i++)
		if (!std::strcmp(argv[i], "--cd"))
			cd = true;
	korgm1::Mde m;
	for (int k = 0; k < 128; k++)
	{
		for (int i = 0; i < 6; i++)
			m.portWrite(i, w[k][i]);
		m.portWrite(6, uint8_t(k));
	}
	const int fs = 31250, on = fs * 2, n = fs * 3;
	double peak[4] = {}, tail[4] = {};
	for (int i = 0; i < n; i++)
	{
		const float x = i < on ? float(0.1 * std::sin(2 * kPi * freq * i / fs)) : 0.0f;
		float bus[4] = {cd ? 0 : x, cd ? 0 : x, cd ? x : 0, cd ? x : 0}, out[4];
		m.sample(bus, out);
		for (int c = 0; c < 4; c++)
		{
			if (i > on - fs / 2 && i < on)
				peak[c] = std::max(peak[c], double(std::abs(out[c])));
			if (i > on + fs * 3 / 4)
				tail[c] = std::max(tail[c], double(std::abs(out[c])));
		}
	}
	std::printf("gain");
	for (int c = 0; c < 4; c++)
		std::printf("  out%d %6.1f dB", c + 1, 20 * std::log10(peak[c] / 0.1 + 1e-12));
	std::printf("   tail");
	for (int c = 0; c < 4; c++)
		std::printf(" %6.1f", 20 * std::log10(tail[c] / 0.1 + 1e-12));
	std::printf("\n");
	return 0;
}
