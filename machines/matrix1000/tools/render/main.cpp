// Renders the Matrix-1000 headless: the machine (firmware and analog side) from power-on, a key and
// MIDI script, the output to a WAV file, the display as it changes.
//
//   matrix1000render [--os FILE] [--patches FILE] [--ram FILE] [--seconds S] [--enter] [--rate HZ]
//                    [--keys "T:KEY,..."] [--midi "T:HEX ...;..."] [--wav OUT] [--from S]
//                    [--save-ram FILE] [--volume 0-1]
//
// --enter holds Enter through power-on (re-initialization and calibration); --ram loads battery RAM
// (32 KB) before power-on; --from: the WAV starts there.
#include "matrix1000/core/machine.h"
#include "matrix1000/core/warm.h"
#include "matrix1000/tools/common/patch.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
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

void writeWav(const std::string& path, const std::vector<float>& s, int rate)
{
    std::ofstream f(path, std::ios::binary);
    auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    const uint32_t bytes = uint32_t(s.size() * 4);
    f.write("RIFF", 4); u32(36 + bytes); f.write("WAVE", 4);
    f.write("fmt ", 4); u32(16); u16(3); u16(1); u32(uint32_t(rate)); u32(uint32_t(rate) * 4); u16(4); u16(32);
    f.write("data", 4); u32(bytes);
    f.write(reinterpret_cast<const char*>(s.data()), std::streamsize(bytes));
}

char segChar(uint8_t s)
{
    static const std::map<uint8_t, char> m = {
        {0x3f, '0'}, {0x06, '1'}, {0x5b, '2'}, {0x4f, '3'}, {0x66, '4'}, {0x6d, '5'}, {0x7d, '6'}, {0x07, '7'},
        {0x7f, '8'}, {0x6f, '9'}, {0x77, 'A'}, {0x7c, 'b'}, {0x39, 'C'}, {0x58, 'c'}, {0x5e, 'd'}, {0x79, 'E'},
        {0x71, 'F'}, {0x3d, 'G'}, {0x76, 'H'}, {0x74, 'h'}, {0x30, 'I'}, {0x1e, 'J'}, {0x38, 'L'}, {0x54, 'n'},
        {0x5c, 'o'}, {0x73, 'P'}, {0x67, 'q'}, {0x50, 'r'}, {0x78, 't'}, {0x3e, 'U'}, {0x1c, 'u'}, {0x6e, 'y'},
        {0x40, '-'}, {0x00, ' '}, {0x08, '_'}, {0x37, 'N'}, {0x10, 'i'}, {0x04, 'i'}};
    const auto it = m.find(uint8_t(s & 0x7f));
    return it == m.end() ? '?' : it->second;
}

int keyIndex(const std::string& k)
{
    if (k.size() == 1 && k[0] >= '0' && k[0] <= '9')
        return k[0] - '0';
    if (k == "sel") return Board::Select;
    if (k == "bank") return Board::BankLock;
    if (k == "+") return Board::Plus;
    if (k == "-") return Board::Minus;
    if (k == "ent") return Board::Enter;
    std::fprintf(stderr, "unknown key %s\n", k.c_str());
    std::exit(1);
}

} // namespace

