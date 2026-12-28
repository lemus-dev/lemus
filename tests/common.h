// Shared helpers for the headless host checks: each host's own (tests/<host>.cpp) and each
// machine's through its host (machines/<id>/tests/host.cpp). Inline, so every file of a test
// program shares one count of failures.
#pragma once

#include "host/Artwork.h"
#include "host/LemusEditor.h"
#include "host/LemusProcessor.h"
#include "host/Updates.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lemus::test {

inline int g_failures = 0;
inline juce::StringArray g_skipped; // the checks this run left out (skip)
inline bool g_noSkips = false;      // --no-skips: leaving one out is a failure, for a run that has the ROMs

inline void check(bool ok, const juce::String &what)
{
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
	// Flushed line by line: a test that crashes (on a Windows runner, where a pipe's output is
	// buffered) still shows how far it got.
	std::fflush(stdout);
	if (!ok)
		++g_failures;
}

// A check left out for want of something this run doesn't have: said here, and named in the last line.
inline void skip(const juce::String &what, const juce::String &why)
{
	if (g_noSkips)
		return check(false, what + ": skipped, " + why);
	std::printf("  (skipped: %s)\n", why.toRawUTF8());
	g_skipped.add(what);
}

constexpr double kRate = 48000.0;
constexpr int kBlock = 480;

// A riff on the low strings at about -12 dBFS, slightly different in each channel.
inline juce::AudioBuffer<float> testSignal(int samples)
{
	static const double notes[] = {82.41, 82.41, 98.0, 82.41, 110.0, 82.41, 123.47, 98.0};
	juce::AudioBuffer<float> b(2, samples);
	for (int i = 0; i < samples; ++i) {
		const double time = i / kRate, step = time / 0.25, t = (step - std::floor(step)) * 0.25;
		const double f = notes[int(step) % 8];
		double v = 0;
		for (int h = 1; h <= 6; ++h)
			v += std::sin(2 * juce::MathConstants<double>::pi * f * h * t) / (h * h);
		v *= 0.25 * std::exp(-t * 9);
		b.setSample(0, i, float(v));
		b.setSample(1, i, float(v * 0.9));
	}
	return b;
}

using MidiEvents = std::vector<std::pair<int, juce::MidiMessage>>; // sample position, message

inline juce::AudioBuffer<float> render(juce::AudioProcessor &p, const juce::AudioBuffer<float> &input, const MidiEvents &events = {})
{
	p.setRateAndBufferSizeDetails(kRate, kBlock);
	p.prepareToPlay(kRate, kBlock);
	juce::AudioBuffer<float> out(input);
	juce::MidiBuffer midi;
	for (int pos = 0; pos < out.getNumSamples(); pos += kBlock) {
		const int n = std::min(kBlock, out.getNumSamples() - pos);
		juce::AudioBuffer<float> view(out.getArrayOfWritePointers(), out.getNumChannels(), pos, n);
		for (const auto &[at, m] : events)
			if (at >= pos && at < pos + n)
				midi.addEvent(m, at - pos);
		const juce::ScopedLock sl(p.getCallbackLock());
		p.processBlock(view, midi);
		midi.clear();
	}
	p.releaseResources();
	return out;
}

inline int differences(const juce::AudioBuffer<float> &a, const juce::AudioBuffer<float> &b)
{
	if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
		return -1;
	int n = 0;
	for (int ch = 0; ch < a.getNumChannels(); ++ch)
		for (int i = 0; i < a.getNumSamples(); ++i)
			n += a.getSample(ch, i) != b.getSample(ch, i) ? 1 : 0;
	return n;
}

inline float peak(const juce::AudioBuffer<float> &b)
{
	return b.getMagnitude(0, b.getNumSamples());
}

// Records what the host would be told.
struct HostSpy final : juce::AudioProcessorListener {
	struct Change {
		int index;
		float value;
	};
	std::vector<Change> changes;
	int gestureBegins = 0, gestureEnds = 0, infoChanges = 0;

	void audioProcessorParameterChanged(juce::AudioProcessor *, int index, float v) override { changes.push_back({index, v}); }
	void audioProcessorChanged(juce::AudioProcessor *, const ChangeDetails &d) override { infoChanges += d.parameterInfoChanged ? 1 : 0; }
	void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor *, int) override { ++gestureBegins; }
	void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor *, int) override { ++gestureEnds; }
};

inline void pump(int ms = 100)
{
	juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);
}

