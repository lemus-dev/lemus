// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "tr909/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<TR909Processor &>(machine);
	Hands h;
	h.cable = [&p](const auto &) {
		p.setCable(tr909::Voice::BD, true);
		return 1;
	};
	h.power = [&p](bool on) { p.setPower(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
