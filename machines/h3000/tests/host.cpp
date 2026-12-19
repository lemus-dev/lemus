// The H3000-SE through Lemus FX: its ROMs (the OS, the algorithms, the optional presets EPROM and the
// LCD font) found in the ROM folder, and audio bit-identical to the machine on its own. The ROMs
// come from the private folder; without them these checks are skipped.
#include "common.h"

#include "machines/drivers.h"
#include "h3000/plugin/PluginProcessor.h"

namespace {

using namespace lemus;
using namespace lemus::test;

struct Images {
	juce::MemoryBlock os, app1, app2, sv, font;
	h3000::H3000Processor::Images ptrs() const { return {&os, &app1, &app2, &sv, &font}; }
};

void testRoms(const Images &im)
{
	std::printf("\nH3000-SE ROMs\n");
	const auto &specs = drivers::h3000().roms;
	const juce::MemoryBlock *blocks[] = {&im.os, &im.app1, &im.app2, &im.sv, &im.font};
	for (size_t i = 0; i < specs.size(); ++i)
		check(sha1Hex(blocks[i]->getData(), blocks[i]->getSize()) == specs[i].sha1, "the private " + specs[i].name + " is the one the driver names");
	const RomFolder folder;
	const auto none = LemusProcessor::missingRoms(drivers::h3000());
	check(none.size() == 5 && LemusProcessor::anyRequired(none), "an empty folder lacks all five, four of them needed");
	folder.add("SEROM1 2.16.bin", im.os);
	folder.add("SEROM2.bin", im.app1);
	folder.add("SEROM3.bin", im.app2);
	folder.add("hd44780_a00.bin", im.font);
	const auto left = LemusProcessor::missingRoms(drivers::h3000());
	check(left.size() == 1 && !LemusProcessor::anyRequired(left), "the four found under other names; the presets EPROM, optional, still missing");
}

// Through the host, whose ROM set is gone once the machine is built: a session load restarts the OS
// from the machine's own copy and the NVRAM the session holds, and the audio is the machine's own,
// bit for bit.
void testThroughHost(const Images &im)
{
	std::printf("\nH3000-SE through the host\n");
	const RomFolder folder;
	folder.add("h3000se_216_rom1.bin", im.os);
	folder.add("h3000se_216_rom2.bin", im.app1);
	folder.add("h3000se_216_rom3.bin", im.app2);
	folder.add("h3000se_216_sv.bin", im.sv);
	folder.add("hd44780_a00.bin", im.font);
	LemusProcessor p;
	check(p.selectMachine("h3000"), "the host loads it");
	auto *q = dynamic_cast<h3000::H3000Processor *>(p.machineProcessor());
	check(q != nullptr && q->romLoaded() && q->hasPresetsRom(), "with its ROMs, the presets EPROM too");
	if (q == nullptr)
		return;
	q->waitForBoot();
	check(q->booted(), "it boots, reinitialized as at the factory");

	juce::MemoryBlock state;
	q->getStateInformation(state);
	q->setStateInformation(state.getData(), int(state.getSize()));
	q->waitForBoot();
	check(q->booted(), "a session load boots it again, after the host's ROM set has gone");

	h3000::H3000Processor alone(im.ptrs());
	alone.setStateInformation(state.getData(), int(state.getSize()));
	alone.waitForBoot();

	const auto input = testSignal(int(kRate));
	const auto hosted = render(p, input);
	const auto direct = render(alone, input);
	check(peak(hosted) > 0.01f, "the program sounds");
	check(differences(hosted, direct) == 0, "the same bit for bit as the machine alone");
}

} // namespace

LEMUS_HOST_TEST(h3000)
{
	Images im{privateRom("h3000", "h3000se_216_rom1.bin"), privateRom("h3000", "h3000se_216_rom2.bin"), privateRom("h3000", "h3000se_216_rom3.bin"),
	          privateRom("h3000", "h3000se_216_sv.bin"), privateRom("h3000", "hd44780_a00.bin")};
	if (im.os.isEmpty() || im.app1.isEmpty() || im.app2.isEmpty() || im.sv.isEmpty() || im.font.isEmpty()) {
		std::printf("\nNo H3000-SE ROMs in the private folder: H3000-SE checks skipped.\n");
		return;
	}
	testRoms(im);
	testThroughHost(im);
}
