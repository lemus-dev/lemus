// hr16plugintest: the processor headless, both models. MIDI plays the drums (the firmware's note
// map), the panel's pads and keys reach the firmware, sleep (exact zeros, a hit after it sounding the
// same), POWER, state round trip (the whole unit), OUT 2, SYNC (the host's transport runs the
// sequencer), random settings and long runs.
//   hr16plugintest [--panel [--snapshot DIR [--scale S]...]]
// The ROMs come from the private folder (HR16_ROMS, set by machine.cmake) or $HR16_ROMS.
// The panel draws the private artwork; HR16_NO_ARTWORK=1 leaves its places blank (shots for the site).
#include "PluginEditor.h"
#include "PluginProcessor.h"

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
	// a state another build wrote (its whole-unit part unreadable) keeps the SRAM
	auto r = make(m);
	{
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		auto tree = juce::ValueTree::fromXml(*xml);
		tree.setProperty("unit", juce::var(juce::MemoryBlock(16)), nullptr);
		juce::MemoryBlock s2;
		juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), s2);
		r->setStateInformation(s2.getData(), int(s2.getSize()));
	}
	r->prepareToPlay(kRate, kBlock);
	run(*r, 2.5);
	check(lcd(*r).contains("SELECT PATT"), "a state from another build boots with its SRAM: " + lcd(*r));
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
}

bool loadRoms(Roms &r, const juce::File &dir, std::initializer_list<const char *> names)
{
	auto it = names.begin();
	return dir.getChildFile(*it++).loadFileAsData(r.program) && dir.getChildFile(*it++).loadFileAsData(r.u16) && dir.getChildFile(*it++).loadFileAsData(r.u15) &&
	       dir.getChildFile(*it++).loadFileAsData(r.font);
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
			if (argc > 3 && std::strcmp(argv[2], "--snapshot") == 0 && ed != nullptr) {
				auto &v = static_cast<Hr16Editor *>(ed.get())->viewForTests();
				v.timerCallbackForTests();
				const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]));
				out.createDirectory();
				auto shot = [&](const juce::String &name, float scale = 1.0f) {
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
				std::printf("  snapshots in %s\n", out.getFullPathName().toRawUTF8());
			}
		}
	}
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
