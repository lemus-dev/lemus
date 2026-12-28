// Headless plugin test: runs TR606Processor without a host. Checks that MIDI plays every voice
// (velocity 100 and up accents), that the firmware's pattern write and play work from the panel's
// keys on the internal clock and follow a fake host transport (DIN sync), that tracks (TRACK WRITE
// and PLAY, chained patterns, D.C., D.S., bar selection, DEL and INS, a 70-bar track 8) do what the
// owner's manual says on the CPU board alone, that a new instance holds the factory rhythms and the
// firmware plays each as its chart, that the idle board
// sleeps (exact zeros) and wakes sounding as before, that POWER works, that voice mode works
// without the ROM, that state (parameters, RAM, the CPU) round-trips, and that random settings and
// notes keep the output finite and bounded.
//   tr606plugintest [OUT_DIR]     (writes the renders as WAVs when given; TR606_QUICK=1: the stress
//                                 run cut short)
//   tr606plugintest --panel OUT.png [SCALE] [running|off] [service [zoomZ,X,Y] [offdefault]] [standalone]
//                                 (draws the hardware view; standalone: as the app shows it)
//   tr606plugintest --clip OUT.wav I|II KEY[-LAST] PASSES   (a factory rhythm as a new instance plays it: the site's clips)
//   tr606plugintest --voices OUT.wav                       (each voice from MIDI, plain then accented)
#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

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

int g_failures = 0;
void check(bool ok, const juce::String &what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.toRawUTF8());
	if (!ok)
		++g_failures;
}

double rms(const juce::AudioBuffer<float> &b, int from, int n)
{
	double s = 0;
	int k = 0;
	for (int i = std::max(0, from); i < from + n && i < b.getNumSamples(); ++i, ++k)
		s += double(b.getSample(0, i)) * b.getSample(0, i);
	return std::sqrt(s / std::max(1, k));
}

float peak(const juce::AudioBuffer<float> &b, int from = 0, int n = -1)
{
	if (n < 0)
		n = b.getNumSamples() - from;
	float m = 0;
	for (int i = std::max(0, from); i < from + n && i < b.getNumSamples(); ++i)
		m = std::max(m, std::abs(b.getSample(0, i)));
	return m;
}

juce::AudioBuffer<float> run(TR606Processor &p, FakePlayHead &ph, double seconds, double rate, const juce::MidiBuffer *midiAll = nullptr)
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
	if (auto w = wav.createWriterFor(s, opts))
		w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
}

// Hit onsets: a 1 ms block whose peak jumps over 3 times the loudest of the 4-20 ms before it
// (and over -50 dBFS), at least 40 ms after the last onset.
std::vector<double> onsets(const juce::AudioBuffer<float> &b, double rate, float threshold = 0.003f)
{
	const int w = std::max(1, int(0.001 * rate));
	std::vector<float> env;
	for (int i = 0; i + w <= b.getNumSamples(); i += w) {
		float m = 0;
		for (int k = 0; k < w; ++k)
			m = std::max(m, std::abs(b.getSample(0, i + k)));
		env.push_back(m);
	}
	std::vector<double> t;
	double last = -1;
	for (size_t k = 0; k < env.size(); ++k) {
		float before = 0;
		for (size_t j = k >= 20 ? k - 20 : 0; j + 4 <= k; ++j)
			before = std::max(before, env[j]);
		const double at = double(k) * w / rate;
		if (env[k] > threshold && env[k] > 3 * before && (last < 0 || at - last > 0.04)) {
			t.push_back(at);
			last = at;
		}
	}
	return t;
}

void set(TR606Processor &p, const char *id, float v)
{
	if (auto *q = p.params().getParameter(id))
		q->setValueNotifyingHost(q->convertTo0to1(v));
}

void choose(TR606Processor &p, const char *id, int index)
{
	if (auto *q = dynamic_cast<juce::AudioParameterChoice *>(p.params().getParameter(id)))
		*q = index;
}

juce::MemoryBlock loadRom()
{
	juce::MemoryBlock rom;
	juce::File(TR606_ROM_PATH).loadFileAsData(rom);
	return rom;
}

// Presses a key for `ms` milliseconds and lets it go for as long, running the processor meanwhile.
void press(TR606Processor &p, FakePlayHead &ph, int key, double rate, double ms = 130)
{
	p.setKey(key, true);
	run(p, ph, ms / 1000, rate);
	p.setKey(key, false);
	run(p, ph, ms / 1000, rate);
}

// The owner's manual's first pattern, through the panel: PATTERN WRITE, pattern 1 cleared, RUN,
// SCALE 1 and FUNCTION, 16 steps (FUNCTION + 16), then BD on 1, 7, 11, 15, SD on 5, 13, 14, CH on
// every odd step, AC on 1; then stopped and back in PATTERN PLAY.
void programPattern(TR606Processor &p, FakePlayHead &ph, double rate)
{
	using P = TR606Processor;
	choose(p, P::kModeId, 3); // Pattern Write
	run(p, ph, 0.2, rate);
	press(p, ph, P::Step1, rate);
	p.setKey(P::Step1, true);
	run(p, ph, 0.1, rate);
	press(p, ph, P::Clear, rate);
	p.setKey(P::Step1, false);
	run(p, ph, 0.2, rate);
	press(p, ph, P::RunStop, rate);
	choose(p, P::kScaleId, 0);
	press(p, ph, P::Function, rate);
	p.setKey(P::Function, true);
	run(p, ph, 0.1, rate);
	press(p, ph, P::Step1 + 15, rate);
	p.setKey(P::Function, false);
	run(p, ph, 0.2, rate);
	auto steps = [&](int instrument, std::initializer_list<int> keys) {
		choose(p, P::kInstrumentId, instrument);
		run(p, ph, 0.1, rate);
		for (int k : keys)
			press(p, ph, P::Step1 + k - 1, rate);
	};
	steps(1, {1, 7, 11, 15});
	steps(2, {5, 13, 14});
	steps(7, {1, 3, 5, 7, 9, 11, 13, 15});
	steps(0, {1});
	press(p, ph, P::RunStop, rate);
	run(p, ph, 0.3, rate);
	choose(p, P::kModeId, 2); // Pattern Play
	run(p, ph, 0.2, rate);
	press(p, ph, P::Step1, rate);
}

