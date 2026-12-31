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

// The factory state (r100::Machine::factoryState), made once per program ROM, sound ROM and factory
// memory in a process.
std::vector<uint8_t> factoryFor(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound, const std::vector<uint8_t> &dump)
{
	static std::mutex lock;
	static std::map<std::vector<uint8_t>, std::vector<uint8_t>> cache;
	const std::lock_guard<std::mutex> g(lock);
	auto key = program;
	key.insert(key.end(), sound.begin(), sound.begin() + std::ptrdiff_t(std::min<size_t>(sound.size(), 0x1000)));
	key.insert(key.end(), dump.begin(), dump.end());
	if (const auto it = cache.find(key); it != cache.end())
		return it->second;
	auto state = r100::Machine::factoryState(program, sound, dump);
	cache.emplace(std::move(key), state);
	return state;
}

} // namespace

Layout R100Processor::layout()
{
	Layout l;
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); });
	// the two knobs, on a 0-10 scale (the panel prints none)
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kVolumeId, 1), "Stereo Volume", juce::NormalisableRange<float>(0.0f, 10.0f), 10.0f, attrs));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(kMetronomeId, 1), "Metronome Volume", juce::NormalisableRange<float>(0.0f, 10.0f), 5.0f, attrs));
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kSyncId, 1), "Sync", false));
	l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID(kKitId, 1), "Kit", juce::StringArray{"Stock", "Electronic", "Jazz/Fusion"}, 0));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kPatternsId, 1), "Notes Play Patterns", false, juce::AudioParameterBoolAttributes().withAutomatable(false)));
	return l;
}

R100Processor::R100Processor(const juce::MemoryBlock *u18, const juce::MemoryBlock *u16, const juce::MemoryBlock *u20, const juce::MemoryBlock *lcdFont,
                             lemus::Artwork artwork, const juce::MemoryBlock *kab, const juce::MemoryBlock *kac, const juce::MemoryBlock *factory)
	: AudioProcessor([] {
		  auto b = BusesProperties().withOutput("Stereo", juce::AudioChannelSet::stereo(), true);
		  for (int k = 1; k <= 8; ++k)
			  b = b.withOutput("OUTPUT " + juce::String(k), juce::AudioChannelSet::mono(), false);
		  return b.withOutput("METRONOME", juce::AudioChannelSet::mono(), false);
	  }()),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "r100", layout())
{
	m_volume = m_params.getRawParameterValue(kVolumeId);
	m_metronome = m_params.getRawParameterValue(kMetronomeId);
	m_sync = m_params.getRawParameterValue(kSyncId);
	m_kit = m_params.getRawParameterValue(kKitId);
	m_patterns = m_params.getRawParameterValue(kPatternsId);
	auto prog = bytes(u18);
	const auto hi = bytes(u16);
	if (prog.size() == 0x8000 && hi.size() == 0x8000)
		prog.insert(prog.end(), hi.begin(), hi.end());
	else
		prog.clear();
	m_revision = r100::Board::revision(prog);
	auto sound = bytes(u20);
	sound.resize(0x80000, 0);
	m_kits[kStock] = r100::Pcm::words(sound.data(), sound.size());
	for (const auto &[k, rom] : {std::pair{kElectronic, kab}, std::pair{kJazz, kac}})
		if (rom != nullptr && rom->getSize() == 0x80000)
			m_kits[size_t(k)] = r100::Pcm::words(static_cast<const uint8_t *>(rom->getData()), rom->getSize());
	if (lcdFont != nullptr && lcdFont->getSize() == 4096)
		m_lcdFont = bytes(lcdFont);
	m_machine = std::make_unique<r100::Machine>(prog, sound);
	if (!m_lcdFont.empty())
		m_machine->board().lcd().setFont(m_lcdFont.data());
	if (!prog.empty())
		m_machine->loadState(factoryFor(prog, sound, r100::Machine::factoryDump(bytes(factory))));
	m_queue.reserve(256);
	applyControls();
	startTimerHz(10);
}

