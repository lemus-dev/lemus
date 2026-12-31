#pragma once

#include "board.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace drumulator {

// The Drumulator's 36 segments played by notes (SYNC: PATTERN): a hand on the panel, a foot on RUN/STOP's jack and the clock in
// CLK/CASS IN. A note presses the segment's two digits, stops the unit, starts it and gives the first clock late() samples after
// it. For one that comes while another is held the digits alone do: the unit goes over at the end of the one it plays. It settles
// that at the last sound before the end, up to 16 clocks early. For digits after that the hand stops it there and starts it on
// the new one at the end, so it sounds the same; for those too late even for that it starts afresh at once.
//
// The unit looks at each of its eight rows of keys every 13.1 ms. What it has seen and where it is in the segment are read from
// the CPU's own RAM (docs/firmware.md, "Playing segments from notes").
class PatternPlayer {
public:
	static constexpr int kPatterns = 36; // segments 11-16, then 21-26 and on to 66
	using Keys = std::array<bool, kKeyCount>;

	void prepare(double rate)
	{
		m_late = late(rate);
		m_turn = samples(kTurn, rate);
		m_digits = samples(kDigits, rate);
		m_first = samples(kFirst, rate);
		m_high = samples(0.001, rate);
		m_gap = samples(0.002, rate);
		m_least = samples(0.008, rate);
		m_even = samples(0.003, rate);
		m_wake = samples(0.005, rate);
		m_long = samples(0.1, rate);
		m_quiet = samples(0.0007, rate);
		m_sure = samples(0.006, rate);
	}
	// From a note to its segment's first clock, in samples.
	static int late(double rate) { return samples(kLate, rate); }

	// A segment's note, now. `held`: the one playing is held still. `place`: how far that is. `per`: clocks a sample. `tail`:
	// samples it goes on for. True: the unit starts afresh. False: it goes over at the end of the one playing.
	bool play(Board &b, int pattern, bool held, double place, double per, int tail)
	{
		const bool runs = m_state == State::Run && m_known && !m_stopping && running(b);
		const Way w = way(b, place);
		m_per = per;
		if (runs) {
			const bool set = selected(b) == pattern && state(b) != kDigit;
			const double turn = (m_turn + m_even) * per, all = set ? turn : (m_late + m_even) * per;
			// (let go just as this one comes, and that starts where the other ends: straight on)
			const bool on = tail >= m_late - 2 * m_even && std::abs(w.end - m_late * per) < m_even * per;
			const bool can = !m_restart && (w.settled ? w.next == aim(b, pattern) || (w.end >= all && !empty(b, pattern))
			                                          : w.last >= (set ? 0 : m_digits + m_even) * per || (w.end >= all && w.end - w.last >= turn && !empty(b, pattern)));
			if (can && (held || on)) {
				m_next = pattern;
				turnsBack(b);
				return false;
			}
		}
		// The one playing goes on until the unit has to be stopped. Its digits can come before that, unless it would go over to
		// the new one then.
		if (runs && !m_restart) {
			m_old = place;
			m_wait = std::clamp(tail, 0, m_late - m_turn);
			m_early = w.settled || w.end > m_wait * per + 1;
			if (!m_early)
				m_wait = std::min(m_wait, m_late - m_turn - m_digits / 2);
		} else {
			m_wait = m_state == State::Pick ? std::min(m_wait, m_late - m_turn) : 0;
			m_early = m_early && m_wait > 0;
		}
		if (m_wait == 0)
			halt();
		m_state = State::Pick;
		m_next = pattern;
		m_restart = m_stopping = false;
		return true;
	}
	// The note let go. None is silent: one let go before its first clock could be given is played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	// Nothing plays: the unit stopped and in segment mode, EXTERNAL CLOCK as asked, then the keys the user's.
	void ready(bool external)
	{
		m_external = external;
		m_state = State::Set;
		m_stopping = m_restart = false;
		m_wait = 0;
		halt();
	}
	// The keys the user's with the next drive(), the unit left as it is.
	void reset()
	{
		m_state = State::Idle;
		m_stop = m_stopping = m_restart = m_mine = m_applied = m_known = false;
		m_wait = 0;
		m_clock = 0;
		m_up = 0;
		m_for.fill(kLong);
	}
	bool playing() const { return m_state == State::Pick || m_state == State::Run; }
	bool hands() const { return m_mine; } // the keys are its own, not the user's
	bool run() const { return m_state == State::Run; }
	bool idle() const { return m_state == State::Idle; }

