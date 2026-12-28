// How a machine follows the DAW (host/Follow.h, MidiClock.h, DinClock.h), without a machine: a DAW that plays, loops, jumps,
// stops and changes its tempo as the DAWs recorded do (tests/daws), at places and in blocks they weren't recorded at, and
// what a machine's firmware would get from it: what the DAW did, to the sample.
//   lemustest_follow [TIMES] [SEED] [UNIT] [song]   (with a unit: what it was sent in the first way that went wrong)
#include "host/DinClock.h"
#include "host/MidiClock.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
void check(bool ok, const std::string &what)
{
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
	g_failures += ok ? 0 : 1;
}

struct Rng {
	uint64_t s;
	double operator()() { return double((s = s * 6364136223846793005u + 1442695040888963407u) >> 11) / 9007199254740992.0; }
	double in(double a, double b) { return a + (b - a) * (*this)(); }
	bool one(int n) { return (*this)() * n < 1; }
	template <class T> T of(std::initializer_list<T> l) { return l.begin()[size_t((*this)() * double(l.size()))]; }
};

// A DAW, in truth: where it is at every sample. It tells the plugin its place at each block's start.
struct Daw final : juce::AudioPlayHead {
	double rate = 48000, ppq = 0;
	bool playing = false;
	double loopStart = 0, loopEnd = 0; // no loop: 0 and 0
	bool looping = true;               // that is on
	bool split = false;                // a block ends where the loop does (Live, Reaper; the others go round inside one)
	bool renders = false;              // offline: it plays on past the loop's end, whatever it tells (Reaper)
	double bpm = 120, loopBpm = 120;   // from the loop's middle on, and before that
	double sway = 0;                   // the tempo goes up and down all the time, by so much of it
	double grain = 0;                  // it tells its place rounded, to so many quarter notes (GarageBand)
	double bar = 4, bar2 = 4, bar2At = 1e9; // the bars' length, and from a bar line on another
	std::vector<double> places;        // of this block's samples

	bool loops() const { return loopEnd > 0 && looping; }
	double tempo() const
	{
		const double t = loopEnd > 0 && ppq < (loopStart + loopEnd) / 2 ? loopBpm : bpm;
		return sway > 0 ? t * (1 + sway * std::sin(ppq * 1.7)) : t;
	}
	double barLine(double at) const { return at < bar2At ? std::floor(at / bar + 1e-9) * bar : bar2At + std::floor((at - bar2At) / bar2 + 1e-9) * bar2; } // the last
	double nextBar(double at) const // that or the next
	{
		if (at > bar2At)
			return bar2At + std::ceil((at - bar2At) / bar2 - 1e-9) * bar2;
		return std::min(bar2At, std::ceil(at / bar - 1e-9) * bar);
	}
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo i;
		i.setIsPlaying(playing);
		i.setPpqPosition(grain > 0 ? std::round(m_place / grain) * grain : m_place);
		i.setBpm(m_bpm);
		i.setTimeSignature(TimeSignature{int(m_place < bar2At ? bar : bar2), 4});
		i.setPpqPositionOfLastBarStart(barLine(m_place));
		if (loops()) {
			i.setIsLooping(true);
			i.setLoopPoints(LoopPoints{loopStart, loopEnd});
		}
		return i;
	}
	// The next block, of up to `most` samples: its length, and the place of each sample.
	int block(int most)
	{
		m_place = ppq;
		m_bpm = tempo();
		places.clear();
		for (int i = 0; i < most; ++i) {
			places.push_back(ppq);
			if (!playing)
				continue;
			const double was = std::exchange(ppq, ppq + tempo() / 60 / rate);
			if (loops() && !renders && was < loopEnd - 1e-9 && ppq >= loopEnd - 1e-9) {
				ppq = split ? loopStart : ppq - (loopEnd - loopStart);
				if (split)
					return i + 1;
			}
		}
		return most;
	}

private:
	double m_place = 0, m_bpm = 120;
};

// One way of playing: a loop or none, clicks on the timeline, stops, blocks.
struct Scene {
	Daw daw;
	double from = 0;
	int block = 128;
	bool any = false; // of any length up to that
	int clicks = 0;
	bool turnsLoop = false; // off or on while it plays
	bool stops = false, resumes = false;
	double slow = 0; // the machine sends a start up to so much later than asked, seconds
	int seconds = 8;
	std::string say() const
	{
		char s[500];
		std::snprintf(s, sizeof s, "from %.6f, loop %.6f to %.6f%s%s%s, %.1f BPM (%.1f in its first half)%s, %d/4 (%d from %.0f), %.0f Hz, blocks of %s%d, %d clicks%s%s%s", from, daw.loopStart, daw.loopEnd,
		              daw.split ? " split" : "", daw.renders ? " rendered" : "", turnsLoop ? " switched" : "", daw.bpm, daw.loopBpm, daw.sway > 0 ? " swaying" : "", int(daw.bar), int(daw.bar2), std::min(daw.bar2At, 999.0),
		              daw.rate, any ? "up to " : "", block, clicks, stops ? ", a stop" : "", daw.grain > 0 ? ", rounded" : "", slow > 0 ? ", slow" : "");
		return s;
	}
};

