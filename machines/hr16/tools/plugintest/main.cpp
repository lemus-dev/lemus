// hr16plugintest: the processor headless, both models. MIDI plays the drums (the firmware's note
// map), the panel's pads and keys reach the firmware, sleep (exact zeros, a hit after it sounding the
// same), POWER, state round trip (the whole unit), OUT 2, SYNC (the host's transport runs the
// sequencer), a long SysEx, random settings and long runs.
//   hr16plugintest [--panel [--snapshot DIR [--scale S]...]]
// The ROMs come from the private folder (HR16_ROMS, set by machine.cmake) or $HR16_ROMS.
// The panel draws the private artwork; HR16_NO_ARTWORK=1 leaves its places blank (shots for the site).
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "tests/damaged.h"

#include <cstdlib>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>
#include <cstring>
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
	juce::MemoryBlock program, u16, u15, font;
};
Roms g_hr16, g_hr16b;
constexpr double kRate = 48000;
constexpr int kBlock = 480;

std::unique_ptr<Hr16Processor> make(hr16::Model m, lemus::Artwork artwork = {})
{
	const auto &r = m == hr16::Model::Hr16b ? g_hr16b : g_hr16;
	return std::make_unique<Hr16Processor>(m, &r.program, &r.u16, &r.u15, &r.font, std::move(artwork));
}

