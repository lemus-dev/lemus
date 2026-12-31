#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace {
juce::String knobText(float v) { return juce::String(v * 10.0f, 2); }

// The knobs: parameter id, name, the Controls field, and the default rotation.
struct KnobSpec {
	const char *id, *name;
	double tr606::Controls::*field;
	float def;
};
const KnobSpec kKnobs[] = {
	{"ac_level", "Accent", &tr606::Controls::accent, 0.5f},
	{"bd_level", "Bass Drum", &tr606::Controls::bdLevel, 0.7f},
	{"sd_level", "Snare Drum", &tr606::Controls::sdLevel, 0.7f},
	{"tom_level", "L/H Tom", &tr606::Controls::tomLevel, 0.7f},
	{"cy_level", "Cymbal", &tr606::Controls::cyLevel, 0.7f},
	{"hh_level", "O/C Hihat", &tr606::Controls::hatLevel, 0.7f},
	{"volume", "Volume", &tr606::Controls::volume, 0.7f},
};

// MODE (SW4) in panel order, clockwise (docs/panel.json), and its diode code (Machine::Mode).
const char *const kModeNames[] = {"Track Write", "Track Play", "Pattern Play", "Pattern Write"};
constexpr tr606::Machine::Mode kModeCodes[] = {tr606::Machine::Mode::TrackWrite, tr606::Machine::Mode::TrackPlay,
                                               tr606::Machine::Mode::PatternPlay, tr606::Machine::Mode::PatternWrite};

// The TEMPO rotation that gives `bpm` (an end of the travel past it).
float tempoRotation(double bpm)
{
	double lo = 0, hi = 1;
	for (int k = 0; k < 60; ++k) {
		const double mid = (lo + hi) / 2;
		(tr606::TempoOsc::bpm(mid) < bpm ? lo : hi) = mid;
	}
	return float((lo + hi) / 2);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout TR606Processor::createLayout()
{
	using namespace juce;
	auto number = [](const String &t) { return t.retainCharacters("-+.0123456789").getFloatValue(); };
	std::vector<std::unique_ptr<RangedAudioParameter>> p;
	for (const auto &k : kKnobs)
		p.push_back(std::make_unique<AudioParameterFloat>(
			ParameterID{k.id, 1}, k.name, NormalisableRange<float>(0.0f, 1.0f, 0.0f), k.def,
			AudioParameterFloatAttributes()
				.withStringFromValueFunction([](float v, int) { return knobText(v); })
				.withValueFromStringFunction([number](const String &t) { return jlimit(0.0f, 1.0f, number(t) / 10.0f); })));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"tempo", 1}, "Tempo", NormalisableRange<float>(0.0f, 1.0f, 0.0f), tempoRotation(120.0),
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return String(tr606::TempoOsc::bpm(v), 1) + " BPM"; })
			.withValueFromStringFunction([number](const String &t) { return tempoRotation(number(t)); })));
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{kModeId, 1}, "Mode",
	                                                   StringArray(kModeNames, 4), 2));
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{kInstrumentId, 1}, "Track / Instrument",
		StringArray{"1 AC", "2 BD", "3 SD", "4 LT", "5 HT", "6 CY", "7 OH", "8 CH"}, 0));
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{kScaleId, 1}, "Scale", StringArray{"1", "2", "3", "4"}, 0));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"sync", 1}, "Sync to Host", false));
	// SYNC: PATTERN, the pill's third setting ("sync" is HOST, and stays the switch it was). Not automatable: it changes the
	// latency.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"patterns", 1}, "Notes Play Patterns", false, AudioParameterBoolAttributes().withAutomatable(false)));
	return {p.begin(), p.end()};
}

