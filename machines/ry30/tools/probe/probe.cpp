// Firmware probe: runs the RY30 program ROM on the HD6303Y core with a guessed board and logs
// what it touches outside RAM. A research tool for phase 3 (machines/ry30/docs/firmware.md).
#include "../../core/hd6303y.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace ry30;

struct Board : hd6303y::Bus {
	std::vector<uint8_t> rom;
	uint8_t ram[0x8000] = {};
	uint8_t p2 = 0xff, p2ddr = 0;
	int bank = 7;
	hd6303y::Cpu *cpu = nullptr;
	std::map<uint16_t, int> wcount, rcount;
	bool logIo = true;
	long long ioLines = 0, ioMax = 400000;
	char lcd[0x80];
	int lcdAddr = 0;
	uint8_t tg[0x40] = {};
	Board() { memset(lcd, 0x20, sizeof lcd); const char *f = getenv("RAMFILL"); if (f) memset(ram, int(strtol(f, nullptr, 16)), sizeof ram); }

	int curBank() const {
		uint8_t v = uint8_t((p2 & p2ddr) | ~p2ddr);
		return ((v >> 2) & 1) | (((v >> 5) & 1) << 1) | (((v >> 7) & 1) << 2);
	}
	uint8_t read(uint16_t a) override {
		if (a >= 0xc000) return rom[0x1c000 + (a - 0xc000)];
		if (a >= 0x8000) return rom[curBank() * 0x4000 + (a - 0x8000)];
		if (a >= 0x0200 && a < 0x0300) {
			rcount[a]++;
			uint8_t v = 0xff;
			if (a == 0x0280) v = uint8_t(lcdAddr & 0x7f); // not busy
			else if (a >= 0x2c0) v = tg[a - 0x2c0];
			if (logIo && ioLines++ < ioMax)
				printf("R %04x -> %02x  pc=%04x bank=%d\n", a, v, cpu->ppc(), curBank());
			return v;
		}
		return ram[a];
	}
	uint8_t peek(uint16_t a) override { return a >= 0x8000 ? read(a) : ram[a]; }
	void write(uint16_t a, uint8_t d) override {
		if (a >= 0x8000) return;
		if (a >= 0x0200 && a < 0x0300) {
			wcount[a]++;
			if (a == 0x0200) keyRow = d;
			if (a == 0x0280) {
				if (d & 0x80) lcdAddr = d & 0x7f;
			} else if (a == 0x0281) {
				lcd[lcdAddr & 0x7f] = char(d); lcdAddr = (lcdAddr + 1) & 0x7f;
			} else if (a >= 0x2c0) tg[a - 0x2c0] = d;
			if (logIo && ioLines++ < ioMax)
				printf("W %04x <- %02x  pc=%04x bank=%d\n", a, d, cpu->ppc(), curBank());
			return;
		}
		if (phase == 1) { before[a]++; pcBefore[cpu->ppc() | (curBank() << 16)]++; }
		if (phase == 2) { auto k = cpu->ppc() | (curBank() << 16); if (!pcBefore.count(k)) { pcAfter[k]++; pcAddr[k] = a; pcData[k] = d; } }
		if (phase == 1) {} else if (phase == 2) { after[a]++; if (afterLog.size() < 3000) afterLog.push_back({a, d, cpu->ppc(), curBank()}); }
		ram[a] = d;
	}
	int phase = 0;
	std::map<uint32_t, int> pcBefore, pcAfter; std::map<uint32_t, uint16_t> pcAddr; std::map<uint32_t, uint8_t> pcData;
	std::map<uint16_t, int> before, after;
	struct W { uint16_t a; uint8_t d; uint16_t pc; int bank; };
	std::vector<W> afterLog;
	uint8_t keyRow = 0xff;
	// held keys: row (the value written to 0x0200) -> mask of port 6 bits pulled low
	std::map<int, uint8_t> held;
	struct KeyEv { long long from, to; int row; uint8_t mask; };
	std::vector<KeyEv> keyEvs;
	long long now = 0;
	uint8_t portRead(int port) override {
		if (port == 5) {
			uint8_t m = 0;
			auto it = held.find(keyRow); if (it != held.end()) m |= it->second;
			for (auto &k : keyEvs) if (now >= k.from && now < k.to && k.row == keyRow) m |= k.mask;
			return uint8_t(~m);
		}
		return 0xff;
	}
	void portWrite(int port, uint8_t data, uint8_t ddr) override {
		if (port == 1) { p2 = data; p2ddr = 0xff; }
	}
	std::map<uint16_t, long> pcHits;
	void trace(uint16_t pc) override { if (pc >= 0xe600 && pc < 0xec00) pcHits[pc]++; }
	void printLcd() {
		std::string l1(lcd, lcd + 24), l2(lcd + 0x40, lcd + 0x40 + 24);
		printf("LCD |%s|\n    |%s|\n", l1.c_str(), l2.c_str());
	}
};

