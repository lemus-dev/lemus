// Where the DAW is, for a machine that follows it (the bar's SYNC: HOST). A DAW tells a plugin its place once a block, at
// the block's start. From there the machine plays straight on at the DAW's tempo to the block's end, and the next place
// told shows whether the DAW did too: if not, it went elsewhere, and the machine is there with that block.
//
// Every rule here is one a DAW needs, recorded in the DAW itself; the tests play the recordings back (tests/daws):
// - Round its loop, Live 12 and Reaper 7 end a block there, to a sample; Bitwig 6 and GarageBand 10.4 go round inside one.
// - Reaper exports straight through its loop's end, and tells the loop all the same.
// - A new tempo is told with the next block, all four of them; the place is right.
// - GarageBand may tell a place far off in the first block after Play, and the real one in the next. It rounds the place.
//
// The DAW's time is cut into stretches, each a line: a place and a tempo. A new one begins wherever the DAW stops
// playing straight on. What a machine makes of them is its own: MIDI clock with Start and Stop (MidiClock.h), DIN sync
// (DinClock.h), or its own clock input. Places are in quarter notes; clocks are MIDI's, 24 a quarter note; samples count
// from this block's first.
#pragma once

#include "BarLine.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace lemus {

class Follow {
public:
	enum class Came { On, Play, Wrap, Jump }; // played on (at another tempo, say), Play, round its loop, a jump
	struct Stretch {
		bool playing = false;
		Came came = Came::On;              // how the DAW came to it
		double begins = 0;                 // the sample (a wrap inside a block: between two)
		double at = 0, place = 0, per = 0; // the line: at sample `at` it is at `place`, `per` quarter notes a sample
		double in = 0;                     // the clock it came in at: a loop's start, exactly, whatever the block began with
		double moved = 0;                  // clocks from where it would have been, played on
		BarLine bars;
		bool whole() const { return std::abs(moved / 6 - std::round(moved / 6)) < 0.02; } // whole 16ths of them
	};

	Follow() { restart(); }

	// `late`: samples the machine plays after the DAW, if its firmware has to. `ahead`: samples before the DAW goes round its
	// loop that it has to hear of it. Prepared again it follows on: a machine that runs has to hear of a stop.
	void prepare(double rate, double late = 0, double ahead = 0)
	{
		m_rate = std::max(1.0, rate);
		m_late = std::max(0.0, late);
		m_ahead = std::max(0.0, ahead);
	}
	// As if the DAW were stopped: the machine was switched on or loaded, and a DAW that plays starts it.
	void restart()
	{
		m_count = 1;
		m_now = m_is = 0;
		m_length = 0;
		m_told = {};
		m_stretch[0] = {};
		m_stretch[0].begins = m_stretch[0].at = -1e15; // long ago
	}

