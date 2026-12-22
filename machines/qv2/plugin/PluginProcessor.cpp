#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace {
// The knobs' rotation 0-10 (as the parameters show it) as 0-1.
double rotation(float r) { return juce::jlimit(0.0, 1.0, double(r) / 10.0); }
// The firmware takes a detent at a time from its timer 0 interrupt: one every 6 ms at most.
constexpr double kDetentSeconds = 0.006;
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout QV2Processor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); });
	// Defaults (as the QuadraVerb's): INPUT at the input stages' unity gain (3.33: the pot's 10 %
	// share over R62/R56's 1K, core/unit.h), where the host's 0 dBFS (+4 dBu) reaches the A/D at
	// -0.8 dBFS; OUTPUT where a dry program comes out at the level it went in (5.45). The reference
	// manual starts both at "about 2 o'clock" (p. 18), for -10 dBV and guitar levels.
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("inputL", 1), "Input Level Left", juce::NormalisableRange<float>(0.0f, 10.0f), 3.33f, attrs));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("inputR", 1), "Input Level Right", juce::NormalisableRange<float>(0.0f, 10.0f), 3.33f, attrs));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("output", 1), "Output", juce::NormalisableRange<float>(0.0f, 10.0f), 5.45f, attrs));
	return l;
}

QV2Processor::QV2Processor(const juce::MemoryBlock *rom, const juce::MemoryBlock *lcdFont, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "qv2", layout())
{
	m_midiOut.reserve(kMaxSysex + 8192); // the longest SysEx and a block's bytes after it
	m_inputL = m_params.getRawParameterValue("inputL");
	m_inputR = m_params.getRawParameterValue("inputR");
	m_output = m_params.getRawParameterValue("output");
	if (rom != nullptr) {
		const auto *p = static_cast<const uint8_t *>(rom->getData());
		std::vector<uint8_t> image(p, p + rom->getSize());
		if (qv2::Board::checkRom(image))
			m_rom = std::move(image);
	}
	if (lcdFont != nullptr && lcdFont->getSize() == 4096) {
		const auto *p = static_cast<const uint8_t *>(lcdFont->getData());
		m_lcdFont.assign(p, p + 4096);
	}
	startBoot({});
}

QV2Processor::~QV2Processor() { stopBoot(); }

void QV2Processor::stopBoot()
{
	m_cancelBoot = true;
	if (m_boot.joinable())
		m_boot.join();
	m_cancelBoot = false;
}

// The firmware from reset with `ram` (empty: a new unit, reinitialized as at the factory). A load
// runs the boot ahead, as fast as it runs, without audio (a plugin load is not a power-on); `live`
// (POWER) only resets it, and the audio thread runs the boot in real time, as the unit does: the
// banner, then the program about 1.3 s in (from the battery RAM), silent meanwhile.
void QV2Processor::startBoot(const std::vector<uint8_t> &ram, bool live)
{
	stopBoot();
	m_bootRam = ram;
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
	}
	if (!romLoaded())
		return;
	auto unit = std::make_unique<qv2::Unit>(m_rom);
	if (ram.size() == qv2::kRamSize)
		std::memcpy(unit->board().ram().data(), ram.data(), qv2::kRamSize);
	// Keys held through the power-on are down from reset: the firmware reads them about 84 ms in
	// (the self-test's check, docs/firmware.md). Panel input queued before it is dropped, as a unit
	// that is off takes none; the held keys stand for it.
	const uint32_t held = m_keysDown.load();
	for (int k = 0; k < 16; ++k)
		if ((held >> k) & 1)
			unit->board().setKey(k, true);
	{
		const juce::SpinLock::ScopedLockType lock(m_inputsLock);
		m_inputs.clear();
	}
	m_unit = std::move(unit);
	const bool factory = ram.size() != qv2::kRamSize;
	m_boot = std::thread([this, factory, live] {
		auto &u = *m_unit;
		if (factory)
			u.reinitialize();
		else
			u.powerOn(live ? 0.0 : 1.5);
		while (!m_cancelBoot) {
			// at the host's rate. A prepareToPlay meanwhile leaves a unit that isn't ready to this,
			// with the new rate in m_rate: prepared again until the rate it has is still the host's
			// (as the QuadraVerb's and the QuadraVerb GT's)
			const double rate = m_rate.load();
			u.prepare(rate);
			applyGains();
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			if (rate == m_rate.load()) {
				m_ready.store(true, std::memory_order_release);
				break;
			}
		}
	});
}

