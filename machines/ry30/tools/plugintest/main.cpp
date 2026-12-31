// ry30plugintest: the processor headless. The firmware boots to its pattern screen from the factory
// state; MIDI plays the voices through it; the panel's keys and pads reach it; the INDIV OUT jacks
// (mono or off); sleep (exact zeros under the hiss); POWER; state round trip (the whole unit);
// every readout typing back; Logic's SysEx at Play kept out; SYNC (clock from the host's transport);
// random settings and long runs.
//   ry30plugintest [--patterns | --panel [--snapshot DIR [--scale S]...]]
//     --patterns: the SYNC: PATTERN checks alone
//   ry30plugintest --make-state FILE ACTION...   a session state for A/B scenes: from the factory
//     state, each ACTION in turn (key:NAME[,NAME...] taps panel keys by their names on the panel,
//     "SONG", "2", "START"; run:MS runs the unit), then the state into FILE as the shipped plugin
//     saves it
// The ROMs come from the private folder (RY30_ROMS, set by machine.cmake) or $RY30_ROMS. The panel
// draws the private artwork; RY30_NO_ARTWORK=1 leaves its places blank (shots for the site).
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "tests/damaged.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <random>

namespace {

int g_failures = 0;
void check(bool ok, const juce::String &what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.toRawUTF8());
	if (!ok)
		++g_failures;
}

struct Roms {
	juce::MemoryBlock program, wave1, wave2, font;
} g_roms;
constexpr double kRate = 48000;
constexpr int kBlock = 480;

std::unique_ptr<RY30Processor> make(lemus::Artwork artwork = {})
{
	return std::make_unique<RY30Processor>(&g_roms.program, &g_roms.wave1, &g_roms.wave2, &g_roms.font, std::move(artwork));
}

// The artwork places' files from the private folder (../private/ry30/artwork/<place>.svg or .png).
lemus::Artwork privateArtwork()
{
	const lemus::ArtworkSpec spec{"ry30.svg", nullptr, ry30::artworkPlaces(), RY30Processor::kSharpPxPerMm};
	const auto dir = juce::File(juce::String(RY30_ROMS)).getChildFile("../ry30/artwork");
	lemus::RomSet files;
	for (const auto &place : spec.places)
		for (const char *ext : {".svg", ".png"}) {
			juce::MemoryBlock b;
			if (dir.getChildFile(place.id + ext).loadFileAsData(b)) {
				files.add(lemus::ArtworkSpec::key(place.id), b, dir.getChildFile(place.id + ext));
				break;
			}
		}
	return lemus::Artwork::load(files, spec);
}

struct Head : juce::AudioPlayHead {
	bool playing = false;
	double ppq = 0, bpm = 120;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo i;
		i.setIsPlaying(playing);
		i.setPpqPosition(ppq);
		i.setBpm(bpm);
		i.setPpqPositionOfLastBarStart(std::floor(ppq / 4.0) * 4.0);
		i.setTimeSignature(TimeSignature{4, 4});
		return i;
	}
};

// Renders `seconds`: the main output (left, or the louder side); `jack`: also an INDIV OUT's samples.
std::vector<float> run(RY30Processor &p, double seconds, std::vector<std::pair<int, juce::MidiMessage>> midi = {}, int jack = -1,
                       std::vector<float> *jackOut = nullptr, Head *head = nullptr, juce::MidiBuffer *midiOut = nullptr)
{
	const int n = int(seconds * kRate);
	std::vector<float> out;
	out.reserve(size_t(n));
	juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), kBlock);
	for (int pos = 0; pos < n; pos += kBlock) {
		const int len = std::min(kBlock, n - pos);
		juce::AudioBuffer<float> b(buf.getArrayOfWritePointers(), buf.getNumChannels(), len);
		b.clear();
		juce::MidiBuffer mb;
		for (const auto &[at, m] : midi)
			if (at >= pos && at < pos + len)
				mb.addEvent(m, at - pos);
		p.processBlock(b, mb);
		if (midiOut != nullptr)
			for (const auto e : mb)
				midiOut->addEvent(e.getMessage(), pos + e.samplePosition);
		for (int i = 0; i < len; ++i) {
			const float l = b.getSample(0, i), r = b.getNumChannels() > 1 ? b.getSample(1, i) : l;
			out.push_back(std::fabs(l) >= std::fabs(r) ? l : r);
		}
		if (jackOut != nullptr && jack >= 0) {
			const int ch = p.getChannelIndexInProcessBlockBuffer(false, 1 + jack, 0);
			for (int i = 0; i < len; ++i)
				jackOut->push_back(b.getSample(ch, i));
		}
		if (head != nullptr && head->playing)
			head->ppq += head->bpm / 60.0 * len / kRate;
	}
	return out;
}

float peak(const std::vector<float> &v, size_t from = 0, size_t to = SIZE_MAX)
{
	float m = 0;
	for (size_t i = from; i < std::min(to, v.size()); ++i)
		m = std::max(m, std::fabs(v[i]));
	return m;
}

juce::String lcdLine(RY30Processor &p, int line)
{
	const auto d = p.display();
	juce::String s;
	for (int i = 0; i < ry30::kLcdColumns; ++i) {
		const auto c = d.text[line][i];
		s << juce::String::charToString(juce::juce_wchar(c >= 0x20 && c < 0x7f ? c : '#'));
	}
	return s;
}

void tapKey(RY30Processor &p, int key, double hold = 0.08, double after = 0.3)
{
	p.setKey(key, true);
	run(p, hold);
	p.setKey(key, false);
	run(p, after);
}

juce::MidiMessage note(int n, int v = 127) { return juce::MidiMessage::noteOn(10, n, juce::uint8(v)); }

// The LCD controller's address in 2-line mode wraps 27h -> 40h and 67h -> 00h, and back
// (common_gotchas.md, "LCD line 2 stale"): a run of 80 writes fills both lines.
void testLcdWrap()
{
	std::printf("LCD address\n");
	ry30::Hd44780 l;
	l.reset();
	l.write(false, 0x80 | 0x27);
	l.write(true, 'A');
	check(l.addr == 0x40, "a write at 27h moves on to 40h, line 2's start");
	l.write(false, 0x80 | 0x67);
	l.write(true, 'B');
	check(l.addr == 0x00, "a write at 67h moves on to 00h");
	l.write(false, 0x04); // entry mode: decrement
	l.write(false, 0x80 | 0x40);
	l.write(true, 'C');
	check(l.addr == 0x27, "decrementing, 40h steps back to 27h");
	l.write(false, 0x80 | 0x00);
	l.write(true, 'D');
	check(l.addr == 0x67, "decrementing, 00h steps back to 67h");
	l.write(false, 0x06); // increment
	l.write(false, 0x80);
	for (int i = 0; i < 80; ++i)
		l.write(true, uint8_t('a' + i % 26));
	check(l.addr == 0x00 && l.ddram[0x40] == uint8_t('a' + 40 % 26) && l.ddram[0x67] == uint8_t('a' + 79 % 26), "80 writes from 00h fill line 1 and then line 2, and end back at 00h");
}

void testBoot()
{
	std::printf("Boot\n");
	auto p = make();
	check(p->romLoaded(), "the ROMs load");
	check(p->firmware() == "1.10", "the firmware's version: " + p->firmware());
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	check(lcdLine(*p, 0).startsWith("PTN 01:SEL"), "the factory state on its pattern screen: " + lcdLine(*p, 0));
}