// The CPU board alone (the firmware, its RAM and the switch matrix; no voice board), on its tempo
// clock at 240 BPM (24 a quarter note): each bar's pattern read from its step 1, where every test
// pattern k holds CY and the bits of k - 1 on BD, SD, LT and HT.
struct Board {
	tr606::Machine m;
	double t = 0, phase = 0;
	bool running = false;
	unsigned pulses = 0;
	std::vector<int> bars;
	struct Hit {
		double t;
		uint16_t data;
	};
	std::vector<Hit> hits; // every trigger, with the instrument data held on it
	static constexpr double kRate = 48000;

	void wait(double ms)
	{
		for (long n = long(ms * 1e-3 * kRate); n > 0; --n) {
			phase += 240.0 / 60 * 24 / kRate;
			phase -= std::floor(phase);
			m.setStatus(tr606::Machine::Status::Clock, phase < 0.5);
			m.setStatus(tr606::Machine::Status::Run, running);
			m.tick(kRate);
			t += 1 / kRate;
			if (m.stepPulses() != pulses) {
				pulses = m.stepPulses();
				const uint16_t d = m.instrumentData();
				hits.push_back({t, d});
				if (d & tr606::kBitCY)
					bars.push_back(1 + ((d & tr606::kBitBD) ? 1 : 0) + ((d & tr606::kBitSD) ? 2 : 0) + ((d & tr606::kBitLT) ? 4 : 0) +
					               ((d & tr606::kBitHT) ? 8 : 0));
			}
		}
	}
	// 1-16 the step keys; then CLEAR, FUNCTION, PATTERN GROUP, TAP
	enum { Clear = 17, Function, Group, Tap };
	void key(int k, bool down)
	{
		using K = tr606::Machine::Key;
		if (k >= 1 && k <= 16)
			m.setStepKey(k - 1, down);
		else if (k == Clear)
			m.setKey(K::Clear, down);
		else if (k == Function)
			m.setKey(K::Bar, down);
		else if (k == Group)
			m.setKey(K::Group, down);
		else if (k == Tap)
			m.setStatus(tr606::Machine::Status::Tap, down);
	}
	void press(int k)
	{
		key(k, true);
		wait(120);
		key(k, false);
		wait(120);
	}
	void runStop()
	{
		running = !running;
		wait(240);
	}
	void mode(tr606::Machine::Mode md)
	{
		m.setMode(md);
		wait(300);
	}
	// holds `a`, presses `b`: a chain of patterns, or FUNCTION with a key
	void with(int a, int b)
	{
		key(a, true);
		wait(100);
		press(b);
		key(a, false);
		wait(200);
	}
	// plays from where the track stands for `n` bars, stopped before and after
	std::vector<int> play(int n)
	{
		bars.clear();
		runStop();
		wait(n * 1000.0 - 500);
		runStop();
		return bars;
	}
};

juce::String barList(const std::vector<int> &v)
{
	juce::String s;
	for (int k : v)
		s << (s.isEmpty() ? "" : " ") << k;
	return s;
}

void tracks(const juce::MemoryBlock &rom)
{
	std::printf("\nTracks: the CPU board alone, against the owner's manual\n");
	using M = tr606::Machine::Mode;
	Board b;
	b.m.setRom(static_cast<const uint8_t *>(rom.getData()), rom.getSize());
	b.m.powerOn();
	b.mode(M::PatternWrite);
	for (int k = 1; k <= 4; ++k) {
		b.press(k);
		b.with(k, Board::Clear);
		b.runStop();
		b.m.setPrescale(0);
		b.with(Board::Function, 16); // scale 1, 16 steps
		b.m.setInstrument(5);         // CY
		b.wait(100);
		b.press(1);
		for (int bit = 0; bit < 4; ++bit)
			if ((k - 1) >> bit & 1) {
				b.m.setInstrument(1 + bit); // BD SD LT HT
				b.wait(100);
				b.press(1);
			}
		b.runStop();
	}
	// TRACK WRITE, track 1: the chain 1-2 with one TAP, 3 as the D.S. bar (PATTERN GROUP), 4 as the
	// D.C. bar (CLEAR), each chosen and heard before TAP writes it
	b.mode(M::TrackWrite);
	b.m.setInstrument(0);
	b.press(Board::Clear);
	b.runStop();
	b.with(1, 2);
	b.wait(1500);
	b.press(Board::Tap);
	for (int k : {3, 4}) {
		b.press(k);
		b.wait(1500);
		b.press(k == 3 ? Board::Group : Board::Clear);
		b.press(Board::Tap);
	}
	b.runStop();
	b.mode(M::TrackPlay);
	b.press(Board::Clear);
	auto got = b.play(6);
	check(got == std::vector<int>{1, 2, 3, 4, 1, 2}, "TRACK PLAY: the chain counts two bars and the D.C. bar goes back to bar 1 (" + barList(got) + ")");
	b.press(Board::Clear);
	b.bars.clear();
	b.runStop();
	b.wait(4100); // bar 1 the second time round (in bar 2, the one before the D.S. bar, a jump changes nothing)
	b.press(Board::Tap);
	b.wait(2200);
	b.runStop();
	check(b.bars == std::vector<int>{1, 2, 3, 4, 1, 3, 4}, "TAP jumps to the D.S. bar once the bar playing ends (" + barList(b.bars) + ")");
	b.with(Board::Function, 3);
	got = b.play(2);
	check(got == std::vector<int>{3, 4}, "stopped, FUNCTION with a key selects the bar (" + barList(got) + ")");
	// DEL and INS: the bar selected, FUNCTION released and held again with key 15 or 16
	b.mode(M::TrackWrite);
	b.with(Board::Function, 2);
	b.with(Board::Function, 15);
	b.mode(M::TrackPlay);
	b.press(Board::Clear);
	got = b.play(4);
	check(got == std::vector<int>{1, 3, 4, 1}, "DEL takes bar 2 out (" + barList(got) + ")");
	b.mode(M::TrackWrite);
	b.with(Board::Function, 2);
	b.with(Board::Function, 16);
	b.mode(M::TrackPlay);
	b.press(Board::Clear);
	got = b.play(5);
	check(got == std::vector<int>{1, 3, 3, 4, 1}, "INS doubles bar 2, the rest one bar on (" + barList(got) + ")");
	// track 8: 70 bars as chains of four, bar 66 selected by FUNCTION with 6, 6
	b.mode(M::TrackWrite);
	b.m.setInstrument(7);
	b.press(Board::Clear);
	b.runStop();
	for (int c = 0; c < 17; ++c) {
		b.with(1, 4);
		b.wait(1500);
		b.press(Board::Tap);
	}
	for (int k : {1, 2}) {
		b.press(k);
		b.wait(1500);
		if (k == 2)
			b.press(Board::Clear);
		b.press(Board::Tap);
	}
	b.runStop();
	b.mode(M::TrackPlay);
	b.key(Board::Function, true);
	b.wait(100);
	b.press(6);
	b.press(6);
	b.key(Board::Function, false);
	b.wait(200);
	got = b.play(6);
	check(got == std::vector<int>{2, 3, 4, 1, 2, 1}, "track 8 holds 70 bars: from bar 66 to its D.C. bar and back to bar 1 (" + barList(got) + ")");
	b.m.setInstrument(0);
	b.wait(300);
	b.press(Board::Clear);
	got = b.play(4);
	check(got == std::vector<int>{1, 3, 3, 4}, "track 1 is left as it was (" + barList(got) + ")");
}

