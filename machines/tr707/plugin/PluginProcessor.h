// The TR-707 as a plugin: the machine (core/machine.h) at the host's rate. MIX OUT is the main
// output, the ten individual outs the machine's other outputs, each mono: a cable in a jack (REAR,
// a click) takes its voice out of the mix as the jack's switch does, to that output. TEMPO,
// the ACCENT slider (AC), the ten LEVEL sliders and VOLUME are parameters; the trimmers (TM-1..3)
// and the RD63H114's resonator (SERVICE) are too, not automatable. The panel's keys go to the key
// matrix, the M-64C into its slot, the START/STOP jack's footswitch to P57. The host's MIDI goes
// into MIDI IN as bytes on the line, and what the unit sends comes out of MIDI OUT. With SYNC on,
// the unit is put in its MIDI sync mode (S-M, with its own keys) and the host's transport goes to
// it as MIDI clock, Start and Stop. The whole unit is saved with the session (its RAM, the
// cartridge's): a plugin load is not a power-on; the rear's POWER is. Without the program ROM the
// unit is its voicing board, played from MIDI on any channel ("voice mode").
#pragma once

#include "tr707/core/lcdmap.h"
#include "tr707/core/machine.h"

#include "host/Artwork.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace tr707 {

// The panel's places for the user's brand marks, each the box docs/panel.json measures for it
// (HardwareView.cpp).
std::vector<lemus::ArtworkPlace> artworkPlaces();

// The individual outs as the rear panel prints them, in the mixer's channel order (core/voices.h).
inline constexpr const char *kJackNames[kChannelCount] = {"BD", "SD", "LT", "MT", "HT", "RIM/COW", "HCP/TAMB", "HH", "CRASH", "RIDE"};

} // namespace tr707

