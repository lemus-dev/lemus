#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

juce::AudioProcessorValueTreeState::ParameterLayout Bbe362Processor::createLayout()
{
	using namespace juce;
	auto number = [](const String &t) { return t.retainCharacters("-+.0123456789").getFloatValue(); };
	// LO CONTOUR and PROCESS read in their nine dots, MIN the first and MAX the ninth, to two places.
	auto knob = [number](const String &id, const String &name) {
		return std::make_unique<AudioParameterFloat>(ParameterID{id, 1}, name, NormalisableRange<float>(1.0f, 9.0f, 0.01f), 5.0f,
		                                             AudioParameterFloatAttributes()
		                                                 .withStringFromValueFunction([](float v, int) { return String(v, 2); })
		                                                 .withValueFromStringFunction(number));
	};
	std::vector<std::unique_ptr<RangedAudioParameter>> p;
	p.push_back(knob("lo", "Lo Contour"));
	p.push_back(knob("process", "Process"));
	p.push_back(std::make_unique<AudioParameterBool>(
		ParameterID{"function", 1}, "Function", true,
		AudioParameterBoolAttributes()
			.withStringFromValueFunction([](bool v, int) { return v ? String("In") : String("Out"); })
			.withValueFromStringFunction([](const String &t) { return t.trim().equalsIgnoreCase("in") || t.getIntValue() == 1; })));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"power", 1}, "Power", true));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"input", 1}, "Input", NormalisableRange<float>(-12.0f, 24.0f, 0.1f), 0.0f,
		AudioParameterFloatAttributes()
			.withLabel("dB")
			.withStringFromValueFunction([](float v, int) { return (v > 0 ? "+" : "") + String(v, 1) + " dB"; })
			.withValueFromStringFunction(number)));
	return {p.begin(), p.end()};
}

Bbe362Processor::Bbe362Processor(lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
		.withInput("Input", juce::AudioChannelSet::stereo(), true)
		.withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_params(*this, nullptr, "BBE362", createLayout()), m_artwork(std::move(artwork))
{
	m_lo = m_params.getRawParameterValue("lo");
	m_process = m_params.getRawParameterValue("process");
	m_function = m_params.getRawParameterValue("function");
	m_power = m_params.getRawParameterValue("power");
	m_input = m_params.getRawParameterValue("input");
}

bool Bbe362Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	const auto in = layouts.getMainInputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	return in == out;
}

bbe362::Controls Bbe362Processor::controls() const
{
	bbe362::Controls c;
	c.lo = juce::jlimit(0.0, 1.0, rotationOf(m_lo->load()));
	c.process = juce::jlimit(0.0, 1.0, rotationOf(m_process->load()));
	c.in = functionIn();
	return c;
}

void Bbe362Processor::prepareToPlay(double sampleRate, int)
{
	m_rate = sampleRate;
	m_set = controls();
	m_inputSet = inputDb();
	m_unit.setControls(m_set);
	m_unit.setInputGainDb(m_inputSet);
	m_unit.setSeed(0);
	m_unit.prepare(sampleRate, 2);
	// a plugin load isn't a power-on: warm, unless it loads with POWER off
	m_wasPowered = powered();
	if (!m_wasPowered)
		m_unit.setOff();
	m_idle = {};
	m_lit.store(m_wasPowered);
	for (auto &c : m_clip)
		c.store(0);
}

void Bbe362Processor::writeTestSignal(juce::AudioBuffer<float> &buffer, int channels)
{
	// Drums and a bass line, eighth notes at 120 BPM, peaks about -6 dBFS: enough to light CLIP at full
	// LO CONTOUR and PROCESS.
	static const double notes[] = {55.0, 55.0, 65.41, 55.0, 73.42, 55.0, 82.41, 65.41};
	for (int i = 0; i < buffer.getNumSamples(); ++i) {
		const double step = m_testTime / 0.25;
		const double t = (step - std::floor(step)) * 0.25;
		const double f = notes[int(step) % 8];
		double v = 0;
		for (int h = 1; h <= 6; ++h)
			v += std::sin(2 * juce::MathConstants<double>::pi * f * h * t) / h;
		v *= 0.2 * std::exp(-t * 6);
		v += 0.25 * std::sin(2 * juce::MathConstants<double>::pi * 3200 * t) * std::exp(-t * 60); // a click
		for (int ch = 0; ch < channels; ++ch)
			buffer.setSample(ch, i, float(v));
		m_testTime += 1 / m_rate;
	}
}

void Bbe362Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const int channels = std::min(buffer.getNumChannels(), 2);
	for (int ch = channels; ch < buffer.getNumChannels(); ++ch)
		buffer.clear(ch, 0, n);
	if (m_testSignal)
		writeTestSignal(buffer, channels);
	if (const auto c = controls(); c != m_set) {
		m_set = c;
		m_unit.setControls(c);
	}
	if (inputDb() != m_inputSet) {
		m_inputSet = inputDb();
		m_unit.setInputGainDb(m_inputSet);
	}
	if (powered() != m_wasPowered) {
		m_wasPowered = powered();
		if (m_wasPowered)
			m_unit.powerOn();
		else
			m_unit.powerOff();
		m_idle = {};
	}
	float *io[2] = {buffer.getWritePointer(0), channels > 1 ? buffer.getWritePointer(1) : nullptr};
	if (m_unit.dead()) {
		// Off, the rails fallen: nothing comes out.
		buffer.clear();
	} else {
		bool silent = true;
		for (int ch = 0; ch < channels; ++ch) {
			const float m = buffer.getMagnitude(ch, 0, n);
			silent = silent && std::isfinite(m) && m <= 1e-10f;
		}
		if (m_idle.asleep && silent) {
			// Asleep: the hiss alone (the chip at the host's rate with no input); the detectors fall,
			// pin 16 and the LEDs go on.
			m_unit.idle(io, channels, n);
		} else {
			m_idle.asleep = false;
			m_unit.process(io, channels, n);
			// Asleep after two seconds of silent input with the detectors under their floor: the
			// coupling capacitors have taken the last of the signal under the hiss by then.
			if (!silent || !m_unit.restful(channels) || !m_unit.on())
				m_idle.quietSamples = 0;
			else if ((m_idle.quietSamples += n) >= int(2.0 * m_rate) && m_idleSleep)
				m_idle.asleep = true;
		}
	}
	for (int ch = 0; ch < 2; ++ch)
		m_clip[size_t(ch)].store(float(m_unit.clipLed(ch)));
	m_lit.store(m_unit.rails() > 0.5);
}

juce::AudioProcessorEditor *Bbe362Processor::createEditor()
{
	return new Bbe362Editor(*this);
}

void Bbe362Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void Bbe362Processor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = juce::jlimit(1, kModelVersion, int(state.getProperty("model", 1)));
	state.removeProperty("model", nullptr);
	m_params.replaceState(state);
}
