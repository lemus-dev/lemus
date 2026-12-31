#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "drumulator/core/tape.h"

#include <cmath>
#include <map>
#include <mutex>

namespace {

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

// A knob or the slider on a 0-10 scale (the panel prints none).
void knob(Layout &l, const char *id, const char *name, float def)
{
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); })
	                       .withValueFromStringFunction([](const juce::String &t) { return t.getFloatValue(); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(id, 1), name, juce::NormalisableRange<float>(0.0f, 10.0f), def, attrs));
}

std::vector<uint8_t> bytes(const juce::MemoryBlock *b)
{
	if (b == nullptr)
		return {};
	const auto *p = static_cast<const uint8_t *>(b->getData());
	return {p, p + b->getSize()};
}

// OS 3.0's MIDI note table (0x18A3): notes 35-60 to the firmware's sounds, 12 the metronome, 15 none.
constexpr int8_t kNoteMap[26] = {6, 6, 8, 7, 2, 7, 11, 4, 11, 4, 10, 3, 10, 9, 5, 9, 5, 15, 15, 15, 15, 1, 15, 15, 0, 12};

// The factory state for a program ROM and tape, made once per process (Machine::factoryState).
std::vector<uint8_t> factoryFor(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound, const std::vector<uint8_t> &tape)
{
	static std::mutex lock;
	static std::map<std::pair<std::vector<uint8_t>, std::vector<uint8_t>>, std::vector<uint8_t>> cache;
	const std::lock_guard<std::mutex> g(lock);
	auto key = std::make_pair(program, tape);
	auto it = cache.find(key);
	if (it == cache.end())
		it = cache.emplace(std::move(key), drumulator::Machine::factoryState(program, sound, drumulator::tape::halves(tape))).first;
	return it->second;
}

} // namespace

double DrumulatorProcessor::factoryTrim()
{
	static const double t = drumulator::Analog::trimForOscillation(1200.0);
	return t;
}

Layout DrumulatorProcessor::layout()
{
	Layout l;
	knob(l, kMixId, "Mix Volume", 7.5f);
	knob(l, kClickId, "Metronome Volume", 5.0f);
	knob(l, kSliderId, "Slider", 5.0f);
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kSyncId, 1), "Sync", false));
	// SERVICE: a trimmer's wiper as the share of its travel toward +15 V
	const auto wiper = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v * 100.0f, 1) + " %"; })
	                       .withValueFromStringFunction([](const juce::String &t) { return t.getFloatValue() / 100.0f; });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kRt4Id, 1), "RT4 Lo Tom IF Trim", juce::NormalisableRange<float>(0.0f, 1.0f), float(factoryTrim()), wiper));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kRt3Id, 1), "RT3 Mid Tom IF Trim", juce::NormalisableRange<float>(0.0f, 1.0f), float(factoryTrim()), wiper));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kPatternsId, 1), "Notes Play Patterns", false, juce::AudioParameterBoolAttributes().withAutomatable(false)));
	return l;
}

DrumulatorProcessor::DrumulatorProcessor(const juce::MemoryBlock *program, std::array<const juce::MemoryBlock *, 4> sound, lemus::Artwork artwork,
                                         const juce::MemoryBlock *tape)
	: AudioProcessor([] {
		  BusesProperties b;
		  b = b.withOutput("Output", juce::AudioChannelSet::stereo(), true);
		  for (const char *name : kJackNames)
			  b = b.withOutput(name, juce::AudioChannelSet::mono(), false);
		  return b;
	  }()),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "drumulator", layout())
{
	m_mix = m_params.getRawParameterValue(kMixId);
	m_click = m_params.getRawParameterValue(kClickId);
	m_slider = m_params.getRawParameterValue(kSliderId);
	m_sync = m_params.getRawParameterValue(kSyncId);
	m_patterns = m_params.getRawParameterValue(kPatternsId);
	m_rt4 = m_params.getRawParameterValue(kRt4Id);
	m_rt3 = m_params.getRawParameterValue(kRt3Id);
	std::vector<uint8_t> snd;
	for (const auto *b : sound) {
		auto v = bytes(b);
		v.resize(16384, 0);
		snd.insert(snd.end(), v.begin(), v.end());
	}
	const auto prog = bytes(program);
	m_hasProgram = prog.size() >= 8192;
	m_machine.load(prog, snd);
	for (int i = 0; i < 26; ++i)
		m_noteMap[size_t(i)] = m_hasProgram ? int8_t(prog[size_t(0x18A3 + i)]) : kNoteMap[i];
	// OS 830405 has no MIDI table there: the same notes as OS 3.0
	if (m_hasProgram)
		for (int i = 0; i < 26; ++i)
			if (m_noteMap[size_t(i)] > 15 || m_noteMap[size_t(i)] < 0 || std::memcmp(prog.data() + 0x1EBC, "\x04\x04\x06", 3) != 0)
				m_noteMap[size_t(i)] = kNoteMap[i];
	if (m_hasProgram)
		m_machine.loadState(factoryFor(prog, snd, bytes(tape)));
	applyControls();
	m_queue.reserve(256);
	startTimerHz(10);
}

