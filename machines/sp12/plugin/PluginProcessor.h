// The SP-12 Turbo as a plugin: the unit (core/unit.h) at the host's rate; MIX OUT on the main
// output, the eight channel outputs and METR OUT as the machine's other outputs (a cable in a
// channel's jack on the rear panel takes it out of the mix, as the jack's switch does), the SAMPLE
// input as a side-chain; the
// eight sliders and the three pots as parameters; MIDI in and out; the battery-backed RAM (the
// sequencer, the settings, the samples) in the session. A plugin load is not a power-on from the
// player's side: the firmware starts on a worker thread from the session's RAM (a new instance:
// memory cleared, as a new unit), and the unit is silent until it has. MIDI lands on its sample.
//
// SYNC: PATTERN: each MIDI note plays a stored segment instead (core/patternplayer.h).
//
// SYNC: HOST: the host's transport as MIDI clock into MIDI IN, with the OS in its MIDI sync
// (SYNC 2). OS 2.6 takes start, clock and stop, not song position or continue (tried on it), so
// it starts from its top: where the host starts on a bar line, there; otherwise at the next bar
// line. It plays a step 1.7-2.6 ms after its clock (reported as latency, with the decimators'),
// and its first step 6.8 ms after a start sent with the clock, or with the same lag as the others
// when the start comes 4-5 ms ahead; so the start goes 4.5 ms ahead where it can (not at the
// host's own start), and a loop's wrap is a stop and start together 4.5 ms before its end.
#pragma once

#include "sp12/core/patternplayer.h"
#include "sp12/core/unit.h"

#include "host/Artwork.h"
#include "host/MidiClock.h"
#include "host/HeldMidi.h"
#include "host/MidiOut.h"
#include "host/PatternNotes.h"
#include "host/StandaloneInput.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <limits>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

