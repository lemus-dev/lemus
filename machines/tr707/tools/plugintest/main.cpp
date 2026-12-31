// tr707plugintest: the processor headless. MIDI plays the voices through the firmware (and straight
// to them in voice mode; TRACK PLAY only, and its note map), the panel's keys reach the firmware, the individual outs (mono or off, a
// cable taking its voice out of the mix, every bus on as an AU host has them), sleep (exact zeros), POWER and test mode, the cartridge,
// state round trip (the whole unit), the trimmers and the resonator, every readout typing back,
// SYNC (the unit put in MIDI sync with its own keys, started on the host's bar line, stopped and
// restarted), a long SysEx, random settings and long runs.
//   tr707plugintest [--panel [--snapshot DIR [--scale S]... [--app]]]   (--app: as the standalone app)
//   tr707plugintest --patterns                                          (the SYNC: PATTERN checks alone)
// The ROMs come from the private folder (TR707_ROMS, set by machine.cmake) or $TR707_ROMS.
// The panel draws the private artwork; TR707_NO_ARTWORK=1 leaves its places blank (shots for the site).
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "tr707/tools/romdir.h"
#include "tests/damaged.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
	juce::MemoryBlock program, voices1, voices2, crash, ride;
} g_roms;
constexpr double kRate = 48000;
constexpr int kBlock = 480;

std::unique_ptr<TR707Processor> make(bool withProgram = true, lemus::Artwork artwork = {})
{
	TR707Processor::Images im;
	im.program = withProgram ? &g_roms.program : nullptr;
	im.voices1 = &g_roms.voices1;
	im.voices2 = &g_roms.voices2;
	im.crash = &g_roms.crash;
	im.ride = &g_roms.ride;
	return std::make_unique<TR707Processor>(im, std::move(artwork));
}

// The artwork places' files from the private folder (../private/tr707/artwork/<place>.svg or .png).
lemus::Artwork privateArtwork()
{
	const lemus::ArtworkSpec spec{"tr707.svg", nullptr, tr707::artworkPlaces(), TR707Processor::kSharpPxPerMm};
	const auto dir = juce::File(juce::String(TR707_ROMS)).getChildFile("../tr707/artwork");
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
	bool playing = false, looping = false;
	double ppq = 0, bpm = 120, loopStart = 0, loopEnd = 0;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo i;
		i.setIsPlaying(playing);
		i.setPpqPosition(ppq);
		i.setBpm(bpm);
		i.setPpqPositionOfLastBarStart(std::floor(ppq / 4.0) * 4.0);
		i.setTimeSignature(TimeSignature{4, 4});
		i.setIsLooping(looping);
		if (looping)
			i.setLoopPoints(LoopPoints{loopStart, loopEnd});
		return i;
	}
};

