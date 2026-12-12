// vortexfirmware: firmware v1.1 on the board against the owner's manual and the service manual's
// performance verification (docs/firmware.md): the power-up tests, the user diagnostics, the panel's
// functions. Each check prints ok or FAIL; the exit code counts the failures.
//
//   vortexfirmware ROM
#include "vortex/core/unit.h"
#include "vortex/tools/checks/panel.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

using vortex::Board;
using vortex::kSampleRate;
using vortex::checks::Panel;

int g_failures = 0;
void check(bool ok, const std::string &what)
{
	std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
	if (!ok) ++g_failures;
}

std::vector<uint8_t> g_rom;

struct Unit {
	std::unique_ptr<Board> board;
	std::unique_ptr<Panel> p;
	Unit() : board(std::make_unique<Board>(g_rom)), p(std::make_unique<Panel>(*board)) {}
	Board &b() { return *board; }
};

// Powered on holding REGISTER/PRESET and A/B, let go at "d", then REGISTER/PRESET: the test list.
void enterDiagnostics(Unit &u)
{
	u.b().setSwitch(Board::kPresetReg, true);
	u.b().setSwitch(Board::kAB, true);
	u.p->run(1.0);
	u.b().setSwitch(Board::kPresetReg, false);
	u.b().setSwitch(Board::kAB, false);
	u.p->run(0.2);
	u.p->press(Board::kPresetReg);
}

// Test n run from the list: the display a second (or `seconds`) after it starts.
std::string runTest(Unit &u, int n, double seconds = 1.5)
{
	u.p->turnTo(Board::kProgram, n);
	u.p->press(Board::kPresetReg, 0.15, 0.3);
	u.p->look(seconds);
	return u.p->digits();
}

std::string hex2(int v)
{
	char s[8];
	std::snprintf(s, sizeof s, "%02X", v);
	return s;
}

void powerUp()
{
	std::printf("\nPower-up tests\n");
	Unit u;
	u.p->look(0.4);
	std::printf("    0-0.4 s: |%s| %s\n", u.p->digits().c_str(), u.p->lamps().c_str());
	bool all = true;
	for (int d = 0; d < 2; ++d)
		for (int s = 0; s < 8; ++s)
			if (!(d == 0 && s == 7)) all = all && u.p->seg[d][s] > 0.5f;
	for (const auto l : {Board::kLampA, Board::kLampB, Board::kLampValue, Board::kLampRegister, Board::kLampPedal, Board::kLampLevel})
		all = all && u.p->lamp[l] > 0.5f;
	check(all, "the display test: every segment and LED lit (service manual 3-6)");
	double at = 0;
	for (int i = 0; i < 40 && u.p->digits() != "01"; ++i) {
		u.p->look(0.025);
		at = 0.4 + 0.025 * (i + 1);
	}
	std::printf("    |01| from %.3f s\n", at);
	check(u.p->digits() == "01" && u.p->lit(Board::kLampA) && !u.p->lit(Board::kLampB), "then preset 1, bank A, within a second");
}

