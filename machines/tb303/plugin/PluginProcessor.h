#pragma once

#include "tb303/core/machine.h"
#include "tb303/core/midi.h"
#include "tb303/core/patternplayer.h"
#include "tb303/core/tempoclock.h"
#include "tb303/core/trims.h"
#include "tb303/core/units.h"
#include "tb303/core/voice.h"

#include "host/Artwork.h"
#include "host/DinClock.h"
#include "host/PatternNotes.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <limits>

// The TB-303: the original sequencer firmware on its CPU board model, driving the voice
// board model. MIDI notes play the voice directly (velocity >= 100 accents, legato slides),
// as the TB-03 and the TD-3 do. With SYNC on HOST, the host transport is the DIN
// sync input (run level and 24 ppqn clock); on PATTERN each note plays a stored pattern
// (core/patternplayer.h); otherwise RUN/STOP and TEMPO run the unit.
class TB303Processor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::Timer {
public:
	// rom: the CPU's 2 KB mask ROM (d650c-133.ic8); without it the machine stays silent.
	// artwork: the panel's brand marks (host/Artwork.h), none by default.
	explicit TB303Processor(const juce::MemoryBlock *rom, lemus::Artwork artwork = {});
	~TB303Processor() override { stopTimer(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "TB-303 Bass Line"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	// Its own sequencer plays without the host's notes, so its tail is endless: hosts that stop
	// calling a plugin once its tail has passed with no notes coming in (Bitwig's "Trust plugin"
	// suspend, Cubase) would stop the sequencer for good. Idle, it sleeps by itself (exact zeros).
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	juce::AudioProcessorValueTreeState &params() { return m_params; }
	bool romLoaded() const { return m_romOk; }
	bool voiceAsleep() const { return m_asleep; } // idle: the circuit model is skipped
	// The model version a session is saved with (the state's "model"), so old projects keep their
	// sound: a change to the model that changes the sound bumps kModelVersion and adds a Factory row
	// to UNIT for the Factory it replaces (core/units.h). A session saved with Factory by an older
	// version loads with that version's Factory row. Sessions saved before there was one are 1.
	// 2 (2026-12): the knobs against their dials, the unit refitted with them (tb303::unitCalibration),
	// TM3 at the service notes' 2.0 ms and FULL CUT OFF 2.3 kHz (a session saved before it keeps the
	// 2.5 ms and 2.3 kHz it saved). 3 (2026-12): VOLUME no longer moves where the VCA saturates (loud
	// accents flattened ~1 dB sooner at full VOLUME), ACCENT's and RESONANCE's tracks refitted, and the
	// VCA's turn-on click at each note's start. 4 (2026-12-17): CUT OFF opens from the start of its turn
	// (models 2 and 3 did nothing over its first 18 %), its pot's law as a user's unit measures it at every
	// position.
	static constexpr int kModelVersion = 4;
	static_assert(kModelVersion == tb303::kLatestModel);
	// With SYNC, the sequencer's gate rises about 1.6 ms after the host's grid on average: the
	// firmware's 1.8 ms interrupt polls the clock (each step lands 0.9-2.6 ms after its edge). The
	// plugin reports that as its latency, so the host lines the steps up with its grid, and holds
	// MIDI back by as much (it skips the CPU), so notes stay on theirs.
	static constexpr double kLatencySeconds = 0.0016;
	// SYNC: PATTERN: the 64 patterns' notes, from I A 1 up. A pattern starts later than its note, by the time the 303 takes to
	// be stopped, set to it and started (PatternPlayer::late); that is reported as latency too, and the other MIDI held back.
	static constexpr int kPatternNote = 24;
	bool patterns() const { return m_romOk && m_patterns->load() > 0.5f; } // (without the ROM no pattern can play: notes stay the voice's)
	int modelVersion() const { return tb303::unitModel(unit()); } // the model the unit on the bench plays on
	const lemus::Artwork &artwork() const { return m_artwork; }
	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); } // the view reads it when it's built

