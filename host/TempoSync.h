// The DAW as MIDI clock, for a machine whose arpeggiator, LFOs or delay keep time by it: it has no pattern to start (one
// that has: MidiClock.h). At Play it gets a Start for the 16th the DAW is in, at once and ahead of the DAW's notes there;
// the clocks since follow, so the next step is on the DAW's grid. Where that was inside a bar, another goes out on the next
// bar line. Round a loop or over a jump of whole bars the clocks just go on; any other is as Play is. (A new time
// signature isn't: as from any sequencer.)
//
// While the DAW is stopped it gets a few clocks whenever the DAW's tempo is new, so it knows the tempo before Play.
//
// An effect that only sets its delay by the tempo needs none of this: TempoClock.h.
#pragma once

#include "Follow.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

namespace lemus {

class TempoSync {
public:
	struct Times {
		double late = 0; // seconds the clocks go after the DAW, for a step's notes to be there before it
		int learn = 0;   // clocks the firmware needs to take a tempo (0: none while the DAW is stopped)
	};
	void prepare(double rate, const Times &t)
	{
		if (rate != m_rate) // (at the same one, while it plays, it goes on)
			m_waiting = 0;
		m_rate = std::max(1.0, rate);
		m_late = int64_t(std::llround(t.late * m_rate));
		m_learn = t.learn;
		m_follow.prepare(m_rate);
	}
	// The machine was switched on or loaded: it knows no tempo.
	void restart()
	{
		m_follow.restart();
		m_started = m_first = m_toBar = false;
		m_waiting = 0;
		m_learned = 0;
		m_pause = 0;
	}
	// Once a block, first, as Follow's.
	void block(juce::AudioPlayHead *head, int n, bool follows, bool renders)
	{
		m_follow.block(head, n, follows, renders);
		if (!follows) // (another clock may drive it now)
			m_learned = 0, m_pause = 0;
	}

	// Once a sample, before the DAW's notes there: sends what goes out at sample i. True: a Start and its clock.
	template <typename Send>
	bool next(int i, Send &&send)
	{
		using Came = Follow::Came;
		++m_time;
		bool starts = false;
		while (m_follow.turns(i)) {
			const auto &s = m_follow.now();
			if (!s.playing) {
				if (std::exchange(m_started, false))
					send(uint8_t(0xfc));
				m_waiting = 0, m_pause = 0;
				starts = m_first = false;
			} else if (s.came != Came::On) {
				const double bars = std::round(s.moved / double(length(s.bars))) * double(length(s.bars));
				if (s.came == Came::Play || std::abs(s.moved - bars) > 0.1) {
					m_next = 6 * int64_t(std::ceil((s.in - BarLine::kLate - 1e-6) / 6)); // the 16th it is in, or within a clock of
					starts = true;
				} else
					m_next += std::llround(bars);
			}
		}
		const auto &now = m_follow.now();
		if (!now.playing) {
			learn(send);
			return false;
		}
		const auto at = int64_t(std::floor(m_follow.clock(now, i) + 1e-6));
		starts = starts || (m_toBar && m_next <= at && onBar(m_next, now.bars));
		if (starts) {
			m_waiting = 0;
			// it is on its first step's clock already: GarageBand's place may be far off in the first block after Play, and a
			// Start that soon after another leaves the Virus C up to a clock late for good
			const bool again = !std::exchange(m_first, true);
			if (again) {
				send(uint8_t(0xfa));
				clock(send);
			}
			m_started = true;
			m_toBar = !onBar(m_next, now.bars);
			++m_next;
			return again;
		}
		for (m_next = std::max(m_next, at - 5); m_next <= at && !(m_toBar && onBar(m_next, now.bars)); ++m_next) // (one at a time, at any tempo that is one)
			if (m_waiting < int(m_due.size()))
				m_due[size_t(m_waiting++)] = m_time + m_late;
		int sent = 0;
		for (; sent < m_waiting && m_due[size_t(sent)] <= m_time; ++sent) {
			m_first = false;
			clock(send);
		}
		if (sent > 0)
			std::move(m_due.begin() + sent, m_due.begin() + m_waiting, m_due.begin());
		m_waiting -= sent;
		return false;
	}
	bool playing() const { return m_follow.playing(); }

private:
	template <typename Send>
	void clock(Send &&send)
	{
		if (const double bpm = m_follow.bpm(0); !same(bpm))
			m_tempo = bpm, m_learned = 0;
		m_learned = std::min(m_learned + 1, m_learn);
		send(uint8_t(0xf8));
	}
	template <typename Send>
	void learn(Send &&send) // the DAW is stopped
	{
		const double bpm = m_follow.bpm(0);
		if (m_learn == 0 || bpm <= 0 || (m_learned >= m_learn && same(bpm)) || --m_pause > 0)
			return;
		m_pause = m_rate * 60 / bpm / 24;
		clock(send);
	}
	bool same(double bpm) const { return std::abs(bpm - m_tempo) <= 1e-4 * m_tempo; }
	static int64_t length(const BarLine &bars) { return std::max(int64_t(1), int64_t(std::llround(bars.length))); }
	static bool onBar(int64_t clock, const BarLine &bars) { return (clock - std::llround(bars.line)) % length(bars) == 0; }

	Follow m_follow;
	double m_rate = 44100;
	int64_t m_late = 0;     // samples
	int64_t m_time = 0;     // samples since it was made
	int64_t m_next = 0;     // the DAW's next clock
	std::array<int64_t, 64> m_due{}; // when those it has passed go out,
	int m_waiting = 0;      // and how many there are
	bool m_started = false; // a Start went out since the last Stop
	bool m_first = false;   // and no clock since but its own
	bool m_toBar = false;   // the next bar line needs another
	int m_learn = 0;
	double m_tempo = 0;  // the tempo it had its last clocks at,
	int m_learned = 0;   // how many of them, up to m_learn,
	double m_pause = 0;  // and the samples to the next, while the DAW is stopped
};

} // namespace lemus
