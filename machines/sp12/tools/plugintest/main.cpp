// sp12plugintest: the machine's processor headless. Boot, MIDI, the pads, sleep (exact zeros,
// wakes, the same sound after), POWER, the session state, the channel outputs, random settings
// and a long run; --panel FILE.png renders the editor (and --rear, --help, --voice: without the
// program ROMs, --keys 20,38,26: matrix keys pressed first, with it, --scale S: S screen pixels a
// view pixel, 2 by default, --cables 1,4,9: cables in those output jacks, 9 = METR OUT, --on 1:
// the host's outputs of those jacks on, --pattern N: SYNC on PATTERN and note N held). --patterns: the SYNC: PATTERN checks alone.
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <random>
#include <tuple>

namespace {

int g_fail = 0;
void check(bool ok, const char *what)
{
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++g_fail;
}

std::vector<juce::MemoryBlock> load()
{
	const char *names[10] = {"sp12a26.bin", "sp12b26.bin", "sp12ms1.bin", "sp12ms2.bin", "sp12ms3.bin",
	                         "sp12ms4.bin", "sp12ls12.bin", "sp12ls34.bin", "sp12logri_ic88.bin", "hd44780_a00.bin"};
	std::vector<juce::MemoryBlock> v;
	for (const char *n : names) {
		juce::MemoryBlock b;
		juce::File(juce::String(SP12_ROM_DIR) + "/" + n).loadFileAsData(b);
		v.push_back(b);
	}
	return v;
}

SP12Processor::Images imagesOf(const std::vector<juce::MemoryBlock> &v)
{
	SP12Processor::Images im;
	im.programA = &v[0];
	im.programB = &v[1];
	for (size_t i = 0; i < 6; ++i)
		im.sound[i] = &v[2 + i];
	im.logProm = &v[8];
	im.lcdFont = &v[9];
	return im;
}

constexpr double kRate = 48000;
// the hiss's peak at the outputs stays under 0.3 mV (bounds in volts: the outputs' full scale is a
// level choice, core/analog.h)
const float kHissCeil = float(3e-4 / sp12::Analog::kOutVoltsFullScale);
constexpr int kBlock = 512;

struct Run {
	std::vector<float> l;
	int asleepBlocks = 0, blocks = 0;
};

// n seconds of the processor, MIDI events at (seconds, message).
Run run(SP12Processor &p, double seconds, const std::vector<std::pair<double, juce::MidiMessage>> &events = {})
{
	Run r;
	juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels() + 2, kBlock);
	const int total = int(seconds * kRate);
	for (int at = 0; at < total; at += kBlock) {
		const int n = std::min(kBlock, total - at);
		juce::AudioBuffer<float> view(buf.getArrayOfWritePointers(), buf.getNumChannels(), 0, n);
		view.clear();
		juce::MidiBuffer midi;
		for (const auto &[t, m] : events) {
			const int pos = int(t * kRate) - at;
			if (pos >= 0 && pos < n)
				midi.addEvent(m, pos);
		}
		p.processBlock(view, midi);
		for (int i = 0; i < n; ++i)
			r.l.push_back(view.getSample(0, i));
		r.asleepBlocks += p.asleep() ? 1 : 0;
		++r.blocks;
	}
	return r;
}

float peakOf(const std::vector<float> &x, size_t from = 0, size_t to = SIZE_MAX)
{
	float p = 0;
	for (size_t i = from; i < std::min(to, x.size()); ++i)
		p = std::max(p, std::fabs(x[i]));
	return p;
}

// A host's transport: 4/4, a loop if set, wrapping at a block's end.
struct Host : juce::AudioPlayHead {
	double ppq = 0, bpm = 120, loopStart = 0, loopEnd = 0;
	bool playing = false, looping = false;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo i;
		i.setIsPlaying(playing);
		i.setPpqPosition(ppq);
		i.setBpm(bpm);
		i.setTimeSignature(TimeSignature{4, 4});
		i.setPpqPositionOfLastBarStart(std::floor(ppq / 4) * 4);
		i.setIsLooping(looping);
		i.setLoopPoints(LoopPoints{loopStart, loopEnd});
		return i;
	}
	void advance(int n)
	{
		if (!playing)
			return;
		ppq += n / kRate * bpm / 60.0;
		if (looping && ppq >= loopEnd)
			ppq -= loopEnd - loopStart;
	}
};

// n seconds with the host's transport moving.
std::vector<float> runHost(SP12Processor &p, Host &h, double seconds)
{
	std::vector<float> l;
	juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels() + 2, kBlock);
	p.setPlayHead(&h);
	const int total = int(seconds * kRate);
	for (int at = 0; at < total; at += kBlock) {
		const int n = std::min(kBlock, total - at);
		juce::AudioBuffer<float> view(buf.getArrayOfWritePointers(), buf.getNumChannels(), 0, n);
		view.clear();
		juce::MidiBuffer midi;
		p.processBlock(view, midi);
		h.advance(n);
		for (int i = 0; i < n; ++i)
			l.push_back(view.getSample(0, i));
	}
	p.setPlayHead(nullptr);
	return l;
}

// Where sounds start: a sample over `level` after `quiet` seconds under it.
std::vector<double> onsets(const std::vector<float> &x, float level = 0.01f, double quiet = 0.2)
{
	std::vector<double> t;
	size_t lastLoud = 0;
	bool any = false;
	for (size_t i = 0; i < x.size(); ++i)
		if (std::fabs(x[i]) > level) {
			if (!any || double(i - lastLoud) / kRate > quiet)
				t.push_back(double(i) / kRate);
			lastLoud = i;
			any = true;
		}
	return t;
}

std::vector<std::pair<double, juce::MidiMessage>> note(double t, int n, int vel = 110)
{
	return {{t, juce::MidiMessage::noteOn(1, n, uint8_t(vel))}, {t + 0.05, juce::MidiMessage::noteOff(1, n)}};
}

juce::ValueTree stateOf(const juce::MemoryBlock &m)
{
	auto xml = juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize()));
	return xml != nullptr ? juce::ValueTree::fromXml(*xml) : juce::ValueTree();
}

// SYNC: PATTERN (host/PatternNotes.h, core/patternplayer.h): an SP-12 for the shared checks (tests/patterns.h). Which event the
// OS plays tells whose step it is: 64A7 points at it until the next clock, and 643E goes on from it.
using lemus::test::PatternLab;
using lemus::test::PatternStep;
void setSwitch(SP12Processor &p, const char *id, bool on) { p.params().getParameter(id)->setValueNotifyingHost(on ? 1.0f : 0.0f); }
uint8_t &ramAt(SP12Processor &p, int a) { return p.unitForTests().board().ram()[size_t(a - 0x6000)]; }
lemus::test::PatternUnit patternUnit(const std::vector<juce::MemoryBlock> &roms)
{
	auto owned = std::make_unique<SP12Processor>(imagesOf(roms));
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	p->waitForBoot();
	p->setRateAndBufferSizeDetails(PatternLab::kRate, 512);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 0.1);
	// the segments (docs/research.md): a sound on every 16th
	struct Seen {
		std::vector<int> notes = std::vector<int>(0x10000), after = std::vector<int>(0x10000);
		int played = 0, next = 0;
		bool told = false;
	} seen;
	juce::Random rnd(3);
	int at = 0x7194;
	const auto put = [&](int v) { ramAt(*p, at++) = uint8_t(v); };
	unit.tunes.resize(sp12::PatternPlayer::kPatterns);
	for (int k = 0; k < sp12::PatternPlayer::kPatterns; ++k) {
		const int length = 3 + rnd.nextInt(14), entry = 0x6f04 + 2 * (k + 1);
		ramAt(*p, entry) = uint8_t(at);
		ramAt(*p, entry + 1) = uint8_t(at >> 8);
		for (const int v : {0, 4, 6 * length & 255, 6 * length >> 8})
			put(v);
		for (int s = 0; s < length; ++s) {
			unit.tunes[size_t(k)].push_back(1 + k * 16 + s);
			seen.notes[size_t(at)] = 1 + k * 16 + s;
			seen.after[size_t(at)] = at + 2;
			put((6 * s & 63) << 2 | 2);
			put(0x80 | rnd.nextInt(24));
		}
		put((6 * length & 63) << 2 | 1);
	}
	ramAt(*p, 0x6f00) = uint8_t(at);
	ramAt(*p, 0x6f01) = uint8_t(at >> 8);
	setSwitch(*p, SP12Processor::kPatternsId, true);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 0.5);
	unit.p = std::move(owned);
	unit.group = sp12::PatternPlayer::kPatterns;
	unit.late = sp12::PatternPlayer::late(PatternLab::kRate) / PatternLab::kRate;
	unit.early = 0.0025;
	unit.behind = 0.0045;
	unit.cut = 0.020;
	unit.ready = 0.5;
	unit.whole = true;
	unit.runs = [p] { return sp12::PatternPlayer::running(p->unitForTests().board()); };
	unit.keys = {[p](bool down) { p->setKey(9, down); }}; // RUN/STOP
	unit.steps = [p, seen](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		const auto word = [&](int a) { return ramAt(*p, a) | ramAt(*p, a + 1) << 8; };
		const auto step = [&](int a) { tell(n + p->unitForTests().latency(), seen.notes[size_t(a)]); }; // (643E at its first byte, 64A7 past that)
		const int next = word(0x643e), played = ramAt(*p, 0x64a8) != 0 ? word(0x64a7) : 0;
		if (played != seen.played && played != 0)
			step(played - 1), seen.told = true;
		if (next != seen.next) {
			if (!seen.told && seen.after[size_t(seen.next)] == next)
				step(seen.next);
			seen.told = seen.told && played - 1 == next; // (started again on it in the meantime)
		}
		seen.played = played;
		seen.next = next;
	};
	return unit;
}

