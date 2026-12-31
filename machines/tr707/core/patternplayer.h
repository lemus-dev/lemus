#pragma once

#include "board.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tr707 {

// Stored patterns played by notes (SYNC: PATTERN): the hand on the panel, and the Start, Stop and clock of the MIDI sequencer
// that drives the 707. A note stops it, presses PATTERN if it isn't in pattern play, the GROUP if it is on another one and the
// pad, each until the 707 has taken it, starts it and gives the first clock late() samples after the note. One that comes while
// another pattern is held only presses the keys: the 707 plays that one to its end (tied patterns to the last one's) and goes
// over by itself. Where that would come too late it starts afresh on the new one.
//
// The times are what the firmware needs (docs/firmware.md, "Playing patterns from notes"). What it has taken and where it is
// in the pattern are read from the CPU's own RAM (the same document).
class PatternPlayer {
public:
	static constexpr int kPatterns = 64; // GROUP A's 1-16, then B's, C's and D's
	using Keys = std::array<bool, kKeyCount>;

	void prepare(double rate)
	{
		m_late = late(rate);
		m_pick = samples(kPick, rate);
		m_first = samples(kFirst, rate);
		m_gap = samples(0.002, rate);
		m_least = samples(0.008, rate);
		m_busy = samples(0.006, rate);
		m_pad = samples(kPad, rate);
		m_even = samples(0.003, rate);
	}
	// From a note to its pattern's first clock, in samples.
	static int late(double rate) { return samples(kPick, rate) + samples(kFirst, rate); }

