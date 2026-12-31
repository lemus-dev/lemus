#pragma once

#include "machine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tb303 {

// Stored patterns played by notes (SYNC: PATTERN): the hand on the panel, and the RUN and clock lines of a DIN sync master.
// A note stops the 303, turns GROUP, holds the pattern's section and number, starts it and gives the first clock late()
// samples after the note. One that comes while another pattern of its group is held only presses the keys: the 303 plays
// that one to its end and goes over by itself, a slide on its last step carried into the new one. Where that comes too
// late, or GROUP would have to be turned (it does nothing while the 303 runs), it starts again on the new one.
//
// The times are what the firmware needs (docs/firmware.md, "Playing patterns from notes"), in periods of the interrupt that
// scans the keys and the clock (TM2); below the trimmed 1.8 ms the CPU's own work counts, so they don't get shorter.
class PatternPlayer {
public:
	static constexpr int kPatterns = 64; // group I section A 1-8, B 1-8, group II ...
	struct Panel { // as the user has it
		Machine::Mode mode = Machine::Mode::PatternPlay;
		int track = 0;
		std::array<bool, size_t(Machine::Key::Count)> keys{};
		bool run = false; // RUN/STOP
		bool operator==(const Panel &o) const { return mode == o.mode && track == o.track && run == o.run && keys == o.keys; }
	};

	void prepare(double rate, double irqSeconds)
	{
		const double irq = std::max(irqSeconds, Machine::kIrqSeconds) * rate;
		const auto n = [&](double periods) { return int(std::ceil(periods * irq)); };
		m_pick = n(kPick);
		m_first = n(kFirst);
		m_up = n(5.6);
		m_press = n(22);
		m_before = n(4.5);
		m_half = n(1.15);
		m_turn = n(2.8);
		m_function = n(14);
		m_ready = n(56);
		m_least = n(4);
		m_rest = int(rate);
	}
	// From a note to its pattern's first clock, in samples, with TM2 as trimmed.
	static int late(double rate)
	{
		return int(std::ceil(kPick * Machine::kIrqSeconds * rate)) + int(std::ceil(kFirst * Machine::kIrqSeconds * rate));
	}

	// A pattern's note, now. `held`: the one playing is held still. `place`: clocks since that one began; `per`: clocks a
	// sample. True: it starts afresh. False: the 303 goes over to it at the end of the one playing.
	bool play(const Machine &m, const Panel &panel, int pattern, bool held, double place, double per)
	{
		// the keys have to have been up long enough to press others, longer after a press cut short; while it runs it looks at
		// them once a clock
		m_cut = m_cut || m_down;
		const auto up = [&](int samples) { return std::max(0, (m_cut ? samples * 3 / 2 : samples) - (m_down ? 0 : m_upFor)); };
		const int clock = int(std::ceil(1 / per));
		if (held && m_state == State::Run && m_since >= m_first && pattern >> 4 == m_pattern >> 4) {
			const int wait = up(std::max(m_up, clock));
			if (pattern == m_next)
				return false;
			if (m_end - 4 - place >= (m_before + wait) * per) {
				press(pattern, wait, std::max(m_press, 2 * clock));
				m_next = pattern;
				return false;
			}
		}
		if (m_state == State::Idle && !m_resting) {
			using K = Machine::Key;
			// in PITCH or TIME MODE the keys write the pattern: FUNCTION first. (Its LED is the firmware's own word for it.)
			const bool writes = m.pcHold(3) < 0.7f || panel.keys[size_t(K::PitchMode)] || panel.keys[size_t(K::TimeMode)];
			if (writes || (writing(panel.mode) && m_writeFor < 2 * m_ready))
				m_busy = m_ready, m_functionLeft = m_function;
			else if (panel.mode != Machine::Mode::PatternPlay)
				m_busy = m_turn;
		}
		m_state = State::Pick;
		m_stopping = false;
		m_clock = 0;
		m_behind = 0;
		m_since = 0;
		m_line = false;
		m_for = 0;
		m_pattern = m_next = pattern;
		m_end = clocks(m, pattern);
		press(pattern, std::max(up(m_up), m_busy), m_pick);
		return true;
	}
	// The note let go. MODE stays on PATTERN PLAY for a second, and as long as the DAW plays: PATTERN WRITE takes the
	// firmware ~80 ms to come back from.
	// No note is silent: one let go before its first clock could be given is played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = m_state != State::Idle;
		m_length = std::max(place, 0.0);
	}
	// Nothing plays, and the panel is the user's: they get it with the next drive().
	void reset()
	{
		idle();
		handBack();
		m_applied = false;
	}
	bool playing() const { return m_state != State::Idle; }
	int pattern() const { return m_pattern; }
	bool run() const { return m_state == State::Run; }
	bool clock() const { return m_line; }

	// Once a sample: the panel as it is now, the user's or the player's hand on it. `place`: as for play(), under 0 before
	// the first clock is due.
	void drive(Machine &m, const Panel &panel, bool dawPlays, double place)
	{
		if (m_stopping && m_clock > 0 && m_sounds >= m_least && place - m_behind >= m_length) {
			idle();
			m_resting = m_rest;
		}
		m_writeFor = writing(m.mode()) ? std::min(m_writeFor + 1, kLong) : 0;
		if (m_state == State::Idle) {
			if (m_resting > 0 && !(dawPlays && m_resting == 1))
				--m_resting;
			if (m_resting == 0 || panel.run || !(panel == m_users)) {
				handBack();
				turn(m, panel);
				return;
			}
		} else
			m_users = panel;
		if (m_state == State::Pick && m_wait == 0 && m_left == 0 && m_since > 0) { // picked
			m_state = State::Run;
			m_since = 0;
		}
		m_for = std::min(m_for + 1, kLong);
		if (m_state == State::Run && m_since >= m_first) {
			if (m_clock == 0 && place >= 0)
				m_sounds = 0, m_behind = m_stopping ? place : 0;
			if (m_for >= m_half && place - m_behind >= (m_line ? double(m_clock) - 0.5 : double(m_clock))) {
				m_line = !m_line;
				m_for = 0;
				m_clock += m_line ? 1 : 0;
			}
			while (place - m_behind >= m_end) { // it went over
				m_pattern = m_next;
				m_end += clocks(m, m_pattern);
			}
		}
		m_since = std::min(m_since + 1, kLong);
		m_sounds = std::min(m_sounds + 1, kLong);
		m_busy = std::max(0, m_busy - 1);
		const bool function = m_functionLeft > 0;
		m_functionLeft = std::max(0, m_functionLeft - 1);
		if (m_wait > 0)
			m_down = false, --m_wait;
		else if ((m_down = m_left > 0))
			m_cut = false, --m_left;
		m_upFor = m_down ? 0 : std::min(m_upFor + 1, kLong);

		using K = Machine::Key;
		constexpr K numbers[] = {K::C, K::D, K::E, K::F, K::G, K::A, K::B, K::C2}; // 1-8
		Panel now;
		now.track = m_pattern >> 4 << 1;
		if (m_state == State::Run)
			now.keys = panel.keys;
		if (m_down) {
			now.keys[size_t(m_pressed >> 3 & 1 ? K::Slide : K::Accent)] = true; // B, A
			now.keys[size_t(numbers[m_pressed & 7])] = true;
		}
		now.keys[size_t(K::Function)] = now.keys[size_t(K::Function)] || function;
		turn(m, now);
	}

	// A stored pattern's length: its steps up to the end marker, 6 clocks each, 8 as triplets.
	static int clocks(const Machine &m, int pattern)
	{
		const auto *p = m.patternRam().data() + Machine::patternAddress(pattern >> 4, pattern >> 3 & 1, pattern & 7);
		const bool triplets = p[15] == 0xd;
		int steps = 0;
		while (steps < (triplets ? 15 : 16) && p[steps] != 0xe)
			++steps;
		return std::max(1, steps) * (triplets ? 8 : 6);
	}

