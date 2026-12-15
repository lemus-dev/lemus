// la2afit: fits the T4 cell's constants (core/t4.h) and the recordings' input level to the SignalTrain
// LA-2A excerpts (tools/fit/extract.py; PEAK REDUCTION's taper is measured apart since round 8,
// knob.py): the whole circuit runs each excerpt, and the error is the output's 10 ms envelope against
// the real unit's, in dB, over the scored part (the pre-roll warms the cell's memory up on the audio
// before it), plus the 5 ms frames after each onset (the attack), the gain's movement from hit to hit,
// the manuals' release and Moore's low-frequency distortion. The unit's GAIN knob
// and its interface's levels aren't given: GAIN is set from the PEAK REDUCTION 0 file's gain, the
// output's level from the excerpts with no reduction, and the input's level is fitted (the side
// chain's clipping makes it show: a hit needs headroom over the level the cell settles at).
//
//   la2afit [--manifest FILE] [--modes 1] [--peaks 40,55,70,85,100] [--threads N] [--iters N]
//           [--start FILE] [--save FILE] [--report] [--offset DB|fit] [--release-weight W] [--half LO,HI]
//           [--fast-weight W] [--el-charge-held] [--gamma G] [--b-max B] [--lf-weight W] [--hf-held]
//
// The error also counts the gain's movement from hit to hit (--fast-weight, below), and the release's
// time to half outside 40-80 ms (--half). --gamma G holds the photocell's law at n^G and --b-max B lets
// the light law's b past 63: trials (improvements.md, Tried and dropped).
// --start/--save: the constants as name=value lines (T4Params' names, level, r3, and net.<param> for
// the netlist's .params: PEAK REDUCTION's taper, px0..ps2, measured apart by knob.py). --report:
// the error per excerpt with the starting constants (the shipped ones without --start), no fit.
#include "la2a/core/unit.h"
#include "../la2arender/wav.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

struct Job {
	int mode = 1, peak = 0;
	size_t preroll = 0;
	std::vector<double> in, target;
	std::vector<double> targetDb; // the target's frames in dB (scored part)
	std::vector<size_t> onsets;     // the input's sudden steps (samples, scored part)
	std::vector<double> onsetDb;    // the target's 5 ms frames after each, kOnsetFrames per onset
	std::vector<double> profileDb;  // the target's 5 ms frames around each, kProfileFrames per onset (the report's)
	std::vector<double> fineDb;     // the target's 5 ms frames over the scored part (the gain's fast movement)
	std::string name;
};

constexpr size_t kFrame = 441; // 10 ms at 44.1 kHz
constexpr double kFloorDb = -45; // under it the real unit's own noise floor shows (its incoherent part is -42.6 dBFS over the PEAK REDUCTION 0 file)

