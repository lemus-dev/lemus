#include "board.h"



#include "minimoog/netlists.h"
#include "vco.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

#if defined(__APPLE__)
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace minimoog {

namespace {

// Tools: MOOG_PROFILE prints each block's stepping time at exit; MOOG_PROFILE=ins counts the
// calling thread's instructions instead of seconds (Apple Silicon: steady where a busy machine's
// times aren't; a system call each, so for finding a worst block's cause, not for its time).
const bool kProfile = std::getenv("MOOG_PROFILE") != nullptr;
const bool kProfileIns = kProfile && std::string(std::getenv("MOOG_PROFILE")) == "ins";
double profileClock()
{
#if defined(__APPLE__) && defined(__aarch64__)
	if (kProfileIns) { // the calling thread's (the kernel's per-thread counts: 1, instructions and cycles)
		struct {
			uint64_t instructions, cycles;
		} c{};
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
		return syscall(SYS_thread_selfcounts, 1, &c, sizeof c) == 0 ? double(c.instructions) : 0.0;
#pragma clang diagnostic pop
	}
#endif
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
enum ProfileSlot { kPKbd, kPContour, kPNoise, kPOsc, kPModmix, kPVcf, kPVca, kPA440, kPSlots };
struct Profile {
	double t[kPSlots] = {};
	~Profile()
	{
		if (!kProfile)
			return;
		const char *names[] = {"kbd", "contour", "noise", "osc", "modmix", "vcf", "vca", "a440"};
		for (int k = 0; k < kPSlots; ++k)
			std::fprintf(stderr, "%-8s %.3f s  %s\n", names[k], t[k], stats[k].c_str());
	}
	std::string stats[kPSlots];
} g_profile;
struct Timer {
	int k;
	double t0 = 0;
	explicit Timer(int k_) : k(k_)
	{
		if (kProfile)
			t0 = profileClock();
	}
	~Timer()
	{
		if (kProfile)
			g_profile.t[k] += profileClock() - t0;
	}
};

// The controls the board sets, each block's found once by name (Block::load): a control change on
// the audio thread is an index, not a lookup by name.
enum Ctl {
	kGlide, kGlideSw, kPitch, kPitchC, kTrig,                                     // kbd
	kFAttack, kFDecay, kFSustain, kLAttack, kLDecay, kLSustain, kDecaySw, kSTrig, // contour
	kAmount,                                                                       // contour, filter
	kNoiseSel, kALoad, kMLoad, kNzLevel,                                           // noise
	kModMix, kModWheel,                                                            // modmix
	kRngLo, kRng32, kRng16, kRng8, kRng4, kRng2, kLink, kFrq, kScl, kOct,          // oscctl
	kLoad,                                                                         // revsaw
	kVol1, kVol2, kVol3, kVolNoise, kOn1, kOn2, kOn3, kOnNoise, kCutoff, kEmphasis, kKbd1, kKbd2, kFModSw, kVolume,
	kMainOut, kA440, kRng, kScale, kRegen, kBal1, kBal2, kA440Adj, kLoudPlug,      // filter
	kOnExt,                                                                        // filter, ext
	kPhones, kExtVol, kPatch, kExtPlug, kJNorm,                                    // ext
	kCtls
};
const char *const kCtlNames[kCtls] = {
	"glide", "glidesw", "pitch", "pitchc", "trig",
	"fattack", "fdecay", "fsustain", "lattack", "ldecay", "lsustain", "decaysw", "strig",
	"amount",
	"noisesel", "aload", "mload", "nzlevel",
	"modmix", "modwheel",
	"rnglo", "rng32", "rng16", "rng8", "rng4", "rng2", "link", "frq", "scl", "oct",
	"load",
	"vol1", "vol2", "vol3", "volnoise", "on1", "on2", "on3", "onnoise", "cutoff", "emphasis", "kbd1", "kbd2", "fmodsw", "volume",
	"mainout", "a440", "rng", "scale", "regen", "bal1", "bal2", "a440adj", "loudplug",
	"onext",
	"phones", "extvol", "patch", "extplug", "jnorm"};

// One netlist (or one partition of one) running as a circuit: its inputs, outputs and controls by
// name. Only the controls its own elements use are passed on: any change rebuilds its matrices.
struct Block {
	circuit::Circuit c;
	std::map<std::string, int> in, out, ctl;
	std::array<int, kCtls> ctlAt{}; // each Ctl's control index here, -1 if its elements don't use it

	void load(const std::string &text, const std::string &name, const std::map<std::string, double> &params = {})
	{
		c.load(circuit::Netlist::parse(text, params));
		c.setName(name);
		const auto &net = c.netlist();
		in.clear();
		out.clear();
		ctl.clear();
		for (size_t i = 0; i < net.inputs.size(); ++i)
			in[net.inputs[i]] = int(i);
		for (size_t o = 0; o < net.outputs.size(); ++o)
			out[net.outputs[o].name] = int(o);
		std::set<int> used;
		for (const auto &e : net.elements)
			if (e.control >= 0)
				used.insert(e.control);
		for (size_t k = 0; k < net.controls.size(); ++k)
			if (used.count(int(k)))
				ctl[net.controls[k]] = int(k);
		for (int k = 0; k < kCtls; ++k) {
			const auto it = ctl.find(kCtlNames[k]);
			ctlAt[size_t(k)] = it == ctl.end() ? -1 : it->second;
		}
	}
	void loadNamed(const char *name, const std::map<std::string, double> &params = {})
	{
		const char *text = netlists::find(name);
		if (!text)
			throw std::runtime_error(std::string("no netlist ") + name);
		load(std::string(netlists::models) + "\n" + text, name, params);
	}
	int input(const char *name) const
	{
		const auto it = in.find(name);
		if (it == in.end())
			throw std::runtime_error(c.name() + ": no input " + name);
		return it->second;
	}
	int output(const char *name) const
	{
		const auto it = out.find(name);
		if (it == out.end())
			throw std::runtime_error(c.name() + ": no output " + name);
		return it->second;
	}
	// Sets a control if this block uses it.
	void set(Ctl k, double v)
	{
		const int i = ctlAt[size_t(k)];
		if (i >= 0 && c.controlValue(i) != v)
			c.setControl(i, v);
	}
};

// The keyboard string's tap voltage for a key: the current source's current times 10 ohm a key
// (keyboard.md: 8.47 mA as drawn).
constexpr double kStringAmps = 8.47e-3;
constexpr double kKeyOhms = 10.0;
constexpr double kContactDelay = 2e-3; // pitch contact to trigger contact (keyboard.md)
// The filter board's partitions at a reset: their cut voltages passed back and forth until a round
// moves them by less than kCutAgree (the circuits' Newton tolerance), at most kCutRounds rounds.
constexpr double kCutAgree = 1e-5;
constexpr int kCutRounds = 16;

// Linear interpolation between a block's last two outputs across the sub-samples of its step.
struct Ramp {
	double from = 0, to = 0;
	void push(double v)
	{
		from = to;
		to = v;
	}
	void hold(double v) { from = to = v; }
	double at(double a) const { return from + (to - from) * a; }
};

// The load on a WAVEFORM switch's common: its VOLUME pot (25K linear, lug 1 grounded), the wiper's
// R45/R47/R49 33K into the mixer bus (an AC ground: Q29's base on R54 470) or, switched off, to
// ground: (1 - k) 25K + (k 25K || 33K). The NOISE switch's audio common the same with R48 11K.
double loadOhms(double vol, double series = 33e3)
{
	const double k = std::clamp(vol, 0.0, 1.0);
	const double lower = k * 25e3;
	return (1 - k) * 25e3 + (lower > 0 ? lower * series / (lower + series) : 0.0) + 1.0;
}

// White Gaussian noise for the circuits' hiss, a few values a step at the board's rate: xoshiro256+
// and Box-Muller, a pair at a time.
struct FastGauss {
	uint64_t s[4];
	double spare = 0;
	bool have = false;
	explicit FastGauss(uint64_t seed) { reseed(seed); }
	void reseed(uint64_t seed)
	{
		for (auto &w : s) { // splitmix64
			seed += 0x9e3779b97f4a7c15ull;
			uint64_t z = seed;
			z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
			z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
			w = z ^ (z >> 31);
		}
		have = false;
	}
	double uniform() // (0, 1]
	{
		const uint64_t r = s[0] + s[3], t = s[1] << 17;
		s[2] ^= s[0];
		s[3] ^= s[1];
		s[1] ^= s[2];
		s[0] ^= s[3];
		s[2] ^= t;
		s[3] = (s[3] << 45) | (s[3] >> 19);
		return (double(r >> 11) + 1.0) * 0x1.0p-53;
	}
	double operator()()
	{
		if (have) {
			have = false;
			return spare;
		}
		const double r = std::sqrt(-2.0 * std::log(uniform())), a = 6.283185307179586 * uniform();
		spare = r * std::sin(a);
		have = true;
		return r * std::cos(a);
	}
};

// The EXT channel's hiss with nothing in the jack (the pre-amp's x201 on R66 100K and the
// EXTERNAL INPUT VOLUME pot's wiper; ngspice .noise), V/sqrt(Hz) at pin 17 against the pot's
// rotation as the analysis had it (two segments, 15 % of the track at mid): the knob's own law
// (ext.cir) gives the share of the track, which is what sets it.
double extNoiseDensity(double vol)
{
	static const double at[][2] = {{0, 1.43e-6}, {0.3, 4.9e-6}, {0.5, 5.4e-6}, {0.7, 6.15e-6}, {0.85, 5.9e-6}, {1, 1.43e-6}};
	const double share = circuit::potShareJ(vol, 0.098, 0.61, 0.068);
	const double v = share < 0.15 ? share / 0.3 : 0.5 + (share - 0.15) / 1.7;
	for (int i = 1; i < 6; ++i)
		if (v <= at[i][0])
			return at[i - 1][1] + (at[i][1] - at[i - 1][1]) * (v - at[i - 1][0]) / (at[i][0] - at[i - 1][0]);
	return at[5][1];
}

// Oscillator 3's WAVEFORM common also feeds the modulation mix (modmix.cir): R23 24K to the
// MODULATION MIX pot's oscillator end, whose track runs to its grounded wiper ((1 - mix) 25K) beside
// R64 43K into the mix amplifier's summing node (a virtual ground).
double modMixLoadOhms(double mix)
{
	const double track = (1.0 - std::clamp(mix, 0.0, 1.0)) * 25e3;
	return 24e3 + (track > 0 ? track * 43e3 / (track + 43e3) : 0.0);
}

// Oscillator 3's IC8 (Fig. 9-3; docs/model.md, "Oscillators"): a 741 summer of the FREQUENCY knob's
// wiper through R181 51K (9A), and through R180 15K as well when OSC. 3 CONTROL is off (SW2's A pole
// joins 10A to the wiper), R162 3.01K from +10 V, R170 15K feedback, its + input at 7.51 V (R150 1K
// from +10 V, R155 3.01K to ground). Its output reaches the summing node (-5 V) through R143. The
// knob: R5 5K linear, +10 V at its counterclockwise end and R41 5.1K to ground below the clockwise
// end (IC8 inverts, so clockwise raises the pitch); the feed resistors load the wiper.
double ic8Out(double knob, bool control)
{
	const double vp = 10.0 * 3.01e3 / (1e3 + 3.01e3);
	const double ru = std::clamp(knob, 0.0, 1.0) * 5e3, rl = 5e3 - ru + 5.1e3;
	const double gl = 1.0 / 51e3 + (control ? 0.0 : 1.0 / 15e3);
	const double vw = ru < 1e-6 ? 10.0 : (10.0 / ru + vp * gl) / (1.0 / ru + 1.0 / rl + gl);
	return std::clamp(vp + 15e3 * ((vp - 10.0) / 3.01e3 + (vp - vw) * gl), -9.0, 9.0);
}

} // namespace

struct Board::Impl {
	// Host rate: the keyboard circuit and the contour generators. Half the internal rate: the
	// noise generator. The internal rate: the oscillators, the modulation mix and the filter board's
	// partitions (vcf: the mixer, control sum, ladder and buffer; vca: the VCA and outputs; a440,
	// stepped while it is switched on and until it has settled after).
	Block kbd, contour, noise, modmix, vcf, vca, a440, ext;
	int exHp = 0, exP17 = 0, exLamp = 0, exJ6 = 0, exPhones = 0, aHp = 0;
	int contourSteps = 1; // the contour generators' steps a host sample (prepare)
	// what the filter board takes from the rest, each internal sample of a host sample (hostStep)
	struct Rec {
		double osc[3] = {}, noise = 0, kbd = 0, mod = 0, fout = 0, lout = 0;
	};
	static constexpr int kMaxFactor = 8;
	std::vector<Rec> rec = std::vector<Rec>(size_t(kMaxFactor));
	double p17 = 0, lamp = 0, phones = 0;
	// tools: the rear's OSCILLATOR input, a sine into EXT SIGNAL INPUT, a plug in PHONES
	double oscExt = 0, extPeak = 0, extHz = 0, extPhase = 0;
	bool phonesPlug = false;
	// the host's audio in EXT SIGNAL INPUT (setHostIn): raised to the board's rate a stage at a time
	bool hostPlug = false, hostLive = false;
	std::vector<Interpolator> up;
	// What is in EXT SIGNAL INPUT: the PHONES cable wins over a tool's source or the host's audio
	bool cableIn(const Controls &c) const { return c.phonesToExt; }
	bool extSource(const Controls &c) const { return !c.phonesToExt && (extPeak > 0 || hostPlug); }
	void setJack(const Controls &c)
	{
		ext.set(kExtPlug, extSource(c) ? 1 : 0);
		ext.set(kJNorm, cableIn(c) || extSource(c) ? 0 : 1);
	}
	int noiseDiv = 1;
	int kbdPbar = 0, kbdOut = 0, kbdTbus = 0, kbdBend = 0;
	int conGate = 0, conFout = 0, conLout = 0;
	int nzIn = 0, nzAudio = 0, nzMod = 0;
	int mmOsc3 = 0, mmNoise = 0, mmMod = 0;
	int vOsc[3] = {}, vNoise = 0, vExt = 0, vKbd = 0, vMod = 0, vCont = 0, vFext = 0, vVi = 0, vO = 0;
	int aVcont = 0, aVloud = 0, aO = 0, aE9 = 0, aA4 = 0, aOut = 0, aVi = 0;
	int a4E9 = 0, a4A4 = 0;
	bool a440Running = true;
	int a440Quiet = 0;
	double e9 = 0, a4 = 0, e9Ref = 0; // the A-440's Q4 base and supply, into the VCA

	// signals
	Ramp kbdV, fout, lout, nzA, nzM;
	double tbus = -10, bend = 0, mod = 0, o = 0, vi = 0, out = 0;
	double fext = 0, vloud = 10; // the rear's FILTER CONTROL and EXT LOUDNESS inputs
	double osc[3] = {};

	// keyboard contacts (host-rate samples)
	struct Keys { // the keys down, each as often as it is held; nothing here takes memory (the audio thread)
		static constexpr int kLowest = -128; // MIDI's lowest note is 41 keys below the first
		std::array<int, 384> down{};
		int count = 0;
		bool empty() const { return count == 0; }
		int &at(int key) { return down[size_t(std::clamp(key - kLowest, 0, int(down.size()) - 1))]; }
		void insert(int key) { ++at(key), ++count; }
		bool erase(int key) // one of its presses; false if it isn't down
		{
			if (at(key) == 0)
				return false;
			--at(key), --count;
			return true;
		}
		int lowest() const { return int(std::find_if(down.begin(), down.end(), [](int n) { return n > 0; }) - down.begin()) + kLowest; }
		void clear() { *this = {}; }
	};
	Keys keys;
	int pitchKey = 0;
	bool pitchContact = false, trigContact = false;
	// host samples: hours of them, so not long (32 bits on Windows: 12.4 h at 48 kHz)
	int64_t sample = 0;
	int64_t trigAt = -1, pitchOffAt = -1;
	int64_t contactDelay = 0;

	// noise source
	std::mt19937_64 rng{0x5eed};
	std::normal_distribution<double> gauss{0.0, 1.0};
	double noiseSigma = 0;
	uint64_t seed = 0; // setSeed: 0 the fixed streams

	// The oscillators: each one's control path (summer, exponential converter, references:
	// oscctl.cir, with oscillator 2's FREQUENCY network and oscillator 3's IC8 and OSC. 3 CONTROL)
	// and its core and waveshapers (core/vco.*).
	Block oscctl[3];
	Vco vco[3];
	// oscillator 3's reverse sawtooth (Q37's stage), run while its WAVEFORM switch selects it
	Block revsaw;
	int rsSaw = 0, rsOut = 0;
	bool revRunning = false;
	int ocBend = 0, ocTune = 0, ocKbd = 0, ocMod = 0, ocExt = 0, ocRamp = 0, ocIa = 0, ocFrq = 0, ocO8 = 0;
	int ocNz = 0, ocNb10 = 0;
	int c13[3] = {}; // each control path's C13 (the -5 V reference's capacitor: switchOn)
	// the oscillators' noise and drift (docs/model.md, "Oscillators' noise and drift"): this step's
	// -10 V rail (shared) and each one's voltage at IC1's + input; the slow wander, in cents (a
	// common and a per-oscillator offset) and cents an octave below the expo's pivot (scale)
	FastGauss oscNoise{0x6f7363};
	double railNow = -10, nzNow[3] = {};
	double driftCommon = 0, driftOsc[3] = {}, driftScale = 0;
	int driftCount = 0;
	double o8 = -5.0; // IC8's output
	double oscLoad[3] = {25e3, 25e3, 25e3}; // each WAVEFORM common's load (ohms)
	bool modRunning = true;
	// the filter board's hiss: five lumped sources (filter.cir), V/sqrt(Hz), and the EXT channel's
	FastGauss hiss{0x415353};
	int vNlad = 0, vNbuf = 0, aNv1 = 0, aNv2a = 0, aNv2b = 0;
	double noiseScale = 0; // sqrt(rate / 2): white density to the per-sample deviation
	double extDensity = 0;
	long oscHold = 0; // internal-rate samples the oscillators stay stalled after power-on
	long powerSettle = 0; // and until the -5 V reference has settled
	long cutFailures = 0; // resets whose vcf/vca cut didn't agree (solverStats)
};

Board::Board() : m_impl(std::make_unique<Impl>())
{
	auto &im = *m_impl;
	im.kbd.loadNamed("kbd");
	im.contour.loadNamed("contour");
	// Its two flip-flops: Newton guarded and the junctions watched (Circuit::setGuarded), on the
	// sparse nodal solve (Circuit::setSparse: a switch's sample done again in sixteenths costs a
	// fifth of the dense one's; docs/solver.md, "A converged sample on the wrong side");
	// MOOG_CONTOURSOLVER=dk the dense one
	im.contour.c.setGuarded(true);
	im.contour.c.setSparse(!(std::getenv("MOOG_CONTOURSOLVER") && std::string(std::getenv("MOOG_CONTOURSOLVER")) == "dk"));
	im.noise.loadNamed("noise");
	im.modmix.loadNamed("modmix");
	im.ext.loadNamed("ext");
	// the sparse solve (the PHONES-to-EXT patch screaming: half the dense one's time; within rounding
	// of it); MOOG_EXTSOLVER=dk the dense one
	im.ext.c.setSparse(!(std::getenv("MOOG_EXTSOLVER") && std::string(std::getenv("MOOG_EXTSOLVER")) == "dk"));
	im.revsaw.loadNamed("revsaw");
	im.rsSaw = im.revsaw.input("saw");
	im.rsOut = im.revsaw.output("out");
	im.oscctl[0].loadNamed("oscctl");
	im.oscctl[1].loadNamed("oscctl", {{"r95", 220e3}, {"r87", 91e3}});
	im.oscctl[2].loadNamed("oscctl", {{"r143", 51.1e3}});
	im.ocBend = im.oscctl[0].input("bend");
	im.ocTune = im.oscctl[0].input("tune");
	im.ocKbd = im.oscctl[0].input("kbd");
	im.ocMod = im.oscctl[0].input("mod");
	im.ocExt = im.oscctl[0].input("ext");
	im.ocRamp = im.oscctl[0].input("ramp1");
	im.ocIa = im.oscctl[0].output("ia1");
	im.ocFrq = im.oscctl[0].input("frq");
	im.ocO8 = im.oscctl[0].input("o8");
	im.ocNz = im.oscctl[0].input("nz");
	im.ocNb10 = im.oscctl[0].input("nb10");
	for (int k = 0; k < 3; ++k)
		im.c13[k] = im.oscctl[k].c.capIndex("C13");
	{
		const std::string text = std::string(netlists::models) + "\n" + netlists::filter;
		for (const auto &p : circuit::Netlist::partitions(text)) {
			Block *b = p.name == "vcf" ? &im.vcf : p.name == "vca" ? &im.vca : p.name == "a440" ? &im.a440 : nullptr;
			if (!b)
				throw std::runtime_error("filter.cir: unexpected partition " + p.name);
			b->load(p.text, "filter." + p.name);
		}
		// The vcf and vca partitions' Newton on the sparse nodal system (Circuit::setSparse; the same
		// results, a quarter of the time driven hard: docs/solver.md); MOOG_SOLVER=dk the dense DK
		// one, for A/B (tools/solvercheck)
		const char *solver = std::getenv("MOOG_SOLVER");
		const bool sparse = !(solver && std::string(solver) == "dk");
		im.vcf.c.setSparse(sparse);
		im.vca.c.setSparse(sparse);
	}
	// The filter board's Newton, driven (docs/improvements.md, cpu 7): a fresh step under 3 mV at every
	// junction taken as the answer (Circuit::setStepAccept; from 4 mV the self-oscillation at the
	// bottom of CUTOFF outlives the tight solve's) and the tolerance 0.1 mV (from 10 uV): the bench's
	// workloads within 0.24 dB in every band of a solve to 0.1 uV. Tools: MOOG_ACC=0 MOOG_FTOL=1e-5
	// give the solves before it to the bit.
	{
		static const double acc = std::getenv("MOOG_ACC") ? std::atof(std::getenv("MOOG_ACC")) : 3e-3;
		static const double ftol = std::getenv("MOOG_FTOL") ? std::atof(std::getenv("MOOG_FTOL")) : 1e-4;
		for (Block *b : {&im.vcf, &im.vca, &im.ext}) {
			b->c.setStepAccept(acc);
			b->c.setTolerance(ftol);
		}
	}
	im.kbdPbar = im.kbd.input("pbar");
	im.kbdOut = im.kbd.output("kbd");
	im.kbdTbus = im.kbd.output("tbus");
	im.kbdBend = im.kbd.output("pbend");
	im.conGate = im.contour.input("gate");
	im.conFout = im.contour.output("fout");
	im.conLout = im.contour.output("lout");
	im.nzIn = im.noise.input("noise");
	im.nzAudio = im.noise.output("audio");
	im.nzMod = im.noise.output("mod");
	im.mmOsc3 = im.modmix.input("osc3");
	im.mmNoise = im.modmix.input("noise");
	im.mmMod = im.modmix.output("mod");
	auto &v = im.vcf;
	im.vOsc[0] = v.input("osc1");
	im.vOsc[1] = v.input("osc2");
	im.vOsc[2] = v.input("osc3");
	im.vNoise = v.input("noise");
	im.vExt = v.input("ext");
	im.vNlad = v.input("nlad");
	im.vNbuf = v.input("nbuf");
	im.vKbd = v.input("kbd");
	im.vMod = v.input("fmod");
	im.vCont = v.input("fcont");
	im.vFext = v.input("fext");
	im.vVi = v.input("@vi");
	im.vO = v.output("@o");
	auto &a = im.vca;
	im.aVcont = a.input("vcont");
	im.aNv1 = a.input("nv1");
	im.aNv2a = a.input("nv2a");
	im.aNv2b = a.input("nv2b");
	im.aVloud = a.input("vloud");
	im.aO = a.input("@o");
	im.aE9 = a.input("@e9");
	im.aA4 = a.input("@a4");
	im.aOut = a.output("out");
	im.aHp = a.output("hp");
	im.exHp = im.ext.input("hp");
	im.exP17 = im.ext.output("p17");
	im.exLamp = im.ext.output("lamp");
	im.exJ6 = im.ext.input("j6");
	im.exPhones = im.ext.output("phones");
	im.aVi = a.output("@vi");
	im.a4E9 = im.a440.output("@e9");
	im.a4A4 = im.a440.output("@a4");
	setTrims(m_trims);
	setControls(m_controls);
}

void Board::profileTotals(double out[8])
{
	for (int k = 0; k < kPSlots; ++k)
		out[k] = g_profile.t[k];
}

Board::~Board()
{
	if (!kProfile)
		return;
	auto &im = *m_impl;
	const std::pair<int, Block *> blocks[] = {{kPKbd, &im.kbd}, {kPContour, &im.contour}, {kPNoise, &im.noise}, {kPModmix, &im.modmix},
	                                          {kPVcf, &im.vcf}, {kPVca, &im.vca}, {kPA440, &im.a440}};
	for (const auto &[slot, b] : blocks) {
		const auto &s = b->c.stats();
		char buf[256];
		std::snprintf(buf, sizeof buf, "%ld steps, %.2f Newton it/step, %.3f linear, %.3f relin/step, %ld substepped; %d states, %d ports",
		              s.steps, s.steps ? double(s.iterations) / s.steps : 0.0, s.steps ? double(s.linearSteps) / s.steps : 0.0,
		              s.steps ? double(s.linearizations) / s.steps : 0.0, s.substepped, b->c.stateCount(), b->c.portCount());
		g_profile.stats[slot] = buf;
	}
}

void Board::prepare(double hostRate)
{
	m_hostRate = hostRate;
	int stages = 0;
	while (hostRate * double(1 << stages) < 170000.0 && stages < 3)
		++stages;
	m_factor = 1 << stages;
	m_rate = hostRate * m_factor;
	m_work.resize(size_t(m_factor)); // here, not in the first render (the audio thread)
	m_dec.setStages(stages);
	m_dec.reset();
	auto &im = *m_impl;
	// the host's audio up to the board's rate: the decimator's half-bands the other way, the first
	// as long as its last (flat to 20 kHz), the rest short (their input already band-limited)
	im.up.assign(size_t(stages), Interpolator());
	for (int k = 0; k < stages; ++k)
		im.up[size_t(k)].design(k == 0 ? 32 : 8);
	im.noiseDiv = std::max(1, m_factor / 2);
	im.kbd.c.setRate(hostRate);
	// the contour generators at least twice 15 kHz: at 22.05 and 24 kHz two steps a sample (at 42 us
	// a step the guard and the watch still left 2 keys in 22,624 at rest)
	im.contourSteps = hostRate < 30000 ? 2 : 1;
	im.contour.c.setRate(hostRate * im.contourSteps);
	im.noise.c.setRate(m_rate / im.noiseDiv);
	for (Block *b : {&im.modmix, &im.vcf, &im.vca, &im.a440, &im.ext, &im.revsaw, &im.oscctl[0], &im.oscctl[1], &im.oscctl[2]})
		b->c.setRate(m_rate);
	for (auto &v : im.vco)
		v.prepare(m_rate);
	im.vco[2].setThird(true);
	im.contactDelay = long(std::lround(kContactDelay * hostRate));
	// The noise junction's open-circuit noise: white, the service manual's "-60 dB" (0.775 mV rms)
	// taken over a 20 kHz band, so its density is the same at any rate.
	im.noiseSigma = 0.775e-3 * std::sqrt(m_rate / im.noiseDiv / 2 / 20000.0);
	im.noiseScale = std::sqrt(m_rate / 2);
	reset();
}

void Board::setControls(const Controls &c)
{
	m_controls = c;
	auto &im = *m_impl;
	im.kbd.set(kGlide, c.glide);
	im.kbd.set(kGlideSw, c.glideOn ? 1 : 0);
	im.contour.set(kFAttack, c.fAttack);
	im.contour.set(kFDecay, c.fDecay);
	im.contour.set(kFSustain, c.fSustain);
	im.contour.set(kLAttack, c.lAttack);
	im.contour.set(kLDecay, c.lDecay);
	im.contour.set(kLSustain, c.lSustain);
	im.contour.set(kAmount, c.amount);
	im.contour.set(kDecaySw, c.decay ? 1 : 0);
	im.noise.set(kNoiseSel, c.noisePink ? 1 : 0);
	im.noise.set(kALoad, loadOhms(c.volNoise, 11e3) / 1e6);
	im.noise.set(kMLoad, modMixLoadOhms(1.0 - c.modMix) / 1e6);
	im.modmix.set(kModMix, c.modMix);
	static const Ctl ranges[] = {kRngLo, kRng32, kRng16, kRng8, kRng4, kRng2};
	for (int k = 0; k < 3; ++k)
		for (int r = 0; r < 6; ++r)
			im.oscctl[k].set(ranges[r], c.range[size_t(k)] == r ? 1 : 0);
	for (int k = 0; k < 3; ++k)
		im.oscLoad[k] = loadOhms(c.vol[size_t(k)]);
	const double mm = modMixLoadOhms(c.modMix);
	im.oscLoad[2] = im.oscLoad[2] * mm / (im.oscLoad[2] + mm);
	im.revsaw.set(kLoad, c.wave[2] == Vco::SharkTooth ? im.oscLoad[2] / 1e6 : 1.0);
	im.oscctl[2].set(kLink, c.osc3Kbd ? 1 : 0);
	im.extDensity = c.hiss && c.onExt ? extNoiseDensity(c.volExt) : 0.0;
	if (!c.hiss) {
		im.vcf.c.setInput(im.vNlad, 0);
		im.vcf.c.setInput(im.vNbuf, 0);
		im.vca.c.setInput(im.aNv1, 0);
		im.vca.c.setInput(im.aNv2a, 0);
		im.vca.c.setInput(im.aNv2b, 0);
	}
	im.o8 = ic8Out(c.freq3, c.osc3Kbd);
	for (Block *f : {&im.vcf, &im.vca, &im.a440}) {
		f->set(kVol1, c.vol[0]);
		f->set(kVol2, c.vol[1]);
		f->set(kVol3, c.vol[2]);
		f->set(kVolNoise, c.volNoise);
		f->set(kOn1, c.on[0] ? 1 : 0);
		f->set(kOn2, c.on[1] ? 1 : 0);
		f->set(kOn3, c.on[2] ? 1 : 0);
		f->set(kOnNoise, c.onNoise ? 1 : 0);
		f->set(kOnExt, c.onExt ? 1 : 0);
		f->set(kCutoff, c.cutoff);
		f->set(kEmphasis, c.emphasis);
		f->set(kAmount, c.amount);
		f->set(kKbd1, c.kbd1 ? 1 : 0);
		f->set(kKbd2, c.kbd2 ? 1 : 0);
		f->set(kFModSw, c.filterMod ? 1 : 0);
		f->set(kVolume, c.volume);
		f->set(kMainOut, c.mainOut ? 1 : 0);
		f->set(kA440, c.a440 ? 1 : 0);
	}
	if (c.a440) {
		im.a440Running = true;
		im.a440Quiet = 0;
	}
	im.ext.set(kPhones, c.phones);
	im.ext.set(kExtVol, c.volExt);
	im.ext.set(kOnExt, c.onExt ? 1 : 0);
	im.ext.set(kPatch, c.phonesToExt ? 1 : 0);
	// J6: the PHONES cable wins over a source (a tool's, the host's); either opens the normal contact
	im.setJack(c);
}

void Board::setOscillatorIn(double volts) { m_impl->oscExt = volts; }

void Board::setExtSignalIn(double peakVolts, double hz)
{
	auto &im = *m_impl;
	im.extPeak = std::max(0.0, peakVolts);
	im.extHz = hz;
	im.extPhase = 0;
	im.setJack(m_controls);
}

void Board::setHostIn(bool plugged)
{
	auto &im = *m_impl;
	if (plugged == im.hostPlug)
		return;
	im.hostPlug = plugged;
	for (auto &u : im.up)
		u.reset();
	im.setJack(m_controls);
}

void Board::setPhonesPlugged(bool plugged) { m_impl->phonesPlug = plugged; }

void Board::setTrims(const Trims &t)
{
	m_trims = t;
	auto &im = *m_impl;
	im.noise.set(kNzLevel, t.noiseLevel);
	for (int k = 0; k < 3; ++k) {
		im.oscctl[k].set(kFrq, t.oscFrq[size_t(k)]);
		im.oscctl[k].set(kScl, t.oscScl[size_t(k)]);
		im.oscctl[k].set(kOct, t.octave);
	}
	for (Block *f : {&im.vcf, &im.vca, &im.a440}) {
		f->set(kRng, t.rng);
		f->set(kScale, t.scale);
		f->set(kRegen, t.regen);
		f->set(kBal1, t.bal1);
		f->set(kBal2, t.bal2);
		f->set(kA440Adj, t.a440adj);
	}
}

void Board::setPitchWheel(double w) { m_impl->kbd.set(kPitch, std::clamp(w, 0.0, 1.0)); }
void Board::setModWheel(double w) { m_impl->modmix.set(kModWheel, std::clamp(w, 0.0, 1.0)); }

void Board::setOscInputs(int k, double kbdV)
{
	auto &im = *m_impl;
	auto &oc = im.oscctl[k].c;
	// TUNE: R1P 5K linear from +10 V, R22P 5.1K below it to ground; its wiper is 5A
	const double tune = 10.0 * (5.1e3 + m_controls.tune * 5e3) / 10.1e3;
	oc.setInput(im.ocTune, tune);
	oc.setInput(im.ocBend, im.bend);
	oc.setInput(im.ocKbd, kbdV);
	// OSCILLATOR MODULATION: on, the modulation line; off, SW1 grounds 7A
	oc.setInput(im.ocMod, m_controls.oscMod ? im.mod : 0.0);
	// oscillator 2's FREQUENCY knob (12A): R4P 5K linear, +10 V on lug 1 (counterclockwise), R35P
	// 5.1K to ground below lug 3 (Fig. 9-16)
	oc.setInput(im.ocFrq, 10.0 * (5.1e3 + (1.0 - m_controls.freq2) * 5e3) / 10.1e3);
	// the rear OSC CONTROL input, grounded with no plug
	oc.setInput(im.ocExt, im.oscExt);
	oc.setInput(im.ocO8, im.o8);
	oc.setInput(im.ocNb10, im.railNow);
	oc.setInput(im.ocNz, im.nzNow[k]);
}

void Board::setFilterControlIn(double volts)
{
	auto &im = *m_impl;
	im.fext = volts;
	im.vcf.c.setInput(im.vFext, volts);
}

void Board::setLoudnessIn(double volts)
{
	auto &im = *m_impl;
	im.vloud = std::isnan(volts) ? 10.0 : volts;
	im.vca.set(kLoudPlug, std::isnan(volts) ? 0 : 1);
	im.vca.c.setInput(im.aVloud, im.vloud);
}

void Board::powerOn()
{
	reset();
	switchOn();
}

void Board::powerOnPrepared()
{
	// reset() has run since anything else touched the board (the unit off: coldStart): only its
	// random streams, which it seeds but doesn't draw from, take this power-on's seed (setSeed)
	auto &im = *m_impl;
	im.hiss.reseed(0x415353 ^ im.seed);
	im.oscNoise.reseed(0x6f7363 ^ im.seed);
	switchOn();
}

void Board::switchOn()
{
	auto &im = *m_impl;
	for (Block *b : {&im.vcf, &im.vca})
		b->c.setCaps(0.0);
	// The -5 V reference: C13 (27 uF) charges through R177 || R173 (5K) from 0 V. Until it passes
	// about -4 V, Qa's base is above the trip level: Qa saturates, C1 can't reach the trip and the
	// oscillators stall (the solver can't follow the op-amps through that either). They are held
	// stalled for that time, 5K x 27 uF x ln 5, and their control paths start from C13 at -4 V.
	for (int k = 0; k < 3; ++k)
		im.oscctl[k].c.setCaps(-4.0, im.c13[k]);
	im.oscHold = long(std::lround(5e3 * 27e-6 * std::log(5.0) * m_rate));
	// and C13's last microvolt (14 time constants)
	im.powerSettle = im.oscHold + long(std::lround(14 * 5e3 * 27e-6 * m_rate));
}

void Board::setSampleCount(int64_t samples) { m_impl->sample = samples; }

bool Board::poweringOn() const { return m_impl->powerSettle > 0; }

double Board::filterContour() const { return m_impl->fout.to; }
double Board::loudnessContour() const { return m_impl->lout.to; }

void Board::setSTrigger(bool shorted) { m_impl->contour.set(kSTrig, shorted ? 1 : 0); }

void Board::keyDown(int key)
{
	auto &im = *m_impl;
	const bool first = im.keys.empty();
	im.keys.insert(key);
	im.pitchKey = im.keys.lowest();
	im.pitchContact = true;
	im.pitchOffAt = -1;
	if (first && !im.trigContact)
		im.trigAt = im.sample + im.contactDelay;
}

void Board::keyUp(int key)
{
	auto &im = *m_impl;
	if (!im.keys.erase(key))
		return;
	if (!im.keys.empty()) {
		im.pitchKey = im.keys.lowest();
		return;
	}
	// the trigger contact opens first, the pitch contact after it
	im.trigAt = -1;
	im.trigContact = false;
	im.pitchOffAt = im.sample + im.contactDelay;
}

void Board::allKeysUp()
{
	auto &im = *m_impl;
	if (im.keys.empty())
		return;
	im.keys.clear();
	im.trigAt = -1;
	im.trigContact = false;
	im.pitchOffAt = im.sample + im.contactDelay;
}

// The drift's random walks over n host samples (driftCount's 64 at a step; idle's whole steps at
// once, exact for an Ornstein-Uhlenbeck process).
void Board::driftStep(long n)
{
	auto &im = *m_impl;
	const double dt = double(n) / m_hostRate;
	auto ou = [&](double &x, double sigma, double tau) {
		const double a = std::exp(-dt / tau);
		x = a * x + std::sqrt(1 - a * a) * sigma * im.oscNoise();
	};
	ou(im.driftCommon, 1.5, 600);
	for (double &d : im.driftOsc)
		ou(d, 0.5, 600);
	ou(im.driftScale, 0.25, 300);
}

void Board::idle(int n)
{
	auto &im = *m_impl;
	if (!m_controls.drift || n <= 0)
		return;
	const long total = long(im.driftCount) + n;
	im.driftCount = int(total % 64);
	if (total >= 64)
		driftStep(total - total % 64);
}

void Board::setSeed(uint64_t seed)
{
	auto &im = *m_impl;
	im.seed = seed;
	if (seed != 0) {
		im.rng.seed(0x5eed ^ seed);
		im.gauss.reset();
	}
}

void Board::reset()
{
	auto &im = *m_impl;
	// the operating points without the hiss; the hiss starts from its seed (renders repeat); the
	// oscillators as just tuned
	im.hiss.reseed(0x415353 ^ im.seed);
	im.oscNoise.reseed(0x6f7363 ^ im.seed);
	im.railNow = -10;
	im.driftCommon = im.driftScale = 0;
	im.driftCount = 0;
	for (int k = 0; k < 3; ++k)
		im.nzNow[k] = im.driftOsc[k] = 0;
	im.vcf.c.setInput(im.vNlad, 0);
	im.vcf.c.setInput(im.vNbuf, 0);
	im.vca.c.setInput(im.aNv1, 0);
	im.vca.c.setInput(im.aNv2a, 0);
	im.vca.c.setInput(im.aNv2b, 0);
	im.keys.clear();
	im.pitchContact = im.trigContact = false;
	im.trigAt = im.pitchOffAt = -1;
	im.kbd.set(kPitchC, 0);
	im.kbd.set(kTrig, 0);
	im.kbd.c.setInput(im.kbdPbar, 0);
	im.kbd.c.solveDc();
	im.kbdV.hold(im.kbd.c.output(im.kbdOut));
	im.tbus = im.kbd.c.output(im.kbdTbus);
	im.contour.c.setInput(im.conGate, im.tbus);
	im.contour.c.solveDc();
	im.fout.hold(im.contour.c.output(im.conFout));
	im.lout.hold(im.contour.c.output(im.conLout));
	im.noise.c.setInput(im.nzIn, 0);
	im.noise.c.solveDc();
	im.nzA.hold(im.noise.c.output(im.nzAudio));
	im.nzM.hold(im.noise.c.output(im.nzMod));
	for (int k = 0; k < 3; ++k) {
		im.vco[k].reset();
		setOscInputs(k, im.kbdV.to);
		im.oscctl[k].c.setInput(im.ocRamp, im.vco[k].ramp());
		im.oscctl[k].c.solveDc();
	}
	im.modmix.c.setInput(im.mmOsc3, 0);
	im.modmix.c.setInput(im.mmNoise, im.nzM.to);
	im.modmix.c.solveDc();
	im.modRunning = true;
	im.oscHold = 0;
	im.powerSettle = 0;
	im.revRunning = false;
	im.mod = im.modmix.c.output(im.mmMod);
	// The filter board's partitions: their operating points, the cuts' voltages passed until they
	// agree.
	im.a440.c.solveDc();
	im.e9 = im.e9Ref = im.a440.c.output(im.a4E9);
	im.a4 = im.a440.c.output(im.a4A4);
	im.a440Running = m_controls.a440;
	im.a440Quiet = 0;
	auto &v = im.vcf;
	auto &a = im.vca;
	for (int k = 0; k < 3; ++k)
		v.c.setInput(im.vOsc[k], 0);
	v.c.setInput(im.vNoise, im.nzA.to);
	v.c.setInput(im.vExt, 0);
	v.c.setInput(im.vKbd, im.kbdV.to);
	v.c.setInput(im.vMod, im.mod);
	v.c.setInput(im.vCont, im.fout.to);
	v.c.setInput(im.vFext, im.fext);
	a.c.setInput(im.aVcont, im.lout.to);
	a.c.setInput(im.aVloud, im.vloud); // no plug in EXT LOUDNESS: its normal contact's +10 V
	a.c.setInput(im.aE9, im.e9);
	a.c.setInput(im.aA4, im.a4);
	// Four rounds at least (each moves the cut about 70 times less than the last: the fourth by
	// 7 uV, the fifth by 0.1 uV), then on while a round still moves it by the solver's tolerance,
	// up to kCutRounds; a reset whose cut doesn't agree by then is counted (cutFailures).
	im.vi = 0;
	for (int it = 0;; ++it) {
		const double vi0 = im.vi, o0 = im.o;
		v.c.setInput(im.vVi, im.vi);
		v.c.solveDc();
		im.o = v.c.output(im.vO);
		a.c.setInput(im.aO, im.o);
		a.c.solveDc();
		im.vi = a.c.output(im.aVi);
		const double moved = std::max(std::abs(im.vi - vi0), std::abs(im.o - o0));
		if (it >= 3 && moved < kCutAgree)
			break;
		if (it + 1 >= kCutRounds || !(moved < 1e3)) {
			++im.cutFailures;
			break;
		}
	}
	im.out = a.c.output(im.aOut);
	im.ext.c.setInput(im.exHp, a.c.output(im.aHp));
	im.ext.c.solveDc();
	im.p17 = m_controls.phonesToExt ? im.ext.c.output(im.exP17) : 0.0;
	im.lamp = 0;
	m_dec.reset();
}

void Board::hostStep()
{
	// A host sample of everything that only feeds the filter board: keyboard contacts, the keyboard
	// circuit, the oscillators' drift, the contour generators, then at the internal rate the noise
	// generator, the oscillators and the modulation mix; what the filter board takes from them goes
	// to the records (render)
	auto &im = *m_impl;
	if (im.trigAt >= 0 && im.sample >= im.trigAt) {
		im.trigContact = true;
		im.trigAt = -1;
	}
	if (im.pitchOffAt >= 0 && im.sample >= im.pitchOffAt) {
		im.pitchContact = false;
		im.pitchOffAt = -1;
	}
	{
		Timer tm(kPKbd);
		im.kbd.set(kPitchC, im.pitchContact ? 1 : 0);
		im.kbd.set(kTrig, im.trigContact ? 1 : 0);
		im.kbd.c.setInput(im.kbdPbar, kStringAmps * kKeyOhms * double(im.pitchKey));
		im.kbd.c.step();
		im.kbdV.push(im.kbd.c.output(im.kbdOut));
		im.tbus = im.kbd.c.output(im.kbdTbus);
		im.bend = im.kbd.c.output(im.kbdBend);
	}
	{
		// the oscillators' slow drift: random walks pulled back to tuned (Ornstein-Uhlenbeck),
		// every 64 samples
		if (m_controls.drift && ++im.driftCount >= 64) {
			im.driftCount = 0;
			driftStep(64);
		}
	}
	{
		Timer tm(kPContour);
		im.contour.c.setInput(im.conGate, im.tbus);
		for (int k = 0; k < im.contourSteps; ++k)
			im.contour.c.step();
		im.fout.push(im.contour.c.output(im.conFout));
		im.lout.push(im.contour.c.output(im.conLout));
	}
	++im.sample;

	// --- the internal rate, up to the filter board
	const double inv = 1.0 / m_factor;
	for (int j = 0; j < m_factor; ++j) {
		const double a = (j + 1) * inv;
			// The noise generator runs while something takes its output: the MIXER's NOISE, or the
			// MODULATION MIX's noise end into a modulation switch that is on (its state is noise:
			// nothing to keep while it doesn't run).
			const bool noiseUsed = (m_controls.onNoise && m_controls.volNoise > 0) ||
			                       (m_controls.modMix > 0 && (m_controls.oscMod || m_controls.filterMod));
			if (noiseUsed && j % im.noiseDiv == 0) {
				Timer tm(kPNoise);
				im.noise.c.setInput(im.nzIn, im.gauss(im.rng) * im.noiseSigma);
				im.noise.c.step();
				im.nzA.push(im.noise.c.output(im.nzAudio));
				im.nzM.push(im.noise.c.output(im.nzMod));
			}
			const double an = double(j % im.noiseDiv + 1) / im.noiseDiv;
			const double kbdV = im.kbdV.at(a);

			{
				Timer tm(kPOsc);
				if (im.powerSettle > 0)
					--im.powerSettle;
				const bool hold = im.oscHold > 0;
				if (hold)
					--im.oscHold;
				// the rail's noise (0.7 uV/sqrt(Hz)) and each summer's (20 nV/sqrt(Hz)), white; the
				// drift's offsets at 13.5 uV a cent
				{
					const double ns = m_controls.hiss ? im.noiseScale : 0.0;
					im.railNow = -10.0 + (ns > 0 ? 0.7e-6 * ns * im.oscNoise() : 0.0);
					for (int k = 0; k < 3; ++k) {
						const double d = m_controls.drift ? (im.driftCommon + im.driftOsc[k]) * 13.5e-6 : 0.0;
						im.nzNow[k] = d + (ns > 0 ? 20e-9 * ns * im.oscNoise() : 0.0);
					}
				}
				for (int k = 0; k < 3; ++k) {
					if (hold) {
						im.osc[k] = im.vco[k].tick(0.0, m_controls.wave[size_t(k)], im.oscLoad[k]);
						continue;
					}
					auto &oc = im.oscctl[k];
					setOscInputs(k, kbdV);
					oc.c.setInput(im.ocRamp, im.vco[k].ramp());
					oc.c.step();
					// Qa's current, out of C1: the sense resistor's drop is ramp side minus Qa side; the
					// drift's scale term about the expo's pivot (Qb's 99 uA): cents an octave below it
					double ia = -oc.c.output(im.ocIa);
					if (m_controls.drift && ia > 0)
						ia *= 1.0 + im.driftScale / 1200.0 * std::log(ia / 99e-6);
					im.osc[k] = im.vco[k].tick(ia, m_controls.wave[size_t(k)], im.oscLoad[k]);
					if (k == 2) {
						const bool rev = m_controls.wave[2] == Vco::SharkTooth;
						if (rev) {
							im.revsaw.c.setInput(im.rsSaw, im.vco[2].saw());
							if (!im.revRunning)
								im.revsaw.c.solveDc();
							im.revsaw.c.step();
							im.osc[2] = im.revsaw.c.output(im.rsOut);
						}
						im.revRunning = rev;
					}
				}
			}
			{
				// Nothing hears the modulation bus with both modulation switches off (its load on
				// oscillator 3 is in oscLoad): it isn't stepped then, and starts again from its
				// operating point.
				Timer tm(kPModmix);
				const bool modUsed = m_controls.oscMod || m_controls.filterMod;
				if (modUsed) {
					im.modmix.c.setInput(im.mmOsc3, im.osc[2]);
					im.modmix.c.setInput(im.mmNoise, im.nzM.at(an));
					if (!im.modRunning)
						im.modmix.c.solveDc();
					im.modmix.c.step();
					im.mod = im.modmix.c.output(im.mmMod);
				}
				im.modRunning = modUsed;
			}
		auto &r = im.rec[size_t(j)];
		for (int k = 0; k < 3; ++k)
			r.osc[k] = im.osc[k];
		r.noise = im.nzA.at(an);
		r.kbd = kbdV;
		r.mod = im.mod;
		r.fout = im.fout.at(a);
		r.lout = im.lout.at(a);
	}
}

void Board::render(float *out, int n, const float *in)
{
	auto &im = *m_impl;
	// the host's audio at the board's rate, a host sample's worth at a time
	const bool host = im.hostPlug && !m_controls.phonesToExt && im.extPeak <= 0;
	if (host && !im.hostLive) // the cable just pulled out: no stale samples from before it went in
		for (auto &u : im.up)
			u.reset();
	im.hostLive = host;
	double hostUp[Impl::kMaxFactor] = {};
	m_work.resize(size_t(m_factor));
	for (int s = 0; s < n; ++s) {
		hostStep();
		if (host) {
			hostUp[0] = in != nullptr ? kHostInVolts * double(in[s]) : 0.0;
			for (int k = 0, count = 1; k < int(im.up.size()); ++k, count *= 2)
				for (int i = count - 1; i >= 0; --i) // in place, from the end
					im.up[size_t(k)].process(hostUp[i], hostUp + 2 * i);
		}
		// --- the internal rate: the filter board, the A-440, the external input
		for (int j = 0; j < m_factor; ++j) {
			const auto &r = im.rec[size_t(j)];
			{
				Timer tm(kPVcf);
				auto &v = im.vcf;
				for (int k = 0; k < 3; ++k)
					v.c.setInput(im.vOsc[k], r.osc[k]);
				v.c.setInput(im.vNoise, r.noise);
				v.c.setInput(im.vKbd, r.kbd);
				v.c.setInput(im.vMod, r.mod);
				v.c.setInput(im.vCont, r.fout);
				v.c.setInput(im.vVi, im.vi);
				// the board's hiss (docs/model.md, "Noise"): 150 ohm of base resistance in the densities
				const double ns = m_controls.hiss ? im.noiseScale : 0.0;
				v.c.setInput(im.vExt, im.p17 + (im.extDensity > 0 ? im.extDensity * im.noiseScale * im.hiss() : 0.0));
				if (ns > 0) {
					v.c.setInput(im.vNlad, 5.0e-9 * ns * im.hiss());
					v.c.setInput(im.vNbuf, 4.2e-9 * ns * im.hiss());
				}
				v.c.step();
				im.o = v.c.output(im.vO);
			}
			if (im.a440Running) {
				Timer tm(kPA440);
				im.a440.c.step();
				im.e9 = im.a440.c.output(im.a4E9);
				im.a4 = im.a440.c.output(im.a4A4);
				// switched off: run until its output has stayed within 10 uV for 0.2 s
				if (!m_controls.a440) {
					if (std::abs(im.e9 - im.e9Ref) > 1e-5) {
						im.e9Ref = im.e9;
						im.a440Quiet = 0;
					} else if (++im.a440Quiet > int(0.2 * m_rate)) {
						im.a440Running = false;
					}
				}
			}
			{
				Timer tm(kPVca);
				auto &v = im.vca;
				v.c.setInput(im.aVcont, r.lout);
				v.c.setInput(im.aO, im.o);
				v.c.setInput(im.aE9, im.e9);
				v.c.setInput(im.aA4, im.a4);
				if (m_controls.hiss) {
					v.c.setInput(im.aNv1, 4.49e-9 * im.noiseScale * im.hiss());
					v.c.setInput(im.aNv2a, 2.16e-9 * im.noiseScale * im.hiss());
					v.c.setInput(im.aNv2b, 2.16e-9 * im.noiseScale * im.hiss());
				}
				v.c.step();
				im.vi = v.c.output(im.aVi);
				im.out = v.c.output(im.aOut);
			}
			// The external input runs while something is in EXT SIGNAL INPUT (the PHONES cable, a
			// tool's source, the host's audio) or a tool listens at PHONES; its output reaches the
			// mixer a sample later
			const bool extIn = m_controls.phonesToExt || im.extPeak > 0 || im.hostPlug;
			if (extIn || im.phonesPlug) {
				im.ext.c.setInput(im.exHp, im.vca.c.output(im.aHp));
				if (im.extPeak > 0) {
					im.ext.c.setInput(im.exJ6, im.extPeak * std::sin(6.283185307179586 * im.extPhase));
					im.extPhase = std::fmod(im.extPhase + im.extHz / m_rate, 1.0);
				} else if (host) {
					im.ext.c.setInput(im.exJ6, hostUp[j]);
				}
				im.ext.c.step();
				im.p17 = extIn ? im.ext.c.output(im.exP17) : 0.0;
				im.lamp = im.ext.c.output(im.exLamp);
				im.phones = im.ext.c.output(im.exPhones);
			} else {
				im.p17 = 0;
				im.lamp = 0;
			}
			m_work[size_t(j)] = float(im.out / kVoltsFullScale);
		}
		out[s] = m_factor > 1 ? m_dec.process(m_work.data()) : m_work[0];
	}
}

double Board::overload() const
{
	// the bulb's voltage against its rated 15 V, as a brightness
	return std::clamp(m_impl->lamp / 15.0, 0.0, 1.0);
}

double Board::signal(const std::string &name) const
{
	const auto &im = *m_impl;
	if (name == "kbd")
		return im.kbdV.to;
	if (name == "drift") // the common offset, cents
		return im.driftCommon;
	if (name == "tbus")
		return im.tbus;
	if (name == "fout")
		return im.fout.to;
	if (name == "lout")
		return im.lout.to;
	if (name == "mod")
		return im.mod;
	if (name == "o")
		return im.o;
	if (name == "out")
		return im.out;
	if (name == "osc1")
		return im.osc[0];
	if (name == "osc2")
		return im.osc[1];
	if (name == "osc3")
		return im.osc[2];
	if (name == "e9")
		return im.e9;
	if (name == "phones") // the PHONES jack, unloaded (setPhonesPlugged)
		return im.phones;
	if (name == "lamp") // the OVERLOAD lamp's volts
		return im.lamp;
	// tools: "vcf@NODE", "vca@NODE", "a440@NODE", "ext@NODE", "contour@NODE", "kbd@NODE": any
	// node of those partitions
	const auto at = name.find('@');
	if (at != std::string::npos) {
		const std::string part = name.substr(0, at), node = name.substr(at + 1);
		const Block *b = part == "vcf"       ? &im.vcf
		                 : part == "vca"     ? &im.vca
		                 : part == "a440"    ? &im.a440
		                 : part == "ext"     ? &im.ext
		                 : part == "contour" ? &im.contour
		                 : part == "kbd"     ? &im.kbd
		                                     : nullptr;
		if (b && node.rfind("out:", 0) == 0) { // a netlist output by name ("contour@out:vtrig")
			const auto o = b->out.find(node.substr(4));
			return o != b->out.end() ? b->c.output(o->second) : std::numeric_limits<double>::quiet_NaN();
		}
		const int n = b ? b->c.netlist().node(node) : -1;
		if (n >= 0)
			return b->c.nodeVoltage(n);
	}
	return std::numeric_limits<double>::quiet_NaN();
}

std::vector<std::pair<std::string, circuit::Circuit::Stats>> Board::blockStats() const
{
	const auto &im = *m_impl;
	return {{"kbd", im.kbd.c.stats()},         {"contour", im.contour.c.stats()},   {"noise", im.noise.c.stats()},
	        {"modmix", im.modmix.c.stats()},   {"oscctl1", im.oscctl[0].c.stats()}, {"oscctl2", im.oscctl[1].c.stats()},
	        {"oscctl3", im.oscctl[2].c.stats()}, {"revsaw", im.revsaw.c.stats()},   {"filter.vcf", im.vcf.c.stats()},
	        {"filter.vca", im.vca.c.stats()},  {"filter.a440", im.a440.c.stats()}, {"ext", im.ext.c.stats()}};
}

SolverStats Board::solverStats() const
{
	const auto &im = *m_impl;
	SolverStats s;
	for (const auto &[name, st] : blockStats()) {
		s.solves += st.steps;
		s.substepped += st.substepped;
		s.held += st.held;
		s.softened += st.softened;
		s.retried += st.retried;
		s.failures += st.failures;
		s.dcFailures += st.dcFailures;
	}
	// the oscillators' static shapes, worked out once from their netlists (VcoShape::build)
	s.failures += VcoShape::get().failures;
	s.cutFailures = im.cutFailures;
	for (const auto &v : im.vco)
		s.vcoOverflows += v.overflows();
	return s;
}

std::vector<std::pair<std::string, const circuit::Circuit *>> Board::blockCircuits() const
{
	const auto &im = *m_impl;
	return {{"kbd", &im.kbd.c},         {"contour", &im.contour.c},   {"noise", &im.noise.c},
	        {"modmix", &im.modmix.c},   {"oscctl1", &im.oscctl[0].c}, {"oscctl2", &im.oscctl[1].c},
	        {"oscctl3", &im.oscctl[2].c}, {"revsaw", &im.revsaw.c},   {"filter.vcf", &im.vcf.c},
	        {"filter.vca", &im.vca.c},  {"filter.a440", &im.a440.c}, {"ext", &im.ext.c}};
}

} // namespace minimoog
