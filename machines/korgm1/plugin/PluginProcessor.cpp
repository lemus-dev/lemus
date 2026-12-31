#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "korgm1/core/preload.h"
#include "korgm1/core/romset.h"

#include <mutex>

namespace {
constexpr int kRamSize = 0x10000;

// The OS's sequencer in the battery RAM (Rev 19; docs/improvements.md, "SYNC")
constexpr size_t kClockLive = 0x1446, kClockSet = 0x3926; // GLOBAL's Clock Source, as it runs and as the page shows it: bit 1 EXT
constexpr size_t kSequencer = 0x3a44;                     // 1: it plays
constexpr size_t kSongFound = 0x43d3;                     // bit 4: the song's place is found
constexpr uint8_t kExt = 0x02, kFound = 0x10;
// From a Song Position and a Continue the OS takes 28 ms and more until it can play, and a step sounds 5 ms after its clock.
constexpr double kFindSeconds = 0.050, kStepLagSeconds = 0.005, kSyncLatencySeconds = kFindSeconds + kStepLagSeconds;
constexpr double kSettleSeconds = 0.2; // after a key or VALUE, before the song is told its place
constexpr double kStartUpSeconds = 3.0; // the OS's, from POWER on to its Program screen (2.4 s) and a little more
double patternLatency(double rate) { return korgm1::SongPlayer::late(rate) + kStepLagSeconds * rate; } // SYNC: PATTERN's, in samples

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
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kSyncId, 1), "Sync to Host", false));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kPatternsId, 1), "Notes Play Patterns", false,
	                                                 juce::AudioParameterBoolAttributes().withAutomatable(false)));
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
	m_sync = m_params.getRawParameterValue(kSyncId);
	m_patterns = m_params.getRawParameterValue(kPatternsId);
	m_held.prepare();
	m_due.ensureSize(1 << 20); // more than m_held holds: nothing in processBlock takes memory
	startTimerHz(10);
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
		m_ownLatency = m_machine->latencySamples();
	}
	// The clock goes as late as the OS takes to find a place, so a start comes in time: it reads the song from its top, and
	// a loop in the fullest of Korg's songs takes 45 ms (docs/improvements.md). A place it finds later plays a clock late
	// until the next start. It also drops clocks closer than 6 ms.
	lemus::MidiClock::Times times;
	times.lead = times.leadLeast = times.delay = kFindSeconds;
	times.gap = 0.012;
	times.hold = 0.030; // (stopped 12 to 20 ms after a start, while it still looks for the place, it plays the next start from steps off)
	times.clockGap = 0.006;
	times.ahead = true;
	m_clock.prepare(sampleRate, times);
	m_notes.prepare(sampleRate, korgm1::SongPlayer::late(sampleRate));
	m_player.prepare(sampleRate);
	if (m_byNotes) // what a note played is over
		m_player.ready(!m_leaving, int(m_startUp * m_rate));
	timerCallback();
}

void KorgM1Processor::timerCallback()
{
	setLatencySamples(juce::roundToInt(m_ownLatency.load() + (patterns() ? patternLatency(m_rate) : synced() ? kSyncLatencySeconds * m_rate : 0.0)));
}

// Another unit, switched on or loaded: nothing plays from a note.
void KorgM1Processor::songsFresh()
{
	m_notes.reset();
	m_player.reset();
	m_sounding.reset();
	m_byNotes = m_leaving = false; // (this block starts it, with SYNC on PATTERN)
}

// SYNC set to PATTERN, or from it: once a block. Either way what plays is stopped first.
void KorgM1Processor::songsOnOff()
{
	const bool on = patterns();
	if (on ? !m_byNotes || m_leaving : m_byNotes && !m_leaving)
	{
		m_notes.reset();
		m_player.ready(on, int(m_startUp * m_rate));
		m_byNotes = true;
		m_leaving = !on;
	}
	else if (m_leaving && m_player.idle())
		m_byNotes = m_leaving = false;
}

