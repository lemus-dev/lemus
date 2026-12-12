// The Matrix-1000's processor board, digital side (redraw sheets 1-3; research.md 2, 5): the 68B09
// (U805), the OS EPROM (U804) at $8000, the patch ROM (U803) at $2000 and the 32 KB battery RAM
// (U801) at $6000, both banked by the MISC latch (U818); the 6850 MIDI ACIA (U809) on FIRQ; the
// fifth 82C54 (U808): counter 2 on E is the IRQ timer, counters 0 and 1 measure TUNE PULSE; the
// key rows (U905) and the LED latches (U901-U904); the voice latches L1-L3 (U703-U705); the DAC's
// data and address latches (U712, U713, U709). The four DCO timers (U810-U813) are on this board
// too, but what reaches them, and the DAC and the latches, is handed to the analog side as a list
// of timed events (machine.h runs the counters at their own cycles).
#pragma once

#include "m6809/m6809.h"
#include "pit8254.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace matrix1000 {

// First in first out over one buffer that only grows (as machines/xpander's ByteFifo): nothing is
// allocated on the audio thread once it holds the most ever waiting (a deque allocates and frees a
// block for every 4 KB that pass through).
template <typename T>
class Fifo
{
public:
    explicit Fifo(size_t reserve) : m_reserve(reserve) { m_buf.reserve(reserve); }
    bool empty() const { return m_head == m_buf.size(); }
    size_t size() const { return m_buf.size() - m_head; }
    const T& front() const { return m_buf[m_head]; }
    void push_back(const T& v)
    {
        if (m_head >= m_reserve && 2 * m_head >= m_buf.size())
        {
            m_buf.erase(m_buf.begin(), m_buf.begin() + std::ptrdiff_t(m_head)); // never drained: the read part goes
            m_head = 0;
        }
        m_buf.push_back(v);
    }
    template <typename... A>
    void emplace_back(A&&... a) { push_back(T(std::forward<A>(a)...)); }
    void pop_front()
    {
        if (++m_head == m_buf.size())
            clear();
    }
    void clear()
    {
        m_buf.clear();
        m_head = 0;
    }

private:
    std::vector<T> m_buf;
    size_t m_head = 0;
    size_t m_reserve;
};

struct BoardEvent
{
    enum Kind : uint8_t
    {
        Timer, // a DCO timer register write: chip 0-3 (T1-T4), reg = A1 A0, data
        Dac,   // a DAC write: reg 0 = the first byte (U712 data, U709 address from A1-A8), 1 = the second (U713)
        Latch, // reg 0 = L1 (74HC259: bit A2-A0 = D0), 1 = L2 (the same), 2 = L3 (74HC174 = data)
    };
    uint64_t cycle;
    Kind kind;
    uint8_t chip;
    uint8_t reg;
    uint8_t data;
    uint16_t address; // the full address of the write (the DAC's carries the S&H selection)
};

class Board final : public M6809::Bus
{
public:
    static constexpr int kRamSize = 0x8000;
    static constexpr int kKeys = 15;
    // Keys, as the manual names them; the matrix position of each is in board.cpp.
    enum Key { K0, K1, K2, K3, K4, K5, K6, K7, K8, K9, Select, BankLock, Plus, Minus, Enter };

    // os: 32 KB (U804, $8000-$FFFF); patches: 64 KB (U803).
    Board(const uint8_t* os, const uint8_t* patches);

    void powerOn();
    // Runs to bus cycle `end`, counted from power-on. The CPU may finish an instruction a few cycles
    // past it; the next call then runs that much less.
    void run(uint64_t end);
    uint64_t now() const { return m_cpu.totalCycles(); }

    // Battery RAM (U801): the session's state.
    std::array<uint8_t, kRamSize>& ram() { return m_ram; }

    void setKey(int key, bool down);
    // MIDI IN: bytes in arrival order, delivered at 31.25 kbaud.
    void midiIn(uint8_t byte) { m_rxQueue.push_back(byte); }
    size_t midiInPending() const { return m_rxQueue.size(); }
    std::vector<uint8_t>& midiOut() { return m_txOut; }

    // TUNE PULSE (U4, LM311): the analog side's comparator, given before the cycle it changes at.
    void setTunePulse(uint64_t cycle, bool level);

    // What the panel shows: the three digits' segments (U902, U904, U903: bit per segment, 1 = lit)
    // and the six mode LEDs (U901, 1 = lit).
    std::array<uint8_t, 3> digits() const;
    uint8_t leds() const;
    uint8_t misc() const { return m_misc; }

    // The events since the last take, oldest first.
    std::vector<BoardEvent>& events() { return m_events; }

    // Bus
    uint8_t read(uint16_t address) override;
    void write(uint16_t address, uint8_t data) override;
    void interruptAcknowledge(int) override {}

    const M6809& cpu() const { return m_cpu; }
    void setCpuHook(M6809::Hook hook, void* user) { m_cpu.setHook(hook, user); }
    // Tools: a memory read without side effects (ROM and RAM as banked now; I/O reads 0xff).
    uint8_t peek(uint16_t address) const
    {
        if (address >= 0x8000) return m_os[address - 0x8000];
        if (address >= 0x6000) return m_ram[size_t(((m_misc & 3) << 13) | (address & 0x1fff))];
        if (address >= 0x2000 && address < 0x4000) return m_patches[size_t(((m_misc & 7) << 13) | (address & 0x1fff))];
        return 0xff;
    }
    // Tools: IRQs raised since power-on, and U808's writes (address, data).
    uint64_t irqCount() const { return m_irqCount; }
    uint8_t aciaControl() const { return m_aciaControl; }
    uint64_t midiBytesRead() const { return m_rxRead; }
    const std::vector<std::pair<uint16_t, uint8_t>>& u808Writes() const { return m_u808Writes; }

private:
    void catchUp(uint64_t cycle);
    void clockU808(uint64_t cycle);
    void updateAciaIrq();

    const uint8_t* m_os;
    const uint8_t* m_patches;
    M6809 m_cpu;
    std::array<uint8_t, kRamSize> m_ram {};
    uint8_t m_misc = 0; // U818: VA13-VA15 in D0-D2

    // U808: counter 0 counts TUNE PULSE's falling edges, counter 1 counts E while TUNE PULSE is high,
    // counter 2 counts E and its OUT is IRQ* (active low).
    Pit8254 m_u808;
    uint64_t m_u808Time = 0;
    bool m_tune = false;
    Fifo<std::pair<uint64_t, bool>> m_tuneEdges {1024};
    bool m_irq = false;
    uint64_t m_irqCount = 0;
    std::vector<std::pair<uint16_t, uint8_t>> m_u808Writes;

    // 6850 ACIA (U809): 500 kHz / 16 = 31.25 kbaud, 10 bits = 640 E cycles a byte. CTS* = TUNE PULSE.
    uint8_t m_aciaControl = 0x03;
    bool m_rdrf = false, m_tdre = true, m_overrun = false;
    uint8_t m_rxData = 0;
    uint64_t m_rxRead = 0;
    uint64_t m_rxBusyUntil = 0;
    Fifo<uint8_t> m_rxQueue {4096};
    uint64_t m_txDoneAt = 0;
    bool m_txBusy = false;
    uint8_t m_txData = 0;
    std::vector<uint8_t> m_txOut;

    std::array<uint8_t, 4> m_led {}; // U902, U904, U903, U901 as written
    std::array<uint8_t, 2> m_keyColumn {}; // pressed keys by column: bit 7 = ROW0 ... bit 0 = ROW7

    std::vector<BoardEvent> m_events;
};

} // namespace matrix1000