bool R100Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	for (int i = 1; i < layouts.outputBuses.size(); ++i) {
		const auto &set = layouts.outputBuses.getReference(i);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;
	}
	return layouts.inputBuses.isEmpty() || layouts.getMainInputChannelSet().isDisabled();
}

void R100Processor::applyControls()
{
	m_machine->setVolume(m_volume->load() / 10.0);
	m_machine->setMetronomeVolume(m_metronome->load() / 10.0);
	m_machine->setMetronomePlugged(m_metroCable.load());
}

// The kit's sound ROM into the socket. The firmware and the memory stay as they are: the three ROMs
// hold their sounds on the same pages (docs/research.md, "The sound ROM"). The real chip was swapped
// with the power off; here the sounds playing stop, and the pattern goes on.
void R100Processor::applyKit()
{
	const int k = hasKit(kit()) ? kit() : int(kStock);
	if (k == m_kitIn)
		return;
	m_kitIn = k;
	m_machine->board().pcm().useWords(m_kits[size_t(k)].data(), m_kits[size_t(k)].size());
}

void R100Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	applyControls();
	m_machine->prepare(sampleRate);
	for (auto &b : m_bufs)
		b.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		std::vector<uint8_t> probe;
		m_machine->saveState(probe);
		m_stateCopy.reserve(probe.size() + 65536 + 1024); // the queued MIDI bytes ride along
		if (!m_haveState)
			m_stateCopy = probe; // for a save before the first block is over: the machine is that block's
	}
	// (the unit misses a start any closer to the stop before it, and with clocks 4 ms apart one of them at one start in
	// four; they come that close only where the host's own do, above 416 BPM)
	lemus::MidiClock::Times times;
	times.gap = 0.010;
	times.clockGap = 0.006;
	times.fastGap = 0.004;
	m_latency = juce::roundToInt(m_machine->latencySamples());
	m_patternLate = r100::PatternPlayer::late(sampleRate);
	timerCallback();
	m_clock.prepare(sampleRate, times);
	m_player.prepare(sampleRate);
	m_notes.prepare(sampleRate, m_patternLate);
	if (m_byNotes) // what a note played is over
		m_player.ready(patterns() || synced());
}

void R100Processor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// The unit just switched on or loaded: nothing plays from a note.
void R100Processor::patternsFresh()
{
	m_notes.reset();
	m_player.reset();
	m_byNotes = m_leaving = false; // (this block starts it, with SYNC on PATTERN)
}

// SYNC set to PATTERN, or from it: once a block. m_player has the panel's keys and MIDI IN then, until the unit is stopped again: on
// MIDI clock still for HOST, on its own for OFF.
void R100Processor::patternsOnOff(bool on)
{
	if (!m_byNotes) {
		if (on) {
			m_clock.restart(false);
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
		m_syncWas = m_leavesTo; // (the unit's own SYNC is set to that already)
		m_ownClock = false;
		m_byNotes = m_leaving = false;
	}
}

// Before each sample while m_player has the unit: what the notes ask for.
void R100Processor::playPatterns(int at)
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

void R100Processor::setKey(int key, bool down, float velocity)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({key, down, velocity});
}

void R100Processor::setPowered(bool on)
{
	if (on != m_powered.load()) {
		m_powered = on;
		m_powerChange = true;
	}
}

bool R100Processor::synced() const { return m_sync->load() >= 0.5f; }

