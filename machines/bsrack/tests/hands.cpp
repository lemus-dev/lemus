// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "bsrack/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<BassStationProcessor &>(machine);
	Hands h;
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
