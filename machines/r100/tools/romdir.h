// The tools' ROM loader: the images from a folder by MAME's names (the r100 set), for tools that
// run the core without the host.
#pragma once

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace r100::tools {

inline std::vector<uint8_t> loadFile(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

struct Roms {
	std::vector<uint8_t> program, sound; // program: U18 then U16
	std::vector<uint8_t> factory;        // Kawai's factory settings SysEx (R100.syx), if it's there
	bool complete() const { return program.size() == 0x10000 && sound.size() == 0x80000; }
};

// rev "c" (the default) or "b"; kit "kaa" (the stock sound ROM) or "kab", "kac" (the optional kits).
inline Roms loadRoms(const std::string &dir, const std::string &rev = "c", const std::string &kit = "kaa")
{
	Roms r;
	r.program = loadFile(dir + "/kawai_6p13" + rev + ".u18");
	const auto u16 = loadFile(dir + "/kawai_6p14" + rev + ".u16");
	if (r.program.size() == 0x8000 && u16.size() == 0x8000)
		r.program.insert(r.program.end(), u16.begin(), u16.end());
	else
		r.program.clear();
	r.factory = loadFile(dir + "/R100.syx");
	r.sound = loadFile(dir + (kit == "kab" ? "/other-kits/r50e-kab.bin" : kit == "kac" ? "/other-kits/r50-kac.bin" : "/kawai_mn234001kaa.u20"));
	return r;
}

// The folder the tools look in by default: the private ROM folder next to the repo.
inline std::string defaultRomDir()
{
	return std::string(LEMUS_R100_PRIVATE_ROMS) + "/r100";
}

} // namespace r100::tools
