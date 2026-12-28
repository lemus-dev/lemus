// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "ry30/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<RY30Processor &>(machine);
	const auto tap = [&](int key) {
		p.setKey(key, true);
		run(0.08);
		p.setKey(key, false);
		run(0.3);
	};
	// preset pattern 100
	for (const int key : {int(ry30::kPattern), int(ry30::kNum1), int(ry30::kNum0), int(ry30::kNum0)})
		tap(key);
	setParam(p, RY30Processor::kSyncId, 1);
	run(1.0);
	return {4, true, true};
}
