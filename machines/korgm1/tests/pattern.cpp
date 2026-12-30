// The pattern the shared tests play in SYNC (tests/pattern.h).
#include "pattern.h"
#include "korgm1/plugin/PluginProcessor.h"

#include <algorithm>
#include <cstdlib>

// A bar of drums recorded into a song and copied through 120 bars (the memory left holds no more), all from the panel.
lemus::test::Pattern lemus::test::setUpPattern(juce::AudioProcessor &machine, const std::function<void(double)> &run)
{
	auto &p = dynamic_cast<KorgM1Processor &>(machine);
	struct Key {
		int row, col;
	};
	constexpr Key kSeq{1, 4}, kUp{2, 0}, kDown{2, 1}, kRec{3, 2}, kStart{3, 3}, kPagePlus{6, 5}, k0{4, 0}, k4{4, 4}, k5{5, 0}, k6{5, 1};
	constexpr Key A{2, 2}, B{2, 3}, C{2, 4}, D{2, 5}, F{6, 1}, G{6, 2}; // under the LCD
	const auto press = [&](std::initializer_list<Key> keys) {
		for (const auto &k : keys)
			for (const bool down : {true, false}) {
				p.setPanelKey(k.row, k.col, down);
				run(0.09);
			}
	};
	const auto value = [&](int v) { // the VALUE slider, which is read as it moves
		for (const int to : {v ^ 128, v}) {
			p.setAdc(5, uint8_t(to));
			run(0.15);
		}
	};
	press({kSeq, B, kUp, kUp, kUp, kUp, kUp, kUp, k4, B}); // song 6, empty; TRACK PARAMETER, so each start sets it anew
	value(69);                                             // I49, Drum #3
	press({k6, A});
	value(255); // pattern 99, empty: one bar, in 4 at 120
	press({kRec, kStart});
	double at = 0.09;
	for (const auto &[step, note, velocity] : {std::array{1, 36, 127}, {4, 42, 90}, {5, 38, 120}, {8, 42, 60}, {11, 36, 110}, {13, 43, 100}}) {
		run(0.1 + step * 0.125 - at);
		p.panelNote(note, velocity);
		run(0.03);
		p.panelNote(note, 0);
		at = 0.1 + step * 0.125 + 0.03;
	}
	press({kStart, k5, A, kUp, C});
	value(255);
	press({G, kPagePlus}); // the pattern copied to bar 1; MEASURE COPY
	// the measure ('M', the second on the line) or the length ('L') at the cursor
	const auto set = [&](Key field, char what, int want) {
		press({field});
		const auto now = [&] {
			const juce::String line(p.lcdLine(1));
			return line.substring((what == 'M' ? line.lastIndexOfChar(what) : line.indexOfChar(what)) + 1).getIntValue();
		};
		value(std::min(255, (want - 1) * 256 / 250));
		for (int i = 0; i < 20 && now() != want; ++i)
			press({now() < want ? kUp : kDown});
	};
	for (int bars = 1; bars < 120;) {
		const int more = std::min(bars, 120 - bars);
		set(D, 'L', more);
		set(F, 'M', bars + 1);
		press({G});
		run(0.4);
		press({D}); // ("Completed" goes)
		bars += more;
	}
	press({k0});
	setParam(p, KorgM1Processor::kSyncId, 1);
	p.timerCallback(); // (its latency, told 10 times a second)
	run(1.0);
	Pattern pattern;
	pattern.song = 4 * 120;
	return pattern;
}
