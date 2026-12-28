// The TR-606 through Lemus: its ROM found in the ROM folder (loose, renamed, in MAME's zip; a bad
// dump refused), voice mode without it, its slots, MIDI and audio bit-identical to the machine on
// its own, sessions saved with and without the ROM, its artwork places, and its editor inside the
// host's. The ROM comes from the private folder; without it these checks are skipped.
#include "common.h"
#include "machines/drivers.h"
#include "tr606/plugin/HardwareView.h"
#include "tr606/plugin/PluginProcessor.h"

#include <clocale>
#include <string>

namespace {

using namespace lemus;

juce::MemoryBlock g_rom;

TR606Processor *tr606Of(LemusProcessor &p) { return dynamic_cast<TR606Processor *>(p.machineProcessor()); }
bool romLoaded(LemusProcessor &p) { return tr606Of(p) != nullptr && tr606Of(p)->romLoaded(); }

// Pattern 1 of group I in the firmware's own format (docs/firmware.md): BD on the beats, SD on 5 and
// 13, CH on every other step, 16 steps at scale 1.
std::vector<uint8_t> patternRam()
{
	std::vector<uint8_t> ram(tr606::Machine::kRamNibbles, 0);
	for (int s = 0; s < 16; ++s) {
		ram[size_t(s)] = uint8_t((s % 4 == 0 ? 4 : 0) | (s == 4 || s == 12 ? 2 : 0)); // IC7, PE2 low: AC BD SD LT
		ram[size_t(512 + s)] = uint8_t(s % 2 == 0 ? 1 : 0);                            // IC7, PE2 high: HT CY OH CH
	}
	ram[size_t(1024 + 0x00e)] = 5;  // IC8: the pattern's scale
	ram[size_t(1024 + 0x00f)] = 15; // and its last step
	return ram;
}

void testRom()
{
	std::printf("\nTR-606 ROM\n");
	const auto &spec = drivers::tr606().roms[0];
	check(sha1Hex(g_rom.getData(), g_rom.getSize()) == spec.sha1 && crc32Hex(g_rom.getData(), g_rom.getSize()) == spec.crc32,
	      "the private ROM matches MAME's tr606 set (SHA1 " + spec.sha1.substring(0, 8) + ", CRC " + spec.crc32 + ")");
}

void testRomFolder()
{
	std::printf("\nROM folder\n");
	const RomFolder folder;
	const auto &tr606 = drivers::tr606();
	const auto missing = LemusProcessor::missingRoms(tr606);
	check(missing.size() == 1 && missing[0].name == "d650c-128.ic4" && missing[0].optional,
	      "an empty folder: the TR-606 lacks d650c-128.ic4, which is optional");
	LemusProcessor p;
	check(p.selectMachine("tr606") && p.machine()->id == "tr606" && !romLoaded(p), "and loads without it, in voice mode");
	check(p.romNote() == "Without d650c-128.ic4: voices only, played from MIDI, no sequencer.", "the About box says what it lacks");
	check(p.romsWithout().size() == 1 && p.romsWithout()[0].mode == "Voice mode" && p.romsWithout()[0].what == "CPU ROM",
	      "the bar shows voice mode and offers to add the CPU ROM");
	p.machineProcessor()->getParameters()[2]->setValueNotifyingHost(0.123f);
	folder.add("dumps/606 cpu.bin", g_rom);
	check(LemusProcessor::missingRoms(tr606).empty(), "found under another name, in a subfolder");
	check(p.reloadWithRoms() && romLoaded(p) && p.romsWithout().empty() && p.romNote().isEmpty(),
	      "a rescan with it there reloads the 606 with its CPU, in place");
	check(std::abs(p.machineProcessor()->getParameters()[2]->getValue() - 0.123f) < 1e-3, "and keeps the session's settings");

	folder.clear();
	{
		juce::ZipFile::Builder zip;
		zip.addEntry(new juce::MemoryInputStream(g_rom, false), 9, "d650c-128.ic4", juce::Time::getCurrentTime());
		juce::FileOutputStream out(folder.dir.getChildFile("tr606.zip"));
		zip.writeToStream(out, nullptr);
	}
	check(LemusProcessor::missingRoms(tr606).empty(), "found inside MAME's tr606.zip");

	folder.clear();
	juce::MemoryBlock bad(g_rom);
	static_cast<uint8_t *>(bad.getData())[100] ^= 0x01;
	folder.add("d650c-128.ic4", bad);
	check(LemusProcessor::missingRoms(tr606).size() == 1, "a bad dump of the right size and name is refused");
}

void testThroughHost()
{
	std::printf("\nTR-606 through the host\n");
	const RomFolder folder;
	folder.add("d650c-128.ic4", g_rom);

	LemusProcessor p;
	HostSpy spy;
	p.addListener(&spy);
	check(p.selectMachine("tr606") && p.machine()->id == "tr606", "loads tr606 with its ROM in the folder");
	check(spy.infoChanges == 1, "tells the host the parameter names changed");
	const auto &mp = p.machineProcessor()->getParameters();
	check(mp.size() <= LemusProcessor::kSlots && p.slot(0).getName(64) == "Accent" && p.slot(1).getName(64) == "Bass Drum",
	      "slots 1-" + juce::String(mp.size()) + " are the 606's controls, from Accent on");
	p.removeListener(&spy);

	// A beat from MIDI: kick, snare, hats, an accent; from 0.1 s, after the CPU's first 4 ms at
	// power-on (it walks PE through d, f and e, the CH and OH lines high, as it starts).
	const int len = int(kRate * 2.5);
	MidiEvents beat;
	const int notes[] = {36, 42, 38, 42, 36, 46, 38, 42};
	for (int i = 0; i < 8; ++i)
		beat.push_back({int(kRate * 0.1) + i * int(kRate * 0.25), juce::MidiMessage::noteOn(1, notes[i], juce::uint8(i == 0 ? 127 : 90))});
	const float settings[] = {0.9f, 0.8f, 0.4f, 0.6f};
	for (int i = 0; i < 4; ++i)
		p.slot(i).setValueNotifyingHost(settings[i]);
	juce::AudioBuffer<float> in(2, len);
	in.clear();
	const auto viaHost = render(p, in, beat);

	RomSet roms;
	roms.add("d650c-128.ic4", g_rom);
	auto alone = drivers::tr606().create(roms);
	for (int i = 0; i < 4; ++i)
		alone->getParameters()[i]->setValueNotifyingHost(settings[i]);
	const auto direct = render(*alone, in, beat);
	check(peak(direct) > 0.02f, "the machine alone plays the beat (peak " + juce::String(peak(direct), 2) + ")");
	check(differences(viaHost, direct) == 0, "Lemus output is bit-identical to the machine alone");

	// A session saved with the ROM and a pattern in its RAM, reopened without the ROM (voice mode),
	// saved, then reopened with the ROM again.
	auto sameSlots = [&p](LemusProcessor &q) {
		bool same = true;
		for (int i = 0; i < LemusProcessor::kSlots; ++i)
			same = same && q.slot(i).getValue() == p.slot(i).getValue();
		return same;
	};
	tr606Of(p)->setRam(patternRam());
	juce::MemoryBlock saved;
	p.getStateInformation(saved);
	folder.clear();
	LemusProcessor q;
	q.setStateInformation(saved.getData(), int(saved.getSize()));
	check(q.machine() != nullptr && q.machine()->id == "tr606" && q.missingMachine().isEmpty() && !romLoaded(q),
	      "reopened without the ROM: the 606 in voice mode");
	check(sameSlots(q), "with the session's settings");
	{
		// Voice mode holds the lines a stopped CPU leaves (PE = PF = 0xC): the same beat, to rounding
		const auto voiceMode = render(q, in, beat);
		float worst = 0;
		for (int ch = 0; ch < voiceMode.getNumChannels(); ++ch)
			for (int i = 0; i < voiceMode.getNumSamples(); ++i)
				worst = std::max(worst, std::abs(voiceMode.getSample(ch, i) - viaHost.getSample(ch, i)));
		check(worst < 1e-6f, "and the beat sounds the same (largest difference " + juce::String(20 * std::log10(worst + 1e-12f), 1) + " dBFS)");
	}
	check(tr606Of(q)->ram() == patternRam(), "its patterns are kept");
	juce::MemoryBlock resaved;
	q.getStateInformation(resaved);
	folder.add("d650c-128.ic4", g_rom);
	LemusProcessor r;
	r.setStateInformation(resaved.getData(), int(resaved.getSize()));
	check(romLoaded(r) && sameSlots(r) && tr606Of(r)->ram() == patternRam(),
	      "saved in voice mode and reopened with the ROM: the full 606, with its settings and patterns");
}

juce::MemoryBlock block(const juce::String &s)
{
	return juce::MemoryBlock(s.toRawUTF8(), s.getNumBytesAsUTF8());
}

// A PNG of w x h pixels, transparent but for an opaque `fill` rectangle (none: all opaque, no alpha).
juce::MemoryBlock pngOf(int w, int h, juce::Rectangle<int> fill)
{
	juce::Image image(fill.isEmpty() ? juce::Image::RGB : juce::Image::ARGB, w, h, true);
	{ // drawn once the Graphics goes: on Windows not before
		juce::Graphics g(image);
		g.setColour(juce::Colours::red);
		g.fillRect(fill.isEmpty() ? image.getBounds() : fill);
	}
	juce::MemoryOutputStream out;
	juce::PNGImageFormat().writeImageToStream(image, out);
	return out.getMemoryBlock();
}

const Artwork &artworkOf(LemusProcessor &p) { return tr606Of(p)->artwork(); }

int pictureOf(LemusProcessor &p, const char *id)
{
	const auto *m = artworkOf(p).find(id);
	return m == nullptr || m->picture == nullptr ? 0 : m->picture->isSvg() ? 1 : 2;
}

void testArtworkPlaces()
{
	std::printf("\nArtwork places\n");
	const auto &spec = drivers::tr606().artwork;
	{
		bool same = spec.places.size() == 4;
		int logos = 0;
		for (const auto &e : tr606::HardwareView::elements())
			if (e.type == "logo") {
				++logos;
				const auto id = e.v["logo"].toString();
				const auto it = std::find_if(spec.places.begin(), spec.places.end(), [&](const ArtworkPlace &q) { return q.id == id; });
				same = same && it != spec.places.end() && std::abs(it->width - e.box.getWidth()) < 0.01f &&
				       std::abs(it->height - e.box.getHeight()) < 0.01f && it->label.isNotEmpty();
			}
		check(same && logos == 4, "its four places are the panel's logo boxes");
		juce::StringArray names;
		for (const auto &place : spec.places)
			names.add(place.id);
		check(names.joinIntoString(" ") == "maker name model tagline", "their files have plain names: maker, name, model, tagline");
	}
	const juce::String svg = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="210mm" height="297mm" viewBox="0 0 210 297">
<g transform="translate(20,30)"><rect x="10" y="20" width="100" height="14" fill="#c00000"/></g>
</svg>)svg";
	const RomFolder folder;
	folder.add("d650c-128.ic4", g_rom);
	LemusProcessor plain;
	check(plain.selectMachine("tr606") && artworkOf(plain).empty() && plain.artworkNote().startsWith("No artwork"),
	      "without artwork the 606 loads with no marks, and the About box says where they come from");
	check(!folder.dir.getChildFile("artwork").exists() && !folder.dir.getChildFile("tr606.svg").exists(), "and nothing is written into the ROM folder");
	folder.add("artwork/tr606/maker.svg", block(svg));
	folder.add("artwork/tr606/Name.PNG", pngOf(200, 60, {20, 10, 160, 40}));
	LemusProcessor p;
	p.selectMachine("tr606");
	check(pictureOf(p, "roland") == 1 && pictureOf(p, "drumatix") == 2 && artworkOf(p).marks().size() == 2,
	      "each place takes its own file from artwork/tr606/ in the ROM folder (SVG or PNG, any case of name)");
	folder.clear();
	folder.add("d650c-128.ic4", g_rom);
	folder.add("ro-drums-606-model.png", pngOf(120, 30, {}));
	LemusProcessor named;
	named.selectMachine("tr606");
	check(pictureOf(named, "tr606") == 2, "or a file named after the plugin, anywhere in the ROM folder");
}

