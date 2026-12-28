// sp12plugintest: the machine's processor headless. Boot, MIDI, the pads, sleep (exact zeros,
// wakes, the same sound after), POWER, the session state, the channel outputs, random settings
// and a long run; --panel FILE.png renders the editor (and --rear, --help, --voice: without the
// program ROMs, --keys 20,38,26: matrix keys pressed first, with it, --scale S: S screen pixels a
// view pixel, 2 by default, --cables 1,4,9: cables in those output jacks, 9 = METR OUT, --on 1:
// the host's outputs of those jacks on).
#include "PluginEditor.h"
#include "PluginProcessor.h"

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

int panel(const std::vector<juce::MemoryBlock> &roms, const juce::String &path, bool rear, bool help, bool voice, const std::vector<int> &keys, float scale,
          const std::vector<int> &cables, const std::vector<int> &on, int input)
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
		int input = -1;
		std::vector<int> keys, cables, on;
		float scale = 2.0f;
		for (int i = 3; i < argc; ++i) {
			if (std::strcmp(argv[i], "--scale") == 0 && i + 1 < argc)
				scale = juce::String(argv[++i]).getFloatValue();
			rear = rear || std::strcmp(argv[i], "--rear") == 0;
			help = help || std::strcmp(argv[i], "--help") == 0;
			if (std::strcmp(argv[i], "--input") == 0 && i + 1 < argc) // the standalone app's switch, 0 or 1
				input = juce::String(argv[++i]).getIntValue();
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
		return panel(roms, argv[2], rear, help, voice, keys, scale, cables, on, input);
	}
	juce::ScopedJuceInitialiser_GUI gui;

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
