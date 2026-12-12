// The Z80 CTC (counter/timer circuit), stepped in CPU clocks. The registers, modes and the daisy
// chain behave as MAME's z80ctc.cpp (BSD-3-Clause, Wilbert Pol) has them; MAME's timers
// become a prescaler and down counter counted clock by clock.
#pragma once

#include <cstddef>
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>

namespace sp12 {

class Ctc {
public:
	// The daisy-chain state bits, as MAME's z80daisy.h.
	static constexpr int kInt = 0x01, kIeo = 0x02;

	// ZC/TO of channel ch pulsed (high for one clock): the board wires it on.
	std::function<void(int ch)> onZeroCount;

	void reset()
	{
		for (auto &c : m_ch) {
			c.mode = kReset;
			c.tconst = 0x100;
			c.down = 0;
			c.running = false;
			c.presc = 0;
			c.intState = 0;
		}
	}

	uint8_t read(int ch) const { return uint8_t(m_ch[size_t(ch & 3)].down); }

	void write(int ch, uint8_t data)
	{
		auto &c = m_ch[size_t(ch & 3)];
		if (c.mode & kConstant) {
			c.tconst = data ? data : 0x100;
			c.mode &= ~(kConstant | kReset);
			c.down = c.tconst;
			c.presc = 0;
			if ((c.mode & kCounter) || !(c.mode & kTriggerClock)) {
				c.running = true;
				c.mode &= ~kWaiting;
			} else {
				c.running = false;
				c.mode |= kWaiting;
			}
			return;
		}
		if (!(data & kControl)) {
			if (ch == 0)
				m_vector = data & 0xf8;
			return;
		}
		if ((data & kReset))
			c.running = false;
		c.mode = data;
		if (!(data & kInterrupt) && (c.intState & kInt))
			c.intState &= ~kInt;
	}

	// The level on CLK/TRG ch.
	void trigger(int ch, bool level)
	{
		auto &c = m_ch[size_t(ch & 3)];
		if (level == c.extclk)
			return;
		c.extclk = level;
		const bool active = (c.mode & kRising) ? level : !level;
		if (!active || (c.mode & (kReset | kConstant)))
			return;
		if ((c.mode & kWaiting) && !(c.mode & kCounter)) {
			c.running = true;
			c.presc = 0;
		}
		c.mode &= ~kWaiting;
		if (c.mode & kCounter) {
			if (--c.down == 0)
				zero(ch);
		}
	}

	// `clocks` CPU clocks pass: from one zero count to the next, every running timer stepped to it
	// before that zero's effects (a ZC/TO that starts another channel's timer), so that a timer
	// started by a trigger counts from that clock only.
	void tick(int clocks)
	{
		while (clocks > 0) {
			int step = clocks;
			for (const auto &c : m_ch)
				if (c.running && !(c.mode & kCounter))
					step = std::min(step, toZero(c));
			std::array<bool, 4> hit{};
			for (size_t ch = 0; ch < 4; ++ch) {
				auto &c = m_ch[ch];
				if (!c.running || (c.mode & kCounter))
					continue;
				const int p = (c.mode & kPrescale256) ? 256 : 16;
				c.presc += step;
				while (c.presc >= p) {
					c.presc -= p;
					if (--c.down == 0) {
						hit[ch] = true;
						c.down = c.tconst; // zero() reloads it too
					}
				}
			}
			for (int ch = 0; ch < 4; ++ch)
				if (hit[size_t(ch)])
					zero(ch);
			clocks -= step;
		}
	}

	// The CPU clocks until any timer reaches zero (a bound, for stepping): large if none runs.
	int clocksToNextZero() const
	{
		int best = 1 << 30;
		for (const auto &c : m_ch)
			if (c.running && !(c.mode & kCounter))
				best = std::min(best, toZero(c));
		return best;
	}

	// The daisy chain (MAME's z80daisy_irq_state, _ack, _reti).
	int irqState() const
	{
		int state = 0;
		for (const auto &c : m_ch) {
			if (c.intState & kIeo)
				return state | kIeo;
			state |= c.intState;
		}
		return state;
	}
	int irqAck()
	{
		for (int ch = 0; ch < 4; ++ch)
			if (m_ch[size_t(ch)].intState & kInt) {
				m_ch[size_t(ch)].intState = kIeo;
				return m_vector + ch * 2;
			}
		return m_vector;
	}
	void reti()
	{
		for (auto &c : m_ch)
			if (c.intState & kIeo) {
				c.intState &= ~kIeo;
				return;
			}
	}

	// Saved with the machine.
	struct Channel {
		int mode = kReset, tconst = 0x100, down = 0, presc = 0, intState = 0;
		bool running = false, extclk = false;
	};
	std::array<Channel, 4> &channels() { return m_ch; }
	const std::array<Channel, 4> &channels() const { return m_ch; }
	uint8_t &vector() { return m_vector; }

private:
	static constexpr int kInterrupt = 0x80, kCounter = 0x40, kPrescale256 = 0x20, kRising = 0x10,
	                     kTriggerClock = 0x08, kConstant = 0x04, kReset = 0x02, kControl = 0x01,
	                     kWaiting = 0x100;

	static int toZero(const Channel &c)
	{
		const int p = (c.mode & kPrescale256) ? 256 : 16;
		return (c.down - 1) * p + (p - c.presc);
	}

	void zero(int ch)
	{
		auto &c = m_ch[size_t(ch)];
		// Zilog's Z80 peripherals hold a channel's interrupt-pending latch reset while its
		// under-service latch is set (MAME's z80ctc latches it anyway); found on the Drumulator's
		// OS, whose MIDI handler depends on it
		if ((c.mode & kInterrupt) && !(c.intState & kIeo))
			c.intState |= kInt;
		c.down = c.tconst;
		if (onZeroCount)
			onZeroCount(ch);
	}

	std::array<Channel, 4> m_ch{};
	uint8_t m_vector = 0;
};

} // namespace sp12
