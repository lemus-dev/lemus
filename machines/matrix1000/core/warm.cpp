#include "warm.h"

#include <algorithm>
#include <map>

namespace matrix1000 {

namespace {

constexpr int kRate = 48000;
constexpr int kBlock = 480; // 10 ms

char segChar(uint8_t s)
{
    static const std::map<uint8_t, char> m = {
        {0x3f, '0'}, {0x06, '1'}, {0x5b, '2'}, {0x4f, '3'}, {0x66, '4'}, {0x6d, '5'}, {0x7d, '6'}, {0x07, '7'},
        {0x7f, '8'}, {0x6f, '9'}, {0x77, 'A'}, {0x7c, 'b'}, {0x39, 'C'}, {0x58, 'c'}, {0x5e, 'd'}, {0x79, 'E'},
        {0x71, 'F'}, {0x3d, 'G'}, {0x76, 'H'}, {0x74, 'h'}, {0x30, 'I'}, {0x1e, 'J'}, {0x38, 'L'}, {0x54, 'n'},
        {0x5c, 'o'}, {0x73, 'P'}, {0x67, 'q'}, {0x50, 'r'}, {0x78, 't'}, {0x3e, 'U'}, {0x1c, 'u'}, {0x6e, 'y'},
        {0x40, '-'}, {0x00, ' '}, {0x08, '_'}};
    const auto it = m.find(uint8_t(s & 0x7f));
    return it == m.end() ? '?' : it->second;
}

} // namespace

std::string displayText(const Machine& m)
{
    std::string s;
    for (const auto d : const_cast<Machine&>(m).board().digits())
        s += segChar(d);
    return s;
}

std::vector<std::vector<uint8_t>> singlePatches(const std::vector<uint8_t>& sysex)
{
    std::vector<std::vector<uint8_t>> out;
    for (size_t i = 0; i < sysex.size(); ++i)
    {
        if (sysex[i] != 0xf0)
            continue;
        size_t j = i + 1;
        while (j < sysex.size() && sysex[j] != 0xf7)
            ++j;
        if (j < sysex.size() && j - i + 1 == 275 && sysex[i + 1] == 0x10 && sysex[i + 2] == 0x06 && sysex[i + 3] == 0x01)
            out.emplace_back(sysex.begin() + long(i), sysex.begin() + long(j) + 1);
        i = j;
    }
    return out;
}

WarmUp warmUp(Machine& m, const std::function<bool()>& cancel, const std::vector<uint8_t>& patches)
{
    WarmUp r;
    m.prepare(kRate);
    m.board().ram().fill(0);
    m.board().setKey(Board::Enter, true);
    m.powerOn();
    std::vector<float> buf(kBlock);
    // Enter held through the start (2 s), then the calibration (about 40 s on this model) with the
    // mode LEDs dark, the firmware's restart, the version, and the patch with the Patch LED lit.
    const double limit = 180.0;
    double t = 0;
    for (; t < limit; t += double(kBlock) / kRate)
    {
        if (cancel && cancel())
            return r;
        if (t >= 2.0)
            m.board().setKey(Board::Enter, false);
        // The calibration listens to the voices through the tune comparator: they run.
        m.process(buf.data(), kBlock);
        if (t > 3.0 && (m.board().leds() & 1) && displayText(m) != "111")
            break;
    }
    // The factory patches, as a librarian sends them: Set Bank, then each patch, 100 ms apart (each
    // takes 88 ms at 31.25 kbaud; the manual asks for 10 ms between them), then the bank unlocked and
    // patch 000 selected again.
    const auto singles = singlePatches(patches);
    auto send = [&](const std::vector<uint8_t>& msg, double gap) {
        for (const auto b : msg)
            m.board().midiIn(b);
        for (double w = 0; w < gap; w += double(kBlock) / kRate)
        {
            m.idle(kBlock);
            t += double(kBlock) / kRate;
        }
    };
    for (size_t i = 0; i < singles.size() && i < 200 && t < limit; ++i)
    {
        if (cancel && cancel())
            return r;
        if (i % 100 == 0)
            send({0xf0, 0x10, 0x06, 0x0a, uint8_t(i / 100), 0xf7}, 0.05);
        send(singles[i], 0.1);
    }
    if (!singles.empty())
    {
        send({0xf0, 0x10, 0x06, 0x0a, 0x00, 0xf7}, 0.05);
        send({0xc0, 0x00}, 0.05);
        send({0xf0, 0x10, 0x06, 0x0c, 0xf7}, 0.3);
    }
    r.seconds = t;
    r.display = displayText(m);
    r.failures = uint8_t(m.board().peek(0x7225) | m.board().peek(0x7226) | m.board().peek(0x7227));
    r.ok = t < limit && r.failures == 0;
    return r;
}

void boot(Machine& m)
{
    m.powerOn();
    // OS 1.11 shows its version for 4 s, then the patch.
    for (double t = 0; t < 6.0; t += double(kBlock) / kRate)
    {
        m.idle(kBlock);
        if (t > 4.0 && (m.board().leds() & 1))
            break;
    }
}

bool neverStarted(const std::vector<uint8_t>& ram)
{
    if (ram.size() != size_t(Board::kRamSize))
        return false;
    auto blank = [&](int from, int to) { return std::all_of(ram.begin() + from, ram.begin() + to, [](uint8_t b) { return b == 0; }); };
    for (int voice = 0; voice < 6; ++voice)
        if (const int table = 0x300 * voice + 0x2a8; !blank(table, table + 20))
            return false;
    return blank(0x2000, Board::kRamSize); // banks 1-3: the stored patches
}

} // namespace matrix1000
