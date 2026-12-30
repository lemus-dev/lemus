// The Pro-One's analog board, block by block from docs/circuit/ (the section numbers below are
// those files'). Runs at 4x the host rate (176.4 or 192 kHz) and decimates. docs/model.md says
// what each block models and what it leaves out.
#include "voice.h"

#include "cem3310.h"
#include "cem3320.h"
#include "decimator.h"
#include "noise.h"
#include "vco.h"

#include <algorithm>
#include <cmath>

namespace proone {

namespace {

constexpr double kVT = 0.025852; // kT/q at 27 degrees C
constexpr double kPi = 3.14159265358979323846;
constexpr int kStages = 2;       // 4x oversampling
// R170 and R178, the PW summers' feedback: 110K as the parts list has it, not the drawing's 100K:
// only 110K puts 50 % between 5 and 6 on the dial as TM100A 1-3 says (osc.md 7.2, the loaded wiper).
constexpr double kRpw = 110e3;

// A 100k pot's wiper as a Thevenin source: top and bottom voltages, rotation 0-1.
struct Thev {
	double v, r;
};
Thev pot(double top, double bottom, double x, double r = 100e3)
{
	x = std::clamp(x, 0.0, 1.0);
	return {bottom + x * (top - bottom), r * x * (1 - x)};
}
double knob(double dial) { return std::clamp(dial / 10.0, 0.0, 1.0); }

// Linear between lo + k and hi - k, bending exponentially onto the rails beyond.
double rails(double x, double lo, double hi, double k = 0.5)
{
	if (x > hi - k)
		return hi - k * std::exp(-(x - (hi - k)) / k);
	if (x < lo + k)
		return lo + k * std::exp((x - (lo + k)) / k);
	return x;
}

// One-pole low-pass at fc, exact for a held input.
struct OnePole {
	double a = 1, y = 0;
	void set(double fc, double rate) { a = 1 - std::exp(-2 * kPi * fc / rate); }
	double tick(double x) { return y += a * (x - y); }
};

// A biquad from s-domain coefficients by the bilinear transform: (b0 + b1 s + b2 s^2) / (a0 + a1 s
// + a2 s^2).
struct Biquad {
	double b[3] = {1, 0, 0}, a[3] = {1, 0, 0}, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
	void design(double sb0, double sb1, double sb2, double sa0, double sa1, double sa2, double rate)
	{
		const double k = 2 * rate, k2 = k * k;
		const double A0 = sa0 + sa1 * k + sa2 * k2;
		b[0] = (sb0 + sb1 * k + sb2 * k2) / A0;
		b[1] = (2 * sb0 - 2 * sb2 * k2) / A0;
		b[2] = (sb0 - sb1 * k + sb2 * k2) / A0;
		a[1] = (2 * sa0 - 2 * sa2 * k2) / A0;
		a[2] = (sa0 - sa1 * k + sa2 * k2) / A0;
	}
	double tick(double x)
	{
		const double y = b[0] * x + b[1] * x1 + b[2] * x2 - a[1] * y1 - a[2] * y2;
		x2 = x1;
		x1 = x;
		y2 = y1;
		y1 = y;
		return y;
	}
	void reset() { x1 = x2 = y1 = y2 = 0; }
	bool atRest() const { return x1 == 0 && x2 == 0 && y1 == 0 && y2 == 0; }
};

// The CEM3340's exponential converter (osc.md 1.4; the constants machines/sh101 fitted): the
// generator current I_EG = I_REF exp(-V_B / V_T), V_B = R_S (0.572 V / R_T)(1 - I_C R_Z / 3),
// f = I_EG / (10 V C_F); the comparator's delay flattens the top; pin 7's HF track (I_EG / 4 into
// the HI TRIM pot, its wiper through 820k into pin 15) puts it back.
struct Expo3340 {
	double rS = 1.82e3, rT = 5.62e3, rZ = 29e3, iRef = 15 / 2.21e6, cF = 1e-9;
	double tDelay = 1.1e-6;     // comparator delay per period
	double hfWiper = 0;         // HI TRIM's wiper, 0-1 (0: no pin-7 feedback)
	double hfPot = 25e3, hfR = 820e3;
	double k() const { return rS * 0.572 / (rT * kVT); }
	double idealHz(double ic) const { return iRef / (10 * cF) * std::exp(std::min(-k() * (1 - std::max(ic, 0.0) * rZ / 3.0), 12.0)); }
	double hz(double ideal) const { return ideal / (1 + tDelay * ideal); }
	double hfCurrent(double ideal) const { return hfWiper * hfPot * (ideal * 10 * cF / 4) / hfR; }
	// SCALE trimmed for exactly an octave per 10 uA (TM100A 5-2)
	void trimScale() { rZ = std::log(2.0) * 3 / (k() * 10e-6); }
	// HI TRIM: the pin-7 current that undoes the comparator delay to first order
	void trimHf() { hfWiper = tDelay / ((std::log(2.0) / 10e-6) * hfPot * 10 * cF / 4 / hfR); }
	// The pin-15 current (with HF track) that gives hz, by Newton on the log
	double currentFor(double target, SolverStats &stats) const
	{
		double ic = 50e-6, err = 1;
		for (int i = 0; i < 40; ++i) {
			const double id = idealHz(ic + hfCurrent(idealHz(ic)));
			const double f = hz(id);
			err = std::log(target / f);
			ic += err / (k() * rZ / 3.0);
		}
		++stats.solves;
		if (!(std::fabs(err) < 1e-12))
			++stats.failures;
		return ic;
	}
};

// 2N4250 / 1N914-class junction: forward drop at a current.
double diodeDrop(double i, double is = 2.52e-9, double n = 1.752) { return n * kVT * std::log(std::max(i, 1e-15) / is + 1); }

// A junction in series with r: i = (v - V_J(i)) / r, V_J = nVt ln(i / is + 1). Iterated as
// i <- (v - V_J(i)) / r, the map's slope at i is -q, q = nVt / ((i + is) r): the iterates alternate
// about the root and the last is off by about q |i - prev| / (1 + q). Settled: a fixed point
// exactly, or contracting (q < 0.5) with that error under 1e-9 of i. With i r under nVt (q > 1)
// the iteration doesn't converge at all: it swings between 0 and about v / r.
bool junctionSettled(double i, double prev, double nVt, double is, double r)
{
	if (i == prev)
		return true;
	const double q = nVt / ((i + is) * r);
	return i > 0 && q < 0.5 && q * std::fabs(i - prev) <= 1e-9 * (1 + q) * i;
}

// The same loop where the iteration hasn't settled, by Newton on the junction's voltage u:
// g(u) = r is (exp(u / nVt) - 1) + u - v is convex and rising, so from above the root (the lower
// of v and the u at which r i alone would be v) Newton falls onto it monotonically, a V_T or so a
// step at worst, then quadratically: at most 8 iterations over the VCA's and the wheel's ranges.
// Returns false if it hasn't settled in 60.
bool junctionNewton(double v, double r, double is, double nVt, double &i)
{
	if (!(v > 0)) {
		i = 0;
		return true;
	}
	double u = std::min(v, nVt * std::log1p(v / (r * is)));
	bool settled = false;
	for (int it = 0; it < 60 && !settled; ++it) {
		const double e = std::exp(u / nVt);
		const double du = (r * is * (e - 1) + u - v) / (r * is * e / nVt + 1);
		u -= du;
		settled = std::fabs(du) < 1e-14;
	}
	i = is * std::expm1(u / nVt);
	return settled;
}

} // namespace

struct Voice::Impl {
	double hostRate = 48000, rate = 192000, dt = 1.0 / 192000;
	Controls c;
	Wheels w;
	Jacks j;

