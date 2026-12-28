// The E-mu Proteus/1 XR through Lemus: its ROMs found in the ROM folder, MIDI playing it through
// the host, audio bit-identical to the machine on its own, and a session's battery RAM kept. The
// ROMs come from the private folder; without them these checks are skipped.
#include "common.h"
#include "machines/drivers.h"
#include "proteus/plugin/PluginProcessor.h"

#include <cstdlib>

namespace {

using namespace lemus;

const char *const kNames[11] = {"ip485_901101.ic37", "ip486_901101.ic38", "ip402_b0msb.bin", "ip382_b0lsb.bin", "ip403_b1msb.bin", "ip383_b1lsb.bin",
                                "ip404_b2msb.bin", "ip384_b2lsb.bin", "ip405_b3msb.bin", "ip385_b3lsb.bin", "hd44780_a00.bin"};
juce::MemoryBlock g_roms[11];

ProteusProcessor *proteusOf(LemusProcessor &p) { return dynamic_cast<ProteusProcessor *>(p.machineProcessor()); }

std::unique_ptr<ProteusProcessor> direct()
{
	const juce::MemoryBlock *w[8];
	for (int i = 0; i < 8; i++)
		w[i] = &g_roms[2 + i];
	return std::make_unique<ProteusProcessor>(&g_roms[0], &g_roms[1], w, &g_roms[10]);
}

void testDriver()
{
	std::printf("\nE-mu Proteus/1 XR driver\n");
	const auto *m = findMachine("proteus");
	check(m != nullptr && m->kind == Kind::Instrument, "it is an instrument");
	bool all = m != nullptr && m->roms.size() == 20 && m->roms[11].name == "Proteus1XRPresets.syx" && m->roms[11].optional && m->roms[11].extra &&
	           m->roms[11].size == 67840;
	for (int i = 0; all && i < 11; i++)
		all = m->roms[size_t(i)].name == kNames[i] && sha1Hex(g_roms[i].getData(), g_roms[i].getSize()) == m->roms[size_t(i)].sha1;
	check(all, "the private ROMs match MAME's proteusxr set (v2.30) and the HD44780's A00 font; the factory user presets are an extra");
	bool more = m != nullptr && m->roms.size() == 20;
	for (size_t i = 12; more && i < 20; i++)
		more = m->roms[i].optional && m->roms[i].extra && m->roms[i].size == 0x80000 && m->roms[i].without.isNotEmpty();
	check(more, "so are the expansion's eight wave ROMs");
}

void testThroughHost()
{
	std::printf("\nE-mu Proteus/1 XR through the host\n");
	const RomFolder folder;
	LemusProcessor p;
	check(!p.selectMachine("proteus"), "it doesn't load without its ROMs");
	for (int i = 0; i < 11; i++)
		folder.add(kNames[i], g_roms[i]);
	check(p.selectMachine("proteus") && proteusOf(p) != nullptr && proteusOf(p)->romsLoaded(), "with them it loads");
	auto *q = proteusOf(p);
	if (q == nullptr)
		return;
	MidiEvents notes{{0, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))}, {int(0.5 * kRate), juce::MidiMessage::noteOff(1, 60)}};
	juce::AudioBuffer<float> in(2, int(1.0 * kRate));
	in.clear();
	juce::MemoryBlock state;
	q->getStateInformation(state);
	LemusProcessor p2;
	p2.selectMachine("proteus");
	if (proteusOf(p2) == nullptr)
		return;
	proteusOf(p2)->setStateInformation(state.getData(), int(state.getSize()));
	auto own = direct();
	own->setStateInformation(state.getData(), int(state.getSize()));
	const auto hosted = render(p2, in, notes);
	const auto alone = render(*own, in, notes);
	check(peak(hosted) > 0.001f, "MIDI plays it");
	check(differences(hosted, alone) == 0, "the same bit for bit as the machine alone");
}

void testSession()
{
	std::printf("\nE-mu Proteus/1 XR sessions\n");
	auto a = direct();
	auto ram = a->ram();
	ram[0x8000] ^= 0x5a;
	const uint8_t mark = ram[0x8000];
	a->setRam(ram);
	juce::MemoryBlock state;
	a->getStateInformation(state);
	auto b = direct();
	b->setStateInformation(state.getData(), int(state.getSize()));
	check(b->ram().size() == ram.size() && b->ram()[0x8000] == mark, "a session brings back the battery RAM");
}

juce::MemoryBlock pngOf(int w, int h)
{
	juce::Image image(juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
	{
		juce::Graphics g(image);
		g.fillAll(juce::Colours::magenta);
	}
	juce::MemoryOutputStream out;
	juce::PNGImageFormat().writeImageToStream(image, out);
	return out.getMemoryBlock();
}

// A file per place, each found under the name the panel draws it by (docs/panel.json's logos'
// "mark"): the marks were first named otherwise, and no file ever showed.
void testArtwork()
{
	std::printf("\nProteus artwork places\n");
	const RomFolder folder;
	const auto &spec = findMachine("proteus")->artwork;
	for (int i = 0; i < 11; i++)
		folder.add(kNames[i], g_roms[i]);
	for (const auto &place : spec.places)
		folder.add("artwork/proteus/" + place.id + ".png", pngOf(int(place.width * 4), int(place.height * 4)));
	LemusProcessor p;
	const auto *q = p.selectMachine("proteus") ? proteusOf(p) : nullptr;
	bool all = q != nullptr && spec.places.size() == 2;
	for (const char *mark : {"maker", "name"})
		all = all && q->artwork().find(mark) != nullptr && q->artwork().find(mark)->picture != nullptr;
	check(all, "the maker and name places take their files from artwork/proteus/, under the names the panel draws them by");
}

} // namespace


LEMUS_HOST_TEST(proteus)
{
	// the hiss's seed fixed, so two instances render alike
#ifdef _WIN32
	_putenv_s("PROTEUS_SEED", "1");
#else
	setenv("PROTEUS_SEED", "1", 1);
#endif
	bool have = true;
	for (int i = 0; i < 11; i++)
	{
		g_roms[i] = privateRom("proteus", kNames[i]);
		have = have && g_roms[i].getSize() > 0;
	}
	if (!have)
	{
		std::printf("\nE-mu Proteus/1 XR: no ROMs in the private folder, skipped\n");
		return;
	}
	testDriver();
	testThroughHost();
	testSession();
	testArtwork();
}
