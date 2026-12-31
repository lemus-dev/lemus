// The Korg M1 as a plugin: the machine (core/machine.h) with its own OS; host MIDI into MIDI IN as
// a serial stream; the battery RAM (programs, combinations, songs, global data) is the session's
// state. A new instance is a unit with Korg's factory data (programs, combinations, drum kits, songs)
// if the user has the preload dump, else with the OS's own initialised programs.
#pragma once

#include "korgm1/core/machine.h"
#include "korgm1/core/songplayer.h"

#include "host/Artwork.h"
#include "host/HeldMidi.h"
#include "host/MidiClock.h"
#include "host/MidiOut.h"
#include "host/PatternNotes.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <bitset>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class KorgM1Processor : public juce::AudioProcessor, public lemus::ArtworkUser, private juce::Timer {
public:
	// os: IC32 then IC23 (64 KB each); pcm: IC36-IC43 (512 KB each); tables: IC30 (64 KB);
	// lcdFont: the LCD's HD44780 character ROM (MAME's hd44780_a00.bin, 4 KB), which the LCD is
	// drawn from; all needed. preload: Korg's factory dump (M1preld.syx) or null.
	KorgM1Processor(const juce::MemoryBlock *osLow, const juce::MemoryBlock *osHigh, const std::vector<const juce::MemoryBlock *> &pcm,
	                const juce::MemoryBlock *tables, const juce::MemoryBlock *lcdFont, const juce::MemoryBlock *preload = nullptr,
	                lemus::Artwork artwork = {});
	~KorgM1Processor() override { stopTimer(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "M1"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return true; }   // MIDI OUT (machine.cmake MIDI_OUT)
	bool isMidiEffect() const override { return false; }
	// the longest release plus the hall's 9.9 s
	// its sequencer plays with no notes coming in: a host that stops calling a plugin once its tail has
	// passed (Bitwig, Cubase) would stop it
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

	// 2: the VDF's filter from its ROM, the left a sample late into the effects (0.1.2). A session keeps
	// the sound it was saved with (korgm1::Board::setModel).
	static constexpr int kModelVersion = 2;
	int modelVersion() const { return m_modelVersion; }
	// whether the host has OUTPUT 3's (0) or 4's (1) bus on; off, what the M1 sends there isn't heard
	bool outputOn(int jack) const;
	juce::AudioProcessorValueTreeState &params() { return m_params; }
	bool romsLoaded() const { return m_machine != nullptr; }
	bool factoryPrograms() const { return !m_factory.empty(); }
	bool asleep() const
	{
		const juce::SpinLock::ScopedLockType l(m_machineLock);
		return m_machine && m_machine->asleep();
	}

	// SYNC: the sequencer runs from the DAW's transport by MIDI clock (host/MidiClock.h), as from another sequencer on
	// MIDI IN (docs/improvements.md, "SYNC"). The app has no transport to follow.
	static constexpr const char *kSyncId = "sync";
	static bool standaloneApp() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }
	bool synced() const { return m_sync->load() >= 0.5f && !standaloneApp(); }
	// SYNC: PATTERN: each MIDI note plays one of the M1's ten songs from its top (core/songplayer.h), by MIDI clock as on HOST. (Its
	// patterns have no sounds of their own: a song's tracks do.) A song starts later than its note, by the time the OS takes to put its
	// programs and effects in; that is reported as latency too.
	static constexpr const char *kPatternsId = "patterns";
	static constexpr int kPatternNote = 24;
	bool patterns() const { return m_machine != nullptr && m_patterns->load() >= 0.5f; }
	void timerCallback() override; // SYNC's latency: a DAW may change SYNC on the audio thread, where nothing can tell it so

	// the LCD's two lines, copied at the end of each block
	std::string lcdLine(int line) const;
	// the panel as the view shows it, copied at the end of each block: the LCD's character codes
	// (two rows of 40) and its custom characters (CGRAM), the lamp rows (port C), the analog inputs
	struct PanelState {
		std::array<std::array<uint8_t, 40>, 2> lcd{};
		std::array<uint8_t, 64> cgram{};
		std::array<uint8_t, 16> lamps{};
		std::array<uint8_t, 8> adc{};
		bool powered = true;
		int song = -1; // the one a note plays
		double bpm = 0; // and its tempo
	};
	PanelState panelState() const;
	// a row's lamps lit at any moment since the last call, for the view (Board::takeLampsLit)
	uint8_t takeLampsLit(int row) { return m_lampsLit[size_t(row & 15)].exchange(0); }
	const std::vector<uint8_t> &lcdFont() const { return m_lcdFont; }   // 256 characters x 16 rows
	// The panel's switches (matrix row 0-7, column 0-5), the analog inputs (joystick 0/1, VALUE
	// slider 5), the panel keyboard's notes (into MIDI IN, velocity 0 = off): from the message
	// thread, taken at the next block.
	korgm1::Machine &machineForTests() { return *m_machine; }
	void setPanelKey(int row, int col, bool down);
	void setAdc(int ch, uint8_t value);
	void panelNote(int note, int velocity);
	// The rear's POWER switch: off, the unit stops (silent, the LCD dark); on, it boots from its
	// battery RAM as the real one does, in real time (a plugin load is not a power-on: sessions carry
	// on).
	bool powered() const { return m_powered.load(); }
	void setPower(bool on);
	std::vector<uint8_t> ram() const;
	void setRam(const std::vector<uint8_t> &ram);   // and power on with it
	// the whole board, as a session keeps it; restoreBoard carries on from one (no boot)
	std::vector<uint8_t> boardState() const;
	bool restoreBoard(const std::vector<uint8_t> &state);

	// MIDI OUT bytes made into the host's messages, as each block does with the serial port's. For
	// tests.
	void midiOutBytes(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi);
	// The longest SysEx sent: JUCE's MidiBuffer keeps an event's size, and its size with a 6-byte
	// header, in 16 bits.
	static constexpr size_t kMaxSysex = lemus::MidiOut::kMaxSysex;

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout layout();
	// A unit with this battery RAM (none: a new unit, with Korg's factory data in it if the user has
	// the dump, else blank, which the OS fills with its own programs). Warm (a plugin load, a session: not a power-on): the OS's start-up (2.6 s)
	// run ahead here. Live (POWER, which always has the battery RAM): only reset; the audio thread
	// runs the start-up in real time, as the unit does. A new unit always boots warm: only a load
	// makes one.
	std::unique_ptr<korgm1::Machine> newMachine(const std::vector<uint8_t> *ram, bool live = false) const;

	juce::AudioProcessorValueTreeState m_params;
	std::atomic<float> *m_volume = nullptr, *m_sync = nullptr, *m_patterns = nullptr;
	std::atomic<bool> m_powered{true};
	lemus::Artwork m_artwork;
	std::vector<uint8_t> m_os, m_tables, m_lcdFont;
	std::vector<uint8_t> m_factory;   // a new unit's battery RAM with Korg's preload dump in; empty without it
	std::vector<int16_t> m_pcm;
	std::unique_ptr<korgm1::Machine> m_machine;
	mutable juce::SpinLock m_machineLock;
	int m_modelVersion = kModelVersion;
	double m_rate = 48000;

	mutable juce::SpinLock m_lcdLock;
	PanelState m_panel;
	std::array<std::atomic<uint8_t>, 16> m_lampsLit{};
	std::array<std::atomic<uint8_t>, 8> m_switches;
	std::array<std::atomic<int>, 8> m_adcSet;   // -1: as the board has it
	juce::SpinLock m_uiMidiLock;
	std::vector<uint8_t> m_uiMidi;
	lemus::MidiOut m_midiOut; // the bytes at MIDI OUT made into messages (under m_machineLock)
	// SYNC (all but the latency under m_machineLock)
	lemus::MidiClock m_clock;
	lemus::HeldMidi m_held;        // the host's MIDI, as late as the sequencer is
	juce::MidiBuffer m_due;        // what of it goes in this block
	int64_t m_samples = 0, m_lastDue = 0;
	bool m_syncWas = false;        // SYNC at the last block
	bool m_ownClock = false;       // it went off: back to the M1's own clock, once the sequencer has stopped
	bool m_newUnit = true;         // another machine: switched on, or a session's
	std::optional<bool> m_savedSync; // and that session's SYNC
	bool m_told = false;           // the song was told its place since a key was last pressed
	int m_settled = 0;             // samples since then
	std::atomic<double> m_ownLatency{0};
	// SYNC: PATTERN
	void songsOnOff();
	void songsFresh();
	void playSongs(int at);
	lemus::PatternNotes m_notes{kPatternNote, korgm1::SongPlayer::kSongs};
	korgm1::SongPlayer m_player;
	korgm1::SongPlayer::Keys m_users{}; // the panel's keys, as the user has them
	std::bitset<16 * 128> m_sounding;   // the notes the host holds that the M1 was given, by channel: their ends are its own too
	bool m_byNotes = false;             // m_player has the unit: SYNC is on PATTERN
	bool m_leaving = false;             // or it no longer is, and the unit still being stopped
	double m_startUp = 0;               // seconds until the OS is up, after POWER
	// the audio thread's own buffers, sized ahead so a block allocates nothing: MIDI OUT's bytes in
	// this block, the right side when the host gives a mono output
	std::vector<std::pair<int, uint8_t>> m_sent;
	std::vector<float> m_scratch;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KorgM1Processor)
};
