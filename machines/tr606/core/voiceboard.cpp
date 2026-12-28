#include "voiceboard.h"

#include "tr606/netlists.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>

namespace tr606 {

// Tools: per-block timing (read once).
const bool kProfile = std::getenv("TR606_PROFILE") != nullptr;

// A trigger edge: the samples run in substeps, the first of them by backward Euler (Circuit::edge).
constexpr int kEdgeSubsteps = 8;
constexpr int kEdgeBackwardEuler = 8;

// The CPU board's logic level (+B) on the data lines and the trigger port.
constexpr double kLogicHigh = 6.0;

namespace {
// Tools: TR606_NETLISTS=DIR reads DIR/<name>.cir in place of a built-in netlist, where there is
// one (experiments without a rebuild).
const char *netlistText(const char *name, const char *builtIn)
{
	static const char *dir = std::getenv("TR606_NETLISTS");
	if (dir == nullptr)
		return builtIn;
	static std::map<std::string, std::string> loaded;
	auto it = loaded.find(name);
	if (it == loaded.end()) {
		std::ifstream f(std::string(dir) + "/" + name + ".cir");
		std::stringstream text;
		if (f)
			text << f.rdbuf();
		it = loaded.emplace(name, f ? text.str() : std::string(builtIn)).first;
	}
	return it->second.c_str();
}

const char *const kSectionNames[kSections] = {"bd", "sd", "toms", "cy", "hats"};

// The board's signals, by name: the shared ones (pulse, dataac, trig, acc, nz, wn, tclk, o1-o6,
// hi, lo), each voice's data line (data.<voice>), each section's output (jack.<section>), and the
// signals between a section's partitions (<section>.<name>).
class Signals {
public:
	int index(const std::string &name)
	{
		const auto it = m_index.find(name);
		if (it != m_index.end())
			return it->second;
		m_index[name] = int(m_values.size());
		m_values.push_back(0);
		return int(m_values.size() - 1);
	}
	double *data() { return m_values.data(); }
	int size() const { return int(m_values.size()); }
	int find(const std::string &name) const
	{
		const auto it = m_index.find(name);
		return it == m_index.end() ? -1 : it->second;
	}
	double operator[](int i) const { return m_values[size_t(i)]; }
	double &operator[](int i) { return m_values[size_t(i)]; }
	void clear() { std::fill(m_values.begin(), m_values.end(), 0.0); }

private:
	std::map<std::string, int> m_index;
	std::vector<double> m_values;
};

bool sharedSignal(const std::string &n)
{
	static const char *const shared[] = {"pulse", "dataac", "trig", "acc", "nz", "wn", "tclk", "o1", "o2",
	                                     "o3", "o4", "o5", "o6", "hi", "lo"};
	for (const char *s : shared)
		if (n == s)
			return true;
	return false;
}

// A netlist's input or output name to the board's signal name, for a block of section `owner`.
std::string signalName(const std::string &n, const char *owner)
{
	if (!n.empty() && n[0] == '@') // a node between a section's partitions
		return std::string(owner ? owner : "board") + "." + n.substr(1);
	if (sharedSignal(n) || owner == nullptr)
		return n;
	if (n == "data")
		return std::string("data.") + owner;
	if (n.size() == 6 && n.rfind("data", 0) == 0) // datalt, dataht, dataoh, datach
		return "data." + n.substr(4);
	if (n == "out")
		return std::string("jack.") + owner;
	return std::string(owner) + "." + n;
}

// One netlist running as a circuit, wired to the signals. A block sleeps (isn't stepped, its
// outputs held) once it has settled; wake() starts it again.
struct Block {
	circuit::Circuit c;
	std::vector<std::pair<int, int>> ins;  // (input index, signal)
	std::vector<std::pair<int, int>> outs; // (output index, signal)
	std::map<std::string, int> controls;
	bool awake = true;
	bool sleeps = true; // false: always runs (the noise generator, the metal source), or its Unit judges it
	bool ownSleep = false; // a partition that may sleep within its awake section (.part ... sleep)
	std::vector<int> partIns;  // its inputs from the section's other partitions (signals)
	std::vector<bool> cutOut;  // which outputs go to the other partitions
	std::vector<bool> backOut; // and of those, which only to partitions run before it
	std::vector<double> partRef; // its partition inputs when it fell asleep
	int judge = -1;      // the output whose movement keeps it awake (a section's jack), or -1: all
	double floor = 1e-5; // outputs under this (volts) count as quiet
	double capMove = 5e-3; // a timing capacitor moving more than this across the window keeps it awake
	int quiet = 0;
	std::vector<double> ref, yRef;
	double seconds = 0;

