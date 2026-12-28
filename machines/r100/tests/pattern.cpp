// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "r100/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<R100Processor &>(machine);
	// the R-100 comes up on pattern 00, one of the factory's
	setParam(p, R100Processor::kSyncId, 1);
	run(1.0);
	return {4, true, true};
}
