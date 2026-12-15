// The QuadraVerb 2 through Lemus FX: its ROMs (the firmware and the LCD font) found in the ROM folder,
// and audio bit-identical to the machine on its own. The ROMs come from the private folder; without
// them these checks are skipped.
#include "common.h"

#include "machines/drivers.h"
#include "qv2/plugin/PluginProcessor.h"

namespace {

using namespace lemus;
using namespace lemus::test;

void testRom(const juce::MemoryBlock &rom, const juce::MemoryBlock &font)
{
	std::printf("\nQuadraVerb 2 ROMs\n");
	const auto &spec = drivers::qv2().roms[0], &fontSpec = drivers::qv2().roms[1];
	check(sha1Hex(rom.getData(), rom.getSize()) == spec.sha1 && crc32Hex(rom.getData(), rom.getSize()) == spec.crc32,
	      "the private ROM is firmware 2.01");
	check(sha1Hex(font.getData(), font.getSize()) == fontSpec.sha1, "and the LCD font is MAME's hd44780_a00");
	const RomFolder folder;
	check(LemusProcessor::missingRoms(drivers::qv2()).size() == 2, "an empty folder lacks the firmware and the LCD font, both needed");
	folder.add("QuadraVerb 2 v2.01.bin", rom);
	check(LemusProcessor::missingRoms(drivers::qv2()).size() == 1, "the firmware found under another name; the font still missing");
	folder.add("hd44780_a00.bin", font);
	check(LemusProcessor::missingRoms(drivers::qv2()).empty(), "both found");
}

// Through the host, whose ROM set is gone once the machine is built: a session load restarts the
// firmware from the machine's own copy and the RAM the session holds, and the audio is the machine's
// own, bit for bit.
void testThroughHost(const juce::MemoryBlock &rom, const juce::MemoryBlock &font)
{
	std::printf("\nQuadraVerb 2 through the host\n");
	const RomFolder folder;
	folder.add("qv2_v201e.bin", rom);
	folder.add("hd44780_a00.bin", font);
	LemusProcessor p;
	check(p.selectMachine("qv2"), "the host loads it");
	auto *q = dynamic_cast<QV2Processor *>(p.machineProcessor());
	check(q != nullptr && q->romLoaded(), "with its firmware");
	if (q == nullptr)
		return;
	q->waitForBoot();
	check(q->booted(), "it boots, reinitialized as at the factory");

	juce::MemoryBlock state;
	q->getStateInformation(state);
	q->setStateInformation(state.getData(), int(state.getSize()));
	q->waitForBoot();
	check(q->booted(), "a session load boots it again, after the host's ROM set has gone");

	QV2Processor alone(&rom, &font);
	alone.setStateInformation(state.getData(), int(state.getSize()));
	alone.waitForBoot();

	const auto input = testSignal(int(kRate));
	const auto hosted = render(p, input);
	const auto direct = render(alone, input);
	check(peak(hosted) > 0.01f, "the effects sound");
	check(differences(hosted, direct) == 0, "the same bit for bit as the machine alone");
}

// A DAW that doesn't call the plugin while it's stopped (a user's Reaper: the panel did nothing until
// Play): with the window open the firmware still runs, so the wheel and the keys work at once.
void testHostStopped(const juce::MemoryBlock &rom, const juce::MemoryBlock &font)
{
	std::printf("\nQuadraVerb 2 with the host stopped\n");
	const RomFolder folder;
	folder.add("qv2_v201e.bin", rom);
	folder.add("hd44780_a00.bin", font);
	LemusProcessor p;
	p.selectMachine("qv2");
	auto *q = dynamic_cast<QV2Processor *>(p.machineProcessor());
	if (q == nullptr)
		return check(false, "the host loads it");
	q->waitForBoot();
	p.setRateAndBufferSizeDetails(kRate, 512);
	p.prepareToPlay(kRate, 512);
	std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
	auto lcd = [&] {
		const auto d = q->display();
		juce::String s;
		for (int i = 0; i < 32; ++i)
			s << juce::String::charToString(juce::juce_wchar(d.text[i] >= 32 && d.text[i] < 127 ? d.text[i] : '.'));
		return s;
	};
	pump(1500);
	const auto before = lcd();
	q->turnWheel(1);
	bool moved = false; // the picked preset's name blinks
	for (int i = 0; i < 20 && !moved; ++i) {
		pump(100);
		moved = lcd() != before && lcd().containsNonWhitespaceChars();
	}
	check(moved, "a detent of the wheel reaches the display: [" + before + "] to [" + lcd() + "]");
	const auto leds = q->display();
	q->setKey(qv2::Board::kKeyParameter, true);
	pump(150);
	q->setKey(qv2::Board::kKeyParameter, false);
	pump(500);
	const auto after = q->display();
	check(after.u10 != leds.u10 || after.u11 != leds.u11 || after.u25 != leds.u25, "and PARAMETER is taken: its LED lights");
}

} // namespace

LEMUS_HOST_TEST(qv2)
{
	const auto rom = privateRom("qv2", "qv2_v201e.bin"), font = privateRom("qv2", "hd44780_a00.bin");
	if (rom.isEmpty() || font.isEmpty()) {
		std::printf("\nNo QuadraVerb 2 ROMs in the private folder: QuadraVerb 2 checks skipped.\n");
		return;
	}
	testRom(rom, font);
	testThroughHost(rom, font);
	testHostStopped(rom, font);
}
