// Headless test of the Pro-One's processor: MIDI plays it through the firmware, settings at random
// never blow up, long runs stay finite, the session keeps the controls and the sequences, it
// sleeps with exact zeros and wakes sounding the same, POWER, the tail, the standalone app's AUDIO IN,
// the panel (--panel).
#include "HardwareView.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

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

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const bool panel = argc > 1 && std::strcmp(argv[1], "--panel") == 0;
	ProOneProcessor::fixedSeeds(true); // renders compared sample for sample (testSeeds checks both)
	testLevel();
	testMidi();
	testSources();
	testStandalone();
	testStress();
	testSession();
	testSleep();
	testSeeds();
	testPower();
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
