// What a machine with SYNC gives the shared tests (tests/plugin.cpp, testSync): a pattern for the DAW
// to play. Its machines/<id>/tests/pattern.cpp puts one in as an owner does, from the panel.
#pragma once

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>

namespace lemus::test {

struct Pattern {
	double beats = 4;     // its length; a loop of 2 bars holds it a whole number of times
	bool restarts = true; // Play starts it from its step 1 (false: a bare clock input, which only steps it on)
	bool onBars = false;  // and only on a bar line: Play inside a bar waits for the next
	bool playsOn = false; // the DAW's Stop doesn't stop it (an arpeggiator on HOLD)
	double settles = 0;   // beats it takes to a new tempo: its steps may be off so long
	bool toBars = false;  // started inside a bar, it starts again on the next bar line (host/TempoSync.h)
	double song = 0;      // beats of a song it is all through: its steps follow the DAW's place (a Song Position), and nothing starts past its end
};

// Leaves SYNC on and the pattern waiting for the DAW, which is stopped; run(seconds) lets time pass.
// Doesn't touch the unit's own sync setting: turning SYNC on has to be enough.
// The pattern needs rests in it: a step early or late has to sound different.
Pattern setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run);

inline void setParam(juce::AudioProcessor &p, const char *id, float v)
{
	for (auto *q : p.getParameters())
		if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r != nullptr && r->getParameterID() == id)
			r->setValueNotifyingHost(r->convertTo0to1(v));
}

} // namespace lemus::test