TR606Processor::TR606Processor(const juce::MemoryBlock *rom, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_params(*this, nullptr, "TR606", createLayout()), m_artwork(std::move(artwork))
{
	auto get = [this](const char *id) { return m_params.getRawParameterValue(id); };
	for (const auto &k : kKnobs)
		m_knobs.push_back({k.id, k.field, get(k.id)});
	m_tempo = get("tempo");
	m_mode = get(kModeId);
	m_instrument = get(kInstrumentId);
	m_scale = get(kScaleId);
	m_sync = get("sync");
	m_patterns = get("patterns");
	m_volume = get("volume");
	m_romOk = rom != nullptr && m_machine.setRom(static_cast<const uint8_t *>(rom->getData()), rom->getSize());
	m_machine.writeFactoryRhythms(); // a new instance holds the sample rhythms; a session's own RAM replaces them
	m_machine.powerOn();
	m_board.setCalibration(tr606::unitCalibration());
	m_queue.reserve(64);
	m_uiNotes.reserve(16);
	startTimerHz(10);
}

bool TR606Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void TR606Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	m_lastControls = currentControls();
	m_board.setControls(m_lastControls);
	m_board.prepare(sampleRate);
	m_asleep = false;
	m_midiPulse = 0;
	m_midiBits = 0;
	m_tclk.assign(size_t(std::max(1, samplesPerBlock)), 0);
	m_heldFirst = m_heldCount = 0;
	m_samples = 0;
	m_lastStep = {};
	m_latency = juce::roundToInt(kLatencySeconds * sampleRate);
	m_patternLate = tr606::PatternPlayer::late(sampleRate);
	timerCallback();
	m_follow.prepare(sampleRate);
	m_player.prepare(sampleRate);
	m_notes.prepare(sampleRate, m_patternLate);
	resetPatterns();
}

void TR606Processor::timerCallback() { setLatencySamples(m_latency + (patterns() ? m_patternLate : 0)); }

// Nothing plays from a note, and the panel is the user's.
void TR606Processor::resetPatterns()
{
	m_notes.reset();
	m_player.reset();
}

tr606::Controls TR606Processor::currentControls() const
{
	tr606::Controls c;
	for (const auto &k : m_knobs)
		c.*(k.field) = double(k.value->load());
	return c;
}

void TR606Processor::applyPanelSwitches()
{
	m_panel.mode = kModeCodes[juce::jlimit(0, 3, int(m_mode->load()))]; // (m_player turns it, and presses the keys)
	m_machine.setInstrument(juce::jlimit(0, 7, int(m_instrument->load())));
	m_machine.setPrescale(juce::jlimit(0, 3, int(m_scale->load())));
}

void TR606Processor::setKey(int key, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({key, down});
}

void TR606Processor::setRam(const std::vector<uint8_t> &ram)
{
	m_machine.setRam(ram.data(), ram.size());
	m_machine.powerOn();
}

std::vector<uint8_t> TR606Processor::ram() const
{
	return {m_machine.ram().begin(), m_machine.ram().end()};
}

void TR606Processor::playNote(int note, int velocity)
{
	const juce::SpinLock::ScopedLockType lock(m_uiNoteLock);
	m_uiNotes.push_back({note, velocity});
}

uint16_t TR606Processor::noteVoice(int note)
{
	using namespace tr606;
	switch (note) {
	case 35: case 36: return kBitBD;
	case 37: case 38: case 40: return kBitSD;
	case 41: case 43: case 45: return kBitLT; // the floor toms and low tom
	case 47: case 48: case 50: return kBitHT; // low-mid, hi-mid and high tom
	case 49: case 51: case 52: case 55: case 57: case 59: return kBitCY;
	case 46: return kBitOH;
	case 42: case 44: return kBitCH;
	default: return 0;
	}
}

void TR606Processor::handleMidi(const juce::MidiMessage &m)
{
	if (m.isNoteOn()) {
		const uint16_t bit = noteVoice(m.getNoteNumber());
		if (bit == 0)
			return;
		// notes in the same sample share one trigger, as voices on one step do
		if (m_midiPulse < int(kTriggerSeconds * m_rate) - 1)
			m_midiBits = 0;
		m_midiBits |= bit;
		if (m.getVelocity() >= kAccentVelocity)
			m_midiBits |= tr606::kBitAC;
		m_midiPulse = std::max(1, int(kTriggerSeconds * m_rate));
	} else if (m.isController() && m.getControllerNumber() == 7) {
		if (auto *p = m_params.getParameter("volume"))
			p->setValueNotifyingHost(float(m.getControllerValue()) / 127.0f);
	}
}

