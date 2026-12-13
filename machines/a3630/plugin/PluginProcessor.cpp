#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Scales.h"

#include <cmath>

namespace {
// A switch's two positions, out first; the second is the switch pressed in (docs/panel.md: the legend's
// bracket mark is the pressed position).
struct SwitchSpec {
	const char *name, *label, *out, *in;
};
constexpr SwitchSpec kSwitchSpecs[4] = {{"peak", "Peak/RMS", "RMS", "Peak"},
                                        {"knee", "Hard/Soft Knee", "Soft Knee", "Hard Knee"},
                                        {"meter", "Input/Output", "Output", "Input"},
                                        {"bypass", "Bypass/Comp", "Comp", "Bypass"}};
constexpr const char *kKnobNames[7] = {"Threshold", "Ratio", "Attack", "Release", "Output", "Gate Threshold", "Gate Rate"};
// The knobs where a plugin loads: THRESHOLD fully clockwise (nothing compresses at 0 VU), RATIO at
// 4:1, ATTACK and RELEASE and RATE at their middle marks, OUTPUT at 0 dB, the gate OFF.
constexpr float kKnobDefaults[7] = {1.0f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.5f};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout A3630Processor::createLayout()
{
	using namespace juce;
	std::vector<std::unique_ptr<RangedAudioParameter>> p;
	for (int ch = 0; ch < 2; ++ch) {
		const String side = ch == 0 ? "A " : "B ";
		for (int k = 0; k < 7; ++k) {
			const auto &scale = a3630::scaleFor(kKnobs[k]);
			p.push_back(std::make_unique<AudioParameterFloat>(
				ParameterID{id(ch, kKnobs[k]), 1}, side + kKnobNames[k], NormalisableRange<float>(0.0f, 1.0f, 0.001f), kKnobDefaults[k],
				AudioParameterFloatAttributes()
					.withStringFromValueFunction([&scale](float v, int) { return scale.text(v); })
					.withValueFromStringFunction([&scale](const String &t) { return scale.positionFromText(t); })));
		}
		for (const auto &s : kSwitchSpecs)
			p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{id(ch, s.name), 1}, side + s.label, StringArray{s.out, s.in}, 0));
		p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{id(ch, "level"), 1}, side + "In/Out Level (rear)",
		                                                    StringArray{"+4 dBu", "-10 dBV"}, 0));
		p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{id(ch, "sidechain"), 1}, side + "Side Chain (rear)",
		                                                    StringArray{"No Plug", "Plug In"}, 0));
	}
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"link", 1}, "Stereo Link", StringArray{"Dual Mono", "Stereo Link"}, 0));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"power", 1}, "Power", true));
	return {p.begin(), p.end()};
}

A3630Processor::A3630Processor(lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
		.withInput("Input", juce::AudioChannelSet::stereo(), true)
		.withOutput("Output", juce::AudioChannelSet::stereo(), true)
		.withInput("SIDE CHAIN", juce::AudioChannelSet::stereo(), false)),
	  m_params(*this, nullptr, "A3630", createLayout()), m_artwork(std::move(artwork))
{
	for (int ch = 0; ch < 2; ++ch) {
		for (int k = 0; k < 7; ++k)
			m_knob[size_t(ch)][size_t(k)] = m_params.getRawParameterValue(id(ch, kKnobs[k]));
		for (int s = 0; s < 4; ++s)
			m_switch[size_t(ch)][size_t(s)] = m_params.getRawParameterValue(id(ch, kSwitches[s]));
		m_minus10[size_t(ch)] = m_params.getRawParameterValue(id(ch, "level"));
		m_plug[size_t(ch)] = m_params.getRawParameterValue(id(ch, "sidechain"));
	}
	m_power = m_params.getRawParameterValue("power");
	m_link = m_params.getRawParameterValue("link");
}

bool A3630Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	const auto in = layouts.getMainInputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	for (int b = 1; b < layouts.inputBuses.size(); ++b) {
		const auto &set = layouts.inputBuses.getReference(b);
		if (!set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
			return false;
	}
	return in == out;
}

bool A3630Processor::switchIn(int channel, const char *name) const
{
	for (int s = 0; s < 4; ++s)
		if (std::strcmp(kSwitches[s], name) == 0)
			return m_switch[size_t(channel & 1)][size_t(s)]->load() > 0.5f;
	return false;
}

a3630::Controls A3630Processor::controls() const
{
	a3630::Controls c;
	for (int ch = 0; ch < 2; ++ch) {
		auto &cc = c.ch[ch];
		const auto &k = m_knob[size_t(ch)];
		cc.threshold = k[0]->load();
		cc.ratio = k[1]->load();
		cc.attack = k[2]->load();
		cc.release = k[3]->load();
		cc.output = k[4]->load();
		cc.gateThreshold = k[5]->load();
		cc.gateRate = k[6]->load();
		cc.peak = switchIn(ch, "peak");
		cc.softKnee = !switchIn(ch, "knee");
		cc.monitorOutput = !switchIn(ch, "meter");
		cc.bypass = switchIn(ch, "bypass");
		cc.minus10 = minus10(ch);
		cc.sideChain = plugged(ch);
	}
	c.link = linked();
	return c;
}

