#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

namespace {

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

// A knob on the panel's 0-10 scale.
void knob(Layout &l, const char *id, const char *name, float def)
{
	const auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(id, 1), name, juce::NormalisableRange<float>(0.0f, 10.0f), def, attrs));
}
// A knob printed 5..0..5 about its centre (MASTER TUNE): the same 0-10 travel underneath (sessions
// unchanged), its value shown as the panel reads it, -5.00 to +5.00.
void knobCentred(Layout &l, const char *id, const char *name, float def)
{
	const auto attrs = juce::AudioParameterFloatAttributes()
	                       .withStringFromValueFunction([](float v, int) {
		                       const float c = v - 5.0f;
		                       return std::abs(c) < 0.005f ? juce::String("0.00") : (c > 0 ? "+" : "") + juce::String(c, 2);
	                       })
	                       .withValueFromStringFunction([](const juce::String &t) { return juce::jlimit(0.0f, 10.0f, t.getFloatValue() + 5.0f); });
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(id, 1), name, juce::NormalisableRange<float>(0.0f, 10.0f), def, attrs));
}
void toggle(Layout &l, const char *id, const char *name, bool def) { l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID(id, 1), name, def)); }
void choice(Layout &l, const char *id, const char *name, juce::StringArray items, int def)
{
	l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID(id, 1), name, items, def));
}

} // namespace

