// Alesis HR-16:B: the driver. The HR-16's code (machines/hr16) with the HR-16:B's ROMs.
#include "machines/drivers.h"
#include "hr16/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &hr16b()
{
	static const MachineInfo info{
		"hr16b", "Alesis HR-16:B", "Digital drum machine (1989)", Kind::Instrument,
		// MAME's hr16b set: the firmware EPROM (U11, v2.00, A0-A7 reversed on the board), the two sound
		// mask ROMs (U16, U15); and the HD44780's character ROM, which the LCD is drawn from. All are
		// needed.
		{{"2-19-0256-v200.u11", 32768, "f8b3786b32d68e3627a654b8b3916befbe9bc540", "19cf0fce", false, {}, "Firmware ROM"},
		 {"2-27-0008.u16", 524288, "2f57fdd02f9b2146a551370a74cab1fa800145ab", "11ca930e", false, {}, "Sound ROM (U16)"},
		 {"2-27-0007.u15", 524288, "46b32a3ab2fbad67fb4566f607f578a2e9defd63", "319746db", false, {}, "Sound ROM (U15)"},
		 {"hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", false, {}, "LCD font ROM"}},
		{"hr16b.svg", nullptr, hr16::artworkPlaces(hr16::Model::Hr16b), Hr16Processor::kSharpPxPerMm},
		[](const RomSet &roms) {
			return std::make_unique<Hr16Processor>(hr16::Model::Hr16b, roms.find("2-19-0256-v200.u11"), roms.find("2-27-0008.u16"),
			                                       roms.find("2-27-0007.u15"), roms.find("hd44780_a00.bin"), Artwork::load(roms, hr16b().artwork));
		},
		{"OUT 2"}, true};
	return info;
}

} // namespace lemus::drivers