// The factory kit on MIDI channel 10? The firmware's own note map: find which notes sound.
void testMidi()
{
	std::printf("MIDI\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	int sounding = 0;
	float loudest = 0;
	int loudNote = -1;
	for (int n = 24; n < 100; ++n) {
		auto q = make();
		q->prepareToPlay(kRate, kBlock);
		const auto out = run(*q, 0.6, {{480, juce::MidiMessage::noteOn(1, n, juce::uint8(127))}});
		const float pk = peak(out);
		if (pk > 0.003f)
			++sounding;
		if (pk > loudest) {
			loudest = pk;
			loudNote = n;
		}
	}
	check(sounding >= 12, "MIDI notes on channel 1 play the voices: " + juce::String(sounding) + " notes sound");
	const float db = 20 * std::log10(std::max(1e-9f, loudest));
	check(db < 0.5f, "the loudest voice (note " + juce::String(loudNote) + ", velocity 127) peaks at " + juce::String(db, 2) + " dBFS at VOLUME 8");
	// the level standard: the factory kit's bass drum (pad L, Kik Dry2: note 1) at full velocity
	auto q = make();
	q->prepareToPlay(kRate, kBlock);
	const float kick = 20 * std::log10(std::max(1e-9f, peak(run(*q, 0.6, {{480, juce::MidiMessage::noteOn(1, 1, juce::uint8(127))}}))));
	check(kick > -7.0f && kick < -5.0f, "the level standard: the factory kit's bass drum (note 1, velocity 127) peaks at " + juce::String(kick, 2) + " dBFS at VOLUME 8");
}

void testPads()
{
	std::printf("Pads and keys\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	p->setKey(RY30Processor::kPadBase + ry30::kPadG, true, 1.0f);
	auto out = run(*p, 0.05);
	p->setKey(RY30Processor::kPadBase + ry30::kPadG, false);
	const auto rest = run(*p, 0.5);
	out.insert(out.end(), rest.begin(), rest.end());
	check(peak(out) > 0.01f, "pad G (BD) plays");
	tapKey(*p, ry30::kUtility);
	check(lcdLine(*p, 0).startsWith("UTL"), "UTILITY: " + lcdLine(*p, 0));
	tapKey(*p, ry30::kPattern);
	check(lcdLine(*p, 0).startsWith("PTN"), "PATTERN: back to " + lcdLine(*p, 0));
}

void testOuts()
{
	std::printf("INDIV OUT\n");
	auto p = make();
	auto layout = p->getBusesLayout();
	layout.outputBuses.getReference(1) = juce::AudioChannelSet::stereo();
	check(!p->checkBusesLayoutSupported(layout), "an INDIV OUT takes mono only");
	layout.outputBuses.getReference(1) = juce::AudioChannelSet::mono();
	layout.outputBuses.getReference(2) = juce::AudioChannelSet::mono();
	check(p->setBusesLayout(layout), "both on, mono");
	p->prepareToPlay(kRate, kBlock);
	check(p->indivOn(0) && p->indivOn(1), "both report on");
	std::vector<float> j1;
	run(*p, 0.5, {{480, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}}, 0, &j1);
	// the factory voices all go to the stereo pair: the jack carries hiss alone
	check(peak(j1) < 0.002f, "INDIV OUT 1 is quiet with every voice on STEREO: " + juce::String(peak(j1), 5));
}

void testSleep()
{
	std::printf("Sleep\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3, {{480, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}});
	run(*p, 4.0);
	check(p->asleep(), "asleep once the hit has died away");
	auto out = run(*p, 0.1);
	check(peak(out) < 5e-4f && peak(out) > 0, "asleep: the hiss alone, " + juce::String(20 * std::log10(std::max(1e-12f, peak(out))), 1) + " dBFS peak");
	out = run(*p, 0.3, {{0, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}});
	check(!p->asleep() || peak(out) > 0.01f, "a note wakes it");
}

void testPower()
{
	std::printf("POWER\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	p->setPowered(false);
	auto out = run(*p, 0.2, {{480, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}});
	check(peak(out) == 0.0f, "off: silent");
	check(!p->display().on, "off: the LCD dark");
	p->setPowered(true);
	run(*p, 1.0);
	check(lcdLine(*p, 0).contains("YAMAHA"), "on again: the power-on screen, " + lcdLine(*p, 0));
	// the firmware's own boot, not the load's head start; a good battery shows no warning
	double ready = 0;
	bool battery = false;
	for (double t = 1.0; t < 6.0 && ready == 0; t += 0.05) {
		run(*p, 0.05);
		battery = battery || lcdLine(*p, 0).contains("Battery");
		if (lcdLine(*p, 0).startsWith("PTN"))
			ready = t + 0.05;
	}
	check(ready > 3.0 && ready < 4.5, "on again: the firmware boots to " + lcdLine(*p, 0) + " in " + juce::String(ready, 2) + " s (its logo, then WELCOME)");
	check(!battery, "on again: no \"Change Battery\" (the backup cell reads good)");
}

void testReadouts()
{
	std::printf("Readouts\n");
	auto p = make();
	bool all = true;
	for (auto *param : p->getParameters()) {
		auto *r = dynamic_cast<juce::RangedAudioParameter *>(param);
		if (r == nullptr)
			continue;
		for (float v : {0.0f, 0.13f, 0.5f, 0.77f, 1.0f}) {
			const auto text = r->getText(v, 64);
			const float back = r->getValueForText(text);
			if (std::abs(r->convertFrom0to1(back) - r->convertFrom0to1(v)) > 0.006f * (r->getNormalisableRange().end - r->getNormalisableRange().start) + 0.01f) {
				all = false;
				std::printf("    %s: %s -> %f (want %f)\n", r->getName(32).toRawUTF8(), text.toRawUTF8(), back, v);
			}
		}
	}
	check(all, "every readout types back to its value");
}

void testState()
{
	std::printf("State\n");
	auto a = make();
	a->prepareToPlay(kRate, kBlock);
	run(*a, 0.2);
	tapKey(*a, ry30::kUtility);
	auto &ram = a->machineForTests().board().ram();
	ram[0x7f00] = 0x5a;
	run(*a, 0.05);
	juce::MemoryBlock state;
	a->getStateInformation(state);
	auto b = make();
	b->setStateInformation(state.getData(), int(state.getSize()));
	b->prepareToPlay(kRate, kBlock);
	run(*a, 0.05);
	run(*b, 0.05);
	check(b->machineForTests().board().ram()[0x7f00] == 0x5a, "the unit's RAM comes back with the session");
	check(lcdLine(*b, 0) == lcdLine(*a, 0), "the screen as it was: " + lcdLine(*b, 0));
	// the same audio from both afterwards
	const auto oa = run(*a, 0.5, {{480, juce::MidiMessage::noteOn(1, 38, juce::uint8(100))}});
	const auto ob = run(*b, 0.5, {{480, juce::MidiMessage::noteOn(1, 38, juce::uint8(100))}});
	float diff = 0;
	size_t firstDiff = SIZE_MAX, onA = SIZE_MAX, onB = SIZE_MAX;
	for (size_t i = 0; i < std::min(oa.size(), ob.size()); ++i) {
		diff = std::max(diff, std::abs(oa[i] - ob[i]));
		if (firstDiff == SIZE_MAX && std::abs(oa[i] - ob[i]) > 1e-4f)
			firstDiff = i;
		if (onA == SIZE_MAX && std::abs(oa[i]) > 1e-3f)
			onA = i;
		if (onB == SIZE_MAX && std::abs(ob[i]) > 1e-3f)
			onB = i;
	}
	if (diff >= 1e-4f)
		std::printf("    first difference at %zu; onsets %zu, %zu; asleep %d %d\n", firstDiff, onA, onB, int(a->asleep()), int(b->asleep()));
	// the hiss isn't part of the state (a new stretch of it): within its peaks
	check(diff < 1e-3f, "the restored unit plays on as the saved one: " + juce::String(diff, 7));
	{ // saved before its first block is over, it is the unit as prepared, not one read while the audio runs
		auto first = make();
		first->prepareToPlay(kRate, kBlock);
		juce::MemoryBlock as, during;
		first->getStateInformation(as);
		std::vector<float> l(kBlock);
		float *out[ry30::Machine::kOutputs]{l.data()};
		first->machineForTests().render(out, kBlock);
		first->getStateInformation(during);
		check(during == as, "saved while its first block plays, it is as it was before that");
	}
	// a state another build wrote (its whole-unit part unreadable) keeps the SRAM, and so does one whose header is damaged
	for (const bool damaged : {false, true}) {
		auto c = make();
		auto tree = juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize())));
		juce::MemoryBlock unit(16);
		if (damaged)
			(unit = *tree.getProperty("unit").getBinaryData())[0] ^= 1;
		tree.setProperty("unit", juce::var(unit), nullptr);
		juce::MemoryBlock s2;
		juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), s2);
		c->setStateInformation(s2.getData(), int(s2.getSize()));
		c->prepareToPlay(kRate, kBlock);
		run(*c, 0.05);
		check(c->machineForTests().board().ram()[0x7f00] == 0x5a, juce::String("a state ") + (damaged ? "with a damaged header" : "from another build") + " keeps its SRAM");
	}
	for (const bool hasUnit : {false, true}) {
		auto c = make();
		const auto lost = lemus::test::memoryLost(*c, state, hasUnit, [&] { c->machineForTests().board().ram()[0x7f00] ^= 0xff; });
		check(lost.isEmpty(), juce::String("a state ") + (hasUnit ? "from another build" : "of the SRAM alone") + ", saved again at once, keeps its SRAM" + (lost.isEmpty() ? "" : ": not " + lost));
	}
	{
		const auto lost = lemus::test::otherRatesLost(
		    8.0,
		    [](double rate) {
			    const std::shared_ptr<RY30Processor> p(make());
			    p->prepareToPlay(rate, kBlock);
			    return std::shared_ptr<ry30::Machine>(p, &p->machineForTests());
		    },
		    [](ry30::Machine &m) {
			    for (const int b : {0x99, 36, 120})
				    m.board().midiIn(uint8_t(b));
			    m.wake();
		    },
		    [](ry30::Machine &m, int n) {
			    std::vector<float> l(size_t(n), 0.0f);
			    float *out[ry30::Machine::kOutputs]{l.data()};
			    m.render(out, n);
			    return l;
		    },
		    [](ry30::Machine &m) {
			    std::vector<uint8_t> s;
			    m.saveState(s);
			    return s;
		    });
		check(lost.isEmpty(), "saved at another rate and opened at 48 kHz, it plays as one saved there" + (lost.isEmpty() ? juce::String() : " (not from " + lost + ")"));
	}
	const auto lost = lemus::test::otherPlacesLost<ry30::Resampler>(ry30::Machine::kNativeRate, [](const auto &a, auto &b) { b.setPhase(a.phase()); });
	check(lost.isEmpty(), "saved at another rate, it plays at its speed and in place from the first sample" + (lost.isEmpty() ? juce::String() : " (not from " + lost + ")"));
}

