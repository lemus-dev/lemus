#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace {
// The other outputs, in the driver's order (sp12.cpp): CNL OUT 1-8, then METR OUT.
constexpr int kJacks = SP12Processor::kOutputJacks;
const char *const kJackNames[kJacks] = {"Out 1", "Out 2", "Out 3", "Out 4", "Out 5", "Out 6", "Out 7", "Out 8", "Metronome"};

std::vector<uint8_t> bytesOf(const juce::MemoryBlock *b)
{
	if (b == nullptr)
		return {};
	const auto *p = static_cast<const uint8_t *>(b->getData());
	return std::vector<uint8_t>(p, p + b->getSize());
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout SP12Processor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	const auto pct = juce::AudioParameterFloatAttributes()
	                         .withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v * 100)) + "%"; })
	                         .withValueFromStringFunction([](const juce::String &t) { return juce::jlimit(0.0f, 1.0f, t.getFloatValue() / 100.0f); });
	// The sliders' travel 0-1, as the ADC reads it (bottom 0 V, top 5 V).
	for (int n = 0; n < 8; ++n)
		l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(sliderId(n), 1), "Slider " + juce::String(n + 1),
		                                                  juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f, pct));
	// The pots' rotation 0-10 as the 0-1 of a knob, shown to two decimals (and typed in as 0-10).
	const auto rot = juce::AudioParameterFloatAttributes()
	                         .withStringFromValueFunction([](float v, int) { return juce::String(v * 10.0f, 2); })
	                         .withValueFromStringFunction([](const juce::String &t) { return juce::jlimit(0.0f, 1.0f, t.getFloatValue() / 10.0f); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("mix", 1), "Mix Volume", juce::NormalisableRange<float>(0.0f, 1.0f), 0.85f, rot));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("metronome", 1), "Metronome Volume", juce::NormalisableRange<float>(0.0f, 1.0f), 0.5f, rot));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("samplegain", 1), "Sample Gain", juce::NormalisableRange<float>(0.0f, 1.0f), 0.7f, rot));
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kSyncId, 1), "Sync to Host", false));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(kPatternsId, 1), "Notes Play Patterns", false, juce::AudioParameterBoolAttributes().withAutomatable(false)));
	return l;
}

SP12Processor::SP12Processor(const Images &images, lemus::Artwork artwork)
	: AudioProcessor([] {
		  auto b = BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true);
		  for (const char *n : kJackNames)
			  b = b.withOutput(n, juce::AudioChannelSet::mono(), false);
		  return b.withInput("Sample In", juce::AudioChannelSet::stereo(), false);
	  }()),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "SP12", layout())
{
	for (int n = 0; n < 8; ++n)
		m_sliders[size_t(n)] = m_params.getRawParameterValue(sliderId(n));
	m_mix = m_params.getRawParameterValue("mix");
	m_metronome = m_params.getRawParameterValue("metronome");
	m_sampleGain = m_params.getRawParameterValue("samplegain");
	m_sync = m_params.getRawParameterValue(kSyncId);
	m_patterns = m_params.getRawParameterValue(kPatternsId);
	m_events.ensureSize(1 << 17); // its most, kept: nothing in processBlock takes memory
	m_macro.reserve(8);

	// the program ROMs, both or neither: without them, voice mode (core/voicemode.h)
	m_roms.program = bytesOf(images.programA);
	const auto b = bytesOf(images.programB);
	if (m_roms.program.size() == 0x4000 && b.size() == 0x2000)
		m_roms.program.insert(m_roms.program.end(), b.begin(), b.end());
	else
		m_roms.program.clear();
	m_romOk = true;
	for (size_t i = 0; i < 6; ++i) {
		m_roms.sound[i] = bytesOf(images.sound[i]);
		m_romOk = m_romOk && m_roms.sound[i].size() == sp12::kSoundRomSize;
	}
	m_roms.logProm = bytesOf(images.logProm);
	m_romOk = m_romOk && m_roms.logProm.size() == 32;
	m_lcdFont = bytesOf(images.lcdFont);
	m_romOk = m_romOk && m_lcdFont.size() == 4096;
	startBoot({});
	startTimerHz(10);
}

