// What only a hand does on a unit, and nothing in the DAW: for the shared tests (tests/plugin.cpp), from the
// machine's machines/<id>/tests/hands.cpp. What a machine doesn't have stays empty.
#pragma once

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>

namespace lemus::test {

// Lets the unit run for so many seconds, `midi` into it at the start.
using Run = std::function<void(double seconds, const juce::MidiBuffer &midi)>;

struct Hands {
	// Sends what MIDI notes play to one of its own outputs, where nothing comes out until a cable is patched or
	// a voice is assigned to it: that output's bus.
	std::function<int(const Run &run)> cable;
	// Makes the unit send at its MIDI OUT, where the shared tests don't already.
	std::function<void(const Run &run)> send;
	// Its POWER switch.
	std::function<void(bool on)> power;
	// What the unit's MIDI OUT sends, byte by byte, into the machine's own path to the DAW (a unit with MIDI OUT).
	std::function<void(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)> midiOut;
	// Not a hand's: its DSP's code is compiled as it first runs, which takes memory.
	bool compiles = false;
};

Hands handsOn(juce::AudioProcessor &machine);

} // namespace lemus::test
