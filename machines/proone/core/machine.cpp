#include "machine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace proone {

Machine::Machine()
{
	std::memset(static_cast<void *>(&m_controls), 0, sizeof(m_controls));
	m_controls = Controls{};
	m_voice.prepare(m_rate);
	powerOn();
}

void Machine::prepare(double hostRate)
{
	m_rate = hostRate;
	m_voice.prepare(hostRate);
	wake();
}

void Machine::powerOn()
{
	m_powered = true;
	m_board.reset();
	m_board.setSwitches(switchBits(m_controls));
	m_firmware.powerOn(m_board);
	m_voice.reset();
	resetDrift(); // tuned at power-on (the warm-up isn't modelled)
	wake();
}

void Machine::setSeed(uint64_t seed)
{
	m_seed = seed;
	m_voice.setSeed(seed);
	resetDrift();
}

void Machine::setDrift(bool on)
{
	m_driftOn = on;
	resetDrift();
}

void Machine::resetDrift()
{
	m_driftT = 0;
	m_driftOsc[0] = m_driftOsc[1] = 0;
	m_driftRng.seed(uint32_t(21 ^ m_seed ^ (m_seed >> 32)));
	m_voice.setDrift(0, 0, 0);
}

// Each walk an Ornstein-Uhlenbeck process, stepped exactly over any stretch (its decay and the spread
// the stretch adds), so a long render call or a sleep steps as many short ones would on average.
void Machine::stepDrift(double seconds)
{
	if (!m_driftOn || seconds <= 0)
		return;
	std::normal_distribution<double> g(0.0, 1.0);
	auto walk = [&](double &x, double rms, double tau) {
		const double a = std::exp(-seconds / tau);
		x = x * a + rms * std::sqrt(std::max(0.0, 1 - a * a)) * g(m_driftRng);
	};
	walk(m_driftT, kDriftKelvin, kDriftTau);
	walk(m_driftOsc[0], kDriftOscCents, kDriftOscTau);
	walk(m_driftOsc[1], kDriftOscCents, kDriftOscTau);
	m_voice.setDrift(kDriftLinear * m_driftT + m_driftOsc[0], kDriftLinear * m_driftT + m_driftOsc[1], m_driftT);
}

void Machine::powerOff()
{
	m_powered = false;
	m_board.reset();
	m_voice.reset();
}

uint8_t Machine::switchBits(const Controls &c)
{
	uint8_t b = 0;
	if (c.seq == SeqBank::Seq1)
		b |= Board::kSeq1;
	if (c.seq == SeqBank::Seq2)
		b |= Board::kSeq2;
	if (c.arp == Arp::Up)
		b |= Board::kArpUp;
	if (c.arp == Arp::UpDown)
		b |= Board::kArpUpDown;
	if (c.retrig)
		b |= Board::kRetrig;
	if (c.record)
		b |= Board::kRecord;
	return b;
}

void Machine::setControls(const Controls &c)
{
	// bytewise: callers fill every field of a zeroed struct (PluginProcessor::controls)
	if (std::memcmp(&c, &m_controls, sizeof(Controls)) != 0)
		wake();
	m_controls = c;
	m_board.setSwitches(switchBits(m_controls));
	m_voice.setControls(c);
}

void Machine::setWheels(const Wheels &w)
{
	if (w.pitch != m_wheels.pitch || w.mod != m_wheels.mod)
		wake();
	m_wheels = w;
	m_voice.setWheels(w);
}

void Machine::setJacks(const Jacks &j)
{
	if (j.extAudio != m_jacks.extAudio || j.clkIn != m_jacks.clkIn)
		wake();
	m_jacks = j;
	m_voice.setJacks(j);
}

void Machine::setKey(int key, bool down)
{
	m_board.setKey(key, down);
	wake();
}

void Machine::wake()
{
	if (m_asleep && m_sleptSamples > 0)
		m_voice.slept(double(m_sleptSamples) / m_rate);
	m_sleptSamples = 0;
	m_asleep = false;
	m_quietSamples = 0;
}

// Nothing can start a note by itself: no key held, the gate low, no sequence or arpeggio running,
// no DRONE or REPEAT. (The sequencer and arpeggiator step on the LFO, which is in the voice.)
bool Machine::mayHalt() const
{
	const auto &c = m_controls;
	if (m_board.gate() || c.drone || c.repeat || c.seq != SeqBank::Off || m_firmware.latched())
		return false;
	for (int k = 0; k < Board::kKeys; ++k)
		if (m_board.key(k))
			return false;
	return true;
}

void Machine::render(float *out, int n, const float *audioIn, const uint8_t *clkIn)
{
	if (!m_powered) {
		std::fill(out, out + n, 0.0f);
		return;
	}
	const double dt = 1.0 / m_rate;
	stepDrift(n * dt);
	if (m_asleep) {
		// the firmware still scans the keys; anything it does wakes the voice
		for (int i = 0; i < n; ++i) {
			m_firmware.tick(m_board, dt);
			if (m_board.gate() || !mayHalt()) {
				wake();
				render(out + i, n - i, audioIn != nullptr ? audioIn + i : nullptr, clkIn != nullptr ? clkIn + i : nullptr);
				return;
			}
			out[i] = 0.0f;
			++m_sleptSamples;
		}
		return;
	}
	for (int i = 0; i < n; ++i) {
		m_firmware.tick(m_board, dt);
		const double in = audioIn != nullptr ? double(audioIn[i]) * kInputVolts : 0.0;
		out[i] = m_voice.tick(m_board, in, clkIn != nullptr && clkIn[i] != 0);
	}
	// asleep after 100 ms settled with nothing to play it
	if (audioIn == nullptr && m_voice.quiet() && mayHalt()) {
		m_quietSamples += n;
		if (m_quietSamples > int(0.1 * m_rate)) {
			m_asleep = true;
			m_sleptSamples = 0;
			m_voice.sleep();
		}
	} else
		m_quietSamples = 0;
}

} // namespace proone