	// Once a sample. `users`: the keys as the user has them. `place`: clocks since the note's first, under 0 before that is
	// due.
	void drive(Board &b, const Keys &users, double place)
	{
		if (m_state == State::Run && m_stopping && (m_clock > 0 || m_silent) && (m_silent || m_since >= m_least) && place - m_behind >= m_length)
			ready(m_external);
		for (int *t : {&m_started, &m_since, &m_last})
			*t = std::min(*t + 1, kLong);
		for (int k = 0; k < kKeyCount; ++k)
			if (int &t = m_for[size_t(k)]; t >= 0)
				t = std::min(t + 1, kLong);
			else if (down(b, k))
				t = 0;
		if (m_wait > 0) {
			follow(b, m_old += m_per);
			if (--m_wait == 0)
				halt();
		}
		Keys now{};
		m_mine = m_state != State::Idle && !(m_state == State::Run && m_silent); // (nothing to do at an empty segment)
		if (m_state == State::Set) {
			m_stop = running(b);
			if (stopped(b, now) && home(b, now, true))
				m_state = State::Idle, m_mine = false;
		} else if (m_state == State::Pick) {
			m_stop = running(b); // (or a start of the hand's still on its way in)
			const bool off = m_wait == 0 && stopped(b, now);
			if (off ? home(b, now, false) && pick(b, now) && state(b) == kSegment : false)
				begin(b);
			else if (!off && (m_early || state(b) != kDigit))
				pick(b, now);
		}
		if (m_state == State::Run && !m_silent) {
			if (m_restart)
				again(b, now, place);
			else if (m_clock > 0)
				follow(b, place);
			else if (!running(b))
				tap(b, now, kRunStop, kFoot2), m_started = 0;
			else if (place >= 0 && m_started >= m_first) {
				m_behind = m_stopping ? place : 0;
				m_since = 0;
				clock();
			}
			m_mine = m_restart || selected(b) != m_next || state(b) == kDigit || !running(b);
			if (m_mine && !m_restart && running(b))
				pick(b, now);
			else if (m_mine && !m_restart && m_clock > 0) // stopped: by the user, or at an empty segment
				m_mine = false;
		}
		if (!m_mine)
			now = users;
		if (!m_applied || now != m_is) {
			for (int k = 0; k < kKeyCount; ++k) {
				if (k != kFoot1 && k != kFoot2)
					b.setKey(k, now[size_t(k)]);
				if (m_mine && now[size_t(k)] && !m_is[size_t(k)])
					m_for[size_t(k)] = -1;
			}
			b.setFootswitch(1, now[kFoot2]);
			m_is = now;
			m_applied = true;
		}
		b.setSyncIn(m_up > 0);
		m_up = std::max(0, m_up - 1);
	}

