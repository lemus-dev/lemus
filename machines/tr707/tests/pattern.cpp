// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "tr707/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<TR707Processor &>(machine);
	const auto tap = [&](int key) {
		p.setKey(key, true);
		run(0.1);
		p.setKey(key, false);
		run(0.4);
	};
	tap(tr707::kPattern); // one of the factory's
	tap(tr707::kPad1);
	setParam(p, TR707Processor::kSyncId, 1);
	run(2.5); // the plugin sets the unit to S-M with its keys
	return {4, true, true};
}
