// The H3000's main board, its digital side (schematic 132072 rev M, 07/25/89): the brain (68A09
// with its paged EPROMs, SRAM and NVRAM, the LCD, keys, wheel, MIDI UART, the fader latches), the
// three PELs (TMS32010) on the global bus, the delay memory, the converters' registers and the two
// frequency synthesizers. No JUCE. docs/firmware.md has the maps this follows.
//
// Time: one PEL instruction cycle (CLK2 / 4 = 4.5864 MHz) is the unit; a sample period (CLK1S,
// 44.1 kHz) is 104 of them, a brain E cycle 4, a frequency-synthesizer count (CLK1, 36.69 MHz) 1/8.
//
// Brain map:
//   0000h-3FFFh  the page window: page byte (U51, written at 8052h) bit 7 clear: application EPROM
//                U250-U253 (bits 5-4), its 16K page (bits 3-0); A0h: the NVRAM; 80h: the host
//                interface to the PELs (writes, bits 3-0 the PEL); E0h-E3h: the OS EPROM's 16K pages
//   6000h-7FFFh  SRAM (U54)
//   8000h-801Fh  brain port: global bus access, port = A1-A3 (even byte: high, odd byte: the cycle)
//   8020h-803Fh  fader latch (MDAC data, A0-A4 the MDAC)
//   8050h/8051h  global data read back (high/low); 8052h page latch; 8053h status; 8055h FIRQ reset
//   8056h/8057h  front panel switch groups
//   8060h-8063h  LCD (A1 = RS; each access toggles E: the second one does the transfer)
//   8080h/8081h  FASTHAND (A0 into the flip-flop)
//   80A0h-80A7h  bit latch U62 (D0): 1 relay, 2 PEL reset, 3 BIOZ enable, 4/5 freq select A/B,
//                6 fader strobe, 7 NMI reset
//   8300h/8301h  68A50 MIDI UART
//   8400h-FFFFh  the OS EPROM's low 32K (from 8000h; 8000h-83FFh is blank in the EPROM)
#pragma once

#include "byte_fifo.h"
#include "m6809/m6809.h"
#include "tms32010.h"

#include <array>
#include <climits>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace h3000 {

constexpr double kSampleRate = 44100.0;
constexpr int kCyclesPerSample = 104;            // PEL instruction cycles per CLK1S period
constexpr int kClk1PerCycle = 8;                 // CLK1 (36.69 MHz) ticks per PEL cycle
constexpr int kBrainCyclesPerSample = 26;        // E cycles
constexpr int kPelCyclesPerE = 4;
constexpr int kLcdColumns = 40;

// The LCD's controller (an HD44780 type, 2 x 40).
struct Lcd {
	uint8_t ddram[128]{};
	uint8_t cgram[64]{};
	int addr = 0;
	// The data register: data reads go through it. Setting an address (or a cursor shift) and each
	// read load it from the RAM at the new address; a write leaves the written character in it, so
	// a read right after a write returns that (the data sheet's "Read data from CG or DDRAM").
	uint8_t dr = 0;
	bool cgMode = false, incr = true, displayOn = false, cursorOn = false, blinkOn = false;
	// Function set's N: in 2-line mode the address counter runs 00h-27h then 40h-67h (27h + 1 is
	// 40h, 67h + 1 is 00h); in 1-line mode 00h-4Fh. The OS writes both lines in one run of 80.
	bool twoLines = false;
	void step(int d);
	Lcd();
	void write(bool rs, uint8_t v);
	uint8_t read(bool rs);
	void line(int n, uint8_t out[kLcdColumns]) const;
	std::string text(int n) const; // printable, for logs: custom characters as '#'
};

