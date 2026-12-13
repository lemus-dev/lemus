#include "cem3396.h"

#include <algorithm>
#include <cmath>

namespace matrix1000 {

namespace {

constexpr double kPi = 3.14159265358979323846;

// Trapezoidal gain for a pole at w (rad/s), prewarped while in the band, joined smoothly to the
// plain bilinear gain above (machines/xpander/core/cem3372.cpp).
double warp(double w, double T)
{
    const double x = w * T / 2;
    if (x < 1.0)
        return std::tan(x);
    return x + (std::tan(1.0) - 1.0) * std::exp(1.0 - x);
}

double frac(double x) { return std::clamp(x, 1e-9, 1.0); }

// Above this cutoff the filter steps in two halves a sample: at 2x a self-oscillating filter near the
// top otherwise whistles flat and loud (18.4 kHz at 8x came out at 16.0 kHz, 3-6 dB up: the cells'
// saturation near Nyquist, which the prewarp can't reach); in halves it's within 1 cent of 4x.
constexpr double kSplitW = 2 * kPi * 8000.0;

// The converters' edges are B-spline steps (blep.h), whose sinc^4 droop at 96 kHz is -1.4 dB at
// 15 kHz and -2.5 dB at 20 kHz; [-a, 1 + 2a, -a] on each converter's sum lifts it back (within
// 0.25 dB of an 8x render up to 18 kHz). One sample late, as the B-splines already are.
constexpr double kEmphasis = 0.225;

} // namespace

// ---------------------------------------------------------------------------------------------
// Converter

void Converter::reset()
{
    m_v = 0;
    m_hold = 0;
    m_pulse = true;
    m_bs.reset(0);
    m_bp.reset(1);
}

void Converter::rise(double at, double span, double sv, double vpw)
{
    if (sv <= 0 || span <= 0)
        return;
    const double v0 = m_v;
    double v1 = v0 + sv * span;
    // The corners of the shaper on the way up, and the comparator.
    if (v0 < kBreak1 && v1 >= kBreak1)
        m_bs.corner(-sv * (1 / kBreak1 + 1 / (kBreak2 - kBreak1)), frac(at + (kBreak1 - v0) / sv));
    if (v0 < kBreak2 && v1 >= kBreak2)
        m_bs.corner(sv / (kBreak2 - kBreak1), frac(at + (kBreak2 - v0) / sv));
    if (v0 < vpw && v1 >= vpw)
        m_bp.step(-1.0, frac(at + (vpw - v0) / sv));
    m_v = std::min(v1, kCeiling);
}

void Converter::process(double dt, double slope, const double* resets, int nResets, double hold, double vpw, double external,
                        double& sloped, double& pulse)
{
    if (std::isfinite(external))
    {
        // The capacitor follows the external voltage (osc B's NOISE through Q103).
        m_v = external;
        m_hold = 0;
        sloped = m_bs.push(shaper(m_v));
        pulse = m_bp.push(m_v < vpw ? 1.0 : 0.0);
        return;
    }
    const double sv = std::max(slope, 0.0) * dt; // volts a sample
    double t = 0;
    auto advance = [&](double to) {
        while (t < to)
        {
            if (m_hold > 0)
            {
                const double span = std::min(m_hold / dt, to - t);
                t += span;
                m_hold -= span * dt;
                if (m_hold <= 1e-15)
                {
                    // The pulse ends: the ramp starts again from 0, a corner in the sloped wave.
                    m_hold = 0;
                    m_bs.corner(sv / kBreak1, frac(t));
                }
                continue;
            }
            rise(t, to - t, sv, vpw);
            t = to;
        }
    };
    for (int i = 0; i < nResets; ++i)
    {
        const double r = std::clamp(resets[i], t, 1.0);
        advance(r);
        // The discharge: the ramp drops to 0 (a step in both outputs) and stops (a corner).
        const double s = shaper(m_v);
        if (s != 0)
            m_bs.step(-s, frac(r));
        if (m_hold <= 0)
        {
            const double ds = shaperSlope(m_v) * sv;
            if (ds != 0)
                m_bs.corner(-ds, frac(r));
        }
        const bool before = m_v < vpw, after = 0 < vpw;
        if (before != after)
            m_bp.step(after ? 1.0 : -1.0, frac(r));
        m_v = 0;
        m_hold = hold;
    }
    advance(1.0);
    sloped = m_bs.push(shaper(m_v));
    pulse = m_bp.push(m_v < vpw ? 1.0 : 0.0);
}

// ---------------------------------------------------------------------------------------------
// Cem3396

void Cem3396::prepare(double rate)
{
    m_rate = rate;
    m_capK = 1 - std::exp(-1.0 / rate / (params.rGain * params.cGain));
    m_wFreq = std::numeric_limits<double>::quiet_NaN();
    m_stats = {};
    reset();
}

void Cem3396::reset()
{
    m_a.reset();
    m_b.reset();
    m_s = {};
    m_y = {};
    m_m = {1, 1, 1, 1};
    m_out = 0;
    m_cap = 0;
    m_coasting = false;
    m_uPrev = 0;
    m_ea = {};
    m_eb = {};
}

double Cem3396::mixer(const Pins& pins, const double* resetsA, int nA, double holdA, const double* resetsB, int nB, double holdB,
                      double noiseB, double& sA)
{
    const auto& p = params;
    const double dt = 1.0 / m_rate;

    // The converters.
    double pA, sB, pB;
    m_a.process(dt, pins.waveA / (pins.rtA * p.cT), resetsA, nA, holdA, pins.pwA, std::numeric_limits<double>::quiet_NaN(), sA, pA);
    m_b.process(dt, pins.waveB / (pins.rtB * p.cT), resetsB, nB, holdB, pins.pwB, noiseB, sB, pB);

    // The waveform select: four levels of one CV (DS p. 8). A deselected wave is off: the data sheet's
    // "feedthrough" (-30 dB, DS p. 3 note 4) is the step when switching from no waveform, not a leak.
    constexpr double kLeak = 0.0;
    // The specification table's thresholds (DS p. 3, typical -0.30, +1.3, +2.6 V): the text's looser
    // ranges (p. 8) would put this board's "both" level (-1.25 V) in "B only".
    bool onA, onB;
    if (pins.select < p.selectBoth)
        onA = onB = true;
    else if (pins.select < p.selectNone)
        onA = false, onB = true;
    else if (pins.select < p.selectA)
        onA = onB = false;
    else
        onA = true, onB = false;
    // Each converter's sum: the sloped wave and the pulse, which sits high (one unit at GAIN SET) while
    // the comparator is low: 2.6 V of DC at 0 % width, 0 V at 100 % (DS p. 10).
    double a = (onA ? 1.0 : kLeak) * sA + (1.0 - pA);
    double b = (onB ? 1.0 : kLeak) * sB + (1.0 - pB);
    // Each sum lifted against the edges' droop (kEmphasis); osc B held at the noise isn't made of edges.
    auto emphasise = [](std::array<double, 2>& h, double x) {
        const double y = (1 + 2 * kEmphasis) * h[0] - kEmphasis * (x + h[1]);
        h[1] = h[0];
        h[0] = x;
        return y;
    };
    a = emphasise(m_ea, a);
    const double bLifted = emphasise(m_eb, b);
    if (std::isnan(noiseB))
        b = bLifted;
    // The mixer pair.
    const double gA = 1.0 / (1.0 + std::exp(-(pins.balance - p.balOffset) / p.balScale));
    return gA * a + (1.0 - gA) * b;
}

void Cem3396::coast(const Pins& pins, const double* resetsA, int nA, double holdA, const double* resetsB, int nB, double holdB,
                    double noiseB)
{
    const auto& p = params;
    double sA;
    const double mix = mixer(pins, resetsA, nA, holdA, resetsB, nB, holdB, noiseB, sA);
    // GAIN SET's DC: the filter's loop has unity gain at DC (y4 = u), its noise averages out.
    const double dc = p.unitVolts * mix + p.freqFeed * pins.freq + p.resFeed * pins.res;
    m_cap += (dc - m_cap) * m_capK;
    m_uPrev = p.cellScale * dc;
    m_coasting = true;
}

double Cem3396::process(const Pins& pins, const double* resetsA, int nA, double holdA, const double* resetsB, int nB, double holdB,
                        double noiseB, double gain)
{
    const auto& p = params;
    if (m_coasting)
    {
        // Woken: the filter's cells at the DC C109 followed (each cell's output equals its input at DC).
        m_coasting = false;
        const double y = p.cellScale * m_cap;
        m_s = {y, y, y, y};
        m_y = {y, y, y, y};
        m_m = {1, 1, 1, 1};
        m_out = m_cap;
    }
    double sA;
    const double mix = mixer(pins, resetsA, nA, holdA, resetsB, nB, holdB, noiseB, sA);

    // The filter's own noise, white, at the cells' input.
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    const double white = (double(m_rng >> 8) * (1.0 / 16777216.0) - 0.5) * 3.4641016151377546;
    const double u = p.cellScale * (p.unitVolts * mix + p.freqFeed * pins.freq + p.resFeed * pins.res) +
                     white * p.noiseCells * std::sqrt(m_rate / 2 / 20e3);

    // Filter FM: converter A's sloped wave through the MOD AMOUNT VCA into the frequency control.
    const double m = std::clamp(pins.mod / p.modFull, 0.0, 1.0) * (1 - p.modLeak) + p.modLeak;
    const double fm = -p.voltsPerOctave * p.modOctaves * m * 2 * (sA - 0.5);
    filter(u, pins.freq + fm, pins.res);
    m_out = m_y[3] / p.cellScale; // GAIN SET (volts)

    // The VCAs: GAIN SET into C109 / R123, the current through both gains.
    const double i = (m_out - m_cap) / p.rGain;
    m_cap += (m_out - m_cap) * m_capK;
    const double g = gain >= 0 ? gain : vcaGain(pins);
    // The output current flows against GAIN SET's (pin 23 sinks while GAIN SET is high): only this
    // sense passes OS 1.11's calibration, which times the comparator's high half as the pulse's low
    // part (the duty trim converges from either side) [F: the firmware].
    return -p.outLimit * std::tanh(g * i / p.outLimit);
}

double Cem3396::vcaGain(const Pins& pins) const
{
    const auto& p = params;
    const double lin = std::clamp((pins.linear - p.linOff) / (p.linFull - p.linOff), 0.0, 1.0);
    if (lin == 0)
        return 0;
    double lg;
    if (pins.log < p.logKnee)
        lg = p.logAtKnee * std::pow(10.0, (pins.log - p.logKnee) * p.logDbPerVolt / 20);
    else
        lg = std::min(1.0, p.logAtKnee + (1 - p.logAtKnee) * (pins.log - p.logKnee) / (p.linFull - p.logKnee));
    return lin * lg;
}

void Cem3396::filter(double u, double freq, double res)
{
    solve(u, freq, res);
    m_uPrev = u; // the halves' input runs from here to the next sample's (kSplitW)
}

void Cem3396::solve(double u, double freq, double res)
{
    const auto& p = params;
    const double T = 1.0 / m_rate;
    // Resonance: the loop's gain k from the CV, oscillation at k = 4 (four equal poles).
    const double k = 4.0 * std::max(0.0, res - p.resNone) / (p.resOsc - p.resNone);
    if (!(freq == m_wFreq))
    {
        m_wFreq = freq;
        // The data sheet's range: 14 octaves over -2.5..+5 V.
        m_w0 = 2 * kPi * p.hzAt0 * std::exp2(-std::clamp(freq, -2.6, 5.0) / p.voltsPerOctave);
        // Cells 1-3 share their capacitor value, so their gain (CPU round 1: one tan for three).
        m_wv[0] = m_wv[1] = m_wv[2] = warp(m_w0 * p.cRef / 33e-9, T);
        m_wv[3] = warp(m_w0 * p.cRef / (470e-12 * 70), T);
        m_split = m_w0 > kSplitW;
        if (m_split)
        {
            m_wv2[0] = m_wv2[1] = m_wv2[2] = warp(m_w0 * p.cRef / 33e-9, T / 2);
            m_wv2[3] = warp(m_w0 * p.cRef / (470e-12 * 70), T / 2);
        }
    }
    ++m_stats.solves;
    if (!m_split)
    {
        if (step(u, k, m_wv.data(), false) > 0)
            return;
        ++m_stats.retried;
    }
    const auto s0 = m_s, m0 = m_m;
    int done = 0;
    for (int parts = 2; parts <= kMaxParts && done <= 0; parts *= 2)
    {
        m_s = s0;
        m_m = m0;
        const double t = T / parts;
        double wv[4];
        if (parts == 2 && m_split)
            std::copy(m_wv2.begin(), m_wv2.end(), wv);
        else
        {
            wv[0] = wv[1] = wv[2] = warp(m_w0 * p.cRef / 33e-9, t);
            wv[3] = warp(m_w0 * p.cRef / (470e-12 * 70), t);
        }
        const bool last = parts == kMaxParts;
        done = 1;
        for (int n = 0; n < parts && (done > 0 || (last && done == 0)); ++n)
            done = std::min(done, step(m_split ? m_uPrev + (u - m_uPrev) * (n + 1) / parts : u, k, wv, last));
    }
    if (done > 0)
        return;
    ++m_stats.failures;
    if (done < 0)
    {
        m_s = {};
        m_y = {};
        m_m = {1, 1, 1, 1};
    }
}

int Cem3396::step(double u, double k, const double* wv, bool accept)
{
    const auto& p = params;
    const double v2t = 2 * p.vT;
    const double Lr = p.resPair;
    // First guess: the cells linearised with the last sample's secant gains, zero delay.
    double a[4], b[4];
    for (int i = 0; i < 4; ++i)
    {
        const double g = wv[i] * m_m[size_t(i)];
        a[i] = g / (1 + g);
        b[i] = m_s[size_t(i)] / (1 + g);
    }
    const double A = a[0] * a[1] * a[2] * a[3];
    const double B = ((b[0] * a[1] + b[1]) * a[2] + b[2]) * a[3] + b[3];
    const double y4 = (A * (1 + k) * u + B) / (1 + A * k);
    double y[4];
    {
        double in = (1 + k) * u - k * y4;
        for (int i = 0; i < 4; ++i)
        {
            y[i] = a[i] * in + b[i];
            in = y[i];
        }
    }
    // The loop's input: x1 = u - k Lr tanh((y4 - u) / Lr) (small-signal (1 + k) u - k y4).
    auto x1Of = [&](double y4v) { return u - k * Lr * std::tanh((y4v - u) / Lr); };
    double z[4];
    {
        double x = x1Of(y[3]);
        for (int i = 0; i < 4; ++i)
        {
            z[i] = (x - y[i]) / v2t;
            x = y[i];
        }
    }
    bool converged = false;
    int it = 0;
    double t[4], stepv[4] = {};
    for (; it < kIterations; ++it)
    {
        double q[4], r[4], D[4], E[4];
        for (int i = 0; i < 4; ++i)
        {
            t[i] = std::tanh(z[i]);
            y[i] = m_s[size_t(i)] + wv[i] * v2t * t[i];
            q[i] = wv[i] * v2t * (1 - t[i] * t[i]);
        }
        // No resonance: the pair's term is zero (CPU round 1: its tanh skipped, the same numbers).
        const double tr = k == 0 ? 0.0 : std::tanh((y[3] - u) / Lr);
        r[0] = v2t * z[0] + y[0] - (u - k * Lr * tr);
        D[0] = v2t + q[0];
        for (int i = 1; i < 4; ++i)
        {
            r[i] = v2t * z[i] + y[i] - y[i - 1];
            D[i] = v2t + q[i];
            E[i] = -q[i - 1];
        }
        const double C = k * (1 - tr * tr) * q[3];
        const double al1 = -r[0] / D[0], be1 = -C / D[0];
        const double al2 = (-r[1] - E[1] * al1) / D[1], be2 = -E[1] * be1 / D[1];
        const double al3 = (-r[2] - E[2] * al2) / D[2], be3 = -E[2] * be2 / D[2];
        const double d4 = (-r[3] - E[3] * al3) / (D[3] + E[3] * be3);
        const double d[4] = {al1 + be1 * d4, al2 + be2 * d4, al3 + be3 * d4, d4};
        double big = 0, moved = 0;
        for (int i = 0; i < 4; ++i)
            big = std::max(big, std::fabs(d[i]));
        const double scale = big > 2 ? 2 / big : 1;
        for (int i = 0; i < 4; ++i)
        {
            stepv[i] = scale * d[i];
            z[i] += stepv[i];
            moved = std::max(moved, std::fabs(d[i]) * D[i]);
        }
        if (moved < 1e-12)
        {
            converged = true;
            ++it;
            break;
        }
    }
    m_stats.iterations += it;
    m_stats.worst = std::max(m_stats.worst, it);
    if (!std::isfinite(z[0] + z[1] + z[2] + z[3]))
        return -1;
    if (!converged && !accept)
        return 0;
    for (int i = 0; i < 4; ++i)
    {
        const double tz = converged ? t[i] + (1 - t[i] * t[i]) * stepv[i] : std::tanh(z[i]);
        m_y[size_t(i)] = m_s[size_t(i)] + wv[i] * v2t * tz;
        m_s[size_t(i)] += 2 * wv[i] * v2t * tz;
        m_m[size_t(i)] = std::fabs(z[i]) < 1e-6 ? 1.0 - z[i] * z[i] / 3 : tz / z[i];
    }
    return converged ? 1 : 0;
}

} // namespace matrix1000
