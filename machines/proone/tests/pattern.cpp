// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "proone/plugin/PluginProcessor.h"

// Two beats of 16ths recorded into SEQ 1 from the panel, as the owner's manual has it (2-10).
lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<ProOneProcessor &>(machine);
	const auto turn = [&](const char *id, float to) {
		setParam(p, id, to);
		run(0.05);
	};
	turn("record", 1);
	turn("seq", 0); // SEQ 1
	for (const int key : {12, -1, 19, 24, -1, -1, 15, -1}) { // -1 a rest: RECORD flicked to PLAY and back
		if (key < 0) {
			turn("record", 0);
			turn("record", 1);
			continue;
		}
		p.setKey(key, true);
		run(0.05);
		p.setKey(key, false);
		run(0.05);
	}
	turn("seq", 1); // off
	turn("record", 0);
	turn("sync", 1);
	turn("seq", 0);
	run(0.5);
	// SYNC is a cable in GATE/CLK IN: like the unit, it goes on from the step it stopped at
	return {2, false};
}
