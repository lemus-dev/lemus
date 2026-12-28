#include "sp12/core/board.h"

#include <cstddef>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace sp12 {

// ---------------------------------------------------------------------------- LCD

namespace {

// In 2-line mode the address counter steps 27h -> 40h and 67h -> 00h (and back): the two lines are
// 00h-27h and 40h-67h.
int stepDdram(int a, bool up)
{
	if (up)
		return a == 0x27 ? 0x40 : a == 0x67 ? 0x00 : (a + 1) & 0x7f;
	return a == 0x40 ? 0x27 : a == 0x00 ? 0x67 : (a - 1) & 0x7f;
}

} // namespace

void Lcd::command(uint8_t v)
{
	if (v & 0x80) {
		cgMode = false;
		addr = v & 0x7f;
	} else if (v & 0x40) {
		cgMode = true;
		addr = v & 0x3f;
	} else if (v & 0x20) {
		// function set: 8 bits, two lines
	} else if (v & 0x10) {
		// cursor or display shift: not used for scrolling by the firmware
		if (!(v & 0x08))
			addr = stepDdram(addr, (v & 0x04) != 0);
	} else if (v & 0x08) {
		displayOn = (v & 0x04) != 0;
		cursor = (v & 0x02) != 0;
		blink = (v & 0x01) != 0;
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

void Lcd::writeData(uint8_t v)
{
	if (cgMode) {
		cgram[addr & 0x3f] = v;
		addr = (addr + (incr ? 1 : -1)) & 0x3f;
	} else {
		ddram[addr & 0x7f] = v;
		addr = stepDdram(addr, incr);
	}
}

uint8_t Lcd::readData()
{
	uint8_t v;
	if (cgMode) {
		v = cgram[addr & 0x3f];
		addr = (addr + (incr ? 1 : -1)) & 0x3f;
	} else {
		v = ddram[addr & 0x7f];
		addr = stepDdram(addr, incr);
	}
	return v;
}

void Lcd::line(int n, uint8_t out[16]) const { std::memcpy(out, ddram + (n ? 0x40 : 0), 16); }

std::string Lcd::text(int n) const
{
	std::string s;
	for (int i = 0; i < 16; ++i) {
		const uint8_t c = ddram[(n ? 0x40 : 0) + i];
		s += (c >= 0x20 && c < 0x7f) ? char(c) : (c < 8 ? '#' : '?');
	}
	return s;
}

// ---------------------------------------------------------------------------- the board

Board::Board(std::vector<uint8_t> program, std::array<std::vector<uint8_t>, 6> soundRoms, std::vector<uint8_t> logProm)
	: m_program(std::move(program)), m_soundRom(std::move(soundRoms)), m_logProm(std::move(logProm))
{
	m_midiOut.reserve(4096); // over a second of MIDI at 31,250 baud: the audio thread doesn't grow it
	m_cpuRuns = m_program.size() == kProgramSize;
	m_program.resize(kProgramSize, 0xff);
	for (auto &r : m_soundRom)
		if (!r.empty())
			r.resize(kSoundRomSize, 0xff);
	m_logProm.resize(32, 0);
	m_ram.assign(kRamSize, 0);
	for (int b : {6, 7})
		m_sampleRam[size_t(b)].assign(kSampleRamSize, 0);
	m_sio.cpuHz = kCpuClock;
	m_sio.setClock(0, 2e6); // RXCA, TXCA = +C2MHZ (cpu.md 1.3)
	auto words = std::make_shared<std::vector<uint16_t>>(2 * 0x10000);
	for (int bank = 0; bank < 2; ++bank)
		for (uint32_t a = 0; a < 0x10000; ++a)
			(*words)[size_t(bank) * 0x10000 + a] = soundSample(bank, a);
	m_romWords = std::move(words);
	bind();
	powerOn();
}

Board::Board(const Board &other)
	: m_program(other.m_program), m_cpuRuns(other.m_cpuRuns), m_soundRom(other.m_soundRom), m_romWords(other.m_romWords), m_logProm(other.m_logProm), m_ram(other.m_ram),
	  m_sampleRam(other.m_sampleRam), m_cpu(other.m_cpu), m_ctc(other.m_ctc), m_sio(other.m_sio), m_lcd(other.m_lcd),
	  m_uc(other.m_uc), m_out(other.m_out), m_clock(other.m_clock), m_owed(other.m_owed), m_ctcAcc(other.m_ctcAcc), m_ctcDue(other.m_ctcDue), m_irqDirty(true), m_frames(other.m_frames),
	  m_latch88(other.m_latch88), m_leds8C(other.m_leds8C), m_leds90(other.m_leds90), m_keyDown(other.m_keyDown),
	  m_foot(other.m_foot), m_slider(other.m_slider), m_dynamic(other.m_dynamic), m_adcResult(other.m_adcResult),
	  m_adcInput(other.m_adcInput), m_midiIn(other.m_midiIn), m_rxLeft(other.m_rxLeft), m_rxByte(other.m_rxByte),
	  m_rxBusy(other.m_rxBusy), m_midiOut(other.m_midiOut), m_waitClocks(other.m_waitClocks), m_sar(other.m_sar),
	  m_nibbleLatch(other.m_nibbleLatch)
{
	m_midiOut.reserve(4096); // over a second of MIDI at 31,250 baud: the audio thread doesn't grow it
	bind();
}

Board &Board::operator=(const Board &other)
{
	if (this != &other) {
		this->~Board();
		new (this) Board(other);
	}
	return *this;
}

// The CPU's bus and the peripherals' callbacks, to this board.
void Board::bind()
{
	m_cpu.setBus(this);
	m_sio.onTransmit = [this](int ch, uint8_t d) {
		if (ch == 0)
			m_midiOut.push_back(d);
	};
	// The disk lines are open collector with pull-ups and no drive on them: what the SP-12 drives
	// it reads back (cpu.md 3.6). /DTRA drives CLK (read on /DCDA), /RTSB drives DATA (read on
	// /CTSA); SRQ (/SYNCA) stays high.
	m_sio.onModem = [this](int, bool, bool) {
		m_sio.setDcd(0, m_sio.dtrHigh(0));
		m_sio.setCts(0, m_sio.rtsHigh(1));
	};
	// ZC/TO2 clocks CLK/TRG1 (the sequencer's cascade) and the SMPTE/sync output's flip-flops, and
	// ZC/TO1 is taken to clock CLK/TRG2 (both drawn as stubs, docs/circuit/cpu.md U8, U9). The
	// firmware's tick (ch 1's ISR at 2D0Ah, ch 2's at 2D38h): ch 1 runs free, prescale 256, TC1;
	// on its 3rd zero the ISR arms ch 2 (TC2, prescale 16) to start on a CLK/TRG2 edge, on its 4th
	// it re-arms ch 1 to start on ZC/TO2; ch 2's zero is the tick. With ZC/TO1 on CLK/TRG2, ch 2
	// starts on ch 1's 4th zero, so a tick is 16 x (64 TC1 + TC2) clocks: the service manual's
	// cascade "for .1 BPM" (its TCs give 20.832 ms at 120.0 BPM, 27.173 ms at 92.0).
	m_ctc.onZeroCount = [this](int ch) {
		if (ch == 2) {
			m_ctc.trigger(1, true);
			m_ctc.trigger(1, false);
		} else if (ch == 1) {
			m_ctc.trigger(2, true);
			m_ctc.trigger(2, false);
		}
	};
}

void Board::powerOn()
{
	m_cpu.reset();
	m_ctc.reset();
	m_sio.reset();
	m_lcd = Lcd{};
	std::fill(std::begin(m_lcd.ddram), std::end(m_lcd.ddram), uint8_t(' '));
	m_uc = Microcontroller{};
	m_latch88 = m_leds8C = m_leds90 = 0xff;
	m_clock = 0;
	m_owed = 0;
	m_rxLeft = 0;
	m_rxBusy = false;
	m_midiIn.clear();
	m_midiOut.clear();
	m_sio.setDcd(0, true);
	m_sio.setCts(0, true);
	m_sio.setSync(0, true);
	m_sio.setDcd(1, true);
	m_sio.setCts(1, true);
	m_ctcAcc = 0;
	m_ctcDue = m_ctc.clocksToNextZero();
	m_irqDirty = true;
	updateIrq();
}

void Board::flushCtc()
{
	if (m_ctcAcc > 0)
		m_ctc.tick(m_ctcAcc);
	m_ctcAcc = 0;
	m_ctcDue = m_ctc.clocksToNextZero();
	m_irqDirty = true;
}

std::vector<uint8_t> Board::takeMidiOut()
{
	std::vector<uint8_t> out;
	out.swap(m_midiOut);
	return out;
}

void Board::setKey(int key, bool down)
{
	if (key >= 0 && key < 40)
		m_keyDown[size_t(key)] = down;
}

// ---------------------------------------------------------------------------- the machine state

namespace {
struct Writer {
	std::vector<uint8_t> out;
	void u(uint64_t v, int bytes)
	{
		for (int i = 0; i < bytes; ++i)
			out.push_back(uint8_t(v >> (8 * i)));
	}
	void d(double v)
	{
		uint64_t b;
		std::memcpy(&b, &v, 8);
		u(b, 8);
	}
	void raw(const uint8_t *p, size_t n) { out.insert(out.end(), p, p + n); }
};
struct Reader {
	const std::vector<uint8_t> &in;
	size_t at = 0;
	bool ok = true;
	uint64_t u(int bytes)
	{
		uint64_t v = 0;
		if (at + size_t(bytes) > in.size()) {
			ok = false;
			return 0;
		}
		for (int i = 0; i < bytes; ++i)
			v |= uint64_t(in[at++]) << (8 * i);
		return v;
	}
	double d()
	{
		const uint64_t b = u(8);
		double v;
		std::memcpy(&v, &b, 8);
		return v;
	}
	void raw(uint8_t *p, size_t n)
	{
		if (at + n > in.size()) {
			ok = false;
			return;
		}
		std::memcpy(p, in.data() + at, n);
		at += n;
	}
};
} // namespace

std::vector<uint8_t> Board::saveState() const
{
	const_cast<Board *>(this)->flushCtc(); // the CTC as ticking it every instruction leaves it
	Writer w;
	w.u(0x53503132, 4); // "SP12"
	w.u(kStateVersion, 4);
	const auto c = m_cpu.state();
	for (uint16_t v : {c.pc, c.sp, c.af, c.bc, c.de, c.hl, c.ix, c.iy, c.wz, c.af2, c.bc2, c.de2, c.hl2})
		w.u(v, 2);
	for (uint8_t v : {c.r, c.r2, c.iff1, c.iff2, c.halt, c.im, c.i, c.nmi_state, c.nmi_pending, c.irq_state, c.after_ei, c.after_ldair})
		w.u(v, 1);
	for (const auto &ch : m_ctc.channels()) {
		w.u(uint32_t(ch.mode), 4);
		w.u(uint32_t(ch.tconst), 4);
		w.u(uint32_t(ch.down), 4);
		w.u(uint32_t(ch.presc), 4);
		w.u(uint32_t(ch.intState), 4);
		w.u(ch.running, 1);
		w.u(ch.extclk, 1);
	}
	w.u(const_cast<Ctc &>(m_ctc).vector(), 1);
	for (int i = 0; i < 2; ++i) {
		const auto &ch = m_sio.channel(i);
		w.raw(ch.wr, 8);
		w.u(ch.rr0, 1);
		w.u(ch.rr1, 1);
		w.raw(ch.rxFifo, 3);
		w.raw(ch.rxErr, 3);
		w.u(uint32_t(ch.rxDepth), 4);
		w.u(ch.rxFirst, 1);
		w.u(ch.txData, 1);
		w.u(ch.txFull, 1);
		w.u(ch.txShifting, 1);
		w.d(ch.txLeft);
		w.u(ch.dcd, 1);
		w.u(ch.cts, 1);
		w.u(ch.sync, 1);
		w.u(ch.latchedRr0, 1);
		w.u(ch.extLatched, 1);
	}
	for (int v : const_cast<Sio &>(m_sio).intState())
		w.u(uint32_t(v), 4);
	for (uint8_t v : const_cast<Sio &>(m_sio).shift())
		w.u(v, 1);
	w.raw(m_lcd.ddram, sizeof m_lcd.ddram);
	w.raw(m_lcd.cgram, sizeof m_lcd.cgram);
	w.u(uint32_t(m_lcd.addr), 4);
	w.u(m_lcd.cgMode, 1);
	w.u(m_lcd.incr, 1);
	w.u(m_lcd.displayOn, 1);
	w.u(m_lcd.cursor, 1);
	w.u(m_lcd.blink, 1);
	for (uint32_t v : m_uc.words)
		w.u(v, 4);
	w.raw(m_uc.levelBank.data(), 8);
	w.u(m_uc.address, 1);
	w.u(m_uc.lo, 1);
	w.u(m_uc.hi, 1);
	w.u(m_uc.request, 1);
	w.u(m_uc.cpuAddress, 4);
	w.u(uint32_t(m_clock), 4);
	w.u(uint32_t(m_owed), 4);
	w.u(m_frames, 8);
	w.u(m_latch88, 1);
	w.u(m_leds8C, 1);
	w.u(m_leds90, 1);
	w.u(m_adcResult, 1);
	w.u(uint32_t(m_adcInput), 4);
	w.u(m_sar, 2);
	w.u(m_nibbleLatch, 1);
	for (int k = 0; k < 8; ++k) {
		w.u(m_out.sample[size_t(k)], 2);
		w.u(m_out.level[size_t(k)], 1);
	}
	return w.out;
}

bool Board::loadState(const std::vector<uint8_t> &bytes)
{
	Reader r{bytes};
	if (r.u(4) != 0x53503132 || r.u(4) != kStateVersion)
		return false;
	Z80::State c{};
	for (uint16_t *v : {&c.pc, &c.sp, &c.af, &c.bc, &c.de, &c.hl, &c.ix, &c.iy, &c.wz, &c.af2, &c.bc2, &c.de2, &c.hl2})
		*v = uint16_t(r.u(2));
	for (uint8_t *v : {&c.r, &c.r2, &c.iff1, &c.iff2, &c.halt, &c.im, &c.i, &c.nmi_state, &c.nmi_pending, &c.irq_state, &c.after_ei, &c.after_ldair})
		*v = uint8_t(r.u(1));
	Ctc ctc = m_ctc;
	for (auto &ch : ctc.channels()) {
		ch.mode = int(r.u(4));
		ch.tconst = int(r.u(4));
		ch.down = int(r.u(4));
		ch.presc = int(r.u(4));
		ch.intState = int(r.u(4));
		ch.running = r.u(1) != 0;
		ch.extclk = r.u(1) != 0;
		// (here and below: a damaged state keeps within every table and counts on)
		ch.tconst = std::clamp(ch.tconst, 1, 256);
		ch.down = std::clamp(ch.down, ch.running ? 1 : 0, 256);
		ch.presc = std::clamp(ch.presc, 0, 255);
	}
	ctc.vector() = uint8_t(r.u(1));
	Sio sio = m_sio;
	for (int i = 0; i < 2; ++i) {
		auto &ch = sio.channel(i);
		r.raw(ch.wr, 8);
		ch.rr0 = uint8_t(r.u(1));
		ch.rr1 = uint8_t(r.u(1));
		r.raw(ch.rxFifo, 3);
		r.raw(ch.rxErr, 3);
		ch.rxDepth = std::clamp(int(r.u(4)), 0, 3);
		ch.rxFirst = r.u(1) != 0;
		ch.txData = uint8_t(r.u(1));
		ch.txFull = r.u(1) != 0;
		ch.txShifting = r.u(1) != 0;
		ch.txLeft = r.d();
		if (!std::isfinite(ch.txLeft))
			ch.txLeft = 0;
		ch.dcd = r.u(1) != 0;
		ch.cts = r.u(1) != 0;
		ch.sync = r.u(1) != 0;
		ch.latchedRr0 = uint8_t(r.u(1));
		ch.extLatched = r.u(1) != 0;
	}
	for (int &v : sio.intState())
		v = int(r.u(4));
	for (uint8_t &v : sio.shift())
		v = uint8_t(r.u(1));
	Lcd lcd;
	r.raw(lcd.ddram, sizeof lcd.ddram);
	r.raw(lcd.cgram, sizeof lcd.cgram);
	lcd.addr = int(r.u(4));
	lcd.cgMode = r.u(1) != 0;
	lcd.incr = r.u(1) != 0;
	lcd.displayOn = r.u(1) != 0;
	lcd.cursor = r.u(1) != 0;
	lcd.blink = r.u(1) != 0;
	Microcontroller uc;
	for (uint32_t &v : uc.words)
		v = uint32_t(r.u(4));
	r.raw(uc.levelBank.data(), 8);
	uc.address = uint8_t(r.u(1) & 0x3f);
	uc.lo = uint8_t(r.u(1));
	uc.hi = uint8_t(r.u(1));
	uc.request = r.u(1) != 0;
	uc.cpuAddress = uint32_t(r.u(4));
	const int clock = int(r.u(4) % kClocksPerFrame), owed = std::clamp(int(r.u(4)), 0, 8 * kClocksPerFrame);
	const uint64_t frames = r.u(8);
	const uint8_t l88 = uint8_t(r.u(1)), l8c = uint8_t(r.u(1)), l90 = uint8_t(r.u(1)), adc = uint8_t(r.u(1));
	const int adcIn = int(r.u(4));
	const uint16_t sar = uint16_t(r.u(2));
	const uint8_t nib = uint8_t(r.u(1));
	FrameOut out;
	for (int k = 0; k < 8; ++k) {
		out.sample[size_t(k)] = uint16_t(r.u(2));
		out.level[size_t(k)] = uint8_t(r.u(1));
	}
	if (!r.ok)
		return false;
	m_cpu.setState(c);
	m_ctc = ctc;
	m_sio = sio;
	m_lcd = lcd;
	m_uc = uc;
	m_clock = clock;
	m_owed = owed;
	m_frames = frames;
	m_latch88 = l88;
	m_leds8C = l8c;
	m_leds90 = l90;
	m_adcResult = adc;
	m_adcInput = adcIn;
	m_sar = sar;
	m_nibbleLatch = nib;
	m_out = out;
	m_midiIn.clear();
	m_midiOut.clear();
	m_rxBusy = false;
	m_keyDown.fill(false);
	m_ctcAcc = 0;
	m_ctcDue = m_ctc.clocksToNextZero();
	m_irqDirty = true;
	bind(); // the copies above carried the other board's callbacks
	return true;
}

// ---------------------------------------------------------------------------- CPU bus

uint8_t Board::read(uint16_t addr)
{
	if (addr < kProgramSize)
		return m_program[addr];
	return m_ram[size_t(addr - kProgramSize)];
}

void Board::write(uint16_t addr, uint8_t data)
{
	if (addr >= kProgramSize)
		m_ram[size_t(addr - kProgramSize)] = data;
}

uint8_t Board::in(uint16_t port16)
{
	const uint8_t port = uint8_t(port16);
	if (!(port & 0x80)) {
		switch ((port >> 3) & 7) {
		case 0: // -CSSM: sound memory, A0 = byte lane
			return readSound(port & 1);
		case 1: {
			flushCtc();
			const uint8_t v = m_ctc.read(port & 3);
			m_ctcDue = m_ctc.clocksToNextZero();
			return v;
		}
		case 2: {
			const int ch = (port >> 1) & 1;
			m_irqDirty = true;
			return (port & 1) ? m_sio.controlRead(ch) : m_sio.dataRead(ch);
		}
		case 3: { // -CSRPB: the row's columns on D7..D3 (0 = pressed), FOOT3..1 on D2..D0
			const int row = m_latch88 & 7;
			uint8_t v = 0xff;
			for (int c = 0; c < 5; ++c)
				if (m_keyDown[size_t(row * 5 + c)])
					v &= uint8_t(~(0x80 >> c));
			for (int f = 0; f < 3; ++f)
				if (m_foot[size_t(f)])
					v &= uint8_t(~(1 << f));
			return v;
		}
		default:
			return 0xff;
		}
	}
	if ((port & 0xe0) == 0xa0) { // the LCD, read: A1 = R/W, A0 = RS (the Turbo IC62 decodes reads)
		if (!(port & 2))
			return 0xff;
		return (port & 1) ? m_lcd.readData() : m_lcd.status();
	}
	if ((port & 0xf0) == 0xc0)
		return m_adcResult;
	return 0xff;
}

void Board::out(uint16_t port16, uint8_t data)
{
	const uint8_t port = uint8_t(port16);
	if (traceOut)
		traceOut(traceArg, port, data);
	if (!(port & 0x80)) {
		switch ((port >> 3) & 7) {
		case 0:
			writeSound(data, port & 1);
			break;
		case 1:
			flushCtc();
			m_ctc.write(port & 3, data);
			m_ctcDue = m_ctc.clocksToNextZero();
			break;
		case 2: {
			const int ch = (port >> 1) & 1;
			m_irqDirty = true;
			if (port & 1)
				m_sio.controlWrite(ch, data);
			else
				m_sio.dataWrite(ch, data);
			break;
		}
		default:
			break;
		}
		return;
	}
	if ((port & 0xe0) == 0x80) { // IC41 on A4..A2 (writes 80h-9Fh)
		switch ((port >> 2) & 7) {
		case 0: m_uc.levelBank[port & 3] = data; break;
		case 1: m_uc.levelBank[4 + (port & 3)] = data; break;
		case 2: m_latch88 = data; break;
		case 3: m_leds8C = data; break;
		case 4: m_leds90 = data; break;
		case 5: m_uc.address = data & 0x3f; break;
		case 6: m_uc.lo = data; break;
		case 7:
			m_uc.hi = data;
			m_uc.request = true;
			break;
		default: break;
		}
		return;
	}
	if ((port & 0xe0) == 0xa0) {
		if (!(port & 2)) {
			if (port & 1)
				m_lcd.writeData(data);
			else
				m_lcd.command(data);
		}
		return;
	}
	if ((port & 0xf0) == 0xc0) { // ADC0809: ALE + START, input D2..D0
		m_adcInput = data & 7;
		double v;
		if (m_adcInput < 7)
			v = m_slider[size_t(m_adcInput)];
		else // the 4053: S/PSELECT (port 8Ch D3) high = slider 8, low = the dynamic buttons
			v = (m_leds8C & 0x08) ? m_slider[7] : m_dynamic;
		m_adcResult = uint8_t(std::clamp(int(v * 255.0 + 0.5), 0, 255));
	}
}

int Board::irqAck()
{
	flushCtc();
	if (m_sio.irqState() & Sio::kInt)
		return m_sio.irqAck();
	if (m_ctc.irqState() & Ctc::kInt)
		return m_ctc.irqAck();
	return 0xff;
}

void Board::reti()
{
	flushCtc();
	if (m_sio.irqState() & Sio::kIeo)
		m_sio.reti();
	else if (m_ctc.irqState() & Ctc::kIeo)
		m_ctc.reti();
	updateIrq();
}

void Board::updateIrq()
{
	bool line = false;
	const int s = m_sio.irqState();
	if (s & Sio::kInt)
		line = true;
	else if (!(s & Sio::kIeo) && (m_ctc.irqState() & Ctc::kInt))
		line = true;
	m_cpu.setIrq(line);
}

// ---------------------------------------------------------------------------- sound memory

uint8_t Board::soundByte(int bank, uint32_t addr, bool ms) const
{
	addr &= 0xffff;
	if (bank == 0 || bank == 1) {
		if (ms) {
			const auto &rom = m_soundRom[size_t(bank * 2 + (addr >> 15))];
			return rom.empty() ? 0xff : rom[addr & 0x7fff];
		}
		const auto &rom = m_soundRom[size_t(4 + bank)];
		return rom.empty() ? 0xff : rom[addr >> 1];
	}
	const auto &ram = m_sampleRam[size_t(bank & 7)];
	if (ram.empty())
		return 0xff;
	return ms ? ram[addr] : ram[kBankWords + (addr >> 1)];
}

uint16_t Board::soundSample(int bank, uint32_t addr) const
{
	const uint8_t ms = soundByte(bank, addr, true);
	const uint8_t ls = soundByte(bank, addr, false);
	// even SMA: the low nibble (D3..D0), odd: the high nibble (soundmem.md 1.7)
	return uint16_t((ms << 4) | ((addr & 1) ? (ls >> 4) : (ls & 15)));
}

// The CPU's sound-memory access (soundmem.md 3.3-3.4): -WAIT holds the Z-80 until the µC's CPU
// slot, where word 7 (+ the slot's step) is latched as the address and the bank is the slot
// channel's. Which slot that is lies in PROMs nobody has read (IC67, IC69); taken here as slot 7,
// state 4, once a frame (it paces sampling to one word a frame, as the firmware needs).
constexpr int kCpuAccessClock = 7 * kClocksPerSlot + 4 * 2;

void Board::cpuSoundWait()
{
	// -WAIT holds the Z-80 through the slots before the access slot, each of which offers the CPU
	// a register-file write: a write still waiting (an address just set) is in by the access
	if (m_uc.request) {
		m_uc.words[m_uc.address] = (uint32_t(m_uc.hi) << 16) | (uint32_t(m_uc.lo) << 8);
		m_uc.request = false;
	}
	const int pos = (m_clock + m_owed) % kClocksPerFrame;
	m_waitClocks += (kCpuAccessClock - pos + kClocksPerFrame) % kClocksPerFrame;
	const uint32_t w7 = m_uc.words[7];
	const uint32_t il = m_uc.words[7 * 8 + 4] >> 16;
	const uint32_t sum = (w7 + 2 * (il + 1)) & 0xffffff;
	m_uc.cpuAddress = (uint32_t(m_uc.levelBank[7] & 7) << 16) | (sum >> 8);
}

uint16_t Board::sarWord() const { return m_sar; }

uint8_t Board::readSound(bool ms)
{
	cpuSoundWait();
	const int bank = int(m_uc.cpuAddress >> 16);
	const uint32_t addr = m_uc.cpuAddress & 0xffff;
	if (!(m_latch88 & 0x40)) {
		// sampling (-INPUT low): the SAR drives the sound bus; the access writes it
		const uint16_t sar = sarWord();
		auto &ram = m_sampleRam[size_t(bank)];
		if (!ram.empty() && ms) {
			ram[addr] = uint8_t(sar >> 4);
			const uint8_t nib = uint8_t(sar & 15);
			ram[kBankWords + (addr >> 1)] = uint8_t((nib << 4) | m_nibbleLatch);
			m_nibbleLatch = nib;
		}
		return ms ? uint8_t(sar >> 4) : uint8_t(((sar & 15) << 4) | m_nibbleLatch);
	}
	const uint8_t v = soundByte(bank, addr, ms);
	if (traceSound)
		traceSound(traceArg, bank, addr, ms, false, v);
	return v;
}

void Board::writeSound(uint8_t byte, bool ms)
{
	cpuSoundWait();
	const int bank = int(m_uc.cpuAddress >> 16);
	const uint32_t addr = m_uc.cpuAddress & 0xffff;
	if (traceSound)
		traceSound(traceArg, bank, addr, ms, true, byte);
	auto &ram = m_sampleRam[size_t(bank)];
	if (ram.empty())
		return;
	if (ms)
		ram[addr] = byte;
	else
		ram[kBankWords + (addr >> 1)] = byte;
}

// ---------------------------------------------------------------------------- running

void Board::runCpu(int clocks)
{
	while (m_owed < clocks) {
		m_waitClocks = 0;
		const int n = m_cpu.run(1) + m_waitClocks;
		m_owed += n;
		m_ctcAcc += n;
		if (m_ctcAcc >= m_ctcDue)
			flushCtc();
		if (m_sio.tick(n))
			m_irqDirty = true;
		if (m_rxBusy) {
			m_rxLeft -= n;
			if (m_rxLeft <= 0) {
				m_rxBusy = false;
				m_sio.receive(0, m_rxByte);
				m_irqDirty = true;
			}
		} else {
			m_rxLeft = 0;
		}
		if (!m_rxBusy && !m_midiIn.empty()) {
			m_rxByte = m_midiIn.front();
			m_midiIn.pop_front();
			m_rxBusy = true;
			// As on a cable: 10 bits a byte, the next right after the last (what that one ran over taken off).
			// The OS sets two stop bits, but those are the ones it sends: with them a byte took 352 us in.
			m_rxLeft += 10.0 / 31250.0 * kCpuClock;
		}
		if (m_irqDirty) {
			m_irqDirty = false;
			updateIrq();
		}
	}
	m_owed -= clocks;
}

// One channel slot of the µC (docs/circuit/uc.md 4.6: the order inside a slot is a hypothesis
// that fits every constraint the drawing and the firmware give; the sequencer PROM IC67 that
// fixes it has not been read). Fields: 0 length counter (counts up by the step, its carry ends
// the sound), 1 address, 2 counter reload, 3 loop address, 4 pitch (bits 23..16 = IL).
void Board::slot(int s)
{
	auto &w = m_uc.words;
	const int base = s * 8;
	const uint32_t il = (w[size_t(base + 4)] >> 16) & 0xff;
	const uint32_t step = 2 * (il + 1);
	const uint32_t c0 = w[size_t(base + 0)] + step;
	const bool carry = c0 > 0xffffff;
	if (!carry) {
		w[size_t(base + 0)] = c0;
		w[size_t(base + 1)] = (w[size_t(base + 1)] + step) & 0xffffff;
	} else {
		w[size_t(base + 0)] = (w[size_t(base + 2)] + step) & 0xffffff;
		w[size_t(base + 1)] = (w[size_t(base + 3)] + step) & 0xffffff;
	}
	// a CPU write, if one is waiting: every slot offers one, carry or not (the firmware writes a
	// voice's fields 37 T-states apart, a little over two slots, and relies on each landing: a slot
	// without the offer would lose writes whenever two carries meet; uc.md 4.6)
	if (m_uc.request) {
		w[m_uc.address] = (uint32_t(m_uc.hi) << 16) | (uint32_t(m_uc.lo) << 8);
		m_uc.request = false;
	}
	// UCNT 7: the playback address (field 1 + step) and the channel latched; the 4051 puts this
	// channel's DAC x level on its hold cap in the next slot
	const uint32_t addr = ((w[size_t(base + 1)] + step) >> 8) & 0xffff;
	const uint8_t lb = m_uc.levelBank[size_t(s)];
	if (!(m_latch88 & 0x40))
		m_out.sample[size_t(s)] = sarWord(); // sampling: the SAR drives the DAC
	else
		m_out.sample[size_t(s)] = (lb & 7) < 2 ? (*m_romWords)[size_t(lb & 7) * 0x10000 + addr] : soundSample(lb & 7, addr);
	m_out.level[size_t(s)] = m_logProm[lb >> 3];
}

const FrameOut &Board::runFrame()
{
	for (int s = 0; s < 8; ++s) {
		if (m_cpuRuns)
			runCpu(kClocksPerSlot);
		m_clock = (m_clock + kClocksPerSlot) % kClocksPerFrame;
		slot(s);
	}
	++m_frames;
	return m_out;
}

} // namespace sp12
