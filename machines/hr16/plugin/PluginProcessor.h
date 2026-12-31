// The HR-16 (or HR-16:B) as a plugin: the machine (core/machine.h) at the host's rate. The VOLUME and
// data sliders are parameters; the panel's keys and pads go to the key matrix. OUT 1 is the main
// output, OUT 2 a stereo output after it (off until the host turns it on: as on the unit, what the
// mix sends there isn't heard on OUT 1). The host's MIDI goes into MIDI IN as bytes on the line, and
// what the unit sends comes out. On SYNC: HOST the host's transport is MIDI clock, Start, Stop and
// Song Position into MIDI IN; on SYNC: PATTERN each MIDI note plays a stored pattern instead
// (core/patternplayer.h). The whole unit is saved with the session: a plugin load is not a
// power-on; the rear's POWER is.
#pragma once

#include "hr16/core/machine.h"
#include "hr16/core/patternplayer.h"

#include "host/Artwork.h"
#include "host/MidiClock.h"
#include "host/MidiOut.h"
#include "host/PatternNotes.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <limits>
#include <memory>
#include <vector>

namespace hr16 {
enum class Model { Hr16, Hr16b };
// The panel's places for the user's brand marks, each the box docs/panel.json measures for it
// (HardwareView.cpp).
std::vector<lemus::ArtworkPlace> artworkPlaces(Model model);
} // namespace hr16

class Hr16Processor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::Timer {
public:
	// program: the 27C256 firmware EPROM as read; u16, u15: the sound mask ROMs; lcdFont: the HD44780's
	// character ROM (MAME's hd44780_a00.bin), which the LCD is drawn from. All are needed.
	Hr16Processor(hr16::Model model, const juce::MemoryBlock *program, const juce::MemoryBlock *u16, const juce::MemoryBlock *u15,
	              const juce::MemoryBlock *lcdFont, lemus::Artwork artwork = {});
	~Hr16Processor() override { stopTimer(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return m_model == hr16::Model::Hr16b ? "HR-16:B" : "HR-16"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }
	bool isMidiEffect() const override { return false; }
	// With no notes coming in its own sequencer plays, so its tail is endless: hosts that stop
	// calling a plugin once its tail has passed with no notes coming in (Bitwig's "Trust plugin"
	// suspend, Cubase) would stop it for good. Idle, it sleeps by itself. (A hit's own tail: the
	// longest sound at the lowest tune, 6 s; docs/improvements.md, "Tail".)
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
	// Model 2 raised the output to Lemus's level standard (RULES.md): 16.3 dB over model 1's, on every
	// output. A session saved with model 1 keeps its level.
	static constexpr int kModelVersion = 2;
	static constexpr double kLevelDb = 16.3;
	int modelVersion() const { return m_modelVersion.load(); }
	float outputGain() const { return modelVersion() < 2 ? 1.0f : juce::Decibels::decibelsToGain(float(kLevelDb)); }
	juce::AudioProcessorValueTreeState &params() { return m_params; }
	// In the standalone app, which has no transport for SYNC to follow: the panel has no SYNC: HOST
	// there, a state from a DAW with it on loads with it off (setStateInformation), and the unit takes
	// MIDI clock from the app's MIDI input. The app sets this for its whole process, so it holds for a
	// machine the host makes later too (State > Reset, ROMs added): the processor's own wrapperType
	// is set only for the one JUCE makes at the start.
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	hr16::Model model() const { return m_model; }
	bool romLoaded() const { return m_machine != nullptr && m_machine->board().hasProgram() && m_lcdFont.size() == 4096; }
	// The firmware's version as it prints it at power-on ("2.00", "1.09").
	const juce::String &firmware() const { return m_firmware; }
	// The HD44780's character ROM: 16 bytes a character code, rows 0-7 of a 5 x 8 character in bits
	// 4-0 (empty: none loaded).
	const std::vector<uint8_t> &lcdFont() const { return m_lcdFont; }

	// The panel's keys (hr16::Key) and pads (kPadBase + hr16::Pad, with a velocity), queued for the
	// audio thread.
	static constexpr int kPadBase = 100;
	void setKey(int key, bool down, float velocity = 1.0f);
	// POWER (rear).
	bool powered() const { return m_powered.load(); }
	void setPowered(bool on);
	// Whether the host has OUT 2 on.
	bool out2On() const;
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	bool synced() const;
	// SYNC: PATTERN: each MIDI note plays a stored pattern, 00 on note 24, the unit on MIDI clock as on HOST. A pattern starts later
	// than its note, by the time the HR-16 takes to stop and start; that is reported as latency too.
	static constexpr int kPatternNote = 24;
	bool patterns() const { return m_patterns->load() >= 0.5f; }

	// What the panel shows, copied at the end of each block.
	struct Display {
		uint8_t text[2][16]{};
		uint8_t cgram[64]{};
		bool on = false;
		int cursor = -1; // 0-31, -1 none
		bool blink = false, underline = false;
		uint8_t leds = 0xff; // the LED latch, active low (bit 0: PATT high, SONG low)
		std::array<bool, hr16::kKeyCount> keys{};
		std::array<bool, hr16::kPadCount> pads{};
		int pattern = -1; // the one a note plays
		double bpm = 0;   // and its tempo
	};
	Display display() const;

	hr16::Machine &machineForTests() { return *m_machine; }
	// MIDI OUT bytes made into the host's messages, as each block does with the UART's. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi);
	// The longest SysEx sent: JUCE's MidiBuffer keeps an event's size, and its size with a 6-byte
	// header, in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;

	// The most panel pixels a millimetre the editor draws (its largest window on a Retina screen).
	static constexpr float kSharpPxPerMm = 10.4f;

	static constexpr const char *kVolumeId = "volume", *kSliderId = "slider", *kSyncId = "sync", *kPatternsId = "patterns";

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void applyControls();
	void midiIn(const juce::MidiMessageMetadata &m);
	void takeMidiOut(juce::MidiBuffer &midi);
	void patternsOnOff(bool on);
	void patternsFresh();
	void playPatterns(int at);
	void timerCallback() override; // the latency: a DAW may change SYNC on the audio thread, where nothing can tell it so

	hr16::Model m_model;
	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	std::atomic<int> m_modelVersion{kModelVersion};
	std::unique_ptr<hr16::Machine> m_machine;
	std::vector<uint8_t> m_lcdFont;
	juce::String m_firmware;
	std::atomic<float> *m_volume = nullptr, *m_slider = nullptr, *m_sync = nullptr, *m_patterns = nullptr;
	double m_rate = 48000;
	std::atomic<bool> m_powered{true}, m_powerChange{false}, m_asleep{false};
	std::array<std::vector<float>, hr16::Dm3ag::kOutputs> m_bufs;

	lemus::MidiClock m_clock; // SYNC: the host's transport as MIDI clock (24 ppqn), Start/Stop and Song Position

	// SYNC: PATTERN
	lemus::PatternNotes m_notes{kPatternNote, hr16::PatternPlayer::kPatterns};
	hr16::PatternPlayer m_player;
	hr16::PatternPlayer::Keys m_users{};  // the panel's keys, as the user has them
	bool m_byNotes = false;               // m_player has the unit: SYNC is on PATTERN
	bool m_leaving = false;               // or it no longer is, and the unit still being stopped
	bool m_opened = false;                // the unit is as a session saved on PATTERN had it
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
	bool m_pendingSync = false; // SYNC as that session has it
	std::atomic<bool> m_haveState{false};
	juce::SpinLock m_stateLock;
	std::vector<uint8_t> m_stateCopy;

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Hr16Processor)
};
