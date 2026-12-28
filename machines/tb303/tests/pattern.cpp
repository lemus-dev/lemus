// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "tb303/plugin/PluginProcessor.h"
#include "tb303/core/patterns.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<TB303Processor &>(machine);
	p.writePattern(0, 0, 0, tb303::parsePattern("C C# - D# - - F# G - A - - C2 - - Du"));
	setParam(p, "sync", 1);
	run(1.0);
	return {};
}
