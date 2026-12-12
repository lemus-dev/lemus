// The SP-12's audio path after the sound memory (docs/circuit/analog.md): the AD7541 12-bit DAC
// and the AD7524 level MDAC, the 4051 demultiplexer onto eight 4700 pF hold capacitors, the
// channel filters (ch1-2 the SSM2044 "dynamic" filters keyed by the GAIN latch bits, ch3-6 the
// fixed 5th-order low-passes, ch7-8 none), the 1k/22k output network, the mix amp with its MIX
// pot, and the metronome. It runs at 8 samples a frame (one per µC slot, 208 333 Hz), so each
// channel's hold is refreshed at its own slot and the hold steps keep their images; the unit
// decimates to the host's rate. Volts throughout. No JUCE.
#pragma once

#include "sp12/core/board.h"

#include <cstddef>
#include <array>
#include <cstdint>
#include <limits>
#include <vector>

namespace sp12 {

constexpr int kSlots = 8;
constexpr double kAnalogRate = kFrameRate * kSlots; // 208 333.3 Hz
constexpr int kFixedSteps = 4;                      // the fixed filters' steps a slot (833 kHz)

// Part values that are set by a trim or vary unit to unit.
struct Calibration {
	// CD4051B on-resistance at VDD - VEE = 20 V (TI CD4051B data sheet, typ. 125 ohm at 15 V): the
	// hold caps charge through it for the 2.25 µs the switch is on (uc.md 4.5).
	double ronOhms = 125.0;
	// RT6 (ch1) / RT5 (ch2): set so the filter, Q forced from +15 V through R111 4.7k, oscillates
	// at 1.3 kHz with its GAIN line high (service manual, trim procedure; analog.md 6). The trim is
	// the filter's rest pole, found by running the procedure on the model.
	double oscTrimHz = 1300.0;
	// The fixed filters' ceramic caps (C2-C5 of ch3-6: 0.01 µF and 1000 pF, analog.md 3.2) against
	// their printed values. Three recorded units fit 0.93, 0.87 and 0.89 (their ch3-6 brighter
	// above 8 kHz than the drawn values give, each channel alike, ch7 flat: docs/improvements.md,
	// 2026-11-30); class-2 ceramics lose value as they age, and -20 % is within their tolerance.
	double ceramicScale = 0.90;
};

// The SSM2044 as E-mu wired it (analog.md 3.1): four transconductance stages sharing the control
// current, C1-C3 0.01 µF and C4 820 pF, no resonance (the Q pin floats in use), the 33k/200 ohm
// input pad, the current output into 15k || 470 pF through 10 µF / 3.3k.
class Ssm2044 {
public:
	void reset();
	void setRate(double rate) { m_t = 1.0 / rate; }
	// The FREQ pin voltage, as the GAIN-keyed RC sets it.
	void setFreqVolts(double v);
	// In: the hold buffer's volts; out: +CNLO volts.
	double process(double in);
	// Every state exactly zero: with a zero input the step leaves them so and puts out zero, so
	// it is skipped (the same samples, for none of the work).
	bool idle() const
	{
		for (int i = 0; i < 4; ++i)
			if (m_v[size_t(i)] != 0 || m_f[size_t(i)] != 0)
				return false;
		return m_hp == 0 && m_hpIn == 0 && m_lp == 0 && m_in == 0;
	}
	// The Q pin's current (A): none in use (the pin floats); the trim procedure feeds it from
	// +15 V through R111 4.7k. The feedback's gain is IQ / 106 µA (the SSM2044 oscillates at about
	// 425 µA with four equal poles, a loop gain of 4).
	void setQCurrent(double amps) { m_k = amps / 106.25e-6; }
	// Iterations that ended without converging, since the last reset (tools/corners).
	uint64_t unconverged = 0;
	// The C1-C3 stages' pole frequency at the trim point (Hz), set by the calibration.
	double restPoleHz = 828.0;
	double restFreqVolts = -0.020;
	double poleHz() const { return m_poleHz; }

private:
	double stage(int i, double in);
	double m_t = 1.0 / kAnalogRate;
	double m_poleHz = 828.0;
	double m_lastV = std::numeric_limits<double>::quiet_NaN(); // setFreqVolts's last input
	std::array<double, 2> m_lastRest{};                         // and the rest it was set against
	std::array<double, 4> m_v{}, m_f{}; // stage voltages; f(u - v) at the last step
	std::array<double, 4> m_w{};        // stage angular frequencies (rad/s)
	double m_in = 0;
	double m_hp = 0, m_hpIn = 0, m_lp = 0;
	double m_k = 0; // the Q feedback's gain
};

class Analog {
public:
	Analog();
	void reset();
	void setCalibration(const Calibration &c);

