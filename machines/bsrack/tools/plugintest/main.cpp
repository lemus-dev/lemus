// Headless test of the Bass Station Rack's processor: the firmware boots and shows a program, MIDI
// plays it, AUDITION sounds, MODE steps the mode LEDs, the session keeps the controls, FILTER INPUT (the side-chain)
// and the EEPROM, it sleeps with exact zeros and wakes on a note, long runs and random settings stay
// finite, and the panel (--panel [DIR]: snapshots of it). These check that the voice sounds, sleeps and
// stays finite, not how it sounds (tools/compare does that). Needs the ROM from the private folder
// (BSRACK_ROM). --panel [DIR] [--artwork FOLDER] runs them all, then draws the panel to DIR
// (./bsrack-panel), with the marks FOLDER (a ROM folder) has for the artwork places.
#include "BSRackPanel.h"
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "host/Roms.h"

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

juce::MemoryBlock g_rom;

using Events = std::vector<std::pair<int, juce::MidiMessage>>;

// What the firmware hands the voice, block by block during the last run(): GATE OUT, and the
// range of envelope 1's VCA code. It shows the firmware took a note whatever the voice makes of it.
struct Trace {
	bool gate = false;
	int vcaMin = 4096, vcaMax = -1;
	int volMax = 0; // the mixer's oscillator levels (on-chip registers)
	long edges = 0; // the DCOs' sync edges, in the blocks' last samples
	std::vector<std::pair<int, juce::MidiMessage>> midiOut; // what the plugin sent, at its sample
} g_trace;

