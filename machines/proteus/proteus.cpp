// E-mu Proteus/1 XR (v2.30, the stock 4 MB wave ROMs): the driver.
#include "machines/drivers.h"
#include "proteus/plugin/ArtworkPlaces.h"
#include "proteus/plugin/PluginProcessor.h"

namespace lemus::drivers {

namespace {
RomSpec required(const char *name, size_t size, const char *sha1, const char *crc, const char *what)
{
	RomSpec r;
	r.name = name;
	r.size = size;
	r.sha1 = sha1;
	r.crc32 = crc;
	r.what = what;
	return r;
}

// E-mu's factory user presets as preset dumps (presets 000-255), as the factory sent them in: an
// extra (the unit is whole without it: a new instance's RAM is then as the firmware's Initialize
// leaves it)
RomSpec userBank()
{
	RomSpec r = required("Proteus1XRPresets.syx", 67840, "c3143b3ac2fac4d82e2bba332957cba75d22cb10", "f5be56e7", "Factory user presets (E-mu's SysEx)");
	r.optional = true;
	r.without = "the user presets start as the firmware's Initialize leaves them";
	r.extra = true;
	return r;
}
} // namespace

const MachineInfo &proteus()
{
	static const MachineInfo info = [] {
		MachineInfo m{
			"proteus", "E-mu Proteus/1 XR", "16-bit multi-timbral sound module (1989)", Kind::Instrument,
			// MAME's proteusxr set: the v2.30 program (IC37 low and IC38 high bytes) and the eight wave
			// ROMs (four 16-bit banks, each a high and a low byte chip); the LCD module's character ROM.
			// All needed.
			{required("ip485_901101.ic37", 0x10000, "bcd668ac2c5ffbf43dc1c50a3bbd85a87b537845", "3c1d85c6", "Program (low)"),
			 required("ip486_901101.ic38", 0x10000, "7e8f6474545bf24e6af318db4cd573ad05c66cbb", "036bf047", "Program (high)"),
			 required("ip402_b0msb.bin", 0x80000, "edb714212bce3a84d5b76abbff1ac4af2961a42a", "ecb30a59", "Waves 1 (high)"),
			 required("ip382_b0lsb.bin", 0x80000, "5eacb2208e254043676de685b545d8f17f284f5c", "f30101b6", "Waves 1 (low)"),
			 required("ip403_b1msb.bin", 0x80000, "7ff5eb2c83ea45f33b9fc8983f94b8cf7cca4d4c", "ab2086ec", "Waves 2 (high)"),
			 required("ip383_b1lsb.bin", 0x80000, "c3abe07987703fe4a19f27de40ca10ae3cf6b706", "8df7c2d2", "Waves 2 (low)"),
			 required("ip404_b2msb.bin", 0x80000, "a1c02c379d97faac2680507244b863fc3730d069", "fd8fd68a", "Waves 3 (high)"),
			 required("ip384_b2lsb.bin", 0x80000, "c246851b97e13fdd057fcfe0fbe6af7016a22e07", "b1bea229", "Waves 3 (low)"),
			 required("ip405_b3msb.bin", 0x80000, "66361832d6f9a160f49068e0730a80ae65b85fe3", "80d1a873", "Waves 4 (high)"),
			 required("ip385_b3lsb.bin", 0x80000, "4d662ac18bc2bd8f5fdeb45124b48a62e0ac5489", "375ca330", "Waves 4 (low)"),
			 // the LCD module's HD44780 character ROM (the A00 font); the LCD is drawn from it
			 required("hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", "LCD font ROM"),
			 userBank()},
			// The panel's brand marks (optional, from the user; plugin/ArtworkPlaces.h).
			proteus::artworkSpec(),
			[](const RomSet &roms) {
				const juce::MemoryBlock *waves[8];
				const char *names[8] = {"ip402_b0msb.bin", "ip382_b0lsb.bin", "ip403_b1msb.bin", "ip383_b1lsb.bin",
				                        "ip404_b2msb.bin", "ip384_b2lsb.bin", "ip405_b3msb.bin", "ip385_b3lsb.bin"};
				for (int i = 0; i < 8; i++)
					waves[i] = roms.find(names[i]);
				return std::make_unique<ProteusProcessor>(roms.find("ip485_901101.ic37"), roms.find("ip486_901101.ic38"), waves,
				                                          roms.find("hd44780_a00.bin"), Artwork::load(roms, proteus().artwork),
				                                          roms.find("Proteus1XRPresets.syx"));
			},
			// the rear's SUB 1 and SUB 2 (ProteusProcessor's buses after the main one)
			{"Sub 1", "Sub 2"}};
		m.credits = "Huge thanks to EPREP for their Proteus research.";
		return m;
	}();
	return info;
}

} // namespace lemus::drivers