	// oscillators
	Expo3340 expoA, expoB, expoL;
	Vco3340 vcoA, vcoB, lfo;
	double offsetA = 0, offsetB = 0; // OFFSET trims as currents into pin 15
	double lastIdealA = 0, lastIdealB = 0, lastIdealL = 0;
	// each converter's last pin-15 current and its ideal frequency before drift: the CV is steady
	// most of the time, and each costs an exp a sample
	double icA = -1, icB = -1, icL = -1, idealA = 0, idealB = 0, idealL = 0;
	OnePole pwA, pwB; // the PW summers' C118/C119 against 100k: 1.6 kHz
	double wheelHalfTravel = 0.17; // the PITCH wheel's stops, as pot rotation either side of centre [chosen]

	// CV
	double vg = 0;       // the glide integrator's output, U110-1
	bool vgSet = false;
	double vN = 4.3;     // AUTO glide's node N (C149)
	double lastMinusGate = 5;

	// noise and AUDIO IN
	NoiseSource noise;
	double noiseDensity = 0.106e-3; // at U107-14, V/sqrt(Hz) [fitted: to recordings]
	double noiseSigma = 0;          // per internal sample: noiseDensity * sqrt(rate / 2)
	OnePole c137;                   // C137 into R1127: the high-pass's low-pass part
	Biquad preamp;                  // U108-1's gain shape
	double follower = 0;            // ENV (C130)
	double followerDecay = 1;       // its decay a sample: exp(-dt / (3.9M 0.01 uF))
	bool agate = false;

