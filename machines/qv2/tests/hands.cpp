// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "qv2/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<QV2Processor &>(machine);
	Hands h;
	h.send = [](const auto &run) { // a program's dump asked for
		const uint8_t request[] = {0xf0, 0x00, 0x00, 0x0e, 0x0f, 0x03, 0x00, 0xf7};
		juce::MidiBuffer midi;
		midi.addEvent(request, int(sizeof request), 0);
		run(1.0, midi);
	};
	h.power = [&p](bool on) { p.setPowered(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
