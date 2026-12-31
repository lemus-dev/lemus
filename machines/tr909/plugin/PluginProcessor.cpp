#include "PluginProcessor.h"
#include "tr909/core/factory.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>

using tr909::Machine;
using tr909::Voice;

namespace {
juce::String knobText(float v) { return juce::String(v * 10.0f, 2); }

// The v4.0 firmware keeps its sync mode in bits 0-1 of VV:63 (0 INT, 1 MIDI, 2 DIN); SHIFT + TEMPO
// MODE (TAPE SYNC) steps it INT -> MIDI -> DIN -> INT, while the sequencer is stopped
// (docs/firmware.md).
constexpr int kSyncModeAddr = 0x63;
constexpr int kTempoAddr = 0x30; // VV:30, the tempo value the firmware runs at (docs/firmware.md, "Sync")

// Each voice's trigger line: its latch (9 IC1, 10 IC10) and bit (VoiceBoard::write).
constexpr int kTrigReg[tr909::kVoices] = {9, 9, 9, 9, 9, 10, 10, 10, 10, 10};
constexpr int kTrigBit[tr909::kVoices] = {1, 2, 3, 4, 5, 1, 6, 2, 4, 5};

// The rear panel's MULTI OUT jacks, in the voicing board's order (tr909::Voice): each a mono output
// bus after the main one, off until the host turns it on.
const char *const kJackNames[tr909::kVoices] = {"BD", "SD", "LT", "MT", "HT", "RS", "HC", "HH", "Crash", "Ride"};

} // namespace

const std::vector<TR909Processor::Knob> &TR909Processor::knobs()
{
	static const std::vector<Knob> k = {
		{"bd_tune", "BD Tune", 0.5f},       {"bd_level", "BD Level", 0.75f},     {"bd_attack", "BD Attack", 0.5f},
		{"bd_decay", "BD Decay", 0.5f},     {"sd_tune", "SD Tune", 0.5f},        {"sd_level", "SD Level", 0.75f},
		{"sd_tone", "SD Tone", 0.5f},       {"sd_snappy", "SD Snappy", 0.5f},    {"lt_tune", "LT Tune", 0.5f},
		{"lt_level", "LT Level", 0.75f},    {"lt_decay", "LT Decay", 0.5f},      {"mt_tune", "MT Tune", 0.5f},
		{"mt_level", "MT Level", 0.75f},    {"mt_decay", "MT Decay", 0.5f},      {"ht_tune", "HT Tune", 0.5f},
		{"ht_level", "HT Level", 0.75f},    {"ht_decay", "HT Decay", 0.5f},      {"rs_level", "RS Level", 0.75f},
		{"hc_level", "HC Level", 0.75f},    {"hh_level", "HH Level", 0.75f},     {"ch_decay", "CH Decay", 0.5f},
		{"oh_decay", "OH Decay", 0.5f},     {"cr_level", "Crash Level", 0.75f},  {"cr_tune", "Crash Tune", 0.5f},
		{"rd_level", "Ride Level", 0.75f},  {"rd_tune", "Ride Tune", 0.5f},      {"accent", "Total Accent", 0.5f},
		{"volume", "Master Volume", 0.7f},
	};
	return k;
}

double TR909Processor::tempoBpmOf(int value)
{
	// docs/firmware.md, "Sync": B = 32 + floor(225 v / 256), a 48 ppqn tick of floor(1099138 / B) us:
	// 36.4-290 BPM.
	const int b = 32 + 225 * std::clamp(value, 0, 255) / 256;
	return 60e6 / (48.0 * double(1099138 / b));
}

double TR909Processor::tempoBpm(double v)
{
	// The TEMPO pot (VR601, 50K(B)) across AN0's reference: the A/D code is linear in its rotation.
	// The firmware's value follows the code with a dead band (13FC): it starts at 128, and when the
	// code is two or more counts away it moves to a count short of it. After a power-on that is
	// the code + 1 below 127, the code - 1 above 129, and 128 between.
	const int code = int(std::lround(std::clamp(v, 0.0, 1.0) * 255.0));
	return tempoBpmOf(code <= 126 ? code + 1 : code >= 130 ? code - 1 : 128);
}

double TR909Processor::tempoRotation(double bpm)
{
	// the lowest rotation whose code plays at least `bpm`
	for (int code = 0; code < 256; ++code)
		if (tempoBpm(code / 255.0) >= bpm - 1e-9)
			return code / 255.0;
	return 1.0;
}

int TR909Processor::noteFor(Voice v)
{
	static const int notes[tr909::kVoices] = {36, 38, 43, 47, 50, 37, 39, 42, 49, 51};
	return v < Voice::Count ? notes[size_t(v)] : 36;
}

int TR909Processor::voiceOfNote(int note)
{
	switch (note) {
	case 35: case 36: return int(Voice::BD);
	case 38: case 40: return int(Voice::SD);
	case 41: case 43: return int(Voice::LT);
	case 45: case 47: return int(Voice::MT);
	case 48: case 50: return int(Voice::HT);
	case 37: return int(Voice::RS);
	case 39: return int(Voice::HC);
	case 42: case 44: case 46: return int(Voice::HH);
	case 49: return int(Voice::CR);
	case 51: return int(Voice::RD);
	default: return -1;
	}
}

juce::AudioProcessorValueTreeState::ParameterLayout TR909Processor::createLayout()
{
	using namespace juce;
	auto number = [](const String &t) { return t.retainCharacters("-+.0123456789").getFloatValue(); };
	std::vector<std::unique_ptr<RangedAudioParameter>> p;
	for (const auto &k : knobs())
		p.push_back(std::make_unique<AudioParameterFloat>(
			ParameterID{k.id, 1}, k.name, NormalisableRange<float>(0.0f, 1.0f, 0.0f), k.def,
			AudioParameterFloatAttributes()
				.withStringFromValueFunction([](float v, int) { return knobText(v); })
				.withValueFromStringFunction([number](const String &t) { return jlimit(0.0f, 1.0f, number(t) / 10.0f); })));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"tempo", 1}, "Tempo", NormalisableRange<float>(0.0f, 1.0f, 0.0f), float(tempoRotation(120.0)),
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return String(tempoBpm(v), 1) + " BPM"; })
			.withValueFromStringFunction([number](const String &t) { return float(tempoRotation(number(t) - 0.051)); }))); // (shown to a tenth)
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"sync", 1}, "Sync to Host", false));
	// TM, the clap's trimmer on the voicing board (SERVICE): the travel of its wiper from the -15 V
	// end; by default the calibrated unit's trim, not the notes' 2 Vp-p (README, SERVICE)
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"tm", 1}, "Clap Trim (TM)", NormalisableRange<float>(0.0f, 1.0f, 0.0f), float(factoryTm()),
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return String(v * 100.0f, 1) + " %"; })
			.withValueFromStringFunction([number](const String &t) { return jlimit(0.0f, 1.0f, number(t) / 100.0f); })));
	// BD pitch (SERVICE's PARTS, C14 R27): the pitch the kick settles on, as 909s differ in it (C14 and R27,
	// tr909::setBdPitch); by default the calibrated unit's. A property of the unit, as TM is: not
	// automatable.
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"bdpitch", 1}, "BD Pitch", NormalisableRange<float>(float(tr909::kBdPitchUnitHz), float(tr909::kBdPitchPrintedHz)),
		float(tr909::kBdPitchUnitHz),
		AudioParameterFloatAttributes()
			.withAutomatable(false)
			.withStringFromValueFunction([](float hz, int) { return String(hz, 1) + " Hz"; })
			.withValueFromStringFunction([number](const String &t) { return number(t); })));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"patterns", 1}, "Notes Play Patterns", false, AudioParameterBoolAttributes().withAutomatable(false)));
	return {p.begin(), p.end()};
}

