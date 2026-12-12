// The Vortex's main board, its digital side (022-09904 Rev 0, schematics of 10/7/93, sheets 1-3):
// the ADSP-2105 with its 27C512 and audio DRAM, the panel's latches and multiplexers, the 93C66, the
// TLC549 pedal A/D, and the CS4216's serial port. No JUCE.
//
// The DSP's PMS, DMS and BMS are not connected: memory is decoded from A10-A12, RD/ and WR/ alone
// (sheet 2, U7 74AC139 x 2), for data and program memory alike.
//   reads   A12 low          the EPROM (CE = A12, OE = RD/), its byte on D8-D15 (data bits 0-7)
//           A12 high A11 low the DRAM at the address latch
//           A12 high A11 high the input multiplexers U3/U4/U29, SEL = A10 (REG_RD/)
//   writes  A12 high: A11 A10 = 00 the DRAM address latch U12/U13 (ADDR_WR/), 01 the DRAM
//           (DRAM_WR/), 10 the display latches U23/U24 (REG_WR0/), 11 the addressable latch U2
//           (REG_WR1/: output A9-A7 takes A6)
// The EPROM's address: A15 = U2 Q6 (shared with the 93C66's CS), A14 = U2 Q2, A13 = DSP A13,
// A12 = U2 Q1, A11-A0 = DSP A11-A0.
#pragma once

#include "adsp2105.h"

#include <array>
#include <cstdint>
#include <vector>

namespace vortex {

constexpr double kSampleRate = 31250.0;       // the codec: 8 MHz resonator / 256
constexpr int kCyclesPerFrame = 320;          // the DSP at 10 MHz (Y1), 64 SCLKs of 5 cycles
constexpr int kCyclesPerWord = 80;            // one 16-bit SPORT word
constexpr size_t kRomSize = 0x10000;          // 27C512
constexpr size_t kDramWords = 0x10000;        // four 4464s (64K x 4): 2.1 s at 31.25 kHz
constexpr int kEepromWords = 256;             // 93C66, 256 x 16 (PE high, PRE low)

// The CS4216's serial side in SM3 master, 64 bits per frame, alternate SSYNC (SFS1 high): SSYNC
// high for Word A (left audio, control/status A), low for Word B (right audio, control/status B).
struct Cs4216Port {
	// from the DSP, as last latched
	uint16_t dacL = 0, dacR = 0, ctrlA = 0, ctrlB = 0;
	// status
	bool inReset = true;
	int calibrate = 0; // frames of calibration left (ADC data zero, ADV low)
	bool clipL = false, clipR = false;
	int gainL() const { return (ctrlA >> 4) & 15; }   // LG3-0: +1.5 dB a step
	int gainR() const { return ctrlA & 15; }          // RG3-0
	int attenL() const { return (ctrlB >> 9) & 31; }  // LA4-0: -1.5 dB a step
	int attenR() const { return (ctrlB >> 4) & 31; }  // RA4-0
	bool mute() const { return (ctrlA & 0x0400) != 0; }
	bool do1() const { return (ctrlB & 8) != 0; }     // the OVL LED
	bool do2() const { return (ctrlB & 4) != 0; }     // looped back to DI2
	uint16_t statusA() const;
	uint16_t statusB() const;
};

class Board : private Adsp2105::Bus {
public:
	// Front panel and rear jacks: the inputs of the multiplexers, as they read when closed.
	enum Switch {
		kStore, kClear, kPedalButton, kPresetReg, kAB,   // front panel
		kFootTap, kFootAB, kFootBypass, kFootStep,       // J3 tip/ring, J2 tip/ring
		kSwitchCount
	};
	enum Knob { kProgram, kParameter, kValue, kKnobCount }; // S1, S6, S3: 16 detents

	static bool checkRom(const std::vector<uint8_t> &rom);

	explicit Board(std::vector<uint8_t> rom);
	Board(const Board &) = delete;
	Board &operator=(const Board &) = delete;

	// Power on: RESET/ low then high: the DSP boots page 0, U2 cleared (the codec held in reset).
	void powerOn();
	// One codec frame (31.25 kHz): the ADC's words for this frame in, the DAC's out (16-bit codes,
	// as the codec's converters see them; zero while it is in reset or calibrating).
	void runFrame(int16_t adcL, int16_t adcR, int16_t &dacL, int16_t &dacR);
	void runSilent(int frames);

	// panel
	void setSwitch(Switch s, bool closed) { m_switch[size_t(s)] = closed; }
	bool switchClosed(Switch s) const { return m_switch[size_t(s)]; }
	void setKnob(Knob k, int detent) { m_knob[size_t(k)] = detent & 15; }
	int knob(Knob k) const { return m_knob[size_t(k)]; }
	// The expression pedal at J4: plugged or not, its wiper as a share of the ring's supply.
	void setPedal(bool present, double position);

