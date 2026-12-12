// matrix1000corners: the controls' extremes, as patches sent to the edit buffer, at 44.1 and 48 kHz:
// no filter solve left unconverged (retries counted), the output finite and inside the rails, and no
// highs where the filter is shut (energy above 12 kHz under -60 dB of the total at VCF 0, no resonance).
#include "matrix1000/core/machine.h"
#include "matrix1000/core/warm.h"
#include "matrix1000/tools/common/patch.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

using namespace matrix1000;
using P = tools::Patch;

namespace {

std::vector<uint8_t> load(const std::string& path, size_t size)
{
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() != size)
    {
        std::fprintf(stderr, "%s: expected %zu bytes, got %zu\n", path.c_str(), size, d.size());
        std::exit(1);
    }
    return d;
}

struct Corner
{
    std::string name;
    P patch;
    std::vector<int> notes;
    bool shut = false;    // the filter shut: no highs allowed
    bool retrigger = false;
};

std::vector<Corner> corners()
{
    std::vector<Corner> c;
    auto add = [&](std::string n, std::vector<int> notes, auto edit, bool shut = false, bool retrig = false) {
        auto p = P::init();
        edit(p);
        c.push_back({std::move(n), p, std::move(notes), shut, retrig});
    };
    add("res63-top", {96, 108, 120}, [](P& p) { p.set(P::VcfFreq, 127); p.set(P::VcfRes, 63); });
    add("res63-bottom", {24, 36}, [](P& p) { p.set(P::VcfFreq, 0); p.set(P::VcfRes, 63); });
    add("res63-mid-chord", {36, 48, 55, 60, 64, 67}, [](P& p) { p.set(P::VcfFreq, 64); p.set(P::VcfRes, 63); });
    add("fm63-res63", {72, 84, 96}, [](P& p) { p.set(P::VcfFreq, 90); p.set(P::VcfRes, 63); p.set(P::VcfFm, 63); });
    add("fm63-top", {108, 120, 127}, [](P& p) { p.set(P::VcfFreq, 127); p.set(P::VcfFm, 63); });
    add("filter-shut", {0, 60, 127}, [](P& p) { p.set(P::VcfFreq, 0); p.set(P::VcfKeys, 0); p.set(P::Dco1Shape, 0); }, true);
    add("env-fastest", {60, 64, 67}, [](P& p) {
        p.set(P::VcfFreq, 20); p.set(P::VcfRes, 50); p.set(P::VcfByEnv1, 63); p.set(P::Env1Attack, 0); p.set(P::Env1Decay, 0);
        p.set(P::Env1Sustain, 0); p.set(P::Env1Release, 0); p.set(P::Env2Attack, 0); p.set(P::Env2Release, 0); }, false, true);
    add("env-negative", {48, 72}, [](P& p) { p.set(P::VcfFreq, 127); p.set(P::VcfRes, 63); p.set(P::VcfByEnv1, 0x81); p.set(P::Env1Decay, 10); });
    add("noise-res63", {60}, [](P& p) { p.set(P::Dco1Wave, 0); p.set(P::Dco2Wave, 4); p.set(P::Mix, 0); p.set(P::VcfFreq, 70); p.set(P::VcfRes, 63); });
    for (int s = 0; s < 4; ++s)
        add("sync" + std::to_string(s), {36, 60, 96}, [s](P& p) {
            p.set(P::Sync, s); p.set(P::Dco1Freq, 24); p.set(P::Dco2Wave, 2); p.set(P::Mix, 31); p.set(P::Dco2Detune, 5); });
    add("lfo-fast-dco", {60}, [](P& p) { p.set(P::Lfo1Speed, 63); p.set(P::Lfo1Amp, 63); p.set(P::Dco1ByLfo1, 63); p.set(P::Lfo1Shape, 0); });
    add("lfo-fast-pw", {60}, [](P& p) { p.set(P::Dco1Wave, 1); p.set(P::Lfo2Speed, 63); p.set(P::Lfo2Amp, 63); p.set(P::Dco1PwByLfo2, 63); });
    add("pw-extremes", {48, 60}, [](P& p) { p.set(P::Dco1Wave, 3); p.set(P::Dco1Pw, 63); p.set(P::Dco2Wave, 3); p.set(P::Dco2Pw, 0); p.set(P::Mix, 31); });
    add("shape-triangle-top", {100, 110, 120}, [](P& p) { p.set(P::Dco1Shape, 63); p.set(P::Dco1Wave, 3); p.set(P::Dco1Pw, 63); });
    add("keys-ends", {0, 1, 126, 127}, [](P& p) { p.set(P::Dco2Wave, 2); p.set(P::Mix, 31); });
    return c;
}

} // namespace

