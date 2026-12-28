// The DAW as MIDI's Start, Stop and clock (24 a quarter note), for a machine whose own firmware follows those and plays
// a pattern only from its step 1: it starts on the DAW's bar lines (BarLine.h), or, where the machine can find a place
// in a song, on its 16ths. A jump of the DAW, a loop's wrap among them, is a stop and a start at the new place, as a
// sequencer sends it. Where that comes late, the clocks since go at once, so the next step is on the DAW's grid.
//
// The machine asks for the next thing to send, runs up to it, sends it and says so:
//   m_clock.block(getPlayHead(), n, follows, isNonRealtime());
//   for (int pos = 0; const auto e = m_clock.next(pos, song);) { runTo(pos = e.at); send(e); m_clock.sent(e, pos); }
// It may send it later than asked (its firmware isn't ready): it asks again from there.
#pragma once

#include "Follow.h"

#include <cstdint>
#include <optional>
#include <utility>

namespace lemus {

class MidiClock {
public:
	// What the machine's firmware needs, in seconds (its docs say why).
	struct Times {
		double gap = 0;       // least from a stop to the next start, and from a start to the next stop
		double hold = 0;      // and from a start to the next stop, where that has to be longer
		double lead = 0;      // a start goes so long before its first clock
		double leadLeast = 0; // and at least so long before it, if that comes late
		double find = 0;      // for a start in a song, where the firmware first finds the place: so long before
		bool ahead = false;   // the stop for a loop's end goes before it, so that the start there comes in time
		double delay = 0;     // everything so long after the DAW (the plugin reports that)
		double clockGap = 0;  // least between clocks sent at once
		double fastGap = 0;   // and between the DAW's own, where they come faster than that
		int tail = 0;         // clocks after the DAW's Stop: the firmware finishes a stop on one

		// How long before a loop's end it has to be known, for all that to be in time (even just after a start).
		double known() const { return ahead ? std::max(0.0, lead + gap + std::max(gap, hold) - delay) : 0; }
	};
	struct Event {
		enum What { None, Stop, Start, Clock } what = None;
		int at = 0;            // the sample, in this block
		int64_t sixteenth = 0; // Start in a song: its place, in 16ths
		explicit operator bool() const { return what != None; }
	};

	// Before anything else, and as the DAW prepares again. It goes on where it was: its sequencer runs if it ran.
	void prepare(double rate, const Times &t)
	{
		rate = std::max(1.0, rate);
		const auto samples = [rate](double s) { return std::ceil(s * rate - 1e-9); };
		m_gap = samples(t.gap), m_hold = samples(std::max(t.gap, t.hold)), m_lead = samples(t.lead), m_leadLeast = samples(t.leadLeast), m_find = samples(std::max(t.lead, t.find));
		m_clockGap = std::round(t.clockGap * rate), m_fastGap = std::round((t.fastGap > 0 ? t.fastGap : t.clockGap) * rate);
		m_ahead = t.ahead;
		m_tailClocks = t.tail;
		m_follow.prepare(rate, t.delay * rate, t.known() * rate);
		m_rate = rate;
	}
	// The machine was switched on or loaded, its sequencer running or not. A DAW that plays starts it again.
	void restart(bool running)
	{
		m_follow.restart();
		m_running = running;
		m_going = false;
		m_start.reset();
		m_tail = 0;
		m_spacing = 0;
		m_since = kNever;
		m_turnAt = m_clockAt = m_startAt = kNever;
	}
	void block(juce::AudioPlayHead *head, int n, bool follows, bool renders)
	{
		m_n = std::max(0, n);
		if (n <= 0)
			return;
		for (auto *t : {&m_turnAt, &m_clockAt, &m_startAt, &m_due})
			*t = std::max(kNever, *t - m_follow.length());
		if (m_follow.block(head, n, follows, renders))
			m_going = false, m_start.reset(); // (that was for a loop's start it didn't go to)
	}
	bool playing() const { return m_follow.playing(); }
	int64_t started() const { return m_from; } // the clock the last start went on
	double each() const { return m_each; }     // samples from the last clock to the next, as the DAW plays

