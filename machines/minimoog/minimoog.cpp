// Moog Minimoog Model D: the driver. Circuit only, no ROM.
#include "machines/drivers.h"
#include "minimoog/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &minimoog()
{
	static const MachineInfo info{
		"minimoog", "Moog Minimoog Model D", "Monophonic synthesizer (1970)", Kind::Instrument, {},
		// The nameplate's brand marks (optional, from the user): a file per place, the panel.json
		// logo boxes (MinimoogProcessor::artworkSpec).
		MinimoogProcessor::artworkSpec(),
		[](const RomSet &roms) { return std::make_unique<MinimoogProcessor>(Artwork::load(roms, minimoog().artwork)); },
		{},
		false,
		// the rear's INPUT EXT. SIGNAL: the host's audio into the pre-amplifier and the MIXER's EXT
		"INPUT EXT. SIGNAL"};
	return info;
}

} // namespace lemus::drivers
