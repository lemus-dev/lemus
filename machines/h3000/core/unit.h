// The H3000 at the host's rate: the board (core/board.h) between models of its analog stages and
// converters (schematic sheets 13-15, private docs analog-notes.md). No JUCE, no threads: the plugin
// and the tools drive it.
//
// The analog side runs at 4 x 44.1 kHz, the input and output samples of the converters' clocks on
// that grid:
//   host in -> volts across the input XLR (0 dBFS = +22 dBu, a sine's peak: +4 dBu at -18 dBFS)
//   -> the balanced receiver (U2A) -> the INPUT level MDAC (AD7524) -> pre-emphasis (U4A)
//   -> dry tap (U4B, x7.8) and the Murata low-pass -> the summer with the analog feedback (U6A)
//   -> the CX20018's sample/hold: 16-bit codes, right at the period's start, left half a period
//   before -> the board -> the PCM53s (each a step at its own clock edge, core/dacout.h)
//   -> the deglitcher (AD7512 track/hold) -> x0.47 -> the AFL811WF low-pass -> sin x/x (U29A) = wet
//   -> the feedback MDAC (AD7524) back to the summer, and the AD7528 wet/dry mix -> de-emphasis
//   -> the NE5532 drivers -> K1 (bypass: the input XLR wired to the output) -> volts to the host.
#pragma once

