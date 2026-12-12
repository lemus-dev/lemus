// Voice mode: the factory sounds played from MIDI without the program ROMs (CONTRIBUTING, "ROMs").
// No CPU runs; MIDI notes start voices on the µC directly, as OS 2.6 starts them, from the sound
// ROMs' own directory: 19-byte records backwards from the end of MS2 (bank 0) and MS4 (bank 1),
// each: the loop counter reload, the loop address, the length counter (minus the length), the start
// address (16 bits big-endian each), the tuning (80h none, 8 a semitone), the output channel (bits
// 2-0 of the next byte), a byte not used here, the name (7 characters, backwards), the sound's
// number.
//
// What the OS adds, measured on OS 2.6 after its Clear All Memory and kept here as facts of its
// defaults: MIDI notes 36-59 to the 24 sounds; each sound's level for a full velocity, and the
// velocity's law (level = max(velocity / 4, 2) minus the sound's distance from 31; none at 0 or
// below); the hi-hats' and cymbals' decays (the level stepped down by one each so many ticks of the
// OS's 1.2288 ms housekeeping tick, 32 frames, after a hold of whole steps); the timing (the bytes at
// 31 250 baud, the note taken on the first tick at least 12 frames after its last byte, the voice
// started 16 frames after that tick: 2.0-3.2 ms, the OS's 2.0-3.3); the dynamic filters' GAIN line
// held low for 9.4 ms at each ch1 or ch2 start. The pitch codes follow round(128 x 2^(semitones /
// 12)) - 1, as the OS's own table does. No JUCE.
#pragma once

#include "sp12/core/board.h"

#include <array>
#include <string>
#include <vector>

namespace sp12 {

class VoiceMode {
public:
	struct Sound {
		std::string name;
		int bank = 0, channel = 0;
		uint16_t start = 0, lengthCounter = 0xfffd, loopReload = 0xfffd, loopStart = 0;
		int semitones = 0;
		bool valid = false;
	};

	// Reads the directories; false if the images don't hold the 24 factory sounds.
	bool load(const std::array<std::vector<uint8_t>, 6> &soundRoms);
	const std::array<Sound, 24> &sounds() const { return m_sounds; }

	// A MIDI byte (channel 1, as the OS's default), arriving now.
	void midi(uint8_t byte);
	// Each frame, before the board runs it: decays and the GAIN lines.
	void frame(Board &board);
	void reset();

	static constexpr int kFirstNote = 36;

private:
	void parse(uint8_t byte);
	void start(Board &board, int note, int velocity, int64_t tick);

	std::array<Sound, 24> m_sounds{};
	// the bytes on the serial line: each with the frame its stop bit ends in
	struct Byte {
		double done;
		uint8_t value;
	};
	std::vector<Byte> m_line;
	double m_lineFree = 0; // the frame the line is free from
	// running status
	uint8_t m_status = 0, m_data[2]{};
	int m_count = 0;
	// notes taken, waiting for their tick
	struct Pending {
		int note, velocity;
		int64_t tick, at;
	};
	std::vector<Pending> m_pending;
	// per channel: the sound playing, its level, its decay's next step (frames) and step length
	struct Voice {
		int sound = -1, level = 0;
		int64_t nextStep = -1;
		int stepFrames = 0;
	};
	std::array<Voice, 8> m_voices{};
	int64_t m_frame = 0;
	std::array<int64_t, 2> m_gainUntil{-1, -1}; // GAIN1, GAIN2 low until this frame
};

} // namespace sp12
