// The Pro-One as a plugin: the machine (core/machine.h) at the host's rate, every panel control a
// parameter, MIDI playing its keyboard (notes C2-C5 are its 37 keys, others folded into them by
// octaves), pitch bend and CC 1 its wheels, the side-chain a cable in AUDIO IN (in the standalone app, the
// bar's switch: lemus::StandaloneInputUser), SYNC the DAW's clock in GATE/CLK IN, or notes playing the sequences
// (core/patternplayer.h). The sequences the firmware holds are saved with the session: a
// plugin load is not a power-on; the rear's POWER is.
#pragma once

#include "proone/core/machine.h"
#include "proone/core/patternplayer.h"

#include "host/Artwork.h"
#include "host/PatternNotes.h"
#include "host/StandaloneInput.h"
#include "host/StepClock.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <limits>
#include <vector>

class ProOneProcessor : public juce::AudioProcessor, public lemus::ArtworkUser, public lemus::StandaloneInputUser {
public:
	explicit ProOneProcessor(lemus::Artwork artwork = {});
	~ProOneProcessor() override = default;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "Pro-One"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	// Endless (JUCE's kInfiniteTail): the sequencer and arpeggiator run inside processBlock with no
	// notes coming in, and a host that stops calling a plugin once its tail has passed (Bitwig's
	// "Suspend: Trust plugin", Cubase) would stop them for good. It still sleeps by itself when
	// settled. RELEASE at 10 (a 25 s time constant) fades on as Q104 turns off below about 0.6 V at
	// U115-14: a note of the default sound at VOLUME 10 falls under -120 dBFS about 103 s after the
	// key is let go, at VOLUME 7 94 s (2026-12-01, at the Lemus level); tools/plugintest checks it.
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }
	static constexpr double kReleaseTailSeconds = 110.0;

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

	// The keyboard, from the panel (queued for the audio thread).
	void setKey(int key, bool down);
	// The wheels, from the panel: PITCH -1..1, MOD 0..1.
	void setWheels(double pitch, double mod);
	proone::Wheels wheels() const { return {m_pitchWheel.load(), m_modWheel.load()}; }
	// POWER (rear).
	bool powered() const { return m_powered.load(); }
	void setPowered(bool on);
	// A cable in the rear's AUDIO IN: in a DAW, its side-chain, once the host has the bus on and
	// sound has come in, until the bus goes off (processBlock); in the standalone app, the switch,
	// your audio input. In, J7's switch cuts the noise off, the jack takes what comes in and the
	// clock is AGATE.
	bool audioInPlugged() const { return standalone() ? standaloneInputOn() : m_audioIn.load(); }
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	// SYNC: the DAW's clock in the rear's GATE/CLK IN, a square at Sync Clock's step while it plays.
	// The LFO's square is cut off, as by any plug there. The app has no transport to follow.
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool synced() const { return m_sync->load() >= 0.5f && !patterns() && !standaloneApp(); }
	// SYNC: PATTERN: notes play SEQ 1 and SEQ 2, the bank switch and RECORD theirs, that clock too, and none presses a key.
	static constexpr int kFirstPattern = 24;
	bool patterns() const { return m_patterns->load() >= 0.5f; }

	// What the panel shows, copied at the end of each block.
	struct Display {
		std::array<bool, proone::Board::kKeys> keys{};
		bool gate = false;
		proone::Voice::Probe probe;
		int pattern = -1; // the sequence a note plays: 0 SEQ 1, 1 SEQ 2
	};
	Display display() const;

	// The controls as the machine takes them, from the parameters.
	proone::Controls controls() const;
	// MIDI note to key: C2-C5 (36-72) are C0-C3; others folded into that range by octaves.
	static int keyForNote(int note);
	// A key reaches GATE 5-10 ms after it goes down (the firmware's scan: docs/firmware.md), 7.5 ms
	// on average: reported with the voice's own latency, so a host puts its notes on the grid on
	// average (within the scan's +-2.5 ms, as the unit), as the SH-101 reports its key scan's.
	static constexpr double kLatencySeconds = 0.0075;
	// SYNC's clock goes this much after the DAW, which is before the firmware sees any key that goes
	// down with it, as on a unit that gets both at once: T1 is polled each ms, the keys take 5 to
	// 10. The latency taken off, a step comes 3 to 4 ms before its line.
	static constexpr double kClockSeconds = 0.0035;
	// Each instance its own unit: its own noise and drift (Machine::setSeed). fixedSeeds(true) or
	// PROONE_SEED=0 (the tools, the host test, lemus-render): the fixed streams, so renders repeat.
	static void fixedSeeds(bool on) { s_fixedSeeds = on; }

	proone::Machine &machineForTests() { return m_machine; }

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void handleMidi(const juce::MidiMessage &m);
	void letGo();
	proone::Controls played() const; // the controls with the hand on the sequencer's switches
	void playNotes(const juce::MidiBuffer &midi, int n, double steps);

	struct KeyEvent {
		int key;
		bool down;
	};

	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	std::vector<std::atomic<float> *> m_raw; // controls()'s parameters, by index (the .cpp's pid::)
	int m_modelVersion = kModelVersion;
	proone::Machine m_machine;
	static std::atomic<bool> s_fixedSeeds;
	std::array<int, proone::Board::kKeys> m_midiHeld{}; // MIDI notes holding each key
	std::array<bool, proone::Board::kKeys> m_panelHeld{};
	std::atomic<double> m_pitchWheel{0}, m_modWheel{0};
	// A session loaded: the machine settles at its settings at the next block's start
	std::atomic<bool> m_settle{false};
	double m_rate = 0;
	std::atomic<bool> m_powered{true}, m_powerChange{false}, m_asleep{false}, m_audioIn{false}; // m_audioIn: the DAW's cable
	std::vector<float> m_in;
	std::atomic<float> *m_sync = nullptr, *m_syncClock = nullptr;
	lemus::Follow m_follow;
	lemus::StepClock m_stepClock;
	std::vector<uint8_t> m_clk; // a block of it, 1 high
	std::atomic<float> *m_patterns = nullptr;
	lemus::PatternNotes m_notes{kFirstPattern, proone::PatternPlayer::kPatterns}; // SYNC: PATTERN
	proone::PatternPlayer m_player;
	std::vector<int8_t> m_bank; // a block of the bank switch, -1 OFF
	int m_bankNow = -1;
	bool m_byNotes = false; // PATTERN as the audio thread last applied it
	int m_leaving = 0;      // samples until the clock is SYNC's again, out of PATTERN; RECORD is the panel's before it, by m_recordSeen
	int m_recordSeen = 0;

	juce::SpinLock m_queueLock;
	std::vector<KeyEvent> m_queue;
	std::vector<uint8_t> m_pendingRam;
	uint8_t m_pendingSwitches = 0; // the session's, with it
	std::atomic<bool> m_haveRam{false};
	juce::SpinLock m_ramLock;
	std::vector<uint8_t> m_ramCopy;

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProOneProcessor)
};
