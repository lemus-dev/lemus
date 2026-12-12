// The CEM3320 (U111) as the Pro-One wires it: a four-pole low-pass of four current-in gain cells,
// each integrating into its 150 pF pole capacitor with a 100k feedback resistor, coupled stage to
// stage by 91k, with the resonance OTA closing the loop from OUT D through C143, U110 (x3.4) and
// R1162/R1163 back into IN A (docs/circuit/vcf.md, docs/model.md "VCF").
//
// Each stage follows the data sheet (CEM3320, "Operation of each filter stage"):
//   I_out = (I_REF - I_in) A_IO exp(-V_C / V_T)
// into the pole capacitor, I_in into a forward-biased diode at about 650 mV (its log law is what
// makes the cell's distortion "predominantly second harmonic"), the gain cell's 1 MOhm output
// impedance reflected to the input in parallel with R_F. I_in can't go negative (the diode turns
// off: the cell slews at its full current) and the buffer's swing is about V_CC - 3 V peak to peak.
//
// Solved per sample with the trapezoidal rule: the stages are linear in their inputs for a given
// diode voltage (taken from the last sample), so OUT D is linear in the resonance current, and the
// loop (OTA tanh, U110's clipping) is one scalar equation, solved by Newton. A sample whose Newton
// doesn't converge is done again in shorter steps (tick, stats()).
#pragma once

#include "solver_stats.h"

#include <cmath>

namespace proone {

class Vcf3320 {
public:
	struct Parts {
		double rF = 100e3;    // R1159, R1160, R1154, R1156
		double rC = 91e3;     // R1161, R1158, R1153
		double rB = 240e3;    // R1151, R1149, R1150, to -15 V (stages B-D)
		double cP = 150e-12;  // C148, C147, C144, C145
		double iRef = 63e-6;  // internal reference current (data sheet: 45-85 uA)
		double aIO = 0.9;     // cell gain at V_C = 0 (0.7-1.3)
		double gMax = 3.0;    // max gain of the cell (2.4-3.6)
		double rOut = 1e6;    // the cell's output impedance, reflected to its input
		double vDiode = 0.65; // the input node at I_REF
		double vOutLo = 0.9, vOutHi = 12.9; // the buffers' swing (12 V p-p about 6.9 V)
		double vQuiescent = 6.9;
		// The resonance OTA: pin 8 through 3.6k internally to ground; a tanh of the input over gm's
		// linear range. gm 1.14 mS at I_CR = 100 uA (data sheet 0.8-1.2, typical 1.0): fitted so the
		// oscillation stops at 5.5 on the RESONANCE dial, as TM100A 1-7 has it (between 5 and 6).
		double rPin8 = 3.6e3;
		double vLin = 0.0874;
		// The loop outside: C143 2.2 uF into R1145 68k (U110's + input), U110 1 + R1144/R1146 =
		// 3.4, R1162 51k to pin 8 with R1163 3k to ground.
		double c143 = 2.2e-6, r1145 = 68e3, u110Gain = 3.4, u110Sat = 13.5;
		double r1162 = 51e3, r1163 = 3e3;
		double vee = -15.0;
		// Control feedthrough: a constant offset current at stage D's cell output, so its DC sits
		// iOs/G over I_REF and OUT D shifts with pin 12, the low octaves most (1/G). Data sheet:
		// "Pole Frequency Control Feedthrough" 60 mV typical (200 max) untrimmed, over pin 12's
		// -25..+155 mV; the Pro-One has no trim (R1155 1.5K fixed into pin 13). 1.48 nA gives the
		// 60 mV; its sign isn't known for an untrimmed chip [chosen]: OUT D rises as the filter
		// closes (docs/model.md, "VCF").
		double iOs = 1.48e-9;
	};

	void prepare(double rate);
	// The DC operating point with the mixer's sources at sIn, gIn (see tick), C143 charged. Pin 12's
	// part (the control feedthrough) is solved again at the next tick, for that tick's pin 12 and
	// gIn: whatever reset the filter (power-on, a session, a sleep), it starts settled where it is.
	void reset(double sIn = 0, double gIn = 0);
	void setParts(const Parts &p)
	{
		m_p = p;
		m_gV = 1e30; // the cached cell gain was for the old parts
		updateFloor();
	}
	const Parts &parts() const { return m_p; }
	// The chip's temperature, kelvin above 27 C (drift, core/machine.h). The cells are temperature
	// compensated except the control scale, q/kT (data sheet: "the only remaining first order
	// temperature effect"), and the Pro-One has no tempco resistor in front of pin 12: a pin-12
	// voltage V moves the poles by V/V_T times dT/T, about 1/3 % a kelvin per 60 mV.
	void setTemperature(double kelvin)
	{
		m_vt = kVT0 * (300.15 + kelvin) / 300.15;
		updateFloor();
	}

	// One sample. sIn: the mixer's sources into IN A as sum(V / R) (amperes, for the node at 0 V),
	// gIn: their sum(1 / R). vC: pin 12's voltage (FcCNTL). iCr: the current into pin 9 (Q CNTL).
	// Returns U110's output: the filter's output as the VCA takes it (VCA IN). If the resonance
	// loop's Newton doesn't converge, the sample is done again from where it started in 2, 4, 8,
	// then 16 steps (counted in stats()).
	double tick(double sIn, double gIn, double vC, double iCr);

	double outD() const { return m_v[3]; }
	double stage(int k) const { return m_v[k]; }
	// The pole frequency for pin 12 at vC: A_IO exp(-vC / V_T) / (2 pi R_EQ C_P).
	double poleHz(double vC) const;
	double cellGain(double vC) const;

	// What the resonance loop's Newton did since prepare() (solver_stats.h).
	const SolverStats &stats() const { return m_stats; }

private:
	// One step of dt from the state as it stands, the inputs as tick's. Returns whether the
	// resonance loop's Newton converged (true when the loop is open); either way the step is taken.
	bool step(double sIn, double gIn, double vC, double iCr, double dt);
	void solveRest(double sIn, double gIn, double vC);
	bool m_restPending = false;
	double m_restS = 0;
	static constexpr int kNewtonIterations = 10;
	static constexpr int kMaxParts = 16; // a retried sample's shortest steps: 1/16 of it

	// The feedthrough's 1/G past the data sheet's range (pin 12 over +155 mV) would run without
	// bound; there it holds at its +155 mV value [chosen].
	void updateFloor() { m_gFloor = m_p.aIO * std::exp(-0.155 / m_vt); }
	double m_gFloor = 0.9 * std::exp(-0.155 / kVT0); // the default parts at 27 C

	SolverStats m_stats;
	Parts m_p;
	static constexpr double kVT0 = 0.025852; // kT/q at 27 degrees C
	// the cell gain for the last pin-12 voltage and V_T (an exp and a pow a sample otherwise)
	mutable double m_gV = 1e30, m_gVt = 0, m_g = 0;
	double m_vt = kVT0;                      // at the chip's temperature (setTemperature)
	double m_dt = 1.0 / 192000;
	double m_v[4] = {6.9, 6.9, 6.9, 6.9};
	double m_f[4] = {0, 0, 0, 0}; // each cell's output current, last sample
	double m_vn[4] = {0.65, 0.65, 0.65, 0.65};
	double m_hp = 6.9;   // C143's charge: the voltage across it, OUT D side minus U110's side
	double m_iRes = 0;   // the OTA's current into IN A
	double m_u110 = 0;
};

} // namespace proone
