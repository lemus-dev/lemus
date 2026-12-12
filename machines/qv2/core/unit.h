// The QuadraVerb 2 at the host's rate: the board (core/board.h) between models of its analog stages
// and converters (docs/research.md). No JUCE, no threads: the plugin and the tools drive it.
//
//   host in -> volts at the jacks (0 dBFS = +4 dBu) -> the INPUT LEVEL stages (U26A/C, gain
//   R_pot / 1K) -> the A/D (18-bit codes at 48 kHz) -> the board -> the D/A -> U26's differential
//   stages (gain 2) -> the OUTPUT LEVEL pot -> U18's drivers (+6 dB) -> volts back to the host's
//   scale. At other host rates the 48 kHz part runs between two resamplers.
#pragma once

#include "board.h"
#include "noise.h"
#include "resampler.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace qv2 {

class Unit {
public:
	// The host's full scale at the jacks: 0 dBFS = +4 dBu, a sine's peak.
	static constexpr double kVoltsFS = 1.736;
	// The A/D's full scale at U26A/C's outputs: the SAA7360 reads 1 V rms at its buffer amplifier's
	// output as -1 dBFS (its data sheet, note 12, with VDACP - VDACN = 5 V), and that buffer inverts
	// at R43/R80 = 10K/12K (R45/R81 on the right): 1.414 x 1.122 / 0.833 = 1.904 V peak.
	static constexpr double kAdcVoltsFS = 1.904;
	// The D/A's full scale at U26D/B's inputs: the maximum output, +17.5 dBu (8.43 V peak, p. 99),
	// over U26's 2 and U18's 2 with the OUTPUT LEVEL pot at full. An assumption likewise.
	static constexpr double kDacVoltsFS = 8.43 / 4.0;
	// The longest delay: 256K words at 48 kHz, 5.46 s.
	static constexpr double kSettleSeconds = 5.6;

	explicit Unit(std::vector<uint8_t> rom);

	Board &board() { return *m_board; }

	// The POWER switch on: the 80C31 from reset with the RAM as the battery kept it; the banner and
	// the program's load run through without audio (`seconds` of the unit's time).
	void powerOn(double seconds = 1.5);
	// The service manual's reinitialization (§7: power up holding PROGRAM, COMPARE and BLOCK left):
	// the RAM cleared and set up as at the factory, without audio.
	void reinitialize();
	void runSilent(double seconds);

	void prepare(double hostRate);
	int latency() const { return m_latency; }
	// The latency prepare(hostRate) sets, without preparing (safe while the unit runs or prepares on
	// another thread).
	static int latencyAt(double hostRate);
	// Stereo in, stereo out; the buffers may alias.
	void process(const float *inL, const float *inR, float *outL, float *outR, int n);

	// The INPUT LEVEL knobs (concentric, left and right) and OUTPUT LEVEL, rotations 0-1.
	// Unity: the input stages at a gain of 1 (the pot's 10 % share), the output where a dry program
	// comes out at the level it went in (2 x 2 x 0.2258 x the D/A's 2.1075 V over the A/D's 1.904 V).
	double inputPotL = 1.0 / 3.0, inputPotR = 1.0 / 3.0, outputPot = 0.5446;

	// Sleep (effects: the input under -200 dBFS): once the input has been silent longer than the
	// longest delay and the output has settled to a steady hiss, DSP1 and the analog stages stop with
	// the delay memory as it is; the 80C31 runs on; the hiss goes on as a noise filter fitted to the
	// last idle output. Any input, key or MIDI byte wakes it.
	bool asleep() const { return m_asleep; }
	void wake()
	{
		m_asleep = false;
		m_quiet = 0;
		m_hissTail.levels.clear();
	}
	void setIdleSleep(bool on) { m_idleSleep = on; }

private:
	void dspSample(double inL, double inR, double &outL, double &outR);

	std::unique_ptr<Board> m_board;
	double m_hostRate = 48000;
	bool m_direct = true; // the host at 48 kHz: no resampling
	int m_latency = 0;
	std::unique_ptr<Resampler> m_inL, m_inR, m_upL, m_upR;
	std::vector<float> m_bufL, m_bufR, m_wetL, m_wetR;
	std::deque<float> m_fifoL, m_fifoR;

	struct FirstOrder { // y = b0 x + b1 x1 - a1 y1
		double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
		double operator()(double x)
		{
			const double y = b0 * x + b1 * x1 - a1 * y1;
			x1 = x;
			y1 = y;
			return y;
		}
		void reset() { x1 = y1 = 0; }
	};
	FirstOrder m_inCoupL, m_inCoupR;   // C16/C10 4.7u into the A/D's input (R80/R81 12K)
	FirstOrder m_adcHpL, m_adcHpR;     // the SAA7360's DC filter (HPEN high): first order, 1.7 Hz
	FirstOrder m_outCoupL, m_outCoupR; // C26/C30 4.7u into the OUTPUT LEVEL pot (10K)

	Noise m_noise{0x2545f491u};
	double m_adcNoise = 0, m_dacNoise = 0; // rms, in codes and volts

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

	bool m_idleSleep = true, m_asleep = false;
	int m_quiet = 0, m_settleSamples = 1;
	double m_heldDebt = 0; // 48 kHz samples owed to the 80C31 while asleep
};

} // namespace qv2
