// xpanderplugintest: the Xpander's processor headless. The first start (memory reset and TUNE ALL,
// cached), MIDI notes in tune, the panel (a press reaches the firmware), POWER (a power cycle timed
// against the firmware's start; a load warm), the session state.
// Needs the ROMs from the private folder. --site <dir> writes the website's panel picture. --panel <dir> also opens the editor, presses a key through
// it, and writes PNGs of it (1x, 2x, the rear, the key list) to <dir>.
#include "HardwareView.h"
#include "PluginProcessor.h"

#include "host/WarmFolder.h"
#include "xpander/core/warm.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <thread>

namespace {
int g_fails = 0;
void check(bool ok, const juce::String &what)
{
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
	g_fails += !ok;
}

juce::MemoryBlock rom(const char *name)
{
	juce::MemoryBlock mb;
	juce::File(XPANDER_ROM_DIR).getChildFile(name).loadFileAsData(mb);
	return mb;
}

constexpr double kRate = 48000;
constexpr int kBlock = 256;

struct Rig {
	juce::MemoryBlock r[6] = {rom("exp1.2-0.u8"), rom("exp1.2-1.u7"), rom("exp1.2-2.u6"), rom("exp1.2-3.u5"), rom("ca1.4-0.u912"), rom("ca1.4-1.u914")};
	juce::MemoryBlock bank; // the factory patches
	std::unique_ptr<XpanderProcessor> p;
	explicit Rig(bool patches = false)
	{
		if (patches)
			bank = rom("FACTORY1.SYX");
		p = std::make_unique<XpanderProcessor>(std::vector<const juce::MemoryBlock *>{&r[0], &r[1], &r[2], &r[3]},
		                                       std::vector<const juce::MemoryBlock *>{&r[4], &r[5]}, lemus::Artwork{},
		                                       bank.getSize() > 0 ? &bank : nullptr);
		p->setRateAndBufferSizeDetails(kRate, kBlock);
		p->prepareToPlay(kRate, kBlock);
	}
	// Runs `seconds`, MIDI at the start; returns L + R (the pan law keeps it the same for every voice).
	std::vector<float> run(double seconds, std::vector<juce::MidiMessage> midiAtStart = {})
	{
		std::vector<float> out;
		juce::AudioBuffer<float> buf(2, kBlock);
		const int blocks = int(seconds * kRate / kBlock);
		for (int b = 0; b < blocks; ++b) {
			juce::MidiBuffer midi;
			if (b == 0)
				for (const auto &m : midiAtStart)
					midi.addEvent(m, 0);
			buf.clear();
			p->processBlock(buf, midi);
			for (int i = 0; i < kBlock; ++i)
				out.push_back(buf.getSample(0, i) + buf.getSample(1, i));
		}
		return out;
	}
};

// The fundamental by counting upward zero crossings of a low-passed copy over the middle half.
double pitch(const std::vector<float> &x)
{
	std::vector<double> y(x.size());
	double s = 0, s2 = 0;
	for (size_t i = 0; i < x.size(); ++i) {
		s += (x[i] - s) * 0.05;
		s2 += (s - s2) * 0.05;
		y[i] = s2;
	}
	double mean = 0;
	for (size_t i = x.size() / 4; i < 3 * x.size() / 4; ++i)
		mean += y[i];
	mean /= double(x.size() / 2);
	double first = -1, last = -1;
	int n = 0;
	for (size_t i = x.size() / 4 + 1; i < 3 * x.size() / 4; ++i)
		if (y[i - 1] < mean && y[i] >= mean) {
			const double t = double(i - 1) + (mean - y[i - 1]) / (y[i] - y[i - 1]);
			if (first < 0)
				first = t;
			last = t;
			++n;
		}
	return n > 1 ? kRate * (n - 1) / (last - first) : 0;
}

// The first start's tuning kept in a folder of the run's own, never the user's; empty() has the next instance do its own.
struct WarmScratch {
	juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("xpanderplugintest-warm", "");
	WarmScratch() { lemus::warmFolderOverride() = dir; }
	~WarmScratch()
	{
		lemus::warmFolderOverride() = juce::File();
		empty();
	}
	void empty() { dir.deleteRecursively(); }
};

// A C4's peak, once the first start is through.
float notePeak(Rig &r)
{
	r.p->waitForWarmUp();
	r.run(0.3);
	const auto on = r.run(0.5, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
	r.run(0.2, {juce::MidiMessage::noteOff(1, 60)});
	float top = 0;
	for (const float v : on)
		top = std::max(top, std::fabs(v));
	return top;
}

juce::MemoryBlock withMemory(const juce::MemoryBlock &state, const std::vector<uint8_t> &ram)
{
	const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	xml->setAttribute("ram", juce::MemoryBlock(ram.data(), ram.size()).toBase64Encoding());
	juce::MemoryBlock out;
	juce::AudioProcessor::copyXmlToBinary(*xml, out);
	return out;
}

std::vector<uint8_t> memoryIn(const juce::MemoryBlock &state)
{
	juce::MemoryBlock ram;
	if (const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize())))
		ram.fromBase64Encoding(xml->getStringAttribute("ram"));
	const auto *p = static_cast<const uint8_t *>(ram.getData());
	return {p, p + ram.getSize()};
}

