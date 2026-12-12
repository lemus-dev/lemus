// The 68000 on Moira (see cpu.h). Compiled as C++20, with Moira in its own namespace.
#include "cpu.h"

#include "moira/Moira.h"

namespace proteus {

namespace mo = MOIRA_NAMESPACE;

struct Cpu::Impl : public mo::Moira {
	explicit Impl(CpuBus &b) : bus(b) { setModel(mo::CPUModel::M68000); }
	CpuBus &bus;

	// ROM and RAM straight from the bus's arrays (CpuBus::fastRom, fastRam); the rest through it
	mo::u8 read8(mo::u32 a) const override
	{
		a &= 0xffffff;
		if (a < 0x100000 && bus.fastRom)
			return bus.fastRom[a & bus.fastRomMask];
		if (a >= 0xff0000 && bus.fastRam)
			return bus.fastRam[a & 0xffff];
		return bus.read8(a);
	}
	mo::u16 word(mo::u32 a) const
	{
		a &= 0xfffffe;
		if (a < 0x100000 && bus.fastRom)
		{
			const mo::u32 o = a & (bus.fastRomMask & ~1u);
			return mo::u16(bus.fastRom[o] << 8 | bus.fastRom[o + 1]);
		}
		if (a >= 0xff0000 && bus.fastRam)
		{
			const mo::u32 o = a & 0xfffe;
			return mo::u16(bus.fastRam[o] << 8 | bus.fastRam[o + 1]);
		}
		return bus.read16(a);
	}
	mo::u16 read16(mo::u32 a) const override { return word(a); }
	mo::u32 read32(mo::u32 a) const override { return mo::u32(word(a)) << 16 | word(a + 2); }
	void write8(mo::u32 a, mo::u8 v) const override
	{
		a &= 0xffffff;
		if (a >= 0xff0000 && bus.fastRam)
			bus.fastRam[a & 0xffff] = v;
		else
			bus.write8(a, v);
	}
	void put(mo::u32 a, mo::u16 v) const
	{
		a &= 0xfffffe;
		if (a >= 0xff0000 && bus.fastRam)
		{
			const mo::u32 o = a & 0xfffe;
			bus.fastRam[o] = mo::u8(v >> 8);
			bus.fastRam[o + 1] = mo::u8(v);
		}
		else
			bus.write16(a, v);
	}
	void write16(mo::u32 a, mo::u16 v) const override { put(a, v); }
	void write32(mo::u32 a, mo::u32 v) const override
	{
		put(a, mo::u16(v >> 16));
		put(a + 2, mo::u16(v));
	}
	mo::IrqMode readIrqVector(mo::u8 level, mo::u8 *vec) const override
	{
		const int v = bus.vector(level);
		if (v < 0)
			return mo::IrqMode::AUTO;
		*vec = mo::u8(v);
		return mo::IrqMode::USER;
	}
	void sync(int cycles) override
	{
		clock += cycles;
		bus.synced(clock);
	}

	using mo::Moira::clock;
};

Cpu::Cpu(CpuBus &bus) : m(std::make_unique<Impl>(bus)) {}
Cpu::~Cpu() = default;

void Cpu::reset() { m->reset(); }
int64_t Cpu::clock() const { return m->getClock(); }
void Cpu::runUntil(int64_t cycle)
{
	while (m->getClock() < cycle)
		m->execute();
}
void Cpu::setIpl(int level) { m->setIPL(mo::u8(level)); }
uint32_t Cpu::pc() const { return m->getPC0(); }
uint32_t Cpu::reg(int n) const { return n < 8 ? m->getD(n) : m->getA(n - 8); }
uint16_t Cpu::sr() const { return m->getSR(); }
bool Cpu::halted() const { return m->isHalted(); }
std::string Cpu::disassemble(uint32_t addr, int *len) const { return m->disassemble("%i", addr, len); }

std::vector<uint8_t> Cpu::save() const
{
	mo::ByteWriter w;
	m->serialize(w);
	return w.data();
}

bool Cpu::load(const std::vector<uint8_t> &state)
{
	try
	{
		mo::ByteReader r(state);
		m->serialize(r);
		return r.consumed() == state.size();
	}
	catch (...)
	{
		return false;
	}
}

} // namespace proteus
