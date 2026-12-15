#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "matrix1000/core/warm.h"

#include <chrono>
#include <mutex>

namespace {

constexpr int kRamSize = matrix1000::Board::kRamSize;

// One warm-up at a time in the process: other instances wait for its result.
std::mutex g_warmMutex;

// Whether the firmware has a use for a system exclusive message (its bytes after F0): Oberheim's own,
// and the universal Device Inquiry (7E, channel, 06 01).
bool firmwareTakes(const uint8_t *d, int n)
{
	return n >= 1 && (d[0] == 0x10 || (n == 4 && d[0] == 0x7e && d[2] == 0x06 && d[3] == 0x01));
}

int midiLength(uint8_t status)
{
	if (status >= 0xf0) {
		switch (status) {
			case 0xf1: case 0xf3: return 2;
			case 0xf2: return 3;
			default: return 1;
		}
	}
	switch (status & 0xf0) {
		case 0xc0: case 0xd0: return 2;
		default: return 3;
	}
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Matrix1000Processor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("volume", 1), "Volume", juce::NormalisableRange<float>(0.0f, 10.0f),
	                                                  8.0f, attrs));
	return l;
}

Matrix1000Processor::Matrix1000Processor(const juce::MemoryBlock *os, const juce::MemoryBlock *patches, lemus::Artwork artwork,
                                         const juce::MemoryBlock *banks)
	: AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_params(*this, nullptr, "MATRIX1000", layout()), m_artwork(std::move(artwork))
{
	m_volume = m_params.getRawParameterValue("volume");
	m_queue.reserve(64);
	m_midiOutBytes.reserve(512);
	m_romOk = os != nullptr && os->getSize() == 0x8000 && patches != nullptr && patches->getSize() == 0x10000;
	if (!m_romOk)
		return;
	m_os.assign(static_cast<const uint8_t *>(os->getData()), static_cast<const uint8_t *>(os->getData()) + 0x8000);
	m_patches.assign(static_cast<const uint8_t *>(patches->getData()), static_cast<const uint8_t *>(patches->getData()) + 0x10000);
	if (banks != nullptr)
		m_banks.assign(static_cast<const uint8_t *>(banks->getData()), static_cast<const uint8_t *>(banks->getData()) + banks->getSize());

	juce::MemoryBlock cached;
	if (warmCacheFile().loadFileAsData(cached) && cached.getSize() == size_t(kRamSize)) {
		const auto *p = static_cast<const uint8_t *>(cached.getData());
		const std::vector<uint8_t> ram(p, p + kRamSize);
		m_machine = newMachine(&ram);
	} else {
		m_machine = newMachine(nullptr);
		startWarmUp();
	}
}

Matrix1000Processor::~Matrix1000Processor()
{
	m_cancelWarm = true;
	if (m_warmThread.joinable())
		m_warmThread.join();
}

juce::File Matrix1000Processor::warmCacheFile() const
{
	return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
#if JUCE_MAC
	    .getChildFile("Application Support")
#endif
	    .getChildFile("Lemus")
	    .getChildFile("matrix1000")
	    .getChildFile(m_banks.empty() ? matrix1000::kFactoryFile : matrix1000::kFactoryPatchesFile);
}

std::unique_ptr<matrix1000::Machine> Matrix1000Processor::newMachine(const std::vector<uint8_t> *ram, uint32_t held, bool live) const
{
	auto m = std::make_unique<matrix1000::Machine>(m_os.data(), m_patches.data());
	m->prepare(m_rate);
	if (ram != nullptr && ram->size() == size_t(kRamSize))
		std::copy(ram->begin(), ram->end(), m->board().ram().begin());
	if (held == 0 && !live) {
		matrix1000::boot(*m);
		return m;
	}
	for (int k = 0; k < matrix1000::Board::kKeys; ++k)
		if ((held >> k) & 1)
			m->board().setKey(k, true);
	m->powerOn();
	return m;
}

void Matrix1000Processor::startWarmUp()
{
	m_warming = true;
	m_warmThread = std::thread([this] {
		std::unique_lock<std::mutex> lock(g_warmMutex, std::defer_lock);
		while (!lock.try_lock()) {
			if (m_cancelWarm)
				return;
			std::this_thread::sleep_for(std::chrono::milliseconds(200));
		}
		std::vector<uint8_t> ram;
		juce::MemoryBlock cached;
		if (warmCacheFile().loadFileAsData(cached) && cached.getSize() == size_t(kRamSize)) {
			// Another instance did it while this one waited.
			const auto *p = static_cast<const uint8_t *>(cached.getData());
			ram.assign(p, p + kRamSize);
		} else {
			matrix1000::Machine m(m_os.data(), m_patches.data());
			const auto result = matrix1000::warmUp(m, [this] { return m_cancelWarm.load(); }, m_banks);
			if (m_cancelWarm)
				return;
			ram.assign(m.board().ram().begin(), m.board().ram().end());
			if (result.ok) {
				auto f = warmCacheFile();
				f.getParentDirectory().createDirectory();
				f.replaceWithData(ram.data(), ram.size());
			}
		}
		auto next = newMachine(&ram);
		{
			const juce::SpinLock::ScopedLockType l(m_swapLock);
			m_pending = std::move(next);
		}
		m_warming = false;
	});
}