	// The next thing to send, at sample `from` or later; None: nothing more in this block. `song`: the machine can start
	// at a 16th. Asked again before that is sent (something else came first), it says the same.
	Event next(int from, bool song = false)
	{
		if (std::exchange(m_song, song) != song && m_start) // it waited for a start of the other kind
			m_since = m_follow.clock(m_follow.now(), from), m_start.reset();
		const auto event = [&](Event::What what, double at) {
			at = std::max(at, double(from));
			return at < m_n ? Event{what, int(at), what == Event::Start ? *m_start / 6 : 0} : Event{};
		};
		// What is done with one time the DAW comes in and plays, it goes on to the next, as soon as there is one: that begins
		// a moment before the DAW is there, where the machine needs it to.
		for (; m_n > 0; toNext()) {
			if (!m_going && !m_start && m_follow.now().playing)
				waits(); // (as it came in, before that is past)
			while (m_follow.next() != nullptr && m_follow.next() != m_follow.breaks() && m_follow.turns(from)) {}
			const auto &now = m_follow.now();
			const auto *then = m_follow.breaks(); // the DAW stops there, or comes in anew
			if (m_running && !m_going) // it ran before the DAW came here
				return event(Event::Stop, m_turnAt + m_hold);
			if (!now.playing) {
				if (m_tail > 0) {
					const double at = std::max({m_clockAt + m_spacing, m_turnAt, double(from)});
					if (const auto s = then != nullptr ? starts(*then) : std::nullopt; !s || at < s->due - lead())
						return event(Event::Clock, at);
				}
				if (then == nullptr)
					return {};
				continue;
			}
			double stop = kEver;
			std::optional<Place> again; // its next start after that, if it is known by now
			if (then != nullptr) {
				stop = m_follow.begins(*then);
				const auto *in = then->playing ? then : m_follow.after(*then); // (it may only stop for a moment)
				again = in != nullptr ? starts(*in) : std::nullopt;
				if (m_ahead && again)
					stop = std::min(stop, again->due - m_lead - m_gap);
			}
			if (m_going) {
				if (m_running)
					stop = std::max(stop, m_turnAt + m_hold);
				const bool fast = m_last + 1 > m_owedTo && m_each < m_clockGap; // the DAW's own clocks
				const double at = std::max({due(m_last + 1).first, m_clockAt + (fast ? m_fastGap : m_clockGap), m_startAt + m_leadLeast, double(from)});
				if (at < stop)
					return event(Event::Clock, at);
				if (m_running)
					return event(Event::Stop, stop);
			} else {
				if (!m_start || m_due > from) // (one that is due stays, until the machine can take it)
					waits();
				if (m_start) {
					const double at = std::max({m_due - lead(), m_turnAt + m_gap, double(from)});
					if (at >= m_n)
						return {};
					if (at + m_hold < stop || (at < stop && again && at + m_hold + m_gap <= again->due - lead())) // (else no time for both)
						return event(Event::Start, at);
				}
				if (then == nullptr)
					return {};
			}
		}
		return {};
	}
	// It was sent, at sample `at`.
	void sent(const Event &e, int at)
	{
		if (e.what == Event::Stop) {
			m_running = false;
			m_turnAt = at;
			if (m_going)
				toNext();
			if (m_spacing <= 0) // (loaded as it ran: no clock yet)
				m_spacing = std::ceil(m_rate / 48), m_clockAt = at; // at 120 BPM
			m_tail = m_tailClocks; // (for when the DAW stops)
		} else if (e.what == Event::Start) {
			skip(e, at);
			m_running = true;
			m_tail = 0;
			m_turnAt = m_startAt = at;
		} else if (e.what == Event::Clock) {
			m_clockAt = at;
			if (!m_going) {
				--m_tail;
				return;
			}
			++m_last;
			m_each = due(m_last + 1).second;
			m_spacing = std::ceil(m_each);
		}
	}
	// The machine doesn't take this start (its song is over there): the clocks go on without one.
	void skip(const Event &, int at)
	{
		m_from = m_start.value_or(0);
		m_last = m_from - 1;
		m_owedTo = int64_t(std::floor(m_follow.clock(m_follow.now(), std::max(double(at), m_follow.begins(m_follow.now())))));
		m_start.reset();
		m_going = true;
		m_clockAt = kNever;
	}

private:
	static constexpr double kNever = -1e9, kEver = 1e18;
	double lead() const { return m_song ? m_find : m_lead; }

