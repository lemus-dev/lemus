// Headless test of the H3000-SE's processor: it boots reinitialized as at the factory, a program
// sounds at unity, the keypad and the soft keys work, the session keeps the NVRAM, the unit sleeps
// and wakes, POWER (off: the input straight through; on: the boot in real time, FUNCTION's
// questions), and the same input gives the same output.
// Needs the ROMs from the private folder (H3000_ROM_DIR).
//
//   h3000plugintest [--snapshot out.png [--artwork FOLDER] [--hover X Y] [--help] [--program N] [--scale S] [--sine]]
//   h3000plugintest --levels [N...]   in against out on programs N (the ones in the manual's list by default)
#include "HardwareView.h"
#include "H3000Panel.h"
#include "PluginProcessor.h"
#include "host/Roms.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace h3000;

namespace {

int g_failures = 0;
void check(bool ok, const char *what)
{
	std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++g_failures;
}

double g_rate = 48000.0;
constexpr int kBlock = 480;

// A plucked riff: decaying harmonic notes, 4 a second.
juce::AudioBuffer<float> riff(int samples)
{
	static const double notes[] = {220.0, 261.63, 329.63, 392.0};
	juce::AudioBuffer<float> b(2, samples);
	for (int i = 0; i < samples; ++i) {
		const double t = i / g_rate, step = t / 0.25, u = (step - std::floor(step)) * 0.25;
		double v = 0;
		for (int h = 1; h <= 6; ++h)
			v += std::sin(2 * juce::MathConstants<double>::pi * notes[int(step) % 4] * h * u) / (h * h);
		v *= 0.25 * std::exp(-u * 9);
		b.setSample(0, i, float(v));
		b.setSample(1, i, float(v));
	}
	return b;
}

juce::AudioBuffer<float> sine(int samples, double hz, double dbfs)
{
	juce::AudioBuffer<float> b(2, samples);
	const double a = std::pow(10.0, dbfs / 20) * std::sqrt(2.0); // dbfs RMS
	for (int i = 0; i < samples; ++i) {
		const float v = float(a * std::sin(2 * juce::MathConstants<double>::pi * hz * i / g_rate));
		b.setSample(0, i, v);
		b.setSample(1, i, v);
	}
	return b;
}

juce::AudioBuffer<float> silence(int samples)
{
	juce::AudioBuffer<float> b(2, samples);
	b.clear();
	return b;
}

juce::AudioBuffer<float> run(H3000Processor &p, const juce::AudioBuffer<float> &in, int extra = 0)
{
	const int n = in.getNumSamples() + extra;
	juce::AudioBuffer<float> out(2, n);
	out.clear();
	juce::MidiBuffer midi;
	for (int at = 0; at < n; at += kBlock) {
		midi.clear();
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

// One block with `msg` at its start, then `after` seconds of silence.
void sendMidi(H3000Processor &p, const juce::MidiMessage &msg, double after)
{
	juce::AudioBuffer<float> block(2, kBlock);
	block.clear();
	juce::MidiBuffer midi;
	midi.addEvent(msg, 0);
	p.processBlock(block, midi);
	run(p, silence(int(g_rate * after)));
}

float rmsDb(const juce::AudioBuffer<float> &b, int from, int to, int channel = -1)
{
	double s = 0;
	int n = 0;
	for (int ch = 0; ch < 2; ++ch) {
		if (channel >= 0 && ch != channel)
			continue;
		for (int i = from; i < to; ++i)
			s += double(b.getSample(ch, i)) * b.getSample(ch, i);
		n += to - from;
	}
	return float(10 * std::log10(s / double(n) + 1e-30));
}

juce::String lcd(const H3000Processor &p, int line)
{
	const auto d = p.display();
	juce::String s;
	for (int i = 0; i < kLcdColumns; ++i)
		s += juce::String::charToString(juce::juce_wchar(d.text[line][i] >= 0x20 && d.text[line][i] < 0x7f ? d.text[line][i] : '#'));
	return s;
}

void prepare(H3000Processor &x, const juce::MemoryBlock *state = nullptr)
{
	x.setRateAndBufferSizeDetails(g_rate, kBlock);
	if (state != nullptr)
		x.setStateInformation(state->getData(), int(state->getSize()));
	x.waitForBoot();
	x.prepareToPlay(g_rate, kBlock);
	run(x, silence(kBlock * 10));
}

// POWER on, then the boot in real time, as the audio thread runs it, with `in` (silence if null)
// into it: until the LCD shows `program` on its first line with K1 energized (at most 15 s). The
// seconds until the LCD first shows anything and until the program is in; meanwhile the output's
// peak, its level against the input's (dB), and whether the unit fell asleep on the way.
struct PowerOn {
	double shown = -1, in = -1;
	float peak = 0;
	double gain = 0;
	bool slept = false;
	juce::String first; // the LCD's first line when it first showed
};
PowerOn powerOn(H3000Processor &x, const char *program, const juce::AudioBuffer<float> *in = nullptr)
{
	x.setPowered(true);
	x.waitForBoot();
	PowerOn r;
	double eIn = 0, eOut = 0;
	for (int n = 0; n < int(g_rate * 15); n += kBlock) {
		juce::AudioBuffer<float> block(2, kBlock);
		block.clear();
		if (in != nullptr)
			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < kBlock; ++i)
					block.setSample(ch, i, in->getSample(ch, (n + i) % in->getNumSamples()));
		const auto out = run(x, block);
		const auto d = x.display();
		const auto top = lcd(x, 0), bottom = lcd(x, 1);
		const double t = double(n + kBlock) / g_rate;
		if (r.shown < 0 && d.on && (top.trim().isNotEmpty() || bottom.trim().isNotEmpty())) {
			r.shown = t;
			r.first = top.trim();
		}
		if (top.startsWith(program) && d.relay) {
			r.in = t;
			break;
		}
		r.peak = std::max(r.peak, out.getMagnitude(0, out.getNumSamples()));
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < kBlock; ++i) {
				eIn += double(block.getSample(ch, i)) * block.getSample(ch, i);
				eOut += double(out.getSample(ch, i)) * out.getSample(ch, i);
			}
		r.slept = r.slept || x.asleep();
	}
	r.gain = 10 * std::log10((eOut + 1e-30) / (eIn + 1e-30));
	return r;
}

void press(H3000Processor &x, int key, double hold = 0.12)
{
	x.setKey(key, true);
	run(x, silence(int(g_rate * hold)));
	x.setKey(key, false);
	run(x, silence(int(g_rate * 0.3)));
}

// The keypad's keys (core/board.h numbering): digits 0-9, then ENT.
const int kDigit[10] = {0 * 8 + 4, 3 * 8 + 0, 3 * 8 + 4, 3 * 8 + 1, 5 * 8 + 0, 5 * 8 + 4, 5 * 8 + 1, 4 * 8 + 0, 4 * 8 + 4, 4 * 8 + 1};
constexpr int kEnt = 0 * 8 + 5;

// Program n loaded as a hand does it: PROGRAM, its number, ENT. The LCD's first line after, or
// (`selected`) as the number was typed: "Selected Program : [nnn] NAME".
juce::String load(H3000Processor &p, int n, juce::String *selected = nullptr)
{
	press(p, Board::kKeyProgram);
	for (const char c : std::to_string(n))
		press(p, kDigit[c - '0']);
	if (selected != nullptr)
		*selected = lcd(p, 0);
	press(p, kEnt);
	run(p, silence(int(g_rate * 1.5)));
	return lcd(p, 0);
}

struct Images {
	juce::MemoryBlock os, app1, app2, sv, font;
	H3000Processor::Images ptrs() const { return {&os, &app1, &app2, &sv, &font}; }
	bool load(const juce::File &dir)
	{
		return dir.getChildFile("h3000se_216_rom1.bin").loadFileAsData(os) && dir.getChildFile("h3000se_216_rom2.bin").loadFileAsData(app1) &&
		       dir.getChildFile("h3000se_216_rom3.bin").loadFileAsData(app2) && dir.getChildFile("h3000se_216_sv.bin").loadFileAsData(sv) &&
		       dir.getChildFile("hd44780_a00.bin").loadFileAsData(font);
	}
};

// --levels [N...]: in against out on programs N: the riff at -18 dBFS RMS, the output's level over
// the riff against the input's (RULES.md: an effect at unity, a nominal input at -18 dBFS).
int levels(const Images &im, std::vector<int> programs)
{
	if (programs.empty())
		programs = {100, 101, 104, 110, 111, 112, 113, 200, 210, 222, 230, 300, 400, 500, 600, 700, 704};
	auto in = riff(int(g_rate * 3));
	in.applyGain(std::pow(10.0f, (-18.0f - rmsDb(in, 0, in.getNumSamples())) / 20.0f));
	H3000Processor p(im.ptrs());
	prepare(p);
	for (const int n : programs) {
		const auto name = load(p, n);
		const auto out = run(p, in, int(g_rate));
		std::printf("  %3d  %-24s  out %6.1f dBFS (L %6.1f R %6.1f) against in -18.0, tail %6.1f\n", n, name.substring(0, 24).toRawUTF8(),
		            rmsDb(out, 0, in.getNumSamples()), rmsDb(out, 0, in.getNumSamples(), 0), rmsDb(out, 0, in.getNumSamples(), 1),
		            rmsDb(out, in.getNumSamples(), out.getNumSamples()));
	}
	return 0;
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

// SYNC: the DAW's tempo as MIDI clock (host/TempoClock.h), for the programs that keep time by it.
void testSync(const Images &im)
{
	std::printf("SYNC\n");
	Daw daw;
	const auto wait = [](H3000Processor &x, double seconds) { run(x, silence(int(g_rate * seconds))); };
	// the first echo of a click, in ms
	const auto echo = [&](H3000Processor &x) {
		wait(x, 4);
		auto in = silence(int(g_rate * 2));
		for (int i = 0; i < 40; ++i)
			for (int ch = 0; ch < 2; ++ch)
				in.setSample(ch, i, float(0.5 * std::sin(i * 0.6)));
		const auto out = run(x, in);
		const int from = x.getLatencySamples() + int(g_rate * 0.1);
		const float peak = out.getMagnitude(0, from, out.getNumSamples() - from);
		int at = from;
		while (at < out.getNumSamples() - 1 && std::abs(out.getSample(0, at)) < 0.4f * peak)
			++at;
		return (at - x.getLatencySamples()) * 1000 / g_rate;
	};
	const auto is = [](double ms, double bpm) { return std::abs(ms - 60000 / bpm) < 60000 / bpm * 0.006; };
	H3000Processor p(im.ptrs());
	p.setPlayHead(&daw);
	prepare(p);
	check(p.synced(), "on in a new instance");
	load(p, 696);
	std::printf("    LCD |%s|\n", lcd(p, 0).toRawUTF8());
	for (const double bpm : {120.0, 97.3, 60.0, 174.0}) {
		daw.bpm = bpm;
		wait(p, 12); // (it comes within 2 % in two beats, and closes in over a few seconds)
		const double ms = echo(p);
		check(is(ms, bpm), ("696 MIDIPLEX, the DAW at " + juce::String(bpm, 1) + " BPM: an echo at " + juce::String(ms, 1) + " ms").toRawUTF8());
	}
	wait(p, 45);
	check(p.asleep(), "at a steady tempo it goes to sleep, the clock running");
	daw.bpm = 150;
	wait(p, 12);
	const double woken = echo(p);
	check(is(woken, 150), ("a new tempo reaches it asleep: " + juce::String(woken, 1) + " ms at 150 BPM").toRawUTF8());
	p.params().getParameter("sync")->setValueNotifyingHost(0.0f);
	daw.bpm = 90;
	wait(p, 6);
	double ms = echo(p);
	check(is(ms, 150), ("with SYNC off it stays at " + juce::String(ms, 1) + " ms as the DAW goes to 90 BPM").toRawUTF8());
	p.params().getParameter("sync")->setValueNotifyingHost(1.0f);
	const auto before = withoutSync(p);
	H3000Processor old(im.ptrs());
	old.setPlayHead(&daw);
	prepare(old, &before);
	wait(old, 6);
	ms = echo(old);
	check(!old.synced() && is(ms, 150), ("a session from before it had SYNC loads with it off, its delay as it was, " + juce::String(ms, 1) + " ms").toRawUTF8());
	{
		HardwareView view(old);
		clickSync(view);
	}
	check(old.synced(), "a click on SYNC turns it on");
	old.setPlayHead(nullptr);
	p.setPlayHead(nullptr);
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const juce::String snapshot = argc > 2 && juce::String(argv[1]) == "--snapshot" ? juce::String(argv[2]) : juce::String();
	lemus::Artwork artwork;
	if (argc > 4 && juce::String(argv[3]) == "--artwork") {
		const auto v = juce::JSON::parse(juce::String::fromUTF8(H3000Panel::panel_json, H3000Panel::panel_jsonSize));
		lemus::ArtworkSpec spec;
		spec.name = "h3000.svg";
		spec.plugin = "ev-fx-3000";
		for (const auto &l : *v["logos"].getArray())
			spec.places.push_back({l["place"].toString(), l["mark"].toString(), l["mark"].toString(), float(double(l["box"][2])), float(double(l["box"][3]))});
		lemus::RomSet roms;
		lemus::romfolder::addArtwork(roms, spec, lemus::romfolder::findAllArtwork(juce::File(argv[4]), spec));
		artwork = lemus::Artwork::load(roms, spec);
		std::printf("    artwork: %d marks from %s\n", int(artwork.marks().size()), argv[4]);
	}
	Images im;
	if (!im.load(juce::File(H3000_ROM_DIR))) {
		std::printf("No ROMs in %s: skipped.\n", H3000_ROM_DIR);
		return 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--levels") {
		std::vector<int> programs;
		for (int i = 2; i < argc; ++i)
			programs.push_back(juce::String(argv[i]).getIntValue());
		return levels(im, programs);
	}

	std::printf("Boot\n");
	H3000Processor p(im.ptrs(), artwork);
	prepare(p);
	check(p.romLoaded() && p.hasPresetsRom() && p.booted(), "the OS boots, reinitialized");
	std::printf("    LCD |%s|\n        |%s|\n", lcd(p, 0).toRawUTF8(), lcd(p, 1).toRawUTF8());
	check(lcd(p, 0).startsWith("100 DIATONIC SHIFT"), "on program 100, DIATONIC SHIFT");
	check(p.display().relay, "LINE in: K1 energized, its lamp lit");
	if (snapshot.isNotEmpty()) {
		for (int i = 3; i + 1 < argc; ++i)
			if (juce::String(argv[i]) == "--program")
				load(p, juce::String(argv[i + 1]).getIntValue());
		for (int i = 3; i < argc; ++i)
			if (juce::String(argv[i]) == "--sine")
				run(p, sine(int(g_rate * 0.5), 220, -12));
		HardwareView view(p);
		view.setBounds(0, 0, HardwareView::kWidth, HardwareView::kHeight);
		view.timerCallbackForTests();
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

	std::printf("Sound\n");
	{
		const int lat = p.getLatencySamples();
		std::printf("    latency %d samples at %.0f Hz\n", lat, g_rate);
		check(lat > 0 && lat < 200, "the converters' and resamplers' latency is reported");
		// a sine on 100 DIATONIC SHIFT: wet only, both voices; the factory's levels give unity
		const auto in = sine(int(g_rate * 2), 220, -18);
		const auto out = run(p, in);
		const float l = rmsDb(out, int(g_rate), int(g_rate * 2), 0), r = rmsDb(out, int(g_rate), int(g_rate * 2), 1);
		std::printf("    220 Hz at -18 dBFS: out L %.1f R %.1f dBFS\n", l, r);
		check(std::abs(l + 18) < 1.5f && std::abs(r + 18) < 1.5f, "about unity at the factory's levels (-8 dB in and out)");
		check(p.display().meter[0] >= 5 && p.display().meter[0] <= 8, "the INPUT LEVELS bars show it");
	}

	std::printf("Keys\n");
	{
		const auto name = load(p, 222);
		std::printf("    LCD |%s|\n", name.toRawUTF8());
		check(name.startsWith("222 FLANGER"), "PROGRAM, 2 2 2, ENT: 222 FLANGER");
		const auto out = run(p, riff(int(g_rate * 2)));
		check(rmsDb(out, 0, out.getNumSamples()) > -40, "it sounds");
		juce::String selected;
		const auto preset = load(p, 704, &selected);
		std::printf("    LCD |%s|\n        |%s|\n", selected.toRawUTF8(), preset.toRawUTF8());
		check(selected.contains("[704] ANGEL HAIR") && preset.startsWith("704 "), "704 ANGEL HAIR, from the presets EPROM");
		load(p, 222);
	}

	std::printf("MIDI\n");
	{
		// as reinitialized: Omni on, program change on, by ID (the manual's "Load the program with
		// the same number as the MIDI program number")
		sendMidi(p, juce::MidiMessage::programChange(1, 100), 2.0);
		std::printf("    LCD |%s|\n", lcd(p, 0).toRawUTF8());
		check(lcd(p, 0).startsWith("100 DIATONIC SHIFT"), "a program change 100 loads 100 DIATONIC SHIFT");
		load(p, 222);

		// A long SysEx isn't cut off at MIDI IN: every byte goes on the line, so a program change
		// sent after it loads once the cable has carried them all. A dump is Intel HEX lines in
		// SysEx, 32 bytes in 77 characters (the unit's own DumpEdit and Dump Pre, measured), and the
		// user programs live in the 8K NVRAM (docs/firmware.md): all of it is 256 lines, 19.7 KB.
		// So 20,000 bytes of Eventide's (F0 1C 60), for device 99: the OS answers device 0 only.
		// The seconds until the LCD shows `program`, on a fresh unit given `msgs` in one block.
		auto loads = [&](const std::vector<juce::MidiMessage> &msgs, const char *program, double limit) {
			H3000Processor q(im.ptrs());
			prepare(q);
			juce::MidiBuffer midi;
			for (const auto &m : msgs)
				midi.addEvent(m, 0);
			for (int n = 0; n < int(g_rate * limit); n += kBlock) {
				juce::AudioBuffer<float> block(2, kBlock);
				block.clear();
				q.processBlock(block, midi);
				midi.clear();
				if (lcd(q, 0).startsWith(program))
					return double(n + kBlock) / g_rate;
			}
			return -1.0;
		};
		std::vector<uint8_t> big(20000, 0x00);
		big[0] = 0xf0;
		big[1] = 0x1c;
		big[2] = 0x60;
		big[3] = 99; // a device number not this unit's
		big.back() = 0xf7;
		const auto bigSx = juce::MidiMessage::createSysExMessage(big.data() + 1, int(big.size()) - 2);
		const double alone = loads({juce::MidiMessage::programChange(1, 101)}, "101 ", 3.0);
		const double late = loads({bigSx, juce::MidiMessage::programChange(1, 101)}, "101 ", 12.0);
		const double cable = double(big.size()) * 10 / 31850; // the board's 31.85 kbaud
		std::printf("    program change 101 alone: in %.2f s; after 20,000 bytes of SysEx: %.2f s (the cable %.2f s more)\n", alone, late, cable);
		check(alone > 0 && std::abs(late - alone - cable) < 0.5,
		      "a program change after a 20 KB SysEx isn't lost: it loads once the SysEx is through, about 6.3 s later");
	}

	std::printf("Session\n");
	juce::MemoryBlock state;
	{
		// on a page the OS doesn't start on: PARAMETER, then the first soft key (width)
		press(p, Board::kKeyParameter);
		press(p, Board::kKeySoft1);
		const auto l0 = lcd(p, 0), l1 = lcd(p, 1);
		std::printf("    saved  |%s|%s|\n", l0.toRawUTF8(), l1.toRawUTF8());
		p.getStateInformation(state);
		H3000Processor q(im.ptrs());
		q.setRateAndBufferSizeDetails(g_rate, kBlock);
		q.setStateInformation(state.getData(), int(state.getSize()));
		check(q.booted(), "a session load is warm: ready at once, no boot");
		prepare(q);
		std::printf("    loaded |%s|%s|\n", lcd(q, 0).toRawUTF8(), lcd(q, 1).toRawUTF8());
		check(lcd(q, 0) == l0 && lcd(q, 1) == l1, "it comes back on the same screen (the whole board saved)");

		// a session without the board (an earlier version's) boots from its NVRAM
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		xml->removeAttribute("board");
		juce::MemoryBlock old;
		juce::AudioProcessor::copyXmlToBinary(*xml, old);
		H3000Processor r(im.ptrs());
		prepare(r, &old);
		std::printf("    NVRAM only |%s|\n", lcd(r, 0).toRawUTF8());
		check(lcd(r, 0).startsWith("222 ") && r.display().relay, "a session with only the NVRAM boots back on 222, warm: in 0.1 s (the boot ran ahead)");
	}

	std::printf("Whole board\n");
	{
		// a board run, saved, restored on a fresh one: both run on from there in step
		auto bytes = [](const juce::MemoryBlock &b) {
			const auto *d = static_cast<const uint8_t *>(b.getData());
			return std::vector<uint8_t>(d, d + b.getSize());
		};
		Board::Roms r;
		r.os = bytes(im.os);
		r.app[0] = bytes(im.app1);
		r.app[1] = bytes(im.app2);
		r.app[2] = bytes(im.sv);
		Unit a(r);
		a.reinitialize();
		auto code = [](long i, int ch) { return int16_t(9000 * std::sin(0.0371 * double(i) + ch)); };
		long i = 0;
		for (; i < 44100; ++i)
			a.board().runSample(code(i, 0), code(i, 1));
		std::vector<uint8_t> saved;
		a.board().saveState(saved);
		std::printf("    %zu bytes\n", saved.size());
		check(saved.size() <= Board::kStateBytes, "within the room the audio thread reserves");
		Unit b(r);
		check(b.board().restoreState(saved.data(), saved.size()), "it restores");
		bool step = true;
		for (const long end = i + 2 * 44100; i < end && step; ++i) {
			a.board().runSample(code(i, 0), code(i, 1));
			b.board().runSample(code(i, 0), code(i, 1));
			const auto &ea = a.board().dacEvents(), &eb = b.board().dacEvents();
			step = ea.size() == eb.size();
			for (size_t k = 0; step && k < ea.size(); ++k)
				step = ea[k].channel == eb[k].channel && ea[k].clk1 == eb[k].clk1 && ea[k].value == eb[k].value;
		}
		std::vector<uint8_t> sa, sb;
		a.board().saveState(sa);
		b.board().saveState(sb);
		check(step && sa == sb, "2 s on, the same DAC writes and the same bytes");
		saved[0] ^= 1;
		Unit c(r);
		check(!c.board().restoreState(saved.data(), saved.size()), "a foreign blob is refused");
	}

	std::printf("Same input, same output\n");
	{
		H3000Processor a(im.ptrs()), b(im.ptrs());
		prepare(a, &state);
		prepare(b, &state);
		const auto in = riff(int(g_rate * 2));
		const auto oa = run(a, in), ob = run(b, in);
		bool same = true;
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < oa.getNumSamples(); ++i)
				same = same && oa.getSample(ch, i) == ob.getSample(ch, i);
		check(same, "two instances from one session render the same bits");
	}

	std::printf("Sleep\n");
	{
		run(p, silence(int(g_rate * 4)));
		check(p.asleep(), "asleep after 4 s of silence");
		const auto out = run(p, silence(int(g_rate * 0.5)));
		const float hiss = rmsDb(out, 0, out.getNumSamples());
		std::printf("    hiss asleep %.1f dBFS\n", hiss);
		check(hiss < -80 && hiss > -140, "the hiss runs on, quiet");
		run(p, riff(int(g_rate * 0.2)));
		check(!p.asleep(), "input wakes it");
	}

	std::printf("POWER\n");
	{
		p.setPowered(false);
		const auto in = riff(int(g_rate));
		const auto out = run(p, in);
		const int lat = p.getLatencySamples();
		bool through = true;
		for (int i = lat + 1; i < in.getNumSamples(); ++i)
			through = through && out.getSample(0, i) == in.getSample(0, i - lat) && out.getSample(1, i) == in.getSample(1, i - lat);
		check(through, "off: K1 at rest, the input on the output (after the latency)");
		check(!p.display().relay && !p.display().on, "off: the LCD and the lamp dark");
		// POWER on boots in real time (a load is warm): the banner, then the program from the NVRAM,
		// K1 at rest meanwhile, so silence in is silence out
		const auto on = powerOn(p, "222 FLANGER");
		std::printf("    after POWER on: |%s| from %.2f s, 222 FLANGER with K1 energized at %.2f s; the output meanwhile peaks at %s\n",
		            on.first.toRawUTF8(), on.shown, on.in, on.peak == 0.0f ? "exact zeros" : juce::String(20 * std::log10(on.peak), 1).toRawUTF8());
		check(on.first.contains("H3000") && on.in > on.shown && on.in > 0.5 && on.in < 1.5 && !on.slept,
		      "on again: the boot in real time, the banner, then back on 222 FLANGER about 0.9 s in");
		check(on.peak == 0.0f, "silent meanwhile (K1 at rest, silence in)");
		check(p.booted() && lcd(p, 0).startsWith("222 FLANGER"), "on again: back on 222 FLANGER");
		p.setPowered(false);
		const auto playing = powerOn(p, "222 FLANGER", &in);
		std::printf("    playing through it: out against in %.2f dB until K1 closes at %.2f s\n", playing.gain, playing.in);
		check(std::abs(playing.gain) < 0.2 && playing.in > 0.5, "playing through the power-on: the input straight through until K1 closes");

		// FUNCTION held through the power-on: the reinitialization's questions (the manual), in the
		// boot's own time. No to both keeps the programs.
		p.setPowered(false);
		p.setKey(Board::kKeyFunction, true);
		p.setPowered(true);
		p.waitForBoot();
		auto waitFor = [&](const char *text) {
			for (int n = 0; n < int(g_rate * 5); n += kBlock) {
				if (lcd(p, 0).contains(text) || lcd(p, 1).contains(text))
					return true;
				run(p, silence(kBlock));
			}
			return false;
		};
		const bool asked = waitFor("presets");
		std::printf("    holding FUNCTION: |%s|%s|\n", lcd(p, 0).trim().toRawUTF8(), lcd(p, 1).trim().toRawUTF8());
		p.setKey(Board::kKeyFunction, false);
		run(p, silence(int(g_rate * 0.5)));
		press(p, Board::kKeySoft3); // No
		const bool os = waitFor("Operating");
		run(p, silence(int(g_rate * 0.5)));
		press(p, Board::kKeySoft3); // No
		const bool back = waitFor("222 FLANGER");
		run(p, silence(int(g_rate * 2)));
		check(asked && os && back, "POWER on holding FUNCTION: \"Remove all presets ?\", then \"Reset the Operating System ?\"; No to both, back on 222 FLANGER");
	}

	std::printf("Panel redraws\n");
	{
		// what the view asks to have drawn again, as the window would get it (tests/common.h's
		// idle check, here with what changes too)
		struct Spy final : juce::CachedComponentImage {
			juce::Rectangle<int> whole;
			int64_t area = 0;
			void paint(juce::Graphics &) override {}
			bool invalidateAll() override { return invalidate(whole); }
			bool invalidate(const juce::Rectangle<int> &r) override
			{
				const auto in = r.getIntersection(whole);
				area += int64_t(in.getWidth()) * in.getHeight();
				return false;
			}
			void releaseResources() override {}
		};
		HardwareView view(p);
		view.setBounds(0, 0, HardwareView::kWidth, HardwareView::kHeight);
		auto *spy = new Spy; // owned by the view
		spy->whole = view.getLocalBounds();
		view.setCachedComponentImage(spy);
		view.setVisible(true);
		const double whole = double(spy->whole.getWidth()) * spy->whole.getHeight();
		auto ticks = [&](const juce::AudioBuffer<float> &in) {
			// the view's 30 Hz timer, between blocks
			spy->area = 0;
			const int step = int(g_rate / 30);
			for (int at = 0; at < in.getNumSamples(); at += step) {
				juce::AudioBuffer<float> part(2, std::min(step, in.getNumSamples() - at));
				for (int ch = 0; ch < 2; ++ch)
					part.copyFrom(ch, 0, in, ch, at, part.getNumSamples());
				run(p, part);
				view.timerCallbackForTests();
			}
			return double(spy->area) / whole;
		};
		view.timerCallbackForTests();
		const double rest = ticks(silence(int(g_rate)));
		std::printf("    at rest: %.0f %% of the panel a second\n", 100 * rest);
		check(rest == 0, "at rest, nothing is drawn again");
		p.setKey(Board::kKeyParameter, true);
		run(p, silence(int(g_rate * 0.12)));
		p.setKey(Board::kKeyParameter, false);
		const double page = ticks(silence(int(g_rate * 0.5)));
		std::printf("    PARAMETER: %.0f %%; ", 100 * page);
		check(page > 0 && page < 0.25, "a new page: the LCD alone");
		const double meter = ticks(sine(int(g_rate * 0.5), 220, -12));
		std::printf("    -12 dBFS in: %.0f %%; ", 100 * meter);
		check(meter > 0 && meter < 2, "the meter alone, as it moves");
		ticks(silence(int(g_rate)));
		p.setLineKey(true);
		run(p, silence(int(g_rate * 0.12)));
		p.setLineKey(false);
		const double lamp = ticks(silence(int(g_rate * 0.3)));
		std::printf("    LINE: %.1f %%; ", 100 * lamp);
		check(lamp > 0 && lamp < 0.05 && !p.display().relay, "out: the LINE lamp alone");
		p.setLineKey(true);
		run(p, silence(int(g_rate * 0.12)));
		p.setLineKey(false);
		run(p, silence(int(g_rate * 0.3)));
	}

	std::printf("Other rates\n");
	for (const double rate : {44100.0, 96000.0}) {
		g_rate = rate;
		H3000Processor q(im.ptrs());
		prepare(q, &state);
		load(q, 100);
		const auto out = run(q, sine(int(rate * 2), 220, -18));
		const float l = rmsDb(out, int(rate), int(rate * 2), 0);
		std::printf("    %.0f Hz: 220 Hz at -18 dBFS on 100: out L %.1f dBFS, latency %d\n", rate, l, q.getLatencySamples());
		check(std::abs(l + 18) < 1.5f, "about unity");
	}
	g_rate = 48000.0;

	std::printf("MIDI OUT\n");
	{
		H3000Processor x(im.ptrs());
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { x.midiOutBytes(b, n, m); }, H3000Processor::kMaxSysex);
	}
	{
		// The unit's dumps (manual, Appendix E: F0 1C 60, device 0, route 0, then the dump's code):
		// DUMPPRESETS, all the user presets, a message a line (79 bytes at most), and DUMP EDIT, the
		// program loaded, one message of 533 bytes, the biggest the unit sends. The host gets each
		// message whole, F0 to F7. None is past 4 KB, so the long SysEx above goes in as bytes.
		H3000Processor x(im.ptrs());
		prepare(x);
		const auto dump = [&](const std::vector<uint8_t> &code, double seconds) {
			std::vector<uint8_t> ask = {0xf0, 0x1c, 0x60, 0x00, 0x00};
			ask.insert(ask.end(), code.begin(), code.end());
			ask.push_back(0xf7);
			MidiEvents out;
			juce::MidiBuffer midi;
			midi.addEvent(ask.data(), int(ask.size()), 0);
			for (int n = 0; n < int(g_rate * seconds); n += kBlock) {
				auto block = silence(kBlock);
				x.processBlock(block, midi);
				for (const auto e : midi)
					out.emplace_back(e.data, e.data + e.numBytes);
				midi.clear();
			}
			return out;
		};
		struct Dump {
			const char *name;
			std::vector<uint8_t> code;
			double seconds;
		};
		for (const auto &[name, code, seconds] : {Dump{"DUMPPRESETS", {0x7c, 0x46, 0x45, 0x34, 0x32, 0x43, 0x30}, 12.0},
		                                          Dump{"DUMP EDIT", {0x7c, 0x46, 0x45, 0x34, 0x36, 0x42, 0x43}, 3.0}}) {
			const auto out = dump(code, seconds);
			size_t biggest = 0, total = 0;
			int sysex = 0, others = 0;
			bool whole = true;
			for (const auto &e : out) {
				if (e[0] == 0xf0) {
					++sysex;
					biggest = std::max(biggest, e.size());
					total += e.size();
					whole = whole && e.back() == 0xf7 && std::equal(e.begin(), e.begin() + 4, std::vector<uint8_t>{0xf0, 0x1c, 0x60, 0x00}.begin()) &&
					        std::all_of(e.begin() + 1, e.end() - 1, [](uint8_t b) { return b < 0x80; });
				} else
					++others;
			}
			std::printf("  %s: %d SysEx, %zu bytes, the biggest %zu; %d others\n", name, sysex, total, biggest, others);
			check(sysex > 0 && whole && others == 0, (juce::String(name) + ": each message reaches the host whole, F0 1C 60 00 to F7, and nothing else").toRawUTF8());
		}
	}

	testSync(im);

	std::printf("\n%s (%d failed)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
	return g_failures == 0 ? 0 : 1;
}
