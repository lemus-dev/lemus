#include "board.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace drumulator {

namespace {

// The factory sound table (start - 1, length, channel), in the firmware's sound order (SM p.9:
// clave, cowbell, claps, open hi-hat, closed hi-hat, ride, bass, snare, rimshot, hi, mid and low
// tom), as OS 3.0 holds it at 0x1EBC (OS 830405 at 0x1EAC). Used for direct play without a
// program ROM. docs/firmware.md, "Sound table".
constexpr Board::Sound kFactorySounds[12] = {
	{0xB84E, 1968, 2}, {0xF548, 2741, 2}, {0xE6B4, 3733, 3}, {0x800B, 8673, 5},
	{0xA1EB, 2513, 5}, {0x000B, 16372, 4}, {0xD78D, 1544, 7}, {0xABBB, 3220, 6},
	{0xDD94, 2337, 6}, {0xC00B, 6019, 1}, {0x400B, 7190, 1}, {0x5C20, 9148, 0}};

// The main DAC, an Am6072 (3D): Bell mu-255, sign bit + 3 chord bits + 4 step bits (SD7 = SB,
// SD6-4 = B1-B3, SD3-0 = B4-B7; schematic p.7). Output in half-steps: 2^chord (33 + 2 step) - 33,
// 0..8031 (AMD 1983 data book, Am6072; MAME's dac76.cpp has the same table).
float dacValue(uint8_t d)
{
	const int chord = (d >> 4) & 7, step = d & 15;
	const int mag = (1 << chord) * (33 + 2 * step) - 33;
	return float((d & 0x80) ? mag : -mag) / 8031.0f;
}

struct DacTable {
	float v[256];
	DacTable()
	{
		for (int i = 0; i < 256; ++i)
			v[i] = dacValue(uint8_t(i));
	}
};
const DacTable kDac;

constexpr int kClickPhi = int(1.4e-3 * kPhiHz);   // 74LS221 15E: 0.7 x 100k x 0.02 uF (R85, C76)
constexpr int kMidiBitPhi = int(kPhiHz / 31250);  // 80 PHI cycles a bit
// The toms' FILT pulse as OS 3.00's MIDI mode times it, measured running it: 9.8 ms (the pads' own
// path: 9.0 ms; the SM says "about 5 msec").
constexpr int kDirectFiltSlots = int(9.8e-3 * kSlotHz);

} // namespace

int Board::levelCode(int level)
{
	// The log PROM 9H (not dumped; SM p.14: "a logarithmic (dB) coding"): level 0 "full off"
	// (owner's manual 1D), 15 full scale, 2.31 dB a step between, rounded to the AD7523's 8 bits.
	// The step is fitted to a real unit's LEVEL sweep (a snare stepped from 15 down; every level
	// within 0.4 dB of it): docs/improvements.md, accuracy round 2.
	static const auto table = [] {
		std::array<int, 16> t{};
		for (int i = 1; i < 16; ++i)
			t[size_t(i)] = int(std::lround(255.0 * std::pow(10.0, -kLevelStepDb * (15 - i) / 20.0)));
		return t;
	}();
	return table[size_t(level & 15)];
}

Board::Board() : m_cpu(*this)
{
	m_sounds = {};
	for (int i = 0; i < 12; ++i)
		m_sounds[size_t(i)] = kFactorySounds[i];
	m_midiQueue.reserve(4096); // a MIDI byte never allocates on the audio thread (1.3 s of the line)
}

void Board::load(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound)
{
	m_program = program;
	if (!m_program.empty())
		m_program.resize(8192, 0xFF);
	m_sound = sound;
	m_sound.resize(65536, 0);
	readSoundTable();
}

void Board::readSoundTable()
{
	for (int i = 0; i < 12; ++i)
		m_sounds[size_t(i)] = kFactorySounds[i];
	if (m_program.size() < 8192)
		return;
	// OS 3.0 at 0x1EBC, OS 830405 at 0x1EAC: the 12 channel bytes (channel * 2), then the 12 entries.
	for (int base : {0x1EBC, 0x1EAC}) {
		bool ok = true;
		for (int i = 0; i < 12 && ok; ++i)
			ok = m_program[size_t(base + i)] <= 14 && !(m_program[size_t(base + i)] & 1);
		if (!ok)
			continue;
		for (int i = 0; i < 12; ++i) {
			const size_t e = size_t(base + 12 + 4 * i);
			const uint16_t start = uint16_t(m_program[e] | m_program[e + 1] << 8);
			const uint16_t size = uint16_t(m_program[e + 2] | m_program[e + 3] << 8);
			m_sounds[size_t(i)] = {start, uint16_t(0x10000 - size), m_program[size_t(base + i)] / 2};
		}
		return;
	}
}

