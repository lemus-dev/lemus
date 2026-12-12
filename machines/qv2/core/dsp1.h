// Alesis DSP1 (2-27-0022, "ASIC DIG FX PROCESSOR 84-PIN DSP1"): the QuadraVerb 2's effects
// processor. Decoded in this project from what firmware 2.01 writes to it (docs/dsp1.md); its later
// relative, the AL3201, has a published data sheet with the same LFO and chorus scheme. No JUCE.
//
// The 80C31 sees 16 registers (A0-A3, FX-CS at 8010h-801Fh):
//   0-3   a 32-bit program word's bytes, register 0 the low byte
//   4     write: the word's index (0-127): the bytes written since the last index replace the
//         word's, at the next word clock (busy, status bit 4)
//         read: the left input's peak (the VU meter)
//   5     read: the right input's peak
//   7     write: bit 0 is echoed, inverted, in status bit 0 at the next word clock (the firmware
//         times it: its sample clock check)
//   8     LFO register select: bits 2 and 0 the LFO, bit 1 rate (1) or depth (0), bits 7-4 ramp
//         mode for LFOs 3-0
//   9, A  the LFO register's low and high bytes; the write to A sets it
//   B     read: status (bit 0 the register 7 echo, bit 4 busy)
//   C, 6, F  written at power-up and after loads (clock source and output control); not modelled
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace qv2 {

class Dsp1 {
public:
	static constexpr int kWords = 128;      // instructions per word clock
	static constexpr int kMemBits = 18;     // 256K words of delay memory (HM514260, 16 bits)
	static constexpr int kMemWords = 1 << kMemBits;

	Dsp1();
	void reset();

	// The host port.
	void write(int reg, uint8_t v);
	uint8_t read(int reg);

	// One word clock. Inputs are the A/D's 18-bit codes; outputs the D/A's 18-bit codes.
	void tick(int32_t inL, int32_t inR, int32_t &outL, int32_t &outR);
	// A word clock with the program held (asleep): the host port's writes still land and the status
	// answers, so the firmware's checks pass; the memory and the LFOs stay as they are.
	void tickHeld();

	uint32_t word(int i) const { return m_prog[size_t(i & (kWords - 1))]; }
	uint16_t lfoRate(int n) const { return m_lfoRate[size_t(n & 3)]; }
	uint16_t lfoDepth(int n) const { return m_lfoDepth[size_t(n & 3)]; }
	uint8_t lfoRampMask() const { return m_rampMask; }
	uint64_t programWrites() const { return m_programWrites; }
	bool overflow = false; // the accumulator clipped since cleared

private:
	struct Lfo {
		// sine: a rotating pair; ramp: a 24-bit phase stepping 16 F a sample
		int64_t s = 0, c = 0;
		int32_t ramp = 0;
		int dir = 1;
	};
	// What a latch instruction holds for the next ones, per LFO (a latch takes a pair, as the AL3201's).
	struct Latched {
		int32_t value[2] = {0, 0}; // the sin and cos (ramp A and B) outputs, +-2^23
		int32_t xfade[2] = {0, 0}; // the crossfade coefficients, 0..2^23
	};

	void applyPending();
	void stepLfos();
	int32_t lfoOut(int n, int phase) const;
	int32_t lfoXfade(int n, int phase) const;
	int32_t memRead(uint32_t addr, int32_t inL, int32_t inR) const;

	std::array<uint32_t, kWords> m_prog{};
	std::array<uint8_t, 4> m_word{};
	uint8_t m_wordMask = 0; // the word's bytes written since the last index
	std::array<uint16_t, 4> m_lfoRate{}, m_lfoDepth{};
	uint8_t m_rampMask = 0, m_lfoSel = 0, m_lfoLow = 0;
	std::array<Lfo, 4> m_lfo{};
	std::array<Latched, 4> m_latched{};
	std::vector<int16_t> m_mem;
	uint32_t m_ptr = 0;
	int32_t m_acc = 0, m_b = 0, m_c = 0;
	uint8_t m_status = 0;
	int m_pend7 = -1, m_pendIndex = -1;
	uint32_t m_pendWord = 0;
	int32_t m_peak[2] = {0, 0};
	uint64_t m_programWrites = 0;
};

} // namespace qv2
