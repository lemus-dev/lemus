#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace h3000 {

namespace {
std::vector<uint8_t> bytes(const juce::MemoryBlock *b)
{
	if (b == nullptr)
		return {};
	const auto *p = static_cast<const uint8_t *>(b->getData());
	return {p, p + b->getSize()};
}
} // namespace

H3000Processor::H3000Processor(Images images, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "h3000", {})
{
	m_midiOut.reserve(kMaxSysex + 8192); // the longest SysEx and a block's bytes after it
	if (auto os = bytes(images.os); Board::checkOs(os))
		m_roms.os = std::move(os);
	m_roms.app[0] = bytes(images.app1);
	m_roms.app[1] = bytes(images.app2);
	m_roms.app[2] = bytes(images.sv);
	if (images.lcdFont != nullptr && images.lcdFont->getSize() == 4096)
		m_lcdFont = bytes(images.lcdFont);
	startBoot({});
}

H3000Processor::~H3000Processor() { stopBoot(); }

void H3000Processor::stopBoot()
{
	m_cancelBoot = true;
	if (m_boot.joinable())
		m_boot.join();
	m_cancelBoot = false;
}

// The OS from reset with `nvram` (empty: a new unit, reinitialized as at the factory). A load runs
// the boot ahead, as fast as it runs, without audio (a plugin load is not a power-on); `live`
// (POWER) only resets it, and the audio thread runs the boot in real time, as the unit does: the
// banner, then the program, K1 at rest meanwhile (the input straight through).
void H3000Processor::startBoot(const std::vector<uint8_t> &nvram, bool live)
{
	stopBoot();
	m_bootRam = nvram;
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
	}
	if (!romLoaded())
		return;
	auto unit = std::make_unique<Unit>(m_roms);
	auto &nv = unit->board().nvram();
	if (nvram.size() == nv.size())
		std::memcpy(nv.data(), nvram.data(), nv.size());
	// Keys held through the power-on are down from reset (FUNCTION: the reinitialization's
	// questions). Panel input queued before it is dropped, as a unit that is off takes none; the
	// held keys stand for it.
	const uint64_t held = m_keysDown.load();
	for (int k = 0; k < 64; ++k)
		if ((held >> k) & 1)
			unit->board().setKey(k, true);
	{
		const juce::SpinLock::ScopedLockType lock(m_inputsLock);
		m_inputs.clear();
	}
	m_unit = std::move(unit);
	const bool factory = nvram.size() != nv.size();
	m_boot = std::thread([this, factory, live] {
		auto &u = *m_unit;
		if (factory)
			u.reinitialize();
		else
			u.powerOn(live ? 0.0 : 6.0);
		while (!m_cancelBoot) {
			// at the host's rate. A prepareToPlay meanwhile leaves a unit that isn't ready to this,
			// with the new rate in m_rate: prepared again until the rate it has is still the host's
			const double rate = m_rate.load();
			u.prepare(rate);
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			if (rate == m_rate.load()) {
				m_ready.store(true, std::memory_order_release);
				break;
			}
		}
	});
}

bool H3000Processor::restoreBoard(const std::vector<uint8_t> &board, const std::vector<uint8_t> &nvram)
{
	if (!romLoaded())
		return false;
	auto unit = std::make_unique<Unit>(m_roms);
	if (!unit->board().restoreState(board.data(), board.size()))
		return false;
	stopBoot();
	const double rate = m_rate.load();
	unit->prepare(rate);
	{
		const juce::SpinLock::ScopedLockType lock(m_inputsLock);
		m_inputs.clear();
	}
	const juce::SpinLock::ScopedLockType lock(m_audioLock);
	m_unit = std::move(unit);
	if (m_rate.load() != rate)
		m_unit->prepare(m_rate.load());
	m_bootRam = nvram;
	m_ready.store(true, std::memory_order_release);
	return true;
}

void H3000Processor::waitForBoot()
{
	if (m_boot.joinable())
		m_boot.join();
}

void H3000Processor::setPowered(bool on)
{
	if (on == m_powered)
		return;
	if (!on) {
		stopBoot();
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		if (m_unit != nullptr && m_ready.load(std::memory_order_acquire))
			m_offRam.assign(m_unit->board().nvram().begin(), m_unit->board().nvram().end());
		else
			m_offRam = m_bootRam;
		m_ready = false;
		m_powered = false;
		return;
	}
	m_powered = true;
	startBoot(m_offRam, true);
}

// Stereo, or a mono input (the left XLR alone) to stereo or mono out (both lines' average).
bool H3000Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
	const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
	return (in == mono || in == stereo) && (out == mono || out == stereo);
}

