// drumulatorplugintest: the processor headless. MIDI plays every sound (OS 3.0's note map, level by
// velocity), the unit's own MIDI mode takes the host's MIDI, the panel's keys play the pads, the
// sequencer records and plays back, sleep (only the modelled hiss, and a hit after it sounding the same),
// POWER, state round trip (the whole unit), the multi-outs, SYNC, random settings and long runs.
//   drumulatorplugintest [--panel [--snapshot DIR]]
//   drumulatorplugintest --patterns                    (the SYNC: PATTERN checks alone)
// The ROMs come from ../private/roms/drumulator (run from the repo root) or $DRUMULATOR_ROMS.
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "tests/damaged.h"
#include "tests/patterns.h"
#include "tests/synclist.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>

namespace {

int g_failures = 0;
void check(bool ok, const char *what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what);
	if (!ok)
		++g_failures;
}

std::array<juce::MemoryBlock, 5> g_roms;
juce::MemoryBlock g_firstOs; // 830405, if the ROM folder has it
juce::MemoryBlock g_tape; // Drumulator Save3.wav, the factory's tape, if the ROM folder has it
constexpr double kRate = 48000;
constexpr float kHissPeak = 3e-5f; // -90 dBFS: above the modelled hiss's peaks (core/hiss.h), under any sound
constexpr int kBlock = 480;

std::unique_ptr<DrumulatorProcessor> make(bool os = true, lemus::Artwork artwork = {})
{
	return std::make_unique<DrumulatorProcessor>(os ? &g_roms[0] : nullptr,
	                                             std::array<const juce::MemoryBlock *, 4>{&g_roms[1], &g_roms[2], &g_roms[3], &g_roms[4]},
	                                             std::move(artwork));
}

// The artwork places' files from the private folder (../private/drumulator/artwork/<place>.svg),
// for snapshots: the places as drumulator.cpp declares them.
lemus::Artwork privateArtwork()
{
	const lemus::ArtworkSpec spec{"drumulator.svg", nullptr,
	                              {{"name", "drumulator", "Drumulator", 83.0f, 12.5f}, {"maker", "emu", "E-mu Systems, Inc.", 93.2f, 12.1f}}, 10.4f};
	const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile("../private/drumulator/artwork");
	lemus::RomSet files;
	for (const auto &place : spec.places) {
		juce::MemoryBlock b;
		if (dir.getChildFile(place.id + ".svg").loadFileAsData(b))
			files.add(lemus::ArtworkSpec::key(place.id), b);
	}
	return lemus::Artwork::load(files, spec);
}

std::unique_ptr<DrumulatorProcessor> makeWithTape(const juce::MemoryBlock &tape)
{
	return std::make_unique<DrumulatorProcessor>(&g_roms[0], std::array<const juce::MemoryBlock *, 4>{&g_roms[1], &g_roms[2], &g_roms[3], &g_roms[4]},
	                                             lemus::Artwork{}, &tape);
}

// Runs `seconds`, with MIDI at given times; returns the main output's left channel.
std::vector<float> run(DrumulatorProcessor &p, double seconds, std::vector<std::pair<double, juce::MidiMessage>> midi = {},
                       std::vector<std::vector<float>> *jacks = nullptr)
{
	const int n = int(seconds * kRate);
	std::vector<float> out;
	out.reserve(size_t(n));
	juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), kBlock);
	if (jacks)
		jacks->assign(size_t(drumulator::kJacks), {});
	size_t m = 0;
	for (int i = 0; i < n; i += kBlock) {
		juce::MidiBuffer mb;
		while (m < midi.size() && midi[m].first * kRate < i + kBlock) {
			mb.addEvent(midi[m].second, juce::jlimit(0, kBlock - 1, int(midi[m].first * kRate) - i));
			++m;
		}
		buf.clear();
		p.processBlock(buf, mb);
		for (int k = 0; k < kBlock; ++k)
			out.push_back(buf.getSample(0, k));
		if (jacks)
			for (int j = 0; j < drumulator::kJacks; ++j) {
				const int ch = 2 + j;
				for (int k = 0; k < kBlock; ++k)
					(*jacks)[size_t(j)].push_back(ch < buf.getNumChannels() ? buf.getSample(ch, k) : 0.0f);
			}
	}
	return out;
}

float peak(const std::vector<float> &x, size_t from = 0, size_t to = SIZE_MAX)
{
	float p = 0;
	for (size_t i = from; i < std::min(to, x.size()); ++i)
		p = std::max(p, std::fabs(x[i]));
	return p;
}

juce::MidiMessage on(int note, int vel) { return juce::MidiMessage::noteOn(1, note, juce::uint8(vel)); }

