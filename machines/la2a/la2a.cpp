// Teletronix LA-2A leveling amplifier (drawing S-1014-1J, 1966): the driver. Circuit only, no ROM.
#include "machines/drivers.h"
#include "la2a/plugin/HardwareView.h"
#include "la2a/plugin/PanelData.h"
#include "la2a/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &la2a()
{
	using namespace la2apanel;
	static const MachineInfo info{
		"la2a", "Teletronix LA-2A", "Leveling amplifier (1966)", Kind::Effect, {},
		// The brand marks (optional, from the user): a file per place in artwork/la2a/, each the
		// panel's box for it (plugin/PanelData.h): the TELETRONIX ENGINEERING CO. logo with its
		// stripes, the model legend, the logo on the meter's face, the maker's plate and the model
		// stamped on the type plate on the rear, and UTC's mark embossed on the rear's two
		// transformer cans.
		{"la2a.svg",
		 nullptr,
		 {{"maker", "maker", "TELETRONIX logo and stripes", kPlaceMaker.w(), kPlaceMaker.h()},
		  {"model", "model", "Model legend", kPlaceModel.w(), kPlaceModel.h()},
		  {"meter", "meterlogo", "Logo on the meter", kPlaceMeterLogo.w(), kPlaceMeterLogo.h()},
		  {"rear_maker", "rear_maker", "Maker's plate on the rear", kPlaceRearMaker.w(), kPlaceRearMaker.h()},
		  {"rear_model", "rear_model", "Model on the rear's type plate", kPlaceRearModel.w(), kPlaceRearModel.h()},
		  {"utc", "utc", "UTC's mark on the rear's transformer cans", kPlaceUtcLower.w(), kPlaceUtcLower.h()}},
		 4 * la2a::HardwareView::kPxPerMm},
		[](const RomSet &roms) { return std::make_unique<La2aProcessor>(Artwork::load(roms, la2a().artwork)); }};
	return info;
}

} // namespace lemus::drivers
