#pragma once

#include "hr16/core/board.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace hr16 {

// The HR-16's patterns played by notes (SYNC: PATTERN): a hand on the panel and a sequencer on its MIDI IN. A note stops the unit
// and sends Start, and puts its pattern in as the unit takes that; the first clock comes late() samples after the note. For a note
// that comes while another is held the pattern is set as the next one, as the digits set it, and the unit goes over at the end of
// the one it plays. For one that comes after that end, but before the unit has got there, it starts afresh.
//
// The pattern picked on the panel stays the one the unit is at: a pick moves the patterns between the old one and the new one in
// the unit's memory, up to 0.3 s in which it is deaf, and one that only plays needs none. So it is put back before a Stop, and when
// no note is left the unit is started and stopped once more without a clock, which has it load that pattern's drum set again
// (docs/firmware.md, "Playing patterns from notes").
class PatternPlayer {
public:
	static constexpr int kPatterns = 100;
	using Keys = std::array<bool, size_t(kKeyCount + 1)>; // the panel's, and the footswitch

	void prepare(double rate)
	{
		m_late = late(rate);
		m_gap = samples(0.0015, rate);
		m_least = samples(0.004, rate);
		m_even = samples(0.003, rate);
		m_quiet = samples(0.0004, rate);
		m_sure = samples(0.012, rate);
		m_lost = samples(0.040, rate);
		m_never = samples(0.200, rate);
		m_again = samples(0.060, rate);
	}
	// From a note to its pattern's first clock, in samples.
	static int late(double rate) { return samples(kLate, rate); }

	// A pattern's note, now. `held`: the one playing is held still. `place`: how far that is. `per`: clocks a sample. `tail`:
	// samples it goes on for. True: the unit starts afresh. False: it goes over at the end of the one playing.
	bool play(Board &b, int pattern, bool held, double place, double per, int tail)
	{
		m_next = pattern;
		if (m_state == State::Run && m_known && !m_stopping && running(b)) {
			const double end = double(m_end) - (place - m_behind); // clocks to the end of the one playing
			// (let go just as this one comes, and that starts where the other ends: straight on)
			const bool on = tail >= m_late - 2 * m_even && std::abs(end - m_late * per) < m_even * per;
			if ((held || on) && end >= (m_late - m_even) * per) {
				b.ram()[ram(kNext)] = uint8_t(m_next);
				return false;
			}
		}
		if (m_state == State::Idle)
			m_user = bit(b, kSongs) ? -1 : at(b, kPattern);
		m_state = State::Pick;
		m_stopping = false;
		return true;
	}
	// The note let go. None is silent: one let go before its first clock could be given is played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	// Nothing plays: the unit stopped and at its patterns, then the keys the user's. `saved`: it is as a session had it that was saved
	// with notes playing patterns, one of theirs put in maybe.
	void ready(bool saved = false)
	{
		if (m_state == State::Idle)
			m_user = -1;
		m_ours = m_ours || saved;
		m_state = State::Set;
		m_stale = true;
		m_calm = 0;
		m_stopping = false;
	}
	// The keys the user's with the next drive(), the unit left as it is.
	void reset()
	{
		m_state = State::Idle;
		m_stopping = m_mine = m_applied = m_known = m_ours = false;
		m_asks = Asks::Nothing;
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
			ready();
		for (int *t : {&m_asked, &m_since, &m_last, &m_for})
			*t = std::min(*t + 1, kLong);
		Keys now{};
		m_mine = m_state == State::Set || m_state == State::Pick;
		if (m_state == State::Set) {
			if (m_stale && start(b, now, m_user < 0 ? at(b, kPattern) : m_user))
				m_stale = m_ours = false;
			// (for a while: a unit just loaded may have had a Start still on its way)
			m_calm = !m_stale && stopped(b) && home(b, now) ? m_calm + 1 : 0;
			if (m_calm >= m_sure)
				m_state = State::Idle, m_mine = false;
		} else if (m_state == State::Pick) {
			if (start(b, now, m_next)) {
				m_state = State::Run;
				m_known = false;
				m_clock = 0;
				m_seen = -1;
				m_behind = 0;
			}
		} else if (m_state == State::Run) {
			if (m_clock > 0)
				follow(b, place);
			else if (place >= 0) {
				m_behind = m_stopping ? place : 0;
				m_since = 0;
				clock(b);
			}
		}
		if (!m_mine) {
			now = users;
			m_key = -1;
		}
		if (!m_applied || now != m_is) {
			for (int k = 0; k < kKeyCount; ++k)
				b.setKey(k, now[size_t(k)]);
			b.setFootswitch(now[size_t(kKeyCount)]);
			m_is = now;
			m_applied = true;
		}
	}

