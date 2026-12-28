// matrix1000plugintest: the Matrix-1000's processor headless. The first start (re-initialization and
// calibration, cached), a ROM patch from the keys, a MIDI note in tune, sleep (exact zeros) and
// waking, the panel's keys reaching the firmware, POWER, the session state. Needs the ROMs from the
// private folder. --panel <dir> also opens the editor, presses a key through it and writes PNGs of
// it (1x, 2x, the key list, the artwork places) to <dir>. --state RAM OUT writes a plugin state
// holding a battery RAM (for lemus-render and Lemus AB scenes).
#include "HardwareView.h"
#include "PluginProcessor.h"

#include "host/WarmFolder.h"
#include "matrix1000/core/warm.h"

#include <cmath>
#include <cstdio>
#include <cstring>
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
	juce::File(MATRIX1000_ROM_DIR).getChildFile(name).loadFileAsData(mb);
	return mb;
}

constexpr double kRate = 48000;
constexpr int kBlock = 256;

struct Rig {
	juce::MemoryBlock os = rom("m1000_1.11.u804"), patches = rom("m1000_c2db.u803"), banks;
	std::unique_ptr<Matrix1000Processor> p;
	explicit Rig(bool withBanks = false)
	{
		if (withBanks)
			banks = rom("m1000_banks01.syx");
		p = std::make_unique<Matrix1000Processor>(&os, &patches, lemus::Artwork{}, banks.getSize() > 0 ? &banks : nullptr);
		p->setRateAndBufferSizeDetails(kRate, kBlock);
		p->prepareToPlay(kRate, kBlock);
	}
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
				out.push_back(buf.getSample(0, i));
		}
		return out;
	}
	void press(int key, double hold = 0.1, double after = 0.25)
	{
		p->setKey(key, true);
		run(hold);
		p->setKey(key, false);
		run(after);
	}
	std::string shown() const
	{
		static const char *digits = "0123456789";
		static const uint8_t segs[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
		std::string s;
		for (const auto d : p->display().digits) {
			char c = d == 0 ? ' ' : '?';
			for (int i = 0; i < 10; ++i)
				if ((d & 0x7f) == segs[i])
					c = digits[i];
			s += c;
		}
		return s;
	}
};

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

// The first start's calibration kept in a folder of the run's own, never the user's; empty() has the next instance do its own.
struct WarmScratch {
	juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("matrix1000plugintest-warm", "");
	WarmScratch() { lemus::warmFolderOverride() = dir; }
	~WarmScratch()
	{
		lemus::warmFolderOverride() = juce::File();
		empty();
	}
	void empty() { dir.deleteRecursively(); }
};

