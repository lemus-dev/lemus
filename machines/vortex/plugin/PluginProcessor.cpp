#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <chrono>
#include <cmath>
#include <cstring>

namespace vortex {

namespace {
// The knobs' rotation 0-10 (as the parameters show it) as 0-1.
double rotation(float r) { return juce::jlimit(0.0, 1.0, double(r) / 10.0); }
// A VALUE detent at a time, this far apart at most: the firmware reads the knobs once a pass of
// its main loop (docs/firmware.md).
constexpr double kDetentSeconds = 0.01;
// The board's state is about 150 KB (the delay memory is 128 KB): room for it ahead of time, so
// the audio thread copies it without allocating.
constexpr size_t kStateRoom = 192 * 1024;
// A copy of the panel at most this often (codec frames): the multiplexed display averages out.
constexpr uint64_t kPublishFrames = 625; // 20 ms
} // namespace

const std::array<const char *, 16> VortexProcessor::kProgramNames = {
	"1 REFLEXION", "2 ATMOSPHERE", "3 ORBITS",  "4 CENTRIFUGE", "5 AEROSOL",  "6 MOSAIC",   "7 MAZE",    "8 DUO",
	"9 DEJA VU",   "10 CHOIR",     "11 SHIMMER", "12 SWEEP",     "13 SHADOW", "14 CYCLOID", "15 BLEEN", "16 FRACTAL"};
const std::array<const char *, 16> VortexProcessor::kParameterNames = {
	"MIX",      "OUTPUT",     "MOD FX LVL",  "ECHO FX LVL", "MORPH A/B", "ENVELOPE", "ECHO 1 \u00f7", "ECHO 2 \u00f7",
	"FEEDBACK 1", "FEEDBACK 2", "RATE 1",      "DEPTH 1",     "RESONANCE 1", "RATE 2", "DEPTH 2",        "RESONANCE 2"};

namespace {

// A detent knob's readout: the printed name; typed back, the name or its position (1-16).
juce::AudioParameterIntAttributes named(const std::array<const char *, 16> &names)
{
	return juce::AudioParameterIntAttributes()
	    .withStringFromValueFunction([&names](int v, int) { return juce::String::fromUTF8(names[size_t(juce::jlimit(1, 16, v) - 1)]); })
	    .withValueFromStringFunction([&names](const juce::String &t) {
		    const auto text = t.trim();
		    for (size_t i = 0; i < names.size(); ++i) {
			    const auto name = juce::String::fromUTF8(names[i]);
			    const bool numbered = juce::CharacterFunctions::isDigit(name[0]); // "1 REFLEXION": REFLEXION alone too
			    if (text.equalsIgnoreCase(name) || (numbered && text.equalsIgnoreCase(name.fromFirstOccurrenceOf(" ", false, false))))
				    return int(i) + 1;
		    }
		    return juce::jlimit(1, 16, text.getIntValue());
	    });
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout VortexProcessor::layout()
{
	juce::AudioProcessorValueTreeState::ParameterLayout l;
	const auto two = juce::AudioParameterFloatAttributes()
	                     .withStringFromValueFunction([](float v, int) { return juce::String(v, 2); })
	                     .withValueFromStringFunction([](const juce::String &t) { return t.getFloatValue(); });
	// INPUT: where the presets come out at unity with a nominal -18 dBFS input (the 32 presets' median,
	// A and B: vortexplugintest --levels, 0.0 dB at 3.0; from -2.9 to +4.5).
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("input", 1), "Input", juce::NormalisableRange<float>(0.0f, 10.0f), 3.0f, two));
	// The REGISTER/PRESET and PARAMETER knobs: 16 detents, endless.
	l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("program", 1), "Register/Preset", 1, 16, 1, named(kProgramNames)));
	l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("parameter", 1), "Parameter", 1, 16, 1, named(kParameterNames)));
	// An expression pedal at the rear's PEDAL jack: plugged in or not, and its travel.
	l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("pedalIn", 1), "Pedal Plugged", false));
	l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("pedal", 1), "Pedal", juce::NormalisableRange<float>(0.0f, 10.0f), 0.0f, two));
	return l;
}