	// The one a note plays, as far as the unit has got (-1: none).
	int pattern(Board &b) const { return m_state == State::Run && m_clock > 0 && running(b) ? selected(b) : -1; }
	static bool running(Board &b) { return bit(b, kPlays) || (at(b, kLeds) & 1 << kLedPlay) == 0; }
	static int selected(Board &b) { return at(b, kPattern); }
	// The unit's own tempo.
	static double bpm(Board &b) { return std::clamp(double(at(b, kTempo)), 20.0, 255.0); }

private:
	enum class State { Idle, Set, Pick, Run };
	enum class Asks { Nothing, Start, Stop };
	static constexpr double kLate = 0.0150; // note to first clock
	// The SRAM: the pattern the unit is at, the one its memory is laid out for, the next one while it plays; the
	// one before its songs; one asked for by program change (FFh none); the page (0 a pattern's, 1 a song's, then the others); the tempo; the LEDs;
	// the clock source (0 MIDI & INTERNAL); bit 0 clear: a pattern's drum set comes with it. The same in every version.
	static constexpr int kPattern = 0x84ca, kLaidOut = 0x84cb, kNext = 0x84d3, kBefore = 0x84cc, kAsked = 0x82c6, kPage = 0x84e3, kTempo = 0x84d8, kLeds = 0x84e2, kSource = 0x82de, kKeepSet = 0x82e3;
	// The CPU's own RAM: bits (byte << 3 | bit) and the matrix's columns as last read, 1 down. PLAY pressed or a Start come; STOP or a Stop; load the
	// drum set with the pattern; it plays; it is at the songs; MIDI clock goes. How far it has read the MIDI that came, and the clock's
	// ticks it has yet to play.
	static constexpr int kStarts = 0x23 << 3, kStops = kStarts | 1, kLoadSet = 0x2c << 3, kPlays = 0x2d << 3 | 7, kSongs = 0x2e << 3 | 3, kMidiClock = 0x2e << 3 | 7, kColumns = 0x26, kRead = 0x18, kWritten = 0x19, kTicks = 0x7d;
	static constexpr int kLong = 1 << 20;
	static size_t ram(int a) { return size_t(a - 0x8000); }
	static int at(Board &b, int a) { return b.ram()[ram(a)]; }
	static bool bit(Board &b, int n) { return (b.cpu().iram(uint8_t(n >> 3)) >> (n & 7)) & 1; }
	static void setBit(Board &b, int n, bool on)
	{
		const uint8_t a = uint8_t(n >> 3), m = uint8_t(1 << (n & 7)), was = b.cpu().iram(a);
		b.cpu().setIram(a, on ? was | m : was & ~m);
	}
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }

	static bool down(Board &b, int key) { return (b.cpu().iram(uint8_t(kColumns + (key >> 3))) >> (key & 7)) & 1; }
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
	// It has read all that was sent.
	static bool heard(Board &b) { return b.midiInIdle() && b.cpu().iram(kRead) == b.cpu().iram(kWritten); }
	// Stopped, and back from it.
	bool stopped(Board &b)
	{
		if (!running(b)) {
			if (m_asks == Asks::Stop) // (PLAY may be pressed after it)
				m_asks = Asks::Nothing;
			return true;
		}
		if (m_asks != Asks::Stop || (m_put < 0 && m_asked >= m_lost && heard(b)))
			ask(b, Asks::Stop);
		else if (m_put < 0 && bit(b, kStops)) { // it has taken the Stop: it looks at which pattern in some 60 cycles
			m_put = at(b, kLaidOut);
			if (m_ours)
				b.ram()[ram(kPattern)] = uint8_t(m_put);
		}
		return false;
	}
	// At its patterns, not its songs, and on MIDI clock.
	bool home(Board &b, Keys &now)
	{
		if (at(b, kSource) != 0) {
			b.ram()[ram(kSource)] = 0;
			setBit(b, kMidiClock, true);
		}
		if (!bit(b, kSongs))
			return true;
		// (v2.00 as a program change has it leave them: PATT sends a message on MIDI OUT there, and it can stop with SOFTWARE ERROR 01, for
		// a byte going out just then has it write to the wrong place. The older ones send none, and take no program change at the songs)
		if (b.counters() != 0x56)
			tap(b, now, kPatt);
		else if (at(b, kPage) != 1)
			tap(b, now, kSong);
		else if (at(b, kAsked) == 0xff)
			b.ram()[ram(kAsked)] = uint8_t(at(b, kBefore) % kPatterns);
		return false;
	}
	// Stopped, then started on this pattern. True once it runs.
	bool start(Board &b, Keys &now, int pattern)
	{
		if (m_asks == Asks::Start && m_put < 0) {
			if (bit(b, kStarts) || bit(b, kPlays)) { // it has taken the Start: from here it is some 100 cycles to its look at which pattern
				m_put = bit(b, kSongs) ? kPatterns : pattern; // (it had been on its way to its songs: stopped again)
				m_asked = 0;
				if (m_put < kPatterns) {
					m_ours = true;
					b.ram()[ram(kPattern)] = uint8_t(pattern);
					setBit(b, kLoadSet, (at(b, kKeepSet) & 1) == 0);
				}
			} else if (m_asked >= m_lost && heard(b))
				m_asks = Asks::Nothing;
			return false;
		}
		if (m_asks == Asks::Start) {
			if (!bit(b, kPlays)) {
				if (m_asked >= m_never) // (none seen to: but it would wait for ever)
					m_asks = Asks::Nothing;
				return false;
			}
			m_asks = Asks::Nothing;
			if (m_put == pattern)
				return true;
		}
		if (stopped(b) && home(b, now))
			ask(b, Asks::Start);
		return false;
	}
	void ask(Board &b, Asks what)
	{
		b.midiIn(what == Asks::Start ? 0xfa : 0xfc);
		m_asks = what;
		m_asked = 0;
		m_put = -1;
	}

	// Where the unit is in the pattern and how long that is, in ticks of 1/96 beat; the first is 0.
	static std::array<int, 2> where(Board &b)
	{
		const int r = b.counters();
		const auto bcd = [&](int high, int low) { const int h = b.cpu().iram(uint8_t(high)), l = b.cpu().iram(uint8_t(low)); return (h >> 4) * 1000 + (h & 15) * 100 + (l >> 4) * 10 + (l & 15); };
		return {bcd(r + 1, r + 2) * 96 - b.cpu().iram(uint8_t(r)), (bcd(r + 3, r + 4) - 1) * 96};
	}
	// Has the unit dealt with the last clock? It has moved on then, and stands still.
	bool dealt(Board &b)
	{
		const auto now = where(b);
		m_still = now == m_at && heard(b) && b.cpu().iram(kTicks) == 0 ? m_still + 1 : 0;
		m_at = now;
		return m_still >= m_quiet && (now[0] != m_from || m_last >= m_sure);
	}
	// The clock due by `place`.
	void follow(Board &b, double place)
	{
		const bool runs = running(b);
		if (runs && m_seen != m_clock - 1 && dealt(b)) {
			m_seen = m_clock - 1;
			m_end = m_clock + (m_at[1] - m_at[0] - 1) / 4;
			m_known = true;
		}
		if (place - m_behind >= double(m_clock) && m_last >= m_gap && (!runs || m_seen == m_clock - 1))
			clock(b);
	}
	void clock(Board &b)
	{
		m_from = where(b)[0];
		b.midiIn(0xf8);
		m_last = m_still = 0;
		++m_clock;
	}

	State m_state = State::Idle;
	int m_next = 0;                // the pattern the last note asked for
	int m_user = -1;               // the one the unit was at before the notes (-1: the one it is at)
	Keys m_is{};                   // the unit's keys
	bool m_applied = false, m_mine = false; // they are on it; they are its own
	Asks m_asks = Asks::Nothing;   // the last Start or Stop sent, the samples since, and the pattern put in for it (-1: not yet)
	int m_asked = kLong, m_put = -1;
	bool m_ours = false;           // it runs with a pattern put in, not picked
	bool m_stale = false;          // it may have another pattern's drum set
	int m_calm = 0;                // samples it has been ready
	int m_key = -1;                // the last key pressed, whether the unit has seen it, and the samples since
	bool m_dealt = false;
	int m_for = kLong;
	int m_since = 0, m_last = kLong; // samples since the first and the last clock
	int64_t m_clock = 0;           // the next clock to send
	int64_t m_seen = -1;           // after this clock the unit was looked at:
	int64_t m_end = 0;             // the clock that ends the pattern
	bool m_known = false;          // (it was)
	std::array<int, 2> m_at{};     // where the unit is, and the pattern's length
	int m_from = 0;                // where it was, as the last clock was sent
	int m_still = 0;               // samples it has stood there
	bool m_stopping = false;       // its note is let go
	double m_length = 0;           // the clocks that was held
	double m_behind = 0;           // and those it plays late, let go before its first
	int m_late = 0, m_gap = 0, m_least = 0, m_even = 0, m_quiet = 0, m_sure = 0, m_lost = 0, m_again = 0, m_never = 0;
};

} // namespace hr16
