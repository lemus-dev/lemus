#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>

namespace {

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
using namespace tr707;

std::vector<uint8_t> bytes(const juce::MemoryBlock *b)
{
	if (b == nullptr)
		return {};
	const auto *p = static_cast<const uint8_t *>(b->getData());
	return {p, p + b->getSize()};
}

// The factory state (tr707::Machine::factoryState: the firmware's own factory load, then a
// power-on), made once per program ROM in a process: a second instance doesn't boot again.
std::vector<uint8_t> factoryFor(const std::vector<uint8_t> &program, const std::vector<uint8_t> &voices, const std::vector<uint8_t> &crash,
                                const std::vector<uint8_t> &ride)
{
	static std::mutex lock;
	static std::map<std::vector<uint8_t>, std::vector<uint8_t>> cache;
	const std::lock_guard<std::mutex> g(lock);
	if (const auto it = cache.find(program); it != cache.end())
		return it->second;
	auto state = Machine::factoryState(program, voices, crash, ride);
	cache.emplace(program, state);
	return state;
}

// A 0-1 control read on the 0-10 scale its travel stands for (the panel prints none), to two
// decimals; typed text the same way.
juce::String tenths(float v) { return juce::String(v * 10.0f, 2); }
float number(const juce::String &t) { return t.retainCharacters("0123456789.-").getFloatValue(); }

} // namespace

juce::String TR707Processor::levelId(int channel)
{
	static const char *ids[kChannelCount] = {"bd_level", "sd_level", "lt_level", "mt_level", "ht_level", "rim_level", "hcp_level", "hh_level", "crash_level", "ride_level"};
	return ids[juce::jlimit(0, kChannelCount - 1, channel)];
}

Layout TR707Processor::layout()
{
	Layout l;
	const auto attrs = juce::AudioParameterFloatAttributes()
	                       .withStringFromValueFunction([](float v, int) { return tenths(v); })
	                       .withValueFromStringFunction([](const juce::String &t) { return juce::jlimit(0.0f, 1.0f, number(t) / 10.0f); });
	const juce::NormalisableRange<float> unit(0.0f, 1.0f);
	// the panel's controls left to right: AC, the ten LEVEL sliders, VOLUME, TEMPO
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kAccentId, 1), "Accent", unit, 0.5f, attrs));
	static const char *names[kChannelCount] = {"BD Level", "SD Level", "LT Level", "MT Level", "HT Level", "RIM/COW Level", "HCP/TAMB Level", "HH Level", "Crash Level", "Ride Level"};
	for (int c = 0; c < kChannelCount; ++c)
		l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(levelId(c), 1), names[c], unit, 0.75f, attrs));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kVolumeId, 1), "Volume", unit, 0.75f, attrs));
	// TEMPO in the BPM its oscillator clocks the sequencer at (TM-1 as the procedure leaves it; the
	// LCD shows the firmware's own reading, up to 1 % above), at 120 as the other drum machines
	l.add(std::make_unique<juce::AudioParameterFloat>(
		juce::ParameterID(kTempoId, 1), "Tempo", unit, float(tr707::Board::tempoPosition(120.0)),
		juce::AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return juce::String(tr707::Board::tempoBpm(v), 1) + " BPM"; })
			.withValueFromStringFunction([](const juce::String &t) { return float(tr707::Board::tempoPosition(juce::jmax(1.0f, number(t)))); })));
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kSyncId, 1), "Sync to Host", false));
	// SERVICE: the trimmers (their wipers' travel) and the RD63H114's resonator (PARTS), the unit's
	// own: not automatable
	const auto trim = juce::AudioParameterFloatAttributes()
	                      .withAutomatable(false)
	                      .withStringFromValueFunction([](float v, int) { return juce::String(v * 100.0f, 2) + " %"; })
	                      .withValueFromStringFunction([](const juce::String &t) { return juce::jlimit(0.0f, 1.0f, number(t) / 100.0f); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kTm1Id, 1), "TM-1 Tempo", unit, float(kTm1Default), trim));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kTm2Id, 1), "TM-2 Accent Min", unit, float(kTm2Default), trim));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kTm3Id, 1), "TM-3 Accent Max", unit, float(kTm3Default), trim));
	l.add(std::make_unique<juce::AudioParameterFloat>(
		juce::ParameterID(kResonatorId, 1), "X2 Resonator", juce::NormalisableRange<float>(float(kResonatorMin), float(kResonatorMax)), float(kResonatorDefault),
		juce::AudioParameterFloatAttributes()
			.withAutomatable(false)
			.withStringFromValueFunction([](float r, int) { return juce::String(1600.0 * double(r), 2) + " kHz"; })
			.withValueFromStringFunction([](const juce::String &t) { return juce::jlimit(float(kResonatorMin), float(kResonatorMax), number(t) / 1600.0f); })));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kPatternsId, 1), "Notes Play Patterns", false, juce::AudioParameterBoolAttributes().withAutomatable(false)));
	return l;
}