int main(int argc, char** argv)
{
    std::string osPath = std::string(MATRIX1000_ROM_DIR) + "/m1000_1.11.u804";
    std::string patchPath = std::string(MATRIX1000_ROM_DIR) + "/m1000_c2db.u803";
    std::string ramPath, saveRam, wavPath, keys, midi;
    double seconds = 5, from = 0, volume = 1.0, probeAt = -1, timerFrom = 0, timerTo = -1;
    double balOffset = 1e9; // unset: the chip's own
    int rate = 48000;
    bool enter = false, traceCal = false, doWarm = false, initPatch = false;
    std::string midiOutPath;
    std::vector<uint8_t> midiOutBytes;
    std::string warmPath, warmPatches;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--os") osPath = next();
        else if (a == "--patches") patchPath = next();
        else if (a == "--ram") ramPath = next();
        else if (a == "--save-ram") saveRam = next();
        else if (a == "--seconds") seconds = std::atof(next().c_str());
        else if (a == "--from") from = std::atof(next().c_str());
        else if (a == "--rate") rate = std::atoi(next().c_str());
        else if (a == "--volume") volume = std::atof(next().c_str());
        else if (a == "--enter") enter = true;
        else if (a == "--warm") { doWarm = true; warmPath = next(); }
        else if (a == "--warm-patches") warmPatches = next();
        else if (a == "--trace-cal") traceCal = true;
        else if (a == "--probe") probeAt = std::atof(next().c_str());
        else if (a == "--trace-timers") { timerFrom = std::atof(next().c_str()); timerTo = std::atof(next().c_str()); }
        else if (a == "--keys") keys = next();
        else if (a == "--midi") midi = next();
        else if (a == "--patch-init") initPatch = true;
        else if (a == "--midi-out") midiOutPath = next();
        else if (a == "--wav") wavPath = next();
        else if (a == "--bal-offset") balOffset = std::atof(next().c_str()); // the CEM3396s' BALANCE centre (V), in place of their own
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 1; }
    }
    const auto os = load(osPath, 0x8000);
    const auto patches = load(patchPath, 0x10000);
    Machine m(os.data(), patches.data());
    if (doWarm)
    {
        std::vector<uint8_t> bank;
        if (!warmPatches.empty())
        {
            std::ifstream f(warmPatches, std::ios::binary);
            bank.assign((std::istreambuf_iterator<char>(f)), {});
        }
        const auto w = warmUp(m, {}, bank);
        std::printf("warm-up: ok %d, %.1f s, failures %02x, display \"%s\", leds %02x\n", int(w.ok), w.seconds, w.failures, w.display.c_str(),
                    m.board().leds());
        if (!warmPath.empty())
        {
            std::ofstream f(warmPath, std::ios::binary);
            f.write(reinterpret_cast<const char*>(m.board().ram().data()), Board::kRamSize);
        }
        return 0;
    }
    m.prepare(rate);
    m.setVolume(volume);
    if (!ramPath.empty())
    {
        const auto ram = load(ramPath, Board::kRamSize);
        std::copy(ram.begin(), ram.end(), m.board().ram().begin());
    }
    struct KeyAt { double at; int key; bool down; };
    std::vector<KeyAt> keyScript;
    {
        std::stringstream ss(keys);
        std::string item;
        while (std::getline(ss, item, ','))
        {
            const auto c = item.find(':');
            if (c == std::string::npos) continue;
            const double t = std::atof(item.substr(0, c).c_str());
            const int k = keyIndex(item.substr(c + 1));
            keyScript.push_back({t, k, true});
            keyScript.push_back({t + 0.1, k, false});
        }
    }
    struct MidiAt { double at; std::vector<uint8_t> bytes; };
    std::vector<MidiAt> midiScript;
    {
        std::stringstream ss(midi);
        std::string item;
        while (std::getline(ss, item, ';'))
        {
            const auto c = item.find(':');
            if (c == std::string::npos) continue;
            MidiAt e {std::atof(item.substr(0, c).c_str()), {}};
            std::stringstream hs(item.substr(c + 1));
            std::string h;
            while (hs >> h)
                e.bytes.push_back(uint8_t(std::strtol(h.c_str(), nullptr, 16)));
            midiScript.push_back(e);
        }
    }
    struct CalTrace { Machine* m; const uint8_t* os; bool on; } cal {&m, os.data(), traceCal};
    if (traceCal)
        m.board().setCpuHook(
            [](void* u, uint16_t pc, const M6809& cpu) {
                auto* c = static_cast<CalTrace*>(u);
                auto rd = [&](uint16_t a) { return a >= 0x8000 ? c->os[a - 0x8000] : uint8_t(0); };
                const double t = double(c->m->cycles()) / 2e6;
                if (pc == 0xb7e5)
                    std::printf("%8.3f  cal X=%04x target %5d periods %d measured %5d\n", t, cpu.x(), (rd(uint16_t(cpu.x() + 1)) << 8) | rd(uint16_t(cpu.x() + 2)),
                                rd(uint16_t(cpu.x() + 3)), cpu.d());
                else if (pc == 0xb51a)
                {
                    const auto& b = c->m->board();
                    std::printf("%8.3f  osc cal measured %5d target %5d dac %04x\n", t, cpu.d(), (b.peek(0x720d) << 8) | b.peek(0x720e),
                                (b.peek(0x7582) << 8) | b.peek(0x7583));
                }
                else if (pc == 0xb34b || pc == 0xb343)
                {
                    const auto& b = c->m->board();
                    std::printf("%8.3f  settle %s measured %5d prev %5d tries %d\n", t, pc == 0xb343 ? "first" : "next ", cpu.d(),
                                (b.peek(0x7209) << 8) | b.peek(0x720a), b.peek(0x7201));
                }
                else if (pc == 0xb2c7)
                {
                    const auto& p = c->m->pins(0);
                    std::printf("%8.3f  settle start: v1 res %.3f freq %.3f lin %.3f log %.3f bal %.3f out %.3f\n", t, p.res, p.freq, p.linear, p.log, p.balance,
                                c->m->voice(0).filterOut());
                }
                else if (pc == 0xb814)
                    std::printf("%8.3f  cal X=%04x TIMEOUT\n", t, cpu.x());
                static double nextPc = 0;
                if (t >= nextPc)
                {
                    std::printf("%8.3f  pc %04x\n", t, pc);
                    nextPc = t + 0.5;
                }
            },
            &cal);
    struct TimerTrace { double from, to; } tt {timerFrom, timerTo};
    if (timerTo > 0)
        m.setEventTap(
            [](void* u, const BoardEvent& e) {
                auto* t = static_cast<TimerTrace*>(u);
                const double s = double(e.cycle) / 2e6;
                if (s < t->from || s > t->to)
                    return;
                if (e.kind == BoardEvent::Timer)
                    std::printf("%10.6f  timer T%d reg %d = %02x\n", s, e.chip + 1, e.reg, e.data);
                else if (e.kind == BoardEvent::Latch)
                    std::printf("%10.6f  latch L%d = %02x\n", s, e.reg + 1, e.data);
                else if (e.kind == BoardEvent::Dac)
                    std::printf("%10.6f  dac %d %02x addr %04x\n", s, e.reg, e.data, e.address);
            },
            &tt);
    if (enter)
        m.board().setKey(Board::Enter, true);
    if (balOffset < 1e8)
        for (int v = 0; v < Machine::kVoices; ++v)
            m.voice(v).params.balOffset = balOffset;
    m.powerOn();
    if (initPatch)
        midiScript.insert(midiScript.begin(), MidiAt {4.6, tools::Patch::init().sysex()});
    std::vector<float> wav;
    const int block = 64;
    std::vector<float> buf(block);
    std::string shown;
    size_t ki = 0, mi = 0;
    const long total = long(seconds * rate);
    for (long s = 0; s < total; s += block)
    {
        const double t = double(s) / rate;
        if (enter && t > 2.0)
        {
            m.board().setKey(Board::Enter, false);
            enter = false;
        }
        for (; ki < keyScript.size() && keyScript[ki].at <= t; ++ki)
            m.board().setKey(keyScript[ki].key, keyScript[ki].down);
        for (; mi < midiScript.size() && midiScript[mi].at <= t; ++mi)
            for (const auto b : midiScript[mi].bytes)
                m.board().midiIn(b);
        m.process(buf.data(), block);
        if (probeAt >= 0 && t >= probeAt)
        {
            probeAt = -1;
            std::printf("probe at %.3f s: L1 %02x L2 %02x L3 %02x, sum %.3f V\n", t, m.latch(0), m.latch(1), m.latch(2), m.summer());
            for (int v = 0; v < Machine::kVoices; ++v)
            {
                const auto& p = m.pins(v);
                std::printf("  v%d wsA %.3f wsB %.3f pwA %.3f pwB %.3f freq %.3f res %.3f bal %.3f mod %.3f lin %.3f log %.3f sel %.2f rtA %.0fk rtB %.0fk | rampA %.2f rampB %.2f out %.3f\n",
                            v + 1, p.waveA, p.waveB, p.pwA, p.pwB, p.freq, p.res, p.balance, p.mod, p.linear, p.log, p.select, p.rtA / 1e3,
                            p.rtB / 1e3, m.voice(v).converter(0).ramp(), m.voice(v).converter(1).ramp(), m.voice(v).filterOut());
            }
        }
        if (t >= from)
            wav.insert(wav.end(), buf.begin(), buf.end());
        std::string d;
        for (const auto x : m.board().digits())
        {
            d += segChar(x);
            if (x & 0x80) d += '.';
        }
        char leds[8];
        std::snprintf(leds, sizeof leds, " [%02x]", m.board().leds());
        d += leds;
        if (d != shown)
        {
            std::printf("%8.3f s  display \"%s\"\n", t, d.c_str());
            shown = d;
        }
        if (!midiOutPath.empty())
            midiOutBytes.insert(midiOutBytes.end(), m.board().midiOut().begin(), m.board().midiOut().end());
        m.board().midiOut().clear();
    }
    std::printf("calibration flags 7225 %02x 7226 %02x 7227 %02x\n", m.board().peek(0x7225), m.board().peek(0x7226), m.board().peek(0x7227));
    std::printf("PC %04x, %llu cycles, %llu IRQs, L3 %02x\n", m.board().cpu().pc(), (unsigned long long)m.board().now(),
                (unsigned long long)m.board().irqCount(), m.latch(2));
    std::printf("voices asleep %d, summer %.3g V\n", m.voicesAsleep(), m.summer());
    for (int v = 0; v < Machine::kVoices; ++v)
        std::printf("  v%d lin %.4f log %.4f gain %.3g\n", v + 1, m.pins(v).linear, m.pins(v).log, m.voice(v).vcaGain(m.pins(v)));
    const auto st = m.solverStats();
    std::printf("solver: %lld solves, %lld retried, %lld failures, worst %d iterations, %.2f a solve\n", (long long)st.vcf.solves,
                (long long)st.vcf.retried, (long long)st.vcf.failures, st.vcf.worst,
                double(st.vcf.iterations) / double(std::max<int64_t>(1, st.vcf.solves)));
    if (!wavPath.empty())
    {
        writeWav(wavPath, wav, rate);
        double peak = 0, rms = 0;
        for (const auto x : wav) { peak = std::max(peak, double(std::fabs(x))); rms += double(x) * x; }
        std::printf("wrote %s: %zu samples, peak %.3f, rms %.4f\n", wavPath.c_str(), wav.size(), peak, std::sqrt(rms / std::max<size_t>(1, wav.size())));
    }
    if (!midiOutPath.empty())
    {
        std::ofstream f(midiOutPath, std::ios::binary);
        f.write(reinterpret_cast<const char*>(midiOutBytes.data()), std::streamsize(midiOutBytes.size()));
    }
    if (!saveRam.empty())
    {
        std::ofstream f(saveRam, std::ios::binary);
        f.write(reinterpret_cast<const char*>(m.board().ram().data()), Board::kRamSize);
    }
    return 0;
}
