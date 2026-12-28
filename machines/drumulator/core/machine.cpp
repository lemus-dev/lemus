#include "machine.h"
#include "tape.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace drumulator {

namespace {
constexpr int kSleepSlots = int(0.1 * kSlotHz);    // 100 ms quiet before sleeping
constexpr uint32_t kDisplayPersistSlots = uint32_t(20e-3 * kSlotHz); // a digit lit within 20 ms shows
} // namespace

Machine::Machine() = default;

void Machine::load(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound)
{
	m_board.load(program, sound);
	powerOn();
}

void Machine::prepare(double hostRate)
{
	m_rate = hostRate;
	m_resampler.prepare(kSlotHz, hostRate, 10);
	m_hiss.prepare(hostRate);
}

void Machine::powerOn()
{
	m_powered = true;
	m_board.reset();
	m_analog.reset();
	m_resampler.reset();
	m_asleep = false;
	m_quietSlots = 0;
}

void Machine::powerOff()
{
	m_powered = false;
	m_analog.reset();
	m_resampler.reset();
}

void Machine::wake()
{
	m_asleep = false;
	m_quietSlots = 0;
}

void Machine::playSound(int sound, int level)
{
	m_board.playDirect(sound, level);
	wake();
}

// The board's state, then the machine's own timing: asleep or not, and the slots owed against the
// host's samples while asleep, so a restored unit runs on sample for sample.
std::vector<uint8_t> Machine::saveState() const
{
	std::vector<uint8_t> v;
	saveState(v);
	return v;
}

void Machine::saveState(std::vector<uint8_t> &v) const
{
	m_board.saveState(v);
	const uint8_t tag[4] = {'M', 'C', 'H', 1};
	v.insert(v.end(), tag, tag + 4);
	v.push_back(m_asleep ? 1 : 0);
	const auto ph = m_resampler.phase();
	const auto *p = reinterpret_cast<const uint8_t *>(&ph);
	v.insert(v.end(), p, p + sizeof(ph));
}

bool Machine::loadState(const std::vector<uint8_t> &state)
{
	constexpr size_t kTrailer = 4 + 1 + sizeof(Resampler::Phase);
	bool asleep = false, phase = false;
	Resampler::Phase ph{};
	if (state.size() > kTrailer && std::memcmp(state.data() + state.size() - kTrailer, "MCH\x01", 4) == 0) {
		asleep = state[state.size() - kTrailer + 4] != 0;
		std::memcpy(&ph, state.data() + state.size() - sizeof(ph), sizeof(ph));
		phase = true;
	}
	// its own part alone: a board cut short would read on into the machine's
	const bool ok = m_board.loadState(state.data(), state.size() - (phase ? kTrailer : 0));
	m_analog.reset();
	m_resampler.reset();
	if (phase && asleep)
		m_resampler.setPhase(ph); // quiet when saved: it runs on exactly
	m_asleep = ok && asleep;
	m_quietSlots = 0;
	m_powered = true;
	return ok;
}

std::vector<uint8_t> Machine::factoryState(const std::vector<uint8_t> &program, const std::vector<uint8_t> &sound,
                                           const std::vector<bool> &tapeHalves)
{
	Board b;
	b.load(program, sound);
	if (!b.hasProgram())
		return {};
	b.reset();
	auto run = [&](double seconds) {
		for (int i = int(seconds * kSlotHz); i > 0; --i)
			b.runSlot();
	};
	auto press = [&](int key) {
		b.setKey(key, true);
		run(0.08);
		b.setKey(key, false);
		run(0.3);
	};
	run(2.2);               // the self-test (all segments lit, ~1.7 s)
	press(kSongSegment);    // to segment mode
	b.setKey(kInsertErase, true);
	run(0.2);
	press(kCassette);       // "PooF"
	press(kEnter);          // cleared, a beep
	b.setKey(kInsertErase, false);
	run(0.5);
	if (!tapeHalves.empty()) {
		const auto cleared = b.saveState();
		press(kCassette);     // "CASS"
		press(kLoadMetTrig);  // "LOAd"
		bool high = false;
		double slots = 0;
		for (const bool isLong : tapeHalves) {
			high = !high;
			b.setSyncIn(high);
			slots += (isLong ? tape::kLongUs : tape::kShortUs) * 1e-6 * kSlotHz;
			for (; slots >= 1; slots -= 1)
				b.runSlot();
		}
		run(1.0);
		// "GOOd" (anode 3 the leftmost digit; the point masked)
		const uint8_t good[4] = {0xE5, 0x2D, 0x2D, 0x3D};
		bool ok = true;
		for (int i = 0; i < 4; ++i)
			ok = ok && (b.displayLatch(3 - i) & 0xFD) == good[i];
		if (!ok)
			b.loadState(cleared.data(), cleared.size());
	}
	b.reset();              // power cycle
	run(2.5);
	return b.saveState();
}