void diagnostics()
{
	std::printf("\nUser diagnostics (service manual 3-3 to 3-12)\n");
	Unit u;
	u.b().setSwitch(Board::kPresetReg, true);
	u.b().setSwitch(Board::kAB, true);
	u.p->run(0.9);
	u.p->look(0.1);
	check(u.p->digits() == " d", "powered on holding REGISTER/PRESET and A/B: \"d\"");
	u.b().setSwitch(Board::kPresetReg, false);
	u.b().setSwitch(Board::kAB, false);
	u.p->run(0.2);
	u.p->press(Board::kPresetReg);
	u.p->look();
	check(u.p->digits() == "00", "REGISTER/PRESET: the knob's test number, 00");
	u.p->turnTo(Board::kProgram, 11);
	u.p->look();
	check(u.p->digits() == "0b", "the knob at 12 (Sweep): 0b");

	// Encoder test (0)
	u.p->turnTo(Board::kProgram, 0);
	u.p->turnTo(Board::kParameter, 0);
	u.b().setKnob(Board::kValue, 0);
	u.p->run(0.2);
	std::string shown = runTest(u, 0, 0.3);
	std::printf("    encoder test: |%s|\n", shown.c_str());
	check(shown == " 0", "test 0, the encoders: \"0\"");
	u.b().setKnob(Board::kProgram, 1);
	u.p->look(0.2);
	shown = u.p->digits();
	u.b().setKnob(Board::kParameter, 1);
	u.p->look(0.2);
	const std::string two = u.p->digits();
	u.b().setKnob(Board::kValue, 1);
	u.p->look(0.2);
	const std::string all = u.p->digits();
	std::printf("    PRESET a detent: |%s|, PARAMETER too: |%s|, VALUE too: |%s|\n", shown.c_str(), two.c_str(), all.c_str());
	check(all == " 1", "the three knobs a detent clockwise: \"1\", the dot out");
	bool walk = true;
	for (int k = 2; k < 16; ++k) {
		u.b().setKnob(Board::kProgram, k);
		u.b().setKnob(Board::kParameter, k);
		u.b().setKnob(Board::kValue, k);
		u.p->look(0.1);
		const char want = "0123456789AbCdEF"[k];
		walk = walk && u.p->digits() == std::string(" ") + want;
	}
	check(walk, "and on round together: the position in hex, 2 to F");
	u.b().setKnob(Board::kProgram, 1);
	u.p->look(0.1);
	check(u.p->digits().size() == 3, "a knob out of step: the dot lights");
	for (const auto k : {Board::kProgram, Board::kParameter, Board::kValue})
		u.b().setKnob(k, 0);
	u.p->run(0.1);
	u.p->press(Board::kPresetReg);

	// Button/footswitch test (1)
	shown = runTest(u, 1, 0.3);
	check(shown == " 0", "test 1, the switches: \"0\" with none pressed");
	const struct {
		Board::Switch s;
		const char *name;
		char want;
	} switches[] = {{Board::kPedalButton, "PEDAL/TAP", '1'}, {Board::kStore, "STORE", '2'},
	                {Board::kClear, "CLEAR", '3'},         {Board::kAB, "A/B", '4'},
	                {Board::kPresetReg, "REGISTER/PRESET", '5'}, {Board::kFootStep, "STEP", '6'},
	                {Board::kFootBypass, "BYPASS", '7'},   {Board::kFootAB, "footswitch A/B", '8'},
	                {Board::kFootTap, "TAP", '9'}};
	std::string got;
	bool each = true;
	for (const auto &s : switches) {
		u.b().setSwitch(s.s, true);
		u.p->look(0.15);
		const auto d = u.p->digits();
		u.b().setSwitch(s.s, false);
		u.p->run(0.15);
		got += std::string(" ") + s.name + "=" + d;
		each = each && d == std::string(" ") + s.want;
	}
	std::printf("   %s\n", got.c_str());
	check(each, "each button and footswitch its number: PEDAL/TAP 1 to REGISTER/PRESET 5, STEP 6 to TAP 9");
	u.b().setPedal(true, 0.0);
	u.p->look(0.2);
	check(u.p->digits() == " A", "a pedal plugged in: \"A\"");
	u.b().setPedal(false, 0.0);
	u.p->run(0.2);
	u.b().setSwitch(Board::kAB, true);
	u.b().setSwitch(Board::kPresetReg, true);
	u.p->run(0.15);
	u.b().setSwitch(Board::kAB, false);
	u.b().setSwitch(Board::kPresetReg, false);
	u.p->look(0.3);
	check(u.p->digits() == "01", "A/B and REGISTER/PRESET together leave it: \"01\", the knob's position");

	// Footpedal test (2): heel down "00"; the whole travel "PA"
	u.b().setPedal(true, 0.0);
	shown = runTest(u, 2, 0.3);
	std::printf("    pedal heel down: |%s|\n", shown.c_str());
	check(shown == "00", "test 2, the pedal: heel down \"00\"");
	std::string seen;
	for (int i = 0; i <= 400; ++i) {
		u.b().setPedal(true, i / 400.0);
		u.p->run(0.01);
	}
	u.p->look(0.3);
	std::printf("    toe down: |%s|\n", u.p->digits().c_str());
	check(u.p->digits() == "PA", "swept slowly to toe down with no code missed: \"PA\"");
	u.p->press(Board::kPresetReg);
	u.b().setPedal(false, 0.0);

	// Relay test (3), the A/B relay jack looped to STEP/BYPASS: the relay at rest closes BYPASS
	// (docs/firmware.md: the A LED with A/B let go)
	u.p->turnTo(Board::kProgram, 3);
	u.p->press(Board::kPresetReg, 0.15, 0.05);
	auto loop = [&](double seconds) {
		for (int i = 0; i < int(seconds / 0.002); ++i) {
			u.b().setSwitch(Board::kFootBypass, !u.b().relay());
			u.b().setSwitch(Board::kFootStep, u.b().relay());
			u.p->run(0.002);
		}
	};
	float seg[2][8], lamp[Board::kLampCount];
	u.b().takeLit(seg, lamp);
	loop(0.3);
	u.b().takeLit(seg, lamp);
	const bool restA = lamp[Board::kLampA] > 0.1f && lamp[Board::kLampB] < 0.1f;
	u.b().setSwitch(Board::kAB, true);
	loop(0.1);
	u.b().takeLit(seg, lamp);
	loop(0.3);
	u.b().takeLit(seg, lamp);
	const bool heldB = lamp[Board::kLampB] > 0.1f && lamp[Board::kLampA] < 0.1f && u.b().relay();
	u.b().setSwitch(Board::kAB, false);
	loop(0.3);
	u.b().takeLit(seg, lamp);
	loop(0.3);
	u.b().takeLit(seg, lamp);
	check(restA && heldB && lamp[Board::kLampA] > 0.1f, "test 3, the relay looped back: A at rest, B only while A/B is held, A again");
	u.b().setSwitch(Board::kFootBypass, false);
	u.b().setSwitch(Board::kFootStep, false);
	u.p->press(Board::kPresetReg);

	// LED/Display test (4): LVL first, a detent clockwise each next, REGISTER/PRESET's LED last
	u.p->look();
	shown = runTest(u, 4, 0.3);
	check(shown == "  " && u.p->lamps() == "LVL", "test 4, the LEDs and display: blank with LVL lit");
	std::string order = u.p->lamps();
	int steps = 0;
	for (; steps < 30 && !(u.p->lit(Board::kLampRegister)); ++steps) {
		u.p->turn(Board::kProgram, 1);
		u.p->look(0.1);
		std::string one;
		int count = 0;
		for (int d = 0; d < 2; ++d)
			for (int s = 0; s < 8; ++s)
				if (u.p->seg[d][s] > 0.1f) {
					one = std::string(d == 0 ? "M" : "L") + "abcdefgp"[s];
					++count;
				}
		for (int l = 0; l < Board::kLampCount; ++l)
			if (u.p->lamp[l] > 0.1f) ++count;
		order += " " + (one.empty() ? u.p->lamps() : one) + (count != 1 ? "(" + std::to_string(count) + ")" : "");
	}
	std::printf("    %s\n", order.c_str());
	check(steps == 21, "a detent at a time lights each of the 7 LEDs and 15 segments alone, REGISTER/PRESET's last");
	u.p->press(Board::kPresetReg);

	// The pass/fail tests
	for (const auto &t : {std::pair<int, const char *>{7, "test 7, the DRAM"}, {8, "test 8, the ROM checksum"},
	                      {12, "test C, the EEPROM initialize"}, {13, "test d, the EEPROM read/write"},
	                      {15, "test F, the resonator"}}) {
		shown = runTest(u, t.first, 0.3);
		for (int i = 0; i < 60 && shown != "PA" && shown != "Er."; ++i) {
			u.p->look(0.25);
			shown = u.p->digits();
		}
		check(shown == "PA", std::string(t.second) + ": \"PA\"");
		u.p->press(Board::kPresetReg);
		u.p->look();
		check(u.p->digits() == "0" + std::string(1, "0123456789AbCdEF"[t.first]), "  and REGISTER/PRESET goes back to the list");
	}
	shown = runTest(u, 14, 1.0);
	std::printf("    test E, the EEPROM checksum after the initialize: |%s|\n", shown.c_str());
	u.p->press(Board::kPresetReg);

	// Sine generator (A): PARAMETER the level, REGISTER/PRESET the frequency
	u.p->turnTo(Board::kParameter, 15);
	shown = runTest(u, 10, 0.3);
	const struct {
		int knob;
		double hz;
	} freqs[] = {{0, 122}, {6, 1098}, {9, 3051}, {15, 14038}};
	std::string line;
	bool table = true;
	for (const auto &f : freqs) {
		u.p->turnTo(Board::kProgram, f.knob);
		u.p->run(0.2);
		int16_t l, r, lastL = 0;
		int ups = 0, n = int(kSampleRate);
		double peak = 0, sumR = 0;
		for (int i = 0; i < n; ++i) {
			u.b().runFrame(0, 0, l, r);
			if (lastL < 0 && l >= 0) ++ups;
			lastL = l;
			peak = std::max(peak, std::abs(double(l)));
			sumR += std::abs(double(r));
		}
		line += " " + std::to_string(int(f.hz)) + ":" + std::to_string(ups) + "Hz/" + std::to_string(int(std::lround(20 * std::log10(peak / 32768.0)))) + "dB";
		table = table && std::abs(ups - f.hz) <= std::max(2.0, f.hz * 0.01) && peak > 32768 * 0.7 && sumR / n < 30;
	}
	std::printf("   %s\n", line.c_str());
	check(table, "test A, the left output's sine: the knob's frequencies (122 Hz to 14 kHz) at full scale, the right silent");
	u.p->turnTo(Board::kProgram, 6);
	std::string levels;
	bool steps2 = true;
	const int dbs[] = {-60, -54, -48, -42, -36, -30, -27, -24, -21, -18, -15, -12, -9, -6, -3, 0};
	for (int k = 0; k < 16; ++k) {
		u.p->turnTo(Board::kParameter, k);
		int16_t l, r;
		double s2 = 0;
		const int n = int(0.25 * kSampleRate);
		for (int i = 0; i < n; ++i) {
			u.b().runFrame(0, 0, l, r);
			s2 += double(l) * l;
		}
		const double db = 10 * std::log10(s2 / n / (32768.0 * 32768.0 / 2) + 1e-30);
		levels += " " + std::to_string(int(std::lround(db)));
		steps2 = steps2 && std::abs(db - dbs[k]) < 1.0;
	}
	std::printf("    levels by PARAMETER:%s\n", levels.c_str());
	check(steps2, "and PARAMETER's levels, -60 to 0 dB re full scale, within 1 dB");
	u.p->press(Board::kPresetReg);
	u.p->turnTo(Board::kParameter, 0);

	// Exit (9)
	shown = runTest(u, 9, 0.2);
	u.p->run(1.0);
	u.p->look(0.2);
	shown = u.p->digits();
	std::printf("    exit: |%s| %s\n", shown.c_str(), u.p->lamps().c_str());
	check(shown == "10", "test 9 leaves the diagnostics: preset 10, the knob's");
}

