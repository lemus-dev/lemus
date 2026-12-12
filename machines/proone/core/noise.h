// The noise source (docs/circuit/mixer-noise.md): Q103's emitter-base junction in avalanche, white
// to well past the audio band; a gaussian stream at the internal rate stands in for it, its level a
// parameter fitted to recordings.
#pragma once

#include <cmath>
#include <cstdint>

namespace proone {

class NoiseSource {
public:
	void seed(uint64_t s)
	{
		m_s[0] = s ^ 0x9e3779b97f4a7c15ull;
		m_s[1] = (s * 0xbf58476d1ce4e5b9ull) | 1;
		m_haveSpare = false;
	}
	// One sample of unit-variance gaussian noise.
	double gauss()
	{
		if (m_haveSpare) {
			m_haveSpare = false;
			return m_spare;
		}
		double u, v, s;
		do {
			u = 2 * uniform() - 1;
			v = 2 * uniform() - 1;
			s = u * u + v * v;
		} while (s >= 1 || s == 0);
		const double k = std::sqrt(-2 * std::log(s) / s);
		m_spare = v * k;
		m_haveSpare = true;
		return u * k;
	}

	// One sample of unit-variance noise, uniform: cheaper, for sources far under the signal whose
	// distribution can't be heard.
	double white() { return 3.4641016151377544 * (uniform() - 0.5); }

private:
	double uniform()
	{
		// xorshift128+
		uint64_t a = m_s[0];
		const uint64_t b = m_s[1];
		m_s[0] = b;
		a ^= a << 23;
		m_s[1] = a ^ b ^ (a >> 17) ^ (b >> 26);
		return double((m_s[1] + b) >> 11) * (1.0 / 9007199254740992.0);
	}
	uint64_t m_s[2] = {0x9e3779b97f4a7c15ull, 0xbf58476d1ce4e5b9ull};
	bool m_haveSpare = false;
	double m_spare = 0;
};

} // namespace proone
