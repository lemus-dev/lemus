// The firmware against what TM100A and the owner's manual say the unit does (docs/firmware.md):
// the board's ports driven by a script, the DAC, GATE and TRIG read back. A square on T1 stands in
// for the LFO, reset on GATE's rising edge as S125B/S127B do in SEQ and ARP.
//   proonefwcheck
#include "proone/core/board.h"
#include "proone/core/firmware.h"

#include <cstdio>
#include <vector>

namespace {

using namespace proone;

int g_failures = 0;
void check(bool ok, const char *what)
{
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++g_failures;
}

int code(int key) { return key + 13; } // the DAC's code for a key (C0 = 13)
constexpr int C1 = 12, E1 = 16, G1 = 19, C2 = 24, D1 = 14;

struct Rig {
	Board b;
	Firmware f;
	double t = 0, dt = 1.0 / 48000;
	double clockHz = 0, phase = 0;
	bool lfoReset = false; // SEQ or ARP: GATE resets the LFO
	bool lastTrig = false, lastGate = false;
	struct Note {
		double t;
		int dac;
	};
	std::vector<Note> trigs; // the DAC at each TRIG
	std::vector<double> gateOn, gateOff;

	Rig() { f.powerOn(b); }
	void run(double seconds)
	{
		const int n = int(seconds / dt + 0.5);
		for (int i = 0; i < n; ++i) {
			if (clockHz > 0) {
				phase += clockHz * dt;
				phase -= int(phase);
				b.setT1(phase < 0.5);
			}
			f.tick(b, dt);
			if (b.trig() && !lastTrig)
				trigs.push_back({t, b.dac()});
			lastTrig = b.trig();
			if (b.gate() != lastGate) {
				(b.gate() ? gateOn : gateOff).push_back(t);
				if (b.gate() && lfoReset) {
					phase = 0;
					b.setT1(true);
				}
			}
			lastGate = b.gate();
			t += dt;
		}
	}
	void key(int k, bool down, double settle = 0.03)
	{
		b.setKey(k, down);
		run(settle);
	}
	void sw(uint8_t bits, double settle = 0.03)
	{
		b.setSwitches(bits);
		lfoReset = (bits & (Board::kSeq1 | Board::kSeq2 | Board::kArpUp | Board::kArpUpDown)) != 0;
		run(settle);
	}
	std::vector<int> dacs(size_t from = 0) const
	{
		std::vector<int> v;
		for (size_t i = from; i < trigs.size(); ++i)
			v.push_back(trigs[i].dac);
		return v;
	}
};

void normal()
{
	std::printf("\nNORMAL: low-note priority, single trigger (TM100A 2-11)\n");
	Rig r;
	r.key(E1, true);
	check(r.b.gate() && r.b.dac() == code(E1) && r.trigs.size() == 1, "a key: its note on the DAC, GATE and one TRIG");
	const double latency = r.gateOn.front();
	check(latency > 0.0 && latency <= 0.0101, "within a scan pass (10 ms) of the key going down");
	r.key(G1, true);
	check(r.b.dac() == code(E1) && r.trigs.size() == 1, "a higher key held as well: the low note stays, no new TRIG");
	r.key(C1, true);
	check(r.b.dac() == code(C1) && r.trigs.size() == 1, "a lower key: the DAC moves to it without a TRIG (legato)");
	r.key(C1, false);
	check(r.b.dac() == code(E1) && r.b.gate() && r.trigs.size() == 1, "letting it go: back to the lowest still held, GATE stays");
	r.key(E1, false);
	r.key(G1, false);
	check(!r.b.gate(), "all keys up: GATE off");
	r.key(G1, true);
	check(r.trigs.size() == 2 && r.b.dac() == code(G1), "the next key after all were up triggers again");
	const int writes = r.b.dacWrites();
	r.key(G1, false);
	r.key(G1, true);
	check(r.b.dacWrites() == writes && r.trigs.size() == 3, "the same note again: TRIG, but the DAC isn't rewritten (TM100A 2-12)");
}

void retrig()
{
	std::printf("\nRETRIG: last-note priority, every key triggers\n");
	Rig r;
	r.sw(Board::kRetrig);
	r.key(E1, true);
	r.key(C1, true);
	check(r.b.dac() == code(C1) && r.trigs.size() == 2, "a second key: its note and a TRIG");
	r.key(G1, true);
	check(r.b.dac() == code(G1) && r.trigs.size() == 3, "a higher one too: the last key wins");
	r.key(G1, false);
	check(r.b.dac() == code(C1) && r.trigs.size() == 3 && r.b.gate(), "letting it go: the newest key still held, no TRIG");
}

void arpeggiator()
{
	std::printf("\nArpeggiator (owner's manual 2-9)\n");
	Rig r;
	r.clockHz = 5;
	r.sw(Board::kArpUp);
	r.b.setKey(C1, true);
	r.b.setKey(E1, true);
	r.b.setKey(G1, true);
	r.run(1.25);
	auto v = r.dacs();
	check(v.size() >= 6 && v[0] == code(C1) && v[1] == code(E1) && v[2] == code(G1) && v[3] == code(C1) && v[4] == code(E1),
	      "UP: C E G C E ..., one note a clock, starting at once");
	check(r.trigs.size() >= 2 && std::abs(r.trigs[1].t - r.trigs[0].t - 0.2) < 0.003, "a step each LFO period (the LFO reset by the first GATE)");
	check(!r.gateOff.empty() && std::abs(r.gateOff[0] - r.gateOn[0] - 0.1) < 0.003, "GATE follows the clock's square: off at its falling edge");
	r.b.setKey(C1, false);
	r.b.setKey(E1, false);
	r.b.setKey(G1, false);
	r.run(0.3);
	check(!r.b.gate(), "keys up: it stops");

	Rig u;
	u.clockHz = 5;
	u.sw(Board::kArpUpDown);
	u.b.setKey(C1, true);
	u.b.setKey(E1, true);
	u.b.setKey(G1, true);
	u.run(1.65);
	v = u.dacs();
	check(v.size() >= 7 && v[0] == code(C1) && v[1] == code(E1) && v[2] == code(G1) && v[3] == code(E1) && v[4] == code(C1) &&
	          v[5] == code(E1),
	      "UP/DOWN: C E G E C E ... (the ends not repeated)");

	Rig l;
	l.clockHz = 5;
	l.sw(Board::kArpUp);
	l.b.setKey(C1, true);
	l.b.setKey(G1, true);
	l.run(0.1);
	l.sw(Board::kArpUp | Board::kRecord);
	l.b.setKey(C1, false);
	l.b.setKey(G1, false);
	const size_t at = l.trigs.size();
	l.run(1.0);
	check(l.f.latched() && l.trigs.size() >= at + 4, "RECORD while holding keys latches it: it goes on with hands off");
	l.b.setKey(E1, true);
	l.run(0.8);
	v = l.dacs(at);
	bool sawE = false;
	for (int d : v)
		sawE = sawE || d == code(E1);
	check(sawE, "a key held while latched joins in");
	l.sw(Board::kArpUp);
	l.b.setKey(E1, false);
	l.run(0.5);
	check(!l.f.latched() && !l.b.gate(), "PLAY lets go of the latch");
}

void sequencer()
{
	std::printf("\nSequencer (owner's manual 2-10)\n");
	Rig r;
	r.clockHz = 10;
	check(r.f.sequence(0).size() == 20 && r.f.sequence(1).size() == 20, "at power-on SEQ 1 and SEQ 2 hold 20-note scales");
	r.sw(Board::kSeq1);
	r.run(2.05);
	auto v = r.dacs();
	check(v.size() >= 20 && v[0] == code(5) && v[1] == code(6) && v[19] == code(24), "SEQ 1 plays its ascending scale, F0 to C2, a note a clock");
	check(v.size() >= 21 && v[20] == code(5), "and loops");
	r.sw(0);
	r.trigs.clear();
	r.sw(Board::kSeq2);
	r.run(0.35);
	v = r.dacs();
	check(v.size() >= 3 && v[0] == code(24) && v[1] == code(23), "SEQ 2 its descending one, from C2 (as a unit plays it)");
	r.key(E1, true);
	r.key(E1, false);
	const size_t at = r.trigs.size();
	r.run(2.1);
	v = r.dacs(at);
	bool top = false, low = false;
	for (int d : v) {
		top = top || d == code(24) + 4;
		low = low || d == code(5) + 4;
	}
	check(r.f.transpose() == 4 && top && low, "E1 while it plays transposes it up a major third (from C1)");

	// recording: RECORD, then the bank; notes; a rest by flicking RECORD-PLAY-RECORD; bank OFF, PLAY
	Rig w;
	w.clockHz = 10;
	w.sw(Board::kRecord);
	w.sw(Board::kRecord | Board::kSeq1);
	w.key(C1, true);
	w.key(C1, false);
	w.key(E1, true);
	w.key(E1, false);
	w.sw(Board::kSeq1, 0.02);
	w.sw(Board::kSeq1 | Board::kRecord);
	w.key(G1, true);
	w.key(G1, false);
	w.sw(Board::kRecord);
	w.sw(0);
	check(w.f.sequence(0) == std::vector<uint8_t>({C1, E1, Firmware::kRest, G1}), "C1 E1 rest G1 recorded into SEQ 1");
	check(w.f.sequence(1).size() == 20, "SEQ 2 untouched while there's room");
	w.trigs.clear();
	w.sw(Board::kSeq1);
	w.run(0.85);
	v = w.dacs();
	check(v.size() >= 6 && v[0] == code(C1) && v[1] == code(E1) && v[2] == code(G1) && v[3] == code(C1), "it plays back, the rest silent");
	check(w.trigs.size() >= 3 && std::abs(w.trigs[2].t - w.trigs[1].t - 0.2) < 0.003, "the rest takes a step");

	// the 40 places are shared; the 41st entry clears the bank to one note
	Rig s;
	s.sw(Board::kRecord);
	s.sw(Board::kRecord | Board::kSeq1);
	for (int i = 0; i < 30; ++i) {
		s.key(D1, true, 0.025);
		s.key(D1, false, 0.025);
	}
	check(s.f.sequence(0).size() == 30 && s.f.sequence(1).size() == 10, "30 notes into SEQ 1 leave SEQ 2 ten");
	for (int i = 0; i < 11; ++i) {
		s.key(C2, true, 0.025);
		s.key(C2, false, 0.025);
	}
	check(s.f.sequence(0).size() == 1 && s.f.sequence(0)[0] == C2 && s.f.sequence(1).empty(), "the 41st entry clears the bank to one note");
}

} // namespace

int main()
{
	normal();
	retrig();
	arpeggiator();
	sequencer();
	std::printf("\n%s\n", g_failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return g_failures == 0 ? 0 : 1;
}
