#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cstdlib>
#include <map>
#include <mutex>

namespace {
constexpr size_t kRamSize = 0x10000;
constexpr size_t kWaveSize = 0x80000;

// the hiss's seed: each instance its own, unless a tool fixes it (PROTEUS_SEED) so renders repeat
uint32_t hissSeed()
{
	if (const char *e = std::getenv("PROTEUS_SEED"))
		return uint32_t(std::strtoul(e, nullptr, 10));
	return uint32_t(juce::Random::getSystemRandom().nextInt()) | 1u;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout ProteusProcessor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	// the front's VOLUME: the pot times the 74HCT221's pulse that the MFP's timer B measures; the
	// firmware sets the level from the count (SCH 5). Unmarked on the panel: 0-10 here, fully
	// clockwise by default.
	const auto attrs = juce::AudioParameterFloatAttributes()
	                       .withStringFromValueFunction([](float v, int) { return juce::String(v, 2); })
	                       .withValueFromStringFunction([](const juce::String &t) { return t.getFloatValue(); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("volume", 1), "Volume", juce::NormalisableRange<float>(0.0f, 10.0f), 10.0f, attrs));
	return l;
}

ProteusProcessor::ProteusProcessor(const juce::MemoryBlock *low, const juce::MemoryBlock *high, const juce::MemoryBlock *const waves[8],
                                   const juce::MemoryBlock *font, lemus::Artwork artwork, const juce::MemoryBlock *userBank)
	: AudioProcessor(BusesProperties()
	                     .withOutput("Main", juce::AudioChannelSet::stereo(), true)
	                     .withOutput("Sub 1", juce::AudioChannelSet::stereo(), false)
	                     .withOutput("Sub 2", juce::AudioChannelSet::stereo(), false)),
	  m_params(*this, nullptr, "PROTEUS", layout()), m_artwork(std::move(artwork))
{
	m_volume = m_params.getRawParameterValue("volume");
	for (auto &s : m_scratch)
		s.resize(8192);
	m_sent.reserve(65536);
	m_outData.reserve(4);
	m_outSysex.reserve(kMaxSysex);
	auto take = [](const juce::MemoryBlock *b, size_t size, std::vector<uint8_t> &out) {
		if (b == nullptr || b->getSize() != size)
			return false;
		const auto *p = static_cast<const uint8_t *>(b->getData());
		out.assign(p, p + size);
		return true;
	};
	bool ok = take(low, 0x10000, m_low) && take(high, 0x10000, m_high) && take(font, 4096, m_font);
	for (int i = 0; i < 8 && ok; i++)
		ok = take(waves[i], kWaveSize, m_waves[size_t(i)]);
	if (!ok)
		return;
	if (userBank != nullptr && proteus::Machine::isUserBank(static_cast<const uint8_t *>(userBank->getData()), userBank->getSize()))
	{
		const auto *p = static_cast<const uint8_t *>(userBank->getData());
		m_userBank.assign(p, p + userBank->getSize());
	}
	m_machine = newMachine(nullptr);
}

std::vector<uint8_t> ProteusProcessor::factoryRam() const
{
	// the factory's way: the firmware's Initialize, then the bank sent in by MIDI (about 25 s of the
	// unit's time, so once per process for each program and bank)
	static std::mutex lock;
	static std::map<std::vector<uint8_t>, std::vector<uint8_t>> made;
	std::vector<uint8_t> key(m_low);
	key.insert(key.end(), m_high.begin(), m_high.end());
	key.insert(key.end(), m_userBank.begin(), m_userBank.end());
	const std::lock_guard<std::mutex> g(lock);
	if (const auto it = made.find(key); it != made.end())
		return it->second;
	const uint8_t *w[8];
	for (int i = 0; i < 8; i++)
		w[i] = m_waves[size_t(i)].data();
	proteus::Machine m(m_low.data(), m_high.data(), w, m_font.data());
	m.setSeed(hissSeed());
	m.boot(true);
	m.loadUserBank(m_userBank.data(), m_userBank.size());
	const auto &r = m.board().ram;
	return made.emplace(std::move(key), std::vector<uint8_t>(r.begin(), r.end())).first->second;
}

std::unique_ptr<proteus::Machine> ProteusProcessor::newMachine(const std::vector<uint8_t> *ram, bool warm) const
{
	const uint8_t *w[8];
	for (int i = 0; i < 8; i++)
		w[i] = m_waves[size_t(i)].data();
	auto m = std::make_unique<proteus::Machine>(m_low.data(), m_high.data(), w, m_font.data());
	m->setSeed(hissSeed());
	// a new instance with the factory user bank: the RAM the factory shipped, booted from
	std::vector<uint8_t> factory;
	if ((ram == nullptr || ram->size() != kRamSize) && !m_userBank.empty())
	{
		factory = factoryRam();
		ram = &factory;
	}
	if (ram != nullptr && ram->size() == kRamSize)
		std::copy(ram->begin(), ram->end(), m->board().ram.begin());
	// the keys held at power-on, and VOLUME, as the panel has them
	const uint8_t keys = m_keys.load();
	for (int k = 0; k < 4; k++)
		m->board().setKey(proteus::Board::Key(k), (keys >> k) & 1);
	m->board().setVolume(m_volume ? m_volume->load() / 10.0 : 1.0);
	m->boot(warm);
	m->prepare(m_rate);
	return m;
}

bool ProteusProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if ((out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) || !layouts.inputBuses.isEmpty())
		return false;
	for (int b = 1; b < layouts.outputBuses.size(); ++b)
	{
		const auto &set = layouts.outputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;
	}
	return true;
}

