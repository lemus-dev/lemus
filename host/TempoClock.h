// The DAW's tempo as MIDI clock, for an effect whose delay keeps time by it: an even clock, whatever the DAW is doing, so
// the delay never moves but with the tempo. (A machine that has to be in step with the DAW: TempoSync.h.)
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>

namespace lemus {

class TempoClock {
public:
	void prepare(double rate)
	{
		if (rate != m_rate)
			m_bpm = m_next = 0; // starts afresh, as at another tempo
		m_rate = std::max(1.0, rate);
	}
	// Once a block, first. True: at another tempo than the last one. (The shell leaves out tempos that make no sense.)
	bool block(juce::AudioPlayHead *head, int n, bool follows)
	{
		m_next = std::max(0.0, m_next - m_length);
		m_length = std::max(0, n);
		double bpm = 0;
		if (follows && head != nullptr)
			if (const auto pos = head->getPosition())
				bpm = std::max(0.0, pos->getBpm().orFallback(0.0));
		const bool other = bpm > 0 && std::abs(bpm - m_bpm) > 1e-4 * bpm;
		if (other || bpm <= 0)
			m_bpm = bpm;
		return other;
	}
	bool runs() const { return m_bpm > 0; }
	// The sample the next clock goes out at; the block's length if that is after it.
	int next() const { return m_bpm > 0 ? int(std::min(double(m_length), std::ceil(m_next))) : m_length; }
	// It went out.
	void sent() { m_next += m_rate * 60 / m_bpm / 24; }

private:
	double m_rate = 44100;
	double m_bpm = 0; // 0: no clock
	double m_next = 0; // samples from the block's start
	int m_length = 0;  // this block's
};

} // namespace lemus