	// Panel -> machine. Queued and applied at the start of the next audio block, in order.
	void setKey(tb303::Machine::Key k, bool down);
	void toggleRun(); // RUN/STOP key (flip-flop in the clock circuit)
	// Tests and tools: writes a pattern into the battery-backed RAM and restarts the CPU, as
	// loading a session with it would. Not for use while the audio thread runs.
	void writePattern(int group, int section, int pattern, const std::vector<tb303::Machine::Step> &steps);

	// Machine -> UI.
	struct Snapshot {
		std::array<float, size_t(tb303::Machine::Led::Count)> leds{};
		bool running = false;
		bool synced = false; // host transport is driving the clock
		int pattern = -1;    // the one a note plays (0-63)
		bool powered = true; // VOLUME is off the OFF end (POWER SW)
		double bpm = 120;
		tb303::CpuLines lines;
		tb303::Voice::Probe probe;
		double cvRef = 1; // TM6: CV OUT's volts per octave
		double rate = 44100;
	};
	Snapshot snapshot() const;

	// The service trimmers (core/trims.h) from their parameters, TM1-TM6. A parameter at its
	// default gives the unit's exact value (parameters are floats).
	static constexpr const char *kTrimIds[6] = {"tm1", "tm2", "tm3", "tm4", "tm5", "tm6"};
	tb303::trims::Trims trims() const;
	// Whether trimmer i (0-5) is at the factory's trim: within 1e-4 of its travel counts (a host
	// may hand a parameter back a hair off), and gives the unit's exact value.
	bool trimAtFactory(int i) const;
	// The factory trims of a model. Model 1: TM3 at its fitted unit's 2.5 ms ring. From model 2 the
	// service notes' own 2.0 ms: a unit calibrated as Roland set it, brighter than both measured
	// units (2.65 and 2.8 ms, older units trimmed past the notes' 2.5 ms limit; decided 2026-12-06,
	// after 2.5 ms from 2026-12-03).
	static tb303::trims::Trims trimDefaults(int model = kModelVersion)
	{
		tb303::trims::Trims t;
		t.tm3 = tb303::trims::tm3For(model >= 2 ? 500.0 : tb303::unitCalibration(1).vcfRingHz);
		return t;
	}

	// The unit on the bench (SERVICE's UNIT row, core/units.h): its parts SERVICE doesn't show come from
	// the "unit" parameter. chooseUnit also turns TM3, TM4, TM5 and FULL CUT OFF to where that unit has
	// them (the factory's for Factory), as one gesture each; message thread.
	tb303::Unit unit() const { return tb303::Unit(juce::jlimit(0, tb303::kUnitCount - 1, juce::roundToInt(m_unit->load()))); }
	void chooseUnit(tb303::Unit u);
	// The trims and FULL CUT OFF a unit is found with: TM3, TM4, TM5 rotations and the FULL CUT OFF Hz.
	static std::array<double, 4> unitTrims(tb303::Unit u);

	// SERVICE view's instruments: the check points' signals, one frame per host sample, kept
	// while the view shows them (setScopeOn). The voice stays awake meanwhile, as the real
	// VCO runs on between notes.
	enum ScopeChannel { ScopeS1, ScopeTp6, ScopeTp1, ScopeTp2, kScopeChannels };
	void setScopeOn(bool on);
	// Frames written so far (wrapping); read channels at one such count to keep them aligned.
	uint32_t scopeWritten() const { return m_scopeWrite.load(std::memory_order_acquire); }
	// The n frames of a channel up to frame `end`, oldest first, into dst. n is at most half the ring.
	void readScope(int channel, float *dst, int n, uint32_t end) const;
	static constexpr int kScopeFrames = 1 << 15;

	// Tempo knob (0-1) to BPM: the IC6 oscillator with the 1M C-taper TEMPO pot (§ docs/model.md),
	// R18 + TM1 at rScale times its trimmed value.
	static double tempoBpm(double knob, double rScale = 1);
	static juce::String hzText(double hz);

