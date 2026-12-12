// The MC68000 (IC45, 10 MHz) on Moira (core/moira, MIT, Dirk W. Hoffmann), behind a small class so
// that nothing else includes Moira's C++20 headers. The board is the bus.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace proteus {

class CpuBus {
public:
	virtual ~CpuBus() = default;
	virtual uint8_t read8(uint32_t addr) = 0;
	virtual uint16_t read16(uint32_t addr) = 0;
	virtual void write8(uint32_t addr, uint8_t v) = 0;
	virtual void write16(uint32_t addr, uint16_t v) = 0;
	// the interrupt acknowledge for `level`: a vector from the device, or -1 for the autovector
	virtual int vector(int level) = 0;
	// the clock moved by `cycles` inside an instruction's run (for devices read mid-run)
	virtual void synced(int64_t clock) { (void)clock; }

	// the CPU's fast path past the calls above, for memory with no side effects: reads under
	// 0x100000 from fastRom (mirrored by fastRomMask, once set), reads and writes from 0xff0000 up
	// in fastRam (64 KB)
	const uint8_t *fastRom = nullptr;
	uint32_t fastRomMask = 0;
	uint8_t *fastRam = nullptr;
};

class Cpu {
public:
	explicit Cpu(CpuBus &bus);
	~Cpu();
	Cpu(const Cpu &) = delete;
	Cpu &operator=(const Cpu &) = delete;

	void reset();
	int64_t clock() const;
	// run until the clock reaches `cycle` (the last instruction may overshoot)
	void runUntil(int64_t cycle);
	void setIpl(int level);
	uint32_t pc() const;
	uint32_t reg(int n) const;   // D0-D7 then A0-A7
	uint16_t sr() const;
	bool halted() const;
	std::string disassemble(uint32_t addr, int *len) const;

	std::vector<uint8_t> save() const;
	bool load(const std::vector<uint8_t> &state);

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};

} // namespace proteus