// The frames' levels after a 100 Hz high-pass (second-order Butterworth, the same for both sides):
// the stimulus has infrasonic content and DC, and a 10 ms frame of a 20 Hz wave reads the low end's
// phase (the unit's coupling capacitors and transformers lead it by 23 degrees at 20 Hz), which isn't
// the cell. The response itself is fitted from the PEAK REDUCTION 0 files apart.
std::vector<double> highPass(const std::vector<double> &in)
{
	const double w = std::tan(M_PI * 100 / 44100), q = 1 / std::sqrt(2.0), n = 1 / (1 + w / q + w * w);
	const double b0 = n, b1 = -2 * n, b2 = n, a1 = 2 * (w * w - 1) * n, a2 = (1 - w / q + w * w) * n;
	std::vector<double> x(in.size());
	double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
	for (size_t i = 0; i < in.size(); ++i) {
		const double y = b0 * in[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
		x2 = x1;
		x1 = in[i];
		y2 = y1;
		y1 = y;
		x[i] = y;
	}
	return x;
}

double levelDb(const std::vector<double> &x, size_t from, size_t n)
{
	double s = 0;
	for (size_t k = 0; k < n; ++k)
		s += x[from + k] * x[from + k];
	return 10 * std::log10(s / double(n) + 1e-14);
}

std::vector<double> framesDb(const std::vector<double> &hp, size_t from, size_t frame = kFrame)
{
	std::vector<double> f;
	for (size_t i = from; i + frame <= hp.size(); i += frame)
		f.push_back(levelDb(hp, i, frame));
	return f;
}

// The gain's fast movement: ours minus the real unit's in 5 ms frames, less that difference's own
// 100 ms average, so a slow level error doesn't count and a gain that doesn't follow each hit of a
// roll (down on the hit, back up between) does. Its mean square, over frames whose window is all
// above the floor; --fast-weight W weighs it in the error (4 since round 7; 0: off, as rounds 1-6).
constexpr size_t kFineFrame = 220, kFineAverage = 20;
double g_fastWeight = 4;

std::pair<double, long> fastError(const std::vector<double> &model, const std::vector<double> &target)
{
	const size_t n = std::min(model.size(), target.size());
	double e = 0;
	long c = 0;
	for (size_t i = kFineAverage / 2; i + kFineAverage / 2 < n; ++i) {
		double mean = 0;
		bool ok = true;
		for (size_t k = i - kFineAverage / 2; k < i + kFineAverage / 2; ++k) {
			ok = ok && target[k] > kFloorDb;
			mean += model[k] - target[k];
		}
		if (!ok)
			continue;
		const double d = model[i] - target[i] - mean / kFineAverage;
		e += d * d;
		++c;
	}
	return {e, c};
}

// The attack: a 10 ms frame hides how fast the cell clamps a sudden step (a kick after a quieter
// passage: the real unit takes it down within 5 ms, round 4's constants in about 80 ms). Onsets are
// where the input's 5 ms level jumps 12 dB over the 20 ms before it, above -30 dBFS, 250 ms apart;
// each is scored over the 80 ms after it in 5 ms frames.
constexpr size_t kOnsetFrame = 220, kOnsetFrames = 16;
constexpr double kOnsetWeight = 1.0; // the onsets' mean square counts as much as the envelopes'

std::vector<size_t> findOnsets(const std::vector<double> &hpIn, size_t from)
{
	std::vector<size_t> on;
	const size_t w = kOnsetFrame, span = kOnsetFrame * kOnsetFrames;
	size_t last = 0;
	for (size_t a = std::max(from, 4 * w); a + span <= hpIn.size(); a += w) {
		if (!on.empty() && a - last < 11025)
			continue;
		const double now = levelDb(hpIn, a, w), before = levelDb(hpIn, a - 4 * w, 4 * w);
		if (now > -30 && now - before >= 12) {
			on.push_back(a);
			last = a;
		}
	}
	return on;
}

std::vector<double> onsetFramesDb(const std::vector<double> &hp, const std::vector<size_t> &onsets)
{
	std::vector<double> f;
	for (size_t a : onsets)
		for (size_t k = 0; k < kOnsetFrames; ++k)
			f.push_back(levelDb(hp, a + k * kOnsetFrame, kOnsetFrame));
	return f;
}

// The report's view of the same onsets: from 20 ms before each to 200 ms after, ours minus the real
// unit's per 5 ms frame, averaged over the onsets (the fit scores the first 80 ms after).
constexpr size_t kProfileBefore = 4, kProfileFrames = 44;

std::vector<double> profileFramesDb(const std::vector<double> &hp, const std::vector<size_t> &onsets)
{
	std::vector<double> f;
	for (size_t a : onsets)
		for (size_t k = 0; k < kProfileFrames; ++k) {
			const size_t at = a + k * kOnsetFrame - kProfileBefore * kOnsetFrame;
			f.push_back(at + kOnsetFrame <= hp.size() ? levelDb(hp, at, kOnsetFrame) : -200.0);
		}
	return f;
}

// The fitted constants: bEl, kGen, tauFree, kTrap, tauTrap, gLit, gamma, tauPhosphor, (x[8], not
// fitted since round 8: PEAK REDUCTION's taper is measured, knob.py), kBi in log (all positive), then
// the recordings' input level in tens of dB, the EL panel's low corner in log and its depth, and the
// panel's charge rate in log (0: off).
// x[14], x[15]: the panel's brightening above its shelf (t4.h, elHfCornerHz in log, 0 off; elHfGain),
// fitted since round 9 (--hf-held holds them at the start's).
constexpr int kN = 16;

struct Fit {
	la2a::T4Params t4;
	std::map<std::string, double> net; // the netlist's .params overridden (--start's net. lines; none: the netlist's)
	double r3 = 1;             // R3 STEREO ADJ., rotation (not fitted: --start's r3= line, for trials)
	double level = 3.73043;    // the recordings' input level: 0 dBFS in dBu (SignalTrain doesn't give it; round 9's fit)
};

// --gamma G holds the photocell's conductance law at n^G (G 1: conductance in proportion to the free
// carriers, so the steady state's light law comes from the recombination alone); 0 fits it.
double g_gamma = 0;
// --b-max B lets the light law's b past Sylvania's 63 (a trial: another panel, or the panel's drive scaled).
double g_bMax = 63;
// The panel's charge (t4.h, elCharge) is fitted too, x[13] its log (a start without it stays off);
// --el-charge-held holds it at the start's.
bool g_elCharge = true;
bool g_hf = true;
// --start's net. lines: every trial runs with them.
std::map<std::string, double> g_net;

Fit toParams(const std::vector<double> &x, double r3 = 1)
{
	Fit f;
	f.r3 = r3;
	f.net = g_net;
	la2a::T4Params &p = f.t4;
	// The two constants with published ranges are held to them, or the fit trades them against the
	// recordings' level, which nothing else pins: the light law's b to Sylvania's curves (50-63 sqrt(V))
	// and the photocell's gamma to Clairex's CdS (0.55-0.9; research.md).
	p.bEl = std::clamp(std::exp(x[0]), 50.0, g_bMax);
	p.kGen = std::exp(x[1]);
	p.tauFree = std::exp(x[2]);
	p.kTrap = std::exp(x[3]);
	p.tauTrap = std::exp(x[4]);
	p.gLit = std::exp(x[5]);
	p.gamma = g_gamma > 0 ? g_gamma : std::clamp(std::exp(x[6]), 0.55, 0.9);
	p.tauPhosphor = std::exp(x[7]);
	p.kBi = std::exp(x[9]);
	f.level = std::clamp(10 * x[10], -12.0, 24.0);
	p.elCornerHz = std::clamp(std::exp(x[11]), 20.0, 2000.0);
	p.elLowDepth = std::clamp(x[12], 0.0, 0.9);
	p.elCharge = x[13] > 0 ? std::exp(x[13]) : 0; // log volts a second; 0 (off) stays off
	p.elHfCornerHz = x[14] > 0 ? std::clamp(std::exp(x[14]), 300.0, 15000.0) : 0;
	p.elHfGain = std::clamp(x[15], 0.0, 4.0);
	return f;
}

std::vector<double> fromParams(const Fit &f)
{
	const auto &p = f.t4;
	return {std::log(p.bEl), std::log(p.kGen), std::log(p.tauFree), std::log(p.kTrap), std::log(p.tauTrap), std::log(p.gLit),
	        std::log(p.gamma), std::log(p.tauPhosphor), 0.0, std::log(std::max(p.kBi, 1e-3)), f.level / 10,
	        std::log(std::max(p.elCornerHz, 20.0)), p.elLowDepth, p.elCharge > 1 ? std::log(p.elCharge) : 0.0,
	        p.elHfCornerHz > 1 ? std::log(p.elHfCornerHz) : 0.0, p.elHfGain};
}

void writeParams(const std::string &path, const Fit &f)
{
	const auto &p = f.t4;
	std::ofstream o(path);
	for (const auto &[k, v] : f.net)
		o << "net." << k << "=" << v << "\n";
	o << "kBi=" << p.kBi << "\nr3=" << f.r3 << "\nlevel=" << f.level << "\n";
	o << "bEl=" << p.bEl << "\nkGen=" << p.kGen << "\ntauFree=" << p.tauFree << "\nkTrap=" << p.kTrap << "\ntauTrap=" << p.tauTrap
	  << "\ngLit=" << p.gLit << "\ngamma=" << p.gamma << "\ntauPhosphor=" << p.tauPhosphor << "\ngDark=" << p.gDark
	  << "\nelCornerHz=" << p.elCornerHz << "\nelLowDepth=" << p.elLowDepth << "\nelCharge=" << p.elCharge
	  << "\nelHfCornerHz=" << p.elHfCornerHz << "\nelHfGain=" << p.elHfGain << "\n";
}

Fit readParams(const std::string &path)
{
	Fit f;
	la2a::T4Params &p = f.t4;
	std::ifstream in(path);
	std::string line;
	while (std::getline(in, line)) {
		const auto eq = line.find('=');
		if (eq == std::string::npos)
			continue;
		const std::string k = line.substr(0, eq);
		const double v = std::atof(line.substr(eq + 1).c_str());
		if (k == "bEl") p.bEl = v;
		else if (k == "kGen") p.kGen = v;
		else if (k == "tauFree") p.tauFree = v;
		else if (k == "kTrap") p.kTrap = v;
		else if (k == "tauTrap") p.tauTrap = v;
		else if (k == "gLit") p.gLit = v;
		else if (k == "gamma") p.gamma = v;
		else if (k == "tauPhosphor") p.tauPhosphor = v;
		else if (k == "elCornerHz") p.elCornerHz = v;
		else if (k == "elLowDepth") p.elLowDepth = v;
		else if (k == "elCharge") p.elCharge = v;
		else if (k == "elHfCornerHz") p.elHfCornerHz = v;
		else if (k == "elHfGain") p.elHfGain = v;
		else if (k == "gDark") p.gDark = v;
		else if (k.rfind("net.", 0) == 0) f.net[k.substr(4)] = v;
		// ptaper= (rounds 5-7's log law) is ignored: the netlist's taper is the measured one now
		else if (k == "kBi") p.kBi = v;
		else if (k == "r3") f.r3 = v;
		else if (k == "level") f.level = v;
	}
	return f;
}

// One excerpt through the model: its frames in dB (scored part), and its onsets' frames.
struct Run {
	std::vector<double> frames, onsets, profile, fine;
};

Run run(const Job &j, const Fit &f)
{
	const auto &p = f.t4;
	la2a::Unit u(f.net);
	la2a::Controls c;
	// GAIN where the unit's overall gain is SignalTrain's: their PEAK REDUCTION 0 file runs at +0.69 dB
	// at 1 kHz, flat (research.md), and the model at full GAIN gives +35.9 dB, so R1's wiper at 10^(-35.2
	// / 20) = 0.0174 of its track: 0.3193 of its rotation on the netlist's log law (gtaper 0.0547704 at
	// half rotation).
	c.gain = 0.3193;
	c.peak = j.peak / 100.0;
	c.compress = j.mode == 0;
	c.stereo = f.r3;
	u.setControls(c);
	u.setT4(p);
	u.setLevelDbu(f.level);
	u.prepare(44100, 1);
	std::vector<double> y(j.in.size());
	for (size_t i = 0; i < j.in.size(); ++i)
		y[i] = u.processSample(j.in[i]);
	const auto hp = highPass(y);
	return {framesDb(hp, j.preroll), onsetFramesDb(hp, j.onsets), profileFramesDb(hp, j.onsets), framesDb(hp, j.preroll, kFineFrame)};
}

// The manual's release (page 2): about 60 ms to half, 0.5-5 s to complete; Moore's six units settled
// in 0.45-1.67 s. A 1 kHz tone a second at -15 dBFS, then 30 dB lower, at PEAK REDUCTION 70 and 100:
// the times the reduction (dB, 5 ms frames, the crossing interpolated) takes to fall to half and to a
// tenth.
struct Release {
	double drop = 0, half = 0, tenth = 0;
};

Release release(const Fit &f, double peak)
{
	la2a::Unit u(f.net);
	la2a::Controls c;
	c.gain = 0.4158; // about +7 dB: the burst leaves at about +10 dBu, the unit's nominal, where the output stage is linear
	c.peak = peak;
	c.stereo = f.r3;
	u.setControls(c);
	u.setT4(f.t4);
	u.prepare(44100, 1);
	const size_t n = 4 * 44100, frame = 220;
	std::vector<double> gainDb;
	double si = 0, so = 0;
	for (size_t i = 0; i < n; ++i) {
		const double amp = i < 44100 ? std::pow(10.0, -15 / 20.0) : std::pow(10.0, -45 / 20.0);
		const double x = amp * std::sin(2 * M_PI * 1000 * double(i) / 44100);
		const double y = u.processSample(x);
		si += x * x;
		so += y * y;
		if ((i + 1) % frame == 0) {
			gainDb.push_back(10 * std::log10((so + 1e-30) / (si + 1e-30)));
			si = so = 0;
		}
	}
	double end = 0;
	for (size_t k = gainDb.size() - 40; k < gainDb.size(); ++k)
		end += gainDb[k] / 40;
	const size_t k0 = 44100 / frame + 1;
	Release r;
	r.drop = end - gainDb[k0 - 4];
	auto when = [&](double frac) {
		// frame k0 is the first after the drop; its centre is half a frame in
		const double line = r.drop * frac;
		double prev = r.drop;
		for (size_t k = k0; k < gainDb.size(); ++k) {
			const double left = end - gainDb[k];
			if (left <= line) {
				const double t = k == k0 ? 0.0 : (prev - line) / std::max(prev - left, 1e-9);
				return (double(k - k0) - 1 + t + 0.5) * frame / 44100 + (k == k0 ? 0.5 * frame / 44100 : 0.0);
			}
			prev = left;
		}
		return 3.0;
	};
	r.half = when(0.5);
	r.tenth = when(0.1);
	return r;
}

// Moore 2025's distortion at 63 Hz, +4 dBu in, 6 dB of reduction (Table 2): the side chain's ripple
// getting through the cell. His three UA reissues (units 1, 3, 5; SignalTrain's unit is one): 2nd
// harmonic -47.3, -59.4, -71.3 dBc, 3rd -31.7, -32.1, -34.0 dBc (the three Teletronix units: 2nd
// -55.4 to -81.2). PEAK REDUCTION where the model reduces the tone 6 dB, by bisection.
struct LfDistortion {
	double h2 = 0, h3 = 0, peak = 0, drop = 0;
};

LfDistortion lfDistortion(const Fit &f)
{
	const double amp = std::pow(10.0, -14 / 20.0), w = 2 * M_PI * 63 / 44100;
	auto tone = [&](double peak, double seconds, double *h1, double *h2, double *h3) {
		la2a::Unit u(f.net);
		la2a::Controls c;
		c.gain = 0.2855;
		c.peak = peak;
		c.stereo = f.r3;
		u.setControls(c);
		u.setT4(f.t4);
		u.prepare(44100, 1);
		const size_t n = size_t(seconds * 44100), from = n - 44100; // the last second: 63 whole cycles
		double re[4] = {}, im[4] = {};
		for (size_t i = 0; i < n; ++i) {
			const double y = u.processSample(amp * std::sin(w * double(i)));
			if (i >= from)
				for (int h = 1; h <= 3; ++h) {
					re[h] += y * std::cos(h * w * double(i));
					im[h] += y * std::sin(h * w * double(i));
				}
		}
		*h1 = std::hypot(re[1], im[1]) + 1e-30;
		if (h2)
			*h2 = std::hypot(re[2], im[2]) + 1e-30;
		if (h3)
			*h3 = std::hypot(re[3], im[3]) + 1e-30;
	};
	double ref = 0, h1 = 0, h2 = 0, h3 = 0;
	tone(0, 1.5, &ref, nullptr, nullptr);
	double lo = 0, hi = 1;
	for (int k = 0; k < 7; ++k) {
		const double mid = 0.5 * (lo + hi);
		tone(mid, 1.5, &h1, nullptr, nullptr);
		(20 * std::log10(ref / h1) < 6 ? lo : hi) = mid;
	}
	LfDistortion d;
	d.peak = 0.5 * (lo + hi);
	tone(d.peak, 2.5, &h1, &h2, &h3);
	d.drop = 20 * std::log10(ref / h1);
	d.h2 = 20 * std::log10(h2 / h1);
	d.h3 = 20 * std::log10(h3 / h1);
	return d;
}

// --lf-weight W: the 63 Hz distortion's weight in the error (1; 0 leaves it out, for trials).
double g_lfWeight = 1;

double lfPenalty(const LfDistortion &d)
{
	auto over = [](double x, double limit) { return std::max(0.0, x - limit); };
	return g_lfWeight * 0.15 * (over(d.h2, -47.3) * over(d.h2, -47.3) + over(d.h3, -31.7) * over(d.h3, -31.7));
}

// Its penalty, in dB^2 (the envelopes' units): a factor of e off the target counts as 4 dB rms. The
// time to half may be anywhere in UA's reissue manual's 40-80 ms (the Teletronix manual's
// "approximately 0.06" is inside it), penalised only outside it; --half LO,HI another range (--half
// 0.06: rounds 1-6's single figure).
double g_halfLo = 0.04, g_halfHi = 0.08;

double releasePenalty(const Release &r)
{
	auto sq = [](double x) { return x * x; };
	const double half = std::max(r.half, 0.005);
	double p = half < g_halfLo ? 16 * sq(std::log(half / g_halfLo)) : half > g_halfHi ? 16 * sq(std::log(half / g_halfHi)) : 0;
	if (r.tenth < 0.5)
		p += 16 * sq(std::log(std::max(r.tenth, 0.005) / 0.5));
	if (r.tenth > 1.67)
		p += 16 * sq(std::log(r.tenth / 1.67));
	if (r.drop < 3)
		p += 16; // the tone must be reduced at all
	return p;
}

struct Result {
	double loss = 0;
	double onsetLoss = 0;
	long onsetCount = 0;
	double fastLoss = 0; // the gain's fast movement, mean square (dB^2)
	long fastCount = 0;
	double penalty = 0;
	Release rel70, rel100;
	LfDistortion lf;
	std::map<int, double> offset;            // per mode, dB
	std::vector<double> perJob;              // rms dB error per job
	std::vector<double> perJobOnset;         // rms dB error over the onsets' frames, per job
	std::map<int, std::vector<double>> profile; // per PEAK REDUCTION: ours minus real per frame around the onsets, mean
};

// The output's level against the model's is fixed, at what the excerpts with no reduction give
// (--peaks 0 --offset fit: -0.46 dB). Fitted over the others (--offset fit) it also takes up any mean
// error in the reduction, which is how rounds 1-4 ran. --release-weight: the weight of the manual's
// release in the error (1; 0 leaves it out).
double g_fixedOffset = -0.46, g_releaseWeight = 1;

Result evaluate(const std::vector<Job> &jobs, const Fit &p, int threads)
{
	std::vector<Run> model(jobs.size());
	std::atomic<size_t> next{0};
	std::vector<std::thread> pool;
	Result r;
	// the side measurements alongside the excerpts
	pool.emplace_back([&] { r.rel70 = release(p, 0.7); });
	pool.emplace_back([&] { r.rel100 = release(p, 1.0); });
	pool.emplace_back([&] { r.lf = lfDistortion(p); });
	for (int t = 0; t < threads; ++t)
		pool.emplace_back([&] {
			for (size_t k; (k = next++) < jobs.size();)
				model[k] = run(jobs[k], p);
		});
	for (auto &t : pool)
		t.join();
	// The output level per mode: the mean difference over the frames that count.
	std::map<int, std::pair<double, long>> sums;
	auto counts = [&](const Job &j, size_t f) { return j.targetDb[f] > kFloorDb; };
	for (size_t k = 0; k < jobs.size(); ++k)
		for (size_t f = 0; f < std::min(model[k].frames.size(), jobs[k].targetDb.size()); ++f)
			if (counts(jobs[k], f)) {
				sums[jobs[k].mode].first += jobs[k].targetDb[f] - model[k].frames[f];
				++sums[jobs[k].mode].second;
			}
	for (auto &[m, s] : sums)
		r.offset[m] = g_fixedOffset < 1e8 ? g_fixedOffset : s.first / double(std::max(1L, s.second));
	double total = 0;
	long n = 0;
	for (size_t k = 0; k < jobs.size(); ++k) {
		double e = 0;
		long c = 0;
		for (size_t f = 0; f < std::min(model[k].frames.size(), jobs[k].targetDb.size()); ++f)
			if (counts(jobs[k], f)) {
				const double d = model[k].frames[f] + r.offset[jobs[k].mode] - jobs[k].targetDb[f];
				e += d * d;
				++c;
			}
		r.perJob.push_back(std::sqrt(e / double(std::max(1L, c))));
		total += e;
		n += c;
		double eo = 0;
		long co = 0;
		for (size_t f = 0; f < std::min(model[k].onsets.size(), jobs[k].onsetDb.size()); ++f)
			if (jobs[k].onsetDb[f] > kFloorDb) {
				const double d = model[k].onsets[f] + r.offset[jobs[k].mode] - jobs[k].onsetDb[f];
				eo += d * d;
				++co;
			}
		r.perJobOnset.push_back(co ? std::sqrt(eo / double(co)) : 0.0);
		r.onsetLoss += eo;
		r.onsetCount += co;
		const auto [ef, cf] = fastError(model[k].fine, jobs[k].fineDb);
		r.fastLoss += ef;
		r.fastCount += cf;
	}
	std::map<int, std::vector<long>> pc;
	for (size_t k = 0; k < jobs.size(); ++k) {
		auto &sum = r.profile[jobs[k].peak];
		auto &cnt = pc[jobs[k].peak];
		sum.resize(kProfileFrames);
		cnt.resize(kProfileFrames);
		for (size_t f = 0; f < std::min(model[k].profile.size(), jobs[k].profileDb.size()); ++f)
			if (jobs[k].profileDb[f] > kFloorDb) {
				sum[f % kProfileFrames] += model[k].profile[f] + r.offset[jobs[k].mode] - jobs[k].profileDb[f];
				++cnt[f % kProfileFrames];
			}
	}
	for (auto &[peak, sum] : r.profile)
		for (size_t f = 0; f < kProfileFrames; ++f)
			sum[f] /= double(std::max(1L, pc[peak][f]));
	r.loss = total / double(std::max(1L, n));
	r.onsetLoss /= double(std::max(1L, r.onsetCount));
	r.fastLoss /= double(std::max(1L, r.fastCount));
	r.penalty = g_releaseWeight * 0.5 * (releasePenalty(r.rel70) + releasePenalty(r.rel100)) + lfPenalty(r.lf);
	return r;
}

} // namespace

