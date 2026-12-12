// A Matrix-1000 single patch (owner's manual pp. 45-50: 134 bytes) and its SysEx to the edit buffer
// (message 0DH, p. 44: each byte as two nybbles, low first, then the 7-bit sum of the bytes), for
// the tools: init patches, the corners, comparisons with recordings whose settings are known.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace matrix1000::tools {

struct Patch
{
    std::array<uint8_t, 134> b {};

    // Byte numbers of the manual's listing.
    enum : int
    {
        Name = 0, KeyMode = 8, Dco1Freq = 9, Dco1Shape = 10, Dco1Pw = 11, Dco1Fixed = 12, Dco1Wave = 13,
        Dco2Freq = 14, Dco2Shape = 15, Dco2Pw = 16, Dco2Fixed = 17, Dco2Wave = 18, Dco2Detune = 19, Mix = 20,
        Dco1Porta = 21, Dco1Click = 22, Dco2Porta = 23, Dco2Click = 24, Sync = 25, VcfFreq = 26, VcfRes = 27,
        VcfFixed = 28, VcfKeys = 29, VcfFm = 30, Vca1 = 31, PortaRate = 32, LagMode = 33, Legato = 34,
        Lfo1Speed = 35, Lfo1Trigger = 36, Lfo1Lag = 37, Lfo1Shape = 38, Lfo1Retrig = 39, Lfo1Sample = 40, Lfo1Amp = 41,
        Lfo2Speed = 42, Lfo2Trigger = 43, Lfo2Lag = 44, Lfo2Shape = 45, Lfo2Retrig = 46, Lfo2Sample = 47, Lfo2Amp = 48,
        Env1Trigger = 49, Env1Delay = 50, Env1Attack = 51, Env1Decay = 52, Env1Sustain = 53, Env1Release = 54, Env1Amp = 55,
        Env1LfoTrig = 56, Env1Mode = 57,
        Env2Trigger = 58, Env2Delay = 59, Env2Attack = 60, Env2Decay = 61, Env2Sustain = 62, Env2Release = 63, Env2Amp = 64,
        Env2LfoTrig = 65, Env2Mode = 66,
        Env3Trigger = 67, Env3Delay = 68, Env3Attack = 69, Env3Decay = 70, Env3Sustain = 71, Env3Release = 72, Env3Amp = 73,
        Env3LfoTrig = 74, Env3Mode = 75,
        TrackSource = 76, Track1 = 77, Ramp1Rate = 82, Ramp1Mode = 83, Ramp2Rate = 84, Ramp2Mode = 85,
        Dco1ByLfo1 = 86, Dco1PwByLfo2 = 87, Dco2ByLfo1 = 88, Dco2PwByLfo2 = 89, VcfByEnv1 = 90, VcfByPressure = 91,
        Vca1ByVelocity = 92, Vca2ByEnv2 = 93, Env1ByVelocity = 94, Env2ByVelocity = 95, Env3ByVelocity = 96,
        Lfo1ByRamp1 = 97, Lfo2ByRamp2 = 98, PortaByVelocity = 99, FmByEnv3 = 100, FmByPressure = 101,
        Lfo1SpeedByPressure = 102, Lfo2SpeedByKeys = 103, Matrix = 104, // 10 x (source, amount, destination)
    };

    void set(int byte, int value) { b[size_t(byte)] = uint8_t(value); }
    void name(const std::string& n)
    {
        for (int i = 0; i < 8; ++i)
            b[size_t(i)] = uint8_t((i < int(n.size()) ? n[size_t(i)] : ' ') & 0x3f);
    }

    // A plain patch: DCO 1's sawtooth alone at its base pitch, the filter open, no resonance, the VCA on
    // envelope 2 (gate: attack 0, sustain full, release 0), nothing modulated.
    static Patch init()
    {
        Patch p;
        p.name("INIT");
        p.set(Dco1Shape, 0);
        p.set(Dco1Pw, 31);
        p.set(Dco1Wave, 2); // wave
        p.set(Dco2Shape, 0);
        p.set(Dco2Pw, 31);
        p.set(Dco2Wave, 0);
        p.set(Mix, 63);     // DCO 1 alone: OS 1.11 puts Mix 0 at -2.9 V on BALANCE (DCO 2 alone), 63 at +2.9 V
        p.set(Dco2Fixed, 0);
        p.set(VcfFreq, 127);
        p.set(VcfRes, 0);
        p.set(VcfKeys, 2);  // keyboard tracking
        p.set(Vca1, 63);
        p.set(Vca2ByEnv2, 63);
        p.set(Env2Sustain, 63);
        p.set(Env2Amp, 63);
        p.set(Env1Sustain, 63);
        p.set(Env1Amp, 63);
        p.set(Env3Sustain, 63);
        p.set(Env3Amp, 63);
        for (int i = 0; i < 10; ++i)
            p.set(Matrix + 3 * i, 0);
        return p;
    }

    // F0 10 06 0D 00 <268 nybbles> <checksum> F7: into the edit buffer.
    std::vector<uint8_t> sysex() const
    {
        std::vector<uint8_t> s {0xf0, 0x10, 0x06, 0x0d, 0x00};
        int sum = 0;
        for (const auto v : b)
        {
            s.push_back(uint8_t(v & 0x0f));
            s.push_back(uint8_t(v >> 4));
            sum += v;
        }
        s.push_back(uint8_t(sum & 0x7f));
        s.push_back(0xf7);
        return s;
    }
};

// F0 10 06 0A <bank> F7: the bank (0-9), bank lock on; then a program change selects the patch in it.
inline std::vector<uint8_t> setBank(int bank) { return {0xf0, 0x10, 0x06, 0x0a, uint8_t(bank), 0xf7}; }

} // namespace matrix1000::tools
