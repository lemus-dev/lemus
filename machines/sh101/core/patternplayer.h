#pragma once

#include "machine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace sh101 {

// The stored sequence played by a note (SYNC: PATTERN): a finger on PLAY and the clock at EXT CLK IN. A note takes the 101 out
// of PLAY (or LOAD, or the arpeggio), presses PLAY and gives the first clock late() samples after it: step 1. It takes it out
// of PLAY again as the note is let go. A note that starts just as the one before ends, and that where the sequence does, goes
// straight on with it.
//
// The CPU sees a button once a main loop (docs/firmware.md, "The sequence from a note"): each is down for one and up for one.
class PatternPlayer {
public:
	static constexpr int kPatterns = 1; // it has one sequence
	// From a clock to its step's gate, on average 3.4 ms (ENV TRIG on GATE or LFO) to 4.7 (on GATE+TRIG, once a key was played).
	static constexpr double kStepSeconds = 0.0040;

	void prepare(double rate)
	{
		m_late = late(rate);
		m_half = samples(0.0045, rate);
		m_least = samples(0.01, rate);
		m_even = samples(0.003, rate);
	}
	// From a note to its first clock, in samples.
	static int late(double rate) { return samples(0.016, rate); }

	// A note, now. `place`: how far the one playing is. `per`: clocks a sample. `tail`: samples it goes on for. True: the
	// sequence starts afresh. False: it goes on.
	bool play(const Machine &m, double place, double per, int tail)
	{
		if (const int length = steps(m); m_state == State::Run && m_count > 0 && !m_stopping && length > 0 && tail >= m_late - m_even && mode(m) == int(Button::Play)) {
			const double end = (line(place + m_late * per) - double(m_first)) / length, off = std::abs(end - std::round(end)) * length;
			if (off < m_even * per / 24 * m_steps)
				return false;
		}
		m_state = State::Pick;
		m_fresh = m_stopping = m_line = m_ready = false;
		m_count = m_first = 0;
		m_behind = 0;
		m_for = m_since = 0;
		return true;
	}
	// The note let go. None is silent: one let go before its first clock could be given is played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	// Nothing plays: the 101 out of PLAY, then its buttons the user's.
	void ready()
	{
		m_state = State::Out;
		m_stopping = m_line = false;
	}
	// The buttons the user's, the 101 left as it is.
	void reset()
	{
		m_state = State::Idle;
		m_stopping = m_line = false;
		m_down = -1;
	}
	bool playing() const { return m_state == State::Pick || m_state == State::Run; }
	bool run() const { return m_state == State::Run && m_count > 0; }
	bool idle() const { return m_state == State::Idle; }
	bool presses() const { return m_state == State::Pick || m_state == State::Out; } // the panel has to wait
	bool clock() const { return m_line; }

	// Once a sample. `place`: clocks (24 a quarter note) since the note's first, under 0 before that is due. `perQuarter`: the
	// steps of a quarter note.
	void drive(Machine &m, double place, double perQuarter)
	{
		if (perQuarter != m_steps) { // on from the next step of these
			m_steps = perQuarter;
			if (m_count > 0) {
				const auto now = int64_t(std::floor(line(place) + 1e-6)) + 1;
				m_first += now - m_count;
				m_count = now;
			}
		}
		m_for = std::min(m_for + 1, 1 << 20);
		m_since = std::min(m_since + 1, 1 << 20);
		if (m_stopping && m_count > 0 && m_since >= m_least && place - m_behind >= m_length)
			ready();
		if (presses())
			press(m);
		if (m_state != State::Run || (m_count == 0 && place < 0))
			return;
		if (m_count == 0)
			m_since = 0, m_behind = m_stopping ? place : 0;
		const double at = line(place) + 1e-6;
		if (m_line ? at - double(m_count - 1) >= 0.5 && m_for >= m_half : at >= double(m_count) && m_for >= m_half) {
			m_line = !m_line;
			m_for = 0;
			m_count += m_line ? 1 : 0;
		}
	}

private:
	enum class State { Idle, Pick, Run, Out };
	using Button = Machine::Button;
	static constexpr std::array<Button, 5> kModes{Button::Load, Button::Play, Button::ArpDown, Button::ArpUpDown, Button::ArpUp};
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	double line(double place) const { return (place - m_behind) / 24 * m_steps; }
	// The sequence's length.
	static int steps(const Machine &m)
	{
		const auto ram = m.ram();
		int n = 0;
		while (n < Machine::kMaxSteps && ram[size_t(Machine::kSequenceStart + n)] != 0)
			++n;
		return n;
	}
	// The mode it is in, by its lamp: -1 none.
	static int mode(const Machine &m)
	{
		for (size_t k = 0; k < kModes.size(); ++k)
			if (m.ledOn(Machine::Led(k)))
				return int(k);
		return -1;
	}
	// The next move, once the CPU has seen the last.
	void press(Machine &m)
	{
		if (!m_ready) { // the user's own fingers off them
			m_ready = true;
			bool any = false;
			for (const auto b : kModes)
				any = any || m.button(b), m.setButton(b, false);
			if (any)
				m_seen = m.loops();
		}
		if (m.loops() == m_seen)
			return;
		m_seen = m.loops();
		if (m_down >= 0) {
			m.setButton(Button(m_down), false);
			m_down = -1;
			return;
		}
		constexpr int play = int(Button::Play);
		const int is = mode(m);
		if (m_state == State::Out ? is != play : is == play && m_fresh) {
			m_state = m_state == State::Out ? State::Idle : State::Run;
			m_ready = false;
			return;
		}
		m_fresh = m_fresh || is < 0;
		m_down = is < 0 ? play : is;
		m.setButton(Button(m_down), true);
	}

	State m_state = State::Idle;
	int m_down = -1;           // the button under the finger
	uint64_t m_seen = 0;       // the main loop its last move was in
	bool m_ready = false;      // the user's fingers are off the buttons
	bool m_fresh = false;      // it has been out of PLAY since the note
	double m_steps = 4;        // a quarter note's
	int64_t m_count = 0;       // the next clock to give
	int64_t m_first = 0;       // and the one that was step 1, counted in steps as they are now
	bool m_line = false;       // EXT CLK IN
	int m_for = 0, m_since = 0; // samples since it last moved, and since the first
	bool m_stopping = false;   // the note is let go
	double m_length = 0;       // the clocks that was held
	double m_behind = 0;       // and those it plays late, let go before its first
	int m_late = 0, m_half = 0, m_least = 0, m_even = 0;
};

} // namespace sh101