void QV2Processor::waitForBoot()
{
	if (m_boot.joinable())
		m_boot.join();
}

void QV2Processor::setPowered(bool on)
{
	if (on == m_powered)
		return;
	if (!on) {
		stopBoot();
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		if (m_unit != nullptr && m_ready.load(std::memory_order_acquire))
			m_offRam.assign(m_unit->board().ram().begin(), m_unit->board().ram().end());
		else
			m_offRam = m_bootRam;
		m_ready = false;
		m_powered = false;
		return;
	}
	m_powered = true;
	startBoot(m_offRam, true);
}

// Mono or stereo both ways: a plug in RIGHT/MONO IN alone feeds both inputs (J7 normals to J6,
// service manual §3.10); a mono output takes both lines' average.
bool QV2Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
	const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
	return (in == mono || in == stereo) && (out == mono || out == stereo);
}

void QV2Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	m_silence.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	m_right.assign(m_silence.size(), 0.0f);
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		if (m_unit != nullptr && m_ready.load(std::memory_order_acquire))
			m_unit->prepare(sampleRate);
	}
	// this rate's, booted or still booting (the boot prepares the unit at m_rate)
	setLatencySamples(qv2::Unit::latencyAt(sampleRate));
}

void QV2Processor::applyGains()
{
	m_unit->inputPotL = rotation(m_inputL->load());
	m_unit->inputPotR = rotation(m_inputR->load());
	m_unit->outputPot = rotation(m_output->load());
}

void QV2Processor::setKey(int key, bool down)
{
	const uint32_t bit = 1u << (key & 15);
	if (down)
		m_keysDown.fetch_or(bit);
	else
		m_keysDown.fetch_and(~bit);
	queue({kKey, key, down});
}

void QV2Processor::queue(Input in)
{
	const juce::SpinLock::ScopedLockType lock(m_inputsLock);
	m_inputs.push_back(in);
}

void QV2Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	// rendering offline, the host can wait: the firmware's start first (up to 20 s), so a render of a
	// just-loaded instance doesn't begin in silence (as the QuadraVerb's and the SP-12's)
	if (isNonRealtime() && m_powered && romLoaded())
		for (int i = 0; i < 20000 && !m_ready.load(std::memory_order_acquire); ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
	const juce::SpinLock::ScopedTryLockType audio(m_audioLock);
	if (!audio.isLocked() || !m_ready.load(std::memory_order_acquire)) {
		buffer.clear();
		midi.clear();
		return;
	}
	auto &u = *m_unit;
	auto &board = u.board();

	if (m_ramAsk.load(std::memory_order_acquire) == 1) {
		m_ramCopy.assign(board.ram().begin(), board.ram().end());
		m_ramAsk.store(2, std::memory_order_release);
	}
	// The wheel's detents wait their turn (kDetentSeconds apart); the rest lands at once.
	int &wheel = m_wheel;
	double &sinceDetent = m_sinceDetent;
	{
		const juce::SpinLock::ScopedTryLockType lock(m_inputsLock);
		if (lock.isLocked() && !m_inputs.empty()) {
			for (const auto &in : m_inputs) {
				switch (in.kind) {
				case kKey: board.setKey(in.value, in.down); break;
				case kWheel: wheel += in.value; break;
				case kPush: board.setWheelPush(in.down); break;
				case kFoot: board.setFootswitch(in.value, in.down); break;
				}
			}
			m_inputs.clear();
			u.wake();
		}
	}
	for (const auto event : midi) {
		const auto msg = event.getMessage();
		// System exclusive not Alesis's (F0 00 00 0E: the unit's edits, dumps and requests, service
		// manual "System exclusive format") stays out of the firmware: Logic and GarageBand send a
		// master fine tuning and a tuning dump (about 420 bytes) at each Play, and at MIDI's 0.32 ms a
		// byte they would hold a program change back about 130 ms (as the TR-909's, forum t/67).
		if (msg.isSysEx()) {
			const auto *sx = msg.getSysExData();
			if (msg.getSysExDataSize() < 3 || sx[0] != 0x00 || sx[1] != 0x00 || sx[2] != 0x0e)
				continue;
		}
		const auto *data = msg.getRawData();
		for (int b = 0; b < msg.getRawDataSize(); ++b)
			board.midiIn(data[b]);
		u.wake();
	}
	applyGains();

	if (int(m_silence.size()) < n) {
		m_silence.assign(size_t(n), 0.0f);
		m_right.assign(size_t(n), 0.0f);
	}
	const int inChannels = getTotalNumInputChannels();
	const bool oneOut = getTotalNumOutputChannels() < 2 || buffer.getNumChannels() < 2;
	const float *inL = inChannels > 0 ? buffer.getReadPointer(0) : m_silence.data();
	const float *inR = inChannels > 1 ? buffer.getReadPointer(1) : inL;
	float *outL = buffer.getWritePointer(0), *outR = oneOut ? m_right.data() : buffer.getWritePointer(1);
	const double rate = m_rate.load();
	const int chunk = wheel != 0 ? juce::jmax(1, int(kDetentSeconds * rate)) : n;
	for (int at = 0; at < n; at += chunk) {
		if (wheel != 0 && sinceDetent >= kDetentSeconds) {
			board.turnWheel(wheel > 0 ? 1 : -1);
			wheel += wheel > 0 ? -1 : 1;
			sinceDetent = 0;
			u.wake();
		}
		const int len = juce::jmin(chunk, n - at);
		u.process(inL + at, inR + at, outL + at, outR + at, len);
		sinceDetent += len / rate;
	}
	if (oneOut)
		for (int i = 0; i < n; ++i)
			outL[i] = 0.5f * (outL[i] + outR[i]);
	for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
		buffer.clear(ch, 0, n);
	m_asleep.store(u.asleep(), std::memory_order_relaxed);

	// MIDI out as the UART sends it: whole messages this block, a message still being sent kept for
	// the next one (with the last status, for running status)
	midi.clear();
	board.takeMidiOut(m_midiOut);
	midiOutMessages(midi);
	publishDisplay();
}

