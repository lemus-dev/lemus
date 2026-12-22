#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>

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
	b.setFootswitch(m_footswitch.load());
}

void RY30Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	applyControls();
	m_machine->prepare(sampleRate);
	for (auto &b : m_bufs)
		b.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	m_lastTick = kNoTick;
	m_wasPlaying = false;
	m_locating = -1;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_stateCopy.reserve(ry30::Machine::stateSize() + 256);
	}
	setLatencySamples(juce::roundToInt(m_machine->latencySamples() + kFirmwareLagSeconds * sampleRate));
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
void RY30Processor::midiIn(const juce::MidiMessage &m)
{
	if (!m_machine->powered() || m.isMetaEvent())
		return;
	const auto *d = m.getRawData();
	const int n = m.getRawDataSize();
	if (m.isSysEx() && !(n > 2 && d[1] == 0x43))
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
	}
	if (m_haveState) {
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked()) {
			if (!m_machine->loadState(m_pendingState) && m_pendingState.size() >= ry30::kRamSize)
				m_machine->loadRam({m_pendingState.begin(), m_pendingState.begin() + std::ptrdiff_t(ry30::kRamSize)});
			m_haveState = false;
		}
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_queueLock);
		if (lock.isLocked()) {
			for (const auto &e : m_queue) {
				if (e.key >= kPadBase)
					board.setPad(e.key - kPadBase, e.down, e.velocity);
				else
					board.setKey(e.key, e.down);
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

	// SYNC: the host's transport as MIDI clock (a clock each 24th of a quarter note), Start or Song
	// Position + Continue when it starts, Stop when it stops
	bool playing = false;
	double ppq = 0, bpm = 120;
	if (synced())
		if (auto *ph = getPlayHead())
			if (const auto pos = ph->getPosition()) {
				playing = pos->getIsPlaying();
				if (const auto p = pos->getPpqPosition())
					ppq = *p;
				if (const auto b = pos->getBpm())
					bpm = *b;
			}
	const double ppqPerSample = bpm / 60.0 / juce::jmax(1.0, m_rate);

	auto render = [&](int from, int to) {
		if (to <= from)
			return;
		float *o[ry30::Machine::kOutputs];
		for (int k = 0; k < ry30::Machine::kOutputs; ++k)
			o[k] = outs[k] != nullptr ? outs[k] + from : nullptr;
		m_machine->render(o, to - from);
	};
	auto sendByte = [&](uint8_t b) {
		board.midiIn(b);
		m_machine->wake();
	};

	// events in time order: the host's MIDI and the sync messages, rendering up to each
	int pos = 0;
	auto it = midi.cbegin();
	auto runTo = [&](int at) {
		render(pos, at);
		pos = juce::jmax(pos, at);
	};
	// The start begins with the 16th the song is in (in a 16th's last clock, kSyncLate, with the
	// next): a host that compensates latency runs the track ahead of its timeline, so a start from a
	// bar comes a few ms past it, and the bar's own step has to play. Start (FA) from the top;
	// elsewhere Song Position (F2, in 16ths), then Continue (FB) once the firmware has located it
	// (kSystemMessageAddr). Then the clocks owed since that 16th began go
	// at once (the firmware counts them as they come), so the next step is on the grid. The unit
	// takes a Song Position in song mode only; in pattern mode Continue goes on from where it
	// stopped (the owner's manual, MIDI data format). A jump of the playhead while playing (a loop's
	// wrap, a click on the timeline) is a stop and a start at the new place, as a sequencer sends it.
	bool start = playing && !m_wasPlaying;
	if (playing && m_wasPlaying && std::abs(ppq - m_expectedPpq) > 1.0 / 48.0) {
		sendByte(0xfc);
		start = true;
	}
	if (start) {
		const int64_t tick = int64_t(std::floor(ppq * 24.0 + 1e-6));
		const int s = int(juce::jlimit(int64_t(0), int64_t(16383), (tick - (((tick % 6) + 6) % 6)) / 6 + ((((tick % 6) + 6) % 6) >= kSyncLate ? 1 : 0)));
		m_lastTick = int64_t(6 * s) - 1;
		if (s == 0) {
			sendByte(0xfa);
			m_locating = -1;
		} else {
			sendByte(0xf2);
			sendByte(uint8_t(s & 0x7f));
			sendByte(uint8_t((s >> 7) & 0x7f));
			m_locating = 0;
			m_locateSeen = false;
		}
	} else if (!playing && m_wasPlaying) {
		sendByte(0xfc);
		m_locating = -1;
	}
	const int poll = juce::jmax(1, juce::roundToInt(kLocatePoll * m_rate));
	auto located = [&] {
		const bool busy = !board.midiInIdle() || board.ram()[kSystemMessageAddr] != 0;
		m_locateSeen = m_locateSeen || (board.midiInIdle() && busy);
		return (!busy && (m_locateSeen || m_locating >= kLocateFloor * m_rate)) || m_locating >= kLocateGiveUp * m_rate;
	};
	for (int i = 0; i < n || it != midi.cend();) {
		int nextClock = n;
		if (playing && m_locating >= 0)
			nextClock = juce::jmin(n, pos + poll);
		else if (playing) {
			const int64_t tick = m_lastTick + 1;
			const double at = (double(tick) / 24.0 - ppq) / ppqPerSample;
			nextClock = juce::jlimit(0, n, int(std::ceil(at - 1e-9)));
			if (at >= n)
				nextClock = n;
		}
		const int nextMidi = it != midi.cend() ? juce::jlimit(0, n, (*it).samplePosition) : n;
		if (it == midi.cend() && nextClock >= n && m_locating < 0)
			break;
		if (it != midi.cend() && nextMidi <= nextClock) {
			runTo(nextMidi);
			midiIn((*it).getMessage());
			++it;
		} else if (m_locating >= 0) {
			const int from = pos;
			runTo(nextClock);
			m_locating += pos - from;
			if (located()) {
				sendByte(0xfb);
				m_locating = -1;
			} else if (pos >= n)
				break;
		} else {
			runTo(nextClock);
			sendByte(0xf8);
			++m_lastTick;
		}
		i = pos;
	}
	runTo(n);
	if (!playing)
		m_lastTick = kNoTick;
	m_expectedPpq = ppq + n * ppqPerSample;
	m_wasPlaying = playing;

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
	}
}

