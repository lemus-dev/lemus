#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "korgm1/core/preload.h"
#include "korgm1/core/romset.h"

#include <mutex>

namespace {
constexpr int kRamSize = 0x10000;

// Korg's dump as a unit's battery RAM: the OS takes it in once (about 0.2 s), then every instance in
// the process has it.
std::vector<uint8_t> factoryRam(const std::vector<uint8_t> &os, const juce::MemoryBlock &dump)
{
	static std::mutex lock;
	static std::vector<uint8_t> keptOs, keptRam;
	static juce::MemoryBlock keptDump;
	const std::lock_guard<std::mutex> l(lock);
	if (keptOs != os || keptDump != dump)
	{
		keptRam = korgm1::factoryRam(os, static_cast<const uint8_t *>(dump.getData()), dump.getSize());
		keptOs = os;
		keptDump = dump;
	}
	return keptRam;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout KorgM1Processor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("volume", 1), "Master Volume", juce::NormalisableRange<float>(0.0f, 10.0f), 8.0f,
	                                                  attrs));
	// the rear's LCD CONTRAST trimmer (how the display looks; set once, not automated). Kept 0-1
	// (saved sessions hold that), its text on the panel's 0-10 scale
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("contrast", 1), "LCD Contrast", juce::NormalisableRange<float>(0.0f, 1.0f), 0.5f,
	                                                  juce::AudioParameterFloatAttributes()
	                                                      .withAutomatable(false)
	                                                      .withStringFromValueFunction([](float v, int) { return juce::String(v * 10.0f, 2); })
	                                                      .withValueFromStringFunction([](const juce::String &t) { return t.getFloatValue() / 10.0f; })));
	return l;
}

KorgM1Processor::KorgM1Processor(const juce::MemoryBlock *osLow, const juce::MemoryBlock *osHigh, const std::vector<const juce::MemoryBlock *> &pcm,
                                 const juce::MemoryBlock *tables, const juce::MemoryBlock *lcdFont, const juce::MemoryBlock *preload,
                                 lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
	                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)
	                     .withOutput("Out 3", juce::AudioChannelSet::mono(), false)
	                     .withOutput("Out 4", juce::AudioChannelSet::mono(), false)),
	  m_params(*this, nullptr, "KORGM1", layout()), m_artwork(std::move(artwork))
{
	m_volume = m_params.getRawParameterValue("volume");
	m_outData.reserve(4);
	m_outSysex.reserve(kMaxSysex);
	m_sent.reserve(4096);
	m_scratch.resize(4096);
	for (auto &s : m_switches)
		s = 0x3f;
	for (auto &a : m_adcSet)
		a = -1;
	bool ok = osLow && osHigh && tables && lcdFont && pcm.size() == 8 && osLow->getSize() == 0x10000 && osHigh->getSize() == 0x10000 &&
	          tables->getSize() == 0x10000 && lcdFont->getSize() == 4096;
	for (const auto *b : pcm)
		ok = ok && b != nullptr && b->getSize() == 0x80000;
	if (!ok)
		return;
	m_os = korgm1::joinOs(static_cast<const uint8_t *>(osLow->getData()), static_cast<const uint8_t *>(osHigh->getData()));
	const uint8_t *chips[8];
	for (size_t c = 0; c < 8; c++)
		chips[c] = static_cast<const uint8_t *>(pcm[c]->getData());
	m_pcm = korgm1::joinPcm(chips);
	const auto *t = static_cast<const uint8_t *>(tables->getData());
	m_tables.assign(t, t + 0x10000);
	const auto *f = static_cast<const uint8_t *>(lcdFont->getData());
	m_lcdFont.assign(f, f + 4096);
	if (preload != nullptr)
		m_factory = factoryRam(m_os, *preload);
	m_machine = newMachine(nullptr);
}

