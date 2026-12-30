// Headless test of the QuadraVerb 2's processor: it boots reinitialized as at the factory, the
// effects sound, the wheel and the keys work, the session keeps the RAM, the unit sleeps and wakes,
// POWER, and the same input gives the same output. Needs the ROMs from the private folder (QV2_ROM,
// QV2_LCD_ROM).
//
//   qv2plugintest [--snapshot out.png [--artwork FOLDER] [--hover X Y] [--help] [--rear] [--program N] [--scale S]]
//   qv2plugintest --states DIR N...     plugin states with factory preset N loaded (DIR/pNN.state)
//   qv2plugintest --levels [--input X] [--output X] [N...]   in against out on the factory presets
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "QV2Panel.h"
#include "host/Roms.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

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

// A plucked riff: decaying harmonic notes, 4 a second.
juce::AudioBuffer<float> riff(int samples)
{
	static const double notes[] = {220.0, 261.63, 329.63, 392.0};
	juce::AudioBuffer<float> b(2, samples);
	for (int i = 0; i < samples; ++i) {
		const double t = i / kRate, step = t / 0.25, u = (step - std::floor(step)) * 0.25;
		double v = 0;
		for (int h = 1; h <= 6; ++h)
			v += std::sin(2 * juce::MathConstants<double>::pi * notes[int(step) % 4] * h * u) / (h * h);
		v *= 0.25 * std::exp(-u * 9);
		b.setSample(0, i, float(v));
		b.setSample(1, i, float(v));
	}
	return b;
}

juce::AudioBuffer<float> silence(int samples)
{
	juce::AudioBuffer<float> b(2, samples);
	b.clear();
	return b;
}

int s_ccEvery = 0; // samples between controllers the unit has no use for (CC 85), 0 none

juce::AudioBuffer<float> run(QV2Processor &p, const juce::AudioBuffer<float> &in, int extra = 0)
{
	const int n = in.getNumSamples() + extra;
	juce::AudioBuffer<float> out(2, n);
	out.clear();
	juce::MidiBuffer midi;
	for (int at = 0; at < n; at += kBlock) {
		midi.clear();
		if (s_ccEvery > 0 && at / s_ccEvery != (at + kBlock) / s_ccEvery)
			midi.addEvent(juce::MidiMessage::controllerEvent(1, 85, 1), 0);
		const int len = std::min(kBlock, n - at);
		juce::AudioBuffer<float> block(2, len);
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < len; ++i)
				block.setSample(ch, i, at + i < in.getNumSamples() ? in.getSample(ch, at + i) : 0.0f);
		p.processBlock(block, midi);
		for (int ch = 0; ch < 2; ++ch)
			out.copyFrom(ch, at, block, ch, 0, len);
	}
	return out;
}

float rmsDb(const juce::AudioBuffer<float> &b, int from, int to)
{
	double s = 0;
	for (int ch = 0; ch < 2; ++ch)
		for (int i = from; i < to; ++i)
			s += double(b.getSample(ch, i)) * b.getSample(ch, i);
	return float(10 * std::log10(s / (2.0 * (to - from)) + 1e-30));
}

juce::String lcd(const QV2Processor &p)
{
	const auto d = p.display();
	juce::String s;
	for (int i = 0; i < 32; ++i)
		s += juce::String::charToString(juce::juce_wchar(d.text[i] >= 0x20 && d.text[i] < 0x7f ? d.text[i] : '#'));
	return s;
}

void prepare(QV2Processor &x, const juce::MemoryBlock *state = nullptr)
{
	x.setRateAndBufferSizeDetails(kRate, kBlock);
	if (state != nullptr)
		x.setStateInformation(state->getData(), int(state->getSize()));
	x.waitForBoot();
	x.prepareToPlay(kRate, kBlock);
	run(x, silence(kBlock * 10));
}

// POWER on, then the boot in real time, as the audio thread runs it: until the LCD shows the self-test,
// or a program after the banner (the firmware writes the program's line for a moment before the
// banner, 0.08 s in) (at most 4 s). Returns the seconds it took, and whether the output stayed silent and
// the LCD showed the firmware's banner first.
struct PowerOn {
	double seconds = -1;
	float peak = 0;         // the output's while it boots, a tone playing in
	double firstSound = -1; // when the output first reaches -60 dBFS
	bool banner = false;
};
PowerOn powerOn(QV2Processor &x)
{
	x.setPowered(true);
	x.waitForBoot();
	PowerOn r;
	const int step = kBlock * 4;
	// a tone at the nominal level plays into it all through the boot
	juce::AudioBuffer<float> in(2, step);
	for (int n = 0; n < int(kRate * 4); n += step) {
		for (int i = 0; i < step; ++i)
			for (int ch = 0; ch < 2; ++ch)
				in.setSample(ch, i, 0.177f * float(std::sin(2 * juce::MathConstants<double>::pi * 440 * (n + i) / kRate)));
		const auto out = run(x, in);
		if (r.firstSound < 0 && out.getMagnitude(0, out.getNumSamples()) >= 0.001f)
			r.firstSound = double(n) / kRate;
		const auto shown = lcd(x);
		r.banner = r.banner || shown.contains("ALESIS  QUADRAVERB 2");
		if ((r.banner && shown.startsWith("PROG:")) || shown.startsWith("TEST")) {
			r.seconds = double(n + step) / kRate;
			break;
		}
		r.peak = std::max(r.peak, out.getMagnitude(0, out.getNumSamples()));
	}
	run(x, silence(int(kRate * 0.5)));
	return r;
}

void press(QV2Processor &x, int key)
{
	x.setKey(key, true);
	run(x, silence(int(kRate * 0.15)));
	x.setKey(key, false);
	run(x, silence(int(kRate * 0.3)));
}

