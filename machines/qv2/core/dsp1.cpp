#include "dsp1.h"

#include <algorithm>
#include <cstdlib>

namespace qv2 {

namespace {
constexpr int32_t kAccMax = (1 << 23) - 1, kAccMin = -(1 << 23);
constexpr uint32_t kMemMask = Dsp1::kMemWords - 1;

inline int32_t sat24(int64_t v, bool &ovf)
{
	if (v > kAccMax) {
		ovf = true;
		return kAccMax;
	}
	if (v < kAccMin) {
		ovf = true;
		return kAccMin;
	}
	return int32_t(v);
}

inline int16_t sat16(int32_t v)
{
	return int16_t(std::clamp(v, -32768, 32767));
}

// The LFO register select: bits 2 and 0 the LFO (0x00/02, 0x04/06, 0x01/03, 0x05/07 are LFOs 0-3,
// as the chorus instructions' select bits number them).
inline int lfoIndex(uint8_t sel)
{
	return ((sel & 1) << 1) | ((sel >> 2) & 1);
}
} // namespace

Dsp1::Dsp1() : m_mem(size_t(kMemWords), 0)
{
	reset();
}

void Dsp1::reset()
{
	m_prog.fill(0);
	m_word.fill(0);
	m_wordMask = 0;
	m_lfoRate.fill(0);
	m_lfoDepth.fill(0);
	m_rampMask = m_lfoSel = m_lfoLow = 0;
	for (auto &l : m_lfo) {
		l = Lfo{};
		l.c = (1 << 23) - 1;
	}
	m_latched = {};
	std::fill(m_mem.begin(), m_mem.end(), int16_t(0));
	m_ptr = 0;
	m_acc = m_b = m_c = 0;
	m_status = 0;
	m_pend7 = m_pendIndex = -1;
	m_pendWord = 0;
	m_peak[0] = m_peak[1] = 0;
	overflow = false;
}

void Dsp1::write(int reg, uint8_t v)
{
	switch (reg & 15) {
	case 0: case 1: case 2: case 3:
		m_word[size_t(reg & 3)] = v;
		m_wordMask = uint8_t(m_wordMask | (1 << (reg & 3)));
		break;
	case 4: {
		// only the bytes written since the last index replace the word's: the firmware updates a
		// coefficient by writing register 3 alone (the phaser), an address by 0-2 alone (sampling)
		m_pendIndex = v & (kWords - 1);
		uint32_t w = m_prog[size_t(m_pendIndex)];
		for (int b = 0; b < 4; ++b)
			if (m_wordMask & (1 << b))
				w = (w & ~(0xffu << (8 * b))) | uint32_t(m_word[size_t(b)]) << (8 * b);
		m_pendWord = w;
		m_wordMask = 0;
		m_status |= 0x10;
		++m_programWrites;
		break;
	}
	case 7:
		m_pend7 = (~v) & 1;
		break;
	case 8:
		m_lfoSel = v;
		m_rampMask = uint8_t(v >> 4);
		break;
	case 9:
		m_lfoLow = v;
		break;
	case 10: {
		const uint16_t value = uint16_t(m_lfoLow | v << 8);
		const int n = lfoIndex(m_lfoSel);
		if (m_lfoSel & 2)
			m_lfoRate[size_t(n)] = value;
		else
			m_lfoDepth[size_t(n)] = value;
		break;
	}
	default:
		break;
	}
}

uint8_t Dsp1::read(int reg)
{
	switch (reg & 15) {
	case 4:
	case 5: {
		const int ch = (reg & 15) - 4;
		const uint8_t v = uint8_t(std::min(m_peak[ch] >> 9, 255));
		m_peak[ch] = 0;
		return v;
	}
	case 11:
		return m_status;
	default:
		return 0;
	}
}

void Dsp1::stepLfos()
{
	for (int n = 0; n < 4; ++n) {
		Lfo &l = m_lfo[size_t(n)];
		const uint16_t rate = m_lfoRate[size_t(n)];
		const int64_t f = rate & 0x7fff;
		const bool down = (rate & 0x8000) != 0;
		if ((m_rampMask >> n) & 1) {
			// a sawtooth over the 24-bit range, 16 F a sample (the AL3201's 0x400000 F/M, M = 0x3FFFF);
			// with bit 15 clear the ramp falls, so the taps' delay shortens and the pitch rises
			// ("+ Perfect 5th": rate 008E)
			const int32_t step = int32_t(16 * f) * (down ? 1 : -1);
			l.ramp = int32_t(uint32_t(l.ramp + step) << 8) >> 8;
		} else {
			// A sin(n F/M): the pair rotates by F/2^18 radians a sample
			const int64_t ff = down ? -f : f;
			l.s += (l.c * ff) >> 18;
			l.c -= (l.s * ff) >> 18;
		}
	}
}

int32_t Dsp1::lfoOut(int n, int phase) const
{
	const Lfo &l = m_lfo[size_t(n)];
	if ((m_rampMask >> n) & 1) {
		const int32_t r = phase ? int32_t(uint32_t(l.ramp + (1 << 23)) << 8) >> 8 : l.ramp;
		return r;
	}
	const int64_t v = phase ? l.c : l.s;
	return int32_t(std::clamp<int64_t>(v, kAccMin, kAccMax));
}

int32_t Dsp1::lfoXfade(int n, int phase) const
{
	// 0 where the ramp wraps, full scale half a period away (the crossfade "1" of the AL3201)
	const int32_t v = lfoOut(n, phase);
	return kAccMax - std::min(std::abs(v), kAccMax);
}

int32_t Dsp1::memRead(uint32_t addr, int32_t inL, int32_t inR) const
{
	(void)inL;
	(void)inR;
	return int32_t(m_mem[addr]) * 256;
}

void Dsp1::applyPending()
{
	if (m_pendIndex >= 0) {
		m_prog[size_t(m_pendIndex)] = m_pendWord;
		m_pendIndex = -1;
		m_status &= uint8_t(~0x10);
	}
	if (m_pend7 >= 0) {
		m_status = uint8_t((m_status & ~1) | m_pend7);
		m_pend7 = -1;
	}
}

void Dsp1::tickHeld()
{
	applyPending();
}

void Dsp1::tick(int32_t inL, int32_t inR, int32_t &outL, int32_t &outR)
{
	applyPending();
	m_peak[0] = std::max(m_peak[0], std::abs(inL));
	m_peak[1] = std::max(m_peak[1], std::abs(inR));
	stepLfos();

	const int32_t inWord[2] = {inL * 64, inR * 64}; // 18-bit codes, left-justified in 24 bits
	for (int i = 0; i < kWords; ++i) {
		const uint32_t w = m_prog[size_t(i)];
		const int coef = int(w >> 24);
		const int op = int((w >> 18) & 0x3f);
		const uint32_t a = w & kMemMask;
		const bool neg = (op & 1) != 0, wr = (op & 2) != 0;

		if ((op & 0x38) == 0x38) {
			// chorus mode: the coefficient byte steers the LFO block
			const int sel = (coef >> 1) & 3, phase = coef & 1;
			if (coef & 8) {
				// a latch takes both LFOs of the pair (0/1 or 2/3), as the AL3201's
				for (int n = sel & 2; n <= (sel | 1); ++n)
					for (int ph = 0; ph < 2; ++ph) {
						m_latched[size_t(n)].value[ph] = lfoOut(n, ph);
						m_latched[size_t(n)].xfade[ph] = lfoXfade(n, ph);
					}
			}
			const Latched &lt = m_latched[size_t(sel)];
			int32_t k; // coefficient, 8 fraction bits
			uint32_t addr = a;
			if (coef & 0x40) {
				k = lt.xfade[phase] >> 15;
			} else {
				const int64_t depth = m_lfoDepth[size_t(sel)] & 0x3fff;
				// +-A/8 samples at full scale, 8 fraction bits
				int64_t off = (int64_t(lt.value[phase]) * depth) >> 18;
				if (coef & 0x10)
					off = ~off;
				k = int32_t(off & 0xff);
				addr = uint32_t(int64_t(a) + (off >> 8)) & kMemMask;
			}
			if (coef & 0x20)
				k = 255 - k;
			if (neg)
				k = -k;
			int32_t x;
			if (wr) {
				x = m_acc;
				m_mem[(m_ptr + addr) & kMemMask] = sat16(m_acc >> 8);
			} else
				x = memRead((m_ptr + addr) & kMemMask, inL, inR);
			const int64_t addend = (coef & 0x80) ? m_acc : 0;
			m_acc = sat24(((int64_t(x) * k) >> 8) + addend, overflow);
			continue;
		}

		int32_t x;
		const bool io = a <= 1;
		if (wr) {
			x = m_acc;
			if (io) {
				if (a == 0)
					outL = std::clamp(m_acc >> 6, -(1 << 17), (1 << 17) - 1);
				else
					outR = std::clamp(m_acc >> 6, -(1 << 17), (1 << 17) - 1);
			} else
				m_mem[(m_ptr + a) & kMemMask] = sat16(m_acc >> 8);
		} else
			x = io ? inWord[a] : memRead((m_ptr + a) & kMemMask, inL, inR);
		const int32_t k = neg ? -coef : coef;
		// bits 22-20: the addend (and the C register)
		int64_t addend = 0;
		bool latchC = false;
		switch ((op >> 2) & 7) {
		case 1: addend = m_acc; break;
		case 2: addend = m_acc >> 8; break; // double precision: the previous product's low part
		case 3: addend = m_b; break;
		case 4: addend = m_c; break;
		case 5: latchC = true; break; // C takes the multiplicand (the data, or a write's ACC)
		default: break;
		}
		const int32_t acc = sat24(((int64_t(x) * k) >> 8) + addend, overflow);
		if (op & 0x20)
			m_b = x;
		if (latchC)
			m_c = x;
		m_acc = acc;
	}
	m_ptr = (m_ptr - 1) & kMemMask;
}

} // namespace qv2
