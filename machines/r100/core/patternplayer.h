#pragma once

#include "r100/core/board.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace r100 {

// The R-100's patterns 00-99 played by notes (SYNC: PATTERN): a hand on the panel and a sequencer on its MIDI IN. A note stops the
// unit, types the pattern's digits and sends Start; the first clock comes late() samples after it. For a note that comes while
// another is held the digits alone do: the unit goes over at the end of the one it plays, with that one's last clock. That clock
// waits for the digits. For a note that comes after it but before the end the unit is stopped and started, and plays on in time;
// for one later than that it starts afresh.
//
// Digits count only once it has stopped, so the pattern before loses what it had left to play in those 50 ms. What the unit has
// seen and where it is in the pattern are read from its RAM (docs/firmware.md, "Playing patterns from notes").
class PatternPlayer {
public:
	static constexpr int kPatterns = 100;
	using Keys = std::array<bool, size_t(kKeyCount)>; // the panel's, from COMMAND SELECT 1 on: the pads stay the user's

	void prepare(double rate)
	{
		m_late = late(rate);
		for (size_t k = 0; k < m_need.size(); ++k)
			m_need[k] = samples(kNeed[k], rate);
		m_gap = samples(0.003, rate);
		m_least = samples(0.008, rate);
		m_even = samples(0.003, rate);
		m_quiet = samples(0.0007, rate);
		m_sure = samples(0.012, rate);
		m_lost = samples(0.030, rate);
		m_byte = samples(0.002, rate);
		m_again = samples(0.060, rate);
		m_stops = samples(1, rate);
	}
	// From a note to its pattern's first clock, in samples.
	static int late(double rate) { return samples(kLate, rate); }

