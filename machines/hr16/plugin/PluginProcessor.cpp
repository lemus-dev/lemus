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

constexpr float kSliderDefault = 5.0f; // the data slider at mid travel

// The factory state (hr16::Machine::factoryState), made once per firmware and sound ROMs in a process.
std::vector<uint8_t> factoryFor(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound)
{
	static std::mutex lock;
	static std::map<std::vector<uint8_t>, std::vector<uint8_t>> cache;
	const std::lock_guard<std::mutex> g(lock);
	auto key = program;
	key.insert(key.end(), sound.begin(), sound.begin() + std::min<size_t>(sound.size(), 0x1000));
	if (const auto it = cache.find(key); it != cache.end())
		return it->second;
	auto state = hr16::Machine::factoryState(program, sound, kSliderDefault / 10.0);
	cache.emplace(std::move(key), state);
	return state;
}

} // namespace

Layout Hr16Processor::layout()
{
	Layout l;
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); });
	// VOLUME (OUT 1) and the data slider, SELECT as the panel prints it, on a 0-10 scale (the panel
	// prints none)
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kVolumeId, 1), "Volume", juce::NormalisableRange<float>(0.0f, 10.0f), 8.0f, attrs));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kSliderId, 1), "Select", juce::NormalisableRange<float>(0.0f, 10.0f), kSliderDefault, attrs));
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kSyncId, 1), "Sync", false));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kPatternsId, 1), "Notes Play Patterns", false, juce::AudioParameterBoolAttributes().withAutomatable(false)));
	return l;
}

Hr16Processor::Hr16Processor(hr16::Model model, const juce::MemoryBlock *program, const juce::MemoryBlock *u16, const juce::MemoryBlock *u15,
                             const juce::MemoryBlock *lcdFont, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
	                     .withOutput("OUT 1", juce::AudioChannelSet::stereo(), true)
	                     .withOutput("OUT 2", juce::AudioChannelSet::stereo(), false)),
	  m_model(model), m_artwork(std::move(artwork)), m_params(*this, nullptr, model == hr16::Model::Hr16b ? "hr16b" : "hr16", layout())
{
	m_volume = m_params.getRawParameterValue(kVolumeId);
	m_slider = m_params.getRawParameterValue(kSliderId);
	m_sync = m_params.getRawParameterValue(kSyncId);
	m_patterns = m_params.getRawParameterValue(kPatternsId);
	auto prog = bytes(program);
	auto sound = bytes(u16);
	sound.resize(0x80000, 0x80);
	auto hi = bytes(u15);
	hi.resize(0x80000, 0x80);
	sound.insert(sound.end(), hi.begin(), hi.end());
	if (!prog.empty() && hr16::Board::prepareRom(prog))
		m_firmware = hr16::Board::firmwareVersion(prog);
	else
		prog.clear();
	if (lcdFont != nullptr && lcdFont->getSize() == 4096)
		m_lcdFont = bytes(lcdFont);
	m_machine = std::make_unique<hr16::Machine>(prog, sound);
	if (!prog.empty())
		m_machine->loadState(factoryFor(prog, sound));
	m_queue.reserve(256);
	applyControls();
	startTimerHz(10);
}

bool Hr16Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	for (size_t i = 1; i < layouts.outputBuses.size(); ++i) {
		const auto &set = layouts.outputBuses.getReference(int(i));
		if (!set.isDisabled() && set != juce::AudioChannelSet::stereo() && set != juce::AudioChannelSet::mono())
			return false;
	}
	return layouts.inputBuses.isEmpty() || layouts.getMainInputChannelSet().isDisabled();
}

void Hr16Processor::applyControls()
{
	m_machine->setVolume(m_volume->load() / 10.0);
	m_machine->board().setSlider(m_slider->load() / 10.0);
}

void Hr16Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	applyControls();
	m_machine->prepare(sampleRate);
	for (auto &b : m_bufs)
		b.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_stateCopy.reserve(hr16::Board::stateSize() + 256);
		if (!m_haveState)
			m_machine->saveState(m_stateCopy); // for a save before the first block is over: the machine is that block's
	}
	lemus::MidiClock::Times times;
	times.gap = 0.005;
	times.clockGap = 0.002;
	m_latency = juce::roundToInt(m_machine->latencySamples());
	m_patternLate = hr16::PatternPlayer::late(sampleRate);
	timerCallback();
	m_clock.prepare(sampleRate, times);
	m_player.prepare(sampleRate);
	m_notes.prepare(sampleRate, m_patternLate);
	if (m_byNotes) // what a note played is over
		m_player.ready();
}