void testPatterns(const std::vector<juce::MemoryBlock> &roms)
{
	std::printf("SYNC: PATTERN\n");
	const auto makeUnit = [&] { return patternUnit(roms); };
	const auto say = [](bool ok, const juce::String &what) { check(ok, what.toRawUTF8()); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), makeUnit, say);
	lemus::test::patternChecks(makeUnit, say);
	constexpr double step = PatternLab::kStep;
	using sp12::PatternPlayer;
	const auto unitOf = [](PatternLab &lab) -> SP12Processor & { return static_cast<SP12Processor &>(*lab.unit.p); };
	const auto memory = [&](PatternLab &lab) { // the segments and songs
		const auto &ram = unitOf(lab).unitForTests().board().ram();
		return std::vector<uint8_t>(ram.begin() + 0xf00, ram.end());
	};
	const auto midiSync = [&](PatternLab &lab) { return PatternPlayer::midiSync(unitOf(lab).unitForTests().board()); };
	const auto plays = [&](PatternLab &lab, int pattern) { // a note plays its segment, on time from the first step
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		return lab.same(lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0), want) && !lab.unit.runs();
	};
	const auto press = [&](PatternLab &lab, const std::vector<int> &keys) { // the last while the others are held
		for (const int key : keys)
			unitOf(lab).setKey(key, true), lab.run({}, 0.1);
		for (const int key : keys)
			unitOf(lab).setKey(key, false);
		return lab.run({}, 0.1);
	};
	constexpr int kRunStop = 9, kEnter = 25, kSync = 20, kCassette = 21, kSetUp = 22, kSongSegment = 23, kOne = 36, kThree = 38;
	{
		// Whatever the panel is at, a session saved in it too: a note plays, and nothing stored changes.
		struct Mode {
			const char *name;
			std::vector<std::vector<int>> keys; // (each a list of presses)
			int there;                          // 6419, what the panel is at
		};
		const Mode modes[] = {{"song mode", {}, 0x40},
		                      {"segment mode", {{kSongSegment}}, 0x10},
		                      {"a segment running on its own clock", {{kSongSegment}, {kOne}, {kOne}, {kRunStop}}, 0x20},
		                      {"a segment's first digit", {{kSongSegment}, {kOne}}, 0x10},
		                      {"SYNC", {{kSync}}, 0xa0},
		                      {"SYNC's SMPTE", {{kSync}, {kThree}}, 0xa1},
		                      {"SET-UP", {{kSetUp}}, -1},
		                      {"CASSETTE/DISK", {{kCassette}}, -1},
		                      {"waiting for a tape", {{kCassette}, {kOne}, {kThree}, {kEnter}}, 0xbf}};
		for (const auto &mode : modes) {
			PatternLab lab(makeUnit()), opened(makeUnit());
			auto &p = unitOf(lab);
			const auto was = memory(lab);
			setSwitch(p, SP12Processor::kPatternsId, false);
			lab.run({}, 0.4);
			press(lab, {kSongSegment}); // (from segment mode, where PATTERN leaves it)
			for (const auto &keys : mode.keys)
				press(lab, keys);
			const int at = ramAt(p, 0x6419);
			const bool there = mode.there < 0 ? at != 0x10 && at != 0x40 : at == mode.there;
			setSwitch(p, SP12Processor::kPatternsId, true);
			juce::MemoryBlock saved;
			p.getStateInformation(saved);
			setSwitch(unitOf(opened), SP12Processor::kPatternsId, false);
			opened.run({}, 0.1);
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			unitOf(opened).waitForBoot();
			bool ok = there && opened.unit.p->getLatencySamples() == p.getLatencySamples();
			for (auto *l : {&lab, &opened}) {
				l->run({}, 0.4);
				const bool then = plays(*l, 20) && plays(*l, 7), kept = memory(*l) == was;
				if (!ok || !then || !kept)
					std::printf("      %s: at %02x (%d), then %d, kept %d\n", l == &lab ? "itself" : "opened", unsigned(at), there, then, kept);
				ok = ok && then && kept;
			}
			say(ok, "PATTERN from " + juce::String(mode.name) + ", and a session saved in it: notes play their segments, and nothing stored changes");
		}
	}
	{
		// A session saved at any moment as a note plays: nothing goes on, no key stays down, and nothing stored changes.
		bool ok = true;
		int hands = 0;
		for (int k = 0; k < 36; ++k) {
			PatternLab lab(makeUnit()), opened(makeUnit());
			const auto was = memory(lab);
			lab.run({{0.1, 24 + k, true}}, 0.1 + 0.002 * (k + 1));
			juce::MemoryBlock saved;
			lab.unit.p->getStateInformation(saved);
			for (int key = 0; key < PatternPlayer::kKeys; ++key)
				hands += unitOf(lab).unitForTests().board().key(key) ? 1 : 0;
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			unitOf(opened).waitForBoot();
			opened.unit.steps(1, {}, [](int, int) {});
			const auto came = opened.run({}, 1.0); // (a step the unit was already starting comes at once)
			const double at = 0.005 - opened.unit.p->getLatencySamples() / PatternLab::kRate;
			const bool silent = std::all_of(came.begin(), came.end(), [&](const auto &s) { return s.t < at; }) && !opened.unit.runs();
			for (int key = 0; key < PatternPlayer::kKeys; ++key)
				ok = ok && !unitOf(opened).unitForTests().board().key(key);
			const bool then = plays(opened, 3), kept = memory(opened) == was;
			if (!silent || !then || !kept)
				std::printf("      %d ms after the note: silent %d, then %d, kept %d\n", 2 * (k + 1), silent, then, kept);
			ok = ok && silent && then && kept;
		}
		say(ok && hands > 2, "a session saved as a note plays (" + juce::String(hands) + " times with a key down for it) opens silent, no key down, and nothing stored changes");
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		for (const bool host : {true, false}) {
			lab.run({{0.0, 24 + 11, true}}, 0.45);
			setSwitch(p, SP12Processor::kSyncId, host);
			setSwitch(p, SP12Processor::kPatternsId, false);
			lab.playing = [](double) { return false; }; // (HOST would start it again at the next bar)
			lab.run({}, 0.4);
			const bool stopped = !lab.unit.runs() && p.display().segment < 0;
			lab.playing = [](double) { return true; };
			if (!host)
				press(lab, {kRunStop});
			const auto runs = lab.run({}, 4.0);
			say(stopped && midiSync(lab) == host && lab.unit.runs() && runs.size() > 12, host ? "SYNC from PATTERN to HOST under a held key: stopped, and it plays the segment with the DAW"
			                                                                              : "SYNC from PATTERN to OFF under a held key: stopped, on its own clock, and RUN/STOP plays the segment");
			setSwitch(p, SP12Processor::kPatternsId, true);
			setSwitch(p, SP12Processor::kSyncId, false);
			lab.run({}, 0.4);
			check(!lab.unit.runs() && midiSync(lab) && plays(lab, 17), "and back on PATTERN it is silent until the next note plays");
		}
		// The panel's keys between notes. A note takes over from all of them.
		press(lab, {kSongSegment});
		check(plays(lab, 33), "SONG/SEG between notes, and the next one plays all the same");
		p.setPad(3, true, 1.0f); // held through a note: as if it weren't, until the note's is taken
		check(plays(lab, 5), "a pad held as a note comes doesn't get in its way");
		p.setPad(3, false, 0.0f);
		lab.run({}, 0.3);
		check(plays(lab, 6), "nor once it is let go");
		setSwitch(p, "slider1", true);
		p.setPad(0, true, 1.0f);
		const float pad = peakOf(run(p, 0.3).l);
		p.setPad(0, false, 0.0f);
		check(pad > 0.003f, "and between notes the pads play");
	}
	{
		// An empty segment is silent, with nothing before it and as the next one under a held key; the note after it plays.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		ramAt(p, 0x6f04 + 2 * 9) = ramAt(p, 0x6f05 + 2 * 9) = 0;
		const auto one = lab.run({{0.1, 24 + 8, true}, {0.6, 24 + 8, false}}, 0.9);
		std::vector<PatternStep> want;
		const int length = int(lab.unit.tunes[2].size());
		lab.plays(want, 2, 0.1, length);
		const bool ends = lab.same(lab.run({{0.1, 24 + 2, true}, {0.1 + step, 24 + 8, true}, {0.2 + step, 24 + 2, false}, {0.1 + (length + 4) * step, 24 + 8, false}}, 0.5 + (length + 4) * step), want);
		check(one.empty() && ends && plays(lab, 9), "an empty segment is silent, by itself and after another, and the next note plays");
		lab.run({{0.0, 24 + 8, true}}, 0.3);
		p.setKey(kSongSegment, true);
		lab.run({}, 0.1);
		const bool down = p.unitForTests().board().key(kSongSegment);
		p.setKey(kSongSegment, false);
		lab.run({{0.0, 24 + 8, false}}, 0.3);
		check(down && plays(lab, 10), "and as its note is held the panel is the user's");
	}
	{
		// Notes don't play the sounds, and POWER off and on under held keys leaves it silent until the next note.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		lab.run({{0.0, 24 + 9, true}}, 0.45);
		p.setPowered(false);
		lab.run({{0.1, 24 + 10, true}, {0.2, 24 + 9, false}}, 0.3);
		p.setPowered(true);
		p.waitForBoot();
		const bool silent = lab.run({}, 4.0).empty() && !lab.unit.runs();
		check(silent && plays(lab, 12), "POWER off and on under held keys: silent until the next note plays");
		p.setPowered(false);
		setSwitch(p, SP12Processor::kPatternsId, false);
		lab.run({}, 0.2);
		p.setPowered(true);
		p.waitForBoot();
		lab.run({}, 4.0);
		press(lab, {kSongSegment});
		press(lab, {kRunStop});
		const auto own = lab.run({}, 2.0);
		check(!midiSync(lab) && lab.unit.runs() && own.size() > 6, "SYNC to OFF with POWER off: on its own clock once it is back");
	}
	{
		// From HOST to PATTERN with a note right then, the DAW playing. And a footswitch held as a note comes is down all along.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		bool ok = true;
		for (int k = 0; k < 6; ++k) {
			setSwitch(p, SP12Processor::kPatternsId, false);
			setSwitch(p, SP12Processor::kSyncId, true);
			lab.run({}, 3.0 + 0.017 * k);
			setSwitch(p, SP12Processor::kSyncId, false);
			setSwitch(p, SP12Processor::kPatternsId, true);
			lab.run({{0.0, 24 + k, true}, {0.5, 24 + k, false}}, 1.0);
			ok = ok && !lab.unit.runs() && plays(lab, 20 + k);
		}
		check(ok, "from HOST to PATTERN with a note right then: it stops with it, and the next one plays");
		p.setFootswitch(1, true);
		lab.run({}, 0.1);
		bool stay = true;
		lab.also = [&](int64_t, int, juce::MidiBuffer &) { stay = stay && p.unitForTests().board().footswitch(1); };
		const bool next = plays(lab, 8);
		lab.also = {};
		p.setFootswitch(1, false);
		check(next && stay, "a note leaves a footswitch as it is");
	}
	{
		// The sound itself: a segment of one BASS 1 a quarter comes out on the DAW's grid, as with HOST.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		for (int n = 0; n < 8; ++n)
			setSwitch(p, SP12Processor::sliderId(n).toRawUTF8(), true);
		int at = ramAt(p, 0x6f04 + 2) | ramAt(p, 0x6f05 + 2) << 8;
		for (const int v : {0, 4, 24, 0, 2, 0x80, 24 << 2 | 1})
			ramAt(p, at++) = uint8_t(v);
		const auto heard = onsets(run(p, 3.0, {{0.5, juce::MidiMessage::noteOn(1, 24, uint8_t(100))}, {2.4, juce::MidiMessage::noteOff(1, 24)}}).l, 0.003f, 0.15);
		const double latency = p.getLatencySamples() / kRate;
		bool ok = heard.size() == 4;
		for (size_t k = 0; k < heard.size(); ++k) {
			const double off = heard[k] - latency - 0.5 - double(k) * 60 / PatternLab::kBpm;
			std::printf("%s%.1f", k == 0 ? "       off by, in ms: " : ", ", off * 1000);
			ok = ok && std::fabs(off) < 0.004;
		}
		std::printf("\n");
		check(ok, "a segment's sounds come out on time, the latency taken off");
	}
	{
		// Without the program ROMs notes play the sounds, PATTERN or not.
		auto im = imagesOf(roms);
		im.programA = im.programB = nullptr;
		SP12Processor v(im), plain(im);
		setSwitch(v, SP12Processor::kPatternsId, true);
		for (auto *u : {&v, &plain}) {
			u->waitForBoot();
			u->setRateAndBufferSizeDetails(kRate, kBlock);
			u->prepareToPlay(kRate, kBlock);
		}
		check(peakOf(run(v, 0.5, note(0.1, 36)).l) > 0.005f && !v.patterns() && v.getLatencySamples() == plain.getLatencySamples(), "without the program ROMs PATTERN does nothing: notes play the sounds");
	}
	{
		// Anything at all: notes, the panel, POWER, SYNC, the DAW and its tempo. Afterwards it stops, and a note plays.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		Host head;
		p.setPlayHead(&head);
		juce::Random rng(45);
		bool ok = true;
		const auto play = [&](int n, juce::MidiBuffer &midi) {
			juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels() + 2, n);
			buf.clear();
			p.processBlock(buf, midi);
			for (int i = 0; i < n; ++i)
				ok = ok && std::isfinite(buf.getSample(0, i));
			head.advance(n);
		};
		for (int k = 0; k < 8000; ++k) {
			const auto one = [&](int in) { return rng.nextInt(in) == 0; };
			if (one(8))
				p.setKey(rng.nextInt(PatternPlayer::kKeys), rng.nextBool());
			if (one(20))
				p.setPad(rng.nextInt(8), rng.nextBool(), rng.nextFloat());
			if (one(50))
				p.setFootswitch(rng.nextInt(3), rng.nextBool());
			if (one(200))
				setSwitch(p, one(2) ? SP12Processor::kPatternsId : SP12Processor::kSyncId, rng.nextInt(4) > 0);
			if (one(400))
				p.setPowered(!p.powered());
			if (one(50))
				head.playing = !head.playing;
			if (one(50))
				head.bpm = 30 + 270 * rng.nextDouble();
			if (one(100))
				head.ppq = 64 * rng.nextDouble();
			const int n = 1 + rng.nextInt(one(3) ? 16 : 1024);
			juce::MidiBuffer midi;
			for (int m = rng.nextInt(4); m > 0; --m) {
				const int which = 22 + rng.nextInt(103);
				midi.addEvent(one(2) ? juce::MidiMessage::noteOn(1, which, juce::uint8(100)) : juce::MidiMessage::noteOff(1, which), rng.nextInt(n));
			}
			play(n, midi);
		}
		p.setPowered(true);
		p.waitForBoot();
		for (int key = 0; key < PatternPlayer::kKeys; ++key)
			p.setKey(key, false);
		for (int f = 0; f < 3; ++f)
			p.setFootswitch(f, false);
		setSwitch(p, SP12Processor::kSyncId, false);
		head.playing = false;
		head.bpm = 120;
		const auto quiet = [&](double seconds, std::initializer_list<juce::MidiMessage> first) {
			juce::MidiBuffer midi;
			for (const auto &m : first)
				midi.addEvent(m, 0);
			for (int s = 0; s < int(seconds * 48000); s += 512, midi.clear())
				play(512, midi);
			return p.display();
		};
		setSwitch(p, SP12Processor::kPatternsId, true);
		quiet(12.0, {juce::MidiMessage::allNotesOff(1)}); // (sampling, it takes nothing until its memory is full)
		const bool stopped = !lab.unit.runs();
		int seg = 0; // (one still there: the random keys may have erased some)
		while (seg < PatternPlayer::kPatterns - 1 && PatternPlayer::empty(p.unitForTests().board(), seg + 1))
			++seg;
		const auto on = quiet(0.5, {juce::MidiMessage::noteOn(1, 24 + seg, juce::uint8(100))});
		const bool ran = lab.unit.runs();
		const auto off = quiet(0.5, {juce::MidiMessage::noteOff(1, 24 + seg)});
		if (!(ok && stopped && ran && on.segment == seg && !lab.unit.runs() && off.segment < 0))
			std::printf("      finite %d, stopped %d, segment %d ran %d as %d, at %02x\n", ok, stopped, seg + 1, ran, on.segment + 1, unsigned(ramAt(p, 0x6419)));
		check(ok && stopped && ran && on.segment == seg && !lab.unit.runs() && off.segment < 0, "8000 blocks of anything at all: afterwards it stops, and a note plays its segment");
		p.setPlayHead(nullptr);
	}
}

