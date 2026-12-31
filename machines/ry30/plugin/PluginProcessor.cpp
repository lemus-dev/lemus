#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <utility>

namespace {

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

std::vector<uint8_t> bytes(const juce::MemoryBlock *b)
{
	if (b == nullptr)
		return {};
	const auto *p = static_cast<const uint8_t *>(b->getData());
	return {p, p + b->getSize()};
}

// The factory state (ry30::Machine::factoryState), made once per program and wave ROMs in a process.
std::vector<uint8_t> factoryFor(const std::vector<uint8_t> &program, const std::vector<uint8_t> &wave)
{
	static std::mutex lock;
	static std::map<std::vector<uint8_t>, std::vector<uint8_t>> cache;
	const std::lock_guard<std::mutex> g(lock);
	auto key = program;
	key.insert(key.end(), wave.begin(), wave.begin() + std::min<size_t>(wave.size(), 0x1000));
	if (const auto it = cache.find(key); it != cache.end())
		return it->second;
	auto state = ry30::Machine::factoryState(program, wave);
	cache.emplace(std::move(key), state);
	return state;
}

} // namespace

const juce::StringArray &RY30Processor::selectorNames()
{
	static const juce::StringArray names{"PITCH", "DECAY", "PAN", "FILTER", "BALANCE"};
	return names;
}

Layout RY30Processor::layout()
{
	Layout l;
	auto two = [](const juce::String &unit = {}) {
		return juce::AudioParameterFloatAttributes()
		    .withStringFromValueFunction([unit](float v, int) { return juce::String(v, 2) + unit; })
		    .withValueFromStringFunction([](const juce::String &s) { return s.retainCharacters("+-.0123456789").getFloatValue(); });
	};
	auto signedTwo = juce::AudioParameterFloatAttributes()
	                     .withStringFromValueFunction([](float v, int) { return (v > 0.0049f ? "+" : "") + juce::String(v, 2); })
	                     .withValueFromStringFunction([](const juce::String &s) { return s.retainCharacters("+-.0123456789").getFloatValue(); });
	// VOLUME and DATA on a 0-10 scale (the panel prints none), the wheel about its centre (it springs
	// back there), the PARAMETER selector by its positions
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kVolumeId, 1), "Volume", juce::NormalisableRange<float>(0.0f, 10.0f), 8.0f, two()));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kDataId, 1), "Data", juce::NormalisableRange<float>(0.0f, 10.0f), 5.0f, two()));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kWheelId, 1), "Control Wheel", juce::NormalisableRange<float>(-5.0f, 5.0f), 0.0f, signedTwo));
	l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID(kSelectorId, 1), "Parameter Selector", selectorNames(), 0));
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kSyncId, 1), "Sync", false));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kPatternsId, 1), "Notes Play Patterns", false, juce::AudioParameterBoolAttributes().withAutomatable(false)));
	return l;
}

RY30Processor::RY30Processor(const juce::MemoryBlock *program, const juce::MemoryBlock *wave1, const juce::MemoryBlock *wave2,
                             const juce::MemoryBlock *lcdFont, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
	                     .withOutput("OUTPUT", juce::AudioChannelSet::stereo(), true)
	                     .withOutput("INDIV OUT 1", juce::AudioChannelSet::mono(), false)
	                     .withOutput("INDIV OUT 2", juce::AudioChannelSet::mono(), false)),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "ry30", layout())
{
	m_volume = m_params.getRawParameterValue(kVolumeId);
	m_data = m_params.getRawParameterValue(kDataId);
	m_wheel = m_params.getRawParameterValue(kWheelId);
	m_selector = m_params.getRawParameterValue(kSelectorId);
	m_sync = m_params.getRawParameterValue(kSyncId);
	m_patterns = m_params.getRawParameterValue(kPatternsId);
	auto prog = bytes(program);
	auto wave = bytes(wave1);
	auto hi = bytes(wave2);
	m_waveOk = wave.size() == 0x100000 && hi.size() == 0x100000;
	wave.resize(0x100000, 0);
	hi.resize(0x100000, 0);
	wave.insert(wave.end(), hi.begin(), hi.end());
	if (prog.size() == ry30::kProgramSize)
		m_firmware = ry30::Board::firmwareVersion(prog);
	else
		prog.clear();
	if (lcdFont != nullptr && lcdFont->getSize() == 4096)
		m_lcdFont = bytes(lcdFont);
	m_machine = std::make_unique<ry30::Machine>(prog, wave);
	if (!prog.empty())
		m_machine->loadState(factoryFor(prog, wave));
	m_queue.reserve(256);
	applyControls();
	startTimerHz(10);
}