bool R100Processor::outputOn(int k) const
{
	const auto *bus = getBus(false, k);
	return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

void R100Processor::setMetronomeCable(bool in)
{
	if (m_metroCable.exchange(in) != in)
		updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
}

// The host's MIDI into MIDI IN, as the bytes go on the line. A host's own SysEx (Logic's tuning
// messages at each Play) would hold the line: only Kawai's (F0 40) goes in.
void R100Processor::midiIn(const juce::MidiMessageMetadata &m)
{
	const auto *d = m.data; // (not getMessage(): one of a SysEx takes memory)
	const int n = m.numBytes;
	if (!m_machine->powered() || n <= 0 || d[0] == 0xff)
		return;
	if (d[0] == 0xf0 && !(n > 2 && d[1] == 0x40))
		return;
	for (int i = 0; i < n; ++i)
		m_machine->board().midiIn(d[i]);
	m_machine->wake();
}

void R100Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	auto &board = m_machine->board();
	const auto onMidi = [&] { return board.midiSync(); };
	const auto running = [&] { return (board.portPins(2) & 0x06) != 0; }; // PLAY BACK or REC.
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
	applyKit(); // before a session's state, whose sounds then play on
	if (m_haveState) {
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked()) {
			// the whole unit, or (a state of another build) its memory alone, powered on
			if (m_pendingState.empty() || !m_machine->loadState(m_pendingState)) {
				m_machine->loadRam(m_pendingRam);
				m_machine->saveState(m_stateCopy); // for a save before this block is over: the machine is the block's
			}
			m_haveState = false;
			m_syncWas = m_pendingSync; // as saved: with SYNC off there too the session's own SYNC setting stays
			m_ownClock = false;
			m_clock.restart(false);
			patternsFresh();
			// Saved playing on the other clock (its own with SYNC on, or the DAW's and SYNC now off): stopped, as it
			// changes only then, and it would play on past the DAW's Stop or wait for a clock that doesn't come.
			if (running() && !patterns() && (synced() ? !onMidi() : m_pendingSync && onMidi()))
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
					if (e.key >= 0 && e.key < r100::kKeyCount)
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
	constexpr int kAfterMain = r100::Machine::kOutputs - 2; // OUTPUTS 1-8, METRONOME
	std::array<bool, kAfterMain> indOn{};
	for (int k = 0; k < kAfterMain; ++k)
		indOn[size_t(k)] = outputOn(k + 1);
	float *outs[r100::Machine::kOutputs];
	outs[0] = m_bufs[0].data();
	outs[1] = m_bufs[1].data();
	for (int k = 0; k < kAfterMain; ++k)
		outs[2 + k] = indOn[size_t(k)] ? m_bufs[size_t(2 + k)].data() : nullptr;

	// SYNC sets the unit's own SYNC once its sequencer has stopped (PLAY BACK and REC. out): HOST puts it
	// on EXT and MIDI, turning it OFF back on INT
	const bool byNotes = patterns(); // (what the host's notes do)
	patternsOnOff(byNotes);
	const bool sync = synced() && !m_byNotes;
	if (!m_byNotes && sync != std::exchange(m_syncWas, sync))
		m_ownClock = !sync;
	if (!m_byNotes && (sync ? !onMidi() : m_ownClock) && !running()) {
		board.setMidiSync(sync);
		m_ownClock = false;
	}
	const bool hand = m_byNotes && m_machine->powered();
	if (hand)
		m_notes.block(getPlayHead(), n, isNonRealtime(), r100::PatternPlayer::bpm(board));
	auto render = [&](int from, int to) {
		while (from < to) {
			const int len = hand ? 1 : to - from; // (m_player's a sample at a time)
			if (hand)
				playPatterns(from);
			float *o[r100::Machine::kOutputs];
			for (int k = 0; k < r100::Machine::kOutputs; ++k)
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
	// then the host's transport as MIDI clock, Start and Stop (host/MidiClock.h). In pattern mode the unit goes on
	// from where it stopped at a Continue: always Start, the pattern from its step 1, on the host's bar line. In a song
	// or a chain, away from the top, Song Position (in 16ths) and Continue.
	using Sync = lemus::MidiClock::Event;
	m_clock.block(getPlayHead(), n, sync && onMidi(), isNonRealtime());
	// in time order: the host's MIDI and the sync messages, rendering up to each
	for (;;) {
		const bool song = (board.portPins(1) & 0x06) != 0; // the SONG and CHAIN LEDs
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

	// the stereo jacks on the main output (a mono main: L/MONO, the jack the unit sums both into),
	// OUTPUTS 1-8 and METRONOME where the host has them on
	auto mainBus = getBusBuffer(buffer, false, 0);
	if (mainBus.getNumChannels() == 1) {
		auto *d = mainBus.getWritePointer(0);
		for (int i = 0; i < n; ++i)
			d[i] = 0.5f * (m_bufs[0][size_t(i)] + m_bufs[1][size_t(i)]);
	} else
		for (int ch = 0; ch < mainBus.getNumChannels(); ++ch)
			mainBus.copyFrom(ch, 0, m_bufs[size_t(ch & 1)].data(), n);
	for (int k = 0; k < kAfterMain; ++k) {
		if (!indOn[size_t(k)])
			continue;
		auto b = getBusBuffer(buffer, false, k + 1);
		for (int ch = 0; ch < b.getNumChannels(); ++ch)
			b.copyFrom(ch, 0, m_bufs[size_t(2 + k)].data(), n);
	}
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
		const bool on = m_machine->powered() && board.lcd().displayOn();
		m_display.on = on;
		if (on && !m_lcdFont.empty())
			board.lcd().render(m_display.dots);
		else
			std::memset(m_display.dots, 0, sizeof(m_display.dots));
		for (int l = 0; l < 2; ++l)
			board.lcd().text(l, m_display.text[l]);
		for (int p = 0; p < 4; ++p)
			m_display.ports[p] = m_machine->powered() ? board.portPins(p) : uint8_t(0);
		m_display.ports[4] = m_machine->powered() ? board.latch4300() : uint8_t(0);
		for (int k = 0; k < r100::kKeyCount; ++k)
			m_display.keys[size_t(k)] = board.key(k);
		m_display.pattern = hand && m_player.playing() ? m_player.pattern(board) : -1;
		m_display.bpm = hand && m_player.playing() ? m_notes.bpm() : 0;
	}
}

// MIDI out as the UART sends it: whole messages this block, a message still being sent kept for
// the next one (with the last status, for running status)
void R100Processor::takeMidiOut(juce::MidiBuffer &midi)
{
	m_machine->board().takeMidiOutTo([&](const uint8_t *bytes, size_t count) { midiOutBytes(bytes, count, midi); });
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it. A longer one is dropped, and so is the rest of it up to its F7, so none of it is read as
// running status.
void R100Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	m_midiOut.add(bytes, count, midi);
}

R100Processor::Display R100Processor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *R100Processor::createEditor() { return new R100Editor(*this); }

void R100Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	state.setProperty("powered", m_powered.load(), nullptr);
	state.setProperty("metronomeCable", m_metroCable.load(), nullptr);
	std::vector<uint8_t> unit, ram;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		unit = m_haveState ? m_pendingState : m_stateCopy;
		if (m_haveState)
			ram = m_pendingRam;
	}
	if (unit.empty() && ram.empty())
		m_machine->saveState(unit); // no audio has run yet: the machine is ours
	state.setProperty("unit", juce::var(juce::MemoryBlock(unit.data(), unit.size())), nullptr);
	// the SRAM alone too, out of the same: what a build whose state differs keeps (patterns, songs, settings)
	if (const uint8_t *own = r100::Machine::ramIn(unit); own != nullptr && ram.size() != r100::kRamSize)
		ram.assign(own, own + r100::kRamSize);
	if (!ram.empty())
		state.setProperty("ram", juce::var(juce::MemoryBlock(ram.data(), ram.size())), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void R100Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	const bool powered = state.getProperty("powered", true);
	m_metroCable = bool(state.getProperty("metronomeCable", false));
	std::vector<uint8_t> unit, ram;
	if (auto *block = state.getProperty("unit").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		unit.assign(p, p + block->getSize());
	}
	if (auto *block = state.getProperty("ram").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		ram.assign(p, p + block->getSize());
	}
	for (const char *k : {"unit", "ram", "powered", "metronomeCable", "model"})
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
	if (romLoaded() && (!unit.empty() || ram.size() == r100::kRamSize)) {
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