// The artwork places' files from the private folder (../private/hr16/artwork/<model>/<place>.svg
// or .png), for snapshots.
lemus::Artwork privateArtwork(hr16::Model m)
{
	const lemus::ArtworkSpec spec{m == hr16::Model::Hr16b ? "hr16b.svg" : "hr16.svg", nullptr, hr16::artworkPlaces(m), 10.4f};
	const auto dir = juce::File(juce::String(HR16_ROMS)).getChildFile("../hr16/artwork").getChildFile(m == hr16::Model::Hr16b ? "hr16b" : "hr16");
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

// Renders `seconds` of OUT 1 (left), the MIDI events in `midi` at their sample positions.
std::vector<float> run(Hr16Processor &p, double seconds, std::vector<std::pair<int, juce::MidiMessage>> midi = {}, std::vector<float> *right = nullptr)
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
			out.push_back(b.getSample(0, i));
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

juce::String lcd(Hr16Processor &p)
{
	const auto d = p.display();
	juce::String s;
	for (int l = 0; l < 2; ++l) {
		for (int i = 0; i < 16; ++i)
			s += juce::juce_wchar(d.text[l][i] >= 0x20 && d.text[l][i] < 0x7f ? d.text[l][i] : '#');
		if (l == 0)
			s += "|";
	}
	return s;
}

void tapKey(Hr16Processor &p, int key)
{
	p.setKey(key, true);
	run(p, 0.06);
	p.setKey(key, false);
	run(p, 0.25);
}

void testBoot(hr16::Model m, const char *name)
{
	std::printf("%s: boot and MIDI\n", name);
	auto p = make(m);
	check(p->romLoaded(), juce::String("the ROMs load (firmware ") + p->firmware() + ")");
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	check(lcd(*p).contains("SELECT PATT"), "a new instance comes up warm on SELECT PATT: " + lcd(*p));
	// the firmware's note map: 35 kick, 38 snare, 42 closed hat, 46 open hat, 49 crash
	std::vector<float> right;
	auto out = run(*p, 2.5, {{0, juce::MidiMessage::noteOn(10, 35, juce::uint8(127))}, {int(0.5 * kRate), juce::MidiMessage::noteOn(10, 38, juce::uint8(100))},
	                               {int(1.0 * kRate), juce::MidiMessage::noteOn(1, 42, juce::uint8(90))}, {int(1.5 * kRate), juce::MidiMessage::noteOn(1, 46, juce::uint8(127))},
	                               {int(2.0 * kRate), juce::MidiMessage::noteOn(1, 49, juce::uint8(127))}}, &right);
	for (size_t i = 0; i < out.size() && i < right.size(); ++i) // the louder side (the hats are panned)
		out[i] = std::fabs(out[i]) > std::fabs(right[i]) ? out[i] : right[i];
	bool all = true;
	for (int i = 0; i < 5; ++i) {
		const float pk = peak(out, size_t(i * 0.5 * kRate), size_t((i + 1) * 0.5 * kRate));
		if (pk <= 0.002f)
			std::printf("    note %d: peak %.4f\n", i, double(pk));
		all = all && pk > 0.002f;
	}
	check(all, "MIDI notes 35, 38, 42, 46 and 49 each play a drum");
	check(peak(out) < 0.9f, "nothing clips at full velocity");
}

void testPanel(hr16::Model m, const char *name)
{
	std::printf("%s: the panel\n", name);
	auto p = make(m);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	p->setKey(Hr16Processor::kPadBase + hr16::kKick, true, 1.0f);
	auto hard = run(*p, 0.03);
	p->setKey(Hr16Processor::kPadBase + hr16::kKick, false);
	const auto h2 = run(*p, 0.4);
	hard.insert(hard.end(), h2.begin(), h2.end());
	run(*p, 0.5);
	p->setKey(Hr16Processor::kPadBase + hr16::kKick, true, 0.2f);
	auto soft = run(*p, 0.03);
	p->setKey(Hr16Processor::kPadBase + hr16::kKick, false);
	const auto s2 = run(*p, 0.4);
	soft.insert(soft.end(), s2.begin(), s2.end());
	check(peak(hard) > 0.02f, "the KICK pad plays the kick");
	check(peak(soft) > 0.002f && peak(soft) < peak(hard) * 0.8f,
	      "a soft hit plays it quieter (" + juce::String(juce::Decibels::gainToDecibels(peak(soft) / peak(hard)), 1) + " dB)");
	tapKey(*p, hr16::kTempo);
	check(lcd(*p).contains("TEMPO"), "TEMPO shows the tempo: " + lcd(*p));
	tapKey(*p, hr16::kPatt);
	tapKey(*p, hr16::kPlay);
	run(*p, 0.3);
	check(!(p->display().leds & (1 << hr16::kLedPlay)), "PLAY lights its LED");
	tapKey(*p, hr16::kStop);
	check((p->display().leds & (1 << hr16::kLedPlay)) != 0, "STOP puts it out");
}

void testSleep(hr16::Model m, const char *name)
{
	std::printf("%s: sleep\n", name);
	auto p = make(m);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 3.0);
	check(p->asleep(), "asleep after a quiet start");
	check(std::isinf(p->getTailLengthSeconds()), "an endless tail: hosts keep running its sequencer");
	const auto quiet = run(*p, 0.5);
	check(peak(quiet) == 0.0f, "asleep, the output is exact zeros");
	const auto a = run(*p, 1.0, {{100, juce::MidiMessage::noteOn(10, 38, juce::uint8(127))}});
	check(!p->asleep() || peak(a) > 0, "a note wakes it");
	run(*p, 6.0);
	check(p->asleep(), "asleep again after the snare");
	const auto b = run(*p, 1.0, {{100, juce::MidiMessage::noteOn(10, 38, juce::uint8(127))}});
	// the 80C31 takes the note a frame earlier or later depending on where it is in its loop, as the
	// unit does, and the frame falls at another fraction of the host's sample: the two hits are compared
	// by their level, 2 ms at a time, aligned (the frame-exact check is below)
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
	const float top = *std::max_element(ea.begin(), ea.end());
	for (size_t i = 0; i < ea.size() && i < eb.size(); ++i)
		if (ea[i] > top * 0.01f)
			worst = std::max(worst, std::fabs(juce::Decibels::gainToDecibels(eb[i] / ea[i])));
	check(worst < 0.5f, "the snare after sleeping sounds the same: its level 2 ms at a time within " + juce::String(worst, 2) + " dB");
	// frame-exact, on the machine at its own rate: a snare after sleeping against a fresh machine's
	{
		const auto &r = m == hr16::Model::Hr16b ? g_hr16b : g_hr16;
		std::vector<uint8_t> sound(static_cast<const uint8_t *>(r.u16.getData()), static_cast<const uint8_t *>(r.u16.getData()) + r.u16.getSize());
		sound.insert(sound.end(), static_cast<const uint8_t *>(r.u15.getData()), static_cast<const uint8_t *>(r.u15.getData()) + r.u15.getSize());
		const uint8_t cmd[5] = {0x39, 0xAE, 0x10, 0x0F, 0x71};
		auto hit = [&](hr16::Machine &mc, int quietFrames) {
			std::vector<float> l(4 * 30000), q(4 * size_t(std::max(1, quietFrames)));
			float *qo[4] = {q.data(), nullptr, nullptr, nullptr};
			if (quietFrames > 0)
				mc.renderNative(qo, quietFrames);
			mc.board().dm3ag().command(cmd);
			mc.wake();
			float *o[4] = {l.data(), nullptr, nullptr, nullptr};
			mc.renderNative(o, 30000);
			return l;
		};
		hr16::Machine fresh({}, sound), slept({}, sound);
		const auto x = hit(fresh, 0);
		const auto y = hit(slept, 20000);
		check(x == y, "and frame for frame: a snare after 0.4 s asleep is the fresh machine's, bit for bit");
	}
}