void factory(const juce::MemoryBlock &rom)
{
	std::printf("\nFactory rhythms: a new instance's patterns, played by the firmware, against the manual's charts\n");
	TR606Processor fresh(&rom);
	tr606::Machine ref;
	ref.writeFactoryRhythms();
	check(fresh.ram() == std::vector<uint8_t>(ref.ram().begin(), ref.ram().end()), "a new instance holds the factory rhythms");
	Board b;
	b.m.setRom(static_cast<const uint8_t *>(rom.getData()), rom.getSize());
	b.m.writeFactoryRhythms();
	b.m.powerOn();
	b.mode(tr606::Machine::Mode::PatternPlay);
	const double kDivide[4] = {4, 8, 3, 6}; // steps a quarter note, by scale
	int group = 0, bad = 0, n = 0;
	for (const auto &f : tr606::Machine::factoryRhythms()) {
		if (f.group != group) {
			b.press(Board::Group);
			group = f.group;
		}
		b.press(f.key + 1);
		const double stepMs = 60000.0 / 240 / kDivide[f.scale - 1];
		const size_t len = f.steps.size();
		b.hits.clear();
		b.runStop();
		b.wait(stepMs * (double(len) + 1.5));
		b.runStop();
		// each trigger by its step, from the first one (every chart has something on step 1), one
		// round and the next round's step 1
		std::vector<int> got(len + 1, -1);
		for (const auto &h : b.hits) {
			const long i = std::lround((h.t - b.hits[0].t) * 1000 / stepMs);
			if (i >= 0 && size_t(i) <= len && std::abs((h.t - b.hits[0].t) * 1000 - double(i) * stepMs) < 0.35 * stepMs)
				got[size_t(i)] = h.data & 0xff;
		}
		bool ok = !b.hits.empty();
		for (size_t i = 0; i <= len && ok; ++i)
			ok = got[i] == (f.steps[i % len] == 0 && got[i] == -1 ? -1 : int(f.steps[i % len]));
		if (!ok) {
			++bad;
			std::printf("    %s-%d:", f.group ? "II" : "I", f.key + 1);
			for (size_t i = 0; i <= len; ++i)
				std::printf(" %x/%x", unsigned(got[i]) & 0xff, unsigned(f.steps[i % len]));
			std::printf("\n");
		}
		++n;
	}
	check(bad == 0, juce::String(n) + " patterns play their charts step by step, at their scales, to their last steps");
}

void voiceMode(double rate, const juce::File &dir)
{
	std::printf("\nVoice mode (no ROM): MIDI\n");
	TR606Processor p(nullptr);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	check(!p.romLoaded(), "loads without the ROM");
	check(std::isinf(p.getTailLengthSeconds()), "an endless tail: hosts keep running its sequencer");
	const int notes[] = {36, 38, 43, 50, 49, 46, 42};
	const char *names[] = {"BD", "SD", "LT", "HT", "CY", "OH", "CH"};
	for (int k = 0; k < 7; ++k) {
		juce::MidiBuffer m;
		m.addEvent(juce::MidiMessage::noteOn(10, notes[k], juce::uint8(80)), 0);
		const auto plain = run(p, ph, 0.6, rate, &m);
		run(p, ph, 1.5, rate);
		juce::MidiBuffer a;
		a.addEvent(juce::MidiMessage::noteOn(10, notes[k], juce::uint8(127)), 0);
		const auto acc = run(p, ph, 0.6, rate, &a);
		run(p, ph, 1.5, rate);
		const float pp = peak(plain), pa = peak(acc);
		check(pp > 0.005f && pa > pp * 1.05f,
		      juce::String(names[k]) + ": plays (peak " + juce::String(20 * std::log10(pp), 1) + " dBFS) and accents louder (+" +
		          juce::String(20 * std::log10(pa / std::max(pp, 1e-9f)), 1) + " dB)");
		if (k == 0)
			save(dir, "midi-bd.wav", plain, rate);
	}
}