	void load(const char *text, const char *owner, Signals &sig, const std::map<std::string, double> &params = {})
	{
		const std::string all = std::string(netlistText("models", netlists::models)) + "\n" + text;
		c.load(circuit::Netlist::parse(all, params));
		c.setName(owner ? owner : "board");
		const auto &net = c.netlist();
		ins.clear();
		outs.clear();
		partIns.clear();
		cutOut.clear();
		for (size_t i = 0; i < net.inputs.size(); ++i) {
			ins.push_back({int(i), sig.index(signalName(net.inputs[i], owner))});
			if (!net.inputs[i].empty() && net.inputs[i][0] == '@')
				partIns.push_back(ins.back().second);
		}
		for (size_t o = 0; o < net.outputs.size(); ++o) {
			outs.push_back({int(o), sig.index(signalName(net.outputs[o].name, owner))});
			cutOut.push_back(!net.outputs[o].name.empty() && net.outputs[o].name[0] == '@');
		}
		backOut = cutOut; // until Unit::finish knows the partitions' order
		controls.clear();
		for (size_t k = 0; k < net.controls.size(); ++k)
			controls[net.controls[k]] = int(k);
		ref.reserve(size_t(c.stateCount())); // here, not in the first quiet window (the audio thread)
		yRef.reserve(outs.size());
		partRef.reserve(partIns.size());
		awake = true;
		quiet = 0;
	}
	bool set(const char *name, double v)
	{
		const auto it = controls.find(name);
		if (it == controls.end() || c.controlValue(it->second) == v)
			return false;
		c.setControl(it->second, v);
		wake();
		return true;
	}
	void wake()
	{
		awake = true;
		quiet = 0;
	}
	void settle(double *sig)
	{
		for (const auto &[i, s] : ins)
			c.setInput(i, sig[s]);
		c.solveDc();
		for (const auto &[o, s] : outs)
			sig[s] = c.output(o);
		wake();
	}
	void step(double *sig, int window)
	{
		if (!awake) {
			// a partition asleep on its own wakes when what the others give it moves (20 mV: an
			// envelope's trigger, not its creep)
			bool moved = false;
			for (size_t k = 0; k < partIns.size() && k < partRef.size(); ++k)
				moved = moved || std::abs(sig[partIns[k]] - partRef[k]) > 20e-3;
			if (!moved)
				return;
			wake();
		}
		double *in = c.inputs();
		for (const auto &[i, s] : ins)
			in[i] = sig[s];
		if (kProfile) {
			const auto t0 = std::chrono::steady_clock::now();
			c.step();
			seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		} else {
			c.step();
		}
		const double *yo = c.outputs();
		if (yRef.size() != outs.size())
			yRef.resize(outs.size());
		bool loud = false;
		for (size_t k = 0; k < outs.size(); ++k) {
			const double y = yo[outs[k].first];
			sig[outs[k].second] = y;
			if (quiet == 0)
				yRef[k] = y;
			// a partition sleeping on its own judges by what it passes on down the section, not by
			// what it gives back to the partitions before it (an envelope's last trickle, which creeps)
			if ((judge < 0 || int(k) == judge) && !(ownSleep && backOut[k]))
				loud = loud || std::abs(y - yRef[k]) > floor;
		}
		if (!sleeps)
			return;
		// Sleep once the outputs have stayed quiet for the window and no timing capacitor (0.1 uF and
		// up) has moved more than 5 mV across it.
		if (loud) {
			quiet = 0;
			return;
		}
		const int nx = c.stateCount();
		if (quiet == 0) {
			ref.resize(size_t(nx));
			for (int k = 0; k < nx; ++k)
				ref[size_t(k)] = c.capVoltage(k);
		}
		if (++quiet < window)
			return;
		for (int k = 0; k < nx; ++k)
			if (c.capValue(k) >= 0.1e-6 && std::abs(c.capVoltage(k) - ref[size_t(k)]) > capMove) {
				quiet = 0;
				return;
			}
		partRef.clear();
		for (int k : partIns)
			partRef.push_back(sig[k]);
		awake = false;
	}
};

// A partition sleeping on its own (.part ... sleep) does so once what it passes on is within 0.3
// mV (the TR-808's kOwnFloor: a VCA whose envelope is down).
constexpr double kOwnFloor = 3e-4;

// A section: its netlist whole (one block, which judges itself as Block::step does), or in the
// partitions its .part lines declare, run in order (TR606_FULL: whole). Partitioned, the section
// sleeps as a whole once its jack has stayed within the floor for the window and no timing
// capacitor has moved more than capMove (its partitions' own outputs don't count), and a partition
// marked sleep may sleep on its own within it (the TR-808's Unit).
struct Unit {
	std::vector<Block> blocks;
	int jack = -1; // the section's jack (signal)
	double floor = 1e-5, capMove = 5e-3;
	int quiet = 0;
	double jRef = 0;
	std::vector<double> cRef;
	bool on = true;

