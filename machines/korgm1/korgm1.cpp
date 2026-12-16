// Korg M1 (OS Rev 19, the stock 2 M-word PCM): the driver.
#include "machines/drivers.h"
#include "korgm1/plugin/ArtworkPlaces.h"
#include "korgm1/plugin/PluginProcessor.h"

namespace lemus::drivers {

namespace {
RomSpec required(const char *name, size_t size, const char *sha1, const char *crc, const char *what)
{
	RomSpec r;
	r.name = name;
	r.size = size;
	r.sha1 = sha1;
	r.crc32 = crc;
	r.what = what;
	return r;
}
} // namespace

const MachineInfo &korgm1()
{
	static const MachineInfo info{
		"korgm1", "Korg M1", "Music workstation (1988)", Kind::Instrument,
		// MAME's korgm1 set (OS Rev 19, IC32 low and IC23 high bytes) and, from its korgm1p1 set,
		// the stock M1 main board's PCM (IC36-43) and the TG II / VDF table mask (IC30; IC26 and
		// IC20 hold the same 64 KB); the LCD's character ROM. All needed.
		{required("rev19-ic32-880319.bin", 0x10000, "2b96e054a08bf1091310d9367e35fbcf52003a80", "4e33fc09", "OS (low)"),
		 required("rev19-ic23-880219.bin", 0x10000, "8df016ae172904eb94bc782a054bd783878c6f75", "397bce2d", "OS (high)"),
		 required("ic36.bin", 0x80000, "964fd245e46b4adf63b9b03b0490117b6df5e272", "5a3adc4c", "PCM 1"),
		 required("ic37.bin", 0x80000, "aa339c0972662d38773cdb533ceb0feb30b62eda", "fe15f7ca", "PCM 2"),
		 required("ic38.bin", 0x80000, "d2ecd6e7a8fdf6b52fc083628b92233a13db8198", "14554a91", "PCM 3"),
		 required("ic39.bin", 0x80000, "6cbbd8421f777f3d39644474daac2b15f9636810", "ef8324c4", "PCM 4"),
		 required("ic40.bin", 0x80000, "aa5a99ac697d673cf758eae323cbaeca0bb6f243", "77ac122b", "PCM 5"),
		 required("ic41.bin", 0x80000, "6952b5b8c2a72c3a515444f1d1841dc27fadd62a", "e0dce6ad", "PCM 6"),
		 required("ic42.bin", 0x80000, "9bda08cf5bddb733f203ed2f6622f18d9635d575", "bf404899", "PCM 7"),
		 required("ic43.bin", 0x80000, "bf87f16fa6af1a3076c19c12901b02cbefac3fce", "77c39278", "PCM 8"),
		 required("ic30.bin", 0x10000, "4759e8918961f080f2607d8213a789c7a81228d0", "8b23ba0f", "TG/VDF tables"),
		 // the LCD module's HD44780 character ROM (MAME's hd44780 device, the A00 font: the OS's
		 // 0x7E is its right arrow); the LCD is drawn from it
		 required("hd44780_a00.bin", 4096, "65cf075a988cdcbb316b9afdd0529b374a1a65ec", "e459877c", "LCD font ROM"),
		 // Korg's factory preload (the All Data dump Korg publishes to reload an M1). Optional: without
		 // it a new unit has the OS's own initialised programs.
		 {"M1preld.syx", 49791, "e806bfdd9f4e6e29101414ef74a15172a32fd06c", "a0d79d18", true,
		  "the programs as the OS initialises them", "Factory programs", "Init programs",
		  "Korg's 100 factory programs (Universe to Surprise!!), 100 combinations, drum kits and songs a new "
		  "unit held in its battery-backed RAM (ICs: the main board's two uPD43256 SRAMs), as the preload dump "
		  "Korg publishes for reloading an M1. Korg's work, not included: Lemus uses your own dump.",
		  {"Sound, panel and MIDI: the same"},
		  {"Factory programs: 100 x Init Prog", "Combinations: 100 x Init Combi", "Drum kits: the OS's plain ones", "Songs: none"}, {}}},
		// The panel's brand marks (optional, from the user; plugin/ArtworkPlaces.h).
		korgm1::artworkSpec(),
		[](const RomSet &roms) {
			std::vector<const juce::MemoryBlock *> pcm;
			for (const char *n : {"ic36.bin", "ic37.bin", "ic38.bin", "ic39.bin", "ic40.bin", "ic41.bin", "ic42.bin", "ic43.bin"})
				pcm.push_back(roms.find(n));
			return std::make_unique<KorgM1Processor>(roms.find("rev19-ic32-880319.bin"), roms.find("rev19-ic23-880219.bin"), pcm,
			                                         roms.find("ic30.bin"), roms.find("hd44780_a00.bin"),
			                                         roms.find("M1preld.syx"), Artwork::load(roms, korgm1().artwork));
		},
		// the rear's outputs 3 and 4 (KorgM1Processor's buses after the main one)
		{"Out 3", "Out 4"}};
	return info;
}

} // namespace lemus::drivers
