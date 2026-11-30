// Alesis HR-16: the driver.
#include "machines/drivers.h"
#include "hr16/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &hr16()
{
	static const MachineInfo info{
		"hr16", "Alesis HR-16", "Digital drum machine (1987)", Kind::Instrument,
		// MAME's hr16 set: the firmware EPROM (U11, a 27C256, its A0-A7 wired in reverse on the board:
		// the machine descrambles it), v2.00 or an earlier one, and the two sound mask ROMs (U16, U15);
		// and the HD44780's character ROM, which the LCD is drawn from. All are needed: the drums, the
		// sequencer and the panel are the firmware.
		{{"hr16-v2.0.bin", 32768, "4c94be7e94e5a1d86443571cd4d375158a6e7b65", "a3fcba12", false, {}, "Firmware ROM", {}, {}, {}, {},
		  {{"2-19-0256-v109.u11", 32768, "229b4230c7b5380efbfd42fa95645723d3fd6d55", "a9bdbf20", "v1.09"},
		   {"2-19-0256-v107.u11", 32768, "f1f135335578c938be63b37ed207e82b7a0e13be", "2582b6a2", "v1.07"},
		   {"hr16-v1.06.bin", 32768, "f21cd87af15ad5a0bfec992e38131c4f4e4c5102", "f0cdb899", "v1.06"}}},
		 {"2-27-0004.u16", 524288, "092e1cf649fbef171cfaf91e20707d89998b7a1e", "8e103536", false, {}, "Sound ROM (U16)"},
		 {"2-27-0003.u15", 524288, "89728cb38ae172b5e347a03018617c94a087dce0", "82e9b78c", false, {}, "Sound ROM (U15)"},
		 {"hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", false, {}, "LCD font ROM"}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/hr16/, each the
		// box docs/panel.json measures for it.
		{"hr16.svg", nullptr, hr16::artworkPlaces(hr16::Model::Hr16), Hr16Processor::kSharpPxPerMm},
		[](const RomSet &roms) {
			return std::make_unique<Hr16Processor>(hr16::Model::Hr16, roms.find("hr16-v2.0.bin"), roms.find("2-27-0004.u16"), roms.find("2-27-0003.u15"),
			                                       roms.find("hd44780_a00.bin"), Artwork::load(roms, hr16().artwork));
		},
		// OUT 2, a stereo pair, after OUT 1
		{"OUT 2"}, true};
	return info;
}

} // namespace lemus::drivers
