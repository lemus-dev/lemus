// The Minimoog through Lemus: its slots, MIDI and audio bit-identical to the machine on its own,
// sessions, its editor inside the host's, and its artwork places.
#include "common.h"
#include "machines/drivers.h"
#include "minimoog/plugin/PluginProcessor.h"

#include <MinimoogPanel.h>

#include <algorithm>
#include <clocale>
#include <string>

namespace {

using namespace lemus;

MidiEvents notes()
{
	return {{100, juce::MidiMessage::noteOn(1, 57, 1.0f)}, {int(kRate * 0.6), juce::MidiMessage::noteOff(1, 57)},
	        {int(kRate * 0.8), juce::MidiMessage::noteOn(1, 64, 1.0f)}, {int(kRate * 1.2), juce::MidiMessage::noteOff(1, 64)}};
}

void testSlots()
{
	std::printf("\nMinimoog in the slots\n");
	LemusProcessor p;
	check(p.selectMachine("minimoog") && p.machine() != nullptr && p.machine()->id == "minimoog", "loads minimoog");
	check(p.machine() != nullptr && p.machine()->sideChain == "INPUT EXT. SIGNAL", "INPUT EXT. SIGNAL is its side-chain");
	auto *machine = p.machineProcessor();
	const auto &mp = machine->getParameters();
	bool same = true;
	for (int i = 0; i < mp.size(); ++i)
		same = same && p.slot(i).getName(64) == mp[i]->getName(64) && p.slot(i).getValue() == mp[i]->getValue();
	check(same, "slots 1-" + juce::String(mp.size()) + " show the machine's names and values");
	check(mp.size() <= LemusProcessor::kSlots, "its parameters fit the slots");
}

void testAudio()
{
	std::printf("\nMinimoog audio, host against the machine alone\n");
	// two instances compared sample for sample: the fixed random streams, not each one's own
	MinimoogProcessor::fixedSeeds(true);
	const juce::AudioBuffer<float> silence(2, int(kRate * 1.5));
	LemusProcessor p;
	p.selectMachine("minimoog");
	const auto viaHost = render(p, silence, notes());
	auto alone = lemus::drivers::minimoog().create({});
	const auto direct = render(*alone, silence, notes());
	check(peak(direct) > 0.01f, "the machine alone plays the notes");
	check(differences(viaHost, direct) == 0, "Lemus output is bit-identical to the machine alone");
	MinimoogProcessor::fixedSeeds(false);
}

void testState()
{
	std::printf("\nSaved state\n");
	// the board's fixed random streams, so the two instances hiss and drift alike (each instance is
	// otherwise its own unit)
	MinimoogProcessor::fixedSeeds(true);
	const juce::AudioBuffer<float> silence(2, int(kRate * 1.5));
	LemusProcessor a;
	a.selectMachine("minimoog");
	a.slot(0).setValueNotifyingHost(0.6f);
	juce::MemoryBlock saved;
	a.getStateInformation(saved);
	LemusProcessor b;
	b.setStateInformation(saved.getData(), int(saved.getSize()));
	check(b.machine() != nullptr && b.machine()->id == "minimoog", "a session reopens with its machine");
	check(b.slot(0).getValue() == a.slot(0).getValue(), "with its values");
	check(differences(render(a, silence, notes()), render(b, silence, notes())) == 0, "and sounds the same");
	MinimoogProcessor::fixedSeeds(false);
}

void testEditor()
{
	std::printf("\nEditor\n");
	LemusProcessor p;
	std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
	auto *editor = dynamic_cast<LemusEditor *>(e.get());
	p.selectMachine("minimoog");
	pump();
	auto *inner = editor != nullptr ? editor->machineEditor() : nullptr;
	check(inner != nullptr, "picking the Minimoog shows its editor");
	if (inner != nullptr)
		check(editor->getWidth() == inner->getWidth() && editor->getHeight() == inner->getHeight() + LemusEditor::kBarHeight,
		      "sized to the machine's editor plus the bar");
}

// A file per place: the nameplate's three logo boxes in docs/panel.json, by their marks' ids.
void testArtworkPlaces()
{
	std::printf("\nArtwork places\n");
	const auto &spec = drivers::minimoog().artwork;
	const auto json = juce::JSON::parse(juce::String::fromUTF8(MinimoogPanel::panel_json, MinimoogPanel::panel_jsonSize));
	int logos = 0;
	bool same = spec.places.size() == 3 && spec.sharpPxPerMm == 7.2f && spec.plugin == "mo-mono-mmd";
	if (auto *elements = json["elements"].getArray())
		for (const auto &e : *elements)
			if (e["type"].toString() == "logo") {
				++logos;
				const auto mark = e["logo"].toString();
				const auto *bb = e["bbox"].getArray();
				const auto it = std::find_if(spec.places.begin(), spec.places.end(), [&](const ArtworkPlace &p) { return p.mark == mark; });
				same = same && bb != nullptr && bb->size() == 4 && it != spec.places.end() && it->label.isNotEmpty() &&
				       std::abs(it->width - (float(double((*bb)[2])) - float(double((*bb)[0])))) < 0.01f &&
				       std::abs(it->height - (float(double((*bb)[3])) - float(double((*bb)[1])))) < 0.01f;
			}
	check(same && logos == 3, "its three places are the panel's logo boxes");
	juce::StringArray names;
	for (const auto &place : spec.places)
		names.add(place.id);
	check(names.joinIntoString(" ") == "maker company name", "their files have plain names: maker, company, name");

	LemusProcessor p;
	p.selectMachine("minimoog");
	check(dynamic_cast<ArtworkUser *>(p.machineProcessor()) != nullptr, "the processor takes new artwork without a reload");
}

// Another plugin in the host can switch the process to a decimal-comma locale (de_DE): the
// netlists' numbers ("0.01u") read as C numbers all the same, so the Minimoog builds and plays as
// in C.
void testCommaLocale()
{
	std::printf("\nMinimoog in a decimal-comma locale\n");
	MinimoogProcessor::fixedSeeds(true); // (bit for bit between the two instances)
	const juce::AudioBuffer<float> silence(2, int(kRate * 1.5));
	auto play = [&] { return render(*drivers::minimoog().create({}), silence, notes()); };
	const auto plain = play();
	const std::string was = std::setlocale(LC_NUMERIC, nullptr);
	juce::String comma;
	for (const char *name : {"de_DE.UTF-8", "de_DE", "de-DE", "fr_FR.UTF-8", "fr_FR", "fr-FR"})
		if (std::setlocale(LC_NUMERIC, name) != nullptr && std::localeconv()->decimal_point[0] == ',') {
			comma = name;
			break;
		}
	if (comma.isEmpty()) {
		std::setlocale(LC_NUMERIC, was.c_str());
		MinimoogProcessor::fixedSeeds(false);
		std::printf("No decimal-comma locale here: skipped.\n");
		return;
	}
	juce::String error;
	juce::AudioBuffer<float> out;
	try {
		out = play();
	} catch (const std::exception &e) {
		error = e.what();
	}
	std::setlocale(LC_NUMERIC, was.c_str());
	MinimoogProcessor::fixedSeeds(false);
	check(error.isEmpty(), "with LC_NUMERIC " + comma + " it builds" + (error.isEmpty() ? "" : " (" + error + ")"));
	check(error.isEmpty() && peak(plain) > 0.01f && differences(out, plain) == 0, "and plays bit-identical to the C locale");
}

// The host's bypass, through the shell (LemusProcessor sends the note-offs; the machine's own
// processor is never asked): a note let go while the plugin is bypassed stops when it runs again,
// and a note played in that first block sounds.
void testBypass()
{
	std::printf("\nMinimoog through the host's bypass\n");
	auto play = [](bool bypass, bool release, bool playAfter) {
		LemusProcessor p;
		p.selectMachine("minimoog");
		p.setRateAndBufferSizeDetails(kRate, kBlock);
		p.prepareToPlay(kRate, kBlock);
		juce::AudioBuffer<float> buf(2, kBlock);
		juce::MidiBuffer midi;
		float last = 0;
		const int blocks = int(3.0 * kRate) / kBlock;
		for (int b = 0; b < blocks; ++b) {
			buf.clear();
			midi.clear();
			const double t = double(b) * kBlock / kRate;
			if (b == 0)
				midi.addEvent(juce::MidiMessage::noteOn(1, 48, juce::uint8(100)), 0);
			if (release && b == int(0.75 * kRate) / kBlock)
				midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
			if (playAfter && b == int(1.0 * kRate) / kBlock)
				midi.addEvent(juce::MidiMessage::noteOn(1, 55, juce::uint8(100)), 0);
			const juce::ScopedLock sl(p.getCallbackLock());
			if (bypass && t >= 0.5 && t < 1.0)
				p.processBlockBypassed(buf, midi);
			else
				p.processBlock(buf, midi);
			if (t >= 2.5)
				last = std::max(last, buf.getMagnitude(0, 0, kBlock));
		}
		p.releaseResources();
		return last;
	};
	const float held = play(false, false, false), let = play(true, true, false), again = play(true, true, true);
	std::printf("    peak after 2.5 s: held %.4f, let go while bypassed %.6f, played after %.4f\n", held, let, again);
	check(held > 0.01f && let < held * 0.01f, "a note let go while bypassed stops when the plugin runs again");
	check(again > held * 0.1f, "and a note played in that first block sounds");
}

} // namespace

LEMUS_HOST_TEST(minimoog)
{
	testCommaLocale();
	testSlots();
	testAudio();
	testArtworkPlaces();
	testState();
	testEditor();
	testBypass();
}
