// Eventide H3000-SE: the driver.
#include "machines/drivers.h"
#include "h3000/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &h3000()
{
	static const MachineInfo info{
		"h3000", "Eventide H3000-SE", "Ultra-Harmonizer (1989)", Kind::Effect,
		// OS 2.16: the operating system's EPROM (U53) and the two application EPROMs with the algorithms
		// and the factory programs (the board's U250-U253 sockets take them in any order; Board::Roms
		// maps them to U250, U251). The S-V EPROM holds presets 700 on; the unit runs without it.
		// The LCD's characters come from its controller's character ROM.
		{{"h3000se_216_rom1.bin", 65536, "dfe9f8f31f1b8292963e61a9769f5c51f64e3594", "105aba84", false, {}, "OS ROM"},
		 {"h3000se_216_rom2.bin", 131072, "bd0eba2985a16c1ca0a06b40605aef13594a1f43", "b0ddf0b2", false, {}, "Algorithm ROM 1"},
		 {"h3000se_216_rom3.bin", 131072, "db6f46e71077e006519b369b5fc0022b67d752a9", "f85af95f", false, {}, "Algorithm ROM 2"},
		 {"h3000se_216_sv.bin", 65536, "860dc49b35640208736e5c23c718e44abad5259e", "130239c9", true, "no presets from 700 on",
		  "Presets ROM", "Without presets 700 on",
		  "The 106 presets from 700 on (AIR, ANGEL HAIR and the rest), in the S-V EPROM, in one of the algorithm sockets (IC U250-U253). Eventide's copyrighted work, "
		  "not included: Lemus uses your own dump.",
		  {"Sound, panel, MIDI and every program below 700: the same"}, {"Presets 700 on: missing"}},
		 {"hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", false, {}, "LCD font ROM"}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/h3000/, each
		// the box docs/panel.json measures for it. The panel is drawn at up to 10.4 px/mm (2.6 px/mm,
		// a window twice the size, a Retina screen).
		{"h3000.svg", nullptr,
		 {{"maker", "eventide", "Eventide logo", 36.7f, 7.9f},
		  {"model", "model_h3000_se", "MODEL H3000 SE legend", 77.6f, 6.2f},
		  {"name", "ultra_harmonizer", "ULTRA-HARMONIZER logo", 126.3f, 7.9f}},
		 10.4f, "ev-fx-3000"},
		[](const RomSet &roms) {
			return std::make_unique<h3000::H3000Processor>(
			    h3000::H3000Processor::Images{roms.find("h3000se_216_rom1.bin"), roms.find("h3000se_216_rom2.bin"), roms.find("h3000se_216_rom3.bin"),
			                                  roms.find("h3000se_216_sv.bin"), roms.find("hd44780_a00.bin")},
			    Artwork::load(roms, h3000().artwork));
		},
		// no other outputs, no side-chain; stereo in and out, or mono in: the left XLR alone, the
		// right left unplugged (the inputs aren't normalled)
		{}, false, {}, true};
	return info;
}

} // namespace lemus::drivers