inline void finish()
{
	juce::String last = g_failures == 0 ? "All checks passed" : juce::String(g_failures) + " checks failed";
	if (!g_skipped.isEmpty())
		last << ", " << g_skipped.size() << " skipped: " << g_skipped.joinIntoString("; ");
	std::printf("\n%s.\n", last.toRawUTF8());
}

// A ROM folder of our own, so the user's settings are never touched.
struct RomFolder {
	juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("lemustest-roms", "");
	RomFolder()
	{
		dir.createDirectory();
		lemus::romfolder::setOverride(dir);
	}
	~RomFolder()
	{
		lemus::romfolder::setOverride({});
		dir.deleteRecursively();
	}
	void add(const juce::String &path, const juce::MemoryBlock &data) const
	{
		auto f = dir.getChildFile(path);
		f.getParentDirectory().createDirectory();
		f.replaceWithData(data.getData(), data.getSize());
	}
	void clear() const
	{
		dir.deleteRecursively();
		dir.createDirectory();
	}
};

// What About says about the artwork, its paths with / on Windows too.
inline juce::String artworkNote(LemusProcessor &p) { return p.artworkNote().replaceCharacter('\\', '/'); }

// --snapshot <machine>|picker <png> [about|roms|state|prompt|service] [noroms|noart] [2x]: the machine's
// editor in Lemus (or the machine picker), with the private ROM folder (for a look at the panel with
// its ROMs and artwork pack), an empty one, or the machine's ROMs without its artwork pack (noart: the
// panel as users get it, for screenshots), with the About box, the ROMs pop-up (addrom: the same),
// the State pop-up, the first-start ROM prompt or the machine's SERVICE view open if asked, at twice
// the size if asked.
// LEMUS_SNAPSHOT_PARAMS sets machine parameters first: id=value pairs separated by commas, each
// value as the parameter shows it (mode=Pattern Write, tempo=120). LEMUS_SNAPSHOT_CLICKS clicks the
// editor before the shot: x,y points in the editor (at 1x) separated by semicolons, each with ",right"
// for a right-click (a held panel key, say). Returns the exit code.
inline juce::Button *findButton(juce::Component &c, const juce::String &text)
{
	if (auto *b = dynamic_cast<juce::Button *>(&c); b != nullptr && b->getButtonText().startsWith(text))
		return b;
	for (auto *child : c.getChildren())
		if (auto *b = findButton(*child, text))
			return b;
	return nullptr;
}

