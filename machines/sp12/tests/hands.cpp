// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "sp12/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<SP12Processor &>(machine);
	Hands h;
	h.cable = [&p](const auto &) {
		p.setCable(0, true); // channel 1
		return 1;
	};
	h.send = [&p](const auto &run) { // a pad
		p.setPad(0, true, 1.0f);
		run(0.1, {});
		p.setPad(0, false, 0.0f);
		run(0.5, {});
	};
	h.power = [&p](bool on) { p.setPowered(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi, false); };
	return h;
}
