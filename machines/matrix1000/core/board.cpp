#include "board.h"

#include <algorithm>

namespace matrix1000 {

namespace {
constexpr int kByteCycles = 640; // one MIDI byte (10 bits at 31.25 kbaud) in E cycles

// The key matrix (redraw "LED & SWITCH SCAN"): U815:A drives column 0 (keys 0-7) at A1 A0 = 00 and
// column 1 (Select, Bank Lock, +, -, Enter, 9, 8) at 01; the rows come back through U905 (74HC240,
// inverting), ROW0 on D7 ... ROW7 on D0; the matrix's ROW1-ROW8 are the buffer's ROW0-ROW7 (checked
// against OS 1.11: each key types its own digit).
struct KeyPos { uint8_t column, bit; };
constexpr KeyPos kKeyPos[Board::kKeys] = {
    {0, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {0, 6}, {0, 7}, // 0-7
    {1, 0}, {1, 1},                                                 // 8, 9
    {1, 6}, {1, 5}, {1, 4}, {1, 3}, {1, 2},                         // Select, Bank Lock, +, -, Enter
};

// The LED latches' wiring (U901-U904 alike): CPU bit -> latch output.
constexpr int kLatchQ[8] = {3, 4, 2, 5, 1, 6, 0, 7}; // D0 -> Q3, D1 -> Q4, D2 -> Q2, ...
// Digit latch outputs -> segment (a = 0 ... g = 6, dp = 7): Q0 c, Q1 a, Q2 dp, Q3 b, Q4 e, Q5 g,
// Q6 d, Q7 f.
constexpr int kQSegment[8] = {2, 0, 7, 1, 4, 6, 3, 5};
// Mode LED latch outputs (U901) -> mode (0 Patch, 1 Channel, 2 Fine Tune, 3 Units, 4 Data Dump,
// 5 Ext. Funct.; -1 not connected): Q0 CHANNEL, Q1 UNITS, Q2 DATA D, Q3 EXT F, Q6 FINE TUNE, Q7 PATCH.
constexpr int kQMode[8] = {1, 3, 4, 5, -1, -1, 2, 0};
} // namespace

Board::Board(const uint8_t* os, const uint8_t* patches) : m_os(os), m_patches(patches), m_cpu(*this)
{
    m_cpu.setRom(0x8000, m_os);
    m_txOut.reserve(1024); // a block's, and a sample's events: the audio thread doesn't grow them
    m_events.reserve(256);
    m_u808Writes.reserve(256);
}

void Board::powerOn()
{
    m_misc = 0; // U818 cleared at power-up (MR from PUP)
    m_u808.reset();
    m_u808Time = m_cpu.totalCycles();
    m_tuneEdges.clear();
    m_aciaControl = 0x03;
    m_rdrf = m_overrun = m_txBusy = false;
    m_tdre = true;
    m_rxQueue.clear();
    m_led.fill(0xff);
    m_cpu.setInput(M6809::FIRQ, false);
    m_cpu.setInput(M6809::IRQ, false);
    m_cpu.reset();
}

void Board::run(uint64_t end)
{
    while (m_cpu.totalCycles() < end)
    {
        m_cpu.run(int(end - m_cpu.totalCycles()));
        catchUp(m_cpu.totalCycles());
    }
}

void Board::setTunePulse(uint64_t cycle, bool level)
{
    m_tuneEdges.push_back({cycle, level});
}

void Board::clockU808(uint64_t cycle)
{
    // E clocks counters 1 and 2; TUNE PULSE's falling edges clock counter 0 and its level gates 1.
    while (m_u808Time < cycle)
    {
        uint64_t next = cycle;
        if (!m_tuneEdges.empty() && m_tuneEdges.front().first < next)
            next = std::max(m_tuneEdges.front().first, m_u808Time);
        // Counter 2 between events in one go where nothing but counting happens.
        while (m_u808Time < next)
        {
            const int span = int(std::min<uint64_t>(next - m_u808Time, 1 << 20));
            const int q2 = m_u808.quiet(2, span), q1 = m_u808.quiet(1, span);
            const int q = std::min(q1, q2);
            if (q > 0)
            {
                m_u808.countDown(1, q);
                m_u808.countDown(2, q);
                m_u808Time += uint64_t(q);
                continue;
            }
            m_u808.clock(1);
            m_u808.clock(2);
            ++m_u808Time;
            const bool irq = !m_u808.out(2);
            if (irq && !m_irq)
                ++m_irqCount;
            m_irq = irq;
            m_cpu.setInput(M6809::IRQ, irq);
        }
        while (!m_tuneEdges.empty() && m_tuneEdges.front().first <= m_u808Time)
        {
            const bool level = m_tuneEdges.front().second;
            m_tuneEdges.pop_front();
            if (m_tune && !level)
                m_u808.clock(0);
            m_tune = level;
            m_u808.setGate(1, level);
        }
    }
}

void Board::catchUp(uint64_t cycle)
{
    clockU808(cycle);

    // MIDI IN: the next byte lands when the previous one has been shifted in.
    while (!m_rxQueue.empty() && m_rxBusyUntil + kByteCycles <= cycle)
    {
        m_rxBusyUntil = std::max(m_rxBusyUntil + kByteCycles, cycle - kByteCycles);
        if (m_rdrf)
            m_overrun = true;
        else
        {
            m_rxData = m_rxQueue.front();
            m_rdrf = true;
        }
        m_rxQueue.pop_front();
    }
    if (m_rxQueue.empty() && m_rxBusyUntil + kByteCycles < cycle)
        m_rxBusyUntil = cycle - kByteCycles; // idle line: the next byte starts on arrival
    if (m_txBusy && m_txDoneAt <= cycle)
    {
        m_txOut.push_back(m_txData);
        m_txBusy = false;
        m_tdre = true;
    }
    updateAciaIrq();
}

void Board::updateAciaIrq()
{
    const bool rxIrq = (m_aciaControl & 0x80) && (m_rdrf || m_overrun);
    const bool txIrq = ((m_aciaControl & 0x60) == 0x20) && m_tdre;
    m_cpu.setInput(M6809::FIRQ, rxIrq || txIrq);
}

void Board::setKey(int key, bool down)
{
    if (key < 0 || key >= kKeys)
        return;
    const auto p = kKeyPos[key];
    if (down)
        m_keyColumn[p.column] |= uint8_t(1 << p.bit);
    else
        m_keyColumn[p.column] &= uint8_t(~(1 << p.bit));
}

std::array<uint8_t, 3> Board::digits() const
{
    std::array<uint8_t, 3> d {};
    for (int i = 0; i < 3; ++i)
        for (int b = 0; b < 8; ++b)
            if (!(m_led[size_t(i)] & (1 << b))) // a segment is lit when its latch output is low
                d[size_t(i)] |= uint8_t(1 << kQSegment[kLatchQ[b]]);
    return d;
}

uint8_t Board::leds() const
{
    uint8_t r = 0;
    for (int b = 0; b < 8; ++b)
    {
        const int mode = kQMode[kLatchQ[b]];
        if (mode >= 0 && !(m_led[3] & (1 << b)))
            r |= uint8_t(1 << mode);
    }
    return r;
}

uint8_t Board::read(uint16_t address)
{
    if (address >= 0x8000)
        return m_os[address - 0x8000];
    if (address >= 0x6000)
        return m_ram[size_t(((m_misc & 3) << 13) | (address & 0x1fff))];
    if (address >= 0x4000)
        return 0xff; // U802 not fitted
    if (address >= 0x2000)
        return m_patches[size_t(((m_misc & 7) << 13) | (address & 0x1fff))];
    switch (address & 0x1c00)
    {
        case 0x0000: case 0x0400: case 0x0800: case 0x0c00:
            return 0xff; // the DCO timers' counts aren't read by the firmware
        case 0x1400:
            catchUp(m_cpu.now());
            if (address & 0x200)
                return m_u808.read(address & 3);
            if ((address & 6) != 6)
                return 0xff;
            if (address & 1)
            {
                const uint8_t d = m_rxData;
                m_rxRead += m_rdrf;
                m_rdrf = false;
                m_overrun = false;
                updateAciaIrq();
                return d;
            }
            else
            {
                const bool irq = ((m_aciaControl & 0x80) && (m_rdrf || m_overrun)) || (((m_aciaControl & 0x60) == 0x20) && m_tdre);
                // CTS* is TUNE PULSE: it shows in bit 3 and holds TDRE low while high.
                return uint8_t((m_rdrf ? 1 : 0) | (m_tdre && !m_tune ? 2 : 0) | (m_tune ? 8 : 0) | (m_overrun ? 0x20 : 0) |
                               (irq ? 0x80 : 0));
            }
        case 0x1800:
            // SW*: the selected column's pressed keys (U815:A on A1 A0).
            return (address & 3) < 2 ? m_keyColumn[address & 1] : 0;
        default:
            return 0xff;
    }
}

void Board::write(uint16_t address, uint8_t data)
{
    if (address >= 0x8000)
        return;
    if (address >= 0x6000)
    {
        m_ram[size_t(((m_misc & 3) << 13) | (address & 0x1fff))] = data;
        return;
    }
    if (address >= 0x2000)
        return;
    const uint64_t now = m_cpu.now();
    switch (address & 0x1c00)
    {
        case 0x0000: case 0x0400: case 0x0800: case 0x0c00:
            m_events.push_back({now, BoardEvent::Timer, uint8_t((address >> 10) & 3), uint8_t(address & 3), data, address});
            return;
        case 0x1000:
            m_events.push_back({now, BoardEvent::Dac, 0, uint8_t(address & 1), data, address});
            return;
        case 0x1400:
            catchUp(now);
            if (address & 0x200)
            {
                m_u808.write(address & 3, data);
                if (m_u808Writes.size() < 256)
                    m_u808Writes.emplace_back(address, data);
                return;
            }
            if ((address & 6) != 6)
                return;
            if (address & 1)
            {
                m_txData = data;
                m_tdre = false;
                m_txBusy = true;
                m_txDoneAt = now + kByteCycles;
            }
            else
            {
                if ((data & 3) == 3)
                {
                    m_rdrf = m_overrun = m_txBusy = false;
                    m_tdre = true;
                }
                m_aciaControl = data;
            }
            updateAciaIrq();
            return;
        case 0x1c00:
            switch ((address >> 7) & 7)
            {
                case 0: m_events.push_back({now, BoardEvent::Latch, 0, 0, uint8_t(((address & 7) << 1) | (data & 1)), address}); return;
                case 1: m_events.push_back({now, BoardEvent::Latch, 0, 1, uint8_t(((address & 7) << 1) | (data & 1)), address}); return;
                case 2: m_events.push_back({now, BoardEvent::Latch, 0, 2, uint8_t(data & 0x3f), address}); return;
                case 3: m_misc = uint8_t(data & 0x3f); return;
                case 4: m_led[0] = data; return;
                case 5: m_led[1] = data; return;
                case 6: m_led[2] = data; return;
                case 7: m_led[3] = data; return;
            }
            return;
        default:
            return;
    }
}

} // namespace matrix1000
