// The HR-16's checks through Lemus, for either model (machines/hr16/tests/host.cpp and
// machines/hr16b/tests/host.cpp): its ROMs found in the ROM folder by SHA1, OUT 2 declared, MIDI
// playing it, audio bit-identical to the machine on its own, sessions (the whole unit comes back).
#pragma once

#include "common.h"
#include "machines/drivers.h"
#include "hr16/plugin/PluginProcessor.h"

namespace hr16test {

using namespace lemus;

inline void run(const char *id, hr16::Model model, const char *label, std::array<const char *, 4> files)
{
	std::array<juce::MemoryBlock, 4> roms;
	for (size_t i = 0; i < 4; ++i)
		roms[i] = privateRom(id, files[i]);
	for (const auto &r : roms)
		if (r.isEmpty()) {
			std::printf("\nNo %s ROMs in the private folder: %s checks skipped.\n", label, label);
			return;
		}
	auto alone = [&] { return std::make_unique<Hr16Processor>(model, &roms[0], &roms[1], &roms[2], &roms[3]); };

	std::printf("\n%s driver\n", label);
	const auto *m = findMachine(id);
	check(m != nullptr && m->kind == Kind::Instrument, "it is an instrument");
	check(m != nullptr && m->roms.size() == 4, "the firmware, the two sound ROMs and the LCD font ROM");
	check(m != nullptr && m->outputs.size() == 1 && m->stereoOutputs, "OUT 2, a stereo pair, after the main output");
	check(m != nullptr && m->artwork.places.size() == 2, "two artwork places: the name and the maker's");
	bool hashes = true;
	for (size_t i = 0; m != nullptr && i < 4; ++i)
		hashes = hashes && sha1Hex(roms[i].getData(), roms[i].getSize()) == m->roms[i].sha1;
	check(hashes, "the private ROMs match the driver's SHA1s");

	std::printf("\n%s through the host\n", label);
	romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	LemusProcessor p;
	check(p.selectMachine(id), "the host loads it");
	auto *q = dynamic_cast<Hr16Processor *>(p.machineProcessor());
	check(q != nullptr && q->romLoaded(), "with its ROMs");
	romfolder::setOverride({});
	if (q == nullptr)
		return;
	MidiEvents notes{{0, juce::MidiMessage::noteOn(10, 35, juce::uint8(120))},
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

	std::printf("\n%s sessions\n", label);
	auto s = alone();
	juce::AudioBuffer<float> buf(2, 480);
	juce::MidiBuffer midi;
	s->prepareToPlay(kRate, 480);
	for (int i = 0; i < 20; ++i)
		s->processBlock(buf, midi);
	s->setKey(hr16::kTempo, true);
	for (int i = 0; i < 6; ++i)
		s->processBlock(buf, midi);
	s->setKey(hr16::kTempo, false);
	for (int i = 0; i < 30; ++i)
		s->processBlock(buf, midi);
	const bool tempo = !(s->display().leds & (1 << hr16::kLedTempo));
	juce::MemoryBlock st;
	s->getStateInformation(st);
	auto t = alone();
	t->setStateInformation(st.getData(), int(st.getSize()));
	t->prepareToPlay(kRate, 480);
	for (int i = 0; i < 5; ++i)
		t->processBlock(buf, midi);
	check(tempo && !(t->display().leds & (1 << hr16::kLedTempo)), "a session brings the unit back on the TEMPO page, its LED lit");
}

} // namespace hr16test
