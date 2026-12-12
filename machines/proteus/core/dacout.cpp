// The DACs and the output filters (see dacout.h).
#include "dacout.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace proteus {

namespace {
constexpr double kPi = 3.14159265358979323846;
// SCH 3 (channel 1's designators): R46, R38, C26; R28, R21, C19, C13
constexpr double kR1 = 13.3e3, kR2 = 13.3e3, kC1 = 2200e-12, kR3 = 5.36e3, kR4 = 5.11e3, kC2 = 0.01e-6, kC3 = 220e-12;
constexpr double kTauSum = 10e3 * 100e-12;   // the summer: R32 10 k, C30 100 pF
constexpr double kDacVolts = 3.0;   // PCM56P: +-3 V full scale
constexpr int kTail = 24;           // input samples of the filter's response kept (it is under 1e-9 by then)

// the filter's state: vA (C1), u = vB - vP (C2), vP (C3, the output), and the summer's output
// (not inverted here); input held at `vin`
void deriv(const double s[4], double vin, double d[4])
{
	const double vA = s[0], u = s[1], vP = s[2];
	const double vB = u + vP;
	d[0] = ((vin - vA) / kR1 - vA / kR2 - (vA - vB) / kR3) / kC1;
	d[1] = ((vA - vB) / kR3 - u / kR4) / kC2;
	d[2] = (u / kR4) / kC3;
	d[3] = (vP - s[3]) / kTauSum;
}

double besselI0(double x)
{
	double sum = 1, term = 1;
	for (int k = 1; k < 60; k++)
	{
		term *= (x / (2 * k)) * (x / (2 * k));
		sum += term;
		if (term < 1e-17 * sum)
			break;
	}
	return sum;
}
} // namespace

double DacKernel::filterResponseDb(double f, bool summer)
{
	const std::complex<double> s(0, 2 * kPi * f);
	// nodal solve at A, B, P (out = P through the follower), input 1 V
	std::complex<double> a[3][4] = {
		{1 / kR1 + 1 / kR2 + s * kC1 + 1 / kR3, -1 / kR3, 0, 1 / kR1},
		{-1 / kR3, 1 / kR3 + s * kC2 + 1 / kR4, -(s * kC2 + 1 / kR4), 0},
		{0, -1 / kR4, 1 / kR4 + s * kC3, 0}};
	for (int i = 0; i < 3; i++)
	{
		const auto p = a[i][i];
		for (int j = i; j < 4; j++)
			a[i][j] /= p;
		for (int k = 0; k < 3; k++)
			if (k != i)
			{
				const auto f2 = a[k][i];
				for (int j = i; j < 4; j++)
					a[k][j] -= f2 * a[i][j];
			}
	}
	auto h = a[2][3];
	if (summer)
		h /= 1.0 + s * kTauSum;
	return 20 * std::log10(std::abs(h) / 0.5);
}

std::shared_ptr<const DacKernel> DacKernel::make(double inRate, double hostRate, bool summer)
{
	auto k = std::make_shared<DacKernel>();
	k->step = inRate / hostRate;
	const int P = k->phases;
	const double T = 1.0 / inRate, h = T / P;
	// the band limit: 0.5 ms either side, cut at 0.45 of the host's rate (and never above the
	// chip's own band's second image)
	const double halfSec = 0.5e-3;
	k->half = int(std::ceil(halfSec * inRate));
	const double fc = std::min(0.45 * hostRate, 1.5 * inRate);
	const double beta = 8.0;
	const int wHalf = k->half * P;
	std::vector<double> w(static_cast<size_t>(2 * wHalf + 1));
	double wsum = 0;
	for (int m = -wHalf; m <= wHalf; m++)
	{
		const double t = m * h;
		const double x = 2 * fc * t;
		const double sinc = m == 0 ? 1.0 : std::sin(kPi * x) / (kPi * x);
		const double r = double(m) / wHalf;
		const double win = besselI0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / besselI0(beta);
		w[size_t(m + wHalf)] = sinc * win;
		wsum += sinc * win;
	}
	for (auto &v : w)
		v /= wsum;   // unit gain at DC

	// the response to one DAC word held for a sample (1 V in): the step response, less itself a
	// sample later; RK4 at 1/8 of the grid step
	const int gLen = (kTail + 1) * P;
	std::vector<double> stepResp(static_cast<size_t>(gLen) + 1);
	{
		double s[4] = {0, 0, 0, 0};
		const int sub = 8;
		const double dt = h / sub;
		stepResp[0] = 0;
		for (int i = 1; i <= gLen; i++)
		{
			for (int j = 0; j < sub; j++)
			{
				double k1[4], k2[4], k3[4], k4[4], t[4];
				deriv(s, 1.0, k1);
				for (int c = 0; c < 4; c++) t[c] = s[c] + 0.5 * dt * k1[c];
				deriv(t, 1.0, k2);
				for (int c = 0; c < 4; c++) t[c] = s[c] + 0.5 * dt * k2[c];
				deriv(t, 1.0, k3);
				for (int c = 0; c < 4; c++) t[c] = s[c] + dt * k3[c];
				deriv(t, 1.0, k4);
				for (int c = 0; c < 4; c++) s[c] += dt / 6 * (k1[c] + 2 * k2[c] + 2 * k3[c] + k4[c]);
			}
			stepResp[size_t(i)] = summer ? s[3] : s[2];
		}
	}
	std::vector<double> g(static_cast<size_t>(gLen));
	for (int i = 0; i < gLen; i++)
		g[size_t(i)] = stepResp[size_t(i)] - (i >= P ? stepResp[size_t(i - P)] : 0.0);

	// kernel(tau) = (g * w)(tau), tau from -half to half + kTail + 1 input samples
	const int lo = -wHalf, hi = wHalf + gLen + P;
	std::vector<double> kern(size_t(hi - lo + 1), 0.0);
	for (int i = lo; i <= hi; i++)
	{
		double acc = 0;
		const int j0 = std::max(0, i - wHalf), j1 = std::min(gLen - 1, i + wHalf);
		for (int j = j0; j <= j1; j++)
			acc += g[size_t(j)] * w[size_t(i - j + wHalf)];
		kern[size_t(i - lo)] = acc;
	}
	auto kernAt = [&](double tau) {   // tau in input samples
		const double x = tau * P - lo;
		const int i = int(std::floor(x));
		if (i < 0 || i + 1 >= int(kern.size()))
			return 0.0;
		const double a = x - i;
		return kern[size_t(i)] + a * (kern[size_t(i + 1)] - kern[size_t(i)]);
	};

	// taps j = 0 .. taps-1 weigh input i0 + half - j at tau = frac - half + j
	k->taps = 2 * k->half + kTail + 2;
	k->table.assign(size_t((P + 1) * k->taps), 0.0f);
	const double lsb = kDacVolts / 32768.0;
	for (int q = 0; q <= P; q++)
	{
		const double frac = double(q) / P;
		for (int j = 0; j < k->taps; j++)
			k->table[size_t(q * k->taps + j)] = float(kernAt(frac - k->half + j) * lsb);
	}
	return k;
}