Scene any(Rng &r)
{
	Scene s;
	auto &d = s.daw;
	d.rate = r.of({44100.0, 48000.0, 48000.0, 96000.0});
	d.bar = r.of({4.0, 4.0, 4.0, 3.0});
	d.bpm = d.loopBpm = r.of({r.in(40, 300), 120.0, r.in(80, 180)});
	s.any = r.one(2);
	s.block = s.any ? r.of({64, 512, 2048}) : r.of({16, 64, 128, 441, 512, 1024, 2048});
	// places: on a bar line, on a 16th, a few clocks past one, on the half clocks (where a rule's own edge is), anywhere
	const auto place = [&](double bars) {
		const double b = std::floor(r.in(0, bars)) * d.bar;
		return b + r.of({0.0, 0.0, std::floor(r.in(0, 16)) / 4, r.in(0, 0.3), std::floor(r.in(0, 16)) / 48, r.in(0, 4)});
	};
	if (!r.one(5)) {
		d.loopStart = place(4);
		d.loopEnd = d.loopStart + r.of({d.bar, 2 * d.bar, 2 * d.bar, std::ceil(r.in(0, 8)) / 2, 0.25, r.in(0.5, 9)});
		d.split = r.one(2);
		s.from = r.one(2) ? d.loopStart : d.loopStart + r.in(0, d.loopEnd - d.loopStart - 0.01);
		s.turnsLoop = r.one(6);
		d.looping = !s.turnsLoop || r.one(2);
		d.renders = r.one(8);
	} else
		s.from = r.one(6) ? -r.in(0, 4) : place(8);
	// a tempo that changes in the loop's middle
	if (r.one(4) && (d.loopEnd - d.loopStart) * 60 / 300 / 1.6 * d.rate > 4 * s.block)
		d.loopBpm = d.bpm * r.in(0.6, 1.6);
	else if (r.one(4) && s.block <= 1024)
		d.sway = r.of({0.001, 0.02, 0.1});
	if (r.one(6) && !d.split)
		d.grain = 1.0 / 15360;
	s.clicks = r.one(3) ? 1 + int(r.in(0, 4)) : 0;
	if (r.one(5) && d.loopEnd == 0) { // the bars change on the way
		d.bar2At = (std::floor(std::max(0.0, s.from) / d.bar) + 2) * d.bar;
		d.bar2 = r.of({3.0, 4.0});
	}
	s.stops = r.one(3), s.resumes = r.one(2);
	s.slow = r.one(4) ? 0.003 : 0;
	return s;
}

// What the DAW did, sample by sample, as it plays the scene block by block.
struct Truth {
	enum How { Play, Wrap, Click };
	struct Came {
		int64_t from;
		double clock; // it came in at (a loop's start, exactly)
		How how;
		double back = 0;     // clocks from where it had been
		bool backs = false;  // back from where it told it would be
		int64_t to = int64_t(1) << 60;
		int64_t known = 0;     // when the machine can know that it came in: at once, or at the next block
		bool stopped = false; // the DAW was, at the end
		bool switched = false; // the loop off or on meanwhile
		bool loops = false;    // it is on
	};
	struct Block {
		int64_t at;
		double off;    // samples it was at the end from where it told
		double change; // of the tempo it told, from the last block's
	};
	std::vector<double> clock;
	std::vector<char> on;
	std::vector<Came> times;
	std::vector<Block> blocks;
	Scene s;
	Daw &d = s.daw;
	Rng r;
	const int64_t total = int64_t(s.seconds * d.rate);
	int64_t stopAt = -1, resumeAt = -1, switchAt = -1;
	int64_t at = 0;              // this block's first sample
	double told = 0, bpm = 0;    // what it told there