std::vector<float> run(BassStationProcessor &p, int samples, const Events &events = {})
{
	g_trace = {};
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
		for (const auto m : midi)
			g_trace.midiOut.emplace_back(at + m.samplePosition, m.getMessage());
		for (int i = 0; i < len; ++i)
			out[size_t(at + i)] = block.getSample(0, i);
		const auto &f = p.machineForTests().frame();
		g_trace.gate = g_trace.gate || f.gateOut;
		g_trace.vcaMin = std::min(g_trace.vcaMin, int(f.dac[bsrack::kVcaCv]));
		g_trace.vcaMax = std::max(g_trace.vcaMax, int(f.dac[bsrack::kVcaCv]));
		g_trace.volMax = std::max({g_trace.volMax, int(f.volA), int(f.volB)});
		g_trace.edges += f.nEdgesA + f.nEdgesB;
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

// A new unit with the firmware, prepared and past its boot.
std::unique_ptr<BassStationProcessor> unit(lemus::Artwork artwork = {})
{
	auto p = std::make_unique<BassStationProcessor>(&g_rom, std::move(artwork));
	p->setRateAndBufferSizeDetails(kRate, kBlock);
	p->prepareToPlay(kRate, kBlock);
	run(*p, int(kRate * 1.0));
	return p;
}

void set(BassStationProcessor &p, const char *id, float v01)
{
	p.params().getParameter(id)->setValueNotifyingHost(v01);
}

Events note(int n, double on, double off, int channel = 1)
{
	return {{int(on * kRate), juce::MidiMessage::noteOn(channel, n, juce::uint8(100))}, {int(off * kRate), juce::MidiMessage::noteOff(channel, n)}};
}

int digitsLit(const BassStationProcessor::Display &d)
{
	int n = 0;
	for (const uint8_t v : d.digits)
		for (int b = 0; b < 7; ++b)
			n += (v >> b) & 1;
	return n;
}

void testBoot()
{
	std::printf("Boot\n");
	auto p = unit();
	check(p->romLoaded(), "the firmware loads");
	const auto d = p->display();
	std::printf("    display segments %02x %02x, LEDs program %d rx %d tx %d utility %d save %d\n", d.digits[0], d.digits[1], d.program, d.midiRx,
	            d.midiTx, d.utility, d.save);
	check(digitsLit(d) >= 4, "the display shows a program number");
	check(d.program && !d.midiRx && !d.midiTx && !d.utility && !d.save, "in PROGRAM mode, its LED alone lit");
}

void testMidi()
{
	std::printf("MIDI\n");
	auto p = unit();
	const auto out = run(*p, int(kRate * 2.0), note(48, 0.2, 1.0));
	std::printf("    GATE OUT %s, VCA code %d..%d, oscillator levels up to %d, DCO edges %ld\n", g_trace.gate ? "high" : "low", g_trace.vcaMin,
	            g_trace.vcaMax, g_trace.volMax, g_trace.edges);
	check(g_trace.gate && g_trace.vcaMax - g_trace.vcaMin > 200, "the firmware takes a note on channel 1: GATE OUT, envelope 1 moves");
	const double before = rmsDb(out, 0, int(0.19 * kRate)), during = rmsDb(out, int(0.4 * kRate), int(0.9 * kRate));
	std::printf("    before %.1f dB, during %.1f dB, end %.1f dB\n", before, during, rmsDb(out, int(1.9 * kRate), int(2.0 * kRate)));
	check(during > -40, "a note on channel 1 sounds");
	check(during > before + 30, "well over what comes before it");
	check(finite(out), "finite and in range");
	auto q = unit();
	run(*q, int(kRate * 1.0), note(48, 0.2, 0.8, 5));
	std::printf("    (a note on channel 5: GATE OUT %s; the EEPROM's MIDI RX channel is 1)\n", g_trace.gate ? "high" : "low");
}

void testButtons()
{
	std::printf("Buttons\n");
	auto p = unit();
	p->setButton(bsrack::kAudition, true);
	auto out = run(*p, int(kRate * 0.6));
	const bool gate = g_trace.gate;
	p->setButton(bsrack::kAudition, false);
	run(*p, int(kRate * 0.1));
	check(gate, "AUDITION held plays a note: GATE OUT");
	check(rmsDb(out, int(0.2 * kRate), int(0.5 * kRate)) > -40, "and it sounds");
	p->setButton(bsrack::kMode, true);
	run(*p, int(kRate * 0.1));
	p->setButton(bsrack::kMode, false);
	run(*p, int(kRate * 0.3));
	const auto d = p->display();
	check(d.midiRx && !d.program, "MODE SELECT steps from PROGRAM to MIDI RX CH");
	auto q = unit();
	const auto start = q->display();
	q->setButton(bsrack::kKeyPlus, true);
	run(*q, int(kRate * 0.1));
	q->setButton(bsrack::kKeyPlus, false);
	run(*q, int(kRate * 0.3));
	const auto after = q->display();
	check(after.digits != start.digits, "+ steps the program: the display changes");
}

void testSession()
{
	std::printf("Session\n");
	auto a = unit();
	set(*a, "frequency", 0.25f);
	set(*a, "osc2_range", a->params().getParameter("osc2_range")->convertTo0to1(3));
	std::vector<uint8_t> eeprom(bsrack::Machine::kEepromSize);
	for (size_t i = 0; i < eeprom.size(); ++i)
		eeprom[i] = uint8_t(i * 7);
	a->machineForTests().loadEeprom(eeprom);
	run(*a, kBlock * 4);
	juce::MemoryBlock state;
	a->getStateInformation(state);
	BassStationProcessor b(&g_rom);
	b.setRateAndBufferSizeDetails(kRate, kBlock);
	b.prepareToPlay(kRate, kBlock);
	b.setStateInformation(state.getData(), int(state.getSize()));
	run(b, kBlock * 4);
	check(std::fabs(b.params().getParameter("frequency")->getValue() - 0.25f) < 1e-6f, "the knobs come back");
	check(juce::roundToInt(b.params().getParameter("osc2_range")->convertFrom0to1(b.params().getParameter("osc2_range")->getValue())) == 3,
	      "the switches come back");
	check(b.machineForTests().saveEeprom() == eeprom, "and the EEPROM (the user programs, the MIDI channels)");
	check(b.modelVersion() == BassStationProcessor::kModelVersion, "with the model version");
}

// The pots read their printed scales to two decimals, and typed text sets the pot it reads as (the
// parameters are positions 0..1: typed "5" must not be taken as the position 5, the top).
void testReadouts()
{
	std::printf("Readouts\n");
	BassStationProcessor p(&g_rom);
	auto roundTrip = [&](const char *id, const char *text, float position) {
		auto *param = p.params().getParameter(id);
		const float v = param->getValueForText(text);
		return std::fabs(v - position) < 1e-4f && param->getText(v, 32) == text;
	};
	check(p.params().getParameter("frequency")->getText(0.625f, 32) == "6.25" && roundTrip("frequency", "5.00", 0.5f),
	      "0-10 pots: 6.25 reads \"6.25\", typed \"5.00\" is mid-way and reads \"5.00\"");
	check(roundTrip("mod_env", "-2.50", 0.25f) && roundTrip("mod_env", "0.00", 0.5f), "-5..+5 pots read and type their scale");
	check(roundTrip("semitone", "+7.00", 7.0f / 12.0f), "SEMI-TONE reads and types 0 to +12");
	check(roundTrip("detune", "0.50", 0.75f), "DETUNE reads and types -1 to +1");
	auto *mix = p.params().getParameter("mix");
	check(mix->getText(mix->getValueForText("Osc 1"), 32) == "Osc 1" && mix->getText(mix->getValueForText("1&2 > Osc 2"), 32) == "1&2 > Osc 2",
	      "MIX types its legends");
}

// FILTER INPUT is the side-chain: routed, it plays through the filter; not routed, nothing is in it.
// The host turns the side-chain (FILTER INPUT) off.
void sideChainOff(BassStationProcessor &p)
{
	auto layout = p.getBusesLayout();
	layout.inputBuses.getReference(0) = juce::AudioChannelSet::disabled();
	p.setBusesLayout(layout);
}

void testFilterInput()
{
	std::printf("FILTER INPUT\n");
	auto level = [](bool routed) {
		auto p = unit();
		if (routed)
			p->enableAllBuses();
		std::vector<float> out;
		juce::MidiBuffer midi;
		const int blocks = int(kRate * 0.6) / kBlock;
		for (int b = 0; b < blocks; ++b) {
			juce::AudioBuffer<float> block(2, kBlock);
			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < kBlock; ++i)
					block.setSample(ch, i, 0.5f * std::sin(2 * juce::MathConstants<float>::pi * 220.0f * float(b * kBlock + i) / float(kRate)));
			midi.clear();
			if (b == 2)
				midi.addEvent(juce::MidiMessage::noteOn(1, 48, juce::uint8(100)), 0);
			p->processBlock(block, midi);
			for (int i = 0; i < kBlock; ++i)
				out.push_back(block.getSample(0, i));
		}
		return std::make_pair(p->filterInRouted(), rmsDb(out, int(kRate * 0.3), int(out.size())));
	};
	const auto [offRouted, offDb] = level(false);
	const auto [onRouted, onDb] = level(true);
	std::printf("    a note with a 220 Hz sine at the side-chain: %.1f dB not routed, %.1f dB routed\n", offDb, onDb);
	check(!offRouted && onRouted, "plugged in exactly while the host routes the side-chain");
	check(std::fabs(onDb - offDb) > 1.0, "and what it carries plays through the filter");

	// The panel's cable (the bar's FILTER INPUT lit, the rear's plug): in a DAW, once sound comes in
	// on the side-chain, held through silence, out with the bus. Some hosts keep it on with nothing
	// routed.
	{
		auto p = unit();
		p->enableAllBuses();
		run(*p, kBlock * 4);
		const bool silent = !p->filterInPlugged() && p->filterInRouted();
		juce::AudioBuffer<float> block(2, kBlock);
		block.clear();
		block.setSample(1, 17, 0.01f);
		juce::MidiBuffer none;
		p->processBlock(block, none);
		const bool heard = p->filterInPlugged();
		run(*p, kBlock * 4);
		const bool held = p->filterInPlugged();
		sideChainOff(*p);
		run(*p, kBlock);
		check(silent && heard && held && !p->filterInPlugged(),
		      "in a DAW: the side-chain on with nothing in it shows no cable; sound puts it in, held through silence, out with the bus");
	}

	// The standalone app's switch (lemus::StandaloneInputUser): OFF, no cable and the sound as in a
	// DAW with the side-chain off; ON, the app's audio input in EXTERNAL AUDIO INPUT.
	{
		auto d = unit();
		check(!d->standalone(), "in a DAW: no switch");
		bool asked = false, want = false;
		BassStationProcessor s(&g_rom);
		s.connectStandaloneInput([&](bool v) { asked = true, want = v; });
		check(s.standalone() && !s.filterInPlugged(), "standalone: EXTERNAL AUDIO INPUT starts with nothing in it");
		s.setRateAndBufferSizeDetails(kRate, kBlock);
		s.prepareToPlay(kRate, kBlock);
		run(s, int(kRate * 1.0));
		const auto note = Events{{int(0.05 * kRate), juce::MidiMessage::noteOn(1, 48, juce::uint8(100))},
		                         {int(0.4 * kRate), juce::MidiMessage::noteOff(1, 48)}};
		const auto daw = run(*d, int(kRate * 0.6), note), off = run(s, int(kRate * 0.6), note);
		check(daw == off && rmsDb(off, int(kRate * 0.1), int(kRate * 0.4)) > -40, "OFF: sample for sample as in a DAW with the side-chain off");
		s.setStandaloneInput(true);
		check(asked && want, "the switch asks the app for its audio input");
		s.standaloneInputChanged(true);
		check(s.filterInPlugged(), "and shows the cable once it's in");
		s.setStandaloneInput(false);
		check(asked && !want, "and again to close it");
		s.standaloneInputChanged(false);
		check(!s.filterInPlugged(), "OFF again: the jack empty");
	}
}

