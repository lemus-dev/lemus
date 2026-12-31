// Headless plugin test: runs SH101Processor without a host and checks what a host would see.
//   plugintest [--quick] [OUT_DIR]   (writes WAVs of some runs when OUT_DIR is given)
//   plugintest --patterns            (SYNC: PATTERN alone)
//   plugintest --panel OUT.png [SCALE] [off|voice|keys|held|pattern|sync|app|app-keys] [--artwork PACK.svg]   (draws the hardware view)
// Exits non-zero if any check fails.
#include "HardwareView.h"
#include "PanelData.h"
#include "PluginProcessor.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <algorithm>

namespace {
// The CPU's mask ROM, from the private folder (SH101_ROM_PATH, set by machine.cmake).
const juce::MemoryBlock &sh101Rom()
{
	static const juce::MemoryBlock rom = [] {
		juce::MemoryBlock b;
		juce::File(SH101_ROM_PATH).loadFileAsData(b);
		return b;
	}();
	return rom;
}
} // namespace

#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <cmath>
#include <cstring>
#include <set>
#include <cstdio>
#include <functional>
#include <random>
#include <utility>

namespace {
using Id = SH101Processor::Id;
using Button = sh101::Machine::Button;

int g_failures = 0;
bool g_quick = false;
juce::File g_outDir;

void check(bool ok, const char *what, const juce::String &detail = {})
{
	std::printf("  %s %s%s%s\n", ok ? "ok  " : "FAIL", what, detail.isEmpty() ? "" : ": ", detail.toRawUTF8());
	if (!ok)
		++g_failures;
}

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

void setParam(SH101Processor &p, const char *id, double v)
{
	auto *param = p.params().getParameter(id);
	if (auto *c = dynamic_cast<juce::AudioParameterChoice *>(param))
		param->setValueNotifyingHost(c->convertTo0to1(float(v)));
	else
		param->setValueNotifyingHost(param->convertTo0to1(float(v)));
}

// Runs the processor for `seconds`, calling `perBlock` before each block (it may add MIDI and
// move the play head). Returns the left channel. `onBlock` sees the snapshot after each block.
struct Runner {
	SH101Processor &p;
	FakePlayHead head;
	double rate;
	int block;
	double time = 0;

	// settled: the unit as switched on long ago, past jack board A's power-on mute.
	Runner(SH101Processor &proc, double r = 44100, int b = 64, bool settled = true) : p(proc), rate(r), block(b)
	{
		if (settled)
			p.settlePower();
		p.setPlayHead(&head);
		p.setRateAndBufferSizeDetails(rate, block);
		p.prepareToPlay(rate, block);
	}

	std::vector<float> run(double seconds, const std::function<void(juce::MidiBuffer &, double t, int n)> &perBlock = {},
	                       const std::function<void(const SH101Processor::Snapshot &, double t)> &onBlock = {},
	                       const std::function<int()> &nextBlockSize = {})
	{
		std::vector<float> out;
		const int total = int(seconds * rate);
		juce::AudioBuffer<float> buf(2, std::max(block, 4096));
		int done = 0;
		while (done < total) {
			const int n = std::min(nextBlockSize ? nextBlockSize() : block, total - done);
			buf.setSize(2, n, false, false, true);
			buf.clear();
			juce::MidiBuffer midi;
			if (perBlock)
				perBlock(midi, time, n);
			p.processBlock(buf, midi);
			out.insert(out.end(), buf.getReadPointer(0), buf.getReadPointer(0) + n);
			if (head.playing)
				head.ppq += n / rate * head.bpm / 60.0;
			time += n / rate;
			done += n;
			if (onBlock)
				onBlock(p.snapshot(), time);
		}
		return out;
	}
};

bool allFinite(const std::vector<float> &x, float limit = 4.0f)
{
	for (float v : x)
		if (!std::isfinite(v) || std::abs(v) > limit)
			return false;
	return true;
}

double rms(const std::vector<float> &x, size_t from, size_t n)
{
	double s = 0;
	n = std::min(n, x.size() > from ? x.size() - from : 0);
	for (size_t i = from; i < from + n; ++i)
		s += double(x[i]) * x[i];
	return n ? std::sqrt(s / double(n)) : 0;
}

// Fundamental by normalised autocorrelation over [from, from + n), searching 20 Hz - 5 kHz.
double pitch(const std::vector<float> &x, size_t from, size_t n, double rate)
{
	if (from + n > x.size())
		return 0;
	std::vector<double> s(x.begin() + long(from), x.begin() + long(from + n));
	double mean = 0;
	for (double v : s)
		mean += v;
	mean /= double(n);
	for (double &v : s)
		v -= mean;
	const int minLag = int(rate / 5000), maxLag = std::min(int(rate / 20), int(n / 2));
	std::vector<double> r(size_t(maxLag + 1), 0.0);
	for (int lag = minLag; lag <= maxLag; ++lag) {
		double a = 0, e0 = 0, e1 = 0;
		for (size_t i = 0; i + size_t(lag) < n; ++i) {
			a += s[i] * s[i + size_t(lag)];
			e0 += s[i] * s[i];
			e1 += s[i + size_t(lag)] * s[i + size_t(lag)];
		}
		r[size_t(lag)] = a / std::sqrt(e0 * e1 + 1e-30);
	}
	// First peak above 0.9 of the maximum (avoids octave errors on rich waves).
	double best = 0;
	for (int lag = minLag; lag <= maxLag; ++lag)
		best = std::max(best, r[size_t(lag)]);
	for (int lag = minLag + 1; lag < maxLag; ++lag) {
		const double v = r[size_t(lag)];
		if (v >= 0.9 * best && v >= r[size_t(lag - 1)] && v >= r[size_t(lag + 1)]) {
			const double a = r[size_t(lag - 1)], b = v, c = r[size_t(lag + 1)];
			const double d = 0.5 * (a - c) / (a - 2 * b + c);
			return rate / (lag + d);
		}
	}
	return 0;
}

double cents(double hz, double ref) { return hz > 0 ? 1200 * std::log2(hz / ref) : 1e9; }

void writeWav(const char *name, const std::vector<float> &x, double rate)
{
	if (g_outDir == juce::File())
		return;
	const auto file = g_outDir.getChildFile(name);
	file.deleteFile();
	juce::WavAudioFormat wav;
	std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());
	if (!stream)
		return;
	auto w = wav.createWriterFor(stream, juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
	if (!w)
		return;
	const float *ch[] = {x.data()};
	w->writeFromFloatArrays(ch, 1, int(x.size()));
}

// A plain patch: saw only, filter open, gate VCA, so pitch and timing are easy to read.
void plainPatch(SH101Processor &p)
{
	setParam(p, Id::sawLevel, 1);
	setParam(p, Id::pulseLevel, 0);
	setParam(p, Id::subLevel, 0);
	setParam(p, Id::noiseLevel, 0);
	setParam(p, Id::vcfFreq, 1);
	setParam(p, Id::vcfRes, 0);
	setParam(p, Id::vcfEnv, 0);
	setParam(p, Id::vcfKybd, 0);
	setParam(p, Id::vcfMod, 0);
	setParam(p, Id::vcoMod, 0);
	setParam(p, Id::vcaMode, 1);
	setParam(p, Id::range, 1);
	setParam(p, Id::transpose, 1);
	setParam(p, Id::tune, 0.5);
	setParam(p, Id::portaMode, 2);
	setParam(p, Id::volume, 0.8);
}

double midiHz(int note, double a4 = 442.0) { return a4 * std::pow(2.0, (note - 69) / 12.0); }

void testPitch()
{
	std::printf("MIDI pitch (RANGE 8', TRANSPOSE M, calibrated to A4 = 442 Hz)\n");
	for (int note : {41, 53, 60, 69, 84, 96}) {
		SH101Processor p(&sh101Rom());
		plainPatch(p);
		p.setCalibrationOverride(sh101::Calibration::serviceNotes());
		Runner r(p);
		const auto x = r.run(0.6, [&](juce::MidiBuffer &m, double t, int) {
			if (t == 0)
				m.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8(100)), 0);
		});
		const double hz = pitch(x, size_t(0.3 * r.rate), 8192, r.rate);
		const double c = cents(hz, midiHz(note));
		check(std::abs(c) < 10, juce::String("note " + juce::String(note)).toRawUTF8(),
		      juce::String(hz, 2) + " Hz, " + juce::String(c, 1) + " cents");
	}
}

void testRepeatedNotes()
{
	std::printf("Repeated notes back to back (16ths at 140 BPM, no gap)\n");
	SH101Processor p(&sh101Rom());
	plainPatch(p);
	Runner r(p, 44100, 32);
	const double step = 60.0 / 140 / 4;
	int rises = 0;
	bool last = false;
	int sent = 0;
	r.run(16 * step + 0.3, [&](juce::MidiBuffer &m, double t, int n) {
		for (int i = 0; i < n; ++i) {
			const double ts = t + i / r.rate;
			const int k = int(ts / step);
			if (k < 16 && k >= sent) {
				if (k > 0)
					m.addEvent(juce::MidiMessage::noteOff(1, 48), i);
				m.addEvent(juce::MidiMessage::noteOn(1, 48, juce::uint8(100)), i);
				sent = k + 1;
			}
			if (k == 16 && sent == 16) {
				m.addEvent(juce::MidiMessage::noteOff(1, 48), i);
				sent = 17;
			}
		}
	}, [&](const SH101Processor::Snapshot &s, double) {
		if (s.lines.gate && !last)
			++rises;
		last = s.lines.gate;
	});
	check(rises == 16, "16 gates", juce::String(rises) + " gate starts");
}