TR909Processor::TR909Processor(const juce::MemoryBlock *firmware, const juce::MemoryBlock *hihat, const juce::MemoryBlock *crash,
                               const juce::MemoryBlock *ride, lemus::Artwork artwork, const juce::MemoryBlock *v1)
	: AudioProcessor([] {
		  auto b = BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true);
		  for (const char *n : kJackNames)
			  b = b.withOutput(n, juce::AudioChannelSet::mono(), false);
		  return b;
	  }()),
	  m_params(*this, nullptr, "TR909", createLayout()), m_artwork(std::move(artwork))
{
	for (const auto &k : knobs())
		m_knobValues.push_back(m_params.getRawParameterValue(k.id));
	m_tempo = m_params.getRawParameterValue("tempo");
	m_accent = m_params.getRawParameterValue("accent");
	m_sync = m_params.getRawParameterValue("sync");
	m_patterns = m_params.getRawParameterValue("patterns");
	m_tm = m_params.getRawParameterValue("tm");
	m_bdPitch = m_params.getRawParameterValue("bdpitch");
	m_bdPitchSet = m_bdPitch->load();

	m_romOk = firmware != nullptr && m_machine.setRom(static_cast<const uint8_t *>(firmware->getData()), firmware->getSize());
	auto rom = [](const juce::MemoryBlock *b) {
		return b != nullptr && b->getSize() == 32768 ? static_cast<const uint8_t *>(b->getData()) : nullptr;
	};
	tr909::SampleRoms roms{rom(hihat), rom(crash), rom(ride)};
	m_samplesOk = {roms.hihat != nullptr, roms.crash != nullptr, roms.ride != nullptr};
	m_board.setSampleRoms(roms);
	setSerial(m_serial);
	if (v1 != nullptr) {
		auto ram = std::make_unique<std::array<uint8_t, Machine::kRamSize>>();
		if (tr909::factoryRam(static_cast<const uint8_t *>(v1->getData()), v1->getSize(), *ram))
			m_factory = std::move(ram);
	}
	if (m_factory) // a new instance is a new 909; a session's own RAM replaces it
		m_machine.setRam(m_factory->data(), m_factory->size());
	warmStart(); // a new instance is a 909 that is on (the board at its operating points: prepare)
	m_queue.reserve(64);
	m_uiMidi.reserve(256);
	m_uiMidiTaken.reserve(256);
	startTimerHz(10);
}

bool TR909Processor::sampleRomLoaded(Voice v) const
{
	switch (v) {
	case Voice::HH: return m_samplesOk[0];
	case Voice::CR: return m_samplesOk[1];
	case Voice::RD: return m_samplesOk[2];
	default: return true;
	}
}

bool TR909Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	for (int b = 1; b < layouts.outputBuses.size(); ++b) {
		const auto &set = layouts.outputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false; // a jack is mono: on a stereo bus, the same on both sides
	}
	return true;
}

tr909::Controls TR909Processor::currentControls() const
{
	static double tr909::Controls::*const fields[] = {
		&tr909::Controls::bdTune,  &tr909::Controls::bdLevel,  &tr909::Controls::bdAttack, &tr909::Controls::bdDecay,
		&tr909::Controls::sdTune,  &tr909::Controls::sdLevel,  &tr909::Controls::sdTone,   &tr909::Controls::sdSnappy,
		&tr909::Controls::ltTune,  &tr909::Controls::ltLevel,  &tr909::Controls::ltDecay,  &tr909::Controls::mtTune,
		&tr909::Controls::mtLevel, &tr909::Controls::mtDecay,  &tr909::Controls::htTune,   &tr909::Controls::htLevel,
		&tr909::Controls::htDecay, &tr909::Controls::rsLevel,  &tr909::Controls::hcLevel,  &tr909::Controls::hhLevel,
		&tr909::Controls::chDecay, &tr909::Controls::ohDecay,  &tr909::Controls::crLevel,  &tr909::Controls::crTune,
		&tr909::Controls::rdLevel, &tr909::Controls::rdTune,   nullptr /* accent: the CPU's */, &tr909::Controls::volume,
	};
	tr909::Controls c;
	for (size_t k = 0; k < m_knobValues.size(); ++k)
		if (fields[k] != nullptr)
			c.*fields[k] = m_knobValues[k]->load();
	// TM at its factory position is the unit's own trim, exactly (the parameter is a float)
	const float tm = m_tm->load();
	c.hcTm = tm == float(factoryTm()) ? -1.0 : double(tm);
	return c;
}

double TR909Processor::factoryTm()
{
	static const double tm = [] { // once: a control's move asks for it on the audio thread
		const auto cal = tr909::unitCalibration();
		const auto it = cal.parts.find("hc.tm");
		return it != cal.parts.end() ? it->second : 0.255;
	}();
	return tm;
}

tr909::Calibration TR909Processor::calibration(int serial, double bdPitchHz)
{
	auto cal = tr909::unitCalibration();
	for (const auto &[k, v] : tr909::revisionParts(serial))
		cal.parts[k] = v;
	tr909::setBdPitch(cal, bdPitchHz);
	return cal;
}

void TR909Processor::setSerial(int serial)
{
	serial = std::max(serial, tr909::kFirstSerial);
	const juce::ScopedLock sl(getCallbackLock()); // between blocks: the circuits are rebuilt
	m_serial = serial;
	m_bdPitchSet = m_bdPitch->load();
	m_board.setCalibration(calibration(serial, m_bdPitchSet));
	m_asleep = false;
}

void TR909Processor::prepareToPlay(double sampleRate, int)
{
	m_rate = sampleRate;
	m_lastControls = currentControls();
	m_board.setControls(m_lastControls);
	m_board.prepare(sampleRate);
	m_asleep = false;
	m_voiceTrig.fill(0);
	m_trigSamples = std::max(1, int(std::lround(0.002 * sampleRate)));
	m_heldMidi.prepare();
	m_events.ensureSize(1 << 20); // their most (all that m_heldMidi holds and the block's own), kept: nothing in processBlock takes memory
	m_ownEvents.ensureSize(1 << 17);
	m_noteEvents.ensureSize(1 << 17);
	m_samples = 0;
	m_latency = juce::roundToInt(kLatencySeconds * sampleRate);
	lemus::MidiClock::Times times;
	times.gap = kStopGap;
	times.ahead = true;
	times.tail = kTailClocks;
	m_clock.prepare(sampleRate, times);
	m_patternLate = tr909::PatternPlayer::late(sampleRate);
	timerCallback();
	m_player.prepare(sampleRate);
	m_notes.prepare(sampleRate, m_patternLate);
	if (m_byNotes) // what a note played is over
		m_player.ready();
}

