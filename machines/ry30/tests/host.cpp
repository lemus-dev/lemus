// The RY30 through Lemus: its ROMs found in the ROM folder by SHA1, the INDIV OUT jacks declared,
// MIDI playing it, audio bit-identical to the machine on its own, sessions (the whole unit comes
// back). The ROMs come from the private folder; without them these checks are skipped.
#include "common.h"
#include "machines/drivers.h"
#include "ry30/plugin/PluginProcessor.h"

using namespace lemus;

LEMUS_HOST_TEST(ry30)
{
	const std::array<const char *, 4> files{"yamaha_ry30_prog.bin", "yamaha_ry30_wave_XJ293A00.bin", "yamaha_ry30_wave_XJ294B00.bin", "hd44780_a00.bin"};
	std::array<juce::MemoryBlock, 4> roms;
	for (size_t i = 0; i < 4; ++i)
		roms[i] = privateRom("ry30", files[i]);
	for (const auto &r : roms)
		if (r.isEmpty()) {
			std::printf("\nNo RY30 ROMs in the private folder: RY30 checks skipped.\n");
			return;
		}
	auto alone = [&] { return std::make_unique<RY30Processor>(&roms[0], &roms[1], &roms[2], &roms[3]); };

	std::printf("\nRY30 driver\n");
	const auto *m = findMachine("ry30");
	check(m != nullptr && m->kind == Kind::Instrument, "it is an instrument");
	check(m != nullptr && m->roms.size() == 4, "the program, the two wave ROMs and the LCD font ROM");
	check(m != nullptr && m->outputs.size() == 2 && !m->stereoOutputs, "INDIV OUT 1 and 2, mono, after the main output");
	check(m != nullptr && m->artwork.places.size() == 2, "two artwork places: the maker's and the model's");
	bool hashes = true;
	for (size_t i = 0; m != nullptr && i < 4; ++i)
		hashes = hashes && sha1Hex(roms[i].getData(), roms[i].getSize()) == m->roms[i].sha1;
	check(hashes, "the private ROMs match the driver's SHA1s");

	std::printf("\nRY30 through the host\n");
	romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	LemusProcessor p;
	check(p.selectMachine("ry30"), "the host loads it");
	auto *q = dynamic_cast<RY30Processor *>(p.machineProcessor());
	check(q != nullptr && q->romLoaded(), "with its ROMs");
	romfolder::setOverride({});
	if (q == nullptr)
		return;
	MidiEvents notes{{0, juce::MidiMessage::noteOn(1, 36, juce::uint8(120))},
	                 {int(0.25 * kRate), juce::MidiMessage::noteOn(1, 38, juce::uint8(100))},
	                 {int(0.5 * kRate), juce::MidiMessage::noteOn(1, 42, juce::uint8(90))},
	                 {int(0.75 * kRate), juce::MidiMessage::noteOn(1, 49, juce::uint8(127))}};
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

	std::printf("\nRY30 sessions\n");
	auto s = alone();
	juce::AudioBuffer<float> buf(2, 480);
	juce::MidiBuffer midi;
	s->prepareToPlay(kRate, 480);
	for (int i = 0; i < 20; ++i)
		s->processBlock(buf, midi);
	s->setKey(ry30::kUtility, true);
	for (int i = 0; i < 6; ++i)
		s->processBlock(buf, midi);
	s->setKey(ry30::kUtility, false);
	for (int i = 0; i < 30; ++i)
		s->processBlock(buf, midi);
	auto line = [](const RY30Processor::Display &d) { return juce::String(reinterpret_cast<const char *>(d.text[0]), 3); };
	const bool utility = line(s->display()) == "UTL";
	juce::MemoryBlock st;
	s->getStateInformation(st);
	auto t = alone();
	t->setStateInformation(st.getData(), int(st.getSize()));
	t->prepareToPlay(kRate, 480);
	for (int i = 0; i < 5; ++i)
		t->processBlock(buf, midi);
	check(utility && line(t->display()) == "UTL", "a session brings the unit back on its UTILITY page");
}
