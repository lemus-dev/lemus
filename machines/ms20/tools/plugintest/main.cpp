// Headless test of the MS-20's processor: MIDI plays it, settings at random never blow up, long runs
// stay finite, the session keeps the controls, the cables and the wheel and loads settled, the values
// read as printed, it sleeps with exact zeros and wakes sounding the same, POWER (a boot from cold, a
// run-down to exact zeros, a session load neither), the bar's SIGNAL IN (in a DAW and in the standalone
// app), the panel (--panel).
#include "HardwareView.h"
#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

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

using Events = std::vector<std::pair<int, juce::MidiMessage>>;

std::vector<float> run(Ms20Processor &p, int samples, const Events &events = {})
{
	std::vector<float> out(size_t(samples), 0.0f);
	juce::MidiBuffer midi;
	for (int at = 0; at < samples; at += kBlock) {
		const int len = std::min(kBlock, samples - at);
		juce::AudioBuffer<float> block(2, len);
		block.clear();
		midi.clear();
		for (const auto &[pos, m] : events)
			if (pos >= at && pos < at + len)
				midi.addEvent(m, pos - at);
		p.processBlock(block, midi);
		for (int i = 0; i < len; ++i)
			out[size_t(at + i)] = block.getSample(0, i);
	}
	return out;
}

double rmsDb(const std::vector<float> &x, int from, int to)
{
	double s = 0;
	for (int i = from; i < to; ++i)
		s += double(x[size_t(i)]) * x[size_t(i)];
	return 10 * std::log10(s / std::max(1, to - from) + 1e-30);
}

bool finite(const std::vector<float> &x)
{
	for (float v : x)
		if (!std::isfinite(v) || std::fabs(v) > 4)
			return false;
	return true;
}

void prepare(Ms20Processor &p)
{
	p.setRateAndBufferSizeDetails(kRate, kBlock);
	p.prepareToPlay(kRate, kBlock);
}

void set(Ms20Processor &p, const char *id, float plain)
{
	auto *param = p.params().getParameter(id);
	param->setValueNotifyingHost(param->convertTo0to1(plain));
}

Events note(int n, double on, double off)
{
	return {{int(on * kRate), juce::MidiMessage::noteOn(1, n, juce::uint8(100))}, {int(off * kRate), juce::MidiMessage::noteOff(1, n)}};
}

void testMidi()
{
	std::printf("MIDI\n");
	Ms20Processor p;
	prepare(p);
	const auto out = run(p, int(1.0 * kRate), note(48, 0.1, 0.5));
	check(rmsDb(out, int(0.2 * kRate), int(0.4 * kRate)) > -40, "a note sounds");
	check(rmsDb(out, 0, int(0.09 * kRate)) < -120, "and nothing before it");
	check(finite(out), "finite");
}