void operation()
{
	std::printf("\nOperation (owner's manual)\n");
	vortex::Unit unit(g_rom);
	unit.factoryInitialize();
	unit.powerOn();
	Board &b = unit.board();
	Panel p(b);
	// after a program change the firmware loads the effect: VALUE and PEDAL/TAP do nothing for
	// about 0.8 s
	auto pick = [&](int k) {
		p.turnTo(Board::kProgram, k);
		p.run(1.0);
	};
	p.look();
	check(p.digits() == "01" && p.lit(Board::kLampA), "a new unit (the registers as shipped): preset 1, A");
	bool all = true;
	for (int k = 0; k < 16; ++k) {
		p.turnTo(Board::kProgram, k);
		p.look();
		char want[3];
		std::snprintf(want, sizeof want, "%02d", k + 1);
		all = all && p.digits() == want;
	}
	check(all, "REGISTER/PRESET's knob: presets 01 to 16");
	pick(0);
	p.press(Board::kAB);
	p.look();
	check(p.lit(Board::kLampB) && !p.lit(Board::kLampA) && b.relay(), "A/B: bank B, the relay pulled in");
	p.press(Board::kAB);
	p.look();
	check(p.lit(Board::kLampA) && !b.relay(), "again: A");

	// VALUE: the first turn shows the value with the VALUE LED; the next change it, with the dot
	p.turnTo(Board::kParameter, 0);
	p.turn(Board::kValue, 1);
	p.look();
	const std::string first = p.digits();
	p.turn(Board::kValue, 3);
	p.look();
	const std::string changed = p.digits();
	p.run(3.0);
	p.look();
	const std::string later = p.digits();
	std::printf("    VALUE on preset 1's first parameter: |%s|, three detents on |%s|, later |%s|\n", first.c_str(), changed.c_str(), later.c_str());
	check(first.size() == 2 && changed.size() == 3 && std::stoi(changed.substr(0, 2)) == std::stoi(first) + 3,
	      "the first turn of VALUE shows the value, the next three raise it by 3, the dot lit");
	check(later == "01.", "left alone, the display goes back to the effect's number, the dot still lit");

	// Every parameter's value from 1 to 64
	std::string values;
	bool range = true;
	for (int k = 0; k < 16; ++k) {
		p.turnTo(Board::kParameter, k);
		p.turn(Board::kValue, -70);
		p.look();
		const std::string lo = p.digits();
		p.turn(Board::kValue, 70);
		p.look();
		const std::string hi = p.digits();
		values += " " + lo.substr(0, 2) + "-" + hi.substr(0, 2);
		range = range && lo.substr(0, 2) == "01" && hi.substr(0, 2) == "64";
	}
	std::printf("    each parameter turned to its ends:%s\n", values.c_str());
	check(range, "each of the 16 parameters runs 1 to 64");
	pick(1);
	pick(0);
	p.turnTo(Board::kParameter, 0);

	// STORE in preset mode: register mode, the register the knob and A/B name, stored on release
	p.turn(Board::kValue, 1);
	p.turn(Board::kValue, 5);
	p.look();
	const std::string edited = p.digits().substr(0, 2);
	b.setSwitch(Board::kStore, true);
	p.look(0.15);
	const bool regOn = p.lit(Board::kLampRegister);
	b.setSwitch(Board::kStore, false);
	float shown = 0, dark = 0;
	for (int i = 0; i < 30; ++i) { // the flash
		p.look(0.05);
		(p.digits() == "  ." ? dark : shown) += 1;
	}
	p.run(0.5);
	p.look();
	std::printf("    STORE: REG %d, flashing %.0f%% dark for 1.5 s on release, then |%s|\n", int(regOn),
	            100 * dark / (dark + shown), p.digits().c_str());
	check(regOn && dark > 3 && p.digits() == "01",
	      "STORE in preset mode: register mode, the display flashes, register 1A, the dot out");
	pick(1);
	pick(0);
	p.turn(Board::kValue, 1);
	p.look();
	std::printf("    register 1A loaded again: the parameter |%s| (stored |%s|)\n", p.digits().c_str(), edited.c_str());
	check(p.digits() == edited, "register 1A loaded again holds the edit");
	p.press(Board::kPresetReg);
	pick(1);
	pick(0);
	p.turn(Board::kValue, 1);
	p.look();
	check(p.digits().substr(0, 2) == first, "preset 1 loaded again is as it was: presets can't be overwritten");

	// CLEAR: a cleared register's number flashes; CLEAR again restores it
	pick(2);
	p.press(Board::kClear);
	float on = 0, off = 0;
	for (int i = 0; i < 20; ++i) {
		p.look(0.05);
		(p.digits() == "03" ? on : off) += 1;
	}
	check(on > 2 && off > 2, "CLEAR: register 3's number flashes");
	p.press(Board::kClear);
	p.look(0.5);
	check(p.digits() == "03", "CLEAR again: register 3 back, steady");

	// STEP and chains, the owner's manual's own example: 4, 9, 10 and 14 cleared
	for (const int r : {4, 9, 10, 14}) {
		pick(r - 1);
		p.press(Board::kClear);
	}
	struct Chain {
		int knob;
		const char *want, *what;
	};
	const Chain chains[] = {
	    {7, " 08 05 06 07 08", "knob on 7: 7 8 5 6, the chain between the cleared 4 and 9"},
	    {1, " 02 03 05 06 07 08 11 12 13 15 16 01", "knob on 1: every register left, back to 1"},
	    {9, " 11 12 13 11", "knob on the cleared 9: the next chain, 11 12 13"},
	};
	for (const auto &c : chains) {
		pick(c.knob - 1);
		std::string seq;
		const int steps = int(std::string(c.want).size() / 3);
		for (int i = 0; i < steps; ++i) {
			p.press(Board::kFootStep);
			p.run(0.7);
			p.look();
			seq += " " + p.digits();
		}
		std::printf("    STEP, knob on %d:%s\n", c.knob, seq.c_str());
		check(seq == c.want, c.what);
	}
	for (const int r : {4, 9, 10, 14}) {
		pick(r - 1);
		p.press(Board::kClear);
	}

	// BYPASS footswitch: the dry signal (measured in vortexservice); the display
	p.press(Board::kFootBypass);
	p.look();
	const std::string bypassed = p.digits();
	pick(4); // REGISTER/PRESET stays live: the number interrupts "bP"
	p.press(Board::kFootBypass);
	p.run(1.0);
	p.look();
	std::printf("    BYPASS: |%s|, register 5 cued, BYPASS again |%s|\n", bypassed.c_str(), p.digits().c_str());
	check(bypassed == "bP" && p.digits() == "05", "BYPASS footswitch: \"bP\"; an effect cued while bypassed loads after");

	// TAP: the first push lights PEDAL/TAP's LED, the second sets the tempo
	p.press(Board::kPedalButton, 0.1, 0.05);
	p.look(0.1);
	const bool firstTap = p.lit(Board::kLampPedal);
	p.run(0.3);
	p.press(Board::kPedalButton, 0.1, 0.05);
	p.look(0.2);
	check(firstTap && !p.lit(Board::kLampPedal), "PEDAL/TAP with no pedal: the LED after the first tap, out after the second");

	// A pedal: PEDAL/TAP assigns the parameter (its LED), checked when an effect loads
	b.setPedal(true, 0.5);
	pick(3);
	p.turnTo(Board::kParameter, 0);
	p.press(Board::kPedalButton);
	p.look();
	check(p.lit(Board::kLampPedal), "a pedal plugged in, an effect loaded, PEDAL/TAP on MIX: assigned, its LED lit");
	b.setPedal(false, 0.0);

	// The power: the registers kept
	const auto kept = b.eeprom();
	Board v(g_rom);
	v.setEeprom(kept);
	v.runSilent(int(kSampleRate));
	check(v.eeprom() == kept, "power on: the 93C66 as it was");
}