	// Once a block, first. `follows`: the machine can be driven (SYNC is on, it is switched on); where it can't any more, it
	// stops at once. `renders`: offline.
	// True: the machine was past its loop's end, ahead of it, and it went elsewhere. The machine is there with it.
	bool block(juce::AudioPlayHead *head, int n, bool follows, bool renders)
	{
		if (n <= 0)
			return false;
		const double length = std::exchange(m_length, n); // the last block's
		const int over = std::min(m_now, m_is);           // stretches over with
		std::move(m_stretch.begin() + over, m_stretch.begin() + m_count, m_stretch.begin());
		m_count -= over, m_now -= over, m_is -= over;
		for (int k = 0; k < m_count; ++k)
			m_stretch[size_t(k)].begins -= length, m_stretch[size_t(k)].at -= length;
		const Told was = std::exchange(m_told, tell(follows ? head : nullptr, renders));
		const bool same = was.bars.loopStart == m_told.bars.loopStart && was.bars.loopEnd == m_told.bars.loopEnd;
		// it went round its loop as taken, or tells it is still a sample or two before that (GarageBand rounds the place)
		const auto still = [&] { return m_stretch[size_t(m_is + 1)].came == Came::Wrap && m_stretch[size_t(m_is + 1)].begins > -3 && std::abs(m_told.place - lineAt(m_stretch[size_t(m_is)], 0)) < kNear; };
		while (m_is + 1 < m_count && m_stretch[size_t(m_is + 1)].begins <= 0 && !still())
			++m_is;
		int into = std::max(0, m_now - m_is); // the machine is past so many of its loop's ends to come, ahead of it
		const bool ahead = into > 0;
		if (!follows) {
			m_stretch[0] = now();
			m_now = m_is = 0, m_count = 1;
			if (now().playing) {
				last().begins = std::min(last().begins, -m_late);
				push(-m_late);
			}
			return false;
		}
		m_count = m_is + 1, m_now = std::min(m_now, m_is); // (those to come are taken anew)
		bool on = false;
		if (!m_told.playing) {
			if (was.playing)
				push(0);
		} else {
			if (was.playing)
				on = goesOn(was, length);
			else
				comesIn(Came::Play);
			if (!on && into > 0 && last().came == Came::Wrap) // (there it is, a moment sooner or later than taken)
				on = true, --into;
			if (on && ahead && !same) // (the machine was past an end that isn't there any more)
				comesIn(Came::Jump);
			on = on && same;
			rounds(n, on ? into : 0);
			if (ahead)
				m_now = on ? std::min(m_is + into, m_count - 1) : m_is;
		}
		return ahead && !on;
	}
	// Whether the DAW plays where the machine is.
	bool playing() const { return now().playing; }
	int length() const { return m_length; }
	// The DAW's tempo as this block begins, or `otherwise` if it tells none.
	double bpm(double otherwise) const { return m_told.bpm > 0 ? m_told.bpm : otherwise; }

	// The stretch the machine is in, the one after it if there is one by now, and the step to it.
	const Stretch &now() const { return m_stretch[size_t(m_now)]; }
	const Stretch *next() const { return after(now()); }
	const Stretch *after(const Stretch &s) const { return &s < &m_stretch[size_t(m_count - 1)] ? &s + 1 : nullptr; }
	void turn() { m_now += m_now + 1 < m_count ? 1 : 0; }
	// The next one the DAW doesn't just play on into, if there is one by now.
	const Stretch *breaks() const
	{
		const auto *s = next();
		while (s != nullptr && s->playing && s->came == Came::On)
			s = after(*s);
		return s;
	}
	bool turns(double sample) // to the next one, if that has begun: until it is false
	{
		if (next() == nullptr || begins(*next()) > sample)
			return false;
		turn();
		return true;
	}
	// The first sample of a stretch, of a clock in it, and the clock at a sample, all as late as the machine plays.
	double begins(const Stretch &s) const { return std::ceil(s.begins + m_late - kSample); }
	double due(const Stretch &s, double clock) const { return std::max(begins(s), std::ceil(s.at + (clock / 24.0 - s.place) / s.per + m_late - kSample)); }
	double clock(const Stretch &s, double sample) const { return (s.place + (sample - m_late - s.at) * s.per) * 24.0; }
	double first(const Stretch &s) const { return s.came == Came::On ? (s.place + (s.begins - s.at) * s.per) * 24.0 : s.in; } // the clock it begins at

private:
	static constexpr int kStretches = 128;
	static constexpr double kNear = 0.5 / 24;  // quarter notes: a DAW's place may be off by so much, and still have played on
	static constexpr double kSame = 1e-7;      // and by so much on the very same line
	static constexpr double kSample = 1e-6;    // of one: what the sums may be off by

	struct Told {
		bool playing = false;
		double place = 0, bpm = 0;
		BarLine bars;
	};

	// One that doesn't say where it is and how fast can't be followed: as if it were stopped. (The shell counts a place for
	// a DAW that tells none, and leaves out numbers that make no sense: LemusProcessor.)
	static Told tell(juce::AudioPlayHead *head, bool renders)
	{
		const auto pos = head != nullptr ? head->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();
		if (!pos.hasValue())
			return {};
		Told t;
		t.bpm = pos->getBpm().orFallback(0.0);
		t.place = pos->getPpqPosition().orFallback(0.0);
		t.playing = pos->getIsPlaying() && t.bpm > 0 && pos->getPpqPosition().hasValue();
		t.bars = BarLine::of(*pos);
		if (renders)
			t.bars.loopEnd.reset(); // (it plays through)
		return t;
	}

