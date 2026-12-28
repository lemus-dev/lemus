#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <cstring>

juce::AudioProcessorValueTreeState::ParameterLayout La2aProcessor::createLayout()
{
	using namespace juce;
	auto number = [](const String &t) { return t.retainCharacters("-+.0123456789").getFloatValue(); };
	// 0-100. A front knob reads as its printed scale, to two places (0.01 steps); R3 is a rear
	// trimmer without a scale, read as a percentage (the bar adds the %), to one.
	auto knob = [number](const String &id, const String &name, float def, int decimals) {
		const float step = decimals >= 2 ? 0.01f : 0.1f;
		return std::make_unique<AudioParameterFloat>(ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 100.0f, step), def,
		                                             AudioParameterFloatAttributes()
		                                                 .withStringFromValueFunction([decimals](float v, int) { return String(v, decimals); })
		                                                 .withValueFromStringFunction(number));
	};
	std::vector<std::unique_ptr<RangedAudioParameter>> p;
	// The level standard (RULES.md): unity at the default knobs with a -18 dBFS input. GAIN where the
	// amplifier alone is at unity, PEAK REDUCTION at 0: from about 20 up it reduces that level.
	p.push_back(knob("gain", "Gain", 29.75f, 2));
	p.push_back(knob("peak", "Peak Reduction", 0.0f, 2));
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"meter", 1}, "Meter",
	                                                   StringArray{"Output +10", "Gain Reduction", "Output +4"}, 1));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"power", 1}, "Power", true));
	// rear: R37, the gain reduction's frequency response (0 = flat), and R3, STEREO ADJ.
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"r37", 1}, "R37 (rear)", NormalisableRange<float>(0.0f, 1000.0f, 1.0f), 0.0f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return v < 0.5f ? String("flat") : String(juce::roundToInt(v)) + "k"; })
			.withValueFromStringFunction(number)));
	p.push_back(knob("stereo", "R3 Stereo Adj (rear)", 100.0f, 1));
	// rear: TB2-6 of the two units joined
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"link", 1}, "Stereo Parallel (TB2-6)", false));
	// rear: later units' COMPRESS/LIMIT switch (R7 shorted in COMPRESS); this drawing's is LIMIT
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"mode", 1}, "Compress/Limit (rear)", StringArray{"Limit", "Compress"}, 0));
	// INPUT (the RAT's): a gain in front of the unit, the output not made up; 0 dBFS stays +18 dBu at the jacks
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"input", 1}, "Input", NormalisableRange<float>(-12.0f, 24.0f, 0.1f), 0.0f,
		AudioParameterFloatAttributes()
			.withLabel("dB")
			.withStringFromValueFunction([](float v, int) { return (v > 0 ? "+" : "") + String(v, 1) + " dB"; })
			.withValueFromStringFunction(number)));
	return {p.begin(), p.end()};
}

La2aProcessor::La2aProcessor(lemus::Artwork artwork)
	: AudioProcessor(BusesProperties()
		.withInput("Input", juce::AudioChannelSet::stereo(), true)
		.withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_params(*this, nullptr, "LA2A", createLayout()), m_artwork(std::move(artwork))
{
	m_gain = m_params.getRawParameterValue("gain");
	m_peak = m_params.getRawParameterValue("peak");
	m_meter = m_params.getRawParameterValue("meter");
	m_power = m_params.getRawParameterValue("power");
	m_r37 = m_params.getRawParameterValue("r37");
	m_stereo = m_params.getRawParameterValue("stereo");
	m_input = m_params.getRawParameterValue("input");
	m_link = m_params.getRawParameterValue("link");
	m_mode = m_params.getRawParameterValue("mode");
}

bool La2aProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	const auto in = layouts.getMainInputChannelSet();
	if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
		return false;
	return in == out;
}

la2a::Controls La2aProcessor::controls() const
{
	la2a::Controls c;
	c.gain = m_gain->load() / 100.0;
	c.peak = m_peak->load() / 100.0;
	c.r37 = 1.0 - m_r37->load() / 1000.0; // the netlist's rotation: 1 is 0 ohm (flat)
	c.stereo = m_stereo->load() / 100.0;
	c.compress = m_mode->load() > 0.5f;
	return c;
}

