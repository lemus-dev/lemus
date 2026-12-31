#pragma once

#include "firmware.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace proone {

// SEQ 1 and SEQ 2 played by notes (SYNC: PATTERN): a hand on the bank switch, RECORD at PLAY, and the clock at GATE/CLK IN. A
// note switches the bank off and on again, where the sequence plays its first step at once, and gives it its next clocks late()
// samples after they are due by the note. For the other bank while one plays the switch goes straight over, and the clock plays
// that one's first step: under a held key as the sequence ends, else on the note. A note that starts just as the one before
// ends, and that where the sequence does, goes straight on.
//
// The CPU reads the switch every 5 ms and the clock every one (docs/firmware.md, "The sequences from notes").
class PatternPlayer {
public:
	static constexpr int kPatterns = 2;

	void prepare(double rate)
	{
		m_late = late(rate);
		m_off = samples(kOff, rate);
		m_pass = samples(0.006, rate);
		m_half = samples(0.002, rate);
		m_least = samples(0.015, rate);
		m_even = samples(0.002, rate);
	}
	// From a note to its first clock, in samples: a step comes as long after it as the first does after the note, on average.
	static int late(double rate) { return samples(0.0071, rate); }

	// A pattern's note, now. `held`: the one playing is held still. `place`: how far that is. `per`: clocks a sample. `tail`:
	// samples it goes on for. True: the pattern starts afresh. False: it goes over to it, or on with it, at the end of the one playing.
	bool play(const Firmware &f, int pattern, bool held, double place, double per, int tail)
	{
		const bool runs = m_state == State::Run && m_count > 0 && m_since >= m_pass && m_end > m_from, there = !f.sequence(pattern).empty();
		if (runs && there) {
			const double left = double(m_end) - line(place), sample = per / 24 * m_steps; // steps, and those of a sample
			if (held ? left >= m_pass * sample : !m_stopping && tail >= m_late - m_even && std::abs(left - m_late * sample) < m_even * sample) {
				m_next = pattern;
				return false;
			}
		}
		m_state = runs && there && pattern != m_bank ? State::Run : State::Off;
		m_bank = m_next = pattern;
		m_stopping = m_line = false;
		m_count = m_from = m_end = 0;
		m_for = m_since = 0;
		return true;
	}
	// The note let go. None is silent: one let go before it began plays its first step's start.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	void reset()
	{
		m_state = State::Idle;
		m_stopping = m_line = false;
	}
	bool playing() const { return m_state != State::Idle; }
	int bank() const { return m_state == State::Run ? m_bank : -1; } // the switch: -1 OFF
	bool clock() const { return m_line; }

	// Once a sample. `place`: clocks (24 a quarter note) since the note's first, under 0 before that is due. `perQuarter`: the
	// steps of a quarter note.
	void drive(const Firmware &f, double place, double perQuarter)
	{
		if (perQuarter != m_steps) { // on from the next step of these
			m_steps = perQuarter;
			if (m_count > 0) {
				const auto now = int64_t(std::floor(line(place) + 1e-6)) + 1;
				m_from += now - m_count, m_end += now - m_count;
				m_count = now;
			}
		}
		m_for = std::min(m_for + 1, 1 << 20);
		m_since = std::min(m_since + 1, 1 << 20);
		if (m_stopping && m_count > 0 && m_since >= m_least && place >= m_length)
			reset();
		if (m_state == State::Off && m_for > m_off) { // its first step comes as the CPU sees the switch, and the clock is high for it
			m_state = State::Run;
			clocks(f);
		}
		if (m_state != State::Run)
			return;
		const double at = line(place) + 1e-6;
		if (m_line ? at - double(m_count - 1) >= 0.5 && m_for >= m_half : place >= 0 && at >= double(m_count) && m_for >= m_half) {
			m_line = !m_line;
			m_for = 0;
			if (m_line)
				clocks(f);
		}
		if (m_next != m_bank && m_count == m_end && m_for >= m_half) // the last step has begun
			m_bank = m_next;
	}

private:
	enum class State { Idle, Off, Run };
	static constexpr double kOff = 0.0051; // the switch: the CPU sees it off
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	double line(double place) const { return place / 24 * m_steps; }
	// The clock rises for the next step.
	void clocks(const Firmware &f)
	{
		m_line = true;
		m_for = 0;
		if (m_count == 0)
			m_since = 0;
		if (m_count == m_end)
			m_from = m_count, m_end = m_count + int64_t(f.sequence(m_bank).size());
		++m_count;
	}

	State m_state = State::Idle;
	int m_bank = 0, m_next = 0;    // the switch, and after its sequence
	double m_steps = 4;            // a quarter note's
	int64_t m_count = 0;           // the steps begun
	int64_t m_from = 0, m_end = 0; // and those before the sequence's first, this time round and the next
	bool m_line = false;           // GATE/CLK IN
	int m_for = 0, m_since = 0;    // samples since the clock or the switch last moved, and since the first step
	bool m_stopping = false;       // the note is let go
	double m_length = 0;           // the clocks that was held
	int m_late = 0, m_off = 0, m_pass = 0, m_half = 0, m_least = 0, m_even = 0;
};

} // namespace proone
