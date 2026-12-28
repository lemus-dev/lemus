// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "tr909/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<TR909Processor &>(machine);
	using Key = TR909Processor::Key;
	const auto tap = [&](Key key) {
		p.setKey(key, true);
		run(0.06);
		p.setKey(key, false);
		run(0.3);
	};
	tap(Key::Pattern1); // one of the factory's
	tap(Key::Step1);
	setParam(p, "sync", 1);
	run(1.0);
	return {4, true, true};
}
