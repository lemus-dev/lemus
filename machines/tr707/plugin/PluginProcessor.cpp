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
	m_midiOut.reserve(kMaxSysex + 8192); // the longest SysEx and a block's bytes after it
	m_queue.reserve(256);
	m_heldMidi.reserve(1024);
	m_midiOutBuffer.ensureSize(kMaxSysex + 8192);
	m_machine->saveState(m_stateCopy);
	m_stateCopy.reserve(m_stateCopy.size() + 4096);
	applyControls();
	m_params.addParameterListener(kResonatorId, this);
	publishDisplay(); // the panel as the unit is, before the host's first block
}

TR707Processor::~TR707Processor() { m_params.removeParameterListener(kResonatorId, this); }

bool TR707Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	// the individual outs are mono jacks: a host asking for stereo on every bus (Lemus AB,
	// lemus-render) leaves them off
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

// The resonator moves the drums' rate: the machine is prepared again (its resampler's table), off
// the audio thread, under the audio lock.
void TR707Processor::parameterChanged(const juce::String &, float)
{
	if (juce::MessageManager::existsAndIsCurrentThread())
		applyResonator();
	else
		m_resonatorDirty = true; // in processBlock
}

void TR707Processor::applyResonator()
{
	const juce::SpinLock::ScopedLockType audio(m_audioLock);
	m_resonatorDirty = false;
	m_machine->setMacClockRatio(m_resonator->load());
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
	m_resonatorDirty = false;
	for (auto &b : m_bufs)
		b.assign(size_t(juce::jmax(m_blockSize, 4096)), 0.0f);
	m_hostPlaying = m_startSent = m_held = false;
	m_lastClock = m_startClock = m_startAt = m_stopAt = kNone;
	m_tailClocks = 0;
	m_heldMidi.clear();
	m_samples = 0;
	setLatencySamples(juce::roundToInt(m_machine->latencySamples() + kSyncLatencySeconds * sampleRate));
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
void TR707Processor::midiIn(const juce::MidiMessage &m, int at)
{
	if (!m_machine->powered() || m.isMetaEvent())
		return;
	const auto *d = m.getRawData();
	const int n = m.getRawDataSize();
	if (n <= 0 || (d[0] == 0xf0 && !(n > 2 && d[1] == 0x41)))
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
	if (m_syncWant == 0 || !m_hasProgram || !m_machine->powered()) {
		m_macroBusy = false;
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
			m_macroBusy = false;
			return;
		}
		if (unitRunning())
			return; // once it stops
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
	default:
		m_syncWant = 0;
		m_macroStep = 0;
		m_macroBusy = false;
		return;
	}
}

// A sync byte at absolute sample `due` (this block's events kept in time order).
void TR707Processor::addSync(int64_t due, uint8_t byte, bool ifRunning, int n)
{
	if (m_syncCount >= int(m_syncEvents.size()))
		return;
	const int at = int(juce::jlimit<int64_t>(m_syncFloor, n - 1, due - m_samples));
	m_syncEvents[size_t(m_syncCount++)] = {at, byte, ifRunning};
	m_syncFloor = at;
}

// The start for host clock count `clock` or later: the bar line there, or the next. A bar line up
// to kStartPastClocks behind counts: a host that compensates latency runs the track ahead of its
// timeline (Logic), so a start from a bar comes that far past it. The bar then starts at once and
// the clocks it has missed follow at once, so its next 16th is on the grid.
void TR707Processor::planStart(double clock, const Transport &t)
{
	const int64_t bar = juce::jmax<int64_t>(1, juce::roundToInt(t.barBeats * 24.0));
	const double origin = t.barStart * 24.0;
	const int64_t k = int64_t(std::ceil((clock - kStartPastClocks - origin) / double(bar) - 1e-9));
	m_startClock = int64_t(std::llround(origin)) + k * bar;
	m_lastClock = m_startClock - 1;
	m_startAt = kNone;
}