void Hr16Processor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// The unit just switched on or loaded: nothing plays from a note.
void Hr16Processor::patternsFresh()
{
	m_notes.reset();
	m_player.reset();
	m_byNotes = m_leaving = false; // (this block starts it, with SYNC on PATTERN)
}

// SYNC set to PATTERN, or from it: once a block. m_player has the panel's keys and MIDI IN then, until the unit is stopped again.
void Hr16Processor::patternsOnOff(bool on)
{
	if (!m_byNotes) {
		if (on) {
			m_clock.restart(false);
			m_notes.reset();
			m_player.reset();
			m_player.ready(std::exchange(m_opened, false));
			m_byNotes = true;
			m_leaving = false;
		}
	} else if (on) {
		m_leaving = false;
	} else if (!m_leaving) {
		m_notes.reset();
		m_player.ready();
		m_leaving = true;
	} else if (m_player.idle())
		m_byNotes = m_leaving = false;
}

// Before each sample while m_player has the unit: what the notes ask for.
void Hr16Processor::playPatterns(int at)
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

void Hr16Processor::setKey(int key, bool down, float velocity)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({key, down, velocity});
}

void Hr16Processor::setPowered(bool on)
{
	if (on != m_powered.load()) {
		m_powered = on;
		m_powerChange = true;
	}
}

bool Hr16Processor::synced() const { return m_sync->load() >= 0.5f; }

