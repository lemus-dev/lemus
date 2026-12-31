#pragma once

#include "machine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>

namespace tr909 {

// Stored patterns played by notes (SYNC: PATTERN): a hand on the panel, and the MIDI clock and Start of a sequencer that
// drives the 909. A note stops it, picks the bank (song select), the PATTERN group and the number, starts it and gives the
// first clock late() samples after the note. One that comes while another pattern of its bank is held only presses the keys:
// the 909 plays that one to its end (a chain to the chain's) and goes over by itself. Where that comes too late, or the bank
// is the other (it can't change while the 909 runs), it starts again on the new one.
//
// The times are what the firmware needs (docs/firmware.md, "Playing patterns from notes"). What it is doing is read from its
// own RAM (VV:xx, the same document).
class PatternPlayer {
public:
	static constexpr int kPatterns = 96; // Bank I: PATTERN 1 1-16, PATTERN 2 1-16, PATTERN 3 1-16, then Bank II
	using Key = Machine::Key;
	using Keys = std::array<bool, size_t(Key::Count)>;

	void prepare(double rate)
	{
		const auto n = [&](double seconds) { return samples(seconds, rate); };
		m_halt = n(kHalt);
		m_bank = n(kBank);
		m_key = n(kKey);
		m_up = n(kUp);
		m_number = n(kNumber);
		m_first = n(kFirst);
		m_apart = n(0.001);
		m_least = n(0.006);
	}
	// From a note to its pattern's first clock, in samples.
	static int late(double rate)
	{
		int sum = 0;
		for (double t : {kHalt, kBank, kKey, kUp, kNumber, kFirst})
			sum += samples(t, rate);
		return sum;
	}

	// The 909 stopped and in MIDI sync, ready for notes; nothing plays.
	void ready()
	{
		go(State::Halt);
		m_picks = m_stopping = m_again = false;
		m_more = 0;
		m_wait = m_group = m_gap = m_hold = 0;
		m_check = false;
	}
	// A pattern's note, now. `held`: the one playing is held still. `per`: clocks a sample. True: it starts afresh. False:
	// the 909 goes over to it at the end of the one playing.
	bool play(const Machine &m, int pattern, bool held, double per)
	{
		m_per = per;
		if (held && m_state == State::Run && pattern / 48 == bank(m) && change(m, pattern))
			return false;
		if (m_state != State::Set) // (that one is let finish: a mode half changed loses the start)
			ready();
		m_stopping = false;
		m_picks = true;
		m_next = pattern;
		m_clock = 0;
		m_behind = 0;
		return true;
	}
	// The note let go, `place` clocks after its pattern's first. None is silent: one let go before that could be given is
	// played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	// Nothing plays, and the keys are the user's: they get them with the next drive().
	void reset()
	{
		ready();
		m_state = State::Idle;
		m_stopSent = m_applied = false;
	}
	bool playing() const { return m_picks && m_state != State::Idle; }
	bool idle() const { return m_state == State::Idle; } // the 909 is stopped, and in MIDI sync