// The 68A50 as the firmware uses it: MIDI at 31.25 kbaud, receive interrupt.
struct Acia {
	uint8_t control = 0, status = 0x02, rx = 0;
	bool rxFull = false;
	lemus::ByteFifo in;
	std::vector<uint8_t> out;
	int rxTimer = 0; // E cycles until the next byte may arrive (320 bit times of the clock)
	void write(int rs, uint8_t v);
	uint8_t read(int rs);
	void tick(int cycles);
	bool irq() const { return (control & 0x80) && rxFull; }
};

class Board : private M6809::Bus {
public:
	struct Roms {
		std::vector<uint8_t> os;          // U53, 64K
		std::array<std::vector<uint8_t>, 4> app; // U250-U253, empty if unfitted
	};
	struct DacEvent {
		int channel;  // 0 left, 1 right
		int clk1;     // CLK1 ticks into the sample period the output changes at (up to one period on)
		int16_t value;
	};

	// The OS EPROM is an H3000 one (reset vector 8400h, a module header on page 0).
	static bool checkOs(const std::vector<uint8_t> &rom);

	explicit Board(Roms roms);
	~Board() override;
	Board(const Board &) = delete;
	Board &operator=(const Board &) = delete;

	// POWER on: the brain from reset, the PELs held, the NVRAM as the battery kept it.
	void powerOn();
	// The whole board as bytes, appended to `out` (a session load carries on where the unit was):
	// the brain, the PELs, the RAMs, the delay memory, the latches, the LCD and the converters'
	// clocks. With room reserved in `out`, it allocates nothing (the audio thread calls it).
	void saveState(std::vector<uint8_t> &out);
	// Back from saveState's bytes; false (and the board unusable) for a short or foreign blob. Keys
	// and the knob come back up and still, MIDI's queues empty.
	bool restoreState(const uint8_t *data, size_t size);
	// Room for saveState's bytes: the delay memory, the two RAMs, the PELs' RAMs and a margin.
	static constexpr size_t kStateBytes = 0x10000 * 2 + 0x4000 + 3 * (4096 * 2 + 512) + 4096;
	// One sample period: the brain's 26 E cycles and the PELs' 104 cycles, interleaved. adc: the converter's
	// codes for this period (left, right). The DAC updates it made are in dacEvents().
	void runSample(int16_t adcL, int16_t adcR);
	// One sample period with the PELs stopped where they are (the unit asleep): the brain, the LCD,
	// keys, MIDI and the NMI timer run on.
	void runSampleHeld(int16_t adcL, int16_t adcR);
	const std::vector<DacEvent> &dacEvents() const { return m_dacEvents; }

	std::array<uint8_t, 0x2000> &nvram() { return m_nvram; }
	const std::array<uint8_t, 0x2000> &sram() const { return m_sram; }
	const Lcd &lcd() const { return m_lcd; }
	M6809 &brain() { return m_cpu; }
	Tms32010 &pel(int i) { return *m_pel[size_t(i)]; }
	// The MDACs' levels as loaded (BA0-4: 2 left in, 4 right in, 3 right out, 6 left out, 5 left
	// feedback, 7 right feedback; +10h the dual MDACs' processed half, else the dry mix).
	uint8_t fader(int i) const { return m_fader[size_t(i & 31)]; }
	// RELAY DRIVE (U62 Q1): K1 and the BYPASS lamp (Q20's collector), lit while it is 1.
	bool relay() const { return m_latch259 & 0x02; }
	// U195's select: FREQ SELECT A (Q4) is its B input, B (Q5) its A input, as the programs use them
	// (Diatonic sets Q4 only and is an I2 program in the technical reference).
	int freqSelect() const { return ((m_latch259 >> 3) & 2) | ((m_latch259 >> 5) & 1); }
	uint16_t fsyn(int i) const { return m_fsynN[size_t(i & 1)]; }
	uint8_t page() const { return m_page; }
	uint16_t mail(int i) const { return m_mail[size_t(i & 3)]; }
	uint8_t contrast() const { return m_contrast; }
	uint64_t samples() const { return m_samples; }