	Truth(const Scene &scene, Rng rng) : s(scene), r(rng)
	{
		for (int k = 0; k < s.clicks; ++k)
			m_clicks.push_back(int64_t(r.in(0.2, s.seconds) * d.rate));
		if (s.stops)
			stopAt = int64_t(r.in(0.1, s.seconds) * d.rate);
		if (s.stops && s.resumes)
			resumeAt = stopAt + int64_t(r.in(0.03, 1) * d.rate) + s.block;
		if (s.turnsLoop)
			switchAt = int64_t(r.in(0.1, s.seconds) * d.rate);
		d.ppq = s.from;
		d.playing = true;
		came(0, s.from * 24, Play, 0);
	}
	Truth(const Truth &) = delete;
	// The next block's length; 0: the end.
	int block()
	{
		at = int64_t(clock.size());
		if (at >= total)
			return 0;
		const double near = 1.5 / 24 + s.block * 1.1 * std::max(d.bpm, d.loopBpm) / 60 / d.rate; // (a click no further than a block goes could be another tempo)
		if (stopAt >= 0 && at >= stopAt && d.playing) {
			d.playing = false;
			stopAt = -1;
			times.back().to = at;
			times.back().stopped = true;
		} else if (resumeAt >= 0 && at >= resumeAt && !d.playing) {
			d.playing = true;
			resumeAt = -1;
			if (r.one(2))
				d.ppq = elsewhere();
			came(at, d.ppq * 24, Play, 0);
		} else if (d.playing)
			for (auto &c : m_clicks)
				if (c >= 0 && at >= c && times.back().from != at) {
					c = -1;
					const double was = d.ppq, turn = d.loopEnd - d.loopStart, to = turn > 0 && was > turn && r.one(4) ? was - turn : elsewhere(); // (or back by just the loop's length, before it)
					// (it can't tell one that comes out where it would have been from playing on)
					if (std::abs(to - was) > near && std::abs(to - m_straight) > near && (std::abs(to + turn - m_straight) > near || to < d.loopStart - near)) {
						d.ppq = to;
						came(at, to * 24, Click, (was - to) * 24);
						times.back().backs = to < m_straight;
					}
				}
		if (switchAt >= 0 && at >= switchAt) {
			switchAt = -1;
			d.looping = !d.looping;
			times.back().switched = true;
		}
		told = d.ppq;
		const double before = std::exchange(bpm, d.tempo());
		const int n = d.block(s.any ? 1 + int(r.in(0, s.block)) : s.block);
		m_straight = told + n * bpm / 60 / d.rate;
		double off = 0, line = told;
		for (int i = 0; i < n; ++i) {
			const double c = d.places[size_t(i)] * 24;
			if (d.playing && !clock.empty() && c < clock.back() - 1 && times.back().from != at + i) {
				if (i > 0)
					line -= (d.loopEnd - d.loopStart);
				came(at + i, d.loopStart * 24, Wrap, (d.loopEnd - d.loopStart) * 24);
			}
			clock.push_back(c);
			on.push_back(d.playing);
			if (d.playing)
				off = std::max(off, std::abs(c / 24 - line - i * bpm / 60 / d.rate) * 60 / bpm * d.rate);
		}
		blocks.push_back({at, off, before > 0 ? std::abs(bpm / before - 1) : 0});
		return n;
	}
	// Samples from a block's end to its loop's end, or back, that make it one that ends there.
	double rounded() const { return 2 + 0.03 / 24 * 60 / std::min(d.bpm, d.loopBpm) * d.rate; }
	// Once it has all played: when each of those is known.
	void know()
	{
		const bool steady = d.sway == 0 && d.bpm == d.loopBpm && d.grain == 0 && !s.turnsLoop;
		for (auto &t : times) {
			const auto b = std::lower_bound(blocks.begin(), blocks.end(), t.from, [](const Block &x, int64_t v) { return x.at < v; });
			t.known = t.how != Wrap || steady ? t.from : b == blocks.end() ? total : b->at;
		}
	}
	// Whether what it told shows that it came in there: in a time without a place told it does if it only went round its loop.
	bool shows(size_t k) const
	{
		const auto b = std::lower_bound(blocks.begin(), blocks.end(), times[k].from, [](const Block &x, int64_t v) { return x.at < v; });
		if (b == blocks.end() || b->at < times[k].to)
			return true;
		while (!times[k].stopped && k + 1 < times.size() && times[k + 1].how == Wrap)
			if (b->at < times[++k].to)
				return true;
		return false;
	}
	// Samples that a line from one place it told to the next may be off by, around a sample.
	double slack(int64_t sample) const
	{
		double most = d.sway > 0 || d.bpm != d.loopBpm ? 0.0002 * d.rate : 0; // (one line for a millisecond of short blocks)
		auto b = std::upper_bound(blocks.begin(), blocks.end(), sample, [](int64_t v, const Block &x) { return v < x.at; });
		for (int k = 0; b != blocks.begin() && (k < 2 || b->at > sample - 2 * s.block); ++k)
			--b;
		for (; b != blocks.end() && b->at <= sample + s.block; ++b)
			most = std::max(most, b->off);
		return 2 * most + 2 * d.grain * 60 / std::min(d.bpm, d.loopBpm) / (1 - d.sway) * d.rate;
	}

private:
	double elsewhere() { return d.loopEnd > 0 && r.one(2) ? r.in(d.loopStart, d.loopEnd - 0.01) : std::floor(r.in(0, 8)) * d.bar + r.of({0.0, r.in(0, 0.2), r.in(0, 4)}); }
	void came(int64_t when, double to, How how, double back)
	{
		if (!times.empty() && times.back().to > when)
			times.back().to = when;
		times.push_back({when, to, how, back});
		times.back().loops = d.loops();
		times.back().backs = how == Wrap;
	}
	std::vector<int64_t> m_clicks;
	double m_straight = 0; // where the last block led, as it told its place and its tempo
};

using Bars = lemus::BarLine;

// The clock a machine should start on, the DAW in at a clock: the bar line it has just passed or the next, or in a loop
// with none the 16th, never before the top.
double startFor(const Daw &d, double in, bool song, bool loops)
{
	const double sixteenth = std::max(0.0, 6 * std::ceil((in - Bars::kLate + 1e-6) / 6));
	if (song)
		return sixteenth;
	const auto from = [&](double clock) { return d.nextBar((clock - Bars::kLate + 1e-6) / 24) * 24; };
	const double bar = from(in);
	if (loops && in < d.loopEnd * 24 && bar > d.loopEnd * 24 - Bars::kRounding && from(d.loopStart * 24) > d.loopEnd * 24 - Bars::kRounding)
		return sixteenth;
	return std::max(0.0, bar);
}

// The clocks a machine may start on for a time the DAW came in: by where that was, and by where it is once that is known.
std::vector<double> ways(const Truth &truth, const Truth::Came &t, bool song)
{
	const Daw &d = truth.s.daw;
	const double eps = 1e-5 + 24 * d.grain; // (as it may have told it)
	std::vector<double> all;
	const auto add = [&](double in) {
		for (const double off : {-eps, 0.0, eps})
			for (const bool loops : {t.loops && !d.renders, !d.renders && t.loops != (t.switched || (truth.s.turnsLoop && t.how == Truth::Wrap))})
				if (const double clock = startFor(d, in + off, song, loops); std::find(all.begin(), all.end(), clock) == all.end())
					all.push_back(clock);
	};
	add(t.clock);
	if (t.known > t.from && t.known < int64_t(truth.clock.size()))
		add(truth.clock[size_t(t.known)]);
	return all;
}
// A machine that takes MIDI clock: gap, hold, lead, leadLeast, find; ahead; delay, clockGap, fastGap; tail.
struct Unit {
	const char *name;
	lemus::MidiClock::Times t;
};
const Unit kUnits[] = {
	{"tr909", {0.004, 0, 0, 0, 0, true, 0, 0, 0, 2}},
	{"tr707", {0.005, 0, 0.005, 0.005, 0, true, 0.005, 0.002, 0, 2}},
	{"sp12", {0, 0, 0.0045, 0, 0, true, 0, 0, 0, 0}},
	{"hr16", {0.005, 0, 0, 0, 0, false, 0, 0.002, 0, 0}},
	{"r100", {0.010, 0, 0, 0, 0, false, 0, 0.006, 0.004, 0}},
	{"ry30", {0, 0.010, 0, 0, 0.031, false, 0, 0, 0, 0}},
};

