// Roland TR-707 Rhythm Composer: the driver.
#include "machines/drivers.h"
#include "tr707/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &tr707()
{
	static const MachineInfo info{
		"tr707", "Roland TR-707", "Rhythm Composer drum machine (1985)", Kind::Instrument,
		// The images in MAME's tr707 set. The program ROM is optional: without it the 707 is its voicing
		// board, played from MIDI, with no sequencer ("voice mode"). The voices and the cymbals are
		// needed.
		{{"os_rom_firmware.ic13", 16384, "f5d57a79abf49131bd9832ae4e2dbced914ea523", "3517ea00", true,
		  "voices only, played from MIDI, no sequencer", "Program ROM", "Voice mode",
		  "The HD6303's program, in a 16 KB EPROM (IC13). Roland's copyrighted work, not included: Lemus uses your own dump.",
		  {"Sound: the same as with the ROM", "MIDI: notes on any channel; velocity sets the accent", "Controls: every slider and VOLUME, with automation"},
		  {"Sequencer: none (patterns, tracks, the LCD)", "Panel keys: no response", "Sync: none (host transport, MIDI clock)", "MIDI out: none"}},
		 {"hn61256p_c71_15179694.ic34", 32768, "fd2bfe67d4d03d2b2134aa7feebe9167c44b1f8d", "a196489b", false, {}, "Voice ROM (IC34)"},
		 {"hn61256p_c72_15179695.ic35", 32768, "5cc866f345906d817147ae2a61bc36d7be926511", "b05302e5", false, {}, "Voice ROM (IC35)"},
		 {"hn61256p_c73_15179696.ic19", 32768, "965e23ad71e1f95d56307fa67272725dff46ba67", "b0bea07f", false, {}, "Crash ROM (IC19)"},
		 {"hn61256p_c74_15179697.ic22", 32768, "6c7c0f002ed66e4ccf182a4538d9bb239623ac43", "9411943a", false, {}, "Ride ROM (IC22)"}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/tr707/, each
		// the box docs/panel.json measures for it (the rear logo on the rear panel).
		{"tr707.svg", nullptr, tr707::artworkPlaces(), TR707Processor::kSharpPxPerMm},
		[](const RomSet &roms) {
			TR707Processor::Images im;
			im.program = roms.find("os_rom_firmware.ic13");
			im.voices1 = roms.find("hn61256p_c71_15179694.ic34");
			im.voices2 = roms.find("hn61256p_c72_15179695.ic35");
			im.crash = roms.find("hn61256p_c73_15179696.ic19");
			im.ride = roms.find("hn61256p_c74_15179697.ic22");
			return std::make_unique<TR707Processor>(im, Artwork::load(roms, tr707().artwork));
		},
		// the ten individual outs on the rear (TR707Processor's buses after the main one)
		{"BD", "SD", "LT", "MT", "HT", "RIM/COW", "HCP/TAMB", "HH", "CRASH", "RIDE"}};
	return info;
}

} // namespace lemus::drivers
