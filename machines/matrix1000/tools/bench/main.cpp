// matrix1000bench: the workloads the CPU budget and the golden renders are measured on, each from the
// factory state (the warm-up's cache, or a warm-up) on the machine alone, in 256-sample blocks.
//
//   matrix1000bench time            CPU % of one core at 44.1 and 48 kHz, worst block, time asleep
//   matrix1000bench golden DIR      writes each workload at 48 kHz to DIR/<name>.f32
//   matrix1000bench check DIR       renders again and prints the largest difference against DIR, in dB
//                                   under the golden's peak (bit-exact: "exact")
//
// Workloads: idle (patch 235, nothing played), note (235, C4 held), chord6 (235, six notes), busy
// (235, a 16th-note arpeggio over every voice), resonant (an init patch at full resonance, filter
// swept by envelope 1, three notes), automation (chord6 with VOLUME swept).
#include "matrix1000/core/machine.h"
#include "matrix1000/core/warm.h"
#include "matrix1000/tools/common/patch.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

using namespace matrix1000;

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

struct Event
{
    double at;
    std::vector<uint8_t> bytes;
};

struct Workload
{
    const char* name;
    double seconds;
    std::vector<Event> events;
    bool automate = false;
};

std::vector<Event> selectPatch(int number)
{
    return {{0.05, tools::setBank(number / 100)}, {0.1, {0xc0, uint8_t(number % 100)}}};
}

std::vector<Workload> workloads()
{
    std::vector<Workload> w;
    auto with = [](std::vector<Event> a, const std::vector<Event>& b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    };
    w.push_back({"idle", 4.0, selectPatch(235)});
    w.push_back({"note", 5.0, with(selectPatch(235), {{0.5, {0x90, 60, 100}}, {4.0, {0x80, 60, 64}}})});
    std::vector<Event> chord;
    const int notes[6] = {48, 52, 55, 60, 64, 67};
    for (int n : notes)
        chord.push_back({0.5, {0x90, uint8_t(n), 100}});
    for (int n : notes)
        chord.push_back({4.0, {0x80, uint8_t(n), 64}});
    w.push_back({"chord6", 5.0, with(selectPatch(235), chord)});
    std::vector<Event> arp;
    for (int i = 0; i < 40; ++i)
    {
        const double t = 0.5 + i * 0.125;
        const uint8_t n = uint8_t(48 + (i * 7) % 24);
        arp.push_back({t, {0x90, n, uint8_t(60 + (i * 13) % 60)}});
        arp.push_back({t + 0.6, {0x80, n, 64}});
    }
    w.push_back({"busy", 6.0, with(selectPatch(235), arp)});
    {
        auto p = tools::Patch::init();
        p.name("RESONANT");
        p.set(tools::Patch::VcfRes, 63);
        p.set(tools::Patch::VcfFreq, 40);
        p.set(tools::Patch::VcfByEnv1, 60);
        p.set(tools::Patch::Env1Attack, 40);
        p.set(tools::Patch::Env1Decay, 40);
        p.set(tools::Patch::Env1Sustain, 20);
        p.set(tools::Patch::Dco2Wave, 1); // DCO 2's pulse as well
        p.set(tools::Patch::Mix, 31);
        std::vector<Event> e {{0.05, p.sysex()}};
        for (int n : {45, 52, 57})
            e.push_back({0.5, {0x90, uint8_t(n), 100}});
        for (int n : {45, 52, 57})
            e.push_back({4.0, {0x80, uint8_t(n), 64}});
        w.push_back({"resonant", 5.0, e});
    }
    w.push_back({"automation", 5.0, with(selectPatch(235), chord), true});
    return w;
}

struct Result
{
    std::vector<float> out;
    double seconds = 0, worstBlock = 0, asleep = 0;
};