int DrumulatorProcessor::soundForNote(int note) const
{
	if (note < 35 || note > 60)
		return -1;
	const int s = m_noteMap[size_t(note - 35)];
	return s <= 12 ? s : -1;
}

bool DrumulatorProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	for (size_t i = 1; i < layouts.outputBuses.size(); ++i) {
		const auto &set = layouts.outputBuses.getReference(int(i));
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono())
			return false;
	}
	return layouts.inputBuses.isEmpty() || layouts.getMainInputChannelSet().isDisabled();
}

void DrumulatorProcessor::applyControls()
{
	m_machine.setMixVolume(m_mix->load() / 10.0);
	m_machine.setClickVolume(m_click->load() / 10.0);
	m_machine.setSlider(m_slider->load() / 10.0);
	auto &a = m_machine.analog();
	const double rt4 = m_rt4->load(), rt3 = m_rt3->load();
	if (rt4 != a.tomTrim(0) || rt3 != a.tomTrim(1)) {
		a.setTomTrim(0, rt4);
		a.setTomTrim(1, rt3);
		m_machine.wake(); // the toms' rest moves
	}
	for (int t = 0; t < 2; ++t)
		if (m_jumper[size_t(t)].load() != m_jumperApplied[size_t(t)]) {
			m_jumperApplied[size_t(t)] = m_jumper[size_t(t)].load();
			a.setTomOscJumper(t, m_jumperApplied[size_t(t)]);
			m_machine.wake();
		}
}

void DrumulatorProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	applyControls();
	m_machine.prepare(sampleRate);
	m_mixBuf.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	for (auto &b : m_jackBufs)
		b.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	m_hold = juce::roundToInt(kLatencySeconds * sampleRate);
	m_samples = 0;
	m_heldMidi.clear();
	m_heldMidi.reserve(1024);
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_stateCopy.reserve(8192); // the whole unit's state, about 5.4 KB
		if (!m_haveState)
			m_machine.saveState(m_stateCopy); // for a save before the first block is over: the machine is that block's
	}
	m_latency = juce::roundToInt(m_machine.latencySamples()) + m_hold;
	m_patternLate = drumulator::PatternPlayer::late(sampleRate);
	timerCallback();
	m_follow.prepare(sampleRate);
	m_player.prepare(sampleRate);
	m_notes.prepare(sampleRate, m_patternLate);
	if (m_byNotes) // what a note played is over
		m_player.ready(patterns() || synced());
}

void DrumulatorProcessor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// A unit just switched on, off or loaded: nothing plays from a note, and the keys are the user's.
void DrumulatorProcessor::patternsFresh()
{
	m_notes.reset();
	m_player.reset();
	if (m_byNotes)
		m_player.drive(m_machine.board(), m_keys, -1);
	m_byNotes = m_leaving = false; // (the next block starts it, with SYNC on PATTERN)
}

// SYNC set to PATTERN, or from it: once a block. m_player has the panel's keys and CLK/CASS IN then, until the unit is stopped
// again: on EXTERNAL CLOCK still for HOST, off it without a clock, where RUN/STOP would start nothing.
void DrumulatorProcessor::patternsOnOff(bool byNotes)
{
	const bool on = byNotes && m_machine.powered();
	if (!m_byNotes) {
		if (on) {
			patternsFresh();
			m_heldMidi.clear();
			m_syncHigh = m_syncLow = m_syncOwed = 0;
			m_syncSent = 0;
			m_lastTick = kNoTick;
			m_player.ready(true);
			m_byNotes = true;
		}
	} else if (on) {
		if (m_leaving) // (back again)
			m_player.ready(true);
		m_leaving = false;
	} else if (!m_leaving) {
		m_notes.reset();
		m_player.ready(synced());
		m_leaving = true;
	} else if (m_player.idle())
		patternsFresh();
}

