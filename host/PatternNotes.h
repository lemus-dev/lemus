// Stored patterns played by notes (the bar's SYNC: PATTERN), for a machine with a sequencer: which pattern the keys held ask
// for, and how far into it the DAW is. Each key plays a pattern of its own from its first step, for as long as it is held.
// The newest key counts, on any MIDI channel (the same note on two of them is one key); let go, the one held before it does
// again. A key pressed while another is held asks for a change, which a machine that can makes at the pattern's end. One
// pressed as the other is let go starts its own afresh.
//
// The pattern's clock is the DAW's, 24 a quarter note, counted from the note: the steps fall as far apart as in the DAW,
// tempo changes too. Where the DAW stops, jumps or goes round its loop, a key still held plays straight on. With no DAW, or
// one that tells no tempo, it runs at the machine's own.
#pragma once

#include "Follow.h"

#include <algorithm>
#include <array>
#include <utility>

namespace lemus {

class PatternNotes {
public:
	enum class Do { Nothing, Start, Change, Stop };

	// The first pattern's note, and how many there are.
	PatternNotes(int first, int count) : m_first(first), m_count(count) {}

	// `late`: samples from a note to its pattern's first clock.
	void prepare(double rate, int late)
	{
		m_rate = std::max(1.0, rate);
		m_late = std::max(1, late);
		m_early = int(kEnd * m_rate);
		m_follow.prepare(rate, m_late);
		reset();
	}
	// No key is held and nothing plays.
	void reset()
	{
		m_follow.restart();
		m_keys = m_old = 0;
		m_plays = -1;
		m_startIn = m_stopIn = 0;
	}

	// Once a block, first. `ownBpm`: the machine's tempo.
	void block(juce::AudioPlayHead *head, int n, bool renders, double ownBpm)
	{
		m_follow.block(head, n, true, renders);
		m_bpm = m_follow.bpm(ownBpm);
	}
	void on(int note)
	{
		if (note < m_first || note >= m_first + m_count || m_keys == int(m_held.size()) || std::find(m_held.begin() + m_old, m_held.begin() + m_keys, note) != m_held.begin() + m_keys)
			return;
		m_held[size_t(m_keys++)] = note;
	}
	void off(int note) // (one held before this sample goes first: a DAW may send the next note's on before it)
	{
		const auto end = m_held.begin() + m_keys, k = std::find(m_held.begin(), end, note);
		if (k == end)
			return;
		m_old -= k < m_held.begin() + m_old ? 1 : 0;
		std::move(k + 1, end, k);
		--m_keys;
	}
	void allOff() { m_keys = m_old = 0; }

	// Once a sample, after its notes: what the machine does now.
	Do next(int i)
	{
		follow(i);
		const bool fresh = m_keys > m_old;
		const bool held = std::find(m_held.begin(), m_held.begin() + m_old, m_plays) != m_held.begin() + m_old;
		for (int k = m_old; k < m_keys;) { // pressed again without having been let go: one key
			const auto old = std::find(m_held.begin(), m_held.begin() + m_old, m_held[size_t(k)]);
			if (old == m_held.begin() + m_old) {
				++k;
				continue;
			}
			std::move(old + 1, m_held.begin() + m_keys, old);
			--m_old, --m_keys;
		}
		m_old = m_keys;
		if (m_stopIn > 0 && --m_stopIn == 0 && !fresh)
			return Do::Stop;
		if (!fresh && (held || m_plays < 0))
			return Do::Nothing;
		if (m_keys == 0) {
			m_plays = -1;
			m_stopIn = std::max(1, m_late - m_early); // it plays as late as it began
			return Do::Nothing;
		}
		const int was = std::exchange(m_plays, newest());
		m_tail = was >= 0 ? m_late - m_early : m_stopIn;
		m_stopIn = 0;
		return (held && was != m_plays) || !fresh ? Do::Change : Do::Start;
	}
	// The machine starts the pattern afresh on this sample's note.
	void starts()
	{
		m_startIn = m_late;
		m_place = -1;
	}

	int pattern() const { return m_plays - m_first; }
	double place() const { return m_place; } // clocks since its first; under 0 before that is due
	double per() const { return m_per; }     // clocks a sample
	double bpm() const { return m_bpm; }
	bool dawPlays() const { return m_follow.playing(); }
	// As one starts: samples until the one before it is due to stop, on a machine that can go on with it that long.
	int tail() const { return m_tail; }

private:
	static constexpr double kEnd = 0.002; // seconds: a step on the note's very end isn't played

	int newest() const { return m_held[size_t(m_keys - 1)]; }
	void follow(int i)
	{
		bool on = true; // the DAW plays straight on
		while (m_follow.turns(i))
			on = on && m_follow.now().playing && m_follow.now().came == Follow::Came::On;
		const auto &s = m_follow.now();
		m_per = (s.playing ? s.per : m_bpm / 60 / m_rate) * 24;
		const double clock = s.playing ? m_follow.clock(s, i) : 0;
		if (m_startIn > 0) {
			if (--m_startIn > 0)
				return;
			m_place = 0;
		} else if (s.playing && on) {
			m_place = clock - m_from;
			return;
		} else
			m_place += m_per;
		m_from = clock - m_place;
	}

	Follow m_follow;
	const int m_first, m_count;
	double m_rate = 44100, m_bpm = 120;
	int m_late = 1, m_early = 0;
	std::array<int, 128> m_held{};    // the keys held, oldest first
	int m_keys = 0, m_old = 0;        // how many, and how many of them before this sample
	int m_plays = -1;                 // the note whose pattern plays
	int m_startIn = 0, m_stopIn = 0;  // samples until its first clock is due, and until it stops
	int m_tail = 0;
	double m_place = 0, m_per = 0, m_from = 0; // m_from: the DAW's clock at its first
};

} // namespace lemus
