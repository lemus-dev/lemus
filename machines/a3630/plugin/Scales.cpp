#include "Scales.h"

#include <cmath>
#include <limits>

namespace a3630 {

namespace {

constexpr float kInf = std::numeric_limits<float>::infinity();

// A mark's value on the axis the scale runs on between marks.
float axis(Scale::Kind k, float v)
{
	switch (k) {
	case Scale::Time: return std::log(v);
	case Scale::Ratio: return std::isinf(v) ? 0.0f : 1.0f / v;
	default: return v;
	}
}
float fromAxis(Scale::Kind k, float a)
{
	switch (k) {
	case Scale::Time: return std::exp(a);
	case Scale::Ratio: return a <= 0 ? kInf : 1.0f / a;
	default: return a;
	}
}

juce::String timeText(float s)
{
	if (s < 0.995f) {
		return juce::String(s * 1000, 2) + " ms";
	}
	return juce::String(s, 2) + " s";
}

} // namespace

float Scale::valueAt(float position) const
{
	const float a = angleOf(juce::jlimit(0.0f, 1.0f, position));
	for (size_t i = 0; i + 1 < marks.size(); ++i) {
		const auto &m0 = marks[i], &m1 = marks[i + 1];
		if (a > m1.angle && i + 2 < marks.size())
			continue;
		if (kind == Gate && std::isinf(m0.value))
			return a <= m0.angle ? -kInf : std::numeric_limits<float>::quiet_NaN();
		const float t = juce::jlimit(0.0f, 1.0f, (a - m0.angle) / (m1.angle - m0.angle));
		return fromAxis(kind, axis(kind, m0.value) + t * (axis(kind, m1.value) - axis(kind, m0.value)));
	}
	return marks.back().value;
}

float Scale::positionFor(float value) const
{
	if (kind == Gate && std::isinf(value) && value < 0)
		return 0.0f;
	if (kind == Ratio && std::isinf(value))
		return positionOf(marks.back().angle);
	const size_t first = kind == Gate ? 1 : 0;
	const float v = axis(kind, value);
	for (size_t i = first; i + 1 < marks.size(); ++i) {
		const auto &m0 = marks[i], &m1 = marks[i + 1];
		const float a0 = axis(kind, m0.value), a1 = axis(kind, m1.value);
		if ((v - a0) * (v - a1) <= 0) {
			const float t = a1 != a0 ? (v - a0) / (a1 - a0) : 0.0f;
			return juce::jlimit(0.0f, 1.0f, positionOf(m0.angle + t * (m1.angle - m0.angle)));
		}
	}
	// outside the printed range: the nearer end
	const float lo = axis(kind, marks[first].value), hi = axis(kind, marks.back().value);
	return std::abs(v - lo) < std::abs(v - hi) ? positionOf(marks[first].angle) : positionOf(marks.back().angle);
}

juce::String Scale::text(float position) const
{
	const float v = valueAt(position);
	switch (kind) {
	case Db: return (v > 0.005f ? "+" : "") + juce::String(v, 2) + " dB";
	case Time: return timeText(v);
	case Ratio: return std::isinf(v) || v > 99 ? juce::String(juce::CharPointer_UTF8("\xe2\x88\x9e:1")) : juce::String(v, 2) + ":1";
	case Gate:
		if (std::isnan(v))
			return "between OFF and -45 dB";
		if (std::isinf(v))
			return "OFF";
		return juce::String(v, 2) + " dB";
	}
	return {};
}

float Scale::positionFromText(const juce::String &t) const
{
	const auto s = t.trim().toLowerCase();
	if (kind == Gate && s.startsWith("off"))
		return 0.0f;
	if (kind == Ratio && (s.startsWith("inf") || s.startsWith(juce::CharPointer_UTF8("\xe2\x88\x9e"))))
		return positionFor(kInf);
	float v = s.upToFirstOccurrenceOf(":", false, false).retainCharacters("-+.0123456789").getFloatValue();
	if (kind == Time) {
		const bool seconds = !s.contains("ms") && (s.endsWithChar('s') || s.contains(" s"));
		v = seconds ? v : v / 1000.0f;
		if (v <= 0)
			return 0.0f;
	}
	if (kind == Ratio && v < 1)
		v = 1;
	return positionFor(v);
}

const Scale &scaleFor(const juce::String &knob)
{
	// The marks as the panel prints them (docs/panel.json, "knobs"): angles from the photo's ticks.
	static const Scale threshold{Scale::Db, {{-150, -40}, {-100, -30}, {-50, -20}, {0, -10}, {50, 0}, {100, 10}, {150, 20}}};
	static const Scale ratio{Scale::Ratio, {{-150, 1}, {-50, 2}, {0, 4}, {50, 6}, {100, 10}, {150, kInf}}};
	static const Scale attack{Scale::Time, {{-150, 0.0001f}, {-80, 0.005f}, {0, 0.05f}, {80, 0.15f}, {150, 0.2f}}};
	static const Scale release{Scale::Time, {{-150, 0.05f}, {-80, 0.15f}, {0, 0.5f}, {80, 2.0f}, {150, 3.0f}}};
	static const Scale output{Scale::Db, {{-150, -20}, {-80, -10}, {0, 0}, {80, 10}, {150, 20}}};
	static const Scale gate{Scale::Gate, {{-150, -kInf}, {-95, -45}, {-35, -30}, {35, -25}, {95, -15}, {150, -10}}};
	static const Scale rate{Scale::Time, {{-150, 0.02f}, {-80, 0.1f}, {0, 0.3f}, {80, 1.5f}, {150, 2.0f}}};
	if (knob == "ratio")
		return ratio;
	if (knob == "attack")
		return attack;
	if (knob == "release")
		return release;
	if (knob == "output")
		return output;
	if (knob == "gate")
		return gate;
	if (knob == "rate")
		return rate;
	return threshold;
}

} // namespace a3630