void testSysExAtPlay()
{
	std::printf("SysEx at Play\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	std::vector<uint8_t> tuning(420, 0x10);
	tuning.front() = 0xf0;
	tuning[1] = 0x7f;
	tuning.back() = 0xf7;
	const auto sx = juce::MidiMessage::createSysExMessage(tuning.data() + 1, int(tuning.size()) - 2);
	const auto out = run(*p, 0.3, {{0, sx}, {48, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}});
	size_t first = 0;
	while (first < out.size() && std::abs(out[first]) < 0.005f)
		++first;
	check(first < size_t(0.03 * kRate), "a host's 420-byte SysEx doesn't hold back the next note: it sounds " + juce::String(1000.0 * double(first) / kRate, 1) + " ms in");

	// a 20 KB SysEx of Yamaha's (an all-data bulk dump can be 64 KB): every byte goes on the line,
	// so a note sent after it sounds once the cable has carried it all, about 6.4 s later
	auto q = make();
	q->prepareToPlay(kRate, kBlock);
	run(*q, 0.2);
	std::vector<uint8_t> big(20000, 0x00);
	big[0] = 0xf0;
	big[1] = 0x43;
	big[2] = 0x7f; // a sub-status the firmware has no use for
	big.back() = 0xf7;
	const auto bigSx = juce::MidiMessage::createSysExMessage(big.data() + 1, int(big.size()) - 2);
	const auto late = run(*q, 8.0, {{0, bigSx}, {48, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}});
	size_t at = 0;
	while (at < late.size() && std::abs(late[at]) < 0.005f)
		++at;
	const double sec = double(at) / kRate;
	check(sec > 6.0 && sec < 7.0, "a note after a 20 KB SysEx isn't lost: it sounds once the SysEx is through, " + juce::String(sec, 2) + " s in");
}

// SYNC over many starts (one start doesn't show a start that is late only by where the firmware's
// polling stands, or only when the host starts past a bar). The unit is in song mode, SYNC on, the
// host stopped; `measure` is a measure of the song to start in.
void syncStarts(RY30Processor &p, Head &head, int measure)
{
	const double clockMs = 60000.0 / head.bpm / 24.0;
	auto start = [&](double ppq, double aheadMs, int idleSamples, double seconds) {
		head.playing = false;
		run(p, 1.2 + double(idleSamples) / kRate, {}, -1, nullptr, &head);
		head.playing = true;
		head.ppq = ppq + aheadMs / 1000.0 * head.bpm / 60.0;
		const auto y = run(p, seconds, {}, -1, nullptr, &head);
		head.playing = false;
		return y;
	};
	auto firstMs = [](const std::vector<float> &v) {
		size_t i = 0;
		while (i < v.size() && std::abs(v[i]) < 0.005f)
			++i;
		return i < v.size() ? 1000.0 * double(i) / kRate : -1.0;
	};
	// envelopes in 1 ms frames, and the lag (ms) at which `b` best matches `a` from `fromMs` on
	auto env = [](const std::vector<float> &v, double fromMs, int frames) {
		std::vector<double> e(size_t(frames), 0.0);
		const int w = int(kRate / 1000);
		const long first = std::lround(fromMs * kRate / 1000.0);
		for (int f = 0; f < frames; ++f)
			for (long i = first + long(f) * w; i < first + long(f + 1) * w; ++i)
				if (i >= 0 && size_t(i) < v.size())
					e[size_t(f)] += double(v[size_t(i)]) * v[size_t(i)];
		return e;
	};
	auto lagOf = [&](const std::vector<float> &a, double aFromMs, const std::vector<float> &b, double bFromMs, int frames, double *match) {
		const auto ea = env(a, aFromMs, frames);
		double best = -1, at = 0;
		for (int l = -40; l <= 160; ++l) {
			const auto eb = env(b, bFromMs + l, frames);
			double ab = 0, aa = 0, bb = 0;
			for (size_t i = 0; i < ea.size(); ++i)
				ab += ea[i] * eb[i], aa += ea[i] * ea[i], bb += eb[i] * eb[i];
			if (const double c = ab / std::sqrt(aa * bb + 1e-30); c > best)
				best = c, at = l;
		}
		*match = best;
		return at;
	};
	for (const bool songMode : {false, true}) {
		head.playing = false;
		run(p, 0.5, {}, -1, nullptr, &head); // (the mode keys do nothing while it runs)
		tapKey(p, songMode ? ry30::kSong : ry30::kPattern);
		check(lcdLine(p, 1).startsWith("00w") == songMode, songMode ? "song mode" : "pattern mode");
		const juce::String mode = songMode ? "song mode, measure " + juce::String(measure) : juce::String("pattern mode, the top");
		const double bar = songMode ? 4.0 * (measure - 1) : 0.0;
		// 40 starts from the bar, the host stopped 0.37 ms longer before each
		const auto onBar = start(bar, 0, 0, 1.6);
		// its steps against the host's grid: each sound's onset (a 1 ms frame 4 times the loudest of
		// the 4-20 ms before it), ms past the nearest 16th
		{
			const auto e = env(onBar, 0, 1600);
			const double step = 60000.0 / head.bpm / 4.0, latencyMs = 1000.0 * p.getLatencySamples() / kRate;
			double first = -1, lateLo = 1e9, lateHi = -1e9, last = -1e9;
			int n = 0;
			for (size_t k = 0; k < e.size(); ++k) {
				double before = 0;
				for (size_t j = k >= 20 ? k - 20 : 0; j + 4 <= k; ++j)
					before = std::max(before, e[j]);
				if (e[k] < 48 * 0.01 * 0.01 || e[k] < 16 * before || double(k) - last < 60)
					continue;
				last = double(k);
				const double off = double(k) - step * std::round(double(k) / step);
				if (first < 0)
					first = off;
				else
					lateLo = std::min(lateLo, off), lateHi = std::max(lateHi, off), ++n;
			}
			std::printf("      %s: the first step %.0f ms after the host's bar, %d later ones %.0f to %.0f ms after their 16ths (reported latency %.1f ms)\n", mode.toRawUTF8(),
			            first, n, lateLo, lateHi, latencyMs);
			// (a third of a sync clock allowed: the onset is a sound's attack reaching the frame's threshold)
			check(n >= 3 && lateLo > latencyMs - clockMs / 3 && lateHi < latencyMs + clockMs / 3,
			      "SYNC, " + mode + ": the steps after the first fall on the host's grid, the reported latency after it");
		}
		double lo = 1e9, hi = -1e9, worst = 0;
		for (int k = 0; k < 40; ++k) {
			const auto y = start(bar, 0, 18 * k, 0.9);
			const double t = firstMs(y);
			lo = std::min(lo, t), hi = std::max(hi, t);
			double m = 0;
			const double lag = lagOf(onBar, 200, y, 200, 600, &m);
			worst = std::max(worst, std::abs(lag));
			if (std::getenv("RY30_SYNC_LAB") != nullptr)
				std::printf("        start %2d: first %.1f ms, lag %+.0f (match %.3f), LCD \"%s\"\n", k, t, lag, m, lcdLine(p, 1).toRawUTF8());
		}
		std::printf("      %s, 40 starts: the first step %.1f to %.1f ms after the host's start, the later steps within %.0f ms of each other\n", mode.toRawUTF8(), lo, hi, worst);
		check(lo >= 0 && hi - lo < 0.5 * clockMs && worst < 0.25 * clockMs, "SYNC, " + mode + ": none of 40 starts comes a clock or a step late");
		// a host that compensates latency runs the track ahead of its timeline: a start from a bar
		// comes with the first block already past it
		bool ok = true;
		for (const double aheadMs : {2.0, 7.0, 20.0, 45.0, 60.0}) {
			const auto y = start(bar, aheadMs, 0, 1.6);
			double m = 0;
			const double lag = lagOf(onBar, 200 + aheadMs, y, 200, 1000, &m);
			const double t = firstMs(y);
			std::printf("      %s, a start %.0f ms past the bar: the first sound %.1f ms after the start, the later steps %+.0f ms off the grid (match %.3f)\n", mode.toRawUTF8(),
			            aheadMs, t, lag, m);
			ok = ok && t >= 0 && t < hi + 0.25 * clockMs && std::abs(lag) < 0.25 * clockMs && m > 0.8; // (48 starts matched 0.85 to 0.99)
		}
		check(ok, "SYNC, " + mode + ": a start past a bar (a host running the track ahead) plays the bar's step at once and the next steps on the grid");
		if (songMode) { // and one just before a bar finds its place in the song as one on it does
			const double before = 0.8 * clockMs;
			const auto y = start(bar, -before, 0, 1.6);
			double m = 0;
			const double lag = lagOf(onBar, 200 - before, y, 200, 1000, &m), late = firstMs(y) - before, on = firstMs(onBar);
			check(late >= 0 && late < on + 0.25 * clockMs && std::abs(lag) < 0.25 * clockMs && m > 0.8,
			      "SYNC, " + mode + ": a start " + juce::String(before, 0) + " ms before a bar plays its first step " + juce::String(late, 1) + " ms after it (from the bar itself " + juce::String(on, 1) +
			          "), the later ones " + juce::String(lag, 0) + " ms off");
		}
	}
	head.playing = false;
	run(p, 0.3, {}, -1, nullptr, &head);
}

// SYNC sets the unit's own SYNC CLOCK (the byte UTILITY's page writes, 184B): on MIDI, off INTERNAL.
void testSyncClock()
{
	std::printf("SYNC and the unit's SYNC CLOCK\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	const auto clock = [&] { return int(p->machineForTests().board().ram()[0x184b]); };
	const auto sync = [&](bool on) { p->params().getParameter(RY30Processor::kSyncId)->setValueNotifyingHost(on ? 1.0f : 0.0f); };
	run(*p, 0.3);
	const int fresh = clock();
	sync(true);
	run(*p, 0.1);
	const int on = clock();
	sync(false);
	run(*p, 0.1);
	check(fresh == 0 && on == 1 && clock() == 0, "HOST puts it on MIDI, OFF back on INTERNAL");
	{ // HOST again, played by the DAW, and off (09B1: the place in the pattern)
		Head head;
		p->setPlayHead(&head);
		for (const int k : {ry30::kPattern, ry30::kNum1, ry30::kNum0, ry30::kNum0})
			tapKey(*p, k, 0.08, 0.2);
		sync(true);
		run(*p, 0.1);
		head.playing = true;
		run(*p, 1.0, {}, -1, nullptr, &head);
		const bool played = p->display().running;
		head.playing = false;
		run(*p, 0.3, {}, -1, nullptr, &head);
		sync(false);
		run(*p, 0.1);
		tapKey(*p, ry30::kStart);
		std::array<int, 3> at{};
		for (int &a : at)
			run(*p, 0.23), a = p->machineForTests().board().ram()[0x9b2];
		tapKey(*p, ry30::kStop);
		check(played && at[0] != at[1] && at[1] != at[2], "and START plays then, on its own clock");
		p->setPlayHead(nullptr);
	}
	// playing on its own clock: SYNC waits for it to stop
	for (const int k : {ry30::kPattern, ry30::kNum1, ry30::kNum0, ry30::kNum0, ry30::kStart})
		tapKey(*p, k, 0.08, 0.2);
	sync(true);
	run(*p, 0.3);
	const bool waits = clock() == 0 && p->display().running;
	tapKey(*p, ry30::kStop);
	check(waits && clock() == 1, "turned on while the sequencer plays, once it stops");
	// sessions: SYNC off keeps the unit's own setting; SYNC on puts it on MIDI, whatever was saved
	const auto load = [&](bool withSync, int saved) {
		p->machineForTests().board().ram()[0x184b] = uint8_t(saved);
		run(*p, 0.1);
		juce::MemoryBlock state;
		p->getStateInformation(state);
		auto tree = juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize())));
		tree.getChildWithProperty("id", RY30Processor::kSyncId).setProperty("value", withSync ? 1.0f : 0.0f, nullptr);
		juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), state);
		auto q = make();
		q->prepareToPlay(kRate, kBlock);
		q->setStateInformation(state.getData(), int(state.getSize()));
		run(*q, 0.3);
		return int(q->machineForTests().board().ram()[0x184b]);
	};
	sync(false);
	run(*p, 0.1);
	const int off = load(false, 1), onToo = load(true, 0);
	check(off == 1 && onToo == 1, "a session with SYNC off keeps the unit's own setting; one with SYNC on puts it on MIDI");
	{ // turned off (automation) between the load and the first block
		sync(true);
		run(*p, 0.1);
		juce::MemoryBlock state;
		p->getStateInformation(state);
		auto q = make();
		q->prepareToPlay(kRate, kBlock);
		q->setStateInformation(state.getData(), int(state.getSize()));
		q->params().getParameter(RY30Processor::kSyncId)->setValueNotifyingHost(0.0f);
		run(*q, 0.3);
		const int now = int(q->machineForTests().board().ram()[0x184b]);
		check(clock() == 1 && now == 0, "one with SYNC on, turned off before the first block: back on INTERNAL");
	}
	{ // a session saved with SYNC on while the unit played on its own clock (SYNC was still waiting for its Stop)
		auto own = make();
		own->prepareToPlay(kRate, kBlock);
		run(*own, 0.3);
		for (const int k : {ry30::kPattern, ry30::kNum1, ry30::kNum0, ry30::kNum0, ry30::kStart})
			tapKey(*own, k, 0.08, 0.2);
		own->params().getParameter(RY30Processor::kSyncId)->setValueNotifyingHost(1.0f);
		run(*own, 0.3);
		const bool was = own->display().running && own->machineForTests().board().ram()[0x184b] == 0;
		juce::MemoryBlock state;
		own->getStateInformation(state);
		auto q = make();
		Head head;
		q->setPlayHead(&head);
		q->prepareToPlay(kRate, kBlock);
		q->setStateInformation(state.getData(), int(state.getSize()));
		run(*q, 0.3, {}, -1, nullptr, &head);
		const bool stopped = !q->display().running && q->machineForTests().board().ram()[0x184b] == 1;
		head.playing = true;
		run(*q, 1.0, {}, -1, nullptr, &head);
		const bool plays = q->display().running;
		juce::MemoryBlock synced;
		q->getStateInformation(synced);
		head.playing = false;
		run(*q, 0.3, {}, -1, nullptr, &head);
		check(was && stopped && plays && !q->display().running, "a session saved playing on its own clock with SYNC on stops as it loads, then plays and stops with the host");
		q->setPlayHead(nullptr);
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
		auto app = make();
		app->prepareToPlay(kRate, kBlock);
		app->setStateInformation(synced.getData(), int(synced.getSize()));
		run(*app, 0.5);
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
		check(!app->display().running && app->machineForTests().board().ram()[0x184b] == 0, "standalone: one saved while the DAW played stops, back on its own clock");
	}
}

