// Headless plugin test: runs TR808Processor without a host. Checks that the firmware sequencer
// follows a fake host transport (DIN sync) and START/STOP on the internal clock, that MIDI plays
// the voices (velocity 100 and up accents), that the idle board sleeps and wakes as before, that
// voice mode works without the ROM, and that state (parameters + RAM) round-trips.
//   tr808plugintest [OUT_DIR]   (writes sync.wav, midi.wav, internal.wav when given; TR808_QUICK=1:
//                               the stress and long runs cut short)
//   tr808plugintest --panel OUT.png [SCALE] [running|off] [service] [zoom=Z@X,Y] [setup=N] [part]
//     (draws the hardware view; running: in 1st PART, BD selected, a rhythm playing; service:
//     SERVICE, zoomed Z times onto panel mm X, Y; setup: trimmer N's procedure on the scope; part:
//     SERVICE with PARTS' VR6 as under the mouse; bddecaymax=V: VR6 there, 0-1; standalone: as the
//     app shows it; patterns: SYNC on PATTERN, a note held; keys: the key list)
//   tr808plugintest --patterns   (the SYNC: PATTERN checks alone)
//   tr808plugintest --factory DIR   (the factory rhythms from the sequencer, as WAVs)
//   tr808plugintest --service [DIR]   (the SERVICE checks alone; DIR: the view's shots, whole and
//                                     zoomed)
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>

namespace {
struct FakePlayHead : juce::AudioPlayHead {
	bool playing = false;
	double bpm = 120, ppq = 0;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo p;
		p.setIsPlaying(playing);
		p.setBpm(bpm);
		p.setPpqPosition(ppq);
		p.setTimeSignature(TimeSignature{4, 4});
		return p;
	}
};

double rms(const juce::AudioBuffer<float> &b, int from, int n)
{
	double s = 0;
	int k = 0;
	for (int i = std::max(0, from); i < from + n && i < b.getNumSamples(); ++i, ++k)
		s += double(b.getSample(0, i)) * b.getSample(0, i);
	return std::sqrt(s / std::max(1, k));
}

juce::AudioBuffer<float> run(TR808Processor &p, FakePlayHead &ph, double seconds, double rate, juce::MidiBuffer *midiAll = nullptr)
{
	const int block = 512;
	const int total = int(seconds * rate);
	juce::AudioBuffer<float> out(1, total);
	juce::AudioBuffer<float> buf(2, block);
	for (int pos = 0; pos < total; pos += block) {
		const int n = std::min(block, total - pos);
		buf.setSize(2, n, false, false, true);
		buf.clear();
		juce::MidiBuffer midi;
		if (midiAll)
			for (const auto m : *midiAll)
				if (m.samplePosition >= pos && m.samplePosition < pos + n)
					midi.addEvent(m.getMessage(), m.samplePosition - pos);
		p.processBlock(buf, midi);
		out.copyFrom(0, pos, buf, 0, 0, n);
		if (ph.playing)
			ph.ppq += n / rate * ph.bpm / 60.0;
	}
	return out;
}

void save(const juce::File &dir, const char *name, const juce::AudioBuffer<float> &b, double rate)
{
	if (dir == juce::File())
		return;
	auto f = dir.getChildFile(name);
	f.deleteFile();
	juce::WavAudioFormat wav;
	std::unique_ptr<juce::OutputStream> s(f.createOutputStream());
	const auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(32).withSampleFormat(
	    juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
	auto w = wav.createWriterFor(s, opts);
	w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
}

// Onsets: the starts of the sound's 1 ms windows that jump 12 dB over the window before.
std::vector<double> onsets(const juce::AudioBuffer<float> &b, double rate)
{
	std::vector<double> t;
	const int w = int(0.001 * rate);
	double last = 1e-9;
	for (int i = 0; i + w < b.getNumSamples(); i += w) {
		const double r = rms(b, i, w);
		if (r > 1e-3 && r > 4 * last && (t.empty() || i / rate - t.back() > 0.1))
			t.push_back(i / rate);
		last = std::max(r, 1e-9);
	}
	return t;
}

// Each hit's start against the grid line it belongs to (every `period` s from 0, from line
// `first`): the first sample over a tenth of the hit's peak, from 3 ms before the line to 30 ms
// after, less `latency` samples (what the host takes off). Lines without a hit are skipped.
std::vector<double> hitLags(const juce::AudioBuffer<float> &b, double rate, double period, int first, int latency)
{
	std::vector<double> lags;
	for (int k = first;; ++k) {
		const int a = int(std::lround((k * period - 0.003) * rate)) + latency, e = a + int(0.033 * rate);
		if (e >= b.getNumSamples())
			break;
		float peak = 0;
		for (int i = std::max(0, a); i < e; ++i)
			peak = std::max(peak, std::abs(b.getSample(0, i)));
		if (peak < 1e-3f)
			continue;
		for (int i = std::max(0, a); i < e; ++i)
			if (std::abs(b.getSample(0, i)) > 0.1f * peak) {
				lags.push_back((i - latency) / rate - k * period);
				break;
			}
	}
	return lags;
}

double mean(const std::vector<double> &v)
{
	double s = 0;
	for (double x : v)
		s += x;
	return v.empty() ? 0 : s / double(v.size());
}

int failures = 0;
void check(bool ok, const char *what)
{
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++failures;
}

void set(TR808Processor &p, const char *id, float v)
{
	p.params().getParameter(id)->setValueNotifyingHost(v);
}
void choose(TR808Processor &p, const char *id, int index)
{
	auto *c = dynamic_cast<juce::AudioParameterChoice *>(p.params().getParameter(id));
	c->setValueNotifyingHost(c->convertTo0to1(float(index)));
}
} // namespace

