#pragma once

#include <cstdint>

namespace tr606 {

// The voices, in the order the board keeps them.
enum class Voice : uint8_t { BD, SD, LT, HT, CY, OH, CH, Count };
constexpr int kVoices = int(Voice::Count);

// The instrument data the CPU holds on its ports while it fires the trigger (service notes p.2
// and p.4): PF0 LT, PF1 SD, PF2 BD, PF3 AC; PE0 CH, PE1 OH, PE2 CY, PE3 HT. One bit per voice
// in Voice order, then the accent.
enum : uint16_t {
	kBitBD = 1 << 0, kBitSD = 1 << 1, kBitLT = 1 << 2, kBitHT = 1 << 3, kBitCY = 1 << 4, kBitOH = 1 << 5,
	kBitCH = 1 << 6, kBitAC = 1 << 7,
};
constexpr uint16_t bitOf(Voice v) { return uint16_t(1u << unsigned(v)); }

} // namespace tr606