// A session saved while the first start still runs opens as a new unit, not on the memory from before it, which plays
// nothing, nor on the one of a session loaded before it; so does one from a version that saved that memory.
void testSavedInFirstStart(WarmScratch &scratch)
{
	std::printf("Saved in the first start\n");
	scratch.empty();
	juce::MemoryBlock now, before;
	std::vector<uint8_t> memory, users;
	float want = 0;
	auto load = [](Rig &r, const juce::MemoryBlock &state) { r.p->setStateInformation(state.getData(), int(state.getSize())); };
	{
		Rig a;
		a.run(1.0);
		a.p->getStateInformation(now);
		memory = a.p->ram();
		before = withMemory(now, memory);
		check(a.p->warmingUp() && xpander::neverStarted(memory), "1 s into the first start: saved, the tuning still running");
		load(a, now);
		check(a.p->warmingUp() && a.p->ram() == memory, "opened there and then, the tuning goes on, not over again");
		want = notePeak(a);
		users = a.p->ram();
		check(want > 0.001f && !xpander::neverStarted(a.p->ram()), "it plays once that is through (peak " + juce::String(want, 4) + ")");
	}
	auto opens = [&](const juce::MemoryBlock &state, const char *what) {
		Rig b;
		load(b, state);
		const float got = notePeak(b);
		check(got > 0.5f * want, juce::String(what) + " plays (peak " + juce::String(got, 4) + ")");
	};
	opens(now, "that session");
	opens(before, "one from an older version, that memory in it,");
	scratch.empty();
	opens(before, "and on a computer that has yet to do its first start: it");
	// a patch stored in such a memory is the user's: it opens as it is
	memory[0x0105] = 0x55;
	{
		Rig c;
		load(c, withMemory(now, memory));
		check(c.p->ram()[0x0105] == 0x55, "with a patch stored in that memory it is kept");
	}
	// loaded over one with the user's patches, in the same instance (a DAW's undo, a preset), and that one again
	users[0x0105] = 0x55;
	const auto session = withMemory(now, users);
	auto over = [&](const juce::MemoryBlock &state, const char *what) {
		Rig d;
		load(d, session); // (stops a first start of its own)
		d.run(0.1);
		check(!d.p->warmingUp() && d.p->ram()[0x0105] == 0x55, "a session with the user's patches, and over it");
		load(d, state);
		const float got = notePeak(d);
		juce::MemoryBlock again;
		d.p->getStateInformation(again);
		const auto saved = memoryIn(again);
		check(got > 0.5f * want && saved.size() == users.size() && saved[0x0105] == 0,
		      juce::String(what) + ": it plays (peak " + juce::String(got, 4) + "), and is saved " + (saved.size() == users.size() && saved[0x0105] == 0 ? "without them" : "with them"));
		load(d, session);
		check(!d.p->warmingUp() && d.p->ram()[0x0105] == 0x55, "the first one again, with them");
	};
	over(now, "one saved in the first start");
	over(before, "one from an older version");
	// the DAW at another rate: as ready for the first note there
	double at48 = 0;
	for (const double rate : {48000.0, 96000.0, 192000.0}) {
		Rig e;
		e.p->setRateAndBufferSizeDetails(rate, kBlock);
		e.p->prepareToPlay(rate, kBlock);
		load(e, session);
		e.run(0.2);
		load(e, now);
		float got = 0;
		for (const float v : e.run(0.3 * rate / kRate, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))}))
			got = std::max(got, std::fabs(v));
		at48 = rate == 48000 ? got : at48;
		check(got > 0.001 && got > 0.5 * at48, "opened over another at " + juce::String(rate, 0) + " Hz, it plays from the first note (peak " + juce::String(got, 4) + ")");
	}
	scratch.empty();
	over(now, "one saved in the first start, no tuning kept");
	// two sessions loaded at once, from two threads: one after the other (each started a thread: std::terminate)
	scratch.empty();
	{
		Rig f;
		std::atomic<int> ready{0};
		const auto loads = [&](int odd) {
			++ready;
			while (ready < 2) {
			}
			for (int k = 0; k < 12; ++k)
				load(f, k % 3 == odd ? session : now);
		};
		std::thread one(loads, 0), two(loads, 1);
		one.join();
		two.join();
		load(f, now);
		const float got = notePeak(f);
		check(got > 0.5f * want, "after sessions loaded from two threads at once it plays (peak " + juce::String(got, 4) + ")");
	}
}