// Before each sample while m_byNotes: what the notes ask for.
void KorgM1Processor::playSongs(int at)
{
	using Do = lemus::PatternNotes::Do;
	const auto what = m_notes.next(at);
	if (what == Do::Stop)
		m_player.stop(m_notes.place());
	else if (what != Do::Nothing)
	{
		m_player.play(m_notes.pattern());
		m_notes.starts();
	}
	auto &m = *m_machine;
	m_player.drive(m.board(), m_users, m_notes.place(), m.midiInIdle(), [&m](uint8_t b) { m.midiIn(b); });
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
	auto &ram = m.board().ram();
	const auto onMidi = [&] { return (ram[kClockLive] & ram[kClockSet] & kExt) != 0; };
	const auto running = [&] { return ram[kSequencer] == 1; };
	if (std::exchange(m_newUnit, false))
	{
		songsFresh();
		m_held.clear();
		m_lastDue = 0;
		m_told = false;
		m_clock.restart(running() && onMidi()); // (saved playing from the DAW: it stops, and the DAW starts it)
		if (m_savedSync)
		{
			m_syncWas = *m_savedSync; // as saved: with SYNC off there too the session's own Clock Source stays
			m_ownClock = false;
			m_savedSync.reset();
		}
	}
	songsOnOff();
	m_startUp = std::max(0.0, m_startUp - n / m_rate);
	const bool hand = m_byNotes, byNotes = hand && !m_leaving; // the unit is m_player's; the notes are
	// SYNC sets the unit's own Clock Source once its sequencer has stopped: HOST to EXT, OFF back to INT. (The OS sets it
	// to INT itself as it starts up.)
	const bool sync = synced() && !hand;
	if (sync != std::exchange(m_syncWas, sync))
		m_ownClock = !sync;
	if (hand) // (m_player sets it)
		m_ownClock = false;
	else if ((sync ? !onMidi() : m_ownClock) && !running())
	{
		for (const size_t at : {kClockLive, kClockSet})
			ram[at] = uint8_t(sync ? ram[at] | kExt : ram[at] & ~kExt);
		m_ownClock = false;
	}
	// the panel: switches, analog inputs, the panel keyboard's notes
	for (size_t r = 0; r < 8; ++r)
		if (const uint8_t now = m_users[r] = m_switches[r].load(); !hand && now != m.board().switches[r])
		{
			m.board().switches[r] = now;
			m_told = false;
			m_settled = 0;
		}
	for (size_t c = 0; c < 8; ++c)
		if (const int v = m_adcSet[c].exchange(-1); v >= 0)
		{
			m.board().adc[c] = uint8_t(v);
			m_told = false; // (VALUE picks a song too)
			m_settled = 0;
		}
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
	auto key = midi.cbegin(); // the notes that play songs
	const auto keysTo = [&](int at) {
		for (; key != midi.cend() && juce::jmin((*key).samplePosition, n - 1) <= at; ++key)
		{
			const auto *d = (*key).data; // (not getMessage(): one of a SysEx takes memory)
			const int kind = (*key).numBytes > 2 ? d[0] & 0xf0 : 0;
			if (kind == 0x90 && d[2] > 0)
			{
				if (m_startUp <= 0) // (else its OS hears none yet)
					m_notes.on(d[1]);
			}
			else if (kind == 0x90 || kind == 0x80)
				m_notes.off(d[1]);
			else if (kind == 0xb0 && (d[1] == 120 || d[1] == 123))
				m_notes.allOff();
		}
	};
	if (hand)
		m_notes.block(getPlayHead(), n, isNonRealtime(), korgm1::SongPlayer::bpm(m.board()));
	const auto runTo = [&](int to) {
		while (pos < to)
		{
			const int len = hand ? 1 : to - pos; // (m_player's a sample at a time)
			if (byNotes)
				keysTo(pos);
			if (hand)
				playSongs(pos);
			m.process(left + pos, right + pos, len, jack[0] ? jack[0] + pos : nullptr, jack[1] ? jack[1] + pos : nullptr);
			collect(pos);
			pos += len;
		}
	};
	// the host's MIDI, with SYNC as late as the sequencer
	const int hold = byNotes ? juce::roundToInt(patternLatency(m_rate)) : sync ? juce::roundToInt(kSyncLatencySeconds * m_rate) : 0;
	for (const auto meta : midi)
	{
		// system exclusive only if it is Korg's (0x42): Logic and GarageBand send about 420 bytes of
		// tuning at every Play, 134 ms of MIDI IN ahead of the first notes
		const auto *d = meta.data;
		if (meta.numBytes > 1 && d[0] == 0xf0 && d[1] != 0x42)
			continue;
		if ((sync || byNotes) && (d[0] == 0xf8 || d[0] == 0xfa || d[0] == 0xfb || d[0] == 0xfc || d[0] == 0xf2 || (byNotes && d[0] == 0xf3)))
			continue; // (one clock is enough)
		if (const int kind = meta.numBytes > 2 ? d[0] & 0xf0 : 0; kind == 0x80 || kind == 0x90)
		{
			const auto note = size_t(d[0] & 15) * 128 + size_t(d[1] & 127);
			const bool on = kind == 0x90 && d[2] > 0;
			if (byNotes && (on || !m_sounding[note]))
				continue; // (it plays a song)
			m_sounding[note] = on;
		}
		else if (byNotes && kind == 0xb0 && (d[1] == 120 || d[1] == 123) && m_sounding.none())
			continue;
		m_lastDue = std::max(m_lastDue, m_samples + juce::jlimit(0, n, meta.samplePosition) + hold);
		m_held.push(m_lastDue, d, meta.numBytes);
	}
	m_due.clear();
	while (!m_held.empty() && m_held.due() < m_samples + n)
		m_held.pop(m_due, int(std::max<int64_t>(0, m_held.due() - m_samples)));
	m_samples += n;
	// The first start of a song that was picked since takes the OS 100 ms, unless it was told a place before.
	if (sync && onMidi() && !running() && !m_told && (m_settled += n) >= int(kSettleSeconds * m_rate))
	{
		m_told = true;
		if ((ram[kSongFound] & kFound) == 0)
			for (const int b : {0xf2, 0, 0})
				m.midiIn(uint8_t(b));
	}
	// in time order: the host's MIDI and the transport's, rendering up to each. A start is always a Song Position and a
	// Continue: from the top a Start takes the OS 100 ms, these 28 at the least.
	m_clock.block(getPlayHead(), n, sync && onMidi(), isNonRealtime());
	for (auto it = m_due.cbegin();;)
	{
		using Sync = lemus::MidiClock::Event;
		const auto e = m_clock.next(pos, true);
		if (it != m_due.cend() && (*it).samplePosition <= (e ? e.at : n))
		{
			const auto meta = *it;
			++it;
			runTo(meta.samplePosition);
			for (int i = 0; i < meta.numBytes; i++)
				m.midiIn(meta.data[i]);
			if (meta.data[0] == 0xf3) // a song picked
				m_told = false, m_settled = 0;
			continue;
		}
		if (!e)
			break;
		runTo(e.at);
		if (e.what == Sync::Start) {
			const int to = int(std::min<int64_t>(e.sixteenth, 0x3fff)); // (Song Position ends at bar 1024, long past any song's end)
			for (const int b : {0xf2, to & 0x7f, to >> 7, 0xfb})
				m.midiIn(uint8_t(b));
		} else
			m.midiIn(e.what == Sync::Stop ? 0xfc : 0xf8);
		m_clock.sent(e, pos);
	}
	runTo(n);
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
		m_midiOut.add(b, midi, juce::jlimit(0, juce::jmax(0, n - 1), at));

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
		m_panel.song = hand ? m_player.song(m.board()) : -1;
		m_panel.bpm = m_notes.bpm();
	}
}