void TR909Processor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// A firmware just booted or loaded: nothing plays from a note, and the keys are the user's.
void TR909Processor::patternsFresh()
{
	m_byNotes = m_leaving = false; // (the next block starts it, with SYNC on PATTERN)
	m_notes.reset();
	m_player.reset();
	m_player.drive(m_machine, m_keys, -1);
}

// SYNC set to PATTERN, or from it: once a block, first. It has the panel's keys and the 909's MIDI IN from there on, and
// until the 909 is stopped again.
void TR909Processor::patternsOnOff(int n, bool on)
{
	if (m_bootFor > 0) // (the firmware takes no keys and no MIDI yet)
		m_bootFor -= n;
	else if (on && !m_byNotes) {
		syncFresh(m_running); // (HOST's keys up)
		patternsFresh();
		m_player.ready();
		m_byNotes = true;
	} else if (!on && m_byNotes && !m_leaving) {
		m_notes.reset();
		m_player.ready();
		m_leaving = true;
	} else if (on)
		m_leaving = false;
	else if (m_leaving && m_player.idle()) {
		syncFresh(false);
		patternsFresh();
		m_toInt = standalone();
	}
}

void TR909Processor::setPower(bool on)
{
	const juce::ScopedLock sl(getCallbackLock()); // between blocks
	if (on == m_powered)
		return;
	if (on)
		boot();
	else
		m_running = false;
	patternsFresh();
	m_powered = on;
}

void TR909Processor::boot()
{
	m_machine.powerOn();
	m_running = false;
	m_powerOn = true;
	m_bootFor = int(kWarmSeconds * m_rate);
}

void TR909Processor::warmStart()
{
	m_machine.powerOn();
	m_running = false;
	if (!m_romOk)
		return;
	// the pots where the knobs are as it boots, so the firmware's TEMPO value is the same after
	// every load (tempoBpm), whatever the knob was before
	m_machine.setTempoPot(m_tempo->load());
	m_machine.setTotalAccentPot(m_accent->load());
	// The firmware's boot (0.6 s from RESET to taking MIDI and keys) run at once, its writes dropped:
	// the latches it leaves are all clear, as the board's operating points have them, and its one
	// pulse on the HH, crash and ride trigger lines (0.4 ms of 3Ch to latch 10) isn't heard.
	m_machine.run(int(kWarmSeconds * Machine::kStateHz));
	// SYNC on (HOST or PATTERN): the sync mode stepped to MIDI in the same run, with runSync's SHIFT + TEMPO MODE
	// macro and its timing, so the 909 follows the host from its first block. Left to runSync, a
	// host that doesn't process a stopped track (Logic) ran the macro during a bounce made right
	// after a project opened, and the start came a 16th or two late (forum t/67).
	for (int k = 0; k < 3 && (m_sync->load() > 0.5f || patterns()) && (m_machine.iram(kSyncModeAddr) & 3) != 1; ++k) {
		auto hold = [&](double ms) { m_machine.run(int(ms / 1000.0 * Machine::kStateHz)); };
		m_machine.setKey(Key::Shift, true);
		hold(40);
		m_machine.setKey(Key::TapeSync, true);
		hold(60);
		m_machine.setKey(Key::TapeSync, false);
		hold(40);
		m_machine.setKey(Key::Shift, false);
		hold(150);
	}
	m_machine.takeMidiOutTimed([](const auto &) {}); // dropped, the room kept for the audio thread
	m_bootFor = 0;
	syncFresh(false);
	patternsFresh();
}

// A firmware just booted (stopped) or loaded (running or not): no start or stop owed to it, no
// macro under way. One loaded running in MIDI sync counts as started by the host, so a host that
// is stopped sends it a stop at the next block, and one that plays starts it again in place.
void TR909Processor::syncFresh(bool running)
{
	m_running = running;
	if (m_syncMacro > 0) { // the keys it holds (runSync's steps): they would stay down
		if (m_syncMacroStep >= 1 && m_syncMacroStep <= 3)
			m_machine.setKey(Key::Shift, false);
		if (m_syncMacroStep == 2)
			m_machine.setKey(Key::TapeSync, false);
		if (m_syncMacroStep == 10)
			m_machine.setKey(Key::StopCont, false);
	}
	m_syncMacro = 0;
	m_syncMacroStep = 0;
	m_loaded = running;
	m_clock.restart(running && (m_machine.iram(kSyncModeAddr) & 3) == 1);
	m_wrapClocks = 0;
	m_sppAt = -1;
}

void TR909Processor::setKey(Key key, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({key, down});
}

void TR909Processor::playNote(int note, int velocity)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_uiMidi.push_back(0x99);
	m_uiMidi.push_back(uint8_t(note & 127));
	m_uiMidi.push_back(uint8_t(std::clamp(velocity, 1, 127)));
}

bool TR909Processor::outputOn(tr909::Voice v) const
{
	const auto *bus = getBus(false, 1 + int(v));
	return bus != nullptr && bus->isEnabled();
}

void TR909Processor::setRam(const std::vector<uint8_t> &ram)
{
	const juce::ScopedLock sl(getCallbackLock()); // between blocks
	m_machine.setRam(ram.data(), ram.size());
	warmStart(); // the CPU starts again from the new memory; the board stays on
}

std::vector<uint8_t> TR909Processor::ram() const
{
	return {m_machine.ram().begin(), m_machine.ram().end()};
}

void TR909Processor::voiceModeNote(int note, int velocity)
{
	// The firmware's way with a MIDI note, without the firmware: the voice's accent DAC set from the
	// velocity, then its trigger high for one panel scan. The v4.0 firmware's velocity-to-code laws,
	// measured by playing it every velocity (tools/compare/real909.py, midi_code), every 8th velocity
	// and straight lines between: the analog voices' rises like its accent curve (velocity 50 gives
	// code 10, its sequencer's normal level, 80 gives 21, its accent), the hats' and cymbals' is
	// straight (code = velocity / 2).
	const int v = voiceOfNote(note);
	if (v < 0 || velocity <= 0)
		return;
	static constexpr int kDac[tr909::kVoices] = {1, 2, 3, 4, 5, 6, 6, 7, 8, 8};
	static constexpr int kAnalog[17] = {2, 3, 4, 5, 6, 8, 10, 12, 14, 17, 21, 27, 33, 41, 49, 57, 63};
	static constexpr int kSampled[17] = {1, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 60, 63};
	const bool sampled = Voice(v) == Voice::HH || Voice(v) == Voice::CR || Voice(v) == Voice::RD;
	const int *law = sampled ? kSampled : kAnalog;
	const int k = std::min(15, velocity / 8);
	const double x0 = 8.0 * k, x1 = k == 15 ? 127.0 : 8.0 * (k + 1);
	const int code = std::clamp(int(std::lround(law[k] + (law[k + 1] - law[k]) * (velocity - x0) / (x1 - x0))), 0, 63);
	m_board.write(kDac[v], uint8_t(code << 1));
	if (Voice(v) == Voice::HH) // CLOSED/OPEN: high for the closed hat
		m_board.write(10, uint8_t((m_board.latch(10) & ~0x08) | (note == 46 ? 0 : 0x08)));
	m_board.write(kTrigReg[v], uint8_t(m_board.latch(kTrigReg[v]) | (1u << kTrigBit[v])));
	m_voiceTrig[size_t(v)] = m_trigSamples;
	m_asleep = false;
}

