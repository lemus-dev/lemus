// sp12service: E-mu's debug EPROM (v1.8, "Diagnostic 1.8"; the service manual's section 6
// describes v1.6) in IC114's place on the emulated unit, its tests driven from the panel as the
// manual says, the LCD read back. tools/service/check.py runs it and compares with the manual.
//   sp12service [TEST...]   (default: every test it can run; e.g. 05 06 07)
// Each line: "NN <what> | <LCD line 1> | <LCD line 2> [| measurement]".
#include "sp12/tools/romdir.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using sp12::Unit;

constexpr int kEnter = 5 * 5 + 0, kRight = 5 * 5 + 1, kRecord = 2 * 5 + 4;
int digitKey(int d) { return d == 0 ? 35 : d <= 4 ? 35 + d : 30 + (d - 5); } // cpu.md 5.2

struct Rig {
	Unit u;
	bool loopMidi = false;
	explicit Rig(const sp12::Roms &r) : u(r) {}
	void run(double s)
	{
		const auto frames = uint64_t(s * sp12::kFrameRate);
		for (uint64_t f = 0; f < frames; ++f) {
			u.board().runFrame();
			if (loopMidi)
				for (auto b : u.board().takeMidiOut())
					u.board().midiIn(b);
		}
	}
	void press(int key, double hold = 0.06)
	{
		u.key(key, true);
		run(hold);
		u.key(key, false);
		run(0.25);
	}
	void test(int n)
	{
		press(digitKey(n / 10));
		press(digitKey(n % 10));
	}
	std::string lcd(int line)
	{
		auto s = u.board().lcd().text(line);
		while (!s.empty() && s.back() == ' ')
			s.pop_back();
		return s;
	}
	void report(int n, const char *what, const std::string &extra = {})
	{
		std::printf("%02d %s | %s | %s%s%s\n", n, what, lcd(0).c_str(), lcd(1).c_str(), extra.empty() ? "" : " | ", extra.c_str());
	}
};

bool wanted(const std::vector<int> &list, int n) { return list.empty() || std::find(list.begin(), list.end(), n) != list.end(); }

} // namespace