void testSyncArpeggio()
{
	std::printf("Host sync: ARP UP on three held notes follows the host's 16ths\n");
	SH101Processor p(&sh101Rom());
	plainPatch(p);
	setParam(p, Id::sync, 1);
	setParam(p, Id::clockDiv, 3);
	Runner r(p, 48000, 64);
	r.head.bpm = 120;
	std::vector<std::pair<double, int>> changes;
	int lastKcv = -1;
	r.run(0.3, [&](juce::MidiBuffer &m, double t, int) {
		if (t == 0) {
			p.setButton(Button::ArpUp, true);
			for (int n : {53, 57, 60})
				m.addEvent(juce::MidiMessage::noteOn(1, n, juce::uint8(100)), 0);
		}
		if (t > 0.1)
			p.setButton(Button::ArpUp, false);
	});
	r.head.playing = true;
	r.head.ppq = 0;
	const double t0 = r.time;
	r.run(2.0, {}, [&](const SH101Processor::Snapshot &s, double t) {
		if (s.lines.kcv != lastKcv) {
			changes.push_back({t - t0, s.lines.kcv});
			lastKcv = s.lines.kcv;
		}
	});
	// 120 BPM 16ths = 125 ms per step; expect about 16 steps in 2 s, cycling 3 pitches.
	int steps = 0;
	double maxErr = 0;
	for (auto &[t, kcv] : changes) {
		if (t < 0.01)
			continue;
		++steps;
		const double err = std::abs(t - std::round(t / 0.125) * 0.125);
		maxErr = std::max(maxErr, err);
	}
	check(steps >= 14 && steps <= 17, "arpeggio steps in 2 s", juce::String(steps));
	check(maxErr < 0.006, "steps on the 16th grid", juce::String(maxErr * 1000, 2) + " ms max error");

	// A host that compensates latency runs the track ahead of its timeline: a start from a bar comes
	// a few ms past it (the plugin's own latency, and any plugin's after it). The arpeggio steps at
	// once and then on the host's 16ths; it waited for the next 16th, every step a 16th late.
	for (const double ahead : {0.0055, 0.030}) {
		r.head.playing = false;
		r.run(0.5);
		int kcv = -1;
		r.run(0.01, {}, [&](const SH101Processor::Snapshot &s, double) { kcv = s.lines.kcv; });
		r.head.ppq = 8 + ahead * r.head.bpm / 60;
		r.head.playing = true;
		const double bar = r.time - ahead; // when the bar was, on the runner's clock
		std::vector<double> at;
		r.run(0.6, {}, [&](const SH101Processor::Snapshot &s, double t) {
			if (s.lines.kcv != kcv) {
				at.push_back(t - bar);
				kcv = s.lines.kcv;
			}
		});
		const bool ok = at.size() >= 4 && at[0] < ahead + 0.008 && at[1] > 0.125 && at[1] < 0.132 && at[2] > 0.250 && at[2] < 0.257;
		check(ok, "a start a few ms past a bar steps at once, then on the host's 16ths",
		      at.size() < 3 ? juce::String(int(at.size())) + " steps"
		                    : juce::String(ahead * 1000, 1) + " ms past: steps " + juce::String(at[0] * 1000, 1) + ", " + juce::String(at[1] * 1000, 1) + ", "
		                          + juce::String(at[2] * 1000, 1) + " ms after the bar");
	}
}

// The pitch the CPU asks for, as a MIDI note: KCV code c at 8' plays MIDI 36 + c, and RANGE
// adds (code - 24) semitones.
int cpuNote(const SH101Processor::Snapshot &s) { return 36 + s.lines.kcv + s.lines.range - 24; }

void testMidiKeyboard()
{
	std::printf("MIDI keyboard: folding, hold pedal, all notes off\n");
	for (const auto &nw : {std::pair{41, 41}, {53, 53}, {84, 84}, {96, 96}, {36, 48}, {100, 88}}) {
		const int note = nw.first, want = nw.second;
		SH101Processor p(&sh101Rom());
		plainPatch(p);
		Runner r(p);
		int got = 0;
		r.run(0.1, [&](juce::MidiBuffer &m, double t, int) {
			if (t == 0)
				m.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8(100)), 0);
		}, [&](const SH101Processor::Snapshot &s, double) { got = cpuNote(s); });
		check(got == want, juce::String("note " + juce::String(note) + (note == want ? " plays itself" : " folds by octaves")).toRawUTF8(),
		      "plays " + juce::String(got));
	}
	{
		SH101Processor p(&sh101Rom());
		plainPatch(p);
		Runner r(p);
		bool gateAfterRelease = false, gateAfterPedal = true;
		r.run(0.5, [&](juce::MidiBuffer &m, double t, int) {
			if (t == 0) {
				m.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
				m.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 1);
			}
			if (std::abs(t - 0.1) < 0.0007)
				m.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
			if (std::abs(t - 0.3) < 0.0007)
				m.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
		}, [&](const SH101Processor::Snapshot &s, double t) {
			if (t > 0.2 && t < 0.3)
				gateAfterRelease = s.lines.gate && s.leds[size_t(sh101::Machine::Led::Hold)] > 0.5f;
			if (t > 0.35)
				gateAfterPedal = s.lines.gate;
		});
		check(gateAfterRelease && !gateAfterPedal, "CC 64 is the HOLD pedal: the gate outlasts the note until it lifts");
	}
	{
		SH101Processor p(&sh101Rom());
		plainPatch(p);
		Runner r(p);
		bool on = false, off = true;
		r.run(0.3, [&](juce::MidiBuffer &m, double t, int) {
			if (t == 0) {
				m.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
				m.addEvent(juce::MidiMessage::noteOn(1, 64, juce::uint8(100)), 0);
			}
			if (std::abs(t - 0.1) < 0.0007)
				m.addEvent(juce::MidiMessage::allNotesOff(1), 0);
		}, [&](const SH101Processor::Snapshot &s, double t) {
			if (t > 0.05 && t < 0.1)
				on = s.lines.gate;
			if (t > 0.15)
				off = off && !s.lines.gate;
		});
		check(on && off, "all notes off releases every key");
	}
}

void testMidiAlone()
{
	std::printf("Defaults: MIDI notes with the host playing run neither the sequencer nor the arpeggio\n");
	SH101Processor p(&sh101Rom());
	plainPatch(p);
	Runner r(p, 48000, 128);
	r.head.playing = true;
	int rises = 0, notes = 0, changes = 0, lastNote = -1;
	bool last = false, modeLed = false;
	r.run(3.0, [&](juce::MidiBuffer &m, double t, int n) {
		const int k0 = int(t / 0.25), k1 = int((t + n / r.rate) / 0.25);
		if ((k1 != k0 || t == 0) && t < 2.7) {
			m.addEvent(juce::MidiMessage::noteOff(1, 48 + (k0 % 5) * 2), 0);
			m.addEvent(juce::MidiMessage::noteOn(1, 48 + (k1 % 5) * 2, juce::uint8(100)), 10);
			++notes;
		}
	}, [&](const SH101Processor::Snapshot &s, double) {
		if (s.lines.gate && !last)
			++rises;
		last = s.lines.gate;
		if (s.lines.gate && cpuNote(s) != lastNote) {
			++changes;
			lastNote = cpuNote(s);
		}
		for (auto l : {sh101::Machine::Led::Load, sh101::Machine::Led::Play, sh101::Machine::Led::ArpUp,
		               sh101::Machine::Led::ArpUpDown, sh101::Machine::Led::ArpDown})
			modeLed = modeLed || s.leds[size_t(l)] > 0.5f;
	});
	check(!modeLed && changes == notes, "the pitch follows every note, no mode lit",
	      juce::String(changes) + " pitches for " + juce::String(notes) + " notes, " + juce::String(rises) + " gate (legato)");
}

void testArpeggioFromMidi()
{
	std::printf("Arpeggio from a MIDI chord (all notes at once), MODULATOR clock\n");
	for (const auto &mw : {std::pair{Button::ArpUp, std::vector<int>{60, 64, 67, 60, 64}},
	                          std::pair{Button::ArpDown, std::vector<int>{67, 64, 60, 67, 64}},
	                          std::pair{Button::ArpUpDown, std::vector<int>{60, 64, 67, 72, 67, 64, 60}}}) {
		const Button mode = mw.first;
		const std::vector<int> &want = mw.second;
		SH101Processor p(&sh101Rom());
		plainPatch(p);
		setParam(p, Id::lfoRate, 0.8);
		Runner r(p, 48000, 64);
		std::vector<int> got;
		r.run(0.1, [&](juce::MidiBuffer &, double t, int) {
			if (t == 0)
				p.setButton(mode, true);
			if (t > 0.05)
				p.setButton(mode, false);
		});
		const std::vector<int> chordNotes = mode == Button::ArpUpDown ? std::vector<int>{60, 64, 67, 72} : std::vector<int>{60, 64, 67};
		bool sent = false;
		r.run(4.0, [&](juce::MidiBuffer &m, double, int) {
			if (!sent)
				for (int n : chordNotes)
					m.addEvent(juce::MidiMessage::noteOn(1, n, juce::uint8(100)), 0);
			sent = true;
		}, [&](const SH101Processor::Snapshot &s, double) {
			if (s.lines.gate && (got.empty() || got.back() != cpuNote(s)))
				got.push_back(cpuNote(s));
		});
		juce::String g;
		for (int n : got)
			g << n << " ";
		const bool ok = got.size() >= want.size() && std::equal(want.begin(), want.end(), got.begin());
		check(ok, mode == Button::ArpUp ? "UP starts on the lowest note" : mode == Button::ArpDown ? "DOWN starts on the highest" : "U&D up and down, ends once", g);
	}
}

