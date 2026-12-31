#pragma once

#include "sp12/core/board.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace sp12 {

// The SP-12's segments 1-99 played by notes (SYNC: PATTERN): a hand on the panel and a sequencer on its MIDI IN. A note types the
// segment's two digits, sends Stop and Start, and the first clock late() samples after it. One still playing goes on till then,
// on its clocks, and stands still when it gets no more. For a note that comes while another is held the digits alone do: the
// unit goes over at the end of the one it plays. It settles that a clock before the end. For digits after that it gets Stop and
// Start just before the end, so it sounds the same; for those too late even for that it starts afresh at once.
//
// The unit looks at each of its eight rows of keys every 9.8 ms. What it has seen and where it is in the segment are read from
// the CPU's own RAM (docs/research.md, "Playing segments from notes").
class PatternPlayer {
public:
	static constexpr int kPatterns = 99;             // segments 1-99
	static constexpr int kKeys = 40;                 // the matrix, by row * 5 + column
	using Keys = std::array<bool, size_t(kKeys + 3)>; // and the three footswitches

	void prepare(double rate)
	{
		m_late = late(rate);
		m_turn = samples(kTurn, rate);
		m_digit = samples(kDigit, rate);
		m_gap = samples(0.003, rate);
		m_least = samples(0.008, rate);
		m_even = samples(0.003, rate);
		m_wake = samples(0.005, rate);
		m_quiet = samples(0.0007, rate);
		m_sure = samples(0.012, rate);
		m_lost = samples(0.030, rate);
	}
	// From a note to its segment's first clock, in samples.
	static int late(double rate) { return samples(kLate, rate); }

	// A segment's note, now. `held`: the one playing is held still. `place`: how far that is. `per`: clocks a sample. `tail`:
	// samples it goes on for. True: the unit starts afresh. False: it goes over at the end of the one playing.
	bool play(Board &b, int pattern, bool held, double place, double per, int tail)
	{
		const bool runs = m_state == State::Run && m_known && !m_stopping && running(b);
		const double end = double(m_end) - (place - m_behind); // clocks to the end of the one playing
		m_per = per;
		if (runs) {
			// (let go just as this one comes, and that starts where the other ends: straight on)
			const bool on = tail >= m_late - 2 * m_even && std::abs(end - m_late * per) < m_even * per;
			if ((held || on) && end >= (m_late - m_even) * per) {
				m_next = pattern + 1;
				turnsBack(b);
				return false;
			}
		}
		// The one playing goes on until the new one's Stop and Start. Its second digit waits if the unit would go over to it before
		// that: until it has settled on something else, or stands still.
		if (runs && !m_restart) {
			m_old = place;
			m_then = m_next;
			m_wait = std::clamp(tail, 0, m_late - m_turn);
			m_early = m_settled || end - 1 > m_wait * per + 1;
			if (!m_early && end - 1 > (m_late - m_turn - m_digit) * per)
				m_wait = std::min(m_wait, m_late - m_turn - m_digit);
		} else
			m_wait = m_state == State::Pick ? std::min(m_wait, m_late - m_turn) : 0;
		m_state = State::Pick;
		m_next = pattern + 1;
		m_restart = m_stopping = false;
		return true;
	}
	// The note let go. None is silent: one let go before its first clock could be given is played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	// Nothing plays: the unit stopped and in segment mode, in its MIDI sync or on its own clock, then the keys the user's.
	void ready(bool sync)
	{
		m_sync = sync ? 1 : 0;
		m_state = State::Set;
		m_calm = 0;
		m_stopping = m_restart = false;
		m_wait = 0;
	}
	// The keys the user's with the next drive(), the unit left as it is.
	void reset()
	{
		m_state = State::Idle;
		m_stopping = m_restart = m_mine = m_applied = m_known = false;
		m_wait = 0;
		m_asked = kLong;
		m_for.fill(kLong);
	}
	// The keys were set by another hand: all of them again with the next drive().
	void touched() { m_applied = false; }
	bool playing() const { return m_state == State::Pick || m_state == State::Run; }
	bool hands() const { return m_mine; } // the keys are its own, not the user's
	bool run() const { return m_state == State::Run; }
	bool idle() const { return m_state == State::Idle; }

