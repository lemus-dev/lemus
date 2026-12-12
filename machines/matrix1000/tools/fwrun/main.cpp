// The Matrix-1000's firmware headless, without the analog side: boots OS 1.11 on the processor
// board, presses keys on a script, sends MIDI, and prints what the display shows and what reaches
// the voices (DCO timer writes, DAC writes by S&H, latch writes).
//
//   matrix1000fw [--os FILE] [--patches FILE] [--seconds S] [--enter] [--keys "T:KEY[,T:KEY...]"]
//                [--midi "T:HEX HEX ...;..."] [--trace]
//
// KEY: 0-9, sel, bank, +, -, ent (held 100 ms). --enter holds Enter through power-on (the manual's
// re-initialization). --trace prints every event.
#include "matrix1000/core/board.h"

#include <algorithm>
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

std::string displayString(const Board& b)
{
    std::string s;
    const auto d = b.digits();
    for (int i = 0; i < 3; ++i)
    {
        s += segChar(d[size_t(i)]);
        if (d[size_t(i)] & 0x80)
            s += '.';
    }
    char leds[16];
    std::snprintf(leds, sizeof leds, " [%02x]", b.leds());
    return s + leds;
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
    double seconds = 5, cvAt = 1e9;
    bool enter = false, trace = false;
    std::string keys, midi;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--os") osPath = next();
        else if (a == "--patches") patchPath = next();
        else if (a == "--seconds") seconds = std::atof(next().c_str());
        else if (a == "--enter") enter = true;
        else if (a == "--trace") trace = true;
        else if (a == "--keys") keys = next();
        else if (a == "--midi") midi = next();
        else if (a == "--cv") cvAt = std::atof(next().c_str());
        else
        {
            std::fprintf(stderr, "unknown option %s\n", a.c_str());
            return 1;
        }
    }
    const auto os = load(osPath, 0x8000);
    const auto patches = load(patchPath, 0x10000);
    Board board(os.data(), patches.data());

    struct KeyAt { uint64_t at; int key; bool down; };
    std::vector<KeyAt> keyScript;
    {
        std::stringstream ss(keys);
        std::string item;
        while (std::getline(ss, item, ','))
        {
            const auto c = item.find(':');
            if (c == std::string::npos)
                continue;
            const uint64_t t = uint64_t(std::atof(item.substr(0, c).c_str()) * 2e6);
            const int k = keyIndex(item.substr(c + 1));
            keyScript.push_back({t, k, true});
            keyScript.push_back({t + 200000, k, false});
        }
    }
    struct MidiAt { uint64_t at; std::vector<uint8_t> bytes; };
    std::vector<MidiAt> midiScript;
    {
        std::stringstream ss(midi);
        std::string item;
        while (std::getline(ss, item, ';'))
        {
            const auto c = item.find(':');
            if (c == std::string::npos)
                continue;
            MidiAt m {uint64_t(std::atof(item.substr(0, c).c_str()) * 2e6), {}};
            std::stringstream hs(item.substr(c + 1));
            std::string h;
            while (hs >> h)
                m.bytes.push_back(uint8_t(std::strtol(h.c_str(), nullptr, 16)));
            midiScript.push_back(m);
        }
    }

    if (enter)
        board.setKey(Board::Enter, true);
    board.powerOn();
    const uint64_t end = uint64_t(seconds * 2e6);
    std::string shown;
    std::map<int, int> timerWrites, latchWrites, pcs;
    std::map<int, int> dacBySelect; // U709 address bits -> count
    int dacWrites = 0;
    // The last DAC word per (U709 address): code (12 bits), FAST, S&H enabled; and when.
    struct Cv { int code = -1; bool fast = false, enabled = false; int writes = 0, fastWrites = 0; };
    std::map<int, Cv> cvs;
    int pendingAddr = -1;
    uint8_t pendingHi = 0;
    const double cvFrom = cvAt;
    uint64_t t = 0;
    size_t ki = 0, mi = 0;
    while (t < end)
    {
        t += 1000;
        if (enter && t > 2000000)
        {
            board.setKey(Board::Enter, false);
            enter = false;
        }
        for (; ki < keyScript.size() && keyScript[ki].at <= t; ++ki)
            board.setKey(keyScript[ki].key, keyScript[ki].down);
        for (; mi < midiScript.size() && midiScript[mi].at <= t; ++mi)
            for (const auto b : midiScript[mi].bytes)
                board.midiIn(b);
        // In steps of about one analog sample (as the machine runs it): interrupts are raised at
        // step ends.
        for (uint64_t u = t - 1000 + 10; u <= t; u += 10)
            board.run(u);
        if (t > end - 2000000)
            ++pcs[board.cpu().pc()];
        const auto s = displayString(board);
        if (s != shown)
        {
            std::printf("%8.3f s  display \"%s\"\n", double(t) / 2e6, s.c_str());
            shown = s;
        }
        for (const auto& e : board.events())
        {
            switch (e.kind)
            {
                case BoardEvent::Timer: ++timerWrites[e.chip * 4 + e.reg]; break;
                case BoardEvent::Latch: ++latchWrites[e.reg]; break;
                case BoardEvent::Dac:
                    ++dacWrites;
                    if (e.reg == 0)
                    {
                        ++dacBySelect[(e.address >> 1) & 0xff];
                        pendingAddr = (e.address >> 1) & 0xff;
                        pendingHi = e.data;
                    }
                    else if (pendingAddr >= 0 && !(e.data & 4) && double(e.cycle) / 2e6 >= cvFrom)
                    {
                        // The second byte with D2 = 0 connects the S&H (U715 E2*): the word is complete.
                        auto& c = cvs[pendingAddr];
                        c.code = ((pendingHi & 0x7f) << 5) | (e.data >> 3);
                        c.fast = !(pendingHi & 0x80);
                        c.enabled = !(e.data & 4);
                        ++c.writes;
                        c.fastWrites += c.fast;
                    }
                    break;
            }
            if (trace)
                std::printf("%10llu  %s chip %d reg %d data %02x addr %04x\n", (unsigned long long)e.cycle,
                            e.kind == BoardEvent::Timer ? "timer" : e.kind == BoardEvent::Dac ? "dac  " : "latch", e.chip, e.reg,
                            e.data, e.address);
        }
        board.events().clear();
        auto& out = board.midiOut();
        if (!out.empty())
        {
            std::printf("%8.3f s  midi out", double(t) / 2e6);
            for (const auto b : out)
                std::printf(" %02x", b);
            std::printf("\n");
            out.clear();
        }
    }
    std::printf("\nPC %04x, %llu cycles, %llu IRQs\n", board.cpu().pc(), (unsigned long long)board.now(),
                (unsigned long long)board.irqCount());
    std::printf("ACIA control %02x, MIDI bytes read %llu, pending %zu\n", board.aciaControl(),
                (unsigned long long)board.midiBytesRead(), board.midiInPending());
    std::printf("PCs in the last second:");
    {
        std::vector<std::pair<int, int>> v;
        for (const auto& [pc, n] : pcs)
            v.emplace_back(n, pc);
        std::sort(v.rbegin(), v.rend());
        for (size_t i = 0; i < v.size() && i < 12; ++i)
            std::printf(" %04x:%d", v[i].second, v[i].first);
    }
    std::printf("\nU808 writes:");
    for (const auto& [a, d] : board.u808Writes())
        std::printf(" %04x=%02x", a, d);
    std::printf("\n");
    std::printf("timer writes (chip*4+reg):");
    for (const auto& [k, n] : timerWrites)
        std::printf(" %d:%d", k, n);
    std::printf("\nlatch writes:");
    for (const auto& [k, n] : latchWrites)
        std::printf(" L%d:%d", k + 1, n);
    std::printf("\nDAC writes %d; first bytes by U709 address (A8-A1):", dacWrites);
    for (const auto& [k, n] : dacBySelect)
        std::printf(" %02x:%d", k, n);
    std::printf("\n");
    if (!cvs.empty())
    {
        std::printf("\nCV words since %.2f s: group ch range -> code (fast writes / writes)\n", cvFrom);
        for (const auto& [a, c] : cvs)
            std::printf("  SH%d ch%d R%d%d  %4d %s%s (%d/%d)\n", ((a >> 3) & 7) + 1, a & 7, (a >> 7) & 1, (a >> 6) & 1, c.code,
                        c.enabled ? "" : "off ", c.fast ? "fast" : "", c.fastWrites, c.writes);
    }
    return 0;
}
