#include "board.h"
#include "stateio.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace r100 {

namespace {
// The HD44780's own clock (about 270 kHz) per PCM frame, as a fraction: 270,000 / 31,250 = 8.64.
constexpr int kLcdClocksNum = 216, kLcdClocksDen = 25;

uint32_t imageHash(const std::vector<uint8_t> &p)
{
	uint32_t s = 0;
	for (size_t i = 0x4400; i < p.size(); ++i)
		s = s * 31 + p[i];
	return s;
}
} // namespace

std::string Board::revision(const std::vector<uint8_t> &program)
{
	if (program.size() != 0x10000)
		return {};
	switch (imageHash(program)) {
	case 0x56f4b738u: return "B";
	case 0xcefec831u: return "C";
	default: return {};
	}
}

Board::Board(std::vector<uint8_t> program, std::vector<uint8_t> sound) : m_program(std::move(program)), m_sound(std::move(sound))
{
	m_hasProgram = m_program.size() == 0x10000;
	m_program.resize(0x10000, 0xff);
	m_pcm.setRom(m_sound.data(), m_sound.size());
	m_midiOut.reserve(8192); // TxD fills it on the audio thread: no growing there
	m_cpu.setBus(this);
	// ROM and RAM as direct pages: everything else goes through read/write
	m_cpu.mapRead(0x4400, 0xffff, m_program.data() + 0x4400);
	m_cpu.mapRead(0x0000, 0x3fff, m_ram.data());
	m_cpu.mapWrite(0x0000, 0x3fff, m_ram.data());
	// MAME's r100: P0 bit 5 and P3 bit 1 float high as inputs
	m_cpu.setPortPull(0, 0x20);
	m_cpu.setPortPull(3, 0x02);
	m_lcd.reset();
}

void Board::powerOn()
{
	m_pcm.reset();
	m_lcd.reset();
	m_ports = {0x20, 0x00, 0x00, 0x02}; // the pins as inputs at reset: their pulls (E low)
	m_lcdData = 0;
	m_latch4300 = 0;
	m_midiOut.clear();
	m_cycleDebt = 0;
	m_cpu.reset(true);
}

void Board::runFrame(int32_t out[Pcm::kOutputs])
{
	if (m_hasProgram) {
		const int want = kCyclesPerFrame - m_cycleDebt;
		const int ran = want > 0 ? m_cpu.run(want) : 0;
		m_cycleDebt = ran - want;
	}
	// the LCD's clock (its cursor blink)
	static_assert(kLcdClocksNum % kLcdClocksDen != 0, "fractional");
	const uint64_t before = m_frames * kLcdClocksNum / kLcdClocksDen;
	++m_frames;
	m_lcd.advance(m_frames * kLcdClocksNum / kLcdClocksDen - before);
	m_pcm.tick(out);
}

void Board::runFrames(int frames)
{
	int32_t out[Pcm::kOutputs];
	for (int i = 0; i < frames; ++i)
		runFrame(out);
}

void Board::setKey(int key, bool down)
{
	if (key < 0 || key >= kKeyCount)
		return;
	auto &row = m_rows[size_t(key >> 3)];
	const uint8_t bit = uint8_t(1 << (key & 7));
	row = down ? uint8_t(row | bit) : uint8_t(row & ~bit);
}

void Board::setMidiSync(bool on)
{
	auto &sync = m_ram[kSyncAddr];
	if (on) {
		sync = uint8_t((sync & 0x70) | 0x81);
		return;
	}
	// INT, as at 9E8C-9E9D: the bit; DIN's and CLOCK's inputs off, P3 back; and its own clock, timer X with its interrupt, which
	// the firmware leaves off from its first tick on EXT
	sync &= 0x7f;
	m_cpu.changeRegister(0xee, 0x40, 0x80);
	m_cpu.changeRegister(0xff, 0x04, 0);
	m_cpu.changeRegister(0xfe, 0x08, 0x04);
	m_cpu.changeRegister(0xdb, 0xff, 0);
	m_cpu.changeRegister(0xda, 0xff, 0xd0);
}

void Board::setPad(int pad, bool down, double velocity)
{
	if (pad < 0 || pad >= kPads)
		return;
	const int first = pad < 4 ? kPadBdA + pad : kPadLoTomA + pad - 4;
	const int second = first + 4;
	if (down) {
		// the sensor has the time between the contacts before the second one closes
		m_velocity[size_t(pad)] = uint8_t(std::clamp(int(std::lround(velocity * 127)), 0, 127));
		setKey(first, true);
		setKey(second, true);
	} else {
		setKey(second, false);
		setKey(first, false);
	}
}

