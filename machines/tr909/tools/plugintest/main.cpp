// Headless plugin test: runs TR909Processor without a host. Checks that MIDI plays every voice
// through the firmware and in voice mode (without it), that velocity accents, that SYNC puts the
// firmware in MIDI sync and the host transport runs it, that the idle board sleeps (exact zeros)
// and wakes sounding as before, and that state (parameters + RAM) round-trips.
//   tr909plugintest [OUT_DIR]   (writes WAVs of what it plays when given)
//   tr909plugintest --panel OUT.png [SCALE] [running] [rear] [off] [service] [zoom=Z@X,Y] [tm] [part]
//     [app] [keys] [--artwork PACK.svg]   (draws the editor; zoom: SERVICE Z times onto panel mm X, Y;
//     tm: the TM procedure's scope on a clap; app: as the standalone app; keys: the key list)
//   tr909plugintest --standalone   (the standalone app's checks alone: no SYNC there)
//   tr909plugintest --service   (the SERVICE checks alone: serial numbers, TM)
//   tr909plugintest --pianoroll   (a DAW's drum part with SYNC off plays every note, forum t/94)
//   tr909plugintest --notes [key=value ...]   (that loop with its settings, the notes missed or extra;
//     TR909_NOTES_AROUND=S lists the notes in, the triggers and the MIDI out near S seconds)
//   tr909plugintest --render HITS.json OUT.wav   (a hit list through the processor, for comparing
//     with recordings: the main pair, then with "jacks" the ten MULTI OUTs, a cable in each; with
//     "factory" a new unit's memory, "start" pressing START at that time, "keys" other panel keys
//     pressed, "changes" knobs turned
//     during it, "serial" the unit)
#include "PluginProcessor.h"
#include "HardwareView.h"
#include "host/HeldMidi.h"
#include "tests/damaged.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <cmath>
#include <ctime>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <thread>
#include <cstdio>

namespace {
struct FakePlayHead : juce::AudioPlayHead {
	bool playing = false;
	double bpm = 120, ppq = 0;
	// A loop (cycle) on: run() wraps the playhead at the block after it passes loopEnd, as a host
	// that does not split its blocks at the loop, or with splitAtLoop ends a block on the loop's end
	// (as Cubase does); reportLoop says whether the host tells the loop points.
	bool looping = false, reportLoop = true, splitAtLoop = false;
	double loopStart = 0, loopEnd = 4;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo p;
		p.setIsPlaying(playing);
		p.setBpm(bpm);
		p.setPpqPosition(ppq);
		p.setTimeSignature(TimeSignature{4, 4});
		if (looping && reportLoop) {
			p.setIsLooping(true);
			p.setLoopPoints(LoopPoints{loopStart, loopEnd});
		}
		return p;
	}
};

juce::MemoryBlock load(const char *name)
{
	juce::MemoryBlock b;
	juce::File(juce::String(TR909_ROM_DIR) + "/" + name).loadFileAsData(b);
	return b;
}

struct Roms {
	juce::MemoryBlock fw = load("tr909_v4.ic609"), hh = load("hn61256p__c43.ic69"), cr = load("hn61256p__c42.ic62"),
	                  rd = load("hn61256p__c44.ic54"), v1 = load("tr909_v1.ic609");
};

double rms(const juce::AudioBuffer<float> &b, int ch, int from, int n)
{
	double s = 0;
	int k = 0;
	for (int i = std::max(0, from); i < from + n && i < b.getNumSamples(); ++i, ++k)
		s += double(b.getSample(ch, i)) * b.getSample(ch, i);
	return std::sqrt(s / std::max(1, k));
}

// Runs the processor for `seconds`, the MIDI given at its sample positions; returns the main output
// (L, R) and, with jacks, the ten MULTI OUT buses after it; with midiOut, the MIDI it sends at its
// sample positions from the start.
juce::AudioBuffer<float> run(TR909Processor &p, FakePlayHead &ph, double seconds, double rate, const juce::MidiBuffer *midiAll = nullptr,
                             bool jacks = false, juce::MidiBuffer *midiOut = nullptr, int block = 512)
{
	const int total = int(seconds * rate);
	const int channels = jacks ? 2 + tr909::kVoices : 2;
	juce::AudioBuffer<float> out(channels, total);
	juce::AudioBuffer<float> buf(channels, block);
	for (int pos = 0, n = 0; pos < total; pos += n) {
		n = std::min(block, total - pos);
		if (ph.playing && ph.looping && ph.splitAtLoop && ph.ppq < ph.loopEnd)
			n = std::max(1, std::min(n, int(std::lround((ph.loopEnd - ph.ppq) * 60.0 / ph.bpm * rate))));
		buf.setSize(channels, n, false, false, true);
		buf.clear();
		juce::MidiBuffer midi;
		if (midiAll)
			for (const auto m : *midiAll)
				if (m.samplePosition >= pos && m.samplePosition < pos + n)
					midi.addEvent(m.getMessage(), m.samplePosition - pos);
		p.processBlock(buf, midi);
		if (midiOut)
			midiOut->addEvents(midi, 0, n, pos);
		for (int ch = 0; ch < channels; ++ch)
			out.copyFrom(ch, pos, buf, ch, 0, n);
		if (ph.playing) {
			const double was = ph.ppq;
			ph.ppq += n / rate * ph.bpm / 60.0;
			if (ph.looping && was < ph.loopEnd && ph.ppq >= ph.loopEnd - 1e-9)
				ph.ppq -= ph.loopEnd - ph.loopStart;
		}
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
	const auto opts = juce::AudioFormatWriterOptions{}
	                      .withSampleRate(rate)
	                      .withNumChannels(std::min(2, b.getNumChannels()))
	                      .withBitsPerSample(32)
	                      .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
	auto w = wav.createWriterFor(s, opts);
	w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
}

int failures = 0;
void check(bool ok, const char *what)
{
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++failures;
}

void set(TR909Processor &p, const char *id, float v)
{
	p.params().getParameter(id)->setValueNotifyingHost(v);
}

// Enables every MULTI OUT output, with a cable in each jack.
void allJacks(TR909Processor &p)
{
	auto layout = p.getBusesLayout();
	for (int b = 1; b < layout.outputBuses.size(); ++b)
		layout.outputBuses.getReference(b) = juce::AudioChannelSet::mono();
	p.setBusesLayout(layout);
	for (int v = 0; v < tr909::kVoices; ++v)
		p.setCable(tr909::Voice(v), true);
}

const char *const kVoiceNames[tr909::kVoices] = {"BD", "SD", "LT", "MT", "HT", "RS", "HC", "HH", "CR", "RD"};

// Each voice from a MIDI note: its jack sounds, louder accented.
void voices(TR909Processor &p, const juce::File &dir, const char *tag, double rate)
{
	FakePlayHead ph;
	p.setPlayHead(&ph);
	allJacks(p);
	p.prepareToPlay(rate, 512);
	run(p, ph, 1.0, rate); // the firmware boots: it takes MIDI after its 0.6 s power-on delay
	for (int v = 0; v < tr909::kVoices; ++v) {
		juce::MidiBuffer midi;
		const int note = TR909Processor::noteFor(tr909::Voice(v));
		midi.addEvent(juce::MidiMessage::noteOn(10, note, juce::uint8(64)), int(0.05 * rate));
		midi.addEvent(juce::MidiMessage::noteOn(10, note, juce::uint8(127)), int(0.55 * rate));
		const auto out = run(p, ph, 1.05, rate, &midi, true);
		const int ch = 2 + v;
		const double soft = rms(out, ch, int(0.05 * rate), int(0.1 * rate)), loud = rms(out, ch, int(0.55 * rate), int(0.1 * rate));
		char what[160];
		std::snprintf(what, sizeof what, "%s: %s note %d sounds at its jack (%.1f / %.1f dBFS rms, accent %+.1f dB)", tag, kVoiceNames[v], note,
		              20 * std::log10(soft + 1e-12), 20 * std::log10(loud + 1e-12), 20 * std::log10((loud + 1e-12) / (soft + 1e-12)));
		const bool silentOk = (v == int(tr909::Voice::HH) || v == int(tr909::Voice::CR) || v == int(tr909::Voice::RD)) && !p.sampleRomLoaded(tr909::Voice(v));
		check(silentOk || (soft > 1e-4 && loud > soft), what);
		char name[64];
		std::snprintf(name, sizeof name, "%s-%s.wav", tag, kVoiceNames[v]);
		juce::AudioBuffer<float> mono(1, out.getNumSamples());
		mono.copyFrom(0, 0, out, ch, 0, out.getNumSamples());
		save(dir, name, mono, rate);
	}
}

// Idle: once a hit has died away the outputs are exact zeros, and the next hit sounds as the first.
void sleep(TR909Processor &p, const juce::File &dir, double rate)
{
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	// until the board sleeps after its power-on: the firmware's delay, its power-up trigger (HH,
	// crash and ride at DAC code 0) and the master mute's C143 charging
	double booted = 0;
	for (; booted < 120 && (booted < 4 || !p.voiceAsleep()); booted += 1)
		run(p, ph, 1.0, rate);
	std::printf("        sleep: asleep %.0f s after power-on\n", booted);
	juce::MidiBuffer a, b;
	a.addEvent(juce::MidiMessage::noteOn(10, 36, juce::uint8(100)), int(0.01 * rate));
	const auto first = run(p, ph, 4.0, rate, &a);
	const int tail = int(0.5 * rate);
	bool zeros = true;
	for (int i = first.getNumSamples() - tail; i < first.getNumSamples(); ++i)
		zeros = zeros && first.getSample(0, i) == 0.0f && first.getSample(1, i) == 0.0f;
	check(zeros && p.voiceAsleep(), "sleep: exact zeros once a bass drum has died away");
	check(std::isinf(p.getTailLengthSeconds()), "an endless tail: hosts keep running its sequencer");
	b.addEvent(juce::MidiMessage::noteOn(10, 36, juce::uint8(100)), int(0.01 * rate));
	const auto second = run(p, ph, 0.5, rate, &b);
	save(dir, "sleep-first.wav", first, rate);
	save(dir, "sleep-second.wav", second, rate);
	// The same hit, as its envelope in 25 ms windows (longer than the BD's 20 ms period: shorter ones
	// swing with a fraction of a millisecond of onset): the noise generator has run on between them,
	// the BD's VCO runs freely between hits (its phase at the trigger moves the hit by up to 0.4 dB,
	// awake or not), and the firmware's scan places each trigger within its 2 ms tick, so the samples
	// differ.
	auto onset = [](const juce::AudioBuffer<float> &x) {
		const float peak = x.getMagnitude(0, 0, x.getNumSamples());
		for (int i = 0; i < x.getNumSamples(); ++i)
			if (std::abs(x.getSample(0, i)) > 0.05f * peak)
				return i;
		return 0;
	};
	const int o1 = onset(first), o2 = onset(second);
	double worst = 0, ref = 0;
	const int w = int(0.025 * rate);
	// over the hit's first 30 dB (below that a steep tail turns a fraction of a millisecond into dB)
	for (int i = 0; std::max(o1, o2) + i + w < second.getNumSamples() && i < int(0.4 * rate); i += w)
		ref = std::max(ref, rms(first, 0, o1 + i, w));
	for (int i = 0; std::max(o1, o2) + i + w < second.getNumSamples() && i < int(0.4 * rate); i += w) {
		const double a = rms(first, 0, o1 + i, w), c = rms(second, 0, o2 + i, w);
		if (a > ref * 0.0316)
			worst = std::max(worst, std::abs(20 * std::log10((c + 1e-12) / a)));
	}
	char what[128];
	std::snprintf(what, sizeof what, "sleep: a hit after waking sounds as the first (envelope within %.2f dB)", worst);
	check(ref > 0 && worst < 1.0, what);
}

// SYNC: the firmware goes into MIDI sync and follows the host's clock.
void sync(TR909Processor &p, double rate)
{
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 1.0, rate); // past the firmware's power-on delay
	set(p, "sync", 1.0f);
	run(p, ph, 1.0, rate);
	check(p.snapshot().syncMode == 1, "sync: SYNC puts the firmware in MIDI sync mode");
	set(p, "sync", 0.0f);
	run(p, ph, 2.0, rate);
	check(p.snapshot().syncMode == 0, "sync: and back to its internal clock");
}

// How far (seconds) the stretch of x from b lags the one from a, by the envelopes (rms in 0.25 ms
// frames, left channel) over len samples, searched within maxLag; and their normalised correlation
// there. Silence on either side correlates 0.
std::pair<double, double> lag(const juce::AudioBuffer<float> &x, int a, int b, int len, double maxLag, double rate)
{
	const int frame = std::max(1, int(rate / 4000));
	auto env = [&](int from, int frames) {
		std::vector<double> e(size_t(std::max(0, frames)));
		for (int f = 0; f < frames; ++f)
			e[size_t(f)] = rms(x, 0, from + f * frame, frame);
		return e;
	};
	const int frames = len / frame, reach = int(maxLag * rate) / frame;
	const auto ea = env(a, frames), eb = env(b - reach * frame, frames + 2 * reach);
	double best = 0;
	int at = 0;
	for (int k = 0; k <= 2 * reach; ++k) {
		double ab = 0, aa = 0, bb = 0;
		for (int f = 0; f < frames; ++f) {
			ab += ea[size_t(f)] * eb[size_t(f + k)];
			aa += ea[size_t(f)] * ea[size_t(f)];
			bb += eb[size_t(f + k)] * eb[size_t(f + k)];
		}
		const double c = aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : 0;
		if (c > best) {
			best = c;
			at = k - reach;
		}
	}
	return {at * frame / rate, best};
}

// A session as 0.2.9 and before saved it: the battery RAM without the whole board.
juce::MemoryBlock ramOnly(const juce::MemoryBlock &s)
{
	auto xml = juce::AudioProcessor::getXmlFromBinary(s.getData(), int(s.getSize()));
	juce::MemoryBlock out;
	if (xml) {
		xml->removeAttribute("board");
		xml->removeAttribute("running");
		juce::AudioProcessor::copyXmlToBinary(*xml, out);
	}
	return out;
}

// The bar of x from `from` against the reference's first bar (sync's lag, both in one buffer).
std::pair<double, double> barLag(const juce::AudioBuffer<float> &ref, const juce::AudioBuffer<float> &x, int from, int bar, double rate)
{
	juce::AudioBuffer<float> both(2, 2 * bar + int(0.1 * rate));
	both.clear();
	both.copyFrom(0, 0, ref, 0, 0, std::min(bar, ref.getNumSamples()));
	both.copyFrom(0, bar + int(0.05 * rate), x, 0, from, std::min(bar, x.getNumSamples() - from));
	return lag(both, 0, bar + int(0.05 * rate), bar - int(0.05 * rate), 0.15, rate);
}

// SYNC after a session load (forum t/67: Logic doesn't process a stopped track, so a bounce made
// right after a project opened ran the sync macro during the bounce, and every step came a 16th
// late, two with 4096-sample blocks): a load, then the host playing from the top at once, plays
// the bar the 909 played before the save, in time; from a whole-board session and a RAM-only one,
// at 512 and 4096 samples. Play and Stop inside the 16th the start waits for (no start goes out)
// leave the next start playing on (a stop with no start before it left every later start playing
// one step). A session saved while the host played (an autosave) reopens stopped, the host stopped.
void syncLoad(const Roms &r, double rate)
{
	auto synced = [&](TR909Processor &p, FakePlayHead &ph) {
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		run(p, ph, 1.0, rate);
		set(p, "sync", 1.0f);
		run(p, ph, 1.0, rate);
	};
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	synced(a, ph);
	juce::MemoryBlock s;
	a.getStateInformation(s);
	const int bar = int(std::lround(4 * 60.0 / ph.bpm * rate));
	ph.playing = true;
	ph.ppq = 0;
	const auto ref = run(a, ph, 1.2 * bar / rate, rate);
	ph.playing = false;
	run(a, ph, 0.5, rate);
	const auto old = ramOnly(s);
	for (const juce::MemoryBlock *state : std::initializer_list<const juce::MemoryBlock *>{&s, &old})
		for (const int block : {512, 4096}) {
			TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
			FakePlayHead pb;
			b.setPlayHead(&pb);
			b.prepareToPlay(rate, block);
			b.setStateInformation(state->getData(), int(state->getSize()));
			pb.playing = true;
			pb.ppq = 0;
			const auto x = run(b, pb, 1.2 * bar / rate, rate, nullptr, false, nullptr, block);
			const auto [late, corr] = barLag(ref, x, 0, bar, rate);
			char line[200];
			std::snprintf(line, sizeof line, "sync: a %s session loaded, the host playing at once (%d samples), plays in time (%+.1f ms, correlation %.3f)",
			              state == &s ? "whole-board" : "RAM-only", block, late * 1000, corr);
			check(std::abs(late) <= 0.003 && corr > 0.8, line);
		}
	{
		ph.ppq = 0.24; // in the first 16th's last clock: the start waits for the 16th at 0.25
		ph.playing = true;
		run(a, ph, 0.004, rate);
		ph.playing = false;
		run(a, ph, 0.3, rate);
		ph.ppq = 0;
		ph.playing = true;
		const auto x = run(a, ph, 1.2 * bar / rate, rate);
		ph.playing = false;
		run(a, ph, 0.5, rate);
		const auto [late, corr] = barLag(ref, x, 0, bar, rate);
		char line[200];
		std::snprintf(line, sizeof line, "sync: Play and Stop before the first step, then Play: the bar plays on, in time (%+.1f ms, correlation %.3f)",
		              late * 1000, corr);
		check(rms(x, 0, bar / 2, bar / 2) > 1e-3 && std::abs(late) <= 0.003 && corr > 0.8, line);
	}
	{
		ph.ppq = 0;
		ph.playing = true;
		run(a, ph, 1.0, rate);
		const bool was = a.snapshot().running;
		juce::MemoryBlock playing;
		a.getStateInformation(playing);
		ph.playing = false;
		TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
		FakePlayHead pb;
		b.setPlayHead(&pb);
		b.prepareToPlay(rate, 512);
		b.setStateInformation(playing.getData(), int(playing.getSize()));
		const auto x = run(b, pb, 1.0, rate);
		check(was && !b.snapshot().running && rms(x, 0, int(0.5 * rate), int(0.5 * rate)) < 1e-4,
		      "sync: a session saved while the host played reopens stopped, the host stopped");
		pb.playing = true;
		pb.ppq = 0;
		const auto y = run(b, pb, 1.2 * bar / rate, rate);
		const auto [late, corr] = barLag(ref, y, 0, bar, rate);
		char line[200];
		std::snprintf(line, sizeof line, "sync: and then plays the host's bar in time (%+.1f ms, correlation %.3f)", late * 1000, corr);
		check(std::abs(late) <= 0.003 && corr > 0.8, line);
	}
}