	// outputs
	uint16_t displayLatch() const { return m_display; } // U24 (bits 0-7) and U23 (8-15)
	// Lit time per segment (a-g, dp) per digit (0 = MSD, 1 = LSD), and per lamp, since the last
	// call: 0-1, the share of the frames run. The MSD's dp is not fitted; the LSD's is the edit dot.
	enum Lamp {
		kLampA,        // display board D3: LSD common, cathode on A/B_DISP (U23 Q3)
		kLampB,        // D2: MSD common, A/B_DISP
		kLampValue,    // D1: MSD common, cathode on the dp line
		kLampRegister, // LED1 red, PRESET/ (U23 Q8) low
		kLampPedal,    // LED2 green, PEDAL (U23 Q7) high
		kLampLevel,    // LED4 green "LVL", PRES (U23 Q6) high through R42 470 R, C83 10u across it
		kLampOverload, // LED3 red "OVL": the codec's DO1 through two 74HCU04s, lit when DO1 is low
		kLampCount
	};
	void takeLit(float segments[2][8], float lamps[kLampCount]);
	uint64_t framesSinceLit() const { return uint64_t(m_litFrames); }
	bool relay() const { return (m_u2 & 1) != 0; } // RY1, the A/B relay output at J1
	const Cs4216Port &codec() const { return m_codec; }

	Adsp2105 &cpu() { return m_cpu; }
	const std::array<uint16_t, kEepromWords> &eeprom() const { return m_ee.mem; }
	void setEeprom(const std::array<uint16_t, kEepromWords> &m) { m_ee.mem = m; }
	uint16_t dram(uint32_t a) const { return m_dram[a & 0xffff]; }
	uint8_t u2() const { return m_u2; }
	uint64_t frames() const { return m_frames; }

	// The whole board (core/board.cpp says what), for sessions. The second form appends nothing new
	// once `into` has the room: the audio thread can take it.
	std::vector<uint8_t> saveState() const;
	void saveState(std::vector<uint8_t> &into) const;
	bool loadState(const std::vector<uint8_t> &s);

private:
	uint16_t dmRead(uint32_t addr) override;
	void dmWrite(uint32_t addr, uint16_t data) override;
	uint32_t pmRead(uint32_t addr) override;
	void pmWrite(uint32_t addr, uint32_t data) override;
	uint8_t bootRead(uint32_t addr) override;

	uint16_t busRead(uint32_t addr);
	void busWrite(uint32_t addr, uint16_t data);
	uint8_t eprom(uint32_t addr) const;
	uint16_t muxRead(bool sel) const;
	void latchWrite(int n, bool v);
	bool serialData() const; // the DO line shared by the 93C66 and the TLC549 (R16 pull-up)
	void accumulateLit();
	void litFor(uint16_t latch, float share);
	void displayWrite(uint16_t data);

	std::vector<uint8_t> m_rom;
	Adsp2105 m_cpu;
	std::vector<uint16_t> m_dram;
	uint16_t m_dramAddr = 0;
	uint16_t m_display = 0xffff;
	uint8_t m_u2 = 0; // 74HC259: Q0 relay, Q1 EPROM A12, Q2 EPROM A14, Q3 EEPDI, Q4 EEPCLK,
	                  // Q5 ADCCS/, Q6 EEPCS/EPROM A15 and the TLC549's clock, Q7 CODEC RST/
	std::array<bool, kSwitchCount> m_switch{};
	std::array<int, kKnobCount> m_knob{};
	bool m_pedalPresent = false;
	uint8_t m_pedalCode = 0;

	struct Eeprom93c66 {
		std::array<uint16_t, kEepromWords> mem{};
		bool cs = false, clk = false, writeEnabled = false;
		int bits = 0;          // instruction bits shifted in since the start bit
		uint32_t shift = 0;
		int phase = 0;         // 0 idle, 1 instruction, 2 data out, 3 data in
		uint16_t out = 0;
		int outBits = 0;
		bool doLevel = true, driving = false;
		int busyFrames = 0;    // a write's programming time, in frames
		uint8_t addr = 0;
		int op = 0;
		void clock(bool di);
		void select(bool on);
	} m_ee;

	struct Tlc549 {
		bool cs = true, clk = false;
		uint8_t sample = 0, shift = 0;
		int bit = 0;
		bool doLevel() const { return (shift & 0x80) != 0; }
	} m_adc;

	Cs4216Port m_codec;
	uint16_t m_txWord[4]{};
	uint64_t m_frames = 0;
	uint64_t m_cycleBase = 0;
	uint64_t m_dispAt = 0; // cycles into this frame the display latch last changed

	float m_lit[2][8]{}, m_lamp[kLampCount]{};
	double m_litFrames = 0;
	// the counts at the last scan cycle's start, and the frames run to it (0: none since takeLit)
	float m_cutLit[2][8]{}, m_cutLamp[kLampCount]{};
	double m_cutFrames = 0;
	double m_lastCut = 0, m_scanFrames = 0; // where the last cycle started (frames, as m_litFrames), and its length
};

} // namespace vortex
