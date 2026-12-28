// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "sp12/plugin/PluginProcessor.h"

lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<SP12Processor &>(machine);
	*p.params().getRawParameterValue("metronome") = 0.0f; // METRONOME VOLUME down: only the drum's hits are timed
	// segment 1 recorded from the pads on its own clock at 120 BPM (owner's manual 2F): SONG/SEGMENT,
	// RECORD held with RUN/STOP; it starts about 90 ms after the press and is 2 bars long
	const auto tap = [&](int key, double hold, double after) {
		p.setKey(key, true);
		run(hold);
		p.setKey(key, false);
		run(after);
	};
	constexpr int kSongSegment = 23, kRecord = 14, kRunStop = 9;
	tap(kSongSegment, 0.15, 0.6);
	p.setKey(kRecord, true);
	run(0.1);
	tap(kRunStop, 0.12, 0.05);
	p.setKey(kRecord, false);
	run(4.09 - 0.17);
	double at = 0;
	for (const double hit : {0.0, 0.75, 1.0, 1.875, 3.0}) {
		run(hit - at);
		p.setPad(0, true, 1.0f);
		run(0.1);
		p.setPad(0, false, 0.0f);
		at = hit + 0.1;
	}
	run(0.4);
	tap(kRunStop, 0.12, 0.5);
	p.setSync(true);
	run(3.0); // the plugin sets the unit to MIDI sync with its keys
	return {8, true, true};
}