	// The front panel's key matrix: drive line 0-5 (the bit the brain writes at 8057h: 0 keypad
	// bottom row, 1 the soft keys, 2 the function keys, 3 keypad top row, 4 keypad third row, 5
	// keypad second row) and sense bit 0, 1, 4 or 5 of the read at 8056h (keypad columns 1, 3, 2,
	// 4; soft keys 2, 4, 3, 1; PROGRAM, PARAMETER, FUNCTION, LEVEL: as the firmware answers them,
	// docs/firmware.md "Keys").
	enum Key {
		kKeySoft1 = 1 * 8 + 5, kKeySoft2 = 1 * 8 + 0, kKeySoft3 = 1 * 8 + 4, kKeySoft4 = 1 * 8 + 1,
		kKeyProgram = 2 * 8 + 0, kKeyParameter = 2 * 8 + 1, kKeyFunction = 2 * 8 + 4, kKeyLevel = 2 * 8 + 5,
	};
	void setKey(int column, int row, bool down);
	void setKey(int key, bool down) { setKey(key / 8, key % 8, down); }
	// BYPASS (S10): its own line, 8056h bit 2.
	void setBypassKey(bool down) { m_bypassKey = down; }
	// The soft knob: counts (+ clockwise), each one the firmware's count: two quadrature edges of the
	// photo-interrupter pair (8056h bits 6-7, read in the NMI handler at 94CFh). The edges go out
	// one every two NMIs, so the handler sees each state.
	void turnKnob(int counts) { m_knobPending += 2 * counts; }
	void setKnobPhase(int phase) { m_knobPhase = phase & 3; } // where the wheel rests (bring-up)

	void midiIn(uint8_t b) { m_acia.in.push_back(b); }
	std::vector<uint8_t> takeMidiOut();
	// The same, for the audio thread: f(bytes, count), and the room is kept, so nothing allocates.
	template <typename F> void takeMidiOut(F &&f)
	{
		if (m_acia.out.empty())
			return;
		f(m_acia.out.data(), m_acia.out.size());
		m_acia.out.clear();
	}

	// Bring-up: unknown I/O accesses are counted here (address -> count).
	struct Unknown { uint16_t addr; bool write; uint64_t count; uint16_t pc; };
	std::vector<Unknown> unknownAccesses() const;
	// Bring-up (h3000boot): the three tables below fill only while `trace` is set.
	bool trace = false;
	// Bring-up: global bus accesses per PEL (0-2, 3 = the brain), [pel][read 0 / write 1][port].
	std::array<std::array<std::array<uint64_t, 8>, 2>, 4> portCounts{};
	std::array<std::array<uint16_t, 8>, 4> lastWrite{};
	// Bring-up: [who][port][rw] bit set per cycle 0-103 of the period that saw such an access.
	std::array<std::array<std::array<std::array<bool, 104>, 2>, 8>, 4> accessAt{};

private:
	class PelBus;
	friend class PelBus;
	template <class Io> void serialize(Io &io);

	uint8_t read(uint16_t a) override;
	void write(uint16_t a, uint8_t v) override;
	uint8_t ioRead(uint16_t a);
	void ioWrite(uint16_t a, uint8_t v);
	uint8_t windowRead(uint16_t a);
	void windowWrite(uint16_t a, uint8_t v);
	void lcdAccess(uint16_t a, bool write, uint8_t &v);
	void latch259(int bit, bool v);
	void noteUnknown(uint16_t a, bool write);
	void updateIrq();

	// The global bus.
	uint16_t busRead(int port, int t);
	void busWrite(int port, uint16_t v, int t);
	void extendedWrite(uint16_t v, int t);
	uint16_t statusWord(int t) const;
	uint8_t statusQuick() const;
	void runPeriod();
	void outputClocks(int t0, int t1);

