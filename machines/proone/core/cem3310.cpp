#include "cem3310.h"

#include <algorithm>
#include <cmath>

namespace proone {

namespace {
constexpr double kVT = 0.025852;
}

double Env3310::tau(double vC) const { return m_p.rX * m_p.cX * std::exp(std::clamp(-vC / kVT, -30.0, 40.0)); }

void Env3310::skipRelease(double seconds, double vR)
{
	if (m_phase != Phase::Release || seconds <= 0)
		return;
	m_v *= std::exp(-seconds / tau(vR));
	if (m_v < 1e-9) {
		m_v = 0;
		m_phase = Phase::Idle;
	}
}

double Env3310::factor(int seg, double vC)
{
	if (vC != m_kV[seg]) {
		m_kV[seg] = vC;
		m_k[seg] = 1 - std::exp(-m_dt / tau(vC));
	}
	return m_k[seg];
}

double Env3310::tick(double gate, double trig, double vA, double vD, double vR, double vS)
{
	const bool g = gate > m_p.gateThreshold;
	const bool t = trig > m_p.trigThreshold;
	if (g && (!m_gate || (t && !m_trig)))
		m_phase = Phase::Attack; // a gate, or a trigger during one, restarts the attack
	if (!g && m_gate)
		m_phase = Phase::Release;
	m_gate = g;
	m_trig = t;

	// each segment exact for an RC over one sample
	switch (m_phase) {
	case Phase::Attack: {
		const double k = factor(0, vA);
		m_v += (m_p.vZ - m_v) * k;
		if (m_v >= m_p.vP) {
			m_v = m_p.vP;
			m_phase = Phase::Decay;
		}
		break;
	}
	case Phase::Decay: {
		const double k = factor(1, vD);
		m_v += (std::clamp(vS, 0.0, m_p.vP) - m_v) * k;
		break;
	}
	case Phase::Release: {
		const double k = factor(2, vR);
		m_v -= m_v * k;
		if (m_v < 1e-9) {
			m_v = 0;
			m_phase = Phase::Idle;
		}
		break;
	}
	case Phase::Idle: break;
	}
	return m_v;
}

double Ota3280::out(double i, double iD, double iAbc)
{
	if (iD <= 0 || iAbc <= 0)
		return 0;
	// exact inside the linear range; the last few percent bend onto the limit (the diodes run out of
	// current gradually)
	const double x = i / iD;
	const double ax = std::fabs(x);
	double y;
	if (ax < 0.9)
		y = ax;
	else
		y = 0.9 + 0.1 * std::tanh((ax - 0.9) / 0.1);
	return iAbc * (x < 0 ? -y : y);
}

} // namespace proone
