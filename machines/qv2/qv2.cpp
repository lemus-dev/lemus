// Alesis QuadraVerb 2: the driver.
#include "machines/drivers.h"
#include "qv2/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &qv2()
{
	static const MachineInfo info{
		"qv2", "Alesis QuadraVerb 2", "Multi-effects processor (1994)", Kind::Effect,
		// The 27C010 EPROM (U2), firmware 2.01, the last. Without it there is nothing to run: the
		// effects, the programs and the panel are the firmware. The LCD's characters come from its
		// controller's character ROM.
		{{"qv2_v201e.bin", 131072, "daaca3559326aef5af1a0982e35d7c918ec23de2", "da6cfd54", false, {}, "Firmware ROM"},
		 {"hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", false, {}, "LCD font ROM"}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/qv2/, each the
		// box docs/panel.json measures for it. The panel is drawn at up to 10.4 px/mm (2.6 px/mm, a
		// window twice the size, a Retina screen).
		{"qv2.svg", nullptr,
		 {{"maker", "alesis", "Alesis logo", 23.0f, 4.0f}, {"name", "quadraverb_2", "QuadraVerb 2 logo", 51.3f, 8.5f},
		  {"adat", "adat_optical", "adat OPTICAL logo", 7.6f, 4.1f}},
		 10.4f, "al-fx-quad2"},
		[](const RomSet &roms) { return std::make_unique<QV2Processor>(roms.find("qv2_v201e.bin"), roms.find("hd44780_a00.bin"), Artwork::load(roms, qv2().artwork)); },
		// no other outputs, no side-chain; mono in, stereo out: a plug in RIGHT/MONO IN feeds both
		// inputs (service manual §3.10)
		{}, false, {}, true};
	return info;
}

} // namespace lemus::drivers
