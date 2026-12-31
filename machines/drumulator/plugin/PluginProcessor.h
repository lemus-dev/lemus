// The Drumulator as a plugin: the machine (core/machine.h) at the host's rate. The panel's two
// knobs and the slider are parameters; its keys and pads go to the key matrix. MIX OUT is the main
// output, the eight channel jacks and MET/TRIG OUT the outputs after it. MIDI notes play the
// sounds with OS 3.0's own note map and velocity levels; while the unit's MIDI mode listens (EXT
// CLOCK held, RUN/STOP), the host's MIDI goes into its MIDI IN instead. With SYNC on HOST, the
// host's transport is a 24 ppqn clock into CLK/CASS IN (the unit's EXTERNAL CLOCK mode takes it). On
// PATTERN each note plays a stored segment instead (core/patternplayer.h). The whole unit is saved
// with the session: a plugin load is not a power-on; the rear's POWER is.
#pragma once

#include "drumulator/core/machine.h"
#include "drumulator/core/patternplayer.h"

#include "host/Artwork.h"
#include "host/Follow.h"
#include "host/PatternNotes.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <limits>
#include <vector>

class DrumulatorProcessor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::Timer {
public:
	// program: the OS EPROM (8 KB), or null for voice mode; sound: the four sound ROMs (1E 3E 4E 5E);
	// tape: a recording of the factory's tape (a WAV), or null: with it a new instance's memory
	// holds the factory's segments, without it the memory is cleared (Machine::factoryState).
	DrumulatorProcessor(const juce::MemoryBlock *program, std::array<const juce::MemoryBlock *, 4> sound, lemus::Artwork artwork = {},
	                    const juce::MemoryBlock *tape = nullptr);
	~DrumulatorProcessor() override { stopTimer(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "Drumulator"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	// With no notes coming in its own sequencer plays, so its tail is endless: hosts that stop
	// calling a plugin once its tail has passed with no notes coming in (Bitwig's "Trust plugin"
	// suspend, Cubase) would stop it for good. Idle, it sleeps by itself. (A hit's own tail: the
	// ride, 16,372 samples at 20,833 Hz, and the filters after it, 0.9 s.)
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return {}; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }
	const lemus::Artwork &artwork() const { return m_artwork; }

	// The model version a session is saved with, so old projects keep their sound: a change that
	// changes the sound bumps it and keeps the old behaviour for older sessions.
	// Model 2 raised the output to Lemus's level standard (RULES.md): 8.9 dB over model 1's, on every
	// output. A session saved with model 1 keeps its level.
	static constexpr int kModelVersion = 2;
	static constexpr double kLevelDb = 8.9;
	int modelVersion() const { return m_modelVersion.load(); }
	float outputGain() const { return modelVersion() < 2 ? 1.0f : juce::Decibels::decibelsToGain(float(kLevelDb)); }
	juce::AudioProcessorValueTreeState &params() { return m_params; }
	// In the standalone app, which has no transport for SYNC to follow: the panel has no SYNC there,
	// and a state from a DAW loads with SYNC off (setStateInformation). The app sets this for its
	// whole process, so it holds for a machine the host makes later too (State > Reset, ROMs added):
	// the processor's own wrapperType is set only for the one JUCE makes at the start.
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool romLoaded() const { return m_hasProgram; }

	// The panel's keys and pads (drumulator::Key), queued for the audio thread.
	void setKey(int key, bool down);
	// POWER (rear).
	bool powered() const { return m_powered.load(); }
	void setPowered(bool on);
	// The rear's channel jacks (drumulator::Jack), the plugin's outputs after the main one, each
	// playing while the host has it on. As on the unit, the sound stays in MIX OUT either way.
	static constexpr const char *kJackNames[drumulator::kJacks] = {"LO TOM", "H/M TOMS", "CLAVE/COWB", "CLAP", "RIDE",
	                                                                "HATS", "SNARE/RIM", "BASS", "MET/TRIG"};
	// Whether the host has the jack's output on.
	bool outputOn(int jack) const;
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	bool synced() const;
	// SYNC: PATTERN: each MIDI note plays a stored segment, from 11 up, the unit on EXTERNAL CLOCK as on HOST. A segment starts
	// later than its note, by the time the Drumulator takes to be stopped, set to it and started; that is reported as latency
	// too.
	static constexpr int kPatternNote = 24;
	bool patterns() const { return m_hasProgram && m_patterns->load() >= 0.5f; } // (without the program none can play: notes stay the sounds')

	// What the panel shows, copied at the end of each block.
	struct Display {
		drumulator::Machine::Display lights;
		std::array<bool, drumulator::kKeyCount> keys{};
		bool midiMode = false; // the unit listening on its MIDI IN
		int segment = -1;      // the one a note plays (0-35: 11-66)
		double bpm = 0;        // and its tempo
	};
	Display display() const;

	// MIDI note -> the firmware's sound number (0 clave .. 11 low tom), 12 the metronome, -1 none:
	// OS 3.0's table (0x18A3, notes 35-60), the same without the program ROM.
	int soundForNote(int note) const;
	// A MIDI note played from the panel or a tool, at the next block.
	void playNote(int note, int velocity);

	drumulator::Machine &machineForTests() { return m_machine; }

	// With SYNC, the firmware starts a step's sound 0.5-0.85 ms after CLK/CASS IN's pulse, 0.7 ms on
	// average (EXTERNAL CLOCK mode, tools/plugintest): reported as latency on top of the resampler's,
	// so the host lines the steps up with its grid, and MIDI notes (which skip the sequencer) are
	// held back by as much, so they stay on it too.
	static constexpr double kLatencySeconds = 0.0007;

	static constexpr const char *kMixId = "mix", *kClickId = "metronome", *kSliderId = "slider", *kSyncId = "sync", *kPatternsId = "patterns";
	// SERVICE: the board's adjustments (SM p.18): the tom filters' IF trimmers RT4 (low tom) and RT3
	// (mid/hi toms), their wipers 0-1, by default where the SM's procedure leaves them. Host
	// parameters, saved with the session.
	static constexpr const char *kRt4Id = "rt4", *kRt3Id = "rt3";
	// The test points LT OSC and MT OSC jumpered (the procedure: the filter resonates). Not saved.
	void setOscJumper(int tom, bool on) { m_jumper[size_t(tom & 1)] = on; }
	bool oscJumper(int tom) const { return m_jumper[size_t(tom & 1)].load(); }
	static double factoryTrim();
	// SERVICE's scope: the jack its probe is on (-1 off, 0..kJacks-1 a channel jack, kJacks MIX OUT;
	// a jack is rendered for it whether the host has its output on or not). Its samples, in volts,
	// go into a ring the editor reads: readProbe copies the newest n (oldest first). Not saved.
	void setProbe(int jack) { m_probe = jack; }
	int probe() const { return m_probe.load(); }
	static constexpr int kProbeRing = 1 << 14;
	void readProbe(float *out, int n) const;
	double sampleRate() const { return m_rate; }

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void handleMidi(const juce::MidiMessage &m);
	void applyControls();
	void patternsOnOff(bool byNotes);
	void patternsFresh();
	void playPatterns(int at);
	void timerCallback() override; // the latency: a DAW may change SYNC on the audio thread, where nothing can tell it so

	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	std::atomic<int> m_modelVersion{kModelVersion};
	drumulator::Machine m_machine;
	bool m_hasProgram = false;
	std::array<int8_t, 26> m_noteMap{};
	std::atomic<float> *m_mix = nullptr, *m_click = nullptr, *m_slider = nullptr, *m_sync = nullptr, *m_patterns = nullptr;
	std::atomic<float> *m_rt4 = nullptr, *m_rt3 = nullptr;
	std::array<std::atomic<bool>, 2> m_jumper{};
	std::array<bool, 2> m_jumperApplied{};
	std::atomic<int> m_probe{-1};
	std::array<float, kProbeRing> m_probeRing{};
	std::atomic<uint32_t> m_probeWrite{0};
	double m_rate = 0;
	std::atomic<bool> m_powered{true}, m_powerChange{false}, m_asleep{false};
	std::vector<float> m_mixBuf;
	std::array<std::vector<float>, drumulator::kJacks> m_jackBufs;

	// SYNC: the host's position as a 24 ppqn clock (pulses 1 ms long). Each of the song's 24ths goes
	// out once, at its own time. A start begins with the 16th the song is in: a host that compensates
	// latency runs the track ahead of its timeline, so a start from a bar comes a few ms past it, and
	// the 24ths of that 16th it has missed go out at once, a pulse and 2 ms low each (skipping the
	// first left every step a clock late). In a 16th's last clock the first pulse is the next 16th's.
	// The unit has no start and no place to go to: a loop's wrap, a click on the timeline and a stop keep
	// its 16ths on the host's by the clocks it is short of.
	lemus::Follow m_follow;
	static constexpr int64_t kNoTick = -(int64_t(1) << 40);
	int64_t m_lastTick = kNoTick;
	int64_t m_syncSent = 0; // clocks sent since RUN/STOP: the unit's place in the 16th
	int m_syncHigh = 0; // samples left of the pulse
	int m_syncLow = 0;  // samples the line stays low after it, before the next pulse
	int m_syncOwed = 0; // pulses still to send

	// SYNC: PATTERN
	lemus::PatternNotes m_notes{kPatternNote, drumulator::PatternPlayer::kPatterns};
	drumulator::PatternPlayer m_player;
	drumulator::PatternPlayer::Keys m_keys{}; // the panel's, as the user has them
	bool m_byNotes = false;                   // m_player has the unit: SYNC is on PATTERN
	bool m_leaving = false;                   // or it no longer is, and the unit still being stopped
	int m_latency = 0, m_patternLate = 0;     // what is reported, and PATTERN's more

	// The host's MIDI, held back by kLatencySeconds until due.
	struct HeldMidi {
		int64_t due; // samples since prepareToPlay
		juce::MidiMessage msg;
	};
	std::vector<HeldMidi> m_heldMidi;
	int64_t m_samples = 0;
	int m_hold = 0;

	struct KeyEvent {
		int key;
		bool down;
	};
	juce::SpinLock m_queueLock;
	std::vector<KeyEvent> m_queue;
	std::vector<std::pair<int, int>> m_uiNotes;
	std::vector<uint8_t> m_pendingState;
	std::atomic<bool> m_haveState{false};
	juce::SpinLock m_stateLock;
	std::vector<uint8_t> m_stateCopy;
	bool m_pendingPressed = false, m_copyPressed = false; // while a note pressed its keys

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DrumulatorProcessor)
};
