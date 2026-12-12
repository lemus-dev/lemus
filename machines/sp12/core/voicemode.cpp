#include "sp12/core/voicemode.h"

#include <cstddef>
#include <algorithm>
#include <cmath>

namespace sp12 {

namespace {

// MIDI notes 36-59 to the sounds' numbers, and each sound's level at full velocity, its decay's hold
// and step (ms; 0: none): OS 2.6's defaults after Clear All Memory, measured on the emulated unit
// (docs/research.md, "Voice mode").
constexpr int kNoteSound[24] = {0x00, 0x07, 0x01, 0x06, 0x02, 0x03, 0x10, 0x04, 0x11, 0x05, 0x12, 0x08,
                                0x09, 0x13, 0x0a, 0x14, 0x0b, 0x0c, 0x15, 0x0d, 0x16, 0x0e, 0x17, 0x0f};
constexpr int kLevel[24] = {25, 25, 29, 29, 25, 25, 25, 23, 31, 31, 31, 31, 23, 23, 23, 23, 21, 21, 21, 27, 27, 23, 27, 27};
// The decays, in ticks of the OS's housekeeping (CTC channel 0, 1.2288 ms: 32 frames): the first
// step this many ticks after the tick that took the note, then one a step.
struct Decay {
	int holdTicks, stepTicks;
};
constexpr Decay kDecay[24] = {{}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {},
                              {2, 2}, {16, 8}, {204, 17}, {}, {}, {805, 23}, {805, 23}, {805, 23}};
constexpr int kTickFrames = 32;
// a byte at 31 250 baud (start, 8 data, stop) in frames
constexpr double kByteFrames = 10.0 / 31250.0 * kFrameRate;
// the note taken on the first tick at least this many frames after its last byte, the voice
// started this many frames after that tick
constexpr int kTakeFrames = 12, kStartFrames = 16;
// The GAIN line's low pulse at a ch1 or ch2 start (cpu.md 3.5)
constexpr double kGainPulseMs = 9.4;

uint16_t be16(const std::vector<uint8_t> &r, size_t at) { return uint16_t((r[at] << 8) | r[at + 1]); }

} // namespace

bool VoiceMode::load(const std::array<std::vector<uint8_t>, 6> &soundRoms)
{
	m_sounds = {};
	// MS2 (bank 0) and MS4 (bank 1): 19-byte records backwards from 7FFDh (the last two bytes are
	// the bank, 0000 / 0001), the first at 7FEBh; an erased record (FFh) ends the list. A record:
	// loop reload, loop address, length counter, start (16 bits big-endian each), tuning, channel
	// (bits 2-0), a byte unused here, the name backwards (7), the sound's number.
	for (int bank = 0; bank < 2; ++bank) {
		const auto &rom = soundRoms[size_t(bank * 2 + 1)];
		if (rom.size() != kSoundRomSize)
			continue;
		for (size_t at = 0x7feb; at >= 19; at -= 19) {
			const int index = rom[at + 18];
			if (index >= 24)
				break;
			Sound s;
			s.bank = bank;
			s.loopReload = be16(rom, at);
			s.loopStart = be16(rom, at + 2);
			s.lengthCounter = be16(rom, at + 4);
			s.start = be16(rom, at + 6);
			// the tuning in semitones (the low three bits below a semitone: the OS's pitch table has
			// one entry a semitone); the hi-hats' and cymbals' byte is their decay variation instead,
			// and they play untuned, as the OS plays them
			s.semitones = (index >= 16 && index <= 18) || index >= 21 ? 0 : (int(rom[at + 8]) - 0x80) >> 3;
			s.channel = rom[at + 9] & 7;
			for (int k = 17; k >= 11; --k)
				s.name += char(rom[at + size_t(k)]);
			while (!s.name.empty() && s.name.back() == ' ')
				s.name.pop_back();
			s.valid = true;
			m_sounds[size_t(index)] = s;
		}
	}
	return std::all_of(m_sounds.begin(), m_sounds.end(), [](const Sound &s) { return s.valid; });
}

void VoiceMode::reset()
{
	m_line.clear();
	m_lineFree = 0;
	m_status = 0;
	m_count = 0;
	m_pending.clear();
	m_voices = {};
	m_frame = 0;
	m_gainUntil = {-1, -1};
}

void VoiceMode::midi(uint8_t byte)
{
	if (m_line.size() >= 4096)
		return; // the SIO's FIFO would have overrun long before
	const double begin = std::max(m_lineFree, double(m_frame));
	m_lineFree = begin + kByteFrames;
	m_line.push_back({m_lineFree, byte});
}

void VoiceMode::parse(uint8_t byte)
{
	if (byte >= 0xf8)
		return; // real time
	if (byte & 0x80) {
		m_status = byte;
		m_count = 0;
		return;
	}
	if ((m_status & 0xf0) != 0x90 && (m_status & 0xf0) != 0x80)
		return;
	m_data[m_count++] = byte;
	if (m_count < 2)
		return;
	m_count = 0;
	if ((m_status & 0x0f) != 0) // channel 1, the OS's default
		return;
	if ((m_status & 0xf0) == 0x90 && m_data[1] > 0) {
		const int64_t tick = (m_frame + kTakeFrames + kTickFrames - 1) / kTickFrames * kTickFrames;
		m_pending.push_back({m_data[0], m_data[1], tick, tick + kStartFrames});
	}
}

void VoiceMode::start(Board &board, int note, int velocity, int64_t tick)
{
	if (note < kFirstNote || note >= kFirstNote + 24)
		return;
	const int index = kNoteSound[note - kFirstNote];
	const auto &s = m_sounds[size_t(index)];
	if (!s.valid)
		return;
	const int level = std::max(velocity >> 2, 2) - (31 - kLevel[index]);
	if (level <= 0)
		return;
	const int ch = s.channel;
	const int base = ch * 8;
	// the OS's order (core/board.cpp, the µC's fields): silent first, then the sound and its loop
	const int st = std::clamp(s.semitones, -16, 16);
	const int il = std::clamp(int(std::lround(128.0 * std::pow(2.0, st / 12.0))) - 1, 0, 255);
	board.setLevelBank(ch, uint8_t(s.bank));
	board.setRegister(base + 3, s.start);
	board.setRegister(base + 1, s.start);
	board.setRegister(base + 4, uint16_t(il << 8));
	board.setRegister(base + 0, s.lengthCounter);
	board.setRegister(base + 3, s.loopStart);
	board.setRegister(base + 2, s.loopReload);
	board.setLevelBank(ch, uint8_t((level << 3) | s.bank));
	auto &v = m_voices[size_t(ch)];
	v.sound = index;
	v.level = level;
	const auto &d = kDecay[index];
	v.nextStep = d.stepTicks > 0 ? tick + int64_t(d.holdTicks) * kTickFrames : -1;
	v.stepFrames = d.stepTicks * kTickFrames;
	if (ch < 2)
		m_gainUntil[size_t(ch)] = m_frame + int64_t(kGainPulseMs * 1e-3 * kFrameRate);
}

void VoiceMode::frame(Board &board)
{
	// the bytes whose stop bit has ended
	size_t done = 0;
	while (done < m_line.size() && m_line[done].done <= double(m_frame))
		parse(m_line[done++].value);
	if (done)
		m_line.erase(m_line.begin(), m_line.begin() + std::ptrdiff_t(done));
	// the notes whose time has come, in the order taken
	for (size_t i = 0; i < m_pending.size();) {
		if (m_pending[i].at <= m_frame) {
			const auto p = m_pending[i];
			m_pending.erase(m_pending.begin() + std::ptrdiff_t(i));
			start(board, p.note, p.velocity, p.tick);
		} else {
			++i;
		}
	}
	for (int ch = 0; ch < 8; ++ch) {
		auto &v = m_voices[size_t(ch)];
		if (v.nextStep < 0 || m_frame < v.nextStep || v.sound < 0)
			continue;
		v.level = std::max(0, v.level - 1);
		board.setLevelBank(ch, uint8_t((v.level << 3) | m_sounds[size_t(v.sound)].bank));
		v.nextStep = v.level > 0 ? m_frame + v.stepFrames : -1;
	}
	// the latch at 88h: not sampling, the GAIN lines low for a dynamic filter's start
	uint8_t l = 0x40;
	if (m_frame >= m_gainUntil[0])
		l |= 0x20;
	if (m_frame >= m_gainUntil[1])
		l |= 0x10;
	board.setLatch88(l);
	++m_frame;
}

} // namespace sp12
