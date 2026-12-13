// BBE 362 Sonic Maximizer (schematic Rev A, 1993): the driver. Circuit only, no ROM.
#include "machines/drivers.h"
#include "bbe362/plugin/HardwareView.h"
#include "bbe362/plugin/PanelData.h"
#include "bbe362/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &bbe362()
{
	using namespace bbe362panel;
	static const MachineInfo info{
		"bbe362", "BBE 362", "Sonic Maximizer (1993)", Kind::Effect, {},
		// The brand marks (optional, from the user): a file per place in artwork/bbe362/, each the
		// panel's box for it (plugin/PanelData.h): the model legend on the left cap, BBE PROCESS over
		// the controls, the logo on the right cap.
		{"bbe362.svg",
		 nullptr,
		 {{"model", "model", "Model legend (left cap)", kPlaceModel.w(), kPlaceModel.h()},
		  {"process", "process", "Process legend over the controls", kPlaceProcess.w(), kPlaceProcess.h()},
		  {"maker", "maker", "Logo (right cap)", kPlaceMaker.w(), kPlaceMaker.h()}},
		 4 * bbe362::HardwareView::kPxPerMm},
		[](const RomSet &roms) { return std::make_unique<Bbe362Processor>(Artwork::load(roms, bbe362().artwork)); }};
	return info;
}

} // namespace lemus::drivers