void TR909Processor::handleMidi(const juce::MidiMessage &m)
{
	if (m.isController()) {
		// The knobs on Roland's TR-8 control changes for the same controls (its MIDI implementation
		// chart): the TR-8's SD DECAY is the 909's TONE, its CH and OH LEVEL the HH LEVEL, its CC and
		// RC the crash and ride. MASTER VOLUME is CC 7. The 909 itself takes no control changes.
		static const std::pair<int, const char *> kMap[] = {
			{20, "bd_tune"}, {21, "bd_attack"}, {23, "bd_decay"}, {24, "bd_level"}, {25, "sd_tune"}, {26, "sd_snappy"},
			{28, "sd_tone"}, {29, "sd_level"}, {46, "lt_tune"}, {47, "lt_decay"}, {48, "lt_level"}, {49, "mt_tune"},
			{50, "mt_decay"}, {51, "mt_level"}, {52, "ht_tune"}, {53, "ht_decay"}, {54, "ht_level"}, {57, "rs_level"},
			{60, "hc_level"}, {62, "ch_decay"}, {63, "hh_level"}, {81, "oh_decay"}, {82, "hh_level"}, {83, "cr_tune"},
			{85, "cr_level"}, {86, "rd_tune"}, {88, "rd_level"}, {71, "accent"}, {7, "volume"},
		};
		for (const auto &[cc, id] : kMap)
			if (m.getControllerNumber() == cc)
				if (auto *p = m_params.getParameter(id))
					p->setValueNotifyingHost(float(m.getControllerValue()) / 127.0f);
		return;
	}
	// Realtime messages from the host are dropped while SYNC makes the clock.
	if ((m.isMidiClock() || m.isMidiStart() || m.isMidiStop() || m.isMidiContinue() || m.isSongPositionPointer())
	    && m_sync->load() > 0.5f)
		return;
	if (m.isActiveSense())
		return;
	if (!m_romOk) {
		if (m.isNoteOn())
			voiceModeNote(m.getNoteNumber(), m.getVelocity());
		return;
	}
	m_machine.midiIn(m.getRawData(), size_t(m.getRawDataSize()));
}

bool TR909Processor::trackPlay() const { return (m_machine.iram(kSyncModeAddr) & 0x80) != 0; }

// The firmware takes a song position only in track play, stopped (VV:63 bit 7, 16FE), and finds it
// in its main loop (1A6E): from the track's first measure (VV:75/76) a measure at a time, 0.27 ms a
// measure, each counted as its pattern's last step in 16ths (a 32nd measure of 16 steps counts 16:
// track 1 of the factory set, tr909plugintest --trackplay). A continue that comes before it has
// done starts the track where it stopped, or a 16th or two behind.
TR909Processor::Locate TR909Processor::locate(int s) const
{
	const auto &ram = m_machine.ram();
	int addr = m_machine.iram(0x75) | m_machine.iram(0x76) << 8;
	const int bank = addr & 0xf000;
	int end = 0xf7f; // the track's last measure: the tracks follow each other from C00, an empty one with no measures
	if (bank >= 0x2000 && bank <= 0x3000) {
		int first = 0xc00;
		for (int t = 0; t < 4; ++t) {
			const size_t at = size_t(bank - 0x2000 + 0xf86 + 0x10 * t);
			const int last = ram[at] | ram[at + 1] << 8;
			if (first == (addr & 0xfff) && last >= first) {
				end = std::min(end, last);
				break;
			}
			first = last + 1;
		}
	}
	int measures = 0, sixteenths = 0;
	for (; sixteenths < s && measures < 896; ++measures, ++addr) {
		if (bank < 0x2000 || bank > 0x3000 || (addr & 0xfff) < 0xc00 || (addr & 0xfff) > end)
			break; // (a cartridge, or past the measures)
		const uint8_t m = ram[size_t(addr - 0x2000)];
		sixteenths += (ram[size_t(bank - 0x2000 + 0xf80 + 8 * (m >> 4) + 2 * ((m >> 2) & 3))] & 15) + 1;
	}
	const bool past = bank >= 0x2000 && bank <= 0x3000 && (addr & 0xfff) > end && sixteenths <= s;
	return {kSppGap + kLocatePerMeasure * measures, past && m_machine.ledLevel(tr909::Machine::Led::Cycle) < 0.25f};
}