// A C4's peak, on patch 235, once the first start is through.
float notePeak(Rig &r)
{
	r.p->waitForWarmUp();
	r.run(0.3);
	for (const int key : {matrix1000::Board::K2, matrix1000::Board::K3, matrix1000::Board::K5})
		r.press(key);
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
		check(a.p->warmingUp() && matrix1000::neverStarted(memory), "1 s into the first start: saved, the calibration still running");
		load(a, now);
		check(a.p->warmingUp() && a.p->ram() == memory, "opened there and then, the calibration goes on, not over again");
		want = notePeak(a);
		users = a.p->ram();
		check(want > 0.001f && !matrix1000::neverStarted(a.p->ram()), "it plays once that is through (peak " + juce::String(want, 4) + ")");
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
	memory[0x2105] = 0x55;
	{
		Rig c;
		load(c, withMemory(now, memory));
		check(c.p->ram()[0x2105] == 0x55, "with a patch stored in that memory it is kept");
	}
	// loaded over one with the user's patches, in the same instance (a DAW's undo, a preset), and that one again
	users[0x2105] = 0x55;
	const auto session = withMemory(now, users);
	auto over = [&](const juce::MemoryBlock &state, const char *what) {
		Rig d;
		load(d, session); // (stops a first start of its own)
		d.run(0.1);
		check(!d.p->warmingUp() && d.p->ram()[0x2105] == 0x55, "a session with the user's patches, and over it");
		load(d, state);
		const float got = notePeak(d);
		juce::MemoryBlock again;
		d.p->getStateInformation(again);
		const auto saved = memoryIn(again);
		check(got > 0.5f * want && saved.size() == users.size() && saved[0x2105] == 0,
		      juce::String(what) + ": it plays (peak " + juce::String(got, 4) + "), and is saved " + (saved.size() == users.size() && saved[0x2105] == 0 ? "without them" : "with them"));
		load(d, session);
		check(!d.p->warmingUp() && d.p->ram()[0x2105] == 0x55, "the first one again, with them");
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
	over(now, "one saved in the first start, no calibration kept");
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

// POWER pressed over and over as the first start ends: the calibrated memory stays. (POWER on copies the memory and builds a
// unit on it, and the calibration could end in between: its unit was replaced by the one from before it.) The first
// instance does the calibration, the others wait for it and take its result.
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
		lost += matrix1000::neverStarted(r->p->ram()) ? 1 : 0;
	check(lost == 0, "POWER pressed as the first start ends: " + juce::String(lost) + " of 7 left on the memory from before it");
}

void testPanel(Rig &rig, const juce::File &dir)
{
	std::printf("Panel\n");
	std::unique_ptr<juce::AudioProcessorEditor> ed(rig.p->createEditor());
	auto *view = ed != nullptr ? dynamic_cast<matrix1000::HardwareView *>(ed->getChildComponent(0)) : nullptr;
	check(ed != nullptr && view != nullptr && ed->getWidth() == matrix1000::HardwareView::kWidth && ed->getHeight() == matrix1000::HardwareView::kHeight,
	      "the editor opens at " + juce::String(matrix1000::HardwareView::kWidth) + " x " + juce::String(matrix1000::HardwareView::kHeight));
	if (view == nullptr)
		return;
	check(view->controlCount() == 17 && view->unmappedControls() == 0, "it has VOLUME, POWER and the 15 keys, all mapped");
	// A computer key through the view: 4 types a digit.
	view->typeForTests(juce::KeyPress('4'));
	rig.run(0.15);
	view->focusLost(juce::Component::focusChangedDirectly);
	rig.run(0.3);
	view->timerCallbackForTests();
	check(rig.shown().find('4') != std::string::npos, "the computer key 4 types a 4 on the display: " + juce::String(rig.shown()));
	dir.createDirectory();
	auto shoot = [&](const char *name, float scale) {
		view->timerCallbackForTests();
		const auto image = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
		const auto file = dir.getChildFile(name);
		file.deleteFile();
		juce::FileOutputStream out(file);
		check(out.openedOk() && juce::PNGImageFormat().writeImageToStream(image, out), juce::String("wrote ") + name);
	};
	rig.press(matrix1000::Board::BankLock); // back to the patch
	shoot("matrix1000-panel-1x.png", 1.0f);
	shoot("matrix1000-panel-2x.png", 2.0f);
	view->hoverForTests("enter");
	shoot("matrix1000-hover-1x.png", 1.0f);
	view->hoverForTests("");
	view->showHelpForTests(true);
	shoot("matrix1000-keys-1x.png", 1.0f);
	view->showHelpForTests(false);
	const juce::String pack = "<svg xmlns=\"http://www.w3.org/2000/svg\">"
	                          "<rect id=\"oberheim\" x=\"0\" y=\"0\" width=\"84.2\" height=\"13.7\"/>"
	                          "<rect id=\"matrix_1000\" x=\"0\" y=\"20\" width=\"78.4\" height=\"11.8\"/></svg>";
	const juce::MemoryBlock packData(pack.toRawUTF8(), pack.getNumBytesAsUTF8());
	rig.p->setArtwork(lemus::Artwork::parse(&packData));
	ed.reset(rig.p->createEditor());
	view = dynamic_cast<matrix1000::HardwareView *>(ed->getChildComponent(0));
	shoot("matrix1000-places-1x.png", 1.0f);
	// The marks as installed (the private copies, private/roms/matrix1000/ob-poly-1000-*.svg), placed
	// in their boxes as a pack.
	{
		auto pathOf = [](const char *file) {
			juce::MemoryBlock mb;
			juce::File(MATRIX1000_ROM_DIR).getChildFile(file).loadFileAsData(mb);
			return mb.toString().fromFirstOccurrenceOf(" d=\"", false, false).upToFirstOccurrenceOf("\"", false, false);
		};
		const auto maker = pathOf("ob-poly-1000-maker.svg"), name = pathOf("ob-poly-1000-name.svg");
		if (maker.isNotEmpty() && name.isNotEmpty()) {
			const juce::String marks = "<svg xmlns=\"http://www.w3.org/2000/svg\"><g id=\"oberheim\" transform=\"translate(43.1 2.2)\"><path fill-rule=\"evenodd\" d=\"" +
			                           maker + "\"/></g><g id=\"matrix_1000\" transform=\"translate(130.2 4.8)\"><path fill-rule=\"evenodd\" d=\"" + name +
			                           "\"/></g></svg>";
			const juce::MemoryBlock data(marks.toRawUTF8(), marks.getNumBytesAsUTF8());
			rig.p->setArtwork(lemus::Artwork::parse(&data));
			ed.reset(rig.p->createEditor());
			view = dynamic_cast<matrix1000::HardwareView *>(ed->getChildComponent(0));
			shoot("matrix1000-marks-2x.png", 2.0f);
		}
	}
	ed.reset();
	rig.p->setArtwork({});
}

} // namespace

