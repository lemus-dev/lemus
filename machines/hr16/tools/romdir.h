// The tools' ROM loader: the images from a folder by MAME's names (the hr16 and hr16b sets), for
// tools that run the core without the host.
#pragma once

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace hr16::tools {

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

struct Roms {
	std::vector<uint8_t> program, sound; // sound: U16 then U15
	bool complete() const { return program.size() == 0x8000 && sound.size() == 0x100000; }
};

// model "hr16" or "hr16b"; firmware for the HR-16: "200" (the default), "109", "107", "106".
inline Roms loadRoms(const std::string &dir, const std::string &model, const std::string &firmware = "200")
{
	Roms r;
	if (model == "hr16b") {
		r.program = loadAny(dir, {"2-19-0256-v200.u11", "hr16b/2-19-0256-v200.u11"});
		r.sound = loadAny(dir, {"2-27-0008.u16", "hr16b/2-27-0008.u16"});
		const auto u15 = loadAny(dir, {"2-27-0007.u15", "hr16b/2-27-0007.u15"});
		r.sound.insert(r.sound.end(), u15.begin(), u15.end());
	} else {
		if (firmware == "109")
			r.program = loadAny(dir, {"2-19-0256-v109.u11"});
		else if (firmware == "107")
			r.program = loadAny(dir, {"2-19-0256-v107.u11"});
		else if (firmware == "106")
			r.program = loadAny(dir, {"hr16-v1.06.bin"});
		else
			r.program = loadAny(dir, {"hr16-v2.0.bin"});
		r.sound = loadAny(dir, {"2-27-0004.u16"});
		const auto u15 = loadAny(dir, {"2-27-0003.u15"});
		r.sound.insert(r.sound.end(), u15.begin(), u15.end());
	}
	return r;
}

// The folder the tools look in by default: the private ROM folder next to the repo, a folder per model.
inline std::string defaultRomDir(const std::string &model)
{
	return std::string(LEMUS_HR16_PRIVATE_ROMS) + "/" + (model == "hr16b" ? "hr16b" : "hr16");
}

} // namespace hr16::tools
