#pragma once

#include "Service.h"
#include "tr606/core/machine.h"
#include "tr606/core/patternplayer.h"
#include "tr606/core/tempo.h"
#include "tr606/core/voiceboard.h"

#include "host/Artwork.h"
#include "host/DinClock.h"
#include "host/PatternNotes.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <limits>

// The TR-606: the original firmware on its CPU board model, driving the voice board model. MIDI
// notes play the voices directly (velocity 100 and up accents). With SYNC on HOST, the host transport
// is the DIN sync input (the run level and 24 clocks a quarter note); on PATTERN each note plays a
// stored pattern (core/patternplayer.h); otherwise RUN/STOP and TEMPO run the unit. Without the
// CPU's ROM it is its voice board alone, played from MIDI ("voice mode").
class TR606Processor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::Timer {
public:
	// rom: the CPU's 2 KB mask ROM (d650c-128.ic4), or null for voice mode.
	// artwork: the panel's brand marks (host/Artwork.h), none by default.
	explicit TR606Processor(const juce::MemoryBlock *rom, lemus::Artwork artwork = {});
	~TR606Processor() override { stopTimer(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }
	const juce::String getName() const override { return "TR-606 Drumatix"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	// endless (JUCE's kInfiniteTail): its own sequencer runs inside processBlock, and a host that stops
	// calling a plugin once its tail has passed with no notes coming in (Bitwig's "Suspend: Trust
	// plugin") would never start it again. It still sleeps by itself when settled.
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }
	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}
	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	juce::AudioProcessorValueTreeState &params() { return m_params; }
	// In the standalone app, which has no transport for SYNC to follow: the panel has no SYNC there,
	// and a state from a DAW loads with SYNC off (setStateInformation). The app sets this for its
	// whole process, so it holds for a machine the host makes later too (State > Reset, ROMs added):
	// the processor's own wrapperType is set only for the one JUCE makes at the start.
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool romLoaded() const { return m_romOk; }
	bool voiceAsleep() const { return m_asleep; } // idle: the voice board is skipped
	// The model version a session is saved with (the state's "model"), so old projects keep their
	// sound: a change to the model that changes the sound bumps kModelVersion and keeps the old
	// behaviour for sessions saved with an older version.
	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	const lemus::Artwork &artwork() const { return m_artwork; }
	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }

	// Panel -> machine, queued and applied at the start of the next audio block, in order.
	enum Key : int { Step1 = 0, Clear = 16, Function = 17, Group = 18, Tap = 19, RunStop = 20 }; // steps 0-15
	void setKey(int key, bool down);
	// Tests and tools: the RAM as it would be loaded with a session, and the CPU restarted. Not for
	// use while the audio thread runs.
	void setRam(const std::vector<uint8_t> &ram);
	std::vector<uint8_t> ram() const;

	// Machine -> UI.
	struct Snapshot {
		std::array<float, 16> steps{};
		std::array<float, 2> groups{}; // PATTERN GROUP I, II
		float run = 0;                 // BATTERY CHECK/RUN
		std::array<float, tr606::kSections> sections{}; // each section's output level, for the UI
		bool running = false;
		bool synced = false; // the host transport is driving the clock
		int pattern = -1;    // the one a note plays (0-31)
		bool power = true;
		double bpm = 120;
	};
	Snapshot snapshot() const;
	std::vector<tr606::VoiceBoard::SolverStats> solverStats() const { return m_board.solverStats(); }
	const tr606::VoiceBoard &board() const { return m_board; }

	// Tests: the CPU's last step: when (samples since prepareToPlay) and its instrument lines.
	struct Step {
		int64_t at = -1;
		uint16_t data = 0;
	};
	Step lastStep() const { return m_lastStep; }

	// POWER: the VOLUME knob's switch, off at the knob's fully anticlockwise end (its parameter at 0,
	// from the panel, automation or a session alike). Off: silent, the LEDs dark, the CPU, the clock,
	// RUN/STOP and MIDI dead. On: the CPU starts from reset, stopped, with the battery-backed
	// patterns kept. setPower (tools) switches it off whatever VOLUME says.
	// SERVICE (plugin/HardwareService.cpp, Service.h): the four trimmers. Message thread. TM3
	// rebuilds the voice board at its operating point (the audio waits for it); the clocks follow at
	// once. Saved with the session; a session without them loads at the factory's trims.
	void setService(const tr606::service::Settings &);
	tr606::service::Settings service() const;
	// What trimmer i's procedure reads with the settings in force (S1 p.8): TP2's and TP3's periods
	// (s, TP3 with TEMPO at FAST), TP's noise (V rms), TP1's period (s).
	double trimReading(int trim) const;
	// The voice board's calibration for these settings (the measured unit's, TM3 where they say).
	static tr606::Calibration calibrationFor(const tr606::service::Settings &);

	void setPower(bool on) { m_power = on; }
	bool powered() const { return m_power && m_volume->load() > 0.0f; }

	// Plays a voice from the panel or a tool: a MIDI note, at the next block.
	void playNote(int note, int velocity);
	// MIDI note -> voice (kBit*), 0 if none: the General MIDI drum notes for the same sounds.
	static uint16_t noteVoice(int note);
	static constexpr int kAccentVelocity = 100;
	// The trigger the CPU's PI2 gives (~1.15 ms, docs/firmware.md), which MIDI notes copy.
	static constexpr double kTriggerSeconds = 0.00115;
	// With SYNC, the firmware raises its trigger 2.1-3.3 ms after its step's clock edge (it polls the
	// clock on its 1.8 ms interrupt), 2.7 ms on average. The plugin reports that as its latency, so the
	// host lines the steps up with its grid, and holds MIDI notes (which skip the CPU) back by as
	// much, so they stay on theirs.
	static constexpr double kLatencySeconds = 0.0027;
	// SYNC: PATTERN: the notes of PATTERN GROUP I's 1-16, then II's. A pattern starts later than its note, by the time the 606
	// takes to be stopped, set to it and started (PatternPlayer::late); that is reported as latency too, and the other MIDI
	// held back.
	static constexpr int kPatternNote = 24;
	bool patterns() const { return m_romOk && m_patterns->load() > 0.5f; } // (without the ROM no pattern can play: notes stay the voices')

	static constexpr const char *kModeId = "mode";
	static constexpr const char *kInstrumentId = "instrument";
	static constexpr const char *kScaleId = "scale";

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
	tr606::Controls currentControls() const;
	void applyPanelSwitches();
	void handleMidi(const juce::MidiMessage &m);
	void timerCallback() override; // the latency: a DAW may change SYNC on the audio thread, where nothing can tell it so
	void resetPatterns();

	juce::AudioProcessorValueTreeState m_params;
	struct KnobRef {
		const char *id;
		double tr606::Controls::*field;
		std::atomic<float> *value = nullptr;
	};
	std::vector<KnobRef> m_knobs;
	std::atomic<float> *m_tempo, *m_mode, *m_instrument, *m_scale, *m_sync, *m_patterns, *m_volume;

	juce::SpinLock m_uiNoteLock;
	std::vector<std::pair<int, int>> m_uiNotes; // playNote's, for the next block

	tr606::service::Settings m_service; // under the callback lock
	std::atomic<double> m_intSeconds{tr606::Machine::kIrqSeconds}, m_cpuHz{tr606::service::kCpuHz},
	    m_tempoFixed{tr606::TempoOsc::kFixedOhms};

	tr606::Machine m_machine;
	tr606::VoiceBoard m_board;
	tr606::TempoOsc m_osc;
	bool m_romOk = false;
	lemus::Artwork m_artwork;
	double m_rate = 44100;
	int m_modelVersion = kModelVersion;

	// A MIDI note's own trigger: its voices' lines and the pulse, as the CPU would give them.
	int m_midiPulse = 0; // samples left
	uint16_t m_midiBits = 0;
	bool m_asleep = false;
	tr606::Controls m_lastControls;
	bool m_runFF = false; // the RUN/STOP flip-flop
	bool m_tapDown = false;
	// SYNC: the host as the DIN sync master, and a careful one (as ro-mono-303's). The first clock never comes sooner than
	// kSyncGap of the CPU's interrupt periods after RUN, ~2.1 ms: a clock that comes with RUN can be missed, the pattern
	// then starting on the one after, a clock late for the whole run (about every other start did). The clocks stay high
	// and low for as long at least. Before RUN rises again it has been low for kSyncStop periods, so the firmware has
	// seen the stop.
	lemus::Follow m_follow;
	lemus::DinClock m_din;
	static constexpr double kSyncGap = 1.15, kSyncStop = 3;
	int m_runLowSamples = 1 << 20;
	std::atomic<bool> m_power{true};
	bool m_wasPowered = true;
	float m_outGain = 1.0f;
	std::vector<uint8_t> m_tclk; // the tempo oscillator's pulses into the open hat's shut-off, per sample of the block

	// The host's note-ons, held back by the latency until they are due; with SYNC on PATTERN its control changes too.
	struct Held {
		int64_t due; // in samples since prepareToPlay
		std::array<uint8_t, 3> data;
	};
	std::array<Held, 256> m_held{};
	int m_heldFirst = 0, m_heldCount = 0;
	int64_t m_samples = 0;
	int m_latency = 0;

	// SYNC: PATTERN
	lemus::PatternNotes m_notes{kPatternNote, tr606::PatternPlayer::kPatterns};
	tr606::PatternPlayer m_player;
	tr606::PatternPlayer::Panel m_panel; // MODE and the keys, as the user has them
	bool m_byNotes = false;              // it is on
	int m_patternLate = 0;               // samples more than kLatencySeconds from a note to its pattern
	Step m_lastStep;

	struct KeyEvent {
		int key;
		bool down;
	};
	juce::SpinLock m_queueLock;
	std::vector<KeyEvent> m_queue;

	mutable juce::SpinLock m_snapLock;
	Snapshot m_snap;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TR606Processor)
};