// Every control on the panel, as docs/circuit/README.md lists them. Defaults: a plain saw patch.
Layout ProOneProcessor::layout()
{
	const proone::Controls d;
	Layout l;
	// OSCILLATOR A
	knob(l, "osca_freq", "OSC A Frequency", float(d.oscAFreq));
	choice(l, "osca_octave", "OSC A Octave", {"1", "2", "3", "4"}, d.oscAOctave);
	toggle(l, "osca_saw", "OSC A Sawtooth", d.oscASaw);
	toggle(l, "osca_pulse", "OSC A Pulse", d.oscAPulse);
	knob(l, "osca_pw", "OSC A Pulse Width", float(d.oscAPw));
	toggle(l, "osca_sync", "OSC A Sync", d.oscASync);
	// OSCILLATOR B
	knob(l, "oscb_freq", "OSC B Frequency", float(d.oscBFreq));
	choice(l, "oscb_octave", "OSC B Octave", {"1", "2", "3", "4"}, d.oscBOctave);
	toggle(l, "oscb_saw", "OSC B Sawtooth", d.oscBSaw);
	toggle(l, "oscb_tri", "OSC B Triangle", d.oscBTri);
	toggle(l, "oscb_pulse", "OSC B Pulse", d.oscBPulse);
	knob(l, "oscb_pw", "OSC B Pulse Width", float(d.oscBPw));
	toggle(l, "oscb_lofreq", "OSC B Lo Freq", d.oscBLoFreq);
	toggle(l, "oscb_kybd", "OSC B Kybd", d.oscBKybd);
	// GLIDE
	knob(l, "glide", "Glide Rate", float(d.glide));
	toggle(l, "glide_auto", "Glide Auto", d.glideAuto);
	// MIXER
	knob(l, "mix_a", "Mixer OSC A", float(d.mixA));
	knob(l, "mix_b", "Mixer OSC B", float(d.mixB));
	knob(l, "mix_noise", "Mixer Noise/Ext", float(d.mixNoise));
	// FILTER
	knob(l, "cutoff", "Filter Cutoff", float(d.cutoff));
	knob(l, "resonance", "Filter Resonance", float(d.resonance));
	knob(l, "filt_env", "Filter Envelope Amount", float(d.filtEnvAmt));
	knob(l, "filt_kbd", "Filter Keyboard Amount", float(d.filtKbdAmt));
	knob(l, "filt_a", "Filter Attack", float(d.filtA));
	knob(l, "filt_d", "Filter Decay", float(d.filtD));
	knob(l, "filt_s", "Filter Sustain", float(d.filtS));
	knob(l, "filt_r", "Filter Release", float(d.filtR));
	// AMPLIFIER
	knob(l, "amp_a", "Amp Attack", float(d.ampA));
	knob(l, "amp_d", "Amp Decay", float(d.ampD));
	knob(l, "amp_s", "Amp Sustain", float(d.ampS));
	knob(l, "amp_r", "Amp Release", float(d.ampR));
	// MODULATION
	knob(l, "lfo_freq", "LFO Frequency", float(d.lfoFreq));
	toggle(l, "lfo_saw", "LFO Sawtooth", d.lfoSaw);
	toggle(l, "lfo_tri", "LFO Triangle", d.lfoTri);
	toggle(l, "lfo_square", "LFO Square", d.lfoSquare);
	const juce::StringArray route{"Wheel", "Direct"}, dest{"Wheel", "Off", "Direct"};
	knob(l, "mod_fenv", "Mod Filter Env Amount", float(d.modFiltEnvAmt));
	choice(l, "route_fenv", "Mod Filter Env Route", route, int(d.routeFiltEnv));
	knob(l, "mod_oscb", "Mod OSC B Amount", float(d.modOscBAmt));
	choice(l, "route_oscb", "Mod OSC B Route", route, int(d.routeOscB));
	knob(l, "mod_lfo", "Mod LFO Amount", float(d.modLfoAmt));
	choice(l, "route_lfo", "Mod LFO Route", route, int(d.routeLfo));
	choice(l, "dest_osca_freq", "Mod to OSC A Freq", dest, int(d.destOscAFreq));
	choice(l, "dest_osca_pw", "Mod to OSC A PW", dest, int(d.destOscAPw));
	choice(l, "dest_oscb_freq", "Mod to OSC B Freq", dest, int(d.destOscBFreq));
	choice(l, "dest_oscb_pw", "Mod to OSC B PW", dest, int(d.destOscBPw));
	choice(l, "dest_filter", "Mod to Filter", dest, int(d.destFilter));
	// MODE
	toggle(l, "retrig", "Mode Retrig", d.retrig);
	toggle(l, "repeat", "Mode Repeat/Ext", d.repeat);
	toggle(l, "drone", "Drone", d.drone);
	// SEQUENCER, ARPEGGIATOR
	choice(l, "seq", "Sequencer", {"Seq 1", "Off", "Seq 2"}, int(d.seq));
	toggle(l, "record", "Sequencer Record", d.record);
	choice(l, "arp", "Arpeggiator", {"Up", "Off", "Up/Down"}, int(d.arp));
	// MASTER
	knob(l, "volume", "Volume", float(d.volume));
	knobCentred(l, "tune", "Master Tune", float(d.masterTune));
	// SYNC (the bar's), as ro-mono-101's
	toggle(l, "sync", "Sync to Host", false);
	choice(l, "sync_clock", "Sync Clock", {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"}, 3);
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("patterns", 1), "Notes Play Patterns", false,
	                                                 juce::AudioParameterBoolAttributes().withAutomatable(false)));
	return l;
}

// The parameters controls() reads: their values found once, by name, at construction; the audio
// thread reads them by index (RULES.md: no lookups by name there).
#define PROONE_PARAMS(X) X(osca_freq) X(osca_octave) X(osca_saw) X(osca_pulse) X(osca_pw) \
	 X(osca_sync) X(oscb_freq) X(oscb_octave) X(oscb_saw) X(oscb_tri) X(oscb_pulse) X(oscb_pw) \
	 X(oscb_lofreq) X(oscb_kybd) X(glide) X(glide_auto) X(mix_a) X(mix_b) X(mix_noise) X(cutoff) \
	 X(resonance) X(filt_env) X(filt_kbd) X(filt_a) X(filt_d) X(filt_s) X(filt_r) X(amp_a) X(amp_d) \
	 X(amp_s) X(amp_r) X(lfo_freq) X(lfo_saw) X(lfo_tri) X(lfo_square) X(mod_fenv) X(route_fenv) \
	 X(mod_oscb) X(route_oscb) X(mod_lfo) X(route_lfo) X(dest_osca_freq) X(dest_osca_pw) \
	 X(dest_oscb_freq) X(dest_oscb_pw) X(dest_filter) X(retrig) X(repeat) X(drone) X(seq) X(record) \
	 X(arp) X(volume) X(tune)