// POWER pressed over and over as the first start ends: the tuned memory stays. (POWER on copies the memory and builds a
// unit on it, and the tuning could end in between: its unit was replaced by the one from before it.) The first
// instance does the tuning, the others wait for it and take its result.
void testPowerAsItEnds(WarmScratch &scratch)
{
	scratch.empty();
	std::vector<std::unique_ptr<Rig>> rigs;
	for (int k = 0; k < 8; ++k)
		rigs.push_back(std::make_unique<Rig>());
	rigs[0]->p->waitForWarmUp();
	std::vector<std::thread> hands;
	for (size_t k = 1; k < rigs.size(); ++k)
		hands.emplace_back([&p = *rigs[k]->p] {
			while (p.warmingUp()) {
				p.setPowered(false);
				p.setPowered(true);
			}
		});
	for (auto &h : hands)
		h.join();
	int lost = 0;
	for (const auto &r : rigs)
		lost += xpander::neverStarted(r->p->ram()) ? 1 : 0;
	check(lost == 0, "POWER pressed as the first start ends: " + juce::String(lost) + " of 7 left on the memory from before it");
}

bool blank(const std::string &t) { return t.find_first_not_of(' ') == std::string::npos; }

// This thread's CPU time: a block's own work, whatever else the machine runs.
double threadSeconds()
{
#if defined(_WIN32)
	return 1e-3 * juce::Time::getMillisecondCounterHiRes(); // (Windows counts it too coarsely: the time that passed)
#else
	timespec ts{};
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
	return double(ts.tv_sec) + 1e-9 * double(ts.tv_nsec);
#endif
}

// POWER on, then the firmware's start in real time, as the audio thread runs it, a block at a time
// for 4 s, with a C4 coming in every 0.25 s (held about 0.2 s) all along: when a display first
// shows something, when VFD1 first shows `patch`, when a note is first heard (over -60 dBFS) and
// the output's peak before that, and the slowest block's CPU time against its time.
struct PowerOn {
	double shown = -1, patch = -1, sound = -1; // seconds after POWER on
	float peak = 0;                            // the output's, before a note is heard
	double worst = 0;                          // the slowest block's CPU time, a share of its time
};
PowerOn powerOn(Rig &rig, const char *patch)
{
	PowerOn r;
	rig.p->setPowered(true);
	const double block = double(kBlock) / kRate;
	const int every = int(0.25 / block), held = int(0.2 / block);
	for (int b = 0; b < int(4.0 / block); ++b) {
		std::vector<juce::MidiMessage> midi;
		if (b % every == 0)
			midi.push_back(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)));
		else if (b % every == held)
			midi.push_back(juce::MidiMessage::noteOff(1, 60));
		const double t0 = threadSeconds();
		const auto out = rig.run(block, midi);
		r.worst = std::max(r.worst, (threadSeconds() - t0) / block);
		const double t = (b + 1) * block;
		float pk = 0;
		for (auto v : out)
			pk = std::max(pk, std::fabs(v));
		if (r.sound < 0 && pk > 0.001f)
			r.sound = t;
		if (r.sound < 0)
			r.peak = std::max(r.peak, pk);
		if (r.shown < 0 && !(blank(rig.p->displayText(0)) && blank(rig.p->displayText(1)) && blank(rig.p->displayText(2))))
			r.shown = t;
		if (r.patch < 0 && rig.p->displayText(0).find(patch) != std::string::npos)
			r.patch = t;
	}
	rig.run(0.3, {juce::MidiMessage::noteOff(1, 60)});
	return r;
}

