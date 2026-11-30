// The HR-16 (and HR-16:B): the digital board (core/board.h) frame by frame, the audio path after
// the DAC (core/analog.h) at four times the frame rate, brought to the host's rate by
// core/resampler.h. OUT 1 (left, right) and OUT 2 (left, right) are its outputs.
#pragma once

#include "analog.h"
#include "board.h"
#include "resampler.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace hr16 {

class Machine {
public:
	// rom: the 27C256 as read or descrambled (empty: none); sound: U16 then U15 (2 x 512 KB).
	Machine(std::vector<uint8_t> rom, std::vector<uint8_t> sound);
	void prepare(double hostRate);

	// POWER (rear): on is a power-on (the 80C31 from reset, the battery-backed SRAM kept); off
	// silences the unit (the board stops, the LCD goes dark).
	void powerOn();
	void powerOff();
	bool powered() const { return m_powered; }

	// n host-rate samples of the four outputs (OUT 1 L, R, OUT 2 L, R), each where non-null; volts
	// / kVoltsFullScale. OUT 1 is after VOLUME.
	void render(float *const out[Dm3ag::kOutputs], int n);
	// n frames at the frame rate, before the resampler (tools): out[k] holds n * 4 values, the
	// analog stage's own rate (187.5 kHz).
	void renderNative(float *const out[Dm3ag::kOutputs], int frames);

	Board &board() { return *m_board; }
	const Board &board() const { return *m_board; }
	Analog &analog() { return m_analog; }
	void setVolume(double position) { m_analog.setVolume(position); }

	// Idle: no voice playing for 100 ms and every output settled: the analog stage is skipped and
	// the outputs are exact zeros. The 80C31 keeps running (the LCD, the keys, the sequencer).
	bool asleep() const { return m_asleep; }
	void wake();

	// The whole unit as it stands (core/board.h saveState), and back: a session reopens it exactly.
	std::vector<uint8_t> saveState() const;
	void saveState(std::vector<uint8_t> &into) const;
	bool loadState(const std::vector<uint8_t> &state);
	// A unit as it leaves the factory and has been set up once: the firmware's own first power-on (it
	// clears the memory it finds unset), then RECEIVE MIDI DRUM NOTES turned on from the panel
	// (MIDI/UTIL, the data slider to page 2, +, PATT), the data slider left at `slider` (0-1), as a
	// player would leave it. About 4 s of the unit's time; its state (saveState).
	static std::vector<uint8_t> factoryState(const std::vector<uint8_t> &rom, const std::vector<uint8_t> &sound, double slider = 0.5);
	// The SRAM alone (patterns, songs, settings): what a state from another build keeps.
	bool loadRam(const std::vector<uint8_t> &ram);

	double rate() const { return m_rate; }
	double latencySamples() const { return m_resampler.latencyOut(); }

	static constexpr double kVoltsFullScale = 10.0; // as the other Lemus machines: 10 V peak = 0 dBFS
	static constexpr double kNativeRate = kFrameRate * kAnalogOversample;

private:
	void runFrame();

	std::unique_ptr<Board> m_board;
	Analog m_analog;
	Resampler m_resampler;
	double m_rate = 48000;
	bool m_powered = true, m_asleep = false;
	int m_quietFrames = 0;
	float m_steps[kAnalogOversample][Dm3ag::kOutputs]{};
	int m_stepRead = kAnalogOversample; // steps of m_steps not yet pushed
	std::array<float, Dm3ag::kOutputs> m_outFrame{};
	std::array<bool, Dm3ag::kOutputs> m_want{true, true, true, true};
	std::vector<uint8_t> m_scratch;
};

} // namespace hr16
