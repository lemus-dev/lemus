// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "xpander/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<XpanderProcessor &>(machine);
	Hands h;
	auto tap = [&p](int column, int row, const auto &run) {
		p.setSwitch(column, row, true);
		run(0.1, {});
		p.setSwitch(column, row, false);
		run(0.3, {});
	};
	h.cable = [&p, tap](const auto &run) {
		tap(2, 1, run); // MULTI
		tap(3, 7, run); // its PAN page
		p.turnEncoder(0, 40); // voice 1 to the end: DIR, its own output
		run(0.3, {});
		return 1;
	};
	h.send = [tap](const auto &run) {
		tap(0, 1, run); // the keypad: 1, 2
		tap(0, 2, run); // sends the program change
	};
	h.power = [&p](bool on) { p.setPowered(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
