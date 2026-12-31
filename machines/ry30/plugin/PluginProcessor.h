// The RY30 as a plugin: the machine (core/machine.h) at the host's rate. OUTPUT (L/MONO, R) is the
// main output, INDIV OUT 1 and 2 the machine's other outputs, each mono (off until the host turns
// them on; which voices go there is each voice's OUTPUT setting, as on the unit). VOLUME, the DATA
// slider, the control wheel and the PARAMETER selector are parameters; the panel's keys and pads go
// to the key matrix, a footswitch to the FOOT SW jack. The host's MIDI goes into MIDI IN as bytes on
// the line, and what the unit sends comes out of MIDI OUT. On SYNC: HOST the host's transport is
// MIDI clock, Start, Stop and Song Position into MIDI IN; on SYNC: PATTERN each MIDI note plays a
// stored pattern instead (core/patternplayer.h). The whole unit is saved with the session: a plugin
// load is not a power-on; the rear's POWER is.
#pragma once

#include "ry30/core/machine.h"
#include "ry30/core/patternplayer.h"

#include "host/Artwork.h"
#include "host/MidiClock.h"
#include "host/MidiOut.h"
#include "host/PatternNotes.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace ry30 {
// The panel's places for the user's brand marks, each the box docs/panel.json measures for it
// (HardwareView.cpp).
std::vector<lemus::ArtworkPlace> artworkPlaces();
} // namespace ry30

