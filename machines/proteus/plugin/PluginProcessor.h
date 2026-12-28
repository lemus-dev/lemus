// The E-mu Proteus/1 XR as a plugin: the machine (core/machine.h) with its own firmware; host MIDI
// into MIDI IN as a serial stream; the battery RAM (presets, setups) and the whole board are the
// session's state. Outputs: MAIN on the main bus, SUB 1 and SUB 2 on their own stereo buses (a bus
// switched on is a plug in that jack: the firmware then sends the instruments routed there to it).
#pragma once

#include "proteus/core/machine.h"

#include "host/Artwork.h"
#include "host/MidiOut.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

class ProteusProcessor : public juce::AudioProcessor, public lemus::ArtworkUser {
public:
	// low, high: the program EPROMs (IC37, IC38, 64 KB each); waves: the eight wave ROMs (512 KB
	// each, in MAME's order); font: the LCD's character ROM (4 KB). All needed: without any of them
	// the plugin is silent and the panel says which. userBank (optional): E-mu's factory user
	// presets as preset dumps; a new instance then starts with them, as units left the factory
	// (without it, as the firmware's Initialize leaves the RAM). expansion (optional): the ProtoLogic
	// expansion's eight wave ROMs (512 KB each, in proteus::Machine's order), which most of presets
	// 384-511 play; used only when all eight are there.
	ProteusProcessor(const juce::MemoryBlock *low, const juce::MemoryBlock *high, const juce::MemoryBlock *const waves[8],
	                 const juce::MemoryBlock *font, lemus::Artwork artwork = {}, const juce::MemoryBlock *userBank = nullptr,
	                 const juce::MemoryBlock *const expansion[8] = nullptr);
	~ProteusProcessor() override = default;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "Proteus/1 XR"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }   // MIDI OUT
	bool isMidiEffect() const override { return false; }
	// the slowest release the envelope generator reaches (docs/research.md)
	double getTailLengthSeconds() const override { return 20.0; }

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
	bool romsLoaded() const { return m_machine != nullptr; }
	bool asleep() const
	{
		const juce::SpinLock::ScopedLockType l(m_machineLock);
		return m_machine && m_machine->asleep();
	}

	// the panel as the view shows it, copied at the end of each block
	struct PanelState {
		uint8_t lcd[2][16][8]{};   // the LCD's dots: line, cell, row (bits 4-0 left to right)
		bool lcdOn = false;
		uint8_t leds = 0;          // bit 0 MASTER, 1 EDIT, 2 ENTER, 3 MIDI
		int viewingAngle = 0;      // the firmware's VIEWING ANGLE, -8..+7
		bool powered = true;
	};
	PanelState panelState() const;
	// the LEDs lit at any moment since the last call, for the view: the MIDI LED's flashes are
	// shorter than a block (Board::takeLedsLit)
	uint8_t takeLedsLit() { return m_ledsLit.exchange(0); }
	// the LCD's line (0, 1) as text, for tests and the status line
	juce::String lcdLine(int line) const;
	// the panel's switches (proteus::Board::Key) and the DATA ENTRY knob (detents, + clockwise),
	// from the message thread, taken at the next block
	void setPanelKey(int key, bool down);
	bool panelKeyDown(int key) const { return (m_keys.load() >> key) & 1; }
	void turnKnob(int detents) { m_knob += detents; }
	// POWER: off, the unit stops (silent, the LCD dark); on, it boots from its battery RAM with the
	// keys held then (MASTER + EDIT: the diagnostics). A plugin load is not a power-on.
	bool powered() const { return m_powered.load(); }
	void setPower(bool on);
	std::vector<uint8_t> ram() const;
	void setRam(const std::vector<uint8_t> &ram);   // and power on with it
	std::vector<uint8_t> boardState() const;
	bool restoreBoard(const std::vector<uint8_t> &state);

	// MIDI OUT bytes made into the host's messages, as each block does with the serial port's. For
	// tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi);
	// The longest SysEx sent: a juce::MidiBuffer keeps an event's size in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	// warm: booted past the banner (a plugin load, a session); cold: just powered on (POWER)
	std::unique_ptr<proteus::Machine> newMachine(const std::vector<uint8_t> *ram, bool warm = true) const;
	void applyPanel(proteus::Machine &m);

	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_volume = nullptr;
	std::atomic<bool> m_powered{true};
	lemus::Artwork m_artwork;
	std::vector<uint8_t> m_low, m_high, m_font;
	std::vector<uint8_t> m_userBank;   // empty: none, or not a bank of preset dumps
	// a new instance's battery RAM with the factory user bank loaded, made once per process
	std::vector<uint8_t> factoryRam() const;
	std::array<std::vector<uint8_t>, 8> m_waves;
	std::array<std::vector<uint8_t>, 8> m_expansion; // empty: not all eight there
	// a machine with these ROMs, not yet booted
	std::unique_ptr<proteus::Machine> bareMachine() const;
	std::unique_ptr<proteus::Machine> m_machine;
	mutable juce::SpinLock m_machineLock;
	int m_modelVersion = kModelVersion;
	double m_rate = 48000;

	mutable juce::SpinLock m_panelLock;
	PanelState m_panel;
	std::atomic<uint8_t> m_ledsLit{0};
	std::atomic<uint8_t> m_keys{0};
	std::atomic<int> m_knob{0};
	lemus::MidiOut m_midiOut; // the bytes at MIDI OUT made into messages (under m_machineLock)
	std::vector<std::pair<int, uint8_t>> m_sent;   // MIDI OUT's bytes this block, sized ahead
	std::vector<float> m_scratch[2];

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProteusProcessor)
};