std::unique_ptr<korgm1::Machine> KorgM1Processor::newMachine(const std::vector<uint8_t> *ram, bool live) const
{
	auto m = std::make_unique<korgm1::Machine>(m_os, m_pcm, m_tables);
	m->setModel(m_modelVersion);
	const bool kept = ram != nullptr && ram->size() == size_t(kRamSize);
	if (kept)
		std::copy(ram->begin(), ram->end(), m->board().ram().begin());
	else if (!m_factory.empty())
		std::copy(m_factory.begin(), m_factory.end(), m->board().ram().begin());
	if (live && kept)
	{
		m->board().powerOn();   // the OS's start-up runs as the audio thread calls process()
		m->prepare(m_rate);
		return m;
	}
	m->boot();
	m->prepare(m_rate);
	return m;
}

bool KorgM1Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if ((out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) || !layouts.inputBuses.isEmpty())
		return false;
	for (int b = 1; b < layouts.outputBuses.size(); ++b)
	{
		const auto &set = layouts.outputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;   // a jack is mono: on a stereo bus, the same on both sides
	}
	return true;
}

bool KorgM1Processor::outputOn(int jack) const
{
	const auto *bus = getBus(false, 1 + jack);
	return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

void KorgM1Processor::prepareToPlay(double sampleRate, int maxBlock)
{
	m_rate = sampleRate;
	if (m_scratch.size() < size_t(maxBlock))
		m_scratch.resize(size_t(maxBlock));
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	if (m_machine)
	{
		m_machine->prepare(sampleRate);
		setLatencySamples(juce::roundToInt(m_machine->latencySamples()));
	}
}

void KorgM1Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const int mainChannels = juce::jmin(buffer.getNumChannels(), getBus(false, 0) != nullptr ? getBus(false, 0)->getNumberOfChannels() : 2);
	const juce::SpinLock::ScopedTryLockType l(m_machineLock);
	if (!l.isLocked() || !m_machine || !m_powered.load())
	{
		buffer.clear();
		midi.clear();
		return;
	}
	auto &m = *m_machine;
	m.setVolume(m_volume->load() / 10.0f);
	// the panel: switches, analog inputs, the panel keyboard's notes
	for (size_t r = 0; r < 8; ++r)
		m.board().switches[r] = m_switches[r].load();
	for (size_t c = 0; c < 8; ++c)
		if (const int v = m_adcSet[c].exchange(-1); v >= 0)
			m.board().adc[c] = uint8_t(v);
	{
		const juce::SpinLock::ScopedTryLockType ml(m_uiMidiLock);
		if (ml.isLocked())
		{
			for (const uint8_t b : m_uiMidi)
				m.midiIn(b);
			m_uiMidi.clear();
		}
	}
	float *left = buffer.getWritePointer(0);
	if (mainChannels < 2 && m_scratch.size() < size_t(n))
		m_scratch.resize(size_t(n));   // a block longer than the host announced
	float *right = mainChannels > 1 ? buffer.getWritePointer(1) : m_scratch.data();
	// outputs 3 and 4 when the host has turned their buses on
	float *jack[2] = {nullptr, nullptr};
	int jackCh[2] = {-1, -1};
	for (int j = 0; j < 2; ++j)
		if (outputOn(j))
		{
			jackCh[j] = getChannelIndexInProcessBlockBuffer(false, 1 + j, 0);
			if (jackCh[j] < buffer.getNumChannels())
				jack[j] = buffer.getWritePointer(jackCh[j]);
		}
	int pos = 0;
	m_sent.clear();
	auto collect = [&](int offset) {
		for (const auto &[at, b] : m.takeMidiOut())
			m_sent.push_back({offset + at, b});
	};
	for (const auto meta : midi)
	{
		const int to = juce::jlimit(0, n, meta.samplePosition);
		if (to > pos)
		{
			m.process(left + pos, right + pos, to - pos, jack[0] ? jack[0] + pos : nullptr, jack[1] ? jack[1] + pos : nullptr);
			collect(pos);
			pos = to;
		}
		// system exclusive only if it is Korg's (0x42): Logic and GarageBand send about 420 bytes of
		// tuning at every Play, 134 ms of MIDI IN ahead of the first notes
		const auto *d = meta.data;
		if (meta.numBytes > 1 && d[0] == 0xf0 && d[1] != 0x42)
			continue;
		for (int i = 0; i < meta.numBytes; i++)
			m.midiIn(d[i]);
	}
	if (n > pos)
	{
		m.process(left + pos, right + pos, n - pos, jack[0] ? jack[0] + pos : nullptr, jack[1] ? jack[1] + pos : nullptr);
		collect(pos);
	}
	if (mainChannels == 1)
		for (int i = 0; i < n; i++)
			left[i] = 0.5f * (left[i] + right[i]);
	// a jack on a stereo bus: the same on both sides
	for (int j = 0; j < 2; ++j)
		if (jack[j] != nullptr && getBus(false, 1 + j)->getNumberOfChannels() > 1)
			buffer.copyFrom(jackCh[j] + 1, 0, jack[j], n);
	midi.clear();
	// MIDI OUT: the serial port's bytes as messages (running status, system exclusive, real time)
	for (const auto &[at, b] : m_sent)
		midiOutByte(b, juce::jlimit(0, juce::jmax(0, n - 1), at), midi);

	for (int r = 0; r < 16; ++r)
		m_lampsLit[size_t(r)].fetch_or(m.board().takeLampsLit(r));
	const juce::SpinLock::ScopedTryLockType ll(m_lcdLock);
	if (ll.isLocked())
	{
		const auto &lcd = m.lcd();
		for (size_t i = 0; i < 40; ++i)
		{
			m_panel.lcd[0][i] = lcd.ddram[i];
			m_panel.lcd[1][i] = lcd.ddram[0x40 + i];
		}
		std::copy(std::begin(lcd.cgram), std::end(lcd.cgram), m_panel.cgram.begin());
		for (int r = 0; r < 16; ++r)
			m_panel.lamps[size_t(r)] = m.board().lampRow(r);
		m_panel.adc = m.board().adc;
	}
}

