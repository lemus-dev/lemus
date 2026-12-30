// The DAW as a square on a machine's own clock input, for one that a bare clock steps on: SYNC is a cable in ro-mono-101's
// EXT CLK IN and in se-mono-p1's GATE/CLK IN. It goes up on each line of the DAW's grid and down half a step later, and stays
// low while the DAW is stopped, so the machine goes on from the step it stopped at.
#pragma once

#include "Follow.h"

#include <cmath>

namespace lemus {

class StepClock {
public:
	// Whether it is high at `sample` of the block `f` has been given: every sample of it in order. `steps`: a quarter note's.
	bool high(Follow &f, int sample, double steps, double rate)
	{
		while (f.turns(sample)) {
			// The first edge is on the grid line the transport starts in (or jumps to), if it starts in that step's first
			// half with 5 ms of it left (the square is high then, so the machine steps at once: a host that compensates
			// latency runs the track ahead of its timeline, and a start from a bar comes a few ms past it; waiting for the
			// next line played every step a step late). Otherwise on the next line.
			const auto &s = f.now();
			if (s.came == Follow::Came::On)
				continue;
			const double at = s.in / 24.0 * steps, line = std::floor(at + 1e-6), into = at - line;
			const bool inIt = into < 0.5 && (0.5 - into) / steps >= 0.005 * rate * s.per;
			m_line = ((inIt ? line : std::ceil(at - 1e-6)) - 0.5) / steps;
			m_high = false;
		}
		// up on each line once (a DAW whose tempo changed can step back a little), down half a step later
		const double at = f.clock(f.now(), sample) / 24.0 * steps, line = std::floor(at + 1e-9);
		if (!f.playing())
			m_high = false;
		else if (at - line < 0.5 && line / steps > m_line + 1e-9 && stays(f, sample, 0.005 * rate)) {
			m_line = line / steps;
			m_high = true;
		} else if (const double since = at - m_line * steps; since >= 0.5 || (since >= 0 && at - line >= 0.5)) // (the latter: at another division since)
			m_high = false;
		return m_high;
	}

private:
	// Whether the DAW stays there for so long, as far as it is known by now: GarageBand may tell a place far off in the first
	// 3 ms after Play, and a step for those was one too many.
	static bool stays(const Follow &f, int sample, double samples)
	{
		const auto *then = f.breaks();
		return then == nullptr || f.begins(*then) - sample >= samples;
	}
	double m_line = 0; // the grid line it last went up on, in quarter notes
	bool m_high = false;
};

} // namespace lemus
