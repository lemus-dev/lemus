#pragma once

#include "korgm1/core/board.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace korgm1 {

// The M1's songs played by notes (SYNC: PATTERN): a hand on the panel and a sequencer on its MIDI IN. A note sends Stop, Song Select and
// Start, and the first clock comes late() samples after it: the OS puts the song's programs and effects in first, and takes no other
// song while one plays. So every note starts its song afresh. A song goes on for as long as its note is held, to its own end and to
// its Next song.
//
// Song Select works on the sequencer's first page and with GLOBAL's Clock Source on EXT. The player goes to that page, with REC off,
// and has the clock on EXT while a note plays only, so START plays on the unit's own clock between notes (docs/improvements.md, "SYNC").
class SongPlayer {
public:
	static constexpr int kSongs = 10;
	using Keys = std::array<uint8_t, 8>; // the panel's, as Board::switches

	void prepare(double rate)
	{
		m_gap = samples(0.006, rate);
		m_pause = samples(0.002, rate);
		m_draws = samples(0.018, rate);
		m_least = samples(0.030, rate);
		m_lost = samples(0.200, rate);
		m_press = samples(0.150, rate);
		m_again = samples(0.060, rate);
		m_sure = samples(0.012, rate);
	}
	// From a note to its song's first clock, in samples.
	static int late(double rate) { return samples(kLate, rate); }

	// A song's note, now.
	void play(int song)
	{
		m_next = song;
		m_state = State::Pick;
		m_stopping = false;
	}
	// The note let go. None is silent: one let go before its first clock could be given is played as long as it was held, late.
	void stop(double place)
	{
		m_stopping = playing();
		m_length = std::max(place, 0.0);
	}
	// Nothing plays: the unit stopped, on its own clock and, for the notes to come, on the sequencer's first page. `wait`: samples until its
	// OS has started up.
	void ready(bool home, int wait = 0)
	{
		m_home = home;
		m_wait = wait;
		m_state = State::Set;
		m_calm = 0;
		m_stopping = false;
	}
	// The unit left as it is.
	void reset()
	{
		m_state = State::Idle;
		m_asks = Asks::Nothing;
		m_key = -1;
		m_wait = 0;
		m_stopping = false;
	}
	bool playing() const { return m_state == State::Pick || m_state == State::Run; }
	bool idle() const { return m_state == State::Idle; }

	// Once a sample. `users`: the keys as the user has them. `place`: clocks since the note's first, under 0 before that is due.
	// `heard`: MIDI IN has had all that was sent. `send`: a byte to it.
	template <class Send> void drive(Board &b, const Keys &users, double place, bool heard, const Send &send)
	{
		if (m_wait > 0) {
			--m_wait;
			b.switches = users;
			return;
		}
		if (m_state == State::Run && m_stopping && m_clock > 0 && m_since >= m_least && place - m_behind >= m_length)
			ready(true);
		for (int *t : {&m_asked, &m_since, &m_last, &m_for})
			*t = std::min(*t + 1, kLong);
		Keys now = users;
		if (m_state == State::Set || m_state == State::Pick) {
			now.fill(0x3f);
			const bool there = stopped(b, heard, send) && ((m_state == State::Set && !m_home) || home(b, now));
			if (m_state == State::Set) {
				m_calm = there ? m_calm + 1 : 0;
				if (m_calm >= m_sure) {
					clockSource(b, false);
					m_state = State::Idle;
				}
			} else if (there && m_asked >= m_pause && heard) {
				clockSource(b, true);
				for (const int x : {0xf3, m_next, 0xfa})
					send(uint8_t(x));
				m_asks = Asks::Start;
				m_asked = 0;
				m_clock = 0;
				m_behind = 0;
				m_state = State::Run;
			}
		} else if (m_state == State::Run) {
			if (m_asks == Asks::Start) {
				if (started(b) && at(b, kSong) != m_next)
					m_state = State::Pick; // (again, let go in the meantime or not)
			} else if (m_clock > 0 ? place - m_behind >= double(m_clock) && m_last >= m_gap : place >= 0 && m_asked >= m_draws) {
				if (m_clock == 0) {
					m_behind = m_stopping ? place : 0;
					m_since = 0;
				}
				send(uint8_t(0xf8));
				m_last = 0;
				++m_clock;
			}
		}
		if (m_state != State::Set && m_state != State::Pick)
			m_key = -1;
		b.switches = now;
	}

