// Oberheim Matrix-1000: the driver.
#include "machines/drivers.h"
#include "matrix1000/plugin/PluginProcessor.h"

namespace lemus::drivers {

const MachineInfo &matrix1000()
{
	static const MachineInfo info{
		"matrix1000", "Oberheim Matrix-1000", "Six-voice analog synthesizer module (1988)", Kind::Instrument,
		// The OS EPROM (U804, version 1.11, Oberheim's last) and the patch ROM (U803: patches 200-999;
		// black- and white-faced units carry the same image). The firmware does everything, and the
		// patches are what the unit plays, so both are needed. Banks 0-1 optional.
		{{"m1000_1.11.u804", 32768, "85a880161586c6fcdb52089520acf7667ce48cbb", "0b56bf5c", false, {}, "OS ROM (1.11)"},
		 {"m1000_c2db.u803", 65536, "20f413653f597313766f24d4e369c6b7768b6872", "63cafe10", false, {}, "Patch ROM"},
		 // The factory patches 000-199 a new unit held in its battery RAM (banks 0 and 1), as a SysEx dump
		 // of single patches. Optional: a new unit's memory gets them through the firmware's own SysEx
		 // receive at its first start; without them banks 0-1 start blank.
		 {"m1000_banks01.syx", 55012, "c77773fdafaad1809cc4603b28cdffd1d9b5e443", "374e8545", true, "patches 000-199 blank",
		  "Factory banks 0-1", "Blank banks 0-1",
		  "The 200 factory patches (000-199) a new unit held in its battery RAM (IC U801), as a SysEx dump. Oberheim's work, not "
		  "included: Lemus uses your own dump.",
		  {"Sound, panel, MIDI and patches 200-999: the same", "Patches 000-199: those you send it"},
		  {"Factory banks: patches 000-199 start blank"}}},
		// The brand marks (optional, from the user): a file per place in artwork/matrix1000/, each the box
		// docs/panel.json measures: the Oberheim mark with its emblem and the Matrix-1000 wordmark over the
		// blue stripe. The panel is drawn at up to 10.4 px/mm (2.6 px/mm, a window twice the size, a Retina screen).
		{"matrix1000.svg", nullptr,
		 {{"maker", "oberheim", "Oberheim logo", 84.2f, 13.7f}, {"name", "matrix_1000", "Matrix-1000 logo", 78.4f, 11.8f}},
		 10.4f, "ob-poly-1000"},
		[](const RomSet &roms) {
			return std::make_unique<Matrix1000Processor>(roms.find("m1000_1.11.u804"), roms.find("m1000_c2db.u803"),
			                                             Artwork::load(roms, matrix1000().artwork), roms.find("m1000_banks01.syx"));
		}};
	return info;
}

} // namespace lemus::drivers
