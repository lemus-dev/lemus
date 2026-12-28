// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "hr16/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<Hr16Processor &>(machine);
	const auto tap = [&](int key) {
		p.setKey(key, true);
		run(0.06);
		p.setKey(key, false);
		run(0.25);
	};
	// pattern 10 recorded from the pads: PATT, 1 0, RECORD held with PLAY, hits in its second pass of
	// 2 bars at 120 BPM, STOP
	for (const int key : {int(hr16::kPatt), int(hr16::kNum1), int(hr16::kNum0)})
		tap(key);
	p.setKey(hr16::kRecord, true);
	run(0.08);
	p.setKey(hr16::kPlay, true);
	run(0.06);
	p.setKey(hr16::kPlay, false);
	p.setKey(hr16::kRecord, false);
	double at = 0.06;
	for (const double hit : {4.03, 4.78, 5.03, 5.905, 7.03}) {
		run(hit - at);
		p.setKey(Hr16Processor::kPadBase + hr16::kKick, true, 0.9f);
		run(0.03);
		p.setKey(Hr16Processor::kPadBase + hr16::kKick, false);
		at = hit + 0.03;
	}
	run(0.4);
	tap(hr16::kStop);
	setParam(p, Hr16Processor::kSyncId, 1);
	run(1.0);
	return {8, true, true};
}
