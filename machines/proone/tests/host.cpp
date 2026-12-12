// The Pro-One through Lemus: no ROM to find (the machine runs its own firmware), its slots, MIDI
// playing its keyboard, the side-chain, audio bit-identical to the machine on its own, sessions
// (the sequences the firmware holds come back), its artwork places.
#include "common.h"
#include "machines/drivers.h"
#include "proone/plugin/PluginProcessor.h"

namespace {

using namespace lemus;

ProOneProcessor *proOneOf(LemusProcessor &p) { return dynamic_cast<ProOneProcessor *>(p.machineProcessor()); }

void testDriver()
{
	std::printf("\nPro-One driver\n");
	const auto *m = findMachine("proone");
	check(m != nullptr && m->kind == Kind::Instrument, "it is an instrument");
	check(m != nullptr && m->roms.empty() && LemusProcessor::missingRoms(*m).empty(), "it needs no ROM: the firmware is its own");
	check(m != nullptr && m->sideChain == "AUDIO IN", "AUDIO IN is its side-chain");
	check(m != nullptr && m->artwork.places.size() == 3, "three artwork places: the badge on the deck and the two marks printed on the rear");
	check(ProOneProcessor::keyForNote(36) == 0 && ProOneProcessor::keyForNote(72) == 36 && ProOneProcessor::keyForNote(24) == 0 &&
	          ProOneProcessor::keyForNote(85) == 25,
	      "MIDI C2-C5 are its 37 keys; notes outside fold in by octaves");
}

void testThroughHost()
{
	std::printf("\nPro-One through the host\n");
	LemusProcessor p;
	check(p.selectMachine("proone"), "the host loads it");
	auto *q = proOneOf(p);
	check(q != nullptr, "as the Pro-One's processor");
	if (q == nullptr)
		return;

	MidiEvents notes{{0, juce::MidiMessage::noteOn(1, 48, juce::uint8(100))},
	                 {int(0.4 * kRate), juce::MidiMessage::noteOff(1, 48)},
	                 {int(0.5 * kRate), juce::MidiMessage::noteOn(1, 55, juce::uint8(100))},
	                 {int(0.9 * kRate), juce::MidiMessage::noteOff(1, 55)}};
	const juce::AudioBuffer<float> silence(2, int(1.5 * kRate));
	juce::AudioBuffer<float> in(silence);
	in.clear();
	const auto hosted = render(p, in, notes);
	check(peak(hosted) > 0.01f, "MIDI plays it");

	juce::MemoryBlock state;
	q->getStateInformation(state);
	ProOneProcessor alone;
	alone.setStateInformation(state.getData(), int(state.getSize()));
	ProOneProcessor fresh;
	fresh.setStateInformation(state.getData(), int(state.getSize()));
	LemusProcessor p2;
	p2.selectMachine("proone");
	proOneOf(p2)->setStateInformation(state.getData(), int(state.getSize()));
	const auto direct = render(alone, in, notes);
	const auto again = render(p2, in, notes);
	check(differences(again, direct) == 0, "the same bit for bit as the machine alone");
}

void testSession()
{
	std::printf("\nPro-One sessions\n");
	ProOneProcessor a;
	a.machineForTests().firmware().setSequence(0, {0, 4, 7, 12});
	a.params().getParameter("cutoff")->setValueNotifyingHost(0.25f);
	juce::MemoryBlock state;
	a.getStateInformation(state);
	ProOneProcessor b;
	b.setStateInformation(state.getData(), int(state.getSize()));
	juce::AudioBuffer<float> buf(2, 480);
	juce::MidiBuffer midi;
	b.prepareToPlay(kRate, 480);
	b.processBlock(buf, midi);
	const auto &seq = b.machineForTests().firmware().sequence(0);
	check(seq == std::vector<uint8_t>({0, 4, 7, 12}), "a session brings back SEQ 1 as it was");
	check(std::abs(b.params().getParameter("cutoff")->getValue() - 0.25f) < 1e-6f, "and the controls");
	check(b.machineForTests().firmware().sequence(1).size() == 20, "SEQ 2 still holds the power-up scale");
}

juce::MemoryBlock pngOf(int w, int h)
{
	// A software image, its drawing finished before it is written (on Windows a native image can
	// be Direct2D, which draws when the Graphics ends).
	juce::Image image(juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
	{
		juce::Graphics g(image);
		g.fillAll(juce::Colours::magenta);
	}
	juce::MemoryOutputStream out;
	juce::PNGImageFormat().writeImageToStream(image, out);
	return out.getMemoryBlock();
}

// A file per place, each found under the name the panel draws it by (panel.json's "place"): the
// marks were once named otherwise, and no file ever showed.
void testArtwork()
{
	std::printf("\nPro-One artwork places\n");
	const RomFolder folder;
	const auto &spec = drivers::proone().artwork;
	for (const auto &place : spec.places)
		folder.add("artwork/proone/" + place.id + ".png", pngOf(int(place.width * 4), int(place.height * 4)));
	LemusProcessor p;
	const auto *q = p.selectMachine("proone") ? proOneOf(p) : nullptr;
	bool all = q != nullptr;
	for (const auto &place : spec.places)
		all = all && q->artwork().find(place.id) != nullptr && q->artwork().find(place.id)->picture != nullptr;
	check(all, "each of the three places takes its file from artwork/proone/, under the name the panel draws it by");
	// On the panel: the files' colour, under the panel's light (PROONE_ART_PNG=out.png saves it).
	if (q != nullptr) {
		std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
		auto image = e->createComponentSnapshot(e->getLocalBounds(), true, 1.0f);
		int magenta = 0;
		for (int y = 0; y < image.getHeight(); y += 2)
			for (int x = 0; x < image.getWidth(); x += 2) {
				const auto c = image.getPixelAt(x, y);
				magenta += c.getRed() > c.getGreen() + 80 && c.getBlue() > c.getGreen() + 80; // shaded by the panel's light
			}
		std::printf("        (%d x %d, %d magenta samples)\n", image.getWidth(), image.getHeight(), magenta);
		if (const auto out = juce::SystemStats::getEnvironmentVariable("PROONE_ART_PNG", {}); out.isNotEmpty()) {
			juce::FileOutputStream f{juce::File(out)};
			f.setPosition(0);
			f.truncate();
			juce::PNGImageFormat().writeImageToStream(image, f);
		}
		p.editorBeingDeleted(e.get());
		check(magenta > 200, "and the panel draws them");
	}
}

} // namespace

LEMUS_HOST_TEST(proone)
{
	ProOneProcessor::fixedSeeds(true); // two instances compared bit for bit
	testDriver();
	testThroughHost();
	testSession();
	testArtwork();
	ProOneProcessor::fixedSeeds(false);
}
