// The Vortex at the host's rate: the board (core/board.h) between its analog stages and the CS4216's
// converters (docs/circuit.md). No JUCE, no threads: the plugin and the tools drive it.
//
//   host in -> volts at the jacks (0 dBFS = +4 dBu) -> 125 kHz (core/analog.h's rate) -> C74 and
//   the INPUT pot R86, D16/D18, U34 (gain 21, the pre-emphasis), R88/C58 -> the A/D's input gain and
//   clipping -> its decimation filter to 31.25 kHz (core/resampler.h) and its noise -> the board ->
//   the D/A's attenuation and noise -> its interpolation filter to 125 kHz -> the de-emphasis and
//   U32 (inverting, gain 2), R78/R69, C48 -> the host's rate, volts back to its scale.
#pragma once

#include "analog.h"
#include "board.h"
#include "noise.h"
#include "resampler.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace vortex {

class Unit {
public:
	// The host's full scale at the jacks: 0 dBFS = +4 dBu, a sine's peak (as the other effects).
	static constexpr double kVoltsFS = 1.736;
	// The CS4216's full scale both ways: 2.8 V peak to peak about REFBUF (its data sheet).
	static constexpr double kCodecFS = 1.4;
	// The delay memory: 64K words at 31.25 kHz.
	static constexpr double kMemorySeconds = 65536.0 / kSampleRate;

	explicit Unit(std::vector<uint8_t> rom);

	Board &board() { return *m_board; }
	const Board &board() const { return *m_board; }

	// Power on: the DSP boots from reset (display test, ROM, DRAM and codec tests), `seconds` of the
	// unit's time run through without audio. Whatever the board's switches hold is held from reset
	// (REGISTER/PRESET and A/B: the user diagnostics).
	void powerOn(double seconds = 1.0);
	// The 93C66 as a unit left the factory: the 16 presets copied into the registers, A and B (the
	// owner's manual, "Using Registers"). Done as the service manual does it, through the firmware:
	// powered on holding REGISTER/PRESET and A/B, test C (EEPROM initialize, as the knob's table
	// has it; the test descriptions swap C and d), test 9 (exit). A power-on comes next. About 5 s
	// of the unit's time.
	void factoryInitialize();
	void runSilent(double seconds);

	void prepare(double hostRate);
	int latency() const { return m_latency; }
	// The latency prepare(hostRate) sets, without preparing.
	static int latencyAt(double hostRate);
	// Stereo in, stereo out; the buffers may alias.
	void process(const float *inL, const float *inR, float *outL, float *outR, int n);

	// The INPUT knob (R86, both channels), rotation 0-1.
	double inputPot = 0.3;

	// Sleep (an effect: the input under -200 dBFS): once the input has been silent longer than the
	// delay memory, the panel has stopped changing and the output has settled to a steady hiss, the
	// board stops with its memory as it is and the hiss goes on as a noise filter fitted to the last
	// idle output. Any input or panel move wakes it.
	bool asleep() const { return m_asleep; }
	void wake();
	void setIdleSleep(bool on) { m_idleSleep = on; }

	// The board, for sessions (the analog stages restart from rest).
	std::vector<uint8_t> saveState() const { return m_board->saveState(); }
	void saveState(std::vector<uint8_t> &into) const { m_board->saveState(into); }
	bool loadState(const std::vector<uint8_t> &s);

	// Output samples taken before the converters had made them (tests: always 0).
	int64_t underruns() const { return m_underruns; }

	// A rotation of the INPUT pot as a share of its track (audio taper, 10 % at mid).
	static double potShare(double rotation);

private:
	struct Channel {
		analog::Cascade couplingIn, preEmphasis, antiAlias; // C74 into the pot; U34; R88/C58
		analog::Cascade output, outCoupling;               // R70 ... U32; R78/R69, C48 into R64
		void reset();
	};

	void frame(); // one codec frame: the A/D's words in, the board, the D/A's out
	void inputSample(int channel, float x, double share);
	void watchPanel();

	std::unique_ptr<Board> m_board;
	double m_hostRate = 48000;
	int m_latency = 0;
	// per channel: host to the analog rate, the A/D's decimation to the codec's, the D/A's
	// interpolation to the analog rate, the analog rate to the host's
	std::unique_ptr<Resampler> m_up[2], m_dec[2], m_int[2], m_down[2];
	Channel m_ch[2];
	// the A/D's samples waiting for a frame, the D/A's host-rate samples waiting to go out
	std::array<float, 8> m_adcQueue[2]{};
	int m_adcCount[2]{};
	std::vector<float> m_fifo[2];
	size_t m_fifoRead = 0, m_fifoWrite = 0, m_fifoMask = 0;
	int64_t m_underruns = 0;

	Noise m_noise{0x5f3759dfu};
	double m_adcNoise = 0, m_dacNoise = 0; // rms: codes, volts

	struct HissTail {
		static constexpr int kOrder = 10;
		std::vector<float> ring[2];
		size_t pos = 0;
		double blockSum = 0;
		int blockCount = 0, blockLen = 4800;
		std::vector<double> levels; // dB, the last 16 blocks
		double a[2][kOrder + 1]{}, gain[2]{}, y[2][kOrder]{};
		void prepare(double rate);
		void push(float l, float r);
		bool steady() const; // 16 blocks within 1 dB, under -40 dBFS
		void fit();
		void render(Noise &n, float &l, float &r);
	} m_hissTail;

	// the panel's latch values seen in this tenth of a second and the last: steady when the same
	std::array<uint16_t, 16> m_seen{};
	int m_seenCount = 0, m_seenFrames = 0;
	uint64_t m_lastPanelSig = 1;
	int m_panelSteadyBlocks = 0;

	double m_share = -1; // the pot's share as it was at the end of the last block (-1: none yet)

	bool m_idleSleep = true, m_asleep = false;
	int64_t m_quiet = 0, m_settleSamples = 1;
};

} // namespace vortex
