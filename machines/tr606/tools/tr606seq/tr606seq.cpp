// tr606seq: drives the TR-606 CPU board (the real firmware) from a script and logs what the
// voice board would receive: each trigger pulse with the instrument data held on the ports.
// Used to map the I/O and check the sequencer against the owner's manual (docs/firmware.md).
//
//   tr606seq ROM SCRIPT|- [--ram FILE|--factory] [--save-ram FILE] [--rate HZ]
//   (--factory: the RAM as a new instance holds it, the factory rhythms)
//
// Script commands (one per line; '#' starts a comment):
//   mode pp|pw|tp|tw        MODE (pattern play, pattern write, track play, track write)
//   inst N                  INSTRUMENT, 1-8 or AC BD SD LT HT CY OH CH
//   scale N                 PRE SCALE, 1-4
//   press KEY [ms]          press and release (default 120 ms down, 120 ms up); KEY = 1-16, CLEAR,
//                           BAR, GROUP, TAP (the TAP status), RUN (toggles the run status)
//   hold KEY / release KEY
//   wait MS
//   bpm N [ppqn]            the tempo clock on the CLOCK status (default 12 clocks a quarter note)
//   clock off               stop the clock
//   status run|tap|pa2|clock on|off   force a status level
//   leds                    print the lit step LEDs
//   ledscan MS              watch the LEDs for MS ms: each lit one's share of the time (steady,
//                           flashing), and the PATTERN GROUP LEDs
//   ram                     print the RAM's non-zero nibbles
//   cpuram                  print the CPU's own RAM
//   ports                   print the output ports
//   pitrace on|off          log every change of port I
//   eftrace on|off          log every change of ports E and F (the instrument lines)
//   quiet on|off            suppress the trigger log
#include "tr606/core/machine.h"

#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using tr606::Machine;

namespace {
const char *kBitNames[] = {"BD", "SD", "LT", "HT", "CY", "OH", "CH", "AC"};
const char *kInstNames[] = {"AC", "BD", "SD", "LT", "HT", "CY", "OH", "CH"};

std::string dataText(uint16_t d)
{
	std::string s;
	for (int b = 0; b < 8; ++b)
		if (d & (1u << b)) {
			if (!s.empty())
				s += ' ';
			s += kBitNames[b];
		}
	return s.empty() ? "-" : s;
}

std::string upper(std::string s)
{
	for (auto &c : s)
		c = char(std::toupper(static_cast<unsigned char>(c)));
	return s;
}

struct Sim {
	Machine m;
	double rate = 48000;
	double t = 0;
	double bpm = 120, ppqn = 12;
	bool clockOn = false;
	double clockPhase = 0;
	bool run = false;
	bool quiet = false, piTrace = false, efTrace = false;
	uint8_t lastE = 0, lastF = 0;
	unsigned lastPulses = 0;
	uint8_t lastI = 0;
	double lastStep = -1;

	void advance(double ms)
	{
		const long n = long(std::llround(ms * 1e-3 * rate));
		for (long i = 0; i < n; ++i) {
			if (clockOn) {
				clockPhase += bpm / 60.0 * ppqn / rate;
				clockPhase -= std::floor(clockPhase);
				m.setStatus(Machine::Status::Clock, clockPhase < 0.5);
			}
			m.setStatus(Machine::Status::Run, run);
			m.tick(rate);
			t += 1.0 / rate;
			const uint8_t pi = m.port(8);
			if (piTrace && pi != lastI)
				std::printf("%9.3f  PI %x -> %x   PE %x PF %x PD %x\n", t * 1e3, lastI, pi, m.port(4), m.port(5), m.port(3));
			lastI = pi;
			if (efTrace && (m.port(4) != lastE || m.port(5) != lastF))
				std::printf("%9.3f  PE %x PF %x  PI %x\n", t * 1e3, m.port(4), m.port(5), pi);
			lastE = m.port(4);
			lastF = m.port(5);
			if (m.stepPulses() != lastPulses) {
				lastPulses = m.stepPulses();
				if (!quiet) {
					std::printf("%9.3f  trig %-22s", t * 1e3, dataText(m.instrumentData()).c_str());
					if (lastStep >= 0)
						std::printf("  +%.1f ms", (t - lastStep) * 1e3);
					std::printf("\n");
				}
				lastStep = t;
			}
		}
	}

