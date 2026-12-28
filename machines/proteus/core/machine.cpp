// The Proteus/1 XR as a whole (see machine.h).
#include "machine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace proteus {

namespace {
// the output stage's own noise at each jack (data sheets): the 6.65 k source's thermal noise and
// the 5532's 5 nV/rtHz over the filter's 18 kHz, about 1.6 uV rms
constexpr float kHissVolts = 1.6e-6f;
} // namespace

std::vector<int16_t> Machine::interleaveWaves(const uint8_t *const w[8])
{
	// word 4n + b = { msb chip b [n], lsb chip b [n] } (MAME's ROM_LOAD64_BYTE order)
	constexpr size_t kChip = 0x80000;
	std::vector<int16_t> out(4 * kChip);
	for (size_t n = 0; n < kChip; n++)
		for (int b = 0; b < 4; b++)
			out[4 * n + size_t(b)] = int16_t(uint16_t(w[2 * b][n] << 8 | w[2 * b + 1][n]));
	return out;
}

Machine::Machine(const uint8_t *low, const uint8_t *high, const uint8_t *const waves[8], const uint8_t *font, const uint8_t *const expansion[8])
{
	auto words = interleaveWaves(waves);
	if (expansion != nullptr) {
		const auto more = interleaveWaves(expansion);
		words.insert(words.end(), more.begin(), more.end());
	}
	m_board.setRoms(low, high, std::move(words));
	m_board.setFont(font);
	m_midiOut.reserve(4096);
	m_midiOutTaken.reserve(4096);
	m_board.onMidiOut = [this](uint8_t b) {
		if (m_midiOut.size() < 65536)
			m_midiOut.push_back({int(m_out[0].size()), b});
	};
	for (auto &o : m_out)
		o.reserve(8192);
}

bool Machine::ramBlank() const
{
	for (uint8_t v : m_board.ram)
		if (v)
			return false;
	return true;
}

bool Machine::factoryInitialize()
{
	Board &b = m_board;
	auto line = [&b](int n) {
		char t[17];
		b.lcd().text(n, t);
		return std::string(t);
	};
	// wait up to `seconds` for `text` on line n, running the board 10 ms at a time
	auto waitFor = [&](int n, const char *text, double seconds) {
		for (int i = 0; i < int(seconds * 100); i++)
		{
			b.runSamples(int(Lsi::kRate / 100));
			if (line(n).find(text) != std::string::npos)
				return true;
		}
		return false;
	};
	auto press = [&](Board::Key k) {
		b.setKey(k, true);
		b.runSamples(int(0.1 * Lsi::kRate));
		b.setKey(k, false);
		b.runSamples(int(0.1 * Lsi::kRate));
	};
	b.setKey(Board::kMaster, true);
	b.setKey(Board::kEdit, true);
	b.powerOn();
	const bool diag = waitFor(0, "DIAGNOSTICS", 2.0);
	b.setKey(Board::kMaster, false);
	b.setKey(Board::kEdit, false);
	if (!diag)
		return false;
	b.runSamples(int(0.2 * Lsi::kRate));
	for (int i = 0; i < 40 && line(1).find("Initialize") == std::string::npos; i++)
	{
		b.turnKnob(1);
		b.runSamples(int(0.05 * Lsi::kRate));
	}
	if (line(1).find("Initialize") == std::string::npos)
		return false;
	press(Board::kEnter);
	if (!waitFor(0, "DESTROYS", 1.0))
		return false;
	press(Board::kEnter);
	return waitFor(1, "Done", 3.0);
}

void Machine::boot(bool warm)
{
	if (ramBlank())
		factoryInitialize();
	m_board.powerOn();
	// the firmware's boot: about 0.95 s of tests with the LCD blank, its banner to 2.25 s, then the
	// play screen (proteusrun from cold)
	if (warm)
		m_board.runSamples(int(2.5 * Lsi::kRate));
}

bool Machine::isUserBank(const uint8_t *d, size_t n)
{
	constexpr size_t kDump = 265;
	if (d == nullptr || n == 0 || n % kDump != 0)
		return false;
	for (size_t i = 0; i < n; i += kDump)
	{
		const uint8_t *m = d + i;
		if (m[0] != 0xf0 || m[1] != 0x18 || m[2] != 0x04 || m[4] != 0x01 || m[kDump - 1] != 0xf7)
			return false;
		unsigned sum = 0;
		for (size_t k = 7; k < kDump - 2; k++)
			sum += m[k];
		if ((sum & 0x7f) != m[kDump - 2])
			return false;
	}
	return true;
}

void Machine::loadUserBank(const uint8_t *d, size_t n)
{
	int phase = 0;
	for (size_t i = 0; i < n;)
	{
		phase += 2;
		if (phase >= 25)
		{
			phase -= 25;
			if (m_board.midiInReady())
			{
				m_board.midiIn(d[i]);
				if (d[i++] == 0xf7)
				{
					m_board.runSamples(int(0.1 * Lsi::kRate));
					continue;
				}
			}
		}
		m_board.runSamples(1);
	}
}

void Machine::prepare(double hostRate)
{
	m_hostRate = hostRate;
	m_kernel = DacKernel::make(Lsi::kRate, hostRate, true);
	m_subKernel = DacKernel::make(Lsi::kRate, hostRate, false);
	m_dac.clear();
	for (int c = 0; c < kOutputs; c++)
		m_dac.push_back(std::make_unique<DacChannel>(c < 2 ? m_kernel : m_subKernel));
	for (auto &o : m_out)
		o.clear();
}

