// Alesis 3630 compressor/limiter with gate (main PCB rev C, Service Manual 1.00 with ECOs 6.11-6.13):
// the driver. Circuit only, no ROM.
#include "machines/drivers.h"
#include "a3630/plugin/HardwareView.h"
#include "a3630/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &a3630()
{
	static const MachineInfo info{
		"a3630", "Alesis 3630", "Compressor/limiter with gate (1991)", Kind::Effect, {},
		// The brand marks (optional, from the user): a file per place in artwork/a3630/, the maker's
		// mark in the front's logo box (docs/panel.json "logo") and on the rear, the name in "name".
		{"a3630.svg", nullptr, {{"maker", "maker", "ALESIS logo", a3630::HardwareView::kLogoWidth, a3630::HardwareView::kLogoHeight},
		  {"name", "name", "3630 COMPRESSOR", 41.9f, 2.45f}}, 4 * a3630::HardwareView::kPxPerMm},
		[](const RomSet &roms) { return std::make_unique<A3630Processor>(Artwork::load(roms, a3630().artwork)); },
		{},
		false,
		// the rear's SIDE CHAIN jacks: what the host routes there comes back where a plug is in
		"SIDE CHAIN"};
	return info;
}

} // namespace lemus::drivers
