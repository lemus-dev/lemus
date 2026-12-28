// The SP-12's sampling input (docs/circuit/soundmem.md 4): the SAMPLE GAIN pot, the inverting
// preamp (IC101, 0/20/40 dB by GAIN1 and -GAIN2 while -INPUT is low), the 7th-order anti-alias filter
// of sheet 17 (three summer / lossy-integrator / integrator sections and an output summer, -3 dB at
// 13.3 kHz), the LF398 sample-and-hold, and the SAR's 12-bit conversion against DACOUT once a frame.
// The host's input is brought to the analog rate first (a Kaiser-windowed sinc interpolator), and
// the filter runs four steps an analog sample (833 kHz), as the output filters do. No JUCE.
#pragma once

#include <cstddef>
#include <array>
#include <cstdint>
#include <vector>

namespace sp12 {

class SampleInput {
public:
	SampleInput();
	// `lead`: how many host samples the frames run ahead of the block they are given (the output
	// decimators' look-ahead), so the input is read that much later and never past what has arrived.
	void prepare(double hostRate, double lead = 0);
	void reset();
	// Host-rate input samples (1.0 = 10 V at the SAMPLE jack), queued for the frames.
	void push(const float *in, int n);
	// The next frame: the SAR's word (offset binary: 5 V - 10 V x code / 4096 = the S&H's volts).
	// `gainBits`: port 88h bits 5 and 4 (GAIN1, -GAIN2); `pot`: SAMPLE GAIN's rotation 0-1.
	uint16_t frame(uint8_t gainBits, double pot);
	// A frame not sampling: the input passes by unconverted (the filter starts again from rest).
	void skip();
	// The filter's response at hz, in dB (tools: the AAF against its transcription).
	double filterDb(double hz) const;
	double filterDcGain() const;

private:
	struct Iir { // direct form II transposed, order up to 8
		std::vector<double> b, a, z;
		double process(double x);
	};
	Iir m_aaf;
	// the coupling into the filter: two 10 µF tantalums back to back (5 µF) into R36 10.0k at a
	// virtual ground, 3.18 Hz (soundmem.md 4.3); trapezoidal at the analog rate
	double m_hpIn = 0, m_hpOut = 0;
	double m_rate = 48000;
	// the interpolator: host samples to the analog rate
	std::vector<float> m_hist; // the host samples kept (the kernel's span), from m_off on
	size_t m_off = 0;          // the samples already done with at its start (dropped at the next push)
	double m_pos = 0;          // the next analog sample's position, in host samples from m_hist[m_off]
	bool m_rest = false;       // the filters' state cleared (not sampling)
	double m_step = 0;         // host samples per analog sample
	int m_lead = 0;            // host samples of silence ahead of the input
	int m_half = 16;           // half the kernel, in host samples
	int m_phases = 256;
	std::vector<float> m_table;
	double m_lastIn = 0;
};

} // namespace sp12