Machine::Display Machine::display() const
{
	Display d;
	if (!m_powered)
		return d;
	for (int i = 0; i < 4; ++i) {
		const int anode = 3 - i; // ANOD3 is the leftmost digit
		if (m_board.displayAge(anode) < kDisplayPersistSlots)
			d.digits[size_t(i)] = m_board.displayLatch(anode);
	}
	if (m_board.displayAge(4) < kDisplayPersistSlots)
		d.leds = m_board.displayLatch(4);
	return d;
}

void Machine::render(float *mix, float *const *jacks, int n)
{
	for (int j = 0; j < kJacks; ++j)
		m_want[size_t(j + 1)] = jacks && jacks[j];
	m_want[0] = true;
	static const std::array<bool, 10> kNone{};
	const float scale = float(1.0 / kVoltsFullScale);
	for (int i = 0; i < n; ++i) {
		if (!m_powered) {
			mix[i] = 0;
			if (jacks)
				for (int j = 0; j < kJacks; ++j)
					if (jacks[j])
						jacks[j][i] = 0;
			continue;
		}
		// run slots until the resampler has the next host sample; asleep, the analog board is
		// skipped and the resampler takes the settled frame (its timing goes on, so waking changes
		// nothing)
		bool due = false;
		while (!due) {
			const int ch = m_board.runSlot();
			const bool moved = m_board.sampleHold(ch) != m_lastHold[size_t(ch)] || m_board.click() || !m_board.filt(0) ||
			                   !m_board.filt(1) || m_board.directFilt(0) || m_board.directFilt(1);
			m_lastHold[size_t(ch)] = m_board.sampleHold(ch);
			if (m_asleep) {
				if (moved) {
					m_asleep = false;
					m_quietSlots = 0;
				} else {
					due = m_resampler.push(m_sleepIn.data(), m_outFrame.data(), kNone.data());
					continue;
				}
			}
			const bool f0 = m_board.filt(0) && !m_board.directFilt(0);
			const bool f1 = m_board.filt(1) && !m_board.directFilt(1);
			const double v = m_analog.step(ch, m_board.sampleHold(ch), f0, f1, m_board.click());
			m_frame[0] = float(v);
			for (int j = 0; j < kJacks; ++j)
				m_frame[size_t(j + 1)] = float(m_analog.jack(j));
			m_quietSlots = moved ? 0 : m_quietSlots + 1;
			due = m_resampler.push(m_frame.data(), m_outFrame.data(), m_want.data());
		}
		// the hiss, on top whether the analog board sleeps or not
		const double tomHz[2] = {m_analog.tomCutoff(0), m_analog.tomCutoff(1)};
		if (m_hissOn)
			m_hiss.sample(tomHz, m_analog.mixR(), m_analog.clickPathR(), m_hissOut.data());
		if (m_asleep) {
			mix[i] = (m_sleepOut[0] + m_hissOut[0]) * scale;
			if (jacks)
				for (int j = 0; j < kJacks; ++j)
					if (jacks[j])
						jacks[j][i] = (m_sleepOut[size_t(j + 1)] + m_hissOut[size_t(j + 1)]) * scale;
			continue;
		}
		mix[i] = (m_outFrame[0] + m_hissOut[0]) * scale;
		if (jacks)
			for (int j = 0; j < kJacks; ++j)
				if (jacks[j])
					jacks[j][i] = (m_outFrame[size_t(j + 1)] + m_hissOut[size_t(j + 1)]) * scale;
		if (m_quietSlots > kSleepSlots && m_analog.steady(1e-9)) {
			// settled: silence becomes exact zeros (the analog board at rest exactly), anything else
			// (a held DC) the outputs as they stand, every jack's included
			bool silent = std::fabs(m_frame[0]) < 1e-9f;
			for (int j = 0; j < kJacks && silent; ++j)
				silent = std::fabs(m_frame[size_t(j + 1)]) < 1e-9f;
			m_asleep = true;
			if (silent) {
				m_analog.reset();
				m_resampler.setPhase(m_resampler.phase());
				m_sleepOut.fill(0);
				m_sleepIn.fill(0);
			} else {
				m_sleepIn = m_frame;
				for (int k = 0; k < 10; ++k)
					m_sleepOut[size_t(k)] = m_want[size_t(k)] || k == 0 ? m_outFrame[size_t(k)] : m_frame[size_t(k)];
			}
		}
	}
}

} // namespace drumulator
