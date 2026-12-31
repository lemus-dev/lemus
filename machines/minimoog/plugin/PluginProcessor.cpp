#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>
#include <string>

namespace {
using Id = MinimoogProcessor::Id;

// The panel's dials: 0-10 on most knobs, -5..+5 on CUTOFF FREQUENCY and TUNE, -7..+7 on the
// OSCILLATOR-2/3 FREQUENCY knobs (semitones, as the dials print them).
juce::String dial10(float v) { return juce::String(v * 10.0f, 2); }
juce::String dial5(float v) { return juce::String((v - 0.5f) * 10.0f, 2); }
juce::String dial7(float v) { return juce::String((v - 0.5f) * 14.0f, 2); }

const juce::StringArray kRanges{"LO", "32'", "16'", "8'", "4'", "2'"};
const juce::StringArray kWaves12{"Triangle", "Shark tooth", "Sawtooth", "Square", "Wide rectangle", "Narrow rectangle"};
const juce::StringArray kWaves3{"Triangle", "Reverse sawtooth", "Sawtooth", "Square", "Wide rectangle", "Narrow rectangle"};

bool sameControls(const minimoog::Controls &a, const minimoog::Controls &b)
{
	return a.tune == b.tune && a.glide == b.glide && a.modMix == b.modMix && a.oscMod == b.oscMod &&
	       a.osc3Kbd == b.osc3Kbd && a.range == b.range && a.wave == b.wave && a.freq2 == b.freq2 &&
	       a.freq3 == b.freq3 && a.vol == b.vol && a.on == b.on && a.volNoise == b.volNoise && a.volExt == b.volExt &&
	       a.onNoise == b.onNoise && a.onExt == b.onExt && a.noisePink == b.noisePink && a.cutoff == b.cutoff &&
	       a.emphasis == b.emphasis && a.amount == b.amount && a.filterMod == b.filterMod && a.kbd1 == b.kbd1 &&
	       a.kbd2 == b.kbd2 && a.fAttack == b.fAttack && a.fDecay == b.fDecay && a.fSustain == b.fSustain &&
	       a.lAttack == b.lAttack && a.lDecay == b.lDecay && a.lSustain == b.lSustain && a.volume == b.volume &&
	       a.mainOut == b.mainOut && a.a440 == b.a440 && a.decay == b.decay && a.glideOn == b.glideOn &&
	       a.phones == b.phones && a.phonesToExt == b.phonesToExt;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout MinimoogProcessor::createLayout()
{
	using namespace juce;
	auto number = [](const String &t) { return t.retainCharacters("-+.0123456789").getFloatValue(); };
	auto knob = [number](const char *id, const String &name, float def) {
		return std::make_unique<AudioParameterFloat>(
			ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 1.0f, 0.0f), def,
			AudioParameterFloatAttributes()
				.withStringFromValueFunction([](float v, int) { return dial10(v); })
				.withValueFromStringFunction([number](const String &t) { return jlimit(0.0f, 1.0f, number(t) / 10.0f); }));
	};
	auto knobCentred = [number](const char *id, const String &name, float span, String (*text)(float)) {
		return std::make_unique<AudioParameterFloat>(
			ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.5f,
			AudioParameterFloatAttributes()
				.withStringFromValueFunction([text](float v, int) { return text(v); })
				.withValueFromStringFunction([number, span](const String &t) { return jlimit(0.0f, 1.0f, number(t) / span + 0.5f); }));
	};
	auto choice = [](const char *id, const String &name, const StringArray &items, int def) {
		return std::make_unique<AudioParameterChoice>(ParameterID{id, 1}, name, items, def);
	};
	auto rocker = [](const char *id, const String &name, bool def) {
		return std::make_unique<AudioParameterBool>(ParameterID{id, 1}, name, def);
	};
	std::vector<std::unique_ptr<RangedAudioParameter>> p;
	// CONTROLLERS
	p.push_back(knobCentred(Id::tune, "Tune", 10.0f, dial5));
	p.push_back(knob(Id::glide, "Glide", 0.0f));
	p.push_back(knob(Id::modMix, "Modulation Mix", 0.0f));
	p.push_back(rocker(Id::oscMod, "Oscillator Modulation", false));
	p.push_back(rocker(Id::osc3Control, "Osc 3 Control", true));
	// OSCILLATOR BANK
	p.push_back(choice(Id::range1, "Osc 1 Range", kRanges, 3));
	p.push_back(choice(Id::range2, "Osc 2 Range", kRanges, 3));
	p.push_back(choice(Id::range3, "Osc 3 Range", kRanges, 3));
	p.push_back(knobCentred(Id::freq2, "Osc 2 Frequency", 14.0f, dial7));
	p.push_back(knobCentred(Id::freq3, "Osc 3 Frequency", 14.0f, dial7));
	p.push_back(choice(Id::wave1, "Osc 1 Waveform", kWaves12, 2));
	p.push_back(choice(Id::wave2, "Osc 2 Waveform", kWaves12, 2));
	p.push_back(choice(Id::wave3, "Osc 3 Waveform", kWaves3, 2));
	// MIXER
	p.push_back(knob(Id::vol1, "Osc 1 Volume", 1.0f));
	p.push_back(rocker(Id::on1, "Osc 1 On", true));
	p.push_back(knob(Id::volExt, "External Input Volume", 0.0f));
	p.push_back(rocker(Id::onExt, "External Input On", false));
	p.push_back(knob(Id::vol2, "Osc 2 Volume", 0.0f));
	p.push_back(rocker(Id::on2, "Osc 2 On", false));
	p.push_back(knob(Id::volNoise, "Noise Volume", 0.0f));
	p.push_back(rocker(Id::onNoise, "Noise On", false));
	p.push_back(choice(Id::noise, "Noise", {"White", "Pink"}, 0));
	p.push_back(knob(Id::vol3, "Osc 3 Volume", 0.0f));
	p.push_back(rocker(Id::on3, "Osc 3 On", false));
	// MODIFIERS
	p.push_back(rocker(Id::filterMod, "Filter Modulation", false));
	p.push_back(rocker(Id::kbd1, "Keyboard Control 1", false));
	p.push_back(rocker(Id::kbd2, "Keyboard Control 2", false));
	p.push_back(knobCentred(Id::cutoff, "Cutoff Frequency", 10.0f, dial5));
	p.push_back(knob(Id::emphasis, "Emphasis", 0.0f));
	p.push_back(knob(Id::amount, "Amount of Contour", 0.0f));
	p.push_back(knob(Id::fAttack, "Filter Attack Time", 0.0f));
	p.push_back(knob(Id::fDecay, "Filter Decay Time", 0.4f));
	p.push_back(knob(Id::fSustain, "Filter Sustain Level", 0.5f));
	p.push_back(knob(Id::lAttack, "Loudness Attack Time", 0.0f));
	p.push_back(knob(Id::lDecay, "Loudness Decay Time", 0.4f));
	p.push_back(knob(Id::lSustain, "Loudness Sustain Level", 1.0f));
	// OUTPUT
	p.push_back(knob(Id::volume, "Volume", 0.7f));
	p.push_back(rocker(Id::mainOut, "Main Output", true));
	p.push_back(rocker(Id::a440, "A-440", false));
	// PHONES VOLUME sets the headphone amplifier's level only: the plugin's output is HIGH OUTPUT.
	p.push_back(knob(Id::phones, "Phones Volume", 0.5f));
	p.push_back(rocker(Id::power, "Power", true));
	// Not a panel control: a cable from PHONES into EXT SIGNAL INPUT (the feedback patch).
	p.push_back(rocker(Id::phonesToExt, "Phones to Ext. Signal Cable", false));
	// LEFT-HAND CONTROLLER: named as the mixer's ON rockers are ("Glide" alone is the knob)
	p.push_back(rocker(Id::decay, "Decay On", false));
	p.push_back(rocker(Id::glideOn, "Glide On", false));
	return {p.begin(), p.end()};
}

MinimoogProcessor::MinimoogProcessor(lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
	                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)
	                     .withInput("INPUT EXT. SIGNAL", juce::AudioChannelSet::stereo(), false)),
	  m_params(*this, nullptr, "MINIMOOG", createLayout()), m_artwork(std::move(artwork))
{
	m_queue.reserve(64);
	const char *const ids[kParams] = {
		Id::tune, Id::glide, Id::modMix, Id::oscMod, Id::osc3Control, Id::range1, Id::range2, Id::range3, Id::wave1, Id::wave2,
		Id::wave3, Id::freq2, Id::freq3, Id::vol1, Id::vol2, Id::vol3, Id::volExt, Id::volNoise, Id::on1, Id::on2, Id::on3,
		Id::onExt, Id::onNoise, Id::noise, Id::filterMod, Id::kbd1, Id::kbd2, Id::cutoff, Id::emphasis, Id::amount,
		Id::fAttack, Id::fDecay, Id::fSustain, Id::lAttack, Id::lDecay, Id::lSustain, Id::volume, Id::mainOut, Id::a440,
		Id::phones, Id::power, Id::phonesToExt, Id::decay, Id::glideOn};
	for (int k = 0; k < kParams; ++k) {
		m_value[size_t(k)] = m_params.getRawParameterValue(ids[k]);
		jassert(m_value[size_t(k)] != nullptr);
	}
	// Each instance its own unit: its own hiss and drift (Board::setSeed), a new seed at each
	// power-on. fixedSeeds(true) or MOOG_SEED=0 (the tools, the host test): the fixed streams, so
	// renders repeat.
	if (const char *e = std::getenv("MOOG_SEED"); s_fixedSeeds.load() || (e != nullptr && std::string(e) == "0")) {
		m_fixedSeeds = true;
	} else {
		std::random_device rd;
		m_seedState = (uint64_t(rd()) << 32) ^ rd() ^ uint64_t(reinterpret_cast<uintptr_t>(this));
	}
}

