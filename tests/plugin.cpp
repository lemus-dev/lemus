// Headless checks of a machine's own plugin (ro-mono-303): the host built with one machine
// (LEMUS_MACHINE), as it ships. The machine's own checks run through Lemus (lemustest_instrument,
// lemustest_fx); these check what is different here: the machine is there from the start, and a
// session can't swap it for another.
//   lemustest_<id>                                        run the checks
//   lemustest_<id> --snapshot <png> [about|roms|state|prompt|service] [noroms|noart] [2x]   the plugin's editor, as a PNG
#include "common.h"

namespace {

using namespace lemus;

const juce::String kId = LEMUS_MACHINE;
// A note goes in after a new instance's power-on: a machine may mute its outputs at first, as the
// TR-909 does (2.5 s), and its firmware may take a while to boot.
const int kAfterPowerOn = int(3.0 * kRate);

juce::MemoryBlock stateOf(juce::AudioProcessor &p)
{
	juce::MemoryBlock b;
	p.getStateInformation(b);
	return b;
}

void testMachine()
{
	std::printf("\n%s\n", JucePlugin_Name);
	check(machines().size() == 1 && machines().front().id == kId, "it has the " + kId + " alone");

	RomFolder empty;
	const auto *info = findMachine(kId);
	const bool needsRoms = LemusProcessor::anyRequired(LemusProcessor::missingRoms(*info));
	LemusProcessor p;
	check(p.getName() == JucePlugin_Name, juce::String("the host sees it as ") + JucePlugin_Name);
	if (needsRoms) {
		check(p.machine() == nullptr && p.missingMachine() == kId, "without its ROMs it waits for them, as the session's machine");
		std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
		check(e != nullptr && e->machineEditor() == nullptr, "and its editor shows the picker with it");
		return;
	}
	check(p.machine() != nullptr && p.machine()->id == kId, "a new instance has the " + kId + " loaded, with no ROM folder");
	check(!p.selectMachine("lemustest-other") && p.machine()->id == kId, "and can't load another machine");
	std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
	check(e != nullptr && e->machineEditor() != nullptr, "its editor is the machine's, under the bar: no picker");
	e.reset();

	if (LemusProcessor::kInstrument) {
		juce::AudioBuffer<float> silence(2, int(kAfterPowerOn + kRate));
		silence.clear();
		const auto out = render(p, silence, {{kAfterPowerOn, juce::MidiMessage::noteOn(1, 48, uint8_t(100))},
		                                     {kAfterPowerOn + int(kRate / 2), juce::MidiMessage::noteOff(1, 48)}});
		check(peak(out) > 0.01f, "it plays a note from MIDI");
	} else {
		const auto in = testSignal(int(kRate));
		check(peak(render(p, in)) > 0.01f, "it passes the test signal through its circuit");
	}
}

// The machine's other outputs (MachineInfo::outputs, a drum machine's individual outs): after the
// main one, named, off until the host turns them on. A host may turn them all on, stereo (Onyx
// does), and the machine then plays on the same layout.
void testOutputs()
{
	const auto &outs = findMachine(kId)->outputs;
	if (outs.empty())
		return;
	std::printf("\nOutputs\n");
	RomFolder empty;
	if (LemusProcessor::anyRequired(LemusProcessor::missingRoms(*findMachine(kId))))
		return;
	LemusProcessor p;
	bool named = p.getBusCount(false) == 1 + int(outs.size());
	for (int i = 0; named && i < int(outs.size()); ++i)
		named = p.getBus(false, 1 + i)->getName() == outs[size_t(i)] && !p.getBus(false, 1 + i)->isEnabled();
	check(named, "its " + juce::String(int(outs.size())) + " other outputs after the main one, named (" + outs.front() + " ...), off");
	auto layout = p.getBusesLayout();
	for (int b = 1; b < layout.outputBuses.size(); ++b)
		layout.outputBuses.getReference(b) = juce::AudioChannelSet::stereo();
	check(p.setBusesLayout(layout) && p.getTotalNumOutputChannels() == 2 * (1 + int(outs.size())), "a host can turn them all on, stereo");
	juce::AudioBuffer<float> silence(p.getTotalNumOutputChannels(), int(kAfterPowerOn + kRate));
	silence.clear();
	const auto out = render(p, silence, {{kAfterPowerOn, juce::MidiMessage::noteOn(1, 48, uint8_t(100))},
	                                     {kAfterPowerOn + int(kRate / 2), juce::MidiMessage::noteOff(1, 48)}});
	check(p.machineProcessor()->getBusesLayout() == p.getBusesLayout() && peak(out) > 0.01f, "the machine takes that layout, and plays a note on it");
}

void testSessions()
{
	std::printf("\nSessions\n");
	RomFolder empty;
	if (LemusProcessor::anyRequired(LemusProcessor::missingRoms(*findMachine(kId))))
		return;
	LemusProcessor a;
	auto &knob = a.slot(0);
	knob.setValueNotifyingHost(knob.getValue() < 0.5f ? 0.8f : 0.2f);
	const float set = knob.getValue();
	const auto saved = stateOf(a);
	const auto tree = juce::ValueTree::readFromData(saved.getData(), saved.getSize());
	check(tree.hasType("LEMUS") && tree["machine"].toString() == kId, "a session saves the machine as Lemus does, so either opens it");

	LemusProcessor b;
	b.setStateInformation(saved.getData(), int(saved.getSize()));
	check(b.machine() != nullptr && b.machine()->id == kId && b.slot(0).getValue() == set, "a saved session loads back, its settings with it");

	juce::ValueTree other("LEMUS");
	other.setProperty("version", 1, nullptr);
	other.setProperty("machine", "lemustest-other", nullptr);
	other.setProperty("state", juce::var(juce::MemoryBlock("x", 1)), nullptr);
	juce::MemoryOutputStream out;
	other.writeToStream(out);
	b.setStateInformation(out.getData(), int(out.getDataSize()));
	check(b.machine() != nullptr && b.machine()->id == kId && b.slot(0).getValue() == set, "another machine's session leaves it as it was");

	// The bar's State pop-up: the same bytes in a file, which the standalone app's Options menu
	// saves and loads too.
	juce::TemporaryFile file;
	check(a.saveStateTo(file.getFile()).isEmpty() && file.getFile().loadFileAsString().length() > 0, "it saves its state to a file");
	juce::MemoryBlock written;
	file.getFile().loadFileAsData(written);
	check(written == saved, "the session's bytes, as the standalone app saves them");
	LemusProcessor c;
	check(c.loadStateFrom(file.getFile()).isEmpty() && c.slot(0).getValue() == set, "and a new instance loads the file, its settings with it");
	juce::TemporaryFile otherFile;
	otherFile.getFile().replaceWithData(out.getData(), out.getDataSize());
	const auto otherError = c.loadStateFrom(otherFile.getFile());
	check(otherError.contains("lemustest-other") && c.machine()->id == kId && c.slot(0).getValue() == set,
	      "another machine's file is refused (\"" + otherError + "\"), leaving it as it was");
	juce::TemporaryFile junk;
	junk.getFile().replaceWithText("not a state");
	check(c.loadStateFrom(junk.getFile()).isNotEmpty() && c.slot(0).getValue() == set, "and so is a file that isn't a state");

	// The State pop-up's Reset: the machine as a new instance starts.
	LemusProcessor fresh;
	check(c.resetMachine() && c.machine()->id == kId && c.slot(0).getValue() == fresh.slot(0).getValue() && stateOf(c) == stateOf(fresh),
	      "Reset makes it a new instance: the same machine, its state as a new one's");
}

// The ROM prompt's words (host/LemusEditor.cpp), in one pattern on every machine: for each optional
// image, what it holds and where ("The sequencer program, in the CPU's 2 KB mask ROM (IC8). Roland's
// copyrighted work, not included: Lemus uses your own dump."), then what the machine keeps and
// loses without it, each line "Label: fact" ("Sound: the same as with the ROM", "Sync: none").
void testRomTexts()
{
	std::printf("\nThe ROM prompt's words\n");
	for (const auto &r : findMachine(kId)->roms) {
		if (!r.optional)
			continue;
		if (r.extra) { // no prompt and no mode (RomSpec::extra): what it is and what the machine does without it
			check(r.what.isNotEmpty() && r.without.isNotEmpty() && r.mode.isEmpty(), r.name + ": an extra: what it is and what the machine does without it");
			continue;
		}
		check(r.what.isNotEmpty() && r.mode.isNotEmpty() && r.without.isNotEmpty(), r.name + ": its name, its mode and what it lacks, for the bar");
		check(r.about.contains("(IC") && r.about.endsWith(" not included: Lemus uses your own dump."),
		      r.name + ": what it holds and where (\"" + r.about + "\")");
		bool lines = !r.modeHas.isEmpty() && !r.modeLacks.isEmpty();
		for (const auto &l : r.modeHas)
			lines = lines && l.indexOf(": ") > 0;
		for (const auto &l : r.modeLacks)
			lines = lines && l.indexOf(": ") > 0;
		check(lines, r.name + ": what the machine keeps and loses without it, each a \"Label: fact\" line");
	}
}

juce::CallOutBox *findCallOut(juce::Component &c)
{
	if (auto *box = dynamic_cast<juce::CallOutBox *>(&c))
		return box;
	for (auto *child : c.getChildren())
		if (auto *box = findCallOut(*child))
			return box;
	return nullptr;
}

// Logic and GarageBand send an instrument about 420 bytes of tuning SysEx at every Play (a master
// fine tuning and a MIDI tuning dump, universal real time). A firmware fed host MIDI through a UART
// at MIDI speed takes 0.32 ms a byte, so unless SysEx not for the machine is dropped first the
// first notes come about 130 ms late (RULES.md; the TR-909's forum t/67, ob-poly-1000 before
// release). Two fresh instances from the private ROM folder, rendered offline: a note alone, and the
// same note just after such a dump; the note may not move by 5 ms.
void testSysExAtPlay()
{
	if (!LemusProcessor::kInstrument)
		return; // an effect has no note to time
	std::printf("\nA host's SysEx at Play\n");
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	lemus::setRomPromptAnswered(kId, true); // kept in memory: the ROM folder is overridden
	auto onset = [](bool sysex, int channel) {
		LemusProcessor p;
		if (p.machine() == nullptr)
			return -2;
		p.setNonRealtime(true); // as a bounce: a firmware booting on its own thread is waited for
		MidiEvents ev;
		if (sysex) {
			std::vector<uint8_t> dump(418, 0x10);
			dump[0] = 0x7f, dump[1] = 0x7f, dump[2] = 0x08; // all devices, MIDI tuning standard
			ev.push_back({kAfterPowerOn, juce::MidiMessage::createSysExMessage(dump.data(), int(dump.size()))});
		}
		ev.push_back({kAfterPowerOn, juce::MidiMessage::noteOn(channel, 48, uint8_t(100))});
		ev.push_back({kAfterPowerOn + int(kRate / 2), juce::MidiMessage::noteOff(channel, 48)});
		juce::AudioBuffer<float> silence(2, int(kAfterPowerOn + kRate));
		silence.clear();
		const auto out = render(p, silence, ev);
		float top = 0;
		for (int c = 0; c < out.getNumChannels(); ++c)
			top = std::max(top, out.getMagnitude(c, kAfterPowerOn, out.getNumSamples() - kAfterPowerOn));
		if (top < 0.01f)
			return -1;
		for (int i = kAfterPowerOn; i < out.getNumSamples(); ++i)
			for (int c = 0; c < out.getNumChannels(); ++c)
				if (std::fabs(out.getSample(c, i)) > 0.1f * top)
					return i - kAfterPowerOn;
		return -1;
	};
	// channel 1, or 10 for a machine that listens there only as it ships (the TR-707: OMNI off)
	int channel = 1;
	int plain = onset(false, channel);
	if (plain == -2) {
		std::printf("  (skipped: no ROMs for %s in the private folder)\n", kId.toRawUTF8());
		return;
	}
	if (plain == -1) {
		channel = 10;
		plain = onset(false, channel);
	}
	const int after = onset(true, channel);
	const auto ms = [](int n) { return n < 0 ? juce::String("none") : juce::String(n * 1000.0 / kRate, 1) + " ms"; };
	check(plain >= 0 && after >= 0 && std::abs(after - plain) < int(0.005 * kRate),
	      "a 420-byte tuning SysEx just before a note doesn't delay it (note 48, channel " + juce::String(channel) + ": " + ms(plain) +
	          ", after the SysEx " + ms(after) + ")");
}

// Some hosts call a plugin only while they play, or not while it's silent. With its window open the
// machine then runs in the plugin itself (LemusProcessor::runIdle), so the panel still works; with
// the window closed, in an offline render, or while the host calls, it doesn't.
void testHostStopped()
{
	std::printf("\nThe host stops calling\n");
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	LemusProcessor p;
	if (p.machine() == nullptr) {
		std::printf("  (skipped: no ROMs for %s in the private folder)\n", kId.toRawUTF8());
		return;
	}
	p.setRateAndBufferSizeDetails(kRate, 512);
	p.prepareToPlay(kRate, 512);
	pump(1300);
	check(!p.idling(), "with the window closed the machine doesn't run");
	std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
	pump(300);
	check(p.idling(), "with the window open it runs without the host");
	juce::AudioBuffer<float> buf(juce::jmax(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 512);
	juce::MidiBuffer midi;
	bool ran = false;
	for (int i = 0; i < 50; ++i) {
		buf.clear();
		midi.clear();
		p.processBlock(buf, midi);
		pump(10);
		ran = ran || (i > 10 && p.idling());
	}
	check(!ran, "the host calls again: only the host runs it");
	p.setNonRealtime(true);
	pump(1500);
	check(!p.idling(), "a gap in an offline render isn't filled");
	p.setNonRealtime(false);
	pump(300);
	check(p.idling(), "back in real time, it is");
	p.releaseResources();
	pump(300);
	check(p.idling(), "and after the host releases it");
	e.reset();
	check(!p.idling(), "the window closes: it stops");
}

// The host closes the window with a call-out open (About, State, ROMs or Artwork) the way JUCE's AU wrapper
// does: its holder deletes every component still in it, the editor and anything else. A call-out
// launched into that window with launchAsynchronously is a member of its callback, not a heap object
// of its own, and deleting it aborted Logic's plugin process (a user's crash reports, al-fx-quadgt 0.1.2).
void testCloseWithCallOut()
{
	std::printf("\nThe window closes with a call-out open\n");
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	lemus::setRomPromptAnswered(kId, true); // kept in memory: the ROM folder is overridden
	LemusProcessor p;
	if (p.machine() == nullptr) {
		std::printf("  (skipped: no ROMs for %s in the private folder)\n", kId.toRawUTF8());
		return;
	}
	for (const juce::String pill : {"About", "State", "ROMs"}) {
		juce::Component window; // the wrapper's holder (JuceAU::EditorCompHolder)
		auto *e = p.createEditorIfNeeded();
		window.setSize(e->getWidth(), e->getHeight());
		window.addAndMakeVisible(e);
		auto *b = findButton(*e, pill);
		if (b == nullptr && pill == "ROMs")
			b = findButton(*e, "Add "); // the ROMs pill while a ROM is missing
		if (b == nullptr && pill == "ROMs")
			b = findButton(*e, "Artwork"); // the same pill on a machine that takes no ROM
		if (b == nullptr) {
			check(false, pill + ": the bar has the pill");
			continue;
		}
		b->triggerClick();
		pump(50);
		check(findCallOut(window) != nullptr, pill + ": its call-out is open");
		p.editorBeingDeleted(e);
		window.deleteAllChildren();
		pump(300);
		check(findCallOut(window) == nullptr && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0,
		      pill + ": the window closes with it open, and nothing is left modal");
	}
	std::unique_ptr<LemusEditor> e(dynamic_cast<LemusEditor *>(p.createEditorIfNeeded()));
	check(e != nullptr && e->machineEditor() != nullptr && dynamic_cast<juce::GenericAudioProcessorEditor *>(e->machineEditor()) == nullptr,
	      "and the window opens again with the machine's own editor");
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	if (argc >= 3 && juce::String(argv[1]) == "--snapshot") {
		juce::StringArray opts;
		for (int i = 3; i < argc; ++i)
			opts.add(argv[i]);
		return snapshot(kId, argv[2], opts.contains("about") ? "about" : opts.contains("addrom") ? "addrom" : opts.contains("roms") ? "roms" : opts.contains("state") ? "state" : opts.contains("prompt") ? "prompt" : opts.contains("service") ? "service" : "",
		                opts.contains("noroms"), opts.contains("noart"), opts.contains("2x") ? 2.0f : 1.0f);
	}
	testMachine();
	testRomTexts();
	testOutputs();
	testSessions();
	testSysExAtPlay();      // it and the next two point the ROM folder at the private one
	testHostStopped();
	testCloseWithCallOut(); // last: it points the ROM folder at the private one
	finish();
	return g_failures == 0 ? 0 : 1;
}
