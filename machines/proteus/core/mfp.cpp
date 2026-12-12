// The MC68901 (see mfp.h).
#include "mfp.h"

#include <algorithm>
#include <limits>

namespace proteus {

namespace {
constexpr int kPrescale[8] = {0, 4, 10, 16, 50, 64, 100, 200};
// the interrupt channels: GPIP pins and the timers
constexpr int kGpioChannel[8] = {0, 1, 2, 3, 6, 7, 14, 15};
constexpr int kTimerChannel[4] = {13, 8, 5, 4};  // A, B, C, D
constexpr int kTxEmpty = 10, kRxFull = 12, kRxError = 11;
constexpr int kTimerInputBit[2] = {4, 3};        // TAI shares I4's channel and AER bit, TBI I3's
} // namespace

void Mfp::reset()
{
	m_gpdr = m_aer = m_ddr = 0;
	for (int i = 0; i < 2; i++)
		m_ier[i] = m_ipr[i] = m_isr[i] = m_imr[i] = 0;
	m_vr = 0;
	for (auto &t : m_t)
		t = Timer();
	m_scr = m_ucr = m_rsr = 0;
	m_tsr = 0x80;   // buffer empty
	m_rxData = m_txData = 0;
	m_txBusy = m_txLoaded = false;
	m_irq = false;
}

int Mfp::prescaler(int t) const
{
	const uint8_t c = m_t[t].ctrl;
	return kPrescale[c & 7];
}

bool Mfp::timerRunsNow(int t) const
{
	const uint8_t c = m_t[t].ctrl;
	if (c == 0 || c == 8)
		return false;   // stopped, or counting input edges
	if (c >= 9)
	{
		const bool level = t == 0 ? m_tai : m_tbi;
		return level == bool((m_aer >> kTimerInputBit[t]) & 1);
	}
	return true;
}

void Mfp::setPending(int channel)
{
	const int r = channel >= 8 ? 0 : 1;
	const uint8_t bit = uint8_t(1 << (channel & 7));
	if (m_ier[r] & bit)
		m_ipr[r] |= bit;
	updateIrq();
}

void Mfp::updateIrq()
{
	const uint16_t pend = uint16_t((m_ipr[0] & m_imr[0]) << 8 | (m_ipr[1] & m_imr[1]));
	if (pend == 0)
	{
		m_irq = false;
		return;
	}
	int top = 15;
	while (!(pend & (1 << top)))
		--top;
	if (m_vr & 0x08)
	{
		// software end of interrupt: only a channel above every one in service interrupts
		const uint16_t svc = uint16_t(m_isr[0] << 8 | m_isr[1]);
		if (svc != 0)
		{
			int s = 15;
			while (!(svc & (1 << s)))
				--s;
			if (top <= s)
			{
				m_irq = false;
				return;
			}
		}
	}
	m_irq = true;
}

int Mfp::acknowledge()
{
	if (!m_irq)
		return -1;
	const uint16_t pend = uint16_t((m_ipr[0] & m_imr[0]) << 8 | (m_ipr[1] & m_imr[1]));
	int top = 15;
	while (top >= 0 && !(pend & (1 << top)))
		--top;
	if (top < 0)
		return -1;
	const int r = top >= 8 ? 0 : 1;
	const uint8_t bit = uint8_t(1 << (top & 7));
	m_ipr[r] &= uint8_t(~bit);
	if (m_vr & 0x08)
		m_isr[r] |= bit;
	updateIrq();
	return (m_vr & 0xf0) | top;
}

void Mfp::timeout(int t)
{
	m_t[t].out = !m_t[t].out;
	setPending(kTimerChannel[t]);
}

void Mfp::decrement(int t)
{
	Timer &tm = m_t[t];
	if (tm.counter == 1)
	{
		tm.counter = tm.data;
		timeout(t);
	}
	else
		tm.counter = uint8_t(tm.counter - 1);
}

void Mfp::tickTimer(int t, int64_t ticks)
{
	if (ticks <= 0 || !timerRunsNow(t))
		return;
	Timer &tm = m_t[t];
	const int p = prescaler(t);
	const int64_t total = tm.prescale + ticks;
	int64_t dec = total / p;
	tm.prescale = int32_t(total % p);
	if (dec == 0)
		return;
	const int64_t c = tm.counter == 0 ? 256 : tm.counter;
	if (dec < c)
	{
		tm.counter = uint8_t(c - dec);
		return;
	}
	// the first time-out, then whole periods of the data register
	dec -= c;
	const int64_t period = tm.data == 0 ? 256 : tm.data;
	const int64_t more = dec / period, rest = dec % period;
	timeout(t);
	if (more & 1)
		tm.out = !tm.out;   // the time-outs in between toggle the output; the interrupt is pending already
	tm.counter = uint8_t(period - rest);
}

void Mfp::advanceTo(int64_t cycle)
{
	if (cycle <= m_now)
		return;
	// the transmitter's frame may end on the way: split there
	while (m_txBusy && m_txEnd <= cycle)
	{
		const int64_t at = m_txEnd;
		const int64_t phase = m_tickPhase + (at - m_now);
		const int64_t ticks = phase / kCpuPerTick;
		m_tickPhase = int32_t(phase % kCpuPerTick);
		for (int t = 0; t < 4; t++)
			tickTimer(t, ticks);
		m_now = at;
		m_txBusy = false;
		if (m_txLoaded)
		{
			// the next byte into the shift register: the buffer is empty again
			m_txLoaded = false;
			m_txBusy = true;
			m_txEnd = m_now + kFrameCycles;
			m_tsr |= 0x80;
			setPending(kTxEmpty);
			if (onTransmit)
				onTransmit(m_txData);
		}
	}
	const int64_t phase = m_tickPhase + (cycle - m_now);
	const int64_t ticks = phase / kCpuPerTick;
	m_tickPhase = int32_t(phase % kCpuPerTick);
	for (int t = 0; t < 4; t++)
		tickTimer(t, ticks);
	m_now = cycle;
}

int64_t Mfp::nextEvent(int64_t now) const
{
	int64_t best = std::numeric_limits<int64_t>::max() / 4;
	if (m_txBusy)
		best = std::min(best, std::max<int64_t>(1, m_txEnd - now));
	for (int t = 0; t < 4; t++)
	{
		if (!timerRunsNow(t))
			continue;
		const Timer &tm = m_t[t];
		const int64_t c = tm.counter == 0 ? 256 : tm.counter;
		// ticks until the counter reaches the time-out: (c - 1) whole prescaler periods and the
		// rest of this one
		const int64_t ticks = (c - 1) * prescaler(t) + (prescaler(t) - tm.prescale);
		const int64_t cycles = ticks * kCpuPerTick - m_tickPhase - (now - m_now);
		best = std::min(best, std::max<int64_t>(1, cycles));
	}
	return best;
}

uint8_t Mfp::effectiveInputs() const
{
	return uint8_t((m_in & ~m_ddr) | (m_gpdr & m_ddr));
}

void Mfp::gpioEdge(uint8_t before, uint8_t after)
{
	const uint8_t changed = before ^ after;
	if (!changed)
		return;
	for (int b = 0; b < 8; b++)
	{
		if (!(changed & (1 << b)))
			continue;
		// I3 and I4 belong to timers B and A in pulse-width mode
		if ((b == 3 && m_t[1].ctrl >= 9) || (b == 4 && m_t[0].ctrl >= 9))
			continue;
		const bool level = (after >> b) & 1;
		if (level == bool((m_aer >> b) & 1))
			setPending(kGpioChannel[b]);
	}
}

void Mfp::setInputs(uint8_t levels, int64_t now)
{
	advanceTo(now);
	const uint8_t before = m_in;
	m_in = levels;
	gpioEdge(uint8_t(before & ~m_ddr), uint8_t(levels & ~m_ddr));
}

void Mfp::setTbi(bool high, int64_t now)
{
	advanceTo(now);
	if (high == m_tbi)
		return;
	const uint8_t c = m_t[1].ctrl;
	const bool aer = (m_aer >> 3) & 1;
	if (c == 8)
	{
		// event count: the edge AER selects
		if (high == aer)
			decrement(1);
	}
	else if (c >= 9 && m_tbi == aer && high != aer)
	{
		// pulse width: the end of the pulse interrupts on I3's channel
		m_tbi = high;
		setPending(kGpioChannel[3]);
		return;
	}
	m_tbi = high;
}

void Mfp::receive(uint8_t b, int64_t now)
{
	advanceTo(now);
	if (!(m_rsr & 0x01))
		return;   // receiver off
	if (m_rsr & 0x80)
	{
		m_rsr |= 0x40;   // overrun: the byte in the buffer stays
		setPending(kRxError);
		return;
	}
	m_rxData = b;
	m_rsr |= 0x80;
	setPending(kRxFull);
}

uint8_t Mfp::read(int reg, int64_t now)
{
	advanceTo(now);
	switch (reg)
	{
	case 0: return effectiveInputs();
	case 1: return m_aer;
	case 2: return m_ddr;
	case 3: return m_ier[0];
	case 4: return m_ier[1];
	case 5: return m_ipr[0];
	case 6: return m_ipr[1];
	case 7: return m_isr[0];
	case 8: return m_isr[1];
	case 9: return m_imr[0];
	case 10: return m_imr[1];
	case 11: return m_vr;
	case 12: return uint8_t(m_t[0].ctrl);
	case 13: return uint8_t(m_t[1].ctrl);
	case 14: return uint8_t(m_t[2].ctrl << 4 | m_t[3].ctrl);
	case 15: case 16: case 17: case 18: return m_t[reg - 15].counter;
	case 19: return m_scr;
	case 20: return m_ucr;
	case 21: return m_rsr;
	case 22: return m_tsr;
	case 23:
	{
		const uint8_t v = m_rxData;
		m_rsr &= uint8_t(~0xc0);   // buffer full and overrun clear when the data is read
		return v;
	}
	default: return 0xff;
	}
}

void Mfp::write(int reg, uint8_t v, int64_t now)
{
	advanceTo(now);
	switch (reg)
	{
	case 0: m_gpdr = v; break;
	case 1: m_aer = v; break;
	case 2: m_ddr = v; break;
	case 3: case 4:
		m_ier[reg - 3] = v;
		m_ipr[reg - 3] &= v;   // a disabled channel loses its pending interrupt
		updateIrq();
		break;
	case 5: case 6: m_ipr[reg - 5] &= v; updateIrq(); break;
	case 7: case 8: m_isr[reg - 7] &= v; updateIrq(); break;
	case 9: case 10: m_imr[reg - 9] = v; updateIrq(); break;
	case 11:
		m_vr = v;
		if (!(v & 0x08))
			m_isr[0] = m_isr[1] = 0;
		updateIrq();
		break;
	case 12: case 13:
	{
		Timer &tm = m_t[reg - 12];
		if (v & 0x10)
			tm.out = false;
		const uint8_t mode = v & 0x0f;
		if (tm.ctrl == 0 && mode != 0)
			tm.prescale = 0;
		tm.ctrl = mode;
		break;
	}
	case 14:
	{
		const uint8_t c = (v >> 4) & 7, d = v & 7;
		if (m_t[2].ctrl == 0 && c)
			m_t[2].prescale = 0;
		if (m_t[3].ctrl == 0 && d)
			m_t[3].prescale = 0;
		m_t[2].ctrl = c;
		m_t[3].ctrl = d;
		break;
	}
	case 15: case 16: case 17: case 18:
	{
		Timer &tm = m_t[reg - 15];
		tm.data = v;
		if (tm.ctrl == 0)
			tm.counter = v;   // a stopped timer loads its counter too
		break;
	}
	case 19: m_scr = v; break;
	case 20: m_ucr = v; break;
	case 21: m_rsr = uint8_t((m_rsr & 0xfc) | (v & 0x03)); if (!(v & 1)) m_rsr &= 0x03; break;
	case 22: m_tsr = uint8_t((m_tsr & 0xf0) | (v & 0x0f)); break;
	case 23:
		if (!(m_tsr & 0x01))
			break;   // transmitter off
		m_txData = v;
		m_tsr &= uint8_t(~0x80);
		if (!m_txBusy)
		{
			m_txBusy = true;
			m_txEnd = m_now + kFrameCycles;
			m_tsr |= 0x80;
			setPending(kTxEmpty);
			if (onTransmit)
				onTransmit(v);
		}
		else
			m_txLoaded = true;
		break;
	default: break;
	}
}

void Mfp::serialize(StateIo &io)
{
	io.all(m_now, m_tickPhase, m_gpdr, m_aer, m_ddr, m_ier, m_ipr, m_isr, m_imr, m_vr);
	for (auto &t : m_t)
		io.all(t.ctrl, t.data, t.counter, t.prescale, t.out);
	io.all(m_in, m_tai, m_tbi, m_scr, m_ucr, m_rsr, m_tsr, m_rxData, m_txData, m_txBusy, m_txLoaded, m_txEnd, m_irq);
}

} // namespace proteus