// Factory preset n picked on the wheel, one detent at a time, and loaded with its push; the LCD.
juce::String pick(QV2Processor &p, int n)
{
	for (int i = 0; i < n; ++i) {
		p.turnWheel(1);
		run(p, silence(int(kRate * 0.03)));
	}
	run(p, silence(int(kRate * 0.3)));
	p.pushWheel(true);
	run(p, silence(int(kRate * 0.15)));
	p.pushWheel(false);
	run(p, silence(int(kRate * 0.6)));
	return lcd(p);
}

// --levels [--input X] [--output X] [N...]: in against out at the knobs given (the defaults
// otherwise) on factory presets N (all 100 otherwise): the riff at -18 dBFS RMS, the output's level
// over the riff and a second after it against the input's over the riff; then a full-scale 1 kHz sine
// on preset 00 and the meter it lights (RULES.md, "At the default knobs a DAW's level comes out
// about level" and the level standard: an effect at unity, a nominal input at -18 dBFS).
int levels(const juce::MemoryBlock &rom, const juce::MemoryBlock &font, float input, float output, std::vector<int> presets)
{
	if (presets.empty())
		for (int n = 0; n < 100; ++n)
			presets.push_back(n);
	auto in = riff(int(kRate * 3));
	in.applyGain(std::pow(10.0f, (-18.0f - rmsDb(in, 0, in.getNumSamples())) / 20.0f));
	const float inDb = rmsDb(in, 0, in.getNumSamples());
	std::printf("  the riff at %.1f dBFS RMS, peaks %.1f dBFS\n", inDb, 20 * std::log10(in.getMagnitude(0, in.getNumSamples())));
	auto knobs = [&](QV2Processor &p) {
		for (const char *id : {"inputL", "inputR"})
			if (input >= 0)
				p.params().getParameter(id)->setValueNotifyingHost(input / 10.0f);
		if (output >= 0)
			p.params().getParameter("output")->setValueNotifyingHost(output / 10.0f);
		run(p, silence(kBlock * 4));
	};
	std::vector<float> diffs;
	for (const int n : presets) {
		QV2Processor p(&rom, &font);
		prepare(p);
		knobs(p);
		const auto shown = pick(p, n);
		const auto out = run(p, in, int(kRate));
		float peak = 0;
		for (int ch = 0; ch < 2; ++ch)
			peak = std::max(peak, out.getMagnitude(ch, 0, out.getNumSamples()));
		const float d = rmsDb(out, 0, out.getNumSamples()) - inDb;
		diffs.push_back(d);
		std::printf("  %02d  %+6.1f dB  peak %+6.1f dBFS  |%s|\n", n, d, 20 * std::log10(peak + 1e-30f), shown.toRawUTF8());
	}
	std::sort(diffs.begin(), diffs.end());
	std::printf("  out against in: median %+.1f dB, from %+.1f to %+.1f\n", diffs[diffs.size() / 2], diffs.front(), diffs.back());
	QV2Processor p(&rom, &font);
	prepare(p);
	knobs(p);
	juce::AudioBuffer<float> sine(2, int(kRate * 0.5));
	for (int i = 0; i < sine.getNumSamples(); ++i)
		for (int ch = 0; ch < 2; ++ch)
			sine.setSample(ch, i, float(std::sin(2 * juce::MathConstants<double>::pi * 1000 * i / kRate)));
	run(p, sine);
	std::printf("  a full-scale sine on preset 00: meter U25 %02X (active low; left bits 7-4, right 3-0: -32, -12, -3, CLIP)\n", p.display().u25);
	return 0;
}

// --states DIR N...: for each factory preset N, the plugin as reinitialized with N picked on the
// wheel and loaded with its push, saved in Lemus's own wrapper (host/LemusProcessor.cpp) as
// DIR/pNN.state, for lemus-render and Lemus AB scenes.
int writeStates(const juce::MemoryBlock &rom, const juce::MemoryBlock &font, const juce::File &dir, const std::vector<int> &presets)
{
	dir.createDirectory();
	int bad = 0;
	for (const int n : presets) {
		QV2Processor p(&rom, &font);
		prepare(p);
		const auto shown = pick(p, n);
		if (!shown.startsWith(juce::String::formatted("PROG: Preset %02d", n))) {
			std::printf("  preset %d: the LCD shows |%s|\n", n, shown.toRawUTF8());
			++bad;
			continue;
		}
		juce::MemoryBlock inner;
		p.getStateInformation(inner);
		juce::ValueTree outer("LEMUS");
		outer.setProperty("version", 1, nullptr);
		outer.setProperty("savedBy", "qv2plugintest", nullptr);
		outer.setProperty("machine", "qv2", nullptr);
		outer.setProperty("state", inner, nullptr);
		juce::MemoryBlock out;
		juce::MemoryOutputStream stream(out, false);
		outer.writeToStream(stream);
		stream.flush();
		const auto file = dir.getChildFile(juce::String::formatted("p%02d.state", n));
		if (!file.replaceWithData(out.getData(), out.getSize()))
			++bad;
		std::printf("  %s  |%s|\n", file.getFileName().toRawUTF8(), shown.toRawUTF8());
	}
	return bad ? 1 : 0;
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
	check(got == want, "one of 65,535 bytes goes out whole; one a byte longer is dropped up to its F7, and none of it is read as notes");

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

// A DAW: its tempo, and its place as it plays.
struct Daw final : juce::AudioPlayHead {
	bool playing = false;
	double ppq = 0, bpm = 120;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo i;
		i.setIsPlaying(playing);
		i.setPpqPosition(ppq);
		i.setBpm(bpm);
		i.setTimeSignature(TimeSignature{4, 4});
		return i;
	}
};

template <typename View>
void clickSync(View &view)
{
	const auto at = view.syncPillForTests();
	const auto now = juce::Time::getCurrentTime();
	view.mouseDown({juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &view, &view, now, at, now, 1, false});
}

