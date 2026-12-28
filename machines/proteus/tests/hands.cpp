// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "proteus/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<ProteusProcessor &>(machine);
	const auto send = [](std::initializer_list<uint8_t> bytes, const auto &run) {
		juce::MidiBuffer midi;
		midi.addEvent(bytes.begin(), int(bytes.size()), 0);
		run(0.5, midi);
	};
	Hands h;
	h.cable = [send](const auto &run) {
		send({0xf0, 0x18, 0x04, 0x00, 0x03, 0x7e, 0x00, 0x01, 0x00, 0xf7}, run); // the preset's parameter 126, its output: Sub 1
		return 1;
	};
	h.send = [send](const auto &run) { send({0xf0, 0x18, 0x04, 0x00, 0x00, 0x00, 0x00, 0xf7}, run); }; // preset 0 asked for
	h.power = [&p](bool on) { p.setPower(on); };
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