TR707Processor::TR707Processor(const Images &im, lemus::Artwork artwork)
	: AudioProcessor([] {
		  auto b = BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true);
		  for (const char *n : kJackNames)
			  b = b.withOutput(n, juce::AudioChannelSet::mono(), false);
		  return b;
	  }()),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "TR707", layout())
{
	m_tempo = m_params.getRawParameterValue(kTempoId);
	m_accent = m_params.getRawParameterValue(kAccentId);
	m_volume = m_params.getRawParameterValue(kVolumeId);
	m_sync = m_params.getRawParameterValue(kSyncId);
	m_patterns = m_params.getRawParameterValue(kPatternsId);
	m_tm[0] = m_params.getRawParameterValue(kTm1Id);
	m_tm[1] = m_params.getRawParameterValue(kTm2Id);
	m_tm[2] = m_params.getRawParameterValue(kTm3Id);
	m_resonator = m_params.getRawParameterValue(kResonatorId);
	for (int c = 0; c < kChannelCount; ++c)
		m_levels[size_t(c)] = m_params.getRawParameterValue(levelId(c));

	auto program = bytes(im.program);
	auto voices = bytes(im.voices1), hi = bytes(im.voices2), crash = bytes(im.crash), ride = bytes(im.ride);
	m_romOk = voices.size() == kVoiceRomSize / 2 && hi.size() == kVoiceRomSize / 2 && crash.size() == kCymbalRomSize && ride.size() == kCymbalRomSize;
	voices.resize(kVoiceRomSize / 2, 0x80);
	hi.resize(kVoiceRomSize / 2, 0x80);
	voices.insert(voices.end(), hi.begin(), hi.end());
	crash.resize(kCymbalRomSize, 0);
	ride.resize(kCymbalRomSize, 0);
	if (program.size() != kProgramSize)
		program.clear();
	m_hasProgram = !program.empty();
	m_machine = std::make_unique<Machine>(program, voices, crash, ride);
	// a new instance is a unit that has been on a while, with the factory's patterns and tracks
	if (m_hasProgram)
		m_machine->loadState(factoryFor(program, voices, crash, ride));
	m_queue.reserve(256);
	m_heldMidi.reserve(1024);
	m_midiOutBuffer.ensureSize(kMaxSysex + 8192);
	m_machine->saveState(m_stateCopy);
	m_stateCopy.reserve(m_stateCopy.size() + lemus::ByteFifo::kRoom + 4096); // MIDI IN's queue rides along
	applyControls();
	publishDisplay(); // the panel as the unit is, before the host's first block
	startTimerHz(10);
}

