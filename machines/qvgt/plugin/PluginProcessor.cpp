#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "host/Roms.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace {
// The INPUT and OUTPUT pots' rotation 0-10 (the panel's scale) as 0-1; the stages around them are
// the unit's (core/unit.h).
double rotation(float r) { return juce::jlimit(0.0, 1.0, double(r) / 10.0); }

int64_t nowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
// A block started this recently: the audio thread is running, and copies the RAM for a save itself.
constexpr int64_t kAudioRunningNs = 250'000'000;
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout QVGTProcessor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("input", 1), "Input", juce::NormalisableRange<float>(0.0f, 10.0f), 6.0f, attrs));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("output", 1), "Output", juce::NormalisableRange<float>(0.0f, 10.0f), 5.0f, attrs));
	return l;
}

QVGTProcessor::QVGTProcessor(const juce::MemoryBlock *rom, const juce::MemoryBlock *lcdFont, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "qvgt", layout())
{
	m_midiOut.reserve(kMaxSysex + 8192); // the longest SysEx and a block's bytes after it
	m_input = m_params.getRawParameterValue("input");
	m_output = m_params.getRawParameterValue("output");
	if (rom != nullptr) {
		const auto sha1 = lemus::sha1Hex(rom->getData(), rom->getSize());
		m_firmware = sha1 == kV103Sha1 ? "v1.03" : sha1 == kV100Sha1 ? "v1.00" : "";
		const auto *p = static_cast<const uint8_t *>(rom->getData());
		std::vector<uint8_t> image(p, p + rom->getSize());
		if (qvgt::Board::prepareRom(image))
			m_rom = std::move(image);
	}
	if (lcdFont != nullptr && lcdFont->getSize() == 4096) {
		const auto *p = static_cast<const uint8_t *>(lcdFont->getData());
		m_lcdFont.assign(p, p + 4096);
	}
	startBoot({});
}

QVGTProcessor::~QVGTProcessor() { stopBoot(); }

void QVGTProcessor::stopBoot()
{
	m_cancelBoot = true;
	if (m_boot.joinable())
		m_boot.join();
	m_cancelBoot = false;
}

// The firmware from reset with `ram` (empty: a new unit, which gets the factory programs). A load
// runs the boot ahead, as fast as it runs, without audio (a plugin load is not a power-on); `live`
// (POWER) only resets it, and the audio thread runs the boot in real time, as the unit does: the
// banner, then the program about 2.8 s in (from the battery RAM), silent meanwhile.
void QVGTProcessor::startBoot(const std::vector<uint8_t> &ram, bool live)
{
	stopBoot();
	m_bootRam = ram;
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
	}
	if (!romLoaded())
		return;
	auto unit = std::make_unique<qvgt::Unit>(m_rom);
	if (ram.size() == qvgt::kRamSize)
		std::memcpy(unit->board().ram().data(), ram.data(), qvgt::kRamSize);
	// POWER: the keys and footswitches held through it are down from reset (the self-test, BYPASS
	// and CONFIG). Panel input queued while off is dropped, as a unit that is off takes none; the
	// held keys stand for it.
	uint32_t held = 0;
	if (live) {
		held = m_held.load();
		const juce::SpinLock::ScopedLockType lock(m_keysLock);
		m_keys.clear();
	}
	m_unit = std::move(unit);
	const bool factory = ram.size() != qvgt::kRamSize;
	m_booting.store(true, std::memory_order_release);
	m_boot = std::thread([this, factory, live, held] {
		auto &u = *m_unit;
		if (factory) {
			// a new unit: the factory programs, as it leaves the factory (ahead, POWER or not)
			u.powerOn();
			if (!m_cancelBoot)
				u.recallFactoryPrograms();
		}
		if (live) {
			for (int k = 0; k < 16; ++k)
				if ((held >> k) & 1)
					u.board().setKey(k, true);
			for (int f = 0; f < 2; ++f)
				if ((held >> (16 + f)) & 1)
					u.board().setFootswitch(f, true);
			u.powerOn(0.0);
		} else if (!factory)
			u.powerOn();
		while (!m_cancelBoot) {
			// at the host's rate. A prepareToPlay meanwhile leaves a unit that isn't ready to this,
			// with the new rate in m_rate: prepared again until the rate it has is still the host's
			const double rate = m_rate.load();
			u.prepare(rate);
			if (live)
				u.dischargeDryCv();
			applyGains();
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			if (rate == m_rate.load()) {
				m_ready.store(true, std::memory_order_release);
				break;
			}
		}
		m_booting.store(false, std::memory_order_release); // with m_audioLock free
	});
}

void QVGTProcessor::waitForBoot()
{
	if (m_boot.joinable())
		m_boot.join();
}

void QVGTProcessor::setPowered(bool on)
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

// Mono or stereo, both ways, as the jacks take it: the inputs are cross-normalled (one plug feeds
// both), and so are the outputs (one plug joins both lines: their average).
bool QVGTProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
	const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
	return (in == mono || in == stereo) && (out == mono || out == stereo);
}

void QVGTProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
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
	setLatencySamples(m_unit != nullptr ? m_unit->latencyAt(sampleRate) : 0);
}

void QVGTProcessor::applyGains()
{
	m_unit->inputPot = rotation(m_input->load());
	m_unit->outputPot = rotation(m_output->load());
}