	bool parts() const { return blocks.size() > 1; }
	bool awake() const { return parts() ? on : blocks[0].awake; }
	void wake()
	{
		on = true;
		quiet = 0;
		for (auto &b : blocks)
			b.wake();
	}
	// a trigger edge: substeps, backward Euler for its first quarters, and the inputs as a step
	void edge(int substeps, int quarters)
	{
		for (auto &b : blocks) {
			b.c.substeps(substeps);
			b.c.edge(quarters);
			b.c.jump();
		}
	}
	bool set(const char *name, double v)
	{
		bool changed = false;
		for (auto &b : blocks)
			changed = b.set(name, v) || changed;
		if (changed)
			wake();
		return changed;
	}
	void setFloor(double volts)
	{
		floor = volts;
		for (auto &b : blocks)
			b.floor = b.ownSleep ? std::max(volts, kOwnFloor) : volts;
	}
	void setCapMove(double volts)
	{
		capMove = volts;
		for (auto &b : blocks)
			b.capMove = volts;
	}
	// After the blocks are loaded: which outputs go back only to partitions run earlier, and who
	// judges sleep.
	void finish(int jackSignal)
	{
		jack = jackSignal;
		for (size_t k = 0; k < blocks.size(); ++k)
			for (size_t o = 0; o < blocks[k].outs.size(); ++o) {
				bool forward = false;
				for (size_t j = k + 1; j < blocks.size(); ++j) {
					const auto &in = blocks[j].partIns;
					forward = forward || std::find(in.begin(), in.end(), blocks[k].outs[o].second) != in.end();
				}
				blocks[k].backOut[o] = blocks[k].cutOut[o] && !forward;
			}
		if (parts())
			for (auto &b : blocks) {
				b.sleeps = b.ownSleep;
				b.judge = -1;
			}
		cRef.reserve(stateCount()); // (as Block::load's)
		on = true;
		quiet = 0;
	}
	size_t stateCount() const
	{
		size_t n = 0;
		for (const auto &b : blocks)
			n += size_t(b.c.stateCount());
		return n;
	}
	void settle(double *sig)
	{
		// the partitions' operating points, in rounds until they agree on the voltages at their cuts
		// to a nanovolt (a supply's cut through two resistors takes dozens)
		if (!parts()) {
			blocks[0].settle(sig);
			return;
		}
		std::vector<double> last;
		for (int round = 0; round < 500; ++round) {
			for (auto &b : blocks)
				b.settle(sig);
			double moved = round == 0 ? 1.0 : 0.0;
			size_t k = 0;
			for (const auto &b : blocks)
				for (int s : b.partIns) {
					if (k < last.size())
						moved = std::max(moved, std::abs(sig[s] - last[k]));
					if (k >= last.size())
						last.push_back(sig[s]);
					else
						last[k] = sig[s];
					++k;
				}
			if (moved < 1e-9)
				break;
		}
		on = true;
		quiet = 0;
	}
	void step(double *sig, int window)
	{
		if (!parts()) {
			blocks[0].step(sig, window);
			return;
		}
		if (!on)
			return;
		// a partition sleeping on its own needs a quarter of the window: what it passes on is the
		// section's, already under the floor
		for (auto &b : blocks)
			b.step(sig, b.ownSleep ? window / 4 : window);
		const bool loud = quiet == 0 || std::abs(sig[jack] - jRef) > floor;
		if (loud) {
			jRef = sig[jack];
			quiet = 1;
			cRef.clear();
			return;
		}
		if (cRef.empty()) // the window's first quiet sample: the timing capacitors' voltages
			for (const auto &b : blocks)
				for (int k = 0; k < b.c.stateCount(); ++k)
					cRef.push_back(b.c.capVoltage(k));
		if (++quiet < window)
			return;
		size_t idx = 0;
		for (const auto &b : blocks)
			for (int k = 0; k < b.c.stateCount(); ++k, ++idx)
				if (b.c.capValue(k) >= 0.1e-6 && std::abs(b.c.capVoltage(k) - cRef[idx]) > capMove) {
					quiet = 0;
					return;
				}
		on = false;
	}
	circuit::Circuit::Stats stats() const
	{
		circuit::Circuit::Stats s;
		for (const auto &b : blocks) {
			const auto &t = b.c.stats();
			s.steps = std::max(s.steps, t.steps);
			s.iterations += t.iterations;
			s.factorizations += t.factorizations;
			s.linearSteps += t.linearSteps;
			s.linearizations += t.linearizations;
			s.substepped += t.substepped;
			s.failures += t.failures;
			s.softened += t.softened;
			s.nyquist += t.nyquist;
			s.worstResidual = std::max(s.worstResidual, t.worstResidual);
		}
		return s;
	}
};

// An HD14584 Schmitt-trigger RC oscillator: a square wave between 0 and the rail, its edges
// band-limited (polyBLEP). IC16's "+5V" is +6V (Q42) through D44 and D45 (p5 B-28), about
// 6.1 - 2 x 0.65 = 4.8 V (Q46's emitter follower sits below it with Q45 left out).
struct Square {
	double phase = 0, inc = 0, duty = 0.5, level = 4.8;
	void set(double hz, double rate, double d)
	{
		inc = hz / rate;
		duty = d;
	}
	static double blep(double t, double dt)
	{
		if (t < dt) {
			t /= dt;
			return t + t - t * t - 1;
		}
		if (t > 1 - dt) {
			t = (t - 1) / dt;
			return t * t + t + t + 1;
		}
		return 0;
	}
	double next()
	{
		double v = phase < duty ? 1.0 : 0.0;
		v += 0.5 * blep(phase, inc);
		double t2 = phase - duty;
		if (t2 < 0)
			t2 += 1;
		v -= 0.5 * blep(t2, inc);
		phase += inc;
		if (phase >= 1)
			phase -= 1;
		return v * level;
	}
};

// The white source's volts per sample for noiseRms at TP-4: scaled at prepare() from the noise
// circuit's own response (tp4PerRms), so TP-4 reads noiseRms. (TR606_NONOISE, tools: none.)
double whiteScale(double noiseRms, double tp4PerUnit)
{
	if (std::getenv("TR606_NONOISE") || tp4PerUnit <= 0)
		return 0.0;
	return noiseRms / tp4PerUnit;
}

} // namespace

struct VoiceBoard::Impl {
	Signals sig;
	Block trig, noise, metal, mix;
	std::array<Unit, kSections> sections;
	std::array<Square, 6> osc;
	std::mt19937_64 rng{0x606u};
	std::normal_distribution<double> gauss{0.0, 1.0};
	double noiseScale = 0;
	double tp4PerRms = 0; // TP-4's rms for a white source of 1 volt per sample
	double tp4Rms = 0;    // what TP-4 reads with TM3 where the calibration has it
	bool trigger = false, prevTrigger = false;
	uint16_t data = 0;
	int window = 9600;
	int sPulse = 0, sDataAc = 0, sNz = 0, sTclk = 0, sOsc[6] = {}, sData[kVoices] = {}, sJack[kSections] = {};
	int sWn = 0, sWnUp = 0, sMixIn[kSections] = {};
	// The TRIG line's load: each section's current from it (its itrig output), summed into the
	// trigger circuit's iload a sample later (docs/model.md, "The trigger line").
	int sILoad = 0, sITrig[kSections] = {}, sITrig2[kSections] = {}; // a second sense: -1 if the section has none
	// Only while the trigger port is high: Q11 then drives the line from a few ohms, and the load a
	// sample late is a small correction. Between triggers Q11 is off and R44 (4.7k) alone holds the
	// line, against the gates the idle data lines leave open (BD, CY, HT): the same loop a sample
	// late has a gain over 1 there and rings, where the circuit itself solves it at once and the
	// line sits at 0 V. (TR606_NOTRIGLOAD, tools: an ideal TRIG throughout.)
	void loadTrig(double *s) const
	{
		static const bool off = std::getenv("TR606_NOTRIGLOAD") != nullptr;
		if (off || !trigger) {
			s[sILoad] = 0.0;
			return;
		}
		double i = 0;
		for (int k = 0; k < kSections; ++k)
			i += s[sITrig[k]] + (sITrig2[k] >= 0 ? s[sITrig2[k]] : 0.0);
		s[sILoad] = i;
	}
	// The tempo oscillator's pulses into the open hat's shut-off (IC1 pin 10 through D1 and R6 to C41,
	// docs/circuit/hats.md): each about 2.2 us at 4.95 V, under one step of the group. A pulse is given
	// as one step at the level that puts the same charge into C41 (R6 x C41 is 0.84 ms, so the
	// current is the drive over the resistance): the drive scaled by the pulse's share of the step,
	// on top of D1's drop and C41's voltage.
	bool tclkPending = false;
	int sHatsT = 0;
	double tclkLevel(const double *s, double step) const
	{
		constexpr double kWidth = 2.2e-6, kHigh = 4.95, kDrop = 0.6, kDropLess = 0.023; // D1 at the step's smaller current
		const double vc = s[sHatsT];
		return vc + kDrop - kDropLess + std::max(0.0, kHigh - kDrop - vc) * std::min(1.0, kWidth / step);
	}
	// The group: the squares, the metal source and the sections they feed (CY, the hats), the snare
	// (its noise reaches the top octave) and the mixer run `over` steps a board sample (2 below
	// 150 kHz). The other sections' outputs reach the mixer through half-band interpolators, the
	// group's through a delay of the same length; the noise comes up to the group's rate the same way.
	int over = 1;
	double groupStep = 1.0 / 192000; // seconds
	static constexpr Section kGroup[3] = {Section::SD, Section::CY, Section::Hats};
	static bool grouped(Section s) { return s == Section::SD || s == Section::CY || s == Section::Hats; }
	static constexpr int kUpHalf = 8;
	Interpolator upWn;
	std::array<Interpolator, kSections> up;
	std::array<std::vector<double>, kSections> delay;
	int delayPos = 0;
	std::array<double, kSections> jackOut{};