SP12Processor::~SP12Processor()
{
	stopTimer();
	stopBoot();
}

void SP12Processor::stopBoot()
{
	m_cancelBoot = true;
	if (m_boot.joinable())
		m_boot.join();
	m_cancelBoot = false;
}

// The firmware from reset with `ram` (empty: a new unit, whose memory the firmware clears), as
// fast as it runs, without audio.
void SP12Processor::startBoot(std::vector<uint8_t> ram, std::vector<uint8_t> machine, bool fromSwitch)
{
	stopBoot();
	m_bootRam = ram;
	m_bootMachine = machine;
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
		patternsFresh();
	}
	if (!m_romOk)
		return;
	auto unit = std::make_unique<sp12::Unit>(m_roms);
	m_unit = std::move(unit);
	if (!ram.empty())
		loadRamImage(ram);
	const bool fresh = ram.empty();
	// a session's running unit carries on where it was (a plugin load is not a power-on)
	const bool warm = !fresh && !machine.empty() && m_unit->board().loadState(machine);
	m_booting.store(true, std::memory_order_release);
	m_boot = std::thread([this, fresh, warm, fromSwitch] {
		auto &u = *m_unit;
		if (fresh) // (POWER too: one switched off before its memory was ever cleared)
			u.clearAllMemory();
		if (fromSwitch || !(fresh || warm))
			u.powerOn(!fromSwitch); // POWER: the firmware starts as the host plays, taking its own time
		if (m_cancelBoot) {
			m_booting.store(false, std::memory_order_release);
			return;
		}
		u.prepare(m_rate.load(), juce::jmax(8192, m_blockSize.load())); // (the DAW may ask for longer ones meanwhile)
		applyControls();
		publishDisplay();
		m_ready.store(true, std::memory_order_release);
		m_booting.store(false, std::memory_order_release);
	});
}

void SP12Processor::waitForBoot()
{
	if (m_boot.joinable())
		m_boot.join();
}

std::vector<uint8_t> SP12Processor::ramImage() const
{
	auto &b = m_unit->board();
	std::vector<uint8_t> out(b.ram().begin(), b.ram().end());
	for (int bank : {6, 7})
		out.insert(out.end(), b.sampleRam(bank).begin(), b.sampleRam(bank).end());
	return out;
}

void SP12Processor::loadRamImage(const std::vector<uint8_t> &image)
{
	auto &b = m_unit->board();
	const size_t need = sp12::kRamSize + 2 * sp12::Board::kSampleRamSize;
	if (image.size() != need)
		return;
	std::memcpy(b.ram().data(), image.data(), sp12::kRamSize);
	std::memcpy(b.sampleRam(6).data(), image.data() + sp12::kRamSize, sp12::Board::kSampleRamSize);
	std::memcpy(b.sampleRam(7).data(), image.data() + sp12::kRamSize + sp12::Board::kSampleRamSize, sp12::Board::kSampleRamSize);
}

void SP12Processor::setPowered(bool on)
{
	if (on == m_powered)
		return;
	if (!on) {
		stopBoot();
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		// (in voice mode nothing uses the board's memory: the session's goes back as it came)
		if (m_unit != nullptr && !voiceMode() && m_ready.load(std::memory_order_acquire))
			m_offRam = ramImage();
		else
			m_offRam = m_bootRam;
		m_ready = false;
		m_powered = false;
		m_midiOut.reset(); // a message half sent went with the power
		return;
	}
	m_powered = true;
	startBoot(m_offRam, {}, true);
}