// Plays the scene; what went wrong, or nothing.
std::string play(const Scene &scene, const Unit &u, Rng r, bool song, bool print = false)
{
	Truth truth(scene, r);
	const auto &s = truth.s;
	auto &d = truth.d;
	lemus::MidiClock clock;
	const auto samples = [&](double seconds) { return int64_t(std::ceil(seconds * d.rate)); };
	const int64_t delay = std::lround(u.t.delay * d.rate);
	clock.prepare(d.rate, u.t);
	const double fastest = std::max(d.bpm, d.loopBpm) * (1 + d.sway) / 60 * 24 / d.rate; // clocks a sample
	const int64_t gap = samples(u.t.gap), hold = std::max(gap, samples(u.t.hold)), lead = samples(u.t.lead), slow = samples(s.slow), early = u.t.ahead ? gap + lead : 0;
	// to catch up the clocks a late start owes, one at a time
	const double pace = u.t.clockGap * d.rate, behind = pace / std::max(0.02, 1 - pace * fastest);

	struct Began {
		int64_t first, clock, on; // the sample of the start and of its first clock, and the clock it is
		int64_t to = int64_t(1) << 60;
	};
	std::vector<Began> starts;
	bool running = false;
	int64_t turnAt = -1000000, lastAt = -1000000, stoppedAt = -1000000, sent = 0;
	int after = 0;
	char why[240];
	Rng own{r.s ^ 0x5bd1e995};
	size_t run = 0; // the time the DAW came in that the machine is in
	while (const int n = truth.block()) {
		const int64_t at = truth.at;
		clock.block(&d, n, true, d.renders);
		int pos = 0, clocks = 0;
		for (int guard = 0;; ++guard) {
			const auto e = clock.next(pos, song);
			if (!e)
				break;
			if (e.at > pos && own.one(3)) { // something else came first
				const auto again = clock.next(pos + int(own.in(0, e.at - pos)), song);
				if (again.what != e.what || again.at != e.at)
					return "asked again, it changed its mind" + (print ? " from " + std::to_string(pos) + ": " + std::to_string(e.what) + " at " + std::to_string(e.at) + ", then " + std::to_string(again.what) + " at " + std::to_string(again.at) : "");
			}
			const int64_t when = at + e.at;
			if (e.at < pos || e.at >= n || when < lastAt)
				return "out of order";
			if (guard > 3000)
				return "too many in a block";
			if (e.what == lemus::MidiClock::Event::Start && slow > 0 && when < stoppedAt + slow) { // the firmware is still stopping
				if (stoppedAt + slow >= at + n)
					break;
				pos = int(stoppedAt + slow - at);
				continue;
			}
			if (print)
				std::printf("  %9lld %8.3f %s\n", (long long)when, truth.clock[size_t(std::max<int64_t>(0, when - delay))], e.what == lemus::MidiClock::Event::Stop ? "Stop" : e.what == lemus::MidiClock::Event::Start ? "Start" : "Clock"), std::printf("%s", e.what == lemus::MidiClock::Event::Start && song ? (std::to_string(6 * e.sixteenth) + " is the start's\n").c_str() : "");
			pos = e.at;
			lastAt = when;
			if (e.what == lemus::MidiClock::Event::Stop) {
				if (!running)
					return "a stop with no start before it";
				if (when - turnAt < hold)
					return "a stop too soon after the start";
				running = false;
				starts.back().to = turnAt = stoppedAt = when;
				after = 0;
			} else if (e.what == lemus::MidiClock::Event::Start) {
				if (running)
					return "a start with no stop before it";
				if (when - turnAt < gap)
					return "a start too soon after the stop";
				running = true;
				turnAt = when;
				sent = 0;
			} else {
				++clocks;
				if (!running && ++after > u.t.tail)
					return "a clock while stopped";
				if (running && sent++ == 0) {
					starts.back().clock = when;
					if (when - starts.back().first < samples(u.t.leadLeast))
						return "the first clock too soon after the start";
				}
			}
			clock.sent(e, pos);
			if (e.what == lemus::MidiClock::Event::Start)
				starts.push_back({when, int64_t(1) << 40, clock.started()});
		}
		if (clocks > 16 + double(n + (d.loopEnd > 0 ? s.block : 0)) * fastest * 1.1)
			return "a flood of " + std::to_string(clocks) + " clocks in a block";
		// at the block's end it is where the DAW is
		const int64_t then = at + n - 1 - delay;
		while (run + 1 < truth.times.size() && then >= truth.times[run + 1].from)
			++run;
		const auto &t = truth.times[run];
		if (then < 0)
			continue;
		if (!truth.on[size_t(then)]) {
			if (running && then > t.to + hold + samples(0.001) && starts.back().first < t.to + delay - std::max(lead, samples(u.t.find))) // (one just before may be the next's)
				return "still running after the DAW's Stop";
			continue;
		}
		if (!running || starts.back().clock > at + n) // (whether it should: below)
			continue;
		const double settled = double(hold + slow) + 8 * behind + double(samples(0.02)) + (!d.split ? double(s.block) * fastest * behind : 0); // (round its loop inside a block: all the clocks of that at once)
		if (double(then + delay - std::max(starts.back().clock, t.from + delay + s.block)) < settled || t.to - then < early + samples(0.002) + s.block)
			continue;
		const double c = truth.clock[size_t(then)], off = truth.slack(then) * fastest + 2 * fastest + 1e-3 + 24 * d.grain, is = double(starts.back().on + sent - 1);
		if (is < std::floor(c - off - (pace * fastest > 0.5 ? 1 : 0)) || is > std::floor(c + off)) {
			std::snprintf(why, sizeof why, "at sample %lld the DAW is at clock %.3f, the machine at %.0f", (long long)then, c, is);
			return why;
		}
	}
	if (print)
		for (size_t k = 0; k < truth.times.size(); ++k)
			std::printf("  time %zu: in at sample %lld on clock %.3f%s to %lld%s\n", k, (long long)truth.times[k].from, truth.times[k].clock, truth.times[k].how == Truth::Wrap ? " (a wrap)" : truth.times[k].how == Truth::Play ? " (Play)" : "", (long long)truth.times[k].to, truth.times[k].stopped ? " (Stop)" : "");
	truth.know();
	while (!starts.empty() && starts.back().first >= truth.total - early - std::max(lead, samples(u.t.find)) - 2)
		starts.pop_back(); // (for what comes after that)
	size_t spare = u.t.ahead && s.turnsLoop ? 2 : 0; // starts for a loop's start it was about to go to, and went elsewhere, or its loop was off by then (and then one where it is)
	for (size_t k = 0; u.t.ahead && k < truth.times.size(); ++k)
		if (const auto &t = truth.times[k]; t.to < truth.total && (t.stopped || k + 1 == truth.times.size() || truth.times[k + 1].how != Truth::Wrap) &&
			std::abs(d.loopEnd * 24 - truth.clock[size_t(t.to - 1)]) < double(early + std::max(lead, samples(u.t.find)) + s.block) * fastest + 0.1)
			++spare;
	if (starts.size() > truth.times.size() + spare)
		return std::to_string(starts.size()) + " starts, the DAW came in " + std::to_string(truth.times.size()) + " times";
	const auto rounded = int64_t(std::ceil(truth.rounded()));
	// each time the DAW came in: where the machine started, and when
	size_t next = 0;
	for (size_t k = 0; k < truth.times.size(); ++k) {
		const auto &t = truth.times[k];
		if (!truth.shows(k))
			continue; // it came in and went between two places it told
		const bool ends = k + 1 == truth.times.size();
		const int64_t to = std::min(ends || t.stopped ? t.to : std::max(t.to, truth.times[k + 1].known), truth.total), odd = int64_t(std::ceil(truth.slack(t.from))) + 2;
		auto ok = ways(truth, t, song);
		const int64_t sooner = std::max(lead, samples(u.t.find)); // a start goes so long before its first clock
		// it hears of it in time if it comes in from a stop, or, where it needs to know before, at a loop's end it is told of
		const bool fresh = k == 0 || (t.how == Truth::Play && t.from - truth.times[k - 1].to > samples(0.05));
		const bool foreseen = u.t.ahead && t.how == Truth::Wrap && t.known == t.from && !s.turnsLoop && t.from - truth.times[k - 1].known > samples(0.05);
		const int64_t late = odd + slow + (fresh ? 0 : foreseen ? (d.bpm != d.loopBpm ? early : 0) : gap + hold + lead + samples(u.t.leadLeast) + early);
		// when it can start on one of those: as the DAW is there, once it is known that it came in
		const auto due = [&](double clock) {
			int64_t when = t.known;
			if (t.known > t.from && t.known < to && truth.clock[size_t(when)] > clock + Bars::kLate - 1e-3)
				return to; // (too long past)
			while (when < to && when < t.to && truth.clock[size_t(when)] < clock - 1e-6)
				++when;
			return when < t.to || when == t.known ? when : to;
		};
		while (next < starts.size() && starts[next].first < t.from + delay - early - sooner - odd)
			++next;
		const size_t all = ok.size();
		ok.erase(std::remove_if(ok.begin(), ok.end(), [&](double c) { return due(c) >= to; }), ok.end()); // (gone again before that)
		if (ok.empty())
			continue;
		int64_t latest = 0;
		for (const double c : ok)
			latest = std::max(latest, due(c));
		const Began *got = nullptr;
		for (size_t j = next; j < starts.size() && got == nullptr && starts[j].first < to + delay - early - sooner - odd; ++j)
			if (starts[j].to > t.known + delay + odd + hold && std::find(ok.begin(), ok.end(), double(starts[j].on)) != ok.end()) // (else the last time's)
				got = &starts[j];
		if (got == nullptr) {
			if (ok.size() < all || latest + late + hold + early + sooner + samples(0.001) >= std::min(to, t.to) || latest + delay + late + hold + s.block >= truth.total || t.switched || (!ends && truth.times[k + 1].switched))
				continue; // no time for one, or too short a time to tell; (or it may wait for a bar line that the loop, on by then, doesn't come to)
			std::snprintf(why, sizeof why, "silent from clock %.3f to %.3f: no start at %.0f (time %zu)", t.clock, truth.clock[size_t(to - 1)], ok.front(), k);
			return why;
		}
		next = size_t(got - starts.data()) + 1;
		const int64_t when = due(double(got->on)), swing = int64_t(std::ceil(truth.slack(std::min(when, truth.total - 1)))) + 2 + (d.split ? 0 : rounded);
		if (got->clock >= int64_t(1) << 40 && when + delay + late + swing + samples(0.001) < std::min({got->to, std::min(to, t.to) + delay, truth.total})) {
			std::snprintf(why, sizeof why, "a start on clock %lld and no clock after it (time %zu)", (long long)got->on, k);
			return why;
		}
		if (got->clock >= int64_t(1) << 40)
			continue;
		if (got->clock - when - delay > late + swing || when + delay - got->clock > swing + (t.known - t.from)) {
			std::snprintf(why, sizeof why, "its first clock, %lld, was %lld samples late (time %zu)", (long long)got->on, (long long)(got->clock - when - delay), k);
			return why;
		}
		if ((fresh || foreseen) && slow == 0 && got->first > t.known && got->clock - got->first < lead - swing) {
			std::snprintf(why, sizeof why, "its start on clock %lld came only %lld samples before that (time %zu)", (long long)got->on, (long long)(got->clock - got->first), k);
			return why;
		}
		// and its stop, as the DAW stops or goes elsewhere
		const int64_t back = int64_t(std::ceil(truth.slack(to - 1))) + (d.split ? 0 : rounded);
		const bool off = u.t.ahead && s.turnsLoop && got->to < std::min(t.to, truth.total) && std::abs(truth.clock[size_t(got->to)] - d.loopEnd * 24) < 1 + double(early) * fastest; // its loop went off just before its end
		if (to < truth.total && got->to < int64_t(1) << 60 && !off && (got->to > to + delay + odd + hold + back || got->to < std::min(t.to, to) + delay - early - odd - back)) {
			std::snprintf(why, sizeof why, "it stopped %lld samples after the DAW went (time %zu)", (long long)(got->to - to - delay), k);
			return why;
		}
	}
	return {};
}

