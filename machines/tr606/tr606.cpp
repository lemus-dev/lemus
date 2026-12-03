// Roland TR-606 Drumatix: the driver.
#include "machines/drivers.h"
#include "tr606/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &tr606()
{
	static const MachineInfo info{
		"tr606", "Roland TR-606", "Drumatix drum machine (1981)", Kind::Instrument,
		// The uPD650C-128 CPU's mask ROM, as in MAME's tr606 set. Optional: without it the 606 is its
		// voice board, played from MIDI, with no sequencer ("voice mode").
		{{"d650c-128.ic4", 2048, "ae605ce2b95adc2e0bacde3cd7ed0f39ac88b981", "eee88f80", true,
		  "voices only, played from MIDI, no sequencer", "CPU ROM", "Voice mode",
		  "The sequencer program, in the uPD650C-128 CPU's 2 KB mask ROM (IC4). Roland's copyrighted work, not included: Lemus uses your own dump.",
		  {"Sound: the same as with the ROM", "MIDI: notes; velocity 100 or more accents", "Controls: every knob, with automation"},
		  {"Sequencer: none (pattern and track write and play, tap)", "Panel keys: no response", "Sync: none"}}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/tr606/, each
		// the panel's logo box (docs/panel.json; the tests check they match). The panel is drawn at up
		// to 16 px/mm (4 px/mm, a window twice the size, a Retina screen).
		{"tr606.svg", nullptr,
		 {{"maker", "roland", "Roland logo", 51.34f, 7.77f},
		  {"name", "drumatix", "Drumatix", 56.38f, 7.73f},
		  {"model", "tr606", "TR-606", 28.78f, 6.48f},
		  {"tagline", "computer_controlled", "Computer Controlled", 57.02f, 6.70f}},
		 16.0f, "ro-drums-606"},
		[](const RomSet &roms) {
			return std::make_unique<TR606Processor>(roms.find("d650c-128.ic4"), Artwork::load(roms, tr606().artwork));
		}};
	return info;
}

} // namespace lemus::drivers
