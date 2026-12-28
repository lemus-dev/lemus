// The DAW as DIN sync, for a machine whose firmware follows that: a RUN line and a clock of 24 a quarter note, high for
// the first half of each. Play starts the pattern on the 16th the DAW is in, the clocks since that began sent as fast
// as the firmware takes them, so the next step is on the DAW's grid. Asked once a sample.
#pragma once

#include "Follow.h"

#include <cstdint>
#include <utility>

namespace lemus {

class DinClock {
public:
	// What the firmware needs, in samples.
	struct Times {
		int low = 0;          // RUN low before it goes up again, for it to see the stop
		int first = 0;        // from RUN up to the first clock
		int half = 0;         // least for the clock to stay high, or low
		bool restarts = true; // a jump off the 16ths starts the pattern again (else it goes on, on the new place's 16ths)
	};

	// The lines at sample `i` of this block. `lowFor`: how long RUN has been low. `ready`: the machine takes a start.
	void next(Follow &follow, int i, const Times &t, int lowFor = 1 << 20, bool ready = true)
	{
		m_for = std::min(m_for + 1, 1 << 20);
		while (follow.turns(i)) {
			const auto &s = follow.now();
			if (!s.playing)
				stop();
			else if (s.came == Follow::Came::Play)
				start(std::max(1, t.low) - lowFor);
			else if (s.came != Follow::Came::On) {
				if (s.whole())
					m_next += 6 * std::llround(s.moved / 6);
				else if (t.restarts)
					start(t.low);
				else { // as many clocks as bring it to the same place in the 16th, or, one ahead, a wait
					const int64_t to = int64_t(std::floor(follow.clock(s, i))) + 1, owed = ((to - m_next) % 6 + 6) % 6;
					m_next = to - (owed == 5 ? -1 : owed);
				}
			}
		}
		if (!follow.now().playing)
			return;
		const double phase = follow.clock(follow.now(), i);
		const auto clock = int64_t(std::floor(phase)); // the DAW's now
		if (!m_run) {
			if (!ready)
				return;
			if (m_low > 0) {
				--m_low;
				return;
			}
			m_run = true;
			m_since = 0;
		}
		if (!m_going) { // the first clock: that of the 16th the DAW is in, unless it is in its last clock
			const int64_t into = (clock % 6 + 6) % 6;
			if (m_since++ < t.first || into >= int64_t(BarLine::kLate))
				return;
			m_going = true;
			m_next = clock - into;
		}
		// each of the DAW's clocks once: up at its own time, or once the line has been low long enough, and down with the
		// DAW's, or sooner for the next
		if (m_line ? m_for >= t.half && (phase - std::floor(phase) >= 0.5 || clock != m_next - 1) : m_for >= t.half && m_next <= clock) {
			m_line = !m_line;
			m_for = 0;
			m_next += m_line ? 1 : 0;
		}
	}
	bool run() const { return m_run; }
	bool clock() const { return m_line; }
	void stop()
	{
		m_run = m_going = false;
		if (std::exchange(m_line, false))
			m_for = 0;
	}

private:
	void start(int low)
	{
		stop();
		m_low = std::max(0, low);
	}
	bool m_run = false, m_line = false;
	bool m_going = false;   // the first clock has come
	int m_low = 0;          // samples RUN stays low yet
	int m_since = 0;        // since it went up
	int m_for = 1 << 20;    // since the clock's last edge
	int64_t m_next = 0;     // the next clock to send
};

} // namespace lemus