bool TR707Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	// the individual outs are mono jacks: in a host that opens them in stereo the shell puts each on
	// both sides (LemusProcessor::configure)
	for (int b = 1; b < layouts.outputBuses.size(); ++b) {
		const auto &set = layouts.outputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono())
			return false;
	}
	return layouts.inputBuses.isEmpty() || layouts.getMainInputChannelSet().isDisabled();
}

bool TR707Processor::outputOn(int channel) const
{
	const auto *bus = getBus(false, 1 + channel);
	return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

namespace {
// A setting moved: its bits changed (no tolerance: a host's tiny step still reaches the unit).
bool moved(double a, double b) { return std::memcmp(&a, &b, sizeof a) != 0; }
} // namespace

// The panel's controls to the machine: only what moved (audio thread).
void TR707Processor::applyControls()
{
	auto &b = m_machine->board();
	auto &v = m_machine->voices();
	b.setTempo(m_tempo->load());
	b.setAccent(m_accent->load());
	for (int c = 0; c < kChannelCount; ++c)
		if (const double pos = m_levels[size_t(c)]->load(); moved(pos, v.level(c)))
			v.setLevel(c, pos);
	v.setVolume(m_volume->load());
	const double tm[3] = {m_tm[0]->load(), m_tm[1]->load(), m_tm[2]->load()};
	if (moved(tm[0], m_tmSet[0]) || moved(tm[1], m_tmSet[1]) || moved(tm[2], m_tmSet[2])) {
		b.setTrimmers(tm[0], tm[1], tm[2]);
		std::copy(tm, tm + 3, m_tmSet);
	}
}

void TR707Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	const juce::SpinLock::ScopedLockType audio(m_audioLock);
	m_rate = sampleRate;
	m_blockSize = juce::jmax(1, samplesPerBlock);
	applyControls();
	m_machine->setMacClockRatio(m_resonator->load());
	m_machine->prepare(sampleRate);
	for (auto &b : m_bufs)
		b.assign(size_t(juce::jmax(m_blockSize, 4096)), 0.0f);
	m_heldMidi.clear();
	m_samples = 0;
	lemus::MidiClock::Times times;
	times.gap = kStopGapSeconds;
	times.lead = times.leadLeast = kStartLeadSeconds;
	times.ahead = true;
	times.delay = kClockDelaySeconds;
	times.clockGap = kClockGapSeconds;
	times.tail = 2;
	m_latency = juce::roundToInt(m_machine->latencySamples() + kSyncLatencySeconds * sampleRate);
	m_clock.prepare(sampleRate, times);
	const int late = PatternPlayer::late(sampleRate); // (to the clock itself: that needn't wait as HOST's do)
	m_patternLate = late - juce::roundToInt(kClockDelaySeconds * sampleRate);
	timerCallback();
	m_player.prepare(sampleRate);
	m_notes.prepare(sampleRate, late);
	if (m_byNotes) // what a note played is over
		m_player.ready();
}

void TR707Processor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// A unit just switched on, off or loaded: nothing plays from a note, and the keys are the user's.
void TR707Processor::patternsFresh()
{
	m_notes.reset();
	m_player.reset();
	if (m_byNotes)
		m_player.drive(m_machine->board(), m_keys, -1);
	m_byNotes = m_leaving = false; // (the next block starts it, with SYNC on PATTERN)
}

// SYNC set to PATTERN, or from it: once a block, after runSyncMacro. m_player has the panel's keys and the clock at MIDI IN once
// the unit is in S-M, and until the 707 is stopped again.
void TR707Processor::patternsOnOff(int n, bool byNotes)
{
	const bool on = byNotes && m_machine->powered();
	if (m_bootFor > 0) // (the firmware takes no keys and no MIDI yet)
		m_bootFor -= n;
	else if (!m_byNotes) {
		if (on && m_syncWant == 0 && syncSource() == 0) {
			patternsFresh();
			m_clock.restart(false);
			m_player.ready();
			m_byNotes = true;
		}
	} else if (syncSource() != 0) // (the user's own SHIFT + TEMPO)
		patternsFresh();
	else if (on)
		m_leaving = false;
	else if (!m_leaving) {
		m_notes.reset();
		if (!m_player.idle())
			m_player.ready();
		m_leaving = true;
	} else if (m_player.idle()) {
		patternsFresh();
		m_clock.restart(false);
	}
}