bool RY30Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	// the INDIV OUT jacks: mono, or off (a stereo request is refused, so a host asks again with mono)
	for (size_t i = 1; i < layouts.outputBuses.size(); ++i) {
		const auto &set = layouts.outputBuses.getReference(int(i));
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono())
			return false;
	}
	return layouts.inputBuses.isEmpty() || layouts.getMainInputChannelSet().isDisabled();
}

void RY30Processor::applyControls()
{
	m_machine->setVolume(m_volume->load() / 10.0);
	auto &b = m_machine->board();
	b.setData(m_data->load() / 10.0);
	b.setWheel(0.5 + m_wheel->load() / 10.0);
	b.setSelector(juce::jlimit(0, ry30::kSelectorPositions - 1, juce::roundToInt(m_selector->load())));
	m_users[size_t(ry30::kKeyCount)] = m_footswitch.load();
	if (!m_byNotes) // (else m_player's)
		b.setFootswitch(m_footswitch.load());
}

void RY30Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	applyControls();
	m_machine->prepare(sampleRate);
	for (auto &b : m_bufs)
		b.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_stateCopy.reserve(ry30::Machine::stateSize() + 256);
		if (!m_haveState)
			m_machine->saveState(m_stateCopy); // for a save before the first block is over: the machine is that block's
	}
	lemus::MidiClock::Times times;
	times.hold = kStartTaken;
	times.find = kLocateLongest;
	m_latency = juce::roundToInt(m_machine->latencySamples() + kFirmwareLagSeconds * sampleRate);
	m_patternLate = ry30::PatternPlayer::late(sampleRate);
	timerCallback();
	m_clock.prepare(sampleRate, times);
	m_player.prepare(sampleRate);
	m_notes.prepare(sampleRate, m_patternLate);
	if (m_byNotes) // what a note played is over
		m_player.ready(patterns() || synced());
}

void RY30Processor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// The unit just switched on or loaded: nothing plays from a note.
void RY30Processor::patternsFresh()
{
	m_notes.reset();
	m_player.reset();
	m_byNotes = m_leaving = false; // (this block starts it, with SYNC on PATTERN)
}

// SYNC set to PATTERN, or from it: once a block. m_player has the panel's keys and MIDI IN then, until the unit is stopped again: on
// MIDI clock still for HOST, on its own for OFF.
void RY30Processor::patternsOnOff(bool on)
{
	if (!m_byNotes) {
		if (on) {
			m_clock.restart(false);
			m_locating = m_stopping = -1;
			m_notes.reset();
			m_player.reset();
			m_player.ready(true);
			m_byNotes = true;
			m_leaving = false;
		}
	} else if (on) {
		if (m_leaving) // (back again)
			m_player.ready(true);
		m_leaving = false;
	} else if (!m_leaving || m_leavesTo != synced()) {
		m_notes.reset();
		m_leavesTo = synced();
		m_player.ready(m_leavesTo);
		m_leaving = true;
	} else if (m_player.idle()) {
		m_syncWas = m_leavesTo; // (the unit's own SYNC CLOCK is set to that already)
		m_ownClock = false;
		m_byNotes = m_leaving = false;
	}
}