	Stretch &last() { return m_stretch[size_t(m_count - 1)]; }
	Stretch &push(double begins) // (stopped, until it is given a line)
	{
		begins = std::max(begins, last().begins);
		if (m_count < kStretches)
			++m_count;
		last() = {};
		last().begins = last().at = begins;
		return last();
	}
	void line(Stretch &s, double at, double place)
	{
		s.playing = true;
		s.at = at, s.place = place, s.per = m_told.bpm / 60 / m_rate;
		s.bars = m_told.bars;
	}
	static double lineAt(const Stretch &s, double sample) { return s.place + (sample - s.at) * s.per; }
	// The DAW comes in where it now tells.
	void comesIn(Came came, double moved = 0)
	{
		auto &s = push(0);
		line(s, 0, m_told.place);
		s.came = came;
		s.in = m_told.place * 24;
		s.moved = moved;
		m_is = m_count - 1;
	}
	// Whether the DAW played straight on through the last block, of `n` samples, from where `s` was in it, as far as the
	// tempos it told then and now go; `back`: and is that much further back now.
	bool played(const Stretch &s, const Told &was, double n, double back = 0) const
	{
		const double from = std::clamp(s.begins, -n, 0.0), each = -from / 60 / m_rate, went = m_told.place + back - lineAt(s, from);
		return went > std::min(was.bpm, m_told.bpm) * each - kNear && went < std::max(was.bpm, m_told.bpm) * each + kNear;
	}
	// The last block over: whether the DAW played it as taken. If not, it comes in anew.
	bool goesOn(const Told &was, double n)
	{
		auto &s = last();
		if (!played(s, was, n)) {
			const double turn = was.bars.loopEnd ? *was.bars.loopEnd - was.bars.loopStart : 0;
			const bool round = turn > 0 && lineAt(s, std::clamp(s.begins, -n, 0.0)) * 24 < *was.bars.loopEnd + BarLine::kRounding && m_told.place * 24 > was.bars.loopStart - BarLine::kRounding &&
			                   played(s, was, n, turn / 24); // (a moment sooner or later than taken)
			comesIn(round ? Came::Wrap : Came::Jump, round ? -turn : (m_told.place - lineAt(s, 0)) * 24);
			if (round)
				last().in = was.bars.loopStart;
			return false;
		}
		if (std::abs(lineAt(s, 0) - m_told.place) < kSame && s.per == m_told.bpm / 60 / m_rate && s.bars.same(m_told.bars))
			s.at = 0, s.place = m_told.place;
		else {
			line(s.begins > -1 ? s : push(0), 0, m_told.place);
			m_is = m_count - 1;
		}
		return true;
	}
	// The loop's ends in this block, and those the machine has to hear of before the block they are in: `past` of them it is
	// past by now.
	void rounds(int n, int past)
	{
		const auto is = last();
		const auto &bars = m_told.bars;
		if (!bars.loopEnd)
			return;
		const double start = bars.loopStart / 24, end = *bars.loopEnd / 24;
		double at = (end - m_told.place) / is.per;
		if (at <= 0 && past == 0) // (it plays on from past there)
			return;
		if (at > n - 1.0) // it ends this block there, or a later one: this one is all played
			at = std::max(at, double(n));
		for (int k = 0; (k < past || at < n + m_ahead) && m_count < kStretches; ++k, at += (end - start) / is.per) {
			auto &s = push(at);
			line(s, at, start);
			s.came = Came::Wrap;
			s.in = bars.loopStart;
			s.moved = bars.loopStart - *bars.loopEnd;
		}
	}

	double m_rate = 44100, m_late = 0, m_ahead = 0;
	std::array<Stretch, size_t(kStretches)> m_stretch;
	int m_count = 1, m_now = 0;
	int m_is = 0;     // the one the DAW was in as this block began: any after it are its loop's ends to come
	int m_length = 0; // the last block's
	Told m_told;      // at its start
};

} // namespace lemus