// Before each sample while m_player has the 707: what the notes ask for.
void TR707Processor::playPatterns(int at)
{
	using Do = lemus::PatternNotes::Do;
	auto &b = m_machine->board();
	const auto what = m_notes.next(at);
	if (what == Do::Stop)
		m_player.stop(m_notes.place());
	else if (what != Do::Nothing && m_player.play(b, m_notes.pattern(), what == Do::Change, m_notes.place(), m_notes.per(), m_notes.tail()))
		m_notes.starts();
	m_player.drive(b, m_keys, m_notes.place());
}

void TR707Processor::setKey(int key, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({Event::Key, key, down});
}

void TR707Processor::setCartridge(bool inserted)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({Event::Cartridge, 0, inserted});
}

void TR707Processor::setFootswitch(bool pressed)
{
	m_footswitch = pressed;
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({Event::Footswitch, 0, pressed});
}

void TR707Processor::setPowered(bool on)
{
	if (on != m_powered.load()) {
		m_powered = on;
		m_powerChange = true;
	}
}

void TR707Processor::setSync(bool on)
{
	if (auto *p = m_params.getParameter(kSyncId))
		p->setValueNotifyingHost(on ? 1.0f : 0.0f);
}

bool TR707Processor::unitRunning() { return m_hasProgram && (m_machine->board().cpu().ram()[kRunningAddr - 0x40] & 1) != 0; }

// P64-P66 select the tempo clock's source as the firmware's sync mode sets them (docs/firmware.md):
// 0x10 internal, 0x20 DIN SYNC (S-d), 0x40 TAPE (S-t), none in MIDI (S-M).
int TR707Processor::syncSource() { return m_hasProgram ? m_machine->board().cpu().peek(0x17) & 0x70 : 0x10; }

// The host's MIDI into MIDI IN. A host's own SysEx (Logic's tuning messages at each Play) would hold
// the line for a while: only Roland's (F0 41) goes in.
void TR707Processor::midiIn(const juce::MidiMessageMetadata &m, int at)
{
	const auto *d = m.data; // (not getMessage(): one of a SysEx takes memory)
	const int n = m.numBytes;
	if (!m_machine->powered() || n <= 0 || d[0] == 0xff)
		return;
	if (d[0] == 0xf0 && !(n > 2 && d[1] == 0x41))
		return;
	if (!m_hasProgram) {
		// the voices alone: held back by the latency, as a step under SYNC
		if (n <= 3 && m_heldMidi.size() < m_heldMidi.capacity()) {
			Held h{m_samples + at + juce::roundToInt(kSyncLatencySeconds * m_rate), {}, n};
			std::memcpy(h.bytes, d, size_t(n));
			m_heldMidi.push_back(h);
		}
		return;
	}
	for (int i = 0; i < n; ++i)
		m_machine->midiIn(d[i]);
}