// The reported latency is the voice's own (its decimator) and the firmware's lag behind the
// host's grid in SYNC, the middle of the arpeggio's (its steps one CPU loop after the clock edge)
// and the sequencer's (the gate down for that loop, then up with the new note): with it taken
// off the two sit either side of the grid, each step within 3 ms of it. A MIDI note's
// gate rises that long after the note (the firmware takes it at its key scan; the plugin holds
// it back by the rest), and in voice mode too (all held back), so notes sit on the grid.
void testSyncLatency()
{
	std::printf("Host sync latency: steps and notes on the grid, less the latency\n");
	const double L = SH101Processor::kLatencySeconds;
	auto gateRises = [](Runner &r, double seconds, const std::vector<std::pair<double, juce::MidiMessage>> &events) {
		std::vector<double> rises;
		bool last = r.p.snapshot().lines.gate;
		size_t next = 0;
		const double t0 = r.time;
		r.run(seconds, [&](juce::MidiBuffer &m, double t, int n) {
			while (next < events.size() && events[next].first + t0 < t + n / r.rate) {
				m.addEvent(events[next].second, std::clamp(int((events[next].first + t0 - t) * r.rate), 0, n - 1));
				++next;
			}
		}, [&](const SH101Processor::Snapshot &s, double t) {
			if (s.lines.gate && !last)
				rises.push_back(t - 0.5 * r.block / r.rate - t0); // the block's middle
			last = s.lines.gate;
		});
		return rises;
	};
	auto stats = [](const std::vector<double> &v) {
		double lo = 1, hi = -1, s = 0;
		for (double x : v) {
			lo = std::min(lo, x);
			hi = std::max(hi, x);
			s += x;
		}
		return std::array<double, 3>{v.empty() ? 0 : s / double(v.size()), lo, hi};
	};
	// the sequence C4 E4 G4 C5, as testSyncSequencer enters it, played by the host's transport
	SH101Processor p(&sh101Rom());
	plainPatch(p);
	setParam(p, Id::sync, 1);
	setParam(p, Id::clockDiv, 3);
	Runner r(p, 48000, 8);
	r.head.bpm = 120;
	const int seq[] = {60, 64, 67, 72};
	r.run(1.2, [&](juce::MidiBuffer &m, double t, int n) {
		auto at = [&](double when) { return t <= when && when < t + n / r.rate; };
		if (at(0.0))
			p.setButton(Button::Load, true);
		if (at(0.05))
			p.setButton(Button::Load, false);
		for (int i = 0; i < 4; ++i) {
			if (at(0.1 + 0.2 * i))
				m.addEvent(juce::MidiMessage::noteOn(1, seq[i], juce::uint8(100)), 0);
			if (at(0.2 + 0.2 * i))
				m.addEvent(juce::MidiMessage::noteOff(1, seq[i]), 0);
		}
		if (at(1.0))
			p.setButton(Button::Load, true);
		if (at(1.05))
			p.setButton(Button::Load, false);
	});
	const double tPlay = r.time;
	r.run(0.5, [&](juce::MidiBuffer &, double t, int) { p.setButton(Button::Play, t - tPlay < 0.02); });
	r.head.playing = true;
	r.head.ppq = 0;
	std::vector<double> steps;
	for (double t : gateRises(r, 2.0, {}))
		steps.push_back(t - std::floor((t + 0.004) / 0.125) * 0.125 - L);
	// ARP UP on three held notes: its steps (the KCV moving) on the host's 16ths
	std::vector<double> arp;
	{
		SH101Processor a(&sh101Rom());
		plainPatch(a);
		setParam(a, Id::sync, 1);
		setParam(a, Id::clockDiv, 3);
		Runner ra(a, 48000, 8);
		ra.head.bpm = 120;
		ra.run(0.3, [&](juce::MidiBuffer &m, double t, int) {
			if (t == 0) {
				a.setButton(Button::ArpUp, true);
				for (int n : {53, 57, 60})
					m.addEvent(juce::MidiMessage::noteOn(1, n, juce::uint8(100)), 0);
			}
			if (t > 0.1)
				a.setButton(Button::ArpUp, false);
		});
		ra.head.playing = true;
		ra.head.ppq = 0;
		int lastKcv = a.snapshot().lines.kcv;
		const double t0 = ra.time;
		ra.run(2.0, {}, [&](const SH101Processor::Snapshot &s, double t) {
			const double at = t - 0.5 * ra.block / ra.rate - t0;
			if (s.lines.kcv != lastKcv) {
				arp.push_back(at - std::floor((at + 0.004) / 0.125) * 0.125 - L);
				lastKcv = s.lines.kcv;
			}
		});
	}
	// MIDI notes, one an 8th, on a new instance (no sequence, SYNC off)
	std::vector<std::pair<double, juce::MidiMessage>> notes;
	for (int k = 0; k < 16; ++k) {
		notes.push_back({0.1 + k * 0.25, juce::MidiMessage::noteOn(1, 60 + (k % 4) * 2, juce::uint8(100))});
		notes.push_back({0.2 + k * 0.25, juce::MidiMessage::noteOff(1, 60 + (k % 4) * 2)});
	}
	auto noteLags = [&](const std::vector<double> &rises) {
		std::vector<double> lags;
		for (double t : rises)
			lags.push_back(t - 0.1 - std::floor((t - 0.1 + 0.004) / 0.25) * 0.25 - L);
		return lags;
	};
	SH101Processor fresh(&sh101Rom());
	plainPatch(fresh);
	Runner rf(fresh, 48000, 8);
	rf.run(0.5);
	const auto midiLags = noteLags(gateRises(rf, 4.2, notes));
	SH101Processor bare(nullptr);
	plainPatch(bare);
	Runner rb(bare, 48000, 8);
	rb.run(0.5);
	const auto voiceLags = noteLags(gateRises(rb, 4.2, notes));
	const auto st = stats(steps), mi = stats(midiLags), vo = stats(voiceLags), ar = stats(arp);
	std::printf("    latency %d samples (the voice's and %.2f ms); less that, the sequencer's gates rise %.2f ms after the 16ths on "
	            "average (%.2f to %.2f, %zu steps, the first %.2f), the arpeggio's steps %.2f (%.2f to %.2f), MIDI's gates %.2f after "
	            "their notes (%.2f to %.2f, %zu), voice mode's %.2f (%zu)\n",
	            p.getLatencySamples(), L * 1000, st[0] * 1000, st[1] * 1000, st[2] * 1000, steps.size(),
	            steps.empty() ? 0.0 : steps.front() * 1000, ar[0] * 1000, ar[1] * 1000, ar[2] * 1000, mi[0] * 1000, mi[1] * 1000,
	            mi[2] * 1000, midiLags.size(), vo[0] * 1000, voiceLags.size());
	check(steps.size() >= 15 && arp.size() >= 15 && std::abs(st[0] + ar[0]) < 0.001,
	      "the sequencer's steps and the arpeggio's either side of the grid on average");
	check(std::min(st[1], ar[1]) > -0.003 && std::max(st[2], ar[2]) < 0.003, "each within 3 ms of it, the first after the start too");
	check(midiLags.size() == 16 && std::abs(mi[0]) < 0.0005, "MIDI's gates on their notes on average");
	check(voiceLags.size() == 16 && std::abs(vo[0]) < 0.0005, "and voice mode's");
}

void testSyncSequencer()
{
	std::printf("Host sync: the sequence waits for the transport and steps on its 16ths\n");
	SH101Processor p(&sh101Rom());
	plainPatch(p);
	setParam(p, Id::sync, 1);
	setParam(p, Id::clockDiv, 3);
	Runner r(p, 48000, 64);
	r.head.bpm = 120;
	// Enter C4 E4 G4 C5 with LOAD from MIDI, then press PLAY with the host stopped.
	const int seq[] = {60, 64, 67, 72};
	r.run(1.2, [&](juce::MidiBuffer &m, double t, int n) {
		auto at = [&](double when) { return t <= when && when < t + n / r.rate; };
		if (at(0.0))
			p.setButton(Button::Load, true);
		if (at(0.05))
			p.setButton(Button::Load, false);
		for (int i = 0; i < 4; ++i) {
			if (at(0.1 + 0.2 * i))
				m.addEvent(juce::MidiMessage::noteOn(1, seq[i], juce::uint8(100)), 0);
			if (at(0.2 + 0.2 * i))
				m.addEvent(juce::MidiMessage::noteOff(1, seq[i]), 0);
		}
		if (at(1.0))
			p.setButton(Button::Load, true);
		if (at(1.05))
			p.setButton(Button::Load, false);
	});
	int gatesStopped = 0;
	bool playLed = false, last = false;
	const double tPlay = r.time;
	r.run(0.5, [&](juce::MidiBuffer &, double t, int) {
		if (t - tPlay < 0.02)
			p.setButton(Button::Play, true);
		else
			p.setButton(Button::Play, false);
	}, [&](const SH101Processor::Snapshot &s, double) {
		playLed = s.leds[size_t(sh101::Machine::Led::Play)] > 0.5f;
		if (s.lines.gate && !last)
			++gatesStopped;
		last = s.lines.gate;
	});
	check(playLed && gatesStopped == 0, "PLAY lit, silent while the host is stopped",
	      juce::String("PLAY LED ") + (playLed ? "on" : "off") + ", " + juce::String(gatesStopped) + " gates");
	r.head.playing = true;
	r.head.ppq = 0;
	const double t0 = r.time;
	std::vector<std::pair<double, int>> starts;
	r.run(1.05, {}, [&](const SH101Processor::Snapshot &s, double t) {
		if (s.lines.gate && !last)
			starts.push_back({t - t0, cpuNote(s)});
		last = s.lines.gate;
	});
	juce::String g;
	double maxErr = 0;
	for (size_t i = 0; i < starts.size(); ++i) {
		g << starts[i].second << " ";
		maxErr = std::max(maxErr, std::abs(starts[i].first - 0.125 * double(i)));
	}
	const bool order = starts.size() >= 8 && starts[0].second == 60 && starts[1].second == 64 &&
	                   starts[2].second == 67 && starts[3].second == 72 && starts[4].second == 60;
	check(order, "the first step on the transport's start, then one per 16th, looping", g);
	check(maxErr < 0.008, "steps on the grid (one CPU loop late at most)", juce::String(maxErr * 1000, 2) + " ms max");
	// Sync Clock from 1/16 to 1/8 while a 16th's clock is up: the next step is on the next 8th. (The clock stayed up
	// over it, and the step was left out.)
	r.head.ppq = 4;
	r.run(0.4 * 1.0 + 1.0, {}); // (to beat 6.8: the clock went up at 6.75)
	setParam(p, Id::clockDiv, 1);
	starts.clear();
	const double from = r.head.ppq;
	r.run(0.35, {}, [&](const SH101Processor::Snapshot &s, double) {
		if (s.lines.gate && !last)
			starts.push_back({r.head.ppq, cpuNote(s)});
		last = s.lines.gate;
	});
	check(!starts.empty() && std::abs(starts[0].first - 7) < 0.02, "Sync Clock changed to 1/8 while a 16th's clock is up: the next step on the next 8th",
	      juce::String("from beat ") + juce::String(from, 2) + ", a step at " + (starts.empty() ? juce::String("none") : juce::String(starts[0].first, 3)));
}

void testSequence()
{
	std::printf("A new instance has no sequence; a written one plays on the MODULATOR clock\n");
	{
		SH101Processor p(&sh101Rom());
		plainPatch(p);
		setParam(p, Id::lfoRate, 0.8);
		Runner r(p, 48000, 64);
		bool gate = false;
		r.run(1.5, [&](juce::MidiBuffer &, double t, int) { p.setButton(Button::Play, t < 0.05); },
		      [&](const SH101Processor::Snapshot &s, double) { gate = gate || s.lines.gate; });
		check(!gate, "PLAY on a new instance plays nothing");
	}
	SH101Processor p(&sh101Rom());
	p.writeSequence(sh101::Machine::demoSequence());
	plainPatch(p);
	setParam(p, Id::lfoRate, 0.8);
	Runner r(p, 48000, 64);
	std::vector<int> starts;
	bool last = false;
	r.run(2.5, [&](juce::MidiBuffer &, double t, int) { p.setButton(Button::Play, t < 0.05); },
	      [&](const SH101Processor::Snapshot &s, double) {
		      if (s.lines.gate && !last)
			      starts.push_back(cpuNote(s));
		      last = s.lines.gate;
	      });
	juce::String g;
	for (int n : starts)
		g << n << " ";
	const std::vector<int> want = {48, 48, 60, 55, 48, 51, 53, 48, 60};
	check(starts.size() >= want.size() && std::equal(want.begin(), want.end(), starts.begin()),
	      "C3 C3 - C4 Bb3~ G3 - C3 Eb3 - F3 G3~ - C3 C4 Bb3 (gates: slurred steps have none)", g);
}

