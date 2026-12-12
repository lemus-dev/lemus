// The Vortex's board driven as a person at the panel would: buttons pressed for a moment, knobs
// turned a detent at a time, the two digits and the LEDs read as the eye sees them. No JUCE.
#pragma once

#include "vortex/core/board.h"

#include <cstdio>
#include <string>

namespace vortex::checks {

struct Panel {
	Board &b;
	float seg[2][8]{}, lamp[Board::kLampCount]{};

	explicit Panel(Board &board) : b(board) {}

	void run(double seconds) { b.runSilent(int(seconds * kSampleRate)); }

	// Runs `seconds` and reads what was lit over them.
	void look(double seconds = 0.2)
	{
		b.takeLit(seg, lamp);
		run(seconds);
		b.takeLit(seg, lamp);
	}

	void press(Board::Switch s, double hold = 0.15, double after = 0.3)
	{
		b.setSwitch(s, true);
		run(hold);
		b.setSwitch(s, false);
		run(after);
	}

	// The knob to detent d (0-15), one detent every 30 ms the short way round.
	void turnTo(Board::Knob k, int d)
	{
		int at = b.knob(k);
		while (at != (d & 15)) {
			const int up = ((d - at) % 16 + 16) % 16;
			at = (at + (up <= 8 ? 1 : 15)) & 15;
			b.setKnob(k, at);
			run(0.03);
		}
		run(0.2);
	}
	void turn(Board::Knob k, int detents)
	{
		for (int i = 0; i < (detents < 0 ? -detents : detents); ++i) {
			b.setKnob(k, (b.knob(k) + (detents > 0 ? 1 : 15)) & 15);
			run(0.03);
		}
		run(0.2);
	}

	static char glyph(int m)
	{
		static const struct {
			int mask;
			char c;
		} table[] = {{0x3f, '0'}, {0x06, '1'}, {0x5b, '2'}, {0x4f, '3'}, {0x66, '4'}, {0x6d, '5'}, {0x7d, '6'},
		             {0x07, '7'}, {0x7f, '8'}, {0x6f, '9'}, {0x67, '9'}, {0x77, 'A'}, {0x7c, 'b'}, {0x39, 'C'},
		             {0x5e, 'd'}, {0x79, 'E'}, {0x71, 'F'}, {0x00, ' '}, {0x40, '-'}, {0x76, 'H'}, {0x38, 'L'},
		             {0x73, 'P'}, {0x50, 'r'}, {0x54, 'n'}, {0x5c, 'o'}, {0x1c, 'u'}, {0x3e, 'U'}, {0x6e, 'y'},
		             {0x31, 'T'}, {0x58, 'c'}, {0x74, 'h'}, {0x78, 't'}, {0x08, '_'}, {0x01, '~'}};
		for (const auto &t : table)
			if (t.mask == m) return t.c;
		return '?';
	}
	// The digits as lit over the last look() (a segment lit at least `min` of the time), and the
	// LSD's dot as a trailing '.'.
	std::string digits(float min = 0.1f) const
	{
		std::string s;
		for (int d = 0; d < 2; ++d) {
			int m = 0;
			for (int k = 0; k < 7; ++k)
				if (seg[d][k] > min) m |= 1 << k;
			s += glyph(m);
		}
		if (seg[1][7] > min) s += '.';
		return s;
	}
	bool lit(Board::Lamp l, float min = 0.1f) const { return lamp[l] > min; }
	std::string lamps() const
	{
		static const char *names[] = {"A", "B", "VALUE", "REG", "PEDAL", "LVL", "OVL"};
		std::string s;
		for (int i = 0; i < Board::kLampCount; ++i)
			if (lamp[i] > 0.1f) s += std::string(s.empty() ? "" : " ") + names[i];
		return s.empty() ? "-" : s;
	}
};

} // namespace vortex::checks