// MIDI OUT: the firmware's bytes leave the plugin as messages, a knob as its controller.
void testMidiOut()
{
	std::printf("MIDI OUT\n");
	auto p = unit();
	set(*p, "frequency", 0.15f);
	run(*p, int(kRate * 0.5));
	int ccs = 0, notes = 0;
	for (const auto &[at, m] : g_trace.midiOut) {
		ccs += m.isController() ? 1 : 0;
		notes += m.isNoteOnOrOff() ? 1 : 0;
	}
	std::printf("    %d messages, %d controllers%s\n", int(g_trace.midiOut.size()), ccs,
	            g_trace.midiOut.empty() ? "" : (", first " + g_trace.midiOut.front().second.getDescription()).toRawUTF8());
	check(ccs > 0, "turning FREQUENCY sends its controller");
	check(notes == 0, "and no notes of its own");
	run(*p, int(kRate * 1.0), note(48, 0.1, 0.6));
	bool echoed = false;
	for (const auto &[at, m] : g_trace.midiOut)
		echoed = echoed || m.isNoteOn();
	std::printf("    a note played in: %s\n", echoed ? "sent on" : "not sent on");
}

// A Save All's worth of Novation's SysEx: the unit's biggest dump (SAVE mode, type Ar, user guide
// p.9), one message of 4,096 bytes as v1.5 sends it, the 2 KB EEPROM as nibbles (docs/firmware.md).
// Its type pair 7F 7F is none the firmware has a use for, so the EEPROM is left alone. Every byte
// goes on the line, so a note sent after it sounds once the cable has carried it all, about 1.3 s
// later. A note alone first, for its own latency.
void testLongSysEx()
{
	std::printf("A long SysEx\n");
	auto onset = [](const Events &before, bool *kept = nullptr) {
		auto p = unit();
		const auto start = p->machineForTests().saveEeprom();
		auto ev = before;
		ev.push_back({0, juce::MidiMessage::noteOn(1, 48, juce::uint8(100))});
		const auto out = run(*p, int(kRate * 2.0), ev);
		if (kept != nullptr)
			*kept = p->machineForTests().saveEeprom() == start;
		size_t at = 0;
		while (at < out.size() && std::fabs(out[at]) <= 0.001f)
			++at;
		return double(at) / kRate;
	};
	std::vector<uint8_t> d(4094, 0x00);
	d[0] = 0x00, d[1] = 0x20, d[2] = 0x29, d[3] = 0x01, d[4] = 0x7f, d[5] = 0x7f;
	const auto big = juce::MidiMessage::createSysExMessage(d.data(), int(d.size()));
	bool kept = false;
	const double plain = onset({}), sec = onset({{0, big}}, &kept), expect = big.getRawDataSize() * 10 / 31250.0 + plain;
	std::printf("    a note alone at %.1f ms; after %d bytes of SysEx at %.3f s (the cable's time and the note's own: %.3f s)\n", plain * 1000,
	            big.getRawDataSize(), sec, expect);
	check(big.getRawDataSize() == 4096 && std::fabs(sec - expect) < 0.5,
	      "a note after a Save All's worth of Novation SysEx isn't lost: it sounds once the SysEx is through");
	check(kept, "and the EEPROM is left alone");
}

