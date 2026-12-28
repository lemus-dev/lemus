#include "board.h"
#include "stateio.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace h3000 {

namespace {

constexpr int kBrainSlot = 0;   // the global bus cycle the brain gets (BRAINTIME); docs/firmware.md
constexpr int kHalfPeriod = kCyclesPerSample / 2;
constexpr int kFixedStrobeRight = kHalfPeriod * kClk1PerCycle; // CLK1 ticks
constexpr int kLatchDelay = 18; // U193/U194's 0.5 us (10K, 100 pF), in CLK1 ticks
constexpr int kDeglitch = 147;  // their 4 us (8.8K, 1 nF): the track/hold's hold, in CLK1 ticks
constexpr int kNmiDivider = 64; // CLK1KS: CLK1S through U144 (HC4040); docs/firmware.md

// Our own PEL boot loader (the S288 pairs U113/U114 are not dumped), from the technical
// reference's description and the brain's load routine (docs/firmware.md, "PEL loading"): after
// RESET TO PELS, read the host address (PEL select in bits 15-12, program address in 11-0) and
// data; if the select is this PEL's number, TBLW the word. Then BIOZ ENABLE (BIO held low) keeps
// every PEL waiting for the next word; without it the PELs start the program at 800h.
void bootRom(int pel, uint16_t out[Tms32010::kBootWords])
{
	const uint16_t code[] = {
		0x4500,                  // 000 IN   0,PA5    host address
		0x4601,                  // 001 IN   1,PA6    host data
		0x6600,                  // 002 ZALS 0
		0x5c02,                  // 003 SACH 2,4      the PEL select
		uint16_t(0x7e00 | pel),  // 004 LACK pel
		0x1002,                  // 005 SUB  2
		0xfe00, 0x000a,          // 006 BNZ  00Ah
		0x6600,                  // 008 ZALS 0
		0x7d01,                  // 009 TBLW 1
		0xf600, 0x000a,          // 00A BIOZ 00Ah     loading: wait for the next word
		0xf900, 0x0800,          // 00C B    800h     running
	};
	constexpr int n = int(sizeof(code) / sizeof(code[0]));
	for (int i = 0; i < Tms32010::kBootWords; ++i)
		out[i] = i < n ? code[i] : 0x7f80; // NOP
}

} // namespace

class Board::PelBus : public Tms32010::Bus {
public:
	PelBus(Board &b) : m_b(b) {}
	uint16_t in(int port) override { return m_b.busRead(port, m_b.m_t); }
	void out(int port, uint16_t v) override { m_b.busWrite(port, v, m_b.m_t); }
	bool bioLow() override { return m_b.m_biozLatched || m_b.m_t < kHalfPeriod; }

private:
	Board &m_b;
};

// ---- LCD ----

Lcd::Lcd()
{
	std::fill(std::begin(ddram), std::end(ddram), uint8_t(' '));
}