int panel(const std::vector<juce::MemoryBlock> &roms, const juce::String &path, bool rear, bool help, bool voice, const std::vector<int> &keys, float scale,
          const std::vector<int> &cables, const std::vector<int> &on, int input, int pattern)
{
	juce::ScopedJuceInitialiser_GUI gui;
	auto im = imagesOf(roms);
	if (voice)
		im.programA = im.programB = nullptr;
	SP12Processor p(im);
	p.waitForBoot();
	if (!on.empty()) {
		auto layout = p.getBusesLayout();
		for (int j : on)
			layout.outputBuses.getReference(j) = juce::AudioChannelSet::mono();
		p.setBusesLayout(layout);
	}
	for (int j : cables)
		p.setCable(j - 1, true);
	p.prepareToPlay(kRate, kBlock);
	run(p, 0.3);
	for (int k : keys) { // matrix keys, each held 0.15 s
		p.setKey(k, true);
		run(p, 0.15);
		p.setKey(k, false);
		run(p, 0.45);
	}
	if (pattern >= 24 && pattern < 24 + sp12::PatternPlayer::kPatterns) { // (a bar with one BASS 1 in it)
		const int entry = 0x6f04 + 2 * (pattern - 23);
		int at = 0x7194;
		ramAt(p, entry) = uint8_t(at);
		ramAt(p, entry + 1) = uint8_t(at >> 8);
		for (const int v : {0, 4, 24, 0, 2, 0x80, 24 << 2 | 1})
			ramAt(p, at++) = uint8_t(v);
		setSwitch(p, SP12Processor::kPatternsId, true);
		run(p, 0.8, {{0.5, juce::MidiMessage::noteOn(1, pattern, uint8_t(100))}});
	}
	if (input >= 0) { // as the standalone app
		p.connectStandaloneInput([](bool) {});
		p.standaloneInputChanged(input > 0);
	}
	std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
	auto *e = dynamic_cast<SP12Editor *>(ed.get());
	if (e == nullptr)
		return 1;
	e->viewForTests().timerCallbackForTests();
	if (rear)
		e->viewForTests().showRear(true);
	if (help)
		e->viewForTests().showHelpForTests();
	const auto img = e->createComponentSnapshot(e->getLocalBounds(), true, scale);
	juce::File f(path);
	f.deleteFile();
	juce::FileOutputStream out(f);
	juce::PNGImageFormat().writeImageToStream(img, out);
	std::printf("wrote %s (%dx%d)\n", path.toRawUTF8(), img.getWidth(), img.getHeight());
	return 0;
}

