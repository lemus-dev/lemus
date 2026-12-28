#include "machine.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>

namespace r100 {

namespace {
constexpr int kSleepFrames = int(0.1 * kFrameRate); // 100 ms quiet before sleeping
constexpr uint8_t kMachineTag[4] = {'R', '1', 'M', 2};
} // namespace

Machine::Machine(std::vector<uint8_t> program, std::vector<uint8_t> sound)
{
	m_board = std::make_unique<Board>(std::move(program), std::move(sound));
	m_want.fill(true);
	m_resampler.prepare(kNativeRate, m_rate, kOutputs);
}

void Machine::prepare(double hostRate)
{
	m_rate = hostRate;
	m_resampler.prepare(kNativeRate, hostRate, kOutputs);
	m_stepRead = kAnalogOversample;
}

void Machine::powerOn()
{
	m_powered = true;
	m_board->powerOn();
	m_analog.reset();
	m_resampler.reset();
	m_stepRead = kAnalogOversample;
	m_asleep = false;
	m_quietFrames = 0;
}

void Machine::powerOff()
{
	m_powered = false;
	m_analog.reset();
	m_resampler.reset();
	m_stepRead = kAnalogOversample;
}

void Machine::wake()
{
	m_asleep = false;
	m_quietFrames = 0;
}

void Machine::runFrame()
{
	int32_t codes[Pcm::kOutputs];
	const uint32_t before = m_board->pcm().starts();
	m_board->runFrame(codes);
	// the metronome's lines from the 4300h latch: bit 4 MET1 (the accent), bit 5 MET2 (the beat)
	const uint8_t met = uint8_t((m_board->latch4300() >> 4) & 3);
	const bool busy = m_board->pcm().busy() || m_board->pcm().starts() != before || met != 0 || m_analog.metronomeBusy();
	if (m_asleep && busy)
		wake();
	if (!m_asleep) {
		bool individuals = false;
		for (int k = Analog::kMix; k < kMetro; ++k)
			individuals = individuals || m_want[size_t(k)];
		float jacks[kAnalogOversample][kMetro], metro[kAnalogOversample];
		m_analog.frame(codes, jacks, individuals, met, metro);
		const bool plugged = m_analog.metronomePlugged();
		for (int s = 0; s < kAnalogOversample; ++s) {
			std::copy(jacks[s], jacks[s] + kMetro, m_steps[s]);
			m_steps[s][kMetro] = plugged ? metro[s] : 0.0f;
		}
		m_quietFrames = busy ? 0 : m_quietFrames + 1;
		if (m_quietFrames > kSleepFrames && m_analog.steady(1e-7)) {
			// settled at rest: silence becomes exact zeros
			m_asleep = true;
			m_analog.reset();
			m_resampler.setPhase(m_resampler.phase());
		}
	}
	if (m_asleep)
		std::memset(m_steps, 0, sizeof(m_steps));
	m_stepRead = 0;
}

void Machine::render(float *const out[kOutputs], int n)
{
	for (int k = 0; k < kOutputs; ++k)
		m_want[size_t(k)] = out[k] != nullptr;
	const float scale = float(1.0 / kVoltsFullScale);
	for (int i = 0; i < n; ++i) {
		if (!m_powered) {
			for (int k = 0; k < kOutputs; ++k)
				if (out[k])
					out[k][i] = 0;
			continue;
		}
		bool due = false;
		while (!due) {
			if (m_stepRead >= kAnalogOversample)
				runFrame();
			due = m_resampler.push(m_steps[m_stepRead++], m_outFrame.data(), m_want.data());
		}
		for (int k = 0; k < kOutputs; ++k)
			if (out[k])
				out[k][i] = m_asleep ? 0.0f : m_outFrame[size_t(k)] * scale;
	}
}

void Machine::renderNative(float *const out[kOutputs], int frames)
{
	const float scale = float(1.0 / kVoltsFullScale);
	for (int k = 0; k < kOutputs; ++k)
		m_want[size_t(k)] = out[k] != nullptr;
	for (int f = 0; f < frames; ++f) {
		if (!m_powered) {
			for (int k = 0; k < kOutputs; ++k)
				if (out[k])
					std::fill(out[k] + f * kAnalogOversample, out[k] + (f + 1) * kAnalogOversample, 0.0f);
			continue;
		}
		runFrame();
		m_stepRead = kAnalogOversample;
		for (int s = 0; s < kAnalogOversample; ++s)
			for (int k = 0; k < kOutputs; ++k)
				if (out[k])
					out[k][f * kAnalogOversample + s] = m_steps[s][k] * scale;
	}
}

// The board's state (its length first), then the machine's: asleep or not, powered, where in the
// frame's steps, the analog stage and the resampler, so a restored unit runs on sample for sample.
void Machine::machineIo(StateIo &s)
{
	uint8_t tag[4] = {kMachineTag[0], kMachineTag[1], kMachineTag[2], kMachineTag[3]};
	s.bytes(tag, 4);
	if (std::memcmp(tag, kMachineTag, 4) != 0) {
		s.fail();
		return;
	}
	s.all(m_asleep, m_powered, m_quietFrames, m_stepRead, m_steps, m_outFrame);
	m_analog.io(s);
	m_resampler.io(s);
	if (m_stepRead < 0 || m_stepRead > kAnalogOversample)
		s.fail();
}

void Machine::saveState(std::vector<uint8_t> &v) const
{
	m_board->saveState(v);
	const uint32_t n = uint32_t(v.size());
	v.insert(v.begin(), reinterpret_cast<const uint8_t *>(&n), reinterpret_cast<const uint8_t *>(&n) + 4);
	StateIo s(v);
	const_cast<Machine *>(this)->machineIo(s);
}

bool Machine::loadState(const std::vector<uint8_t> &state)
{
	uint32_t n = 0;
	if (state.size() < 4)
		return false;
	std::memcpy(&n, state.data(), 4);
	if (size_t(n) > state.size() - 4)
		return false;
	if (!m_board->loadState(state.data() + 4, n))
		return false;
	StateIo s(state.data() + 4 + n, state.size() - 4 - n);
	machineIo(s);
	if (!s.ok()) {
		// the board is the unit; the rest starts from rest
		m_powered = true;
		m_asleep = false;
		m_quietFrames = 0;
		m_analog.reset();
		m_resampler.reset();
		m_stepRead = kAnalogOversample;
	}
	return true;
}

const uint8_t *Machine::ramIn(const std::vector<uint8_t> &state)
{
	uint32_t n = 0;
	if (state.size() < 4)
		return nullptr;
	std::memcpy(&n, state.data(), 4);
	return size_t(n) <= state.size() - 4 ? Board::ramIn(state.data() + 4, n) : nullptr;
}

bool Machine::loadRam(const std::vector<uint8_t> &ram)
{
	if (ram.size() != kRamSize)
		return false;
	std::copy(ram.begin(), ram.end(), m_board->ram().begin());
	powerOn();
	return true;
}

std::vector<uint8_t> Machine::factoryDump(const std::vector<uint8_t> &syx)
{
	// where the mends go in Kawai's file (as sent: each data byte is two, low nibble first)
	constexpr size_t kSize = 18811, kCount = 13711, kStep = 13827, kEnd = 13835, kStale = 13837, kSkips = 18511;
	static constexpr uint8_t kHeader[] = {0xf0, 0x40, 0x00, 0x21, 0x02, 0x01, 0x10};
	static constexpr uint8_t kFfStep[] = {0x0f, 0x0f, 0, 0, 0, 0, 0, 0};
	if (syx.size() != kSize || !std::equal(std::begin(kHeader), std::end(kHeader), syx.begin()) || syx.back() != 0xf7 ||
	    syx[kCount] != 0x0a || syx[kCount + 1] != 0x00 || !std::equal(std::begin(kFfStep), std::end(kFfStep), syx.begin() + kStep) ||
	    syx[kEnd] != 0x00 || syx[kEnd + 1] != 0x0d || syx[kSkips] != 0x31 || syx[kSkips + 1] != 5)
		return {};
	std::vector<uint8_t> out(syx.begin(), syx.begin() + kStep);
	out[kCount] = 0x09;                                                  // 10 steps: 9
	out.insert(out.end(), syx.begin() + kEnd, syx.begin() + kStale);    // the song's end mark
	out.insert(out.end(), syx.begin() + kSkips, syx.end());              // the empty songs on, the chains
	return out;
}

std::vector<uint8_t> Machine::factoryState(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound,
                                           const std::vector<uint8_t> &dump)
{
	Machine m(program, sound);
	auto &b = m.board();
	if (!b.hasProgram())
		return {};
	auto run = [&](double s) { b.runFrames(int(s * kFrameRate)); };
	m.powerOn();
	b.setKey(kErase, true); // held through power-on: the firmware sets up its tables
	run(1.0);
	b.setKey(kErase, false);
	run(4.0); // the power-on screen
	b.setKey(kCmd1Down, true);
	run(0.1);
	b.setKey(kErase, true); // ALL MEMORY ERASE READY
	run(0.2);
	b.setKey(kErase, false);
	b.setKey(kCmd1Down, false);
	run(0.4);
	for (int i = 0; i < 2; ++i) { // ENTER: ERASE SURE?, then the erase
		b.setKey(kTap, true);
		run(0.06);
		b.setKey(kTap, false);
		run(0.8);
	}
	run(2.0);
	// a power cycle, as the unit leaves the factory: the power-on screen, then CALL PATTERN
	m.powerOn();
	run(4.5);
	std::vector<uint8_t> state;
	m.saveState(state);
	if (dump.empty())
		return state;
	// The factory memory, as a second unit or a computer sends it (owner's manual 15.3): the FUNCTION
	// group, COMMAND SELECT 5 up (SYSTEM EXCLUSIVE), ">" (ON), ENTER (DATA DUMP CH: 1, the dump's
	// channel, where the unit listens), then the dump at the cable's pace.
	auto press = [&](int key) {
		b.setKey(key, true);
		run(0.06);
		b.setKey(key, false);
		run(0.44);
	};
	for (int i = 0; i < 3; ++i)
		press(kGroup);
	press(kCmd5Up);
	press(kInc);
	press(kTap);
	for (const auto byte : dump)
		b.midiIn(byte);
	run(double(dump.size()) * 10 / 31250 + 0.5);
	char line[17];
	b.lcd().text(1, line);
	if (std::string(line).find("RECEIVED") == std::string::npos)
		return state;
	// SYSTEM EXCLUSIVE back OFF, as the erase left it; then a power cycle, as before
	press(kGroup);
	press(kDec);
	m.powerOn();
	run(4.5);
	state.clear();
	m.saveState(state);
	return state;
}

} // namespace r100
