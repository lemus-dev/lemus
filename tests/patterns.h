// SYNC: PATTERN (host/PatternNotes.h): MIDI notes play a machine's stored patterns. What every machine that has it checks in its
// plugintest: a DAW that plays, stops, jumps and changes its tempo under the notes, and those DAWs were recorded sending.
#pragma once

#include "recording.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>

namespace lemus::test {

struct PatternStep {
	double t; // seconds
	int note;
	bool maybe = false; // it may be lost: another note's pattern starts right after it (PatternUnit::cut)
};
struct PatternNote {
	double t;
	int note;
	bool on;
};

// A machine with SYNC on PATTERN and another tune in every pattern, three to sixteen 16ths long, so that a step tells whose it is.
struct PatternUnit {
	std::unique_ptr<juce::AudioProcessor> p; // prepared at PatternLab::kRate
	std::vector<std::vector<int>> tunes;     // each step's note
	int first = 24;                          // the first pattern's MIDI note
	int group = 1;                           // it goes over from one to another of so many in a row as it plays
	double late = 0;                         // seconds from a note to its pattern's first clock
	double before = 0;                       // of them, what the DAW is told of without PATTERN too
	double early = 0.0015, behind = 0.0015;  // how far a step may be from its time, the latency taken off
	double cut = 0;                          // seconds the machine needs to be set to another pattern: it plays none of the one before
	double ready = 0;                        // seconds from SYNC set to PATTERN until it plays notes
	// After each block of n samples: tells the steps that began in it, by sample. `whole`: it can only see that at a block's end,
	// and tells n.
	std::function<void(int n, const juce::MidiBuffer &out, const std::function<void(int at, int note)> &tell)> steps;
	bool whole = false;
	std::function<bool()> runs; // its sequencer does
	std::vector<std::function<void(bool down)>> keys; // its own START and STOP
};

class PatternLab {
public:
	static constexpr double kRate = 48000, kBpm = 125, kStep = 60 / kBpm / 4;

	PatternUnit unit;
	std::function<double(double)> songAt = [](double t) { return t * kBpm / 60; }; // quarters, at a time
	std::function<double(double)> bpmAt = [](double) { return kBpm; };
	std::function<bool(double)> playing = [](double) { return true; };
	std::function<void(int64_t, int, juce::MidiBuffer &)> also; // more MIDI from the DAW: the block's first sample, its length

	explicit PatternLab(PatternUnit u) : unit(std::move(u))
	{
		unit.p->setPlayHead(&m_head);
		run({}, 0.4);
	}
	~PatternLab() { unit.p->setPlayHead(nullptr); }

