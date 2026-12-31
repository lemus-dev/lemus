// Headless plugin test: runs TB303Processor without a host. Checks that the firmware
// sequencer follows a fake host transport (DIN sync), that MIDI plays the voice, that the
// internal RUN/STOP clock works, and that state (parameters + pattern memory) round-trips.
//   plugintest [OUT_DIR]   (writes sync.wav, midi.wav, internal.wav and pattern4.state when given)
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "PowerSwitch.h"
#include "tb303/core/patterns.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>

namespace {
struct FakePlayHead : juce::AudioPlayHead {
	bool playing = false;
	double bpm = 125, ppq = 0;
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
	for (int i = from; i < from + n && i < b.getNumSamples(); ++i)
		s += double(b.getSample(0, i)) * b.getSample(0, i);
	return std::sqrt(s / std::max(1, n));
}

juce::AudioBuffer<float> run(TB303Processor &p, FakePlayHead &ph, double seconds, double rate, juce::MidiBuffer *midiAll = nullptr)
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
		for (int i = 0; i < n; ++i)
			if (!std::isfinite(buf.getSample(0, i))) {
				static bool reported = false;
				if (!reported) {
					reported = true;
					const auto snap = p.snapshot();
					std::printf("      first non-finite sample at block %d (+%d): vcf %.3g Hz meg %.3g veg %.3g gate %.3g sweep %.3g\n", pos, i,
					            snap.probe.vcfHz, snap.probe.meg, snap.probe.veg, snap.probe.gate, snap.probe.accentSweep);
				}
				break;
			}
		if (ph.playing)
			ph.ppq += n / rate * ph.bpm / 60.0;
	}
	return out;
}

// The times the gate the voice follows (the sequencer's or MIDI's) rises, run in blocks of 8
// samples (the snapshot is the block's end).
std::vector<double> gateRises(TB303Processor &p, FakePlayHead &ph, double seconds, double rate, juce::MidiBuffer *midiAll = nullptr)
{
	const int block = 8;
	const int total = int(seconds * rate);
	juce::AudioBuffer<float> buf(2, block);
	std::vector<double> rises;
	bool last = p.snapshot().lines.gate;
	for (int pos = 0; pos < total; pos += block) {
		juce::MidiBuffer midi;
		if (midiAll)
			for (const auto m : *midiAll)
				if (m.samplePosition >= pos && m.samplePosition < pos + block)
					midi.addEvent(m.getMessage(), m.samplePosition - pos);
		buf.clear();
		p.processBlock(buf, midi);
		const bool gate = p.snapshot().lines.gate;
		if (gate && !last)
			rises.push_back((pos + block * 0.5) / rate);
		last = gate;
		if (ph.playing)
			ph.ppq += block / rate * ph.bpm / 60.0;
	}
	return rises;
}

void save(const juce::File &dir, const char *name, const juce::AudioBuffer<float> &b, double rate)
{
	if (dir == juce::File())
		return;
	auto f = dir.getChildFile(name);
	f.deleteFile();
	juce::WavAudioFormat wav;
	std::unique_ptr<juce::OutputStream> s(f.createOutputStream());
	std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(s.get(), rate, 1, 32, {}, 0));
	s.release();
	w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
}

// The battery-backed pattern RAM in the processor's saved state.
juce::MemoryBlock patternRam(TB303Processor &p)
{
	juce::MemoryBlock state;
	p.getStateInformation(state);
	auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	juce::MemoryOutputStream ram;
	if (xml != nullptr)
		juce::Base64::convertFromBase64(ram, xml->getStringAttribute("machine"));
	return juce::MemoryBlock(ram.getData(), std::min<size_t>(ram.getDataSize(), 4 + tb303::Machine::kRamNibbles));
}

// The pattern memory proper (groups I-IV), and what it holds with every pattern cleared:
// pitch nibbles F, flag nibbles 0.
juce::MemoryBlock patterns(const juce::MemoryBlock &ram)
{
	return ram.getSize() < 4 + 0xc00 ? juce::MemoryBlock() : juce::MemoryBlock(static_cast<const char *>(ram.getData()) + 4 + 0x400, 0x800);
}
juce::MemoryBlock cleared()
{
	juce::MemoryBlock m(4 + 0xc00, true);
	for (int a = 0; a < 0x800; ++a)
		static_cast<uint8_t *>(m.getData())[4 + 0x400 + a] = (a & 0x80) != 0 ? 0 : 0xf;
	return m;
}