// MIDI out as the SCI sends it: whole messages this block, a message still being sent kept for the
// next one (with the last status, for running status). No allocation.
void RY30Processor::takeMidiOut(juce::MidiBuffer &midi)
{
	m_midiOutCount += m_machine->board().takeMidiOut(m_midiOut.data() + m_midiOutCount, int(m_midiOut.size()) - m_midiOutCount);
	midiOutMessages(midi);
}

void RY30Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	while (count > 0) { // as much as the buffer takes at a time, as the SCI's are
		const size_t n = std::min(count, m_midiOut.size() - size_t(m_midiOutCount));
		std::memcpy(m_midiOut.data() + m_midiOutCount, bytes, n);
		m_midiOutCount += int(n);
		bytes += n;
		count -= n;
		midiOutMessages(midi);
	}
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it. A longer one is dropped, and so is the rest of it up to its F7, so none of it is read as
// running status.
void RY30Processor::midiOutMessages(juce::MidiBuffer &midi)
{
	const auto held = m_midiOut.begin() + m_midiOutCount;
	int at = 0;
	if (m_midiSkip) { // the rest of a SysEx too long to send
		const auto f7 = std::find(m_midiOut.begin(), held, uint8_t(0xf7));
		m_midiSkip = f7 == held;
		at = int(f7 - m_midiOut.begin()) + (m_midiSkip ? 0 : 1);
	}
	while (at < m_midiOutCount) {
		const uint8_t first = m_midiOut[size_t(at)];
		if (first == 0xf0) {
			const auto start = m_midiOut.begin() + at;
			const auto end = std::find(start, held, uint8_t(0xf7));
			if (end == held) { // still coming
				if (m_midiOutCount - at > int(kMaxSysex)) { // too long: dropped up to its F7
					m_midiSkip = true;
					at = m_midiOutCount;
				}
				break;
			}
			const int len = int(end - start) + 1;
			if (len <= int(kMaxSysex)) {
				for (auto b = start; b != end; ++b) // a real-time byte in it goes out on its own, ahead of it
					if (*b >= 0xf8)
						midi.addEvent(&*b, 1, 0);
				const auto kept = std::remove_if(start, end, [](uint8_t b) { return b >= 0xf8; });
				*kept = 0xf7;
				midi.addEvent(m_midiOut.data() + at, int(kept - start) + 1, 0);
			}
			at += len;
			continue;
		}
		if (first >= 0xf8) { // real time, anywhere
			midi.addEvent(m_midiOut.data() + at, 1, 0);
			++at;
			continue;
		}
		uint8_t msg[3] = {first, 0, 0};
		int from = at + 1;
		if (first < 0x80) { // running status
			if (m_midiStatus < 0x80) {
				++at;
				continue;
			}
			msg[0] = m_midiStatus;
			from = at;
		}
		const int len = juce::MidiMessage::getMessageLengthFromFirstByte(msg[0]);
		if (from + len - 1 > m_midiOutCount)
			break; // still coming
		for (int k = 1; k < len; ++k)
			msg[k] = m_midiOut[size_t(from + k - 1)];
		if (msg[0] < 0xf0)
			m_midiStatus = msg[0];
		midi.addEvent(msg, len, 0);
		at = from + len - 1;
	}
	std::memmove(m_midiOut.data(), m_midiOut.data() + at, size_t(m_midiOutCount - at));
	m_midiOutCount -= at;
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
	std::vector<uint8_t> unit;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		unit = m_haveState ? m_pendingState : m_stateCopy;
	}
	if (unit.empty())
		unit = m_machine->saveState(); // no audio has run yet: the machine is ours
	state.setProperty("unit", juce::var(juce::MemoryBlock(unit.data(), unit.size())), nullptr);
	// the SRAM alone too: what a build whose state differs keeps (patterns, songs, voices, settings)
	if (const uint8_t *ram = ry30::Board::ramIn(unit))
		state.setProperty("ram", juce::var(juce::MemoryBlock(ram, ry30::kRamSize)), nullptr);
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
	m_params.replaceState(state);
	if (standaloneApp()) // the app has no transport for SYNC to follow: a state from a DAW loads with it off
		if (auto *sync = m_params.getParameter(kSyncId))
			sync->setValueNotifyingHost(0.0f);
	if (romLoaded() && (!unit.empty() || ram.size() == ry30::kRamSize)) {
		// a state this build can't take falls back to the SRAM alone (processBlock)
		const bool whole = unit.size() == ry30::Machine::stateSize();
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_pendingState = whole ? unit : ram;
		m_stateCopy = m_pendingState;
		m_haveState = true;
	}
	setPowered(powered);
}