// A machine that takes DIN sync.
struct DinUnit {
	const char *name;
	double low, first, half, delay; // seconds
	bool restarts;
};
const DinUnit kDinUnits[] = {
	{"tb303", 0.0054, 0.0021, 0.0021, 0, true}, // (tr606 too: the same firmware polling)
	{"tr808", 0, 0, 0.0032, 0.002, false}, // (its RUN goes up with the DAW, 2 ms before the first clock)
};

std::string playDin(const Scene &scene, const DinUnit &u, Rng r, bool print = false)
{
	Truth truth(scene, r), plays(scene, r); // (the same: all it does, and as it does it)
	while (truth.block()) {}
	const auto &s = truth.s;
	auto &d = plays.d;
	const auto samples = [&](double seconds) { return int64_t(std::ceil(seconds * d.rate)); };
	const int64_t delay = samples(u.delay);
	lemus::Follow follow, runs; // (runs: for a RUN line of its own, up that long before the first clock)
	follow.prepare(d.rate, double(delay));
	runs.prepare(d.rate);
	const int ahead = int(u.delay * d.rate);
	int64_t upFor = 0;
	lemus::DinClock din;
	char why[200];

	bool run = false, line = false, whole = true; // whole: every jump since RUN rose was of whole 16ths
	int64_t runAt = 0, lowFor = 1 << 20, edge = -(1 << 20), edges = 0, cameAt = 0;
	double path = 0; // clocks played since the start
	size_t came = 0;
	const double fastest = std::max(d.bpm, d.loopBpm) * (1 + d.sway), clocks = fastest / 60 * 24 / d.rate; // a sample
	const double slowest = std::min(d.bpm, d.loopBpm) * (1 - d.sway) / 60 * 24 / d.rate;
	// (above 312 BPM 0.4 of a clock, or it would fall behind)
	const double half = std::min(u.half, 1 / fastest);
	const lemus::DinClock::Times t{int(samples(u.low)), int(samples(u.first)), int(samples(half)), u.restarts};
	while (const int n = plays.block()) {
		follow.block(&d, n, true, d.renders);
		runs.block(&d, n, true, d.renders);
		for (int i = 0; i < n; ++i) {
			const int64_t now = plays.at + i, then = now - delay; // the DAW's sample it plays
			while (runs.turns(i))
				upFor = runs.now().came == lemus::Follow::Came::Play ? 0 : upFor;
			upFor = runs.playing() ? upFor + 1 : 0;
			din.next(follow, i, t, int(std::min<int64_t>(lowFor, 1 << 20)), u.delay == 0 || upFor > ahead);
			const bool on = then >= 0 && truth.on[size_t(then)];
			if (came < truth.times.size() && then >= truth.times[came].from) {
				const auto &c = truth.times[came++];
				whole = whole && std::abs(c.back / 6 - std::round(c.back / 6)) < 1e-6;
				cameAt = now;
			} else if (then > 0 && on && truth.on[size_t(then - 1)])
				path += truth.clock[size_t(then)] - truth.clock[size_t(then - 1)];
			if (din.run() != run) {
				if (!run && lowFor < t.low)
					return "RUN up too soon";
				run = !run;
				if (print)
					std::printf("  %9lld %8.3f RUN %s\n", (long long)now, truth.clock[size_t(std::max<int64_t>(0, then))], run ? "up" : "down");
				runAt = now, edges = 0, whole = true;
			}
			lowFor = run ? 0 : lowFor + 1;
			if (din.clock() != line) {
				line = !line;
				if (run && now - edge < t.half)
					return "clock edges too close";
				if (line && !run)
					return "a clock while stopped";
				if (line && (now - runAt < t.first || (edges == 0 && upFor <= ahead && u.delay > 0)))
					return "a clock too soon after RUN";
				edge = now;
				if (line && edges == 0 && !on)
					whole = false; // (it came in there a little before the DAW)
				if (line && edges++ == 0) {
					const double c = truth.clock[size_t(std::max<int64_t>(0, then))] + 0.02;
					path = c - 6 * std::floor(c / 6); // (the first clock is a 16th's)
				}
				if (print && line)
					std::printf("  %9lld %8.3f clock %lld\n", (long long)now, truth.clock[size_t(std::max<int64_t>(0, then))], (long long)edges);
			}
			if (!on) {
				if (then >= 0 && run && then > truth.times[came - 1].to + 2 && came == truth.times.size()) // (it may come in a little before the DAW)
					return "still running after the DAW's Stop";
				continue;
			}
			if (then + 2 >= int64_t(truth.clock.size()) || (came < truth.times.size() && then + 2 >= truth.times[came].from))
				continue; // (to a sample)
			// in step with the DAW: after a 16th to start on, and the clocks since sent at once
			const double settle = double(t.low + t.first + s.block) + 14 / slowest + 8 * 2 * t.half / std::max(0.1, 1 - 2 * t.half * clocks);
			if (double(now - cameAt) < settle)
				continue;
			if (const auto &c = truth.times[came - 1]; c.to - then <= int64_t(truth.slack(then)) + 2 || (c.to < plays.at + n && c.to - then <= s.block && (c.stopped || (came < truth.times.size() && (truth.times[came].how != Truth::Wrap || !truth.shows(came))))))
				continue; // (it may have been gone from there already)
			const double c = truth.clock[size_t(then)], late = c - std::floor(c), off = truth.slack(then) * clocks + 24 * d.grain;
			if (plays.at + n - then < 2 * s.block && std::abs(d.loopEnd * 24 - c) <= off + 3 * clocks)
				continue; // (the same, at a loop's end just after this block)
			if (!run || edges == 0)
				return "silent";
			if (late < 0.05 + 2 * clocks + off || late > 0.95 - off)
				continue;
			const int64_t is = ((edges - 1) % 6 + 6) % 6, want = (int64_t(std::floor(c)) % 6 + 6) % 6;
			if (is != want) {
				std::snprintf(why, sizeof why, "at sample %lld the DAW is at clock %.3f, the machine's clock is the %lld. of its 16th", (long long)then, c, (long long)is);
				return why;
			}
			if (whole && d.bpm == d.loopBpm && std::abs(path - std::round(path)) > 0.1 && edges - 1 != int64_t(std::floor(path))) {
				std::snprintf(why, sizeof why, "at sample %lld it should have had %.3f clocks, not %lld", (long long)then, path, (long long)edges - 1);
				return why;
			}
		}
	}
	if (print)
		for (size_t k = 0; k < truth.times.size(); ++k)
			std::printf("  time %zu: in at sample %lld on clock %.3f%s\n", k, (long long)truth.times[k].from, truth.times[k].clock, truth.times[k].how == Truth::Wrap ? " (a wrap)" : "");
	return {};
}

