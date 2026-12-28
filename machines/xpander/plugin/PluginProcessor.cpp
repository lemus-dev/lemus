#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "host/WarmFolder.h"
#include "xpander/core/warm.h"

#include <chrono>
#include <mutex>

namespace {

constexpr int kRamSize = xpander::MainBoard::kRamSize;

// One warm-up at a time in the process: other instances wait for its result.
std::mutex g_warmMutex;

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout XpanderProcessor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("volume", 1), "Volume", juce::NormalisableRange<float>(0.0f, 10.0f),
	                                                  8.0f, attrs));
	return l;
}

XpanderProcessor::XpanderProcessor(const std::vector<const juce::MemoryBlock *> &main,
                                   const std::vector<const juce::MemoryBlock *> &voice, lemus::Artwork artwork,
                                   const juce::MemoryBlock *patches)
	: AudioProcessor([] {
		  auto b = BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true);
		  for (const char *n : {"VOICE 1", "VOICE 2", "VOICE 3", "VOICE 4", "VOICE 5", "VOICE 6"})
			  b = b.withOutput(n, juce::AudioChannelSet::mono(), false);
		  return b;
	  }()),
	  m_params(*this, nullptr, "XPANDER", layout()), m_artwork(std::move(artwork))
{
	m_volume = m_params.getRawParameterValue("volume");
	m_queue.reserve(256);
	m_romOk = main.size() == 4 && voice.size() == 2;
	for (const auto *b : main)
		m_romOk = m_romOk && b != nullptr && b->getSize() == 8192;
	for (const auto *b : voice)
		m_romOk = m_romOk && b != nullptr && b->getSize() == 8192;
	if (!m_romOk)
		return;
	for (const auto *b : main)
		m_mainRom.insert(m_mainRom.end(), static_cast<const uint8_t *>(b->getData()), static_cast<const uint8_t *>(b->getData()) + 8192);
	for (const auto *b : voice)
		m_voiceRom.insert(m_voiceRom.end(), static_cast<const uint8_t *>(b->getData()), static_cast<const uint8_t *>(b->getData()) + 8192);
	if (patches != nullptr)
		m_patches.assign(static_cast<const uint8_t *>(patches->getData()), static_cast<const uint8_t *>(patches->getData()) + patches->getSize());

	if (const auto ram = keptRam(); !ram.empty())
		m_machine = newMachine(&ram);
	else {
		m_machine = newMachine(nullptr);
		startWarmUp();
	}
}

XpanderProcessor::~XpanderProcessor()
{
	m_cancelWarm = true;
	if (m_warmThread.joinable())
		m_warmThread.join();
}

juce::File XpanderProcessor::warmCacheFile() const
{
	return lemus::warmFolder("xpander").getChildFile(m_patches.empty() ? xpander::kFactoryFile : xpander::kFactoryPatchesFile);
}

std::vector<uint8_t> XpanderProcessor::keptRam() const
{
	juce::MemoryBlock cached;
	if (!warmCacheFile().loadFileAsData(cached) || cached.getSize() != size_t(kRamSize))
		return {};
	const auto *p = static_cast<const uint8_t *>(cached.getData());
	return {p, p + kRamSize};
}

std::unique_ptr<xpander::Machine> XpanderProcessor::newMachine(const std::vector<uint8_t> *ram, bool live) const
{
	auto m = std::make_unique<xpander::Machine>(m_mainRom.data(), m_voiceRom.data());
	m->prepare(live ? m_rate.load() : 48000); // boot() counts its time at 48 kHz
	if (ram != nullptr && ram->size() == size_t(kRamSize))
		std::copy(ram->begin(), ram->end(), m->main().ram().begin());
	m->main().setMemoryProtect(m_protect.load());
	if (live)
		m->powerOn();
	else {
		xpander::boot(*m);
		m->prepare(m_rate); // here, not on the audio thread
	}
	return m;
}

