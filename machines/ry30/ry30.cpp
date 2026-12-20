// Yamaha RY30: the driver.
#include "machines/drivers.h"
#include "ry30/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &ry30()
{
	static const MachineInfo info{
		"ry30", "Yamaha RY30", "Digital drum machine (1991)", Kind::Instrument,
		// The program EPROM (XJ850A0, v1.10) and the two wave mask ROMs (XJ293A0, XJ294B0), as dumped
		// in 2020 (MAME has no RY30 driver: the names are the dump's); and the HD44780's character ROM,
		// which the LCD is drawn from. All are needed: the drums, the sequencer and the panel are the
		// firmware.
		{{"yamaha_ry30_prog.bin", 131072, "b7e00547c73b626ba2b775168cacc80ec2b5933b", "806fa547", false, {}, "Program ROM"},
		 {"yamaha_ry30_wave_XJ293A00.bin", 1048576, "896fe53da12590f3f0bbd002f85721bc2c820f8f", "af86b7c3", false, {}, "Wave ROM (XJ293A0)"},
		 {"yamaha_ry30_wave_XJ294B00.bin", 1048576, "54610aabb4b8ad1ccc826665034e7d98671ea1ee", "6db60a90", false, {}, "Wave ROM (XJ294B0)"},
		 {"hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", false, {}, "LCD font ROM"}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/ry30/, each the
		// box docs/panel.json measures for it.
		{"ry30.svg", nullptr, ry30::artworkPlaces(), RY30Processor::kSharpPxPerMm},
		[](const RomSet &roms) {
			return std::make_unique<RY30Processor>(roms.find("yamaha_ry30_prog.bin"), roms.find("yamaha_ry30_wave_XJ293A00.bin"),
			                                       roms.find("yamaha_ry30_wave_XJ294B00.bin"), roms.find("hd44780_a00.bin"),
			                                       Artwork::load(roms, ry30().artwork));
		},
		// the rear's INDIV OUT jacks, each mono, after the stereo OUTPUT
		{"INDIV OUT 1", "INDIV OUT 2"}, false};
	return info;
}

} // namespace lemus::drivers