void Board::reset()
{
	m_cpu.reset();
	m_ctc.reset();
	m_reg.fill(0);
	m_level.fill(0);
	m_hold.fill(0);
	m_input = 0;
	m_address = 0;
	m_request = false;
	m_slot = 0;
	m_pbl = 0;
	m_disp = 0;
	m_syncOut = false;
	m_anodeData.fill(0);
	m_clickLeft = m_potLeft = 0;
	m_clkPhase = 0;
	m_trg2 = false;
	m_directFilt.fill(0);
	m_cpuDebt = 0;
	m_synced = m_cpu.cycles();
	m_scratch.fill(0);
	if (m_program.empty())
		m_pbl = 0xC0; // no CPU: FILT0/1 rest high
	m_ctc.trigger(3, !m_midiLine);
}

namespace {
constexpr uint32_t kStateMagic = 0x44524D31; // "DRM1"
struct Latches {
	std::array<uint16_t, 16> reg;
	std::array<uint8_t, kChannels> level;
	std::array<float, kChannels> hold;
	uint16_t input;
	uint8_t address, request, slot, pbl, disp, syncOut;
	int32_t clickLeft, potLeft, clkPhase, trg2, cpuDebt;
	uint8_t midiLine;
};
template <typename T> void put(std::vector<uint8_t> &v, const T &x)
{
	const auto *p = reinterpret_cast<const uint8_t *>(&x);
	v.insert(v.end(), p, p + sizeof(T));
}
struct Blob {
	const uint8_t *data;
	size_t size;
};
template <typename T> bool get(const Blob &v, size_t &at, T &x)
{
	if (at + sizeof(T) > v.size)
		return false;
	std::memcpy(&x, v.data + at, sizeof(T));
	at += sizeof(T);
	return true;
}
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
	put(v, kStateMagic);
	put(v, uint32_t(sizeof(Z80::State) + sizeof(Z80CTC::State) + sizeof(Latches)));
	put(v, m_cpu.state());
	put(v, m_ctc.state());
	Latches l{};
	l.reg = m_reg;
	l.level = m_level;
	l.hold = m_hold;
	l.input = m_input;
	l.address = m_address;
	l.request = m_request;
	l.slot = uint8_t(m_slot);
	l.pbl = m_pbl;
	l.disp = m_disp;
	l.syncOut = m_syncOut;
	l.clickLeft = m_clickLeft;
	l.potLeft = m_potLeft;
	l.clkPhase = m_clkPhase;
	l.trg2 = m_trg2;
	l.cpuDebt = m_cpuDebt;
	l.midiLine = m_midiLine;
	put(v, l);
	put(v, m_nv);
	put(v, m_scratch);
}

bool Board::loadState(const uint8_t *data, size_t bytes)
{
	const Blob v{data, bytes};
	size_t at = 0;
	uint32_t magic = 0, size = 0;
	Z80::State cpu{};
	Z80CTC::State ctc{};
	Latches l{};
	std::array<uint8_t, kNvRamBytes> nv{};
	std::array<uint8_t, kScratchBytes> scratch{};
	if (!get(v, at, magic) || magic != kStateMagic || !get(v, at, size) ||
	    size != sizeof(Z80::State) + sizeof(Z80CTC::State) + sizeof(Latches) || !get(v, at, cpu) || !get(v, at, ctc) ||
	    !get(v, at, l) || !get(v, at, nv) || !get(v, at, scratch))
		return false;
	m_cpu.setState(cpu);
	m_ctc.setState(ctc);
	m_reg = l.reg;
	m_level = l.level;
	m_hold = l.hold;
	for (float &h : m_hold) // (here and below: a damaged state's numbers are numbers, and none waits or runs for ever)
		if (!(std::fabs(h) < 100.0f))
			h = 0;
	m_input = l.input;
	m_address = l.address & 15;
	m_request = l.request != 0;
	m_slot = l.slot & 7;
	m_pbl = l.pbl;
	m_disp = l.disp;
	m_syncOut = l.syncOut != 0;
	m_clickLeft = std::clamp(int(l.clickLeft), -100, kClickPhi);
	m_potLeft = std::clamp(int(l.potLeft), 0, int(kPhiHz));
	m_clkPhase = std::clamp(int(l.clkPhase), 0, 2);
	m_trg2 = l.trg2 != 0;
	m_cpuDebt = std::clamp(int(l.cpuDebt), 0, 100);
	m_midiLine = l.midiLine != 0;
	m_nv = nv;
	m_scratch = scratch;
	m_synced = m_cpu.cycles();
	m_midiQueue.clear();
	m_midiHead = 0;
	m_midiBitsLeft = 0;
	m_directFilt.fill(0);
	return true;
}