	Roms m_roms;
	M6809 m_cpu;
	std::array<std::unique_ptr<PelBus>, 3> m_pelBus;
	std::array<std::unique_ptr<Tms32010>, 3> m_pel;
	std::array<int, 3> m_pelT{};    // the cycle each PEL's next instruction starts, in this period
	std::array<uint16_t, 4> m_mail{}; // mailboxes 1-3
	int m_t = 0;                    // the cycle in progress (for the bus)
	int m_who = 3;                  // who is on the bus (0-2 a PEL, 3 the brain), for the counts
	std::array<uint8_t, 0x2000> m_sram{}, m_nvram{};
	Lcd m_lcd;
	Acia m_acia;
	uint8_t m_page = 0;
	uint8_t m_latch259 = 0; // U62's outputs
	std::array<uint8_t, 32> m_fader{};
	uint8_t m_faderData = 0, m_faderAddr = 0; // U64, U63
	uint8_t m_latch259Before = 0;
	bool m_bypassKey = false;
	std::array<uint8_t, 8> m_keyRows{}; // per column, bit set while down
	uint8_t m_column = 0;
	uint8_t m_contrast = 0;
	int m_knobPending = 0, m_knobPhase = 0, m_knobWait = 0; // edges to go, the Gray state 0-3
	bool m_lcdE = false;
	bool m_lcdRs = false;

	// Brain <-> PELs.
	uint8_t m_md = 0;               // U72, the high byte of a brain write
	uint16_t m_hostAddr = 0, m_hostData = 0;
	bool m_addrStat = true, m_dataStat = true;
	bool m_brainPending = false, m_brainRead = false;
	int m_brainPort = 0;
	uint16_t m_brainWord = 0, m_readBack = 0;
	bool m_fastHand = true;
	bool m_pelFirq = false;
	uint8_t m_flags = 0xff;          // U83 (cleared at power-on by nothing: assume high)
	bool m_pelReset = true;         // RESET TO PELS asserted
	bool m_pelHeld = false;         // runSampleHeld: the PELs stopped for this period
	bool m_biozLatched = false;     // U221 (second half), BIOZ ENABLE sampled at CLK1S
	bool m_nmiLine = false;
	uint64_t m_nmiCounter = 0;

	// Delay memory.
	std::vector<uint16_t> m_delay;
	uint16_t m_delayAddr = 0;
	// WRITE DELAY ADDRESS reaches a write at once but a read only a cycle later: a read in the
	// cycle after it still gets the old count's word (and counts it), the new address takes over
	// after that (busWrite).
	uint16_t m_addrNext = 0;
	int m_addrAt = 0;
	bool m_addrPending = false;
	// The output latch (U156/U157, clocked by RAS). A write is a read-modify-write cycle: the read
	// after it gets the word it replaced (busWrite). Two PELs reading in one cycle share the bus's
	// one word and one count.
	uint16_t m_wrAddr = 0, m_wrOld = 0;
	bool m_wrValid = false;
	int m_readAt = -1000;
	uint16_t m_readWord = 0;

	// Converters.
	int16_t m_adc[2]{};             // this period's codes, left/right
	std::array<uint16_t, 2> m_dacLatch{}; // first latches (written by the PELs), left/right
	std::array<bool, 2> m_fsynStat{};
	std::array<uint16_t, 2> m_fsynN{{0xcc0, 0xcc0}}, m_fsynNext{{0xcc0, 0xcc0}};
	std::array<int, 2> m_synthEdge{}; // CLK1 ticks into the period of each synthesizer's next edge
	std::array<int, 2> m_loadAt{{-1, -1}}; // the DACs' pending second-rank loads, CLK1 ticks
	// The earliest clock event outputClocks has pending (CLK1 ticks): before it, a call finds
	// nothing, so runPeriod skips it. INT_MIN: unknown (the select changed, a new period).
	int m_nextClock = INT_MIN;
	std::array<bool, 2> m_strobeDone{};
	std::vector<DacEvent> m_dacEvents;

	std::vector<Unknown> m_unknown;
	uint64_t m_samples = 0;
	int m_brainT = 0; // the brain's next instruction, in PEL cycles into this period
};

} // namespace h3000
