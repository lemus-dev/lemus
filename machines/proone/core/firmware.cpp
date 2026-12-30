#include "firmware.h"

#include <algorithm>

namespace proone {

namespace {
// The DAC code for a key: the firmware takes the key's number (C0 = 1) and adds 12, leaving room
// for the sequencer's transposition below (TM100A 2-12). C0 is code 13: 1.083 V, 0.083 V at CV OUT.
int dacCode(int key) { return std::clamp(key + 13, 0, 63); }
// Waiting for a RECORD flick to come back before PLAY counts as PLAY [chosen].
constexpr double kFlick = 0.5;
} // namespace

void Firmware::powerOn(Board &b)
{
	const Firmware fresh{};
	*this = fresh; // a copy, not a move: the lists keep their room (POWER is on the audio thread)
	for (auto *v : {&m_order, &m_latch}) // their most, so playing takes no memory
		v->reserve(Board::kKeys);
	for (auto *v : {&m_seq1, &m_seq2})
		v->reserve(kSeqMemory);
	// At power-up SEQ 1 holds a 20-note ascending scale and SEQ 2 a 20-note descending one (owner's
	// manual 2-10). SEQ 2 is chromatic from C2 down to F0, as a unit plays it (docs/firmware.md);
	// SEQ 1 the same notes upwards [chosen].
	for (int k = 0; k < 20; ++k) {
		m_seq1.push_back(uint8_t(5 + k));
		m_seq2.push_back(uint8_t(24 - k));
	}
	b.setGate(false);
	b.setTrig(false);
	m_toPass = kScanPeriod / 2;
	m_toPoll = kT1Poll;
}

void Firmware::tick(Board &b, double dt)
{
	if (m_trigLeft > 0) {
		m_trigLeft -= dt;
		if (m_trigLeft <= 0)
			b.setTrig(false);
	}
	m_toPoll -= dt;
	while (m_toPoll <= 0) {
		m_toPoll += kT1Poll;
		pollT1(b);
	}
	m_toPass -= dt;
	while (m_toPass <= 0) {
		m_toPass += kScanPeriod / 2;
		pass(b);
	}
}

// ------------------------------------------------------------------------------------- outputs

void Firmware::writeCv(Board &b, int key)
{
	// The DAC is written only when the note changes, so a repeated note doesn't refresh it (TM100A
	// 2-12).
	const int note = key + m_transpose;
	if (note == m_dacKey)
		return;
	m_dacKey = note;
	b.latchDac(dacCode(note));
}

void Firmware::startNote(Board &b, int key, bool trigger)
{
	writeCv(b, key);
	m_gate = true;
	b.setGate(true);
	if (trigger) {
		b.setTrig(true);
		m_trigLeft = kTrigWidth;
	}
}

void Firmware::gateOff(Board &b)
{
	if (m_play == Play::Arp || m_play == Play::Seq) {
		m_gate = false;
		b.setGate(false);
	}
}

// ------------------------------------------------------------------------------------- the pass

void Firmware::pass(Board &b)
{
	// one scan of the five rows; a key changes only when two scans in a row agree (TM100A 2-11)
	std::array<bool, Board::kKeys> now{};
	for (int r = 0; r < Board::kRows; ++r) {
		const uint8_t v = b.readRow(r);
		for (int c = 0; c < 8; ++c)
			if (const int k = r * 8 + c; k < Board::kKeys)
				now[size_t(k)] = (v & (1u << c)) == 0;
	}
	std::array<std::pair<int, bool>, Board::kKeys> events;
	size_t eventCount = 0;
	for (int k = 0; k < Board::kKeys; ++k)
		if (now[size_t(k)] == m_scan[size_t(k)] && now[size_t(k)] != m_held[size_t(k)]) {
			m_held[size_t(k)] = now[size_t(k)];
			events[eventCount++] = {k, now[size_t(k)]};
		}
	m_scan = now;

	// the switch row
	const uint8_t sw = uint8_t(~b.readSwitches());
	const int bankNow = (sw & Board::kSeq1) ? 0 : (sw & Board::kSeq2) ? 1 : -1;
	const bool arpNow = (sw & (Board::kArpUp | Board::kArpUpDown)) != 0;
	const bool recordNow = (sw & Board::kRecord) != 0;
	const bool recordWas = (m_switches & Board::kRecord) != 0;
	const int bankWas = (m_switches & Board::kSeq1) ? 0 : (m_switches & Board::kSeq2) ? 1 : -1;
	m_switches = sw;
	m_arpUpDownNext = (sw & Board::kArpUpDown) != 0;

	// RECORD and the bank selector (owner's manual 2-10)
	if (bankNow != bankWas) {
		m_recording = false;
		m_restArmed = false;
		if (bankNow >= 0 && recordNow && !arpNow) {
			// RECORD first, then a bank: a new sequence
			m_recording = true;
			bank(bankNow).clear();
		}
	}
	if (m_recording && recordWas && !recordNow) {
		m_restArmed = true; // a flick to PLAY and back is a rest
		m_toFlick = kFlick;
	} else if (m_recording && !recordWas && recordNow && m_restArmed) {
		m_restArmed = false;
		record(b, kRest);
	}
	if (m_restArmed) {
		m_toFlick -= kScanPeriod / 2;
		if (m_toFlick <= 0) { // it stayed at PLAY: recording is over
			m_restArmed = false;
			m_recording = false;
		}
	}
	// the arpeggiator's latch: RECORD while holding keys; PLAY lets go
	if (arpNow && bankNow < 0 && recordNow && !recordWas) {
		m_latch.clear();
		for (int k = 0; k < Board::kKeys; ++k)
			if (m_held[size_t(k)])
				m_latch.push_back(k);
		m_latched = !m_latch.empty();
	}
	if (!recordNow || !arpNow)
		m_latched = m_latched && recordNow && arpNow;

	// what plays
	Play play = Play::Keys;
	if (bankNow >= 0 && m_recording)
		play = Play::Record;
	else if (bankNow >= 0 && !recordNow && !bank(bankNow).empty())
		play = Play::Seq;
	else if (arpNow)
		play = Play::Arp;
	if (play != m_play) {
		const Play was = m_play;
		m_play = play;
		if (was == Play::Seq)
			m_transpose = 0; // the transposition lasts while the sequence plays [chosen]
		m_gate = false;
		b.setGate(false);
		m_arpIndex = -1;
		m_arpNote = -1;
		if (play == Play::Seq) {
			// the first step at once (its GATE resets the LFO, S125B), then a step a clock
			m_seqBank = bankNow;
			m_seqIndex = -1;
			step(b);
			m_t1 = true; // the clock restarts high: the next step comes a whole period on
		}
	}
	if (m_play == Play::Seq && bankNow != m_seqBank) {
		m_seqBank = bankNow;
		m_seqIndex = -1;
	}

	for (size_t e = 0; e < eventCount; ++e) {
		const auto [k, down] = events[e];
		if (down)
			keyDown(b, k);
		else
			keyUp(b, k);
	}
	if (m_play == Play::Keys)
		keysLogic(b);
	else if (m_play == Play::Arp && m_arpIndex >= 0 && arpNotes().empty()) { // (between two notes GATE is down already)
		m_gate = false;
		b.setGate(false);
		m_arpIndex = -1; // the next key starts anew
	}
}

// ------------------------------------------------------------------------------------- keys

void Firmware::keyDown(Board &b, int k)
{
	m_order.erase(std::remove(m_order.begin(), m_order.end(), k), m_order.end());
	m_order.push_back(k);
	switch (m_play) {
	case Play::Keys:
		if (m_switches & Board::kRetrig) // RETRIG: last-note priority, every new key triggers
			startNote(b, k, true);
		break;
	case Play::Record:
		record(b, uint8_t(k));
		startNote(b, k, true); // it sounds while held
		break;
	case Play::Seq:
		// C0-C2 transpose the playing sequence by their interval from C1 (owner's manual 2-10)
		if (k <= 24)
			m_transpose = k - 12;
		break;
	case Play::Arp:
		if (m_arpIndex < 0) { // the first key: its note at once, and its GATE resets the LFO (S127B)
			const auto notes = arpNotes();
			m_arpIndex = 0;
			m_arpDir = 1;
			m_arpUpDown = m_arpUpDownNext;
			m_arpNote = notes.empty() ? k : notes.front();
			startNote(b, m_arpNote, true);
			m_t1 = true;
		}
		break;
	}
}

void Firmware::keyUp(Board &b, int k)
{
	m_order.erase(std::remove(m_order.begin(), m_order.end(), k), m_order.end());
	if (m_play == Play::Record && m_order.empty()) {
		m_gate = false;
		b.setGate(false);
	}
	if (m_play == Play::Keys && (m_switches & Board::kRetrig) && !m_order.empty())
		writeCv(b, m_order.back()); // back to the newest key still held, without a trigger [chosen]
}

void Firmware::keysLogic(Board &b)
{
	if (m_order.empty()) {
		if (m_gate) {
			m_gate = false;
			b.setGate(false);
		}
		return;
	}
	if (m_switches & Board::kRetrig)
		return; // keyDown/keyUp did it
	// NORMAL: low-note priority, single trigger: a new GATE only after every key is up (TM100A 2-11)
	int low = Board::kKeys;
	for (int k = 0; k < Board::kKeys; ++k)
		if (m_held[size_t(k)]) {
			low = k;
			break;
		}
	if (low == Board::kKeys)
		return;
	if (!m_gate)
		startNote(b, low, true);
	else
		writeCv(b, low);
}

// ------------------------------------------------------------------------------------- clock

void Firmware::pollT1(Board &b)
{
	const bool level = b.t1();
	if (level == m_t1)
		return;
	m_t1 = level;
	if (level)
		step(b);
	else
		gateOff(b);
}

Firmware::Notes Firmware::arpNotes() const
{
	Notes notes;
	for (int k = 0; k < Board::kKeys; ++k)
		if (m_held[size_t(k)] || (m_latched && std::find(m_latch.begin(), m_latch.end(), k) != m_latch.end()))
			notes.key[size_t(notes.count++)] = k;
	return notes;
}

void Firmware::step(Board &b)
{
	if (m_play == Play::Seq) {
		const auto &notes = bank(m_seqBank);
		if (notes.empty())
			return;
		m_seqIndex = (m_seqIndex + 1) % int(notes.size());
		const uint8_t n = notes[size_t(m_seqIndex)];
		if (n == kRest) {
			m_gate = false;
			b.setGate(false);
		} else
			startNote(b, n, true);
		return;
	}
	if (m_play != Play::Arp)
		return;
	const auto notes = arpNotes();
	if (notes.empty())
		return;
	const int n = int(notes.size());
	// carry on from where the last note sits in the (maybe changed) list
	int at = 0;
	while (at < n && notes[size_t(at)] < m_arpNote)
		++at;
	if (m_arpIndex < 0)
		at = -1;
	int next;
	if (!m_arpUpDown) {
		next = at + 1;
		if (at >= 0 && at < n && notes[size_t(at)] != m_arpNote)
			next = at; // the last note went: the next one up is already there
		if (next >= n) {
			next = 0;
			m_arpUpDown = m_arpUpDownNext; // a change of direction waits for the pass to end
			m_arpDir = 1;
		}
	} else {
		// UP/DOWN without repeating the top and bottom notes [chosen]
		next = at + m_arpDir;
		if (next >= n) {
			m_arpDir = -1;
			next = std::max(0, n - 2);
		}
		if (next < 0) {
			m_arpDir = 1;
			next = std::min(1, n - 1);
			m_arpUpDown = m_arpUpDownNext;
			if (!m_arpUpDown)
				next = 0;
		}
	}
	m_arpIndex = next;
	m_arpNote = notes[size_t(next)];
	startNote(b, m_arpNote, true);
}

// ------------------------------------------------------------------------------------- sequencer

void Firmware::record(Board &, uint8_t note)
{
	auto &mine = bank((m_switches & Board::kSeq2) ? 1 : 0);
	auto &other = (&mine == &m_seq1) ? m_seq2 : m_seq1;
	if (note == kRest && mine.empty())
		return; // a sequence can't start with a rest
	if (int(mine.size()) >= kSeqMemory) {
		mine.assign(1, note); // the 41st entry clears the bank to one note
		return;
	}
	if (int(mine.size() + other.size()) >= kSeqMemory && !other.empty())
		other.pop_back(); // the bank being recorded takes the other's places
	mine.push_back(note);
}

void Firmware::setSequence(int i, const std::vector<uint8_t> &notes)
{
	bank(i) = notes;
	if (int(bank(i).size()) > kSeqMemory)
		bank(i).resize(kSeqMemory);
	auto &other = bank(1 - i);
	while (int(bank(i).size() + other.size()) > kSeqMemory)
		other.pop_back();
}

std::vector<uint8_t> Firmware::saveRam() const
{
	std::vector<uint8_t> r;
	saveRam(r);
	return r;
}

void Firmware::saveRam(std::vector<uint8_t> &r) const
{
	r.reserve(4 + 2 * kSeqMemory);
	r.assign({1, uint8_t(m_seq1.size()), uint8_t(m_seq2.size()), uint8_t(m_transpose + 12)});
	r.insert(r.end(), m_seq1.begin(), m_seq1.end());
	r.insert(r.end(), m_seq2.begin(), m_seq2.end());
}

bool Firmware::loadRam(const std::vector<uint8_t> &r, uint8_t switches)
{
	if (r.size() < 4 || r[0] != 1 || r.size() != size_t(4 + r[1] + r[2]) || r[1] + r[2] > kSeqMemory)
		return false;
	m_seq1.assign(r.begin() + 4, r.begin() + 4 + r[1]);
	m_seq2.assign(r.begin() + 4 + r[1], r.end());
	m_transpose = std::clamp(int(r[3]) - 12, -12, 12);
	m_switches = switches;
	m_recording = false;
	m_restArmed = false;
	return true;
}

} // namespace proone