	bool setKey(const std::string &k, bool down)
	{
		const std::string K = upper(k);
		if (K == "CLEAR")
			m.setKey(Machine::Key::Clear, down);
		else if (K == "BAR")
			m.setKey(Machine::Key::Bar, down);
		else if (K == "GROUP")
			m.setKey(Machine::Key::Group, down);
		else if (K == "TAP")
			m.setStatus(Machine::Status::Tap, down);
		else if (K == "RUN") {
			if (down)
				run = !run;
		} else {
			const int n = std::atoi(k.c_str());
			if (n < 1 || n > 16)
				return false;
			m.setStepKey(n - 1, down);
		}
		return true;
	}

	// Samples the multiplexed LEDs every millisecond for `ms`: a steady LED is lit about 100 % of the
	// time, a flashing one about half.
	void ledscan(double ms)
	{
		std::array<int, 16> on{};
		int g1 = 0, g2 = 0, n = 0;
		for (double done = 0; done < ms; done += 1, ++n) {
			advance(1);
			for (int i = 0; i < 16; ++i)
				on[size_t(i)] += m.stepLed(i) > 0.3f;
			g1 += m.groupLed(0) > 0.5f;
			g2 += m.groupLed(1) > 0.5f;
		}
		std::printf("%9.3f  ledscan:", t * 1e3);
		for (int i = 0; i < 16; ++i)
			if (on[size_t(i)] > 0)
				std::printf(" %d:%d%%", i + 1, 100 * on[size_t(i)] / std::max(1, n));
		std::printf("   group I %d%% II %d%%\n", 100 * g1 / std::max(1, n), 100 * g2 / std::max(1, n));
	}

	void leds()
	{
		std::printf("%9.3f  leds:", t * 1e3);
		for (int i = 0; i < 16; ++i)
			if (m.stepLed(i) > 0.5f)
				std::printf(" %d", i + 1);
		std::printf("   (now %04x, PG %x PH %x)\n", m.stepLedsNow(), m.port(6), m.port(7));
	}
};
} // namespace