void testSync()
{
	testSyncClock();
	std::printf("SYNC\n");
	auto p = make();
	Head head;
	p->setPlayHead(&head);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	// a song recorded from the panel on the unit's own clock (SONG, REC, START, pattern numbers each
	// with ENTER, STOP): for the mid-song starts below
	tapKey(*p, ry30::kSong);
	tapKey(*p, ry30::kRec);
	tapKey(*p, ry30::kStart);
	const int digit[10] = {ry30::kNum0, ry30::kNum1, ry30::kNum2, ry30::kNum3, ry30::kNum4, ry30::kNum5, ry30::kNum6, ry30::kNum7, ry30::kNum8, ry30::kNum9};
	for (int part = 0; part < 48; ++part) { // a long song, which takes the unit longest to locate in
		for (const char *c = part % 2 ? "106" : "100"; *c != 0; ++c)
			tapKey(*p, digit[*c - '0'], 0.04, 0.06);
		tapKey(*p, ry30::kEnter, 0.04, 0.1);
	}
	tapKey(*p, ry30::kStop, 0.08, 0.5);
	const bool song = lcdLine(*p, 1).startsWith("00w");
	// SYNC CLOCK = MIDI on the unit (UTILITY, page 4 SYSTEM, ENTER, JOB 01, INC), from its panel
	tapKey(*p, ry30::kUtility);
	for (int i = 0; i < 3; ++i)
		tapKey(*p, ry30::kPagePlus);
	tapKey(*p, ry30::kEnter);
	tapKey(*p, ry30::kInc);
	const bool midiClock = lcdLine(*p, 1).contains("MIDI");
	tapKey(*p, ry30::kExit);
	tapKey(*p, ry30::kExit);
	// preset pattern 100 (Funk1V)
	for (const int k : {ry30::kPattern, ry30::kNum1, ry30::kNum0, ry30::kNum0})
		tapKey(*p, k, 0.08, 0.2);
	check(midiClock && lcdLine(*p, 0).contains("Funk1V") && lcdLine(*p, 0).contains("Ext"), "SYNC CLOCK = MIDI set from the panel: the tempo reads Ext");
	p->params().getParameter(RY30Processor::kSyncId)->setValueNotifyingHost(1.0f);
	const auto stopped = run(*p, 0.5, {}, -1, nullptr, &head);
	check(peak(stopped) < 0.002f, "the host stopped: the pattern waits");
	head.playing = true;
	head.ppq = 0;
	const auto rolling = run(*p, 2.0, {}, -1, nullptr, &head);
	size_t first = 0;
	while (first < rolling.size() && std::abs(rolling[first]) < 0.005f)
		++first;
	check(peak(rolling) > 0.05f, "the host plays: the pattern plays");
	check(first < size_t(0.012 * kRate), "its first step sounds " + juce::String(1000.0 * double(first) / kRate, 1) + " ms after the host's start");
	head.playing = false;
	run(*p, 0.3, {}, -1, nullptr, &head);
	const auto after = run(*p, 1.0, {}, -1, nullptr, &head);
	check(peak(after, size_t(0.6 * kRate)) < 0.002f, "the host stops: the pattern stops");
	{ // a click on a bar line while it plays, in a long block full of MIDI: the start still waits for the unit's
	  // own stop only (every message put the look at it off, until the bar line was too long ago)
		head.ppq = 0;
		head.playing = true;
		run(*p, 1.0, {}, -1, nullptr, &head);
		head.bpm = 180;
		head.ppq = 16;
		juce::AudioBuffer<float> b(p->getTotalNumOutputChannels(), 4096);
		juce::MidiBuffer mb;
		const uint8_t other[] = {0xf0, 0x7e, 0xf7}; // (nothing to the RY30)
		for (int at = 15; at < 4096; at += 16)
			mb.addEvent(other, 3, at);
		p->processBlock(b, mb);
		head.ppq += head.bpm / 60.0 * 4096 / kRate;
		run(*p, 0.1, {}, -1, nullptr, &head);
		check(p->display().running, "a jump to a bar line in a block full of MIDI: the pattern starts on it");
		head.playing = false;
		head.bpm = 120;
		run(*p, 1.0, {}, -1, nullptr, &head);
	}
	// song mode: the host starting mid-song (Song Position, Continue once located), a loop's wrap
	tapKey(*p, ry30::kSong);
	auto measure = [&] { return lcdLine(*p, 1).substring(5, 8).getIntValue(); };
	// the song from the top, to compare with
	head.playing = true;
	head.ppq = 0;
	const int from = 40; // 2 s a measure at 120 BPM
	const auto top = run(*p, 2.0 * from + 2.0, {}, -1, nullptr, &head);
	head.playing = false;
	run(*p, 0.5, {}, -1, nullptr, &head);
	head.playing = true;
	head.ppq = 4.0 * (from - 1);
	const auto mid = run(*p, 1.5, {}, -1, nullptr, &head);
	const int at = measure();
	// against the same stretch from the top: envelopes in 10 ms frames, the start's own lag allowed
	auto env = [](const std::vector<float> &v, size_t start, int frames) {
		std::vector<double> e(size_t(frames), 0.0);
		for (int f = 0; f < frames; ++f)
			for (size_t i = start + size_t(f) * 480; i < start + size_t(f + 1) * 480 && i < v.size(); ++i)
				e[size_t(f)] += double(v[i]) * v[i];
		return e;
	};
	auto corr = [](const std::vector<double> &a, const std::vector<double> &b) {
		double ab = 0, aa = 0, bb = 0;
		for (size_t i = 0; i < a.size() && i < b.size(); ++i)
			ab += a[i] * b[i], aa += a[i] * a[i], bb += b[i] * b[i];
		return ab / std::sqrt(aa * bb + 1e-30);
	};
	const size_t ref = size_t(double(from - 1) * 2.0 * kRate);
	// (from 200 ms on: from the top, the last measure's tails ring into it; a start has none)
	const auto em = env(mid, 20 * 480, 120);
	double best = 0;
	int lag = 0;
	for (int l = 0; l < 4; ++l) // up to 30 ms late
		if (const double c = corr(env(top, ref + 20 * 480 - size_t(l) * 480, 120), em); c > best)
			best = c, lag = l;
	check(at == from && best > 0.95, "a start mid-song (measure " + juce::String(from) + ") plays as the song does there: shown measure " + juce::String(at) +
	                                     ", envelope match " + juce::String(best, 3) + " after 200 ms, " + juce::String(10 * lag) + " ms late");
	// a loop's wrap back to there
	head.ppq = 4.0 * (from - 1);
	const auto wrapped = run(*p, 1.5, {}, -1, nullptr, &head);
	// (from 200 ms on, as above)
	double bestWrap = 0;
	for (int l = 0; l < 4; ++l)
		bestWrap = std::max(bestWrap, corr(env(top, ref + 20 * 480 - size_t(l) * 480, 120), env(wrapped, 20 * 480, 120)));
	check(measure() == from && bestWrap > 0.95, "a loop's wrap plays on from the loop's start: envelope match " + juce::String(bestWrap, 3) + " after 200 ms");
	head.playing = false;
	run(*p, 0.3, {}, -1, nullptr, &head);
	check(p->getLatencySamples() >= juce::roundToInt(0.003 * kRate), "the firmware's 3 ms lag is in the reported latency: " + juce::String(p->getLatencySamples()) + " samples");
	syncStarts(*p, head, from);
	// past measure 1024, further than a Song Position goes: it plays on in time, not on a flood of
	// the clocks since then ("MIDI Buffer Full")
	head.playing = true;
	head.ppq = 4.0 * 2000;
	const auto far = run(*p, 2.0, {}, -1, nullptr, &head);
	check(peak(far) > 0.05f && !lcdLine(*p, 0).contains("Full"), "a start at measure 2001 plays: " + lcdLine(*p, 0).trim());
	head.playing = false;
	run(*p, 0.3, {}, -1, nullptr, &head);
	p->setPlayHead(nullptr);
}

// The panel draws again only what has changed (an open panel at rest draws nothing): what its
// repaints cover, painted alone tick by tick, must come to the same picture as drawing it whole.
struct RepaintSpy final : juce::CachedComponentImage {
	juce::Rectangle<int> whole;
	std::vector<juce::Rectangle<int>> rects;
	void paint(juce::Graphics &) override {}
	bool invalidateAll() override { return invalidate(whole); }
	bool invalidate(const juce::Rectangle<int> &r) override
	{
		if (const auto in = r.getIntersection(whole); !in.isEmpty())
			rects.push_back(in);
		return false;
	}
	void releaseResources() override {}
};