void testIdle()
{
	std::printf("Idle: the settled voice sleeps (exact zeros, no synth board model); notes and the sequencer wake it\n");
	auto peakOf = [](const std::vector<float> &x, size_t from = 0) {
		float pk = 0;
		for (size_t i = from; i < x.size(); ++i)
			pk = std::max(pk, std::abs(x[i]));
		return pk;
	};
	auto dB = [](double v) { return juce::String(20 * std::log10(v + 1e-30), 0) + " dB"; };
	// A note of 0.3 s, then half a second.
	auto note = [](Runner &r, double len = 0.3) {
		const double start = r.time;
		return r.run(len + 0.5, [&](juce::MidiBuffer &m, double t, int n) {
			t -= start;
			if (t == 0)
				m.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
			if (t <= len && t + n / r.rate > len)
				m.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
		});
	};
	auto timed = [](Runner &r, double seconds) {
		const auto t0 = juce::Time::getMillisecondCounterHiRes();
		r.run(seconds);
		return juce::Time::getMillisecondCounterHiRes() - t0;
	};

	SH101Processor p(&sh101Rom()), ref(&sh101Rom());
	p.writeSequence(sh101::Machine::demoSequence());
	ref.setIdleSleep(false);
	for (auto *x : {&p, &ref}) {
		plainPatch(*x);
		setParam(*x, Id::vcfFreq, 0.5); // the closed VCA's leak of this patch is under -120 dB
	}
	Runner r(p, 48000, 64), rr(ref, 48000, 64);
	const auto first = note(r);
	note(rr);
	r.run(4.0);
	rr.run(4.0);
	const auto idle = r.run(1.0);
	rr.run(1.0);
	check(p.voiceAsleep() && peakOf(idle) == 0.0f, "a settled voice sleeps and puts out exact zeros");
	check(std::isinf(p.getTailLengthSeconds()), "an endless tail: hosts keep running its sequencer and arpeggio");
	const double asleepMs = timed(r, 5.0);
	rr.run(5.0);
	const auto woken = note(r), awake = note(rr);
	std::printf("      notes: first %.4f, after sleeping %.4f, never asleep %.4f\n", peakOf(first), peakOf(woken), peakOf(awake));
	check(std::abs(peakOf(woken) / peakOf(awake) - 1) < 0.05f, "a note wakes it and sounds as one that never slept");
	r.run(4.0);
	check(p.voiceAsleep(), "asleep again");
	const double playAt = r.time;
	const auto seq = r.run(1.5, [&](juce::MidiBuffer &, double t, int) { p.setButton(Button::Play, t - playAt < 0.05); });
	check(!p.voiceAsleep() && peakOf(seq) > 0.05f, "the CPU kept running: PLAY's sequence wakes it", "peak " + juce::String(peakOf(seq), 3));
	p.setButton(Button::Play, false);

	// With the VCF open and every source up, the VCA in ENV mode still leaks at rest (about
	// -115 dBFS: R196 holds S6's contact 0.27 V above the ENV), which is part of the sound, so the
	// voice stays awake.
	SH101Processor q(&sh101Rom());
	plainPatch(q);
	setParam(q, Id::pulseLevel, 1);
	setParam(q, Id::subLevel, 1);
	setParam(q, Id::vcaMode, 0);
	Runner rq(q, 48000, 64);
	note(rq, 0.3);
	rq.run(4.0);
	const auto leak = rq.run(1.0);
	check(!q.voiceAsleep() && peakOf(leak) > 0.0f, "a bright patch's VCA leak keeps it awake", "rest level " + dB(peakOf(leak)));
	const double awakeMs = timed(rq, 5.0);
	std::printf("      5 s idle: %.0f ms awake, %.0f ms asleep\n", awakeMs, asleepMs);
}

void testState()
{
	std::printf("State: parameters and the battery-backed RAM\n");
	SH101Processor a(&sh101Rom());
	setParam(a, Id::vcfFreq, 0.123);
	setParam(a, Id::lfoWave, 2);
	{
		Runner r(a);
		r.run(0.2);
	}
	juce::MemoryBlock state;
	a.getStateInformation(state);
	SH101Processor b(&sh101Rom());
	b.setStateInformation(state.getData(), int(state.getSize()));
	const float f = b.params().getRawParameterValue(Id::vcfFreq)->load();
	const float w = b.params().getRawParameterValue(Id::lfoWave)->load();
	check(std::abs(f - 0.123f) < 1e-4f && std::abs(w - 2) < 1e-4f, "parameters round-trip");
	juce::MemoryBlock again;
	b.getStateInformation(again);
	check(again == state, "state is stable across save/load");

	// The sliders and TUNE read their printed scales to two decimals, and typed text sets the
	// position it reads as (the parameters are 0..1: typed "5" must not be taken as the top).
	auto roundTrip = [&](const char *id, const char *text, float position) {
		auto *param = b.params().getParameter(id);
		const float v = param->getValueForText(text);
		return std::abs(v - position) < 1e-4f && param->getText(v, 32) == text;
	};
	check(b.params().getParameter(Id::vcfRes)->getText(0.625f, 32) == "6.25" && roundTrip(Id::vcfRes, "5.00", 0.5f) &&
	          roundTrip(Id::tune, "-1.25", 0.375f) && roundTrip(Id::tune, "0.00", 0.5f),
	      "sliders read and type 0-10, TUNE -5..+5, to 0.01");

	// A session reopens as the unit was, not as at power-on: ARPEGGIO UP and HOLD on, with a
	// chord held, come back on with the chord still arpeggiating.
	SH101Processor c(&sh101Rom());
	plainPatch(c);
	setParam(c, Id::lfoRate, 0.8);
	auto ledsOf = [](const SH101Processor::Snapshot &s) {
		juce::String l;
		for (float x : s.leds)
			l << (x > 0.5f ? "1" : ".");
		return l;
	};
	auto notesOf = [&](Runner &r) {
		std::set<int> notes;
		juce::String lit(".......");
		r.run(2.0, {}, [&](const SH101Processor::Snapshot &s, double) {
			if (s.lines.gate)
				notes.insert(cpuNote(s));
			const auto l = ledsOf(s);
			for (int i = 0; i < l.length(); ++i)
				if (l[i] == '1')
					lit = lit.replaceSection(i, 1, "1");
		});
		juce::String n;
		for (int x : notes)
			n << x << " ";
		return lit + " notes " + n;
	};
	juce::String before;
	{
		Runner r(c, 48000, 64);
		for (auto btn : {Button::ArpUp, Button::Hold}) {
			c.setButton(btn, true);
			r.run(0.05);
			c.setButton(btn, false);
			r.run(0.1);
		}
		bool sent = false;
		r.run(0.5, [&](juce::MidiBuffer &m, double, int) {
			if (!sent)
				for (int n : {60, 64, 67})
					m.addEvent(juce::MidiMessage::noteOn(1, n, juce::uint8(100)), 0);
			sent = true;
		});
		r.run(0.1, [&](juce::MidiBuffer &m, double, int) {
			for (int n : {60, 64, 67})
				m.addEvent(juce::MidiMessage::noteOff(1, n), 0);
		});
		before = notesOf(r);
	}
	juce::MemoryBlock held;
	c.getStateInformation(held);
	SH101Processor d(&sh101Rom());
	d.setStateInformation(held.getData(), int(held.getSize()));
	Runner rd(d, 48000, 64);
	const auto after = notesOf(rd);
	std::printf("      LEDs (Load Play Down U&D Up Hold Transpose) and notes: saved %s; reopened %s\n", before.toRawUTF8(), after.toRawUTF8());
	check(after == before, "a reopened session keeps ARPEGGIO, HOLD and the held chord");
}

void testRatesAndBlocks()
{
	std::printf("Sample rates and odd block sizes\n");
	for (double rate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
		SH101Processor p(&sh101Rom());
		plainPatch(p);
		Runner r(p, rate, 512);
		std::mt19937 rng(1);
		const auto x = r.run(0.8, [&](juce::MidiBuffer &m, double t, int) {
			if (t == 0)
				m.addEvent(juce::MidiMessage::noteOn(1, 57, juce::uint8(100)), 0);
		}, {}, [&] { return 1 + int(rng() % 700); });
		const double hz = pitch(x, size_t(0.5 * rate), size_t(0.2 * rate), rate);
		check(allFinite(x) && std::abs(cents(hz, midiHz(57))) < 10,
		      juce::String(juce::String(rate / 1000, 1) + " kHz").toRawUTF8(), juce::String(hz, 2) + " Hz");
	}
}

void testStability()
{
	const double seconds = g_quick ? 10 : 120;
	std::printf("Long-run stability (%.0f s each, every calibration)\n", seconds);
	struct Case {
		const char *name;
		std::vector<std::pair<const char *, double>> params;
	};
	const Case cases[] = {
		{"max res, all sources", {{Id::vcfRes, 1}, {Id::sawLevel, 1}, {Id::pulseLevel, 1}, {Id::subLevel, 1}, {Id::noiseLevel, 1}, {Id::vcfEnv, 1}, {Id::vcfKybd, 1}}},
		{"self-oscillation only", {{Id::vcfRes, 1}, {Id::sawLevel, 0}, {Id::pulseLevel, 0}, {Id::vcfFreq, 0.5}}},
		{"noise LFO at max depth", {{Id::lfoWave, 3}, {Id::vcoMod, 1}, {Id::vcfMod, 1}, {Id::pwmSource, 0}, {Id::pulseWidth, 1}, {Id::vcfRes, 1}, {Id::lfoRate, 1}}},
		{"low cutoff, max res, fast env", {{Id::vcfFreq, 0}, {Id::vcfRes, 1}, {Id::vcfEnv, 1}, {Id::decay, 0}, {Id::attack, 0}, {Id::sustain, 0}}},
	};
	const char *calNames[] = {"service notes", "real unit"};
	for (int cal = 0; cal < 2; ++cal)
	for (const auto &c : cases) {
		SH101Processor p(&sh101Rom());
		for (const auto &[id, v] : c.params)
			setParam(p, id, v);
		setParam(p, Id::sync, 0);
		p.setCalibrationOverride(sh101::Calibration::byIndex(cal));
		Runner r(p, 48000, 256);
		const double beat = 0.25;
		const auto x = r.run(seconds, [&](juce::MidiBuffer &m, double t, int n) {
			const int k0 = int(t / beat), k1 = int((t + n / r.rate) / beat);
			if (k1 != k0) {
				const int note = 41 + (k1 * 7) % 40;
				m.addEvent(juce::MidiMessage::allNotesOff(1), 0);
				m.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8(100)), 1);
			}
		});
		const size_t tail = std::min<size_t>(x.size(), size_t(5 * r.rate));
		const double early = rms(x, size_t(r.rate), size_t(5 * r.rate));
		const double late = rms(x, x.size() - tail, tail);
		check(allFinite(x) && late < 4 * early + 0.05, (juce::String(c.name) + ", " + calNames[cal]).toRawUTF8(),
		      "rms first 5 s " + juce::String(early, 3) + ", last 5 s " + juce::String(late, 3));
		if (cal == 1 && std::string(c.name) == "max res, all sources")
			writeWav("stability-maxres.wav", x, r.rate);
	}
}