void sequencer(const juce::MemoryBlock &rom, double rate, const juce::File &dir)
{
	std::printf("\nSequencer: pattern write and play from the panel, internal clock\n");
	TR606Processor p(&rom);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	check(p.romLoaded(), "loads with the ROM");
	set(p, "tempo", 0.0f); // set below by BPM
	{
		// the TEMPO rotation for 120 BPM
		double lo = 0, hi = 1;
		for (int k = 0; k < 60; ++k)
			(tr606::TempoOsc::bpm((lo + hi) / 2) < 120 ? lo : hi) = (lo + hi) / 2;
		set(p, "tempo", float((lo + hi) / 2));
	}
	programPattern(p, ph, rate);
	press(p, ph, TR606Processor::RunStop, rate, 20);
	const auto out = run(p, ph, 4.0, rate);
	press(p, ph, TR606Processor::RunStop, rate, 20);
	save(dir, "internal.wav", out, rate);
	const auto t = onsets(out, rate);
	// steps with a voice: 1 3 5 7 9 11 13 14 15 (every odd step has CH, 14 SD): 9 hits a bar of 2 s
	check(t.size() >= 16, "the pattern plays (" + juce::String(int(t.size())) + " onsets in 4 s, 18 expected)");
	if (t.size() >= 10) {
		const double bar = t[9] - t[0];
		check(std::abs(bar - 2.0) < 0.03, "a bar of 16 sixteenths at 120 BPM lasts 2 s (" + juce::String(bar, 3) + " s)");
	}
	const auto ram = p.ram();
	int nibbles = 0;
	for (auto n : ram)
		nibbles += n != 0;
	check(nibbles > 10, "the RAM holds the pattern (" + juce::String(nibbles) + " nibbles set)");

	std::printf("\nHost sync (DIN): SYNC on, the host playing at 100 BPM\n");
	set(p, "sync", 1.0f);
	ph.bpm = 100;
	ph.ppq = 0;
	ph.playing = true;
	const auto synced = run(p, ph, 4.8, rate);
	ph.playing = false;
	run(p, ph, 0.5, rate);
	save(dir, "sync.wav", synced, rate);
	const auto ts = onsets(synced, rate);
	if (ts.size() >= 10) {
		const double bar = ts[9] - ts[0];
		check(std::abs(bar - 2.4) < 0.03, "a bar at 100 BPM lasts 2.4 s (" + juce::String(bar, 3) + " s)");
		check(ts[0] < 0.03, "the downbeat starts with the host (" + juce::String(ts[0] * 1000, 1) + " ms)");
	} else {
		check(false, "the pattern follows the host (" + juce::String(int(ts.size())) + " onsets)");
	}
	{
		// A clock that comes with RUN can be missed, the pattern then starting on the one after, a
		// clock (25 ms at 100 BPM) late for the whole run: about every other start did. 16 starts,
		// the host stopped a different time before each.
		double lo = 1e9, hi = -1e9;
		for (int k = 0; k < 16; ++k) {
			run(p, ph, 0.7 + k * 0.00037, rate);
			ph.ppq = 0;
			ph.playing = true;
			const auto t = onsets(run(p, ph, 0.3, rate), rate);
			ph.playing = false;
			const double first = t.empty() ? 1e3 : t[0] * 1000;
			lo = std::min(lo, first);
			hi = std::max(hi, first);
		}
		std::printf("      16 starts: the first step %.0f to %.0f ms after the host's start\n", lo, hi);
		check(hi < 10.0, "SYNC: every start plays its first step within 10 ms of the host's start");
		// A host that compensates latency runs the track ahead of its timeline: a start from a bar
		// comes with the first block already past it. Step 1 plays at once and step 3, the next with
		// a voice, on its own 16th (two 16ths, 300 ms, after the bar).
		bool ok = true;
		for (const double aheadMs : {2.7, 30.0}) {
			run(p, ph, 0.7, rate);
			ph.ppq = 8 + aheadMs / 1000 * ph.bpm / 60;
			ph.playing = true;
			const auto t = onsets(run(p, ph, 0.6, rate), rate);
			ph.playing = false;
			const double first = t.empty() ? 1e3 : t[0] * 1000, third = t.size() < 2 ? 1e3 : t[1] * 1000 + aheadMs - 300;
			std::printf("      a start %.1f ms past a bar: step 1 %.0f ms after the start, step 3 %.1f ms after its 16th\n", aheadMs, first, third);
			ok = ok && first < 10.0 && third > 0.0 && third < 6.0;
		}
		check(ok, "a start past a bar (a host running the track ahead) plays step 1 at once and the next steps on the grid");
		run(p, ph, 0.5, rate);
	}
	set(p, "sync", 0.0f);

	std::printf("\nState: parameters, RAM and CPU round trip\n");
	juce::MemoryBlock state;
	p.getStateInformation(state);
	TR606Processor q(&rom);
	q.setStateInformation(state.getData(), int(state.getSize()));
	check(q.ram() == p.ram(), "the RAM comes back");
	check(q.params().getParameter("tempo")->getValue() == p.params().getParameter("tempo")->getValue(), "the parameters come back");
	{ // the knobs read their printed 0-10 to two decimals, and typed text sets the rotation it reads as
		// (the parameters are 0..1: typed "5" must not be taken as the top); TEMPO types in BPM
		auto roundTrip = [&](const char *id, const char *text, float rotation) {
			auto *param = q.params().getParameter(id);
			const float v = param->getValueForText(text);
			return (rotation < 0 || std::abs(v - rotation) < 1e-4f) && param->getText(v, 32) == text;
		};
		check(q.params().getParameter("bd_level")->getText(0.625f, 32) == "6.25" && roundTrip("bd_level", "5.00", 0.5f) &&
		          roundTrip("tempo", "120.0 BPM", -1) && q.params().getParameter("tempo")->getValueForText("120") == q.params().getParameter("tempo")->getDefaultValue(),
		      "knobs read and type 0-10 to 0.01; TEMPO types in BPM");
	}
	FakePlayHead qh;
	q.setPlayHead(&qh);
	q.prepareToPlay(rate, 512);
	press(q, qh, TR606Processor::RunStop, rate, 20);
	const auto again = run(q, qh, 2.5, rate);
	check(onsets(again, rate).size() >= 9, "the reloaded session plays the pattern");

	std::printf("\nPower\n");
	p.setPower(false);
	const auto off = run(p, ph, 0.5, rate);
	check(peak(off, int(0.05 * rate)) == 0.0f, "off: silent");
	p.setPower(true);
	run(p, ph, 0.3, rate);
	check(p.ram() == q.ram(), "on again: the patterns kept");
	// VOLUME's fully anticlockwise end is the switch's OFF, however it gets there, and a session
	// saved there reopens off
	const float volume = p.params().getParameter("volume")->getValue();
	set(p, "volume", 0.0f);
	check(!p.powered() && peak(run(p, ph, 0.3, rate), int(0.05 * rate)) == 0.0f, "VOLUME at 0: off, silent");
	juce::MemoryBlock offState;
	p.getStateInformation(offState);
	TR606Processor r(&rom);
	r.setStateInformation(offState.getData(), int(offState.getSize()));
	check(!r.powered(), "a session saved at OFF reopens off");
	p.params().getParameter("volume")->setValueNotifyingHost(volume);
	check(p.powered(), "VOLUME up again: on");
}

