// r100plugintest: the processor headless. MIDI plays the drums (the factory note map), the panel's
// pads and keys reach the firmware, sleep (exact zeros, a hit after it sounding the same), POWER,
// state round trip (the whole unit), OUTPUTS 1-8, METRONOME's jack, the sound ROMs, SYNC (the host's transport runs the sequencer),
// random settings and long runs.
//   r100plugintest [--patterns | --panel [--snapshot DIR [--scale S]...]]
// --patterns: the SYNC: PATTERN checks alone.
// The ROMs come from the private folder (R100_ROMS, set by machine.cmake) or $R100_ROMS.
// The panel draws the private artwork; R100_NO_ARTWORK=1 leaves its places blank (shots for the site).
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "r100/core/hd44780.h"
#include "tests/damaged.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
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

juce::MemoryBlock g_u18, g_u16, g_u20, g_font, g_kab, g_kac, g_factory;
constexpr double kRate = 48000;
constexpr int kBlock = 480;

std::unique_ptr<R100Processor> make(lemus::Artwork artwork = {})
{
	return std::make_unique<R100Processor>(&g_u18, &g_u16, &g_u20, &g_font, std::move(artwork));
}

// With Kawai's two other kits in the ROM folder.
std::unique_ptr<R100Processor> makeWithKits(lemus::Artwork artwork = {})
{
	return std::make_unique<R100Processor>(&g_u18, &g_u16, &g_u20, &g_font, std::move(artwork), &g_kab, &g_kac);
}

// With Kawai's factory settings SysEx (R100.syx) in the ROM folder.
std::unique_ptr<R100Processor> makeWithFactory()
{
	return std::make_unique<R100Processor>(&g_u18, &g_u16, &g_u20, &g_font, lemus::Artwork{}, nullptr, nullptr, &g_factory);
}