// --synclab: every step of a 16-step pattern against the host's grid in SYNC, for hosts that behave in
// different ways. The plugin is run in blocks of 8 samples for the gate's time, with the position a host
// of block size `block` would give it: its own at the block's start, extrapolated inside the block as the
// plugin does. Prints, per scenario, each step's lag behind the song's 16ths (less the reported latency).
struct LabRise {
	double t;  // seconds since the scenario's first block
	int note;  // the pitch the step plays: which step it is
	double song; // the song position (quarters) at t less the latency
};
struct LabHost {
	double rate = 48000, bpm = 125;
	int block = 512;
	std::function<double(int64_t)> songAt;                     // true song position at a sample since the start
	std::function<double(int64_t)> bpmAt = nullptr;            // the tempo at a block's start (default: bpm)
	std::function<double(int64_t)> jitter = nullptr;           // added to the position reported at a block's start
	std::function<bool(int64_t)> suspended = nullptr;          // the host doesn't call the plugin for this block
};
std::vector<LabRise> labRun(TB303Processor &p, FakePlayHead &ph, const LabHost &h, double seconds)
{
	std::vector<LabRise> rises;
	juce::AudioBuffer<float> buf(2, 8);
	const double L = p.getLatencySamples() / h.rate;
	bool last = p.snapshot().lines.gate;
	ph.playing = true;
	for (int64_t s0 = 0; s0 < int64_t(seconds * h.rate); s0 += h.block) {
		if (h.suspended && h.suspended(s0))
			continue;
		const double tempo = h.bpmAt ? h.bpmAt(s0) : h.bpm;
		const double at = h.songAt(s0) + (h.jitter ? h.jitter(s0) : 0.0);
		for (int o = 0; o < h.block; o += 8) {
			ph.bpm = tempo;
			ph.ppq = at + o * tempo / 60.0 / h.rate;
			juce::MidiBuffer midi;
			buf.clear();
			p.processBlock(buf, midi);
			const auto lines = p.snapshot().lines;
			if (lines.gate && !last) {
				const double t = (s0 + o + 4) / h.rate;
				rises.push_back({t, lines.note, h.songAt(int64_t((t - L) * h.rate))});
			}
			last = lines.gate;
		}
	}
	ph.playing = false;
	ph.bpm = h.bpm;
	return rises;
}
// A step's lag behind the nearest 16th of the song, ms.
double labLag(const LabRise &r, double bpm)
{
	const double q = r.song * 4;
	return (q - std::round(q)) * 60.0 / bpm / 4 * 1000;
}
void labStop(TB303Processor &p, FakePlayHead &ph, double seconds, double rate)
{
	ph.playing = false;
	juce::AudioBuffer<float> buf(2, 8);
	for (int i = 0; i < int(seconds * rate); i += 8) {
		juce::MidiBuffer midi;
		buf.clear();
		p.processBlock(buf, midi);
	}
}
void labReport(const char *name, const std::vector<LabRise> &r, double bpm, double seconds, size_t skip = 1)
{
	double lo = 1e9, hi = -1e9, sum = 0;
	for (size_t i = skip; i < r.size(); ++i) {
		const double l = labLag(r[i], bpm);
		lo = std::min(lo, l);
		hi = std::max(hi, l);
		sum += l;
	}
	const size_t n = r.size() > skip ? r.size() - skip : 0;
	std::printf("  %-44s steps %4zu (16ths in that time %4d)  first %+7.2f ms  the rest %+6.2f mean, %+6.2f to %+6.2f\n", name, r.size(),
	            int(seconds * bpm / 60 * 4), r.empty() ? 0.0 : labLag(r[0], bpm), n ? sum / double(n) : 0.0, n ? lo : 0.0, n ? hi : 0.0);
}
// A 303 with SYNC on and a pattern whose 16 steps each play another pitch (step 1: note 36).
std::unique_ptr<TB303Processor> labMake(const juce::MemoryBlock &rom, FakePlayHead &ph, double rate)
{
	auto p = std::make_unique<TB303Processor>(&rom);
	p->setPlayHead(&ph);
	p->prepareToPlay(rate, 512);
	p->writePattern(0, 0, 0, tb303::parsePattern("C C# D D# E F F# G G# A A# B C2 Cu C#u Du"));
	p->params().getParameter("sync")->setValueNotifyingHost(1.0f);
	labStop(*p, ph, 0.5, rate);
	return p;
}
int syncLab(const juce::MemoryBlock &rom)
{
	FakePlayHead ph;
	juce::Random rnd(303);
	const auto make = [&](double rate) { return labMake(rom, ph, rate); };
	const double rate = 48000;
	auto pp = make(rate);
	auto &p = *pp;
	const double L = p.getLatencySamples() / rate;
	std::printf("latency reported %.2f ms; lags are behind the song's 16ths, less the latency\n", L * 1000);
	const auto plain = [&](double bpm, double from) { return [=](int64_t s) { return from + double(s) / rate * bpm / 60.0; }; };

	std::printf("A. 40 starts at the song's start, the host stopped 0.3-0.6 s before each (block 512)\n");
	for (int pre = 0; pre < 2; ++pre) {
		double f0 = 1e9, f1 = -1e9, r0 = 1e9, r1 = -1e9;
		int wrongFirst = 0;
		for (int k = 0; k < 40; ++k) {
			labStop(p, ph, 0.3 + 0.3 * rnd.nextDouble(), rate);
			LabHost h;
			h.songAt = plain(h.bpm, pre ? -L * h.bpm / 60.0 : 0.0);
			const auto r = labRun(p, ph, h, 1.0);
			if (r.empty() || r[0].note != 36)
				++wrongFirst;
			for (size_t i = 0; i < r.size(); ++i) {
				const double l = labLag(r[i], h.bpm);
				(i == 0 ? f0 : r0) = std::min(i == 0 ? f0 : r0, l);
				(i == 0 ? f1 : r1) = std::max(i == 0 ? f1 : r1, l);
			}
		}
		std::printf("  %-44s first step %+6.2f to %+6.2f ms, the rest %+6.2f to %+6.2f; starts not on step 1: %d\n",
		            pre ? "the host pre-rolls by the latency" : "the host starts at 0 exactly", f0, f1, r0, r1, wrongFirst);
	}

	std::printf("B. starts inside the song (block 512)\n");
	for (double from : {16.0, 16.25, 17.0, 16.1, 17.37, 18.5}) {
		labStop(p, ph, 0.4, rate);
		LabHost h;
		h.songAt = plain(h.bpm, from);
		const auto r = labRun(p, ph, h, 4.0);
		char name[64];
		std::snprintf(name, sizeof name, "from quarter %.2f (first note %d)", from, r.empty() ? -1 : r[0].note);
		labReport(name, r, h.bpm, 4.0);
	}

	std::printf("C. two minutes without stopping\n");
	for (const auto &[bpm, block] : {std::pair<double, int>{125.0, 512}, {126.37, 512}, {140.0, 64}, {96.5, 1024}, {174.0, 2048}}) {
		labStop(p, ph, 0.4, rate);
		LabHost h;
		h.bpm = bpm;
		h.block = block;
		h.songAt = plain(bpm, 0);
		const auto r = labRun(p, ph, h, 120.0);
		char name[64];
		std::snprintf(name, sizeof name, "%.2f BPM, block %d", bpm, block);
		labReport(name, r, bpm, 120.0);
	}
	{
		auto p44 = make(44100);
		LabHost h;
		h.rate = 44100;
		h.block = 440; // not a multiple of 8 x anything a clock is
		h.songAt = [](int64_t s) { return double(s) / 44100 * 125 / 60.0; };
		labReport("125 BPM, 44.1 kHz, block 440", labRun(*p44, ph, h, 120.0), 125, 120.0);
		p.setPlayHead(&ph);
	}

	std::printf("D. the host's position a few samples out at each block (60 s)\n");
	for (double samples : {1.0, 3.0, 10.0}) {
		labStop(p, ph, 0.4, rate);
		LabHost h;
		h.songAt = plain(h.bpm, 0);
		h.jitter = [&, samples](int64_t) { return (rnd.nextDouble() * 2 - 1) * samples / rate * 125 / 60.0; };
		char name[64];
		std::snprintf(name, sizeof name, "within %.0f samples", samples);
		labReport(name, labRun(p, ph, h, 60.0), h.bpm, 60.0);
	}

	std::printf("E. a tempo ramp, 120 to 132 BPM over 20 s and back (block 512)\n");
	{
		labStop(p, ph, 0.4, rate);
		LabHost h;
		const auto tempo = [=](int64_t s) {
			const double t = double(s) / rate;
			return t < 20 ? 120 + 12 * t / 20 : t < 40 ? 132 - 12 * (t - 20) / 20 : 120.0;
		};
		h.bpmAt = tempo;
		h.songAt = [=](int64_t s) { // the integral of the tempo
			const double t = double(s) / rate;
			const auto ramp = [](double a, double b, double x, double d) { return (a * x + (b - a) * x * x / (2 * d)) / 60.0; };
			return t < 20 ? ramp(120, 132, t, 20) : t < 40 ? ramp(120, 132, 20, 20) + ramp(132, 120, t - 20, 20) : ramp(120, 132, 20, 20) + ramp(132, 120, 20, 20) + (t - 40) * 2.0;
		};
		const auto r = labRun(p, ph, h, 50.0);
		double lo = 1e9, hi = -1e9;
		for (size_t i = 1; i < r.size(); ++i) {
			const double q = r[i].song * 4, l = (q - std::round(q)) * 60.0 / 126 / 4 * 1000;
			lo = std::min(lo, l);
			hi = std::max(hi, l);
		}
		std::printf("  %-44s steps %4zu (16ths in that time %4d)  lag %+6.2f to %+6.2f ms; the last step is 16th %d of the song\n", "", r.size(),
		            int(h.songAt(int64_t(50.0 * rate)) * 4), lo, hi, r.empty() ? -1 : int(std::lround(r.back().song * 4)));
	}

	std::printf("F. a loop the host doesn't split its blocks at (block 512, 40 s)\n");
	for (double len : {4.0, 8.0, 2.0, 3.5}) {
		labStop(p, ph, 0.4, rate);
		LabHost h;
		h.songAt = [=](int64_t s) { return 16 + std::fmod(double(s) / rate * 125 / 60.0, len); };
		const auto r = labRun(p, ph, h, 40.0);
		// Is each bar's first 16th still the pattern's first step?
		int off = 0, firsts = 0;
		for (const auto &x : r)
			if (std::abs(std::fmod(x.song - 16 + 1e-3, 4.0)) < 0.01) {
				++firsts;
				if (x.note != 36)
					++off;
			}
		char name[96];
		std::snprintf(name, sizeof name, "%.1f quarters long; step 1 not on a bar's first 16th %d of %d", len, off, firsts);
		labReport(name, r, h.bpm, 40.0);
	}

	std::printf("H. 40 starts at each end of TM2 (the firmware's polling, 1.08 and 2.52 ms)\n");
	for (float tm2 : {0.0f, 1.0f}) {
		p.params().getParameter("tm2")->setValueNotifyingHost(tm2);
		double f1 = -1e9, r0 = 1e9, r1 = -1e9;
		for (int k = 0; k < 40; ++k) {
			labStop(p, ph, 0.3 + 0.3 * rnd.nextDouble(), rate);
			LabHost h;
			h.songAt = plain(h.bpm, 0);
			const auto r = labRun(p, ph, h, 1.0);
			for (size_t i = 0; i < r.size(); ++i) {
				const double l = labLag(r[i], h.bpm);
				if (i == 0)
					f1 = std::max(f1, l);
				else
					r0 = std::min(r0, l), r1 = std::max(r1, l);
			}
		}
		std::printf("  TM2 %.0f: first step up to %+6.2f ms, the rest %+6.2f to %+6.2f\n", tm2, f1, r0, r1);
	}
	p.params().getParameter("tm2")->setValueNotifyingHost(p.params().getParameter("tm2")->getDefaultValue());

	std::printf("G. the host stops calling the plugin for a while with the transport running (as a host that suspends it)\n");
	for (double gap : {0.37, 1.0, 2.5}) {
		labStop(p, ph, 0.4, rate);
		LabHost h;
		h.songAt = plain(h.bpm, 0);
		h.suspended = [=](int64_t s) { const double t = double(s) / rate; return t >= 4.0 && t < 4.0 + gap; };
		const auto r = labRun(p, ph, h, 10.0);
		// After the gap: which step plays on the bar's first 16th?
		int note = -1;
		double lo = 1e9, hi = -1e9;
		for (const auto &x : r)
			if (x.t > 4.0 + gap + 0.2) {
				if (note < 0 && std::abs(std::fmod(x.song + 1e-3, 4.0)) < 0.01)
					note = x.note;
				lo = std::min(lo, labLag(x, h.bpm));
				hi = std::max(hi, labLag(x, h.bpm));
			}
		std::printf("  a gap of %.2f s: afterwards a bar's first 16th plays note %d (36 is step 1), lags %+6.2f to %+6.2f ms\n", gap, note, lo, hi);
	}

	std::printf("I. a host that runs the track ahead of its timeline (latency compensation): the first block is already past the 16th\n");
	for (double q0 : {0.0, 8.0})
		for (double aheadMs : {0.0, 1.6, 5.0, 12.0, 25.0, 60.0, 100.0}) {
			labStop(p, ph, 0.4, rate);
			LabHost h;
			h.songAt = plain(h.bpm, q0 + aheadMs / 1000 * h.bpm / 60);
			const auto r = labRun(p, ph, h, 4.0);
			int downbeat = -1;
			double lo = 1e9, hi = -1e9;
			for (size_t i = 1; i < r.size(); ++i) {
				if (downbeat < 0 && std::abs(r[i].song - (q0 + 4)) < 0.03)
					downbeat = r[i].note;
				lo = std::min(lo, labLag(r[i], h.bpm));
				hi = std::max(hi, labLag(r[i], h.bpm));
			}
			std::printf("  %5.1f ms past beat %.0f: step 1 (note %d) %+7.2f ms after that beat, the others %+6.2f to %+6.2f ms off the 16ths, the next bar starts on note %d\n",
			            aheadMs, q0, r.empty() ? -1 : r[0].note, r.empty() ? 0.0 : (r[0].song - q0) * 60.0 / h.bpm * 1000, lo, hi, downbeat);
		}
	return 0;
}

int failures = 0;
void check(bool ok, const char *what)
{
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++failures;
}