// SHIFT + TEMPO in TRACK PLAY, stopped, steps the unit's sync mode: internal, S-d (DIN SYNC), S-t
// (TAPE), S-M (MIDI). The keys are pressed as a player would, until P64-P66 show the mode wanted,
// then PATTERN again if the unit was in pattern play.
void TR707Processor::runSyncMacro(int n)
{
	if (m_syncWant == 0 || !m_hasProgram || !m_machine->powered() || m_bootFor > 0) {
		m_macroBusy = m_stopFirst = false;
		return;
	}
	m_macroBusy = true;
	if (m_macroWait > 0) {
		m_macroWait -= n;
		return;
	}
	auto &b = m_machine->board();
	const int source = syncSource();
	const bool there = m_syncWant == 1 ? source == 0 : source == 0x10;
	auto press = [&](int key, bool down, double ms, int next) {
		b.setKey(key, down);
		m_machine->wake();
		m_macroWait = juce::roundToInt(ms * 1e-3 * m_rate);
		m_macroStep = next;
	};
	switch (m_macroStep) {
	case 0: {
		if (there) {
			m_syncWant = 0;
			m_macroBusy = m_stopFirst = false;
			return;
		}
		if (unitRunning()) { // once it stops
			// (a session saved playing: stopped here, or it would play on past the DAW's Stop, or wait for a clock
			// that doesn't come)
			if (m_stopFirst && source == 0)
				m_machine->midiIn(0xfc);
			else if (m_stopFirst)
				press(tr707::kStopCont, true, 80, 8);
			m_stopFirst = false;
			return;
		}
		m_stopFirst = false;
		const auto marks = lcdMarks(b.lcd());
		m_macroFromPattern = marks.text[4] || marks.text[5] || marks.text[6];
		m_macroPresses = 0;
		if (marks.text[2])
			m_macroStep = 2;
		else
			press(kTrack, true, 80, 1);
		return;
	}
	case 1: press(kTrack, false, 250, 2); return;
	case 2:
		if (there) {
			if (m_macroFromPattern)
				press(kPattern, true, 80, 6);
			else
				m_macroStep = 7;
			return;
		}
		if (unitRunning() || ++m_macroPresses > 5) { // a player took over: again once it stops
			m_macroStep = 0;
			return;
		}
		press(kShift, true, 50, 3);
		return;
	case 3: press(kTempo, true, 100, 4); return;
	case 4: press(kTempo, false, 50, 5); return;
	case 5: press(kShift, false, 300, 2); return;
	case 6: press(kPattern, false, 250, 7); return;
	case 8: press(tr707::kStopCont, false, 250, 0); return;
	default:
		m_syncWant = 0;
		m_macroStep = 0;
		m_macroBusy = false;
		return;
	}
}

// Its keys up, before other presses or another session: one it had down would stay down.
void TR707Processor::dropSyncMacro()
{
	if (m_macroStep != 0) {
		for (const int key : {int(tr707::kStopCont), int(kTrack), int(kShift), int(kTempo), int(kPattern)})
			m_machine->board().setKey(key, false);
		m_machine->wake();
	}
	m_macroStep = m_macroWait = 0;
}

