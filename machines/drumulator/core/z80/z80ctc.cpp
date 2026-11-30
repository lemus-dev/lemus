// license:BSD-3-Clause
// copyright-holders:Wilbert Pol
// Ported from MAME 0.266 (tag mame0266) src/devices/machine/z80ctc.cpp: standalone, namespace
// drumulator. MAME's emu_timer periods are replaced by a prescaler and down-counter clocked by PHI
// cycles; what else changed is listed in README.md.
/***************************************************************************

    Z80 CTC (Z8430) implementation

    based on original version (c) 1997, Tatsuyuki Satoh

***************************************************************************/

#include "z80ctc.h"

#include <algorithm>

namespace drumulator {

//**************************************************************************
//  CONSTANTS
//**************************************************************************

namespace {

// these are the bits of the incoming commands to the CTC
constexpr uint16_t INTERRUPT         = 0x80;
constexpr uint16_t INTERRUPT_ON      = 0x80;
constexpr uint16_t INTERRUPT_OFF     = 0x00;

constexpr uint16_t MODE              = 0x40;
constexpr uint16_t MODE_TIMER        = 0x00;
constexpr uint16_t MODE_COUNTER      = 0x40;

constexpr uint16_t PRESCALER         = 0x20;
//constexpr uint16_t PRESCALER_256     = 0x20;
constexpr uint16_t PRESCALER_16      = 0x00;

constexpr uint16_t EDGE              = 0x10;
constexpr uint16_t EDGE_FALLING      = 0x00;
constexpr uint16_t EDGE_RISING       = 0x10;

constexpr uint16_t TRIGGER           = 0x08;
constexpr uint16_t TRIGGER_AUTO      = 0x00;
//constexpr uint16_t TRIGGER_CLOCK     = 0x08;

constexpr uint16_t CONSTANT          = 0x04;
constexpr uint16_t CONSTANT_LOAD     = 0x04;
//constexpr uint16_t CONSTANT_NONE     = 0x00;

constexpr uint16_t RESET             = 0x02;
//constexpr uint16_t RESET_CONTINUE    = 0x00;
constexpr uint16_t RESET_ACTIVE      = 0x02;

constexpr uint16_t CONTROL           = 0x01;
constexpr uint16_t CONTROL_VECTOR    = 0x00;
constexpr uint16_t CONTROL_WORD      = 0x01;

// these extra bits help us keep things accurate
constexpr uint16_t WAITING_FOR_TRIG  = 0x100;

// from MAME 0.266 src/devices/machine/z80daisy.h (BSD-3-Clause, Juergen Buchmueller)
constexpr uint8_t Z80_DAISY_INT = 0x01; // interrupt request mask
constexpr uint8_t Z80_DAISY_IEO = 0x02; // interrupt disable mask (IEO)

int prescaler(uint16_t mode)
{
	return (mode & PRESCALER) == PRESCALER_16 ? 16 : 256;
}

} // namespace


//**************************************************************************
//  LIVE DEVICE
//**************************************************************************

Z80CTC::Z80CTC()
{
	for (Channel &c : m_ch)
		c = Channel{};
	reset();
}


//-------------------------------------------------
//  reset - the /RESET pin (MAME: each channel's
//  device_reset, then device_reset_after_children)
//-------------------------------------------------

void Z80CTC::reset()
{
	for (int ch = 0; ch < 4; ch++)
	{
		Channel &c = m_ch[ch];
		c.mode = RESET_ACTIVE;
		c.tconst = 0x100;
		c.running = 0;
		c.prescale = 0;
		c.intState = 0;
		c.zctoLow = 0;
		if (c.zcto)
			setZcto(ch, false);
	}

	// check for interrupts
	interruptCheck();
}


//**************************************************************************
//  DAISY CHAIN INTERFACE
//**************************************************************************

//-------------------------------------------------
//  irqState - return the overall IRQ state for
//  this device (MAME: z80daisy_irq_state)
//-------------------------------------------------

int Z80CTC::irqState() const
{
	// loop over all channels
	int state = 0;
	for (int ch = 0; ch < 4; ch++)
	{
		// if we're servicing a request, don't indicate more interrupts
		if (m_ch[ch].intState & Z80_DAISY_IEO)
		{
			state |= Z80_DAISY_IEO;
			break;
		}
		state |= m_ch[ch].intState;
	}

	return state;
}


//-------------------------------------------------
//  irqAck - acknowledge an IRQ and return the
//  appropriate vector (MAME: z80daisy_irq_ack)
//-------------------------------------------------

uint8_t Z80CTC::irqAck()
{
	// loop over all channels
	for (int ch = 0; ch < 4; ch++)
	{
		Channel &channel = m_ch[ch];

		// find the first channel with an interrupt requested
		if (channel.intState & Z80_DAISY_INT)
		{
			// clear interrupt, switch to the IEO state, and update the IRQs
			channel.intState = Z80_DAISY_IEO;
			interruptCheck();
			return uint8_t(m_vector + ch * 2);
		}
	}

	// no interrupt to acknowledge
	return m_vector;
}


//-------------------------------------------------
//  reti - clear the interrupt pending state to
//  allow other interrupts through (MAME:
//  z80daisy_irq_reti)
//-------------------------------------------------

void Z80CTC::reti()
{
	// loop over all channels
	for (int ch = 0; ch < 4; ch++)
	{
		Channel &channel = m_ch[ch];

		// find the first channel with an IEO pending
		if (channel.intState & Z80_DAISY_IEO)
		{
			// clear the IEO state and update the IRQs
			channel.intState &= ~Z80_DAISY_IEO;
			interruptCheck();
			return;
		}
	}
}


//**************************************************************************
//  INTERNAL STATE MANAGEMENT
//**************************************************************************

//-------------------------------------------------
//  interruptCheck - look for pending interrupts
//  and update the line
//-------------------------------------------------

void Z80CTC::interruptCheck()
{
	const bool state = (irqState() & Z80_DAISY_INT) != 0;
	if (state != m_intLine)
	{
		m_intLine = state;
		if (onInt)
			onInt(state);
	}
}

void Z80CTC::setZcto(int channel, bool level)
{
	m_ch[channel].zcto = level ? 1 : 0;
	if (onZcTo)
		onZcTo(channel, level);
}


//*************************************************************************
//  CTC CHANNELS
//**************************************************************************

// The prescaler and down-counter run: timer mode, a time constant loaded and not reset, and not
// waiting for its CLK/TRG start (MAME: the channel's emu_timer is enabled).
bool Z80CTC::timerCounting(const Channel &c) const
{
	return c.running && (c.mode & MODE) == MODE_TIMER && !(c.mode & WAITING_FOR_TRIG);
}


//-------------------------------------------------
//  read - read the channel's state
//-------------------------------------------------

uint8_t Z80CTC::read(int channel) const
{
	// the down-counter as it stands; a stopped channel keeps its last count
	return uint8_t(m_ch[channel & 3].down);
}


//-------------------------------------------------
//  write - handle writes to a channel
//-------------------------------------------------

void Z80CTC::write(int channel, uint8_t data)
{
	const int index = channel & 3;
	Channel &c = m_ch[index];

	// if we're waiting for a time constant, this is it
	if ((c.mode & CONSTANT) == CONSTANT_LOAD)
	{
		// set the time constant (0 -> 0x100)
		c.tconst = data ? data : 0x100;

		// clear the internal mode -- we're no longer waiting
		c.mode &= ~CONSTANT;

		// A channel already counting finishes its count: the new constant goes into the
		// down-counter at the next zero count (Zilog's manual). MAME restarts the count here.
		if (!c.running)
		{
			// also clear the reset, since the constant gets it going again
			c.mode &= ~RESET;
			c.running = 1;

			// load the down counter; the prescaler starts from the beginning
			c.down = c.tconst;
			c.prescale = 0;

			// a timer triggered by CLK/TRG waits for the appropriate edge
			if ((c.mode & MODE) == MODE_TIMER && (c.mode & TRIGGER) != TRIGGER_AUTO)
				c.mode |= WAITING_FOR_TRIG;
		}
	}

	// if we're writing the interrupt vector, handle it specially
#if 0   /* Tatsuyuki Satoh changes */
	// The 'Z80family handbook' wrote,
	// interrupt vector is able to set for even channel (0 or 2)
	else if ((data & CONTROL) == CONTROL_VECTOR && (index & 1) == 0)
#else
	else if ((data & CONTROL) == CONTROL_VECTOR && index == 0)
#endif
	{
		m_vector = data & 0xf8;
	}

	// this must be a control word
	else if ((data & CONTROL) == CONTROL_WORD)
	{
		// if we're being reset, stop counting; the down-counter keeps the present count
		if ((data & RESET) == RESET_ACTIVE)
		{
			c.running = 0;
			c.prescale = 0;
			// note that we don't clear the interrupt state here!

			// set the new mode
			c.mode = data;
		}
		else
		{
			// set the new mode; a channel waiting for its CLK/TRG start keeps waiting
			c.mode = data | (c.mode & WAITING_FOR_TRIG);

			// a new prescaler takes over the running prescaler count
			c.prescale = uint16_t(c.prescale % prescaler(c.mode));
		}

		// clearing this bit resets the interrupt state regardless of M1 activity (or lack thereof)
		if ((data & INTERRUPT) == INTERRUPT_OFF && (c.intState & Z80_DAISY_INT))
		{
			c.intState &= ~Z80_DAISY_INT;
			interruptCheck();
		}
	}
}


//-------------------------------------------------
//  trigger - clock this channel and handle any
//  side-effects
//-------------------------------------------------

void Z80CTC::trigger(int channel, bool state)
{
	const int index = channel & 3;
	Channel &c = m_ch[index];

	// see if the trigger value has changed
	if (state != (c.extclk != 0))
	{
		c.extclk = state ? 1 : 0;

		// see if this is the active edge of the trigger
		if (((c.mode & EDGE) == EDGE_RISING && state) || ((c.mode & EDGE) == EDGE_FALLING && !state))
		{
			// if we're waiting for a trigger, start the timer: the prescaler starts now
			if ((c.mode & WAITING_FOR_TRIG) && (c.mode & MODE) == MODE_TIMER)
				c.prescale = 0;

			// we're no longer waiting
			c.mode &= ~WAITING_FOR_TRIG;

			// if we're clocking externally, decrement the count
			if ((c.mode & MODE) == MODE_COUNTER && c.running)
			{
				// if we hit zero, do the same thing as for a timer interrupt
				if (--c.down == 0)
					zeroCount(index);
			}
		}
	}
}


//-------------------------------------------------
//  zeroCount - the down-counter reached zero
//  (MAME: timer_callback)
//-------------------------------------------------

void Z80CTC::zeroCount(int index)
{
	Channel &c = m_ch[index];

	// reset the down counter
	c.down = c.tconst;

	// down counter has reached zero - see if we should interrupt
	// Not while the channel's own interrupt is under service: Zilog's Z80 peripherals hold the
	// interrupt-pending latch reset while the under-service latch is set (Z80 family user manual,
	// "Interrupt Pending (IP) latch" / "Interrupt Under Service (IUS) latch"). MAME latches it and
	// services it after RETI. The Drumulator's OS 3.0 depends on it: its MIDI handler leaves CTC
	// channel 3 counting the data bits' edges while it reads them (docs/firmware.md, "MIDI").
	if ((c.mode & INTERRUPT) == INTERRUPT_ON && !(c.intState & Z80_DAISY_IEO))
	{
		c.intState |= Z80_DAISY_INT;
		interruptCheck();
	}

	// generate the clock pulse (channel 3 has no ZC/TO pin)
	if (index < 3)
	{
		c.zctoLow = 1;
		setZcto(index, true);
	}
}


//-------------------------------------------------
//  clock - run the prescalers and down-counters
//-------------------------------------------------

void Z80CTC::clock(int phiCycles)
{
	while (phiCycles > 0)
	{
		// run up to the next event: a zero count or the end of a ZC/TO pulse
		int span = phiCycles;
		for (const Channel &c : m_ch)
		{
			if (c.zctoLow)
				span = std::min<int>(span, c.zctoLow);
			if (timerCounting(c))
			{
				const int p = prescaler(c.mode);
				span = std::min(span, (c.down - 1) * p + (p - c.prescale));
			}
		}

		// advance every channel, noting the events at the end of the span
		bool fall[4] = {};
		bool zero[4] = {};
		for (int ch = 0; ch < 4; ch++)
		{
			Channel &c = m_ch[ch];
			if (c.zctoLow)
			{
				c.zctoLow = uint8_t(c.zctoLow - span);
				fall[ch] = c.zctoLow == 0;
			}
			if (timerCounting(c))
			{
				const int p = prescaler(c.mode);
				const int total = c.prescale + span;
				c.down = uint16_t(c.down - total / p);
				c.prescale = uint16_t(total % p);
				zero[ch] = c.down == 0;
			}
		}
		phiCycles -= span;

		// then act on them in channel order; a channel started from a callback here counts from
		// this cycle on
		for (int ch = 0; ch < 4; ch++)
		{
			if (fall[ch])
				setZcto(ch, false);
			if (zero[ch] && timerCounting(m_ch[ch]))
				zeroCount(ch);
		}
	}
}


//-------------------------------------------------
//  save and restore
//-------------------------------------------------

Z80CTC::State Z80CTC::state() const
{
	State s;
	for (int ch = 0; ch < 4; ch++)
		s.ch[ch] = m_ch[ch];
	s.vector = m_vector;
	s.intLine = m_intLine ? 1 : 0;
	return s;
}

void Z80CTC::setState(const State &s)
{
	for (int ch = 0; ch < 4; ch++)
	{
		m_ch[ch] = s.ch[ch];

		// keep a damaged state from stalling clock(): a counting channel's down-counter is 1..256
		Channel &c = m_ch[ch];
		if (c.tconst == 0 || c.tconst > 0x100)
			c.tconst = 0x100;
		if (c.down == 0 || c.down > 0x100)
			c.down = c.tconst;
		c.prescale = uint16_t(c.prescale % prescaler(c.mode));
	}
	m_vector = s.vector;
	m_intLine = s.intLine != 0;
}

} // namespace drumulator
