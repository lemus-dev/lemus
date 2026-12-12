#include "board.h"

#include <cstring>

namespace vortex {

namespace {
// The 16-detent knobs read as a Gray code on A, B, E, F (bits 0-3, open = 1). The firmware's table
// at program memory 02F0h (page 0) turns a reading into a detent; this is its inverse.
constexpr uint8_t kDetentCode[16] = {0xF, 0xB, 0xA, 0xE, 0xC, 0x8, 0x0, 0x4, 0x6, 0x2, 0x3, 0x7, 0x5, 0x1, 0x9, 0xD};
// The expression pedal's pot: its ring is fed from the TLC549's 5 V through R17 (150 R). The owner's
// manual names no pedal; 10K is an assumption (docs/research.md).
constexpr double kPedalOhms = 10000.0;
// A 93C66 write's programming time (tWP, 10 ms at most): 5 ms, in frames.
constexpr int kEepromWriteFrames = int(0.005 * kSampleRate);
// The codec's calibration after reset (CS4216 data sheet): 194 frames, ADC data zero and ADV low.
constexpr int kCalibrationFrames = 194;
} // namespace

uint16_t Cs4216Port::statusA() const
{
	// bits 17-24: reserved (0), 0, ADV, LCL, RCL; 25-28 ER3-0 (no error); 29-32 Ver3-0 = 0001 (rev B/C)
	uint16_t s = 0x0001;
	if (calibrate == 0) s |= 0x0400;
	if (clipL) s |= 0x0200;
	if (clipR) s |= 0x0100;
	return s;
}

uint16_t Cs4216Port::statusB() const
{
	// bits 49-60 are reserved ("can be 0 or 1"); the firmware's power-on test (page 0, 0156h)
	// requires 53-60 to read 0001 0000, so bit 56 is set. 61-64: DI1 (grounded), DI2 (= DO2), DI3/DI4
	// (mode pins in SM3) read as 0.
	return uint16_t(0x0100 | (do2() ? 4 : 0));
}

bool Board::checkRom(const std::vector<uint8_t> &rom)
{
	// a boot page at 0: its length byte (fourth) asks for the full 1024 words, and its first word is a
	// jump (18xxxx)
	return rom.size() == kRomSize && rom[3] == 0x7f && rom[0] == 0x18;
}

Board::Board(std::vector<uint8_t> rom) : m_rom(std::move(rom)), m_cpu(*this), m_dram(kDramWords, 0)
{
	m_rom.resize(kRomSize, 0xff);
	m_ee.mem.fill(0xffff); // erased
	powerOn();
}

void Board::powerOn()
{
	// RESET/ clears U2 (CODEC RST/ low: the codec in reset, EPROM A12/A14/A15 low). U23/U24 have no
	// reset; the firmware writes them at once.
	m_u2 = 0;
	m_codec = Cs4216Port{};
	m_display = 0xffff;
	m_ee.cs = m_ee.clk = false;
	m_ee.phase = 0;
	m_ee.driving = false;
	m_ee.writeEnabled = false;
	m_adc = Tlc549{};
	m_cycleBase = m_cpu.cycles();
	m_cpu.reset();
}

uint8_t Board::eprom(uint32_t addr) const
{
	const uint32_t a = ((m_u2 >> 6) & 1u) << 15 | ((m_u2 >> 2) & 1u) << 14 | (addr & 0x2000) |
	                   ((m_u2 >> 1) & 1u) << 12 | (addr & 0x0fff);
	return m_rom[a];
}

uint8_t Board::bootRead(uint32_t addr)
{
	// A13-A0 on the address bus (the page's upper bits go out on D23-D22, which go nowhere); CE = A12
	if (addr & 0x1000) return 0xff;
	return eprom(addr);
}

bool Board::serialData() const
{
	bool v = true; // R16 pulls the line up when neither drives it
	if (m_ee.driving) v = v && m_ee.doLevel;
	if (!m_adc.cs) v = v && m_adc.doLevel();
	return v;
}

uint16_t Board::muxRead(bool sel) const
{
	// U3 (D0-D3), U4 (D4-D7), U29 (D8-D11), 74HC257s with SEL = A10; switches close to ground
	auto open = [&](Switch s) { return m_switch[size_t(s)] ? 0u : 1u; };
	uint32_t v;
	if (!sel) {
		v = kDetentCode[m_knob[kValue]];
		v |= ((m_display >> 14) & 1u) << 4; // DIAG, looped back from U23
		v |= open(kPresetReg) << 5;
		v |= open(kAB) << 6;
		v |= open(kFootTap) << 7;
		// PEDAL_THERE: J4's switch grounds it with no plug in (the service manual's switch test shows
		// "A", a pedal connected, only with one plugged in)
		v |= (m_pedalPresent ? 1u : 0u) << 8;
		v |= open(kPedalButton) << 9;
		v |= open(kClear) << 10;
		v |= open(kStore) << 11;
	} else {
		v = kDetentCode[m_knob[kProgram]];
		v |= open(kFootAB) << 4;
		v |= open(kFootBypass) << 5;
		v |= open(kFootStep) << 6;
		v |= (serialData() ? 1u : 0u) << 7;
		v |= uint32_t(kDetentCode[m_knob[kParameter]]) << 8;
	}
	return uint16_t(v); // D12-D15 not driven
}

uint16_t Board::busRead(uint32_t addr)
{
	if (!(addr & 0x1000)) return eprom(addr); // D8-D15 undriven
	if (!(addr & 0x0800)) return m_dram[m_dramAddr];
	return muxRead((addr & 0x0400) != 0);
}

void Board::latchWrite(int n, bool v)
{
	const uint8_t old = m_u2;
	m_u2 = uint8_t(v ? (m_u2 | (1u << n)) : (m_u2 & ~(1u << n)));
	const uint8_t rose = uint8_t(m_u2 & ~old), fell = uint8_t(old & ~m_u2);
	// the 93C66: CS = Q6, SK = Q4, DI = Q3
	if (rose & 0x40) m_ee.select(true);
	if (fell & 0x40) m_ee.select(false);
	if ((rose & 0x10) && m_ee.cs) m_ee.clock((m_u2 & 0x08) != 0);
	// the TLC549: CS/ = Q5, I/O CLOCK = Q4 (EEPCLK, shared with the 93C66's SK: the firmware clocks
	// the pedal's 8 bits on it; the drawing's line could be read as EEPCS_A15)
	if (fell & 0x20) {
		m_adc.cs = false;
		m_adc.shift = m_adc.sample; // the last conversion's MSB is on DO
		m_adc.bit = 0;
	}
	if ((fell & 0x10) && !m_adc.cs) {
		m_adc.shift = uint8_t(m_adc.shift << 1); // the next bit, on the falling edge
		if (++m_adc.bit == 8) m_adc.sample = m_pedalCode; // the 8th edge starts a conversion
	}
	if (rose & 0x20) m_adc.cs = true;
	// the codec: RST/ = Q7
	if (fell & 0x80) m_codec.inReset = true;
	if (rose & 0x80) {
		m_codec.inReset = false;
		m_codec.calibrate = kCalibrationFrames;
	}
}

void Board::busWrite(uint32_t addr, uint16_t data)
{
	if (!(addr & 0x1000)) return; // the EPROM
	switch ((addr >> 10) & 3) {
	case 0: m_dramAddr = data; break;           // ADDR_WR/: U13 rows D0-D7, U12 columns D8-D15
	case 1: m_dram[m_dramAddr] = data; break;   // DRAM_WR/
	case 2: displayWrite(data); break;          // REG_WR0/: U24, U23
	case 3: latchWrite(int((addr >> 7) & 7), (addr & 0x40) != 0); break; // REG_WR1/: U2
	}
}

uint16_t Board::dmRead(uint32_t addr) { return busRead(addr); }
void Board::dmWrite(uint32_t addr, uint16_t data) { busWrite(addr, data); }
uint32_t Board::pmRead(uint32_t addr) { return uint32_t(busRead(addr)) << 8; } // D7-D0 undriven
void Board::pmWrite(uint32_t addr, uint32_t data) { busWrite(addr, uint16_t(data >> 8)); }

void Board::setPedal(bool present, double position)
{
	m_pedalPresent = present;
	if (!present) {
		m_pedalCode = 0; // the tip's switch grounds AIN's path with no plug
		return;
	}
	position = position < 0 ? 0 : position > 1 ? 1 : position;
	const double v = position * kPedalOhms / (kPedalOhms + 150.0);
	const int code = int(v * 256.0);
	m_pedalCode = uint8_t(code > 255 ? 255 : code);
}

// ---------------------------------------------------------------- 93C66 (256 x 16)

void Board::Eeprom93c66::select(bool on)
{
	cs = on;
	phase = 0;
	bits = 0;
	shift = 0;
	if (on) {
		// after a write, a select shows ready (high) or busy (low) on DO until the start bit
		driving = true;
		doLevel = busyFrames == 0;
	} else {
		driving = false;
	}
}

void Board::Eeprom93c66::clock(bool di)
{
	switch (phase) {
	case 0: // waiting for the start bit
		if (di) {
			phase = 1;
			bits = 0;
			shift = 0;
			driving = false;
		}
		break;
	case 1: // opcode (2) and address (8)
		shift = (shift << 1) | (di ? 1u : 0u);
		if (++bits == 10) {
			op = int(shift >> 8);
			addr = uint8_t(shift);
			if (op == 2) { // READ: a dummy 0, then D15 first
				phase = 2;
				out = mem[addr];
				outBits = 0;
				driving = true;
				doLevel = false;
			} else if (op == 1) { // WRITE
				phase = 3;
				bits = 0;
				shift = 0;
			} else if (op == 3) { // ERASE
				if (writeEnabled && busyFrames == 0) {
					mem[addr] = 0xffff;
					busyFrames = kEepromWriteFrames;
				}
				phase = 4;
			} else { // 00: EWEN 11, EWDS 00, ERAL 10, WRAL 01
				const int sub = addr >> 6;
				if (sub == 3) writeEnabled = true;
				else if (sub == 0) writeEnabled = false;
				else if (sub == 2) {
					if (writeEnabled) {
						mem.fill(0xffff);
						busyFrames = kEepromWriteFrames;
					}
				} else if (sub == 1) {
					phase = 5; // WRAL: 16 data bits
					bits = 0;
					shift = 0;
					return;
				}
				phase = 4;
			}
		}
		break;
	case 2: // READ: shifting out (sequential reads run on to the next word)
		doLevel = (out & 0x8000) != 0;
		out = uint16_t(out << 1);
		if (++outBits == 16) {
			outBits = 0;
			addr = uint8_t(addr + 1);
			out = mem[addr];
		}
		break;
	case 3:
	case 5:
		shift = (shift << 1) | (di ? 1u : 0u);
		if (++bits == 16) {
			if (writeEnabled && busyFrames == 0) {
				if (phase == 3) mem[addr] = uint16_t(shift);
				else mem.fill(uint16_t(shift));
				busyFrames = kEepromWriteFrames;
			}
			phase = 4;
		}
		break;
	default: break;
	}
}

// ---------------------------------------------------------------- frames

void Board::litFor(uint16_t d, float share)
{
	const bool msd = !((d >> 10) & 1), lsd = !((d >> 9) & 1); // Q3 (D10) and Q2 (D9) conduct when low
	for (int digit = 0; digit < 2; ++digit) {
		if (!(digit == 0 ? msd : lsd)) continue;
		for (int s = 0; s < 8; ++s)
			if (!((d >> s) & 1)) m_lit[digit][s] += share; // segments sink through 270 R when low
	}
	m_lit[0][7] = 0.0f; // the MSD's dp pin is not connected (DISP1 pin 4); its line lights D1
	// D2 and D3: anodes on the MSD and LSD commons, cathodes together on A/B_DISP (U23 Q3, R34).
	// D3 is A: the firmware lights it with the relay at rest, as the service manual's relay test
	// lights A with A/B let go
	const bool abLow = !((d >> 8) & 1);
	if (lsd && abLow) m_lamp[kLampA] += share;
	if (msd && abLow) m_lamp[kLampB] += share;
	if (msd && !((d >> 7) & 1)) m_lamp[kLampValue] += share;
	if (!((d >> 11) & 1)) m_lamp[kLampRegister] += share;
	if ((d >> 12) & 1) m_lamp[kLampPedal] += share;
	if ((d >> 13) & 1) m_lamp[kLampLevel] += share;
}

// The latch as the eye sees it: each value for the cycles it stood, not one look a frame (the
// firmware multiplexes inside a frame in places, the diagnostics' tests among them).
void Board::displayWrite(uint16_t data)
{
	const uint64_t now = m_cpu.cycles();
	const uint64_t at = now > m_cycleBase ? now - m_cycleBase : 0;
	if (at > m_dispAt) {
		litFor(m_display, float(at - m_dispAt) / float(kCyclesPerFrame));
		m_dispAt = at;
	}
	// the MSD's turn starting is a scan cycle's start: takeLit measures up to the last one, so each
	// reading is over whole cycles, whenever it is taken
	if (((m_display >> 10) & 1) && !((data >> 10) & 1)) {
		std::memcpy(m_cutLit, m_lit, sizeof m_lit);
		std::memcpy(m_cutLamp, m_lamp, sizeof m_lamp);
		m_cutFrames = m_litFrames + double(m_dispAt) / kCyclesPerFrame;
		m_scanFrames = m_cutFrames - m_lastCut;
		m_lastCut = m_cutFrames;
	}
	m_display = data;
}

void Board::accumulateLit()
{
	if (m_dispAt < kCyclesPerFrame)
		litFor(m_display, float(kCyclesPerFrame - m_dispAt) / float(kCyclesPerFrame));
	m_dispAt = 0;
	if (m_codec.inReset || !m_codec.do1()) m_lamp[kLampOverload] += 1.0f; // DO pins low in reset
	++m_litFrames;
}

void Board::takeLit(float segments[2][8], float lamps[kLampCount])
{
	// up to the last scan cycle's start, the rest carried over; with no scan since (the display
	// test's every segment at once, one digit held, the display dark), all of it
	const bool cut = m_cutFrames > 0 && m_litFrames - m_cutFrames < 1.5 * m_scanFrames;
	const double frames = cut ? m_cutFrames : m_litFrames;
	const float k = frames > 0 ? float(1.0 / frames) : 0.0f;
	for (int d = 0; d < 2; ++d)
		for (int s = 0; s < 8; ++s) {
			const float upTo = cut ? m_cutLit[d][s] : m_lit[d][s];
			segments[d][s] = upTo * k;
			m_lit[d][s] -= upTo;
		}
	for (int i = 0; i < kLampCount; ++i) {
		const float upTo = cut ? m_cutLamp[i] : m_lamp[i];
		lamps[i] = upTo * k;
		m_lamp[i] -= upTo;
	}
	m_litFrames -= frames;
	m_lastCut -= frames;
	m_cutFrames = 0;
}

void Board::runFrame(int16_t adcL, int16_t adcR, int16_t &dacL, int16_t &dacR)
{
	const uint64_t base = m_cycleBase;
	if (m_codec.inReset) {
		// SCLK and SSYNC held low: no serial words, no edges
		m_cpu.run(base + kCyclesPerFrame);
		dacL = dacR = 0;
	} else {
		const bool calibrating = m_codec.calibrate > 0;
		const uint16_t rx[4] = {uint16_t(calibrating ? 0 : adcL), m_codec.statusA(),
		                        uint16_t(calibrating ? 0 : adcR), m_codec.statusB()};
		const uint16_t finished = m_codec.statusB(); // the last frame's word B
		for (int k = 0; k < 4; ++k) {
			m_cpu.run(base + uint64_t(k * kCyclesPerWord));
			const uint16_t in = k == 0 ? finished : rx[k - 1];
			m_txWord[k] = m_cpu.serialWord(k < 2, in);
		}
		m_cpu.run(base + kCyclesPerFrame);
		// the codec latches the DSP's words as they end; status B's DI2 follows DO2 from the next frame
		m_codec.dacL = m_txWord[0];
		m_codec.ctrlA = m_txWord[1];
		m_codec.dacR = m_txWord[2];
		m_codec.ctrlB = m_txWord[3];
		if (m_codec.calibrate > 0) --m_codec.calibrate;
		const bool out = !calibrating && !m_codec.mute();
		dacL = out ? int16_t(m_codec.dacL) : 0;
		dacR = out ? int16_t(m_codec.dacR) : 0;
	}
	m_cycleBase = base + kCyclesPerFrame;
	if (m_ee.busyFrames > 0 && --m_ee.busyFrames == 0 && m_ee.cs && m_ee.driving) m_ee.doLevel = true;
	accumulateLit();
	++m_frames;
}

void Board::runSilent(int frames)
{
	int16_t l, r;
	for (int i = 0; i < frames; ++i) runFrame(0, 0, l, r);
}

// ---------------------------------------------------------------- state

// The whole board: the DSP (its own memories and registers), the DRAM, the latches, the 93C66, the
// TLC549, the codec's side and the knobs' detents as the firmware last read them (a load at
// other detents would read as a turn). The switches are the panel's, the host's to set.
namespace {
constexpr uint32_t kBoardTag = 0x56525458; // "VRTX"
constexpr uint32_t kBoardVersion = 1;
} // namespace

std::vector<uint8_t> Board::saveState() const
{
	std::vector<uint8_t> v;
	saveState(v);
	return v;
}

void Board::saveState(std::vector<uint8_t> &v) const
{
	v.clear();
	auto put = [&](const void *p, size_t n) {
		const auto *b = static_cast<const uint8_t *>(p);
		v.insert(v.end(), b, b + n);
	};
	uint32_t cpuSize = 0;
	put(&kBoardTag, 4);
	put(&kBoardVersion, 4);
	put(&cpuSize, 4);
	const size_t cpuAt = v.size();
	m_cpu.saveState(v);
	cpuSize = uint32_t(v.size() - cpuAt);
	std::memcpy(v.data() + cpuAt - 4, &cpuSize, 4);
	put(m_dram.data(), m_dram.size() * 2);
	put(&m_dramAddr, sizeof m_dramAddr);
	put(&m_display, sizeof m_display);
	put(&m_u2, sizeof m_u2);
	put(&m_ee, sizeof m_ee);
	put(&m_adc, sizeof m_adc);
	put(&m_codec, sizeof m_codec);
	put(m_txWord, sizeof m_txWord);
	put(&m_frames, sizeof m_frames);
	put(&m_cycleBase, sizeof m_cycleBase);
	put(m_knob.data(), sizeof(int) * m_knob.size());
}

bool Board::loadState(const std::vector<uint8_t> &s)
{
	const uint8_t *p = s.data(), *end = s.data() + s.size();
	auto get = [&](void *dst, size_t n) {
		if (size_t(end - p) < n)
			return false;
		std::memcpy(dst, p, n);
		p += n;
		return true;
	};
	uint32_t tag = 0, version = 0, cpuSize = 0;
	if (!get(&tag, 4) || tag != kBoardTag || !get(&version, 4) || version != kBoardVersion || !get(&cpuSize, 4) ||
	    size_t(end - p) < cpuSize)
		return false;
	// into copies first: a short or foreign state leaves the board as it was
	const uint8_t *cpuData = p;
	p += cpuSize;
	std::vector<uint16_t> dram(m_dram.size());
	uint16_t dramAddr = 0, display = 0;
	uint8_t u2 = 0;
	Eeprom93c66 ee;
	Tlc549 adc;
	Cs4216Port codec;
	uint16_t tx[4];
	uint64_t frames = 0, cycleBase = 0;
	std::array<int, kKnobCount> knob{};
	if (!get(dram.data(), dram.size() * 2) || !get(&dramAddr, sizeof dramAddr) || !get(&display, sizeof display) ||
	    !get(&u2, sizeof u2) || !get(&ee, sizeof ee) || !get(&adc, sizeof adc) || !get(&codec, sizeof codec) ||
	    !get(tx, sizeof tx) || !get(&frames, sizeof frames) || !get(&cycleBase, sizeof cycleBase) ||
	    !get(knob.data(), sizeof(int) * knob.size()))
		return false;
	if (!m_cpu.loadState(cpuData, cpuSize))
		return false;
	m_dram = std::move(dram);
	m_dramAddr = dramAddr;
	m_display = display;
	m_u2 = u2;
	m_ee = ee;
	m_adc = adc;
	m_codec = codec;
	std::memcpy(m_txWord, tx, sizeof tx);
	m_frames = frames;
	m_cycleBase = cycleBase;
	for (auto &k : knob)
		k &= 15;
	m_knob = knob;
	return true;
}

} // namespace vortex