void TR707Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const juce::SpinLock::ScopedTryLockType audio(m_audioLock);
	if (!audio.isLocked()) { // the message thread is loading a state
		buffer.clear();
		midi.clear();
		return;
	}
	m_machine->setMacClockRatio(m_resonator->load());
	auto &board = m_machine->board();
	if (m_powerChange.exchange(false)) {
		if (m_powered)
			m_machine->powerOn();
		else
			m_machine->powerOff();
		m_midiOut.reset(); // a message half sent went with the power
		patternsFresh();
		dropSyncMacro();
		m_syncSeen = false; // (it comes up on its own tempo)
		m_bootFor = m_powered ? int(kBootSeconds * m_rate) : 0;
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_queueLock);
		if (lock.isLocked()) {
			for (const auto &e : m_queue) {
				if (e.kind == Event::Key) {
					m_keys[size_t(e.index)] = e.down;
					if (!m_byNotes) // (else m_player presses them)
						board.setKey(e.index, e.down);
				} else if (e.kind == Event::Cartridge)
					board.setCartridge(e.down);
				else
					board.setStartStopJack(e.down);
			}
			if (!m_queue.empty())
				m_machine->wake();
			m_queue.clear();
		}
	}
	applyControls();
	for (int c = 0; c < kChannelCount; ++c)
		m_machine->voices().setPlugged(c, cable(c)); // the cable is the plug, not the host's bus

	if (int(m_bufs[0].size()) < n)
		for (auto &b : m_bufs)
			b.assign(size_t(n), 0.0f); // a host sending more than it prepared for
	float *outs[kOutputs];
	for (int k = 0; k < kOutputs; ++k)
		outs[k] = k < 2 || (cable(k - 2) && outputOn(k - 2) && getChannelIndexInProcessBlockBuffer(false, k - 1, 0) < buffer.getNumChannels())
		              ? m_bufs[size_t(k)].data()
		              : nullptr; // a cable into an output the host has off goes nowhere

	// SYNC: the unit's own sync mode follows the switch, with its keys (PATTERN's is HOST's)
	if (const bool sync = synced() || patterns() || m_byNotes; sync != m_syncSeen) {
		m_syncSeen = sync;
		m_syncWant = m_hasProgram ? (sync ? 1 : 2) : 0;
		dropSyncMacro();
	}
	const bool byNotes = patterns(); // (what the DAW's notes do as the unit is set to S-M too, before m_byNotes)
	if (byNotes && !m_notesSeen) // (HOST waits until the user stops it)
		m_stopFirst = true;
	m_notesSeen = byNotes;
	runSyncMacro(n);
	patternsOnOff(n, byNotes);
	if (m_byNotes)
		m_notes.block(getPlayHead(), n, isNonRealtime(), Board::tempoBpm(m_tempo->load(), m_tm[0]->load()));

	// the host's transport as MIDI clock, start and stop (host/MidiClock.h)
	using Sync = lemus::MidiClock::Event;
	m_clock.block(getPlayHead(), n, synced() && !byNotes && !m_byNotes && m_hasProgram && m_machine->powered() && m_syncWant == 0 && syncSource() == 0, isNonRealtime());
	Sync sync = m_clock.next(0);

	// in time order: the host's MIDI, the held MIDI, the sync bytes; rendering up to each
	m_midiOutBuffer.clear();
	int pos = 0;
	auto runTo = [&](int at) {
		at = juce::jlimit(pos, n, at);
		while (pos < at) {
			if (m_byNotes) // (a sample at a time)
				playPatterns(pos);
			const int to = m_byNotes ? pos + 1 : at;
			float *o[kOutputs];
			for (int k = 0; k < kOutputs; ++k)
				o[k] = outs[k] != nullptr ? outs[k] + pos : nullptr;
			m_machine->render(o, to - pos);
			takeMidiOut(to - 1);
			pos = to;
		}
	};
	// With SYNC on PATTERN the notes pick patterns, and the 707's clock is m_player's.
	const auto patternNote = [&](const juce::MidiMessageMetadata &m) {
		const auto *d = m.data;
		const int kind = m.numBytes > 0 ? d[0] & 0xf0 : 0;
		if (m.numBytes < 1 || d[0] == 0xf0)
			return false;
		if (m.numBytes > 2 && kind == 0xb0 && (d[1] == 120 || d[1] == 123)) // (all notes off)
			m_notes.allOff();
		else if (m.numBytes > 2 && kind == 0x90 && d[2] > 0) {
			if (m_byNotes)
				m_notes.on(d[1]);
		} else if (m.numBytes > 2 && (kind == 0x80 || kind == 0x90))
			m_notes.off(d[1]);
		return kind != 0xb0;
	};
	auto it = midi.cbegin();
	size_t held = 0;
	for (;;) {
		const int midiAt = it != midi.cend() ? juce::jlimit(0, n - 1, (*it).samplePosition) : n;
		const int heldAt = held < m_heldMidi.size() && m_heldMidi[held].due < m_samples + n ? int(juce::jmax<int64_t>(0, m_heldMidi[held].due - m_samples)) : n;
		const int syncAt = sync ? sync.at : n;
		if (midiAt >= n && heldAt >= n && syncAt >= n)
			break;
		if (midiAt <= heldAt && midiAt <= syncAt) {
			runTo(midiAt);
			if (!byNotes || !patternNote(*it))
				midiIn(*it, midiAt);
			++it;
		} else if (heldAt <= syncAt) {
			runTo(heldAt);
			for (int i = 0; i < m_heldMidi[held].size; ++i)
				m_machine->midiIn(m_heldMidi[held].bytes[i]);
			m_machine->wake();
			++held;
		} else {
			runTo(syncAt);
			if (sync.what != Sync::Clock || m_clock.playing() || unitRunning()) // clocks after the stop: until the sequencer has stopped (RULES.md)
				m_machine->midiIn(sync.what == Sync::Stop ? 0xfc : sync.what == Sync::Start ? 0xfa : 0xf8);
			m_clock.sent(sync, syncAt);
			sync = m_clock.next(syncAt);
		}
	}
	runTo(n);
	if (held > 0)
		m_heldMidi.erase(m_heldMidi.begin(), m_heldMidi.begin() + std::ptrdiff_t(held));
	m_samples += n;

	// MIX OUT on the main output (a mono main: L and R together), the individual outs on theirs;
	// every other channel the host hands over is zeroed (a host may pass channels of buses that are
	// off: left alone they carry whatever was in its memory)
	buffer.clear();
	auto mainBus = getBusBuffer(buffer, false, 0);
	if (mainBus.getNumChannels() == 1) {
		auto *d = mainBus.getWritePointer(0);
		for (int i = 0; i < n; ++i)
			d[i] = 0.5f * (m_bufs[0][size_t(i)] + m_bufs[1][size_t(i)]);
	} else
		for (int ch = 0; ch < mainBus.getNumChannels(); ++ch)
			mainBus.copyFrom(ch, 0, m_bufs[size_t(ch & 1)].data(), n);
	for (int c = 0; c < kChannelCount; ++c)
		if (outs[2 + c] != nullptr) {
			auto b = getBusBuffer(buffer, false, 1 + c);
			for (int ch = 0; ch < b.getNumChannels(); ++ch)
				b.copyFrom(ch, 0, outs[2 + c], n);
		}
	m_asleep.store(m_machine->asleep(), std::memory_order_relaxed);
	midi.swapWith(m_midiOutBuffer);

	{
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked())
			m_machine->saveState(m_stateCopy), m_copyPressed = m_macroStep != 0 || (m_byNotes && m_player.hands()); // into the buffer it has: no allocation once grown
	}
	publishDisplay();
}