class TR707Processor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::AudioProcessorValueTreeState::Listener {
public:
	// The images by role (MAME's tr707 set): the program ROM (IC13, 16 KB, optional: voice mode
	// without it), the voice ROMs IC34 and IC35, the crash (IC19) and ride (IC22), 32 KB each.
	struct Images {
		const juce::MemoryBlock *program = nullptr, *voices1 = nullptr, *voices2 = nullptr, *crash = nullptr, *ride = nullptr;
	};
	explicit TR707Processor(const Images &images, lemus::Artwork artwork = {});
	~TR707Processor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "TR-707"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; } // MIDI OUT (machine.cmake MIDI_OUT)
	bool isMidiEffect() const override { return false; }
	// Endless: its sequencer plays with no notes coming in, and a host that suspends a plugin once
	// its tail has passed (Bitwig, Cubase) would stop it for good (RULES.md).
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

	// The voice and cymbal ROMs (all four needed).
	bool romLoaded() const { return m_romOk; }
	// No program ROM: the voices from MIDI on any channel, the panel keys inert.
	bool voiceMode() const { return !m_hasProgram; }

	// The panel's keys (tr707::Key), queued for the audio thread.
	void setKey(int key, bool down);
	// The M-64C in its slot or out (its memory stays with it, saved with the session).
	void setCartridge(bool inserted);
	// A footswitch in the START/STOP jack (rear), pressed or let go.
	void setFootswitch(bool pressed);
	// POWER (rear). Off: silent, the panel dark, the batteries keep the memory. On: a power-on.
	bool powered() const { return m_powered.load(); }
	void setPowered(bool on);
	// SYNC: HOST. Turning it on puts the unit in its MIDI sync mode with its own keys (SHIFT + TEMPO
	// in TRACK PLAY) once it stops; off puts it back on its own tempo.
	bool synced() const { return m_sync->load() >= 0.5f; }
	void setSync(bool on);
	// The standalone app has no transport to follow, so no SYNC: a session's SYNC goes off as it loads
	// there, and the unit goes back on its own tempo with its keys. Its own S-M (MIDI clock from a MIDI
	// input) works as on the unit. The app's type, not the processor's own wrapperType: a 707 the host
	// makes later (once ROMs are added) has none.
	bool standalone() const { return juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone; }
	// Whether the host has an individual out on: channel 0-9 (tr707::Channel).
	bool outputOn(int channel) const;
	// The rear's individual outs with a cable in. A cable takes the voice out of the mix, to the
	// host's output of that name if the host has it on; into an output the host has off it goes
	// nowhere. The cable, not the bus, is the plug: an AU host has every bus on (JUCE's AU wrapper
	// switches them all on), and the mix would be empty. Saved with the session, none on a new
	// instance.
	void setCable(int channel, bool in) { m_cables[size_t(channel)].store(in, std::memory_order_relaxed); }
	bool cable(int channel) const { return m_cables[size_t(channel)].load(std::memory_order_relaxed); }
	bool asleep() const { return m_asleep.load(std::memory_order_relaxed); }

	// What the panel shows, copied at the end of each block.
	struct Display {
		tr707::LcdMarks lcd;
		bool lcdOn = true;
		std::array<bool, tr707::kLedCount> leds{};
		int cartLed = 0; // 0 off, 1 red, 2 green, 3 both
		bool cartIn = false;
		std::array<bool, tr707::kKeyCount> keys{};
		bool footswitch = false;
		bool running = false; // the sequencer
		int syncSource = 0x10; // P64-P66: 0x10 internal, 0x20 DIN SYNC, 0x40 TAPE, 0 MIDI (S-M)
		bool syncing = false;  // the plugin is pressing the unit's keys to set its sync mode
	};
	Display display() const;

	tr707::Machine &machineForTests() { return *m_machine; }
	// MIDI OUT bytes made into the host's messages at sample `at`, as each block does with the SCI's.
	// For tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, int at);
	// The longest SysEx sent: JUCE's MidiBuffer keeps an event's size, and its size with a 6-byte
	// header, in 16 bits.
	static constexpr size_t kMaxSysex = 65529;

	// The most panel pixels a millimetre the editor draws (its largest window on a Retina screen).
	static constexpr float kSharpPxPerMm = 12.8f;

	// SYNC timing, measured on the firmware (docs/improvements.md). In S-M the firmware plays a step
	// 1.4-4.3 ms after the clock that makes it, 2.85 ms on average (90-160 BPM). A start (FA) is
	// taken for the next clock only when it comes 4 ms or more before it, whatever the firmware is
	// doing (at 3 ms step 1 alone comes a clock late in a third of the starts, under 2 ms in all);
	// a stop (FC) can come 1 ms before the next start. So the
	// clocks go out kClockDelay after the host's grid, the start kStartLead before its first clock
	// (on the bar line), a stop kStopGap before the next start; the latency reported is the clock
	// delay and the step lag, with the resampler's. The firmware's own MIDI note lag is longer
	// (4.4-12.2 ms, 7.1 on average), so host notes into a unit with its program go in as they
	// come; in voice mode they skip the firmware and are held back by the latency.
	static constexpr double kStepLagSeconds = 0.00285, kClockDelaySeconds = 0.005, kStartLeadSeconds = 0.005, kStopGapSeconds = 0.005;
	static constexpr double kSyncLatencySeconds = kStepLagSeconds + kClockDelaySeconds;
	// A start up to this many clocks past a bar line still starts that bar (its first 16th, less
	// the last clock): past it, the next bar line.
	static constexpr double kStartPastClocks = 5.0;

	// The parameter ids.
	static constexpr const char *kTempoId = "tempo", *kAccentId = "accent", *kVolumeId = "volume", *kSyncId = "sync";
	static constexpr const char *kTm1Id = "tm1", *kTm2Id = "tm2", *kTm3Id = "tm3", *kResonatorId = "resonator";
	static juce::String levelId(int channel);
	// The trimmers as the service notes leave them (board.h, docs/service.md), the resonator at its
	// nominal 1.6 MHz.
	static constexpr double kTm1Default = tr707::Board::kTm1Default, kTm2Default = tr707::Board::kTm2Default,
	                        kTm3Default = tr707::Board::kTm3Default, kResonatorDefault = 1.0;
	static constexpr double kResonatorMin = 0.995, kResonatorMax = 1.005; // the CSA1.6MK's ±0.5 %

	// The firmware's running flag: internal RAM 007F bit 0 (set by START or FA, cleared by STOP or FC).
	static constexpr int kRunningAddr = 0x7f;

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	void parameterChanged(const juce::String &id, float value) override;
	void applyResonator();
	void applyControls();
	void midiIn(const juce::MidiMessage &m, int at);
	void takeMidiOut(int at);
	void runSyncMacro(int n);
	bool unitRunning();
	int syncSource();
	void publishDisplay();

	// The host's transport for a block.
	struct Transport {
		bool playing = false, looping = false;
		double ppq = 0, bpm = 120, barStart = 0, barBeats = 4, loopStart = 0, loopEnd = 0;
	};
	void planSync(const Transport &t, int n);
	void planStart(double clock, const Transport &t);
	void addSync(int64_t due, uint8_t byte, bool ifRunning, int n);

	struct Event {
		enum Kind : uint8_t { Key, Cartridge, Footswitch } kind;
		int index;
		bool down;
	};

	lemus::Artwork m_artwork;
	juce::AudioProcessorValueTreeState m_params;
	int m_modelVersion = kModelVersion;
	bool m_romOk = false, m_hasProgram = false;
	std::unique_ptr<tr707::Machine> m_machine;
	std::atomic<float> *m_tempo = nullptr, *m_accent = nullptr, *m_volume = nullptr, *m_sync = nullptr;
	std::atomic<float> *m_tm[3]{}, *m_resonator = nullptr;
	std::array<std::atomic<float> *, tr707::kChannelCount> m_levels{};
	std::array<std::atomic<bool>, tr707::kChannelCount> m_cables{};
	double m_tmSet[3] = {-1, -1, -1};
	std::atomic<bool> m_resonatorDirty{false};
	double m_rate = 48000;
	int m_blockSize = 512;
	std::atomic<bool> m_powered{true}, m_powerChange{false}, m_asleep{false};
	// processBlock; the message thread holds it while it rebuilds the machine's rate (the resonator)
	// or loads a state (RULES.md: the shell's lock doesn't cover the machine's own changes)
	juce::SpinLock m_audioLock;
	std::array<std::vector<float>, tr707::kOutputs> m_bufs;
	juce::MidiBuffer m_midiOutBuffer;

	// SYNC: the host's transport as MIDI clock (24 ppqn), Start and Stop. The firmware takes neither
	// Song Position nor Continue's place (Continue starts it from the top, as Start), so a start
	// waits for the host's next bar line.
	static constexpr int64_t kNone = -(int64_t(1) << 40);
	struct SyncEvent {
		int at;
		uint8_t byte;
		bool ifRunning; // a clock after a stop: only while the sequencer still runs
	};
	std::array<SyncEvent, 256> m_syncEvents{};
	int m_syncCount = 0, m_syncFloor = 0;
	bool m_syncSeen = false;     // the SYNC switch as last seen
	bool m_hostPlaying = false;  // the host's transport as last seen (with the unit ready)
	bool m_startSent = false;    // a start has gone out since the last stop
	bool m_held = false;         // stopped ahead of the loop's end, for the restart at its start
	double m_nextClock = 0;      // the host's clock count expected at the next block
	int64_t m_lastClock = kNone; // the last host clock handled
	int64_t m_startClock = kNone; // the clock the next start plays on (a bar line)
	int64_t m_startAt = kNone;   // the sample the start went out at, its clock not yet sent
	int64_t m_stopAt = kNone;    // the sample of the last stop
	int m_tailClocks = 0;        // clocks still to send after a stop
	int64_t m_tailAt = 0;
	double m_samplesPerClock = 1000;
	// the macro setting the unit's sync mode (S-M or internal) with its keys
	int m_syncWant = 0; // 0 nothing, 1 MIDI (S-M), 2 internal
	int m_macroStep = 0, m_macroWait = 0, m_macroPresses = 0;
	bool m_macroFromPattern = false;
	std::atomic<bool> m_macroBusy{false}, m_footswitch{false};

	// The host's MIDI held back until it is due (voice mode).
	struct Held {
		int64_t due;
		uint8_t bytes[3];
		int size;
	};
	std::vector<Held> m_heldMidi;
	int64_t m_samples = 0;

	// MIDI out as the SCI sends it: bytes not yet whole messages, and the last status.
	// m_midiSkip: dropping a SysEx too long to send, up to its F7.
	std::vector<uint8_t> m_midiOut;
	uint8_t m_midiStatus = 0;
	bool m_midiSkip = false;

	juce::SpinLock m_queueLock;
	std::vector<Event> m_queue;
	juce::SpinLock m_stateLock;
	std::vector<uint8_t> m_stateCopy; // the unit as of the last block

	mutable juce::SpinLock m_displayLock;
	Display m_display;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TR707Processor)
};