void ProteusProcessor::prepareToPlay(double sampleRate, int maxBlock)
{
	m_rate = sampleRate;
	for (auto &s : m_scratch)
		if (s.size() < size_t(maxBlock))
			s.resize(size_t(maxBlock));
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	if (m_machine)
	{
		m_machine->prepare(sampleRate);
		setLatencySamples(juce::roundToInt(m_machine->latencySamples()));
	}
}

void ProteusProcessor::applyPanel(proteus::Machine &m)
{
	const uint8_t keys = m_keys.load();
	for (int k = 0; k < 4; k++)
		m.board().setKey(proteus::Board::Key(k), (keys >> k) & 1);
	if (const int d = m_knob.exchange(0); d != 0)
		m.board().turnKnob(d);
	m.board().setVolume(m_volume->load() / 10.0);
}

void ProteusProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const juce::SpinLock::ScopedTryLockType l(m_machineLock);
	if (!l.isLocked() || !m_machine || !m_powered.load() || n > int(m_scratch[0].size()))
	{
		buffer.clear();
		midi.clear();
		return;
	}
	auto &m = *m_machine;
	applyPanel(m);
	// MAIN: left and right; on a mono bus the MONO/RIGHT jack with STEREO/LEFT empty: J6's
	// tip-normal contact sends the left output through IC5 and R83 into the right summer (SCH 3),
	// left and right at unity
	float *mainL = buffer.getWritePointer(0);
	const bool mainStereo = getBus(false, 0) != nullptr && getBus(false, 0)->getNumberOfChannels() > 1 && buffer.getNumChannels() > 1;
	float *mainR = mainStereo ? buffer.getWritePointer(1) : m_scratch[1].data();
	float *subs[4] = {nullptr, nullptr, nullptr, nullptr};
	bool anySub = false;
	for (int j = 0; j < 2; ++j)
		if (auto *bus = getBus(false, 1 + j); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
			for (int c = 0; c < bus->getNumberOfChannels() && c < 2; ++c)
			{
				const int ch = getChannelIndexInProcessBlockBuffer(false, 1 + j, c);
				if (ch < buffer.getNumChannels())
				{
					subs[2 * j + c] = buffer.getWritePointer(ch);
					anySub = true;
				}
			}
	int pos = 0;
	m_sent.clear();
	auto run = [&](int to) {
		float *outs[4];
		for (int j = 0; j < 4; ++j)
			outs[j] = subs[j] ? subs[j] + pos : nullptr;
		m.process(mainL + pos, mainR + pos, to - pos, anySub ? outs : nullptr);
		for (const auto &[at, b] : m.takeMidiOut())
			m_sent.push_back({pos + at, b});
		pos = to;
	};
	for (const auto meta : midi)
	{
		const int to = juce::jlimit(0, n, meta.samplePosition);
		if (to > pos)
			run(to);
		// system exclusive only if it is E-mu's (0x18): Logic and GarageBand send about 420 bytes
		// of tuning at every Play, which would hold up the notes behind it (RULES.md)
		const auto *d = meta.data;
		if (meta.numBytes > 1 && d[0] == 0xf0 && d[1] != 0x18)
			continue;
		for (int i = 0; i < meta.numBytes; i++)
			m.midiIn(d[i]);
	}
	if (n > pos)
		run(n);
	if (!mainStereo)
		juce::FloatVectorOperations::add(mainL, m_scratch[1].data(), n);
	// a mono sub bus: its left side; every other channel the buses don't use, silence
	for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
	{
		bool used = ch == 0 || (mainStereo && ch == 1);
		for (int j = 0; j < 4 && !used; ++j)
			used = subs[j] == buffer.getReadPointer(ch);
		if (!used)
			buffer.clear(ch, 0, n);
	}
	midi.clear();
	// MIDI OUT: the serial port's bytes as messages (running status, system exclusive, real time)
	for (const auto &[at, b] : m_sent)
		midiOutByte(b, juce::jlimit(0, juce::jmax(0, n - 1), at), midi);

	const juce::SpinLock::ScopedTryLockType pl(m_panelLock);
	if (pl.isLocked())
	{
		const auto &lcd = m.board().lcd();
		lcd.render(m_panel.lcd);
		m_panel.lcdOn = lcd.displayOn();
		m_panel.leds = m.board().leds();
		m_panel.viewingAngle = m.board().viewingAngle();
		m_ledsLit.fetch_or(m.board().takeLedsLit());
	}
}