// Runs the processor from the host's playhead at `ppq` (playing) for `len` samples of the
// timeline: sample i of the result is where the playhead's beat is i samples past the top (a
// block's samples go where its ppq says, those before the top dropped), the main pair.
juce::AudioBuffer<float> runFrom(TR909Processor &p, FakePlayHead &ph, double ppq, int len, double rate, int block,
                                 const juce::MidiBuffer *firstMidi = nullptr)
{
	const int channels = 2;
	juce::AudioBuffer<float> out(channels, len), buf(channels, block);
	out.clear();
	juce::MidiBuffer midi;
	const double bps = ph.bpm / 60.0;
	ph.playing = true;
	ph.ppq = ppq;
	for (int at = int(std::lround(ph.ppq / bps * rate)); at < len; at = int(std::lround(ph.ppq / bps * rate))) {
		buf.clear();
		midi.clear();
		if (firstMidi != nullptr) {
			midi = *firstMidi;
			firstMidi = nullptr;
		}
		p.processBlock(buf, midi);
		for (int ch = 0; ch < channels; ++ch)
			for (int i = std::max(0, -at); i < block && at + i < len; ++i)
				out.setSample(ch, at + i, buf.getSample(ch, i));
		ph.ppq += block / rate * bps;
	}
	return out;
}

// SYNC with the host running the track ahead (forum t/67, Logic's Plug-in Latency Compensation): a
// host that compensates the 909's latency, and that of any plugin after it on the track, runs the
// track that far ahead of the timeline, so a start from the top comes in the first block past it.
// The 909 starts on the first 16th that late (pattern 1's first step plays there), and from the
// second 16th on plays as a start from the top does, in time; more than a clock ahead, it started
// on the next 16th, and pattern play from where it last stopped.
void syncAhead(const Roms &r, double rate)
{
	auto synced = [&](TR909Processor &p, FakePlayHead &ph, int block) {
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, block);
		run(p, ph, 1.0, rate, nullptr, false, nullptr, block);
		set(p, "sync", 1.0f);
		run(p, ph, 1.0, rate, nullptr, false, nullptr, block);
	};
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	synced(a, ph, 512);
	const int bar = int(std::lround(4 * 60.0 / ph.bpm * rate)), sixteenth = bar / 16, latency = a.getLatencySamples();
	const auto ref = runFrom(a, ph, 0, bar + 2 * sixteenth, rate, 512);
	// the main pair from the second 16th
	auto from2nd = [&](const juce::AudioBuffer<float> &b) {
		juce::AudioBuffer<float> o(2, bar);
		o.clear();
		o.copyFrom(0, 0, b, 0, sixteenth, bar);
		return o;
	};
	for (const int block : {512, 4096})
		for (const double ms : {latency * 1000.0 / rate, 25.0, 60.0, 100.0}) {
			TR909Processor q(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
			FakePlayHead pq;
			synced(q, pq, block);
			const int ahead = int(std::lround(ms / 1000 * rate));
			const auto x = runFrom(q, pq, ahead / rate * pq.bpm / 60.0, bar + 2 * sixteenth, rate, block);
			const auto [late, corr] = barLag(from2nd(ref), from2nd(x), 0, bar - sixteenth, rate);
			const double first = rms(x, 0, ahead + latency, int(0.02 * rate)), firstRef = rms(ref, 0, latency, int(0.02 * rate));
			char line[240];
			std::snprintf(line, sizeof line,
			              "sync ahead %.1f ms (%d samples): the first step that late, then in time (%+.1f ms, correlation %.3f)", ms, block,
			              late * 1000, corr);
			check(firstRef > 1e-2 && first > 0.5 * firstRef && std::abs(late) <= 0.003 && corr > 0.8, line);
		}
}

// SYNC: Play, Stop in the middle of the bar, Play again (forum t/67 post 8), in pattern play and
// in track play: from the top, from another place, and after the panel's START pressed while
// stopped. Where the 909 is when the host plays, by envelope against a run from the top (pattern
// play: against the pattern's first bar, at the host's 16th in its bar; track play: against the
// same place of the track).
void syncRestart(const Roms &r, double rate)
{
	using Key = TR909Processor::Key;
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	a.setPlayHead(&ph);
	a.prepareToPlay(rate, 512);
	run(a, ph, 1.0, rate);
	set(a, "sync", 1.0f);
	run(a, ph, 1.0, rate);
	const int bar = int(std::lround(4 * 60.0 / ph.bpm * rate)), sixteenth = bar / 16;
	const double sixteenthMs = 1000.0 * sixteenth / rate;
	auto press = [&](Key k) {
		a.setKey(k, true);
		run(a, ph, 0.06, rate);
		a.setKey(k, false);
		run(a, ph, 0.3, rate);
	};
	auto stopped = [&] {
		ph.playing = false;
		run(a, ph, 0.5, rate);
	};
	auto playFrom = [&](double ppq, int bars) { // the timeline from the top; stops after
		const int from = int(std::lround(ppq * 60.0 / ph.bpm * rate));
		auto x = runFrom(a, ph, ppq, from + bars * bar, rate, 512);
		stopped();
		return std::pair<juce::AudioBuffer<float>, int>{std::move(x), from};
	};
	auto stopIn7 = [&] { // Play from the top, Stop in the 7th 16th
		runFrom(a, ph, 0, int(6.5 * sixteenth), rate, 512);
		stopped();
	};
	// the bar of x from `from` against ref from refFrom + k 16ths: the best k, its correlation and lag
	auto where = [&](const juce::AudioBuffer<float> &ref, int refFrom, const juce::AudioBuffer<float> &x, int from) {
		int best = 0;
		double bestC = -1, bestLate = 0;
		for (int k = -16; k <= 16; ++k) {
			const int at = refFrom + k * sixteenth;
			if (at < 0 || at + bar > ref.getNumSamples())
				continue;
			juce::AudioBuffer<float> seg(2, bar);
			seg.copyFrom(0, 0, ref, 0, at, bar);
			const auto [late, c] = barLag(seg, x, from, bar, rate);
			if (c > bestC) {
				bestC = c;
				best = k;
				bestLate = late;
			}
		}
		return std::tuple<int, double, double>{best, bestC, bestLate};
	};
	char line[240];
	// ---- pattern play, pattern 1
	press(Key::Pattern1);
	press(Key::Step1);
	const auto refP = playFrom(0, 3).first;
	auto pattern = [&](const char *what, double ppq, bool start) {
		stopIn7();
		if (start)
			press(Key::Start);
		const auto [x, from] = playFrom(ppq, 1);
		const int host16 = int(std::lround(ppq * 4)) % 16;
		const auto [k, c, late] = where(refP, bar + host16 * sixteenth, x, from);
		const int step = ((host16 + k) % 16 + 16) % 16 + 1;
		std::snprintf(line, sizeof line, "pattern play: stopped in step 7, %sPlay from beat %.2f (the bar's 16th %d): the 909 on its step %d there, %+.1f ms (correlation %.2f)",
		              start ? "START pressed, " : "", ppq + 1, host16 + 1, step, late * 1000, c);
		std::printf("  %s\n", line);
		(void)what;
		return std::pair<int, double>{step, late};
	};
	pattern("top", 0, false);
	pattern("bar 2", 4, false);
	pattern("bar 2 beat 2", 5, false);
	pattern("bar 2, START", 4, true);
	pattern("bar 2 beat 2, START", 5, true);
	pattern("bar 3 + 3 16ths, START", 8.75, true);
	{ // START, Play, Stop mid-pattern, Play again without START
		stopIn7();
		press(Key::Start);
		runFrom(a, ph, 4, int(4 * 60.0 / ph.bpm * rate) + int(6.5 * sixteenth), rate, 512);
		stopped();
		const auto [x, from] = playFrom(8, 1);
		const auto [k, c, late] = where(refP, bar, x, from);
		std::snprintf(line, sizeof line, "pattern play: START, Play from bar 2, Stop in step 7, Play from bar 3 (no START): the 909 on its step %d, %+.1f ms (correlation %.2f)",
		              (k % 16 + 16) % 16 + 1, late * 1000, c);
		std::printf("  %s\n", line);
	}
	// ---- track play, track 1
	press(Key::Track1);
	const auto refT = playFrom(0, 6).first;
	auto track = [&](double ppq, bool start) {
		stopIn7();
		if (start)
			press(Key::Start);
		const auto [x, from] = playFrom(ppq, 1);
		const auto [k, c, late] = where(refT, from, x, from);
		std::snprintf(line, sizeof line, "track play: stopped in measure 1 step 7, %sPlay from beat %.2f: the 909 %+d 16ths from the host's place, %+.1f ms (correlation %.2f)",
		              start ? "START pressed, " : "", ppq + 1, k, late * 1000, c);
		std::printf("  %s\n", line);
	};
	track(0, false);
	track(4, false);
	track(8, false);
	track(5, false);
	track(9.5, false);
	track(8, true);
	(void)sixteenthMs;
}

// SYNC in pattern play: Play after a Stop anywhere in a step, from a bar, from a beat inside one and
// past measure 1024 (more than a Song Position holds), starts the pattern at its step 1 on the host's
// bar line, there or the next, in time.
void patternStarts(const Roms &r, double rate)
{
	using Key = TR909Processor::Key;
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	a.setPlayHead(&ph);
	a.prepareToPlay(rate, 512);
	run(a, ph, 1.0, rate);
	set(a, "sync", 1.0f);
	run(a, ph, 1.0, rate);
	for (const Key k : {Key::Pattern1, Key::Step1}) {
		a.setKey(k, true);
		run(a, ph, 0.06, rate);
		a.setKey(k, false);
		run(a, ph, 0.3, rate);
	}
	const int bar = int(std::lround(4 * 60.0 / ph.bpm * rate));
	auto play = [&](double ppq, double sixteenths) {
		ph.playing = true;
		ph.ppq = ppq;
		auto x = run(a, ph, sixteenths * 60.0 / ph.bpm / 4, rate);
		ph.playing = false;
		run(a, ph, 0.5, rate);
		return x;
	};
	const auto ref = play(0, 17);
	const double from[] = {16, 16, 9, 4096, 4800};
	int ok = 0, n = 0;
	double worst = 0, least = 1;
	for (int k = 0; k < 15; ++k, ++n) {
		play(0, 5.3 + 1.37 * k);
		const double at = from[k % 5], wait = std::ceil(at / 4) * 4 - at; // quarters to the bar line
		const auto [late, c] = barLag(ref, play(at, 17 + 4 * wait), int(std::lround(wait * bar / 4)), bar, rate);
		ok += std::abs(late) < 0.004 && c > 0.8 ? 1 : 0;
		worst = std::max(worst, std::abs(late));
		least = std::min(least, c);
	}
	char line[200];
	std::snprintf(line, sizeof line, "SYNC, pattern play: %d of %d starts after a stop mid-step play step 1 on the host's bar line (worst %.1f ms, correlation at least %.2f)", ok, n, worst * 1000, least);
	check(ok == n, line);
}

// Tools: how long the firmware's locate (1A6E, from the main loop at 0512 back to 053D) takes for
// a song position in each measure of track 1 (65 measures), with a long gap before the continue.
void locateProbe(const Roms &r, double rate)
{
	using Key = TR909Processor::Key;
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	a.setPlayHead(&ph);
	a.prepareToPlay(rate, 128);
	run(a, ph, 1.0, rate, nullptr, false, nullptr, 128);
	set(a, "sync", 1.0f);
	run(a, ph, 1.0, rate, nullptr, false, nullptr, 128);
	a.setKey(Key::Track1, true);
	run(a, ph, 0.06, rate, nullptr, false, nullptr, 128);
	a.setKey(Key::Track1, false);
	run(a, ph, 0.3, rate, nullptr, false, nullptr, 128);
	auto &m = a.machineForTools();
	uint64_t enter = 0, took = 0;
	m.setTrace([&](uint16_t pc) {
		if (pc == 0x1A6E)
			enter = m.statesNow();
		else if (pc == 0x053D && enter != 0) {
			took = m.statesNow() - enter;
			enter = 0;
		}
	});
	for (const int measure : {1, 2, 4, 8, 16, 32, 48, 64}) {
		took = 0;
		ph.playing = true;
		ph.ppq = ((measure - 1) * 16 + 3) / 4.0;
		run(a, ph, 0.1, rate, nullptr, false, nullptr, 128);
		ph.playing = false;
		run(a, ph, 0.3, rate, nullptr, false, nullptr, 128);
		std::printf("measure %2d: locate %.2f ms, then at measure %d\n", measure, double(took) / tr909::Machine::kStateHz * 1000,
		            (m.ram()[0xfe6] | m.ram()[0xfe7] << 8) - 0x2c00 + 1);
	}
	m.setTrace({});
}

// SYNC in track play: Stop somewhere, Play from somewhere else, many times. Where the firmware is
// (the measure's address FE6/FE7 and VV:61, the steps left in the measure; track 1 of the factory
// set is 16-step measures of 16ths) against the host's 16th, a 16th or so after each Play. Returns
// the number of starts that didn't follow the host.
int trackPlay(const Roms &r, double rate, int block, bool verbose, int reps = 3)
{
	using Key = TR909Processor::Key;
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	a.setPlayHead(&ph);
	a.prepareToPlay(rate, block);
	run(a, ph, 1.0, rate, nullptr, false, nullptr, block);
	set(a, "sync", 1.0f);
	run(a, ph, 1.0, rate, nullptr, false, nullptr, block);
	a.setKey(Key::Track1, true);
	run(a, ph, 0.06, rate, nullptr, false, nullptr, block);
	a.setKey(Key::Track1, false);
	run(a, ph, 0.3, rate, nullptr, false, nullptr, block);
	auto &m = a.machineForTools();
	// the track as the firmware counts a song position: each measure its pattern's last step in 16ths
	// (track 1 of the factory set: 16 each, its 32nd measures too); the 16th the firmware is on
	auto steps = [&](int measure) {
		const uint8_t b = m.ram()[size_t(0xc00 + measure)];
		return (m.ram()[size_t(0xf80 + 8 * (b >> 4) + 2 * ((b >> 2) & 3))] & 15) + 1;
	};
	auto where = [&] {
		const int measure = (m.ram()[0xfe6] | m.ram()[0xfe7] << 8) - 0x2c00;
		int c = 0;
		for (int k = 0; k < measure; ++k)
			c += steps(k);
		return c + steps(measure) - 1 - m.iram(0x61);
	};
	// plays from ppq for at least `sixteenths`, stopping the reading where the host is in the middle
	// of a step; the firmware's step less the host's, in clocks
	auto playFor = [&](double ppq, double sixteenths) {
		ph.playing = true;
		ph.ppq = ppq;
		for (;;) {
			run(a, ph, block / rate, rate, nullptr, false, nullptr, block);
			const double host16 = ph.ppq * 4, played = host16 - ppq * 4, frac = host16 - std::floor(host16);
			if ((played >= sixteenths && frac > 0.3 && frac < 0.8) || played > sixteenths + 16)
				break;
		}
		return where() - int(std::floor(ph.ppq * 4));
	};
	auto stopFor = [&](double seconds) {
		ph.playing = false;
		run(a, ph, seconds, rate, nullptr, false, nullptr, block);
	};
	// the firmware's steps at a start, by PC: F2's second data byte (16FE) and whether the position
	// was kept (1712), FB taken (17CD) or not (17CC), the main loop's look for a position (050F) and
	// the locate (1A6E), the start/continue handling (1359) and its continue (13B7) or start (13BC) path
	std::vector<std::pair<uint64_t, uint16_t>> trace;
	static const std::set<uint16_t> watched = {0x16FE, 0x1712, 0x17CD, 0x17CC, 0x1A6E, 0x1359, 0x13B7, 0x13BC, 0x050F, 0x17E4, 0x17C5,
	                                           0x053D, 0x0614, 0x0683, 0x06DC};
	bool tracing = false;
	int flags63 = -1, flags64 = -1;
	uint16_t prevPc = 0;
	std::vector<uint16_t> callers13B7; // the PC before each 1359 that went on to the continue
	uint16_t caller1359 = 0;
	m.setTrace([&](uint16_t pc) {
		const uint16_t before = prevPc;
		prevPc = pc;
		if (tracing && pc == 0x1359)
			caller1359 = before;
		if (tracing && pc == 0x13B7)
			callers13B7.push_back(caller1359);
		if (tracing && watched.count(pc) != 0) {
			if (pc == 0x16FE) {
				flags63 = m.iram(0x63);
				flags64 = m.iram(0x64);
			}
			if ((pc == 0x050F || pc == 0x053D || pc == 0x0614 || pc == 0x0683 || pc == 0x06DC) && !trace.empty() && trace.back().second == pc)
				return; // (a loop's every pass: the first of a run only)
			trace.push_back({m.statesNow(), pc});
		}
	});
	int misses = 0, tries = 0;
	uint32_t seed = 12345;
	auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / double(1 << 24); };
	const double stops[] = {3.5, 6.5, 10.25, 17.5, 22.75, 33.5};
	// (the far ones in measures of 16ths: 33, 61, 65; a song position inside one of the factory
	// track's 32nd measures lands elsewhere in it, the firmware's own sum)
	const double starts[] = {4, 5, 8, 9.75, 12, 4.25, 6.5, 13, 2, 0.5, 16, 20.25, 129.25, 241.25, 256.75};
	for (const double st : stops)
		for (const double p : starts)
			for (int rep = 0; rep < reps; ++rep) {
				playFor(0, st); // from the top, stopped about there
				stopFor(0.2 + 0.3 * rnd());
				trace.clear();
				callers13B7.clear();
				tracing = true;
				const int off = playFor(p, 1.5);
				tracing = false;
				stopFor(0.2 + 0.3 * rnd());
				++tries;
				if (off != 0) {
					++misses;
					if (verbose) {
						std::printf("    miss: stopped near 16th %.2f, Play from beat %.2f (16th %.0f): the 909 %+d 16ths (VV:63 %02x VV:64 %02x at F2)\n", st, p + 1, p * 4, off, flags63, flags64);
						const uint64_t t0 = trace.empty() ? 0 : trace.front().first;
						std::printf("     ");
						for (const auto &[t, pc] : trace)
							if (pc != 0x1359)
								std::printf(" %04X@%.2f", pc, double(t - t0) / tr909::Machine::kStateHz * 1000);
						std::printf("  continue taken via");
						for (const uint16_t c : callers13B7)
							std::printf(" %04X", c);
						std::printf("\n");
					}
				}
			}
	std::printf("  track play, %.0f Hz, %d-sample blocks: %d of %d starts off the host's 16th\n", rate, block, misses, tries);
	return misses;
}

// Track play with the host looping bars 3-4 (the loop points told): a 16th and a half into each pass the
// firmware is where the host is. (The song position at the wrap was ignored, the stop before it not
// finished, and the track played on.)
void trackLoop(const Roms &r, double rate)
{
	using Key = TR909Processor::Key;
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	a.setPlayHead(&ph);
	a.prepareToPlay(rate, 512);
	run(a, ph, 1.0, rate);
	set(a, "sync", 1.0f);
	run(a, ph, 1.0, rate);
	a.setKey(Key::Track1, true);
	run(a, ph, 0.06, rate);
	a.setKey(Key::Track1, false);
	run(a, ph, 0.3, rate);
	auto &m = a.machineForTools();
	ph.looping = true;
	ph.loopStart = 8;
	ph.loopEnd = 16;
	ph.playing = true;
	ph.ppq = 8;
	const double beat = 60.0 / ph.bpm;
	run(a, ph, 0.375 * beat, rate); // into the first pass
	for (int pass = 0; pass < 4; ++pass) {
		const int measure = (m.ram()[0xfe6] | m.ram()[0xfe7] << 8) - 0x2c00 + 1, step = 16 - m.iram(0x61);
		const int hostMeasure = int(ph.ppq / 4) + 1, hostStep = int(std::fmod(ph.ppq, 4.0) * 4) + 1;
		char line[200];
		std::snprintf(line, sizeof line, "track play, bars 3-4 looped, pass %d: the 909 in measure %d step %d (the host's: measure %d step %d)", pass + 1, measure, step,
		              hostMeasure, hostStep);
		check(measure == hostMeasure && step == hostStep, line);
		run(a, ph, 8 * beat, rate);
	}
	ph.playing = ph.looping = false;
	run(a, ph, 0.3, rate);
}

