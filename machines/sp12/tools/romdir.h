// The tools' ROM loader: the images from a folder by the names in the private ROM folder (or the
// driver's names), for tools that run the core without the host.
#pragma once

#include "sp12/core/unit.h"

#include <fstream>
#include <iterator>
#include <string>

namespace sp12::tools {

inline std::vector<uint8_t> loadFile(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

// The first of `names` that exists in `dir`.
inline std::vector<uint8_t> loadAny(const std::string &dir, std::initializer_list<const char *> names)
{
	for (const char *n : names) {
		auto v = loadFile(dir + "/" + n);
		if (!v.empty())
			return v;
	}
	return {};
}

inline Roms loadRoms(const std::string &dir)
{
	Roms r;
	r.program = loadAny(dir, {"sp12a26.bin", "sp12_a_v26.ic114"});
	const auto b = loadAny(dir, {"sp12b26.bin", "sp12_b2_v26.ic115"});
	r.program.insert(r.program.end(), b.begin(), b.end());
	r.sound = {loadAny(dir, {"sp12ms1.bin", "sp12_ms1.ic9"}), loadAny(dir, {"sp12ms2.bin", "sp12_ms2.ic27"}),
	           loadAny(dir, {"sp12ms3.bin", "sp12_ms3.ic10"}), loadAny(dir, {"sp12ms4.bin", "sp12_ms4.ic28"}),
	           loadAny(dir, {"sp12ls12.bin", "sp12_ls12.ic58"}), loadAny(dir, {"sp12ls34.bin", "sp12_ls34.ic59"})};
	r.logProm = loadAny(dir, {"sp12logri_ic88.bin", "sp12_d2log.ic88"});
	return r;
}

inline bool complete(const Roms &r)
{
	if (r.program.size() != kProgramSize || r.logProm.size() != 32)
		return false;
	for (const auto &s : r.sound)
		if (s.size() != kSoundRomSize)
			return false;
	return true;
}

} // namespace sp12::tools