// The artwork places' files from the private folder (../private/r100/artwork/<place>.svg or
// .png), for snapshots.
lemus::Artwork privateArtwork()
{
	const lemus::ArtworkSpec spec{"r100.svg", nullptr, r100::artworkPlaces(), R100Processor::kSharpPxPerMm};
	const auto dir = juce::File(juce::String(R100_ROMS)).getChildFile("../r100/artwork");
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

// Renders `seconds` of every channel the processor has (the main pair first), the MIDI events in
// `midi` at their sample positions; returns channel `ch`.
std::vector<float> run(R100Processor &p, double seconds, std::vector<std::pair<int, juce::MidiMessage>> midi = {}, std::vector<float> *right = nullptr,
                       int ch = 0)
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
		for (int i = 0; i < len; ++i) {
			out.push_back(b.getSample(ch, i));
			if (right)
				right->push_back(b.getSample(1, i));
		}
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

juce::String lcd(R100Processor &p)
{
	const auto d = p.display();
	juce::String s;
	for (int l = 0; l < 2; ++l) {
		for (int i = 0; i < 16; ++i) {
			const auto c = uint8_t(d.text[l][i]);
			s += juce::juce_wchar(c >= 0x20 && c < 0x7f ? c : '#');
		}
		if (l == 0)
			s += "|";
	}
	return s;
}

bool led(R100Processor &p, int port, int bit) { return ((p.display().ports[port] >> bit) & 1) != 0; }

void tapKey(R100Processor &p, int key)
{
	p.setKey(key, true);
	run(p, 0.06);
	p.setKey(key, false);
	run(p, 0.25);
}

// The LCD controller's address in 2-line mode wraps 27h -> 40h and 67h -> 00h, and back
// (common_gotchas.md, "LCD line 2 stale"): a run of 80 writes fills both lines.
void testLcdWrap()
{
	std::printf("LCD address\n");
	r100::Hd44780 l;
	l.reset();
	l.write(0, 0x38); // 8 bits, two lines
	l.write(0, 0x80 | 0x27);
	l.write(1, 'A');
	check(l.address() == 0x40, "a write at 27h moves on to 40h, line 2's start");
	l.write(0, 0x80 | 0x67);
	l.write(1, 'B');
	check(l.address() == 0x00, "a write at 67h moves on to 00h");
	l.write(0, 0x04); // entry mode: decrement
	l.write(0, 0x80 | 0x40);
	l.write(1, 'C');
	check(l.address() == 0x27, "decrementing, 40h steps back to 27h");
	l.write(0, 0x80 | 0x00);
	l.write(1, 'D');
	check(l.address() == 0x67, "decrementing, 00h steps back to 67h");
	l.write(0, 0x06); // increment
	l.write(0, 0x80);
	for (int i = 0; i < 80; ++i)
		l.write(1, uint8_t('a' + i % 26));
	char top[r100::Hd44780::kChars + 1], bottom[r100::Hd44780::kChars + 1];
	l.text(0, top);
	l.text(1, bottom);
	check(l.address() == 0x00 && top[0] == 'a' && bottom[0] == char('a' + 40 % 26), "80 writes from 00h fill line 1 and then line 2, and end back at 00h: [" + juce::String(top) + "] [" + juce::String(bottom) + "]");
}

// Each host parameter's text types back to the same value (tests/plugin.cpp, testTypedValues).
void testTypedText()
{
	std::printf("Typed values\n");
	auto p = make();
	bool all = true;
	for (auto *q : p->getParameters())
		for (float v : {0.0f, 0.13f, 0.5f, 0.77f, 1.0f}) {
			const auto text = q->getText(v, 1024);
			const float back = q->getValueForText(text);
			if (std::fabs(back - v) > 0.01f && q->getText(back, 1024) != text) {
				std::printf("    %s: %.2f shows \"%s\", types back as %.3f\n", q->getName(64).toRawUTF8(), double(v), text.toRawUTF8(), double(back));
				all = false;
			}
		}
	check(all, "every parameter's readout types back to its value");
}

void testBoot()
{
	std::printf("boot and MIDI\n");
	auto p = make();
	check(p->romLoaded(), "the ROMs load (revision " + p->revision() + ")");
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	check(lcd(*p).contains("CALL   PTN 00."), "a new instance comes up warm on CALL PATTERN: " + lcd(*p));
	// the factory note map (the owner's manual, 13.6): 36 BD2, 38 BD1, 42 CLAPS, 46 HH OPEN, 49 CRASH 1
	std::vector<float> right;
	auto out = run(*p, 2.5, {{0, juce::MidiMessage::noteOn(10, 36, juce::uint8(127))}, {int(0.5 * kRate), juce::MidiMessage::noteOn(10, 38, juce::uint8(100))},
	                         {int(1.0 * kRate), juce::MidiMessage::noteOn(10, 42, juce::uint8(90))}, {int(1.5 * kRate), juce::MidiMessage::noteOn(10, 46, juce::uint8(127))},
	                         {int(2.0 * kRate), juce::MidiMessage::noteOn(10, 49, juce::uint8(127))}}, &right);
	for (size_t i = 0; i < out.size() && i < right.size(); ++i) // the louder side (some are panned)
		out[i] = std::fabs(out[i]) > std::fabs(right[i]) ? out[i] : right[i];
	bool all = true;
	for (int i = 0; i < 5; ++i) {
		const float pk = peak(out, size_t(i * 0.5 * kRate), size_t((i + 1) * 0.5 * kRate));
		if (pk <= 0.002f)
			std::printf("    note %d: peak %.4f\n", i, double(pk));
		all = all && pk > 0.002f;
	}
	check(all, "MIDI notes 36, 38, 42, 46 and 49 on channel 10 each play a drum");
	check(peak(out) < 0.9f, "nothing clips at full velocity (peak " + juce::String(juce::Decibels::gainToDecibels(peak(out)), 1) + " dBFS)");
	{
		// the level standard (RULES.md): the stock kit's bass drum, BD3 (note 37, the loudest of the
		// three) at velocity 127, peaks near -6 dBFS
		auto q = make();
		q->prepareToPlay(kRate, kBlock);
		run(*q, 0.2);
		std::vector<float> r;
		auto l = run(*q, 1.0, {{0, juce::MidiMessage::noteOn(10, 37, juce::uint8(127))}}, &r);
		const float pk = juce::jmax(peak(l), peak(r));
		const float db = juce::Decibels::gainToDecibels(pk);
		check(std::fabs(db + 6.0f) < 0.5f, "the level standard: BD3 at velocity 127 peaks at " + juce::String(db, 1) + " dBFS (-6, within 0.5 dB)");
	}
}

void testPanel()
{
	std::printf("the panel\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	auto hit = [&](float velocity) {
		p->setKey(R100Processor::kPadBase + 0, true, velocity);
		auto a = run(*p, 0.03);
		p->setKey(R100Processor::kPadBase + 0, false);
		const auto b = run(*p, 0.5);
		a.insert(a.end(), b.begin(), b.end());
		run(*p, 0.5);
		return a;
	};
	const auto hard = hit(1.0f), soft = hit(0.2f);
	check(peak(hard) > 0.02f, "the BD pad plays the bass drum (peak " + juce::String(juce::Decibels::gainToDecibels(peak(hard)), 1) + " dBFS)");
	check(peak(soft) > 0.002f && peak(soft) < peak(hard) * 0.8f,
	      "a soft hit plays it quieter (" + juce::String(juce::Decibels::gainToDecibels(peak(soft) / peak(hard)), 1) + " dB)");
	tapKey(*p, r100::kMulti);
	check(led(*p, 1, 4), "MULTI lights LEVEL: " + lcd(*p));
	tapKey(*p, r100::kStart);
	run(*p, 0.3);
	check(led(*p, 2, 2), "START lights PLAY BACK");
	tapKey(*p, r100::kStop);
	check(!led(*p, 2, 2), "STOP puts it out");
}

void testSleep()
{
	std::printf("sleep\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 1.0);
	check(p->asleep(), "asleep after a quiet start");
	check(std::isinf(p->getTailLengthSeconds()), "an endless tail: hosts keep running its sequencer");
	const auto quiet = run(*p, 0.5);
	check(peak(quiet) == 0.0f, "asleep, the output is exact zeros");
	const auto a = run(*p, 1.5, {{100, juce::MidiMessage::noteOn(10, 38, juce::uint8(127))}});
	check(peak(a) > 0, "a note wakes it");
	run(*p, 3.0);
	check(p->asleep(), "asleep again after the snare");
	const auto b = run(*p, 1.5, {{100, juce::MidiMessage::noteOn(10, 38, juce::uint8(127))}});
	// the firmware takes a note at its next 5 ms tick, as the unit does, so the two hits start at
	// another point: compared by their level, 2 ms at a time, aligned
	auto envelope = [](const std::vector<float> &x) {
		std::vector<float> e;
		for (size_t i = 0; i + 96 <= x.size(); i += 96) {
			double s2 = 0;
			for (size_t j = i; j < i + 96; ++j)
				s2 += double(x[j]) * x[j];
			e.push_back(float(std::sqrt(s2 / 96)));
		}
		return e;
	};
	const auto start = [](const std::vector<float> &x) {
		size_t i = 0;
		while (i < x.size() && std::fabs(x[i]) < 0.01f * peak(x))
			++i;
		return i;
	};
	const size_t sa = start(a), sb = start(b);
	const auto ea = envelope({a.begin() + long(sa), a.end()}), eb = envelope({b.begin() + long(sb), b.end()});
	float worst = 0;
	const float top = ea.empty() ? 0.0f : *std::max_element(ea.begin(), ea.end());
	for (size_t i = 0; i < ea.size() && i < eb.size(); ++i)
		if (ea[i] > top * 0.01f && eb[i] > 0)
			worst = std::max(worst, std::fabs(juce::Decibels::gainToDecibels(eb[i] / ea[i])));
	check(top > 0 && worst < 0.5f, "the snare after sleeping sounds the same: its level 2 ms at a time within " + juce::String(worst, 2) + " dB");
}

// Kawai's factory memory: a new instance with R100.syx starts with the demo; and a whole memory
// dump from the host, one SysEx of 14 KB, goes in through MIDI IN as from a second unit.
void testFactoryMemory()
{
	std::printf("factory memory\n");
	if (g_factory.isEmpty()) {
		std::printf("  (no R100.syx in the ROM folder: skipped)\n");
		return;
	}
	const std::vector<uint8_t> file(static_cast<const uint8_t *>(g_factory.getData()), static_cast<const uint8_t *>(g_factory.getData()) + g_factory.getSize());
	const auto dump = r100::Machine::factoryDump(file);
	check(dump.size() == 14129, "Kawai's file, mended: 18,811 bytes to " + juce::String(int(dump.size())));
	{
		auto bad = file;
		bad[100] ^= 1;
		bad[13711] = 0x0b;
		check(r100::Machine::factoryDump(bad).empty(), "any other file gives nothing");
	}
	auto p = makeWithFactory();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	check(lcd(*p).contains("CALL   PTN 00."), "a new instance with it comes up warm on CALL PATTERN: " + lcd(*p));
	// the pointer tables (docs/firmware.md): songs from 0908h, chains from 09D0h, FFFFh empty
	const auto &ram = p->machineForTests().board().ram();
	auto ptr = [&](size_t a) { return int(ram[a] | (ram[a + 1] << 8)); };
	bool songs = true;
	for (int i = 0; i < 100; ++i)
		songs = songs && ((ptr(0x908 + size_t(2 * i)) != 0xffff) == (i < 5));
	check(songs && ptr(0x9d0) != 0xffff && ptr(0x9d2) == 0xffff, "it holds songs 00-04 and chain 0, and no more");
	tapKey(*p, r100::kGroup);
	tapKey(*p, r100::kGroup);
	check(lcd(*p).contains("CALL     CHAIN 0") && lcd(*p).contains("KAWAI R-100 DEMO"), "chain 0 is KAWAI R-100 DEMO: " + lcd(*p));
	tapKey(*p, r100::kStart);
	auto out = run(*p, 3.0);
	check(peak(out) > 0.05f, "and START plays it (peak " + juce::String(juce::Decibels::gainToDecibels(peak(out)), 1) + " dBFS)");
	tapKey(*p, r100::kStop);
	tapKey(*p, r100::kGroup);
	tapKey(*p, r100::kCmd5Up);
	check(lcd(*p).contains("SYSTEM") && lcd(*p).contains("OFF"), "SYSTEM EXCLUSIVE is left OFF, as the erase leaves it: " + lcd(*p));

	// the same memory into an erased unit, sent by the host as one SysEx
	auto q = make();
	q->prepareToPlay(kRate, kBlock);
	run(*q, 0.2);
	for (int k : {r100::kGroup, r100::kGroup, r100::kGroup, r100::kCmd5Up, r100::kInc, r100::kTap})
		tapKey(*q, k);
	check(lcd(*q).contains("DATA DUMP  CH: 1"), "DATA DUMP, channel 1: " + lcd(*q));
	run(*q, 0.1, {{0, juce::MidiMessage::createSysExMessage(dump.data() + 1, int(dump.size()) - 2)}});
	run(*q, double(dump.size()) * 10 / 31250 + 0.5);
	check(lcd(*q).contains("RECEIVED"), "a 14 KB dump from the host goes in whole: " + lcd(*q));
	const auto &ram2 = q->machineForTests().board().ram();
	check(std::equal(ram2.begin() + 0x840, ram2.begin() + 0x9e6, ram.begin() + 0x840), "and leaves the same tables as the factory memory");
}

void testState()
{
	std::printf("state\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	tapKey(*p, r100::kMulti);
	const auto before = lcd(*p);
	p->params().getParameter(R100Processor::kVolumeId)->setValueNotifyingHost(0.37f);
	juce::MemoryBlock state;
	p->getStateInformation(state);
	auto q = make();
	q->setStateInformation(state.getData(), int(state.getSize()));
	q->prepareToPlay(kRate, kBlock);
	run(*q, 0.1);
	check(lcd(*q) == before && led(*q, 1, 4), "a session brings the unit back on the page it was on: " + lcd(*q));
	check(std::abs(q->params().getParameter(R100Processor::kVolumeId)->getValue() - 0.37f) < 1e-6f, "and the controls");
	{ // saved before its first block is over, it is the unit as prepared, not one read while the audio runs
		auto first = make();
		first->prepareToPlay(kRate, kBlock);
		juce::MemoryBlock as, during;
		first->getStateInformation(as);
		std::vector<float> l(kBlock);
		float *out[r100::Machine::kOutputs]{l.data()};
		first->machineForTests().render(out, kBlock);
		first->getStateInformation(during);
		check(during == as, "saved while its first block plays, it is as it was before that");
	}
	{ // a damaged count of cycles isn't taken (the CPU would stand still for minutes), and a damaged count of frames
		// doesn't stay in the unit (its next session would be refused as well)
		auto &m = p->machineForTests();
		std::vector<uint8_t> good, again;
		m.saveState(good);
		const auto after = size_t(r100::Machine::ramIn(good) - good.data()) + r100::kRamSize;
		std::vector<float> l(256);
		float *out[r100::Machine::kOutputs]{l.data()};
		int still = 0, lost = 0;
		for (size_t at = after; at < after + 64; ++at)
			for (const auto &damage : {std::array<uint8_t, 4>{0, 0, 0, 0x80}, std::array<uint8_t, 4>{0xff, 0xff, 0xff, 0xff}}) {
				auto bad = good;
				std::copy(damage.begin(), damage.end(), bad.begin() + std::ptrdiff_t(at));
				m.loadState(bad);
				const auto cycles = m.board().cpu().cycles();
				m.render(out, 256);
				still += m.board().cpu().cycles() == cycles ? 1 : 0;
				m.saveState(again);
				lost += m.loadState(again) ? 0 : 1;
			}
		m.loadState(good);
		check(still == 0 && lost == 0, "damaged counts: the CPU runs on, and its next state loads (" + juce::String(still) + " stand still, " + juce::String(lost) + " don't load)");
	}
	// a state another build wrote (its whole-unit part unreadable) keeps the SRAM, powered on
	auto r = make();
	{
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		auto tree = juce::ValueTree::fromXml(*xml);
		tree.setProperty("unit", juce::var(juce::MemoryBlock(16)), nullptr);
		juce::MemoryBlock s2;
		juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), s2);
		r->setStateInformation(s2.getData(), int(s2.getSize()));
	}
	r->prepareToPlay(kRate, kBlock);
	run(*r, 0.1);
	const bool booting = lcd(*r).contains("KAWAI");
	run(*r, 4.0);
	check(booting && lcd(*r).contains("CALL   PTN 00."), "a state from another build boots with its SRAM: " + lcd(*r));
	for (const bool hasUnit : {false, true}) {
		auto c = make();
		const auto lost = lemus::test::memoryLost(*c, state, hasUnit, [&] { c->machineForTests().board().ram()[0x100] ^= 0xff; });
		check(lost.isEmpty(), juce::String("a state ") + (hasUnit ? "from another build" : "of the SRAM alone") + ", saved again at once, keeps its SRAM" + (lost.isEmpty() ? "" : ": not " + lost));
	}
	// at a DAW's every sample rate (at 176.4 and 192 kHz the resampler counts more in than its position tells: a
	// load took that for damage and cut the sound)
	const auto at = [](double rate) {
		const std::shared_ptr<R100Processor> a(make());
		a->prepareToPlay(rate, kBlock);
		return std::shared_ptr<r100::Machine>(a, &a->machineForTests());
	};
	const auto hit = [](r100::Machine &m) {
		for (int n = 36; n < 44; ++n)
			for (const int b : {0x99, n, 120})
				m.board().midiIn(uint8_t(b));
		m.wake();
	};
	const auto next = [](r100::Machine &m, int n) {
		std::vector<float> l(size_t(n), 0.0f);
		float *out[r100::Machine::kOutputs]{l.data()};
		m.render(out, n);
		return l;
	};
	const auto save = [](r100::Machine &m) {
		std::vector<uint8_t> s;
		m.saveState(s);
		return s;
	};
	for (const bool sounding : {true, false}) {
		const auto lost = lemus::test::goodStatesLost(3.0, sounding, at, hit, next, save);
		check(lost.isEmpty(), juce::String("saved ") + (sounding ? "while it sounds" : "asleep") + " at 44.1 to 192 kHz, it plays on from there" + (lost.isEmpty() ? "" : " (not at " + lost + ")"));
	}
	const auto kick = [](r100::Machine &m) {
		for (const int b : {0x99, 36, 120})
			m.board().midiIn(uint8_t(b));
		m.wake();
	};
	const auto lost = lemus::test::otherRatesLost(8.0, at, kick, next, save);
	check(lost.isEmpty(), "and opened at 48 kHz it plays as one saved there" + (lost.isEmpty() ? juce::String() : " (not from " + lost + ")"));
	const auto slow = lemus::test::otherPlacesLost<r100::Resampler>(r100::Machine::kNativeRate, [](auto &a, auto &b) {
		std::vector<uint8_t> s;
		r100::StateIo out(s);
		a.io(out);
		r100::StateIo in(s.data(), s.size());
		b.io(in);
	});
	check(slow.isEmpty(), "and at its speed from the first sample" + (slow.isEmpty() ? juce::String() : " (not from " + slow + ")"));
}

void testPower()
{
	std::printf("POWER\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	p->setPowered(false);
	const auto off = run(*p, 0.5, {{0, juce::MidiMessage::noteOn(10, 38, juce::uint8(127))}});
	check(peak(off) == 0.0f && !p->display().on, "off: silent, the LCD dark");
	p->setPowered(true);
	run(*p, 0.1);
	const bool booting = lcd(*p).contains("KAWAI");
	run(*p, 4.0);
	check(booting && lcd(*p).contains("CALL   PTN 00."), "on: the power-on screen, then CALL PATTERN: " + lcd(*p));
}

void testOutputs()
{
	std::printf("OUTPUTS 1-8\n");
	auto p = make();
	auto l = p->getBusesLayout();
	check(l.outputBuses.size() == 10, "eight mono outputs and METRONOME's after the stereo pair");
	l.outputBuses.getReference(1) = juce::AudioChannelSet::mono();
	check(p->setBusesLayout(l), "the host can turn OUTPUT 1 on");
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	check(p->outputOn(1) && !p->outputOn(2) && !p->outputOn(R100Processor::kMetroOut), "and the processor sees it");
	const auto ind = run(*p, 0.6, {{0, juce::MidiMessage::noteOn(10, 36, juce::uint8(127))}}, nullptr, 2);
	check(peak(ind) > 0.01f, "BD2 (OUTPUT: BOTH) comes out of OUTPUT 1 too (peak " + juce::String(juce::Decibels::gainToDecibels(peak(ind)), 1) + " dBFS)");
}

// METRONOME's jack: a plug there takes the click out of the stereo mix for the METRONOME output.
void testMetronome()
{
	std::printf("METRONOME\n");
	auto clicks = [](bool cable, bool busOn, float &metro, bool session = false) {
		auto p = make();
		if (busOn) {
			auto l = p->getBusesLayout();
			l.outputBuses.getReference(R100Processor::kMetroOut) = juce::AudioChannelSet::mono();
			check(p->setBusesLayout(l), "the host can turn METRONOME on");
		}
		p->setMetronomeCable(cable);
		if (session) {
			juce::MemoryBlock state;
			p->getStateInformation(state);
			auto q = make();
			q->setStateInformation(state.getData(), int(state.getSize()));
			check(q->metronomeCable() == cable, "a session brings the cable back");
		}
		p->params().getParameter(R100Processor::kMetronomeId)->setValueNotifyingHost(1.0f);
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		// recording an empty pattern: nothing sounds but the click
		tapKey(*p, r100::kCmd2Up);
		tapKey(*p, r100::kStart);
		std::vector<float> main;
		metro = 0;
		juce::AudioBuffer<float> buf(p->getTotalNumOutputChannels(), kBlock);
		juce::MidiBuffer mb;
		for (int i = 0; i < 200; ++i) {
			buf.clear();
			p->processBlock(buf, mb);
			for (int k = 0; k < kBlock; ++k) {
				main.push_back(buf.getSample(0, k));
				if (busOn)
					metro = std::max(metro, std::fabs(buf.getSample(buf.getNumChannels() - 1, k)));
			}
		}
		return peak(main);
	};
	auto db = [](float v) { return juce::String(juce::Decibels::gainToDecibels(v), 1); };
	float m0 = 0, m1 = 0, m2 = 0;
	const float out = clicks(false, true, m0), in = clicks(true, true, m1, true), off = clicks(true, false, m2);
	check(out > 0.02f && m0 == 0.0f, "no cable: the click is in the stereo mix (peak " + db(out) + " dBFS), the METRONOME output silent");
	check(m1 > 0.02f && in < out * 0.2f, "a cable in: it's on the METRONOME output (peak " + db(m1) + " dBFS) and out of the mix (" + db(in) + " dBFS)");
	check(std::fabs(off - in) < 1e-6f, "the same with that output off in the host");
}

// The sound ROM in U24's socket (SERVICE).
void testKits()
{
	std::printf("the sound ROM\n");
	using P = R100Processor;
	auto choose = [](P &p, int kit) {
		auto *k = p.params().getParameter(P::kKitId);
		k->setValueNotifyingHost(k->convertTo0to1(float(kit)));
	};
	const std::vector<std::pair<int, juce::MidiMessage>> hits{{0, juce::MidiMessage::noteOn(10, 36, juce::uint8(127))},
	                                                          {9600, juce::MidiMessage::noteOn(10, 42, juce::uint8(100))},
	                                                          {19200, juce::MidiMessage::noteOn(10, 49, juce::uint8(127))}};
	auto play = [&](P &p) {
		p.prepareToPlay(kRate, kBlock);
		run(p, 0.3);
		return run(p, 1.5, hits);
	};
	const auto stock = play(*make());
	auto none = make();
	choose(*none, P::kElectronic);
	check(!none->hasKit(P::kElectronic) && !none->hasKit(P::kJazz) && play(*none) == stock, "a kit whose ROM isn't there plays the stock one");
	if (g_kab.isEmpty() || g_kac.isEmpty()) {
		std::printf("  (no other kits' ROMs: the rest skipped)\n");
		return;
	}
	auto p = makeWithKits();
	check(play(*p) == stock, "with the ROMs there, the stock one is the same bit for bit");
	for (const auto &[kit, rom, name] : {std::tuple{int(P::kElectronic), &g_kab, "ELECTRONIC"}, std::tuple{int(P::kJazz), &g_kac, "JAZZ"}}) {
		auto q = makeWithKits();
		choose(*q, kit);
		const auto out = play(*q);
		P alone(&g_u18, &g_u16, rom, &g_font);
		check(out != stock && out == play(alone), juce::String(name) + " is a unit with that ROM in the socket, bit for bit (peak " +
		                                              juce::String(juce::Decibels::gainToDecibels(peak(out)), 1) + " dBFS)");
	}

	// every drum of each kit at full velocity, from the factory note map, each rung out before the next
	for (int kit = 0; kit < P::kKits; ++kit) {
		auto q = makeWithKits();
		choose(*q, kit);
		q->prepareToPlay(kRate, kBlock);
		run(*q, 0.3);
		float top = 0;
		int loudest = 0;
		for (int note = 36; note < 60; ++note) {
			const float was = peak(run(*q, 4.0, {{0, juce::MidiMessage::noteOn(10, note, juce::uint8(127))}}));
			if (was > top) {
				top = was;
				loudest = note;
			}
		}
		check(top > 0.1f && top < 1.0f, juce::String(kit == 0 ? "STOCK" : kit == 1 ? "ELECTRONIC" : "JAZZ") + ": its loudest drum (note " + juce::String(loudest) +
		                                    ") peaks at " + juce::String(juce::Decibels::gainToDecibels(top), 1) + " dBFS");
	}

	// changed as the sequencer plays: the unit goes on, and back on STOCK it sounds as it did
	auto a = makeWithKits(), b = makeWithKits();
	for (auto *u : {a.get(), b.get()}) {
		u->prepareToPlay(kRate, kBlock);
		run(*u, 0.3);
		tapKey(*u, r100::kStart);
		run(*u, 0.5);
	}
	choose(*a, P::kJazz);
	run(*a, 1.0);
	run(*b, 1.0);
	check(lcd(*a) == lcd(*b) && led(*a, 1, 4) == led(*b, 1, 4), "changed while it plays, the sequencer goes on: " + lcd(*a));
	choose(*a, P::kStock);
	tapKey(*a, r100::kStop);
	tapKey(*b, r100::kStop);
	run(*a, 3.0);
	run(*b, 3.0);
	check(run(*a, 1.5, hits) == run(*b, 1.5, hits), "and back on STOCK it sounds as before, bit for bit");

	// a session saved on a kit, as a sound plays
	auto s = makeWithKits();
	choose(*s, P::kElectronic);
	s->prepareToPlay(kRate, kBlock);
	run(*s, 0.3);
	run(*s, 0.1, {{0, juce::MidiMessage::noteOn(10, 49, juce::uint8(127))}});
	juce::MemoryBlock state;
	s->getStateInformation(state);
	auto t = makeWithKits();
	t->setStateInformation(state.getData(), int(state.getSize()));
	t->prepareToPlay(kRate, kBlock);
	const auto on = run(*t, 0.5), was = run(*s, 0.5);
	float off = 0;
	for (size_t i = size_t(0.05 * kRate); i < on.size(); ++i)
		off = std::max(off, std::fabs(on[i] - was[i]));
	check(t->kit() == P::kElectronic && peak(was) > 0.01f && off < 0.01f * peak(was), "a session brings the kit back with its crash still sounding (within " +
	                                                                                     juce::String(100.0f * off / peak(was), 2) + " %)");
	auto u = make();
	u->setStateInformation(state.getData(), int(state.getSize()));
	u->prepareToPlay(kRate, kBlock);
	run(*u, 0.1);
	check(u->kit() == P::kElectronic, "and without the ROM the session still has its kit, for when the ROM is there");
}

// SYNC sets the unit's own SYNC (its SYNC command's byte, B8: bit 7 EXT, bit 0 MIDI): on EXT and MIDI,
// off INT.
void testUnitSync()
{
	std::printf("SYNC and the unit's own SYNC\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	const auto unit = [&] { return int(p->machineForTests().board().ram()[0xb8]); };
	const auto sync = [&](bool on) { p->params().getParameter(R100Processor::kSyncId)->setValueNotifyingHost(on ? 1.0f : 0.0f); };
	run(*p, 0.3);
	const int fresh = unit();
	sync(true);
	run(*p, 0.1);
	const int on = unit();
	sync(false);
	run(*p, 0.1);
	check(fresh == 0x01 && on == 0x81 && unit() == 0x01, "HOST puts it on EXT, OFF back on INT");
	{ // (0326: the place in the bar)
		tapKey(*p, r100::kStart);
		std::array<int, 3> at{};
		for (int &a : at)
			run(*p, 0.23), a = p->machineForTests().board().ram()[0x326];
		tapKey(*p, r100::kStop);
		check(at[0] != at[1] && at[1] != at[2], "and START plays then, on its own clock");
	}
	// playing on its own clock: SYNC waits for it to stop
	tapKey(*p, r100::kStart);
	sync(true);
	run(*p, 0.3);
	const bool waits = unit() == 0x01 && led(*p, 2, 2);
	tapKey(*p, r100::kStop);
	run(*p, 0.1);
	check(waits && unit() == 0x81, "turned on while the sequencer plays, once it stops");
	for (const int k : {r100::kGroup, r100::kGroup, r100::kGroup, r100::kCmd6Up})
		tapKey(*p, k);
	check(lcd(*p).contains("EXT "), "and its own SYNC page says so: " + lcd(*p));
	// sessions: SYNC off keeps the unit's own setting; SYNC on puts it on MIDI, whatever was saved
	const auto load = [&](bool withSync, int saved) {
		p->machineForTests().board().ram()[0xb8] = uint8_t(saved);
		run(*p, 0.1);
		juce::MemoryBlock state;
		p->getStateInformation(state);
		auto tree = juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize())));
		tree.getChildWithProperty("id", R100Processor::kSyncId).setProperty("value", withSync ? 1.0f : 0.0f, nullptr);
		juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), state);
		auto q = make();
		q->prepareToPlay(kRate, kBlock);
		q->setStateInformation(state.getData(), int(state.getSize()));
		run(*q, 0.3);
		return int(q->machineForTests().board().ram()[0xb8]);
	};
	sync(false);
	run(*p, 0.1);
	const int off = load(false, 0x81), onToo = load(true, 0x01);
	check(off == 0x81 && onToo == 0x81, "a session with SYNC off keeps the unit's own setting; one with SYNC on puts it on MIDI");
	{ // turned off (automation) between the load and the first block
		sync(true);
		run(*p, 0.1);
		juce::MemoryBlock state;
		p->getStateInformation(state);
		auto q = make();
		q->prepareToPlay(kRate, kBlock);
		q->setStateInformation(state.getData(), int(state.getSize()));
		q->params().getParameter(R100Processor::kSyncId)->setValueNotifyingHost(0.0f);
		run(*q, 0.3);
		const int now = int(q->machineForTests().board().ram()[0xb8]);
		check(unit() == 0x81 && now == 0x01, "one with SYNC on, turned off before the first block: back on INT");
	}
	{ // the session's two copies of the SRAM are the same moment's, not one read while the audio runs
		p->machineForTests().board().ram()[0x1000] ^= 0xff; // (since the last block)
		juce::MemoryBlock state;
		p->getStateInformation(state);
		p->machineForTests().board().ram()[0x1000] ^= 0xff;
		const auto tree = juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize())));
		const auto *ram = tree.getProperty("ram").getBinaryData();
		const auto &live = p->machineForTests().board().ram();
		check(ram != nullptr && ram->getSize() == live.size() && std::memcmp(ram->getData(), live.data(), live.size()) == 0,
		      "a session's SRAM is its unit's, as the last block left it");
	}
}