namespace pid {
#define PROONE_PARAM_ENUM(id) id,
enum Id { PROONE_PARAMS(PROONE_PARAM_ENUM) kCount };
#undef PROONE_PARAM_ENUM
#define PROONE_PARAM_NAME(id) #id,
constexpr const char *kNames[kCount] = {PROONE_PARAMS(PROONE_PARAM_NAME)};
#undef PROONE_PARAM_NAME
} // namespace pid
#undef PROONE_PARAMS

ProOneProcessor::ProOneProcessor(lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
	                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)
	                     .withInput("AUDIO IN", juce::AudioChannelSet::stereo(), false)),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "proone", layout())
{
	for (const char *id : pid::kNames)
		m_raw.push_back(m_params.getRawParameterValue(id));
	m_sync = m_params.getRawParameterValue("sync");
	m_syncClock = m_params.getRawParameterValue("sync_clock");
	m_patterns = m_params.getRawParameterValue("patterns");
	m_queue.reserve(256);
	m_ramCopy.reserve(m_machine.saveRam().capacity()); // its most, so no block takes memory for it
	m_machine.setControls(controls());
	// each instance its own unit (fixedSeeds, PROONE_SEED=0: the fixed streams)
	const char *e = std::getenv("PROONE_SEED");
	if (!s_fixedSeeds.load() && !(e != nullptr && std::string(e) == "0")) {
		std::random_device rd;
		uint64_t z = (uint64_t(rd()) << 32) ^ rd() ^ uint64_t(reinterpret_cast<uintptr_t>(this));
		z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull; // splitmix64's finaliser
		z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
		m_machine.setSeed((z ^ (z >> 31)) | 1);
	}
}

std::atomic<bool> ProOneProcessor::s_fixedSeeds{false};

proone::Controls ProOneProcessor::controls() const
{
	auto v = [this](pid::Id id) { return double(m_raw[size_t(id)]->load()); };
	auto on = [&](pid::Id id) { return v(id) >= 0.5; };
	auto ch = [&](pid::Id id) { return juce::roundToInt(v(id)); };
	proone::Controls c;
	std::memset(&c, 0, sizeof(c)); // the machine compares controls bytewise: no stray padding
	c.oscAFreq = v(pid::osca_freq);
	c.oscAOctave = ch(pid::osca_octave);
	c.oscASaw = on(pid::osca_saw);
	c.oscAPulse = on(pid::osca_pulse);
	c.oscAPw = v(pid::osca_pw);
	c.oscASync = on(pid::osca_sync);
	c.oscBFreq = v(pid::oscb_freq);
	c.oscBOctave = ch(pid::oscb_octave);
	c.oscBSaw = on(pid::oscb_saw);
	c.oscBTri = on(pid::oscb_tri);
	c.oscBPulse = on(pid::oscb_pulse);
	c.oscBPw = v(pid::oscb_pw);
	c.oscBLoFreq = on(pid::oscb_lofreq);
	c.oscBKybd = on(pid::oscb_kybd);
	c.glide = v(pid::glide);
	c.glideAuto = on(pid::glide_auto);
	c.mixA = v(pid::mix_a);
	c.mixB = v(pid::mix_b);
	c.mixNoise = v(pid::mix_noise);
	c.cutoff = v(pid::cutoff);
	c.resonance = v(pid::resonance);
	c.filtEnvAmt = v(pid::filt_env);
	c.filtKbdAmt = v(pid::filt_kbd);
	c.filtA = v(pid::filt_a);
	c.filtD = v(pid::filt_d);
	c.filtS = v(pid::filt_s);
	c.filtR = v(pid::filt_r);
	c.ampA = v(pid::amp_a);
	c.ampD = v(pid::amp_d);
	c.ampS = v(pid::amp_s);
	c.ampR = v(pid::amp_r);
	c.lfoFreq = v(pid::lfo_freq);
	c.lfoSaw = on(pid::lfo_saw);
	c.lfoTri = on(pid::lfo_tri);
	c.lfoSquare = on(pid::lfo_square);
	c.modFiltEnvAmt = v(pid::mod_fenv);
	c.routeFiltEnv = proone::Route(ch(pid::route_fenv));
	c.modOscBAmt = v(pid::mod_oscb);
	c.routeOscB = proone::Route(ch(pid::route_oscb));
	c.modLfoAmt = v(pid::mod_lfo);
	c.routeLfo = proone::Route(ch(pid::route_lfo));
	c.destOscAFreq = proone::Dest(ch(pid::dest_osca_freq));
	c.destOscAPw = proone::Dest(ch(pid::dest_osca_pw));
	c.destOscBFreq = proone::Dest(ch(pid::dest_oscb_freq));
	c.destOscBPw = proone::Dest(ch(pid::dest_oscb_pw));
	c.destFilter = proone::Dest(ch(pid::dest_filter));
	c.retrig = on(pid::retrig);
	c.repeat = on(pid::repeat);
	c.drone = on(pid::drone);
	c.seq = proone::SeqBank(ch(pid::seq));
	c.record = on(pid::record);
	c.arp = proone::Arp(ch(pid::arp));
	c.volume = v(pid::volume);
	c.masterTune = v(pid::tune);
	return c;
}

