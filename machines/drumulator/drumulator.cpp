// E-mu Drumulator: the driver.
#include "machines/drivers.h"
#include "drumulator/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &drumulator()
{
	static const MachineInfo info{
		"drumulator", "E-mu Drumulator", "Digital drum machine (1983)", Kind::Instrument,
		// The OS EPROM (12K, a 2764) and the four sound mask ROMs (1E 3E 4E 5E, 16 KB each). No MAME
		// set: the names are the board's. The OS is optional: without it the unit is its sound
		// generator alone, played from MIDI ("voice mode").
		{{"drumulator_os_v3.00.12k", 8192, "ba412a5eaafbf7a5eacd44954368edda7f8e9aaf", "8b0ef497", true,
		  "sounds only, played from MIDI, no sequencer", "OS ROM", "Voice mode",
		  "The operating system (OS 3.00 of 840917, E-mu's last, with the MIDI IN mode), in the 8 KB 2764 EPROM (IC 12K). E-mu's copyrighted work, not included: Lemus uses your own dump.",
		  {"Sound: the same as with the ROM", "MIDI: notes as OS 3.00's MIDI mode maps them; velocity sets the level"},
		  {"Sequencer: none (segments, songs, the metronome, tape)", "Panel keys: no response", "Sync: none"},
		  {{"drumulator_os_830405.12k", 8192, "6616a9865ea82ef9a654bc39c66fd9f2357760d6", "469aecfb", "830405, the first (no MIDI mode)"}}},
		 {"32401.1e", 16384, "2ec46910571f5474dd7c66b2b0af60c39a90463e", "ddbbccb7", false, {}, "Sound ROM A (ride cymbal)"},
		 {"32412.3e", 16384, "e109ee600072a41906cb9996df742cd88932272a", "ebb5d6fd", false, {}, "Sound ROM B (mid and low toms)"},
		 {"32403.4e", 16384, "aae8551910b37f814552ad5f95dbb6f3838a2b78", "0cb56bbd", false, {}, "Sound ROM C (hi-hats, snare, clave)"},
		 {"32404.5e", 16384, "59c957edb41c6777789e6f27ffefc586af222251", "30f70081", false, {}, "Sound ROM D (hi tom, bass, rim, claps, cowbell)"}},
		// The panel's brand marks (optional, from the user): a file per place, each the box
		// docs/panel.json measures. The panel is drawn at up to 10.4 px/mm (2.6 px/mm, a window twice
		// the size, a Retina screen).
		{"drumulator.svg", nullptr,
		 {{"name", "drumulator", "Drumulator", 83.0f, 12.5f},
		  {"maker", "emu", "E-mu Systems, Inc.", 93.2f, 12.1f}},
		 10.4f},
		[](const RomSet &roms) {
			// The factory's segments: a recording of E-mu's tape, as owners pass it around (optional,
			// and not a ROM the unit needs: without it a new instance's memory is cleared, as now).
			static const std::vector<RomSpec> tape{
				{"Drumulator Save3.wav", 4011640, "6689301cae44974932961a9e36c3f931ffc5ac39", "e1ec9b9e", true}};
			const auto found = romfolder::load(romfolder::location("drumulator"), tape);
			return std::make_unique<DrumulatorProcessor>(
				roms.find("drumulator_os_v3.00.12k"),
				std::array<const juce::MemoryBlock *, 4>{roms.find("32401.1e"), roms.find("32412.3e"), roms.find("32403.4e"), roms.find("32404.5e")},
				Artwork::load(roms, drumulator().artwork), found.find("Drumulator Save3.wav"));
		},
		// the rear's jacks after MIX OUT, in DrumulatorProcessor's order
		{"LO TOM", "H/M TOMS", "CLAVE/COWB", "CLAP", "RIDE", "HATS", "SNARE/RIM", "BASS", "MET/TRIG"}};
	return info;
}

} // namespace lemus::drivers
