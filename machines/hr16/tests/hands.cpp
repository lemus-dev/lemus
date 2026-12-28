// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "hr16/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<Hr16Processor &>(machine);
	Hands h;
	h.cable = [&p](const auto &run) {
		for (const int key : {int(hr16::kMix), Hr16Processor::kPadBase + int(hr16::kSnare), int(hr16::kNum2), int(hr16::kMix)}) // SNARE OUTPUT 2
			for (const bool down : {true, false}) {
				p.setKey(key, down);
				run(0.1, {});
			}
		return 1;
	};
	h.power = [&p](bool on) { p.setPowered(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