int main(int argc, char **argv) {
	const char *path = argc > 1 ? argv[1] : "../../private/../../private/roms/ry30/yamaha_ry30_prog.bin";
	long long cycles = argc > 2 ? atoll(argv[2]) : 2000000;
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); return 1; }
	Board b; b.rom.resize(0x20000);
	fread(b.rom.data(), 1, 0x20000, f); fclose(f);
	hd6303y::Cpu cpu(b); b.cpu = &cpu;
	cpu.reset();
	cpu.setTrace(true);
	long long done = 0; int lastLcd = 0;
	// MIDI: argv[3...] = "CYCLE:HEX HEX ..." events
	struct Ev { long long at; std::vector<uint8_t> bytes; };
	std::vector<Ev> evs;
	for (int i = 3; i < argc; i++) {
		Ev e; char *p = argv[i]; e.at = strtoll(p, &p, 10);
		if (*p == ':') p++;
		while (*p) { e.bytes.push_back(uint8_t(strtol(p, &p, 16))); while (*p == ' ') p++; }
		evs.push_back(e);
	}
	size_t ei = 0;
	// KEYS="row:bit,row:bit" held from power-on; KEYAT="cycle:row:bit:durCycles,..."
	if (const char *k = getenv("KEYS")) { char *p = (char *)k; while (*p) { int r = strtol(p, &p, 16); p++; int bit = strtol(p, &p, 10); b.held[r] |= uint8_t(1 << bit); if (*p == ',') p++; } }
	if (const char *k = getenv("KEYAT")) { char *p = (char *)k; while (*p) { Board::KeyEv e; e.from = strtoll(p, &p, 10); p++; e.row = strtol(p, &p, 16); p++; e.mask = uint8_t(1 << strtol(p, &p, 10)); p++; e.to = e.from + strtoll(p, &p, 10); b.keyEvs.push_back(e); if (*p == ',') p++; } }
	long long releaseHeldAt = getenv("HELDFOR") ? atoll(getenv("HELDFOR")) : -1;
	b.logIo = getenv("LOGALL") != nullptr;
	while (done < cycles) {
		done += cpu.run(1000);
		b.now = done;
		if (releaseHeldAt >= 0 && done >= releaseHeldAt) b.held.clear();
		if (!evs.empty()) {
			if (done >= evs[0].at - 2000000 && done < evs[0].at) b.phase = 1;
			else if (done >= evs[0].at && done < evs[0].at + 2000000) b.phase = 2;
			else b.phase = 0;
		}
		while (ei < evs.size() && done >= evs[ei].at) {
			printf("--- MIDI at %lld:", done); for (auto x : evs[ei].bytes) { printf(" %02x", x); cpu.pushSerialRx(x); } printf("\n");
			b.logIo = true; ei++;
		}
		if (cpu.trapCount()) { printf("TRAP at %04x\n", cpu.pc()); break; }
	}
	printf("ran %lld cycles, pc=%04x bank=%d\n", done, cpu.pc(), b.curBank());
	b.printLcd();
	if (getenv("DUMP")) { unsigned lo = strtoul(getenv("DUMP"), nullptr, 16); printf("RAMDUMP %04x:", lo); for (unsigned i = 0; i < 32; i++) printf(" %02x", b.ram[lo + i]); printf("\n"); }
	printf("write sites active only after the note:\n");
	for (auto &[k, n] : b.pcAfter) printf("  bank%d %04x x%d last %04x<-%02x\n", k >> 16, k & 0xffff, n, b.pcAddr[k], b.pcData[k]);
	printf("written only after the note:\n");
	for (auto &[a, n] : b.after) if (!b.before.count(a) && (a < 0x0300 || a > 0x03ff)) printf(" %04x:%d", a, n);
	printf("\n");
	FILE *lf = fopen("/private/tmp/claude-501/-Users-chrisw-src-lemus/8a121814-811b-4ac3-97af-2cc9ce3ddf2f/scratchpad/after.log", "w");
	for (auto &w : b.afterLog) if (!b.before.count(w.a) && (w.a < 0x0300 || w.a > 0x03ff)) fprintf(lf, "%04x <- %02x pc=%04x bank=%d\n", w.a, w.d, w.pc, w.bank);
	fclose(lf);
	printf("TRCSR=%02x RMCR=%02x TCSR3=%02x TCONR=%02x RAMCR=%02x P5DDR? P6CSR=%02x\n", cpu.peek(0x11), cpu.peek(0x10), cpu.peek(0x1b), cpu.peek(0x1c), cpu.peek(0x14), cpu.peek(0x21));
	for (uint16_t v : {0xe7e7, 0xe803, 0xe7fc, 0xe690, 0xe74a, 0xe9e7, 0xe6d0}) printf("hits %04x: %ld\n", v, b.pcHits[v]);
	printf("writes:"); for (auto &[a, n] : b.wcount) printf(" %04x:%d", a, n); printf("\n");
	printf("reads:"); for (auto &[a, n] : b.rcount) printf(" %04x:%d", a, n); printf("\n");
}