void Board::setNvRam(const std::vector<uint8_t> &ram)
{
	m_nv.fill(0);
	std::copy_n(ram.begin(), std::min(ram.size(), m_nv.size()), m_nv.begin());
}

// --- the bus (schematic p.3: 2764 12K selected by A14 low, A13 not decoded; the 6116s 13K and 15K
// by A14 with A11, A14 with A12; the 2114s 14J/15J by A14 with A13; A15 not decoded) -------------

uint8_t Board::read(uint16_t addr)
{
	addr &= 0x7FFF;
	if (!(addr & 0x4000))
		return m_program.empty() ? 0xFF : m_program[addr & 0x1FFF];
	if (addr & 0x2000)
		return m_scratch[addr & 0x3FF];
	if (addr & 0x0800)
		return m_nv[addr & 0x7FF];
	if (addr & 0x1000)
		return m_nv[0x800 + (addr & 0x7FF)];
	return 0xFF; // nothing selected
}

void Board::write(uint16_t addr, uint8_t v)
{
	addr &= 0x7FFF;
	if (!(addr & 0x4000))
		return;
	if (addr & 0x2000) {
		m_scratch[addr & 0x3FF] = v;
		return;
	}
	if (addr & 0x0800)
		m_nv[addr & 0x7FF] = v;
	if (addr & 0x1000)
		m_nv[0x800 + (addr & 0x7FF)] = v;
}

bool Board::keyLine(int bus, int con) const
{
	const int k = bus * 4 + con;
	switch (k) {
	case kPlayA: return m_keys[size_t(k)] || m_gates[0];
	case kPlayB: return m_keys[size_t(k)] || m_gates[1];
	case kPlayC: return m_keys[size_t(k)] || m_gates[2];
	case kPlayD: return m_keys[size_t(k)] || m_gates[3];
	// The footswitch transistors conduct (a "pressed" key) until the switch grounds their base
	// (SM p.12): open jacks read pressed.
	case kFoot1: return !m_foot[0];
	case kFoot2: return !m_foot[1];
	default: return m_keys[size_t(k)];
	}
}

uint8_t Board::in(uint16_t port)
{
	sync();
	const uint8_t p = uint8_t(port);
	uint8_t v = 0xFF;
	if (!(p & 0x08)) // the CTC: CE = A3, CS0/CS1 = A0/A1
		v &= m_ctc.read(p & 3);
	if (p & 0x20) { // CSRPB: the keys of the selected bus on D0-D3 (low = pressed), 13F's output on D4
		const int bus = m_pbl & 7;
		uint8_t k = 0xE0;
		for (int con = 0; con < 4; ++con)
			if (!keyLine(bus, con))
				k |= uint8_t(1 << con);
		if (!m_midiLine) // 13F: NAND of the RDY pins, where the MIDI board drives both
			k |= 0x10;
		v &= k;
	}
	return v;
}

void Board::out(uint16_t port, uint8_t v)
{
	sync();
	const uint8_t p = uint8_t(port);
	if (!(p & 0x08))
		m_ctc.write(p & 3, v);
	if (!(p & 0x10)) // 74LS138 13J: enabled by A4 with IORQ and WR
		return;
	switch (p & 7) {
	case 0: m_input = uint16_t((m_input & 0xFF00) | v); break;
	case 1:
		m_input = uint16_t((m_input & 0x00FF) | v << 8);
		m_request = true; // CSWHILD sets the request latch 11D
		break;
	case 2: // CSWAD: 13H takes D0-D3; the level RAM takes D4-D7 at channel D1-D3
		m_address = v & 0x0F;
		m_level[size_t((v >> 1) & 7)] = uint8_t(v >> 4);
		break;
	case 3: m_pbl = v; break;
	case 4: {
		m_disp = v;
		const int anode = (m_pbl >> 3) & 7; // 74LS145 13D: outputs 0-4 drive the anodes
		if (anode < 5 && v) {
			m_anodeData[size_t(anode)] = v;
			m_anodeSeen[size_t(anode)] = m_slots;
		}
		break;
	}
	case 5: { // the slider's one-shot (15E): 0.7 x (R86 2.0k + RT5 || SEL. VAL. RES.) x C77 6800 pF
		const double rt5 = std::clamp(m_slider, 0.0, 1.0) * 100e3;
		const double r = 2e3 + (rt5 > 0 ? rt5 * m_selValRes / (rt5 + m_selValRes) : 0.0);
		m_potLeft = int(0.7 * r * 6800e-12 * kPhiHz);
		break;
	}
	case 6: m_clickLeft = kClickPhi; break;
	case 7: m_syncOut = v & 1; break;
	}
}