// The standalone app: no HOST on the SYNC pill (the app has no transport for it), and no pill without the ROM, a state from
// a DAW with SYNC on HOST loads with it off, and the bar's other pills still click right. In a DAW, HOST is there and works.
void standaloneChecks(const juce::MemoryBlock &rom, double rate)
{
	using V = tr808::HardwareView;
	using lemus::panel::Bar;
	std::printf("\nThe standalone app: no SYNC\n");
	const float y = float(V::kPanelHeight) + float(V::kBarHeight) / 2;
	const float syncX = Bar::kLeft + Bar::kSyncList / 2, rearX = Bar::kLeft + Bar::kSyncList + Bar::kGap + Bar::kRear / 2;
	auto click = [](V &v, juce::Point<float> at) {
		const auto now = juce::Time::getCurrentTime();
		const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	auto sync = [](TR808Processor &p) { return p.params().getParameter("sync")->getValue() > 0.5f; };
	juce::MemoryBlock synced; // a state saved in a DAW with SYNC on
	{
		TR808Processor p(nullptr);
		p.prepareToPlay(rate, 512);
		V v(p);
		v.setBounds(0, 0, V::kWidth, V::kHeight);
		check(!TR808Processor::standaloneApp(), "in a DAW: not the app");
		check(lemus::test::pickSync(v, {syncX, y}, "HOST") && sync(p), "in a DAW: SYNC, the bar's first pill, goes to HOST");
		p.getStateInformation(synced);
		lemus::test::syncListChecks(p, v, {syncX, y}, {"OFF", "HOST"}, check); // (without the ROM no pattern can play)
		click(v, {rearX, y});
		check(v.rearShown(), "in a DAW: REAR is the pill after SYNC");
		p.setStateInformation(synced.getData(), int(synced.getSize()));
		check(sync(p), "in a DAW: a state saved with SYNC on loads with it on");
	}
	const auto list = [&](const juce::StringArray &settings) {
		TR808Processor p(&rom);
		p.prepareToPlay(rate, 512);
		V v(p);
		v.setBounds(0, 0, V::kWidth, V::kHeight);
		lemus::test::syncListChecks(p, v, {syncX, y}, settings, check);
	};
	list({"OFF", "HOST", "PATTERN"});
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	list({"OFF", "PATTERN"});
	{
		TR808Processor p(nullptr);
		p.prepareToPlay(rate, 512);
		p.setStateInformation(synced.getData(), int(synced.getSize()));
		check(TR808Processor::standaloneApp() && !sync(p), "standalone: a state from a DAW with SYNC on loads with it off, there is no transport to follow");
		V v(p);
		v.setBounds(0, 0, V::kWidth, V::kHeight);
		check(!sync(p), "standalone: and it stays off with the panel open");
		click(v, {Bar::kLeft + Bar::kRear + Bar::kGap / 2, y}); // SYNC's in a DAW; here between REAR and SERVICE
		check(!v.rearShown() && !sync(p), "standalone: a click between the bar's pills does nothing");
		click(v, {Bar::kLeft + 8, y});
		check(v.rearShown() && !sync(p), "standalone: the bar's first pill is REAR");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
}

// --panel OUT.png [SCALE] [running|off] [--artwork PACK.svg]: draws the hardware view (no window)
// into a PNG and quits; running: a pattern playing; off: switched off; with an artwork pack, its marks.
int panelShot(const char *path, float scale, bool running, bool off, const char *artworkPath, bool service = false, float zoom = 1,
              juce::Point<float> at = {}, int setup = -1, bool rear = false, bool part = false, float decayMax = -1, bool standalone = false,
              bool patterns = false, bool keys = false)
{
	if (standalone) // as the standalone app shows it, after a state from a DAW with SYNC on
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	juce::MemoryBlock rom, artwork;
	juce::File(TR808_ROM_PATH).loadFileAsData(rom);
	if (artworkPath != nullptr)
		juce::File::getCurrentWorkingDirectory().getChildFile(artworkPath).loadFileAsData(artwork);
	TR808Processor p(&rom, lemus::Artwork::parse(artworkPath != nullptr ? &artwork : nullptr));
	p.prepareToPlay(48000, 512);
	if (decayMax >= 0)
		p.params().getParameter("bddecaymax")->setValueNotifyingHost(decayMax);
	if (running) {
		// BASIC RHYTHM 1 in 1st PART with BD selected: its steps lit, the running light on them
		tr808::Machine m;
		std::vector<uint16_t> steps(16, 0);
		for (int s = 0; s < 16; ++s)
			steps[size_t(s)] = uint16_t((s % 4 == 0 ? tr808::kBitBD : 0) | (s % 2 == 0 ? tr808::kBitCH : 0));
		m.writePattern(0, 0, steps, 2);
		p.setRam(std::vector<uint8_t>(m.ram().begin(), m.ram().end()));
		p.params().getParameter(TR808Processor::kModeId)->setValueNotifyingHost(1.0f / 5);
		p.params().getParameter(TR808Processor::kInstrumentId)->setValueNotifyingHost(1.0f / 11);
		juce::AudioBuffer<float> buf(2, 512);
		juce::MidiBuffer midi;
		for (int b = 0; b < 40; ++b) {
			if (b == 4)
				p.setKey(TR808Processor::Step1, true); // pick BASIC RHYTHM 1
			if (b == 20)
				p.setKey(TR808Processor::Step1, false);
			if (b == 24)
				p.setKey(TR808Processor::StartStop, true);
			if (b == 25)
				p.setKey(TR808Processor::StartStop, false);
			p.processBlock(buf, midi);
		}
		for (int b = 0; b < 60; ++b)
			p.processBlock(buf, midi);
	}
	if (patterns) { // a note plays BASIC RHYTHM 3's variation B
		set(p, "patterns", 1.0f);
		juce::AudioBuffer<float> buf(2, 512);
		for (int b = 0; b < 60; ++b) {
			juce::MidiBuffer midi;
			if (b == 20)
				midi.addEvent(juce::MidiMessage::noteOn(1, TR808Processor::kPatternNote + 14, juce::uint8(100)), 0);
			p.processBlock(buf, midi);
		}
	}
	if (off) {
		p.setPower(false);
		juce::AudioBuffer<float> buf(2, 512);
		juce::MidiBuffer midi;
		for (int b = 0; b < 4; ++b)
			p.processBlock(buf, midi);
	}
	if (standalone) { // a state from a DAW with SYNC on, loaded in the app
		p.params().getParameter("sync")->setValueNotifyingHost(1.0f);
		juce::MemoryBlock b;
		p.getStateInformation(b);
		p.setStateInformation(b.getData(), int(b.getSize()));
	}
	tr808::HardwareView view(p);
	view.setBounds(0, 0, tr808::HardwareView::kWidth, tr808::HardwareView::kHeight);
	if (keys)
		view.showHelp(true);
	if (rear) { // the rear panel, with cables in BD and SD
		p.setCable(tr808::Voice::BD, true);
		p.setCable(tr808::Voice::SD, true);
		view.showRear(true);
	}
	if (service) {
		view.showService(true);
		if (zoom > 1)
			view.serviceView(zoom, at);
		if (part)
			view.serviceHotPart();
		if (setup >= 0) { // the procedure on the scope, the board run past it (TM3's: a clap played)
			view.serviceSetUp(setup);
			juce::AudioBuffer<float> buf(2, 512);
			for (int b = 0; b < 100; ++b) {
				juce::MidiBuffer midi;
				if (b % 50 == 4)
					midi.addEvent(juce::MidiMessage::noteOn(10, 39, juce::uint8(50)), 0);
				p.processBlock(buf, midi);
			}
			view.serviceSweep();
		}
	}
	const auto image = view.createComponentSnapshot(view.getLocalBounds(), true, scale);
	const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(path);
	out.deleteFile();
	juce::FileOutputStream stream(out);
	juce::PNGImageFormat().writeImageToStream(image, stream);
	std::printf("%s: %d x %d\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
	return 0;
}

// SERVICE: each trimmer's procedure reads the unit's own target on its test point; the unit's serial
// number and portion and the trims round-trip with the session; the 000300-010599 board's clap is
// louder by what R346 and R332 give; every netlist pin can be probed; the board's voices still run as jobs. With DIR: the
// view's shots, whole and zoomed.
void service(const juce::File &dir)
{
	const double rate = 48000;
	juce::MemoryBlock rom;
	juce::File(TR808_ROM_PATH).loadFileAsData(rom);
	char what[300];
	auto runFor = [&](TR808Processor &p, double seconds, juce::MidiBuffer *m = nullptr) {
		FakePlayHead ph;
		p.setPlayHead(&ph);
		return run(p, ph, seconds, rate, m);
	};
	// 1. The procedures (SN p.14), through the view's SET UP
	{
		TR808Processor p(&rom);
		p.prepareToPlay(rate, 512);
		set(p, "tempo", 1.0f); // TM2's: TEMPO and FINE fully clockwise
		set(p, "fine", 1.0f);
		tr808::HardwareView view(p);
		view.setBounds(0, 0, tr808::HardwareView::kWidth, tr808::HardwareView::kHeight);
		view.showService(true);
		const auto unit = tr808::unitCalibration();
		struct Want {
			int trimmer;
			const char *tp;
			double target, tolerance; // the reading, and the share it may be off
			const char *unit;
		};
		const Want wants[] = {
			{0, "TP2", 1.9, 0.002, "ms"},
			{1, "TP3", 1000.0 / (24 * 300.0) * 60, 0.002, "ms"},
			{3, "TP4", p.tp4PerNoiseRms() * unit.noiseRms * 1000, 0.05, "mV rms"},
			{4, "TP6", 1000 / unit.cbHz1, 0.003, "ms"},
			{5, "TP7", 1000 / unit.cbHz2, 0.003, "ms"},
		};
		for (const auto &w : wants) {
			view.serviceSetUp(w.trimmer);
			runFor(p, 1.0);
			view.serviceSweep();
			const double got = view.serviceReading();
			std::snprintf(what, sizeof what, "service: the unit's %s reads %.4g %s by its procedure (%.4g wanted)", w.tp, got, w.unit, w.target);
			check(std::abs(got / w.target - 1) < w.tolerance, what);
		}
		// TM3's: CP with LEVEL fully clockwise, its peak to peak at TP5 (the notes' picture: 6 Vp-p)
		set(p, "cp_level", 1.0f);
		view.serviceSetUp(2);
		juce::MidiBuffer clap;
		clap.addEvent(juce::MidiMessage::noteOn(10, 39, juce::uint8(50)), int(0.3 * rate));
		runFor(p, 0.6, &clap);
		view.serviceSweep();
		std::printf("      service: the unit's TP5 with CP LEVEL fully clockwise: %.2f Vp-p (the notes' picture: 6)\n", view.serviceReading());
		if (dir != juce::File()) {
			// the shots: the whole view with TM1's procedure (the cowbell's square), and zoomed onto it
			view.serviceSetUp(4);
			runFor(p, 0.5);
			view.serviceSweep();
			for (const auto &[name, zoom] : {std::pair<const char *, float>{"service.png", 1.0f}, {"service-zoom.png", 4.0f}}) {
				if (zoom > 1)
					view.serviceView(zoom, {445, 236});
				const auto image = view.createComponentSnapshot(view.getLocalBounds(), true, 2.0f);
				const auto f = dir.getChildFile(name);
				f.deleteFile();
				juce::FileOutputStream stream(f);
				juce::PNGImageFormat().writeImageToStream(image, stream);
				std::printf("      %s\n", f.getFullPathName().toRawUTF8());
			}
		}
	}
	// 2. The unit and its trims round-trip with the session
	{
		TR808Processor a(&rom);
		a.setSerial(300);
		a.setPortionChanged(false);
		set(a, "tm_cb1", 0.123f);
		set(a, "tm_noise", 0.456f);
		juce::MemoryBlock st;
		a.getStateInformation(st);
		TR808Processor b(&rom);
		b.setStateInformation(st.getData(), int(st.getSize()));
		bool trims = true;
		for (const char *id : TR808Processor::kTrimIds)
			trims = trims && b.params().getParameter(id)->getValue() == a.params().getParameter(id)->getValue();
		check(b.serial() == 300 && !b.portionChanged() && trims
		          && std::abs(b.params().getParameter("tm_cb1")->getValue() - 0.123f) < 1e-6,
		      "service: the serial number, the portion and the trims round-trip with the session");
		TR808Processor c(&rom);
		check(c.serial() == tr808::kFittedSerial && c.portionChanged(),
		      "service: a new instance is the fitted unit, SN 103852, the portion changed");
	}
	// CIRCUIT by the mouse: EARLY and LATE; a session's earlier unit, no longer offered, loads as it was
	{
		TR808Processor a(&rom);
		a.setUnit(50000, false); // the later board with the early snare
		juce::MemoryBlock st;
		a.getStateInformation(st);
		TR808Processor o(&rom);
		o.setStateInformation(st.getData(), int(st.getSize()));
		const bool kept = o.serial() == 50000 && !o.portionChanged();
		tr808::HardwareView view(o);
		view.setBounds(0, 0, tr808::HardwareView::kWidth, tr808::HardwareView::kHeight);
		view.showService(true);
		auto click = [&](int i) {
			const auto c = tr808::HardwareView::serviceCircuitRow(i).getCentre();
			const auto now = juce::Time::getCurrentTime();
			const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), c, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &view, &view, now, c, now, 1, false);
			view.mouseDown(e);
			view.mouseUp(e);
		};
		click(0);
		const bool early = o.serial() == tr808::kEarlySerial && !o.portionChanged() && o.params().getParameter("tm_cb1")->getValue() == float(o.unitTrim(4));
		click(1);
		const bool late = o.serial() == tr808::kFittedSerial && o.portionChanged();
		check(kept && early && late, "service: CIRCUIT's EARLY and LATE by the mouse, with their trims; a session's earlier unit (SN 050000, early snare) loads as it was");
	}
	// 3. The 000300-010599 board's clap. Its R332 22k feeds IC21b's band-pass more noise, for the
	// bursts (the OTA, IC22) and the reverb (Q70); its R346 1k gives the reverb's VCA a larger share
	// of it (R342 15k over R346). On the board itself, R332 and R346 alone (the same noise), each
	// path at its coupling capacitor into IC19b (C150, C152), against what the band-pass (its
	// admittances, over the noise's flat band) and the divider give; then the whole board, with its
	// 22k gate (R106: less gate drive, a weaker trig into the envelopes), at the clap's jack, TM4 at
	// the late board's gain of IC24a (the first noise generator has R127 4.7k with it).
	{
		auto paths = [&](bool early, double &ota, double &reverb) {
			tr808::VoiceBoard b;
			auto cal = tr808::unitCalibration();
			if (early)
				cal.parts["cp.r332"] = 22e3, cal.parts["cp.r346"] = 1e3;
			b.setCalibration(cal);
			b.prepare(rate);
			std::vector<float> out(512), a, c;
			for (int k = 0; k < 40; ++k)
				b.render(out.data(), 512);
			b.setProbe(0, "cp.c150");
			b.setProbe(1, "cp.c152");
			auto take = [&](int n) {
				b.render(out.data(), n);
				const int f = n * b.factor();
				a.insert(a.end(), b.probeSamples(0), b.probeSamples(0) + f);
				c.insert(c.end(), b.probeSamples(1), b.probeSamples(1) + f);
			};
			b.setLines(true, tr808::kBitCP);
			take(58); // the trigger's 1.2 ms
			b.setLines(false, 0);
			for (int k = 0; k < 32; ++k)
				take(512);
			auto acRms = [](const std::vector<float> &x) {
				double mean = 0, sq = 0;
				for (float v : x)
					mean += v;
				mean /= double(x.size());
				for (float v : x)
					sq += (v - mean) * (v - mean);
				return std::sqrt(sq / double(x.size()));
			};
			ota = acRms(a);
			reverb = acRms(c);
		};
		double ol, rl, oe, re;
		paths(false, ol, rl);
		paths(true, oe, re);
		const auto cal = tr808::unitCalibration();
		auto bandPower = [&](double r332) { // IC21b's multiple-feedback band-pass, |H|^2 over the band
			const double c127 = 1.8e-9, r333 = 10e3, c128 = cal.parts.at("cp.c128"), c129 = cal.parts.at("cp.c129"), r334 = 100e3;
			double sum = 0;
			for (double f = 20; f < 20000; f *= 1.01) {
				const std::complex<double> s(0, 2 * 3.14159265358979 * f);
				const auto y1 = 1 / r332 + s * c127, y2 = std::complex<double>(1 / r333), y3 = s * c128, y4 = s * c129, y5 = std::complex<double>(1 / r334);
				sum += std::norm(y1 * y3 / (y5 * (y1 + y2 + y3 + y4) + y3 * y4)) * f * 0.01;
			}
			return sum;
		};
		const double r332 = 10 * std::log10(bandPower(22e3) / bandPower(27e3)), r346 = 20 * std::log10((1000.0 / 16000) / (680.0 / 15680));
		const double dOta = 20 * std::log10(oe / ol), dReverb = 20 * std::log10(re / rl);
		std::snprintf(what, sizeof what, "service: R332 22k and R346 1k: the clap's bursts %+.2f dB (R332 gives %+.2f), its reverb %+.2f dB (with R346: %+.2f)", dOta,
		              r332, dReverb, r332 + r346);
		check(std::abs(dOta - r332) < 0.5 && std::abs(dReverb - (r332 + r346)) < 0.6, what);
		auto clap = [&](int serial) {
			TR808Processor p(&rom);
			if (serial != tr808::kFittedSerial) {
				const float late = p.params().getParameter("tm_noise")->getValue();
				p.setSerial(serial);
				set(p, "tm_noise", late + 4.7f / 22);
			}
			p.prepareToPlay(rate, 512);
			runFor(p, 0.5);
			juce::MidiBuffer m;
			m.addEvent(juce::MidiMessage::noteOn(10, 39, juce::uint8(50)), int(0.05 * rate));
			const auto out = runFor(p, 0.45, &m);
			return rms(out, int(0.05 * rate), int(0.35 * rate));
		};
		const double dJack = 20 * std::log10(clap(300) / clap(tr808::kFittedSerial));
		std::snprintf(what, sizeof what, "service: SN 000300-010599's clap, its gate 22k too: %+.2f dB at the master out against the late board's", dJack);
		check(dJack > 0.5, what);
	}
	// 4. Every pin of every part the netlists draw is a node the scope can probe; the scope's probe
	// on the clap's netlist node "out" reads what the board hands its jack (jack.cp)
	{
		tr808::VoiceBoard board;
		board.setCalibration(tr808::unitCalibration());
		board.prepare(48000);
		const auto &parts = tr808::VoiceBoard::parts();
		int pins = 0, missing = 0;
		std::map<std::string, int> kinds;
		std::string first;
		for (const auto &pt : parts) {
			++kinds[pt.ref.substr(0, pt.ref.find_first_of("0123456789"))];
			for (const auto &[pin, node] : pt.pins) {
				++pins;
				if (!board.setProbe(0, node)) {
					++missing;
					if (missing <= 8)
						first += pt.ref + " " + pin + " " + node + "; ";
				}
			}
		}
		board.setProbe(0, "");
		std::snprintf(what, sizeof what, "service: %d parts (%d R, %d C, %d D, %d Q, %d IC sections, %d VR, %d TM), %d pins, %d not probeable %s",
		              int(parts.size()), kinds["R"], kinds["C"], kinds["D"], kinds["Q"], kinds["IC"], kinds["VR"], kinds["TM"], pins, missing, first.c_str());
		check(parts.size() > 600 && missing == 0 && kinds["TM"] == 2, what);
	}
	{
		TR808Processor p(&rom);
		p.prepareToPlay(rate, 512);
		runFor(p, 0.5);
		p.setProbe(0, "cp.out");
		p.setProbe(1, "jack.cp");
		juce::MidiBuffer m;
		m.addEvent(juce::MidiMessage::noteOn(10, 39, juce::uint8(127)), int(0.05 * rate));
		runFor(p, 0.3, &m);
		const int n = int(0.3 * p.probeRate());
		std::vector<float> a(static_cast<size_t>(n)), b(static_cast<size_t>(n)), t(static_cast<size_t>(n));
		const uint32_t end = p.probeWritten();
		p.readProbe(0, a.data(), n, end);
		p.readProbe(1, b.data(), n, end);
		p.readProbe(2, t.data(), n, end);
		double worst = 0, peak = 0;
		bool trig = false;
		for (int i = 0; i < n; ++i) {
			worst = std::max(worst, double(std::abs(a[size_t(i)] - b[size_t(i)])));
			peak = std::max(peak, double(std::abs(b[size_t(i)])));
			trig = trig || (uint32_t(t[size_t(i)]) & tr808::kBitCP);
		}
		std::snprintf(what, sizeof what, "service: the scope's probe on cp.out is the clap's jack (%.2f V peak, %.1e V apart), its gate seen", peak, worst);
		check(p.probeFound(0) && p.probeFound(1) && peak > 0.5 && worst < 1e-4 && trig, what);
	}
	// 5. Each unit's board runs its voices as jobs (the probes and the revisions leave the jobs'
	// grouping alone)
	{
		bool jobs = true;
		for (int serial : {1, 300, tr808::kFittedSerial})
			for (bool late : {false, true}) {
				TR808Processor p(&rom);
				p.setSerial(serial);
				p.setPortionChanged(late);
				p.prepareToPlay(rate, 512);
				jobs = jobs && p.boardRunsJobs();
			}
		check(jobs, "service: every serial number's board, either portion, runs its voices as jobs");
	}
}

// Every drum note the voices answer to (the congas, claves and maracas as rows of their own).
const int kDrumNotes[] = {36, 37, 38, 39, 42, 43, 46, 47, 49, 50, 56, 62, 63, 64, 70, 75};

// Random automation of every parameter (the trimmers too), MIDI, panel keys, cables and the unit's
// serial number and block sizes from 1 to 1024: nothing but finite, bounded output, and once it all
// stops the board goes back to sleep.
void stress(const juce::MemoryBlock &rom, double rate)
{
	std::printf("\nStress: random settings, MIDI, keys, cables, units and block sizes\n");
	TR808Processor p(&rom);
	auto layout = p.getBusesLayout();
	for (int b = 1; b < layout.outputBuses.size(); ++b)
		layout.outputBuses.getReference(b) = juce::AudioChannelSet::mono();
	check(p.setBusesLayout(layout), "stress: every MULTI OUT on");
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 1024);
	juce::Random rng(808);
	auto &params = p.getParameters();
	const auto serials = tr808::boardSerials();
	const int channels = p.getTotalNumOutputChannels(), total = int((std::getenv("TR808_QUICK") ? 6 : 30) * rate);
	bool ok = true;
	float peak = 0;
	int blocks = 0, nextUnit = 0;
	for (int pos = 0; pos < total && ok;) {
		const int n = rng.nextInt(4) == 0 ? 1 + rng.nextInt(16) : 1 + rng.nextInt(1024);
		for (int k = 0; k < 3; ++k) {
			// (all but the last, PATTERN, which has a run of its own: patternChecks)
			auto *param = dynamic_cast<juce::AudioProcessorParameterWithID *>(params[rng.nextInt(params.size() - 1)]);
			if (param != nullptr && param->paramID != "sync")
				param->setValueNotifyingHost(rng.nextInt(3) == 0 ? (rng.nextBool() ? 1.0f : 0.0f) : rng.nextFloat());
		}
		if (rng.nextInt(40) == 0)
			p.setCable(tr808::Voice(rng.nextInt(tr808::kVoices)), rng.nextBool());
		if (rng.nextInt(8) == 0)
			p.setKey(TR808Processor::Step1 + rng.nextInt(16), rng.nextBool());
		if (rng.nextInt(60) == 0)
			p.setKey(TR808Processor::StartStop, rng.nextBool());
		if (rng.nextInt(60) == 0)
			p.setKey(TR808Processor::Tap, rng.nextBool());
		if (pos >= nextUnit) {
			nextUnit = pos + int(4 * rate);
			p.setSerial(rng.nextBool() ? tr808::kFittedSerial : serials[size_t(rng.nextInt(int(serials.size())))]);
		}
		juce::AudioBuffer<float> buf(channels, n);
		buf.clear();
		juce::MidiBuffer midi;
		for (int k = rng.nextInt(4); k > 0; --k)
			midi.addEvent(juce::MidiMessage::noteOn(10, kDrumNotes[rng.nextInt(int(std::size(kDrumNotes)))], uint8_t(1 + rng.nextInt(127))), rng.nextInt(n));
		p.processBlock(buf, midi);
		for (int ch = 0; ch < channels; ++ch)
			for (int i = 0; i < n; ++i) {
				const float v = buf.getSample(ch, i);
				ok = ok && std::isfinite(v) && std::abs(v) < 8.0f;
				peak = std::max(peak, std::abs(v));
			}
		pos += n;
		++blocks;
	}
	char what[160];
	std::snprintf(what, sizeof what, "stress: finite and bounded (%d blocks, peak %.2f)", blocks, peak);
	check(ok, what);
	// let go of everything, stop the sequencer, a plain setting, and wait
	for (int k = 0; k < 16; ++k)
		p.setKey(TR808Processor::Step1 + k, false);
	p.setKey(TR808Processor::Tap, false);
	p.setKey(TR808Processor::StartStop, false);
	juce::MidiBuffer none;
	run(p, ph, 0.2, rate, &none);
	if (p.snapshot().running) {
		p.setKey(TR808Processor::StartStop, true);
		run(p, ph, 0.2, rate, &none);
		p.setKey(TR808Processor::StartStop, false);
	}
	auto tail = run(p, ph, 20.0, rate, &none);
	bool finite = true;
	for (int i = 0; i < tail.getNumSamples(); ++i)
		finite = finite && std::isfinite(tail.getSample(0, i));
	check(finite && !p.snapshot().running && p.voiceAsleep(), "stress: afterwards the board stops and sleeps");
	check(std::isinf(p.getTailLengthSeconds()), "an endless tail: hosts keep running its sequencer");
}

