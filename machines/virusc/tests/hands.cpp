// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "virusc/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<VirusCProcessor &>(machine);
	Hands h;
	h.cable = [](const auto &run) { // SECOND OUTPUT to OUT 2 L+R (page C 45 = 5), all of it (page B 58 = 127)
		for (const auto &[page, number, value] : {std::array<uint8_t, 3>{0x72, 45, 5}, {0x71, 58, 127}}) {
			const uint8_t bytes[] = {0xf0, 0x00, 0x20, 0x33, 0x01, 0x10, page, uint8_t(page == 0x71 ? 0x40 : 0), number, value, 0xf7};
			juce::MidiBuffer midi;
			midi.addEvent(bytes, int(sizeof bytes), 0);
			run(0.3, midi);
		}
		return 1;
	};
	h.power = [&p](bool on) { p.setPowered(on); };
	h.compiles = true;
	h.midiOut = [&p](const uint8_t *bytes, size_t count, juce::MidiBuffer &midi) { p.midiOutBytes(bytes, count, midi); };
	return h;
}
