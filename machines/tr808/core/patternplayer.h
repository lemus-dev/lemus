#pragma once

#include "machine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tr808 {

// Stored patterns played by notes (SYNC: PATTERN): the hand on the panel, and the RUN and clock lines of a DIN sync master.
// A note stops the 808, turns MODE to MANUAL PLAY and BASIC VARIATION to A or B, holds the BASIC RHYTHM key down until the 808
// has taken it, starts it and gives the first clock late() samples after the note. For one that comes while another pattern is
// held the hand presses only the key, shortly before that one's end, where the 808 goes over by itself. Not sooner: the 808
// takes its keys once a step and mixes up two pressed in one, and one pressed in the first beat takes effect at the second.
// Where it would come too late, it starts afresh on the new one.
//
// The times are what the firmware needs (docs/firmware.md, "Playing patterns from notes"). What it has taken and where it is
// in the pattern are read from the CPU's own RAM (the same document).
class PatternPlayer {
public:
	static constexpr int kPatterns = 24; // BASIC RHYTHM 1-12 of variation A, then of B
	struct Panel { // as the user has it
		Machine::Mode mode = Machine::Mode::ManualPlay;
		Machine::Variation variation = Machine::Variation::A;
		std::array<bool, 16> keys{};
		bool operator==(const Panel &o) const { return mode == o.mode && variation == o.variation && keys == o.keys; }
	};

	void prepare(double rate)
	{
		m_pick = samples(kPick, rate);
		m_first = samples(kFirst, rate);
		m_half = samples(0.0032, rate); // (as HOST's clocks: kSyncGap)
		m_least = samples(0.006, rate);
		m_away = samples(0.05, rate);
		m_settled = samples(0.001, rate);
		m_stop = samples(0.005, rate);
	}
	// From a note to its pattern's first clock, in samples.
	static int late(double rate) { return samples(kPick, rate) + samples(kFirst, rate); }

	// A pattern's note, now. `held`: the one playing is held still. `per`: clocks a sample. True: it starts afresh. False:
	// the 808 goes over to it at the end of the one playing.
	bool play(const Machine &m, int pattern, bool held, double per)
	{
		m_press = std::max(3.0, 1 + 1.5 * m_pick * per);
		if (held && run() && (pattern == m_next || m_long - std::max(double(m_clock - m_from), kBeat) >= m_press)) {
			m_next = pattern;
			return false;
		}
		if (m.running() && m.mode() != Machine::Mode::ManualPlay && !manualPlay(m)) // (a board just loaded has it there, the switch not yet)
			m_halt = m_stop;
		m_state = State::Pick;
		m_stopping = m_line = false;
		m_clock = m_from = m_long = 0;
		m_behind = 0;
		m_since = m_for = 0;
		m_pattern = m_next = m_pressed = pattern;
		return true;
	}
	// The note let go. None is silent: one let go before its first clock could be given is played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	// Nothing plays, and the panel is the user's: at once, or after a pattern once the 808 has stopped (with MODE turned to one
	// that writes any sooner, it writes). `ran`: the board, just loaded, was saved playing one.
	void reset(bool ran = false)
	{
		m_rest = playing() || ran ? kAway : m_rest;
		m_state = State::Idle;
		m_stopping = m_line = m_applied = false;
		m_halt = 0;
	}
	bool playing() const { return m_state != State::Idle; }
	// Has the 808 MODE on MANUAL PLAY? A board saved while a pattern played has, whatever the user's is on.
	static bool manualPlay(const Machine &m) { return (m.cpu().ram()[kMode] & 7) == 1; }
	int pattern() const { return m_pattern; }
	bool run() const { return m_state == State::Run; }
	bool clock() const { return m_line; }