void testState(hr16::Model m, const char *name)
{
	std::printf("%s: state\n", name);
	auto p = make(m);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.3);
	tapKey(*p, hr16::kMix);
	const auto before = lcd(*p);
	p->params().getParameter(Hr16Processor::kVolumeId)->setValueNotifyingHost(0.37f);
	juce::MemoryBlock state;
	p->getStateInformation(state);
	auto q = make(m);
	q->setStateInformation(state.getData(), int(state.getSize()));
	q->prepareToPlay(kRate, kBlock);
	run(*q, 0.1);
	check(lcd(*q) == before, "a session brings the unit back on the page it was on: " + lcd(*q));
	check(std::abs(q->params().getParameter(Hr16Processor::kVolumeId)->getValue() - 0.37f) < 1e-6f, "and the controls");
	{ // its two copies of the SRAM are the same moment's, not one read while the audio runs
		auto &live = p->machineForTests().board().ram();
		live[0x1000] ^= 0xff; // (since the last block)
		juce::MemoryBlock s2;
		p->getStateInformation(s2);
		live[0x1000] ^= 0xff;
		const auto tree = juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(s2.getData(), int(s2.getSize())));
		const auto *ram = tree.getProperty("ram").getBinaryData();
		check(ram != nullptr && ram->getSize() == live.size() && std::memcmp(ram->getData(), live.data(), live.size()) == 0,
		      "its SRAM is its unit's, as the last block left it");
	}
	{ // saved before its first block is over, it is the unit as prepared, not one read while the audio runs
		auto first = make(m);
		first->prepareToPlay(kRate, kBlock);
		juce::MemoryBlock as, during;
		first->getStateInformation(as);
		std::vector<float> l(kBlock);
		float *out[hr16::Dm3ag::kOutputs]{l.data()};
		first->machineForTests().render(out, kBlock);
		first->getStateInformation(during);
		check(during == as, "saved while its first block plays, it is as it was before that");
	}
	// a state another build wrote (its whole-unit part unreadable) keeps the SRAM, and so does one whose header is damaged
	for (const bool damaged : {false, true}) {
		auto r = make(m);
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		auto tree = juce::ValueTree::fromXml(*xml);
		juce::MemoryBlock unit(16), ram = *tree.getProperty("ram").getBinaryData();
		if (damaged)
			(unit = *tree.getProperty("unit").getBinaryData())[0] ^= 1;
		tree.setProperty("unit", juce::var(unit), nullptr);
		juce::MemoryBlock s2;
		juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), s2);
		r->setStateInformation(s2.getData(), int(s2.getSize()));
		r->prepareToPlay(kRate, kBlock);
		run(*r, 2.5);
		int changed = 0; // (the firmware's own variables)
		for (size_t i = 0; i < ram.getSize(); ++i)
			changed += uint8_t(ram[i]) != r->machineForTests().board().ram()[i] ? 1 : 0;
		check(lcd(*r).contains("SELECT PATT") && changed < 100,
		      juce::String("a state ") + (damaged ? "with a damaged header" : "from another build") + " boots with its SRAM: " + lcd(*r) + " (" + juce::String(changed) + " bytes of it changed)");
	}
	for (const bool hasUnit : {false, true}) {
		auto c = make(m);
		const auto lost = lemus::test::memoryLost(*c, state, hasUnit, [&] { c->machineForTests().board().ram()[0x1000] ^= 0xff; });
		check(lost.isEmpty(), juce::String("a state ") + (hasUnit ? "from another build" : "of the SRAM alone") + ", saved again at once, keeps its SRAM" + (lost.isEmpty() ? "" : ": not " + lost));
	}
	// asleep, at a DAW's every sample rate (at 192 kHz the resampler counts more in than its position tells: after
	// 22 s a load took that for damage and started it over)
	juce::StringArray lost;
	for (const double rate : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
		auto a = make(m), b = make(m);
		a->prepareToPlay(rate, kBlock);
		b->prepareToPlay(rate, kBlock);
		run(*a, 25.0 * rate / kRate, {{0, juce::MidiMessage::noteOn(10, 35, juce::uint8(120))}});
		const auto phase = [](const std::vector<uint8_t> &state) { // where the resampler stands: the state's last bytes
			hr16::Resampler::Phase ph;
			std::memcpy(&ph, state.data() + state.size() - sizeof ph, sizeof ph);
			return ph.pos;
		};
		const auto saved = a->machineForTests().saveState();
		if (!a->machineForTests().asleep() || !b->machineForTests().loadState(saved) || phase(b->machineForTests().saveState()) != phase(saved))
			lost.add(juce::String(rate, 0));
	}
	check(lost.isEmpty(), "a state saved asleep at 44.1 to 192 kHz is loaded whole" + (lost.isEmpty() ? juce::String() : " (not at " + lost.joinIntoString(", ") + ")"));
	{
		const auto lost = lemus::test::otherRatesLost(
		    8.0,
		    [&](double rate) {
			    const std::shared_ptr<Hr16Processor> a(make(m));
			    a->prepareToPlay(rate, kBlock);
			    return std::shared_ptr<hr16::Machine>(a, &a->machineForTests());
		    },
		    [](hr16::Machine &m) {
			    for (const int b : {0x99, 35, 120})
				    m.board().midiIn(uint8_t(b));
			    m.wake();
		    },
		    [](hr16::Machine &m, int n) {
			    std::vector<float> l(size_t(n), 0.0f);
			    float *out[hr16::Dm3ag::kOutputs]{l.data()};
			    m.render(out, n);
			    return l;
		    },
		    [](hr16::Machine &m) { return m.saveState(); });
		check(lost.isEmpty(), "saved asleep at another rate and opened at 48 kHz, it plays as one saved there" + (lost.isEmpty() ? juce::String() : " (not from " + lost + ")"));
		const auto slow = lemus::test::otherPlacesLost<hr16::Resampler>(hr16::Machine::kNativeRate, [](const auto &a, auto &b) { b.setPhase(a.phase()); });
		check(slow.isEmpty(), "and at its speed from the first sample" + (slow.isEmpty() ? juce::String() : " (not from " + slow + ")"));
	}
}