DacChannel::DacChannel(std::shared_ptr<const DacKernel> k) : m_k(std::move(k))
{
	m_n = m_k->taps + 2;
	m_buf.assign(size_t(2 * m_n), 0.0f);
	reset();
}

void DacChannel::reset()
{
	std::fill(m_buf.begin(), m_buf.end(), 0.0f);
	m_w = m_n - 1;
	m_pos = 0;
	m_inCount = 0;
}

void DacChannel::push(float word, std::vector<float> &out)
{
	m_w = m_w + 1 == m_n ? 0 : m_w + 1;
	m_buf[size_t(m_w)] = m_buf[size_t(m_w + m_n)] = word;
	++m_inCount;
	// an output at input time p needs inputs up to floor(p) + half
	while (m_pos + m_k->half <= double(m_inCount - 1))
	{
		out.push_back(interp(m_pos));
		m_pos += m_k->step;
	}
}

void DacChannel::pushSilent(std::vector<float> &out)
{
	m_w = m_w + 1 == m_n ? 0 : m_w + 1;
	m_buf[size_t(m_w)] = m_buf[size_t(m_w + m_n)] = 0.0f;
	++m_inCount;
	while (m_pos + m_k->half <= double(m_inCount - 1))
	{
		out.push_back(0.0f);
		m_pos += m_k->step;
	}
}

float DacChannel::interp(double p) const
{
	const int64_t i0 = int64_t(std::floor(p));
	const double ph = (p - double(i0)) * m_k->phases;
	const int q = std::min(int(ph), m_k->phases - 1);
	const float a = float(ph - q);
	const int taps = m_k->taps;
	const float *k0 = &m_k->table[size_t(q * taps)];
	const float *k1 = k0 + taps;
	// the newest input is index m_inCount - 1 at ring slot m_w; input i0 + half - j sits
	// (m_inCount - 1) - (i0 + half - j) slots back
	const int64_t newest = m_inCount - 1;
	const int back0 = int(newest - (i0 + m_k->half));   // slots back for j = 0
	const float *hist = &m_buf[size_t(m_w + m_n)];      // hist[-b] is b slots back
	float s0 = 0, s1 = 0;
	int j = 0;
	for (; j + 2 <= taps; j += 2)
	{
		const int b0 = back0 + j, b1 = back0 + j + 1;
		const float x0 = b0 < m_n && i0 + m_k->half - j >= 0 ? hist[-b0] : 0.0f;
		const float x1 = b1 < m_n && i0 + m_k->half - j - 1 >= 0 ? hist[-b1] : 0.0f;
		s0 += x0 * (k0[j] + a * (k1[j] - k0[j]));
		s1 += x1 * (k0[j + 1] + a * (k1[j + 1] - k0[j + 1]));
	}
	for (; j < taps; ++j)
	{
		const int b = back0 + j;
		const float x = b < m_n && i0 + m_k->half - j >= 0 ? hist[-b] : 0.0f;
		s0 += x * (k0[j] + a * (k1[j] - k0[j]));
	}
	return s0 + s1;
}

} // namespace proteus
