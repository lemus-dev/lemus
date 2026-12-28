// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "tr707/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<TR707Processor &>(machine);
	Hands h;
	h.cable = [&p](const auto &) {
		p.setCable(tr707::kChBass, true);
		return 1 + int(tr707::kChBass);
	};
	h.power = [&p](bool on) { p.setPowered(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi, 0); };
	return h;
}