void testStress()
{
	std::printf("Stress: random automation and MIDI\n");
	SH101Processor p(&sh101Rom());
	Runner r(p, 48000, 128);
	std::mt19937 rng(7);
	auto &params = p.getParameters();
	const auto x = r.run(g_quick ? 5 : 30, [&](juce::MidiBuffer &m, double, int n) {
		for (int k = 0; k < 3; ++k) {
			auto *param = params[int(rng() % unsigned(params.size()))];
			if (dynamic_cast<juce::AudioParameterBool *>(param) == nullptr)
				param->setValueNotifyingHost(float(rng() % 1000) / 999.0f);
		}
		if (rng() % 4 == 0)
			m.addEvent(juce::MidiMessage::noteOn(1, int(24 + rng() % 84), juce::uint8(1 + rng() % 127)), int(rng() % unsigned(n)));
		if (rng() % 4 == 0)
			m.addEvent(juce::MidiMessage::noteOff(1, int(24 + rng() % 84)), int(rng() % unsigned(n)));
		if (rng() % 8 == 0)
			m.addEvent(juce::MidiMessage::pitchWheel(1, int(rng() % 16384)), int(rng() % unsigned(n)));
		if (rng() % 16 == 0)
			m.addEvent(juce::MidiMessage::controllerEvent(1, 1, int(rng() % 128)), 0);
	});
	check(allFinite(x, 8.0f), "output finite and bounded");
	{ // a damaged state: the S/H's codes are 6 bits, and the CPU owes no more than a moment
		sh101::Machine m;
		m.setRom(static_cast<const uint8_t *>(sh101Rom().getData()), sh101Rom().getSize());
		m.powerOn();
		m.run(0.1);
		auto state = m.snapshot();
		// its end: the lines (KCV first), the lamps, their levels, the cycles owed and two times
		constexpr size_t kLamps = size_t(sh101::Machine::Led::Count), kTimes = 3 * 8;
		const int kcv = 0x7fffffff;
		const double owed = 1e9; // 40 minutes
		std::memcpy(state.data() + state.size() - kTimes - 5 * kLamps - sizeof(sh101::CpuLines), &kcv, sizeof kcv);
		std::memcpy(state.data() + state.size() - kTimes, &owed, sizeof owed);
		const bool took = m.restore(state);
		const bool within = m.lines().kcv >= 0 && m.lines().kcv < 64;
		const auto start = std::chrono::steady_clock::now();
		m.run(0.01);
		check(took && within && std::chrono::steady_clock::now() - start < std::chrono::seconds(1), "a damaged state: KCV is one the D/A gives, and the CPU runs on");
	}
}
void testPower()
{
	std::printf("POWER: a new instance warm; off, and on again through jack board A's mute\n");
	auto peakIn = [](const std::vector<float> &x, double rate, double from, double to) {
		float pk = 0;
		for (size_t i = size_t(from * rate); i < std::min(x.size(), size_t(to * rate)); ++i)
			pk = std::max(pk, std::abs(x[i]));
		return double(pk);
	};
	auto dB = [](double v) { return 20 * std::log10(v + 1e-30); };
	SH101Processor p(&sh101Rom());
	plainPatch(p);
	setParam(p, Id::vcaMode, 1); // GATE: the note at full level throughout
	Runner r(p, 48000, 64, false); // not settled by the test: as the plugin creates it
	// A note held from the start of a run (the runner's time is absolute).
	auto heldFrom = [](bool &sent) {
		return [&sent](juce::MidiBuffer &m, double, int) {
			if (!std::exchange(sent, true))
				m.addEvent(juce::MidiMessage::noteOn(1, 57, juce::uint8(100)), 0);
		};
	};
	// A new instance is a unit that has been on a while (as on every Lemus machine): no switch-on
	// mute, the note open at once. Only POWER runs the switch-on.
	bool sent = false, mutedNew = false;
	const auto x = r.run(3.0, heldFrom(sent), [&](const SH101Processor::Snapshot &s, double) { mutedNew = mutedNew || s.muted; });
	// (0.25-0.5 s: past the coupling capacitors' 0.2 s settle after prepareToPlay; switched on, the
	// mute would still hold the note 10-30 dB down there.)
	const double open = peakIn(x, r.rate, 2.5, 3.0), early = peakIn(x, r.rate, 0.25, 0.5);
	check(!mutedNew && std::abs(dB(early / open)) < 0.5, "a new instance starts warm: not muted, the note open at once",
	      juce::String(dB(early / open), 2) + " dB");

	// Off, the note still held: it stops within a few milliseconds as TR8 and C14 shunt the output,
	// IC1a's fall to ground thumps faintly through C2, and after half a second the plugin gives
	// exact zeros. Dark at once, MIDI ignored, the sequence kept.
	p.writeSequence(sh101::Machine::demoSequence());
	p.setPower(false);
	bool dark = true;
	const double t0 = r.time;
	const auto off = r.run(1.0, [&](juce::MidiBuffer &m, double t, int) {
		if (t - t0 > 0.1 && t - t0 < 0.11)
			m.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	}, [&](const SH101Processor::Snapshot &s, double) {
		dark = dark && !s.powered && s.leds == decltype(s.leds){} && !s.lines.gate;
	});
	const double lingers = peakIn(off, r.rate, 0.0, 0.0005), thump = peakIn(off, r.rate, 0.003, 0.55);
	check(dB(lingers / open) > -20, "off: the note goes on for half a millisecond", juce::String(dB(lingers / open), 1) + " dB");
	check(dB(thump / open) < -25 && thump > 0, "then the mute holds it down; a faint thump",
	      juce::String(dB(thump / open), 1) + " dB re the note, " + juce::String(dB(thump), 1) + " dBFS");
	check(peakIn(off, r.rate, 0.55, 1.0) == 0 && dark, "exact zeros after half a second, every LED dark, notes ignored");
	// On again, a note held from the switch-on: the CPU boots and jack board A's mute holds the
	// output while C13 charges.
	p.setPower(true);
	bool sentOn = false, mutedAtStart = false, mutedLater = true;
	const double t1 = r.time;
	const auto on = r.run(3.0, heldFrom(sentOn), [&](const SH101Processor::Snapshot &s, double t) {
		if (t - t1 < 0.1)
			mutedAtStart = mutedAtStart || s.muted;
		if (t - t1 > 2.9)
			mutedLater = s.muted;
	});
	const double shut = peakIn(on, r.rate, 0.05, 0.25), neg = peakIn(on, r.rate, 0.9, 1.0), pos = peakIn(on, r.rate, 1.3, 1.31);
	check(mutedAtStart && !mutedLater && p.powered(), "on again: muted at switch-on, and the mute lets go");
	check(dB(shut / open) < -20, "a note at switch-on is held down (first 0.25 s)", juce::String(dB(shut / open), 1) + " dB");
	check(dB(neg / open) > -6 && dB(neg / open) < -0.5, "it opens over the next second (0.9-1 s)",
	      juce::String(dB(neg / open), 1) + " dB");
	check(dB(pos / open) > -3, "and is open by 1.3 s", juce::String(dB(pos / open), 2) + " dB");
	juce::MemoryBlock st;
	p.getStateInformation(st);
	SH101Processor q(&sh101Rom());
	q.setPower(false);
	q.setStateInformation(st.getData(), int(st.getSize()));
	check(q.powered(), "a session loads switched on");
	{
		auto xml = juce::AudioProcessor::getXmlFromBinary(st.getData(), int(st.getSize()));
		check(xml != nullptr && xml->getIntAttribute("model") == SH101Processor::kModelVersion,
		      "the session records the model version");
	}
	juce::MemoryBlock seqState;
	q.getStateInformation(seqState);
	SH101Processor fresh(&sh101Rom());
	juce::MemoryBlock freshState;
	fresh.getStateInformation(freshState);
	check(seqState != freshState, "the battery kept the sequence through off and on");
}

