// license:BSD-3-Clause
// copyright-holders:Wilbert Pol
// Ported from MAME 0.266 (tag mame0266) src/devices/machine/z80ctc.h and z80ctc.cpp: a standalone
// Z80 CTC with its daisy-chain interface, for the Lemus Drumulator. See README.md.
/***************************************************************************

    Z80 CTC (Z8430) implementation

****************************************************************************
                            _____   _____
                    D4   1 |*    \_/     | 28  D3
                    D5   2 |             | 27  D2
                    D6   3 |             | 26  D1
                    D7   4 |             | 25  D0
                   GND   5 |             | 24  +5V
                   _RD   6 |             | 23  CLK/TRG0
                ZC/TOO   7 |   Z80-CTC   | 22  CLK/TRG1
                ZC/TO1   8 |             | 21  CLK/TRG2
                ZC/TO2   9 |             | 20  CLK/TRG3
                 _IORQ  10 |             | 19  CS1
                   IEO  11 |             | 18  CS0
                  _INT  12 |             | 17  _RESET
                   IEI  13 |             | 16  _CE
                   _M1  14 |_____________| 15  CLK

***************************************************************************/
#pragma once

#include <cstdint>
#include <functional>

namespace drumulator {

// One CTC with IEI tied high (the only device on the daisy chain). Time is PHI cycles: the CTC's
// CLK is the CPU clock, so clock() takes the T-states the CPU ran.
class Z80CTC {
public:
	Z80CTC();

	// The /RESET pin: every channel stops (waits for a control word and time constant), interrupts
	// clear, ZC/TO go low. The vector is kept.
	void reset();

	// CPU access, channel = CS1:CS0. read() is the channel's down-counter (256 reads as 0).
	uint8_t read(int channel) const;
	void write(int channel, uint8_t data);

	// Advances by PHI cycles. Zero counts, interrupts and ZC/TO edges happen at their own cycle
	// inside the span, in time order (onZcTo may feed another channel's trigger()).
	void clock(int phiCycles);

	// The CLK/TRG input of a channel, as a level; the CTC acts on the edge its control word selects.
	void trigger(int channel, bool level);

	// Daisy chain. /INT is asserted while a channel has an interrupt pending and no channel of
	// higher or equal priority (lower number) is under service.
	bool intAsserted() const { return m_intLine; }
	// The CPU's interrupt acknowledge: returns the vector of the highest-priority pending channel
	// (vector bits 7-3, channel number in bits 2-1) and puts that channel under service.
	uint8_t irqAck();
	// RETI decoded on the bus: the channel under service is done.
	void reti();

	// ZC/TO output level (channels 0-2; channel 3 has no pin).
	bool zcto(int channel) const { return m_ch[channel & 3].zcto != 0; }

	// Optional callbacks: each ZC/TO edge (high at the zero count, low one PHI cycle later), and
	// each change of /INT. Both may be left empty and the outputs polled instead.
	std::function<void(int channel, bool level)> onZcTo;
	std::function<void(bool asserted)> onInt;

	struct ChannelState {
		uint16_t mode;     // last control word, plus 0x100 while waiting for a CLK/TRG start
		uint16_t tconst;   // time constant register, 1..256
		uint16_t down;     // down-counter, 1..256 while counting
		uint16_t prescale; // PHI cycles into the current prescaler period (timer mode)
		uint8_t running;   // a time constant was loaded since the last reset
		uint8_t extclk;    // CLK/TRG level
		uint8_t intState;  // 1 = interrupt pending, 2 = under service
		uint8_t zcto;      // ZC/TO level
		uint8_t zctoLow;   // PHI cycles until ZC/TO falls (0 = not pulsing)
	};
	struct State {
		ChannelState ch[4];
		uint8_t vector;
		uint8_t intLine;
	};
	State state() const;
	void setState(const State &s); // callbacks are not called

private:
	using Channel = ChannelState;

	void zeroCount(int channel);
	bool timerCounting(const Channel &c) const;
	int irqState() const;
	void interruptCheck();
	void setZcto(int channel, bool level);

	Channel m_ch[4];
	uint8_t m_vector = 0;
	bool m_intLine = false;
};

} // namespace drumulator
