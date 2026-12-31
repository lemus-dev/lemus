#pragma once

#include "machine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tr606 {

// Stored patterns played by notes (SYNC: PATTERN): the hand on the panel, and the RUN and clock lines of a DIN sync master.
// A note stops the 606, turns MODE to PATTERN PLAY, presses PATTERN GROUP if it is on the other one and the pattern's key
// until the 606 has taken both, starts it and gives the first clock late() samples after the note. For one of the same group
// that comes while another pattern is held the hand presses only the key, shortly before that one's end, where the 606 goes
// over by itself. Where it would come too late, or for the other group, which the 606 doesn't take while it plays, it starts
// afresh on the new one.
//
// The times are what the firmware needs (docs/firmware.md, "Playing patterns from notes"). What it has taken and where it is
// in the pattern are read from the CPU's own RAM (the same document).
class PatternPlayer {
public:
	static constexpr int kPatterns = 32; // PATTERN GROUP I's 1-16, then II's
	struct Panel { // as the user has it
		Machine::Mode mode = Machine::Mode::PatternPlay;
		std::array<bool, 16> steps{};
		std::array<bool, size_t(Machine::Key::Count)> keys{};
		bool operator==(const Panel &o) const { return mode == o.mode && steps == o.steps && keys == o.keys; }
	};

	void prepare(double rate)
	{
		m_pick = samples(kPick, rate);
		m_first = samples(kFirst, rate);
		m_half = samples(0.0032, rate);
		m_least = samples(0.006, rate);
		m_away = samples(0.05, rate);
		m_settled = samples(0.001, rate);
		m_stop = samples(0.006, rate);
		m_seen = samples(0.005, rate);
		m_clear = samples(0.01, rate);
	}
	// From a note to its pattern's first clock, in samples.
	static int late(double rate) { return samples(kPick, rate) + samples(kFirst, rate); }