void testVoiceMode()
{
	std::printf("Voice mode (no CPU ROM): MIDI plays the synth board directly\n");
	auto run = [](SH101Processor &p, const std::vector<std::pair<double, juce::MidiMessage>> &events, double seconds,
	              std::vector<int> *kcvs = nullptr) {
		Runner r(p, 48000, 64);
		size_t next = 0;
		return r.run(seconds, [&](juce::MidiBuffer &m, double t, int n) {
			while (next < events.size() && events[next].first < t + n / r.rate)
				m.addEvent(events[next++].second, 0);
		}, [&](const SH101Processor::Snapshot &s, double) {
			if (kcvs != nullptr && s.lines.gate && (kcvs->empty() || kcvs->back() != s.lines.kcv))
				kcvs->push_back(s.lines.kcv);
		});
	};
	using juce::MidiMessage;
	for (int note : {41, 60, 69, 96}) {
		SH101Processor p(nullptr);
		plainPatch(p);
		p.setCalibrationOverride(sh101::Calibration::serviceNotes());
		const auto x = run(p, {{0.0, MidiMessage::noteOn(1, note, juce::uint8(100))}}, 0.6);
		const double hz = pitch(x, size_t(0.3 * 48000), 8192, 48000);
		check(!p.romLoaded() && std::abs(cents(hz, midiHz(note))) < 10, ("note " + juce::String(note) + " in tune, as with the ROM").toRawUTF8(),
		      juce::String(hz, 2) + " Hz");
	}
	{
		// GATE+TRIG: the newest, back to the lowest held; GATE: the lowest.
		SH101Processor p(nullptr);
		plainPatch(p);
		std::vector<int> kcvs;
		run(p, {{0.0, MidiMessage::noteOn(1, 60, juce::uint8(100))}, {0.1, MidiMessage::noteOn(1, 64, juce::uint8(100))},
		        {0.2, MidiMessage::noteOn(1, 67, juce::uint8(100))}, {0.3, MidiMessage::noteOff(1, 67)}},
		    0.5, &kcvs);
		juce::String got;
		for (int k : kcvs)
			got << k << " ";
		check(kcvs == std::vector<int>{24, 28, 31, 24}, "GATE+TRIG: C, E, G, then back to the lowest held (C)", got);
		SH101Processor g(nullptr);
		plainPatch(g);
		setParam(g, Id::trigger, 1);
		kcvs.clear();
		run(g, {{0.0, MidiMessage::noteOn(1, 64, juce::uint8(100))}, {0.1, MidiMessage::noteOn(1, 60, juce::uint8(100))},
		        {0.2, MidiMessage::noteOn(1, 67, juce::uint8(100))}},
		    0.4, &kcvs);
		got = {};
		for (int k : kcvs)
			got << k << " ";
		check(kcvs == std::vector<int>{28, 24}, "GATE: the lowest held", got);
	}
	{
		// The HOLD pedal keeps the gate on; a repeated note drops it for a loop.
		SH101Processor p(nullptr);
		plainPatch(p);
		bool heldOn = true;
		int gaps = 0;
		bool last = false;
		Runner r(p, 48000, 64);
		r.run(1.0, [&](juce::MidiBuffer &m, double t, int n) {
			auto at = [&](double when) { return t <= when && when < t + n / r.rate; };
			if (at(0.0))
				m.addEvent(MidiMessage::controllerEvent(1, 64, 127), 0);
			if (at(0.01))
				m.addEvent(MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
			if (at(0.2))
				m.addEvent(MidiMessage::noteOff(1, 60), 0);
			if (at(0.6))
				m.addEvent(MidiMessage::controllerEvent(1, 64, 0), 0);
			if (at(0.7))
				m.addEvent(MidiMessage::noteOn(1, 62, juce::uint8(100)), 0);
			if (at(0.8)) {
				m.addEvent(MidiMessage::noteOff(1, 62), 0);
				m.addEvent(MidiMessage::noteOn(1, 62, juce::uint8(100)), 0);
			}
		}, [&](const SH101Processor::Snapshot &s, double t) {
			if (t > 0.25 && t < 0.55)
				heldOn = heldOn && s.lines.gate;
			if (t > 0.7 && last && !s.lines.gate)
				++gaps;
			last = s.lines.gate;
		});
		check(heldOn, "the HOLD pedal (CC 64) keeps the gate on after the key is up");
		check(gaps == 1, "a repeated note drops the gate once, briefly");
	}
	{
		// The panel's keys and buttons don't respond; the sequence is kept and saved.
		SH101Processor p(nullptr);
		plainPatch(p);
		Runner r(p, 48000, 64);
		bool gate = false, led = false;
		r.run(0.5, [&](juce::MidiBuffer &, double t, int) {
			p.setKey(12, t < 0.2);
			p.setButton(Button::Play, t < 0.05);
		}, [&](const SH101Processor::Snapshot &s, double) {
			gate = gate || s.lines.gate;
			for (float l : s.leds)
				led = led || l > 0.1f;
		});
		check(!gate && !led, "the panel's keys and buttons don't respond, the LEDs stay dark");
		SH101Processor withSeq(&sh101Rom());
		withSeq.writeSequence(sh101::Machine::demoSequence());
		juce::MemoryBlock st;
		withSeq.getStateInformation(st);
		p.setStateInformation(st.getData(), int(st.getSize()));
		juce::MemoryBlock back;
		p.getStateInformation(back);
		check(back == st, "a session's sequence and settings survive a save in voice mode");
	}
}


// SYNC switched off while the DAW plays: the status line says so (it went on showing the DAW's tempo).
void testSyncOff()
{
	std::printf("SYNC off while the DAW plays\n");
	SH101Processor p(&sh101Rom());
	setParam(p, Id::sync, 1);
	Runner r(p, 48000, 64);
	r.head.playing = true;
	r.run(0.5);
	const bool on = p.snapshot().synced;
	setParam(p, Id::sync, 0);
	r.run(0.1);
	check(on && !p.snapshot().synced, "it follows the DAW with SYNC on, and shows its own clock with it off");
}

// ---------------------------------------------------------------------------------------------- SYNC: PATTERN
using lemus::test::PatternLab;
using lemus::test::PatternStep;
using Steps = std::vector<sh101::Machine::Step>;

sh101::Machine::Step step101(int note, bool rest = false, bool legato = false)
{
	sh101::Machine::Step s;
	s.note = note, s.rest = rest, s.legato = legato;
	return s;
}

lemus::test::PatternUnit patternUnit(Steps steps = {})
{
	if (steps.empty())
		for (const int note : {12, 24, 19, 31, 7, 15, 36})
			steps.push_back(step101(note));
	auto owned = std::make_unique<SH101Processor>(&sh101Rom());
	auto *p = owned.get();
	p->writeSequence(steps);
	p->settlePower();
	setParam(*p, Id::patterns, 1);
	p->setRateAndBufferSizeDetails(PatternLab::kRate, 512);
	p->prepareToPlay(PatternLab::kRate, 512);
	lemus::test::PatternUnit unit;
	unit.tunes.resize(1);
	for (const auto &s : steps)
		unit.tunes[0].push_back(s.note);
	unit.p = std::move(owned);
	unit.late = sh101::PatternPlayer::late(PatternLab::kRate) / PatternLab::kRate + sh101::PatternPlayer::kStepSeconds - SH101Processor::kLatencySeconds;
	unit.early = 0.0035, unit.behind = 0.002;
	unit.runs = [p] { return p->snapshot().leds[size_t(sh101::Machine::Led::Play)] > 0.5f || p->snapshot().lines.gate; };
	unit.keys = {[p](bool down) { p->setButton(sh101::Machine::Button::Play, down); }};
	unit.steps = [p, now = int64_t(0), last = int64_t(-1)](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		if (const auto begun = p->lastBegun(); begun.at != last) {
			last = begun.at;
			tell(int(begun.at - now), begun.kcv - 5);
		}
		now += n;
	};
	return unit;
}

void testPatterns()
{
	std::printf("SYNC: PATTERN\n");
	const auto is = [](bool ok, const char *what) { check(ok, what); };
	const auto make = [] { return patternUnit(); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), make, is);
	lemus::test::patternChecks(make, is);
	constexpr double step = PatternLab::kStep;
	const auto the101 = [](PatternLab &lab) -> SH101Processor & { return static_cast<SH101Processor &>(*lab.unit.p); };
	const auto lit = [&](PatternLab &lab, sh101::Machine::Led led) { return the101(lab).snapshot().leds[size_t(led)] > 0.5f; };
	const auto plays = [&](PatternLab &lab) { // a note plays the sequence, on time from its first step
		std::vector<PatternStep> want;
		lab.plays(want, 0, 0.1, 9);
		return lab.same(lab.run({{0.1, 24, true}, {0.1 + 8.5 * step, 24, false}}, 1.5), want) && !lab.unit.runs();
	};
	const auto press = [&](PatternLab &lab, Button b) {
		for (const bool down : {true, false}) {
			the101(lab).setButton(b, down);
			lab.run({}, 0.05);
		}
	};
	const auto sameSteps = [](const Steps &a, const Steps &b) {
		return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const auto &x, const auto &y) { return x.note == y.note && x.rest == y.rest && x.legato == y.legato; });
	};
	const char *modes[] = {"LOAD", "PLAY", "DOWN", "U&D", "UP"};
	for (int mode = 0; mode < 5; ++mode) {
		// From each mode, and a session saved in it.
		PatternLab lab(make()), opened(make());
		press(lab, Button(mode));
		const bool in = lit(lab, sh101::Machine::Led(mode));
		const auto was = the101(lab).sequence();
		juce::MemoryBlock saved;
		lab.unit.p->getStateInformation(saved);
		opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
		bool ok = in && was.size() == 7 && opened.unit.p->getLatencySamples() == lab.unit.p->getLatencySamples();
		for (auto *l : {&lab, &opened})
			ok = ok && plays(*l) && plays(*l) && sameSteps(the101(*l).sequence(), was);
		check(ok, (juce::String("PATTERN from ") + modes[mode] + ", and a session saved in it: a note plays the sequence, and leaves it as it is").toRawUTF8());
	}
	{
		PatternLab lab(make()), opened(make());
		lab.run({{0.1, 24, true}}, 0.6);
		juce::MemoryBlock saved;
		lab.unit.p->getStateInformation(saved);
		opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
		check(lab.unit.runs() && opened.run({}, 1.0).empty() && !opened.unit.runs() && plays(opened), "a session saved as a note plays opens silent");
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing: the sequence stops, and PLAY is the panel's again.
		PatternLab lab(make());
		auto &p = the101(lab);
		for (const bool host : {true, false}) {
			lab.run({{0.0, 24, true}}, 0.45);
			setParam(p, Id::sync, host ? 1 : 0);
			setParam(p, Id::patterns, 0);
			lab.run({}, 0.1);
			const bool stopped = lab.run({}, 1.0).empty() && !lab.unit.runs();
			press(lab, Button::Play);
			const auto own = lab.run({}, 1.2);
			check(stopped && int(own.size()) >= (host ? 9 : 3) && lab.unit.runs(), host ? "SYNC from PATTERN to HOST under a held key stops the sequence, and PLAY runs it from the DAW"
			                                                                           : "and to OFF, where PLAY runs it from the MODULATOR");
			setParam(p, Id::patterns, 1);
			lab.run({}, 0.1);
			check(lab.run({}, 0.5).empty() && !lab.unit.runs() && plays(lab), "back on PATTERN it stops, and the next note plays");
		}
	}
	{
		// PLAY pressed on the panel, between notes and under one; POWER under one.
		PatternLab lab(make());
		press(lab, Button::Play);
		check(lab.run({}, 0.5).empty() && plays(lab), "PLAY pressed on the panel waits for a note's clock, and the note plays from step 1");
		lab.run({{0.0, 24, true}}, 0.45);
		press(lab, Button::Play);
		const bool off = lab.run({{0.5, 24, false}}, 0.8).empty() && !lab.unit.runs();
		check(off && plays(lab), "PLAY pressed under a note stops it until the next one");
		lab.run({{0.0, 24, true}}, 0.45);
		the101(lab).setPower(false);
		lab.run({}, 0.3);
		the101(lab).setPower(true);
		check(lab.run({{0.3, 24, false}}, 1.5).empty() && !lab.unit.runs() && plays(lab), "POWER off and on under a note: silent until the next one");
	}
	{
		PatternLab lab(patternUnit({step101(12), step101(12, true), step101(19), step101(24, false, true), step101(31)}));
		std::vector<PatternStep> want;
		for (const int k : {0, 2, 3, 4, 5, 7, 8, 9})
			want.push_back({0.1 + k * step, std::vector<int>{12, 0, 19, 24, 31}[size_t(k % 5)]});
		check(lab.same(lab.run({{0.1, 24, true}, {0.1 + 9.5 * step, 24, false}}, 1.6), want), "rests and legato steps");
	}
	{
		// All 100 steps, and notes back to back as long as the sequence: one goes straight on into the next.
		Steps steps;
		for (int k = 0; k < 100; ++k)
			steps.push_back(step101(k * 17 % 53));
		PatternLab lab(patternUnit(steps));
		std::vector<PatternStep> want;
		lab.plays(want, 0, 0.1, 105);
		check(lab.same(lab.run({{0.1, 24, true}, {0.1 + 104.5 * step, 24, false}}, 0.5 + 105 * step), want, true), "a sequence of 100 steps");
		PatternLab loop(make());
		want.clear();
		std::vector<lemus::test::PatternNote> notes;
		loop.plays(want, 0, 0.1, 6 * 7);
		for (int k = 0; k < 6; ++k)
			notes.push_back({0.1 + k * 7 * step, 24, true}), notes.push_back({0.1 + (k + 1) * 7 * step, 24, false});
		check(loop.same(loop.run(notes, 0.5 + 42 * step), want, true), "notes as long as the sequence, back to back");
	}
	{
		// Sync Clock: each step, and another under a note: on from that one's next line.
		bool ok = true;
		for (int div = 0; div < 6; ++div) {
			PatternLab lab(make());
			setParam(the101(lab), Id::clockDiv, div);
			const double each = 60 / PatternLab::kBpm / SH101Processor::clocksPerBeat(div);
			std::vector<PatternStep> want;
			for (int k = 0; k < 9; ++k)
				want.push_back({0.1 + k * each, lab.unit.tunes[0][size_t(k % 7)]});
			ok = ok && lab.same(lab.run({{0.1, 24, true}, {0.1 + 8.6 * each, 24, false}}, 0.4 + 9 * each), want);
		}
		check(ok, "Sync Clock sets the steps, 1/4 to 1/32");
		PatternLab lab(make());
		std::vector<PatternStep> want, came = lab.run({{0.1, 24, true}}, 0.1 + 4.5 * step);
		setParam(the101(lab), Id::clockDiv, 1); // 1/8
		for (auto s : lab.run({{5.0 * step, 24, false}}, 1.0))
			came.push_back({s.t + 0.1 + 4.5 * step, s.note});
		lab.plays(want, 0, 0.1, 5);
		for (const int k : {5, 6})
			want.push_back({0.1 + (k - 2) * 2 * step, lab.unit.tunes[0][size_t(k)]});
		check(lab.same(came, want), "and changed under a note it goes on from the next line");
	}
	{
		// Another step right before the note's end, or PLAY pressed off under it: a note right after it still starts at step 1.
		PatternLab lab(make());
		std::vector<PatternStep> want;
		lab.run({{0.1, 24, true}}, 0.1 + 6.4 * step);
		setParam(the101(lab), Id::clockDiv, 1); // 1/8
		lab.run({}, 7.6 * step);
		for (int k = 0; k < 3; ++k)
			want.push_back({k * 2 * step, lab.unit.tunes[0][size_t(k)]});
		bool ok = lab.same(lab.run({{0.0, 24, false}, {0.0, 24, true}, {5 * step, 24, false}}, 1.0), want) && !lab.unit.runs();
		setParam(the101(lab), Id::clockDiv, 3);
		for (int k = 1; k < 7; ++k) {
			lab.run({{0.1, 24, true}}, 0.1 + (k - 0.6) * step);
			press(lab, Button::Play);
			lab.run({}, 0.1 + 7 * step - 0.1 - (k - 0.6) * step - 0.1);
			want.clear();
			lab.plays(want, 0, 0, 3);
			ok = lab.same(lab.run({{0.0, 24, false}, {0.0, 24, true}, {2.5 * step, 24, false}}, 1.0), want) && !lab.unit.runs() && ok;
		}
		check(ok, "Sync Clock or PLAY under a note: one right after it plays from step 1");
	}
	{
		// SYNC to HOST at any moment of a step and of the DAW's: no other step before it stops.
		int bad = 0;
		for (int k = 0; k < 240; k += 4) {
			const double at = (k % 5) * step / 5, song = k * 0.0005; // so far into a step, and so long before the DAW's next 16th
			PatternLab lab(make());
			lab.run({{0.1, 24, true}}, 0.1 + 2 * step + at);
			lab.songAt = [=](double t) { return (t + step - song) * PatternLab::kBpm / 60; };
			setParam(the101(lab), Id::sync, 1);
			setParam(the101(lab), Id::patterns, 0);
			const auto came = lab.run({}, 0.4);
			const bool ok = !lab.unit.runs() && (came.empty() || (came.size() == 1 && std::abs(came[0].t + at) < 0.004)); // (the one that was due comes the latency later)
			if (!ok)
				std::printf("      %.0f ms into a step, %.1f ms before the DAW's next: %zu more, the first at %.1f ms\n", at * 1000, song * 1000, came.size(), came.empty() ? 0.0 : came[0].t * 1000);
			bad += ok ? 0 : 1;
		}
		check(bad == 0, "SYNC to HOST at any moment, the DAW playing: no step more");
	}
	{
		// The keyboard: notes don't press its keys, and one held as PATTERN goes on is let go. The bender moves with the steps.
		PatternLab lab(make());
		auto &p = the101(lab);
		const auto keys = [&] {
			const auto down = p.snapshot().keys;
			return std::count(down.begin(), down.end(), true);
		};
		setParam(p, Id::patterns, 0);
		lab.run({{0.0, 60, true}}, 0.2);
		const bool held = p.snapshot().lines.gate && p.snapshot().keys[60 - 53];
		setParam(p, Id::patterns, 1);
		lab.run({}, 0.1);
		const bool gone = !p.snapshot().lines.gate && keys() == 0;
		lab.run({{0.1, 60, true}}, 0.3);
		check(held && gone && keys() == 0 && !p.snapshot().lines.gate && lab.run({{0.0, 60, false}}, 0.2).empty(), "no note presses a key, and one held as PATTERN goes on is let go");
		double bent = 0;
		lab.also = [&](int64_t s, int, juce::MidiBuffer &m) {
			if (s == 4800)
				m.addEvent(juce::MidiMessage::pitchWheel(1, 16383), 0);
			if (bent == 0 && p.snapshot().bend > 0.5)
				bent = double(s) / PatternLab::kRate;
		};
		lab.run({}, 0.3);
		check(std::abs(bent - 0.1 - lab.unit.p->getLatencySamples() / PatternLab::kRate) < 0.004, "the bender moves with the steps", juce::String((bent - 0.1) * 1000, 1) + " ms");
	}
	{
		// With no tempo from outside it runs at the MODULATOR's.
		auto unit = make();
		auto &p = static_cast<SH101Processor &>(*unit.p);
		sh101::Lfo lfo;
		lfo.prepare(PatternLab::kRate);
		bool ok = true;
		for (const double rate : {0.5, 0.7}) {
			setParam(p, Id::lfoRate, rate);
			lfo.setRate(rate);
			lfo.setWave(sh101::LfoWave::Triangle);
			juce::AudioBuffer<float> buf(2, 32);
			std::vector<double> at;
			for (int k = 0; k < int(3 * PatternLab::kRate) / 32; ++k) {
				juce::MidiBuffer m;
				if (k == 100 || k == 4000)
					m.addEvent(k == 100 ? juce::MidiMessage::noteOn(1, 24, uint8_t(100)) : juce::MidiMessage::noteOff(1, 24), 0);
				p.processBlock(buf, m);
				unit.steps(32, m, [&](int s, int) { at.push_back((k * 32 + s) / PatternLab::kRate); });
			}
			ok = ok && at.size() > 5 && std::abs((at.back() - at.front()) / double(at.size() - 1) * lfo.hz() - 1) < 0.01;
			std::printf("      RATE %.1f: %zu steps, %.2f a second (the MODULATOR's %.2f)\n", rate, at.size(), at.size() > 1 ? double(at.size() - 1) / (at.back() - at.front()) : 0.0, lfo.hz());
		}
		check(ok, "with no tempo from a DAW it runs at LFO/CLK RATE's");
	}
	{
		SH101Processor p(nullptr);
		plainPatch(p);
		Runner r(p, 48000, 64);
		const int latency = p.getLatencySamples();
		setParam(p, Id::patterns, 1);
		p.prepareToPlay(48000, 64);
		r.run(0.2, [](juce::MidiBuffer &m, double t, int) {
			if (t == 0)
				m.addEvent(juce::MidiMessage::noteOn(1, 24, juce::uint8(100)), 0);
		});
		check(p.getLatencySamples() == latency && p.snapshot().lines.gate, "without the CPU PATTERN does nothing: notes play the voice");
	}
}

