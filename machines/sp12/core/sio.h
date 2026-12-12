// The Z80 SIO, by the byte: its registers, the receive FIFO, the transmit buffer, the modem pins and
// the interrupts behave as MAME's z80sio.cpp (BSD-3-Clause, Joakim Larsson Edstrom, Vas Crabb) has
// them; a character takes its frame's time to leave or arrive (start, data, parity, stop bits at the
// channel's bit rate) rather than being shifted bit by bit. Asynchronous mode only: the SP-12 uses
// channel A for MIDI; channel B's SMPTE/sync/cassette framing and the Commodore disk handshake on the
// modem pins are not run as serial data (the pins are readable and writable).
#pragma once

#include <cstddef>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>

namespace sp12 {

class Sio {
public:
	static constexpr int kInt = 0x01, kIeo = 0x02;
	enum { kTransmit = 0, kExternal = 1, kReceive = 2 };

	struct Channel {
		uint8_t wr[8]{};
		uint8_t rr0 = 0, rr1 = 0;
		uint8_t rxFifo[3]{};
		uint8_t rxErr[3]{};
		int rxDepth = 0;
		bool rxFirst = false;
		// transmit: the buffer and the shift register's character in flight
		uint8_t txData = 0;
		bool txFull = false, txShifting = false;
		double txLeft = 0; // CPU clocks until the character in the shift register has gone
		// the external lines (levels as on the pins: true = high)
		bool dcd = true, cts = true, sync = true;
		uint8_t latchedRr0 = 0;
		bool extLatched = false;
		// bit rate: the clock on TxC/RxC in Hz (divided by WR4's clock rate)
		double clockHz = 0;
	};

	// A character the channel transmits, as it leaves the shift register.
	std::function<void(int ch, uint8_t data)> onTransmit;
	// The modem outputs changed (DTR, RTS as levels on the pins: active low, so `true` = high).
	std::function<void(int ch, bool dtrHigh, bool rtsHigh)> onModem;

	Sio() { reset(); }

	void reset()
	{
		for (int i = 0; i < 2; ++i)
			resetChannel(i);
		m_intState.fill(0);
	}

	void setClock(int ch, double hz) { m_ch[size_t(ch)].clockHz = hz; }
	double cpuHz = 3e6;

	uint8_t controlRead(int ch)
	{
		auto &c = m_ch[size_t(ch)];
		const int reg = c.wr[0] & 7;
		c.wr[0] &= ~7;
		switch (reg) {
		case 0:
			return c.extLatched ? uint8_t((c.rr0 & 0x07) | (c.latchedRr0 & 0xf8)) : rr0(ch);
		case 1:
			return c.rr1;
		case 2:
			return ch == 1 ? readVector() : 0;
		default:
			return 0;
		}
	}

	void controlWrite(int ch, uint8_t data)
	{
		auto &c = m_ch[size_t(ch)];
		const int reg = c.wr[0] & 7;
		if (reg != 0)
			c.wr[0] &= ~7;
		switch (reg) {
		case 0:
			wr0(ch, data);
			break;
		case 5: {
			c.wr[5] = data;
			if (!(data & 0x08))
				clearInt(ch, kTransmit);
			modem(ch);
			startTx(ch);
			break;
		}
		case 4:
			c.wr[4] = data;
			modem(ch);
			break;
		default:
			c.wr[reg] = data;
			break;
		}
	}

	uint8_t dataRead(int ch)
	{
		auto &c = m_ch[size_t(ch)];
		const uint8_t d = c.rxFifo[0];
		if (c.rxDepth > 0) {
			if (--c.rxDepth > 0) {
				c.rxFifo[0] = c.rxFifo[1];
				c.rxFifo[1] = c.rxFifo[2];
				c.rxErr[0] = c.rxErr[1];
				c.rxErr[1] = c.rxErr[2];
				c.rr1 = uint8_t((c.rr1 & 0x01) | c.rxErr[0]);
				if ((c.wr[1] & 0x18) == 0x08)
					clearInt(ch, kReceive);
			} else
				clearInt(ch, kReceive);
		}
		return d;
	}

	void dataWrite(int ch, uint8_t data)
	{
		auto &c = m_ch[size_t(ch)];
		c.txData = data;
		c.txFull = true;
		c.rr1 &= ~0x01; // ALL SENT
		clearInt(ch, kTransmit);
		startTx(ch);
	}