// The host's transport as the 909's MIDI clock in SYNC (host/MidiClock.h). In track play a start inside
// the song is the song position F2 (in 16ths) and, once the firmware has found it, a continue FB, as a
// sequencer's MIDI clock out starts a 909. Pattern play ignores F2 and goes on from where it stopped
// (docs/firmware.md, "In"), off the host's steps: there the start is always FA, the pattern from its
// step 1, on the host's bar line. Past the end of a track that doesn't CYCLE there is no start: one left
// the firmware playing a step and stopping at every start after it.
void TR909Processor::runSync(int n, juce::MidiBuffer &events)
{
	if (n == 0) // nothing plays: a key pressed or a start sent now can wait
		return;
	const auto send = [&](int at, std::initializer_list<uint8_t> bytes) { events.addEvent(bytes.begin(), int(bytes.size()), at); };
	const bool wantMidiSync = m_sync->load() > 0.5f && m_romOk;
	const int mode = m_machine.iram(kSyncModeAddr) & 3;
	// Step the firmware's sync mode with SHIFT + TEMPO MODE until it matches (MIDI with SYNC on, INT
	// with it off): 40 ms SHIFT, 60 ms both, 40 ms SHIFT, 150 ms to settle.
	const int target = wantMidiSync ? 1 : 0;
	// Standalone, the sync mode is the player's (TEMPO MODE) once a session's MIDI is back at INT.
	if (m_toInt && mode == 0 && m_syncMacro <= 0)
		m_toInt = false;
	const bool own = standalone() && !wantMidiSync && !m_toInt;
	int ran = std::exchange(m_syncRan, n); // with the keys as they are: this block hasn't yet
	if (m_romOk && !own && m_syncMacro <= 0 && mode != target && !m_running) {
		m_syncMacroStep = 0;
		m_syncMacro = ran = 1; // at once
	}
	if (m_syncMacro > 0) {
		m_syncMacro -= ran;
		if (m_syncMacro <= 0) {
			const double ms = m_rate / 1000.0;
			switch (m_syncMacroStep++) {
			case 0: m_machine.setKey(Key::Shift, true); m_syncMacro = int(40 * ms); break;
			case 1: m_machine.setKey(Key::TapeSync, true); m_syncMacro = int(60 * ms); break;
			case 2: m_machine.setKey(Key::TapeSync, false); m_syncMacro = int(40 * ms); break;
			case 3: m_machine.setKey(Key::Shift, false); m_syncMacro = int(150 * ms); break;
			case 10: m_machine.setKey(Key::StopCont, false); m_syncMacro = int(150 * ms); break;
			default: m_syncMacro = 0; break;
			}
		}
	}
	// a session saved playing on its own clock with SYNC on: stopped, or it would play on past the DAW's Stop
	if (std::exchange(m_loaded, false) && wantMidiSync && mode != target && m_running) {
		m_machine.setKey(Key::StopCont, true);
		m_syncMacroStep = 10;
		m_syncMacro = int(0.06 * m_rate);
	}
	const int64_t blockStart = m_syncSamples;
	m_syncSamples += n;
	// Track play: the clocks that finish a stop (see kTailClocks) when a start follows it at once, a
	// loop's wrap: between the two, or the song position is ignored and the track plays on.
	const auto finishStop = [&] {
		for (; m_wrapClocks > 0; --m_wrapClocks) {
			const int64_t due = m_stopAt + int64_t(std::ceil((kWrapClock + 0.0008 * (kTailClocks - m_wrapClocks)) * m_rate));
			if (due >= blockStart + n)
				break;
			send(int(std::max<int64_t>(0, due - blockStart)), {0xf8});
		}
	};
	// in sync once the macro is over: the mode changes 40 ms into it, but a start while it still
	// holds SHIFT spoils the start after it
	m_clock.block(getPlayHead(), n, wantMidiSync && mode == 1 && m_syncMacro <= 0, isNonRealtime());
	const bool track = trackPlay();
	for (int at = 0; const auto e = m_clock.next(at, track);) {
		at = e.at;
		if (e.what == lemus::MidiClock::Event::Stop) {
			if (track) {
				at = int(std::max<int64_t>(at, m_lastClock + int64_t(std::ceil(kStopAfter * m_clock.each())) - blockStart));
				if (at >= n)
					break; // at the next block
			}
			send(at, {0xfc});
			m_stopAt = blockStart + at;
			m_wrapClocks = track ? kTailClocks : 0;
		} else if (e.what == lemus::MidiClock::Event::Start) {
			const int song = track ? int(std::min<int64_t>(16383, e.sixteenth)) : 0;
			if (song > 0) { // the song position, then the continue once it is found
				if (m_sppAt < 0 || song != m_spp) {
					const auto [seconds, pastEnd] = locate(song);
					if (pastEnd) { // the track has ended there: no start
						m_sppAt = -1;
						m_clock.skip(e, at);
						continue;
					}
					finishStop();
					m_wrapClocks = 0;
					send(at, {0xf2, uint8_t(song & 127), uint8_t((song >> 7) & 127)});
					m_sppAt = blockStart + at;
					m_spp = song;
					m_sppGap = seconds;
				}
				at = int(std::max<int64_t>(at, m_sppAt + int64_t(std::ceil(m_sppGap * m_rate)) - blockStart));
				if (at >= n)
					break; // at the next block
				send(at, {0xfb});
				m_sppAt = -1;
			} else {
				finishStop();
				m_wrapClocks = 0; // (after the start they would count as the pattern's)
				m_sppAt = -1;     // (one under way when the DAW jumped to the top)
				send(at, {0xfa});
			}
		} else {
			send(at, {0xf8});
			m_lastClock = blockStart + at;
		}
		m_clock.sent(e, at);
	}
	if (!m_clock.playing()) { // (it finishes that stop itself)
		m_sppAt = -1;
		m_wrapClocks = 0;
	}
	finishStop();
}

void TR909Processor::renderBoard(float *l, float *r, int n, int offset)
{
	float *jacks[tr909::kVoices];
	bool any = false;
	for (int v = 0; v < tr909::kVoices; ++v) {
		jacks[v] = m_jacks[size_t(v)] ? m_jacks[size_t(v)] + offset : nullptr;
		any = any || jacks[v] != nullptr;
	}
	if (m_asleep && !m_probing) {
		juce::FloatVectorOperations::clear(l, n);
		juce::FloatVectorOperations::clear(r, n);
		for (auto *j : jacks)
			if (j)
				juce::FloatVectorOperations::clear(j, n);
		return;
	}
	m_board.render(l, r, n, any ? jacks : nullptr);
	if (!m_probing)
		return;
	// the scope's rings: the probes and the trigger lines, at the board's rate
	const int frames = n * m_board.factor();
	uint32_t trig = 0;
	for (int v = 0; v < tr909::kVoices; ++v)
		if (m_board.latch(kTrigReg[v]) >> kTrigBit[v] & 1)
			trig |= 1u << v;
	const uint32_t w = m_probeWrite.load(std::memory_order_relaxed);
	for (int c = 0; c <= tr909::VoiceBoard::kProbes; ++c) {
		auto &ring = m_probeRing[size_t(c)];
		const float *src = c < tr909::VoiceBoard::kProbes ? m_board.probeSamples(c) : nullptr;
		for (int i = 0; i < frames; ++i)
			ring[(w + uint32_t(i)) & (kProbeFrames - 1)] = c == tr909::VoiceBoard::kProbes ? float(trig) : src ? src[i] : 0.0f;
	}
	m_probeWrite.store(w + uint32_t(frames), std::memory_order_release);
}

void TR909Processor::setProbe(int channel, const juce::String &where)
{
	if (where.isNotEmpty() && m_probeRing[0].empty()) // the rings, before the audio thread can use them
		for (auto &r : m_probeRing)
			r.assign(size_t(kProbeFrames), 0.0f);
	{
		const juce::SpinLock::ScopedLockType lock(m_probeLock);
		m_probeWant[size_t(channel & 1)] = where;
	}
	m_probeDirty = true;
}

juce::String TR909Processor::probe(int channel) const
{
	const juce::SpinLock::ScopedLockType lock(m_probeLock);
	return m_probeWant[size_t(channel & 1)];
}

void TR909Processor::readProbe(int channel, float *dst, int n, uint32_t end) const
{
	const auto &ring = m_probeRing[size_t(juce::jlimit(0, tr909::VoiceBoard::kProbes, channel))];
	if (ring.empty())
		return juce::FloatVectorOperations::clear(dst, n);
	for (int i = 0; i < n; ++i)
		dst[i] = ring[(end - uint32_t(n) + uint32_t(i)) & (kProbeFrames - 1)];
}