	// Where a machine starts as the DAW comes in at a stretch, or waits in it: the clock and its sample. A bar line, or the
	// 16th the DAW is in or the next, never before the top. None: the DAW breaks off before that.
	struct Place {
		int64_t clock;
		double due;
	};
	// `was`: the clock it was to start on, as taken up to there.
	std::optional<Place> starts(const Follow::Stretch &from, std::optional<int64_t> was = {}) const
	{
		for (const auto *s = &from;; s = m_follow.after(*s)) { // (the bars or the tempo may change on the way)
			const double came = m_follow.first(*s), in = s == &m_follow.now() ? std::max(came, m_since) : came;
			const double late = s->came == Follow::Came::On || in > came ? BarLine::kRounding : BarLine::kLate;
			if (was && s->came == Follow::Came::On && double(*was) < in && in - BarLine::kLate < double(*was))
				return Place{*was, m_follow.begins(*s)}; // the DAW got there sooner than its tempo said
			const auto bar = m_song ? std::nullopt : s->bars.next(in, late);
			const int64_t clock = std::max(int64_t(0), bar ? int64_t(*bar) : 6 * int64_t(std::ceil((in - late + 1e-6) / 6.0)));
			const double due = m_follow.due(*s, double(clock));
			const auto *then = m_follow.after(*s);
			if (then == nullptr || due < m_follow.begins(*then))
				return Place{clock, due};
			if (!then->playing || then->came != Follow::Came::On)
				return {};
			was = clock;
		}
	}
	void waits() // for its start in the time the DAW is in
	{
		if (const auto s = starts(m_follow.now(), std::exchange(m_start, std::nullopt)))
			m_start = s->clock, m_due = s->due;
	}
	// The sample the DAW is at a clock, playing on, or kEver: it breaks off before that; and how far apart its clocks are there.
	std::pair<double, double> due(int64_t clock) const
	{
		for (const auto *s = &m_follow.now();; s = m_follow.after(*s)) {
			const double at = m_follow.due(*s, double(clock));
			const auto *then = m_follow.after(*s);
			const double each = 1.0 / (24.0 * s->per);
			if (then == nullptr || at < m_follow.begins(*then))
				return {at, each};
			if (!then->playing || then->came != Follow::Came::On)
				return {kEver, each};
		}
	}
	void toNext() // where the DAW next stops or comes in
	{
		if (const auto *then = m_follow.breaks())
			while (&m_follow.now() != then)
				m_follow.turn();
		m_going = false;
		m_start.reset();
		m_since = kNever;
	}

	Follow m_follow;
	double m_rate = 0;
	int m_n = 0; // this block's length
	double m_gap = 0, m_hold = 0, m_lead = 0, m_leadLeast = 0, m_find = 0, m_clockGap = 0, m_fastGap = 0; // samples
	bool m_ahead = false, m_song = false;
	int m_tailClocks = 0;

	bool m_running = false;         // a start went out since the last stop
	bool m_going = false;           // the clocks go, as the DAW plays: it was started for that, or needs none
	std::optional<int64_t> m_start; // else the clock its start goes on
	double m_due = 0;               // and when the DAW is there
	double m_since = kNever;        // the clock it can start from, if that is later than the DAW came in
	int64_t m_last = 0, m_owedTo = 0, m_from = 0; // the last clock sent; the DAW's at the start; the start's
	double m_turnAt = kNever, m_startAt = kNever, m_clockAt = kNever; // the last start or stop, start, and clock
	double m_each = 0, m_spacing = 0; // samples a clock of the DAW's, there, and when it last played
	int m_tail = 0;                 // clocks still to send after the DAW's Stop
};

} // namespace lemus