// This block's MIDI clock, start and stop (m_syncEvents). A jump of the playhead (a loop's wrap, a
// click on the timeline) is a stop and a start at the next bar line, as a sequencer sends them. A
// loop's end, when the host tells its loop points, is stopped kStopGap ahead of the restart, and
// the restart is in time; a jump not seen coming restarts late by the gap.
void TR707Processor::planSync(const Transport &t, int n)
{
	m_syncCount = 0;
	m_syncFloor = 0;
	const int64_t t0 = m_samples, t1 = m_samples + n;
	const int64_t gap = int64_t(std::ceil(kStopGapSeconds * m_rate));
	const int64_t lead = int64_t(std::ceil(kStartLeadSeconds * m_rate));
	const double delay = kClockDelaySeconds * m_rate;
	auto stop = [&](int64_t due) {
		if (!m_startSent)
			return;
		due = std::max(due, t0);
		addSync(due, 0xfc, false, n);
		m_stopAt = due;
		m_startSent = false;
		m_startAt = kNone;
		m_tailClocks = 2;
		m_tailAt = due + int64_t(std::ceil(m_samplesPerClock));
	};
	const bool ready = synced() && m_hasProgram && m_machine->powered() && m_syncWant == 0 && syncSource() == 0;
	if (!ready || !t.playing) {
		if (m_hostPlaying)
			stop(t0);
		m_hostPlaying = m_held = false;
		m_startClock = kNone;
		// clocks after the stop until the sequencer has stopped (RULES.md)
		while (m_tailClocks > 0 && m_tailAt < t1) {
			addSync(m_tailAt, 0xf8, true, n);
			m_tailAt += int64_t(std::ceil(m_samplesPerClock));
			--m_tailClocks;
		}
		return;
	}
	m_tailClocks = 0;
	const double perSample = t.bpm / 60.0 / m_rate * 24.0; // host clocks a sample
	m_samplesPerClock = 1.0 / perSample;
	double base = t.ppq * 24.0; // the host's clock count at this block's first sample
	const double loopStart = t.loopStart * 24.0, loopEnd = t.loopEnd * 24.0;
	const bool looping = t.looping && loopEnd > loopStart + 1.0;
	if (!m_hostPlaying)
		planStart(base, t);
	else if (std::abs(base - m_nextClock) > 1.0) { // the playhead jumped
		if (!m_held)
			stop(t0);
		m_held = false;
		planStart(base, t);
	} else if (m_held && !(looping && base < loopEnd)) { // stopped for a loop end that didn't come
		m_held = false;
		planStart(base, t);
	}
	m_hostPlaying = true;
	// a clock's sample: its place on the host's grid, kClockDelay later
	auto due = [&](double c) { return t0 + int64_t(std::ceil((c - base) / perSample + delay - 1e-9)); };
	for (int wraps = 0;; ++wraps) {
		const double end = base + perSample * n;
		const bool wrap = looping && wraps < 16 && base < loopEnd && end > loopEnd + 1e-6;
		const double until = wrap ? loopEnd : end;
		for (int64_t c = m_lastClock + 1; double(c) < until - 1e-9; ++c) {
			int64_t at = due(double(c));
			if (c == m_startClock) {
				if (m_startAt == kNone) {
					const int64_t start = std::max(at - lead, m_stopAt + gap);
					if (start >= t1)
						break; // in the next block
					addSync(start, 0xfa, false, n);
					m_startAt = std::max(start, t0 + m_syncFloor);
					m_startSent = true;
				}
				at = std::max(at, m_startAt + lead);
				if (at >= t1)
					break;
				m_startClock = kNone;
				m_startAt = kNone;
			}
			if (at >= t1)
				break;
			addSync(at, 0xf8, m_held, n); // stopped for the loop's end: only while it still runs
			m_lastClock = c;
		}
		// the loop's end coming: the stop kStopGap ahead of the restart's start
		if (looping && !m_held && m_startSent && m_startClock == kNone && base < loopEnd) {
			const int64_t at = due(loopEnd) - lead - gap;
			if (at < t1) {
				stop(at);
				m_held = true;
			}
		}
		if (!wrap)
			break;
		if (!m_held)
			stop(due(loopEnd) - lead - gap);
		m_held = false;
		base -= loopEnd - loopStart;
		planStart(loopStart, t);
	}
	m_nextClock = base + perSample * n;
}

