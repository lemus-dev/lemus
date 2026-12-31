#pragma once

#include "tr909/core/machine.h"
#include "tr909/core/patternplayer.h"
#include "tr909/core/revisions.h"
#include "tr909/core/voiceboard.h"

#include "host/Artwork.h"
#include "host/MidiClock.h"
#include "host/HeldMidi.h"
#include "host/PatternNotes.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <limits>
#include <vector>

// The TR-909: the original firmware (v4.0) on its CPU board model, driving the voicing board model
// through the trigger and accent latches. MIDI goes into the firmware's own MIDI IN, as on the
// unit: notes play the voices (velocity sets the accent), the knobs follow control changes. With
// SYNC on HOST, the 909 is put in its MIDI sync mode and the host transport is sent to it as MIDI clock,
// start or song position and continue, and stop. On PATTERN each note plays a stored pattern instead
// (core/patternplayer.h). Without the firmware ROM it is its voicing board
// alone, played from MIDI ("voice mode"); without a sample ROM, its voice is silent.
class TR909Processor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::Timer {
public:
	// firmware: the 8 KB program ROM (tr909_v4.ic609), or null for voice mode. hihat, crash, ride:
	// the 32 KB sample ROMs, each null for none. artwork: the panel's brand marks (host/Artwork.h),
	// none by default. v1: the version 1.0 program ROM (tr909_v1.ic609), whose loader
	// makes the factory patterns (core/factory.h), or null for none.
	TR909Processor(const juce::MemoryBlock *firmware, const juce::MemoryBlock *hihat, const juce::MemoryBlock *crash,
	               const juce::MemoryBlock *ride, lemus::Artwork artwork = {}, const juce::MemoryBlock *v1 = nullptr);
	~TR909Processor() override { stopTimer(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "TR-909 Rhythm Composer"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; } // the MIDI OUT jack (machine.cmake MIDI_OUT)
	bool isMidiEffect() const override { return false; }
	// With no notes coming in its own sequencer plays, so its tail is endless: hosts that stop
	// calling a plugin once its tail has passed with no notes coming in (Bitwig's "Trust plugin"
	// suspend, Cubase) would stop it for good. Idle, it sleeps by itself.
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	juce::AudioProcessorValueTreeState &params() { return m_params; }
	bool romLoaded() const { return m_romOk; } // the firmware: false is voice mode
	bool sampleRomLoaded(tr909::Voice v) const;
	bool voiceAsleep() const { return m_asleep; } // idle: the voicing board is skipped
	// The model version a session is saved with (the state's "model"), so old projects keep their
	// sound: a change to the model that changes the sound bumps kModelVersion and keeps the old
	// behaviour for sessions saved with an older version.
	static constexpr int kModelVersion = 1;
	// With SYNC, the firmware's steps reach the voices about 3.2 ms after the host's grid on
	// average (it takes each MIDI clock at its panel scan, then places the step's triggers at the
	// next), and a MIDI note's about 1.8 ms after the note. The plugin reports the first as its
	// latency, so the host lines the steps up with its grid, and holds the host's MIDI back by the
	// difference (by all of it in voice mode, where notes skip the firmware), so notes stay on theirs.
	static constexpr double kLatencySeconds = 0.0032;
	static constexpr double kFirmwareNoteSeconds = 0.0018;
	// SYNC: PATTERN: the 96 patterns' notes, from Bank I PATTERN 1 1 up. A pattern starts later than its note, by the time the
	// 909 takes to be stopped, set to it and started (PatternPlayer::late); that is reported as latency too, and the other
	// MIDI held back.
	static constexpr int kPatternNote = 24;
	bool patterns() const { return m_romOk && m_patterns->load() > 0.5f; } // (without the ROM no pattern can play: notes stay the voices')
	int modelVersion() const { return m_modelVersion; }
	const lemus::Artwork &artwork() const { return m_artwork; }
	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); } // the view reads it when it's built

	// The panel's knobs: parameter id and name, in the order the host's slots take them.
	struct Knob {
		const char *id, *name;
		float def;
	};
	static const std::vector<Knob> &knobs();

	// Panel -> machine, queued and applied at the start of the next audio block, in order.
	using Key = tr909::Machine::Key;
	void setKey(Key key, bool down);
	// True when the v1.0 ROM made the memory a new 909 held (Bank I: patterns 1-8 and track 1),
	// which a new instance starts with.
	bool hasFactoryPatterns() const { return m_factory != nullptr; }
	// The battery RAM as it would be loaded with a session, and the CPU restarted warm.
	void setRam(const std::vector<uint8_t> &ram);
	std::vector<uint8_t> ram() const;
	// Plays a voice from the panel or a tool: a MIDI note into the firmware (or straight to the
	// voicing board in voice mode).
	void playNote(int note, int velocity);
	// The rear panel's MULTI OUT jacks: a cable in one takes its voice out of the mix (the jack's
	// switching contact) to the plugin's output of that name; with none, every voice is in the
	// main pair and the jack outputs are silent. Saved with the session. outputOn: whether the
	// host has that output turned on (a cable into an output it has off goes nowhere).
	void setCable(tr909::Voice v, bool in) { m_cables[size_t(v)] = in; }
	bool cable(tr909::Voice v) const { return m_cables[size_t(v)]; }
	bool outputOn(tr909::Voice v) const;
	// The rear's POWER switch. Off: silence, no MIDI out, the panel dark, the keys and MIDI in
	// ignored; the CPU and the board stand still and the battery keeps the memory. On: the power-on
	// (boot()): the firmware's boot, the master mute, the thumps. Not saved: a session always loads
	// switched on, and warm (warmStart()). Message thread.
	void setPower(bool on);
	bool powered() const { return m_powered; }
	// MIDI OUT bytes made into the host's messages, as each block does with the CPU's. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi)
	{
		for (size_t i = 0; i < count; ++i)
			midiOutByte(bytes[i], 0, midi);
	}
	// The standalone app has no transport to follow, so no SYNC: HOST: a session's SYNC goes off as it loads
	// there, and the firmware back from MIDI to INT. After that the firmware's own TEMPO MODE stays as
	// the player sets it (MIDI: the clock from a MIDI input). The app's type, not the processor's own
	// wrapperType: a 909 the host makes later (once ROMs are added) has none.
	bool standalone() const { return juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone; }
	// Which unit this is, by its serial number: the board has the production changes up to it
	// (core/revisions.h, SN p.7), from the earliest units (360100) to the late board (426700 up,
	// the default). Changing it re-solders parts: the voices' circuits are rebuilt at their operating
	// points. Saved with the session. Message thread.
	void setSerial(int serial);
	int serial() const { return m_serial; }
	// The clap's trimmer TM ("tm" parameter, its wiper 0-1) as the unit left the factory.
	static double factoryTm();
	// The board's parts: the calibrated unit's, with a serial's production changes and BD PITCH's
	// C14 and R27 ("bdpitch", Hz).
	static tr909::Calibration calibration(int serial, double bdPitchHz);
	// SERVICE's scope: two probes on the board (VoiceBoard::setProbe: "hc.env1", "mix.mhc"), each
	// recorded at the board's rate into a ring with the trigger lines (channel 2: a bit per voice,
	// Voice order), from the next block. While a probe is on, the board doesn't sleep, as a unit
	// on the bench doesn't. "" takes a probe off. Message thread.
	static constexpr int kProbeFrames = 1 << 17;
	void setProbe(int channel, const juce::String &where);
	juce::String probe(int channel) const;
	bool probeFound(int channel) const { return m_probeOk[size_t(channel & 1)]; } // false: no such node
	double probeRate() const { return m_board.internalRate(); }
	uint32_t probeWritten() const { return m_probeWrite.load(std::memory_order_acquire); }
	void readProbe(int channel, float *dst, int n, uint32_t end) const; // the n frames up to `end`

	// Machine -> UI.
	struct Snapshot {
		std::array<float, size_t(tr909::Machine::Led::Count)> leds{};
		std::array<int, 3> digits{{15, 15, 15}}; // the MEAS/TEMPO display's BCD codes (10-15 blank)
		std::array<float, tr909::kVoices> voices{}; // each voice's jack level, for the UI
		int syncMode = 0;     // the firmware's: 0 INT, 1 MIDI, 2 DIN
		bool synced = false;  // the host transport is driving the clock
		bool running = false; // the sequencer is running (its START flag)
		bool powered = true;  // the rear's POWER switch
		int pattern = -1;     // the one a note plays (0-95)
		double bpm = 0;       // and its tempo
		int tempo = -1;       // the firmware's tempo value (VV:30) in INT sync, which it runs at; -1 none
	};
	Snapshot snapshot() const;
	// The CPU board (tools: its RAM and a trace while the audio thread is idle).
	tr909::Machine &machineForTools() { return m_machine; }
	// What the board's circuit solvers did since prepare(), per partition (VoiceBoard::solverStats):
	// tools (tools/corners), between blocks.
	std::vector<tr909::VoiceBoard::SolverStats> solverStats() const { return m_board.solverStats(); }

	// TEMPO (VR601) rotation to the BPM the v4.0 firmware runs at after a power-on or a session
	// load with the knob there, and back. The firmware follows the knob with a dead band (13FC,
	// docs/firmware.md "Sync"), so a knob turned later can run a step either side of this: the
	// panel shows snapshot().tempo, what it runs at. tempoBpmOf: the BPM of a tempo value (VV:30).
	static double tempoBpm(double rotation);
	static double tempoRotation(double bpm);
	static double tempoBpmOf(int value);

	// MIDI notes, the v4.0 key assignment (SN p.14): each voice's first note.
	static int noteFor(tr909::Voice v);
	static int voiceOfNote(int note); // -1 if none

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
	tr909::Controls currentControls() const;
	void handleMidi(const juce::MidiMessage &m);
	void voiceModeNote(int note, int velocity);
	void runSync(int n, juce::MidiBuffer &events);
	bool trackPlay() const; // the firmware in track play (else pattern play)
	// Track play: how long the firmware takes to find song position `s` (16ths) in the track,
	// counting its measures from the battery RAM, and whether that is past the end of a track that
	// doesn't CYCLE.
	struct Locate {
		double seconds;
		bool pastEnd;
	};
	Locate locate(int s) const;
	void renderBoard(float *l, float *r, int n, int offset);
	void midiOutByte(uint8_t b, int at, juce::MidiBuffer &out);
	void boot(); // switched on: the CPU from reset (the battery RAM as it is), the board's power-on
	// A 909 that has been on a while: the CPU from reset run past its boot at once, writes dropped,
	// the board left at its operating points. A new instance (State: Reset too) and a session load.
	// Under the callback lock or before prepare.
	void warmStart();
	static constexpr double kWarmSeconds = 1.0;
	void syncFresh(bool running); // runSync's bookkeeping for a firmware just booted or loaded
	void patternsFresh();         // and SYNC: PATTERN's
	void patternsOnOff(int n, bool on);
	void timerCallback() override; // the latency: a DAW may change SYNC on the audio thread, where nothing can tell it so

	juce::AudioProcessorValueTreeState m_params;
	std::vector<std::atomic<float> *> m_knobValues;
	std::atomic<float> *m_tempo = nullptr, *m_accent = nullptr, *m_sync = nullptr, *m_patterns = nullptr, *m_tm = nullptr;
	std::atomic<float> *m_bdPitch = nullptr;
	float m_bdPitchSet = 0; // BD PITCH as the board has it (under the callback lock)
	int m_serial = tr909::kLateSerial;
	// the scope (setProbe): wanted on the message thread, set on the audio thread
	juce::SpinLock m_probeLock;
	std::array<juce::String, tr909::VoiceBoard::kProbes> m_probeWant;
	std::atomic<bool> m_probeDirty{false};
	std::array<std::atomic<bool>, tr909::VoiceBoard::kProbes> m_probeOk{};
	bool m_probing = false;
	std::array<std::vector<float>, tr909::VoiceBoard::kProbes + 1> m_probeRing;
	std::atomic<uint32_t> m_probeWrite{0};

	tr909::Machine m_machine;
	tr909::VoiceBoard m_board;
	bool m_romOk = false;
	std::array<bool, 3> m_samplesOk{}; // hh, crash, ride
	lemus::Artwork m_artwork;
	double m_rate = 44100;
	int m_modelVersion = kModelVersion;
	tr909::Controls m_lastControls;
	bool m_asleep = false;
	// A boot is the 909 switched on: the board's power-on (VoiceBoard::powerOn, its master mute) at
	// the next block.
	std::atomic<bool> m_powerOn{false};
	std::atomic<bool> m_powered{true};
	std::array<float *, tr909::kVoices> m_jacks{}; // this block's MULTI OUT buses with a cable in, that the host turned on
	std::array<std::atomic<bool>, tr909::kVoices> m_cables{};

	// Voice mode: a MIDI note's trigger, high for one panel scan, as the firmware's.
	std::array<int, tr909::kVoices> m_voiceTrig{}; // samples left of each voice-mode trigger
	int m_trigSamples = 0;
	// The host's MIDI, held back until it is due (kLatencySeconds, kFirmwareNoteSeconds).
	lemus::HeldMidi m_heldMidi;
	juce::MidiBuffer m_events, m_ownEvents; // this block's MIDI IN: all of it, and SYNC's and the panel's alone
	juce::MidiBuffer m_noteEvents;          // and the notes that pick patterns
	std::vector<float> m_monoRight;                    // the right output when the host has only one
	int64_t m_samples = 0;        // since prepareToPlay, at the block's start
	int m_latency = 0;
	double m_stateAcc = 0; // the CPU's states owed to the samples run (a fraction)

	// Host sync: the firmware's sync mode is stepped with SHIFT + TEMPO MODE (a key macro).
	lemus::MidiClock m_clock;
	int64_t m_syncSamples = 0;                // samples run (runSync's own count)
	int64_t m_stopAt = -(int64_t(1) << 40);   // the sample of the last stop sent
	static constexpr double kStopGap = 0.004; // s between starts and stops: the firmware takes one at its next panel scan (2 ms), and margin; closer, they mix (a start right after a stop plays one step and stops)
	int m_syncMacro = 0;    // samples to the macro's next step
	int m_syncRan = 0;      // the last block's
	int m_syncMacroStep = 0;
	bool m_loaded = false; // a session just loaded, its sequencer running
	bool m_toInt = false; // standalone: a session's MIDI sync still to step back to INT
	// The firmware finishes a stop on its next clock tick: with no clock after the stop (the host
	// stopped) it stays running and ignores the next song position. So the clock runs on for
	// kTailClocks clocks after a stop the host makes, on its grid.
	static constexpr int kTailClocks = 2;
	// In track play a stop that comes sooner after a clock than 0.36 to 0.39 of one (at 60 to 260 BPM) isn't
	// finished by those: the firmware ignores the next song position, and the track plays on from where it was.
	int64_t m_lastClock = -(int64_t(1) << 40); // the sample of the last clock sent while it plays
	static constexpr double kStopAfter = 0.5;  // clocks
	int m_wrapClocks = 0;                        // clocks still to send between a stop and the start that follows it at once
	static constexpr double kWrapClock = 0.0024; // s after that stop: its scan first
	// A song position is taken by the firmware's main loop, a pass after it comes; a continue that
	// comes before that pass is over starts the sequencer where it stopped and the position is lost.
	// So the continue goes kSppGap after the song position.
	int64_t m_sppAt = -1; // the sample the song position of the start under way went at, -1 none
	int m_spp = 0;        // that song position
	double m_sppGap = 0;  // that start's gap (s): kSppGap and kLocatePerMeasure for each measure before it
	static constexpr double kSppGap = 0.006;            // the bytes, the main loop's pass, the locate's own start
	static constexpr double kLocatePerMeasure = 0.0003; // the locate steps through the track a measure at a time (0.27 ms each)

	// SYNC: PATTERN
	lemus::PatternNotes m_notes{kPatternNote, tr909::PatternPlayer::kPatterns};
	tr909::PatternPlayer m_player;
	tr909::PatternPlayer::Keys m_keys{}; // as the user has them
	bool m_byNotes = false;              // m_player has the 909: SYNC is on PATTERN
	bool m_leaving = false;              // or it no longer is, and the 909 still being stopped
	int m_bootFor = 0;                   // samples until the firmware is up after POWER
	int m_patternLate = 0;               // samples from a note to its pattern's first clock

	struct KeyEvent {
		Key key;
		bool down;
	};
	juce::SpinLock m_queueLock;
	std::vector<KeyEvent> m_queue;
	std::vector<uint8_t> m_uiMidi, m_uiMidiTaken;
	std::unique_ptr<std::array<uint8_t, tr909::Machine::kRamSize>> m_factory; // the factory memory, made once
	bool m_running = false; // the sequencer, as its MIDI out tells it (FA/FB start, FC stop)
	juce::String m_loadedBoard; // the session's whole board as loaded (kept as is in voice mode)
	bool m_loadedRunning = false;
	// The MIDI OUT jack's bytes made into messages (running status kept across blocks)
	uint8_t m_outStatus = 0;
	std::array<uint8_t, 2> m_outData{};
	int m_outCount = 0;

	mutable juce::SpinLock m_snapLock;
	Snapshot m_snap;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TR909Processor)
};
