// The TR-707 through Lemus: its five images found in the ROM folder by their contents (the program
// optional: voice mode without it), the artwork places as docs/panel.json measures them, the audio
// bit-identical to the machine on its own, a session's whole unit (its RAM) kept, the individual
// outs. The ROMs come from the private folder; without them these checks are skipped.
#include "common.h"

#include "machines/drivers.h"
#include "tr707/plugin/PluginProcessor.h"

namespace {

using namespace lemus;
using namespace lemus::test;

// The driver's images, in its order: the program, the voices, the crash, the ride.
const char *const kNames[5] = {"os_rom_firmware.ic13", "hn61256p_c71_15179694.ic34", "hn61256p_c72_15179695.ic35", "hn61256p_c73_15179696.ic19",
                               "hn61256p_c74_15179697.ic22"};

std::vector<juce::MemoryBlock> privateImages()
{
	std::vector<juce::MemoryBlock> v;
	for (const char *n : kNames)
		v.push_back(privateRom("tr707", n));
	return v;
}

TR707Processor::Images imagesOf(const std::vector<juce::MemoryBlock> &v)
{
	TR707Processor::Images im;
	im.program = &v[0];
	im.voices1 = &v[1];
	im.voices2 = &v[2];
	im.crash = &v[3];
	im.ride = &v[4];
	return im;
}

void testRoms(const std::vector<juce::MemoryBlock> &images)
{
	std::printf("\nTR-707 ROMs\n");
	const auto &specs = drivers::tr707().roms;
	bool same = specs.size() == images.size();
	for (size_t i = 0; same && i < specs.size(); ++i)
		same = specs[i].name == kNames[i] && specs[i].size == images[i].getSize() && sha1Hex(images[i].getData(), images[i].getSize()) == specs[i].sha1 &&
		       crc32Hex(images[i].getData(), images[i].getSize()) == specs[i].crc32;
	check(same, "the private images are the driver's five, by name, size, SHA1 and CRC");
	check(specs[0].optional && !specs[1].optional && !specs[2].optional && !specs[3].optional && !specs[4].optional,
	      "the program ROM is optional (voice mode), the voices and cymbals are not");
	const RomFolder folder;
	check(LemusProcessor::missingRoms(drivers::tr707()).size() == 5, "an empty folder lacks all five");
	for (size_t i = 1; i < images.size(); ++i)
		folder.add("dump" + juce::String(int(i)) + ".bin", images[i]);
	const auto missing = LemusProcessor::missingRoms(drivers::tr707());
	check(missing.size() == 1, "the voices and cymbals found under other names; the program still missing");
	LemusProcessor p;
	check(p.selectMachine("tr707"), "the host loads it without the program");
	auto *m = dynamic_cast<TR707Processor *>(p.machineProcessor());
	check(m != nullptr && m->romLoaded() && m->voiceMode(), "in voice mode");
	if (m != nullptr) {
		const juce::AudioBuffer<float> silence(2, int(kRate));
		const auto out = render(p, silence, {{480, juce::MidiMessage::noteOn(10, 38, uint8_t(127))}});
		check(peak(out) > 0.002f, "MIDI plays the snare straight to the voicing board");
	}
	folder.add("program.bin", images[0]);
	check(LemusProcessor::missingRoms(drivers::tr707()).empty(), "all found");
}

// The driver's artwork places are panel.json's logos, front and rear.
void testArtwork()
{
	std::printf("\nTR-707 artwork places\n");
	const auto &places = drivers::tr707().artwork.places;
	juce::StringArray ids;
	bool sized = true;
	for (const auto &p : places) {
		ids.add(p.id);
		sized = sized && p.width > 10 && p.height > 3 && p.mark.isNotEmpty() && p.label.isNotEmpty();
	}
	check(ids.joinIntoString(",") == "maker,name,model,rear_maker", "maker, name, model and rear_maker: " + ids.joinIntoString(","));
	check(sized, "each with its measured box and its label");
}

MidiEvents hits()
{
	MidiEvents e;
	const int notes[5] = {36, 38, 42, 46, 49};
	for (int k = 0; k < 10; ++k)
		e.push_back({int(kRate * (0.1 + 0.25 * k)), juce::MidiMessage::noteOn(10, notes[k % 5], uint8_t(110))});
	return e;
}

// Through the host: the machine's own audio, bit for bit; the individual outs as the driver names them.
void testThroughHost(const std::vector<juce::MemoryBlock> &images)
{
	std::printf("\nTR-707 through the host\n");
	const RomFolder folder;
	for (size_t i = 0; i < images.size(); ++i)
		folder.add(kNames[i], images[i]);
	LemusProcessor p;
	check(p.selectMachine("tr707"), "the host loads it");
	auto *m = dynamic_cast<TR707Processor *>(p.machineProcessor());
	check(m != nullptr && m->romLoaded() && !m->voiceMode(), "with its ROMs and its program");
	if (m == nullptr)
		return;
	juce::MemoryBlock state;
	m->getStateInformation(state);
	TR707Processor alone(imagesOf(images));
	alone.setStateInformation(state.getData(), int(state.getSize()));
	const juce::AudioBuffer<float> silence(2, int(kRate * 3));
	const auto hosted = render(p, silence, hits());
	const auto direct = render(alone, silence, hits());
	check(peak(hosted) > 0.005f, "MIDI notes play the voices through the firmware");
	check(differences(hosted, direct) == 0, "the same bit for bit as the machine alone");
	const auto &outs = drivers::tr707().outputs;
	check(outs.size() == tr707::kChannelCount && outs.front() == "BD" && outs.back() == "RIDE", "ten individual outs, BD .. RIDE, as the rear prints them");
}

// The session keeps the whole unit: the firmware's RAM (patterns, tracks) and the cartridge's.
void testSessionRam(const std::vector<juce::MemoryBlock> &images)
{
	std::printf("\nTR-707 sessions\n");
	TR707Processor a(imagesOf(images));
	a.prepareToPlay(kRate, kBlock);
	auto &ram = a.machineForTests().board().ram();
	const uint8_t marker[4] = {0x5a, 0xa5, 0x12, 0x34};
	std::memcpy(ram.data() + 0xf00, marker, 4);
	// the session takes the unit as the audio thread last left it: a block after the change
	juce::AudioBuffer<float> buf(a.getTotalNumOutputChannels(), kBlock);
	juce::MidiBuffer midi;
	buf.clear();
	a.processBlock(buf, midi);
	const auto before = ram;
	juce::MemoryBlock state;
	a.getStateInformation(state);
	TR707Processor b(imagesOf(images));
	b.setStateInformation(state.getData(), int(state.getSize()));
	check(b.machineForTests().board().ram() == before, "the unit's RAM comes back with the session, all of it");
	check(std::memcmp(before.data() + 0xf00, marker, 4) == 0, "(a value written into it among the rest)");
	check(b.powered(), "switched on, as it was saved");
}

} // namespace

LEMUS_HOST_TEST(tr707)
{
	const auto images = privateImages();
	for (const auto &im : images)
		if (im.isEmpty()) {
			std::printf("\nNo TR-707 ROMs in the private folder: TR-707 checks skipped.\n");
			return;
		}
	testRoms(images);
	testArtwork();
	testThroughHost(images);
	testSessionRam(images);
}
