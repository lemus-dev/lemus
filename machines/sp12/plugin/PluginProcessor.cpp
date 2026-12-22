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
	const auto pct = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v * 100)) + "%"; });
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
	m_events.reserve(512);
	m_midiOut.reserve(kMaxSysex + 8192); // the longest SysEx and a block's bytes after it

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
}

SP12Processor::~SP12Processor() { stopBoot(); }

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
		if (fresh && !fromSwitch)
			u.clearAllMemory();
		else if (!warm)
			u.powerOn(!fromSwitch); // POWER: the firmware starts as the host plays, taking its own time
		if (m_cancelBoot) {
			m_booting.store(false, std::memory_order_release);
			return;
		}
		u.prepare(m_rate.load());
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
		if (m_unit != nullptr && m_ready.load(std::memory_order_acquire))
			m_offRam = ramImage();
		else
			m_offRam = m_bootRam;
		m_ready = false;
		m_powered = false;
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
	// the channel outputs and METR OUT are mono jacks: a host asking for stereo everywhere (Lemus
	// AB, lemus-render) leaves them off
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
	m_scratch.assign(size_t(juce::jmax(1, samplesPerBlock)) * 11, 0.0f);
	const juce::SpinLock::ScopedLockType lock(m_audioLock);
	if (m_unit != nullptr && m_ready.load(std::memory_order_acquire))
		m_unit->prepare(sampleRate);
	// the decimators' delay and the OS's lag of a step behind its clock (a MIDI note's own lag,
	// 2.0-3.3 ms, is longer: notes aren't held back)
	setLatencySamples((m_unit != nullptr ? m_unit->latency() : 0) + juce::roundToInt(kStepLagSeconds * sampleRate));
}

void SP12Processor::setSync(bool on)
{
	if (auto *p = m_params.getParameter(kSyncId))
		p->setValueNotifyingHost(on ? 1.0f : 0.0f);
	m_syncWant.store(on ? 1 : 2, std::memory_order_release);
}

bool SP12Processor::osSyncMidi() const { return m_unit->board().ram()[size_t(kSyncModeAddr - 0x6000)] == 1; }

bool SP12Processor::sequencerRunning() const { return (m_unit->board().leds90() & 0x02) == 0; }

// The OS's sync mode set as a player sets it: SYNC, 2 (MIDI) or 1 (internal), ENTER, each held
// 150 ms (shorter presses can be missed while the OS is busy), once the sequencer is stopped.
void SP12Processor::runSyncMacro(int n)
{
	auto &u = *m_unit;
	if (m_macro.empty()) {
		const int want = m_syncWant.load(std::memory_order_acquire);
		if (want == 0 || voiceMode() || sequencerRunning())
			return;
		m_syncWant.store(0, std::memory_order_release);
		if (osSyncMidi() == (want == 1))
			return;
		const int digit = want == 1 ? 37 : 36; // 2, 1 (docs/panel.md)
		m_macro = {{25, false}, {25, true}, {digit, false}, {digit, true}, {20, false}, {20, true}}; // backwards
		m_macroWait = 0;
	}
	m_macroWait -= n;
	if (m_macroWait > 0)
		return;
	const auto [key, down] = m_macro.back();
	m_macro.pop_back();
	u.key(key, down);
	m_macroWait = juce::roundToInt((down ? 0.15 : 0.45) * m_rate);
}

