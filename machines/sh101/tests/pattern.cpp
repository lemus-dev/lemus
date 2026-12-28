// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "sh101/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<SH101Processor &>(machine);
	using Button = sh101::Machine::Button;
	const auto tap = [&](Button b) {
		p.setButton(b, true);
		run(0.06);
		p.setButton(b, false);
		run(0.1);
	};
	tap(Button::Load);
	for (const int key : {7, -1, 11, 14, -1, -1, 19, -1}) { // -1 a rest (KEY TRANSPOSE)
		if (key < 0) {
			tap(Button::KeyTranspose);
			continue;
		}
		p.setKey(key, true);
		run(0.06);
		p.setKey(key, false);
		run(0.1);
	}
	tap(Button::Load);
	setParam(p, "sync", 1);
	run(0.1);
	tap(Button::Play);
	run(0.5);
	// SYNC is a cable in EXT CLK IN: like the unit, it goes on from the step it stopped at
	return {2, false};
}