VortexProcessor::VortexProcessor(const juce::MemoryBlock *rom, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_artwork(std::move(artwork)), m_params(*this, nullptr, "vortex", layout())
{
	m_input = m_params.getRawParameterValue("input");
	m_program = m_params.getRawParameterValue("program");
	m_parameter = m_params.getRawParameterValue("parameter");
	m_pedalIn = m_params.getRawParameterValue("pedalIn");
	m_pedal = m_params.getRawParameterValue("pedal");
	m_inputs.reserve(256);
	m_stateCopy.reserve(kStateRoom);
	m_offEeprom.fill(0xffff);
	if (rom != nullptr) {
		const auto *p = static_cast<const uint8_t *>(rom->getData());
		std::vector<uint8_t> image(p, p + rom->getSize());
		if (Board::checkRom(image))
			m_rom = std::move(image);
	}
	startBoot(nullptr);
}

VortexProcessor::~VortexProcessor() { stopBoot(); }

void VortexProcessor::stopBoot()
{
	m_cancelBoot = true;
	if (m_boot.joinable())
		m_boot.join();
	m_cancelBoot = false;
}

// A power-on: the firmware from reset with the 93C66 as it was (null: a new unit's, erased). A load
// is a warm unit: its first second runs here as fast as it runs, unheard. POWER (cold) only resets
// it here: the firmware's start then runs on the audio thread in real time, display test and all.
void VortexProcessor::startBoot(const std::array<uint16_t, kEepromWords> *eeprom, bool cold)
{
	stopBoot();
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
	}
	if (!romLoaded())
		return;
	auto unit = std::make_unique<Unit>(m_rom);
	const bool fresh = eeprom == nullptr;
	if (!fresh)
		unit->board().setEeprom(*eeprom);
	// Buttons held through the power-on are down from reset (REGISTER/PRESET and A/B: the user
	// diagnostics). Panel input queued before is dropped, as a unit that is off takes none.
	const uint32_t held = m_held.load();
	for (int s = 0; s < Board::kSwitchCount; ++s)
		unit->board().setSwitch(Board::Switch(s), ((held >> s) & 1) != 0);
	{
		const juce::SpinLock::ScopedLockType lock(m_inputsLock);
		m_inputs.clear();
	}
	m_lastKnobs[0] = m_lastKnobs[1] = m_lastKnobs[2] = -1;
	m_lastPedal = -1;
	m_unit = std::move(unit);
	m_boot = std::thread([this, fresh, cold] {
		auto &u = *m_unit;
		u.board().setKnob(Board::kProgram, int(m_program->load()) - 1);
		u.board().setKnob(Board::kParameter, int(m_parameter->load()) - 1);
		if (fresh) {
			// a new unit: its registers as the factory loaded them; the panel's held buttons wait
			// for the power-on after
			std::array<bool, Board::kSwitchCount> down{};
			for (int s = 0; s < Board::kSwitchCount; ++s) {
				down[size_t(s)] = u.board().switchClosed(Board::Switch(s));
				u.board().setSwitch(Board::Switch(s), false);
			}
			u.factoryInitialize();
			for (int s = 0; s < Board::kSwitchCount; ++s)
				u.board().setSwitch(Board::Switch(s), down[size_t(s)]);
		}
		u.powerOn(cold ? 0.0 : 1.0);
		while (!m_cancelBoot) {
			// at the host's rate: a prepareToPlay meanwhile leaves the new rate in m_rate, and the unit
			// is prepared again until the rate it has is still the host's
			const double rate = m_rate.load();
			u.prepare(rate);
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			if (!(rate < m_rate.load() || rate > m_rate.load())) { // still the rate asked for
				m_ready.store(true, std::memory_order_release);
				break;
			}
		}
	});
}

void VortexProcessor::waitForBoot()
{
	if (m_boot.joinable())
		m_boot.join();
}

void VortexProcessor::setPowered(bool on)
{
	if (on == m_powered)
		return;
	if (!on) {
		stopBoot();
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		if (m_unit != nullptr)
			m_offEeprom = m_unit->board().eeprom();
		m_ready = false;
		m_powered = false;
		const juce::SpinLock::ScopedLockType d(m_displayLock);
		m_display = Display{};
		return;
	}
	m_powered = true;
	startBoot(&m_offEeprom, true);
}

// Mono or stereo both ways: a plug in the RIGHT input alone feeds both channels (J10's normals);
// a plug in the RIGHT (MONO) output alone takes both channels through R65 and R69 (J8's normal),
// their average.
bool VortexProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
	const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
	return (in == mono || in == stereo) && (out == mono || out == stereo);
}

void VortexProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	m_silence.assign(size_t(juce::jmax(1, samplesPerBlock)), 0.0f);
	m_right.assign(m_silence.size(), 0.0f);
	{
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		if (m_unit != nullptr && m_ready.load(std::memory_order_acquire))
			m_unit->prepare(sampleRate);
	}
	// this rate's, booted or still booting (the boot prepares the unit at m_rate)
	setLatencySamples(Unit::latencyAt(sampleRate));
}

void VortexProcessor::setSwitch(Board::Switch s, bool down)
{
	const uint32_t bit = 1u << int(s);
	if (down)
		m_held.fetch_or(bit);
	else
		m_held.fetch_and(~bit);
	queue({kSwitch, int(s), down});
}

void VortexProcessor::queue(Input in)
{
	const juce::SpinLock::ScopedLockType lock(m_inputsLock);
	if (m_inputs.size() < m_inputs.capacity())
		m_inputs.push_back(in);
}

// The knobs and the pedal from their parameters: a change is a move the firmware reads, and wakes
// the unit.
void VortexProcessor::applyControls()
{
	auto &u = *m_unit;
	auto &board = u.board();
	u.inputPot = rotation(m_input->load());
	const int program = juce::jlimit(1, 16, int(m_program->load())) - 1;
	const int parameter = juce::jlimit(1, 16, int(m_parameter->load())) - 1;
	if (program != m_lastKnobs[0] || parameter != m_lastKnobs[1]) {
		board.setKnob(Board::kProgram, program);
		board.setKnob(Board::kParameter, parameter);
		m_lastKnobs[0] = program;
		m_lastKnobs[1] = parameter;
		u.wake();
	}
	const bool pedalIn = m_pedalIn->load() >= 0.5f;
	const float pedal = m_pedal->load();
	if (pedalIn != m_lastPedalIn || pedal < m_lastPedal || pedal > m_lastPedal) {
		board.setPedal(pedalIn, rotation(pedal));
		m_lastPedalIn = pedalIn;
		m_lastPedal = pedal;
		u.wake();
	}
}

void VortexProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	juce::ScopedNoDenormals noDenormals;
	midi.clear();
	const int n = buffer.getNumSamples();
	// rendering offline, the host can wait: the firmware's start first (up to 20 s), so a render of a
	// just-loaded instance doesn't begin in silence
	if (isNonRealtime() && m_powered && romLoaded())
		for (int i = 0; i < 20000 && !m_ready.load(std::memory_order_acquire); ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
	const juce::SpinLock::ScopedTryLockType audio(m_audioLock);
	if (!audio.isLocked() || !m_ready.load(std::memory_order_acquire)) {
		buffer.clear();
		return;
	}
	auto &u = *m_unit;
	auto &board = u.board();

	if (m_stateAsk.load(std::memory_order_acquire) == 1) {
		u.saveState(m_stateCopy);
		m_stateAsk.store(2, std::memory_order_release);
	}
	{
		const juce::SpinLock::ScopedTryLockType lock(m_inputsLock);
		if (lock.isLocked() && !m_inputs.empty()) {
			for (const auto &in : m_inputs) {
				if (in.kind == kSwitch)
					board.setSwitch(Board::Switch(in.value), in.down);
				else
					m_turn += in.value;
			}
			m_inputs.clear();
			u.wake();
		}
	}
	applyControls();

	if (int(m_silence.size()) < n) { // a host that sends more than it said: never on a good host
		buffer.clear();
		return;
	}
	const int inChannels = getTotalNumInputChannels();
	const bool oneOut = getTotalNumOutputChannels() < 2 || buffer.getNumChannels() < 2;
	// a mono input feeds both channels (as a plug in RIGHT alone does)
	const float *inR = inChannels > 0 ? buffer.getReadPointer(inChannels > 1 ? 1 : 0) : m_silence.data();
	const float *inL = inChannels > 1 ? buffer.getReadPointer(0) : inR;
	float *outL = buffer.getWritePointer(0), *outR = oneOut ? m_right.data() : buffer.getWritePointer(1);
	const double rate = m_rate.load();
	const int chunk = m_turn != 0 ? juce::jmax(1, int(kDetentSeconds * rate)) : n;
	for (int at = 0; at < n; at += chunk) {
		if (m_turn != 0 && m_sinceDetent >= kDetentSeconds) {
			const int d = m_turn > 0 ? 1 : -1;
			board.setKnob(Board::kValue, board.knob(Board::kValue) + d);
			m_turn -= d;
			m_sinceDetent = 0;
			u.wake();
		}
		const int len = juce::jmin(chunk, n - at);
		u.process(inL + at, inR + at, outL + at, outR + at, len);
		m_sinceDetent += len / rate;
	}
	if (oneOut)
		for (int i = 0; i < n; ++i)
			outL[i] = 0.5f * (outL[i] + outR[i]);
	// every other channel the host handed over zeroed (a stereo input's right under a mono output too)
	for (int ch = oneOut ? 1 : 2; ch < buffer.getNumChannels(); ++ch)
		buffer.clear(ch, 0, n);
	m_asleep.store(u.asleep(), std::memory_order_relaxed);
	m_valueDetent.store(board.knob(Board::kValue), std::memory_order_relaxed);
	publishDisplay();
}