// Track play, a jump to the top while the 909 still finds its place, then one back: it plays from there. (It played
// on from where it was: the song position was taken for the one still under way.)
void trackJumps(const Roms &r, double rate)
{
	using Key = TR909Processor::Key;
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	a.setPlayHead(&ph);
	a.prepareToPlay(rate, 128);
	const auto go = [&](double seconds) { run(a, ph, seconds, rate, nullptr, false, nullptr, 128); };
	go(1.0);
	set(a, "sync", 1.0f);
	go(1.0);
	a.setKey(Key::Track1, true);
	go(0.06);
	a.setKey(Key::Track1, false);
	go(0.3);
	auto &m = a.machineForTools();
	const double beat = 60.0 / ph.bpm;
	ph.playing = true;
	ph.ppq = 32;
	go(128 / rate); // the song position goes out
	ph.ppq = 0;
	go(5.5 * beat);
	const int top = (m.ram()[0xfe6] | m.ram()[0xfe7] << 8) - 0x2c00 + 1;
	ph.ppq = 32;
	go(0.375 * beat);
	const int measure = (m.ram()[0xfe6] | m.ram()[0xfe7] << 8) - 0x2c00 + 1, step = 16 - m.iram(0x61);
	char line[200];
	std::snprintf(line, sizeof line, "track play, a jump to the top as it starts at bar 9 (at bar 2 it is in measure %d), then back to bar 9: in measure %d step %d", top, measure, step);
	check(top == 2 && measure == 9 && step == 2, line);
	ph.playing = false;
	go(0.3);
}

// Track play, a session saved as it played and opened with the DAW stopped, then Play from another bar: the track plays from
// there. (With no clock after the stop it gets as it loads, the firmware takes no song position: it played on from where it was.)
void trackLoaded(const Roms &r, double rate)
{
	using Key = TR909Processor::Key;
	juce::MemoryBlock session;
	{
		TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
		FakePlayHead ph;
		a.setPlayHead(&ph);
		a.prepareToPlay(rate, 512);
		const auto go = [&](double seconds) { run(a, ph, seconds, rate); };
		go(1.0);
		set(a, "sync", 1.0f);
		go(1.0);
		a.setKey(Key::Track1, true);
		go(0.06);
		a.setKey(Key::Track1, false);
		go(0.3);
		ph.playing = true;
		ph.ppq = 0;
		go(5.4 * 60.0 / ph.bpm);
		a.getStateInformation(session);
	}
	TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	b.setPlayHead(&ph);
	b.prepareToPlay(rate, 512);
	b.setStateInformation(session.getData(), int(session.getSize()));
	run(b, ph, 1.0, rate);
	auto &m = b.machineForTools();
	const auto measure = [&] { return (m.ram()[0xfe6] | m.ram()[0xfe7] << 8) - 0x2c00 + 1; };
	const int saved = measure();
	ph.playing = true;
	ph.ppq = 32;
	run(b, ph, 0.375 * 60.0 / ph.bpm, rate);
	char line[200];
	std::snprintf(line, sizeof line, "track play, a session saved as it played (in measure %d), then Play from bar 9: in measure %d step %d", saved, measure(), 16 - m.iram(0x61));
	check(saved == 2 && measure() == 9 && 16 - m.iram(0x61) == 2, line);
	ph.playing = false;
	run(b, ph, 0.3, rate);
}

// Track play, the DAW jumping back just after a MIDI clock (or a loop's end first seen in the block it is in): it goes
// there. (Up to 0.38 of a clock after one, 8 ms at 120 BPM, it played on from where it was: the firmware hadn't
// finished the stop, and ignored the song position.)
void trackLate(const Roms &r, double rate)
{
	using Key = TR909Processor::Key;
	int tries = 0;
	std::string wrong;
	for (const double bpm : {70.0, 120.0, 200.0})
		for (const double after : {0.02, 0.2, 0.35, 0.6}) { // clocks after a step
			TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
			FakePlayHead ph;
			ph.bpm = bpm;
			a.setPlayHead(&ph);
			a.prepareToPlay(rate, 32);
			const auto go = [&](double seconds) { run(a, ph, seconds, rate, nullptr, false, nullptr, 32); };
			go(1.0);
			set(a, "sync", 1.0f);
			go(1.0);
			a.setKey(Key::Track1, true);
			go(0.06);
			a.setKey(Key::Track1, false);
			go(0.3);
			ph.playing = true;
			ph.ppq = 8;
			while (ph.ppq < 13 + after / 24)
				go(32 / rate);
			ph.ppq = 8 + after / 24;
			go(0.375 * 60 / bpm);
			auto &m = a.machineForTools();
			const int measure = (m.ram()[0xfe6] | m.ram()[0xfe7] << 8) - 0x2c00 + 1, step = 16 - m.iram(0x61);
			++tries;
			if (measure != 3 || step != 2) {
				char s[100];
				std::snprintf(s, sizeof s, "; %.0f BPM, %.2f clocks after a step: in measure %d step %d", bpm, after, measure, step);
				wrong += s;
			}
		}
	check(wrong.empty(), ("track play, " + std::to_string(tries) + " jumps to bar 3 just after a step: in measure 3 step 2" + wrong).c_str());
}

// Track play from past the track's end (track 1 has 65 measures): nothing plays there, and the next Play
// from the top is as the first was. (A start past the end left every later one playing a step and stopping.)
void trackPastEnd(const Roms &r, double rate)
{
	using Key = TR909Processor::Key;
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	a.setPlayHead(&ph);
	a.prepareToPlay(rate, 512);
	run(a, ph, 1.0, rate);
	set(a, "sync", 1.0f);
	run(a, ph, 1.0, rate);
	a.setKey(Key::Track1, true);
	run(a, ph, 0.06, rate);
	a.setKey(Key::Track1, false);
	run(a, ph, 0.3, rate);
	const int bar = int(std::lround(4 * 60.0 / ph.bpm * rate));
	auto play = [&](double ppq) {
		ph.playing = true;
		ph.ppq = ppq;
		auto x = run(a, ph, 1.1 * bar / rate, rate);
		ph.playing = false;
		run(a, ph, 0.7, rate);
		return x;
	};
	const auto ref = play(0), past = play(4 * 99);
	for (const char *when : {"after a Play past the track's end", "and the one after that"}) {
		const auto [late, c] = barLag(ref, play(0), 0, bar, rate);
		char line[200];
		std::snprintf(line, sizeof line, "track play, %s: the first bar plays as before (%+.1f ms, correlation %.3f)", when, late * 1000, c);
		check(std::abs(late) <= 0.004 && c > 0.8, line);
	}
	check(rms(past, 0, bar / 8, bar) < 0.1 * rms(ref, 0, bar / 8, bar), "track play from past the track's end: nothing plays");
}

// SYNC with the host's system exclusive at Play (forum t/67): Logic and GarageBand send an
// instrument a master fine tuning (F0 7F 00 04 03) and a MIDI tuning dump (F0 7E 7F 08 01, 408
// bytes) in the first block as the transport starts, GarageBand's 343 samples before the top (its
// pre-roll for the 909's latency). At MIDI's 0.32 ms a byte they held the start and the first
// clocks back about 130 ms: the first steps late, then a catch-up. Pattern 1 from the top plays as
// without them, its first step in time.
void syncSysEx(const Roms &r, double rate)
{
	auto synced = [&](TR909Processor &p, FakePlayHead &ph) {
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		run(p, ph, 1.0, rate);
		set(p, "sync", 1.0f);
		run(p, ph, 1.0, rate);
	};
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	synced(a, ph);
	const int bar = int(std::lround(4 * 60.0 / ph.bpm * rate)), latency = a.getLatencySamples();
	const double preroll = -343.0 / 44100 * ph.bpm / 60.0;
	const auto ref = runFrom(a, ph, preroll, bar, rate, 128);
	juce::MidiBuffer tuning;
	const uint8_t fine[] = {0xf0, 0x7f, 0x00, 0x04, 0x03, 0x00, 0x40, 0xf7};
	tuning.addEvent(fine, int(sizeof fine), 0);
	std::vector<uint8_t> dump = {0xf0, 0x7e, 0x7f, 0x08, 0x01, 0x00};
	for (const char c : std::string("Logic Tuning    "))
		dump.push_back(uint8_t(c));
	for (int k = 0; k < 128; ++k)
		dump.insert(dump.end(), {uint8_t(k), 0, 0});
	dump.insert(dump.end(), {0x37, 0xf7});
	tuning.addEvent(dump.data(), int(dump.size()), 0);
	TR909Processor q(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead pq;
	synced(q, pq);
	const auto x = runFrom(q, pq, preroll, bar, rate, 128, &tuning);
	const auto [late, corr] = barLag(ref, x, 0, bar, rate);
	const double first = rms(x, 0, latency, int(0.02 * rate)), firstRef = rms(ref, 0, latency, int(0.02 * rate));
	char line[200];
	std::snprintf(line, sizeof line, "sync sysex: the host's tuning dump at Play leaves the first step in time (%.2f of its level, %+.1f ms, correlation %.3f)",
	              first / std::max(1e-9, firstRef), late * 1000, corr);
	check(firstRef > 1e-2 && first > 0.5 * firstRef && std::abs(late) <= 0.003 && corr > 0.8, line);
}

// SYNC with the host looping (forum t/40: the 909 stopped at the loop's end and stayed silent):
// each pass of a one-bar loop plays pattern 1 as the first did, in time; so does a bar after a
// click back on the timeline while playing, and the first bar after a pre-roll. reportLoop: the
// host tells its loop points (the wrap is placed inside the block) or not (the jump is seen at
// the next block, up to a block late).
void hostLoop(const Roms &r, double rate, bool reportLoop, bool split = false, double bpm = 120)
{
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	FakePlayHead ph;
	ph.bpm = bpm;
	ph.splitAtLoop = split;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 1.0, rate);
	set(p, "sync", 1.0f);
	run(p, ph, 1.0, rate);
	const int bar = int(std::lround(4 * 60.0 / ph.bpm * rate));
	// within the firmware's panel scan (2.1-2.3 ms, where it places each step's triggers) and the
	// MIDI bytes; without the loop points told, up to a block late and the stop's gap too
	const double tol = 0.003 + (reportLoop ? 0.0 : 512 / rate + 0.004);
	char how[96];
	std::snprintf(how, sizeof how, "%s%s, %.0f BPM", reportLoop ? "loop points told" : "loop points not told",
	              split ? ", blocks split at the loop" : "", bpm);
	auto same = [&](const juce::AudioBuffer<float> &ref, const juce::AudioBuffer<float> &x, int from, const char *what) {
		// the stretch of x from `from` against the reference's first bar, both in one buffer
		juce::AudioBuffer<float> both(2, 2 * bar + int(0.1 * rate));
		both.clear();
		both.copyFrom(0, 0, ref, 0, 0, bar);
		both.copyFrom(0, bar + int(0.05 * rate), x, 0, from, std::min(bar, x.getNumSamples() - from));
		const auto [late, corr] = lag(both, 0, bar + int(0.05 * rate), bar - int(0.05 * rate), 0.03, rate);
		char line[200];
		std::snprintf(line, sizeof line, "sync (%s): %s (%+.1f ms, correlation %.3f)", how, what, late * 1000, corr);
		check(std::abs(late) <= tol && corr > 0.8, line);
	};

	ph.playing = true;
	ph.ppq = 0;
	ph.looping = true;
	ph.reportLoop = reportLoop;
	ph.loopStart = 0;
	ph.loopEnd = 4;
	const auto loop = run(p, ph, 4.0 * bar / rate, rate);
	{
		char line[160];
		std::snprintf(line, sizeof line, "sync (%s): the host's transport plays pattern 1", how);
		check(rms(loop, 0, 0, bar) > 1e-3, line);
	}
	same(loop, loop, bar, "the second pass of a one-bar loop as the first");
	same(loop, loop, 3 * bar, "the fourth pass as the first");

	// stopped, then a click back to the top while playing (no loop)
	ph.playing = false;
	ph.looping = false;
	run(p, ph, 0.5, rate);
	ph.playing = true;
	ph.ppq = 0;
	run(p, ph, 1.5, rate);
	ph.ppq = 0;
	same(loop, run(p, ph, double(bar) / rate, rate), 0, "a bar after a click back to the top while playing");

	// a start from a pre-roll: the first bar from the top in time
	ph.playing = false;
	run(p, ph, 0.5, rate);
	ph.playing = true;
	ph.ppq = -1;
	const int pre = int(std::lround(60.0 / ph.bpm * rate));
	same(loop, run(p, ph, double(pre + bar) / rate, rate), pre, "the first bar after a beat of pre-roll");
}

// Each hit's start on channel `ch` against the grid line it belongs to (every `period` s from
// `from` s), less `latency` samples (what the host takes off): in the window from 3 ms before the
// line to 12 ms after, where the level (abs, 0.25 ms average) first rises a tenth of the way from
// the tail before it (the highest level in the 15 ms before the window: a BD rings at 50 Hz or
// so) to the window's peak. Lines without a new hit (12 dB over that tail) are skipped.
std::vector<double> hitLags(const juce::AudioBuffer<float> &b, int ch, double rate, double from, double period, int latency)
{
	const int w = std::max(1, int(0.00025 * rate));
	auto level = [&](int i) {
		double s = 0;
		for (int j = std::max(0, i - w + 1); j <= i; ++j)
			s += std::abs(b.getSample(ch, j));
		return s / w;
	};
	std::vector<double> lags;
	for (int k = 0;; ++k) {
		const double line = from + k * period;
		const int a = int(std::lround((line - 0.003) * rate)) + latency, e = a + int(0.015 * rate);
		if (e >= b.getNumSamples())
			break;
		const int tailFrom = a - int(0.015 * rate);
		if (tailFrom < w)
			continue;
		double before = 0;
		for (int i = tailFrom; i < a; ++i)
			before = std::max(before, level(i));
		double peak = before;
		for (int i = a; i < e; ++i)
			peak = std::max(peak, level(i));
		if (peak < 1e-3 || peak < 4 * before)
			continue;
		for (int i = a; i < e; ++i)
			if (level(i) > before + 0.1 * (peak - before)) {
				lags.push_back((i - latency) / rate - line);
				break;
			}
	}
	return lags;
}

// The reported latency is the firmware's lag behind the host's grid in SYNC: the factory pattern's
// BD (at its MULTI OUT) starts that long after the grid on average, each step within the panel
// scan of that, where voice mode's (no firmware: the note's BD at once) starts after its note; a
// MIDI note's BD through the firmware starts there too on average (the firmware takes notes at
// its scan; the plugin holds them back by the rest), so with the latency taken off all three sit
// on the grid.
void syncLatency(const Roms &r, double rate)
{
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	allJacks(p);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 3.0, rate); // past the power-on mute
	set(p, "sync", 1.0f);
	run(p, ph, 1.0, rate);
	const int latency = p.getLatencySamples(), bd = 2 + int(tr909::Voice::BD);
	const double sixteenth = 60.0 / ph.bpm / 4;
	ph.playing = true;
	ph.ppq = 0;
	const auto played = run(p, ph, 8 * 4 * 60.0 / ph.bpm, rate, nullptr, true);
	ph.playing = false;
	run(p, ph, 1.0, rate);
	auto steps = hitLags(played, bd, rate, 0, sixteenth, latency);
	juce::MidiBuffer notes;
	for (int k = 0; k < 16; ++k)
		notes.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(100)),
		               int(std::lround((0.1 + k * 0.25) * rate)));
	const auto byMidi = run(p, ph, 4.5, rate, &notes, true);
	const auto midiLags = hitLags(byMidi, bd, rate, 0.1, 0.25, latency);
	// the voice alone: voice mode (no firmware) plays a note's BD at once, after the latency
	TR909Processor bare(nullptr, &r.hh, &r.cr, &r.rd);
	allJacks(bare);
	FakePlayHead stopped;
	bare.setPlayHead(&stopped);
	bare.prepareToPlay(rate, 512);
	run(bare, stopped, 3.0, rate);
	const auto voiceLags = hitLags(run(bare, stopped, 4.5, rate, &notes, true), bd, rate, 0.1, 0.25, bare.getLatencySamples());
	auto stats = [](const std::vector<double> &v) {
		double lo = 1, hi = -1, s = 0;
		for (double x : v) {
			lo = std::min(lo, x);
			hi = std::max(hi, x);
			s += x;
		}
		return std::array<double, 3>{v.empty() ? 0 : s / double(v.size()), lo, hi};
	};
	const auto st = stats(steps), mi = stats(midiLags), vo = stats(voiceLags);
	std::printf("      latency %d samples (%.2f ms); less that, the pattern's BD starts %.2f ms after the grid on average (%.2f to %.2f, %zu "
	            "hits), MIDI's %.2f (%.2f to %.2f), voice mode's %.2f\n",
	            latency, latency * 1000 / rate, st[0] * 1000, st[1] * 1000, st[2] * 1000, steps.size(), mi[0] * 1000, mi[1] * 1000,
	            mi[2] * 1000, vo[0] * 1000);
	check(steps.size() >= 16 && voiceLags.size() == 16 && std::abs(st[0] - vo[0]) < 0.0005,
	      "sync latency: with it taken off, the sequencer's BD starts where voice mode's does (on its note), on average");
	check(st[1] - vo[0] > -0.0015 && st[2] - vo[0] < 0.0015, "sync latency: each step within 1.5 ms of that");
	check(midiLags.size() == 16 && std::abs(mi[0] - vo[0]) < 0.0005, "sync latency: and MIDI's BD, through the firmware, there too on average");
}

// The factory patterns (from the v1.0 ROM's loader): a new instance holds them, START plays
// pattern 1, the sequencer's run state follows, and STOP/CONT stops it.
void factory(const Roms &r, const juce::File &dir, double rate)
{
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
	check(p.hasFactoryPatterns(), "factory: the v1.0 ROM's loader makes the factory memory");
	TR909Processor blank(&r.fw, &r.hh, &r.cr, &r.rd);
	check(p.ram() != blank.ram(), "factory: a new instance holds it");
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 1.0, rate);
	p.setKey(TR909Processor::Key::Start, true);
	run(p, ph, 0.05, rate);
	p.setKey(TR909Processor::Key::Start, false);
	juce::MidiBuffer sent;
	const auto out = run(p, ph, 4.0, rate, nullptr, false, &sent);
	check(p.snapshot().running && rms(out, 0, 0, out.getNumSamples()) > 1e-3, "factory: START plays pattern 1, and the 909 says it runs");
	// MIDI OUT: the internal voices are never sent (docs/firmware.md, "Out"), and the clock and
	// START stay in the plugin
	check(sent.getNumEvents() == 0, "factory: MIDI OUT sends nothing for the internal voices, nor the clock");
	save(dir, "factory.wav", out, rate);
	p.setKey(TR909Processor::Key::StopCont, true);
	run(p, ph, 0.05, rate);
	p.setKey(TR909Processor::Key::StopCont, false);
	run(p, ph, 0.2, rate);
	check(!p.snapshot().running, "factory: STOP/CONT stops it");
}