int main(int argc, char **argv)
{
	if (argc < 3) {
		std::fprintf(stderr, "usage: tr606seq ROM SCRIPT|- [--ram FILE|--factory] [--save-ram FILE] [--rate HZ]\n");
		return 2;
	}
	Sim s;
	std::string ramIn, ramOut;
	bool factory = false;
	for (int i = 3; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--ram" && i + 1 < argc)
			ramIn = argv[++i];
		else if (a == "--factory")
			factory = true;
		else if (a == "--save-ram" && i + 1 < argc)
			ramOut = argv[++i];
		else if (a == "--rate" && i + 1 < argc)
			s.rate = std::atof(argv[++i]);
	}
	std::ifstream rf(argv[1], std::ios::binary);
	std::vector<uint8_t> rom((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
	if (!s.m.setRom(rom.data(), rom.size())) {
		std::fprintf(stderr, "bad ROM %s (%zu bytes)\n", argv[1], rom.size());
		return 1;
	}
	if (factory)
		s.m.writeFactoryRhythms();
	if (!ramIn.empty()) {
		std::ifstream f(ramIn, std::ios::binary);
		std::vector<uint8_t> r((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
		s.m.setRam(r.data(), r.size());
	}
	s.m.powerOn();
	std::ifstream sf;
	std::istream *in = &std::cin;
	if (std::string(argv[2]) != "-") {
		sf.open(argv[2]);
		in = &sf;
	}
	std::string line;
	while (std::getline(*in, line)) {
		const auto hash = line.find('#');
		if (hash != std::string::npos)
			line.resize(hash);
		std::istringstream ls(line);
		std::string cmd;
		if (!(ls >> cmd))
			continue;
		if (cmd == "mode") {
			std::string m;
			ls >> m;
			const char *names[] = {"pp", "pw", "tp", "tw"};
			for (int k = 0; k < 4; ++k)
				if (m == names[k])
					s.m.setMode(Machine::Mode(k));
		} else if (cmd == "inst") {
			std::string v;
			ls >> v;
			int k = std::atoi(v.c_str()) - 1;
			for (int j = 0; j < 8; ++j)
				if (upper(v) == kInstNames[j])
					k = j;
			s.m.setInstrument(k);
		} else if (cmd == "scale") {
			int n = 1;
			ls >> n;
			s.m.setPrescale(n - 1);
		} else if (cmd == "press") {
			std::string k;
			double ms = 120;
			ls >> k >> ms;
			if (!s.setKey(k, true))
				std::fprintf(stderr, "unknown key %s\n", k.c_str());
			s.advance(ms);
			s.setKey(k, false);
			s.advance(ms);
		} else if (cmd == "hold" || cmd == "release") {
			std::string k;
			ls >> k;
			s.setKey(k, cmd == "hold");
		} else if (cmd == "wait") {
			double ms = 0;
			ls >> ms;
			s.advance(ms);
		} else if (cmd == "bpm") {
			ls >> s.bpm;
			double p = 0;
			if (ls >> p)
				s.ppqn = p;
			s.clockOn = true;
		} else if (cmd == "clock") {
			s.clockOn = false;
		} else if (cmd == "status") {
			std::string name, onoff;
			ls >> name >> onoff;
			const bool on = onoff == "on";
			if (name == "run")
				s.run = on;
			else if (name == "tap")
				s.m.setStatus(Machine::Status::Tap, on);
			else if (name == "clock")
				s.m.setStatus(Machine::Status::Clock, on);
			else if (name == "pa2")
				s.m.setStatus(Machine::Status::Pa2, on);
		} else if (cmd == "leds") {
			s.leds();
		} else if (cmd == "ledscan") {
			double ms = 500;
			ls >> ms;
			s.ledscan(ms);
		} else if (cmd == "ram") {
			const auto &r = s.m.ram();
			std::printf("%9.3f  ram:", s.t * 1e3);
			for (size_t i = 0; i < r.size(); ++i)
				if (r[i])
					std::printf(" %zu.%03zx=%x", i >> 10, i & 0x3ff, r[i]);
			std::printf("\n");
		} else if (cmd == "cpuram") {
			const uint8_t *r = s.m.cpu().ram();
			std::printf("%9.3f  cpuram:", s.t * 1e3);
			for (int i = 0; i < 128; ++i)
				std::printf("%s%x", i % 16 == 0 ? " " : "", r[i] & 0xf);
			std::printf("\n");
		} else if (cmd == "ports") {
			std::printf("%9.3f  ports: C %x D %x E %x F %x G %x H %x I %x  pc %03x\n", s.t * 1e3, s.m.port(2), s.m.port(3),
			            s.m.port(4), s.m.port(5), s.m.port(6), s.m.port(7), s.m.port(8), s.m.cpu().pc());
		} else if (cmd == "pitrace") {
			std::string v;
			ls >> v;
			s.piTrace = v == "on";
		} else if (cmd == "eftrace") {
			std::string v;
			ls >> v;
			s.efTrace = v == "on";
		} else if (cmd == "quiet") {
			std::string v;
			ls >> v;
			s.quiet = v == "on";
		} else {
			std::fprintf(stderr, "unknown command: %s\n", cmd.c_str());
		}
	}
	if (!ramOut.empty()) {
		std::ofstream f(ramOut, std::ios::binary);
		f.write(reinterpret_cast<const char *>(s.m.ram().data()), std::streamsize(s.m.ram().size()));
	}
	return 0;
}
