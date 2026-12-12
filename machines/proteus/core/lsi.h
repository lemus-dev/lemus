// LSI #1 (IC357), the Proteus/1's 32-voice sample player, and the part of LSI #2 (IC367) that
// holds each voice's output pair and pan and feeds the six DACs.
//
// A port of MAME's proteus_snd device (src/mame/emusys/proteus_snd.cpp, BSD-3, Grant McNaught),
// which reconstructs the chip from the XR firmware v2.00/v2.30 and E-mu's patent US 5,111,727;
// see docs/research.md for what is read from the firmware and what is inferred. Changes from
// MAME: the three output pairs go to their own DACs instead of one stereo mix.
//
// Registers (CPU 0x800000 + voice x 0x20, 16-bit words; MAME's labels):
//   +00 address (24 bits, the sample start - 4), +04 pitch (bits 17-0 a signed increment with 12
//   fraction bits; bit 18 step on CPU read; bits 23-21 tone = interpolation kernel), +08 envelope
//   (bits 23-12 target level, 11-9 mode, 8-0 signed rate), +10 loop start, +14 NOT loop end,
//   +18 read: the ROM word at the position.
// Pan bytes (CPU 0x500009 + 2 x voice): bits 5-4 the output pair (main, sub 1, sub 2), bits 3-0
// the position, 15 = left, 0 = right.
#pragma once

#include "stateio.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace proteus {

class Lsi {
public:
	static constexpr int kVoices = 32;
	static constexpr int kWords = kVoices * 16;   // register words
	static constexpr int kOutputs = 6;            // main L/R, sub 1 L/R, sub 2 L/R
	static constexpr double kClock = 20e6;        // from the 40 MHz crystal
	static constexpr double kRate = kClock / (kVoices * 16);   // 39,062.5 Hz

	// the wave ROMs as 16-bit words in the chip's address order (2 M words for the Proteus/1 set)
	void setWaves(std::vector<int16_t> waves) { m_waves = std::move(waves); }
	void reset();

	uint16_t read(int word);
	void write(int word, uint16_t data, uint16_t mask = 0xffff);
	void writePan(int voice, uint8_t data) { m_voice[voice & (kVoices - 1)].pan = data; }

	// one output sample: the six DAC words (16-bit, two's complement)
	void render(int16_t out[kOutputs]);
	// every voice's level and target at zero: the output is exact zeros
	bool silent() const;

	void serialize(StateIo &io);

	struct Voice {
		uint32_t addr = 0;       // integer word address (+00)
		uint16_t frac = 0;       // 12-bit fraction (internal)
		uint32_t pitch = 0;      // +04
		uint32_t env = 0;        // +08
		uint32_t loopStart = 0;  // +10
		uint32_t loopEnd = 0;    // NOT of +14
		uint16_t level = 0;      // the current 12-bit float level
		uint8_t pan = 0x08;
	};
	const Voice &voice(int v) const { return m_voice[v]; }

private:
	static constexpr uint32_t kAddrMask = 0xffffff;
	uint32_t regLong(int v, int word) const
	{
		return uint32_t(m_regs[v * 16 + word]) << 16 | m_regs[v * 16 + word + 1];
	}
	int16_t romWord(uint32_t a) const
	{
		// four 1 M-word banks' worth of address; the stock set fills the first 2 M words, the
		// rest reads as nothing; bits 22-23 are not decoded (MAME's mirror)
		a &= 0x3fffff;
		return a < m_waves.size() ? m_waves[a] : int16_t(0);
	}
	static uint32_t levelToGain(uint16_t level);
	int32_t interpolate(const Voice &vc) const;
	static void step(Voice &vc);

	std::vector<int16_t> m_waves;
	uint16_t m_regs[kWords] = {};
	Voice m_voice[kVoices];
};

} // namespace proteus
