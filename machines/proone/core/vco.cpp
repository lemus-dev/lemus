#include "vco.h"

#include <algorithm>
#include <cmath>

namespace proone {

// ---------------------------------------------------------------------------------------------
// BLEP and BLAMP (the cubic B-spline kernel, support -2..2)

double Blep::residual(double x)
{
	// B is the integral of the kernel; the residual is B minus the unit step.
	double b;
	if (x <= -2)
		b = 0;
	else if (x <= -1) {
		const double u = 2 + x;
		b = u * u * u * u / 24;
	} else if (x <= 0)
		b = 1.0 / 24 + (4 * x - 2 * x * x * x - 0.75 * x * x * x * x + 2.75) / 6;
	else if (x <= 1) {
		const double y = -x;
		b = 1 - (1.0 / 24 + (4 * y - 2 * y * y * y - 0.75 * y * y * y * y + 2.75) / 6);
	} else if (x < 2) {
		const double u = 2 - x;
		b = 1 - u * u * u * u / 24;
	} else
		b = 1;
	return b - (x >= 0 ? 1 : 0);
}

double Blep::residualRamp(double x)
{
	// The integral of residual(): even, 7/30 at 0, zero outside -2..2.
	const double y = -std::fabs(x);
	if (y <= -2)
		return 0;
	if (y <= -1) {
		const double u = 2 + y;
		return u * u * u * u * u / 120;
	}
	const double f = y / 24 + (2 * y * y - 0.5 * y * y * y * y - 0.15 * y * y * y * y * y + 2.75 * y) / 6;
	return 1.0 / 120 + f + 0.225;
}

void Blep::reset(double level)
{
	m_pos = 0;
	m_buf[0] = m_buf[1] = level;
	m_buf[2] = m_buf[3] = 0;
}

void Blep::step(double h, double frac)
{
	m_buf[m_pos] += h * residual(-1 - frac);
	m_buf[(m_pos + 1) & 3] += h * residual(-frac);
	m_buf[(m_pos + 2) & 3] += h * residual(1 - frac);
	m_buf[(m_pos + 3) & 3] += h * residual(2 - frac);
}

void Blep::corner(double s, double frac)
{
	m_buf[m_pos] += s * residualRamp(-1 - frac);
	m_buf[(m_pos + 1) & 3] += s * residualRamp(-frac);
	m_buf[(m_pos + 2) & 3] += s * residualRamp(1 - frac);
	m_buf[(m_pos + 3) & 3] += s * residualRamp(2 - frac);
}

double Blep::push(double naive)
{
	m_buf[(m_pos + 2) & 3] += naive;
	const double out = m_buf[m_pos];
	m_buf[m_pos] = 0;
	m_pos = (m_pos + 1) & 3;
	return out;
}

// ---------------------------------------------------------------------------------------------
// The CEM3340's core

void Vco3340::reset(double phase)
{
	m_phase = phase;
	m_high = true;
	m_sawBlep.reset(phase);
	m_triBlep.reset(triOf(phase));
	m_pulseBlep.reset(1);
	m_saw = phase;
	m_tri = triOf(phase);
	m_pulse = 1;
	m_wrapFrac = 0;
}

void Vco3340::tick(double hz, double pw, double sync)
{
	const double dp = std::clamp(hz / m_rate, 0.0, 0.45);
	pw = std::clamp(pw, 0.0, 1.0);
	m_wrapFrac = 0;
	double t = 0, p = m_phase;
	// The pulse is the chip's comparator: high while the saw is under pin 5. A width that moved
	// across the phase since the last sample switches it at once.
	if (m_high != (p < pw)) {
		m_high = !m_high;
		m_pulseBlep.step(m_high ? 1 : -1, 1e-9);
	}
	bool syncPending = sync > 0;
	constexpr double kNever = 2;
	for (int guard = 0; guard < 8; ++guard) {
		const double tWrap = dp > 0 ? t + (1 - p) / dp : kNever;
		const double tFall = m_high && dp > 0 ? t + std::max(0.0, pw - p) / dp : kNever;
		const double tPeak = p < 0.5 && dp > 0 ? t + (0.5 - p) / dp : kNever;
		const double tSync = syncPending ? std::max(sync, t) : kNever;
		const double tn = std::min({tWrap, tFall, tPeak, tSync});
		if (tn > 1)
			break;
		p = std::min(1.0, p + (tn - t) * dp);
		t = tn;
		const double frac = std::max(tn, 1e-9);
		if (tn == tSync) {
			// Q101 pulls the core down: saw and triangle to their bottom, the pulse high
			syncPending = false;
			m_sawBlep.step(-p, frac);
			m_triBlep.step(-triOf(p), frac);
			if (p >= 0.5)
				m_triBlep.corner(4 * dp, frac);
			if (!m_high && pw > 0) {
				m_pulseBlep.step(1, frac);
				m_high = true;
			}
			p = 0;
			m_wrapFrac = frac;
		} else if (tn == tFall) {
			m_pulseBlep.step(-1, frac);
			m_high = false;
		} else if (tn == tPeak) {
			m_triBlep.corner(-4 * dp, frac);
			p = 0.5;
		} else {
			m_sawBlep.step(-1, frac);
			m_triBlep.corner(4 * dp, frac);
			if (!m_high && pw > 0) {
				m_pulseBlep.step(1, frac);
				m_high = true;
			}
			p = 0;
			m_wrapFrac = frac;
		}
	}
	p += (1 - t) * dp;
	m_phase = p;
	m_dp = dp;
	m_saw = m_sawBlep.push(p);
	m_tri = m_triBlep.push(triOf(p));
	m_pulse = m_pulseBlep.push(m_high ? 1 : 0);
}

} // namespace proone