void XpanderProcessor::startWarmUp()
{
	m_cancelWarm = false;
	m_warming = true;
	m_warmThread = std::thread([this] {
		std::unique_lock<std::mutex> lock(g_warmMutex, std::defer_lock);
		while (!lock.try_lock()) {
			if (m_cancelWarm)
				return;
			std::this_thread::sleep_for(std::chrono::milliseconds(200));
		}
		auto ram = keptRam(); // another instance did it while this one waited
		if (ram.empty()) {
			xpander::Machine m(m_mainRom.data(), m_voiceRom.data());
			m.prepare(48000);
			const auto result = xpander::warmUp(m, m_mainRom.data(), [this] { return m_cancelWarm.load(); }, m_patches);
			if (m_cancelWarm)
				return;
			ram.assign(m.main().ram().begin(), m.main().ram().end());
			if (result.ok) {
				auto f = warmCacheFile();
				f.getParentDirectory().createDirectory();
				f.replaceWithData(ram.data(), ram.size());
			}
		}
		auto next = newMachine(&ram);
		std::unique_ptr<xpander::Machine> old;
		{
			const juce::SpinLock::ScopedLockType l(m_swapLock);
			old = std::move(m_retired); // POWER's, pressed meanwhile: while it is kept the tuned one can't go in
			m_pending = std::move(next);
			++m_warmed;
		}
		m_warming = false;
	});
}

void XpanderProcessor::waitForWarmUp()
{
	if (m_warmThread.joinable())
		m_warmThread.join();
}

bool XpanderProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	for (int b = 1; b < layouts.outputBuses.size(); ++b) {
		const auto &set = layouts.outputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono())
			return false;
	}
	return layouts.inputBuses.isEmpty();
}

void XpanderProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	m_scratch.assign(size_t(std::max(samplesPerBlock, 1)) * 8, 0.0f);
	const juce::SpinLock::ScopedLockType l(m_swapLock);
	if (m_machine)
		m_machine->prepare(sampleRate);
	setLatencySamples(m_machine ? juce::roundToInt(m_machine->latencySamples()) : 0);
}

void XpanderProcessor::setSwitch(int column, int row, bool down)
{
	const juce::SpinLock::ScopedLockType l(m_queueLock);
	m_queue.push_back({PanelEvent::Switch, column, row, down});
}

void XpanderProcessor::turnEncoder(int encoder, int steps)
{
	const juce::SpinLock::ScopedLockType l(m_queueLock);
	m_queue.push_back({PanelEvent::Encoder, encoder, steps, false});
}

void XpanderProcessor::setMemoryProtect(bool on) { m_protect = on; }

void XpanderProcessor::setPowered(bool on)
{
	if (on == m_powered.load())
		return;
	if (on && m_romOk) {
		// The firmware starts again from the battery RAM (built here, swapped in by the audio thread),
		// live, as on the unit: the audio thread runs its start in real time, the displays blank and
		// the output silent for about 1.9 s, then the patch page. Panel input queued while the unit was
		// off is dropped, as a unit that is off takes none; keys still held are down from the reset,
		// for the firmware's power-up combinations (CLEAR: the software reset).
		{
			const juce::SpinLock::ScopedLockType l(m_queueLock);
			auto held = m_held;
			for (const auto &e : m_queue)
				if (e.kind == PanelEvent::Switch) {
					auto &c = held[size_t(e.a & 7)];
					c = uint8_t(e.down ? (c | 1 << e.b) : (c & ~(1 << e.b)));
				}
			m_queue.clear();
			for (int c = 0; c < 8; ++c)
				for (int row = 0; row < 8; ++row)
					if ((held[size_t(c)] >> row) & 1)
						m_queue.push_back({PanelEvent::Switch, c, row, true});
		}
		// Built again if the first start's tuning came in meanwhile: this one has the memory from before it.
		std::unique_ptr<xpander::Machine> next, old;
		for (bool in = false; !in;) {
			int warmed = 0;
			{
				const juce::SpinLock::ScopedLockType l(m_swapLock);
				warmed = m_warmed;
			}
			const auto r = ram();
			next = newMachine(&r, true);
			const juce::SpinLock::ScopedLockType l(m_swapLock);
			in = warmed == m_warmed;
			if (in) {
				old = std::move(m_retired); // freed here, off the audio thread, after the lock
				m_pending = std::move(next);
			}
		}
	}
	m_powered = on;
}

