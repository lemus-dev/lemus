#include "cem3320.h"

#include <algorithm>
#include <cmath>

namespace proone {

namespace {
constexpr double kVT = 0.025852; // kT/q at 27 degrees C
constexpr double kPi = 3.14159265358979323846;

// Linear between lo + k and hi - k, bending exponentially onto lo and hi beyond (C1).
double knee(double x, double lo, double hi, double k, double *slope = nullptr)
{
	if (x > hi - k) {
		const double e = std::exp(-(x - (hi - k)) / k);
		if (slope)
			*slope = e;
		return hi - k * e;
	}
	if (x < lo + k) {
		const double e = std::exp((x - (lo + k)) / k);
		if (slope)
			*slope = e;
		return lo + k * e;
	}
	if (slope)
		*slope = 1;
	return x;
}
} // namespace

void Vcf3320::prepare(double rate)
{
	m_dt = 1.0 / rate;
	m_stats = {};
}

double Vcf3320::cellGain(double vC) const
{
	if (vC == m_gV && m_vt == m_gVt)
		return m_g;
	m_gV = vC;
	m_gVt = m_vt;
	// A_IO exp(-V_C / V_T), bending onto the cell's maximum gain
	const double g = m_p.aIO * std::exp(std::clamp(-vC / m_vt, -60.0, 20.0));
	const double r = g / m_p.gMax;
	m_g = g / std::pow(1 + r * r * r * r, 0.25);
	return m_g;
}

double Vcf3320::poleHz(double vC) const
{
	const double rEq = m_p.rF * m_p.rOut / (m_p.rF + m_p.rOut);
	return cellGain(vC) / (2 * kPi * rEq * m_p.cP);
}

void Vcf3320::reset(double sIn, double gIn)
{
	solveRest(sIn, gIn, 0);
	m_restPending = true;
	m_restS = sIn;
}

void Vcf3320::solveRest(double sIn, double gIn, double vC)
{
	// the quiescent point: no cell current (every input at I_REF, stage D's at I_REF + iOs/G), the
	// diodes' log law solved, OTA off
	const auto &p = m_p;
	const double gF = 1 / p.rF + 1 / p.rOut;
	for (int k = 0; k < 4; ++k) {
		const double iRef = k == 3 ? p.iRef + p.iOs / std::max(cellGain(vC), m_gFloor) : p.iRef;
		double vn = p.vDiode + kVT * std::log(iRef / p.iRef), v = p.vQuiescent;
		for (int it = 0; it < 50; ++it) {
			// I_in = I_REF at the cell: v from the node's other currents
			double s = iRef + vn / p.rF + p.vQuiescent / p.rOut;
			if (k == 0)
				s += -sIn + gIn * vn;
			else
				s -= (m_v[k - 1] - vn) / p.rC + (p.vee - vn) / p.rB;
			v = s / gF;
		}
		m_v[k] = v;
		m_vn[k] = vn;
		m_f[k] = 0;
	}
	m_hp = m_v[3];
	m_iRes = 0;
	m_u110 = 0;
}

double Vcf3320::tick(double sIn, double gIn, double vC, double iCr)
{
	if (m_restPending) {
		m_restPending = false;
		solveRest(m_restS, gIn, vC);
	}
	if (!(iCr > 0)) {
		step(sIn, gIn, vC, iCr, m_dt); // the loop open: nothing to solve
		return m_u110;
	}
	// A sample whose Newton doesn't converge is done again from where it started in 2, then 4, 8,
	// 16 steps, the inputs held across it, until every step converges; if even the 16 don't, they
	// stand and count as a failure. Over tools/corners' extremes no sample has needed it at 44.1, 48
	// or 96 kHz (2026-11-16): it is the safety net, so that a failure is never silent.
	++m_stats.solves;
	double v0[4], f0[4], vn0[4];
	std::copy(m_v, m_v + 4, v0);
	std::copy(m_f, m_f + 4, f0);
	std::copy(m_vn, m_vn + 4, vn0);
	const double hp0 = m_hp, iRes0 = m_iRes;
	if (step(sIn, gIn, vC, iCr, m_dt))
		return m_u110;
	++m_stats.retried;
	bool ok = false;
	for (int parts = 2; parts <= kMaxParts; parts *= 2) {
		std::copy(v0, v0 + 4, m_v);
		std::copy(f0, f0 + 4, m_f);
		std::copy(vn0, vn0 + 4, m_vn);
		m_hp = hp0;
		m_iRes = iRes0;
		ok = true;
		// the last try takes every step, converged or not, so the sample is always a whole one
		for (int k = 0; k < parts && (ok || parts == kMaxParts); ++k)
			ok = step(sIn, gIn, vC, iCr, m_dt / parts) && ok;
		if (ok)
			break;
	}
	if (!ok)
		++m_stats.failures;
	return m_u110;
}

bool Vcf3320::step(double sIn, double gIn, double vC, double iCr, double dt)
{
	const auto &p = m_p;
	const double h = dt / p.cP;
	const double G = cellGain(vC);
	const double gF = 1 / p.rF + 1 / p.rOut;
	const double d = 1 / (1 + h * G * gF / 2);

	// stage D's reference with the control feedthrough's offset (Parts::iOs): I_REF + iOs / G
	const double iRefD = p.iRef + p.iOs / std::max(G, m_gFloor);

	// Each stage, for this sample: v_k = alpha_k + beta_k u_k, u_0 the resonance current into IN A,
	// u_k the stage before.
	double alpha[4], beta[4];
	for (int k = 0; k < 4; ++k) {
		const double vn = m_vn[k];
		double K = (k == 3 ? iRefD : p.iRef) + vn / p.rF + p.vQuiescent / p.rOut;
		if (k == 0)
			K += -sIn + gIn * vn;
		else
			K += vn / p.rC - (p.vee - vn) / p.rB;
		alpha[k] = (m_v[k] + h / 2 * m_f[k] + h / 2 * G * K) * d;
		beta[k] = -(h / 2) * G * d * (k == 0 ? 1.0 : 1 / p.rC);
	}
	double A = alpha[0], B = beta[0];
	for (int k = 1; k < 4; ++k) {
		A = alpha[k] + beta[k] * A;
		B = beta[k] * B;
	}

	// The resonance loop: OUT D through C143 into U110 (x3.4, its rails), R1162 into pin 8 (R1163
	// and the pin's 3.6k to ground), the OTA's current out of IN A.
	const double rp = p.r1163 * p.rPin8 / (p.r1163 + p.rPin8);
	const double div = rp / (p.r1162 + rp);
	const double icr = std::max(iCr, 0.0);
	double I = m_iRes;
	bool converged = true;
	if (icr > 0) {
		// From the last sample's current Newton takes at most 4 iterations over tools/corners'
		// extremes (44.1, 48 and 96 kHz). Up to 10 (it was 6), so the retry stays a safety net:
		// capped at 3, millions of the corners' samples are retried, and steps of two lengths
		// mixed leave broadband noise (median flatness up to 0.55 where a tone should be).
		converged = false;
		for (int it = 0; it < kNewtonIterations; ++it) {
			const double vD = A + B * I;
			double slope;
			const double u = knee(p.u110Gain * (vD - m_hp), -p.u110Sat, p.u110Sat, 0.5, &slope);
			const double t = std::tanh(div * u / p.vLin);
			const double g = I + icr * t;
			const double dg = 1 + icr * (1 - t * t) * (div / p.vLin) * slope * p.u110Gain * B;
			const double step = g / dg;
			I -= step;
			if (std::fabs(step) < 1e-12) {
				converged = true;
				break;
			}
		}
	} else
		I = 0;
	m_iRes = I;

	// The stages in order, now with the cells' limits: no negative input current (the cell slews at
	// G I_REF), the buffers' swing.
	double u = I;
	for (int k = 0; k < 4; ++k) {
		const double v0 = m_v[k];
		double v = alpha[k] + beta[k] * u;
		const double vn = m_vn[k];
		double iIn = (v - vn) / p.rF + (v - p.vQuiescent) / p.rOut;
		if (k == 0)
			iIn += sIn - gIn * vn + u;
		else
			iIn += (u - vn) / p.rC + (p.vee - vn) / p.rB;
		const double iRefK = k == 3 ? iRefD : p.iRef;
		double f = G * (iRefK - iIn);
		if (iIn < 0) {
			iIn = 0;
			f = G * iRefK;
			v = v0 + h / 2 * (m_f[k] + f);
		}
		double slope;
		const double vc = knee(v, p.vOutLo, p.vOutHi, 0.3, &slope);
		f *= slope; // the cell's current runs out against the buffer's swing
		m_v[k] = vc;
		m_f[k] = f;
		m_vn[k] = p.vDiode + kVT * std::log(std::max(iIn, 1e-10) / p.iRef);
		u = vc;
	}

	m_hp += dt / (p.r1145 * p.c143) * (m_v[3] - m_hp);
	m_u110 = knee(p.u110Gain * (m_v[3] - m_hp), -p.u110Sat, p.u110Sat, 0.5);
	return converged;
}

} // namespace proone
