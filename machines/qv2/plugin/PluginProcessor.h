// The QuadraVerb 2 as a plugin: the unit (core/unit.h) at the host's rate, its INPUT LEVEL and
// OUTPUT knobs as parameters, MIDI in and out, its battery-backed RAM in the session. A plugin load
// is not a power-on from the player's side: the firmware boots on a worker thread, reinitialized the
// first time (as a unit leaves the factory), and the unit is silent until it has.
#pragma once

#include "qv2/core/unit.h"

#include "host/Artwork.h"
#include "host/MidiOut.h"
#include "host/TempoClock.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

class QV2Processor : public juce::AudioProcessor, public lemus::ArtworkUser {
public:
	// rom: firmware 2.01's EPROM; lcdFont: the LCD controller's character ROM (MAME's
	// hd44780_a00.bin), which the display's characters are drawn from. Both are needed.
	QV2Processor(const juce::MemoryBlock *rom, const juce::MemoryBlock *lcdFont, lemus::Artwork artwork = {});
	~QV2Processor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "QuadraVerb 2"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }
	bool isMidiEffect() const override { return false; }
	// The delay memory holds 5.46 s; the longest factory reverbs ring longer (to measure across
	// every program, tools/plugintest).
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

	// SYNC: the DAW's tempo as the unit's MIDI clock (host/TempoClock.h), for its tap tempo delays. On in a new instance; a
	// session from before it had SYNC loads with it off, and so does the standalone app (it has no transport).
	static constexpr const char *kSyncId = "sync";
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool synced() const { return m_sync->load() >= 0.5f && !standaloneApp(); }

	bool romLoaded() const { return !m_rom.empty() && m_lcdFont.size() == 4096; }
	// The HD44780's character ROM: 16 bytes a code, rows 0-7 of a 5 x 8 character in bits 4-0.
	const std::vector<uint8_t> &lcdFont() const { return m_lcdFont; }
	bool booted() const { return m_ready.load(std::memory_order_acquire); }
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }
	// Blocks until the worker has finished booting (tests, tools).
	void waitForBoot();
	qv2::Unit &unitForTests() { return *m_unit; }

	// The POWER switch. Off: silent, the battery keeps the RAM. On: a power-on, the firmware from
	// reset with the keys the panel holds already down (the service manual's self-test, PROGRAM and
	// BLOCK right; its reinitialization, PROGRAM, COMPARE and BLOCK left).
	bool powered() const { return m_powered; }
	void setPowered(bool on);

	// Panel input, queued for the audio thread: a key (core/board.h numbering), a detent of the
	// VALUE/ENTER wheel (+1 up, -1 down), its push, a footswitch (0 ADVANCE, 1 BYPASS).
	void setKey(int key, bool down);
	void turnWheel(int dir) { queue({kWheel, dir, true}); }
	void pushWheel(bool down) { queue({kPush, 0, down}); }
	void setFootswitch(int which, bool down) { queue({kFoot, which, down}); }

	// What the panel shows, copied at the end of each block.
	struct Display {
		uint8_t text[qv2::kLcdColumns]{}; // the LCD's line 1 (32 characters shown)
		uint8_t cgram[64]{};              // the glass's icons (docs/firmware.md)
		bool on = false;
		uint8_t u10 = 0xff, u11 = 0xff, u25 = 0xff; // the LED latches, active low
	};
	Display display() const;

	// MIDI OUT bytes made into the host's messages, as each block does with the UART's. For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi);
	// The longest SysEx sent: a juce::MidiBuffer keeps an event's size in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;

private:
	enum InputKind { kKey, kWheel, kPush, kFoot };
	struct Input {
		InputKind kind;
		int value;
		bool down;
	};
	void queue(Input in);
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void startBoot(const std::vector<uint8_t> &ram, bool live = false);
	void stopBoot();
	void publishDisplay();
	void applyGains();

	lemus::MidiOut m_midiOut; // the bytes at MIDI OUT made into messages (audio thread)
	std::vector<uint8_t> m_lcdFont;
	std::vector<uint8_t> m_rom; // a copy: the host's ROM set doesn't outlive the constructor
	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_inputL = nullptr, *m_inputR = nullptr, *m_output = nullptr, *m_sync = nullptr;
	lemus::TempoClock m_clock;
	int m_modelVersion = kModelVersion;

	std::unique_ptr<qv2::Unit> m_unit;
	std::thread m_boot;
	std::atomic<bool> m_ready{false}, m_cancelBoot{false};
	juce::SpinLock m_audioLock;
	std::atomic<double> m_rate{48000.0};
	std::atomic<bool> m_asleep{false};

	std::vector<Input> m_inputs;
	juce::SpinLock m_inputsLock;
	std::atomic<uint32_t> m_keysDown{0}; // the keys the panel holds, bit = key: down from a power-on
	std::vector<float> m_silence, m_right;
	int m_wheel = 0;             // detents still to turn (audio thread)
	double m_sinceDetent = 1e9;  // seconds since the last one

	// the RAM, handed from the audio thread to whoever saves the session
	std::atomic<int> m_ramAsk{0};
	std::vector<uint8_t> m_ramCopy;
	bool m_powered = true;
	std::vector<uint8_t> m_offRam, m_bootRam;

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(QV2Processor)
};
