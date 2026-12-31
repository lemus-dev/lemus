// Headless test of the Pro-One's processor: MIDI plays it through the firmware, settings at random
// never blow up, long runs stay finite, the session keeps the controls and the sequences, it
// sleeps with exact zeros and wakes sounding the same, POWER, the tail, the standalone app's AUDIO IN,
// SYNC: PATTERN (alone with --patterns), the panel (--panel).
#include "HardwareView.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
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

// in: what the host sends AUDIO IN's bus, sample by sample (silence when empty)
std::vector<float> run(ProOneProcessor &p, int samples, const Events &events = {}, const std::function<float(int)> &in = {})
{
	std::vector<float> out(size_t(samples), 0.0f);
	juce::MidiBuffer midi;
	for (int at = 0; at < samples; at += kBlock) {
		const int len = std::min(kBlock, samples - at);
		juce::AudioBuffer<float> block(2, len);
		block.clear();
		if (in)
			for (int i = 0; i < len; ++i)
				for (int ch = 0; ch < 2; ++ch)
					block.setSample(ch, i, in(at + i));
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

void prepare(ProOneProcessor &p)
{
	p.setRateAndBufferSizeDetails(kRate, kBlock);
	p.prepareToPlay(kRate, kBlock);
}

void set(ProOneProcessor &p, const char *id, float plain)
{
	auto *param = p.params().getParameter(id);
	param->setValueNotifyingHost(param->convertTo0to1(plain));
}

Events note(int n, double on, double off)
{
	return {{int(on * kRate), juce::MidiMessage::noteOn(1, n, juce::uint8(100))}, {int(off * kRate), juce::MidiMessage::noteOff(1, n)}};
}

// The Lemus level for a monophonic instrument (RULES.md): a note of the default sound, C4 at
// velocity 100, at about -18 dBFS RMS over its first second.
void testLevel()
{
	std::printf("Level\n");
	ProOneProcessor p;
	prepare(p);
	run(p, int(kRate * 0.5));
	const auto out = run(p, int(kRate * 1.6), note(60, 0.05, 1.5));
	const double got = rmsDb(out, int(0.05 * kRate), int(1.05 * kRate));
	float peak = 0;
	for (float v : out)
		peak = std::max(peak, std::fabs(v));
	std::printf("        (the default sound, C4: %.2f dBFS RMS over its first second, peaks %.1f dBFS)\n", got, 20 * std::log10(peak));
	check(std::fabs(got + 18) < 1, "the default sound's note sits at the Lemus level, -18 dBFS RMS");
}

void testMidi()
{
	std::printf("MIDI\n");
	ProOneProcessor p;
	prepare(p);
	const auto out = run(p, int(kRate * 1.5), note(48, 0.1, 0.8));
	check(rmsDb(out, int(0.2 * kRate), int(0.7 * kRate)) > -40, "a note sounds");
	check(rmsDb(out, 0, int(0.09 * kRate)) < -100, "silence before it");
	check(rmsDb(out, int(1.4 * kRate), int(1.5 * kRate)) < -60, "and after its release");
	check(finite(out), "finite and in range");

	// the firmware's NORMAL mode: a second, higher key held over the first doesn't change the pitch
	ProOneProcessor a, b;
	prepare(a);
	prepare(b);
	Events ev = note(48, 0.05, 1.0);
	for (auto &e : note(55, 0.3, 0.6))
		ev.push_back(e);
	const auto both = run(a, int(kRate * 0.8), ev);
	const auto low = run(b, int(kRate * 0.8), note(48, 0.05, 1.0));
	double diff = 0;
	for (int i = int(0.4 * kRate); i < int(0.55 * kRate); ++i)
		diff = std::max(diff, double(std::fabs(both[size_t(i)] - low[size_t(i)])));
	check(diff < 1e-6, "NORMAL: a higher key held over a lower one changes nothing (low-note priority)");
}

void testSources()
{
	std::printf("OSC B, noise, AUDIO IN\n");
	{
		ProOneProcessor p;
		prepare(p);
		set(p, "mix_a", 0);
		set(p, "mix_b", 10);
		set(p, "oscb_saw", 1);
		const auto out = run(p, int(kRate * 0.6), note(48, 0.05, 0.55));
		check(rmsDb(out, int(0.2 * kRate), int(0.5 * kRate)) > -25, "OSC B alone, saw on, MIX OSC B up: it sounds");
	}
	// a host that turns the side-chain bus on with nothing routed to it (Logic, GarageBand)
	ProOneProcessor p;
	auto layout = p.getBusesLayout();
	layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
	check(p.setBusesLayout(layout), "the side-chain bus can be turned on");
	prepare(p);
	set(p, "mix_a", 0);
	set(p, "mix_noise", 10);
	run(p, int(kRate * 1.0)); // settled after the knobs (the mixer is DC-coupled: C143 passes the step)
	auto out = run(p, int(kRate * 0.6), note(48, 0.05, 0.55));
	check(!p.audioInPlugged() && rmsDb(out, int(0.2 * kRate), int(0.5 * kRate)) > -25,
	      "the side-chain bus on with nothing coming in: no cable in AUDIO IN, the noise sounds");
	// sound comes in: the DAW's cable is in, and stays in through silence
	run(p, kBlock, {}, [](int i) { return i == 7 ? 0.001f : 0.0f; });
	run(p, int(kRate * 1.0));
	out = run(p, int(kRate * 0.6), note(48, 0.05, 0.55));
	{
		// what is left is the CEM3320's control feedthrough (the filter envelope moving pin 12), as
		// with nothing in the mixer and no cable
		ProOneProcessor r;
		prepare(r);
		set(r, "mix_a", 0);
		run(r, int(kRate * 1.0)); // settled after the knob (the mixer is DC-coupled), as p is
		const auto ref = run(r, int(kRate * 0.6), note(48, 0.05, 0.55));
		const double got = rmsDb(out, int(0.2 * kRate), int(0.5 * kRate)), want = rmsDb(ref, int(0.2 * kRate), int(0.5 * kRate));
		std::printf("        (plugged, silent %.1f dB, nothing in the mixer %.1f dB)\n", got, want);
		check(p.audioInPlugged() && got < -60 && std::fabs(got - want) < 1,
		      "sound on the side-chain puts the cable in: the noise is cut off, through silence after it (the filter's own feedthrough)");
	}
	juce::MemoryBlock state;
	p.getStateInformation(state);
	ProOneProcessor q;
	q.setStateInformation(state.getData(), int(state.getSize()));
	check(!q.audioInPlugged(), "a session doesn't hold the cable: the DAW's routing does");
	// the host turns the bus off: the cable comes out, the noise is back
	p.releaseResources();
	layout.inputBuses.getReference(0) = juce::AudioChannelSet::disabled();
	p.setBusesLayout(layout);
	prepare(p);
	run(p, int(kRate * 1.0));
	out = run(p, int(kRate * 0.6), note(48, 0.05, 0.55));
	check(!p.audioInPlugged() && rmsDb(out, int(0.2 * kRate), int(0.5 * kRate)) > -25, "the side-chain bus off: the cable is out, the noise is back");
	{
		// the host's input NaN or infinite for 50 ms: silence there, never the circuit's state
		ProOneProcessor m;
		auto mLayout = m.getBusesLayout();
		mLayout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
		m.setBusesLayout(mLayout);
		prepare(m);
		set(m, "mix_a", 0);
		set(m, "mix_noise", 10);
		set(m, "cutoff", 10);
		const auto sine = [](int i) { return 0.3f * float(std::sin(2 * 3.14159265358979 * 220 * i / kRate)); };
		run(m, int(kRate * 1.0), {}, sine);
		const auto clean = run(m, int(kRate * 0.6), note(48, 0.05, 0.55), sine);
		const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
		                     -std::numeric_limits<float>::infinity()};
		const auto spoilt = run(m, int(kRate * 0.6), note(48, 0.05, 0.55), [&](int i) {
			return i >= int(0.15 * kRate) && i < int(0.2 * kRate) ? bad[i % 3] : sine(i);
		});
		const double want = rmsDb(clean, int(0.3 * kRate), int(0.5 * kRate)), got = rmsDb(spoilt, int(0.3 * kRate), int(0.5 * kRate));
		std::printf("        (AUDIO IN after 50 ms of NaN and infinities %.1f dB, clean %.1f dB)\n", got, want);
		check(finite(spoilt) && want > -40 && std::fabs(got - want) < 1, "NaN or infinite samples at AUDIO IN are silence: the machine plays on after them");
	}
}

// The standalone app's switch (lemus::StandaloneInputUser): OFF is the jack empty, the sound as in a
// DAW with the side-chain off; ON is the app's audio input in AUDIO IN, which cuts the noise off.
void testStandalone()
{
	std::printf("The standalone app's AUDIO IN\n");
	ProOneProcessor d; // a DAW's
	check(!d.standalone(), "in a DAW: no switch");
	bool asked = false, want = false;
	ProOneProcessor s;
	s.connectStandaloneInput([&](bool v) { asked = true, want = v; });
	check(s.standalone() && !s.audioInPlugged(), "standalone: AUDIO IN starts with nothing in it");
	for (auto *p : {&d, &s}) {
		prepare(*p);
		set(*p, "mix_a", 0); // the noise alone in the mixer
		set(*p, "mix_noise", 10);
		run(*p, int(kRate * 1.0)); // settled after the knob (the mixer is DC-coupled)
	}
	const auto daw = run(d, int(kRate * 0.6), note(48, 0.05, 0.55)), off = run(s, int(kRate * 0.6), note(48, 0.05, 0.55));
	check(daw == off && rmsDb(off, int(0.2 * kRate), int(0.5 * kRate)) > -25,
	      "OFF: the noise sounds, sample for sample as in a DAW with the side-chain off");
	s.setStandaloneInput(true);
	check(asked && want, "the switch asks the app for its audio input");
	// what the app does then: the bus on, the switch on (host/StandaloneInput)
	s.releaseResources();
	auto layout = s.getBusesLayout();
	layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
	s.setBusesLayout(layout);
	prepare(s);
	s.standaloneInputChanged(true);
	check(s.audioInPlugged(), "and shows the cable once it's in");
	run(s, int(kRate * 1.0));
	auto on = run(s, int(kRate * 0.6), note(48, 0.05, 0.55));
	std::printf("        (ON, nothing coming in %.1f dB, OFF %.1f dB)\n", rmsDb(on, int(0.2 * kRate), int(0.5 * kRate)), rmsDb(off, int(0.2 * kRate), int(0.5 * kRate)));
	check(rmsDb(on, int(0.2 * kRate), int(0.5 * kRate)) < -60, "ON: the plug cuts the noise off, before any sound comes in");
	const auto sine = [](int i) { return 0.3f * float(std::sin(2 * 3.14159265358979 * 220 * i / kRate)); };
	on = run(s, int(kRate * 0.6), note(48, 0.05, 0.55), sine);
	check(rmsDb(on, int(0.2 * kRate), int(0.5 * kRate)) > -40, "and the input plays through the filter");
	asked = false;
	s.setStandaloneInput(false);
	check(asked && !want, "the switch again asks the app to close it");
	s.standaloneInputChanged(false);
	s.releaseResources();
	layout.inputBuses.getReference(0) = juce::AudioChannelSet::disabled();
	s.setBusesLayout(layout);
	prepare(s);
	run(s, int(kRate * 1.0));
	on = run(s, int(kRate * 0.6), note(48, 0.05, 0.55));
	check(!s.audioInPlugged() && rmsDb(on, int(0.2 * kRate), int(0.5 * kRate)) > -25, "OFF again: the jack empty, the noise back");
	{
		// the bar's AUDIO IN and the rear's jack are the switch; in a DAW they report only
		ProOneProcessor a;
		int asks = 0;
		a.connectStandaloneInput([&](bool v) { ++asks, a.standaloneInputChanged(v); });
		std::unique_ptr<juce::AudioProcessorEditor> ed(a.createEditor());
		auto &v = static_cast<ProOneEditor *>(ed.get())->viewForTests();
		auto click = [&](juce::Point<float> at) {
			const auto now = juce::Time::getCurrentTime();
			const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &v, &v,
			                         now, at, now, 1, false);
			v.mouseDown(e);
			v.mouseUp(e);
		};
		const juce::Point<float> pill(lemus::panel::Bar::kLeft + 8, float(proone::HardwareView::kPanelHeight + proone::HardwareView::kBarHeight / 2));
		click(pill);
		const bool in = a.audioInPlugged();
		click(pill);
		check(asks == 2 && in && !a.audioInPlugged(), "standalone: a click on AUDIO IN in the bar plugs your audio input in, another pulls it out");
		v.showRear(true);
		v.createComponentSnapshot(v.getLocalBounds()); // painted once: the rear's jacks placed
		click(v.audioInJackForTests());
		const bool rearIn = a.audioInPlugged();
		click(v.audioInJackForTests());
		check(asks == 4 && rearIn && !a.audioInPlugged(), "and so does a click on the rear's AUDIO IN jack");
		ProOneProcessor q;
		std::unique_ptr<juce::AudioProcessorEditor> qe(q.createEditor());
		auto &qv = static_cast<ProOneEditor *>(qe.get())->viewForTests();
		const auto now = juce::Time::getCurrentTime();
		const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), pill, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &qv, &qv,
		                         now, pill, now, 1, false);
		qv.mouseDown(e);
		qv.mouseUp(e);
		check(!q.audioInPlugged() && !q.standalone(), "in a DAW a click on AUDIO IN changes nothing (the DAW routes it)");
	}
}

