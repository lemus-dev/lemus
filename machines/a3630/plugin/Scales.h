// What each knob's printed scale reads at a pointer angle: the legend's marks (docs/panel.json) with
// the values between two marks interpolated the way the scale runs (dB linearly, times on a log scale,
// ratios as 1/ratio). Where a stretch of the scale carries no number on one side (the gate's OFF to
// -45), the text says so rather than invent one.
#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace a3630 {

struct Scale {
	enum Kind { Db, Time, Ratio, Gate };
	struct Mark {
		float angle; // degrees from 12 o'clock, clockwise
		float value; // dB, seconds, ratio (inf for the last) or dB (the gate's OFF: -inf)
	};
	Kind kind;
	std::vector<Mark> marks;

	static constexpr float kMinDeg = -150.0f, kMaxDeg = 150.0f;
	static float angleOf(float position) { return kMinDeg + (kMaxDeg - kMinDeg) * position; }
	static float positionOf(float angle) { return (angle - kMinDeg) / (kMaxDeg - kMinDeg); }

	// The scale's reading at a knob position (0-1); nullopt-like NaN where it has no number.
	float valueAt(float position) const;
	// The knob position the scale reads `value` at (the nearest end outside it).
	float positionFor(float value) const;
	juce::String text(float position) const;
	// Parses typed text ("-12", "-12 dB", "5ms", "1.5 s", "4:1", "inf", "off").
	float positionFromText(const juce::String &t) const;
};

// The fourteen knobs' scales, by name: threshold, ratio, attack, release, output, gate, rate.
const Scale &scaleFor(const juce::String &knob);

} // namespace a3630