// The standalone app has no transport: no SYNC pill, a session's SYNC (the firmware in MIDI sync)
// goes off as it loads and the firmware back to INT. TEMPO MODE then stays as the player sets it,
// and MIDI from a MIDI input runs the 909 in MIDI sync. In a DAW, SYNC is as it was.
void standaloneSync(const Roms &r, double rate)
{
	FakePlayHead ph;
	juce::MemoryBlock synced, syncPlaying; // saved in a DAW with SYNC on, stopped and playing
	{
		TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
		a.setPlayHead(&ph);
		a.prepareToPlay(rate, 512);
		run(a, ph, 1.0, rate);
		set(a, "sync", 1.0f);
		run(a, ph, 1.0, rate);
		a.getStateInformation(synced);
		check(a.snapshot().syncMode == 1, "standalone: a DAW's session with SYNC on, the firmware in MIDI sync");
		ph.playing = true;
		run(a, ph, 1.0, rate);
		a.getStateInformation(syncPlaying);
		ph.playing = false;
		ph.ppq = 0;
	}
	{ // and one saved playing on its own clock, SYNC on and waiting for its stop
		TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
		a.setPlayHead(&ph);
		a.prepareToPlay(rate, 512);
		run(a, ph, 1.0, rate);
		a.setKey(TR909Processor::Key::Start, true);
		run(a, ph, 0.06, rate);
		a.setKey(TR909Processor::Key::Start, false);
		run(a, ph, 0.5, rate);
		set(a, "sync", 1.0f);
		run(a, ph, 0.5, rate);
		const bool was = a.snapshot().running && a.snapshot().syncMode == 0;
		juce::MemoryBlock own;
		a.getStateInformation(own);
		for (const int block : {512, 4096}) { // (4096 samples are longer than the STOP key is held)
			TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
			b.setPlayHead(&ph);
			b.prepareToPlay(rate, block);
			b.setStateInformation(own.getData(), int(own.getSize()));
			run(b, ph, 2.0, rate, nullptr, false, nullptr, block);
			const bool stopped = !b.snapshot().running && b.snapshot().syncMode == 1;
			ph.playing = true;
			run(b, ph, 1.0, rate, nullptr, false, nullptr, block);
			const bool plays = b.snapshot().running;
			ph.playing = false;
			ph.ppq = 0;
			run(b, ph, 0.5, rate, nullptr, false, nullptr, block);
			check(was && stopped && plays && !b.snapshot().running,
			      block == 512 ? "a session saved playing on its own clock with SYNC on stops as it loads, then plays and stops with the host" : "in blocks of 4096 samples too");
		}
		for (const auto &[first, then] : {std::pair{0, 4096}, {1, 4096}, {2800, 64}}) { // its STOP is held for 60 ms of sound, whatever the blocks
			TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
			b.setPlayHead(&ph);
			b.prepareToPlay(rate, 4096);
			b.setStateInformation(own.getData(), int(own.getSize()));
			int held = 0;
			for (int at = 0, n = first; at < int(rate); at += n, n = then) {
				juce::AudioBuffer<float> buf(2, n);
				juce::MidiBuffer midi;
				b.processBlock(buf, midi);
				held += b.machineForTools().key(tr909::Machine::Key::StopCont) ? n : 0;
			}
			char what[200];
			std::snprintf(what, sizeof what, "in a block of %d samples and then %d at a time it stops too, the key held for %.0f ms", first, then, held * 1000 / rate);
			check(!b.snapshot().running && held >= int(0.06 * rate) && held <= int(0.06 * rate) + then, what);
		}
	}
	{ // a session loaded while SYNC's macro has a key down: none stays down. And an empty block presses none.
		TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd, {}, &r.v1);
		b.setPlayHead(&ph);
		b.prepareToPlay(rate, 512);
		run(b, ph, 1.0, rate);
		juce::MemoryBlock plain;
		b.getStateInformation(plain);
		const auto down = [&] {
			using Key = tr909::Machine::Key;
			juce::StringArray keys;
			for (const auto &[key, name] : {std::pair{Key::Shift, "SHIFT"}, {Key::TapeSync, "TEMPO MODE"}, {Key::StopCont, "STOP/CONT"}})
				if (b.machineForTools().key(key))
					keys.add(name);
			return keys.joinIntoString(" and ");
		};
		juce::StringArray stay;
		for (const double ms : {0.0, 10.0, 60.0}) {
			set(b, "sync", 1.0f);
			juce::AudioBuffer<float> none(2, 0);
			juce::MidiBuffer midi;
			b.processBlock(none, midi);
			if (ms == 0.0)
				check(down().isEmpty(), "SYNC turned on in an empty block presses no key");
			else
				run(b, ph, ms / 1000, rate);
			b.setStateInformation(plain.getData(), int(plain.getSize()));
			run(b, ph, 0.5, rate);
			if (down().isNotEmpty())
				stay.add(down() + " " + juce::String(ms, 0) + " ms into them");
		}
		// and one the player holds stays down: SYNC's own are up again after 140 ms, its macro done at 290
		set(b, "sync", 1.0f);
		run(b, ph, 0.2, rate);
		b.setKey(tr909::Machine::Key::Shift, true);
		run(b, ph, 0.02, rate);
		const bool held = down() == "SHIFT";
		b.setStateInformation(plain.getData(), int(plain.getSize()));
		run(b, ph, 0.05, rate);
		check(held && down() == "SHIFT", "a session loaded just after them: SHIFT held by the player stays down");
		b.setKey(tr909::Machine::Key::Shift, false);
		run(b, ph, 0.05, rate);
		check(stay.isEmpty(), ("a session loaded while SYNC presses its keys: none stays down" + (stay.isEmpty() ? juce::String() : " (not " + stay.joinIntoString(", ") + ")")).toRawUTF8());
	}
	// as the app: the plugin's type while it runs (put back for the DAW's checks)
	struct AsApp {
		AsApp() { juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone; }
		~AsApp() { juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined; }
	};
	auto make = [&] {
		auto p = std::make_unique<TR909Processor>(&r.fw, &r.hh, &r.cr, &r.rd, lemus::Artwork{}, &r.v1);
		p->setPlayHead(&ph);
		p->prepareToPlay(rate, 512);
		return p;
	};
	auto press = [&](TR909Processor &p, std::initializer_list<std::pair<TR909Processor::Key, bool>> keys) {
		for (const auto &[k, down] : keys) {
			p.setKey(k, down);
			run(p, ph, 0.06, rate);
		}
		run(p, ph, 0.3, rate);
	};
	using K = TR909Processor::Key;
	{
		auto daw = make();
		daw->setStateInformation(synced.getData(), int(synced.getSize()));
		run(*daw, ph, 1.0, rate);
		check(!daw->standalone() && daw->params().getRawParameterValue("sync")->load() > 0.5f && daw->snapshot().syncMode == 1,
		      "in a DAW: the session's SYNC stays on, the firmware in MIDI sync");
	}
	auto asApp = std::make_unique<AsApp>();
	auto app = make();
	app->setStateInformation(synced.getData(), int(synced.getSize()));
	check(app->standalone() && app->params().getRawParameterValue("sync")->load() < 0.5f, "standalone: the session's SYNC goes off as it loads");
	run(*app, ph, 1.5, rate);
	check(app->snapshot().syncMode == 0, "standalone: and the firmware steps back to INT, its own clock");
	{
		auto q = make();
		q->setStateInformation(syncPlaying.getData(), int(syncPlaying.getSize()));
		run(*q, ph, 2.0, rate);
		check(q->snapshot().syncMode == 0 && !q->snapshot().running, "standalone: one saved while the DAW played too, stopped first");
	}
	press(*app, {{K::Shift, true}, {K::TapeSync, true}, {K::TapeSync, false}, {K::Shift, false}});
	run(*app, ph, 1.0, rate);
	check(app->snapshot().syncMode == 1, "standalone: SHIFT + TEMPO MODE to MIDI stays as the player set it");
	// MIDI from a MIDI input (the app hands it on as a DAW does): Start alone waits for the clock, the
	// clock runs pattern 1, Stop stops it
	juce::MidiBuffer start;
	start.addEvent(juce::MidiMessage::midiStart(), 0);
	const auto waiting = run(*app, ph, 1.0, rate, &start);
	const bool waited = rms(waiting, 0, 0, waiting.getNumSamples()) < 1e-4;
	juce::MidiBuffer clocks;
	const double perClock = rate * 60.0 / 120.0 / 24.0;
	for (int c = 0; c < 96; ++c)
		clocks.addEvent(juce::MidiMessage::midiClock(), int(c * perClock));
	const auto played = run(*app, ph, 2.0, rate, &clocks);
	check(waited && app->snapshot().running && rms(played, 0, 0, played.getNumSamples()) > 1e-3,
	      "standalone: in MIDI sync, a Start from a MIDI input waits for its clock, and the clock plays pattern 1");
	juce::MidiBuffer stop;
	stop.addEvent(juce::MidiMessage::midiStop(), 0);
	stop.addEvent(juce::MidiMessage::midiClock(), int(perClock));
	run(*app, ph, 0.5, rate, &stop);
	check(!app->snapshot().running, "standalone: and its Stop stops it");

	// The bar: SYNC first, OFF and PATTERN in the app, OFF, HOST and PATTERN in a DAW, then the other pills, doing what they
	// do. A click on the bar between pills does nothing. Without the program ROM no pattern can play.
	using View = tr909::HardwareView;
	auto click = [](View &v, float x) {
		const juce::Point<float> at(x, View::kPanelHeight + View::kBarHeight / 2.0f);
		const auto now = juce::Time::getCurrentTime();
		const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f,
		                         0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	// how much of the panel (above the bar) a click changed, against the view before it
	auto panelOf = [](View &v) {
		return v.createComponentSnapshot({0, 0, View::kWidth, View::kPanelHeight}, true, 0.25f);
	};
	auto changed = [](const juce::Image &a, const juce::Image &b) {
		int n = 0;
		for (int y = 0; y < a.getHeight(); ++y)
			for (int x = 0; x < a.getWidth(); ++x)
				n += a.getPixelAt(x, y) != b.getPixelAt(x, y);
		return double(n) / (a.getWidth() * a.getHeight());
	};
	constexpr float kLeft = lemus::panel::Bar::kLeft, kGap = lemus::panel::Bar::kGap;
	constexpr float syncX = kLeft + lemus::panel::Bar::kSyncList / 2, rearX = kLeft + lemus::panel::Bar::kSyncList + kGap + lemus::panel::Bar::kRear / 2;
	constexpr float serviceX = rearX + lemus::panel::Bar::kRear / 2 + kGap + lemus::panel::Bar::kService / 2;
	const juce::Point<float> button(syncX, View::kPanelHeight + View::kBarHeight / 2.0f);
	{
		View v(*app);
		v.setBounds(0, 0, View::kWidth, View::kHeight);
		const auto front = panelOf(v);
		const float gap = serviceX + lemus::panel::Bar::kService / 2 + 3; // past SERVICE, in the status line
		click(v, gap);
		const bool still = changed(front, panelOf(v)) == 0 && app->params().getRawParameterValue("sync")->load() < 0.5f;
		click(v, rearX);
		const double rear = changed(front, panelOf(v));
		click(v, rearX);
		const double back = changed(front, panelOf(v));
		click(v, serviceX);
		const double service = changed(front, panelOf(v));
		click(v, serviceX);
		char what[200];
		std::snprintf(what, sizeof what, "standalone: REAR and SERVICE on the bar turn the panel (%.0f %%, %.0f %% of it) and back, SYNC stays off",
		              rear * 100, service * 100);
		check(still && rear > 0.3 && back == 0 && service > 0.3 && app->params().getRawParameterValue("sync")->load() < 0.5f, what);
		const bool to = lemus::test::pickSync(v, button, "PATTERN");
		run(*app, ph, 0.5, rate);
		const bool ready = app->snapshot().syncMode == 1;
		const bool from = lemus::test::pickSync(v, button, "OFF");
		run(*app, ph, 1.0, rate);
		check(to && ready && from && app->snapshot().syncMode == 0, "standalone: SYNC first on the bar goes to PATTERN and back to OFF, the 909 on its own clock again");
		lemus::test::syncListChecks(*app, v, button, {"OFF", "PATTERN"}, check);
	}
	asApp.reset();
	{
		auto daw = make();
		View v(*daw);
		v.setBounds(0, 0, View::kWidth, View::kHeight);
		const auto front = panelOf(v);
		lemus::test::syncListChecks(*daw, v, button, {"OFF", "HOST", "PATTERN"}, check);
		click(v, rearX);
		check(changed(front, panelOf(v)) > 0.3, "in a DAW: REAR is after SYNC on the bar");
		TR909Processor bare(nullptr, &r.hh, &r.cr, &r.rd);
		View w(bare);
		w.setBounds(0, 0, View::kWidth, View::kHeight);
		lemus::test::syncListChecks(bare, w, button, {"OFF", "HOST"}, check); // (without the program ROM no pattern can play)
	}
}

// A damaged session: loaded or refused, and only numbers come out (tests/damaged.h).
void damaged(const Roms &r, double rate)
{
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 0.5, rate);
	const int bad = lemus::test::damagedSessions(p, "board", 1000, [&] {
		const auto out = run(p, ph, 0.02, rate);
		for (int i = 0; i < out.getNumSamples(); ++i)
			if (!std::isfinite(out.getSample(0, i)))
				return false;
		return true;
	}, 400);
	check(bad == 0, "1000 damaged sessions: every block comes back, its sound finite");
}

void state(const Roms &r, double rate)
{
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd);
	set(a, "bd_tune", 0.2f);
	set(a, "tempo", 0.6f);
	auto ram = a.ram();
	ram[0x123] = 0x5a;
	a.setRam(ram);
	juce::MemoryBlock s;
	a.getStateInformation(s);
	TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd);
	b.setStateInformation(s.getData(), int(s.getSize()));
	check(std::abs(b.params().getRawParameterValue("bd_tune")->load() - 0.2f) < 1e-6 && b.ram()[0x123] == 0x5a,
	      "state: parameters and battery RAM round-trip");
	{ // the knobs read their printed 0-10 to two decimals, and typed text sets the rotation it reads as
		// (the parameters are 0..1: typed "5" must not be taken as the top)
		auto roundTrip = [&](const char *id, const char *text, float rotation) {
			auto *param = b.params().getParameter(id);
			const float v = param->getValueForText(text);
			return std::abs(v - rotation) < 1e-4f && param->getText(v, 32) == text;
		};
		check(b.params().getParameter("bd_decay")->getText(0.625f, 32) == "6.25" && roundTrip("bd_decay", "5.00", 0.5f) &&
		          roundTrip("hc_level", "7.50", 0.75f),
		      "state: knobs read and type 0-10 to 0.01");
	}
	a.setCable(tr909::Voice::SD, true);
	a.setCable(tr909::Voice::RD, true);
	a.getStateInformation(s);
	TR909Processor c(&r.fw, &r.hh, &r.cr, &r.rd);
	c.setStateInformation(s.getData(), int(s.getSize()));
	bool same = true;
	for (int v = 0; v < tr909::kVoices; ++v)
		same = same && c.cable(tr909::Voice(v)) == (v == int(tr909::Voice::SD) || v == int(tr909::Voice::RD));
	check(same, "state: the MULTI OUT cables round-trip");
	{ // the board is read between two blocks, not in the middle of one
		std::atomic<bool> read{false};
		std::thread host;
		bool waited = false;
		{
			const juce::ScopedLock block(a.getCallbackLock());
			host = std::thread([&] {
				juce::MemoryBlock s2;
				a.getStateInformation(s2);
				read = true;
			});
			juce::Thread::sleep(200);
			waited = !read;
		}
		host.join();
		check(waited, "state: a session saved while a block runs waits for its end");
	}

	// The whole board (GitHub #4: the 909 came back in track play): pattern play on pattern 3, or
	// track play on track 2, reopens as saved, and so does a MIDI receive channel set on the panel
	// (SHUFFLE/FLAM + step 3 in track play: channel 3, omni off). A session of 0.2.9 and before
	// (RAM only) still loads, booting: track 1, channel 10.
	FakePlayHead ph;
	auto press = [&](TR909Processor &p, TR909Processor::Key k) {
		p.setKey(k, true);
		run(p, ph, 0.06, rate);
		p.setKey(k, false);
		run(p, ph, 0.1, rate);
	};
	auto chord = [&](TR909Processor &p, TR909Processor::Key hold, TR909Processor::Key k) {
		p.setKey(hold, true);
		run(p, ph, 0.04, rate);
		press(p, k);
		p.setKey(hold, false);
		run(p, ph, 0.1, rate);
	};
	// the step, track and pattern LEDs lit at any time over 0.6 s (some blink)
	auto panel = [&](TR909Processor &p) {
		std::vector<bool> on(size_t(tr909::Machine::Led::Pattern3) + 1, false);
		for (int k = 0; k < 30; ++k) {
			run(p, ph, 0.02, rate);
			const auto snap = p.snapshot();
			for (size_t l = 0; l < on.size(); ++l)
				on[l] = on[l] || snap.leds[l] > 0.5f;
		}
		return on;
	};
	auto lit = [](const std::vector<bool> &on, tr909::Machine::Led l) { return on[size_t(l)]; };
	auto reopened = [&](const juce::MemoryBlock &st) {
		auto q = std::make_unique<TR909Processor>(&r.fw, &r.hh, &r.cr, &r.rd);
		q->setPlayHead(&ph);
		q->prepareToPlay(rate, 512);
		q->setStateInformation(st.getData(), int(st.getSize()));
		run(*q, ph, 0.3, rate);
		return q;
	};
	using Key = TR909Processor::Key;
	using Led = tr909::Machine::Led;
	TR909Processor d(&r.fw, &r.hh, &r.cr, &r.rd);
	d.setPlayHead(&ph);
	d.prepareToPlay(rate, 512);
	run(d, ph, 1.0, rate);
	press(d, Key::Pattern1);
	press(d, Key::Step3);
	const auto pat = panel(d);
	d.getStateInformation(s);
	check(lit(pat, Led::Pattern1) && lit(pat, Led::Step3) && !lit(pat, Led::Track1) && panel(*reopened(s)) == pat,
	      "state: a session reopens pattern play on pattern 3 as saved");
	press(d, Key::Track2);
	const auto trk = panel(d);
	d.getStateInformation(s);
	check(lit(trk, Led::Track2) && !lit(trk, Led::Track1) && panel(*reopened(s)) == trk, "state: and track play on track 2");
	const auto booted = panel(*reopened(ramOnly(s)));
	check(lit(booted, Led::Track1) && !lit(booted, Led::Track2), "state: a RAM-only session (0.2.9 and before) loads, booting into track 1");
	// the receive channel: a BD note on channel 3 plays, one on 10 doesn't (under 0.02: the
	// channel-3 hit's tail is still there)
	auto bdOn = [&](TR909Processor &p, int channel) {
		juce::MidiBuffer m;
		m.addEvent(juce::MidiMessage::noteOn(channel, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(100)), int(0.05 * rate));
		return run(p, ph, 0.3, rate, &m).getMagnitude(0, 0, int(0.3 * rate));
	};
	press(d, Key::Track1);
	chord(d, Key::ShuffleFlam, Key::Step3);
	run(d, ph, 0.5, rate);
	const bool set3 = bdOn(d, 3) > 0.05f && bdOn(d, 10) < 0.02f;
	d.getStateInformation(s);
	auto e = reopened(s);
	run(*e, ph, 0.5, rate);
	check(set3 && bdOn(*e, 3) > 0.05f && bdOn(*e, 10) < 0.02f, "state: a MIDI channel set on the panel reopens as saved");
	auto f = reopened(ramOnly(s));
	run(*f, ph, 0.5, rate);
	check(bdOn(*f, 10) > 0.05f, "state: from a RAM-only session it goes back to channel 10");
}

