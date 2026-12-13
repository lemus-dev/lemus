#pragma once

#include "bbe362/core/unit.h"

#include "host/Artwork.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

// The BBE 362: both channels of its one chip, LO CONTOUR and PROCESS turning both, FUNCTION and POWER.
// Stereo in and out (A left, B right), or mono (A alone).
class Bbe362Processor : public juce::AudioProcessor, public lemus::ArtworkUser {
public:
	explicit Bbe362Processor(lemus::Artwork artwork = {});
	~Bbe362Processor() override = default;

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
	// After the input stops: the coupling capacitors (0.1 s each) take the last of it under the hiss
	// within a second (tools/plugintest measures it).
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

	bbe362::Controls controls() const;
	bool powered() const { return m_power->load() > 0.5f; }
	bool functionIn() const { return m_function->load() > 0.5f; }
	double inputDb() const { return m_input->load(); }
	// The lamps as the last block left them: the CLIP LEDs (0-1) and whether the supply is up.
	float clipLed(int ch) const { return m_clip[size_t(ch & 1)].load(); }
	bool lampsLit() const { return m_lit.load(); }

	// Knob rotation (0-1) from the dots' reading (1-9), and back.
	static double rotationOf(double dots) { return (dots - 1.0) / 8.0; }

	void setTestSignal(bool on) { m_testSignal = on; }
	bool asleep() const { return m_idle.asleep; }
	void setIdleSleep(bool on) { m_idleSleep = on; }
	const bbe362::Unit &unit() const { return m_unit; }

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
	void writeTestSignal(juce::AudioBuffer<float> &, int channels);

	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_lo, *m_process, *m_function, *m_power, *m_input;
	lemus::Artwork m_artwork;

	bbe362::Unit m_unit;
	bbe362::Controls m_set;
	double m_inputSet = 0;
	struct Idle {
		bool asleep = false;
		int quietSamples = 0;
	} m_idle;
	bool m_idleSleep = true;
	bool m_wasPowered = true;
	double m_rate = 48000;
	int m_modelVersion = kModelVersion;

	std::array<std::atomic<float>, 2> m_clip{};
	std::atomic<bool> m_lit{true};

	std::atomic<bool> m_testSignal{false};
	double m_testTime = 0;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Bbe362Processor)
};