// Before each sample while m_player has the unit: what the notes ask for.
void DrumulatorProcessor::playPatterns(int at)
{
	using Do = lemus::PatternNotes::Do;
	auto &b = m_machine.board();
	const auto what = m_notes.next(at);
	if (what == Do::Stop)
		m_player.stop(m_notes.place());
	else if (what != Do::Nothing && m_player.play(b, m_notes.pattern(), what == Do::Change, m_notes.place(), m_notes.per(), m_notes.tail()))
		m_notes.starts();
	m_player.drive(b, m_keys, m_notes.place());
}

void DrumulatorProcessor::setKey(int key, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({key, down});
}

void DrumulatorProcessor::playNote(int note, int velocity)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_uiNotes.emplace_back(note, velocity);
}

void DrumulatorProcessor::setPowered(bool on)
{
	if (on != m_powered.load()) {
		m_powered = on;
		m_powerChange = true;
	}
}

bool DrumulatorProcessor::synced() const { return m_sync->load() >= 0.5f; }

void DrumulatorProcessor::handleMidi(const juce::MidiMessage &m)
{
	if (!m_machine.powered())
		return;
	// the unit's own MIDI mode: the bytes into its MIDI IN board
	if (m_machine.board().midiListening()) {
		if (m.isSysEx() || m.isMetaEvent())
			return;
		const auto *d = m.getRawData();
		for (int i = 0; i < m.getRawDataSize(); ++i)
			m_machine.midiByte(d[i]);
		return;
	}
	// otherwise as OS 3.0's MIDI mode plays them: its note table, level = velocity / 8 (none under 8)
	if (!m.isNoteOn())
		return;
	const int s = soundForNote(m.getNoteNumber());
	const int level = m.getVelocity() >> 3;
	if (s < 0 || level == 0)
		return;
	if (s == 12) {
		m_machine.board().clickDirect();
		m_machine.wake();
	} else
		m_machine.playSound(s, level);
}

void DrumulatorProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	if (m_powerChange.exchange(false)) {
		if (m_powered)
			m_machine.powerOn();
		else
			m_machine.powerOff();
		patternsFresh();
	}
	if (m_haveState) {
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked()) {
			patternsFresh();
			m_machine.loadState(m_pendingState);
			for (int k = 0; k < drumulator::kKeyCount; ++k) { // the keys down are that unit's now, but for a note's
				if (m_pendingPressed)
					m_machine.setKey(k, false);
				m_keys[size_t(k)] = m_machine.board().key(k);
			}
			if (m_pendingPressed)
				m_machine.setFootswitch(1, false);
			m_haveState = false;
		}
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_queueLock);
		if (lock.isLocked()) {
			for (const auto &e : m_queue) {
				m_keys[size_t(e.key)] = e.down;
				if (!m_byNotes) // (else m_player presses them)
					m_machine.setKey(e.key, e.down);
				if (e.key == drumulator::kRunStop && e.down)
					m_syncSent = m_syncOwed = 0; // the sequencer starts at its next clock
			}
			m_queue.clear();
			for (const auto &[note, vel] : m_uiNotes)
				handleMidi(juce::MidiMessage::noteOn(1, note, juce::uint8(vel)));
			m_uiNotes.clear();
		}
	}
	applyControls();

	if (int(m_mixBuf.size()) < n) {
		m_mixBuf.assign(size_t(n), 0.0f);
		for (auto &b : m_jackBufs)
			b.assign(size_t(n), 0.0f);
	}
	// the channel jacks the host has on (outputs after the main one), and the one SERVICE's scope
	// probes
	float *jacks[drumulator::kJacks] = {};
	bool on[drumulator::kJacks] = {};
	bool anyJack = false;
	const int probe = m_probe.load(std::memory_order_relaxed);
	for (int j = 0; j < drumulator::kJacks; ++j) {
		on[j] = outputOn(j);
		if (on[j] || j == probe) {
			jacks[j] = m_jackBufs[size_t(j)].data();
			anyJack = true;
		}
	}

	const bool byNotes = patterns(); // (what the DAW's notes do)
	patternsOnOff(byNotes);
	if (m_byNotes)
		m_notes.block(getPlayHead(), n, isNonRealtime(), drumulator::PatternPlayer::bpm(m_machine.board()));

	// SYNC: the host's transport as CLK/CASS IN's 24 ppqn
	m_follow.block(getPlayHead(), n, synced() && !byNotes && !m_byNotes, isNonRealtime());
	const int pulseLen = juce::jmax(1, juce::roundToInt(1e-3 * m_rate));

	auto render = [&](int from, int to) {
		for (int i = from; i < to;) {
			int len = to - i;
			if (m_byNotes) { // (a sample at a time)
				playPatterns(i);
				len = 1;
			} else if (m_follow.playing() || m_follow.next() != nullptr || m_syncOwed > 0 || m_syncHigh > 0 || m_syncLow > 0) {
				const bool played = m_follow.now().playing;
				bool jumps = false;
				while (m_follow.turns(i))
					jumps = jumps || m_follow.now().came != lemus::Follow::Came::On;
				const bool playing = m_follow.now().playing;
				if (played && !playing) { // the rest of the 16th's clocks go out at once: the unit stands at the start of its next step
					const int rest = int((6 - m_syncSent % 6) % 6);
					m_syncOwed += rest;
					m_syncSent += rest;
					m_lastTick = kNoTick;
				}
				// sample by sample: a 1 ms pulse for each 24th of a quarter note, at its own time or,
				// for those a start or a jump has missed of the 16th it falls in, as soon as the line is free
				const int64_t tick = playing ? int64_t(std::floor(m_follow.clock(m_follow.now(), i) + 1e-9)) : m_lastTick;
				if (jumps ? tick != m_lastTick : tick > m_lastTick) { // (a DAW whose tempo changed can step back a little: it had those)
					// as many clocks as bring the unit's count to the host's place in the 16th: one a 24th
					const int owed = int((((tick + 1 - m_syncSent) % 6) + 6) % 6);
					m_syncOwed += owed;
					m_syncSent += owed;
					m_lastTick = tick;
				}
				if (m_syncOwed > 0 && m_syncHigh == 0 && m_syncLow == 0) {
					m_syncHigh = pulseLen;
					m_syncLow = 2 * pulseLen;
					--m_syncOwed;
				}
				m_machine.board().setSyncIn(m_syncHigh > 0);
				if (m_syncHigh > 0)
					--m_syncHigh;
				else if (m_syncLow > 0)
					--m_syncLow;
				len = 1;
			}
			float *jp[drumulator::kJacks];
			for (int j = 0; j < drumulator::kJacks; ++j)
				jp[j] = jacks[j] != nullptr ? jacks[j] + i : nullptr;
			m_machine.render(m_mixBuf.data() + i, anyJack ? jp : nullptr, len);
			i += len;
		}
	};

	// With SYNC on PATTERN the notes pick segments as they come, and nothing else is for the unit.
	int pos = 0;
	if (byNotes && m_byNotes)
		for (const auto event : midi) {
			const auto *d = event.data;
			const int kind = event.numBytes > 2 ? d[0] & 0xf0 : 0;
			const int at = juce::jlimit(pos, n, event.samplePosition);
			render(pos, at);
			pos = at;
			if (kind == 0x90 && d[2] > 0)
				m_notes.on(d[1]);
			else if (kind == 0x90 || kind == 0x80)
				m_notes.off(d[1]);
			else if (kind == 0xb0 && (d[1] == 120 || d[1] == 123)) // (all notes off)
				m_notes.allOff();
		}

	// the host's MIDI joins the held queue, due kLatencySeconds after it arrives
	for (const auto event : midi)
		if (!byNotes && event.numBytes <= 3 && m_heldMidi.size() < m_heldMidi.capacity()) // never allocating here (a MidiMessage of a SysEx, none of its own, would)
			m_heldMidi.push_back({m_samples + juce::jlimit(0, n, event.samplePosition) + m_hold, event.getMessage()});
	midi.clear();
	size_t next = 0;
	while (next < m_heldMidi.size() && m_heldMidi[next].due < m_samples + n) {
		const int at = juce::jlimit(pos, n, int(m_heldMidi[next].due - m_samples));
		if (at > pos) {
			render(pos, at);
			pos = at;
		}
		handleMidi(m_heldMidi[next].msg);
		++next;
	}
	m_heldMidi.erase(m_heldMidi.begin(), m_heldMidi.begin() + std::ptrdiff_t(next));
	if (pos < n)
		render(pos, n);
	m_samples += n;

	// MIX OUT on the main output's channels; the jacks on theirs; all at the level standard
	const float gain = outputGain();
	auto mainBus = getBusBuffer(buffer, false, 0);
	for (int ch = 0; ch < mainBus.getNumChannels(); ++ch)
		mainBus.copyFrom(ch, 0, m_mixBuf.data(), n, gain);
	for (int j = 0; j < drumulator::kJacks; ++j)
		if (on[j]) {
			auto b = getBusBuffer(buffer, false, j + 1);
			for (int ch = 0; ch < b.getNumChannels(); ++ch)
				b.copyFrom(ch, 0, jacks[j], n, gain);
		}
	m_asleep.store(m_machine.asleep(), std::memory_order_relaxed);
	if (probe >= 0 && probe <= drumulator::kJacks) {
		const float *src = probe == drumulator::kJacks ? m_mixBuf.data() : m_jackBufs[size_t(probe)].data();
		uint32_t w = m_probeWrite.load(std::memory_order_relaxed);
		for (int i = 0; i < n; ++i)
			m_probeRing[size_t(w++ & (kProbeRing - 1))] = src[i] * float(drumulator::Machine::kVoltsFullScale);
		m_probeWrite.store(w, std::memory_order_release);
	}

	{
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked() && !m_haveState)
			m_machine.saveState(m_stateCopy), m_copyPressed = m_byNotes && m_player.hands(); // reuses the buffer: no allocation once it has grown
	}
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (lock.isLocked()) {
		m_display.lights = m_machine.display();
		for (int k = 0; k < drumulator::kKeyCount; ++k)
			m_display.keys[size_t(k)] = m_machine.board().key(k);
		m_display.midiMode = m_machine.board().midiListening();
		const bool played = m_byNotes && m_player.playing();
		m_display.segment = played ? m_player.segment(m_machine.board()) : -1;
		m_display.bpm = played ? m_notes.bpm() : 0;
	}
}

