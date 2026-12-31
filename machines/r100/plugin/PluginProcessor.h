// The R-100 as a plugin: the machine (core/machine.h) at the host's rate. STEREO VOLUME and
// METRONOME VOLUME are parameters; the panel's keys, rockers and pads go to the touch sensor. The
// stereo jacks are the main output; OUTPUTS 1-8 and METRONOME are mono outputs after it (off until the
// host turns them on), METRONOME's with the click once a cable is in its jack (REAR). The host's MIDI goes into MIDI IN as bytes on the line, and what the unit sends comes out.
// On SYNC: HOST the host's transport is MIDI clock, Start, Stop and Song Position into MIDI IN; on
// SYNC: PATTERN each MIDI note plays a stored pattern instead (core/patternplayer.h). The whole unit is saved with the session: a plugin load is not a power-on; the rear's POWER is.
#pragma once

#include "r100/core/machine.h"
#include "r100/core/patternplayer.h"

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

namespace r100 {
// The panel's places for the user's brand marks, each the box docs/panel.json measures for it
// (HardwareView.cpp).
std::vector<lemus::ArtworkPlace> artworkPlaces();
} // namespace r100

class R100Processor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::Timer {
public:
	// u18, u16: the program EPROMs; u20: the sound mask ROM; lcdFont: the HD44780's character ROM
	// (MAME's hd44780_a00.bin), which the LCD is drawn from. All are needed. kab, kac: Kawai's
	// electronic and jazz/fusion kits for U24's socket (nullptr: none). factory: Kawai's factory
	// settings SysEx (R100.syx), the memory a new instance starts with (nullptr: none, the memory
	// starts erased).
	R100Processor(const juce::MemoryBlock *u18, const juce::MemoryBlock *u16, const juce::MemoryBlock *u20, const juce::MemoryBlock *lcdFont,
	              lemus::Artwork artwork = {}, const juce::MemoryBlock *kab = nullptr, const juce::MemoryBlock *kac = nullptr,
	              const juce::MemoryBlock *factory = nullptr);
	~R100Processor() override { stopTimer(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "R-100"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }
	bool isMidiEffect() const override { return false; }
	// With no notes coming in its own sequencer plays, so its tail is endless (hosts that stop calling
	// a plugin once its tail has passed would stop it for good). Idle, it sleeps by itself.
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

	// The model version a session is saved with, so old projects keep their sound.
	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }
	// In the standalone app, which has no transport for SYNC to follow: the panel has no SYNC: HOST
	// there, a state from a DAW with it on loads with it off (setStateInformation), and the unit takes
	// MIDI clock from the app's MIDI input. The app sets this for its whole process, so it holds for a
	// machine the host makes later too (State > Reset, ROMs added): the processor's own wrapperType
	// is set only for the one JUCE makes at the start.
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool romLoaded() const { return m_machine != nullptr && m_machine->board().hasProgram() && m_lcdFont.size() == 4096; }
	// The firmware's revision ("C", "B"), empty if unknown.
	const juce::String &revision() const { return m_revision; }

	// Kit: the sound ROM in U24's socket. A kit whose ROM isn't there plays as the stock one.
	enum Kit { kStock, kElectronic, kJazz, kKits };
	int kit() const { return juce::jlimit(0, int(kKits) - 1, juce::roundToInt(m_kit->load())); }
	bool hasKit(int kit) const { return kit == kStock || !m_kits[size_t(kit)].empty(); }

	// The panel's keys (r100::Key) and pads (kPadBase + pad 0-7, with a velocity), queued for the
	// audio thread.
	static constexpr int kPadBase = 100;
	void setKey(int key, bool down, float velocity = 1.0f);
	// POWER (rear).
	bool powered() const { return m_powered.load(); }
	void setPowered(bool on);
	// The outputs after the stereo pair, by their number as a bus: OUTPUTS 1-8, then METRONOME.
	// Whether the host has one on.
	static constexpr int kMetroOut = 9;
	bool outputOn(int bus) const;
	// A cable in the METRONOME jack (rear): its switching contact takes the click out of the stereo
	// mix, to the METRONOME output (nowhere, if the host has that off). Saved with the session.
	bool metronomeCable() const { return m_metroCable.load(); }
	void setMetronomeCable(bool in);
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	bool synced() const;
	// SYNC: PATTERN: each MIDI note plays a stored pattern, 00 to 99, the unit on MIDI clock as on HOST. A pattern starts later
	// than its note, by the time the R-100 takes to be set to it and started; that is reported as latency too.
	static constexpr int kPatternNote = 24;
	bool patterns() const { return m_patterns->load() >= 0.5f; }

	// What the panel shows, copied at the end of each block.
	struct Display {
		uint8_t dots[2][16][8]{}; // the LCD, per character 8 rows of 5 dots (bit 4 leftmost), cursor and blink in
		char text[2][17]{};       // its character codes, for tests
		bool on = false;
		uint8_t ports[5]{}; // the CPU's port pins P0-P3, then the 4300h latch: the LEDs (HardwareView.cpp)
		std::array<bool, r100::kKeyCount> keys{};
		int pattern = -1; // the one a note plays
		double bpm = 0;   // and its tempo
	};
	Display display() const;

	r100::Machine &machineForTests() { return *m_machine; }
	// MIDI OUT bytes made into the host's messages, as each block does with the UART's. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi);
	// The longest SysEx sent: JUCE's MidiBuffer keeps an event's size, and its size with a 6-byte
	// header, in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;

	// The most panel pixels a millimetre the editor draws (its largest window on a Retina screen).
	static constexpr float kSharpPxPerMm = 8.0f;

	static constexpr const char *kVolumeId = "volume", *kMetronomeId = "metronome", *kSyncId = "sync", *kKitId = "kit", *kPatternsId = "patterns";

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void applyControls();
	void applyKit();
	void midiIn(const juce::MidiMessageMetadata &m);
	void takeMidiOut(juce::MidiBuffer &midi);
	void patternsOnOff(bool on);
	void patternsFresh();
	void playPatterns(int at);
	void timerCallback() override; // the latency: a DAW may change SYNC on the audio thread, where nothing can tell it so

	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	int m_modelVersion = kModelVersion;
	std::unique_ptr<r100::Machine> m_machine;
	std::vector<uint8_t> m_lcdFont;
	juce::String m_revision;
	std::array<std::vector<uint16_t>, kKits> m_kits; // each kit's sound ROM as words (the stock one if none has another)
	int m_kitIn = kStock;                            // the one in the socket
	std::atomic<float> *m_volume = nullptr, *m_metronome = nullptr, *m_sync = nullptr, *m_kit = nullptr, *m_patterns = nullptr;
	double m_rate = 48000;
	std::atomic<bool> m_powered{true}, m_powerChange{false}, m_asleep{false}, m_metroCable{false};
	std::array<std::vector<float>, r100::Machine::kOutputs> m_bufs;

	// SYNC: the host's transport as MIDI clock (24 ppqn), Start/Stop and Song Position
	lemus::MidiClock m_clock;
	bool m_syncWas = false, m_ownClock = false; // SYNC in the last block; turned off, the unit still to go back to INT

	// SYNC: PATTERN
	lemus::PatternNotes m_notes{kPatternNote, r100::PatternPlayer::kPatterns};
	r100::PatternPlayer m_player;
	r100::PatternPlayer::Keys m_users{};  // the panel's keys, as the user has them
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

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(R100Processor)
};
