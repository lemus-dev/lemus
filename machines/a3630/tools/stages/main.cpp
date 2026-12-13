// a3630stages: the model's stages one at a time, for tools/spice/suite.py to set against ngspice.
//
//   a3630stages knee THR RATIO SOFT          v2252 from -1.5 to +1.5 V: U2 pin 7, node A, U2 pin 1
//   a3630stages ecnode OUT G VL              the EC+ node (V) for node G, node L and the OUTPUT knob
//   a3630stages ladders                      the GR and I/O ladders' taps (V)
//   a3630stages gatethr GTHR                 the gate comparator's thresholds (output high, low)
//   a3630stages envelope PEAK ATT REL V1 [--rate HZ]
//                                            U2 pin 1 stepping 0 -> V1 at 10 ms and back at 60 ms:
//                                            C39, E, F, N, G and the EC+ node every 0.1 ms to 400 ms
//   a3630stages gate AMP GTHR GRATE [--rate HZ]
//                                            U4 pin 8 a 1 kHz burst (AMP V peak) 10-110 ms: the
//                                            rectifier, comparator, hold and RATE every 0.1 ms to 400 ms
//   a3630stages gatemix [--rate HZ]         U4's output stepping closed at 10 ms, open at 60 ms: node L
//                                            (C19) and the EC+ node every 0.1 ms to 200 ms
//   a3630stages consts                       the values the decks need (JSON)
#include "a3630/core/circuit.h"
#include "a3630/core/stages.h"
#include "a3630/core/unit.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace a3630 {

struct UnitProbe {
	static int envelope(bool peak, double att, double rel, double v1, double rate)
	{
		Controls c;
		c.ch[0].peak = peak;
		c.ch[0].attack = att;
		c.ch[0].release = rel;
		Unit u;
		u.setControls(c);
		u.prepare(rate / 2, 2);
		auto &ch = u.m_ch[0];
		const auto &cc = u.m_ctl.ch[0];
		ch.c39 = ch.e = ch.f = ch.n = ch.g = ch.vL = ch.vP = ch.vM = 0;
		ch.gainV = ch.c.gainV;
		ch.c20 = ch.c.rateOpenTarget;
		ch.gateOpen = true;
		const double fs = u.m_fs;
		// settle at 0 V first (SPICE starts from its operating point)
		for (int i = 0; i < int(fs); ++i) {
			u.envelope(ch, cc, 0.0);
			u.controlNode(ch, false, 0.0);
		}
		std::printf("# t c39 e f n g p (vg %.6f)\n", stages::softClip(ch.c20, u.m_swing));
		const int n = int(0.4 * fs), every = std::max(1, int(std::round(1e-4 * fs)));
		for (int i = 0; i <= n; ++i) {
			const double t = double(i) / fs;
			if (i % every == 0)
				std::printf("%.6f %.6f %.6f %.6f %.6f %.6f %.6f\n", t, ch.c39, ch.e, ch.f, ch.n, ch.g, ch.vP);
			const double x = (t >= 0.01 && t < 0.06) ? v1 : 0.0;
			u.envelope(ch, cc, x);
			u.controlNode(ch, false, 0.0);
		}
		return 0;
	}

	// The gate's detector: U4 pin 8 (u4) a 1 kHz burst of amp volts peak from 10 ms to 110 ms, then
	// silence; the rectifier (C44), the comparator, the hold (C45) and RATE (C20) every 0.1 ms to 400 ms.
	static int gate(double amp, double gthr, double grate, double rate)
	{
		Controls c;
		c.ch[0].gateThreshold = gthr;
		c.ch[0].gateRate = grate;
		Unit u;
		u.setControls(c);
		u.prepare(rate / 2, 2);
		auto &ch = u.m_ch[0];
		const double fs = u.m_fs;
		ch.q = 0;
		ch.compHigh = false;
		ch.k = u.m_d10;
		ch.c20 = ch.c.rateCloseTarget;
		for (int i = 0; i < int(fs); ++i)
			u.gate(ch, 0.0, 0.0, u.m_kQ);
		std::printf("# t q c45 c20 (high %.6f)\n", u.m_compHigh);
		const int n = int(0.4 * fs), every = std::max(1, int(std::round(1e-4 * fs)));
		for (int i = 0; i <= n; ++i) {
			const double t = double(i) / fs;
			if (i % every == 0)
				std::printf("%.6f %.6f %.6f %.6f\n", t, ch.q, ch.k, ch.c20);
			const double u4 = (t >= 0.01 && t < 0.11) ? amp * std::sin(2 * M_PI * 1000 * (t - 0.01)) : 0.0;
			u.gate(ch, u4, -std::abs(u4), u.m_kQ);
		}
		return 0;
	}

