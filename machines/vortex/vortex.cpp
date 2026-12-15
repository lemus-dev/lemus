// Lexicon Vortex: the driver.
#include "machines/drivers.h"
#include "vortex/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &vortex()
{
	static const MachineInfo info{
		"vortex", "Lexicon Vortex", "Audio morphing processor (1994)", Kind::Effect,
		// The 27C512 EPROM (U5), firmware v1.1. Without it there is nothing to run: the effects, the
		// presets and the panel are the firmware.
		{{"vortex_u5_v1.1.bin", 65536, "c50543fbb67fc8406072f448a7a6b601ea63aa01", "ec595f22", false, {}, "Firmware ROM", {}, {}, {}, {}, {}, false}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/vortex/,
		// each the box docs/panel.json measures for it. The panel is drawn at up to 10.4 px/mm
		// (2.6 px/mm, a window twice the size, a Retina screen).
		{"vortex.svg",
		 nullptr,
		 {{"maker", "lexicon", "Lexicon logo", 29.1f, 10.4f},
		  {"name", "vortex", "VORTEX logo, AUDIO MORPHING PROCESSOR", 37.2f, 31.0f},
		  {"rear_maker", "lexicon_rear", "Lexicon logo (rear)", 33.5f, 11.0f},
		  {"rear_name", "rear_name", "VORTEX, LEXICON, INC. (rear)", 17.1f, 6.55f},
		  {"rear_adapter", "rear_adapter", "LEXICON, by the POWER socket (rear)", 10.2f, 1.75f}},
		 10.4f,
		 "lx-fx-v"},
		[](const RomSet &roms) {
			return std::make_unique<::vortex::VortexProcessor>(roms.find("vortex_u5_v1.1.bin"), Artwork::load(roms, vortex().artwork));
		},
		// no other outputs, no side-chain; mono in, stereo out: a plug in the RIGHT input alone feeds
		// both channels
		{}, false, {}, true};
	return info;
}

} // namespace lemus::drivers