void KorgM1Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	for (size_t i = 0; i < count; ++i)
		midiOutByte(bytes[i], 0, midi);
}

// One MIDI OUT byte, at sample t. A SysEx goes out whole, up to kMaxSysex bytes. A longer one is
// dropped, and so is the rest of it up to its F7, so none of it is read as running status.
void KorgM1Processor::midiOutByte(uint8_t b, int t, juce::MidiBuffer &midi)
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
		if (b >= 0xf4)   // tune request and the undefined ones: no data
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
			m_outStatus = 0;   // system common: no running status
	}
}

KorgM1Processor::PanelState KorgM1Processor::panelState() const
{
	const juce::SpinLock::ScopedLockType l(m_lcdLock);
	if (!m_powered.load())
	{
		PanelState off;
		off.adc = m_panel.adc;
		off.powered = false;
		for (auto &row : off.lcd)
			row.fill(' ');
		return off;
	}
	return m_panel;
}

void KorgM1Processor::setPower(bool on)
{
	if (on == m_powered.load())
		return;
	if (on && !m_os.empty())
	{
		// a power-on: the OS boots with the battery RAM as it was, live, as on the unit: the audio
		// thread runs its start-up in real time (the boot screen, then the Program screen), muted
		// until the first program's effects are in
		const auto r = ram();
		auto next = newMachine(r.size() == 0x10000 ? &r : nullptr, true);
		const juce::SpinLock::ScopedLockType l(m_machineLock);
		m_machine = std::move(next);
	}
	m_powered = on;
}

void KorgM1Processor::setPanelKey(int row, int col, bool down)
{
	auto &r = m_switches[size_t(row & 7)];
	const auto bit = uint8_t(1 << (col % 6));
	uint8_t v = r.load();
	while (!r.compare_exchange_weak(v, down ? uint8_t(v & ~bit) : uint8_t(v | bit)))
	{
	}
}

