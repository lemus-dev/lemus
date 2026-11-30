// The Drumulator: the digital board (core/board.h) and the analog board (core/analog.h) run slot
// by slot at 166,666.67 Hz, brought to the host's rate by core/resampler.h. MIX OUT, the eight
// channel jacks and the metronome jack are its outputs.
#pragma once

#include "analog.h"
#include "board.h"
#include "hiss.h"
#include "resampler.h"

#include <array>
#include <cstdint>
#include <vector>

namespace drumulator {

// The jacks after MIX OUT, in the rear panel's names (SM p.67, schematic p.12-13).
enum Jack : int { kJackLoTom, kJackMidHiTom, kJackClaveCowbell, kJackClaps, kJackRide, kJackHiHat, kJackSnareRim, kJackBass, kJackClick, kJacks };

class Machine {
public:
	Machine();
	// program: the OS EPROM (8 KB) or empty (voice mode); sound: the four sound ROMs, 64 KB.
	void load(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound);
	void prepare(double hostRate);

	// POWER: on is a power-on (the Z-80 from reset, the battery-backed RAM kept); off silences the
	// unit (the CPU stops, the display goes dark).
	void powerOn();
	void powerOff();
	bool powered() const { return m_powered; }

	// n host-rate samples: MIX OUT into mix; each jack into jacks[j] where it is non-null. Volts /
	// kVoltsFullScale.
	void render(float *mix, float *const *jacks, int n);

	// The sounds by the firmware's number (0 clave .. 11 low tom), straight into the controller at
	// `level` 0-15, as OS 3.0's MIDI mode plays them (docs/firmware.md, "MIDI").
	void playSound(int sound, int level);
	// A MIDI byte into the MIDI IN board (OS 3.0's own MIDI mode reads it).
	void midiByte(uint8_t b) { m_board.midiIn(b); wake(); }

	void setKey(int key, bool down) { m_board.setKey(key, down); }
	void setSlider(double p) { m_board.setSlider(p); }
	void setMixVolume(double p) { m_analog.setMixVolume(p); }
	void setClickVolume(double p) { m_analog.setClickVolume(p); }
	void setGate(int i, bool high) { m_board.setGate(i, high); }
	void setFootswitch(int i, bool closed) { m_board.setFootswitch(i, closed); }

	// Idle: no channel's hold has moved for 100 ms, no click, the toms' transients done and every
	// output settled: the analog board is skipped and the outputs hold what they settled at, exact
	// zeros when that is silence (a sound stopped a sample past its end holds a small DC, as the
	// unit does: docs/model.md). The CPU keeps running (the display, the keys, the sequencer), and
	// the hiss goes on on top (core/hiss.h).
	bool asleep() const { return m_asleep; }
	void wake();

	// Tools only: the hiss off, for checks that compare the board sample for sample or wait for it
	// to settle exactly. The plugin always hisses.
	void setHiss(bool on) { m_hissOn = on; }

	// The display (4 digits, left to right, segment bits as the board's latch: bit 0 d, 1 the
	// decimal point, 2 c, 3 g, 4 b, 5 e, 6 a, 7 f) and the LED group's latch bits; 0 = dark.
	struct Display {
		std::array<uint8_t, 4> digits{};
		uint8_t leds = 0;
	};
	Display display() const;

	// The whole unit as it stands (core/board.h saveState), and back: a session reopens it exactly.
	std::vector<uint8_t> saveState() const;
	void saveState(std::vector<uint8_t> &into) const; // into a buffer it reuses (the audio thread's copy)
	bool loadState(const std::vector<uint8_t> &state);
	// A unit as it leaves the factory and has been on a while: the firmware's own memory clear
	// (POOF, SM p.17: segment mode, ERASE held, CASSETTE, ENTER), then, given a tape's half-cycles
	// (core/tape.h), the factory's segments loaded from it as E-mu did (CASSETTE, LOAD, the tape into
	// CLK/CASS IN), kept only if the firmware shows GOOd; then a power cycle and its self-test. Run
	// on a board of its own: about 6 s of the unit's time, 25 s with a tape.
	static std::vector<uint8_t> factoryState(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound,
	                                         const std::vector<bool> &tapeHalves = {});

	std::vector<uint8_t> nvRam() const { return m_board.nvRam(); }
	void setNvRam(const std::vector<uint8_t> &r) { m_board.setNvRam(r); }

	Board &board() { return m_board; }
	const Board &board() const { return m_board; }
	Analog &analog() { return m_analog; }
	double rate() const { return m_rate; }
	double latencySamples() const { return m_resampler.latencyOut(); }

	static constexpr double kVoltsFullScale = 10.0; // as the other Lemus machines: 10 V peak = 0 dBFS

private:
	Board m_board;
	Analog m_analog;
	Resampler m_resampler;
	double m_rate = 48000;
	bool m_powered = true;
	Hiss m_hiss;                         // the outputs' own hiss (core/hiss.h), asleep or not
	std::array<float, 10> m_hissOut{};
	bool m_hissOn = true;
	bool m_asleep = false;
	int m_quietSlots = 0;
	std::array<float, 10> m_frame{};
	std::array<float, 10> m_outFrame{};
	std::array<bool, 10> m_want{};
	std::array<float, kChannels> m_lastHold{};
	std::array<float, 10> m_sleepOut{};   // asleep: the outputs as they settled (host rate)
	std::array<float, 10> m_sleepIn{};    // and the frame the resampler goes on taking
};

} // namespace drumulator
