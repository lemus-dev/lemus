// Headless test of the Korg M1's processor: it boots with the factory programs, MIDI plays it,
// a session keeps the battery RAM, it sleeps with exact zeros and wakes, the same session and MIDI
// give the same output, POWER boots it in real time (timed; a load is warm), and random MIDI leaves
// it finite and bounded. Needs the ROMs from the private folder.
//
//   korgm1plugintest [--snapshot out.png [--rear | --whole] [--scale S] [--clean] [--out3] [--out4] [--song N]]
//   korgm1plugintest --patterns                  SYNC: PATTERN only
//   korgm1plugintest --save-state PROGRAM FILE   a new unit's state on factory program PROGRAM
//                                                (for scenes: private, as it holds Korg's programs)
#include "ArtworkPlaces.h"
#include "HardwareView.h"
#include "PluginProcessor.h"

#include "tests/patterns.h"
#include "tests/synclist.h"

#include <cmath>
#include <cstdio>
#include <ctime>
#include <map>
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
	// the bar's first pill
	const float x = lemus::panel::Bar::kLeft + lemus::panel::Bar::kSyncList / 2;
	const auto list = [&](KorgM1Processor &u, const juce::StringArray &settings) {
		korgm1::HardwareView view(u);
		view.setBounds(0, 0, korgm1::HardwareView::kWidth, korgm1::HardwareView::kHeight);
		const juce::Point<float> at(x, float(korgm1::HardwareView::kPanelHeight + korgm1::HardwareView::kHeight) / 2);
		lemus::test::syncListChecks(u, view, at, settings, check);
	};
	list(*p, {"OFF", "HOST", "PATTERN"});
	set(1);
	juce::MemoryBlock synced;
	p->getStateInformation(synced);
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	{
		auto app = make();
		app->setStateInformation(synced.getData(), int(synced.getSize()));
		run(*app, 0.5);
		check(ext(*app) == 0 && !app->synced(), "in the app: a DAW's session loads with SYNC off, on its own clock");
		list(*app, {"OFF", "PATTERN"});
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
	p->setPlayHead(nullptr);
}

// SYNC: PATTERN: notes play the songs (core/songplayer.h).
using lemus::test::PatternLab;
using lemus::test::PatternNote;
using lemus::test::PatternStep;

void setSwitch(KorgM1Processor &p, const char *id, bool on)
{
	p.params().getParameter(id)->setValueNotifyingHost(on ? 1.0f : 0.0f);
}

struct Key {
	int row, col;
};
constexpr Key kProg{1, 2}, kEditProg{1, 3}, kCombi{0, 4}, kEditCombi{0, 5}, kSeq{1, 4}, kGlobal{1, 5}, kInt{0, 2}, kUp{2, 0}, kDown{2, 1}, kRec{3, 2}, kStart{3, 3}, kPagePlus{6, 5};
constexpr Key kUnder[] = {{2, 2}, {2, 3}, {2, 4}, {2, 5}, {6, 0}, {6, 1}, {6, 2}, {6, 3}}; // A to H, under the LCD
constexpr Key number(int n) { return n < 5 ? Key{4, n} : Key{5, n - 5}; }

void press(KorgM1Processor &p, std::initializer_list<Key> keys, double each = 0.05)
{
	for (const auto &k : keys)
		for (const bool down : {true, false}) {
			p.setPanelKey(k.row, k.col, down);
			run(p, each);
		}
}

// What voices the OS starts: each one's sample and pitch.
struct Voices {
	uint8_t reg[32][8] = {};
	std::vector<int> on;
	void of(KorgM1Processor &p)
	{
		p.machineForTests().board().on_io = [this](bool write, uint16_t port, uint16_t v, bool) {
			if (!write || port < 0x1000 || port >= 0x1220)
				return;
			if (port < 0x1100)
				reg[(port & 0x7f) / 8][(port >> 1 & 3) | (port >> 5 & 4)] = uint8_t(v);
			else if (port >= 0x1200 && (v & 1) != 0) {
				const auto &r = reg[(port - 0x1200) / 2];
				on.push_back(int(((unsigned(r[2] | r[3] << 8) * 2654435761u) >> 8 ^ unsigned(r[5] | r[6] << 8 | r[7] << 16)) & 0xffffff));
			}
		};
	}
};