void XpanderProcessor::feedMidi(xpander::Machine &m, const juce::MidiMessageMetadata &event)
{
	// System exclusive not Oberheim's (nor a universal identity request) stays out of the firmware:
	// Logic and GarageBand send an instrument a master fine tuning and a MIDI tuning dump (about 420
	// bytes) at each Play, and at MIDI's 0.32 ms a byte through the UART it held the first notes back
	// about 130 ms (RULES.md; tests/plugin.cpp). The firmware ignores them.
	const auto *d = event.data; // (not getMessage(): one of a SysEx takes memory)
	if (d[0] == 0xf0) {
		const auto *s = d + 1;
		const int n = event.numBytes - 2;
		const bool identity = n == 4 && s[0] == 0x7e && s[2] == 0x06 && s[3] == 0x01;
		if (!identity && (n < 1 || s[0] != 0x10))
			return;
	}
	for (int i = 0; i < event.numBytes; ++i)
		m.main().midiIn(d[i]);
}

void XpanderProcessor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, int sample)
{
	m_midiOut.add(bytes, count, midi, sample);
}

void XpanderProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	// An offline render waits for a first start's tuning rather than starting silent.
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
			m_midiOut.reset(); // a message half sent went with the machine
		}
	}
	if (!m_romOk || !m_machine || !m_powered.load()) {
		buffer.clear();
		midi.clear();
		if (!m_powered.load()) {
			const juce::SpinLock::ScopedTryLockType l(m_displayLock);
			if (l.isLocked()) {
				m_display.vfd = {};
				m_display.led1 = m_display.led2 = 0xff;
			}
		}
		return;
	}
	auto &m = *m_machine;
	m.setVolume(double(m_volume->load()) / 10.0);
	m.main().setMemoryProtect(m_protect.load());
	{
		const juce::SpinLock::ScopedLockType l(m_queueLock);
		for (const auto &e : m_queue) {
			if (e.kind == PanelEvent::Switch) {
				m.main().setSwitch(e.a, e.b, e.down);
				auto &c = m_held[size_t(e.a & 7)];
				c = uint8_t(e.down ? (c | 1 << e.b) : (c & ~(1 << e.b)));
			} else
				m.main().turnEncoder(e.a, e.b);
		}
		m_queue.clear();
	}

	auto mainBus = getBusBuffer(buffer, false, 0);
	float *left = mainBus.getWritePointer(0);
	float *right = mainBus.getNumChannels() > 1 ? mainBus.getWritePointer(1) : nullptr;
	if (m_scratch.size() < size_t(n) * 8)
		m_scratch.assign(size_t(n) * 8, 0.0f);
	float *scratchR = m_scratch.data();
	std::array<float *, xpander::Machine::kVoices> voices{};
	bool anyVoice = false;
	for (int v = 0; v < xpander::Machine::kVoices; ++v) {
		if (v + 1 < getBusCount(false)) {
			auto b = getBusBuffer(buffer, false, v + 1);
			if (b.getNumChannels() > 0) {
				voices[size_t(v)] = b.getWritePointer(0);
				anyVoice = true;
			}
		}
		if (voices[size_t(v)] == nullptr)
			voices[size_t(v)] = m_scratch.data() + size_t(n) * size_t(2 + v);
	}

	int pos = 0;
	auto run = [&](int to) {
		if (to <= pos)
			return;
		float *r = right != nullptr ? right + pos : scratchR + pos;
		std::array<float *, xpander::Machine::kVoices> vo{};
		for (int v = 0; v < xpander::Machine::kVoices; ++v)
			vo[size_t(v)] = voices[size_t(v)] + pos;
		m.process(left + pos, r, to - pos, anyVoice ? vo.data() : nullptr);
		pos = to;
	};
	for (const auto meta : midi) {
		run(juce::jlimit(0, n, meta.samplePosition));
		feedMidi(m, meta);
	}
	run(n);
	m_asleep.store(m.asleep(), std::memory_order_relaxed);
	midi.clear();
	midiOutBytes(m.main().midiOut().data(), m.main().midiOut().size(), midi, juce::jmax(0, n - 1));
	m.main().midiOut().clear();
	if (right == nullptr)
		for (int i = 0; i < n; ++i)
			left[i] = 0.5f * (left[i] + scratchR[i]);
	// the level standard, on what was written: the mix and the voices' own outputs
	const float gain = outputGain();
	juce::FloatVectorOperations::multiply(left, gain, n);
	if (right != nullptr)
		juce::FloatVectorOperations::multiply(right, gain, n);
	if (anyVoice)
		for (float *v : voices)
			juce::FloatVectorOperations::multiply(v, gain, n);

	const juce::SpinLock::ScopedTryLockType l(m_displayLock);
	if (l.isLocked()) {
		m_display.vfd = m.main().display();
		m_display.led1 = m.main().led1();
		m_display.led2 = m.main().led2();
		m_display.switches = m_held;
		m_solvers = m.solverStats();
	}
}