// The standalone app: SYNC has no HOST (the app has no transport for it), a state from a DAW with it
// on loads with it off, REAR still clicks right, and with SYNC CLOCK set to
// MIDI the unit follows MIDI clock from the app's MIDI input. In a DAW, HOST is there and works.
void testStandalone()
{
	using V = ry30::HardwareView;
	using lemus::panel::Bar;
	std::printf("The standalone app: no SYNC: HOST\n");
	auto click = [](V &v, juce::Point<float> at) {
		const auto now = juce::Time::getCurrentTime();
		auto src = juce::Desktop::getInstance().getMainMouseSource();
		const juce::MouseEvent e(src, at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	const float syncX = Bar::kLeft + Bar::kSyncList / 2, rearX = Bar::kLeft + Bar::kSyncList + Bar::kGap + Bar::kRear / 2;
	juce::MemoryBlock synced; // a state saved in a DAW with SYNC on
	{
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<RY30Editor *>(ed.get())->viewForTests();
		const float y = float(v.panelHeight()) + float(V::kBarHeight) / 2;
		check(!RY30Processor::standaloneApp(), "in a DAW: not the app");
		lemus::test::pickSync(v, {syncX, y}, "HOST");
		v.timerCallbackForTests();
		check(p->synced(), "in a DAW: SYNC, the bar's first pill, goes to HOST and stays there");
		p->getStateInformation(synced);
		lemus::test::syncListChecks(*p, v, {syncX, y}, {"OFF", "HOST", "PATTERN"}, check);
		click(v, {rearX, y});
		check(v.rearShown(), "in a DAW: REAR is the pill after SYNC");
		p->setStateInformation(synced.getData(), int(synced.getSize()));
		check(p->synced(), "in a DAW: a state saved with SYNC on loads with it on");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	{
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		p->setStateInformation(synced.getData(), int(synced.getSize()));
		run(*p, 0.3);
		check(RY30Processor::standaloneApp() && !p->synced(), "standalone: a state from a DAW with SYNC on loads with it off, there is no transport to follow");
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<RY30Editor *>(ed.get())->viewForTests();
		const float y = float(v.panelHeight()) + float(V::kBarHeight) / 2;
		v.timerCallbackForTests();
		check(!p->synced(), "standalone: and it stays off with the panel open");
		lemus::test::syncListChecks(*p, v, {syncX, y}, {"OFF", "PATTERN"}, check);
		click(v, {Bar::kLeft + Bar::kSyncList + Bar::kGap / 2, y});
		check(!v.rearShown() && !p->synced() && !p->patterns(), "standalone: a click between the bar's pills does nothing");
		click(v, {rearX, y});
		check(v.rearShown(), "standalone: REAR is the pill after SYNC");
		run(*p, 0.5);
		// SYNC CLOCK = MIDI from the panel (UTILITY, page 4 SYSTEM, ENTER, JOB 01, INC), preset
		// pattern 100, then MIDI clock on the app's MIDI input at 120 BPM: Start and two seconds of clocks
		tapKey(*p, ry30::kUtility);
		for (int i = 0; i < 3; ++i)
			tapKey(*p, ry30::kPagePlus);
		tapKey(*p, ry30::kEnter);
		tapKey(*p, ry30::kInc);
		const bool midiClock = lcdLine(*p, 1).contains("MIDI");
		tapKey(*p, ry30::kExit);
		tapKey(*p, ry30::kExit);
		for (const int k : {ry30::kPattern, ry30::kNum1, ry30::kNum0, ry30::kNum0})
			tapKey(*p, k, 0.08, 0.2);
		const auto waiting = run(*p, 0.5);
		std::vector<std::pair<int, juce::MidiMessage>> clock{{0, juce::MidiMessage::midiStart()}};
		for (int at = 1000; at < int(2 * kRate); at += 1000)
			clock.push_back({at, juce::MidiMessage::midiClock()});
		const auto rolling = run(*p, 2.0, clock);
		run(*p, 0.5, {{0, juce::MidiMessage::midiStop()}});
		const auto stopped = run(*p, 1.0);
		check(midiClock && peak(waiting) < 0.002f && peak(rolling) > 0.05f && peak(stopped, size_t(0.5 * kRate)) < 0.002f && !p->synced(),
		      "standalone: SYNC CLOCK = MIDI, MIDI Start and clock from the MIDI input play the pattern, Stop stops it");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
}

// SYNC: PATTERN (host/PatternNotes.h, core/patternplayer.h): an RY30 for the shared checks (tests/patterns.h). As a sound starts
// the firmware's own pointer (09AF) is at its event: that tells whose step it is.
using lemus::test::PatternLab;
using lemus::test::PatternStep;
constexpr int kDirectory = 0x3a6a, kFirstPattern = 0x3bfa, kPatternsEnd = 0x147e;
void setSwitch(RY30Processor &p, const char *id, bool on) { p.params().getParameter(id)->setValueNotifyingHost(on ? 1.0f : 0.0f); }
uint8_t &ramAt(RY30Processor &p, int a) { return p.machineForTests().board().ram()[size_t(a)]; }
int wordAt(RY30Processor &p, int a) { return ramAt(p, a) << 8 | ramAt(p, a + 1); }
// A pattern of so many 16ths, a sound on each of `on` of them: written at `at`, which moves on. Each one's address goes to `told`.
void writePattern(RY30Processor &p, int number, int &at, int length, const std::vector<std::pair<int, int>> &on, const std::function<void(int)> &told = {})
{
	const auto put = [&](int v) { ramAt(p, at++) = uint8_t(v); };
	int d = kDirectory + 4 * number;
	for (const int v : {0x80 | (at - kFirstPattern) >> 8, at - kFirstPattern, 23 + length, 4})
		ramAt(p, d++) = uint8_t(v);
	int last = 0;
	for (const auto &[step, sound] : on) {
		put(0x80 | (6 * step - last));
		last = 6 * step;
		if (told)
			told(at);
		put(sound), put(50);
	}
	put(0x80 | (6 * length - last));
	ramAt(p, kPatternsEnd) = uint8_t(at >> 8);
	ramAt(p, kPatternsEnd + 1) = uint8_t(at);
}
// The unit looks at a pattern as it is picked: again, after one written is the one it is at.
void pickAgain(RY30Processor &p)
{
	const int here = ramAt(p, ry30::Board::kPatternAddr);
	for (const int n : {here == 99 ? 98 : 99, here})
		p.machineForTests().board().pickPattern(n), run(p, 0.1);
}
lemus::test::PatternUnit patternUnit()
{
	auto owned = make();
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	p->setRateAndBufferSizeDetails(PatternLab::kRate, 512);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 0.3);
	std::map<int, int> notes; // of the steps, by address
	std::mt19937 rnd(3);
	int at = kFirstPattern;
	unit.tunes.resize(ry30::PatternPlayer::kPatterns);
	for (int k = 0; k < ry30::PatternPlayer::kPatterns; ++k) {
		const int length = 3 + int(rnd() % 14);
		std::vector<std::pair<int, int>> on;
		for (int s = 0; s < length; ++s)
			on.push_back({s, int(rnd() % 96)});
		auto &tune = unit.tunes[size_t(k)];
		writePattern(*p, k, at, length, on, [&](int a) {
			tune.push_back(1 + k * 16 + int(tune.size()));
			notes[a] = tune.back();
		});
	}
	pickAgain(*p);
	setSwitch(*p, RY30Processor::kPatternsId, true);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 0.5);
	unit.p = std::move(owned);
	unit.group = ry30::PatternPlayer::kPatterns;
	unit.late = ry30::PatternPlayer::late(PatternLab::kRate) / PatternLab::kRate;
	unit.behind = 0.0030;
	unit.cut = 0.032;
	unit.ready = 0.5;
	unit.whole = true;
	unit.runs = [p] { return ry30::PatternPlayer::running(p->machineForTests().board()); };
	unit.keys = {[p](bool down) { p->setKey(ry30::kStart, down); }, [p](bool down) { p->setKey(ry30::kStop, down); }};
	unit.steps = [p, notes, was = p->machineForTests().board().tg().keyOns()](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		auto &m = p->machineForTests();
		const auto ons = m.board().tg().keyOns();
		if (std::exchange(was, ons) >= ons) // (fewer after POWER)
			return;
		if (const auto it = notes.find(wordAt(*p, 0x9af)); it != notes.end())
			tell(n + int(m.latencySamples()), it->second);
	};
	return unit;
}

void testPatterns()
{
	std::printf("SYNC: PATTERN\n");
	const auto makeUnit = [] { return patternUnit(); };
	const auto say = [](bool ok, const juce::String &what) { check(ok, what); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), makeUnit, say);
	lemus::test::patternChecks(makeUnit, say);
	constexpr double step = PatternLab::kStep;
	using ry30::PatternPlayer;
	const auto unitOf = [](PatternLab &lab) -> RY30Processor & { return static_cast<RY30Processor &>(*lab.unit.p); };
	const auto memory = [&](PatternLab &lab) { // the patterns, their directory and where they end
		auto &p = unitOf(lab);
		const auto &ram = p.machineForTests().board().ram();
		std::vector<uint8_t> v(ram.begin() + kDirectory, ram.begin() + wordAt(p, kPatternsEnd));
		v.insert(v.end(), ram.begin() + kPatternsEnd, ram.begin() + kPatternsEnd + 2);
		return v;
	};
	const auto midiSync = [&](PatternLab &lab) { return ramAt(unitOf(lab), ry30::Board::kSyncClockAddr) == 1; };
	const auto plays = [&](PatternLab &lab, int pattern) { // a note plays its pattern, on time from the first step
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		return lab.same(lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0), want) && !lab.unit.runs();
	};
	const auto playsFrom = [&](PatternLab &lab, int pattern) { // the panel at another page: its first step comes as soon as it is back, the rest on time
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		auto came = lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0);
		const bool first = !came.empty() && came[0].note == want[0].note && came[0].t > 0.095 && came[0].t < 0.1 + 0.080;
		if (!first)
			std::printf("      the first step at %.1f ms\n", came.empty() ? -1.0 : came[0].t * 1000);
		else
			came.erase(came.begin()), want.erase(want.begin());
		return first && lab.same(came, want) && !lab.unit.runs();
	};
	const auto press = [&](PatternLab &lab, int key) {
		unitOf(lab).setKey(key, true);
		lab.run({}, 0.06);
		unitOf(lab).setKey(key, false);
		return lab.run({}, 0.15);
	};
	const auto keysDown = [&](PatternLab &lab) {
		int down = 0;
		for (int key = 2 * 8; key < 7 * 8; ++key) // (the pads before them, PARAMETER after)
			down += unitOf(lab).machineForTests().board().key(key) ? 1 : 0;
		return down;
	};
	{
		// Whatever the panel is at, a session saved in it too: a note plays, and nothing stored changes.
		struct Mode {
			const char *name;
			std::vector<int> keys;
			std::array<int, 4> there; // 0A75, 93 and 0A55: what it is at and what is over that; and whether it runs
		};
		using namespace ry30;
		// (recording into 99, the last in the memory: the one recorded goes to its end)
		const Mode modes[] = {{"the pattern page", {}, {0, 0, 0, 0}},
		                      {"a pattern's first digit", {kPattern, kNum0}, {0, 0, 0, 0}},
		                      {"a pattern running on its own clock", {kPattern, kNum0, kNum1, kNum2, kStart}, {3, 0, 0, 1}},
		                      {"record standby", {kPattern, kNum0, kNum9, kNum9, kRec}, {4, 0, 0, 0}},
		                      {"a real-time recording", {kPattern, kNum0, kNum9, kNum9, kRec, kStart}, {5, 0, 0, 1}},
		                      {"a step recording", {kPattern, kNum0, kNum9, kNum9, kRec, kInc, kStart}, {6, 0, 0, 0}},
		                      {"a song", {kSong}, {1, 0, 0, 0}},
		                      {"a song playing", {kSong, kRec, kInc, kStart, kEnter, kStop, kStart}, {7, 0, 0, 1}},
		                      {"a song being edited", {kSong, kRec, kInc, kStart}, {10, 0, 0, 0}},
		                      {"UTILITY", {kUtility}, {2, 0, 0, 0}},
		                      {"a job of UTILITY's", {kUtility, kPagePlus, kPagePlus, kPagePlus, kEnter}, {2, 0, 0, 0}},
		                      {"VOICE EDIT", {kVoiceEdit}, {0, 1, 0, 0}},
		                      {"PAD BANK", {kPadBank}, {0, 2, 0, 0}},
		                      {"a page number asked for", {kPage}, {0, 0, 0, 0}},
		                      {"a macro's menu", {kMacro}, {0, 0, 1, 0}},
		                      {"a macro being recorded", {kMacroRec, kEnter}, {0, 0, 0, 0}}};
		for (const auto &mode : modes) {
			PatternLab lab(makeUnit()), opened(makeUnit());
			auto &p = unitOf(lab);
			const auto was = memory(lab);
			setSwitch(p, RY30Processor::kPatternsId, false);
			lab.run({}, 0.4);
			for (const int key : mode.keys)
				press(lab, key);
			const std::array<int, 4> at{ramAt(p, 0xa75), p.machineForTests().board().cpu().peek(0x93), ramAt(p, 0xa55), lab.unit.runs() ? 1 : 0};
			setSwitch(p, RY30Processor::kPatternsId, true);
			juce::MemoryBlock saved;
			p.getStateInformation(saved);
			setSwitch(unitOf(opened), RY30Processor::kPatternsId, false);
			opened.run({}, 0.1);
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			bool ok = at == mode.there && opened.unit.p->getLatencySamples() == p.getLatencySamples();
			if (!ok)
				std::printf("      at %d, %d, %d, %d: %s|%s\n", at[0], at[1], at[2], at[3], lcdLine(p, 0).toRawUTF8(), lcdLine(p, 1).toRawUTF8());
			for (auto *l : {&lab, &opened}) {
				l->run({}, 1.0);
				const bool then = plays(*l, 20) && plays(*l, 7), kept = memory(*l) == was;
				if (!then || !kept)
					std::printf("      %s: then %d, kept %d\n", l == &lab ? "itself" : "opened", then, kept);
				ok = ok && then && kept;
			}
			say(ok, "PATTERN from " + juce::String(mode.name) + ", and a session saved in it: notes play their patterns, and nothing stored changes");
		}
	}
	{
		// A session saved at any moment as a note plays: nothing goes on, no key stays down, and nothing stored changes.
		bool ok = true;
		for (int k = 0; k < 36; ++k) {
			PatternLab lab(makeUnit()), opened(makeUnit());
			const auto was = memory(lab);
			lab.run({{0.1, 24 + 11 + k, true}}, 0.1 + 0.002 * (k + 1));
			juce::MemoryBlock saved;
			lab.unit.p->getStateInformation(saved);
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			opened.unit.steps(1, {}, [](int, int) {});
			const auto came = opened.run({}, 1.0); // (a step the unit was already starting comes at once)
			const double at = 0.010 - opened.unit.p->getLatencySamples() / PatternLab::kRate;
			const bool silent = std::all_of(came.begin(), came.end(), [&](const auto &s) { return s.t < at; }) && !opened.unit.runs();
			const bool up = keysDown(opened) == 0, then = plays(opened, 3), kept = memory(opened) == was;
			if (!silent || !up || !then || !kept)
				std::printf("      %d ms after the note: silent %d, keys up %d, then %d, kept %d\n", 2 * (k + 1), silent, up, then, kept);
			ok = ok && silent && up && then && kept;
		}
		say(ok, "a session saved as a note plays opens silent, no key down, and nothing stored changes");
	}
	{
		// The half the unit is on: the presets once one is picked on the panel, between notes and under a held one; its own again.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		const auto was = memory(lab);
		const auto pick = [&](std::initializer_list<int> digits) {
			for (const int key : digits)
				press(lab, key);
		};
		const auto playing = [&](int n) { // the pattern a note plays
			lab.run({{0.0, n, true}}, 0.4);
			const int shown = p.display().pattern;
			lab.run({{0.0, n, false}}, 0.4);
			return !lab.unit.runs() && p.display().pattern < 0 ? shown : -2;
		};
		const int own = playing(24 + 5);
		pick({ry30::kPattern, ry30::kNum1, ry30::kNum0, ry30::kNum0});
		const int preset = playing(24 + 5), stays = playing(24 + 99);
		pick({ry30::kPattern, ry30::kNum0, ry30::kNum0, ry30::kNum0});
		check(own == 5 && preset == 105 && stays == 199 && playing(24 + 99) == 99 && plays(lab, 7), "the keys play the presets with one picked on the panel, and the unit's own patterns with one of those");
		lab.run({{0.0, 24 + 7, true}}, 0.4);
		pick({ry30::kNum1, ry30::kNum0, ry30::kNum0});
		lab.run({}, 4.0);
		const int over = p.display().pattern;
		lab.run({{0.0, 24 + 7, false}}, 0.4);
		check(over == 107 && playing(24 + 8) == 108 && memory(lab) == was, "one picked as a note plays: that note's own preset is next, and nothing stored changes");
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		for (const bool host : {true, false}) {
			lab.run({{0.0, 24 + 11, true}}, 0.45);
			setSwitch(p, RY30Processor::kSyncId, host);
			setSwitch(p, RY30Processor::kPatternsId, false);
			lab.playing = [](double) { return false; }; // (HOST would start it again at the next bar)
			lab.run({}, 0.4);
			const bool stopped = !lab.unit.runs() && p.display().pattern < 0;
			lab.playing = [](double) { return true; };
			if (!host)
				press(lab, ry30::kStart);
			const auto runs = lab.run({}, 4.0);
			say(stopped && midiSync(lab) == host && lab.unit.runs() && runs.size() > 12, host ? "SYNC from PATTERN to HOST under a held key: stopped, and it plays the pattern with the DAW"
			                                                                              : "SYNC from PATTERN to OFF under a held key: stopped, on its own clock, and START plays the pattern");
			setSwitch(p, RY30Processor::kPatternsId, true);
			setSwitch(p, RY30Processor::kSyncId, false);
			lab.run({}, 0.4);
			check(!lab.unit.runs() && midiSync(lab) && plays(lab, 17), "and back on PATTERN it is silent until the next note plays");
		}
		// The panel's keys between notes. A note takes over from all of them.
		press(lab, ry30::kSong);
		check(ramAt(p, 0xa75) == 1 && playsFrom(lab, 33), "SONG between notes, and the next one plays all the same");
		p.setKey(ry30::kTempo, true); // held through a note: as if it weren't
		lab.run({}, 0.1);
		check(plays(lab, 5), "a key held as a note comes doesn't get in its way");
		p.setKey(ry30::kTempo, false);
		p.setFootswitch(true);
		lab.run({}, 0.3);
		check(plays(lab, 6), "nor a footswitch");
		p.setFootswitch(false);
		lab.run({}, 0.3);
		p.setKey(RY30Processor::kPadBase + ry30::kPadG, true, 1.0f);
		const float pad = peak(run(p, 0.3));
		p.setKey(RY30Processor::kPadBase + ry30::kPadG, false);
		lab.unit.steps(1, {}, [](int, int) {}); // (not a pattern's)
		check(pad > 0.003f && plays(lab, 8), "and between notes the pads play");
		press(lab, ry30::kSong); // (PATTERN is pressed for the note then)
		p.params().getParameter(RY30Processor::kSelectorId)->setValueNotifyingHost(1.0f);
		p.setKey(RY30Processor::kPadBase + ry30::kPadG, true, 1.0f);
		lab.run({}, 0.1);
		bool stay = true;
		lab.also = [&](int64_t, int, juce::MidiBuffer &) {
			const auto &b = p.machineForTests().board();
			stay = stay && b.pad(ry30::kPadG) && b.matrix(7, ry30::kSelectorPositions - 1);
		};
		lab.run({{0.0, 24 + 8, true}, {0.4, 24 + 8, false}}, 0.6);
		lab.also = {};
		p.setKey(RY30Processor::kPadBase + ry30::kPadG, false);
		p.params().getParameter(RY30Processor::kSelectorId)->setValueNotifyingHost(0.0f);
		check(stay, "a note leaves a held pad and PARAMETER as they are");
	}
	{
		// A pattern with nothing stored is silent, with nothing before it and as the next one under a held key; the note after it plays.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		ramAt(p, kDirectory + 4 * 8) &= 0x7f;
		const auto one = lab.run({{0.1, 24 + 8, true}, {0.6, 24 + 8, false}}, 0.9);
		std::vector<PatternStep> want;
		const int length = int(lab.unit.tunes[2].size());
		lab.plays(want, 2, 0.1, length);
		const bool ends = lab.same(lab.run({{0.1, 24 + 2, true}, {0.1 + step, 24 + 8, true}, {0.2 + step, 24 + 2, false}, {0.1 + (length + 4) * step, 24 + 8, false}}, 0.5 + (length + 4) * step), want);
		check(one.empty() && ends && plays(lab, 9), "a pattern with nothing stored is silent, by itself and after another, and the next note plays");
	}
	{
		// A new unit: its own patterns are empty.
		const auto fresh = make();
		setSwitch(*fresh, RY30Processor::kPatternsId, true);
		fresh->prepareToPlay(kRate, kBlock);
		run(*fresh, 0.5);
		const auto stored = [&] {
			const auto &ram = fresh->machineForTests().board().ram();
			return std::vector<uint8_t>(ram.begin() + kDirectory, ram.end());
		};
		const auto was = stored();
		bool ok = true;
		for (const int n : {24, 24 + 37, 24 + 99}) {
			ok = ok && peak(run(*fresh, 3.0, {{0, note(n)}})) < 0.002f && fresh->display().pattern == n - 24;
			run(*fresh, 0.3, {{0, juce::MidiMessage::noteOff(10, n)}});
			ok = ok && !PatternPlayer::running(fresh->machineForTests().board());
		}
		check(ok && stored() == was, "on a new unit, with no patterns of its own, a note is silent, and nothing hangs or changes");
	}
	{
		// Notes don't play the voices, and POWER off and on under held keys leaves it silent until the next note.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		lab.run({{0.0, 24 + 9, true}}, 0.45);
		p.setPowered(false);
		lab.run({{0.1, 24 + 10, true}, {0.2, 24 + 9, false}}, 0.3);
		const bool dark = p.display().pattern < 0;
		p.setPowered(true);
		const bool silent = lab.run({}, 4.0).empty() && !lab.unit.runs();
		check(dark && silent && plays(lab, 12), "POWER off and on under held keys: silent until the next note plays");
		p.setPowered(false);
		setSwitch(p, RY30Processor::kPatternsId, false);
		lab.run({}, 0.2);
		p.setPowered(true);
		lab.run({}, 4.0);
		press(lab, ry30::kStart);
		const auto own = lab.run({}, 2.0);
		check(!midiSync(lab) && lab.unit.runs() && own.size() > 3, "SYNC to OFF with POWER off: on its own clock once it is back");
	}
	{
		// The sound itself: a pattern of one bass drum a quarter comes out on the DAW's grid, as with HOST.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		int at = kFirstPattern;
		writePattern(p, 0, at, 4, {{0, 0}});
		pickAgain(p);
		const auto heard = run(p, 3.0, {{int(0.5 * kRate), note(24, 100)}, {int(2.4 * kRate), juce::MidiMessage::noteOff(10, 24)}});
		const float top = peak(heard);
		std::vector<double> onsets;
		for (size_t i = 0; i < heard.size(); ++i)
			if (std::fabs(heard[i]) > 0.1f * top && (onsets.empty() || double(i) / kRate - onsets.back() > 0.3))
				onsets.push_back(double(i) / kRate);
		const double latency = p.getLatencySamples() / kRate;
		bool ok = onsets.size() == 4 && top > 0.003f;
		for (size_t k = 0; k < onsets.size(); ++k) {
			const double off = onsets[k] - latency - 0.5 - double(k) * 60 / PatternLab::kBpm;
			std::printf("%s%.1f", k == 0 ? "      off by, in ms: " : ", ", off * 1000);
			ok = ok && off > -0.001 && off < 0.006;
		}
		std::printf("\n");
		check(ok, "a pattern's sounds come out on time, the latency taken off");
		run(p, 8.0);
		check(p.asleep(), "and once they have died away it sleeps");
	}
	{
		// Anything at all: notes, the panel, POWER, SYNC, the DAW and its tempo. Afterwards it stops, and a note plays.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		Head head;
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
				p.setKey(2 * 8 + rng.nextInt(5 * 8), rng.nextBool());
			if (one(20))
				p.setKey(RY30Processor::kPadBase + rng.nextInt(ry30::kPadCount), rng.nextBool(), rng.nextFloat());
			if (one(100))
				p.setFootswitch(rng.nextBool());
			if (one(200))
				setSwitch(p, one(2) ? RY30Processor::kPatternsId : RY30Processor::kSyncId, rng.nextInt(4) > 0);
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
				const int which = 22 + rng.nextInt(104);
				midi.addEvent(one(2) ? juce::MidiMessage::noteOn(1, which, juce::uint8(100)) : juce::MidiMessage::noteOff(1, which), rng.nextInt(n));
			}
			play(n, midi);
		}
		p.setPowered(true);
		for (int key = 2 * 8; key < 7 * 8; ++key)
			p.setKey(key, false);
		for (int pad = 0; pad < ry30::kPadCount; ++pad)
			p.setKey(RY30Processor::kPadBase + pad, false);
		p.setFootswitch(false);
		setSwitch(p, RY30Processor::kSyncId, false);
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
		setSwitch(p, RY30Processor::kPatternsId, true);
		quiet(4.0, {juce::MidiMessage::allNotesOff(1)});
		const bool stopped = !lab.unit.runs();
		const auto on = quiet(0.5, {juce::MidiMessage::noteOn(1, 24 + 42, juce::uint8(100))});
		const bool ran = lab.unit.runs();
		const auto off = quiet(0.5, {juce::MidiMessage::noteOff(1, 24 + 42)});
		if (!(ok && stopped && ran && on.pattern % 100 == 42 && !lab.unit.runs() && off.pattern < 0))
			std::printf("      finite %d, stopped %d, ran %d as %d: %s|%s\n", ok, stopped, ran, on.pattern, lcdLine(p, 0).toRawUTF8(), lcdLine(p, 1).toRawUTF8());
		check(ok && stopped && ran && on.pattern % 100 == 42 && !lab.unit.runs() && off.pattern < 0, "8000 blocks of anything at all: afterwards it stops, and a note plays its pattern");
		p.setPlayHead(nullptr);
	}
}