// --session IN OUT SCRIPT SECONDS [MIX]: a session for checks through the installed AU (where
// nothing presses the panel's keys), or a take played on the unit. IN is a session as a DAW saves
// it (the shell's state, "-" for a new instance); SCRIPT the keys pressed, "TIME:kN:1" for
// key-matrix key N down (0 up), "TIME:pN:1[:FORCE]" pad N (0-7) struck (FORCE 0-1, 1 by default);
// SECONDS of silence in; OUT the session after. MIX: the main output, float32 mono at 48 kHz. The
// LCD is printed each time it changes.
int session(const std::vector<juce::MemoryBlock> &roms, const char *in, const char *out, const juce::String &script, double seconds, const char *mixPath)
{
	auto file = [](const char *path) { return juce::File::getCurrentWorkingDirectory().getChildFile(path); };
	SP12Processor p(imagesOf(roms));
	if (std::strcmp(in, "-") != 0) {
		juce::MemoryBlock data;
		file(in).loadFileAsData(data);
		const auto shell = juce::ValueTree::readFromData(data.getData(), data.getSize());
		const auto *m = shell["state"].getBinaryData();
		if (!shell.hasType("LEMUS") || shell["machine"].toString() != "sp12" || m == nullptr) {
			std::printf("%s isn't an SP-12 session\n", in);
			return 1;
		}
		p.setStateInformation(m->getData(), int(m->getSize()));
	}
	p.waitForBoot();
	p.setRateAndBufferSizeDetails(kRate, kBlock);
	p.prepareToPlay(kRate, kBlock);
	struct Press {
		double t;
		bool pad;
		int n;
		bool down;
		float force;
	};
	std::vector<Press> presses;
	for (const auto &tok : juce::StringArray::fromTokens(script, " ", "")) {
		const auto f = juce::StringArray::fromTokens(tok, ":", "");
		if ((f.size() == 3 || f.size() == 4) && (f[1].startsWith("k") || f[1].startsWith("p")))
			presses.push_back({f[0].getDoubleValue(), f[1].startsWith("p"), f[1].substring(1).getIntValue(), f[2].getIntValue() != 0,
			                   f.size() == 4 ? f[3].getFloatValue() : 1.0f});
	}
	std::stable_sort(presses.begin(), presses.end(), [](const Press &a, const Press &b) { return a.t < b.t; });
	std::string shown;
	std::vector<float> mix;
	juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels() + 2, kBlock);
	const int total = int(seconds * kRate);
	size_t next = 0;
	for (int at = 0; at < total; at += kBlock) {
		for (; next < presses.size() && presses[next].t * kRate < at + kBlock; ++next)
			if (presses[next].pad)
				p.setPad(presses[next].n, presses[next].down, presses[next].force);
			else
				p.setKey(presses[next].n, presses[next].down);
		const int n = std::min(kBlock, total - at);
		juce::AudioBuffer<float> view(buf.getArrayOfWritePointers(), buf.getNumChannels(), 0, n);
		view.clear();
		juce::MidiBuffer midi;
		p.processBlock(view, midi);
		mix.insert(mix.end(), view.getReadPointer(0), view.getReadPointer(0) + n);
		const auto d = p.display();
		std::string now(reinterpret_cast<const char *>(d.text[0]), 32);
		now += char(d.leds8C);
		now += char(d.leds90);
		if (now != shown) {
			shown = now;
			std::printf("%7.3f  [%.16s] [%.16s] LEDs 8C %02x 90 %02x\n", double(at) / kRate, reinterpret_cast<const char *>(d.text[0]),
			            reinterpret_cast<const char *>(d.text[1]), unsigned(d.leds8C), unsigned(d.leds90));
		}
	}
	const auto d = p.display();
	std::printf("LCD [%.16s] [%.16s]\n", reinterpret_cast<const char *>(d.text[0]), reinterpret_cast<const char *>(d.text[1]));
	juce::MemoryBlock machine;
	p.getStateInformation(machine);
	juce::ValueTree shell("LEMUS");
	shell.setProperty("version", 1, nullptr);
	shell.setProperty("machine", "sp12", nullptr);
	shell.setProperty("state", machine, nullptr);
	juce::MemoryBlock data;
	{
		juce::MemoryOutputStream os(data, false);
		shell.writeToStream(os);
	}
	if (mixPath != nullptr)
		file(mixPath).replaceWithData(mix.data(), mix.size() * sizeof(float));
	return file(out).replaceWithData(data.getData(), data.getSize()) ? 0 : 1;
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

