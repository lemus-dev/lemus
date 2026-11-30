// Korg's M1 factory preload (M1preld.syx, the All Data dump Korg publishes for reloading an M1):
// the 100 programs out of it, 143 bytes each, as they go into battery RAM.
#ifndef LEMUS_KORGM1_PRELOAD_H
#define LEMUS_KORGM1_PRELOAD_H

#pragma once

#include <cstdint>
#include <vector>

namespace korgm1 {

// Empty if the bytes aren't that dump.
inline std::vector<uint8_t> preloadPrograms(const uint8_t *syx, size_t size)
{
	// F0 42 3n 19 50 ...: Korg, channel n, M1, All Data dump. The data after the first eight bytes
	// comes in groups of eight: a byte of the next seven bytes' top bits (bit 0 for the first),
	// then the seven bytes' low seven bits.
	if (size < 0x8000 || syx[0] != 0xf0 || syx[1] != 0x42 || (syx[2] & 0xf0) != 0x30 || syx[3] != 0x19 || syx[4] != 0x50)
		return {};
	std::vector<uint8_t> data;
	data.reserve(size);
	for (size_t i = 8; i + 1 < size; i += 8)
	{
		const uint8_t msb = syx[i];
		for (size_t j = 1; j < 8 && i + j < size && syx[i + j] != 0xf7; j++)
			data.push_back(uint8_t(syx[i + j] | (((msb >> (j - 1)) & 1) << 7)));
	}
	// the programs follow the combinations and global data (from the factory dump's layout)
	constexpr size_t kPrograms = 0x33cd, kSize = 100 * 143;
	if (data.size() < kPrograms + kSize)
		return {};
	std::vector<uint8_t> p(data.begin() + kPrograms, data.begin() + kPrograms + kSize);
	for (int i = 0; i < 100; i++)   // every name printable
		for (int c = 0; c < 10; c++)
		{
			const uint8_t ch = p[size_t(i * 143 + c)];
			if (ch != 0 && (ch < 0x20 || ch > 0x7e))
				return {};
		}
	return p;
}

} // namespace korgm1

#endif