void KorgM1Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
{
	m_midiOut.add(bytes, count, midi);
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
		m_newUnit = true;
		m_startUp = kStartUpSeconds;
		m_midiOut.reset(); // a message half sent went with the power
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
	m_newUnit = true;
	m_startUp = 0;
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
	m_newUnit = true;
	m_startUp = 0;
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
	juce::MemoryOutputStream boardBytes, ramBytes;
	const auto board = state.getProperty("board").toString(), battery = state.getProperty("ram").toString();
	for (const char *own : {"power", "board", "ram"})
		state.removeProperty(own, nullptr);
	const auto savedSync = state.getChildWithProperty("id", kSyncId);
	const bool wasSynced = double(savedSync.getProperty("value", 0.0)) >= 0.5;
	if (!state.getChildWithProperty("id", kPatternsId).isValid()) // from before SYNC: PATTERN
	{
		juce::ValueTree off("PARAM");
		off.setProperty("id", kPatternsId, nullptr);
		off.setProperty("value", 0, nullptr);
		state.appendChild(off, nullptr);
	}
	m_params.replaceState(state);
	if (!savedSync.isValid() || standaloneApp()) // saved before it had SYNC; and the app has no transport to follow
		m_params.getParameter(kSyncId)->setValueNotifyingHost(0.0f);
	timerCallback(); // (its latency, before the host asks for it)
	{
		const juce::SpinLock::ScopedLockType l(m_machineLock);
		m_savedSync = wasSynced;
	}
	bool restored = false;
	if (juce::Base64::convertFromBase64(boardBytes, board) && boardBytes.getDataSize() > 0)
	{
		const auto *p = static_cast<const uint8_t *>(boardBytes.getData());
		restored = restoreBoard(std::vector<uint8_t>(p, p + boardBytes.getDataSize()));
	}
	if (!restored && juce::Base64::convertFromBase64(ramBytes, battery) && ramBytes.getDataSize() == size_t(kRamSize))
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
}

juce::AudioProcessorEditor *KorgM1Processor::createEditor()
{
	return new KorgM1Editor(*this);
}