	// Once a sample. `users`: the keys as the user has them. `place`: clocks since the note's first, under 0 before that is
	// due.
	void drive(Board &b, const Keys &users, double place)
	{
		if (m_state == State::Run && m_stopping && (m_clock > 0 || m_silent) && (m_silent || m_since >= m_least) && place - m_behind >= m_length)
			ready(m_sync == 1);
		for (int *t : {&m_asked, &m_since, &m_last})
			*t = std::min(*t + 1, kLong);
		for (int k = 0; k < kKeys; ++k)
			if (int &t = m_for[size_t(k)]; t >= 0)
				t = std::min(t + 1, kLong);
			else if (down(b, k))
				t = 0;
		if (m_wait > 0) {
			--m_wait;
			follow(b, m_old += m_per);
			m_early = m_early || m_settled;
		}
		Keys now{};
		m_mine = m_state != State::Idle && !(m_state == State::Run && m_silent);
		if (m_state == State::Set) {
			// (for a while: a unit just loaded may have had a Start still on its way)
			m_calm = stopped(b) && home(b, now, true) ? m_calm + 1 : 0;
			if (m_calm >= m_sure)
				m_state = State::Idle, m_mine = false;
		} else if (m_state == State::Pick) {
			const bool on = running(b) && mode(b) == kRunning && midiSync(b); // (else the user's doing: stopped first)
			if ((on || (stopped(b) && home(b, now, false))) && (m_wait == 0 || m_early || typed(b) == kNoDigit) && pick(b, now) && m_wait == 0)
				begin(b);
		}
		if (m_state == State::Run && !m_silent) {
			if (m_restart)
				again(b, place);
			else if (m_clock > 0)
				follow(b, place);
			else if (place >= 0) {
				m_behind = m_stopping ? place : 0;
				m_since = 0;
				clock(b);
			}
			const bool up = running(b) || m_asked < m_lost;
			m_mine = up && (m_restart || selected(b) != m_next || typed(b) != kNoDigit); // (not up: stopped by the user, or at an empty segment)
			if (m_mine)
				pick(b, now);
		}
		if (!m_mine)
			now = users;
		std::copy(users.begin() + kKeys, users.end(), now.begin() + kKeys); // (the footswitches stay the user's)
		if (!m_applied || now != m_is) {
			for (int k = 0; k < kKeys; ++k) {
				b.setKey(k, now[size_t(k)]);
				if (m_mine && now[size_t(k)] && !m_is[size_t(k)])
					m_for[size_t(k)] = -1, m_typed = typed(b);
				else if (!now[size_t(k)] && m_for[size_t(k)] < 0) // (up again unseen, as another note came: maybe just seen)
					m_for[size_t(k)] = 0;
			}
			for (int f = 0; f < 3; ++f)
				b.setFootswitch(f, now[size_t(kKeys + f)]);
			m_is = now;
			m_applied = true;
		}
	}

	// The segment the unit is set to: the one it plays, until it has settled on another.
	static int selected(Board &b) { return ram(b, kSelected); }
	// The one a note plays (0-98: segments 1-99), as far as the unit has got.
	int segment(Board &b) const { return m_state == State::Run && m_clock > 0 && !m_silent && running(b) ? m_plays - 1 : -1; }
	static bool running(Board &b) { return ram(b, kFlags) & 0x40; }
	static bool midiSync(Board &b) { return ram(b, kSyncMode) == 1; }
	// Nothing recorded in it: the unit doesn't start on it, and beeps.
	static bool empty(Board &b, int segment) { return first(b, segment) < 0x100; }
	// Its own tempo.
	static double bpm(Board &b) { return ram(b, kTempo) + ram(b, kTempo + 1) / 10.0; }

private:
	enum class State { Idle, Set, Pick, Run };
	// Note to first clock; Stop and Start to the first clock; the second digit.
	static constexpr double kLate = 0.0520, kTurn = 0.0070, kDigit = 0.0120;
	// The CPU's RAM: 630A-6311 the rows of keys as last read, 631A-6321 as last dealt with, column 0 the highest bit, 0 down; 6324
	// bit 6 it runs; 6325 bit 0 it takes digits; 6328 the clock it is at and 6329 that of the next event, times four; 6419 what the
	// panel is at; 643E the next event; 6451 the segment it is set to; 6467 its tempo and 6468 that's tenths; 649E the first digit
	// (FF none); 64AA the sync mode (1 MIDI). 6F04 on, two bytes a segment: where it is (0 empty). A segment: four bytes, then its
	// events: a clock times four, 1 the segment's end, 2 with sounds: a byte each and one more after it with 40, 80 the last.
	static constexpr int kRaw = 0x630a, kDealt = 0x631a, kFlags = 0x6324, kTakes = 0x6325, kPlace = 0x6328, kMode = 0x6419, kEvent = 0x643e, kSelected = 0x6451,
	                     kTempo = 0x6467, kTyped = 0x649e, kSyncMode = 0x64aa, kSegments = 0x6f04;
	static constexpr int kNoDigit = 0xff, kRecord = 14, kSync = 20, kSongSegment = 23, kSegmentMode = 0x10, kRunning = 0x20, kSyncMenu = 0xa0, kTape = 0xbf, kLong = 1 << 20;
	static constexpr std::array<int, size_t(kKeys)> never()
	{
		std::array<int, size_t(kKeys)> a{};
		for (int &t : a)
			t = kLong;
		return a;
	}
	static int ram(Board &b, int a) { return b.ram()[size_t(a - 0x6000)]; }
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	static int mode(Board &b) { return ram(b, kMode); }
	static int typed(Board &b) { return ram(b, kTyped); }
	static int first(Board &b, int segment) { return ram(b, kSegments + 2 * segment) | ram(b, kSegments + 2 * segment + 1) << 8; }
	static int digit(int d) { return d < 5 ? 35 + d : 25 + d; } // its key