// The standalone app has no transport: SYNC is OFF or PATTERN, and a session's HOST (the DAW's tempo in
// EXT CLK IN) goes off as it loads, so the MODULATOR clocks the arpeggio. In a DAW, SYNC is as it was.
void testStandalone()
{
	std::printf("Standalone app: no SYNC: HOST\n");
	juce::MemoryBlock synced; // saved in a DAW with SYNC on
	{
		SH101Processor a(&sh101Rom());
		setParam(a, Id::sync, 1);
		a.getStateInformation(synced);
	}
	auto syncOn = [](SH101Processor &p) { return p.params().getRawParameterValue(Id::sync)->load() > 0.5f; };
	{
		SH101Processor d(&sh101Rom());
		d.setStateInformation(synced.getData(), int(synced.getSize()));
		check(!d.standalone() && syncOn(d), "in a DAW: the session's SYNC stays on");
	}
	// as the app: the plugin's type while it runs (put back for the DAW's checks)
	struct AsApp {
		AsApp() { juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone; }
		~AsApp() { juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined; }
	};
	auto asApp = std::make_unique<AsApp>();
	SH101Processor p(&sh101Rom());
	p.setStateInformation(synced.getData(), int(synced.getSize()));
	check(p.standalone() && !syncOn(p), "standalone: the session's SYNC goes off as it loads");
	// ARP UP on three held notes, with no transport: the MODULATOR steps it
	plainPatch(p);
	Runner r(p, 48000, 64);
	std::set<int> notes;
	r.run(1.5, [&](juce::MidiBuffer &m, double t, int) {
		if (t == 0) {
			p.setButton(Button::ArpUp, true);
			for (int n : {53, 57, 60})
				m.addEvent(juce::MidiMessage::noteOn(1, n, juce::uint8(100)), 0);
		}
		if (t > 0.1)
			p.setButton(Button::ArpUp, false);
	}, [&](const SH101Processor::Snapshot &s, double t) {
		if (t > 0.2 && s.lines.gate)
			notes.insert(s.lines.kcv);
	});
	check(notes.size() == 3, "standalone: the arpeggio steps through the three notes on the MODULATOR's clock",
	      juce::String(int(notes.size())) + " pitches");

	// The bar: SYNC is OFF or PATTERN in the app; a click anywhere else but ? does nothing, and ?
	// opens the key list. In a DAW it has HOST's divisions, too. Without the ROM no sequence can play:
	// no SYNC in the app, no PATTERN in a DAW.
	using View = sh101::HardwareView;
	auto click = [](View &v, float x) {
		const juce::Point<float> at(x, View::kPanelHeight + View::kBarHeight / 2.0f);
		const auto now = juce::Time::getCurrentTime();
		const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f,
		                         0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	auto panelOf = [](View &v) { return v.createComponentSnapshot({0, 0, View::kWidth, View::kPanelHeight}, true, 0.25f); };
	auto same = [](const juce::Image &a, const juce::Image &b) {
		for (int y = 0; y < a.getHeight(); ++y)
			for (int x = 0; x < a.getWidth(); ++x)
				if (a.getPixelAt(x, y) != b.getPixelAt(x, y))
					return false;
		return true;
	};
	const float syncX = lemus::panel::Bar::kLeft + 80; // in SYNC's pill
	const juce::Point<float> button(syncX, View::kPanelHeight + View::kBarHeight / 2.0f);
	const auto is = [](bool ok, const char *what) { check(ok, what); };
	{
		View v(p);
		v.setBounds(0, 0, View::kWidth, View::kHeight);
		const auto front = panelOf(v);
		click(v, View::kWidth / 2.0f);
		const bool still = !p.patterns() && same(front, panelOf(v));
		lemus::test::syncListChecks(p, v, button, {"OFF", "PATTERN"}, is);
		click(v, View::kWidth - 10 - lemus::panel::Bar::kGripClear - 17); // ?
		const bool help = !same(front, panelOf(v));
		check(still && help, "standalone: a click past SYNC does nothing; ? opens the keys");
		SH101Processor bare(nullptr);
		View w(bare);
		w.setBounds(0, 0, View::kWidth, View::kHeight);
		click(w, syncX);
		check(!syncOn(bare) && bare.params().getRawParameterValue(Id::patterns)->load() == 0, "and without the ROM it isn't there");
	}
	asApp.reset();
	{
		SH101Processor d(&sh101Rom());
		View v(d);
		v.setBounds(0, 0, View::kWidth, View::kHeight);
		const juce::StringArray hosts{"OFF", "HOST 1/32", "HOST 1/16T", "HOST 1/16", "HOST 1/8T", "HOST 1/8", "HOST 1/4"};
		auto all = hosts;
		all.add("PATTERN");
		lemus::test::syncListChecks(d, v, button, all, is);
		setParam(d, Id::clockDiv, 0);
		check(lemus::test::pickSync(v, button, "PATTERN") && d.params().getRawParameterValue(Id::clockDiv)->load() == 3, "PATTERN starts at a step a sixteenth");
		SH101Processor bare(nullptr);
		View w(bare);
		w.setBounds(0, 0, View::kWidth, View::kHeight);
		lemus::test::syncListChecks(bare, w, button, hosts, is); // (without the ROM no sequence can play)
	}
}

} // namespace