void La2aProcessor::prepareToPlay(double sampleRate, int)
{
	m_rate = sampleRate;
	m_inputSet = inputDb();
	for (auto *set : {&m_unit, &m_pair})
		for (size_t ch = 0; ch < set->size(); ++ch) {
			auto &u = (*set)[ch];
			u.setSeed(ch); // each side its own hiss, as two units
			u.setInputGainDb(m_inputSet);
			u.setControls(controls());
			u.prepare(sampleRate, 2);
		}
	m_linkActive = linkWanted() && getTotalNumOutputChannels() >= 2;
	m_idle = {};
	m_lockstep = true;
	// the needle where it rests: a plugin load is warm (0 VU in GAIN REDUCTION with none, at the pin
	// in OUTPUT with no signal)
	m_vuPos = powered() && meterMode() == 1 ? 1.0 : 0.0;
	m_vuVel = 0;
	m_needle.store(float(m_vuPos));
	// a plugin load isn't a power-on: warm, unless it loads with POWER off (then cold)
	m_wasPowered = powered();
	if (!m_wasPowered)
		for (auto &u : units())
			u.setCold();
}

void La2aProcessor::writeTestSignal(juce::AudioBuffer<float> &buffer, int channels)
{
	// A bass line, eighth notes at 100 BPM, about -12 dBFS: enough for the meter to move.
	static const double notes[] = {55.0, 55.0, 65.41, 55.0, 73.42, 55.0, 82.41, 65.41};
	for (int i = 0; i < buffer.getNumSamples(); ++i) {
		const double step = m_testTime / 0.3;
		const double t = (step - std::floor(step)) * 0.3;
		const double f = notes[int(step) % 8];
		double v = 0;
		for (int h = 1; h <= 8; ++h)
			v += std::sin(2 * juce::MathConstants<double>::pi * f * h * t) / h;
		v *= 0.25 * std::exp(-t * 4);
		for (int ch = 0; ch < channels; ++ch)
			buffer.setSample(ch, i, float(v));
		m_testTime += 1 / m_rate;
	}
}

void La2aProcessor::updateMeter(const juce::AudioBuffer<float> &buffer, int n)
{
	// What the needle is driven by: in GAIN REDUCTION the meter's bridge (the left unit's cell), 0 VU
	// with none and down a dB a dB; in OUTPUT the left output's level, 0 VU at +10 or +4 dBm.
	double target = 0;
	if (!powered()) {
		target = 0;
	} else if (meterMode() == 1) {
		target = std::pow(10.0, -units()[0].gainReductionDb() / 20);
	} else {
		double s = 0;
		const float *x = buffer.getReadPointer(0);
		for (int i = 0; i < n; ++i)
			s += double(x[i]) * x[i];
		const double rmsFs = std::sqrt(s / std::max(1, n)); // of the sine's peak: 0 dBFS
		const double volts = rmsFs * la2a::dbuToPeakVolts(la2a::kDefaultLevelDbu);
		const double ref = 0.7745966692 * std::pow(10.0, (meterMode() == 0 ? 10.0 : 4.0) / 20);
		target = volts / ref;
	}
	// critically damped, w = 2 pi * 2.1 Hz gives 99 % in about 300 ms
	const double w = 2 * juce::MathConstants<double>::pi * 2.1;
	const double dt = double(n) / m_rate;
	const int sub = std::max(1, int(dt / 0.002));
	for (int k = 0; k < sub; ++k) {
		const double h = dt / sub;
		const double acc = w * w * (target - m_vuPos) - 2 * w * m_vuVel;
		m_vuVel += acc * h;
		m_vuPos += m_vuVel * h;
	}
	m_vuPos = juce::jlimit(0.0, 1.6, m_vuPos);
	m_needle.store(float(m_vuPos));
}