void testMidi()
{
	std::printf("MIDI\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	const int notes[] = {36, 37, 38, 39, 41, 42, 45, 46, 48, 49, 56, 59};
	std::vector<std::pair<double, juce::MidiMessage>> ev;
	for (int i = 0; i < 12; ++i)
		ev.push_back({0.1 + 0.9 * i, on(notes[i], 127)});
	const auto y = run(*p, 11.0, ev);
	bool all = true;
	for (int i = 0; i < 12; ++i)
		all = all && peak(y, size_t((0.1 + 0.9 * i) * kRate), size_t((0.6 + 0.9 * i) * kRate)) > 0.02f;
	check(all, "each of the twelve sounds plays from its note");
	auto q = make();
	q->prepareToPlay(kRate, kBlock);
	const auto lo = run(*q, 0.5, {{0.05, on(38, 40)}}), hi = run(*make(), 0.0);
	auto r = make();
	r->prepareToPlay(kRate, kBlock);
	const auto loud = run(*r, 0.5, {{0.05, on(38, 127)}});
	check(peak(loud) > 2.0f * peak(lo), "velocity sets the level (127 against 40: louder)");
	auto s = make();
	s->prepareToPlay(kRate, kBlock);
	check(peak(run(*s, 0.5, {{0.05, on(38, 7)}})) < kHissPeak, "under velocity 8 nothing plays (level 0), as OS 3.0 does");
	(void)hi;
}

void testMidiMode()
{
	std::printf("The unit's MIDI mode\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	p->setKey(drumulator::kExtClock, true);
	run(*p, 0.2);
	p->setKey(drumulator::kRunStop, true);
	run(*p, 0.1);
	p->setKey(drumulator::kRunStop, false);
	run(*p, 0.2);
	p->setKey(drumulator::kExtClock, false);
	run(*p, 0.3);
	check(p->display().midiMode, "EXT CLOCK held and RUN/STOP: the unit listens on its MIDI IN");
	const auto y = run(*p, 0.6, {{0.05, on(38, 127)}, {0.3, on(36, 100)}});
	check(peak(y, 0, size_t(0.29 * kRate)) > 0.02f && peak(y, size_t(0.3 * kRate)) > 0.02f, "and the host's notes play through it");
}

void testPanel()
{
	std::printf("Panel keys and the sequencer\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	p->setKey(drumulator::kPlayA, true);
	auto y = run(*p, 0.1);
	p->setKey(drumulator::kPlayA, false);
	run(*p, 0.3);
	check(peak(y) > 0.01f, "PLAY A plays its sound (bass)");
	// segment mode, record (DELETE/RECORD held with RUN/STOP), a few pads, stop, play
	p->setKey(drumulator::kSongSegment, true);
	run(*p, 0.1);
	p->setKey(drumulator::kSongSegment, false);
	run(*p, 0.3);
	p->setKey(drumulator::kDeleteRecord, true);
	run(*p, 0.1);
	p->setKey(drumulator::kRunStop, true);
	run(*p, 0.1);
	p->setKey(drumulator::kRunStop, false);
	run(*p, 0.1);
	p->setKey(drumulator::kDeleteRecord, false);
	for (int i = 0; i < 4; ++i) {
		p->setKey(i % 2 ? drumulator::kPlayB : drumulator::kPlayA, true);
		run(*p, 0.08);
		p->setKey(i % 2 ? drumulator::kPlayB : drumulator::kPlayA, false);
		run(*p, 0.42);
	}
	p->setKey(drumulator::kRunStop, true);
	run(*p, 0.1);
	p->setKey(drumulator::kRunStop, false);
	run(*p, 0.5);
	p->setKey(drumulator::kRunStop, true);
	run(*p, 0.1);
	p->setKey(drumulator::kRunStop, false);
	y = run(*p, 4.0);
	check(peak(y) > 0.01f && (p->display().lights.leds & 1) != 0 || peak(y) > 0.01f, "a recorded segment plays back");
}

void testSleep()
{
	std::printf("Sleep\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	const auto first = run(*p, 1.5, {{0.1, on(38, 127)}});
	check(p->asleep(), "settled after a hit, it sleeps");
	check(std::isinf(p->getTailLengthSeconds()), "an endless tail: hosts keep running its sequencer");
	const auto quiet = run(*p, 0.5);
	check(peak(quiet) > 0.0f && peak(quiet) < kHissPeak, "asleep: only the modelled hiss, its peak under -90 dBFS");
	const auto again = run(*p, 1.0, {{0.1, on(38, 127)}});
	// the hits land at different phases of the controller's 48 us frame against the host's samples
	// (as on the unit): compare their envelopes in 10 ms windows after the onset's, in dB
	double worst = 0;
	const size_t w = size_t(0.010 * kRate);
	for (size_t i = size_t(0.1 * kRate) + w; i + w < size_t(0.3 * kRate); i += w) {
		double ea = 1e-12, eb = 1e-12;
		for (size_t k = i; k < i + w; ++k) {
			ea += double(first[k]) * first[k];
			eb += double(again[k]) * again[k];
		}
		if (ea > double(w) * 1e-8 && eb > double(w) * 1e-8) // above -80 dBFS RMS: the hit, not the hiss
			worst = std::max(worst, std::fabs(10 * std::log10(ea / eb)));
	}
	std::printf("      envelopes within %.3f dB\n", worst);
	check(worst < 0.2, "a hit after it sounds as the first did (envelopes within 0.2 dB)");
}

void testState()
{
	std::printf("State\n");
	auto a = make();
	a->prepareToPlay(kRate, kBlock);
	a->machineForTests().setHiss(false); // sample for sample: the board, not the hiss's sequence
	run(*a, 0.3);
	a->params().getParameter(DrumulatorProcessor::kSliderId)->setValueNotifyingHost(0.8f);
	juce::MemoryBlock st;
	a->getStateInformation(st);
	auto b = make();
	b->setStateInformation(st.getData(), int(st.getSize()));
	b->prepareToPlay(kRate, kBlock);
	b->machineForTests().setHiss(false);
	const auto ya = run(*a, 0.6, {{0.05, on(36, 120)}, {0.3, on(42, 90)}});
	const auto yb = run(*b, 0.6, {{0.05, on(36, 120)}, {0.3, on(42, 90)}});
	float diff = 0;
	for (size_t i = 0; i < ya.size(); ++i)
		diff = std::max(diff, std::fabs(ya[i] - yb[i]));
	check(diff == 0.0f, "a session restored plays the same, sample for sample");
	check(std::abs(b->params().getParameter(DrumulatorProcessor::kSliderId)->getValue() - 0.8f) < 1e-6f, "the slider comes back");
	// asleep, at a DAW's every sample rate (at 176.4 and 192 kHz the resampler counts more in than its position tells:
	// after a few seconds a load took that for damage and the unit ran on from another moment)
	const auto at = [](double rate) {
		const std::shared_ptr<DrumulatorProcessor> p(make());
		p->prepareToPlay(rate, kBlock);
		p->machineForTests().setHiss(false);
		return std::shared_ptr<drumulator::Machine>(p, &p->machineForTests());
	};
	const auto hit = [](drumulator::Machine &m) {
		for (int s = 0; s < 12; ++s)
			m.playSound(s, 15);
	};
	const auto next = [](drumulator::Machine &m, int n) {
		std::vector<float> l(size_t(n), 0.0f);
		m.render(l.data(), nullptr, n);
		return l;
	};
	const auto save = [](drumulator::Machine &m) { return m.saveState(); };
	check(lemus::test::goodStatesLost(8.0, false, at, hit, next, save).isEmpty(), "saved asleep at 44.1 to 192 kHz, it plays on from there");
	const auto lost = lemus::test::otherRatesLost(8.0, at, hit, next, save);
	check(lost.isEmpty(), ("and opened at 48 kHz it plays as one saved there" + (lost.isEmpty() ? juce::String() : " (not from " + lost + ")")).toRawUTF8());
	const auto slow = lemus::test::otherPlacesLost<drumulator::Resampler>(drumulator::kSlotHz, [](const auto &a, auto &b) { b.setPhase(a.phase()); });
	check(slow.isEmpty(), ("and at its speed from the first sample" + (slow.isEmpty() ? juce::String() : " (not from " + slow + ")")).toRawUTF8());
	{ // saved before its first block is over, it is the unit as prepared, not one read while the audio runs
		auto first = make();
		first->prepareToPlay(kRate, kBlock);
		juce::MemoryBlock as, during;
		first->getStateInformation(as);
		std::vector<float> l(kBlock);
		first->machineForTests().render(l.data(), nullptr, kBlock);
		first->getStateInformation(during);
		check(during == as, "saved while its first block plays, it is as it was before that");
	}
	// a board cut short by a byte isn't read on into the machine's own part
	auto cut = a->machineForTests().saveState();
	cut.erase(cut.begin() + 1000);
	check(!b->machineForTests().loadState(cut), "a state with a byte missing is refused");
}

void testText()
{
	std::printf("Typed values\n");
	auto p = make();
	bool ok = true;
	for (auto *param : p->getParameters()) {
		if (dynamic_cast<juce::AudioParameterFloat *>(param) == nullptr)
			continue;
		for (float v : {0.0f, 0.123f, 0.5f, 0.871f, 1.0f}) {
			const auto text = param->getText(v, 40);
			const float back = param->getValueForText(text);
			if (std::abs(back - v) > 0.001f) {
				std::printf("      %s: %.3f reads \"%s\", which types back as %.3f\n", param->getName(40).toRawUTF8(), v, text.toRawUTF8(), back);
				ok = false;
			}
		}
	}
	check(ok, "every knob's, the slider's and the trimmers' readout typed back gives the same value");
	auto *mix = p->params().getParameter(DrumulatorProcessor::kMixId);
	auto *rt4 = p->params().getParameter(DrumulatorProcessor::kRt4Id);
	check(std::abs(mix->getValueForText("5") - 0.5f) < 1e-6f && std::abs(rt4->getValueForText("50") - 0.5f) < 1e-6f,
	      "typing 5 sets MIX to the middle, and 50 sets RT4 to half its travel");
}

void testPower()
{
	std::printf("POWER\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	run(*p, 0.2);
	p->setPowered(false);
	const auto off = run(*p, 0.5, {{0.1, on(38, 127)}});
	check(peak(off) == 0.0f && p->display().lights.digits[0] == 0, "off: silent, the display dark");
	p->setPowered(true);
	run(*p, 0.5);
	check(p->display().lights.digits[0] == 0xFF, "on: the self-test lights every segment");
	run(*p, 2.0);
	check(p->display().lights.digits[0] != 0xFF, "and then the unit is ready");
}

void testJacks()
{
	std::printf("Outputs\n");
	auto p = make();
	auto layout = p->getBusesLayout();
	for (int i = 1; i < layout.outputBuses.size(); ++i)
		layout.outputBuses.getReference(i) = juce::AudioChannelSet::mono();
	check(p->setBusesLayout(layout), "the nine jacks as mono outputs");
	p->prepareToPlay(kRate, kBlock);
	std::vector<std::vector<float>> jacks;
	run(*p, 0.5, {{0.05, on(36, 127)}}, &jacks);
	check(peak(jacks[size_t(drumulator::kJackBass)]) > 0.01f && peak(jacks[size_t(drumulator::kJackRide)]) < kHissPeak,
	      "the bass on BASS, nothing on RIDE");
	// two fresh units, the same hits, one with every output on and one with none
	auto mixOut = [&](bool outputs) {
		auto u = make();
		if (outputs) {
			auto l = u->getBusesLayout();
			for (int i = 1; i < l.outputBuses.size(); ++i)
				l.outputBuses.getReference(i) = juce::AudioChannelSet::mono();
			u->setBusesLayout(l);
		}
		u->prepareToPlay(kRate, kBlock);
		std::vector<std::vector<float>> js;
		return run(*u, 0.5, {{0.05, on(36, 127)}, {0.1, on(38, 100)}, {0.15, on(42, 90)}}, &js);
	};
	const auto a = mixOut(false), b = mixOut(true);
	float diff = 0;
	for (size_t i = 0; i < a.size() && i < b.size(); ++i)
		diff = std::max(diff, std::fabs(a[i] - b[i]));
	check(diff == 0.0f && peak(a) > 0.01f, "MIX OUT the same with every output on (the unit's jacks aren't switched)");
}

// SYNC's lag: EXTERNAL CLOCK mode fed 24 ppqn at 120 BPM; each sound's start against the pulse it
// follows, on average kLatencySeconds.
void testSyncLag()
{
	std::printf("SYNC's lag\n");
	auto p = make();
	p->prepareToPlay(kRate, kBlock);
	auto &m = p->machineForTests();
	std::vector<float> y(48);
	auto run1 = [&](double s) {
		for (int i = 0; i < int(s * 1000); ++i)
			m.render(y.data(), nullptr, 48);
	};
	auto press = [&](int k) {
		m.setKey(k, true);
		run1(0.08);
		m.setKey(k, false);
		run1(0.3);
	};
	run1(0.3);
	press(drumulator::kSongSegment);
	m.setKey(drumulator::kDeleteRecord, true);
	run1(0.1);
	press(drumulator::kRunStop);
	m.setKey(drumulator::kDeleteRecord, false);
	for (int i = 0; i < 8; ++i) {
		m.setKey(drumulator::kPlayA, true);
		run1(0.05);
		m.setKey(drumulator::kPlayA, false);
		run1(0.45);
	}
	press(drumulator::kRunStop);
	run1(0.5);
	press(drumulator::kExtClock);
	press(drumulator::kRunStop);
	run1(0.3);
	const double period = 60.0 / 120 / 24;
	double lastPulse = -1, sum = 0;
	int count = 0, prevK = -1;
	uint16_t lastSize = 0;
	for (int i = 0; i < int(4.0 * kRate) && count < 8; ++i) {
		const double t = i / kRate;
		const int k = int(std::floor(t / period));
		if (k != prevK) {
			lastPulse = t;
			prevK = k;
		}
		m.board().setSyncIn(t - k * period < 0.001);
		m.render(y.data(), nullptr, 1);
		const uint16_t sz = m.board().reg(14);
		if (sz != 0 && lastSize == 0) {
			sum += t - lastPulse;
			++count;
		}
		lastSize = sz;
	}
	const double mean = count ? sum / count : 0;
	std::printf("      %d steps, %.3f ms after their pulse on average\n", count, mean * 1000);
	check(count >= 4 && std::fabs(mean - DrumulatorProcessor::kLatencySeconds) < 0.0003, "in EXTERNAL CLOCK mode the steps follow the pulses by the latency it reports");
}

// SYNC through the host: a playhead running at 120 BPM drives CLK/CASS IN; the unit in EXTERNAL
// CLOCK mode plays a recorded segment from it, and stops when the transport stops.
struct FakePlayHead : juce::AudioPlayHead {
	bool playing = false;
	double ppq = 0, bpm = 120;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo i;
		i.setIsPlaying(playing);
		i.setPpqPosition(ppq);
		i.setBpm(bpm);
		return i;
	}
};

void testSyncHost()
{
	std::printf("SYNC through a host\n");
	auto p = make();
	FakePlayHead ph;
	p->setPlayHead(&ph);
	p->prepareToPlay(kRate, kBlock);
	auto key = [&](int k, double hold = 0.08) {
		p->setKey(k, true);
		run(*p, hold);
		p->setKey(k, false);
		run(*p, 0.3);
	};
	run(*p, 0.3);
	key(drumulator::kSongSegment);
	p->setKey(drumulator::kDeleteRecord, true);
	run(*p, 0.1);
	key(drumulator::kRunStop);
	p->setKey(drumulator::kDeleteRecord, false);
	for (int i = 0; i < 4; ++i)
		key(drumulator::kPlayA, 0.05);
	key(drumulator::kRunStop);
	p->params().getParameter(DrumulatorProcessor::kSyncId)->setValueNotifyingHost(1.0f);
	key(drumulator::kExtClock);
	key(drumulator::kRunStop);
	const auto still = run(*p, 1.0);
	ph.playing = true;
	std::vector<float> rolling;
	for (int b = 0; b < int(3.0 * kRate / kBlock); ++b) {
		const auto y = run(*p, double(kBlock) / kRate);
		rolling.insert(rolling.end(), y.begin(), y.end());
		ph.ppq += kBlock / kRate * ph.bpm / 60.0;
	}
	ph.playing = false;
	const auto stopped = run(*p, 1.5);
	check(peak(still) < kHissPeak, "with the transport stopped, the unit waits for the clock");
	check(peak(rolling) > 0.01f, "with it rolling, the recorded segment plays from the host's clock");
	check(peak(stopped, size_t(0.8 * kRate)) < kHissPeak, "and stops with it");

	// A host that compensates latency runs the track ahead of its timeline: a start from a bar comes
	// a few ms past it. The segment starts at once and its later sounds fall where a start on the bar
	// puts them (the first 24th was skipped: every step a clock, 21 ms, late).
	auto startAt = [&](double aheadMs) {
		key(drumulator::kRunStop); // from the top again
		key(drumulator::kRunStop);
		run(*p, 0.5);
		ph.ppq = 8 + aheadMs / 1000 * ph.bpm / 60;
		ph.playing = true;
		std::vector<float> roll;
		for (int b = 0; b < int(2.5 * kRate / kBlock); ++b) {
			const auto y = run(*p, double(kBlock) / kRate);
			roll.insert(roll.end(), y.begin(), y.end());
			ph.ppq += kBlock / kRate * ph.bpm / 60.0;
		}
		ph.playing = false;
		run(*p, 0.5);
		// its sounds' onsets (the click on each beat among them, 0.011 at its peak), ms after the bar:
		// a 1 ms block over 0.004 and 3 times the loudest of the 4-20 ms before
		const int w = int(kRate / 1000);
		std::vector<float> env;
		for (size_t i = 0; i + size_t(w) <= roll.size(); i += size_t(w)) {
			float m = 0;
			for (int k = 0; k < w; ++k)
				m = std::max(m, std::abs(roll[i + size_t(k)]));
			env.push_back(m);
		}
		std::vector<double> t;
		for (size_t k = 0; k < env.size(); ++k) {
			float before = 0;
			for (size_t j = k >= 20 ? k - 20 : 0; j + 4 <= k; ++j)
				before = std::max(before, env[j]);
			if (env[k] > 0.004f && env[k] > 3 * before && (t.empty() || double(k) + aheadMs - t.back() > 40))
				t.push_back(double(k) + aheadMs);
		}
		return t;
	};
	const auto onBar = startAt(0);
	bool ok = onBar.size() >= 2 && onBar[0] < 6;
	for (const double aheadMs : {3.0, 30.0}) {
		const auto t = startAt(aheadMs);
		ok = ok && t.size() + 1 >= onBar.size() && t.size() >= 3 && t[0] - aheadMs < 6; // (the window ends that much sooner)
		double worst = 0;
		for (size_t j = 1; j < t.size() && j < onBar.size(); ++j)
			worst = std::max(worst, std::abs(t[j] - onBar[j]));
		ok = ok && worst < 4.5;
		std::printf("      a start %.0f ms past a bar: the first sound %.0f ms after the start, the %d later ones within %.0f ms of a start on the bar\n", aheadMs,
		            t.empty() ? -1.0 : t[0] - aheadMs, int(t.size()) - 1, worst);
	}
	check(ok, "a start a few ms past a bar (a host running the track ahead) starts at once, the later sounds on the host's grid");
}

// The standalone app has no transport: no HOST on the SYNC pill, no pill without the OS ROM, and a
// state from a DAW with SYNC on HOST loads with it off. The bar's other pills still click right. In a
// DAW, SYNC is there and works.
void testStandalone()
{
	using V = drumulator::HardwareView;
	using lemus::panel::Bar;
	std::printf("SYNC on the bar, in a DAW and in the standalone app\n");
	const float y = float(V::kPanelHeight) + float(V::kBarHeight) / 2;
	const float syncX = Bar::kLeft + Bar::kSyncList / 2, rearX = Bar::kLeft + Bar::kSyncList + Bar::kGap + Bar::kRear / 2;
	auto click = [](V &v, juce::Point<float> at) {
		const auto now = juce::Time::getCurrentTime();
		auto src = juce::Desktop::getInstance().getMainMouseSource();
		const juce::MouseEvent e(src, at, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, now, at, now, 1, false);
		v.mouseDown(e);
		v.mouseUp(e);
	};
	juce::MemoryBlock synced; // a state saved in a DAW with SYNC on
	{
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.2);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<DrumulatorEditor *>(ed.get())->viewForTests();
		check(!DrumulatorProcessor::standaloneApp(), "in a DAW: not the app");
		lemus::test::pickSync(v, {syncX, y}, "HOST");
		v.timerCallbackForTests();
		check(p->synced(), "in a DAW: SYNC, the bar's first pill, goes to HOST and stays there");
		p->getStateInformation(synced);
		lemus::test::syncListChecks(*p, v, {syncX, y}, {"OFF", "HOST", "PATTERN"}, check);
		click(v, {rearX, y});
		check(v.rearShown(), "in a DAW: REAR is the pill after SYNC");
		p->setStateInformation(synced.getData(), int(synced.getSize()));
		check(p->synced(), "in a DAW: a state saved with SYNC on loads with it on");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
	{
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		p->setStateInformation(synced.getData(), int(synced.getSize()));
		check(DrumulatorProcessor::standaloneApp() && !p->synced(), "standalone: a state from a DAW with SYNC on loads with it off, there is no transport to follow");
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<DrumulatorEditor *>(ed.get())->viewForTests();
		v.timerCallbackForTests();
		check(!p->synced(), "standalone: and it stays off with the panel open");
		lemus::test::pickSync(v, {syncX, y}, "PATTERN");
		p->getStateInformation(synced);
		lemus::test::syncListChecks(*p, v, {syncX, y}, {"OFF", "PATTERN"}, check);
		p->setStateInformation(synced.getData(), int(synced.getSize()));
		check(p->patterns(), "standalone: a state saved with it on PATTERN loads so");
	}
	{
		auto p = make(false);
		p->prepareToPlay(kRate, kBlock);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		auto &v = static_cast<DrumulatorEditor *>(ed.get())->viewForTests();
		click(v, {Bar::kLeft + Bar::kRear + Bar::kGap / 2, y}); // SYNC's in a DAW; here between REAR and SERVICE
		check(!v.rearShown() && !p->synced(), "standalone, no OS ROM: a click between the bar's pills does nothing");
		click(v, {Bar::kLeft + 8, y});
		check(v.rearShown() && !p->synced(), "standalone, no OS ROM: the bar's first pill is REAR");
	}
	juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
}

void testStress()
{
	std::printf("Random settings and long runs\n");
	auto p = make();
	p->prepareToPlay(44100, 256);
	std::mt19937 rng(7);
	std::vector<std::pair<double, juce::MidiMessage>> ev;
	for (int i = 0; i < 400; ++i)
		ev.push_back({i * 0.05, on(35 + int(rng() % 26), int(rng() % 128))});
	for (auto *param : p->getParameters())
		param->setValueNotifyingHost(float(rng() % 1000) / 1000.0f);
	const auto y = run(*p, 22.0, ev);
	bool finite = true;
	for (float v : y)
		finite = finite && std::isfinite(v) && std::fabs(v) <= 1.6f;
	check(finite, "400 random hits at random settings: finite and bounded");
	for (const bool asleep : {false, true}) { // a damaged session: loaded or refused, and only numbers come out (tests/damaged.h)
		const auto q = make();
		q->prepareToPlay(kRate, kBlock);
		auto &unit = q->machineForTests();
		run(*q, asleep ? 8.0 : 0.05, {{0.0, on(36, 120)}, {0.0, on(38, 120)}, {0.0, on(46, 120)}, {0.0, on(49, 120)}});
		const auto good = unit.saveState();
		const bool as = unit.asleep() == asleep;
		const int bad = lemus::test::damagedStates(
		    good, asleep ? 400 : 3000, [&](const std::vector<uint8_t> &state) { unit.loadState(state); },
		    [&] {
			    const auto out = run(*q, 0.01);
			    return std::all_of(out.begin(), out.end(), [](float x) { return std::isfinite(x); });
		    },
		    asleep ? 64 : 256);
		check(as && bad == 0, asleep ? "400 damaged states, saved asleep: every block comes back, its sound finite" : "3000 damaged states, saved while it sounds: every block comes back, its sound finite");
	}
}

} // namespace

// A new instance with the factory's tape: its segments are in memory (segment 51 plays); without
// it, or with a tape cut short, the memory is cleared (segment 51 is empty).
void testFactoryTape()
{
	std::printf("The factory's tape\n");
	if (g_tape.isEmpty()) {
		std::printf("  (skipped: no Drumulator Save3.wav in the ROM folder)\n");
		return;
	}
	auto play51 = [](DrumulatorProcessor &p) {
		p.prepareToPlay(kRate, kBlock);
		run(p, 0.3);
		for (int key : {drumulator::kSongSegment, drumulator::kClapRim, drumulator::kClaveBass, drumulator::kRunStop}) {
			p.setKey(key, true);
			run(p, 0.08);
			p.setKey(key, false);
			run(p, 0.3);
		}
		return run(p, 4.0);
	};
	const auto a = play51(*makeWithTape(g_tape));
	const auto b = play51(*make());
	juce::MemoryBlock cut(g_tape.getData(), g_tape.getSize() / 2);
	const auto c = play51(*makeWithTape(cut));
	int hits = 0;
	for (size_t i = 1; i < a.size(); ++i)
		hits += std::fabs(a[i]) > 0.05f && std::fabs(a[i - 1]) <= 0.05f;
	check(peak(a) > 0.1f && hits >= 8, "with the tape, segment 51 plays (the factory's segments are in memory)");
	check(peak(b) < 0.01f, "without it, segment 51 is empty (the memory cleared)");
	check(peak(c) < 0.01f, "with a tape cut short, the memory is cleared (the firmware's LOAD failed)");
}

// The level standard (RULES.md): the default kit's loudest sound peaks around -6 dBFS.
void testLevel()
{
	std::printf("Level\n");
	{
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		float top = 0;
		for (int note = 35; note <= 81; ++note) {
			top = std::max(top, peak(run(*p, 0.8, {{0.01, on(note, 127)}})));
		}
		const float db = juce::Decibels::gainToDecibels(top);
		check(std::fabs(db + 6) < 0.5f, ("the kit's loudest sound peaks at " + juce::String(db, 2) + " dBFS").toRawUTF8());
	}
	// a session saved with model 1 keeps model 1's level, and is model 1 when saved again
	juce::MemoryBlock now, old;
	{
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		p->getStateInformation(now);
	}
	auto xml = juce::AudioProcessor::getXmlFromBinary(now.getData(), int(now.getSize()));
	check(xml != nullptr && xml->getIntAttribute("model") == 2, "a new instance is saved as model 2");
	xml->setAttribute("model", 1);
	juce::AudioProcessor::copyXmlToBinary(*xml, old);
	auto play = [&](const juce::MemoryBlock &state, int &savedAs) {
		auto p = make();
		p->prepareToPlay(kRate, kBlock);
		p->setStateInformation(state.getData(), int(state.getSize()));
		run(*p, 0.3);
		const auto out = run(*p, 0.8, {{0.05, on(36, 127)}});
		juce::MemoryBlock again;
		p->getStateInformation(again);
		const auto x = juce::AudioProcessor::getXmlFromBinary(again.getData(), int(again.getSize()));
		savedAs = x != nullptr ? x->getIntAttribute("model") : 0;
		return out;
	};
	int newModel = 0, oldModel = 0;
	const auto a = play(now, newModel), b = play(old, oldModel);
	const float gain = juce::Decibels::decibelsToGain(float(DrumulatorProcessor::kLevelDb));
	float diff = 0, top = 0;
	for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
		diff = std::max(diff, std::fabs(a[i] - gain * b[i]));
		top = std::max(top, std::fabs(a[i]));
	}
	check(top > 0.01f && diff <= top * 1e-5f, ("a model 1 session plays " + juce::String(DrumulatorProcessor::kLevelDb, 2) + " dB under a new one, the same otherwise").toRawUTF8());
	check(newModel == 2 && oldModel == 1, "and each is saved again as what it was");
}

// SYNC: PATTERN (host/PatternNotes.h, core/patternplayer.h): a Drumulator for the shared checks (tests/patterns.h). Which event the
// firmware plays tells whose step it is.
using lemus::test::PatternLab;
using lemus::test::PatternStep;
void setSwitch(DrumulatorProcessor &p, const char *id, bool on) { p.params().getParameter(id)->setValueNotifyingHost(on ? 1.0f : 0.0f); }
lemus::test::PatternUnit patternUnit(bool firstOs = false)
{
	const auto &os = firstOs ? g_firstOs : g_roms[0];
	auto owned = std::make_unique<DrumulatorProcessor>(&os, std::array<const juce::MemoryBlock *, 4>{&g_roms[1], &g_roms[2], &g_roms[3], &g_roms[4]});
	auto *p = owned.get();
	lemus::test::PatternUnit unit;
	auto &board = p->machineForTests().board();
	struct Seen {
		uint16_t play = 0; // where the firmware plays the event at DE
		std::vector<int> notes = std::vector<int>(0x10000);
		std::vector<std::pair<uint64_t, int>> steps;
		int last = 0;
		uint64_t when = 0;
	};
	const auto seen = std::make_shared<Seen>();
	const auto *code = static_cast<const uint8_t *>(os.getData());
	for (size_t k = 0; k + 5 < os.getSize(); ++k)
		if (std::memcmp(code + k, "\x06\x08\x21\x20\x00", 5) == 0)
			seen->play = uint16_t(k);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 0.1);
	// the segments (docs/firmware.md): an event on every 16th
	juce::Random rnd(3);
	int at = 0x48b6;
	const auto put = [&](int v) { board.write(uint16_t(at++), uint8_t(v)); };
	unit.tunes.resize(drumulator::PatternPlayer::kPatterns);
	for (int k = 0; k < drumulator::PatternPlayer::kPatterns; ++k) {
		const int length = 3 + rnd.nextInt(14), start = at - 0x4802, entry = 0x4802 + 5 * k;
		const int head[5] = {start >> 8, start & 255, 5, 4, 1};
		for (int i = 0; i < 5; ++i)
			board.write(uint16_t(entry + i), uint8_t(head[i]));
		for (int s = 0; s < length; ++s) {
			unit.tunes[size_t(k)].push_back(1 + k * 16 + s);
			seen->notes[size_t(at)] = 1 + k * 16 + s;
			put((6 * s & 15) << 4 | 1);
			put(1 << rnd.nextInt(8));
			put(rnd.nextInt(256));
		}
		put((6 * length & 15) << 4 | 3);
	}
	board.write(0x4800, uint8_t(at));
	board.write(0x4801, uint8_t(at >> 8));
	board.onStepCtx = seen.get();
	board.onStep = [](void *c, drumulator::Board &b, uint16_t pc) {
		auto &s = *static_cast<Seen *>(c);
		if (pc != s.play)
			return;
		const auto now = b.cpu().cycles();
		const int note = s.notes[b.cpu().state().de];
		if (note != s.last || now - s.when > 5000) // (it comes by again after an interrupt there)
			s.steps.push_back({now, note});
		s.last = note;
		s.when = now;
	};
	setSwitch(*p, DrumulatorProcessor::kPatternsId, true);
	p->prepareToPlay(PatternLab::kRate, 512);
	run(*p, 0.5);
	unit.p = std::move(owned);
	unit.group = drumulator::PatternPlayer::kPatterns;
	unit.late = drumulator::PatternPlayer::late(PatternLab::kRate) / PatternLab::kRate;
	unit.cut = unit.late;
	unit.ready = 0.5;
	unit.runs = [&board] { return drumulator::PatternPlayer::running(board); };
	unit.keys = {[p](bool down) { p->setKey(drumulator::kRunStop, down); }};
	unit.steps = [p, &board, seen, was = board.cpu().cycles()](int n, const juce::MidiBuffer &, const auto &tell) mutable {
		const auto now = board.cpu().cycles();
		for (const auto &[cycle, note] : seen->steps)
			if (cycle >= was && now > was)
				tell(int(double(cycle - was) / double(now - was) * n + p->machineForTests().latencySamples()), note);
		seen->steps.clear();
		was = now;
	};
	return unit;
}

void testPatterns()
{
	std::printf("SYNC: PATTERN\n");
	const auto makeUnit = [] { return patternUnit(); };
	lemus::test::patternDaws(juce::File(LEMUS_ROOT_DIR "/tests/daws/notes"), makeUnit, [](bool ok, const juce::String &what) { check(ok, what.toRawUTF8()); });
	lemus::test::patternChecks(makeUnit, [](bool ok, const juce::String &what) { check(ok, what.toRawUTF8()); });
	constexpr double step = PatternLab::kStep;
	using namespace drumulator;
	const auto unitOf = [](PatternLab &lab) -> DrumulatorProcessor & { return static_cast<DrumulatorProcessor &>(*lab.unit.p); };
	const auto memory = [&](PatternLab &lab) { return unitOf(lab).machineForTests().nvRam(); };
	const auto external = [&](PatternLab &lab) { return PatternPlayer::external(unitOf(lab).machineForTests().board()); };
	const auto plays = [&](PatternLab &lab, int pattern) { // a note plays its segment, on time from the first step
		std::vector<PatternStep> want;
		lab.plays(want, pattern, 0.1, 5);
		return lab.same(lab.run({{0.1, lab.unit.first + pattern, true}, {0.1 + 4.5 * step, lab.unit.first + pattern, false}}, 1.0), want) && !lab.unit.runs();
	};
	const auto press = [&](PatternLab &lab, const std::vector<int> &keys) { // the last while the others are held
		for (const int key : keys)
			unitOf(lab).setKey(key, true), lab.run({}, 0.06);
		for (const int key : keys)
			unitOf(lab).setKey(key, false);
		return lab.run({}, 0.06);
	};
	{
		// Whatever the panel is at, a session saved in it too: a note plays, and nothing stored changes.
		struct Mode {
			const char *name;
			std::vector<std::vector<int>> keys; // (each a list of presses)
			bool midi = false;
		};
		const Mode modes[] = {{"segment mode", {}},
		                      {"a segment running on its own clock", {{kRunStop}}},
		                      {"a segment's first digit", {{kCowSnare}}},
		                      {"EXTERNAL CLOCK", {{kExtClock}}},
		                      {"song mode", {{kSongSegment}}},
		                      {"a song running", {{kSongSegment}, {kRunStop}}},
		                      {"SELECT", {{kSelectAuto}}},
		                      {"LEVEL", {{kLevel, kPlayA}}},
		                      {"CASSETTE", {{kCassette}}},
		                      {"its MIDI mode", {{kExtClock, kRunStop}}, true}};
		for (const auto &mode : modes) {
			PatternLab lab(makeUnit()), opened(makeUnit());
			auto &p = unitOf(lab);
			const auto was = memory(lab);
			setSwitch(p, DrumulatorProcessor::kPatternsId, false);
			lab.run({}, 0.2);
			for (const auto &keys : mode.keys)
				press(lab, keys);
			const bool there = p.machineForTests().board().midiListening() == mode.midi;
			setSwitch(p, DrumulatorProcessor::kPatternsId, true);
			juce::MemoryBlock saved;
			p.getStateInformation(saved);
			setSwitch(unitOf(opened), DrumulatorProcessor::kPatternsId, false);
			opened.run({}, 0.1);
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			bool ok = there && opened.unit.p->getLatencySamples() == p.getLatencySamples();
			for (auto *l : {&lab, &opened}) {
				const double from = mode.midi ? 4.0 : 1.3; // (out of its MIDI mode it starts anew)
				l->run({}, from);
				const bool then = plays(*l, 20) && plays(*l, 7), kept = memory(*l) == was;
				if (!ok || !then || !kept)
					std::printf("      %s: there %d, then %d, kept %d\n", l == &lab ? "itself" : "opened", there, then, kept);
				ok = ok && then && kept;
			}
			check(ok, ("PATTERN from " + juce::String(mode.name) + ", and a session saved in it: notes play their segments, and nothing stored changes").toRawUTF8());
		}
	}
	{
		// A session saved at any moment as a note plays: nothing goes on, no key stays down, and nothing stored changes.
		bool ok = true;
		int hands = 0;
		for (int k = 0; k < 36; ++k) {
			PatternLab lab(makeUnit()), opened(makeUnit());
			const auto was = memory(lab);
			lab.run({{0.1, 24 + k, true}}, 0.1 + 0.002 * (k + 1));
			juce::MemoryBlock saved;
			lab.unit.p->getStateInformation(saved);
			for (int key = 0; key < kKeyCount; ++key)
				hands += unitOf(lab).machineForTests().board().key(key) ? 1 : 0;
			opened.unit.p->setStateInformation(saved.getData(), int(saved.getSize()));
			opened.unit.steps(1, {}, [](int, int) {});
			const bool silent = opened.run({}, 1.0).empty() && !opened.unit.runs();
			for (int key = 0; key < kKeyCount; ++key)
				ok = ok && !unitOf(opened).machineForTests().board().key(key);
			const bool then = plays(opened, 3), kept = memory(opened) == was;
			if (!silent || !then || !kept)
				std::printf("      %d ms after the note: silent %d, then %d, kept %d\n", 2 * (k + 1), silent, then, kept);
			ok = ok && silent && then && kept;
		}
		check(ok && hands > 2, ("a session saved as a note plays (" + juce::String(hands) + " times with a key down for it) opens silent, no key down, and nothing stored changes").toRawUTF8());
	}
	{
		// SYNC on HOST and OFF under a held key, the DAW playing.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		for (const bool host : {true, false}) {
			lab.run({{0.0, 24 + 11, true}}, 0.45);
			setSwitch(p, DrumulatorProcessor::kSyncId, host);
			setSwitch(p, DrumulatorProcessor::kPatternsId, false);
			lab.run({}, 0.4);
			const bool stopped = !lab.unit.runs() && p.display().segment < 0 && external(lab) == host;
			press(lab, {kRunStop});
			const auto runs = lab.run({}, 2.0);
			check(stopped && lab.unit.runs() && runs.size() > 6, host ? "SYNC from PATTERN to HOST under a held key: stopped, on EXTERNAL CLOCK, and RUN/STOP plays the segment on the DAW's clock"
			                                                         : "SYNC from PATTERN to OFF under a held key: stopped, off EXTERNAL CLOCK, and RUN/STOP plays the segment on its own");
			setSwitch(p, DrumulatorProcessor::kPatternsId, true);
			lab.run({}, 0.4);
			check(!lab.unit.runs() && external(lab) && plays(lab, 17), "and back on PATTERN it is silent until the next note plays");
		}
		setSwitch(p, DrumulatorProcessor::kSyncId, false);
		// The panel's keys between notes. A note takes over from all of them.
		press(lab, {kSongSegment});
		check(plays(lab, 33), "SONG/SEGMENT between notes, and the next one plays all the same");
		p.setKey(kCowSnare, true); // held through a note: as if it weren't, until the note's is taken
		check(plays(lab, 5), "a sound key held as a note comes doesn't get in its way");
		p.setKey(kCowSnare, false);
		lab.run({}, 0.3);
		check(plays(lab, 6), "nor once it is let go");
	}
	{
		// An empty segment is silent, with nothing before it and as the next one under a held key; the note after it plays.
		PatternLab lab(makeUnit());
		auto &board = unitOf(lab).machineForTests().board();
		const int cleared[5] = {0, 0, 0, 4, 2};
		for (int i = 0; i < 5; ++i)
			board.write(uint16_t(0x4802 + 5 * 8 + i), uint8_t(cleared[i]));
		const auto one = lab.run({{0.1, 24 + 8, true}, {0.6, 24 + 8, false}}, 0.9);
		std::vector<PatternStep> want;
		const int length = int(lab.unit.tunes[2].size());
		lab.plays(want, 2, 0.1, length);
		const bool ends = lab.same(lab.run({{0.1, 24 + 2, true}, {0.1 + step, 24 + 8, true}, {0.2 + step, 24 + 2, false}, {0.1 + (length + 4) * step, 24 + 8, false}}, 0.5 + (length + 4) * step), want);
		check(one.empty() && ends && plays(lab, 9), "an empty segment is silent, by itself and after another, and the next note plays");
		// Gaps over 16 clocks, their fillers in the segment: another goes over at its end, wherever its key comes.
		const int start = board.read(0x4802 + 35 * 5) << 8 | board.read(0x4803 + 35 * 5);
		int at = 0x4802 + start;
		for (const int v : {0x01, 1, 200, 0x0f, 0xe1, 2, 200, 0xa1, 4, 200, 0xaf, 0x83}) // clocks 0, 30 and 42 of 72
			board.write(uint16_t(at++), uint8_t(v));
		board.write(0x4800, uint8_t(at)), board.write(0x4801, uint8_t(at >> 8));
		bool gaps = true;
		for (int k = 1; k < 11; ++k) {
			const double pressed = 0.1 + (0.5 + k) * step;
			const auto came = lab.run({{0.1, 24 + 35, true}, {pressed, 24 + 9, true}, {pressed + step / 4, 24 + 35, false}, {0.1 + 14.5 * step, 24 + 9, false}}, 0.1 + 17 * step);
			const auto &tune = lab.unit.tunes[9];
			const double due[] = {0, 5, 7, 12, 13, 14};
			bool is = came.size() == 6;
			for (size_t n = 0; is && n < 6; ++n)
				is = std::abs(came[n].t - 0.1 - due[n] * step) < 0.002 && (n < 3 || came[n].note == tune[(n - 3) % tune.size()]);
			if (!is) {
				std::printf("      a key %.1f steps in:", 0.5 + k);
				for (const auto &s : came)
					std::printf(" %d at %.2f", s.note, (s.t - 0.1) / step);
				std::printf("\n");
			}
			gaps = gaps && is;
		}
		check(gaps, "a segment with gaps over 16 clocks goes over to another at its end");
		lab.run({{0.0, 24 + 8, true}}, 0.3);
		unitOf(lab).setKey(kSongSegment, true);
		lab.run({}, 0.1);
		const bool down = board.key(kSongSegment);
		unitOf(lab).setKey(kSongSegment, false);
		lab.run({{0.0, 24 + 8, false}}, 0.3);
		check(down && plays(lab, 10), "and as its note is held the panel is the user's");
	}
	{
		// Notes don't play the sounds, and POWER off and on under held keys leaves it silent until the next note.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		lab.run({{0.0, 24 + 9, true}}, 0.45);
		p.setPowered(false);
		lab.run({{0.1, 24 + 10, true}, {0.2, 24 + 9, false}}, 0.3);
		p.setPowered(true);
		const bool silent = lab.run({}, 3.0).empty() && !lab.unit.runs();
		check(silent && plays(lab, 12), "POWER off and on under held keys: silent until the next note plays");
	}
	if (!g_firstOs.isEmpty()) {
		PatternLab lab(patternUnit(true));
		std::vector<PatternStep> want;
		const int length = int(lab.unit.tunes[4].size());
		lab.plays(want, 4, 0.1, length); // over to 27's at its end
		lab.plays(want, 27, 0.1 + length * step, 6);
		const bool over = lab.same(lab.run({{0.1, 24 + 4, true}, {0.1 + step, 24 + 27, true}, {0.2 + step, 24 + 4, false}, {0.1 + (length + 5.5) * step, 24 + 27, false}}, 0.5 + (length + 6) * step), want);
		check(over && plays(lab, 35), "with the first OS, 830405, too");
		setSwitch(unitOf(lab), DrumulatorProcessor::kPatternsId, false);
		lab.run({}, 0.2);
		press(lab, {kExtClock, kRunStop});
		setSwitch(unitOf(lab), DrumulatorProcessor::kPatternsId, true);
		lab.run({}, 1.0);
		check(plays(lab, 12), "and from its computer mode");
	}
	{
		// Without the OS ROM notes play the sounds, PATTERN or not.
		auto bare = make(false), plain = make(false);
		setSwitch(*bare, DrumulatorProcessor::kPatternsId, true);
		bare->prepareToPlay(kRate, kBlock);
		plain->prepareToPlay(kRate, kBlock);
		check(peak(run(*bare, 0.3, {{0.0, on(36, 120)}})) > 0.01f && !bare->patterns() && bare->getLatencySamples() == plain->getLatencySamples(), "without the OS ROM PATTERN does nothing: notes play the sounds");
	}
	{
		// Anything at all: notes, the panel, POWER, SYNC, the DAW and its tempo. Afterwards it stops, and a note plays.
		PatternLab lab(makeUnit());
		auto &p = unitOf(lab);
		FakePlayHead head;
		p.setPlayHead(&head);
		juce::Random rng(45);
		bool ok = true;
		const auto play = [&](int n, juce::MidiBuffer &midi) {
			juce::AudioBuffer<float> buf(p.getTotalNumOutputChannels(), n);
			buf.clear();
			p.processBlock(buf, midi);
			for (int i = 0; i < n; ++i)
				ok = ok && std::isfinite(buf.getSample(0, i));
			head.ppq += head.playing ? n / 48000.0 * head.bpm / 60 : 0;
		};
		for (int k = 0; k < 8000; ++k) {
			const auto one = [&](int in) { return rng.nextInt(in) == 0; };
			if (one(8))
				p.setKey(rng.nextInt(kKeyCount), rng.nextBool());
			if (one(200))
				setSwitch(p, one(2) ? DrumulatorProcessor::kPatternsId : DrumulatorProcessor::kSyncId, rng.nextInt(4) > 0);
			if (one(400))
				p.setPowered(!p.powered());
			if (one(50))
				head.playing = !head.playing;
			if (one(50))
				head.bpm = 30 + 270 * rng.nextDouble();
			if (one(100))
				head.ppq = 64 * rng.nextDouble();
			const int n = 1 + rng.nextInt(one(3) ? 16 : 1024);
			juce::MidiBuffer midi;
			for (int m = rng.nextInt(4); m > 0; --m) {
				const int which = 22 + rng.nextInt(40);
				midi.addEvent(one(2) ? juce::MidiMessage::noteOn(1, which, juce::uint8(100)) : juce::MidiMessage::noteOff(1, which), rng.nextInt(n));
			}
			play(n, midi);
		}
		p.setPowered(true);
		for (int key = 0; key < kKeyCount; ++key)
			p.setKey(key, false);
		setSwitch(p, DrumulatorProcessor::kSyncId, false);
		head.playing = false;
		head.bpm = 120;
		const auto quiet = [&](double seconds, std::initializer_list<juce::MidiMessage> first) {
			juce::MidiBuffer midi;
			for (const auto &m : first)
				midi.addEvent(m, 0);
			for (int s = 0; s < int(seconds * 48000); s += 512, midi.clear())
				play(512, midi);
			return p.display();
		};
		setSwitch(p, DrumulatorProcessor::kPatternsId, true);
		quiet(4.0, {juce::MidiMessage::allNotesOff(1)});
		const bool stopped = !lab.unit.runs();
		int seg = 0; // (one still there: the random keys may have erased some)
		while (seg < PatternPlayer::kPatterns - 1 && PatternPlayer::empty(p.machineForTests().board(), seg))
			++seg;
		const auto on = quiet(0.5, {juce::MidiMessage::noteOn(1, 24 + seg, juce::uint8(100))});
		const bool ran = lab.unit.runs();
		const auto off = quiet(0.5, {juce::MidiMessage::noteOff(1, 24 + seg)});
		check(ok && stopped && ran && on.segment == seg && !lab.unit.runs() && off.segment < 0, "8000 blocks of anything at all: afterwards it stops, and a note plays its segment");
		p.setPlayHead(nullptr);
	}
}

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const char *env = std::getenv("DRUMULATOR_ROMS");
	const juce::File dir(env != nullptr ? juce::String(env) : juce::File::getCurrentWorkingDirectory().getChildFile("../private/roms/drumulator").getFullPathName());
	const char *files[5] = {"drumulator_os_v3.00.12k", "32401.1e", "32412.3e", "32403.4e", "32404.5e"};
	for (int i = 0; i < 5; ++i)
		if (!dir.getChildFile(files[i]).loadFileAsData(g_roms[size_t(i)])) {
			std::printf("No ROMs in %s\n", dir.getFullPathName().toRawUTF8());
			return 2;
		}
	dir.getChildFile("Drumulator Save3.wav").loadFileAsData(g_tape);
	dir.getChildFile("drumulator_os_830405.12k").loadFileAsData(g_firstOs);
	if (argc > 1 && std::strcmp(argv[1], "--patterns") == 0) {
		testPatterns();
		std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
		return g_failures == 0 ? 0 : 1;
	}
	testFactoryTape();
	testMidi();
	testMidiMode();
	testPanel();
	testSleep();
	testState();
	testLevel();
	testText();
	testPower();
	testJacks();
	testSyncLag();
	testSyncHost();
	testStandalone();
	testPatterns();
	testStress();
	if (argc > 1 && std::strcmp(argv[1], "--panel") == 0) {
		std::printf("Panel\n");
		auto p = make(true, privateArtwork());
		p->prepareToPlay(kRate, kBlock);
		run(*p, 0.3);
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		check(ed != nullptr && ed->getWidth() > 0, "the editor opens");
		if (argc > 3 && std::strcmp(argv[2], "--snapshot") == 0 && ed != nullptr) {
			auto &v = static_cast<DrumulatorEditor *>(ed.get())->viewForTests();
			v.timerCallbackForTests();
			const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]));
			out.createDirectory();
			auto shot = [&](const char *name, float scale = 1.0f) {
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile(name));
				os.setPosition(0);
				os.truncate();
				png.writeImageToStream(v.createComponentSnapshot(v.getLocalBounds(), true, scale), os);
			};
			shot("panel.png");
			shot("panel-2x.png", 2.0f);
			v.hoverForTests("mix");
			shot("tip-mix.png");
			v.hoverForTests("slider");
			shot("tip-slider.png");
			v.hoverForTests("selectauto");
			shot("tip-key.png");
			v.hoverForTests("");
			v.showHelpForTests(true);
			shot("keys.png");
			v.showHelpForTests(false);
			if (auto seg = makeWithTape(g_tape); !g_tape.isEmpty()) {
				setSwitch(*seg, DrumulatorProcessor::kPatternsId, true);
				seg->prepareToPlay(kRate, kBlock);
				run(*seg, 0.6, {{0.2, on(24, 100)}});
				std::unique_ptr<juce::AudioProcessorEditor> se(seg->createEditor());
				auto &sv = static_cast<DrumulatorEditor *>(se.get())->viewForTests();
				sv.timerCallbackForTests();
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile("pattern.png"));
				os.setPosition(0);
				os.truncate();
				png.writeImageToStream(sv.createComponentSnapshot(sv.getLocalBounds(), true, 1.0f), os);
			}
			v.showRear(true);
			shot("rear.png");
			// the host turning outputs on: a cable shows in each
			auto l = p->getBusesLayout();
			for (int j : {drumulator::kJackBass, drumulator::kJackSnareRim, drumulator::kJackHiHat, drumulator::kJackClick})
				l.outputBuses.getReference(j + 1) = juce::AudioChannelSet::mono();
			p->setBusesLayout(l);
			v.hoverJackForTests("BASS");
			shot("rear-cables.png");
			v.hoverJackForTests({});
			for (int i = 1; i < l.outputBuses.size(); ++i)
				l.outputBuses.getReference(i) = juce::AudioChannelSet::mono();
			p->setBusesLayout(l);
			shot("rear-all.png");
			shot("rear-all-2x.png", 2.0f);
			v.showRear(false);
			v.showServiceForTests(true);
			shot("service.png");
			// SET UP on the low tom: the test point jumpered, the probe on LO TOM, the filter rings
			// at the procedure's 1.2 kHz with RT4 where the procedure leaves it
			v.serviceClickForTests("ltosc");
			run(*p, 0.6);
			v.timerCallbackForTests();
			check(std::abs(v.scopeHzForTests() - 1200.0f) < 6.0f && v.scopePpForTests() > 0.1f,
			      ("SERVICE: SET UP on RT4 reads " + juce::String(v.scopeHzForTests(), 1) + " Hz, " + juce::String(v.scopePpForTests(), 2) + " Vp-p").toRawUTF8());
			shot("service-setup.png");
			shot("service-setup-2x.png", 2.0f);
			v.hoverChipForTests(0);
			shot("service-part.png");
			v.hoverChipForTests(-1);
			v.serviceClickForTests("ltosc");
			{ // as the standalone app shows it, after a state from a DAW with SYNC on
				juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
				auto a = make(true, privateArtwork());
				a->prepareToPlay(kRate, kBlock);
				a->params().getParameter(DrumulatorProcessor::kSyncId)->setValueNotifyingHost(1.0f);
				juce::MemoryBlock b; // a state from a DAW with SYNC on, loaded in the app
				a->getStateInformation(b);
				a->setStateInformation(b.getData(), int(b.getSize()));
				run(*a, 0.3);
				std::unique_ptr<juce::AudioProcessorEditor> ae(a->createEditor());
				auto &av = static_cast<DrumulatorEditor *>(ae.get())->viewForTests();
				av.timerCallbackForTests();
				juce::PNGImageFormat png;
				juce::FileOutputStream os(out.getChildFile("standalone.png"));
				os.setPosition(0);
				os.truncate();
				png.writeImageToStream(av.createComponentSnapshot(av.getLocalBounds(), true, 1.0f), os);
				juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
			}
			std::printf("  snapshots in %s\n", out.getFullPathName().toRawUTF8());
		}
	}
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