void QV2Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	m_midiOut.insert(m_midiOut.end(), bytes, bytes + count);
	midiOutMessages(midi);
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it. A longer one is dropped, and so is the rest of it up to its F7, so none of it is read as
// running status.
void QV2Processor::midiOutMessages(juce::MidiBuffer &midi)
{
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

void QV2Processor::publishDisplay()
{
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (!lock.isLocked())
		return;
	auto &board = m_unit->board();
	board.lcd().line(0, m_display.text);
	std::memcpy(m_display.cgram, board.lcd().cgram, sizeof(m_display.cgram));
	m_display.on = board.lcd().displayOn;
	m_display.u10 = board.latch(0);
	m_display.u11 = board.latch(1);
	m_display.u25 = board.latch(3);
}

QV2Processor::Display QV2Processor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *QV2Processor::createEditor() { return new QV2Editor(*this); }

void QV2Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	std::vector<uint8_t> ram;
	if (m_ready.load(std::memory_order_acquire)) {
		m_ramAsk.store(1, std::memory_order_release);
		for (int i = 0; i < 400 && m_ramAsk.load(std::memory_order_acquire) != 2; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (m_ramAsk.load(std::memory_order_acquire) == 2)
			ram = m_ramCopy;
		else {
			// no audio running: the unit is ours
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			ram.assign(m_unit->board().ram().begin(), m_unit->board().ram().end());
		}
		m_ramAsk.store(0, std::memory_order_release);
	} else
		ram = m_bootRam; // still booting: what it is booting with
	if (!m_powered)
		ram = m_offRam;
	state.setProperty("powered", m_powered, nullptr);
	if (!ram.empty())
		state.setProperty("ram", juce::var(juce::MemoryBlock(ram.data(), ram.size())), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void QV2Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	std::vector<uint8_t> ram;
	if (auto *block = state.getProperty("ram").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		ram.assign(p, p + block->getSize());
	}
	const bool powered = state.getProperty("powered", true);
	for (const auto *name : {"ram", "powered"})
		state.removeProperty(name, nullptr);
	m_params.replaceState(state);
	if (powered) {
		m_powered = true;
		startBoot(ram);
	} else {
		stopBoot();
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
		m_powered = false;
		m_offRam = ram;
	}
}