void La2aProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	const int channels = std::min(buffer.getNumChannels(), 2);
	for (int ch = channels; ch < buffer.getNumChannels(); ++ch)
		buffer.clear(ch, 0, n);
	if (m_testSignal)
		writeTestSignal(buffer, channels);
	// A host's NaN or infinity is silence before it reaches any state (tests/plugin.cpp, testBadNumbers)
	for (int ch = 0; ch < channels; ++ch) {
		float *d = buffer.getWritePointer(ch);
		for (int i = 0; i < n; ++i)
			if (!std::isfinite(d[i]))
				d[i] = 0.0f;
	}
	const auto c = controls();
	// STEREO PARALLEL: the other set of units takes over where these are
	const bool wantLink = channels == 2 && linkWanted();
	if (wantLink != m_linkActive) {
		auto &from = units();
		auto &to = m_linkActive ? m_unit : m_pair;
		for (size_t ch = 0; ch < 2; ++ch) {
			to[ch].setInputGainDb(m_inputSet);
			to[ch].setControls(c);
			to[ch].takeStateFrom(from[ch]);
		}
		m_linkActive = wantLink;
		m_idle = {};
		m_lockstep = true;
	}
	auto &unit = units();
	if (powered() != m_wasPowered) {
		m_wasPowered = powered();
		for (auto &u : unit) {
			if (m_wasPowered)
				u.powerOn();
			else
				u.powerOff();
		}
		m_idle = {};
	}
	if (!powered()) {
		// Off: nothing comes through; the heaters cool and the cells go on releasing in the dark.
		for (auto &u : unit)
			u.cool(n);
		buffer.clear();
		updateMeter(buffer, n);
		return;
	}
	if (inputDb() != m_inputSet) {
		m_inputSet = inputDb();
		for (auto &u : unit)
			u.setInputGainDb(m_inputSet);
	}
	bool changed = false;
	for (auto &u : unit) {
		changed = changed || u.controls() != c;
		u.setControls(c);
	}
	if (changed)
		m_idle = {};
	// Lockstep: while both sides have had the same input, the left unit does the work for both (a
	// linked unit alone is joined to itself, the same as a pair with the same input).
	int live = channels;
	if (channels == 2 && m_lockstep) {
		if (std::memcmp(buffer.getReadPointer(0), buffer.getReadPointer(1), sizeof(float) * size_t(n)) == 0)
			live = 1;
		else {
			unit[1] = unit[0];
			unit[1].setSeed(1);
			m_lockstep = false;
		}
		m_idle[1] = m_idle[0];
	}
	// Asleep after 400 ms of silent input with the cell let go and the tubes warm (its hiss model learnt
	// from the last third of a second of output); a linked pair sleeps and wakes together.
	auto mayRest = [&](la2a::Unit &u, bool silentIn) { return silentIn && u.dark() && !u.warming(); };
	if (m_linkActive && live == 2) {
		auto &idle = m_idle[0];
		const bool silent0 = buffer.getMagnitude(0, 0, n) <= 1e-10f, silent1 = buffer.getMagnitude(1, 0, n) <= 1e-10f;
		float *d0 = buffer.getWritePointer(0), *d1 = buffer.getWritePointer(1);
		if (idle.asleep && silent0 && silent1) {
			unit[0].idle(n, d0);
			unit[1].idle(n, d1);
		} else {
			idle.asleep = false;
			la2a::Unit::processLinked(unit[0], unit[1], d0, d1, d0, d1, n);
			if (!mayRest(unit[0], silent0) || !mayRest(unit[1], silent1))
				idle.quietSamples = 0;
			else if ((idle.quietSamples += n) >= int(0.4 * m_rate) && m_idleSleep) {
				idle.asleep = true;
				unit[0].beginSleep();
				unit[1].beginSleep();
			}
		}
		m_idle[1] = idle;
		updateMeter(buffer, n);
		return;
	}
	for (int ch = 0; ch < live; ++ch) {
		auto &idle = m_idle[size_t(ch)];
		auto &u = unit[size_t(ch)];
		const bool silentIn = buffer.getMagnitude(ch, 0, n) <= 1e-10f;
		float *d = buffer.getWritePointer(ch);
		if (idle.asleep && silentIn) {
			// Asleep: no circuit; its idle hiss and hum play on, and the cell goes on releasing.
			u.idle(n, d);
			continue;
		}
		idle.asleep = false;
		u.process(d, d, n);
		if (!mayRest(u, silentIn))
			idle.quietSamples = 0;
		else if ((idle.quietSamples += n) >= int(0.4 * m_rate) && m_idleSleep) {
			idle.asleep = true;
			u.beginSleep();
		}
	}
	if (live < channels) {
		buffer.copyFrom(1, 0, buffer, 0, 0, n);
		m_idle[1] = m_idle[0];
	}
	updateMeter(buffer, n);
}

juce::AudioProcessorEditor *La2aProcessor::createEditor()
{
	return new La2aEditor(*this);
}

void La2aProcessor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", kModelVersion, nullptr);
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void La2aProcessor::setStateInformation(const void *data, int sizeInBytes)
{
	auto xml = getXmlFromBinary(data, sizeInBytes);
	if (xml == nullptr || !xml->hasTagName(m_params.state.getType()))
		return;
	auto state = juce::ValueTree::fromXml(*xml);
	m_modelVersion = juce::jlimit(1, kModelVersion, int(state.getProperty("model", 1)));
	state.removeProperty("model", nullptr);
	m_params.replaceState(state);
}