// Ten songs made on the panel, a bar of 16ths each, 16 times, on a program each; and what tells each step: 100 x song + step + 1.
struct Songs {
	std::vector<uint8_t> ram;
	std::map<int, int> steps;
};
const Songs &songs()
{
	static const Songs made = [] {
		Songs s;
		auto owned = make();
		auto &p = *owned;
		const auto &under = kUnder;
		const auto value = [&](int v) {
			for (const int to : {v ^ 128, v}) {
				p.setAdc(5, uint8_t(to));
				run(p, 0.08);
			}
		};
		const auto shown = [&](char what) {
			const auto l = p.lcdLine(1);
			return std::atoi(l.c_str() + (what == 'L' ? l.find(what) : l.rfind(what)) + 1);
		};
		const auto to = [&](char what, int want) {
			for (int i = 0; i < 20 && shown(what) != want; ++i)
				press(p, {shown(what) < want ? kUp : kDown});
		};
		press(p, {kSeq});
		for (int song = 0; song < korgm1::SongPlayer::kSongs; ++song) {
			press(p, {number(3), kPagePlus, under[0]}); // SONG INITIALIZE
			value(0);
			for (int k = 0; k < song; ++k)
				press(p, {kUp});
			press(p, {under[6]});
			run(p, 0.2);
			if (p.lcdLine(1).find("Sure") != std::string::npos) // (it asks where the song has something)
				press(p, {under[6]});
			run(p, 0.3);
			press(p, {number(4), under[1]}); // TRACK PARAMETER: its program
			value(15 + 10 * song); // (below that it's OFF)
			press(p, {kInt});
			press(p, {number(6), under[0]}); // PATTERN REAL TIME REC, in 16ths
			value(230);
			to('P', 90 + song);
			press(p, {under[1]});
			value(185);
			press(p, {kRec, kStart});
			for (int k = 0; k < 16; ++k) {
				const int note = 36 + (k * 7 + song * 3) % 48;
				run(p, k == 0 ? 0.02 : 0.065);
				p.panelNote(note, 100);
				run(p, 0.06);
				p.panelNote(note, 0);
			}
			run(p, 0.09);
			press(p, {kStart, number(5), under[2]}); // PUT it in bar 1
			value(230);
			to('P', 90 + song);
			press(p, {under[6], kPagePlus}); // MEASURE COPY
			for (int bars = 1; bars < 16; bars *= 2) {
				press(p, {under[3]});
				value((bars - 1) * 256 / 250);
				to('L', bars);
				press(p, {under[5]});
				value(bars * 256 / 250);
				to('M', bars + 1);
				press(p, {under[6]});
				run(p, 0.3);
				press(p, {under[3]});
			}
		}
		press(p, {number(0), kSeq});
		s.ram = p.ram();
		std::map<int, int> twice;
		for (int song = 0; song < korgm1::SongPlayer::kSongs; ++song) { // each on the M1's own clock, from START
			auto q = make();
			q->setRam(s.ram);
			press(*q, {kSeq, number(0), under[1]});
			q->setAdc(5, 0x80);
			run(*q, 0.1);
			q->setAdc(5, 0);
			run(*q, 0.3);
			for (int k = 0; k < song; ++k)
				press(*q, {kUp}, 0.2);
			Voices voices;
			voices.of(*q);
			run(*q, 0.3);
			voices.on.clear();
			q->setPanelKey(kStart.row, kStart.col, true);
			int step = -1, quiet = 100;
			for (int ms = 0; ms < 3000 && step < 16; ms += 10) {
				run(*q, 0.01);
				if (!voices.on.empty() && quiet >= 6)
					if (++step < 16) {
						s.steps[voices.on[0]] = 100 * song + step + 1;
						++twice[voices.on[0]];
					}
				quiet = voices.on.empty() ? quiet + 1 : 0;
				voices.on.clear();
			}
			q->machineForTests().board().on_io = {};
		}
		check(s.steps.size() == 160 && std::all_of(twice.begin(), twice.end(), [](const auto &t) { return t.second == 1; }), "ten songs made on the panel, no step like another");
		return s;
	}();
	return made;
}

