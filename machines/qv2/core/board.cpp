#include "board.h"

#include <algorithm>
#include <cstring>

namespace qv2 {

namespace {
constexpr int kBitCycles = 32; // 1 MHz machine cycles / 31,250 baud
constexpr double kCyclesPerSample = kCpuCyclesPerSecond / kSampleRate;
} // namespace

Hd44780::Hd44780()
{
	std::fill(std::begin(ddram), std::end(ddram), uint8_t(' '));
}

void Hd44780::write(bool rs, uint8_t v)
{
	if (rs) {
		if (cgMode)
			cgram[addr & 0x3f] = v;
		else
			ddram[addr & 0x7f] = v;
		step(incr);
		return;
	}
	if (v & 0x80) {
		cgMode = false;
		addr = v & 0x7f;
	} else if (v & 0x40) {
		cgMode = true;
		addr = v & 0x3f;
	} else if (v & 0x20) {
		twoLine = (v & 0x08) != 0;
	} else if (v & 0x10) {
		if (!(v & 0x08))
			step(v & 0x04); // cursor shift moves the address; a display shift isn't used
	} else if (v & 0x08)
		displayOn = (v & 0x04) != 0;
	else if (v & 0x04)
		incr = (v & 0x02) != 0;
	else if (v & 0x02) {
		addr = 0;
		cgMode = false;
	} else if (v & 0x01) {
		std::fill(std::begin(ddram), std::end(ddram), uint8_t(' '));
		addr = 0;
		cgMode = false;
		incr = true;
	}
}

// The address counter as the chip counts it: in 2-line mode 27h runs on to 40h and 67h to 00h (and
// back), in 1-line mode 4Fh to 00h; CGRAM wraps in 6 bits.
void Hd44780::step(bool up)
{
	if (cgMode)
		addr = (addr + (up ? 1 : -1)) & 0x3f;
	else if (!twoLine)
		addr = up ? (addr >= 0x4f ? 0 : addr + 1) : (addr == 0 ? 0x4f : addr - 1);
	else if (up)
		addr = addr == 0x27 ? 0x40 : addr == 0x67 ? 0 : (addr + 1) & 0x7f;
	else
		addr = addr == 0x40 ? 0x27 : addr == 0 ? 0x67 : addr - 1;
}

void Hd44780::line(int n, uint8_t out[kLcdColumns]) const
{
	std::memcpy(out, ddram + (n ? 0x40 : 0), kLcdColumns);
}

std::string Hd44780::text(int n) const
{
	std::string s;
	for (int i = 0; i < kLcdColumns; ++i) {
		const uint8_t c = ddram[(n ? 0x40 : 0) + i];
		s += (c >= 0x20 && c <= 0x7f) ? char(c) : (c < 8 ? '#' : '?');
	}
	return s;
}

bool Board::checkRom(const std::vector<uint8_t> &rom)
{
	if (rom.size() != kRomSize)
		return false;
	// LJMP at reset in both banks, and the banner
	if (rom[0] != 0x02 || rom[0x10000] != 0x02)
		return false;
	static const char kBanner[] = "QUADRAVERB 2";
	return std::search(rom.begin(), rom.end(), kBanner, kBanner + std::strlen(kBanner)) != rom.end();
}

Board::Board(std::vector<uint8_t> rom) : m_rom(std::move(rom))
{
	m_rom.resize(kRomSize, 0xff);
	m_midiOut.reserve(4096); // a block's worth of bytes at 31250 baud many times over
	m_cpu.setBus(this);
	powerOn();
}

void Board::powerOn()
{
	m_bank = 0;
	m_cpu.setCode(m_rom.data());
	m_cpu.reset();
	m_dsp.reset();
	m_lcd = Hd44780{};
	m_latch.fill(0xff);
	m_midiIn.clear();
	m_rxBits = 0;
	m_midiOut.clear();
	m_int0 = true;
	m_cpu.setInt0(true);
	m_cycleTarget = double(m_cpu.cycles());
}

uint8_t Board::xread(uint16_t addr)
{
	if (!(addr & 0x8000))
		return *sram(addr);
	if (addr & 0x10)
		return m_dsp.read(addr & 15);
	return 0xff;
}

void Board::xwrite(uint16_t addr, uint8_t data)
{
	if (!(addr & 0x8000)) {
		*sram(addr) = data;
		return;
	}
	if (addr & 0x10) {
		m_dsp.write(addr & 15, data);
		return;
	}
	const int y = (addr >> 1) & 7;
	m_latch[size_t(y)] = data;
	if (y == 2)
		m_lcd.write(addr & 1, data);
	else if (y == 4) {
		m_bank = data & 1;
		m_cpu.setCode(m_rom.data() + size_t(m_bank) * 0x10000);
	}
}

uint8_t Board::portIn(int port)
{
	if (port == 1) {
		const uint8_t cols = m_latch[1];
		uint8_t v = 0xff;
		for (int k = 0; k < 16; ++k)
			if (m_keys[size_t(k)] && !((cols >> (4 + (k >> 2))) & 1))
				v = uint8_t(v & ~(1 << (k & 3)));
		if (!m_wheelDown)
			v &= uint8_t(~0x10);
		if (m_foot & 1)
			v &= uint8_t(~0x40);
		if (m_foot & 2)
			v &= uint8_t(~0x80);
		return v;
	}
	if (port == 3) {
		uint8_t v = 0xff;
		if (!rxd())
			v &= uint8_t(~0x01);
		if (!m_int0)
			v &= uint8_t(~0x04);
		if (m_push)
			v &= uint8_t(~0x20);
		return v;
	}
	return 0xff;
}

void Board::turnWheel(int dir)
{
	// a detent: the direction on P1.4, then one falling edge on T0 (TL0 overflows from FFh)
	m_wheelDown = dir < 0;
	m_cpu.t0Pulse();
}

void Board::setFootswitch(int which, bool down)
{
	const uint8_t bit = uint8_t(1 << (which & 1));
	m_foot = down ? uint8_t(m_foot | bit) : uint8_t(m_foot & ~bit);
}

bool Board::rxd()
{
	const uint64_t now = m_cpu.cycles();
	if (m_rxBits == 0) {
		if (m_midiIn.empty())
			return true;
		m_rxByte = m_midiIn.front();
		m_midiIn.pop_front();
		m_rxStart = now;
		m_rxBits = 10;
	}
	const int bit = int((now - m_rxStart) / kBitCycles);
	if (bit >= 10) {
		m_rxBits = 0;
		return rxd();
	}
	if (bit == 0)
		return false;                        // start bit
	if (bit == 9)
		return true;                         // stop bit
	return ((m_rxByte >> (bit - 1)) & 1) != 0; // data, LSB first
}

bool Board::rxIdle()
{
	return m_rxBits == 0 && m_midiIn.empty();
}

void Board::takeMidiOut(std::vector<uint8_t> &into)
{
	into.insert(into.end(), m_midiOut.begin(), m_midiOut.end());
	m_midiOut.clear(); // keeps its room: the audio thread doesn't allocate for the next bytes
}

void Board::runCpuTo(double cycle)
{
	while (double(m_cpu.cycles()) < cycle)
		m_cpu.run(int(cycle - double(m_cpu.cycles())) + 1);
}

void Board::runCpuSample()
{
	// DSP1's 48 kHz on INT0: low for the first half of the word clock, high for the second
	const double start = m_cycleTarget;
	m_cycleTarget += kCyclesPerSample;
	m_int0 = false;
	m_cpu.setInt0(false);
	runCpuTo(start + kCyclesPerSample / 2);
	m_int0 = true;
	m_cpu.setInt0(true);
	runCpuTo(m_cycleTarget);
}

void Board::runSample(int32_t inL, int32_t inR, int32_t &outL, int32_t &outR)
{
	runCpuSample();
	m_dsp.tick(inL, inR, outL, outR);
}

void Board::runSampleHeld()
{
	runCpuSample();
	m_dsp.tickHeld();
}

void Board::runSilent(int samples)
{
	int32_t l = 0, r = 0;
	for (int i = 0; i < samples; ++i)
		runSample(0, 0, l, r);
}

} // namespace qv2