void TR606Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	const juce::ScopedLock sl(getCallbackLock());
	if (isSuspended()) {
		buffer.clear();
		midi.clear();
		return;
	}
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const int channels = buffer.getNumChannels();
	if (int(m_tclk.size()) < n)
		m_tclk.resize(size_t(n));

	const auto controls = currentControls();
	{
		bool changed = false;
		for (const auto &k : m_knobs)
			changed = changed || controls.*(k.field) != m_lastControls.*(k.field);
		if (changed) {
			m_board.setControls(controls);
			m_lastControls = controls;
			m_asleep = false;
		}
	}
	m_machine.setIntClock(m_intSeconds.load());
	m_machine.setCpuClock(m_cpuHz.load());
	m_osc.setFixedOhms(m_tempoFixed.load());
	const bool power = powered();
	if (power && !m_wasPowered) {
		// switched on: the CPU from reset with the RAM as it was, the run flip-flop cleared, the
		// voice board from discharged capacitors
		m_machine.powerOn();
		m_board.coldStart();
		m_asleep = false;
		m_runFF = false;
		m_midiPulse = 0;
		m_midiBits = 0;
		m_board.setLines(false, 0);
	}
	m_wasPowered = power;

	if (const bool byNotes = power && patterns(); byNotes != m_byNotes) {
		m_byNotes = byNotes;
		resetPatterns();
	}

	// Transport: with SYNC on HOST and the host playing, the host is the DIN sync source (host/DinClock.h).
	const double tempo = m_tempo->load(), knobBpm = m_osc.bpmAt(tempo);
	const bool syncOn = m_sync->load() > 0.5f && !m_byNotes;
	m_follow.block(getPlayHead(), n, power && syncOn, isNonRealtime());
	if (m_byNotes)
		m_notes.block(getPlayHead(), n, isNonRealtime(), knobBpm);
	const double irqSamples = m_intSeconds.load() * m_rate; // TM-1: the firmware's polling
	const int syncGap = int(std::ceil(kSyncGap * irqSamples));
	const lemus::DinClock::Times syncTimes{int(kSyncStop * irqSamples), syncGap, syncGap, true};

	{
		const juce::SpinLock::ScopedLockType lock(m_queueLock);
		for (const auto &e : m_queue) {
			using K = tr606::Machine::Key;
			if (e.key >= Step1 && e.key < Step1 + 16)
				m_panel.steps[size_t(e.key - Step1)] = e.down;
			else if (e.key == Clear)
				m_panel.keys[size_t(K::Clear)] = e.down;
			else if (e.key == Function)
				m_panel.keys[size_t(K::Bar)] = e.down;
			else if (e.key == Group)
				m_panel.keys[size_t(K::Group)] = e.down;
			else if (e.key == Tap)
				m_tapDown = e.down;
			else if (e.key == RunStop && e.down && !m_follow.playing() && !m_player.playing() && m_romOk && power)
				m_runFF = !m_runFF;
		}
		m_queue.clear();
	}
	applyPanelSwitches();
	{
		const juce::SpinLock::ScopedLockType lock(m_uiNoteLock);
		if (power)
			for (const auto &[note, velocity] : m_uiNotes)
				handleMidi(juce::MidiMessage::noteOn(10, note, juce::uint8(juce::jlimit(1, 127, velocity))));
		m_uiNotes.clear();
	}

	auto *out = buffer.getWritePointer(0);
	auto midiIt = midi.cbegin();
	int done = 0;
	uint16_t lastData = 0xffff;
	bool lastTrig = false;
	for (int i = 0; i < n; ++i) {
		while (midiIt != midi.cend() && (*midiIt).samplePosition <= i) {
			if ((*midiIt).numBytes > 3) { // a SysEx is none of its own, and a MidiMessage of one takes memory
				++midiIt;
				continue;
			}
			const auto m = (*midiIt).getMessage();
			if (m_byNotes && (m.isNoteOnOrOff() || m.isAllNotesOff() || m.isAllSoundOff())) {
				if (!m.isNoteOnOrOff())
					m_notes.allOff();
				else if (m.isNoteOff())
					m_notes.off(m.getNoteNumber());
				else
					m_notes.on(m.getNoteNumber());
			} else if ((m.isNoteOn() || (m_byNotes && m.isController())) && m_heldCount < int(m_held.size())) {
				// held back by the latency, as the CPU's steps are late (kLatencySeconds), and a pattern's more
				auto &h = m_held[size_t((m_heldFirst + m_heldCount++) % int(m_held.size()))];
				h.due = m_samples + i + m_latency + (m_byNotes ? m_patternLate : 0);
				std::copy_n(m.getRawData(), h.data.size(), h.data.begin());
			} else if (power) {
				handleMidi(m);
			}
			++midiIt;
		}
		while (m_heldCount > 0 && m_held[size_t(m_heldFirst)].due <= m_samples + i) {
			const auto h = m_held[size_t(m_heldFirst)];
			m_heldFirst = (m_heldFirst + 1) % int(m_held.size());
			--m_heldCount;
			if (const juce::MidiMessage m(h.data[0], h.data[1], h.data[2]); power && !(m_byNotes && m.isNoteOn())) // (from before PATTERN)
				handleMidi(m);
		}
		// The internal oscillator runs while stopped and while synced: its TP-3 clocks the CPU on
		// its own; its output reaches the open hat's shut-off either way.
		const bool tp3 = power && m_osc.advance(1.0 / m_rate, tempo);
		m_tclk[size_t(i)] = power && m_osc.pulsed() ? 1 : 0;
		const bool hadHost = m_follow.playing();
		m_din.next(m_follow, i, syncTimes, m_runLowSamples);
		const bool synced = m_follow.playing();
		if (synced && !hadHost)
			m_runFF = false; // the host takes over; RUN/STOP runs the unit again afterwards
		if (m_byNotes) {
			using Do = lemus::PatternNotes::Do;
			const auto what = m_notes.next(i);
			if (what == Do::Stop)
				m_player.stop(m_notes.place());
			else if (what != Do::Nothing) {
				m_runFF = false; // the note takes over from RUN/STOP, as the host does
				if (m_player.play(m_machine, m_notes.pattern(), what == Do::Change, m_notes.per()))
					m_notes.starts();
			}
		}
		m_player.drive(m_machine, m_panel, m_notes.place());
		const bool played = m_player.playing();
		// SYNC on with the host stopped: the plug is in the DIN jack and its master sends no clock (one of the unit's own
		// just before RUN counted as the host's first).
		const bool clock = played ? m_player.clock() : synced ? m_din.clock() : tp3 && ((!syncOn && !m_byNotes) || m_runFF);
		const bool runLine = played ? m_player.run() : synced ? m_din.run() : m_runFF;
		m_runLowSamples = runLine ? 0 : std::min(m_runLowSamples + 1, 1 << 20);
		if (m_romOk && power) {
			using S = tr606::Machine::Status;
			m_machine.setStatus(S::Run, runLine);
			m_machine.setStatus(S::Clock, clock);
			m_machine.setStatus(S::Tap, m_tapDown);
			const unsigned steps = m_machine.stepPulses();
			m_machine.tick(m_rate);
			if (m_machine.stepPulses() != steps)
				m_lastStep = {m_samples + i, m_machine.instrumentData()};
		}
		// the lines the voice board sees: the CPU's ports; a MIDI note's own trigger takes them over
		// for its pulse with its voices' lines (between steps the CPU leaves the CY and HT lines high,
		// which a trigger would play), keeping the CPU's step if it fires one at the same time
		// without the ROM, the lines a stopped CPU holds: PE and PF at 0xC (docs/firmware.md, Timing)
		constexpr uint16_t kIdleLines = tr606::kBitCY | tr606::kBitHT | tr606::kBitBD | tr606::kBitAC;
		uint16_t data = !power ? 0 : m_romOk ? m_machine.instrumentData() : kIdleLines;
		bool trig = m_romOk && power && m_machine.triggerLevel();
		if (m_midiPulse > 0) {
			data = uint16_t(m_midiBits | (trig ? data : 0));
			trig = true;
			if (--m_midiPulse == 0)
				m_midiBits = 0;
		}
		if (data != lastData || trig != lastTrig) {
			if (i > done) {
				if (!m_asleep)
					m_board.render(out + done, i - done, m_tclk.data() + done);
				else
					juce::FloatVectorOperations::clear(out + done, i - done);
				done = i;
			}
			m_board.setLines(trig, data);
			if (trig)
				m_asleep = false;
			lastData = data;
			lastTrig = trig;
		}
	}
	if (n > done) {
		if (!m_asleep)
			m_board.render(out + done, n - done, m_tclk.data() + done);
		else
			juce::FloatVectorOperations::clear(out + done, n - done);
	}
	m_samples += n;
	if (!power || m_outGain < 1.0f) {
		const float target = power ? 1.0f : 0.0f, stepGain = float(1.0 / (0.005 * m_rate));
		for (int i = 0; i < n; ++i) {
			m_outGain = target > m_outGain ? std::min(target, m_outGain + stepGain) : std::max(target, m_outGain - stepGain);
			out[i] *= m_outGain;
		}
	}
	// Sleep once nothing on the board is running.
	if (!m_asleep && m_midiPulse == 0 && !lastTrig && m_board.asleep())
		m_asleep = true;
	for (int ch = 1; ch < channels; ++ch)
		buffer.copyFrom(ch, 0, buffer, 0, 0, n);

	const bool synced = m_follow.playing(), played = m_player.playing(), run = synced || played || m_runFF;
	Snapshot s;
	for (int k = 0; k < 16; ++k)
		s.steps[size_t(k)] = m_romOk && power ? m_machine.stepLed(k) : 0.0f;
	for (int g = 0; g < 2; ++g)
		s.groups[size_t(g)] = m_romOk && power ? m_machine.groupLed(g) : 0.0f;
	s.run = run && power ? 1.0f : 0.0f;
	for (int k = 0; k < tr606::kSections; ++k)
		s.sections[size_t(k)] = m_asleep || !power ? 0.0f : float(std::abs(m_board.sectionOut(tr606::Section(k))));
	s.running = run && power;
	s.power = power;
	s.synced = synced;
	s.pattern = played ? m_player.pattern() : -1;
	s.bpm = played ? m_notes.bpm() : m_follow.bpm(knobBpm);
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	m_snap = s;
}