	// The gate's mix into EC+: U4's output steps from the open level to the closed one at 10 ms and
	// back at 60 ms; node L (C19) and the EC+ node every 0.1 ms to 200 ms. The compressor is idle.
	static int gatemix(double rate)
	{
		Controls c;
		Unit u;
		u.setControls(c);
		u.prepare(rate / 2, 2);
		auto &ch = u.m_ch[0];
		const double open = ch.c.rateOpenTarget, closed = ch.c.rateCloseTarget;
		ch.e = ch.f = ch.n = ch.g = ch.vL = ch.vP = ch.vM = 0;
		ch.gainV = ch.c.gainV;
		const double fs = u.m_fs;
		ch.c20 = open;
		const auto &cc = u.m_ctl.ch[0];
		for (int i = 0; i < int(fs); ++i) {
			u.envelope(ch, cc, 0.0);
			u.controlNode(ch, false, 0.0);
		}
		std::printf("# t l p (open %.6f closed %.6f)\n", stages::softClip(open, u.m_swing), stages::softClip(closed, u.m_swing));
		const int n = int(0.2 * fs), every = std::max(1, int(std::round(1e-4 * fs)));
		for (int i = 0; i <= n; ++i) {
			const double t = double(i) / fs;
			if (i % every == 0)
				std::printf("%.6f %.6f %.6f\n", t, ch.vL, ch.vP);
			ch.c20 = (t >= 0.01 && t < 0.06) ? closed : open;
			u.envelope(ch, cc, 0.0);
			u.controlNode(ch, false, 0.0);
		}
		return 0;
	}
};

} // namespace a3630

int main(int argc, char **argv)
{
	using namespace a3630;
	using namespace a3630::stages;
	const std::string cmd = argc > 1 ? argv[1] : "";
	auto arg = [&](int i, double d = 0) { return argc > i ? std::atof(argv[i]) : d; };
	if (cmd == "knee") {
		const double thr = arg(2), ratio = arg(3);
		const bool soft = arg(4) != 0;
		double v, r, gain, load;
		thresholdWiper(thr, kRail, v, r);
		ratioNetwork(ratio, gain, load);
		std::printf("# v2252 v7 vA v1 (vth %.6f rth %.3f)\n", v, r);
		for (double x = -1.5; x <= 1.5001; x += 0.05) {
			const double v7 = -R16 / R17 * x - R16 * v / (R18 + r);
			const double vA = nodeA(v7, std::max(load, 1.0), soft);
			std::printf("%.4f %.6f %.6f %.6f\n", x, v7, vA, vA * gain * (1 + R20 / R21));
		}
		return 0;
	}
	if (cmd == "ecnode") {
		double v, r;
		outputWiper(arg(2), kRail, v, r);
		const double g = arg(3), vl = arg(4);
		const double rP = ecNodeR(r, 1 / R205);
		std::printf("%.9f\n", (g / R80 + v / (R81 + r) + vl / R30) * rP);
		return 0;
	}
	if (cmd == "ladders") {
		double gr[12], io[12];
		grTaps(kRail, gr);
		ioTaps(kRail, io);
		for (int i = 0; i < 12; ++i)
			std::printf("%.6f %.6f\n", gr[i], io[i]);
		return 0;
	}
	if (cmd == "gatethr") {
		const double taper = audioTaper(arg(2));
		std::printf("%.6f %.6f %.6f\n", taper, gateThresholdV(taper, true, kRail), gateThresholdV(taper, false, kRail));
		return 0;
	}
	if (cmd == "envelope") {
		double rate = 96000;
		for (int i = 2; i < argc; ++i)
			if (std::string(argv[i]) == "--rate" && i + 1 < argc)
				rate = std::atof(argv[i + 1]);
		return UnitProbe::envelope(arg(2) != 0, arg(3), arg(4), arg(5), rate);
	}
	if (cmd == "gate") {
		double rate = 96000;
		for (int i = 2; i < argc; ++i)
			if (std::string(argv[i]) == "--rate" && i + 1 < argc)
				rate = std::atof(argv[i + 1]);
		return UnitProbe::gate(arg(2), arg(3), arg(4), rate);
	}
	if (cmd == "gatemix") {
		double rate = 96000;
		for (int i = 2; i < argc; ++i)
			if (std::string(argv[i]) == "--rate" && i + 1 < argc)
				rate = std::atof(argv[i + 1]);
		return UnitProbe::gatemix(rate);
	}
	if (cmd == "consts") {
		std::printf("{\"taper\": [");
		for (int i = 0; i <= 20; ++i)
			std::printf("%s%.9f", i ? ", " : "", audioTaper(i / 20.0));
		std::printf("], \"diodeIs\": %.6g, \"diodeN\": %.6g, \"sink\": %.6g, \"rail\": %.6g, \"compLow\": %.6g}\n", kDiodeIs, kDiodeN,
		            kLm339Sink, kRail, kCompLow);
		return 0;
	}
	std::fprintf(stderr, "usage: a3630stages knee|ecnode|ladders|gatethr|envelope|gate|gatemix|consts ... (see the source)\n");
	return 2;
}
