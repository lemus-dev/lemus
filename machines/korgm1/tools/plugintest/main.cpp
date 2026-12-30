// Headless test of the Korg M1's processor: it boots with the factory programs, MIDI plays it,
// a session keeps the battery RAM, it sleeps with exact zeros and wakes, the same session and MIDI
// give the same output, POWER boots it in real time (timed; a load is warm), and random MIDI leaves
// it finite and bounded. Needs the ROMs from the private folder.
//
//   korgm1plugintest [--snapshot out.png [--rear | --whole] [--scale S] [--clean] [--out3] [--out4]]
//   korgm1plugintest --save-state PROGRAM FILE   a new unit's state on factory program PROGRAM
//                                                (for scenes: private, as it holds Korg's programs)
#include "ArtworkPlaces.h"
#include "HardwareView.h"
#include "PluginProcessor.h"

#include <cmath>
#include <cstdio>
#include <ctime>
#include <random>

namespace {

int g_failures = 0;
void check(bool ok, const char *what)
{
	std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++g_failures;
}

constexpr double kRate = 48000.0;
constexpr int kBlock = 480;
const char *const kNames[] = {"rev19-ic32-880319.bin", "rev19-ic23-880219.bin", "ic36.bin", "ic37.bin", "ic38.bin", "ic39.bin",
                              "ic40.bin", "ic41.bin", "ic42.bin", "ic43.bin", "ic30.bin", "hd44780_a00.bin", "M1preld.syx"};
juce::MemoryBlock g_files[13];

// The artwork places' files from the private folder (korgm1/artwork/<place>.svg), for snapshots.
lemus::Artwork privateArtwork()
{
	const auto spec = korgm1::artworkSpec();
	const juce::File dir(juce::String(LEMUS_PRIVATE_DIR) + "/korgm1/artwork");
	lemus::RomSet files;
	for (const auto &place : spec.places)
	{
		juce::MemoryBlock b;
		if (dir.getChildFile(place.id + ".svg").loadFileAsData(b))
			files.add(lemus::ArtworkSpec::key(place.id), b);
	}
	return lemus::Artwork::load(files, spec);
}

std::unique_ptr<KorgM1Processor> make(bool preload = true, lemus::Artwork artwork = {})
{
	std::vector<const juce::MemoryBlock *> pcm;
	for (int i = 2; i < 10; ++i)
		pcm.push_back(&g_files[i]);
	auto p = std::make_unique<KorgM1Processor>(&g_files[0], &g_files[1], pcm, &g_files[10], &g_files[11], preload ? &g_files[12] : nullptr,
	                                           std::move(artwork));
	p->setPlayConfigDetails(0, 2, kRate, kBlock);
	p->prepareToPlay(kRate, kBlock);
	return p;
}

// Renders `seconds`, with `events` (sample position, message) into it.
juce::AudioBuffer<float> run(KorgM1Processor &p, double seconds, const std::vector<std::pair<int, juce::MidiMessage>> &events = {}, int channels = 2)
{
	const int n = int(seconds * kRate);
	juce::AudioBuffer<float> out(channels, n);
	out.clear();
	juce::MidiBuffer midi;
	for (int at = 0; at < n; at += kBlock) {
		const int len = std::min(kBlock, n - at);
		midi.clear();
		for (const auto &e : events)
			if (e.first >= at && e.first < at + len)
				midi.addEvent(e.second, e.first - at);
		juce::AudioBuffer<float> block(channels, len);
		p.processBlock(block, midi);
		for (int ch = 0; ch < channels; ++ch)
			out.copyFrom(ch, at, block, ch, 0, len);
	}
	return out;
}

float peakDb(const juce::AudioBuffer<float> &b, int from, int to)
{
	float m = 0;
	for (int ch = 0; ch < b.getNumChannels(); ++ch)
		for (int i = from; i < to; ++i)
			m = std::max(m, std::abs(b.getSample(ch, i)));
	return 20 * std::log10(m + 1e-30f);
}

bool allZero(const juce::AudioBuffer<float> &b, int from, int to)
{
	for (int ch = 0; ch < b.getNumChannels(); ++ch)
		for (int i = from; i < to; ++i)
			if (b.getSample(ch, i) != 0.0f)
				return false;
	return true;
}

std::vector<std::pair<int, juce::MidiMessage>> note(double at, double len, int key, int vel = 100)
{
	return {{int(at * kRate), juce::MidiMessage::noteOn(1, key, juce::uint8(vel))}, {int((at + len) * kRate), juce::MidiMessage::noteOff(1, key)}};
}

bool lit(const std::string &line)
{
	return line.find_first_not_of(" #") != std::string::npos;   // '#': a custom character, blank at reset
}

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

// POWER on, then the OS's start-up in real time, as the audio thread runs it, a block at a time for
// 4 s, with a C4 coming in every 0.25 s (held 0.2 s) all along: when the LCD first shows text, when
// line 1 first shows `program`, when a note is first heard (over -60 dBFS) and the output's peak
// before that, and the slowest block's CPU time against its time.
struct PowerOn {
	double shown = -1, program = -1, sound = -1;   // seconds after POWER on
	float peak = 0;                                // the output's, before a note is heard
	double worst = 0;                              // the slowest block's CPU time, a share of its time
};
PowerOn powerOn(KorgM1Processor &p, const char *program)
{
	PowerOn r;
	p.setPower(true);
	const double block = double(kBlock) / kRate;
	const int every = int(0.25 / block + 0.5), held = int(0.2 / block + 0.5);
	for (int b = 0; b < int(4.0 / block); ++b) {
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		if (b % every == 0)
			ev.push_back({0, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
		else if (b % every == held)
			ev.push_back({0, juce::MidiMessage::noteOff(1, 60)});
		const double t0 = threadSeconds();
		const auto out = run(p, block, ev);
		r.worst = std::max(r.worst, (threadSeconds() - t0) / block);
		const double t = (b + 1) * block;
		const float pk = std::max(out.getMagnitude(0, 0, kBlock), out.getMagnitude(1, 0, kBlock));
		if (r.sound < 0 && pk > 0.001f)
			r.sound = t;
		if (r.sound < 0)
			r.peak = std::max(r.peak, pk);
		if (r.shown < 0 && (lit(p.lcdLine(0)) || lit(p.lcdLine(1))))
			r.shown = t;
		if (r.program < 0 && p.lcdLine(0).find(program) != std::string::npos)
			r.program = t;
	}
	run(p, 0.3, {{0, juce::MidiMessage::noteOff(1, 60)}});
	return r;
}

// MIDI OUT (common_gotchas.md, "A long SysEx lost at MIDI OUT"): the events a host gets from these
// bytes, fed to `feed` in pieces of `piece` as blocks bring them.
using MidiEvents = std::vector<std::vector<uint8_t>>;
template <typename Feed>
MidiEvents feedMidiOut(Feed &&feed, const std::vector<uint8_t> &bytes, size_t piece)
{
	MidiEvents got;
	for (size_t at = 0; at < bytes.size(); at += piece) {
		juce::MidiBuffer midi;
		feed(bytes.data() + at, std::min(piece, bytes.size() - at), midi);
		for (const auto m : midi)
			got.emplace_back(m.data, m.data + m.numBytes);
	}
	return got;
}

// A SysEx of `size` bytes, F0 to F7, its data bytes counting up.
std::vector<uint8_t> testSysEx(size_t size)
{
	std::vector<uint8_t> v(size);
	for (size_t i = 0; i < size; ++i)
		v[i] = uint8_t((i * 7 + 3) & 0x7f);
	v.front() = 0xf0;
	v.back() = 0xf7;
	return v;
}

// What the plugin does with a real-time byte inside a SysEx: sends it on its own, ahead of the
// SysEx; leaves it out, as it does all real time; or (the unit sends no SysEx) not checked.
enum class RealTimeOut { Sent, LeftOut, NotChecked };

// Bytes as the UART sends them. A 20,000-byte SysEx between notes goes out whole, as one event, and
// the notes either side are right (the last by running status, where the plugin keeps it). One of
// kMaxSysex bytes goes out whole too, a note in the same block after it; one a byte longer is
// dropped up to its F7, and none of it is read as notes. A clock and active sensing inside a SysEx
// (the unit sending them meanwhile) never end up in it.
template <typename Feed>
void checkLongSysExOut(Feed &&feed, size_t maxSysex, bool runningStatus = true, RealTimeOut realTime = RealTimeOut::Sent)
{
	std::printf("MIDI OUT: a long SysEx\n");
	const auto sx = testSysEx(20000);
	std::vector<uint8_t> bytes = {0x90, 0x3c, 0x64};
	bytes.insert(bytes.end(), sx.begin(), sx.end());
	bytes.insert(bytes.end(), {0x90, 0x3e, 0x50});
	if (!runningStatus)
		bytes.push_back(0x90);
	bytes.insert(bytes.end(), {0x40, 0x60});
	MidiEvents want = {{0x90, 0x3c, 0x64}, sx, {0x90, 0x3e, 0x50}, {0x90, 0x40, 0x60}};
	auto got = feedMidiOut(feed, bytes, 31);
	std::printf("  %zu events, the second %zu bytes\n", got.size(), got.size() > 1 ? got[1].size() : size_t(0));
	check(got == want, "a 20,000-byte SysEx goes out whole, F0 to F7 in one event, and the notes either side are right");

	const auto most = testSysEx(maxSysex), over = testSysEx(maxSysex + 1);
	bytes = most;
	bytes.insert(bytes.end(), {0x90, 0x3c, 0x64});
	bytes.insert(bytes.end(), over.begin(), over.end());
	bytes.insert(bytes.end(), {0x80, 0x3c, 0x00});
	if (!runningStatus)
		bytes.push_back(0x80);
	bytes.insert(bytes.end(), {0x3e, 0x00});
	want = {most, {0x90, 0x3c, 0x64}, {0x80, 0x3c, 0x00}, {0x80, 0x3e, 0x00}};
	got = feedMidiOut(feed, bytes, 997);
	std::printf("  %zu events, the first %zu bytes\n", got.size(), got.empty() ? size_t(0) : got[0].size());
	check(got == want, "one of 65,529 bytes goes out whole; one a byte longer is dropped up to its F7, and none of it is read as notes");

	if (realTime == RealTimeOut::NotChecked)
		return;
	bytes = {0xf0, 0x43, 0x00, 0xf8, 0x7e, 0x01, 0xfe, 0x02, 0xf7, 0x90, 0xf8, 0x3c, 0x64};
	want = {{0xf0, 0x43, 0x00, 0x7e, 0x01, 0x02, 0xf7}, {0x90, 0x3c, 0x64}};
	if (realTime == RealTimeOut::Sent) {
		want.insert(want.begin() + 1, std::vector<uint8_t>{0xf8});
		want.insert(want.begin(), std::vector<uint8_t>{0xfe});
		want.insert(want.begin(), std::vector<uint8_t>{0xf8});
	}
	got = feedMidiOut(feed, bytes, 5);
	check(got == want, realTime == RealTimeOut::Sent ? "a clock and active sensing inside a SysEx or a note go out on their own, ahead of it, and both come whole"
	                                                 : "a clock and active sensing inside a SysEx or a note are left out of it, as all real time is");
}

} // namespace

// SYNC: the song follows the DAW by MIDI clock (docs/improvements.md, "SYNC"). The loops, jumps and recorded DAWs are in
// the shared tests (tests/plugin.cpp).
void testSync()
{
	std::printf("\nSYNC\n");
	struct Head : juce::AudioPlayHead {
		bool playing = false;
		double ppq = 0;
		juce::Optional<PositionInfo> getPosition() const override
		{
			PositionInfo i;
			i.setIsPlaying(playing);
			i.setPpqPosition(ppq);
			i.setBpm(120);
			return i;
		}
	} head;
	// the level in each ms of `beats` from the top, by the DAW
	const auto play = [&](KorgM1Processor &p, double beats) {
		std::vector<double> level(size_t(beats * 500), 0.0);
		head.playing = true;
		juce::MidiBuffer none;
		for (int at = 0; at < int(level.size()) * 48; at += kBlock) {
			juce::AudioBuffer<float> b(2, kBlock);
			head.ppq = double(at) / kRate * 2;
			p.processBlock(b, none);
			none.clear();
			for (int i = 0; i < kBlock; ++i)
				level[size_t(at + i) / 48] += std::abs(b.getSample(0, i)) + std::abs(b.getSample(1, i));
		}
		head.playing = false;
		run(p, 1.0);
		return level;
	};
	const auto press = [](KorgM1Processor &p, int row, int col) {
		for (const bool down : {true, false}) {
			p.setPanelKey(row, col, down);
			run(p, 0.1);
		}
	};
	const auto pick = [&](KorgM1Processor &p, int value) { // a song, with the VALUE slider
		for (const int v : {value ^ 128, value}) {
			p.setAdc(5, uint8_t(v));
			run(p, 0.15);
		}
	};
	const auto ext = [](const KorgM1Processor &p) { return int(p.ram()[0x1446] >> 1 & 1) + int(p.ram()[0x3926] >> 1 & 1); };
	auto p = make();
	p->setPlayHead(&head);
	auto *sync = p->params().getParameter(KorgM1Processor::kSyncId);
	const auto set = [&](float on) {
		sync->setValueNotifyingHost(on);
		p->timerCallback();
	};
	run(*p, 0.5);
	const int own = p->getLatencySamples();
	run(*p, 0.5, {{0, juce::MidiMessage::programChange(1, 1)}}); // Piano 16'
	const auto onset = [&] {
		const auto a = run(*p, 1.0, note(0.1, 0.5, 60));
		run(*p, 5.0);
		int i = 0;
		while (i < a.getNumSamples() && std::abs(a.getSample(0, i)) < 0.002f)
			++i;
		return i;
	};
	check(!p->synced() && ext(*p) == 0, "a new unit has SYNC off and its own clock");
	const int plain = onset();
	set(1);
	run(*p, 0.5);
	const int added = p->getLatencySamples() - own, later = onset() - plain;
	std::printf("    %.1f ms more latency, a key %.1f ms later\n", added / 48.0, later / 48.0);
	check(ext(*p) == 2 && added == int(0.055 * kRate), "HOST puts the M1's Clock Source on EXT, and the DAW is told the latency");
	check(std::abs(later - added) < 96, "the DAW's notes wait as long, so they stay with the song");
	press(*p, 1, 4); // SEQ
	press(*p, 2, 3); // the song
	pick(*p, 63);
	run(*p, 0.3);
	std::printf("    LCD [%s]\n", p->lcdLine(0).c_str());
	const auto first = play(*p, 8), second = play(*p, 8);
	double best = -1;
	int late = 0;
	for (int by = -200; by <= 200; ++by) {
		double ab = 0, a = 1e-30, b = 1e-30;
		for (int i = 200; i < int(first.size()) - 200; ++i)
			ab += first[size_t(i + by)] * second[size_t(i)], a += first[size_t(i + by)] * first[size_t(i + by)], b += second[size_t(i)] * second[size_t(i)];
		if (const double c = ab / std::sqrt(a * b); c > best)
			best = c, late = by;
	}
	std::printf("    the first Play %d ms after the second (match %.2f)\n", late, best);
	check(std::abs(late) <= 10 && best > 0.8, "a song just picked starts in time the first time too, within half a clock");
	// playing on from a bar: what the LCD shows, and the session saved there
	juce::MemoryBlock saved;
	const auto from = [&](int bar) {
		juce::MidiBuffer none;
		head.playing = true;
		for (int at = 0; at < int(kRate); at += kBlock) {
			juce::AudioBuffer<float> b(2, kBlock);
			head.ppq = 4 * (bar - 1) + double(at) / kRate * 2;
			p->processBlock(b, none);
			none.clear();
		}
		p->getStateInformation(saved);
		const auto line = p->lcdLine(1);
		head.playing = false;
		run(*p, 0.5);
		return line;
	};
	const auto far = from(1100), hundred = from(101), ninth = from(9);
	check(ninth.find("M009") != std::string::npos && hundred.find("M101") != std::string::npos, "Play from bar 9 or 101: the song's own");
	check(far.find("M251") != std::string::npos, "from bar 1100, further than Song Position goes: past the song's end, not somewhere in it");
	set(0);
	run(*p, 0.5);
	check(ext(*p) == 0 && p->getLatencySamples() == own, "OFF: back to its own clock, the latency gone");
	{ // a session from before SYNC, its owner on EXT
		const juce::MemoryBlock state = saved;
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		for (auto *e : xml->getChildWithTagNameIterator("PARAM"))
			if (e->getStringAttribute("id") == KorgM1Processor::kSyncId)
			{
				xml->removeChildElement(e, true);
				break;
			}
		juce::MemoryBlock old;
		juce::AudioProcessor::copyXmlToBinary(*xml, old);
		set(1);
		run(*p, 0.5);
		p->setStateInformation(old.getData(), int(old.getSize()));
		p->timerCallback();
		run(*p, 0.5);
		check(!p->synced() && p->getLatencySamples() == own, "a session saved before it had SYNC loads with it off");
		check(ext(*p) == 2 && p->ram()[0x3a44] == 0, "its clock still on EXT; its song, saved as it ran, stopped until the DAW starts it");
	}
	// the bar's first pill, and none in the app
	const float x = lemus::panel::Bar::kLeft + lemus::panel::Bar::kSync / 2;
	const auto click = [&](KorgM1Processor &u) {
		korgm1::HardwareView view(u);
		view.setBounds(0, 0, korgm1::HardwareView::kWidth, korgm1::HardwareView::kHeight);
		const juce::Point<float> at(x, float(korgm1::HardwareView::kPanelHeight + korgm1::HardwareView::kHeight) / 2);
		view.mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &view, &view, {}, at, {}, 1, false));
		return u.synced();
	};
	const bool on = click(*p), off = !click(*p);
	check(on && off, "a click on the bar's SYNC pill puts it on, another off");
	set(1);
	juce::MemoryBlock synced;
	p->getStateInformation(synced);
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	{
		auto app = make();
		app->setStateInformation(synced.getData(), int(synced.getSize()));
		run(*app, 0.5);
		const bool still = !click(*app);
		check(still && ext(*app) == 0 && !app->synced(), "in the app: no pill, and a DAW's session loads with SYNC off, on its own clock");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
	p->setPlayHead(nullptr);
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const juce::File dir(juce::String(LEMUS_PRIVATE_DIR) + "/roms/korgm1");
	for (int i = 0; i < 13; ++i)
		dir.getChildFile(kNames[i]).loadFileAsData(g_files[i]);
	for (int i = 0; i < 12; ++i)
		if (g_files[i].getSize() == 0) {
			std::printf("no %s in %s: skipped\n", kNames[i], dir.getFullPathName().toRawUTF8());
			return 0;
		}

	if (argc > 3 && juce::String(argv[1]) == "--save-state") {
		auto q = make();
		run(*q, 0.3, {{0, juce::MidiMessage::programChange(1, juce::String(argv[2]).getIntValue())}});
		run(*q, 0.5);
		juce::MemoryBlock machineState;
		q->getStateInformation(machineState);
		// as the plugin saves it: the Lemus shell's ValueTree around the machine's own state
		// (host/LemusProcessor.cpp)
		juce::ValueTree shell("LEMUS");
		shell.setProperty("version", 1, nullptr);
		shell.setProperty("machine", "korgm1", nullptr);
		shell.setProperty("state", machineState, nullptr);
		juce::MemoryBlock state;
		{
			juce::MemoryOutputStream out(state, false);
			shell.writeToStream(out);
		}
		juce::File(argv[3]).replaceWithData(state.getData(), state.getSize());
		std::printf("state on program %s (%s) written to %s\n", argv[2], q->lcdLine(0).c_str(), argv[3]);
		return 0;
	}

	std::printf("\nBoot\n");
	auto p = make();
	check(p->romsLoaded() && p->factoryPrograms(), "it loads with the ROMs and the factory programs");
	run(*p, 0.5);
	check(p->lcdLine(0).find("Universe") != std::string::npos || p->lcdLine(1).find("Universe") != std::string::npos,
	      "program 00 is the factory's Universe on the LCD");
	std::printf("    LCD: [%s] [%s]\n", p->lcdLine(0).c_str(), p->lcdLine(1).c_str());
	check(p->getLatencySamples() > 0, "it reports its latency");
	{
		// a host's typed text comes back as the value its readout showed
		auto *vol = p->params().getParameter("volume");
		auto *con = p->params().getParameter("contrast");
		check(std::abs(vol->getValueForText("5.00") - 0.5f) < 1e-6f && vol->getText(vol->getValueForText("5.00"), 16) == "5.00" &&
		          std::abs(con->getValueForText("2.50") - 0.25f) < 1e-6f && con->getText(con->getValueForText("2.50"), 16) == "2.50",
		      "parameter text round-trips (\"5.00\" is MASTER VOLUME half way, \"2.50\" CONTRAST a quarter)");
	}
	{
		// REAR's cables: a tag a jack, named as the host lists the outputs, in view and none overlapping
		auto u = make();
		korgm1::HardwareView view(*u);
		view.setBounds(0, 0, korgm1::HardwareView::kWidth, korgm1::HardwareView::kHeight);
		auto tags = [&] {
			juce::StringArray names;
			const auto cables = view.rearCables();
			bool clear = true;
			for (size_t i = 0; i < cables.size(); ++i)
			{
				names.add(cables[i].text);
				clear = clear && juce::Rectangle<float>(0, 0, float(korgm1::HardwareView::kWidth), float(korgm1::HardwareView::kPanelHeight)).contains(cables[i].tag);
				for (size_t k = 0; k < i; ++k)
					clear = clear && !cables[i].tag.intersects(cables[k].tag);
			}
			return clear ? names.joinIntoString(", ") : juce::String("overlap");
		};
		const auto off = tags();
		u->getBus(false, 1)->enable(true);
		const auto three = tags();
		u->getBus(false, 2)->enable(true);
		const auto both = tags();
		std::printf("    REAR: [%s] [%s] [%s]\n", off.toRawUTF8(), three.toRawUTF8(), both.toRawUTF8());
		check(off == "Out 4: off in DAW, Out 3: off in DAW, Main R out, Main L out" && three == "Out 4: off in DAW, Out 3 output, Main R out, Main L out" &&
		          both == "Out 4 output, Out 3 output, Main R out, Main L out",
		      "REAR's cables name the outputs, and which the host has off");
	}
	if (argc > 2 && juce::String(argv[1]) == "--snapshot") {
		// --clean: the brand marks' places left blank, as the plugin draws them without artwork (the
		// website's shots)
		bool clean = false;
		for (int i = 3; i < argc; ++i)
			clean = clean || juce::String(argv[i]) == "--clean";
		auto shown = make(true, clean ? lemus::Artwork{} : privateArtwork());
		for (int i = 3; i < argc; ++i)   // the host has that output on
			if (juce::String(argv[i]) == "--out3" || juce::String(argv[i]) == "--out4")
				shown->getBus(false, juce::String(argv[i]) == "--out3" ? 1 : 2)->enable(true);
		run(*shown, 0.5);
		korgm1::HardwareView view(*shown);
		view.setBounds(0, 0, korgm1::HardwareView::kWidth, korgm1::HardwareView::kHeight);
		view.showRear(argc > 3 && juce::String(argv[3]) == "--rear");
		view.showWhole(argc > 3 && juce::String(argv[3]) == "--whole");
		// the LCD as the timer would copy it
		for (int i = 0; i < 3; ++i)
			view.repaint();
		float scale = 1.0f;   // --scale S: drawn at S screen pixels a view pixel (the LCD's dots follow it)
		for (int i = 3; i + 1 < argc; ++i)
			if (juce::String(argv[i]) == "--scale")
				scale = juce::String(argv[i + 1]).getFloatValue();
		juce::Image img(juce::Image::ARGB, int(std::ceil(float(korgm1::HardwareView::kWidth) * scale)), int(std::ceil(float(korgm1::HardwareView::kHeight) * scale)), true);
		{
			juce::Graphics g(img);
			g.addTransform(juce::AffineTransform::scale(scale));
			view.refreshForSnapshot();
			view.paintEntireComponent(g, false);
		}
		juce::File(argv[2]).deleteFile();
		juce::FileOutputStream os{juce::File(argv[2])};
		juce::PNGImageFormat().writeImageToStream(img, os);
		std::printf("    panel drawn to %s\n", argv[2]);
	}

	std::printf("\nSTART/STOP's lamp\n");
	{
		// The OS flashes it for 31 ms a beat while the sequencer plays. A view looks 30 times a second, so
		// it must be told of a flash that came and went between two looks (GitHub #16).
		auto a = make();
		run(*a, 0.3);
		for (const auto &[row, col] : {std::pair{1, 4}, {3, 3}}) {   // SEQ, START/STOP
			a->setPanelKey(row, col, true);
			run(*a, 0.1);
			a->setPanelKey(row, col, false);
			run(*a, 0.3);
		}
		a->takeLampsLit(3);
		int flashes = 0, looked = 0;
		bool was = false, wasNow = false;
		std::vector<double> at;
		const double look = 0.034;
		for (int i = 0; i < int(20.0 / look); ++i) {
			run(*a, look);
			const bool now = (a->panelState().lamps[3] & 8) != 0, on = now || (a->takeLampsLit(3) & 8) != 0;
			if (on && !was) {
				++flashes;
				at.push_back(i * look);
			}
			looked += now && !wasNow;
			was = on;
			wasNow = now;
		}
		// Song 0 is in 4 at 108 with its beats 0.55 s apart, one in three without a flash: no gap over 1.2 s
		double gap = 0;
		for (size_t i = 1; i < at.size(); ++i)
			gap = std::max(gap, at[i] - at[i - 1]);
		std::printf("    %d flashes in 20 s, the longest gap %.2f s (%d seen by looking alone)\n", flashes, gap, looked);
		check(flashes >= 20 && gap < 1.2, "a view looking 30 times a second sees every flash");
	}

	std::printf("\nPlaying\n");
	{
		auto a = run(*p, 4.0, note(0.1, 1.0, 60));
		check(peakDb(a, int(0.1 * kRate), int(1.1 * kRate)) > -30, "MIDI plays it");
		// Piano 16' (a short delay and a small hall): the note goes after its note-off
		auto b = run(*p, 5.0, {{0, juce::MidiMessage::programChange(1, 1)}, {int(0.5 * kRate), juce::MidiMessage::noteOn(1, 60, juce::uint8(100))},
		                       {int(1.5 * kRate), juce::MidiMessage::noteOff(1, 60)}});
		check(peakDb(b, int(4.5 * kRate), int(5.0 * kRate)) < peakDb(b, int(0.5 * kRate), int(1.5 * kRate)) - 40, "a note dies away after its note-off");
		// a host's tuning SysEx at Play (Logic and GarageBand send about 420 bytes) doesn't hold the
		// first note back: it isn't Korg's, so it never reaches MIDI IN
		auto onset = [](bool sysex) {
			auto u = make();
			run(*u, 0.5);
			std::vector<std::pair<int, juce::MidiMessage>> ev;
			if (sysex)
			{
				std::vector<uint8_t> t(418, 0x10);
				t[0] = 0x7f, t[1] = 0x7f, t[2] = 0x08;
				ev.push_back({0, juce::MidiMessage::createSysExMessage(t.data(), int(t.size()))});
			}
			ev.push_back({0, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))});
			const auto a = run(*u, 1.0, ev);
			for (int i = 0; i < a.getNumSamples(); i++)
				if (std::abs(a.getSample(0, i)) > 0.01f)
					return i;
			return -1;
		};
		const int plain = onset(false), after = onset(true);
		std::printf("    first note at %.1f ms; after a 420-byte tuning SysEx at %.1f ms\n", plain * 1000.0 / kRate, after * 1000.0 / kRate);
		check(plain >= 0 && after == plain, "a host's tuning SysEx doesn't delay the first note");
		{
			// 53 K of Korg's SysEx in one message: the owner's manual (F7-1, MIDI DATA DUMP) gives All
			// Data as 33 K to 53 K, and Korg's factory preload is 49,791 bytes. The model byte is 7F,
			// not the M1's 19, so the OS has no use for it and the memory is left alone. Every byte still
			// goes on the line, so a note sent after it sounds once the cable has carried it all, about
			// 17.4 s later.
			auto u = make();
			run(*u, 0.5);
			std::vector<uint8_t> big(53 * 1024, 0x00);
			big[0] = 0xf0, big[1] = 0x42, big[2] = 0x30, big[3] = 0x7f, big[4] = 0x50; // an All Data dump, for a model that isn't an M1
			big.back() = 0xf7;
			const auto a = run(*u, 18.4, {{0, juce::MidiMessage::createSysExMessage(big.data() + 1, int(big.size()) - 2)},
			                              {0, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))}});
			int at = 0;
			while (at < a.getNumSamples() && std::abs(a.getSample(0, at)) <= 0.01f)
				++at;
			const double sec = double(at) / kRate, due = big.size() * 10.0 / 31250 + plain / kRate;
			std::printf(at < a.getNumSamples() ? "    a note after %zu bytes of SysEx sounds %.2f s in (due at %.2f s)\n"
			                                   : "    a note after %zu bytes of SysEx: none in %.2f s (due at %.2f s)\n",
			            big.size(), sec, due);
			check(at < a.getNumSamples() && std::abs(sec - due) < 0.5, "a note after 53 K of SysEx (an All Data dump's most) sounds once the cable has carried it, at 31,250 baud");
		}
	}
	std::printf("\nFactory data\n");
	{
		const auto ram = make()->ram();
		auto text = [&](int at) { return std::string(ram.begin() + at, ram.begin() + at + 10); };
		std::printf("    program 00 [%s], combination 00 [%s], 99 [%s]\n", text(0xc820).c_str(), text(0x97b0).c_str(), text(0x97b0 + 99 * 124).c_str());
		check(text(0x97b0) == "FilmScore " && text(0x97b0 + 124) == "Pankala   ", "a new unit has Korg's combinations, not Init Combi");
		// drum kit 1's first keys (10 bytes an entry, the key first): the OS's plain kit has 24 26 28 2A
		check(ram[0x1c0c] == 0x18 && ram[0x1c16] == 0x1a && ram[0x1c20] == 0x1c && ram[0x1c2a] == 0x1d, "and Korg's drum kits");
		check((ram[0x1447] & 8) == 0, "EXCL on GLOBAL's MIDI FILTERING page is off, as the OS starts it");
		const double t0 = threadSeconds();
		auto again = make();
		std::printf("    another instance takes %.0f ms\n", 1000 * (threadSeconds() - t0));
	}
	std::printf("\nSleep\n");
	{
		auto q = make();
		run(*q, 0.5);
		auto quiet = run(*q, 1.0);
		check(q->asleep() && allZero(quiet, int(0.5 * kRate), quiet.getNumSamples()), "idle, it sleeps with exact zeros");
		auto a = run(*q, 2.0, note(0.0, 0.5, 64));
		check(!q->asleep() || peakDb(a, 0, int(0.5 * kRate)) > -30, "a note wakes it");
		auto fresh = make();
		run(*fresh, 0.5);
		run(*fresh, 1.0);
		auto b = run(*fresh, 2.0, note(0.0, 0.5, 64));
		const float pa = peakDb(a, 0, int(0.6 * kRate)), pb = peakDb(b, 0, int(0.6 * kRate));
		std::printf("    after sleep %.2f dB, never slept %.2f dB\n", pa, pb);
		check(std::abs(pa - pb) < 0.5f, "and sounds as it does without sleeping (peak within 0.5 dB)");
		auto tail = run(*q, 20.0);
		check(q->asleep(), "it goes back to sleep once the tail has gone");
	}
	std::printf("\nSessions\n");
	{
		auto a = make();
		auto ram = a->ram();
		ram[0xc820 + 5 * 143] = 'Q';
		a->setRam(ram);   // a power-on with that RAM
		run(*a, 0.3, {{0, juce::MidiMessage::programChange(1, 27)}});
		run(*a, 0.5);
		juce::MemoryBlock state;
		a->getStateInformation(state);
		auto b = make();
		b->setStateInformation(state.getData(), int(state.getSize()));
		auto c = make();
		c->setStateInformation(state.getData(), int(state.getSize()));
		check(b->ram().size() == ram.size() && b->ram()[size_t(0xc820 + 5 * 143)] == 'Q', "a session brings back the battery RAM");
		const auto rb = run(*b, 3.0, note(0.2, 1.0, 57));
		const auto rc = run(*c, 3.0, note(0.2, 1.0, 57));
		bool same = true;
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < rb.getNumSamples(); ++i)
				same = same && rb.getSample(ch, i) == rc.getSample(ch, i);
		check(same, "the same session and MIDI give the same output, bit for bit");
		run(*b, 0.1);
		std::printf("    LCD after load: [%s] [%s]\n", b->lcdLine(0).c_str(), b->lcdLine(1).c_str());
		check(b->lcdLine(0).find("Strings") != std::string::npos || b->lcdLine(1).find("Strings") != std::string::npos,
		      "and the program it was on (27 Strings)");
		// a session saved with model 1 (0.1.0, 0.1.1) keeps that sound, and is model 1 when saved again
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		check(xml != nullptr && xml->getIntAttribute("modelVersion") == 2, "a new instance is saved as model 2");
		juce::MemoryBlock old, oldRam;
		xml->setAttribute("modelVersion", 1);
		juce::AudioProcessor::copyXmlToBinary(*xml, old);
		xml->removeAttribute("board");   // a state from another version of the board boots from its RAM
		juce::AudioProcessor::copyXmlToBinary(*xml, oldRam);
		auto play = [&](const juce::MemoryBlock &s, int &savedAs, bool power) {
			auto u = make();
			u->setStateInformation(s.getData(), int(s.getSize()));
			if (power)
			{
				u->setPower(false);
				u->setPower(true);
				run(*u, 3.0);
			}
			juce::MemoryBlock again;
			u->getStateInformation(again);
			const auto x = juce::AudioProcessor::getXmlFromBinary(again.getData(), int(again.getSize()));
			savedAs = x != nullptr ? x->getIntAttribute("modelVersion") : 0;
			return run(*u, 1.5, note(0.2, 1.0, 57));
		};
		auto differ = [](const juce::AudioBuffer<float> &x, const juce::AudioBuffer<float> &y) {
			float d = 0, top = 0;
			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < x.getNumSamples(); ++i)
				{
					d = std::max(d, std::abs(x.getSample(ch, i) - y.getSample(ch, i)));
					top = std::max(top, std::abs(x.getSample(ch, i)));
				}
			return top > 0.001f ? d / top : 0.0f;
		};
		int m2 = 0, m1 = 0, m1ram = 0, m1power = 0;
		const auto now = play(state, m2, false), was = play(old, m1, false);
		play(oldRam, m1ram, false);
		play(old, m1power, true);
		check(m2 == 2 && m1 == 1 && m1ram == 1 && m1power == 1, "each is saved again as what it was, through its RAM alone and POWER too");
		check(differ(now, was) > 0.01f, "and a model 1 session doesn't play the new sound");
	}
	std::printf("\nMIDI OUT\n");
	{
		auto a = make();
		run(*a, 0.3);
		std::vector<juce::MidiMessage> out;
		auto pump = [&](double seconds) {
			const int n = int(seconds * kRate);
			for (int at = 0; at < n; at += kBlock) {
				juce::AudioBuffer<float> block(2, kBlock);
				juce::MidiBuffer midi;
				a->processBlock(block, midi);
				for (const auto m : midi)
					out.push_back(m.getMessage());
			}
		};
		// the pad: 2, then 7 (row 4 column 2, row 5 column 2)
		a->setPanelKey(4, 2, true);
		pump(0.1);
		a->setPanelKey(4, 2, false);
		pump(0.1);
		a->setPanelKey(5, 2, true);
		pump(0.1);
		a->setPanelKey(5, 2, false);
		pump(0.5);
		bool pc = false;
		for (const auto &m : out)
			if (m.isProgramChange() && m.getProgramChangeNumber() == 27)
				pc = true;
		std::printf("    %zu messages out; LCD [%s]\n", out.size(), a->lcdLine(0).c_str());
		check(pc, "picking program 27 on the panel sends program change 27");
	}
	testSync();
	std::printf("\nPOWER\n");
	{
		auto a = make();
		run(*a, 0.3, {{0, juce::MidiMessage::programChange(1, 27)}});
		run(*a, 0.3);
		a->setPower(false);
		const auto off = run(*a, 1.0, note(0.1, 0.5, 60));
		check(!a->powered() && allZero(off, 0, off.getNumSamples()) && a->panelState().lcd[0][0] == ' ', "off: silent, the LCD dark");
		juce::MemoryBlock state;
		a->getStateInformation(state);
		auto b = make();
		b->setStateInformation(state.getData(), int(state.getSize()));
		check(!b->powered(), "a session keeps it off");
		// on: the OS starts up in real time, as on the unit (a plugin load is warm instead)
		const auto up = powerOn(*a, "I00");
		std::printf("    after POWER on: the boot screen %.3f s, the Program screen %.3f s, a note first heard %.3f s; before the note the output %s; the slowest block %.0f %% of its time\n",
		            up.shown, up.program, up.sound, up.peak == 0.0f ? "is exact zeros" : ("peaks at " + juce::String(20 * std::log10(up.peak), 1) + " dBFS").toRawUTF8(), 100 * up.worst);
		check(up.shown >= 0 && up.shown < 0.5 && up.program > 1.0 && up.program < 3.0,
		      "on: it boots in real time, the boot screen (KORG Music Workstation M1), then the Program screen");
		check(up.sound > 1.0 && up.peak == 0.0f && std::abs(up.sound - up.program) < 0.1,
		      "silent through the start-up (exact zeros), though notes come in all along; the first heard as the Program screen comes up");
		const auto on = run(*a, 2.0, note(0.1, 0.5, 60));
		check(a->powered() && peakDb(on, 0, on.getNumSamples()) > -40, "then it plays");
		check(a->lcdLine(0).find("I00") != std::string::npos, "and comes up on program 00, as at a power-on");
		auto w = make();
		run(*w, double(kBlock) / kRate);
		std::printf("    a new instance's first block: [%s]\n", w->lcdLine(0).c_str());
		check(w->lcdLine(0).find("PROG  I00") != std::string::npos, "a plugin load is warm: the Program screen in its first block");
	}
	std::printf("\nWithout the preload\n");
	{
		auto a = make(false);
		check(a->romsLoaded() && !a->factoryPrograms(), "it loads, with the OS's own programs");
		auto r = run(*a, 2.0, note(0.5, 0.5, 60));
		check(peakDb(r, 0, r.getNumSamples()) > -60, "and plays");
	}
	std::printf("\nStress\n");
	{
		auto a = make();
		std::mt19937 rng(1234);
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		for (int i = 0; i < 1500; ++i) {
			const int at = int(std::uniform_real_distribution<double>(0.0, 30.0)(rng) * kRate);
			const int kind = int(rng() % 10), key = int(rng() % 128), val = int(rng() % 128);
			if (kind < 5)
				ev.push_back({at, juce::MidiMessage::noteOn(1, key, juce::uint8(std::max(1, val)))});
			else if (kind < 8)
				ev.push_back({at, juce::MidiMessage::noteOff(1, key)});
			else if (kind == 8)
				ev.push_back({at, juce::MidiMessage::pitchWheel(1, int(rng() % 16384))});
			else
				ev.push_back({at, rng() % 4 == 0 ? juce::MidiMessage::programChange(1, val % 100) : juce::MidiMessage::controllerEvent(1, int(rng() % 120), val)});
		}
		std::sort(ev.begin(), ev.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
		const auto r = run(*a, 32.0, ev);
		bool finite = true;
		float peak = 0;
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < r.getNumSamples(); ++i) {
				finite = finite && std::isfinite(r.getSample(ch, i));
				peak = std::max(peak, std::abs(r.getSample(ch, i)));
			}
		std::printf("    peak %.1f dBFS\n", 20 * std::log10(peak + 1e-30f));
		check(finite && peak < 4.0f, "30 s of random notes, bends, controllers and program changes: finite, under +12 dBFS");
		const auto m = run(*a, 1.0, {}, 1);
		check(std::isfinite(m.getSample(0, 100)), "a mono output works");
	}
	std::printf("\nMIDI OUT: the unit's own dump\n");
	{
		auto a = make();
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { a->midiOutBytes(b, n, m); }, KorgM1Processor::kMaxSysex);
	}
	{
		// The unit's biggest message is its All Data dump, one SysEx (F0 42 3n 19 50 ... F7) the size
		// of Korg's M1preld.syx, about 16 s on the cable. With EXCL on (GLOBAL's MIDI FILTERING, kept
		// in the battery RAM), an All Data dump request (F0 42 30 19 0F 00 F7, 00 the memory
		// allocation, as the dump's own sixth byte) has it send one, and the host gets it whole. Its
		// active sensing (FE) goes on meanwhile.
		auto a = make();
		auto ram = a->ram();
		ram[0x1447] |= 8;
		a->setRam(ram);
		run(*a, 4.0);
		MidiEvents out;
		auto pump = [&](double seconds, const std::vector<uint8_t> &in) {
			for (int at = 0; at < int(seconds * kRate); at += kBlock) {
				juce::AudioBuffer<float> block(2, kBlock);
				juce::MidiBuffer midi;
				if (at == 0 && !in.empty())
					midi.addEvent(in.data(), int(in.size()), 0);
				a->processBlock(block, midi);
				for (const auto m : midi)
					out.emplace_back(m.data, m.data + m.numBytes);
			}
		};
		const auto dumped = [&] { return std::any_of(out.begin(), out.end(), [](const std::vector<uint8_t> &e) { return e.size() > 4096; }); };
		double took = 0;
		for (int k = 0; k < 50 && !dumped(); ++k, took += 0.5)
			pump(0.5, k == 0 ? std::vector<uint8_t>{0xf0, 0x42, 0x30, 0x19, 0x0f, 0x00, 0xf7} : std::vector<uint8_t>{});
		pump(0.5, {});
		std::vector<std::vector<uint8_t>> sysex;
		int others = 0;
		for (const auto &e : out)
			if (e[0] == 0xf0)
				sysex.push_back(e);
			else if (e != std::vector<uint8_t>{0xfe})
				++others;
		const auto &file = g_files[12];
		const auto *ref = static_cast<const uint8_t *>(file.getData());
		const std::vector<uint8_t> head = {0xf0, 0x42, 0x30, 0x19, 0x50};
		const bool one = sysex.size() == 1 && others == 0 && std::equal(head.begin(), head.end(), sysex[0].begin()) && sysex[0].back() == 0xf7 &&
		                 std::all_of(sysex[0].begin() + 1, sysex[0].end() - 1, [](uint8_t b) { return b < 0x80; });
		int differ = 0;
		if (!sysex.empty() && sysex[0].size() == file.getSize())
			for (size_t i = 0; i < file.getSize(); ++i)
				differ += sysex[0][i] != ref[i];
		std::printf("    in %.1f s: %zu SysEx, the first %zu bytes, %d others but active sensing; Korg's M1preld.syx %zu bytes (%d differ)\n", took,
		            sysex.size(), sysex.empty() ? size_t(0) : sysex[0].size(), others, file.getSize(), differ);
		check(one, "an All Data dump request is answered with one SysEx, F0 42 30 19 50 to F7, and nothing else but active sensing");
		check(one && sysex[0].size() == file.getSize() && differ == 0, "every byte: Korg's All Data dump, which the unit holds");
	}
	std::printf(g_failures ? "\n%d checks failed.\n" : "\nAll checks passed.\n", g_failures);
	return g_failures ? 1 : 0;
}