// Renders `seconds`: the main output (left, or the louder side), the MIDI events in `midi` at their
// sample positions; `bus`: also an individual out's samples; `head`: its transport moves on.
std::vector<float> run(TR707Processor &p, double seconds, std::vector<std::pair<int, juce::MidiMessage>> midi = {}, int busChannel = -1,
                       std::vector<float> *busOut = nullptr, Head *head = nullptr, juce::MidiBuffer *midiOut = nullptr)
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
		if (busOut != nullptr && busChannel >= 0) {
			const int ch = p.getChannelIndexInProcessBlockBuffer(false, 1 + busChannel, 0);
			for (int i = 0; i < len; ++i)
				busOut->push_back(b.getSample(ch, i));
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

juce::String lcd(TR707Processor &p) { return tr707::lcdText(p.display().lcd); }

void tapKey(TR707Processor &p, int key, double hold = 0.1, double after = 0.4)
{
	p.setKey(key, true);
	run(p, hold);
	p.setKey(key, false);
	run(p, after);
}

juce::MidiMessage note(int n, int v = 127) { return juce::MidiMessage::noteOn(10, n, juce::uint8(v)); }

void testBoot()
{
	std::printf("boot and MIDI\n");
	auto p = make();
	check(p->romLoaded() && !p->voiceMode(), "the ROMs load, the program with them");
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	check(lcd(*p).contains("TRACK-PLAY"), "a new instance comes up warm, in TRACK PLAY: " + lcd(*p));
	// the firmware's note map on channel 10: 36 BD, 38 SD, 42 CH, 46 OH, 49 crash, 51 ride, 37 RIM, 39 HCP
	const int notes[] = {36, 38, 42, 46, 49, 51, 37, 39};
	std::vector<std::pair<int, juce::MidiMessage>> ev;
	for (int i = 0; i < 8; ++i)
		ev.push_back({int(i * 0.5 * kRate), note(notes[i])});
	const auto out = run(*p, 4.0, ev);
	bool all = true;
	for (int i = 0; i < 8; ++i) {
		const float pk = peak(out, size_t(i * 0.5 * kRate), size_t((i + 1) * 0.5 * kRate));
		if (pk <= 0.002f)
			std::printf("    note %d: peak %.5f\n", notes[i], double(pk));
		all = all && pk > 0.002f;
	}
	check(all, "MIDI notes 36, 38, 42, 46, 49, 51, 37 and 39 each play a voice");
	check(peak(out) < 1.0f, "nothing clips at full velocity (peak " + juce::String(juce::Decibels::gainToDecibels(peak(out)), 1) + " dBFS)");
}

void testVoiceMode()
{
	std::printf("voice mode (no program ROM)\n");
	auto p = make(false);
	check(p->romLoaded() && p->voiceMode(), "the voices load without the program: voice mode");
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	const auto out = run(*p, 1.5, {{100, note(36)}, {int(0.5 * kRate), note(38)}, {int(1.0 * kRate), note(49)}});
	check(peak(out, 0, size_t(0.5 * kRate)) > 0.002f && peak(out, size_t(0.5 * kRate), size_t(1.0 * kRate)) > 0.002f && peak(out, size_t(1.0 * kRate)) > 0.002f,
	      "MIDI plays BD, SD and the crash straight to the voicing board");
	const auto soft = run(*p, 0.5, {{100, note(38, 30)}});
	const auto hard = run(*p, 0.5, {{100, note(38, 127)}});
	check(peak(soft) < peak(hard) * 0.95f, "velocity sets the accent (soft " + juce::String(juce::Decibels::gainToDecibels(peak(soft) / peak(hard)), 1) + " dB)");
	check(peak(run(*p, 0.5, {{100, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}})) > 0.002f, "on any channel, as a new instance");
	check(lcd(*p) == "[   ]", "the LCD stays blank");
	// without the program nothing runs to the tempo clock's next tick, and it falls behind: after a second a load took
	// that for damage and switched the unit off and on
	const auto unit = [](double rate) {
		const std::shared_ptr<TR707Processor> a(make(false));
		a->prepareToPlay(rate, kBlock);
		return std::shared_ptr<tr707::Machine>(a, &a->machineForTests());
	};
	const auto hit = [](tr707::Machine &m) {
		for (const int n : {36, 38, 46, 49, 51, 45, 56})
			for (const int b : {0x99, n, 120})
				m.midiIn(uint8_t(b));
	};
	const auto next = [](tr707::Machine &m, int n) {
		std::vector<float> l(size_t(n), 0.0f);
		float *out[tr707::kOutputs]{l.data()};
		m.render(out, n);
		return l;
	};
	const auto lost = lemus::test::goodStatesLost(5.0, false, unit, hit, next, [](tr707::Machine &m) { return m.saveState(); });
	check(lost.isEmpty(), "saved asleep at 44.1 to 192 kHz, it plays on from there" + (lost.isEmpty() ? juce::String() : " (not at " + lost + ")"));
	const auto a = unit(kRate), b = unit(kRate);
	next(*a, int(2 * kRate));
	hit(*a);
	next(*a, int(0.05 * kRate));
	b->loadState(a->saveState());
	const float was = peak(next(*a, int(0.2 * kRate))), now = peak(next(*b, int(0.2 * kRate)));
	check(std::abs(now / was - 1) < 0.05f, "and saved while it sounds, its voices go on (" + juce::String(now / was, 2) + " of the level)");
}

void testPanel()
{
	std::printf("the panel\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	tapKey(*p, tr707::kPattern);
	check(lcd(*p).contains("PATTERN-PLAY") && lcd(*p).contains("TEMPO"), "PATTERN: PATTERN PLAY, the tempo shown: " + lcd(*p));
	{
		// TEMPO comes up at 120 BPM, its readout; the LCD shows the firmware's reading of it, 0-1 % above
		auto *tempo = p->params().getParameter(TR707Processor::kTempoId);
		const auto shown = lcd(*p).fromFirstOccurrenceOf("[", false, false).upToFirstOccurrenceOf("]", false, false).trim().getIntValue();
		check(tempo->getCurrentValueAsText() == "120.0 BPM" && shown >= 120 && shown <= 122,
		      "TEMPO at its default reads " + tempo->getCurrentValueAsText() + ", the LCD " + juce::String(shown));
	}
	tapKey(*p, tr707::kStart);
	run(*p, 0.5);
	check(p->display().running, "START runs the sequencer");
	tapKey(*p, tr707::kStopCont);
	check(!p->display().running, "STOP/CONT stops it");
	// SCALE (in STEP WRITE: SHIFT + PATTERN) moves its LED up a line each press (owner's manual p.18)
	p->setKey(tr707::kShift, true);
	run(*p, 0.06);
	tapKey(*p, tr707::kPattern);
	p->setKey(tr707::kShift, false);
	run(*p, 0.3);
	check(lcd(*p).contains("STEP-WRITE"), "SHIFT + PATTERN: STEP WRITE: " + lcd(*p));
	const auto d0 = p->display();
	tapKey(*p, tr707::kScale);
	const auto d1 = p->display();
	check(d0.leds[tr707::kLedScale1] && !d0.leds[tr707::kLedScale2] && d1.leds[tr707::kLedScale2] && !d1.leds[tr707::kLedScale1],
	      "SCALE: from the bottom line (4/4) one up");
	tapKey(*p, tr707::kScale);
	tapKey(*p, tr707::kScale);
	tapKey(*p, tr707::kScale);
	check(p->display().leds[tr707::kLedScale1], "and from the top back to the bottom");
	tapKey(*p, tr707::kPattern);
	// the cartridge
	p->setCartridge(true);
	run(*p, 0.2);
	check(p->display().cartIn, "the M-64C goes in");
	p->setCartridge(false);
	run(*p, 0.2);
	check(!p->display().cartIn, "and comes out");
	// the footswitch at START/STOP: runs and stops the pattern as the keys do
	p->setFootswitch(true);
	run(*p, 0.1);
	p->setFootswitch(false);
	run(*p, 0.4);
	const bool ran = p->display().running;
	p->setFootswitch(true);
	run(*p, 0.1);
	p->setFootswitch(false);
	run(*p, 0.4);
	check(ran && !p->display().running, "the START/STOP footswitch starts and stops it");
}

void testOuts()
{
	std::printf("individual outs\n");
	auto p = make();
	auto l = p->getBusesLayout();
	l.outputBuses.getReference(1) = juce::AudioChannelSet::stereo();
	check(!p->setBusesLayout(l), "a stereo BD out is refused: the shell asks again in mono (LemusProcessor::configure)");
	l = p->getBusesLayout();
	l.outputBuses.getReference(1) = juce::AudioChannelSet::mono();
	check(p->setBusesLayout(l), "a mono BD out is taken");
	// every bus on, as an AU host has them (JUCE's AU wrapper switches them all on): the mix whole
	for (int b = 1; b < l.outputBuses.size(); ++b)
		l.outputBuses.getReference(b) = juce::AudioChannelSet::mono();
	check(p->setBusesLayout(l) && p->outputOn(tr707::kChBass) && p->outputOn(tr707::kChRide), "every individual out on, as an AU host has them");
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	std::vector<float> bd;
	auto mix = run(*p, 0.5, {{100, note(36)}}, tr707::kChBass, &bd);
	const float whole = peak(mix);
	check(whole > 0.01f && peak(bd) == 0.0f, "with no cable in, the kick is in the mix and its output silent (every bus on)");
	// a cable in BD's jack: out of the mix, on its output
	p->setCable(tr707::kChBass, true);
	bd.clear();
	mix = run(*p, 1.0, {{100, note(36)}, {int(0.5 * kRate), note(38)}}, tr707::kChBass, &bd);
	check(peak(bd, 0, size_t(0.5 * kRate)) > 0.01f, "a cable in BD: the kick comes out of BD");
	check(peak(mix, 0, size_t(0.45 * kRate)) < peak(bd, 0, size_t(0.5 * kRate)) * 0.05f, "and out of the mix");
	check(peak(mix, size_t(0.5 * kRate)) > 0.002f && peak(bd, size_t(0.55 * kRate)) < 0.001f, "the snare stays in the mix");
	// the cable saved with the session
	juce::MemoryBlock state;
	p->getStateInformation(state);
	auto q = make();
	check(!q->cable(tr707::kChBass), "a new instance has no cables in");
	q->setStateInformation(state.getData(), int(state.getSize()));
	check(q->cable(tr707::kChBass) && !q->cable(tr707::kChSnare), "a session keeps its cables");
	// a cable into an output the host has off: nowhere
	q->prepareToPlay(kRate, kBlock);
	run(*q, 0.2);
	check(!q->outputOn(tr707::kChBass) && peak(run(*q, 0.5, {{100, note(36)}})) < whole * 0.05f, "a cable into an output the host has off goes nowhere");
	q->setCable(tr707::kChBass, false);
	check(peak(run(*q, 0.5, {{100, note(36)}})) > whole * 0.5f, "pulled out, the kick is back in the mix");
	check(std::isinf(p->getTailLengthSeconds()), "the tail is endless (its sequencer plays with no notes coming in)");
}

void testSleep()
{
	std::printf("sleep\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 3.0);
	check(p->asleep(), "asleep after a quiet start");
	check(peak(run(*p, 0.5)) == 0.0f, "asleep, the output is exact zeros");
	const auto a = run(*p, 1.0, {{100, note(38)}});
	check(peak(a) > 0.002f, "a note wakes it");
	run(*p, 4.0);
	check(p->asleep(), "asleep again after the snare");
}

void testPower()
{
	std::printf("POWER\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	p->setPowered(false);
	const auto off = run(*p, 0.5, {{0, note(38)}});
	check(peak(off) == 0.0f && !p->display().lcdOn, "off: silent, the LCD dark");
	p->setPowered(true);
	run(*p, 1.5);
	check(lcd(*p).contains("PLAY"), "on: the firmware starts again: " + lcd(*p));
	// test mode: CLEAR and INSTRUMENT held through a power-on (service notes p.7); ENTER to TEST 3, where
	// ACCENT's reading shows in the TEMPO window, 1 at MIN and 16 at MAX with the trims as left
	p->setKey(tr707::kPatternClear, true);
	p->setKey(tr707::kInstSelect, true);
	p->setPowered(false);
	run(*p, 0.2);
	p->setPowered(true);
	run(*p, 1.0);
	p->setKey(tr707::kPatternClear, false);
	p->setKey(tr707::kInstSelect, false);
	run(*p, 0.5);
	tapKey(*p, tr707::kEnter);
	tapKey(*p, tr707::kEnter);
	auto *accent = p->params().getParameter(TR707Processor::kAccentId);
	accent->setValueNotifyingHost(0.0f);
	run(*p, 0.5);
	const auto lo = lcd(*p);
	accent->setValueNotifyingHost(1.0f);
	run(*p, 0.5);
	const auto hi = lcd(*p);
	// TM-2 and TM-3 as the procedure leaves them put MIN and MAX on the 1/2 and 15/16 edges
	check((lo.startsWith("[  1]") || lo.startsWith("[  2]")) && (hi.startsWith("[ 15]") || hi.startsWith("[ 16]")),
	      "test mode, TEST 3: ACCENT reads on the 1/2 edge at MIN and the 15/16 edge at MAX: " + lo.substring(0, 5) + " / " + hi.substring(0, 5));
}

void testTrims()
{
	std::printf("trimmers and resonator\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	// the TEMPO window as the procedure reads it: the knob set, then PATTERN (tools/service/check.py)
	auto *tempo = p->params().getParameter(TR707Processor::kTempoId);
	auto reading = [&](float knob) {
		tempo->setValueNotifyingHost(knob);
		run(*p, 2.5);
		tapKey(*p, tr707::kPattern, 0.1, 0.5);
		const auto s = lcd(*p);
		tapKey(*p, tr707::kTrack);
		return s;
	};
	const auto fast = reading(1.0f), slow = reading(0.0f);
	const int f = fast.substring(1, 4).trim().getIntValue(), sl = slow.substring(1, 4).trim().getIntValue();
	check(f == 250 && sl == 38, "TM-1 as the procedure leaves it: TEMPO reads 250 at FAST, 38 at SLOW: " + fast + " / " + slow);
	auto *tm1 = p->params().getParameter(TR707Processor::kTm1Id);
	tm1->setValueNotifyingHost(0.6f);
	const auto moved = reading(1.0f);
	check(moved != fast, "TM-1 moves the tempo clock: " + moved);
	tm1->setValueNotifyingHost(tm1->getDefaultValue());
	// MIDI notes play in TRACK PLAY only (owner's manual p.43)
	check(lcd(*p).contains("TRACK-PLAY"), "back in TRACK PLAY: " + lcd(*p));
	auto *res = p->params().getParameter(TR707Processor::kResonatorId);
	const auto before = run(*p, 0.5, {{100, note(38)}});
	res->setValueNotifyingHost(1.0f);
	const auto out = run(*p, 0.5, {{100, note(38)}});
	check(peak(before) > 0.002f && peak(out) > 0.002f && res->getCurrentValueAsText() == "1608.00 kHz",
	      "X2 at +0.5 %: " + res->getCurrentValueAsText() + ", the machine prepared again and still sounding");
	res->setValueNotifyingHost(res->getDefaultValue());
	check(res->getCurrentValueAsText() == "1600.00 kHz", "X2 printed: " + res->getCurrentValueAsText());
	// swept while a bass drum rings: a smooth sound, so a click stands out against the same drum
	// with the knob still
	const auto steepest = [&](bool sweep) { // the largest jump between two samples, after the attack
		std::vector<float> out;
		for (int i = 0; i < int(0.2 * kRate) / kBlock; ++i) {
			if (sweep)
				res->setValueNotifyingHost(float(i % 7) / 6.0f);
			std::vector<std::pair<int, juce::MidiMessage>> midi;
			if (i == 0)
				midi.push_back({100, note(36)});
			const auto part = run(*p, double(kBlock) / kRate, midi);
			out.insert(out.end(), part.begin(), part.end());
		}
		run(*p, 0.5);
		float most = 0;
		for (size_t i = size_t(0.03 * kRate); i < out.size(); ++i)
			most = std::max(most, std::fabs(out[i] - out[i - 1]));
		return most;
	};
	const float still = steepest(false), swept = steepest(true);
	check(still > 0 && swept < 1.5f * still, "X2 swept under a bass drum: no click (largest jump " + juce::String(swept, 5) + ", with the knob still " + juce::String(still, 5) + ")");
	res->setValueNotifyingHost(res->getDefaultValue());
	tapKey(*p, tr707::kPattern);
	check(peak(run(*p, 0.5, {{100, note(38)}})) == 0.0f, "in PATTERN PLAY the firmware takes no MIDI notes, as the unit (manual p.43)");
}

// The firmware's note map as it leaves the factory state, voice by voice (each individual out plugged):
// what the help lists
void testNoteMap()
{
	std::printf("note map\n");
	auto p = make();
	auto l = p->getBusesLayout();
	for (int b = 1; b < l.outputBuses.size(); ++b)
		l.outputBuses.getReference(b) = juce::AudioChannelSet::mono();
	p->setBusesLayout(l);
	for (int c = 0; c < tr707::kChannelCount; ++c)
		p->setCable(c, true);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	static const char *names[tr707::kChannelCount] = {"BD", "SD", "LT", "MT", "HT", "RIM/COW", "HCP/TAMB", "HH", "CRASH", "RIDE"};
	juce::String found;
	for (int ch : {10, 1})
		for (int n = 30; n <= 72; ++n) {
			if (ch == 1 && n != 38)
				continue; // a new instance: OMNI ON, any channel
			juce::AudioBuffer<float> buf(p->getTotalNumOutputChannels(), kBlock);
			float best = 0;
			int at = -1;
			for (int blk = 0; blk < 40; ++blk) {
				buf.clear();
				juce::MidiBuffer mb;
				if (blk == 0)
					mb.addEvent(juce::MidiMessage::noteOn(ch, n, juce::uint8(127)), 10);
				p->processBlock(buf, mb);
				for (int c = 0; c < tr707::kChannelCount; ++c) {
					const float pk = buf.getMagnitude(p->getChannelIndexInProcessBlockBuffer(false, 1 + c, 0), 0, kBlock);
					if (pk > best)
						best = pk, at = c;
				}
			}
			// then wait for every output to go quiet, so a long tail (the ride at full velocity)
			// isn't taken for the next note's sound
			run(*p, 0.6);
			for (int blk = 0; blk < int(5.0 * kRate / kBlock); ++blk) {
				buf.clear();
				juce::MidiBuffer none;
				p->processBlock(buf, none);
				float loud = 0;
				for (int c = 0; c < tr707::kChannelCount; ++c)
					loud = std::max(loud, buf.getMagnitude(p->getChannelIndexInProcessBlockBuffer(false, 1 + c, 0), 0, kBlock));
				if (loud < 0.0002f)
					break;
			}
			if (best > 0.002f)
				found += juce::String(ch) + ":" + juce::String(n) + " " + names[at] + "  ";
		}
	const juce::String expected = "10:35 BD  10:36 BD  10:37 RIM/COW  10:38 SD  10:39 HCP/TAMB  10:40 SD  10:41 LT  10:42 HH  10:43 LT  10:44 HH  "
	                              "10:45 MT  10:46 HH  10:47 MT  10:48 HT  10:49 CRASH  10:50 HT  10:51 RIDE  10:54 HCP/TAMB  10:56 RIM/COW  1:38 SD  ";
	if (found != expected)
		std::printf("    %s\n", found.toRawUTF8());
	check(found == expected, "in TRACK PLAY, on any channel: 35, 36 BD; 38, 40 SD; 41, 43 LT; 45, 47 MT; 48, 50 HT; 37, 56 RIM/COW; 39, 54 HCP/TAMB; "
	                         "42, 44, 46 HH; 49 crash; 51 ride (the help's list)");
	// OMNI off with the unit's own keys (SHIFT + MIDI CH + ENTER): its channel, 10, alone
	auto omni = [&] {
		// SHIFT first, as a player presses it: both in one instant land in either order in the
		// firmware's key scan
		p->setKey(tr707::kShift, true);
		run(*p, 0.1);
		p->setKey(tr707::kShuffle, true);
		run(*p, 0.3);
		const auto shown = lcd(*p);
		tapKey(*p, tr707::kEnter, 0.1, 0.3);
		p->setKey(tr707::kShuffle, false);
		p->setKey(tr707::kShift, false);
		run(*p, 0.6);
		return shown;
	};
	const auto shown = omni();
	std::vector<float> ch1, ch10;
	run(*p, 0.5, {{100, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}}, tr707::kChBass, &ch1);
	run(*p, 0.5, {{100, note(36)}}, tr707::kChBass, &ch10);
	check(peak(ch1) < 0.001f && peak(ch10) > 0.01f, "OMNI off (SHIFT + MIDI CH + ENTER): channel 10 alone, the firmware's own start; SHIFT + MIDI CH showed " + shown);
	omni();
	ch1.clear();
	run(*p, 0.5, {{100, juce::MidiMessage::noteOn(1, 36, juce::uint8(127))}}, tr707::kChBass, &ch1);
	check(peak(ch1) > 0.01f, "and on again: channel 1 plays");
}

void testReadouts()
{
	std::printf("readouts\n");
	auto p = make();
	bool all = true;
	for (auto *param : p->getParameters()) {
		auto *r = dynamic_cast<juce::RangedAudioParameter *>(param);
		if (r == nullptr || dynamic_cast<juce::AudioParameterBool *>(param) != nullptr)
			continue;
		for (const float v : {0.0f, 0.137f, 0.5f, 0.731f, 1.0f}) {
			const auto text = r->getText(v, 64);
			const float back = r->getValueForText(text);
			if (std::abs(back - v) > 0.006f) {
				std::printf("    %s: %.3f -> \"%s\" -> %.3f\n", r->getName(64).toRawUTF8(), double(v), text.toRawUTF8(), double(back));
				all = false;
			}
		}
	}
	check(all, "every readout types back to where it was");
}

void testState()
{
	std::printf("state\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	tapKey(*p, tr707::kPattern);
	p->setCartridge(true);
	run(*p, 0.2);
	const auto before = lcd(*p);
	p->params().getParameter(TR707Processor::kVolumeId)->setValueNotifyingHost(0.37f);
	juce::MemoryBlock state;
	p->getStateInformation(state);
	auto q = make();
	q->setStateInformation(state.getData(), int(state.getSize()));
	q->prepareToPlay(kRate, kBlock);
	run(*q, 0.1);
	check(lcd(*q) == before, "a session brings the unit back as it was: " + lcd(*q));
	check(q->display().cartIn, "the cartridge still in");
	check(std::abs(q->params().getParameter(TR707Processor::kVolumeId)->getValue() - 0.37f) < 1e-6f, "and the controls");
}

void testSync()
{
	std::printf("SYNC\n");
	Head head;
	auto p = make();
	p->setPlayHead(&head);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3, {}, -1, nullptr, &head);
	check(p->display().syncSource == 0x10, "SYNC off: the unit on its own tempo");
	p->params().getParameter(TR707Processor::kSyncId)->setValueNotifyingHost(1.0f);
	run(*p, 2.0, {}, -1, nullptr, &head);
	check(p->display().syncSource == 0x00 && !p->display().syncing, "SYNC on: the unit set to MIDI sync (S-M) with its keys");
	check(p->getLatencySamples() > int(0.005 * kRate), "the step lag reported as latency: " + juce::String(p->getLatencySamples()) + " samples");
	head.ppq = 3.0; // a beat before the next bar line
	head.playing = true;
	run(*p, 0.25, {}, -1, nullptr, &head);
	const bool early = p->display().running;
	run(*p, 1.0, {}, -1, nullptr, &head);
	check(!early && p->display().running, "the host's Play runs it from its next bar line");
	head.playing = false;
	run(*p, 0.5, {}, -1, nullptr, &head);
	check(!p->display().running, "its Stop stops it");
	head.ppq = 8.0;
	head.playing = true;
	run(*p, 0.6, {}, -1, nullptr, &head);
	check(p->display().running, "and a second Play runs it again");
	head.playing = false;
	run(*p, 0.3, {}, -1, nullptr, &head);
	p->setPowered(false); // (it comes up on its own tempo)
	run(*p, 0.3, {}, -1, nullptr, &head);
	p->setPowered(true);
	run(*p, 3.5, {}, -1, nullptr, &head);
	const bool again = p->display().syncSource == 0;
	head.ppq = 8.0;
	head.playing = true;
	run(*p, 0.6, {}, -1, nullptr, &head);
	check(again && p->display().running, "after POWER off and on it is in S-M again, and Play runs it");
	head.playing = false;
	run(*p, 0.3, {}, -1, nullptr, &head);
	p->params().getParameter(TR707Processor::kSyncId)->setValueNotifyingHost(0.0f);
	run(*p, 2.0, {}, -1, nullptr, &head);
	check(p->display().syncSource == 0x10, "SYNC off again: back on its own tempo");
}

// Logic and GarageBand send ~420 bytes of tuning SysEx at each Play: through MIDI IN at MIDI speed it
// would hold the first notes back ~130 ms (RULES.md). A note alone and the same note after such a dump,
// each from a fresh instance: the same onset. (The shared check in tests/plugin.cpp plays channel 1,
// which the 707 doesn't listen to as it leaves the factory: channel 10, OMNI off.)
// SYNC, start after start: when the firmware triggers each step against the host's 16ths. A step
// sounds the latency reported after its place in the song, so the trigger (before the resampler)
// should come kSyncLatencySeconds after it. Starts from anywhere in the bar before, at any fraction
// of a sample, at four tempos; triggers from the board's own log (its E cycle, placed in the block).
void testSyncGrid()
{
	std::printf("SYNC on the grid\n");
	constexpr int kB = 64;
	Head head;
	auto p = make();
	p->setPlayHead(&head);
	p->prepareToPlay(kRate, kB);
	p->params().getParameter(TR707Processor::kSyncId)->setValueNotifyingHost(1.0f);
	auto &board = p->machineForTests().board();
	juce::AudioBuffer<float> buf(p->getTotalNumOutputChannels(), kB);
	int64_t sample = 0;
	std::vector<double> trig; // sample times of this run's triggers
	uint16_t last = 0x3ff;
	auto runFor = [&](double seconds) {
		for (int n = int(seconds * kRate / kB); n > 0; --n) {
			buf.clear();
			juce::MidiBuffer mb;
			const uint64_t c0 = board.cycle();
			p->processBlock(buf, mb);
			const uint64_t c1 = board.cycle();
			for (const auto &w : board.takeIoLog())
				if ((w.addr & 0xf000) == 0x6000) {
					const uint16_t tr = w.addr & 0x3ff;
					if (tr != 0x3ff && tr != last && c1 > c0)
						trig.push_back(double(sample) + double(w.cycle - c0) / double(c1 - c0) * kB);
					last = tr;
				}
			sample += kB;
			if (head.playing)
				head.ppq += head.bpm / 60.0 * kB / kRate;
		}
	};
	runFor(2.3); // the unit set to S-M
	board.logIo = true;
	// each trigger against the 16ths counted from the bar line at sample `bar` (flams' second hits,
	// 27.8 ms on, left out): the range in ms, the first one's, and how many
	struct Range {
		double lo = 1e9, hi = -1e9, first = 0;
		int steps = 0;
	};
	auto against = [&](double bar, double bpm) {
		Range r;
		const double sixteenth = 15.0 / bpm * kRate;
		double before = -1e9;
		for (double t : trig) {
			const bool flam = t - before > 0.026 * kRate && t - before < 0.030 * kRate;
			before = t;
			if (flam)
				continue;
			const double at = t - bar - TR707Processor::kSyncLatencySeconds * kRate;
			const double err = (at - std::round(at / sixteenth) * sixteenth) / kRate * 1000.0;
			if (r.steps++ == 0)
				r.first = at / kRate * 1000.0; // against the bar line itself
			r.lo = std::min(r.lo, err);
			r.hi = std::max(r.hi, err);
		}
		return r;
	};
	auto play = [&](double bpm, double ppq, double beats) {
		head.bpm = bpm;
		head.ppq = ppq;
		head.playing = true;
		trig.clear();
		board.takeIoLog();
		runFor(beats * 60.0 / bpm);
		head.playing = false;
		runFor(0.4);
	};
	const auto ms = [](double v) { return juce::String(v, 2); };
	juce::Random rng(707);
	double lo = 1e9, hi = -1e9, firstLo = 1e9, firstHi = -1e9;
	int starts = 0, steps = 0, silent = 0;
	for (double bpm : {90.0, 120.0, 140.0, 160.0})
		for (int k = 0; k < 12; ++k) {
			const double lead = 0.05 + rng.nextDouble() * 3.7; // beats before the bar line (past the bar before's first 16th)
			const double bar = double(sample) + lead * 60.0 / bpm * kRate; // the bar line's sample
			play(bpm, 4.0 * (4 + k * 4) - lead, lead + 6.0);
			const auto r = against(bar, bpm);
			if (std::getenv("TR707_SYNCLAB"))
				std::printf("    %3.0f BPM, %.3f beats before the bar: first %+.2f ms, steps %+.2f..%+.2f ms (%d)\n", bpm, lead, r.first, r.lo, r.hi, r.steps);
			++starts;
			if (r.steps == 0) {
				++silent;
				continue;
			}
			steps += r.steps;
			firstLo = std::min(firstLo, r.first);
			firstHi = std::max(firstHi, r.first);
			lo = std::min(lo, r.lo);
			hi = std::max(hi, r.hi);
		}
	check(silent == 0 && steps > starts * 4, juce::String(starts) + " starts from inside the bar before, at 90-160 BPM: every one runs (" + juce::String(steps) + " steps)");
	check(firstLo > -2.0 && firstHi < 2.0, "each start's first step on its bar line: " + ms(firstLo) + " to " + ms(firstHi) + " ms");
	check(lo > -2.0 && hi < 2.0, "every step on the host's 16ths: " + ms(lo) + " to " + ms(hi) + " ms");

	// a start on the bar line itself: nothing seen coming
	Range on;
	on.lo = 1e9, on.hi = -1e9;
	double onFirstLo = 1e9, onFirstHi = -1e9;
	for (int k = 0; k < 12; ++k) {
		runFor(0.0137 * k); // another phase of the firmware
		const double bar = double(sample);
		play(120.0, 4.0 * (60 + k * 4), 6.0);
		const auto r = against(bar, 120.0);
		onFirstLo = std::min(onFirstLo, r.steps > 0 ? r.first : 1e9);
		onFirstHi = std::max(onFirstHi, r.steps > 0 ? r.first : 1e9);
		on.lo = std::min(on.lo, r.lo);
		on.hi = std::max(on.hi, r.hi);
	}
	check(onFirstLo > -2.0 && onFirstHi < 2.0 && on.lo > -2.0 && on.hi < 2.0,
	      "12 starts on the bar line itself: the first step " + ms(onFirstLo) + " to " + ms(onFirstHi) + " ms, every step " + ms(on.lo) + " to " + ms(on.hi) + " ms");

	// a start past a bar line: a host that compensates latency (Logic) runs the track ahead of its
	// timeline, so a start from a bar comes with the first block that far past it. The bar's first
	// step plays at once, the next steps on the grid.
	{
		double atLo = 1e9, atHi = -1e9, gridLo = 1e9, gridHi = -1e9;
		int n = 0, missing = 0;
		for (double bpm : {90.0, 120.0, 160.0})
			for (double past : {2.0, 8.0, 16.0, 25.0, 40.0, 60.0}) {
				runFor(0.0091 * n); // another phase of the firmware
				const double bar = double(sample) - past / 1000.0 * kRate;
				play(bpm, 4.0 * (300 + n * 4) + past / 1000.0 * bpm / 60.0, 6.0);
				++n;
				const double sixteenth = 15.0 / bpm * kRate;
				// the first step against the start itself, the later ones against the 16ths
				double first = 1e9, firstAt = 0, before = -1e9, lo = 1e9, hi = -1e9;
				int later = 0;
				for (double tt : trig) {
					const bool flam = tt - before > 0.026 * kRate && tt - before < 0.030 * kRate;
					before = tt;
					if (flam)
						continue;
					const double at = tt - bar - TR707Processor::kSyncLatencySeconds * kRate;
					if (first > 1e8) {
						first = (at / kRate) * 1000.0 - past;
						firstAt = tt;
						continue;
					}
					if (tt - firstAt < 0.010 * kRate)
						continue; // (the first step's other instruments)
					const double err = (at - std::round(at / sixteenth) * sixteenth) / kRate * 1000.0;
					lo = std::min(lo, err);
					hi = std::max(hi, err);
					++later;
				}
				if (std::getenv("TR707_SYNCLAB"))
					std::printf("    %3.0f BPM, %4.1f ms past the bar: first step %+.2f ms after the start, later %+.2f..%+.2f ms (%d)\n", bpm, past, first, lo, hi, later);
				if (first > 1e8 || later < 4) {
					++missing;
					continue;
				}
				atLo = std::min(atLo, first);
				atHi = std::max(atHi, first);
				gridLo = std::min(gridLo, lo);
				gridHi = std::max(gridHi, hi);
			}
		check(missing == 0 && atLo > -2.0 && atHi < 4.0 && gridLo > -2.0 && gridHi < 2.0,
		      juce::String(n) + " starts 2 to 60 ms past a bar line: the first step " + ms(atLo) + " to " + ms(atHi) + " ms after the start, the later steps " + ms(gridLo) +
		          " to " + ms(gridHi) + " ms from the 16ths" + (missing > 0 ? " (" + juce::String(missing) + " didn't play the bar)" : juce::String()));
	}

	// a loop of two bars, four times round (the host wraps between blocks): every pass the same,
	// its first step on the loop's start
	{
		const double bpm = 120.0, loopBeats = 8.0;
		const int perPass = int(std::lround(loopBeats * 60.0 / bpm * kRate / kB)); // blocks a pass
		head.looping = true;
		head.loopStart = 200.0;
		head.loopEnd = head.loopStart + loopBeats;
		head.bpm = bpm;
		head.ppq = head.loopStart;
		head.playing = true;
		trig.clear();
		board.takeIoLog();
		const double bar = double(sample);
		std::vector<int> counts;
		double passLo = 1e9, passHi = -1e9;
		for (int pass = 0; pass < 4; ++pass) {
			const size_t from = trig.size();
			head.ppq = head.loopStart;
			const double passStart = double(sample);
			for (int blk = 0; blk < perPass; ++blk)
				runFor(double(kB) / kRate + 1e-9);
			// this pass's triggers (a step's trigger comes the sync latency after its place)
			int n = 0;
			double first = 1e9;
			for (size_t i = from; i < trig.size(); ++i) {
				const double at = trig[i] - passStart - TR707Processor::kSyncLatencySeconds * kRate;
				if (at < -0.5 * kRate * 15.0 / bpm)
					continue;
				first = std::min(first, at / kRate * 1000.0);
				++n;
			}
			counts.push_back(n);
			passLo = std::min(passLo, first);
			passHi = std::max(passHi, first);
		}
		head.playing = false;
		head.looping = false;
		runFor(0.4);
		const auto r = against(bar, bpm);
		const bool same = std::all_of(counts.begin(), counts.end(), [&](int c) { return std::abs(c - counts[1]) <= 1; });
		check(same && r.lo > -2.0 && r.hi < 2.0 && passLo > -2.0 && passHi < 2.0,
		      "a two-bar loop, four passes: each pass's first step " + ms(passLo) + " to " + ms(passHi) + " ms from the loop's start, every step " + ms(r.lo) + " to " +
		          ms(r.hi) + " ms (" + juce::String(counts[0]) + ", " + juce::String(counts[1]) + ", " + juce::String(counts[2]) + ", " + juce::String(counts[3]) + " triggers)");
	}
	board.logIo = false;
}

void testSysExAtPlay()
{
	std::printf("a host's SysEx at Play\n");
	auto onset = [](bool sysex) {
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		if (sysex) {
			std::vector<uint8_t> dump(418, 0x10);
			dump[0] = 0x7f, dump[1] = 0x7f, dump[2] = 0x08;
			ev.push_back({100, juce::MidiMessage::createSysExMessage(dump.data(), int(dump.size()))});
		}
		ev.push_back({100, note(38)});
		const auto out = run(*p, 0.5, ev);
		const float top = peak(out);
		for (size_t i = 0; i < out.size(); ++i)
			if (std::fabs(out[i]) > 0.1f * top)
				return int(i) - 100;
		return -1;
	};
	const int plain = onset(false), after = onset(true);
	check(plain >= 0 && after >= 0 && std::abs(after - plain) < int(0.005 * kRate),
	      "a 420-byte tuning SysEx just before a note doesn't delay it (" + juce::String(plain * 1000.0 / kRate, 1) + " ms, after the SysEx " +
	          juce::String(after * 1000.0 / kRate, 1) + " ms)");
	// A long SysEx of Roland's (a .syx file, say) comes in one block: the queue before MIDI IN holds
	// it all, and a note after it sounds once the cable has carried every byte (tests/plugin.cpp,
	// testMidiCable). The biggest dump is a whole file: 15 DAT blocks of 519
	// bytes, 7,785 bytes, with its few 4-byte handshake messages under 8,000 (the MIDI
	// implementation, owner's manual p.55).
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	std::vector<uint8_t> big(8000, 0x00);
	big[0] = 0xf0;
	big[1] = 0x41;
	big[2] = 0x7f; // an operation code the unit has no use for
	big.back() = 0xf7;
	const auto bigSx = juce::MidiMessage::createSysExMessage(big.data() + 1, int(big.size()) - 2);
	const double want = plain / kRate + double(big.size()) * 10 / 31250;
	const auto out = run(*p, want + 1.0, {{100, bigSx}, {100, note(38)}});
	const float top = peak(out);
	double sec = -1;
	for (size_t i = 0; i < out.size() && sec < 0; ++i)
		if (top > 0.002f && std::fabs(out[i]) > 0.1f * top)
			sec = double(int(i) - 100) / kRate;
	check(plain >= 0 && sec >= 0 && std::abs(sec - want) < 0.5,
	      "a note after an 8,000-byte SysEx (a whole file's dump is 7,785 bytes) sounds once the cable has carried it all: " + juce::String(sec, 2) + " s, " +
	          juce::String(want, 2) + " s expected; LCD " + lcd(*p));
}

// The open panel draws only what changes: at rest, nothing or next to nothing; a pattern running,
// its LEDs and the LCD. The areas its repaints cover a second, as shares of the whole editor.
struct RepaintSpy final : juce::CachedComponentImage {
	juce::Rectangle<int> whole;
	int64_t area = 0;
	int count = 0;
	std::vector<juce::Rectangle<int>> rects; // since the last frame
	void paint(juce::Graphics &) override {}
	bool invalidateAll() override { return invalidate(whole); }
	bool invalidate(const juce::Rectangle<int> &r) override
	{
		if (std::getenv("TR707_REPAINTS"))
			std::printf("      repaint %s\n", r.toString().toRawUTF8());
		const auto in = r.getIntersection(whole);
		area += int64_t(in.getWidth()) * in.getHeight();
		++count;
		rects.push_back(in);
		return false;
	}
	void releaseResources() override {}
};

void testIdlePanel()
{
	std::printf("The open panel's repaints\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 4.0); // past the boot
	std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
	juce::Component frame;
	frame.setBounds(ed->getLocalBounds());
	auto *spy = new RepaintSpy;
	spy->whole = frame.getLocalBounds();
	frame.setCachedComponentImage(spy);
	frame.addAndMakeVisible(*ed);
	frame.setVisible(true);
	auto &v = static_cast<TR707Editor *>(ed.get())->viewForTests();
	auto live = [&](double seconds) { // the view's 30 Hz ticks, the audio running between them
		for (int i = 0; i < juce::roundToInt(seconds * 30.0); ++i) {
			run(*p, 1.0 / 30.0);
			v.timerCallbackForTests();
		}
	};
	auto measure = [&](const juce::String &what, double limit) {
		live(0.5);
		spy->area = 0;
		spy->count = 0;
		live(1.0);
		const double s = 1.0;
		const double share = double(spy->area) / double(int64_t(spy->whole.getWidth()) * spy->whole.getHeight()) / s;
		check(share < limit, what + ": " + juce::String(spy->count / s, 1) + " repaints a second, " + juce::String(100.0 * share, 0) + " % of the editor a second (under " +
		                         juce::String(100.0 * limit, 0) + " %)");
	};
	measure("at rest", 0.05);
	tapKey(*p, tr707::kStart, 0.1, 0.0);
	measure("a pattern playing", 1.0);

	// a screen that redraws only the areas repainted stays the same as the view drawn whole: two
	// seconds of a pattern playing, its stop, two seconds at rest
	auto whole = [&] {
		juce::Image im(juce::Image::RGB, v.getWidth(), v.getHeight(), true);
		juce::Graphics g(im);
		v.paintEntireComponent(g, false);
		return im;
	};
	auto screen = whole();
	int frames = 0;
	auto present = [&] {
		juce::Graphics g(screen);
		for (const auto &r : spy->rects) {
			const juce::Graphics::ScopedSaveState s(g);
			g.reduceClipRegion(r - v.getPosition());
			v.paintEntireComponent(g, false);
		}
		spy->rects.clear();
		++frames;
	};
	spy->rects.clear();
	for (int i = 0; i < 60; ++i) {
		run(*p, 1.0 / 30.0);
		v.timerCallbackForTests();
		present();
	}
	p->setKey(tr707::kStopCont, true);
	for (int i = 0; i < 64; ++i) {
		run(*p, 1.0 / 30.0);
		if (i == 3)
			p->setKey(tr707::kStopCont, false);
		v.timerCallbackForTests();
		present();
	}
	const auto full = whole();
	int differ = 0;
	for (int y = 0; y < full.getHeight(); ++y)
		for (int x = 0; x < full.getWidth(); ++x)
			differ += full.getPixelAt(x, y) != screen.getPixelAt(x, y) ? 1 : 0;
	check(differ == 0, juce::String(frames) + " frames redrawing only what was repainted: the screen the same as the view drawn whole (" + juce::String(differ) +
	                       " pixels differ)");
}

// The standalone app has no transport: no HOST on the SYNC pill, and no pill without the program, a session's SYNC (the unit
// in S-M) goes off as it loads and the unit goes back on its own tempo with its keys. Its own S-M then takes MIDI clock
// from a MIDI input, as on the unit. In a DAW, SYNC is as it was.
void testStandalone()
{
	std::printf("Standalone app\n");
	Head head;
	juce::MemoryBlock synced; // saved in a DAW with SYNC on
	{
		auto p = make();
		p->setPlayHead(&head);
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3, {}, -1, nullptr, &head);
		p->setSync(true);
		run(*p, 2.0, {}, -1, nullptr, &head);
		check(p->display().syncSource == 0x00, "a DAW's session with SYNC on: the unit in S-M");
		p->getStateInformation(synced);
	}
	auto loadState = [&](const juce::MemoryBlock &state) {
		auto p = make();
		p->setPlayHead(&head);
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3, {}, -1, nullptr, &head);
		p->setStateInformation(state.getData(), int(state.getSize()));
		return p;
	};
	auto load = [&] { return loadState(synced); };
	juce::MemoryBlock ownPlaying, syncPlaying; // saved while it plays: on its own tempo, SYNC on and waiting for its stop; and with the DAW
	{
		auto p = make();
		p->setPlayHead(&head);
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3, {}, -1, nullptr, &head);
		tapKey(*p, tr707::kStart);
		p->setSync(true);
		run(*p, 0.5, {}, -1, nullptr, &head);
		const bool was = p->display().running && p->display().syncSource == 0x10;
		p->getStateInformation(ownPlaying);
		auto q = load();
		run(*q, 2.0, {}, -1, nullptr, &head);
		head.playing = true;
		run(*q, 1.0, {}, -1, nullptr, &head);
		check(was && q->display().running && q->display().syncSource == 0x00, "saved while it plays, on its own tempo and with the DAW");
		q->getStateInformation(syncPlaying);
		head.playing = false;
		head.ppq = 0;
	}
	{
		auto d = loadState(ownPlaying);
		run(*d, 4.0, {}, -1, nullptr, &head);
		const bool stopped = !d->display().running && d->display().syncSource == 0x00;
		head.playing = true;
		run(*d, 1.0, {}, -1, nullptr, &head);
		const bool plays = d->display().running;
		head.playing = false;
		head.ppq = 0;
		run(*d, 0.5, {}, -1, nullptr, &head);
		check(stopped && plays && !d->display().running, "a session saved playing on its own tempo with SYNC on stops as it loads, then plays and stops with the host");
	}
	{ // turned off by the DAW's automation while the unit's STOP is held down for it
		auto d = loadState(ownPlaying);
		run(*d, 0.03, {}, -1, nullptr, &head);
		const bool held = d->machineForTests().board().key(tr707::kStopCont);
		d->params().getParameter(TR707Processor::kSyncId)->setValueNotifyingHost(0.0f);
		run(*d, 0.5, {}, -1, nullptr, &head);
		check(held && !d->machineForTests().board().key(tr707::kStopCont), "SYNC turned off while it is being stopped: its STOP comes up again");
	}
	{ // saved at any moment while SYNC presses its keys: none of them stays down where it is opened; a key held by hand does
		auto p = make(), q = make();
		p->setPlayHead(&head);
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3, {}, -1, nullptr, &head);
		p->setSync(true);
		const auto down = [&](int key) { return q->machineForTests().board().key(key); };
		juce::MemoryBlock s;
		int pressed = 0, stuck = 0;
		for (int k = 0; k < 160; ++k) {
			run(*p, 0.01, {}, -1, nullptr, &head);
			p->getStateInformation(s);
			q->setStateInformation(s.getData(), int(s.getSize()));
			for (const int key : {int(tr707::kStopCont), int(tr707::kTrack), int(tr707::kShift), int(tr707::kTempo), int(tr707::kPattern)}) {
				pressed += p->machineForTests().board().key(key) ? 1 : 0;
				stuck += down(key) ? 1 : 0;
			}
		}
		p->machineForTests().board().setKey(tr707::kShift, true);
		run(*p, 0.05, {}, -1, nullptr, &head);
		p->getStateInformation(s);
		q->setStateInformation(s.getData(), int(s.getSize()));
		check(pressed > 10 && stuck == 0 && down(tr707::kShift),
		      "saved while SYNC presses its keys (" + juce::String(pressed) + " times one was down): " + juce::String(stuck) + " still down when opened; one held by hand stays down");
	}
	{
		auto d = load();
		d->setSync(false); // before the first block
		run(*d, 3.0, {}, -1, nullptr, &head);
		check(d->display().syncSource == 0x10, "a session with SYNC on, turned off before the first block: back on its own tempo");
	}
	{
		auto d = load();
		run(*d, 2.0, {}, -1, nullptr, &head);
		check(!d->standalone() && d->synced() && d->display().syncSource == 0x00, "in a DAW: the session's SYNC stays on, the unit in S-M");
	}
	// as the app: the plugin's type while it runs (put back for the DAW's checks)
	struct AsApp {
		AsApp() { juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone; }
		~AsApp() { juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined; }
	};
	auto asApp = std::make_unique<AsApp>();
	auto p = load();
	check(p->standalone() && !p->synced(), "standalone: the session's SYNC goes off as it loads");
	run(*p, 3.0, {}, -1, nullptr, &head);
	check(p->display().syncSource == 0x10 && !p->display().syncing, "standalone: and the unit goes back on its own tempo, with its keys");
	{
		auto q = loadState(syncPlaying);
		run(*q, 4.0, {}, -1, nullptr, &head);
		check(q->display().syncSource == 0x10 && !q->display().running, "standalone: one saved while the DAW played too, stopped first");
	}
	// its own S-M: SHIFT + TEMPO in TRACK PLAY, stopped, steps S-d, S-t, S-M
	tapKey(*p, tr707::kTrack);
	for (int i = 0; i < 3; ++i) {
		p->setKey(tr707::kShift, true);
		run(*p, 0.05);
		tapKey(*p, tr707::kTempo, 0.1, 0.05);
		p->setKey(tr707::kShift, false);
		run(*p, 0.3);
	}
	run(*p, 1.0);
	check(p->display().syncSource == 0x00, "standalone: SHIFT + TEMPO three times puts it in S-M, as on the unit");
	// MIDI from a MIDI input (the app hands it on as a DAW does): Start and the clock run it, Stop stops it
	std::vector<std::pair<int, juce::MidiMessage>> clock{{0, juce::MidiMessage::midiStart()}};
	const double perClock = kRate * 60.0 / 120.0 / 24.0;
	for (int c = 1; c <= 96; ++c)
		clock.push_back({int(c * perClock), juce::MidiMessage::midiClock()});
	run(*p, 2.0, clock);
	const bool ran = p->display().running;
	run(*p, 0.5, {{0, juce::MidiMessage::midiStop()}, {int(perClock), juce::MidiMessage::midiClock()}, {int(2 * perClock), juce::MidiMessage::midiClock()}});
	check(ran && !p->display().running, "standalone: in S-M, Start and clock from a MIDI input run it, and Stop stops it");

	// The bar: without the program no SYNC in the app, REAR and SERVICE where they are and doing what they do; with it SYNC
	// first, OFF or PATTERN, and in a DAW HOST too. A click on the bar between pills does nothing.
	using View = tr707::HardwareView;
	auto click = [](View &v, juce::Point<float> at) {
		const auto now = juce::Time::getCurrentTime();
		const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f,
		                         0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	using Bar = lemus::panel::Bar;
	const float barY = View::kPanelHeight + View::kBarHeight / 2.0f;
	{
		p = make(false);
		p->prepareToPlay(kRate, kBlock);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<TR707Editor *>(ed.get())->viewForTests();
		click(v, {Bar::kLeft + Bar::kRear + Bar::kGap + Bar::kService + 30, barY}); // past SERVICE, in the status line
		const bool still = !p->synced();
		click(v, {Bar::kLeft + Bar::kRear / 2, barY}); // where SYNC is in a DAW: REAR in the app
		click(v, v.jackCentreForTests("BD"));
		const bool rear = p->cable(tr707::kChBass);
		p->setCable(tr707::kChBass, false);
		click(v, {Bar::kLeft + Bar::kRear + Bar::kGap + Bar::kService / 2, barY}); // SERVICE: the rear goes
		click(v, v.jackCentreForTests("BD"));
		check(still && rear && !p->cable(tr707::kChBass) && !p->synced(),
		      "standalone, no program: no SYNC on the bar; REAR in its place shows the jacks (a cable into BD), SERVICE after it");
	}
	const auto list = [&](bool program, const juce::StringArray &settings) {
		auto d = make(program);
		d->prepareToPlay(kRate, kBlock);
		std::unique_ptr<juce::AudioProcessorEditor> ed(d->createEditor());
		auto &v = static_cast<TR707Editor *>(ed.get())->viewForTests();
		lemus::test::syncListChecks(*d, v, {Bar::kLeft + Bar::kSyncList / 2, barY}, settings, check);
	};
	list(true, {"OFF", "PATTERN"});
	asApp.reset();
	list(true, {"OFF", "HOST", "PATTERN"});
	list(false, {"OFF", "HOST"}); // (without the program no pattern can play)
}

void testStress()
{
	std::printf("random settings, long run\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	std::mt19937 rng(1);
	std::uniform_int_distribution<int> n(35, 56), vel(1, 127), key(0, tr707::kKeyCount - 1);
	bool finite = true;
	float pk = 0;
	for (int s = 0; s < 30; ++s) {
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		for (int i = 0; i < 40; ++i)
			ev.push_back({int(i * kRate / 40), note(n(rng), vel(rng))});
		for (auto *param : p->getParameters())
			if (param->isAutomatable() && param != p->params().getParameter(TR707Processor::kSyncId))
				param->setValueNotifyingHost(float(rng() % 100) / 99.0f);
		const auto out = run(*p, 1.0, ev);
		for (const float x : out)
			finite = finite && std::isfinite(x);
		pk = std::max(pk, peak(out));
		if (s % 5 == 4)
			tapKey(*p, key(rng));
	}
	check(finite, "30 s of random notes, controls and keys: the output stays finite");
	std::printf("    peak %.1f dBFS\n", double(juce::Decibels::gainToDecibels(pk)));
	for (const bool asleep : {false, true}) { // a damaged session: loaded or refused, and only numbers come out (tests/damaged.h)
		const auto q = make();
		q->prepareToPlay(kRate, kBlock);
		auto &unit = q->machineForTests();
		std::vector<std::pair<int, juce::MidiMessage>> hits;
		for (int n = 36; n < 44; ++n)
			hits.push_back({0, juce::MidiMessage::noteOn(10, n, juce::uint8(120))});
		run(*q, asleep ? 8.0 : 0.1, hits);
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

// SYNC: PATTERN (host/PatternNotes.h, core/patternplayer.h): a 707 for the shared checks (tests/patterns.h). A step's
// instruments (the ten trigger lines) tell whose it is.
using lemus::test::PatternLab;
using lemus::test::PatternStep;
void setSwitch(TR707Processor &p, const char *id, bool on) { p.params().getParameter(id)->setValueNotifyingHost(on ? 1.0f : 0.0f); }
lemus::test::PatternUnit patternUnit()
{
	auto owned = make();
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	auto &board = p->machineForTests().board();
	auto &ram = board.ram(); // from 2000h (docs/firmware.md)
	juce::Random rnd(707);
	unit.tunes.resize(64);
	for (int k = 0; k < 64; ++k) {
		const size_t group = size_t(k / 16), number = size_t(k % 16);
		const int length = 8 + rnd.nextInt(9);
		for (int s = 0; s < 16; ++s) {
			const int code = 1 + rnd.nextInt(1023); // its instruments
			if (s < length)
				unit.tunes[size_t(k)].push_back(code);
			const size_t at = group * 0x200 + number * 16 + size_t(s);
			ram[at] = uint8_t(code);
			ram[at + 0x100] = 0;
			auto &cymbals = ram[0x800 + (group & 1) * 0x100 + number * 16 + size_t(s)]; // two groups in a byte
			cymbals = group > 1 ? uint8_t((cymbals & 0x0f) | (code >> 8) << 6) : uint8_t((cymbals & 0xf0) | (code >> 8) << 2);
		}
		ram[0xe40 + size_t(k)] = uint8_t(length - 1); // SCALE 1
		ram[0xe80 + size_t(k)] = 0;                   // no SHUFFLE
	}
	setSwitch(*p, TR707Processor::kPatternsId, true);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 2.5); // set to S-M, and in PATTERN PLAY
	board.logIo = true;
	board.takeIoLog();
	unit.p = std::move(owned);
	unit.group = 64; // (GROUP and a pad: it goes over to any of them)
	const double clock = TR707Processor::kClockDelaySeconds; // (HOST's clocks go so long after the DAW, the notes' don't)
	unit.late = (tr707::PatternPlayer::late(PatternLab::kRate) - juce::roundToInt(clock * PatternLab::kRate)) / PatternLab::kRate;
	unit.early = 0.002, unit.behind = 0.0062;
	unit.cut = 0.1;
	unit.ready = 2.5; // (it is set to S-M again)
	unit.runs = [p] { return p->display().running; };
	unit.keys = {[p](bool down) { p->setKey(tr707::kStart, down); }, [p](bool down) { p->setKey(tr707::kStopCont, down); }};
	unit.steps = [p, &board, was = board.cycle(), last = 0x3ff](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		const auto now = board.cycle();
		for (const auto &w : board.takeIoLog())
			if ((w.addr & 0xf000) == 0x6000) {
				const int lines = w.addr & 0x3ff;
				if (lines != 0x3ff && last == 0x3ff)
					tell(int(double(w.cycle - was) / double(now - was) * n + p->machineForTests().latencySamples()), ~lines & 0x3ff);
				last = lines;
			}
		was = now;
	};
	return unit;
}

void testPatterns()
{
	std::printf("SYNC: PATTERN\n");
	const auto make707 = [] { return patternUnit(); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), make707, check);
	lemus::test::patternChecks(make707, check);
	constexpr double step = PatternLab::kStep;
	const auto the707 = [](PatternLab &lab) -> TR707Processor & { return static_cast<TR707Processor &>(*lab.unit.p); };
	const auto memory = [&](PatternLab &lab) { // the patterns and tracks
		const auto &ram = the707(lab).machineForTests().board().ram();
		return std::vector<uint8_t>(ram.begin(), ram.begin() + 0xf50);
	};
	// a note plays its pattern, on time from the first step
	const auto plays = [&](PatternLab &lab, int pattern, double behind = 0) { // (behind: how late, when not as ever)
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		const juce::ScopedValueSetter<double> late(lab.unit.behind, std::max(behind, lab.unit.behind));
		return lab.same(lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0), want) && !lab.unit.runs();
	};
	const auto press = [&](PatternLab &lab, const std::vector<int> &keys) { // the last while the others are held
		for (const int key : keys)
			the707(lab).setKey(key, true), lab.run({}, 0.1);
		for (const int key : keys)
			the707(lab).setKey(key, false);
		return lab.run({}, 0.4);
	};
	using namespace tr707;
	{
		// From every mode, a session saved in it too, stopped or as it runs: a note plays, and nothing stored changes. (The first may
		// come late from any but PATTERN PLAY: docs/improvements.md.)
		struct Mode {
			const char *name;
			std::vector<std::vector<int>> keys;
		};
		const Mode modes[] = {{"PATTERN PLAY", {}}, // (each a list of presses)
		                      {"PATTERN WRITE", {{kShift, kPattern}}},
		                      {"STEP WRITE", {{kShift, kPattern}, {kShift, kPattern}}},
		                      {"TRACK PLAY", {{kTrack}, {kShift, kTrack}, {kPad3}, {kEnter}, {kPad5}, {kEnter}, {kEnter}, {kShift, kLastStep}, {kTrack}}}, // (a track to play)
		                      {"TRACK WRITE", {{kTrack}, {kShift, kTrack}}}};
		for (const auto &mode : modes)
			for (const bool running : {false, true}) {
				PatternLab lab(make707()), opened(make707());
				auto &p = the707(lab);
				for (const auto &keys : mode.keys)
					press(lab, keys);
				const auto shown = lcd(p);
				const auto was = memory(lab);
				if (running) { // at its own tempo: in S-M its START does nothing
					setSwitch(p, TR707Processor::kPatternsId, false);
					lab.run({}, 2.5);
					press(lab, {kStart});
				}
				const bool ran = p.display().running;
				setSwitch(p, TR707Processor::kPatternsId, true);
				juce::MemoryBlock saved;
				p.getStateInformation(saved);
				setSwitch(the707(opened), TR707Processor::kPatternsId, false);
				opened.run({}, 0.1);
				opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
				bool ok = ran == running && opened.unit.p->getLatencySamples() == p.getLatencySamples();
				for (auto *l : {&lab, &opened}) {
					if (running)
						l->run({{0.05, 24 + 20, true}, {0.05 + 6.5 * step, 24 + 20, false}}, 3.0);
					else
						ok = ok && plays(*l, 20, mode.keys.empty() ? 0 : 0.06);
					const bool then = plays(*l, 37), kept = memory(*l) == was, back = lcd(the707(*l)).contains("PATTERN-PLAY");
					if (!ok || !then || !kept || !back)
						std::printf("      %s: ran %d, then %d, kept %d, back %d (%s), S-M %d\n", l == &lab ? "itself" : "opened", ran, then, kept, back, lcd(the707(*l)).toRawUTF8(), the707(*l).display().syncSource);
					ok = ok && then && kept && back;
				}
				check(ok, "PATTERN from " + juce::String(mode.name) + (running ? ", running" : "") + " (" + shown + "), and a session saved in it: notes play their patterns, and nothing stored changes");
			}
	}
	{
		// START, and SYNC's pill from OFF over HOST to PATTERN as it runs: the next note plays its pattern.
		PatternLab lab(make707());
		auto &p = the707(lab);
		setSwitch(p, TR707Processor::kPatternsId, false);
		lab.playing = [](double) { return false; };
		lab.run({}, 2.5);
		press(lab, {kStart});
		const bool ran = p.display().running;
		setSwitch(p, TR707Processor::kSyncId, true);
		lab.run({}, 0.3);
		setSwitch(p, TR707Processor::kSyncId, false), setSwitch(p, TR707Processor::kPatternsId, true);
		lab.run({}, 4.0);
		const bool still = !p.display().running;
		check(ran && still && plays(lab, 5), "running, SYNC from OFF over HOST to PATTERN: it stops, and a note plays its pattern");
	}
	{
		// A burst of control changes under a held note, as it starts and as it plays, at 240 BPM: nothing stored changes, and it plays on.
		int bad = 0;
		for (int k = 0; k < 24; ++k) {
			PatternLab lab(make707());
			const auto was = memory(lab);
			lab.bpmAt = [](double) { return 240.0; };
			lab.songAt = [](double t) { return t * 4; };
			const int64_t at = int64_t((0.05 + k * 0.021) * PatternLab::kRate) / 8 * 8;
			lab.also = [at](int64_t s, int, juce::MidiBuffer &m) {
				for (int c = 0; s == at && c < 80; ++c)
					m.addEvent(juce::MidiMessage::controllerEvent(1, 20 + c % 40, c), 0);
			};
			const auto came = lab.run({{0.05, 24 + k, true}, {1.5, 24 + k, false}}, 2.0);
			lab.also = nullptr;
			const bool kept = memory(lab) == was, stops = !lab.unit.runs();
			lab.bpmAt = [](double) { return PatternLab::kBpm; };
			lab.songAt = [](double t) { return t * PatternLab::kBpm / 60; };
			const bool then = plays(lab, 5);
			if (!kept || !stops || !then)
				std::printf("      the burst %.0f ms after the note: %zu steps, kept %d, stops %d, then %d\n", k * 21.0, came.size(), kept, stops, then);
			bad += kept && stops && then ? 0 : 1;
		}
		check(bad == 0, "a burst of control changes under a note: nothing stored changes, and the next plays");
	}
	{
		// A session saved at any moment as a note plays: nothing goes on, no key stays down, and nothing stored changes.
		bool ok = true;
		int hands = 0;
		for (int k = 0; k < 40; ++k) {
			PatternLab lab(make707()), opened(make707());
			const auto was = memory(lab);
			lab.run({{0.1, 24 + 13 + k, true}}, 0.1 + 0.003 * (k + 1));
			juce::MemoryBlock saved;
			lab.unit.p->getStateInformation(saved);
			for (int key = 0; key < kKeyCount; ++key)
				hands += the707(lab).machineForTests().board().key(key) ? 1 : 0;
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			for (int key = 0; key < kKeyCount; ++key)
				ok = ok && !the707(opened).machineForTests().board().key(key);
			const bool silent = opened.run({}, 1.0).empty() && !opened.unit.runs(), then = plays(opened, 3), kept = memory(opened) == was;
			if (!silent || !then || !kept)
				std::printf("      %d ms after the note: silent %d, then %d, kept %d\n", 3 * (k + 1), silent, then, kept);
			ok = ok && silent && then && kept;
		}
		check(ok && hands > 2, "a session saved as a note plays (" + juce::String(hands) + " times with a key down for it) opens silent, no key down, and nothing stored changes");
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing: PATTERN stops, and what it is set to goes on from there.
		PatternLab lab(make707());
		auto &p = the707(lab);
		for (const char *to : {"HOST", "OFF"}) {
			const bool host = to[0] == 'H';
			lab.run({{0.0, 24 + 11, true}}, 0.45);
			setSwitch(p, TR707Processor::kSyncId, host);
			setSwitch(p, TR707Processor::kPatternsId, false);
			lab.run({}, 3.0);
			check(p.display().running == host && p.display().syncSource == (host ? 0 : 0x10) && p.display().pattern < 0, "SYNC from PATTERN to " + juce::String(to) + " under a held key, the DAW playing");
			setSwitch(p, TR707Processor::kPatternsId, true);
			lab.run({}, 2.5);
			check(!p.display().running && p.display().syncSource == 0 && plays(lab, 17), "and back on PATTERN it is silent until the next note plays");
		}
		setSwitch(p, TR707Processor::kSyncId, false);
		// The panel's keys between notes. A note takes over from all of them.
		press(lab, {kTrack});
		const bool track = lcd(p).contains("TRACK-PLAY");
		check(track && plays(lab, 50) && lcd(p).contains("PATTERN-PLAY"), "TRACK between notes, and the next one plays all the same");
		p.setKey(kPad1 + 4, true); // held through a note: as if it weren't, until the note's is taken
		check(plays(lab, 41), "a pad held as a note comes doesn't get in its way");
		p.setKey(kPad1 + 4, false);
		lab.run({}, 0.3);
		check(plays(lab, 6), "nor once it is let go");
		for (int k = 0; k < 3; ++k) // S-M to the 707's own tempo: SHIFT + TEMPO in TRACK PLAY
			if (press(lab, {kTrack}), press(lab, {kShift, kTempo}); p.display().syncSource != 0)
				break;
		const bool own = p.display().syncSource != 0;
		const bool silent = lab.run({{0.1, 24 + 9, true}, {0.4, 24 + 9, false}}, 0.8).empty() && !lab.unit.runs();
		setSwitch(p, TR707Processor::kPatternsId, false);
		lab.run({}, 3.0);
		setSwitch(p, TR707Processor::kPatternsId, true);
		lab.run({}, 3.0);
		check(own && silent && plays(lab, 9), "taken out of S-M on its panel it plays none; SYNC off and on again puts it back");
	}
	{
		// Notes don't play the voices, and POWER off and on under held keys leaves it silent until the next note.
		PatternLab lab(make707());
		auto &p = the707(lab);
		lab.run({{0.0, 24 + 9, true}}, 0.45);
		p.setPowered(false);
		lab.run({{0.1, 24 + 10, true}, {0.2, 24 + 9, false}}, 0.3);
		p.setPowered(true);
		setSwitch(p, TR707Processor::kSyncId, true); // (the DAW plays: HOST would start it)
		check(lab.run({}, 4.0).empty() && !lab.unit.runs() && plays(lab, 12), "POWER off and on under held keys: silent until the next note plays");
		// the M-64C: its own 64 patterns, once CARTRIDGE is in
		p.setCartridge(true);
		lab.run({}, 0.5);
		check(plays(lab, 30), "with the M-64C in its slot too");
	}
	{
		// Without the program notes play the voices, PATTERN or not.
		auto bare = make(false);
		setSwitch(*bare, TR707Processor::kPatternsId, true);
		bare->prepareToPlay(kRate, kBlock);
		run(*bare, 1.0);
		auto plain = make(false);
		plain->prepareToPlay(kRate, kBlock);
		check(peak(run(*bare, 0.3, {{0, note(36)}})) > 0.01f && !bare->patterns() && bare->getLatencySamples() == plain->getLatencySamples(), "without the program ROM PATTERN does nothing: notes play the voices");
	}
	{
		// Anything at all: notes, the panel, POWER, the cartridge, SYNC, the DAW and its tempo. Afterwards it stops, and a note plays.
		PatternLab lab(make707());
		auto &p = the707(lab);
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
			head.ppq += head.playing ? n / 48000.0 * head.bpm / 60 : 0;
		};
		for (int k = 0; k < 8000; ++k) {
			const auto one = [&](int in) { return rng.nextInt(in) == 0; };
			if (one(8))
				p.setKey(rng.nextInt(kKeyCount), rng.nextBool());
			if (one(200))
				setSwitch(p, one(2) ? TR707Processor::kPatternsId : TR707Processor::kSyncId, rng.nextInt(4) > 0);
			if (one(400))
				p.setPowered(!p.powered());
			if (one(200))
				p.setCartridge(rng.nextBool());
			if (one(200))
				p.setFootswitch(rng.nextBool());
			if (one(50))
				head.playing = !head.playing;
			if (one(50))
				head.bpm = 30 + 270 * rng.nextDouble();
			if (one(100))
				head.ppq = 64 * rng.nextDouble();
			const int n = 1 + rng.nextInt(one(3) ? 16 : 1024);
			juce::MidiBuffer midi;
			for (int m = rng.nextInt(4); m > 0; --m) {
				const int which = 22 + rng.nextInt(68);
				midi.addEvent(one(2) ? juce::MidiMessage::noteOn(1, which, juce::uint8(100)) : juce::MidiMessage::noteOff(1, which), rng.nextInt(n));
			}
			play(n, midi);
		}
		p.setPowered(true);
		for (int key = 0; key < kKeyCount; ++key)
			p.setKey(key, false);
		p.setCartridge(false);
		p.setFootswitch(false);
		setSwitch(p, TR707Processor::kSyncId, false);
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
		setSwitch(p, TR707Processor::kPatternsId, false);
		quiet(4.0, {juce::MidiMessage::allNotesOff(1)});
		setSwitch(p, TR707Processor::kPatternsId, true);
		const bool stopped = !quiet(4.0, {}).running;
		const auto on = quiet(0.5, {juce::MidiMessage::noteOn(1, 24 + 17, juce::uint8(100))});
		const auto off = quiet(0.5, {juce::MidiMessage::noteOff(1, 24 + 17)});
		std::printf("      %d %d (%d, %d) %d (%d) S-M %d: %s\n", stopped, on.running, on.pattern, off.pattern, off.running, off.syncing, off.syncSource, lcd(p).toRawUTF8());
		check(ok && stopped && on.running && on.pattern == 17 && !off.running && off.pattern < 0, "8000 blocks of anything at all: afterwards it stops, and a note plays its pattern");
		p.setPlayHead(nullptr);
	}
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const char *env = std::getenv("TR707_ROMS");
	const juce::File dir(juce::String(env != nullptr ? env : TR707_ROMS) + "/tr707");
	if (!tr707::tools::loadRoms(dir, g_roms.program, g_roms.voices1, g_roms.voices2, g_roms.crash, g_roms.ride)) {
		std::printf("No ROMs in %s\n", dir.getFullPathName().toRawUTF8());
		return 2;
	}
	if (argc > 1 && std::strcmp(argv[1], "--patterns") == 0) {
		testPatterns();
		std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
		return g_failures == 0 ? 0 : 1;
	}
	const bool panelOnly = argc > 1 && std::strcmp(argv[1], "--panel") == 0 && std::getenv("TR707_PANEL_ONLY") != nullptr;
	if (!panelOnly) {
		testBoot();
		testVoiceMode();
		testPanel();
		testOuts();
		testSleep();
		testPower();
		testTrims();
		testReadouts();
		testNoteMap();
		testState();
		testSync();
		testSyncGrid();
		testSysExAtPlay();
		testStandalone();
		testPatterns();
		{
			// The unit's biggest message out is a DAT block, 519 bytes (a file is 15 of them, owner's
			// manual p.55), so the long SysEx goes in as the SCI's bytes.
			auto p = make();
			checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { p->midiOutBytes(b, n, m, 0); }, TR707Processor::kMaxSysex, true, RealTimeOut::LeftOut);
		}
		testIdlePanel();
		testStress();
	}
	if (argc > 1 && std::strcmp(argv[1], "--panel") == 0) {
		std::printf("Panel\n");
		for (int i = 2; i < argc; ++i)
			if (std::strcmp(argv[i], "--app") == 0) // as the standalone app (the plugin's type, until the tool quits)
				juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
		auto p = make(true, std::getenv("TR707_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork());
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		tapKey(*p, tr707::kPattern);
		p->setCartridge(true);
		tapKey(*p, tr707::kStart);
		run(*p, 0.7);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		check(ed != nullptr && ed->getWidth() > 0, "the editor opens");
		if (argc > 3 && std::strcmp(argv[2], "--snapshot") == 0 && ed != nullptr) {
			auto &v = static_cast<TR707Editor *>(ed.get())->viewForTests();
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
			constexpr float k = tr707::HardwareView::kPxPerMm;
			v.hoverForTests({340.6f * k, 64.0f * k});
			shot("tip-volume.png");
			v.hoverForTests({70.2f * k, 205.0f * k});
			shot("tip-pad.png");
			v.hoverForTests({44.0f * k, 60.0f * k});
			shot("tip-cartridge.png");
			v.hoverForTests({340.4f * k, 132.0f * k});
			shot("tip-tempo.png");
			v.hoverForTests({65.0f, float(tr707::HardwareView::kPanelHeight) + 20.0f});
			shot("tip-sync.png");
			v.hoverForTests({});
			v.showHelpForTests(true);
			shot("keys.png");
			v.showHelpForTests(false);
			{ // SYNC: PATTERN, a note playing B-7
				setSwitch(*p, TR707Processor::kPatternsId, true);
				run(*p, 3.5);
				run(*p, 0.5, {{0, juce::MidiMessage::noteOn(1, TR707Processor::kPatternNote + 22, juce::uint8(100))}});
				v.timerCallbackForTests();
				shot("panel-patterns.png");
				run(*p, 0.5, {{0, juce::MidiMessage::noteOff(1, TR707Processor::kPatternNote + 22)}});
				setSwitch(*p, TR707Processor::kPatternsId, false);
				run(*p, 2.5);
				v.timerCallbackForTests();
			}
			v.showRear(true);
			shot("rear.png");
			shot("rear-2x.png", 2.0f);
			// the individual outs' cables: none (LT), one into an output the host has on (BD), one
			// into an output it has off (SD)
			{
				auto l = p->getBusesLayout();
				l.outputBuses.getReference(1 + tr707::kChBass) = juce::AudioChannelSet::mono();
				p->setBusesLayout(l);
			}
			v.hoverForTests(v.jackCentreForTests("LT"));
			shot("tip-rear-nocable.png");
			p->setCable(tr707::kChBass, true);
			p->setCable(tr707::kChSnare, true);
			v.hoverForTests(v.jackCentreForTests("BD"));
			shot("tip-rear-cable.png");
			v.hoverForTests(v.jackCentreForTests("SD"));
			shot("tip-rear-cable-off.png");
			v.hoverForTests({});
			shot("rear-cables-2x.png", 2.0f);
			// a cable in every individual out: the tags in their two rows, none overlapping
			for (int c = 0; c < tr707::kChannelCount; ++c)
				p->setCable(c, true);
			shot("rear-allcables.png");
			for (int c = 0; c < tr707::kChannelCount; ++c)
				p->setCable(c, false);
			v.showServiceForTests(true);
			v.timerCallbackForTests();
			shot("service.png");
			shot("service-2x.png", 2.0f);
			// zoomed in on TM-1, then the mouse on it
			v.zoomBoardForTests(4.0f, v.boardTrimCentreForTests(0));
			shot("service-zoom-2x.png", 2.0f);
			v.hoverForTests(v.boardTrimCentreForTests(0));
			shot("tip-service-tm1.png");
			v.hoverForTests({});
			v.zoomBoardForTests(1.0f, {});
			v.showServiceForTests(false);
			p->setCartridge(false);
			p->setPowered(false);
			run(*p, 0.2);
			v.timerCallbackForTests();
			shot("panel-off.png");
			std::printf("  snapshots in %s\n", out.getFullPathName().toRawUTF8());
		}
	}
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
