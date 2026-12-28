// The Matrix-1000 as a plugin: the machine (core/machine.h) with its real firmware; host MIDI into
// MIDI IN as a serial stream, MIDI OUT back to the host; the panel's 15 keys, VOLUME and POWER. The
// battery RAM (patches 000-199, the settings, the calibration) is the session's state: a session
// reopens the unit as it was (its patch, its mode), not from a power-on.
//
// A new instance is a unit as it leaves the factory: re-initialized and calibrated. The first time
// the machine starts on a computer it runs its own calibration (core/warm.h) in the background, which
// takes a while, and keeps the result in Lemus's folder; every new instance after that starts from it.
#pragma once

#include "matrix1000/core/machine.h"

#include "host/Artwork.h"
#include "host/MidiOut.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class Matrix1000Processor : public juce::AudioProcessor, public lemus::ArtworkUser {
public:
	// os: OS v1.11 (U804, 32 KB); patches: the patch ROM (U803, 64 KB); banks: the factory patches
	// 000-199 as a SysEx file of single patches, or null: a new unit then has them in its memory
	// (received through MIDI IN at the first start), else banks 0-1 start blank.
	Matrix1000Processor(const juce::MemoryBlock *os, const juce::MemoryBlock *patches, lemus::Artwork artwork = {},
	                    const juce::MemoryBlock *banks = nullptr);
	~Matrix1000Processor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "Matrix-1000"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }
	bool isMidiEffect() const override { return false; }
	// The envelopes' longest release (a little over 30 s at 63) [manual: no figure; from the firmware's
	// table, to measure].
	double getTailLengthSeconds() const override { return 30.0; }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }
	const lemus::Artwork &artwork() const { return m_artwork; }

	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }
	bool romsLoaded() const { return m_romOk; }

	// Panel -> machine, queued for the audio thread (matrix1000::Board::Key order).
	void setKey(int key, bool down);
	// POWER (the front rocker): off stops the unit (silence, dark panel); on starts the firmware
	// again from the battery RAM, as at power-on. Saved with the session.
	bool powered() const { return m_powered.load(); }
	void setPowered(bool on);

	// Machine -> panel, copied at the end of each block.
	struct Display {
		std::array<uint8_t, 3> digits{}; // segments a-g, dp (1 = lit)
		uint8_t leds = 0;                // Patch, Channel, Fine Tune, Units, Data Dump, Ext. Funct.
	};
	Display display() const;
	// What the bar says: "" when ready, else e.g. "CALIBRATING (first start)".
	juce::String status() const;

	// Tests and tools.
	std::vector<uint8_t> ram() const;
	void setRam(const std::vector<uint8_t> &ram); // as after a session load
	bool warmingUp() const { return m_warming.load(); }
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	void waitForWarmUp();
	juce::File warmCacheFile() const; // the factory state, with or without banks 0-1
	bool factoryBanks() const { return !m_banks.empty(); }
	matrix1000::Solvers solverStats() const;
	// MIDI OUT bytes made into the host's messages, as each block does with the UART's. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, int sample = 0);

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	// held: the panel keys down (bit per matrix1000::Board::Key). With none, the firmware is run past
	// its power-on (the version shown, then the patch) before the machine is handed over; with keys
	// held they are down from the reset and the power-on runs live, as the firmware's power-up
	// combinations need (Enter: re-initialization, owner's manual p. 39).
	// A unit with this battery RAM: started ahead (a plugin load or a session: not a power-on), or
	// live (POWER, or keys held through it): the firmware's start runs as the audio plays.
	std::unique_ptr<matrix1000::Machine> newMachine(const std::vector<uint8_t> *ram, uint32_t held = 0, bool live = false) const;
	void startWarmUp();
	std::vector<uint8_t> keptRam() const; // the first start's result in Lemus's folder, or empty
	void startNew();                      // a new unit in place of this one, as a new instance is

	struct KeyEvent {
		int key;
		bool down;
	};

	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_volume = nullptr;
	lemus::Artwork m_artwork;
	std::vector<uint8_t> m_os, m_patches, m_banks;
	bool m_romOk = false;
	int m_modelVersion = kModelVersion;
	std::atomic<double> m_rate{48000}; // (a first start's thread reads it)

	std::unique_ptr<matrix1000::Machine> m_machine;
	std::unique_ptr<matrix1000::Machine> m_pending; // a machine built off the audio thread, swapped in
	std::unique_ptr<matrix1000::Machine> m_retired; // the one a swap replaced, freed off the audio thread
	int m_warmed = 0; // the first start's calibration handed over (under m_swapLock)
	juce::SpinLock m_swapLock;
	std::thread m_warmThread;
	std::mutex m_loadLock; // one session at a time
	std::atomic<bool> m_warming{false}, m_cancelWarm{false}, m_powered{true}, m_asleep{false};

	juce::SpinLock m_queueLock;
	std::vector<KeyEvent> m_queue;
	std::atomic<uint32_t> m_keysDown{0}; // the panel keys held, kept while the unit is off
	lemus::MidiOut m_midiOut; // the bytes at MIDI OUT made into messages (audio thread)

	mutable juce::SpinLock m_displayLock;
	Display m_display;
	matrix1000::Solvers m_solvers;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Matrix1000Processor)
};