	// The panel's pots, 0-1 rotation (both 10k log).
	double mixPot = 0.75;
	double metronomePot = 0.5;
	// Individual outputs plugged: the jack's switch takes the channel off the mix.
	std::array<bool, 8> plugged{};
	// The MIX pot's resistance in the mix amp's feedback (ohms).
	double mixFeedbackOhms() const;

	// One frame: the board's sample-and-hold inputs and the latch at 88h (GAIN bits, metronome).
	// Writes kSlots samples to `mix`, and to out[c] for each channel whose pointer is set.
	void runFrame(const FrameOut &f, uint8_t latch88, float *mix, float *const *out, float *metronome);

	// The hold capacitors (volts) and the channel outputs: tools.
	const std::array<double, 8> &holds() const { return m_hold; }
	Ssm2044 &dynamicFilter(int n) { return m_ssm[size_t(n)]; }
	// True when every hold is 0 V and every filter has settled to 0: the sound is exact zeros.
	bool settled() const;
	// Asleep: the holds and filters at exact zero; the dynamic filters' control capacitors go on
	// charging or discharging with the GAIN lines (idleFrame), as they do in the unit.
	void quiesce();
	void idleFrame(uint8_t latch88);
	uint64_t unconverged() const { return m_ssm[0].unconverged + m_ssm[1].unconverged; }

	// 0 dBFS at the outputs (MIX OUT, the channel jacks, METR OUT): 2 V, so the default kit's
	// loudest voice by peak (TOM 4 at its default level, MIX VOLUME at the plugin's default) peaks
	// near -6 dBFS (RULES.md, the level standard); the jacks keep their level against the mix.
	static constexpr double kOutVoltsFullScale = 2.0;
	// 0 dBFS at the SAMPLE input: 10 V, so 0 VU at -18 dBFS is about +4 dBu, the line level its
	// +00 dB preamp setting takes.
	static constexpr double kInVoltsFullScale = 10.0;
	// The fixed filter of channel ch (2-5, i.e. ch3-ch6) at hz: its gain in dB as discretised
	// (tools/spice compares it with ngspice's AC analysis of the drawn network).
	double fixedFilterDb(int ch, double hz) const;
	// The dynamic filters' trim procedure on the model: the oscillation's frequency for a rest pole.
	static double trimOscillation(double poleHz);
	double restPoleHz() const { return m_ssm[0].restPoleHz; }

private:
	struct Lowpass5 { // the 5th-order fixed filter, as a direct-form-II-transposed IIR
		std::array<double, 6> b{}, a{};
		std::array<double, 5> z{};
		double process(double x);
		void reset() { z.fill(0); }
		bool idle() const { return z[0] == 0 && z[1] == 0 && z[2] == 0 && z[3] == 0 && z[4] == 0; }
	};
	static Lowpass5 fixedFilter(double ra, double rb, double rc, double rd, double re, double ceramic, double rate);

	Calibration m_cal;
	double m_settle = 1.0; // the fraction of the step a hold cap takes in its window
	std::array<double, 8> m_hold{};
	std::array<double, 8> m_pending{}; // ch7's value waits for slot 0 of the next frame
	bool m_pending7 = false;
	std::array<Ssm2044, 2> m_ssm;
	std::array<double, 2> m_vc{}; // C111 / C109: the dynamic filters' control capacitors
	std::array<Lowpass5, 4> m_fixed;
	std::array<double, 8> m_chOut{};
};

// The analog rate down to the host's: a Kaiser-windowed sinc, polyphase with interpolated phases.
class Decimator {
public:
	Decimator() = default;
	Decimator(double inRate, double outRate);
	void reset();
	// Pushes n input samples; appends the output samples they complete to `out` (returns how many).
	int process(const float *in, int n, float *out, int maxOut);
	// Input samples of delay (the kernel's centre), in output samples.
	double latencyOut() const { return m_half / m_ratio; }

private:
	double m_ratio = 1;  // input samples per output sample
	double m_pos = 0;    // the next output's position, in input samples from the history start
	int m_half = 0;      // half the kernel length, input samples
	int m_phases = 256;
	std::vector<float> m_table; // (phases + 1) x (2 * half)
	std::vector<float> m_hist;  // ring of 2 * half samples, doubled for contiguous reads
	int m_w = 0;
	int64_t m_count = 0;
	int64_t m_zeros = 0; // exact zeros in a row at the input: the output is exactly 0 once they fill the kernel
};

} // namespace sp12