bool SP12Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	// the channel outputs and METR OUT are mono jacks: in a host that opens them in stereo the shell
	// puts each on both sides (LemusProcessor::configure)
	for (int b = 1; b < layouts.outputBuses.size(); ++b) {
		const auto &set = layouts.outputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono())
			return false;
	}
	for (const auto &set : layouts.inputBuses)
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;
	return true;
}

bool SP12Processor::outputOn(int jack) const
{
	const auto *bus = getBus(false, 1 + jack);
	return bus != nullptr && bus->isEnabled();
}

void SP12Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	m_blockSize = juce::jmax(1, samplesPerBlock);
	m_scratch.assign(size_t(m_blockSize) * 11, 0.0f);
	const juce::SpinLock::ScopedLockType lock(m_audioLock);
	if (m_unit != nullptr && m_ready.load(std::memory_order_acquire))
		m_unit->prepare(sampleRate, m_blockSize);
	// the decimators' delay and the OS's lag of a step behind its clock (a MIDI note's own lag,
	// 2.0-3.3 ms, is longer: notes aren't held back)
	lemus::MidiClock::Times times;
	times.lead = kStartLeadSeconds;
	times.ahead = true;
	m_latency = (m_unit != nullptr ? m_unit->latency() : 0) + juce::roundToInt(kStepLagSeconds * sampleRate);
	m_patternLate = sp12::PatternPlayer::late(sampleRate);
	timerCallback();
	m_clock.prepare(sampleRate, times);
	m_player.prepare(sampleRate);
	m_notes.prepare(sampleRate, m_patternLate);
	if (m_byNotes) // what a note played is over
		m_player.ready(patterns() || synced());
}

void SP12Processor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// Another unit, just switched on or loaded, or this one the user's again: nothing plays from a note.
void SP12Processor::patternsFresh()
{
	m_notes.reset();
	m_player.reset();
	m_users.fill(false);
	m_byNotes = m_leaving = false; // (the next block starts it, with SYNC on PATTERN)
}

// SYNC set to PATTERN, or from it: once a block. m_player has the panel's keys and MIDI IN then, until the unit is stopped again: in
// its MIDI sync still for HOST, on its own clock for OFF.
void SP12Processor::patternsOnOff(bool on)
{
	if (!m_byNotes) {
		if (on) {
			m_macro.clear();
			m_syncWant = 0;
			m_stopFirst = false;
			m_clock.restart(false);
			m_notes.reset();
			m_player.reset();
			m_player.ready(true);
			m_byNotes = true;
			m_leaving = false;
		}
	} else if (on) {
		if (m_leaving) // (back again)
			m_player.ready(true);
		m_leaving = false;
	} else if (!m_leaving || m_leavesTo != synced()) {
		m_notes.reset();
		m_leavesTo = synced();
		m_player.ready(m_leavesTo);
		m_leaving = true;
	} else if (m_player.idle()) {
		m_syncSeen = m_leavesTo; // (the OS is in that sync mode already)
		m_byNotes = m_leaving = false;
	}
}

// Before each sample while m_player has the unit: what the notes ask for.
void SP12Processor::playPatterns(int at)
{
	using Do = lemus::PatternNotes::Do;
	auto &b = m_unit->board();
	const auto what = m_notes.next(at);
	if (what == Do::Stop)
		m_player.stop(m_notes.place());
	else if (what != Do::Nothing && m_player.play(b, m_notes.pattern(), what == Do::Change, m_notes.place(), m_notes.per(), m_notes.tail()))
		m_notes.starts();
	m_player.drive(b, m_users, m_notes.place());
}

void SP12Processor::setSync(bool on)
{
	if (auto *p = m_params.getParameter(kSyncId))
		p->setValueNotifyingHost(on ? 1.0f : 0.0f);
}

bool SP12Processor::osSyncMidi() const { return m_unit->board().ram()[size_t(kSyncModeAddr - 0x6000)] == 1; }

bool SP12Processor::sequencerRunning() const { return (m_unit->board().leds90() & 0x02) == 0; }

