// The Matrix-1000: the processor board (board.h) with the real firmware, the four DCO timers
// (U810-U813, 82C54 on E) and their discharge pulses, the DAC and its ranges (U711, U707, U706:A,
// U710), the S&H cells (per voice U102/U103 into 33 nF, 1M, 6.8 nF; the global BAL/RES cells of
// U701/U702), the voice latches (L1-L3), the six CEM3396s (cem3396.h), the noise generator, the
// summer and mute (U2:A, U3), the tune comparator (U2:B, U4) and the output (VR1, U1). The analog side
// runs at 2x the host rate; the CPU at its 2 MHz E clock, one analog sample at a time.
#pragma once

#include "board.h"
#include "cem3396.h"
#include "decimator.h"
#include "pit8254.h"

#include <cstddef>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace matrix1000 {

// One S&H cell: the hold capacitor (33 nF) and the smoothed node (1M into 6.8 nF) that drives the pin.
struct CvCell
{
    double held = 0;   // the 33 nF node
    double out = 0;    // the 6.8 nF node

    // Connected to the DAC (ANG) for `seconds` through the switch (kOn = 1 / (R_on C)): the hold
    // capacitor, and with FAST the smoothed node directly too.
    void charge(double ang, double seconds, double kOnHeld, double kOnOut, bool fast)
    {
        charge(ang, std::exp(-seconds * kOnHeld), std::exp(-seconds * kOnOut), fast);
    }
    // The same with the decay factors exp(-seconds kOn) given (the machine keeps them while the
    // interval repeats: CPU round 2).
    void charge(double ang, double decayHeld, double decayOut, bool fast)
    {
        held = ang + (held - ang) * decayHeld;
        if (fast)
            out = ang + (out - ang) * decayOut;
    }
    // One sample of the two capacitors through the 1M: their charge shared (wHeld, wOut: each one's
    // share of the total capacitance), the difference decaying by `decay`; `bias` the pin's bias
    // current's step on the smoothed node.
    void relax(double decay, double wHeld, double wOut, double bias)
    {
        const double vinf = wHeld * held + wOut * out;
        const double d = (held - out) * decay;
        held = vinf + d * wOut;
        out = vinf - d * wHeld + bias;
    }
};

class Machine
{
public:
    static constexpr int kVoices = 6;
    static constexpr double kCpuHz = 2e6;
    // Volts at the output for 0 dBFS, from Lemus's level standard (RULES.md): patch 000's chord C4 E4
    // G4 C5 at velocity 100 at about -18 dBFS RMS over its first second.
    static constexpr double kFullScale = 3.15;

    // os: 32 KB (U804); patches: 64 KB (U803).
    Machine(const uint8_t* os, const uint8_t* patches);

    void prepare(double hostRate);
    // The POWER switch: the CPU starts from reset; the battery RAM stays.
    void powerOn();
    // n host samples into out (mono, the unit's one output).
    void process(float* out, int n) { run(out, n); }
    // The CPU, the timers and the S&H cells alone for n host samples, the voices not computed:
    // booting and waiting on the firmware where nothing is heard.
    void idle(int n) { run(nullptr, n); }

    Board& board() { return m_board; }
    const Cem3396& voice(int i) const { return m_voices[size_t(i)].chip; }
    Cem3396& voice(int i) { return m_voices[size_t(i)].chip; }
    Solvers solverStats() const
    {
        Solvers s;
        for (const auto& v : m_voices)
            s.vcf += v.chip.stats();
        return s;
    }
    // VOLUME, 0-1 of its rotation (VR1, 10K).
    void setVolume(double v) { m_volume = v; }
    double latencySamples() const { return m_dec.latency() + 2.0 / 4; }
    uint64_t cycles() const { return m_board.now(); }
    bool asleep() const;
    int voicesAsleep() const;
    // Probes: the pins a voice sees now, the sum before the output stage, the latches.
    const Cem3396::Pins& pins(int voice) const { return m_voices[size_t(voice)].pins; }
    double summer() const { return m_sum; }
    bool muted() const { return m_l3 & 0x02; }
    uint8_t latch(int n) const { return n == 0 ? m_l1 : n == 1 ? m_l2 : m_l3; }
    // Tools: every board event as the machine takes it (null: none).
    void setEventTap(void (*tap)(void*, const BoardEvent&), void* user) { m_tap = tap; m_tapUser = user; }