xpander::Solvers XpanderProcessor::solverStats() const
{
	const juce::SpinLock::ScopedLockType l(m_displayLock);
	return m_solvers;
}

XpanderProcessor::Display XpanderProcessor::display() const
{
	const juce::SpinLock::ScopedLockType l(m_displayLock);
	return m_display;
}

std::string XpanderProcessor::displayText(int d) const
{
	if (!m_romOk)
		return {};
	return xpander::displayText(m_mainRom.data(), display().vfd, d);
}

juce::String XpanderProcessor::status() const
{
	if (!m_romOk)
		return "ROMs missing";
	if (m_warming)
		return "TUNING: first start, the unit resets its memory and tunes itself";
	return {};
}

std::vector<uint8_t> XpanderProcessor::ram() const
{
	const juce::SpinLock::ScopedLockType l(m_swapLock);
	if (m_pending)
		return {m_pending->main().ram().begin(), m_pending->main().ram().end()};
	if (!m_machine)
		return {};
	return {m_machine->main().ram().begin(), m_machine->main().ram().end()};
}

void XpanderProcessor::setRam(const std::vector<uint8_t> &ram)
{
	if (!m_romOk)
		return;
	m_cancelWarm = true;
	if (m_warmThread.joinable())
		m_warmThread.join();
	m_warming = false;
	auto next = newMachine(&ram);
	std::unique_ptr<xpander::Machine> old;
	const juce::SpinLock::ScopedLockType l(m_swapLock);
	old = std::move(m_retired);
	m_pending = std::move(next);
}

void XpanderProcessor::startNew()
{
	if (!m_romOk || m_warming)
		return; // (on its way to one already)
	const auto ram = keptRam();
	setRam(ram); // none kept: a blank one until its own first start is through
	if (ram.empty())
		startWarmUp();
}

void XpanderProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", modelVersion(), nullptr);
	state.setProperty("protect", m_protect.load(), nullptr);
	state.setProperty("power", m_powered.load(), nullptr);
	// While the first start runs its memory plays nothing: left out, and the session opens as a new unit.
	const bool warming = m_warming.load();
	const auto r = ram();
	if (!warming && !r.empty())
		state.setProperty("ram", juce::MemoryBlock(r.data(), r.size()).toBase64Encoding(), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void XpanderProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	const std::lock_guard<std::mutex> one(m_loadLock); // two at once would each start a thread
	m_modelVersion = juce::jlimit(1, kModelVersion, int(state.getProperty("model", 1)));
	m_protect = bool(state.getProperty("protect", false));
	m_powered = bool(state.getProperty("power", true));
	juce::MemoryBlock block;
	std::vector<uint8_t> r;
	if (block.fromBase64Encoding(state.getProperty("ram").toString()) && block.getSize() == size_t(kRamSize)) {
		const auto *p = static_cast<const uint8_t *>(block.getData());
		r.assign(p, p + kRamSize);
	}
	state.removeProperty("model", nullptr);
	state.removeProperty("protect", nullptr);
	state.removeProperty("power", nullptr);
	state.removeProperty("ram", nullptr);
	m_params.replaceState(state);
	if (!r.empty() && !xpander::neverStarted(r)) // (older versions saved that memory)
		setRam(r);
	else
		startNew(); // not on the memory of the session before it
}

juce::AudioProcessorEditor *XpanderProcessor::createEditor() { return new XpanderEditor(*this); }
