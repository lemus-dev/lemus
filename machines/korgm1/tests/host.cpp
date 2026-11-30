// The Korg M1 through Lemus: its ROMs found in the ROM folder, MIDI playing it through the host,
// audio bit-identical to the machine on its own, and a session's battery RAM kept. The ROMs come
// from the private folder; without them these checks are skipped.
#include "common.h"
#include "machines/drivers.h"
#include "korgm1/plugin/PluginProcessor.h"

namespace {

using namespace lemus;

const char *const kNames[] = {"rev19-ic32-880319.bin", "rev19-ic23-880219.bin", "ic36.bin", "ic37.bin", "ic38.bin", "ic39.bin",
                              "ic40.bin", "ic41.bin", "ic42.bin", "ic43.bin", "ic30.bin", "hd44780_a00.bin"};
// MAME's sets (the font is its hd44780 device's ROM, kept beside them)
const char *const kSets[] = {"korgm1/korgm1", "korgm1/korgm1", "korgm1/korgm1p1", "korgm1/korgm1p1", "korgm1/korgm1p1", "korgm1/korgm1p1",
                             "korgm1/korgm1p1", "korgm1/korgm1p1", "korgm1/korgm1p1", "korgm1/korgm1p1", "korgm1/korgm1p1", "korgm1"};
constexpr int kRoms = 12;
juce::MemoryBlock g_roms[kRoms];

KorgM1Processor *m1Of(LemusProcessor &p) { return dynamic_cast<KorgM1Processor *>(p.machineProcessor()); }

std::unique_ptr<KorgM1Processor> alone()
{
	std::vector<const juce::MemoryBlock *> pcm;
	for (int i = 2; i < 10; ++i)
		pcm.push_back(&g_roms[i]);
	return std::make_unique<KorgM1Processor>(&g_roms[0], &g_roms[1], pcm, &g_roms[10], &g_roms[11]);
}

void testDriver()
{
	std::printf("\nKorg M1 driver\n");
	const auto *m = findMachine("korgm1");
	check(m != nullptr && m->kind == Kind::Instrument, "it is an instrument");
	bool all = m != nullptr;
	for (size_t i = 0; m != nullptr && i < size_t(kRoms); ++i)
		all = all && sha1Hex(g_roms[i].getData(), g_roms[i].getSize()) == m->roms[i].sha1;
	check(all, "the private ROMs match MAME's korgm1 (OS Rev 19) and korgm1p1 (PCM, tables) sets and its HD44780 font");
}

void testThroughHost()
{
	std::printf("\nKorg M1 through the host\n");
	const RomFolder folder;
	LemusProcessor p;
	check(!p.selectMachine("korgm1"), "it doesn't load without its ROMs");
	for (int i = 0; i < kRoms; ++i)
		folder.add(kNames[i], g_roms[i]);
	check(p.selectMachine("korgm1") && m1Of(p) != nullptr && m1Of(p)->romsLoaded(), "with all of them it loads");
	auto *q = m1Of(p);
	if (q == nullptr)
		return;
	MidiEvents notes{{0, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))}, {int(0.5 * kRate), juce::MidiMessage::noteOff(1, 60)}};
	juce::AudioBuffer<float> in(2, int(1.0 * kRate));
	in.clear();
	juce::MemoryBlock state;
	q->getStateInformation(state);
	LemusProcessor p2;
	p2.selectMachine("korgm1");
	if (m1Of(p2) == nullptr)
		return;
	m1Of(p2)->setStateInformation(state.getData(), int(state.getSize()));
	auto direct = alone();
	direct->setStateInformation(state.getData(), int(state.getSize()));
	const auto hosted = render(p2, in, notes);
	const auto own = render(*direct, in, notes);
	check(peak(hosted) > 0.001f, "MIDI plays it");
	check(differences(hosted, own) == 0, "the same bit for bit as the machine alone");
}

void testSession()
{
	std::printf("\nKorg M1 sessions\n");
	auto a = alone();
	auto ram = a->ram();
	ram[0xc820] = 'Z'; // program 00's name
	a->setRam(ram);
	juce::MemoryBlock state;
	a->getStateInformation(state);
	auto b = alone();
	b->setStateInformation(state.getData(), int(state.getSize()));
	check(b->ram().size() == ram.size() && b->ram()[0xc820] == 'Z', "a session brings back the battery RAM");
}

} // namespace

LEMUS_HOST_TEST(korgm1)
{
	for (int i = 0; i < kRoms; ++i)
		g_roms[i] = privateRom(kSets[i], kNames[i]);
	for (const auto &r : g_roms)
		if (r.getSize() == 0) {
			std::printf("\nKorg M1: no ROMs in the private folder, skipped\n");
			return;
		}
	testDriver();
	testThroughHost();
	testSession();
}