void sleepWake(double rate)
{
	std::printf("\nSleep: exact zeros when settled, and a hit after it as before\n");
	TR606Processor p(nullptr);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	auto hit = [&](std::initializer_list<int> notes) {
		juce::MidiBuffer m;
		for (int note : notes)
			m.addEvent(juce::MidiMessage::noteOn(10, note, juce::uint8(100)), 0);
		return run(p, ph, 3.0, rate, &m);
	};
	// the bass drum alone (no noise, no metal squares): the same samples after sleep
	const auto bd1 = hit({36});
	run(p, ph, 3.0, rate);
	check(p.voiceAsleep(), "asleep after the bass drum");
	const auto bd2 = hit({36});
	double diff = 0;
	for (int i = 0; i < bd1.getNumSamples(); ++i)
		diff = std::max(diff, double(std::abs(bd1.getSample(0, i) - bd2.getSample(0, i))));
	// 0.1 mV at the jack (the board's own quiet floor), whatever full scale is
	check(diff * tr606::VoiceBoard::kVoltsFullScale < 1e-4, "the bass drum after sleep: the same hit (largest difference " + juce::String(20 * std::log10(diff + 1e-12), 1) + " dBFS)");
	// the whole kit: the noise is random and the squares run on, so its 50 ms levels are compared
	const auto first = hit({36, 38, 43, 50, 49, 46, 42});
	auto quiet = run(p, ph, 3.0, rate);
	check(p.voiceAsleep() && peak(quiet, int(2.0 * rate)) == 0.0f, "asleep, exact zeros, within 5 s of the last hit");
	const auto second = hit({36, 38, 43, 50, 49, 46, 42});
	const int w = int(0.05 * rate);
	double worst = 0;
	for (int i = 0; i + w <= int(1.5 * rate); i += w) {
		const double a = rms(first, i, w), b = rms(second, i, w);
		if (a > 1e-3 && b > 1e-3)
			worst = std::max(worst, std::abs(20 * std::log10(a / b)));
	}
	check(worst < 1.5, "the kit after sleep: its 50 ms levels within " + juce::String(worst, 2) + " dB of the first hit's");
}

void stress(double rate)
{
	std::printf("\nStress: random knobs and notes\n");
	TR606Processor p(nullptr);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	std::mt19937 rng(606);
	std::uniform_real_distribution<float> u(0, 1);
	const char *knobs[] = {"ac_level", "bd_level", "sd_level", "tom_level", "cy_level", "hat_level", "volume"};
	const int notes[] = {36, 38, 43, 50, 49, 46, 42};
	const int rounds = std::getenv("TR606_QUICK") ? 10 : 60;
	float worst = 0;
	bool finite = true;
	for (int r = 0; r < rounds; ++r) {
		for (const char *k : knobs)
			set(p, k, u(rng));
		juce::MidiBuffer m;
		for (int k = 0; k < 6; ++k)
			m.addEvent(juce::MidiMessage::noteOn(10, notes[rng() % 7], juce::uint8(1 + rng() % 127)), int(rng() % 20000));
		const auto out = run(p, ph, 0.5, rate, &m);
		for (int i = 0; i < out.getNumSamples(); ++i)
			finite = finite && std::isfinite(out.getSample(0, i));
		worst = std::max(worst, peak(out));
	}
	check(finite && worst * tr606::VoiceBoard::kVoltsFullScale < 15.0, "finite and bounded: inside the +15 V supply (peak " + juce::String(20 * std::log10(worst + 1e-9), 1) + " dBFS)");
}