	// Once a sample. `users`: the keys as the user has them. `place`: as for stop(), under 0 before the first clock is due.
	void drive(Machine &m, const Keys &users, double place)
	{
		if (m_stopping && m_clock > 0 && m_since >= m_least && place - m_behind >= m_length)
			ready();
		Keys own{};
		bool mine = m_picks; // the player's keys, not the user's
		const auto press = [&](Key k, int from, int to) { own[size_t(k)] = own[size_t(k)] || (m_at >= from && m_at < to); };
		switch (m_state) {
		case State::Idle: mine = false; break;
		case State::Halt:
			// A stop is finished by the clocks after it, and only one that runs may be sent one: else the next start is lost.
			if (!running(m))
				m_stopSent = false;
			else if (!std::exchange(m_stopSent, true))
				send(m, {0xfc}), m_since = 0;
			else if (m_since >= m_apart)
				send(m, {0xf8}), m_since = 0;
			if (m_at >= m_halt && !running(m)) {
				go(State::Set);
				return drive(m, users, place);
			}
			break;
		case State::Set: // MIDI sync (SHIFT + TEMPO MODE steps to it), and not in track write, where the keys write
			if (m_at == 0)
				m_steps = (m.iram(0x63) & 3) != 1 ? 2 : m.iram(0x63) & 0x40 ? 1 : 0;
			if (m_steps == 0) {
				go(m_picks ? State::Pick : State::Idle);
				return drive(m, users, place);
			}
			mine = true;
			press(m_steps == 2 ? Key::Shift : Key::Track1, 0, m_steps == 2 ? 3 * m_key : m_key);
			if (m_steps == 2)
				press(Key::TapeSync, m_key, 2 * m_key);
			if (m_at >= 2 * m_steps * m_key) {
				go(State::Set);
				return drive(m, users, place);
			}
			break;
		case State::Pick: {
			const int group = m_bank, up = group + m_key, number = up + m_up, start = number + m_number;
			if (m_at == 0 && bank(m) != m_next / 48)
				send(m, {0xf3, uint8_t(m_next / 48 * 4)});
			press(Key(int(Key::Pattern1) + m_next % 48 / 16), group, up);
			press(Key(m_next & 15), number, start + m_first);
			if (m_at == start && !on(m, m_next) && m_more < 4 * m_key) { // it is busy a little longer, or missed a key: all again
				m_at = ++m_more % m_key ? m_at - 1 : -1;
				break;
			}
			if (m_at == start)
				send(m, {0xfa});
			if (m_at >= start + m_first) {
				// a stop in a track that has nothing to play is only taken here, and the start with it: once more, then
				if ((m.iram(0x64) & 8) && m_at < start + m_first + 2 * m_key) {
					m_again = true;
					break;
				}
				if (std::exchange(m_again, false)) {
					send(m, {0xfa});
					m_at = start;
					break;
				}
				go(State::Run);
				m_since = m_apart;
				m_hold = m_key; // the number a while longer
				return drive(m, users, place);
			}
			break;
		}
		case State::Run:
			mine = m_wait + m_group + m_gap + m_hold > 0;
			if (m_wait > 0)
				--m_wait;
			else if (m_group > 0)
				--m_group, own[size_t(Key::Pattern1) + size_t(m_next % 48 / 16)] = true;
			else if (m_gap > 0)
				--m_gap;
			else if (m_hold > 0)
				--m_hold, own[size_t(m_next & 15)] = true;
			else if (m_check && (on(m, m_next) || !change(m, m_next))) // it missed a key: again, as soon as there is time
				m_check = !on(m, m_next);
			m_upFor = mine ? 0 : std::min(m_upFor + 1, kLong);
			if (m_clock == 0 && place >= 0)
				m_behind = m_stopping ? place : 0;
			if (place - m_behind >= double(m_clock) && m_since >= m_apart) {
				send(m, {0xf8});
				if (m_clock++ == 0 || !m_stopping)
					m_since = 0;
			}
			break;
		}
		m_at = std::min(m_at + 1, kLong);
		m_since = std::min(m_since + 1, kLong);
		Keys now = mine ? own : users;
		if (!mine) // (on MIDI clock they do nothing at once, but the 909 keeps one pressed, and misses the next pattern's keys for it)
			now[size_t(Key::Start)] = now[size_t(Key::StopCont)] = false;
		if (!m_applied || now != m_is) {
			m_applied = true;
			m_is = now;
			for (size_t k = 0; k < now.size(); ++k)
				m.setKey(Key(k), now[k]);
		}
	}