void testPower(hr16::Model m, const char *name)
{
	std::printf("%s: POWER\n", name);
	auto p = make(m);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	p->setPowered(false);
	const auto off = run(*p, 0.5, {{0, juce::MidiMessage::noteOn(10, 38, juce::uint8(127))}});
	check(peak(off) == 0.0f && !p->display().on, "off: silent, the LCD dark");
	p->setPowered(true);
	run(*p, 0.05);
	const bool booting = !lcd(*p).contains("SELECT PATT");
	run(*p, 2.5);
	check(booting && lcd(*p).contains("SELECT PATT"), "on: the firmware boots again to SELECT PATT");
}

void testOut2(hr16::Model m, const char *name)
{
	std::printf("%s: OUT 2\n", name);
	auto p = make(m);
	auto l = p->getBusesLayout();
	l.outputBuses.getReference(1) = juce::AudioChannelSet::stereo();
	check(p->setBusesLayout(l), "the host can turn OUT 2 on");
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	check(p->out2On(), "and the processor sees it");
}

void testSync(hr16::Model m, const char *name)
{
	std::printf("%s: SYNC\n", name);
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
	auto p = make(m);
	p->setPlayHead(&head);
	p->params().getParameter(Hr16Processor::kSyncId)->setValueNotifyingHost(1.0f);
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
	const bool lit = !(p->display().leds & (1 << hr16::kLedPlay));
	head.playing = false;
	run(*p, 0.3);
	const bool out = (p->display().leds & (1 << hr16::kLedPlay)) != 0;
	check(lit && out, "the host's Start plays the pattern, its Stop stops it");
	{ // a session saved with SYNC on while the unit played on its own clock
		const auto plays = [](Hr16Processor &q) { return !(q.display().leds & (1 << hr16::kLedPlay)); };
		tapKey(*p, hr16::kPlay);
		run(*p, 0.3);
		const bool was = plays(*p);
		juce::MemoryBlock state;
		p->getStateInformation(state);
		auto q = make(m);
		q->setPlayHead(&head);
		q->prepareToPlay(kRate, kBlock);
		q->setStateInformation(state.getData(), int(state.getSize()));
		run(*q, 0.3);
		const bool stopped = !plays(*q);
		head.playing = true;
		head.ppq = 0;
		for (int i = 0; i < 100; ++i) {
			buf.clear();
			q->processBlock(buf, mb);
			head.ppq += head.bpm / 60.0 * kBlock / kRate;
		}
		const bool started = plays(*q);
		juce::MemoryBlock synced;
		q->getStateInformation(synced);
		head.playing = false;
		run(*q, 0.3);
		check(was && stopped && started && !plays(*q), "a session saved playing on its own clock with SYNC on stops as it loads, then plays and stops with the host");
		head.ppq = 1;
		head.playing = true;
		q->processBlock(buf, mb); // it waits for the next bar line
		q->prepareToPlay(kRate, kBlock);
		head.playing = false;
		head.ppq = 0;
		run(*q, 0.3);
		check(!plays(*q), "prepared again while a start waits for its bar line, and the DAW stopped at one: it doesn't start");
		q->setPlayHead(nullptr);
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
		auto app = make(m);
		app->prepareToPlay(kRate, kBlock);
		app->setStateInformation(synced.getData(), int(synced.getSize()));
		run(*app, 0.5);
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
		check(!plays(*app), "standalone: one saved while the DAW played stops");
		p->setPlayHead(nullptr);
	}
}