	// the filter, the envelopes, the VCA
	Vcf3320 vcf;
	// The CEM3320's own noise, as a current into IN A: data sheet "Low Noise: -86 dB typical" (low
	// pass at 20 kHz, re the 12 V p-p output: 0.21 mV rms at OUT D, so 2.3 nA rms into IN A's
	// 90.9k in 20 kHz, 16 pA/sqrt(Hz)). Far under any signal, but it is what a resonance with
	// nothing at the input starts from: without it the loop grows from the arithmetic's residue,
	// 200 dB further down, and near the onset may not start at all.
	NoiseSource vcfNoise;
	double vcfNoiseAmps = 0; // per internal sample
	bool vcfNoiseOn = true;
	uint64_t seed = 0; // the noise streams' (setSeed)
	Env3310 envF, envA;
	bool lastEnvTrigLine = false, lastClock = false, lastDrone = false, lastBoardTrig = false, lastGateDriver = false;
	double ota3280Id = (15 - (-15 + 1.3)) / 68e3; // R1141 into the I_D mirror near V-: 0.42 mA [computed]

	// output
	Decimator dec;
	float block[8] = {};
	Probe probe;
	SolverStats stats; // the voice's own solves (the VCF counts its own)
	double driftA = 1, driftB = 1; // the oscillators' frequency factors (setDrift)
	double wheelPitch = std::nan(""), wheelI = 0; // the PITCH wheel's current, for the wheel's position
	double lastOut = 0;
	int quietCount = 0;
	double lastV14 = -1, lastIAbc = 0; // the VCA's control current for the last U115-14

	// The mixer's input averaged over the oscillators' waveforms (Vcf3320::reset's sIn): the DC the
	// filter and C143 settle to while they run. Saw and triangle average half their swing, a pulse
	// its width, OSC A's saw under SYNC the ramps OSC B's period leaves it; the PW knobs alone (the
	// modulation averaged out); the noise and AUDIO IN are AC-coupled. A rest point at 0 V instead
	// left a 0.28 FS thump at every note after a sleep (2026-11-25).
	double restSIn() const;

