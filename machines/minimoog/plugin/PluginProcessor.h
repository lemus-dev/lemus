#pragma once

#include "minimoog/core/board.h"

#include "host/Artwork.h"
#include "host/StandaloneInput.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

// The Minimoog Model D: its analog boards as the netlists run them (minimoog::Board). MIDI notes
// press the keyboard's keys (MIDI 41 is the low F; notes past the 44 keys extend the string), pitch
// bend turns the PITCH wheel and CC 1 the MOD wheel. Circuit only: no ROM. In the standalone app
// your audio input is the side-chain, by the bar's EXT IN (lemus::StandaloneInputUser): the app
// opens it with the bus, so it plugs into INPUT EXT. SIGNAL as a DAW's does.
class MinimoogProcessor : public juce::AudioProcessor, public lemus::ArtworkUser, public lemus::StandaloneInputUser {
public:
	// artwork: the nameplate's brand marks (artworkSpec()), or none.
	explicit MinimoogProcessor(lemus::Artwork artwork = {});
	~MinimoogProcessor() override;

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override;

	const juce::String getName() const override { return "Minimoog Model D"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	// LOUDNESS DECAY at 10 with the DECAY switch on: the contour's time constant is about 9.7 s
	// (docs/circuit/contour.md), so a full-level note takes this long to fall 120 dB.
	double getTailLengthSeconds() const override { return 140.0; }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	juce::AudioProcessorValueTreeState &params() { return m_params; }
	// The nameplate's brand marks (optional, from the user): a file per place in artwork/minimoog/
	// in the ROM folder, each a docs/panel.json logo box (the host tests check they match), or an
	// older minimoog.svg pack. The driver's, and the tools'.
	static lemus::ArtworkSpec artworkSpec();
	void setArtwork(lemus::Artwork artwork) override { m_artwork = std::move(artwork); }
	const lemus::Artwork &artwork() const { return m_artwork; }
	// The model version a session is saved with, so old projects keep their sound.
	static constexpr int kModelVersion = 1;
	int modelVersion() const { return m_modelVersion; }

	// Panel -> board: the keyboard's keys (0 = low F .. 43 = top C) and the wheels, from the UI.
	// Queued, applied at the next block.
	void setKey(int key, bool down);
	void setPitchWheel(double w); // 0..1, 0.5 the detent; < 0 releases it to MIDI
	void setModWheel(double w);   // 0..1; < 0 releases it to MIDI

	bool asleep() const { return m_asleep; }
	// The DAW's cable in INPUT EXT. SIGNAL (the side-chain): sound has come in since the host turned
	// the bus on. What the host routes is heard while the PHONES cable is out, whether or not.
	bool sideChainIn() const { return m_hostIn.load(std::memory_order_relaxed); }
	double sleepHissLevel() const { return m_asleep ? m_sleepHiss : 0.0; } // rms, full scale 1
	void setIdleSleep(bool on) { m_idleSleep = on; } // tests: off, the board runs through silence
	// Tools and tests: instances made from now on use the board's fixed random streams (renders
	// repeat), not their own (as MOOG_SEED=0).
	static void fixedSeeds(bool on) { s_fixedSeeds = on; }
	// Tools: the board itself (between blocks only).
	minimoog::Board &board() { return m_board; }
	// What the board's iterative solves did since the processor was made (core/solver_stats.h): for
	// tools (tools/corners), between blocks.
	minimoog::SolverStats solverStats() const { return m_board.solverStats(); }

	// Machine -> UI.
	struct Snapshot {
		std::array<bool, minimoog::kKeys> keys{};
		double pitchWheel = 0.5, modWheel = 0;
		bool overload = false;
		float peak = 0;
	};
	Snapshot snapshot() const;

	// Parameter IDs, shared with the view and the tools.
	struct Id {
		static constexpr const char *tune = "tune", *glide = "glide", *modMix = "modMix", *oscMod = "oscMod",
		                            *osc3Control = "osc3Control";
		static constexpr const char *range1 = "range1", *range2 = "range2", *range3 = "range3";
		static constexpr const char *wave1 = "wave1", *wave2 = "wave2", *wave3 = "wave3";
		static constexpr const char *freq2 = "freq2", *freq3 = "freq3";
		static constexpr const char *vol1 = "vol1", *vol2 = "vol2", *vol3 = "vol3", *volExt = "volExt",
		                            *volNoise = "volNoise";
		static constexpr const char *on1 = "on1", *on2 = "on2", *on3 = "on3", *onExt = "onExt", *onNoise = "onNoise",
		                            *noise = "noise";
		static constexpr const char *filterMod = "filterMod", *kbd1 = "kbd1", *kbd2 = "kbd2";
		static constexpr const char *cutoff = "cutoff", *emphasis = "emphasis", *amount = "amount";
		static constexpr const char *fAttack = "fAttack", *fDecay = "fDecay", *fSustain = "fSustain";
		static constexpr const char *lAttack = "lAttack", *lDecay = "lDecay", *lSustain = "lSustain";
		static constexpr const char *volume = "volume", *mainOut = "mainOut", *a440 = "a440", *phones = "phones",
		                            *power = "power", *phonesToExt = "phonesToExt";
		static constexpr const char *decay = "decay", *glideOn = "glideOn";
	};

	// Tools: power-ons whose operating points the cold-start thread worked out (the rest ran on the
	// audio thread).
	int preparedPowerOns() const { return m_preparedPowerOns; }

private:
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
	minimoog::Controls currentControls() const;
	// The parameters' values, found once by ID (the constructor): no lookup by name on the audio
	// thread. In Id's order.
	enum Param {
		pTune, pGlide, pModMix, pOscMod, pOsc3Control, pRange1, pRange2, pRange3, pWave1, pWave2, pWave3, pFreq2, pFreq3,
		pVol1, pVol2, pVol3, pVolExt, pVolNoise, pOn1, pOn2, pOn3, pOnExt, pOnNoise, pNoise, pFilterMod, pKbd1, pKbd2,
		pCutoff, pEmphasis, pAmount, pFAttack, pFDecay, pFSustain, pLAttack, pLDecay, pLSustain, pVolume, pMainOut, pA440,
		pPhones, pPower, pPhonesToExt, pDecay, pGlideOn, kParams
	};
	std::array<std::atomic<float> *, kParams> m_value{};
	double value(Param k) const { return double(m_value[size_t(k)]->load()); }
	int choice(Param k) const { return juce::roundToInt(m_value[size_t(k)]->load()); }
	bool on(Param k) const { return m_value[size_t(k)]->load() >= 0.5f; }
	void handleMidi(const juce::MidiMessage &m);
	void wake()
	{
		m_asleep = false;
		m_quiet = 0;
		m_quietSumSq = 0;
	}

	juce::AudioProcessorValueTreeState m_params;
	lemus::Artwork m_artwork;
	minimoog::Board m_board;
	int m_modelVersion = kModelVersion;
	double m_rate = 48000;
	minimoog::Controls m_lastControls;
	bool m_haveControls = false;

	// Keys held, by source: MIDI notes and the panel's keys (a key is down while either holds it).
	std::array<int, 128> m_midiHeld{}; // count per MIDI note
	std::array<bool, minimoog::kKeys> m_panelHeld{};
	double m_midiBend = 0.5, m_midiMod = 0;
	std::atomic<double> m_uiBend{-1}, m_uiMod{-1};
	double m_lastBend = -1, m_lastMod = -1;

	struct PanelEvent {
		int key;
		bool down;
	};
	juce::SpinLock m_queueLock;
	std::vector<PanelEvent> m_queue;

	// Idle: once the output has stayed at the floor for 0.1 s with no key down, the contours settled
	// and no host audio coming in, the board sleeps until a key, a wheel, a control or the host's
	// audio moves: the hiss runs on, white noise at the floor just measured (exact zeros if that was
	// silence: MAIN OUTPUT off).
	bool m_asleep = false, m_idleSleep = true;
	void sleepHiss(float *out, int n);
	bool m_poweredOn = false; // the board has been switched on (a power-on on the next block if not)
	// POWER off: nothing touches the board until it is switched on again, so the power-on's
	// operating points (Board::reset, 150 million instructions: several blocks' time on the audio
	// thread) are worked out meanwhile on a thread of their own, and the power-on itself is
	// Board::powerOnPrepared, the same to the bit. Switched on again before that thread has started
	// (or with no thread), it all runs on the audio thread as before; while it runs, the audio thread
	// waits for it.
	enum Cold { kColdIdle, kColdAsked, kColdWorking, kColdReady };
	std::atomic<int> m_cold{kColdIdle};
	std::thread m_coldThread;
	std::mutex m_coldMutex;
	std::condition_variable m_coldWake;
	bool m_coldQuit = false; // under m_coldMutex
	int m_preparedPowerOns = 0;
	void coldLoop();
	void askColdStart();  // the audio thread hands the board over (the first block off)
	bool takeColdStart(); // the audio thread takes it back (a power-on): true if reset() has run
	void waitColdIdle();  // the board back from the thread, whatever it was doing (prepareToPlay)
	double m_quietSumSq = 0, m_sleepHiss = 0;
	uint32_t m_hissSeed = 0x9e3779b9u;
	bool m_fixedSeeds = false;  // fixedSeeds(true) or MOOG_SEED=0
	static std::atomic<bool> s_fixedSeeds;
	uint64_t m_seedState = 0;
	void reseed();
	int m_quiet = 0;
	double m_quietFout = 0, m_quietLout = 0;
	int m_keysDown = 0;
	// INPUT EXT. SIGNAL: the side-chain's channels mixed (processBlock), the host routing it
	std::vector<float> m_in;
	std::atomic<bool> m_hostIn{false};
	bool m_hostPlugged = false;

	mutable juce::SpinLock m_snapLock;
	Snapshot m_snap;
	float m_peak = 0;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MinimoogProcessor)
};