class SP12Processor : public juce::AudioProcessor, public lemus::ArtworkUser, public lemus::StandaloneInputUser, private juce::Timer {
public:
	// The images by role (any may be null: the unit then can't run, romLoaded() is false).
	struct Images {
		const juce::MemoryBlock *programA = nullptr, *programB = nullptr;
		std::array<const juce::MemoryBlock *, 6> sound{}; // MS1, MS2, MS3, MS4, LS12, LS34
		const juce::MemoryBlock *logProm = nullptr;
		const juce::MemoryBlock *lcdFont = nullptr; // the LCD's HD44780 character ROM (4 KB)
	};
	explicit SP12Processor(const Images &images, lemus::Artwork artwork = {});
	~SP12Processor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "SP-12"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }
	bool isMidiEffect() const override { return false; }
	// Endless: its own sequencer plays with no notes coming in, and a host that stops calling a
	// plugin once its tail has passed (Bitwig's default suspend, Cubase) would stop it for good.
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

	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }

	bool romLoaded() const { return m_romOk; }
	// The LCD's character ROM, 256 characters x 16 rows (the top eight of each drawn, bits 4-0).
	const std::vector<uint8_t> &lcdFont() const { return m_lcdFont; }
	// The program ROMs missing: the factory sounds from MIDI only (core/voicemode.h).
	bool voiceMode() const { return m_roms.program.empty(); }
	bool booted() const { return m_ready.load(std::memory_order_acquire); }
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	void waitForBoot();
	sp12::Unit &unitForTests() { return *m_unit; }
	// MIDI OUT bytes made into the host's messages, as each block does with the SIO's, syncOn as
	// SYNC is. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, bool syncOn);
	// The longest SysEx sent: JUCE's MidiBuffer keeps an event's size, and its size with a 6-byte
	// header, in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;

	// SYNC: HOST. Turning it on or off from the panel also sets the OS's sync mode with its own keys
	// (SYNC, 2 or 1, ENTER) once the sequencer is stopped; automation only follows the parameter.
	bool synced() const { return m_sync->load() >= 0.5f; }
	void setSync(bool on);
	// SYNC: PATTERN: each MIDI note plays a stored segment, 1 to 99, the unit in its MIDI sync as on HOST. A segment starts later
	// than its note, by the time the SP-12 takes to be set to it and started; that is reported as latency too.
	static constexpr int kPatternNote = 24;
	bool patterns() const { return !voiceMode() && m_patterns->load() >= 0.5f; } // (voice mode has none: notes stay the sounds')

	// POWER (on the rear). Off: silent, the battery keeps the RAM. On: a power-on from reset.
	bool powered() const { return m_powered; }
	void setPowered(bool on);

	// A panel key by its key-matrix number (row * 5 + column, docs/circuit/cpu.md 5.2); a play
	// button with how hard it was hit (0-1); a footswitch (0-2) closed or open.
	void setKey(int key, bool down);
	void setPad(int pad, bool down, float force);
	void setFootswitch(int n, bool closed);

	// What the panel shows, copied at the end of each block.
	struct Display {
		uint8_t text[2][16]{};
		uint8_t cgram[64]{};
		bool on = false;
		int cursor = -1; // DDRAM address with the cursor on, or -1
		uint8_t leds8C = 0xff, leds90 = 0xff; // the LED latches, a 0 lights
		bool syncMidi = false;                 // the OS in MIDI sync (SYNC 2)
		int segment = -1;                      // the one a note plays (0-98: 1-99)
		double bpm = 0;                        // and its tempo
	};
	Display display() const;
	// Each output jack's bus on in the host: channel n (0-7), 8 = METR OUT.
	bool outputOn(int jack) const;
	// The rear panel's output jacks with a cable in (as outputOn). A cable in a channel's jack takes
	// the channel out of the mix, to the host's output of that name if the host has it on; a cable
	// into an output the host has off goes nowhere. The cable, not the bus, is the plug: an AU host
	// has every bus on (JUCE's AU wrapper switches them all on), and the mix would be empty.
	static constexpr int kOutputJacks = 9;
	void setCable(int jack, bool in) { m_cables[size_t(jack)].store(in, std::memory_order_relaxed); }
	bool cable(int jack) const { return m_cables[size_t(jack)].load(std::memory_order_relaxed); }
	// A cable in the SAMPLE input: in the standalone app, its switch; in a DAW, once the host has the
	// side-chain on and sound has come in, until the bus goes off (some hosts keep it on with
	// nothing routed). Only what the panel shows: the jack takes whatever the bus brings.
	bool sampleInputPlugged() const { return standalone() ? standaloneInputOn() : m_inputHeard.load(std::memory_order_relaxed); }
	uint64_t unconverged() const { return m_unconverged.load(); }

	// The parameter ids.
	static juce::String sliderId(int n) { return "slider" + juce::String(n + 1); }
	static constexpr const char *kSyncId = "sync", *kPatternsId = "patterns";
	// The OS's sync mode in its RAM (0 internal, 1 MIDI; docs/research.md, "Sync").
	static constexpr int kSyncModeAddr = 0x64aa;
	// The step's lag behind its MIDI clock, the start's lead (docs/research.md, "Sync").
	static constexpr double kStepLagSeconds = 0.0022, kStartLeadSeconds = 0.0045;

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	// `machine`: a running unit's state (Board::saveState) to carry on from, warm; empty: the OS
	// from reset, its start-up run ahead (a load), or in real time (`fromSwitch`: POWER switched
	// on, which takes the unit's own boot).
	void startBoot(std::vector<uint8_t> ram, std::vector<uint8_t> machine = {}, bool fromSwitch = false);
	void stopBoot();
	void publishDisplay();
	void runSync(int n, juce::MidiBuffer &events);
	void runSyncMacro(int n);
	bool osSyncMidi() const;
	bool sequencerRunning() const;
	void applyControls();
	void patternsOnOff(bool on);
	void patternsFresh();
	void playPatterns(int at);
	void timerCallback() override; // the latency: a DAW may change SYNC on the audio thread, where nothing can tell it so
	std::vector<uint8_t> ramImage() const; // CPU RAM, then the sample RAM banks 6 and 7
	void loadRamImage(const std::vector<uint8_t> &image);

	struct Key {
		int kind; // 0 matrix key, 1 pad, 2 footswitch
		int index;
		bool down;
		float force;
	};

	bool m_romOk = false;
	sp12::Roms m_roms;
	std::vector<uint8_t> m_lcdFont;
	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	std::array<std::atomic<float> *, 8> m_sliders{};
	std::atomic<float> *m_mix = nullptr, *m_metronome = nullptr, *m_sampleGain = nullptr, *m_sync = nullptr, *m_patterns = nullptr;
	int m_modelVersion = kModelVersion;

	std::unique_ptr<sp12::Unit> m_unit;
	std::thread m_boot;
	std::atomic<bool> m_ready{false}, m_cancelBoot{false}, m_booting{false};
	juce::SpinLock m_audioLock;
	std::atomic<double> m_rate{48000.0};
	std::atomic<int> m_blockSize{512}; // the most samples the host says it sends at once
	std::atomic<bool> m_asleep{false}, m_inputHeard{false};
	std::array<std::atomic<bool>, kOutputJacks> m_cables{};
	std::atomic<uint64_t> m_unconverged{0};

	std::vector<Key> m_keys;
	juce::SpinLock m_keysLock;
	std::vector<float> m_scratch;

	std::atomic<int> m_ramAsk{0};
	std::vector<uint8_t> m_ramCopy, m_machineCopy;
	bool m_powered = true;
	std::vector<uint8_t> m_offRam, m_bootRam, m_bootMachine;

	lemus::MidiOut m_midiOut; // the bytes at MIDI OUT made into messages (audio thread)

	juce::MidiBuffer m_events; // what the unit's MIDI IN gets this block, on its samples
	lemus::MidiClock m_clock;  // SYNC: the host's transport
	// the OS's sync mode set from the panel: 0 nothing to do, 1 to MIDI, 2 to internal; for a session just
	// loaded, its sequencer stopped first
	std::atomic<int> m_syncWant{0};
	std::atomic<bool> m_stopFirst{false};
	bool m_syncSeen = false;                    // SYNC as that was last set for
	std::vector<std::pair<int, bool>> m_macro; // keys (matrix number, down) still to press
	int m_macroWait = 0, m_macroRan = 0;        // samples before the next; the last block's

	// SYNC: PATTERN
	lemus::PatternNotes m_notes{kPatternNote, sp12::PatternPlayer::kPatterns};
	sp12::PatternPlayer m_player;
	sp12::PatternPlayer::Keys m_users{};  // the panel's keys and the footswitches, as the user has them
	bool m_byNotes = false;               // m_player has the unit: SYNC is on PATTERN
	bool m_leaving = false;               // or it no longer is, and the unit still being stopped
	bool m_leavesTo = false;              // for HOST (else OFF)
	int m_latency = 0, m_patternLate = 0; // what is reported, and PATTERN's more

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SP12Processor)
};
