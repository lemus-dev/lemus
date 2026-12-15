// The main board (see board.h).
#include "board.h"

#include <algorithm>
#include <cstring>

namespace proteus {

namespace {
// the volume pot's one-shot (SCH 5, IC13 half B): 74HCT221, width 0.7 R C with C41 0.1 uF and
// R59 2 k + RT1 50 k
constexpr double kPotR0 = 2e3, kPotR = 50e3, kPotC = 0.1e-6, kOneShotK = 0.7;
// the data entry knob's one-shot (IC13 half A): 0.01 uF, 100 k
constexpr int kKnobPulseSamples = int(0.7 * 100e3 * 0.01e-6 * 39062.5 + 0.5);   // 0.7 ms
// one detent: four phase changes 1 ms apart, then 6 ms at rest. The firmware takes a step on the
// -DBREB interrupt (phase B low: up, high: down) and acts on it only once all three lines have
// stayed idle for four of its 1.7 kHz polls, so detents closer than about 3 ms merge into one.
constexpr int kKnobStepSamples = 39;
constexpr int kKnobRestSamples = 234;
constexpr uint32_t kRomEnd = 0x20000;
} // namespace

Board::Board() : m_cpu(*this)
{
	m_mfp.onTransmit = [this](uint8_t b) {
		if (onMidiOut)
			onMidiOut(b);
	};
}

Board::~Board() = default;

void Board::setRoms(const uint8_t *low, const uint8_t *high, std::vector<int16_t> waves)
{
	m_rom.assign(kRomEnd, 0xff);
	for (uint32_t i = 0; i < kRomEnd / 2; i++)
	{
		m_rom[2 * i] = high[i];      // IC38: D15-D8
		m_rom[2 * i + 1] = low[i];   // IC37: D7-D0
	}
	fastRom = m_rom.data();
	fastRomMask = kRomEnd - 1;
	fastRam = ram.data();
	m_lsi.setWaves(std::move(waves));
}

void Board::setFont(const uint8_t *font)
{
	std::memcpy(m_font.data(), font, m_font.size());
	m_lcd.setFont(m_font.data());
}

void Board::powerOn()
{
	m_lcd.setFont(m_font.data());
	m_lcd.reset();
	m_lsi.reset();
	m_mfp.reset();
	m_latch400 = m_latchB00 = 0;
	m_pulseEnd = -1;
	m_knobPending = 0;
	m_knobState = m_knobTimer = 0;
	m_phaseA = m_phaseB = m_oneShot = true;
	m_oneShotLeft = 0;
	m_cpu.reset();
	m_sampleCycle = m_cpu.clock();
	m_lcdCycle = m_cpu.clock();
	m_lcdFrac = 0;
	m_mfp.advanceTo(0);
	m_mfp.setInputs(gpip(), m_cpu.clock());
	updateIrq();
}

uint8_t Board::gpip() const
{
	uint8_t v = uint8_t(~m_keys & 0x0f);   // the switches pull to ground
	if (m_oneShot)
		v |= 0x10;
	if (m_phaseB)
		v |= 0x20;
	if (m_phaseA)
		v |= 0x40;
	v |= 0x80;   // the factory NMI switch, open
	return v;
}

void Board::setKey(Key k, bool down)
{
	if (down)
		m_keys = uint8_t(m_keys | (1 << k));
	else
		m_keys = uint8_t(m_keys & ~(1 << k));
}

uint8_t Board::leds() const
{
	// the 74HCT273 at B00001 drives the LEDs' cathodes: a 0 lights one (the firmware blinks MIDI
	// by clearing bit 3)
	return uint8_t(~m_latchB00 & 0x0f);
}

int Board::viewingAngle() const
{
	const int ladder = (m_latchB00 >> 4) & 0x0f;
	return ladder - 8;
}

void Board::advanceLcd()
{
	const int64_t now = m_cpu.clock();
	if (now <= m_lcdCycle)
		return;
	// the module's own clock, about 270 kHz
	m_lcdFrac += double(now - m_lcdCycle) * (270e3 / kCpuClock);
	m_lcdCycle = now;
	const auto whole = uint64_t(m_lcdFrac);
	m_lcdFrac -= double(whole);
	if (whole)
		m_lcd.advance(whole);
}

void Board::stepPanel()
{
	// the data entry knob, one detent at a time: clockwise (up) B falls first, so B is low when A's
	// fall fires the one-shot; counter-clockwise A falls first
	if (m_knobState == 0 && m_knobPending != 0)
	{
		m_knobState = m_knobPending > 0 ? 11 : 1;
		m_knobPending += m_knobPending > 0 ? -1 : 1;
		m_knobTimer = 0;
	}
	if (m_knobState != 0 && --m_knobTimer <= 0)
	{
		m_knobTimer = kKnobStepSamples;
		const bool aWas = m_phaseA;
		switch (m_knobState)
		{
		case 1: m_phaseA = false; m_knobState = 2; break;
		case 2: m_phaseB = false; m_knobState = 3; break;
		case 3: m_phaseA = true; m_knobState = 4; break;
		case 4: m_phaseB = true; m_knobState = 5; break;
		case 11: m_phaseB = false; m_knobState = 12; break;
		case 12: m_phaseA = false; m_knobState = 13; break;
		case 13: m_phaseB = true; m_knobState = 14; break;
		case 14: m_phaseA = true; m_knobState = 5; break;
		default: m_knobState = 0; break;   // 5: rested, the next detent may start
		}
		if (m_knobState == 5)
			m_knobTimer = kKnobRestSamples;
		if (aWas && !m_phaseA && m_oneShotLeft == 0)
		{
			// -REB falling fires the debounce one-shot (non-retriggerable): -DBREB low
			m_oneShot = false;
			m_oneShotLeft = kKnobPulseSamples;
		}
	}
	if (m_oneShotLeft > 0 && --m_oneShotLeft == 0)
		m_oneShot = true;
	const uint8_t g = gpip();
	if (g != m_mfp.inputs())
	{
		m_mfp.setInputs(g, m_cpu.clock());
		updateIrq();
	}
}

void Board::runTo(int64_t target)
{
	while (m_cpu.clock() < target)
	{
		const int64_t now = m_cpu.clock();
		int64_t next = std::min(target, now + m_mfp.nextEvent(now));
		if (m_pulseEnd >= 0)
			next = std::min(next, std::max(now + 1, m_pulseEnd));
		m_cpu.runUntil(next);
		const int64_t t = m_cpu.clock();
		if (m_pulseEnd >= 0 && t >= m_pulseEnd)
		{
			m_mfp.setTbi(false, m_pulseEnd);
			m_pulseEnd = -1;
		}
		m_mfp.advanceTo(t);
		updateIrq();
	}
}

void Board::runSample(int16_t out[Lsi::kOutputs])
{
	m_sampleCycle += kCyclesPerSample;
	runTo(m_sampleCycle);
	stepPanel();
	m_lsi.render(out);
}

void Board::runSamples(int n)
{
	int16_t out[Lsi::kOutputs];
	for (int i = 0; i < n; i++)
		runSample(out);
	advanceLcd();
}

int Board::vector(int level)
{
	(void)level;
	m_mfp.advanceTo(m_cpu.clock());
	const int v = m_mfp.acknowledge();
	updateIrq();
	return v;
}

uint8_t Board::ioRead8(uint32_t a)
{
	if (a >= 0x900000 && a < 0x900030)
	{
		if (!(a & 1))
			return 0xff;
		const uint8_t v = m_mfp.read(int((a - 0x900001) >> 1), m_cpu.clock());
		updateIrq();
		return v;
	}
	if (a == 0x700001 || a == 0x700003)
	{
		advanceLcd();
		return m_lcd.read(a == 0x700003 ? 1 : 0);
	}
	if ((a & ~1u) == 0xa00000)
	{
		// the volume pot's one-shot fires on this chip select (non-retriggerable)
		if (m_pulseEnd < 0)
		{
			const double width = kOneShotK * (kPotR0 + kPotR * m_volume) * kPotC;
			m_mfp.setTbi(true, m_cpu.clock());
			m_pulseEnd = m_cpu.clock() + int64_t(width * kCpuClock + 0.5);
		}
		return 0xff;
	}
	if (a == 0xc00001)
		return uint8_t(0xf0 | m_jacks);
	if (a == 0xd00001)
		return 0x02;   // the factory serial port: transmitter empty, nothing received
	return 0xff;
}

void Board::ioWrite8(uint32_t a, uint8_t v)
{
	if (a >= 0x900000 && a < 0x900030)
	{
		if (a & 1)
		{
			m_mfp.write(int((a - 0x900001) >> 1), v, m_cpu.clock());
			updateIrq();
		}
		return;
	}
	if (a == 0x700001 || a == 0x700003)
	{
		advanceLcd();
		m_lcd.write(a == 0x700003 ? 1 : 0, v);
		return;
	}
	if (a >= 0x500008 && a < 0x500048)
	{
		if (a & 1)
			m_lsi.writePan(int((a - 0x500008) >> 1), v);
		return;
	}
	if (a == 0x400001)
	{
		m_latch400 = v;
		return;
	}
	if (a == 0xb00001)
	{
		m_latchB00 = v;
		m_ledsLit |= leds();
		return;
	}
}

uint8_t Board::read8(uint32_t a)
{
	if (a < 0x100000)
		return m_rom[a & (kRomEnd - 1)];
	if (a >= 0xff0000)
		return ram[a & 0xffff];
	if (a >= 0x800000 && a < 0x800400)
	{
		const uint16_t w = m_lsi.read(int((a - 0x800000) >> 1));
		return (a & 1) ? uint8_t(w) : uint8_t(w >> 8);
	}
	const uint8_t v = ioRead8(a);
	if (onAccess)
		onAccess(false, a, v, 1);
	return v;
}

uint16_t Board::read16(uint32_t a)
{
	if (a < 0x100000)
	{
		const uint32_t o = a & (kRomEnd - 2);
		return uint16_t(m_rom[o] << 8 | m_rom[o + 1]);
	}
	if (a >= 0xff0000)
	{
		const uint32_t o = a & 0xfffe;
		return uint16_t(ram[o] << 8 | ram[o + 1]);
	}
	if (a >= 0x800000 && a < 0x800400)
	{
		const uint16_t w = m_lsi.read(int((a - 0x800000) >> 1));
		if (onAccess)
			onAccess(false, a, w, 2);
		return w;
	}
	// the 8-bit devices sit on the low byte lane
	const uint16_t v = uint16_t(0xff00 | ioRead8(a | 1));
	if (onAccess)
		onAccess(false, a, v, 2);
	return v;
}

void Board::write8(uint32_t a, uint8_t v)
{
	if (a >= 0xff0000)
	{
		ram[a & 0xffff] = v;
		return;
	}
	if (onAccess)
		onAccess(true, a, v, 1);
	if (a >= 0x800000 && a < 0x800400)
	{
		const int w = int((a - 0x800000) >> 1);
		if (a & 1)
			m_lsi.write(w, v, 0x00ff);
		else
			m_lsi.write(w, uint16_t(v << 8), 0xff00);
		return;
	}
	ioWrite8(a, v);
}

void Board::write16(uint32_t a, uint16_t v)
{
	if (a >= 0xff0000)
	{
		const uint32_t o = a & 0xfffe;
		ram[o] = uint8_t(v >> 8);
		ram[o + 1] = uint8_t(v);
		return;
	}
	if (onAccess)
		onAccess(true, a, v, 2);
	if (a >= 0x800000 && a < 0x800400)
	{
		m_lsi.write(int((a - 0x800000) >> 1), v);
		return;
	}
	ioWrite8(a | 1, uint8_t(v));
}

void Board::serialize(StateIo &io)
{
	std::vector<uint8_t> cpu;
	if (io.saving())
		cpu = m_cpu.save();
	io.vec(cpu);
	if (!io.saving() && !m_cpu.load(cpu))
		io.fail();
	m_mfp.serialize(io);
	m_lsi.serialize(io);
	Hd44780::State lcd{};
	if (io.saving())
		m_lcd.save(lcd);
	io.io(lcd);
	if (!io.saving())
		m_lcd.load(lcd);
	io.all(ram, m_latch400, m_latchB00, m_keys, m_jacks, m_volume, m_sampleCycle, m_pulseEnd, m_lcdCycle, m_lcdFrac,
	       m_knobPending, m_knobState, m_knobTimer, m_phaseA, m_phaseB, m_oneShot, m_oneShotLeft);
}

} // namespace proteus
