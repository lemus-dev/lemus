// Sequential Circuits Pro-One: the driver.
#include "machines/drivers.h"
#include "proone/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &proone()
{
	static const MachineInfo info{
		"proone", "Sequential Circuits Pro-One", "Monophonic synthesizer with sequencer and arpeggiator (1981)", Kind::Instrument,
		// No ROM: the 8021's program (SCI 1-039) has never been read; the machine runs its own
		// (core/firmware.h, docs/firmware.md).
		{},
		// The brand marks (optional, from the user): a file per place in artwork/proone/, each the
		// box docs/panel.json measures: the Pro-One badge on the deck and the two printed on the
		// rear. (The Sequential Circuits badge is on the front rail's face, which the view from
		// above doesn't show.) Each mark is named as its place: the panel draws them by panel.json's
		// "place". The panel is drawn at up to 6.8 px/mm (1.7 px/mm, a window twice the size, a
		// Retina screen).
		{"proone.svg", nullptr,
		 {{"name", "name", "Pro-One badge", 116.5f, 26.1f},
		  {"rear_maker", "rear_maker", "Sequential Circuits Inc (rear)", 224.0f, 14.2f},
		  {"rear_name", "rear_name", "Pro-One (rear)", 212.5f, 30.0f}},
		 6.8f, "se-mono-p1"},
		[](const RomSet &roms) { return std::make_unique<ProOneProcessor>(Artwork::load(roms, proone().artwork)); },
		{},
		false,
		"AUDIO IN"};
	return info;
}

} // namespace lemus::drivers
