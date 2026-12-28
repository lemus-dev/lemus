// Headless test of the QuadraVerb's processor: it boots with the factory programs, the effects
// sound, the session keeps the RAM, the unit sleeps with exact zeros and wakes, POWER (a boot in
// real time, silent meanwhile; keys held through it; a load still boots ahead), the same input
// gives the same output, the latency is the host's rate's (prepared during the boot too), and
// NaN input passes as silence. Needs the ROM from the private folder (QV_ROM).
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "QVPanel.h"
#include "host/Roms.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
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

juce::AudioBuffer<float> run(QVProcessor &p, const juce::AudioBuffer<float> &in, int extra = 0, juce::MidiBuffer *firstMidi = nullptr)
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

juce::String lcd(const QVProcessor &p, int line)
{
	const auto d = p.display();
	juce::String s;
	for (int i = 0; i < 16; ++i)
		s += juce::String::charToString(juce::juce_wchar(d.text[line][i] >= 0x20 && d.text[line][i] < 0x7f ? d.text[line][i] : '#'));
	return s;
}

float dbfs(float v) { return 20 * std::log10(v + 1e-30f); }

// POWER on, then the boot in real time, as the audio thread runs it, on `in` (looped; silence when
// empty), for at most 5 s: when the LCD first shows the firmware's banner (ALESIS, QUADRAVERB), and
// when it shows `until` (after the banner, if `afterBanner`). Returns the seconds each took (-1:
// never), and the output's peak until 0.2 s before `until` (the DSP's program starts sounding a
// moment before the LCD names it). QV_POWER_TRACE prints the screens as they change.
struct PowerOn {
	double banner = -1, seconds = -1;
	float peak = 0; // the output's while it boots
};
PowerOn powerOn(QVProcessor &x, const juce::String &until, bool afterBanner, const juce::AudioBuffer<float> &in = {})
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
		if (shown != last && std::getenv("QV_POWER_TRACE") != nullptr)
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
	// --snapshot out.png [rear | --artwork FOLDER [--rear]] [--hover X Y] [--help] [--scale S]: the panel (or the rear)
	// after boot, drawn headless, with the brand marks the ROM folder FOLDER has for the places
	// panel.json lists, and nothing else; with the mouse over X, Y (view pixels) for a tooltip, or
	// the key list (?) open
	const juce::String snapshot = argc > 2 && juce::String(argv[1]) == "--snapshot" ? juce::String(argv[2]) : juce::String();
	lemus::Artwork artwork;
	if (argc > 4 && juce::String(argv[3]) == "--artwork") {
		const auto v = juce::JSON::parse(juce::String::fromUTF8(QVPanel::panel_json, QVPanel::panel_jsonSize));
		lemus::ArtworkSpec spec;
		spec.name = "qv.svg";
		spec.plugin = "al-fx-quad";
		for (const auto *logos : {&v["logos"], &v["rear"]["logos"]})
			for (const auto &l : *logos->getArray())
				if (logos == &v["logos"] || l["place"].toString() != "maker") // the rear repeats the front's
					spec.places.push_back({l["place"].toString(), l["mark"].toString(), l["label"].toString(), float(double(l["box"][2])), float(double(l["box"][3]))});
		lemus::RomSet roms;
		lemus::romfolder::addArtwork(roms, spec, lemus::romfolder::findAllArtwork(juce::File(argv[4]), spec));
		artwork = lemus::Artwork::load(roms, spec);
		std::printf("    artwork: %d marks from %s\n", int(artwork.marks().size()), argv[4]);
	}
	juce::MemoryBlock rom, font;
	if (!juce::File(QV_ROM).loadFileAsData(rom) || !juce::File(QV_LCD_ROM).loadFileAsData(font)) {
		std::printf("No ROMs at %s, %s: skipped.\n", QV_ROM, QV_LCD_ROM);
		return 0;
	}

	std::printf("Boot\n");
	QVProcessor p(&rom, &font, artwork);
	p.setRateAndBufferSizeDetails(kRate, kBlock);
	p.prepareToPlay(kRate, kBlock);
	p.waitForBoot();
	check(p.romLoaded() && p.booted(), "the firmware boots");
	p.prepareToPlay(kRate, kBlock);
	run(p, silence(kBlock * 10)); // a block or two for the display
	std::printf("    LCD |%s|%s|\n", lcd(p, 0).toRawUTF8(), lcd(p, 1).toRawUTF8());
	check(lcd(p, 1).contains("EQ+CRS+DLY+RVB"), "program 00 is the factory's EQ+CRS+DLY+RVB");
	if (snapshot.isNotEmpty()) {
		qv::HardwareView view(p);
		view.setBounds(0, 0, qv::HardwareView::kWidth, qv::HardwareView::kHeight);
		view.timerCallbackForTests();
		bool rear = argc > 3 && juce::String(argv[3]) == "rear";
		for (int i = 3; i < argc; ++i)
			rear = rear || juce::String(argv[i]) == "--rear"; // with --artwork
		view.showRear(rear);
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
		qv::HardwareView view(p);
		view.setBounds(0, 0, qv::HardwareView::kWidth, qv::HardwareView::kHeight);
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
	QVProcessor q(&rom, &font);
	q.setRateAndBufferSizeDetails(kRate, kBlock);
	q.setStateInformation(state.getData(), int(state.getSize()));
	q.waitForBoot();
	q.prepareToPlay(kRate, kBlock);
	run(q, silence(kBlock * 10));
	check(q.booted() && lcd(q, 1).contains("EQ+CRS+DLY+RVB"), "a session load boots from its RAM");

	std::printf("Determinism\n");
	QVProcessor a(&rom, &font), b(&rom, &font);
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
		// the jacks: one plug in R (MONO) feeds both sides, one plug in the outputs is the left output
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
		auto runAs = [&](QVProcessor &x, int channels, bool both) {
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
		QVProcessor st(&rom, &font), mm(&rom, &font), ms(&rom, &font);
		const bool set = mm.setBusesLayout(layout(mono, mono)) && ms.setBusesLayout(layout(mono, stereo));
		for (auto *x : {&st, &mm, &ms}) {
			x->setRateAndBufferSizeDetails(kRate, kBlock);
			x->setStateInformation(state.getData(), int(state.getSize()));
			x->waitForBoot();
			x->prepareToPlay(kRate, kBlock);
		}
		const auto rs = runAs(st, 2, true), rm = runAs(mm, 1, false), rms = runAs(ms, 2, false);
		bool left = set, spread = set;
		for (int i = 0; i < rs.getNumSamples(); ++i) {
			left = left && rm.getSample(0, i) == rs.getSample(0, i);
			spread = spread && rms.getSample(0, i) == rs.getSample(0, i) && rms.getSample(1, i) == rs.getSample(1, i);
		}
		check(spread, "mono in, stereo out: the guitar into both inputs, both outputs");
		check(left, "mono out: the left output");
	}

	std::printf("Latency\n");
	for (const double rate : {44100.0, 96000.0}) {
		// prepared while the firmware boots (the unit at 48 kHz until then), as a host does right
		// after loading: the host is told this rate's latency, and the unit runs at this rate once
		// booted
		QVProcessor x(&rom, &font);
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
		// NaN and Inf from the host are silence: they used to stay in the input stages' filters, NaN
		// out for good (until a reload), which a host plays as silence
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
		// one NaN in a block of the riff, as one bad sample from a plugin before it
		auto one = riff(kBlock * 4);
		one.setSample(0, 100, std::numeric_limits<float>::quiet_NaN());
		run(a, one);
		const auto later = run(a, riff(int(kRate)));
		check(allFinite(later) && later.getMagnitude(0, 0, later.getNumSamples()) > 0.01f, "one NaN sample in the riff: the effects go on");
	}

	std::printf("MIDI\n");
	{
		juce::MidiBuffer m;
		m.addEvent(juce::MidiMessage::programChange(1, 5), 0);
		run(a, silence(int(kRate * 1.0)), 0, &m);
		std::printf("    LCD |%s|%s|\n", lcd(a, 0).toRawUTF8(), lcd(a, 1).toRawUTF8());
		check(lcd(a, 1).contains("STEREO  FLANGE"), "a program change by MIDI selects program 05 (STEREO  FLANGE)");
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
		check(lcd(a, 1).contains("EQ+CRS+DLY+RVB"), "and program 00 is back (EQ+CRS+DLY+RVB)");

		// A long SysEx isn't cut off at MIDI IN: every byte goes on the line, so a program change
		// sent after it selects once the cable has carried them all. The biggest dump is all 100
		// programs, 14,637 bytes (service manual 11.0: 14,629 data bytes, then the header and F7).
		// So 15,000 bytes of Alesis's (F0 00 00 0E), for the QuadraVerb (02), with an opcode it has no
		// use for (7F). The plugin passes Alesis's SysEx on; the firmware ignores it (SYSEX ENABLE is off).
		// The seconds until the LCD's second line shows `name`, on a fresh unit given `msgs` in one block.
		auto selects = [&](const std::vector<juce::MidiMessage> &msgs, const char *name, double limit) {
			QVProcessor x(&rom, &font);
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
		big[4] = 0x02;
		big[5] = 0x7f; // an opcode the firmware has no use for
		big.back() = 0xf7;
		const auto bigSx = juce::MidiMessage::createSysExMessage(big.data() + 1, int(big.size()) - 2);
		const double alone = selects({juce::MidiMessage::programChange(1, 5)}, "STEREO  FLANGE", 2.0);
		const double late = selects({bigSx, juce::MidiMessage::programChange(1, 5)}, "STEREO  FLANGE", 8.0);
		const double cable = double(big.size()) * 10 / 31250;
		std::printf("    program change 5 alone: in %.2f s; after 15,000 bytes of SysEx: %.2f s (the cable %.2f s more)\n", alone, late, cable);
		check(alone > 0 && std::abs(late - alone - cable) < 0.5,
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
		m.addEvent(juce::MidiMessage::programChange(1, 0), 0);
		run(a, silence(int(kRate * 1.0)), 0, &m);
		for (const int k : {15, 7, 3, 3}) // REVERB, PAGE up, VALUE up twice: REVERB INPUT 1 moved
			press(k);
		const auto before = lcd(a, 0) + "|" + lcd(a, 1);
		juce::MemoryBlock s2;
		a.getStateInformation(s2);
		QVProcessor r(&rom, &font);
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
	check(onLcd == beforeOff, "POWER on: boots from the RAM the battery kept (the same program)");
	b.setPowered(false);
	const auto playing = powerOn(b, beforeOff, true, in);
	std::printf("    with the riff playing through it: the program %.2f s in, the output until then peaks at %.1f dBFS\n", playing.seconds, dbfs(playing.peak));
	check(playing.seconds > 2.6 && playing.seconds < 3.1 && playing.peak < 0.0001f, "and with the riff playing through it: nothing passes until the program (the dry VCA shut from power-on)");
	{
		// a load still boots ahead (a plugin load is not a power-on): the program from the first block
		QVProcessor w(&rom, &font);
		w.setRateAndBufferSizeDetails(kRate, kBlock);
		w.setStateInformation(state.getData(), int(state.getSize()));
		w.waitForBoot();
		w.prepareToPlay(kRate, kBlock);
		run(w, silence(kBlock));
		check(w.booted() && lcd(w, 1).contains("EQ+CRS+DLY+RVB"), "a session load still boots ahead: the program from the first block");
		// POWER cycled during a new instance's first boot (no RAM yet): the factory programs ahead,
		// as the unit leaves the factory, then the boot in real time
		QVProcessor f(&rom, &font);
		f.setRateAndBufferSizeDetails(kRate, kBlock);
		f.prepareToPlay(kRate, kBlock);
		f.setPowered(false);
		const auto fresh = powerOn(f, "EQ+CRS+DLY+RVB", true);
		std::printf("    POWER cycled during the first boot: the banner %.2f s, program 00 %.2f s\n", fresh.banner, fresh.seconds);
		check(fresh.banner > 0 && fresh.seconds > 2.6 && fresh.seconds < 3.1, "POWER cycled during the first boot: the factory programs, booted in real time");
	}

	// The service manual's self-diagnostics (5.0): BYPASS and CONFIG held through the power-on, down
	// from reset (the firmware reads them before the banner)
	b.setPowered(false);
	b.setKey(qv::Unit::kKeyBypass, true);
	b.setKey(qv::Unit::kKeyConfig, true);
	const auto test = powerOn(b, "QUAD DIAGNOSTICS", false);
	b.setKey(qv::Unit::kKeyBypass, false);
	b.setKey(qv::Unit::kKeyConfig, false);
	std::printf("    holding BYPASS and CONFIG: \"QUAD DIAGNOSTICS\" %.2f s after POWER on\n", test.seconds);
	check(test.seconds > 0 && test.banner < 0, "POWER on holding BYPASS and CONFIG: the self-diagnostics, no banner");
	b.setPowered(false);
	const auto back = powerOn(b, beforeOff, true);
	check(back.seconds > 0, "keys let go: the next POWER on boots to the program the battery kept");
	// The reinitialization (5.0): BYPASS and PROG held through the power-on; the factory programs,
	// program 00, without the banner. From program 05, so it shows.
	juce::MidiBuffer pc;
	pc.addEvent(juce::MidiMessage::programChange(1, 5), 0);
	run(b, silence(int(kRate * 1.0)), 0, &pc);
	const bool on05 = lcd(b, 1).contains("STEREO  FLANGE");
	b.setPowered(false);
	b.setKey(qv::Unit::kKeyBypass, true);
	b.setKey(qv::Unit::kKeyProgram, true);
	const auto reinit = powerOn(b, beforeOff, false);
	b.setKey(qv::Unit::kKeyBypass, false);
	b.setKey(qv::Unit::kKeyProgram, false);
	std::printf("    holding BYPASS and PROG, from program 05: program 00 %.2f s after POWER on\n", reinit.seconds);
	check(on05 && reinit.seconds > 0 && reinit.banner < 0, "POWER on holding BYPASS and PROG: reinitialized, on program 00, no banner");

	std::printf("MIDI OUT\n");
	{
		QVProcessor x(&rom, &font);
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { x.midiOutBytes(b, n, m); }, QVProcessor::kMaxSysex);
	}
	{
		// The unit's biggest message is its dump of all 100 programs, one SysEx. With SYSEX ENABLE on
		// (MIDI, PAGE up to SYSEX, VALUE up), a dump request for all of them (F0 00 00 0E 02 03 65 F7,
		// service manual 11.0) has it send one, and the host gets it whole. The firmware packs each
		// program on its own, 147 bytes, so with the header and F7 it is 14,708 bytes (the service
		// manual's 14,629 data bytes pack the 12,800 as one run).
		QVProcessor x(&rom, &font);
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
		const std::vector<uint8_t> ask = {0xf0, 0x00, 0x00, 0x0e, 0x02, 0x03, 0x65, 0xf7};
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
			if (e.size() > 8 && e[0] == 0xf0 && e[4] == 0x02 && e[5] == 0x02 && e[6] == 0x65) {
				++dumps;
				size = e.size();
				const bool clean = e.back() == 0xf7 && std::all_of(e.begin() + 1, e.end() - 1, [](uint8_t b) { return b < 0x80; });
				check(clean, "the dump is F0 00 00 0E 02 02 65 to F7, data bytes only between");
			} else if (e != ask)
				++others;
		}
		std::printf("  %zu events in %.1f s: %d dumps (%zu bytes), %d others\n", out.size(), took, dumps, size, others);
		check(dumps == 1 && size == 7 + 100 * 147 + 1 && others == 0, "a dump of all 100 programs reaches the host as one SysEx, all 14,708 bytes, with nothing else");
	}

	std::printf(g_failures ? "\n%d FAILED\n" : "\nAll passed.\n", g_failures);
	return g_failures ? 1 : 0;
}
