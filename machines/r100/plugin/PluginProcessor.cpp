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
	m_midiOut.reserve(kMaxSysex + 8192); // the longest SysEx and a block's bytes after it
	m_sent.reserve(8192);
	m_queue.reserve(256);
	applyControls();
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
	m_lastTick = kNoTick;
	m_wasPlaying = false;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		std::vector<uint8_t> probe;
		m_machine->saveState(probe);
		m_stateCopy.reserve(probe.size() + 1024); // the queued MIDI bytes ride along
	}
	setLatencySamples(juce::roundToInt(m_machine->latencySamples()));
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
void R100Processor::midiIn(const juce::MidiMessage &m)
{
	if (!m_machine->powered() || m.isMetaEvent())
		return;
	const auto *d = m.getRawData();
	const int n = m.getRawDataSize();
	if (m.isSysEx() && !(n > 2 && d[1] == 0x40))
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
	if (m_powerChange.exchange(false)) {
		if (m_powered)
			m_machine->powerOn();
		else
			m_machine->powerOff();
	}
	applyKit(); // before a session's state, whose sounds then play on
	if (m_haveState) {
		const juce::SpinLock::ScopedTryLockType lock(m_stateLock);
		if (lock.isLocked()) {
			// the whole unit, or (a state of another build) its memory alone, powered on
			if (m_pendingState.empty() || !m_machine->loadState(m_pendingState))
				m_machine->loadRam(m_pendingRam);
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
	constexpr int kAfterMain = r100::Machine::kOutputs - 2; // OUTPUTS 1-8, METRONOME
	std::array<bool, kAfterMain> indOn{};
	for (int k = 0; k < kAfterMain; ++k)
		indOn[size_t(k)] = outputOn(k + 1);
	float *outs[r100::Machine::kOutputs];
	outs[0] = m_bufs[0].data();
	outs[1] = m_bufs[1].data();
	for (int k = 0; k < kAfterMain; ++k)
		outs[2 + k] = indOn[size_t(k)] ? m_bufs[size_t(2 + k)].data() : nullptr;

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
		float *o[r100::Machine::kOutputs];
		for (int k = 0; k < r100::Machine::kOutputs; ++k)
			o[k] = outs[k] != nullptr ? outs[k] + from : nullptr;
		m_machine->render(o, to - from);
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
	if (playing && !m_wasPlaying) {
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
	}
}

// MIDI out as the UART sends it: whole messages this block, a message still being sent kept for
// the next one (with the last status, for running status)
void R100Processor::takeMidiOut(juce::MidiBuffer &midi)
{
	m_sent.clear();
	m_machine->board().takeMidiOut(m_sent);
	midiOutBytes(m_sent.data(), m_sent.size(), midi);
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it. A longer one is dropped, and so is the rest of it up to its F7, so none of it is read as
// running status.
void R100Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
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
	std::vector<uint8_t> unit;
	{
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		unit = m_haveState ? m_pendingState : m_stateCopy;
	}
	if (unit.empty())
		m_machine->saveState(unit); // no audio has run yet: the machine is ours
	state.setProperty("unit", juce::var(juce::MemoryBlock(unit.data(), unit.size())), nullptr);
	// the SRAM alone too: what a build whose state differs keeps (patterns, songs, settings)
	state.setProperty("ram", juce::var(juce::MemoryBlock(m_machine->board().ram().data(), r100::kRamSize)), nullptr);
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
	m_params.replaceState(state);
	if (standaloneApp()) // the app has no transport for SYNC to follow: a state from a DAW loads with it off
		if (auto *sync = m_params.getParameter(kSyncId))
			sync->setValueNotifyingHost(0.0f);
	if (romLoaded() && (!unit.empty() || ram.size() == r100::kRamSize)) {
		// a state this build can't take falls back to the SRAM alone (processBlock)
		const juce::SpinLock::ScopedLockType lock(m_stateLock);
		m_pendingState = std::move(unit);
		m_pendingRam = std::move(ram);
		m_stateCopy = m_pendingState;
		m_haveState = true;
	}
	setPowered(powered);
}