void testStress()
{
	std::printf("Random settings\n");
	std::mt19937 rng(1);
	std::uniform_real_distribution<float> u(0, 1);
	bool ok = true;
	for (int trial = 0; trial < 24 && ok; ++trial) {
		ProOneProcessor p;
		prepare(p);
		for (auto *param : p.getParameters())
			param->setValueNotifyingHost(u(rng));
		Events ev;
		for (int k = 0; k < 6; ++k) {
			const int n = 36 + int(u(rng) * 37);
			const double on = u(rng) * 1.5;
			for (auto &e : note(n, on, on + 0.05 + u(rng)))
				ev.push_back(e);
		}
		ev.push_back({int(0.5 * kRate), juce::MidiMessage::pitchWheel(1, int(u(rng) * 16383))});
		ev.push_back({int(0.7 * kRate), juce::MidiMessage::controllerEvent(1, 1, int(u(rng) * 127))});
		ok = finite(run(p, int(kRate * 2.5), ev));
	}
	check(ok, "24 random patches with notes, bends and the mod wheel stay finite");

	ProOneProcessor p;
	prepare(p);
	set(p, "resonance", 10);
	set(p, "drone", 1);
	set(p, "mix_a", 10);
	set(p, "mix_b", 10);
	set(p, "oscb_saw", 1);
	set(p, "mix_noise", 10);
	set(p, "cutoff", 10);
	set(p, "volume", 10);
	const auto loud = run(p, int(kRate * 20));
	check(finite(loud), "20 s of everything at 10, DRONE on, stays finite");
}

