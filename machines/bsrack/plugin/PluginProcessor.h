// The Bass Station Rack as a plugin: the machine (core/machine.h) at the host's rate, every front-panel
// pot and switch a parameter, MIDI bytes into the unit's MIDI IN, FILTER INPUT as a side-chain (in the
// standalone app, the bar's switch: lemus::StandaloneInputUser). The EEPROM (the user programs and the
// global settings) is saved with the session: a plugin load is not a power-on.
#pragma once

#include "bsrack/core/machine.h"

#include "host/Artwork.h"
#include "host/StandaloneInput.h"
#include "host/TempoSync.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

class BassStationProcessor : public juce::AudioProcessor, public lemus::ArtworkUser, public lemus::StandaloneInputUser {
public:
	// rom: the program EPROM from the user's ROM folder (nullptr: none).
	explicit BassStationProcessor(const juce::MemoryBlock *rom = nullptr, lemus::Artwork artwork = {});
	~BassStationProcessor() override = default;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "Bass Station Rack"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; } // the MIDI OUT jack (machine.cmake MIDI_OUT)
	bool isMidiEffect() const override { return false; }
	// RELEASE at 10 is "10 seconds" (owner's manual p. 17) [to measure once the firmware runs].
	double getTailLengthSeconds() const override { return 12.0; }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }
	const lemus::Artwork &artwork() const { return m_artwork; }

	// The model version a session is saved with, so old projects keep their sound: a change that
	// changes the sound bumps it and keeps the old behaviour for older sessions.
	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }

	// SYNC: the DAW as the unit's MIDI clock (host/TempoSync.h), for a sound whose LFO goes by it (MIDI/LFO CLK). On in a new
	// instance; a session from before it had SYNC loads with it off, and so does the standalone app (it has no transport).
	static constexpr const char *kSyncId = "host_sync"; // ("sync" is the panel's OSC 1-2 SYNC)
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool synced() const { return m_sync->load() >= 0.5f && !standaloneApp(); }

	bool romLoaded() const { return m_machine.romLoaded(); }
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }

	// A button, from the panel (queued for the audio thread).
	void setButton(int button, bool down);
	// The host has FILTER INPUT (the side-chain) on: what it routes there plays through the filter.
	bool filterInRouted() const { return m_filterIn.load(std::memory_order_relaxed); }
	// A cable in the rear's EXTERNAL AUDIO INPUT, as the panel shows it: in a DAW, once the host has
	// the side-chain on and sound has come in, until the bus goes off (some hosts keep it on with
	// nothing routed); in the standalone app, the switch, your audio input. Only what the panel
	// shows: the jack has no switch, the filter takes whatever the bus brings.
	bool filterInPlugged() const { return standalone() ? standaloneInputOn() : m_filterHeard.load(std::memory_order_relaxed); }

	// What the panel shows (the display, its LEDs), copied at the end of each block.
	using Display = bsrack::Display;
	Display display() const;

	// The controls as the machine takes them, from the parameters.
	bsrack::Controls controls() const;

	// Parameter ids, in panel order (core/controls.h).
	static const char *potId(int pot);
	static const char *switchId(int sw);

	bsrack::Machine &machineForTests() { return m_machine; }
	// MIDI OUT bytes made into the host's messages, as each block does with the UART's (after
	// prepareToPlay). For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &out);
	// The longest SysEx sent: a juce::MidiBuffer keeps an event's size in 16 bits.
	static constexpr size_t kMaxSysex = 65535;

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();

	struct ButtonEvent {
		int button;
		bool down;
	};

	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	int m_modelVersion = kModelVersion;
	bsrack::Machine m_machine;
	std::atomic<float> *m_sync = nullptr;
	lemus::TempoSync m_tempo;
	std::atomic<bool> m_asleep{true}, m_filterIn{false}, m_filterHeard{false}; // the side-chain on; sound has come in on it
	std::vector<float> m_in;

	juce::SpinLock m_queueLock;
	std::vector<ButtonEvent> m_queue;
	std::vector<uint8_t> m_pendingEeprom;
	// MIDI OUT: the UART's bytes as messages (midiOutByte), into the block's MidiBuffer
	void midiOutByte(uint8_t b, int at, juce::MidiBuffer &out);
	juce::MidiBuffer m_midiOut;
	std::array<uint8_t, 512> m_outBytes{};
	std::array<uint64_t, 512> m_outAt{};
	uint8_t m_outStatus = 0;
	std::array<uint8_t, 2> m_outData{};
	int m_outCount = 0;
	std::vector<uint8_t> m_sysex; // F0 ... F7, reserved at prepareToPlay
	bool m_inSysex = false, m_sysexTooLong = false; // m_sysexTooLong: dropping it, up to its F7
	std::atomic<bool> m_haveEeprom{false};
	juce::SpinLock m_eepromLock;

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BassStationProcessor)
};