// The OS's sync mode set as a player sets it: SYNC, 2 (MIDI) or 1 (internal), ENTER, each held
// 150 ms (shorter presses can be missed while the OS is busy), once the sequencer is stopped.
void SP12Processor::runSyncMacro(int n)
{
	auto &u = *m_unit;
	const int ran = std::exchange(m_macroRan, n); // with the last key as it is: this block hasn't yet
	if (m_byNotes) // (m_player has the keys)
		return;
	if (m_macro.empty()) {
		if (const bool sync = synced(); sync != m_syncSeen) { // the pill, or the DAW's automation
			m_syncSeen = sync;
			m_syncWant = sync ? 1 : 2;
		}
		const int want = m_syncWant;
		const bool stopFirst = m_stopFirst.exchange(false);
		if (want == 0 || voiceMode())
			return;
		if (sequencerRunning()) {
			// (a session saved playing on the other clock: it would play on past the DAW's Stop, or wait for a clock
			// that doesn't come)
			if (stopFirst && osSyncMidi() != (want == 1)) {
				if (want == 2)
					u.midi(0xfc);
				else
					m_macro = {{9, false}, {9, true}}; // RUN/STOP
				m_macroWait = 0;
			}
			return;
		}
		m_syncWant = 0;
		if (osSyncMidi() == (want == 1))
			return;
		const int digit = want == 1 ? 37 : 36; // 2, 1 (docs/panel.md)
		m_macro = {{25, false}, {25, true}, {digit, false}, {digit, true}, {20, false}, {20, true}}; // backwards
		m_macroWait = 0;
	}
	m_macroWait -= ran;
	if (m_macroWait > 0)
		return;
	const auto [key, down] = m_macro.back();
	m_macro.pop_back();
	u.key(key, down);
	m_macroWait = juce::roundToInt((down ? 0.15 : 0.45) * m_rate);
}

// The host's transport as MIDI clock, start and stop (host/MidiClock.h; the header's SYNC note).
void SP12Processor::runSync(int n, juce::MidiBuffer &events)
{
	using Sync = lemus::MidiClock::Event;
	m_clock.block(getPlayHead(), n, synced() && !m_byNotes && !voiceMode() && osSyncMidi(), isNonRealtime());
	for (int at = 0; const auto e = m_clock.next(at);) {
		at = e.at;
		const uint8_t b = e.what == Sync::Stop ? 0xfc : e.what == Sync::Start ? 0xfa : 0xf8;
		events.addEvent(&b, 1, at);
		m_clock.sent(e, at);
	}
}

void SP12Processor::applyControls()
{
	auto &u = *m_unit;
	for (int n = 0; n < 8; ++n)
		u.slider(n, double(m_sliders[size_t(n)]->load()));
	u.analog().mixPot = double(m_mix->load());
	u.analog().metronomePot = double(m_metronome->load());
	u.samplePot = double(m_sampleGain->load());
}

void SP12Processor::setKey(int key, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_keysLock);
	m_keys.push_back({0, key, down, 1.0f});
}

void SP12Processor::setPad(int pad, bool down, float force)
{
	const juce::SpinLock::ScopedLockType lock(m_keysLock);
	m_keys.push_back({1, pad, down, force});
}

void SP12Processor::setFootswitch(int n, bool closed)
{
	const juce::SpinLock::ScopedLockType lock(m_keysLock);
	m_keys.push_back({2, n, closed, 1.0f});
}