// A patternUnit with these songs, or with `ram`.
lemus::test::PatternUnit patternUnit()
{
	auto owned = make();
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	p->setRam(songs().ram);
	p->setRateAndBufferSizeDetails(PatternLab::kRate, 512);
	p->prepareToPlay(PatternLab::kRate, 512);
	for (int song = 0; song < korgm1::SongPlayer::kSongs; ++song) {
		unit.tunes.emplace_back();
		for (int k = 0; k < 16; ++k)
			unit.tunes.back().push_back(100 * song + k + 1);
	}
	setSwitch(*p, KorgM1Processor::kPatternsId, true);
	p->timerCallback();
	run(*p, 0.5);
	const auto voices = std::make_shared<Voices>();
	const auto of = std::make_shared<korgm1::Machine *>(nullptr); // (a session loaded is another machine)
	unit.p = std::move(owned);
	unit.late = korgm1::SongPlayer::late(PatternLab::kRate) / PatternLab::kRate + 0.005;
	unit.early = 0.0035;
	unit.behind = 0.0065;
	unit.cut = unit.late + 0.002;
	unit.ready = 0.5;
	unit.whole = true;
	unit.runs = [p] { return korgm1::SongPlayer::running(p->machineForTests().board()); };
	unit.keys = {[p](bool down) { p->setPanelKey(kStart.row, kStart.col, down); }};
	const double own = p->machineForTests().latencySamples();
	unit.steps = [p, voices, of, own](int n, const juce::MidiBuffer &, const auto &tell) {
		if (*of != &p->machineForTests()) {
			*of = &p->machineForTests();
			voices->of(*p);
		}
		for (const int code : voices->on)
			if (const auto it = songs().steps.find(code); it != songs().steps.end())
				tell(n + int(own), it->second);
		voices->on.clear();
	};
	return unit;
}

