// The six output channels after LSI #1 (SCH 3): a PCM56P 16-bit DAC holding each word for one
// sample (no deglitcher, a zero-order hold), then the 3-pole 0.5 dB Chebyshev of the 5532 stage:
// 13.3 k / 13.3 k (gain 0.5), 2200 pF, then a unity Sallen-Key of 5.36 k, 5.11 k, 0.01 uF and
// 220 pF. Main outputs then pass an inverting summer (10 k / 10 k, 100 pF across: a pole at
// 159 kHz); the subs come straight off the filter.
//
// The DAC's hold and the filter are linear, so each channel is one kernel from the chip's rate to
// the host's: the filter's response to one held DAC word, band-limited at the host's Nyquist
// frequency (a Kaiser-windowed sinc). The images the real outputs carry between 19.5 kHz and the
// host's Nyquist frequency stay in, as they come out of the unit.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace proteus {

struct DacKernel {
	// the kernel for the chip's rate `inRate` into `hostRate`; `summer`: through the main outputs'
	// summer too
	static std::shared_ptr<const DacKernel> make(double inRate, double hostRate, bool summer = false);
	// the filter's response at frequency f (Hz) relative to DC (and the summer's, with `summer`),
	// for tools and tests
	static double filterResponseDb(double f, bool summer = false);

	double step = 1;        // input samples per host sample
	int half = 20;          // the band limit's half-width in input samples (the latency)
	int taps = 0;           // per output sample
	int phases = 128;
	std::vector<float> table;   // (phases + 1) rows of `taps`: volts at the jack per DAC LSB
};

class DacChannel {
public:
	explicit DacChannel(std::shared_ptr<const DacKernel> k);
	void reset();
	// one DAC word in (or the sum of several DACs' words into one summer: the filters are the same
	// and linear); appends the host samples it completes (volts at the jack, before the main
	// outputs' inversion) to `out`
	void push(float word, std::vector<float> &out);
	// a zero word while every word in the history is zero: the same output count, all exact zeros
	void pushSilent(std::vector<float> &out);
	// the latency in input samples
	int latencyInput() const { return m_k->half; }

private:
	float interp(double p) const;

	std::shared_ptr<const DacKernel> m_k;
	int m_n = 0;               // history length
	std::vector<float> m_buf;  // doubled ring of the last m_n words, as floats
	int m_w = 0;
	double m_pos = 0;
	int64_t m_inCount = 0;
};

} // namespace proteus