int makeState(const char *ramPath, const char *outPath)
{
	juce::MemoryBlock ram;
	if (!juce::File(ramPath).loadFileAsData(ram) || ram.getSize() != size_t(matrix1000::Board::kRamSize)) {
		std::fprintf(stderr, "can't read a %d-byte RAM from %s\n", matrix1000::Board::kRamSize, ramPath);
		return 1;
	}
	Rig rig;
	auto state = rig.p->params().copyState();
	state.setProperty("model", Matrix1000Processor::kModelVersion, nullptr);
	state.setProperty("power", true, nullptr);
	state.setProperty("ram", ram.toBase64Encoding(), nullptr);
	juce::MemoryBlock inner;
	if (auto xml = state.createXml())
		juce::AudioProcessor::copyXmlToBinary(*xml, inner);
	juce::ValueTree outer("LEMUS");
	outer.setProperty("version", 1, nullptr);
	outer.setProperty("savedBy", "matrix1000plugintest", nullptr);
	outer.setProperty("machine", "matrix1000", nullptr);
	outer.setProperty("state", inner, nullptr);
	juce::MemoryBlock out;
	juce::MemoryOutputStream stream(out, false);
	outer.writeToStream(stream);
	stream.flush();
	return juce::File(outPath).replaceWithData(out.getData(), out.getSize()) ? 0 : 1;
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	if (argc == 4 && std::strcmp(argv[1], "--state") == 0)
		return makeState(argv[2], argv[3]);
	WarmScratch scratch;
	testSavedInFirstStart(scratch);
	testPowerAsItEnds(scratch);
	Rig rig;
	check(rig.p->romsLoaded(), "the two ROMs load");
	const bool fresh = rig.p->warmingUp();
	std::printf("     %s\n", fresh ? "first start: the unit re-initializes and calibrates itself (cached afterwards)" : "factory state from the cache");
	rig.p->waitForWarmUp();
	rig.run(0.3);
	check(rig.shown() == "000" && (rig.p->display().leds & 1), "it starts on patch 000, the Patch LED lit: " + juce::String(rig.shown()));

	// Patch 235 from the keys.
	for (int k : {2, 3, 5})
		rig.press(k);
	rig.run(0.3);
	check(rig.shown() == "235", "2, 3, 5 on the keys select patch 235: " + juce::String(rig.shown()));
	const auto note = rig.run(1.5, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
	rig.run(0.3, {juce::MidiMessage::noteOff(1, 60)});
	float pk = 0;
	for (auto v : note)
		pk = std::max(pk, std::fabs(v));
	check(pk > 0.001f, "MIDI C4 sounds (peak " + juce::String(20 * std::log10(std::max(pk, 1e-9f)), 1) + " dBFS)");
	const double f = pitch(note);
	const double cents = 1200 * std::log2(f / 261.6256);
	const double off = cents - 1200 * std::round(cents / 1200);
	check(std::fabs(off) < 10, "in tune with C (patch 235 sounds an octave down): " + juce::String(f, 2) + " Hz, " + juce::String(off, 1) + " cents");

	// Sleep: after the release (patch 235's is long) every voice settles and the output is exact zeros.
	const auto tail = rig.run(10.0);
	bool zeros = true;
	for (size_t i = tail.size() - size_t(0.5 * kRate); i < tail.size(); ++i)
		zeros = zeros && tail[i] == 0.0f;
	check(rig.p->asleep() && zeros, "released, it sleeps: exact zeros");
	const auto again = rig.run(1.5, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
	rig.run(0.3, {juce::MidiMessage::noteOff(1, 60)});
	float pk2 = 0;
	for (auto v : again)
		pk2 = std::max(pk2, std::fabs(v));
	check(!rig.p->asleep() && pk2 > 0.5f * pk, "a note wakes it (" + juce::String(20 * std::log10(pk2 / pk), 2) + " dB against the first)");

	// A host's tuning SysEx at Play (universal real time, about 420 bytes) doesn't hold the first note
	// back: it isn't Oberheim's, so it never reaches the ACIA.
	{
		auto onset = [](bool sysex) {
			Rig u;
			u.run(0.5);
			std::vector<juce::MidiMessage> ev;
			if (sysex) {
				std::vector<uint8_t> t(418, 0x10);
				t[0] = 0x7f, t[1] = 0x7f, t[2] = 0x08;
				ev.push_back(juce::MidiMessage::createSysExMessage(t.data(), int(t.size())));
			}
			ev.push_back(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)));
			const auto a = u.run(1.0, ev);
			for (size_t i = 0; i < a.size(); ++i)
				if (std::fabs(a[i]) > 0.001f)
					return int(i);
			return -1;
		};
		const int plain = onset(false), after = onset(true);
		check(plain >= 0 && after == plain, "a host's 420-byte tuning SysEx doesn't delay the first note: " + juce::String(plain * 1000.0 / kRate, 1)
		                                        + " ms, " + juce::String(after * 1000.0 / kRate, 1) + " ms after it");
		// A Dump all's worth of Oberheim's SysEx, the unit's biggest: patches 000-199 as 200 single
		// patches of 275 bytes and a Set Bank before each hundred, 55,012 bytes (owner's manual pp. 34,
		// 42, 44, 46; m1000_banks01.syx is laid out so). Opcode 7FH, which the firmware has no use for,
		// so the memory is left alone. Every byte goes on the line, so a note sent after it sounds once
		// the cable has carried it all, about 17.6 s later.
		{
			Rig u;
			u.run(0.5);
			std::vector<juce::MidiMessage> ev;
			std::vector<uint8_t> patch(273, 0x00), bank(4, 0x00);
			for (auto *d : {&patch, &bank})
				(*d)[0] = 0x10, (*d)[1] = 0x06, (*d)[2] = 0x7f;
			for (int i = 0; i < 202; ++i) {
				const auto &d = i % 101 == 0 ? bank : patch;
				ev.push_back(juce::MidiMessage::createSysExMessage(d.data(), int(d.size())));
			}
			int bytes = 0;
			for (const auto &m : ev)
				bytes += m.getRawDataSize();
			ev.push_back(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)));
			const auto a = u.run(19.0, ev);
			size_t at = 0;
			while (at < a.size() && std::fabs(a[at]) <= 0.001f)
				++at;
			const double sec = double(at) / kRate, expect = bytes * 10 / 31250.0 + plain / kRate;
			check(bytes == 55012 && std::fabs(sec - expect) < 0.5, "a note after a Dump all's worth (" + juce::String(bytes) + " bytes) of Oberheim SysEx isn't lost: it sounds once the SysEx is through, "
			                                                           + juce::String(sec, 3) + " s in (the cable's time and the note's own: " + juce::String(expect, 3) + " s)");
			std::printf("     display after it: %s\n", u.shown().c_str());
		}
		// Oberheim's still gets in: a request for patch 235 (04H, single patch) is answered with its dump.
		Rig u;
		u.run(0.5);
		const uint8_t req[] = {0x10, 0x06, 0x04, 0x01, 0x35, 0x02};
		juce::AudioBuffer<float> buf(2, kBlock);
		int replies = 0;
		for (int b = 0; b < int(0.5 * kRate / kBlock); ++b) {
			juce::MidiBuffer midi;
			if (b == 0)
				midi.addEvent(juce::MidiMessage::createSysExMessage(req, int(sizeof req)), 0);
			buf.clear();
			u.p->processBlock(buf, midi);
			for (const auto meta : midi) {
				const auto m = meta.getMessage();
				replies += m.isSysEx() && m.getSysExDataSize() > 3 && m.getSysExData()[0] == 0x10 && m.getSysExData()[2] == 0x01;
			}
		}
		check(replies == 1, "Oberheim's SysEx still reaches the firmware: a patch request is answered (" + juce::String(replies) + " dump)");
		// An editor looks for the unit with the universal Device Inquiry: OS 1.11 answers it itself
		// (Oberheim 10, family 06 00, member 02 00, version " 111"), and nothing else goes out.
		const uint8_t inquiry[] = {0x7e, 0x7f, 0x06, 0x01};
		const uint8_t identity[] = {0x7e, 0x00, 0x06, 0x02, 0x10, 0x06, 0x00, 0x02, 0x00, 0x20, 0x31, 0x31, 0x31};
		int identities = 0, others = 0;
		for (int b = 0; b < int(0.5 * kRate / kBlock); ++b) {
			juce::MidiBuffer midi;
			if (b == 0)
				midi.addEvent(juce::MidiMessage::createSysExMessage(inquiry, int(sizeof inquiry)), 0);
			buf.clear();
			u.p->processBlock(buf, midi);
			for (const auto meta : midi) {
				const auto m = meta.getMessage();
				const bool is = m.isSysEx() && m.getSysExDataSize() == int(sizeof identity) && std::memcmp(m.getSysExData(), identity, sizeof identity) == 0;
				(is ? identities : others) += 1;
			}
		}
		check(identities == 1 && others == 0, "the Device Inquiry is answered with the firmware's identity (" + juce::String(identities) + " reply, " + juce::String(others) + " other messages)");
	}

	// The panel's keys: Select steps the modes (Channel next), Bank Lock returns to the patch.
	rig.press(matrix1000::Board::Select);
	check((rig.p->display().leds & 2) != 0, "Select lights Channel");
	rig.press(matrix1000::Board::BankLock);
	check((rig.p->display().leds & 1) != 0 && rig.shown() == "235", "Bank Lock goes back to the patch: " + juce::String(rig.shown()));

	// POWER: off is silent and dark; on, the unit starts again from its RAM on the same patch.
	rig.p->setPowered(false);
	const auto off2 = rig.run(0.5, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
	bool silent = true;
	for (auto v : off2)
		silent = silent && v == 0.0f;
	check(silent && rig.p->display().leds == 0, "POWER off: silent, the panel dark");
	rig.p->setPowered(true);
	const auto starting = rig.run(0.2, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
	float startPeak = 0;
	for (auto v : starting)
		startPeak = std::max(startPeak, std::fabs(v));
	check(rig.shown() == "111" && startPeak == 0.0f, "POWER on runs the firmware's start live: 111 shown, silent, at 0.2 s (" + juce::String(rig.shown()) + ")");
	rig.run(0.5, {juce::MidiMessage::noteOff(1, 60)});
	check(rig.shown() == "235", "POWER on: back on patch 235 from the battery RAM: " + juce::String(rig.shown()));

	// Enter held through POWER on re-initializes (owner's manual p. 39): the firmware reads the key
	// at its reset, so it must be down from there; the unit comes back on patch 000 with its stored
	// patches kept.
	{
		Rig reinit;
		reinit.p->waitForWarmUp();
		reinit.run(0.3);
		for (int k : {2, 3, 5})
			reinit.press(k);
		reinit.run(0.3);
		reinit.p->setPowered(false);
		reinit.run(0.2);
		reinit.p->setKey(matrix1000::Board::Enter, true);
		reinit.p->setPowered(true);
		reinit.run(2.0);
		reinit.p->setKey(matrix1000::Board::Enter, false);
		bool back = false;
		for (double t = 2.0; t < 90.0 && !back; t += 0.5) {
			reinit.run(0.5);
			back = t > 6.0 && (reinit.p->display().leds & 1) && reinit.shown() != "111";
		}
		check(back && reinit.shown() == "000", "Enter held through POWER on: re-initialized, back on patch 000: " + juce::String(reinit.shown()));
		for (int k : {2, 3, 5})
			reinit.press(k);
		const auto n = reinit.run(1.0, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
		reinit.run(0.3, {juce::MidiMessage::noteOff(1, 60)});
		float pk = 0;
		for (auto v : n)
			pk = std::max(pk, std::fabs(v));
		check(reinit.shown() == "235" && pk > 0.001f, "and patch 235 still plays after it (" + juce::String(20 * std::log10(std::max(pk, 1e-9f)), 1) + " dBFS)");
	}

	juce::MemoryBlock state;
	rig.p->getStateInformation(state);
	Rig other;
	other.p->waitForWarmUp();
	const auto saved = rig.p->ram();
	other.p->setStateInformation(state.getData(), int(state.getSize()));
	other.run(0.5);
	const auto back = other.p->ram();
	int differ = 0;
	for (size_t i = 0; i < saved.size() && i < back.size(); ++i)
		differ += saved[i] != back[i];
	check(back.size() == saved.size() && differ < 256, "the session state brings back the battery RAM (" + juce::String(differ) + " working bytes rewritten at start)");
	check(other.shown() == "235", "and the unit reopens on patch 235: " + juce::String(other.shown()));

	// With the factory banks (m1000_banks01.syx, optional): a new unit holds patches 000-199, and 000
	// plays.
	{
		Rig factory(true);
		if (!factory.p->factoryBanks())
			std::printf("     (no m1000_banks01.syx in the ROM folder: factory banks not checked)\n");
		else {
			factory.p->waitForWarmUp();
			factory.run(0.3);
			check(factory.shown() == "000", "with the factory banks it starts on patch 000: " + juce::String(factory.shown()));
			const auto n0 = factory.run(1.0, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
			factory.run(0.3, {juce::MidiMessage::noteOff(1, 60)});
			float p0 = 0;
			for (auto v : n0)
				p0 = std::max(p0, std::fabs(v));
			check(p0 > 0.001f, "and patch 000 plays (peak " + juce::String(20 * std::log10(std::max(p0, 1e-9f)), 1) + " dBFS)");
			for (int k : {1, 9, 9})
				factory.press(k);
			factory.run(0.3);
			const auto n1 = factory.run(1.0, {juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
			factory.run(0.3, {juce::MidiMessage::noteOff(1, 60)});
			float p1 = 0;
			for (auto v : n1)
				p1 = std::max(p1, std::fabs(v));
			check(factory.shown() == "199" && p1 > 0.001f, "so does patch 199, the last of bank 1 (" + juce::String(20 * std::log10(std::max(p1, 1e-9f)), 1) + " dBFS)");
		}
	}

	if (argc > 2 && std::strcmp(argv[1], "--panel") == 0)
		testPanel(rig, juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));

	std::printf("\n%s\n", g_fails == 0 ? "all passed" : "FAILURES");
	return g_fails == 0 ? 0 : 1;
}
