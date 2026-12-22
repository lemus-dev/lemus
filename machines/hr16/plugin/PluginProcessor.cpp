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
	m_midiOut.reserve(kMaxSysex + 8192); // the longest SysEx and a block's bytes after it
	m_queue.reserve(256);
	applyControls();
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
	m_lastTick = kNoTick;
	m_wasPlaying = false;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_stateCopy.reserve(hr16::Board::stateSize() + 256);
	}
	setLatencySamples(juce::roundToInt(m_machine->latencySamples()));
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
void Hr16Processor::midiIn(const juce::MidiMessage &m)
{
	if (!m_machine->powered() || m.isMetaEvent())
		return;
	const auto *d = m.getRawData();
	const int n = m.getRawDataSize();
	if (m.isSysEx() && !(n > 4 && d[1] == 0x00 && d[2] == 0x00 && d[3] == 0x0e))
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
	}
	if (m_haveState) {
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked()) {
			if (!m_machine->loadState(m_pendingState) && m_pendingState.size() >= hr16::kRamSize)
				m_machine->loadRam({m_pendingState.begin(), m_pendingState.begin() + std::ptrdiff_t(hr16::kRamSize)});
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
	const bool two = out2On();
	float *outs[hr16::Dm3ag::kOutputs] = {m_bufs[0].data(), m_bufs[1].data(), two ? m_bufs[2].data() : nullptr, two ? m_bufs[3].data() : nullptr};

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
		float *o[hr16::Dm3ag::kOutputs];
		for (int k = 0; k < hr16::Dm3ag::kOutputs; ++k)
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
	if (playing && !m_wasPlaying) {
		// the start: Song Position (in 16ths) and Continue, or Start from the top
		const double sixteenths = std::max(0.0, ppq * 4.0);
		const int spp = int(std::floor(sixteenths + 1e-9));
		if (spp == 0)
			sendByte(0xfa);
		else {
			sendByte(0xf2);
			sendByte(uint8_t(spp & 0x7f));
			sendByte(uint8_t((spp >> 7) & 0x7f));
			sendByte(0xfb);
		}
		m_lastTick = int64_t(std::floor(ppq * 24.0 + 1e-9)) - 1;
	} else if (!playing && m_wasPlaying)
		sendByte(0xfc);
	for (int i = 0; i < n || it != midi.cend();) {
		int nextClock = n;
		if (playing) {
			const int64_t tick = m_lastTick + 1;
			const double at = (double(tick) / 24.0 - ppq) / ppqPerSample;
			nextClock = juce::jlimit(0, n, int(std::ceil(at - 1e-9)));
			if (at >= n)
				nextClock = n;
		}
		const int nextMidi = it != midi.cend() ? juce::jlimit(0, n, (*it).samplePosition) : n;
		if (it == midi.cend() && nextClock >= n)
			break;
		if (it != midi.cend() && nextMidi <= nextClock) {
			runTo(nextMidi);
			midiIn((*it).getMessage());
			++it;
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
	m_wasPlaying = playing;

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
	}
}

// MIDI out as the UART sends it: whole messages this block, a message still being sent kept for
// the next one (with the last status, for running status)
void Hr16Processor::takeMidiOut(juce::MidiBuffer &midi)
{
	const auto sent = m_machine->board().takeMidiOut();
	midiOutBytes(sent.data(), sent.size(), midi);
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it. A longer one is dropped, and so is the rest of it up to its F7, so none of it is read as
// running status.
void Hr16Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	m_midiOut.insert(m_midiOut.end(), bytes, bytes + count);
	size_t at = 0;
	if (m_midiSkip) { // the rest of a SysEx too long to send
		const auto f7 = std::find(m_midiOut.begin(), m_midiOut.end(), uint8_t(0xf7));
		m_midiSkip = f7 == m_midiOut.end();
		at = size_t(f7 - m_midiOut.begin()) + (m_midiSkip ? 0 : 1);
	}
	while (at < m_midiOut.size()) {
		const uint8_t first = m_midiOut[at];
		if (first == 0xf0) {
			const auto start = m_midiOut.begin() + std::ptrdiff_t(at);
			const auto end = std::find(start, m_midiOut.end(), uint8_t(0xf7));
			if (end == m_midiOut.end()) { // still coming
				if (m_midiOut.size() - at > kMaxSysex) { // too long: dropped up to its F7
					m_midiSkip = true;
					at = m_midiOut.size();
				}
				break;
			}
			const size_t len = size_t(end - start) + 1;
			if (len <= kMaxSysex) {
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
		size_t from = at + 1;
		if (first < 0x80) { // running status
			if (m_midiStatus < 0x80) {
				++at;
				continue;
			}
			msg[0] = m_midiStatus;
			from = at;
		}
		const int len = juce::MidiMessage::getMessageLengthFromFirstByte(msg[0]);
		if (from + size_t(len - 1) > m_midiOut.size())
			break; // still coming
		for (int k = 1; k < len; ++k)
			msg[k] = m_midiOut[from + size_t(k - 1)];
		if (msg[0] < 0xf0)
			m_midiStatus = msg[0];
		midi.addEvent(msg, len, 0);
		at = from + size_t(len - 1);
	}
	m_midiOut.erase(m_midiOut.begin(), m_midiOut.begin() + std::ptrdiff_t(at));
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
	std::vector<uint8_t> unit;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		unit = m_haveState ? m_pendingState : m_stateCopy;
	}
	if (unit.empty())
		unit = m_machine->saveState(); // no audio has run yet: the machine is ours
	state.setProperty("unit", juce::var(juce::MemoryBlock(unit.data(), unit.size())), nullptr);
	// the SRAM alone too: what a build whose state differs keeps (patterns, songs, settings)
	state.setProperty("ram", juce::var(juce::MemoryBlock(m_machine->board().ram().data(), hr16::kRamSize)), nullptr);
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
	m_params.replaceState(state);
	if (standaloneApp()) // the app has no transport for SYNC to follow: a state from a DAW loads with it off
		if (auto *sync = m_params.getParameter(kSyncId))
			sync->setValueNotifyingHost(0.0f);
	if (romLoaded() && (!unit.empty() || ram.size() == hr16::kRamSize)) {
		// a state this build can't take falls back to the SRAM alone (processBlock)
		const bool whole = unit.size() == hr16::Board::stateSize() + 4 + 2 + sizeof(hr16::Resampler::Phase);
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_pendingState = whole ? unit : ram;
		m_stateCopy = m_pendingState;
		m_haveState = true;
	}
	setPowered(powered);
}
