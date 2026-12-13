#pragma once

#include "a3630/core/unit.h"

#include "host/Artwork.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

// The Alesis 3630: both channels, the left side into channel A and the right into B (a mono track
// uses channel A alone). The front's knobs and switches per channel, STEREO LINK and POWER; the rear's
// -10dBV/+4dBu IN/OUT LEVEL switch per channel. The level is the standard one: a sine peaking at
// 0 dBFS is +22 dBu, so -18 dBFS is +4 dBu (0 VU).
class A3630Processor : public juce::AudioProcessor, public lemus::ArtworkUser {
public:
	explicit A3630Processor(lemus::Artwork artwork = {});
	~A3630Processor() override = default;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return JucePlugin_Name; }
	bool acceptsMidi() const override { return false; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	// After the input stops the output is gone with it: C16's 0.2 s settles under -90 dB in a second.
	double getTailLengthSeconds() const override { return 1.0; }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }
	const lemus::Artwork &artwork() const { return m_artwork; }
	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }

	// The knobs per channel, in panel order, and the switches: their parameter ids are "a_" or "b_"
	// and the name.
	static constexpr const char *kKnobs[7] = {"threshold", "ratio", "attack", "release", "output", "gate", "rate"};
	static constexpr const char *kSwitches[4] = {"peak", "knee", "meter", "bypass"};
	static juce::String id(int channel, const char *name) { return juce::String(channel == 0 ? "a_" : "b_") + name; }

	a3630::Controls controls() const;
	bool powered() const { return m_power->load() > 0.5f; }
	// A switch pressed in (the panel draws it so): PEAK, HARD KNEE, INPUT, BYPASS, STEREO LINK.
	bool switchIn(int channel, const char *name) const;
	bool linked() const { return m_link->load() > 0.5f; }
	bool minus10(int channel) const { return m_minus10[channel & 1]->load() > 0.5f; }
	// A plug in the channel's rear SIDE CHAIN jack; the host's side-chain bus is what comes back on it
	// (A its left, B its right; a mono one feeds both), nothing while the host has the bus off.
	bool plugged(int channel) const { return m_plug[channel & 1]->load() > 0.5f; }
	bool sideChainOn() const
	{
		const auto *bus = getBus(true, 1);
		return bus != nullptr && bus->isEnabled();
	}

	// The lamps, as the last block left them (the view reads them).
	struct Lamps {
		std::array<std::atomic<float>, 12> gr{}, io{};
		std::atomic<float> open{0}, close{0};
	};
	const Lamps &lamps(int channel) const { return m_lamps[size_t(channel & 1)]; }

	void setTestSignal(bool on) { m_testSignal = on; }
	bool asleep() const { return m_asleep; }
	void setIdleSleep(bool on) { m_idleSleep = on; }
	const a3630::Unit &unit() const { return m_unit; }
	void setSeed(uint64_t s) { m_unit.setSeed(s); }

private:
	void run(juce::AudioBuffer<float> &buffer, int channels, int n);
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
	void writeTestSignal(juce::AudioBuffer<float> &, int channels);
	void publishLamps();

	juce::AudioProcessorValueTreeState m_params;
	std::array<std::array<std::atomic<float> *, 7>, 2> m_knob{};
	std::array<std::array<std::atomic<float> *, 4>, 2> m_switch{};
	std::array<std::atomic<float> *, 2> m_minus10{}, m_plug{};
	std::atomic<float> *m_power = nullptr, *m_link = nullptr;
	lemus::Artwork m_artwork;

	a3630::Unit m_unit;
	std::array<Lamps, 2> m_lamps;
	bool m_asleep = false, m_idleSleep = true;
	int m_quietSamples = 0;
	int64_t m_asleepSamples = 0;
	bool m_wasPowered = true;
	double m_rate = 48000;
	int m_modelVersion = kModelVersion;
	std::vector<float> m_zeros;

	std::atomic<bool> m_testSignal{false};
	double m_testTime = 0;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(A3630Processor)
};