#include "board.h"
#include "dacout.h"
#include "noise.h"
#include "resampler.h"

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace h3000 {

class Unit {
public:
	static constexpr double kRate = 4 * kSampleRate; // the analog model's rate, 176.4 kHz
	// The host's full scale across an XLR: the level standard's nominal input, +4 dBu (1.736 V
	// peak), at -18 dBFS.
	static constexpr double kVoltsFS = 1.736 * 7.943282347242815;
	// The CX20018's full scale at its integrator: Iset To (2^16 - 1) / (32 C_SH) (its data sheet,
	// p. 50), Iset = 6.2 V / R71 39K (CR5 to the pin, taken at ground), To = 1 / 36.69 MHz, C19
	// 1800 pF: 4.93 V p-p.
	static constexpr double kAdcVoltsFS = 2.465;
	// The PCM53's full scale (20 V p-p, the technical reference).
	static constexpr double kDacVoltsFS = 10.0;
	// The Murata modules' insertion loss, unpublished. In: 6 dB, a doubly terminated LC ladder's,
	// which puts +4 dBm at the levels' 0 dB 1.0 dB under the A/D's full scale, the manual's THD
	// condition (1.8 dB under, with the input legs' R2/R3 divider). Out: what brings +4 dBm at
	// 1 kHz out at +20 dBm with the levels at 0 dB, a program at unity (the service manual's
	// distortion test): -11.5 dB. With the reset's levels (-8 dB in and out) the unit is then at
	// unity.
	static constexpr double kMurataInGain = 0.5;
	static constexpr double kMurataOutGain = 0.2430 * 1.1;
	// The delay memory: 64K words at 44.1 kHz, 1.49 s.
	static constexpr double kSettleSeconds = 1.6;

	explicit Unit(Board::Roms roms);

	Board &board() { return *m_board; }

	// POWER on: the brain from reset with the NVRAM as the battery kept it; the banner and the
	// program's load run without audio (`seconds` of the unit's time).
	void powerOn(double seconds = 6.0);
	// The factory's reinitialization (manual: hold FUNCTION at power-up): "Remove all presets ?"
	// Yes, "Reset the Operating System ?" Yes. Without audio.
	void reinitialize();
	void runSilent(double seconds);

	void prepare(double hostRate);
	int latency() const { return m_latency; }
	static int latencyAt(double hostRate);
	// Stereo in, stereo out; the buffers may alias.
	void process(const float *inL, const float *inR, float *outL, float *outR, int n);

	// Jumpers Jmp1-Jmp4: fitted (true, the factory's) for +4 dBm inputs, open for -10 dBm.
	bool plusFour = true;

	// Sleep: once the input has been silent longer than the delay memory and the output has
	// settled to a steady hiss, the PELs and the analog stages stop as they are; the brain runs on;
	// the hiss goes on as a noise filter fitted to the last idle output. Any input, key or MIDI
	// byte wakes it.
	bool asleep() const { return m_asleep; }
	void wake()
	{
		m_asleep = false;
		m_quiet = 0;
		m_hissTail.levels.clear();
	}
	void setIdleSleep(bool on) { m_idleSleep = on; }

	// The INPUT LEVELS bars: the LM3915s' lit LEDs (0-10), left and right. Their input is U29D's
	// peak detector (R99/R100 off the dry mix: 2.79 x the pre-emphasized input, C100 charged through
	// R88 100R: 10 us); full scale 3.125 V (R11/R12 on the LM3915's reference), 3 dB a LED.
	int meterLeds(int ch) const;

	// Tools (tools/spice/suite.py): each modelled analog stage's gain (dB) and phase (degrees) at
	// `hz`, from the coefficients the model runs, with the stage's fixed gains, polarities as drawn.
	struct StageResponse {
		const char *name;
		double db, deg;
	};
	static std::vector<StageResponse> stageResponses(double hz);

private:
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
	struct Biquad { // transposed direct form II
		double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
		double operator()(double x)
		{
			const double y = b0 * x + s1;
			s1 = b1 * x - a1 * y + s2;
			s2 = b2 * x - a2 * y;
			return y;
		}
		void reset() { s1 = s2 = 0; }
	};
	struct Murata {
		std::array<Biquad, 5> s;
		double operator()(double x)
		{
			for (auto &b : s)
				x = b(x);
			return x;
		}
		void reset()
		{
			for (auto &b : s)
				b.reset();
		}
	};
	struct Channel {
		FirstOrder inCoupling; // C1/C6 10u into the 110K legs
		Biquad pre;            // U4A (C13 across R16 included)
		Murata in, out;        // U5/U12, U28/U34
		FirstOrder track;      // the deglitcher's track pole (R91, C96)
		FirstOrder outCoupling; // C102 10u into R95 10K
		Biquad sinx;           // U29A
		FirstOrder fbPole;     // U29C: the AD7524's Rfb with C109
		FirstOrder de;         // R101, R102, C113, R108
		FirstOrder hotPole, coldPole; // U33A's R103/C114, U33B's R107/C115
		double sh = 0;         // the sample/hold's input, last point
		double shHeld = 0;     // the left: sampled half a period early
		double fb = 0;         // the feedback MDAC's output, last point
		double vu = 0;         // C100's volts, the meter's peak hold
		std::array<double, 16> dryLine{}, xLine{}; // the dry mix and the XLR, kept for the D/A's lag
		void reset();
	};

	void prepareFilters();
	static void prepareChannel(Channel &c);
	double inputPoint(Channel &c, double x, uint8_t levelIn);
	double outputPoint(Channel &c, double dac, double dry, uint8_t dryCode, uint8_t wetCode, uint8_t fbCode);
	void period(); // four points per channel in m_in*, four out to m_out*

	std::unique_ptr<Board> m_board;
	DacOut m_dac;
	std::array<Channel, 2> m_ch;
	int m_point = 0; // ring position in dryLine/xLine

	double m_hostRate = 44100;
	bool m_direct = false; // the host at 176.4 kHz: no resampling
	int m_latency = 0;
	std::unique_ptr<Resampler> m_inL, m_inR, m_upL, m_upR;
	std::vector<float> m_bufL, m_bufR, m_wetL, m_wetR;
	std::deque<float> m_pendL, m_pendR; // analog-rate input points not yet run
	std::deque<float> m_fifoL, m_fifoR; // host-rate output

	Noise m_noise{0x51ed270bu};
	double m_adcNoise = 0, m_dacNoise = 0, m_outNoise = 0; // rms: codes, volts, volts
	double m_vuAttack = 0, m_vuRelease = 0; // per analog point

	struct HissTail {
		static constexpr int kOrder = 10;
		std::vector<float> ring[2];
		size_t pos = 0;
		double blockSum = 0;
		int blockCount = 0, blockLen = 4410;
		std::vector<double> levels; // dB, the last 16 blocks
		double a[2][kOrder + 1]{}, gain[2]{}, y[2][kOrder]{};
		void prepare(double rate);
		void push(float l, float r);
		bool steady() const; // two halves of 0.8 s within 1 dB, under -40 dBFS
		void fit();
		void render(Noise &n, float &l, float &r);
	} m_hissTail;

	bool m_idleSleep = true, m_asleep = false;
	int m_quiet = 0, m_settleSamples = 1;
	double m_heldDebt = 0; // 44.1 kHz periods owed to the brain while asleep
};

} // namespace h3000