int main()
{
    const auto os = load(std::string(MATRIX1000_ROM_DIR) + "/m1000_1.11.u804", 0x8000);
    const auto patches = load(std::string(MATRIX1000_ROM_DIR) + "/m1000_c2db.u803", 0x10000);
    std::vector<uint8_t> ram;
    {
        const char* home = std::getenv("HOME");
        std::ifstream f(std::string(home ? home : "") + "/Library/Application Support/Lemus/matrix1000/" + kFactoryFile, std::ios::binary);
        ram.assign((std::istreambuf_iterator<char>(f)), {});
        if (ram.size() != size_t(Board::kRamSize))
        {
            Machine m(os.data(), patches.data());
            warmUp(m);
            ram.assign(m.board().ram().begin(), m.board().ram().end());
        }
    }
    int bad = 0;
    long long solves = 0, retried = 0;
    int worst = 0;
    for (const double rate : {44100.0, 48000.0})
        for (const auto& c : corners())
        {
            Machine m(os.data(), patches.data());
            m.prepare(rate);
            std::copy(ram.begin(), ram.end(), m.board().ram().begin());
            boot(m);
            m.setVolume(1.0);
            for (const auto b : c.patch.sysex())
                m.board().midiIn(b);
            std::vector<float> out, buf(256);
            const double seconds = 3.0;
            for (long s = 0; s < long(seconds * rate); s += 256)
            {
                const double t = double(s) / rate;
                const double prev = double(s - 256) / rate;
                auto at = [&](double when) { return t >= when && prev < when; };
                for (size_t k = 0; k < c.notes.size(); ++k)
                {
                    if (at(0.3 + 0.05 * double(k)))
                        for (const uint8_t b : {uint8_t(0x90), uint8_t(c.notes[k]), uint8_t(110)})
                            m.board().midiIn(b);
                    if (c.retrigger)
                        for (double r = 0.6; r < 2.4; r += 0.07)
                            if (at(r + 0.01 * double(k)))
                                for (const uint8_t b : {uint8_t(0x80), uint8_t(c.notes[k]), uint8_t(64), uint8_t(0x90), uint8_t(c.notes[k]), uint8_t(127)})
                                    m.board().midiIn(b);
                    if (at(2.5))
                        for (const uint8_t b : {uint8_t(0x80), uint8_t(c.notes[k]), uint8_t(64)})
                            m.board().midiIn(b);
                }
                m.process(buf.data(), 256);
                out.insert(out.end(), buf.begin(), buf.end());
            }
            if (const char* dump = std::getenv("CORNER_DUMP"); dump != nullptr && c.name == dump && rate == 48000)
            {
                std::ofstream f(std::string("/tmp/corner-") + dump + ".f32", std::ios::binary);
                f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size() * 4));
            }
            const auto st = m.solverStats().vcf;
            solves += st.solves;
            retried += st.retried;
            worst = std::max(worst, st.worst);
            bool finite = true;
            float pk = 0;
            for (const auto v : out)
            {
                finite = finite && std::isfinite(v);
                pk = std::max(pk, std::fabs(v));
            }
            // The highs: a DFT of 0.5-2.0 s against 12 kHz.
            double hi = 0, all = 0;
            if (c.shut)
            {
                const size_t a = size_t(0.5 * rate), n = 16384;
                for (size_t k = 1; k < n / 2; ++k)
                {
                    std::complex<double> s;
                    // Hann-windowed: a plain window's leakage from the shut filter's sub-audio content
                    // swamps the highs.
                    for (size_t i = 0; i < n; i += 1)
                        s += double(out[a + i]) * (0.5 - 0.5 * std::cos(2 * 3.14159265358979 * double(i) / double(n))) *
                             std::polar(1.0, -2 * 3.14159265358979 * double(k * i) / double(n));
                    const double e = std::norm(s);
                    all += e;
                    if (double(k) * rate / double(n) > 12000)
                        hi += e;
                    if (k > 600)
                        k += 15; // coarse above 1.8 kHz: enough to see broadband noise
                }
            }
            const bool highsOk = !c.shut || all == 0 || hi / all < 1e-6;
            // At full VOLUME the extremes run over 0 dBFS (0 dBFS is set by the level standard, not by
            // the output's swing): the bound is the output stage's rails (core/machine.cpp kRail,
            // 10.5 V), past which only a blow-up goes.
            const bool ok = st.failures == 0 && finite && pk < float(10.5 / matrix1000::Machine::kFullScale) && highsOk;
            bad += !ok;
            std::printf("%s %5.1f kHz %-18s peak %6.1f dBFS, %lld retried, %lld failures%s%s\n", ok ? "ok  " : "FAIL", rate / 1000, c.name.c_str(),
                        20 * std::log10(std::max(pk, 1e-9f)), (long long)st.retried, (long long)st.failures, finite ? "" : ", NOT FINITE",
                        c.shut ? (std::string(", highs ") + std::to_string(int(10 * std::log10(std::max(hi / std::max(all, 1e-30), 1e-30)))) + " dB").c_str() : "");
        }
    std::printf("\n%lld solves, %lld retried, worst %d iterations: %s\n", solves, retried, worst, bad == 0 ? "all passed" : "FAILURES");
    return bad == 0 ? 0 : 1;
}
