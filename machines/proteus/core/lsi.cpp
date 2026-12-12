// LSI #1 and the DAC feed (see lsi.h). The arithmetic follows MAME's proteus_snd.cpp (BSD-3,
// Grant McNaught) step for step.
#include "lsi.h"

#include <algorithm>
#include <cstdlib>

namespace proteus {

namespace {
#include "lsi_kernels.inc"

int32_t sext(uint32_t v, int bits)
{
	const uint32_t m = 1u << (bits - 1);
	v &= (1u << bits) - 1;
	return int32_t((v ^ m) - m);
}
} // namespace

void Lsi::reset()
{
	std::fill(std::begin(m_regs), std::end(m_regs), uint16_t(0));
	for (auto &v : m_voice)
		v = Voice();
}

uint32_t Lsi::levelToGain(uint16_t level)
{
	const uint32_t e = (level >> 9) & 7;
	const uint32_t m = level & 0x1ff;
	return e ? ((0x200 | m) << (e - 1)) : m;
}

namespace {
// kKernels' steps: kDelta[t][a] = kKernels[t][a + 1] - kKernels[t][a], past the end to 0
struct KernelDeltas {
	int32_t d[8][129];
	KernelDeltas()
	{
		for (int t = 0; t < 8; t++)
			for (int a = 0; a <= 128; a++)
				d[t][a] = (a < 128 ? kKernels[t][a + 1] : 0) - kKernels[t][a];
	}
};
const KernelDeltas kDelta;
}

int32_t Lsi::interpolate(const Voice &vc) const
{
	// 8 taps: words addr+1 .. addr+8 around the position addr + 4 + frac / 4096. Tap j sits
	// u = ((3 - j) << 12) + frac (j <= 3) or ((j - 3) << 12) - frac (j >= 4) from the position, on
	// the kernel at u / 128, linear between its points: the integer sums MAME's model takes
	const int tone = int((vc.pitch >> 21) & 7);
	const int32_t *const k = kKernels[tone];
	const int32_t *const d = kDelta.d[tone];
	const int32_t f = vc.frac & 0xfff;
	int32_t s[8];
	const uint32_t base = (vc.addr + 1) & 0x3fffff;
	if (base + 8 <= m_waves.size() && base + 8 <= 0x400000)
	{
		const int16_t *w = &m_waves[base];
		for (int j = 0; j < 8; j++)
			s[j] = w[j];
	}
	else
		for (int j = 0; j < 8; j++)
			s[j] = romWord(vc.addr + 1 + uint32_t(j));
	const int32_t aLo = f >> 7, wLo = f & 127;          // taps 0-3
	const int32_t aHi = (-f) >> 7, wHi = (-f) & 127;    // taps 4-7
	int64_t acc = 0;
	for (int j = 0; j < 4; j++)
	{
		const int32_t a = ((3 - j) << 5) + aLo;
		acc += int64_t(s[j]) * (k[a] + ((d[a] * wLo) >> 7));
	}
	for (int j = 4; j < 8; j++)
	{
		const int32_t a = ((j - 3) << 5) + aHi;
		acc += int64_t(s[j]) * (k[a] + ((d[a] * wHi) >> 7));
	}
	return std::clamp<int32_t>(int32_t(acc >> 16), -65536, 65535);
}

void Lsi::step(Voice &vc)
{
	// 18-bit signed increment: integer part bits 17-12 (signed), fraction bits 11-0
	const bool reverse = (vc.pitch >> 17) & 1;
	const int32_t whole = sext(vc.pitch >> 12, 6);
	const uint32_t pos = (vc.frac & 0xfff) + (vc.pitch & 0xfff);
	vc.frac = uint16_t(pos & 0xfff);
	vc.addr = (vc.addr + uint32_t(whole) + (pos >> 12)) & kAddrMask;
	const bool passed = reverse ? (vc.addr < vc.loopEnd && vc.loopEnd < vc.loopStart)
	                            : (vc.addr > vc.loopEnd && vc.loopEnd >= vc.loopStart);
	if (passed)
		vc.addr = (vc.addr - (vc.loopEnd - vc.loopStart)) & kAddrMask;
}

uint16_t Lsi::read(int word)
{
	const int v = (word >> 4) & (kVoices - 1);
	const int r = word & 15;
	if (r == 0x18 / 2)
	{
		Voice &vc = m_voice[v];
		const uint16_t data = uint16_t(romWord(vc.addr + 4));
		if ((vc.pitch >> 18) & 1)
			step(vc);
		return data;
	}
	return m_regs[word & (kWords - 1)];
}

void Lsi::write(int word, uint16_t data, uint16_t mask)
{
	word &= kWords - 1;
	m_regs[word] = uint16_t((m_regs[word] & ~mask) | (data & mask));
	const int v = word >> 4;
	const int r = word & 15;
	Voice &vc = m_voice[v];
	switch (r)
	{
	case 0x00 / 2: case 0x02 / 2:
		vc.addr = regLong(v, 0) & kAddrMask;
		vc.frac = 0;
		break;
	case 0x04 / 2: case 0x06 / 2:
		vc.pitch = regLong(v, 2);
		break;
	case 0x08 / 2: case 0x0a / 2:
		vc.env = regLong(v, 4);
		if (r == 0x0a / 2 && ((vc.env >> 9) & 1))
			vc.level = uint16_t((vc.env >> 12) & 0xfff);
		break;
	case 0x10 / 2: case 0x12 / 2:
		vc.loopStart = regLong(v, 8) & kAddrMask;
		break;
	case 0x14 / 2: case 0x16 / 2:
		vc.loopEnd = ~regLong(v, 10) & kAddrMask;
		break;
	default:
		break;
	}
}

bool Lsi::silent() const
{
	for (const Voice &vc : m_voice)
		if (vc.level != 0 || ((vc.env >> 12) & 0xfff) != 0)
			return false;
	return true;
}

void Lsi::render(int16_t out[kOutputs])
{
	int64_t sum[kOutputs] = {};
	for (Voice &vc : m_voice)
	{
		// envelope: move the 12-bit float level toward the target by the signed rate
		const uint16_t target = uint16_t((vc.env >> 12) & 0xfff);
		const int32_t rate = sext(vc.env, 9);
		if (vc.level != target)
		{
			int32_t lvl = vc.level;
			const int32_t delta = rate ? std::abs(rate) : 1;
			if (lvl < target)
				lvl = std::min<int32_t>(lvl + delta, target);
			else
				lvl = std::max<int32_t>(lvl - delta, target);
			vc.level = uint16_t(lvl);
		}

		if (vc.level != 0)
		{
			const int32_t smp = interpolate(vc);
			const int32_t o = int32_t((int64_t(smp) * levelToGain(vc.level)) >> 16);
			const int32_t p = vc.pan & 0x0f;
			int pair = (vc.pan >> 4) & 3;
			if (pair == 3)
				pair = 0;   // not written by the firmware seen so far
			sum[pair * 2] += o * p;
			sum[pair * 2 + 1] += o * (15 - p);
		}

		if (!((vc.pitch >> 18) & 1))
			step(vc);
	}
	// pan weights sum to 15: one voice at full level hard to one side peaks near 65472 * 15 >> 6
	for (int c = 0; c < kOutputs; c++)
		out[c] = int16_t(std::clamp<int64_t>(sum[c] >> 6, -32768, 32767));
}

void Lsi::serialize(StateIo &io)
{
	io.all(m_regs);
	for (Voice &v : m_voice)
		io.all(v.addr, v.frac, v.pitch, v.env, v.loopStart, v.loopEnd, v.level, v.pan);
}

} // namespace proteus