// TEMPO: the BPM the plugin shows for a knob (tempoBpm) is what the firmware runs at after a
// session load with the knob there, whichever knob it had before; a new instance runs at the
// default, 120.6 BPM (121 on the display). A knob turned later can run a step either side
// (docs/firmware.md, "Sync"): the panel then shows the firmware's own.
void tempo(const Roms &r, double rate)
{
	FakePlayHead ph;
	auto runsAt = [&](TR909Processor &p) {
		run(p, ph, 0.3, rate);
		return p.snapshot().tempo;
	};
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd), b(&r.fw, &r.hh, &r.cr, &r.rd);
	for (auto *p : {&a, &b}) {
		p->setPlayHead(&ph);
		p->prepareToPlay(rate, 512);
	}
	const int t = runsAt(b);
	check(std::abs(TR909Processor::tempoBpmOf(t) - 120.55) < 0.01 && t + 36 == 121, "tempo: a new instance runs at 120.6 BPM, 121 on the display");
	bool same = true, kept = true;
	for (const float v : {0.0f, 0.9f, 0.2f, 126 / 255.0f, 128 / 255.0f, 130 / 255.0f, 0.4f, 1.0f, 0.6f}) {
		set(a, "tempo", v);
		const int was = runsAt(a);
		juce::MemoryBlock s;
		a.getStateInformation(s);
		b.setStateInformation(s.getData(), int(s.getSize()));
		kept = kept && runsAt(b) == was;
		const auto old = ramOnly(s);
		b.setStateInformation(old.getData(), int(old.getSize()));
		same = same && TR909Processor::tempoBpmOf(runsAt(b)) == TR909Processor::tempoBpm(v);
	}
	check(kept, "tempo: a session load runs at the tempo it was saved at, across the travel");
	check(same, "tempo: a RAM-only session (0.2.9 and before) runs at the BPM shown for its knob, across the travel, whatever the knob was");
	set(b, "tempo", 0.7f);
	const double turned = TR909Processor::tempoBpmOf(runsAt(b));
	check(std::abs(turned - TR909Processor::tempoBpm(0.7f)) < 2.5, "tempo: a knob turned runs within a step of the BPM shown");
}

// The POWER switch off and on is the 909 switched on: the master outputs muted by Q82/Q83 while
// C143 charges (SN: about 1.8 s, -9 dB at 1.8 s, -2 dB at 2.0 s, within 0.5 dB from 2.5 s;
// docs/circuit/power.md), the MULTI OUTs not, so a cable in HI HAT hears the firmware's first
// writes raise the HH, crash and ride trigger lines (SN p.6). A new instance and a session load
// are a 909 that has been on a while: none of it, a hit at once at its full level.
void powerOn(const Roms &r, double rate)
{
	auto bdPeaks = [&](const std::vector<double> &times, double seconds, bool hhCable, bool cycle = true,
	                   const juce::MemoryBlock *session = nullptr) {
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		if (session != nullptr)
			p.setStateInformation(session->getData(), int(session->getSize()));
		if (hhCable) { // cables in HI HAT and CRASH: outputs 1 and 2 (channels 2 and 3)
			auto layout = p.getBusesLayout();
			for (auto v : {tr909::Voice::HH, tr909::Voice::CR}) {
				layout.outputBuses.getReference(1 + int(v)) = juce::AudioChannelSet::mono();
				p.setCable(v, true);
			}
			p.setBusesLayout(layout);
		}
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		if (cycle) {
			p.setPower(false);
			p.setPower(true);
		}
		juce::MidiBuffer midi;
		for (double t : times)
			midi.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(100)), int(t * rate));
		const auto out = run(p, ph, seconds, rate, &midi, true);
		std::vector<double> peaks;
		for (double t : times) {
			float m = 0;
			for (int i = int(t * rate); i < int((t + 0.2) * rate); ++i)
				m = std::max(m, std::abs(out.getSample(0, i)));
			peaks.push_back(m);
		}
		float boot = 0, pulse = 0, thump = 0, after = 0;
		for (int i = 0; i < int(0.9 * rate); ++i) {
			boot = std::max(boot, std::abs(out.getSample(0, i)));
			pulse = std::max(pulse, std::abs(out.getSample(2, i)));
		}
		if (hhCable) {
			for (int i = 0; i < int(0.5 * rate); ++i) // before the firmware's pulse
				thump = std::max(thump, std::abs(out.getSample(3, i)));
			for (int i = int(2.5 * rate); i < int(2.9 * rate); ++i)
				after = std::max(after, std::abs(out.getSample(3, i)));
		}
		peaks.push_back(boot);
		peaks.push_back(pulse);
		peaks.push_back(thump);
		peaks.push_back(after);
		return peaks;
	};
	const std::vector<double> times = {1.0, 1.5, 1.8, 2.0, 2.5, 3.0, 4.0};
	const auto on = bdPeaks(times, 4.3, true);
	const double ref = bdPeaks({40.0}, 40.3, false)[0]; // long after: C143 charged
	{
		const auto warm = bdPeaks({0.02}, 3.0, true, false);
		TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd);
		juce::MemoryBlock session;
		a.getStateInformation(session);
		const auto loaded = bdPeaks({0.02}, 1.0, false, false, &session);
		const double w = 20 * std::log10((warm[0] + 1e-12) / ref), l = 20 * std::log10((loaded[0] + 1e-12) / ref);
		char what[220];
		std::snprintf(what, sizeof what,
		              "warm start: a new instance's hit at 20 ms %+.2f dB re 40 s on, a loaded session's %+.2f dB; "
		              "HI HAT jack %.0f dBFS, CRASH jack %.0f dBFS (no boot pulse, no thump)",
		              w, l, 20 * std::log10(warm[2] + 1e-12), 20 * std::log10(warm[3] + 1e-12));
		check(std::abs(w) < 0.5 && std::abs(l) < 0.5 && warm[2] < 1e-4 && warm[3] < 1e-4, what);
	}
	juce::String gains;
	std::vector<double> db;
	for (size_t k = 0; k < times.size(); ++k) {
		db.push_back(20 * std::log10((on[k] + 1e-12) / ref));
		gains << juce::String(times[k], 1) << " s " << juce::String(db.back(), 1) << "  ";
	}
	std::printf("        power-on (POWER off and on): a BD hit on the main outputs, re 40 s on: %s\n", gains.toRawUTF8());
	check(db[0] < -40 && db[4] > -1.5 && std::abs(db[6]) < 0.5, "power-on: the master outputs muted at first, open by 2.5 s");
	char what[200];
	std::snprintf(what, sizeof what, "power-on: the HI HAT jack hears the boot, its thump and pulse (%.1f dBFS), the muted main barely (%.1f dBFS)",
	              20 * std::log10(on[times.size() + 1] + 1e-12), 20 * std::log10(on[times.size()] + 1e-12));
	check(on[times.size() + 1] > 3e-3 && on[times.size()] < 1e-3, what);
	std::snprintf(what, sizeof what, "power-on: the CRASH jack thumps as its stage charges from 0 V (%.1f dBFS), then settles (%.1f dBFS at 2.5 s)",
	              20 * std::log10(on[times.size() + 2] + 1e-12), 20 * std::log10(on[times.size() + 3] + 1e-12));
	check(on[times.size() + 2] > 3e-2 && on[times.size() + 3] < 1e-3, what);
}

// The rear's POWER switch: off, nothing comes out (no audio, no MIDI) and the panel is dark; on,
// the 909 switches on again (the mute, then the hit); a session saved off loads switched on.
void powerSwitch(const Roms &r, double rate)
{
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 3.0, rate);
	p.setPower(false);
	juce::MidiBuffer notes, sent;
	notes.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(100)), int(0.1 * rate));
	notes.addEvent(juce::MidiMessage::noteOn(3, 60, juce::uint8(100)), int(0.2 * rate)); // the merge would send it on
	const auto off = run(p, ph, 1.0, rate, &notes, false, &sent);
	const auto dark = p.snapshot();
	bool lit = false;
	for (float l : dark.leds)
		lit = lit || l > 0;
	check(!p.powered() && off.getMagnitude(0, off.getNumSamples()) == 0 && sent.getNumEvents() == 0 && !lit && !dark.powered,
	      "power: switched off, no sound, no MIDI out, the panel dark");
	p.setPower(true);
	juce::MidiBuffer early, late;
	early.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(100)), int(1.0 * rate));
	const auto booting = run(p, ph, 3.0, rate, &early);
	late.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(100)), int(0.1 * rate));
	const auto on = run(p, ph, 0.5, rate, &late);
	const float muted = booting.getMagnitude(0, int(1.0 * rate), int(0.3 * rate)), full = on.getMagnitude(0, 0, on.getNumSamples());
	char what[160];
	std::snprintf(what, sizeof what, "power: switched on again, a hit 1 s in is muted (%.0f dB), one at 3 s is not (%.1f dBFS)",
	              20 * std::log10((muted + 1e-12f) / (full + 1e-12f)), 20 * std::log10(full + 1e-12f));
	check(p.powered() && full > 0.05f && muted < full * 0.01f, what);
	p.setPower(false);
	juce::MemoryBlock s;
	p.getStateInformation(s);
	TR909Processor q(&r.fw, &r.hh, &r.cr, &r.rd);
	q.setPower(false);
	q.setStateInformation(s.getData(), int(s.getSize()));
	check(q.powered(), "power: a session saved switched off loads switched on");
}

// MULTI OUT: a cable in a jack (the rear panel) takes its voice out of the mix (the jack's
// switching contact) to that output, if the host has it on; without one the voice stays in the
// mix and the output is silent, whatever the host turns on (Onyx turns on every output).
void multiOut(const Roms &r, double rate)
{
	auto hits = [&](bool cable, bool output) {
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		if (output) { // stereo, as Onyx sets them: the jack on both sides
			auto layout = p.getBusesLayout();
			layout.outputBuses.getReference(1 + int(tr909::Voice::BD)) = juce::AudioChannelSet::stereo();
			p.setBusesLayout(layout);
		}
		p.setCable(tr909::Voice::BD, cable);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		run(p, ph, 3.0, rate); // past the power-on mute
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(127)), int(0.05 * rate));
		midi.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::SD), juce::uint8(127)), int(0.55 * rate));
		const auto out = run(p, ph, 1.0, rate, &midi, true);
		const int jack = 2; // the BD's output, the only one on: channels 2 and 3
		double diff = 0;
		for (int i = 0; i < out.getNumSamples(); ++i)
			diff = std::max(diff, double(std::abs(out.getSample(jack, i) - out.getSample(jack + 1, i))));
		return std::array<double, 4>{rms(out, 0, int(0.05 * rate), int(0.3 * rate)), rms(out, 0, int(0.55 * rate), int(0.3 * rate)),
		                             output ? rms(out, jack, int(0.05 * rate), int(0.3 * rate)) : 0.0, diff};
	};
	const auto none = hits(false, true), in = hits(true, true), nowhere = hits(true, false);
	auto db = [](double a, double b) { return 20 * std::log10((a + 1e-12) / (b + 1e-12)); };
	char what[240];
	std::snprintf(what, sizeof what, "multi out: no cable, the BD stays in the mix and its output (on) is silent (%.1f dBFS)",
	              20 * std::log10(none[2] + 1e-12));
	check(none[0] > 1e-2 && none[2] == 0, what);
	std::snprintf(what, sizeof what,
	              "multi out: a cable in BD takes it out of the mix (%+.1f dB) to its output, on both sides (%.1f dBFS); the SD stays (%+.2f dB)",
	              db(in[0], none[0]), 20 * std::log10(in[2] + 1e-12), db(in[1], none[1]));
	check(db(in[0], none[0]) < -30 && in[2] > 1e-3 && in[3] == 0 && std::abs(db(in[1], none[1])) < 0.2, what);
	std::snprintf(what, sizeof what, "multi out: a cable into an output the host has off goes nowhere (the mix %+.1f dB)", db(nowhere[0], none[0]));
	check(db(nowhere[0], none[0]) < -30 && std::abs(db(nowhere[1], none[1])) < 0.2, what);
}

// SERVICE: the unit's serial number puts the production changes on the board (SN p.7), each heard
// on its voice and no other; TM moves the clap; both are saved with the session.
void service(const Roms &r, double rate)
{
	auto hit = [&](tr909::Voice v, int serial, float tm, const char *probe = nullptr) {
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		p.setSerial(serial);
		set(p, "tm", tm);
		allJacks(p);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		run(p, ph, 3.0, rate);
		if (probe != nullptr)
			p.setProbe(0, probe);
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(v), juce::uint8(127)), int(0.05 * rate));
		const auto out = run(p, ph, 0.6, rate, &midi, true);
		std::vector<float> x(size_t(out.getNumSamples()));
		for (int i = 0; i < out.getNumSamples(); ++i)
			x[size_t(i)] = out.getSample(2 + int(v), i);
		return x;
	};
	auto change = [rate](const std::vector<float> &a, const std::vector<float> &b, double seconds = 0.6) {
		double d = 0, e = 0;
		for (size_t i = 0; i < std::min(a.size(), size_t((0.05 + seconds) * rate)); ++i) {
			d += double(a[i] - b[i]) * (a[i] - b[i]);
			e += double(a[i]) * a[i];
		}
		return 20 * std::log10(std::sqrt(d / (e + 1e-30)) + 1e-12); // the difference against the late board's, dB
	};
	const float tm = float(TR909Processor::factoryTm());
	char what[200];
	// each change on its voice: the last unit before it against the late board
	const std::pair<tr909::Voice, int> changed[] = {{tr909::Voice::BD, 381499}, {tr909::Voice::CR, 392599}, {tr909::Voice::RD, 392599},
	                                                {tr909::Voice::RS, 415299}, {tr909::Voice::HH, 415299}, {tr909::Voice::LT, 426699}};
	for (const auto &[v, serial] : changed) {
		// the tom noise is the toms' attack: their first 30 ms
		const double d = change(hit(v, tr909::kLateSerial, tm), hit(v, serial, tm), v == tr909::Voice::LT ? 0.03 : 0.6);
		std::snprintf(what, sizeof what, "service: SN %d's %s against the late board's: %.1f dB of difference", serial, kVoiceNames[int(v)], d);
		check(d > (v == tr909::Voice::LT ? -40 : -30), what);
	}
	// and none on a voice it doesn't touch: the last change is the toms' noise
	{
		const double d = change(hit(tr909::Voice::SD, tr909::kLateSerial, tm), hit(tr909::Voice::SD, 426699, tm));
		std::snprintf(what, sizeof what, "service: SN 426699's SD is the late board's (%.1f dB)", d);
		check(d < -120, what);
	}
	{
		const auto a = hit(tr909::Voice::HC, tr909::kLateSerial, tm), b = hit(tr909::Voice::HC, tr909::kLateSerial, std::min(1.0f, tm + 0.2f));
		std::snprintf(what, sizeof what, "service: TM moves the clap (%.1f dB of difference for +0.2 of its travel)", change(a, b));
		check(change(a, b) > -30, what);
	}
	// a probe doesn't change the sound: its partition is loaded again with the probe as an output,
	// which nudges the solver's path once, as it goes on (the clap's comparators then cross a
	// fraction of a sample apart): the envelope in 5 ms frames stays. A probe keeps the board awake
	// (the noise generator runs on), so the hit without it has one on the BD's partition.
	auto envelope = [rate](const std::vector<float> &a, const std::vector<float> &b) {
		const int f = int(0.005 * rate);
		std::vector<double> ea, eb;
		double top = 0;
		for (size_t i = 0; i + size_t(f) <= a.size(); i += size_t(f)) {
			double sa = 0, sb = 0;
			for (int k = 0; k < f; ++k) {
				sa += double(a[i + size_t(k)]) * a[i + size_t(k)];
				sb += double(b[i + size_t(k)]) * b[i + size_t(k)];
			}
			ea.push_back(std::sqrt(sa / f));
			eb.push_back(std::sqrt(sb / f));
			top = std::max(top, ea.back());
		}
		double worst = 0;
		for (size_t k = 0; k < ea.size(); ++k)
			if (ea[k] > top * 0.01)
				worst = std::max(worst, std::abs(20 * std::log10((eb[k] + 1e-12) / (ea[k] + 1e-12))));
		return worst;
	};
	for (const auto &[v, probe] : {std::pair<tr909::Voice, const char *>{tr909::Voice::HC, "hc.env1"}, {tr909::Voice::SD, "sd.out"}}) {
		const auto plain = hit(v, tr909::kLateSerial, tm, "bd.out"), probed = hit(v, tr909::kLateSerial, tm, probe);
		const double e = envelope(plain, probed);
		std::snprintf(what, sizeof what, "service: a probe on %s leaves the %s's envelope within %.2f dB (waveform %.1f dB)", probe,
		              kVoiceNames[int(v)], e, change(plain, probed));
		check(e < 0.5, what);
	}
	// the scope: a probe on the clap's netlist node "out" reads what the board hands the jack board
	// (jack.hc), sample for sample; the trigger lines come with them
	{
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		run(p, ph, 3.0, rate);
		p.setProbe(0, "hc.out");
		p.setProbe(1, "jack.hc");
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::HC), juce::uint8(127)), int(0.05 * rate));
		run(p, ph, 0.3, rate, &midi);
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
			trig = trig || (uint32_t(t[size_t(i)]) >> int(tr909::Voice::HC) & 1);
		}
		std::snprintf(what, sizeof what, "service: the scope's probe on hc.out is the clap's jack (%.2f V peak, %.1e V apart), its TRIG seen",
		              peak, worst);
		check(p.probeFound(0) && p.probeFound(1) && peak > 0.5 && worst < 1e-4 && trig, what);
	}
	// every pin of every part the netlists draw is a node the scope can probe
	{
		tr909::VoiceBoard board;
		board.setCalibration(tr909::unitCalibration());
		board.prepare(48000);
		const auto &parts = tr909::VoiceBoard::parts();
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
		std::snprintf(what, sizeof what, "service: %d parts (%d R, %d C, %d D, %d Q, %d IC sections, %d VR), %d pins, %d not probeable %s",
		              int(parts.size()), kinds["R"], kinds["C"], kinds["D"], kinds["Q"], kinds["IC"], kinds["VR"], pins, missing, first.c_str());
		check(parts.size() > 850 && missing == 0, what);
	}
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd);
	a.setSerial(392600);
	set(a, "tm", 0.4f);
	juce::MemoryBlock s;
	a.getStateInformation(s);
	TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd);
	b.setStateInformation(s.getData(), int(s.getSize()));
	check(b.serial() == 392600 && std::abs(b.params().getRawParameterValue("tm")->load() - 0.4f) < 1e-6,
	      "service: the serial number and TM round-trip with the session");
	{ // CIRCUIT by the mouse: EARLY, MIDDLE, LATE; b's unit (392600, between the ages) kept until one is picked
		tr909::HardwareView view(b);
		view.setBounds(0, 0, tr909::HardwareView::kWidth, tr909::HardwareView::kHeight);
		view.showService(true);
		const bool kept = b.serial() == 392600 && tr909::ageOf(b.serial()) < 0;
		int got[3] = {};
		for (int i : {0, 1, 2}) {
			const auto c = tr909::HardwareView::serviceAgeRow(i).getCentre();
			const auto now = juce::Time::getCurrentTime();
			const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), c, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &view, &view, now, c, now, 1, false);
			view.mouseDown(e);
			view.mouseUp(e);
			got[i] = b.serial();
		}
		check(kept && got[0] == tr909::kFirstSerial && got[1] == 371500 && got[2] == tr909::kLateSerial,
		      "service: CIRCUIT's EARLY, MIDDLE and LATE by the mouse; a session's unit between them (SN 392600) loads as it was");
	}
}

