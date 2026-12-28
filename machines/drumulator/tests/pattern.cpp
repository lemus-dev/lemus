// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "drumulator/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<DrumulatorProcessor &>(machine);
	const auto tap = [&](int key, double hold, double after) {
		p.setKey(key, true);
		run(hold);
		p.setKey(key, false);
		run(after);
	};
	// a segment recorded from the pads on its own clock (DELETE/RECORD held with RUN/STOP)
	tap(drumulator::kSongSegment, 0.08, 0.3);
	p.setKey(drumulator::kDeleteRecord, true);
	run(0.1);
	tap(drumulator::kRunStop, 0.08, 0.2);
	p.setKey(drumulator::kDeleteRecord, false);
	for (const double after : {0.2, 0.7, 0.2, 0.45})
		tap(drumulator::kPlayA, 0.05, after);
	tap(drumulator::kRunStop, 0.08, 0.3);
	setParam(p, DrumulatorProcessor::kSyncId, 1);
	tap(drumulator::kExtClock, 0.08, 0.3);
	tap(drumulator::kRunStop, 0.08, 0.3);
	return {8, false}; // CLK/CASS IN is a bare clock
}