void Matrix1000Processor::waitForWarmUp()
{
	if (m_warmThread.joinable())
		m_warmThread.join();
}

bool Matrix1000Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && layouts.inputBuses.isEmpty();
}

void Matrix1000Processor::prepareToPlay(double sampleRate, int)
{
	m_rate = sampleRate;
	const juce::SpinLock::ScopedLockType l(m_swapLock);
	if (m_machine)
		m_machine->prepare(sampleRate);
	setLatencySamples(m_machine ? juce::roundToInt(m_machine->latencySamples()) : 0);
}

void Matrix1000Processor::setKey(int key, bool down)
{
	if (key >= 0 && key < matrix1000::Board::kKeys) {
		if (down)
			m_keysDown.fetch_or(1u << key);
		else
			m_keysDown.fetch_and(~(1u << key));
	}
	const juce::SpinLock::ScopedLockType l(m_queueLock);
	m_queue.push_back({key, down});
}

void Matrix1000Processor::setPowered(bool on)
{
	if (on == m_powered.load())
		return;
	if (on && m_romOk) {
		// The firmware starts again from the battery RAM (built here, swapped in by the audio thread),
		// live, as on the unit: OS 1.11 shows its version (111) for about 0.35 s, silent, then the
		// patch. Keys held through the power-on are down from the reset; panel input queued while the
		// unit was off is dropped, as a unit that is off takes none, and the held keys stand for it.
		{
			const juce::SpinLock::ScopedLockType l(m_queueLock);
			m_queue.clear();
		}
		const auto r = ram();
		auto next = newMachine(&r, m_keysDown.load(), true);
		std::unique_ptr<matrix1000::Machine> old;
		const juce::SpinLock::ScopedLockType l(m_swapLock);
		old = std::move(m_retired); // freed here, off the audio thread, after the lock
		m_pending = std::move(next);
	}
	m_powered = on;
}

void Matrix1000Processor::collectMidiOut(matrix1000::Machine &m, juce::MidiBuffer &out, int sample)
{
	auto &bytes = m.board().midiOut();
	for (const auto b : bytes) {
		if (b >= 0xf8) {
			out.addEvent(&b, 1, sample); // real-time bytes stand alone
			continue;
		}
		const bool inSysEx = !m_midiOutBytes.empty() && m_midiOutBytes[0] == 0xf0;
		if (b == 0xf7 && !inSysEx) {
			m_midiOutBytes.clear(); // the firmware sends a lone F7 ahead of its identity reply: no message of its own
			continue;
		}
		if (b >= 0x80 && !(inSysEx && b == 0xf7))
			m_midiOutBytes.clear();
		m_midiOutBytes.push_back(b);
		const uint8_t status = m_midiOutBytes[0];
		if (status < 0x80) {
			m_midiOutBytes.clear(); // data with no status: dropped
			continue;
		}
		if (status == 0xf0) {
			if (b == 0xf7) {
				out.addEvent(m_midiOutBytes.data(), int(m_midiOutBytes.size()), sample);
				m_midiOutBytes.clear();
			}
			continue;
		}
		if (int(m_midiOutBytes.size()) == midiLength(status)) {
			out.addEvent(m_midiOutBytes.data(), int(m_midiOutBytes.size()), sample);
			m_midiOutBytes.resize(1); // running status
			if (status >= 0xf0)
				m_midiOutBytes.clear();
		}
	}
	bytes.clear();
}