void H3000Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	m_silence.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	m_right.assign(m_silence.size(), 0.0f);
	const int latency = Unit::latencyAt(sampleRate);
	for (auto &l : m_bypassLine)
		l.assign(size_t(latency + 1), 0.0f);
	m_bypassAt = 0;
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		if (m_unit != nullptr && m_ready.load(std::memory_order_acquire))
			m_unit->prepare(sampleRate);
	}
	// this rate's, booted or still booting (the boot prepares the unit at m_rate)
	setLatencySamples(latency);
}

void H3000Processor::setKey(int key, bool down)
{
	const uint64_t bit = uint64_t(1) << (key & 63);
	if (down)
		m_keysDown.fetch_or(bit);
	else
		m_keysDown.fetch_and(~bit);
	queue({kKey, key, down});
}

void H3000Processor::queue(Input in)
{
	const juce::SpinLock::ScopedLockType lock(m_inputsLock);
	m_inputs.push_back(in);
}

void H3000Processor::passThrough(juce::AudioBuffer<float> &buffer)
{
	const int n = buffer.getNumSamples();
	const int inChannels = getTotalNumInputChannels();
	const size_t len = m_bypassLine[0].size();
	if (len == 0) {
		buffer.clear();
		return;
	}
	const bool oneOut = getTotalNumOutputChannels() < 2 || buffer.getNumChannels() < 2;
	float *outL = buffer.getWritePointer(0), *outR = oneOut ? nullptr : buffer.getWritePointer(1);
	const float *inL = inChannels > 0 ? buffer.getReadPointer(0) : nullptr;
	const float *inR = inChannels > 1 ? buffer.getReadPointer(1) : nullptr;
	for (int i = 0; i < n; ++i) {
		// a mono input is the left XLR alone
		const float l = inL != nullptr ? inL[i] : 0.0f, r = inR != nullptr ? inR[i] : 0.0f;
		const size_t from = (m_bypassAt + 1) % len;
		const float yl = m_bypassLine[0][from], yr = m_bypassLine[1][from];
		m_bypassLine[0][m_bypassAt] = l;
		m_bypassLine[1][m_bypassAt] = r;
		m_bypassAt = (m_bypassAt + 1) % len;
		if (oneOut)
			outL[i] = 0.5f * (yl + yr);
		else {
			outL[i] = yl;
			outR[i] = yr;
		}
	}
	for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
		buffer.clear(ch, 0, n);
}

void H3000Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	// rendering offline, the host can wait: the OS's start first (up to 20 s), so a render of a
	// just-loaded instance doesn't begin bypassed
	if (isNonRealtime() && m_powered && romLoaded())
		for (int i = 0; i < 20000 && !m_ready.load(std::memory_order_acquire); ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
	const juce::SpinLock::ScopedTryLockType audio(m_audioLock);
	if (!audio.isLocked() || !m_ready.load(std::memory_order_acquire)) {
		// off or starting: K1 at rest
		passThrough(buffer);
		midi.clear();
		if (!m_powered || !romLoaded()) {
			const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
			if (lock.isLocked())
				m_display = {};
		}
		return;
	}
	auto &u = *m_unit;
	auto &board = u.board();

	if (m_ramAsk.load(std::memory_order_acquire) == 1) {
		// both reserved by the asker: no allocation here
		m_ramCopy.assign(board.nvram().begin(), board.nvram().end());
		m_boardCopy.clear();
		board.saveState(m_boardCopy);
		m_ramAsk.store(2, std::memory_order_release);
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_inputsLock);
		if (lock.isLocked() && !m_inputs.empty()) {
			for (const auto &in : m_inputs) {
				switch (in.kind) {
				case kKey: board.setKey(in.value, in.down); break;
				case kLine: board.setBypassKey(in.down); break;
				case kKnob: board.turnKnob(in.value); break;
				}
			}
			m_inputs.clear();
			u.wake();
		}
	}
	for (const auto event : midi) {
		const auto msg = event.getMessage();
		// System exclusive not Eventide's (F0 1C) stays out of the OS: Logic and GarageBand send a
		// master fine tuning and a tuning dump (about 420 bytes) at each Play, and at MIDI's 0.32 ms a
		// byte they would hold a program change back about 130 ms (as the TR-909's, forum t/67).
		if (msg.isSysEx()) {
			const auto *sx = msg.getSysExData();
			if (msg.getSysExDataSize() < 1 || sx[0] != 0x1c)
				continue;
		}
		const auto *data = msg.getRawData();
		for (int b = 0; b < msg.getRawDataSize(); ++b)
			board.midiIn(data[b]);
		u.wake();
	}

	if (int(m_silence.size()) < n) {
		m_silence.assign(size_t(n), 0.0f);
		m_right.assign(size_t(n), 0.0f);
	}
	const int inChannels = getTotalNumInputChannels();
	const bool oneOut = getTotalNumOutputChannels() < 2 || buffer.getNumChannels() < 2;
	const float *inL = inChannels > 0 ? buffer.getReadPointer(0) : m_silence.data();
	// a mono input is the left XLR alone: nothing in the right
	const float *inR = inChannels > 1 ? buffer.getReadPointer(1) : m_silence.data();
	if (inChannels < 2)
		std::fill(m_silence.begin(), m_silence.begin() + n, 0.0f);
	float *outL = buffer.getWritePointer(0), *outR = oneOut ? m_right.data() : buffer.getWritePointer(1);
	u.process(inL, inR, outL, outR, n);
	if (oneOut)
		for (int i = 0; i < n; ++i)
			outL[i] = 0.5f * (outL[i] + outR[i]);
	for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
		buffer.clear(ch, 0, n);
	m_asleep.store(u.asleep(), std::memory_order_relaxed);

	// MIDI out as the UART sends it: whole messages this block, a message still being sent kept for
	// the next one (with the last status, for running status)
	midi.clear();
	const auto sent = board.takeMidiOut();
	midiOutBytes(sent.data(), sent.size(), midi);
	publishDisplay();
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it. A longer one is dropped, and so is the rest of it up to its F7, so none of it is read as
// running status.
void H3000Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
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

