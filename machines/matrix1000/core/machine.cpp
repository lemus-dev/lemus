#include "machine.h"

#include <algorithm>
#include <cmath>

namespace matrix1000 {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRail = 10.5; // TL07x output swing on +-12 V
constexpr double kTuneOffset = 2e-3; // U4 (LM311) input offset
constexpr int kQuietLimit = 1 << 28;    // a counter's look-ahead (134 s of E)
constexpr double kSleepGain = 1e-6;   // a voice's VCAs shut: -120 dB
constexpr double kSleepVolts = 1e-5;  // -120 dB of the 10 V full scale at the summer

double onePole(double hz, double rate) { return 1.0 - std::exp(-2 * kPi * hz / rate); }

double audioTaper(double x)
{
    x = std::clamp(x, 0.0, 1.0);
    constexpr double a = 4.394; // 10 % at mid rotation [C: VR1's taper not given]
    return (std::exp(a * x) - 1) / (std::exp(a) - 1);
}

double softClip(double v, double rail) { return rail * std::tanh(v / rail); }

} // namespace

// The WAVE level (U705 Q4, Q5 through R715 82K, R717 43K into Q701's base; its emitter through
// R746 5.1K to the WAVE line, R701 33K to -5 V), for the two bits.
double Machine::waveLevel(bool q4, bool q5)
{
    const double r4 = 82e3, r5 = 43e3, re = 5.1e3, rl = 33e3, beta = 200, vbe = 0.65;
    const double rth = 1 / (1 / r4 + 1 / r5);
    const double vth = rth * ((q4 ? 5.0 : 0.0) / r4 + (q5 ? 5.0 : 0.0) / r5);
    // WAVE = Ve - re Ie, Ie = (WAVE + 5) / rl, Ve = vth - vbe - rth Ie / (beta + 1).
    // Ie = (vth - vbe + 5) / (re + rl + rth / (beta + 1)), zero if negative (Q701 off).
    const double ie = std::max(0.0, (vth - vbe + 5) / (re + rl + rth / (beta + 1)));
    return ie * rl - 5;
}

namespace {
} // namespace

Machine::Machine(const uint8_t* os, const uint8_t* patches)
    : m_os(os, os + 0x8000), m_patches(patches, patches + 0x10000), m_board(m_os.data(), m_patches.data())
{
    for (auto& v : m_voices)
    {
        v.resetsA.reserve(16);
        v.resetsB.reserve(16);
        v.fallsB.reserve(16);
        v.syncResets.reserve(16);
    }
}

void Machine::prepare(double hostRate)
{
    if (m_prepared && hostRate == m_hostRate)
        return;
    m_prepared = true;
    m_hostRate = hostRate;
    // The analog side at 2x the host rate (4x up to 0.1.0; improvements.md, 2026-12-13): the
    // converters band-limit each edge (blep.h), the filter steps in halves near the top (cem3396.cpp)
    // and the tune comparator's edges fall inside the sample (run()).
    constexpr int os = 2;
    m_rate = hostRate * os;
    m_cyclesPerSample = kCpuHz / m_rate;
    for (size_t i = 0; i < m_voices.size(); ++i)
    {
        m_voices[i].chip.prepare(m_rate);
        m_voices[i].chip.seed(uint32_t(0x9e3779b9u * (i + 1)));
    }
    const double dt = 1.0 / m_rate;
    const double tauSmooth = rSmooth * cHeld * cOut / (cHeld + cOut);
    m_relaxTau = std::exp(-dt / tauSmooth);
    m_vcaK = 1 - std::exp(-dt / (rVca * cVca));
    // The noise generator: a clipped amplifier of junction noise (Q703 into U714), near-binary: a
    // random telegraph whose spectrum falls from its corner, through a one-pole at the top, AC-coupled
    // by C740 0.1 uF into R739 100K (16 Hz). [F: freesound 835192, a Matrix-1000's noise oscillator,
    // filter open: against 1 kHz 0 dB at 50 Hz, -1.5 at 4 kHz, -4.8 at 8 kHz, -9.6 at 12 kHz; the
    // telegraph's corner 6.2 kHz and the one-pole at 20 kHz give -0.2, -1.7, -4.8, -8.0.]
    {
        const double flips = kPi * 6200.0; // a telegraph's corner is its flip rate over pi
        m_noiseFlip = (1 - std::exp(-2 * flips / m_rate)) / 2;
    }
    m_noiseLpK = onePole(20000.0, m_rate);
    m_noiseHpK = onePole(1 / (2 * kPi * 100e3 * 0.1e-6), m_rate);
    m_sumLpK = onePole(1 / (2 * kPi * 10e3 * 470e-12), m_rate);   // R4 // C6
    m_tuneLpK = onePole(1 / (2 * kPi * 100e3 * 470e-12), m_rate); // R2 // C5
    m_tuneHpK = onePole(1 / (2 * kPi * 230e3 * 33e-9), m_rate);   // C7 into R6 + R7
    m_tuneInK = onePole(1 / (2 * kPi * 10e3 * 1e-9), m_rate);     // R6 into C6
    m_outHpK = onePole(1 / (2 * kPi * 10e3 * 4.7e-6), m_rate);    // C4 into a 10K load
    m_sleepSamples = int(0.1 * m_rate);
    m_dec.setStages(1);
    m_buf.assign(size_t(os), 0);
}