void VortexProcessor::publishDisplay()
{
	auto &board = m_unit->board();
	static_assert(sizeof m_seg == sizeof m_display.segments, "");
	const juce::SpinLock::ScopedTryLockType lock(m_displayLock);
	if (!lock.isLocked())
		return;
	// the share of frames lit since the last copy, at most every 20 ms (whole multiplex cycles)
	if (board.framesSinceLit() < kPublishFrames && m_display.on)
		return;
	board.takeLit(m_seg, m_lamps);
	std::memcpy(m_display.segments, m_seg, sizeof m_seg);
	std::memcpy(m_display.lamps, m_lamps, sizeof m_lamps);
	m_display.relay = board.relay();
	m_display.on = true;
}

VortexProcessor::Display VortexProcessor::display() const
{
	const juce::SpinLock::ScopedLockType lock(m_displayLock);
	return m_display;
}

juce::AudioProcessorEditor *VortexProcessor::createEditor() { return new VortexEditor(*this); }

void VortexProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	state.setProperty("powered", m_powered, nullptr);
	std::vector<uint8_t> board;
	if (m_powered && m_ready.load(std::memory_order_acquire)) {
		m_stateAsk.store(1, std::memory_order_release);
		for (const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(400); m_stateAsk.load(std::memory_order_acquire) != 2 && std::chrono::steady_clock::now() < end;)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (m_stateAsk.load(std::memory_order_acquire) == 2)
			board = m_stateCopy;
		else {
			// no audio running: the unit is ours
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			board = m_unit->saveState();
		}
		m_stateAsk.store(0, std::memory_order_release);
	}
	if (!board.empty())
		state.setProperty("board", juce::var(juce::MemoryBlock(board.data(), board.size())), nullptr);
	else {
		// off, or still booting: the registers alone
		const auto ee = !m_powered || m_unit == nullptr ? m_offEeprom : m_unit->board().eeprom();
		state.setProperty("eeprom", juce::var(juce::MemoryBlock(ee.data(), ee.size() * 2)), nullptr);
	}
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void VortexProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = state.getProperty("model", kModelVersion);
	std::vector<uint8_t> board;
	if (auto *block = state.getProperty("board").getBinaryData(); block != nullptr) {
		const auto *p = static_cast<const uint8_t *>(block->getData());
		board.assign(p, p + block->getSize());
	}
	std::array<uint16_t, kEepromWords> ee;
	ee.fill(0xffff);
	bool haveEe = false;
	if (auto *block = state.getProperty("eeprom").getBinaryData(); block != nullptr && block->getSize() == ee.size() * 2) {
		std::memcpy(ee.data(), block->getData(), block->getSize());
		haveEe = true;
	}
	const bool powered = state.getProperty("powered", true);
	for (const auto *name : {"board", "eeprom", "powered", "model"})
		state.removeProperty(name, nullptr);
	m_params.replaceState(state);

	stopBoot();
	if (!powered) {
		const juce::SpinLock::ScopedLockType lock(m_audioLock);
		m_ready = false;
		m_powered = false;
		if (haveEe)
			m_offEeprom = ee;
		return;
	}
	m_powered = true;
	if (!board.empty() && romLoaded()) {
		// the unit as it was: no boot
		auto unit = std::make_unique<Unit>(m_rom);
		if (unit->loadState(board)) {
			unit->prepare(m_rate.load());
			const juce::SpinLock::ScopedLockType lock(m_audioLock);
			m_unit = std::move(unit);
			m_lastKnobs[0] = m_lastKnobs[1] = m_lastKnobs[2] = -1;
			m_lastPedal = -1;
			m_ready = true;
			return;
		}
	}
	startBoot(haveEe ? &ee : nullptr);
}

} // namespace vortex
