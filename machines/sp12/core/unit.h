// The SP-12 as a whole (no JUCE): the board, the analog path, the sample input, the dynamic
// buttons, all at the host's rate. A frame is 38.4 µs (128 Z-80 clocks); the analog path runs at
// 8 samples a frame and is decimated to the host rate for the MIX OUT, the eight channel outputs
// and METR OUT.
#pragma once

#include "sp12/core/analog.h"
#include "sp12/core/board.h"
#include "sp12/core/hiss.h"
#include "sp12/core/sampling.h"
#include "sp12/core/voicemode.h"

#include <cstddef>
#include <array>
#include <memory>
#include <vector>

namespace sp12 {

// The images the unit runs: the program EPROMs, the six factory sound ROMs, the level PROM.
struct Roms {
	std::vector<uint8_t> program;              // SP12 A (16 KB) then SP12 B (8 KB)
	std::array<std::vector<uint8_t>, 6> sound; // MS1, MS2, MS3, MS4, LS12, LS34
	std::vector<uint8_t> logProm;              // IC88, 32 bytes
};

class Unit {
public:
	explicit Unit(const Roms &roms);

	// From reset. `ahead`: the firmware's start-up run here, as fast as it runs, no audio (about 2 s
	// of its time), for a session load (a load is not a power-on); otherwise the start-up runs as
	// the host plays, in real time, as POWER switched on.
	void powerOn(bool ahead = true);
	// A new unit, as it leaves the factory: memory cleared with the firmware's own SET-UP 23 /
	// 12 (Clear All Memory), then a power-on. Runs headless, as fast as it can.
	void clearAllMemory();
	// Runs the board headless for `seconds` of its time.
	void runHeadless(double seconds);

	void prepare(double hostRate, int mostSamples = 4096); // (a block's)
	double rate() const { return m_rate; }
	int latency() const;

	// n host samples: the mix, and each channel output / METR OUT whose pointer is set (8 + 1).
	// `in`: the SAMPLE input (null: silence).
	void process(const float *in, float *mix, float *const *channels, float *metronome, int n);

	// MIDI in, by the byte: to the SIO, or in voice mode to the voices.
	void midi(uint8_t byte);
	// Without the program ROMs: the factory sounds from MIDI, no CPU (core/voicemode.h).
	bool voiceMode() const { return !m_board.cpuRuns(); }

	// The panel.
	Board &board() { return m_board; }
	Analog &analog() { return m_analog; }
	SampleInput &sampleInput() { return m_input; }
	// A play button: `force` 0-1 is how hard (the piezo pickup under the panel hears it).
	void pad(int n, bool down, double force = 1.0);
	void key(int key, bool down);
	void slider(int n, double v) { m_board.setSlider(n, v); }
	double samplePot = 0.5; // SAMPLE GAIN, 0-1 rotation
	bool asleep() const { return m_asleep; }
	void wake() { m_wakeFrames = 64; }
	uint64_t unconverged() const { return m_analog.unconverged(); }

	static const int kPadKeys[8];

private:
	void frame();

	Board m_board;
	Analog m_analog;
	double m_rate = 48000;
	Decimator m_dMix, m_dMet;
	std::array<Decimator, 8> m_dCh;
	// The decimators' samples waiting for the host's blocks: one ring each (0 the mix, 1 the
	// metronome, 2-9 the channels), sharing a head and a count, as every decimator makes the same
	// number of samples; the capacity a power of two, grown when a block needs more.
	static constexpr int kQueues = 10;
	std::array<std::vector<float>, kQueues> m_q;
	size_t m_qHead = 0;
	size_t m_have = 0; // samples queued (the same in every queue)
	void growQueues(size_t need);
	bool m_wantCh[8]{};
	bool m_wantMet = false;
	bool m_asleep = false;
	int m_wakeFrames = 0;
	int m_zeroIn = 0; // analog samples of exact silence fed since the path settled
	// the dynamic buttons' peak detector (analog.md: R6 2.2M x C4 0.02 µF = 44 ms)
	double m_dynamic = 0;
	// the SAMPLE input to the SAR
	SampleInput m_input;
	Hiss m_hiss;
	VoiceMode m_voice;
};

} // namespace sp12