// The editor: it opens at its size, a click on TUNE PAGE reaches the firmware, and its pictures.
void testPanel(Rig &rig, const juce::File &dir)
{
	std::printf("Panel\n");
	std::unique_ptr<juce::AudioProcessorEditor> ed(rig.p->createEditor());
	auto *view = ed != nullptr ? dynamic_cast<xpander::HardwareView *>(ed->getChildComponent(0)) : nullptr;
	check(ed != nullptr && view != nullptr && ed->getWidth() == xpander::HardwareView::kWidth && ed->getHeight() == xpander::HardwareView::kHeight,
	      "the editor opens at " + juce::String(xpander::HardwareView::kWidth) + " x " + juce::String(xpander::HardwareView::kHeight));
	if (view == nullptr)
		return;
	check(view->buttonCount() == 59, "it has the 59 keys (" + juce::String(view->buttonCount()) + ")");
	view->pressForTests("btn_tune", true);
	rig.run(0.1);
	view->timerCallbackForTests();
	view->pressForTests("btn_tune", false);
	rig.run(0.3);
	check(rig.p->displayText(0).find("TUNE") != std::string::npos, "TUNE PAGE pressed through the view opens the tune page");
	// Encoder 2 (DETUNE on the VCO1 page): five detents of a quick drag all count.
	view->pressForTests("btn_vco1", true);
	rig.run(0.1);
	view->pressForTests("btn_vco1", false);
	rig.run(0.3);
	auto detune = [&] { return juce::String(rig.p->displayText(2)).substring(8, 14).removeCharacters("+").trim().getIntValue(); };
	const int before = detune();
	auto turn = [&](int detents) {
		view->turnForTests(1, detents);
		for (int n = 0; n < std::abs(detents) + 2; ++n) {
			rig.run(0.02); // the view's pacer
			view->drainForTests();
		}
		rig.run(0.3);
	};
	turn(5);
	const int up = detune();
	turn(-5);
	check(up == before + 5 && detune() == before, "five detents of encoder 2 move DETUNE by five and back (" + juce::String(before) + ", " + juce::String(up) + ", " + juce::String(detune()) + ")");
	view->pressForTests("btn_vco1", true); // held for the picture
	rig.run(0.2);
	view->timerCallbackForTests();
	std::printf("     VFD1 %s\n     VFD2 %s\n     VFD3 %s\n", rig.p->displayText(0).c_str(), rig.p->displayText(1).c_str(), rig.p->displayText(2).c_str());

	dir.createDirectory();
	auto shoot = [&](const char *name, float scale) {
		const auto t0 = juce::Time::getMillisecondCounterHiRes();
		const auto image = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
		const auto t1 = juce::Time::getMillisecondCounterHiRes();
		ed->createComponentSnapshot(ed->getLocalBounds(), true, scale); // the panel image is cached now
		const auto t2 = juce::Time::getMillisecondCounterHiRes();
		const auto file = dir.getChildFile(name);
		file.deleteFile();
		juce::FileOutputStream out(file);
		const bool ok = out.openedOk() && juce::PNGImageFormat().writeImageToStream(image, out);
		check(ok, juce::String(name) + ": first paint " + juce::String(t1 - t0, 0) + " ms, then " + juce::String(t2 - t1, 1) + " ms a frame");
	};
	shoot("xpander-panel-1x.png", 1.0f);
	shoot("xpander-panel-2x.png", 2.0f);
	view->pressForTests("btn_vco1", false);
	rig.run(0.2);
	view->showRear(true);
	shoot("xpander-rear-1x.png", 1.0f);
	shoot("xpander-rear-2x.png", 2.0f);
	view->showRear(false);
	view->showHelp(true);
	shoot("xpander-keys-1x.png", 1.0f);
	view->showHelp(false);

	// The artwork places, filled from a pack of plain boxes where the marks go (Lemus ships none).
	const juce::String pack = "<svg xmlns=\"http://www.w3.org/2000/svg\">"
	                          "<rect id=\"oberheim\" x=\"54.65\" y=\"242.05\" width=\"59.2\" height=\"10.5\"/>"
	                          "<rect id=\"xpander\" x=\"54.55\" y=\"254.55\" width=\"78.8\" height=\"20.3\"/></svg>";
	const juce::MemoryBlock packData(pack.toRawUTF8(), pack.getNumBytesAsUTF8());
	rig.p->setArtwork(lemus::Artwork::parse(&packData));
	ed.reset(rig.p->createEditor());
	view = dynamic_cast<xpander::HardwareView *>(ed->getChildComponent(0));
	shoot("xpander-places-1x.png", 1.0f);
	view->showRear(true);
	shoot("xpander-places-rear-1x.png", 1.0f);
	ed.reset();
	rig.p->setArtwork({});
}

} // namespace