// SERVICE (Service.h): the defaults change nothing; each trimmer moves what it should; the trimmers
// survive a session; a session saved before them loads at the factory's trims.
void serviceChecks(double rate)
{
	using namespace tr606::service;
	std::printf("\nSERVICE\n");
	// one hit of a voice, from a processor with these settings
	auto hit = [rate](const Settings *s, int note, double seconds = 0.5) {
		TR606Processor p(nullptr);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		if (s != nullptr)
			p.setService(*s);
		juce::MidiBuffer m;
		m.addEvent(juce::MidiMessage::noteOn(10, note, juce::uint8(90)), 2400);
		return run(p, ph, seconds, rate, &m);
	};
	auto diffDb = [](const juce::AudioBuffer<float> &a, const juce::AudioBuffer<float> &b) {
		double d = 0, r = 0;
		for (int i = 0; i < std::min(a.getNumSamples(), b.getNumSamples()); ++i) {
			d += double(a.getSample(0, i) - b.getSample(0, i)) * (a.getSample(0, i) - b.getSample(0, i));
			r += double(a.getSample(0, i)) * a.getSample(0, i);
		}
		return d <= 0 ? -600.0 : 10 * std::log10(d / std::max(1e-30, r));
	};
	const Settings def;
	{
		bool same = true;
		for (int note : {36, 38, 43, 50, 49, 46, 42}) {
			const auto a = hit(nullptr, note), b = hit(&def, note);
			same = same && diffDb(a, b) <= -600.0;
		}
		check(same, "the defaults (SERVICE untouched, or set back) play every voice to the bit");
		check(!def.offDefault(), "the defaults are the factory's trims: no dot");
	}
	{
		TR606Processor p(nullptr);
		p.prepareToPlay(rate, 512);
		check(std::abs(p.trimReading(TM1) - 1.8e-3) < 1e-9 && std::abs(p.trimReading(TM2) - 8e-3) < 1e-9 &&
		          std::abs(p.trimReading(TM3) - 0.130) < 1e-6 && std::abs(p.trimReading(T1) - 2.2e-6) < 1e-9,
		      "at the factory's trims the procedures read the notes' 1.8 ms, 8 ms, 130 mV, 2.2 us (" + juce::String(p.trimReading(TM1) * 1e3, 3) + ", "
		          + juce::String(p.trimReading(TM2) * 1e3, 3) + ", " + juce::String(p.trimReading(TM3) * 1e3, 1) + ", " + juce::String(p.trimReading(T1) * 1e6, 3) + ")");
		auto s = def;
		s.trims[TM1] = 1.0;
		s.trims[TM2] = 1.0;
		s.trims[TM3] = 0.0;
		s.trims[T1] = 0.0;
		p.setService(s);
		check(p.trimReading(TM1) > 2.2e-3 && p.trimReading(TM2) > 9e-3 && p.trimReading(TM3) > 0.150 && p.trimReading(T1) > 2.4e-6,
		      "turned, each reads what its circuit gives: TM1 " + juce::String(p.trimReading(TM1) * 1e3, 2) + " ms, TM2 " + juce::String(p.trimReading(TM2) * 1e3, 2)
		          + " ms, TM3 " + juce::String(juce::roundToInt(p.trimReading(TM3) * 1e3)) + " mV, T1 " + juce::String(p.trimReading(T1) * 1e6, 2) + " us");
		check(s.offDefault(), "turned off the factory's trim: the dot on SERVICE");
	}
	{
		// TM3: the snare's noise follows IC10b's gain (its snappy, 20-200 ms after the hit)
		auto lo = def, hi = def;
		lo.trims[TM3] = 1.0; // the most resistance: the least gain
		hi.trims[TM3] = 0.0;
		const auto a = hit(&lo, 38), b = hit(&hi, 38);
		const int from = int(0.05 * rate), n = int(0.3 * rate);
		const double ra = rms(a, from, n), rb = rms(b, from, n);
		check(rb > ra * 1.05, "TM3 moves the snare's noise (its swing VCA takes it in less than TP sees): its tail " + juce::String(20 * std::log10(rb / std::max(1e-12, ra)), 1) + " dB up from one end to the other");
	}
	{
		// TM2: the tempo clock (TP-3) and so the tempo at a TEMPO setting
		TR606Processor p(nullptr);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		run(p, ph, 0.05, rate);
		const double before = p.snapshot().bpm;
		auto s = def;
		s.trims[TM2] = 0.8;
		p.setService(s);
		run(p, ph, 0.05, rate);
		const double after = p.snapshot().bpm;
		check(after < before * 0.9, "TM2 moves the tempo clock: " + juce::String(before, 1) + " BPM to " + juce::String(after, 1) + " at the same TEMPO");
	}
	{
		// the settings in a session, and a session saved before them
		auto s = def;
		s.trims[TM3] = 0.3;
		s.trims[TM2] = 0.55;
		TR606Processor a(nullptr);
		a.prepareToPlay(rate, 512);
		a.setService(s);
		juce::MemoryBlock state;
		a.getStateInformation(state);
		TR606Processor b(nullptr);
		b.prepareToPlay(rate, 512);
		b.setStateInformation(state.getData(), int(state.getSize()));
		const auto t = b.service();
		check(t.trims == s.trims, "SERVICE's trimmers come back with the session");
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		if (auto *c = xml->getChildByName("SERVICE"))
			xml->removeChildElement(c, true);
		juce::MemoryBlock old;
		juce::AudioProcessor::copyXmlToBinary(*xml, old);
		b.setStateInformation(old.getData(), int(old.getSize()));
		check(!b.service().offDefault(), "a session saved before SERVICE loads at the defaults");
	}
	{
		// the view: SERVICE shown and hidden; a drag along a trimmer's row
		TR606Processor p(nullptr);
		p.prepareToPlay(rate, 512);
		tr606::HardwareView v(p);
		v.setSize(tr606::HardwareView::kWidth, tr606::HardwareView::kHeight);
		v.showService(true);
		auto click = [&v](juce::Point<float> at, juce::Point<float> to) {
			const auto now = juce::Time::getCurrentTime();
			auto src = juce::Desktop::getInstance().getMainMouseSource();
			v.mouseDown(juce::MouseEvent(src, at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at, now, 1, false));
			const juce::MouseEvent drag(src, to, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at,
			                            now, 1, at != to);
			v.mouseDrag(drag);
			v.mouseUp(drag);
		};
		const auto r = tr606::HardwareView::serviceTrimRow(TM2);
		click({r.getX() + 30, r.getY() + 24}, {r.getX() + 40, r.getY() + 24});
		check(p.service().trims[TM2] < 0.2 && p.service().offDefault(), "a drag along TM2's row turns it (" + juce::String(p.service().trims[TM2], 2) + ")");
		v.showService(false);
		check(!v.serviceShown(), "SERVICE again puts the panel back");
	}
}