void testSession()
{
	std::printf("Session\n");
	ProOneProcessor a;
	prepare(a);
	set(a, "cutoff", 3.25f);
	set(a, "seq", 0);
	a.machineForTests().firmware().setSequence(0, {0, 7, 12});
	run(a, kBlock);
	juce::MemoryBlock state;
	a.getStateInformation(state);
	ProOneProcessor b;
	prepare(b);
	b.setStateInformation(state.getData(), int(state.getSize()));
	run(b, kBlock);
	check(std::fabs(b.params().getParameter("cutoff")->convertFrom0to1(b.params().getParameter("cutoff")->getValue()) - 3.25f) < 1e-3f,
	      "the controls come back");
	check(b.machineForTests().firmware().sequence(0) == std::vector<uint8_t>({0, 7, 12}), "and SEQ 1 as it was");
	check(b.modelVersion() == ProOneProcessor::kModelVersion, "with the model version");
	{
		auto *tune = b.params().getParameter("tune");
		const auto at = [&](float plain) { return tune->getText(tune->convertTo0to1(plain), 16); };
		check(at(5) == "0.00" && at(7.5f) == "+2.50" && at(0) == "-5.00" && at(5.03f) == "+0.03", "MASTER TUNE reads as printed, 5..0..5 about the centre, to two decimals");
		check(std::fabs(tune->convertFrom0to1(tune->getValueForText("-2.50")) - 2.5f) < 1e-4f, "and parses as it reads");
		auto *cut = b.params().getParameter("cutoff");
		check(cut->getText(cut->convertTo0to1(3.25f), 16) == "3.25", "a 0-10 knob reads to two decimals");
		// every readout, typed back, is where it read (RULES.md)
		juce::String bad;
		for (auto *q : b.getParameters())
			for (float x : {0.0f, 0.137f, 0.5f, 0.731f, 1.0f}) {
				const auto t = q->getText(x, 32);
				if (q->getText(q->getValueForText(t), 32) != t && bad.isEmpty())
					bad = q->getName(64) + " " + t + " -> " + q->getText(q->getValueForText(t), 32);
			}
		if (bad.isNotEmpty())
			std::printf("        (%s)\n", bad.toRawUTF8());
		check(bad.isEmpty(), "every readout types back to itself");
	}

	// the wheels where they were left
	a.setWheels(0.25, 0.6);
	a.getStateInformation(state);
	ProOneProcessor w;
	prepare(w);
	w.setStateInformation(state.getData(), int(state.getSize()));
	check(std::fabs(w.wheels().mod - 0.6) < 1e-9 && std::fabs(w.wheels().pitch - 0.25) < 1e-9, "the wheels come back where they were");

	// A session with DRONE and the mixer moved loads settled at its settings, as a new instance
	// with those settings is: no thump from the old operating point (the mixer is DC-coupled).
	ProOneProcessor d;
	prepare(d);
	set(d, "drone", 1);
	set(d, "mix_a", 10);
	set(d, "mix_b", 10);
	set(d, "oscb_saw", 1);
	set(d, "cutoff", 2);
	set(d, "amp_s", 10);
	run(d, int(kRate * 0.5));
	d.getStateInformation(state);
	ProOneProcessor into; // at the defaults, running (no drift: it would walk for the half second)
	prepare(into);
	into.machineForTests().setDrift(false);
	run(into, int(kRate * 0.5));
	into.setStateInformation(state.getData(), int(state.getSize()));
	const auto loaded = run(into, int(kRate * 0.5));
	ProOneProcessor fresh;
	fresh.setStateInformation(state.getData(), int(state.getSize()));
	prepare(fresh);
	fresh.machineForTests().setDrift(false);
	const auto ref = run(fresh, int(kRate * 0.5));
	double diff = 0;
	for (size_t k = 0; k < loaded.size(); ++k)
		diff = std::max(diff, double(std::fabs(loaded[k] - ref[k])));
	// (the same within rounding, -138 dB: a state the voice's reset leaves in a last bit)
	check(diff < 1e-5, "a session loads settled at its settings, as a new instance with them starts");
}

// Recording from the panel (owner's manual 2-10): RECORD, the bank, the keys.
void testRecording()
{
	std::printf("Recording\n");
	using Notes = std::vector<uint8_t>;
	const auto turn = [](ProOneProcessor &p, const char *id, float to) {
		set(p, id, to);
		run(p, int(kRate * 0.1));
	};
	const auto press = [](ProOneProcessor &p, int key) { run(p, int(kRate * 0.12), note(36 + key, 0.01, 0.06)); };
	const auto open = [](ProOneProcessor &from, ProOneProcessor &to) { // no block has run in it yet
		juce::MemoryBlock state;
		from.getStateInformation(state);
		prepare(to);
		to.setStateInformation(state.getData(), int(state.getSize()));
	};
	const auto reopen = [&open](ProOneProcessor &from, ProOneProcessor &to) {
		open(from, to);
		run(to, int(kRate * 0.1));
	};

	ProOneProcessor p;
	prepare(p);
	const auto &seq = p.machineForTests().firmware();
	p.machineForTests().firmware().setSequence(0, {0, 7, 12});
	turn(p, "seq", 0); // SEQ 1 plays
	turn(p, "seq", 1);
	turn(p, "record", 1);
	turn(p, "seq", 2);
	press(p, 5);
	press(p, 9);
	check(seq.sequence(1) == Notes({5, 9}) && seq.sequence(0) == Notes({0, 7, 12}), "SEQ 2 recorded after SEQ 1 has played goes into SEQ 2");

	ProOneProcessor q;
	reopen(p, q);
	const auto &again = q.machineForTests().firmware();
	check(again.sequence(1) == Notes({5, 9}) && again.sequence(0) == Notes({0, 7, 12}), "a project saved while recording opens with both sequences");
	press(q, 12);
	check(again.sequence(1) == Notes({5, 9}), "with the recording over");
	turn(q, "seq", 1);
	turn(q, "seq", 2);
	press(q, 4);
	check(again.sequence(1) == Notes({4}), "until the bank is chosen anew, which starts a new one");

	ProOneProcessor ended; // the recording's end, saved before its half second is up
	{
		ProOneProcessor going;
		reopen(p, going);
		set(going, "record", 0);
		run(going, kBlock);
		reopen(going, ended);
	}
	press(ended, 12);
	check(ended.machineForTests().firmware().sequence(1) == Notes({5, 9}), "one saved as RECORD goes off opens with the recording over");

	ProOneProcessor r, s;
	prepare(r);
	r.machineForTests().firmware().setSequence(0, {0, 7, 12});
	turn(r, "seq", 0);
	turn(r, "record", 1); // with the bank chosen already: no recording
	press(r, 5);
	reopen(r, s);
	press(s, 5);
	check(r.machineForTests().firmware().sequence(0) == Notes({0, 7, 12}) && s.machineForTests().firmware().sequence(0) == Notes({0, 7, 12}),
	      "RECORD put on after the bank records nothing, nor does it when that project opens");

	// switches moved while the DAW runs no blocks: before a save, and after one has opened
	const auto memory = [](ProOneProcessor &x, int bank) { return x.machineForTests().firmware().sequence(bank); };
	ProOneProcessor off, toTwo, start, late[2];
	reopen(p, off); // recording SEQ 2
	set(off, "seq", 1);
	reopen(off, late[0]);
	turn(late[0], "record", 0);
	turn(late[0], "record", 1);
	press(late[0], 5);
	check(memory(late[0], 0) == Notes({0, 7, 12}) && memory(late[0], 1) == Notes({5, 9}), "the bank off just before the save: nothing is recorded any more");
	open(p, toTwo);
	set(toTwo, "seq", 0); // SEQ 1 with RECORD on: a new sequence there
	run(toTwo, int(kRate * 0.1));
	press(toTwo, 3);
	check(memory(toTwo, 0) == Notes({3}) && memory(toTwo, 1) == Notes({5, 9}), "the other bank chosen before the first block starts a new one there");
	reopen(off, late[1]); // RECORD on, the bank off
	open(late[1], start);
	set(start, "seq", 2);
	run(start, int(kRate * 0.1));
	press(start, 3);
	check(memory(start, 1) == Notes({3}) && memory(start, 0) == Notes({0, 7, 12}), "and so does a bank chosen then with RECORD on");
}