void QVGTProcessor::setKey(int key, bool down, bool hard)
{
	const uint32_t bit = key >= kFootswitchKey ? 1u << (16 + ((key - kFootswitchKey) & 1)) : 1u << (key & 15);
	if (down)
		m_held.fetch_or(bit);
	else
		m_held.fetch_and(~bit);
	const juce::SpinLock::ScopedLockType lock(m_keysLock);
	m_keys.push_back({key, down, hard});
}

void QVGTProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	m_lastBlockNs.store(nowNs(), std::memory_order_relaxed);
	// Rendering offline, the host can wait: for the firmware's start first (up to 20 s), so a bounce
	// right after a load or a session load doesn't begin in silence. After POWER on it waits only for
	// the reset: the boot is then the render's, in real time.
	if (isNonRealtime())
		for (int i = 0; i < 20000 && m_booting.load(std::memory_order_acquire); ++i)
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
	{
		const juce::SpinLock::ScopedTryLockType lock(m_keysLock);
		if (lock.isLocked() && !m_keys.empty()) {
			for (const auto &k : m_keys) {
				if (k.key >= kFootswitchKey) {
					board.setFootswitch(k.key - kFootswitchKey, k.down);
					continue;
				}
				if (k.down)
					board.setKeyForce(k.hard ? qvgt::Unit::kHardPress : qvgt::Unit::kLightPress);
				board.setKey(k.key, k.down);
			}
			m_keys.clear();
			u.wake();
		}
	}
	for (const auto event : midi) {
		const auto msg = event.getMessage();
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
	// A mono input is one plug in the cross-normalled inputs: both sides. A mono output is one plug
	// in the outputs, whose switches then join both lines through R151, R152 (470 each): the average.
	const int inChannels = getTotalNumInputChannels();
	const bool oneOut = getTotalNumOutputChannels() < 2 || buffer.getNumChannels() < 2;
	const float *inL = inChannels > 0 ? buffer.getReadPointer(0) : m_silence.data();
	const float *inR = inChannels > 1 ? buffer.getReadPointer(1) : inL;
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
void QVGTProcessor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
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

void QVGTProcessor::publishDisplay()
{
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (!lock.isLocked())
		return;
	auto &board = m_unit->board();
	board.lcd().line(0, m_display.text[0]);
	board.lcd().line(1, m_display.text[1]);
	std::memcpy(m_display.cgram, board.lcd().cgram, sizeof(m_display.cgram));
	m_display.on = board.lcd().displayOn;
	m_display.latch0400 = board.latch(qvgt::Board::kLatch0400);
	m_display.latch0600 = board.latch(qvgt::Board::kLatch0600);
	m_display.latch0800 = board.latch(qvgt::Board::kLatch0800);
	m_display.clip = m_unit->clip();
	m_display.headroom = m_unit->headroom();
	m_solverStats = m_unit->solverStats();
}

QVGTProcessor::Display QVGTProcessor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

qvgt::SolverStats QVGTProcessor::solverStats() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_solverStats;
}

juce::AudioProcessorEditor *QVGTProcessor::createEditor() { return new QVGTEditor(*this); }

void QVGTProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	std::vector<uint8_t> ram;
	if (m_ready.load(std::memory_order_acquire) && nowNs() - m_lastBlockNs.load(std::memory_order_relaxed) > kAudioRunningNs) {
		// no audio running: the unit is ours (the lock keeps out a block that starts meanwhile)
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		if (m_ready.load(std::memory_order_acquire))
			ram.assign(m_unit->board().ram().begin(), m_unit->board().ram().end());
		else
			ram = m_bootRam;
	} else if (m_ready.load(std::memory_order_acquire)) {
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
	state.setProperty("firmware", m_firmware, nullptr);
	if (!ram.empty())
		state.setProperty("ram", juce::var(juce::MemoryBlock(ram.data(), ram.size())), nullptr);
	if (!m_asideRam.empty()) {
		state.setProperty("asideFirmware", m_asideFirmware, nullptr);
		state.setProperty("asideRam", juce::var(juce::MemoryBlock(m_asideRam.data(), m_asideRam.size())), nullptr);
	}
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void QVGTProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	auto bytes = [&](const char *name) {
		std::vector<uint8_t> v;
		if (auto *block = state.getProperty(name).getBinaryData(); block != nullptr) {
			const auto *p = static_cast<const uint8_t *>(block->getData());
			v.assign(p, p + block->getSize());
		}
		return v;
	};
	// The RAM is the firmware's it was saved with (0.1.0 took v1.03 only). Opened with another, the
	// unit starts as a new one, with its factory programs, and the session keeps the saved RAM for
	// when that firmware is back.
	auto ram = bytes("ram");
	const juce::String savedFirmware = state.getProperty("firmware", "v1.03");
	auto aside = bytes("asideRam");
	const juce::String asideFirmware = state.getProperty("asideFirmware");
	if (savedFirmware != m_firmware) {
		std::vector<uint8_t> mine;
		if (asideFirmware == m_firmware)
			mine = std::move(aside);
		m_asideFirmware = savedFirmware;
		m_asideRam = std::move(ram);
		ram = std::move(mine);
	} else {
		m_asideFirmware = asideFirmware;
		m_asideRam = std::move(aside);
	}
	if (m_asideRam.empty())
		m_asideFirmware.clear();
	const bool powered = state.getProperty("powered", true);
	for (const auto *name : {"ram", "powered", "firmware", "asideFirmware", "asideRam"})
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
