#include "board.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace hr16 {

namespace {

uint8_t bitReverse8(uint8_t v)
{
	uint8_t r = 0;
	for (int i = 0; i < 8; ++i)
		r = uint8_t(r | (((v >> i) & 1) << (7 - i)));
	return r;
}

bool contains(const std::vector<uint8_t> &r, const char *s)
{
	return std::search(r.begin(), r.end(), s, s + std::strlen(s)) != r.end();
}

// Descrambled: an LJMP at reset and the banner every version prints, "* ALESIS HR-16" (v1.0x) or
// "ALESIS HR-16" with ":B" or " **" (v2.00).
} // namespace

bool Board::isHr16b(const std::vector<uint8_t> &descrambled)
{
	return contains(descrambled, "HR-16:B");
}

namespace {

bool looksDescrambled(const std::vector<uint8_t> &r)
{
	return r.size() >= 3 && r[0] == 0x02 && contains(r, "ALESIS HR-16");
}

constexpr int kBitCycles = 32; // 1 MHz machine cycles / 31,250 baud

} // namespace

// ---------------------------------------------------------------------------------------------
// The LCD

void Hd44780::reset()
{
	*this = Hd44780{};
	std::fill(std::begin(ddram), std::end(ddram), uint8_t(' '));
}

void Hd44780::write(bool rs, uint8_t v)
{
	if (rs) {
		if (cgMode)
			cgram[addr & 0x3f] = v;
		else
			ddram[addr & 0x7f] = v;
		addr = (addr + (incr ? 1 : -1)) & 0x7f;
		return;
	}
	if (v & 0x80) {
		cgMode = false;
		addr = v & 0x7f;
	} else if (v & 0x40) {
		cgMode = true;
		addr = v & 0x3f;
	} else if (v & 0x20) {
		// function set: 8 bits, two lines, 5 x 7 (the firmware's only setting)
	} else if (v & 0x10) {
		if (!(v & 0x08)) // cursor move (a display shift isn't used)
			addr = (addr + ((v & 0x04) ? 1 : -1)) & 0x7f;
	} else if (v & 0x08) {
		displayOn = (v & 0x04) != 0;
		cursorOn = (v & 0x02) != 0;
		blinkOn = (v & 0x01) != 0;
	} else if (v & 0x04)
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

void Hd44780::line(int n, uint8_t out[16]) const
{
	std::memcpy(out, ddram + (n ? 0x40 : 0), 16);
}

std::string Hd44780::text(int n) const
{
	std::string s;
	for (int i = 0; i < 16; ++i) {
		const uint8_t c = ddram[(n ? 0x40 : 0) + i];
		s += (c >= 0x20 && c < 0x7f) ? char(c) : (c < 8 ? '#' : '?');
	}
	return s;
}

int Hd44780::cursor() const
{
	if (!displayOn || (!cursorOn && !blinkOn) || cgMode)
		return -1;
	if (addr < 16)
		return addr;
	if (addr >= 0x40 && addr < 0x50)
		return 16 + addr - 0x40;
	return -1;
}

// ---------------------------------------------------------------------------------------------
// The board

bool Board::prepareRom(std::vector<uint8_t> &rom)
{
	if (rom.size() != kProgramSize)
		return false;
	if (looksDescrambled(rom))
		return true;
	std::vector<uint8_t> d(kProgramSize);
	for (size_t a = 0; a < kProgramSize; ++a)
		d[a] = rom[(a & 0xff00) | bitReverse8(uint8_t(a))];
	if (!looksDescrambled(d))
		return false;
	rom.swap(d);
	return true;
}

std::string Board::firmwareVersion(const std::vector<uint8_t> &r)
{
	static const char kTag[] = "* VERSION ";
	const auto it = std::search(r.begin(), r.end(), kTag, kTag + 10);
	if (it == r.end() || r.end() - it < 14)
		return {};
	return std::string(it + 10, it + 14);
}

Board::Board(std::vector<uint8_t> rom, std::vector<uint8_t> sound) : m_sound(std::move(sound))
{
	m_midiOut.reserve(4096); // over a second of MIDI at 31,250 baud: the audio thread doesn't grow it
	m_hasProgram = rom.size() == kProgramSize;
	// the 80C31 sees the EPROM in both halves of its code space (A15 isn't decoded for PSEN)
	m_rom.assign(0x10000, 0xff);
	if (m_hasProgram) {
		std::copy(rom.begin(), rom.end(), m_rom.begin());
		std::copy(rom.begin(), rom.end(), m_rom.begin() + 0x8000);
		// a beat begins: SETB 70h; MOV counter,#60h
		for (size_t a = 0; a + 4 < kProgramSize; ++a)
			if (rom[a] == 0xd2 && rom[a + 1] == 0x70 && rom[a + 2] == 0x75 && rom[a + 4] == 0x60)
				m_counters = rom[a + 3] & 0x7f;
	}
	m_sound.resize(0x100000, 0x80);
	m_cpu.setBus(this);
	m_cpu.setCode(m_rom.data());
	m_dm3ag.setRom(m_sound.data(), m_sound.size());
	powerOn();
}

void Board::powerOn()
{
	m_cpu.reset();
	m_dm3ag.reset();
	m_lcd.reset();
	m_leds = 0xff;
	m_columns = 0xff;
	m_midiIn.clear();
	m_midiOut.clear();
	m_rxBits = 0;
	m_frameCycles = 0;
	m_cycleTarget = m_cpu.cycles();
}

bool Board::ledLit(int led) const
{
	if (led == kLedPattSong) // the latch's bit 0: high PATT, low SONG
		return (m_leds & 1) != 0;
	return !(m_leds & (1 << led));
}

uint8_t Board::xread(uint16_t addr)
{
	if (addr & 0x8000)
		return m_sram[addr & 0x7fff];
	// the key matrix's rows (U22): a row reads low when a key in a driven (low) column is down
	uint8_t rows = 0;
	for (int c = 0; c < 8; ++c)
		if (!(m_columns & (1 << c)))
			rows |= m_matrix[size_t(c)];
	return uint8_t(~rows);
}

void Board::xwrite(uint16_t addr, uint8_t data)
{
	if (addr & 0x8000) {
		m_sram[addr & 0x7fff] = data;
		return;
	}
	if (logIo)
		m_ioLog.push_back({addr, data, m_cpu.cycles()});
	switch (addr & 0x0e) {
	case 0x00: m_dm3ag.strobeReset(); break;
	case 0x02: m_dm3ag.writeByte(data); break;
	case 0x04: m_leds = data; break;
	case 0x06: m_lcd.write(addr & 1, data); break;
	case 0x08: m_columns = data; break;
	default: break;
	}
}

uint8_t Board::portIn(int port)
{
	if (port != 3)
		return 0xff;
	// P3.4 / P3.5: the comparators, the slider's and the piezo's level against P1's DAC (through an
	// inverting buffer): low while the level is at or under the DAC's
	const uint8_t dac = m_cpu.p(1);
	uint8_t v = 0xff;
	if (m_sliderCode <= dac)
		v = uint8_t(v & ~0x10);
	if (m_piezoCode <= dac)
		v = uint8_t(v & ~0x20);
	// P3.3: TAPE IN's detector
	if (!m_tapeIn)
		v = uint8_t(v & ~0x08);
	// P3.0: the MIDI line
	if (!rxd())
		v = uint8_t(v & ~0x01);
	return v;
}

void Board::portOut(int port, uint8_t data)
{
	if (port != 3)
		return;
	m_p3Out = data;
	if (tapeLoop)
		setTapeIn(((data & 0x04) != 0) != (tapeLoop == 2));
}

void Board::setTapeIn(bool level)
{
	m_tapeIn = level;
	m_cpu.setInt1(level);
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
		return false; // start bit
	if (bit == 9)
		return true; // stop bit
	return ((m_rxByte >> (bit - 1)) & 1) != 0; // data, LSB first
}

bool Board::rxIdle()
{
	return m_rxBits == 0 && m_midiIn.empty();
}

std::vector<uint8_t> Board::takeMidiOut()
{
	std::vector<uint8_t> out;
	out.swap(m_midiOut);
	return out;
}

std::vector<Board::IoWrite> Board::takeIoLog()
{
	std::vector<IoWrite> out;
	out.swap(m_ioLog);
	return out;
}

void Board::runFrame(int32_t out[Dm3ag::kOutputs])
{
	// 127/6 machine cycles a frame (12 MHz / 12 against 6 MHz / 127), an instruction's overshoot
	// carried to the next
	m_frameCycles += kFrameClocks;
	const int whole = m_frameCycles / 6;
	m_frameCycles -= whole * 6;
	m_cycleTarget += uint64_t(whole);
	if (m_hasProgram && m_cpu.cycles() < m_cycleTarget)
		m_cpu.run(int(m_cycleTarget - m_cpu.cycles()));
	m_dm3ag.tick(out);
	// the slider's knob on its way: 5 codes a millisecond
	if (m_sliderCode != m_sliderTarget && ++m_sliderClock >= int(kFrameRate / 1000)) {
		m_sliderClock = 0;
		const int d = std::clamp(int(m_sliderTarget) - int(m_sliderCode), -5, 5);
		m_sliderCode = uint8_t(int(m_sliderCode) + d);
	}
}

void Board::runFrames(int frames)
{
	int32_t out[Dm3ag::kOutputs];
	for (int i = 0; i < frames; ++i)
		runFrame(out);
}

void Board::setKey(int key, bool down)
{
	if (key < 0 || key >= kKeyCount)
		return;
	const uint8_t bit = uint8_t(1 << (key & 7));
	auto &col = m_matrix[size_t(key >> 3)];
	col = down ? uint8_t(col | bit) : uint8_t(col & ~bit);
}

bool Board::key(int key) const
{
	return key >= 0 && key < kKeyCount && (m_matrix[size_t(key >> 3)] & (1 << (key & 7)));
}

void Board::setMatrix(int column, int row, bool closed)
{
	auto &c = m_matrix[size_t(column & 7)];
	const uint8_t bit = uint8_t(1 << (row & 7));
	c = closed ? uint8_t(c | bit) : uint8_t(c & ~bit);
}

void Board::setFootswitch(bool closed)
{
	m_footswitch = closed;
}

void Board::setPad(int pad, bool down, double velocity)
{
	if (pad < 0 || pad >= kPadCount)
		return;
	// the pads are switches in the matrix's columns 4 (pads 9-16) and 5 (pads 1-8)
	const int col = pad < 8 ? 5 : 4;
	const uint8_t bit = uint8_t(1 << (pad & 7));
	auto &c = m_matrix[size_t(col)];
	c = down ? uint8_t(c | bit) : uint8_t(c & ~bit);
	if (down) {
		// The piezo's peak, read through the inverting DAC buffer: a hard hit reads low. The
		// firmware's three sensitivity curves use readings 255-213 (the default), 252-160 and
		// 240-132; this curve gives each of them a span of velocities (docs/firmware.md, "Pads").
		const double v = std::clamp(velocity, 0.0, 1.0);
		m_piezoCode = uint8_t(std::lrint(255.0 - 123.0 * std::pow(v, 2.5)));
	} else {
		bool any = false;
		for (int p = 0; p < kPadCount; ++p)
			any = any || this->pad(p);
		if (!any)
			m_piezoCode = 0xff;
	}
}

bool Board::pad(int pad) const
{
	if (pad < 0 || pad >= kPadCount)
		return false;
	return (m_matrix[size_t(pad < 8 ? 5 : 4)] & (1 << (pad & 7))) != 0;
}

void Board::setSlider(double position)
{
	m_slider = std::clamp(position, 0.0, 1.0);
	m_sliderTarget = uint8_t(std::lrint(255.0 * m_slider));
}

// ---------------------------------------------------------------------------------------------
// The state: a header, then each part as plain data. The CPU's pointers (its bus, its code) are
// put back after a load.

namespace {
constexpr uint8_t kStateTag[4] = {'H', 'R', 'B', 1};

template <typename T> void put(std::vector<uint8_t> &v, const T &t)
{
	const auto *p = reinterpret_cast<const uint8_t *>(&t);
	v.insert(v.end(), p, p + sizeof(T));
}
template <typename T> void get(const uint8_t *&p, T &t)
{
	std::memcpy(static_cast<void *>(&t), p, sizeof(T));
	p += sizeof(T);
}
} // namespace

size_t Board::stateSize()
{
	return 4 + sizeof(uint32_t) + sizeof(I8031) + sizeof(Dm3ag::State) + kRamSize + sizeof(Hd44780) + 2 + 8 + 2 + sizeof(double) + 1 + sizeof(int) +
	       1 + sizeof(int) + sizeof(uint64_t) + sizeof(int) + sizeof(uint64_t) + 1;
}

void Board::saveState(std::vector<uint8_t> &v) const
{
	v.clear();
	v.insert(v.end(), kStateTag, kStateTag + 4);
	put(v, uint32_t(stateSize()));
	put(v, m_cpu);
	put(v, m_dm3ag.state());
	v.insert(v.end(), m_sram.begin(), m_sram.end());
	put(v, m_lcd);
	put(v, m_leds);
	put(v, m_columns);
	v.insert(v.end(), m_matrix.begin(), m_matrix.end());
	put(v, m_sliderCode);
	put(v, m_piezoCode);
	put(v, m_slider);
	put(v, m_sliderTarget);
	put(v, m_sliderClock);
	put(v, uint8_t(m_footswitch));
	put(v, m_frameCycles);
	put(v, m_cycleTarget);
	put(v, m_rxBits);
	put(v, m_rxStart);
	put(v, m_rxByte);
}

const uint8_t *Board::ramIn(const std::vector<uint8_t> &state)
{
	if (state.size() < stateSize() || std::memcmp(state.data(), kStateTag, 4) != 0)
		return nullptr;
	return state.data() + 4 + sizeof(uint32_t) + sizeof(I8031) + sizeof(Dm3ag::State);
}

bool Board::loadState(const uint8_t *data, size_t size)
{
	if (size != stateSize() || std::memcmp(data, kStateTag, 4) != 0)
		return false;
	const uint8_t *p = data + 4;
	uint32_t n = 0;
	get(p, n);
	if (n != stateSize())
		return false;
	get(p, m_cpu);
	m_cpu.setBus(this);
	m_cpu.setCode(m_rom.data());
	m_cpu.loaded();
	Dm3ag::State s{};
	get(p, s);
	m_dm3ag.setState(s);
	std::memcpy(m_sram.data(), p, kRamSize);
	p += kRamSize;
	get(p, m_lcd);
	get(p, m_leds);
	get(p, m_columns);
	std::memcpy(m_matrix.data(), p, m_matrix.size());
	p += m_matrix.size();
	get(p, m_sliderCode);
	get(p, m_piezoCode);
	get(p, m_slider);
	get(p, m_sliderTarget);
	get(p, m_sliderClock);
	uint8_t fs = 0;
	get(p, fs);
	m_footswitch = fs != 0;
	get(p, m_frameCycles);
	get(p, m_cycleTarget);
	get(p, m_rxBits);
	get(p, m_rxStart);
	get(p, m_rxByte);
	// a damaged state: the times to run to and the slider's place, sane
	const uint64_t now = m_cpu.cycles();
	if (m_cycleTarget > now + 1000 || m_cycleTarget + 1000 < now)
		m_cycleTarget = now;
	if (m_rxStart > now || now - m_rxStart > 1 << 30)
		m_rxBits = 0;
	m_frameCycles = std::clamp(m_frameCycles, 0, 5);
	m_sliderClock = std::clamp(m_sliderClock, 0, int(kFrameRate / 1000));
	if (!(m_slider >= 0 && m_slider <= 1))
		m_slider = 0.5;
	m_midiIn.clear();
	m_midiOut.clear();
	return true;
}

} // namespace hr16
