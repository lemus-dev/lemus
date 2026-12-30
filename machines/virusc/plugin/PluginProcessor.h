// The Virus C as a plugin: the board (core/machine.h) resampled to the host's rate, the knobs as
// parameters, MIDI in and out. A plugin load is not a power-on from the player's side: the firmware
// boots on a worker thread and the instrument is silent until it has finished (an offline render
// waits for it). The rear panel's POWER switch is a power-on: the unit boots in its own time, about
// 7.2 s, its display showing what the firmware shows (setPowered).
// Its buses are the unit's jacks: OUT 1 (the main output), OUT 2 and OUT 3 (stereo, off until the
// host turns them on; a mono bus gets the jack's left side) and the two inputs as a stereo
// side-chain, read only while the host has it on (host/Machine.h, MachineInfo::sideChain). In the
// standalone app the bar's EXT IN is the switch for your audio input in them (lemus::StandaloneInputUser).
#pragma once

#include "virusc/core/dac.h"
#include "virusc/core/machine.h"
#include "virusc/core/resampler.h"

#include "host/Artwork.h"
#include "host/MidiOut.h"
#include "host/StandaloneInput.h"
#include "host/TempoSync.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

class VirusCProcessor : public juce::AudioProcessor, public lemus::ArtworkUser, public lemus::StandaloneInputUser, private juce::Timer {
public:
	explicit VirusCProcessor(const juce::MemoryBlock *rom, lemus::Artwork artwork = {});
	~VirusCProcessor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "Virus C"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }
	bool isMidiEffect() const override { return false; }
	// With no notes coming in its arpeggiator on HOLD plays on, so its tail is endless: hosts that
	// stop calling a plugin once its tail has passed with no notes coming in (Bitwig's "Trust
	// plugin" suspend, Cubase) would stop it for good. Idle, it sleeps by itself.
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }

	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }

	// SYNC: the DAW as the unit's MIDI clock (host/TempoSync.h), for its arpeggiator, clocked LFOs and delay. On in a new
	// instance; a session from before it had SYNC loads with it off, and so does the standalone app (it has no transport).
	static constexpr const char *kSyncId = "sync";
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool synced() const { return m_sync->load() >= 0.5f && !standaloneApp(); }
	void timerCallback() override; // SYNC's latency: a DAW may change SYNC on the audio thread, where nothing can tell it so

	bool romLoaded() const { return !m_rom.isEmpty(); }
	bool booted() const { return m_ready.load(std::memory_order_acquire); }
	bool asleep() const { return m_asleep; }
	virusc::Machine &machineForTests() { return *m_machine; }
	// MIDI OUT bytes made into the host's messages, as each block does with the board's. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi);
	// The longest SysEx sent: JUCE's MidiBuffer keeps an event's size, and its size with a 6-byte
	// header, in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;
	// Blocks until the worker has finished booting (tests, tools). Not POWER's boot, which runs as the
	// audio is played: returns at once while it runs (render blocks until booted()).
	void waitForBoot();
	// The rear panel's ON/OFF switch. Off: the board stops and the output is silent; the battery keeps
	// banks A and B and the flash keeps what was written to it. On: a power-on, the firmware from reset
	// in real time, with the keys the panel holds down from reset (the unit's power-up combinations) and
	// the knobs where they are. A worker runs the board, never past the frames the audio thread has
	// played since, and the display shows it; the output is silent and MIDI is lost until the firmware
	// opens its UART (about 7.2 s), when the audio thread takes the board. The DSP engine is the board
	// before's, with its compiled code, so nothing compiles on the audio thread.
	// A plugin load is not a power-on (the header above): it boots, but the switch was never off.
	bool powered() const { return m_powered; }
	void setPowered(bool on);
	// What the panel shows: the board's display and LEDs once booted, and while POWER's boot runs.
	bool displayShown() const { return m_ready.load(std::memory_order_acquire) || m_liveShown.load(std::memory_order_acquire); }
	// For tests, while POWER's boot runs: whether the worker's clock runs (it has the engine), the board's frames
	// the audio thread has played since the board's reset, the frames the worker has run it, and the most frames
	// it was ever past the first (never above 0).
	bool poweringOn() const { return m_live.load(std::memory_order_acquire); }
	bool powerPacing() const { return m_livePacing.load(std::memory_order_acquire); }
	uint64_t powerClock() const { return m_liveClock.load(std::memory_order_acquire); }
	uint64_t powerFrames() const { return m_liveAt.load(std::memory_order_acquire); }
	int64_t powerLead() const { return m_liveLead.load(std::memory_order_acquire); }
	// The rear panel's jacks in use: OUT 2 and OUT 3 while the host has their buses on (pair 1, 2; OUT 1
	// always), and the inputs while it feeds the side-chain.
	bool jackOn(int pair) const { return pair == 0 || (pair < int(m_pairOn.size()) && m_pairOn[size_t(pair)]); }
	bool inputOn() const { return m_inputWasOn; }
	// Cables in EXT IN L and R, as the panel shows them: in a DAW, once the host has the side-chain on
	// and a block brings a sample that isn't zero, held through silence, out with the bus (AU hosts
	// keep it on with nothing routed); in the standalone app, the switch, your audio input.
	bool inputPlugged() const { return standalone() ? standaloneInputOn() : m_inputHeard.load(std::memory_order_relaxed); }

	// A panel key, row and bit as MAME's matrix has them; queued for the audio thread.
	void setKey(int row, int bit, bool down);

	// The display, copied at the end of each block: its two lines of character codes (shift applied),
	// the controller's character RAM (codes 0-7) and whether it is on.
	struct Lcd {
		char text[2][17]{};
		uint8_t cgram[64]{};
		bool on = false;
	};
	void lcdText(char out[2][17]) const;
	Lcd lcd() const;
	const lemus::Artwork &artwork() const { return m_artwork; }
	// The scanned LEDs' brightness (core/machine.h, ledDuty) and the two LFO RATE LEDs' (lfoLed).
	void ledState(float out[virusc::Machine::kLedColumns][virusc::Machine::kLedLines], float lfo[2]) const;

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void resetInput();
	void pushInput(float left, float right);
	void startBoot(const std::vector<uint8_t> &ram, const std::vector<uint8_t> &flash = {});
	void startPowerOn();
	void powerOnBoot(std::unique_ptr<virusc::Machine> previous);
	void bootInputs(virusc::Machine &m);
	std::unique_ptr<virusc::Machine> newBoard(const std::vector<uint8_t> &ram, const std::vector<uint8_t> &flash) const;
	virusc::Machine *rehearsedEngine(virusc::Machine *engine, std::unique_ptr<virusc::Machine> &rehearsal, const std::vector<uint8_t> &ram,
	                                 const std::vector<uint8_t> &flash);
	bool bootBoard(virusc::Machine &m, bool keptCode);
	void stopBoot();
	void publishDisplay(virusc::Machine &m);
	void resetOutput();

	struct Key {
		int row, bit;
		bool down;
	};

	juce::MemoryBlock m_rom; // a copy: the host's ROM set doesn't outlive the constructor
	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	std::array<std::atomic<float> *, virusc::kKnobs> m_knobParams{};
	std::array<int, virusc::kKnobs> m_knobSent{};
	std::atomic<float> *m_sync = nullptr;
	lemus::TempoSync m_tempo;
	std::atomic<bool> m_newBoard{true}; // booted since the last block: it has had no clock yet
	int m_modelVersion = kModelVersion;

	std::unique_ptr<virusc::Machine> m_machine;
	std::thread m_boot;
	std::atomic<bool> m_ready{false}, m_cancelBoot{false}, m_booting{false}; // m_booting: a boot thread is running
	juce::SpinLock m_audioLock;

	// The six output jacks, each resampled to the host's rate while its bus is on (OUT 1 always), and
	// the two inputs to the board's while the host has the side-chain on.
	std::array<virusc::Resampler, virusc::Machine::kOutputs> m_outRes;
	// Each pair's DAC (core/dac.h), before its resampler; frames pushed since every DAC in use muted.
	std::array<virusc::Dac, virusc::Machine::kOutputs / 2> m_dac;
	int m_dacQuiet = 0;
	bool m_dacOn = true;
	void pushDac(const virusc::Machine *m);
	std::array<bool, virusc::Machine::kOutputs / 2> m_pairOn{true, false, false};
	std::array<virusc::Resampler, 2> m_inRes;
	// the inputs at the board's rate, waiting for the frames that take them
	static constexpr int kInFifo = 64;
	std::array<std::array<float, kInFifo>, 2> m_inFifo{};
	int m_inRead = 0, m_inCount = 0;
	bool m_inPrimed = false, m_inputWasOn = false;
	std::atomic<bool> m_inputHeard{false}; // inputPlugged() in a DAW
	double m_rate = 48000.0;

	// Sleep: the output stayed under -120 dB for 100 ms with no notes held. The DSP is held; the
	// 80C515 runs on, and its first access to the DSP wakes it.
	bool m_asleep = false;
	int m_silentFrames = 0, m_notesHeld = 0;
	double m_heldDebt = 0;
	uint64_t m_heldAccesses = 0;

	lemus::MidiOut m_midiOut; // the bytes at MIDI OUT made into messages (audio thread)

	std::vector<Key> m_keys;
	juce::SpinLock m_keysLock;
	std::array<uint8_t, 8> m_keysDown{}; // the keys the panel holds, by row (a set bit is down), as setKey left them

	// POWER's boot (startPowerOn): the worker runs the board no further than m_liveClock, the frames the audio
	// thread has played since the board's reset, counted while m_livePacing; m_liveAt, the frames it has run.
	std::atomic<bool> m_live{false}, m_livePacing{false}, m_liveShown{false};
	std::atomic<uint64_t> m_liveClock{0}, m_liveAt{0};
	std::atomic<int64_t> m_liveLead{0};
	double m_liveDebt = 0; // the audio thread's: the part of a frame played and not yet counted

	// the RAM, handed from the audio thread to whoever saves the session
	std::atomic<int> m_ramAsk{0};
	std::vector<uint8_t> m_ramCopy, m_flashCopy;
	bool m_powered = true;
	std::vector<uint8_t> m_offRam, m_offFlash;   // what the battery and the flash hold while it is off
	std::vector<uint8_t> m_bootRam, m_bootFlash; // what the last boot started from

	mutable juce::SpinLock m_displayLock;
	char m_lcd[2][17]{};
	uint8_t m_cgram[64]{};
	bool m_lcdOn = false;
	float m_leds[virusc::Machine::kLedColumns][virusc::Machine::kLedLines]{};
	float m_lfoLeds[2]{};

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VirusCProcessor)
};
