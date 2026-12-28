#include "sp12/core/unit.h"

#include <cstddef>
#include <algorithm>
#include <cmath>

namespace sp12 {

// PLAY 1-8 in the key matrix (docs/circuit/cpu.md 5.2). The schematic's PLAY 1-5 are row 0
// columns 0-4 and PLAY 6-8 row 1 columns 0-2, but the B2 program ROM (the Rev 2 panel) reads them
// mirrored: the pad left of the others, printed BASS 1 / TOM 1 / HIHAT 1 / USER 1, is the
// schematic's PLAY 8 (the service manual: "some take a B1 ROM, some take a B2 ... or the play
// buttons will be backwards"). Checked on the firmware: this order plays BASS 1 on the BASS output
// from the leftmost pad, and a sample lands on USER 1 there.
const int Unit::kPadKeys[8] = {7, 6, 5, 4, 3, 2, 1, 0};

namespace {
// Keys for the firmware's Clear All Memory (owner's manual 2L): SET-UP, 2 3 (SPECIAL), 1 2, YES.
constexpr int kSetUp = 4 * 5 + 2, kOne = 7 * 5 + 1, kTwo = 7 * 5 + 2, kThree = 7 * 5 + 3, kYes = 6 * 5 + 4;
// The dynamic buttons' peak detector (analog.md / cpu.md 5.4): the ADC reads it from about 20 at
// rest; it falls with R6 2.2M x C4 0.02 µF. The sensitivity trim (front panel RT1/RT11) is set as
// the service manual says, so the hardest hit reads 200 in the debug EPROM's test 16 (the firmware
// reads the peak a few ms after the hit, so the peak itself is set a little higher:
// tools/service/check.py checks the reading).
constexpr double kDynRest = 20.0 / 255.0, kDynSpan = 192.0 / 255.0, kDynTau = 2.2e6 * 0.02e-6;
} // namespace

Unit::Unit(const Roms &roms) : m_board(roms.program, roms.sound, roms.logProm)
{
	m_voice.load(roms.sound);
	m_dynamic = kDynRest;
	m_board.setDynamic(m_dynamic);
	for (int i = 0; i < 8; ++i)
		m_board.setSlider(i, 0.5);
	prepare(48000);
}

void Unit::powerOn(bool ahead)
{
	m_board.powerOn();
	m_analog.reset();
	m_voice.reset();
	if (!voiceMode() && ahead)
		runHeadless(2.5);
}

void Unit::midi(uint8_t byte)
{
	if (voiceMode())
		m_voice.midi(byte);
	else
		m_board.midiIn(byte);
	wake();
}

void Unit::runHeadless(double seconds)
{
	const auto frames = uint64_t(seconds * kFrameRate);
	for (uint64_t f = 0; f < frames; ++f)
		m_board.runFrame();
}

void Unit::clearAllMemory()
{
	if (voiceMode()) {
		powerOn();
		return;
	}
	m_board.powerOn();
	runHeadless(2.5);
	for (int k : {kSetUp, kTwo, kThree, kOne, kTwo, kYes}) {
		m_board.setKey(k, true);
		runHeadless(0.05);
		m_board.setKey(k, false);
		runHeadless(0.25);
	}
	// the firmware clears and starts again
	runHeadless(3.0);
}

void Unit::prepare(double hostRate, int mostSamples)
{
	m_rate = hostRate;
	m_dMix = Decimator(kAnalogRate, hostRate);
	m_dMet = Decimator(kAnalogRate, hostRate);
	for (auto &d : m_dCh)
		d = Decimator(kAnalogRate, hostRate);
	size_t room = 8192; // a host's block and what a frame adds: the audio thread doesn't grow it
	while (room < 2 * size_t(std::max(0, mostSamples)))
		room *= 2;
	for (auto &q : m_q)
		q.assign(room, 0.0f);
	m_qHead = 0;
	m_have = 0;
	m_zeroIn = 0;
	m_input.prepare(hostRate, m_dMix.latencyOut());
	m_hiss.prepare(hostRate);
}

int Unit::latency() const { return int(std::lround(m_dMix.latencyOut())); }

void Unit::pad(int n, bool down, double force)
{
	if (n < 0 || n >= 8 || voiceMode()) // voice mode: the panel's keys do nothing
		return;
	if (down) // the piezo's peak, held by C4
		m_dynamic = std::max(m_dynamic, kDynRest + kDynSpan * std::clamp(force, 0.0, 1.0));
	m_board.setKey(kPadKeys[n], down);
	wake();
}

void Unit::key(int k, bool down)
{
	if (voiceMode())
		return;
	m_board.setKey(k, down);
	wake();
}

void Unit::frame()
{
	// the SAMPLE input, converted by the SAR this frame (core/sampling.h)
	if (m_board.sampling())
		m_board.setSar(m_input.frame(m_board.latch88() & 0x30, samplePot));
	else
		m_input.skip();
	// the dynamic buttons' peak falls back to rest
	m_dynamic = kDynRest + (m_dynamic - kDynRest) * std::exp(-1.0 / (kFrameRate * kDynTau));
	m_board.setDynamic(m_dynamic);

	if (voiceMode())
		m_voice.frame(m_board);
	const auto &f = m_board.runFrame();
	bool sound = false;
	for (int c = 0; c < 8; ++c)
		if (f.level[size_t(c)] != 0 && f.sample[size_t(c)] != 0x800)
			sound = true;
	const bool click = (m_board.latch88() & 0x80) != 0; // the metronome's, which has no channel
	sound = sound || click;
	if (sound || m_wakeFrames > 0) {
		m_asleep = false;
		m_zeroIn = 0;
	}
	if (m_wakeFrames > 0)
		--m_wakeFrames;

	float mix[kSlots], met[kSlots], ch[8][kSlots];
	float *chp[8];
	for (int c = 0; c < 8; ++c)
		chp[c] = ch[c];
	const int kernel = 4 * 64 * 8; // input samples that flush any decimator's history
	if (m_asleep)
		m_analog.idleFrame(m_board.latch88());
	else {
		m_analog.runFrame(f, m_board.latch88(), mix, chp, met);
		if (!click && m_analog.settled()) {
			std::fill(std::begin(mix), std::end(mix), 0.0f);
			std::fill(std::begin(met), std::end(met), 0.0f);
			for (auto &c : ch)
				std::fill(std::begin(c), std::end(c), 0.0f);
			m_zeroIn += kSlots;
			if (m_zeroIn >= kernel) {
				m_asleep = true;
				m_analog.quiesce();
			}
		} else
			m_zeroIn = 0;
	}
	// every decimator takes every frame (silence where its output isn't wanted, which costs nothing
	// once its kernel holds only zeros), so they all make the same number of samples
	static const float kZero[kSlots] = {};
	if (m_have + kSlots > m_q[0].size())
		growQueues(m_have + kSlots);
	const size_t mask = m_q[0].size() - 1, at = m_qHead + m_have;
	const auto push = [&](Decimator &d, int k, const float *x) {
		float tmp[kSlots];
		const int got = d.process(x, kSlots, tmp, kSlots);
		auto &q = m_q[size_t(k)];
		for (int j = 0; j < got; ++j)
			q[(at + size_t(j)) & mask] = tmp[j];
		return got;
	};
	const bool live = !m_asleep;
	const int got = push(m_dMix, 0, live ? mix : kZero);
	push(m_dMet, 1, live && m_wantMet ? met : kZero);
	for (int c = 0; c < 8; ++c)
		push(m_dCh[size_t(c)], 2 + c, live && m_wantCh[c] ? ch[c] : kZero);
	m_have += size_t(got);
}

void Unit::growQueues(size_t need)
{
	size_t cap = m_q[0].size();
	while (cap < need)
		cap *= 2;
	const size_t mask = m_q[0].size() - 1;
	for (auto &q : m_q) {
		std::vector<float> n(cap, 0.0f);
		for (size_t j = 0; j < m_have; ++j)
			n[j] = q[(m_qHead + j) & mask];
		q.swap(n);
	}
	m_qHead = 0;
}

void Unit::process(const float *in, float *mix, float *const *channels, float *metronome, int n)
{
	for (int c = 0; c < 8; ++c)
		m_wantCh[c] = channels != nullptr && channels[c] != nullptr;
	m_wantMet = metronome != nullptr;
	m_input.push(in, n);
	while (m_have < size_t(n))
		frame();
	const size_t cap = m_q[0].size();
	const auto take = [&](int k, float *out) {
		const size_t first = std::min(size_t(n), cap - m_qHead); // up to the ring's end, then from its start
		std::copy_n(m_q[size_t(k)].data() + m_qHead, first, out);
		std::copy_n(m_q[size_t(k)].data(), size_t(n) - first, out + first);
	};
	take(0, mix);
	if (metronome != nullptr)
		take(1, metronome);
	for (int c = 0; c < 8; ++c)
		if (m_wantCh[c])
			take(2 + c, channels[c]);
	m_qHead = (m_qHead + size_t(n)) & (cap - 1);
	m_have -= size_t(n);
	// the outputs' hiss (core/hiss.h), on whether the rest sleeps or not
	const double poles[2] = {m_analog.dynamicFilter(0).poleHz(), m_analog.dynamicFilter(1).poleHz()};
	const double rfb = m_analog.mixFeedbackOhms();
	if (std::none_of(std::begin(m_wantCh), std::end(m_wantCh), [](bool b) { return b; })) {
		for (int i = 0; i < n; ++i) // MIX OUT's alone
			mix[i] += float(m_hiss.sampleMix(poles, rfb, m_analog.plugged) / Analog::kOutVoltsFullScale);
	} else {
		for (int i = 0; i < n; ++i) {
			double ch[8], hm;
			m_hiss.sample(poles, rfb, m_analog.plugged, ch, hm);
			mix[i] += float(hm / Analog::kOutVoltsFullScale);
			for (int c = 0; c < 8; ++c)
				if (m_wantCh[c])
					channels[c][i] += float(ch[c] / Analog::kOutVoltsFullScale);
		}
	}
}

} // namespace sp12