void SP12Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	// rendering offline, the host can wait: the firmware's start first (up to 20 s), so a render of
	// a just-loaded instance doesn't begin in silence
	if (isNonRealtime())
		for (int i = 0; i < 20000 && m_booting.load(std::memory_order_acquire) && !m_ready.load(std::memory_order_acquire); ++i)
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
		m_ramCopy = ramImage();
		m_machineCopy = board.saveState();
		m_ramAsk.store(2, std::memory_order_release);
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_keysLock);
		if (lock.isLocked() && !m_keys.empty()) {
			for (const auto &k : m_keys) {
				const size_t key = size_t(k.kind == 1 ? sp12::Unit::kPadKeys[k.index] : k.kind == 2 ? sp12::PatternPlayer::kKeys + k.index : k.index);
				if (key < m_users.size())
					m_users[key] = k.down;
				m_player.touched(); // (with SYNC on PATTERN the keys are its to press)
				if (k.kind == 1)
					u.pad(k.index, k.down, double(k.force));
				else if (k.kind == 2)
					board.setFootswitch(k.index, k.down);
				else
					u.key(k.index, k.down);
			}
			m_keys.clear();
			u.wake();
		}
	}
	// the host's MIDI on its samples, with SYNC's own (the host's realtime messages dropped while
	// SYNC makes the clock). SysEx is dropped: OS 2.6 has none, and the ~420 bytes of tuning SysEx
	// Logic and GarageBand send at every Play would hold the UART, and the notes behind it, 134 ms.
	m_events.clear();
	const bool byNotes = patterns(); // (what the DAW's notes do)
	patternsOnOff(byNotes);
	const bool syncOn = synced() || m_byNotes;
	if (m_byNotes)
		m_notes.block(getPlayHead(), n, isNonRealtime(), sp12::PatternPlayer::bpm(board));
	for (const auto event : midi) {
		const auto *data = event.data;
		const int len = event.numBytes;
		if (len <= 0 || data[0] == 0xf0)
			continue;
		if (byNotes) { // the notes pick segments as they come, and nothing else is for the unit
			const int kind = len > 2 ? data[0] & 0xf0 : 0;
			if (kind == 0x90 || kind == 0x80 || (kind == 0xb0 && (data[1] == 120 || data[1] == 123)))
				lemus::appendMidi(m_events, data, len, juce::jlimit(0, n - 1, event.samplePosition));
			continue;
		}
		if (syncOn && (data[0] == 0xf8 || data[0] == 0xfa || data[0] == 0xfb || data[0] == 0xfc || data[0] == 0xf2))
			continue;
		lemus::appendMidi(m_events, data, len, juce::jlimit(0, n - 1, event.samplePosition));
	}
	runSyncMacro(n);
	runSync(n, m_events);
	applyControls();
	for (int j = 0; j < 8; ++j)
		u.analog().plugged[size_t(j)] = cable(j);

	if (int(m_scratch.size()) < n * 11)
		m_scratch.assign(size_t(n) * 11, 0.0f);
	float *mix = m_scratch.data();
	float *in = mix + n;
	float *jack[kJacks];
	for (int j = 0; j < kJacks; ++j)
		jack[j] = cable(j) && outputOn(j) && getChannelIndexInProcessBlockBuffer(false, 1 + j, 0) < buffer.getNumChannels() ? in + n * (1 + j) : nullptr;
	// the SAMPLE input: the side-chain while the host has it on, its channels' average
	const float *sampleIn = nullptr;
	if (const auto *bus = getBus(true, 0); bus != nullptr && bus->isEnabled() && getTotalNumInputChannels() > 0) {
		auto sc = getBusBuffer(buffer, true, 0);
		const int chs = sc.getNumChannels();
		for (int i = 0; i < n; ++i) {
			float s = 0;
			for (int c = 0; c < chs; ++c)
				s += sc.getSample(c, i);
			in[i] = chs > 0 && std::isfinite(s) ? s / float(chs) : 0.0f; // NaN or Inf from the host: silence
		}
		sampleIn = in;
		if (!m_inputHeard.load(std::memory_order_relaxed) && std::any_of(in, in + n, [](float v) { return v != 0.0f; }))
			m_inputHeard.store(true, std::memory_order_relaxed);
	} else
		m_inputHeard.store(false, std::memory_order_relaxed);
	// the block in pieces, each event fed on its sample
	auto e = m_events.cbegin();
	const auto end = m_events.cend();
	for (int pos = 0;;) {
		const int next = e != end ? std::max(pos, (*e).samplePosition) : n;
		while (next > pos) {
			const int len = m_byNotes ? 1 : next - pos; // (m_player's a sample at a time)
			if (m_byNotes)
				playPatterns(pos);
			float *part[kJacks];
			for (int j = 0; j < kJacks; ++j)
				part[j] = jack[j] != nullptr ? jack[j] + pos : nullptr;
			u.process(sampleIn != nullptr ? sampleIn + pos : nullptr, mix + pos, part, part[8], len);
			pos += len;
		}
		if (e == end)
			break;
		for (; e != end && (*e).samplePosition <= pos; ++e) {
			const auto *d = (*e).data;
			if (!byNotes || (*e).numBytes < 3) // (HOST's last Stop too)
				for (int b = 0; b < (*e).numBytes; ++b)
					u.midi(d[b]);
			else if ((d[0] & 0xf0) == 0xb0) // (all notes off)
				m_notes.allOff();
			else if ((d[0] & 0xf0) == 0x90 && d[2] > 0)
				m_notes.on(d[1]);
			else
				m_notes.off(d[1]);
		}
	}
	// MIX OUT is mono: both sides of the main output; the outputs without a cable silent
	for (int c = 0; c < buffer.getNumChannels(); ++c)
		buffer.clear(c, 0, n);
	auto main = getBusBuffer(buffer, false, 0);
	for (int c = 0; c < main.getNumChannels(); ++c)
		main.copyFrom(c, 0, mix, n);
	for (int j = 0; j < kJacks; ++j) {
		if (jack[j] == nullptr)
			continue;
		auto out = getBusBuffer(buffer, false, 1 + j);
		for (int c = 0; c < out.getNumChannels(); ++c)
			out.copyFrom(c, 0, jack[j], n);
	}
	m_asleep.store(u.asleep(), std::memory_order_relaxed);
	m_unconverged.store(u.unconverged());

	// MIDI out as the SIO sends it: whole messages this block, a message still being sent kept
	// for the next one (with the last status, for running status)
	midi.clear();
	board.takeMidiOut([&](const uint8_t *bytes, size_t count) { midiOutBytes(bytes, count, midi, syncOn); });
	publishDisplay();
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it (as one outside it is). A longer one is dropped, and so is the rest of it up to its F7, so
// none of it is read as running status.
void SP12Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, bool syncOn)
{
	m_midiOut.add(bytes, count, midi, 0, syncOn ? lemus::MidiOut::Transport::LeaveOut : lemus::MidiOut::Transport::Send);
}