	// Has the unit dealt with the key as down?
	static bool down(Board &b, int key) { return (ram(b, kDealt + key / 5) & 0x80 >> key % 5) == 0; }
	// A press, until the unit has seen it, once it has seen it up. It then gets the time to do what it does.
	void tap(Board &b, Keys &now, int key)
	{
		if (!down(b, key) && (m_for[size_t(key)] < 0 || m_for[size_t(key)] >= m_wake))
			now[size_t(key)] = true;
	}
	// Stopped, with no Start still on its way.
	bool stopped(Board &b)
	{
		if (m_asked < m_lost && m_asks != running(b))
			return false;
		if (running(b))
			ask(b, false);
		return !running(b);
	}
	// Stopped, out of whatever it is in to segment mode, on the clock it is to have. `all`: out of a segment's first digit too.
	bool home(Board &b, Keys &now, bool all)
	{
		const int m = mode(b);
		if (m == 0 || m == kRunning) // (starting up; stopping)
			return false;
		if (m == kTape) // (it waits for the tape for ever, or until NO)
			return tap(b, now, digit(7)), false;
		if (ram(b, kSyncMode) != m_sync && (m == kSyncMenu || m >> 4 != kSyncMenu >> 4))
			tap(b, now, m != kSyncMenu ? kSync : digit(m_sync == 1 ? 2 : 1));
		else if (m == kSegmentMode && (!all || typed(b) == kNoDigit))
			return true;
		else
			tap(b, now, kSongSegment);
		return false;
	}
	// The segment's two digits, each once the unit has done what the last key does: the second as soon as it shows the first. True
	// when it is set to the segment.
	bool pick(Board &b, Keys &now)
	{
		const int d = typed(b), key = digit(d == kNoDigit ? m_next / 10 : m_next % 10);
		const bool still = std::all_of(m_for.begin(), m_for.end(), [&](int t) { return t >= m_wake; });
		if (d == kNoDigit && selected(b) == m_next)
			return still;
		if ((mode(b) == kSegmentMode || mode(b) == kRunning) && (ram(b, kTakes) & 1) != 0 && (still || m_for[size_t(key)] < 0 || (d != kNoDigit && d != m_typed)))
			tap(b, now, key);
		return false;
	}
	// Stop and Start in one go, but not with RECORD down: it would record.
	void turn(Board &b)
	{
		if (running(b))
			ask(b, false);
		ask(b, true);
	}
	static bool clear(Board &b) { return (ram(b, kRaw + kRecord / 5) & 0x80 >> kRecord % 5) != 0; }
	void begin(Board &b)
	{
		m_silent = empty(b, m_next);
		if (m_silent ? !stopped(b) : !clear(b))
			return;
		m_state = State::Run;
		m_plays = m_next;
		m_comes = -1;
		m_known = m_settled = false;
		m_clock = 0;
		m_seen = -1;
		m_behind = 0;
		if (!m_silent)
			turn(b);
	}
	void ask(Board &b, bool start)
	{
		b.midiIn(start ? 0xfa : 0xfc);
		m_asks = start;
		m_asked = 0;
	}

	// Has the unit dealt with the last clock? It has moved on then, started the sounds of an event due there, and stands still.
	bool dealt(Board &b)
	{
		const auto at = here(b);
		m_still = at == m_at ? m_still + 1 : 0;
		m_at = at;
		const bool busy = at[0] == m_from[0] || (at[0] == m_from[1] && at[2] == m_from[2]);
		return m_still >= m_quiet && (!busy || m_last >= m_sure);
	}
	// The clock it is at, that of the next event, and where that is.
	static std::array<int, 3> here(Board &b) { return {ram(b, kPlace), ram(b, kPlace + 1), ram(b, kEvent) | ram(b, kEvent + 1) << 8}; }
	// Where it is after the last clock: which clock ends the segment, and whether it has settled on the one after it.
	void look(Board &b)
	{
		const auto step = [](int from, int to) { return (((to >> 2) - (from >> 2) - 1) & 63) + 1; };
		auto [place, event, at] = here(b);
		int clocks = step(place, event), next = -1;
		for (int k = 0; k <= kPatterns && next < 0 && place == 0xfc && event == 0; ++k)
			next = at < 0x6000 ? 0 : !empty(b, k) && first(b, k) + 4 == at ? k : -1; // (an empty one: an end in the program)
		m_settled = next >= 0;
		for (int n = 0; n < 8192 && !m_settled && at >= 0x6000 && at < 0xffff; ++n) {
			const int e = ram(b, at++);
			if (e & 1)
				break;
			for (int s = e & 2 ? 0 : 0x80; !(s & 0x80) && at < 0xfffe; at += s & 0x40 ? 1 : 0)
				s = ram(b, at++);
			clocks += step(e, ram(b, std::min(at, 0xffff)));
		}
		m_seen = m_clock - 1;
		m_end = m_seen + clocks;
		m_known = true;
		if (m_settled)
			m_comes = at < 0x6000 ? 0 : next;
		else if (m_comes >= 0)
			m_plays = m_comes, m_comes = -1;
	}