	// A pattern's note, now. `held`: the one playing is held still. `per`: clocks a sample. True: it starts afresh. False:
	// the 606 goes over to it at the end of the one playing.
	bool play(const Machine &m, int pattern, bool held, double per)
	{
		m_press = 2 + 1.2 * m_pick * per;
		if (held && run() && pattern / 16 == m_pattern / 16 && (pattern == m_next || m_long - double(m_clock - m_from) >= m_press)) {
			m_next = pattern;
			return false;
		}
		if (m.status(Machine::Status::Run) && m.mode() != Machine::Mode::PatternPlay)
			m_halt = m_stop;
		m_wait = m_is.mode != Machine::Mode::PatternPlay && m.cpu().ram()[kMode] == 0 ? m_clear : 0;
		m_state = State::Pick;
		m_stopping = m_line = m_up = false;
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
	// Nothing plays, and the panel is the user's: at once, or after a pattern once the 606 has stopped. `ran`: the board, just
	// loaded, was saved playing one.
	void reset(bool ran = false)
	{
		m_rest = playing() || ran ? kAway : m_rest;
		m_state = State::Idle;
		m_stopping = m_line = m_applied = false;
		m_halt = 0;
	}
	bool playing() const { return m_state != State::Idle; }
	int pattern() const { return m_pattern; }
	bool run() const { return m_state == State::Run; }
	bool clock() const { return m_line; }

	// Once a sample: the panel as it is now, the user's or the player's hand on it. `place`: clocks since the note's first,
	// under 0 before that is due.
	void drive(Machine &m, const Panel &users, double place)
	{
		if (m_stopping && m_clock > 0 && m_since >= m_least && place - m_behind >= m_length)
			reset();
		const auto *ram = m.cpu().ram();
		const bool down = m_is.steps != Panel{}.steps || m_is.keys != Panel{}.keys; // (it may not have seen it yet)
		m_open = down || ram[0] || ram[1] || ram[2] || ram[3] || ram[kKeys] & 7 ? 0 : std::min(m_open + 1, kLong);
		m_still = ram[kLines] & 1 ? 0 : std::min(m_still + 1, kLong);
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
		m_begins = m_clock > 0 && ram[kClock] == 1 && ram[kStep] == 0 ? m_begins + 1 : 0;
		if (m_begins == m_settled) { // it has had a pattern's first clock (its RAM changes piece by piece)
			m_from = m_clock - 1;
			m_pattern = ram[kPlaying] | (ram[kGroup] & 1) << 4;
			m_long = clocks(m, m_pattern);
		}
		if (m_pressed != m_next && m_long > 0 && double(m_long - (m_clock - m_from)) < m_press) {
			m_pressed = m_next;
			m_up = false;
		}
		m_since = std::min(m_since + 1, kLong);
		if (m_halt > 0) { // MODE only turns once it has stopped
			--m_halt;
			return;
		}

		Panel now;
		if (m_state == State::Pick || !on(m, m_pressed)) {
			// (it loses a key pressed less than 8 ms after it saw the last one up, and MODE has to be where it belongs)
			m_wait = std::max(0, m_wait - 1);
			m_up = m_up || (m_open >= m_clear && m_wait == 0 && ram[kMode] == 0);
			const bool turned = (ram[kGroup] & 1) == m_pressed / 16;
			now.keys[size_t(Machine::Key::Group)] = m_up && !turned && m_still >= m_seen; // (it drops a GROUP before it has seen RUN fall)
			now.steps[size_t(m_pressed % 16)] = m_up;
		} else {
			now.steps = users.steps;
			now.keys = users.keys;
		}
		turn(m, now);
	}

	// A stored pattern's length: its last step, by the clocks of its scale.
	static int clocks(const Machine &m, int pattern)
	{
		const auto at = [&](int column) { return int(m.ram()[size_t(1024 | pattern >> 4 << 8 | (pattern & 15) << 4 | column)]); };
		const int scale = at(14);
		return (at(15) + 1) * (scale == 2 ? 3 : scale == 7 ? 8 : scale == 3 ? 4 : 6);
	}

private:
	enum class State { Idle, Pick, Run };
	// The keys down until they are taken, 16 ms at most, and MODE before them. Then RUN up to the first clock.
	static constexpr double kPick = 0.022, kFirst = 0.0045;
	// The CPU's RAM: 00-03 the step keys down, 04 MODE's code, 07 the other keys down, 09 bit 0 the group, 0b bit 0 RUN,
	// 12 the pattern picked, 20 the clocks had of this step, 21 the step, 22 the pattern playing.
	static constexpr int kMode = 0x04, kKeys = 0x07, kGroup = 0x09, kLines = 0x0b, kPicked = 0x12, kClock = 0x20, kStep = 0x21, kPlaying = 0x22;
	static constexpr int kLong = 1 << 20, kAway = -1; // (kAway: m_away, from the next sample on)
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	// Has the 606 taken the pattern?
	static bool on(const Machine &m, int pattern)
	{
		const auto *ram = m.cpu().ram();
		return ram[kMode] == 0 && (ram[kGroup] & 1) == pattern / 16 && ram[kPicked] == pattern % 16;
	}
	void turn(Machine &m, const Panel &to)
	{
		if (m_applied && to == m_is)
			return;
		m_applied = true;
		m_is = to;
		m.setMode(to.mode);
		for (int k = 0; k < 16; ++k)
			m.setStepKey(k, to.steps[size_t(k)]);
		for (size_t k = 0; k < to.keys.size(); ++k)
			m.setKey(Machine::Key(k), to.keys[k]);
	}

	State m_state = State::Idle;
	Panel m_is; // the machine's
	bool m_applied = false;
	int m_pattern = 0, m_next = 0; // playing, and after it
	int m_pressed = 0;             // the one whose key is pressed
	bool m_up = false;             // the 606 has seen every key up before it
	int m_since = 0;               // samples since the note, then since RUN rose, then since the first clock
	int64_t m_clock = 0;           // the next clock to give
	int64_t m_from = 0;            // the one the pattern playing began at
	int m_long = 0;                // and its length (0: the 606 hasn't begun yet)
	double m_press = 0;            // the clocks before its end where the next one's key is pressed
	bool m_line = false;
	int m_for = 0;                 // samples since the clock's last edge
	bool m_stopping = false;       // its note is let go
	double m_length = 0;           // the clocks that was held
	double m_behind = 0;           // and the clocks it plays late, for a note let go before its first
	int m_pick = 0, m_first = 0, m_half = 0, m_least = 0, m_away = 0, m_stop = 0, m_settled = 0;
	int m_seen = 0, m_still = 0;   // samples since the 606 saw RUN fall
	int m_clear = 0, m_open = 0;   // and since it saw the last key up
	int m_wait = 0;                // until it has seen where MODE was: it was turned there just before the note
	int m_begins = 0;
	int m_halt = 0, m_rest = 0;    // samples until MODE turns, and until the panel is the user's again
};

} // namespace tr606