void A3630Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_rate = sampleRate;
	m_zeros.assign(size_t(std::max(samplesPerBlock, 1)), 0.0f);
	m_unit.setControls(controls());
	// a plugin load isn't a power-on: warm, unless it loads with POWER off (then cold)
	m_wasPowered = powered();
	if (m_wasPowered) {
		m_unit.powerOn();
		m_unit.prepare(sampleRate, 2);
	} else {
		m_unit.prepare(sampleRate, 2);
		m_unit.setCold();
	}
	setLatencySamples(juce::roundToInt(m_unit.latency()));
	m_asleep = false;
	m_quietSamples = 0;
	publishLamps();
}

void A3630Processor::writeTestSignal(juce::AudioBuffer<float> &buffer, int channels)
{
	// A drum-like pattern about 0 VU, eighth notes at 100 BPM, B a beat behind A: enough for the
	// lamps to move.
	for (int i = 0; i < buffer.getNumSamples(); ++i) {
		for (int ch = 0; ch < channels; ++ch) {
			const double tt = m_testTime + (ch == 0 ? 0.0 : 0.15);
			const double step = tt / 0.3;
			const double t = (step - std::floor(step)) * 0.3;
			const double f = (int(step) % 4 == 0) ? 60.0 : 180.0;
			const double v = 0.5 * std::exp(-t * 9) * std::sin(2 * juce::MathConstants<double>::pi * f * t);
			buffer.setSample(ch, i, float(v));
		}
		m_testTime += 1 / m_rate;
	}
}

void A3630Processor::publishLamps()
{
	for (int ch = 0; ch < 2; ++ch) {
		const auto &l = m_unit.lamps(ch);
		auto &o = m_lamps[size_t(ch)];
		for (size_t j = 0; j < 12; ++j) {
			o.gr[j].store(l.gr[j], std::memory_order_relaxed);
			o.io[j].store(l.io[j], std::memory_order_relaxed);
		}
		o.open.store(l.open, std::memory_order_relaxed);
		o.close.store(l.close, std::memory_order_relaxed);
	}
}

void A3630Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	// The main bus is channels 0 (and 1); a side-chain's channels follow it.
	const int channels = std::min({getMainBusNumInputChannels(), getMainBusNumOutputChannels(), buffer.getNumChannels(), 2});
	if (channels > 0 && n > 0)
		run(buffer, channels, n);
	// every channel the outputs don't use (the side-chain's) zeroed (RULES.md)
	for (int ch = std::max(channels, 0); ch < buffer.getNumChannels(); ++ch)
		buffer.clear(ch, 0, n);
}

void A3630Processor::run(juce::AudioBuffer<float> &buffer, int channels, int n)
{
	if (m_testSignal)
		writeTestSignal(buffer, channels);

	const auto c = controls();
	if (c != m_unit.controls()) {
		m_unit.setControls(c);
		if (m_asleep) {
			m_unit.endSleep(m_asleepSamples);
			m_asleep = false;
		}
		m_quietSamples = 0;
	}
	if (powered() != m_wasPowered) {
		m_wasPowered = powered();
		if (m_asleep) {
			m_unit.endSleep(m_asleepSamples);
			m_asleep = false;
		}
		if (m_wasPowered)
			m_unit.powerOn();
		else
			m_unit.powerOff();
		m_quietSamples = 0;
	}

	// What comes back on the SIDE CHAIN jacks where a plug is in: the host's side-chain, A its left
	// and B its right (a mono one feeds both); nothing while the host has it off.
	const float *sc[2] = {nullptr, nullptr};
	if (sideChainOn() && (c.ch[0].sideChain || c.ch[1].sideChain)) {
		const auto bus = getBusBuffer(buffer, true, 1);
		if (const int k = bus.getNumChannels(); k > 0)
			for (int ch = 0; ch < 2; ++ch)
				sc[ch] = c.ch[ch].sideChain ? bus.getReadPointer(std::min(ch, k - 1)) : nullptr;
	}

	float *l = buffer.getWritePointer(0);
	float *r = channels > 1 ? buffer.getWritePointer(1) : nullptr;
	bool silent = buffer.getMagnitude(0, 0, n) <= 1e-10f;
	if (r != nullptr)
		silent = silent && buffer.getMagnitude(1, 0, n) <= 1e-10f;
	for (const float *s : sc)
		if (s != nullptr)
			silent = silent && juce::FloatVectorOperations::findMaximum(s, n) <= 1e-10f &&
			         juce::FloatVectorOperations::findMinimum(s, n) >= -1e-10f;

	// Asleep once settled with the input silent: the circuit holds still, its hiss plays on.
	if (m_asleep && silent) {
		m_unit.idle(l, r, n);
		m_asleepSamples += n;
		return;
	}
	if (m_asleep) {
		m_unit.endSleep(m_asleepSamples);
		m_asleep = false;
	}
	m_unit.process(l, r, l, r, n, sc[0], sc[1]);
	publishLamps();
	if (!silent || !m_unit.settled())
		m_quietSamples = 0;
	else if ((m_quietSamples += n) >= int(0.1 * m_rate) && m_idleSleep) {
		m_asleep = true;
		m_asleepSamples = 0;
		m_unit.beginSleep();
	}
}

juce::AudioProcessorEditor *A3630Processor::createEditor()
{
	return new A3630Editor(*this);
}

void A3630Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void A3630Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = juce::jlimit(1, kModelVersion, int(state.getProperty("model", 1)));
	state.removeProperty("model", nullptr);
	m_params.replaceState(state);
}