	// The steps that came, their times from this run's start less the latency.
	std::vector<PatternStep> run(std::vector<PatternNote> notes, double seconds)
	{
		std::stable_sort(notes.begin(), notes.end(), [](const auto &a, const auto &b) { return a.t < b.t; });
		std::vector<PatternStep> came;
		constexpr int kBlock = 8;
		juce::AudioBuffer<float> buf(std::max(unit.p->getTotalNumInputChannels(), unit.p->getTotalNumOutputChannels()), kBlock);
		const double latency = unit.p->getLatencySamples() / kRate;
		size_t next = 0;
		for (int64_t s = 0; s < int64_t(seconds * kRate); s += kBlock) {
			const double t = double(s) / kRate;
			m_head.i.setIsPlaying(playing(t));
			m_head.i.setBpm(bpmAt(t));
			m_head.i.setPpqPosition(songAt(t));
			m_head.i.setTimeSignature(juce::AudioPlayHead::TimeSignature{4, 4});
			juce::MidiBuffer midi;
			for (; next < notes.size() && std::lround(notes[next].t * kRate) < s + kBlock; ++next) {
				const auto &n = notes[next];
				midi.addEvent(n.on ? juce::MidiMessage::noteOn(1, n.note, uint8_t(100)) : juce::MidiMessage::noteOff(1, n.note), int(std::lround(n.t * kRate) - s));
			}
			if (also)
				also(s, kBlock, midi);
			buf.clear();
			unit.p->processBlock(buf, midi);
			unit.steps(kBlock, midi, [&](int at, int note) { came.push_back({(double(s) + at - (unit.whole ? kBlock / 2 : 0)) / kRate - latency, note}); });
		}
		return came;
	}
	// So many steps of a pattern, from its first at `from`.
	void plays(std::vector<PatternStep> &want, int pattern, double from, int steps) const
	{
		const auto &tune = unit.tunes[size_t(pattern)];
		for (int k = 0; k < steps; ++k)
			want.push_back({from + k * kStep, tune[size_t(k) % tune.size()]});
	}
	// Whether exactly these came, each at its time.
	bool same(const std::vector<PatternStep> &came, const std::vector<PatternStep> &want, bool say = false) const
	{
		double early = 0, late = 0, sum = 0;
		size_t c = 0, w = 0, lost = 0;
		for (; w < want.size(); ++w) {
			const double off = c < came.size() ? came[c].t - want[w].t : 0;
			const bool is = c < came.size() && came[c].note == want[w].note && off > -unit.early && off < unit.behind;
			if (!is && !want[w].maybe)
				break;
			if (is)
				early = std::min(early, off), late = std::max(late, off), sum += off, ++c;
			else
				++lost;
		}
		const bool ok = w == want.size() && c == came.size();
		if (!ok)
			std::printf("      step %zu of %zu: note %d at %.1f ms, not %d at %.1f\n", w, want.size(), c < came.size() ? came[c].note : -1, c < came.size() ? came[c].t * 1000 : -1.0, w < want.size() ? want[w].note : -1, w < want.size() ? want[w].t * 1000 : -1.0);
		if (say)
			std::printf("      %zu steps of %zu (%zu lost right before another pattern), %.2f ms early to %.2f late, %+.2f on average\n", came.size(), want.size(), lost, -early * 1000, late * 1000, sum / double(std::max(c, size_t(1))) * 1000);
		return ok;
	}

private:
	struct Head : juce::AudioPlayHead {
		PositionInfo i;
		juce::Optional<PositionInfo> getPosition() const override { return i; }
	} m_head;
};

// The notes DAWs were recorded sending (tests/daws/notes): every step in its order and time (as well as a block of theirs can
// tell), and nothing once they let go.
template <class Make, class Check> void patternDaws(const juce::File &recordings, const Make &make, const Check &check)
{
	struct Told : juce::AudioPlayHead {
		PositionInfo i;
		juce::Optional<PositionInfo> getPosition() const override { return i; }
	} head;
	auto files = recordings.findChildFiles(juce::File::findFiles, false, "*.txt");
	files.sort();
	check(!files.isEmpty(), "PATTERN: DAWs' own notes are there");
	for (const auto &file : files) {
		const auto daw = Recording::read(file.getFullPathName().toStdString());
		PatternUnit unit = make();
		auto &p = *unit.p;
		p.setPlayHead(&head);
		int longest = 0;
		for (const auto &b : daw.blocks)
			longest = std::max(longest, b.n);
		p.prepareToPlay(daw.rate, longest);
		const double latency = p.getLatencySamples() / daw.rate;
		struct Step : PatternStep {
			bool brief; // cut off as it comes: the machine is already being set to another note's, or it is up only between two looks
		};
		struct Came : PatternStep {
			double block; // it came within so long before
		};
		std::vector<Step> want;
		std::vector<Came> came;
		std::vector<int> held; // the newest last
		int plays = -1, then = -1, at = 0, notes = 0;
		double next = 0, began = 0, now = 0, bpm = 0, song = 0; // the next step's time; where the DAW would be, playing on
		const auto tune = [&](int pattern) -> const std::vector<int> & { return unit.tunes[size_t(pattern)]; };
		const auto upTo = [&](double t, double step) {
			for (; plays >= 0 && next < t - 0.003; next += step) {
				if (at == int(tune(plays).size()))
					at = 0, plays = then;
				want.push_back({{next, tune(plays)[size_t(at++)]}, false});
			}
		};
		for (const auto &b : daw.blocks) {
			juce::MidiBuffer midi;
			const double step = 15 / b.bpm, block = b.n / daw.rate;
			if (plays >= 0 && b.bpm != bpm) { // the rest of the step goes at the new tempo, which may have come within the last block
				const double moved = b.playing ? b.ppq - song : 0;
				const double from = b.playing ? now : std::max(began, now - unit.late); // (stopped, it reaches the pattern that much sooner)
				next = from + ((next - from) * bpm - (std::abs(moved) < 0.05 ? moved * 60 : 0)) / b.bpm;
			}
			bpm = b.bpm;
			song = b.ppq + (b.playing ? block * bpm / 60 : 0);
			for (const auto &[sample, m] : b.midi) {
				midi.addEvent(m, sample);
				const double t = now + sample / daw.rate;
				const int note = m.getNoteNumber() - unit.first, was = held.empty() ? -1 : held.back();
				if (note < 0 || note >= int(unit.tunes.size())) // (not a pattern's: silent)
					continue;
				held.erase(std::remove(held.begin(), held.end(), note), held.end());
				if (m.isNoteOn())
					held.push_back(note), ++notes;
				const int is = held.empty() ? -1 : held.back();
				if (is == was && !m.isNoteOn())
					continue;
				upTo(t, step);
				if (is >= 0 && was >= 0 && is != was && is / unit.group == plays / unit.group) { // over another of its group: at the end
					then = is;
					continue;
				}
				if (is < 0 && at == 0) // let go at once: its first step plays all the same
					want.push_back({{next, tune(plays)[0]}, false});
				else
					for (auto s = want.rbegin(); s != want.rend() && s->t > t - (is >= 0 ? latency : block + 0.005); ++s)
						s->brief = true;
				plays = then = is, at = 0, next = began = t;
			}
			head.i = Recording::told(b);
			p.setNonRealtime(b.offline);
			juce::AudioBuffer<float> buf(std::max(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), b.n);
			buf.clear();
			p.processBlock(buf, midi);
			unit.steps(b.n, midi, [&](int sample, int note) { came.push_back({{now + sample / daw.rate - latency, note}, unit.whole ? block : 0}); });
			now += block;
			upTo(now, step);
		}
		size_t w = 0, c = 0;
		int brief = 0;
		double early = 0, late = 0;
		for (; w < want.size(); ++w) {
			const double off = c < came.size() ? came[c].t - want[w].t : 0;
			const bool is = c < came.size() && came[c].note == want[w].note && off > -unit.early && off < came[c].block + unit.behind;
			if (!is && !want[w].brief)
				break;
			if (is)
				early = std::min(early, off), late = std::max(late, off - came[c].block);
			c += is ? 1 : 0;
			brief += is ? 0 : 1;
		}
		const bool ok = w == want.size() && c == came.size() && notes > 0;
		if (!ok)
			std::printf("      step %zu: note %d at %.3f s, not %d at %.3f\n", w, c < came.size() ? came[c].note : -1, c < came.size() ? came[c].t : -1.0, w < want.size() ? want[w].note : -1, w < want.size() ? want[w].t : -1.0);
		std::printf("      %s: %d notes, %d steps of %d (%d cut off as they came), %.2f ms early to %.2f late\n", daw.name.c_str(), notes, int(came.size()), int(want.size()), brief, -early * 1000, late * 1000);
		check(ok && !unit.runs(), "PATTERN under a DAW's own notes: every step in its place, and nothing left playing");
		p.setPlayHead(nullptr);
	}
}

// `make`: a new PatternUnit each time. `check(ok, what)` as the plugintest's.
template <class Make, class Check> void patternChecks(const Make &make, const Check &check)
{
	constexpr double step = PatternLab::kStep;
	const auto set = [](juce::AudioProcessor &p, const char *id, float v) {
		for (auto *q : p.getParameters())
			if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r != nullptr && r->getParameterID() == id)
				r->setValueNotifyingHost(v);
	};
	const auto get = [](juce::AudioProcessor &p, const char *id) {
		for (auto *q : p.getParameters())
			if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(q); r != nullptr && r->getParameterID() == id)
				return r->getValue();
		return -1.0f;
	};
	{
		PatternLab lab(make());
		auto &p = *lab.unit.p;
		auto *last = dynamic_cast<juce::RangedAudioParameter *>(p.getParameters().getLast());
		check(last != nullptr && last->getParameterID() == "patterns" && last->getDefaultValue() == 0 && !last->isAutomatable(), "PATTERN: its parameter is the last one, off on a new machine, and not automated");
		const auto told = [&](float patterns) { // (by its timer, ten times a second)
			set(p, "patterns", patterns);
			const int was = p.getLatencySamples();
			for (int k = 0; k < 40 && p.getLatencySamples() == was; ++k) {
				juce::Thread::sleep(50);
				juce::Timer::callPendingTimersSynchronously();
			}
			return p.getLatencySamples();
		};
		const int off = told(0), on = told(1);
		std::printf("      latency %.1f ms, with PATTERN %.1f ms\n", off / 48.0, on / 48.0);
		check(on == off + int(std::lround((lab.unit.late - lab.unit.before) * PatternLab::kRate)), "and with it on the DAW is told the time a pattern takes to start");
	}
	for (const bool daw : {true, false}) {
		PatternLab lab(make());
		lab.playing = [=](double) { return daw; };
		const int count = int(lab.unit.tunes.size()), all = std::max(count, 12);
		std::vector<PatternNote> notes;
		std::vector<PatternStep> want;
		const auto from = [=](int k) { return 0.1 + k * 5 * step + (k % 2) * 0.031; };
		for (int k = 0; k < all; ++k) { // back to back, five steps each (every other one six), off the song's 16ths too
			notes.push_back({from(k), lab.unit.first + k % count, true});
			notes.push_back({from(k + 1), lab.unit.first + k % count, false});
			lab.plays(want, k % count, from(k), k % 2 ? 5 : 6);
			for (auto s = want.rbegin(); k + 1 < all && s != want.rend() && s->t > from(k + 1) - lab.unit.cut; ++s)
				s->maybe = true;
		}
		const auto came = lab.run(notes, from(all) + 0.5);
		check(lab.same(came, want, true) && !lab.unit.runs(), daw ? "PATTERN: every pattern plays from its note, from its step 1, on the note and in the DAW's time, until let go"
		                                                         : "and with the DAW stopped, at its tempo");
	}
	{
		PatternLab lab(make());
		const int first = lab.unit.first, count = int(lab.unit.tunes.size());
		check(lab.run({{0.1, first - 1, true}, {0.6, first - 1, false}, {0.7, first + count, true}, {1.2, first + count, false}}, 1.6).empty(), "a note past the patterns' is silent");
		std::vector<PatternStep> want; // the drums' way: notes far shorter than a pattern, chords, one key again and again
		std::vector<PatternNote> notes;
		for (int k = 0; k < 12; ++k) {
			const double t = 0.1 + k * 2 * step;
			const int n = k * 5 % count;
			for (int c = 0; c < k % 3; ++c) { // (the last key of a chord counts)
				if (const int other = first + (n + 17 * (c + 1)) % count; other != first + n)
					notes.push_back({t, other, true}), notes.push_back({t + step / 2, other, false});
			}
			notes.push_back({t, first + n, true});
			notes.push_back({t + 0.9 * step, first + n, false});
			lab.plays(want, n, t, 1);
		}
		check(lab.same(lab.run(notes, 0.1 + 26 * step), want), "short notes and chords play, the newest key's pattern");
	}
	if (PatternLab lab(make()); lab.unit.group == 1 && lab.unit.tunes.size() > 1) {
		// Overlapping on a machine that can't go over from one to another.
		std::vector<PatternStep> want;
		lab.plays(want, 0, 0.1, 7);
		for (auto s = want.rbegin(); s != want.rend() && s->t > 0.1 + 7 * step - lab.unit.cut; ++s)
			s->maybe = true;
		lab.plays(want, 1, 0.1 + 7 * step, 9);
		check(lab.same(lab.run({{0.1, lab.unit.first, true}, {0.1 + 7 * step, lab.unit.first + 1, true}, {0.1 + 8 * step, lab.unit.first, false}, {0.1 + 16 * step, lab.unit.first + 1, false}}, 0.1 + 18 * step), want), "a key pressed while another is held plays its own at once");
	} else if (lab.unit.tunes.size() > 1) {
		// Overlapping: in one group at the pattern's end, in another afresh.
		const bool few = lab.unit.tunes.size() < 8;
		const int a = few ? 0 : 2, b = few ? 1 : a + 5, c = a + lab.unit.group, first = lab.unit.first, long2 = 2 * int(lab.unit.tunes[a].size());
		const bool other = c < int(lab.unit.tunes.size());
		const double over = 0.1 + long2 * step;
		std::vector<PatternStep> want;
		lab.plays(want, a, 0.1, long2);
		lab.plays(want, b, over, 7);
		if (other)
			lab.plays(want, c, over + 7 * step, 4);
		const double pressed = 0.1 + (long2 / 2 + 1) * step;
		std::vector<PatternNote> notes{{0.1, first + a, true}, {pressed, first + b, true}, {pressed + step, first + a, false}, {over + (other ? 8 : 7) * step, first + b, false}};
		if (other)
			notes.push_back({over + 7 * step, first + c, true}), notes.push_back({over + 11 * step, first + c, false});
		check(lab.same(lab.run(notes, over + 13 * step), want), other ? "a key pressed while another of its group is held goes over at the pattern's end; of another group, at once"
		                                                            : "a key pressed while another is held goes over at the pattern's end");
	}
	if (PatternLab lab(make()); lab.unit.group > 1) {
		// The same as slow as songs get, where a clock is 83 ms: the next one's key down to 20 ms before the end. (A unit that can't
		// go over any more by then may start it at once.)
		constexpr double slow = 0.5; // a 16th's
		int a = 0; // the shortest
		for (int k = 1; k < std::min(lab.unit.group, int(lab.unit.tunes.size())); ++k)
			a = lab.unit.tunes[size_t(k)].size() < lab.unit.tunes[size_t(a)].size() ? k : a;
		const int b = a == 0 ? 1 : 0, first = lab.unit.first, steps = int(lab.unit.tunes[size_t(a)].size());
		lab.bpmAt = [](double) { return 30.0; };
		lab.songAt = [](double t) { return t / 2; };
		bool ok = true;
		for (int before = 20; before <= 200; before += 20) {
			const double end = 0.1 + steps * slow, pressed = end - before / 1000.0;
			const auto came = lab.run({{0.1, first + a, true}, {pressed, first + b, true}, {pressed + 0.01, first + a, false}, {pressed + 1.8 * slow, first + b, false}}, end + 2.5 * slow);
			const auto &next = lab.unit.tunes[size_t(b)];
			const double over = std::any_of(came.begin(), came.end(), [&](const auto &s) { return s.note == next[0] && std::abs(s.t - pressed) < 0.01; }) ? pressed : end;
			std::vector<PatternStep> want;
			for (int k = 0; k < steps + 2; ++k)
				want.push_back({k < steps ? 0.1 + k * slow : over + (k - steps) * slow, k < steps ? lab.unit.tunes[size_t(a)][size_t(k)] : next[size_t(k - steps)]});
			const bool is = lab.same(came, want);
			if (!is)
				std::printf("      %d ms before the end\n", before);
			ok = ok && is;
		}
		check(ok, "and at 30 BPM, right up to the end");
	}
	if (PatternLab lab(make()); !lab.unit.keys.empty()) {
		// Its own START and STOP pressed between notes: the next one takes over all the same, and nothing goes on after it.
		bool ok = true;
		for (int k = 0; k < 2 * int(lab.unit.keys.size()); ++k) {
			for (const bool down : {true, false})
				lab.unit.keys[size_t(k / 2)](down), lab.run({}, 0.1);
			lab.run({}, 0.3 + 0.07 * k);
			const bool ran = lab.unit.runs();
			std::vector<PatternStep> want;
			const int n = (3 + 4 * k) % int(lab.unit.tunes.size());
			lab.plays(want, n, 0.1, 5);
			auto came = lab.run({{0.1, lab.unit.first + n, true}, {0.1 + 4.5 * step, lab.unit.first + n, false}}, 1.5);
			while (!came.empty() && came[0].t < 0.1 - lab.unit.early) // (what it was playing)
				came.erase(came.begin());
			ok = ok && lab.same(came, want) && !lab.unit.runs();
			std::printf("      key %d: %s\n", k / 2 + 1, ran ? "it runs" : "it does nothing between notes");
		}
		check(ok, "its own START or STOP pressed between notes: the next one plays all the same, and nothing goes on after it");
		for (const auto &key : lab.unit.keys) {
			lab.run({{0.1, lab.unit.first, true}}, 0.3);
			for (const bool down : {true, false})
				key(down), lab.run({}, 0.1);
			lab.run({{0.0, lab.unit.first, false}}, 0.5);
			std::vector<PatternStep> want;
			lab.plays(want, 1 % int(lab.unit.tunes.size()), 0.1, 3);
			const int next = lab.unit.first + 1 % int(lab.unit.tunes.size());
			ok = ok && lab.run({}, 1.0).empty() && !lab.unit.runs() && lab.same(lab.run({{0.1, next, true}, {0.1 + 2.5 * step, next, false}}, 1.0), want);
		}
		check(ok, "and pressed under a note: nothing goes on once that is let go, and the next one plays");
	}
	{
		// The DAW stops, plays, jumps and goes round its loop under a held key.
		PatternLab lab(make());
		lab.playing = [](double t) { return t < 1 || (t >= 2.03 && t < 6); };
		lab.songAt = [](double t) { return t < 1 ? 4 + t * 125 / 60 : t < 2.03 ? 4 + 125.0 / 60 : t < 3 ? (t - 2.03) * 125 / 60 : t < 4 ? 77.7 + (t - 3) * 125 / 60 : 8 + std::fmod(t * 125 / 60, 1.0); };
		const int n = 7 % int(lab.unit.tunes.size());
		std::vector<PatternStep> want;
		lab.plays(want, n, 0.1, int(std::ceil(6.9 / step)));
		const auto came = lab.run({{0.1, lab.unit.first + n, true}, {7.0, lab.unit.first + n, false}}, 7.5);
		check(lab.same(came, want) && !lab.unit.runs(), "the DAW stopping, starting, jumping and looping leave a held key's pattern playing straight on, and nothing stuck");
	}
	{
		// A new tempo: the steps stay on the song's 16ths.
		PatternLab lab(make());
		lab.bpmAt = [](double t) { return t < 1.92 ? 125.0 : 90.0; }; // (at the 16th step of the song)
		lab.songAt = [](double t) { return t < 1.92 ? t * 125 / 60 : 4 + (t - 1.92) * 90 / 60; };
		const int n = 11 % int(lab.unit.tunes.size());
		const auto &tune = lab.unit.tunes[size_t(n)];
		std::vector<PatternStep> want;
		for (int k = 0; k < 26; ++k)
			want.push_back({k < 12 ? (k + 4) * step : 1.92 + (k - 12) * 60.0 / 90 / 4, tune[size_t(k) % tune.size()]});
		check(lab.same(lab.run({{4 * step, lab.unit.first + n, true}, {1.92 + 13.5 * 60 / 90 / 4, lab.unit.first + n, false}}, 4.6), want), "with a new tempo the steps stay on the song's 16ths");
	}
	{
		// 80 control changes at once, before a note, as it starts and as it plays: its MIDI IN has 77 ms of them. Nothing sticks.
		PatternLab lab(make());
		const int first = lab.unit.first, count = int(lab.unit.tunes.size());
		bool ok = true;
		for (int k = 0; k < 20; ++k) {
			lab.also = [at = int64_t((0.02 + 0.02 * k) * PatternLab::kRate) / 8 * 8](int64_t s, int, juce::MidiBuffer &midi) {
				for (int c = 0; s == at && c < 80; ++c)
					midi.addEvent(juce::MidiMessage::controllerEvent(1, 102 + c % 18, c), 0);
			};
			lab.run({{0.1, first + k % count, true}, {0.1 + 4.5 * step, first + k % count, false}}, 1.2);
			lab.also = nullptr;
			std::vector<PatternStep> want;
			lab.plays(want, (k + 1) % count, 0.1, 3);
			const int next = first + (k + 1) % count;
			ok = ok && !lab.unit.runs() && lab.run({}, 0.3).empty() && lab.same(lab.run({{0.1, next, true}, {0.1 + 2.5 * step, next, false}}, 1.0), want);
		}
		check(ok, "a burst of control changes under a note: nothing sticks, and the next plays");
	}
	{
		// A chord that strikes a held key again: one key-up for each lets go of all.
		PatternLab lab(make());
		const int first = lab.unit.first, count = int(lab.unit.tunes.size());
		lab.run({{0.1, first, true}, {0.3, first, true}, {0.3, first + 16, true}, {0.5, first, false}, {0.5, first + 16, false}}, 1.0);
		check(lab.run({}, 0.5).empty() && !lab.unit.runs(), "a held key struck again in a chord doesn't stay down");
		lab.run({{0.0, first + 10 % count, true}}, 0.45); // (between two steps)
		set(*lab.unit.p, "patterns", 0);
		check(lab.run({}, 1.0).empty() && !lab.unit.runs(), "SYNC set to OFF under a held key: nothing goes on");
		set(*lab.unit.p, "patterns", 1);
		check(lab.run({}, 0.5 + lab.unit.ready).empty() && !lab.unit.runs(), "nor once it is back on PATTERN");
		std::vector<PatternStep> want;
		lab.plays(want, 20 % count, 0.1, 3);
		check(lab.same(lab.run({{0.1, first + 20 % count, true}, {0.1 + 2.5 * step, first + 20 % count, false}}, 0.8), want), "and the next note plays");
	}
	{
		// A project from before PATTERN, opened where it was on.
		auto saving = make(), opening = make();
		set(*saving.p, "sync", 1);
		juce::MemoryBlock saved, old;
		saving.p->getStateInformation(saved);
		auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), int(saved.getSize()));
		if (auto *e = xml->getChildByAttribute("id", "patterns"))
			xml->removeChildElement(e, true);
		juce::AudioProcessor::copyXmlToBinary(*xml, old);
		opening.p->setStateInformation(old.getData(), int(old.getSize()));
		check(get(*opening.p, "patterns") == 0 && get(*opening.p, "sync") == 1, "a project from before PATTERN opens on HOST, as it was saved");
	}
}

} // namespace lemus::test