lemus::ArtworkSpec MinimoogProcessor::artworkSpec()
{
	// The places: docs/panel.json's logo boxes on the nameplate (deck millimetres), by their marks'
	// ids. The panel is drawn at up to 7.2 px/mm (HardwareView's 1.8, a window twice the size, a
	// Retina screen).
	return {"minimoog.svg",
	        nullptr,
	        {{"maker", "moog", "Moog logo", 51.5f, 16.5f},
	         {"company", "music_inc", "MUSIC INC.", 23.0f, 3.4f},
	         {"name", "minimoog", "minimoog logotype", 46.8f, 9.7f}},
	        7.2f,
	        "mo-mono-mmd"};
}

bool MinimoogProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	// INPUT EXT. SIGNAL, the side-chain: off, mono or stereo
	for (const auto &set : layouts.inputBuses)
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;
	return true;
}

minimoog::Controls MinimoogProcessor::currentControls() const
{
	minimoog::Controls c;
	c.tune = value(pTune);
	c.glide = value(pGlide);
	c.modMix = value(pModMix);
	c.oscMod = on(pOscMod);
	c.osc3Kbd = on(pOsc3Control);
	c.range = {choice(pRange1), choice(pRange2), choice(pRange3)};
	c.wave = {choice(pWave1), choice(pWave2), choice(pWave3)};
	c.freq2 = value(pFreq2);
	c.freq3 = value(pFreq3);
	c.vol = {value(pVol1), value(pVol2), value(pVol3)};
	c.on = {on(pOn1), on(pOn2), on(pOn3)};
	c.volNoise = value(pVolNoise);
	c.volExt = value(pVolExt);
	c.onNoise = on(pOnNoise);
	c.onExt = on(pOnExt);
	c.noisePink = choice(pNoise) == 1;
	c.cutoff = value(pCutoff);
	c.emphasis = value(pEmphasis);
	c.amount = value(pAmount);
	c.filterMod = on(pFilterMod);
	c.kbd1 = on(pKbd1);
	c.kbd2 = on(pKbd2);
	c.fAttack = value(pFAttack);
	c.fDecay = value(pFDecay);
	c.fSustain = value(pFSustain);
	c.lAttack = value(pLAttack);
	c.lDecay = value(pLDecay);
	c.lSustain = value(pLSustain);
	c.volume = value(pVolume);
	c.mainOut = on(pMainOut);
	c.a440 = on(pA440);
	c.decay = on(pDecay);
	c.glideOn = on(pGlideOn);
	c.phones = value(pPhones);
	c.phonesToExt = on(pPhonesToExt);
	// c.hiss and c.drift stay on: the circuits' own noise and the oscillators' drift always run, as
	// on the unit (no settings)
	return c;
}

