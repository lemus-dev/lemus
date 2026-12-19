// Bring-up runner: powers the board on from a ROM folder, runs it, and prints the LCD, the PELs'
// state and the I/O the model doesn't know yet.
//   h3000boot ROMDIR [seconds] [key script...]
// Key script items: "s<sec>:<column>.<row>[/<hold sec>]" presses a key at that time (for 100 ms
// unless a hold is given), "k<sec>:<steps>" turns the knob.
#include "../core/board.h"
#include "../core/dacout.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <algorithm>
#include <string>
#include <vector>

using namespace h3000;

static std::vector<uint8_t> load(const std::filesystem::path &p)
{
	std::ifstream f(p, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

static std::filesystem::path find(const std::filesystem::path &dir, const std::string &part)
{
	for (auto &e : std::filesystem::directory_iterator(dir))
		if (e.path().filename().string().find(part) != std::string::npos)
			return e.path();
	return {};
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: h3000boot ROMDIR [seconds]\n");
		return 2;
	}
	const std::filesystem::path dir = argv[1];
	const double seconds = argc > 2 ? std::atof(argv[2]) : 3.0;
	Board::Roms roms;
	roms.os = load(find(dir, "SEROM1"));
	roms.app[0] = load(find(dir, "SEROM2"));
	roms.app[1] = load(find(dir, "SEROM3"));
	if (auto sv = find(dir, "S-V ROM"); !sv.empty())
		roms.app[2] = load(sv);
	if (!Board::checkOs(roms.os)) {
		std::fprintf(stderr, "not an H3000 OS EPROM\n");
		return 1;
	}
	struct Event { double t; int kind, a, b; double hold = 0.1; bool done = false, released = false; };
	std::vector<Event> events;
	for (int i = 3; i < argc; ++i) {
		std::string s = argv[i];
		const auto colon = s.find(':');
		const double t = std::atof(s.substr(1, colon - 1).c_str());
		const std::string arg = s.substr(colon + 1);
		if (s[0] == 's') {
			Event e{t, 0, std::atoi(arg.c_str()), std::atoi(arg.substr(arg.find('.') + 1).c_str())};
			if (const auto slash = arg.find('/'); slash != std::string::npos)
				e.hold = std::atof(arg.substr(slash + 1).c_str());
			events.push_back(e);
		}
		else
			events.push_back({t, 1, std::atoi(arg.c_str()), 0});
	}

	Board b(roms);
	b.trace = true;
	// H3000_BREAK="84C8,8519": print the first time the brain reaches each address, and the count.
	struct Trace { std::map<uint16_t, uint64_t> hits; Board *b; } trace;
	trace.b = &b;
	if (const char *br = std::getenv("H3000_BREAK")) {
		for (const char *p = br; *p;) {
			trace.hits[uint16_t(std::strtol(p, nullptr, 16))] = 0;
			p = std::strchr(p, ',');
			if (!p)
				break;
			++p;
		}
		b.brain().setTrace(
		    [](void *ctx, uint16_t pc) {
			    auto &t = *static_cast<Trace *>(ctx);
			    auto it = t.hits.find(pc);
			    if (it == t.hits.end())
				    return;
			    if (it->second++ == 0)
				    std::printf("%9.4f s  pc %04X  x %04X y %04X d %04X\n", double(t.b->samples()) / kSampleRate, pc,
				                t.b->brain().x(), t.b->brain().y(), t.b->brain().d());
		    },
		    &trace);
	}
	if (const char *kr = std::getenv("H3000_KNOBREST"))
		b.setKnobPhase(std::atoi(kr));
	// H3000_PCLOG=path: every brain instruction's address, 16 bits each, to that file (with H3000_BREAK unset)
	static std::FILE *pcLog = nullptr;
	if (const char *pl = std::getenv("H3000_PCLOG"); pl && !std::getenv("H3000_BREAK")) {
		pcLog = std::fopen(pl, "wb");
		b.brain().setTrace([](void *, uint16_t pc) { std::fwrite(&pc, 2, 1, pcLog); }, nullptr);
	}
	b.powerOn();
	const long n = long(seconds * kSampleRate);
	// H3000_SINE="freq,dBFS,start sec": the input (both channels). H3000_WAV=path: the DAC outputs as
	// held between their clocks, at 4x 44.1 kHz, from the sine's start.
	double sineF = 0, sineA = 0, sineT = 0;
	if (const char *sv = std::getenv("H3000_SINE")) {
		sineF = std::atof(sv);
		const char *c1 = std::strchr(sv, ',');
		sineA = std::pow(10.0, std::atof(c1 + 1) / 20.0) * 32767.0;
		sineT = std::atof(std::strchr(c1 + 1, ',') + 1);
	}
	const char *wavPath = std::getenv("H3000_WAV");
	std::vector<float> wav;
	DacOut dac;
	std::string last[2];
	std::map<uint16_t, long> pcs;
	for (long i = 0; i < n; ++i) {
		if (i > n / 2)
			++pcs[b.brain().pc()];
		const double t = double(i) / kSampleRate;
		for (auto &e : events) {
			if (!e.done && t >= e.t) {
				e.done = true;
				if (e.kind == 0)
					b.setKey(e.a, e.b, true);
				else
					b.turnKnob(e.a);
			}
			if (e.kind == 0 && e.done && !e.released && t >= e.t + e.hold) {
				e.released = true;
				b.setKey(e.a, e.b, false);
			}
		}
		int16_t in = 0;
		if (sineF > 0 && t >= sineT)
			in = int16_t(std::lround(sineA * std::sin(2 * M_PI * sineF * (t - sineT))));
		b.runSample(in, in);
		if (const char *sa = std::getenv("H3000_SRAMAT"); sa && i == long(std::atof(sa) * kSampleRate)) {
			std::ofstream f(std::strchr(sa, ',') + 1, std::ios::binary);
			f.write(reinterpret_cast<const char *>(b.sram().data()), std::streamsize(b.sram().size()));
		}
		if (std::getenv("H3000_MAIL") && i % 4410 == 0)
			std::printf("%7.3f mail %04X %04X %04X  pel3 dmem:", t, b.mail(1), b.mail(2), b.mail(3)),
			    [&] { for (int k = 0; k < 16; ++k) std::printf(" %04X", b.pel(2).data(k)); std::printf("\n"); }();
		if (wavPath) {
			for (const auto &e : b.dacEvents())
				dac.step(e.channel, e.clk1, e.value / 32768.0f);
			float l[DacOut::kOversample], r[DacOut::kOversample];
			dac.render(l, r);
			if (t >= sineT)
				for (int q = 0; q < DacOut::kOversample; ++q) {
					wav.push_back(l[q]);
					wav.push_back(r[q]);
				}
		}
		if (i % 441 == 0) {
			const std::string l0 = b.lcd().text(0), l1 = b.lcd().text(1);
			if (l0 != last[0] || l1 != last[1]) {
				std::printf("%7.3f s |%s|\n          |%s|\n", t, l0.c_str(), l1.c_str());
				last[0] = l0;
				last[1] = l1;
			}
		}
	}
	if (pcLog)
		std::fclose(pcLog);
	std::printf("brain pc %04X page %02X relay %d fsel %d fsyn %03X %03X\n", b.brain().pc(), b.page(), b.relay(),
	            b.freqSelect(), b.fsyn(0), b.fsyn(1));
	std::printf("faders:");
	for (int f = 0; f < 32; ++f)
		if (b.fader(f))
			std::printf(" %02X=%d", f, b.fader(f));
	std::printf("\n");
	for (int p = 0; p < 3; ++p)
		std::printf("PEL %d pc %03X acc %08X\n", p + 1, b.pel(p).pc(), b.pel(p).acc());
	std::vector<std::pair<long, uint16_t>> top;
	for (auto &[pc, c] : pcs)
		top.push_back({c, pc});
	std::sort(top.rbegin(), top.rend());
	std::printf("brain pcs (second half):");
	for (size_t k = 0; k < std::min<size_t>(16, top.size()); ++k)
		std::printf(" %04X:%ld", top[k].second, top[k].first);
	std::printf("\n");
	if (const char *dump = std::getenv("H3000_DUMP")) {
		// "6100,40" : brain addresses (SRAM) to print
		const long a = std::strtol(dump, nullptr, 16), len = std::strtol(std::strchr(dump, ',') + 1, nullptr, 16);
		for (long k = 0; k < len; ++k)
			std::printf("%s%02X", k % 16 ? " " : (k ? "\n" : ""), b.sram()[size_t((a + k) & 0x1fff)]);
		std::printf("\n");
	}
	if (wavPath) {
		std::ofstream f(wavPath, std::ios::binary);
		auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
		auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
		const uint32_t bytes = uint32_t(wav.size() * 4);
		f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16); u16(3); u16(2);
		u32(176400); u32(176400 * 8); u16(8); u16(32); f.write("data", 4); u32(bytes);
		f.write(reinterpret_cast<const char *>(wav.data()), std::streamsize(bytes));
	}
	for (int w = 0; w < 4; ++w) {
		std::printf("%s", w < 3 ? "PEL" : "brn");
		for (int rw = 0; rw < 2; ++rw) {
			std::printf(rw ? "  out" : "  in");
			for (int p = 0; p < 8; ++p)
				std::printf(" %llu", (unsigned long long)b.portCounts[size_t(w)][size_t(rw)][size_t(p)]);
		}
		std::printf("  last out");
		for (int p = 0; p < 8; ++p)
			std::printf(" %04X", b.lastWrite[size_t(w)][size_t(p)]);
		std::printf("\n");
	}
	if (const char *pd = std::getenv("H3000_PELDUMP")) // prefix: <prefix>1.bin .. 3.bin, the program words
		for (int p = 0; p < 3; ++p) {
			std::ofstream f(std::string(pd) + char('1' + p) + ".bin", std::ios::binary);
			f.write(reinterpret_cast<const char *>(b.pel(p).program()), Tms32010::kProgramWords * 2);
		}
	if (std::getenv("H3000_ACCESS")) {
		static const char *names[2][8] = {{"STATUS", "MAIL1", "MAIL2", "MAIL3", "RDDELAY", "BRADDR", "BRDATA", "ADC"},
		                                  {"EXT", "MAIL1", "MAIL2", "MAIL3", "WRDELAY", "LDAC", "RDAC", "DLYADDR"}};
		for (int w = 0; w < 4; ++w)
			for (int p = 0; p < 8; ++p)
				for (int rw = 0; rw < 2; ++rw) {
					std::string line;
					for (int t = 0; t < 104; ++t)
						if (b.accessAt[size_t(w)][size_t(p)][size_t(rw)][size_t(t)])
							line += " " + std::to_string(t);
					if (!line.empty())
						std::printf("%s %s %-7s:%s\n", w < 3 ? ("PEL" + std::to_string(w + 1)).c_str() : "brain", rw ? "W" : "R", names[rw][p], line.c_str());
				}
	}
	for (auto &[pc, c] : trace.hits)
		std::printf("break %04X x%llu\n", pc, (unsigned long long)c);
	auto un = b.unknownAccesses();
	std::sort(un.begin(), un.end(), [](auto &x, auto &y) { return x.write != y.write ? x.write < y.write : x.addr < y.addr; });
	for (size_t k = 0; k < un.size();) {
		size_t e = k;
		unsigned long long c = un[k].count;
		while (e + 1 < un.size() && un[e + 1].write == un[k].write && un[e + 1].addr == un[e].addr + 1)
			c += un[++e].count;
		std::printf("unknown %s %04X-%04X x%llu pc %04X\n", un[k].write ? "W" : "R", un[k].addr, un[e].addr, c, un[k].pc);
		k = e + 1;
	}
	return 0;
}
