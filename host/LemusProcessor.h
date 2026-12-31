#pragma once

#include "Machine.h"
#include "SlotParameter.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <bitset>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// The host plugin. Each machine's own plugin (ro-mono-303) is this class built with that machine
// alone (LEMUS_MACHINE): an instance starts with it loaded. Lemus (instruments) and Lemus FX
// (effects) are this class built with all their machines: an instance starts empty, the user picks
// a machine, and the instance keeps that machine. Either way the session saves which machine it
// is. The machine is an AudioProcessor of its own, run inside this one: audio, MIDI, the host's
// transport, state and the editor pass straight through, and its parameters appear to the host
// through the fixed slots.
class LemusProcessor final : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::AudioProcessorListener {
public:
	static constexpr int kSlots = 128;
	static constexpr bool kInstrument = JucePlugin_IsSynth != 0;

	LemusProcessor();
	~LemusProcessor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override;
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
	// The host's bypass: the machine doesn't run, so MIDI sent meanwhile never reaches it. An
	// instrument lets go of the notes it still holds at the first block after (processBlock).
	void processBlockBypassed(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
	void setNonRealtime(bool isNonRealtime) noexcept override;
	juce::VST3ClientExtensions *getVST3ClientExtensions() override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return JucePlugin_Name; }
	bool acceptsMidi() const override { return JucePlugin_WantsMidiInput != 0; }
	bool producesMidi() const override { return JucePlugin_ProducesMidiOutput != 0; }
	bool isMidiEffect() const override { return JucePlugin_IsMidiEffect != 0; }
	double getTailLengthSeconds() const override { return m_tail.load(); }

	// An editor opened or closed (message thread). While one is open and the host has stopped calling
	// (some hosts call a plugin only during playback, or not while it's silent), the machine runs
	// here instead, on silence and with nothing heard, so its panel works as the unit's does: the
	// firmware takes the keys and draws the display (IdleRunner).
	void editorOpened();
	void editorClosed();
	// For tests: true while the machine runs here rather than in the host's calls.
	bool idling() const { return m_idling.load(std::memory_order_relaxed); }

	// The first `channels` of what the host gives, made numbers a machine can take (processBlock; for tests).
	static void checkInput(juce::AudioBuffer<float> &buffer, int channels);

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	// One preset, named: hosts list it, and the VST3 validator fails an unnamed one.
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	// The state in a file of the user's (message thread): the bytes a session keeps, which is also
	// what the standalone app's Options menu saves and loads. Each returns the empty string, or
	// what went wrong. A load into a playing instance holds the audio for the moment it takes.
	juce::String saveStateTo(const juce::File &file);
	juce::String loadStateFrom(const juce::File &file);
	// The State pop-up's Reset: the loaded machine made again from the ROM folder with none of its
	// state, as a new instance starts (its memory as a new one holds it, every control and setting
	// at its default). Message thread. False while the instance is empty.
	bool resetMachine();

	// The loaded machine, or nullptr while the instance is empty. Message thread.
	const lemus::MachineInfo *machine() const { return m_info; }
	juce::AudioProcessor *machineProcessor() const { return m_machine.get(); }
	lemus::SlotParameter &slot(int i) { return *m_slots[size_t(i)]; }

	// Loads a machine into the instance (message thread). False if this host doesn't have it or
	// its required ROMs aren't in the ROM folder. Listeners get a change message.
	bool selectMachine(const juce::String &id);

	// The ROMs a machine lists that the ROM folder doesn't have, optional ones included.
	// The ROMs the folder lacks: those whose absence reduces the machine, or with `extras` the
	// extras too (RomSpec::extra).
	static std::vector<lemus::RomSpec> missingRoms(const lemus::MachineInfo &info, bool extras = false);
	// True if any of `roms` is required.
	static bool anyRequired(const std::vector<lemus::RomSpec> &roms);

	// A session's machine that couldn't be loaded (this build doesn't have it, or its ROMs are
	// missing). Its state is kept, so saving doesn't lose it; retryMissing() loads it once it can.
	const juce::String &missingMachine() const { return m_missingId; }
	bool retryMissing();

	// Which artwork the loaded machine got, for the About box.
	const juce::String &artworkNote() const { return m_artworkNote; }
	// Reads the loaded machine's artwork from the ROM folder again (message thread). If it changed,
	// hands it to the machine and sends a change message, so the editor builds the machine's editor
	// again, and returns true.
	bool reloadArtwork();
	// Goes up each time the artwork changes.
	int artworkVersion() const { return m_artworkVersion; }
	// The optional ROMs the loaded machine runs without, and what it lacks, for the About box.
	const juce::String &romNote() const { return m_romNote; }
	// The same ROMs, for the bar: while there are any it shows the mode and offers to add them.
	const std::vector<lemus::RomSpec> &romsWithout() const { return m_without; }
	// Reloads the machine if the ROM folder now has more of its ROMs, keeping its state (message
	// thread): an optional ROM added since it loaded comes into use. False if nothing new is there.
	bool reloadWithRoms();

private:
	static BusesProperties buses();
	std::unique_ptr<juce::AudioProcessor> createMachine(const lemus::MachineInfo &info);
	static juce::String artworkNote(const lemus::ArtworkSpec &spec, const lemus::romfolder::ArtworkFound &art);
	static juce::String fingerprint(const lemus::romfolder::ArtworkFound &art);
	void install(const lemus::MachineInfo &info, std::unique_ptr<juce::AudioProcessor> machine, bool announceValues);
	// Lays the machine out as the host has it and prepares it: true if m_monoOuts is to go with it.
	bool configure(juce::AudioProcessor &machine);
	void runMachine(juce::AudioProcessor &machine, juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi);