void ProteusProcessor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	for (size_t i = 0; i < count; ++i)
		midiOutByte(bytes[i], 0, midi);
}

// One MIDI OUT byte, at sample t. A SysEx goes out whole, up to kMaxSysex bytes. A longer one is
// dropped, and so is the rest of it up to its F7, so none of it is read as running status.
void ProteusProcessor::midiOutByte(uint8_t b, int t, juce::MidiBuffer &midi)
{
	if (b >= 0xf8)
	{
		midi.addEvent(juce::MidiMessage(b), t);
		return;
	}
	if (m_outSkip) // the rest of a SysEx too long to send
	{
		m_outSkip = b != 0xf7;
		return;
	}
	if (b == 0xf0 || !m_outSysex.empty())
	{
		if (m_outSysex.size() == kMaxSysex) // too long: dropped up to its F7
		{
			m_outSysex.clear();
			m_outSkip = b != 0xf7;
			return;
		}
		m_outSysex.push_back(b);
		if (b == 0xf7)
		{
			midi.addEvent(m_outSysex.data(), int(m_outSysex.size()), t);
			m_outSysex.clear();
		}
		return;
	}
	if (b & 0x80)
	{
		m_outStatus = b;
		m_outData.clear();
		if (b >= 0xf4)
			midi.addEvent(juce::MidiMessage(b), t);
		return;
	}
	if (m_outStatus == 0)
		return;
	m_outData.push_back(b);
	const int need = juce::MidiMessage::getMessageLengthFromFirstByte(m_outStatus) - 1;
	if (int(m_outData.size()) >= need)
	{
		uint8_t msg[3] = {m_outStatus, need > 0 ? m_outData[0] : uint8_t(0), need > 1 ? m_outData[1] : uint8_t(0)};
		midi.addEvent(msg, need + 1, t);
		m_outData.clear();
		if (m_outStatus >= 0xf0)
			m_outStatus = 0;
	}
}

