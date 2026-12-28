// The DAW's bar lines and its loop, in MIDI clocks, 24 a quarter note: where a machine that can only play a pattern
// from its step 1 (MIDI Start) starts it. Started inside a bar it would run off the DAW's bars until the next Play.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace lemus {

struct BarLine {
	// Clocks past a bar line, or a 16th, that a start still starts on it, the clocks since sent at once: a DAW that
	// makes up for latency runs the track ahead of its timeline, so a start from a bar comes a little past it.
	static constexpr double kLate = 5;
	static constexpr double kRounding = 0.01; // clocks a DAW's loop end may be off by, rounded to a sample
	static constexpr double kFar = 1e9;       // quarter notes: no DAW is that far

	double line = 0, length = 96; // a bar line, and the bars' length
	double loopStart = 0;
	std::optional<double> loopEnd; // none: it isn't looping, or doesn't tell where

	// (a host that doesn't tell its bars: 4/4 from the top)
	static BarLine of(const juce::AudioPlayHead::PositionInfo &pos)
	{
		BarLine b;
		if (const auto ts = pos.getTimeSignature(); ts && ts->numerator > 0 && ts->denominator > 0)
			b.length = 96.0 * ts->numerator / ts->denominator;
		if (const auto at = pos.getPpqPositionOfLastBarStart(); at && std::abs(*at) < kFar)
			b.line = *at * 24.0;
		if (const auto loop = pos.getLoopPoints(); loop && pos.getIsLooping() && loop->ppqEnd > loop->ppqStart + 1.0 / 24 && loop->ppqStart > -kFar && loop->ppqEnd < kFar) {
			b.loopStart = loop->ppqStart * 24.0;
			b.loopEnd = loop->ppqEnd * 24.0;
		}
		return b;
	}

	// The same bars, whichever of their lines was told, and the same loop.
	bool same(const BarLine &b) const
	{
		const double off = (b.line - line) / length;
		return b.length == length && std::abs(off - std::round(off)) * length < kRounding && b.loopEnd == loopEnd && (!loopEnd || b.loopStart == loopStart);
	}

	// The bar line for a DAW that comes in at `clock`: the one it has just passed (up to `late` clocks), or the next. In a
	// loop that ends before that, it is the loop's end or past it: the wrap comes first, and the machine asks again there.
	// None in a loop with no bar line in it: waiting for one that never comes, the pattern would never play.
	std::optional<double> next(double clock, double late = kLate) const
	{
		const auto from = [&](double at, double by) { // (to a clock: where the start goes, and so where it has to be before the loop's end)
			by = std::min(by, 0.9 * length);          // (bars shorter than that, 1/32: a bar line is its own)
			return std::round(line + std::ceil((at - by + 1e-6 - line) / length) * length);
		};
		const double bar = from(clock, late);
		if (loopEnd && clock < *loopEnd && bar > *loopEnd - kRounding && from(loopStart, kLate) > *loopEnd - kRounding)
			return {};
		return bar;
	}
};

} // namespace lemus