TR606Processor::Snapshot TR606Processor::snapshot() const
{
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	return m_snap;
}

juce::AudioProcessorEditor *TR606Processor::createEditor()
{
	return new TR606Editor(*this);
}

void TR606Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", m_modelVersion, nullptr);
	const auto board = [this] {
		const juce::ScopedLock sl(getCallbackLock()); // between blocks
		return m_machine.saveState();
	}();
	state.setProperty("machine", juce::Base64::toBase64(board.data(), board.size()), nullptr);
	{
		const auto sv = service();
		juce::ValueTree t("SERVICE");
		for (int i = 0; i < tr606::service::kTrims; ++i)
			t.setProperty(tr606::service::kTrimDefs[i].ref, sv.trims[size_t(i)], nullptr);
		state.appendChild(t, nullptr);
	}
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void TR606Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (!xml || !xml->hasTagName(m_params.state.getType()))
		return;
	auto tree = juce::ValueTree::fromXml(*xml);
	const juce::String machine = tree.getProperty("machine").toString();
	tree.removeProperty("machine", nullptr);
	m_modelVersion = juce::jlimit(1, kModelVersion, int(tree.getProperty("model", kModelVersion)));
	tree.removeProperty("model", nullptr);
	tr606::service::Settings sv; // a session saved without SERVICE: the factory's trims
	if (auto t = tree.getChildWithName("SERVICE"); t.isValid()) {
		for (int i = 0; i < tr606::service::kTrims; ++i)
			sv.trims[size_t(i)] = juce::jlimit(0.0, 1.0, double(t.getProperty(tr606::service::kTrimDefs[i].ref, sv.trims[size_t(i)])));
		tree.removeChild(t, nullptr);
	}
	if (!tree.getChildWithProperty("id", "patterns").isValid()) { // from before SYNC: PATTERN
		juce::ValueTree off("PARAM");
		off.setProperty("id", "patterns", nullptr);
		off.setProperty("value", 0, nullptr);
		tree.appendChild(off, nullptr);
	}
	m_params.replaceState(tree);
	if (standaloneApp()) // the app has no transport for SYNC: HOST to follow: a state from a DAW loads with it off
		if (auto *sync = m_params.getParameter("sync"))
			sync->setValueNotifyingHost(0.0f);
	setService(sv);
	// A session loads as a 606 that has been on a while: the board as it was saved, CPU included.
	juce::MemoryOutputStream mo;
	if (machine.isNotEmpty() && juce::Base64::convertFromBase64(mo, machine)) {
		const auto *p = static_cast<const uint8_t *>(mo.getData());
		const juce::ScopedLock sl(getCallbackLock());
		if (m_machine.loadState(std::vector<uint8_t>(p, p + mo.getDataSize()))) {
			m_runFF = false;
			m_notes.reset();
			m_player.reset(patterns());
		}
	}
	timerCallback(); // the latency with SYNC as loaded
}