void meters()
{
	std::printf("\nLVL and OVL\n");
	Unit u;
	u.p->run(1.0);
	int16_t l, r;
	std::string line;
	double lvlFrom = 0, ovlFrom = 0;
	for (int db = -40; db <= 0; ++db) {
		const double a = 32767 * std::pow(10, db / 20.0);
		float seg[2][8], lamp[Board::kLampCount];
		u.b().takeLit(seg, lamp);
		for (int i = 0; i < int(0.2 * kSampleRate); ++i) {
			const int16_t x = int16_t(std::lround(a * std::sin(2 * M_PI * 1000 * i / kSampleRate)));
			u.b().runFrame(x, x, l, r);
		}
		u.b().takeLit(seg, lamp);
		if (lvlFrom == 0 && lamp[Board::kLampLevel] > 0.5f) lvlFrom = db;
		if (ovlFrom == 0 && lamp[Board::kLampOverload] > 0.5f) ovlFrom = db;
	}
	std::printf("    a 1 kHz sine at the A/D: LVL from %.0f dBFS, OVL from %.0f dBFS\n", lvlFrom, ovlFrom);
	check(ovlFrom - lvlFrom >= 12 && ovlFrom - lvlFrom <= 30, "LVL lights well below OVL (the manual: 6 to 30 dB below overload)");
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: vortexfirmware ROM\n");
		return 1;
	}
	std::ifstream f(argv[1], std::ios::binary);
	g_rom.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	if (!Board::checkRom(g_rom)) {
		std::fprintf(stderr, "vortexfirmware: %s is not firmware v1.1\n", argv[1]);
		return 1;
	}
	powerUp();
	diagnostics();
	operation();
	meters();
	std::printf(g_failures ? "\n%d FAILED\n" : "\nAll passed.\n", g_failures);
	return g_failures ? 1 : 0;
}
