// The 3630 through Lemus FX: its slots, audio bit-identical to the machine on its own, sessions,
// its editor inside the host's, and its artwork place.
#include "common.h"
#include "machines/drivers.h"
#include "a3630/plugin/HardwareView.h"
#include "a3630/plugin/PluginProcessor.h"

#include <A3630Panel.h>

namespace {

using namespace lemus;

void testSlots()
{
	std::printf("\n3630 in the slots\n");
	LemusProcessor p;
	HostSpy spy;
	p.addListener(&spy);
	check(p.selectMachine("a3630") && p.machine() != nullptr && p.machine()->id == "a3630", "loads a3630");
	check(!p.selectMachine("nonesuch"), "refuses an unknown machine");
	check(spy.infoChanges == 1, "tells the host the parameter names changed");

	auto *machine = p.machineProcessor();
	const auto &mp = machine->getParameters();
	bool same = true;
	for (int i = 0; i < mp.size(); ++i)
		same = same && p.slot(i).getName(64) == mp[i]->getName(64) && p.slot(i).getValue() == mp[i]->getValue() &&
		       p.slot(i).getDefaultValue() == mp[i]->getDefaultValue() && p.slot(i).getText(0.3f, 32) == mp[i]->getText(0.3f, 32);
	check(same, "slots 1-" + juce::String(mp.size()) + " show the machine's names, values, defaults and value text");
	check(p.slot(0).getName(64) == "A Threshold", "slot 1 is A Threshold");
	check(p.slot(mp.size()).getName(64) == "Slot " + juce::String(mp.size() + 1), "the next slot is unused");
	check(int(spy.changes.size()) == mp.size() && spy.gestureBegins == mp.size(), "announces each slot's value once");

	spy.changes.clear();
	p.slot(0).setValueNotifyingHost(0.8f); // as the host would
	check(std::abs(mp[0]->getValue() - 0.8f) < 1e-6f, "a host change reaches the machine");
	check(spy.changes.size() == 1 && spy.changes[0].index == 0, "and is reported once, not echoed back");

	spy.changes.clear();
	spy.gestureBegins = spy.gestureEnds = 0;
	mp[1]->beginChangeGesture(); // as the machine's editor would
	mp[1]->setValueNotifyingHost(0.25f);
	mp[1]->endChangeGesture();
	check(spy.changes.size() == 1 && spy.changes[0].index == 1 && spy.changes[0].value == 0.25f, "a machine change reaches the host");
	check(spy.gestureBegins == 1 && spy.gestureEnds == 1, "with its gesture");
	check(p.slot(1).getValue() == 0.25f, "and the slot reads it");
	p.removeListener(&spy);
}

void testAudio()
{
	std::printf("\n3630 audio, host against the machine alone\n");
	const auto in = testSignal(int(kRate * 3));
	const float settings[] = {0.3f, 0.7f, 0.6f};

	LemusProcessor p;
	p.selectMachine("a3630");
	for (int i = 0; i < 3; ++i)
		p.slot(i).setValueNotifyingHost(settings[i]);
	const auto viaHost = render(p, in);

	auto alone = lemus::drivers::a3630().create({});
	for (int i = 0; i < 3; ++i)
		alone->getParameters()[i]->setValueNotifyingHost(settings[i]);
	const auto direct = render(*alone, in);

	check(peak(direct) > 0.01f && differences(direct, in) > 0, "the machine alone processes the signal");
	check(differences(viaHost, direct) == 0, "Lemus FX output is bit-identical to the machine alone");
}

void testState()
{
	std::printf("\nSaved state\n");
	const auto in = testSignal(int(kRate));
	LemusProcessor a;
	a.selectMachine("a3630");
	a.slot(0).setValueNotifyingHost(0.9f);
	a.slot(2).setValueNotifyingHost(0.4f);
	juce::MemoryBlock saved;
	a.getStateInformation(saved);

	LemusProcessor b;
	b.setStateInformation(saved.getData(), int(saved.getSize()));
	check(b.machine() != nullptr && b.machine()->id == "a3630", "a session reopens with its machine");
	bool same = true;
	for (int i = 0; i < LemusProcessor::kSlots; ++i)
		same = same && a.slot(i).getValue() == b.slot(i).getValue() && a.slot(i).getName(64) == b.slot(i).getName(64);
	check(same, "with every slot's name and value");
	check(differences(render(a, in), render(b, in)) == 0, "and sounds the same");

	// Loading a session into a used instance replaces its settings.
	b.slot(0).setValueNotifyingHost(0.1f);
	b.setStateInformation(saved.getData(), int(saved.getSize()));
	check(b.slot(0).getValue() == a.slot(0).getValue(), "reloading a session restores its values");

	LemusProcessor empty;
	juce::MemoryBlock emptySaved;
	empty.getStateInformation(emptySaved);
	LemusProcessor c;
	c.setStateInformation(emptySaved.getData(), int(emptySaved.getSize()));
	check(c.machine() == nullptr, "an empty instance reopens empty");

	// A session from a build with a machine this one lacks keeps its data.
	juce::ValueTree foreign("LEMUS");
	foreign.setProperty("version", 1, nullptr);
	foreign.setProperty("machine", "nonesuch", nullptr);
	juce::MemoryBlock blob("abc123", 6);
	foreign.setProperty("state", blob, nullptr);
	juce::MemoryBlock foreignSaved;
	{
		juce::MemoryOutputStream out(foreignSaved, false);
		foreign.writeToStream(out);
	}
	LemusProcessor d;
	d.setStateInformation(foreignSaved.getData(), int(foreignSaved.getSize()));
	juce::MemoryBlock resaved;
	d.getStateInformation(resaved);
	const auto back = juce::ValueTree::readFromData(resaved.getData(), resaved.getSize());
	const auto *backBlob = back["state"].getBinaryData();
	check(d.machine() == nullptr && d.missingMachine() == "nonesuch", "an unknown machine leaves the instance empty");
	check(back["machine"].toString() == "nonesuch" && backBlob != nullptr && *backBlob == blob, "and its state survives a save");
}

void testEditor()
{
	std::printf("\nEditor\n");
	LemusProcessor p;
	std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
	auto *editor = dynamic_cast<LemusEditor *>(e.get());
	check(editor != nullptr && editor->machineEditor() == nullptr && editor->getWidth() == LemusEditor::kPickerWidth, "an empty instance shows the picker");

	p.selectMachine("a3630");
	pump();
	auto *inner = editor->machineEditor();
	check(inner != nullptr, "picking a machine shows its editor");
	if (inner == nullptr)
		return;
	check(editor->getWidth() == inner->getWidth() && editor->getHeight() == inner->getHeight() + LemusEditor::kBarHeight,
	      "sized to the machine's editor plus the bar (" + juce::String(editor->getWidth()) + " x " + juce::String(editor->getHeight()) +
	          ")");
	check(editor->isResizable() == inner->isResizable(), "resizable if the machine's editor is");

	inner->setSize(inner->getWidth() * 3 / 2, inner->getHeight() * 3 / 2); // its own corner, say
	check(editor->getWidth() == inner->getWidth() && editor->getHeight() == inner->getHeight() + LemusEditor::kBarHeight,
	      "follows the machine's editor when it resizes");

	auto bounds = juce::Rectangle<int>(0, 0, 1000, 300);
	editor->getConstrainer()->checkBounds(bounds, editor->getBounds(), {}, false, false, true, true);
	auto area = bounds.withTrimmedTop(LemusEditor::kBarHeight);
	auto expected = area;
	inner->getConstrainer()->checkBounds(expected, inner->getBounds(), {}, false, false, true, true);
	check(area == expected, "a host resize keeps the machine editor's limits and aspect ratio below the bar");
	e.reset();
}

juce::MemoryBlock pngOf(int w, int h)
{
	// A software image, its drawing finished before it is written (on Windows a native image can
	// be Direct2D, which draws when the Graphics ends).
	juce::Image image(juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
	{
		juce::Graphics g(image);
		g.setColour(juce::Colours::black);
		g.fillRect(juce::Rectangle<int>(w / 10, h / 10, w * 8 / 10, h * 8 / 10));
	}
	juce::MemoryOutputStream out;
	juce::PNGImageFormat().writeImageToStream(image, out);
	return out.getMemoryBlock();
}

// The maker's mark, drawn as it looks in the front's logo box (and on the rear), and the name: a file each.
void testArtwork()
{
	std::printf("\nArtwork place\n");
	const auto &spec = drivers::a3630().artwork;
	{
		const auto panel = juce::JSON::parse(juce::String::fromUTF8(A3630Panel::panel_json, A3630Panel::panel_jsonSize));
		auto is = [&](size_t i, const char *id, const char *key) {
			const auto box = panel[key]["box"];
			return spec.places[i].id == id && panel[key]["mark"].toString() == spec.places[i].mark &&
			       std::abs(spec.places[i].width - float(double(box[2]))) < 0.01f && std::abs(spec.places[i].height - float(double(box[3]))) < 0.01f;
		};
		check(spec.places.size() == 2 && is(0, "maker", "logo") && is(1, "name", "name") &&
		          std::abs(spec.sharpPxPerMm - 4 * a3630::HardwareView::kPxPerMm) < 0.001f,
		      "two places, maker and name, in the panel's boxes, sharp in the largest window on a Retina screen");
	}
	auto artOf = [](LemusProcessor &p) -> const Artwork & { return dynamic_cast<A3630Processor &>(*p.machineProcessor()).artwork(); };
	const RomFolder folder;
	LemusProcessor plain;
	check(plain.selectMachine("a3630") && artOf(plain).empty(), "without artwork the 3630 loads, with no marks");
	check(!folder.dir.getChildFile("artwork").exists() && !folder.dir.getChildFile("a3630.svg").exists(),
	      "and nothing is written into the ROM folder");

	folder.add("artwork/a3630/maker.png", pngOf(500, 90));
	folder.add("artwork/a3630/name.png", pngOf(1710, 100));
	check(romfolder::findAllArtwork(folder.dir, spec).places.size() == 2, "they are found in the ROM folder");
	LemusProcessor p;
	const bool loaded = p.selectMachine("a3630");
	check(loaded && artOf(p).marks().size() == 2 && artOf(p).find("maker") != nullptr && artOf(p).find("maker")->picture != nullptr &&
	          artOf(p).find("name") != nullptr && artOf(p).find("name")->picture != nullptr,
	      "each place takes its file from artwork/a3630/ in the ROM folder");

	// A3630_VIEW_PNG=out.png: the view, for a look.
	if (const auto out = juce::SystemStats::getEnvironmentVariable("A3630_VIEW_PNG", {}); out.isNotEmpty()) {
		auto &proc = dynamic_cast<A3630Processor &>(*p.machineProcessor());
		a3630::HardwareView view(proc);
		view.setBounds(0, 0, a3630::HardwareView::kWidth, a3630::HardwareView::kHeight);
		const auto img = view.createComponentSnapshot(view.getLocalBounds(), true, 2.0f);
		juce::File f(out);
		f.deleteFile();
		juce::FileOutputStream st(f);
		juce::PNGImageFormat().writeImageToStream(img, st);
	}
}

} // namespace

LEMUS_HOST_TEST(a3630)
{
	testSlots();
	testAudio();
	testState();
	testArtwork();
	testEditor();
}