ProteusProcessor::PanelState ProteusProcessor::panelState() const
{
	const juce::SpinLock::ScopedLockType l(m_panelLock);
	PanelState s = m_panel;
	s.powered = m_powered.load();
	if (!s.powered)
	{
		s.lcdOn = false;
		s.leds = 0;
	}
	return s;
}

void ProteusProcessor::setPanelKey(int key, bool down)
{
	const auto mask = uint8_t(1 << (key & 3));
	uint8_t v = m_keys.load();
	while (!m_keys.compare_exchange_weak(v, down ? uint8_t(v | mask) : uint8_t(v & ~mask)))
	{
	}
}

void ProteusProcessor::setPower(bool on)
{
	if (on == m_powered.load())
		return;
	if (on && !m_low.empty())
	{
		const auto r = ram();
		// POWER boots as the unit does: the LCD blank through the firmware's tests, then its banner,
		// in real time (a plugin load is warm instead)
		auto next = newMachine(r.size() == kRamSize ? &r : nullptr, false);
		const juce::SpinLock::ScopedLockType l(m_machineLock);
		m_machine = std::move(next);
	}
	m_powered = on;
}

std::vector<uint8_t> ProteusProcessor::ram() const
{
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	if (!m_machine)
		return {};
	const auto &d = m_machine->board().ram;
	return std::vector<uint8_t>(d.begin(), d.end());
}

void ProteusProcessor::setRam(const std::vector<uint8_t> &ram)
{
	if (m_low.empty() || ram.size() != kRamSize)
		return;
	auto next = newMachine(&ram);
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	m_machine = std::move(next);
}

std::vector<uint8_t> ProteusProcessor::boardState() const
{
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	if (!m_machine)
		return {};
	return m_machine->saveState();
}

bool ProteusProcessor::restoreBoard(const std::vector<uint8_t> &state)
{
	if (m_low.empty())
		return false;
	const uint8_t *w[8];
	for (int i = 0; i < 8; i++)
		w[i] = m_waves[size_t(i)].data();
	auto m = std::make_unique<proteus::Machine>(m_low.data(), m_high.data(), w, m_font.data());
	m->setSeed(hissSeed());
	if (!m->restore(state))
		return false;
	m->prepare(m_rate);
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	m_machine = std::move(m);
	return true;
}

void ProteusProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("modelVersion", kModelVersion, nullptr);
	state.setProperty("power", m_powered.load(), nullptr);
	// the whole board (a load carries on where the unit was), and the battery RAM on its own (a
	// state from another version of the board boots from that)
	const auto b = boardState();
	if (!b.empty())
		state.setProperty("board", juce::Base64::toBase64(b.data(), b.size()), nullptr);
	const auto r = ram();
	if (!r.empty())
		state.setProperty("ram", juce::Base64::toBase64(r.data(), r.size()), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void ProteusProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (!xml || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("modelVersion", kModelVersion);
	m_powered = bool(state.getProperty("power", true));
	state.removeProperty("power", nullptr);
	juce::MemoryOutputStream boardBytes, ramBytes;
	bool restored = false;
	if (juce::Base64::convertFromBase64(boardBytes, state.getProperty("board").toString()) && boardBytes.getDataSize() > 0)
	{
		const auto *p = static_cast<const uint8_t *>(boardBytes.getData());
		restored = restoreBoard(std::vector<uint8_t>(p, p + boardBytes.getDataSize()));
	}
	if (!restored && juce::Base64::convertFromBase64(ramBytes, state.getProperty("ram").toString()) && ramBytes.getDataSize() == kRamSize)
	{
		const auto *p = static_cast<const uint8_t *>(ramBytes.getData());
		setRam(std::vector<uint8_t>(p, p + kRamSize));
	}
	state.removeProperty("board", nullptr);
	state.removeProperty("ram", nullptr);
	m_params.replaceState(state);
}

juce::String ProteusProcessor::lcdLine(int line) const
{
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	if (!m_machine)
		return {};
	char t[17];
	m_machine->board().lcd().text(line, t);
	return juce::String(t);
}

juce::AudioProcessorEditor *ProteusProcessor::createEditor()
{
	return new ProteusEditor(*this);
}
