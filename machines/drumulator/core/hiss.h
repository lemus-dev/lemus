// The Drumulator's own hiss at its outputs, from the data sheets (always on, as every Lemus machine
// has it; it runs on while the analog board sleeps). Added at the host's rate after the resampler,
// as the SP-12's (machines/sp12/core/hiss.h). Schematic p.7, 11-13; docs/circuit.md.
// - Every channel's sample/hold takes the level DAC's output each frame: 6C LF356 (12 nV/rtHz) with
//   the AD7523's 10k feedback resistor (12.9 nV/rtHz), sampled through the DMX-88's switch (220 ohm
//   typical) into 2000 pF, a noise bandwidth of 1 / (4 R C) = 568 kHz, with the capacitor's kT/C:
//   about 13.4 uV RMS, held for a frame (48 us) and new each frame, independent per channel.
// - The hold's TL084 follower, 18 nV/rtHz.
// - The fixed filters (clave/cowbell, claps, snare/rim, bass): their 9-24k resistors and two
//   followers, about 30 nV/rtHz at the input, through the filter itself.
// - The toms: the SSM2044's input noise (its "90 dB" against the +-400 uA output through 15k, 5.7
//   nV/rtHz at its input, 0.95 uV/rtHz at the channel's scale once the 33k/200 divider is undone)
//   and the channel's own, through three poles at the filter's cutoff now, then the I/V stage's
//   TL084.
// - MIX OUT: the channels through RT2 / 10k; the eight 10k input resistors and RT2 themselves; the
//   mix amp's 18 nV/rtHz times its noise gain, 1 + RT2 / (the inputs in parallel, the metronome's
//   path among them); RT2's 680 pF pole.
// The MET/TRIG jack carries none (a gate's output). Deterministic (a fixed seed from prepare), so
// renders repeat. No JUCE.
#pragma once

#include "analog.h"
#include "board.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace drumulator {

class Hiss {
public:
	static constexpr double kHeldRms = 13.4e-6;   // the sample/hold's noise, volts RMS, per frame
	static constexpr double kTl084 = 18e-9;       // V/rtHz
	static constexpr double kFixedIn = 30e-9;     // the fixed filters' parts, at their input
	static constexpr double kSsm = 0.95e-6;       // the SSM2044's, at the channel's scale

	void prepare(double rate)
	{
		m_rate = rate;
		m_unit = std::sqrt(rate / 2); // white noise of 1 V/rtHz has this RMS at this rate
		m_frameStep = kSampleHz / rate;
		m_framePhase = 1; // a new frame at the first sample
		m_state = 0x2545f4914f6cdd1dull;
		m_bits = 0;
		m_left = 0;
		m_table = &normalTable(); // built here, off the audio thread
		for (int k = 0; k < 4; ++k) {
			m_fixed[size_t(k)] = Analog::fixedFilterAt(k, 1.0 / rate);
			m_fixed[size_t(k)].reset();
		}
		m_tom.fill(0);
		m_held.fill(0);
		m_pole = {-1, -1};
		m_mixState = 0;
		m_mixR = -1;
	}