int ProOneProcessor::keyForNote(int note)
{
	while (note < 36)
		note += 12;
	while (note > 72)
		note -= 12;
	return note - 36;
}

bool ProOneProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	for (const auto &set : layouts.inputBuses)
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;
	return true;
}

void ProOneProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	m_machine.setControls(controls()); // settled at the settings it plays with
	m_machine.setWheels(wheels());
	m_machine.prepare(sampleRate);
	m_settle = false;
	m_in.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	m_clk.assign(m_in.size(), 0);
	m_bank.assign(m_in.size(), -1);
	m_notes.prepare(sampleRate, proone::PatternPlayer::late(sampleRate));
	m_player.prepare(sampleRate);
	m_player.reset();
	m_bankNow = -1;
	m_follow.prepare(sampleRate, kClockSeconds * sampleRate);
	setLatencySamples(juce::roundToInt(m_machine.voice().latencySamples() + kLatencySeconds * sampleRate));
}

void ProOneProcessor::setKey(int key, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({key, down});
}

void ProOneProcessor::setWheels(double pitch, double mod)
{
	m_pitchWheel = juce::jlimit(-1.0, 1.0, pitch);
	m_modWheel = juce::jlimit(0.0, 1.0, mod);
}

void ProOneProcessor::setPowered(bool on)
{
	if (on != m_powered.load()) {
		m_powered = on;
		m_powerChange = true;
	}
}

// Every key MIDI holds.
void ProOneProcessor::letGo()
{
	for (int k = 0; k < proone::Board::kKeys; ++k) {
		m_midiHeld[size_t(k)] = 0;
		if (!m_panelHeld[size_t(k)])
			m_machine.setKey(k, false);
	}
}

void ProOneProcessor::handleMidi(const juce::MidiMessage &m)
{
	if (m.isNoteOn()) {
		const int k = keyForNote(m.getNoteNumber());
		if (m_midiHeld[size_t(k)]++ == 0 && !m_panelHeld[size_t(k)])
			m_machine.setKey(k, true);
	} else if (m.isNoteOff()) {
		const int k = keyForNote(m.getNoteNumber());
		if (m_midiHeld[size_t(k)] > 0 && --m_midiHeld[size_t(k)] == 0 && !m_panelHeld[size_t(k)])
			m_machine.setKey(k, false);
	} else if (m.isAllNotesOff() || m.isAllSoundOff())
		letGo();
	else if (m.isPitchWheel())
		m_pitchWheel = juce::jlimit(-1.0, 1.0, (m.getPitchWheelValue() - 8192) / 8191.0);
	else if (m.isControllerOfType(1))
		m_modWheel = m.getControllerValue() / 127.0;
}

