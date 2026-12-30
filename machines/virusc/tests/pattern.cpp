// The pattern the shared tests play in SYNC (tests/pattern.h): a key held in the arpeggiator with HOLD, a short sound.
#include "pattern.h"
#include "virusc/plugin/PluginProcessor.h"

#include <array>

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<VirusCProcessor &>(machine);
	p.waitForBoot();
	run(0.5);
	auto &board = p.machineForTests();
	const auto send = [&](std::initializer_list<int> bytes) {
		for (const int b : bytes)
			board.midiIn(uint8_t(b));
		run(0.05);
	};
	send({0xb0, 0x20, 2}); // C127, "- START -": a plain sound
	send({0xc0, 127});
	run(1.0);
	// page A (sound): oscillator 1 alone (two beat, and each step has its own level), the amplifier's attack, decay, sustain
	// and release, the effects' sends off; page B: the arpeggiator up, its pattern 25
	// (x..x.x...x.x.x..), HOLD, 16ths
	for (const auto &[page, number, value] : {std::array<int, 3>{0x70, 33, 0}, {0x70, 34, 0}, {0x70, 59, 0}, {0x70, 60, 30}, {0x70, 61, 0}, {0x70, 63, 20}, {0x70, 113, 0}, {0x71, 1, 1}, {0x71, 2, 24}, {0x71, 4, 1}, {0x71, 17, 3}})
		send({0xf0, 0x00, 0x20, 0x33, 0x01, 0x00, page, 0x40, number, value, 0xf7});
	send({0x90, 60, 100});
	send({0x80, 60, 0});
	run(1.0);
	Pattern pattern;
	pattern.playsOn = pattern.toBars = true;
	pattern.settles = 1.25;
	return pattern;
}