MinimoogProcessor::~MinimoogProcessor()
{
	if (m_coldThread.joinable()) {
		{
			const std::lock_guard<std::mutex> lock(m_coldMutex);
			m_coldQuit = true;
		}
		m_coldWake.notify_one();
		m_coldThread.join();
	}
}

void MinimoogProcessor::coldLoop()
{
	std::unique_lock<std::mutex> lock(m_coldMutex);
	for (;;) {
		// (a wake-up the audio thread's notify missed comes within a second; switched on before
		// that, the power-on runs on the audio thread, as it did)
		m_coldWake.wait_for(lock, std::chrono::seconds(1),
		                    [this] { return m_coldQuit || m_cold.load(std::memory_order_acquire) == kColdAsked; });
		if (m_coldQuit)
			return;
		int s = kColdAsked;
		if (!m_cold.compare_exchange_strong(s, kColdWorking, std::memory_order_acq_rel))
			continue;
		lock.unlock();
		m_board.reset();
		m_cold.store(kColdReady, std::memory_order_release);
		lock.lock();
	}
}

void MinimoogProcessor::askColdStart()
{
	if (!m_coldThread.joinable())
		return;
	m_cold.store(kColdAsked, std::memory_order_release);
	const std::unique_lock<std::mutex> lock(m_coldMutex, std::try_to_lock); // never waits
	m_coldWake.notify_one();
}