	// The segment the unit plays: the one it is set to, until it has settled on another.
	static int selected(Board &b) { return ram(b, kSelected); }
	// The one a note plays, as far as the unit has got.
	int segment(Board &b) const { return m_state == State::Run && m_clock > 0 && !m_silent && running(b) ? m_plays : -1; }
	static bool running(Board &b) { return ram(b, kFlags) & 1; }
	static bool external(Board &b) { return ram(b, kLights) & 0x20; }
	// Nothing recorded in it: the unit doesn't start on it, and beeps.
	static bool empty(Board &b, int pattern) { return first(b, pattern) == kEvents; }
	// Its own tempo.
	static double bpm(Board &b) { return b.read(uint16_t((early(b) ? 0x22c : 0x229) + ram(b, kTempo))); }

private:
	enum class State { Idle, Set, Pick, Run };
	// Note to first clock; STOP and RUN; the two digits; RUN to the first clock.
	static constexpr double kLate = 0.0580, kTurn = 0.0300, kDigits = 0.0420, kFirst = 0.001;
	// The CPU's RAM: 600C the lamps (bit 5 EXTERNAL CLOCK); 6016-6019 the keys as it last dealt with them, a bit each, low
	// down; 601B a PLAY button held (FF none); 6020 what the panel is at; 6022 bit 0 it runs; 6023 the segment it is set to; 602B
	// the clock it is at and 602C that of the next event, in the high four bits; 6035 its tempo; 604D the first digit; 604E the next event; 6050
	// bit 0 that is the next segment's first. 4802 on, five bytes a segment: where its events start. An event: its clock in the
	// high four bits, sounds in the rest and two bytes more; 15 there none, a byte; 3 the segment's end.
	static constexpr uint16_t kLights = 0x600c, kDealt = 0x6016, kHeld = 0x601b, kState = 0x6020, kFlags = 0x6022, kSelected = 0x6023, kClock = 0x602b,
	                          kNext = 0x602c, kFirstDigit = 0x604d, kTempo = 0x6035, kEvent = 0x604e, kBegins = 0x6050, kSegments = 0x4802, kEvents = 0x4802;
	static constexpr int kSegment = 0x08, kRunning = 0x09, kDigit = 0x40, kLong = 1 << 20, kNone = -2;
	static constexpr std::array<int, kKeyCount> never()
	{
		std::array<int, kKeyCount> a{};
		for (int &t : a)
			t = kLong;
		return a;
	}
	// The CPU's RAM at that address of OS 3.00's; 830405's has a byte or two less in places before it.
	static bool early(Board &b) { return b.read(0x226) != 0x19; }
	static uint16_t at(Board &b, int a) { return uint16_t(!early(b) ? a : a + (a >= 0x602f ? 3 : a >= 0x601a ? 2 : a >= 0x6016 ? 1 : 0)); }
	static int ram(Board &b, int a) { return b.read(at(b, a)); }
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	static int state(Board &b) { return ram(b, kState); }
	static uint16_t first(Board &b, int pattern)
	{
		const auto at = uint16_t(kSegments + 5 * pattern);
		return uint16_t(kEvents + (b.read(at) << 8 | b.read(uint16_t(at + 1))));
	}