void testSync()
{
	testUnitSync();
	std::printf("SYNC\n");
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
	auto p = make();
	p->setPlayHead(&head);
	p->params().getParameter(R100Processor::kSyncId)->setValueNotifyingHost(1.0f);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	head.playing = true;
	juce::AudioBuffer<float> buf(p->getTotalNumOutputChannels(), kBlock);
	juce::MidiBuffer mb;
	for (int i = 0; i < 100; ++i) {
		buf.clear();
		p->processBlock(buf, mb);
		head.ppq += head.bpm / 60.0 * kBlock / kRate;
	}
	const bool lit = led(*p, 2, 2);
	head.playing = false;
	run(*p, 0.3);
	const bool out = !led(*p, 2, 2);
	check(lit && out, "the host's Start plays the pattern, its Stop stops it");
	if (g_factory.isEmpty())
		std::printf("  (no R100.syx in the ROM folder: no pattern to play at 500 BPM)\n");
	else { // a clock comes every 5 ms there: the unit gets each of them (6 ms apart it fell further and further behind)
		auto q = makeWithFactory();
		q->setPlayHead(&head);
		q->params().getParameter(R100Processor::kSyncId)->setValueNotifyingHost(1.0f);
		q->prepareToPlay(kRate, kBlock);
		run(*q, 0.3);
		head.bpm = 500;
		head.ppq = 0;
		head.playing = true;
		std::vector<double> level(9600, 0.0); // in ms: 20 bars
		for (size_t at = 0; at < level.size() * 48; at += kBlock) {
			buf.clear();
			mb.clear();
			q->processBlock(buf, mb);
			head.ppq += head.bpm / 60.0 * kBlock / kRate;
			for (size_t i = 0; i < kBlock; ++i)
				level[(at + i) / 48] += std::fabs(buf.getSample(0, int(i)));
		}
		head.playing = false;
		head.bpm = 120;
		q->setPlayHead(nullptr);
		mb.clear();
		int bar = 0; // the pattern's length as it sounds: where it is most like itself, from 400 to 700 ms on
		double most = 0;
		for (int by = 400; by <= 700; ++by) {
			double alike = 0, a = 0, b = 0;
			for (size_t i = 2000; i + size_t(by) < level.size(); ++i) {
				const double x = level[i], y = level[i + size_t(by)];
				alike += x * y, a += x * x, b += y * y;
			}
			if (alike > most * std::sqrt(a * b))
				most = alike / std::sqrt(a * b), bar = by;
		}
		check(std::abs(bar - 480) <= 3, "at 500 BPM it keeps up: a bar every " + juce::String(bar) + " ms");
	}
	{ // a session saved with SYNC on while the unit played on its own clock (SYNC was still waiting for its Stop)
		auto own = make();
		own->prepareToPlay(kRate, kBlock);
		run(*own, 0.3);
		tapKey(*own, r100::kStart);
		own->params().getParameter(R100Processor::kSyncId)->setValueNotifyingHost(1.0f);
		run(*own, 0.3);
		const bool was = led(*own, 2, 2) && own->machineForTests().board().ram()[0xb8] == 0x01;
		juce::MemoryBlock state;
		own->getStateInformation(state);
		auto q = make();
		q->setPlayHead(&head);
		q->prepareToPlay(kRate, kBlock);
		q->setStateInformation(state.getData(), int(state.getSize()));
		run(*q, 0.3);
		const bool stopped = !led(*q, 2, 2) && q->machineForTests().board().ram()[0xb8] == 0x81;
		head.playing = true;
		head.ppq = 0;
		for (int i = 0; i < 100; ++i) {
			buf.clear();
			q->processBlock(buf, mb);
			head.ppq += head.bpm / 60.0 * kBlock / kRate;
		}
		const bool plays = led(*q, 2, 2);
		juce::MemoryBlock synced;
		q->getStateInformation(synced);
		head.playing = false;
		run(*q, 0.3);
		check(was && stopped && plays && !led(*q, 2, 2), "a session saved playing on its own clock with SYNC on stops as it loads, then plays and stops with the host");
		q->setPlayHead(nullptr);
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
		auto app = make();
		app->prepareToPlay(kRate, kBlock);
		app->setStateInformation(synced.getData(), int(synced.getSize()));
		run(*app, 0.5);
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
		check(!led(*app, 2, 2) && app->machineForTests().board().ram()[0xb8] == 0x01, "standalone: one saved while the DAW played stops, back on its own clock");
	}
}