void testEditor()
{
	std::printf("\nEditor\n");
	const RomFolder folder;
	folder.add("d650c-128.ic4", g_rom);
	LemusProcessor p;
	p.selectMachine("tr606");
	std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
	auto *editor = dynamic_cast<LemusEditor *>(e.get());
	auto *inner = editor != nullptr ? editor->machineEditor() : nullptr;
	check(inner != nullptr && editor->getWidth() == inner->getWidth() && editor->getHeight() == inner->getHeight() + LemusEditor::kBarHeight,
	      "with the 606 loaded, its editor shows below the bar");
	e.reset();
}

// Another plugin in the host can switch the process to a decimal-comma locale (de_DE): the
// netlists' numbers ("0.01u") read as C numbers all the same, so the 606 builds and plays as in C.
// In voice mode, so it runs without the ROM.
void testCommaLocale()
{
	std::printf("\nTR-606 in a decimal-comma locale\n");
	MidiEvents beat;
	const int notes[] = {36, 38, 42, 46};
	for (int i = 0; i < 4; ++i)
		beat.push_back({int(kRate * 0.1) + i * int(kRate * 0.25), juce::MidiMessage::noteOn(1, notes[i], juce::uint8(i == 0 ? 120 : 80))});
	juce::AudioBuffer<float> in(2, int(kRate * 1.5));
	in.clear();
	auto play = [&] { return render(*drivers::tr606().create({}), in, beat); };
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
	check(error.isEmpty(), "with LC_NUMERIC " + comma + " it builds" + (error.isEmpty() ? "" : " (" + error + ")"));
	check(error.isEmpty() && peak(plain) > 0.02f && differences(out, plain) == 0, "and plays bit-identical to the C locale");
}

} // namespace

LEMUS_HOST_TEST(tr606)
{
	testCommaLocale();
	g_rom = privateRom("tr606", "d650c-128.ic4");
	if (g_rom.isEmpty()) {
		std::printf("\nNo TR-606 ROM in the private folder: TR-606 checks skipped.\n");
		return;
	}
	testRom();
	testRomFolder();
	testThroughHost();
	testArtworkPlaces();
	testEditor();
}
