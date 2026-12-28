// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "tr808/plugin/PluginProcessor.h"
#include "tr808/core/machine.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<TR808Processor &>(machine);
	tr808::Machine m;
	std::vector<uint16_t> steps(16, 0);
	for (const int s : {0, 3, 4, 7, 10, 12, 13})
		steps[size_t(s)] = tr808::kBitRS;
	m.writePattern(0, 0, steps, 2);
	p.setRam(std::vector<uint8_t>(m.ram().begin(), m.ram().end()));
	setParam(p, TR808Processor::kModeId, 3); // MANUAL PLAY
	const auto tap = [&](int key) {
		p.setKey(key, true);
		run(0.15);
		p.setKey(key, false);
		run(0.3);
	};
	tap(TR808Processor::Step1);
	setParam(p, "sync", 1);
	run(1.0);
	return {};
}