	// Settled on the wrong one: its digits, Stop and Start just before the end, and the first clock there.
	void again(Board &b, double place)
	{
		const double left = double(m_end) - (place - m_behind);
		if (left > m_turn * m_per)
			follow(b, place);
		else if (!m_turned) {
			if (empty(b, m_next)) // (nothing to start)
				m_silent = stopped(b), m_restart = !m_silent;
			else if (clear(b) && selected(b) == m_next && typed(b) == kNoDigit)
				turn(b), m_turned = true;
		} else if (left <= 0) {
			m_restart = m_known = m_settled = false;
			m_plays = m_next;
			m_comes = -1;
			m_clock = m_end;
			m_seen = m_end - 1;
			clock(b);
		}
	}
	// The clock due by `place`.
	void follow(Board &b, double place)
	{
		// (as a note starts another segment, the one playing doesn't go over to what the new digits have made of the one after it)
		const bool over = m_state == State::Pick && m_known && m_clock >= m_end && !(m_settled && m_comes == (empty(b, m_then) ? 0 : m_then));
		if (place - m_behind >= double(m_clock) && m_last >= m_gap && !over)
			clock(b);
		else if (m_seen < m_clock - 1 && running(b) && dealt(b)) {
			look(b);
			turnsBack(b);
		}
	}
	// Settled on another than the note's, after the last clock: it has to be started again at the end.
	void turnsBack(Board &b)
	{
		if (m_state == State::Run && m_known && m_seen == m_clock - 1 && m_settled && m_comes != (empty(b, m_next) ? 0 : m_next) && !m_stopping && !m_restart)
			m_restart = true, m_turned = false;
	}
	void clock(Board &b)
	{
		m_from = here(b);
		b.midiIn(0xf8);
		m_last = m_still = 0;
		++m_clock;
	}

	State m_state = State::Idle;
	int m_next = 1;                // the segment the last note asked for
	int m_plays = 1, m_comes = -1; // the one that sounds, and the one the unit has settled on after it (0 none)
	int m_sync = 1;                // the sync mode it has to be in
	bool m_early = false;          // the new one's second digit can come before the one playing stops
	bool m_silent = false;         // the segment is empty: not started
	Keys m_is{};                   // the unit's keys
	bool m_applied = false, m_mine = false; // they are on it; they are its own
	bool m_asks = false;           // the last Start (or Stop) sent, and the samples since
	int m_asked = kLong;
	int m_calm = 0;                // samples it has been ready
	int m_typed = kNoDigit;        // the first digit, as the last key was pressed
	int m_since = 0, m_last = kLong; // samples since the first and the last clock
	std::array<int, size_t(kKeys)> m_for = never(); // samples since the unit saw the player's press, under 0 before that
	int64_t m_clock = 0;           // the next clock to send
	int64_t m_seen = -1;           // after this clock the unit was looked at:
	int64_t m_end = 0;             // the clock that ends the segment
	bool m_known = false, m_settled = false; // (it was; it had settled on the one after it)
	std::array<int, 3> m_at{}, m_from{}; // where the unit is; and was, as the last clock was sent
	int m_still = 0;               // samples it has stood there
	bool m_restart = false, m_turned = false; // it is settled on the wrong segment; and has been started on the right one
	bool m_stopping = false;       // its note is let go
	double m_length = 0;           // the clocks that was held
	double m_behind = 0;           // and those it plays late, let go before its first
	int m_wait = 0;                // samples the one before goes on for, as a note starts another
	double m_old = 0, m_per = 0;   // and how far that is
	int m_then = 1;                // the segment after it
	int m_late = 0, m_turn = 0, m_digit = 0, m_gap = 0, m_least = 0, m_even = 0, m_wake = 0, m_quiet = 0, m_sure = 0, m_lost = 0;
};

} // namespace sp12