class RY30Processor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::Timer {
public:
	// program: the program EPROM; wave1, wave2: XJ293A0, XJ294B0; lcdFont: the HD44780's character ROM
	// (MAME's hd44780_a00.bin), which the LCD is drawn from. All are needed.
	RY30Processor(const juce::MemoryBlock *program, const juce::MemoryBlock *wave1, const juce::MemoryBlock *wave2, const juce::MemoryBlock *lcdFont,
	              lemus::Artwork artwork = {});
	~RY30Processor() override { stopTimer(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "RY30"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; } // MIDI OUT (machine.cmake MIDI_OUT)
	bool isMidiEffect() const override { return false; }
	// The firmware's own sequencer plays with no notes coming in (RULES.md, "The shell").
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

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
	// In the standalone app, which has no transport for SYNC to follow: the panel has no SYNC: HOST
	// there, a state from a DAW with it on loads with it off (setStateInformation), and the unit takes
	// MIDI clock from the app's MIDI input (SYNC CLOCK set to MIDI). The app sets this for its whole
	// process, so it holds for a machine the host makes later too (State > Reset, ROMs added): the
	// processor's own wrapperType is set only for the one JUCE makes at the start.
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool romLoaded() const { return m_machine != nullptr && m_machine->board().hasProgram() && m_waveOk && m_lcdFont.size() == 4096; }
	// The firmware's version as it prints it ("1.10").
	const juce::String &firmware() const { return m_firmware; }
	// The HD44780's character ROM: 16 bytes a character code, rows 0-7 of a 5 x 8 character in bits
	// 4-0 (empty: none loaded).
	const std::vector<uint8_t> &lcdFont() const { return m_lcdFont; }

	// The panel's keys (ry30::Key) and pads (kPadBase + ry30::Pad, with a velocity), queued for the
	// audio thread.
	static constexpr int kPadBase = 100;
	void setKey(int key, bool down, float velocity = 1.0f);
	// A footswitch in the FOOT SW jack (rear), pressed or let go.
	void setFootswitch(bool pressed);
	// POWER (rear).
	bool powered() const { return m_powered.load(); }
	void setPowered(bool on);
	// Whether the host has an INDIV OUT on (0, 1).
	bool indivOn(int jack) const;
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	bool synced() const { return m_sync->load() >= 0.5f; }
	// SYNC: PATTERN: each MIDI note plays a stored pattern, of the hundred the unit is on (its own 000 to 099, or the presets), the
	// unit on MIDI clock as on HOST. A pattern starts later than its note, by the time the RY30 takes to be set to it and started;
	// that is reported as latency too.
	static constexpr int kPatternNote = 24;
	bool patterns() const { return m_patterns->load() >= 0.5f; }

	// What the panel shows, copied at the end of each block.
	struct Display {
		uint8_t text[2][ry30::kLcdColumns]{};
		uint8_t cgram[64]{};
		bool on = false;
		int cursor = -1; // 0-47, -1 none
		bool blink = false, underline = false;
		bool beatLed = false, senseLed = false;
		std::array<bool, ry30::kKeyCount> keys{};
		std::array<bool, ry30::kPadCount> pads{};
		bool footswitch = false;
		bool running = false; // the sequencer (core/board.h kRunningAddr)
		int pattern = -1;     // the one a note plays
		double bpm = 0;       // and its tempo
	};
	Display display() const;

	ry30::Machine &machineForTests() { return *m_machine; }
	// MIDI OUT bytes made into the host's messages, as each block does with the SCI's. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi);
	// The longest SysEx sent: JUCE's MidiBuffer keeps an event's size, and its size with a 6-byte
	// header, in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;

	// The most panel pixels a millimetre the editor draws (its largest window on a Retina screen).
	static constexpr float kSharpPxPerMm = 10.0f;

	static constexpr const char *kVolumeId = "volume", *kDataId = "data", *kWheelId = "wheel", *kSelectorId = "selector", *kSyncId = "sync", *kPatternsId = "patterns";
	// The PARAMETER selector's positions as the panel prints them, top to bottom.
	static const juce::StringArray &selectorNames();

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void applyControls();
	void midiIn(const juce::MidiMessageMetadata &m);
	void takeMidiOut(juce::MidiBuffer &midi);
	void patternsOnOff(bool on);
	void patternsFresh();
	void playPatterns(int at);
	void timerCallback() override; // the latency: a DAW may change SYNC on the audio thread, where nothing can tell it so

	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	int m_modelVersion = kModelVersion;
	std::unique_ptr<ry30::Machine> m_machine;
	bool m_waveOk = false;
	std::vector<uint8_t> m_lcdFont;
	juce::String m_firmware;
	std::atomic<float> *m_volume = nullptr, *m_data = nullptr, *m_wheel = nullptr, *m_selector = nullptr, *m_sync = nullptr, *m_patterns = nullptr;
	double m_rate = 48000;
	std::atomic<bool> m_powered{true}, m_powerChange{false}, m_asleep{false}, m_footswitch{false};
	std::array<std::vector<float>, ry30::Machine::kOutputs> m_bufs;

	// SYNC: the host's transport as MIDI clock (24 ppqn), Start/Stop and Song Position
	lemus::MidiClock m_clock;
	// The firmware's lag, reported as latency on top of the resampler's so the host lines the sound
	// up with its grid: a step's first voice keys on 3.0 ms after its MIDI clock on average (2.7-3.5
	// ms over five presets at 120 BPM, 2.1-4.5 ms step by step; each further voice of a step about
	// 2.3 ms later), and a MIDI note's 3.1 ms after its first byte (median; 2.5-3.6 ms). The two
	// match, so the host's notes need no holding back to land with the steps.
	static constexpr double kFirmwareLagSeconds = 0.0030;
	// A start mid-song: Song Position, then Continue once the firmware has found the place. It
	// locates in its main loop with the message in RAM 07E0 (F2) until done, and a Continue before
	// then is lost: nothing plays. The locate takes 5 ms near the top to 31 ms at measure 151 of a
	// song of 1-measure parts, more for more parts (docs/firmware.md), so the Continue waits for
	// 07E0 to clear, looked at every half millisecond, rather than for a time.
	static constexpr uint16_t kSystemMessageAddr = 0x07e0;
	static constexpr uint16_t kPatternModeAddr = 0x07de; // 1 in pattern mode, 0 in song mode (tried on the firmware, playing and stopped)
	bool m_syncWas = false, m_ownClock = false; // SYNC in the last block; turned off, SYNC CLOCK still to go back
	static constexpr double kLocatePoll = 0.0005, kLocateFloor = 0.003, kLocateGiveUp = 0.5;
	static constexpr double kLocateLongest = 0.031; // s (docs/firmware.md, "The locate"): a start in a song goes so long before its first clock
	static constexpr double kStartTaken = 0.010; // s: the unit has taken a start by then, and can be stopped
	int m_startedAt = -(1 << 20); // the sample the last start went at, from this block's first
	int m_stopping = -1; // samples since a jump's stop, the start after it still to go; -1 none pending
	int m_locating = -1; // samples since the Song Position, -1 none pending
	int m_locatingFor = 0; // it
	bool m_locateSeen = false; // 07E0 held the message since

	// SYNC: PATTERN
	lemus::PatternNotes m_notes{kPatternNote, ry30::PatternPlayer::kPatterns};
	ry30::PatternPlayer m_player;
	ry30::PatternPlayer::Keys m_users{};  // the panel's keys and the footswitch, as the user has them
	bool m_byNotes = false;               // m_player has the unit: SYNC is on PATTERN
	bool m_leaving = false;               // or it no longer is, and the unit still being stopped
	bool m_leavesTo = false;              // for HOST (else OFF)
	int m_latency = 0, m_patternLate = 0; // what is reported, and PATTERN's more

	lemus::MidiOut m_midiOut; // the bytes at MIDI OUT made into messages (audio thread)

	struct KeyEvent {
		int key;
		bool down;
		float velocity;
	};
	juce::SpinLock m_queueLock;
	std::vector<KeyEvent> m_queue;
	std::vector<uint8_t> m_pendingState, m_pendingRam;
	bool m_pendingSync = false; // SYNC as that session has it: turned off since (automation, the app), the unit still goes back
	std::atomic<bool> m_haveState{false};
	juce::SpinLock m_stateLock;
	std::vector<uint8_t> m_stateCopy;

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RY30Processor)
};