inline int snapshot(const juce::String &machine, const juce::String &png, const juce::String &open = {}, bool noRoms = false,
                    bool noArt = false, float scale = 1.0f)
{
	// LEMUS_SNAPSHOT_ROMS names the folder to use instead of a temporary one, so a screenshot can show
	// the real default path (run with HOME set to a scratch folder).
	const auto named = juce::SystemStats::getEnvironmentVariable("LEMUS_SNAPSHOT_ROMS", {});
	const auto empty = named.isNotEmpty() ? juce::File(named) : juce::File::createTempFile("lemus-roms");
	if (noRoms || noArt)
		empty.createDirectory();
	if (noArt) // the machine's ROMs, without its artwork pack
		for (const auto &f : juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms/" + machine).findChildFiles(juce::File::findFiles, true))
			if (!f.hasFileExtension("svg"))
				f.copyFileTo(empty.getChildFile(f.getFileName()));
	lemus::romfolder::setOverride(noRoms || noArt ? empty : juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	LemusProcessor p;
	if (machine != "picker" && !p.selectMachine(machine) && !noRoms) // without its required ROMs: the picker
		return 1;
	lemus::setRomPromptAnswered(machine, open != "prompt"); // kept in memory: the ROM folder is overridden
	for (const auto &pair : juce::StringArray::fromTokens(juce::SystemStats::getEnvironmentVariable("LEMUS_SNAPSHOT_PARAMS", {}), ",", "")) {
		const auto id = pair.upToFirstOccurrenceOf("=", false, false).trim();
		bool found = false;
		if (auto *m = p.machineProcessor())
			for (auto *param : m->getParameters())
				if (auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(param); ranged != nullptr && ranged->getParameterID() == id) {
					ranged->setValueNotifyingHost(ranged->getValueForText(pair.fromFirstOccurrenceOf("=", false, false).trim()));
					found = true;
				}
		if (!found) {
			std::fprintf(stderr, "LEMUS_SNAPSHOT_PARAMS: no parameter %s\n", id.toRawUTF8());
			return 1;
		}
	}
	std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
	pump(500);
	e->setVisible(true); // off screen, but found under a point
	for (const auto &click : juce::StringArray::fromTokens(juce::SystemStats::getEnvironmentVariable("LEMUS_SNAPSHOT_CLICKS", {}), ";", "")) {
		const auto parts = juce::StringArray::fromTokens(click, ",", "");
		const juce::Point<float> at(parts[0].getFloatValue(), parts[1].getFloatValue());
		auto *target = e->getComponentAt(at.toInt());
		if (target == nullptr)
			continue;
		const auto local = target->getLocalPoint(e.get(), at);
		const juce::ModifierKeys mods(parts[2].trim() == "right" ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier);
		const auto now = juce::Time::getCurrentTime();
		const juce::MouseEvent down(juce::Desktop::getInstance().getMainMouseSource(), local, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0,
		                            target, target, now, local, now, 1, false);
		target->mouseDown(down);
		target->mouseUp(down.withNewPosition(local));
		pump(50);
	}
	if (open == "about" || open == "addrom" || open == "roms" || open == "state" || open == "service") {
		auto *b = findButton(*e, open == "about" ? "About" : open == "state" ? "State" : open == "service" ? "SERVICE" : "ROMs");
		if (b == nullptr && (open == "roms" || open == "addrom"))
			b = findButton(*e, "Add "); // the ROMs pill while a ROM is missing
		if (b != nullptr)
			b->triggerClick();
		pump(50);

	}
	const auto image = e->createComponentSnapshot(e->getLocalBounds(), true, scale);
	const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(png);
	out.deleteFile();
	juce::FileOutputStream stream(out);
	const bool ok = juce::PNGImageFormat().writeImageToStream(image, stream);
	if (named.isEmpty())
		empty.deleteRecursively(); // never a folder it was given
	return ok ? 0 : 1;
}

// The reference artwork pack for a machine, from the private ROM folder (empty if it isn't there).
inline juce::MemoryBlock privatePack(const juce::String &machine)
{
	juce::MemoryBlock data;
	juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms/" + machine + "/" + machine + ".svg").loadFileAsData(data);
	return data;
}

// The driver names the machine's artwork pack, and the private pack, if there, holds the marks the
// panel looks for.
inline void checkPack(const lemus::MachineInfo &info, const juce::StringArray &marks)
{
	const auto &spec = info.artwork;
	check(spec.name == info.id + ".svg", info.id + ": the driver names its artwork pack " + info.id + ".svg");

	const auto data = privatePack(info.id);
	if (data.isEmpty()) {
		std::printf("      no %s in the private ROM folder: pack contents not checked\n", spec.name.toRawUTF8());
		return;
	}
	const auto artwork = lemus::Artwork::parse(&data);
	bool all = true;
	for (const auto &id : marks)
		all = all && artwork.find(id) != nullptr && !artwork.find(id)->outline.isEmpty();
	check(all && int(artwork.marks().size()) == marks.size(), info.id + ": it holds the marks " + marks.joinIntoString(", "));
}

// A file from the private ROM folder (empty if it isn't there), e.g. privateRom("tb303", "d650c-133.ic8").
inline juce::MemoryBlock privateRom(const juce::String &machine, const juce::String &file)
{
	juce::MemoryBlock data;
	juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms/" + machine + "/" + file).loadFileAsData(data);
	return data;
}

// --save-state <machine> <file>: a session state with the machine loaded, from the private ROM
// folder (for checking the built plugins). Returns the exit code.
inline int saveState(const juce::String &machine, const juce::String &file)
{
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	LemusProcessor p;
	juce::MemoryBlock state;
	if (p.selectMachine(machine))
		p.getStateInformation(state);
	lemus::romfolder::setOverride({});
	return state.getSize() > 0 && juce::File::getCurrentWorkingDirectory().getChildFile(file).replaceWithData(state.getData(), state.getSize()) ? 0 : 1;
}

// An open panel at rest draws nothing, or next to nothing. A panel that redraws itself whole on
// every timer tick, changed or not, takes a share of a core where drawing isn't done by the GPU
// (Linux, GitHub #9) and slows the host's own windows. Each machine whose ROMs are in the private
// ROM folder is powered on, run past its boot, and its editor opened with silence playing in time;
// over the next second the areas its repaints cover must add up to less than the whole editor once
// (a blinking cursor or LED that redraws itself alone is fine). Then, drawn only where it asks, it
// must still show what a note and moving every knob change.
//   lemustest_instrument --idle [ID...]   (lemustest_fx too) this check alone, for the machines named
struct RepaintSpy final : juce::CachedComponentImage {
	juce::Rectangle<int> whole;
	int64_t area = 0;
	int count = 0;
	juce::RectangleList<int> dirty; // asked for since the window last drew
	void paint(juce::Graphics &) override {}
	bool invalidateAll() override { return invalidate(whole); }
	bool invalidate(const juce::Rectangle<int> &r) override
	{
		const auto in = r.getIntersection(whole);
		if (in.isEmpty())
			return false;
		area += int64_t(in.getWidth()) * in.getHeight();
		++count;
		dirty.add(in);
		return false; // nothing on screen to pass it to
	}
	void releaseResources() override {}
};

// An open panel at rest draws nothing: its timer compares what it shows with the last tick and repaints only
// what changed, the whole panel only when all of it did (POWER, a boot, the ROMs). (al-fx-quad, al-fx-quadgt,
// al-drums-16/16b: a user's report of high CPU with the window open on Linux; al-fx-quad2, em-drums-12,
// se-mono-p1, ro-drums-909 and others after them.)
inline void checkIdlePanel(const lemus::MachineInfo &info)
{
	if (LemusProcessor::anyRequired(LemusProcessor::missingRoms(info))) {
		std::printf("      %s: its ROMs aren't in the private ROM folder: idle panel not checked\n", info.id.toRawUTF8());
		return;
	}
	lemus::setRomPromptAnswered(info.id, true); // kept in memory: the ROM folder is overridden
	LemusProcessor p;
	if (!p.selectMachine(info.id)) {
		check(false, info.id + ": loads, for the idle panel");
		return;
	}
	p.setRateAndBufferSizeDetails(kRate, kBlock);
	p.prepareToPlay(kRate, kBlock);
	juce::AudioBuffer<float> block(std::max({2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()}), kBlock);
	juce::MidiBuffer midi;
	auto play = [&](double seconds) {
		for (int i = 0; i < juce::roundToInt(seconds * kRate / kBlock); ++i) {
			block.clear();
			const juce::ScopedLock sl(p.getCallbackLock());
			p.processBlock(block, midi);
			midi.clear();
		}
	};
	p.setNonRealtime(true); // as an offline render: a firmware booting on its own thread is waited for
	play(4.0); // past its power-on and its firmware's boot (the TR-909 mutes for 2.5 s)
	p.setNonRealtime(false);
	{
		std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditorIfNeeded());
		juce::Component frame; // stands in for the window: every repaint inside the editor reaches it
		frame.setBounds(e->getLocalBounds());
		auto *spy = new RepaintSpy;
		spy->whole = frame.getLocalBounds();
		frame.setCachedComponentImage(spy); // owned by the frame
		frame.addAndMakeVisible(*e);
		frame.setVisible(true);
		// silence in time with the clock, the message loop running between blocks
		auto run = [&](double seconds) {
			const double end = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;
			while (juce::Time::getMillisecondCounterHiRes() < end) {
				play(kBlock / kRate);
				pump(int(1000.0 * kBlock / kRate));
			}
		};
		run(0.5); // its first frames
		spy->area = 0;
		spy->count = 0;
		const double t0 = juce::Time::getMillisecondCounterHiRes();
		run(1.0);
		const double seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
		const double share = double(spy->area) / double(std::max<int64_t>(1, int64_t(spy->whole.getWidth()) * spy->whole.getHeight())) / seconds;
		check(share < 1.0, info.id + ": its panel at rest redraws " + juce::String(spy->count / seconds, 1) + " times a second, " +
		                       juce::String(juce::roundToInt(100.0 * share)) + " % of the editor a second (under 100 %)");

		// And it still redraws what changes. The window here is an image: the editor drawn whole once,
		// then only the areas it asks for, as a host's window draws it. After notes and knob moves that
		// image must be the editor drawn whole now: a panel that redraws less than what moved leaves
		// stale pixels behind.
		auto drawWhole = [&] {
			juce::Image img(juce::Image::ARGB, frame.getWidth(), frame.getHeight(), true, juce::SoftwareImageType());
			juce::Graphics g(img);
			e->paintEntireComponent(g, true);
			return img;
		};
		juce::Image screen = drawWhole();
		spy->dirty.clear();
		juce::String staleWhere;
		auto stale = [&] {
			pump(100); // no blocks meanwhile: the panel's next frame sees what paint() reads now
			if (frame.getLocalBounds() != e->getBounds()) { // the editor changed size: start the window again
				frame.setBounds(e->getBounds().withZeroOrigin());
				spy->whole = frame.getLocalBounds();
				screen = drawWhole();
				spy->dirty.clear();
				return 0;
			}
			for (const auto &r : spy->dirty) {
				screen.clear(r);
				juce::Graphics g(screen);
				g.reduceClipRegion(r);
				e->paintEntireComponent(g, true);
			}
			spy->dirty.clear();
			const auto now = drawWhole();
			const juce::Image::BitmapData a(screen, juce::Image::BitmapData::readOnly), b(now, juce::Image::BitmapData::readOnly);
			// A pixel a level or two off isn't stale: where a repaint area's edge cuts an anti-aliased
			// edge, JUCE's software renderer draws it a level off from the whole editor's.
			auto off = [](juce::Colour p, juce::Colour q) {
				return std::max({std::abs(int(p.getRed()) - int(q.getRed())), std::abs(int(p.getGreen()) - int(q.getGreen())),
				                 std::abs(int(p.getBlue()) - int(q.getBlue())), std::abs(int(p.getAlpha()) - int(q.getAlpha()))}) > 2;
			};
			int n = 0;
			juce::Rectangle<int> box;
			for (int y = 0; y < now.getHeight(); ++y)
				for (int x = 0; x < now.getWidth(); ++x)
					if (off(a.getPixelColour(x, y), b.getPixelColour(x, y))) {
						box = n++ == 0 ? juce::Rectangle<int>(x, y, 1, 1) : box.getUnion({x, y, 1, 1});
					}
			if (n > 0 && staleWhere.isEmpty())
				staleWhere = " (first at " + box.toString() + ")";
			return n;
		};
		int stalePixels = stale();
		if (LemusProcessor::kInstrument) {
			midi.addEvent(juce::MidiMessage::noteOn(1, 48, uint8_t(100)), 0);
			run(0.4);
			stalePixels += stale();
			midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
			run(0.4);
			stalePixels += stale();
		}
		if (auto *m = p.machineProcessor()) { // every knob and switch moved at once, then back
			std::vector<float> was;
			for (auto *param : m->getParameters())
				was.push_back(param->getValue());
			for (auto *param : m->getParameters())
				param->setValueNotifyingHost(std::fmod(param->getValue() + 0.37f, 1.0f));
			run(0.4);
			stalePixels += stale();
			for (size_t i = 0; i < was.size(); ++i)
				m->getParameters()[int(i)]->setValueNotifyingHost(was[i]);
			run(0.4);
			stalePixels += stale();
		}
		check(stalePixels == 0, info.id + ": and redraws what notes and knob moves change (" + juce::String(stalePixels) +
		                            " stale pixels" + staleWhere + ")");
		frame.removeChildComponent(e.get());
	}
	p.releaseResources();
}

inline void testIdlePanels(const juce::StringArray &only = {}, const juce::File &restore = {})
{
	std::printf("\nIdle panels\n");
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	for (const auto &m : lemus::machines())
		if (only.isEmpty() || only.contains(m.id))
			checkIdlePanel(m);
	lemus::romfolder::setOverride(restore);
}

// Each machine's checks through its host register themselves (machines/<id>/tests/host.cpp):
//   LEMUS_HOST_TEST(tb303) { ... }
// and the host's test program runs them in machine order (runHostTests).
struct HostTest {
	const char *machine;
	void (*run)();
};
inline std::vector<HostTest> &hostTests()
{
	static std::vector<HostTest> tests;
	return tests;
}
struct HostTestRegistration {
	HostTestRegistration(const char *machine, void (*run)()) { hostTests().push_back({machine, run}); }
};
inline void runHostTests()
{
	auto tests = hostTests();
	std::sort(tests.begin(), tests.end(), [](const HostTest &a, const HostTest &b) { return juce::String(a.machine) < juce::String(b.machine); });
	for (const auto &t : tests)
		t.run();
}

} // namespace lemus::test

using namespace lemus::test;

#define LEMUS_HOST_TEST(machine)                                                                         \
	static void lemusHostTest_##machine();                                                               \
	static const lemus::test::HostTestRegistration lemusHostTestRegistration_##machine{#machine,        \
	                                                                                   lemusHostTest_##machine}; \
	static void lemusHostTest_##machine()