void Lcd::write(bool rs, uint8_t v)
{
	auto fetch = [this] { dr = cgMode ? cgram[addr & 0x3f] : ddram[addr & 0x7f]; };
	if (rs) {
		if (cgMode)
			cgram[addr & 0x3f] = v;
		else
			ddram[addr & 0x7f] = v;
		dr = v;
		step(incr ? 1 : -1);
		return;
	}
	if (v & 0x80) {
		cgMode = false;
		addr = v & 0x7f;
		fetch();
	} else if (v & 0x40) {
		cgMode = true;
		addr = v & 0x3f;
		fetch();
	} else if (v & 0x20) {
		twoLines = (v & 0x08) != 0; // function set (the interface width and font don't matter here)
	} else if (v & 0x10) {
		// cursor or display shift: a cursor shift moves the address and loads the data register
		if (!(v & 0x08)) {
			step((v & 0x04) ? 1 : -1);
			fetch();
		}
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

uint8_t Lcd::read(bool rs)
{
	if (!rs)
		return uint8_t(addr & 0x7f); // never busy: the brain is slow enough
	const uint8_t v = dr;
	step(incr ? 1 : -1);
	dr = cgMode ? cgram[addr & 0x3f] : ddram[addr & 0x7f];
	return v;
}

void Lcd::step(int d)
{
	if (cgMode) {
		addr = (addr + d) & 0x3f;
		return;
	}
	if (twoLines) {
		if (d > 0)
			addr = addr == 0x27 ? 0x40 : addr == 0x67 ? 0x00 : (addr + 1) & 0x7f;
		else
			addr = addr == 0x40 ? 0x27 : addr == 0x00 ? 0x67 : (addr - 1) & 0x7f;
	} else
		addr = d > 0 ? (addr >= 0x4f ? 0 : addr + 1) : (addr == 0 ? 0x4f : addr - 1);
}

void Lcd::line(int n, uint8_t out[kLcdColumns]) const
{
	for (int i = 0; i < kLcdColumns; ++i)
		out[i] = ddram[(n ? 0x40 : 0) + i];
}

std::string Lcd::text(int n) const
{
	uint8_t l[kLcdColumns];
	line(n, l);
	std::string s;
	for (uint8_t c : l)
		s += (c >= 0x20 && c < 0x7f) ? char(c) : '#';
	return s;
}

// ---- 68A50 ----

void Acia::write(int rs, uint8_t v)
{
	if (rs == 0) {
		if ((v & 3) == 3) { // master reset
			rxFull = false;
			status = 0x02;
		}
		control = v;
	} else
		out.push_back(v);
}

uint8_t Acia::read(int rs)
{
	if (rs == 0) {
		uint8_t s = 0x02; // TDRE: transmits at once
		if (rxFull)
			s |= 0x01;
		if (irq())
			s |= 0x80;
		return s;
	}
	rxFull = false;
	return rx;
}

void Acia::tick(int cycles)
{
	if (rxTimer > 0)
		rxTimer -= cycles;
	if (rxTimer <= 0 && !rxFull && !in.empty() && (control & 3) != 3) {
		rx = in.front();
		in.pop_front();
		rxFull = true;
		rxTimer = 360; // ten bits in E cycles: BRAIN CLK / 9 / 16 = 31.85 kbaud (digital-notes)
	}
}

// ---- Board ----

bool Board::checkOs(const std::vector<uint8_t> &rom)
{
	return rom.size() == 0x10000 && rom[0] == 0xaa && rom[1] == 0x55 && rom[0x7ffe] == 0x84 && rom[0x7fff] == 0x00;
}

Board::Board(Roms roms) : m_roms(std::move(roms)), m_cpu(*this), m_delay(0x10000)
{
	m_acia.out.reserve(4096); // over a second of MIDI at 31,250 baud: the audio thread doesn't grow it
	m_dacEvents.reserve(2 * kCyclesPerSample * kClk1PerCycle); // a load a CLK1 tick in both channels, the most
	m_nvram.fill(0xff); // as found erased; the OS formats what it needs
	for (int i = 0; i < 3; ++i) {
		m_pelBus[size_t(i)] = std::make_unique<PelBus>(*this);
		m_pel[size_t(i)] = std::make_unique<Tms32010>(*m_pelBus[size_t(i)]);
		uint16_t boot[Tms32010::kBootWords];
		bootRom(i + 1, boot);
		m_pel[size_t(i)]->setBootRom(boot);
	}
	m_cpu.setRom(0x8400, m_roms.os.data() + 0x400);
}

Board::~Board() = default;

void Board::powerOn()
{
	m_sram.fill(0);
	m_page = 0;
	m_latch259 = 0;
	m_pelReset = true;
	m_biozLatched = false;
	m_brainPending = false;
	m_addrStat = m_dataStat = true;
	m_lcdE = false;
	m_lcd = Lcd();
	m_flags = 0;
	m_pelFirq = false;
	m_nmiLine = false;
	m_brainT = 0;
	for (auto &p : m_pel)
		p->reset();
	m_cpu.reset();
	updateIrq();
}

void Board::setKey(int column, int row, bool down)
{
	uint8_t &g = m_keyRows[size_t(column & 7)];
	const uint8_t m = uint8_t(1u << (row & 7));
	g = down ? uint8_t(g | m) : uint8_t(g & ~m);
}

std::vector<uint8_t> Board::takeMidiOut()
{
	std::vector<uint8_t> v;
	v.swap(m_acia.out);
	return v;
}

std::vector<Board::Unknown> Board::unknownAccesses() const
{
	return m_unknown;
}

void Board::noteUnknown(uint16_t a, bool write)
{
	for (auto &u : m_unknown)
		if (u.addr == a && u.write == write) {
			++u.count;
			return;
		}
	m_unknown.push_back({a, write, 1, m_cpu.pc()});
	if (std::getenv("H3000_TRACE")) {
		std::fprintf(stderr, "unknown %c %04X pc %04X x %04X y %04X d %04X s %04X stack", write ? 'W' : 'R', a, m_cpu.pc(),
		             m_cpu.x(), m_cpu.y(), m_cpu.d(), m_cpu.s());
		for (int k = 0; k < 16; ++k)
			std::fprintf(stderr, " %02X", m_sram[(m_cpu.s() + k) & 0x1fff]);
		std::fprintf(stderr, "\n");
	}
}

void Board::updateIrq()
{
	m_cpu.setInput(M6809::IRQ, m_acia.irq() || (m_flags & 1));
	m_cpu.setInput(M6809::FIRQ, m_pelFirq);
	m_cpu.setInput(M6809::NMI, m_nmiLine);
	const bool pelInt = !(m_flags & 0x80);
	for (auto &p : m_pel)
		p->setInt(pelInt);
}

// ---- the brain's bus ----

uint8_t Board::read(uint16_t a)
{
	if (a < 0x4000)
		return windowRead(a);
	if (a < 0x6000) {
		noteUnknown(a, false);
		return 0xff;
	}
	if (a < 0x8000)
		return m_sram[a & 0x1fff];
	if (a < 0x8400)
		return ioRead(a);
	return m_roms.os[a - 0x8000];
}

void Board::write(uint16_t a, uint8_t v)
{
	if (a < 0x4000)
		windowWrite(a, v);
	else if (a < 0x6000)
		noteUnknown(a, true);
	else if (a < 0x8000)
		m_sram[a & 0x1fff] = v;
	else if (a < 0x8400)
		ioWrite(a, v);
}

uint8_t Board::windowRead(uint16_t a)
{
	const uint8_t p = m_page;
	if (!(p & 0x80)) {
		if (p & 0x40)
			return 0xff;
		const auto &rom = m_roms.app[size_t((p >> 4) & 3)];
		if (rom.empty())
			return 0xff;
		return rom[(size_t(p & 0x0f) * 0x4000 + (a & 0x3fff)) % rom.size()];
	}
	switch (p & 0xe0) {
	case 0xa0: return m_nvram[a & 0x1fff];
	case 0xe0: return m_roms.os[size_t(p & 3) * 0x4000 + (a & 0x3fff)];
	case 0xc0: return 0xff; // nothing fitted: the module scan (894Bh) finds no AA55h there
	default: noteUnknown(uint16_t(0xf000 | p), false); return 0xff;
	}
}

void Board::windowWrite(uint16_t a, uint8_t v)
{
	const uint8_t p = m_page;
	switch (p & 0xe0) {
	case 0xa0: m_nvram[a & 0x1fff] = v; return;
	case 0x80:
		// The host interface (U75-U78): the even byte latches the address, the PEL select and the
		// high data byte (MD); the odd byte the data word.
		if (!(a & 1)) {
			m_hostAddr = uint16_t(((p & 0x0f) << 12) | ((a >> 1) & 0x0fff));
			m_md = v;
			m_addrStat = false;
		} else {
			m_hostData = uint16_t((m_md << 8) | v);
			m_dataStat = false;
		}
		return;
	default:
		if (!(p & 0x80) || (p & 0xe0) == 0xe0)
			return; // an EPROM: the copy at FB32h runs into page 0 on its way
		noteUnknown(uint16_t(0xf100 | p), true);
		return;
	}
}

// U63 latches RS (BA1) and R/W at the start of an access; U223 sets E to NOT BA0 at its end
// (digital-notes): an even address raises E, the odd one after it does the transfer as E falls.
void Board::lcdAccess(uint16_t a, bool write, uint8_t &v)
{
	m_lcdRs = (a >> 1) & 1;
	const bool wasE = m_lcdE;
	m_lcdE = !(a & 1);
	if (!wasE) {
		if (!write)
			v = 0xff;
		return;
	}
	if (write)
		m_lcd.write(m_lcdRs, v);
	else
		v = m_lcd.read(m_lcdRs);
}

uint8_t Board::ioRead(uint16_t a)
{
	if (a >= 0x8200) {
		if ((a & 0xfffe) == 0x8300) {
			const uint8_t v = m_acia.read(a & 1);
			updateIrq();
			return v;
		}
		noteUnknown(a, false);
		return 0xff;
	}
	a &= 0x80ff;
	switch ((a >> 5) & 7) {
	case 0: // brain port: a read of the odd byte asks for a global bus read
		if (a & 1) {
			m_brainPort = (a >> 1) & 7;
			m_brainRead = true;
			m_brainPending = true;
		}
		return 0xff;
	case 2:
		switch (a & 0x1f) {
		case 0x10: return uint8_t(m_readBack >> 8);
		case 0x11: return uint8_t(m_readBack);
		case 0x13: return statusQuick();
		case 0x15: m_pelFirq = false; updateIrq(); return 0xff;
		case 0x12: return 0xff; // the page latch is write-only: CLR 8052h's dummy read
		case 0x16: {
			// U5: bits 0, 1, 4, 5 the matrix's sense lines (a key down pulls its line low while U9
			// drives its row); 2 BYPASS (S10, to ground, outside the matrix); 3 open; 6-7 the knob's
			// phases VOB, VOA (Gray code: the sequence 00, 01, 11, 10 is counter-clockwise, 94CFh's
			// table)
			uint8_t v = 0x3f;
			for (int c = 0; c < 6; ++c)
				if (m_column & (1 << c))
					v = uint8_t(v & ~(m_keyRows[size_t(c)] & 0x33));
			if (m_bypassKey)
				v = uint8_t(v & ~0x04);
			static constexpr uint8_t kGray[4] = {0x00, 0x40, 0xc0, 0x80};
			return uint8_t(v | kGray[m_knobPhase & 3]);
		}
		default: noteUnknown(a, false); return 0xff;
		}
	case 3: {
		uint8_t v = 0xff;
		lcdAccess(a, false, v);
		return v;
	}
	case 4: m_fastHand = a & 1; return 0xff;
	default: noteUnknown(a, false); return 0xff;
	}
}

void Board::ioWrite(uint16_t a, uint8_t v)
{
	if (a >= 0x8200) {
		if ((a & 0xfffe) == 0x8300) {
			m_acia.write(a & 1, v);
			updateIrq();
			return;
		}
		noteUnknown(a, true);
		return;
	}
	a &= 0x80ff;
	switch ((a >> 5) & 7) {
	case 0:
		if (!(a & 1))
			m_md = v;
		else {
			m_brainWord = uint16_t((m_md << 8) | v);
			m_brainPort = (a >> 1) & 7;
			m_brainRead = false;
			m_brainPending = true;
		}
		return;
	case 1:
		// U63 latches the MDAC's address (BA0-4), U64 the level; the MDAC loads when FADER STROBE
		// (U62 Q6) falls
		m_faderAddr = uint8_t(a & 0x1f);
		m_faderData = v;
		return;
	case 2:
		switch (a & 0x1f) {
		case 0x12: m_page = v; return;
		case 0x14: m_contrast = v & 0x3f; return; // ANGLE ENABLE: U3, the LCD's viewing angle
		case 0x17: m_column = v; return;
		case 0x15: m_pelFirq = false; updateIrq(); return;
		default: noteUnknown(a, true); return;
		}
	case 3: lcdAccess(a, true, v); return;
	case 4: m_fastHand = a & 1; return;
	case 5: latch259(a & 7, v & 1); return;
	default: noteUnknown(a, true); return;
	}
}

void Board::latch259(int bit, bool v)
{
	const uint8_t m = uint8_t(1u << bit);
	m_latch259Before = m_latch259;
	m_latch259 = v ? uint8_t(m_latch259 | m) : uint8_t(m_latch259 & ~m);
	m_nextClock = INT_MIN; // FREQ SELECT may have changed
	if (bit == 2 && !v && !m_pelReset) { // PEL RESET low clears U220: RESET TO PELS at once
		m_pelReset = true;
		for (auto &p : m_pel)
			p->reset();
	}
	if (bit == 6 && !v && (m_latch259Before & 0x40)) // FADER STROBE falls: the MDAC loads
		m_fader[m_faderAddr] = m_faderData;
	if (bit == 7 && !v && m_nmiLine) { // NMI RESET presets U213
		m_nmiLine = false;
		updateIrq();
	}
}

uint8_t Board::statusQuick() const
{
	uint8_t s = 0;
	if (m_flags & 1)
		s |= 0x80;
	if (m_addrStat)
		s |= 0x40;
	if (m_brainPending)
		s |= 0x20;
	if (m_pelFirq) // U216 pin 11 (U80 BD4)
		s |= 0x10;
	if (m_fastHand)
		s |= 0x08;
	if (m_dataStat)
		s |= 0x01;
	return s;
}

// ---- the global bus ----

uint16_t Board::statusWord(int t) const
{
	auto f = [this](int i) { return (m_flags >> i) & 1; };
	uint16_t s = 0;
	s |= uint16_t((t & 1) << 15); // CLK5*, odd/even
	s |= uint16_t(f(6) << 14 | f(4) << 13 | f(7) << 12 | f(5) << 11 | f(0) << 10 | f(2) << 9 | f(3) << 8);
	s |= uint16_t(f(1));
	// U81 (INTSH, sheet 10): GD7 DATA STAT, GD6 ADDRESS STAT, GD4 FASTHAND (U223 Q), GD1 the
	// PELFIRQ latch (U216 pin 11: set by a PEL, cleared by the brain at 8055h); GD5 (U81 pin 8) is
	// drawn open
	if (m_dataStat)
		s |= 0x0080;
	if (m_addrStat)
		s |= 0x0040;
	if (m_fastHand)
		s |= 0x0010;
	if (m_pelFirq)
		s |= 0x0002;
	if (m_fsynStat[0])
		s |= 0x0008;
	if (m_fsynStat[1])
		s |= 0x0004;
	return s;
}

uint16_t Board::busRead(int port, int t)
{
	if (trace) {
		++portCounts[size_t(m_who)][0][size_t(port)];
		accessAt[size_t(m_who)][size_t(port)][0][size_t(std::clamp(t, 0, 103))] = true;
	}
	switch (port) {
	case 0: return statusWord(t);
	case 1: case 2: case 3: return m_mail[size_t(port)];
	case 4: {
		if (t == m_readAt) // a second PEL on the same cycle: the same word, no second count
			return m_readWord;
		if (m_addrPending && t > m_addrAt) {
			m_delayAddr = m_addrNext;
			m_addrPending = false;
		}
		const uint16_t a = m_delayAddr++;
		const uint16_t v = m_wrValid && a == m_wrAddr ? m_wrOld : m_delay[a];
		m_wrValid = false;
		if (m_addrPending && t == m_addrAt) {
			m_delayAddr = m_addrNext;
			m_addrPending = false;
		}
		m_readAt = t;
		m_readWord = v;
		return v;
	}
	case 5: m_addrStat = true; return m_hostAddr;
	case 6: m_dataStat = true; return m_hostData;
	// READ ADC: the left in the first half (CLK1S high), the right in the second. The firmware says so:
	// the mono-in algorithms (Flanger, Reverb Factory, Ultra-Tap) read the first half's word, and the
	// manual draws them on the left input; Dual Shift's left input comes out on the left. (The net
	// names on CONVRTSH read the other way; docs/firmware.md, "Converters".)
	default: return uint16_t(m_adc[t < kHalfPeriod ? 0 : 1]);
	}
}

void Board::busWrite(int port, uint16_t v, int t)
{
	if (trace) {
		++portCounts[size_t(m_who)][1][size_t(port)];
		accessAt[size_t(m_who)][size_t(port)][1][size_t(std::clamp(t, 0, 103))] = true;
		lastWrite[size_t(m_who)][size_t(port)] = v;
	}
	switch (port) {
	case 0: extendedWrite(v, t); return;
	case 1: case 2: case 3: m_mail[size_t(port)] = v; return;
	// WRITE DELAY: a read-modify-write cycle. The latch takes the word it replaces, and the next
	// read, if it is of the same address, gets that word: Reverb Factory lays its delay lines end
	// to end and writes each line's head over the oldest word of the line before, then reads that
	// word as the earlier line's output (the address, the write and the read a cycle apart each).
	// Read back as the new word, every line was no delay at all, and the rooms had no reverb.
	case 4: {
		if (m_addrPending && t > m_addrAt) {
			m_delayAddr = m_addrNext;
			m_addrPending = false;
		}
		const uint16_t a = m_addrPending ? m_addrNext : m_delayAddr;
		m_wrOld = m_delay[a];
		m_wrAddr = a;
		m_wrValid = true;
		m_delay[a] = v;
		return;
	}
	case 5: m_dacLatch[0] = v; m_fsynStat[0] = false; return;
	case 6: m_dacLatch[1] = v; m_fsynStat[1] = false; return;
	// WRITE DELAY ADDRESS. A write sees it at once, but a read in the next cycle still gets the
	// old count's word: the firmware's taps are each a pair of words (the address and the one
	// after, for the interpolation), read one cycle and three cycles after the address write, and
	// the first word of the next tap is read in between. Read at once, a moving tap's pair was the
	// second word of one tap and the first of the next, and the output jumped between taps as its
	// fraction wrapped (the PAL that times the DRAM cycles isn't drawn).
	default:
		if (m_addrPending)
			m_delayAddr = m_addrNext;
		m_wrValid = false; // its read cycle reloads the latch
		m_addrNext = v;
		m_addrAt = t + 1;
		m_addrPending = true;
		return;
	}
}

void Board::extendedWrite(uint16_t v, int)
{
	switch (v >> 13) {
	case 1: m_fsynNext[size_t((v >> 12) & 1)] = v & 0x0fff; return;
	case 4: {
		const int bit = (v >> 10) & 7;
		const uint8_t m = uint8_t(1u << bit);
		m_flags = (v & 1) ? uint8_t(m_flags | m) : uint8_t(m_flags & ~m);
		updateIrq();
		return;
	}
	case 5: m_fastHand = true; return;
	case 6: m_pelFirq = true; updateIrq(); return;
	case 0: return; // WRITE DELAY PAGE: goes nowhere on this board (the brain writes 1000h at reset)
	default: noteUnknown(uint16_t(0xe000 | (v >> 13)), true); return;
	}
}

// The DACs' clocks over CLK1 ticks [t0, t1) of the period. U195 (74LS153: FREQ SELECT A, U62 Q4,
// on its B select, pin 2; FREQ SELECT B, Q5, on A, pin 14) picks each DAC's: 0 the ADC's offset
// strobes, crossed (the left DAC at the end of the right burst, the period's start; the right at
// the end of the left burst, mid-period: "compensates for non-simultaneous input sampling"), 1 both
// on RIGHT CLOCK, 2 each on its own synthesizer, 3 the external clock (not fitted: none). A clock
// edge fires U193/U194: FSYN STAT set at once, the second-rank latch loads 0.5 us later, the
// AD7512 track/hold holds the old output for 4 us (digital-notes 4.2-4.4, analog-notes).
void Board::outputClocks(int t0, int t1)
{
	const int sel = freqSelect();
	for (;;) {
		// the earliest of: a synthesizer's edge, a fixed strobe, a pending latch load
		int when = t1, what = -1;
		for (int c = 0; c < 2; ++c)
			if (m_synthEdge[size_t(c)] < when) {
				when = m_synthEdge[size_t(c)];
				what = c;
			}
		if (sel == 0)
			for (int d = 0; d < 2; ++d) {
				const int at = d == 0 ? 0 : kFixedStrobeRight;
				if (!m_strobeDone[size_t(d)] && at >= t0 && at < when) {
					when = at;
					what = 2 + d;
				}
			}
		for (int d = 0; d < 2; ++d)
			if (m_loadAt[size_t(d)] >= 0 && m_loadAt[size_t(d)] < when) {
				when = m_loadAt[size_t(d)];
				what = 4 + d;
			}
		if (what < 0) {
			// nothing before t1: the next event, for runPeriod's skip
			int next = INT_MAX;
			for (int c = 0; c < 2; ++c)
				next = std::min(next, m_synthEdge[size_t(c)]);
			if (sel == 0)
				for (int d = 0; d < 2; ++d)
					if (!m_strobeDone[size_t(d)])
						next = std::min(next, d == 0 ? 0 : kFixedStrobeRight);
			for (int d = 0; d < 2; ++d)
				if (m_loadAt[size_t(d)] >= 0)
					next = std::min(next, m_loadAt[size_t(d)]);
			m_nextClock = next;
			return;
		}
		auto clockDac = [&](int d) {
			m_fsynStat[size_t(d)] = true;
			m_loadAt[size_t(d)] = when + kLatchDelay;
		};
		if (what < 2) {
			const int c = what;
			m_fsynN[size_t(c)] = m_fsynNext[size_t(c)];
			m_synthEdge[size_t(c)] += std::max(1, 4096 - int(m_fsynN[size_t(c)]));
			for (int d = 0; d < 2; ++d)
				if ((sel == 1 && c == 1) || (sel == 2 && c == (d == 0 ? 0 : 1)))
					clockDac(d);
		} else if (what < 4) {
			m_strobeDone[size_t(what - 2)] = true;
			clockDac(what - 2);
		} else {
			const int d = what - 4;
			m_loadAt[size_t(d)] = -1;
			m_dacEvents.push_back({d, when - kLatchDelay + kDeglitch, int16_t(m_dacLatch[size_t(d)])});
		}
	}
}

void Board::runPeriod()
{
	// One CLK1S period, the brain and the PELs side by side: whoever is furthest behind goes next
	// (the brain one instruction, a PEL one instruction), so a brain write lands among the PELs'
	// cycles where it falls. The brain's loader paces its words by its own instruction times
	// (C58Eh: no status poll), so this order matters.
	m_dacEvents.clear();
	m_strobeDone = {false, false};
	m_nextClock = INT_MIN;
	bool slotDone = false;
	int clk = 0;
	for (;;) {
		int i = -1;
		if (!m_pelReset && !m_pelHeld)
			for (int k = 0; k < 3; ++k)
				if (i < 0 || m_pelT[size_t(k)] < m_pelT[size_t(i)])
					i = k;
		const int tPel = i < 0 ? kCyclesPerSample : m_pelT[size_t(i)];
		const bool brainNext = m_brainT <= tPel;
		const int t = brainNext ? m_brainT : tPel;
		if (!slotDone && t >= kBrainSlot) {
			// BRAINTIME: the brain's global bus access, if one waits.
			slotDone = true;
			if (m_brainPending) {
				m_t = kBrainSlot;
				m_who = 3;
				if (m_brainRead)
					m_readBack = busRead(m_brainPort, kBrainSlot);
				else
					busWrite(m_brainPort, m_brainWord, kBrainSlot);
				m_brainPending = false;
			}
		}
		if (t >= kCyclesPerSample)
			break;
		if (t * kClk1PerCycle + 1 > m_nextClock) { // a clock event is due before this instruction
			outputClocks(clk, t * kClk1PerCycle + 1);
			clk = t * kClk1PerCycle + 1;
		}
		m_t = t;
		if (brainNext) {
			m_who = 3;
			m_brainT += m_cpu.run(1) * kPelCyclesPerE;
		} else {
			m_who = i;
			auto &pel = *m_pel[size_t(i)];
			m_pelT[size_t(i)] += i == 0 ? pel.stepAt<0>() : i == 1 ? pel.stepAt<1>() : pel.stepAt<2>();
		}
	}
	outputClocks(clk, kCyclesPerSample * kClk1PerCycle);
	for (int c = 0; c < 2; ++c) {
		m_synthEdge[size_t(c)] -= kCyclesPerSample * kClk1PerCycle;
		if (m_loadAt[size_t(c)] >= 0)
			m_loadAt[size_t(c)] -= kCyclesPerSample * kClk1PerCycle;
	}
	m_readAt = -1000;
	if (m_addrPending) {
		// the next period's accesses all come after it, unless it was written in the last cycle
		m_addrAt -= kCyclesPerSample;
		if (m_addrAt < 0) {
			m_delayAddr = m_addrNext;
			m_addrPending = false;
		}
	}
	if (!m_pelReset && !m_pelHeld)
		for (auto &t : m_pelT)
			t -= kCyclesPerSample;
	m_brainT -= kCyclesPerSample;
}

void Board::runSample(int16_t adcL, int16_t adcR)
{
	// The CLK1S edge: U221 samples BIOZ ENABLE, U220 lets RESET TO PELS go, U144 counts.
	m_biozLatched = (m_latch259 >> 3) & 1;
	if (m_pelReset && (m_latch259 & 0x04)) {
		m_pelReset = false;
		for (auto &p : m_pel)
			p->reset();
		m_pelT.fill(0);
	}
	if (++m_nmiCounter % kNmiDivider == 0) {
		if ((m_latch259 & 0x80) && !m_nmiLine) {
			m_nmiLine = true;
			updateIrq();
		}
		if (m_knobPending != 0 && ++m_knobWait >= 2) {
			m_knobWait = 0;
			const int dir = m_knobPending > 0 ? 1 : -1;
			m_knobPhase = (m_knobPhase - dir) & 3; // clockwise runs the sequence backwards
			m_knobPending -= dir;
		}
	}
	m_adc[0] = adcL;
	m_adc[1] = adcR;

	m_acia.tick(kBrainCyclesPerSample);
	if (m_acia.irq())
		updateIrq();
	runPeriod();
	++m_samples;
}

namespace {
constexpr uint32_t kStateMagic = 0x42334B48; // "H3KB"
constexpr uint32_t kStateFormat = 3;
} // namespace

template <class Io> void Board::serialize(Io &io)
{
	uint32_t magic = kStateMagic, format = kStateFormat;
	io.all(magic, format);
	if (magic != kStateMagic || format != kStateFormat) {
		io.fail();
		return;
	}
	m_cpu.serialize(io);
	for (auto &p : m_pel)
		p->serialize(io);
	io.all(m_pelT, m_mail, m_t, m_who, m_sram, m_nvram, m_lcd, m_acia.control, m_acia.status, m_acia.rx, m_acia.rxFull,
	       m_acia.rxTimer, m_page, m_latch259, m_fader, m_faderData, m_faderAddr, m_latch259Before, m_column, m_contrast,
	       m_knobPhase, m_lcdE, m_lcdRs);
	io.all(m_md, m_hostAddr, m_hostData, m_addrStat, m_dataStat, m_brainPending, m_brainRead, m_brainPort, m_brainWord,
	       m_readBack, m_fastHand, m_pelFirq, m_flags, m_pelReset, m_pelHeld, m_biozLatched, m_nmiLine, m_nmiCounter);
	io.bytes(m_delay.data(), m_delay.size() * sizeof(m_delay[0]));
	io.all(m_delayAddr, m_addrNext, m_addrAt, m_addrPending, m_wrAddr, m_wrOld, m_wrValid, m_readAt, m_readWord, m_adc, m_dacLatch, m_fsynStat, m_fsynN, m_fsynNext, m_synthEdge, m_loadAt, m_nextClock,
	       m_strobeDone, m_samples, m_brainT);
}

void Board::saveState(std::vector<uint8_t> &out)
{
	StateIo io(out);
	serialize(io);
}

bool Board::restoreState(const uint8_t *data, size_t size)
{
	StateIo io(data, size);
	serialize(io);
	m_keyRows = {};
	m_bypassKey = false;
	m_knobPending = m_knobWait = 0;
	m_acia.in.clear();
	m_acia.out.clear();
	m_dacEvents.clear();
	return io.ok();
}

void Board::runSampleHeld(int16_t adcL, int16_t adcR)
{
	m_pelHeld = true;
	runSample(adcL, adcR);
	m_pelHeld = false;
}

} // namespace h3000