void SP12Processor::publishDisplay()
{
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (!lock.isLocked())
		return;
	const auto &board = m_unit->board();
	board.lcd().line(0, m_display.text[0]);
	board.lcd().line(1, m_display.text[1]);
	std::memcpy(m_display.cgram, board.lcd().cgram, sizeof(m_display.cgram));
	m_display.on = board.lcd().displayOn;
	m_display.cursor = board.lcd().cursor ? board.lcd().addr : -1;
	m_display.leds8C = board.leds8C();
	m_display.leds90 = board.leds90();
	m_display.syncMidi = osSyncMidi();
	const bool played = m_byNotes && m_player.playing();
	m_display.segment = played ? m_player.segment(m_unit->board()) : -1;
	m_display.bpm = played ? m_notes.bpm() : 0;
}

SP12Processor::Display SP12Processor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *SP12Processor::createEditor() { return new SP12Editor(*this); }

void SP12Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	std::vector<uint8_t> ram, machine;
	if (voiceMode()) {
		// no OS runs: the session's memory goes back as it came (nothing for a new instance, which
		// then starts cleared once the program ROMs are there)
		ram = m_bootRam;
		machine = m_bootMachine;
	} else if (m_ready.load(std::memory_order_acquire)) {
		m_ramAsk.store(1, std::memory_order_release);
		for (const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(400); m_ramAsk.load(std::memory_order_acquire) != 2 && std::chrono::steady_clock::now() < end;)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (m_ramAsk.load(std::memory_order_acquire) == 2) {
			ram = m_ramCopy;
			machine = m_machineCopy;
		} else {
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			ram = ramImage();
			machine = m_unit->board().saveState();
		}
		m_ramAsk.store(0, std::memory_order_release);
	} else {
		ram = m_bootRam;
		machine = m_bootMachine;
	}
	if (!m_powered) {
		ram = m_offRam;
		machine.clear(); // off: the next power-on starts the OS from reset
	}
	state.setProperty("powered", m_powered, nullptr);
	juce::StringArray cables; // the rear panel's output jacks with a cable in
	for (int j = 0; j < kJacks; ++j)
		if (cable(j))
			cables.add(kJackNames[j]);
	state.setProperty("cables", cables.joinIntoString(","), nullptr);
	if (!ram.empty()) {
		juce::MemoryOutputStream packed;
		{
			juce::GZIPCompressorOutputStream zip(packed, 9);
			zip.write(ram.data(), ram.size());
		}
		state.setProperty("ram", juce::var(packed.getMemoryBlock()), nullptr);
	}
	if (!machine.empty())
		state.setProperty("machine", juce::var(juce::MemoryBlock(machine.data(), machine.size())), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void SP12Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	std::vector<uint8_t> ram;
	if (auto *block = state.getProperty("ram").getBinaryData(); block != nullptr) {
		juce::MemoryInputStream packed(*block, false);
		juce::GZIPDecompressorInputStream zip(packed);
		juce::MemoryBlock raw;
		zip.readIntoMemoryBlock(raw);
		const auto *p = static_cast<const uint8_t *>(raw.getData());
		ram.assign(p, p + raw.getSize());
	}
	std::vector<uint8_t> machine;
	if (auto *block = state.getProperty("machine").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		machine.assign(p, p + block->getSize());
	}
	const bool powered = state.getProperty("powered", true);
	const auto cables = juce::StringArray::fromTokens(state.getProperty("cables").toString(), ",", "");
	for (int j = 0; j < kJacks; ++j)
		setCable(j, cables.contains(kJackNames[j]));
	for (const auto *name : {"ram", "powered", "machine", "cables"})
		state.removeProperty(name, nullptr);
	const bool saved = double(state.getChildWithProperty("id", kSyncId).getProperty("value", 0.0)) > 0.5;
	if (!state.getChildWithProperty("id", kPatternsId).isValid()) { // from before SYNC: PATTERN
		juce::ValueTree off("PARAM");
		off.setProperty("id", kPatternsId, nullptr);
		off.setProperty("value", 0, nullptr);
		state.appendChild(off, nullptr);
	}
	m_params.replaceState(state);
	timerCallback(); // the latency with SYNC as loaded
	// SYNC on: the OS set to its MIDI sync if it was saved on another (SYNC waits for the sequencer to stop). The
	// app has no transport for SYNC to follow: a state from a DAW loads with it off, the OS back on its own clock.
	const bool app = juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone;
	stopBoot();
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock); // for the unit about to load, not the one still playing
		m_ready = false;
		const bool sync = synced(); // once: the DAW can change it at any moment
		// (saved on and off by now: the DAW changed it during the load, and the OS goes back to its own clock)
		m_syncWant.store(sync && !app ? 1 : sync || saved ? 2 : 0, std::memory_order_release);
		m_stopFirst = sync || saved;
		m_syncSeen = sync && !app;
		m_macro.clear();
	}
	if (auto *sync = m_params.getParameter(kSyncId); app && sync != nullptr)
		sync->setValueNotifyingHost(0.0f);
	if (powered) {
		m_powered = true;
		startBoot(ram, machine);
	} else {
		stopBoot();
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
		m_powered = false;
		m_offRam = ram;
	}
}
