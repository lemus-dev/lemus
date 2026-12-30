// The Pro-One: the CPU board with its firmware (core/board.h, core/firmware.h) driving the analog
// board (core/voice.h), at the host's rate. MIDI notes and the panel's keyboard press the same 37
// keys, so the firmware's note priorities, arpeggiator and sequencer apply to both.
#pragma once

#include "board.h"
#include "controls.h"
#include "firmware.h"
#include "voice.h"

#include <cstdint>
#include <random>
#include <vector>

namespace proone {

class Machine {
public:
	Machine();
	void prepare(double hostRate);

	// POWER (rear): on is a power-on (the sequencer's RAM cleared to the two scales, the voice from
	// rest); off silences the unit and loses the sequences, as the real one does.
	void powerOn();
	void powerOff();
	bool powered() const { return m_powered; }

	void setControls(const Controls &c);
	const Controls &controls() const { return m_controls; }
	void setWheels(const Wheels &w);
	void setJacks(const Jacks &j);
	// A key of the keyboard (0 = C0 .. 36 = C3), held or let go.
	void setKey(int key, bool down);
	bool key(int key) const { return m_board.key(key); }

	// n host-rate samples of AUDIO OUT; audioIn: AUDIO IN's samples (nullptr: nothing plugged in); clkIn: GATE/CLK IN's, 1 high.
	void render(float *out, int n, const float *audioIn, const uint8_t *clkIn = nullptr);

	// Idle: the voice has settled to silence and nothing plays it; the model is skipped and the
	// output is exact zeros until a key, a control or the clock changes something.
	bool asleep() const { return m_asleep; }
	void wake();

	// The firmware's RAM (the sequences), for the session.
	std::vector<uint8_t> saveRam() const { return m_firmware.saveRam(); }
	void saveRam(std::vector<uint8_t> &r) const { m_firmware.saveRam(r); }
	bool loadRam(const std::vector<uint8_t> &ram, uint8_t switches) { return m_firmware.loadRam(ram, switches); }
	static uint8_t switchBits(const Controls &c); // Board::SwitchBit

	Board &board() { return m_board; }
	const Board &board() const { return m_board; }
	Firmware &firmware() { return m_firmware; }
	Voice &voice() { return m_voice; }
	const Voice &voice() const { return m_voice; }
	double rate() const { return m_rate; }

	// AUDIO IN volts for a full-scale sample [chosen]: 1 V peak, a consumer line level. The jack
	// feeds the noise preamp (x214), so it overdrives easily, as on the unit.
	static constexpr double kInputVolts = 1.0;

	// For tools: no drift (renders compared sample for sample, fits).
	void setDrift(bool on);
	// The random streams (noise, the CEM3320's noise, drift): each plugin instance its own unit;
	// 0, the default, the fixed streams the tools and tests use. Reseeds now (the drift from tuned).
	void setSeed(uint64_t seed);

private:
	bool mayHalt() const;
	void stepDrift(double seconds);
	void resetDrift();

	// Drift (docs/model.md, "Drift"): the slow wander with temperature, always on. One temperature
	// walk for the board (kelvin from where it was tuned), pulled back to tuned. The CEM3340s
	// compensate their exponential scale on chip, so what moves the oscillators is linear: the
	// polystyrene timing capacitors and the reference currents (kDriftLinear cents a kelvin, both
	// alike); each oscillator has a walk of its own as well (its parts' own tempcos and place). The
	// CEM3320's control scale is q/kT with no tempco resistor before it: the filter moves with the
	// same temperature (Vcf3320::setTemperature). From tuned at power-on; stepped once a render call
	// in closed form, asleep too.
	static constexpr double kDriftKelvin = 1.0, kDriftTau = 600;      // rms, seconds
	static constexpr double kDriftOscCents = 0.3, kDriftOscTau = 600; // rms, seconds
	static constexpr double kDriftLinear = 0.4;                       // cents a kelvin
	bool m_driftOn = true;
	double m_driftT = 0;          // kelvin
	double m_driftOsc[2] = {0, 0}; // cents
	std::mt19937 m_driftRng{21};
	uint64_t m_seed = 0;

	Board m_board;
	Firmware m_firmware;
	Voice m_voice;
	Controls m_controls;
	Wheels m_wheels;
	Jacks m_jacks;
	double m_rate = 48000;
	bool m_powered = true;
	bool m_asleep = false;
	int m_quietSamples = 0;
	int64_t m_sleptSamples = 0; // asleep so far: the filter envelope's release on waking
};

} // namespace proone
