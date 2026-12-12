// The Matrix-1000 through Lemus: its two ROMs found in the ROM folder (it doesn't load without both),
// MIDI playing it through the host, audio bit-identical to the machine on its own, and a session's
// battery RAM kept. The ROMs come from the private folder; without them these checks are skipped.
#include "common.h"
#include "machines/drivers.h"
#include "matrix1000/plugin/PluginProcessor.h"

namespace {

using namespace lemus;

const char *const kNames[] = {"m1000_1.11.u804", "m1000_c2db.u803"};
juce::MemoryBlock g_roms[2];

Matrix1000Processor *m1000Of(LemusProcessor &p) { return dynamic_cast<Matrix1000Processor *>(p.machineProcessor()); }

void testDriver()
{
	std::printf("\nMatrix-1000 driver\n");
	const auto *m = findMachine("matrix1000");
	check(m != nullptr && m->kind == Kind::Instrument, "it is an instrument");
	check(m != nullptr && m->roms.size() == 3 && !m->roms[0].optional && !m->roms[1].optional && m->roms[2].optional,
	      "it needs two ROMs, the OS and the patches; the factory banks 0-1 are optional");
	bool all = true;
	for (size_t i = 0; m != nullptr && i < 2; ++i)
		all = all && sha1Hex(g_roms[i].getData(), g_roms[i].getSize()) == m->roms[i].sha1;
	check(all, "the private ROMs match the driver's (OS 1.11, patch ROM C2DB)");
}

void testThroughHost()
{
	std::printf("\nMatrix-1000 through the host\n");
	const RomFolder folder;
	LemusProcessor p;
	check(!p.selectMachine("matrix1000"), "it doesn't load without its ROMs");
	folder.add(kNames[0], g_roms[0]);
	check(!p.selectMachine("matrix1000"), "nor with the patch ROM missing");
	folder.add(kNames[1], g_roms[1]);
	check(p.selectMachine("matrix1000") && m1000Of(p) != nullptr && m1000Of(p)->romsLoaded(), "with both it loads");
	auto *q = m1000Of(p);
	if (q == nullptr)
		return;
	q->waitForWarmUp();

	// Patch 235 (a ROM patch): bank 2 by SysEx ("Set Bank", owner's manual p. 44), then program 35 and a note.
	const uint8_t setBank[] = {0xf0, 0x10, 0x06, 0x0a, 0x02, 0xf7};
	MidiEvents notes{{0, juce::MidiMessage(setBank, int(sizeof setBank))}, {int(0.05 * kRate), juce::MidiMessage::programChange(1, 35)},
	                 {int(0.3 * kRate), juce::MidiMessage::noteOn(1, 60, juce::uint8(100))}, {int(1.0 * kRate), juce::MidiMessage::noteOff(1, 60)}};
	juce::AudioBuffer<float> in(2, int(1.6 * kRate));
	in.clear();
	juce::MemoryBlock state;
	q->getStateInformation(state);
	LemusProcessor p2;
	p2.selectMachine("matrix1000");
	m1000Of(p2)->setStateInformation(state.getData(), int(state.getSize()));
	Matrix1000Processor alone(&g_roms[0], &g_roms[1]);
	alone.setStateInformation(state.getData(), int(state.getSize()));
	const auto hosted = render(p2, in, notes);
	const auto direct = render(alone, in, notes);
	check(peak(hosted) > 0.001f, "MIDI plays it");
	check(differences(hosted, direct) == 0, "the same bit for bit as the machine alone");
}

void testSession()
{
	std::printf("\nMatrix-1000 sessions\n");
	Matrix1000Processor a(&g_roms[0], &g_roms[1]);
	a.waitForWarmUp();
	auto ram = a.ram();
	ram[0x2100] = 0x5a; // RAM bank 1: the stored patches (bank 0 is the firmware's own)
	a.setRam(ram);
	juce::MemoryBlock state;
	a.getStateInformation(state);
	Matrix1000Processor b(&g_roms[0], &g_roms[1]);
	b.setStateInformation(state.getData(), int(state.getSize()));
	check(b.ram().size() == ram.size() && b.ram()[0x2100] == 0x5a, "a session brings back the battery RAM");
}

} // namespace

LEMUS_HOST_TEST(matrix1000)
{
	for (int i = 0; i < 2; ++i)
		g_roms[i] = privateRom("matrix1000", kNames[i]);
	for (const auto &r : g_roms)
		if (r.getSize() == 0) {
			std::printf("\nMatrix-1000: no ROMs in the private folder, skipped\n");
			return;
		}
	testDriver();
	testThroughHost();
	testSession();
}