private:
	enum class State { Idle, Pick, Run };
	static constexpr double kPick = 6.7, kFirst = 3.35; // the keys down, and from RUN up to the first clock
	static constexpr int kLong = 1 << 20;
	static bool writing(Machine::Mode mode) { return mode == Machine::Mode::PatternWrite || mode == Machine::Mode::TrackWrite; }
	void press(int pattern, int wait, int hold)
	{
		m_pressed = pattern;
		m_wait = wait;
		m_left = hold;
	}
	void idle()
	{
		m_state = State::Idle;
		m_stopping = m_line = false;
		m_cut = m_cut || m_down;
		m_wait = m_left = 0;
	}
	void handBack()
	{
		m_resting = m_busy = m_functionLeft = 0;
		m_down = false;
	}
	void turn(Machine &m, const Panel &to)
	{
		if (m_applied && to == m_is)
			return;
		m_applied = true;
		m_is = to;
		m.setMode(to.mode);
		m.setTrack(to.track);
		for (size_t k = 0; k < to.keys.size(); ++k)
			m.setKey(Machine::Key(k), to.keys[k]);
	}

	State m_state = State::Idle;
	Panel m_users;                 // the user's, as the last pattern played
	Panel m_is;                    // the machine's
	bool m_applied = false;
	int m_resting = 0;             // samples MODE stays on PATTERN PLAY after it yet
	int m_writeFor = kLong;        // samples MODE has been on either WRITE
	int m_pattern = 0, m_next = 0; // playing, and after it
	int m_since = 0;               // samples since the note, or since RUN rose
	double m_end = 0;              // the clock the pattern ends at
	int m_pressed = 0;             // the pattern whose keys go down in m_wait samples, for m_left
	int m_wait = 0, m_left = 0;
	int m_busy = 0, m_functionLeft = 0; // samples until the firmware is ready for keys, and FUNCTION stays down
	bool m_down = false, m_cut = false; // they are; the last press was cut short
	int m_upFor = kLong;           // samples they have been up
	int64_t m_clock = 0;           // the next clock to give
	bool m_line = false;
	int m_for = 0;                 // samples since the clock's last edge
	bool m_stopping = false;       // its note is let go
	double m_length = 0;           // the clocks that was held
	double m_behind = 0;           // and the clocks it plays late, for a note let go before its first
	int m_sounds = 0;              // samples since its first
	int m_pick = 0, m_first = 0, m_up = 0, m_press = 0, m_before = 0, m_half = 0, m_turn = 0, m_function = 0, m_ready = 0, m_rest = 0, m_least = 0;
};

} // namespace tb303