// Broken MIDI from the DAW (card #282): a raw note cut short, or with a data byte over 127. None plays and none lets go of
// a note: sample for sample as without them. A note byte over 127 wrote past the 128 notes of m_midiNotes.
void testBrokenMidi()
{
	std::printf("Broken MIDI\n");
	const auto raw = [](double t, std::vector<uint8_t> bytes) { return std::pair<int, juce::MidiMessage>{int(t * kRate), juce::MidiMessage(bytes.data(), int(bytes.size()))}; };
	const Events without = note(60, 0.1, 0.8);
	Events with = without;
	for (const auto &e : {raw(0.05, {0x90, 0x80 | 72, 100}), raw(0.05, {0x90, 72, 0x80 | 100}), raw(0.05, {0x90}), raw(0.05, {0x90, 72}),
	                      raw(0.3, {0x80, 0x80 | 60, 0}), raw(0.3, {0x80}), raw(0.3, {0x80, 60})})
		with.push_back(e);
	std::stable_sort(with.begin(), with.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
	Ms20Processor a, b;
	prepare(a);
	prepare(b);
	const auto broken = run(a, int(1.0 * kRate), with), plain = run(b, int(1.0 * kRate), without);
	check(broken == plain, "notes cut short or with a byte over 127 change nothing: sample for sample as without them");
}

void testStress()
{
	std::printf("Stress\n");
	Ms20Processor p;
	prepare(p);
	std::mt19937 rng(20);
	std::uniform_real_distribution<float> u(0, 1);
	bool ok = true;
	for (int round = 0; round < 40; ++round) {
		for (auto *param : p.getParameters())
			param->setValueNotifyingHost(u(rng));
		ok = ok && finite(run(p, int(0.25 * kRate), note(36 + int(u(rng) * 36), 0.0, 0.2)));
	}
	check(ok, "40 rounds of random settings stay finite and in range");
	ok = finite(run(p, int(20 * kRate), note(60, 0.0, 19.0)));
	check(ok, "a 20 s note stays finite");
}

// The keys down after a run: the machine's keys and the KBD TRIG LED (IC13B low: a trigger held).
bool anyKeyDown(Ms20Processor &p)
{
	const auto d = p.display();
	bool any = d.leds.kbd;
	for (bool k : d.keys)
		any = any || k;
	return any;
}

// Stuck notes (a user: "one note playing all the time, only reloading the plugin fixed it"). A note
// is held while any note-on for it has had no note-off: a doubled note-on, or a note-on whose
// note-off the host never delivered (bypassed or switched off meanwhile, the note-off sent to another
// track), lets go at the next note-off for that note, as on any synth. Notes that fold onto one key
// (36 and 48), the same note on two channels, and a key held on the panel each keep the key down
// until the last lets go. Then random note streams (legato on one sample, notes one sample long,
// chords, trills, blocks of any size) leave no key down and the trigger idle once they end.
void testStuckNotes(int rounds)
{
	std::printf("Stuck notes\n");
	auto on = [](int n, double t, int ch = 1) { return std::pair<int, juce::MidiMessage>{int(t * kRate), juce::MidiMessage::noteOn(ch, n, juce::uint8(100))}; };
	auto off = [](int n, double t, int ch = 1) { return std::pair<int, juce::MidiMessage>{int(t * kRate), juce::MidiMessage::noteOff(ch, n)}; };
	{
		Ms20Processor p;
		prepare(p);
		run(p, int(1.0 * kRate), {on(60, 0.05), on(60, 0.5), off(60, 0.7)});
		const auto tail = run(p, int(2.0 * kRate));
		check(!anyKeyDown(p) && rmsDb(tail, int(1.5 * kRate), int(2.0 * kRate)) < -80,
		      "a note whose note-off never came lets go when that note is played and released again");
	}
	{
		Ms20Processor p;
		prepare(p);
		run(p, int(0.6 * kRate), {on(60, 0.05), on(60, 0.05), off(60, 0.4)});
		run(p, int(2.0 * kRate));
		check(!anyKeyDown(p), "a doubled note-on lets go at the note-off");
	}
	{
		Ms20Processor p;
		prepare(p);
		run(p, int(0.5 * kRate), {on(36, 0.05), on(48, 0.1), off(36, 0.3)});
		const bool held = p.display().keys[0];
		run(p, int(0.5 * kRate), {off(48, 0.1)});
		check(held && !p.display().keys[0], "two notes on one key (36 and 48): down until both let go");
	}
	{
		Ms20Processor p;
		prepare(p);
		run(p, int(0.5 * kRate), {on(60, 0.05, 1), on(60, 0.1, 2), off(60, 0.3, 1)});
		const bool held = p.display().keys[12];
		run(p, int(0.5 * kRate), {off(60, 0.1, 2)});
		check(held && !p.display().keys[12], "the same note on two channels: down until both let go");
	}
	{
		Ms20Processor p;
		prepare(p);
		p.setKey(12, true);
		run(p, int(0.5 * kRate), {on(60, 0.05), off(60, 0.3)});
		const bool held = p.display().keys[12];
		p.setKey(12, false);
		run(p, int(0.2 * kRate));
		check(held && !p.display().keys[12], "a key held on the panel stays down through MIDI's note on that key, and lets go with the panel");
	}
	{
		Ms20Processor p;
		prepare(p);
		run(p, int(0.5 * kRate), {on(60, 0.05), on(64, 0.1)});
		run(p, int(0.2 * kRate), {{0, juce::MidiMessage::allNotesOff(1)}});
		run(p, int(0.5 * kRate), {on(60, 0.05), off(60, 0.2)});
		check(!anyKeyDown(p), "All Notes Off lets go of every key, and the keys play as before after it");
	}
	// random note streams, balanced, in blocks of random sizes, on each filter board
	for (const bool rev2 : {false, true}) {
	Ms20Processor p;
	prepare(p);
	p.setRev2(rev2);
	set(p, "eg2_release", 1.0f);
	set(p, "eg1_release", 1.0f);
	std::mt19937 rng(rev2 ? 456 : 123);
	std::uniform_real_distribution<double> u(0, 1);
	int stuck = 0, firstStuck = -1;
	for (int round = 0; round < rounds; ++round) {
		set(p, "portamento", u(rng) < 0.3 ? float(10 * u(rng)) : 0.0f);
		Events ev;
		double t = 0.01;
		const int kind = int(u(rng) * 5);
		auto note = [&] { return 30 + int(u(rng) * 70); };
		if (kind == 0) { // legato: the next note on the sample the last lets go, either order
			int last = note();
			ev.push_back(on(last, t));
			for (int i = 0; i < 8; ++i) {
				t += 0.01 + 0.15 * u(rng);
				const int next = note();
				if (u(rng) < 0.5) {
					ev.push_back(off(last, t));
					ev.push_back(on(next, t));
				} else {
					ev.push_back(on(next, t));
					ev.push_back(off(last, t));
				}
				last = next;
			}
			ev.push_back(off(last, t + 0.1));
		} else if (kind == 1) { // notes 0-2 samples long
			for (int i = 0; i < 12; ++i, t += 0.02 + 0.05 * u(rng)) {
				const int n = note();
				ev.push_back(on(n, t));
				ev.push_back(off(n, t + int(u(rng) * 3) / kRate));
			}
		} else if (kind == 2) { // chords let go in any order
			for (int c = 0; c < 3; ++c, t += 0.3) {
				std::vector<int> ns;
				for (int i = 0; i < 4; ++i)
					ns.push_back(note());
				for (int n : ns)
					ev.push_back(on(n, t + 0.002 * u(rng)));
				std::shuffle(ns.begin(), ns.end(), rng);
				for (int n : ns)
					ev.push_back(off(n, t + 0.1 + 0.15 * u(rng)));
			}
		} else if (kind == 3) { // a fast trill, overlapping
			const int a = note(), b = note();
			for (int i = 0; i < 16; ++i, t += 0.03) {
				const int n = i % 2 ? b : a;
				ev.push_back(on(n, t));
				ev.push_back(off(n, t + 0.045));
			}
		} else { // the same note again and again, overlapping itself
			const int n = note();
			for (int i = 0; i < 6; ++i, t += 0.05) {
				ev.push_back(on(n, t));
				ev.push_back(off(n, t + 0.08));
			}
		}
		std::stable_sort(ev.begin(), ev.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
		const int len = ev.back().first + int(0.05 * kRate);
		juce::MidiBuffer midi;
		for (int at = 0; at < len;) {
			static constexpr int kSizes[] = {1, 7, 32, 64, 128, 256, 480, 512, 1024};
			const int n = std::min(kSizes[int(u(rng) * 9)], len - at);
			juce::AudioBuffer<float> block(2, n);
			block.clear();
			midi.clear();
			for (const auto &[pos, m] : ev)
				if (pos >= at && pos < at + n)
					midi.addEvent(m, pos - at);
			p.processBlock(block, midi);
			at += n;
		}
		const auto tail = run(p, int(2.5 * kRate));
		if (anyKeyDown(p) || rmsDb(tail, int(2.0 * kRate), int(2.5 * kRate)) > -80) {
			if (firstStuck < 0)
				firstStuck = round;
			++stuck;
			std::printf("    round %d (kind %d): keys down %d, KBD TRIG %d, tail %.1f dB\n", round, kind, int(anyKeyDown(p)), int(p.display().leds.kbd),
			            rmsDb(tail, int(2.0 * kRate), int(2.5 * kRate)));
			run(p, int(0.1 * kRate), {{0, juce::MidiMessage::allNotesOff(1)}});
		}
	}
	char line[160];
	std::snprintf(line, sizeof line, "%s: %d random note streams end with no key down, the trigger idle and silence (%d stuck)", rev2 ? "Rev 2" : "Rev 1",
	              rounds, stuck);
	check(stuck == 0, line);
	}
}

void testSession()
{
	std::printf("Session\n");
	Ms20Processor a;
	set(a, "lpf_cutoff", 3.5f);
	set(a, "vco2_pitch", -4.0f);
	ms20::Patch cables;
	cables.connect(ms20::Jack::LpfExtCutoff, int(ms20::Jack::MgTriangle));
	a.setPatch(cables);
	juce::MemoryBlock state;
	a.getStateInformation(state);
	Ms20Processor b;
	b.setStateInformation(state.getData(), int(state.getSize()));
	check(std::abs(b.params().getRawParameterValue("lpf_cutoff")->load() - 3.5f) < 1e-4f, "the controls come back");
	check(std::abs(b.params().getRawParameterValue("vco2_pitch")->load() + 4.0f) < 1e-4f, "a centre-zero knob too");
	check(b.patch() == cables, "the cables come back");
	check(b.modelVersion() == Ms20Processor::kModelVersion, "with the model version");

	// the control wheel has no spring: it stays where it was left
	a.setWheel(0.5);
	a.getStateInformation(state);
	Ms20Processor w;
	w.setStateInformation(state.getData(), int(state.getSize()));
	check(std::abs(w.manual().wheel - 0.5) < 1e-9, "the control wheel's place comes back");
	auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	xml->removeAttribute("wheel");
	juce::MemoryBlock old;
	juce::AudioProcessor::copyXmlToBinary(*xml, old);
	w.setWheel(-0.3);
	w.setStateInformation(old.getData(), int(old.getSize()));
	check(w.manual().wheel == 0.0, "a session from before it was saved: the wheel at its centre");

	// the values as the panel prints them
	auto text = [&](const char *id, float plain) {
		auto *param = a.params().getParameter(id);
		return param->getText(param->convertTo0to1(plain), 32);
	};
	check(text("vco2_pitch", -4.0f) == "-2.00" && text("master_tune", 3.0f) == "+1.50" && text("master_tune", 0.0f) == "0.00",
	      "VCO 2 PITCH and MASTER TUNE read -5 to +5, as printed");
	auto *pitch = a.params().getParameter("vco2_pitch");
	check(text("vco2_pitch", 0.06f) == "+0.03" && text("vco2_pitch", 0.0f) == "0.00" &&
	          std::abs(pitch->convertFrom0to1(pitch->getValueForText("+0.03")) - 0.06f) < 1e-4f,
	      "VCO 2 PITCH reads and types to 0.01 of its scale (about 3 cents)");
	auto *tune = a.params().getParameter("master_tune");
	check(std::abs(tune->convertFrom0to1(tune->getValueForText("+2.5")) - 5.0f) < 1e-4f &&
	          std::abs(tune->convertFrom0to1(tune->getValueForText("-1")) + 2.0f) < 1e-4f,
	      "and type in the same way");
	auto *cutoff = a.params().getParameter("lpf_cutoff");
	check(text("lpf_cutoff", 6.25f) == "6.25" && std::abs(cutoff->convertFrom0to1(cutoff->getValueForText("6.25")) - 6.25f) < 1e-4f,
	      "the knobs read and type their 0-10 scale to 0.01");
	auto *volume = a.params().getParameter("volume");
	check(text("volume", 0.2f) == "POWER OFF" && text("volume", 4.0f) == "4.00" && volume->getValueForText("POWER OFF") == 0.0f,
	      "VOLUME's counter-clockwise click reads POWER OFF");
}

float peakOf(const std::vector<float> &x, int from, int to)
{
	float m = 0;
	for (int i = from; i < to; ++i)
		m = std::max(m, std::fabs(x[size_t(i)]));
	return m;
}

// A session loads warm: the circuit settled at its controls and cables, as a plugin load is, not
// stepping there from the defaults' operating point in the first blocks. KBD TRIG OUT's idle +5 V
// into VCA INITIAL GAIN holds the VCA open, so a step would be heard (it was a 0.7 peak thump).
void testSessionWarm()
{
	std::printf("Session load\n");
	Ms20Processor a;
	set(a, "lpf_cutoff", 2.0f);
	set(a, "hpf_cutoff", 6.0f);
	set(a, "lpf_peak", 8.0f);
	set(a, "vco2_pitch", -4.0f);
	set(a, "master_tune", 3.0f);
	set(a, "portamento", 5.0f);
	set(a, "volume", 9.0f);
	ms20::Patch cables;
	cables.connect(ms20::Jack::LpfExtCutoff, int(ms20::Jack::MgTriangle));
	cables.connect(ms20::Jack::InitialGain, int(ms20::Jack::KbdTrigOut));
	a.setPatch(cables);
	juce::MemoryBlock state;
	a.getStateInformation(state);
	// the reference: the machine handed the session's settings before it is prepared (a plugin load)
	Ms20Processor r;
	r.setStateInformation(state.getData(), int(state.getSize()));
	r.machineForTests().setControls(r.controls());
	r.machineForTests().setPatch(r.patch());
	prepare(r);
	const auto ref = run(r, int(0.5 * kRate));
	// the host's order for a new instance: the session, then prepare
	Ms20Processor c;
	c.setStateInformation(state.getData(), int(state.getSize()));
	prepare(c);
	check(run(c, int(0.5 * kRate)) == ref, "loaded before prepare: the same as a plugin load at its settings, bit for bit");
	// into one that is running at the defaults
	Ms20Processor b;
	prepare(b);
	run(b, int(1.0 * kRate));
	b.setStateInformation(state.getData(), int(state.getSize()));
	const auto into = run(b, int(0.5 * kRate));
	const float pi = peakOf(into, 0, int(0.2 * kRate)), pr = peakOf(ref, 0, int(0.2 * kRate));
	std::printf("        first 0.2 s peak %.4f (a plugin load's %.4f)\n", double(pi), double(pr));
	check(pi <= pr * 1.1f && std::abs(rmsDb(into, int(0.4 * kRate), int(0.5 * kRate)) - rmsDb(ref, int(0.4 * kRate), int(0.5 * kRate))) < 1,
	      "loaded into a running one: no thump, settled as a plugin load is");
}

void testSleep()
{
	std::printf("Sleep\n");
	Ms20Processor p;
	prepare(p);
	set(p, "eg2_release", 0.0f);
	// after the note, SIGNAL OUT's coupling lets a few microvolts of the VCA's step go over about
	// 1.5 s: the machine sleeps once that is under -120 dB for 100 ms
	const auto first = run(p, int(3.0 * kRate), note(48, 0.0, 0.3));
	check(p.asleep(), "asleep within 3 s of the note");
	bool zeros = true;
	for (int i = int(2.9 * kRate); i < int(3.0 * kRate); ++i)
		zeros = zeros && first[size_t(i)] == 0.0f;
	check(zeros, "with exact zeros");
	const auto again = run(p, int(1.0 * kRate), note(48, 0.0, 0.3));
	check(!p.asleep() && rmsDb(again, int(0.1 * kRate), int(0.3 * kRate)) > -40, "a key wakes it");
	// the VCOs and the MG run free: after a sleep they take up where they stopped, so the note is
	// the same note at another phase
	const double a = rmsDb(first, int(0.1 * kRate), int(0.3 * kRate)), b = rmsDb(again, int(0.1 * kRate), int(0.3 * kRate));
	check(std::abs(a - b) < 0.5, "and it sounds as it did (level within 0.5 dB)");
}

double maxDiff(const std::vector<float> &a, const std::vector<float> &b, int from, int to)
{
	double m = 0;
	for (int i = from; i < to; ++i)
		m = std::max(m, double(std::fabs(a[size_t(i)] - b[size_t(i)])));
	return m;
}

bool zerosFrom(const std::vector<float> &x, int from)
{
	for (size_t i = size_t(from); i < x.size(); ++i)
		if (x[i] != 0.0f)
			return false;
	return true;
}

// POWER (VOLUME's click) is a switch-on from cold and a run-down (core/machine.h: switchOn); a
// plugin or session load is neither: warm, settled at its settings.
void testPower()
{
	std::printf("Power\n");
	// off with a note sounding: it runs down with the rails, then exact zeros whatever is played
	Ms20Processor p;
	prepare(p);
	run(p, int(0.3 * kRate), {{0, juce::MidiMessage::noteOn(1, 60, juce::uint8(100))}});
	p.setPowered(false);
	const auto down = run(p, int(1.0 * kRate), {{int(0.5 * kRate), juce::MidiMessage::noteOff(1, 60)}, {int(0.6 * kRate), juce::MidiMessage::noteOn(1, 48, juce::uint8(100))}});
	int last = 0;
	for (int i = 0; i < int(down.size()); ++i)
		if (down[size_t(i)] != 0.0f)
			last = i;
	std::printf("        run-down: sounding %.1f dB in its first 10 ms, last non-zero sample at %.3f s\n", rmsDb(down, 0, int(0.01 * kRate)),
	            last / kRate);
	check(rmsDb(down, 0, int(0.01 * kRate)) > -40 && rmsDb(down, int(0.05 * kRate), int(0.1 * kRate)) < rmsDb(down, 0, int(0.01 * kRate)) - 10,
	      "POWER off: the note runs down with the rails");
	check(zerosFrom(down, int(0.4 * kRate)) && finite(down), "then exact zeros, whatever is played");
	check(!p.machineForTests().powered(), "and the machine is off");
	run(p, int(0.2 * kRate), {{0, juce::MidiMessage::noteOff(1, 48)}}); // the key let go

	// on again: a boot from cold, beside a warm start (a new instance at the same settings)
	p.setPowered(true);
	const auto boot = run(p, int(2.5 * kRate), {{int(2.0 * kRate), juce::MidiMessage::noteOn(1, 48, juce::uint8(100))}});
	Ms20Processor w;
	prepare(w);
	const auto warm = run(w, int(2.5 * kRate), {{int(2.0 * kRate), juce::MidiMessage::noteOn(1, 48, juce::uint8(100))}});
	const float bootPeak = peakOf(boot, 0, int(0.5 * kRate));
	std::printf("        boot: peak %.4f in its first 0.5 s (a warm start's %.4f), %.4f from 0.5 s to 2 s\n", double(bootPeak),
	            double(peakOf(warm, 0, int(0.5 * kRate))), maxDiff(boot, warm, int(0.5 * kRate), int(2.0 * kRate)));
	check(maxDiff(boot, warm, 0, int(0.001 * kRate)) > 0 || maxDiff(boot, warm, 0, int(0.05 * kRate)) > 1e-3,
	      "POWER on: a boot from cold, not a warm start");
	check(bootPeak < 2 && finite(boot), "its transient stays in range");
	check(maxDiff(boot, warm, int(0.5 * kRate), int(2.0 * kRate)) < 1e-3, "and comes within 1 mV of a warm start's by 0.5 s");
	const double nb = rmsDb(boot, int(2.1 * kRate), int(2.4 * kRate)), nw = rmsDb(warm, int(2.1 * kRate), int(2.4 * kRate));
	std::printf("        a note 2 s after: %.2f dB (warm %.2f)\n", nb, nw);
	check(nb > -40 && std::abs(nb - nw) < 0.5, "a note 2 s after the switch sounds as on a warm start (level within 0.5 dB)");
	const auto settled = run(p, int(4.0 * kRate), {{0, juce::MidiMessage::noteOff(1, 48)}});
	check(p.asleep() && zerosFrom(settled, int(3.9 * kRate)), "booted and settled, it sleeps with exact zeros");
	const auto st = p.display().solver;
	check(st.failures == 0 && st.dcFailures == 0, "every solve converged through the run-down and the boot");

	// a session load is neither: into one that is off, a session saved on loads warm, settled
	Ms20Processor a;
	set(a, "lpf_cutoff", 4.0f);
	juce::MemoryBlock on;
	a.getStateInformation(on);
	Ms20Processor r;
	r.setStateInformation(on.getData(), int(on.getSize()));
	prepare(r);
	const auto ref = run(r, int(0.5 * kRate));
	Ms20Processor b;
	prepare(b);
	b.setPowered(false);
	run(b, int(0.5 * kRate));
	b.setStateInformation(on.getData(), int(on.getSize()));
	const auto loaded = run(b, int(0.5 * kRate));
	check(b.machineForTests().powered() && maxDiff(loaded, ref, 0, int(0.5 * kRate)) < 1e-4,
	      "a session saved on, loaded into one that is off: on and settled as a plugin load, no boot");
	// and into one that is on, a session saved off: off at once, no run-down
	juce::MemoryBlock off;
	set(a, "volume", 0.0f);
	a.setPowered(false);
	a.getStateInformation(off);
	b.setStateInformation(off.getData(), int(off.getSize()));
	const auto gone = run(b, int(0.2 * kRate), note(48, 0.0, 0.1));
	check(!b.powered() && zerosFrom(gone, 0), "a session saved off: off at once, exact zeros, no run-down");
	// turned out of the click again: a switch-on, from cold
	set(b, "volume", 5.0f);
	const auto again = run(b, int(0.1 * kRate));
	check(b.powered() && b.machineForTests().powered() && peakOf(again, 0, int(0.1 * kRate)) > 0, "VOLUME out of its click: on, from cold");
}

} // namespace

// The filter board (Rev 1 / Rev 2): switched from the bar, it rebuilds at the next block and plays;
// it comes back with the session; a session from before it was saved is Rev 1.
void testRev2()
{
	std::printf("Filter board\n");
	Ms20Processor p;
	prepare(p);
	set(p, "eg2_sustain", 10.0f);
	run(p, int(0.3 * kRate));
	p.setRev2(true);
	const auto out = run(p, int(1.0 * kRate), note(60, 0.1, 0.9));
	check(p.machineForTests().filterRev() == ms20::Machine::FilterRev::Rev2, "REV 2 from the bar: the machine takes it at the next block");
	check(finite(out) && rmsDb(out, int(0.3 * kRate), int(0.8 * kRate)) > -50, "and plays a note");
	juce::MemoryBlock state;
	p.getStateInformation(state);
	Ms20Processor b;
	b.setStateInformation(state.getData(), int(state.getSize()));
	check(b.rev2() && b.machineForTests().filterRev() == ms20::Machine::FilterRev::Rev2, "it comes back with the session");
	auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	xml->removeAttribute("filterRev");
	juce::MemoryBlock old;
	juce::AudioProcessor::copyXmlToBinary(*xml, old);
	b.setStateInformation(old.getData(), int(old.getSize()));
	check(!b.rev2() && b.machineForTests().filterRev() == ms20::Machine::FilterRev::Rev1, "a session from before it was saved: REV 1");
}

// Each instance its own unit: two instances' hiss differs; with fixed seeds (the tools) it repeats.
void testSeeds()
{
	std::printf("Seeds\n");
	auto hiss = [](bool fixed) {
		Ms20Processor::fixedSeeds(fixed);
		Ms20Processor p;
		prepare(p);
		set(p, "vco1_wave", 3.0f); // WHITE NOISE
		set(p, "eg2_sustain", 10.0f);
		auto out = run(p, int(0.3 * kRate), note(60, 0.05, 0.28));
		Ms20Processor::fixedSeeds(true);
		return out;
	};
	const auto a = hiss(false), b = hiss(false), c = hiss(true), d = hiss(true);
	auto same = [](const std::vector<float> &x, const std::vector<float> &y) { return x == y; };
	check(!same(a, b) && rmsDb(a, int(0.1 * kRate), int(0.25 * kRate)) > -60, "two instances hiss and wander apart");
	check(same(c, d), "fixed seeds (the tools): the same every time");
}

// The host turns the side-chain (the plugin's input) on or off.
void sideChain(Ms20Processor &p, bool on)
{
	auto layout = p.getBusesLayout();
	layout.inputBuses.getReference(0) = on ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
	p.setBusesLayout(layout);
	prepare(p);
}

// One block with a sample that isn't zero on the input.
void tick(Ms20Processor &p)
{
	juce::AudioBuffer<float> block(2, kBlock);
	block.clear();
	block.setSample(1, 9, 0.01f);
	juce::MidiBuffer none;
	p.processBlock(block, none);
}

// SIGNAL IN, the bar's first pill: in a DAW it reports the side-chain (lit once sound comes in and
// its cable is in a jack); in the standalone app it is the switch for your audio input
// (lemus::StandaloneInputUser), the cable from outside following it.
void testSignalIn()
{
	std::printf("SIGNAL IN\n");
	{
		Ms20Processor p;
		prepare(p);
		sideChain(p, true);
		run(p, kBlock * 4);
		const bool silent = !p.inputHeard();
		tick(p);
		const bool heard = p.inputHeard();
		run(p, kBlock * 4);
		const bool held = p.inputHeard();
		sideChain(p, false);
		run(p, kBlock);
		check(silent && heard && held && !p.inputHeard(),
		      "in a DAW: the side-chain on with nothing in it is dim; sound lights it, held through silence, out with the bus");
	}
	auto hostIn = [](const Ms20Processor &p) {
		const auto q = p.patch();
		return q.from[size_t(ms20::Jack::EspSignalIn)] == ms20::kHostInput ? 1 : q.from[size_t(ms20::Jack::ExtSigIn)] == ms20::kHostInput ? 2 : 0;
	};
	auto mouse = [](ms20::HardwareView &v, const juce::String &part) {
		const auto at = v.placeForTests(part);
		const auto now = juce::Time::getCurrentTime();
		const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier,
		                         juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	{
		Ms20Processor d;
		check(!d.standalone(), "in a DAW: no switch");
		std::unique_ptr<juce::AudioProcessorEditor> ed(d.createEditor());
		auto &v = *dynamic_cast<ms20::HardwareView *>(ed->getChildComponent(0));
		const auto before = d.patch();
		mouse(v, "signal in");
		check(d.patch() == before && !d.inputOn(), "and a click on SIGNAL IN changes nothing (the DAW routes it)");
	}
	Ms20Processor d, s;
	bool asked = false, want = false;
	s.connectStandaloneInput([&](bool on) { asked = true, want = on; });
	ms20::Patch session; // a session saved with the cable in
	session.connect(ms20::Jack::EspSignalIn, ms20::kHostInput);
	s.setPatch(session);
	std::unique_ptr<juce::AudioProcessorEditor> ed(s.createEditor());
	auto &v = *dynamic_cast<ms20::HardwareView *>(ed->getChildComponent(0));
	v.timerCallbackForTests();
	check(s.standalone() && hostIn(s) == 0 && !asked, "standalone: SIGNAL IN starts with nothing in the jack (a session's cable pulled, the input left off)");
	for (auto *p : {&d, &s})
		prepare(*p);
	const auto daw = run(d, int(kRate * 0.8), note(60, 0.05, 0.6)), off = run(s, int(kRate * 0.8), note(60, 0.05, 0.6));
	check(daw == off && rmsDb(off, int(0.1 * kRate), int(0.5 * kRate)) > -60, "OFF: sample for sample as in a DAW with the side-chain off");
	mouse(v, "signal in");
	check(asked && want && hostIn(s) == 0, "a click on SIGNAL IN asks the app for its audio input");
	s.standaloneInputChanged(true); // the app opened it (host/StandaloneInput: the bus on with it)
	v.timerCallbackForTests();
	check(hostIn(s) == 1, "once it's in, the cable is in ESP SIGNAL IN");
	asked = false;
	mouse(v, "jack:espin"); // the plug pulled out
	v.timerCallbackForTests();
	check(asked && !want, "pulling the cable out switches it off");
	s.standaloneInputChanged(false);
	v.timerCallbackForTests();
	s.connectStandaloneInput([&](bool on) { asked = true, want = on, s.standaloneInputChanged(on); }); // the app, at once
	asked = false;
	mouse(v, "jack:extsig");
	check(asked && want && hostIn(s) == 2, "a click on an empty EXT SIGNAL IN switches it on, the cable in there");
	mouse(v, "jack:espin");
	check(hostIn(s) == 1 && s.standaloneInputOn(), "and on ESP SIGNAL IN moves it, still on");
	mouse(v, "signal in");
	v.timerCallbackForTests();
	check(!want && !s.standaloneInputOn() && hostIn(s) == 0, "a click on SIGNAL IN pulls it out: OFF, the jack empty");
	s.standaloneInputChanged(true); // Options: an input picked
	v.timerCallbackForTests();
	check(hostIn(s) == 1, "an input picked in Options is ON: the cable in the jack it was last in");
	s.standaloneInputChanged(false); // Options: no input
	v.timerCallbackForTests();
	check(hostIn(s) == 0, "and none picked is OFF");
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	Ms20Processor::fixedSeeds(true); // (renders repeat; testSeeds turns it off for its own)
	const bool panel = argc > 1 && std::strcmp(argv[1], "--panel") == 0;
	if (argc > 1 && std::strcmp(argv[1], "--stuck") == 0) { // tools: the stuck-note checks alone, N random rounds
		testStuckNotes(argc > 2 ? std::atoi(argv[2]) : 200);
		std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
		return g_failures == 0 ? 0 : 1;
	}
	testMidi();
	testBrokenMidi();
	testStuckNotes(15);
	testStress();
	testSession();
	testSessionWarm();
	testSleep();
	testPower();
	testRev2();
	testSeeds();
	testSignalIn();
	if (panel) {
		std::printf("Panel\n");
		Ms20Processor p;
		ms20::Patch cables;
		cables.connect(ms20::Jack::LpfExtCutoff, int(ms20::Jack::MgTriangle));
		cables.connect(ms20::Jack::EspSignalIn, ms20::kHostInput);
		cables.connect(ms20::Jack::TotalExtMod, int(ms20::Jack::Eg1Out));
		p.setPatch(cables);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
		check(ed != nullptr && ed->getWidth() > 0, "the editor opens");
		auto *view = ed != nullptr ? dynamic_cast<ms20::HardwareView *>(ed->getChildComponent(0)) : nullptr;
		check(view != nullptr && view->controlCount() == 36 && view->unmappedControls() == 0, "36 controls, each on its parameter");
		check(view != nullptr && view->jackCount() == 35, "35 jacks");
		if (view != nullptr) {
			// the mouse, as the panel gets it
			auto event = [&](juce::Point<float> at, juce::ModifierKeys mods, juce::Point<float> down) {
				return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure, 0.0f,
				                        0.0f, 0.0f, 0.0f, view, view, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), 1, false);
			};
			auto click = [&](const juce::String &part, juce::ModifierKeys mods = {}) {
				const auto at = view->placeForTests(part);
				view->mouseDown(event(at, mods, at));
				view->mouseUp(event(at, mods, at));
			};
			auto choice = [&](const char *id) { return dynamic_cast<juce::AudioParameterChoice *>(p.params().getParameter(id))->getIndex(); };
			const auto shift = juce::ModifierKeys(juce::ModifierKeys::shiftModifier | juce::ModifierKeys::leftButtonModifier);
			const auto right = juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier);
			click("vco1_scale");
			const int a = choice("vco1_scale");
			click("vco1_scale");
			const int b = choice("vco1_scale");
			click("vco1_scale", shift);
			check(a == 3 && b == 0 && choice("vco1_scale") == 3, "a rotary switch: a click steps it clockwise and wraps, shift-click steps back");
			const auto c = view->placeForTests("vco1_scale"), up = c + juce::Point<float>(-40, -40);
			view->mouseDown(event(c, {}, c));
			view->mouseDrag(event(up, {}, c));
			view->mouseUp(event(up, {}, c));
			check(choice("vco1_scale") == 0, "and a drag round picks a position");
			auto in = [&] {
				const auto q = p.patch();
				return q.from[size_t(ms20::Jack::EspSignalIn)] == ms20::kHostInput ? 1 : q.from[size_t(ms20::Jack::ExtSigIn)] == ms20::kHostInput ? 2 : 0;
			};
			const int i0 = in();
			if (i0 != 0)
				click(i0 == 1 ? "jack:espin" : "jack:extsig"); // pull it out first
			const int iNone = in();
			click("jack:espin");
			const int i1 = in();
			click("jack:extsig");
			const int i2 = in();
			click("jack:extsig");
			check(iNone == 0 && i1 == 1 && i2 == 2 && in() == 0, "the host's audio: a click on ESP or EXT SIGNAL IN plugs it in there (out of the other), a click pulls it");
			click("service");
			click("circuit:2");
			const bool r2 = p.rev2();
			click("circuit:1");
			const bool r1 = !p.rev2();
			view->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
			check(r2 && r1, "SERVICE: CIRCUIT picks REV 2 and REV 1");
			if (i0 != 0)
				click(i0 == 1 ? "jack:espin" : "jack:extsig"); // as it was
			click("switch", right);
			const bool latched = p.manual().momentary && view->statusForTests().startsWith("MOMENTARY SWITCH held");
			view->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
			check(latched && !p.manual().momentary, "the momentary switch: a right-click holds it down, Escape lets go");
		}
		if (view != nullptr && argc > 2) {
			if (argc > 3 && juce::String(argv[3]) == "service") // the snapshot with SERVICE's card open
				view->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), view->placeForTests("service"), {},
				                                 juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, view, view,
				                                 juce::Time::getCurrentTime(), view->placeForTests("service"), juce::Time::getCurrentTime(), 1, false));
			bool clean = false;
			float scale = 1.0f;
			for (int a = 3; a < argc; ++a) {
				clean = clean || juce::String(argv[a]) == "clean"; // no cables (the website's picture)
				if (juce::String(argv[a]) == "x2")
					scale = 2.0f;
			}
			if (clean) {
				p.setPatch(ms20::Patch{});
				view->repaint();
			}
			// "app" / "app-on": the standalone app's view, SIGNAL IN off or on
			Ms20Processor ap;
			std::unique_ptr<juce::AudioProcessorEditor> aed;
			juce::Component *shot = view;
			for (int a = 3; a < argc; ++a)
				if (juce::String(argv[a]).startsWith("app")) {
					ap.connectStandaloneInput([&](bool on) { ap.standaloneInputChanged(on); });
					aed.reset(ap.createEditor());
					auto *av = dynamic_cast<ms20::HardwareView *>(aed->getChildComponent(0));
					if (juce::String(argv[a]) == "app-on")
						av->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), av->placeForTests("signal in"), {},
						                               juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, av, av,
						                               juce::Time::getCurrentTime(), av->placeForTests("signal in"), juce::Time::getCurrentTime(), 1, false));
					av->timerCallbackForTests();
					shot = av;
				}
			const auto img = shot->createComponentSnapshot(shot->getLocalBounds(), true, scale);
			juce::File out(argv[2]);
			out.deleteFile();
			juce::FileOutputStream stream(out);
			juce::PNGImageFormat().writeImageToStream(img, stream);
			std::printf("  wrote %s\n", argv[2]);
		}
	}
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