bool MinimoogProcessor::takeColdStart()
{
	int s = kColdAsked;
	if (m_cold.compare_exchange_strong(s, kColdIdle, std::memory_order_acq_rel))
		return false; // not started: the board is still this thread's
	while (s == kColdWorking) { // switched on again within its time: it is nearly done
		std::this_thread::yield();
		s = m_cold.load(std::memory_order_acquire);
	}
	if (s != kColdReady)
		return false;
	m_cold.store(kColdIdle, std::memory_order_relaxed);
	return true;
}

void MinimoogProcessor::waitColdIdle()
{
	int s = m_cold.load(std::memory_order_acquire);
	while (s == kColdAsked && !m_cold.compare_exchange_weak(s, kColdIdle, std::memory_order_acq_rel)) {
	}
	while (s == kColdWorking) {
		std::this_thread::yield();
		s = m_cold.load(std::memory_order_acquire);
	}
	m_cold.store(kColdIdle, std::memory_order_release);
}

void MinimoogProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	waitColdIdle();
	if (!m_coldThread.joinable())
		m_coldThread = std::thread([this] { coldLoop(); });
	m_rate = sampleRate;
	m_in.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	m_hostPlugged = false;
	m_board.setHostIn(false);
	m_board.setControls(currentControls());
	reseed();
	m_board.prepare(sampleRate);
	// A new instance (a plugin load, a session's) is a unit that has been on a while: prepare() has
	// every circuit at its operating point. Only the POWER rocker, off and on, switches it on
	// (processBlock: the thump, the oscillators' pitch coming in), as on the other machines.
	m_poweredOn = true;
	m_midiHeld.fill(0);
	m_panelHeld.fill(false);
	m_keysDown = 0;
	m_lastBend = m_lastMod = -1;
	m_haveControls = false;
	wake();
}

void MinimoogProcessor::setKey(int key, bool down)
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({key, down});
}

void MinimoogProcessor::setPitchWheel(double w) { m_uiBend = w < 0 ? -1.0 : juce::jlimit(0.0, 1.0, w); }
void MinimoogProcessor::setModWheel(double w) { m_uiMod = w < 0 ? -1.0 : juce::jlimit(0.0, 1.0, w); }

// A raw event from the DAW as a whole channel message: as many bytes as its status takes, each data byte under 128. A
// note cut short, or with a byte over 127, made JUCE's accessors read what isn't there, and a note number over 127 went
// past the 128 notes of m_midiHeld (card #282). A SysEx is none of its own, and a MidiMessage of one takes memory.
static bool wholeChannelMessage(const uint8_t *d, int size)
{
	return size > 0 && d[0] >= 0x80 && d[0] < 0xf0 && size == juce::MidiMessage::getMessageLengthFromFirstByte(d[0]) &&
	       std::all_of(d + 1, d + size, [](uint8_t b) { return b < 0x80; });
}