void Matrix1000Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	// An offline render waits for a first start's calibration rather than starting silent.
	if (isNonRealtime())
		while (m_warming.load())
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
	{
		// The machine it replaces is kept for the message thread to free: nothing is freed here. A
		// swap waits while the last one's is still kept.
		const juce::SpinLock::ScopedTryLockType l(m_swapLock);
		if (l.isLocked() && m_pending && !m_retired) {
			m_retired = std::move(m_machine);
			m_machine = std::move(m_pending);
			m_machine->prepare(m_rate);
		}
	}
	if (!m_romOk || !m_machine || !m_powered.load()) {
		buffer.clear();
		midi.clear();
		if (!m_powered.load()) {
			const juce::SpinLock::ScopedTryLockType l(m_displayLock);
			if (l.isLocked())
				m_display = {};
		}
		return;
	}
	auto &m = *m_machine;
	m.setVolume(double(m_volume->load()) / 10.0);
	{
		const juce::SpinLock::ScopedLockType l(m_queueLock);
		for (const auto &e : m_queue)
			m.board().setKey(e.key, e.down);
		m_queue.clear();
	}

	float *left = buffer.getWritePointer(0);
	juce::MidiBuffer out;
	int pos = 0;
	auto run = [&](int to) {
		if (to <= pos)
			return;
		m.process(left + pos, to - pos);
		pos = to;
	};
	for (const auto meta : midi) {
		run(juce::jlimit(0, n, meta.samplePosition));
		const auto msg = meta.getMessage();
		// System exclusive not Oberheim's stays out of the firmware: Logic and GarageBand send an
		// instrument a master fine tuning and a MIDI tuning dump (about 420 bytes) at each Play, and at
		// MIDI's 0.32 ms a byte through the ACIA it would hold the first notes back about 130 ms (the
		// 909's forum t/67). The firmware ignores them. The universal Device Inquiry does go in: OS 1.11
		// answers it, and editors look for the unit with it.
		if (msg.isSysEx() && !firmwareTakes(msg.getSysExData(), msg.getSysExDataSize()))
			continue;
		const auto *d = msg.getRawData();
		for (int i = 0; i < msg.getRawDataSize(); ++i)
			m.board().midiIn(d[i]);
	}
	run(n);
	for (int c = 1; c < buffer.getNumChannels(); ++c)
		buffer.copyFrom(c, 0, buffer, 0, 0, n); // the unit's one output on both sides
	m_asleep.store(m.asleep(), std::memory_order_relaxed);
	collectMidiOut(m, out, juce::jmax(0, n - 1));
	midi.swapWith(out);

	const juce::SpinLock::ScopedTryLockType l(m_displayLock);
	if (l.isLocked()) {
		m_display.digits = m.board().digits();
		m_display.leds = m.board().leds();
		m_solvers = m.solverStats();
	}
}

matrix1000::Solvers Matrix1000Processor::solverStats() const
{
	const juce::SpinLock::ScopedLockType l(m_displayLock);
	return m_solvers;
}

Matrix1000Processor::Display Matrix1000Processor::display() const
{
	const juce::SpinLock::ScopedLockType l(m_displayLock);
	return m_display;
}

juce::String Matrix1000Processor::status() const
{
	if (!m_romOk)
		return "ROMs missing";
	if (m_warming)
		return "CALIBRATING: first start, the unit re-initializes and calibrates itself";
	return {};
}

std::vector<uint8_t> Matrix1000Processor::ram() const
{
	const juce::SpinLock::ScopedLockType l(m_swapLock);
	if (m_pending)
		return {m_pending->board().ram().begin(), m_pending->board().ram().end()};
	if (!m_machine)
		return {};
	return {m_machine->board().ram().begin(), m_machine->board().ram().end()};
}

void Matrix1000Processor::setRam(const std::vector<uint8_t> &ram)
{
	if (!m_romOk)
		return;
	m_cancelWarm = true;
	if (m_warmThread.joinable())
		m_warmThread.join();
	m_warming = false;
	auto next = newMachine(&ram);
	std::unique_ptr<matrix1000::Machine> old;
	const juce::SpinLock::ScopedLockType l(m_swapLock);
	old = std::move(m_retired);
	m_pending = std::move(next);
}

void Matrix1000Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", m_modelVersion, nullptr);
	state.setProperty("power", m_powered.load(), nullptr);
	const auto r = ram();
	if (!r.empty())
		state.setProperty("ram", juce::MemoryBlock(r.data(), r.size()).toBase64Encoding(), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void Matrix1000Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = int(state.getProperty("model", kModelVersion));
	m_powered = bool(state.getProperty("power", true));
	juce::MemoryBlock block;
	std::vector<uint8_t> r;
	if (block.fromBase64Encoding(state.getProperty("ram").toString()) && block.getSize() == size_t(kRamSize)) {
		const auto *p = static_cast<const uint8_t *>(block.getData());
		r.assign(p, p + kRamSize);
	}
	state.removeProperty("model", nullptr);
	state.removeProperty("power", nullptr);
	state.removeProperty("ram", nullptr);
	m_params.replaceState(state);
	if (!r.empty())
		setRam(r);
}

juce::AudioProcessorEditor *Matrix1000Processor::createEditor() { return new Matrix1000Editor(*this); }
