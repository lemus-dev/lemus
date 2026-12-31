#pragma once

#include "ry30/core/board.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ry30 {

// The RY30's patterns played by notes (SYNC: PATTERN): a hand on the panel and a sequencer on its MIDI IN. A note stops the unit,
// has it pick the pattern and sends Start; the first clock comes late() samples after it. For a note that comes while another is
// held the pattern is picked alone: the unit goes over at the end of the one it plays, with that one's last clock. For a note that
// comes after that clock but before the end it is stopped and started, and plays on in time; for one later than that it starts afresh.
//
// The hundred notes play the half the unit is on: its own patterns 000-099, or the presets 100-199. A pattern picked on the panel
// says which. What the unit does and where it is in the pattern are read from its RAM (docs/firmware.md, "Playing patterns from
// notes").
class PatternPlayer {
public:
	static constexpr int kPatterns = 100;
	using Keys = std::array<bool, size_t(kKeyCount + 1)>; // the panel's, and the footswitch

	void prepare(double rate)
	{
		m_late = late(rate);
		m_gap = samples(0.003, rate);
		m_least = samples(0.008, rate);
		m_even = samples(0.003, rate);
		m_quiet = samples(0.0007, rate);
		m_sure = samples(0.012, rate);
		m_lost = samples(0.030, rate);
		m_again = samples(0.060, rate);
	}
	// From a note to its pattern's first clock, in samples.
	static int late(double rate) { return samples(kLate, rate); }