// The voices hit for a long time at the knobs' extremes on each board: once the long decays have
// built up (about 12 s at full), the level holds to the end, and the board goes back to sleep.
void longRun(const juce::MemoryBlock &rom, double rate)
{
	const bool quick = std::getenv("TR808_QUICK") != nullptr;
	const double seconds = quick ? 30 : 60;
	std::printf("\nLong run (%.0f s each, the knobs' extremes, each board)\n", seconds);
	const auto serials = tr808::boardSerials();
	std::vector<int> units(serials.begin(), serials.end());
	units.push_back(tr808::kFittedSerial);
	if (quick)
		units = {tr808::kFittedSerial};
	for (int unit : units)
		for (float value : {1.0f, 0.0f}) {
			TR808Processor p(&rom);
			p.setSerial(unit);
			for (auto *raw : p.getParameters())
				if (auto *param = dynamic_cast<juce::AudioParameterFloat *>(raw)) {
					const auto &id = param->paramID;
					if (!id.startsWith("tm_") && id != "tempo" && id != "fine") // the trimmers stay at the unit's own
						param->setValueNotifyingHost(id.containsIgnoreCase("level") || id == "volume" ? 1.0f : value);
				}
			FakePlayHead ph;
			p.setPlayHead(&ph);
			p.prepareToPlay(rate, 512);
			juce::MidiBuffer midi;
			const int count = int(std::size(kDrumNotes));
			for (int step = 0; step * 0.125 < seconds; ++step) { // 16ths at 120 BPM, each voice in turn, on a kick
				const int at = int(step * 0.125 * rate);
				midi.addEvent(juce::MidiMessage::noteOn(10, kDrumNotes[step % count], uint8_t(step % 4 == 0 ? 127 : 90)), at);
				if (step % 4 == 0)
					midi.addEvent(juce::MidiMessage::noteOn(10, 36, uint8_t(110)), at);
			}
			const auto x = run(p, ph, seconds, rate, &midi);
			bool finite = true;
			for (int i = 0; i < x.getNumSamples(); ++i)
				finite = finite && std::isfinite(x.getSample(0, i)) && std::abs(x.getSample(0, i)) < 8.0f;
			const int window = int(4 * rate);
			const double early = rms(x, int(20 * rate), window), late = rms(x, x.getNumSamples() - window, window);
			juce::MidiBuffer none;
			run(p, ph, 20.0, rate, &none);
			char what[200];
			std::snprintf(what, sizeof what, "SN %06d, knobs %s: level holds (rms %.3f at 20 s, %.3f at the end), then sleeps", unit, value > 0.5f ? "full" : "zero", early, late);
			check(finite && early > 1e-3 && late < 1.05 * early && late > 0.95 * early && p.voiceAsleep(), what);
		}
}