void MinimoogProcessor::handleMidi(const juce::MidiMessage &m)
{
	if (m.isNoteOn()) {
		const int note = m.getNoteNumber();
		if (m_midiHeld[size_t(note)]++ == 0) {
			m_board.keyDown(note - minimoog::kLowKeyNote);
			++m_keysDown;
		}
		wake();
	} else if (m.isNoteOff()) {
		const int note = m.getNoteNumber();
		if (m_midiHeld[size_t(note)] > 0 && --m_midiHeld[size_t(note)] == 0) {
			m_board.keyUp(note - minimoog::kLowKeyNote);
			--m_keysDown;
		}
	} else if (m.isAllNotesOff() || m.isAllSoundOff()) {
		for (int n = 0; n < 128; ++n)
			if (m_midiHeld[size_t(n)] > 0) {
				m_midiHeld[size_t(n)] = 0;
				m_board.keyUp(n - minimoog::kLowKeyNote);
				--m_keysDown;
			}
	} else if (m.isPitchWheel()) {
		// MIDI moves the wheel: it takes it back from the panel
		m_midiBend = juce::jlimit(0.0, 1.0, m.getPitchWheelValue() / 16383.0);
		m_uiBend = -1.0;
	} else if (m.isControllerOfType(1)) {
		m_midiMod = m.getControllerValue() / 127.0;
		m_uiMod = -1.0;
	}
}

std::atomic<bool> MinimoogProcessor::s_fixedSeeds{false};

// A new seed for the board's random streams and the sleep's hiss (splitmix64; none with MOOG_SEED=0)
void MinimoogProcessor::reseed()
{
	if (m_fixedSeeds)
		return;
	uint64_t z = (m_seedState += 0x9e3779b97f4a7c15ull);
	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
	z ^= z >> 31;
	m_board.setSeed(z | 1);
	m_hissSeed = uint32_t(z >> 32) | 1u;
}

// Asleep: white Gaussian noise at the board's measured floor (the filter board's hiss with the VCA
// closed is white across the audio band), cheap: xorshift32 and Box-Muller.
void MinimoogProcessor::sleepHiss(float *out, int n)
{
	auto uniform = [this] {
		m_hissSeed ^= m_hissSeed << 13;
		m_hissSeed ^= m_hissSeed >> 17;
		m_hissSeed ^= m_hissSeed << 5;
		return (double(m_hissSeed) + 1.0) * (1.0 / 4294967296.0);
	};
	for (int i = 0; i < n; i += 2) {
		const double r = m_sleepHiss * std::sqrt(-2.0 * std::log(uniform())), a = 6.283185307179586 * uniform();
		out[i] = float(r * std::cos(a));
		if (i + 1 < n)
			out[i + 1] = float(r * std::sin(a));
	}
}

void MinimoogProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const int channels = buffer.getNumChannels();

	// INPUT EXT. SIGNAL: what the host routes to the side-chain (its channels mixed), read only while
	// the host has the bus on, and before the output is written over it (the buffer is shared)
	const auto *bus = getBus(true, 0);
	const int inChannels = bus != nullptr && bus->isEnabled() ? juce::jmin(getTotalNumInputChannels(), channels) : 0;
	// the DAW's cable (the bar's EXT IN lit, REAR's blue cable): in once sound comes in, held through
	// silence, out when the host turns the bus off. The bus on alone isn't enough: AU hosts (Logic,
	// GarageBand) keep it on with nothing routed. The sound doesn't depend on it.
	if (inChannels == 0)
		m_hostIn.store(false, std::memory_order_relaxed);
	else if (!m_hostIn.load(std::memory_order_relaxed))
		for (int ch = 0; ch < inChannels; ++ch) {
			const auto range = juce::FloatVectorOperations::findMinAndMax(buffer.getReadPointer(ch), n);
			if (range.getStart() != 0.0f || range.getEnd() != 0.0f) {
				m_hostIn.store(true, std::memory_order_relaxed);
				break;
			}
		}
	const float *in = nullptr;
	float inPeak = 0;
	if (inChannels > 0) {
		if (int(m_in.size()) < n)
			m_in.assign(size_t(n), 0.0f);
		std::fill(m_in.begin(), m_in.begin() + n, 0.0f);
		for (int ch = 0; ch < inChannels; ++ch)
			for (int i = 0; i < n; ++i)
				m_in[size_t(i)] += buffer.getSample(ch, i) / float(inChannels);
		inPeak = juce::FloatVectorOperations::findMaximum(m_in.data(), n);
		inPeak = std::max(inPeak, -juce::FloatVectorOperations::findMinimum(m_in.data(), n));
		in = m_in.data();
	}

	if (!on(pPower)) {
		// switched off: no output; switched on again, a power-on. Nothing touches the board meanwhile
		// (no MIDI, keys, wheels or controls reach it): the cold-start thread works out the power-on's
		// operating points.
		if (m_poweredOn) {
			m_poweredOn = false;
			m_board.allKeysUp();
			askColdStart();
		}
		buffer.clear();
		m_midiHeld.fill(0);
		m_keysDown = 0;
		return;
	}
	if (!m_poweredOn) {
		const bool prepared = takeColdStart();
		reseed();
		if (prepared) {
			m_board.powerOnPrepared();
			++m_preparedPowerOns;
		} else {
			m_board.powerOn();
		}
		m_poweredOn = true;
		wake();
	}
	const auto controls = currentControls();
	if (!m_haveControls || !sameControls(controls, m_lastControls)) {
		m_lastControls = controls;
		m_haveControls = true;
		m_board.setControls(controls);
		wake();
	}
	// a plug in INPUT EXT. SIGNAL (the cable from PHONES wins: Board::setHostIn); the host's audio
	// coming in keeps the board awake while it reaches the pre-amplifier (EXTERNAL INPUT VOLUME up,
	// the cable out): the OVERLOAD lamp, and what leaks through the closed VCA
	if ((inChannels > 0) != m_hostPlugged) {
		m_hostPlugged = inChannels > 0;
		m_board.setHostIn(m_hostPlugged);
		wake();
	}
	const bool inLive = inPeak > 1e-6f && !controls.phonesToExt && controls.volExt > 0;
	if (inLive)
		wake();
	{
		const juce::SpinLock::ScopedLockType lock(m_queueLock);
		for (const auto &e : m_queue) {
			if (e.key < 0 || e.key >= minimoog::kKeys || m_panelHeld[size_t(e.key)] == e.down)
				continue;
			m_panelHeld[size_t(e.key)] = e.down;
			if (e.down) {
				m_board.keyDown(e.key);
				++m_keysDown;
			} else {
				m_board.keyUp(e.key);
				--m_keysDown;
			}
			wake();
		}
		m_queue.clear();
	}

	auto wheels = [this] {
		const double bend = m_uiBend >= 0 ? m_uiBend.load() : m_midiBend;
		const double mod = m_uiMod >= 0 ? m_uiMod.load() : m_midiMod;
		if (bend != m_lastBend) {
			m_lastBend = bend;
			m_board.setPitchWheel(bend);
			wake();
		}
		if (mod != m_lastMod) {
			m_lastMod = mod;
			m_board.setModWheel(mod);
			wake();
		}
	};
	wheels();

	auto *out = buffer.getWritePointer(0);
	auto render = [&](int from, int to) {
		if (to <= from)
			return;
		if (m_asleep) {
			m_board.idle(to - from); // the drift goes on
			if (m_sleepHiss > 0)
				sleepHiss(out + from, to - from);
			else
				juce::FloatVectorOperations::clear(out + from, to - from);
			return;
		}
		m_board.render(out + from, to - from, in != nullptr ? in + from : nullptr);
		// Sleep: no key down, the contours at rest and the output at the floor for 0.1 s: the filter
		// board's hiss with the VCA closed (67 uV rms at HIGH OUTPUT at VOLUME 10, in proportion to
		// VOLUME, none with MAIN OUTPUT off; docs/model.md, "Noise"). The oscillators bleed through
		// the closed VCA at about -101 to -121 dBFS (the mixer's levels), under it.
		if (!m_idleSleep || m_keysDown > 0 || m_board.poweringOn() || inLive) {
			m_quiet = 0;
			m_quietSumSq = 0;
			return;
		}
		const int count = to - from;
		double sumSq = 0;
		float peak = 0;
		for (int i = from; i < to; ++i) {
			sumSq += double(out[i]) * out[i];
			peak = std::max(peak, std::abs(out[i]));
		}
		const double floor = m_lastControls.mainOut ? 67e-6 / minimoog::Board::kVoltsFullScale * m_lastControls.volume : 0.0;
		const double limit = std::max(1.4 * floor, 70e-6 / minimoog::Board::kVoltsFullScale);
		// a short chunk's rms is too rough a measure: its peak against the floor's crest
		const bool loud = count >= 64 ? std::sqrt(sumSq / count) > limit : peak > float(6 * limit);
		// the contours at rest: neither has moved 1 mV since the quiet window began
		const double fout = m_board.filterContour(), lout = m_board.loudnessContour();
		if (m_quiet == 0) {
			m_quietFout = fout;
			m_quietLout = lout;
		}
		const bool settled = std::abs(fout - m_quietFout) < 1e-3 && std::abs(lout - m_quietLout) < 1e-3 && !m_lastControls.a440;
		if (loud || !settled) {
			m_quiet = 0;
			m_quietSumSq = 0;
		} else {
			m_quiet += count;
			m_quietSumSq += sumSq;
		}
		if (m_quiet > int(0.1 * m_rate)) {
			m_asleep = true;
			// the hiss runs on at the floor just measured
			m_sleepHiss = std::sqrt(m_quietSumSq / m_quiet);
		}
	};
	int done = 0;
	for (const auto meta : midi) {
		const int at = juce::jlimit(0, n, meta.samplePosition);
		render(done, at);
		done = std::max(done, at);
		if (wholeChannelMessage(meta.data, meta.numBytes))
			handleMidi(meta.getMessage());
		wheels();
	}
	render(done, n);
	for (int ch = 1; ch < channels; ++ch)
		buffer.copyFrom(ch, 0, buffer, 0, 0, n);

	const float peak = buffer.getMagnitude(0, 0, n);
	m_peak = std::max(peak, m_peak * 0.9f);
	Snapshot s;
	for (int k = 0; k < minimoog::kKeys; ++k)
		s.keys[size_t(k)] = m_panelHeld[size_t(k)] || m_midiHeld[size_t(k + minimoog::kLowKeyNote)] > 0;
	s.pitchWheel = m_lastBend;
	s.modWheel = m_lastMod;
	s.peak = m_peak;
	s.overload = m_board.overload() > 0.2;
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	m_snap = s;
}