	// A pattern's note, now. `held`: the one playing is held still. `place`: how far that is. `per`: clocks a sample. `tail`:
	// samples it goes on for. True: the unit starts afresh. False: it goes over at the end of the one playing.
	bool play(Board &b, int note, bool held, double place, double per, int tail)
	{
		if (!playing())
			m_half = selected(b) / kPatterns * kPatterns;
		const int pattern = m_half + note;
		if (m_state == State::Run && m_known && !m_stopping && (m_restart || running(b))) {
			const double end = double(m_end) - (place - m_behind); // clocks to the end of the one playing
			// (let go just as this one comes, and that starts where the other ends: straight on)
			const bool on = tail >= m_late - 2 * m_even && std::abs(end - m_late * per) < m_even * per;
			if ((held || on) && end >= (m_late - m_even) * per) {
				m_restart = m_restart && !(m_turned && pattern != m_next);
				m_next = pattern;
				if (!m_restart)
					after(b);
				return false;
			}
		}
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
	// Nothing plays: the unit stopped and at its patterns, on MIDI clock or on its own, then the keys the user's.
	void ready(bool sync)
	{
		m_sync = sync;
		m_state = State::Set;
		m_calm = 0;
		m_stopping = m_restart = false;
	}
	// The keys the user's with the next drive(), the unit left as it is.
	void reset()
	{
		m_state = State::Idle;
		m_stopping = m_restart = m_mine = m_applied = m_known = false;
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
		Keys now{};
		m_mine = m_state == State::Set || m_state == State::Pick;
		if (m_state == State::Set) {
			// (for a while: a unit just loaded may have had a Start still on its way)
			m_calm = stopped(b) && home(b, now) ? m_calm + 1 : 0;
			if (m_calm >= m_sure)
				m_state = State::Idle, m_mine = false;
		} else if (m_state == State::Pick) {
			if (call(b, now)) {
				m_state = State::Run;
				m_known = m_settled = false;
				m_clock = 0;
				m_seen = -1;
				m_behind = 0;
			}
		} else if (m_state == State::Run) {
			m_begun = m_begun || running(b);
			if (!m_begun && !m_restart && m_asked >= m_lost) // (the Start came to nothing: again. One too many does nothing)
				m_state = State::Pick;
			else if (m_restart)
				again(b, now, place);
			else if (m_clock > 0)
				follow(b, place);
			else if (place >= 0 && m_begun) {
				m_behind = m_stopping ? place : 0;
				m_since = 0;
				clock(b);
			}
			m_mine = m_restart && !m_turned;
		}
		if (!m_mine) {
			now = users;
			m_key = -1;
		}
		if (!m_applied || now != m_is) {
			for (int k = kFirstKey; k < kKeysEnd; ++k)
				b.setKey(k, now[size_t(k)]);
			b.setFootswitch(now[size_t(kKeyCount)]);
			m_is = now;
			m_applied = true;
		}
	}

	// The one a note plays, as far as the unit has got (-1: none).
	int pattern(Board &b) const { return m_state == State::Run && m_clock > 0 && running(b) ? selected(b) : -1; }
	static bool running(Board &b) { return ram(b, kRunningAddr) != 0; }
	static int selected(Board &b) { return ram(b, Board::kPatternAddr); }
	// The unit's own tempo.
	static double bpm(Board &b) { return std::clamp(word(b, kTempo), 40, 250); }

private:
	enum class State { Idle, Set, Pick, Run };
	static constexpr double kLate = 0.0320; // note to first clock
	static constexpr int kFirstKey = 2 * 8, kKeysEnd = 7 * 8; // the matrix's rows of keys: before them the pads, after them PARAMETER
	// The CPU's RAM: 41, 45, 49, 4D and 51 the rows of keys, 1 down; 90 and 93 not 0 with a page number asked for or a voice's
	// page over the panel's, 0A55 and 0A56 with more; 0A75 what it is at (0 the pattern pages, 3 one playing or just stopped),
	// 0A76 a job of UTILITY's, 0A77 the page; 09B1 where it is in the pattern and 09B9 how long that is, in clocks; 1481 the tempo.
	static constexpr int kRows = 0x41, kPageAsked = 0x90, kOver = 0x93, kPlace = 0x9b1, kLength = 0x9b9, kTempo = 0x1481, kMacros = 0xa55, kMode = 0xa75, kJob = 0xa76, kAt = 0xa77;
	static constexpr int kSelects = 0, kPlays = 3, kRecords = 4, kStepRecords = 6, kSongEdit = 10, kLong = 1 << 20;
	static int ram(Board &b, int a) { return a < 0x140 ? b.cpu().peek(uint16_t(a)) : b.ram()[size_t(a)]; }
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	static int next(Board &b) { return ram(b, Board::kNextAddr); }

	// What plays after the pattern it is at: none other than itself, or m_next.
	void after(Board &b)
	{
		const int n = selected(b) == m_next ? Board::kNoNext : m_next;
		if (next(b) != n)
			b.pickPattern(n);
	}
	static bool down(Board &b, int key) { return (ram(b, kRows + 4 * ((key >> 3) - 2)) >> (key & 7)) & 1; }
	// A press until the unit has seen it, then nothing for a while.
	void tap(Board &b, Keys &now, int key)
	{
		if (m_key >= 0 && !m_dealt) {
			m_dealt = down(b, m_key);
			now[size_t(m_key)] = !m_dealt;
			m_for = 0;
			return;
		}
		if ((m_key >= 0 && m_for < m_again) || down(b, key))
			return;
		now[size_t(key)] = true;
		m_key = key;
		m_dealt = false;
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
	// Stopped, out of whatever it is in to its patterns, on the clock it is to have.
	bool home(Board &b, Keys &now)
	{
		b.ram()[Board::kSyncClockAddr] = m_sync ? 1 : 0;
		const int mode = ram(b, kMode);
		if (((mode == kSelects && ram(b, kAt) == 1) || mode == kPlays) && ram(b, kPageAsked) == 0 && ram(b, kOver) == 0 && ram(b, kJob) == 0 && ram(b, kMacros) == 0 && ram(b, kMacros + 1) == 0)
			return true;
		// (a macro's menus take EXIT alone; one being recorded would take the keys, up to MACRO REC)
		tap(b, now, ram(b, kMacros) != 0 ? kExit : ram(b, kMacros + 1) != 0 ? kMacroRec : ram(b, kPageAsked) != 0 || ram(b, kOver) != 0 ? kExit : mode == kRecords || mode == kStepRecords || mode == kSongEdit ? kStop : ry30::kPattern);
		return false;
	}
	// Stopped, set to the pattern and started.
	bool call(Board &b, Keys &now)
	{
		if (!stopped(b) || !home(b, now))
			return false;
		const bool other = b.picking() && next(b) != m_next; // (still at one asked for just before: it may yet go to that)
		m_other = b.picking() && (m_other || other);
		if (selected(b) != m_next || m_other) {
			if (!b.picking() || other)
				b.pickPattern(m_next);
			return false;
		}
		ask(b, true);
		return true;
	}
	void ask(Board &b, bool start)
	{
		b.midiIn(start ? 0xfa : 0xfc);
		m_asks = start;
		m_asked = 0;
		m_begun = false;
	}

	static int word(Board &b, int a) { return ram(b, a) << 8 | ram(b, a + 1); }
	// Has the unit dealt with the last clock? It has moved on then, and stands still.
	bool dealt(Board &b)
	{
		const std::array<int, 2> at{word(b, kPlace), word(b, kLength)};
		m_still = at == m_at ? m_still + 1 : 0;
		m_at = at;
		return m_still >= m_quiet && (at[0] != m_from || m_last >= m_sure);
	}
	// The clock due by `place`.
	void follow(Board &b, double place)
	{
		const bool runs = running(b);
		if (runs && m_seen != m_clock - 1 && dealt(b)) {
			// at the start of the next one already, with the last clock of the one before: it has settled on that
			m_seen = m_clock - 1;
			m_settled = m_at[0] == 0;
			m_end = m_clock + (m_settled ? 0 : m_at[1] - m_at[0]);
			m_known = true;
		}
		if (runs && !m_stopping) {
			if (const int n = next(b); n != Board::kNoNext && n != m_next) { // (picked on the panel: the notes play that half from here on)
				m_next = n / kPatterns * kPatterns + m_next % kPatterns;
				m_half = n / kPatterns * kPatterns;
				after(b);
			}
			if (m_settled && m_known && m_seen == m_clock - 1 && selected(b) != m_next) {
				m_restart = true, m_turned = false;
				return;
			}
		}
		if (place - m_behind >= double(m_clock) && m_last >= m_gap && (!runs || m_seen == m_clock - 1))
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
		m_from = word(b, kPlace);
		b.midiIn(0xf8);
		m_last = m_still = 0;
		++m_clock;
	}

	State m_state = State::Idle;
	int m_next = 0;                // the pattern the last note asked for
	int m_half = 0;                // the first of the hundred the notes play
	bool m_sync = true;            // on MIDI clock, not its own
	Keys m_is{};                   // the unit's keys
	bool m_applied = false, m_mine = false; // they are on it; they are its own
	bool m_asks = false;           // the last Start (or Stop) sent, and the samples since
	int m_asked = kLong;
	bool m_begun = false;          // the unit has run since that Start
	bool m_other = false;          // it was still going to another pattern as it was asked for this one
	int m_calm = 0;                // samples it has been ready
	int m_key = -1;                // the last key pressed, whether the unit has seen it, and the samples since
	bool m_dealt = false;
	int m_for = kLong;
	int m_since = 0, m_last = kLong; // samples since the first and the last clock
	int64_t m_clock = 0;           // the next clock to send
	int64_t m_seen = -1;           // after this clock the unit was looked at:
	int64_t m_end = 0;             // the clock that ends the pattern
	bool m_known = false, m_settled = false; // (it was; it was at the start of the one after it)
	std::array<int, 2> m_at{};     // where the unit is, and the pattern's length
	int m_from = 0;                // where it was, as the last clock was sent
	int m_still = 0;               // samples it has stood there
	bool m_restart = false, m_turned = false; // it is settled on the wrong pattern; and has been started on the right one
	bool m_stopping = false;       // its note is let go
	double m_length = 0;           // the clocks that was held
	double m_behind = 0;           // and those it plays late, let go before its first
	int m_late = 0, m_gap = 0, m_least = 0, m_even = 0, m_quiet = 0, m_sure = 0, m_lost = 0, m_again = 0;
};

} // namespace ry30
