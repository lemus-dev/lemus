// minimoogsolvercheck: the sparse Newton (core/circuit.h, Circuit::setSparse) against the dense DK
// one on the filter board's vcf and vca partitions (docs/solver.md). Each case of the test set is
// rendered on two Boards, MOOG_SOLVER=dk and MOOG_SOLVER=sparse, and the vcf's output (o, the
// buffer's collectors) and the board's (out, HIGH OUTPUT) are compared sample by sample in double
// precision: the RMS and largest differences, in volts and per the dk run's range. A case passes
// when both RMS differences are within 1e-6 of the range.
//
// The spread: the dk solver against itself with FILTER CONTROL at 1e-12 V instead of 0 (a nudge the
// vcf alone sees), the RMS difference at o and out: how far that case's result is defined at all.
// A chaotic case (the filter self-oscillating against a driven input, its sweep) amplifies a
// rounding's difference a millionfold within a fraction of a second, so no other arithmetic (not
// even the same solver built otherwise) matches it within 1e-6: those are marked, shown with their
// spread, and not counted (docs/solver.md).
//
//   minimoogsolvercheck [--only NAME,...] [--seconds S] [--spread] [--list]
//
// --spread works out the spread for every case (one more dk run each), not only the chaotic ones.
// Prints a line per case and the worst; exits 1 if any case fails. The wall time of each run is
// printed too (the whole board, at the host rate one sample a call: for the partitions' own times,
// MOOG_PROFILE=1 with minimoogrender).
#include "minimoog/core/board.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

using minimoog::Board;
using minimoog::Controls;