void testSleep()
{
	std::printf("Sleep\n");
	ProOneProcessor p;
	prepare(p);
	auto out = run(p, int(kRate * 3), note(48, 0.05, 0.4));
	check(p.asleep(), "asleep once the note has died away");
	bool zeros = true;
	for (int i = int(2.5 * kRate); i < int(3 * kRate); ++i)
		zeros = zeros && out[size_t(i)] == 0.0f;
	check(zeros, "with exact zeros");
	const auto again = run(p, int(kRate * 1), note(48, 0.05, 0.4));
	ProOneProcessor fresh;
	prepare(fresh);
	run(fresh, int(kRate * 3), note(48, 0.05, 0.4));
	const auto ref = run(fresh, int(kRate * 1), note(48, 0.05, 0.4));
	double diff = 0;
	for (size_t i = 0; i < again.size(); ++i)
		diff = std::max(diff, double(std::fabs(again[i] - ref[i])));
	check(!p.asleep() || rmsDb(again, int(0.1 * kRate), int(0.3 * kRate)) > -40, "a key wakes it");
	check(diff == 0, "and it sounds the same after sleeping");

	// The filter envelope goes on releasing behind the closed VCA, asleep or not: the next note's
	// filter starts from the release's tail (sleeping used to reset it to 0, 2026-11-25).
	{
		auto setup = [](ProOneProcessor &x) {
			prepare(x);
			set(x, "cutoff", 2);
			set(x, "filt_env", 10);
			set(x, "filt_a", 6);
			set(x, "filt_s", 10);
			set(x, "filt_r", 10);
			set(x, "amp_r", 0);
			set(x, "amp_s", 10);
		};
		// the filter envelope one block into the second note (a 1 s gap after the first)
		auto second = [](ProOneProcessor &x) {
			run(x, kBlock, note(48, 0.0, 0.2));
			return x.machineForTests().voice().probe().filtEnv;
		};
		ProOneProcessor a, b, c;
		setup(a);
		setup(b);
		setup(c);
		run(a, int(1.5 * kRate), note(48, 0.05, 0.5));
		const bool slept = a.asleep();
		const double ea = second(a);
		// b: kept awake through the gap by a control nothing hears (VOLUME, the VCA shut)
		run(b, int(0.6 * kRate), note(48, 0.05, 0.5));
		for (int k = 0; k < 90; ++k) {
			set(b, "volume", k % 2 ? 9.99f : 10.0f);
			run(b, int(0.01 * kRate));
		}
		set(b, "volume", 10);
		const bool awake = !b.asleep();
		const double eb = second(b);
		run(c, int(1.5 * kRate));
		const double ec = second(c);
		std::printf("        (filter envelope: after a sleep %.5f V, kept awake %.5f V, no note before %.5f V)\n", ea, eb, ec);
		check(slept && awake && std::fabs(ea - eb) < 1e-6 * eb && eb > 4 && ec < 0.1,
		      "a note after a sleep starts its filter from the last one's release, as one with no sleep does");
	}

	// No thump at a note after a pause: the filter and C143 rest with the oscillators' average in
	// (a rest at 0 V gave every note after a sleep a 0.28 FS step under 40 Hz, 2026-11-25).
	{
		auto setup = [](ProOneProcessor &x) {
			prepare(x);
			set(x, "cutoff", 0);
			set(x, "filt_env", 10);
			set(x, "filt_d", 2.5);
			set(x, "filt_s", 0);
			set(x, "amp_s", 10);
		};
		// the second note's part under about 40 Hz: two one-pole low-passes, the peak over 0.3 s
		auto thump = [](const std::vector<float> &x) {
			const double a = 1 - std::exp(-2 * 3.14159265358979 * 40 / kRate);
			double y1 = 0, y2 = 0, pk = 0;
			for (size_t i = 0; i < size_t(0.3 * kRate) && i < x.size(); ++i) {
				y1 += a * (x[i] - y1);
				y2 += a * (y1 - y2);
				pk = std::max(pk, std::fabs(y2));
			}
			return pk;
		};
		ProOneProcessor a, b;
		setup(a);
		setup(b);
		run(a, int(1.5 * kRate), note(48, 0.05, 0.5));
		const bool slept = a.asleep();
		const double ta = thump(run(a, int(0.4 * kRate), note(48, 0.0, 0.3)));
		run(b, int(0.6 * kRate), note(48, 0.05, 0.5));
		for (int k = 0; k < 90; ++k) {
			set(b, "volume", k % 2 ? 9.99f : 10.0f);
			run(b, int(0.01 * kRate));
		}
		set(b, "volume", 10);
		const double tb = thump(run(b, int(0.4 * kRate), note(48, 0.0, 0.3)));
		std::printf("        (under 40 Hz: after a sleep %.3f, kept awake %.3f)\n", ta, tb);
		check(slept && ta < 1.5 * tb + 0.005, "a note after a sleep starts without a thump, as one with no sleep does");
	}

	// the tail: endless to the host (the sequencer runs with no notes in), and RELEASE at 10 dies
	// within kReleaseTailSeconds
	ProOneProcessor t;
	prepare(t);
	check(std::isinf(t.getTailLengthSeconds()), "the tail is endless (its own sequencer and arpeggiator)");
	set(t, "amp_r", 10);
	set(t, "amp_s", 10);
	const auto tail = run(t, int(kRate * (0.6 + ProOneProcessor::kReleaseTailSeconds)), note(48, 0.05, 0.5));
	const int end = int(tail.size());
	check(rmsDb(tail, end - int(0.1 * kRate), end) < -120 || t.asleep(), "RELEASE 10 has died away within 110 s");
}

// Each instance its own unit: its noise and drift from its own streams; fixedSeeds (the tools) the
// same streams in every instance.
void testSeeds()
{
	std::printf("Seeds\n");
	auto take = [](bool fixed) {
		ProOneProcessor::fixedSeeds(fixed);
		ProOneProcessor a, b;
		ProOneProcessor::fixedSeeds(true);
		std::vector<float> out[2];
		int i = 0;
		for (auto *p : {&a, &b}) {
			prepare(*p);
			set(*p, "mix_noise", 5);
			out[i++] = run(*p, int(kRate * 0.5), note(48, 0.05, 0.4));
		}
		double diff = 0;
		for (size_t k = 0; k < out[0].size(); ++k)
			diff = std::max(diff, double(std::fabs(out[0][k] - out[1][k])));
		return diff;
	};
	check(take(false) > 1e-3, "two instances, two units: their noise differs");
	check(take(true) == 0, "fixedSeeds (the tools): two instances alike, sample for sample");
}