// A byte from the CPU's serial port (the MIDI OUT jack) at sample `at`: channel messages go out,
// with running status; the real-time bytes (the clock while it runs on INT, start, stop) and
// system messages stay in the plugin (the host has its own transport), start and stop telling it
// whether the sequencer runs.
void TR909Processor::midiOutByte(uint8_t b, int at, juce::MidiBuffer &out)
{
	if (b >= 0xf8) {
		if (b == 0xfa || b == 0xfb)
			m_running = true;
		else if (b == 0xfc)
			m_running = false;
		return;
	}
	if (b >= 0xf0) {
		m_outStatus = 0; // system common and exclusive cancel running status
		return;
	}
	if (b & 0x80) {
		m_outStatus = b;
		m_outCount = 0;
		return;
	}
	if (m_outStatus == 0)
		return;
	m_outData[size_t(m_outCount++)] = b;
	const int need = (m_outStatus & 0xe0) == 0xc0 ? 1 : 2; // program change and channel pressure: one
	if (m_outCount < need)
		return;
	m_outCount = 0;
	out.addEvent(need == 1 ? juce::MidiMessage(m_outStatus, m_outData[0]) : juce::MidiMessage(m_outStatus, m_outData[0], m_outData[1]), at);
}

namespace {
// Tools: TR909_BLOCKLOG=FILE writes a line per block: the sample it starts at, its instructions, those
// outside the board's jobs, each job's (toms, SD, BD, HH, cymbals, HC, RS, the jack board), then e<voices
// with an edge> a<voices awake> c<board renders> b<circuits rebuilt> l<step sizes' systems built>
// z<linearisations tried> k<1: the knobs moved>, the voices as bits in Voice's order, in hex.
uint64_t blockInstructions() { return tr909::VoiceBoard::threadInstructions(); }
struct BlockLog {
	FILE *f = nullptr;
	BlockLog()
	{
		if (const char *p = std::getenv("TR909_BLOCKLOG"))
			f = std::fopen(p, "w");
	}
	~BlockLog()
	{
		if (f)
			std::fclose(f);
	}
};
BlockLog &blockLog()
{
	static BlockLog l;
	return l;
}
} // namespace