namespace {

struct Note {
	int key;
	double on, off;
};

struct Case {
	std::string name;
	int rate = 48000;
	double seconds = 0.4;
	std::vector<Note> notes;
	std::function<void(Controls &)> set;
	double filterCv = 0;
	bool chaotic = false; // informational: see the top
};

struct Run {
	std::vector<double> o, out;
	double seconds = 0;
};

void setSolver(const char *solver)
{
#ifdef _WIN32
	_putenv_s("MOOG_SOLVER", solver);
#else
	setenv("MOOG_SOLVER", solver, 1);
#endif
}

Run render(const Case &c, const char *solver, double seconds, double nudge = 0)
{
	setSolver(solver); // (the Board reads it as it is made)
	Board board;
	Controls ctl;
	if (c.set)
		c.set(ctl);
	board.setControls(ctl);
	board.prepare(c.rate);
	board.setFilterControlIn(c.filterCv + nudge);
	struct Event {
		long at;
		int key;
		bool down;
	};
	std::vector<Event> ev;
	for (const auto &n : c.notes) {
		ev.push_back({long(n.on * c.rate), n.key, true});
		ev.push_back({long(n.off * c.rate), n.key, false});
	}
	std::sort(ev.begin(), ev.end(), [](const Event &a, const Event &b) { return a.at < b.at; });
	const long total = long(seconds * c.rate);
	Run r;
	r.o.reserve(size_t(total));
	r.out.reserve(size_t(total));
	size_t e = 0;
	const auto t0 = std::chrono::steady_clock::now();
	for (long s = 0; s < total; ++s) {
		while (e < ev.size() && ev[e].at <= s) {
			if (ev[e].down)
				board.keyDown(ev[e].key);
			else
				board.keyUp(ev[e].key);
			++e;
		}
		float y;
		board.render(&y, 1);
		r.o.push_back(board.signal("o"));
		r.out.push_back(board.signal("out"));
	}
	r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	return r;
}

struct Diff {
	double rms = 0, max = 0, range = 0, rel = 0;
};

Diff compare(const std::vector<double> &a, const std::vector<double> &b)
{
	Diff d;
	if (a.empty())
		return d;
	double s = 0, lo = a[0], hi = a[0];
	for (size_t k = 0; k < a.size(); ++k) {
		const double e = a[k] - b[k];
		s += e * e;
		d.max = std::max(d.max, std::abs(e));
		lo = std::min(lo, a[k]);
		hi = std::max(hi, a[k]);
	}
	d.rms = std::sqrt(s / double(a.size()));
	d.range = hi - lo;
	d.rel = d.range > 0 ? d.rms / d.range : d.rms;
	return d;
}

// The test set: saw and square at several pitches and levels up to the mixer fully driven, CUTOFF
// from closed to fully open, EMPHASIS 0, 7.5 and 10 (self-oscillating), contour sweeps and keyboard
// tracking, at 44.1 kHz and 48 kHz hosts (the board at 176.4 and 192 kHz).
std::vector<Case> cases()
{
	std::vector<Case> cs;
	auto add = [&](std::string name, int rate, std::vector<Note> notes, std::function<void(Controls &)> set, double seconds = 0.4) {
		Case c;
		c.name = std::move(name);
		c.rate = rate;
		c.notes = std::move(notes);
		c.set = std::move(set);
		c.seconds = seconds;
		cs.push_back(c);
	};
	const std::vector<Note> held = {{24, 0.02, 10}};
	// the two cases the work was measured on
	add("hard", 48000, {{40, 0.02, 1}}, [](Controls &c) { c.range[0] = 5; c.cutoff = 1; c.lSustain = 1; });
	add("hard-44k", 44100, {{40, 0.02, 1}}, [](Controls &c) { c.range[0] = 5; c.cutoff = 1; c.lSustain = 1; });
	add("light", 48000, {{12, 0.1, 1}}, [](Controls &c) { c.cutoff = 0.6; c.emphasis = 0.5; });
	// saw and square, pitches and levels, CUTOFF and EMPHASIS
	struct P {
		const char *tag;
		int key, range;
	};
	const P pitches[] = {{"low", 0, 1}, {"mid", 20, 3}, {"high", 40, 5}};
	const double levels[] = {0.2, 0.6, 1.0};
	const double emph[] = {0, 0.75, 1.0};
	const double cut[] = {0.0, 0.35, 0.7, 1.0};
	int n = 0;
	for (int wave : {2, 3})
		for (const auto &p : pitches)
			for (int j = 0; j < 3; ++j) {
				// each pitch at each level once, EMPHASIS and CUTOFF stepping through their values
				const double vol = levels[j], e = emph[(j + n) % 3], co = cut[(j + 2 * n) % 4];
				const int rate = (n + j) % 2 ? 44100 : 48000;
				char name[64];
				std::snprintf(name, sizeof name, "%s-%s-v%.1f-e%.1f-c%.2f", wave == 2 ? "saw" : "sq", p.tag, vol, e * 10, co);
				add(name, rate, {{p.key, 0.02, 0.32}}, [=](Controls &c) {
					c.wave[0] = wave;
					c.range[0] = p.range;
					c.vol[0] = vol;
					c.emphasis = e;
					c.cutoff = co;
					c.lSustain = 1;
					c.lDecay = 0.3;
				});
				++n;
			}
	// the mixer fully driven: the three oscillators at full level (detuned) and the noise
	for (double co : {0.0, 0.5, 1.0})
		for (double e : {0.0, 0.75, 1.0}) {
			char name[64];
			std::snprintf(name, sizeof name, "mixer-full-e%.1f-c%.2f", e * 10, co);
			add(name, co == 0.5 ? 44100 : 48000, held, [=](Controls &c) {
				c.on = {true, true, true};
				c.vol = {1, 1, 1};
				c.wave = {2, 3, 2};
				c.range = {3, 3, 2};
				c.freq2 = 0.53;
				c.freq3 = 0.46;
				c.onNoise = true;
				c.volNoise = 1;
				c.cutoff = co;
				c.emphasis = e;
				c.lSustain = 1;
			}, 0.3);
		}
	// self-oscillation with no input, low and high CUTOFF
	for (double co : {0.2, 0.8})
		add(co < 0.5 ? "selfosc-low" : "selfosc-high", co < 0.5 ? 48000 : 44100, held, [=](Controls &c) {
			c.on = {false, false, false};
			c.cutoff = co;
			c.emphasis = 1;
			c.lSustain = 1;
		});
	// contour sweeps (AMOUNT OF CONTOUR, the filter contour's attack and decay to a low sustain, the
	// note released before the end), at EMPHASIS 0, 7.5 and 10
	for (double e : emph) {
		char name[64];
		std::snprintf(name, sizeof name, "contour-e%.1f", e * 10);
		add(name, e == 0.75 ? 44100 : 48000, {{20, 0.02, 0.3}}, [=](Controls &c) {
			c.wave[0] = 2;
			c.cutoff = 0.15;
			c.amount = 1;
			c.fAttack = 0.25;
			c.fDecay = 0.45;
			c.fSustain = 0.1;
			c.decay = true;
			c.emphasis = e;
			c.lSustain = 0.6;
			c.lDecay = 0.4;
		}, 0.45);
	}
	// a fast contour sweep on a loud square (EMPHASIS 7, under the regeneration's onset at 7.75; at
	// 8.5 the self-oscillation against the square is chaotic), and the keyboard tracking the cutoff
	// over two notes
	for (double e : {0.7, 0.85}) {
		add(e < 0.8 ? "contour-fast-sq" : "contour-fast-sq-e8.5", 48000, {{30, 0.02, 0.2}}, [=](Controls &c) {
			c.wave[0] = 3;
			c.range[0] = 4;
			c.cutoff = 0.05;
			c.amount = 1;
			c.fAttack = 0.05;
			c.fDecay = 0.3;
			c.fSustain = 0.3;
			c.emphasis = e;
			c.lSustain = 1;
		});
		cs.back().chaotic = e > 0.8;
	}
	add("kbd-tracking", 44100, {{2, 0.02, 0.18}, {38, 0.2, 0.36}}, [](Controls &c) {
		c.wave[0] = 2;
		c.cutoff = 0.4;
		c.kbd1 = true;
		c.kbd2 = true;
		c.emphasis = 0.75;
		c.lSustain = 1;
	});
	return cs;
}

} // namespace

