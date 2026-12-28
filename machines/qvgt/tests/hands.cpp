// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "qvgt/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<QVGTProcessor &>(machine);
	Hands h;
	h.power = [&p](bool on) { p.setPowered(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
