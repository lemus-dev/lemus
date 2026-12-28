// Headless test of the QuadraVerb GT's processor: it boots with the factory programs, the effects
// sound, the session keeps the RAM, the unit sleeps with exact zeros and wakes, POWER (a boot in
// real time, silent meanwhile; keys held through it; a load still boots ahead), and the same input
// gives the same output; an offline render waits for the boot, the latency is the
// host's rate's, NaN input passes as silence, a save with no audio running is quick, and a
// decimal-comma locale changes nothing. Needs the ROM from the private folder (QVGT_ROM).
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "QVGTPanel.h"
#include "host/Roms.h"

#include <atomic>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <thread>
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

juce::AudioBuffer<float> riff(int samples)
{
	static const double notes[] = {82.41, 98.0, 110.0, 123.47};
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

// Silence: juce::AudioBuffer doesn't clear what it allocates.
juce::AudioBuffer<float> silence(int samples)
{
	juce::AudioBuffer<float> b(2, samples);
	b.clear();
	return b;
}

juce::AudioBuffer<float> run(QVGTProcessor &p, const juce::AudioBuffer<float> &in, int extra = 0, juce::MidiBuffer *firstMidi = nullptr)
{
	const int n = in.getNumSamples() + extra;
	juce::AudioBuffer<float> out(2, n);
	out.clear();
	juce::MidiBuffer midi;
	for (int at = 0; at < n; at += kBlock) {
		midi.clear();
		if (at == 0 && firstMidi != nullptr)
			midi = *firstMidi;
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

bool allFinite(const juce::AudioBuffer<float> &b)
{
	for (int ch = 0; ch < b.getNumChannels(); ++ch)
		for (int i = 0; i < b.getNumSamples(); ++i)
			if (!std::isfinite(b.getSample(ch, i)))
				return false;
	return true;
}

// The RAM a saved session holds.
juce::MemoryBlock savedRam(const juce::MemoryBlock &state)
{
	const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	if (xml == nullptr)
		return {};
	const auto tree = juce::ValueTree::fromXml(*xml);
	const auto *b = tree.getProperty("ram").getBinaryData();
	return b != nullptr ? *b : juce::MemoryBlock();
}

bool sameRam(const juce::MemoryBlock &saved, QVGTProcessor &p)
{
	const auto &ram = p.unitForTests().board().ram();
	return saved.getSize() == ram.size() && std::memcmp(saved.getData(), ram.data(), ram.size()) == 0;
}

juce::String lcd(const QVGTProcessor &p, int line)
{
	const auto d = p.display();
	juce::String s;
	for (int i = 0; i < 16; ++i)
		s += juce::String::charToString(juce::juce_wchar(d.text[line][i] >= 0x20 && d.text[line][i] < 0x7f ? d.text[line][i] : '#'));
	return s;
}

float dbfs(float v) { return 20 * std::log10(v + 1e-30f); }

// POWER on, then the boot in real time, as the audio thread runs it, on `in` (looped; silence when
// empty), for at most 5 s: when the LCD first shows the firmware's banner (ALESIS, QUADRAVERB GT), and
// when it shows `until` (after the banner, if `afterBanner`). Returns the seconds each took (-1:
// never), and the output's peak until 0.2 s before `until` (the DSP's program starts sounding a
// moment before the LCD names it). QVGT_POWER_TRACE prints the screens as they change.
struct PowerOn {
	double banner = -1, seconds = -1;
	float peak = 0; // the output's while it boots
};
PowerOn powerOn(QVGTProcessor &x, const juce::String &until, bool afterBanner, const juce::AudioBuffer<float> &in = {})
{
	x.setPowered(true);
	x.waitForBoot();
	PowerOn r;
	juce::String last;
	std::vector<float> peaks;
	for (int n = 0; n < int(kRate * 5); n += kBlock) {
		auto block = silence(kBlock);
		for (int ch = 0; ch < 2 && in.getNumSamples() > 0; ++ch)
			for (int i = 0; i < kBlock; ++i)
				block.setSample(ch, i, in.getSample(ch, (n + i) % in.getNumSamples()));
		const auto out = run(x, block);
		peaks.push_back(out.getMagnitude(0, kBlock));
		const auto shown = lcd(x, 0) + "|" + lcd(x, 1);
		if (shown != last && std::getenv("QVGT_POWER_TRACE") != nullptr)
			std::printf("    %6.3f s |%s|\n", double(n + kBlock) / kRate, shown.toRawUTF8());
		last = shown;
		if (r.banner < 0 && shown.contains("ALESIS") && shown.contains("QUADRAVERB"))
			r.banner = double(n + kBlock) / kRate;
		if (shown.contains(until) && (!afterBanner || r.banner >= 0)) {
			r.seconds = double(n + kBlock) / kRate;
			break;
		}
	}
	const int quiet = int(peaks.size()) - int(0.2 * kRate / kBlock);
	for (int k = 0; k < quiet; ++k)
		r.peak = std::max(r.peak, peaks[size_t(k)]);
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
	check(redraws > 0 && redraws * 10 < moves,
	      (what + "the mouse over the panel redraws it " + juce::String(redraws) + " times in " + juce::String(moves) + " moves").toRawUTF8());
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	// --snapshot out.png [rear | --artwork FOLDER] [--hover X Y] [--help] [--scale S]: the panel (or the rear)
	// after boot, drawn headless, with the brand marks the ROM folder FOLDER has for the places
	// panel.json lists, and nothing else; with the mouse over X, Y (view pixels) for a tooltip, or
	// the key list (?) open
	const juce::String snapshot = argc > 2 && juce::String(argv[1]) == "--snapshot" ? juce::String(argv[2]) : juce::String();
	lemus::Artwork artwork;
	if (argc > 4 && juce::String(argv[3]) == "--artwork") {
		const auto v = juce::JSON::parse(juce::String::fromUTF8(QVGTPanel::panel_json, QVGTPanel::panel_jsonSize));
		lemus::ArtworkSpec spec;
		spec.name = "qvgt.svg";
		spec.plugin = "al-fx-quadgt";
		for (const auto &l : *v["logos"].getArray())
			spec.places.push_back({l["place"].toString(), l["mark"].toString(), l["label"].toString(), float(double(l["box"][2])), float(double(l["box"][3]))});
		lemus::RomSet roms;
		lemus::romfolder::addArtwork(roms, spec, lemus::romfolder::findAllArtwork(juce::File(argv[4]), spec));
		artwork = lemus::Artwork::load(roms, spec);
		std::printf("    artwork: %d marks from %s\n", int(artwork.marks().size()), argv[4]);
	}
	juce::MemoryBlock rom, font;
	if (!juce::File(QVGT_ROM).loadFileAsData(rom) || !juce::File(QVGT_LCD_ROM).loadFileAsData(font)) {
		std::printf("No ROMs at %s, %s: skipped.\n", QVGT_ROM, QVGT_LCD_ROM);
		return 0;
	}

	std::printf("Boot\n");
	QVGTProcessor p(&rom, &font, artwork);
	p.setRateAndBufferSizeDetails(kRate, kBlock);
	p.prepareToPlay(kRate, kBlock);
	p.waitForBoot();
	check(p.romLoaded() && p.booted(), "the firmware boots");
	p.prepareToPlay(kRate, kBlock);
	run(p, silence(kBlock * 10)); // a block or two for the display
	std::printf("    LCD |%s|%s|\n", lcd(p, 0).toRawUTF8(), lcd(p, 1).toRawUTF8());
	check(lcd(p, 1).contains("GUITARBYALESIS"), "program 00 is the factory's GUITARBYALESIS");
	if (snapshot.isNotEmpty()) {
		qvgt::HardwareView view(p);
		view.setBounds(0, 0, qvgt::HardwareView::kWidth, qvgt::HardwareView::kHeight);
		view.timerCallbackForTests();
		view.showRear(argc > 3 && juce::String(argv[3]) == "rear");
		for (int i = 3; i + 2 < argc; ++i) // --hover X Y: the mouse over that point (view pixels)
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
	{
		qvgt::HardwareView view(p);
		view.setBounds(0, 0, qvgt::HardwareView::kWidth, qvgt::HardwareView::kHeight);
		checkHoverRepaints(view, "");
	}
	check(p.getLatencySamples() > 0, "it reports its latency");

	std::printf("Sound\n");
	const auto in = riff(int(kRate * 2));
	const auto out = run(p, in, int(kRate * 4));
	const float wet = rmsDb(out, 0, int(kRate * 2)), tail = rmsDb(out, int(kRate * 2.5), int(kRate * 3));
	std::printf("    level %.1f dB, tail 0.5-1 s after %.1f dB\n", wet, tail);
	check(wet > -40, "the effects sound");
	check(tail > -120 && tail < wet, "with a tail after the input stops");

	std::printf("Sleep\n");
	{
		// The parts' own noise always, as on the unit: no setting turns it off
		check(p.params().getParameter("hiss") == nullptr, "no HISS setting: the hiss is always there");
		// asleep once the tail has settled into the hiss, which goes on
		const auto quiet = run(p, silence(int(kRate * 20)));
		check(p.asleep(), "asleep once the tail has gone");
		const float after = rmsDb(quiet, int(kRate * 18), int(kRate * 20));
		std::printf("    idle %.1f dBFS awake (the tail gone), %.1f dBFS asleep\n", rmsDb(quiet, int(kRate * 8), int(kRate * 9)), after);
		check(after > -140 && std::abs(after - rmsDb(quiet, int(kRate * 8), int(kRate * 9))) < 3, "and the hiss goes on at its level");
		run(p, riff(kBlock * 4));
		check(!p.asleep(), "input wakes it");
	}

	std::printf("Session\n");
	juce::MemoryBlock state;
	p.getStateInformation(state);
	QVGTProcessor q(&rom, &font);
	q.setRateAndBufferSizeDetails(kRate, kBlock);
	q.setStateInformation(state.getData(), int(state.getSize()));
	q.waitForBoot();
	q.prepareToPlay(kRate, kBlock);
	run(q, silence(kBlock * 10));
	check(q.booted() && lcd(q, 1).contains("GUITARBYALESIS"), "a session load boots from its RAM");

	std::printf("Determinism\n");
	QVGTProcessor a(&rom, &font), b(&rom, &font);
	for (auto *x : {&a, &b}) {
		x->setRateAndBufferSizeDetails(kRate, kBlock);
		x->setStateInformation(state.getData(), int(state.getSize()));
		x->waitForBoot();
		x->prepareToPlay(kRate, kBlock);
	}
	const auto ra = run(a, in), rb = run(b, in);
	bool same = true;
	for (int ch = 0; ch < 2; ++ch)
		same = same && std::memcmp(ra.getReadPointer(ch), rb.getReadPointer(ch), sizeof(float) * size_t(ra.getNumSamples())) == 0;
	check(same, "the same session and input give the same output, bit for bit");

	std::printf("Layouts\n");
	{
		// the jacks: one plug in the inputs feeds both sides, one plug in the outputs gets the average
		const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
		auto layout = [](juce::AudioChannelSet in, juce::AudioChannelSet out) {
			juce::AudioProcessor::BusesLayout l;
			l.inputBuses.add(in);
			l.outputBuses.add(out);
			return l;
		};
		bool all = true;
		for (const auto &i : {mono, stereo})
			for (const auto &o : {mono, stereo})
				all = all && a.checkBusesLayoutSupported(layout(i, o));
		check(all, "mono or stereo in, mono or stereo out");
		// the guitar in channel 0 of a block `channels` wide (the rest silent), as a host hands it
		auto runAs = [&](QVGTProcessor &x, int channels, bool both) {
			const int n = in.getNumSamples();
			juce::AudioBuffer<float> out(channels, n);
			juce::MidiBuffer midi;
			for (int at = 0; at < n; at += kBlock) {
				const int len = std::min(kBlock, n - at);
				juce::AudioBuffer<float> block(channels, len);
				block.clear();
				for (int ch = 0; ch < (both ? channels : 1); ++ch)
					block.copyFrom(ch, 0, in, 0, at, len);
				x.processBlock(block, midi);
				for (int ch = 0; ch < channels; ++ch)
					out.copyFrom(ch, at, block, ch, 0, len);
			}
			return out;
		};
		QVGTProcessor st(&rom, &font), mm(&rom, &font), ms(&rom, &font);
		const bool set = mm.setBusesLayout(layout(mono, mono)) && ms.setBusesLayout(layout(mono, stereo));
		for (auto *x : {&st, &mm, &ms}) {
			x->setRateAndBufferSizeDetails(kRate, kBlock);
			x->setStateInformation(state.getData(), int(state.getSize()));
			x->waitForBoot();
			x->prepareToPlay(kRate, kBlock);
		}
		const auto rs = runAs(st, 2, true), rm = runAs(mm, 1, false), rms = runAs(ms, 2, false);
		bool average = set, spread = set;
		for (int i = 0; i < rs.getNumSamples(); ++i) {
			average = average && rm.getSample(0, i) == 0.5f * (rs.getSample(0, i) + rs.getSample(1, i));
			spread = spread && rms.getSample(0, i) == rs.getSample(0, i) && rms.getSample(1, i) == rs.getSample(1, i);
		}
		check(spread, "mono in, stereo out: the guitar into both inputs, both outputs");
		check(average, "mono out: the average of the two outputs");
	}

	std::printf("MIDI\n");
	{
		juce::MidiBuffer m;
		m.addEvent(juce::MidiMessage::programChange(1, 5), 0);
		run(a, silence(int(kRate * 1.0)), 0, &m);
		std::printf("    LCD |%s|%s|\n", lcd(a, 0).toRawUTF8(), lcd(a, 1).toRawUTF8());
		check(lcd(a, 1).contains("WATERFALLS"), "a program change by MIDI selects program 05 (WATERFALLS)");
		juce::MidiBuffer back;
		m.clear();
		m.addEvent(juce::MidiMessage::programChange(1, 0), 0);
		juce::AudioBuffer<float> blk(2, kBlock);
		blk.clear();
		a.processBlock(blk, m);
		bool thru = false;
		for (const auto e : m)
			thru = thru || e.getMessage().isProgramChange();
		for (int k = 0; k < 20 && !thru; ++k) {
			blk.clear();
			juce::MidiBuffer out;
			a.processBlock(blk, out);
			for (const auto e : out)
				thru = thru || e.getMessage().isProgramChange();
		}
		check(thru, "MIDI THRU: the program change comes back out");
		run(a, silence(int(kRate * 1.0)));
		check(lcd(a, 1).contains("GUITARBYALESIS"), "and program 00 is back");

		// A long SysEx isn't cut off at MIDI IN: every byte goes on the line, so a program change
		// sent after it selects once the cable has carried them all. The biggest dump is all 100
		// programs, 14,637 bytes (the GT's service manual: 14,629 data bytes, then the header and
		// F7). So 15,000 bytes of Alesis's (F0 00 00 0E), for the GT (07), with an opcode it has no
		// use for (7F). The plugin passes Alesis's SysEx on; the firmware ignores it (SYSEX ENABLE is off).
		// The seconds until the LCD's second line shows `name`, on a fresh unit given `msgs` in one block.
		auto selects = [&](const std::vector<juce::MidiMessage> &msgs, const char *name, double limit) {
			QVGTProcessor x(&rom, &font);
			x.setRateAndBufferSizeDetails(kRate, kBlock);
			x.prepareToPlay(kRate, kBlock);
			x.waitForBoot();
			x.prepareToPlay(kRate, kBlock);
			run(x, silence(kBlock * 10));
			juce::MidiBuffer midi;
			for (const auto &msg : msgs)
				midi.addEvent(msg, 0);
			for (int n = 0; n < int(kRate * limit); n += kBlock) {
				auto block = silence(kBlock);
				x.processBlock(block, midi);
				midi.clear();
				if (lcd(x, 1).contains(name))
					return double(n + kBlock) / kRate;
			}
			return -1.0;
		};
		std::vector<uint8_t> big(15000, 0x00);
		big[0] = 0xf0;
		big[3] = 0x0e; // F0 00 00 0E: Alesis
		big[4] = 0x07;
		big[5] = 0x7f; // an opcode the firmware has no use for
		big.back() = 0xf7;
		const auto bigSx = juce::MidiMessage::createSysExMessage(big.data() + 1, int(big.size()) - 2);
		const double alone = selects({juce::MidiMessage::programChange(1, 5)}, "WATERFALLS", 2.0);
		const double late = selects({bigSx, juce::MidiMessage::programChange(1, 5)}, "WATERFALLS", 8.0);
		const double cable = double(big.size()) * 10 / 31250;
		std::printf("    program change 5 alone: in %.2f s; after 15,000 bytes of SysEx: %.2f s (the cable %.2f s more)\n", alone, late, cable);
		// Bytes dropped would bring it early. It can come a little late: the firmware takes SysEx from
		// its own buffer slower than the line brings it, about 0.5 s behind after 15 KB. (After about
		// 21 KB its buffer is full: the LCD shows MIDI INPUT BUFFER OVERFLOW.)
		check(alone > 0 && late - alone > cable - 0.5 && late - alone < cable + 1.0,
		      "a program change after a 15 KB SysEx isn't lost: it selects once the SysEx is through, about 4.8 s later");
	}

	std::printf("Session, mid-edit\n");
	{
		// a session is not a power-on: it reopens on the program, the edit page and the edit
		const auto press = [&](int key) {
			a.setKey(key, true, false);
			run(a, silence(int(kRate * 0.15)));
			a.setKey(key, false, false);
			run(a, silence(int(kRate * 0.3)));
		};
		juce::MidiBuffer m;
		m.addEvent(juce::MidiMessage::programChange(1, 5), 0);
		run(a, silence(int(kRate * 1.0)), 0, &m);
		for (const int k : {15, 7, 3, 3}) // REVERB, PAGE up, VALUE up twice: REVERB INPUT 1 moved
			press(k);
		const auto before = lcd(a, 0) + "|" + lcd(a, 1);
		juce::MemoryBlock s2;
		a.getStateInformation(s2);
		QVGTProcessor r(&rom, &font);
		r.setRateAndBufferSizeDetails(kRate, kBlock);
		const auto t0 = juce::Time::getMillisecondCounterHiRes();
		r.setStateInformation(s2.getData(), int(s2.getSize()));
		r.waitForBoot();
		const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
		r.prepareToPlay(kRate, kBlock);
		run(r, silence(int(kRate * 1.0)));
		const auto after = lcd(r, 0) + "|" + lcd(r, 1);
		std::printf("    before |%s|, after |%s|, ready in %.0f ms\n", before.toRawUTF8(), after.toRawUTF8(), ms);
		check(before.startsWith("REVERB INPUT 1") && after == before, "a session reopens on its edit page with the edit");
		juce::MidiBuffer back;
		back.addEvent(juce::MidiMessage::programChange(1, 0), 0);
		run(a, silence(int(kRate * 1.0)), 0, &back);
	}

	std::printf("Footswitch\n");
	{
		const auto ledBypass = [&] { return (a.display().latch0400 & 0x40) == 0; };
		const bool before = ledBypass();
		a.setFootswitch(0, true);
		run(a, silence(int(kRate * 0.3)));
		a.setFootswitch(0, false);
		run(a, silence(int(kRate * 0.3)));
		check(ledBypass() != before, "the BYPASS footswitch toggles bypass (its LED)");
		a.setFootswitch(0, true);
		run(a, silence(int(kRate * 0.3)));
		a.setFootswitch(0, false);
		run(a, silence(int(kRate * 0.3)));
		check(ledBypass() == before, "and back");
	}

	std::printf("Stress\n");
	{
		juce::Random rng(7);
		bool finite = true;
		float peak = 0;
		const auto in = riff(int(kRate * 2));
		for (int round = 0; round < 12; ++round) {
			for (auto *param : a.getParameters())
				param->setValueNotifyingHost(rng.nextFloat());
			const int key = rng.nextInt(16);
			a.setKey(key, true, rng.nextBool());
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
		check(finite, "random knobs and keys for 24 s: the output stays finite");
		check(peak <= 6.05f, "and within the output stages' swing (10.5 V, +15.6 dBFS)");
		for (auto *param : a.getParameters())
			param->setValueNotifyingHost(param->getDefaultValue());
	}

	std::printf("Long run\n");
	{
		bool finite = true;
		float peak = 0;
		const auto in = riff(int(kRate * 2));
		for (int k = 0; k < 30; ++k) {
			const auto chunk = run(a, in);
			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < chunk.getNumSamples(); ++i) {
					finite = finite && std::isfinite(chunk.getSample(ch, i));
					peak = std::max(peak, std::abs(chunk.getSample(ch, i)));
				}
		}
		check(finite && peak <= 6.05f, "60 s of playing: finite, no runaway");
	}

	std::printf("Power\n");
	const auto beforeOff = lcd(b, 0) + "|" + lcd(b, 1);
	b.setPowered(false);
	const auto off = run(b, in);
	check(off.getMagnitude(0, off.getNumSamples()) == 0.0f, "POWER off: silent");
	// a power-on is the firmware's own boot in real time, not the load's warm one (it used to come
	// back at once): the banner, then the program from the battery RAM, the output silent meanwhile
	const auto on = powerOn(b, beforeOff, true);
	const auto onLcd = lcd(b, 0) + "|" + lcd(b, 1);
	std::printf("    the banner %.2f s after POWER on, the program %.2f s; the output meanwhile peaks at %.1f dBFS\n", on.banner, on.seconds, dbfs(on.peak));
	std::printf("    LCD |%s|\n", onLcd.toRawUTF8());
	check(b.booted() && on.banner > 0.05 && on.banner < 0.3 && on.seconds > 2.6 && on.seconds < 3.1 && on.peak < 0.0001f,
	      "POWER on boots in real time: the banner, then the program about 2.8 s in, the output under -80 dBFS meanwhile");
	check(onLcd == beforeOff && lcd(b, 1).contains("GUITARBYALESIS"), "POWER on: boots from the RAM the battery kept");
	b.setPowered(false);
	const auto playing = powerOn(b, beforeOff, true, in);
	std::printf("    with the riff playing through it: the program %.2f s in, the output until then peaks at %.1f dBFS\n", playing.seconds, dbfs(playing.peak));
	check(playing.seconds > 2.6 && playing.seconds < 3.1 && playing.peak < 0.0001f, "and with the riff playing through it: nothing passes until the program (the dry VCA shut from power-on)");
	{
		// a load still boots ahead (a plugin load is not a power-on): the program from the first block
		QVGTProcessor w(&rom, &font);
		w.setRateAndBufferSizeDetails(kRate, kBlock);
		w.setStateInformation(state.getData(), int(state.getSize()));
		w.waitForBoot();
		w.prepareToPlay(kRate, kBlock);
		run(w, silence(kBlock));
		check(w.booted() && lcd(w, 1).contains("GUITARBYALESIS"), "a session load still boots ahead: the program from the first block");
		// POWER cycled during a new instance's first boot (no RAM yet): the factory programs ahead,
		// as the unit leaves the factory, then the boot in real time
		QVGTProcessor f(&rom, &font);
		f.setRateAndBufferSizeDetails(kRate, kBlock);
		f.prepareToPlay(kRate, kBlock);
		f.setPowered(false);
		const auto fresh = powerOn(f, "GUITARBYALESIS", true);
		std::printf("    POWER cycled during the first boot: the banner %.2f s, program 00 %.2f s\n", fresh.banner, fresh.seconds);
		check(fresh.banner > 0 && fresh.seconds > 2.6 && fresh.seconds < 3.1, "POWER cycled during the first boot: the factory programs, booted in real time");
	}
	// The service manual's self-diagnostics (5.0): BYPASS and CONFIG held through the power-on, down
	// from reset (the firmware reads them before the banner)
	b.setPowered(false);
	b.setKey(qvgt::Unit::kKeyBypass, true);
	b.setKey(qvgt::Unit::kKeyConfig, true);
	const auto test = powerOn(b, "QUAD DIAGNOSTICS", false);
	b.setKey(qvgt::Unit::kKeyBypass, false);
	b.setKey(qvgt::Unit::kKeyConfig, false);
	std::printf("    holding BYPASS and CONFIG: \"QUAD DIAGNOSTICS\" %.2f s after POWER on\n", test.seconds);
	check(test.seconds > 0 && test.banner < 0, "POWER on holding BYPASS and CONFIG: the self-diagnostics, no banner");
	b.setPowered(false);
	const auto back = powerOn(b, beforeOff, true);
	check(back.seconds > 0, "keys let go: the next POWER on boots to the program the battery kept");

	std::printf("Offline renders\n");
	{
		// A bounce right after loading or a session load: the host can wait for the boot
		// (it used to be cleared until the boot was done, about 120 ms of wall time: a short bounce
		// came out silent). Booted, the output starts at the latency (the hiss alone is nonzero).
		const auto firstSound = [](const juce::AudioBuffer<float> &o) {
			for (int i = 0; i < o.getNumSamples(); ++i)
				if (o.getSample(0, i) != 0.0f || o.getSample(1, i) != 0.0f)
					return i;
			return -1;
		};
		const auto bounce = [&](QVGTProcessor &x, const char *what) {
			const auto t0 = juce::Time::getMillisecondCounterHiRes();
			const auto o = run(x, in);
			const int first = firstSound(o);
			const float level = rmsDb(o, 0, int(kRate * 0.25));
			std::printf("    %s: first sound at sample %d, %.1f dB over the first 0.25 s (%.0f ms to render 2 s)\n", what, first, level,
			            juce::Time::getMillisecondCounterHiRes() - t0);
			return first >= 0 && first <= x.getLatencySamples() && level > -40;
		};
		QVGTProcessor x(&rom, &font);
		x.setNonRealtime(true);
		x.setRateAndBufferSizeDetails(kRate, kBlock);
		x.prepareToPlay(kRate, kBlock);
		check(bounce(x, "right after loading"), "a bounce right after loading has the effects from the start (the latency)");
		x.setStateInformation(state.getData(), int(state.getSize()));
		check(bounce(x, "right after a session load"), "and right after a session load");
		// POWER on is a power-on: rendered offline too, the firmware boots in the render's own time
		// (silent through the banners, then the effects), not ahead
		x.setPowered(false);
		x.setPowered(true);
		const auto o = run(x, riff(int(kRate * 4)));
		const float boot = rmsDb(o, 0, int(kRate * 2.5)), after = rmsDb(o, int(kRate * 3.2), int(kRate * 4));
		std::printf("    right after POWER on: %.1f dB over the first 2.5 s, %.1f dB 3.2-4 s in\n", boot, after);
		check(boot < -80 && after > -40, "right after POWER on, the boot in the render's own time: silent, then the effects");
		QVGTProcessor live(&rom, &font);
		live.setRateAndBufferSizeDetails(kRate, kBlock);
		live.prepareToPlay(kRate, kBlock);
		juce::AudioBuffer<float> blk(2, kBlock);
		blk.clear();
		juce::MidiBuffer none;
		const auto t0 = juce::Time::getMillisecondCounterHiRes();
		live.processBlock(blk, none);
		const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
		check(ms < 20 && blk.getMagnitude(0, kBlock) == 0.0f, "playing live, a block during the boot doesn't wait: silent");
	}

	std::printf("Latency\n");
	for (const double rate : {44100.0, 96000.0}) {
		// prepared while the firmware boots (at 48 kHz unless told otherwise): the host is told this
		// rate's latency, and the unit runs at this rate once booted
		QVGTProcessor x(&rom, &font);
		x.setRateAndBufferSizeDetails(rate, kBlock);
		const bool during = !x.booted();
		x.prepareToPlay(rate, kBlock);
		const int told = x.getLatencySamples();
		x.waitForBoot();
		const int unit = x.unitForTests().latency();
		std::printf("    %.0f Hz: told %d (prepared %s the boot), the unit's %d\n", rate, told, during ? "during" : "after", unit);
		check(x.booted() && told == unit && told == x.unitForTests().latencyAt(rate), "a prepare during the boot tells the host the unit's latency at its rate");
		// a session load (a boot at this rate) and a prepare at another rate during it
		const double other = rate == 44100.0 ? 96000.0 : 44100.0;
		x.setStateInformation(state.getData(), int(state.getSize()));
		x.setRateAndBufferSizeDetails(other, kBlock);
		x.prepareToPlay(other, kBlock);
		const int told2 = x.getLatencySamples();
		x.waitForBoot();
		std::printf("    then %.0f Hz during a session load: told %d, the unit's %d\n", other, told2, x.unitForTests().latency());
		check(x.booted() && told2 == x.unitForTests().latency() && told2 != told, "and a rate change during a session load: the new rate's, told and run");
	}

	std::printf("Bad input\n");
	{
		// NaN and Inf from the host are silence: they used to reach the A/D (undefined behaviour in
		// its conversion) and stay in the DSP's memory and the filters, NaN out until a reload
		juce::AudioBuffer<float> bad(2, kBlock);
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < kBlock; ++i)
				bad.setSample(ch, i, i % 3 == 0 ? std::numeric_limits<float>::quiet_NaN() : i % 3 == 1 ? std::numeric_limits<float>::infinity() : -std::numeric_limits<float>::infinity());
		const auto during = run(a, bad);
		const auto after = run(a, riff(int(kRate)));
		float pk = 0;
		for (int ch = 0; ch < 2; ++ch)
			pk = std::max(pk, after.getMagnitude(ch, 0, after.getNumSamples()));
		check(allFinite(during) && allFinite(after) && pk > 0.01f, "a block of NaN and Inf, then the riff: finite output, with the effects");
	}

	std::printf("Saving\n");
	{
		// with no audio running the save copies the RAM itself (it used to wait 400 ms for the
		// audio thread)
		QVGTProcessor x(&rom, &font);
		x.setRateAndBufferSizeDetails(kRate, kBlock);
		x.waitForBoot();
		auto timedSave = [&](juce::MemoryBlock &m) {
			const auto t0 = juce::Time::getMillisecondCounterHiRes();
			x.getStateInformation(m);
			return juce::Time::getMillisecondCounterHiRes() - t0;
		};
		juce::MemoryBlock s1;
		const double ms1 = timedSave(s1);
		x.prepareToPlay(kRate, kBlock);
		juce::MidiBuffer m;
		m.addEvent(juce::MidiMessage::programChange(1, 5), 0);
		run(x, silence(int(kRate * 1.0)), 0, &m);
		juce::Thread::sleep(300); // the audio thread stopped
		juce::MemoryBlock s2;
		const double ms2 = timedSave(s2);
		std::printf("    booted, never played: %.1f ms; played, then stopped: %.1f ms\n", ms1, ms2);
		check(ms1 < 50 && ms2 < 50, "a save with no audio running returns at once");
		check(sameRam(savedRam(s2), x) && savedRam(s1) != savedRam(s2), "with the unit's RAM as it is");
		// with audio running, the audio thread hands it over
		std::atomic<bool> stop{false};
		std::thread audio([&] {
			juce::AudioBuffer<float> blk(2, kBlock);
			juce::MidiBuffer none;
			while (!stop) {
				blk.clear();
				x.processBlock(blk, none);
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
		});
		juce::Thread::sleep(100);
		juce::MemoryBlock s3;
		const double ms3 = timedSave(s3);
		stop = true;
		audio.join();
		std::printf("    playing: %.1f ms\n", ms3);
		check(ms3 < 100 && sameRam(savedRam(s3), x), "and with audio running, the RAM from the audio thread");
	}

	std::printf("Decimal-comma locale\n");
	{
		// A host or another plugin in its process may set a C locale with a decimal comma; the
		// netlists' values (".01u") must read the same (std::stod used to throw: a crash from POWER)
		QVGTProcessor ref(&rom, &font);
		ref.setRateAndBufferSizeDetails(kRate, kBlock);
		ref.setStateInformation(state.getData(), int(state.getSize()));
		ref.waitForBoot();
		ref.prepareToPlay(kRate, kBlock);
		const auto want = run(ref, in);
		const std::string was = std::setlocale(LC_NUMERIC, nullptr);
		std::string set;
		for (const char *name : {"de_DE.UTF-8", "de_DE", "fr_FR.UTF-8", "fr_FR"})
			if (std::setlocale(LC_NUMERIC, name) != nullptr) {
				set = name;
				break;
			}
		const bool comma = !set.empty() && std::strtod("0.5", nullptr) == 0.0;
		std::string error;
		juce::AudioBuffer<float> got;
		bool booted = false;
		try {
			QVGTProcessor x(&rom, &font);
			x.setRateAndBufferSizeDetails(kRate, kBlock);
			x.setStateInformation(state.getData(), int(state.getSize()));
			x.waitForBoot();
			x.prepareToPlay(kRate, kBlock);
			got = run(x, in);
			booted = x.booted();
			x.setPowered(false);
			x.setPowered(true); // a power-on builds a new unit
			x.waitForBoot();
			booted = booted && x.booted();
		} catch (const std::exception &e) {
			error = e.what();
		}
		std::setlocale(LC_NUMERIC, was.c_str());
		if (!comma)
			std::printf("    no decimal-comma locale here: checked in the C locale only\n");
		else
			std::printf("    built in %s%s%s\n", set.c_str(), error.empty() ? "" : ": ", error.c_str());
		bool same = booted && got.getNumSamples() == want.getNumSamples();
		int differ = 0, firstDiff = -1;
		for (int ch = 0; same && ch < 2; ++ch)
			for (int i = 0; i < want.getNumSamples(); ++i)
				if (got.getSample(ch, i) != want.getSample(ch, i)) {
					++differ;
					if (firstDiff < 0)
						firstDiff = i;
				}
		std::printf("    booted %d, %d samples differ (first at %d)\n", int(booted), differ, firstDiff);
		same = same && differ == 0;
		check(error.empty() && same, "built and powered on under a decimal-comma locale: the same output, bit for bit");
	}

	std::printf("MIDI OUT\n");
	{
		QVGTProcessor x(&rom, &font);
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { x.midiOutBytes(b, n, m); }, QVGTProcessor::kMaxSysex);
	}
	{
		// The unit's biggest message is its dump of all 100 programs, one SysEx. With SYSEX ENABLE on
		// (MIDI, PAGE up to SYSEX, VALUE up), a dump request for all of them (F0 00 00 0E 07 03 65 F7,
		// service manual 11.0) has it send one, and the host gets it whole. The firmware packs each
		// program on its own, 147 bytes, so with the header and F7 it is 14,708 bytes (the service
		// manual's 14,629 data bytes pack the 12,800 as one run).
		QVGTProcessor x(&rom, &font);
		x.setRateAndBufferSizeDetails(kRate, kBlock);
		x.prepareToPlay(kRate, kBlock);
		x.waitForBoot();
		x.prepareToPlay(kRate, kBlock);
		MidiEvents out;
		const auto pump = [&](double seconds, const juce::MidiBuffer *in = nullptr) {
			for (int n = 0; n < int(kRate * seconds); n += kBlock) {
				auto block = silence(kBlock);
				juce::MidiBuffer midi;
				if (n == 0 && in != nullptr)
					midi = *in;
				x.processBlock(block, midi);
				for (const auto m : midi)
					out.emplace_back(m.data, m.data + m.numBytes);
			}
		};
		const auto press = [&](int key) {
			x.setKey(key, true, false);
			pump(0.15);
			x.setKey(key, false, false);
			pump(0.3);
		};
		pump(1.0);
		press(4);
		for (int i = 0; i < 8 && !lcd(x, 0).contains("SYSEX"); ++i)
			press(7);
		press(3);
		const bool on = lcd(x, 1).contains("ON");
		press(11);
		check(on, "SYSEX ENABLE on, from the panel");
		out.clear();
		const std::vector<uint8_t> ask = {0xf0, 0x00, 0x00, 0x0e, 0x07, 0x03, 0x65, 0xf7};
		juce::MidiBuffer in;
		in.addEvent(ask.data(), int(ask.size()), 0);
		double took = 0;
		const auto dumped = [&] { return std::any_of(out.begin(), out.end(), [](const std::vector<uint8_t> &e) { return e.size() > 4096; }); };
		for (int k = 0; k < 150 && !dumped(); ++k, took += 0.1)
			pump(0.1, k == 0 ? &in : nullptr);
		pump(0.5);
		int dumps = 0, others = 0;
		size_t size = 0;
		for (const auto &e : out) {
			if (e.size() > 8 && e[0] == 0xf0 && e[4] == 0x07 && e[5] == 0x02 && e[6] == 0x65) {
				++dumps;
				size = e.size();
				const bool clean = e.back() == 0xf7 && std::all_of(e.begin() + 1, e.end() - 1, [](uint8_t b) { return b < 0x80; });
				check(clean, "the dump is F0 00 00 0E 07 02 65 to F7, data bytes only between");
			} else if (e != ask)
				++others;
		}
		std::printf("  %zu events in %.1f s: %d dumps (%zu bytes), %d others\n", out.size(), took, dumps, size, others);
		check(dumps == 1 && size == 7 + 100 * 147 + 1 && others == 0, "a dump of all 100 programs reaches the host as one SysEx, all 14,708 bytes, with nothing else");
	}

	std::printf(g_failures ? "\n%d FAILED\n" : "\nAll passed.\n", g_failures);
	return g_failures ? 1 : 0;
}
