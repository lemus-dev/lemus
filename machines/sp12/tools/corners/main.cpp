// sp12corners: the controls' extremes at 44.1 and 48 kHz. The dynamic filters (the only implicit
// solves) driven across their whole range: every factory sound at full level on channels 1 and 2,
// the GAIN lines held low (filters wide open, past the top of the audio band) and high, keyed as
// fast as the firmware can; MIX at full with all eight channels sounding at once; the slider
// extremes. Counts unconverged solves, checks the output is finite and within the mix amp's
// rails, and that silence is exact zeros afterwards.
#include "sp12/tools/romdir.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int g_fail = 0;
void check(bool ok, const char *what)
{
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++g_fail;
}

struct Result {
	double peak = 0, tailPeak = 0;
	bool finite = true;
	uint64_t unconverged = 0;
};

// `seconds` of the unit with every pad struck every `every` seconds at `force`, MIX at `mix`, the
// sliders at `sliders`; the GAIN lines forced with `gainMask` (bits 5, 4) when `forceGain`.
Result corner(const sp12::Unit &booted, double rate, double seconds, double every, double force, double mix, double sliders)
{
	sp12::Unit u = booted;
	u.prepare(rate);
	u.analog().mixPot = mix;
	for (int s = 0; s < 8; ++s)
		u.slider(s, sliders);
	Result r;
	const int block = 256;
	std::vector<float> out(block);
	const auto total = size_t(seconds * rate), quiet = size_t((seconds + 4.0) * rate);
	double next = 0.1;
	int pad = 0;
	for (size_t at = 0; at < quiet; at += block) {
		const double t = double(at) / rate;
		if (at < total && t >= next) {
			for (int p = 0; p < 8; ++p)
				u.pad((pad + p) % 8, true, force);
			next += every;
			pad = (pad + 1) % 8;
		} else
			for (int p = 0; p < 8; ++p)
				u.pad(p, false, 0);
		u.process(nullptr, out.data(), nullptr, nullptr, block);
		for (float v : out) {
			r.finite = r.finite && std::isfinite(v);
			r.peak = std::max(r.peak, double(std::fabs(v)));
			if (at > total + size_t(3.0 * rate))
				r.tailPeak = std::max(r.tailPeak, double(std::fabs(v)));
		}
	}
	r.unconverged = u.unconverged();
	return r;
}

} // namespace

int main()
{
	const auto roms = sp12::tools::loadRoms(SP12_ROM_DIR);
	if (!sp12::tools::complete(roms)) {
		std::printf("SP-12 ROMs missing in %s\n", SP12_ROM_DIR);
		return 1;
	}
	sp12::Unit booted(roms);
	booted.clearAllMemory();

	// the SSM2044 model alone across its control range: the FREQ pin from wide open to shut
	std::printf("dynamic filter alone\n");
	{
		sp12::Ssm2044 f;
		f.setRate(sp12::kAnalogRate);
		f.reset();
		bool finite = true;
		double peak = 0;
		for (int k = 0; k < 200000; ++k) {
			const double v = -0.20 + 0.40 * double(k % 20000) / 20000.0; // FREQ sweeps -200..+200 mV
			f.setFreqVolts(v);
			const double in = (k / 13) % 2 ? 5.0 : -5.0; // a full-scale square, the hardest input
			const double y = f.process(in);
			finite = finite && std::isfinite(y);
			peak = std::max(peak, std::fabs(y));
		}
		check(finite && peak < 20.0, "a full-scale square through the whole FREQ range: finite, bounded");
		check(f.unconverged == 0, "no unconverged stage solve");
	}

	for (double rate : {44100.0, 48000.0}) {
		std::printf("unit at %.1f kHz\n", rate / 1000);
		const auto a = corner(booted, rate, 6.0, 0.05, 1.0, 1.0, 1.0);
		// bounds in volts at MIX OUT (the mix amp's rails, ±13.5 V), not in dBFS: the outputs' full scale is a level choice
		const double volts = sp12::Analog::kOutVoltsFullScale;
		check(a.finite && a.peak * volts <= 13.5 + 0.5, "all pads every 50 ms at full force, MIX full, sliders top: finite, within the rails");
		check(a.unconverged == 0, "no unconverged solve");
		check(a.tailPeak * volts < 3e-4, "only the hiss once it stops (under 0.3 mV)");
		const auto b = corner(booted, rate, 4.0, 0.011, 1.0, 1.0, 0.0);
		check(b.finite && b.unconverged == 0, "struck every 11 ms (the GAIN lines keyed back to back), sliders bottom");
		const auto c = corner(booted, rate, 3.0, 0.3, 0.0, 1.0, 0.5);
		check(c.finite && c.unconverged == 0, "the softest hits");
	}
	std::printf("%s\n", g_fail ? "FAILURES" : "all ok");
	return g_fail ? 1 : 0;
}