bool Hr16Processor::out2On() const
{
	const auto *bus = getBus(false, 1);
	return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

// The host's MIDI into MIDI IN, as the bytes go on the line. A host's own SysEx (Logic's tuning
// messages at each Play, say) would hold the line for a while: only Alesis's (F0 00 00 0E) goes in.
void Hr16Processor::midiIn(const juce::MidiMessageMetadata &m)
{
	const auto *d = m.data; // (not getMessage(): one of a SysEx takes memory)
	const int n = m.numBytes;
	if (!m_machine->powered() || n <= 0 || d[0] == 0xff)
		return;
	if (d[0] == 0xf0 && !(n > 4 && d[1] == 0x00 && d[2] == 0x00 && d[3] == 0x0e))
		return;
	for (int i = 0; i < n; ++i)
		m_machine->board().midiIn(d[i]);
	m_machine->wake();
}

void Hr16Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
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
		if (m_byNotes) { // (as m_player had it: its keys down)
			m_player.reset();
			m_player.drive(board, m_users, -1);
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
			// Saved playing with SYNC on: stopped below, as if the DAW had played it from elsewhere. On its own clock it
			// takes no Start and would play on through the DAW's; on the DAW's it would wait for a clock that doesn't come.
			m_clock.restart(m_pendingSync && !patterns() && !(board.leds() & (1 << hr16::kLedPlay)));
			patternsFresh();
			m_opened = patterns();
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
					if (e.key >= 0 && e.key < hr16::kKeyCount)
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
	const bool two = out2On();
	float *outs[hr16::Dm3ag::kOutputs] = {m_bufs[0].data(), m_bufs[1].data(), two ? m_bufs[2].data() : nullptr, two ? m_bufs[3].data() : nullptr};

	const bool byNotes = patterns(); // (what the host's notes do)
	patternsOnOff(byNotes);
	const bool hand = m_byNotes && m_machine->powered();
	if (hand)
		m_notes.block(getPlayHead(), n, isNonRealtime(), hr16::PatternPlayer::bpm(board));
	auto render = [&](int from, int to) {
		while (from < to) {
			const int len = hand ? 1 : to - from; // (m_player's a sample at a time)
			if (hand)
				playPatterns(from);
			float *o[hr16::Dm3ag::kOutputs];
			for (int k = 0; k < hr16::Dm3ag::kOutputs; ++k)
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
	auto sendByte = [&](uint8_t b) {
		board.midiIn(b);
		m_machine->wake();
	};

	int pos = 0;
	auto it = midi.cbegin();
	auto runTo = [&](int at) {
		render(pos, at);
		pos = juce::jmax(pos, at);
	};
	// SYNC: the host's transport as MIDI clock, Start and Stop (host/MidiClock.h). In pattern mode the unit takes no
	// Song Position: always Start, the pattern from its step 1, on the host's bar line. In song mode, away from the
	// top, Song Position (in 16ths) and Continue.
	using Sync = lemus::MidiClock::Event;
	m_clock.block(getPlayHead(), n, synced() && !m_byNotes, isNonRealtime());
	// in time order: the host's MIDI and the sync messages, rendering up to each
	for (;;) {
		const bool song = (board.leds() & 1) == 0;
		const auto e = m_byNotes ? Sync{} : m_clock.next(pos, song);
		const int nextClock = e ? e.at : n;
		if (it != midi.cend() && juce::jlimit(0, n, (*it).samplePosition) <= nextClock) {
			runTo(juce::jlimit(0, n, (*it).samplePosition));
			if (byNotes)
				noteIn(*it);
			else
				midiIn(*it);
			++it;
			continue;
		}
		if (!e)
			break;
		runTo(nextClock);
		if (e.what == Sync::Start && song && e.sixteenth > 0) {
			sendByte(0xf2);
			sendByte(uint8_t(e.sixteenth & 0x7f));
			sendByte(uint8_t((e.sixteenth >> 7) & 0x7f));
			sendByte(0xfb);
		} else
			sendByte(e.what == Sync::Stop ? 0xfc : e.what == Sync::Start ? 0xfa : 0xf8);
		m_clock.sent(e, pos);
	}
	runTo(n);

	// OUT 1 on the main output (a mono main: the one-jack mix, as the unit's jacks make it), OUT 2 on
	// the second where the host has it on
	auto mainBus = getBusBuffer(buffer, false, 0);
	if (mainBus.getNumChannels() == 1) {
		auto *d = mainBus.getWritePointer(0);
		for (int i = 0; i < n; ++i)
			d[i] = 0.5f * (m_bufs[0][size_t(i)] + m_bufs[1][size_t(i)]);
	} else
		for (int ch = 0; ch < mainBus.getNumChannels(); ++ch)
			mainBus.copyFrom(ch, 0, m_bufs[size_t(ch & 1)].data(), n);
	if (two) {
		auto b = getBusBuffer(buffer, false, 1);
		if (b.getNumChannels() == 1) {
			auto *d = b.getWritePointer(0);
			for (int i = 0; i < n; ++i)
				d[i] = 0.5f * (m_bufs[2][size_t(i)] + m_bufs[3][size_t(i)]);
		} else
			for (int ch = 0; ch < b.getNumChannels(); ++ch)
				b.copyFrom(ch, 0, m_bufs[size_t(2 + (ch & 1))].data(), n);
	}
	buffer.applyGain(0, n, outputGain()); // the level standard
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
		std::memcpy(m_display.text[0], lcd.ddram, 16);
		std::memcpy(m_display.text[1], lcd.ddram + 0x40, 16);
		std::memcpy(m_display.cgram, lcd.cgram, 64);
		m_display.on = lcd.displayOn && m_machine->powered();
		m_display.cursor = lcd.cursor();
		m_display.blink = lcd.blinkOn;
		m_display.underline = lcd.cursorOn;
		m_display.leds = m_machine->powered() ? board.leds() : uint8_t(0xff);
		if (!m_machine->powered())
			m_display.leds = 0xfe; // dark: bit 0 low would light SONG; neither is lit with the power off
		for (int k = 0; k < hr16::kKeyCount; ++k)
			m_display.keys[size_t(k)] = board.key(k);
		for (int p = 0; p < hr16::kPadCount; ++p)
			m_display.pads[size_t(p)] = board.pad(p);
		m_display.pattern = hand && m_player.playing() ? m_player.pattern(board) : -1;
		m_display.bpm = m_display.pattern >= 0 ? m_notes.bpm() : 0;
	}
}

// MIDI out as the UART sends it: whole messages this block, a message still being sent kept for
// the next one (with the last status, for running status)
void Hr16Processor::takeMidiOut(juce::MidiBuffer &midi)
{
	m_machine->board().takeMidiOut([&](const uint8_t *bytes, size_t count) { midiOutBytes(bytes, count, midi); });
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it. A longer one is dropped, and so is the rest of it up to its F7, so none of it is read as
// running status.
void Hr16Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	m_midiOut.add(bytes, count, midi);
}

Hr16Processor::Display Hr16Processor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *Hr16Processor::createEditor() { return new Hr16Editor(*this); }

void Hr16Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", modelVersion(), nullptr);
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
	// the SRAM alone too, out of the same: what a build whose state differs keeps (patterns, songs, settings)
	if (const uint8_t *own = hr16::Board::ramIn(unit); own != nullptr && ram.size() != hr16::kRamSize)
		ram.assign(own, own + hr16::kRamSize);
	if (!ram.empty())
		state.setProperty("ram", juce::var(juce::MemoryBlock(ram.data(), ram.size())), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void Hr16Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = juce::jlimit(1, kModelVersion, int(state.getProperty("model", 1)));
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
	if (romLoaded() && (!unit.empty() || ram.size() == hr16::kRamSize)) {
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