void KorgM1Processor::setAdc(int ch, uint8_t value)
{
	m_adcSet[size_t(ch & 7)] = value;
	const juce::SpinLock::ScopedLockType l(m_lcdLock);
	m_panel.adc[size_t(ch & 7)] = value;   // the view shows it at once
}

void KorgM1Processor::panelNote(int note, int velocity)
{
	const juce::SpinLock::ScopedLockType l(m_uiMidiLock);
	m_uiMidi.push_back(velocity > 0 ? 0x90 : 0x80);
	m_uiMidi.push_back(uint8_t(note & 0x7f));
	m_uiMidi.push_back(uint8_t(velocity > 0 ? velocity & 0x7f : 64));
}

std::string KorgM1Processor::lcdLine(int line) const
{
	// printable: custom characters as '#' (as Hd44780::text)
	const juce::SpinLock::ScopedLockType l(m_lcdLock);
	std::string s;
	for (const uint8_t c : m_panel.lcd[size_t(line & 1)])
		s += (c >= 0x20 && c < 0x7f) ? char(c) : (c < 8 ? '#' : '?');
	return s;
}

std::vector<uint8_t> KorgM1Processor::ram() const
{
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	if (!m_machine)
		return {};
	return const_cast<korgm1::Machine &>(*m_machine).board().ram();
}

void KorgM1Processor::setRam(const std::vector<uint8_t> &ram)
{
	if (m_os.empty() || ram.size() != size_t(kRamSize))
		return;
	auto next = newMachine(&ram);
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	m_machine = std::move(next);
}

std::vector<uint8_t> KorgM1Processor::boardState() const
{
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	if (!m_machine)
		return {};
	return m_machine->saveState();
}

bool KorgM1Processor::restoreBoard(const std::vector<uint8_t> &state)
{
	if (m_os.empty())
		return false;
	auto m = std::make_unique<korgm1::Machine>(m_os, m_pcm, m_tables);
	m->setModel(m_modelVersion);
	if (!m->restore(state))
		return false;
	m->prepare(m_rate);
	const juce::SpinLock::ScopedLockType l(m_machineLock);
	m_machine = std::move(m);
	return true;
}

void KorgM1Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("modelVersion", modelVersion(), nullptr);   // what it was saved with, not this build's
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

void KorgM1Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (!xml || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = juce::jlimit(1, kModelVersion, int(state.getProperty("modelVersion", 1)));
	m_powered = bool(state.getProperty("power", true));
	state.removeProperty("power", nullptr);
	juce::MemoryOutputStream boardBytes, ramBytes;
	bool restored = false;
	if (juce::Base64::convertFromBase64(boardBytes, state.getProperty("board").toString()) && boardBytes.getDataSize() > 0)
	{
		const auto *p = static_cast<const uint8_t *>(boardBytes.getData());
		restored = restoreBoard(std::vector<uint8_t>(p, p + boardBytes.getDataSize()));
	}
	if (!restored && juce::Base64::convertFromBase64(ramBytes, state.getProperty("ram").toString()) && ramBytes.getDataSize() == size_t(kRamSize))
	{
		const auto *p = static_cast<const uint8_t *>(ramBytes.getData());
		setRam(std::vector<uint8_t>(p, p + kRamSize));
		restored = true;
	}
	if (!restored)
	{
		// nothing of a unit in it: the one that's there, with the session's sound
		const juce::SpinLock::ScopedLockType l(m_machineLock);
		if (m_machine)
			m_machine->setModel(m_modelVersion);
	}
	state.removeProperty("board", nullptr);
	state.removeProperty("ram", nullptr);
	m_params.replaceState(state);
}

juce::AudioProcessorEditor *KorgM1Processor::createEditor()
{
	return new KorgM1Editor(*this);
}