void Machine::powerOn()
{
    for (auto& p : m_pit)
        p.reset();
    m_board.powerOn();
    m_pitTime.fill(m_board.now());
    for (int c = 0; c < 4; ++c)
        for (int k = 0; k < 3; ++k)
        {
            m_counterTime[size_t(c)][size_t(k)] = m_board.now();
            m_counterEdge[size_t(c)][size_t(k)] = m_board.now() + uint64_t(m_pit[size_t(c)].quiet(k, kQuietLimit));
        }
    m_cycle = double(m_board.now());
    for (auto& v : m_voices)
    {
        v.chip.reset();
        v.cv = {};
        v.lin = v.log = 0;
        v.syncResets.clear();
        v.gateHighAt = -1;
        v.asleep = false;
        v.quiet = 0;
    }
    m_global = {};
    m_selGroup = -1;
    m_l1 = m_l2 = 0;
    m_l3 = 0x3f;
    m_sum = m_tuneAmp = m_tuneHp = m_tuneIn = m_tuneInPrev = m_outHp = 0;
    m_tune = false;
    m_dec.reset();
}

double Machine::dacVolts(int code, bool range1, bool range2) const
{
    const auto& d = dac;
    const double ifs = d.fullScale * d.vref / d.rRef;
    // U707: the DAC's current against R732, its offset trimmed out by RV701 (the service DAC zero).
    const double v707 = -d.r732 * ifs * double(code) / 4096.0;
    const double rf = range2 ? d.r723 : 1 / (1 / d.r723 + 1 / d.r725b);
    double ang = -rf * (v707 / d.r722 + (range2 ? d.vref / d.r724 : 0) + (range1 ? d.vref / d.r725 : 0));
    return std::clamp(ang, -kRail, d.clamp);
}

void Machine::dacSelect()
{
    const int code = ((m_dacHi & 0x7f) << 5) | (m_dacLo >> 3);
    const uint16_t a = m_dacAddr;
    m_ang = dacVolts(code, (a >> 7) & 1, (a >> 8) & 1);
    if (m_dacLo & 4)
    {
        m_selGroup = -1; // U715 disabled (E2* from U713 Q1)
        return;
    }
    m_selGroup = (a >> 4) & 7;
    m_selCh = int((((a >> 3) & 1) << 2) | (((a >> 2) & 1) << 1) | ((a >> 1) & 1));
    m_fast = !(m_dacHi & 0x80) && m_selGroup < 6;
}

