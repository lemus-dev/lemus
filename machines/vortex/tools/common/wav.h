// WAV files for the Vortex's tools: read 16-, 24- or 32-bit PCM and 32-bit float, write 32-bit
// float stereo. No JUCE.
#pragma once

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace vortex::wav {

inline std::vector<uint8_t> readFile(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Channels 0 and 1 (a mono file twice); false if it isn't a WAV this reads.
inline bool read(const std::string &path, std::vector<float> &l, std::vector<float> &r, double &rate)
{
	const auto d = readFile(path);
	if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0)
		return false;
	int format = 0, channels = 0, bits = 0;
	size_t at = 12;
	while (at + 8 <= d.size()) {
		uint32_t size;
		std::memcpy(&size, d.data() + at + 4, 4);
		const uint8_t *body = d.data() + at + 8;
		if (std::memcmp(d.data() + at, "fmt ", 4) == 0 && size >= 16) {
			uint16_t f, c, b;
			uint32_t sr;
			std::memcpy(&f, body, 2);
			std::memcpy(&c, body + 2, 2);
			std::memcpy(&sr, body + 4, 4);
			std::memcpy(&b, body + 14, 2);
			if (f == 0xfffe && size >= 26)
				std::memcpy(&f, body + 24, 2);
			format = f;
			channels = c;
			rate = sr;
			bits = b;
		} else if (std::memcmp(d.data() + at, "data", 4) == 0 && channels > 0) {
			const size_t bytes = size_t(bits / 8), frame = bytes * size_t(channels);
			const size_t n = std::min<size_t>(size, d.size() - at - 8) / frame;
			l.resize(n);
			r.resize(n);
			for (size_t i = 0; i < n; ++i)
				for (int ch = 0; ch < 2; ++ch) {
					const uint8_t *p = body + i * frame + bytes * size_t(ch < channels ? ch : 0);
					float v = 0;
					if (format == 3 && bits == 32)
						std::memcpy(&v, p, 4);
					else if (format == 1 && bits == 16)
						v = float(int16_t(p[0] | (p[1] << 8))) / 32768.0f;
					else if (format == 1 && bits == 24)
						v = float(int32_t(uint32_t(p[0] << 8 | p[1] << 16 | p[2] << 24)) >> 8) / 8388608.0f;
					else if (format == 1 && bits == 32) {
						int32_t s;
						std::memcpy(&s, p, 4);
						v = float(s) / 2147483648.0f;
					} else
						return false;
					(ch == 0 ? l : r)[i] = v;
				}
			return true;
		}
		at += 8 + size + (size & 1);
	}
	return false;
}

// false when the file can't be written (no such folder, a full disk)
inline bool write(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, double rate)
{
	std::ofstream f(path, std::ios::binary);
	if (!f)
		return false;
	const uint32_t frames = uint32_t(l.size()), data = frames * 8;
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	f.write("RIFF", 4);
	u32(36 + data);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3);
	u16(2);
	u32(uint32_t(rate));
	u32(uint32_t(rate) * 8);
	u16(8);
	u16(32);
	f.write("data", 4);
	u32(data);
	for (uint32_t i = 0; i < frames; ++i) {
		f.write(reinterpret_cast<const char *>(&l[i]), 4);
		f.write(reinterpret_cast<const char *>(&r[i]), 4);
	}
	f.close();
	return !f.fail();
}

} // namespace vortex::wav