	void stepGroup(double *s, bool mixToo, float *work)
	{
		double upv[kSections][2], wn[2];
		if (over > 1)
			upWn.process(s[sWn], wn);
		else
			wn[0] = s[sWn];
		if (mixToo)
			for (int k = 0; k < kSections; ++k)
				if (!grouped(Section(k))) {
					if (over > 1)
						up[size_t(k)].process(s[sJack[k]], upv[k]);
					else
						upv[k][0] = s[sJack[k]];
				}
		for (int j = 0; j < over; ++j) {
			for (int o = 0; o < 6; ++o)
				s[sOsc[o]] = osc[size_t(o)].next();
			s[sWnUp] = wn[j];
			s[sTclk] = tclkPending ? tclkLevel(s, groupStep) : 0.0;
			tclkPending = false;
			metal.step(s, window * over);
			for (Section g : kGroup)
				sections[size_t(g)].step(s, window * over);
			if (!mixToo)
				continue;
			for (int k = 0; k < kSections; ++k) {
				if (!grouped(Section(k))) {
					s[sMixIn[k]] = upv[k][j];
				} else if (over > 1) {
					auto &d = delay[size_t(k)];
					s[sMixIn[k]] = d[size_t(delayPos)];
					d[size_t(delayPos)] = s[sJack[k]];
				} else {
					s[sMixIn[k]] = s[sJack[k]];
				}
			}
			if (over > 1 && ++delayPos == int(delay[0].size()))
				delayPos = 0;
			mix.step(s, window * over);
			work[j] = float(mix.c.output(0) / kVoltsFullScale);
		}
		for (int k = 0; k < kSections; ++k)
			jackOut[size_t(k)] = s[sJack[k]];
	}
};

Calibration unitCalibration()
{
	// The typical unit: Alex Ball's, Don Solaris', Ed Vargo's and vstplanet's agree on these where
	// the schematic's nominal parts don't (tools/compare/units.py, docs/improvements.md).
	Calibration c;
	// Alex Ball's unit's six oscillators, read off the line spectra of his 12 cymbal and 12 open-hat
	// takes (each with its fundamental and every odd harmonic present; even harmonics 7-24 dB under a
	// 48 % square's): within 7 % of T = 0.291 RC, inside the capacitors' 10 %. DS-606's readable
	// ones (338, 404, 558, 683, 1105 Hz) sit as far above the data sheet's typical.
	c.metalHz = {312.2, 747.7, 1108.2, 389.2, 538.4, 600.15};
	c.parts = {
		// C49 (1 uF / 50 V, the cymbal's slow envelope) leaking 2 M: within the 0.01 CV-or-3 uA a
		// 50 V aluminium electrolytic may leak (1.3 M at 4 V). The cymbal's tail then falls at the
		// units' -32 dB/s (-46.4 dB at 1.0 s against their -45.7; -16 dB/s without), its -40 dB at
		// 0.95 s against 0.72-0.96 (1.57 without). Reverb's unit, held out, decays slower still.
		{"cy.c49leak", 2e6},
		// R181 68k (33k printed): less of the slow envelope in the high band's VCA, whose tail then
		// falls as Alex Ball's and DS-606's through 0.6 s (fitted; the cause isn't found).
		{"cy.r181", 68e3},
		// The low band 1.3 times (2.3 dB) into Q39's VCA: fitted, as R181 (IC15B's gain or the "*"
		// connector's path may differ from the schematic's).
		{"cy.loscale", 1.3},
		// D34 (the high band's VCA) conducting a tenth of the 1S2473 model's current at low voltage
		// (saturation current 0.25 nA for 2.52): the band stops passing sooner as the envelope runs
		// down, and the tail darkens from 0.6 s as Alex Ball's, Ed Vargo's and vstplanet's do (5-8 kHz
		// at 0.8 s -50 dB against -50, -57, -47; -44 before). Fitted (its cause isn't found);
		// DS-606's tail is brighter than all of them.
		{"cy.d34is", 2.5e-10},
		// The snare's resonator: C32/C33 3.4 % high (0.0279 uF, inside their tolerance), Alex Ball's
		// resting 198 Hz (the units 196.5-208.6), and Q17 (the attack switch) with an inverse gain of
		// 3.75 (fitted): the attack sweeps from 268 Hz (2-12 ms) as his does; every unit's plain hit
		// sweeps lower than the generic model's 291 (255-285).
		{"sd.c32", 0.0279e-6},
		{"sd.c33", 0.0279e-6},
		{"sd.q17br", 3.75},
		// The hats' high-pass amplifier: C69/C70 10 % low (0.0009 uF, inside their tolerance). Its
		// corner then sits higher and the swing VCA's 14-20 kHz comes through as on Alex Ball's unit
		// (against the 6.2-8.5 kHz band, from 1.2-2.0 dB under his to within 0.5 dB on the open and
		// closed hat); every set's hats are brighter than the printed values give.
		{"hats.c69", 0.9e-9},
		{"hats.c70", 0.9e-9},
	};
	return c;
}

VoiceBoard::VoiceBoard() : m_impl(std::make_unique<Impl>()) {}
VoiceBoard::~VoiceBoard() = default;

void VoiceBoard::setCalibration(const Calibration &c)
{
	m_cal = c;
	prepare(m_hostRate);
}

void VoiceBoard::prepare(double hostRate)
{
	m_hostRate = hostRate;
	m_factor = hostRate < 80000 ? 2 : 1;
	if (const char *f = std::getenv("TR606_FACTOR")) // tools: force the oversampling
		m_factor = std::max(1, std::atoi(f));
	m_rate = hostRate * m_factor;
	auto &im = *m_impl;
	im.over = m_rate < 150e3 ? 2 : 1;
	if (const char *g = std::getenv("TR606_GROUP")) // tools: the group's factor (1 or 2)
		im.over = std::clamp(std::atoi(g), 1, 2);
	const int stages = m_factor >= 8 ? 3 : m_factor >= 4 ? 2 : m_factor >= 2 ? 1 : 0;
	m_factor = 1 << stages;
	// the mixer runs at the group's rate: one more stage down from there
	m_decimator.setStages(std::min(3, stages + (im.over == 2 ? 1 : 0)));
	if (im.over == 2 && stages == 3)
		im.over = 1;
	m_work.assign(size_t(m_factor * im.over), 0.0f);
	const auto &cal = m_cal;
	auto &sig = im.sig;
	auto params = [&](const char *owner, std::map<std::string, double> p = {}) {
		const std::string prefix = std::string(owner) + ".";
		for (const auto &[k, v] : cal.parts)
			if (k.rfind(prefix, 0) == 0)
				p[k.substr(prefix.size())] = v;
		return p;
	};
	im.trig.load(netlistText("trig", netlists::trig), nullptr, sig, params("trig"));
	{
		std::map<std::string, double> nz;
		if (!cal.lateNoise)
			nz["early"] = 1;
		im.noise.load(netlistText("noise", netlists::noise), nullptr, sig, params("noise", nz));
	}
	im.metal.load(netlistText("metal", netlists::metal), nullptr, sig, params("metal"));
	im.mix.load(netlistText("mix", netlists::mix), nullptr, sig, params("mix"));
	const char *const texts[kSections] = {netlistText("bd", netlists::bd), netlistText("sd", netlists::sd),
	                                      netlistText("toms", netlists::toms), netlistText("cy", netlists::cy),
	                                      netlistText("hats", netlists::hats)};
	static const bool whole = std::getenv("TR606_FULL") != nullptr; // tools: every section unpartitioned
	for (int k = 0; k < kSections; ++k) {
		auto &u = im.sections[size_t(k)];
		const auto split = whole ? std::vector<circuit::Netlist::Partition>{} : circuit::Netlist::partitions(texts[k]);
		const auto pp = params(kSectionNames[k]);
		// (loaded into the blocks already there, as a prepare() again always has: a circuit keeps
		// its solver's learnt choices across a load)
		if (u.blocks.size() != std::max<size_t>(1, split.size()))
			u.blocks.assign(std::max<size_t>(1, split.size()), Block{});
		if (split.empty()) {
			u.blocks[0].load(texts[k], kSectionNames[k], sig, pp);
			u.blocks[0].judge = u.blocks[0].c.netlist().output("out"); // asleep once its jack is quiet, whatever its tools' outputs do
		} else {
			for (size_t j = 0; j < split.size(); ++j) {
				u.blocks[j].load(split[j].text.c_str(), kSectionNames[k], sig, pp);
				u.blocks[j].c.setName(std::string(kSectionNames[k]) + ":" + split[j].name);
				u.blocks[j].ownSleep = split[j].sleeps;
			}
		}
		u.finish(sig.index(std::string("jack.") + kSectionNames[k]));
	}
	im.sHatsT = sig.index("hats.t");
	// the mixer's inputs are the sections' outputs, at its rate (Impl::stepGroup)
	for (int k = 0; k < kSections; ++k) {
		im.sJack[k] = sig.index(std::string("jack.") + kSectionNames[k]);
		im.sMixIn[k] = sig.index(std::string("mixin.") + kSectionNames[k]);
	}
	for (auto &[i, s] : im.mix.ins) {
		const std::string &n = im.mix.c.netlist().inputs[size_t(i)];
		for (int k = 0; k < kSections; ++k)
			if (n == kSectionNames[k])
				s = im.sMixIn[k];
	}
	// Sections fed the noise or the metal squares leak a little of them at rest: they count as quiet
	// within 0.1 mV (under -90 dBFS at the output).
	for (Section s : {Section::SD, Section::Toms, Section::CY, Section::Hats})
		im.sections[size_t(s)].setFloor(1e-4);
	// The cymbal's slow envelope (C49 1 uF, R163 + R164 2 M: 1/e in 1.6 s) creeps down for seconds
	// after its VCAs have shut (the jack under 10 uV by 3 s). A peak detector that only falls can't
	// open them again, and the next hit charges it through D28 over whatever is left: the cymbal
	// sleeps on its jack alone.
	im.sections[size_t(Section::CY)].setCapMove(1e9);
	im.noise.sleeps = false;
	im.metal.sleeps = false;
	const double groupRate = m_rate * im.over;
	im.groupStep = 1.0 / groupRate;
	for (auto &u : im.up)
		u.design(Impl::kUpHalf);
	im.upWn.design(Impl::kUpHalf);
	for (auto &d : im.delay)
		d.assign(size_t(im.up[0].delay()), 0.0);
	for (Block *b : {&im.trig, &im.noise})
		b->c.setRate(m_rate);
	im.metal.c.setRate(groupRate);
	im.mix.c.setRate(groupRate);
	for (int k = 0; k < kSections; ++k)
		for (auto &b : im.sections[size_t(k)].blocks)
			b.c.setRate(Impl::grouped(Section(k)) ? groupRate : m_rate);
	im.sILoad = sig.index("iload");
	for (int k = 0; k < kSections; ++k)
	{
		im.sITrig[k] = sig.index(std::string(kSectionNames[k]) + ".itrig");
		im.sITrig2[k] = sig.find(std::string(kSectionNames[k]) + ".itrig2"); // the toms' second gate
	}
	im.sPulse = sig.index("pulse");
	im.sDataAc = sig.index("dataac");
	im.sNz = sig.index("nz");
	im.sTclk = sig.index("tclk");
	im.sWn = sig.index("wn");
	im.sWnUp = sig.index("wn.up");
	for (int k : {int(Section::SD), int(Section::CY), int(Section::Hats)})
		for (auto &b : im.sections[size_t(k)].blocks)
			for (auto &in : b.ins)
				if (in.second == im.sWn)
					in.second = im.sWnUp;
	for (int k = 0; k < 6; ++k)
		im.sOsc[k] = sig.index("o" + std::to_string(k + 1));
	static const char *const kDataNames[kVoices] = {"data.bd", "data.sd", "data.lt", "data.ht", "data.cy", "data.oh", "data.ch"};
	for (int v = 0; v < kVoices; ++v)
		im.sData[v] = sig.index(kDataNames[v]);
	for (int k = 0; k < 6; ++k) {
		double hz = cal.metalHz[size_t(k)];
		if (k == 0 && !cal.lateCymbal)
			hz *= 680.0 / 330.0; // R226 330k before S/N 148400
		im.osc[size_t(k)].set(hz, groupRate, cal.metalDuty);
	}
	// What TP-5 reads for a white source of 1 V a sample: the noise circuit's response to an
	// impulse at its source, less its response to none (the output sits on IC10b's 7.5 V bias),
	// from its operating point, at the board's rate. The source is scaled with TM3 at the
	// factory's trim (as loaded); TM3 then goes where the calibration has it.
	auto tp5PerUnit = [&](circuit::Circuit c1) {
		const int in = c1.netlist().input("nz"), out = c1.netlist().output("wn");
		if (in >= 0)
			c1.setInput(in, 0.0);
		c1.solveDc();
		circuit::Circuit c0 = c1;
		// a 1 mV impulse: small enough for IC10b to stay linear (a volt would clip it)
		constexpr double kImpulse = 1e-3;
		double energy = 0;
		for (int k = 0; k < int(0.05 * m_rate) && in >= 0 && out >= 0; ++k) {
			c1.setInput(in, k == 0 ? kImpulse : 0.0);
			c1.step();
			c0.step();
			const double d = (c1.output(out) - c0.output(out)) / kImpulse;
			energy += d * d;
		}
		return std::sqrt(energy);
	};
	im.tp4PerRms = tp5PerUnit(im.noise.c);
	im.noiseScale = whiteScale(cal.noiseRms, im.tp4PerRms);
	im.tp4Rms = cal.noiseRms;
	if (cal.tm3 != 0.5) {
		im.noise.set("tm3", cal.tm3);
		im.tp4Rms = im.noiseScale * tp5PerUnit(im.noise.c);
	}
	if (std::getenv("TR606_NOISEDEBUG"))
		std::fprintf(stderr, "noise: rate %g, response energy^0.5 %g, white %g V a sample\n", m_rate, im.tp4PerRms, im.noiseScale);
	im.window = int(0.1 * m_rate);
	setControls(m_controls);
	reset();
}

double VoiceBoard::tp4PerNoiseRms() const
{
	return m_impl->tp4PerRms;
}

double VoiceBoard::tp4Rms() const
{
	return m_impl->tp4Rms;
}

void VoiceBoard::reset()
{
	auto &im = *m_impl;
	auto &sig = im.sig;
	sig.clear();
	im.data = 0;
	im.trigger = im.prevTrigger = false;
	im.tclkPending = false;
	for (int o = 0; o < 6; ++o) {
		im.osc[size_t(o)].phase = im.osc[size_t(o)].duty;
		sig[im.sOsc[o]] = 0;
	}
	for (Block *b : {&im.trig, &im.noise, &im.metal})
		b->settle(sig.data());
	for (auto &b : im.sections)
		b.settle(sig.data());
	// The squares never stop: run the sections they feed until they sleep, settled (at most 2 s).
	// (TR606_WARMFIXED=S, tools: S seconds (2 if 0), however the sections sleep, so that renders
	// whose sections sleep at other times still meet the squares at the same phase.)
	static const char *fixedWarmText = std::getenv("TR606_WARMFIXED");
	static const bool fixedWarm = fixedWarmText != nullptr;
	static const double warmSeconds = fixedWarm && std::atof(fixedWarmText) > 0 ? std::atof(fixedWarmText) : 2.0;
	double *s = sig.data();
	const long warm = long(warmSeconds * m_rate);
	for (long i = 0; i < warm; ++i) {
		im.stepGroup(s, false, nullptr);
		if (!fixedWarm && !im.sections[size_t(Section::CY)].awake() && !im.sections[size_t(Section::Hats)].awake())
			break;
	}
	for (int k = 0; k < kSections; ++k) {
		const double j = s[im.sJack[k]];
		s[im.sMixIn[k]] = j;
		im.jackOut[size_t(k)] = j;
		double two[2];
		im.up[size_t(k)].reset();
		for (int n = 0; n < 4 * Impl::kUpHalf; ++n)
			im.up[size_t(k)].process(j, two);
		std::fill(im.delay[size_t(k)].begin(), im.delay[size_t(k)].end(), j);
	}
	im.delayPos = 0;
	{
		double two[2];
		im.upWn.reset();
		for (int n = 0; n < 4 * Impl::kUpHalf; ++n)
			im.upWn.process(s[im.sWn], two);
	}
	im.mix.settle(s);
	m_decimator.reset();
}

void VoiceBoard::coldStart()
{
	auto &im = *m_impl;
	im.sig.clear();
	auto discharge = [](Block &b) {
		b.c.discharge();
		b.wake();
	};
	for (Block *b : {&im.trig, &im.noise, &im.metal, &im.mix})
		discharge(*b);
	for (auto &u : im.sections) {
		for (auto &b : u.blocks)
			discharge(b);
		u.wake();
	}
}

void VoiceBoard::setControls(const Controls &c)
{
	m_controls = c;
	auto &im = *m_impl;
	im.trig.set("accent", c.accent);
	im.sections[size_t(Section::BD)].set("level", c.bdLevel);
	im.sections[size_t(Section::SD)].set("level", c.sdLevel);
	im.sections[size_t(Section::Toms)].set("level", c.tomLevel);
	im.sections[size_t(Section::CY)].set("level", c.cyLevel);
	im.sections[size_t(Section::Hats)].set("level", c.hatLevel);
	im.mix.set("volume", c.volume);
}

void VoiceBoard::setLines(bool trigger, uint16_t data)
{
	auto &im = *m_impl;
	im.trigger = trigger;
	im.data = data;
}

void VoiceBoard::render(float *out, int n, const uint8_t *tclk)
{
	auto &im = *m_impl;
	double *s = im.sig.data();
	for (int i = 0; i < n; ++i) {
		if (tclk && tclk[i])
			im.tclkPending = true;
		for (int k = 0; k < m_factor; ++k) {
			const uint16_t data = im.data;
			s[im.sPulse] = im.trigger ? kLogicHigh : 0.0;
			s[im.sDataAc] = data & kBitAC ? kLogicHigh : 0.0;
			for (int v = 0; v < kVoices; ++v)
				s[im.sData[v]] = data & (1u << v) ? kLogicHigh : 0.0;
			if (im.trigger != im.prevTrigger) {
				// a trigger edge: wake the trigger circuit and the sections it reaches, and step them
				// finely through it
				im.trig.wake();
				im.trig.c.substeps(kEdgeSubsteps);
				im.trig.c.edge(kEdgeBackwardEuler);
				im.trig.c.jump();
				bool reached[kSections] = {};
				for (int v = 0; v < kVoices; ++v)
					if (data & (1u << v))
						reached[int(sectionOf(Voice(v)))] = true;
				for (int k = 0; k < kSections; ++k)
					if (reached[k]) {
						auto &b = im.sections[size_t(k)];
						const int m = Impl::grouped(Section(k)) ? im.over : 1;
						b.wake();
						b.edge(kEdgeSubsteps * m, kEdgeBackwardEuler * m);
					}
				im.mix.wake();
				im.prevTrigger = im.trigger;
			}
			im.trig.step(s, im.window);
			s[im.sNz] = im.gauss(im.rng) * im.noiseScale;
			im.noise.step(s, im.window);
			bool any = false;
			for (int k = 0; k < kSections; ++k) {
				if (Impl::grouped(Section(k)))
					continue;
				im.sections[size_t(k)].step(s, im.window);
				any = any || im.sections[size_t(k)].awake();
			}
			for (Section g : Impl::kGroup)
				any = any || im.sections[size_t(g)].awake();
			if (any)
				im.mix.wake();
			im.stepGroup(s, true, &m_work[size_t(k * im.over)]);
			im.loadTrig(s);
		}
		out[i] = m_decimator.factor() == 1 ? m_work[0] : m_decimator.process(m_work.data());
	}
}

double VoiceBoard::signal(const std::string &name) const
{
	const int i = m_impl->sig.find(name);
	return i < 0 ? -1e9 : m_impl->sig[i];
}

double VoiceBoard::sectionOut(Section s) const
{
	return m_impl->jackOut[size_t(s)];
}

bool VoiceBoard::sectionAwake(Section s) const
{
	return m_impl->sections[size_t(s)].awake();
}

bool VoiceBoard::asleep() const
{
	const auto &im = *m_impl;
	if (im.trig.awake || im.mix.awake || im.trigger)
		return false;
	for (const auto &u : im.sections)
		if (u.awake())
			return false;
	return true;
}

std::string VoiceBoard::blockReport() const
{
	const auto &im = *m_impl;
	std::string r;
	char line[256];
	auto one = [&](const Block &b) {
		const auto &t = b.c.stats();
		if (t.steps == 0)
			return;
		std::snprintf(line, sizeof line, "  %-8s %2d ports %2d states %8lld steps  %5.2f it/step  %5.1f %% linear  %.3f s%s\n",
		              b.c.name().c_str(), b.c.portCount(), b.c.stateCount(), (long long)t.steps, double(t.iterations) / double(t.steps),
		              100.0 * double(t.linearSteps) / double(t.steps), b.seconds,
		              t.failures ? ("  " + std::to_string(t.failures) + " failed").c_str() : "");
		r += line;
	};
	for (const Block *b : {&im.trig, &im.noise, &im.metal, &im.mix})
		one(*b);
	for (const auto &u : im.sections)
		for (const auto &b : u.blocks)
			one(b);
	return r;
}

std::vector<std::pair<std::string, double>> VoiceBoard::profile() const
{
	const auto &im = *m_impl;
	std::vector<std::pair<std::string, double>> r;
	for (const auto &[b, name] : std::initializer_list<std::pair<const Block *, const char *>>{
	         {&im.trig, "trig"}, {&im.noise, "noise"}, {&im.metal, "metal"}, {&im.mix, "mix"}})
		r.push_back({name, b->seconds});
	for (const auto &u : im.sections)
		for (const auto &b : u.blocks)
			r.push_back({b.c.name(), b.seconds});
	return r;
}

std::vector<VoiceBoard::SolverStats> VoiceBoard::solverStats() const
{
	const auto &im = *m_impl;
	std::vector<SolverStats> r;
	const std::pair<const Block *, const char *> common[] = {{&im.trig, "trig"}, {&im.noise, "noise"}, {&im.metal, "metal"}};
	for (const auto &[b, name] : common)
		r.push_back({kCommonUnit, name, b->c.stats()});
	for (int k = 0; k < kSections; ++k)
		r.push_back({k, kSectionNames[k], im.sections[size_t(k)].stats()});
	r.push_back({kMixUnit, "mix", im.mix.c.stats()});
	return r;
}

} // namespace tr606