void H3000Processor::publishDisplay()
{
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (!lock.isLocked())
		return;
	auto &board = m_unit->board();
	board.lcd().line(0, m_display.text[0]);
	board.lcd().line(1, m_display.text[1]);
	std::memcpy(m_display.cgram, board.lcd().cgram, sizeof(m_display.cgram));
	m_display.on = board.lcd().displayOn;
	m_display.relay = board.relay();
	m_display.meter = {m_unit->meterLeds(0), m_unit->meterLeds(1)};
}

H3000Processor::Display H3000Processor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *H3000Processor::createEditor() { return new H3000Editor(*this); }

void H3000Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	// The NVRAM (what a power-on boots from) and the whole board (a session load carries on where
	// the unit was: the screen, the delay memory, the PELs mid-program).
	std::vector<uint8_t> ram, whole;
	if (m_ready.load(std::memory_order_acquire)) {
		m_ramCopy.reserve(0x2000); // the NVRAM
		m_boardCopy.reserve(Board::kStateBytes);
		m_ramAsk.store(1, std::memory_order_release);
		for (int i = 0; i < 400 && m_ramAsk.load(std::memory_order_acquire) != 2; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (m_ramAsk.load(std::memory_order_acquire) == 2) {
			ram = m_ramCopy;
			whole = m_boardCopy;
		} else {
			// no audio running: the unit is ours
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			ram.assign(m_unit->board().nvram().begin(), m_unit->board().nvram().end());
			m_unit->board().saveState(whole);
		}
		m_ramAsk.store(0, std::memory_order_release);
	} else
		ram = m_bootRam; // still booting: what it is booting with
	if (!m_powered) {
		ram = m_offRam;
		whole.clear(); // off: the next power-on boots
	}
	state.setProperty("powered", m_powered, nullptr);
	if (!ram.empty())
		state.setProperty("nvram", juce::var(juce::MemoryBlock(ram.data(), ram.size())), nullptr);
	if (!whole.empty())
		state.setProperty("board", juce::var(juce::MemoryBlock(whole.data(), whole.size())), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void H3000Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	std::vector<uint8_t> ram;
	if (auto *block = state.getProperty("nvram").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		ram.assign(p, p + block->getSize());
	}
	std::vector<uint8_t> whole;
	if (auto *block = state.getProperty("board").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		whole.assign(p, p + block->getSize());
	}
	const bool powered = state.getProperty("powered", true);
	for (const auto *name : {"nvram", "board", "powered"})
		state.removeProperty(name, nullptr);
	m_params.replaceState(state);
	if (powered) {
		m_powered = true;
		// the whole board as it was; a board from another format boots from its NVRAM
		if (whole.empty() || !restoreBoard(whole, ram))
			startBoot(ram);
	} else {
		stopBoot();
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
		m_powered = false;
		m_offRam = ram;
	}
}

} // namespace h3000