proone::Controls ProOneProcessor::played() const
{
	auto c = controls();
	if (m_byNotes)
		c.seq = m_bankNow < 0 ? proone::SeqBank::Off : m_bankNow == 0 ? proone::SeqBank::Seq1 : proone::SeqBank::Seq2;
	c.record = c.record && !m_byNotes && (m_leaving <= m_recordSeen || c.seq == proone::SeqBank::Off);
	return c;
}

// SYNC: PATTERN: a block of the clock and the bank switch, from its notes.
void ProOneProcessor::playNotes(const juce::MidiBuffer &midi, int n, double steps)
{
	m_notes.block(getPlayHead(), n, isNonRealtime(), std::max(0.1, m_machine.voice().probe().lfoHz) * 60 / steps);
	auto it = midi.cbegin();
	for (int i = 0; i < n; ++i) {
		for (; it != midi.cend() && (*it).samplePosition <= i; ++it) {
			if ((*it).numBytes > 3)
				continue;
			const auto m = (*it).getMessage();
			if (m.isNoteOn())
				m_notes.on(m.getNoteNumber());
			else if (m.isNoteOff())
				m_notes.off(m.getNoteNumber());
			else if (m.isAllNotesOff() || m.isAllSoundOff())
				m_notes.allOff();
		}
		using Do = lemus::PatternNotes::Do;
		const auto &firmware = m_machine.firmware();
		const auto what = m_notes.next(i);
		if (what == Do::Stop)
			m_player.stop(m_notes.place());
		else if (what != Do::Nothing && m_player.play(firmware, m_notes.pattern(), what == Do::Change, m_notes.place(), m_notes.per(), m_notes.tail()))
			m_notes.starts();
		m_player.drive(firmware, m_notes.place(), steps);
		m_clk[size_t(i)] = m_player.clock() ? 1 : 0;
		m_bank[size_t(i)] = int8_t(m_player.bank());
	}
}

void ProOneProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	if (m_powerChange.exchange(false)) {
		if (m_powered)
			m_machine.powerOn();
		else
			m_machine.powerOff();
		m_notes.reset();
		m_player.reset();
		m_bankNow = -1;
	}
	if (const bool byNotes = patterns(); byNotes != m_byNotes) {
		m_byNotes = byNotes;
		m_notes.reset();
		m_player.reset();
		m_bankNow = -1;
		// A bank switched on with RECORD on clears it, so RECORD comes back once the CPU has seen the bank, and then the clock.
		m_recordSeen = int(0.01 * m_rate);
		m_leaving = byNotes ? 0 : 3 * m_recordSeen;
		letGo();
	}
	if (m_haveRam) {
		const juce::SpinLock::ScopedTryLockType lock(m_ramLock);
		if (lock.isLocked()) {
			m_machine.loadRam(m_pendingRam, m_pendingSwitches);
			m_haveRam = false;
		}
	}
	if (m_settle.exchange(false) && m_rate > 0) {
		// A session loads as a unit that has been on a while at its settings: the circuit at the
		// session's operating point (the mixer is DC-coupled into the filter), not stepping there
		// from the old one in the first blocks (a thump where DRONE holds the VCA open). Here, in
		// the audio thread at a block's start: the Lemus shell runs this processBlock under its own
		// lock, not this processor's.
		m_notes.reset(); // saved while a note played a sequence: that note isn't held any more
		m_player.reset();
		m_bankNow = -1;
		m_machine.setControls(played());
		m_machine.setWheels(wheels());
		m_machine.prepare(m_rate);
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_queueLock);
		if (lock.isLocked()) {
			for (const auto &e : m_queue) {
				m_panelHeld[size_t(e.key)] = e.down;
				if (m_midiHeld[size_t(e.key)] == 0)
					m_machine.setKey(e.key, e.down);
			}
			m_queue.clear();
		}
	}
	const bool record = controls().record;
	const int leaving = m_leaving > 0 && record ? n : m_leaving; // (no clock until that sample; with RECORD on, in whole blocks)
	m_machine.setControls(played());
	m_leaving = std::max(record && m_leaving > m_recordSeen ? m_recordSeen : 0, m_leaving - n);
	m_machine.setWheels(wheels());

	// AUDIO IN: the DAW's side-chain is the cable. It goes in when the host has the bus on and
	// sound first comes in, and stays in (silence or not) until the host turns the bus off. Bus on
	// alone isn't enough: AU hosts (Logic, GarageBand) keep it on with nothing routed, and the plug
	// cuts the noise off and makes AGATE the clock. In, the jack takes the side-chain (its channels
	// mixed). A NaN or infinite sample from the host is taken as silence before it reaches the
	// circuit: in the filter's state it would silence the machine until a reset (RULES.md). In the
	// standalone app the switch is the cable: in while it is on, whatever comes down it (the app's bus
	// goes on with it), so ON cuts the noise off at once and OFF is the jack empty, as before.
	const float *in = nullptr;
	const auto *bus = getBus(true, 0);
	const int chans = bus != nullptr && bus->isEnabled() ? juce::jmin(getTotalNumInputChannels(), buffer.getNumChannels()) : 0;
	if (chans == 0)
		m_audioIn = false;
	else if (!m_audioIn.load())
		for (int ch = 0; ch < chans && !m_audioIn.load(); ++ch) {
			const auto range = juce::FloatVectorOperations::findMinAndMax(buffer.getReadPointer(ch), n);
			if (range.getStart() != 0.0f || range.getEnd() != 0.0f)
				m_audioIn = true;
		}
	if (m_audioIn.load() || standaloneInputOn()) {
		if (int(m_in.size()) < n)
			m_in.assign(size_t(n), 0.0f);
		std::fill(m_in.begin(), m_in.begin() + n, 0.0f);
		for (int ch = 0; ch < chans; ++ch)
			for (int i = 0; i < n; ++i) {
				const float x = buffer.getSample(ch, i);
				m_in[size_t(i)] += std::isfinite(x) ? x / float(chans) : 0.0f;
			}
		in = m_in.data();
	}
	proone::Jacks jacks;
	jacks.extAudio = in != nullptr;
	const bool synced = this->synced() && !m_byNotes;
	jacks.clkIn = synced || m_byNotes || leaving;
	m_machine.setJacks(jacks);
	m_follow.block(getPlayHead(), n, synced && m_powered, isNonRealtime());
	const uint8_t *clk = nullptr;
	if (jacks.clkIn) {
		if (int(m_clk.size()) < n) {
			m_clk.resize(size_t(n));
			m_bank.resize(size_t(n));
		}
		static constexpr double kSteps[] = {1, 2, 3, 4, 6, 8}; // a quarter note, by Sync Clock's choices
		const double steps = kSteps[juce::jlimit(0, 5, juce::roundToInt(m_syncClock->load()))];
		if (m_byNotes)
			playNotes(midi, n, steps);
		else // (low until the CPU has seen the switches: no step after the last note's)
			for (int i = 0; i < n; ++i)
				m_clk[size_t(i)] = synced && m_stepClock.high(m_follow, i, steps, m_rate) && i >= leaving ? 1 : 0;
		clk = m_clk.data();
	}
	const auto render = [&](float *out, int from, int to) {
		while (from < to) { // up to where the hand turns the bank switch
			int until = to;
			if (m_byNotes) {
				if (m_bank[size_t(from)] != m_bankNow) {
					m_bankNow = m_bank[size_t(from)];
					m_machine.setControls(played());
				}
				until = int(std::find_if(m_bank.begin() + from, m_bank.begin() + to, [this](int8_t b) { return b != m_bankNow; }) - m_bank.begin());
			}
			m_machine.render(out + from, until - from, in != nullptr ? in + from : nullptr, clk != nullptr ? clk + from : nullptr);
			from = until;
		}
	};

	// MIDI at its sample positions
	auto *out = buffer.getWritePointer(0);
	int pos = 0;
	for (const auto event : midi) {
		const int at = juce::jlimit(0, n, event.samplePosition);
		if (at > pos) {
			render(out, pos, at);
			pos = at;
		}
		if (event.numBytes <= 3) // (a SysEx is none of its own, and a MidiMessage of one takes memory)
			if (const auto m = event.getMessage(); !m_byNotes || !(m.isNoteOnOrOff() || m.isAllNotesOff() || m.isAllSoundOff()))
				handleMidi(m);
	}
	if (pos < n)
		render(out, pos, n);
	midi.clear();
	for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
		buffer.copyFrom(ch, 0, buffer, 0, 0, n);
	m_asleep.store(m_machine.asleep(), std::memory_order_relaxed);

	{
		const juce::SpinLock::ScopedTryLockType lock(m_ramLock);
		if (lock.isLocked())
			m_machine.saveRam(m_ramCopy);
	}
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (lock.isLocked()) {
		for (int k = 0; k < proone::Board::kKeys; ++k)
			m_display.keys[size_t(k)] = m_machine.key(k);
		m_display.gate = m_machine.board().gate();
		m_display.pattern = m_bankNow;
		m_display.probe = m_machine.voice().probe();
	}
}