// BD pitch (SERVICE's PARTS, C14 R27): the kick settles where the slider says, from the measured unit's 49.35 Hz
// (its C14 and R27 exactly, by default) to the printed values' 54.19 Hz; moving it builds the BD
// alone again, as a fresh unit with those parts would play it, while the other voices ring on; it
// is saved with the session.
void bdPitch(const Roms &r, double rate)
{
	char what[240];
	{
		const auto cal = TR909Processor::calibration(tr909::kLateSerial, tr909::kBdPitchUnitHz), unit = tr909::unitCalibration();
		check(cal.parts.at("bd.c14") == unit.parts.at("bd.c14") && cal.parts.at("bd.r27") == unit.parts.at("bd.r27"),
		      "bd pitch: at its default, the measured unit's C14 and R27 exactly");
	}
	// a BD hit at full DECAY and TUNE 0 (settled by 80 ms), its jack; `during` moves BD PITCH to `to`
	// (0-1) 0.3 s into an SD hit
	auto hits = [&](float from, float to, bool during) {
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		set(p, "bdpitch", from);
		set(p, "bd_decay", 1.0f);
		set(p, "bd_tune", 0.0f);
		allJacks(p);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		p.prepareToPlay(rate, 512);
		run(p, ph, 3.0, rate);
		juce::MidiBuffer sd;
		sd.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::SD), juce::uint8(127)), int(0.05 * rate));
		auto a = run(p, ph, 0.3, rate, &sd, true);
		if (during)
			set(p, "bdpitch", to);
		auto b = run(p, ph, 1.2, rate, nullptr, true);
		juce::MidiBuffer bd;
		bd.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(127)), int(0.05 * rate));
		auto c = run(p, ph, 1.0, rate, &bd, true);
		std::vector<float> snare, kick;
		for (const auto *buf : {&a, &b})
			for (int i = 0; i < buf->getNumSamples(); ++i)
				snare.push_back(buf->getSample(2 + int(tr909::Voice::SD), i));
		for (int i = 0; i < c.getNumSamples(); ++i)
			kick.push_back(c.getSample(2 + int(tr909::Voice::BD), i));
		return std::pair{snare, kick};
	};
	// the kick's pitch from 0.4 to 0.9 s: its rising zero crossings, about its mean, after two
	// one-pole low-passes at 150 Hz (the body's harmonics out)
	auto settled = [rate](const std::vector<float> &x) {
		const size_t from = size_t(0.4 * rate), to = size_t(0.9 * rate);
		double mean = 0;
		for (size_t i = from; i < to; ++i)
			mean += x[i];
		mean /= double(to - from);
		const double k = 1 - std::exp(-2 * juce::MathConstants<double>::pi * 150 / rate),
		             h = 1 - std::exp(-2 * juce::MathConstants<double>::pi * 15 / rate);
		double y1 = 0, y2 = 0, d1 = 0, d2 = 0;
		std::vector<double> y;
		for (size_t i = from; i < to; ++i) {
			y1 += k * (x[i] - mean - y1);
			y2 += k * (y1 - y2);
			d1 += h * (y2 - d1); // and two high-passes at 15 Hz: the jack's settling DC out
			d2 += h * (y2 - d1 - d2);
			y.push_back(y2 - d1 - d2);
		}
		std::vector<double> t;
		for (size_t i = size_t(0.05 * rate); i < y.size(); ++i) // past the filters' start
			if (y[i - 1] < 0 && y[i] >= 0)
				t.push_back(double(i - 1) + y[i - 1] / (y[i - 1] - y[i]));
		return t.size() > 2 ? rate * double(t.size() - 1) / (t.back() - t.front()) : 0.0;
	};
	auto apart = [](const std::vector<float> &a, const std::vector<float> &b) {
		double d = 0, e = 0;
		for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
			d += double(a[i] - b[i]) * (a[i] - b[i]);
			e += double(a[i]) * a[i];
		}
		return 20 * std::log10(std::sqrt(d / (e + 1e-30)) + 1e-12);
	};
	const auto unit = hits(0, 0, false), printed = hits(1, 1, false), moved = hits(0, 1, true);
	const double fu = settled(unit.second), fp = settled(printed.second), cents = 1200 * std::log2(fp / fu);
	std::snprintf(what, sizeof what, "bd pitch: the kick settles at %.2f Hz by default, %.2f Hz at the top (%+.0f cents)", fu, fp, cents);
	check(std::abs(fu - 49.35) < 0.3 && std::abs(fp - 54.19) < 0.3, what);
	const double kick = apart(printed.second, moved.second), snare = apart(unit.first, moved.first);
	std::snprintf(what, sizeof what,
	              "bd pitch: moved while the SD rings, the next kick is a fresh unit's (%.1f dB apart), the SD untouched (%.1f dB)", kick, snare);
	check(kick < -50 && snare < -200, what);
	TR909Processor a(&r.fw, &r.hh, &r.cr, &r.rd);
	set(a, "bdpitch", 0.6f);
	juce::MemoryBlock st;
	a.getStateInformation(st);
	TR909Processor b(&r.fw, &r.hh, &r.cr, &r.rd);
	b.setStateInformation(st.getData(), int(st.getSize()));
	std::snprintf(what, sizeof what, "bd pitch: round-trips with the session (%s)",
	              b.params().getParameter("bdpitch")->getCurrentValueAsText().toRawUTF8());
	check(std::abs(b.params().getParameter("bdpitch")->getValue() - 0.6f) < 1e-6, what);
}

// MIDI OUT as a merge: what comes in goes out again through the CPU's serial port, a little later
// (the bytes at 31250 baud and the firmware's scan), at its own sample; the input itself is not
// passed on.
void midiThru(const Roms &r, double rate)
{
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	run(p, ph, 1.0, rate);
	juce::MidiBuffer in, out;
	const int at = int(0.1 * rate) + 100;
	in.addEvent(juce::MidiMessage::noteOn(3, 60, juce::uint8(100)), at);
	in.addEvent(juce::MidiMessage::noteOff(3, 60), at + int(0.05 * rate)); // (control changes set the knobs)
	run(p, ph, 0.3, rate, &in, false, &out);
	std::vector<std::pair<int, juce::MidiMessage>> got;
	for (const auto m : out)
		got.push_back({m.samplePosition, m.getMessage()});
	const double late = got.empty() ? -1 : (got[0].first - at) * 1000.0 / rate;
	char what[160];
	std::snprintf(what, sizeof what, "midi out: a note in on channel 3 comes out again (%d messages, %.2f ms later)", int(got.size()), late);
	check(got.size() == 2 && got[0].second.isNoteOn() && got[0].second.getChannel() == 3 && got[0].second.getNoteNumber() == 60
	          && got[0].second.getVelocity() == 100 && got[1].second.isNoteOff() && got[1].second.getNoteNumber() == 60 && late >= 0.96
	          && late < 5,
	      what);
}

// A long SysEx of Roland's (a .syx file, say) comes in one block: the queue before MIDI IN holds it
// all, and a note after it sounds once the cable has carried every byte (tests/plugin.cpp,
// testMidiCable). The biggest dump is a bank: 16 DAT blocks of 519 bytes, each with a
// 4-byte continue after it, 8,368 bytes (docs/firmware.md, SN p.16).
void longSysEx(const Roms &r, double rate)
{
	// a bass drum from a fresh unit, after `before`: its first sample at its jack over a tenth of its peak
	auto onset = [&](const juce::MidiMessage *before, double seconds) {
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		FakePlayHead ph;
		p.setPlayHead(&ph);
		allJacks(p);
		p.prepareToPlay(rate, 512);
		run(p, ph, 1.0, rate); // past the firmware's power-on delay
		juce::MidiBuffer midi;
		if (before != nullptr)
			midi.addEvent(*before, 0);
		midi.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(127)), 0);
		const auto out = run(p, ph, seconds, rate, &midi, true);
		const int ch = 2 + int(tr909::Voice::BD);
		const float top = out.getMagnitude(ch, 0, out.getNumSamples());
		for (int i = 0; i < out.getNumSamples(); ++i)
			if (top > 1e-3f && std::abs(out.getSample(ch, i)) > 0.1f * top)
				return i / rate;
		return -1.0;
	};
	const double plain = onset(nullptr, 0.5);
	// 8,400 bytes of Roland's (F0 41), an operation code the 909 has no use for
	std::vector<uint8_t> big(8400, 0x00);
	big[0] = 0xf0;
	big[1] = 0x41;
	big[2] = 0x7f;
	big.back() = 0xf7;
	const auto bigSx = juce::MidiMessage::createSysExMessage(big.data() + 1, int(big.size()) - 2);
	const double want = plain + double(big.size()) * 10 / 31250;
	const double sec = onset(&bigSx, want + 1.0);
	char what[240];
	std::snprintf(what, sizeof what,
	              "long sysex: a note after an 8,400-byte SysEx (a bank's dump is 8,368 bytes) sounds once the cable has carried it all: %.2f s, %.2f s expected (%.1f ms alone)",
	              sec, want, plain * 1000);
	check(plain >= 0 && sec >= 0 && std::abs(sec - want) < 0.5, what);
}

// A burst of MIDI in very short blocks, held back until it is due (host/HeldMidi.h): what an event costs
// doesn't grow with how many wait. They waited in a MidiBuffer written again every block: 6,000 took
// 86 ms of the audio thread's time in 20 ms of sound.
void heldBurst(const Roms &r, double rate)
{
	constexpr int kBlock = 16, kEvents = 6000;
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
	p.setRateAndBufferSizeDetails(rate, kBlock);
	p.prepareToPlay(rate, kBlock);
	juce::AudioBuffer<float> b(p.getTotalNumOutputChannels(), kBlock);
	const uint8_t message[] = {0xf0, 0x7e, 0xf7}; // the 909 takes no notice of it
	juce::MidiBuffer burst, midi;
	for (int i = 0; i < kEvents; ++i)
		burst.addEvent(message, 3, 0);
	double least = 1e9;
	for (int round = 0; round < 4; ++round) {
		midi = burst;
		const auto t0 = std::clock();
		for (int k = 0; k < 60; ++k) { // 20 ms: they are held for about 7
			p.processBlock(b, midi);
			midi.clear();
		}
		least = std::min(least, 1e3 * double(std::clock() - t0) / CLOCKS_PER_SEC);
	}
	char what[200];
	std::snprintf(what, sizeof what, "%d messages in a block of %d samples: %.1f ms for the 20 ms they are held in and after", kEvents, kBlock, least);
	check(least < 40, what);

	// and what goes in comes out, in order, byte for byte, the ring gone round many times
	lemus::HeldMidi held;
	held.prepare();
	{ // what a MidiBuffer of 128 KB had room for, the note after it too
		const std::vector<uint8_t> longest(65520, 0x11);
		const uint8_t note[] = {0x99, 36, 100};
		bool room = held.push(0, longest.data(), int(longest.size())) && held.push(0, longest.data(), int(longest.size())) && held.push(0, note, 3);
		held.clear();
		for (int i = 0; i < (1 << 17) / 9; ++i)
			room = room && held.push(0, note, 3);
		held.clear();
		check(room, "two 64 KB SysEx dumps and a note, or 14563 notes, all have room");
	}
	std::vector<std::vector<uint8_t>> sent;
	std::mt19937 rng(1);
	juce::MidiBuffer out;
	bool same = true;
	size_t got = 0;
	for (int i = 0; i < 3000; ++i) {
		std::vector<uint8_t> m(i % 500 == 0 ? 65535 : 1 + rng() % 400);
		for (auto &x : m)
			x = uint8_t(rng());
		while (!held.push(i, m.data(), int(m.size()))) {
			same = same && !held.empty() && held.due() == int64_t(got);
			out.clear();
			held.pop(out, int(got));
			const auto e = *out.cbegin();
			same = same && e.samplePosition == int(got) && std::vector<uint8_t>(e.data, e.data + e.numBytes) == sent[got];
			++got;
		}
		sent.push_back(std::move(m));
	}
	check(same && got > 1000, "and the ring they wait in gives them back in order, byte for byte");
}

// A DAW playing a drum part from its piano roll into the 909 with SYNC off (forum t/94): a loop of
// `bars` bars, played `passes` times, each 16th's notes lasting to the next one's (the note-offs on
// the next note-ons' samples), the trigger lines watched (a probe on: the board doesn't sleep) and
// every note-on matched to its voice's trigger within 12 ms after it.
struct NotesRun {
	double bpm = 120;
	int bars = 4, passes = 12;
	int block = 512;     // the largest block
	int blocks = 0;      // 0 fixed, 1 random sizes 1..block, 2 split at the loop's end as well
	int resets = 0;      // at each wrap: 1 pitch bends on 16 channels, 2 note-offs of every note too
	bool factory = true; // the factory memory (v1.0 ROM)
	bool sleep = false;  // no probe: the triggers read off the jacks' audio instead (the board sleeps)
	unsigned seed = 1;
	double gate = 1.0; // a note's length in 16ths
	int offVel = 0;    // the note-offs' velocity (a host may send its notes' release velocity)
	bool onsFirst = false; // on one sample, the note-ons before the note-offs
	bool sparse = false;   // a hit or two a bar, long gaps (the board falls asleep between)
};
struct NotesResult {
	int notes = 0, hit = 0, missed = 0, extra = 0, overruns = 0;
	double worstMs = 0;
	std::vector<std::string> lines;
};

