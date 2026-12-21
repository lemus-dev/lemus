// The R-100 through Lemus: its ROMs found in the ROM folder by SHA1, OUTPUTS 1-8 declared, MIDI
// playing it, audio bit-identical to the machine on its own, sessions (the whole unit comes back).
// The ROMs come from the private folder; without them these checks are skipped.
#include "common.h"
#include "machines/drivers.h"
#include "r100/plugin/PluginProcessor.h"

using namespace lemus;

LEMUS_HOST_TEST(r100)
{
	const std::array<const char *, 4> files = {"kawai_6p13c.u18", "kawai_6p14c.u16", "kawai_mn234001kaa.u20", "hd44780_a00.bin"};
	std::array<juce::MemoryBlock, 4> roms;
	for (size_t i = 0; i < 4; ++i)
		roms[i] = privateRom("r100", files[i]);
	for (const auto &r : roms)
		if (r.isEmpty()) {
			std::printf("\nNo R-100 ROMs in the private folder: R-100 checks skipped.\n");
			return;
		}
	auto alone = [&] { return std::make_unique<R100Processor>(&roms[0], &roms[1], &roms[2], &roms[3]); };

	std::printf("\nR-100 driver\n");
	const auto *m = findMachine("r100");
	check(m != nullptr && m->kind == Kind::Instrument, "it is an instrument");
	check(m != nullptr && m->roms.size() == 7, "the two program ROMs, the sound ROM, the LCD font ROM, the two other kits and Kawai's factory settings");
	check(m != nullptr && m->roms.size() == 7 && !m->roms[3].optional && m->roms[4].extra && m->roms[5].extra && m->roms[6].extra,
	      "the other kits and the factory settings are extras: the unit is whole without them");
	check(m != nullptr && m->outputs.size() == 9 && !m->stereoOutputs, "OUTPUTS 1-8 and METRONOME, mono, after the main output");
	check(m != nullptr && m->artwork.places.size() == 2, "two artwork places: the name and the maker's");
	bool hashes = true;
	for (size_t i = 0; m != nullptr && i < 4; ++i)
		hashes = hashes && sha1Hex(roms[i].getData(), roms[i].getSize()) == m->roms[i].sha1;
	check(hashes, "the private ROMs match the driver's SHA1s");

	std::printf("\nR-100 through the host\n");
	romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	LemusProcessor p;
	check(p.selectMachine("r100"), "the host loads it");
	auto *q = dynamic_cast<R100Processor *>(p.machineProcessor());
	check(q != nullptr && q->romLoaded() && q->revision() == "C", "with its ROMs (revision C)");
	const auto kits = privateRom("r100", "other-kits/r50e-kab.bin");
	check(q != nullptr && q->hasKit(R100Processor::kElectronic) == !kits.isEmpty(), "and the other kits, if they're in the folder");
	romfolder::setOverride({});
	if (q == nullptr)
		return;
	// the factory note map on channel 10 (the owner's manual, 13.6): 36 BD2, 38 BD1, 42 CLAPS, 49 CRASH 1
	MidiEvents notes{{0, juce::MidiMessage::noteOn(10, 36, juce::uint8(120))},
	                 {int(0.25 * kRate), juce::MidiMessage::noteOn(10, 38, juce::uint8(100))},
	                 {int(0.5 * kRate), juce::MidiMessage::noteOn(10, 42, juce::uint8(90))},
	                 {int(0.75 * kRate), juce::MidiMessage::noteOn(10, 49, juce::uint8(127))}};
	juce::AudioBuffer<float> in(2, int(1.5 * kRate));
	in.clear();
	juce::MemoryBlock state;
	q->getStateInformation(state);
	const auto hosted = render(p, in, notes);
	check(peak(hosted) > 0.005f, "MIDI plays it");
	auto a = alone();
	a->setStateInformation(state.getData(), int(state.getSize()));
	const auto direct = render(*a, in, notes);
	check(differences(hosted, direct) == 0, "the same bit for bit as the machine alone");

	std::printf("\nR-100 sessions\n");
	auto s = alone();
	juce::AudioBuffer<float> buf(2, 480);
	juce::MidiBuffer midi;
	s->prepareToPlay(kRate, 480);
	for (int i = 0; i < 20; ++i)
		s->processBlock(buf, midi);
	s->setKey(r100::kMulti, true);
	for (int i = 0; i < 6; ++i)
		s->processBlock(buf, midi);
	s->setKey(r100::kMulti, false);
	for (int i = 0; i < 30; ++i)
		s->processBlock(buf, midi);
	const bool level = (s->display().ports[1] & 0x10) != 0; // MULTI: the LEVEL page, its LED lit
	juce::MemoryBlock st;
	s->getStateInformation(st);
	auto t = alone();
	t->setStateInformation(st.getData(), int(st.getSize()));
	t->prepareToPlay(kRate, 480);
	for (int i = 0; i < 5; ++i)
		t->processBlock(buf, midi);
	check(level && (t->display().ports[1] & 0x10) != 0, "a session brings the unit back on the MULTI LEVEL page, its LED lit");
}
