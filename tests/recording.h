// What a DAW told a plugin, block by block, recorded in the DAW itself (tests/daws): the tests play it to every machine that
// follows the DAW. A line is a block: samples, quarter notes, playing, offline, looping, tempo, time signature, last bar
// line, loop from, loop to ("-": not told). "+ 340 8.0123": then 340 more of the same samples and as told, the first
// from there and played straight on. "@ 44100 15360": the sample rate, and that the DAW rounds its place to 1/15360 of a quarter note.
// In notes/ a block ends with the MIDI messages it brought, "M136,144,25,100": the sample, then the message.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace lemus::test {

struct Recording {
	struct Block {
		int n = 0;
		double ppq = 0;
		bool playing = false, offline = false, looping = false;
		double bpm = 120;
		int num = 4, den = 4;
		double bar = 0;
		std::optional<double> from, to; // its loop
		std::vector<std::pair<int, juce::MidiMessage>> midi; // at its samples
	};
	std::string name;
	double rate = 44100, grain = 0;
	std::vector<Block> blocks;

	static Recording read(const std::string &path)
	{
		Recording r;
		std::ifstream in(path);
		const auto rounded = [&](double q) { return r.grain > 0 ? std::round(q * r.grain) / r.grain : q; };
		for (std::string line; std::getline(in, line);) {
			std::istringstream s(line);
			if (line[0] == '#')
				r.name = line.substr(2, line.find(" (") - 2);
			else if (line[0] == '@')
				s.ignore(1), s >> r.rate >> r.grain;
			else if (line[0] == '+') {
				int more = 0;
				double ppq = 0;
				s.ignore(1), s >> more >> ppq;
				Block was = r.blocks.back();
				was.midi.clear();
				for (int k = 0; k < more; ++k) {
					Block b = was;
					b.ppq = rounded(ppq + (b.playing ? k * b.n * b.bpm / 60 / r.rate : 0));
					const double length = 4.0 * b.num / b.den;
					b.bar = was.bar + std::floor((b.ppq - was.bar) / length + 1e-9) * length;
					r.blocks.push_back(b);
				}
			} else {
				Block b;
				char slash = 0;
				std::string from, to;
				s >> b.n >> b.ppq >> b.playing >> b.offline >> b.looping >> b.bpm >> b.num >> slash >> b.den >> b.bar >> from >> to;
				if (from != "-" && to != "-")
					b.from = std::stod(from), b.to = std::stod(to);
				int at = 0, status = 0, first = 0, second = 0;
				for (std::string m; s >> m;)
					if (std::sscanf(m.c_str(), "M%d,%d,%d,%d", &at, &status, &first, &second) == 4)
						b.midi.emplace_back(at, juce::MidiMessage(status, first, second));
				r.blocks.push_back(b);
			}
		}
		return r;
	}
	static juce::AudioPlayHead::PositionInfo told(const Block &b)
	{
		juce::AudioPlayHead::PositionInfo i;
		i.setIsPlaying(b.playing);
		i.setPpqPosition(b.ppq);
		i.setBpm(b.bpm);
		i.setTimeSignature(juce::AudioPlayHead::TimeSignature{b.num, b.den});
		i.setPpqPositionOfLastBarStart(b.bar);
		i.setIsLooping(b.looping);
		if (b.from)
			i.setLoopPoints(juce::AudioPlayHead::LoopPoints{*b.from, *b.to});
		return i;
	}

	// Where the DAW was at each sample, by where it told it was at each block's start: played on, round its loop inside the
	// last block or at its end, or gone elsewhere.
	struct Came {
		int64_t from;
		double at; // the quarter note it came in at: a loop's start, exactly
		bool wrap, play;
		int64_t to = 0;
	};
	struct Truth {
		std::vector<double> place; // a sample's
		std::vector<bool> on;
		std::vector<Came> came; // each time it began to play on from somewhere
	};
	Truth truth() const
	{
		Truth t;
		const auto comes = [&](int64_t at, double place, bool wrap, bool play) {
			if (!t.came.empty() && t.came.back().to == 0)
				t.came.back().to = at;
			t.came.push_back({at, place, wrap, play});
		};
		bool was = false, wraps = false;
		int64_t at = 0;
		for (size_t k = 0; k < blocks.size(); ++k) {
			const auto &b = blocks[k];
			const bool goes = k + 1 < blocks.size() && blocks[k + 1].playing;
			if (b.playing && !was)
				comes(at, b.ppq, false, true);
			else if (!b.playing && was)
				t.came.back().to = at;
			const double per = b.playing ? b.bpm / 60 / rate : 0, straight = b.ppq + b.n * per, near = b.n * per * 0.6 + 2 * per + 1e-4;
			double each = per, wrapAt = 1e18, after = per;
			bool jumps = false;
			if (b.playing && goes) {
				const double next = blocks[k + 1].ppq;
				const double past = b.to ? straight - *b.to : -1;
				if (std::abs(next - straight) < near && next > b.ppq)
					each = (next - b.ppq) / b.n;
				else if (b.looping && !b.offline && b.ppq < *b.to && past > -1.5 * per && std::abs(next - *b.from - std::max(0.0, past)) < near) {
					wrapAt = (*b.to - b.ppq) / per;
					after = b.n - wrapAt > 1.5 ? (next - *b.from) / (b.n - wrapAt) : per;
				} else
					jumps = true;
			}
			for (int i = 0; i < b.n; ++i) {
				if (wrapAt < b.n - 1.5 && i >= wrapAt) {
					if (i - 1 < wrapAt)
						comes(at + i, *b.from, true, false);
					t.place.push_back(*b.from + (i - wrapAt) * after);
				} else
					t.place.push_back(b.ppq + i * each);
				t.on.push_back(b.playing);
			}
			at += b.n;
			was = b.playing;
			if (jumps)
				comes(at, blocks[k + 1].ppq, false, false);
			else if (wrapAt < 1e17 && wrapAt >= b.n - 1.5)
				comes(at, *b.from, true, false);
			wraps = wrapAt < 1e17;
		}
		juce::ignoreUnused(wraps);
		if (!t.came.empty() && t.came.back().to == 0)
			t.came.back().to = at;
		return t;
	}
};

} // namespace lemus::test