// One of each that a way of playing at random hardly meets.
struct Head final : juce::AudioPlayHead {
	PositionInfo at;
	juce::Optional<PositionInfo> getPosition() const override { return at; }
};
void cases()
{
	using What = lemus::MidiClock::Event;
	const auto unit = [](const std::string &name) { return *std::find_if(std::begin(kUnits), std::end(kUnits), [&](const Unit &u) { return name == u.name; }); };
	// a head at 120 BPM and 48 kHz, in 4/4; what a clock sends in the next block of it, and the DAW a block on
	const auto tells = [](Head &h, bool playing, double ppq) {
		h.at.setIsPlaying(playing);
		h.at.setPpqPosition(ppq);
		h.at.setBpm(120.0);
		h.at.setTimeSignature(juce::AudioPlayHead::TimeSignature{4, 4});
		h.at.setPpqPositionOfLastBarStart(4 * std::floor(ppq / 4));
	};
	const auto loops = [](Head &h, double start, double end) {
		h.at.setIsLooping(true);
		h.at.setLoopPoints(juce::AudioPlayHead::LoopPoints{start, end});
	};
	struct Sent {
		std::string what; // F: Stop, S: Start, c: Clock
		int64_t sixteenth = 0;
	};
	const auto send = [](lemus::MidiClock &c, Head &h, int n, bool song) {
		Sent s;
		c.block(&h, n, true, false);
		for (int pos = 0; const auto e = c.next(pos, song);) {
			c.sent(e, pos = e.at);
			s.what += e.what == What::Stop ? 'F' : e.what == What::Start ? 'S' : 'c';
			s.sixteenth = e.what == What::Start ? e.sixteenth : s.sixteenth;
			if (s.what.size() > 2000)
				break;
		}
		return s;
	};
	{ // two real DAWs, as they told a plugin their places (27 December 2026): every machine starts with the loop, the first time round too
		Scene live, band;
		live.daw.rate = band.daw.rate = 44100;
		live.daw.bpm = live.daw.loopBpm = 133.7;
		live.daw.loopStart = live.from = 8, live.daw.loopEnd = 24, live.daw.split = true, live.block = 512, live.seconds = 24;
		band.daw.bpm = band.daw.loopBpm = 141;
		band.daw.loopEnd = 16, band.from = -0.01875, band.block = 1024, band.seconds = 24; // (it plays from 8 ms before the bar)
		for (const auto *s : {&live, &band}) {
			std::string wrong;
			for (const auto &u : kUnits)
				for (const bool song : {false, true})
					if (const auto why = play(*s, u, Rng{1}, song); !why.empty())
						wrong += std::string(wrong.empty() ? "" : "; ") + u.name + ": " + why;
			for (const auto &u : kDinUnits)
				if (const auto why = playDin(*s, u, Rng{1}); !why.empty())
					wrong += std::string(wrong.empty() ? "" : "; ") + u.name + ": " + why;
			check(wrong.empty(), std::string("a loop as ") + (s == &live ? "Live 12" : "GarageBand") + " plays it" + (wrong.empty() ? "" : " (" + wrong + ")"));
		}
	}
	{ // a session saved as it played, opened with the DAW stopped: a stop, then the clocks the firmware needs to take it, apart
		lemus::MidiClock c;
		c.prepare(48000, unit("tr909").t);
		c.restart(true);
		Head h;
		tells(h, false, 0);
		std::string all;
		size_t most = 0;
		for (int k = 0; k < 40; ++k) {
			const auto s = send(c, h, 512, false).what;
			all += s, most = std::max(most, s.size());
		}
		check(all == "Fcc" && most == 1, "a machine that runs, the DAW stopped: a stop, and two clocks after it, apart (sent " + all + ")");
	}
	for (const char *name : {"tr909", "hr16", "r100", "ry30"}) { // it waits for a bar line as it is switched to its song, or in that for a 16th and back
		for (const bool song : {false, true}) {
			if (song && unit(name).t.find > 0)
				continue; // (its start there goes out at once)
			lemus::MidiClock c;
			c.prepare(48000, unit(name).t);
			Head h;
			double ppq = song ? 1.0 + 5.5 / 24 : 1.1;
			size_t most = 0;
			int64_t from = -1;
			std::string all;
			for (int k = 0; k < 900; ++k, ppq += 128 / 24000.0) {
				tells(h, true, ppq);
				const auto s = send(c, h, 128, song != (k >= (song ? 1 : 400))); // (400 blocks: to beat 3.2)
				most = std::max(most, s.what.size());
				all += s.what;
				if (from < 0 && s.what.find('S') != std::string::npos)
					from = s.sixteenth;
			}
			const int64_t want = song ? 16 : 13;
			check(most <= 3 && from == want && std::count(all.begin(), all.end(), 'S') == 1,
			      std::string(name) + (song ? " switched to its pattern" : " switched to its song") + " as it waits: it starts on the 16th " + std::to_string(want) + " (" + std::to_string(from) + ", " + std::to_string(most) + " at once at most)");
		}
	}
	for (const char *name : {"tr909", "tr707", "sp12"}) { // the loop's start moved as the start there has gone out already, ahead of it
		size_t most = 0;
		for (int late = 1; late < 12; ++late) {
			lemus::MidiClock c;
			c.prepare(48000, unit(name).t);
			Head h;
			double ppq = 998, start = 0;
			for (int k = 0; k < 1200; ++k) {
				tells(h, true, ppq);
				loops(h, start, 1000);
				most = std::max(most, send(c, h, 128, false).what.size());
				ppq += 128 / 24000.0;
				if (ppq > 1000 - late * 128 / 24000.0)
					start = 996;
				if (ppq >= 1000 - 1e-9)
					ppq -= 1000 - start;
			}
		}
		check(most <= 6, std::string(name) + ", the loop's start moved just before its end: no flood of clocks (" + std::to_string(most) + " at once at most)");
	}
}

} // namespace