// The standalone app: no SYNC pill (the app has no transport for it), a state from a DAW with SYNC
// on loads with it off, REAR still clicks right, and MIDI clock from the
// app's MIDI input runs the sequencer. In a DAW, SYNC is there and works.
void testStandalone(hr16::Model m, const char *name)
{
	using V = hr16::HardwareView;
	using lemus::panel::Bar;
	std::printf("%s: the standalone app, no SYNC\n", name);
	auto click = [](V &v, juce::Point<float> at) {
		const auto now = juce::Time::getCurrentTime();
		auto src = juce::Desktop::getInstance().getMainMouseSource();
		const juce::MouseEvent e(src, at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	const float syncX = Bar::kLeft + Bar::kSync / 2, rearX = Bar::kLeft + Bar::kSync + Bar::kGap + Bar::kRear / 2;
	juce::MemoryBlock synced; // a state saved in a DAW with SYNC on
	{
		auto p = make(m);
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<Hr16Editor *>(ed.get())->viewForTests();
		const float y = float(v.panelHeight()) + float(V::kBarHeight) / 2;
		check(!Hr16Processor::standaloneApp(), "in a DAW: not the app");
		click(v, {syncX, y});
		v.timerCallbackForTests();
		check(p->synced(), "in a DAW: a click on the bar's first pill, SYNC, puts it on, and it stays on");
		p->getStateInformation(synced);
		click(v, {syncX, y});
		check(!p->synced(), "in a DAW: a second click puts SYNC off");
		click(v, {rearX, y});
		check(v.rearShown(), "in a DAW: REAR is the pill after SYNC");
		p->setStateInformation(synced.getData(), int(synced.getSize()));
		check(p->synced(), "in a DAW: a state saved with SYNC on loads with it on");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	{
		auto p = make(m);
		p->prepareToPlay(kRate, kBlock);
		p->setStateInformation(synced.getData(), int(synced.getSize()));
		run(*p, 0.3);
		check(Hr16Processor::standaloneApp() && !p->synced(), "standalone: a state from a DAW with SYNC on loads with it off, there is no transport to follow");
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<Hr16Editor *>(ed.get())->viewForTests();
		const float y = float(v.panelHeight()) + float(V::kBarHeight) / 2;
		v.timerCallbackForTests();
		check(!p->synced(), "standalone: and it stays off with the panel open");
		click(v, {syncX + 20, y}); // SYNC's in a DAW; here past REAR: no pill
		check(!v.rearShown() && !p->synced(), "standalone: a click past the bar's pills does nothing");
		click(v, {Bar::kLeft + 8, y});
		check(v.rearShown() && !p->synced(), "standalone: the bar's first pill is REAR");
		// MIDI clock on the app's MIDI input, 120 BPM: Start and a second of clocks, then Stop
		std::vector<std::pair<int, juce::MidiMessage>> clock{{0, juce::MidiMessage::midiStart()}};
		for (int at = 1000; at < int(kRate); at += 1000)
			clock.push_back({at, juce::MidiMessage::midiClock()});
		run(*p, 1.0, clock);
		const bool lit = !(p->display().leds & (1 << hr16::kLedPlay));
		run(*p, 0.3, {{0, juce::MidiMessage::midiStop()}});
		const bool out = (p->display().leds & (1 << hr16::kLedPlay)) != 0;
		check(lit && out, "standalone: MIDI Start and clock from the MIDI input play the pattern, Stop stops it");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
}

// A long SysEx (a .syx file, say) comes in one block: the queue before MIDI IN holds it all, and a
// note after it sounds once the cable has carried every byte (tests/plugin.cpp,
// testMidiCable). The biggest dump is the complete memory dump: the SRAM from 8200h, 8 MIDI bytes
// for each 7 (SM 11.0), so up to about 36.6 KB for the 32 KB SRAM.
void testLongSysEx(hr16::Model m, const char *name)
{
	std::printf("%s: a long SysEx\n", name);
	// a snare from a fresh unit, after `before`: its first sample over a tenth of its peak
	juce::String shown;
	auto onset = [&](const juce::MidiMessage *before, double seconds) {
		auto p = make(m);
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.2);
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		if (before != nullptr)
			ev.push_back({0, *before});
		ev.push_back({0, juce::MidiMessage::noteOn(10, 38, juce::uint8(127))});
		const auto out = run(*p, seconds, ev);
		shown = lcd(*p);
		const float top = peak(out);
		for (size_t i = 0; i < out.size(); ++i)
			if (top > 0.002f && std::fabs(out[i]) > 0.1f * top)
				return double(i) / kRate;
		return -1.0;
	};
	const double plain = onset(nullptr, 0.5);
	// 37,000 bytes of Alesis's (F0 00 00 0E), a product ID that isn't the HR-16's 01
	std::vector<uint8_t> big(37000, 0x00);
	big[0] = 0xf0;
	big[3] = 0x0e;
	big[4] = 0x7f;
	big.back() = 0xf7;
	const auto bigSx = juce::MidiMessage::createSysExMessage(big.data() + 1, int(big.size()) - 2);
	const double want = plain + double(big.size()) * 10 / 31250;
	const double sec = onset(&bigSx, want + 1.5);
	check(plain >= 0 && sec >= 0 && std::abs(sec - want) < 0.5,
	      "a note after a 37,000-byte SysEx (a full memory dump is up to about 36.6 KB) sounds once the cable has carried it all: " + juce::String(sec, 2) +
	          " s, " + juce::String(want, 2) + " s expected (" + juce::String(plain * 1000, 1) + " ms for the note alone); LCD " + shown);
}

void testStress(hr16::Model m, const char *name)
{
	std::printf("%s: random settings, long run\n", name);
	auto p = make(m);
	p->prepareToPlay(kRate, kBlock);
	std::mt19937 rng(1);
	std::uniform_int_distribution<int> note(35, 81), vel(1, 127), key(0, hr16::kKeyCount - 1);
	bool finite = true;
	float pk = 0;
	for (int s = 0; s < 30; ++s) {
		std::vector<std::pair<int, juce::MidiMessage>> ev;
		for (int i = 0; i < 40; ++i)
			ev.push_back({int(i * kRate / 40), juce::MidiMessage::noteOn(10, note(rng), juce::uint8(vel(rng)))});
		p->params().getParameter(Hr16Processor::kVolumeId)->setValueNotifyingHost(float(rng() % 100) / 99.0f);
		const auto out = run(*p, 1.0, ev);
		for (const float x : out)
			finite = finite && std::isfinite(x);
		pk = std::max(pk, peak(out));
		if (s % 5 == 4)
			tapKey(*p, key(rng) == hr16::kRecord ? hr16::kStop : key(rng));
	}
	check(finite, "30 s of random notes and keys: the output stays finite");
	check(pk <= 1.0f, "and within full scale (peak " + juce::String(juce::Decibels::gainToDecibels(pk), 1) + " dBFS)");
	for (const bool asleep : {false, true}) { // a damaged session: loaded or refused, and only numbers come out (tests/damaged.h)
		const auto q = make(m);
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

bool loadRoms(Roms &r, const juce::File &dir, std::initializer_list<const char *> names)
{
	auto it = names.begin();
	return dir.getChildFile(*it++).loadFileAsData(r.program) && dir.getChildFile(*it++).loadFileAsData(r.u16) && dir.getChildFile(*it++).loadFileAsData(r.u15) &&
	       dir.getChildFile(*it++).loadFileAsData(r.font);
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
// complete memory dump, one SysEx (SM 11.0: F0 00 00 0E 01 00, the SRAM 8 MIDI bytes for each 7).
// Its size is the memory in use. SYSTEM EXCL is on (MIDI/UTIL page 15) as the unit comes; holding
// TAPE, the left arrow, then RECORD sends one (SM 11.0), and the host gets it whole, with nothing
// else. A new unit's is about 1.2 KB, so the 20,000-byte SysEx above stands in for a full one.
void testMidiOut(hr16::Model m, const char *name)
{
	std::printf("%s: MIDI OUT\n", name);
	{
		auto p = make(m);
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &mb) { p->midiOutBytes(b, n, mb); }, Hr16Processor::kMaxSysex);
	}
	auto p = make(m);
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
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
	const auto press = [&](int key) {
		p->setKey(key, true);
		pump(0.06);
		p->setKey(key, false);
		pump(0.25);
	};
	p->setKey(hr16::kTape, true);
	pump(0.1);
	press(hr16::kMinus);
	p->setKey(hr16::kRecord, true);
	pump(0.06);
	p->setKey(hr16::kRecord, false);
	pump(0.1);
	const auto during = p->machineForTests().board().ram(); // the SRAM while the dump goes out
	p->setKey(hr16::kTape, false);
	const auto dumped = [&] { return std::any_of(out.begin(), out.end(), [](const std::vector<uint8_t> &e) { return e[0] == 0xf0; }); };
	double took = 0;
	for (int k = 0; k < 10 && !dumped(); ++k, took += 0.5)
		pump(0.5);
	pump(0.3);
	std::vector<std::vector<uint8_t>> sysex;
	int others = 0;
	for (const auto &e : out)
		if (e[0] == 0xf0)
			sysex.push_back(e);
		else
			++others;
	const std::vector<uint8_t> head = {0xf0, 0x00, 0x00, 0x0e, 0x01, 0x00};
	const bool one = sysex.size() == 1 && others == 0 && std::equal(head.begin(), head.end(), sysex[0].begin()) &&
	                 sysex[0].back() == 0xf7 && std::all_of(sysex[0].begin() + 1, sysex[0].end() - 1, [](uint8_t b) { return b < 0x80; });
	std::printf("    in %.1f s: %zu SysEx, the first %zu bytes; %d others; LCD |%s|\n", took, sysex.size(), sysex.empty() ? size_t(0) : sysex[0].size(), others,
	            lcd(*p).toRawUTF8());
	check(one, "TAPE, the left arrow, RECORD: the complete memory dump reaches the host as one SysEx, F0 00 00 0E 01 00 to F7, and nothing else");
	// its data, 8 MIDI bytes for each 7 (the first's top bit first), against the SRAM from 8200h as
	// it was while the dump went out (the display's text, "SENDING DATA TO MIDI", is in it)
	std::vector<uint8_t> data;
	for (size_t i = 6; !sysex.empty() && i + 8 < sysex[0].size(); i += 8) {
		uint64_t word = 0;
		for (size_t j = 0; j < 8; ++j)
			word = word << 7 | sysex[0][i + j];
		for (int k = 6; k >= 0; --k)
			data.push_back(uint8_t(word >> (8 * k)));
	}
	const auto &ram = during;
	const bool same = !data.empty() && data.size() <= ram.size() - 0x200 && std::equal(data.begin(), data.end(), ram.begin() + 0x200);
	std::printf("    %zu bytes of SRAM from 8200h in it (a new unit's memory: a full one is up to about 36.6 KB)\n", data.size());
	check(same, "every byte: the SRAM from 8200h, as it was while the dump went out");
}
} // namespace

// The level standard (RULES.md): the default kit's loudest sound peaks around -6 dBFS.
void testLevel(hr16::Model m, const char *name)
{
	std::printf("%s: level\n", name);
	{
		auto p = make(m);
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		float top = 0;
		for (int note = 35; note <= 81; ++note) {
			std::vector<float> right;
			const auto left = run(*p, 0.8, {{0, juce::MidiMessage::noteOn(10, note, juce::uint8(127))}}, &right);
			top = std::max({top, peak(left), peak(right)});
		}
		const float db = juce::Decibels::gainToDecibels(top);
		check(std::fabs(db + 6) < 0.5f, "the kit's loudest sound peaks at " + juce::String(db, 2) + " dBFS");
	}
	// a session saved with model 1 keeps model 1's level, and is model 1 when saved again
	juce::MemoryBlock now, old;
	{
		auto p = make(m);
		p->prepareToPlay(kRate, kBlock);
		p->getStateInformation(now);
	}
	auto xml = juce::AudioProcessor::getXmlFromBinary(now.getData(), int(now.getSize()));
	check(xml != nullptr && xml->getIntAttribute("model") == 2, "a new instance is saved as model 2");
	xml->setAttribute("model", 1);
	juce::AudioProcessor::copyXmlToBinary(*xml, old);
	auto play = [&](const juce::MemoryBlock &state, int &savedAs) {
		auto p = make(m);
		p->prepareToPlay(kRate, kBlock);
		p->setStateInformation(state.getData(), int(state.getSize()));
		run(*p, 0.3);
		const auto out = run(*p, 0.8, {{0, juce::MidiMessage::noteOn(10, 35, juce::uint8(127))}});
		juce::MemoryBlock again;
		p->getStateInformation(again);
		const auto x = juce::AudioProcessor::getXmlFromBinary(again.getData(), int(again.getSize()));
		savedAs = x != nullptr ? x->getIntAttribute("model") : 0;
		return out;
	};
	int newModel = 0, oldModel = 0;
	const auto a = play(now, newModel), b = play(old, oldModel);
	const float gain = juce::Decibels::decibelsToGain(float(Hr16Processor::kLevelDb));
	float diff = 0, top = 0;
	for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
		diff = std::max(diff, std::fabs(a[i] - gain * b[i]));
		top = std::max(top, std::fabs(a[i]));
	}
	check(top > 0.01f && diff <= top * 1e-5f, "a model 1 session plays " + juce::String(Hr16Processor::kLevelDb, 2) + " dB under a new one, the same otherwise");
	check(newModel == 2 && oldModel == 1, "and each is saved again as what it was");
}

namespace {
// Counts a view's repaints.
struct RepaintCount : juce::CachedComponentImage {
	int n = 0;
	void paint(juce::Graphics &) override {}
	bool invalidateAll() override { ++n; return false; }
	bool invalidate(const juce::Rectangle<int> &) override { ++n; return false; }
	void releaseResources() override {}
};

// The mouse over the panel, a pixel at a time: it redraws when the control under it changes, not at
// every move (GitHub #9).
template <typename View>
void checkHoverRepaints(View &view, const juce::String &what)
{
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
	view.hoverForTests({});
	view.setCachedComponentImage(nullptr);
	check(redraws > 0 && redraws * 10 < moves, what + "the mouse over the panel redraws it " + juce::String(redraws) + " times in " + juce::String(moves) + " moves");
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const char *env = std::getenv("HR16_ROMS");
	const juce::File dir(env != nullptr ? juce::String(env) : juce::String(HR16_ROMS));
	if (!loadRoms(g_hr16, dir.getChildFile("hr16"), {"hr16-v2.0.bin", "2-27-0004.u16", "2-27-0003.u15", "hd44780_a00.bin"}) ||
	    !loadRoms(g_hr16b, dir.getChildFile("hr16b"), {"2-19-0256-v200.u11", "2-27-0008.u16", "2-27-0007.u15", "hd44780_a00.bin"})) {
		std::printf("No ROMs in %s\n", dir.getFullPathName().toRawUTF8());
		return 2;
	}
	for (const auto &[m, name] : {std::pair{hr16::Model::Hr16, "HR-16"}, std::pair{hr16::Model::Hr16b, "HR-16:B"}}) {
		testBoot(m, name);
		testPanel(m, name);
		testSleep(m, name);
		testState(m, name);
		testLevel(m, name);
		testPower(m, name);
		testOut2(m, name);
		testSync(m, name);
		testStandalone(m, name);
		testLongSysEx(m, name);
		testMidiOut(m, name);
		testStress(m, name);
	}
	if (argc > 1 && std::strcmp(argv[1], "--panel") == 0) {
		std::printf("Panel\n");
		for (const auto &[m, tag] : {std::pair{hr16::Model::Hr16, "hr16"}, std::pair{hr16::Model::Hr16b, "hr16b"}}) {
			auto p = make(m, std::getenv("HR16_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork(m));
			p->prepareToPlay(kRate, kBlock);
			run(*p, 0.3);
			tapKey(*p, hr16::kPlay);
			run(*p, 0.2);
			std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
			check(ed != nullptr && ed->getWidth() > 0, juce::String(tag) + ": the editor opens");
			if (ed != nullptr)
				checkHoverRepaints(static_cast<Hr16Editor *>(ed.get())->viewForTests(), juce::String(tag) + ": ");
			if (argc > 3 && std::strcmp(argv[2], "--snapshot") == 0 && ed != nullptr) {
				auto &v = static_cast<Hr16Editor *>(ed.get())->viewForTests();
				v.timerCallbackForTests();
				const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]));
				out.createDirectory();
				auto shot = [&, tag = tag](const juce::String &name, float scale = 1.0f) { // (clang 14 captures no structured binding)
					juce::PNGImageFormat png;
					juce::FileOutputStream os(out.getChildFile(juce::String(tag) + "-" + name));
					os.setPosition(0);
					os.truncate();
					png.writeImageToStream(v.createComponentSnapshot(v.getLocalBounds(), true, scale), os);
				};
				shot("panel.png");
				shot("panel-2x.png", 2.0f);
				// --scale S: the panel at S screen pixels a view pixel too (125 %, 150 %: the LCD's dots)
				for (int i = 4; i + 1 < argc; ++i)
					if (juce::String(argv[i]) == "--scale") {
						const float sc = juce::String(argv[i + 1]).getFloatValue();
						if (sc > 0)
							shot("panel-" + juce::String(sc, 2) + "x.png", sc);
					}
				v.hoverForTests({240.0f * 2.6f, 66.0f * 2.6f});
				shot("tip-volume.png");
				v.hoverForTests({30.0f * 2.6f, 252.0f * 2.6f});
				shot("tip-pad.png");
				v.hoverForTests({});
				v.showHelpForTests(true);
				shot("keys.png");
				v.showHelpForTests(false);
				v.showRear(true);
				shot("rear.png");
				shot("rear-2x.png", 2.0f);
				v.showRear(false);
				{ // as the standalone app shows it, after a state from a DAW with SYNC on
					juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
					auto a = make(m, std::getenv("HR16_NO_ARTWORK") != nullptr ? lemus::Artwork{} : privateArtwork(m));
					a->prepareToPlay(kRate, kBlock);
					a->params().getParameter(Hr16Processor::kSyncId)->setValueNotifyingHost(1.0f);
					juce::MemoryBlock b; // a state from a DAW with SYNC on, loaded in the app
					a->getStateInformation(b);
					a->setStateInformation(b.getData(), int(b.getSize()));
					run(*a, 0.3);
					std::unique_ptr<juce::AudioProcessorEditor> ae(a->createEditor());
					auto &av = static_cast<Hr16Editor *>(ae.get())->viewForTests();
					av.timerCallbackForTests();
					juce::PNGImageFormat png;
					juce::FileOutputStream os(out.getChildFile(juce::String(tag) + "-standalone.png"));
					os.setPosition(0);
					os.truncate();
					png.writeImageToStream(av.createComponentSnapshot(av.getLocalBounds(), true, 1.0f), os);
					juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
				}
				std::printf("  snapshots in %s\n", out.getFullPathName().toRawUTF8());
			}
		}
	}
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