// The standalone app: no SYNC pill (the app has no transport for it), a state from a DAW with SYNC
// on loads with it off, and the bar's other pill still clicks right. In a DAW, SYNC is there and
// works.
void standaloneChecks(double rate)
{
	using V = tr606::HardwareView;
	using lemus::panel::Bar;
	std::printf("\nThe standalone app: no SYNC\n");
	const float y = float(V::kPanelHeight) + float(V::kBarHeight) / 2;
	const float syncX = Bar::kLeft + Bar::kSync / 2, serviceX = Bar::kLeft + Bar::kSync + Bar::kGap + Bar::kService / 2;
	auto click = [](V &v, juce::Point<float> at) {
		const auto now = juce::Time::getCurrentTime();
		auto src = juce::Desktop::getInstance().getMainMouseSource();
		const juce::MouseEvent e(src, at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	auto sync = [](TR606Processor &p) { return p.params().getParameter("sync")->getValue() > 0.5f; };
	juce::MemoryBlock synced; // a state saved in a DAW with SYNC on
	{
		TR606Processor p(nullptr);
		p.prepareToPlay(rate, 512);
		V v(p);
		v.setSize(V::kWidth, V::kHeight);
		check(!TR606Processor::standaloneApp(), "in a DAW: not the app");
		click(v, {syncX, y});
		check(sync(p), "in a DAW: a click on the bar's first pill, SYNC, puts it on");
		p.getStateInformation(synced);
		click(v, {syncX, y});
		check(!sync(p), "in a DAW: a second click puts SYNC off");
		click(v, {serviceX, y});
		check(v.serviceShown(), "in a DAW: SERVICE is the pill after SYNC");
		p.setStateInformation(synced.getData(), int(synced.getSize()));
		check(sync(p), "in a DAW: a state saved with SYNC on loads with it on");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	{
		TR606Processor p(nullptr);
		p.prepareToPlay(rate, 512);
		p.setStateInformation(synced.getData(), int(synced.getSize()));
		check(TR606Processor::standaloneApp() && !sync(p), "standalone: a state from a DAW with SYNC on loads with it off, there is no transport to follow");
		V v(p);
		v.setSize(V::kWidth, V::kHeight);
		check(!sync(p), "standalone: and it stays off with the panel open");
		click(v, {serviceX, y}); // SERVICE's place in a DAW: no pill there now
		check(!v.serviceShown() && !sync(p), "standalone: a click past the bar's pills does nothing");
		click(v, {Bar::kLeft + 8, y});
		check(v.serviceShown() && !sync(p), "standalone: the bar's first pill is SERVICE");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
}

int panel(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const bool standalone = [&] { // as the standalone app shows it, after a state from a DAW with SYNC on
		for (int i = 3; i < argc; ++i)
			if (std::string(argv[i]) == "standalone")
				return true;
		return false;
	}();
	if (standalone)
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	const auto rom = loadRom();
	TR606Processor p(rom.getSize() ? &rom : nullptr);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(48000, 512);
	const float scale = argc > 3 ? float(std::atof(argv[3])) : 1.0f;
	bool running = false, off = false, service = false, offDefault = false;
	float zoom = 1, zx = 148, zy = 60;
	for (int i = 3; i < argc; ++i) {
		const std::string a = argv[i];
		running = running || a == "running";
		off = off || a == "off";
		service = service || a == "service";
		offDefault = offDefault || a == "offdefault";
		if (a.rfind("zoom", 0) == 0)
			std::sscanf(a.c_str() + 4, "%f,%f,%f", &zoom, &zx, &zy);
	}
	if (offDefault) { // TM3 and TM2 turned: the dot on SERVICE
		auto sv = p.service();
		sv.trims[tr606::service::TM3] = 0.15;
		sv.trims[tr606::service::TM2] = 0.6;
		p.setService(sv);
	}
	if (running) {
		programPattern(p, ph, 48000);
		choose(p, TR606Processor::kModeId, 3);
		choose(p, TR606Processor::kInstrumentId, 1);
		press(p, ph, TR606Processor::RunStop, 48000, 20);
		run(p, ph, 0.6, 48000);
	}
	if (off)
		p.setPower(false);
	run(p, ph, 0.1, 48000);
	if (standalone) { // a state from a DAW with SYNC on, loaded in the app
		set(p, "sync", 1.0f);
		juce::MemoryBlock b;
		p.getStateInformation(b);
		p.setStateInformation(b.getData(), int(b.getSize()));
	}
	tr606::HardwareView view(p);
	view.setSize(tr606::HardwareView::kWidth, tr606::HardwareView::kHeight);
	if (service) {
		view.showService(true);
		if (zoom > 1)
			view.serviceView(zoom, {zx, zy});
	}
	juce::Image img(juce::Image::ARGB, int(view.getWidth() * scale), int(view.getHeight() * scale), true);
	{
		juce::Graphics g(img);
		g.addTransform(juce::AffineTransform::scale(scale));
		view.paintEntireComponent(g, true);
	}
	juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
	out.deleteFile();
	juce::FileOutputStream s(out);
	juce::PNGImageFormat().writeImageToStream(img, s);
	std::printf("wrote %s\n", out.getFullPathName().toRawUTF8());
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
	return 0;
}
} // namespace

// The site's clips, as a new instance plays them (every knob at its default, TEMPO 120 BPM, PATTERN
// PLAY), mono 32-bit float WAVs at 48 kHz.
// --clip: group I or II's pattern KEY, or the chain KEY-LAST (both keys pressed together), from
// RUN/STOP round PASSES times, then stopped and left to ring out.
int clip(int argc, char **argv)
{
	using P = TR606Processor;
	juce::ScopedJuceInitialiser_GUI gui;
	const auto rom = loadRom();
	if (argc < 6 || rom.getSize() != 2048) {
		std::fprintf(stderr, "tr606plugintest --clip OUT.wav I|II KEY[-LAST] PASSES (the ROM at %s)\n", TR606_ROM_PATH);
		return 1;
	}
	const double rate = 48000;
	const int group = std::string(argv[3]) == "II" ? 1 : 0;
	int first = 0, last = 0;
	if (std::sscanf(argv[4], "%d-%d", &first, &last) < 2)
		last = first;
	const int passes = std::max(1, std::atoi(argv[5]));
	const double kDivide[4] = {4, 8, 3, 6}; // steps a quarter note, by scale
	double pass = 0, step = 1;
	for (const auto &f : tr606::Machine::factoryRhythms())
		if (f.group == group && f.key + 1 >= first && f.key + 1 <= last) {
			step = 60.0 / 120 / kDivide[f.scale - 1];
			pass += double(f.steps.size()) * step;
		}
	TR606Processor p(&rom);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 0.3, rate);
	if (group == 1)
		press(p, ph, P::Group, rate);
	p.setKey(P::Step1 + first - 1, true);
	run(p, ph, 0.05, rate);
	p.setKey(P::Step1 + last - 1, true);
	run(p, ph, 0.13, rate);
	p.setKey(P::Step1 + first - 1, false);
	p.setKey(P::Step1 + last - 1, false);
	run(p, ph, 0.3, rate);
	// RUN, the passes (stopped half a step before the next one's first), the tail
	p.setKey(P::RunStop, true);
	const auto a = run(p, ph, 0.02, rate);
	p.setKey(P::RunStop, false);
	const auto b = run(p, ph, pass * passes - 0.04 - step / 2, rate);
	p.setKey(P::RunStop, true);
	const auto c = run(p, ph, 0.02, rate);
	p.setKey(P::RunStop, false);
	const auto d = run(p, ph, 2.5, rate);
	juce::AudioBuffer<float> out(1, a.getNumSamples() + b.getNumSamples() + c.getNumSamples() + d.getNumSamples());
	int at = 0;
	for (const auto *x : {&a, &b, &c, &d}) {
		out.copyFrom(0, at, *x, 0, 0, x->getNumSamples());
		at += x->getNumSamples();
	}
	const juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
	save(f.getParentDirectory(), f.getFileName().toRawUTF8(), out, rate);
	std::printf("wrote %s: %s %d-%d, %.3f s a pass, peak %.1f dBFS\n", f.getFullPathName().toRawUTF8(), group ? "II" : "I", first, last, pass,
	            20 * std::log10(std::max(peak(out), 1e-9f)));
	return 0;
}

// --voices: each voice from MIDI in the panel's order, plain then accented.
int voices(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const auto rom = loadRom();
	const double rate = 48000;
	TR606Processor p(rom.getSize() == 2048 ? &rom : nullptr);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 0.3, rate);
	const int notes[] = {36, 38, 43, 50, 49, 46, 42};
	const double gaps[] = {0.6, 0.6, 0.6, 0.6, 1.3, 0.8, 0.5}; // seconds to the next hit
	juce::MidiBuffer m;
	double t = 0.05;
	for (int k = 0; k < 7; ++k)
		for (int accent = 0; accent < 2; ++accent) {
			m.addEvent(juce::MidiMessage::noteOn(10, notes[k], juce::uint8(accent ? 127 : 64)), int(t * rate));
			m.addEvent(juce::MidiMessage::noteOff(10, notes[k]), int((t + 0.05) * rate));
			t += gaps[k];
		}
	const auto out = run(p, ph, t + 0.6, rate, &m);
	const juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 2 ? argv[2] : "voices.wav");
	save(f.getParentDirectory(), f.getFileName().toRawUTF8(), out, rate);
	std::printf("wrote %s: peak %.1f dBFS\n", f.getFullPathName().toRawUTF8(), 20 * std::log10(std::max(peak(out), 1e-9f)));
	return 0;
}