// --factory DIR: ROCK, BOSSA NOVA, MAMBO and SAMBA from a new instance's own sequencer, every knob at
// its default, BASIC-VARIATION at AB: four bars (A, B, A, B) at the default tempo, then the tail.
int factoryClips(const char *path)
{
	const double rate = 48000;
	const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(path);
	dir.createDirectory();
	juce::MemoryBlock rom;
	juce::File(TR808_ROM_PATH).loadFileAsData(rom);
	const std::pair<const char *, int> rhythms[] = {{"rock", 2}, {"bossa-nova", 3}, {"mambo", 4}, {"samba", 5}};
	for (const auto &[name, key] : rhythms) {
		TR808Processor p(&rom);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		choose(p, TR808Processor::kModeId, 3); // MANUAL PLAY
		choose(p, "variation", 1);             // AB
		run(p, ph, 0.2, rate);
		p.setKey(TR808Processor::Step1 + key, true);
		run(p, ph, 0.15, rate);
		p.setKey(TR808Processor::Step1 + key, false);
		run(p, ph, 0.15, rate);
		p.setKey(TR808Processor::StartStop, true);
		const auto start = run(p, ph, 0.1, rate);
		p.setKey(TR808Processor::StartStop, false);
		const auto bars = run(p, ph, 4 * 2.0 - 0.1, rate);
		p.setKey(TR808Processor::StartStop, true); // stopped at the end of the fourth bar: the tail rings on
		const auto stop = run(p, ph, 0.1, rate);
		p.setKey(TR808Processor::StartStop, false);
		const auto tail = run(p, ph, 1.4, rate);
		juce::AudioBuffer<float> all(1, start.getNumSamples() + bars.getNumSamples() + stop.getNumSamples() + tail.getNumSamples());
		int at = 0;
		for (const auto *b : {&start, &bars, &stop, &tail}) {
			all.copyFrom(0, at, *b, 0, 0, b->getNumSamples());
			at += b->getNumSamples();
		}
		juce::WavAudioFormat wav;
		const auto file = dir.getChildFile(juce::String(name) + ".wav");
		file.deleteFile();
		std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(file), rate, 1, 24, {}, 0));
		writer->writeFromAudioSampleBuffer(all, 0, all.getNumSamples());
		std::printf("%s: peak %.3f\n", file.getFullPathName().toRawUTF8(), all.getMagnitude(0, 0, all.getNumSamples()));
	}
	return 0;
}

// BD DECAY MAX (SERVICE, PARTS: VR6): by default the printed 500k, the kick at full DECAY falling to
// a tenth in the service notes' 0.80 s, at the top the measured unit's 585k and its 1.19 s; at the
// default, kicks hit on each other's tails stay level (docs/improvements.md S12), at the top they
// wander; moving it plays as a fresh unit set there; a session saved before it loads at the top, as
// it sounded; in the view, its row drags across and a double-click puts it back.
void bdDecayMax(const juce::MemoryBlock &rom, double rate)
{
	char what[260];
	check(tr808::bdDecayPot(float(tr808::kBdDecayPrintedS)) == tr808::kBdDecayPrintedPot &&
	          tr808::bdDecayPot(float(tr808::kBdDecayFittedS)) == tr808::kBdDecayFittedPot,
	      "bd decay max: its ends are the printed 500k and the measured unit's 585k exactly");
	// unaccented kicks at full DECAY, quarter notes at `bpm` from 0.1 s; `moveTo` (0-1) sets BD DECAY
	// MAX a second before them
	auto kicks = [&](float decayMax, int hits, double bpm, float moveTo = -1) {
		TR808Processor p(&rom);
		set(p, "bddecaymax", decayMax);
		set(p, "bd_decay", 1.0f);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		run(p, ph, 3.0, rate); // past the power-on
		if (moveTo >= 0) {
			run(p, ph, 1.0, rate);
			set(p, "bddecaymax", moveTo);
		}
		juce::MidiBuffer m;
		for (int k = 0; k < hits; ++k)
			m.addEvent(juce::MidiMessage::noteOn(10, 36, uint8_t(90)), int((0.1 + k * 60 / bpm) * rate)); // unaccented
		return run(p, ph, 0.1 + hits * 60 / bpm + 2.0, rate, &m);
	};
	// the time from the kick's peak to a tenth of it, by its half-cycles' peaks
	auto tenth = [rate](const juce::AudioBuffer<float> &b) {
		const float *x = b.getReadPointer(0);
		std::vector<std::pair<double, double>> pk; // (time, peak)
		int from = int(0.1 * rate);
		for (int i = from + 1; i < b.getNumSamples(); ++i)
			if ((x[i - 1] < 0) != (x[i] < 0)) {
				double m = 0;
				int at = from;
				for (int k = from; k < i; ++k)
					if (std::abs(x[k]) > m) {
						m = std::abs(x[k]);
						at = k;
					}
				pk.push_back({at / rate, m});
				from = i;
			}
		size_t top = 0;
		for (size_t k = 0; k < pk.size(); ++k)
			if (pk[k].second > pk[top].second)
				top = k;
		for (size_t k = top; k < pk.size(); ++k)
			if (pk[k].second < 0.1 * pk[top].second)
				return pk[k].first - pk[top].first;
		return 0.0;
	};
	const double tp = tenth(kicks(0, 1, 120)), tf = tenth(kicks(1, 1, 120));
	std::snprintf(what, sizeof what, "bd decay max: full DECAY falls to a tenth in %.3f s by default (the notes' 0.80), %.3f s at the top (the measured unit's 1.19)", tp, tf);
	check(std::abs(tp - 0.80) < 0.03 && std::abs(tf - 1.19) < 0.03, what);
	// each kick's peak, quarter notes at 120 BPM: the spread of the 2nd to the 8th
	auto spread = [rate](const juce::AudioBuffer<float> &b, double bpm) {
		double lo = 1e9, hi = -1e9;
		for (int k = 1; k < 8; ++k) {
			const int a = int((0.1 + k * 60 / bpm) * rate), n = int(0.1 * rate);
			float m = 0;
			for (int i = a; i < a + n; ++i)
				m = std::max(m, std::abs(b.getSample(0, i)));
			const double db = 20 * std::log10(m + 1e-12);
			lo = std::min(lo, db);
			hi = std::max(hi, db);
		}
		return hi - lo;
	};
	const double sp = spread(kicks(0, 8, 120), 120), sf = spread(kicks(1, 8, 120), 120);
	std::snprintf(what, sizeof what, "bd decay max: quarter-note kicks at 120 BPM, full DECAY: within %.1f dB of each other by default (%.1f dB at the top)", sp, sf);
	check(sp < 1.0, what);
	{
		const auto moved = kicks(0, 1, 120, 1), fresh = kicks(1, 1, 120);
		double d = 0, e = 0;
		for (int i = 0; i < fresh.getNumSamples() && i < moved.getNumSamples(); ++i) {
			const double a = fresh.getSample(0, i), b = moved.getSample(0, i);
			d += (a - b) * (a - b);
			e += a * a;
		}
		const double db = 10 * std::log10(d / (e + 1e-30) + 1e-24);
		std::snprintf(what, sizeof what, "bd decay max: moved on a running unit, the next kick is a fresh unit's at that setting (%.1f dB apart)", db);
		check(db < -60, what);
	}
	{
		TR808Processor a(&rom);
		set(a, "bddecaymax", 0.4f);
		juce::MemoryBlock st;
		a.getStateInformation(st);
		TR808Processor b(&rom);
		b.setStateInformation(st.getData(), int(st.getSize()));
		auto xml = juce::AudioProcessor::getXmlFromBinary(st.getData(), int(st.getSize()));
		for (auto *c = xml->getFirstChildElement(); c != nullptr; c = c->getNextElement())
			if (c->getStringAttribute("id") == "bddecaymax") {
				xml->removeChildElement(c, true);
				break;
			}
		juce::MemoryBlock old;
		juce::AudioProcessor::copyXmlToBinary(*xml, old);
		TR808Processor o(&rom);
		o.setStateInformation(old.getData(), int(old.getSize()));
		auto *pb = b.params().getParameter("bddecaymax"), *po = o.params().getParameter("bddecaymax");
		std::snprintf(what, sizeof what, "bd decay max: round-trips with the session (%s); a session saved before it loads at %s, as it sounded",
		              pb->getCurrentValueAsText().toRawUTF8(), po->getCurrentValueAsText().toRawUTF8());
		check(std::abs(pb->getValue() - 0.4f) < 1e-6 && po->getValue() == 1.0f, what);
	}
	{ // the view: SERVICE, PARTS' row by the mouse
		TR808Processor u(nullptr);
		tr808::HardwareView view(u);
		view.setBounds(0, 0, tr808::HardwareView::kWidth, tr808::HardwareView::kHeight);
		view.showService(true);
		auto at = [&](juce::Point<float> pos, juce::Point<float> down, int clicks) {
			const auto now = juce::Time::getCurrentTime();
			return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), pos, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &view, &view, now, down, now,
			                        clicks, pos != down);
		};
		const auto c = tr808::HardwareView::servicePartRow().getCentre();
		auto *p = u.params().getParameter("bddecaymax");
		const float before = p->getValue();
		view.mouseDown(at(c, c, 1));
		view.mouseDrag(at(c + juce::Point<float>(40, 0), c, 1));
		view.mouseUp(at(c + juce::Point<float>(40, 0), c, 1));
		const float dragged = p->getValue();
		view.mouseDoubleClick(at(c, c, 2));
		const float back = p->getValue();
		std::snprintf(what, sizeof what, "bd decay max: in SERVICE, PARTS' row drags across (%.2f -> %.2f -> %s) and a double-click puts back the printed pot",
		              before, dragged, p->getCurrentValueAsText().toRawUTF8());
		check(before == p->getDefaultValue() && dragged > 0.2f && dragged < 0.3f && back == p->getDefaultValue(), what);
	}
}