Result run(const std::vector<uint8_t>& os, const std::vector<uint8_t>& patches, const std::vector<uint8_t>& ram, const Workload& w,
           double rate)
{
    Machine m(os.data(), patches.data());
    m.prepare(rate);
    std::copy(ram.begin(), ram.end(), m.board().ram().begin());
    boot(m);
    m.setVolume(0.8);
    Result r;
    constexpr int kBlock = 256;
    std::vector<float> buf(kBlock);
    size_t next = 0;
    const long total = long(w.seconds * rate);
    int asleep = 0, blocks = 0;
    for (long s = 0; s < total; s += kBlock)
    {
        const double t = double(s) / rate;
        while (next < w.events.size() && w.events[next].at <= t)
        {
            for (const auto b : w.events[next].bytes)
                m.board().midiIn(b);
            ++next;
        }
        if (w.automate)
            m.setVolume(0.5 + 0.4 * std::sin(2 * 3.14159265358979 * 1.5 * t));
        const auto t0 = std::chrono::steady_clock::now();
        m.process(buf.data(), kBlock);
        const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        r.seconds += used;
        r.worstBlock = std::max(r.worstBlock, used / (kBlock / rate));
        asleep += m.asleep();
        ++blocks;
        r.out.insert(r.out.end(), buf.begin(), buf.end());
    }
    r.asleep = double(asleep) / blocks;
    return r;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: matrix1000bench time | golden DIR | check DIR\n");
        return 1;
    }
    const std::string mode = argv[1];
    const auto os = load(std::string(MATRIX1000_ROM_DIR) + "/m1000_1.11.u804", 0x8000);
    const auto patches = load(std::string(MATRIX1000_ROM_DIR) + "/m1000_c2db.u803", 0x10000);
    // The factory state: the warm-up's cache (Lemus's folder), else a warm-up now.
    std::vector<uint8_t> ram;
    {
        const char* home = std::getenv("HOME");
        const std::string cache = std::string(home ? home : "") + "/Library/Application Support/Lemus/matrix1000/" + kFactoryFile;
        std::ifstream f(cache, std::ios::binary);
        ram.assign((std::istreambuf_iterator<char>(f)), {});
        if (ram.size() != size_t(Board::kRamSize))
        {
            Machine m(os.data(), patches.data());
            const auto r = warmUp(m);
            std::fprintf(stderr, "warm-up: ok %d in %.1f s\n", int(r.ok), r.seconds);
            ram.assign(m.board().ram().begin(), m.board().ram().end());
        }
    }
    const auto all = workloads();
    if (mode == "time")
    {
        std::printf("%-11s %8s %8s %9s %8s\n", "workload", "44.1k %", "48k %", "worst %", "asleep");
        for (const auto& w : all)
        {
            const auto a = run(os, patches, ram, w, 44100), b = run(os, patches, ram, w, 48000);
            std::printf("%-11s %8.1f %8.1f %9.1f %7.0f%%\n", w.name, 100 * a.seconds / w.seconds, 100 * b.seconds / w.seconds, 100 * b.worstBlock,
                        100 * b.asleep);
        }
        return 0;
    }
    if ((mode == "golden" || mode == "check") && argc > 2)
    {
        const std::string dir = argv[2];
        int bad = 0;
        for (const auto& w : all)
        {
            const auto r = run(os, patches, ram, w, 48000);
            const std::string path = dir + "/" + w.name + ".f32";
            if (mode == "golden")
            {
                std::filesystem::create_directories(dir);
                std::ofstream f(path, std::ios::binary);
                f.write(reinterpret_cast<const char*>(r.out.data()), std::streamsize(r.out.size() * 4));
                if (!f)
                {
                    std::fprintf(stderr, "can't write %s\n", path.c_str());
                    return 1;
                }
                float pk = 0;
                for (auto v : r.out)
                    pk = std::max(pk, std::fabs(v));
                std::printf("%-11s wrote, peak %.1f dBFS\n", w.name, 20 * std::log10(std::max(pk, 1e-9f)));
                continue;
            }
            std::ifstream f(path, std::ios::binary);
            std::vector<float> g(r.out.size());
            f.read(reinterpret_cast<char*>(g.data()), std::streamsize(g.size() * 4));
            if (!f)
            {
                std::printf("%-11s no golden\n", w.name);
                ++bad;
                continue;
            }
            float pk = 0, diff = 0;
            for (size_t i = 0; i < g.size(); ++i)
            {
                pk = std::max(pk, std::fabs(g[i]));
                diff = std::max(diff, std::fabs(g[i] - r.out[i]));
            }
            if (diff == 0)
                std::printf("%-11s exact\n", w.name);
            else
            {
                std::printf("%-11s differs: %.1f dB under the peak\n", w.name, 20 * std::log10(diff / std::max(pk, 1e-9f)));
                ++bad;
            }
        }
        return mode == "check" && bad ? 1 : 0;
    }
    std::fprintf(stderr, "unknown mode\n");
    return 1;
}