// SYNC against a host, as hosts start, move and pause (the cases of --synclab that failed before the
// plugin became a careful DIN master: PluginProcessor.h, kSyncGap).
void syncChecks(const juce::MemoryBlock &rom)
{
	FakePlayHead ph;
	juce::Random rnd(606);
	const double rate = 48000, bpm = 125;
	auto pp = labMake(rom, ph, rate);
	auto &p = *pp;
	const auto from = [=](double q) { return [=](int64_t s) { return q + double(s) / rate * bpm / 60.0; }; };
	{
		// A 303 can miss a clock that comes with RUN and start on the next one, a clock late for the
		// whole run: about every other start did, the internal clock's phase deciding.
		double firstHi = -1e9, lo = 1e9, hi = -1e9;
		int notStep1 = 0, steps = 0;
		for (int k = 0; k < 12; ++k) {
			labStop(p, ph, 0.3 + 0.3 * rnd.nextDouble(), rate);
			LabHost h;
			h.songAt = from(0);
			const auto r = labRun(p, ph, h, 0.7);
			notStep1 += r.empty() || r[0].note != 36 ? 1 : 0;
			for (size_t i = 0; i < r.size(); ++i, ++steps) {
				const double l = labLag(r[i], bpm);
				if (i == 0)
					firstHi = std::max(firstHi, l);
				else
					lo = std::min(lo, l), hi = std::max(hi, l);
			}
		}
		std::printf("      12 starts: the first step up to %.2f ms after its 16th, the others %.2f to %.2f ms\n", firstHi, lo, hi);
		check(steps >= 12 * 5 && lo > -1.5 && hi < 1.5, "SYNC: after any start every step is within 1.5 ms of the host's 16ths");
		check(notStep1 == 0 && firstHi < 5.5, "and each start plays step 1 first, within 5.5 ms of its 16th");
	}
	{
		// A host that compensates latency runs the track ahead of its timeline: a start from a bar
		// comes with the first block already past it, by the 303's own latency and that of any plugin
		// after it (Logic; 0.3.0 waited for the next 16th then, the whole pattern a 16th late). Step 1
		// plays at once, the steps after it on the grid, and the next bar starts on step 1 again.
		bool ok = true;
		double worst = 0;
		for (double aheadMs : {1.6, 12.0, 60.0}) {
			labStop(p, ph, 0.4, rate);
			LabHost h;
			h.songAt = from(8 + aheadMs / 1000 * bpm / 60);
			const auto r = labRun(p, ph, h, 2.5);
			worst = std::max(worst, r.empty() ? 1e9 : (r[0].song - 8) * 60.0 / bpm * 1000 - aheadMs);
			bool bar = false;
			ok = ok && r.size() >= 17 && r[0].note == 36;
			for (size_t i = 1; i < r.size(); ++i) {
				ok = ok && std::abs(labLag(r[i], bpm)) < 1.5;
				bar = bar || (std::abs(r[i].song - 12) < 0.03 && r[i].note == 36);
			}
			ok = ok && bar;
		}
		std::printf("      starts 1.6, 12 and 60 ms past a bar: step 1 up to %.2f ms after the start\n", worst);
		check(ok && worst < 6.5, "a start past a bar (a host running the track ahead) plays step 1 at once, the rest on the grid, the next bar on step 1");
	}
	{
		// In a 16th's last clock there is no time to catch up: the pattern begins on the next one.
		labStop(p, ph, 0.4, rate);
		LabHost h;
		const double q = 16 + 0.25 * 5.5 / 6;
		h.songAt = from(q);
		const auto r = labRun(p, ph, h, 1.5);
		bool ok = r.size() >= 10 && r[0].note == 36 && std::abs(r[0].song - 16.25) < 0.01;
		for (const auto &x : r)
			ok = ok && std::abs(labLag(x, bpm)) < 1.5;
		check(ok, "a start in a 16th's last clock begins on the next 16th, every step on the host's grid");
	}
	{
		// The host skips ahead by something that isn't whole 16ths (a jump, or a host that stopped
		// calling the plugin for a while): the steps come back onto the 16ths.
		labStop(p, ph, 0.4, rate);
		LabHost h;
		h.songAt = from(0);
		h.suspended = [=](int64_t s) { const double t = double(s) / rate; return t >= 1.0 && t < 1.37; };
		bool ok = true;
		int after = 0;
		for (const auto &x : labRun(p, ph, h, 3.0))
			if (x.t > 1.6) {
				++after;
				ok = ok && std::abs(labLag(x, bpm)) < 1.5;
			}
		check(ok && after >= 8, "after the host's position skips off the 16ths, the steps are back on them");
	}
	{
		// Switched on while the host plays: RUN and the clocks wait for the CPU's reset.
		auto *vol = p.params().getParameter("volume");
		const float was = vol->getValue();
		bool ok = true;
		double first = 1e9;
		for (double q : {0.0, 3.17, 9.6}) {
			vol->setValueNotifyingHost(0.0f);
			labStop(p, ph, 0.2, rate);
			LabHost h;
			h.songAt = from(q);
			const bool silent = labRun(p, ph, h, 0.3).empty();
			vol->setValueNotifyingHost(was);
			h.songAt = from(q + 0.3 * bpm / 60);
			const auto r = labRun(p, ph, h, 2.0);
			ok = ok && silent && r.size() >= 8 && r[0].note == 36;
			first = std::min(first, r.empty() ? 0.0 : r[0].t);
			for (size_t i = 1; i < r.size(); ++i)
				ok = ok && std::abs(labLag(r[i], bpm)) < 1.5;
		}
		std::printf("      switched on under a playing host: the first step %.0f ms later at the soonest\n", first * 1000);
		check(ok && first > tb303::Machine::kResetSeconds, "switched on while the host plays, it starts after the reset, on step 1 and the host's 16ths");
	}
}