NotesResult notesLoop(const Roms &r, double rate, const NotesRun &o)
{
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd, {}, o.factory ? &r.v1 : nullptr);
	if (o.sleep)
		allJacks(p);
	FakePlayHead ph;
	ph.bpm = o.bpm;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, o.block);
	run(p, ph, 1.0, rate);
	if (!o.sleep)
		p.setProbe(0, "probe"); // the trigger lines into the scope's ring, every board frame
	// the part: BD on the beats, SD on 2 and 4, CH on the 16ths (OH on the last of each bar), a clap
	// and the toms now and then, a crash at the top
	struct Note {
		int step, note, vel;
	};
	std::vector<Note> part;
	const int steps = 16 * o.bars;
	for (int s = 0; s < steps; ++s) {
		const int b = s % 16;
		if (o.sparse) {
			if (s % 32 == 0)
				part.push_back({s, 36, 110});
			if (s % 32 == 20)
				part.push_back({s, 38, 100});
			if (s % 64 == 44)
				part.push_back({s, 42, 100});
			continue;
		}
		if (b % 4 == 0)
			part.push_back({s, 36, 110});
		if (b == 4 || b == 12)
			part.push_back({s, 38, 100});
		part.push_back({s, b == 14 ? 46 : 42, b % 2 ? 70 : 100});
		if (b == 10 && (s / 16) % 2)
			part.push_back({s, 39, 90});
		if (b == 15 && s / 16 == o.bars - 1)
			part.push_back({s, 43, 100});
		if (s == 0)
			part.push_back({s, 49, 100});
	}
	const double sixteenth = 15.0 / o.bpm * rate;
	const int64_t loopLen = int64_t(std::llround(steps * sixteenth));
	// the host's timeline: the loop played `passes` times from a second's lead-in
	const int64_t lead = int64_t(rate);
	const int64_t total = lead + loopLen * o.passes + int64_t(0.3 * rate);
	struct Ev {
		int64_t at;
		juce::MidiMessage m;
	};
	std::vector<Ev> evs;
	std::vector<std::pair<int64_t, int>> sent; // note-ons: sample, voice
	for (int k = 0; k < o.passes; ++k) {
		const int64_t base = lead + k * loopLen;
		if (k > 0 && o.resets >= 1) { // what a host sends at the wrap, before the loop's first notes
			for (int ch = 1; ch <= 16; ++ch) {
				if (o.resets >= 2)
					for (const auto &n : part)
						evs.push_back({base, juce::MidiMessage::noteOff(ch, n.note)});
				evs.push_back({base, juce::MidiMessage::controllerEvent(ch, 123, 0)});
				evs.push_back({base, juce::MidiMessage::pitchWheel(ch, 8192)});
			}
		}
		for (const auto &n : part) {
			const int64_t on = base + int64_t(std::llround(n.step * sixteenth));
			const int64_t off = std::min(base + loopLen, base + int64_t(std::llround((n.step + o.gate) * sixteenth)));
			evs.push_back({on, juce::MidiMessage::noteOn(10, n.note, juce::uint8(n.vel))});
			evs.push_back({off, juce::MidiMessage::noteOff(10, n.note, juce::uint8(o.offVel))});
			sent.push_back({on, TR909Processor::voiceOfNote(n.note)});
		}
	}
	// a note-off before a note-on on the same sample, as hosts send them
	std::stable_sort(evs.begin(), evs.end(), [&o](const Ev &a, const Ev &b) {
		if (a.at != b.at)
			return a.at < b.at;
		return o.onsFirst ? a.m.isNoteOn() && !b.m.isNoteOn() : a.m.isNoteOff() && !b.m.isNoteOff();
	});
	std::mt19937 rng(o.seed);
	const int factor = int(std::lround(p.probeRate() / rate));
	std::vector<std::vector<int64_t>> trig(tr909::kVoices); // rising edges, host samples
	uint32_t lastTrig = 0;
	uint32_t readTo = p.probeWritten();
	std::vector<float> t;
	juce::AudioBuffer<float> jackAudio(o.sleep ? tr909::kVoices : 0, o.sleep ? int(total) : 0);
	const int channels = o.sleep ? 2 + tr909::kVoices : 2;
	juce::AudioBuffer<float> buf(channels, o.block);
	size_t ei = 0;
	std::vector<Ev> outs; // the MIDI OUT jack's
	ph.playing = true;
	ph.ppq = 0;
	ph.looping = false;
	for (int64_t pos = 0; pos < total;) {
		int n = o.block;
		if (o.blocks >= 1)
			n = 1 + int(rng() % uint32_t(o.block));
		if (o.blocks >= 2 && pos >= lead) { // a block ends on the loop's end
			const int64_t into = (pos - lead) % loopLen;
			n = int(std::min<int64_t>(n, loopLen - into));
		}
		n = int(std::min<int64_t>(n, total - pos));
		buf.setSize(channels, n, false, false, true);
		buf.clear();
		juce::MidiBuffer midi;
		while (ei < evs.size() && evs[ei].at < pos + n) {
			midi.addEvent(evs[ei].m, int(evs[ei].at - pos));
			++ei;
		}
		p.processBlock(buf, midi);
		for (const auto m : midi)
			outs.push_back({pos + m.samplePosition, m.getMessage()});
		if (o.sleep)
			for (int v = 0; v < tr909::kVoices; ++v)
				jackAudio.copyFrom(v, int(pos), buf, 2 + v, 0, n);
		else {
			const uint32_t end = p.probeWritten();
			const int frames = int(end - readTo);
			t.resize(size_t(frames));
			p.readProbe(2, t.data(), frames, end);
			for (int i = 0; i < frames; ++i) {
				const uint32_t bits = uint32_t(t[size_t(i)]);
				const uint32_t rise = bits & ~lastTrig;
				for (int v = 0; v < tr909::kVoices; ++v)
					if (rise >> v & 1)
						trig[size_t(v)].push_back(pos + (i / factor));
				lastTrig = bits;
			}
			readTo = end;
		}
		pos += n;
		ph.ppq += n / rate * ph.bpm / 60.0;
	}
	// sleep: a hit's start at its jack, its level (1 ms frames) over -40 dBFS and 12 dB over the 15 ms
	// before (a step after the open hat is lost under its ring)
	if (o.sleep)
		for (int v = 0; v < tr909::kVoices; ++v) {
			const float *x = jackAudio.getReadPointer(v);
			const int f = int(0.001 * rate);
			std::vector<double> lv(size_t(total / f));
			for (size_t k = 0; k < lv.size(); ++k) {
				double m = 0;
				for (int i = 0; i < f; ++i)
					m = std::max(m, double(std::abs(x[int64_t(k) * f + i])));
				lv[k] = m;
			}
			int64_t last = -1000000;
			for (size_t k = 15; k < lv.size(); ++k) {
				double before = 0;
				for (size_t j = k - 15; j < k; ++j)
					before = std::max(before, lv[j]);
				if (lv[k] > 0.01 && lv[k] > 4 * before && int64_t(k) - last > 40) {
					trig[size_t(v)].push_back(int64_t(k) * f);
					last = int64_t(k);
				}
			}
		}
	NotesResult res;
	res.overruns = int(p.machineForTools().midiOverruns());
	const int64_t window = int64_t(0.012 * rate);
	std::vector<std::vector<bool>> used(tr909::kVoices);
	for (int v = 0; v < tr909::kVoices; ++v)
		used[size_t(v)].assign(trig[size_t(v)].size(), false);
	for (const auto &[at, v] : sent) {
		++res.notes;
		auto &tv = trig[size_t(v)];
		bool found = false;
		for (size_t k = 0; k < tv.size(); ++k)
			if (!used[size_t(v)][k] && tv[k] >= at && tv[k] <= at + window) {
				used[size_t(v)][k] = true;
				found = true;
				res.worstMs = std::max(res.worstMs, (tv[k] - at) * 1000.0 / rate);
				break;
			}
		if (found)
			++res.hit;
		else {
			++res.missed;
			char line[160];
			const double s = double(at - lead) / sixteenth;
			std::snprintf(line, sizeof line, "missed: %s at pass %d, 16th %.2f (%.3f s)", kVoiceNames[v], int(s / steps), std::fmod(s, steps),
			              at / rate);
			res.lines.push_back(line);
		}
	}
	for (int v = 0; v < tr909::kVoices; ++v)
		for (size_t k = 0; k < trig[size_t(v)].size(); ++k)
			if (!used[size_t(v)][k] && trig[size_t(v)][k] >= lead) {
				++res.extra;
				char line[160];
				const double s = double(trig[size_t(v)][k] - lead) / sixteenth;
				std::snprintf(line, sizeof line, "extra: %s at pass %d, 16th %.2f (%.3f s)", kVoiceNames[v], int(s / steps), std::fmod(s, steps),
				              trig[size_t(v)][k] / rate);
				res.lines.push_back(line);
			}
	if (const char *d = std::getenv("TR909_NOTES_AROUND")) { // tools: every note and trigger near a time (s)
		const double c = std::atof(d);
		for (const auto &e : evs)
			if (std::abs(e.at / rate - c) < 0.2)
				std::printf("    %.4f in  %s\n", e.at / rate, e.m.getDescription().toRawUTF8());
		for (int v = 0; v < tr909::kVoices; ++v)
			for (auto x : trig[size_t(v)])
				if (std::abs(x / rate - c) < 0.2)
					std::printf("    %.4f trig %s\n", x / rate, kVoiceNames[v]);
		for (const auto &e : outs)
			if (std::abs(e.at / rate - c) < 0.2)
				std::printf("    %.4f out %s\n", e.at / rate, e.m.getDescription().toRawUTF8());
	}
	return res;
}

// Forum t/94: a DAW's drum part through MIDI, SYNC off, plays every note. Before the firmware's
// MIDI in was paced (Machine::run), the wrap of these loops lost the downbeat's BD: its bytes came
// after the last step's note-offs, back to back, and one landed before the firmware had read the
// byte before it (340 us after that one came).
void pianoRoll(const Roms &r)
{
	struct Case {
		double bpm, rate;
		int blocks;
		bool factory; // the factory memory in the RAM (the v1.0 ROM's)
	};
	for (const Case c : {Case{140, 48000, 0, false}, Case{128, 48000, 1, false}, Case{128, 44100, 0, true}}) {
		NotesRun o;
		o.bpm = c.bpm;
		o.passes = 2;
		o.factory = c.factory;
		o.blocks = c.blocks;
		o.block = c.blocks ? 1024 : 512;
		o.seed = unsigned(c.bpm);
		const auto res = notesLoop(r, c.rate, o);
		for (const auto &l : res.lines)
			std::printf("        %s\n", l.c_str());
		char what[200];
		std::snprintf(what, sizeof what,
		              "piano roll, SYNC off (%.0f BPM, %.1f kHz, %s blocks): every note plays (%d of %d, %d extra, %d MIDI overruns, %.1f ms at most)",
		              c.bpm, c.rate / 1000, c.blocks ? "random" : "512-sample", res.hit, res.notes, res.extra, res.overruns, res.worstMs);
		check(res.missed == 0 && res.extra == 0 && res.overruns == 0, what);
	}
}

// --poweron DIR: the first 5 s after POWER off and on, to hear: the main outputs (a BD every quarter second
// from 0.65 s, into the power-on mute), and cables in HI HAT, CRASH and RIDE (their thumps and the
// firmware's power-up trigger).
int powerOnSounds(const juce::File &dir)
{
	const double rate = 48000;
	Roms r;
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
	auto layout = p.getBusesLayout();
	for (auto v : {tr909::Voice::HH, tr909::Voice::CR, tr909::Voice::RD}) {
		layout.outputBuses.getReference(1 + int(v)) = juce::AudioChannelSet::mono();
		p.setCable(v, true);
	}
	p.setBusesLayout(layout);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	p.setPower(false);
	p.setPower(true);
	juce::MidiBuffer midi;
	for (double t = 0.65; t < 5.0; t += 0.25)
		midi.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::BD), juce::uint8(100)), int(t * rate));
	const auto out = run(p, ph, 5.0, rate, &midi, true);
	dir.createDirectory();
	save(dir, "poweron-main.wav", out, rate);
	const char *names[] = {"poweron-hihat-jack.wav", "poweron-crash-jack.wav", "poweron-ride-jack.wav"};
	for (int k = 0; k < 3; ++k) { // the enabled outputs, in order: channels 2, 3, 4
		juce::AudioBuffer<float> mono(1, out.getNumSamples());
		mono.copyFrom(0, 0, out, 2 + k, 0, out.getNumSamples());
		save(dir, names[k], mono, rate);
	}
	return 0;
}

// --panel OUT.png [SCALE] [running] [rear] [off] [service] [--artwork PACK.svg]: draws the editor (no
// window) into a PNG; rear: the rear panel, with cables in BD and SD; off: switched off; service:
// SERVICE, the underside; part: SERVICE with the PARTS row under the mouse; patterns: SYNC on PATTERN, a note held.
int panelShot(const char *path, float scale, bool running, bool rear, bool off, bool service, juce::Point<float> at, float zoom, bool tm, bool part,
              const char *artworkPath, bool app = false, bool keys = false, bool patterns = false)
{
	Roms r;
	juce::MemoryBlock artwork;
	if (artworkPath != nullptr)
		juce::File::getCurrentWorkingDirectory().getChildFile(artworkPath).loadFileAsData(artwork);
	const double t0 = juce::Time::getMillisecondCounterHiRes();
	if (app) // as the standalone app (the plugin's type, until the tool quits)
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd, lemus::Artwork::parse(artworkPath != nullptr ? &artwork : nullptr));
	if (artworkPath != nullptr)
		std::printf("artwork: %d marks, the processor made in %.0f ms\n", int(p.artwork().marks().size()), juce::Time::getMillisecondCounterHiRes() - t0);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(48000, 512);
	run(p, ph, 0.5, 48000);
	if (running) {
		p.setKey(TR909Processor::Key::Start, true);
		run(p, ph, 0.1, 48000);
		p.setKey(TR909Processor::Key::Start, false);
		run(p, ph, 0.6, 48000);
	}
	if (patterns) { // a note plays Bank II's PATTERN 1 7
		set(p, "patterns", 1.0f);
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::noteOn(1, TR909Processor::kPatternNote + 54, juce::uint8(100)), 24000);
		run(p, ph, 1.2, 48000, &midi);
	}
	if (off) {
		p.setPower(false);
		run(p, ph, 0.1, 48000);
	}
	std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
	if (service)
		for (auto *child : ed->getChildren())
			if (auto *view = dynamic_cast<tr909::HardwareView *>(child)) {
				view->showService(true);
				if (zoom > 1)
					view->serviceView(zoom, at);
				if (part)
					view->servicePart();
				if (tm) { // the TM procedure: the scope on the clap's MULTI OUT, a clap played
					view->serviceSetUpTm();
					run(p, ph, 1.0, 48000); // past the firmware's power-on delay: it takes MIDI then
					juce::MidiBuffer midi;
					midi.addEvent(juce::MidiMessage::noteOn(10, TR909Processor::noteFor(tr909::Voice::HC), juce::uint8(64)), 480);
					run(p, ph, 0.3, 48000, &midi);
					view->serviceSweep();
				}
			}
	if (rear) {
		p.setCable(tr909::Voice::BD, true);
		p.setCable(tr909::Voice::SD, true);
		for (auto *child : ed->getChildren())
			if (auto *view = dynamic_cast<tr909::HardwareView *>(child))
				view->showRear(true);
	}
	if (keys)
		for (auto *child : ed->getChildren())
			if (auto *view = dynamic_cast<tr909::HardwareView *>(child))
				view->showKeys(true);
	const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
	juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(path);
	out.deleteFile();
	juce::FileOutputStream os(out);
	juce::PNGImageFormat png;
	return png.writeImageToStream(img, os) ? 0 : 1;
}

// --render: {"rate": 96000, "seconds": S, "jacks": true, "params": {"bd_tune": 0.5, ...},
// "notes": [[SECONDS, NOTE, VELOCITY], ...]} played from a new instance (the 909 switched on: give
// the notes a lead-in past its power-on), written as 32-bit float, every channel.
int render(const char *list, const char *path)
{
	const auto cwd = juce::File::getCurrentWorkingDirectory();
	const auto json = juce::JSON::parse(cwd.getChildFile(list));
	if (!json.isObject()) {
		std::fprintf(stderr, "can't read %s\n", list);
		return 2;
	}
	const double rate = json.getProperty("rate", 48000.0);
	const bool jacks = json.getProperty("jacks", false);
	Roms r;
	const bool factory = json.getProperty("factory", false);
	TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd, {}, factory ? &r.v1 : nullptr);
	if (factory && !p.hasFactoryPatterns()) {
		std::fprintf(stderr, "no v1.0 ROM for the factory patterns\n");
		return 2;
	}
	if (json.hasProperty("serial"))
		p.setSerial(json.getProperty("serial", tr909::kLateSerial));
	if (jacks)
		allJacks(p);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	if (auto *params = json.getProperty("params", {}).getDynamicObject())
		for (const auto &kv : params->getProperties()) {
			auto *q = p.params().getParameter(kv.name.toString());
			if (q == nullptr) {
				std::fprintf(stderr, "no parameter %s\n", kv.name.toString().toRawUTF8());
				return 2;
			}
			q->setValueNotifyingHost(float(double(kv.value)));
		}
	juce::MidiBuffer midi;
	if (auto *notes = json.getProperty("notes", {}).getArray())
		for (const auto &n : *notes) {
			const int at = int(std::lround(double(n[0]) * rate));
			midi.addEvent(juce::MidiMessage::noteOn(10, int(n[1]), juce::uint8(int(n[2]))), at);
			midi.addEvent(juce::MidiMessage::noteOff(10, int(n[1])), at + int(0.005 * rate));
		}
	// The run in parts, between the events: START pressed for 0.1 s at "start", and "changes"
	// ([seconds, parameter, value], as a knob turned then); the MIDI kept at its times.
	const double seconds = json.getProperty("seconds", 4.0), start = json.getProperty("start", -1.0);
	std::multimap<double, std::function<void()>> events;
	if (start >= 0) {
		events.emplace(start, [&p] { p.setKey(TR909Processor::Key::Start, true); });
		events.emplace(start + 0.1, [&p] { p.setKey(TR909Processor::Key::Start, false); });
	}
	// "keys": [[SECONDS, "KEY", HOLD], ...], panel keys by tr909seq's names (PATT1, 6, TEMPO,
	// TRACK1, START, STOP ...), each held HOLD seconds (default 0.1).
	static const char *kKeyNames[] = {
		"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16",
		"SHIFT", "SCALE", "R2B2", "INST", "SHUFFLE", "LAST", "STOP", "START",
		"CLEAR", "TRACK1", "TRACK2", "TRACK3", "TRACK4", "PATT1", "PATT2", "PATT3",
		"ENTER", "TAPESYNC", "CYCLE", "AVAIL", "FWD", "BACK", "TEMPO", "EXTINST",
	};
	static_assert(std::size(kKeyNames) == size_t(TR909Processor::Key::Count));
	if (auto *keys = json.getProperty("keys", {}).getArray())
		for (const auto &k : *keys) {
			const auto name = k[1].toString();
			int i = 0;
			while (i < int(TR909Processor::Key::Count) && name != kKeyNames[i])
				++i;
			if (i == int(TR909Processor::Key::Count)) {
				std::fprintf(stderr, "no key %s\n", name.toRawUTF8());
				return 2;
			}
			const auto key = TR909Processor::Key(i);
			const double at = double(k[0]), hold = k.size() > 2 ? double(k[2]) : 0.1;
			events.emplace(at, [&p, key] { p.setKey(key, true); });
			events.emplace(at + hold, [&p, key] { p.setKey(key, false); });
		}
	if (auto *changes = json.getProperty("changes", {}).getArray())
		for (const auto &c : *changes) {
			auto *q = p.params().getParameter(c[1].toString());
			if (q == nullptr) {
				std::fprintf(stderr, "no parameter %s\n", c[1].toString().toRawUTF8());
				return 2;
			}
			const float v = float(double(c[2]));
			events.emplace(double(c[0]), [q, v] { q->setValueNotifyingHost(v); });
		}
	events.emplace(seconds, [] {});
	juce::AudioBuffer<float> out(jacks ? 2 + tr909::kVoices : 2, 0);
	int from = 0;
	for (const auto &[when, act] : events) {
		const int to = int(std::lround(std::min(when, seconds) * rate));
		juce::MidiBuffer part;
		part.addEvents(midi, from, to - from, -from);
		const auto b = run(p, ph, (to - from) / rate, rate, &part, jacks);
		const int at = out.getNumSamples();
		out.setSize(out.getNumChannels(), at + b.getNumSamples(), true, true);
		for (int ch = 0; ch < out.getNumChannels(); ++ch)
			out.copyFrom(ch, at, b, ch, 0, b.getNumSamples());
		from = to;
		act();
	}
	auto f = cwd.getChildFile(path);
	f.deleteFile();
	juce::WavAudioFormat wav;
	std::unique_ptr<juce::OutputStream> s(f.createOutputStream());
	const auto opts = juce::AudioFormatWriterOptions{}
	                      .withSampleRate(rate)
	                      .withNumChannels(out.getNumChannels())
	                      .withBitsPerSample(32)
	                      .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
	auto w = wav.createWriterFor(s, opts);
	return w != nullptr && w->writeFromAudioSampleBuffer(out, 0, out.getNumSamples()) ? 0 : 1;
}
} // namespace