	// A character arrives on RxD (its last stop bit has just ended).
	void receive(int ch, uint8_t data)
	{
		auto &c = m_ch[size_t(ch)];
		if (!(c.wr[3] & 0x01))
			return; // receiver off
		const int bits = rxBits(c);
		data &= uint8_t((1 << bits) - 1);
		if (c.rxDepth == 3) {
			c.rxFifo[2] = data;
			c.rxErr[2] = 0x20; // overrun
			c.rr1 |= 0x20;
		} else {
			c.rxFifo[c.rxDepth] = data;
			c.rxErr[c.rxDepth] = 0;
			++c.rxDepth;
		}
		switch (c.wr[1] & 0x18) {
		case 0x08:
			if (c.rxFirst) {
				c.rxFirst = false;
				setInt(ch, kReceive);
			}
			break;
		case 0x10:
		case 0x18:
			setInt(ch, kReceive);
			break;
		default:
			break;
		}
	}
	// The time one character takes on the wire for this channel's settings, in CPU clocks (0: no clock).
	double charClocks(int ch) const
	{
		const auto &c = m_ch[size_t(ch)];
		if (c.clockHz <= 0)
			return 0;
		static const int kMul[4] = {1, 16, 32, 64};
		const double bitRate = c.clockHz / kMul[(c.wr[4] >> 6) & 3];
		const int stopHalves = ((c.wr[4] >> 2) & 3) == 1 ? 2 : ((c.wr[4] >> 2) & 3) == 2 ? 3 : 4;
		const double bits = 1 + txBits(c) + ((c.wr[4] & 1) ? 1 : 0) + stopHalves / 2.0;
		return bits / bitRate * cpuHz;
	}

	// The external lines, as levels on the pins.
	void setDcd(int ch, bool high) { setExt(ch, &Channel::dcd, high); }
	void setCts(int ch, bool high) { setExt(ch, &Channel::cts, high); }
	void setSync(int ch, bool high) { setExt(ch, &Channel::sync, high); }

	// True when a character finished (the state, the interrupts with it, may have changed).
	bool tick(int clocks)
	{
		bool changed = false;
		for (int ch = 0; ch < 2; ++ch) {
			auto &c = m_ch[size_t(ch)];
			if (!c.txShifting)
				continue;
			c.txLeft -= clocks;
			if (c.txLeft <= 0) {
				c.txShifting = false;
				if (onTransmit)
					onTransmit(ch, m_shift[size_t(ch)]);
				if (!c.txFull)
					c.rr1 |= 0x01;
				startTx(ch);
				changed = true;
			}
		}
		return changed;
	}

	// The daisy chain, priority A RX, A TX, A EXT, B RX, B TX, B EXT (MAME's z80sio).
	int irqState() const
	{
		int state = 0;
		for (int p : kPrio) {
			if (m_intState[size_t(p)] & kIeo)
				return state | kIeo;
			state |= m_intState[size_t(p)];
		}
		return state;
	}
	int irqAck()
	{
		for (int p : kPrio)
			if (m_intState[size_t(p)] & kInt) {
				m_intState[size_t(p)] |= kIeo;
				return readVector();
			}
		return m_ch[1].wr[2];
	}
	void reti()
	{
		for (int p : kPrio)
			if (m_intState[size_t(p)] & kIeo) {
				m_intState[size_t(p)] &= ~kIeo;
				return;
			}
	}

	Channel &channel(int ch) { return m_ch[size_t(ch)]; }
	const Channel &channel(int ch) const { return m_ch[size_t(ch)]; }
	std::array<int, 6> &intState() { return m_intState; }
	std::array<uint8_t, 2> &shift() { return m_shift; }
	bool dtrHigh(int ch) const { return !(m_ch[size_t(ch)].wr[5] & 0x80); }
	bool rtsHigh(int ch) const { return !(m_ch[size_t(ch)].wr[5] & 0x02); }

private:
	static constexpr int kPrio[6] = {0 + kReceive, 0 + kTransmit, 0 + kExternal, 3 + kReceive, 3 + kTransmit, 3 + kExternal};

	static int rxBits(const Channel &c)
	{
		static const int k[4] = {5, 7, 6, 8};
		return k[(c.wr[3] >> 6) & 3];
	}
	static int txBits(const Channel &c)
	{
		static const int k[4] = {5, 7, 6, 8};
		return k[(c.wr[5] >> 5) & 3];
	}