void testRepaints()
{
	std::printf("Panel repaints\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 3.0); // past the boot
	std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
	auto &v = static_cast<RY30Editor *>(ed.get())->viewForTests();
	juce::Component frame;
	frame.setBounds(ed->getLocalBounds());
	auto *spy = new RepaintSpy;
	spy->whole = frame.getLocalBounds();
	frame.setCachedComponentImage(spy);
	frame.addAndMakeVisible(*ed);
	frame.setVisible(true);
	const int w = frame.getWidth(), h = frame.getHeight();
	juce::Image screen(juce::Image::ARGB, w, h, true);
	auto paintSome = [&] {
		for (const auto &r : spy->rects) {
			juce::Graphics g(screen);
			g.reduceClipRegion(r);
			ed->paintEntireComponent(g, true);
		}
		int64_t area = 0;
		for (const auto &r : spy->rects)
			area += int64_t(r.getWidth()) * r.getHeight();
		spy->rects.clear();
		return area;
	};
	// ticks at the panel's 30 Hz, the audio running between
	auto ticks = [&](double seconds, const std::vector<std::pair<int, juce::MidiMessage>> &midi = {}) {
		int64_t area = 0;
		for (int t = 0; t < juce::roundToInt(seconds * 30); ++t) {
			std::vector<std::pair<int, juce::MidiMessage>> now;
			for (const auto &[at, m] : midi)
				if (at >= t * 1600 && at < (t + 1) * 1600)
					now.push_back({at - t * 1600, m});
			run(*p, 1.0 / 30, now);
			v.timerCallbackForTests();
			area += paintSome();
		}
		return double(area) / (double(w) * h) / seconds;
	};
	v.timerCallbackForTests();
	spy->rects = {spy->whole};
	paintSome();
	const double rest = ticks(1.0);
	check(rest < 0.01, "at rest it draws " + juce::String(100 * rest, 1) + " % of the panel a second");
	// preset pattern 100 (Funk1V) playing (the LCD, the beat LED), pads hit from MIDI, keys held
	// and let go
	for (const int k : {ry30::kPattern, ry30::kNum1, ry30::kNum0, ry30::kNum0}) {
		p->setKey(k, true);
		ticks(0.1);
		p->setKey(k, false);
		ticks(0.2);
	}
	p->setKey(ry30::kStart, true);
	ticks(0.2);
	p->setKey(ry30::kStart, false);
	std::vector<std::pair<int, juce::MidiMessage>> hits;
	for (int i = 0; i < 6; ++i) {
		hits.push_back({int(0.25 * kRate * i), note(36 + 2 * i)});
		hits.push_back({int(0.25 * kRate * i + 0.1 * kRate), juce::MidiMessage::noteOff(10, 36 + 2 * i)});
	}
	const double playing = ticks(2.0, hits);
	p->setKey(ry30::kStop, true);
	ticks(0.2);
	p->setKey(ry30::kStop, false);
	ticks(0.5);
	const auto whole = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
	int differ = 0;
	{
		const juce::Image::BitmapData a(screen, juce::Image::BitmapData::readOnly), b(whole, juce::Image::BitmapData::readOnly);
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < w; ++x)
				differ += a.getPixelColour(x, y) != b.getPixelColour(x, y) ? 1 : 0;
	}
	check(playing > 0.0 && playing < 0.5, "a pattern playing, pads hit: it draws " + juce::String(100 * playing, 1) + " % of the panel a second");
	check(differ == 0, "and what it drew again comes to the panel drawn whole: " + juce::String(differ) + " pixels differ");
	ed.reset();
}