	// Once a sample: the panel as it is now, the user's or the player's hand on it. `place`: clocks since the note's first,
	// under 0 before that is due.
	void drive(Machine &m, const Panel &users, double place)
	{
		if (m_stopping && m_clock > 0 && m_since >= m_least && place - m_behind >= m_length)
			reset();
		if (!playing()) {
			m_rest = m_rest == kAway ? m_away : m_rest; // (a session can be loaded before prepare())
			turn(m, m_rest > 0 ? Panel{} : users);
			m_rest = std::max(0, m_rest - 1);
			return;
		}
		if (m_state == State::Pick && m_since >= m_pick && (on(m, m_next) || m_since >= 4 * m_pick)) {
			m_state = State::Run;
			m_since = 0;
		}
		m_for = std::min(m_for + 1, kLong);
		if (m_state == State::Run && (m_clock > 0 || m_since >= m_first)) {
			if (m_clock == 0 && place >= 0)
				m_since = 0, m_behind = m_stopping ? place : 0;
			if (m_for >= m_half && place - m_behind >= (m_line ? double(m_clock) - 0.5 : double(m_clock))) {
				m_line = !m_line;
				m_for = 0;
				m_clock += m_line ? 1 : 0;
			}
		}
		const auto *ram = m.cpu().ram();
		m_begins = m_clock > 0 && ram[kClock] == 1 && ram[kStep] == 0 && !(ram[kPart] & 1) ? m_begins + 1 : 0;
		if (m_begins == m_settled) { // it has had a pattern's first clock (its RAM changes piece by piece)
			m_from = m_clock - 1;
			m_long = clocks(m, ram[kPlaying]);
			if (ram[kPlaying] < 12) // (else an INTRO/FILL IN)
				m_pattern = ram[kPlaying] + (ram[kPart] & 2 ? 12 : 0);
		}
		if (m_pressed != m_next && m_long > 0 && double(m_long - (m_clock - m_from)) < m_press)
			m_pressed = m_next;
		m_since = std::min(m_since + 1, kLong);
		if (m_halt > 0) { // MODE only turns once it has stopped
			--m_halt;
			return;
		}

		Panel now;
		now.variation = m_pressed >= 12 ? Machine::Variation::B : Machine::Variation::A;
		if (m_state == State::Pick || !on(m, m_pressed))
			now.keys[size_t(m_pressed % 12)] = true;
		else
			now.keys = users.keys;
		turn(m, now);
	}

	// A stored pattern's length (0-11 BASIC RHYTHM, 12-15 INTRO/FILL IN): both parts' steps, by the clocks of its PRE-SCALE.
	static int clocks(const Machine &m, int pattern)
	{
		const auto at = [&](int page) { return int(m.ram()[size_t(3 << 10 | page | pattern)]); };
		const auto steps = [&](int page) { return at(page) == 0 ? 16 : at(page); };
		const int scale = at(0x200), each = (scale & 7) == 0 ? 8 : scale & 7; // bit 3: no 2nd part
		return (steps(0) + (scale & 8 ? 0 : steps(0x100))) * each;
	}

private:
	enum class State { Idle, Pick, Run };
	// The key down until it is taken: the 808 looks at each every 7.6 ms, sometimes in vain, and thinks 6 to 13. Then RUN up to
	// the first clock.
	static constexpr double kPick = 0.022, kFirst = 0.0045;
	// The CPU's RAM: MODE's and BASIC VARIATION's codes, clocks had of this step (0: all), the step in its part, bit 0 the part
	// and bit 1 the variation, the pattern picked, the one playing.
	static constexpr int kMode = 0x10, kVariation = 0x11, kClock = 0x0c, kStep = 0x0d, kPart = 0x0e, kPicked = 0x16, kPlaying = 0x17;
	static constexpr double kBeat = 24;
	static constexpr int kLong = 1 << 20, kAway = -1; // (kAway: m_away, from the next sample on)
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	// Has the 808 taken the pattern?
	static bool on(const Machine &m, int pattern)
	{
		const auto *ram = m.cpu().ram();
		return manualPlay(m) && (ram[kVariation] & 12) == (pattern >= 12 ? 4 : 0) && ram[kPicked] == pattern % 12;
	}
	void turn(Machine &m, const Panel &to)
	{
		if (m_applied && to == m_is)
			return;
		m_applied = true;
		m_is = to;
		m.setMode(to.mode);
		m.setVariation(to.variation);
		for (int k = 0; k < 16; ++k)
			m.setStepKey(k, to.keys[size_t(k)]);
	}

	State m_state = State::Idle;
	Panel m_is; // the machine's
	bool m_applied = false;
	int m_pattern = 0, m_next = 0; // playing, and after it
	int m_pressed = 0;             // the one whose key is pressed
	int m_since = 0;               // samples since the note, then since RUN rose, then since the first clock
	int64_t m_clock = 0;           // the next clock to give
	int64_t m_from = 0;            // the one the pattern playing began at
	int m_long = 0;                // and its length (0: the 808 hasn't begun yet)
	double m_press = 0;            // the clocks before its end where the next one's key is pressed
	bool m_line = false;
	int m_for = 0;                 // samples since the clock's last edge
	bool m_stopping = false;       // its note is let go
	double m_length = 0;           // the clocks that was held
	double m_behind = 0;           // and the clocks it plays late, for a note let go before its first
	int m_pick = 0, m_first = 0, m_half = 0, m_least = 0, m_away = 0, m_stop = 0, m_settled = 0;
	int m_begins = 0;
	int m_halt = 0, m_rest = 0;    // samples until MODE turns, and until the panel is the user's again
};

} // namespace tr808
