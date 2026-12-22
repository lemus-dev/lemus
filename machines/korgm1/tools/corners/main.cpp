// korgm1corners ROMDIR [44100|48000 ...]: the M1 at the extremes of what it can be asked. Each case
// is a new unit (factory programs), and passes when its output stays finite and within the MDE's
// saturation (+12 dBFS, plus the resampler's ringing), and an idle unit's output is exact zeros once it sleeps:
//   - every factory program under a 16-voice chord at velocity 127, the lowest and highest MIDI
//     notes and velocity 1, then its tail;
//   - pitch bend and the joystick (both axes) at both ends, the VALUE slider at both ends;
//   - a program change every 50 ms while notes play;
//   - every key of the factory drum programs held for 2.4 s, effects off: one hit, not the samples
//     after it in the PCM too (a drum sample whose loop start is past its end plays once);
//   - those keys' tails, and Drop's: no ring at the one-shots' five-word loop once the sample is over.
#include "korgm1/tools/common/roms.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <tuple>
#include <vector>

namespace {

struct Result {
	double peak = 0;
	bool finite = true;
};

void run(korgm1::Machine &m, double rate, double seconds, Result &r, std::vector<float> *keep = nullptr)
{
	const int n = int(seconds * rate);
	std::vector<float> l(512), rr(512);
	for (int at = 0; at < n; at += 512)
	{
		const int len = std::min(512, n - at);
		m.process(l.data(), rr.data(), len);
		for (int i = 0; i < len; ++i)
		{
			if (!std::isfinite(l[size_t(i)]) || !std::isfinite(rr[size_t(i)]))
				r.finite = false;
			r.peak = std::max({r.peak, double(std::abs(l[size_t(i)])), double(std::abs(rr[size_t(i)]))});
			if (keep)
			{
				keep->push_back(l[size_t(i)]);
				keep->push_back(rr[size_t(i)]);
			}
		}
	}
}

void midi(korgm1::Machine &m, std::initializer_list<int> bytes)
{
	for (const int b : bytes)
		m.midiIn(uint8_t(b));
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: korgm1corners ROMDIR [rate ...]\n");
		return 2;
	}
	const korgm1tools::RomSet roms(argv[1]);
	if (!roms.ok)
		return 1;
	std::vector<double> rates;
	for (int i = 2; i < argc; ++i)
		rates.push_back(std::atof(argv[i]));
	if (rates.empty())
		rates = {44100, 48000};
	int failed = 0;
	// the MDE's saturation (+12 dBFS; 16 drum hits at velocity 127 reach it) and the resampler's
	// ringing over it: past this the output is running away, not loud
	constexpr double kLimit = 4.0 * 1.2;
	auto report = [&](const std::string &what, const Result &r) {
		const bool ok = r.finite && r.peak < kLimit;
		if (!ok)
			++failed;
		std::printf("  %s  %-58s peak %+6.1f dBFS%s\n", ok ? "ok  " : "FAIL", what.c_str(), 20 * std::log10(r.peak + 1e-30), r.finite ? "" : "  NOT FINITE");
	};
	for (const double rate : rates)
	{
		std::printf("\n%.0f Hz\n", rate);
		// every program, hard
		Result all;
		std::string worst;
		double worstPeak = 0;
		for (int p = 0; p < 100; ++p)
		{
			auto m = roms.newMachine(rate);
			midi(*m, {0xc0, p});
			Result r;
			run(*m, rate, 0.2, r);
			for (int k = 0; k < 16; ++k)
				midi(*m, {0x90, 36 + k * 4, 127});
			run(*m, rate, 1.0, r);
			for (int k = 0; k < 16; ++k)
				midi(*m, {0x80, 36 + k * 4, 64});
			midi(*m, {0x90, 0, 127, 0x90, 127, 127, 0x90, 60, 1});
			run(*m, rate, 0.6, r);
			midi(*m, {0x80, 0, 64, 0x80, 127, 64, 0x80, 60, 64});
			run(*m, rate, 0.6, r);
			all.finite = all.finite && r.finite;
			if (r.peak > worstPeak)
			{
				worstPeak = r.peak;
				worst = std::to_string(p);
			}
			all.peak = std::max(all.peak, r.peak);
		}
		report("100 programs: 16 notes at 127, notes 0 and 127, velocity 1 (worst " + worst + ")", all);

		// the controllers at their ends
		{
			auto m = roms.newMachine(rate);
			Result r;
			midi(*m, {0x90, 48, 127, 0x90, 72, 127});
			run(*m, rate, 0.3, r);
			for (const int bend : {0, 0x3fff, 0x2000})
			{
				midi(*m, {0xe0, bend & 0x7f, bend >> 7});
				run(*m, rate, 0.3, r);
			}
			for (const int ch : {0, 1})
				for (const int v : {0, 255, 128})
				{
					m->board().adc[size_t(ch)] = uint8_t(v);
					run(*m, rate, 0.3, r);
				}
			midi(*m, {0xb0, 1, 127});
			run(*m, rate, 0.5, r);
			report("pitch bend, joystick X and Y, mod wheel at their ends", r);
		}
		{
			// the VALUE slider at both ends on an edit page (EDIT PROG, its first parameter)
			auto m = roms.newMachine(rate);
			Result r;
			m->board().switches[1] = uint8_t(0x3f & ~(1 << 3));
			run(*m, rate, 0.2, r);
			m->board().switches[1] = 0x3f;
			for (const int v : {255, 0, 255})
			{
				m->board().adc[5] = uint8_t(v);
				midi(*m, {0x90, 60, 100});
				run(*m, rate, 0.4, r);
				midi(*m, {0x80, 60, 64});
			}
			run(*m, rate, 0.5, r);
			report("VALUE slider at both ends in EDIT PROG", r);
		}
		{
			auto m = roms.newMachine(rate);
			Result r;
			for (int i = 0; i < 60; ++i)
			{
				midi(*m, {0xc0, (i * 37) % 100, 0x90, 40 + (i * 7) % 48, 100});
				run(*m, rate, 0.05, r);
			}
			run(*m, rate, 1.0, r);
			report("a program change every 50 ms while playing", r);
		}
		{
			int more = 0, keys = 0;
			Result r;
			for (const int program : {9, 29, 49})
			{
				auto m = roms.newMachine(rate);
				m->board().setDry(true);
				midi(*m, {0xc0, program});
				run(*m, rate, 0.5, r);
				for (int key = 24; key <= 96; ++key)
				{
					std::vector<float> out;
					midi(*m, {0x90, key, 100});
					run(*m, rate, 2.4, r, &out);
					midi(*m, {0x80, key, 64});
					run(*m, rate, 0.6, r);
					// a second hit: 5 ms peaks, one 8 dB over the four before it, 80 ms or more in
					const size_t w = size_t(0.005 * rate) * 2;
					std::vector<float> pk;
					for (size_t at = 0; at + w <= out.size(); at += w)
					{
						float v = 0;
						for (size_t i = at; i < at + w; ++i)
							v = std::max(v, std::abs(out[i]));
						pk.push_back(v);
					}
					bool hit = false;
					for (size_t i = 16; i < pk.size(); ++i)
						hit = hit || (pk[i] > 0.01f && pk[i] > 2.5f * *std::max_element(&pk[i - 4], &pk[i]));
					more += hit;
					++keys;
				}
			}
			const std::string what = "drum programs 9, 29, 49, each key held: " + std::to_string(more) + " of " + std::to_string(keys) + " play on past their sample";
			report(what, r);
			failed += more > 0;
		}
		{
			// a one-shot has the TG's loop bit clear: it must not go round its last five words, a tone at
			// 31250 / 5 Hz times its pitch (GitHub #16: Drums #1's G#3; Drop's was louder than the note)
			double worst = -200;
			Result r;
			for (const auto &[program, key, hz] : {std::tuple{9, 51, 5320.7}, {9, 56, 5906.7}, {9, 66, 5906.7}, {89, 60, 3128.1}, {89, 84, 6257.6}})
			{
				auto m = roms.newMachine(rate);
				m->board().setDry(true);
				midi(*m, {0xc0, program});
				run(*m, rate, 0.5, r);
				std::vector<float> out;
				midi(*m, {0x90, key, 127});
				run(*m, rate, 0.5, r);
				run(*m, rate, 0.5, r, &out);
				double re = 0, im = 0, sum = 0;
				const size_t n = out.size() / 2;
				for (size_t i = 0; i < n; ++i)
				{
					const double w = 0.5 - 0.5 * std::cos(2 * 3.14159265358979 * double(i) / double(n)), a = 2 * 3.14159265358979 * hz * double(i) / rate;
					re += w * out[2 * i] * std::cos(a);
					im += w * out[2 * i] * std::sin(a);
					sum += w;
				}
				worst = std::max(worst, 20 * std::log10(2 * std::hypot(re, im) / sum + 1e-12));
			}
			char what[96];
			std::snprintf(what, sizeof what, "one-shots stop at their end: ring %.0f dBFS (under -100)", worst);
			const bool ok = worst < -100;
			failed += !ok;
			std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
		}
		{
			auto m = roms.newMachine(rate);
			Result r;
			std::vector<float> out;
			run(*m, rate, 1.0, r, &out);
			const bool zeros = std::all_of(out.end() - 4800, out.end(), [](float x) { return x == 0.0f; });
			if (!zeros)
				++failed;
			std::printf("  %s  %-58s\n", zeros ? "ok  " : "FAIL", "idle: exact zeros once asleep");
		}
	}
	std::printf(failed ? "\n%d failed.\n" : "\nAll passed.\n", failed);
	return failed ? 1 : 0;
}