// A session as one saved before it had SYNC.
template <typename P>
juce::MemoryBlock withoutSync(P &p)
{
	juce::MemoryBlock state;
	p.getStateInformation(state);
	const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	juce::XmlElement *sync = nullptr;
	for (auto *e : xml->getChildIterator())
		if (e->getStringAttribute("id") == "sync")
			sync = e;
	check(sync != nullptr, "SYNC is saved");
	if (sync != nullptr)
		xml->removeChildElement(sync, true);
	juce::AudioProcessor::copyXmlToBinary(*xml, state);
	return state;
}

// SYNC: the DAW's tempo as MIDI clock (host/TempoClock.h), for the tap tempo delays.
void testSync(const juce::MemoryBlock &rom, const juce::MemoryBlock &font)
{
	std::printf("SYNC\n");
	Daw daw;
	const auto wait = [](QV2Processor &x, double seconds) { run(x, silence(int(kRate * seconds))); };
	// the first echo of a click, in ms
	const auto echo = [&](QV2Processor &x) {
		wait(x, 3);
		auto in = silence(int(kRate * 2));
		for (int i = 0; i < 40; ++i)
			for (int ch = 0; ch < 2; ++ch)
				in.setSample(ch, i, float(0.5 * std::sin(i * 0.6)));
		const auto out = run(x, in);
		const int from = x.getLatencySamples() + int(kRate * 0.02);
		const float peak = out.getMagnitude(0, from, out.getNumSamples() - from);
		int at = from;
		while (at < out.getNumSamples() - 1 && std::abs(out.getSample(0, at)) < 0.4f * peak)
			++at;
		return (at - x.getLatencySamples()) * 1000 / kRate;
	};
	const auto is = [](double ms, double bpm) { return std::abs(ms - 60000 / bpm) < 60000 / bpm * 0.006; }; // (it takes a tempo in whole BPM)
	// a tap tempo delay chosen by hand on the TYPE pages, its time a quarter
	const auto choose = [&](QV2Processor &x) {
		const auto turn = [&](int n) {
			for (int i = 0; i < std::abs(n); ++i) {
				x.turnWheel(n > 0 ? 1 : -1);
				wait(x, 0.05);
			}
			wait(x, 0.2);
		};
		const auto push = [&] {
			x.pushWheel(true);
			wait(x, 0.15);
			x.pushWheel(false);
			wait(x, 0.3);
		};
		press(x, 8);
		turn(-1);
		push();
		press(x, 4);
		wait(x, 2); // (it says it is converting the program's stereo routes)
		for (int i = 0; i < 10 && !lcd(x).contains("TAP TEMPO MONO"); ++i) {
			turn(1);
			wait(x, 0.3);
			for (int k = 0; k < 20 && lcd(x).trimEnd().endsWith("TYPE:"); ++k) // (it blinks)
				wait(x, 0.05);
		}
		check(lcd(x).contains("TAP TEMPO MONO"), "TAP TEMPO MONO DELAY is one of the types");
		push();
		wait(x, 1);
		press(x, 10);
	};
	QV2Processor p(&rom, &font);
	p.setPlayHead(&daw);
	prepare(p);
	check(p.synced(), "on in a new instance");
	wait(p, 8); // (256 clocks go by before the first beat it counts)
	choose(p);
	// as the unit does it (docs/firmware.md, "MIDI clock"): the delay gets a tempo as that is taken, and only then
	double ms = echo(p);
	check(std::abs(ms - 150) < 2, ("a tap tempo delay chosen after the tempo was taken keeps its own time: " + juce::String(ms, 1) + " ms at 120 BPM").toRawUTF8());
	const std::pair<double, double> tempos[] = {{122, 122}, {121, 122}, {97.3, 97.3}, {40, 40}, {200, 200}, {198, 200}, {60, 60}};
	for (const auto &[bpm, taken] : tempos) {
		daw.bpm = bpm;
		s_ccEvery = bpm == taken ? 0 : int(kRate / 4); // (something else on the MIDI line doesn't have it taken either)
		wait(p, 180 / bpm); // three beats
		ms = echo(p);
		s_ccEvery = 0;
		check(is(ms, taken), ("the DAW at " + juce::String(bpm, 1) + " BPM: " + juce::String(ms, 1) + " ms" + (bpm == taken ? "" : ", too near the last tempo to be taken")).toRawUTF8());
	}
	// and with something else on the MIDI line all the time, four times a second
	s_ccEvery = int(kRate / 4);
	daw.bpm = 120;
	wait(p, 4);
	ms = echo(p);
	check(is(ms, 120), ("the DAW at 120 BPM, controllers coming all the while: " + juce::String(ms, 1) + " ms").toRawUTF8());
	s_ccEvery = 0;
	// a steady tone through it doesn't move as the clock runs, the DAW playing or not
	juce::AudioBuffer<float> tone(2, int(kRate * 8));
	for (int i = 0; i < tone.getNumSamples(); ++i)
		for (int ch = 0; ch < 2; ++ch)
			tone.setSample(ch, i, 0.2f * float(std::sin(2 * juce::MathConstants<double>::pi * 1000 * i / kRate)));
	daw.playing = true;
	const auto held = run(p, tone);
	daw.playing = false;
	float moved = 0;
	for (int i = int(kRate * 5); i < held.getNumSamples(); ++i)
		moved = std::max(moved, std::abs(held.getSample(0, i) - held.getSample(0, i - 48 * 250)));
	check(rmsDb(held, int(kRate * 5), int(kRate * 8)) > -40 && moved < 0.002f, ("a steady tone through it stays as it is, " + juce::String(moved, 5) + " at most").toRawUTF8());

	// SYNC off: the delay stays as it is; and saved, it takes the tempo of the DAW it opens in
	p.params().getParameter("sync")->setValueNotifyingHost(0.0f);
	daw.bpm = 90;
	wait(p, 3);
	ms = echo(p);
	check(is(ms, 120), ("with SYNC off it stays at " + juce::String(ms, 1) + " ms as the DAW goes to 90 BPM").toRawUTF8());
	p.params().getParameter("sync")->setValueNotifyingHost(1.0f);
	wait(p, 4);
	juce::MemoryBlock state;
	p.getStateInformation(state);
	daw.bpm = 75;
	{
		QV2Processor again(&rom, &font);
		again.setPlayHead(&daw);
		prepare(again, &state);
		wait(again, 4);
		ms = echo(again);
		check(again.synced() && is(ms, 75), ("a session opened at 75 BPM: " + juce::String(ms, 1) + " ms").toRawUTF8());
		again.setPlayHead(nullptr);
	}
	const auto before = withoutSync(p);
	QV2Processor old(&rom, &font);
	old.setPlayHead(&daw);
	prepare(old, &before);
	wait(old, 4);
	ms = echo(old);
	check(!old.synced() && is(ms, 90), ("a session from before it had SYNC loads with it off, its delay as it was, " + juce::String(ms, 1) + " ms").toRawUTF8());
	{
		qv2::HardwareView view(old);
		clickSync(view);
	}
	check(old.synced(), "a click on SYNC turns it on");
	old.setPlayHead(nullptr);

	// the self-test as the DAW's tempo comes in: it took the clock for its MIDI loop, and cleared the MIDI program table
	daw.bpm = 300;
	const auto table = [&] { const auto &ram = p.unitForTests().board().ram(); return std::vector<uint8_t>(ram.begin() + 0x8c00, ram.begin() + 0x8c80); };
	const auto was = table();
	const auto pair = [&](bool down) {
		p.setKey(qv2::Board::kKeyProgram, down);
		p.setKey(qv2::Board::kKeyBlockRight, down);
	};
	p.setPowered(false);
	pair(true);
	powerOn(p);
	pair(false);
	wait(p, 1);
	juce::StringArray screens;
	for (int i = 0; i < 10 && !lcd(p).startsWith("PROG:"); ++i) {
		pair(true);
		wait(p, 0.2);
		pair(false);
		wait(p, 2.5);
		screens.add(lcd(p).trim());
	}
	check(screens.contains("CHECKSUM OK") && was == table(), "the self-test runs as without a clock, and leaves the MIDI program table");
	press(p, qv2::Board::kKeyProgram);
	wait(p, 1);
	choose(p);
	daw.bpm = 240;
	wait(p, 4);
	ms = echo(p);
	check(is(ms, 240), ("and after it the clock is back: " + juce::String(ms, 1) + " ms at 240 BPM").toRawUTF8());
	p.setPlayHead(nullptr);
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const juce::String snapshot = argc > 2 && juce::String(argv[1]) == "--snapshot" ? juce::String(argv[2]) : juce::String();
	lemus::Artwork artwork;
	if (argc > 4 && juce::String(argv[3]) == "--artwork") {
		const auto v = juce::JSON::parse(juce::String::fromUTF8(QV2Panel::panel_json, QV2Panel::panel_jsonSize));
		lemus::ArtworkSpec spec;
		spec.name = "qv2.svg";
		spec.plugin = "al-fx-quad2";
		for (const auto &l : *v["logos"].getArray())
			spec.places.push_back({l["place"].toString(), l["mark"].toString(), l["mark"].toString(), float(double(l["box"][2])), float(double(l["box"][3]))});
		lemus::RomSet roms;
		lemus::romfolder::addArtwork(roms, spec, lemus::romfolder::findAllArtwork(juce::File(argv[4]), spec));
		artwork = lemus::Artwork::load(roms, spec);
		std::printf("    artwork: %d marks from %s\n", int(artwork.marks().size()), argv[4]);
	}
	juce::MemoryBlock rom, font;
	if (!juce::File(QV2_ROM).loadFileAsData(rom) || !juce::File(QV2_LCD_ROM).loadFileAsData(font)) {
		std::printf("No ROMs at %s, %s: skipped.\n", QV2_ROM, QV2_LCD_ROM);
		return 0;
	}

	if (argc > 1 && juce::String(argv[1]) == "--levels") {
		float input = -1, output = -1;
		std::vector<int> presets;
		for (int i = 2; i < argc; ++i) {
			const juce::String a(argv[i]);
			if (a == "--input" && i + 1 < argc)
				input = juce::String(argv[++i]).getFloatValue();
			else if (a == "--output" && i + 1 < argc)
				output = juce::String(argv[++i]).getFloatValue();
			else
				presets.push_back(a.getIntValue());
		}
		return levels(rom, font, input, output, presets);
	}
	if (argc > 2 && juce::String(argv[1]) == "--states") {
		std::vector<int> presets;
		for (int i = 3; i < argc; ++i)
			presets.push_back(juce::String(argv[i]).getIntValue());
		return writeStates(rom, font, juce::File(argv[2]), presets);
	}

	std::printf("Boot\n");
	QV2Processor p(&rom, &font, artwork);
	prepare(p);
	check(p.romLoaded() && p.booted(), "the firmware boots, reinitialized");
	std::printf("    LCD |%s|\n", lcd(p).toRawUTF8());
	check(lcd(p).startsWith("PROG: Preset 00 \"Concert Hall"), "on preset 00, Concert Hall");
	if (snapshot.isNotEmpty()) {
		for (int i = 3; i + 1 < argc; ++i)
			if (juce::String(argv[i]) == "--program") {
				const int n = juce::String(argv[i + 1]).getIntValue();
				for (int k = 0; k < n; ++k) {
					p.turnWheel(1);
					run(p, silence(int(kRate * 0.12)));
				}
				run(p, silence(int(kRate * 0.3)));
				p.pushWheel(true);
				run(p, silence(int(kRate * 0.15)));
				p.pushWheel(false);
				run(p, silence(int(kRate * 0.8)));
			}
		qv2::HardwareView view(p);
		view.setBounds(0, 0, qv2::HardwareView::kWidth, qv2::HardwareView::kHeight);
		view.timerCallbackForTests();
		for (int i = 3; i < argc; ++i)
			if (juce::String(argv[i]) == "--rear")
				view.showRearForTests();
		for (int i = 3; i + 2 < argc; ++i)
			if (juce::String(argv[i]) == "--hover")
				view.hoverForTests({juce::String(argv[i + 1]).getFloatValue(), juce::String(argv[i + 2]).getFloatValue()});
		for (int i = 3; i < argc; ++i)
			if (juce::String(argv[i]) == "--help")
				view.showHelpForTests();

		float scale = 2.0f; // --scale S: drawn at S screen pixels a view pixel (2 by default)
		for (int i = 3; i + 1 < argc; ++i)
			if (juce::String(argv[i]) == "--scale")
				scale = juce::String(argv[i + 1]).getFloatValue();
		juce::Image img(juce::Image::ARGB, int(std::ceil(float(view.getWidth()) * scale)), int(std::ceil(float(view.getHeight()) * scale)), true);
		juce::Graphics g(img);
		g.addTransform(juce::AffineTransform::scale(scale));
		view.paintEntireComponent(g, true);
		juce::FileOutputStream os{juce::File(snapshot)};
		os.setPosition(0);
		os.truncate();
		juce::PNGImageFormat().writeImageToStream(img, os);
		std::printf("    panel drawn to %s\n", snapshot.toRawUTF8());
		return 0;
	}
	check(p.getLatencySamples() == 0, "no latency at 48 kHz (the unit's own rate)");

	std::printf("Sound\n");
	const auto in = riff(int(kRate * 2));
	const auto out = run(p, in, int(kRate * 4));
	const float wet = rmsDb(out, 0, int(kRate * 2)), tail = rmsDb(out, int(kRate * 2.5), int(kRate * 3));
	std::printf("    level %.1f dB, tail 0.5-1 s after %.1f dB\n", wet, tail);
	check(wet > -40, "the effects sound");
	check(tail > -120 && tail < wet, "with Concert Hall's tail after the input stops");
	{
		// an offline render (a bounce, lemus-render) of a just-loaded instance waits for the firmware
		QV2Processor fresh(&rom, &font);
		fresh.setNonRealtime(true);
		fresh.setRateAndBufferSizeDetails(kRate, kBlock);
		fresh.prepareToPlay(kRate, kBlock);
		const auto first = run(fresh, riff(kBlock * 4));
		check(rmsDb(first, 0, kBlock * 4) > -60, "rendered offline from load, it sounds from the first block");
	}
	{
		// a DAW that prepares at another rate while the firmware boots: the latency is that rate's at
		// once, and the boot prepares the unit at the newest rate
		QV2Processor fresh(&rom, &font);
		fresh.setRateAndBufferSizeDetails(kRate, kBlock);
		fresh.prepareToPlay(kRate, kBlock);
		fresh.prepareToPlay(44100.0, kBlock);
		const int during = fresh.getLatencySamples();
		fresh.waitForBoot();
		std::printf("    44.1 kHz latency %d while booting, the unit's %d\n", during, fresh.unitForTests().latency());
		check(during > 0 && during == qv2::Unit::latencyAt(44100.0) && fresh.unitForTests().latency() == during,
			  "prepared at 44.1 kHz while booting: that rate's latency at once, and the unit prepared at it");
	}
	{
		// NaN and Inf from the host are silence: the converters still hear the next audio (a NaN in
		// the input filters would hold the A/D at 0 for good, the reverb's tail hiding it a while)
		auto bad = riff(kBlock * 2);
		bad.setSample(0, 10, std::numeric_limits<float>::quiet_NaN());
		bad.setSample(1, 20, std::numeric_limits<float>::quiet_NaN());
		bad.setSample(1, 30, std::numeric_limits<float>::infinity());
		run(p, bad);
		juce::AudioBuffer<float> tone(2, int(kRate * 0.5));
		for (int i = 0; i < tone.getNumSamples(); ++i)
			for (int ch = 0; ch < 2; ++ch)
				tone.setSample(ch, i, 0.1f * float(std::sin(2 * juce::MathConstants<double>::pi * 1000 * i / kRate)));
		const auto after = run(p, tone);
		bool finite = true;
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < after.getNumSamples(); ++i)
				finite = finite && std::isfinite(after.getSample(ch, i));
		std::printf("    meter U25 %02X after them\n", p.display().u25);
		check(finite && (p.display().u25 & 0x88) == 0, "NaN and Inf in the input are silence: a -20 dBFS tone after them still lights both -32 dB LEDs");
		run(p, silence(int(kRate * 0.5)));
	}
	{
		// the meter: a left-only tone at -20 dBFS (the A/D at -20.8) lights the left -32 dB LED alone
		juce::AudioBuffer<float> tone(2, int(kRate * 0.5));
		tone.clear();
		for (int i = 0; i < tone.getNumSamples(); ++i)
			tone.setSample(0, i, 0.1f * float(std::sin(2 * juce::MathConstants<double>::pi * 1000 * i / kRate)));
		run(p, tone);
		std::printf("    meter U25 %02X\n", p.display().u25);
		check(p.display().u25 == 0x7F, "a left-only tone at -20 dBFS lights the left column's -32 dB LED (U25 bit 7) alone");
		run(p, silence(int(kRate * 0.5)));
	}

	std::printf("Wheel and keys\n");
	{
		// deferred selection, as reinitialized: the wheel picks, the push loads
		p.turnWheel(1);
		run(p, silence(int(kRate * 0.3)));
		std::printf("    LCD |%s|\n", lcd(p).toRawUTF8());
		check(lcd(p).contains("Preset 01"), "a detent up shows preset 01");
		p.pushWheel(true);
		run(p, silence(int(kRate * 0.15)));
		p.pushWheel(false);
		run(p, silence(int(kRate * 0.5)));
		check(lcd(p).contains("Bright Room"), "and the push loads it: Bright Room");
		press(p, qv2::Board::kKeyParameter);
		std::printf("    LCD |%s|\n", lcd(p).toRawUTF8());
		check(lcd(p).startsWith("DECAY:"), "PARAMETER shows the reverb's decay");
		check((p.display().u10 & 0x40) == 0, "with PARAMETER's LED lit");
		press(p, qv2::Board::kKeyProgram);
		check(lcd(p).startsWith("PROG:"), "PROGRAM goes back");
	}

	std::printf("Sleep\n");
	{
		{
			// a DAW's tuning SysEx at Play (universal real time, about 420 bytes) stays out of the
			// firmware; Alesis's own (a program dump request) goes in
			juce::MidiBuffer midi;
			std::vector<uint8_t> tuning(420, 0x10);
			tuning[0] = 0xf0, tuning[1] = 0x7f, tuning[2] = 0x7f, tuning[3] = 0x08, tuning.back() = 0xf7;
			midi.addEvent(tuning.data(), int(tuning.size()), 0);
			juce::AudioBuffer<float> block(2, kBlock);
			block.clear();
			p.processBlock(block, midi);
			const size_t foreign = p.unitForTests().board().midiInQueued();
			midi.clear();
			const uint8_t request[] = {0xf0, 0x00, 0x00, 0x0e, 0x0f, 0x03, 0x00, 0xf7};
			midi.addEvent(request, int(sizeof request), 0);
			block.clear();
			size_t reply = 0;
			for (int b = 0; b < 100; ++b) { // a second: the firmware answers with the program's dump
				block.clear();
				p.processBlock(block, midi); // the request in on the first, the firmware's MIDI out each
				for (const auto e : midi)
					reply += size_t(e.numBytes);
				midi.clear();
			}
			std::printf("    %zu bytes of the tuning dump queued for the UART; the request answered with %zu bytes\n", foreign, reply);
			check(foreign == 0 && reply > 0, "a DAW's 420-byte tuning SysEx stays out of the firmware; Alesis's dump request is answered");
			run(p, silence(int(kRate * 0.5)));
		}
		{
			// A long SysEx isn't cut off at MIDI IN: every byte goes on the line, so a program change
			// sent after it loads once the cable has carried them all. The biggest dump is 2.0x's dump
			// all: 200 programs of 314 bytes, the globals (23) and the program table (263), 63,086 bytes
			// (service manual 11.20; the firmware's own comes to 60,486, its programs 301 bytes each).
			// So 201 messages of 314 bytes, as a .syx bank: 63,114 bytes of Alesis's (F0 00 00 0E), for
			// the QuadraVerb 2 (0F), with an opcode it has no use for (7F).
			// The seconds until the LCD shows `text`, on a fresh unit with program changes on (MIDI
			// page 2: off after a reinitialization), given `msgs` in one block.
			auto loads = [&](const std::vector<juce::MidiMessage> &msgs, const char *text, double limit) {
				QV2Processor x(&rom, &font);
				prepare(x);
				press(x, qv2::Board::kKeyMidi);
				press(x, qv2::Board::kKeyPageRight);
				x.turnWheel(1); // MIDI PROGRAM CHANGE: ON
				run(x, silence(int(kRate * 0.3)));
				press(x, qv2::Board::kKeyProgram);
				juce::MidiBuffer midi;
				for (const auto &msg : msgs)
					midi.addEvent(msg, 0);
				for (int n = 0; n < int(kRate * limit); n += kBlock) {
					auto block = silence(kBlock);
					x.processBlock(block, midi);
					midi.clear();
					if (lcd(x).contains(text))
						return double(n + kBlock) / kRate;
				}
				return -1.0;
			};
			std::vector<uint8_t> one(314, 0x00);
			one[0] = 0xf0;
			one[3] = 0x0e; // F0 00 00 0E: Alesis
			one[4] = 0x0f;
			one[5] = 0x7f; // an opcode the firmware has no use for
			one.back() = 0xf7;
			std::vector<juce::MidiMessage> bank(201, juce::MidiMessage::createSysExMessage(one.data() + 1, int(one.size()) - 2));
			bank.push_back(juce::MidiMessage::programChange(1, 1));
			const double alone = loads({juce::MidiMessage::programChange(1, 1)}, "Preset 01", 2.0);
			const double late = loads(bank, "Preset 01", 25.0);
			const double cable = 201 * 314 * 10 / 31250.0;
			std::printf("    program change 1 alone: in %.2f s; after 201 SysEx of 314 bytes: %.2f s (the cable %.2f s more)\n", alone, late, cable);
			check(alone > 0 && std::abs(late - alone - cable) < 0.5,
			      "a program change after a 63 KB SysEx bank isn't lost: it loads once the bank is through, about 20.2 s later");
		}
		check(p.params().getParameter("hiss") == nullptr, "no HISS setting: the hiss is always there");
		check(p.params().getParameter("inputL")->getCurrentValueAsText() == "3.33" && p.params().getParameter("output")->getCurrentValueAsText() == "5.45",
			  "the knobs read on their printed 0-10 scale to two decimals (INPUT 3.33, OUTPUT 5.45)");
		const auto quiet = run(p, silence(int(kRate * 24)));
		check(p.asleep(), "asleep once the tail has gone");
		const float awake = rmsDb(quiet, int(kRate * 12), int(kRate * 13)), after = rmsDb(quiet, int(kRate * 22), int(kRate * 24));
		std::printf("    idle %.1f dBFS awake (the tail gone), %.1f dBFS asleep\n", awake, after);
		check(after > -140 && std::abs(after - awake) < 3, "and the hiss goes on at its level");
		run(p, riff(kBlock * 4));
		check(!p.asleep(), "input wakes it");
	}

	std::printf("Session\n");
	juce::MemoryBlock state;
	p.getStateInformation(state);
	QV2Processor q(&rom, &font);
	prepare(q, &state);
	std::printf("    LCD |%s|\n", lcd(q).toRawUTF8());
	check(q.booted() && lcd(q).contains("Bright Room"), "a session load boots from its RAM, on its program");

	std::printf("Determinism\n");
	QV2Processor a(&rom, &font), b(&rom, &font);
	prepare(a, &state);
	prepare(b, &state);
	const auto ra = run(a, in), rb = run(b, in);
	bool same = true;
	for (int ch = 0; ch < 2; ++ch)
		same = same && std::memcmp(ra.getReadPointer(ch), rb.getReadPointer(ch), sizeof(float) * size_t(ra.getNumSamples())) == 0;
	check(same, "the same session and input give the same output, bit for bit");

	std::printf("Layouts\n");
	{
		const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
		auto layout = [](juce::AudioChannelSet i, juce::AudioChannelSet o) {
			juce::AudioProcessor::BusesLayout l;
			l.inputBuses.add(i);
			l.outputBuses.add(o);
			return l;
		};
		bool all = true;
		for (const auto &i : {mono, stereo})
			for (const auto &o : {mono, stereo})
				all = all && a.checkBusesLayoutSupported(layout(i, o));
		check(all, "mono or stereo in, mono or stereo out");
	}

	std::printf("Footswitch\n");
	{
		const auto ledBypass = [&] { return (a.display().u10 & 0x01) == 0; };
		const bool before = ledBypass();
		a.setFootswitch(1, true);
		run(a, silence(int(kRate * 0.3)));
		a.setFootswitch(1, false);
		run(a, silence(int(kRate * 0.3)));
		check(ledBypass() != before, "the BYPASS footswitch toggles bypass (its LED)");
		a.setFootswitch(1, true);
		run(a, silence(int(kRate * 0.3)));
		a.setFootswitch(1, false);
		run(a, silence(int(kRate * 0.3)));
		check(ledBypass() == before, "and back");
	}

	std::printf("Stress\n");
	{
		juce::Random rng(7);
		bool finite = true;
		float peak = 0;
		for (int round = 0; round < 12; ++round) {
			for (auto *param : a.getParameters())
				param->setValueNotifyingHost(rng.nextFloat());
			const int key = rng.nextInt(16);
			a.setKey(key, true);
			for (int w = 0; w < 5; ++w)
				a.turnWheel(rng.nextBool() ? 1 : -1);
			auto chunk = run(a, in, 0);
			a.setKey(key, false);
			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < chunk.getNumSamples(); ++i) {
					const float x = chunk.getSample(ch, i);
					finite = finite && std::isfinite(x);
					peak = std::max(peak, std::abs(x));
				}
		}
		std::printf("    peak %.1f dBFS\n", 20 * std::log10(peak + 1e-30f));
		check(finite, "random knobs, keys and wheel for 24 s: the output stays finite");
		check(peak <= 6.05f, "and within the output stages' swing (10.5 V, +15.6 dBFS)");
		for (auto *param : a.getParameters())
			param->setValueNotifyingHost(param->getDefaultValue());
	}

	std::printf("Long run\n");
	{
		bool finite = true;
		float peak = 0;
		for (int k = 0; k < 30; ++k) {
			const auto chunk = run(b, in);
			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < chunk.getNumSamples(); ++i) {
					finite = finite && std::isfinite(chunk.getSample(ch, i));
					peak = std::max(peak, std::abs(chunk.getSample(ch, i)));
				}
		}
		check(finite && peak <= 6.05f, "60 s of playing: finite, no runaway");
	}

	std::printf("Readouts and the display\n");
	{
		// each knob's readout typed back gives the same setting (tests/plugin.cpp, testTypedValues)
		bool same = true;
		for (const char *id : {"inputL", "inputR", "output"}) {
			auto *param = b.params().getParameter(id);
			for (const float v : {0.0f, 0.1f, 0.333f, 0.545f, 0.777f, 1.0f}) {
				const auto text = param->getText(v, 0);
				same = same && std::abs(param->getValueForText(text) - v) < 0.0006f;
			}
		}
		check(same, "each knob's readout typed back gives the same setting");
		// the LCD's address counter wraps as the HD44780's (common_gotchas.md, "LCD line 2 stale")
		qv2::Hd44780 lcd;
		auto at = [&](uint8_t cmd, int after) {
			lcd.write(false, uint8_t(0x80 | after));
			lcd.write(false, cmd);
			lcd.write(true, 'x');
			return lcd.addr;
		};
		lcd.write(false, 0x38); // 2 lines
		const bool up = at(0x06, 0x27) == 0x40 && at(0x06, 0x67) == 0x00;
		const bool down = at(0x04, 0x40) == 0x27 && at(0x04, 0x00) == 0x67;
		lcd.write(false, 0x30); // 1 line
		const bool one = at(0x06, 0x4f) == 0x00 && at(0x04, 0x00) == 0x4f;
		check(up && down && one, "the LCD's address wraps as the HD44780's: 27h to 40h and 67h to 00h with two lines (and back), 4Fh to 00h with one");
	}

	std::printf("Power\n");
	b.setPowered(false);
	const auto off = run(b, in);
	check(off.getMagnitude(0, off.getNumSamples()) == 0.0f, "POWER off: silent");
	const auto on = powerOn(b);
	std::printf("    the program on the LCD %.2f s after POWER on; with a tone at -15 dBFS playing in, the output meanwhile peaks at %.1f dBFS, first sound at %.2f s\n", on.seconds, 20 * std::log10(on.peak + 1e-30f), on.firstSound);
	// silent until the firmware loads its first DSP program, 0.16 s in (the output amplifier's
	// power-up mute, R116 and C49 on sheet 2, opens about 0.07 s after reset, before that), then the
	// program's sound while the banner shows
	check(on.banner && on.firstSound >= 0.15 && on.firstSound < 0.3 && on.seconds > 1.0 && on.seconds < 1.6,
	      "POWER on boots in real time: silent until the firmware loads its first program (0.16 s), the banner, then the program about 1.3 s in");
	check(b.booted() && lcd(b).contains("Bright Room"), "POWER on: boots from the RAM the battery kept");

	// The service manual's self-test (§7.10): PROGRAM and BLOCK right held through the power-on (the
	// panel latches them), then the pair pressed together for each next test.
	const auto ramBefore = b.unitForTests().board().ram();
	b.setPowered(false);
	b.setKey(qv2::Board::kKeyProgram, true);
	b.setKey(qv2::Board::kKeyBlockRight, true);
	powerOn(b);
	check(b.booted() && lcd(b).startsWith("TEST FRONT PANEL LEDS"), "POWER on holding PROGRAM and BLOCK right: the self-test, its LEDs first");
	b.setKey(qv2::Board::kKeyProgram, false);
	b.setKey(qv2::Board::kKeyBlockRight, false);
	run(b, silence(int(kRate * 1.0)));
	juce::StringArray screens;
	for (int i = 0; i < 10 && !lcd(b).startsWith("PROG:"); ++i) {
		b.setKey(qv2::Board::kKeyProgram, true);
		b.setKey(qv2::Board::kKeyBlockRight, true);
		run(b, silence(int(kRate * 0.2)));
		b.setKey(qv2::Board::kKeyProgram, false);
		b.setKey(qv2::Board::kKeyBlockRight, false);
		run(b, silence(int(kRate * 2.5)));
		screens.add(lcd(b).trim());
	}
	std::printf("    %s\n", screens.joinIntoString(" / ").toRawUTF8());
	check(screens.contains("TEST SWITCHES AND ENCODER...") && screens.contains("CHECKSUM OK"), "the pair steps through the switches, MIDI, optical, sample hardware and the ROM checksum (OK)");
	check(lcd(b).startsWith("PROG: Preset 00"), "the pair after the checksum leaves it, on preset 00 (the firmware's exit clears the program's place, 1B54h)");
	b.setPowered(false);
	powerOn(b);
	const bool back = b.booted() && pick(b, 1).contains("Bright Room");
	int changed = 0;
	for (size_t i = 0; i < ramBefore.size(); ++i)
		changed += ramBefore[i] != b.unitForTests().board().ram()[i];
	std::printf("    %d bytes of RAM differ from before the test\n", changed);
	check(back && changed <= 8, "power on again and Bright Room picked: the RAM is as before the test (the programs kept), a few working bytes aside");

	// The reinitialization (service manual §7): PROGRAM, COMPARE and BLOCK left held through the
	// power-on; the RAM as a new unit's.
	b.setPowered(false);
	for (const int k : {qv2::Board::kKeyProgram, qv2::Board::kKeyCompare, qv2::Board::kKeyBlockLeft})
		b.setKey(k, true);
	powerOn(b);
	for (const int k : {qv2::Board::kKeyProgram, qv2::Board::kKeyCompare, qv2::Board::kKeyBlockLeft})
		b.setKey(k, false);
	run(b, silence(int(kRate * 1.0)));
	QV2Processor fresh(&rom, &font);
	prepare(fresh);
	int unlikeNew = 0, unlikeBefore = 0;
	for (size_t i = 0; i < ramBefore.size(); ++i) {
		unlikeNew += fresh.unitForTests().board().ram()[i] != b.unitForTests().board().ram()[i];
		unlikeBefore += ramBefore[i] != b.unitForTests().board().ram()[i];
	}
	std::printf("    %d bytes of RAM differ from a new unit's, %d from before\n", unlikeNew, unlikeBefore);
	check(lcd(b).startsWith("PROG: Preset 00") && unlikeNew <= 8 && unlikeBefore > 100,
	      "POWER on holding PROGRAM, COMPARE and BLOCK left reinitializes: the RAM as a new unit's");

	std::printf("MIDI OUT\n");
	{
		QV2Processor x(&rom, &font);
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { x.midiOutBytes(b, n, m); }, QV2Processor::kMaxSysex);
	}
	{
		// The unit's biggest message is a program's dump, 301 bytes: its dump of all memory is one
		// message a program (see the long SysEx at MIDI IN above). A program dump request (F0 00 00 0E
		// 0F 03 00 F7) is answered with one, and the host gets it whole, with nothing else.
		QV2Processor x(&rom, &font);
		prepare(x);
		MidiEvents out;
		juce::MidiBuffer midi;
		const uint8_t request[] = {0xf0, 0x00, 0x00, 0x0e, 0x0f, 0x03, 0x00, 0xf7};
		midi.addEvent(request, int(sizeof request), 0);
		for (int b = 0; b < 100; ++b) {
			auto block = silence(kBlock);
			x.processBlock(block, midi);
			for (const auto e : midi)
				out.emplace_back(e.data, e.data + e.numBytes);
			midi.clear();
		}
		const std::vector<uint8_t> head = {0xf0, 0x00, 0x00, 0x0e, 0x0f, 0x02, 0x00};
		const bool one = out.size() == 1 && out[0].size() == 301 && std::equal(head.begin(), head.end(), out[0].begin()) && out[0].back() == 0xf7 &&
		                 std::all_of(out[0].begin() + 1, out[0].end() - 1, [](uint8_t b) { return b < 0x80; });
		std::printf("  %zu events, the first %zu bytes\n", out.size(), out.empty() ? size_t(0) : out[0].size());
		check(one, "a program dump request is answered with one SysEx, F0 00 00 0E 0F 02 00, 301 bytes to F7, and nothing else");
	}

	testSync(rom, font);

	std::printf(g_failures ? "\n%d FAILED\n" : "\nAll passed.\n", g_failures);
	return g_failures ? 1 : 0;
}