    // The DAC chain's constants (redraw sheet 2; research.md 5).
    struct Dac
    {
        double vref = 12.0 * 10.0 / 24.0; // U706:B: +12 V through R719 14K / R720 10K
        double rRef = 10e3;               // R726 into VREF+
        double fullScale = 4.0;           // the 6012's I_FS / I_REF [C: AM6012 class, 4 x 4095/4096]
        // U707's feedback: 2.49k [photos of two boards (Kiwitechnics' Kiwi-1000 manual v140, p. 38): its
        // bands are R744's (red yellow white brown brown); R738 on pin 3 is 1.24k = 2.49k || 2.49k]. The
        // redraw's 2k4 is a misread; the factory scans cut the sheet's top where it sits.
        double r732 = 2.49e3;
        double r744 = 2.49e3;             // the offset current from VREF
        double r722 = 10e3, r723 = 11.8e3, r725b = 133e3; // U706:A's input, feedback, and the feedback added in ranges 0x
        double r724 = 20e3, r725 = 182e3; // the offsets from VREF: RANGE2, RANGE1
        double clamp = 5.0 + 0.6;         // D702 into +5 V
        double rOn = 250;                 // a 4051 channel plus U706:A's output [C: CD4051 at +-5 V]
    };
    Dac dac;
    // The S&H cells (factory voice sheets).
    double cHeld = 33e-9, cOut = 6.8e-9, rSmooth = 1e6;
    double rVca = 1e6, cVca = 1e-9;     // R113/C107, R114/C108 before the gain pins
    double iBias = -0.5e-9;             // a CEM3396 CV input's bias [DS typ]
    // The discharge pulses (voice.h's notes; research.md 3): A from C101/R101 into U104:D, B from
    // C104/R108 into Q103's base.
    double holdA = 1.3e-6, holdB = 7.5e-6;
    // The sync pulse: C103 470 pF into R107 10K, under the HC32's threshold for 3.26 us.
    double syncCycles = 6.5;

    // The WAVE line for U705's Q4 and Q5 (the four waveform-select levels).
    static double waveLevel(bool q4, bool q5);
    // The DAC's output (ANG) for a 12-bit code and the RANGE bits.
    double dacVolts(int code, bool range1, bool range2) const;

private:
    struct Voice
    {
        Cem3396 chip;
        Cem3396::Pins pins;
        std::array<CvCell, 8> cv;
        double lin = 0, log = 0; // the R114/C108 and R113/C107 nodes
        // Pending events carried into later samples (cycles): SYNC2 ramp resets for A, the sync gate's return.
        std::vector<double> syncResets;
        double gateHighAt = -1;
        std::vector<double> resetsA, resetsB, fallsB;
        bool asleep = false;
        int quiet = 0;
    };

    void run(float* out, int n);
    void applyEvent(const BoardEvent& e);
    void clockChip(int chip, uint64_t to, Voice* voices, double c0, double c1);
    void dacSelect();
    double noise();

    std::vector<uint8_t> m_os, m_patches;
    Board m_board;
    std::array<Pit8254, 4> m_pit;
    std::array<uint64_t, 4> m_pitTime {};
    // Per counter: the cycle its state has been brought to, and the cycle of its next edge or load.
    std::array<std::array<uint64_t, 3>, 4> m_counterTime {}, m_counterEdge {};
    std::array<Voice, kVoices> m_voices;
    std::array<CvCell, 16> m_global; // U701 X0-X7 (BAL1-4, BAL5, BAL6, RES1, RES2), U702 X0-X3 (RES3-RES6)

    double m_hostRate = 48000, m_rate = 96000;
    bool m_prepared = false;
    int m_sleepSamples = 9600;
    double m_cyclesPerSample = 0;
    double m_cycle = 0;

    // The DAC: the latched words and the S&H selection.
    uint8_t m_dacHi = 0x80, m_dacLo = 0x04;
    uint16_t m_dacAddr = 0;
    double m_ang = 0;
    int m_selGroup = -1, m_selCh = 0; // -1: no S&H connected
    bool m_fast = false;
    // Per-sample charge factors.
    double m_relaxTau = 0, m_vcaK = 0;
    // The last charge interval (seconds) and its decay factors (CPU round 2: most samples repeat it).
    double m_chargeSeconds = -1, m_chargeHeld = 0, m_chargeOut = 0;

    uint8_t m_l1 = 0, m_l2 = 0, m_l3 = 0x3f;

    // Noise (Q703, U714, Q702, U716).
    std::mt19937 m_rng {0x4d313030};
    double m_noiseSign = 1, m_noiseFlip = 0, m_noiseLp = 0, m_noiseHp = 0, m_noiseLpK = 0, m_noiseHpK = 0;

    // Output: U2:A (R4 10K // C6 470 pF), the tune path (U2:B, C7/R6/R7, C6' into U4).
    double m_sum = 0, m_sumLpK = 0;
    double m_tuneAmp = 0, m_tuneLpK = 0, m_tuneHp = 0, m_tuneHpK = 0, m_tuneIn = 0, m_tuneInPrev = 0, m_tuneInK = 0;
    bool m_tune = false;
    double m_volume = 0.8;
    double m_outHp = 0, m_outHpK = 0;

    void (*m_tap)(void*, const BoardEvent&) = nullptr;
    void* m_tapUser = nullptr;
    Decimator m_dec;
    std::vector<float> m_buf;
};

} // namespace matrix1000
