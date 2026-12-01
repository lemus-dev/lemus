// The Drumulator's analog board, run at the controller's slot rate (166,666.67 Hz, a step every
// 6 us, so each channel's sample/hold update lands on its own instant): the main DAC's and the
// level DAC's stages, the eight sample/holds, the fixed five-pole Chebyshev filters (clave/cowbell,
// claps, snare/rim, bass), the two tom channels' SSM2044 filters with their AR transients, the
// unfiltered ride and hi-hat, and the mixer with MIX VOLUME and the metronome. Schematic pages
// 7, 11-13; docs/circuit.md.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace drumulator {

// A linear network of capacitors and resistors around unity-gain followers, as a state space
// discretised exactly for an input held between steps: the sample/hold's staircase changes only at
// the slot instants, so x[n+1] = phi x[n] + gamma u[n] is the circuit itself (zero-order hold, the
// matrix exponential), with no frequency warping.
template <int N> struct StateSpace {
	std::array<double, N * N> a{}; // phi
	std::array<double, N> b{};     // gamma
	std::array<double, N> c{};     // y = c x
	std::array<double, N> x{};
	void set(const std::array<double, N * N> &A, const std::array<double, N> &B, const std::array<double, N> &C, double h);
	// The input held from now to the next step; returns the output at the next step.
	double step(double in)
	{
		std::array<double, N> nx{};
		for (int i = 0; i < N; ++i) {
			double s = b[size_t(i)] * in;
			for (int j = 0; j < N; ++j)
				s += a[size_t(i * N + j)] * x[size_t(j)];
			nx[size_t(i)] = s;
		}
		x = nx;
		double y = 0;
		for (int i = 0; i < N; ++i)
			y += c[size_t(i)] * x[size_t(i)];
		return y;
	}
	void reset() { x.fill(0); }
	bool settled(double eps) const
	{
		for (double v : x)
			if (v > eps || v < -eps)
				return false;
		return true;
	}
};

// The channel filters' parts (schematic p.12): the RC into the first Sallen-Key stage, then the
// second Sallen-Key stage; unity-gain followers (TL084).
struct FixedFilterParts {
	double ra, ca;          // input RC
	double r1, r2, c1, c2;  // first stage: c1 the feedback capacitor, c2 to ground
	double r3, r4, c3, c4;  // second stage
};

class Analog {
public:
	Analog();
	void reset();

	// The front panel's two pots, 0-1 (fully counter-clockwise .. clockwise).
	void setMixVolume(double p) { m_mixPos = p; updateMixer(); }
	void setClickVolume(double p) { m_clickPos = p; }
	// The tom filters' initial-frequency trimmers RT4 (low tom) and RT3 (mid/hi tom), 0-1 (their
	// wiper from -15 V to +15 V). By default the SM's procedure: resonating at 1.2 kHz (SM p.18).
	void setTomTrim(int tom, double wiper);
	double tomTrim(int tom) const { return m_trim[size_t(tom)]; }
	static double tomTrimForOscillation(double hz);
	// The SM's trim procedure (p.18): the tom filter resonating with its test point jumpered, its
	// frequency at a trimmer position, and the position that reads `hz` (the default: 1.2 kHz).
	// Jumpered, the filter starts from the circuit's own noise (a model resting at exactly zero would
	// stay there): a microvolt on the first pole.
	void setTomOscJumper(int tom, bool on)
	{
		auto &t = m_tom[size_t(tom & 1)];
		t.jumper = on;
		if (on && t.s[0] == 0.0)
			t.s[0] = 1e-6;
	}
	static double oscillationHz(double trim);
	static double trimForOscillation(double hz);

	// One slot: channel `ch`'s sample/hold took `hold` (the board's sampleHold, DAC x level), the
	// FILT lines and the click are as given. Returns the MIX OUT voltage; the channel jacks' voltages
	// are in jack().
	double step(int ch, float hold, bool filt0, bool filt1, bool click);
	// The channel outputs as their jacks carry them (volts), 0-7 by channel; 8 the metronome out.
	double jack(int i) const { return m_jack[size_t(i)]; }

	// Settled: every filter's state at rest within eps volts, the toms' transients done.
	bool settled(double eps) const;
	// Steady: nothing in the analog board still moving by more than eps volts a step (its inputs
	// held), the toms' transient nodes at rest.
	bool steady(double eps) const { return m_moving < eps && settledNodes(); }

	// Tools: the fixed filters' discretised networks (0 clave/cowbell, 1 claps, 2 snare/rim, 3 bass)
	// and their parts.
	const StateSpace<5> &fixedFilter(int k) const { return m_fixed[size_t(k & 3)]; }
	static const FixedFilterParts &fixedParts(int k);
	// The same network discretised for another step (the hiss runs at the host's rate).
	static StateSpace<5> fixedFilterAt(int k, double h);

	// The mixer (for the hiss): RT2's resistance, and the metronome's path into the mix amp's input
	// (its 10k with the METRONOME VOLUME pot's source resistance).
	double mixR() const { return m_mixR; }
	double clickPathR() const;

	// Tools: the tom filter's cutoff now (Hz), its pin 13 voltage, the transient node.
	double tomCutoff(int tom) const { return m_tom[size_t(tom)].fc; }
	double tomNode(int tom) const { return m_tom[size_t(tom)].ve; }

	static constexpr double kDacVolts = 5.0;      // 2D's output for the DAC's full scale (SM p.15)
	static constexpr double kRail = 13.5;         // TL084s on +-15 V

private:
	struct Tom {
		double ve = 5.0;     // the transient node (C9/C7, 10 uF)
		double vp = 0;       // SSM2044 pin 13
		double fc = 0;
		std::array<double, 4> s{}; // the four poles' states (volts at the input's scale)
		double out = 0;      // the I/V stage's output (with its 470 pF pole)
		double s4 = 0;       // the last pole's output (the Q feedback's source)
		double cachedVp = 1e9, g = 0, g4 = 0; // the cutoff's coefficients for this pin 13 voltage
		bool jumper = false; // LT OSC / MT OSC jumpered (the trim procedure)
	};
	void updateMixer();
	bool settledNodes() const;
	double m_moving = 1;      // the largest output change in the last step (volts)
	std::array<double, 10> m_prevOut{};
	static double tomStep(Tom &t, double in, bool filtHigh, double trim);

	std::array<StateSpace<5>, 4> m_fixed; // channels 2, 3, 6, 7
	std::array<Tom, 2> m_tom;
	std::array<double, 2> m_trim{};
	std::array<double, 8> m_cnl{};  // the sample/holds' followers
	std::array<double, 9> m_jack{};
	double m_mixPos = 0.75, m_clickPos = 0.5;
	double m_mixR = 0;              // RT2's resistance
	double m_mixState = 0;          // the mixer's 680 pF pole
	double m_mixA = 0;              // its step coefficient
};

// An audio-taper pot's resistance fraction at rotation p (10 % at the middle).
double audioTaper(double p);

} // namespace drumulator