// A plugin load isn't a power-on: a session reopens the unit as it was, the knob just turned (not
// written to a program) and the mode included, and it runs on as the unit it was saved from.
void testWarmSession()
{
	std::printf("Warm session\n");
	auto a = unit();
	const int vcfBefore = a->machineForTests().frame().dac[bsrack::kVcfCv];
	set(*a, "frequency", 0.15f); // moved more than the soft takeover's few codes: the firmware takes it
	run(*a, int(kRate * 0.5));
	const int vcfEdited = a->machineForTests().frame().dac[bsrack::kVcfCv];
	a->setButton(bsrack::kMode, true);
	run(*a, int(kRate * 0.1));
	a->setButton(bsrack::kMode, false);
	run(*a, int(kRate * 0.3));
	std::printf("    VCF code %03X before the knob, %03X after\n", vcfBefore, vcfEdited);
	juce::MemoryBlock state;
	a->getStateInformation(state);
	BassStationProcessor b(&g_rom);
	b.setRateAndBufferSizeDetails(kRate, kBlock);
	b.prepareToPlay(kRate, kBlock);
	b.setStateInformation(state.getData(), int(state.getSize()));
	check(b.machineForTests().snapshot() == a->machineForTests().snapshot(), "a session brings back the whole unit (CPU, RAM, timers, board)");
	run(*a, int(kRate * 0.5));
	run(b, int(kRate * 0.5));
	const auto da = a->display(), db = b.display();
	check(db.midiRx && !db.program && db.digits == da.digits, "in the mode it was in (MIDI RX CH), the display as it was");
	check(vcfEdited != vcfBefore && int(b.machineForTests().frame().dac[bsrack::kVcfCv]) == vcfEdited,
	      "the knob's edit still sounding: not booted from the EEPROM");
	check(b.machineForTests().snapshot() == a->machineForTests().snapshot(), "and it runs on exactly as the unit it was saved from");

	// saved without its ROM (nothing ran): the session boots when the ROM is there
	BassStationProcessor none(nullptr);
	none.setRateAndBufferSizeDetails(kRate, kBlock);
	none.prepareToPlay(kRate, kBlock);
	run(none, kBlock * 4);
	juce::MemoryBlock bare;
	none.getStateInformation(bare);
	auto c = unit();
	c->setStateInformation(bare.getData(), int(bare.getSize()));
	run(*c, int(kRate * 1.0));
	const auto dc = c->display();
	check(dc.program && digitsLit(dc) >= 4, "a session saved without the ROM boots once the ROM is there");
}

void testSleep()
{
	std::printf("Sleep\n");
	auto p = unit();
	set(*p, "release", 0.0f);
	const auto out = run(*p, int(kRate * 4.0), note(48, 0.1, 0.5));
	check(p->asleep(), "asleep once the note has died away");
	bool zeros = true;
	for (int i = int(3.5 * kRate); i < int(4.0 * kRate); ++i)
		zeros = zeros && out[size_t(i)] == 0.0f;
	check(zeros, "with exact zeros");
	const auto again = run(*p, int(kRate * 0.3), note(48, 0.05, 0.4));
	check(!p->asleep(), "a note wakes it");
	check(rmsDb(again, int(0.15 * kRate), int(0.3 * kRate)) > -40, "and it sounds");
	check(finite(again), "finite after waking");
}

void testLong()
{
	std::printf("Long run\n");
	auto p = unit();
	Events ev;
	for (int i = 0; i < 40; ++i)
		for (auto &e : note(30 + (i * 7) % 40, i * 0.5, i * 0.5 + 0.3))
			ev.push_back(e);
	set(*p, "resonance", 1.0f);
	set(*p, "frequency", 0.9f);
	const auto out = run(*p, int(kRate * 22), ev);
	check(finite(out), "22 s of notes at full resonance: finite and in range");
	check(rmsDb(out, 0, int(out.size())) > -60, "and it sounds");
}

void testStress()
{
	std::printf("Random settings\n");
	std::mt19937 rng(1);
	std::uniform_real_distribution<float> u(0, 1);
	bool ok = true;
	for (int trial = 0; trial < 16 && ok; ++trial) {
		auto p = unit();
		for (auto *param : p->getParameters())
			param->setValueNotifyingHost(u(rng));
		Events ev;
		for (int k = 0; k < 6; ++k) {
			const int n = 24 + int(u(rng) * 60);
			const double on = u(rng) * 1.5;
			for (auto &e : note(n, on, on + 0.05 + u(rng)))
				ev.push_back(e);
		}
		ev.push_back({int(0.5 * kRate), juce::MidiMessage::pitchWheel(1, int(u(rng) * 16383))});
		ev.push_back({int(0.7 * kRate), juce::MidiMessage::controllerEvent(1, 1, int(u(rng) * 127))});
		ok = finite(run(*p, int(kRate * 2.5), ev));
	}
	check(ok, "16 random patches with notes, bends and the mod wheel stay finite");
}

// The brand marks a ROM folder has for the places panel.json lists (artwork/bsrack/<place>.svg),
// as the host finds them.
lemus::Artwork artworkFrom(const juce::File &folder)
{
	const auto v = juce::JSON::parse(juce::String::fromUTF8(BSRackPanel::panel_json, BSRackPanel::panel_jsonSize));
	lemus::ArtworkSpec spec;
	spec.name = "bsrack.svg";
	spec.plugin = "no-mono-bsr";
	for (const auto &l : *v["logos"].getArray())
		spec.places.push_back({l["place"].toString(), l["mark"].toString(), l["label"].toString(), float(double(l["box"][2])), float(double(l["box"][3]))});
	lemus::RomSet roms;
	lemus::romfolder::addArtwork(roms, spec, lemus::romfolder::findAllArtwork(folder, spec));
	return lemus::Artwork::load(roms, spec);
}