	uint8_t rr0(int ch) const
	{
		const auto &c = m_ch[size_t(ch)];
		uint8_t v = 0;
		if (c.rxDepth > 0)
			v |= 0x01;
		if (ch == 0 && anyInt())
			v |= 0x02;
		if (!c.txFull)
			v |= 0x04;
		// DCD, CTS and SYNC/HUNT read as the inverse of the (active low) pins
		if (!c.dcd)
			v |= 0x08;
		if (!c.sync)
			v |= 0x10;
		if (!c.cts)
			v |= 0x20;
		return v;
	}
	bool anyInt() const
	{
		for (int s : m_intState)
			if (s & kInt)
				return true;
		return false;
	}

	void wr0(int ch, uint8_t data)
	{
		auto &c = m_ch[size_t(ch)];
		c.wr[0] = data;
		switch (data & 0x38) {
		case 0x10: // reset ext/status interrupts
			c.extLatched = false;
			clearInt(ch, kExternal);
			break;
		case 0x18: // channel reset
			resetChannel(ch);
			break;
		case 0x20: // enable interrupt on next RX character
			c.rxFirst = true;
			break;
		case 0x28: // reset TX interrupt pending
			clearInt(ch, kTransmit);
			break;
		case 0x30: // error reset
			c.rr1 &= ~0xf0;
			break;
		case 0x38: // return from interrupt (channel A)
			if (ch == 0)
				reti();
			break;
		default:
			break;
		}
	}

	void resetChannel(int ch)
	{
		auto &c = m_ch[size_t(ch)];
		const double hz = c.clockHz;
		const bool dcd = c.dcd, cts = c.cts, sync = c.sync;
		c = Channel{};
		c.clockHz = hz;
		c.dcd = dcd;
		c.cts = cts;
		c.sync = sync;
		c.rr1 = 0x01;
		for (int t = 0; t < 3; ++t)
			m_intState[size_t(ch * 3 + t)] = 0;
		modem(ch);
	}

	void modem(int ch)
	{
		if (onModem)
			onModem(ch, dtrHigh(ch), rtsHigh(ch));
	}

	void startTx(int ch)
	{
		auto &c = m_ch[size_t(ch)];
		if (c.txShifting || !c.txFull || !(c.wr[5] & 0x08))
			return;
		if ((c.wr[3] & 0x20) && c.cts) // auto enables: wait for /CTS low
			return;
		m_shift[size_t(ch)] = c.txData;
		c.txFull = false;
		c.txShifting = true;
		c.txLeft = charClocks(ch);
		if (c.txLeft <= 0)
			c.txLeft = 1;
		if (c.wr[1] & 0x02)
			setInt(ch, kTransmit);
	}

	void setExt(int ch, bool Channel::*line, bool high)
	{
		auto &c = m_ch[size_t(ch)];
		if (c.*line == high)
			return;
		c.*line = high;
		if (c.wr[1] & 0x01) {
			if (!c.extLatched) {
				c.latchedRr0 = rr0(ch);
				c.extLatched = true;
			}
			setInt(ch, kExternal);
		}
	}

	void setInt(int ch, int type) { m_intState[size_t(ch * 3 + type)] |= kInt; }
	void clearInt(int ch, int type) { m_intState[size_t(ch * 3 + type)] &= ~kInt; }

	uint8_t readVector() const
	{
		uint8_t vec = m_ch[1].wr[2];
		if (!(m_ch[1].wr[1] & 0x04))
			return vec;
		vec &= 0xf1;
		for (int p : kPrio) {
			if (!(m_intState[size_t(p)] & kInt))
				continue;
			switch (p) {
			case 0 + kTransmit: return vec | 0x08;
			case 0 + kExternal: return vec | 0x0a;
			case 0 + kReceive: return vec | ((m_ch[0].rr1 & 0x20) && (m_ch[0].wr[1] & 0x18) >= 0x10 ? 0x0e : 0x0c);
			case 3 + kTransmit: return vec | 0x00;
			case 3 + kExternal: return vec | 0x02;
			case 3 + kReceive: return vec | ((m_ch[1].rr1 & 0x20) && (m_ch[1].wr[1] & 0x18) >= 0x10 ? 0x06 : 0x04);
			default: break;
			}
		}
		return vec | 0x06;
	}

	std::array<Channel, 2> m_ch{};
	std::array<int, 6> m_intState{};
	std::array<uint8_t, 2> m_shift{};
};

} // namespace sp12