int main(int argc, char **argv)
{
	if (argc > 1 && argv[1][0] == '-') // (--no-skips, which the machines' own tests take)
		--argc, ++argv;
	const int times = argc > 1 ? std::atoi(argv[1]) : 1500;
	const uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 1;
	const auto many = [&](const std::string &name, bool print, const auto &once) {
		int wrong = 0;
		std::string first;
		for (int k = 0; k < times; ++k) {
			const uint64_t mine = seed + uint64_t(k) * 2654435761u;
			Rng r{mine};
			for (int i = 0; i < 4; ++i)
				r();
			const auto s = any(r);
			const auto why = once(s, r, false);
			if (!why.empty() && wrong++ == 0) {
				first = why + "; " + s.say() + " (seed " + std::to_string(mine) + ")";
				if (print)
					std::printf("%s\n", once(s, r, true).c_str());
			}
		}
		check(wrong == 0, name + ": " + std::to_string(wrong) + " of " + std::to_string(times) + " ways of playing wrong" + (first.empty() ? "" : " (" + first + ")"));
	};
	const std::string only = argc > 3 ? argv[3] : "";
	if (only.empty())
		cases();
	for (const auto &u : kUnits)
		for (const bool song : {false, true})
			if (only.empty() || (only == u.name && song == (argc > 4)))
				many(std::string("MIDI clock as the ") + u.name + " takes it" + (song ? ", from any 16th" : ", from the bar lines"), argc > 3,
				     [&](const Scene &s, Rng r, bool print) { return play(s, u, r, song, print); });
	for (const auto &u : kDinUnits)
		if (only.empty() || only == u.name)
			many(std::string("DIN sync as the ") + u.name + " takes it, from any 16th", argc > 3, [&](const Scene &s, Rng r, bool print) { return playDin(s, u, r, print); });
	std::printf(g_failures == 0 ? "\nAll checks passed.\n" : "\n%d failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