	// The one a note plays, as far as the unit has got (-1: none).
	int song(Board &b) const { return m_state == State::Run && m_clock > 0 && running(b) ? at(b, kSong) : -1; }
	static bool running(Board &b) { return at(b, kPlays) == 1; }
	// The song's own tempo.
	static double bpm(Board &b) { return std::clamp(double(at(b, kTempo)), 40.0, 208.0); }

private:
	enum class State { Idle, Set, Pick, Run };
	enum class Asks { Nothing, Stop, Start };
	static constexpr double kLate = 0.150; // note to first clock
	// The OS's battery RAM (Rev 19): it plays; the song's place (bit 0: found by a Start, it takes clocks); the song, its tempo; the mode (6 the sequencer)
	// and its page; REC on; GLOBAL's Clock Source, as it runs and as the page shows it (bit 1 EXT).
	static constexpr int kPlays = 0x3a44, kPlace = 0x43d3, kSong = 0x2c58, kTempo = 0x2c9d, kMode = 0x0b11, kPage = 0x0aad, kRec = 0x2c71, kClockLive = 0x1446, kClockSet = 0x3926;
	static constexpr int kStarted = 1, kSequencer = 6, kExt = 2, kRecOn = 1; // (REC's other bits: how it records, such as punch in)
	static constexpr int kSeqKey = 1 * 6 + 4, kZeroKey = 4 * 6 + 0, kRecKey = 3 * 6 + 2;
	static constexpr int kLong = 1 << 20;
	static int samples(double seconds, double rate) { return int(std::ceil(seconds * rate)); }
	static int at(Board &b, int a) { return b.ram()[size_t(a)]; }
	static void clockSource(Board &b, bool ext)
	{
		for (const int a : {kClockLive, kClockSet})
			b.ram()[size_t(a)] = uint8_t(ext ? at(b, a) | kExt : at(b, a) & ~kExt);
	}
	// The unit has done what a Song Select and a Start ask for: it hears nothing before. (An empty song stops by itself then.)
	bool started(Board &b)
	{
		if ((!running(b) || (at(b, kPlace) & kStarted) == 0) && m_asked < m_lost)
			return false;
		m_asks = Asks::Nothing;
		m_asked = 0;
		return true;
	}
	template <class Send> bool stopped(Board &b, bool heard, const Send &send)
	{
		if (m_asks == Asks::Start && !started(b))
			return false;
		if (!running(b)) // (it has left the song's place a little later)
			return (at(b, kPlace) & kStarted) == 0 || m_asked >= m_lost;
		if (m_asks != Asks::Stop || (heard && m_asked >= m_lost)) {
			clockSource(b, true); // (on its own clock it takes no Stop)
			send(uint8_t(0xfc));
			m_asks = Asks::Stop;
			m_asked = 0;
		}
		return false;
	}
	// On the sequencer's first page, REC off.
	bool home(Board &b, Keys &now)
	{
		const int key = at(b, kMode) != kSequencer ? kSeqKey : at(b, kPage) != 0 ? kZeroKey : (at(b, kRec) & kRecOn) != 0 ? kRecKey : -1;
		if (m_key >= 0 && (m_key != key || m_for >= m_press)) { // seen, or lost
			m_key = -1;
			m_for = 0;
		}
		if (key >= 0 && m_key < 0 && m_for >= m_again) {
			m_key = key;
			m_for = 0;
		}
		if (m_key >= 0)
			now[size_t(m_key / 6)] &= uint8_t(~(1 << m_key % 6));
		return key < 0;
	}

	State m_state = State::Idle;
	int m_next = 0;              // the song the last note asked for
	bool m_home = true;
	int m_wait = 0;              // samples to leave it alone
	Asks m_asks = Asks::Nothing; // what was sent and not yet done, and the samples since
	int m_asked = kLong;
	int m_calm = 0;              // samples it has been ready
	int m_key = -1, m_for = kLong; // the key pressed, and the samples since it was, or was let go
	int m_since = 0, m_last = kLong; // samples since the first and the last clock
	int64_t m_clock = 0;         // the next clock to send
	bool m_stopping = false;     // its note is let go
	double m_length = 0;         // the clocks that was held
	double m_behind = 0;         // and those it plays late, let go before its first
	int m_gap = 0, m_pause = 0, m_draws = 0, m_least = 0, m_lost = 0, m_press = 0, m_again = 0, m_sure = 0;
};

} // namespace korgm1