// SYNC: PATTERN (host/PatternNotes.h, core/patternplayer.h): a 909 for the shared checks (tests/patterns.h). A step plays one
// of its EXT INST instruments, which come out of MIDI OUT.
using lemus::test::PatternLab;
using lemus::test::PatternStep;
lemus::test::PatternUnit patternUnit(const Roms &r)
{
	auto owned = std::make_unique<TR909Processor>(&r.fw, &r.hh, &r.cr, &r.rd);
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	set(*p, "patterns", 1.0f);
	p->prepareToPlay(PatternLab::kRate, 512);
	juce::Random rnd(909);
	auto ram = p->ram();
	unit.tunes.resize(96);
	for (int k = 0; k < 96; ++k) {
		const int bank = k / 48 * 0x1000, group = k % 48 / 16, number = k % 16, steps = 3 + rnd.nextInt(14);
		for (int half : {0, 0x100, 0x200, 0x300}) // (the voices, EXT INST 1-8 and 9-16)
			std::fill_n(ram.begin() + bank + half + 0x400 * group + 0x10 * number, 16, uint8_t(0));
		for (int s = 0; s < steps; ++s) {
			const int inst = rnd.nextInt(16);
			ram[size_t(bank + 0x200 + (inst >> 3) * 0x100 + 0x400 * group + 0x10 * number + s)] = uint8_t(1 << (inst & 7));
			unit.tunes[size_t(k)].push_back(36 + inst);
		}
		ram[size_t(bank + 0xf80 + 8 * number + 2 * group)] = uint8_t(steps - 1); // 16ths, no chain
		ram[size_t(bank + 0xf80 + 8 * number + 2 * group + 1)] = 0x40;            // no shuffle
	}
	p->setRam(ram);
	unit.p = std::move(owned);
	unit.group = 48;
	unit.late = tr909::PatternPlayer::late(PatternLab::kRate) / PatternLab::kRate;
	unit.early = 0.002, unit.behind = 0.005;
	unit.runs = [p] { return p->snapshot().running; };
	unit.keys = {[p](bool down) { p->setKey(TR909Processor::Key::Start, down); }, [p](bool down) { p->setKey(TR909Processor::Key::StopCont, down); }};
	unit.steps = [](int, const juce::MidiBuffer &out, const auto &tell) {
		for (const auto m : out)
			if (m.getMessage().isNoteOn())
				tell(m.samplePosition, m.getMessage().getNoteNumber());
	};
	return unit;
}
void patternChecks(const Roms &r)
{
	const auto make = [&] { return patternUnit(r); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), make, check);
	lemus::test::patternChecks(make, check);
	constexpr double step = PatternLab::kStep;
	const auto the909 = [](PatternLab &lab) -> TR909Processor & { return static_cast<TR909Processor &>(*lab.unit.p); };
	const auto patternsOf = [](const TR909Processor &p) { // (2FE6, 2FE7, 2FEF and Bank II's: the firmware's own, docs/firmware.md)
		auto ram = p.ram();
		for (size_t bank : {0x0000, 0x1000})
			for (size_t at : {0xfe6, 0xfe7, 0xfef})
				ram[bank + at] = 0;
		return ram;
	};
	// a note plays its pattern, on time from the first step
	const auto plays = [&](PatternLab &lab, int pattern) {
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		return lab.same(lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0), want) && !lab.unit.runs();
	};
	using Key = TR909Processor::Key;
	const auto press = [&](PatternLab &lab, const std::vector<Key> &keys) {
		for (const bool down : {true, false})
			for (const Key k : keys) {
				the909(lab).setKey(k, down);
				lab.run({}, 0.05);
			}
	};
	{
		// From every mode of the panel, a session saved in it too: the first note plays, and nothing stored changes. (Out of
		// track write, or MIDI sync set to another by hand, that one is a little late.)
		const std::pair<const char *, std::vector<std::vector<Key>>> modes[] = {
			{"pattern play", {{Key::Pattern2}}},
			{"pattern write", {{Key::Shift, Key::Pattern2}}},
			{"track play", {{Key::Track2}}},
			{"track write", {{Key::Shift, Key::Track2}}},
			{"tap write", {{Key::Shift, Key::Pattern1}, {Key::Shift, Key::Back}}},
			{"DIN sync", {{Key::Shift, Key::TapeSync}}},
		};
		for (const auto &[name, keys] : modes) {
			PatternLab lab(make()), opened(make());
			for (const auto &k : keys)
				press(lab, k);
			const auto was = patternsOf(the909(lab));
			juce::MemoryBlock saved;
			the909(lab).getStateInformation(saved);
			set(the909(opened), "patterns", 0);
			the909(opened).setStateInformation(saved.getData(), int(saved.getSize()));
			bool ok = opened.unit.p->getLatencySamples() == lab.unit.p->getLatencySamples();
			for (auto *l : {&lab, &opened}) {
				const auto came = l->run({{0.05, 24 + 70, true}, {0.05 + 6.5 * step, 24 + 70, false}}, 1.2);
				ok = ok && came.size() == 7;
				for (size_t k = 0; ok && k < came.size(); ++k)
					ok = came[k].note == lab.unit.tunes[70][k % lab.unit.tunes[70].size()] && (k < 1 || std::abs(came[k].t - 0.05 - double(k) * step) < 0.005);
				ok = ok && plays(*l, 5) && patternsOf(the909(*l)) == was;
			}
			check(ok, (juce::String("PATTERN from ") + name + ", and a session saved in it: notes play their patterns, and no pattern or track changes").toRawUTF8());
		}
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing: PATTERN stops, and what it is set to goes on from there.
		PatternLab lab(make());
		auto &p = the909(lab);
		for (const char *to : {"HOST", "OFF"}) {
			lab.run({{0.0, 24 + 40, true}}, 0.45);
			set(p, "sync", to[0] == 'H' ? 1.0f : 0.0f);
			set(p, "patterns", 0);
			lab.run({}, 3.0); // (a bar and more: HOST starts on the DAW's)
			check(p.snapshot().running == (to[0] == 'H') && p.snapshot().syncMode == (to[0] == 'H') && p.snapshot().pattern < 0, (juce::String("SYNC from PATTERN to ") + to + " under a held key, the DAW playing").toRawUTF8());
			set(p, "patterns", 1);
			lab.run({}, 0.3);
			check(!p.snapshot().running && plays(lab, 41), "and back on PATTERN it is silent until the next note plays");
		}
		// The panel's own START, and SYNC on PATTERN as the 909 runs on its own clock.
		set(p, "patterns", 0);
		lab.run({}, 1.0);
		press(lab, {Key::Start});
		const bool ran = p.snapshot().running;
		set(p, "patterns", 1);
		lab.run({}, 0.3);
		check(ran && !p.snapshot().running && plays(lab, 42), "SYNC set to PATTERN stops a 909 that runs on its own clock, and notes play");
		// Notes never play the voices, the panel is the player's own, and the scope's TRIG still sounds.
		press(lab, {Key::Pattern2}); // (the number's LED stays as its blink left it, lit or dark: the firmware's)
		check(p.snapshot().leds[size_t(tr909::Machine::Led::Pattern2)] > 0.5f && plays(lab, 43), "between notes the panel is the player's");
		lab.playing = [](double) { return false; };
		lab.run({}, 4.0);
		const bool quiet = p.voiceAsleep();
		lab.run({{0.1, 24 + 12, true}, {0.8, 24 + 12, false}, {0.9, 36, true}, {1.4, 36, false}}, 1.6); // (36 and 38 the BD's and SD's)
		check(quiet && p.voiceAsleep(), "notes don't play the voices");
	}
	{
		// POWER: a key pressed with it off plays nothing; the firmware's boot over, the next one does.
		PatternLab lab(make());
		auto &p = the909(lab);
		lab.run({{0.0, 24 + 9, true}}, 0.45);
		p.setPower(false);
		lab.run({{0.1, 24 + 10, true}, {0.2, 24 + 9, false}}, 0.3);
		p.setPower(true);
		set(p, "sync", 1); // (the DAW plays: HOST would start it)
		// (the firmware takes MIDI from 0.6 s after POWER, before a pattern can start: 36 would be the BD's)
		check(lab.run({{0.3, 24 + 11, true}, {0.8, 36, true}, {0.85, 36, false}}, 1.5).empty() && !lab.unit.runs() && plays(lab, 12), "POWER off and on under held keys: silent until the next note plays, and no note plays a voice");
		set(p, "sync", 0);
	}
	{
		// Without the program ROM notes play the voices, PATTERN or not.
		TR909Processor bare(nullptr, &r.hh, &r.cr, &r.rd);
		FakePlayHead ph;
		bare.setPlayHead(&ph);
		set(bare, "patterns", 1.0f);
		bare.prepareToPlay(48000, 512);
		run(bare, ph, 2.0, 48000);
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::noteOn(10, 36, juce::uint8(100)), 0);
		const auto out = run(bare, ph, 0.3, 48000, &midi);
		check(rms(out, 0, 0, out.getNumSamples()) > 1e-3 && !bare.patterns() && bare.getLatencySamples() == juce::roundToInt(TR909Processor::kLatencySeconds * 48000), "without the program ROM PATTERN does nothing: notes play the voices");
	}
	{
		// The knobs' control changes, held back with the steps, and the DAW's own MIDI clock, which isn't the 909's.
		PatternLab lab(make());
		auto &p = the909(lab);
		juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), 512);
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 127), 0);
		for (int k = 0; k < 8; ++k)
			midi.addEvent(juce::MidiMessage::midiClock(), k * 60);
		p.processBlock(buf, midi);
		const bool early = p.params().getRawParameterValue("bd_tune")->load() > 0.99f;
		lab.run({}, 0.1);
		check(!early && p.params().getRawParameterValue("bd_tune")->load() > 0.99f, "control changes set the knobs as the steps come");
		lab.also = [](int64_t s, int n, juce::MidiBuffer &m) { // 24 to a quarter note at 200 BPM, over the lab's 125
			if (s / 600 != (s + n) / 600)
				m.addEvent(juce::MidiMessage::midiClock(), n - 1);
		};
		check(plays(lab, 50), "a MIDI clock from the DAW doesn't get to the 909");
	}
	{
		// The notes that pick patterns don't go on to MIDI OUT, as the others do, and one cut short is none.
		PatternLab lab(make());
		auto &p = the909(lab);
		int sent = 0;
		const auto block = [&](std::initializer_list<juce::uint8> bytes, int blocks) {
			for (int k = 0; k < blocks; ++k) {
				juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), 512);
				juce::MidiBuffer midi;
				if (k == 0)
					midi.addEvent(bytes.begin(), int(bytes.size()), 0);
				midi.data.minimiseStorageOverheads(); // (nothing to read after it: for the memory checker)
				p.processBlock(buf, midi);
				for (const auto e : midi)
					sent += e.getMessage().getChannel() == 3 ? 1 : 0;
			}
		};
		block({0x92, 60, 100}, 10);
		block({0x82, 60, 0}, 40);
		check(sent == 0 && plays(lab, 51), "the notes that pick patterns don't go on to MIDI OUT");
		block({0x92}, 10);
		block({0x92, 60}, 10);
		check(!lab.unit.runs() && plays(lab, 52), "a note message cut short plays nothing");
	}
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	if (argc > 3 && juce::String(argv[1]) == "--state") { // --state OUT SERIAL: ro-drums-909's state for that unit (for A/B scenes)
		Roms r;
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		p.prepareToPlay(48000, 512);
		p.setSerial(std::atoi(argv[3]));
		juce::MemoryBlock machineState, state;
		p.getStateInformation(machineState);
		// as the plugin saves it: the host's LEMUS tree (host/LemusProcessor.cpp) around the 909's own
		juce::ValueTree lemus("LEMUS");
		lemus.setProperty("version", 1, nullptr);
		lemus.setProperty("machine", "tr909", nullptr);
		lemus.setProperty("state", machineState, nullptr);
		{
			juce::MemoryOutputStream out(state, false);
			lemus.writeToStream(out);
		}
		return juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]).replaceWithData(state.getData(), state.getSize()) ? 0 : 1;
	}
	if (argc > 1 && juce::String(argv[1]) == "--panel") {
		const char *artwork = nullptr;
		bool running = false, rear = false, off = false, service = false, tm = false, part = false, app = false, keys = false, patterns = false;
		juce::Point<float> at;
		float zoom = 1;
		float scale = 1.0f;
		for (int a = 3; a < argc; ++a) {
			const juce::String s(argv[a]);
			if (s == "--artwork" && a + 1 < argc)
				artwork = argv[++a];
			else if (s == "running")
				running = true;
			else if (s == "rear")
				rear = true;
			else if (s == "off")
				off = true;
			else if (s == "service")
				service = true;
			else if (s == "tm")
				service = tm = true;
			else if (s == "part")
				service = part = true;
			else if (s == "app")
				app = true;
			else if (s == "keys")
				keys = true;
			else if (s == "patterns")
				patterns = true;
			else if (s.startsWith("zoom=")) { // zoom=Z@X,Y: SERVICE zoomed Z times onto panel mm X, Y
				service = true;
				zoom = s.fromFirstOccurrenceOf("=", false, false).upToFirstOccurrenceOf("@", false, false).getFloatValue();
				const auto xy = s.fromFirstOccurrenceOf("@", false, false);
				at = {xy.upToFirstOccurrenceOf(",", false, false).getFloatValue(), xy.fromFirstOccurrenceOf(",", false, false).getFloatValue()};
			}
			else
				scale = s.getFloatValue();
		}
		return argc > 2 ? panelShot(argv[2], scale > 0 ? scale : 1.0f, running, rear, off, service, at, zoom, tm, part, artwork, app, keys, patterns) : 2;
	}
	if (argc > 1 && juce::String(argv[1]) == "--standalone") { // tools: the standalone app's checks alone
		Roms r;
		standaloneSync(r, 48000);
		return failures ? 1 : 0;
	}
	if (argc > 3 && juce::String(argv[1]) == "--render")
		return render(argv[2], argv[3]);
	if (argc > 2 && juce::String(argv[1]) == "--poweron")
		return powerOnSounds(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));
	if (argc > 1 && juce::String(argv[1]) == "--service") { // tools: the service checks alone
		Roms r;
		service(r, 48000);
		return failures ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--bdpitch") { // tools: the BD PITCH checks alone
		Roms r;
		bdPitch(r, 48000);
		return failures ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--hostloop") { // tools: the host loop checks alone
		Roms r;
		hostLoop(r, 48000, true);
		hostLoop(r, 48000, false);
		hostLoop(r, 48000, true, true, 133);
		return failures ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--trackplay") { // tools: track play's starts under SYNC, many times
		Roms r;
		int misses = 0;
		const int reps = argc > 2 ? std::atoi(argv[2]) : 3;
		if (argc > 4) // --trackplay REPS RATE BLOCK: one setting
			return trackPlay(r, std::atof(argv[3]), std::atoi(argv[4]), true, reps) ? 1 : 0;
		const int blocks[] = {512, 128, 4096};
		for (const double rate : {48000.0, 44100.0})
			for (const int block : blocks) {
				misses += trackPlay(r, rate, block, true, reps);
				if (std::getenv("TR909_TRACK_QUICK") != nullptr)
					return misses ? 1 : 0;
			}
		return misses ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--trackloop") { // tools: track play in a host loop
		Roms r;
		patternStarts(r, 48000);
		trackLoop(r, 48000);
		trackJumps(r, 48000);
		trackLoaded(r, 48000);
		trackLate(r, 48000);
		trackPastEnd(r, 48000);
		return failures ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--locateprobe") { // tools: the locate's time by measure (kLocatePerMeasure)
		Roms r;
		locateProbe(r, 48000);
		return 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--restart") { // tools: Play, Stop, Play again (forum t/67)
		Roms r;
		syncRestart(r, 48000);
		return failures ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--load") { // tools: the session-load checks alone
		Roms r;
		syncLoad(r, 48000);
		syncAhead(r, 48000);
		syncSysEx(r, 48000);
		state(r, 48000);
		tempo(r, 48000);
		return failures ? 1 : 0;
	}
	if (argc == 2 && juce::String(argv[1]) == "--pianoroll") { // tools: the piano roll checks alone (forum t/94)
		Roms r;
		pianoRoll(r);
		return failures ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--notes") { // tools: a piano roll's loop with SYNC off (forum t/94)
		// --notes [key=value ...]: bpm, bars, passes, block, blocks (0 fixed, 1 random, 2 + split at the
		// loop), resets (1 pitch bends, 2 + note-offs), factory (0/1), sleep (0/1), seed, gate, rate,
		// offvel (the note-offs' velocity), onsfirst (0/1), sparse (0/1)
		Roms r;
		NotesRun o;
		double rate = 48000;
		for (int a = 2; a < argc; ++a) {
			const juce::String s(argv[a]);
			const auto k = s.upToFirstOccurrenceOf("=", false, false), v = s.fromFirstOccurrenceOf("=", false, false);
			if (k == "bpm") o.bpm = v.getDoubleValue();
			else if (k == "bars") o.bars = v.getIntValue();
			else if (k == "passes") o.passes = v.getIntValue();
			else if (k == "block") o.block = v.getIntValue();
			else if (k == "blocks") o.blocks = v.getIntValue();
			else if (k == "resets") o.resets = v.getIntValue();
			else if (k == "factory") o.factory = v.getIntValue() != 0;
			else if (k == "sleep") o.sleep = v.getIntValue() != 0;
			else if (k == "seed") o.seed = unsigned(v.getIntValue());
			else if (k == "gate") o.gate = v.getDoubleValue();
			else if (k == "rate") rate = v.getDoubleValue();
			else if (k == "offvel") o.offVel = v.getIntValue();
			else if (k == "onsfirst") o.onsFirst = v.getIntValue() != 0;
			else if (k == "sparse") o.sparse = v.getIntValue() != 0;
		}
		const auto res = notesLoop(r, rate, o);
		for (const auto &l : res.lines)
			std::printf("  %s\n", l.c_str());
		std::printf("notes %d: hit %d, missed %d, extra %d, worst lag %.2f ms, MIDI overruns %d\n", res.notes, res.hit, res.missed, res.extra,
		            res.worstMs, res.overruns);
		return res.missed + res.extra + res.overruns ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--patterns") { // tools: SYNC: PATTERN's checks alone
		patternChecks(Roms());
		return failures ? 1 : 0;
	}
	if (argc > 1 && juce::String(argv[1]) == "--sleep") { // tools: the sleep check alone
		Roms r;
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		sleep(p, argc > 2 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]) : juce::File(), 48000);
		return failures ? 1 : 0;
	}
	if (argc > 1 && argv[1][0] == '-') { // not a folder's name
		std::fprintf(stderr, "unknown option %s\n", argv[1]);
		return 2;
	}
	const juce::File dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]) : juce::File();
	if (dir != juce::File())
		dir.createDirectory();
	Roms r;
	check(r.fw.getSize() == 8192 && r.hh.getSize() == 32768, "the ROMs are in the private folder");
	for (double rate : {48000.0, 44100.0}) {
		TR909Processor full(&r.fw, &r.hh, &r.cr, &r.rd);
		voices(full, rate == 48000 ? dir : juce::File(), rate == 48000 ? "firmware" : "firmware-44k", rate);
	}
	{
		TR909Processor bare(nullptr, &r.hh, &r.cr, &r.rd);
		check(!bare.romLoaded(), "voice mode: no firmware");
		voices(bare, dir, "voicemode", 48000);
	}
	{
		TR909Processor noSamples(&r.fw, nullptr, nullptr, nullptr);
		check(!noSamples.sampleRomLoaded(tr909::Voice::HH) && !noSamples.sampleRomLoaded(tr909::Voice::CR), "no sample ROMs: those voices off");
	}
	{
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		sleep(p, dir, 48000);
	}
	{
		TR909Processor p(&r.fw, &r.hh, &r.cr, &r.rd);
		sync(p, 48000);
	}
	if (r.v1.getSize() == 8192) {
		factory(r, dir, 48000);
		syncLatency(r, 48000);
		hostLoop(r, 48000, true);
		hostLoop(r, 48000, false);
		hostLoop(r, 48000, true, true, 133);
		syncLoad(r, 48000);
		syncAhead(r, 48000);
		patternStarts(r, 48000);
		trackLoop(r, 48000);
		trackJumps(r, 48000);
		trackLoaded(r, 48000);
		trackLate(r, 48000);
		trackPastEnd(r, 48000);
		syncSysEx(r, 48000);
		standaloneSync(r, 48000);
	}
	patternChecks(r);
	state(r, 48000);
	damaged(r, 48000);
	tempo(r, 48000);
	midiThru(r, 48000);
	heldBurst(r, 48000);
	longSysEx(r, 48000);
	pianoRoll(r);
	multiOut(r, 48000);
	service(r, 48000);
	bdPitch(r, 48000);
	powerOn(r, 48000);
	powerSwitch(r, 48000);
	std::printf("%s (%d failed)\n", failures ? "FAILED" : "all passed", failures);
	return failures ? 1 : 0;
}