// The host's transport as MIDI clock, start and stop (the header's SYNC note).
void SP12Processor::runSync(int n, Events &events)
{
	bool playing = false, looping = false, haveBar = false;
	double ppq = 0, bpm = 120, barStart = 0, barLen = 4, loopStart = 0, loopEnd = 0;
	if (auto *ph = getPlayHead())
		if (const auto pos = ph->getPosition()) {
			playing = pos->getIsPlaying();
			if (const auto p = pos->getPpqPosition())
				ppq = *p;
			else
				playing = false;
			if (const auto b = pos->getBpm())
				bpm = *b;
			if (const auto ts = pos->getTimeSignature())
				barLen = 4.0 * ts->numerator / std::max(1, ts->denominator);
			if (const auto lb = pos->getPpqPositionOfLastBarStart()) {
				barStart = *lb;
				haveBar = true;
			}
			looping = pos->getIsLooping();
			if (const auto lp = pos->getLoopPoints()) {
				loopStart = lp->ppqStart;
				loopEnd = lp->ppqEnd;
			}
		}
	if (!synced() || voiceMode() || !osSyncMidi() || !playing || bpm <= 0 || barLen <= 0) {
		if (m_spRunning)
			events.push_back({0, {0xfc}});
		m_spRunning = m_hostWasPlaying = m_startSent = m_wrapPlanned = false;
		m_startClock = -1;
		return;
	}
	const double perSample = bpm / 60.0 / m_rate * 24.0; // clocks a sample
	const double lead = kStartLeadSeconds * bpm / 60.0 * 24.0;
	const double loopA = loopStart * 24.0, loopB = loopEnd * 24.0;
	looping = looping && loopB > loopA + 1.0;
	double base = ppq * 24.0; // this block's first sample on the host's timeline (moved back at a wrap)
	const auto sample = [&](double c) { return std::clamp(int(std::ceil((c - base) / perSample - 1e-9)), 0, n - 1); };
	// the bar line at or after clock count c (up to `past` clocks past one counts as that one, late)
	const double len = barLen * 24.0, ref = haveBar ? barStart * 24.0 : 0.0;
	const auto barAt = [&](double c, double past = 1.0) { return ref + std::ceil((c - past - ref) / len - 1e-9) * len; };
	const bool loopOnBar = looping && std::abs(barAt(loopA) - loopA) < 1e-6;
	const double wrapAt = loopB - lead;
	const auto startAt = [&](double clock) {
		m_startClock = clock;
		m_lastClock = std::ceil(clock - 1e-6) - 1; // no clock before the start
	};

	const bool jumped = m_hostWasPlaying && std::abs(base - m_nextClock) > 1.0;
	if (!m_hostWasPlaying || jumped) {
		if (jumped && m_wrapPlanned) { // a wrap at this block's start: its stop and start went ahead
			startAt(loopA);
		} else {
			if (m_spRunning)
				events.push_back({0, {0xfc}});
			m_spRunning = m_startSent = false;
			startAt(barAt(base, kStartPastClocks)); // the transport starting or jumping
		}
		m_wrapPlanned = false;
	}
	m_hostWasPlaying = true;
	for (int wraps = 0;; ++wraps) {
		const double end = base + perSample * n;
		const bool wrap = looping && wraps < 8 && base < loopB && end > loopB + 1e-9; // a wrap inside the block
		const double until = wrap ? loopB : end;
		// the start, kStartLead ahead of its clock where it can be (with a stop, if the SP-12 runs)
		if (!m_startSent && m_startClock - lead < until) {
			const int at = sample(std::max(base, m_startClock - lead));
			events.push_back({at, m_spRunning ? std::vector<uint8_t>{0xfc, 0xfa} : std::vector<uint8_t>{0xfa}});
			m_spRunning = m_startSent = true;
		}
		// a loop starting on a bar line: its wrap is a stop and start together kStartLead before its
		// end, the clocks between them held (the first after the start must be the loop's first)
		if (loopOnBar && m_startSent && !m_wrapPlanned && base < loopB && wrapAt < until && wrapAt > m_startClock) {
			events.push_back({sample(std::max(base, wrapAt)), {0xfc, 0xfa}});
			m_wrapPlanned = true;
		}
		for (double c = m_lastClock + 1; c < until - 1e-9; c += 1) {
			if (m_wrapPlanned && c >= wrapAt - 1e-9)
				break;
			events.push_back({sample(c), {0xf8}});
			m_lastClock = c;
		}
		if (!wrap)
			break;
		const int at = sample(loopB);
		base -= loopB - loopA;
		if (m_wrapPlanned) {
			startAt(loopA);
		} else { // a loop not on a bar line: stopped at the wrap, started at its first bar line
			if (m_spRunning)
				events.push_back({at, {0xfc}});
			m_spRunning = m_startSent = false;
			startAt(barAt(loopA));
		}
		m_wrapPlanned = false;
	}
	m_nextClock = base + perSample * n;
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
	const bool syncOn = synced();
	for (const auto event : midi) {
		const auto msg = event.getMessage();
		const auto *data = msg.getRawData();
		const int len = msg.getRawDataSize();
		if (len <= 0 || data[0] == 0xf0)
			continue;
		if (syncOn && (data[0] == 0xf8 || data[0] == 0xfa || data[0] == 0xfb || data[0] == 0xfc || data[0] == 0xf2))
			continue;
		m_events.push_back({juce::jlimit(0, n - 1, event.samplePosition), std::vector<uint8_t>(data, data + len)});
	}
	runSyncMacro(n);
	runSync(n, m_events);
	std::stable_sort(m_events.begin(), m_events.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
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
	for (int pos = 0, e = 0;;) {
		const int next = e < int(m_events.size()) ? std::max(pos, m_events[size_t(e)].first) : n;
		if (next > pos) {
			float *part[kJacks];
			for (int j = 0; j < kJacks; ++j)
				part[j] = jack[j] != nullptr ? jack[j] + pos : nullptr;
			u.process(sampleIn != nullptr ? sampleIn + pos : nullptr, mix + pos, part, part[8], next - pos);
			pos = next;
		}
		if (e >= int(m_events.size()))
			break;
		for (; e < int(m_events.size()) && m_events[size_t(e)].first <= pos; ++e)
			for (const auto b : m_events[size_t(e)].second)
				u.midi(b);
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
	const auto sent = board.takeMidiOut();
	midiOutBytes(sent.data(), sent.size(), midi, syncOn);
	publishDisplay();
}

// A SysEx goes out whole, up to kMaxSysex bytes, and a real-time byte inside it on its own, ahead
// of it (as one outside it is). A longer one is dropped, and so is the rest of it up to its F7, so
// none of it is read as running status.
void SP12Processor::midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, bool syncOn)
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
					if (*b >= 0xf8 && !syncOn)
						midi.addEvent(&*b, 1, 0);
				const auto kept = std::remove_if(start, end, [](uint8_t b) { return b >= 0xf8; });
				*kept = 0xf7;
				midi.addEvent(m_midiOut.data() + at, int(kept - start) + 1, 0);
			}
			at += len;
			continue;
		}
		if (first >= 0xf8) {
			if (!syncOn) // with SYNC, the OS echoes the host's clock back (MIDI OUT echoes IN): not sent on
				midi.addEvent(m_midiOut.data() + at, 1, 0);
			++at;
			continue;
		}
		uint8_t msg[3] = {first, 0, 0};
		size_t from = at + 1;
		if (first < 0x80) {
			if (m_midiStatus < 0x80) {
				++at;
				continue;
			}
			msg[0] = m_midiStatus;
			from = at;
		}
		const int len = juce::MidiMessage::getMessageLengthFromFirstByte(msg[0]);
		if (from + size_t(len - 1) > m_midiOut.size())
			break;
		for (int k = 1; k < len; ++k)
			msg[k] = m_midiOut[from + size_t(k - 1)];
		if (msg[0] < 0xf0)
			m_midiStatus = msg[0];
		if (!(syncOn && msg[0] == 0xf2))
			midi.addEvent(msg, len, 0);
		at = from + size_t(len - 1);
	}
	m_midiOut.erase(m_midiOut.begin(), m_midiOut.begin() + std::ptrdiff_t(at));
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
		for (int i = 0; i < 400 && m_ramAsk.load(std::memory_order_acquire) != 2; ++i)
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
	m_params.replaceState(state);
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