void Machine::applyEvent(const BoardEvent& e)
{
    switch (e.kind)
    {
        case BoardEvent::Dac:
            if (e.reg == 0)
            {
                m_dacHi = e.data;
                m_dacAddr = e.address;
            }
            else
                m_dacLo = e.data;
            dacSelect();
            break;
        case BoardEvent::Latch:
            if (e.reg < 2)
            {
                uint8_t& l = e.reg == 0 ? m_l1 : m_l2;
                const int bit = e.data >> 1;
                l = uint8_t((e.data & 1) ? (l | (1 << bit)) : (l & ~(1 << bit)));
            }
            else
                m_l3 = e.data;
            break;
        case BoardEvent::Timer:
            break;
    }
}

void Machine::clockChip(int chip, uint64_t to, Voice* /*voices*/, double c0, double /*c1*/)
{
    auto& pit = m_pit[size_t(chip)];
    const bool isA = chip < 2;
    const int first = (chip & 1) * 3;
    // Nothing due in this sample (no write, no gate change, no counter edge): the counters stay where
    // they are, brought up to date lazily as before (CPU round 2).
    {
        bool due = false;
        for (const auto& e : m_board.events())
            if (e.kind == BoardEvent::Timer && e.chip == chip && e.cycle < to)
            {
                due = true;
                break;
            }
        if (!due && isA)
            for (int c = 0; c < 3 && !due; ++c)
            {
                const auto& v = m_voices[size_t(first + c)];
                due = !v.fallsB.empty() || (v.gateHighAt >= 0 && v.gateHighAt < double(to));
            }
        if (!due)
            for (int c = 0; c < 3 && !due; ++c)
                due = m_counterEdge[size_t(chip)][size_t(c)] < to;
        if (!due)
        {
            m_pitTime[size_t(chip)] = std::max(m_pitTime[size_t(chip)], to);
            return;
        }
    }
    // This chip's writes and (for A) the sync gate's changes, in order.
    struct Ev
    {
        uint64_t cycle;
        int counter; // -1: a register write
        uint8_t reg, data;
        bool level;
    };
    Ev evs[64];
    int n = 0;
    for (const auto& e : m_board.events())
        if (e.kind == BoardEvent::Timer && e.chip == chip && e.cycle < to && n < 48)
            evs[n++] = {e.cycle, -1, e.reg, e.data, false};
    if (isA)
    {
        // GATEAn dips at each fall of CLKBn and returns syncCycles later (maybe in a later sample).
        for (int c = 0; c < 3; ++c)
        {
            auto& v = m_voices[size_t(first + c)];
            const uint64_t from = m_pitTime[size_t(chip)];
            if (v.gateHighAt >= 0 && v.gateHighAt < double(to) && n < 64)
            {
                evs[n++] = {std::max(uint64_t(v.gateHighAt), from), c, 0, 0, true};
                v.gateHighAt = -1;
            }
            for (const double f : v.fallsB)
            {
                if (n >= 62)
                    break;
                evs[n++] = {std::max(uint64_t(f), from), c, 0, 0, false};
                const double hi = f + syncCycles;
                if (hi < double(to))
                    evs[n++] = {uint64_t(hi), c, 0, 0, true};
                else
                    v.gateHighAt = hi;
            }
        }
    }
    // by cycle, those of one cycle as they came (std::stable_sort takes memory on Linux)
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && evs[j].cycle < evs[j - 1].cycle; --j)
            std::swap(evs[j], evs[j - 1]);

    auto edge = [&](int c, uint64_t cycle, bool rising) {
        auto& v = m_voices[size_t(first + c)];
        const double at = double(cycle) - c0;
        if (isA)
        {
            if (rising)
                v.resetsA.push_back(at);
        }
        else if (rising)
            v.resetsB.push_back(at);
        else
            v.fallsB.push_back(double(cycle));
    };
    // Each counter is brought up to date only where something happens: its next edge (from quiet()),
    // a write, a gate (CPU round 1: no per-sample countDown; the same clocks at the same cycles).
    auto& ct = m_counterTime[size_t(chip)];
    auto& next = m_counterEdge[size_t(chip)];
    auto advance = [&](uint64_t until) {
        for (int c = 0; c < 3; ++c)
        {
            uint64_t& t = ct[size_t(c)];
            while (next[size_t(c)] < until)
            {
                if (next[size_t(c)] > t)
                {
                    pit.countDown(c, int(next[size_t(c)] - t));
                    t = next[size_t(c)];
                }
                const bool before = pit.out(c);
                pit.clock(c);
                if (pit.out(c) != before)
                    edge(c, t, !before);
                ++t;
                next[size_t(c)] = t + uint64_t(pit.quiet(c, kQuietLimit));
            }
        }
        m_pitTime[size_t(chip)] = std::max(m_pitTime[size_t(chip)], until);
    };
    // Before a write or a gate at `at`: the counts up to it (no edge on the way: advance(at) ran).
    auto bringTo = [&](uint64_t at) {
        for (int c = 0; c < 3; ++c)
            if (ct[size_t(c)] < at)
            {
                pit.countDown(c, int(at - ct[size_t(c)]));
                ct[size_t(c)] = at;
            }
    };
    auto rescan = [&]() {
        for (int c = 0; c < 3; ++c)
            next[size_t(c)] = ct[size_t(c)] + uint64_t(pit.quiet(c, kQuietLimit));
    };
    for (int i = 0; i < n; ++i)
    {
        advance(evs[i].cycle);
        bringTo(evs[i].cycle);
        if (evs[i].counter < 0)
        {
            bool before[3];
            for (int c = 0; c < 3; ++c)
                before[c] = pit.out(c);
            pit.write(evs[i].reg, evs[i].data);
            for (int c = 0; c < 3; ++c)
                if (pit.out(c) != before[c])
                    edge(c, evs[i].cycle, !before[c]);
        }
        else
        {
            // GATEAn = SYNC1 OR (R107 pulled up, C103 from CLKBn): low for a moment at CLKBn's fall.
            const bool sync1 = !(m_l3 & 0x08);
            const bool level = evs[i].level || !sync1;
            const int c = evs[i].counter;
            const bool before = pit.out(c);
            pit.setGate(c, level);
            if (pit.out(c) != before)
                edge(c, evs[i].cycle, !before);
        }
        rescan();
    }
    advance(to);
}