	void audioProcessorParameterChanged(juce::AudioProcessor *, int index, float newValue) override;
	void audioProcessorChanged(juce::AudioProcessor *, const juce::AudioProcessorListener::ChangeDetails &) override;
	void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor *, int index) override;
	void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor *, int index) override;

	std::array<lemus::SlotParameter *, kSlots> m_slots{};
	const lemus::MachineInfo *m_info = nullptr;
	std::unique_ptr<juce::AudioProcessor> m_machine;
	// Machines replaced by a session load. Kept until this instance goes: a host may still be
	// reading a slot that pointed into one.
	std::vector<std::unique_ptr<juce::AudioProcessor>> m_retired;

	juce::String m_missingId;
	juce::MemoryBlock m_missingState;
	juce::String m_artworkNote;
	int m_artworkVersion = 0;
	juce::String m_artworkPrint; // what the loaded artwork was read from (fingerprint)
	juce::String m_romNote;
	std::vector<lemus::RomSpec> m_without;

	double m_rate = 44100.0;
	int m_block = 512;
	bool m_prepared = false;
	bool m_monoOuts = false;   // the host has the other outputs in stereo, the machine takes them in mono only
	bool m_configured = false; // the loaded machine was prepared: it can run, after a release too (a
	                           // release does nothing in a machine; some hosts release a stopped plugin)

	// The host's play head as the machine sees it, keeping the last position it was given. While the
	// machine runs without the host it reads that position, stopped.
	class PlayHead final : public juce::AudioPlayHead {
	public:
		juce::AudioPlayHead *host = nullptr; // null: without the host
		void nextBlock(int samples, double rate); // before each of the host's blocks, the bypassed ones too
		void restart() { m_counting = false; }    // the host's next block isn't the one after its last
		juce::Optional<PositionInfo> getPosition() const override;
		bool canControlTransport() override { return host != nullptr && host->canControlTransport(); }
		void transportPlay(bool shouldStartPlaying) override;
		void transportRecord(bool shouldStartRecording) override;
		void transportRewind() override;
		bool wasStopped() const { return m_last.hasValue() && !m_last->getIsPlaying(); }
		bool hasPosition() const { return m_last.hasValue(); }

	private:
		static juce::Optional<PositionInfo> checked(juce::Optional<PositionInfo> p);
		juce::Optional<PositionInfo> m_now;          // this block's
		mutable juce::Optional<PositionInfo> m_last; // the last a machine asked for
		bool m_counting = false;                     // it played in the block before this one
		double m_next = 0;                           // the place counted for the next one, in quarter notes
		bool m_wrapped = false;                      // round the loop: its sample position goes back too, no jump
		juce::Optional<double> m_at;                 // the last block's sample position, and its length
		int64_t m_length = 0;
	};
	class IdleRunner;
	// One short block without the host, under the callback lock: the time it ran, in ms, or 0 if the
	// host is calling or the machine can't run now.
	double runIdle(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi);
	PlayHead m_playHead;                // under the callback lock
	std::atomic<uint32_t> m_hostCall{0}; // when the host last called (juce::Time::getMillisecondCounter)
	std::atomic<bool> m_idling{false};
	std::unique_ptr<IdleRunner> m_idleRunner; // while an editor is open
	int m_editors = 0;
	std::atomic<double> m_tail{0.0};

	// The MIDI notes and sustain pedals the machine was sent and still holds (an instrument, audio
	// thread). A note-off sent while the plugin is bypassed never reaches the machine, and one it
	// misses can leave a note sounding (ko-mono-20 counted note-ons against note-offs), so when it
	// runs again after a bypass every held note gets a note-off, and every held pedal a CC 64 of 0,
	// ahead of that block's own MIDI. A session keeps them too, and lets go of them as it opens: the
	// keys and pedal that held them are up by then (ko-digital-1 sounded on for good, card #273). What
	// the DAW holds as it opens stays held.
	void trackMidi(const juce::MidiBuffer &midi);
	void addHeld(juce::MemoryBlock &to);       // what is held or still to let go of, ORed into a session's bytes for it
	void letGoOfSaved(const juce::var &saved); // a session's, but for what the DAW holds now, let go of in the next block
	juce::AudioBuffer<float> &copyInputs(juce::AudioBuffer<float> &buffer, juce::AudioBuffer<float> &view);
	juce::AudioBuffer<float> m_inputs; // copyInputs' copy
	void releaseHeld(juce::MidiBuffer &midi);
	std::array<std::bitset<128>, 16> m_heldNotes{};
	uint16_t m_sustained = 0; // a bit per channel
	bool m_letGo = false; // what is held gets let go of in the next block (after a bypass)
	std::array<std::bitset<128>, 16> m_savedNotes{}; // a session's (letGoOfSaved), let go of in the next block
	uint16_t m_savedPedals = 0;
	bool m_letGoSaved = false;
	juce::MidiBuffer m_releaseMidi; // the block's own MIDI while the releases go ahead of it (room taken in prepareToPlay)

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LemusProcessor)
};
