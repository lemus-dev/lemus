// E-mu SP-12 Turbo sampling percussion: the driver.
#include "machines/drivers.h"
#include "sp12/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &sp12()
{
	static const MachineInfo info{
		"sp12", "E-mu SP-12", "Sampling drum machine (1985)", Kind::Instrument,
		// No MAME set: the names are the chips' as the service manual places them. The program is
		// OS 2.6 (the Turbo's last) in two EPROMs; the factory sounds are six 23256 ROMs, the high
		// bytes (MS) and the low nibbles (LS); the level curve is the 74S288 PROM IC88.
		// The program ROMs are optional: without them (both are needed together) the SP-12 is its
		// factory sounds played from MIDI, no sequencer ("voice mode"). The sound ROMs, the level
		// PROM and the LCD's character ROM are needed.
		{{"sp12_a_v26.ic114", 16384, "3824b5b2f557bc57147b688731341c12ca5c3726", "2613c928", true,
		  "voices only, played from MIDI, no sequencer", "Program ROM A", "Voice mode",
		  "OS 2.6, the lower 16 KB, in a 27128 EPROM (IC114). E-mu's copyrighted work, not included: Lemus uses your own dump.",
		  {"Sound: the 24 factory sounds, as OS 2.6 plays them", "MIDI: notes 36-59, velocity sets the level"},
		  {"Sequencer, songs, segments: none", "Sampling: none", "Panel keys and sliders: no response", "MIDI out, sync: none"}},
		 {"sp12_b2_v26.ic115", 8192, "6bb648b9eddf63778ea7eb7adbb218dbbea4fc13", "c63bef0e", true,
		  "voices only, played from MIDI, no sequencer", "Program ROM B", "Voice mode",
		  "OS 2.6, the upper 8 KB (the B2 chip), in a 2764 EPROM (IC115). E-mu's copyrighted work, not included: Lemus uses your own dump.",
		  {"Sound: the 24 factory sounds, as OS 2.6 plays them", "MIDI: notes 36-59, velocity sets the level"},
		  {"Sequencer, songs, segments: none", "Sampling: none", "Panel keys and sliders: no response", "MIDI out, sync: none"}},
		 {"sp12_ms1.ic9", 32768, "9e57aca435d472bb97f48494bcb3c6d8cd9f8e1c", "0e7684ad", false, {}, "Sound ROM MS1"},
		 {"sp12_ms2.ic27", 32768, "99859040a30cae197ee80ac292588daf1525b449", "028ff94a", false, {}, "Sound ROM MS2"},
		 {"sp12_ms3.ic10", 32768, "21e4465681bcd4e3ab817b18b94889828a7b0d61", "ae57940e", false, {}, "Sound ROM MS3"},
		 {"sp12_ms4.ic28", 32768, "281b1a659a3e9d339fcb7d51fbdf2ad3c72d8843", "ca8dc3bd", false, {}, "Sound ROM MS4"},
		 {"sp12_ls12.ic58", 32768, "ed75f46969ea60e6eb1d70b6fe83aaa0412dfbb3", "5adf93ef", false, {}, "Sound ROM LS12"},
		 {"sp12_ls34.ic59", 32768, "b9751364a2040cbbe6bee0ea4cf057b5e7f46c08", "2e672fe6", false, {}, "Sound ROM LS34"},
		 {"sp12_d2log.ic88", 32, "584c81b5351e37fbfc797be56ad07f5a3cc270c2", "d7ff7d93", false, {}, "Level PROM",
		  {}, "The level curve, a 32-byte 74S288 PROM (IC88, \"D2LOG\"), the same part in the SP-1200."},
		 // the LCD module's HD44780 character ROM (MAME's hd44780 device, the A00 font: OS 2.6's
		 // 0x7E and 0x7F are its arrows, "Use <- and ->"); the LCD is drawn from it
		 {"hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", false, {}, "LCD font ROM"}},
		// The panel's brand marks (optional, from the user): a file per place in artwork/sp12/,
		// each the box docs/panel.json measures for it.
		{"sp12.svg", nullptr, {{"maker", "emu", "E-mu logo", 102.4f, 13.8f}, {"model", "sp12", "SP-12 sampling percussion", 133.03f, 16.88f}}, 8.0f,
		 "em-drums-12"},
		[](const RomSet &roms) {
			SP12Processor::Images im;
			im.programA = roms.find("sp12_a_v26.ic114");
			im.programB = roms.find("sp12_b2_v26.ic115");
			const char *sound[6] = {"sp12_ms1.ic9", "sp12_ms2.ic27", "sp12_ms3.ic10", "sp12_ms4.ic28", "sp12_ls12.ic58", "sp12_ls34.ic59"};
			for (size_t i = 0; i < 6; ++i)
				im.sound[i] = roms.find(sound[i]);
			im.logProm = roms.find("sp12_d2log.ic88");
			im.lcdFont = roms.find("hd44780_a00.bin");
			return std::make_unique<SP12Processor>(im, Artwork::load(roms, sp12().artwork));
		},
		// the eight channel outputs and METR OUT (SP12Processor's buses after the main one)
		{"Out 1", "Out 2", "Out 3", "Out 4", "Out 5", "Out 6", "Out 7", "Out 8", "Metronome"}, false,
		// the SAMPLE input
		"Sample In"};
	return info;
}

} // namespace lemus::drivers