// Before each sample while m_player has the unit: what the notes ask for.
void RY30Processor::playPatterns(int at)
{
	using Do = lemus::PatternNotes::Do;
	auto &b = m_machine->board();
	const auto what = m_notes.next(at);
	if (what == Do::Stop)
		m_player.stop(m_notes.place());
	else if (what != Do::Nothing && m_player.play(b, m_notes.pattern(), what == Do::Change, m_notes.place(), m_notes.per(), m_notes.tail()))
		m_notes.starts();
	m_player.drive(b, m_users, m_notes.place());
}

void RY30Processor::setKey(int key, bool down, float velocity)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({key, down, velocity});
}

void RY30Processor::setFootswitch(bool pressed) { m_footswitch = pressed; }

void RY30Processor::setPowered(bool on)
{
	if (on != m_powered.load()) {
		m_powered = on;
		m_powerChange = true;
	}
}

bool RY30Processor::indivOn(int jack) const
{
	const auto *bus = getBus(false, 1 + jack);
	return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

// The host's MIDI into MIDI IN, as the bytes go on the line. A host's own SysEx (Logic's tuning
// messages at each Play) would hold the line for a while: only Yamaha's (F0 43) goes in.
void RY30Processor::midiIn(const juce::MidiMessageMetadata &m)
{
	const auto *d = m.data; // (not getMessage(): one of a SysEx takes memory)
	const int n = m.numBytes;
	if (!m_machine->powered() || n <= 0 || d[0] == 0xff)
		return;
	if (d[0] == 0xf0 && !(n > 2 && d[1] == 0x43))
		return;
	for (int i = 0; i < n; ++i)
		m_machine->board().midiIn(d[i]);
	m_machine->wake();
}

void RY30Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	auto &board = m_machine->board();
	if (m_powerChange.exchange(false)) {
		if (m_powered)
			m_machine->powerOn();
		else
			m_machine->powerOff();
		m_midiOut.reset(); // a message half sent went with the power
		if (m_byNotes) { // (as m_player had it: its keys down, on MIDI clock)
			m_player.reset();
			m_player.drive(board, m_users, -1);
			m_syncWas = true;
		}
		patternsFresh();
	}
	if (m_haveState) {
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked()) {
			// the whole unit, or (a state of another build, or a damaged one) its memory alone, powered on
			if (!m_machine->loadState(m_pendingState)) {
				m_machine->loadRam(m_pendingRam);
				m_machine->saveState(m_stateCopy); // for a save before this block is over: the machine is the block's
			}
			m_haveState = false;
			m_syncWas = m_pendingSync; // as saved: with SYNC off there too the session's own SYNC CLOCK stays
			m_ownClock = false;
			m_clock.restart(false);
			m_locating = m_stopping = -1;
			patternsFresh();
			// Saved playing on the other clock (its own with SYNC on, or the DAW's and SYNC now off): stopped, as it
			// changes only then, and it would play on past the DAW's Stop or wait for a clock that doesn't come.
			const bool onMidi = board.ram()[ry30::Board::kSyncClockAddr] == 1;
			if (board.ram()[ry30::kRunningAddr] != 0 && !patterns() && (synced() ? !onMidi : m_pendingSync && onMidi))
				board.midiIn(0xfc);
		}
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_queueLock);
		if (lock.isLocked()) {
			for (const auto &e : m_queue) {
				if (e.key >= kPadBase)
					board.setPad(e.key - kPadBase, e.down, e.velocity);
				else {
					board.setKey(e.key, e.down);
					if (e.key >= 0 && e.key < ry30::kKeyCount)
						m_users[size_t(e.key)] = e.down;
					m_player.touched(); // (with SYNC on PATTERN the keys are its to press)
				}
			}
			m_queue.clear();
		}
	}
	applyControls();

	if (int(m_bufs[0].size()) < n)
		for (auto &b : m_bufs)
			b.assign(size_t(n), 0.0f);
	const bool one = indivOn(0), two = indivOn(1);
	float *outs[ry30::Machine::kOutputs] = {m_bufs[0].data(), m_bufs[1].data(), one ? m_bufs[2].data() : nullptr, two ? m_bufs[3].data() : nullptr};

	// SYNC sets the unit's own SYNC CLOCK once its sequencer has stopped: HOST puts it on MIDI, turning
	// it OFF back on INTERNAL
	const bool byNotes = patterns(); // (what the host's notes do)
	patternsOnOff(byNotes);
	const bool sync = synced() && !m_byNotes;
	if (!m_byNotes && sync != std::exchange(m_syncWas, sync))
		m_ownClock = !sync;
	auto &ram = board.ram();
	if (!m_byNotes && (sync ? ram[ry30::Board::kSyncClockAddr] != 1 : m_ownClock) && ram[ry30::kRunningAddr] == 0) {
		ram[ry30::Board::kSyncClockAddr] = sync ? 1 : 0;
		m_ownClock = false;
	}
	const bool hand = m_byNotes && m_machine->powered();
	if (hand)
		m_notes.block(getPlayHead(), n, isNonRealtime(), ry30::PatternPlayer::bpm(board));
	auto render = [&](int from, int to) {
		while (from < to) {
			const int len = hand ? 1 : to - from; // (m_player's a sample at a time)
			if (hand)
				playPatterns(from);
			float *o[ry30::Machine::kOutputs];
			for (int k = 0; k < ry30::Machine::kOutputs; ++k)
				o[k] = outs[k] != nullptr ? outs[k] + from : nullptr;
			m_machine->render(o, len);
			from += len;
		}
	};
	// The notes pick patterns as they come, and nothing else is for the unit.
	const auto noteIn = [&](const juce::MidiMessageMetadata &m) {
		const int kind = hand && m.numBytes > 2 ? m.data[0] & 0xf0 : 0;
		if (kind == 0x90 && m.data[2] > 0)
			m_notes.on(m.data[1]);
		else if (kind == 0x90 || kind == 0x80)
			m_notes.off(m.data[1]);
		else if (kind == 0xb0 && (m.data[1] == 120 || m.data[1] == 123))
			m_notes.allOff();
	};
	const auto patternMode = [&] { return board.ram()[kPatternModeAddr] == 1; };
	int pos = 0;
	auto sendByte = [&](uint8_t b) {
		board.midiIn(b);
		m_machine->wake();
		if (b == 0xfa)
			m_startedAt = pos;
	};

	auto it = midi.cbegin();
	auto runTo = [&](int at) {
		const int ran = juce::jmax(0, at - pos);
		render(pos, at);
		pos += ran;
		if (m_stopping >= 0)
			m_stopping += ran;
		if (m_locating >= 0)
			m_locating += ran;
	};
	// then the host's transport as MIDI clock, Start and Stop (host/MidiClock.h). The unit takes a Song Position in song
	// mode only: there a start away from the top is Song Position (F2, in 16ths), then Continue (FB) once the firmware
	// has located it. In pattern mode Continue goes on from where it stopped (the owner's manual, MIDI data format), off
	// the host's bars, so there it is always Start, the pattern from its step 1, on the host's bar line; after a jump's
	// stop it waits for the unit to have stopped, a millisecond or two: with the two together it missed the first
	// clock at one jump in three and played on a clock late.
	const auto located = [&] {
		const bool busy = !board.midiInIdle() || board.ram()[kSystemMessageAddr] != 0;
		m_locateSeen = m_locateSeen || (board.midiInIdle() && busy);
		return (!busy && (m_locateSeen || m_locating >= kLocateFloor * m_rate)) || m_locating >= kLocateGiveUp * m_rate;
	};
	const auto stopped = [&] {
		return (board.midiInIdle() && board.ram()[ry30::kRunningAddr] == 0 && pos - m_startedAt >= kStartTaken * m_rate) || m_stopping >= kLocateGiveUp * m_rate;
	};
	const int poll = juce::jmax(1, juce::roundToInt(kLocatePoll * m_rate));
	int pollAt = 0; // where a start under way is looked at next: here, then each kLocatePoll
	using Sync = lemus::MidiClock::Event;
	m_clock.block(getPlayHead(), n, sync && ram[ry30::Board::kSyncClockAddr] == 1, isNonRealtime());
	// in time order: the host's MIDI and the sync messages, rendering up to each
	for (;;) {
		const bool song = !patternMode();
		const auto e = m_byNotes ? Sync{} : m_clock.next(pos, song);
		const int nextClock = !e ? n : e.what == Sync::Start ? juce::jmin(n, juce::jmax(e.at, pollAt)) : e.at;
		if (it != midi.cend() && juce::jlimit(0, n, (*it).samplePosition) <= nextClock) {
			runTo(juce::jlimit(0, n, (*it).samplePosition));
			if (byNotes)
				noteIn(*it);
			else
				midiIn(*it);
			++it;
			continue;
		}
		runTo(nextClock);
		if (!e || pos >= n)
			break;
		if (e.what == Sync::Start) {
			const int s = song ? int(juce::jmin(int64_t(16383), e.sixteenth)) : 0; // (a Song Position goes no further, measure 1024 in 4/4)
			if (m_stopping >= 0 && !song && !stopped()) {
				pollAt = pos + poll;
				continue;
			}
			if (s > 0) {
				if (m_locating < 0 || s != m_locatingFor) {
					sendByte(0xf2);
					sendByte(uint8_t(s & 0x7f));
					sendByte(uint8_t((s >> 7) & 0x7f));
					m_locating = 0;
					m_locatingFor = s;
					m_locateSeen = false;
					pollAt = pos + poll;
					continue;
				}
				if (!located()) {
					pollAt = pos + poll;
					continue;
				}
			}
			sendByte(s > 0 ? 0xfb : 0xfa);
			m_locating = m_stopping = -1;
		} else if (e.what == Sync::Stop) {
			sendByte(0xfc);
			m_locating = -1;
			m_stopping = 0;
			pollAt = pos + poll;
		} else
			sendByte(0xf8);
		m_clock.sent(e, pos);
	}
	runTo(n);
	if (!m_clock.playing())
		m_locating = m_stopping = -1;
	m_startedAt = juce::jmax(-(1 << 20), m_startedAt - n);

	// OUTPUT on the main bus (a mono main: L/MONO with nothing in R, the two summed as the jack does),
	// each INDIV OUT on its own; every channel written (RULES.md, "The shell")
	auto mainBus = getBusBuffer(buffer, false, 0);
	if (mainBus.getNumChannels() == 1) {
		auto *d = mainBus.getWritePointer(0);
		for (int i = 0; i < n; ++i)
			d[i] = 0.5f * (m_bufs[0][size_t(i)] + m_bufs[1][size_t(i)]);
	} else
		for (int ch = 0; ch < mainBus.getNumChannels(); ++ch)
			mainBus.copyFrom(ch, 0, m_bufs[size_t(ch & 1)].data(), n);
	for (int j = 0; j < 2; ++j) {
		if (getBus(false, 1 + j) == nullptr)
			continue;
		auto b = getBusBuffer(buffer, false, 1 + j);
		for (int ch = 0; ch < b.getNumChannels(); ++ch) {
			if (j == 0 ? one : two)
				b.copyFrom(ch, 0, m_bufs[size_t(2 + j)].data(), n);
			else
				b.clear(ch, 0, n);
		}
	}
	for (int ch = getTotalNumOutputChannels(); ch < buffer.getNumChannels(); ++ch)
		buffer.clear(ch, 0, n);
	m_asleep.store(m_machine->asleep(), std::memory_order_relaxed);

	midi.clear();
	takeMidiOut(midi);

	{
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked() && !m_haveState)
			m_machine->saveState(m_stateCopy); // reuses the buffer: no allocation once it has grown
	}
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (lock.isLocked()) {
		const auto &lcd = board.lcd();
		std::memcpy(m_display.text[0], lcd.ddram, ry30::kLcdColumns);
		std::memcpy(m_display.text[1], lcd.ddram + 0x40, ry30::kLcdColumns);
		std::memcpy(m_display.cgram, lcd.cgram, 64);
		const bool on = m_machine->powered();
		m_display.on = lcd.displayOn && on;
		m_display.cursor = lcd.cursor();
		m_display.blink = lcd.blinkOn;
		m_display.underline = lcd.cursorOn;
		m_display.beatLed = on && board.led(0);
		m_display.senseLed = on && board.led(1);
		for (int k = 0; k < ry30::kKeyCount; ++k)
			m_display.keys[size_t(k)] = board.key(k);
		for (int p = 0; p < ry30::kPadCount; ++p)
			m_display.pads[size_t(p)] = board.pad(p);
		m_display.footswitch = m_footswitch.load();
		m_display.running = on && board.ram()[ry30::kRunningAddr] != 0;
		m_display.pattern = hand && m_player.playing() ? m_player.pattern(board) : -1;
		m_display.bpm = m_display.pattern >= 0 ? m_notes.bpm() : 0;
	}
}