void TR909Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	FILE *const logFile = tr909::VoiceBoard::costing() ? blockLog().f : nullptr;
	const uint64_t logI0 = logFile ? blockInstructions() : 0;
	const auto logB0 = tr909::circuit::g_buildCounts;
	bool logControls = false;
	struct LogLine {
		FILE *f;
		int64_t at;
		uint64_t i0;
		tr909::circuit::BuildCounts b0;
		TR909Processor &p;
		bool &controls;
		~LogLine()
		{
			if (!f)
				return;
			const uint64_t total = blockInstructions() - i0;
			const auto c = p.m_board.takeCost();
			const auto &b = tr909::circuit::g_buildCounts;
			uint64_t board = 0;
			for (auto j : c.job)
				board += j;
			std::fprintf(f, "%lld %llu %llu", (long long)at, (unsigned long long)total, (unsigned long long)(total - board));
			for (auto j : c.job)
				std::fprintf(f, " %llu", (unsigned long long)j);
			std::fprintf(f, " e%x a%x c%d b%ld l%ld z%ld k%d\n", c.edges, c.awake, c.calls, b.builds - b0.builds, b.levels - b0.levels,
			             b.linearizes - b0.linearizes, controls ? 1 : 0);
		}
	} logLine{logFile, m_samples, logI0, logB0, *this, logControls};
	// The plugin wrappers lock and check the processor they host: in the Lemus plugins that is the
	// host shell (host/LemusProcessor), which calls this directly. So this processor's own lock
	// (setStateInformation's RAM) and suspendProcessing are taken here.
	const juce::ScopedLock sl(getCallbackLock());
	if (isSuspended()) {
		buffer.clear();
		midi.clear();
		m_samples += buffer.getNumSamples();
		return;
	}
	if (!m_powered) { // switched off: nothing runs, nothing comes out
		buffer.clear();
		midi.clear();
		m_heldMidi.clear();
		m_samples += buffer.getNumSamples();
		{
			const juce::SpinLock::ScopedLockType lock(m_queueLock);
			m_queue.clear();
			m_uiMidi.clear();
		}
		Snapshot dark;
		dark.powered = false;
		const juce::SpinLock::ScopedLockType lock(m_snapLock);
		m_snap = dark;
		return;
	}
	juce::ScopedNoDenormals noDenormals;
	if (m_probeDirty.exchange(false)) { // the scope's probes moved (setProbe)
		std::array<juce::String, tr909::VoiceBoard::kProbes> want;
		{
			const juce::SpinLock::ScopedLockType lock(m_probeLock);
			want = m_probeWant;
		}
		m_probing = false;
		for (int c = 0; c < tr909::VoiceBoard::kProbes; ++c) {
			m_probeOk[size_t(c)] = m_board.setProbe(c, want[size_t(c)].toStdString());
			m_probing = m_probing || want[size_t(c)].isNotEmpty();
		}
		if (m_probing)
			m_asleep = false;
	}
	if (const float hz = m_bdPitch->load(); hz != m_bdPitchSet) {
		// BD PITCH moved: C14 and R27 swapped, the BD's circuit alone built again (about 2 ms)
		m_bdPitchSet = hz;
		m_board.setCalibration(calibration(m_serial, hz));
		m_asleep = false;
	}
	const int n = buffer.getNumSamples();
	const int channels = buffer.getNumChannels();
	const bool byNotes = patterns(); // (what the DAW's notes do, as the firmware boots too, before m_byNotes)
	if (n > 0)
		patternsOnOff(n, byNotes);
	{
		const auto c = currentControls();
		if (std::memcmp(&c, &m_lastControls, sizeof c) != 0) {
			logControls = true;
			m_board.setControls(c);
			m_lastControls = c;
			m_asleep = false;
		}
	}
	m_machine.setTempoPot(m_tempo->load());
	m_machine.setTotalAccentPot(m_accent->load());
	if (m_powerOn.exchange(false)) {
		m_board.powerOn();
		m_asleep = false;
	}
	m_uiMidiTaken.clear();
	{
		const juce::SpinLock::ScopedLockType lock(m_queueLock);
		for (const auto &e : m_queue) {
			m_keys[size_t(e.key)] = e.down;
			if (!m_byNotes) // (else m_player presses them)
				m_machine.setKey(e.key, e.down);
		}
		m_queue.clear();
		m_uiMidiTaken.swap(m_uiMidi);
	}

	auto &events = m_events; // what the CPU's MIDI IN gets this block, in order
	events.clear();
	m_ownEvents.clear();
	m_noteEvents.clear();
	if (m_byNotes)
		m_notes.block(getPlayHead(), n, isNonRealtime(), tempoBpm(m_tempo->load()));
	else if (!byNotes)
		runSync(n, m_ownEvents);
	for (size_t k = 0; k + 2 < m_uiMidiTaken.size(); k += 3)
		m_ownEvents.addEvent(&m_uiMidiTaken[k], 3, 0);
	{
		// the host's MIDI, held back until due: the latency less the firmware's own lag on a note
		// (all of the latency in voice mode), so notes land where the steps do
		const int late = m_latency + (patterns() ? m_patternLate : 0);
		const int hold = m_romOk ? late - juce::roundToInt(kFirmwareNoteSeconds * m_rate) : late;
		// SYNC's and the panel's go first where they meet
		auto own = m_ownEvents.cbegin();
		const auto ownTo = [&](int at) {
			for (; own != m_ownEvents.cend() && (*own).samplePosition <= at; ++own)
				lemus::appendMidi(events, (*own).data, (*own).numBytes, (*own).samplePosition);
		};
		while (!m_heldMidi.empty() && m_heldMidi.due() < m_samples + n) {
			const int at = int(std::max<int64_t>(0, m_heldMidi.due() - m_samples));
			ownTo(at);
			m_heldMidi.pop(events, at);
		}
		for (const auto meta : midi) {
			if (byNotes && meta.data[0] != 0xf0) { // the notes pick patterns; the 909's clock is m_player's
				const int kind = meta.data[0] & 0xf0;
				if (meta.numBytes > 2 && (kind == 0x80 || kind == 0x90 || (kind == 0xb0 && (meta.data[1] == 120 || meta.data[1] == 123)))) // (all notes off)
					lemus::appendMidi(m_noteEvents, meta.data, meta.numBytes, meta.samplePosition);
				if (kind != 0xb0)
					continue;
			}
			const int at = meta.samplePosition + hold;
			if (at >= n) {
				m_heldMidi.push(m_samples + at, meta.data, meta.numBytes);
				continue;
			}
			ownTo(at);
			lemus::appendMidi(events, meta.data, meta.numBytes, at);
		}
		ownTo(n);
	}
	midi.clear(); // out: the MIDI OUT jack's messages, not the input

	auto *left = buffer.getWritePointer(0);
	auto *right = channels > 1 ? buffer.getWritePointer(1) : nullptr;
	if (right == nullptr) {
		m_monoRight.assign(size_t(n), 0.0f);
		right = m_monoRight.data();
	}
	for (int v = 0; v < tr909::kVoices; ++v) {
		// a cable in the MULTI OUT jack takes the voice out of the mix, to its output if the host
		// has it on; an output without a cable is silent
		const bool plugged = m_cables[size_t(v)];
		if (plugged != m_board.plugged(Voice(v))) {
			m_board.setPlugged(Voice(v), plugged);
			m_asleep = false;
		}
		m_jacks[size_t(v)] = nullptr;
		if (auto *bus = getBus(false, 1 + v); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0
		    && getChannelIndexInProcessBlockBuffer(false, 1 + v, 0) < channels) {
			auto jack = getBusBuffer(buffer, false, 1 + v);
			if (plugged)
				m_jacks[size_t(v)] = jack.getWritePointer(0);
			else
				jack.clear();
		}
	}
	// The block in segments between events: each segment runs the CPU board for its states, and its
	// writes to the latches reach the board at their own samples; the board renders up to each event
	// and each write.
	auto ev = events.cbegin();
	const auto evEnd = events.cend();
	int done = 0; // the board has rendered up to here
	auto renderTo = [&](int at) {
		if (at > done) {
			renderBoard(left + done, right + done, at - done, done);
			done = at;
		}
	};
	// a write to a latch at sample `at` (one that changes nothing is dropped: the firmware rewrites
	// the latches every panel scan, and only a change wakes the board)
	static const bool logWrites = std::getenv("TR909_LOGWRITES") != nullptr; // tools
	auto latch = [&](int at, int reg, uint8_t value) {
		if (logWrites)
			std::fprintf(stderr, "write %d %02x at %d of %d%s\n", reg, value, at, n, m_board.latch(reg) == value ? " (same)" : "");
		if (m_board.latch(reg) == value)
			return;
		renderTo(at);
		m_board.write(reg, value);
		m_asleep = false;
	};
	auto note = m_noteEvents.cbegin();
	const auto playPatterns = [&](int at) {
		for (; note != m_noteEvents.cend() && (*note).samplePosition <= at; ++note) {
			const auto *d = (*note).data;
			if ((d[0] & 0xf0) == 0xb0)
				m_notes.allOff();
			else if ((d[0] & 0xf0) == 0x90 && d[2] > 0)
				m_notes.on(d[1]);
			else
				m_notes.off(d[1]);
		}
		using Do = lemus::PatternNotes::Do;
		const auto what = m_notes.next(at);
		if (what == Do::Stop)
			m_player.stop(m_notes.place());
		else if (what != Do::Nothing && m_player.play(m_machine, m_notes.pattern(), what == Do::Change, m_notes.per()))
			m_notes.starts();
		m_player.drive(m_machine, m_keys, m_notes.place());
	};
	for (int pos = 0; pos < n;) {
		if (m_byNotes) // (a sample at a time)
			playPatterns(pos);
		if (ev != evEnd && (*ev).samplePosition <= pos)
			renderTo(pos); // what the events write takes effect from here
		for (; ev != evEnd && (*ev).samplePosition <= pos; ++ev) {
			const auto e = *ev;
			if (e.numBytes > 0 && e.data[0] >= 0xf2 && e.data[0] != 0xf7) { // the sync's own clock and song position
				if (m_romOk)
					m_machine.midiIn(e.data, size_t(e.numBytes));
			} else if (e.numBytes > 0 && e.data[0] == 0xf0) {
				// System exclusive the 909 has no use for (all but Roland's, its bank dump) stays out of the
				// firmware: Logic and GarageBand send an instrument a master fine tuning and a MIDI tuning
				// dump (about 420 bytes) at each Play, and at MIDI's 0.32 ms a byte they held the start and
				// the first clocks back about 130 ms (forum t/67). The firmware ignores them.
				if (m_romOk && e.numBytes > 1 && e.data[1] == 0x41)
					m_machine.midiIn(e.data, size_t(e.numBytes));
			} else if (e.numBytes > 0) {
				handleMidi(juce::MidiMessage(e.data, e.numBytes));
			}
		}
		// to the next event, or the end of a voice-mode trigger
		int next = m_byNotes ? pos + 1 : ev != evEnd ? std::min(n, (*ev).samplePosition) : n;
		for (const int t : m_voiceTrig)
			if (t > 0)
				next = std::min(next, pos + t);
		next = std::max(next, pos + 1);
		const int len = next - pos;
		if (m_romOk) {
			m_stateAcc += len * Machine::kStateHz / m_rate;
			const int states = int(m_stateAcc);
			m_stateAcc -= states;
			const uint64_t start = m_machine.states();
			m_machine.run(states);
			for (const auto &w : m_machine.writes())
				latch(pos + std::min(len - 1, int(double(w.state) * m_rate / Machine::kStateHz)), w.reg, w.value);
			m_machine.takeMidiOutTimed([&](const auto &b) {
				midiOutByte(b.data, pos + std::min(len - 1, int(double(b.state - start) * m_rate / Machine::kStateHz)), midi);
			});
		}
		// voice mode's triggers, high for one panel scan
		for (int v = 0; v < tr909::kVoices; ++v) {
			auto &t = m_voiceTrig[size_t(v)];
			if (t <= 0)
				continue;
			t -= len;
			if (t <= 0) {
				t = 0;
				latch(next, kTrigReg[v], uint8_t(m_board.latch(kTrigReg[v]) & ~(1u << kTrigBit[v])));
			}
		}
		pos = next;
	}
	renderTo(n);
	m_samples += n;
	// once the knobs stop: what their move left the circuits to build, a little each block, before
	// a trigger's edge would build it in its own (bit for bit the same)
	m_board.spare(std::max(1, n / 64));
	if (!m_asleep && !m_probing && m_board.asleep())
		m_asleep = true;
	const int mainChannels = getBus(false, 0) ? getBus(false, 0)->getNumberOfChannels() : channels;
	if (mainChannels == 1)
		for (int i = 0; i < n; ++i)
			left[i] = 0.5f * (left[i] + right[i]);
	for (int ch = 2; ch < std::min(mainChannels, channels); ++ch)
		buffer.clear(ch, 0, n);
	for (int v = 0; v < tr909::kVoices; ++v) // a jack on a stereo bus: the same on both sides
		if (m_jacks[size_t(v)] != nullptr && getBus(false, 1 + v)->getNumberOfChannels() > 1) {
			auto jack = getBusBuffer(buffer, false, 1 + v);
			jack.copyFrom(1, 0, jack, 0, 0, n);
		}

	Snapshot s;
	if (m_romOk) {
		for (size_t l = 0; l < s.leds.size(); ++l)
			s.leds[l] = m_machine.ledLevel(Machine::Led(l));
		for (int d = 0; d < 3; ++d)
			s.digits[size_t(d)] = m_machine.digit(d);
		s.syncMode = m_machine.iram(kSyncModeAddr) & 3;
		if (s.syncMode == 0)
			s.tempo = m_machine.iram(kTempoAddr);
	}
	for (int v = 0; v < tr909::kVoices; ++v)
		s.voices[size_t(v)] = m_asleep ? 0.0f : float(std::abs(m_board.voiceOut(Voice(v))));
	if (m_byNotes && m_player.playing()) {
		s.pattern = tr909::PatternPlayer::pattern(m_machine);
		s.bpm = m_notes.bpm();
	}
	s.synced = m_clock.playing();
	s.running = m_running;
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	m_snap = s;
}

