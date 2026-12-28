// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "ry30/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<RY30Processor &>(machine);
	Hands h;
	h.cable = [&p](const auto &run) { // VOICE EDIT's page 12, pad I's voice (note 37): OUTPUT = ST&INDV1
		for (const int key : {int(ry30::kVoiceEdit), int(ry30::kPage), int(ry30::kNum1), int(ry30::kNum2), int(ry30::kEnter), RY30Processor::kPadBase + ry30::kPadI, int(ry30::kInc), int(ry30::kExit)}) {
			p.setKey(key, true);
			run(0.1, {});
			p.setKey(key, false);
			run(0.3, {});
		}
		return 1;
	};
	h.power = [&p](bool on) { p.setPowered(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