// --panel OUT.png [SCALE] [off|voice|keys|held|pattern|app|app-keys] [--artwork PACK.svg]: draws the
// hardware view (no window) into a PNG and quits; off: switched off; voice: without the ROM; keys: the
// key list open; held: HOLD and a key held by a right-click; pattern: SYNC: PATTERN 1/16T, a note
// playing; sync: SYNC's list open; app: as the standalone app; with an artwork pack, its marks.
int panelShot(const char *path, float scale, std::string mode, const char *artworkPath)
{
	if (mode.rfind("app", 0) == 0) { // as the standalone app (the plugin's type, until the tool quits)
		juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
		mode = mode == "app-keys" ? "keys" : "";
	}
	const bool off = mode == "off", voice = mode == "voice";
	juce::MemoryBlock artwork;
	if (artworkPath != nullptr)
		juce::File::getCurrentWorkingDirectory().getChildFile(artworkPath).loadFileAsData(artwork);
	SH101Processor p(voice ? nullptr : &sh101Rom(), lemus::Artwork::parse(artworkPath != nullptr ? &artwork : nullptr));
	p.prepareToPlay(48000, 512);
	p.setPower(!off);
	juce::AudioBuffer<float> buf(2, 512);
	juce::MidiBuffer midi;
	if (mode == "pattern") {
		p.writeSequence({step101(12), step101(24), step101(19)});
		setParam(p, Id::patterns, 1);
		setParam(p, Id::clockDiv, 4);
		midi.addEvent(juce::MidiMessage::noteOn(1, 24, juce::uint8(100)), 0);
	}
	for (int b = 0; b < 8; ++b, midi.clear())
		p.processBlock(buf, midi);
	sh101::HardwareView view(p);
	view.setBounds(0, 0, sh101::HardwareView::kWidth, sh101::HardwareView::kHeight);
	if (mode == "keys")
		view.keyPressed(juce::KeyPress('?', {}, '?'));
	if (mode == "sync")
		lemus::test::clickOn(view, {lemus::panel::Bar::kLeft + 80, sh101::HardwareView::kPanelHeight + sh101::HardwareView::kBarHeight / 2.0f});
	if (mode == "held") {
		// Right-clicks on HOLD and on the C4 key (key 7), at their centres.
		for (const auto &e : sh101::panel::elements)
			if ((e.type == sh101::panel::PType::Button && std::string(e.label) == "hold") ||
			    (e.type == sh101::panel::PType::Key && juce::roundToInt(e.v[0]) == 7)) {
				const juce::Point<float> at(0.5f * (e.box[0] + e.box[2]) * sh101::HardwareView::kPxPerMm,
				                            0.5f * (e.box[1] + e.box[3]) * sh101::HardwareView::kPxPerMm);
				const auto now = juce::Time::getCurrentTime();
				const juce::MouseEvent me(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier),
				                          0, 0, 0, 0, 0, &view, &view, now, at, now, 1, false);
				view.mouseDown(me);
				view.mouseUp(me.withNewPosition(at));
			}
	}
	const auto image = view.createComponentSnapshot(view.getLocalBounds(), true, scale);
	const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(path);
	out.deleteFile();
	juce::FileOutputStream stream(out);
	juce::PNGImageFormat().writeImageToStream(image, stream);
	std::printf("%s: %d x %d\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
	return 0;
}

// The level standard (RULES.md): the default sound's C4 at velocity 100 is about -18 dBFS RMS over its
// first second.
void testLevel()
{
	std::printf("Level\n");
	bool sent = false;
	const auto c4 = [&sent](juce::MidiBuffer &midi, double, int) {
		if (!sent)
			midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
		sent = true;
	};
	{
		SH101Processor p(&sh101Rom());
		Runner r(p);
		r.run(0.3);
		const auto x = r.run(1.02, c4);
		const double db = 20 * std::log10(rms(x, size_t(0.01 * r.rate), size_t(r.rate)));
		check(std::fabs(db + 18) < 0.5, ("the default sound's C4 is at " + juce::String(db, 2) + " dBFS RMS").toRawUTF8());
	}
	// a session saved with model 1 keeps model 1's level, and is model 1 when saved again
	juce::MemoryBlock now, old;
	{
		auto p = std::make_unique<SH101Processor>(&sh101Rom());
		p->getStateInformation(now);
	}
	auto xml = juce::AudioProcessor::getXmlFromBinary(now.getData(), int(now.getSize()));
	check(xml != nullptr && xml->getIntAttribute("model") == 2, "a new instance is saved as model 2");
	xml->setAttribute("model", 1);
	juce::AudioProcessor::copyXmlToBinary(*xml, old);
	auto play = [&](const juce::MemoryBlock &state, int &savedAs) {
		auto p = std::make_unique<SH101Processor>(&sh101Rom());
		p->setStateInformation(state.getData(), int(state.getSize()));
		Runner r(*p);
		r.run(0.3);
		sent = false;
		const auto out = r.run(1.0, c4);
		juce::MemoryBlock again;
		p->getStateInformation(again);
		const auto x = juce::AudioProcessor::getXmlFromBinary(again.getData(), int(again.getSize()));
		savedAs = x != nullptr ? x->getIntAttribute("model") : 0;
		return out;
	};
	int newModel = 0, oldModel = 0;
	const auto a = play(now, newModel), b = play(old, oldModel);
	const float gain = juce::Decibels::decibelsToGain(float(SH101Processor::kLevelDb));
	float diff = 0, top = 0;
	for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
		diff = std::max(diff, std::fabs(a[i] - gain * b[i]));
		top = std::max(top, std::fabs(a[i]));
	}
	check(top > 0.01f && diff <= top * 1e-5f, ("a model 1 session plays " + juce::String(SH101Processor::kLevelDb, 2) + " dB under a new one, the same otherwise").toRawUTF8());
	check(newModel == 2 && oldModel == 1, "and each is saved again as what it was");
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI juceInit;
	if (argc > 2 && std::string(argv[1]) == "--panel") {
		const char *art = nullptr;
		for (int a = 2; a + 1 < argc; ++a)
			if (std::string(argv[a]) == "--artwork")
				art = argv[a + 1];
		const std::string mode = argc > 4 ? argv[4] : "";
		return panelShot(argv[2], argc > 3 && argv[3][0] != '-' ? float(std::atof(argv[3])) : 1.0f, mode, art);
	}
	if (argc > 1 && std::string(argv[1]) == "--patterns") {
		testPatterns();
		std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
		return g_failures ? 1 : 0;
	}
	for (int i = 1; i < argc; ++i) {
		const juce::String a(argv[i]);
		if (a == "--quick")
			g_quick = true;
		else {
			g_outDir = juce::File::getCurrentWorkingDirectory().getChildFile(a);
			g_outDir.createDirectory();
		}
	}
	{
		SH101Processor p(&sh101Rom());
		std::printf("ROM\n");
		check(p.romLoaded(), "firmware ROM embedded");
	}
	testPitch();
	testRepeatedNotes();
	testMidiKeyboard();
	testMidiAlone();
	testArpeggioFromMidi();
	testSyncArpeggio();
	testSyncSequencer();
	testSyncLatency();
	testSyncOff();
	testPatterns();
	testStandalone();
	testSequence();
	testPower();
	testVoiceMode();
	testIdle();
	testState();
	testLevel();
	testRatesAndBlocks();
	testStability();
	testStress();
	std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
	return g_failures ? 1 : 0;
}