	// A pattern's note, now. `held`: the one playing is held still. `place`: how far that is. `per`: clocks a sample. `tail`:
	// samples it goes on for. True: the unit starts afresh. False: it goes over at the end of the one playing.
	bool play(Board &b, int pattern, bool held, double place, double per, int tail)
	{
		const bool runs = m_state == State::Run && m_known && !m_stopping && (m_restart || running(b));
		const double end = double(m_end) - (place - m_behind); // clocks to the end of the one playing
		if (runs) {
			// (let go just as this one comes, and that starts where the other ends: straight on)
			const bool on = tail >= m_late - 2 * m_even && std::abs(end - m_late * per) < m_even * per;
			if ((held || on) && end >= (m_late - m_even) * per) {
				m_restart = m_restart && !(m_turned && pattern != m_next);
				m_next = pattern;
				return false;
			}
		}
		// The one playing goes on for as long as the unit doesn't need for the new one.
		const int most = m_late - m_need[size_t(digits(selected(b), pattern))];
		if (runs && !m_restart) {
			m_old = place;
			m_per = per;
			m_wait = std::clamp(tail, 0, most);
		} else
			m_wait = m_state == State::Pick ? std::min(m_wait, most) : 0;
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
	// Nothing plays: the unit stopped and at CALL PTN, on MIDI clock or on its own, then the keys the user's.
	void ready(bool sync)
	{
		m_sync = sync;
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
		m_key = -1;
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
		if (m_state == State::Run && m_stopping && m_clock > 0 && m_since >= m_least && place - m_behind >= m_length)
			ready(m_sync);
		for (int *t : {&m_asked, &m_since, &m_last, &m_for})
			*t = std::min(*t + 1, kLong);
		const auto shows = panel(b);
		m_stands = shows == m_shows ? std::min(m_stands + 1, kLong) : 0;
		m_shows = shows;
		m_halted = running(b) ? 0 : std::min(m_halted + 1, kLong);
		if (m_wait > 0)
			--m_wait, follow(b, m_old += m_per);
		Keys now{};
		m_mine = m_state != State::Idle;
		if (m_state == State::Set) {
			// (for a while: a unit just loaded may have had a Start still on its way)
			m_calm = stopped(b, now) && home(b, now) && taken(b) ? m_calm + 1 : 0;
			if (m_calm >= m_sure)
				m_state = State::Idle, m_mine = false;
		} else if (m_state == State::Pick) {
			if (m_wait == 0 && call(b, now)) {
				m_state = State::Run;
				m_known = m_settled = false;
				m_clock = 0;
				m_seen = -1;
				m_behind = 0;
			}
		} else if (m_state == State::Run) {
			begun(b);
			if (m_restart)
				again(b, now, place);
			else if (m_clock > 0)
				follow(b, place);
			else if (place >= 0 && (m_begun || !running(b))) {
				m_behind = m_stopping ? place : 0;
				m_since = 0;
				clock(b);
			}
			m_mine = m_restart ? !m_turned : running(b) && !m_stopping && next(b) != m_next;
			if (m_mine && !m_restart && m_shows[0] == 0 && m_shows[1] == kPlay && closed(b, now))
				type(b, now, ram(b, kTyped) != 0 ? next(b) : 0);
		}
		if (!m_mine) {
			now = users;
			m_key = -1;
		}
		if (!m_applied || now != m_is) {
			for (int k = kFirst; k < kKeyCount; ++k)
				b.setKey(k, now[size_t(k)]);
			m_is = now;
			m_applied = true;
		}
	}

	// The one a note plays, as far as the unit has got (-1: none).
	int pattern(Board &b) const { return m_state == State::Run && m_clock > 0 && running(b) ? selected(b) : -1; }
	static bool running(Board &b) { return ram(b, kRuns) & 0x80; }
	// Its own tempo.
	static double bpm(Board &b) { return ram(b, kTempo); }

private:
	enum class State { Idle, Set, Pick, Run };
	// Note to first clock; and what the unit needs of it: to stop and start, with no digit to type, one or two.
	static constexpr double kLate = 0.0500;
	static constexpr std::array<double, 3> kNeed{0.0190, 0.0350, 0.0500};
	// The CPU's RAM: 54 bit 7 it runs; A4 bit 7 the panel is at MULTI, A6 bit 7 at TEMPO; B9 bit 7 a clock or a Start its timer
	// hasn't dealt with; BA the pattern it is set to, the one it plays; C3 bits 7 and 6 a Start and a Stop the panel hasn't dealt with,
	// 03DD bit 6, C1 bit 7 and B7 bit 6 a Stop on its way; CB and CC the page, 0224-0225 the one in use, 02A6 bit 7 whether that takes
	// a Start; 0231 the pattern after this one, 0232 not 0 once a digit was typed; 02AE-02B4 the rows of keys as last dealt with, 1
	// down (STOP's 030C, read by a timer); 031D the tempo. 0324-0325 a bar's length and 032F the bars; 0326-0327 where it is in the
	// bar and 0328 the bar. Lengths are in 48ths of a quarter note, their high bytes in whole notes.
	static constexpr int kRuns = 0x54, kMultiOn = 0xa4, kTempoOn = 0xa6, kStops3 = 0xb7, kClocked = 0xb9, kSelected = 0xba, kStops2 = 0xc1,
	                     kAsked = 0xc3, kPage = 0xcb, kTaken = 0x224, kNext = 0x231, kTyped = 0x232, kStarts = 0x2a6, kRows = 0x2ae,
	                     kStopRow = 0x30c, kTempo = 0x31d, kBar = 0x324, kPlace = 0x326, kBars = 0x32f, kStops = 0x3dd;
	static constexpr int kPlay = 0x20, kErasing = 0xf0, kEnd = 0x50, kStep = 2, kFirst = kCmd1Down, kLong = 1 << 20;
	static int ram(Board &b, int a) { return b.ram()[size_t(a)]; }
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	static int selected(Board &b) { return ram(b, kSelected); }
	static int next(Board &b) { return ram(b, kNext); }
	// What a key changes: the page, the two views over it, and the numbers.
	static std::array<int, 7> panel(Board &b) { return {ram(b, kPage), ram(b, kPage + 1), ram(b, kMultiOn) & 0x80, ram(b, kTempoOn) & 0x80, selected(b), next(b), ram(b, kTyped)}; }

	// Has the unit dealt with the key as down?
	static bool down(Board &b, int key) { return (ram(b, key == kStop ? kStopRow : kRows + (key >> 3)) >> (key & 7)) & 1; }
	// A press, once the unit has seen the key up, until it has seen it down. The next one once it shows what that did.
	void tap(Board &b, Keys &now, int key)
	{
		if (m_key >= 0 && !m_dealt) {
			m_dealt = down(b, m_key);
			now[size_t(m_key)] = !m_dealt;
			m_for = 0;
			return;
		}
		if ((m_key >= 0 && m_shows == m_was && m_for < m_again) || (m_key == kStop && key == kStop && m_for < m_stops) || m_stands < m_quiet || down(b, key))
			return;
		now[size_t(key)] = true;
		m_key = key;
		m_dealt = false;
		m_was = m_shows;
	}
	// Stopped, with no Start still on its way.
	bool stopped(Board &b, Keys &now)
	{
		if (running(b) && m_shows[0] == kStep) // (a step recording takes no Stop from MIDI, and STOP twice goes on with it)
			return tap(b, now, kStop), false;
		// (one Stop only: a recording takes it 0.3 s to put away, and a second one that comes then starts it again. But one that comes
		// just as its timer looks for one is lost)
		if (m_asks ? !running(b) && m_asked < m_lost : running(b) && (m_asked < m_byte || stopping(b)))
			return false;
		if (running(b))
			ask(b, false);
		return !running(b);
	}
	static bool stopping(Board &b) { return ((ram(b, kStops) & 0x40) | (ram(b, kStops2) & 0x80) | (ram(b, kStops3) & 0x40) | (ram(b, kAsked) & 0x40)) != 0; }
	// Out of MULTI and TEMPO, whose keys aren't the pattern's.
	bool closed(Board &b, Keys &now)
	{
		if (m_shows[2] == 0 && m_shows[3] == 0)
			return true;
		tap(b, now, m_shows[2] != 0 ? kGroup : r100::kTempo);
		return false;
	}
	// Stopped, out of whatever it is in to CALL PTN, on the clock it is to have.
	bool home(Board &b, Keys &now)
	{
		if (m_sync ? !b.midiSync() : !b.ownSync())
			b.setMidiSync(m_sync);
		const int page = m_shows[0], sub = m_shows[1];
		const bool plays = page == 0 && sub == kPlay; // (still stopping; or START and ERASE were pressed at once: it stays there)
		if ((ram(b, kAsked) & 0xc0) != 0 || (plays && m_halted < m_again) || (page != 0 && (page & 7) == 0 && sub == kEnd)) // (a song's end shows for 1.5 s)
			return false;
		if (!closed(b, now))
			return false;
		if (page == 0 && sub == 0)
			return true;
		tap(b, now, sub == kErasing ? kTiming : page < 8 && !plays ? kCmd1Down : kGroup);
		return false;
	}
	// The page is in use: no message in its place, which takes 1.5 s and no keys.
	bool taken(Board &b) const { return ram(b, kTaken) == m_shows[0] && ram(b, kTaken + 1) == m_shows[1]; }
	// How many digits make `to` of the number at `from`: each moves the last one up.
	static int digits(int from, int to) { return from == to ? 0 : from % 10 == to / 10 ? 1 : 2; }
	void type(Board &b, Keys &now, int from) { tap(b, now, kNum0 + (digits(from, m_next) == 1 ? m_next % 10 : m_next / 10)); }
	// Stopped, set to the pattern and started.
	bool call(Board &b, Keys &now)
	{
		if (!stopped(b, now) || !home(b, now))
			return false;
		if (selected(b) != m_next)
			return type(b, now, selected(b)), false;
		if ((ram(b, kStarts) & 0x80) == 0) // (a message shows: it takes no Start)
			return false;
		ask(b, true);
		return true;
	}
	void ask(Board &b, bool start)
	{
		b.midiIn(start ? 0xfa : 0xfc);
		m_asks = start;
		m_asked = m_ticked = 0;
		m_begun = false;
	}
	// Has the unit dealt with the Start? A clock that comes while it does counts twice.
	void begun(Board &b)
	{
		m_ticked = running(b) && (ram(b, kClocked) & 0x80) == 0 ? m_ticked + 1 : 0;
		m_begun = m_begun || m_ticked >= m_quiet;
	}

	// Where it is, in clocks, and how long the pattern: what the last clock has changed.
	static std::array<int, 2> here(Board &b)
	{
		const int bar = (ram(b, kBar + 1) * 192 + ram(b, kBar)) / 2;
		return {ram(b, kPlace + 2) * bar + (ram(b, kPlace + 1) * 192 + ram(b, kPlace)) / 2, ram(b, kBars) * bar};
	}
	// Has the unit dealt with the last clock? It has moved on then, and stands still.
	bool dealt(Board &b)
	{
		const auto at = here(b);
		m_still = at == m_at ? m_still + 1 : 0;
		m_at = at;
		return m_still >= m_quiet && (at[0] != m_from || m_last >= m_sure);
	}
	// The clock due by `place`.
	void follow(Board &b, double place)
	{
		const bool runs = running(b), seen = m_seen == m_clock - 1;
		if (runs && !seen && dealt(b)) {
			// at the start of the next one already, with the last clock of the one before: it has settled on that
			m_seen = m_clock - 1;
			m_settled = m_at[0] == 0;
			m_end = m_clock + (m_settled ? 0 : m_at[1] - m_at[0]);
			m_known = true;
		}
		if (m_state == State::Run && runs && m_settled && m_known && m_seen == m_clock - 1 && selected(b) != m_next && !m_stopping) {
			m_restart = true, m_turned = false;
			return;
		}
		// The clock it goes over with waits for the new one's digits; as a note starts another, it doesn't go over any more. (Off PLAY
		// it takes none: about one Start in 100,000 the panel misses.)
		const bool over = runs && m_shows[0] == 0 && m_shows[1] == kPlay && m_known && !m_settled && m_clock == m_end - 1 && !m_stopping && next(b) != (m_state == State::Run ? m_next : selected(b));
		if (place - m_behind >= double(m_clock) && m_last >= m_gap && (!runs || m_seen == m_clock - 1) && !over)
			clock(b);
	}
	// Settled on the wrong one: stopped, set to the right one and started, and its first clock at the end of the one before.
	void again(Board &b, Keys &now, double place)
	{
		if (!m_turned)
			m_turned = call(b, now);
		if (m_turned && m_begun && place - m_behind >= double(m_end)) {
			m_restart = m_known = m_settled = false;
			m_clock = m_end;
			m_seen = m_end - 1;
			clock(b);
		}
	}
	void clock(Board &b)
	{
		m_from = here(b)[0];
		b.midiIn(0xf8);
		m_last = m_still = 0;
		++m_clock;
	}

	State m_state = State::Idle;
	int m_next = 0;                // the pattern the last note asked for
	bool m_sync = true;            // on MIDI clock, not its own
	Keys m_is{};                   // the unit's keys
	bool m_applied = false, m_mine = false; // they are on it; they are its own
	bool m_asks = false;           // the last Start (or Stop) sent, and the samples since
	int m_asked = kLong;
	bool m_begun = false;          // the unit has dealt with that Start; and the samples since it did
	int m_ticked = 0;
	int m_calm = 0;                // samples it has been ready
	int m_key = -1;                // the last key pressed, whether the unit has seen it, and the samples since
	bool m_dealt = false;
	int m_for = kLong;
	std::array<int, 7> m_shows{}, m_was{}; // what the panel shows; and did as that was pressed
	int m_stands = 0;              // samples it has shown that
	int m_halted = 0;              // samples since it ran
	int m_since = 0, m_last = kLong; // samples since the first and the last clock
	int64_t m_clock = 0;           // the next clock to send
	int64_t m_seen = -1;           // after this clock the unit was looked at:
	int64_t m_end = 0;             // the clock that ends the pattern
	bool m_known = false, m_settled = false; // (it was; it was at the start of the one after it)
	std::array<int, 2> m_at{};     // where the unit is
	int m_from = 0;                // and was, as the last clock was sent
	int m_still = 0;               // samples it has stood there
	bool m_restart = false, m_turned = false; // it is settled on the wrong pattern; and has been started on the right one
	bool m_stopping = false;       // its note is let go
	double m_length = 0;           // the clocks that was held
	double m_behind = 0;           // and those it plays late, let go before its first
	int m_wait = 0;                // samples the one before goes on for, as a note starts another
	double m_old = 0, m_per = 0;   // and how far that is
	std::array<int, 3> m_need{};
	int m_late = 0, m_gap = 0, m_least = 0, m_even = 0, m_quiet = 0, m_sure = 0, m_lost = 0, m_byte = 0, m_again = 0, m_stops = 0;
};

} // namespace r100