void testPower()
{
	std::printf("Power\n");
	ProOneProcessor p;
	prepare(p);
	p.machineForTests().firmware().setSequence(0, {3, 4});
	p.setPowered(false);
	auto out = run(p, int(kRate * 0.5), note(48, 0.05, 0.4));
	bool zeros = true;
	for (float v : out)
		zeros = zeros && v == 0.0f;
	check(zeros, "off: silent");
	p.setPowered(true);
	out = run(p, int(kRate * 0.5), note(48, 0.05, 0.4));
	check(rmsDb(out, int(0.1 * kRate), int(0.35 * kRate)) > -40, "on again: it plays");
	check(p.machineForTests().firmware().sequence(0).size() == 20, "and power-off lost the sequence: SEQ 1 is the scale again");
	// a key held on the panel through POWER: down when the firmware starts (RULES.md, a warm unit)
	p.setPowered(false);
	run(p, int(kRate * 0.1));
	p.setKey(12, true);
	run(p, int(kRate * 0.1));
	p.setPowered(true);
	out = run(p, int(kRate * 0.3));
	check(p.machineForTests().board().gate() && rmsDb(out, int(0.1 * kRate), int(0.3 * kRate)) > -40,
	      "a key held through power-on plays when the firmware starts");
	p.setKey(12, false);
	run(p, int(kRate * 0.1));
	check(!p.machineForTests().board().gate(), "and lets go when released");
}

// SYNC: the DAW's clock in GATE/CLK IN.
struct Transport : juce::AudioPlayHead {
	bool playing = false;
	double bpm = 120, ppq = 0;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo i;
		i.setIsPlaying(playing);
		i.setBpm(bpm);
		i.setPpqPosition(ppq);
		i.setTimeSignature(TimeSignature{4, 4});
		return i;
	}
};

struct Synced {
	ProOneProcessor p;
	Transport head;
	juce::MidiBuffer midi; // the next block's
	struct Note {
		double line; // when, in 16ths of the DAW's from where it started
		int dac;
	};
	std::vector<Note> notes; // each GATE's rise and each new note under one
	std::vector<double> offs; // and its falls
	double at = 0;            // samples since the DAW started
	bool gate = false;
	explicit Synced(int arp = 1, bool sync = true) // (off)
	{
		p.setPlayHead(&head);
		p.setRateAndBufferSizeDetails(kRate, 48);
		p.prepareToPlay(kRate, 48);
		set(p, "arp", float(arp));
		set(p, "sync", sync);
		go(0.1);
	}
	~Synced() { p.setPlayHead(nullptr); }
	double line() const { return at / kRate * head.bpm / 60 * 4; }
	void go(double seconds) // in blocks of 1 ms
	{
		juce::AudioBuffer<float> b(2, 48);
		const int from = p.machineForTests().board().dacWrites();
		int writes = from;
		for (int i = 0; i < juce::roundToInt(seconds * 1000); ++i) {
			b.clear();
			p.processBlock(b, midi);
			midi.clear();
			const auto &board = p.machineForTests().board();
			if (board.gate() && (!gate || board.dacWrites() != writes))
				notes.push_back({line(), board.dac()});
			else if (gate && !board.gate())
				offs.push_back(line());
			gate = board.gate();
			writes = board.dacWrites();
			if (head.playing) {
				head.ppq += 0.001 * head.bpm / 60;
				at += 48;
			}
		}
	}
	void play(double seconds)
	{
		head.playing = true;
		at = 0;
		notes.clear();
		offs.clear();
		go(seconds);
	}
	void keys(std::initializer_list<int> down, std::initializer_list<int> up = {})
	{
		for (const int n : up)
			midi.addEvent(juce::MidiMessage::noteOff(1, n), 0);
		for (const int n : down)
			midi.addEvent(juce::MidiMessage::noteOn(1, n, juce::uint8(100)), 0);
	}
	std::vector<int> played() const // as MIDI notes
	{
		std::vector<int> v;
		for (const auto &n : notes)
			v.push_back(n.dac - 13 + 36);
		return v;
	}
	void sequence(std::vector<uint8_t> keys)
	{
		p.machineForTests().firmware().setSequence(0, keys);
		set(p, "seq", 0);
		go(0.1);
	}
};