// The standalone app: no SYNC pill (the app has no transport for it), a state from a DAW with SYNC
// on loads with it off, the bar's other pills still click right, and MIDI
// clock from the app's MIDI input runs the sequencer. In a DAW, SYNC is there and works.
void testStandalone()
{
	using V = r100::HardwareView;
	using lemus::panel::Bar;
	std::printf("The standalone app: no SYNC: HOST\n");
	const float syncX = Bar::kLeft + Bar::kSyncList / 2, rearX = Bar::kLeft + Bar::kSyncList + Bar::kGap + Bar::kRear / 2;
	juce::MemoryBlock synced; // a state saved in a DAW with SYNC on
	{
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<R100Editor *>(ed.get())->viewForTests();
		const float y = float(v.panelHeight()) + float(V::kBarHeight) / 2;
		check(!R100Processor::standaloneApp(), "in a DAW: not the app");
		lemus::test::pickSync(v, {syncX, y}, "HOST");
		v.timerCallbackForTests();
		check(p->synced(), "in a DAW: SYNC, the bar's first pill, goes to HOST and stays there");
		p->getStateInformation(synced);
		lemus::test::syncListChecks(*p, v, {syncX, y}, {"OFF", "HOST", "PATTERN"}, check);
		v.clickBarForTests({rearX, y});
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
		check(R100Processor::standaloneApp() && !p->synced(), "standalone: a state from a DAW with SYNC on loads with it off, there is no transport to follow");
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<R100Editor *>(ed.get())->viewForTests();
		const float y = float(v.panelHeight()) + float(V::kBarHeight) / 2;
		v.timerCallbackForTests();
		check(!p->synced(), "standalone: and it stays off with the panel open");
		lemus::test::syncListChecks(*p, v, {syncX, y}, {"OFF", "PATTERN"}, check);
		v.clickBarForTests({Bar::kLeft + Bar::kSyncList + Bar::kGap / 2, y});
		check(!v.rearShown() && !p->synced() && !p->patterns(), "standalone: a click between the bar's pills does nothing");
		v.clickBarForTests({rearX, y});
		check(v.rearShown(), "standalone: REAR is the pill after SYNC");
		v.clickBarForTests(v.servicePillForTests().getCentre());
		check(!v.rearShown() && v.servicePillForTests().getX() > rearX, "standalone: SERVICE comes after it");
		v.show(V::View::Front);
		// MIDI clock on the app's MIDI input, 120 BPM: Start and a second of clocks, then Stop
		std::vector<std::pair<int, juce::MidiMessage>> clock{{0, juce::MidiMessage::midiStart()}};
		for (int at = 1000; at < int(kRate); at += 1000)
			clock.push_back({at, juce::MidiMessage::midiClock()});
		run(*p, 1.0, clock);
		const bool lit = led(*p, 2, 2);
		run(*p, 0.3, {{0, juce::MidiMessage::midiStop()}});
		const bool out = !led(*p, 2, 2);
		check(lit && out, "standalone: MIDI Start and clock from the MIDI input play the pattern, Stop stops it");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
}

// SYNC: PATTERN (host/PatternNotes.h, core/patternplayer.h): an R-100 for the shared checks (tests/patterns.h). As a sound starts
// the firmware's own pointer (4B) is at the event's fourth byte: that tells whose step it is.
using lemus::test::PatternLab;
using lemus::test::PatternStep;
constexpr int kDirectory = 0x840, kFirstPattern = 0x9e8, kPatternsEnd = 0x9e6;
void setSwitch(R100Processor &p, const char *id, bool on) { p.params().getParameter(id)->setValueNotifyingHost(on ? 1.0f : 0.0f); }
uint8_t &ramAt(R100Processor &p, int a) { return p.machineForTests().board().ram()[size_t(a)]; }
void setWord(R100Processor &p, int a, int v)
{
	ramAt(p, a) = uint8_t(v);
	ramAt(p, a + 1) = uint8_t(v >> 8);
}
// A pattern of so many 16ths, a sound on each of `on` of them: written at `at`, which moves on. Each one's address goes to `told`.
void writePattern(R100Processor &p, int number, int &at, int length, const std::vector<std::pair<int, int>> &on, const std::function<void(int)> &told = {})
{
	const auto put = [&](int v) { ramAt(p, at++) = uint8_t(v); };
	const int ticks = 12 * length;
	setWord(p, kDirectory + 2 * number, at);
	for (const int v : {number, 1, length, 16, ticks % 192, ticks / 192, 0x10, 0})
		put(v);
	for (const auto &[step, sound] : on) {
		if (told)
			told(at);
		for (const int v : {12 * step, 100, sound, 0x88})
			put(v);
	}
	put(ticks % 192 ? 0xc2 : 0xc3);
	put(0xc4);
	setWord(p, kPatternsEnd, at);
}
lemus::test::PatternUnit patternUnit()
{
	auto owned = make();
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	p->setRateAndBufferSizeDetails(PatternLab::kRate, 512);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 0.2);
	std::map<int, int> notes; // of the steps, by address
	std::mt19937 rnd(3);
	int at = kFirstPattern;
	unit.tunes.resize(r100::PatternPlayer::kPatterns);
	for (int k = 0; k < r100::PatternPlayer::kPatterns; ++k) {
		const int length = 3 + int(rnd() % 14);
		std::vector<std::pair<int, int>> on;
		for (int s = 0; s < length; ++s)
			on.push_back({s, int(rnd() % 24)});
		auto &tune = unit.tunes[size_t(k)];
		writePattern(*p, k, at, length, on, [&](int a) {
			tune.push_back(1 + k * 16 + int(tune.size()));
			notes[a] = tune.back();
		});
	}
	setSwitch(*p, R100Processor::kPatternsId, true);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 0.5);
	unit.p = std::move(owned);
	unit.group = r100::PatternPlayer::kPatterns;
	unit.late = r100::PatternPlayer::late(PatternLab::kRate) / PatternLab::kRate;
	unit.behind = 0.0085; // (the firmware looks for a clock every 5 ms)
	unit.cut = 0.050;
	unit.ready = 0.5;
	unit.whole = true;
	unit.runs = [p] { return r100::PatternPlayer::running(p->machineForTests().board()); };
	unit.keys = {[p](bool down) { p->setKey(r100::kStart, down); }, [p](bool down) { p->setKey(r100::kStop, down); }};
	unit.steps = [p, notes, was = p->machineForTests().board().pcm().starts()](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		auto &m = p->machineForTests();
		if (std::exchange(was, m.board().pcm().starts()) == m.board().pcm().starts())
			return;
		const int here = ramAt(*p, 0x4b) | ramAt(*p, 0x4c) << 8;
		for (const int a : {here - 3, here - 4})
			if (const auto it = notes.find(a); it != notes.end())
				return tell(n + int(m.latencySamples()), it->second);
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
	using r100::PatternPlayer;
	const auto unitOf = [](PatternLab &lab) -> R100Processor & { return static_cast<R100Processor &>(*lab.unit.p); };
	const auto memory = [&](PatternLab &lab) { // the patterns, songs and chains (a recording works past their end)
		const auto &ram = unitOf(lab).machineForTests().board().ram();
		return std::vector<uint8_t>(ram.begin() + kDirectory, ram.begin() + (ram[kPatternsEnd] | ram[kPatternsEnd + 1] << 8));
	};
	const auto midiSync = [&](PatternLab &lab) { return unitOf(lab).machineForTests().board().midiSync(); };
	const auto plays = [&](PatternLab &lab, int pattern) { // a note plays its pattern, on time from the first step
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		return lab.same(lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0), want) && !lab.unit.runs();
	};
	const auto playsFrom = [&](PatternLab &lab, int pattern) { // the panel at another page: its first step comes as soon as it is back, the rest on time
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		auto came = lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0);
		const bool first = !came.empty() && came[0].note == want[0].note && came[0].t > 0.1 && came[0].t < 0.1 + 0.050;
		if (!first)
			std::printf("      the first step at %.1f ms\n", came.empty() ? -1.0 : came[0].t * 1000);
		else
			came.erase(came.begin()), want.erase(want.begin());
		return first && lab.same(came, want) && !lab.unit.runs();
	};
	const auto press = [&](PatternLab &lab, const std::vector<int> &keys) { // the last while the others are held
		for (const int key : keys)
			unitOf(lab).setKey(key, true), lab.run({}, 0.06);
		for (const int key : keys)
			unitOf(lab).setKey(key, false);
		return lab.run({}, 0.1);
	};
	const auto keysDown = [&](PatternLab &lab) {
		int down = 0;
		for (int key = 0; key < r100::kKeyCount; ++key)
			down += unitOf(lab).machineForTests().board().key(key) ? 1 : 0;
		return down;
	};
	{
		// Whatever the panel is at, a session saved in it too: a note plays, and nothing stored changes.
		struct Mode {
			const char *name;
			std::vector<std::vector<int>> keys; // (each a list of presses)
			int there;                          // CB and CC, the page; and bit 16 it runs
		};
		using namespace r100;
		const Mode modes[] = {{"CALL PATTERN", {}, 0},
		                      {"a pattern's first digit", {{kNum1}}, 0},
		                      {"a pattern running on its own clock", {{kNum1}, {kNum2}, {kStart}}, 0x10020},
		                      {"MULTI", {{kMulti}}, 0},
		                      {"TEMPO", {{kTempo}}, 0},
		                      {"a real-time recording", {{kNum9}, {kNum9}, {kCmd2Down}, {kStart}}, 0x10160}, // (99: the last in the memory, so the others stay where they are)
		                      {"a step recording", {{kNum9}, {kNum9}, {kCmd3Down}, {kStart}}, 0x10250},
		                      {"a song", {{kGroup}}, 0x0800},
		                      {"a song running", {{kGroup}, {kStart}}, -1},
		                      {"a chain", {{kGroup}, {kGroup}}, 0x1000},
		                      {"the function pages", {{kGroup}, {kGroup}, {kGroup}}, 0x1800},
		                      {"the unit's own SYNC", {{kGroup}, {kGroup}, {kGroup}, {kCmd6Up}}, -1}};
		for (const auto &mode : modes) {
			PatternLab lab(makeUnit()), opened(makeUnit());
			auto &p = unitOf(lab);
			const auto was = memory(lab);
			setSwitch(p, R100Processor::kPatternsId, false);
			lab.run({}, 0.4);
			for (const auto &keys : mode.keys)
				press(lab, keys);
			const int at = ramAt(p, 0xcb) << 8 | ramAt(p, 0xcc) | (lab.unit.runs() ? 0x10000 : 0);
			const bool there = mode.there < 0 ? at != 0 : at == mode.there;
			setSwitch(p, R100Processor::kPatternsId, true);
			juce::MemoryBlock saved;
			p.getStateInformation(saved);
			setSwitch(unitOf(opened), R100Processor::kPatternsId, false);
			opened.run({}, 0.1);
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			bool ok = there && opened.unit.p->getLatencySamples() == p.getLatencySamples();
			for (auto *l : {&lab, &opened}) {
				l->run({}, 2.0); // (a song's end stays up for 1.5 s)
				const bool then = plays(*l, 20) && plays(*l, 7), kept = memory(*l) == was;
				if (!ok || !then || !kept)
					std::printf("      %s: at %05x (%d), then %d, kept %d\n", l == &lab ? "itself" : "opened", unsigned(at), there, then, kept);
				ok = ok && then && kept;
			}
			say(ok, "PATTERN from " + juce::String(mode.name) + ", and a session saved in it: notes play their patterns, and nothing stored changes");
		}
	}
	{
		// A session saved at any moment as a note plays: nothing goes on, no key stays down, and nothing stored changes.
		bool ok = true;
		int hands = 0;
		for (int k = 0; k < 36; ++k) {
			PatternLab lab(makeUnit()), opened(makeUnit());
			const auto was = memory(lab);
			lab.run({{0.1, 24 + 11 + k, true}}, 0.1 + 0.002 * (k + 1));
			juce::MemoryBlock saved;
			lab.unit.p->getStateInformation(saved);
			hands += keysDown(lab);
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
		say(ok && hands > 2, "a session saved as a note plays (" + juce::String(hands) + " times with a key down for it) opens silent, no key down, and nothing stored changes");
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		for (const bool host : {true, false}) {
			lab.run({{0.0, 24 + 11, true}}, 0.45);
			setSwitch(p, R100Processor::kSyncId, host);
			setSwitch(p, R100Processor::kPatternsId, false);
			lab.playing = [](double) { return false; }; // (HOST would start it again at the next bar)
			lab.run({}, 0.4);
			const bool stopped = !lab.unit.runs() && p.display().pattern < 0;
			lab.playing = [](double) { return true; };
			if (!host)
				press(lab, {r100::kStart});
			const auto runs = lab.run({}, 4.0);
			say(stopped && midiSync(lab) == host && lab.unit.runs() && runs.size() > 12, host ? "SYNC from PATTERN to HOST under a held key: stopped, and it plays the pattern with the DAW"
			                                                                              : "SYNC from PATTERN to OFF under a held key: stopped, on its own clock, and START plays the pattern");
			setSwitch(p, R100Processor::kPatternsId, true);
			setSwitch(p, R100Processor::kSyncId, false);
			lab.run({}, 0.4);
			check(!lab.unit.runs() && midiSync(lab) && plays(lab, 17), "and back on PATTERN it is silent until the next note plays");
		}
		// The panel's keys between notes. A note takes over from all of them.
		press(lab, {r100::kGroup});
		check(ramAt(p, 0xcb) == 8 && playsFrom(lab, 33), "GROUP SELECT between notes, and the next one plays all the same");
		p.setKey(r100::kTap, true); // held through a note: as if it weren't
		lab.run({}, 0.1);
		check(plays(lab, 5), "a key held as a note comes doesn't get in its way");
		p.setKey(r100::kTap, false);
		lab.run({}, 0.3);
		check(plays(lab, 6), "nor once it is let go");
		p.setKey(R100Processor::kPadBase, true, 1.0f);
		const float pad = peak(run(p, 0.3));
		p.setKey(R100Processor::kPadBase, false);
		check(pad > 0.003f, "and between notes the pads play");
	}
	{
		// A pattern with nothing stored is silent, with nothing before it and as the next one under a held key; the note after it plays.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		int end = ramAt(p, kPatternsEnd) | ramAt(p, kPatternsEnd + 1) << 8;
		writePattern(p, 8, end, 16, {});
		const auto one = lab.run({{0.1, 24 + 8, true}, {0.6, 24 + 8, false}}, 0.9);
		std::vector<PatternStep> want;
		const int length = int(lab.unit.tunes[2].size());
		lab.plays(want, 2, 0.1, length);
		const bool ends = lab.same(lab.run({{0.1, 24 + 2, true}, {0.1 + step, 24 + 8, true}, {0.2 + step, 24 + 2, false}, {0.1 + (length + 4) * step, 24 + 8, false}}, 0.5 + (length + 4) * step), want);
		check(one.empty() && ends && plays(lab, 9), "a pattern without sounds is silent, by itself and after another, and the next note plays");
	}
	{
		// A unit with its memory erased, as one comes without Kawai's factory settings.
		const auto fresh = make();
		setSwitch(*fresh, R100Processor::kPatternsId, true);
		fresh->prepareToPlay(kRate, kBlock);
		run(*fresh, 0.5);
		const auto stored = [&] {
			const auto &ram = fresh->machineForTests().board().ram();
			return std::vector<uint8_t>(ram.begin() + kDirectory, ram.end());
		};
		const auto was = stored();
		bool ok = true;
		for (const int n : {24, 24 + 37, 24 + 99}) {
			ok = ok && peak(run(*fresh, 3.0, {{0, juce::MidiMessage::noteOn(1, n, juce::uint8(100))}})) == 0.0f;
			run(*fresh, 0.3, {{0, juce::MidiMessage::noteOff(1, n)}});
			ok = ok && !PatternPlayer::running(fresh->machineForTests().board()) && ramAt(*fresh, 0xba) == n - 24;
		}
		check(ok && stored() == was, "with nothing stored a note is silent, and nothing hangs or changes");
	}
	{
		// Notes don't play the sounds, and POWER off and on under held keys leaves it silent until the next note.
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
		setSwitch(p, R100Processor::kPatternsId, false);
		lab.run({}, 0.2);
		p.setPowered(true);
		lab.run({}, 4.0);
		press(lab, {r100::kStart});
		const auto own = lab.run({}, 2.0);
		check(!midiSync(lab) && lab.unit.runs() && own.size() > 3, "SYNC to OFF with POWER off: on its own clock once it is back");
	}
	{
		// The sound itself: a pattern of one BD 1 a quarter comes out on the DAW's grid, as with HOST.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		int at = kFirstPattern;
		writePattern(p, 0, at, 4, {{0, 0}});
		std::vector<float> right;
		auto heard = run(p, 3.0, {{int(0.5 * kRate), juce::MidiMessage::noteOn(1, 24, uint8_t(100))}, {int(2.4 * kRate), juce::MidiMessage::noteOff(1, 24)}}, &right);
		const float top = std::max(peak(heard), peak(right));
		std::vector<double> onsets;
		for (size_t i = 0; i < heard.size(); ++i)
			if (std::max(std::fabs(heard[i]), std::fabs(right[i])) > 0.1f * top && (onsets.empty() || double(i) / kRate - onsets.back() > 0.3))
				onsets.push_back(double(i) / kRate);
		const double latency = p.getLatencySamples() / kRate;
		bool ok = onsets.size() == 4 && top > 0.003f;
		for (size_t k = 0; k < onsets.size(); ++k) {
			const double off = onsets[k] - latency - 0.5 - double(k) * 60 / PatternLab::kBpm;
			std::printf("%s%.1f", k == 0 ? "      off by, in ms: " : ", ", off * 1000);
			ok = ok && off > -0.001 && off < 0.010;
		}
		std::printf("\n");
		check(ok, "a pattern's sounds come out on time, the latency taken off");
		run(p, 6.0);
		check(p.asleep() && peak(run(p, 0.5)) == 0.0f, "and once they have died away it sleeps, its output exact zeros");
	}
	{
		// Anything at all: notes, the panel, POWER, SYNC, the DAW and its tempo. Afterwards it stops, and a note plays.
		PatternLab lab(makeUnit());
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
				p.setKey(r100::kCmd1Down + rng.nextInt(r100::kKeyCount - r100::kCmd1Down), rng.nextBool());
			if (one(20))
				p.setKey(R100Processor::kPadBase + rng.nextInt(8), rng.nextBool(), rng.nextFloat());
			if (one(200))
				setSwitch(p, one(2) ? R100Processor::kPatternsId : R100Processor::kSyncId, rng.nextInt(4) > 0);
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
		for (int key = r100::kCmd1Down; key < r100::kKeyCount; ++key)
			p.setKey(key, false);
		for (int pad = 0; pad < 8; ++pad)
			p.setKey(R100Processor::kPadBase + pad, false);
		setSwitch(p, R100Processor::kSyncId, false);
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
		setSwitch(p, R100Processor::kPatternsId, true);
		quiet(4.0, {juce::MidiMessage::allNotesOff(1)});
		const bool stopped = !lab.unit.runs();
		const auto on = quiet(0.5, {juce::MidiMessage::noteOn(1, 24 + 42, juce::uint8(100))});
		const bool ran = lab.unit.runs();
		const auto off = quiet(0.5, {juce::MidiMessage::noteOff(1, 24 + 42)});
		if (!(ok && stopped && ran && on.pattern == 42 && !lab.unit.runs() && off.pattern < 0))
			std::printf("      finite %d, stopped %d, ran %d as %d, at %02x %02x\n", ok, stopped, ran, on.pattern, unsigned(ramAt(p, 0xcb)), unsigned(ramAt(p, 0xcc)));
		check(ok && stopped && ran && on.pattern == 42 && !lab.unit.runs() && off.pattern < 0, "8000 blocks of anything at all: afterwards it stops, and a note plays its pattern");
		p.setPlayHead(nullptr);
	}
}

