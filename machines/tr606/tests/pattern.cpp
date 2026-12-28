// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "tr606/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<TR606Processor &>(machine);
	using P = TR606Processor;
	const auto tap = [&](int key) {
		p.setKey(key, true);
		run(0.13);
		p.setKey(key, false);
		run(0.13);
	};
	// the owner's manual's way: PATTERN WRITE, pattern 1 cleared, RUN, the steps, PATTERN PLAY
	setParam(p, P::kModeId, 3);
	run(0.2);
	tap(P::Step1);
	p.setKey(P::Step1, true);
	run(0.1);
	tap(P::Clear);
	p.setKey(P::Step1, false);
	run(0.2);
	tap(P::RunStop);
	setParam(p, P::kScaleId, 0);
	tap(P::Function);
	p.setKey(P::Function, true);
	run(0.1);
	tap(P::Step1 + 15);
	p.setKey(P::Function, false);
	run(0.2);
	setParam(p, P::kInstrumentId, 1); // BASS DRUM
	run(0.1);
	for (const int step : {1, 7, 8, 11})
		tap(P::Step1 + step - 1);
	setParam(p, P::kInstrumentId, 2); // SNARE DRUM
	run(0.1);
	for (const int step : {5, 13, 14})
		tap(P::Step1 + step - 1);
	tap(P::RunStop);
	run(0.3);
	setParam(p, P::kModeId, 2);
	run(0.2);
	tap(P::Step1);
	setParam(p, "sync", 1);
	run(1.0);
	return {};
}