MinimoogProcessor::Snapshot MinimoogProcessor::snapshot() const
{
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	return m_snap;
}

void MinimoogProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", m_modelVersion, nullptr);
	// The wheels stay where they are left on a Model D: a session reopens them there (as the panel's)
	const auto s = snapshot();
	state.setProperty("pitchWheel", s.pitchWheel, nullptr);
	state.setProperty("modWheel", s.modWheel, nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void MinimoogProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	if (auto xml = getXmlFromBinary(data, sizeInBytes))
		if (xml->hasTagName(m_params.state.getType())) {
			auto state = juce::ValueTree::fromXml(*xml);
			m_modelVersion = int(state.getProperty("model", 1));
			if (state.hasProperty("pitchWheel"))
				setPitchWheel(double(state.getProperty("pitchWheel")));
			if (state.hasProperty("modWheel"))
				setModWheel(double(state.getProperty("modWheel")));
			state.removeProperty("pitchWheel", nullptr);
			state.removeProperty("modWheel", nullptr);
			// settings an older version had (HISS, DRIFT, until 2026-11-24): dropped, not carried on
			for (int i = state.getNumChildren(); --i >= 0;)
				if (m_params.getParameter(state.getChild(i).getProperty("id").toString()) == nullptr)
					state.removeChild(i, nullptr);
			m_params.replaceState(state);
		}
}

// The editor: the measured panel (docs/panel.json) drawn in code (HardwareView).
bool MinimoogProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor *MinimoogProcessor::createEditor() { return new MinimoogEditor(*this); }