// Automation and programs (forum t/79): a knob turned on the panel reaches the host as one gesture
// around its changes, as a host needs to record it; the host moving the parameter (automation
// playing) turns the pot and the firmware takes it (FILTER FREQUENCY's VCF code follows). A
// program change leaves the knobs where they are and the program's own values playing until a
// knob moves (soft takeover, as on the unit: more than 5 codes from the reading it last acted on).
void testAutomation()
{
	std::printf("Automation and programs\n");
	auto p = unit();
	struct Spy final : juce::AudioProcessorListener {
		std::string seq;
		int index = -1;
		void audioProcessorParameterChanged(juce::AudioProcessor *, int i, float) override
		{
			seq += 'c';
			index = i;
		}
		void audioProcessorChanged(juce::AudioProcessor *, const ChangeDetails &) override {}
		void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor *, int) override { seq += 'b'; }
		void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor *, int) override { seq += 'e'; }
	} spy;
	p->addListener(&spy);
	bsrack::HardwareView v(*p);
	v.setBounds(0, 0, bsrack::HardwareView::kWidth, bsrack::HardwareView::kHeight);
	auto *freq = p->params().getParameter("frequency");
	const float before = freq->getValue();
	const juce::Point<float> at(310.47f * bsrack::HardwareView::kPxPerMm, 14.03f * bsrack::HardwareView::kPxPerMm); // panel.json's FREQUENCY
	auto src = juce::Desktop::getInstance().getMainMouseSource();
	auto ev = [&](juce::Point<float> pos, bool dragged) {
		const auto now = juce::Time::getCurrentTime();
		return juce::MouseEvent(src, pos, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &v, &v, now, at, now, 1, dragged);
	};
	v.mouseDown(ev(at, false));
	for (int i = 1; i <= 8; ++i)
		v.mouseDrag(ev(at - juce::Point<float>(0, 5.0f * float(i)), true));
	v.mouseUp(ev(at - juce::Point<float>(0, 40), true));
	p->removeListener(&spy);
	check(spy.seq == "bcccccccce" && spy.index == freq->getParameterIndex() && freq->getValue() > before + 0.15f,
	      ("a knob turned on the panel: one gesture around its changes (" + spy.seq + ")").c_str());

	auto vcf = [&] { return int(p->machineForTests().frame().dac[bsrack::kVcfCv]); };
	auto automate = [&](float to) { // a host's automation: the value moved a little each block
		const float from = freq->getValue();
		for (int k = 1; k <= 20; ++k) {
			freq->setValueNotifyingHost(from + (to - from) * float(k) / 20.0f);
			run(*p, kBlock);
		}
		run(*p, int(kRate * 0.2));
		return vcf();
	};
	const int low = automate(0.2f), high = automate(0.8f);
	check(high < low - 400, ("automation turns the pot and the firmware takes it (VCF code " + std::to_string(low) + " at 0.2, " +
	                         std::to_string(high) + " at 0.8)").c_str());

	const float knob = freq->getValue();
	const int playing = vcf();
	p->setButton(bsrack::kKeyPlus, true);
	run(*p, int(kRate * 0.1));
	p->setButton(bsrack::kKeyPlus, false);
	run(*p, int(kRate * 0.3));
	const int program = vcf();
	check(freq->getValue() == knob && program != playing,
	      ("+ recalls the next program: its own filter (VCF code " + std::to_string(playing) + " -> " + std::to_string(program) +
	       "), the knob left where it was").c_str());
	run(*p, int(kRate * 0.3));
	const int still = vcf();
	check(still == program, "and keeps it while the knob is left alone");
	const int moved = automate(knob - 0.3f);
	check(moved != program, ("moved, the knob takes over (VCF code " + std::to_string(moved) + ")").c_str());
}

