// The SP-12 through Lemus: its ten images found in the ROM folder by their contents, the audio
// bit-identical to the machine on its own, a session's RAM (sequences, settings, samples) kept,
// the channel outputs, the artwork places. The ROMs come from the private folder; without them these checks are
// skipped.
#include "common.h"

#include "machines/drivers.h"
#include "sp12/plugin/PluginProcessor.h"

namespace {

using namespace lemus;
using namespace lemus::test;

// The private folder's names for the driver's images, in the driver's order.
const char *const kPrivate[10] = {"sp12a26.bin", "sp12b26.bin", "sp12ms1.bin", "sp12ms2.bin", "sp12ms3.bin",
                                  "sp12ms4.bin", "sp12ls12.bin", "sp12ls34.bin", "sp12logri_ic88.bin", "hd44780_a00.bin"};

std::vector<juce::MemoryBlock> privateImages()
{
	std::vector<juce::MemoryBlock> v;
	for (const char *n : kPrivate)
		v.push_back(privateRom("sp12", n));
	return v;
}

void testRoms(const std::vector<juce::MemoryBlock> &images)
{
	std::printf("\nSP-12 ROMs\n");
	const auto &specs = drivers::sp12().roms;
	bool same = specs.size() == images.size();
	for (size_t i = 0; same && i < specs.size(); ++i)
		same = sha1Hex(images[i].getData(), images[i].getSize()) == specs[i].sha1 && crc32Hex(images[i].getData(), images[i].getSize()) == specs[i].crc32;
	check(same, "the private images are the driver's ten, by SHA1 and CRC");
	const RomFolder folder;
	check(LemusProcessor::missingRoms(drivers::sp12()).size() == 10, "an empty folder lacks all ten");
	for (size_t i = 0; i + 1 < images.size(); ++i)
		folder.add(juce::String("dump") + juce::String(int(i)) + ".bin", images[i]);
	check(LemusProcessor::missingRoms(drivers::sp12()).size() == 1, "nine found under other names; the LCD font ROM still missing");
	folder.add("font.bin", images.back());
	check(LemusProcessor::missingRoms(drivers::sp12()).empty(), "all found");
}

SP12Processor::Images imagesOf(const std::vector<juce::MemoryBlock> &v)
{
	SP12Processor::Images im;
	im.programA = &v[0];
	im.programB = &v[1];
	for (size_t i = 0; i < 6; ++i)
		im.sound[i] = &v[2 + i];
	im.logProm = &v[8];
	im.lcdFont = &v[9];
	return im;
}

MidiEvents hits()
{
	MidiEvents e;
	const int notes[4] = {0x24, 0x25, 0x26, 0x30};
	for (int k = 0; k < 8; ++k) {
		e.push_back({int(kRate * (0.1 + 0.2 * k)), juce::MidiMessage::noteOn(1, notes[k % 4], uint8_t(100))});
		e.push_back({int(kRate * (0.15 + 0.2 * k)), juce::MidiMessage::noteOff(1, notes[k % 4])});
	}
	return e;
}

// Through the host, whose ROM set is gone once the machine is built: a session load restarts the
// firmware from the machine's own copies and the RAM the session holds, and the audio is the
// machine's own, bit for bit.
void testThroughHost(const std::vector<juce::MemoryBlock> &images)
{
	std::printf("\nSP-12 through the host\n");
	const RomFolder folder;
	for (size_t i = 0; i < images.size(); ++i)
		folder.add(kPrivate[i], images[i]);
	LemusProcessor p;
	check(p.selectMachine("sp12"), "the host loads it");
	auto *m = dynamic_cast<SP12Processor *>(p.machineProcessor());
	check(m != nullptr && m->romLoaded(), "with its ROMs");
	if (m == nullptr)
		return;
	m->waitForBoot();
	check(m->booted(), "it starts, memory cleared as a new unit");
	const auto d = m->display();
	check(std::memcmp(d.text[0], "Song 01", 7) == 0, "showing Song 01 and the tempo");

	juce::MemoryBlock state;
	m->getStateInformation(state);
	m->setStateInformation(state.getData(), int(state.getSize()));
	m->waitForBoot();
	check(m->booted(), "a session load starts it again, after the host's ROM set has gone");

	SP12Processor alone(imagesOf(images));
	alone.setStateInformation(state.getData(), int(state.getSize()));
	alone.waitForBoot();
	const juce::AudioBuffer<float> silence(2, int(kRate * 2));
	const auto hosted = render(p, silence, hits());
	const auto direct = render(alone, silence, hits());
	check(peak(hosted) > 0.005f, "MIDI notes play the factory sounds");
	check(differences(hosted, direct) == 0, "the same bit for bit as the machine alone");
}

// The session keeps the battery-backed RAM: a value written into the sequencer memory survives a
// save and a load, and a new instance (no session) starts cleared.
void testSessionRam(const std::vector<juce::MemoryBlock> &images)
{
	std::printf("\nSP-12 sessions\n");
	SP12Processor a(imagesOf(images));
	a.waitForBoot();
	auto &ram = a.unitForTests().board().ram();
	const uint8_t marker[4] = {0x5a, 0xa5, 0x12, 0x34};
	std::memcpy(ram.data() + 0x9000, marker, 4); // CPU RAM well above the firmware's work area
	a.unitForTests().board().sampleRam(6)[1234] = 0x77;
	juce::MemoryBlock state;
	a.getStateInformation(state);
	SP12Processor b(imagesOf(images));
	b.setStateInformation(state.getData(), int(state.getSize()));
	b.waitForBoot();
	check(std::memcmp(b.unitForTests().board().ram().data() + 0x9000, marker, 4) == 0, "the CPU RAM comes back with the session");
	check(b.unitForTests().board().sampleRam(6)[1234] == 0x77, "and the sample RAM");
	check(state.getSize() < 64 * 1024, "the RAM goes into the session compressed (" + juce::String(int(state.getSize())) + " bytes)");
}

juce::MemoryBlock pngOf(int w, int h)
{
	// a software image, its drawing finished before it is written
	juce::Image image(juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
	{
		juce::Graphics g(image);
		g.fillAll(juce::Colours::magenta);
	}
	juce::MemoryOutputStream out;
	juce::PNGImageFormat().writeImageToStream(image, out);
	return out.getMemoryBlock();
}

// A file per place in artwork/sp12/, found under the mark the panel draws it by (panel.json's
// "mark"), and drawn. SP12_ART_DIR=dir takes the places' files from there instead of test squares
// (then nothing is counted); SP12_ART_PNG=out.png saves the panel.
void testArtwork(const std::vector<juce::MemoryBlock> &images)
{
	std::printf("\nSP-12 artwork places\n");
	const RomFolder folder;
	for (size_t i = 0; i < images.size(); ++i)
		folder.add(kPrivate[i], images[i]);
	const auto &spec = drivers::sp12().artwork;
	const auto dir = juce::SystemStats::getEnvironmentVariable("SP12_ART_DIR", {});
	for (const auto &place : spec.places) {
		if (dir.isNotEmpty()) {
			juce::MemoryBlock b;
			juce::File(dir).getChildFile(place.id + ".svg").loadFileAsData(b);
			folder.add("artwork/sp12/" + place.id + ".svg", b);
		} else
			folder.add("artwork/sp12/" + place.id + ".png", pngOf(int(place.width * 4), int(place.height * 4)));
	}
	LemusProcessor p;
	auto *m = p.selectMachine("sp12") ? dynamic_cast<SP12Processor *>(p.machineProcessor()) : nullptr;
	bool all = m != nullptr;
	for (const auto &place : spec.places)
		all = all && m->artwork().find(place.mark) != nullptr && m->artwork().find(place.mark)->picture != nullptr;
	check(all, "both places take their files from artwork/sp12/, under the marks the panel draws");
	if (m == nullptr)
		return;
	std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
	const auto image = e->createComponentSnapshot(e->getLocalBounds(), true, 1.0f);
	int magenta = 0;
	for (int y = 0; y < image.getHeight(); y += 2)
		for (int x = 0; x < image.getWidth(); x += 2) {
			const auto c = image.getPixelAt(x, y);
			magenta += c.getRed() > c.getGreen() + 80 && c.getBlue() > c.getGreen() + 80;
		}
	if (const auto out = juce::SystemStats::getEnvironmentVariable("SP12_ART_PNG", {}); out.isNotEmpty()) {
		juce::File f(out);
		f.deleteFile();
		juce::FileOutputStream s(f);
		juce::PNGImageFormat().writeImageToStream(image, s);
	}
	p.editorBeingDeleted(e.get());
	if (dir.isEmpty())
		check(magenta > 200, "and the panel draws them (" + juce::String(magenta) + " samples)");
}

} // namespace

LEMUS_HOST_TEST(sp12)
{
	const auto images = privateImages();
	for (const auto &im : images)
		if (im.isEmpty()) {
			std::printf("\nNo SP-12 ROMs in the private folder: SP-12 checks skipped.\n");
			return;
		}
	testRoms(images);
	testThroughHost(images);
	testSessionRam(images);
	testArtwork(images);
}