// Counts a view's repaints.
struct RepaintCount : juce::CachedComponentImage {
	int n = 0;
	void paint(juce::Graphics &) override {}
	bool invalidateAll() override { ++n; return false; }
	bool invalidate(const juce::Rectangle<int> &) override { ++n; return false; }
	void releaseResources() override {}
};

// The mouse over the panel, a pixel at a time: it redraws when the control under it changes, not at
// every move (tests/plugin.cpp, testMouseMoves).
void testHover()
{
	std::printf("Mouse over the panel\n");
	auto p = make();
	ry30::HardwareView view(*p);
	auto *count = new RepaintCount;
	view.setCachedComponentImage(count); // owned by the view
	view.setVisible(true);
	view.hoverForTests({});
	count->n = 0;
	int moves = 0;
	for (float y = 0.1f; y < 1.0f; y += 0.05f)
		for (int x = 0; x < view.getWidth(); ++x, ++moves)
			view.hoverForTests({float(x), y * float(view.getHeight())});
	const int redraws = count->n;
	view.setCachedComponentImage(nullptr);
	check(redraws > 0 && redraws * 10 < moves, "it redraws " + juce::String(redraws) + " times in " + juce::String(moves) + " moves");
}

// A voice with decay 0 holds its level for 5.46 s, then fades at 4.5 dB a second (demo song 2's last
// sound), and a state saved on the way carries the time on.
void testHeldVoice()
{
	std::printf("A held voice\n");
	const std::vector<uint8_t> wave(1 << 21, 0x40);
	ry30::Tg a(&wave), b(&wave);
	const auto s = std::make_unique<ry30::Tg::State>();
	a.save(*s);
	auto &c = s->ch[0];
	c = {};
	c.pitch = 0x0800;
	c.loopStart = c.pos = 0x100;
	c.loopEnd = 0x200;
	c.eg[0] = 0x40;
	c.level = c.panL = c.panR = 0xff;
	c.playing = true;
	c.egPhase = 2;
	c.env = 1;
	c.sinceOn = 0;
	a.load(*s);
	float o[ry30::Tg::kOutputs]{};
	auto to = [&, at = 0](double seconds) mutable {
		for (; at < int(seconds * 48000); ++at)
			a.frame(o);
		return 20 * std::log10(double(a.channel(0).env));
	};
	to(3.0);
	a.save(*s);
	b.load(*s);
	const double held = to(5.45), later = to(7.46);
	for (int i = 0; i < int(4.46 * 48000); ++i)
		b.frame(o);
	const double restored = 20 * std::log10(double(b.channel(0).env));
	check(held == 0 && std::abs(later + 9.0) < 0.1, "decay 0: " + juce::String(held, 2) + " dB after 5.45 s, " + juce::String(later, 2) + " dB after 7.46 s");
	check(std::abs(restored - later) < 0.001, "a state saved at 3 s fades the same: " + juce::String(restored, 2) + " dB");
	// a damaged state: a filter or an envelope that isn't a number stayed so, the voice silent or worse until a reset
	{
		const float bad = std::nanf("");
		for (auto &v : s->ch) {
			v = c;
			v.fMode[0] = 0x11;
			v.cutoffTarget = 0x1000;
			v.fRate = 20;
			v.cutCode = v.env = v.z[0] = v.z[3] = bad;
			v.pos = 0xfffffff0u;
			v.egPhase = 2;
		}
		s->ch[1].env = 1;
		s->ch[2].egPhase = -7;
		ry30::Tg d(&wave);
		d.load(*s);
		bool finite = true;
		float top = 0;
		for (int i = 0; i < 48000; ++i) {
			d.frame(o);
			if (i == 24000) { // every voice again, as the firmware would
				d.write(0x02, 0xff);
				d.write(0x03, 0xff);
			}
			for (const float v : o) {
				finite = finite && std::isfinite(v);
				if (i > 24000)
					top = std::max(top, std::fabs(v));
			}
		}
		check(finite && top > 0.01f, "a damaged state gives only numbers, and the next key-on sounds");
	}
}

void testStress()
{
	std::printf("Stress\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	std::mt19937 rng(7);
	std::vector<std::pair<int, juce::MidiMessage>> midi;
	for (int i = 0; i < 400; ++i)
		midi.push_back({int(rng() % uint32_t(kRate * 10)), juce::MidiMessage::noteOn(1, 30 + int(rng() % 60), juce::uint8(1 + rng() % 127))});
	std::sort(midi.begin(), midi.end(), [](auto &a, auto &b) { return a.first < b.first; });
	for (auto *param : p->getParameters())
		param->setValueNotifyingHost(float(rng() % 1000) / 1000.0f);
	const auto out = run(*p, 10.0, midi);
	bool finite = true;
	for (float v : out)
		finite = finite && std::isfinite(v);
	check(finite && peak(out) < 4.0f, "400 random notes over random settings: finite, peak " + juce::String(peak(out), 3));
	for (const bool asleep : {false, true}) { // a damaged session: loaded or refused, and only numbers come out (tests/damaged.h)
		const auto q = make();
		q->prepareToPlay(kRate, kBlock);
		auto &unit = q->machineForTests();
		std::vector<std::pair<int, juce::MidiMessage>> hits;
		for (int n = 36; n < 44; ++n)
			hits.push_back({0, juce::MidiMessage::noteOn(1, n, juce::uint8(120))});
		run(*q, 0.1, hits);
		for (int s = 0; asleep && s < 60 && !unit.asleep(); ++s)
			run(*q, 1.0);
		const auto good = unit.saveState();
		const bool as = unit.asleep() == asleep;
		const int bad = lemus::test::damagedStates(
		    good, 400, [&](const std::vector<uint8_t> &state) { unit.loadState(state); },
		    [&] {
			    const auto out = run(*q, 0.03);
			    return std::all_of(out.begin(), out.end(), [](float x) { return std::isfinite(x); });
		    },
		    asleep ? 64 : 2048);
		check(as && bad == 0, juce::String("400 damaged states, saved ") + (asleep ? "asleep" : "while it sounds") + ": every block comes back, its sound finite");
	}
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

// MIDI OUT (common_gotchas.md, "A long SysEx lost at MIDI OUT"). The unit's biggest message out is
// in its all-data bulk dump (UTILITY, 03 MIDI, JOB 12 TRANSMIT BULK, Type=All, ENTER; the device
// number is 01 as the unit comes): one SysEx, its size the memory in use, 17,894 bytes for a new
// unit's. It is F0 43 0n 7E, then blocks of a 14-bit byte count, the data (the first from its
// "LM  0017" name) and a checksum, then F7. The host gets it whole, with nothing else; the clock
// and active sensing the unit sends meanwhile go out on their own.
void testMidiOut()
{
	std::printf("MIDI OUT\n");
	{
		auto p = make();
		const auto feed = [&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { p->midiOutBytes(b, n, m); };
		checkLongSysExOut(feed, RY30Processor::kMaxSysex);
		// a clock anywhere in a message, by running status too, however the blocks cut it
		const std::vector<uint8_t> bytes = {0x90, 0xf8, 0x3c, 0x64, 0x3e, 0xf8, 0x50, 0x80, 0x3c, 0xfe, 0xf8, 0x00, 0xc0, 0xf8, 0x05};
		const MidiEvents notes = {{0x90, 0x3c, 0x64}, {0x90, 0x3e, 0x50}, {0x80, 0x3c, 0x00}, {0xc0, 0x05}};
		bool right = true;
		for (size_t piece = 1; piece <= bytes.size(); ++piece) {
			auto got = feedMidiOut(feed, bytes, piece);
			const auto realTime = std::stable_partition(got.begin(), got.end(), [](const auto &e) { return e[0] < 0xf8; });
			right = right && got.end() - realTime == 5 && MidiEvents(got.begin(), realTime) == notes;
		}
		check(right, "a clock between a message's bytes goes out on its own, and the message is right");
		right = true;
		for (size_t piece = 1; piece <= 8; ++piece)
			right = right && feedMidiOut(feed, {0xb0, 0x5e, 0x90, 0x3c, 0x64, 0xb0, 0x90, 0x3e, 0x50}, piece) == MidiEvents{{0x90, 0x3c, 0x64}, {0x90, 0x3e, 0x50}};
		check(right, "a message cut short by the next one's status is dropped, and the next is right");
	}
	{
		// demo song 1 for 60 s: the firmware sends its clock between a note's bytes
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.5);
		for (const int k : {ry30::kSong, ry30::kNum2, ry30::kNum0, ry30::kStart})
			tapKey(*p, k);
		juce::MidiBuffer sent;
		run(*p, 60.0, {}, -1, nullptr, nullptr, &sent);
		int notes = 0, wrong = 0;
		for (const auto e : sent)
			if (e.data[0] < 0xf0) {
				++notes;
				for (int k = 1; k < e.numBytes; ++k)
					wrong += e.data[k] > 0x7f;
			}
		check(notes > 100 && wrong == 0, "demo song 1: " + juce::String(notes) + " notes out, " + juce::String(wrong) + " data bytes over 7F");
	}
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.5);
	tapKey(*p, ry30::kUtility);
	for (int i = 0; i < 2; ++i)
		tapKey(*p, ry30::kPagePlus);
	tapKey(*p, ry30::kEnter);
	for (int i = 0; i < 11; ++i)
		tapKey(*p, ry30::kPagePlus);
	const bool job = lcdLine(*p, 0).contains("12:TRANSMIT BULK") && lcdLine(*p, 1).contains("Type=All");
	check(job, "UTILITY, 03 MIDI, JOB 12: " + lcdLine(*p, 0).trimEnd() + " " + lcdLine(*p, 1).trim());
	MidiEvents out;
	const auto pump = [&](double seconds) {
		juce::AudioBuffer<float> b(p->getTotalNumOutputChannels(), kBlock);
		for (int n = 0; n < int(seconds * kRate); n += kBlock) {
			b.clear();
			juce::MidiBuffer mb;
			p->processBlock(b, mb);
			for (const auto e : mb)
				out.emplace_back(e.data, e.data + e.numBytes);
		}
	};
	p->setKey(ry30::kEnter, true);
	pump(0.08);
	p->setKey(ry30::kEnter, false);
	double took = 0;
	bool sending = true;
	for (int k = 0; k < 120 && sending; ++k, took += 0.25) {
		pump(0.25);
		sending = !lcdLine(*p, 0).contains("Complete") && (out.empty() || lcdLine(*p, 0).contains("Transmitting") || lcdLine(*p, 1).contains("Transmitting"));
	}
	pump(0.5);
	size_t biggest = 0, total = 0;
	int sysex = 0, good = 0, blocks = 0, others = 0;
	for (const auto &e : out) {
		if (e[0] != 0xf0) {
			others += e[0] < 0xf8; // MIDI clock and active sensing go on meanwhile
			continue;
		}
		++sysex;
		biggest = std::max(biggest, e.size());
		total += e.size();
		// F0 43 0n 7E, then blocks of a count (2 bytes), that many data bytes and a checksum, then F7
		if (e.size() < 9 || e[1] != 0x43 || (e[2] & 0xf0) != 0x00 || e[3] != 0x7e || e.back() != 0xf7 ||
		    !std::all_of(e.begin() + 1, e.end() - 1, [](uint8_t b) { return b < 0x80; }))
			continue;
		size_t at = 4;
		bool sums = true;
		while (sums && at + 3 <= e.size() - 1) {
			const size_t count = size_t(e[at]) << 7 | e[at + 1];
			if (at + 3 + count > e.size() - 1)
				break;
			int sum = 0;
			for (size_t i = at + 2; i < at + 3 + count; ++i)
				sum += e[i];
			sums = (sum & 0x7f) == 0;
			at += 3 + count;
			++blocks;
		}
		good += sums && at == e.size() - 1;
	}
	std::printf("    in %.1f s: %d SysEx, %zu bytes, the biggest %zu; %d whole, %d blocks with their checksums right; %d others but real time\n", took, sysex,
	            total, biggest, good, blocks, others);
	check(sysex == 1 && good == 1 && biggest > 4096 && others == 0,
	      "the bulk dump reaches the host as one SysEx past 4 KB, each block's count and checksum right to its F7, and nothing else but real time");
}
} // namespace