void testSync()
{
	std::printf("SYNC\n");
	const double lineMs = 125, late = ProOneProcessor::kClockSeconds * 1000 / lineMs; // a 16th at 120
	{
		Synced s;
		s.sequence({0, 4, 7, 12});
		const int before = int(s.notes.size());
		s.go(1.0);
		check(before == 1 && int(s.notes.size()) == 1 && !s.gate, "the DAW stopped: nothing steps the sequence (its first note comes as it is switched on)");
		s.play(2.0);
		const auto v = s.played();
		check(v.size() == 16 && std::vector<int>(v.begin(), v.begin() + 5) == std::vector<int>{40, 43, 48, 36, 40},
		      "Play: a step every 16th, on from its second note, as an outside clock does on the unit");
		double most = 0, least = 1e9, half = 0;
		for (size_t i = 0; i < s.notes.size(); ++i)
			most = std::max(most, s.notes[i].line - double(i)), least = std::min(least, s.notes[i].line - double(i));
		for (size_t i = 0; i < s.offs.size(); ++i)
			half = std::max(half, std::abs(s.offs[i] - double(i) - 0.5 - late));
		const double told = ProOneProcessor::kLatencySeconds * 1000;
		std::printf("        (%.1f to %.1f ms after its line as the DAW hears it)\n", least * lineMs - told, most * lineMs - told);
		check((least - late) * lineMs > -1.1 && (most - late) * lineMs < 2.1, "each on its line, to a millisecond");
		check(half * lineMs < 2.1, "GATE goes off half a step later");
		s.head.playing = false;
		s.go(1.0);
		const size_t n = s.notes.size();
		check(!s.gate, "Stop: silent");
		s.head.ppq = 0;
		s.play(0.3);
		check(n == 16 && s.played().front() == 40, "Play again: it goes on from the step it stopped at");
	}
	{
		// GarageBand tells a place far off in the first block after Play, 3 ms, and the real one in the next (tests/daws/garageband-selected.txt)
		bool one = true;
		for (const double off : {134.7478515625, 134.76, 134.9, 48.255}) {
			Synced s;
			s.sequence({0, 4, 7, 12});
			s.head.ppq = off;
			s.play(0.003);
			s.head.ppq = -0.016;
			s.go(0.45);
			const auto v = s.played();
			one = one && v.size() == 4 && v[0] == 40;
		}
		check(one, "Play in GarageBand, a place far off in its first block: no step for that one");
	}
	{
		// a chord drawn on the grid, wherever the key scan is: the unit has the line's clock before the keys, so its first note
		// isn't stepped off at once
		bool once = true, all = true, none = true;
		for (int lead = 0; lead < 10; ++lead) {
			Synced s(0); // UP
			s.go(lead / 1000.0 + 0.0005);
			s.play(0.5);
			none = none && s.notes.empty();
			s.keys({48, 52, 55});
			s.go(0.75);
			const auto v = s.played();
			all = all && v.size() == 6 && std::vector<int>(v.begin(), v.begin() + 5) == std::vector<int>{48, 52, 55, 48, 52};
			for (size_t i = 1; i < v.size(); ++i)
				once = once && std::abs(s.notes[i].line - 4 - double(i) - late) * lineMs < 1.1;
		}
		check(none, "the arpeggiator with no key held: nothing");
		check(all, "an arpeggio from a chord on a grid line: its notes in order");
		check(once, "and from the second on each on its line");
	}
	{
		// chords shorter than the step: let go before the next one, as GATE is up and as it is down
		bool all = true;
		for (const int ms : {50, 62, 112}) {
			Synced s(0);
			s.head.playing = true;
			for (int k = 0; k < 8; ++k) {
				s.keys({48, 52, 55});
				s.go(ms / 1000.0);
				s.keys({}, {48, 52, 55});
				s.go((lineMs - ms) / 1000);
			}
			all = all && s.played() == std::vector<int>(8, 48);
		}
		check(all, "a short chord on each line: each from its first note");
	}
	{
		// one that comes with the clock low: the unit's first note is over at once, as only the LFO starts over with it
		Synced s(0);
		s.play(lineMs * 1.84 / 1000);
		s.keys({48, 52, 55});
		s.go(0.2);
		const auto v = s.played();
		check(v.size() == 3 && v == std::vector<int>{48, 52, 55} && !s.offs.empty() && s.offs[0] - s.notes[0].line < 0.025 && std::abs(s.notes[1].line - 2 - late) * lineMs < 1.1,
		      "a chord 20 ms before a line: its first note cut short, its second on the line");
	}
	{
		// #270: with the LFO's clock too, wherever in a step the last chord was let go
		bool once = true;
		for (int k = 0; k < 10; ++k) {
			Synced s(0, false);
			s.keys({48, 52, 55});
			s.go(1.0 + k * 0.05);
			s.keys({}, {48, 52, 55});
			s.go(0.05);
			s.notes.clear();
			s.keys({48, 52, 55});
			s.go(0.015);
			once = once && s.played() == std::vector<int>{48};
		}
		check(once, "SYNC off: the next chord starts at once, wherever in a step the last one was let go");
	}
	{
		Synced s(0);
		s.keys({48, 52, 55});
		s.play(0.5);
		s.keys({50, 53, 57}, {48, 52, 55});
		s.go(0.5);
		const auto v = s.played();
		check(v.size() == 8 && std::vector<int>(v.begin(), v.begin() + 4) == std::vector<int>{48, 52, 55, 48}, "a chord right at Play: from its first note");
		const auto isNew = [](int n) { return n == 50 || n == 53 || n == 57; };
		check(v.size() == 8 && v[4] == 52 && std::all_of(v.begin() + 5, v.end(), isNew), "a chord changed on a grid line: that step is still the old one's, as the clock is there before the keys");
	}
	{
		Synced s;
		s.sequence({12, 14, 16, 17});
		s.play(0.5); // steps 2 3 4 1
		s.keys({48 + 5}); // C1 and a fourth: transposes
		s.go(0.2);
		const auto v = s.played();
		check(v.size() == 6 && v[3] == 48 && v[4] == 50 && v[5] == 52 + 5, "a transposition on a grid line: from the next step on");
	}
	{
		// each of Sync Clock's steps, and at a DAW's tempo change
		const double perBeat[] = {1, 2, 3, 4, 6, 8};
		bool ok = true;
		for (int c = 0; c < 6; ++c) {
			Synced s;
			set(s.p, "sync_clock", float(c));
			s.sequence({0, 4, 7, 12});
			s.play(4.0); // 8 beats
			ok = ok && int(s.notes.size()) == int(8 * perBeat[c]);
		}
		check(ok, "Sync Clock: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32");
	}
	{
		// REPEAT gates the envelopes from the clock itself
		Synced s;
		set(s.p, "repeat", 1);
		s.keys({48});
		s.head.playing = false;
		s.go(0.3);
		const auto level = [&] { return s.p.machineForTests().voice().probe().ampEnv; };
		const double idle = level();
		double top = 0, low = 1e9;
		s.head.playing = true;
		for (int i = 0; i < 500; ++i) {
			s.go(0.001);
			top = std::max(top, level());
			if (i > 250)
				low = std::min(low, level());
		}
		check(top > 2 && idle < 0.05 * top && low < 0.7 * top, "REPEAT: the DAW's clock gates the envelopes, and nothing while it is stopped");
	}
	{
		// SYNC off: the transport changes nothing, sample for sample
		const auto take = [](bool playing) {
			ProOneProcessor p;
			Transport h;
			h.playing = playing;
			p.setPlayHead(&h);
			prepare(p);
			set(p, "seq", 0);
			auto x = run(p, int(kRate * 1.5));
			p.setPlayHead(nullptr);
			return x;
		};
		const auto a = take(true), b = take(false);
		check(a == b && rmsDb(a, 0, int(a.size())) > -60, "SYNC off: the LFO steps it, and the DAW's transport changes nothing");
	}
	{
		// the sequence of a session with SYNC on, and one saved before there was any
		ProOneProcessor a;
		check(!a.synced(), "a new instance has SYNC off");
		set(a, "sync", 1);
		set(a, "sync_clock", 1);
		juce::MemoryBlock state;
		a.getStateInformation(state);
		ProOneProcessor b;
		b.setStateInformation(state.getData(), int(state.getSize()));
		check(b.synced() && b.params().getRawParameterValue("sync_clock")->load() == 1.0f, "a session keeps SYNC and its step");
		auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
		for (const char *id : {"sync", "sync_clock"})
			xml->removeChildElement(xml->getChildByAttribute("id", id), true);
		juce::AudioProcessor::copyXmlToBinary(*xml, state);
		b.setStateInformation(state.getData(), int(state.getSize()));
		check(!b.synced(), "one from before SYNC has it off");
	}
	{
		// the bar's pill
		ProOneProcessor a;
		std::unique_ptr<juce::AudioProcessorEditor> ed(a.createEditor());
		auto &v = static_cast<ProOneEditor *>(ed.get())->viewForTests();
		const juce::Point<float> button(lemus::panel::Bar::kLeft + lemus::panel::inputPillWidth("AUDIO IN") + lemus::panel::Bar::kGap + 80,
		                                float(proone::HardwareView::kPanelHeight + proone::HardwareView::kBarHeight / 2)); // after AUDIO IN's
		lemus::test::syncListChecks(a, v, button, {"OFF", "HOST 1/32", "HOST 1/16T", "HOST 1/16", "HOST 1/8T", "HOST 1/8", "HOST 1/4", "PATTERN"}, check);
		set(a, "sync_clock", 0);
		check(lemus::test::pickSync(v, button, "PATTERN") && a.params().getRawParameterValue("sync_clock")->load() == 3.0f, "PATTERN starts at a step a sixteenth");
	}
}

// ---------------------------------------------------------------------------------------------- SYNC: PATTERN
using lemus::test::PatternLab;
using lemus::test::PatternStep;
using Bank = std::vector<uint8_t>;

lemus::test::PatternUnit patternUnit(Bank one = {0, 7, 3, 12, 5, 9, 1}, Bank two = {24, 30, 27, 35, 22, 33, 20, 28, 31, 25, 36})
{
	auto owned = std::make_unique<ProOneProcessor>();
	auto *p = owned.get();
	set(*p, "patterns", 1);
	auto &firmware = p->machineForTests().firmware();
	firmware.setSequence(0, one);
	firmware.setSequence(1, two);
	p->setRateAndBufferSizeDetails(PatternLab::kRate, 512);
	p->prepareToPlay(PatternLab::kRate, 512);
	lemus::test::PatternUnit unit;
	unit.tunes = {{one.begin(), one.end()}, {two.begin(), two.end()}};
	unit.p = std::move(owned);
	unit.group = 2;
	unit.early = 0.0035, unit.behind = 0.0025;
	unit.cut = 0.0075;
	unit.whole = true;
	unit.runs = [p] { return p->display().gate || p->display().pattern >= 0; };
	unit.steps = [p, gate = false, was = -1](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		const auto &board = p->machineForTests().board();
		if (board.gate() && (!gate || board.dac() != was))
			tell(n, board.dac() - 13);
		gate = board.gate();
		was = board.dac();
	};
	return unit;
}