// SYNC: PATTERN (host/PatternNotes.h, core/patternplayer.h): a 303 for the shared checks (tests/patterns.h). A step is told by
// the gate's rise, so only the pattern `slideLast` has a slide, on its last step.
using lemus::test::PatternLab;
using lemus::test::PatternStep;
lemus::test::PatternUnit patternUnit(const juce::MemoryBlock &rom, int slideLast = -1)
{
	auto owned = std::make_unique<TB303Processor>(&rom);
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	p->params().getParameter("patterns")->setValueNotifyingHost(1.0f);
	p->prepareToPlay(PatternLab::kRate, 512);
	juce::Random r(303);
	unit.tunes.resize(64);
	for (int k = 0; k < 64; ++k) {
		std::vector<tb303::Machine::Step> steps(size_t(k == slideLast ? 4 : 3 + r.nextInt(14)));
		for (auto &s : steps) {
			s.key = uint8_t(r.nextInt(13));
			s.up = r.nextBool();
			s.accent = r.nextBool();
			unit.tunes[size_t(k)].push_back(36 + s.key + (s.up ? 12 : 0));
		}
		if (k == slideLast)
			steps.back().slide = true;
		p->writePattern(k >> 4, k >> 3 & 1, k & 7, steps);
	}
	unit.p = std::move(owned);
	unit.group = 16;
	unit.late = tb303::PatternPlayer::late(PatternLab::kRate) / PatternLab::kRate;
	unit.whole = true;
	unit.runs = [p] { return p->snapshot().running; };
	unit.keys = {[p](bool down) { if (down) p->toggleRun(); }};
	unit.steps = [p, last = false](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		const auto lines = p->snapshot().lines;
		if (lines.gate && !last)
			tell(n, lines.note);
		last = lines.gate;
	};
	return unit;
}
TB303Processor &the303(PatternLab &lab) { return static_cast<TB303Processor &>(*lab.unit.p); }
void patternChecks(const juce::MemoryBlock &rom)
{
	const auto make = [&] { return patternUnit(rom); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), make, check);
	lemus::test::patternChecks(make, check);
	constexpr double step = PatternLab::kStep;
	{
		// Over another of its group: the pattern's last step slides into the new one.
		PatternLab lab(patternUnit(rom, 18));
		std::vector<PatternStep> want;
		lab.plays(want, 18, 0.1, 8); // four steps, twice
		lab.plays(want, 29, 0.1 + 8 * step, 7);
		want.erase(want.begin() + 8); // (slid into: the gate stays up)
		want.erase(want.begin() + 4);
		check(lab.same(lab.run({{0.1, 42, true}, {0.1 + 5 * step, 53, true}, {0.1 + 6 * step, 42, false}, {0.1 + 15 * step, 53, false}}, 0.1 + 17 * step), want), "going over to another pattern keeps the slide into it");
	}
	{
		// From PATTERN WRITE in PITCH MODE, saved with the project and opened: the first note plays, and no pattern changes.
		PatternLab lab(make());
		auto &saving = the303(lab);
		const auto &tune = lab.unit.tunes[37];
		const auto press = [&](tb303::Machine::Key k) {
			saving.setKey(k, true);
			lab.run({}, 0.06);
			saving.setKey(k, false);
			lab.run({}, 0.1);
		};
		saving.params().getParameter("mode")->setValueNotifyingHost(1.0f);
		lab.run({}, 0.2);
		press(tb303::Machine::Key::Accent);
		press(tb303::Machine::Key::E);
		press(tb303::Machine::Key::PitchMode);
		const auto was = patterns(patternRam(saving));
		juce::MemoryBlock saved;
		saving.getStateInformation(saved);
		PatternLab opened(make()); // (another 303, its FUNCTION LED lit)
		auto &p = the303(opened);
		p.params().getParameter("patterns")->setValueNotifyingHost(0.0f);
		juce::Timer::callPendingTimersSynchronously();
		p.setStateInformation(saved.getData(), int(saved.getSize()));
		check(p.getLatencySamples() == saving.getLatencySamples(), "a project opened with PATTERN on tells its latency at once");
		const double t = 0.01;
		const auto r = opened.run({{t, 24 + 37, true}, {t + 6 * step, 24 + 37, false}}, 1.2);
		bool ok = p.patterns() && r.size() >= 4;
		for (size_t k = 0; k < r.size(); ++k) // (0.1 s goes on leaving PITCH MODE: the first step is late, the third on time)
			ok = ok && r[k].note == tune[k % tune.size()] && (k < 2 || std::abs(r[k].t - t - double(k) * step) < 0.0015);
		if (!ok)
			for (const auto &x : r)
				std::printf("      note %d at %.1f ms\n", x.note, x.t * 1000);
		check(ok && patterns(patternRam(p)) == was, "a project saved in PITCH MODE: its first note plays its pattern, and every pattern stays as it was");
		check(p.snapshot().pattern < 0 && !p.snapshot().running, "and it stops");
		p.setStateInformation(saved.getData(), int(saved.getSize()));
		const auto brief = opened.run({{t, 24 + 37, true}, {t + 0.03, 24 + 37, false}}, 0.6);
		check(brief.size() == 1 && brief[0].note == tune[0] && p.snapshot().pattern < 0 && !p.snapshot().running, "a note let go before FUNCTION has ended PITCH MODE plays all the same, late, and stops");
	}
	{
		// Without the ROM notes play the voice, PATTERN or not.
		TB303Processor voice(nullptr);
		voice.params().getParameter("patterns")->setValueNotifyingHost(1.0f);
		voice.prepareToPlay(48000, 512);
		juce::AudioBuffer<float> buf(2, 512);
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::noteOn(1, 40, uint8_t(100)), 0);
		voice.processBlock(buf, midi);
		check(voice.snapshot().lines.gate && !voice.patterns() && voice.getLatencySamples() == juce::roundToInt(TB303Processor::kLatencySeconds * 48000), "without the ROM PATTERN does nothing: notes play the voice");
	}
	{
		// RUN/STOP runs the 303's own clock until a note takes over; SYNC back on OFF; the power off.
		PatternLab lab(make());
		auto &p = the303(lab);
		p.toggleRun();
		const bool ran = lab.run({}, 1.0).size() > 3 && p.snapshot().running && p.snapshot().pattern < 0;
		std::vector<PatternStep> want;
		lab.plays(want, 20, 0.1, 6);
		auto r = lab.run({{0.1, 44, true}, {0.1 + 5.5 * step, 44, false}}, 1.5);
		while (!r.empty() && r.front().t < 0.1 - 0.0015) // (its own clock's, up to the note)
			r.erase(r.begin());
		check(ran && lab.same(r, want) && !p.snapshot().running, "RUN/STOP runs it between the notes, and a note takes over");
		p.params().getParameter("patterns")->setValueNotifyingHost(0.0f);
		const auto voice = lab.run({{0.1, 50, true}, {0.3, 50, false}}, 0.6);
		check(voice.size() == 1 && voice[0].note == 50, "with SYNC on OFF notes play the voice again");
		p.params().getParameter("patterns")->setValueNotifyingHost(1.0f);
		p.params().getParameter("volume")->setValueNotifyingHost(0.0f);
		lab.run({{0.1, 50, true}}, 0.3);
		p.params().getParameter("volume")->setValueNotifyingHost(0.7f);
		check(lab.run({}, 1.5).empty(), "a key pressed with the power off plays nothing once it is on");
		std::vector<PatternStep> again;
		lab.plays(again, 20, 0.1, 3);
		check(lab.same(lab.run({{0.1, 44, true}, {0.1 + 2.5 * step, 44, false}}, 0.8), again), "and the next one plays");
	}
}
} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI init;
	juce::MemoryBlock rom;
	juce::File(TB303_ROM_PATH).loadFileAsData(rom);
	if (argc > 1 && juce::String(argv[1]) == "--synclab")
		return syncLab(rom);
	if (argc > 1 && juce::String(argv[1]) == "--patterns") {
		patternChecks(rom);
		return failures;
	}
	if (argc > 1 && argv[1][0] == '-') { // not a folder's name
		std::fprintf(stderr, "unknown option %s\n", argv[1]);
		return 2;
	}
	const juce::File dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]) : juce::File();
	if (dir != juce::File())
		dir.createDirectory();
	const double rate = 44100;

	TB303Processor p(&rom);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	p.prepareToPlay(rate, 512);
	check(p.romLoaded(), "ROM loaded");
	{
		// The knobs read their 0-10 scale to two decimals, and typed text sets the position it reads
		// as (the parameters are 0..1: typed "5" must not be taken as the top).
		auto *cutoff = p.params().getParameter("cutoff");
		const float half = cutoff->getValueForText("5.00");
		check(cutoff->getText(0.625f, 16) == "6.25" && std::abs(half - 0.5f) < 1e-4f && cutoff->getText(half, 16) == "5.00",
		      "knobs read and type their 0-10 scale to 0.01");
	}

	// 1. Host stopped, nothing playing: silence.
	auto quiet = run(p, ph, 1.0, rate);
	check(rms(quiet, 0, quiet.getNumSamples()) < 1e-4, "silent while stopped");

	// 2. A new 303 has no patterns: every one is as PATTERN CLEAR leaves it (16 steps, all
	// rest), so the sequencer runs silently with the host.
	const auto fresh = patternRam(p);
	check(fresh.getSize() == 4 + tb303::Machine::kRamNibbles && patterns(fresh) == patterns(cleared()),
	      "a new instance has every pattern cleared");
	p.params().getParameter("sync")->setValueNotifyingHost(1.0f);
	ph.playing = true;
	ph.ppq = 0;
	auto blank = run(p, ph, 2.0, rate);
	check(rms(blank, 0, blank.getNumSamples()) < 1e-4, "a cleared pattern plays nothing");
	ph.playing = false;
	run(p, ph, 0.5, rate);

	// 2b. With a pattern in A1, host playing with SYNC on: the firmware runs it from the
	// DIN-sync clock.
	p.writePattern(0, 0, 0, tb303::parsePattern(tb303::kTestPattern));
	ph.playing = true;
	ph.ppq = 0;
	auto sync = run(p, ph, 4.0, rate);
	save(dir, "sync.wav", sync, rate);
	int loud = 0;
	for (int i = 0; i < 16; ++i)
		loud += rms(sync, int(i * 0.25 * rate), int(0.25 * rate)) > 1e-3 ? 1 : 0;
	std::printf("      sync: %d of 16 quarter-second windows have sound\n", loud);
	check(loud >= 12, "sequencer plays with host transport");
	ph.playing = false;
	run(p, ph, 0.5, rate);

	// 2c. The reported latency is the firmware's lag behind the host's grid in SYNC: the gate rises
	// that long after each 16th on average, each within the ISR's polling (1.8 ms) of that; a MIDI
	// note's gate rises that long after the note (held back by as much), so with the latency taken
	// off both sit on the grid. The first step after a start comes about 3 ms later: its clock edge
	// comes with RUN, and the firmware takes it at its next ISR, as a 303 does (docs/sequencer.md).
	{
		const double step = 60.0 / ph.bpm / 4, L = p.getLatencySamples() / rate;
		ph.playing = true;
		ph.ppq = 0;
		std::vector<double> lags;
		for (double t : gateRises(p, ph, 4.0, rate))
			lags.push_back(t - std::floor((t + 0.005) / step) * step - L);
		ph.playing = false;
		run(p, ph, 0.5, rate);
		juce::MidiBuffer notes;
		for (int k = 0; k < 8; ++k) {
			notes.addEvent(juce::MidiMessage::noteOn(1, 48, uint8_t(80)), int(std::lround((0.1 + k * 2 * step) * rate)));
			notes.addEvent(juce::MidiMessage::noteOff(1, 48), int(std::lround((0.1 + (k * 2 + 1) * step) * rate)));
		}
		std::vector<double> midiLags;
		for (double t : gateRises(p, ph, 0.1 + 18 * step, rate, &notes))
			midiLags.push_back(t - 0.1 - std::floor((t - 0.1 + 0.005) / (2 * step)) * 2 * step - L);
		double lo = 1, hi = -1, sum = 0, midiSum = 0;
		const double first = lags.empty() ? 1.0 : lags.front();
		if (!lags.empty())
			lags.erase(lags.begin());
		for (double l : lags) {
			lo = std::min(lo, l);
			hi = std::max(hi, l);
			sum += l;
		}
		for (double l : midiLags)
			midiSum += l;
		const double avg = sum / std::max<size_t>(1, lags.size()), midiAvg = midiSum / std::max<size_t>(1, midiLags.size());
		std::printf("      latency %d samples (%.2f ms); less that, the gates rise %.2f ms after the 16ths on average (%.2f to %.2f; "
		            "the first after the start %.2f), MIDI's %.2f after their notes\n",
		            p.getLatencySamples(), L * 1000, avg * 1000, lo * 1000, hi * 1000, first * 1000, midiAvg * 1000);
		check(lags.size() >= 25 && std::abs(avg) < 0.0005, "with the latency taken off, the sequencer's gates rise on the grid on average");
		check(lo > -0.0015 && hi < 0.0015, "each within 1.5 ms of it");
		check(first > 0 && first < 0.0035, "the first after the start within 3.5 ms");
		check(midiLags.size() == 8 && std::abs(midiAvg) < 0.0003, "and MIDI's gates on their notes");
	}

	// 3. MIDI note with the host stopped plays the voice; velocity 127 accents.
	p.params().getParameter("accent")->setValueNotifyingHost(1.0f);
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(64)), int(0.1 * rate));
	midi.addEvent(juce::MidiMessage::noteOff(1, 36), int(0.4 * rate));
	midi.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(127)), int(0.6 * rate));
	midi.addEvent(juce::MidiMessage::noteOff(1, 36), int(0.9 * rate));
	auto m = run(p, ph, 1.5, rate, &midi);
	save(dir, "midi.wav", m, rate);
	auto peak = [&](double t0, double len) { return double(m.getMagnitude(0, int(t0 * rate), int(len * rate))); };
	const double plain = peak(0.1, 0.1), acc = peak(0.6, 0.1);
	std::printf("      midi: plain peak %.4f, accented peak %.4f (%+.1f dB), after %.6f\n", plain, acc, 20 * std::log10(acc / plain),
	            rms(m, int(1.1 * rate), int(0.3 * rate)));
	check(plain > 1e-3, "MIDI note sounds");
	check(acc > plain * 2.0, "velocity 127 accents (louder by > 6 dB at ACCENT max)");

	// 3b. Idle: the settled voice sleeps (exact zeros, no circuit model) and a note wakes it.
	{
		run(p, ph, 6.0, rate);
		auto idle = run(p, ph, 1.0, rate);
		check(p.voiceAsleep() && idle.getMagnitude(0, 0, idle.getNumSamples()) == 0.0f, "idle: the voice sleeps and puts out exact zeros");
		const auto t0 = juce::Time::getMillisecondCounterHiRes();
		run(p, ph, 5.0, rate);
		const double asleepMs = juce::Time::getMillisecondCounterHiRes() - t0;
		juce::MidiBuffer again;
		again.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(127)), int(0.1 * rate));
		again.addEvent(juce::MidiMessage::noteOff(1, 36), int(0.4 * rate));
		auto w = run(p, ph, 1.5, rate, &again);
		const double woken = double(w.getMagnitude(0, int(0.1 * rate), int(0.1 * rate)));
		std::printf("      idle: 5 s asleep took %.0f ms to process; the note after it peaks %.4f (before: %.4f)\n", asleepMs, woken, acc);
		check(!p.voiceAsleep() || w.getMagnitude(0, int(0.1 * rate), int(0.3 * rate)) > 0, "a note wakes it");
		check(std::abs(woken / acc - 1) < 0.05, "and sounds as before (peak within 5 %)");
	}

	// 4. Internal clock: RUN/STOP with sync off.
	p.params().getParameter("sync")->setValueNotifyingHost(0.0f);
	p.toggleRun();
	auto internal = run(p, ph, 2.0, rate);
	save(dir, "internal.wav", internal, rate);
	check(rms(internal, 0, internal.getNumSamples()) > 1e-3, "RUN/STOP runs the internal clock");
	p.toggleRun();
	run(p, ph, 0.3, rate);

	// 4b. POWER SW, on VOLUME: at OFF the unit is silent and dark and takes no notes or keys;
	// switched on, the CPU starts afresh, stopped, with its pattern memory.
	{
		auto *vol = p.params().getParameter("volume");
		const float was = vol->getValue();
		p.toggleRun();
		run(p, ph, 0.5, rate);
		vol->setValueNotifyingHost(0.0f);
		juce::MidiBuffer note;
		note.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(127)), int(0.1 * rate));
		auto off = run(p, ph, 1.0, rate, &note);
		const auto s = p.snapshot();
		bool dark = !s.powered && !s.running;
		for (float l : s.leds)
			dark = dark && l == 0.0f;
		check(off.getMagnitude(0, int(0.05 * rate), off.getNumSamples() - int(0.05 * rate)) == 0.0f && dark && vol->getText(0.0f, 16) == "Off",
		      "VOLUME at OFF switches the unit off: silent, every LED dark, MIDI ignored");
		p.toggleRun(); // RUN/STOP while off does nothing
		run(p, ph, 0.1, rate);
		vol->setValueNotifyingHost(was);
		auto on = run(p, ph, 1.0, rate);
		check(p.snapshot().powered && !p.snapshot().running && rms(on, 0, on.getNumSamples()) < 1e-4, "switched on, it starts stopped");
		p.toggleRun();
		auto again = run(p, ph, 2.0, rate);
		check(rms(again, 0, again.getNumSamples()) > 1e-3, "and RUN plays the pattern memory");
		p.toggleRun();
		run(p, ph, 0.3, rate);

		// The reset holds the CPU after switch-on: dark until it ends, but for RUN, which is wired to
		// its flip-flop. RUN pressed meanwhile plays once the CPU is up.
		const auto lit = [&p] {
			const auto snap = p.snapshot();
			int n = 0;
			for (size_t l = 0; l < snap.leds.size(); ++l)
				n += l != size_t(tb303::Machine::Led::Run) && snap.leds[l] > 0.05f ? 1 : 0;
			return n;
		};
		const int before = lit();
		vol->setValueNotifyingHost(0.0f);
		run(p, ph, 0.1, rate);
		vol->setValueNotifyingHost(was);
		p.toggleRun();
		run(p, ph, tb303::Machine::kResetSeconds - 0.03, rate);
		const int held = lit();
		const bool runLit = p.snapshot().running;
		const auto woke = gateRises(p, ph, 0.5, rate);
		const int up = lit();
		std::printf("      switch-on: %d LEDs lit before, %d just before the reset ends, %d after; the first note %.0f ms after switch-on\n", before, held, up,
		            woke.empty() ? 0.0 : (tb303::Machine::kResetSeconds - 0.03 + woke[0]) * 1000);
		check(before > 0 && held == 0 && up > 0 && runLit && !woke.empty(), "switched on, it stays dark until the reset ends, then starts");
		p.toggleRun();
		run(p, ph, 0.3, rate);

		// The switch's click: a turn rests at the OFF end, either side, until it is pulled on past it.
		bool clicked = false;
		const float slack = 0.06f, rest = PowerSwitch::kRest;
		bool ok = PowerSwitch::turn(0.5f, 0.3f, slack, clicked) == 0.3f && !clicked;
		ok = ok && PowerSwitch::turn(0.1f, -0.03f, slack, clicked) == rest && !clicked && rest >= PowerSwitch::kOnFrom;
		ok = ok && PowerSwitch::turn(rest, -0.07f, slack, clicked) == 0.0f && clicked;
		ok = ok && PowerSwitch::turn(0.0f, 0.04f, slack, clicked) == 0.0f && !clicked;
		ok = ok && PowerSwitch::turn(0.0f, 0.07f, slack, clicked) == rest && clicked;
		check(ok, "VOLUME rests at its OFF end until it is pulled past the switch, off and on");

		// The same on the panel, with the mouse: down to the stop, past it, and back up.
		HardwareView view(p);
		view.setBounds(0, 0, HardwareView::kWidth, HardwareView::kHeight);
		const juce::Point<float> at(1049.2f, 206.9f); // VOLUME, 262.3 x 51.73 mm at 4 px/mm
		const auto mouse = [&](float down) {
			const auto now = juce::Time::getCurrentTime();
			return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at.translated(0, down), juce::ModifierKeys::leftButtonModifier, 1.0f,
			                        0.0f, 0.0f, 0.0f, 0.0f, &view, &view, now, at, now, 1, true);
		};
		vol->setValueNotifyingHost(0.1f); // 25 px above the end at 0.004 a px
		view.mouseDown(mouse(0));
		std::vector<float> got;
		for (float y : {10.0f, 30.0f, 38.0f, 45.0f, 35.0f, 25.0f, 5.0f}) {
			view.mouseDrag(mouse(y));
			got.push_back(vol->getValue());
		}
		view.mouseUp(mouse(5));
		std::printf("      VOLUME dragged down and back:");
		for (float v : got)
			std::printf(" %.4f", v);
		std::printf("\n");
		check(std::abs(got[0] - 0.06f) < 1e-4f && got[1] == rest && got[2] == rest && got[3] == 0.0f && got[4] == 0.0f && got[5] == rest && got[6] > 0.08f,
		      "and dragging the panel's knob does so");
		vol->setValueNotifyingHost(was);
		run(p, ph, 1.0, rate);
	}

	// 5. Stress: random knob settings with accented and sliding MIDI notes stay finite.
	{
		juce::Random rng(303);
		bool finite = true;
		const char *ids[] = {"tuning", "cutoff", "resonance", "envmod", "decay", "accent", "volume", "waveform"};
		for (int round = 0; round < 24 && finite; ++round) {
			for (const auto *id : ids)
				p.params().getParameter(id)->setValueNotifyingHost(rng.nextBool() ? (rng.nextBool() ? 1.0f : 0.0f) : rng.nextFloat());
			juce::MidiBuffer mb;
			int t = 0;
			for (int k = 0; k < 6; ++k) {
				const int note = 24 + rng.nextInt(48);
				mb.addEvent(juce::MidiMessage::noteOn(1, note, uint8_t(rng.nextBool() ? 127 : 70)), t);
				t += int(rate * (0.03 + 0.08 * rng.nextFloat()));
				if (rng.nextBool())
					mb.addEvent(juce::MidiMessage::noteOff(1, note), t);
			}
			mb.addEvent(juce::MidiMessage::allNotesOff(1), t + 100);
			auto b = run(p, ph, 0.6, rate, &mb);
			for (int i = 0; i < b.getNumSamples(); ++i)
				finite = finite && std::isfinite(b.getSample(0, i)) && std::abs(b.getSample(0, i)) < 4.0f;
		}
		check(finite, "random settings and notes stay finite and bounded");
	}

	// 6. Calibration: TM3 0.5 ms either side of the factory's ring (2 ms) moves the ring at cutoff
	// centre 0.5 ms either way.
	{
		namespace tr = tb303::trims;
		const float tm3Unit = p.params().getParameter("tm3")->getDefaultValue();
		const char *knobs[] = {"tuning", "cutoff", "resonance", "envmod", "decay", "accent", "volume", "waveform", "tm3"};
		const float vals[] = {0.5f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 0.6f, 0.0f, tm3Unit};
		for (size_t i = 0; i < std::size(knobs); ++i)
			p.params().getParameter(knobs[i])->setValueNotifyingHost(vals[i]);
		const double unitMs = 1000 / tr::tm3RingHz(tm3Unit);
		const float trims[] = {float(tr::tm3For(1000 / (unitMs + 0.5))), tm3Unit, float(tr::tm3For(1000 / (unitMs - 0.5)))};
		double hz[3];
		for (int t = 0; t < 3; ++t) {
			p.params().getParameter("tm3")->setValueNotifyingHost(trims[t]);
			juce::MidiBuffer mb;
			mb.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(64)), 0);
			auto b = run(p, ph, 0.3, rate, &mb);
			hz[t] = p.snapshot().probe.vcfHz;
			mb.clear();
			mb.addEvent(juce::MidiMessage::allNotesOff(1), 0);
			run(p, ph, 0.3, rate, &mb);
		}
		// Anticlockwise lengthens the ring (lower cutoff), clockwise shortens it.
		const double ringMs = 1000.0 / hz[1];
		std::printf("      cutoff at centre %.0f Hz; TM3 0.5 ms slower / faster %.0f / %.0f Hz\n", hz[1], hz[0], hz[2]);
		check(std::abs(hz[0] * (ringMs + 0.5) / 1000 - 1) < 0.03 && std::abs(hz[2] * (ringMs - 0.5) / 1000 - 1) < 0.03,
		      "TM3 moves the ring by 0.5 ms each way across the notes' tolerance");

		// FULL CUT OFF: full CUT OFF reaches the ring it is set to, 1.2 to 3 kHz, while cutoff
		// centre stays where TM3 puts it.
		p.params().getParameter("tm3")->setValueNotifyingHost(tm3Unit);
		auto *top = dynamic_cast<juce::RangedAudioParameter *>(p.params().getParameter("fullcutoff"));
		const float topDefault = top->getDefaultValue();
		const float tops[] = {1200, 1400, 1800, 2200, 2600, 3000};
		const int nTop = int(std::size(tops));
		std::vector<double> full, centre;
		for (int i = 0; i < nTop; ++i) {
			top->setValueNotifyingHost(top->convertTo0to1(tops[i]));
			for (float c : {1.0f, 0.5f}) {
				p.params().getParameter("cutoff")->setValueNotifyingHost(c);
				juce::MidiBuffer mb;
				mb.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(64)), 0);
				run(p, ph, 0.3, rate, &mb);
				(c > 0.75f ? full : centre).push_back(p.snapshot().probe.vcfHz);
				mb.clear();
				mb.addEvent(juce::MidiMessage::allNotesOff(1), 0);
				run(p, ph, 0.3, rate, &mb);
			}
		}
		top->setValueNotifyingHost(topDefault);
		p.params().getParameter("cutoff")->setValueNotifyingHost(0.5f);
		bool reaches = true, steady = true;
		for (int i = 0; i < nTop; ++i)
			reaches = reaches && std::abs(full[size_t(i)] / tops[i] - 1) < 0.03,
			steady = steady && std::abs(centre[size_t(i)] / centre[0] - 1) < 0.03;
		std::printf("      full CUT OFF set to");
		for (float f : tops)
			std::printf(" %.0f", double(f));
		std::printf(" Hz reaches");
		for (double f : full)
			std::printf(" %.0f", f);
		std::printf(" Hz; cutoff centre %.0f ... %.0f Hz; default %s\n", centre.front(), centre.back(),
		            top->getText(topDefault, 16).toRawUTF8());
		check(reaches && steady, "FULL CUT OFF reaches what it is set to (within 3 %) and keeps cutoff centre");

		// UNIT: a measured unit turns TM3, TM4, TM5 and FULL CUT OFF to where it has them; Factory puts
		// the factory's back.
		{
			namespace tr = tb303::trims;
			auto raw = [&](const char *id) { return double(p.params().getRawParameterValue(id)->load()); };
			auto atDefault = [&] {
				bool ok = true;
				for (const char *id : {"tm3", "tm4", "tm5", "fullcutoff", "unit"}) {
					auto *q = p.params().getParameter(id);
					ok = ok && std::abs(q->getValue() - q->getDefaultValue()) < 1e-4f;
				}
				return ok;
			};
			const bool startsFactory = atDefault() && p.unit() == tb303::Unit::Factory;
			bool all = true;
			for (int u = 1; u < tb303::kUnitCount; ++u) {
				const auto &d = tb303::unitDef(tb303::Unit(u));
				p.chooseUnit(tb303::Unit(u));
				tr::Trims t;
				t.tm3 = raw("tm3"), t.tm4 = raw("tm4"), t.tm5 = raw("tm5");
				const bool ok = p.unit() == tb303::Unit(u) && std::abs(tr::ringMs(t) - d.ringMs) < 0.01 && std::abs(tr::tuneCents(t) - d.tuneCents) < 0.2 &&
				                std::abs(tr::octaveRatio(t) - d.octave) < 2e-4 && std::abs(raw("fullcutoff") / d.fullCutOffHz - 1) < 0.002;
				std::printf("      %-24s TM3 %.2f ms, TM4 %+.1f cents, %.4f : 1, FULL CUT OFF %.0f Hz%s\n", d.name, tr::ringMs(t), tr::tuneCents(t),
				            tr::octaveRatio(t), raw("fullcutoff"), ok ? "" : "  <- off");
				all = all && ok;
			}
			p.chooseUnit(tb303::Unit::Factory);
			check(startsFactory && all && atDefault(), "UNIT turns the trimmers and FULL CUT OFF to each unit's, and Factory puts the factory's back");
		}

		// The unit stays stable over a long run at full cutoff and resonance, at both ends of
		// TM3's tolerance and the unit's: no slow
		// (~6 Hz) oscillation building up in the resonance loop's high-passes. Eight loops of
		// an acid line; the energy under 12 Hz after the first loop stays 20 dB under the total. Stable
		// calibrations read -30 to -32 dB here (the notes' own low end; model 3's RESONANCE stop takes the
		// total 1 dB down, not the slow part), unstable ones (Q21 beta 600-1000) -7 to -11 as it builds up.
		const float acid[] = {0.5f, 1.0f, 1.0f, 0.6f, 0.4f, 0.8f, 0.6f, 0.0f, 0.5f};
		for (size_t i = 0; i < std::size(knobs); ++i)
			p.params().getParameter(knobs[i])->setValueNotifyingHost(acid[i]);
		const struct { int line, note, len; bool acc; } pat[] = {
			{0, 31, 1, false}, {4, 43, 2, false}, {8, 39, 2, true}, {12, 24, 2, true},
			{16, 51, 2, false}, {20, 53, 2, false}, {24, 34, 1, false}, {28, 24, 2, false}};
		const double lineSec = 60.0 / 125 / 8;
		const int loopLen = int(32 * lineSec * rate), loops = 8;
		for (int t = 0; t < 3; ++t) {
			p.params().getParameter("tm3")->setValueNotifyingHost(trims[t]);
			juce::MidiBuffer mb;
			for (int l = 0; l < loops; ++l)
				for (const auto &n : pat) {
					const int on = l * loopLen + int(n.line * lineSec * rate);
					mb.addEvent(juce::MidiMessage::noteOn(1, n.note, uint8_t(n.acc ? 127 : 64)), on);
					mb.addEvent(juce::MidiMessage::noteOff(1, n.note), on + int(n.len * lineSec * rate) - 1);
				}
			auto b = run(p, ph, loops * loopLen / rate, rate, &mb);
			// Two cascaded one-pole low-passes at 12 Hz.
			const double a = 1 - std::exp(-2 * juce::MathConstants<double>::pi * 12 / rate);
			double y1 = 0, y2 = 0, lo = 0, all = 0;
			for (int i = 0; i < b.getNumSamples(); ++i) {
				const double x = b.getSample(0, i);
				y1 += a * (x - y1);
				y2 += a * (y1 - y2);
				if (i >= loopLen)
					lo += y2 * y2, all += x * x;
			}
			const double ratio = 10 * std::log10(lo / std::max(all, 1e-30));
			const double ms = 1e3 / tr::tm3RingHz(trims[t]);
			std::printf("      TM3 at %.1f ms, 8 loops: energy under 12 Hz %+.1f dB\n", ms, ratio);
			check(ratio < -20, ("stays stable over a long run with TM3 at " + juce::String(ms, 1) + " ms").toRawUTF8());
		}
		p.params().getParameter("tm3")->setValueNotifyingHost(tm3Unit);
	}

	// 6b. The other trimmers (SERVICE): at their defaults the unit is on the notes' spec (A at
	// 110 Hz, octaves 2:1, 300 BPM at full TEMPO); turned, each moves what core/trims.h says.
	{
		namespace tr = tb303::trims;
		auto setP = [&](const char *id, float v) { p.params().getParameter(id)->setValueNotifyingHost(v); };
		auto def = [&](const char *id) { return p.params().getParameter(id)->getDefaultValue(); };
		auto hold = [&](int note) {
			juce::MidiBuffer mb;
			mb.addEvent(juce::MidiMessage::noteOn(1, note, uint8_t(64)), 0);
			run(p, ph, 0.15, rate, &mb);
			const auto snap = p.snapshot();
			mb.clear();
			mb.addEvent(juce::MidiMessage::allNotesOff(1), 0);
			run(p, ph, 0.05, rate, &mb);
			return snap;
		};
		setP("tuning", 0.5f);
		const double a = hold(45).probe.vcoHz, c2 = hold(36).probe.vcoHz, c3 = hold(48).probe.vcoHz;
		std::printf("      defaults: A %.4f Hz, C3 : C2 %.5f\n", a, c3 / c2);
		check(std::abs(a - 110) < 1e-3 && std::abs(c3 / c2 - 2) < 1e-5, "default trims: A is 110 Hz and the octave 2:1");

		// TM5 wider, TM4 back to 110 Hz at A as the notes' procedure goes: the octave is the trims'.
		tr::Trims t;
		t.tm5 = 0.5;
		double lo = 0, hi = 1;
		for (int i = 0; i < 60; ++i) {
			t.tm4 = 0.5 * (lo + hi);
			(tr::aHz(t) < 110 ? lo : hi) = t.tm4;
		}
		setP("tm5", float(t.tm5));
		setP("tm4", float(t.tm4));
		t.tm4 = double(float(t.tm4)); // as the parameter holds it
		const double a5 = hold(45).probe.vcoHz, lo5 = hold(36).probe.vcoHz, hi5 = hold(48).probe.vcoHz;
		std::printf("      TM5 %.2f, TM4 %.4f: A %.3f Hz, C3 : C2 %.4f (trims %.4f)\n", t.tm5, t.tm4, a5, hi5 / lo5, tr::octaveRatio(t));
		check(std::abs(a5 - tr::aHz(t)) < 0.01 && std::abs(hi5 / lo5 / tr::octaveRatio(t) - 1) < 1e-4 && hi5 / lo5 > 2.02,
		      "TM5 widens the octave and TM4 brings A back, as the trims say");
		setP("tm4", def("tm4"));
		setP("tm5", def("tm5"));

		// TM6: CV OUT's octave is its reference; the pitch follows.
		setP("tm6", 0.6f);
		const auto s6 = hold(45);
		t = {};
		t.tm6 = double(0.6f);
		std::printf("      TM6 0.6: CV OUT %.4f V per octave, A %.3f Hz (trims %.3f)\n", s6.cvRef, s6.probe.vcoHz, tr::aHz(t));
		check(std::abs(s6.cvRef - 1.01) < 1e-6 && std::abs(s6.probe.vcoHz - tr::aHz(t)) < 0.01, "TM6 scales CV OUT and moves the pitch with it");
		setP("tm6", def("tm6"));

		// TM1: TEMPO full clockwise is 300 BPM trimmed, slower with more R18 + TM1.
		setP("tempo", 1.0f);
		run(p, ph, 0.02, rate);
		const double bpm0 = p.snapshot().bpm;
		setP("tm1", 0.75f);
		run(p, ph, 0.02, rate);
		const double bpm1 = p.snapshot().bpm;
		std::printf("      TEMPO full clockwise: %.1f BPM, TM1 0.75: %.1f BPM\n", bpm0, bpm1);
		check(std::abs(bpm0 - 300) < 1e-6 && std::abs(bpm1 - 300 / tr::tempoRScale(0.75)) < 1e-3, "TM1 sets how fast full TEMPO goes");
		setP("tm1", def("tm1"));
		setP("tempo", def("tempo"));
	}

	// 6c. A new instance is at the factory's trim, and stays there through a session's save and load.
	{
		auto same = [](const tb303::trims::Trims &a, const tb303::trims::Trims &b) {
			return a.tm1 == b.tm1 && a.tm2 == b.tm2 && a.tm3 == b.tm3 && a.tm4 == b.tm4 && a.tm5 == b.tm5 && a.tm6 == b.tm6;
		};
		TB303Processor fresh(&rom);
		juce::MemoryBlock st;
		fresh.getStateInformation(st);
		TB303Processor reloaded(&rom);
		reloaded.setStateInformation(st.getData(), int(st.getSize()));
		const auto t = reloaded.trims();
		std::printf("      reloaded trims %.9f %.9f %.9f %.9f %.9f %.9f\n", t.tm1, t.tm2, t.tm3, t.tm4, t.tm5, t.tm6);
		check(same(fresh.trims(), TB303Processor::trimDefaults()) && same(t, TB303Processor::trimDefaults()), "a new instance is at factory trim, also after save and load");
	}

	// 6d. A session reopens as the unit was, not as at power-on: pattern 4 (key F) selected in
	// PATTERN PLAY is still selected (the firmware keeps it in the CPU's own RAM, which a power-on
	// clears). Notes heard while running, sampled every block with the gate high.
	{
		auto notesRunning = [&](TB303Processor &u) {
			std::set<int> notes;
			u.toggleRun();
			for (int b = 0; b < int(2.0 * rate / 512); ++b) {
				run(u, ph, 512 / rate, rate);
				if (const auto s = u.snapshot(); s.lines.gate)
					notes.insert(s.lines.note);
			}
			u.toggleRun();
			run(u, ph, 0.3, rate);
			return notes;
		};
		p.params().getParameter(TB303Processor::kModeId)->setValueNotifyingHost(2.0f / 3.0f); // PATTERN PLAY
		p.writePattern(0, 0, 3, tb303::parsePattern("G G G G G G G G G G G G G G G G"));
		run(p, ph, 0.3, rate);
		const auto first = notesRunning(p);
		p.setKey(tb303::Machine::Key::F, true);
		run(p, ph, 0.1, rate);
		p.setKey(tb303::Machine::Key::F, false);
		run(p, ph, 0.1, rate);
		const auto fourth = notesRunning(p);
		check(fourth.size() == 1 && first.size() > 1, "key F selects pattern 4 (one note, pattern 1 has several)");
		juce::MemoryBlock st;
		p.getStateInformation(st);
		if (dir != juce::File()) // for a built plugin's check (a host loading it as a session)
			dir.getChildFile("pattern4.state").replaceWithData(st.getData(), st.getSize());
		TB303Processor reopened(&rom);
		reopened.setPlayHead(&ph);
		reopened.prepareToPlay(rate, 512);
		reopened.setStateInformation(st.getData(), int(st.getSize()));
		run(reopened, ph, 0.3, rate);
		const auto after = notesRunning(reopened);
		check(after == fourth, "a reopened session still has pattern 4 selected");
		check(!reopened.snapshot().running, "and opens stopped");

		// Saved while the host played it (an autosave), with a note sounding: it reopens stopped
		// and silent, with no note left hanging, and plays pattern 4 when the host plays.
		p.params().getParameter("sync")->setValueNotifyingHost(1.0f);
		ph.playing = true;
		ph.ppq = 0;
		run(p, ph, 1.0, rate);
		for (int b = 0; b < 200 && !p.snapshot().lines.gate; ++b)
			run(p, ph, 64 / rate, rate);
		const bool sounding = p.snapshot().lines.gate;
		juce::MemoryBlock mid;
		p.getStateInformation(mid);
		ph.playing = false;
		run(p, ph, 0.5, rate);
		TB303Processor fromMid(&rom);
		fromMid.setPlayHead(&ph);
		fromMid.prepareToPlay(rate, 512);
		fromMid.setStateInformation(mid.getData(), int(mid.getSize()));
		const auto opened = run(fromMid, ph, 1.0, rate);
		check(sounding && !fromMid.snapshot().running && !fromMid.snapshot().lines.gate &&
		          rms(opened, int(0.5 * rate), int(0.5 * rate)) < 1e-4,
		      "saved mid-note while the host played: reopens stopped, silent, no note hanging");
		ph.playing = true;
		ph.ppq = 0;
		std::set<int> notes;
		for (int b = 0; b < int(2.0 * rate / 512); ++b) {
			run(fromMid, ph, 512 / rate, rate);
			if (const auto s = fromMid.snapshot(); s.lines.gate)
				notes.insert(s.lines.note);
		}
		ph.playing = false;
		run(fromMid, ph, 0.3, rate);
		check(notes == fourth, "and plays pattern 4 when the host plays");
		p.params().getParameter("sync")->setValueNotifyingHost(0.0f);
	}

	// 7. State round trip, including pattern memory.
	p.params().getParameter("cutoff")->setValueNotifyingHost(0.123f);
	juce::MemoryBlock state;
	p.getStateInformation(state);
	TB303Processor q(&rom);
	q.setStateInformation(state.getData(), int(state.getSize()));
	check(std::abs(q.params().getParameter("cutoff")->getValue() - 0.123f) < 1e-3, "parameters restore");
	const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	check(xml != nullptr && xml->getIntAttribute("model") == TB303Processor::kModelVersion &&
	          q.modelVersion() == TB303Processor::kModelVersion,
	      "the session records the model version");
	{
		// A session saved by model 1 (to 0.2.8) keeps model 1 as UNIT's Factory v1, and the FULL CUT OFF it
		// saved; a new instance is the latest model at the FULL CUT OFF it ships with.
		auto old = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		old->setAttribute("model", 1);
		juce::MemoryBlock oldState;
		juce::AudioProcessor::copyXmlToBinary(*old, oldState);
		TB303Processor r(&rom);
		check(std::abs(r.params().getRawParameterValue("fullcutoff")->load() - 2300.0f) < 1.0f,
		      "a new instance starts at FULL CUT OFF 2.3 kHz");
		check(std::isinf(r.getTailLengthSeconds()), "an endless tail: hosts keep running its sequencer");
		r.setStateInformation(oldState.getData(), int(oldState.getSize()));
		check(r.modelVersion() == 1 && r.unit() == tb303::Unit::FactoryV1, "a session saved by model 1 stays model 1: it loads with Factory v1");
		old->removeAttribute("model");
		juce::AudioProcessor::copyXmlToBinary(*old, oldState);
		r.setStateInformation(oldState.getData(), int(oldState.getSize()));
		check(r.modelVersion() == 1 && r.unit() == tb303::Unit::FactoryV1, "a session saved before model versions is model 1 (Factory v1)");
		// One with a real unit keeps it, on the latest model; one saved now keeps Factory.
		old->setAttribute("model", 2);
		if (auto *u = old->getChildByAttribute("id", "unit"))
			u->setAttribute("value", int(tb303::Unit::DinSync));
		juce::AudioProcessor::copyXmlToBinary(*old, oldState);
		r.setStateInformation(oldState.getData(), int(oldState.getSize()));
		const bool real = r.unit() == tb303::Unit::DinSync && r.modelVersion() == TB303Processor::kModelVersion;
		// One saved with AV, which UNIT's list no longer has, keeps AV.
		if (auto *u = old->getChildByAttribute("id", "unit"))
			u->setAttribute("value", int(tb303::Unit::AcidvoiceTb303));
		juce::AudioProcessor::copyXmlToBinary(*old, oldState);
		r.setStateInformation(oldState.getData(), int(oldState.getSize()));
		check(r.unit() == tb303::Unit::AcidvoiceTb303 && tb303::unitPlace(r.unit()) < 0 && r.modelVersion() == TB303Processor::kModelVersion,
		      "a session saved with AV, which isn't in the list any more, keeps it");
		r.setStateInformation(state.getData(), int(state.getSize()));
		check(real && r.unit() == tb303::Unit::Factory && r.modelVersion() == TB303Processor::kModelVersion,
		      "a session saved with a real unit keeps it, on the latest model; one saved now keeps Factory");
	}
	{
		// Model 3: VOLUME doesn't move where the VCA saturates, so a full accent stands as far over a
		// plain note at VOLUME 10 as at 7 (the jack's negative spikes, where the VCA's top shows). A
		// session saved by model 2 keeps its accent ~1 dB lower at 10.
		ph.playing = false;
		auto saved = [&](int model) {
			auto u = std::make_unique<TB303Processor>(&rom);
			u->setPlayHead(&ph);
			u->prepareToPlay(rate, 512);
			auto x = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
			x->setAttribute("model", model);
			juce::MemoryBlock b;
			juce::AudioProcessor::copyXmlToBinary(*x, b);
			u->setStateInformation(b.getData(), int(b.getSize()));
			for (const char *id : {"cutoff", "resonance", "envmod", "decay"})
				u->params().getParameter(id)->setValueNotifyingHost(0.5f);
			u->params().getParameter("accent")->setValueNotifyingHost(1.0f);
			return u;
		};
		auto lift = [&](TB303Processor &u, float volume) {
			u.params().getParameter("volume")->setValueNotifyingHost(volume);
			juce::MidiBuffer mb;
			mb.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(64)), int(0.3 * rate));
			mb.addEvent(juce::MidiMessage::noteOff(1, 36), int(0.6 * rate));
			mb.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(127)), int(0.8 * rate));
			mb.addEvent(juce::MidiMessage::noteOff(1, 36), int(1.1 * rate));
			const auto b = run(u, ph, 1.6, rate, &mb);
			auto low = [&](double t0) { return -double(b.findMinMax(0, int(t0 * rate), int(0.1 * rate)).getStart()); };
			return 20 * std::log10(low(0.8) / low(0.3));
		};
		const auto now = saved(TB303Processor::kModelVersion), two = saved(2);
		const double now7 = lift(*now, 0.7f), now10 = lift(*now, 1.0f), two7 = lift(*two, 0.7f), two10 = lift(*two, 1.0f);
		std::printf("      a full accent's spikes over a plain note's at VOLUME 7 / 10: %+.2f / %+.2f dB (model 2: %+.2f / %+.2f)\n", now7, now10, two7, two10);
		check(two->modelVersion() == 2 && two->unit() == tb303::Unit::FactoryV2 && two7 - two10 > 0.5,
		      "a session saved by model 2 stays model 2, as Factory v2 (its accents flatten sooner at full VOLUME)");
		check(std::abs(now7 - now10) < 0.2, "VOLUME doesn't move how far an accent stands over a plain note");
	}
	{
		// Model 4: CUT OFF opens from the start of its turn, where models 2 and 3 did nothing over its first
		// 18 %. A session saved by model 3 keeps that, as Factory v3. How bright a note is: its slope's level
		// against its own (RESONANCE full, ENV MOD 0), at CUT OFF 0 and 1.5 of the dial.
		ph.playing = false;
		auto bright = [&](int model, float cutoff, tb303::Unit &unit) {
			auto u = std::make_unique<TB303Processor>(&rom);
			u->setPlayHead(&ph);
			u->prepareToPlay(rate, 512);
			auto x = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
			x->setAttribute("model", model);
			juce::MemoryBlock b;
			juce::AudioProcessor::copyXmlToBinary(*x, b);
			u->setStateInformation(b.getData(), int(b.getSize()));
			unit = u->unit();
			for (auto [id, v] : {std::pair{"cutoff", cutoff}, {"resonance", 1.0f}, {"envmod", 0.0f}, {"decay", 0.5f}, {"accent", 0.0f}, {"volume", 0.7f}})
				u->params().getParameter(id)->setValueNotifyingHost(v);
			juce::MidiBuffer mb;
			mb.addEvent(juce::MidiMessage::noteOn(1, 36, uint8_t(64)), int(0.1 * rate));
			mb.addEvent(juce::MidiMessage::noteOff(1, 36), int(0.5 * rate));
			const auto out = run(*u, ph, 0.6, rate, &mb);
			double s = 0, d = 0;
			for (int i = int(0.15 * rate); i < int(0.45 * rate); ++i) {
				const double a = out.getSample(0, i), p = out.getSample(0, i - 1);
				s += a * a;
				d += (a - p) * (a - p);
			}
			return 10 * std::log10(d / s);
		};
		tb303::Unit u4, u3, unused;
		const double now0 = bright(TB303Processor::kModelVersion, 0.0f, u4), now15 = bright(TB303Processor::kModelVersion, 0.15f, unused);
		const double v3_0 = bright(3, 0.0f, u3), v3_15 = bright(3, 0.15f, unused);
		std::printf("      CUT OFF 0 -> 1.5 brightens a note by %+.2f dB (model 3: %+.2f dB)\n", now15 - now0, v3_15 - v3_0);
		check(u4 == tb303::Unit::Factory && now15 - now0 > 0.5, "CUT OFF opens from the start of its turn");
		check(u3 == tb303::Unit::FactoryV3 && std::abs(v3_15 - v3_0) < 0.2,
		      "a session saved by model 3 stays model 3, as Factory v3 (CUT OFF dead over its first 18 %)");
	}
	juce::MemoryBlock state2;
	q.getStateInformation(state2);
	check(state2.getSize() > 3000, "state carries pattern memory");

	// The standalone app has no transport: SYNC on the bar goes OFF, PATTERN, and a session's HOST goes off as it
	// loads; RUN/STOP runs the 303 on its own clock. In a DAW it goes OFF, HOST, PATTERN. With OUT_DIR, the
	// panels as the app and a DAW draw them (panel-app.png, panel-daw.png).
	{
		juce::MemoryBlock synced; // saved in a DAW with SYNC on
		{
			TB303Processor a(&rom);
			a.params().getParameter("sync")->setValueNotifyingHost(1.0f);
			a.getStateInformation(synced);
		}
		auto syncOn = [](TB303Processor &u) { return u.params().getRawParameterValue("sync")->load() > 0.5f; };
		auto click = [](HardwareView &v, float x) {
			const juce::Point<float> at(x, HardwareView::kPanelHeight + HardwareView::kBarHeight / 2.0f);
			const auto now = juce::Time::getCurrentTime();
			const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f,
			                         0.0f, 0.0f, &v, &v, now, at, now, 1, false);
			v.mouseDown(e);
			v.mouseUp(e);
		};
		auto shot = [&](HardwareView &v, const char *name) {
			if (dir == juce::File())
				return;
			auto f = dir.getChildFile(name);
			f.deleteFile();
			juce::FileOutputStream os(f);
			juce::PNGImageFormat().writeImageToStream(v.createComponentSnapshot(v.getLocalBounds(), true, 1.0f), os);
		};
		using Bar = lemus::panel::Bar;
		{
			TB303Processor d(&rom);
			d.setStateInformation(synced.getData(), int(synced.getSize()));
			HardwareView v(d);
			v.setBounds(0, 0, HardwareView::kWidth, HardwareView::kHeight);
			shot(v, "panel-daw.png");
			const bool loaded = syncOn(d);
			const juce::Point<float> button(Bar::kLeft + Bar::kSyncList / 2, HardwareView::kPanelHeight + HardwareView::kBarHeight / 2.0f);
			lemus::test::clickOn(v, button);
			shot(v, "panel-sync.png");
			lemus::test::clickOn(v, button);
			lemus::test::syncListChecks(d, v, button, {"OFF", "HOST", "PATTERN"}, check);
			lemus::test::pickSync(v, button, "PATTERN");
			shot(v, "panel-patterns.png");
			if (dir != juce::File()) {
				const float help = Bar(HardwareView::kWidth, HardwareView::kPanelHeight, HardwareView::kBarHeight).help().getCentreX();
				click(v, help);
				shot(v, "panel-help.png");
				click(v, help);
			}
			check(loaded, "in a DAW: a session's SYNC stays on HOST");
		}
		// as the app: the plugin's type while it runs
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
		{
			TB303Processor s(&rom);
			FakePlayHead none; // the app's: never playing
			s.setPlayHead(&none);
			s.prepareToPlay(rate, 512);
			s.setStateInformation(synced.getData(), int(synced.getSize()));
			check(!syncOn(s), "standalone: a session's SYNC: HOST goes off as it loads");
			s.toggleRun();
			run(s, none, 1.0, rate);
			const bool ran = s.snapshot().running;
			s.toggleRun();
			run(s, none, 0.2, rate);
			check(ran && !s.snapshot().running, "standalone: RUN/STOP runs the 303 on its own clock");
			HardwareView v(s);
			v.setBounds(0, 0, HardwareView::kWidth, HardwareView::kHeight);
			shot(v, "panel-app.png");
			click(v, HardwareView::kWidth / 2.0f); // the status line
			check(!syncOn(s) && !v.service(), "standalone: a click on the status line changes nothing");
			lemus::test::syncListChecks(s, v, {Bar::kLeft + Bar::kSyncList / 2, HardwareView::kPanelHeight + HardwareView::kBarHeight / 2.0f}, {"OFF", "PATTERN"}, check);
		}
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
	}

	{ // a damaged state: the RAM's address is in the RAM, the note one the D/A gives
		tb303::Machine m;
		m.setRom(static_cast<const uint8_t *>(rom.getData()), rom.getSize());
		m.powerOn();
		auto state = m.saveState();
		// its end: the RAM's address (three ports, then the two bytes of it), its data, four ports, the D/A's code, the lines
		constexpr size_t kEnd = 3 + 2 + 1 + 4 + sizeof(int) + sizeof(tb303::CpuLines);
		std::fill(state.end() - long(kEnd), state.end(), uint8_t(0x7f));
		const bool took = m.loadState(state);
		const auto as = m.saveState();
		uint16_t address = 0;
		std::memcpy(&address, as.data() + as.size() - kEnd + 3, sizeof address);
		check(took && address < tb303::Machine::kRamNibbles && m.lines().note >= 0 && m.lines().note < 128 && m.dacCode() < 64,
		      "a damaged state: the RAM's address is in the RAM, the note one there is");
	}

	syncChecks(rom);
	patternChecks(rom);
	std::printf("%s\n", failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
