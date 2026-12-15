#pragma once

#include "la2a/core/unit.h"

#include "host/Artwork.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

// Two LA-2As, one a side, as two units are used for stereo (the manual, page 5), their TB2-6 (STEREO
// PARALLEL) joined or not: the bar's STEREO PARALLEL. Joined, both side chains drive both cells.
class La2aProcessor : public juce::AudioProcessor, public lemus::ArtworkUser {
public:
	explicit La2aProcessor(lemus::Artwork artwork = {});
	~La2aProcessor() override = default;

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
	// After the input stops the output is gone with it: the coupling capacitors and C5 settle under
	// -90 dB within a second.
	double getTailLengthSeconds() const override { return 1.0; }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	// The model version a session was saved with (a later change to the sound keeps old sessions as
	// they were).
	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }
	const lemus::Artwork &artwork() const { return m_artwork; }
	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }

	la2a::Controls controls() const;
	bool powered() const { return m_power->load() > 0.5f; }
	bool linkWanted() const { return m_link->load() > 0.5f; }
	bool linkActive() const { return m_linkActive; }
	bool compress() const { return m_mode->load() > 0.5f; } // the rear switch: COMPRESS, else LIMIT
	int meterMode() const { return juce::roundToInt(m_meter->load()); } // 0 OUTPUT +10, 1 GAIN REDUCTION, 2 OUTPUT +4
	double inputDb() const { return m_input->load(); }
	// The meter needle's deflection, 0 (rest) to 1 (0 VU) and on (+3 VU is 1.41), with VU ballistics.
	float needle() const { return m_needle.load(); }

	void setTestSignal(bool on) { m_testSignal = on; }
	bool asleep(int channel) const { return m_idle[size_t(channel & 1)].asleep; }
	void setIdleSleep(bool on) { m_idleSleep = on; }
	const la2a::Unit &unit(int channel) const { return units()[size_t(channel & 1)]; }

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
	void writeTestSignal(juce::AudioBuffer<float> &, int channels);
	void updateMeter(const juce::AudioBuffer<float> &, int n);

	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_gain, *m_peak, *m_meter, *m_power, *m_r37, *m_stereo, *m_input, *m_link, *m_mode;
	lemus::Artwork m_artwork;

	// the two units unlinked (the drawing's netlist as it is), and as a linked pair; one set runs
	std::array<la2a::Unit, 2> m_unit;
	std::array<la2a::Unit, 2> m_pair{la2a::Unit({}, true), la2a::Unit({}, true)};
	bool m_linkActive = false;
	std::array<la2a::Unit, 2> &units() { return m_linkActive ? m_pair : m_unit; }
	const std::array<la2a::Unit, 2> &units() const { return m_linkActive ? m_pair : m_unit; }
	struct Idle {
		bool asleep = false;
		int quietSamples = 0;
	};
	std::array<Idle, 2> m_idle;
	bool m_idleSleep = true;
	bool m_lockstep = false;
	bool m_wasPowered = true; // POWER at the last block: a change turns the units off or on
	double m_rate = 48000;
	int m_modelVersion = kModelVersion;
	double m_inputSet = 0;

	// VU ballistics: a critically damped second-order response, 300 ms to 99 % (IEC 60268-17).
	double m_vuPos = 1, m_vuVel = 0;
	std::atomic<float> m_needle{1}; // GAIN REDUCTION, none: 0 VU (prepareToPlay sets it for the state loaded)

	std::atomic<bool> m_testSignal{false};
	double m_testTime = 0;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(La2aProcessor)
};