void TR707Processor::publishDisplay()
{
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (!lock.isLocked())
		return;
	auto &b = m_machine->board();
	const bool on = m_machine->powered() && m_hasProgram;
	auto &d = m_display;
	d.lcdOn = on && !b.lcd().blank;
	d.lcd = d.lcdOn ? lcdMarks(b.lcd()) : LcdMarks{};
	for (int i = 0; i < kLedCount; ++i)
		d.leds[size_t(i)] = on && b.ledLit(i);
	d.cartLed = on ? b.cartLed() : 0;
	d.cartIn = b.cartridge();
	for (int k = 0; k < kKeyCount; ++k)
		d.keys[size_t(k)] = b.key(k);
	d.footswitch = m_footswitch.load();
	d.running = on && unitRunning();
	d.syncSource = syncSource();
	d.syncing = m_macroBusy.load();
	const bool played = m_byNotes && m_player.playing();
	d.pattern = played ? PatternPlayer::pattern(b) : -1;
	d.bpm = played ? m_notes.bpm() : 0;
}

// MIDI OUT as the SCI sends it, at sample `at`: channel messages and SysEx go out as whole
// messages (one still being sent waits for the next call, running status kept); the real-time
// bytes (the clock it sends all the time, start, stop) and system common stay in the plugin, as
// the host keeps its own transport.
void TR707Processor::takeMidiOut(int at)
{
	m_machine->board().takeMidiOut([&](const uint8_t *bytes, size_t count) {
		if (m_machine->powered())
			midiOutBytes(bytes, count, m_midiOutBuffer, at);
	});
}

