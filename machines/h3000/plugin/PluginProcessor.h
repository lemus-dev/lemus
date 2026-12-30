// The H3000-SE as a plugin: the unit (core/unit.h) at the host's rate, MIDI in and out, its battery-
// backed NVRAM in the session. The unit has no analog controls: its levels are the firmware's. A
// plugin load is not a power-on from the player's side: the OS starts on a worker thread,
// reinitialized the first time (as a unit leaves the factory), and until it has the input goes
// straight to the output, as relay K1 passes it while the unit is off or starting.
#pragma once

#include "h3000/core/unit.h"

#include "host/Artwork.h"
#include "host/MidiOut.h"
#include "host/TempoClock.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace h3000 {

class H3000Processor : public juce::AudioProcessor, public lemus::ArtworkUser {
public:
	// The OS EPROM (U53), the two algorithm EPROMs (U250, U251), the S-V presets EPROM (U252,
	// optional) and the LCD controller's character ROM (MAME's hd44780_a00.bin). All but the S-V
	// EPROM are needed.
	struct Images {
		const juce::MemoryBlock *os = nullptr, *app1 = nullptr, *app2 = nullptr, *sv = nullptr, *lcdFont = nullptr;
	};
	explicit H3000Processor(Images images, lemus::Artwork artwork = {});
	~H3000Processor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "H3000-SE"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }
	bool isMidiEffect() const override { return false; }
	// The delay memory holds 1.49 s; the programs' feedback and reverbs ring longer.
	double getTailLengthSeconds() const override { return 30.0; }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	// One preset, named: hosts list it, and the VST3 validator fails an unnamed one.
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }
	const lemus::Artwork &artwork() const { return m_artwork; }

	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }
	juce::AudioProcessorValueTreeState &params() { return m_params; }

	// SYNC: the DAW's tempo as the unit's MIDI clock (host/TempoClock.h), for the programs that keep time by it. On in a new
	// instance; a session from before it had SYNC loads with it off, and so does the standalone app (it has no transport).
	static constexpr const char *kSyncId = "sync";
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool synced() const { return m_sync->load() >= 0.5f && !standaloneApp(); }

	bool romLoaded() const { return m_roms.os.size() == 0x10000 && !m_roms.app[0].empty() && !m_roms.app[1].empty() && m_lcdFont.size() == 4096; }
	bool hasPresetsRom() const { return !m_roms.app[2].empty(); }
	// The HD44780's character ROM: 16 bytes a code, rows 0-7 of a 5 x 8 character in bits 4-0.
	const std::vector<uint8_t> &lcdFont() const { return m_lcdFont; }
	bool booted() const { return m_ready.load(std::memory_order_acquire); }
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	// Blocks until the worker has finished booting (tests, tools).
	void waitForBoot();
	Unit &unitForTests() { return *m_unit; }

	// The POWER switch. Off: K1 lets go, the input goes straight to the output, the battery keeps
	// the NVRAM. On: a power-on, the OS from reset in real time with the keys the panel holds already
	// down (its reinitialization: FUNCTION).
	bool powered() const { return m_powered; }
	void setPowered(bool on);

	// Panel input, queued for the audio thread: a key (core/board.h numbering: drive line x 8 +
	// sense bit), LINE (the bypass key), counts of the knob (+ clockwise).
	void setKey(int key, bool down);
	void setLineKey(bool down) { queue({kLine, 0, down}); }
	void turnKnob(int counts) { queue({kKnob, counts, true}); }

	// What the panel shows, copied at the end of each block.
	struct Display {
		uint8_t text[2][kLcdColumns]{};
		uint8_t cgram[64]{};
		bool on = false;
		bool relay = false;       // K1 energized: the LINE key's LED
		std::array<int, 2> meter{}; // the INPUT LEVELS bars' lit LEDs, left and right
	};
	Display display() const;

	// MIDI OUT bytes made into the host's messages, as each block does with the UART's. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi);
	// The longest SysEx sent: a juce::MidiBuffer keeps an event's size in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;

private:
	enum InputKind { kKey, kLine, kKnob };
	struct Input {
		InputKind kind;
		int value;
		bool down;
	};
	void queue(Input in);
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void startBoot(const std::vector<uint8_t> &nvram, bool live = false);
	// A session's whole board, carried on from where it was saved (no boot); false if it doesn't
	// restore (another format), and nothing changed.
	bool restoreBoard(const std::vector<uint8_t> &board, const std::vector<uint8_t> &nvram);
	void stopBoot();
	void publishDisplay();
	// K1 at rest: the XLRs' input on the output, delayed by the latency the host was told.
	void passThrough(juce::AudioBuffer<float> &buffer);

	lemus::MidiOut m_midiOut; // the bytes at MIDI OUT made into messages (audio thread)
	std::vector<uint8_t> m_lcdFont;
	Board::Roms m_roms; // copies: the host's ROM set doesn't outlive the constructor
	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_sync = nullptr;
	lemus::TempoClock m_clock;
	bool m_changed = true;  // the unit or something on it, since the last block (under m_audioLock)
	int64_t m_moving = 0;   // samples left that the brain may still be moving a delay to the tempo in
	int m_modelVersion = kModelVersion;

	std::unique_ptr<Unit> m_unit;
	std::thread m_boot;
	std::atomic<bool> m_ready{false}, m_cancelBoot{false};
	juce::SpinLock m_audioLock;
	std::atomic<double> m_rate{48000.0};
	std::atomic<bool> m_asleep{false};

	std::vector<Input> m_inputs;
	juce::SpinLock m_inputsLock;
	std::atomic<uint64_t> m_keysDown{0}; // the keys the panel holds, bit = key: down from a power-on
	std::vector<float> m_silence, m_right;
	std::array<std::vector<float>, 2> m_bypassLine; // passThrough's delay
	size_t m_bypassAt = 0;

	// the NVRAM and the whole board, handed from the audio thread to whoever saves the session
	std::atomic<int> m_ramAsk{0};
	std::vector<uint8_t> m_ramCopy, m_boardCopy;
	bool m_powered = true;
	std::vector<uint8_t> m_offRam, m_bootRam;

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(H3000Processor)
};

} // namespace h3000
