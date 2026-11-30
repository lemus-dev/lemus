// The Drumulator through Lemus: its ROMs found in the ROM folder (voice mode without the OS ROM),
// its outputs, MIDI playing it, audio bit-identical to the machine on its own, sessions (the whole
// unit comes back: memory, mode, display). The ROMs come from the private folder; without them
// these checks are skipped.
#include "common.h"
#include "machines/drivers.h"
#include "drumulator/plugin/PluginProcessor.h"

namespace {

using namespace lemus;

std::array<juce::MemoryBlock, 5> g_roms; // OS, 1E, 3E, 4E, 5E

DrumulatorProcessor *drumulatorOf(LemusProcessor &p) { return dynamic_cast<DrumulatorProcessor *>(p.machineProcessor()); }

std::unique_ptr<DrumulatorProcessor> alone(bool withOs = true)
{
	return std::make_unique<DrumulatorProcessor>(withOs ? &g_roms[0] : nullptr,
	                                             std::array<const juce::MemoryBlock *, 4>{&g_roms[1], &g_roms[2], &g_roms[3], &g_roms[4]});
}

void testDriver()
{
	std::printf("\nDrumulator driver\n");
	const auto *m = findMachine("drumulator");
	check(m != nullptr && m->kind == Kind::Instrument, "it is an instrument");
	check(m != nullptr && m->roms.size() == 6 && m->roms[0].optional && !m->roms[1].optional && m->roms[5].optional && m->roms[5].extra,
	      "the OS ROM (optional), the four sound ROMs and the factory tape (an extra)");
	check(m != nullptr && m->outputs.size() == size_t(drumulator::kJacks), "an output for each channel jack and MET/TRIG");
	check(m != nullptr && m->artwork.places.size() == 2, "two artwork places: the name and the maker's");
	bool hashes = true;
	for (size_t i = 0; m != nullptr && i < 5; ++i)
		hashes = hashes && sha1Hex(g_roms[i].getData(), g_roms[i].getSize()) == m->roms[i].sha1;
	check(hashes, "the private ROMs match the driver's SHA1s");
}

void testThroughHost()
{
	std::printf("\nDrumulator through the host\n");
	romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	LemusProcessor p;
	check(p.selectMachine("drumulator"), "the host loads it");
	auto *q = drumulatorOf(p);
	check(q != nullptr && q->romLoaded(), "with its OS");
	romfolder::setOverride({});
	if (q == nullptr)
		return;
	MidiEvents notes{{0, juce::MidiMessage::noteOn(1, 36, juce::uint8(120))},
	                 {int(0.25 * kRate), juce::MidiMessage::noteOn(1, 38, juce::uint8(100))},
	                 {int(0.5 * kRate), juce::MidiMessage::noteOn(1, 42, juce::uint8(90))},
	                 {int(0.75 * kRate), juce::MidiMessage::noteOn(1, 47, juce::uint8(127))}};
	juce::AudioBuffer<float> in(2, int(1.5 * kRate));
	in.clear();
	juce::MemoryBlock state;
	q->getStateInformation(state);
	q->machineForTests().setHiss(false); // bit for bit: the board, not where the hiss's sequence stands
	const auto hosted = render(p, in, notes);
	check(peak(hosted) > 0.01f, "MIDI plays it");

	auto a = alone();
	a->setStateInformation(state.getData(), int(state.getSize()));
	a->machineForTests().setHiss(false);
	const auto direct = render(*a, in, notes);
	check(differences(hosted, direct) == 0, "the same bit for bit as the machine alone");
}

// Without the factory tape, an extra (RomSpec::extra), the unit is whole: no reduced mode.
void testWithoutTape()
{
	std::printf("\nDrumulator without the factory tape\n");
	const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("lemustest-drumulator-notape");
	dir.deleteRecursively();
	const auto sub = dir.getChildFile("drumulator");
	sub.createDirectory();
	const auto from = juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms/drumulator");
	for (const char *f : {"drumulator_os_v3.00.12k", "32401.1e", "32412.3e", "32403.4e", "32404.5e"})
		from.getChildFile(f).copyFileTo(sub.getChildFile(f));
	romfolder::setOverride(dir);
	{
		LemusProcessor p;
		check(p.selectMachine("drumulator") && drumulatorOf(p) != nullptr && drumulatorOf(p)->romLoaded() && p.romsWithout().empty(),
		      "it loads whole: the tape missing is no reduced mode");
		check(LemusProcessor::missingRoms(*findMachine("drumulator")).empty() && LemusProcessor::missingRoms(*findMachine("drumulator"), true).size() == 1,
		      "and the tape is listed as missing only among the extras");
	}
	romfolder::setOverride({});
	dir.deleteRecursively();
}

void testVoiceMode()
{
	std::printf("\nDrumulator voice mode\n");
	auto v = alone(false);
	check(!v->romLoaded(), "without the OS ROM it loads in voice mode");
	MidiEvents notes{{0, juce::MidiMessage::noteOn(1, 38, juce::uint8(127))}};
	juce::AudioBuffer<float> in(2, int(0.3 * kRate));
	in.clear();
	check(peak(render(*v, in, notes)) > 0.01f, "MIDI plays its sounds");
}

void testSession()
{
	std::printf("\nDrumulator sessions\n");
	auto a = alone();
	juce::AudioBuffer<float> buf(2, 480);
	juce::MidiBuffer midi;
	a->prepareToPlay(kRate, 480);
	// to segment mode: the SEGMENT LED (bit 3) lights
	a->setKey(drumulator::kSongSegment, true);
	for (int i = 0; i < 20; ++i)
		a->processBlock(buf, midi);
	a->setKey(drumulator::kSongSegment, false);
	for (int i = 0; i < 40; ++i)
		a->processBlock(buf, midi);
	a->params().getParameter(DrumulatorProcessor::kMixId)->setValueNotifyingHost(0.3f);
	check((a->display().lights.leds & 0x08) != 0, "SONG/SEGMENT puts it in segment mode");
	juce::MemoryBlock state;
	a->getStateInformation(state);
	auto b = alone();
	b->setStateInformation(state.getData(), int(state.getSize()));
	b->prepareToPlay(kRate, 480);
	for (int i = 0; i < 10; ++i)
		b->processBlock(buf, midi);
	check((b->display().lights.leds & 0x08) != 0 && (b->display().lights.leds & 0x40) == 0, "a session brings the unit back in segment mode");
	check(std::abs(b->params().getParameter(DrumulatorProcessor::kMixId)->getValue() - 0.3f) < 1e-6f, "and the controls");
	auto c = alone();
	c->prepareToPlay(kRate, 480);
	for (int i = 0; i < 10; ++i)
		c->processBlock(buf, midi);
	check((c->display().lights.leds & 0x40) != 0 && c->display().lights.digits[0] != 0, "a new instance comes up warm, in song mode, its display lit");
}

} // namespace

LEMUS_HOST_TEST(drumulator)
{
	const char *files[5] = {"drumulator_os_v3.00.12k", "32401.1e", "32412.3e", "32403.4e", "32404.5e"};
	for (int i = 0; i < 5; ++i)
		g_roms[size_t(i)] = privateRom("drumulator", files[i]);
	for (const auto &r : g_roms)
		if (r.isEmpty()) {
			std::printf("\nNo Drumulator ROMs in the private folder: Drumulator checks skipped.\n");
			return;
		}
	testDriver();
	testThroughHost();
	testWithoutTape();
	testVoiceMode();
	testSession();
}
