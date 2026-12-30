// The Pro-One's keyboard, arpeggiator and sequencer program. The real one is 1 KB of mask ROM in
// the 8021 (SCI 1-039) that nobody has read yet; this one is ours, written to what TM100A and the
// owner's manual say the unit does (docs/firmware.md: every documented behaviour, and each choice
// made where they are silent). It sees the unit only through the board's ports (core/board.h), so
// a real dump can replace it unchanged.
#pragma once

#include "board.h"

#include <array>
#include <cstdint>
#include <vector>

namespace proone {

class Firmware {
public:
	// The main loop's pass: two scans of the matrix, compared (TM100A 2-11), the switch row, the
	// note logic. Fig. 2-6's scope photo shows row 0's strobe about every 10 ms.
	static constexpr double kScanPeriod = 10e-3;
	// T1 (the clock) is checked between the rows' scans [chosen].
	static constexpr double kT1Poll = 1e-3;
	// TRIG: P23 pulled low briefly, AC-coupled by C157 [chosen width].
	static constexpr double kTrigWidth = 200e-6;
	static constexpr int kSeqMemory = 40; // notes and rests, shared by SEQ 1 and SEQ 2
	static constexpr uint8_t kRest = 0xff;

	// Power-on: RAM cleared, the two sequences preprogrammed as scales, outputs low.
	void powerOn(Board &b);
	// Runs for dt seconds (a host sample or so): the passes, T1 polls and TRIG pulses due in it.
	void tick(Board &b, double dt);

	// What the unit keeps while powered (the session saves it; power-off clears it).
	std::vector<uint8_t> saveRam() const;
	void saveRam(std::vector<uint8_t> &r) const; // into r, which takes no memory once it has held one
	// With the session's switches (Board::SwitchBit), which none has moved from: RECORD on in it starts no new recording.
	bool loadRam(const std::vector<uint8_t> &ram, uint8_t switches);

	// For tests and the panel.
	const std::vector<uint8_t> &sequence(int bank) const { return bank == 0 ? m_seq1 : m_seq2; }
	int transpose() const { return m_transpose; }
	bool latched() const { return m_latched; }
	// The keyboard's stored notes as the firmware writes them (key 0 = C0): for tests.
	void setSequence(int bank, const std::vector<uint8_t> &notes);

private:
	enum class Play { Keys, Arp, Seq, Record };

	void pass(Board &b);
	void pollT1(Board &b);
	void step(Board &b);         // a clock rising edge: the next arp or sequencer step
	void gateOff(Board &b);      // a clock falling edge, in ARP and SEQ
	void startNote(Board &b, int key, bool trigger);
	void writeCv(Board &b, int key);
	void keyDown(Board &b, int k);
	void keyUp(Board &b, int k);
	void keysLogic(Board &b);    // NORMAL and RETRIG playing
	void record(Board &b, uint8_t note);
	// The keys an arpeggio plays, lowest first (nothing here takes memory: the audio thread).
	struct Notes {
		std::array<int, Board::kKeys> key{};
		int count = 0;
		bool empty() const { return count == 0; }
		int size() const { return count; }
		int front() const { return key[0]; }
		int operator[](size_t i) const { return key[i]; }
	};
	Notes arpNotes() const;
	std::vector<uint8_t> &bank(int i) { return i == 0 ? m_seq1 : m_seq2; }

	// time
	double m_toPass = 0, m_toPoll = 0, m_trigLeft = 0;
	// keys: the accepted map, the last raw scan, and press order (for last-note priority)
	std::array<bool, Board::kKeys> m_held{}, m_scan{};
	std::vector<int> m_order;
	uint8_t m_switches = 0;
	bool m_t1 = false;
	int m_dacKey = -1000; // the note on the DAC (key + transpose), to write only on a change
	bool m_gate = false;
	Play m_play = Play::Keys;

	// arpeggiator
	bool m_latched = false;
	std::vector<int> m_latch;
	int m_arpIndex = -1, m_arpDir = 1;
	bool m_arpUpDown = false, m_arpUpDownNext = false;
	int m_arpNote = -1;

	// sequencer: SEQ 1 and SEQ 2 share 40 places
	std::vector<uint8_t> m_seq1, m_seq2;
	int m_seqBank = -1, m_seqIndex = -1, m_transpose = 0;
	bool m_recording = false, m_restArmed = false;
	double m_toFlick = 0;
};

} // namespace proone
