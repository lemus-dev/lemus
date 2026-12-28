// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "korgm1/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<KorgM1Processor &>(machine);
	const auto press = [&p](int row, int col, const auto &run) {
		for (const bool down : {true, false}) {
			p.setPanelKey(row, col, down);
			run(0.15, {});
		}
	};
	Hands h;
	h.cable = [press](const auto &run) {
		press(0, 4, run); // COMBI: the first of Korg's plays two of its sounds on 3 and 4
		return 1;
	};
	h.send = [press](const auto &run) { // the pad: 2, 7
		press(4, 2, run);
		press(5, 2, run);
	};
	h.power = [&p](bool on) { p.setPower(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