	// A pattern's note, now. `held`: the one playing is held still. `place`: how far that is. `per`: clocks a sample. `tail`:
	// samples it goes on for. True: the 707 starts afresh. False: it goes over at the end of the one playing.
	bool play(Board &b, int pattern, bool held, double place, double per, int tail)
	{
		const bool runs = m_state == State::Run && m_clock > 0 && !m_stopping, up = clear(b);
		if (runs) {
			const double rest = m_left >= 0 || counts(b) ? std::max(0, m_left) : left(b), end = double(m_clock) + rest - m_extra + m_behind - place;
			const int keys = (b.cpu().peek(kNextGroup) == pattern / 16 && up ? m_pad : m_late) + (up ? 0 : m_pad); // (one it still counts as down has to clear first)
			// (let go just as this one comes, and that starts where the other ends: straight on)
			const bool on = tail >= m_late - 2 * m_even && std::abs(end - m_late * per) < m_even * per;
			if (held ? taken(b, pattern) || rest >= 2 + keys * per : on && (up || taken(b, pattern))) {
				m_next = pattern;
				return false;
			}
		}
		// the one playing goes on until the keys have to be pressed
		const bool same = b.cpu().peek(kGroup) == pattern / 16 && b.cpu().peek(kNextGroup) == pattern / 16;
		const int most = m_late - m_first - (same && up ? m_pad : m_pick);
		if (runs)
			m_old = place;
		m_per = per;
		m_wait = runs ? std::clamp(tail, 0, most) : std::min(m_wait, most);
		if (m_wait == 0)
			halt();
		m_state = State::Pick;
		m_next = pattern;
		m_key = -1;
		m_stopping = false;
		return true;
	}
	// The note let go. None is silent: one let go before its first clock could be given is played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	// Nothing plays: the 707 stopped and in pattern play, then the keys the user's.
	void ready()
	{
		halt();
		m_state = State::Set;
		m_stopping = false;
	}
	// The keys the user's with the next drive(), the 707 left as it is.
	void reset()
	{
		m_state = State::Idle;
		m_stopping = m_halt = m_applied = m_mine = false;
		m_key = -1;
		m_wait = 0;
		m_started = 0; // (one may be on its way in: a session saved right then)
		m_stopped = kLong;
	}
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
		for (int *t : {&m_started, &m_stopped, &m_since, &m_last})
			*t = std::min(*t + 1, kLong);
		if (m_wait > 0) {
			follow(b, m_old += m_per);
			if (--m_wait == 0)
				halt();
		}
		const bool running = b.cpu().peek(kFlags) & 1;
		if (m_halt && m_started >= m_busy) { // (a Stop right after a Start is lost)
			if (!running)
				m_halt = false;
			else if (m_stopped >= m_busy)
				b.midiNow(0xfc), m_stopped = 0;
		}
		m_mine = m_state != State::Idle;
		if (m_halt || m_wait > 0)
			m_key = -1;
		else if (m_state == State::Set) {
			if (b.cpu().peek(kMode) == kPatternPlay)
				m_state = State::Idle, m_key = -1, m_mine = false;
			else
				press(b, kPattern);
		} else if (m_state == State::Pick) {
			if (!taken(b, m_next))
				pick(b);
			else {
				m_key = -1;
				if (m_stopped >= m_busy) { // (a Start right after a Stop is only half taken)
					b.midiNow(0xfa);
					m_started = 0;
					m_state = State::Run;
				}
			}
		} else if (m_state == State::Run) {
			if (!running && m_started >= m_busy && m_clock == 0) // the Start was lost
				b.midiNow(0xfa), m_started = 0;
			if (m_clock > 0)
				follow(b, place);
			else if (place >= 0 && m_started >= m_first) {
				m_behind = m_stopping ? place : 0;
				m_since = 0;
				// (stopped in a step SHUFFLE made longer, it does that to the next one it starts with: those clocks at once)
				m_extra = shuffle(b, b.cpu().peek(kGroup), b.cpu().peek(kNumber)) ? 0 : b.cpu().peek(kLonger);
				clock(b);
				m_clock = 1;
			}
			if (taken(b, m_next))
				m_key = -1, m_mine = false;
			else
				pick(b);
		}
		Keys now{};
		if (!m_mine)
			now = users;
		else if (m_key >= 0)
			now[size_t(m_key)] = true;
		if (!m_applied || now != m_is) {
			for (int k = 0; k < kKeyCount; ++k)
				b.setKey(k, now[size_t(k)]);
			m_is = now;
			m_applied = true;
		}
	}

	// The pattern the 707 plays, 0-63.
	static int pattern(Board &b) { return (b.cpu().peek(kGroup) & 3) * 16 + (b.cpu().peek(kNumber) & 15); }
	// Clocks until it goes over to the one picked: the end of the one it plays, or of the last one tied to it. The clocks it
	// may not have counted yet aside.
	static int left(Board &b)
	{
		const auto at = [&](int a) { return int(b.cpu().peek(uint16_t(a))); };
		const int group = at(kGroup), range = at(kRange), last = range ? range & 15 : at(kNumber);
		if (at(kEnds) & 8)
			return 0; // it has had the last one
		int clocks = -at(kClock) + at(kLonger);
		for (int n = at(kNumber), step = at(kStep), now = step; n <= last; ++n, step = 0, now = -1)
			for (; step <= (header(b, group, n) & 15); ++step) // (SHUFFLE makes every other step longer, the next one shorter)
				clocks += kScale[header(b, group, n) >> 4 & 3] + (step == now ? 0 : step & 1 ? -shuffle(b, group, n) : shuffle(b, group, n));
		return clocks;
	}
	static uint8_t header(Board &b, int group, int number) { return b.cpu().peek(uint16_t(kHeaders + (b.cpu().peek(kCartridge) ? 0x1000 : 0) + group * 16 + number)); }