DrumulatorProcessor::Display DrumulatorProcessor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *DrumulatorProcessor::createEditor() { return new DrumulatorEditor(*this); }

void DrumulatorProcessor::readProbe(float *out, int n) const
{
	const uint32_t w = m_probeWrite.load(std::memory_order_acquire);
	n = juce::jmin(n, kProbeRing);
	for (int i = 0; i < n; ++i)
		out[i] = m_probeRing[size_t((w - uint32_t(n) + uint32_t(i)) & (kProbeRing - 1))];
}

bool DrumulatorProcessor::outputOn(int jack) const
{
	const auto *bus = getBus(false, jack + 1);
	return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

void DrumulatorProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", modelVersion(), nullptr);
	state.setProperty("powered", m_powered.load(), nullptr);
	std::vector<uint8_t> unit;
	bool pressed = false;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		unit = m_haveState ? m_pendingState : m_stateCopy;
		pressed = m_haveState ? m_pendingPressed : m_copyPressed;
	}
	if (unit.empty())
		unit = m_machine.saveState(); // no audio has run yet: the machine is ours
	state.setProperty("unit", juce::var(juce::MemoryBlock(unit.data(), unit.size())), nullptr);
	if (pressed) // a note's own keys, one maybe down in it
		state.setProperty("noteKeys", true, nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void DrumulatorProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = juce::jlimit(1, kModelVersion, int(state.getProperty("model", 1)));
	const bool powered = state.getProperty("powered", true), pressed = state.getProperty("noteKeys", false);
	std::vector<uint8_t> unit;
	if (auto *block = state.getProperty("unit").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		unit.assign(p, p + block->getSize());
	}
	state.removeProperty("unit", nullptr);
	state.removeProperty("powered", nullptr);
	state.removeProperty("model", nullptr);
	state.removeProperty("noteKeys", nullptr);
	if (!state.getChildWithProperty("id", kPatternsId).isValid()) { // from before SYNC: PATTERN
		juce::ValueTree off("PARAM");
		off.setProperty("id", kPatternsId, nullptr);
		off.setProperty("value", 0, nullptr);
		state.appendChild(off, nullptr);
	}
	m_params.replaceState(state);
	timerCallback(); // the latency with SYNC as loaded
	if (standaloneApp()) // the app has no transport for HOST to follow: a state from a DAW loads with it off
		if (auto *sync = m_params.getParameter(kSyncId))
			sync->setValueNotifyingHost(0.0f);
	if (!unit.empty() && m_hasProgram) {
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_pendingState = unit;
		m_stateCopy = unit;
		m_pendingPressed = m_copyPressed = pressed;
		m_haveState = true;
	}
	setPowered(powered);
}