TR909Processor::Snapshot TR909Processor::snapshot() const
{
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	return m_snap;
}

juce::AudioProcessorEditor *TR909Processor::createEditor()
{
	return new TR909Editor(*this);
}

void TR909Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", m_modelVersion, nullptr);
	juce::StringArray cables; // the MULTI OUT jacks with a cable in, by voice
	for (int v = 0; v < tr909::kVoices; ++v)
		if (m_cables[size_t(v)])
			cables.add(kJackNames[v]);
	state.setProperty("cables", cables.joinIntoString(","), nullptr);
	state.setProperty("serial", m_serial, nullptr);
	// The whole board (Machine::saveState), so a session reopens the 909 as it was: its mode,
	// pattern or track, sync mode and MIDI channels are in the CPU's own RAM (GitHub #4). Without
	// the firmware the CPU doesn't run: the board as it was loaded.
	const auto [ram, board, loaded, running] = [this] {
		const juce::ScopedLock sl(getCallbackLock()); // between blocks: not a CPU half way through an instruction
		return std::tuple(m_machine.ram(), m_romOk ? m_machine.saveState() : std::vector<uint8_t>{}, m_loadedBoard, m_romOk ? m_running : m_loadedRunning);
	}();
	state.setProperty("ram", juce::Base64::toBase64(ram.data(), ram.size()), nullptr); // what 0.2.9 and before read
	if (m_romOk || loaded.isNotEmpty()) {
		state.setProperty("board", m_romOk ? juce::Base64::toBase64(board.data(), board.size()) : loaded, nullptr);
		state.setProperty("running", running, nullptr);
	}
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void TR909Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (!xml || !xml->hasTagName(m_params.state.getType()))
		return;
	auto tree = juce::ValueTree::fromXml(*xml);
	const juce::String ram = tree.getProperty("ram").toString();
	tree.removeProperty("ram", nullptr);
	const juce::String board = tree.getProperty("board").toString();
	tree.removeProperty("board", nullptr);
	const bool running = bool(tree.getProperty("running", false));
	tree.removeProperty("running", nullptr);
	m_modelVersion = juce::jlimit(1, kModelVersion, int(tree.getProperty("model", kModelVersion)));
	tree.removeProperty("model", nullptr);
	const auto cables = juce::StringArray::fromTokens(tree.getProperty("cables").toString(), ",", "");
	for (int v = 0; v < tr909::kVoices; ++v)
		m_cables[size_t(v)] = cables.contains(kJackNames[v]);
	tree.removeProperty("cables", nullptr);
	const int serial = int(tree.getProperty("serial", tr909::kLateSerial));
	tree.removeProperty("serial", nullptr);
	if (serial != m_serial)
		setSerial(serial);
	if (!tree.getChildWithProperty("id", "patterns").isValid()) { // from before SYNC: PATTERN
		juce::ValueTree off("PARAM");
		off.setProperty("id", "patterns", nullptr);
		off.setProperty("value", 0, nullptr);
		tree.appendChild(off, nullptr);
	}
	m_params.replaceState(tree);
	timerCallback(); // the latency with SYNC as loaded
	// Standalone there is no transport to follow: SYNC: HOST goes off, and runSync steps the firmware back
	// from MIDI to INT.
	const bool toInt = standalone() && m_sync->load() > 0.5f;
	if (toInt)
		if (auto *p = m_params.getParameter("sync"))
			p->setValueNotifyingHost(0.0f);
	// A session loads switched on, as a 909 that has been on a while: the whole board as it was
	// saved (CPU, its RAM, the latches), or, from a session of 0.2.9 and before (battery RAM only),
	// the CPU from that RAM past its boot (warmStart). The voice board stays as it is. Only the
	// POWER switch runs the power-on. Hosts load a state while playing: not in the middle of a block.
	juce::MemoryOutputStream mo, mb;
	const bool hasRam = ram.isNotEmpty() && juce::Base64::convertFromBase64(mo, ram);
	const bool hasBoard = board.isNotEmpty() && juce::Base64::convertFromBase64(mb, board);
	const juce::ScopedLock sl(getCallbackLock());
	m_loadedBoard = hasBoard ? board : juce::String();
	m_loadedRunning = hasBoard && running;
	m_toInt = toInt;
	const auto *b = static_cast<const uint8_t *>(mb.getData());
	if (m_romOk && hasBoard && m_machine.loadState(std::vector<uint8_t>(b, b + mb.getDataSize()))) {
		m_bootFor = 0;
		syncFresh(running);
		patternsFresh();
	} else {
		if (hasRam)
			m_machine.setRam(static_cast<const uint8_t *>(mo.getData()), mo.getDataSize());
		if (hasRam || !m_powered)
			warmStart();
	}
	m_powered = true;
}
