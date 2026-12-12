// The MC68901 multi-function peripheral (IC21) as the Proteus wires it, written from Motorola's
// data sheet: the eight-bit GPIP port with its edge detectors, the 16-channel interrupt controller
// (enable, pending, mask, in service; automatic or software end of interrupt), the four timers
// (delay, event count and pulse-width modes) and the USART in asynchronous x16 mode for MIDI.
//
// Time is the CPU's: the board advances the MFP to a CPU cycle; the timers count the 2.5 MHz
// clock on XTAL1 (+C2.5M, SCH 5), one tick per 4 CPU cycles. The USART's 500 kHz clock (x16)
// gives 31,250 baud: a ten-bit frame is 3,200 CPU cycles.
#pragma once

#include "stateio.h"

#include <cstdint>
#include <functional>

namespace proteus {

class Mfp {
public:
	static constexpr int kCpuPerTick = 4;      // 10 MHz CPU, 2.5 MHz timer clock
	static constexpr int kFrameCycles = 3200;  // 10 bits at 31,250 baud, in CPU cycles

	void reset();
	// run the timers and the USART up to CPU cycle `cycle` (never backwards)
	void advanceTo(int64_t cycle);
	// CPU cycles from `now` until the next thing the MFP does on its own (a timer's time-out, the
	// transmitter's frame ending); a large number when nothing is due
	int64_t nextEvent(int64_t now) const;

	// the registers, 0-23 (RS1-RS5), at the CPU's cycle `now`
	uint8_t read(int reg, int64_t now);
	void write(int reg, uint8_t v, int64_t now);

	// the GPIP pins' input levels (bit n = I/On); edges interrupt as AER says
	void setInputs(uint8_t levels, int64_t now);
	uint8_t inputs() const { return m_in; }
	// TBI: timer B's input (pulse-width or event mode)
	void setTbi(bool high, int64_t now);

	// the IRQ output (active) and the CPU's interrupt acknowledge: the vector, or -1 if nothing is
	// pending (a spurious acknowledge)
	bool irq() const { return m_irq; }
	int acknowledge();

	// the USART: a byte arriving on SI (complete); false if the receiver wasn't enabled
	void receive(uint8_t b, int64_t now);
	bool rxFull() const { return (m_rsr & 0x80) != 0; }
	std::function<void(uint8_t)> onTransmit;

	// output latches for the tools
	uint8_t gpdr() const { return m_gpdr; }
	uint8_t ddr() const { return m_ddr; }
	uint8_t aer() const { return m_aer; }

	void serialize(StateIo &io);

private:
	struct Timer {
		uint8_t ctrl = 0;     // mode: 0 stop, 1-7 delay, 8 event, 9-15 pulse width
		uint8_t data = 0;     // the data register (reload value; 0 = 256)
		uint8_t counter = 0;  // the main counter
		int32_t prescale = 0; // ticks counted toward the next decrement
		bool out = false;     // TxO
	};
	void tickTimer(int t, int64_t ticks);
	void timeout(int t);
	void decrement(int t);
	void setPending(int channel);
	void updateIrq();
	int prescaler(int t) const;
	bool timerRunsNow(int t) const;
	void gpioEdge(uint8_t before, uint8_t after);
	uint8_t effectiveInputs() const;

	int64_t m_now = 0;       // CPU cycle the state is at
	int32_t m_tickPhase = 0; // CPU cycles toward the next timer tick
	uint8_t m_gpdr = 0, m_aer = 0, m_ddr = 0;
	uint8_t m_ier[2] = {}, m_ipr[2] = {}, m_isr[2] = {}, m_imr[2] = {}; // [0] = A (15-8), [1] = B (7-0)
	uint8_t m_vr = 0;
	Timer m_t[4];
	uint8_t m_in = 0xff;     // the pins' levels
	bool m_tai = false, m_tbi = false;
	uint8_t m_scr = 0, m_ucr = 0, m_rsr = 0, m_tsr = 0, m_rxData = 0, m_txData = 0;
	bool m_txBusy = false, m_txLoaded = false;
	int64_t m_txEnd = 0;     // CPU cycle the frame in the shift register ends
	bool m_irq = false;
};

} // namespace proteus