// --make-state: the panel's keys by name.
int keyNamed(const juce::String &n)
{
	static const std::map<juce::String, int> keys = {
		{"0", ry30::kNum0}, {"1", ry30::kNum1}, {"2", ry30::kNum2}, {"3", ry30::kNum3}, {"4", ry30::kNum4}, {"5", ry30::kNum5},
		{"6", ry30::kNum6}, {"7", ry30::kNum7}, {"8", ry30::kNum8}, {"9", ry30::kNum9}, {"-", ry30::kMinus}, {"PAGE", ry30::kPage},
		{"PATTERN", ry30::kPattern}, {"SONG", ry30::kSong}, {"UTILITY", ry30::kUtility}, {"TEMPO", ry30::kTempo},
		{"PADBANK", ry30::kPadBank}, {"VOICEEDIT", ry30::kVoiceEdit}, {"MACROREC", ry30::kMacroRec}, {"PAGE-", ry30::kPageMinus},
		{"PAGE+", ry30::kPagePlus}, {"MACRO", ry30::kMacro}, {"EXIT", ry30::kExit}, {"ENTER", ry30::kEnter}, {"REC", ry30::kRec},
		{"STOP", ry30::kStop}, {"START", ry30::kStart}, {"DEC", ry30::kDec}, {"INC", ry30::kInc}, {"<", ry30::kLeft},
		{">", ry30::kRight}, {"SENSE", ry30::kSense}, {"CLEAR", ry30::kClear}};
	const auto it = keys.find(n);
	return it == keys.end() ? -1 : it->second;
}

int makeState(int argc, char **argv)
{
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.1);
	for (int i = 3; i < argc; ++i) {
		const juce::String a(argv[i]);
		if (a.startsWith("key:")) {
			for (const auto &n : juce::StringArray::fromTokens(a.fromFirstOccurrenceOf("key:", false, false), ",", "")) {
				const int k = keyNamed(n);
				if (k < 0) {
					std::printf("no key %s\n", n.toRawUTF8());
					return 2;
				}
				tapKey(*p, k, 0.08, 0.2);
			}
		} else if (a.startsWith("run:")) {
			run(*p, a.fromFirstOccurrenceOf("run:", false, false).getDoubleValue() / 1000.0);
		} else {
			std::printf("unknown action %s\n", argv[i]);
			return 2;
		}
	}
	std::printf("%s\n%s\n", lcdLine(*p, 0).toRawUTF8(), lcdLine(*p, 1).toRawUTF8());
	// as the shipped plugin saves it: the host's tree (host/LemusProcessor) around the machine's state
	juce::MemoryBlock machineState, state;
	p->getStateInformation(machineState);
	juce::ValueTree tree("LEMUS");
	tree.setProperty("version", 1, nullptr);
	tree.setProperty("machine", "ry30", nullptr);
	tree.setProperty("state", machineState, nullptr);
	{
		juce::MemoryOutputStream out(state, false);
		tree.writeToStream(out);
	}
	return juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]).replaceWithData(state.getData(), state.getSize()) ? 0 : 1;
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const char *env = std::getenv("RY30_ROMS");
	const juce::File dir(juce::String(env != nullptr ? env : RY30_ROMS));
	if (!dir.getChildFile("ry30/yamaha_ry30_prog.bin").loadFileAsData(g_roms.program) ||
	    !dir.getChildFile("ry30/yamaha_ry30_wave_XJ293A00.bin").loadFileAsData(g_roms.wave1) ||
	    !dir.getChildFile("ry30/yamaha_ry30_wave_XJ294B00.bin").loadFileAsData(g_roms.wave2) || !dir.getChildFile("ry30/hd44780_a00.bin").loadFileAsData(g_roms.font)) {
		std::printf("No ROMs in %s\n", dir.getFullPathName().toRawUTF8());
		return 2;
	}
	if (argc > 2 && std::strcmp(argv[1], "--make-state") == 0)
		return makeState(argc, argv);
	const bool panelOnly = argc > 1 && std::strcmp(argv[1], "--panel") == 0 && std::getenv("RY30_PANEL_ONLY") != nullptr;
	if (argc > 1 && std::strcmp(argv[1], "--patterns") == 0) {
		testPatterns();
		std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
		return g_failures == 0 ? 0 : 1;
	}
	if (argc > 1 && std::strcmp(argv[1], "--sync") == 0) {
		testSync();
		std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
		return g_failures == 0 ? 0 : 1;
	}
	if (!panelOnly) {
		testLcdWrap();
		testBoot();
		testMidi();
		testPads();
		testOuts();
		testSleep();
		testPower();
		testReadouts();
		testState();
		testSysExAtPlay();
		testMidiOut();
		testSync();
		testStandalone();
		testPatterns();
		testRepaints();
		testHover();
		testStress();
		testHeldVoice();
	}
	if (argc > 1 && std::strcmp(argv[1], "--panel") == 0) {
		std::printf("Panel\n");
		auto p = make(std::getenv("RY30_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork());
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		check(ed != nullptr && ed->getWidth() > 0, "the editor opens");
		if (argc > 3 && std::strcmp(argv[2], "--snapshot") == 0 && ed != nullptr) {
			auto &v = static_cast<RY30Editor *>(ed.get())->viewForTests();
			v.timerCallbackForTests();
			const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]));
			out.createDirectory();
			auto shot = [&](const juce::String &name, float scale = 1.0f) {
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile(name));
				os.setPosition(0);
				os.truncate();
				png.writeImageToStream(v.createComponentSnapshot(v.getLocalBounds(), true, scale), os);
			};
			shot("panel.png");
			shot("panel-2x.png", 2.0f);
			for (int i = 4; i + 1 < argc; ++i)
				if (juce::String(argv[i]) == "--scale") {
					const float sc = juce::String(argv[i + 1]).getFloatValue();
					if (sc > 0)
						shot("panel-" + juce::String(sc, 2) + "x.png", sc);
				}
			constexpr float k = ry30::HardwareView::kPxPerMm;
			v.hoverForTests({112.0f * k, 177.0f * k});
			shot("tip-pad.png");
			v.hoverForTests({100.0f * k, 130.0f * k});
			shot("tip-volume.png");
			v.hoverForTests({51.0f * k, 128.0f * k});
			shot("tip-wheel.png");
			v.hoverForTests({65.0f, float(v.panelHeight()) + 20.0f});
			shot("tip-sync.png");
			v.hoverForTests({});
			v.showHelpForTests(true);
			shot("keys.png");
			v.showHelpForTests(false);
			v.showRear(true);
			shot("rear.png"); // the INDIV OUTs off in the host: their tags dashed
			{
				// INDIV OUT 1 on, 2 off; then both on (common_gotchas "A cable you can't see")
				auto layout = p->getBusesLayout();
				layout.outputBuses.getReference(1) = juce::AudioChannelSet::mono();
				p->releaseResources();
				check(p->setBusesLayout(layout), "INDIV OUT 1 on");
				p->prepareToPlay(kRate, kBlock);
				shot("rear-indiv1.png");
				layout.outputBuses.getReference(2) = juce::AudioChannelSet::mono();
				p->releaseResources();
				check(p->setBusesLayout(layout), "both INDIV OUTs on");
				p->prepareToPlay(kRate, kBlock);
				shot("rear-indiv.png");
				shot("rear-2x.png", 2.0f);
			}
			v.showRear(false);
			p->setPowered(false);
			run(*p, 0.2);
			v.timerCallbackForTests();
			shot("panel-off.png");
			{ // SYNC on PATTERN, a note held on a preset pattern
				auto n = make(std::getenv("RY30_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork());
				n->prepareToPlay(kRate, kBlock);
				run(*n, 0.3);
				for (const int key : {ry30::kPattern, ry30::kNum1, ry30::kNum0, ry30::kNum0})
					tapKey(*n, key, 0.08, 0.2);
				setSwitch(*n, RY30Processor::kPatternsId, true);
				run(*n, 0.5);
				run(*n, 0.3, {{0, note(24 + 7)}});
				std::unique_ptr<juce::AudioProcessorEditor> ne(n->createEditor());
				auto &nv = static_cast<RY30Editor *>(ne.get())->viewForTests();
				nv.timerCallbackForTests();
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile("pattern.png"));
				os.setPosition(0);
				os.truncate();
				png.writeImageToStream(nv.createComponentSnapshot(nv.getLocalBounds(), true, 1.0f), os);
			}
			{ // as the standalone app shows it, after a state from a DAW with SYNC on
				juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
				auto a = make(std::getenv("RY30_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork());
				a->prepareToPlay(kRate, kBlock);
				a->params().getParameter(RY30Processor::kSyncId)->setValueNotifyingHost(1.0f);
				juce::MemoryBlock b; // a state from a DAW with SYNC on, loaded in the app
				a->getStateInformation(b);
				a->setStateInformation(b.getData(), int(b.getSize()));
				run(*a, 0.3);
				std::unique_ptr<juce::AudioProcessorEditor> ae(a->createEditor());
				auto &av = static_cast<RY30Editor *>(ae.get())->viewForTests();
				av.timerCallbackForTests();
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile("standalone.png"));
				os.setPosition(0);
				os.truncate();
				png.writeImageToStream(av.createComponentSnapshot(av.getLocalBounds(), true, 1.0f), os);
				juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
			}
			std::printf("  snapshots in %s\n", out.getFullPathName().toRawUTF8());
		}
	}
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