void testStress()
{
	std::printf("random settings, long run\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	std::mt19937 rng(1);
	std::uniform_int_distribution<int> note(35, 81), vel(1, 127), key(r100::kCmd1Down, r100::kKeyCount - 1);
	bool finite = true;
	float pk = 0;
	for (int s = 0; s < 30; ++s) {
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		for (int i = 0; i < 40; ++i)
			ev.push_back({int(i * kRate / 40), juce::MidiMessage::noteOn(10, note(rng), juce::uint8(vel(rng)))});
		p->params().getParameter(R100Processor::kVolumeId)->setValueNotifyingHost(float(rng() % 100) / 99.0f);
		p->params().getParameter(R100Processor::kMetronomeId)->setValueNotifyingHost(float(rng() % 100) / 99.0f);
		const auto out = run(*p, 1.0, ev);
		for (const float x : out)
			finite = finite && std::isfinite(x);
		pk = std::max(pk, peak(out));
		if (s % 5 == 4) {
			const int k = key(rng);
			tapKey(*p, k == r100::kErase ? r100::kStop : k);
		}
	}
	check(finite, "30 s of random notes and keys: the output stays finite");
	// the level standard puts one loud voice near -6 dBFS, so dense playing may pass 0 dBFS (RULES.md);
	// the bound is the circuit's: U6's rails through the 10K/10K divider, with a margin for C48
	const float bound = float(r100::Analog::kRail / 2 * 1.1 / r100::Machine::kVoltsFullScale);
	check(pk <= bound, "and within the mix stage's swing (peak " + juce::String(juce::Decibels::gainToDecibels(pk), 1) + " dBFS, bound " +
	                       juce::String(juce::Decibels::gainToDecibels(bound), 1) + ")");
	for (const bool asleep : {false, true}) { // a damaged session: loaded or refused, and only numbers come out (tests/damaged.h)
		const auto q = make();
		q->prepareToPlay(kRate, kBlock);
		auto &unit = q->machineForTests();
		std::vector<std::pair<int, juce::MidiMessage>> hits;
		for (int n = 36; n < 44; ++n)
			hits.push_back({0, juce::MidiMessage::noteOn(10, n, juce::uint8(120))});
		run(*q, asleep ? 8.0 : 0.1, hits);
		std::vector<uint8_t> good;
		unit.saveState(good);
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

// MIDI OUT (common_gotchas.md, "A long SysEx lost at MIDI OUT"). The unit's biggest message is its
// ALL DATA DUMP, one SysEx (docs/firmware.md), about 29 KB for a full memory. Here it sends Kawai's
// factory memory from the panel (SYSTEM EXCLUSIVE ON, DATA DUMP, TAP/ENTER for READY and again to
// send), and the host gets it whole, with nothing else.
void testMidiOut()
{
	{
		auto p = make();
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { p->midiOutBytes(b, n, m); }, R100Processor::kMaxSysex);
	}
	if (g_factory.isEmpty()) {
		std::printf("  (no R100.syx in the ROM folder: the unit's own dump skipped)\n");
		return;
	}
	auto p = makeWithFactory();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	for (int k : {r100::kGroup, r100::kGroup, r100::kGroup, r100::kCmd5Up, r100::kInc, r100::kTap})
		tapKey(*p, k);
	tapKey(*p, r100::kTap);
	check(lcd(*p).contains("READY"), "DATA DUMP, TAP/ENTER: " + lcd(*p));
	MidiEvents out;
	auto pump = [&](double seconds) {
		juce::AudioBuffer<float> b(p->getTotalNumOutputChannels(), kBlock);
		for (int n = 0; n < int(seconds * kRate); n += kBlock) {
			juce::MidiBuffer mb;
			p->processBlock(b, mb);
			for (const auto m : mb)
				out.emplace_back(m.data, m.data + m.numBytes);
		}
	};
	p->setKey(r100::kTap, true);
	pump(0.06);
	p->setKey(r100::kTap, false);
	pump(6.0);
	const std::vector<uint8_t> head = {0xf0, 0x40, 0x00, 0x21, 0x02, 0x01};
	const bool one = out.size() == 1 && out[0].size() > 4096 && std::equal(head.begin(), head.end(), out[0].begin()) && out[0].back() == 0xf7 &&
	                 std::all_of(out[0].begin() + 1, out[0].end() - 1, [](uint8_t b) { return b < 0x80; });
	const std::vector<uint8_t> file(static_cast<const uint8_t *>(g_factory.getData()), static_cast<const uint8_t *>(g_factory.getData()) + g_factory.getSize());
	const auto factory = r100::Machine::factoryDump(file);
	std::printf("  the dump: %zu events, the first %zu bytes; the factory memory as Kawai's file mended, %zu\n", out.size(),
	            out.empty() ? size_t(0) : out[0].size(), factory.size());
	check(one, "its ALL DATA DUMP reaches the host as one SysEx, F0 40 0n 21 02 01 to F7, with nothing else");
	check(!out.empty() && out[0] == factory, "every byte: the same as the factory memory it holds, Kawai's file mended");
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const char *env = std::getenv("R100_ROMS");
	const juce::File dir = juce::File(env != nullptr ? juce::String(env) : juce::String(R100_ROMS)).getChildFile("r100");
	if (!dir.getChildFile("kawai_6p13c.u18").loadFileAsData(g_u18) || !dir.getChildFile("kawai_6p14c.u16").loadFileAsData(g_u16) ||
	    !dir.getChildFile("kawai_mn234001kaa.u20").loadFileAsData(g_u20) || !dir.getChildFile("hd44780_a00.bin").loadFileAsData(g_font)) {
		std::printf("No ROMs in %s\n", dir.getFullPathName().toRawUTF8());
		return 2;
	}
	dir.getChildFile("other-kits/r50e-kab.bin").loadFileAsData(g_kab);
	dir.getChildFile("other-kits/r50-kac.bin").loadFileAsData(g_kac);
	dir.getChildFile("R100.syx").loadFileAsData(g_factory);
	if (argc > 1 && std::strcmp(argv[1], "--patterns") == 0) {
		testPatterns();
		std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
		return g_failures == 0 ? 0 : 1;
	}
	testLcdWrap();
	testTypedText();
	testBoot();
	testPanel();
	testSleep();
	testState();
	testFactoryMemory();
	testMidiOut();
	testPower();
	testOutputs();
	testMetronome();
	testKits();
	testSync();
	testStandalone();
	testPatterns();
	testStress();
	if (argc > 1 && std::strcmp(argv[1], "--panel") == 0) {
		std::printf("Panel\n");
		auto p = makeWithKits(std::getenv("R100_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork());
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		if (std::getenv("R100_SNAPSHOT_STOPPED") == nullptr) // the website's pictures: as a new instance starts
			tapKey(*p, r100::kStart);
		run(*p, 0.2);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		check(ed != nullptr && ed->getWidth() > 0, "the editor opens");
		if (argc > 3 && std::strcmp(argv[2], "--snapshot") == 0 && ed != nullptr) {
			auto &v = static_cast<R100Editor *>(ed.get())->viewForTests();
			v.timerCallbackForTests();
			const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]));
			out.createDirectory();
			auto shot = [&](const juce::String &name, float scale = 1.0f) {
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile("r100-" + name));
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
			v.showHelpForTests(true);
			shot("keys.png");
			v.showHelpForTests(false);
			using View = r100::HardwareView::View;
			using P = R100Processor;
			auto outputs = [&](P &proc, std::initializer_list<int> on) {
				auto l = proc.getBusesLayout();
				for (int b = 1; b < l.outputBuses.size(); ++b)
					l.outputBuses.getReference(b) = std::find(on.begin(), on.end(), b) != on.end() ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::disabled();
				proc.releaseResources();
				const bool ok = proc.setBusesLayout(l);
				proc.prepareToPlay(kRate, kBlock);
				return ok;
			};
			// REAR: as it comes, then the METRONOME cable (its output off, then on), some outputs, all
			v.show(View::Rear);
			shot("rear.png");
			shot("rear-2x.png", 2.0f);
			const auto metro = v.jackForTests("METRO.");
			v.clickRearForTests(metro);
			check(p->metronomeCable(), "a click on METRO. plugs a cable in");
			check(outputs(*p, {1, 4}), "OUTPUTS 1 and 4 on");
			v.timerCallbackForTests();
			v.hoverForTests(metro);
			shot("rear-metro-off.png");
			v.hoverForTests(v.jackForTests("3"));
			shot("rear-out3.png");
			v.hoverForTests({});
			check(outputs(*p, {1, 2, 3, 4, 5, 6, 7, 8, 9}), "every output on");
			v.timerCallbackForTests();
			shot("rear-all.png");
			shot("rear-all-2x.png", 2.0f);
			v.clickRearForTests(v.jackForTests("3"));
			check(p->metronomeCable() && p->outputOn(3) && p->powered(), "a click on an OUTPUT jack does nothing");
			v.clickRearForTests(metro);
			check(!p->metronomeCable(), "a second click on METRO. pulls it out");
			outputs(*p, {});

			// SERVICE: the board, its sound ROM
			v.clickBarForTests(v.servicePillForTests().getCentre());
			shot("service.png");
			shot("service-2x.png", 2.0f);
			v.hoverForTests(v.u24ForTests());
			shot("service-u24.png");
			v.clickRomForTests(v.u24ForTests());
			check(p->kit() == (g_kab.isEmpty() ? P::kJazz : P::kElectronic) || (g_kab.isEmpty() && g_kac.isEmpty()), "a click on U24 fits the next ROM there is");
			v.clickRomForTests(v.romForTests(P::kJazz));
			check(p->kit() == P::kJazz || g_kac.isEmpty(), "a click on one under the board fits that one");
			v.timerCallbackForTests();
			v.hoverForTests(v.romForTests(P::kStock));
			shot("service-jazz.png");
			v.hoverForTests({});
			v.zoomForTests(3.0f, v.u24ForTests());
			shot("service-zoom.png");
			shot("service-zoom-2x.png", 2.0f);
			v.zoomForTests(0.01f, {});
			v.clickRomForTests(v.romForTests(P::kStock));
			check(p->kit() == P::kStock, "and the stock one again");
			{
				auto bare = make();
				bare->prepareToPlay(kRate, kBlock);
				run(*bare, 0.3);
				std::unique_ptr<juce::AudioProcessorEditor> ed2(bare->createEditor());
				auto &w = static_cast<R100Editor *>(ed2.get())->viewForTests();
				w.show(View::Service);
				w.clickRomForTests(w.u24ForTests());
				w.clickRomForTests(w.romForTests(P::kJazz));
				check(bare->kit() == P::kStock, "with no other ROM there, neither click changes it");
				auto *k = bare->params().getParameter(P::kKitId);
				k->setValueNotifyingHost(k->convertTo0to1(float(P::kJazz)));
				w.timerCallbackForTests();
				w.hoverForTests(w.romForTests(P::kJazz));
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile("r100-service-missing.png"));
				os.setPosition(0);
				os.truncate();
				png.writeImageToStream(w.createComponentSnapshot(w.getLocalBounds(), true, 1.0f), os);
			}
			{ // SYNC on PATTERN, a note held
				auto n = makeWithKits(std::getenv("R100_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork());
				setSwitch(*n, P::kPatternsId, true);
				n->prepareToPlay(kRate, kBlock);
				run(*n, 0.5);
				run(*n, 0.3, {{0, juce::MidiMessage::noteOn(1, 24 + 7, juce::uint8(100))}});
				std::unique_ptr<juce::AudioProcessorEditor> ne(n->createEditor());
				auto &nv = static_cast<R100Editor *>(ne.get())->viewForTests();
				nv.timerCallbackForTests();
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile("r100-pattern.png"));
				os.setPosition(0);
				os.truncate();
				png.writeImageToStream(nv.createComponentSnapshot(nv.getLocalBounds(), true, 1.0f), os);
			}
			{ // as the standalone app shows it, after a state from a DAW with SYNC on
				juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
				auto a = makeWithKits(std::getenv("R100_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork());
				a->prepareToPlay(kRate, kBlock);
				a->params().getParameter(R100Processor::kSyncId)->setValueNotifyingHost(1.0f);
				juce::MemoryBlock b; // a state from a DAW with SYNC on, loaded in the app
				a->getStateInformation(b);
				a->setStateInformation(b.getData(), int(b.getSize()));
				run(*a, 0.3);
				std::unique_ptr<juce::AudioProcessorEditor> ae(a->createEditor());
				auto &av = static_cast<R100Editor *>(ae.get())->viewForTests();
				av.timerCallbackForTests();
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile("r100-standalone.png"));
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
