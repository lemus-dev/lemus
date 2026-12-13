// The CEM3396 (Curtis data sheet, preliminary June 1984, "DS"; research.md 4), one voice of it as
// the Matrix-1000 wires it:
// - two waveform converters: a linear V/I converter charges the timing capacitor with
//   I = Vwf / Rt; the board discharges it at each timer edge and holds it there for the
//   differentiated pulse's length (voice.h). The waveform shaper (DS p. 6) rises from minimum to
//   maximum over 0-5/24 Vcc (2.5 V), falls back over 5/24-5/12 Vcc (5 V), stays at minimum beyond;
//   the pulse comparator is high while the ramp is under Vpw (duty = Vpw / Vp). Everything is
//   computed at its own instant inside each sample and band-limited (blep.h);
// - the waveform select (one CV, four levels, DS p. 8): both sloped waves, B only, none, A only;
// - the mixer: a differential-pair crossfade, 80 dB either way at +-2 V (DS p. 4);
// - the 4-pole low-pass: four transconductance cells with grounded capacitors (33, 33, 33 nF and
//   470 pF at 70x the current), -0.50 V/octave, 700 Hz at 0 V (DS p. 4); resonance a loop from the
//   fourth cell back to the input through a differential pair, with the input raised as it rises so
//   the output stays level (DS p. 2, "constant output vs. resonance"), oscillation at +4.0 V; filter
//   FM from converter A through a VCA (MOD AMOUNT, up to 2x at 4.5 V). Solved per sample, trapezoidal,
//   Newton on the cells' tanh and the loop's (machines/xpander/core/cem3372.cpp's solver);
// - the output: the filter's buffer at the GAIN SET pin (its DC moves with pulse width, DS p. 10),
//   into C109 / R123 to the two VCAs in series, linear (0-4.5 V) and audio taper (22 dB/V to 3.3 V,
//   then linear to 4.5 V, DS p. 4, p. 11); the output is a current.
#pragma once

#include "blep.h"
#include "solver_stats.h"

#include <cstddef>
#include <array>
#include <cstdint>
#include <limits>

namespace matrix1000 {

// One waveform converter: the ramp on Ct and its two outputs, band-limited.
class Converter
{
public:
    void reset();
    // The ramp's voltage now (volts).
    double ramp() const { return m_v; }
    bool holding() const { return m_hold > 0; }
    // One sample of `dt` seconds. slope: the charge current over Ct (V/s). resets: the instants
    // (fractions 0..1 of the sample) where the board's discharge pulse starts, in order; hold: its
    // length (s). vpw: the pulse comparator's threshold. Outputs the sloped wave (shaper, 0..1) and
    // the pulse (0..1), two samples late (blep.h). `external`: the capacitor held at that voltage
    // instead (osc B's NOISE through Q103), NaN if not.
    void process(double dt, double slope, const double* resets, int nResets, double hold, double vpw, double external,
                 double& sloped, double& pulse);

    static constexpr double kBreak1 = 2.5, kBreak2 = 5.0; // 5/24 and 5/12 of Vcc = 12 V
    static constexpr double kCeiling = 9.5;               // the Ct pin's compliance (Vcc - 2.5 V) [C]

private:
    static double shaper(double v)
    {
        if (v <= 0)
            return 0;
        if (v < kBreak1)
            return v / kBreak1;
        if (v < kBreak2)
            return (kBreak2 - v) / (kBreak2 - kBreak1);
        return 0;
    }
    // The shaper's slope (per volt) at v, going up.
    static double shaperSlope(double v)
    {
        if (v < 0 || v >= kBreak2)
            return 0;
        return v < kBreak1 ? 1 / kBreak1 : -1 / (kBreak2 - kBreak1);
    }
    // Rises from `at` (fraction) for `span` (fraction) at `sv` volts per sample: the corners and the
    // comparator crossing on the way, into the BLEPs.
    void rise(double at, double span, double sv, double vpw);