int main(int argc, char **argv)
{
	const auto roms = load();
	for (const auto &r : roms)
		if (r.isEmpty()) {
			std::printf("SP-12 ROMs missing in %s\n", SP12_ROM_DIR);
			return 1;
		}
	if (argc > 5 && std::strcmp(argv[1], "--session") == 0) {
		juce::ScopedJuceInitialiser_GUI gui;
		return session(roms, argv[2], argv[3], argv[4], std::atof(argv[5]), argc > 6 ? argv[6] : nullptr);
	}
	if (argc > 2 && std::strcmp(argv[1], "--panel") == 0) {
		bool rear = false, help = false, voice = false;
		int input = -1, pattern = -1;
		std::vector<int> keys, cables, on;
		float scale = 2.0f;
		for (int i = 3; i < argc; ++i) {
			if (std::strcmp(argv[i], "--scale") == 0 && i + 1 < argc)
				scale = juce::String(argv[++i]).getFloatValue();
			rear = rear || std::strcmp(argv[i], "--rear") == 0;
			help = help || std::strcmp(argv[i], "--help") == 0;
			if (std::strcmp(argv[i], "--input") == 0 && i + 1 < argc) // the standalone app's switch, 0 or 1
				input = juce::String(argv[++i]).getIntValue();
			if (std::strcmp(argv[i], "--pattern") == 0 && i + 1 < argc)
				pattern = juce::String(argv[++i]).getIntValue();
			voice = voice || std::strcmp(argv[i], "--voice") == 0;
			if (std::strcmp(argv[i], "--keys") == 0 && i + 1 < argc)
				for (const auto &k : juce::StringArray::fromTokens(argv[++i], ",", ""))
					keys.push_back(k.getIntValue());
			// --cables 1,4,9: cables in those output jacks (1-8 the channels, 9 METR OUT); --on: the
			// host's outputs of those jacks on
			for (auto [flag, list] : {std::pair{"--cables", &cables}, std::pair{"--on", &on}})
				if (std::strcmp(argv[i], flag) == 0 && i + 1 < argc)
					for (const auto &k : juce::StringArray::fromTokens(argv[++i], ",", ""))
						list->push_back(k.getIntValue());
		}
		return panel(roms, argv[2], rear, help, voice, keys, scale, cables, on, input, pattern);
	}
	juce::ScopedJuceInitialiser_GUI gui;
	if (argc > 1 && std::strcmp(argv[1], "--patterns") == 0) {
		testPatterns(roms);
		std::printf("%s\n", g_fail ? "FAILURES" : "all ok");
		return g_fail ? 1 : 0;
	}

	std::printf("boot\n");
	SP12Processor p(imagesOf(roms));
	p.waitForBoot();
	check(p.booted(), "a new instance starts, memory cleared by the firmware");
	p.setRateAndBufferSizeDetails(kRate, kBlock);
	p.prepareToPlay(kRate, kBlock);
	auto d = p.display();
	check(std::memcmp(d.text[0], "Song 01", 7) == 0, "the LCD shows Song 01");
	check(std::isinf(p.getTailLengthSeconds()), "the tail is endless (its sequencer plays with no notes coming in)");

	std::printf("readouts\n");
	{
		// the pots read 0-10 to two decimals, and a typed value is on that scale; the sliders in %
		auto *mix = p.params().getParameter("mix");
		const auto shown = mix->getCurrentValueAsText();
		std::printf("    MIX VOLUME %s, \"3.47\" typed: %.4f, slider 1 %s\n", shown.toRawUTF8(), mix->getValueForText("3.47"), p.params().getParameter(SP12Processor::sliderId(0))->getCurrentValueAsText().toRawUTF8());
		check(shown == "8.50" && std::abs(mix->getValueForText("3.47") - 0.347f) < 1e-6f, "the pots' readout 0-10 to two decimals, typed in on the same scale");
	}

	std::printf("MIDI and sleep\n");
	auto idle = run(p, 2.0);
	const float hissPeak = peakOf(idle.l);
	check(hissPeak > 0.0f && hissPeak < kHissCeil, "idle: only the modelled hiss, its peak under 0.3 mV");
	check(idle.asleepBlocks > idle.blocks / 2, "idle: asleep");
	auto hit = run(p, 2.0, note(0.2, 0x24));
	const float hp = peakOf(hit.l);
	check(hp > 0.005f, "a MIDI note plays (bass drum on note 36)");
	check(peakOf(hit.l, size_t(1.6 * kRate)) < kHissCeil, "and falls back to the hiss");
	// the firmware runs on: a later hit lands on another phase of the 38.4 µs frame, so the same
	// level and length rather than the same samples
	auto again = run(p, 2.0, note(0.2, 0x24));
	auto length = [](const std::vector<float> &x) {
		size_t a = 0, b = 0;
		for (size_t i = 0; i < x.size(); ++i)
			if (std::fabs(x[i]) > kHissCeil * 3) {
				if (a == 0)
					a = i;
				b = i;
			}
		return double(b - a) / kRate;
	};
	check(std::fabs(20 * std::log10(peakOf(again.l) / hp)) < 0.3 && std::fabs(length(again.l) - length(hit.l)) < 0.002,
	      "the same hit after sleeping: its level within 0.3 dB, its length within 2 ms");
	{
		// the first start clears the memory first: POWER pressed before it is through mustn't leave it uncleared,
		// every pad on the same wrong sound
		SP12Processor q(imagesOf(roms));
		q.setRateAndBufferSizeDetails(kRate, kBlock);
		q.prepareToPlay(kRate, kBlock);
		q.setPowered(false);
		q.setPowered(true);
		q.waitForBoot();
		run(q, 5.0);
		bool same = true;
		for (const int pad : {0x24, 0x28, 0x2c, 0x30}) {
			const float here = peakOf(run(q, 1.5, note(0.2, pad)).l), there = peakOf(run(p, 1.5, note(0.2, pad)).l);
			std::printf("    note %d: %.3f, one left alone %.3f\n", pad, here, there);
			same = same && std::fabs(20 * std::log10(here / there)) < 0.5;
		}
		check(same, "POWER off and on in the first start: the sounds are the factory's all the same");
	}

	std::printf("host input\n");
	{
		// Logic and GarageBand send about 420 bytes of tuning SysEx at every Play: OS 2.6 has no
		// SysEx, and fed to its UART it would hold the note behind it for 134 ms
		auto onset = [](const std::vector<float> &x) {
			for (size_t i = 0; i < x.size(); ++i)
				if (std::fabs(x[i]) > 1e-3f)
					return double(i) / kRate;
			return -1.0;
		};
		std::vector<uint8_t> tuning(418, 0x10);
		tuning[0] = 0x7f;
		auto events = note(0.2, 0x24);
		events.insert(events.begin(), {0.2, juce::MidiMessage::createSysExMessage(tuning.data(), int(tuning.size()))});
		auto sx = run(p, 2.0, events);
		std::printf("    a hit at 0.2 s: %.4f s alone, %.4f s behind 420 bytes of SysEx\n", onset(hit.l), onset(sx.l));
		check(onset(sx.l) > 0 && std::fabs(onset(sx.l) - onset(hit.l)) < 0.002, "a host's SysEx before a note doesn't delay it");

		// NaN and Inf on the SAMPLE input are silence: in the input's filters they would stay
		SP12Processor q(imagesOf(roms));
		q.waitForBoot();
		auto layout = q.getBusesLayout();
		layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
		check(q.setBusesLayout(layout), "the SAMPLE input on");
		q.setRateAndBufferSizeDetails(kRate, kBlock);
		q.prepareToPlay(kRate, kBlock);
		juce::AudioBuffer<float> buf(std::max(q.getTotalNumInputChannels(), q.getTotalNumOutputChannels()), kBlock);
		bool finite = true;
		float pk = 0;
		for (int b = 0; b < int(kRate) / kBlock; ++b) {
			buf.clear();
			if (b < 2)
				for (int i = 0; i < kBlock; ++i)
					for (int c = 0; c < 2; ++c)
						buf.setSample(c, i, i % 3 == 0 ? std::numeric_limits<float>::quiet_NaN() : (i % 3 == 1 ? 1.0f : -1.0f) * std::numeric_limits<float>::infinity());
			juce::MidiBuffer midi;
			if (b == 4)
				midi.addEvent(juce::MidiMessage::noteOn(1, 0x24, uint8_t(110)), 0);
			q.processBlock(buf, midi);
			for (int c = 0; c < q.getTotalNumOutputChannels(); ++c)
				for (int i = 0; i < kBlock; ++i) {
					finite = finite && std::isfinite(buf.getSample(c, i));
					if (b >= 4 && c == 0)
						pk = std::max(pk, std::fabs(buf.getSample(c, i)));
				}
		}
		check(finite && pk > 0.005f, "NaN and Inf on the SAMPLE input, then a note: finite output, and the note plays");
		check(!q.sampleInputPlugged(), "a side-chain that's on with no sound in it: the bar shows nothing plugged");
		buf.clear();
		for (int c = 0; c < 2; ++c)
			buf.setSample(c, 0, 0.1f);
		juce::MidiBuffer none;
		q.processBlock(buf, none);
		check(q.sampleInputPlugged(), "sound on the side-chain: the bar shows the SAMPLE input plugged");

		// a 53 Hz sine sampled through the OS (SAMPLE, 9): the words in the sample RAM are the sine at
		// every block size, with none of the input read before it has come
		for (int size : {32, 128, 512, 1024}) {
			SP12Processor r(imagesOf(roms));
			r.waitForBoot();
			r.setBusesLayout(layout);
			r.setRateAndBufferSizeDetails(kRate, size);
			r.prepareToPlay(kRate, size);
			juce::AudioBuffer<float> b(std::max(r.getTotalNumInputChannels(), r.getTotalNumOutputChannels()), size);
			const struct { double t; int key; bool down; } keys[] = {{0.3, 29, true}, {0.45, 29, false}, {0.9, 34, true}, {1.05, 34, false}};
			size_t next = 0;
			for (int at = 0; at < int(6 * kRate); at += size) {
				while (next < 4 && keys[next].t * kRate <= at) {
					r.setKey(keys[next].key, keys[next].down);
					++next;
				}
				b.clear();
				for (int c = 0; c < 2; ++c)
					for (int i = 0; i < size; ++i)
						b.setSample(c, i, float(std::sin(2 * 3.14159265358979 * 53 * (at + i) / kRate)));
				juce::MidiBuffer midi;
				r.processBlock(b, midi);
			}
			double ss = 0, sc = 0, sum = 0, sq = 0;
			const int from = 4000, count = 26041 * 2;
			std::vector<double> x;
			for (int i = 0; i < count; ++i)
				x.push_back(2048.0 - r.unitForTests().board().soundSample(6, uint32_t(from + i)));
			for (double v : x)
				sum += v / count;
			for (int i = 0; i < count; ++i) {
				const double w = 2 * 3.14159265358979 * 53 * i * 38.4e-6;
				ss += (x[size_t(i)] - sum) * std::sin(w) * 2 / count;
				sc += (x[size_t(i)] - sum) * std::cos(w) * 2 / count;
			}
			for (int i = 0; i < count; ++i) {
				const double w = 2 * 3.14159265358979 * 53 * i * 38.4e-6;
				const double e = x[size_t(i)] - sum - ss * std::sin(w) - sc * std::cos(w);
				sq += e * e / count;
			}
			const double amp = std::sqrt(ss * ss + sc * sc);
			const double err = 10 * std::log10((sq + 1e-9) / (amp * amp / 2 + 1e-9));
			std::printf("    %4d-sample blocks: the sine at %.0f of 2048, %.1f dB of anything else\n", size, amp, err);
			check(amp > 500 && err < -50, "a sine on the SAMPLE input is sampled whole");
		}

		// the standalone app's switch
		bool asked = false, want = false;
		SP12Processor s(imagesOf(roms));
		check(!s.standalone(), "in a DAW: no switch");
		s.connectStandaloneInput([&](bool v) { asked = true, want = v; });
		check(s.standalone() && !s.sampleInputPlugged(), "standalone: the SAMPLE input starts with nothing in it");
		s.setStandaloneInput(true);
		check(asked && want, "the switch asks the app for its audio input");
		s.standaloneInputChanged(true);
		check(s.sampleInputPlugged(), "and shows it once it's in");
		s.waitForBoot();
		s.setSync(true); // as in a state saved in a DAW
		std::unique_ptr<juce::AudioProcessorEditor> ed(s.createEditor());
		auto *view = dynamic_cast<SP12Editor *>(ed.get());
		if (view != nullptr)
			view->viewForTests().timerCallbackForTests();
		check(view != nullptr && !s.synced(), "standalone: SYNC (HOST) goes off, there is no transport to follow");

		// SYNC on the bar, after SAMPLE INPUT
		const juce::Point<float> button(lemus::panel::Bar::kLeft + lemus::panel::inputPillWidth("SAMPLE INPUT") + lemus::panel::Bar::kGap + lemus::panel::Bar::kSyncList / 2,
		                                float(sp12::HardwareView::kPanelHeight + sp12::HardwareView::kBarHeight / 2));
		if (view != nullptr)
			lemus::test::syncListChecks(s, view->viewForTests(), button, {"OFF", "PATTERN"}, check);
		SP12Processor d(imagesOf(roms));
		std::unique_ptr<juce::AudioProcessorEditor> de(d.createEditor());
		if (auto *v = dynamic_cast<SP12Editor *>(de.get()))
			lemus::test::syncListChecks(d, v->viewForTests(), button, {"OFF", "HOST", "PATTERN"}, check);
	}

	std::printf("pads\n");
	p.setPad(0, true, 1.0f);
	auto padOn = run(p, 0.05);
	p.setPad(0, false, 0.0f);
	auto padRest = run(p, 0.6);
	padOn.l.insert(padOn.l.end(), padRest.l.begin(), padRest.l.end());
	check(peakOf(padOn.l) > 0.005f, "a pad hit sounds");
	p.setPad(0, true, 0.2f);
	auto soft = run(p, 0.05);
	p.setPad(0, false, 0.0f);
	auto softRest = run(p, 0.6);
	soft.l.insert(soft.l.end(), softRest.l.begin(), softRest.l.end());
	check(peakOf(soft.l) < 0.7f * peakOf(padOn.l), "a softer hit is quieter (the dynamic buttons)");

	std::printf("channel outputs\n");
	{
		// every output on, as an AU host has them (JUCE's AU wrapper switches every bus on): the
		// cables on the rear panel, not the buses, take channels out of the mix
		SP12Processor q(imagesOf(roms));
		q.waitForBoot();
		auto layout = q.getBusesLayout();
		for (int b = 1; b < layout.outputBuses.size(); ++b)
			layout.outputBuses.getReference(b) = juce::AudioChannelSet::mono();
		check(q.setBusesLayout(layout), "every output on");
		q.setRateAndBufferSizeDetails(kRate, kBlock);
		q.prepareToPlay(kRate, kBlock);
		const int chans = q.getTotalNumOutputChannels();
		juce::AudioBuffer<float> buf(chans, kBlock);
		auto hit = [&](float &chanPeak, float &mixPeak) {
			chanPeak = mixPeak = 0;
			for (int at = 0; at < int(kRate); at += kBlock) {
				for (int c = 0; c < chans; ++c)
					for (int i = 0; i < kBlock; ++i)
						buf.setSample(c, i, 1e35f); // what a host may leave in a buffer
				juce::MidiBuffer midi;
				if (at == 0)
					midi.addEvent(juce::MidiMessage::noteOn(1, 0x24, uint8_t(110)), 100);
				q.processBlock(buf, midi);
				for (int c = 2; c < chans; ++c)
					chanPeak = std::max(chanPeak, buf.getMagnitude(c, 0, kBlock));
				mixPeak = std::max(mixPeak, buf.getMagnitude(0, 0, kBlock));
			}
		};
		float chanPeak, mixPeak;
		hit(chanPeak, mixPeak);
		check(mixPeak > 0.005f && chanPeak == 0.0f, "no cable in: the sound in the mix, the channel outputs silent");
		for (int j = 0; j < SP12Processor::kOutputJacks; ++j)
			q.setCable(j, true);
		hit(chanPeak, mixPeak);
		check(chanPeak > 0.005f, "a cable in: the sound comes out of its channel output");
		check(mixPeak < kHissCeil, "and leaves the mix (only hiss there), as a plugged jack does");
		juce::MemoryBlock saved;
		q.getStateInformation(saved);
		SP12Processor r(imagesOf(roms));
		r.setStateInformation(saved.getData(), int(saved.getSize()));
		r.waitForBoot();
		bool all = true;
		for (int j = 0; j < SP12Processor::kOutputJacks; ++j)
			all = all && r.cable(j);
		SP12Processor fresh(imagesOf(roms));
		bool none = true;
		for (int j = 0; j < SP12Processor::kOutputJacks; ++j)
			none = none && !fresh.cable(j);
		check(all && none, "the cables come back with the session; a new instance has none");
	}
	{
		SP12Processor q(imagesOf(roms));
		auto layout = q.getBusesLayout();
		for (auto &bus : layout.outputBuses)
			bus = juce::AudioChannelSet::stereo();
		check(!q.setBusesLayout(layout) && !q.getBus(false, 1)->isEnabled(),
		      "stereo channel outputs are refused: the shell asks again in mono (LemusProcessor::configure)");
	}

	std::printf("the metronome alone\n");
	{
		// recording a segment and hitting nothing: a click each quarter note, in MIX OUT and at METR OUT
		SP12Processor m(imagesOf(roms));
		auto layout = m.getBusesLayout();
		layout.outputBuses.getReference(SP12Processor::kOutputJacks) = juce::AudioChannelSet::mono();
		check(m.setBusesLayout(layout), "the host has METR OUT on");
		m.setCable(SP12Processor::kOutputJacks - 1, true);
		m.waitForBoot();
		m.setRateAndBufferSizeDetails(kRate, kBlock);
		m.prepareToPlay(kRate, kBlock);
		run(m, 0.3);
		for (const auto &[key, down, wait] : std::initializer_list<std::tuple<int, bool, double>>{
		         {23, true, 0.15}, {23, false, 0.6}, {14, true, 0.1}, {9, true, 0.12}, {9, false, 0.05}, {14, false, 0.1}}) {
			m.setKey(key, down);
			run(m, wait);
		}
		const int at = m.getChannelIndexInProcessBlockBuffer(false, SP12Processor::kOutputJacks, 0);
		juce::AudioBuffer<float> buf(m.getTotalNumOutputChannels() + 2, kBlock);
		int clicks[2]{}, since[2]{1 << 20, 1 << 20};
		float peak[2]{};
		for (int b = 0; b < int(4 * kRate / kBlock); ++b) { // two bars at 120 BPM
			buf.clear();
			juce::MidiBuffer midi;
			m.processBlock(buf, midi);
			for (int i = 0; i < kBlock; ++i)
				for (int k = 0; k < 2; ++k) {
					const float x = std::fabs(buf.getSample(k == 0 ? 0 : at, i));
					peak[k] = std::max(peak[k], x);
					clicks[k] += x > 0.01f && since[k] > int(0.1 * kRate) ? 1 : 0;
					since[k] = x > 0.01f ? 0 : since[k] + 1;
				}
		}
		std::printf("    MIX OUT %d clicks, peak %.3f; METR OUT %d, %.3f\n", clicks[0], peak[0], clicks[1], peak[1]);
		check(clicks[0] == 8, "MIX OUT: a click each quarter note with no drum sounding");
		check(clicks[1] == 8, "METR OUT: the same");
		m.setKey(9, true); // RUN/STOP
		run(m, 0.12);
		m.setKey(9, false);
		run(m, 1.0);
		check(m.asleep(), "stopped, it sleeps again");
	}

	std::printf("state and power\n");
	// the unit as it is: segment mode, Seg 03, bank 2
	auto tap = [&](int key) {
		p.setKey(key, true);
		run(p, 0.1);
		p.setKey(key, false);
		run(p, 0.3);
	};
	tap(23); // SONG/SEG
	tap(26); // >
	tap(26);
	tap(15); // bank select
	const auto before = p.display();
	juce::MemoryBlock state;
	p.getStateInformation(state);
	SP12Processor r(imagesOf(roms));
	r.setStateInformation(state.getData(), int(state.getSize()));
	r.waitForBoot();
	r.setRateAndBufferSizeDetails(kRate, kBlock);
	r.prepareToPlay(kRate, kBlock);
	const auto after = r.display();
	check(std::memcmp(before.text, after.text, sizeof before.text) == 0 && before.leds8C == after.leds8C && before.leds90 == after.leds90,
	      "a session reopens the unit as it was: the page (Seg 03), the mode and the bank LEDs");
	auto restored = run(r, 2.0, note(0.2, 0x24));
	check(peakOf(restored.l) > 0.005f, "a session load plays");
	p.setPowered(false);
	check(peakOf(run(p, 0.5, note(0.1, 0x24)).l) == 0.0f, "POWER off: silent");
	p.setPowered(true);
	p.waitForBoot();
	p.prepareToPlay(kRate, kBlock);
	{
		// POWER takes the unit's own boot: the firmware starts from reset as the host plays (a
		// session load runs it ahead; POWER mustn't come back at once)
		const auto banner = p.display();
		double ready = -1;
		for (int i = 0; i < 100 && ready < 0; ++i) {
			run(p, 0.05);
			const auto d = p.display();
			if (std::memcmp(d.text[0], "Song 01", 7) == 0)
				ready = (i + 1) * 0.05;
		}
		std::printf("    POWER on: [%.16s] at once, Song 01 after %.2f s\n", reinterpret_cast<const char *>(banner.text[0]), ready);
		check(ready > 0.5, "POWER on: the firmware boots in real time, not at once");
		check(p.booted() && peakOf(run(p, 2.0, note(0.2, 0x24)).l) > 0.005f, "and once it has, it plays");
	}

	std::printf("a DAW's session in the app\n");
	juce::MemoryBlock segment; // a unit with segment 1 recorded (as under SYNC below): an empty one stops at once
	{
		SP12Processor s(imagesOf(roms));
		s.waitForBoot();
		s.setRateAndBufferSizeDetails(kRate, kBlock);
		s.prepareToPlay(kRate, kBlock);
		run(s, 0.3);
		for (const auto &[key, down, wait] : std::initializer_list<std::tuple<int, bool, double>>{
		         {23, true, 0.15}, {23, false, 0.6}, {14, true, 0.1}, {9, true, 0.12}, {9, false, 0.05}, {14, false, 1.0}}) {
			s.setKey(key, down);
			run(s, wait);
		}
		s.setPad(0, true, 1.0f);
		run(s, 0.15);
		s.setPad(0, false, 0.0f);
		run(s, 0.5);
		s.setKey(9, true);
		run(s, 0.12);
		s.setKey(9, false);
		run(s, 0.5);
		s.getStateInformation(segment);
	}
	for (const bool playing : {false, true}) {
		// SYNC on HOST put the OS on MIDI sync: in the app it goes back to its own clock, which RUN/STOP starts
		SP12Processor daw(imagesOf(roms));
		daw.setStateInformation(segment.getData(), int(segment.getSize()));
		daw.waitForBoot();
		daw.setRateAndBufferSizeDetails(kRate, kBlock);
		daw.prepareToPlay(kRate, kBlock);
		run(daw, 0.3);
		daw.setSync(true);
		run(daw, 3.0);
		Host h;
		h.playing = playing;
		runHost(daw, h, 1.0);
		const auto running = [](const SP12Processor &q) { return (q.display().leds90 & 0x02) == 0; };
		const bool was = daw.display().syncMidi && running(daw) == playing;
		juce::MemoryBlock session;
		daw.getStateInformation(session);
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
		SP12Processor app(imagesOf(roms));
		app.setStateInformation(session.getData(), int(session.getSize()));
		app.waitForBoot();
		app.setRateAndBufferSizeDetails(kRate, kBlock);
		app.prepareToPlay(kRate, kBlock);
		run(app, 4.0);
		const bool back = !app.synced() && !app.display().syncMidi && !running(app);
		app.setKey(9, true); // RUN/STOP
		run(app, 0.12);
		app.setKey(9, false);
		run(app, 1.0);
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
		check(was && back && running(app), playing ? "saved while the DAW played: the same, stopped first" : "standalone: a session with SYNC on HOST comes back on the SP-12's own clock, and RUN/STOP runs it");
	}

	{ // SYNC turned off by the DAW's automation before a session's first block, and on again
		SP12Processor q(imagesOf(roms));
		q.setStateInformation(segment.getData(), int(segment.getSize()));
		q.waitForBoot();
		q.setRateAndBufferSizeDetails(kRate, kBlock);
		q.prepareToPlay(kRate, kBlock);
		run(q, 0.3);
		q.setSync(true);
		run(q, 3.0);
		juce::MemoryBlock session;
		q.getStateInformation(session);
		q.setStateInformation(session.getData(), int(session.getSize()));
		auto *sync = q.params().getParameter(SP12Processor::kSyncId);
		sync->setValueNotifyingHost(0.0f);
		q.waitForBoot();
		run(q, 4.0);
		const bool own = !q.display().syncMidi;
		sync->setValueNotifyingHost(1.0f);
		run(q, 4.0);
		Host h;
		h.playing = true;
		runHost(q, h, 1.0);
		check(own && q.display().syncMidi && (q.display().leds90 & 0x02) == 0, "SYNC turned off before a session's first block, then on again: it plays with the host");
	}
	{ // SYNC's keys are held for the 150 ms the OS needs whatever the blocks: here one sample, then 8192 at a time
		SP12Processor q(imagesOf(roms));
		q.setStateInformation(segment.getData(), int(segment.getSize()));
		q.waitForBoot();
		q.setRateAndBufferSizeDetails(kRate, 8192);
		q.prepareToPlay(kRate, 8192);
		run(q, 0.3);
		q.setSync(true);
		juce::AudioBuffer<float> buf(q.getTotalNumOutputChannels() + 2, 8192);
		juce::MidiBuffer midi;
		for (int k = 0; k < 60; ++k) {
			juce::AudioBuffer<float> view(buf.getArrayOfWritePointers(), buf.getNumChannels(), 0, k % 2 == 0 ? 1 : 8192);
			view.clear();
			q.processBlock(view, midi);
		}
		check(q.display().syncMidi, "SYNC's keys reach the OS in blocks of 1 and 8192 samples in turn");
	}

	{ // saved playing on its own clock with SYNC on HOST (which was still waiting for it to stop)
		SP12Processor own(imagesOf(roms));
		own.setStateInformation(segment.getData(), int(segment.getSize()));
		own.waitForBoot();
		own.setRateAndBufferSizeDetails(kRate, kBlock);
		own.prepareToPlay(kRate, kBlock);
		run(own, 0.3);
		own.setKey(9, true); // RUN/STOP
		run(own, 0.12);
		own.setKey(9, false);
		run(own, 0.5);
		own.setSync(true);
		run(own, 0.5);
		const auto running = [](const SP12Processor &q) { return (q.display().leds90 & 0x02) == 0; };
		const bool was = running(own) && !own.display().syncMidi;
		juce::MemoryBlock session;
		own.getStateInformation(session);
		SP12Processor q(imagesOf(roms));
		q.setStateInformation(session.getData(), int(session.getSize()));
		q.waitForBoot();
		q.setRateAndBufferSizeDetails(kRate, kBlock);
		q.prepareToPlay(kRate, kBlock);
		run(q, 4.0);
		const bool stopped = !running(q) && q.display().syncMidi;
		Host h;
		h.playing = true;
		runHost(q, h, 1.0);
		const bool plays = running(q);
		h.playing = false;
		runHost(q, h, 0.5);
		check(was && stopped && plays && !running(q), "a session saved playing on its own clock with SYNC on stops as it loads, then plays and stops with the host");
		// SYNC turned off by the DAW's automation (which doesn't come through setSync) before its first block
		SP12Processor off(imagesOf(roms));
		off.setStateInformation(session.getData(), int(session.getSize()));
		off.params().getParameter(SP12Processor::kSyncId)->setValueNotifyingHost(0.0f);
		off.waitForBoot();
		off.setRateAndBufferSizeDetails(kRate, kBlock);
		off.prepareToPlay(kRate, kBlock);
		run(off, 4.0);
		check(!off.synced() && !off.display().syncMidi && running(off), "and with SYNC turned off before its first block it plays on, on its own clock");
	}

	std::printf("a burst of MIDI\n");
	{
		// what an event costs doesn't grow with how many the block has (each looked for its place from the first)
		constexpr int kEvents = 12000, kShort = 16;
		const uint8_t message[] = {0xf6}; // tune request: the OS takes no notice of it
		juce::MidiBuffer burst;
		for (int i = 0; i < kEvents; ++i)
			burst.addEvent(message, 1, 0);
		SP12Processor q(imagesOf(roms));
		q.waitForBoot();
		q.setRateAndBufferSizeDetails(kRate, kShort);
		q.prepareToPlay(kRate, kShort);
		juce::AudioBuffer<float> b(q.getTotalNumOutputChannels() + 2, kShort);
		double least = 1e9;
		for (int round = 0; round < 4; ++round) {
			auto midi = burst;
			const auto t0 = std::clock();
			q.processBlock(b, midi);
			least = std::min(least, 1e3 * double(std::clock() - t0) / CLOCKS_PER_SEC);
		}
		std::printf("    %d messages in a block of %d samples: %.1f ms\n", kEvents, kShort, least);
		check(least < 20, "a block with thousands of messages takes no longer than they are many");
	}

	std::printf("a damaged state\n");
	{
		SP12Processor q(imagesOf(roms));
		q.waitForBoot();
		auto &board = q.unitForTests().board();
		auto &ch = board.sio().channel(0);
		ch.rxDepth = 0x7fffffff;
		ch.txShifting = true;
		ch.txLeft = std::nan("");
		const auto bad = board.saveState();
		ch.rxDepth = 0;
		ch.txLeft = 0;
		const bool took = board.loadState(bad);
		const auto &c = board.sio().channel(0);
		check(took && c.rxDepth >= 0 && c.rxDepth <= 3 && std::isfinite(c.txLeft), "the SIO's receive depth stays within its FIFO, its transmit time a number");
	}

	std::printf("stress\n");
	std::mt19937 rng(7);
	std::vector<std::pair<double, juce::MidiMessage>> ev;
	for (int k = 0; k < 400; ++k) {
		const double t = std::uniform_real_distribution<double>(0, 19.5)(rng);
		const int n = std::uniform_int_distribution<int>(30, 70)(rng);
		ev.push_back({t, juce::MidiMessage::noteOn(1, n, uint8_t(std::uniform_int_distribution<int>(1, 127)(rng)))});
		ev.push_back({t + 0.03, juce::MidiMessage::noteOff(1, n)});
	}
	for (int s = 0; s < 8; ++s)
		*p.params().getRawParameterValue(SP12Processor::sliderId(s)) = std::uniform_real_distribution<float>(0, 1)(rng);
	*p.params().getRawParameterValue("mix") = 1.0f;
	auto stress = run(p, 20.0, ev);
	bool finite = true;
	for (float v : stress.l)
		finite = finite && std::isfinite(v) && std::fabs(v) <= 1.5f;
	check(finite, "400 random notes, random sliders, MIX full: finite and bounded");
	check(p.unconverged() == 0, "no unconverged dynamic-filter solve");
	auto longRun = run(p, 60.0, ev);
	check(peakOf(longRun.l, size_t(30 * kRate)) < kHissCeil, "a minute later: only the hiss again");

	std::printf("SYNC (HOST)\n");
	{
		SP12Processor s(imagesOf(roms));
		*s.params().getRawParameterValue("metronome") = 0.0f; // only the drum in the mix: its hits are timed
		s.waitForBoot();
		s.setRateAndBufferSizeDetails(kRate, kBlock);
		s.prepareToPlay(kRate, kBlock);
		run(s, 0.3);
		const auto hold = [&](int key, double down, double after) {
			s.setKey(key, true);
			run(s, down);
			s.setKey(key, false);
			run(s, after);
		};
		// a bass drum on segment 1's first step: SONG/SEGMENT, then RECORD held with RUN/STOP (owner's
		// manual 2F), PLAY 1 struck on the top of the segment's second pass (a 2-bar segment, 4 s at
		// 120 BPM; the firmware starts it about 90 ms after the press), RUN/STOP. The segment plays
		// on the SP-12's own clock as it records, so a hit stays where it was struck.
		hold(23, 0.15, 0.6);
		s.setKey(14, true);
		run(s, 0.1);
		s.setKey(9, true);
		run(s, 0.12);
		s.setKey(9, false);
		run(s, 0.05);
		s.setKey(14, false);
		run(s, 4.09 - 0.17);
		s.setPad(0, true, 1.0f);
		run(s, 0.15);
		s.setPad(0, false, 0.0f);
		run(s, 0.5);
		hold(9, 0.12, 0.5);
		{
			// played on its own clock (SYNC off): the segment repeats at its tempo. The sequencer's
			// clock is the CTC's ch 2 -> ch 1 cascade, ch 2 started from CLK/TRG2 (core/board.cpp);
			// without it nothing past a segment's first step ever played.
			s.setKey(9, true);
			auto own = run(s, 0.12);
			s.setKey(9, false);
			auto rest = run(s, 8.9);
			own.l.insert(own.l.end(), rest.l.begin(), rest.l.end());
			hold(9, 0.12, 1.0);
			const auto o = onsets(own.l);
			const double period = o.size() >= 3 ? (o[2] - o[0]) / 2 : 0;
			std::printf("       its own clock at 120 BPM: the segment every %.4f s (4 s nominal)\n", period);
			check(o.size() == 3 && std::fabs(period - 4.0) < 0.004, "SYNC off: a recorded segment plays on the SP-12's own clock, every 2 bars at 120 BPM within 0.1 %");
		}
		s.setSync(true);
		run(s, 3.0);
		auto d = s.display();
		check(s.synced() && d.syncMidi && std::memcmp(d.text[0] + 10, "=MIDI", 5) == 0, "SYNC on: the OS set to its MIDI sync with its own keys (#=MIDI)");
		const double lat = s.getLatencySamples() / kRate * 1e3;
		Host h;
		h.playing = true;
		auto a = runHost(s, h, 8.6);
		h.playing = false;
		auto stopped = runHost(s, h, 1.0);
		auto oa = onsets(a);
		std::printf("       latency %.2f ms; from the top:", lat);
		for (double t : oa)
			std::printf(" %.2f", t * 1e3);
		std::printf(" ms\n");
		// the first start can't lead its clock: 4.6 ms later than the steps after it
		check(oa.size() == 3 && std::fabs(oa[1] - 4.0 - lat * 1e-3) < 1.5e-3 && std::fabs(oa[2] - 8.0 - lat * 1e-3) < 1.5e-3,
		      "from the top at 120 BPM: the segment's first step on the bar lines, within 1.5 ms of the reported latency");
		check(oa.size() == 3 && oa[0] - lat * 1e-3 < 7e-3, "and the first step of all no more than 7 ms after its bar line");
		check(onsets(stopped).empty(), "the host stops: the SP-12 stops");
		h.ppq = 2.0; // beat 3 of bar 1: the next bar line is 1 s on
		h.playing = true;
		auto b = runHost(s, h, 1.6);
		h.playing = false;
		runHost(s, h, 0.5);
		auto ob = onsets(b);
		std::printf("       from beat 3:");
		for (double t : ob)
			std::printf(" %.2f", t * 1e3);
		std::printf(" ms\n");
		check(ob.size() == 1 && std::fabs(ob[0] - 1.0 - lat * 1e-3) < 1.5e-3, "from mid-bar: the SP-12 starts from its top at the next bar line, its step on it");
		h.ppq = 0;
		h.bpm = 140;
		h.looping = true;
		h.loopStart = 0;
		h.loopEnd = 8;
		h.playing = true;
		auto c = runHost(s, h, 3 * 8 * 60 / 140.0 + 0.3);
		h.playing = h.looping = false;
		runHost(s, h, 0.5);
		auto oc = onsets(c);
		const double pass = 8 * 60 / 140.0;
		std::printf("       a 2-bar loop at 140 BPM:");
		for (double t : oc)
			std::printf(" %.2f", t * 1e3);
		std::printf(" ms\n");
		check(oc.size() >= 3 && std::fabs(oc[1] - pass - lat * 1e-3) < 1.5e-3 && std::fabs(oc[2] - 2 * pass - lat * 1e-3) < 1.5e-3,
		      "a 2-bar loop: each wrap restarts the SP-12 in time (a stop and start ahead of the loop's end)");
		// Many starts (docs/improvements.md, "SYNC starts"): a Start or a clock that reaches the
		// firmware with the run line can be missed by where its polling stands, which one start
		// doesn't show; and a host that compensates latency (Logic) starts the track from a bar
		// with its first block already past it, by the latency of the plugin and any after it.
		h.ppq = 0;
		h.bpm = 120;
		h.looping = false;
		// The segment's step is on every second bar line (4 s at 120 BPM): the first step of a run,
		// and the next, at 4 s.
		const auto steps = [&](double stopped, double pastMs) {
			runHost(s, h, stopped);
			h.ppq = pastMs / 1000 * h.bpm / 60;
			h.playing = true;
			auto o = onsets(runHost(s, h, 4.25 - pastMs / 1000));
			h.playing = false;
			return std::pair{o.empty() ? 1e3 : (o[0] - lat * 1e-3) * 1e3, o.size() < 2 ? 1e3 : (o[1] + pastMs / 1000 - 4.0 - lat * 1e-3) * 1e3};
		};
		{
			double lo1 = 1e9, hi1 = -1e9, lo2 = 1e9, hi2 = -1e9;
			for (int k = 0; k < 40; ++k) {
				const auto [first, next] = steps(0.5 + k * 0.00037, 0.0);
				lo1 = std::min(lo1, first), hi1 = std::max(hi1, first);
				lo2 = std::min(lo2, next), hi2 = std::max(hi2, next);
			}
			std::printf("       40 starts from a bar: the first step %.2f to %.2f ms after its bar line, the next %.2f to %.2f ms off the grid\n", lo1, hi1, lo2,
			            hi2);
			check(hi1 < 7.0 && lo1 > 0.0 && std::fabs(lo2) < 1.5 && std::fabs(hi2) < 1.5,
			      "40 starts, the host stopped 0.37 ms longer before each: every first step within 7 ms of its bar line, every next step on the grid");
		}
		{
			bool ok = true;
			std::printf("       a start past a bar (ms past: first step after the start, next step off the grid):");
			for (const double pastMs : {2.0, 5.0, 10.0, 20.0, 30.0, 45.0, 60.0}) {
				const auto [first, next] = steps(0.5, pastMs);
				std::printf(" %.0f: %.1f %.2f;", pastMs, first, next);
				ok = ok && first < 10.0 && std::fabs(next) < 1.5;
			}
			std::printf("\n");
			check(ok, "a start 2-60 ms past a bar (a host running the track ahead) plays that bar's step at once and the next on the grid");
		}
		{
			// past a bar, the Start and the clocks it missed reach the firmware together
			double hi1 = -1e9, worst2 = 0;
			for (int k = 0; k < 20; ++k) {
				const auto [first, next] = steps(0.5 + k * 0.00037, 45.0);
				hi1 = std::max(hi1, first);
				worst2 = std::max(worst2, std::fabs(next));
			}
			std::printf("       20 starts 45 ms past a bar: the first step up to %.2f ms after the start, the next up to %.2f ms off the grid\n", hi1, worst2);
			check(hi1 < 10.0 && worst2 < 1.5, "20 starts 45 ms past a bar, the host stopped 0.37 ms longer before each: every one in time");
		}
		s.setSync(false);
		run(s, 3.0);
		check(!s.synced() && !s.display().syncMidi, "SYNC off: the OS back to its own clock (SYNC 1)");
	}

	testPatterns(roms);

	std::printf("voice mode\n");
	{
		auto im = imagesOf(roms);
		im.programA = nullptr;
		im.programB = nullptr;
		SP12Processor v(im);
		v.waitForBoot();
		v.setRateAndBufferSizeDetails(kRate, kBlock);
		v.prepareToPlay(kRate, kBlock);
		check(v.romLoaded() && v.voiceMode() && v.booted(), "without the program ROMs: voice mode");
		auto played = run(v, 1.5, note(0.2, 36));
		check(peakOf(played.l) > 0.005f, "MIDI note 36 plays BASS 1");
		v.setPad(0, true, 1.0f);
		auto pad = run(v, 0.3);
		v.setPad(0, false, 0.0f);
		check(peakOf(pad.l) < kHissCeil, "the pads do nothing (only the hiss)");
		juce::MemoryBlock fresh;
		v.getStateInformation(fresh);
		const auto fs = stateOf(fresh);
		check(fs.isValid() && !fs.hasProperty("ram") && !fs.hasProperty("machine"),
		      "a new instance saves no memory (it starts cleared once the program ROMs are there)");
		v.setPowered(false);
		v.setPowered(true);
		v.waitForBoot();
		v.getStateInformation(fresh);
		check(!stateOf(fresh).hasProperty("ram"), "nor after POWER off and on");
		// saved switched off, and switched on once the program ROMs are there
		v.setPowered(false);
		v.getStateInformation(fresh);
		SP12Processor q(imagesOf(roms)), left(imagesOf(roms));
		for (auto *u : {&q, &left}) {
			u->waitForBoot();
			u->setRateAndBufferSizeDetails(kRate, kBlock);
			u->prepareToPlay(kRate, kBlock);
		}
		q.setStateInformation(fresh.getData(), int(fresh.getSize()));
		q.setPowered(true);
		q.waitForBoot();
		run(q, 5.0);
		const float here = peakOf(run(q, 1.5, note(0.2, 0x2c)).l), there = peakOf(run(left, 1.5, note(0.2, 0x2c)).l);
		std::printf("    note 44: %.3f, a new unit's %.3f\n", here, there);
		check(std::fabs(20 * std::log10(here / there)) < 0.5, "and with the program ROMs added, POWER on clears its memory");
	}
	{
		// a session made with the OS, opened without the program ROMs and saved: its memory unchanged
		SP12Processor full(imagesOf(roms));
		full.waitForBoot();
		full.setRateAndBufferSizeDetails(kRate, kBlock);
		full.prepareToPlay(kRate, kBlock);
		run(full, 0.5);
		juce::MemoryBlock before;
		full.getStateInformation(before);
		auto im = imagesOf(roms);
		im.programA = im.programB = nullptr;
		SP12Processor v(im);
		v.setStateInformation(before.getData(), int(before.getSize()));
		v.waitForBoot();
		v.setRateAndBufferSizeDetails(kRate, kBlock);
		v.prepareToPlay(kRate, kBlock);
		run(v, 1.0, note(0.2, 36));
		juce::MemoryBlock after;
		v.getStateInformation(after);
		const auto a = stateOf(before), b = stateOf(after);
		const auto bytes = [](const juce::ValueTree &t, const char *name) {
			const auto *m = t.getProperty(name).getBinaryData();
			return m != nullptr ? *m : juce::MemoryBlock();
		};
		check(a.isValid() && b.isValid() && bytes(a, "ram").getSize() > 0 && bytes(a, "ram") == bytes(b, "ram") &&
		          bytes(a, "machine").getSize() > 0 && bytes(a, "machine") == bytes(b, "machine"),
		      "a session opened in voice mode and saved keeps its memory as it was");
		v.setPowered(false);
		v.setPowered(true);
		v.waitForBoot();
		v.getStateInformation(after);
		check(bytes(a, "ram") == bytes(stateOf(after), "ram"), "and after POWER off and on");
	}

	{
		// OS 2.6 sends no SysEx (docs/improvements.md), so the long SysEx goes in as the SIO's bytes.
		SP12Processor p(imagesOf(roms));
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { p.midiOutBytes(b, n, m, false); }, SP12Processor::kMaxSysex);
	}

	std::printf("%s\n", g_fail ? "FAILURES" : "all ok");
	return g_fail ? 1 : 0;
}
