// The Vortex as a plugin: the unit (core/unit.h) at the host's rate; its INPUT pot, REGISTER/PRESET
// and PARAMETER knobs and an expression pedal as parameters; the VALUE knob, the buttons and the
// footswitches as panel input; the whole board in the session (the 93C66's registers, the DSP's
// memories, the delay memory). A new instance boots on a worker thread as a unit just switched on;
// a session load is the unit as it was.
#pragma once

#include "vortex/core/unit.h"

#include "host/Artwork.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

#include <atomic>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

namespace vortex {

class VortexProcessor : public juce::AudioProcessor, public lemus::ArtworkUser {
public:
	// rom: firmware v1.1's EPROM (U5), needed.
	explicit VortexProcessor(const juce::MemoryBlock *rom, lemus::Artwork artwork = {});
	~VortexProcessor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "Vortex"; }
	bool acceptsMidi() const override { return false; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	// The delay memory holds 2.1 s; FEEDBACK near its top repeats for longer (measured across the
	// presets, tools/plugintest).
	// endless: 9B and 16B hold their loop with no input, as long as the unit runs, and a host that
	// stops calling a plugin once its tail has passed in silence (Bitwig, Cubase) would cut it
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	// One preset, named: hosts list it, and the VST3 validator fails an unnamed one.
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }
	const lemus::Artwork &artwork() const { return m_artwork; }

	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }

	bool romLoaded() const { return !m_rom.empty(); }
	bool booted() const { return m_ready.load(std::memory_order_acquire); }
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	// Blocks until the worker has finished booting (tests, tools).
	void waitForBoot();
	Unit &unitForTests() { return *m_unit; }

	// The power: the 9 V AC adaptor (the unit has no switch). Off: silent; the 93C66 keeps the
	// registers. On: a power-on, the firmware from reset with the buttons the panel holds already
	// down (REGISTER/PRESET and A/B: the user diagnostics).
	bool powered() const { return m_powered; }
	void setPowered(bool on);

	// Panel input, queued for the audio thread: a button or footswitch (Board::Switch), a detent of
	// the VALUE knob (+1 clockwise).
	void setSwitch(Board::Switch s, bool down);
	void turnValue(int detents) { queue({kTurn, detents, true}); }
	// The VALUE knob's detent as the firmware last read it (0-15), for the view.
	int valueDetent() const { return m_valueDetent.load(std::memory_order_relaxed); }

	// What the panel shows, the lit share of each segment and lamp since the last copy (each block).
	struct Display {
		float segments[2][8]{}; // MSD, LSD: a-g, dp
		float lamps[Board::kLampCount]{};
		bool relay = false;
		bool on = false;
	};
	Display display() const;

private:
	enum InputKind { kSwitch, kTurn };
	struct Input {
		InputKind kind;
		int value;
		bool down;
	};
	void queue(Input in);
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();

public:
	// The two detent knobs' positions as the panel prints them (docs/panel.json), clockwise from
	// position 1: their readouts.
	static const std::array<const char *, 16> kProgramNames, kParameterNames;

private:
	void startBoot(const std::array<uint16_t, kEepromWords> *eeprom, bool cold = false);
	void stopBoot();
	void applyControls();
	void publishDisplay();

	std::vector<uint8_t> m_rom; // a copy: the host's ROM set doesn't outlive the constructor
	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_input = nullptr, *m_program = nullptr, *m_parameter = nullptr, *m_pedal = nullptr,
	                   *m_pedalIn = nullptr;
	int m_modelVersion = kModelVersion;

	std::unique_ptr<Unit> m_unit;
	std::thread m_boot;
	std::atomic<bool> m_ready{false}, m_cancelBoot{false};
	juce::SpinLock m_audioLock;
	std::atomic<double> m_rate{48000.0};
	std::atomic<bool> m_asleep{false};

	std::vector<Input> m_inputs;
	juce::SpinLock m_inputsLock;
	std::atomic<uint32_t> m_held{0}; // the switches the panel holds (bit = Board::Switch)
	std::vector<float> m_silence, m_right;
	int m_turn = 0;              // VALUE detents still to turn (audio thread)
	double m_sinceDetent = 1e9;  // seconds since the last one
	int m_lastKnobs[3] = {-1, -1, -1};
	bool m_lastPedalIn = false;
	float m_lastPedal = -1;
	std::atomic<int> m_valueDetent{0};

	// the board's state, handed from the audio thread to whoever saves the session
	std::atomic<int> m_stateAsk{0};
	std::vector<uint8_t> m_stateCopy;
	bool m_powered = true;
	std::array<uint16_t, kEepromWords> m_offEeprom{};

	mutable juce::SpinLock m_displayLock;
	Display m_display;
	float m_seg[2][8]{}, m_lamps[Board::kLampCount]{};

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VortexProcessor)
};

} // namespace vortex