tr606::Calibration TR606Processor::calibrationFor(const tr606::service::Settings &s)
{
	auto c = tr606::unitCalibration();
	c.tm3 = s.trims[tr606::service::TM3];
	return c;
}

namespace {
bool sameCalibration(const tr606::Calibration &a, const tr606::Calibration &b)
{
	return a.metalHz == b.metalHz && a.metalDuty == b.metalDuty && a.noiseRms == b.noiseRms && a.tm3 == b.tm3 &&
	       a.lateCymbal == b.lateCymbal && a.lateNoise == b.lateNoise && a.parts == b.parts;
}
} // namespace

void TR606Processor::setService(const tr606::service::Settings &in)
{
	using namespace tr606::service;
	const auto &s = in;
	const auto cal = calibrationFor(s);
	// the clocks: at their factory trims exactly the constants the board has always run at
	m_intSeconds.store(s.trimOff(TM1) ? intClockSeconds(s.trims[TM1]) : tr606::Machine::kIrqSeconds);
	m_cpuHz.store(s.trimOff(T1) ? cpuHz(s.trims[T1]) : kCpuHz);
	m_tempoFixed.store(s.trimOff(TM2) ? tempoFixedOhms(s.trims[TM2]) : tr606::TempoOsc::kFixedOhms);
	const juce::ScopedLock sl(getCallbackLock());
	m_service = s;
	if (!sameCalibration(cal, m_board.calibration())) {
		m_board.setCalibration(cal);
		m_asleep = false;
	}
}

tr606::service::Settings TR606Processor::service() const
{
	const juce::ScopedLock sl(getCallbackLock());
	return m_service;
}

double TR606Processor::trimReading(int trim) const
{
	using namespace tr606::service;
	switch (trim) {
	case TM1: return m_intSeconds.load();
	case TM2: return tp3FastSeconds(m_tempoFixed.load());
	case TM3: {
		const juce::ScopedLock sl(getCallbackLock());
		return m_board.tp4Rms();
	}
	default: return 1.0 / m_cpuHz.load();
	}
}