// Tools: the same MIDI beat with and without the ROM, as WAVs (romdiff-rom.wav, romdiff-voice.wav).
int romDiff(const juce::File &dir)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const auto rom = loadRom();
	for (int withRom = 0; withRom < 2; ++withRom) {
		TR606Processor p(withRom ? &rom : nullptr);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(48000, 512);
		juce::MidiBuffer m;
		const int notes[] = {36, 42, 38, 42, 36, 46, 38, 42};
		for (int i = 0; i < 8; ++i)
			m.addEvent(juce::MidiMessage::noteOn(1, notes[i], juce::uint8(i == 0 ? 127 : 90)), i * 12000);
		save(dir, withRom ? "romdiff-rom.wav" : "romdiff-voice.wav", run(p, ph, 2.5, 48000, &m), 48000);
	}
	return 0;
}

int main(int argc, char **argv)
{
	if (argc >= 3 && std::string(argv[1]) == "--panel")
		return panel(argc, argv);
	if (argc >= 3 && std::string(argv[1]) == "--romdiff")
		return romDiff(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));
	if (argc >= 2 && std::string(argv[1]) == "--clip")
		return clip(argc, argv);
	if (argc >= 2 && std::string(argv[1]) == "--voices")
		return voices(argc, argv);
	juce::ScopedJuceInitialiser_GUI gui;
	if (argc > 1 && argv[1][0] == '-') { // not a folder's name
		std::fprintf(stderr, "unknown option %s\n", argv[1]);
		return 2;
	}
	const juce::File dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]) : juce::File();
	if (dir != juce::File())
		dir.createDirectory();
	const double rate = 48000;
	voiceMode(rate, dir);
	sleepWake(rate);
	const auto rom = loadRom();
	if (rom.getSize() == 2048) {
		sequencer(rom, rate, dir);
		tracks(rom);
		factory(rom);
	}
	else
		std::printf("\n(no ROM at %s: the sequencer checks skipped)\n", TR606_ROM_PATH);
	serviceChecks(rate);
	standaloneChecks(rate);
	stress(rate);
	std::printf("\n%s: %d failure%s\n", g_failures ? "FAILED" : "passed", g_failures, g_failures == 1 ? "" : "s");
	return g_failures ? 1 : 0;
}