void testPanel(const juce::File &dir, lemus::Artwork artwork)
{
	std::printf("Panel\n");
	if (!artwork.marks().empty())
		std::printf("    artwork: %d marks\n", int(artwork.marks().size()));
	auto p = unit(std::move(artwork));
	{
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		check(ed != nullptr && ed->getWidth() > 0, "the editor opens");
	}
	bsrack::HardwareView v(*p);
	v.setBounds(0, 0, bsrack::HardwareView::kWidth, bsrack::HardwareView::kHeight);
	check(v.controlCount() == 44 && v.unmappedControls() == 0, "44 controls (18 knobs, 12 switches, 14 keys), each with its parameter or button");

	// the computer keys: the keypad by place, AUDITION and MODE by letter, Space left to the host
	check(v.typeForTests(juce::KeyPress('7')) && v.keyDown(bsrack::kKey7), "7 presses the keypad's 7");
	check(v.typeForTests(juce::KeyPress('a', {}, 'a')) && v.keyDown(bsrack::kAudition), "A presses AUDITION/DEMO");
	check(!v.typeForTests(juce::KeyPress(juce::KeyPress::spaceKey)), "Space goes on to the host");
	v.typeForTests(juce::KeyPress(juce::KeyPress::escapeKey));
	check(!v.keyDown(bsrack::kKey7) && !v.keyDown(bsrack::kAudition), "Escape lets go of them");
	run(*p, int(kRate * 0.3));

	dir.createDirectory();
	auto shot = [&](const char *name) {
		v.timerCallbackForTests();
		juce::Image img(juce::Image::ARGB, v.getWidth() * 2, v.getHeight() * 2, true);
		{
			juce::Graphics g(img);
			g.addTransform(juce::AffineTransform::scale(2.0f));
			v.paintEntireComponent(g, true);
		}
		const auto file = dir.getChildFile(name);
		file.deleteFile();
		juce::FileOutputStream out(file);
		juce::PNGImageFormat().writeImageToStream(img, out);
	};
	shot("panel.png"); // as it boots: program 00 shown, every switch where a new unit has it
	v.hoverForTests("frequency");
	shot("tip-frequency.png");
	v.hoverForTests("lfo_shape");
	shot("tip-lfo-shape.png");
	v.hoverForTests("audition");
	shot("tip-audition.png");
	v.hoverForTests("");
	// the display on another program: + three times
	for (int i = 0; i < 3; ++i) {
		p->setButton(bsrack::kKeyPlus, true);
		run(*p, int(kRate * 0.1));
		p->setButton(bsrack::kKeyPlus, false);
		run(*p, int(kRate * 0.2));
	}
	shot("program-03.png");
	// every switch in another position
	for (int s = 0; s < bsrack::kSwitches; ++s) {
		auto *param = p->params().getParameter(BassStationProcessor::switchId(s));
		const int n = bsrack::kSwitchPositions[size_t(s)];
		const int pos = juce::roundToInt(param->convertFrom0to1(param->getValue()));
		param->setValueNotifyingHost(param->convertTo0to1(float((pos + 1) % n)));
	}
	// and the knobs turned, so their pointers show
	for (int k = 0; k < bsrack::kPots; ++k)
		p->params().getParameter(BassStationProcessor::potId(k))->setValueNotifyingHost(float(k % 6) / 5.0f);
	run(*p, int(kRate * 0.3));
	shot("switches-moved.png");
	// MODE: MIDI RX CH, its LED and the channel
	p->setButton(bsrack::kMode, true);
	run(*p, int(kRate * 0.1));
	p->setButton(bsrack::kMode, false);
	run(*p, int(kRate * 0.3));
	shot("mode-midi-rx.png");
	{
		// the cost of a whole repaint at 1x (the timer repaints only the display and LEDs while they
		// alone change)
		juce::Image img(juce::Image::ARGB, v.getWidth(), v.getHeight(), true);
		const auto t0 = juce::Time::getMillisecondCounterHiRes();
		for (int i = 0; i < 20; ++i) {
			juce::Graphics g(img);
			v.paintEntireComponent(g, true);
		}
		std::printf("    a whole repaint: %.1f ms\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 20);
	}
	v.showHelpForTests(true);
	shot("keys.png");
	v.showHelpForTests(false);
	// the rear: no cable while nothing is routed to the side-chain, one in EXTERNAL AUDIO INPUT once it is
	v.showRear(true);
	check(v.rearShown() && !p->filterInRouted(), "REAR turns it round, EXTERNAL AUDIO INPUT empty while nothing is routed");
	shot("rear.png");
	p->enableAllBuses();
	run(*p, kBlock * 2);
	check(p->filterInRouted(), "the side-chain routed: a cable in EXTERNAL AUDIO INPUT");
	{
		juce::AudioBuffer<float> block(2, kBlock);
		block.clear();
		block.setSample(0, 7, 0.01f);
		juce::MidiBuffer none;
		p->processBlock(block, none);
	}
	check(p->filterInPlugged(), "and drawn once sound comes in");
	shot("rear-cable.png");
	v.showRear(false);
	sideChainOff(*p);
	run(*p, kBlock);

	// the standalone app: FILTER INPUT on the bar is the switch, and so is the rear's jack; a DAW's
	// FILTER INPUT reports only
	{
		auto src = juce::Desktop::getInstance().getMainMouseSource();
		BassStationProcessor a(&g_rom);
		int asks = 0;
		a.connectStandaloneInput([&](bool on) { ++asks, a.standaloneInputChanged(on); });
		a.setRateAndBufferSizeDetails(kRate, kBlock);
		a.prepareToPlay(kRate, kBlock);
		run(a, int(kRate * 1.0));
		bsrack::HardwareView av(a);
		av.setBounds(0, 0, bsrack::HardwareView::kWidth, bsrack::HardwareView::kHeight);
		auto click = [&](juce::Component &c, juce::Point<float> pos) {
			const auto now = juce::Time::getCurrentTime();
			const juce::MouseEvent e(src, pos, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &c, &c, now, pos, now, 1, false);
			c.mouseDown(e);
			c.mouseUp(e);
		};
		const juce::Point<float> pill(lemus::panel::Bar::kLeft + 8, float(bsrack::HardwareView::kPanelHeight + bsrack::HardwareView::kBarHeight / 2));
		auto appShot = [&](const char *name) {
			av.timerCallbackForTests();
			juce::Image img(juce::Image::ARGB, av.getWidth() * 2, av.getHeight() * 2, true);
			{
				juce::Graphics g(img);
				g.addTransform(juce::AffineTransform::scale(2.0f));
				av.paintEntireComponent(g, true);
			}
			const auto file = dir.getChildFile(name);
			file.deleteFile();
			juce::FileOutputStream out(file);
			juce::PNGImageFormat().writeImageToStream(img, out);
		};
		appShot("app-off.png");
		click(av, pill);
		const bool in = a.filterInPlugged();
		appShot("app-on.png");
		click(av, pill);
		check(asks == 2 && in && !a.filterInPlugged(), "standalone: a click on FILTER INPUT in the bar plugs your audio input in, another pulls it out");
		av.showRear(true);
		const juce::Point<float> jack = juce::Point<float>(297.9f, 31.5f) * bsrack::HardwareView::kPxPerMm; // panel.json's filter_in, from the rear's origin
		const auto doc = juce::JSON::parse(juce::String::fromUTF8(BSRackPanel::panel_json, BSRackPanel::panel_jsonSize));
		const auto &plate = doc["rear"]["plate"];
		const juce::Point<float> origin((float(double(doc["width"])) - float(double(plate[0]))) / 2, (float(double(doc["height"])) - float(double(plate[1]))) / 2);
		click(av, jack + origin * bsrack::HardwareView::kPxPerMm);
		const bool rearIn = a.filterInPlugged();
		appShot("app-rear-on.png");
		click(av, jack + origin * bsrack::HardwareView::kPxPerMm);
		check(asks == 4 && rearIn && !a.filterInPlugged(), "and so does a click on the rear's EXTERNAL AUDIO INPUT");
		appShot("app-rear-off.png");
		const bool wasPlugged = p->filterInPlugged();
		click(v, pill);
		check(!wasPlugged && !p->filterInPlugged() && !p->standalone(), "in a DAW a click on FILTER INPUT changes nothing (the DAW routes it)");
	}
	std::printf("  snapshots in %s\n", dir.getFullPathName().toRawUTF8());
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

// MIDI OUT (common_gotchas.md, "A long SysEx lost at MIDI OUT"). The unit's biggest message is its
// Save All (SAVE mode, type Ar, user guide p.9), one SysEx of the 2 KB EEPROM as nibbles: past 4 KB,
// so the plugin used to cut it at its 4,096-byte buffer. MODE SELECT four times to SAVE, - twice for
// Ar, + sends it, and the host gets it whole, with nothing else.
void testSaveAllOut()
{
	std::printf("MIDI OUT: a long SysEx\n");
	{
		auto p = unit();
		checkLongSysExOut([&](const uint8_t *b, size_t n, juce::MidiBuffer &m) { p->midiOutBytes(b, n, m); }, 65535, true, RealTimeOut::LeftOut);
	}
	auto p = unit();
	const auto press = [&](int button) {
		p->setButton(button, true);
		run(*p, int(kRate * 0.1));
		p->setButton(button, false);
		run(*p, int(kRate * 0.3));
	};
	for (int i = 0; i < 4; ++i)
		press(bsrack::kMode);
	const bool save = p->display().save;
	press(bsrack::kKeyMinus);
	press(bsrack::kKeyMinus);
	p->setButton(bsrack::kKeyPlus, true);
	run(*p, int(kRate * 0.1));
	p->setButton(bsrack::kKeyPlus, false);
	MidiEvents out;
	for (int k = 0; k < 6; ++k) {
		run(*p, int(kRate * 0.5));
		for (const auto &[at, m] : g_trace.midiOut)
			out.emplace_back(m.getRawData(), m.getRawData() + m.getRawDataSize());
	}
	const auto eeprom = p->machineForTests().saveEeprom();
	size_t size = 0;
	int sysex = 0, others = 0;
	for (const auto &e : out)
		if (e[0] == 0xf0) {
			++sysex;
			size = e.size();
			check(e.back() == 0xf7 && std::all_of(e.begin() + 1, e.end() - 1, [](uint8_t b) { return b < 0x80; }), "the Save All is F0 to F7, data bytes only between");
		} else
			++others;
	std::printf("    SAVE %s; %d SysEx (%zu bytes), %d others; the EEPROM %zu bytes\n", save ? "lit" : "not lit", sysex, size, others, eeprom.size());
	check(save && sysex == 1 && size > 4096 && size >= 2 * eeprom.size() && others == 0, "SAVE, Ar, +: the Save All reaches the host as one SysEx, past 4 KB, with nothing else");
}

// A DAW: its tempo, and its place as it plays.
struct Daw final : juce::AudioPlayHead {
	bool playing = false;
	double ppq = 0, bpm = 120;
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo i;
		i.setIsPlaying(playing);
		i.setPpqPosition(ppq);
		i.setBpm(bpm);
		i.setTimeSignature(TimeSignature{4, 4});
		return i;
	}
};

template <typename View>
void clickSync(View &view)
{
	const auto at = view.syncPillForTests();
	const auto now = juce::Time::getCurrentTime();
	view.mouseDown({juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &view, &view, now, at, now, 1, false});
}

// A session as one saved before it had SYNC.
template <typename P>
juce::MemoryBlock withoutSync(P &p)
{
	juce::MemoryBlock state;
	p.getStateInformation(state);
	const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
	juce::XmlElement *sync = nullptr;
	for (auto *e : xml->getChildIterator())
		if (e->getStringAttribute("id") == "host_sync")
			sync = e;
	check(sync != nullptr, "SYNC is saved");
	if (sync != nullptr)
		xml->removeChildElement(sync, true);
	juce::AudioProcessor::copyXmlToBinary(*xml, state);
	return state;
}

// SYNC: the DAW as MIDI clock (host/TempoSync.h), for a sound whose LFO goes by it.
void testSync()
{
	std::printf("SYNC\n");
	auto p = unit();
	check(p->synced() && p->getLatencySamples() == 0, "on in a new instance, and no latency");
	Daw daw;
	p->setPlayHead(&daw);
	int64_t count = 0;
	bool lit = false;
	std::vector<double> flashes, times; // the LFO SPEED LED's changes, one an LFO cycle, in the DAW's beats and in seconds
	auto play = [&](BassStationProcessor &x, double seconds, juce::MidiBuffer first = {}) {
		constexpr int kStep = 47; // (48 would go with the firmware's 4 ms round, and every STOP land at the same places in it)
		std::vector<float> out;
		for (int b = 0; b < int(seconds * kRate / kStep); ++b, count += kStep) {
			juce::AudioBuffer<float> block(2, kStep);
			block.clear();
			juce::MidiBuffer midi;
			if (b == 0)
				midi = first;
			x.processBlock(block, midi);
			out.insert(out.end(), block.getReadPointer(0), block.getReadPointer(0) + kStep);
			if (daw.playing)
				daw.ppq += kStep / kRate * daw.bpm / 60;
			const bool now = x.display().lfo;
			if (now != lit) {
				flashes.push_back(daw.ppq);
				times.push_back(double(count + kStep) / kRate);
			}
			lit = now;
		}
		return out;
	};
	const auto midi = [](std::initializer_list<juce::MidiMessage> all) {
		juce::MidiBuffer b;
		for (const auto &m : all)
			b.addEvent(m, 0);
		return b;
	};
	// a sound with MIDI/LFO CLK off, as every factory one, is played as without SYNC
	const auto plain = [&](bool synced) {
		auto x = unit();
		set(*x, "host_sync", synced ? 1.0f : 0.0f);
		x->setPlayHead(&daw);
		daw.playing = true, daw.ppq = 0;
		auto out = play(*x, 1.0, midi({juce::MidiMessage::noteOn(1, 40, uint8_t(100))}));
		daw.playing = false;
		const auto more = play(*x, 0.5);
		out.insert(out.end(), more.begin(), more.end());
		x->setPlayHead(nullptr);
		return out;
	};
	check(plain(true) == plain(false), "a sound with MIDI/LFO CLK off plays as it does without SYNC, to the last bit");

	// program 40 with MIDI/LFO CLK at 24, the LFO on the filter
	auto eeprom = p->machineForTests().saveEeprom();
	eeprom[11] = 0xff;
	eeprom[31] = 24;
	eeprom[0x7fd] = 40;
	p->machineForTests().loadEeprom(eeprom);
	run(*p, int(kRate));
	for (const double bpm : {120.0, 174.0, 63.0}) {
		daw.bpm = bpm;
		daw.playing = true;
		daw.ppq = 8.3; // (inside a bar: the LFO starts on the 16th, and again on the next bar line)
		play(*p, 3.9 * 60 / bpm);
		flashes.clear();
		play(*p, 8 * 60 / bpm);
		daw.playing = false;
		double least = 1e9, most = -1e9;
		for (const double f : flashes) {
			const double ms = (f - std::round(f)) * 60000 / bpm;
			least = std::min(least, ms), most = std::max(most, ms);
		}
		std::printf("    %.0f BPM: %zu LFO cycles in 8 beats, %.1f to %.1f ms after the beat\n", bpm, flashes.size(), least, most);
		check(flashes.size() == 8 && least > -2 && most < 8, "an LFO cycle a beat, on the beat");
		play(*p, 0.5);
		times.clear();
		play(*p, 6);
		const double each = times.size() > 2 ? (times.back() - times.front()) / double(times.size() - 1) : 0;
		check(each > 0 && std::abs(each - 60 / bpm) > 0.02, ("with the DAW stopped the LFO runs at its own speed, " + juce::String(each, 2) + " s a cycle").toRawUTF8());
	}

	// a session saved as the DAW played: the LFO waits for the next clock, as with the cable pulled, and goes on with it
	{
		daw.playing = true;
		play(*p, 1);
		juce::MemoryBlock state;
		p->getStateInformation(state);
		daw.playing = false;
		play(*p, 0.5);
		BassStationProcessor again(&g_rom);
		again.setPlayHead(&daw);
		again.setStateInformation(state.getData(), int(state.getSize()));
		again.prepareToPlay(kRate, 48);
		times.clear();
		play(again, 5);
		check(again.synced() && times.size() <= 1, "a session saved as the DAW played opens with its LFO waiting for the clock");
		daw.playing = true;
		play(again, 5);
		daw.playing = false;
		check(times.size() > 4, "and it runs from the next Play on");
		again.setPlayHead(nullptr);
	}

	// v1.5 hangs at 1 STOP in 20 or so with the LFO on MIDI clock (docs/firmware.md, "A STOP can hang v1.5"), and so does this:
	// from the DAW's transport as from a MIDI clock that comes in
	juce::MemoryBlock whole;
	p->getStateInformation(whole);
	for (const bool synced : {true, false}) {
		BassStationProcessor q(&g_rom);
		q.setPlayHead(&daw);
		q.setStateInformation(whole.getData(), int(whole.getSize()));
		q.prepareToPlay(kRate, 48);
		set(q, "host_sync", synced ? 1.0f : 0.0f);
		std::mt19937 random(1);
		const auto some = [&](int from, int to) { return from + int(random() % uint32_t(to - from + 1)); };
		int stops = 0;
		for (bool plays = true; plays && stops < 400;) {
			const int note = some(36, 84);
			const auto on = juce::MidiMessage::noteOn(1, note, uint8_t(100)), wheel = juce::MidiMessage::controllerEvent(1, 1, some(36, 84));
			daw.playing = true;
			if (synced)
				play(q, some(100, 300) / 1000.0, midi({on, wheel}));
			else {
				play(q, 0.021, midi({on, wheel, juce::MidiMessage::midiStart(), juce::MidiMessage::midiClock()}));
				for (int c = 0; c < 8; ++c)
					play(q, some(100, 300) / 8000.0, midi({juce::MidiMessage::midiClock()}));
			}
			daw.playing = false;
			play(q, 0.02, synced ? juce::MidiBuffer() : midi({juce::MidiMessage::midiStop()}));
			play(q, 0.05, midi({juce::MidiMessage::noteOff(1, note)}));
			++stops;
			times.clear();
			const auto out = play(q, 0.4, midi({juce::MidiMessage::noteOn(1, 48, uint8_t(100))}));
			plays = rmsDb(out, int(0.2 * kRate), int(out.size())) > -40 && times.size() > 1; // (it may hang with a note on)
			play(q, 0.05, midi({juce::MidiMessage::noteOff(1, 48)}));
		}
		std::printf("    %d Stops until it hung\n", stops);
		check(stops > 1 && stops < 400, synced ? "the DAW's Stop can hang it, as v1.5 does" : "and so can a STOP on MIDI, with SYNC off");
		q.setPlayHead(nullptr);
	}

	const auto before = withoutSync(*p);
	BassStationProcessor old(&g_rom);
	old.prepareToPlay(kRate, kBlock);
	old.setStateInformation(before.getData(), int(before.getSize()));
	check(!old.synced(), "a session from before it had SYNC loads with it off");
	bsrack::HardwareView view(old);
	clickSync(view);
	check(old.synced(), "a click on SYNC turns it on");
	p->setPlayHead(nullptr);
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	if (!juce::File(BSRACK_ROM).loadFileAsData(g_rom)) {
		std::printf("No ROM at %s: skipped.\n", BSRACK_ROM);
		return 0;
	}
	const bool panel = argc > 1 && std::strcmp(argv[1], "--panel") == 0;
	if (argc > 1 && std::strcmp(argv[1], "--automation") == 0) { // tools: the automation checks alone
		testAutomation();
		std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
		return g_failures == 0 ? 0 : 1;
	}
	testReadouts();
	testBoot();
	testMidi();
	testButtons();
	testSession();
	testWarmSession();
	testMidiOut();
	testLongSysEx();
	testSaveAllOut();
	testFilterInput();
	testSleep();
	testLong();
	testStress();
	testSync();
	if (panel) {
		// --panel [DIR] [--artwork FOLDER]
		juce::String dirName = "bsrack-panel";
		lemus::Artwork artwork;
		for (int i = 2; i < argc; ++i) {
			if (std::strcmp(argv[i], "--artwork") == 0 && i + 1 < argc)
				artwork = artworkFrom(juce::File::getCurrentWorkingDirectory().getChildFile(argv[++i]));
			else
				dirName = argv[i];
		}
		testPanel(juce::File::getCurrentWorkingDirectory().getChildFile(dirName), std::move(artwork));
	}
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