int main(int argc, char **argv)
{
	std::string manifest = std::string(LA2A_PRIVATE_DIR) + "/reference/signaltrain/fit/manifest.txt";
	std::string modes = "1", peaks = "40,55,70,85,100", start, save = "t4fit.txt";
	int threads = 8, iters = 300;
	bool report = false;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
		if (a == "--manifest") manifest = next();
		else if (a == "--modes") modes = next();
		else if (a == "--peaks") peaks = next();
		else if (a == "--threads") threads = std::atoi(next().c_str());
		else if (a == "--iters") iters = std::atoi(next().c_str());
		else if (a == "--start") start = next();
		else if (a == "--save") save = next();
		else if (a == "--report") report = true;
		else if (a == "--offset") {
			const std::string v = next();
			g_fixedOffset = v == "fit" ? 1e9 : std::atof(v.c_str());
		}
		else if (a == "--release-weight") g_releaseWeight = std::atof(next().c_str());
		else if (a == "--lf-weight") g_lfWeight = std::atof(next().c_str());
		else if (a == "--half") {
			const std::string v = next();
			g_halfLo = std::atof(v.c_str());
			const auto comma = v.find(',');
			g_halfHi = comma == std::string::npos ? g_halfLo : std::atof(v.c_str() + comma + 1);
		}
		else if (a == "--el-charge-held") g_elCharge = false;
		else if (a == "--hf-held") g_hf = false;
		else if (a == "--b-max") g_bMax = std::atof(next().c_str());
		else if (a == "--gamma") g_gamma = std::atof(next().c_str());
		else if (a == "--fast-weight") g_fastWeight = std::atof(next().c_str());
		else {
			std::fprintf(stderr, "unknown argument %s\n", a.c_str());
			return 2;
		}
	}
	auto inList = [](const std::string &list, int v) {
		std::stringstream ss(list);
		std::string t;
		while (std::getline(ss, t, ','))
			if (std::atoi(t.c_str()) == v)
				return true;
		return false;
	};
	const std::string dir = manifest.substr(0, manifest.find_last_of('/') + 1);
	std::vector<Job> jobs;
	{
		std::ifstream in(manifest);
		std::string line;
		while (std::getline(in, line)) {
			std::istringstream ls(line);
			Job j;
			std::string fin, fout;
			if (!(ls >> j.mode >> j.peak >> j.preroll >> fin >> fout))
				continue;
			if (!inList(modes, j.mode) || !inList(peaks, j.peak))
				continue;
			double rate = 0;
			if (!wav::read(dir + fin, j.in, rate) || !wav::read(dir + fout, j.target, rate)) {
				std::fprintf(stderr, "can't read %s\n", fin.c_str());
				return 1;
			}
			const auto hpTarget = highPass(j.target);
			j.targetDb = framesDb(hpTarget, j.preroll);
			j.onsets = findOnsets(highPass(j.in), j.preroll);
			j.onsetDb = onsetFramesDb(hpTarget, j.onsets);
			j.profileDb = profileFramesDb(hpTarget, j.onsets);
			j.fineDb = framesDb(hpTarget, j.preroll, kFineFrame);
			j.name = fin.substr(0, fin.size() - 7);
			jobs.push_back(std::move(j));
		}
	}
	std::fprintf(stderr, "%zu excerpts\n", jobs.size());
	if (jobs.empty())
		return 1;

	Fit p0 = start.empty() ? Fit{} : readParams(start);
	g_net = p0.net;
	if (g_hf && p0.t4.elHfCornerHz <= 0) { // a start without it: 2 kHz, a fifth more voltage above it
		p0.t4.elHfCornerHz = 2000;
		p0.t4.elHfGain = 0.2;
	}
	if (report) {
		const auto r = evaluate(jobs, p0, threads);
		for (size_t k = 0; k < jobs.size(); ++k)
			std::printf("%-16s %6.2f dB rms; %2zu onsets %6.2f dB rms\n", jobs[k].name.c_str(), r.perJob[k], jobs[k].onsets.size(),
			            r.perJobOnset[k]);
		for (const auto &[m, o] : r.offset)
			std::printf("mode %d output offset %+.2f dB\n", m, o);
		std::printf("overall %.3f dB rms; onsets %.3f dB rms (%ld frames); fast movement %.3f dB rms\n", std::sqrt(r.loss), std::sqrt(r.onsetLoss), r.onsetCount,
		            std::sqrt(r.fastLoss));
		std::printf("release at 70: %.1f dB, half %.0f ms, tenth %.2f s; at 100: %.1f dB, half %.0f ms, tenth %.2f s\n",
		            r.rel70.drop, r.rel70.half * 1000, r.rel70.tenth, r.rel100.drop, r.rel100.half * 1000, r.rel100.tenth);
		std::printf("63 Hz at %.1f dB (PEAK REDUCTION %.0f): 2nd %.1f dBc, 3rd %.1f dBc (penalty, all: %.2f)\n", r.lf.drop, r.lf.peak * 100, r.lf.h2,
		            r.lf.h3, r.penalty);
		std::printf("input level: 0 dBFS = %+.1f dBu\n", p0.level);
		// ours minus real around the onsets, by PEAK REDUCTION: the 20 ms before, then 10 ms steps to 200 ms
		std::printf("onsets, ours - real (dB): -20..0 ms | 0-5 5-10 10-15 15-20 | 20-40 40-60 60-80 | 80-120 120-160 160-200\n");
		for (const auto &row : r.profile) {
			const int peak = row.first;
			const std::vector<double> &v = row.second;
			auto mean = [&](size_t a, size_t b) {
				double m = 0;
				for (size_t f = a; f < b; ++f)
					m += v[f] / double(b - a);
				return m;
			};
			std::printf("  PEAK %3d: %+5.1f | %+5.1f %+5.1f %+5.1f %+5.1f | %+5.1f %+5.1f %+5.1f | %+5.1f %+5.1f %+5.1f\n", peak, mean(0, 4), mean(4, 5),
			            mean(5, 6), mean(6, 7), mean(7, 8), mean(8, 12), mean(12, 16), mean(16, 20), mean(20, 28), mean(28, 36), mean(36, 44));
		}
		return 0;
	}

	// Nelder-Mead in the log constants.
	std::vector<std::vector<double>> simplex{fromParams(p0)};
	for (int k = 0; k < kN; ++k) {
		auto v = simplex[0];
		v[size_t(k)] += k == 6 ? 0.15 : k == 8 ? 0.0 : k == 9 ? 2.0 : k == 10 ? 0.4 : k == 12 ? 0.2 : k == 13 ? (g_elCharge ? 1.0 : 0.0) : k == 14 ? (g_hf ? 0.7 : 0.0) : k == 15 ? (g_hf ? 0.3 : 0.0) : 0.6;
		simplex.push_back(v);
	}
	std::vector<double> f;
	int evals = 0;
	auto cost = [&](const std::vector<double> &x) {
		++evals;
		const auto r = evaluate(jobs, toParams(x, p0.r3), threads);
		return r.loss + kOnsetWeight * r.onsetLoss + g_fastWeight * r.fastLoss + r.penalty;
	};
	for (auto &v : simplex)
		f.push_back(cost(v));
	for (int it = 0; it < iters; ++it) {
		std::vector<size_t> order(simplex.size());
		for (size_t k = 0; k < order.size(); ++k)
			order[k] = k;
		std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return f[a] < f[b]; });
		std::vector<std::vector<double>> s2;
		std::vector<double> f2;
		for (size_t k : order) {
			s2.push_back(simplex[k]);
			f2.push_back(f[k]);
		}
		simplex = s2;
		f = f2;
		std::fprintf(stderr, "iteration %d (%d runs): best %.3f (envelopes, onsets and release, dB rms), worst %.3f\n", it, evals, std::sqrt(f.front()),
		             std::sqrt(f.back()));
		writeParams(save, toParams(simplex[0], p0.r3));
		std::vector<double> c(kN, 0.0);
		for (size_t k = 0; k + 1 < simplex.size(); ++k)
			for (int d = 0; d < kN; ++d)
				c[size_t(d)] += simplex[k][size_t(d)] / kN;
		auto along = [&](double t) {
			std::vector<double> v(kN);
			for (int d = 0; d < kN; ++d)
				v[size_t(d)] = c[size_t(d)] + t * (simplex.back()[size_t(d)] - c[size_t(d)]);
			return v;
		};
		const auto xr = along(-1);
		const double fr = cost(xr);
		if (fr < f.front()) {
			const auto xe = along(-2);
			const double fe = cost(xe);
			if (fe < fr) {
				simplex.back() = xe;
				f.back() = fe;
			} else {
				simplex.back() = xr;
				f.back() = fr;
			}
		} else if (fr < f[f.size() - 2]) {
			simplex.back() = xr;
			f.back() = fr;
		} else {
			const auto xc = along(fr < f.back() ? -0.5 : 0.5);
			const double fc = cost(xc);
			if (fc < std::min(fr, f.back())) {
				simplex.back() = xc;
				f.back() = fc;
			} else {
				for (size_t k = 1; k < simplex.size(); ++k) {
					for (int d = 0; d < kN; ++d)
						simplex[k][size_t(d)] = simplex[0][size_t(d)] + 0.5 * (simplex[k][size_t(d)] - simplex[0][size_t(d)]);
					f[k] = cost(simplex[k]);
				}
			}
		}
	}
	const auto best = toParams(simplex[0], p0.r3);
	writeParams(save, best);
	const auto r = evaluate(jobs, best, threads);
	for (size_t k = 0; k < jobs.size(); ++k)
		std::printf("%-16s %6.2f dB rms; %2zu onsets %6.2f dB rms\n", jobs[k].name.c_str(), r.perJob[k], jobs[k].onsets.size(), r.perJobOnset[k]);
	for (const auto &[m, o] : r.offset)
		std::printf("mode %d output offset %+.2f dB\n", m, o);
	std::printf("overall %.3f dB rms, onsets %.3f dB rms, fast movement %.3f dB rms; constants in %s\n", std::sqrt(r.loss), std::sqrt(r.onsetLoss),
	            std::sqrt(r.fastLoss), save.c_str());
	std::printf("release at 70: %.1f dB, half %.0f ms, tenth %.2f s; at 100: %.1f dB, half %.0f ms, tenth %.2f s\n", r.rel70.drop,
	            r.rel70.half * 1000, r.rel70.tenth, r.rel100.drop, r.rel100.half * 1000, r.rel100.tenth);
	return 0;
}
