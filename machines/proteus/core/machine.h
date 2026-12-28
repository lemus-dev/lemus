// The Proteus/1 XR as a whole, without JUCE: the board at LSI #1's rate (39,062.5 Hz), the six
// DAC channels through their output filters into the host's rate, MIDI in paced as the USART
// takes it, the panel, the battery RAM. Used by the plugin and the tools.
#pragma once

#include "board.h"
#include "dacout.h"

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace proteus {

class Machine {
public:
	// outputs: main left/right, sub 1 left/right, sub 2 left/right
	static constexpr int kOutputs = Lsi::kOutputs;
	// volts at the jacks to the host's full scale: set by the level standard (docs/improvements.md)
	// (C4 E4 G4 C5 at velocity 100 on the initialized unit's preset 000, Stereo Piano: -18 dBFS RMS
	// over its first second, the power mean of 16 start times; one chord reads -19.3 to -17.1, as
	// the firmware's main loop spaces the four onsets and the octave's partials add or cancel)
	static constexpr float kVoltsToHost = 2.99f;

	// the program EPROMs (IC37 low, IC38 high, 64 KB each), the eight wave ROMs (512 KB each, in
	// MAME's order: ip402, ip382, ip403, ip383, ip404, ip384, ip405, ip385) and the LCD's font ROM
	// expansion (optional): the ProtoLogic expansion's eight wave ROMs, likewise (ip705, ip505, ip706,
	// ip506, ip707, ip507, ip708, ip508), at the 2 M words after the stock ones. The firmware has its
	// instruments (126 to 195) either way; without them they read zeros
	Machine(const uint8_t *low, const uint8_t *high, const uint8_t *const waves[8], const uint8_t *font,
	        const uint8_t *const expansion[8] = nullptr);
	// eight wave ROMs interleaved into the chip's word order (2 M words)
	static std::vector<int16_t> interleaveWaves(const uint8_t *const waves[8]);

	// power on; warm, also run the firmware until its preset screen is up (2.5 s), as a plugin load
	// finds the unit already on; cold, leave the boot to run in real time (POWER). A blank RAM (a
	// new instance) is first initialized as the factory left it: the diagnostics' 13 Initialize,
	// driven from the panel as a technician would
	void boot(bool warm = true);
	// the RAM is all zeros
	bool ramBlank() const;
	// the diagnostics' Initialize, then a power-off; true when the firmware said Done.
	bool factoryInitialize();
	// a bank of Proteus preset dumps: F0 18 04 dd 01 nn nn, 128 parameters as 7-bit pairs, a
	// checksum, F7 (265 bytes each), one or more
	static bool isUserBank(const uint8_t *d, size_t n);
	// sends a bank of preset dumps into MIDI IN, paced at 31,250 baud as stepSample does, with 100
	// ms after each for the firmware to store it: how the factory loaded its user presets. Run after
	// boot(true), before prepare()
	void loadUserBank(const uint8_t *d, size_t n);
	void prepare(double hostRate);
	// n host samples of the main outputs (left, right) and, where `subs` gives them, sub 1 and 2
	// (left, right each; nullptr: not wanted, and the firmware then sees the jacks empty)
	void process(float *mainL, float *mainR, int n, float *const subs[4] = nullptr);
	// MIDI IN, paced into the USART at 31,250 baud from a fixed queue; a byte past a full queue is
	// dropped
	void midiIn(uint8_t b)
	{
		if (m_midiCount < kMidiQueue)
		{
			m_midi[(m_midiHead + m_midiCount) & (kMidiQueue - 1)] = b;
			++m_midiCount;
		}
	}
	// MIDI OUT from the last process(): each byte with the host sample it left on
	const std::vector<std::pair<int, uint8_t>> &takeMidiOut()
	{
		m_midiOutTaken.clear();
		m_midiOutTaken.swap(m_midiOut);
		return m_midiOutTaken;
	}
	Board &board() { return m_board; }
	const Board &board() const { return m_board; }
	double latencySamples() const;
	// Sleep: once LSI #1 is silent and the outputs have stayed under -120 dB for 100 ms, the DAC
	// channels stop and the outputs are exact zeros; the CPU runs on. setIdleSleep(false) for tools.
	bool asleep() const { return m_asleep; }
	void setIdleSleep(bool on)
	{
		m_idleSleep = on;
		if (!on)
			m_asleep = false;
	}
	// the hiss's seed: per instance by default; tools fix it (PROTEUS_SEED) so renders repeat
	void setSeed(uint32_t s) { m_rng = s ? s : 1; }
	std::vector<uint8_t> saveState();
	bool restore(const std::vector<uint8_t> &state);

private:
	void stepSample();

	Board m_board;
	std::shared_ptr<const DacKernel> m_kernel, m_subKernel;   // MAIN (through the summer), SUB
	std::vector<std::unique_ptr<DacChannel>> m_dac;
	std::vector<float> m_out[kOutputs];
	bool m_wantSubs = false;
	bool m_plug[2] = {false, false};   // a plug in SUB 1, SUB 2
	// a host hands over a whole SysEx file's messages at once and the cable takes 3,125 bytes a
	// second: E-mu's factory user bank alone is 67,840 bytes (256 preset dumps), so the queue holds
	// about four
	static constexpr size_t kMidiQueue = size_t(1) << 18;
	std::vector<uint8_t> m_midi = std::vector<uint8_t>(kMidiQueue);
	size_t m_midiHead = 0, m_midiCount = 0;
	int m_midiPhase = 0;   // samples toward the next byte slot
	double m_hostRate = 48000;
	std::vector<std::pair<int, uint8_t>> m_midiOut, m_midiOutTaken;
	uint32_t m_rng = 0x2545f491u;   // the hiss's generator (setSeed)
	bool m_idleSleep = true, m_asleep = false;
	int m_quiet = 0;   // samples the outputs have stayed under -120 dB
};

} // namespace proteus
