// Kawai R-100: the driver.
#include "machines/drivers.h"
#include "r100/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &r100()
{
	static const MachineInfo info{
		"r100", "Kawai R-100", "Digital drum machine (1987)", Kind::Instrument,
		// MAME's r100 set: the two program EPROMs (U18, U16), revision C or B, and the sound mask ROM
		// (U24, the stock kit; MAME's name has the schematic's U20); and the HD44780's character ROM, which the LCD is drawn from. All are
		// needed: the drums, the sequencer and the panel are the firmware. Then Kawai's two other kits
		// for that socket, extras: SERVICE fits them (no MAME set has them). And Kawai's factory settings
		// SysEx, an extra: a new instance's memory then holds the factory demo (without it, the memory
		// starts as ALL MEMORY ERASE leaves it).
		{{"kawai_6p13c.u18", 32768, "d47d6c866d19390d781287ae7a69962c4503ce8e", "3d7ed644", false, {}, "Program ROM (U18)", {}, {}, {}, {},
		  {{"kawai_6p13b.u18", 32768, "25d5bcaf4b5146d13c9d75313d3110776dd4e237", "53d288a0", "revision B"}}},
		 {"kawai_6p14c.u16", 32768, "24331ed8d5842d65ad1b2a472fb708e8c5a140c7", "61757eca", false, {}, "Program ROM (U16)", {}, {}, {}, {},
		  {{"kawai_6p14b.u16", 32768, "30fb93afcc2e8738bcc6f991081f269953e49b15", "777889bb", "revision B"}}},
		 {"kawai_mn234001kaa.u20", 524288, "5894b4cb03e17a5aa8c2b0c9b1b3d9285009a1c3", "aaf1805e", false, {}, "Sound ROM (U24)"},
		 {"hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", false, {}, "LCD font ROM"},
		 {"r50e-kab.bin", 524288, "15a5d3923180ce98f8b6c8ff18b47429e2dd774a", "61b94714", true, "SERVICE has no electronic kit", "Sound ROM, electronic kit",
		  {}, {}, {}, {}, {}, true},
		 {"r50-kac.bin", 524288, "36f556ee27744ac3f193adac203f38e6979ac817", "8d0934f8", true, "SERVICE has no jazz/fusion kit", "Sound ROM, jazz/fusion kit",
		  {}, {}, {}, {}, {}, true},
		 {"R100.syx", 18811, "8ea0435d318fc4edeae743b24f4b4b3e66805fdb", "2149f41e", true, "the memory starts erased, as ALL MEMORY ERASE leaves it",
		  "Factory memory (Kawai's SysEx)", {}, {}, {}, {}, {}, true}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/r100/, each the
		// box docs/panel.json measures for it.
		{"r100.svg", nullptr, r100::artworkPlaces(), R100Processor::kSharpPxPerMm},
		[](const RomSet &roms) {
			return std::make_unique<R100Processor>(roms.find("kawai_6p13c.u18"), roms.find("kawai_6p14c.u16"), roms.find("kawai_mn234001kaa.u20"),
			                                       roms.find("hd44780_a00.bin"), Artwork::load(roms, r100().artwork), roms.find("r50e-kab.bin"),
			                                       roms.find("r50-kac.bin"), roms.find("R100.syx"));
		},
		// the rear's OUTPUTS 1-8 and METRONOME, mono, after the stereo pair
		{"OUTPUT 1", "OUTPUT 2", "OUTPUT 3", "OUTPUT 4", "OUTPUT 5", "OUTPUT 6", "OUTPUT 7", "OUTPUT 8", "METRONOME"}};
	return info;
}

} // namespace lemus::drivers
