// The CEM3310 envelope generator (U116 filter, U117 amplifier), from its data sheet and Alfa's
// AS3310 equations: "true RC" segments. A gate (or a trigger while it is high) starts the attack,
// which charges toward the asymptote V_Z (about 7 V) and ends at the peak V_P (5 V); the decay then
// falls toward the sustain voltage; letting go of the gate releases toward 0. Each segment's time
// constant is R_X C_X exp(-V_C / V_T) for its control pin's voltage (docs/circuit/env.md).
#pragma once

namespace proone {

class Env3310 {
public:
	struct Parts {
		double rX = 24e3, cX = 0.039e-6; // the timing resistor and capacitor
		double vZ = 7.0, vP = 5.0;       // attack asymptote and peak
		double gateThreshold = 2.3, trigThreshold = 1.3;
	};
	enum class Phase { Idle, Attack, Decay, Release };

	void prepare(double rate)
	{
		m_dt = 1.0 / rate;
		m_kV[0] = m_kV[1] = m_kV[2] = 1e30; // the cached factors were for the old rate
	}
	void reset()
	{
		m_v = 0;
		m_phase = Phase::Idle;
		m_gate = m_trig = false;
	}
	void setParts(const Parts &p) { m_p = p; }

	// One sample. gate, trig: the pins' voltages; vA, vD, vR: the time control pins (0 V is the
	// shortest, more negative longer); vS: the sustain pin (0-5 V for 0-100 %).
	double tick(double gate, double trig, double vA, double vD, double vR, double vS);
	double out() const { return m_v; }
	Phase phase() const { return m_phase; }
	// A stretch of `seconds` released with no samples (the voice asleep, core/machine.h): the
	// release is an RC, so it is the same in one step; vR as tick's.
	void skipRelease(double seconds, double vR);
	// The time constant for a control pin voltage.
	double tau(double vC) const;

private:
	Parts m_p;
	double m_dt = 1.0 / 48000;
	double m_v = 0;
	Phase m_phase = Phase::Idle;
	// the step factor 1 - exp(-dt / tau) for the last control voltage, per segment: the knobs
	// rarely move, and it costs two exp a sample
	double m_kV[3] = {1e30, 1e30, 1e30}, m_k[3] = {0, 0, 0};
	double factor(int seg, double vC);
	bool m_gate = false, m_trig = false;
};

// Half a CA3280 (U109): an OTA with linearising diodes. With the diodes biased by I_D and an input
// current i through them, the output is I_ABC i / I_D while |i| < I_D (the diodes' log law undoing
// the pair's tanh; RCA's Fig. 1, FN1174's "peak input current with linearizing diode: +-I_D" and
// its Fig. 3A), and limits at +-I_ABC beyond.
struct Ota3280 {
	// Output current for an input current i (into the + side), bias I_D, and I_ABC.
	static double out(double i, double iD, double iAbc);
};

} // namespace proone
