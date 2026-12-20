#pragma once

#include <algorithm>

// POWER SW is ganged with VOLUME and clicks at its OFF end. A drag or the wheel rests there until it
// has been pulled `slack` further, either way, as the real switch holds the knob.
struct PowerSwitch {
	static constexpr float kOnFrom = 0.005f; // VOLUME (0-1) under this is off
	static constexpr float kRest = 0.0055f;  // as low as it turns while on

	// Where VOLUME goes when it is turned from `now` to `to`. `clicked`: the switch went over, and the
	// turn goes on from the value returned.
	static float turn(float now, float to, float slack, bool &clicked)
	{
		const bool on = now >= kOnFrom;
		clicked = on ? to <= kRest - slack : to >= slack;
		if (clicked)
			return on ? 0.0f : kRest;
		return on ? std::max(to, kRest) : 0.0f;
	}
};