	// One sample of each output's hiss (volts): out[0] MIX OUT, out[1 + j] jack j (core/machine.h, Jack).
	// tomHz: the tom filters' cutoffs now (Analog::tomCutoff); mixR: RT2's resistance; clickR: the
	// metronome's path into the mix amp.
	void sample(const double tomHz[2], double mixR, double clickR, float out[10])
	{
		if ((m_framePhase += m_frameStep) >= 1) { // the holds took a new sample
			m_framePhase -= std::floor(m_framePhase);
			for (auto &h : m_held)
				h = gauss() * kHeldRms;
		}
		std::array<double, 8> y{};
		// the toms: lo tom on channel 0, mid/hi on 1
		for (int t = 0; t < 2; ++t) {
			if (tomHz[t] != m_pole[size_t(t)]) {
				m_pole[size_t(t)] = tomHz[t];
				m_a[size_t(t)] = std::exp(-2 * 3.14159265358979323846 * std::min(tomHz[t], 0.45 * m_rate) / m_rate);
			}
			const double a = m_a[size_t(t)];
			double x = m_held[size_t(t)] + gauss() * kSsm * m_unit;
			for (int k = 0; k < 3; ++k) {
				auto &z = m_tom[size_t(t * 3 + k)];
				z = x + a * (z - x);
				x = z;
			}
			y[size_t(t)] = -x + gauss() * kTl084 * m_unit; // inverted, as the signal
		}
		// the fixed filters: channels 2, 3, 6, 7
		constexpr int kFixedChannel[4] = {2, 3, 6, 7};
		constexpr double kFixedNoise = 34.99e-9; // sqrt(kTl084^2 + kFixedIn^2)
		for (int k = 0; k < 4; ++k) {
			const int c = kFixedChannel[k];
			y[size_t(c)] = m_fixed[size_t(k)].step(m_held[size_t(c)] + gauss() * kFixedNoise * m_unit);
		}
		// the ride and the hi-hats: the hold's follower straight to the mix and the jack
		for (int c : {4, 5})
			y[size_t(c)] = m_held[size_t(c)] + gauss() * kTl084 * m_unit;

		// the mixer
		if (mixR != m_mixR) {
			m_mixR = mixR;
			const double rin = 1.0 / (8.0 / 10e3 + 1.0 / clickR);
			const double kt4 = 4 * 1.380649e-23 * 300;
			m_mixNoise = std::sqrt(kTl084 * kTl084 * (1 + mixR / rin) * (1 + mixR / rin) + 8 * kt4 * 10e3 * (mixR / 10e3) * (mixR / 10e3) +
			                       kt4 * mixR);
			const double fc = mixR > 1 ? 1.0 / (2 * 3.14159265358979323846 * mixR * 680e-12) : 0.45 * m_rate;
			m_mixA = std::exp(-2 * 3.14159265358979323846 * std::min(fc, 0.45 * m_rate) / m_rate);
		}
		double sum = 0;
		for (double v : y)
			sum += v;
		const double target = -mixR / 10e3 * sum + gauss() * m_mixNoise * m_unit;
		m_mixState = target + m_mixA * (m_mixState - target);
		out[0] = float(m_mixState);
		for (int j = 0; j < 8; ++j)
			out[1 + j] = float(y[size_t(j)]);
		out[9] = 0; // MET/TRIG
	}

private:
	// A standard normal sample: a 64-bit xorshift draw gives four 12-bit indices into a table of the
	// normal distribution's quantiles (4096 of them, scaled to unit variance).
	double gauss()
	{
		if (m_left == 0) {
			m_state ^= m_state << 13;
			m_state ^= m_state >> 7;
			m_state ^= m_state << 17;
			m_bits = m_state;
			m_left = 4;
		}
		--m_left;
		const float v = (*m_table)[size_t(m_bits & 4095)];
		m_bits >>= 16;
		return double(v);
	}
	static const std::array<float, 4096> &normalTable()
	{
		static const std::array<float, 4096> t = [] {
			std::array<float, 4096> q{};
			double sum2 = 0;
			for (int i = 0; i < 4096; ++i) {
				const double p = (i + 0.5) / 4096.0;
				double lo = -6, hi = 6; // the quantile: 0.5 erfc(-x / sqrt 2) = p
				for (int k = 0; k < 60; ++k) {
					const double x = 0.5 * (lo + hi);
					(0.5 * std::erfc(-x / 1.4142135623730951) < p ? lo : hi) = x;
				}
				q[size_t(i)] = float(0.5 * (lo + hi));
				sum2 += double(q[size_t(i)]) * q[size_t(i)];
			}
			const double norm = 1.0 / std::sqrt(sum2 / 4096.0);
			for (auto &v : q)
				v = float(v * norm);
			return q;
		}();
		return t;
	}

	double m_rate = 48000, m_unit = 1, m_frameStep = 0.4, m_framePhase = 1;
	uint64_t m_state = 1, m_bits = 0;
	int m_left = 0;
	const std::array<float, 4096> *m_table = &normalTable();
	std::array<StateSpace<5>, 4> m_fixed{};
	std::array<double, 6> m_tom{};
	std::array<double, 8> m_held{};
	std::array<double, 2> m_pole{-1, -1}, m_a{};
	double m_mixR = -1, m_mixNoise = 0, m_mixA = 0, m_mixState = 0;
};

} // namespace drumulator
