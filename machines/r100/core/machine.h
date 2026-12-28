// The R-100: the digital board (core/board.h) frame by frame, the audio path after the DAC
// (core/analog.h) at four times the frame rate, brought to the host's rate by core/resampler.h.
// Outputs: the stereo jacks (L/MONO, R), OUTPUTS 1-8 and the METRONOME jack.
#pragma once

#include "analog.h"
#include "board.h"
#include "resampler.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace r100 {

class Machine {
public:
	static constexpr int kMetro = Analog::kMix + Analog::kIndividual;
	static constexpr int kOutputs = kMetro + 1; // L, R, 1-8, METRONOME

	// program: U18 then U16 (64 KB, empty: none); sound: U24 (512 KB).
	Machine(std::vector<uint8_t> program, std::vector<uint8_t> sound);
	void prepare(double hostRate);

	// POWER (rear): on is a power-on (the CPU from reset, the battery-backed SRAM kept); off
	// silences the unit.
	void powerOn();
	void powerOff();
	bool powered() const { return m_powered; }

	// n host-rate samples of the outputs (L, R, 1..8, METRONOME), each where non-null; volts /
	// kVoltsFullScale. The METRONOME jack is silent without a plug in it (setMetronomePlugged).
	void render(float *const out[kOutputs], int n);
	// n frames before the resampler (tools): out[k] holds n * 4 values at the analog stage's rate.
	void renderNative(float *const out[kOutputs], int frames);

	Board &board() { return *m_board; }
	const Board &board() const { return *m_board; }
	Analog &analog() { return m_analog; }
	void setVolume(double position) { m_analog.setVolume(position); }
	void setMetronomeVolume(double position) { m_analog.setMetronomeVolume(position); }
	// A plug in the METRONOME jack: the click leaves the stereo mix for the jack.
	void setMetronomePlugged(bool plugged) { m_analog.setMetronomePlugged(plugged); }

	// Idle: no voice playing for 100 ms and every output settled: the analog stage is skipped and
	// the outputs are exact zeros. The CPU keeps running (the LCD, the keys, the sequencer).
	bool asleep() const { return m_asleep; }
	void wake();

	// The whole unit as it stands (the board's state, then the machine's), and back: a session reopens
	// it exactly. false: not a state of this build (the unit is left as it was).
	void saveState(std::vector<uint8_t> &into) const;
	bool loadState(const std::vector<uint8_t> &state);
	// The SRAM inside a saved state, or null.
	static const uint8_t *ramIn(const std::vector<uint8_t> &state);
	// The SRAM alone (patterns, songs, settings): what a state from another build keeps.
	bool loadRam(const std::vector<uint8_t> &ram);
	// A unit as it leaves the factory: memory initialised (POWER on with ERASE held, the firmware's
	// table setup) and cleared (ALL MEMORY ERASE: COMMAND SELECT 1 with ERASE, ENTER twice), then
	// powered on again. About 12 s of the unit's time; its state (saveState). With `dump`
	// (factoryDump), Kawai's factory memory then goes in through MIDI IN, as the firmware takes a
	// data dump, and the unit is powered on again: about 12 s more. If the unit doesn't show
	// RECEIVED, the state is the cleared one.
	static std::vector<uint8_t> factoryState(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound,
	                                         const std::vector<uint8_t> &dump = {});
	// Kawai's factory settings for the R-100, its own SysEx file (R100.syx, 18,811 bytes: one ALL
	// DATA DUMP on channel 1 holding the demo patterns, songs 00-04 and chain 0, KAWAI R-100 DEMO),
	// mended so the firmware takes it. Song 04 (MEATY) ends on a step of pattern FF, which the firmware
	// answers with ERROR, and its record runs on into about 2.3 KB of stale memory (an empty pattern,
	// pieces of older songs): the step goes (the song's 10 steps become 9) and so do those bytes.
	// Anything but that file gives nothing.
	static std::vector<uint8_t> factoryDump(const std::vector<uint8_t> &syx);

	double rate() const { return m_rate; }
	double latencySamples() const { return m_resampler.latencyOut(); }

	// Volts at the jacks for 0 dBFS: 4.8 V, so the stock kit's bass drum (BD3, the loudest of its
	// three: MIDI note 37 at velocity 127, the factory LEVEL and pan, STEREO VOLUME full: 2.40 V)
	// peaks near -6 dBFS (RULES.md, the level standard). OUTPUTS 1-8 keep their level against the mix.
	static constexpr double kVoltsFullScale = 4.8;
	static constexpr double kNativeRate = Analog::kRate;

private:
	void runFrame();
	void machineIo(StateIo &s);

	std::unique_ptr<Board> m_board;
	Analog m_analog;
	Resampler m_resampler;
	double m_rate = 48000;
	bool m_powered = true, m_asleep = false;
	int m_quietFrames = 0;
	float m_steps[kAnalogOversample][kOutputs]{};
	int m_stepRead = kAnalogOversample;
	std::array<float, kOutputs> m_outFrame{};
	std::array<bool, kOutputs> m_want{};
	mutable std::vector<uint8_t> m_scratch;
};

} // namespace r100