void TR707Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const juce::SpinLock::ScopedTryLockType audio(m_audioLock);
	if (!audio.isLocked()) { // the message thread is preparing the machine again (the resonator)
		buffer.clear();
		midi.clear();
		return;
	}
	if (m_resonatorDirty.exchange(false))
		m_machine->setMacClockRatio(m_resonator->load());
	auto &board = m_machine->board();
	if (m_powerChange.exchange(false)) {
		if (m_powered)
			m_machine->powerOn();
		else
			m_machine->powerOff();
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_queueLock);
		if (lock.isLocked()) {
			for (const auto &e : m_queue) {
				if (e.kind == Event::Key)
					board.setKey(e.index, e.down);
				else if (e.kind == Event::Cartridge)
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

	// SYNC: the unit's own sync mode follows the switch, with its keys
	if (const bool sync = synced(); sync != m_syncSeen) {
		m_syncSeen = sync;
		m_syncWant = m_hasProgram ? (sync ? 1 : 2) : 0;
		m_macroStep = 0;
		m_macroWait = 0;
	}
	runSyncMacro(n);

	Transport t;
	if (synced())
		if (auto *ph = getPlayHead())
			if (const auto pos = ph->getPosition()) {
				t.playing = pos->getIsPlaying();
				t.ppq = pos->getPpqPosition().orFallback(0.0);
				t.bpm = juce::jlimit(20.0, 400.0, pos->getBpm().orFallback(120.0));
				t.barStart = pos->getPpqPositionOfLastBarStart().orFallback(0.0);
				if (const auto ts = pos->getTimeSignature(); ts && ts->numerator > 0 && ts->denominator > 0)
					t.barBeats = 4.0 * ts->numerator / ts->denominator;
				if (const auto loop = pos->getLoopPoints(); loop && pos->getIsLooping()) {
					t.looping = true;
					t.loopStart = loop->ppqStart;
					t.loopEnd = loop->ppqEnd;
				}
			}
	planSync(t, n);

	// in time order: the host's MIDI, the held MIDI, the sync bytes; rendering up to each
	m_midiOutBuffer.clear();
	int pos = 0;
	auto runTo = [&](int at) {
		at = juce::jlimit(pos, n, at);
		if (at > pos) {
			float *o[kOutputs];
			for (int k = 0; k < kOutputs; ++k)
				o[k] = outs[k] != nullptr ? outs[k] + pos : nullptr;
			m_machine->render(o, at - pos);
			takeMidiOut(at - 1);
		}
		pos = at;
	};
	auto it = midi.cbegin();
	size_t held = 0;
	int sync = 0;
	for (;;) {
		const int midiAt = it != midi.cend() ? juce::jlimit(0, n - 1, (*it).samplePosition) : n;
		const int heldAt = held < m_heldMidi.size() && m_heldMidi[held].due < m_samples + n ? int(juce::jmax<int64_t>(0, m_heldMidi[held].due - m_samples)) : n;
		const int syncAt = sync < m_syncCount ? m_syncEvents[size_t(sync)].at : n;
		if (midiAt >= n && heldAt >= n && syncAt >= n)
			break;
		if (midiAt <= heldAt && midiAt <= syncAt) {
			runTo(midiAt);
			midiIn((*it).getMessage(), midiAt);
			++it;
		} else if (heldAt <= syncAt) {
			runTo(heldAt);
			for (int i = 0; i < m_heldMidi[held].size; ++i)
				m_machine->midiIn(m_heldMidi[held].bytes[i]);
			m_machine->wake();
			++held;
		} else {
			runTo(syncAt);
			const auto &e = m_syncEvents[size_t(sync++)];
			if (!e.ifRunning || unitRunning())
				m_machine->midiIn(e.byte);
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
			m_machine->saveState(m_stateCopy); // into the buffer it has: no allocation once grown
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
}

// MIDI OUT as the SCI sends it, at sample `at`: channel messages and SysEx go out as whole
// messages (one still being sent waits for the next call, running status kept); the real-time
// bytes (the clock it sends all the time, start, stop) and system common stay in the plugin, as
// the host keeps its own transport.
void TR707Processor::takeMidiOut(int at)
{
	const auto sent = m_machine->board().takeMidiOut();
	if (sent.empty() || !m_machine->powered())
		return;
	midiOutBytes(sent.data(), sent.size(), m_midiOutBuffer, at);
}

// A SysEx goes out whole, up to kMaxSysex bytes. A longer one is dropped, and so is the rest of it
// up to its F7, so none of it is read as running status.
void TR707Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, int at)
{
	for (size_t i = 0; i < count; ++i)
		if (bytes[i] < 0xf8 && m_midiOut.size() < m_midiOut.capacity())
			m_midiOut.push_back(bytes[i]);
	size_t pos = 0;
	if (m_midiSkip) { // the rest of a SysEx too long to send
		const auto f7 = std::find(m_midiOut.begin(), m_midiOut.end(), uint8_t(0xf7));
		m_midiSkip = f7 == m_midiOut.end();
		pos = size_t(f7 - m_midiOut.begin()) + (m_midiSkip ? 0 : 1);
	}
	while (pos < m_midiOut.size()) {
		const uint8_t first = m_midiOut[pos];
		if (first == 0xf0) {
			const auto start = m_midiOut.begin() + std::ptrdiff_t(pos);
			const auto end = std::find(start, m_midiOut.end(), uint8_t(0xf7));
			if (end == m_midiOut.end()) { // still coming
				if (m_midiOut.size() - pos > kMaxSysex) { // too long: dropped up to its F7
					m_midiSkip = true;
					pos = m_midiOut.size();
					m_midiStatus = 0;
				}
				break;
			}
			const size_t len = size_t(end - start) + 1;
			if (len <= kMaxSysex)
				midi.addEvent(m_midiOut.data() + pos, int(len), at);
			pos += len;
			m_midiStatus = 0;
			continue;
		}
		if (first > 0xf0) { // system common: not passed on
			++pos;
			m_midiStatus = 0;
			continue;
		}
		uint8_t msg[3] = {first, 0, 0};
		size_t from = pos + 1;
		if (first < 0x80) { // running status
			if (m_midiStatus < 0x80) {
				++pos;
				continue;
			}
			msg[0] = m_midiStatus;
			from = pos;
		}
		const int len = juce::MidiMessage::getMessageLengthFromFirstByte(msg[0]);
		if (from + size_t(len - 1) > m_midiOut.size())
			break; // still coming
		for (int k = 1; k < len; ++k)
			msg[k] = m_midiOut[from + size_t(k - 1)];
		m_midiStatus = msg[0];
		midi.addEvent(msg, len, at);
		pos = from + size_t(len - 1);
	}
	m_midiOut.erase(m_midiOut.begin(), m_midiOut.begin() + std::ptrdiff_t(pos));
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
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		unit = m_stateCopy;
	}
	state.setProperty("unit", juce::var(juce::MemoryBlock(unit.data(), unit.size())), nullptr);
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
	std::vector<uint8_t> unit;
	if (auto *block = state.getProperty("unit").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		unit.assign(p, p + block->getSize());
	}
	const auto cables = juce::StringArray::fromTokens(state.getProperty("cables").toString(), ",", "");
	for (int ch = 0; ch < kChannelCount; ++ch)
		setCable(ch, cables.contains(kJackNames[ch]));
	for (const char *k : {"unit", "powered", "model", "cables"})
		state.removeProperty(k, nullptr);
	m_params.replaceState(state); // (the resonator's listener takes the audio lock itself)
	const bool fromHost = standalone() && synced(); // the app: SYNC off, the unit back on its own tempo
	if (fromHost)
		setSync(false);

	// the whole unit as it was, warm (RULES.md); a state this build can't read leaves the unit as
	// it is, its POWER as saved
	const juce::SpinLock::ScopedLockType audio(m_audioLock);
	if (!unit.empty() && m_machine->loadState(unit)) {
		m_powered = m_machine->powered();
		m_powerChange = false;
	} else if (powered != m_machine->powered()) {
		m_powered = powered;
		m_powerChange = true;
	}
	// SYNC on: the unit's mode (in its state) checked, set if it isn't S-M. Switched off in the app: as
	// if seen on, so the next block sets the unit back on its own tempo.
	m_syncSeen = fromHost;
	m_syncWant = 0;
	m_hostPlaying = m_startSent = m_held = false;
	m_startClock = m_startAt = kNone;
	std::fill(m_tmSet, m_tmSet + 3, -1.0);
	applyControls();
	publishDisplay(); // (under the audio lock: the audio thread is out of the machine)
	const juce::SpinLock::ScopedLockType lock(m_stateLock);
	m_machine->saveState(m_stateCopy);
}