void testPatterns()
{
	std::printf("\nSYNC: PATTERN\n");
	const auto say = [](bool ok, const juce::String &what) { check(ok, what.toRawUTF8()); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), patternUnit, say);
	lemus::test::patternChecks(patternUnit, say);
	constexpr double step = PatternLab::kStep;
	const auto unitOf = [](PatternLab &lab) -> KorgM1Processor & { return static_cast<KorgM1Processor &>(*lab.unit.p); };
	const auto plays = [&](PatternLab &lab, int song, double late = 0, bool own = false) { // a note plays its song, on time from the first step (or that is so late at most); `own`: the unit plays one until then
		std::vector<PatternStep> want;
		lab.plays(want, song, 0.1, 5);
		auto came = lab.run({{0.1, 24 + song, true}, {0.1 + 4.5 * step, 24 + song, false}}, 1.0);
		if (own)
			came.erase(came.begin(), std::find_if(came.begin(), came.end(), [&](const auto &s) { return s.t > 0.1 - lab.unit.cut + 0.03; }));
		if (late > 0 && !came.empty() && came[0].note == want[0].note && came[0].t < 0.1 + late) // (it catches up)
			for (size_t k = 0; k < std::min(want.size(), came.size()) && want[k].t < came[0].t + 0.05; ++k)
				want[k].t = came[k].t;
		return lab.same(came, want) && !lab.unit.runs();
	};
	const auto pressed = [&](PatternLab &lab, Key k) {
		for (const bool down : {true, false}) {
			unitOf(lab).setPanelKey(k.row, k.col, down);
			lab.run({}, down ? 0.06 : 0.2);
		}
	};
	const auto ramOf = [&](PatternLab &lab, int at) { return int(unitOf(lab).machineForTests().board().ram()[size_t(at)]); };
	const auto stored = [&](PatternLab &lab) { // songs, patterns, programs, combinations and drum kits: all but the OS's own workings
		const auto ram = unitOf(lab).ram();
		return std::vector<uint8_t>(ram.begin() + 0x4630, ram.end());
	};
	const auto keysUp = [&](PatternLab &lab) {
		const auto &rows = unitOf(lab).machineForTests().board().switches;
		return std::all_of(std::begin(rows), std::end(rows), [](uint8_t r) { return (r & 0x3f) == 0x3f; });
	};
	const auto onlyOf = [&](PatternLab &lab, const auto &came, int song) {
		const auto &own = lab.unit.tunes[size_t(song)];
		return std::all_of(came.begin(), came.end(), [&](const auto &s) { return std::find(own.begin(), own.end(), s.note) != own.end(); });
	};
	constexpr int kSongAt = 0x2c58, kModeAt = 0x0b11, kRecAt = 0x2c71, kExtAt = 0x3926;
	{
		// Whatever the panel is at, a session saved in it too: a note plays, and nothing stored changes.
		struct Mode {
			const char *name;
			std::vector<Key> keys;
			int mode; // the OS's number for it
		};
		const Mode modes[] = {{"the sequencer", {kSeq}, 6},
		                      {"another song", {kSeq, kUnder[1], kUp, kUp, kUp}, 6},
		                      {"the sequencer set to punch in", {kSeq, kUnder[0], kUp}, 6},
		                      {"that with REC pressed", {kSeq, kUnder[0], kUp, kRec}, 6},
		                      {"the pattern page", {kSeq, number(6)}, 6},
		                      {"MEASURE COPY", {kSeq, number(5), kPagePlus}, 6},
		                      {"the sequencer with REC pressed", {kSeq, kRec}, 6},
		                      {"a song playing on its own clock", {kSeq, kStart}, 6},
		                      {"a pattern playing", {kSeq, number(6), kStart}, 6},
		                      {"a recording", {kSeq, kRec, kStart}, 6},
		                      {"PROG", {kProg}, 2},
		                      {"EDIT PROG", {kProg, kEditProg}, 3},
		                      {"COMBI", {kCombi}, 0},
		                      {"EDIT COMBI", {kCombi, kEditCombi}, 1},
		                      {"GLOBAL", {kGlobal}, 4}};
		for (const auto &mode : modes) {
			PatternLab lab(patternUnit()), opened(patternUnit());
			auto &p = unitOf(lab);
			setSwitch(p, KorgM1Processor::kPatternsId, false);
			lab.run({}, 0.4);
			for (const auto &k : mode.keys)
				pressed(lab, k);
			const int there = ramOf(lab, kModeAt);
			const bool recording = juce::String(mode.name) == "a recording";
			auto was = stored(lab);
			setSwitch(p, KorgM1Processor::kPatternsId, true);
			juce::MemoryBlock saved;
			p.getStateInformation(saved);
			setSwitch(unitOf(opened), KorgM1Processor::kPatternsId, false);
			opened.run({}, 0.1);
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			bool ok = there == mode.mode && opened.unit.p->getLatencySamples() == p.getLatencySamples();
			if (!ok)
				std::printf("      in mode %d, %d and %d samples late: [%s|%s]\n", there, p.getLatencySamples(), opened.unit.p->getLatencySamples(), p.lcdLine(0).c_str(), p.lcdLine(1).c_str());
			for (auto *l : {&lab, &opened}) {
				l->run({}, 1.5);
				if (recording) // (what was recorded until then stays)
					was = stored(*l);
				const bool then = plays(*l, 8) && plays(*l, 7), kept = stored(*l) == was, own = (ramOf(*l, kExtAt) & 2) == 0 && (ramOf(*l, kRecAt) & 1) == 0;
				if (!then || !kept || !own)
					std::printf("      %s: then %d, kept %d, on its own clock and REC off %d [%s]\n", l == &lab ? "itself" : "opened", then, kept, own, unitOf(*l).lcdLine(0).c_str());
				ok = ok && then && kept && own;
			}
			say(ok, "PATTERN from " + juce::String(mode.name) + ", and a session saved in it: notes play their songs, and nothing stored changes");
		}
	}
	{
		// A session saved at any moment as a note plays: nothing goes on, no key stays down, and nothing stored changes.
		bool ok = true;
		PatternLab opened(patternUnit());
		for (int k = 0; k < 24; ++k) {
			PatternLab lab(patternUnit());
			const auto was = stored(lab);
			const double after = 0.011 * (k + 1);
			lab.run({{0.1, 24 + k % 10, true}}, 0.1 + after);
			juce::MemoryBlock saved;
			lab.unit.p->getStateInformation(saved);
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			opened.unit.steps(0, {}, [](int, int) {});
			const auto came = opened.run({}, 1.0); // (a step the unit was already starting comes at once)
			const double at = 0.015 - opened.unit.p->getLatencySamples() / PatternLab::kRate;
			const bool silent = std::all_of(came.begin(), came.end(), [&](const auto &s) { return s.t < at; }) && !opened.unit.runs();
			const bool up = keysUp(opened), then = plays(opened, 3), kept = stored(opened) == was, own = (ramOf(opened, kExtAt) & 2) == 0;
			if (!silent || !up || !then || !kept || !own)
				std::printf("      %.1f ms after the note: silent %d (%zu steps, the last at %.1f ms), keys up %d, then %d, kept %d, on its own clock %d\n", after * 1000, silent, came.size(), came.empty() ? 0.0 : (came.back().t - at + 0.015) * 1000, up, then, kept, own);
			ok = ok && silent && up && then && kept && own;
		}
		say(ok, "a session saved as a note plays opens silent, no key down and on its own clock, and nothing stored changes");
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing.
		PatternLab lab(patternUnit());
		auto &p = unitOf(lab);
		for (const bool host : {true, false}) {
			lab.run({{0.0, 24 + 6, true}}, 0.45);
			setSwitch(p, KorgM1Processor::kSyncId, host);
			setSwitch(p, KorgM1Processor::kPatternsId, false);
			lab.playing = [](double) { return false; }; // (HOST would start it again at once)
			lab.run({}, 0.6);
			const bool stopped = !lab.unit.runs() && p.panelState().song < 0;
			lab.playing = [](double) { return true; };
			if (!host)
				pressed(lab, kStart);
			const auto came = lab.run({}, 3.0);
			const int bit = ramOf(lab, kExtAt) & 2;
			say(stopped && ramOf(lab, 0x3a44) == 1 && came.size() > 12 && onlyOf(lab, came, 6) && (bit != 0) == host,
			    host ? "SYNC from PATTERN to HOST under a held key: stopped, and the song plays with the DAW" : "SYNC from PATTERN to OFF under a held key: stopped, on its own clock, and START plays the song");
			setSwitch(p, KorgM1Processor::kPatternsId, true);
			setSwitch(p, KorgM1Processor::kSyncId, false);
			lab.run({}, 0.6);
			check(!lab.unit.runs() && plays(lab, 4) && (ramOf(lab, kExtAt) & 2) == 0, "and back on PATTERN it is silent until the next note plays");
		}
		// The panel between notes. A note takes over from all of it.
		pressed(lab, kUnder[1]), pressed(lab, kUp), pressed(lab, kUp);
		const bool picked = ramOf(lab, kSongAt) == 6;
		pressed(lab, kStart);
		const auto own = lab.run({}, 1.0);
		const bool its = lab.unit.runs() && own.size() > 5 && onlyOf(lab, own, 6);
		if (!picked || !its)
			std::printf("      song %d, runs %d, %zu steps [%s|%s]\n", ramOf(lab, kSongAt), lab.unit.runs(), own.size(), p.lcdLine(0).c_str(), p.lcdLine(1).c_str());
		check(picked && its && plays(lab, 9, 0, true), "between notes START plays the song picked on the panel, on the M1's own clock, and the next note plays all the same");
		pressed(lab, kProg);
		check(ramOf(lab, kModeAt) == 2 && plays(lab, 2, 0.4) && plays(lab, 1), "PROG between notes: the next one plays, late, and the one after it on time");
		p.setPanelKey(kGlobal.row, kGlobal.col, true); // held through a note: as if it weren't
		lab.run({}, 0.3);
		const bool held = plays(lab, 5, 0.4);
		p.setPanelKey(kGlobal.row, kGlobal.col, false);
		lab.run({}, 0.3);
		check(held && plays(lab, 0, 0.4), "a key held as a note comes doesn't get in its way");
	}
	{
		// A note held as SYNC goes to PATTERN ends when it is let go; between songs it sleeps.
		PatternLab lab(patternUnit());
		auto &p = unitOf(lab);
		setSwitch(p, KorgM1Processor::kPatternsId, false);
		run(p, 0.5);
		const float before = peakDb(run(p, 0.5, {{0, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))}}), 0, int(0.5 * kRate));
		setSwitch(p, KorgM1Processor::kPatternsId, true);
		run(p, 0.5);
		run(p, 0.1, {{0, juce::MidiMessage::noteOff(1, 60)}});
		run(p, 12.0);
		const bool slept = p.asleep() && before > -40;
		const bool next = plays(lab, 3);
		run(p, 12.0);
		check(slept && next && p.asleep(), "a note held as SYNC goes to PATTERN ends as it is let go, and between songs it sleeps");
	}
	{
		// The unit on another song than the note's as it starts, and the note let go before that is seen: it stops all the same.
		PatternLab lab(patternUnit());
		const bool before = plays(lab, 2);
		auto &ram = unitOf(lab).machineForTests().board().ram();
		int wrong = 0;
		bool up = false; // it plays
		lab.also = [&](int64_t s, int, juce::MidiBuffer &m) {
			if (s == 0) // (a DAW's own, such as Logic's at Play)
				m.addEvent(juce::MidiMessage::createSysExMessage("\x7f\x7f\x08\x02", 4), 0);
			if (!up && ram[size_t(kSongAt)] == 7)
				ram[size_t(kSongAt)] = 3, ++wrong;
			up = up || (wrong > 0 && ram[0x3a44] == 1 && (ram[0x43d3] & 1) != 0);
		};
		const auto came = lab.run({{0.1, 24 + 5, true}, {0.15, 24 + 5, false}, {0.15, 24 + 7, true}, {0.16, 24 + 7, false}}, 2.0); // (7 has to wait for 5's start)
		lab.also = {};
		check(before && wrong > 0 && up && !lab.unit.runs() && !came.empty() && came.size() < 3 && came.front().note == lab.unit.tunes[7].front() && onlyOf(lab, came, 7) && plays(lab, 8), "a short note as the unit comes up on another song: its own plays, and stops");
	}
	{
		// A song with nothing in it is silent, by itself and after another; the note after it plays.
		PatternLab lab(patternUnit());
		auto &p = unitOf(lab);
		press(p, {kSeq, number(3), kPagePlus, kUnder[0]});
		for (const int v : {128, 0}) {
			p.setAdc(5, uint8_t(v));
			run(p, 0.1);
		}
		press(p, {kUp, kUp, kUnder[6]});
		run(p, 0.2);
		press(p, {kUnder[6], number(0)});
		run(p, 0.5);
		lab.unit.steps(0, {}, [](int, int) {});
		const auto one = lab.run({{0.1, 24 + 2, true}, {1.0, 24 + 2, false}}, 1.5);
		std::vector<PatternStep> want;
		lab.plays(want, 8, 0.1, 6);
		for (auto s = want.rbegin(); s != want.rend() && s->t > 0.1 + 6 * step - lab.unit.cut; ++s)
			s->maybe = true;
		const bool after = lab.same(lab.run({{0.1, 24 + 8, true}, {0.1 + 6 * step, 24 + 2, true}, {0.2 + 6 * step, 24 + 8, false}, {1.5, 24 + 2, false}}, 2.0), want);
		if (!one.empty())
			std::printf("      %zu steps from it\n", one.size());
		check(one.empty() && after && plays(lab, 9), "a song with nothing in it is silent, by itself and after another, and the next note plays");
	}
	{
		// A new unit: the factory's songs.
		const auto fresh = make();
		setSwitch(*fresh, KorgM1Processor::kPatternsId, true);
		run(*fresh, 0.5);
		const auto was = fresh->ram();
		bool ok = true, heard = false;
		for (const int n : {24, 28, 33}) {
			const float db = peakDb(run(*fresh, 3.0, {{0, juce::MidiMessage::noteOn(10, n, juce::uint8(100))}}), 0, int(3.0 * kRate));
			heard = heard || db > -30;
			ok = ok && fresh->panelState().song == (n == 33 ? -1 : n - 24); // (the last has nothing in it)
			run(*fresh, 0.3, {{0, juce::MidiMessage::noteOff(10, n)}});
			ok = ok && !korgm1::SongPlayer::running(fresh->machineForTests().board()) && fresh->panelState().song < 0;
		}
		const auto is = fresh->ram();
		check(ok && heard && std::equal(was.begin() + 0x4630, was.end(), is.begin() + 0x4630), "on a new unit notes play Korg's own songs, and nothing hangs or changes");
	}
	{
		// POWER off and on under held keys: silent until the next note, from the moment its OS is up.
		PatternLab lab(patternUnit());
		auto &p = unitOf(lab);
		lab.run({{0.0, 24 + 5, true}}, 0.45);
		p.setPower(false);
		lab.run({{0.1, 24 + 6, true}, {0.2, 24 + 5, false}}, 0.3);
		const bool dark = p.panelState().song < 0;
		p.setPower(true);
		const auto early = lab.run({{1.0, 24 + 1, true}, {1.6, 24 + 1, false}, {2.0, 24 + 2, true}}, 4.0); // (it starts up for 2.6 s)
		check(dark && early.empty() && !lab.unit.runs() && plays(lab, 7, 0.4) && plays(lab, 8), "POWER off and on under held keys: silent until the next note plays, once it has started up");
	}
	{
		// Anything at all: notes, the panel, POWER, SYNC, the DAW and its tempo. Afterwards it stops, and a note plays. (Not REC and G,
		// its EXEC: they'd erase the songs.)
		PatternLab lab(patternUnit());
		auto &p = unitOf(lab);
		struct Head : juce::AudioPlayHead {
			bool playing = false;
			double ppq = 0, bpm = 120;
			juce::Optional<PositionInfo> getPosition() const override
			{
				PositionInfo i;
				i.setIsPlaying(playing);
				i.setPpqPosition(ppq);
				i.setBpm(bpm);
				return i;
			}
		} head;
		p.setPlayHead(&head);
		juce::Random rng(45);
		bool ok = true;
		const auto play = [&](int n, juce::MidiBuffer &midi) {
			juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), n);
			buf.clear();
			p.processBlock(buf, midi);
			for (int i = 0; i < n; ++i)
				ok = ok && std::isfinite(buf.getSample(0, i));
			head.ppq += head.playing ? n / PatternLab::kRate * head.bpm / 60 : 0;
		};
		for (int k = 0; k < 8000; ++k) {
			const auto one = [&](int in) { return rng.nextInt(in) == 0; };
			if (one(8))
				if (const int row = rng.nextInt(7), col = rng.nextInt(6); !(row == kRec.row && col == kRec.col) && !(row == kUnder[6].row && col == kUnder[6].col))
					p.setPanelKey(row, col, rng.nextBool());
			if (one(50))
				p.setAdc(rng.nextInt(8), uint8_t(rng.nextInt(256)));
			if (one(200))
				setSwitch(p, one(2) ? KorgM1Processor::kPatternsId : KorgM1Processor::kSyncId, rng.nextInt(4) > 0);
			if (one(800))
				p.setPower(!p.powered());
			if (one(50))
				head.playing = !head.playing;
			if (one(50))
				head.bpm = 30 + 270 * rng.nextDouble();
			if (one(100))
				head.ppq = 64 * rng.nextDouble();
			const int n = 1 + rng.nextInt(one(3) ? 16 : 512);
			juce::MidiBuffer midi;
			for (int e = rng.nextInt(4); e > 0; --e) {
				const int which = 20 + rng.nextInt(20);
				midi.addEvent(one(2) ? juce::MidiMessage::noteOn(1, which, juce::uint8(100)) : juce::MidiMessage::noteOff(1, which), rng.nextInt(n));
			}
			play(n, midi);
		}
		p.setPower(true);
		for (int row = 0; row < 7; ++row)
			for (int col = 0; col < 6; ++col)
				p.setPanelKey(row, col, false);
		setSwitch(p, KorgM1Processor::kSyncId, false);
		head.playing = false;
		head.bpm = 120;
		const auto quiet = [&](double seconds, std::initializer_list<juce::MidiMessage> first) {
			juce::MidiBuffer midi;
			for (const auto &e : first)
				midi.addEvent(e, 0);
			for (int s = 0; s < int(seconds * 48000); s += 512, midi.clear())
				play(512, midi);
			return p.panelState().song;
		};
		setSwitch(p, KorgM1Processor::kPatternsId, true);
		quiet(4.0, {juce::MidiMessage::allNotesOff(1)});
		const bool stopped = !lab.unit.runs();
		const int on = quiet(1.0, {juce::MidiMessage::noteOn(1, 24 + 7, juce::uint8(100))});
		const bool ran = lab.unit.runs();
		const int off = quiet(1.0, {juce::MidiMessage::noteOff(1, 24 + 7)});
		const bool all = ok && stopped && ran && on == 7 && !lab.unit.runs() && off < 0 && keysUp(lab);
		if (!all)
			std::printf("      finite %d, stopped %d, ran %d as %d, then %d, keys up %d: [%s]\n", ok, stopped, ran, on, off, keysUp(lab), p.lcdLine(0).c_str());
		check(all, "8000 blocks of anything at all: afterwards it stops, and a note plays its song");
		p.setPlayHead(nullptr);
	}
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

	if (argc > 1 && juce::String(argv[1]) == "--patterns") {
		testPatterns();
		std::printf(g_failures ? "\n%d checks failed.\n" : "\nAll checks passed.\n", g_failures);
		return g_failures ? 1 : 0;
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
		for (int i = 3; i + 1 < argc; ++i)   // --song N: SYNC on PATTERN, a note playing song N
			if (juce::String(argv[i]) == "--song") {
				shown->params().getParameter(KorgM1Processor::kPatternsId)->setValueNotifyingHost(1.0f);
				run(*shown, 0.5);
				run(*shown, 2.0, {{0, juce::MidiMessage::noteOn(1, KorgM1Processor::kPatternNote + juce::String(argv[i + 1]).getIntValue(), juce::uint8(100))}});
			}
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
	testPatterns();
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
