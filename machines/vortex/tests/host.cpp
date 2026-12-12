// The Vortex through Lemus FX: its ROM found in the ROM folder, a session load the unit as it was,
// and audio bit-identical to the machine on its own. The ROM comes from the private folder; without
// it these checks are skipped.
#include "common.h"

#include "machines/drivers.h"
#include "vortex/plugin/PluginProcessor.h"

namespace {

using namespace lemus;
using namespace lemus::test;

void testRom(const juce::MemoryBlock &rom)
{
	std::printf("\nVortex ROM\n");
	const auto &spec = drivers::vortex().roms[0];
	check(sha1Hex(rom.getData(), rom.getSize()) == spec.sha1 && crc32Hex(rom.getData(), rom.getSize()) == spec.crc32,
	      "the private ROM is firmware v1.1");
	const RomFolder folder;
	check(LemusProcessor::missingRoms(drivers::vortex()).size() == 1, "an empty folder lacks the firmware, needed");
	folder.add("Lexicon Vortex v1.1.bin", rom);
	check(LemusProcessor::missingRoms(drivers::vortex()).empty(), "the firmware found under another name");
}

// Through the host, whose ROM set is gone once the machine is built: a session load is the board as
// saved, and the audio is the machine's own, bit for bit.
void testThroughHost(const juce::MemoryBlock &rom)
{
	std::printf("\nVortex through the host\n");
	const RomFolder folder;
	folder.add("vortex_u5_v1.1.bin", rom);
	LemusProcessor p;
	check(p.selectMachine("vortex"), "the host loads it");
	auto *v = dynamic_cast<::vortex::VortexProcessor *>(p.machineProcessor());
	check(v != nullptr && v->romLoaded(), "with its firmware");
	if (v == nullptr)
		return;
	v->waitForBoot();
	check(v->booted(), "it powers on");

	juce::MemoryBlock state;
	v->getStateInformation(state);
	v->setStateInformation(state.getData(), int(state.getSize()));
	check(v->booted(), "a session load is the unit as it was, at once, after the host's ROM set has gone");

	::vortex::VortexProcessor alone(&rom);
	alone.setStateInformation(state.getData(), int(state.getSize()));

	const auto input = testSignal(int(kRate));
	const auto hosted = render(p, input);
	const auto direct = render(alone, input);
	check(peak(hosted) > 0.01f, "it sounds");
	check(differences(hosted, direct) == 0, "the same bit for bit as the machine alone");
}

} // namespace

LEMUS_HOST_TEST(vortex)
{
	const auto rom = privateRom("vortex", "vortex_u5_v1.1.bin");
	if (rom.isEmpty()) {
		std::printf("\nNo Vortex ROM in the private folder: Vortex checks skipped.\n");
		return;
	}
	testRom(rom);
	testThroughHost(rom);
}