	void calibrate();
	double pitchWheelCurrent();
	double step(Board &board, double audioIn, bool clkIn);
};

void Voice::Impl::calibrate()
{
	// OSC A and B (osc.md 1.1, 3.1): R_S 1.82k, R_T 5.62k, R_Z 26.7k + SCALE, I_REF 15 V / 2.21M,
	// 1000 pF. The LFO (lfo-mod.md 1): R_S 1.8k, R_T 5.1k, R_Z 30k (no trim), 15 V / 2.2M, 10 nF,
	// pin 7 grounded.
	for (auto *e : {&expoA, &expoB}) {
		e->trimScale();
		e->trimHf();
	}
	// The LFO has no trim: its rate is the chip's own constants and 5 % parts. As drawn it spans
	// 0.116-40.4 Hz; the restored unit (uDYKXtQ7CAk) spans 0.0955-34 Hz between the knob's stops,
	// the same 8.5 octaves 0.27 octave lower, and the owner's manual says 0.1-30 Hz (TM100A ¼-25 Hz).
	// The generator's current x 0.83 [fitted: both ends of the unit's range] gives 0.097-33.5 Hz.
	expoL = Expo3340{1.8e3, 5.1e3, 30e3, 0.83 * 15 / 2.2e6, 10e-9, 1.1e-6, 0};
	// OFFSET (TM100A 5-2 step 32): A2 = 440 Hz with OCTAVE 1, FREQUENCY 0, the keyboard's A2
	// (2.833 V), MASTER TUNE centred. R123 270K (osc.md 7.1).
	const double tune = 7.5 / 4.7e6;
	const double fixedA = 15 / 270e3 + 10e-6 + 28.333e-6 + tune;
	offsetA = expoA.currentFor(440.0, stats) - fixedA;
	// OSC B against OSC A, both FREQUENCY knobs at 0: R1212 820K, R139 at its floor (15 V / 400k)
	const double fixedB = 15 / 820e3 + 15 / 400e3 + 10e-6 + 28.333e-6 + tune;
	offsetB = expoB.currentFor(440.0, stats) - fixedB;
}

// The PITCH wheel's bus (osc.md 2.4): +15 V, 82k, the 100k pot, 82k, -15 V; the wiper through the
// anti-parallel deadband diodes into 100k || 100k at the two pins 15. Per oscillator.
double Voice::Impl::pitchWheelCurrent()
{
	const double x = 0.5 + std::clamp(w.pitch, -1.0, 1.0) * wheelHalfTravel;
	const double up = 82e3 + (1 - x) * 100e3, down = 82e3 + x * 100e3;
	const double v = (15 * down - 15 * up) / (up + down), r = up * down / (up + down) + 50e3;
	const double av = std::fabs(v);
	double i = std::max(0.0, (av - 0.5) / r), prev = i;
	for (int k = 0; k < 30; ++k) { // i = (|v| - Vd(i)) / r
		prev = i;
		i = std::max(0.0, (av - diodeDrop(i)) / r);
	}
	// Within the deadband (the first 16 % of the wheel's travel either way, |v| under about 0.32 V)
	// the iteration swings between 0 and |v| / r and used to end on 0: the bend sat at 0 cents,
	// then jumped 36 cents where it began to converge (2026-11-16).
	++stats.solves;
	if (!junctionSettled(i, prev, 1.752 * kVT, 2.52e-9, r) && !junctionNewton(av, r, 2.52e-9, 1.752 * kVT, i))
		++stats.failures;
	return (v < 0 ? -i : i) / 2;
}

double Voice::Impl::step(Board &board, double audioIn, bool clkIn)
{
	const Controls &k = c;

	// ------------------------------------------------------------ clock and gate logic (env.md 2)
	const bool lfoSquare = lfo.pulse() > 0.5;
	// J7 plugged: the clock is the audio gate alone; else J3's cable, or with none the LFO's square, or it
	const bool clock = j.extAudio ? agate : ((j.clkIn ? clkIn : lfoSquare) || agate);
	board.setT1(clock);
	const bool p22 = board.gate();
	const bool gateDriver = k.repeat ? clock : p22;     // U114-10
	const double minusGate = gateDriver ? 0.0 : 5.0;    // U114-15, to AUTO glide
	bool envGate = k.drone ? true : gateDriver;
	// the 3310s trigger on TRIG's positive edge through C157
	bool trigEdge = false;
	const bool boardTrig = board.trig(); // P23 pulled low while true
	if (k.drone)
		trigEdge = !lastDrone;
	else if (k.repeat)
		trigEdge = clock && !lastClock;
	else
		trigEdge = lastBoardTrig && !boardTrig;
	lastDrone = k.drone;
	lastClock = clock;
	lastBoardTrig = boardTrig;
	// SEQ or ARP: GATE's rising edge resets the LFO through Q102 (lfo-mod.md 3)
	const bool lfoReset = (k.seq != SeqBank::Off || k.arp != Arp::Off) && gateDriver && !lastGateDriver;
	lastGateDriver = gateDriver;

	// ------------------------------------------------------------ DAC, glide, KYBD CV (glide-cv.md)
	const double vDac = board.dac() / 12.0; // AD558 trimmed by DAC SCALE: C3 - C0 = 3.000 V
	if (!vgSet) {
		vg = vDac;
		vgSet = true;
	}
	// AUTO glide's node N: C149 from S118 (-GATE in AUTO, +5 V in NORMAL); D112 clamps at +5.6 V
	{
		const double rBg = 13e3 * (100e3 * knob(k.glide)) / (13e3 + 100e3 * knob(k.glide) + 1e-9);
		const double sw = k.glideAuto ? minusGate : 5.0;
		vN += sw - lastMinusGate;
		lastMinusGate = sw;
		const double iN = (15 - vN) / 390e3 - vN / (160e3 + rBg);
		vN += iN * dt / 0.1e-6;
		static const double kD112 = 5.0 + diodeDrop(1e-6); // D112 at its clamp current
		vN = std::min(vN, kD112);
		const double vB = vN * rBg / (160e3 + rBg);
		// Q105/Q106: a PNP pair on R1164's 0.48 mA, Q106's base at ground
		const double d0 = std::clamp(vDac - vg, -0.6 * 40, 0.6 * 40);
		if (d0 != 0) { // (settled, vg is vDac exactly: nothing to slew)
			const double tail = (15 - 0.62) / 30e3;
			const double iAbc = tail / (1 + std::exp(std::clamp(vB / kVT, -40.0, 40.0)));
			// the OTA into C141, exactly: sinh(delta / 2V_T) decays as exp(-I_ABC t / (2 V_T C))
			const double v2 = 2 * kVT;
			const double s = std::sinh(std::clamp(d0 / v2, -300.0, 300.0)) * std::exp(-iAbc * dt / (v2 * 0.01e-6));
			vg = vDac - v2 * std::asinh(s);
		}
	}
	const double kybdCv = vg - 1.0; // U115-7 (BD CV)

	// ------------------------------------------------------------ LFO (lfo-mod.md 1, 2)
	{
		const Thev f = pot(15, 0, knob(k.lfoFreq));
		const double ic = f.v / (200e3 + f.r) + 15 / 820e3;
		if (ic != icL) {
			icL = ic;
			idealL = expoL.idealHz(ic);
		}
		lastIdealL = idealL;
		lfo.tick(expoL.hz(lastIdealL), 2.43 / 5.0, lfoReset ? 1e-9 : 0);
	}
	auto summer = [](bool sawOn, double saw, bool sqOn, double sq, bool triOn, double tri) {
		// U101-8 and U105-1 alike: the + input a passive sum (open switches leave their resistor
		// open), gain 2 or 3.18 with the triangle's leg on the - input
		const double g = (sawOn ? 1 / 100e3 : 0) + (sqOn ? 1 / 200e3 : 0) + 1 / 33e3;
		const double vp = ((sawOn ? saw / 100e3 : 0) + (sqOn ? sq / 200e3 : 0)) / g;
		const double t = triOn ? 1.0 : 0.0;
		return vp * (2 + 1.1786 * t) - t * (tri - 2.679);
	};
	const double lfoOut = summer(k.lfoSaw, 10 * lfo.saw(), k.lfoSquare, 13 * lfo.pulse(), k.lfoTri, 5 * lfo.tri());

	// ------------------------------------------------------------ envelopes (env.md 1)
	const double fEnv = envF.tick(envGate ? 5 : 0, trigEdge ? 5 : 0, -0.2632 * knob(k.filtA), -0.2381 * knob(k.filtD), -0.2632 * knob(k.filtR),
	                              5.0 * knob(k.filtS));
	const double aEnv = envA.tick(envGate ? 5 : 0, trigEdge ? 5 : 0, -0.2632 * knob(k.ampA), -0.2381 * knob(k.ampD), -0.2632 * knob(k.ampR),
	                              5.0 * knob(k.ampS));

	// ------------------------------------------------------------ OSC B (osc.md 3)
	// the OSC B summer's output feeds the mixer and the OSC B mod source: last sample's (it is a
	// source for its own FM through the mod buses)
	// modulation buses (lfo-mod.md 4): each AMOUNT wiper into a passive average of three 100k
	const double oscBOut = summer(k.oscBSaw, 10 * vcoB.saw(), k.oscBPulse, 13 * vcoB.pulse(), k.oscBTri, 5 * vcoB.tri());
	const Thev srcL = pot(lfoOut, 0, knob(k.modLfoAmt)), srcF = pot(fEnv, 0, knob(k.modFiltEnvAmt)), srcB = pot(oscBOut, 0, knob(k.modOscBAmt));
	auto busNode = [&](Route want) {
		double s = 0, g = 0;
		for (auto [src, route] : {std::pair{srcL, k.routeLfo}, std::pair{srcF, k.routeFiltEnv}, std::pair{srcB, k.routeOscB}}) {
			const double r = route == want ? 100e3 + src.r : 100e3;
			s += route == want ? src.v / r : 0;
			g += 1 / r;
		}
		return s / g;
	};
	const double wheelBus = rails(busNode(Route::Wheel) * (1 + 220.0 / 43), -13.5, 13.5) * std::clamp(w.mod, 0.0, 1.0);
	const double directBus = rails(busNode(Route::Direct) * 2, -13.5, 13.5);
	auto dest = [&](Dest d) { return d == Dest::Wheel ? wheelBus : d == Dest::Direct ? directBus : 0.0; };

	const double tune = pot(15, 0, knob(k.masterTune)).v / 4.7e6;
	if (!(w.pitch == wheelPitch)) { // solved again only when the wheel moves
		wheelI = pitchWheelCurrent();
		wheelPitch = w.pitch;
	}
	{
		const double x = knob(k.oscBFreq);
		double iFreq;
		if (!k.oscBLoFreq)
			iFreq = 15 / (300e3 + (1 - x) * 100e3);
		else {
			const double up = (1 - x) * 100e3, down = x * 100e3 + 47e3;
			const double v = (15 * down - 15 * up) / (up + down), r = up * down / (up + down);
			iFreq = v / (300e3 + r);
		}
		const double ic = 15 / 820e3 + iFreq + offsetB + tune + k.oscBOctave * 10e-6 + wheelI + (k.oscBKybd ? kybdCv / 100e3 : 0) +
		                  dest(k.destOscBFreq) / 100e3 + expoB.hfCurrent(lastIdealB);
		if (ic != icB) {
			icB = ic;
			idealB = expoB.idealHz(ic);
		}
		lastIdealB = idealB * driftB;
		const Thev pw = pot(-5, 0, knob(k.oscBPw));
		const double vpw = pwB.tick(-kRpw / 100e3 * (100e3 * pw.v / (100e3 + pw.r) + dest(k.destOscBPw)));
		vcoB.tick(expoB.hz(lastIdealB), std::clamp(vpw, -1.0, 6.0) / 5.0);
		probe.pwB = vpw / 5.0;
	}

	// ------------------------------------------------------------ OSC A (osc.md 1, 4, 5)
	{
		const Thev f = pot(15, 0, knob(k.oscAFreq));
		const double ic = 15 / 270e3 + f.v / (1.2e6 + f.r) + offsetA + tune + k.oscAOctave * 10e-6 + wheelI + kybdCv / 100e3 +
		                  dest(k.destOscAFreq) / 100e3 + expoA.hfCurrent(lastIdealA);
		if (ic != icA) {
			icA = ic;
			idealA = expoA.idealHz(ic);
		}
		lastIdealA = idealA * driftA;
		const Thev pw = pot(-5, 0, knob(k.oscAPw));
		const double vpw = pwA.tick(-kRpw / 100e3 * (100e3 * pw.v / (100e3 + pw.r) + dest(k.destOscAPw)));
		// SYNC: OSC B's falling saw edge resets OSC A through C122 and Q101
		vcoA.tick(expoA.hz(lastIdealA), std::clamp(vpw, -1.0, 6.0) / 5.0, k.oscASync ? vcoB.wrapFrac() : 0);
		probe.pwA = vpw / 5.0;
	}
	// U105-7: 0.625 saw + 0.375 PA (PA: +3.67 V high, -8.33 V low through R168/R177)
	const double pa = vcoA.pulse() * 3.67 + (1 - vcoA.pulse()) * -8.33;
	const double oscAOut = (k.oscASaw ? 0.625 * 10 * vcoA.saw() : 0) + (k.oscAPulse ? 0.375 * pa : 0);

	// ------------------------------------------------------------ noise, AUDIO IN, preamp (mixer-noise.md)
	// U107-14 (x3 included); not drawn while nothing can hear it (MIX NOISE at 0, nothing in AUDIO IN)
	const double junction = k.mixNoise > 0 || j.extAudio ? noiseSigma * noise.gauss() : 0.0;
	const double top = j.extAudio ? audioIn : junction;
	const Thev nw = pot(top, 0, knob(k.mixNoise));
	// C137 into R1127 (15.9 Hz), U108-1; at rest with nothing in, exact zeros: skipped
	double u108 = 0;
	if (nw.v != 0 || c137.y != 0 || !preamp.atRest()) {
		const double hp = nw.v - c137.tick(nw.v);
		u108 = rails(preamp.tick(hp), -13.2, 13.2, 0.4);
	}
	// the envelope follower and AGATE (5.1, 5.2)
	{
		const double rect = u108 > 0 ? 2.0 * std::max(0.0, u108 - 0.6) : 2.13 * std::max(0.0, -u108 - 0.6);
		follower = std::max(rect, follower * followerDecay);
		if (j.extAudio)
			agate = agate ? follower > 0.21 : follower > 1.31;
		else
			agate = false;
	}

	// ------------------------------------------------------------ mixer into IN A, the VCF (vcf.md)
	const Thev ma = pot(oscAOut, 0, knob(k.mixA)), mb = pot(oscBOut, 0, knob(k.mixB));
	const double ra = 150e3 + ma.r, rb = 120e3 + mb.r;
	const double sIn = ma.v / ra + mb.v / rb + u108 / 220e3 + vcfNoiseAmps * vcfNoise.white();
	const double gIn = 1 / ra + 1 / rb + 1 / 220e3;
	double iCut = 0;
	{
		const Thev co = pot(15, 0, knob(k.cutoff));
		iCut += co.v / (100e3 + co.r);
		const Thev kb = pot(kybdCv, 0, knob(k.filtKbdAmt));
		iCut += kb.v / (75e3 + kb.r);
		const Thev en = pot(fEnv, 0, knob(k.filtEnvAmt));
		iCut += en.v / (47e3 + en.r);
		iCut += dest(k.destFilter) / 39e3;
		iCut += -15 / 200e3;
	}
	const double v12 = rails(-2e3 * iCut, -13.5, 13.5);
	const Thev res = pot(15, 0, knob(k.resonance));
	const double iCr = res.v / (200e3 + res.r);
	const double vcaIn = vcf.tick(sIn, gIn, v12, iCr);

	// ------------------------------------------------------------ VCA, output (vca-output.md)
	const double v14 = 1.0213 * knob(k.volume) * aEnv + 0.319;
	double iAbc = 0;
	if (v14 > 0.3 && v14 == lastV14)
		iAbc = lastIAbc; // a steady envelope: the same junction
	else if (v14 > 0.3) {
		iAbc = std::max(0.0, (v14 - 0.62) / 3.9e3);
		double prev = iAbc;
		for (int it = 0; it < 4; ++it) {
			prev = iAbc;
			iAbc = std::max(0.0, (v14 - kVT * std::log(std::max(iAbc, 1e-18) / 1e-15 + 1)) / 3.9e3); // 2N4250: I_S 1 fA [I]
		}
		// Four passes settle only above about 2.7 V at U115-14, and under 0.62 V (I_ABC under 8 uA,
		// the last 40 dB of every release) they don't converge at all: they used to end on 0,
		// cutting each release off about 40 dB down, the gain up to 2.6 dB short just above
		// (2026-11-16).
		++stats.solves;
		if (!junctionSettled(iAbc, prev, kVT, 1e-15, 3.9e3) && !junctionNewton(v14, 3.9e3, 1e-15, kVT, iAbc))
			++stats.failures;
		lastV14 = v14;
		lastIAbc = iAbc;
	}
	const double iOut = Ota3280::out(vcaIn / 40e3, ota3280Id, iAbc);
	const double out = rails(10e3 * iOut, -13.0, 13.0, 0.4);

	probe.cv = kybdCv;
	probe.oscAHz = expoA.hz(lastIdealA);
	probe.oscBHz = expoB.hz(lastIdealB);
	probe.filtEnv = fEnv;
	probe.ampEnv = aEnv;
	probe.lfo = lfoOut;
	probe.lfoHz = expoL.hz(lastIdealL);
	probe.glide = vg;
	probe.v12 = v12;
	probe.iCr = iCr;
	probe.vcaIn = vcaIn;
	return out;
}

Voice::Voice() : m(std::make_unique<Impl>())
{
	prepare(48000);
}
Voice::~Voice() = default;

void Voice::prepare(double hostRate)
{
	auto &s = *m;
	s.hostRate = hostRate;
	s.rate = hostRate * (1 << kStages);
	s.dt = 1 / s.rate;
	s.stats = {};
	s.wheelPitch = std::nan(""); // solved (and counted) again
	s.dec.setStages(kStages);
	for (auto *v : {&s.vcoA, &s.vcoB, &s.lfo})
		v->prepare(s.rate);
	s.vcf.prepare(s.rate);
	s.envF.prepare(s.rate);
	s.envA.prepare(s.rate);
	s.pwA.set(1 / (2 * kPi * kRpw * 1e-9), s.rate);
	s.pwB.set(1 / (2 * kPi * kRpw * 1e-9), s.rate);
	s.c137.set(1 / (2 * kPi * 1e6 * 0.01e-6), s.rate);
	s.vcfNoiseAmps = s.vcfNoiseOn ? 16e-12 * std::sqrt(s.rate / 2) : 0.0;
	s.noiseSigma = s.noiseDensity * std::sqrt(s.rate / 2);
	s.followerDecay = std::exp(-s.dt / (3.9e6 * 0.01e-6));
	// U108-1: 1 + Zf/Zg with Zf = 1M || 10 pF (the 2.7k matters only far above audio) and Zg =
	// 4.7k + 1.1 uF: H(s) = 1 + R1 C s / ((1 + R1 C1 s)(1 + R2 C s))
	{
		const double R1 = 1e6, C1 = 10e-12, R2 = 4.7e3, C = 1.1e-6;
		// numerator (1 + R1 C1 s)(1 + R2 C s) + R1 C s ; denominator (1 + R1 C1 s)(1 + R2 C s)
		const double a0 = 1, a1 = R1 * C1 + R2 * C, a2 = R1 * C1 * R2 * C;
		s.preamp.design(a0, a1 + R1 * C, a2, a0, a1, a2, s.rate);
	}
	s.calibrate();
	reset();
}

double Voice::Impl::restSIn() const
{
	const auto &k = c;
	auto summerMean = [](bool sawOn, double saw, bool sqOn, double sq, bool triOn, double tri) {
		const double g = (sawOn ? 1 / 100e3 : 0) + (sqOn ? 1 / 200e3 : 0) + 1 / 33e3;
		const double vp = ((sawOn ? saw / 100e3 : 0) + (sqOn ? sq / 200e3 : 0)) / g;
		const double t = triOn ? 1.0 : 0.0;
		return vp * (2 + 1.1786 * t) - t * (tri - 2.679);
	};
	auto width = [&](double dial) {
		const Thev pw = pot(-5, 0, knob(dial));
		return std::clamp(std::clamp(-kRpw / 100e3 * (100e3 * pw.v / (100e3 + pw.r)), -1.0, 6.0) / 5.0, 0.0, 1.0);
	};
	const double wB = width(k.oscBPw), wA = width(k.oscAPw);
	const double bMean = summerMean(k.oscBSaw, 10 * 0.5, k.oscBPulse, 13 * wB, k.oscBTri, 5 * 0.5);
	double sawA = 0.5, pulseA = wA;
	const double fA = lastIdealA, fB = lastIdealB;
	if (k.oscASync && fA > 0 && fB > 0) {
		// OSC B's wrap resets OSC A: n whole ramps and one to phase f each of B's periods
		const double r = fA / fB, n = std::floor(r), f = r - n;
		sawA = (n * 0.5 + f * f / 2) / r;
		pulseA = (n * wA + std::min(f, wA)) / r;
	}
	const double aMean = (k.oscASaw ? 0.625 * 10 * sawA : 0) + (k.oscAPulse ? 0.375 * (pulseA * 3.67 + (1 - pulseA) * -8.33) : 0);
	const Thev ma = pot(aMean, 0, knob(k.mixA)), mb = pot(bMean, 0, knob(k.mixB));
	return ma.v / (150e3 + ma.r) + mb.v / (120e3 + mb.r);
}

void Voice::reset()
{
	auto &s = *m;
	s.vcoA.reset(0);
	s.vcoB.reset(0.37); // not in step: they run free
	s.lfo.reset(0);
	{
		// the filter from its DC point with the mixer's resistors as the knobs leave them and the
		// oscillators' average in (restSIn; pin 12's part is solved at the first sample)
		const Thev ma = pot(0, 0, knob(s.c.mixA)), mb = pot(0, 0, knob(s.c.mixB));
		s.vcf.reset(s.restSIn(), 1 / (150e3 + ma.r) + 1 / (120e3 + mb.r) + 1 / 220e3);
	}
	s.envF.reset();
	s.envA.reset();
	s.dec.reset();
	s.preamp.reset();
	s.c137.y = 0;
	s.pwA.y = s.pwB.y = 0;
	s.vgSet = false;
	s.vN = 4.3;
	s.lastMinusGate = 5;
	s.follower = 0;
	s.agate = false;
	s.lastEnvTrigLine = s.lastClock = s.lastDrone = s.lastBoardTrig = s.lastGateDriver = false;
	s.noise.seed(0x5eed ^ s.seed);
	s.vcfNoise.seed(0x3320 ^ s.seed);
	s.lastOut = 0;
	s.icA = s.icB = s.icL = -1; // (the caches: computed afresh)
	s.lastV14 = -1;
	s.quietCount = 0;
}

void Voice::sleep()
{
	const Env3310 envF = m->envF;
	reset();
	m->envF = envF;
}

void Voice::slept(double seconds) { m->envF.skipRelease(seconds, -0.2632 * knob(m->c.filtR)); }

void Voice::setControls(const Controls &c) { m->c = c; }
void Voice::setWheels(const Wheels &w) { m->w = w; }
void Voice::setJacks(const Jacks &j) { m->j = j; }
void Voice::setSeed(uint64_t seed)
{
	m->seed = seed;
	m->noise.seed(0x5eed ^ seed);
	m->vcfNoise.seed(0x3320 ^ seed);
}
void Voice::setFilterNoise(bool on)
{
	m->vcfNoiseOn = on;
	m->vcfNoiseAmps = on ? 16e-12 * std::sqrt(m->rate / 2) : 0.0;
}
void Voice::setDrift(double centsA, double centsB, double kelvin)
{
	m->driftA = std::exp2(centsA / 1200);
	m->driftB = std::exp2(centsB / 1200);
	m->vcf.setTemperature(kelvin);
}

float Voice::tick(Board &board, double audioIn, bool clkIn)
{
	auto &s = *m;
	const int n = 1 << kStages;
	for (int i = 0; i < n; ++i)
		s.block[i] = float(s.step(board, audioIn, clkIn));
	const double y = s.dec.process(s.block);
	s.lastOut = y;
	if (std::fabs(y * kOutputScale) < 1e-6 && s.envA.phase() == Env3310::Phase::Idle)
		++s.quietCount;
	else
		s.quietCount = 0;
	return float(y * kOutputScale);
}

bool Voice::quiet() const { return m->quietCount > 64 && !m->c.drone && !m->c.repeat; }
double Voice::latencySamples() const { return m->dec.latency(); }
Voice::Probe Voice::probe() const
{
	Probe p = m->probe;
	p.solver = m->stats;
	p.cutoffHz = m->vcf.poleHz(p.v12); // here, not every sample
	p.solver += m->vcf.stats();
	return p;
}

} // namespace proone