	// Has the unit dealt with the key as down? (The foot's row reads the other way: the jack open is a key down.)
	static bool down(Board &b, int key)
	{
		const int bus = key / 4, bit = key % 4 + (bus % 2 == 0 ? 4 : 0), byte = bus % 2 == 0 ? bus / 2 : (bus + 1) / 2 % 4;
		return bool(ram(b, kDealt + byte) >> bit & 1) == (key == kFoot1 || key == kFoot2);
	}
	static bool up(Board &b)
	{
		for (int k = 0; k < kKeyCount; ++k)
			if (k != kFoot1 && down(b, k))
				return false;
		return true;
	}
	// A press: the key, or where the unit hasn't seen that up yet, the other one that does the same. One it has just seen gets
	// the time to do what it does.
	void tap(Board &b, Keys &now, int key, int other = -1)
	{
		int on = -1;
		for (const int k : {other, key})
			if (k >= 0 && m_for[size_t(k)] >= 0 && m_for[size_t(k)] < m_wake)
				return;
		for (const int k : {other, key})
			if (k >= 0 && !down(b, k) && (on < 0 || !m_is[size_t(on)] || !m_applied))
				on = k;
		if (on >= 0)
			now[size_t(on)] = true;
	}
	bool stopped(Board &b, Keys &now)
	{
		if (m_stop && !running(b))
			m_stop = false;
		if (m_stop)
			tap(b, now, kRunStop, kFoot2);
		return !m_stop;
	}
	// Stopped, out of whatever it is in to segment mode with EXTERNAL CLOCK as asked. `all`: out of a segment's first digit too.
	bool home(Board &b, Keys &now, bool all)
	{
		const int s = state(b);
		if (b.midiListening()) { // (it starts anew)
			now[kEnter] = true;
			return false;
		}
		if ((s == kDigit && !all) || (s == kSegment && external(b) == m_external))
			return true;
		m_alone = (s & 0xf8) == 0x58 ? m_alone + 1 : 0;
		if (s == 0 || m_alone > 0) { // (starting up; EXTERNAL CLOCK's own, until that is let go, or 830405's computer port, until ENTER)
			now[kEnter] = m_alone > m_long;
			return false;
		}
		tap(b, now, s == kSegment ? kExtClock : s == 0x10 || s == 0x15 ? kSongSegment : s == 0x60 ? kCassette : kEnter);
		return false;
	}
	// The segment's two digits.
	bool pick(Board &b, Keys &now)
	{
		static constexpr int kKeys[6] = {kClaveBass, kCowSnare, kClapRim, kHhoHiTom, kHhcMidTom, kRideLoTom};
		const int s = state(b);
		if (s != kDigit && selected(b) == m_next)
			return true;
		if (s != kDigit && s != kSegment && s != kRunning) {
			if (s != 0 && (s & 0xf8) != 0x58)
				tap(b, now, kEnter);
		} else if (ram(b, kHeld) == 0xff)
			tap(b, now, kKeys[s == kDigit && ram(b, kFirstDigit) == m_next / 6 ? m_next % 6 : m_next / 6]);
		return false;
	}
	void begin(Board &b)
	{
		m_state = State::Run;
		m_silent = empty(b, m_next);
		m_plays = m_next;
		m_comes = -1;
		m_clock = 0;
		m_started = 0;
	}

	// Where the unit is: clocks to the last event before the segment's end (0 or less: it has had that and is settled on the
	// next one) and to that end, from `place`.
	struct Way {
		double last = 0, end = 0;
		int next = 0;
		bool settled = false;
	};
	Way way(Board &b, double place) const
	{
		Way w = m_way;
		const double from = double(m_seen) - (place - m_behind);
		w.last = w.settled ? 0 : w.last + from;
		w.end += from;
		if (!w.settled && w.last > 0)
			w.next = selected(b);
		return w;
	}
	// Has the unit dealt with the last clock? Its next event is a later one then, and stands still.
	bool dealt(Board &b)
	{
		const std::array<int, 5> at{ram(b, kClock), ram(b, kNext), ram(b, kEvent), ram(b, kEvent + 1), ram(b, kBegins) & 1};
		m_still = at == m_at5 ? m_still + 1 : 0;
		m_at5 = at;
		return m_still >= m_quiet && (((at[0] ^ at[1]) & 0xf0) != 0 || m_last >= m_sure); // (or 16 clocks on)
	}
	// The same as it stands after the last clock.
	static int aim(Board &b, int pattern) { return empty(b, pattern) ? kNone : pattern; }
	void look(Board &b)
	{
		const auto step = [](int from, int to) { return (((to >> 4) - (from >> 4) - 1) & 15) + 1; };
		uint16_t at = uint16_t(ram(b, kEvent) | ram(b, kEvent + 1) << 8);
		m_way.settled = ram(b, kBegins) & 1 || at < kEvents; // (an empty one: no events, and it doesn't say so)
		int clocks = step(ram(b, kClock), ram(b, kNext)), last = 0;
		m_way.next = at < kEvents ? kNone : -1;
		if (m_way.settled && m_way.next != kNone)
			for (int k = 0; k < kPatterns && m_way.next < 0; ++k)
				m_way.next = first(b, k) == at ? k : -1;
		for (int n = 0; n < 4096 && !m_way.settled; ++n) {
			const int e = b.read(at);
			if ((e & 15) == 3)
				break;
			last = clocks;
			at = uint16_t(at + ((e & 15) == 15 ? 1 : 3));
			clocks += step(e, b.read(at));
		}
		m_way.last = last;
		m_way.end = clocks;
		m_seen = m_clock - 1;
		m_known = true;
		if (m_way.settled)
			m_comes = m_way.next;
		else if (m_comes >= 0)
			m_plays = m_comes, m_comes = -1;
	}