// --- time ---------------------------------------------------------------------------------------

void Board::setMidiLine(bool level)
{
	if (level == m_midiLine)
		return;
	m_midiLine = level;
	m_ctc.trigger(3, !level); // 13F's output is -EERDY, CTC CLK/TRG3
}

void Board::midiIn(uint8_t byte)
{
	m_midiQueue.push_back(byte);
}

void Board::sync()
{
	const uint64_t now = m_cpu.cycles();
	if (now > m_synced) {
		advance(int(now - m_synced));
		m_synced = now;
	}
}

void Board::advance(int phi)
{
	if (m_clickLeft > 0)
		m_clickLeft -= phi;
	if (m_potLeft <= 0 && m_midiBitsLeft == 0 && m_midiHead >= m_midiQueue.size()) {
		m_ctc.clock(phi);
		return;
	}
	// cycle by cycle while the slider's gate or the MIDI line is moving
	for (int i = 0; i < phi; ++i) {
		m_ctc.clock(1);
		if (++m_clkPhase == 3)
			m_clkPhase = 0;
		if (m_potLeft > 0) {
			--m_potLeft;
			// 13F: NAND(one-shot Q, -CLK) = CLK while the pulse is high
			const bool level = m_clkPhase < 2;
			if (level != m_trg2) {
				m_trg2 = level;
				m_ctc.trigger(2, level);
			}
		} else if (!m_trg2) {
			m_trg2 = true;
			m_ctc.trigger(2, true);
		}
		if (m_midiBitsLeft == 0 && m_midiHead < m_midiQueue.size()) {
			m_midiShift = uint16_t(0x200 | m_midiQueue[m_midiHead++] << 1); // start 0, data LSB first, stop 1
			m_midiBitsLeft = 11; // 10 bits, then the stop bit's time
			m_midiBitPhi = 1;
			if (m_midiHead == m_midiQueue.size()) {
				m_midiQueue.clear();
				m_midiHead = 0;
			}
		}
		if (m_midiBitsLeft > 0 && --m_midiBitPhi <= 0) {
			if (m_midiBitsLeft == 1) { // the stop bit has had its time
				m_midiBitsLeft = 0;
				continue;
			}
			setMidiLine(m_midiShift & 1);
			m_midiShift >>= 1;
			m_midiBitPhi = kMidiBitPhi;
			--m_midiBitsLeft;
		}
	}
}

int Board::runSlot()
{
	if (!m_program.empty()) {
		int budget = kPhiPerSlot - m_cpuDebt;
		while (budget > 0) {
			m_cpu.setIrq(m_ctc.intAsserted());
			if (onStep)
				onStep(onStepCtx, *this, m_cpu.pc());
			const int t = m_cpu.step();
			sync();
			budget -= t;
		}
		m_cpuDebt = -budget;
	}
	for (int t = 0; t < 2; ++t)
		if (m_directFilt[size_t(t)] > 0)
			--m_directFilt[size_t(t)];
	const int ch = m_slot;
	controllerSlot(ch);
	m_slot = (m_slot + 1) & 7;
	++m_slots;
	return ch;
}

void Board::controllerSlot(int c)
{
	// SM p.14, in the microcode's order: this channel's size counts up to zero and its location
	// steps on with it (the memory address register takes the incremented location: every sound's
	// table entry is its first sample's address - 1); the location goes to the sound ROMs (the last
	// sample of a sound, a zero, stays there once the size is out); then a word the CPU wrote goes
	// to the register 13H names.
	uint16_t &size = m_reg[size_t(2 * c)];
	uint16_t &loc = m_reg[size_t(2 * c + 1)];
	if (size != 0) {
		++size;
		++loc;
	}
	const uint8_t d = m_sound.empty() ? 0 : m_sound[loc];
	// AD7523 5D: Vout = -Vin x code / 256 (the inversion is the analog board's)
	m_hold[size_t(c)] = kDac.v[d] * float(levelCode(m_level[size_t(c)])) / 256.0f;
	if (m_request) {
		m_reg[m_address] = m_input;
		m_request = false;
	}
}

void Board::clickDirect()
{
	m_clickLeft = kClickPhi;
}

void Board::playDirect(int sound, int level)
{
	if (sound < 0 || sound >= 12)
		return;
	const Sound &s = m_sounds[size_t(sound)];
	const int c = s.channel & 7;
	m_level[size_t(c)] = uint8_t(level & 15);
	m_reg[size_t(2 * c)] = uint16_t(0x10000 - s.length);
	m_reg[size_t(2 * c + 1)] = s.start;
	if (c < 2)
		m_directFilt[size_t(c)] = kDirectFiltSlots;
}

} // namespace drumulator