uint8_t Board::read(uint16_t addr)
{
	switch (addr >> 8) {
	case 0x41: {
		const uint8_t a = uint8_t(addr);
		if (a >= 0x80)
			return (a & 0x7f) < 16 ? m_rows[size_t(a & 15)] : 0;
		return a < kPads ? m_velocity[a] : 0;
	}
	default:
		return 0xff; // write-only latches, the PCM, nothing
	}
}

void Board::write(uint16_t addr, uint8_t data)
{
	switch (addr >> 8) {
	case 0x40: m_pcm.write(uint8_t(addr), data); break;
	case 0x42: m_lcdData = data; break;
	case 0x43: m_latch4300 = data; break;
	default: break; // ROM
	}
}

uint8_t Board::dmeRead(uint16_t addr)
{
	// the cartridge slot, empty: an open bus
	if (addr < 0x4000)
		return 0xff;
	return read(addr);
}

void Board::dmeWrite(uint16_t addr, uint8_t data)
{
	if (addr < 0x4000)
		return;
	write(addr, data);
}

uint8_t Board::portIn(int port)
{
	(void)port;
	return 0xff; // the inputs float high until their sources are wired (docs/firmware.md, "Ports")
}

void Board::portOut(int port, uint8_t pins)
{
	port &= 3;
	const uint8_t old = m_ports[size_t(port)];
	m_ports[size_t(port)] = pins;
	if (portLog)
		portLog->push_back({uint8_t(port), pins});
	if (port == 0) {
		// the LCD: RS on bit 3, E on bit 4; the data from the 4200h latch at E's falling edge
		if ((old & 0x10) && !(pins & 0x10))
			m_lcd.write((pins >> 3) & 1, m_lcdData);
	}
}

void Board::txByte(uint8_t data)
{
	m_midiOut.push_back(data);
	if (midiLoop)
		m_cpu.rxByte(data);
}

// The SRAM and what follows it are always as long; the CPU's part before it holds the MIDI still to come in.
const uint8_t *Board::ramIn(const uint8_t *data, size_t size)
{
	constexpr size_t kAfter = sizeof m_rows + sizeof m_velocity + sizeof m_ports + sizeof m_lcdData + sizeof m_latch4300 + sizeof m_frames +
	                          sizeof m_cycleDebt + sizeof(Pcm::State) + sizeof(Hd44780::State);
	if (size < 4 + kRamSize + kAfter || std::memcmp(data, "R1B\x01", 4) != 0)
		return nullptr;
	return data + size - kAfter - kRamSize;
}

void Board::io(StateIo &s)
{
	static constexpr uint8_t kTag[4] = {'R', '1', 'B', 1};
	uint8_t tag[4] = {kTag[0], kTag[1], kTag[2], kTag[3]};
	s.bytes(tag, 4);
	if (std::memcmp(tag, kTag, 4) != 0) {
		s.fail();
		return;
	}
	m_cpu.io(s);
	s.bytes(m_ram.data(), m_ram.size());
	s.all(m_rows, m_velocity, m_ports, m_lcdData, m_latch4300, m_frames, m_cycleDebt);
	Pcm::State pcm = m_pcm.state();
	s.io(pcm);
	Hd44780::State lcd{};
	m_lcd.save(lcd);
	s.io(lcd);
	if (!s.saving() && (m_cycleDebt < -1000 || m_cycleDebt > 1000 || (m_frames >> 48) != 0))
		s.fail(); // (a damaged count: one frame would run for minutes)
	if (!s.saving() && s.ok()) {
		m_pcm.setState(pcm);
		m_lcd.load(lcd);
	}
}

void Board::saveState(std::vector<uint8_t> &out) const
{
	out.clear();
	StateIo s(out);
	const_cast<Board *>(this)->io(s);
}

bool Board::loadState(const uint8_t *data, size_t size)
{
	// a state of another build (its tag, or a length that doesn't come out even) is refused; a state
	// that fails half way leaves the unit reset, its memory as loaded
	if (size < 4 || std::memcmp(data, "R1B\x01", 4) != 0)
		return false;
	StateIo s(data, size);
	io(s);
	if (s.ok())
		return true;
	m_frames = 0; // (a damaged one, saved again, would be refused again)
	powerOn();
	return false;
}

} // namespace r100