ProOneProcessor::Display ProOneProcessor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *ProOneProcessor::createEditor() { return new ProOneEditor(*this); }

void ProOneProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	state.setProperty("powered", m_powered.load(), nullptr);
	state.setProperty("pitchWheel", m_pitchWheel.load(), nullptr); // the wheels where they stand
	state.setProperty("modWheel", m_modWheel.load(), nullptr);
	std::vector<uint8_t> ram;
	{
		const juce::SpinLock::ScopedLockType lock(m_ramLock);
		ram = m_haveRam ? m_pendingRam : m_ramCopy;
	}
	if (ram.empty())
		ram = m_machine.saveRam(); // no audio has run yet: the machine is ours
	if (m_powered.load())
		state.setProperty("ram", juce::var(juce::MemoryBlock(ram.data(), ram.size())), nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void ProOneProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	const bool powered = state.getProperty("powered", true);
	std::vector<uint8_t> ram;
	if (auto *block = state.getProperty("ram").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		ram.assign(p, p + block->getSize());
	}
	setWheels(double(state.getProperty("pitchWheel", 0.0)), double(state.getProperty("modWheel", 0.0)));
	state.removeProperty("pitchWheel", nullptr);
	state.removeProperty("modWheel", nullptr);
	state.removeProperty("ram", nullptr);
	state.removeProperty("powered", nullptr);
	state.removeProperty("audioIn", nullptr); // the cable a click put in, before the DAW's routing did
	state.removeProperty("model", nullptr);
	const bool hasSync = state.getChildWithProperty("id", "sync").isValid(), hasPatterns = state.getChildWithProperty("id", "patterns").isValid();
	m_params.replaceState(state);
	if (!hasPatterns)
		m_params.getParameter("patterns")->setValueNotifyingHost(0.0f);
	if (!hasSync || standaloneApp()) // saved before it had SYNC; and the app has no transport to follow
		m_params.getParameter("sync")->setValueNotifyingHost(0.0f);
	setPowered(powered);
	if (!ram.empty()) {
		const juce::SpinLock::ScopedLockType lock(m_ramLock);
		m_pendingRam = ram;
		m_ramCopy = ram;
		m_pendingSwitches = proone::Machine::switchBits(controls());
		m_haveRam = true;
	}
	m_settle = true;
}
