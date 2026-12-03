#pragma once

#include <algorithm>
#include <cmath>

namespace tr606 {

// The internal tempo oscillator (S1 p4 A-2..H-9): an HD14584 Schmitt RC oscillator (IC1) through
// R12 (47k), TM-2 and VR1 TEMPO (1 M, C taper, a rheostat) into C8 (0.039 uF). IC2a halves it
// into the clock at TP-3, 24 a quarter note, which the CPU counts (docs/firmware.md) and DIN SYNC
// OUT carries; the oscillator's own output, a short pulse each period, reaches the open hat's
// shut-off through D1 and R6.
// TM-2 is set for 8 ms at TP-3 with TEMPO at FAST, and SLOW is then 65 ms (S1 p8, ADJUSTMENT): the
// rheostat's 1 M over the fixed part makes the ratio 65 / 8, so R12 + TM-2 is 1 M / (65/8 - 1).
class TempoOsc {
public:
	static constexpr double kFastPeriod = 0.008;               // TP-3 at FAST, as trimmed
	static constexpr double kFixedOhms = 1e6 / (65.0 / 8 - 1); // R12 + TM-2 as trimmed
	// VR1's resistance in circuit for TEMPO's rotation (0 SLOW, 1 FAST): a C taper, 15 % of the
	// track at mid rotation measured from the FAST end (two straight segments, as the netlists'
	// tapers), a knob law to be checked against recordings at known settings.
	static double tempoOhms(double rotation)
	{
		const double x = 1 - std::clamp(rotation, 0.0, 1.0); // travel from FAST
		const double share = x < 0.5 ? x / 0.5 * 0.15 : 0.15 + (x - 0.5) / 0.5 * 0.85;
		return 1e6 * share;
	}
	// TP-3's frequency (24 a quarter note) and the tempo it sets.
	static double tp3Hz(double rotation) { return kFixedOhms / (kFixedOhms + tempoOhms(rotation)) / kFastPeriod; }
	static double bpm(double rotation) { return tp3Hz(rotation) / 24.0 * 60.0; }
	// With R12 + TM-2 at `fixedOhms` (TM-2 turned off its trim, SERVICE): the period follows the
	// resistance it charges C8 through, R12 + TM-2 + VR1.
	static double tp3Hz(double rotation, double fixedOhms) { return kFixedOhms / (fixedOhms + tempoOhms(rotation)) / kFastPeriod; }
	void setFixedOhms(double ohms) { m_fixed = ohms; }
	double fixedOhms() const { return m_fixed; }
	double bpmAt(double rotation) const { return tp3Hz(rotation, m_fixed) / 24.0 * 60.0; }

	// Advances by dt at TEMPO's rotation; returns TP-3, the oscillator halved. pulsed(): the
	// oscillator gave its pulse (IC1 pin 10, about 2.2 us, docs/circuit/hats.md) in this step.
	bool advance(double dt, double rotation)
	{
		m_phase += 2 * (m_fixed == kFixedOhms ? tp3Hz(rotation) : tp3Hz(rotation, m_fixed)) * dt;
		m_pulsed = m_phase >= 1;
		if (m_pulsed) {
			m_phase -= std::floor(m_phase);
			m_half = !m_half;
		}
		return m_half;
	}
	bool pulsed() const { return m_pulsed; }
	void reset()
	{
		m_phase = 0;
		m_half = false;
	}

private:
	double m_phase = 0; // the oscillator's, in its periods
	double m_fixed = kFixedOhms; // R12 + TM-2
	bool m_half = false, m_pulsed = false;
};

} // namespace tr606