// SYNC: PATTERN (host/PatternNotes.h, core/patternplayer.h): an 808 for the shared checks (tests/patterns.h). A step plays
// one of its voices, read off the scope's record of their gates.
using lemus::test::PatternLab;
using lemus::test::PatternStep;
lemus::test::PatternUnit patternUnit(const juce::MemoryBlock &rom)
{
	auto owned = std::make_unique<TR808Processor>(&rom);
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	set(*p, "patterns", 1.0f);
	juce::Random rnd(808);
	tr808::Machine m;
	unit.tunes.resize(24);
	for (int k = 0; k < 12; ++k) {
		const int length = 8 + rnd.nextInt(9); // (A's and B's)
		for (int variation = 0; variation < 2; ++variation) {
			std::vector<uint16_t> steps;
			for (int s = 0; s < length; ++s) {
				const int voice = rnd.nextInt(tr808::kVoices);
				steps.push_back(uint16_t(1 << voice));
				unit.tunes[size_t(12 * variation + k)].push_back(voice);
			}
			m.writePattern(k, variation, steps);
		}
	}
	p->setRam({m.ram().begin(), m.ram().end()});
	p->prepareToPlay(PatternLab::kRate, 512);
	p->setProbe(0, "mtrig.ntrig");
	unit.p = std::move(owned);
	unit.group = 24;
	unit.late = (tr808::PatternPlayer::late(PatternLab::kRate) - 0.002 * PatternLab::kRate) / PatternLab::kRate; // (more than HOST's own)
	unit.early = 0.002, unit.behind = 0.005;
	unit.runs = [p] { return p->snapshot().running; };
	unit.keys = {[p](bool down) { p->setKey(TR808Processor::StartStop, down); }};
	unit.steps = [p, last = 0, seen = p->probeWritten()](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		const uint32_t end = p->probeWritten();
		std::vector<float> gates(end - seen);
		p->readProbe(2, gates.data(), int(gates.size()), end);
		seen = end;
		for (size_t i = 0; i < gates.size(); ++i) {
			const int now = int(gates[i]), rose = now & ~last;
			last = now;
			for (int v = 0; v < tr808::kVoices; ++v)
				if (rose & 1 << v)
					tell(int(i * size_t(n) / gates.size()), v);
		}
	};
	return unit;
}
void patternChecks(const juce::MemoryBlock &rom)
{
	std::printf("\nSYNC: PATTERN\n");
	const auto make = [&] { return patternUnit(rom); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), make, check);
	lemus::test::patternChecks(make, check);
	constexpr double step = PatternLab::kStep;
	const auto the808 = [](PatternLab &lab) -> TR808Processor & { return static_cast<TR808Processor &>(*lab.unit.p); };
	// a note plays its pattern, on time from the first step
	const auto plays = [&](PatternLab &lab, int pattern) {
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		return lab.same(lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0), want) && !lab.unit.runs();
	};
	const auto press = [&](PatternLab &lab, int key) {
		for (const bool down : {true, false}) {
			the808(lab).setKey(key, down);
			lab.run({}, 0.05);
		}
	};
	{
		// From every MODE, a session saved in it too, stopped or as it runs: the first note plays, and nothing stored changes.
		for (int mode = 0; mode < 6; ++mode)
			for (const bool running : {false, true}) {
				PatternLab lab(make()), opened(make());
				auto &p = the808(lab);
				choose(p, TR808Processor::kModeId, mode);
				choose(p, TR808Processor::kInstrumentId, 1); // BD: a step key would write
				lab.run({}, 0.2);
				if (running)
					press(lab, TR808Processor::StartStop), lab.run({}, 0.5);
				const bool ran = p.snapshot().running;
				const auto was = p.ram();
				juce::MemoryBlock saved;
				p.getStateInformation(saved);
				set(the808(opened), "patterns", 0);
				opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
				bool ok = ran == running && opened.unit.p->getLatencySamples() == p.getLatencySamples();
				for (auto *l : {&lab, &opened}) {
					const auto came = l->run({{0.05, 24 + 20, true}, {0.05 + 6.5 * step, 24 + 20, false}}, 1.2);
					size_t from = 0; // (one of its own, as the note comes)
					while (from < came.size() && came[from].t < 0.045)
						++from;
					ok = ok && came.size() - from == 7;
					for (size_t k = 0; ok && k < 7; ++k)
						ok = came[from + k].note == l->unit.tunes[20][k % l->unit.tunes[20].size()] && std::abs(came[from + k].t - 0.05 - double(k) * step) < 0.007;
					ok = ok && plays(*l, 5) && the808(*l).ram() == was;
				}
				check(ok, (juce::String("PATTERN from ") + p.params().getParameter(TR808Processor::kModeId)->getCurrentValueAsText() + (running ? ", running" : "") + ", and a session saved in it: notes play their patterns, and nothing stored changes").toRawUTF8());
			}
	}
	{
		// A session saved as a note plays: nothing goes on, and nothing stored changes, whichever MODE the panel is in.
		PatternLab lab(make()), opened(make());
		choose(the808(lab), TR808Processor::kModeId, 1);
		choose(the808(lab), TR808Processor::kInstrumentId, 1);
		const auto was = the808(lab).ram();
		lab.run({{0.1, 24 + 13, true}}, 0.6);
		juce::MemoryBlock saved;
		lab.unit.p->getStateInformation(saved);
		opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
		check(opened.run({}, 1.0).empty() && !opened.unit.runs() && plays(opened, 3) && the808(opened).ram() == was, "a session saved as a note plays opens silent, and nothing stored changes");
	}
	{
		// The same, opened as a DAW does: the session first, the rate and the first block after. Saved at any moment of its steps,
		// with SYNC on PATTERN, just picked OFF (a DAW that isn't running the plugin), and 20 ms after that.
		for (const double off : {-1.0, 0.0, 0.02}) {
			PatternLab lab(make());
			choose(the808(lab), TR808Processor::kModeId, 1);
			choose(the808(lab), TR808Processor::kInstrumentId, 1);
			const auto was = the808(lab).ram();
			int bad = 0;
			for (int k = 0; k < 24; ++k) {
				lab.run({{0.0, 24 + 13, true}}, 0.4 + k * 0.0217);
				if (off >= 0)
					set(the808(lab), "patterns", 0);
				if (off > 0)
					lab.run({}, off);
				juce::MemoryBlock saved;
				lab.unit.p->getStateInformation(saved);
				set(the808(lab), "patterns", 1);
				lab.run({{0.0, 24 + 13, false}}, 0.3);
				TR808Processor p(&rom);
				p.setStateInformation(saved.getData(), int(saved.getSize()));
				p.prepareToPlay(PatternLab::kRate, 512);
				juce::AudioBuffer<float> buf(std::max(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 512);
				juce::MidiBuffer none;
				for (int b = 0; b < 100; ++b)
					p.processBlock(buf, none);
				bad += p.ram() == was && !p.snapshot().running ? 0 : 1;
			}
			std::printf("      %d of 24 changed or running\n", bad);
			check(bad == 0, off < 0 ? "and opened before the DAW tells its rate, too" : off > 0 ? "saved 20 ms after SYNC went OFF: the same" : "saved as SYNC goes OFF: the same");
		}
	}
	{
		// Loaded into an 808 that runs in 1ST PART, a note on the first sample after it (Bitwig gives them so): nothing stored
		// changes. (The session has the CPU on MANUAL PLAY, the switch is still on 1ST PART.)
		PatternLab lab(make());
		choose(the808(lab), TR808Processor::kModeId, int(tr808::Machine::Mode::FirstPart));
		choose(the808(lab), TR808Processor::kInstrumentId, 1);
		const auto was = the808(lab).ram();
		int bad = 0;
		for (int k = 0; k < 12; ++k) {
			lab.run({{0.0, 24 + 13, true}}, 0.4 + k * 0.0217);
			juce::MemoryBlock saved;
			lab.unit.p->getStateInformation(saved);
			lab.run({{0.0, 24 + 13, false}}, 0.3);
			PatternLab opened(make());
			choose(the808(opened), TR808Processor::kModeId, int(tr808::Machine::Mode::FirstPart));
			press(opened, TR808Processor::StartStop);
			const bool ran = opened.unit.runs();
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			opened.run({{0.0, 24 + 13, true}, {0.45, 24 + 13, false}}, 0.7);
			bad += ran && the808(opened).ram() == was ? 0 : 1;
		}
		std::printf("      %d of 12 changed\n", bad);
		check(bad == 0, "loaded into one running in 1ST PART, a note at once: nothing stored changes");
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing: PATTERN stops, and what it is set to goes on from there.
		PatternLab lab(make());
		auto &p = the808(lab);
		choose(p, TR808Processor::kModeId, 3);
		for (const char *to : {"HOST", "OFF"}) {
			lab.run({{0.0, 24 + 11, true}}, 0.45);
			set(p, "sync", to[0] == 'H' ? 1.0f : 0.0f);
			set(p, "patterns", 0);
			lab.run({}, 1.0);
			check(p.snapshot().running == (to[0] == 'H') && p.snapshot().pattern < 0, (juce::String("SYNC from PATTERN to ") + to + " under a held key, the DAW playing").toRawUTF8());
			set(p, "patterns", 1);
			lab.run({}, 0.3);
			check(!p.snapshot().running && plays(lab, 17), "and back on PATTERN it is silent until the next note plays");
		}
		// START/STOP between notes, which a note takes over.
		press(lab, TR808Processor::StartStop);
		const bool ran = lab.run({}, 0.5).size() > 1 && p.snapshot().running;
		lab.run({{0.0, 24 + 6, true}, {0.3, 24 + 6, false}}, 1.0);
		check(ran && !p.snapshot().running && plays(lab, 18), "START/STOP runs the 808 between notes, and a note takes over");
	}
	{
		// Notes don't play the voices, and POWER off and on under held keys leaves it silent until the next note.
		PatternLab lab(make());
		auto &p = the808(lab);
		check(lab.run({{0.1, 50, true}, {0.2, 50, false}, {0.3, 56, true}, {0.4, 56, false}}, 0.6).empty(), "notes past the patterns' don't play the voices");
		lab.run({{0.0, 24 + 9, true}}, 0.45);
		p.setPower(false);
		lab.run({{0.1, 24 + 10, true}, {0.2, 24 + 9, false}}, 0.3);
		p.setPower(true);
		set(p, "sync", 1); // (the DAW plays: HOST would start it)
		check(lab.run({}, 1.5).empty() && !lab.unit.runs() && plays(lab, 12), "POWER off and on under held keys: silent until the next note plays");
	}
	{
		// Without the ROM notes play the voices, PATTERN or not.
		TR808Processor bare(nullptr);
		FakePlayHead ph;
		bare.setPlayHead(&ph);
		set(bare, "patterns", 1.0f);
		bare.prepareToPlay(48000, 512);
		run(bare, ph, 2.0, 48000);
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::noteOn(10, 36, juce::uint8(100)), 0);
		const auto out = run(bare, ph, 0.3, 48000, &midi);
		check(rms(out, 0, out.getNumSamples()) > 1e-3 && !bare.patterns() && bare.getLatencySamples() == juce::roundToInt(TR808Processor::kLatencySeconds * 48000), "without the ROM PATTERN does nothing: notes play the voices");
	}
	{
		// The knobs' control changes, held back with the steps.
		PatternLab lab(make());
		auto &p = the808(lab);
		juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), 512);
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::controllerEvent(1, 23, 127), 0);
		p.processBlock(buf, midi);
		const bool early = p.params().getRawParameterValue("bd_decay")->load() > 0.99f;
		lab.run({}, 0.1);
		check(!early && p.params().getRawParameterValue("bd_decay")->load() > 0.99f, "control changes set the knobs as the steps come");
	}
	{
		// AUTO FILL IN every other measure, under held keys.
		PatternLab lab(make());
		auto &p = the808(lab);
		std::vector<uint16_t> fill(16, tr808::kBitRS);
		tr808::Machine m;
		auto ram = p.ram();
		std::copy(ram.begin(), ram.end(), const_cast<uint8_t *>(m.ram().data()));
		m.writePattern(12, 0, fill);
		p.setRam({m.ram().begin(), m.ram().end()});
		choose(p, "autofill", 5);
		lab.run({}, 0.5);
		std::vector<PatternStep> want;
		const auto more = [&](int pattern) { // once through (24: the fill)
			for (const int v : pattern < 24 ? lab.unit.tunes[size_t(pattern)] : std::vector<int>(16, int(tr808::Voice::RS)))
				want.push_back({0.1 + double(want.size()) * step, v});
		};
		for (const int pattern : {2, 24, 5, 24, 5, 24})
			more(pattern);
		const double end = 0.1 + (double(want.size()) - 0.5) * step;
		check(lab.same(lab.run({{0.1, 26, true}, {0.1 + 20 * step, 29, true}, {end, 26, false}, {end, 29, false}}, end + 0.5), want), "AUTO FILL IN plays its fills under a held key, and another key takes over at a fill's end");
	}
	{
		// Anything at all: notes, the panel, POWER, SYNC, the DAW and its tempo. Afterwards it stops, and a note plays.
		TR808Processor p(&rom);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(48000, 1024);
		juce::Random rng(45);
		bool ok = true;
		const auto play = [&](int n, juce::MidiBuffer &midi) {
			juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), n);
			buf.clear();
			p.processBlock(buf, midi);
			for (int i = 0; i < n; ++i)
				ok = ok && std::isfinite(buf.getSample(0, i));
			ph.ppq += ph.playing ? n / 48000.0 * ph.bpm / 60 : 0;
		};
		for (int k = 0; k < 6000; ++k) {
			const auto one = [&](int in) { return rng.nextInt(in) == 0; };
			if (one(6))
				p.setKey(rng.nextInt(19), rng.nextBool());
			if (one(20))
				choose(p, one(2) ? TR808Processor::kModeId : one(2) ? "autofill" : "variation", rng.nextInt(3));
			if (one(60))
				choose(p, TR808Processor::kModeId, rng.nextInt(6));
			if (one(200))
				set(p, one(2) ? "patterns" : "sync", rng.nextInt(4) > 0 ? 1.0f : 0.0f);
			if (one(300))
				p.setPower(!p.powered());
			if (one(50))
				ph.playing = !ph.playing;
			if (one(50))
				ph.bpm = 30 + 270 * rng.nextDouble();
			if (one(100))
				ph.ppq = 64 * rng.nextDouble();
			const int n = 1 + rng.nextInt(one(3) ? 16 : 1024);
			juce::MidiBuffer midi;
			for (int m = rng.nextInt(4); m > 0; --m) {
				const int note = 22 + rng.nextInt(28);
				midi.addEvent(one(2) ? juce::MidiMessage::noteOn(1, note, juce::uint8(100)) : juce::MidiMessage::noteOff(1, note), rng.nextInt(n));
			}
			play(n, midi);
		}
		p.setPower(true);
		for (int key = 0; key < 19; ++key)
			p.setKey(key, false);
		set(p, "patterns", 1.0f);
		set(p, "sync", 0.0f);
		ph.playing = false;
		ph.bpm = 120;
		const auto quiet = [&](double seconds, std::initializer_list<juce::MidiMessage> first) {
			juce::MidiBuffer midi;
			for (const auto &m : first)
				midi.addEvent(m, 0);
			for (int s = 0; s < int(seconds * 48000); s += 512, midi.clear())
				play(512, midi);
			return p.snapshot();
		};
		if (quiet(2.0, {juce::MidiMessage::allNotesOff(1)}).running) { // (by START/STOP)
			p.setKey(TR808Processor::StartStop, true);
			quiet(0.1, {});
			p.setKey(TR808Processor::StartStop, false);
		}
		const bool stopped = !quiet(0.5, {}).running;
		const auto on = quiet(0.5, {juce::MidiMessage::noteOn(1, 24 + 17, juce::uint8(100))});
		const auto off = quiet(0.5, {juce::MidiMessage::noteOff(1, 24 + 17)});
		check(ok && stopped && on.running && on.pattern == 17 && !off.running && off.pattern < 0, "6000 blocks of anything at all: afterwards it stops, and a note plays its pattern");
	}
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI init;
	if (argc > 4 && std::string(argv[1]) == "--state") { // --state OUT SERIAL drawn|changed: ro-drums-808's state for that unit,
		// its board by serial and the snare's and clap's portion, trimmed as SERVICE trims it (for A/B scenes)
		juce::MemoryBlock rom;
		juce::File(TR808_ROM_PATH).loadFileAsData(rom);
		TR808Processor p(&rom);
		p.prepareToPlay(48000, 512);
		p.setSerial(std::atoi(argv[3]), true);
		p.setPortionChanged(std::string(argv[4]) != "drawn", true);
		juce::MemoryBlock machineState, state;
		p.getStateInformation(machineState);
		// as ro-drums-808 saves it: the host's LEMUS tree (host/LemusProcessor.cpp) around the 808's own
		juce::ValueTree lemus("LEMUS");
		lemus.setProperty("version", 1, nullptr);
		lemus.setProperty("machine", "tr808", nullptr);
		lemus.setProperty("state", machineState, nullptr);
		{
			juce::MemoryOutputStream out(state, false);
			lemus.writeToStream(out);
		}
		return juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]).replaceWithData(state.getData(), state.getSize()) ? 0 : 1;
	}
	if (argc > 2 && std::string(argv[1]) == "--factory")
		return factoryClips(argv[2]);
	if (argc > 2 && std::string(argv[1]) == "--panel") {
		const char *art = nullptr;
		bool running = false, off = false, svc = false, rear = false, part = false, standalone = false, patterns = false, keys = false;
		float decayMax = -1;
		float scale = 1, zoom = 1;
		juce::Point<float> at;
		int setup = -1;
		for (int a = 3; a < argc; ++a) {
			const juce::String s(argv[a]);
			if (s == "--artwork" && a + 1 < argc)
				art = argv[++a];
			else if (s == "running")
				running = true;
			else if (s == "rear")
				rear = true;
			else if (s == "standalone")
				standalone = true;
			else if (s == "patterns")
				patterns = true;
			else if (s == "keys")
				keys = true;
			else if (s == "off")
				off = true;
			else if (s == "service")
				svc = true;
			else if (s == "part")
				svc = part = true;
			else if (s.startsWith("bddecaymax="))
				decayMax = s.fromFirstOccurrenceOf("=", false, false).getFloatValue();
			else if (s.startsWith("zoom=")) { // zoom=Z@X,Y
				svc = true;
				zoom = s.fromFirstOccurrenceOf("=", false, false).upToFirstOccurrenceOf("@", false, false).getFloatValue();
				const auto xy = s.fromFirstOccurrenceOf("@", false, false);
				at = {xy.upToFirstOccurrenceOf(",", false, false).getFloatValue(), xy.fromFirstOccurrenceOf(",", false, false).getFloatValue()};
			} else if (s.startsWith("setup=")) {
				svc = true;
				setup = s.fromFirstOccurrenceOf("=", false, false).getIntValue();
			} else if (s.containsOnly("0123456789."))
				scale = s.getFloatValue();
		}
		return panelShot(argv[2], scale > 0 ? scale : 1.0f, running, off, art, svc, zoom, at, setup, rear, part, decayMax, standalone, patterns, keys);
	}
	if (argc > 1 && std::string(argv[1]) == "--patterns") { // the SYNC: PATTERN checks alone
		juce::MemoryBlock rom;
		juce::File(TR808_ROM_PATH).loadFileAsData(rom);
		patternChecks(rom);
		std::printf("%s\n", failures ? "FAILED" : "all passed");
		return failures ? 1 : 0;
	}
	if (argc > 1 && std::string(argv[1]) == "--bddecaymax") { // the BD DECAY MAX checks alone
		juce::MemoryBlock rom;
		juce::File(TR808_ROM_PATH).loadFileAsData(rom);
		bdDecayMax(rom, 48000);
		std::printf("%s\n", failures ? "FAILED" : "all passed");
		return failures ? 1 : 0;
	}
	if (argc > 1 && std::string(argv[1]) == "--service") { // the SERVICE checks alone, and the view's shots
		const juce::File shots = argc > 2 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]) : juce::File();
		if (shots != juce::File())
			shots.createDirectory();
		service(shots);
		std::printf("%s\n", failures ? "FAILED" : "all passed");
		return failures ? 1 : 0;
	}
	if (argc > 1 && argv[1][0] == '-') { // not a folder's name
		std::fprintf(stderr, "unknown option %s\n", argv[1]);
		return 2;
	}
	const juce::File dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]) : juce::File();
	if (dir != juce::File())
		dir.createDirectory();
	const double rate = 48000;

	juce::MemoryBlock rom;
	juce::File(TR808_ROM_PATH).loadFileAsData(rom);
	TR808Processor p(&rom);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	check(p.romLoaded(), "ROM loaded");

	// 1. Stopped: silence, and the idle board asleep (exact zeros).
	auto quiet = run(p, ph, 1.0, rate);
	check(quiet.getMagnitude(0, 0, quiet.getNumSamples()) < 1e-4, "silent while stopped");
	check(p.voiceAsleep(), "the idle board sleeps");

	// 2. A new instance holds the factory rhythms. BASIC RHYTHM 1 (selected at power on) is a
	// practice program, empty: the sequencer runs with the host and plays nothing.
	{
		tr808::Machine m;
		m.writeFactoryRhythms();
		check(std::equal(m.ram().begin(), m.ram().end(), p.ram().begin()), "a new instance has the factory rhythms");
	}
	set(p, "sync", 1.0f);
	ph.playing = true;
	ph.ppq = 0;
	auto blank = run(p, ph, 1.0, rate);
	check(blank.getMagnitude(0, 0, blank.getNumSamples()) < 1e-3, "BASIC RHYTHM 1 (empty) plays nothing");
	ph.playing = false;
	run(p, ph, 0.5, rate);

	// BASIC RHYTHM 3, ROCK A, plays: 16ths at 120 BPM, BD, SD and CH on 14 of them. (Onsets are
	// counted by level steps, which miss the quieter hats under the BD; tr808seq's "factory"
	// shows each step's voices.)
	{
		choose(p, TR808Processor::kModeId, 3);
		p.setKey(TR808Processor::Step1 + 2, true);
		run(p, ph, 0.15, rate);
		p.setKey(TR808Processor::Step1 + 2, false);
		run(p, ph, 0.15, rate);
		ph.playing = true;
		ph.ppq = 0;
		auto rock = run(p, ph, 2.0, rate);
		save(dir, "rock.wav", rock, rate);
		ph.playing = false;
		run(p, ph, 1.0, rate);
		const auto ron = onsets(rock, rate);
		std::printf("      rock: %zu onsets in the first bar, the first %.1f ms after the host's start\n", ron.size(),
		            ron.empty() ? -1.0 : ron.front() * 1000);
		check(ron.size() >= 6 && ron.size() <= 14 && ron.front() < 0.012, "factory ROCK plays");
		p.setKey(TR808Processor::Step1, true); // back to BASIC RHYTHM 1
		run(p, ph, 0.15, rate);
		p.setKey(TR808Processor::Step1, false);
		run(p, ph, 0.15, rate);
	}

	// 3. BASIC RHYTHM 1 = the rim shot (short and sharp) on the 8ths: with SYNC on, the host's
	// clock runs it, in time with the host's grid.
	{
		tr808::Machine m;
		std::vector<uint16_t> steps(16, 0);
		for (int s = 0; s < 16; s += 2)
			steps[size_t(s)] = tr808::kBitRS;
		m.writePattern(0, 0, steps, 2);
		p.setRam(std::vector<uint8_t>(m.ram().begin(), m.ram().end()));
	}
	choose(p, TR808Processor::kModeId, 3); // MANUAL PLAY, BASIC RHYTHM 1 (selected at power on)
	run(p, ph, 0.5, rate);                 // (the CPU restarted with the new RAM)
	ph.playing = true;
	ph.ppq = 0;
	auto sync = run(p, ph, 4.0, rate);
	save(dir, "sync.wav", sync, rate);
	const auto on = onsets(sync, rate);
	int nearBeat = 0;
	for (double t : on) {
		const double eighths = t / (60.0 / ph.bpm / 2);
		nearBeat += std::abs(eighths - std::round(eighths)) * (60.0 / ph.bpm / 2) < 0.012 ? 1 : 0;
	}
	std::printf("      sync: %zu onsets, %d within 12 ms of an 8th of the host's grid\n", on.size(), nearBeat);
	if (!on.empty())
		std::printf("      first onset %.1f ms after the host's start\n", on.front() * 1000);
	check(on.size() >= 15 && nearBeat >= int(on.size()) - 1, "the sequencer plays in time with the host's transport");
	ph.playing = false;
	run(p, ph, 1.0, rate);
	{
		// A host that compensates latency runs the track ahead of its timeline: a start from a bar
		// comes a few ms past it, with the 16th's clock already up. The firmware then mostly waited for
		// the next clock, every step a clock (21 ms) late, about three starts in four. Now the rim shot
		// on the bar plays at once and the next one on its own 8th (250 ms after the bar), each time.
		bool ok = true;
		for (const double aheadMs : {4.0, 30.0}) {
			double firstHi = -1e9, nextLo = 1e9, nextHi = -1e9;
			for (int k = 0; k < 8; ++k) {
				run(p, ph, 0.6 + k * 0.00037, rate);
				ph.ppq = 8 + aheadMs / 1000 * ph.bpm / 60;
				ph.playing = true;
				const auto t = onsets(run(p, ph, 0.5, rate), rate);
				ph.playing = false;
				const double first = t.empty() ? 1e3 : t[0] * 1000, next = t.size() < 2 ? 1e3 : t[1] * 1000 + aheadMs - 250;
				firstHi = std::max(firstHi, first);
				nextLo = std::min(nextLo, next);
				nextHi = std::max(nextHi, next);
			}
			std::printf("      8 starts %.0f ms past a bar: the first rim shot up to %.0f ms after the start, the next %.0f to %.0f ms after its 8th\n", aheadMs,
			            firstHi, nextLo, nextHi);
			ok = ok && firstHi < 8.0 && nextLo > 1.0 && nextHi < 8.0;
		}
		check(ok, "a start past a bar (a host running the track ahead) plays the bar's step at once and the next steps on the grid");
		run(p, ph, 1.0, rate);
		// Jumps in steady play: the clocks that bring the unit to the new place in the 16th go out in a burst, and one no
		// longer than the firmware's polling was missed now and then, every step a clock (21 ms) late from there.
		std::mt19937 rng(5);
		int off = 0;
		constexpr int kJumps = 130;
		ph.playing = true;
		for (int k = 0; k < kJumps; ++k) {
			const double from = ph.ppq = 8 + 8 * (rng() / 4294967296.0);
			const auto t = onsets(run(p, ph, 0.41 + 0.0001 * (k % 17), rate), rate); // (the firmware's polling at another place each time)
			int steps = 0, late = 0;
			for (const double s : t)
				if (s > 0.15) { // (past the burst)
					const double beats = from + s * ph.bpm / 60, ms = (beats - std::round(beats * 4) / 4) * 60000 / ph.bpm; // (whichever 16th of the pattern it is)
					++steps, late += ms < 1 || ms > 12 ? 1 : 0;
				}
			off += steps == 0 || late > 0 ? 1 : 0;
		}
		ph.playing = false;
		char what[100];
		std::snprintf(what, sizeof what, "%d jumps while it plays: %d left it off the host's 16ths", kJumps, off);
		check(off == 0, what);
		run(p, ph, 1.0, rate);
	}
	{
		// The reported latency (the firmware's lag behind the grid in SYNC) puts the steps on the
		// grid once the host takes it off, and the MIDI notes, held back by as much, with them: the
		// same rim shot played by MIDI on the same 8ths starts as the sequencer's do on average,
		// each step within the firmware's polling (1.9 ms) of that.
		const double eighth = 60.0 / ph.bpm / 2;
		const int latency = p.getLatencySamples();
		const auto steps = hitLags(sync, rate, eighth, 1, latency);
		juce::MidiBuffer notes;
		for (int k = 0; k < 16; ++k)
			notes.addEvent(juce::MidiMessage::noteOn(10, 37, juce::uint8(80)), int(std::lround(k * eighth * rate)));
		const auto played = run(p, ph, 4.0 + 0.1, rate, &notes);
		save(dir, "midi-rs.wav", played, rate);
		const auto midiLags = hitLags(played, rate, eighth, 0, latency);
		double lo = 1, hi = -1;
		for (double l : steps) {
			lo = std::min(lo, l);
			hi = std::max(hi, l);
		}
		std::printf("      latency %d samples (%.2f ms): steps %.2f ms after the grid on average (%.2f to %.2f), MIDI notes %.2f\n",
		            latency, latency * 1000 / rate, mean(steps) * 1000, lo * 1000, hi * 1000, mean(midiLags) * 1000);
		check(steps.size() >= 14 && midiLags.size() == 16 && std::abs(mean(steps) - mean(midiLags)) < 0.0005,
		      "with the latency taken off, the steps start where MIDI's notes do, on average");
		check(lo - mean(midiLags) > -0.0015 && hi - mean(midiLags) < 0.0015, "each step within 1.5 ms of that");
		run(p, ph, 1.0, rate);
	}

	// 4. Internal clock: START/STOP with SYNC off, at the TEMPO knob's 120 BPM.
	set(p, "sync", 0.0f);
	p.setKey(TR808Processor::StartStop, true);
	p.setKey(TR808Processor::StartStop, false);
	auto internal = run(p, ph, 3.0, rate);
	save(dir, "internal.wav", internal, rate);
	const auto ion = onsets(internal, rate);
	double period = ion.size() > 4 ? (ion.back() - ion.front()) / double(ion.size() - 1) : 0;
	std::printf("      internal: %zu onsets, %.1f ms apart on average (%.1f BPM on the knob)\n", ion.size(), period * 1000,
	            p.snapshot().bpm);
	check(ion.size() >= 11 && std::abs(period - 0.25) < 0.002, "START/STOP runs the internal clock (8ths at 120 BPM)");
	p.setKey(TR808Processor::StartStop, true);
	p.setKey(TR808Processor::StartStop, false);
	run(p, ph, 3.0, rate);

	// 5. MIDI: a note plays its voice with the sequencer stopped; velocity 127 accents.
	set(p, "ac_level", 1.0f);
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 38, uint8_t(64)), int(0.1 * rate));
	midi.addEvent(juce::MidiMessage::noteOn(1, 38, uint8_t(127)), int(0.6 * rate));
	auto m = run(p, ph, 1.2, rate, &midi);
	save(dir, "midi.wav", m, rate);
	const double plain = m.getMagnitude(0, int(0.1 * rate), int(0.1 * rate)), acc = m.getMagnitude(0, int(0.6 * rate), int(0.1 * rate));
	std::printf("      midi: SD plain peak %.4f, accented %.4f (%+.1f dB)\n", plain, acc, 20 * std::log10(acc / std::max(plain, 1e-9)));
	check(plain > 1e-2, "a MIDI note plays its voice");
	check(acc > plain * 1.5, "velocity 127 accents (louder with ACCENT at max)");

	// 6. Idle again: asleep, exact zeros; a note wakes it and sounds as before.
	{
		run(p, ph, 4.0, rate);
		auto idle = run(p, ph, 1.0, rate);
		check(p.voiceAsleep() && idle.getMagnitude(0, 0, idle.getNumSamples()) == 0.0f, "idle: the board sleeps, exact zeros");
		const auto t0 = juce::Time::getMillisecondCounterHiRes();
		run(p, ph, 5.0, rate);
		const double asleepMs = juce::Time::getMillisecondCounterHiRes() - t0;
		// the bass drum (no noise in it): a note after the sleep peaks as one before it
		juce::MidiBuffer before;
		before.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(127)), int(0.1 * rate));
		auto b = run(p, ph, 2.5, rate, &before);
		const double bdBefore = b.getMagnitude(0, int(0.1 * rate), int(0.1 * rate));
		run(p, ph, 3.0, rate);
		juce::MidiBuffer again;
		again.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(127)), int(0.1 * rate));
		auto w = run(p, ph, 0.5, rate, &again);
		const double woken = w.getMagnitude(0, int(0.1 * rate), int(0.1 * rate));
		std::printf("      idle: 5 s asleep took %.0f ms; a BD after it peaks %.4f (before %.4f)\n", asleepMs, woken, bdBefore);
		const double acc = bdBefore;
		check(asleepMs < 100, "asleep costs next to nothing");
		check(std::abs(woken / acc - 1) < 0.05, "a note wakes it and sounds as before (peak within 5 %)");
	}

	// 7. State round trip: parameters, RAM and the model version.
	set(p, "bd_decay", 0.123f);
	juce::MemoryBlock state;
	p.getStateInformation(state);
	TR808Processor q(&rom);
	q.setStateInformation(state.getData(), int(state.getSize()));
	check(std::abs(q.params().getParameter("bd_decay")->getValue() - 0.123f) < 1e-3, "parameters restore");
	check(q.ram() == p.ram(), "the RAM restores");
	const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	check(xml != nullptr && xml->getIntAttribute("model") == TR808Processor::kModelVersion, "the session records the model version");

	// The knobs read their printed 0-10 to two decimals, and typed text sets the rotation it reads
	// as (the parameters are 0..1: typed "5" must not be taken as the top). TEMPO and FINE had no
	// inverse.
	{
		auto roundTrip = [&](const char *id, const char *text, float rotation) {
			auto *param = q.params().getParameter(id);
			const float v = param->getValueForText(text);
			return std::abs(v - rotation) < 1e-4f && param->getText(v, 32) == text;
		};
		check(q.params().getParameter("bd_decay")->getText(0.625f, 32) == "6.25" && roundTrip("bd_decay", "5.00", 0.5f) &&
		          roundTrip("tempo", "5.00", 0.5f) && roundTrip("fine", "2.50", 0.25f),
		      "knobs read and type 0-10 to 0.01, TEMPO and FINE too");
	}

	// 9. POWER: off is silent and dark (a MIDI note does nothing, the LEDs are out); on again, the
	// note plays and the patterns are still there.
	{
		const auto ramBefore = p.ram();
		p.setPower(false);
		juce::MidiBuffer note;
		note.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(127)), int(0.1 * rate));
		auto off = run(p, ph, 0.5, rate, &note);
		const auto snap = p.snapshot();
		const bool dark = !snap.power && std::all_of(snap.leds.begin(), snap.leds.end(), [](float l) { return l == 0.0f; });
		p.setPower(true);
		auto muted = run(p, ph, 0.5, rate, &note); // within the power-on detector's 1.5 s
		juce::MidiBuffer later;
		later.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(127)), int(1.3 * rate));
		auto on = run(p, ph, 2.0, rate, &later);
		const int fade = int(0.01 * rate); // after the switch's 5 ms fade
		const float offPeak = off.getMagnitude(0, fade, off.getNumSamples() - fade);
		const float mutedPeak = muted.getMagnitude(0, 0, muted.getNumSamples());
		const float onPeak = on.getMagnitude(0, int(1.2 * rate), int(0.5 * rate));
		std::printf("      power: off peak %.6f (after the fade); on: %.5f while Q13 mutes, a BD after it %.4f\n", offPeak, mutedPeak, onPeak);
		check(offPeak == 0.0f && dark, "POWER off: silent, LEDs dark, MIDI ignored");
		check(mutedPeak < 0.01f * onPeak, "POWER on: the master muted while the board charges (Q13, 1.5 s)");
		check(onPeak > 1e-2 && p.ram() == ramBefore, "POWER on: plays again after it, patterns kept");
	}

	// 10. Voice mode: no ROM, MIDI still plays.
	{
		TR808Processor v(nullptr);
		FakePlayHead vh;
		v.setPlayHead(&vh);
		v.prepareToPlay(rate, 512);
		juce::MidiBuffer mb;
		mb.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(100)), int(0.05 * rate));
		auto b = run(v, vh, 0.5, rate, &mb);
		check(!v.romLoaded() && b.getMagnitude(0, 0, b.getNumSamples()) > 1e-2, "voice mode: no ROM, MIDI plays the voices");
	}

	// 11. MIDI control changes move the knobs (the TR-8's numbers).
	{
		TR808Processor v(nullptr);
		FakePlayHead vh;
		v.setPlayHead(&vh);
		v.prepareToPlay(rate, 512);
		juce::MidiBuffer mb;
		mb.addEvent(juce::MidiMessage::controllerEvent(1, 26, 127), 0); // SD SNAPPY
		mb.addEvent(juce::MidiMessage::controllerEvent(1, 46, 0), 1);   // LT TUNING
		run(v, vh, 0.02, rate, &mb);
		check(v.params().getParameter("sd_snappy")->getValue() == 1.0f && v.params().getParameter("lt_tuning")->getValue() == 0.0f,
		      "MIDI CC 26 and 46 set SD SNAPPY and LT TUNING");
	}

	// 12. MULTI OUT (the rear panel): a cable in a jack takes its voice out of the mix (the jack's
	// normal contact) to that output, if the host has it on; without one the voice stays in the mix
	// and the output is silent, whatever the host turns on. Every jack, and the session.
	{
		using tr808::Voice;
		const std::pair<Voice, int> notes[tr808::kVoices] = {{Voice::BD, 36}, {Voice::SD, 38}, {Voice::LT, 43}, {Voice::MT, 47}, {Voice::HT, 50}, {Voice::RS, 37},
		                                                     {Voice::CP, 39}, {Voice::CB, 56}, {Voice::CY, 49}, {Voice::OH, 46}, {Voice::CH, 42}};
		struct Heard { double mix, other, jack, sides; };
		// `v` hit at 0.05 s and the next voice at 0.55 s; 0.3 s of each; `v`'s output on or off
		auto hits = [&](int k, bool cable, bool output, bool stereo) {
			TR808Processor p2(nullptr);
			const Voice v = notes[k].first;
			if (output) {
				auto layout = p2.getBusesLayout();
				layout.outputBuses.getReference(1 + int(v)) = stereo ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
				check(p2.setBusesLayout(layout), "MULTI OUT: the host can turn the output on");
			}
			p2.setCable(v, cable);
			FakePlayHead vh;
			p2.setPlayHead(&vh);
			p2.prepareToPlay(rate, 512);
			const int channels = p2.getTotalNumOutputChannels(), total = int(1.0 * rate) / 512 * 512;
			juce::AudioBuffer<float> out(channels, total);
			out.clear();
			for (int pos = 0; pos < total; pos += 512) {
				juce::AudioBuffer<float> buf(channels, 512);
				buf.clear();
				juce::MidiBuffer mb;
				for (const auto &[t, note] : {std::pair<double, int>{0.05, notes[k].second}, {0.55, notes[(k + 1) % tr808::kVoices].second}}) {
					const int at = int(t * rate);
					if (at >= pos && at < pos + 512)
						mb.addEvent(juce::MidiMessage::noteOn(1, note, uint8_t(100)), at - pos);
				}
				p2.processBlock(buf, mb);
				for (int ch = 0; ch < channels; ++ch)
					out.copyFrom(ch, pos, buf, ch, 0, 512);
			}
			const int a0 = int(0.05 * rate), a1 = int(0.55 * rate), len = int(0.3 * rate);
			double diff = 0;
			if (output && stereo)
				for (int i = 0; i < total; ++i)
					diff = std::max(diff, double(std::abs(out.getSample(2, i) - out.getSample(3, i))));
			return Heard{out.getRMSLevel(0, a0, len), out.getRMSLevel(0, a1, len), output ? out.getRMSLevel(2, a0, len) : 0.0, diff};
		};
		auto db = [](double a, double b) { return 20 * std::log10((a + 1e-12) / (b + 1e-12)); };
		char what[220];
		bool every = true;
		double worst = -999;
		for (int k = 0; k < tr808::kVoices; ++k) {
			const auto none = hits(k, false, true, false), in = hits(k, true, true, false);
			worst = std::max(worst, db(in.mix, none.mix));
			// the next voice stays: within 0.25 dB (the mix resistors load C17, so one taken out moves the others' low end, as on the unit), the
			// metal voices' free-running squares meet it at another phase (1.1 dB on the open hat)
			every = every && none.jack == 0 && none.mix > 1e-3 && in.jack > 1e-4 && db(in.mix, none.mix) < -30 && std::abs(db(in.other, none.other)) < 1.5;
		}
		std::snprintf(what, sizeof what, "MULTI OUT: on each of the eleven jacks, a cable moves the voice from the mix (at most %+.1f dB) to its output; without one the output is silent", worst);
		check(every, what);
		const auto none = hits(0, false, true, true), in = hits(0, true, true, true), nowhere = hits(0, true, false, false);
		check(in.sides == 0 && in.jack > 1e-3, "MULTI OUT: a jack on a stereo output is the same on both sides");
		check(db(nowhere.mix, none.mix) < -30 && std::abs(db(nowhere.other, none.other)) < 0.2, "MULTI OUT: a cable into an output the host has off goes nowhere");
		TR808Processor a2(nullptr), b2(nullptr);
		a2.setCable(Voice::SD, true);
		juce::MemoryBlock state;
		a2.getStateInformation(state);
		b2.setStateInformation(state.getData(), int(state.getSize()));
		check(b2.cable(Voice::SD) && !b2.cable(Voice::BD), "MULTI OUT: the cables are saved with the session");
		// The view, by the mouse: REAR on the bar, then a click on the BD jack plugs a cable, another pulls it out.
		TR808Processor p3(nullptr);
		tr808::HardwareView view(p3);
		view.setBounds(0, 0, tr808::HardwareView::kWidth, tr808::HardwareView::kHeight);
		auto click = [&](juce::Point<float> at) {
			const auto now = juce::Time::getCurrentTime();
			const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &view, &view, now, at, now, 1, false);
			view.mouseDown(e);
			view.mouseUp(e);
		};
		for (float x = 0; x < float(tr808::HardwareView::kWidth) && !view.rearShown(); x += 10)
			click({x, float(tr808::HardwareView::kPanelHeight) + float(tr808::HardwareView::kBarHeight) / 2});
		check(view.rearShown(), "MULTI OUT: REAR on the bar shows the rear panel");
		const juce::Point<float> bd((tr808::HardwareView::kPanelW - 222.3f) * tr808::HardwareView::kPxPerMm, (56.0f + 36.2f) * tr808::HardwareView::kPxPerMm);
		click(bd);
		const bool plugged = p3.cable(Voice::BD);
		click(bd);
		check(plugged && !p3.cable(Voice::BD), "MULTI OUT: a click on a jack plugs a cable in, another pulls it out");
	}

	// 12b. A session reopens as the unit was, not as at power-on: the rhythm picked in MANUAL PLAY
	// (step key 3, the factory's ROCK) is still picked, its step LED flashing while stopped, and
	// START plays it: which voices sound over three seconds from START.
	{
		auto lit = [&](TR808Processor &u, FakePlayHead &h) { // over a second: the picked key's LED flashes
			std::array<float, 16> top{};
			for (int b = 0; b < int(rate / 512); ++b) {
				run(u, h, 512 / rate, rate);
				const auto snap = u.snapshot();
				for (int k = 0; k < 16; ++k)
					top[size_t(k)] = std::max(top[size_t(k)], snap.steps[size_t(k)]);
			}
			juce::String s;
			for (float x : top)
				s << (x > 0.5f ? "1" : ".");
			return s;
		};
		auto voices = [&](TR808Processor &u, FakePlayHead &h) {
			std::array<float, tr808::kVoices> top{};
			u.setKey(TR808Processor::StartStop, true);
			run(u, h, 0.05, rate);
			u.setKey(TR808Processor::StartStop, false);
			for (int b = 0; b < int(3.0 * rate / 512); ++b) {
				run(u, h, 512 / rate, rate);
				const auto snap = u.snapshot();
				for (int v = 0; v < tr808::kVoices; ++v)
					top[size_t(v)] = std::max(top[size_t(v)], snap.voices[size_t(v)]);
			}
			u.setKey(TR808Processor::StartStop, true);
			run(u, h, 0.05, rate);
			u.setKey(TR808Processor::StartStop, false);
			run(u, h, 1.0, rate);
			juce::String s;
			for (float x : top)
				s << (x > 0.01f ? "1" : ".");
			return s;
		};
		FakePlayHead h;
		TR808Processor a(&rom), b(&rom);
		for (auto *u : {&a, &b}) {
			u->setPlayHead(&h);
			u->prepareToPlay(rate, 512);
			choose(*u, TR808Processor::kModeId, 3); // MANUAL PLAY
		}
		run(a, h, 0.2, rate);
		const auto first = lit(a, h);
		a.setKey(TR808Processor::Step1 + 2, true);
		run(a, h, 0.15, rate);
		a.setKey(TR808Processor::Step1 + 2, false);
		run(a, h, 0.15, rate);
		const auto picked = lit(a, h);
		const auto rock = voices(a, h);
		juce::MemoryBlock st;
		a.getStateInformation(st);
		b.setStateInformation(st.getData(), int(st.getSize()));
		run(b, h, 0.2, rate);
		const auto reopenedLit = lit(b, h);
		const auto reopened = voices(b, h);
		std::printf("      step LEDs stopped: new %s, picked %s, reopened %s; voices heard: rock %s, reopened %s\n", first.toRawUTF8(),
		            picked.toRawUTF8(), reopenedLit.toRawUTF8(), rock.toRawUTF8(), reopened.toRawUTF8());
		check(picked != first && rock.contains("1"), "step key 3 picks another rhythm, which plays");
		check(reopenedLit == picked && reopened == rock, "a reopened session still has that rhythm picked, and START plays it");

		// Saved while it played (an autosave): it reopens stopped and silent once the tails die
		// away, and START plays the rhythm picked.
		a.setKey(TR808Processor::StartStop, true);
		run(a, h, 0.05, rate);
		a.setKey(TR808Processor::StartStop, false);
		run(a, h, 1.0, rate);
		const bool playing = a.snapshot().running;
		juce::MemoryBlock mid;
		a.getStateInformation(mid);
		TR808Processor c(&rom);
		c.setPlayHead(&h);
		c.prepareToPlay(rate, 512);
		c.setStateInformation(mid.getData(), int(mid.getSize()));
		const auto opened = run(c, h, 4.0, rate);
		check(playing && !c.snapshot().running && rms(opened, int(3.0 * rate), int(1.0 * rate)) < 1e-5,
		      "saved while playing: reopens stopped and silent");
		check(voices(c, h) == rock, "and START plays the rhythm picked");
	}

	// 13. Random settings, and long runs at the extremes
	stress(rom, rate);
	longRun(rom, rate);
	bdDecayMax(rom, rate);

	// 14. SERVICE
	service(juce::File());

	// 15. The standalone app: no SYNC
	standaloneChecks(rom, rate);
	patternChecks(rom);

	std::printf("%s\n", failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