	// The pattern the 909 plays, 0-95.
	static int pattern(const Machine &m) { return bank(m) * 48 + (m.iram(0x33) >> 2 & 3) * 16 + (m.iram(0x38) & 15); }
	// Clocks until it goes over to the pattern picked: the end of the one it plays, or of its chain. At least so many.
	static double left(const Machine &m)
	{
		const int group = m.iram(0x33) >> 2 & 3, last = m.iram(0x37) & 15;
		const int now = m.iram(0x38) & 15;
		const auto header = [&](int p) { return size_t(bank(m) * 0x1000 + 0xf80 + 8 * p + 2 * group); };
		int ticks = m.iram(0x60);
		const bool over = m.iram(0x6e) == 0; // in the last clock VV:38 has the next one already
		if (over && (now == 0 || !(m.ram()[header(now - 1)] & 0x80)))
			return ticks / 2.0;
		for (int p = now, from = over ? 0 : -1; p <= last; ++p, from = 0) {
			const size_t at = header(p);
			const int scale = m.ram()[at] >> 4 & 3, steps = (m.ram()[at] & 15) + 1, shuffle = scale < 2 ? m.ram()[at + 1] & 7 : 0;
			for (int s = from < 0 ? steps - m.iram(0x61) : from; s < steps; ++s) {
				const int each = scale == 0 ? 12 : scale == 1 ? 6 : scale == 2 ? 16 : 8, first = scale == 0 ? 12 + shuffle : (12 + shuffle) / 2;
				ticks += shuffle == 0 || (s % 2 == 0 && s + 1 == steps) ? each : s % 2 == 0 ? first : 2 * each - first;
			}
		}
		return ticks / 2.0;
	}

private:
	enum class State { Idle, Halt, Set, Pick, Run };
	// The stop taken and the keys seen up; the bank changed; a key of the rows read every other scan seen; GROUP up to the number
	// down; the number to Start, GROUP seen up as well; Start to the first clock.
	static constexpr double kHalt = 0.0045, kBank = 0.0025, kKey = 0.0055, kUp = 0.001, kNumber = 0.0045, kFirst = 0.0005;
	static constexpr int kLong = 1 << 20;
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	static bool running(const Machine &m) { return m.iram(0x64) & 0x40; }
	// The keys for another pattern while it runs, if there is time for them before the end.
	bool change(const Machine &m, int pattern)
	{
		const bool busy = m_wait + m_group + m_gap + m_hold > 0;
		if (pattern == m_next && (busy || on(m, pattern)))
			return true;
		// it looks at the keys once a tick, half a clock
		const int clock = int(std::ceil(1 / m_per)), hold = std::max(clock, m_key), gap = std::max(clock / 4, m_up);
		const bool turn = busy || (m.iram(0x34) >> 2 & 3) != pattern % 48 / 16;
		const int wait = busy ? hold : std::max(0, hold - m_upFor);
		if (left(m) < 2 + (wait + (turn ? hold + gap : 0)) * m_per)
			return false;
		m_next = pattern;
		m_wait = wait;
		m_group = turn ? hold : 0;
		m_gap = turn ? gap : 0;
		m_hold = hold;
		m_check = true;
		return true;
	}
	// Is the pattern the one picked (a number picks the whole chain it is in)? The 909 can miss a key: it clears the ones it
	// has seen between looking whether there is one and which it is.
	static bool on(const Machine &m, int pattern)
	{
		const int number = pattern & 15;
		return bank(m) == pattern / 48 && (m.iram(0x34) >> 2 & 3) == pattern % 48 / 16 && number >= (m.iram(0x35) & 15) && number <= (m.iram(0x36) & 15);
	}
	static int bank(const Machine &m) { return m.iram(0x33) >> 4 & 1; }
	static void send(Machine &m, std::initializer_list<uint8_t> bytes) { m.midiIn(bytes.begin(), bytes.size()); }
	void go(State s)
	{
		m_state = s;
		m_at = 0;
	}

	State m_state = State::Idle;
	int m_at = 0;          // samples in it
	bool m_picks = false;  // for a note (else only to be ready for one)
	int m_steps = 0;       // what Set presses: 2 TEMPO MODE, 1 TRACK
	int m_next = 0;        // the pattern the last note asked for
	int m_more = 0;        // samples Pick waited for the 909 to be on it
	Keys m_is{};           // the machine's keys
	bool m_applied = false;
	bool m_stopSent = false, m_again = false; // (Pick: start it once more)
	int m_wait = 0, m_group = 0, m_gap = 0, m_hold = 0; // samples left of a press while it runs: up, GROUP, up, the number
	int m_upFor = 0;       // samples since the last one
	bool m_check = false;  // whether it was taken
	double m_per = 1;      // clocks a sample
	int m_since = 0;       // samples since the last clock (or, its note let go, since the first)
	int64_t m_clock = 0;   // the next clock to send
	bool m_stopping = false;
	double m_length = 0;   // clocks the note was held
	double m_behind = 0;   // and those it plays late, let go before its first
	int m_halt = 0, m_bank = 0, m_key = 0, m_up = 0, m_number = 0, m_first = 0, m_apart = 0, m_least = 0;
};

} // namespace tr909
