#include "machine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tr606 {

namespace {
// The rotary switches' commons are on the matrix's columns (p.4: MODE through D404 on PH0's
// column, PRE SCALE through D406 on PH1's, INSTRUMENT through D405 on PH2's), and their positions
// share three encoding lines: one into PA0 (D15), one into PA1 (D14), one into both (D13, D16),
// with HT, CY, OH and CH adding PA2 (D17-D24). MODE: PP 0, PW 1, TP 2, TW 3. PRE SCALE: 1 0, 2 1,
// 3 2, 4 3. INSTRUMENT: AC 0, BD 1, SD 2, LT 3, HT 4, CY 5, OH 6, CH 7.
constexpr uint8_t kModeCode[] = {0, 1, 2, 3};
constexpr uint8_t kPrescaleCode[] = {0, 1, 2, 3};

// The instrument data lines (p.2, p.4): PF0 LT, PF1 SD, PF2 BD, PF3 AC; PE0 CH, PE1 OH, PE2 CY,
// PE3 HT.
uint16_t instrumentBits(uint8_t e, uint8_t f)
{
	uint16_t b = 0;
	if (f & 1) b |= kBitLT;
	if (f & 2) b |= kBitSD;
	if (f & 4) b |= kBitBD;
	if (f & 8) b |= kBitAC;
	if (e & 1) b |= kBitCH;
	if (e & 2) b |= kBitOH;
	if (e & 4) b |= kBitCY;
	if (e & 8) b |= kBitHT;
	return b;
}

int envBit(const char *name, int index, int fallback)
{
	const char *e = std::getenv(name);
	if (e == nullptr)
		return fallback;
	int v[4] = {-1, -1, -1, -1};
	std::sscanf(e, "%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3]);
	return v[index] >= 0 ? v[index] : fallback;
}
} // namespace

const int *Machine::statusBits()
{
	static const int bits[4] = {envBit("TR606_STATUS", 0, 0), envBit("TR606_STATUS", 1, 1), envBit("TR606_STATUS", 2, 2),
	                            envBit("TR606_STATUS", 3, 3)};
	return bits;
}

int Machine::weBit()
{
	static const int b = 1 << envBit("TR606_PI", 0, 0);
	return b;
}

int Machine::ceBit()
{
	static const int b = 1 << envBit("TR606_PI", 1, 1);
	return b;
}

Machine::Machine() : m_cpu(*this) {}

bool Machine::setRom(const uint8_t *data, size_t size)
{
	if (data == nullptr || size != 2048)
		return false;
	m_rom.assign(data, data + size);
	m_cpu.setRom(m_rom.data(), int(m_rom.size()));
	return true;
}

void Machine::powerOn()
{
	m_portC = m_portD = m_portE = m_portF = m_portG = 0;
	m_portH = 0xf;
	m_portI = 0;
	m_cycleAcc = 0;
	m_irqAcc = 0;
	m_data = 0;
	m_cpu.reset();
}

uint8_t Machine::columnA(int column) const
{
	switch (column) {
	case 0:
		return kModeCode[size_t(m_mode)];
	case 1:
		return kPrescaleCode[size_t(m_prescale)];
	case 2:
		return uint8_t(m_instrument);
	default:
		// SW5 CLEAR on PA0 (J), SW7 BAR on PA1 (K), SW25 I/II on PA2 (L)
		return uint8_t((m_keys[size_t(Key::Clear)] ? 1 : 0) | (m_keys[size_t(Key::Bar)] ? 2 : 0) |
		               (m_keys[size_t(Key::Group)] ? 4 : 0));
	}
}

uint8_t Machine::columnB(int column) const
{
	// the step keys SW8-SW23: column (PH) by four, row (PB0-3) within it
	uint8_t v = 0;
	for (int r = 0; r < 4; ++r)
		if (m_step[size_t(column * 4 + r)])
			v |= uint8_t(1 << r);
	return v;
}

int Machine::ramAddress() const
{
	if (!(m_portI & ceBit()))
		return -1;
	// IC6 decodes the chip enable: IC8 while PE2 and PE3 are both high, IC7 otherwise. The two share
	// PF0-3, PD0-3 and PE0 on nine address pins; the tenth (pin 15) is PE2 on IC7 and Q12's output on
	// IC8: PE1, unless PF1, PF2 and PF3 are all high (Q12's base, their 82k resistors with PE3's,
	// rises within a junction of PE1's emitter and it lets go).
	const bool ic8 = (m_portE & 0xc) == 0xc;
	int a9;
	if (ic8)
		a9 = (m_portE & 2) && (m_portF & 0xe) != 0xe ? 1 : 0;
	else
		a9 = (m_portE >> 2) & 1;
	const int a = (m_portF & 0xf) | (m_portD & 0xf) << 4 | (m_portE & 1) << 8 | a9 << 9;
	return (ic8 ? 1024 : 0) + a;
}

uint8_t Machine::read(int port)
{
	switch (port) {
	case ucom43::A:
	case ucom43::B: {
		const uint8_t columns = m_portH ^ 0xf; // PH low selects a column (Q407-Q410)
		if (columns == 0) {
			if (port == ucom43::B)
				return 0;
			// the status buffer and gate (IC3) while no column is selected
			const int *bit = statusBits();
			uint8_t v = 0;
			for (int s = 0; s < int(Status::Count); ++s)
				if (m_status[size_t(s)])
					v |= uint8_t(1 << bit[s]);
			return v;
		}
		uint8_t v = 0;
		for (int c = 0; c < 4; ++c)
			if (columns & (1 << c))
				v |= port == ucom43::A ? columnA(c) : columnB(c);
		return v;
	}
	case ucom43::C: {
		const int a = ramAddress();
		return a < 0 || (m_portI & weBit()) ? 0 : m_xram[size_t(a)]; // PI0 high writes (Q412 inverts it into /WE)
	}
	default:
		return 0;
	}
}

void Machine::write(int port, uint8_t data)
{
	data &= 0xf;
	switch (port) {
	case ucom43::C: m_portC = data; break;
	case ucom43::D: m_portD = data; break;
	case ucom43::E: m_portE = data; break;
	case ucom43::F: m_portF = data; break;
	case ucom43::G: m_portG = data; break;
	case ucom43::H: m_portH = data; break;
	case ucom43::I: {
		const uint8_t old = m_portI;
		m_portI = data & 7;
		if ((m_portI & kTriggerBit) && !(old & kTriggerBit)) {
			++m_pulses;
			m_changed = true;
		}
		break;
	}
	default:
		return;
	}
	// A write cycle: the chip enabled and PI0 high (Q412 pulls /WE low).
	const int a = ramAddress();
	if (a >= 0 && (m_portI & weBit())) {
		if (m_xram[size_t(a)] != (m_portC & 0xf))
			++m_ramWrites;
		static const bool trace = std::getenv("TR606_RAMTRACE") != nullptr;
		if (trace)
			std::fprintf(stderr, "ram write %d.%03x = %x (pc %03x)\n", a >> 10, a & 0x3ff, m_portC & 0xf, m_cpu.pc());
		m_xram[size_t(a)] = m_portC & 0xf;
	}
	if (port == ucom43::E || port == ucom43::F)
		updateData();
	if (port == ucom43::G || port == ucom43::H) {
		const uint8_t columns = m_portH ^ 0xf;
		uint16_t on = 0;
		for (int c = 0; c < 4; ++c)
			if (columns & (1 << c))
				on |= uint16_t((m_portG & 0xf) << (c * 4));
		m_ledNow = on;
	}
}

void Machine::updateData()
{
	const uint16_t d = instrumentBits(m_portE, m_portF);
	if (d != m_data) {
		m_data = d;
		m_changed = true;
	}
}

void Machine::updateLeds(double dt)
{
	// The step LEDs: each column is lit a quarter of the time; average over ~30 ms like the eye.
	const float k = float(dt / 0.03);
	for (int i = 0; i < 16; ++i) {
		const float target = (m_ledNow >> i) & 1 ? 4.0f : 0.0f;
		m_stepOn[size_t(i)] += (target - m_stepOn[size_t(i)]) * k;
		m_stepLevel[size_t(i)] = std::min(1.0f, m_stepOn[size_t(i)]);
	}
	// PATTERN GROUP (switch board): PE0, which the firmware holds at the group between its RAM
	// cycles, through R426 (10k) into C402 (10 uF) at Q413's base, clamped there at about 0.65 V.
	// Q413 lights D429 and Q414, inverting it, D430; PE0 high is group II (its patterns are those
	// with PE0, the RAM's address pin 3, high).
	m_holdPe0 += float(((m_portE & 1) ? 6.0 - m_holdPe0 : -m_holdPe0) * dt / 0.1);
	m_holdPe0 = std::clamp(m_holdPe0, 0.0f, 0.65f);
	m_groupII = std::clamp((m_holdPe0 - 0.45f) / 0.15f, 0.0f, 1.0f);
}

bool Machine::tick(double rate)
{
	if (!romLoaded())
		return false;
	m_changed = false;
	const double dt = 1.0 / rate;
	m_cycleAcc += m_cycleHz * dt;
	m_irqAcc += dt;
	if (m_irqAcc >= m_irqSeconds) {
		m_irqAcc -= m_irqSeconds;
		m_cpu.setInt(true);
		m_cpu.setInt(false);
	}
	if (m_cycleAcc >= 1) {
		const int want = int(m_cycleAcc);
		m_cycleAcc -= m_cpu.run(want);
	}
	updateLeds(dt);
	return m_changed;
}

void Machine::setRam(const uint8_t *data, size_t n)
{
	for (size_t i = 0; i < m_xram.size(); ++i)
		m_xram[i] = i < n ? data[i] & 0xf : 0;
}

namespace {
// Saved sessions hold the board as raw structs (ucom43::Cpu::State and the fields after the RAM):
// their layout is part of every saved song. Change one and old songs still have to load: read the
// old layout under its own version, never reinterpret it.
constexpr uint32_t kStateMagic = 0x36303601; // "606" v1
template <typename T> void put(std::vector<uint8_t> &v, const T &x)
{
	const auto *p = reinterpret_cast<const uint8_t *>(&x);
	v.insert(v.end(), p, p + sizeof(T));
}
template <typename T> bool get(const std::vector<uint8_t> &v, size_t &pos, T &x)
{
	if (pos + sizeof(T) > v.size())
		return false;
	std::memcpy(&x, v.data() + pos, sizeof(T));
	pos += sizeof(T);
	return true;
}
} // namespace

std::vector<uint8_t> Machine::saveState() const
{
	std::vector<uint8_t> v;
	put(v, kStateMagic);
	v.insert(v.end(), m_xram.begin(), m_xram.end());
	ucom43::Cpu::State s;
	std::memset(&s, 0, sizeof s);
	m_cpu.save(s);
	put(v, s);
	for (uint8_t port : {m_portC, m_portD, m_portE, m_portF, m_portG, m_portH, m_portI})
		put(v, port);
	put(v, m_data);
	return v;
}

bool Machine::loadState(const std::vector<uint8_t> &v)
{
	size_t pos = 0;
	uint32_t magic = 0;
	if (!get(v, pos, magic) || magic != kStateMagic || pos + m_xram.size() > v.size())
		return false;
	std::memcpy(m_xram.data(), v.data() + pos, m_xram.size());
	pos += m_xram.size();
	ucom43::Cpu::State s{};
	std::array<uint8_t, 7> ports{};
	uint16_t data = 0;
	if (!get(v, pos, s) || !get(v, pos, ports) || !get(v, pos, data)) {
		powerOn();
		return true;
	}
	m_cpu.load(s);
	m_portC = ports[0];
	m_portD = ports[1];
	m_portE = ports[2];
	m_portF = ports[3];
	m_portG = ports[4];
	m_portH = ports[5];
	m_portI = ports[6];
	m_data = data;
	m_cycleAcc = 0;
	m_irqAcc = 0;
	return true;
}

} // namespace tr606