void testPatterns()
{
	std::printf("SYNC: PATTERN\n");
	const auto make = [] { return patternUnit(); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), make, check);
	lemus::test::patternChecks(make, check);
	constexpr double step = PatternLab::kStep;
	const auto unit = [](PatternLab &lab) -> ProOneProcessor & { return static_cast<ProOneProcessor &>(*lab.unit.p); };
	const auto stored = [&](PatternLab &lab) {
		const auto &f = unit(lab).machineForTests().firmware();
		return std::vector<Bank>{f.sequence(0), f.sequence(1)};
	};
	const auto plays = [&](PatternLab &lab, int k) { // a note plays its sequence, on time from its first step
		std::vector<PatternStep> want;
		lab.plays(want, k, 0.1, 13);
		return lab.same(lab.run({{0.1, 24 + k, true}, {0.1 + 12.5 * step, 24 + k, false}}, 2.0), want) && !lab.unit.runs();
	};
	{
		// Whatever the panel's switches are at, a session saved with them there too, and back to them: no bank is lost.
		bool ok = true;
		for (int seq = 0; seq < 3; ++seq)
			for (const float record : {0.0f, 1.0f})
				for (int arp = 0; arp < 3; ++arp) {
					PatternLab lab(make()), opened(make());
					const auto was = stored(lab);
					set(unit(lab), "seq", float(seq)), set(unit(lab), "record", record), set(unit(lab), "arp", float(arp));
					ok = ok && lab.run({}, 0.3).empty() && plays(lab, 0);
					juce::MemoryBlock saved;
					lab.unit.p->getStateInformation(saved);
					opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
					ok = ok && plays(opened, 1) && plays(lab, 1);
					for (auto *l : {&lab, &opened})
						for (const float patterns : {0.0f, 1.0f, 0.0f}) {
							set(unit(*l), "patterns", patterns);
							l->run({}, 0.1);
							ok = ok && stored(*l) == was;
						}
				}
		check(ok, "PATTERN with the bank, RECORD and the arpeggiator at every setting, a session saved so, and out of it again: notes play, and no sequence is lost");
	}
	{
		PatternLab lab(make()), opened(make());
		lab.run({{0.1, 25, true}}, 0.6);
		juce::MemoryBlock saved;
		lab.unit.p->getStateInformation(saved);
		opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
		check(lab.unit.runs() && opened.run({}, 1.0).empty() && !opened.unit.runs() && plays(opened, 0), "a session saved as a note plays opens silent");
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing.
		PatternLab lab(make());
		auto &p = unit(lab);
		for (const bool host : {true, false}) {
			lab.run({{0.0, 24, true}}, 0.45);
			set(p, "sync", host);
			set(p, "patterns", 0);
			lab.run({}, 0.1);
			const bool stopped = lab.run({}, 1.0).empty() && !p.display().gate;
			set(p, "seq", 0);
			const auto own = lab.run({}, 1.2);
			check(stopped && int(own.size()) >= (host ? 9 : 2), host ? "SYNC from PATTERN to HOST under a held key stops the sequence, and the bank switch runs it from the DAW"
			                                                         : "and to OFF, where it runs from the LFO");
			set(p, "patterns", 1);
			lab.run({}, 0.1);
			check(lab.run({}, 0.5).empty() && !lab.unit.runs() && plays(lab, 1), "back on PATTERN it stops, and the next note plays");
			set(p, "seq", 1);
		}
	}
	{
		// To HOST as the DAW plays, in blocks of any length, RECORD on or off: the bank stays, and with RECORD on no step plays.
		struct Playing : juce::AudioPlayHead {
			PositionInfo i;
			juce::Optional<PositionInfo> getPosition() const override { return i; }
		} head;
		bool ok = true;
		for (const int block : {64, 480, 1024, 4096})
			for (int k = 0; k < 12; ++k) {
				auto made = make();
				auto &p = static_cast<ProOneProcessor &>(*made.p);
				p.setRateAndBufferSizeDetails(PatternLab::kRate, block);
				p.prepareToPlay(PatternLab::kRate, block);
				p.setPlayHead(&head);
				set(p, "seq", 0), set(p, "record", 1);
				const auto was = p.machineForTests().firmware().sequence(0);
				juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), block);
				int gates = 0;
				for (int at = 0; at < int(1.5 * PatternLab::kRate); at += block) {
					if (at >= 24000 + 500 * k && at < 24000 + 500 * k + block)
						set(p, "sync", 1), set(p, "patterns", 0);
					head.i.setIsPlaying(true);
					head.i.setBpm(PatternLab::kBpm);
					head.i.setPpqPosition(at / PatternLab::kRate * PatternLab::kBpm / 60);
					juce::MidiBuffer m;
					p.processBlock(buf, m);
					gates += p.machineForTests().board().gate() ? 1 : 0;
				}
				const bool kept = p.machineForTests().firmware().sequence(0) == was;
				if (gates > 0 || !kept)
					std::printf("      blocks of %d, %d: gate up at %d, the bank kept %d\n", block, k, gates, kept);
				ok = ok && gates == 0 && kept;
				p.setPlayHead(nullptr);
			}
		check(ok, "SYNC from PATTERN to HOST with RECORD on, the DAW playing: no step, and the bank stays");
	}
	{
		// Notes as long as the sequences, back to back, over both: one goes straight on into the next, every step on the clock.
		PatternLab lab(make());
		std::vector<PatternStep> want;
		std::vector<lemus::test::PatternNote> notes;
		double t = 0.1;
		for (const int k : {0, 1, 1, 0, 0, 1}) {
			const int steps = int(lab.unit.tunes[size_t(k)].size());
			lab.plays(want, k, t, steps);
			notes.push_back({t, 24 + k, true}), notes.push_back({t + steps * step, 24 + k, false});
			t += steps * step;
		}
		check(lab.same(lab.run(notes, t + 0.4), want, true), "notes as long as the sequences, back to back");
	}
	{
		const uint8_t rest = proone::Firmware::kRest;
		PatternLab lab(patternUnit({0, rest, 7, rest, rest, 12}, {}));
		std::vector<PatternStep> want;
		for (const int k : {0, 2, 5, 6, 8, 11})
			want.push_back({0.1 + k * step, std::vector<int>{0, 0, 7, 0, 0, 12}[size_t(k % 6)]});
		check(lab.same(lab.run({{0.1, 24, true}, {0.1 + 11.5 * step, 24, false}}, 1.8), want), "rests");
		check(lab.run({{0.1, 25, true}, {0.7, 25, false}}, 1.0).empty() && !lab.unit.runs(), "a bank with nothing in it is silent");
		want.clear();
		for (const int k : {0, 2})
			want.push_back({0.1 + (k + 5) * step, k == 0 ? 0 : 7});
		check(lab.same(lab.run({{0.1, 25, true}, {0.1 + 5 * step, 24, true}, {0.1 + 5.2 * step, 25, false}, {0.1 + 8.5 * step, 24, false}}, 1.4), want), "and the other bank plays from under it");
	}
	{
		// Sync Clock: each step, and another under a note: on from that one's next line.
		bool ok = true;
		for (int c = 0; c < 6; ++c) {
			PatternLab lab(make());
			set(unit(lab), "sync_clock", float(c));
			const double each = 60 / PatternLab::kBpm / std::array<double, 6>{1, 2, 3, 4, 6, 8}[size_t(c)];
			std::vector<PatternStep> want;
			for (int k = 0; k < 9; ++k)
				want.push_back({0.1 + k * each, lab.unit.tunes[0][size_t(k % 7)]});
			ok = ok && lab.same(lab.run({{0.1, 24, true}, {0.1 + 8.6 * each, 24, false}}, 0.4 + 9 * each), want);
		}
		check(ok, "Sync Clock sets the steps, 1/4 to 1/32");
		PatternLab lab(make());
		std::vector<PatternStep> want, came = lab.run({{0.1, 24, true}}, 0.1 + 4.5 * step);
		set(unit(lab), "sync_clock", 1); // 1/8
		for (auto s : lab.run({{9.0 * step, 24, false}}, 1.5))
			came.push_back({s.t + 0.1 + 4.5 * step, s.note});
		lab.plays(want, 0, 0.1, 5);
		for (int k = 5; k < 9; ++k)
			want.push_back({0.1 + (k - 2) * 2 * step, lab.unit.tunes[0][size_t(k % 7)]});
		check(lab.same(came, want), "and changed under a note it goes on from the next line");
	}
	{
		// The keyboard, and POWER.
		PatternLab lab(make());
		auto &p = unit(lab);
		const auto keys = [&] {
			const auto down = p.display().keys;
			return std::count(down.begin(), down.end(), true);
		};
		set(p, "patterns", 0);
		lab.run({{0.0, 60, true}}, 0.2);
		const bool held = p.display().gate && keys() == 1;
		set(p, "patterns", 1);
		lab.run({}, 0.1);
		const bool gone = !p.display().gate && keys() == 0;
		lab.run({{0.1, 60, true}}, 0.3);
		check(held && gone && keys() == 0 && !p.display().gate && lab.run({{0.0, 60, false}}, 0.2).empty(), "no note presses a key, and one held as PATTERN goes on is let go");
		lab.run({{0.0, 24, true}}, 0.45);
		p.setPowered(false);
		lab.run({}, 0.3);
		p.setPowered(true);
		const bool silent = lab.run({{0.3, 24, false}}, 1.0).empty() && !lab.unit.runs();
		const auto scale = lab.run({{0.1, 24, true}, {0.1 + 4.5 * step, 24, false}}, 1.0); // (it lost the sequences: SEQ 1 has its scale)
		check(silent && scale.size() == 5 && scale[0].note == 5 && scale[4].note == 9, "POWER off and on under a note: silent until the next one");
	}
	{
		// With no tempo from outside it runs at the LFO's.
		auto made = make();
		auto &p = static_cast<ProOneProcessor &>(*made.p);
		bool ok = true;
		for (const float knob : {6.5f, 8.0f}) {
			set(p, "lfo_freq", knob);
			juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), 32);
			std::vector<double> at;
			for (int k = 0; k < int(3 * kRate) / 32; ++k) {
				juce::MidiBuffer m;
				if (k == 100 || k == 4000)
					m.addEvent(k == 100 ? juce::MidiMessage::noteOn(1, 24, uint8_t(100)) : juce::MidiMessage::noteOff(1, 24), 0);
				p.processBlock(buf, m);
				made.steps(32, m, [&](int s, int) { at.push_back((k * 32 + s) / kRate); });
			}
			const double hz = p.machineForTests().voice().probe().lfoHz, came = at.size() > 1 ? double(at.size() - 1) / (at.back() - at.front()) : 0;
			ok = ok && at.size() > 5 && std::abs(came / hz - 1) < 0.02;
			std::printf("      FREQUENCY %.0f: %zu steps, %.2f a second (the LFO's %.2f)\n", knob, at.size(), came, hz);
		}
		check(ok, "with no tempo from a DAW it runs at the LFO's");
	}
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const bool panel = argc > 1 && std::strcmp(argv[1], "--panel") == 0;
	ProOneProcessor::fixedSeeds(true); // renders compared sample for sample (testSeeds checks both)
	if (argc > 1 && std::strcmp(argv[1], "--patterns") == 0) {
		testPatterns();
		std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
		return g_failures == 0 ? 0 : 1;
	}
	testLevel();
	testMidi();
	testSources();
	testStandalone();
	testStress();
	testSession();
	testRecording();
	testSleep();
	testSeeds();
	testPower();
	testSync();
	testPatterns();
	if (panel) {
		std::printf("Panel\n");
		ProOneProcessor p;
		std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
		check(ed != nullptr && ed->getWidth() > 0, "the editor opens");
		// --panel --snapshot DIR: the panel, a knob's and a switch's tooltips, the key list
		if (argc > 3 && std::strcmp(argv[2], "--snapshot") == 0 && ed != nullptr) {
			auto &v = static_cast<ProOneEditor *>(ed.get())->viewForTests();
			const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]));
			dir.createDirectory();
			auto shot = [&](const char *name) {
				juce::PNGImageFormat png;
				juce::FileOutputStream out(dir.getChildFile(name));
				out.setPosition(0);
				out.truncate();
				png.writeImageToStream(v.createComponentSnapshot(v.getLocalBounds()), out);
			};
			shot("panel.png");
			v.hoverForTests("cutoff");
			shot("tip-cutoff.png");
			v.hoverForTests("route_lfo");
			shot("tip-route-lfo.png");
			v.hoverForTests("");
			v.showHelpForTests(true);
			shot("keys.png");
			v.showHelpForTests(false);
			v.showRear(true);
			shot("rear.png");
			// SYNC: its clock's cable in GATE/CLK IN
			set(p, "sync", 1);
			v.timerCallbackForTests();
			shot("rear-sync.png");
			v.showRear(false);
			shot("panel-sync.png");
			set(p, "patterns", 1);
			set(p, "sync_clock", 4);
			run(p, kBlock * 4, {{0, juce::MidiMessage::noteOn(1, 24, juce::uint8(100))}});
			v.timerCallbackForTests();
			shot("panel-pattern.png");
			set(p, "patterns", 0);
			v.showRear(true);
			set(p, "sync", 0);
			// the DAW's side-chain playing in: its cable in AUDIO IN
			p.releaseResources();
			auto layout = p.getBusesLayout();
			layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
			p.setBusesLayout(layout);
			prepare(p);
			run(p, kBlock, {}, [](int i) { return i == 7 ? 0.001f : 0.0f; });
			v.timerCallbackForTests();
			shot("rear-cable.png");
			// the standalone app: AUDIO IN OFF on the bar, then ON with your audio input's cable in
			ProOneProcessor a;
			a.connectStandaloneInput([](bool) {});
			std::unique_ptr<juce::AudioProcessorEditor> aed(a.createEditor());
			auto &av = static_cast<ProOneEditor *>(aed.get())->viewForTests();
			auto appShot = [&](const char *name) {
				juce::PNGImageFormat png;
				juce::FileOutputStream out(dir.getChildFile(name));
				out.setPosition(0);
				out.truncate();
				png.writeImageToStream(av.createComponentSnapshot(av.getLocalBounds()), out);
			};
			appShot("app-off.png");
			a.standaloneInputChanged(true);
			av.timerCallbackForTests();
			appShot("app-on.png");
			av.showRear(true);
			appShot("app-rear-on.png");
			a.standaloneInputChanged(false);
			av.timerCallbackForTests();
			appShot("app-rear-off.png");
			std::printf("  snapshots in %s\n", dir.getFullPathName().toRawUTF8());
		}
	}
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