private:
	enum class State { Idle, Set, Pick, Run };
	// The Stop, the GROUP and the pad taken; Start to the first clock; the pad alone.
	static constexpr double kPick = 0.095, kFirst = 0.005, kPad = 0.05;
	// The CPU's RAM: 50-53 the keys down, a bit each, 54-57 those newly down; 5D the step, 5E the clocks had of it; 60, 61, 75
	// the group, the number and the tied patterns' first and last (0: none tied) it plays, 82-84 the next; 6D the mode;
	// 7F bit 0 it runs; 8E the clocks SHUFFLE makes this step longer; 8F bit 3 the next clock goes over; A9 the cartridge's
	// patterns; BB bit 3 it counts a clock. 2E40 on, a byte a pattern: the last step, the scale, bit 6 tied to the next. 2E80 on,
	// the same: bit 7 SHUFFLE, bits 4 and 5 how much.
	static constexpr uint16_t kDown = 0x50, kClock = 0x5e, kStep = 0x5d, kGroup = 0x60, kNumber = 0x61, kRange = 0x75, kNextGroup = 0x82, kNextNumber = 0x83,
	                          kNextRange = 0x84, kMode = 0x6d, kFlags = 0x7f, kLonger = 0x8e, kEnds = 0x8f, kCartridge = 0xa9, kCounts = 0xbb, kHeaders = 0x2e40;
	static constexpr int kPatternPlay = 4, kLong = 1 << 20;
	static constexpr int kScale[4] = {6, 3, 8, 4};
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }

	// Has the 707 taken the pattern: is it the one it stands on, or goes to at the end of the one it plays?
	static bool taken(Board &b, int pattern)
	{
		const int group = pattern / 16;
		int first = pattern % 16, last = first;
		while (first > 0 && header(b, group, first - 1) & 0x40)
			--first;
		while (last < 15 && header(b, group, last) & 0x40)
			++last;
		const bool runs = b.cpu().peek(kFlags) & 1;
		const auto is = [&](uint16_t at, uint16_t next, int v) { return b.cpu().peek(runs ? next : at) == v; };
		return b.cpu().peek(kMode) == kPatternPlay && is(kGroup, kNextGroup, group) && is(kNumber, kNextNumber, first) && is(kRange, kNextRange, first == last ? 0 : first << 4 | last);
	}
	// The clocks SHUFFLE makes a pattern's steps longer and shorter.
	static int shuffle(Board &b, int group, int number)
	{
		const int amount = header(b, group + 4, number), scale = header(b, group, number) >> 4 & 3;
		return !(amount & 0x80) || scale > 1 ? 0 : scale == 0 ? (amount >> 4 & 3) + 1 : (amount >> 5 & 1) + 1;
	}
	// The next key it needs for that.
	void pick(Board &b)
	{
		const bool runs = b.cpu().peek(kFlags) & 1;
		if (b.cpu().peek(kMode) != kPatternPlay)
			press(b, kPattern);
		else if (b.cpu().peek(runs ? kNextGroup : kGroup) != m_next / 16)
			press(b, kGroupA + m_next / 16);
		else
			press(b, m_next % 16);
	}
	// A key down until the 707 has seen it. It counts as it goes down, so it has to have been seen up before; and a pad only
	// with every other key up.
	void press(Board &b, int key)
	{
		const bool seen = b.cpu().peek(uint16_t(kDown + key / 8)) >> (key % 8) & 1, shift = b.cpu().peek(kDown + 2) & 8;
		if (seen || shift)
			m_key = -1;
		else if (m_key != key)
			m_key = key >= kStart || clear(b) ? key : -1;
	}
	static bool clear(Board &b)
	{
		int down = 0;
		for (uint16_t k = 0; k < 8; ++k)
			down |= b.cpu().peek(uint16_t(kDown + k));
		return down == 0;
	}
	void halt()
	{
		m_halt = true;
		m_key = -1;
		m_wait = 0;
		m_clock = 0;
		m_behind = 0;
	}
	// The clocks due by `place`, the first aside.
	void follow(Board &b, double place)
	{
		if (counts(b))
			return;
		if (place - m_behind >= double(m_clock))
			clock(b), ++m_clock;
		else if (m_extra > 0)
			clock(b), --m_extra;
	}
	void clock(Board &b)
	{
		m_left = left(b) - 1;
		b.midiNow(0xf8);
		m_last = 0;
	}
	// It is still counting the last one: what the RAM says is half that, half this, and another now can lock it up.
	bool counts(Board &b) const { return m_last < m_gap || (m_last < m_busy && b.cpu().peek(kCounts) & 8); }

	State m_state = State::Idle;
	int m_next = 0;            // the pattern the last note asked for
	bool m_halt = false;       // it has to stop first
	int m_key = -1;            // the player's key down
	Keys m_is{};               // the machine's keys
	bool m_applied = false, m_mine = false; // they are on it; they are its own
	int m_started = kLong, m_stopped = kLong; // samples since the last Start and Stop
	int m_since = 0, m_last = 0; // and since the first and the last clock
	int m_left = -1;           // clocks to the pattern's end after the last one sent, -1: that was its end
	int m_extra = 0;           // clocks to run out a step SHUFFLE made longer
	int64_t m_clock = 0;       // the next clock to send
	bool m_stopping = false;   // its note is let go
	double m_length = 0;       // the clocks that was held
	double m_behind = 0;       // and those it plays late, let go before its first
	int m_wait = 0;            // samples the one before goes on for, as a note starts another
	double m_old = 0, m_per = 0; // and how far that is
	int m_late = 0, m_pick = 0, m_first = 0, m_gap = 0, m_least = 0, m_busy = 0, m_pad = 0, m_even = 0;
};

} // namespace tr707