// --state RAM OUT: a plugin state (as Lemus saves it, for lemus-render and Lemus AB scenes) holding
// a battery RAM written by xpanderrender's saveram: a unit set up on its panel.
int makeState(const char *ramPath, const char *outPath)
{
	juce::MemoryBlock ram;
	if (!juce::File(ramPath).loadFileAsData(ram) || ram.getSize() != size_t(xpander::MainBoard::kRamSize)) {
		std::fprintf(stderr, "can't read a %d-byte RAM from %s\n", xpander::MainBoard::kRamSize, ramPath);
		return 1;
	}
	Rig rig;
	auto state = rig.p->params().copyState();
	state.setProperty("model", XpanderProcessor::kModelVersion, nullptr);
	state.setProperty("protect", false, nullptr);
	state.setProperty("power", true, nullptr);
	state.setProperty("ram", ram.toBase64Encoding(), nullptr);
	juce::MemoryBlock inner;
	if (auto xml = state.createXml())
		juce::AudioProcessor::copyXmlToBinary(*xml, inner);
	// Lemus's own wrapper (host/LemusProcessor.cpp): the machine and its state.
	juce::ValueTree outer("LEMUS");
	outer.setProperty("version", 1, nullptr);
	outer.setProperty("savedBy", "xpanderplugintest", nullptr);
	outer.setProperty("machine", "xpander", nullptr);
	outer.setProperty("state", inner, nullptr);
	juce::MemoryBlock out;
	juce::MemoryOutputStream stream(out, false);
	outer.writeToStream(stream);
	stream.flush();
	return juce::File(outPath).replaceWithData(out.getData(), out.getSize()) ? 0 : 1;
}

// --site DIR: the website's picture, with the factory patches (FACTORY1.SYX) and patch 23 on the
// display, the VCO1 page held; the brand places blank as Lemus ships them.
static int sitePicture(const juce::File &dir)
{
	Rig rig(true);
	if (!rig.p->factoryPatches()) {
		std::printf("no FACTORY1.SYX in the ROM folder\n");
		return 1;
	}
	rig.p->waitForWarmUp();
	rig.run(0.3);
	for (int digit : {2, 3}) { // the keypad: 2, 3 (switches_0 bits 2, 3)
		rig.p->setSwitch(0, digit, true);
		rig.run(0.1);
		rig.p->setSwitch(0, digit, false);
		rig.run(0.4);
	}
	std::unique_ptr<juce::AudioProcessorEditor> ed(rig.p->createEditor());
	auto *view = ed != nullptr ? dynamic_cast<xpander::HardwareView *>(ed->getChildComponent(0)) : nullptr;
	if (view == nullptr)
		return 1;
	view->pressForTests("btn_vco1", true);
	rig.run(0.3);
	view->timerCallbackForTests();
	std::printf("VFD1 %s\nVFD2 %s\nVFD3 %s\n", rig.p->displayText(0).c_str(), rig.p->displayText(1).c_str(), rig.p->displayText(2).c_str());
	dir.createDirectory();
	for (float scale : {1.0f, 2.0f}) {
		const auto image = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
		const auto file = dir.getChildFile("xpander-site-" + juce::String(int(scale)) + "x.png");
		file.deleteFile();
		juce::FileOutputStream out(file);
		if (!out.openedOk() || !juce::PNGImageFormat().writeImageToStream(image, out))
			return 1;
	}
	return 0;
}