int main(int argc, char **argv)
{
	auto roms = sp12::tools::loadRoms(SP12_ROM_DIR);
	const auto debug = sp12::tools::loadAny(SP12_ROM_DIR, {"sp12debug.bin"});
	if (!sp12::tools::complete(roms) || debug.size() != 0x8000) {
		std::fprintf(stderr, "the SP-12 ROMs and the debug EPROM (sp12debug.bin) are needed in %s\n", SP12_ROM_DIR);
		return 1;
	}
	// a 27256 in the 27128's socket: A14 is tied high there (cpu.md 2.2), so the upper half shows
	std::copy(debug.begin() + 0x4000, debug.end(), roms.program.begin());
	std::vector<int> list;
	for (int i = 1; i < argc; ++i)
		list.push_back(std::atoi(argv[i]));

	Rig rig(roms);
	for (int s = 0; s < 8; ++s)
		rig.u.slider(s, 0.0);
	rig.u.board().powerOn();
	rig.run(3.0);
	rig.report(0, "sign-on");

	if (wanted(list, 1)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(1);
		r.u.key(kRecord, true);
		r.run(0.3);
		r.report(1, "button test, RECORD/EDIT held");
		r.u.key(kRecord, false);
		r.run(0.2);
	}
	if (wanted(list, 2)) {
		for (double v : {0.0, 1.0}) {
			Rig r(roms);
			for (int s = 0; s < 8; ++s)
				r.u.slider(s, v);
			r.u.board().powerOn();
			r.run(3.0);
			r.test(2);
			r.run(0.5);
			r.report(2, v == 0 ? "slider test, all sliders bottom" : "slider test, all sliders top");
		}
	}
	if (wanted(list, 5)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(5);
		r.run(1.0);
		r.report(5, "CTC R/W");
		r.press(kEnter);
		r.run(2.0);
		r.report(5, "CTC interrupts and counting");
	}
	if (wanted(list, 6)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(6);
		r.run(1.0);
		r.report(6, "SIO R/W");
	}
	if (wanted(list, 7)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(7);
		// one access a frame: the Turbo's 256K samples, written and read in several patterns
		for (int k = 0; k < 120 && r.lcd(0) == "Testing Snd Mem"; ++k)
			r.run(5.0);
		r.report(7, "sound memory");
	}
	if (wanted(list, 9)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(9);
		const char *names[3] = {"FOOT1 (TAP/AUTO REP)", "FOOT2 (STEP/END REP)", "FOOT3 (RUN/STOP)"};
		for (int f = 0; f < 3; ++f) {
			r.u.board().setFootswitch(f, true);
			r.run(0.3);
			r.report(9, names[f]);
			r.u.board().setFootswitch(f, false);
			r.run(0.3);
		}
	}
	if (wanted(list, 10)) {
		Rig r(roms);
		r.loopMidi = true;
		r.u.board().powerOn();
		r.run(3.0);
		r.test(10);
		r.run(2.0);
		r.report(10, "MIDI, out looped to in");
	}
	if (wanted(list, 14)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(14);
		r.run(20.0);
		r.report(14, "NV RAM, pattern written");
		r.u.board().powerOn(); // the battery keeps the RAMs
		r.run(30.0);
		r.report(14, "NV RAM, after a power cycle");
	}
	if (wanted(list, 15)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(15);
		// the SAR converts the sample input every frame; silence at the input
		for (int k = 0; k < 40; ++k) {
			r.u.board().setSar(r.u.board().sampling() ? 0x800 : 0x800);
			r.run(0.05);
		}
		r.report(15, "DAC trim, nothing at the sample input");
	}
	if (wanted(list, 16)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(16);
		for (double f : {1.0, 0.3}) {
			r.u.pad(0, true, f);
			for (int k = 0; k < 50; ++k) { // held 50 ms; the unit decays the peak detector frame by frame
				float mix[256];
				r.u.process(nullptr, mix, nullptr, nullptr, 48);
			}
			r.u.pad(0, false);
			r.run(0.5);
			r.report(16, f == 1.0 ? "dynamic buttons, PLAY 1 hit hard" : "dynamic buttons, PLAY 1 hit softly");
		}
	}
	if (wanted(list, 13)) {
		for (int ch = 1; ch <= 8; ++ch) {
			Rig r(roms);
			r.u.prepare(48000);
			r.u.board().powerOn();
			r.run(3.0);
			r.test(13);
			r.press(digitKey(1));
			r.press(digitKey(ch));
			r.run(0.5);
			// measure the channel's output: frequency by zero crossings, peak volts
			std::vector<float> mix(48000);
			std::vector<std::vector<float>> out(8, std::vector<float>(48000));
			float *outs[8];
			for (int c = 0; c < 8; ++c)
				outs[c] = out[size_t(c)].data();
			r.u.process(nullptr, mix.data(), outs, nullptr, 48000);
			const auto &x = out[size_t(ch - 1)];
			// the strongest frequency (a Goertzel scan, 1 Hz steps around 1 kHz, then 0.01 Hz)
			auto power = [&](double f) {
				const double w = 2 * 3.14159265358979323846 * f / 48000.0, c = 2 * std::cos(w);
				double s1 = 0, s2 = 0;
				for (float v : x) {
					const double s0 = v + c * s1 - s2;
					s2 = s1;
					s1 = s0;
				}
				return s1 * s1 + s2 * s2 - c * s1 * s2;
			};
			double best = 0, bestF = 0;
			for (double f = 900; f <= 1100; f += 1.0)
				if (const double p = power(f); p > best) {
					best = p;
					bestF = f;
				}
			for (double f = bestF - 1; f <= bestF + 1; f += 0.01)
				if (const double p = power(f); p > best) {
					best = p;
					bestF = f;
				}
			const double amp = 2 * std::sqrt(best) / double(x.size()); // the sine's amplitude
			double peak = 0;
			for (float v : x)
				peak = std::max(peak, double(std::fabs(v)));
			char m[160];
			std::snprintf(m, sizeof m, "%.2f Hz, %.2f V (sine), %.2f V peak", bestF, amp * sp12::Analog::kOutVoltsFullScale,
			              peak * sp12::Analog::kOutVoltsFullScale);
			r.report(13, ("sound test, 1 kHz sine on channel " + std::to_string(ch)).c_str(), m);
		}
	}
	if (wanted(list, 8)) {
		Rig r(roms);
		r.u.board().powerOn();
		r.run(3.0);
		r.test(8);
		// the click: port 88h bit 7 pulses; the period between rising edges
		bool lastBit = false;
		std::vector<double> edges;
		const auto frames = uint64_t(5.0 * sp12::kFrameRate);
		for (uint64_t f = 0; f < frames; ++f) {
			r.u.board().runFrame();
			const bool b = r.u.board().latch88() & 0x80;
			if (b && !lastBit)
				edges.push_back(double(f) / sp12::kFrameRate);
			lastBit = b;
		}
		double period = edges.size() > 2 ? (edges.back() - edges[1]) / double(edges.size() - 2) : 0;
		char m[80];
		std::snprintf(m, sizeof m, "%zu clicks, every %.1f ms", edges.size(), period * 1000);
		r.report(8, "metronome", m);
	}
	return 0;
}
