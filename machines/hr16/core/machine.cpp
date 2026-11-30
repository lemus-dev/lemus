#include "machine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace hr16 {

namespace {
constexpr int kSleepFrames = int(0.1 * kFrameRate); // 100 ms quiet before sleeping
constexpr uint8_t kMachineTag[4] = {'H', 'R', 'M', 1};
} // namespace

Machine::Machine(std::vector<uint8_t> rom, std::vector<uint8_t> sound)
{
	if (!rom.empty() && !Board::prepareRom(rom))
		rom.clear();
	// each model's output stage as its measured unit's (core/analog.h)
	m_analog.setParams(!rom.empty() && Board::isHr16b(rom) ? Analog::hr16b() : Analog::hr16());
	m_board = std::make_unique<Board>(std::move(rom), std::move(sound));
	m_resampler.prepare(kNativeRate, m_rate, Dm3ag::kOutputs);
}

void Machine::prepare(double hostRate)
{
	m_rate = hostRate;
	m_resampler.prepare(kNativeRate, hostRate, Dm3ag::kOutputs);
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
	int32_t codes[Dm3ag::kOutputs];
	const uint32_t before = m_board->dm3ag().commands();
	m_board->runFrame(codes);
	const bool busy = m_board->dm3ag().busy() || m_board->dm3ag().commands() != before;
	if (m_asleep && busy)
		wake();
	if (!m_asleep) {
		m_analog.frame(codes, m_steps, m_want[2] || m_want[3] ? Dm3ag::kOutputs : 2);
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

void Machine::render(float *const out[Dm3ag::kOutputs], int n)
{
	for (int k = 0; k < Dm3ag::kOutputs; ++k)
		m_want[size_t(k)] = out[k] != nullptr;
	const float scale = float(1.0 / kVoltsFullScale);
	const float vol = float(m_analog.volume());
	for (int i = 0; i < n; ++i) {
		if (!m_powered) {
			for (int k = 0; k < Dm3ag::kOutputs; ++k)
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
		for (int k = 0; k < Dm3ag::kOutputs; ++k)
			if (out[k])
				out[k][i] = m_asleep ? 0.0f : m_outFrame[size_t(k)] * scale * (k < 2 ? vol : 1.0f);
	}
}

void Machine::renderNative(float *const out[Dm3ag::kOutputs], int frames)
{
	const float scale = float(1.0 / kVoltsFullScale);
	const float vol = float(m_analog.volume());
	for (int f = 0; f < frames; ++f) {
		if (!m_powered) {
			for (int k = 0; k < Dm3ag::kOutputs; ++k)
				if (out[k])
					std::fill(out[k] + f * kAnalogOversample, out[k] + (f + 1) * kAnalogOversample, 0.0f);
			continue;
		}
		runFrame();
		m_stepRead = kAnalogOversample;
		for (int s = 0; s < kAnalogOversample; ++s)
			for (int k = 0; k < Dm3ag::kOutputs; ++k)
				if (out[k])
					out[k][f * kAnalogOversample + s] = m_steps[s][k] * scale * (k < 2 ? vol : 1.0f);
	}
}

// The board's state, then the machine's: asleep or not, the resampler's phase while asleep, so a
// restored unit runs on sample for sample.
std::vector<uint8_t> Machine::saveState() const
{
	std::vector<uint8_t> v;
	saveState(v);
	return v;
}

void Machine::saveState(std::vector<uint8_t> &v) const
{
	m_board->saveState(v);
	v.insert(v.end(), kMachineTag, kMachineTag + 4);
	v.push_back(m_asleep ? 1 : 0);
	v.push_back(m_powered ? 1 : 0);
	const auto ph = m_resampler.phase();
	const auto *p = reinterpret_cast<const uint8_t *>(&ph);
	v.insert(v.end(), p, p + sizeof(ph));
}

bool Machine::loadState(const std::vector<uint8_t> &state)
{
	constexpr size_t kTrailer = 4 + 2 + sizeof(Resampler::Phase);
	const size_t boardSize = Board::stateSize();
	if (state.size() != boardSize + kTrailer || std::memcmp(state.data() + boardSize, kMachineTag, 4) != 0)
		return false;
	if (!m_board->loadState(state.data(), boardSize))
		return false;
	const bool asleep = state[boardSize + 4] != 0;
	m_powered = state[boardSize + 5] != 0;
	Resampler::Phase ph{};
	std::memcpy(&ph, state.data() + boardSize + 6, sizeof(ph));
	m_analog.reset();
	m_resampler.reset();
	m_stepRead = kAnalogOversample;
	if (asleep)
		m_resampler.setPhase(ph); // quiet when saved: it runs on exactly
	m_asleep = asleep;
	m_quietFrames = 0;
	return true;
}

std::vector<uint8_t> Machine::factoryState(const std::vector<uint8_t> &rom, const std::vector<uint8_t> &sound, double slider)
{
	Machine m(rom, sound);
	auto &b = m.board();
	if (!b.hasProgram())
		return {};
	auto run = [&](double s) { b.runFrames(int(s * kFrameRate)); };
	auto press = [&](int k) {
		b.setKey(k, true);
		run(0.06);
		b.setKey(k, false);
		run(0.25);
	};
	b.setSlider(slider);
	run(2.5); // the power-on screen
	press(kMidiUtil);
	b.setSlider(0.08); // page 2, RECEIVE MIDI DRUM NOTES
	run(0.3);
	if (b.lcd().text(0).find("RECEIVE MIDI") != std::string::npos && b.lcd().text(1).find("OFF") != std::string::npos)
		press(kPlus);
	b.setSlider(slider);
	run(0.3);
	press(kPatt);
	run(0.5);
	return m.saveState();
}

bool Machine::loadRam(const std::vector<uint8_t> &ram)
{
	if (ram.size() != kRamSize)
		return false;
	std::copy(ram.begin(), ram.end(), m_board->ram().begin());
	powerOn();
	return true;
}

} // namespace hr16