	// Settled on the wrong one: the unit stopped once it has to be, its digits, started again, and the first clock at the end.
	void again(Board &b, Keys &now, double place)
	{
		const double left = double(m_at) - (place - m_behind);
		m_stop = m_stop && running(b);
		if (m_stop) {
			if (left > m_turn * m_per)
				follow(b, place);
			else
				tap(b, now, kRunStop, kFoot2);
			pick(b, now);
		} else if (!running(b)) {
			m_started = 0;
			if (home(b, now, false) && pick(b, now) && state(b) == kSegment)
				tap(b, now, kRunStop, kFoot2);
		} else if (left <= 0 && m_started >= m_first) {
			m_restart = m_known = false;
			m_plays = m_next;
			m_comes = -1;
			m_clock = m_at;
			m_seen = m_at - 1;
			clock();
		}
	}
	// The clock due by `place`.
	void follow(Board &b, double place)
	{
		if (place - m_behind >= double(m_clock) && m_last >= m_high + m_gap)
			clock();
		else if (m_seen < m_clock - 1 && m_last >= m_gap && running(b) && dealt(b)) {
			look(b);
			turnsBack(b);
		}
	}
	// Settled on another than the note's, after the last clock: it has to be started again at the end.
	void turnsBack(Board &b)
	{
		if (m_state == State::Run && m_seen == m_clock - 1 && m_way.settled && m_way.next != aim(b, m_next) && !m_stopping && !m_restart)
			m_restart = m_stop = true, m_at = m_seen + int64_t(m_way.end);
	}
	void clock()
	{
		m_up = m_high;
		m_last = m_still = 0;
		++m_clock;
	}
	void halt()
	{
		m_stop = true;
		m_known = false;
		m_clock = 0;
		m_seen = -1;
		m_behind = 0;
	}

	State m_state = State::Idle;
	int m_next = 0;             // the segment the last note asked for
	int m_plays = 0, m_comes = -1; // the one that sounds, and the one the unit has settled on after it
	bool m_external = true;     // EXTERNAL CLOCK, as it has to be
	bool m_stop = false;        // the unit has to stop first
	bool m_early = false;       // the new one's second digit can come before that
	bool m_silent = false;      // the segment is empty: not started
	Keys m_is{};                // the machine's keys
	bool m_applied = false, m_mine = false; // they are on it; they are its own
	int m_alone = 0;            // samples it has been at EXTERNAL CLOCK's own
	int m_started = kLong, m_since = 0, m_last = kLong; // samples since the unit was seen stopped, and since the first and the last clock
	std::array<int, kKeyCount> m_for = never(); // samples since the unit saw the player's press, under 0 before that
	int m_up = 0;               // samples left of the clock's pulse
	Way m_way;                  // where the unit was
	int64_t m_seen = -1;        // after this clock
	std::array<int, 5> m_at5{}; // the unit's own count and event, and the samples they have stood still
	int m_still = 0;
	bool m_known = false;
	int64_t m_clock = 0;        // the next clock to send
	bool m_restart = false;     // it is settled on the wrong segment
	int64_t m_at = 0;           // the clock that ends at
	bool m_stopping = false;    // its note is let go
	double m_length = 0;        // the clocks that was held
	double m_behind = 0;        // and those it plays late, let go before its first
	int m_wait = 0;             // samples the one before goes on for, as a note starts another
	double m_old = 0, m_per = 0; // and how far that is
	int m_late = 0, m_turn = 0, m_digits = 0, m_first = 0, m_high = 0, m_gap = 0, m_least = 0, m_even = 0, m_wake = 0, m_quiet = 0, m_sure = 0, m_long = 0;
};

} // namespace drumulator