	static constexpr const char *kModeId = "mode";
	static constexpr const char *kTrackId = "track";

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
	tb303::Controls currentControls() const;
	void applyCalibration();
	void handleMidi(const juce::MidiMessage &m);
	void renderVoice(float *out, int n, int tapAt = -1); // tapAt: where in the block's taps
	void processPoweredOff(juce::AudioBuffer<float> &buffer, const juce::MidiBuffer &midi);
	void timerCallback() override; // the latency: a DAW may change SYNC on the audio thread, where nothing can tell it so
	void resetPatterns();
	void wake() { m_asleep = false; m_quietSamples = 0; }

	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_tuning, *m_cutoff, *m_resonance, *m_envMod, *m_decay, *m_accent, *m_volume;
	std::atomic<float> *m_tempo, *m_waveform, *m_mode, *m_track, *m_sync, *m_patterns, *m_fullCutOff, *m_unit;
	std::array<std::atomic<float> *, 6> m_trims{};

	tb303::Machine m_machine;
	tb303::Voice m_voice;
	tb303::MidiDriver m_midi;
	bool m_romOk = false;
	lemus::Artwork m_artwork;
	double m_rate = 44100;
	std::array<float, 8> m_lastCal{}; // the trims, FULL CUT OFF and the unit as last applied
	bool calibrationChanged();

	// Clock generation
	tb303::TempoClock m_clock; // the internal tempo clock and its RUN monostable
	// Idle: once the voice has settled to silence it sleeps (renderVoice), skipping the circuit
	// model and putting out exact zeros, until its lines or controls change. The CPU keeps running.
	bool m_asleep = false, m_voiceGate = false;
	int m_quietSamples = 0;
	tb303::Voice::Probe m_quietFrom;
	tb303::Controls m_lastControls;
	bool m_internalRun = false;
	bool m_powered = true; // POWER SW, on VOLUME
	// SYNC: the host as the DIN sync master, and a careful one. The first clock never comes sooner than kSyncGap of the
	// CPU's interrupt periods after RUN, ~2.1 ms (a 303 can miss a clock that comes with RUN and start on the one after, a
	// clock late for the whole run: docs/sequencer.md 7.3; real masters wait ~9 ms), and the clocks stay high and low for
	// as long at least. Before RUN rises again it has been low for kSyncStop periods, so the firmware has seen the stop.
	lemus::Follow m_follow;
	lemus::DinClock m_din;
	static constexpr double kSyncGap = 1.15, kSyncStop = 3;
	int m_runLowSamples = 1 << 20;
	// SYNC: PATTERN
	lemus::PatternNotes m_notes{kPatternNote, tb303::PatternPlayer::kPatterns};
	tb303::PatternPlayer m_player;
	tb303::PatternPlayer::Panel m_panel; // as the user has it
	bool m_byNotes = false;              // it is on
	int m_patternLate = 0;               // samples from a note to its pattern's first clock
	bool m_midiActive = false;
	bool m_linesStale = false; // a session loaded the board: its lines go to the voice
	// The host's MIDI, held back by the latency (kLatencySeconds) until it is due.
	struct HeldMidi {
		int64_t due; // in samples since prepareToPlay
		uint8_t data[3];
		uint8_t size;
	};
	std::array<HeldMidi, 512> m_held{};
	int m_heldFirst = 0, m_heldCount = 0;
	int64_t m_samples = 0; // since prepareToPlay, at the block's start
	int m_latency = 0;

	// UI -> machine queue
	struct KeyEvent {
		int key; // -1 = run toggle
		bool down;
	};
	juce::SpinLock m_queueLock;
	std::vector<KeyEvent> m_queue;

	// Machine -> UI
	mutable juce::SpinLock m_snapLock;
	Snapshot m_snap;

	// Scope capture: a ring of frames per channel, and the block's taps before they go in.
	std::array<std::vector<float>, kScopeChannels> m_scope, m_tap;
	std::atomic<uint32_t> m_scopeWrite{0};
	std::atomic<bool> m_scopeOn{false};

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TB303Processor)
};