// The level standard (RULES.md): the default patch's (factory patch 00) C4 E4 G4 C5 at velocity 100 is about -18 dBFS RMS
// over its first second.
void testLevel()
{
	if (rom("FACTORY1.SYX").getSize() > 0) {
		Rig r(true); // patch 00, as most of the factory patches
		r.p->waitForWarmUp();
		r.run(0.3);
		double sum = 0;
		constexpr int kChords = 6;
		for (int k = 0; k < kChords; ++k) { // the oscillators run free: the mean of a few
			std::vector<juce::MidiMessage> on, off;
			for (int n : {60, 64, 67, 72}) {
				on.push_back(juce::MidiMessage::noteOn(1, n, juce::uint8(100)));
				off.push_back(juce::MidiMessage::noteOff(1, n));
			}
			juce::AudioBuffer<float> buf(2, kBlock);
			double s[2] = {};
			int count = 0;
			for (int b = 0; b < int(kRate / kBlock); ++b) {
				juce::MidiBuffer midi;
				if (b == 0)
					for (const auto &m : on)
						midi.addEvent(m, 0);
				buf.clear();
				r.p->processBlock(buf, midi);
				for (int ch = 0; ch < 2; ++ch)
					for (int i = 0; i < kBlock; ++i)
						s[ch] += double(buf.getSample(ch, i)) * buf.getSample(ch, i);
				count += kBlock;
			}
			sum += 10 * std::log10(std::max(s[0], s[1]) / count);
			r.run(2.5, off);
		}
		const double db = sum / kChords;
		check(std::fabs(db + 18) < 1, "factory patch 00's chord is at " + juce::String(db, 2) + " dBFS RMS");
	}
	// a session saved with model 1 keeps model 1's level, and is model 1 when saved again
	juce::MemoryBlock now, old;
	{
		auto p = std::make_unique<Rig>();
		p->p->waitForWarmUp();
		p->p->getStateInformation(now);
	}
	auto xml = juce::AudioProcessor::getXmlFromBinary(now.getData(), int(now.getSize()));
	check(xml != nullptr && xml->getIntAttribute("model") == 2, "a new instance is saved as model 2");
	xml->setAttribute("model", 1);
	juce::AudioProcessor::copyXmlToBinary(*xml, old);
	auto play = [&](const juce::MemoryBlock &state, int &savedAs) {
		auto p = std::make_unique<Rig>();
		p->p->waitForWarmUp();
		p->p->setStateInformation(state.getData(), int(state.getSize()));
		p->run(0.3);
		const auto out = p->run(1.0, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
		juce::MemoryBlock again;
		p->p->getStateInformation(again);
		const auto x = juce::AudioProcessor::getXmlFromBinary(again.getData(), int(again.getSize()));
		savedAs = x != nullptr ? x->getIntAttribute("model") : 0;
		return out;
	};
	int newModel = 0, oldModel = 0;
	const auto a = play(now, newModel), b = play(old, oldModel);
	const float gain = juce::Decibels::decibelsToGain(float(XpanderProcessor::kLevelDb));
	float diff = 0, top = 0;
	for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
		diff = std::max(diff, std::fabs(a[i] - gain * b[i]));
		top = std::max(top, std::fabs(a[i]));
	}
	check(top > 0.01f && diff <= top * 1e-5f, "a model 1 session plays " + juce::String(XpanderProcessor::kLevelDb, 2) + " dB under a new one, the same otherwise");
	check(newModel == 2 && oldModel == 1, "and each is saved again as what it was");
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	if (argc == 4 && std::strcmp(argv[1], "--state") == 0)
		return makeState(argv[2], argv[3]);
	if (argc == 3 && std::strcmp(argv[1], "--site") == 0)
		return sitePicture(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));
	WarmScratch scratch;
	testSavedInFirstStart(scratch);
	testPowerAsItEnds(scratch);
	Rig rig;
	check(rig.p->romsLoaded(), "the six ROMs load");
	const bool fresh = rig.p->warmingUp();
	std::printf("     %s\n", fresh ? "first start: the unit resets and tunes itself (cached afterwards)" : "factory state from the cache");
	rig.p->waitForWarmUp();
	rig.run(0.2);
	std::printf("     VFD3 %s\n", rig.p->displayText(2).c_str());
	check(rig.p->displayText(0).find("BERHEIM") != std::string::npos, "it starts on the single patch page: " + juce::String(rig.p->displayText(0)));

	const auto c4 = rig.run(1.0, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
	rig.run(1.0, {juce::MidiMessage::noteOff(1, 60)});
	float pk = 0;
	for (auto v : c4)
		pk = std::max(pk, std::fabs(v));
	check(pk > 0.001f, "MIDI C4 sounds (peak " + juce::String(20 * std::log10(std::max(pk, 1e-9f)), 1) + " dBFS)");
	const double f = pitch(c4);
	const double cents = 1200 * std::log2(f / 261.6256);
	check(std::fabs(cents) < 10, "C4 in tune after the factory tune: " + juce::String(f, 2) + " Hz (" + juce::String(cents, 1) + " cents)");

	// Sleep: after the release, every voice settles and the outputs are exact zeros; a note wakes it.
	const auto tail = rig.run(2.0);
	bool zeros = true;
	for (size_t i = tail.size() - size_t(0.5 * kRate); i < tail.size(); ++i)
		zeros = zeros && tail[i] == 0.0f;
	check(rig.p->asleep() && zeros, "released, it sleeps: exact zeros");
	const auto again = rig.run(1.0, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
	rig.run(1.0, {juce::MidiMessage::noteOff(1, 60)});
	check(!rig.p->asleep() || std::fabs(1200 * std::log2(pitch(again) / 261.6256)) < 10, "a note wakes it, in tune");
	float pk2 = 0;
	for (auto v : again)
		pk2 = std::max(pk2, std::fabs(v));
	// The next voice plays it: the voices' levels differ by up to 0.83 dB (machine.cpp kVoiceLevelDb).
	check(std::fabs(20 * std::log10(pk2 / pk)) < 1.3, "and as loud as before, within the voices' spread (" + juce::String(20 * std::log10(pk2 / pk), 2) + " dB)");

	// A bank of 100 single patch dumps' worth of Oberheim's SysEx, 399 bytes each, 39,900 bytes (as
	// FACTORY1.SYX, docs/sources.md: the biggest dump in hand), under opcode 7F, which the firmware
	// has no use for. Every byte goes on the line, so a note sent after it sounds once the cable has
	// carried it all, about 12.8 s later. A note alone first, for its own latency.
	{
		auto onset = [](const std::vector<juce::MidiMessage> &before, double seconds) {
			Rig u;
			u.p->waitForWarmUp();
			u.run(0.3);
			auto ev = before;
			ev.push_back(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)));
			const auto a = u.run(seconds, ev);
			size_t at = 0;
			while (at < a.size() && std::fabs(a[at]) <= 0.001f)
				++at;
			return double(at) / kRate;
		};
		std::vector<juce::MidiMessage> bank;
		int bytes = 0;
		for (int n = 0; n < 100; ++n) {
			std::vector<uint8_t> d(397, 0x00);
			d[0] = 0x10, d[1] = 0x02, d[2] = 0x7f, d[4] = uint8_t(n);
			bank.push_back(juce::MidiMessage::createSysExMessage(d.data(), int(d.size())));
			bytes += bank.back().getRawDataSize();
		}
		const double plain = onset({}, 1.0), sec = onset(bank, 15.0), expect = bytes * 10 / 31250.0 + plain;
		check(bytes == 39900 && std::fabs(sec - expect) < 0.5, "a note after a bank's worth (" + juce::String(bytes) + " bytes) of Oberheim SysEx isn't lost: it sounds once the SysEx is through, "
		                                                           + juce::String(sec, 3) + " s in (the cable's time and the note's own: " + juce::String(expect, 3) + " s)");
	}

	// TUNE on the panel: the firmware answers with its page.
	rig.p->setSwitch(1, 6, true);
	rig.run(0.1);
	rig.p->setSwitch(1, 6, false);
	rig.run(0.3);
	check(rig.p->displayText(0).find("TUNE") != std::string::npos, "TUNE on the panel opens the tune page");
	// Out again with VCO1 (SINGLE would start a patch number).
	rig.p->setSwitch(3, 6, true);
	rig.run(0.1);
	rig.p->setSwitch(3, 6, false);
	rig.run(0.3);

	// POWER: off is silent and dark. On, the firmware starts again from the battery RAM in real time,
	// as on the unit (a plugin load is warm instead): the displays blank through its start, then the
	// patch page; silent through the start, though notes come in all along; then it plays, in tune.
	rig.p->setPowered(false);
	const auto off = rig.run(0.5, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
	rig.run(0.1, {juce::MidiMessage::noteOff(1, 60)});
	bool offSilent = true;
	for (auto v : off)
		offSilent = offSilent && v == 0.0f;
	check(offSilent && blank(rig.p->displayText(0)) && blank(rig.p->displayText(2)), "POWER off: silent, the displays dark");
	const auto on = powerOn(rig, "BERHEIM");
	std::printf("     after POWER on: a note first heard %.3f s, a display lit %.3f s, the patch page %.3f s; before the note the output %s; the slowest block %.0f %% of its time\n",
	            on.sound, on.shown, on.patch, on.peak == 0.0f ? "is exact zeros" : ("peaks at " + juce::String(20 * std::log10(on.peak), 1) + " dBFS").toRawUTF8(), 100 * on.worst);
	check(on.shown > 1.0 && on.patch >= on.shown && on.patch < 3.0, "POWER on boots in real time: the displays blank through the firmware's start, then the patch page");
	check(on.sound > 1.0 && on.peak == 0.0f && std::fabs(on.sound - on.shown) < 0.1,
	      "silent through the start (exact zeros), though notes come in all along; the first heard as the displays light");
	{
		const auto c4on = rig.run(1.0, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
		rig.run(1.0, {juce::MidiMessage::noteOff(1, 60)});
		const double c = 1200 * std::log2(pitch(c4on) / 261.6256);
		check(std::fabs(c) < 10 && rig.p->displayText(0).find("BERHEIM") != std::string::npos, "then C4 in tune, from the tune in the battery RAM (" + juce::String(c, 1) + " cents)");
	}
	// CLEAR held through POWER on: the firmware's software reset asks first (service manual p. 36,
	// research.md); NO starts the unit as it was.
	rig.p->setPowered(false);
	rig.run(0.1);
	rig.p->setSwitch(6, 5, true);
	rig.p->setPowered(true);
	rig.run(1.0);
	const auto asked = rig.p->displayText(1);
	rig.p->setSwitch(6, 5, false);
	rig.run(0.1);
	rig.p->setSwitch(4, 5, true); // P2 6, under NO
	rig.run(0.1);
	rig.p->setSwitch(4, 5, false);
	rig.run(2.5);
	check(asked.find("RESET MEM0RY?") != std::string::npos && rig.p->displayText(0).find("BERHEIM") != std::string::npos,
	      "CLEAR held through POWER on: RESET MEMORY? (" + juce::String(asked).trim() + "); NO, and the patch page");
	{
		Rig warm;
		warm.p->waitForWarmUp();
		warm.run(double(kBlock) / kRate);
		check(warm.p->displayText(0).find("BERHEIM") != std::string::npos, "a plugin load is warm: the patch page in its first block");
	}

	juce::MemoryBlock state;
	rig.p->getStateInformation(state);
	Rig other;
	other.p->waitForWarmUp();
	const auto saved = rig.p->ram();
	other.p->setStateInformation(state.getData(), int(state.getSize()));
	// The firmware's start rewrites its working variables; the patches and settings stay.
	const auto back = other.p->ram();
	int differ = 0;
	for (size_t i = 0; i < saved.size() && i < back.size(); ++i)
		differ += saved[i] != back[i];
	check(back.size() == saved.size() && differ < 64, "the session state brings back the battery RAM (" + juce::String(differ) + " working bytes rewritten at start)");
	other.run(0.5);
	check(other.p->displayText(0).find("BERHEIM") != std::string::npos, "and the unit starts from it");

	// With Oberheim's factory patches (FACTORY1.SYX, optional): a new unit has them in battery RAM,
	// received through MIDI IN, and starts on patch 00. (The firmware marks the buffer edited at
	// every start: the dot after the number, read here as '#'.)
	{
		Rig factory(true);
		if (!factory.p->factoryPatches())
			std::printf("     (no FACTORY1.SYX in the ROM folder: factory patches not checked)\n");
		else {
			factory.p->waitForWarmUp();
			factory.run(0.2);
			const auto shown = factory.p->displayText(0);
			check(shown.rfind("S0", 0) == 0 && shown.find("SYNC0M 8") == 4, "with the factory patches it starts on patch 00, SYNCOM 8: " + juce::String(shown));
			factory.p->setSwitch(1, 2, true); // + : patch 01
			factory.run(0.1);
			factory.p->setSwitch(1, 2, false);
			factory.run(0.3);
			check(factory.p->displayText(0).find("B0XBRASS") == 4, "and patch 01 is BOXBRASS: " + juce::String(factory.p->displayText(0)));
			const auto note = factory.run(1.0, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
			factory.run(0.5, {juce::MidiMessage::noteOff(1, 60)});
			float pk = 0;
			for (auto v : note)
				pk = std::max(pk, std::fabs(v));
			check(pk > 0.001f, "which plays (peak " + juce::String(20 * std::log10(std::max(pk, 1e-9f)), 1) + " dBFS)");
		}
	}

	testLevel();

	if (argc > 2 && std::strcmp(argv[1], "--panel") == 0)
		testPanel(rig, juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));

	std::printf("\n%s\n", g_fails == 0 ? "all passed" : "FAILURES");
	return g_fails == 0 ? 0 : 1;
}