// A SysEx goes out whole, up to kMaxSysex bytes. A longer one is dropped, and so is the rest of it
// up to its F7, so none of it is read as running status.
void TR707Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, int at)
{
	m_midiOut.add(bytes, count, midi, at, lemus::MidiOut::Transport::LeaveOut);
}

TR707Processor::Display TR707Processor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *TR707Processor::createEditor() { return new TR707Editor(*this); }

void TR707Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	state.setProperty("powered", m_powered.load(), nullptr);
	std::vector<uint8_t> unit;
	bool pressed = false;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		unit = m_stateCopy;
		pressed = m_copyPressed;
	}
	state.setProperty("unit", juce::var(juce::MemoryBlock(unit.data(), unit.size())), nullptr);
	if (pressed) // SYNC's own keys, or a note's, one maybe down in it
		state.setProperty("syncKeys", true, nullptr);
	juce::StringArray cables; // the individual outs with a cable in
	for (int ch = 0; ch < kChannelCount; ++ch)
		if (cable(ch))
			cables.add(kJackNames[ch]);
	state.setProperty("cables", cables.joinIntoString(","), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void TR707Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	const bool powered = state.getProperty("powered", true);
	const bool pressed = state.getProperty("syncKeys", false);
	std::vector<uint8_t> unit;
	if (auto *block = state.getProperty("unit").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		unit.assign(p, p + block->getSize());
	}
	const auto cables = juce::StringArray::fromTokens(state.getProperty("cables").toString(), ",", "");
	for (int ch = 0; ch < kChannelCount; ++ch)
		setCable(ch, cables.contains(kJackNames[ch]));
	for (const char *k : {"unit", "powered", "model", "cables", "syncKeys"})
		state.removeProperty(k, nullptr);
	if (!state.getChildWithProperty("id", kPatternsId).isValid()) { // from before SYNC: PATTERN
		juce::ValueTree off("PARAM");
		off.setProperty("id", kPatternsId, nullptr);
		off.setProperty("value", 0, nullptr);
		state.appendChild(off, nullptr);
	}
	m_params.replaceState(state);
	timerCallback(); // the latency with SYNC as loaded
	const bool savedSync = synced() || patterns();
	if (standalone() && synced()) // the app: HOST off, the unit back on its own tempo
		setSync(false);

	// the whole unit as it was, warm (RULES.md); a state this build can't read leaves the unit as
	// it is, its POWER as saved
	const juce::SpinLock::ScopedLockType audio(m_audioLock);
	patternsFresh();
	if (!unit.empty() && m_machine->loadState(unit)) {
		m_powered = m_machine->powered();
		m_powerChange = false;
		m_bootFor = 0;
		m_macroStep = 0; // the keys down are that unit's now
		for (int k = 0; k < kKeyCount; ++k) {
			if (pressed)
				m_machine->board().setKey(k, false);
			m_keys[size_t(k)] = m_machine->board().key(k);
		}
		if (pressed)
			m_machine->wake();
	} else if (powered != m_machine->powered()) {
		m_powered = powered;
		m_powerChange = true;
	}
	// SYNC on: the unit's mode (in its state) checked, set if it isn't S-M. On in the session and off by the
	// next block (the app, automation): the unit set back on its own tempo.
	m_syncSeen = false;
	m_syncWant = savedSync && m_hasProgram ? 2 : 0;
	dropSyncMacro();
	m_stopFirst = true;
	m_clock.restart(false);
	std::fill(m_tmSet, m_tmSet + 3, -1.0);
	applyControls();
	publishDisplay(); // (under the audio lock: the audio thread is out of the machine)
	const juce::SpinLock::ScopedLockType lock(m_stateLock);
	m_machine->saveState(m_stateCopy);
	m_copyPressed = false;
}