double Machine::latencySamples() const
{
	return m_kernel ? m_kernel->half * m_hostRate / Lsi::kRate : 0.0;
}

void Machine::stepSample()
{
	// MIDI at 31,250 baud: a byte slot every 320 us (12.5 samples), taken once the USART has
	// handed the last byte to the firmware
	m_midiPhase += 2;
	if (m_midiPhase >= 25)
	{
		m_midiPhase -= 25;
		if (m_midiCount > 0 && m_board.midiInReady())
		{
			m_board.midiIn(m_midi[m_midiHead]);
			m_midiHead = (m_midiHead + 1) & (kMidiQueue - 1);
			--m_midiCount;
		}
	}
	int16_t w[kOutputs];
	m_board.runSample(w);
	const int chans = m_wantSubs ? kOutputs : 2;
	if (m_asleep && !m_board.lsi().silent())
		m_asleep = false;   // a note: wake at once
	if (m_asleep)
	{
		for (int c = 0; c < chans; c++)
			m_dac[size_t(c)]->pushSilent(m_out[c]);
		return;
	}
	// an empty SUB jack's tip-normal contact returns its send into the main summer at unity (R48,
	// R14, R52, R15 against R13, R12: SCH 3); the firmware also moves voices routed to an empty
	// pair to MAIN
	float in[kOutputs];
	for (int c = 0; c < kOutputs; c++)
		in[c] = float(w[c]);
	for (int s = 0; s < 2; s++)
		if (!m_plug[s])
		{
			in[0] += in[2 + 2 * s];
			in[1] += in[3 + 2 * s];
		}
	const size_t before = m_out[0].size();
	for (int c = 0; c < chans; c++)
		m_dac[size_t(c)]->push(in[c], m_out[c]);
	if (m_idleSleep)
	{
		bool quiet = m_board.lsi().silent();
		for (int c = 0; c < chans && quiet; c++)
			for (size_t i = before; i < m_out[c].size(); i++)
				if (std::abs(m_out[c][i] * kVoltsToHost) >= 1e-6f)
				{
					quiet = false;
					break;
				}
		if (quiet)
		{
			if (++m_quiet >= int(0.1 * Lsi::kRate))
			{
				m_quiet = 0;
				m_asleep = true;
			}
		}
		else
			m_quiet = 0;
	}
}

void Machine::process(float *mainL, float *mainR, int n, float *const subs[4])
{
	if (!m_kernel)
		prepare(m_hostRate);
	// the sub jacks: a plug in either side of a pair takes that pair off the main outputs (the
	// firmware reads the jacks' switches)
	const bool sub1 = subs && (subs[0] || subs[1]), sub2 = subs && (subs[2] || subs[3]);
	const bool want = sub1 || sub2;
	if (want != m_wantSubs)
	{
		for (int c = 2; c < kOutputs; c++)
		{
			m_dac[size_t(c)]->reset();
			m_out[c].assign(m_out[0].size(), 0.0f);
		}
		m_wantSubs = want;
	}
	m_board.setSubJacks(sub1, sub2);
	m_plug[0] = sub1;
	m_plug[1] = sub2;
	while (int(m_out[0].size()) < n)
		stepSample();
	// the hiss: two uniform draws a sample (triangular, the same rms as the noise's)
	auto hiss = [this] {
		auto u = [this] {
			m_rng ^= m_rng << 13;
			m_rng ^= m_rng >> 17;
			m_rng ^= m_rng << 5;
			return float(m_rng) * (1.0f / 4294967296.0f) - 0.5f;
		};
		return (u() + u()) * (kHissVolts * 2.449f);   // a triangle of width 2 has rms 1/sqrt(6)
	};
	// the main outputs come through the inverting summer; the subs straight off the filters
	for (int i = 0; i < n; i++)
	{
		mainL[i] = (-m_out[0][size_t(i)] + hiss()) * kVoltsToHost;
		mainR[i] = (-m_out[1][size_t(i)] + hiss()) * kVoltsToHost;
	}
	m_out[0].erase(m_out[0].begin(), m_out[0].begin() + n);
	m_out[1].erase(m_out[1].begin(), m_out[1].begin() + n);
	if (m_wantSubs)
		for (int c = 2; c < kOutputs; c++)
		{
			if (float *o = subs ? subs[c - 2] : nullptr)
				for (int i = 0; i < n; i++)
					o[i] = (m_out[c][size_t(i)] + hiss()) * kVoltsToHost;
			m_out[c].erase(m_out[c].begin(), m_out[c].begin() + n);
		}
	for (auto &mo : m_midiOut)
		mo.first = std::min(mo.first, n - 1);
}

std::vector<uint8_t> Machine::saveState()
{
	std::vector<uint8_t> out;
	StateIo io(out);
	m_board.serialize(io);
	io.all(m_midiPhase, m_asleep, m_quiet);
	return out;
}

bool Machine::restore(const std::vector<uint8_t> &state)
{
	StateIo io(state.data(), state.size());
	m_board.serialize(io);
	io.all(m_midiPhase, m_asleep, m_quiet);
	return io.ok();
}

} // namespace proteus