// MIDI out as the SCI sends it: whole messages this block, a message still being sent kept for the
// next one (host/MidiOut.h). No allocation.
void RY30Processor::takeMidiOut(juce::MidiBuffer &midi)
{
	uint8_t bytes[256];
	while (const int count = m_machine->board().takeMidiOut(bytes, int(sizeof bytes)))
		midiOutBytes(bytes, size_t(count), midi);
}

void RY30Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	m_midiOut.add(bytes, count, midi);
}

RY30Processor::Display RY30Processor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *RY30Processor::createEditor() { return new RY30Editor(*this); }

void RY30Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	state.setProperty("powered", m_powered.load(), nullptr);
	std::vector<uint8_t> unit, ram;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		unit = m_haveState ? m_pendingState : m_stateCopy;
		if (m_haveState)
			ram = m_pendingRam;
	}
	if (unit.empty() && ram.empty())
		unit = m_machine->saveState(); // no audio has run yet: the machine is ours
	state.setProperty("unit", juce::var(juce::MemoryBlock(unit.data(), unit.size())), nullptr);
	// the SRAM alone too: what a build whose state differs keeps (patterns, songs, voices, settings)
	if (const uint8_t *own = ry30::Board::ramIn(unit); own != nullptr && ram.size() != ry30::kRamSize)
		ram.assign(own, own + ry30::kRamSize);
	if (!ram.empty())
		state.setProperty("ram", juce::var(juce::MemoryBlock(ram.data(), ram.size())), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void RY30Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	const bool powered = state.getProperty("powered", true);
	std::vector<uint8_t> unit, ram;
	if (auto *block = state.getProperty("unit").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		unit.assign(p, p + block->getSize());
	}
	if (auto *block = state.getProperty("ram").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		ram.assign(p, p + block->getSize());
	}
	for (const char *k : {"unit", "ram", "powered", "model"})
		state.removeProperty(k, nullptr);
	if (!state.getChildWithProperty("id", kPatternsId).isValid()) { // from before SYNC: PATTERN
		juce::ValueTree off("PARAM");
		off.setProperty("id", kPatternsId, nullptr);
		off.setProperty("value", 0, nullptr);
		state.appendChild(off, nullptr);
	}
	m_params.replaceState(state);
	timerCallback(); // the latency with SYNC as loaded
	const bool savedSync = synced();
	if (standaloneApp()) // the app has no transport for SYNC to follow: a state from a DAW loads with it off
		if (auto *sync = m_params.getParameter(kSyncId))
			sync->setValueNotifyingHost(0.0f);
	if (romLoaded() && (!unit.empty() || ram.size() == ry30::kRamSize)) {
		// a state this build can't take falls back to the SRAM alone (processBlock)
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_pendingState = std::move(unit);
		m_pendingRam = std::move(ram);
		m_pendingSync = savedSync;
		m_stateCopy = m_pendingState;
		m_haveState = true;
	}
	setPowered(powered);
}