double Machine::noise()
{
    if (std::uniform_real_distribution<double>(0.0, 1.0)(m_rng) < m_noiseFlip)
        m_noiseSign = -m_noiseSign;
    m_noiseLp += (m_noiseSign - m_noiseLp) * m_noiseLpK;
    m_noiseHp += (m_noiseLp - m_noiseHp) * m_noiseHpK;
    // Centred on 5/48 Vcc (1.25 V), peaks within 0 and 5/24 Vcc (DS p. 11).
    return 1.25 + 1.0 * (m_noiseLp - m_noiseHp);
}

bool Machine::asleep() const
{
    for (const auto& v : m_voices)
        if (!v.asleep)
            return false;
    return true;
}

int Machine::voicesAsleep() const
{
    int n = 0;
    for (const auto& v : m_voices)
        n += v.asleep;
    return n;
}

void Machine::run(float* out, int n)
{
    const double dt = 1.0 / m_rate;
    const double kOnHeld = 1.0 / (dac.rOn * cHeld), kOnOut = 1.0 / (dac.rOn * cOut);
    const double wHeld = cHeld / (cHeld + cOut), wOut = cOut / (cHeld + cOut);
    std::array<double, 4> waves {waveLevel(false, false), waveLevel(true, false), waveLevel(false, true), waveLevel(true, true)};

    const double taper = audioTaper(m_volume); // VOLUME changes between blocks (CPU round 2: out of the loop)
    for (int i = 0; i < n; ++i)
    {
        for (int k = 0; k < int(m_buf.size()); ++k)
        {
            const double c0 = m_cycle, c1 = m_cycle + m_cyclesPerSample;
            const uint64_t to = uint64_t(c1);
            m_board.run(to);
            auto& events = m_board.events();

            // The DAC and the latches, in order, with the selected S&H charging between them.
            auto charge = [&](double seconds) {
                if (m_selGroup < 0 || seconds <= 0)
                    return;
                CvCell& c = m_selGroup < 6 ? m_voices[size_t(m_selGroup)].cv[size_t(m_selCh)]
                                           : m_global[size_t((m_selGroup - 6) * 8 + m_selCh)];
                if (seconds != m_chargeSeconds)
                {
                    m_chargeSeconds = seconds;
                    m_chargeHeld = std::exp(-seconds * kOnHeld);
                    m_chargeOut = std::exp(-seconds * kOnOut);
                }
                c.charge(m_ang, m_chargeHeld, m_chargeOut, m_fast);
            };
            double tPrev = c0;
            for (const auto& e : events)
            {
                if (e.kind == BoardEvent::Timer || e.cycle >= to)
                    continue;
                const double at = std::max(double(e.cycle), tPrev);
                charge((at - tPrev) / kCpuHz);
                tPrev = at;
                applyEvent(e);
            }
            charge((c1 - tPrev) / kCpuHz);

            // The DCO timers: B first (their falls sync A), then A.
            for (auto& v : m_voices)
            {
                v.resetsA.clear();
                v.resetsB.clear();
                v.fallsB.clear();
            }
            clockChip(2, to, m_voices.data(), c0, c1);
            clockChip(3, to, m_voices.data(), c0, c1);
            const bool sync2 = !(m_l3 & 0x04);
            if (sync2)
                for (auto& v : m_voices)
                    for (const double f : v.fallsB)
                        v.syncResets.push_back(f + syncCycles);
            clockChip(0, to, m_voices.data(), c0, c1);
            clockChip(1, to, m_voices.data(), c0, c1);
            if (m_tap)
                for (const auto& e : events)
                    if (e.cycle < to)
                        m_tap(m_tapUser, e);
            // What the CPU did past `to` (it finishes its instruction) waits for the next sample.
            events.erase(std::remove_if(events.begin(), events.end(), [to](const BoardEvent& e) { return e.cycle < to; }), events.end());

            // The voices.
            const bool nd = m_l1 & 0x40;
            const double noiseV = nd ? noise() : std::numeric_limits<double>::quiet_NaN();
            if (!nd)
                noise(); // the generator runs on (its state), unheard
            const double select = waves[size_t(((m_l3 >> 4) & 1) | (((m_l3 >> 5) & 1) << 1))];
            double current = 0;
            for (int vi = 0; vi < kVoices; ++vi)
            {
                auto& v = m_voices[size_t(vi)];
                // SYNC2's ramp resets due in this sample.
                for (size_t s = 0; s < v.syncResets.size();)
                {
                    if (v.syncResets[s] < c1)
                    {
                        v.resetsA.push_back(v.syncResets[s] - c0);
                        v.syncResets.erase(v.syncResets.begin() + long(s));
                    }
                    else
                        ++s;
                }
                if (v.resetsA.size() > 1)
                    std::sort(v.resetsA.begin(), v.resetsA.end());
                double ra[16], rb[16];
                int na = 0, nb = 0;
                for (const double c : v.resetsA)
                    if (na < 16)
                        ra[na++] = std::clamp(c / m_cyclesPerSample, 0.0, 1.0);
                for (const double c : v.resetsB)
                    if (nb < 16)
                        rb[nb++] = std::clamp(c / m_cyclesPerSample, 0.0, 1.0);
                auto& p = v.pins;
                p.waveA = v.cv[0].out;
                p.freq = v.cv[1].out;
                p.log = v.log;
                p.pwA = v.cv[3].out;
                p.linear = v.lin;
                p.pwB = v.cv[5].out;
                p.mod = v.cv[6].out;
                p.waveB = v.cv[7].out;
                p.balance = m_global[size_t(vi)].out;
                p.res = vi < 2 ? m_global[size_t(6 + vi)].out : m_global[size_t(8 + vi - 2)].out;
                p.select = select;
                p.rtA = (m_l1 >> vi) & 1 ? 1 / (1 / 36e3 + 1 / 510e3) : 510e3;
                p.rtB = (m_l2 >> vi) & 1 ? 1 / (1 / 36e3 + 1 / 510e3) : 510e3;
                if (out == nullptr)
                    continue;
                // Sleep: a voice whose VCAs are shut and whose output has been silent (under -120 dB)
                // for 100 ms isn't computed but for its converters and C109 (coast); it wakes as soon as
                // its VCA CVs open it.
                const double gain = v.chip.vcaGain(p);
                if (v.asleep)
                {
                    if (gain < kSleepGain)
                    {
                        v.chip.coast(p, ra, na, holdA, rb, nb, holdB, noiseV);
                        continue;
                    }
                    v.asleep = false;
                    v.quiet = 0;
                }
                const double iv = v.chip.process(p, ra, na, holdA, rb, nb, holdB, noiseV, gain);
                current += iv;
                if (gain < kSleepGain && std::fabs(iv) * 10e3 < kSleepVolts)
                {
                    if (++v.quiet >= m_sleepSamples)
                        v.asleep = true;
                }
                else
                    v.quiet = 0;
            }

            // The S&H cells relax: 33 nF and 6.8 nF through 1M, the bias current, the VCA pins' RC.
            auto relax = [&](CvCell& c) { c.relax(m_relaxTau, wHeld, wOut, iBias * dt / cOut); };
            for (auto& v : m_voices)
            {
                for (auto& c : v.cv)
                    relax(c);
                v.lin += (v.cv[4].out - v.lin) * m_vcaK;
                v.log += (v.cv[2].out - v.log) * m_vcaK;
            }
            for (auto& c : m_global)
                relax(c);

            // The summer, or (muted) the tune path: U3 sends the voices' current to U2:B instead.
            const bool mute = m_l3 & 0x02;
            m_sum += ((mute ? 0.0 : softClip(-10e3 * current, kRail)) - m_sum) * m_sumLpK;
            m_tuneAmp += ((mute ? softClip(-100e3 * current, kRail) : 0.0) - m_tuneAmp) * m_tuneLpK;
            m_tuneHp += (m_tuneAmp - m_tuneHp) * m_tuneHpK;
            m_tuneIn += ((m_tuneAmp - m_tuneHp) - m_tuneIn) * m_tuneInK;
            // LM311: output off (pulled up) while + is above -, with its input offset [D: 2 mV typ]:
            // the voices' own noise alone doesn't toggle it, which the resonance tune relies on.
            const bool tune = m_tuneIn > kTuneOffset;
            if (tune != m_tune)
            {
                m_tune = tune;
                // The LM311 is continuous: its edge at the crossing's instant inside the sample (linear
                // between the two samples), handed on one sample late so the board hasn't passed it. At
                // the sample's own time (10.4 us at 2x of 48 kHz) the firmware's wave calibration, which
                // trims to 8 cycles (4 us), failed on every voice (BAD WAVE).
                const double d = m_tuneIn - m_tuneInPrev;
                const double f = d != 0 ? std::clamp((kTuneOffset - m_tuneInPrev) / d, 0.0, 1.0) : 1.0;
                m_board.setTunePulse(uint64_t(c0 + m_cyclesPerSample * (1 + f)), tune);
            }
            m_tuneInPrev = m_tuneIn;
            double vol = softClip(m_sum * taper, kRail);
            m_outHp += (vol - m_outHp) * m_outHpK;
            if (current == 0 && std::fabs(m_sum) < 1e-9 && std::fabs(vol - m_outHp) < 1e-9 && std::fabs(m_outHp) < 1e-9)
                m_sum = m_outHp = vol = 0; // every voice asleep and the output stage settled: exact zeros
            m_buf[size_t(k)] = float((vol - m_outHp) / kFullScale);
            m_cycle = c1;
        }
        if (out != nullptr)
            out[i] = m_dec.process(m_buf.data());
    }
}

} // namespace matrix1000