    double m_v = 0;
    double m_hold = 0; // seconds of the discharge pulse still to run
    bool m_pulse = true;
    Blep m_bs, m_bp;
};

class Cem3396
{
public:
    struct Params
    {
        double cT = 3.3e-9;          // C105 / C106
        double vT = 0.02585;         // kT/q
        double hzAt0 = 700.0;        // filter at 0 V with 33 nF [DS typ, 500-980]
        double cRef = 33e-9;
        double voltsPerOctave = 0.5; // [DS typ 0.50, 0.47-0.53], higher CV lower frequency
        double resNone = 0.15;       // resonance CV where the loop starts [DS 0-0.3 V]
        double resOsc = 4.0;         // resonance CV for oscillation [DS 3.5-4.5 V]
        // The resonance pair's input range (the loop's limit), at the cells' scale: 2 V_T [C].
        double resPair = 2 * 0.02585;
        // The converters' level at the cells: a full-scale wave (one unit, 2.6 V p-p at GAIN SET)
        // is 2 V_T p-p at the cells' input [C: no data; fitted against recordings later].
        double cellScale = 2 * 0.02585 / 2.6;
        double unitVolts = 2.6;      // one unit of converter output at GAIN SET [DS p. 10: 2.6 V DC at 0 % PW]
        double selectBoth = -0.30, selectNone = 1.3, selectA = 2.6; // waveform select thresholds [DS p. 3 typ]
        double balScale = 0.217;     // mixer pair: 80 dB at +-2 V -> 2 / ln(10^4)
        // BALANCE for equal levels [DS typ 0; the far ends' spread, -1.8 to -2.2 V, allows +-0.2 V]. With
        // R732 at 2.49k the DAC's bipolar zero is code 2056, so Mix 31 (-57 mV) sits 2.3 dB toward DCO 2,
        // as the recorded unit's comb depth says (2.1 dB fitted; improvements.md 2026-12-12).
        double balOffset = 0;
        double modFull = 4.5;        // MOD AMOUNT CV for the full depth [DS 4.0-5.0]
        double modLeak = 0.01;       // modulation at 0 V [DS 1 %]
        double modOctaves = 1.0;     // the full depth: 2x the frequency [DS], +-1 octave
        double linOff = 0.075;       // linear VCA "on" threshold [DS 0-0.15 V]
        double linFull = 4.5;        // linear VCA full gain [DS 4.0-5.0]
        double logKnee = 3.3;        // audio taper: exponential below, linear above [DS]
        double logDbPerVolt = 22.0;  // [DS 19-25]
        double logAtKnee = 0.178;    // -15 dB at the knee [DS]
        double outLimit = 500e-6;    // maximum output current [DS +-500 uA]
        double rGain = 10e3;         // R123
        double cGain = 4.7e-6;       // C109
        // The filter's own noise at the cells' input (V rms in 20 kHz): S/N -93 dB [DS] against the
        // converters' largest RMS at the cells [C].
        double noiseCells = 2e-6;
        // Control feedthrough at GAIN SET, volts per volt of CV, injected at the filter's input (it is
        // the cells' and the resonance VCA's offsets, so it kicks the loop): -30 dB typ of the
        // converters' largest p-p output over 5 V of frequency CV (-1.5..+3.5 V) and over 0-4.5 V of
        // resonance CV [DS p. 4, notes 5, 7, 8].
        double freqFeed = 0.0316 * 2.6 / 5.0;
        double resFeed = 0.0316 * 2.6 / 4.5;
    };

    struct Pins
    {
        double waveA = 0, waveB = 0;   // pins 2, 10: Vwf
        double pwA = 0, pwB = 0;       // pins 5, 7
        double freq = 0, res = 0;      // pins 20, 15
        double balance = 0, mod = 0;   // pins 14, 11
        double linear = 0, log = 0;    // pins 22, 1
        double select = 0;             // pin 6
        double rtA = 510e3, rtB = 510e3;
    };

    void prepare(double rate);
    void reset();
    void seed(uint32_t s) { m_rng = s != 0 ? s : 1; }

    // One sample: resetsA/B are the discharge pulses' starts (fractions of the sample), holdA/B their
    // lengths; noiseB: the voltage osc B's capacitor is held at (NOISE), NaN when not; gain: the
    // VCAs' gain if already known (vcaGain), else negative. Returns the output current (amps, into
    // the summing node).
    double process(const Pins& pins, const double* resetsA, int nA, double holdA, const double* resetsB, int nB, double holdB,
                   double noiseB, double gain = -1);

    // A sample of a voice the machine doesn't compute (asleep: its VCAs shut): the converters run on and
    // C109 follows the DC their mix puts at GAIN SET (the filter passes DC at unity), as on the chip, so
    // the voice wakes settled and nothing steps through the opening VCAs. The next process() starts the
    // filter at that DC.
    void coast(const Pins& pins, const double* resetsA, int nA, double holdA, const double* resetsB, int nB, double holdB,
               double noiseB);

    // The two output VCAs' gain for these pins (0 when the linear VCA is shut).
    double vcaGain(const Pins& pins) const;

    // Probes for tools and tests.
    const Converter& converter(int i) const { return i == 0 ? m_a : m_b; }
    double filterOut() const { return m_out; }  // GAIN SET pin, volts
    double cell(int i) const { return m_y[size_t(i)]; }
    const SolverStats& stats() const { return m_stats; }

    Params params;

    // The filter alone for one sample (tools/circuitrun): u at the cells' scale (volts), freq and res
    // the pins' CVs; cell(3) is its output.
    void filter(double u, double freq, double res);

private:
    static constexpr int kIterations = 16, kMaxParts = 16;
    int step(double u, double k, const double* wv, bool accept);
    // The converters for one sample, and their mix through the waveform select and the mixer pair.
    double mixer(const Pins& pins, const double* resetsA, int nA, double holdA, const double* resetsB, int nB, double holdB,
                 double noiseB, double& sA);

    double m_rate = 96000;
    Converter m_a, m_b;
    double m_wFreq = std::numeric_limits<double>::quiet_NaN();
    double m_w0 = 0;
    std::array<double, 4> m_wv {};
    std::array<double, 4> m_wv2 {}; // the halves' gains, above kSplitW (cem3396.cpp)
    bool m_split = false;
    double m_uPrev = 0;              // the filter's last input
    std::array<double, 2> m_ea {}, m_eb {}; // the converters' sums' last two samples (kEmphasis)
    void solve(double u, double freq, double res);
    std::array<double, 4> m_s {}, m_y {};
    std::array<double, 4> m_m {1, 1, 1, 1};
    double m_out = 0;   // GAIN SET (volts)
    double m_cap = 0;   // C109's voltage
    double m_capK = 0;  // C109 / R123's step a sample
    bool m_coasting = false; // the last samples were coast()'s
    uint32_t m_rng = 1;
    SolverStats m_stats;
};

} // namespace matrix1000