int main(int argc, char **argv)
{
	std::vector<std::string> only;
	double seconds = 0;
	bool list = false, spreadAll = false;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--only" && i + 1 < argc) {
			std::stringstream ss(argv[++i]);
			std::string s;
			while (std::getline(ss, s, ','))
				only.push_back(s);
		} else if (a == "--seconds" && i + 1 < argc) {
			seconds = std::atof(argv[++i]);
		} else if (a == "--spread") {
			spreadAll = true;
		} else if (a == "--list") {
			list = true;
		} else {
			std::fprintf(stderr, "usage: minimoogsolvercheck [--only NAME,...] [--seconds S] [--spread] [--list]\n");
			return 2;
		}
	}
	const auto all = cases();
	if (!list)
		std::printf("%-26s %6s %9s %9s %9s %9s %9s %9s %9s %9s %7s %7s\n", "case", "rate", "o range", "o rms", "o max", "out range", "out rms",
		            "out max", "spread o", "spread out", "dk s", "sp s");
	double worst = 0;
	std::string worstName;
	bool ok = true;
	for (const auto &c : all) {
		if (!only.empty() && std::find(only.begin(), only.end(), c.name) == only.end())
			continue;
		if (list) {
			std::printf("%s%s\n", c.name.c_str(), c.chaotic ? " (chaotic)" : "");
			continue;
		}
		const double s = seconds > 0 ? seconds : c.seconds;
		const Run dk = render(c, "dk", s), sp = render(c, "sparse", s);
		const Diff o = compare(dk.o, sp.o), out = compare(dk.out, sp.out);
		char spread[64] = "        -         -";
		if (c.chaotic || spreadAll) {
			const Run nudged = render(c, "dk", s, 1e-12);
			std::snprintf(spread, sizeof spread, "%9.2e %9.2e", compare(dk.o, nudged.o).rms, compare(dk.out, nudged.out).rms);
		}
		const bool pass = o.rel <= 1e-6 && out.rel <= 1e-6;
		std::printf("%-26s %6d %9.4f %9.2e %9.2e %9.4f %9.2e %9.2e %s %7.3f %7.3f%s\n", c.name.c_str(), c.rate, o.range, o.rms, o.max, out.range,
		            out.rms, out.max, spread, dk.seconds, sp.seconds, c.chaotic ? "  (chaotic: not counted)" : pass ? "" : "  FAIL");
		std::fflush(stdout);
		if (c.chaotic)
			continue;
		for (const auto &[d, tag] : {std::pair{o, "o"}, std::pair{out, "out"}})
			if (d.rel > worst) {
				worst = d.rel;
				worstName = c.name + " " + tag;
			}
		ok = ok && pass;
	}
	if (!list)
		std::printf("worst RMS difference per range: %.3g (%s); %s\n", worst, worstName.c_str(), ok ? "all within 1e-6" : "FAILED");
	return ok ? 0 : 1;
}
