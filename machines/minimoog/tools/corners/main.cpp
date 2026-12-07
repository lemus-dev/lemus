// minimoogcorners: the controls' extremes, checked for what the other checks can't see. Every other
// check compares against something (the service manual, SPICE, the dense solver, real recordings,
// golden renders) only where that something exists; this one renders the corners nobody recorded
// (CUTOFF and EMPHASIS at both ends with KEYBOARD CONTROL on and the contour at full AMOUNT, every
// RANGE and WAVEFORM, oscillator 3 modulating the filter and the oscillators at full MOD, the noise,
// the PHONES-to-EXT cable, the contours' and GLIDE's extremes, both ends of the keyboard and past
// them, fast sweeps and per-block jumps) through the plugin's processor at 44.1 and 48 kHz, and a
// subset at 32, 96 and 192 kHz (where the internal rate's oversampling is 8x, 2x and 1x), and fails
// on:
//   - any circuit sample that didn't converge, even retried (minimoog::SolverStats::failures, every
//     block): an unconverged sample is taken as it stands and is silent in every other check;
//   - an operating point that didn't converge (a block starting from where it was), a reset whose
//     filter-board partitions didn't agree on their cut, an oscillator sample with more events than
//     its block model takes (SolverStats::dcFailures, cutFailures, vcoOverflows);
//   - broadband noise where nothing should make it: a case whose median spectral flatness (40 Hz-
//     16 kHz, 2048-sample windows above -70 dBFS) passes kNoiseFlatness. Tones, chirps and thumps
//     sit far below it; a filter self-oscillating as white noise (the SH-101's and MS-20's old
//     bugs) measured 0.39-0.50. Not checked (Case::unflat, counted in the summary): a noise source
//     in the mixer or the modulation, the PHONES-to-EXT cable, notes that are clicks (contours at
//     0), and oscillator 3 sweeping a self-oscillating filter at an audio rate while oscillators 1
//     and 2 drive it, which is chaotic by nature (cases()); their solves are checked as the others';
//   - output that isn't finite, or peaks past kMaxPeak;
//   - a key that leaves a contour at rest: the trigger sweep (ATTACK in steps of 0.02 of the
//     rotation, the other contour's and DECAY/SUSTAIN at their ends) presses one key once the
//     contours have settled and wants both contour generators' outputs to fire: to peak
//     kTriggerPeak above where they were (a fast attack), still be rising at the end, kTriggerSlope
//     in its last 50 ms (a slow one), or rise kTriggerRise from a rest that had settled (one that
//     peaks and falls between two of the blocks the board is read at). A solve that converges on the
//     wrong side of the trigger's switching is silent in every other check: the note doesn't sound.
// It also reports the samples taken in shorter steps, held in quarters, and retried.
//
//   minimoogcorners [--rate HZ] [--only TEXT] [--list] [--jobs N] [--wav DIR] [--blocks]
//
// --rate runs every case at that rate only; --wav writes each case's render to
// DIR/<rate>-<case>.wav, to listen to one; --blocks prints each failing case's circuits' counts.
//
// Exit status 0 when every case passes. About a minute on an M5 Max.
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace {

using Id = MinimoogProcessor::Id;

constexpr double kNoiseFlatness = 0.2;
constexpr double kTriggerPeak = 0.5;   // volts above the rest: a fast attack's peak (4.5-5.3 V)
constexpr double kTriggerSlope = 0.005; // volts in the last 50 ms: the slowest attack (ATTACK 10) rises about 0.7 V/s
constexpr double kTriggerRise = 0.01;     // volts above a settled rest (kTriggerSettled in the 50 ms before the key)
constexpr double kTriggerSettled = 0.001;
constexpr double kTriggerKey = 0.3;   // seconds: the contours have settled from the power-on by then
constexpr float kMaxPeak = 4.0f; // well past anything HIGH OUTPUT reaches (about 1.6: 10 V)
constexpr double kPi = 3.14159265358979;

void set(MinimoogProcessor &p, const std::string &id, float plain)
{
	auto *param = p.params().getParameter(id);
	if (param == nullptr) {
		std::fprintf(stderr, "no parameter %s\n", id.c_str());
		std::abort();
	}
	param->setValueNotifyingHost(param->convertTo0to1(plain));
}

using Params = std::vector<std::pair<std::string, float>>;

struct Case {
	std::string name;
	Params params;
	// Why the flatness check doesn't apply, if it doesn't: a noise source (in the mixer or the
	// modulation), the PHONES-to-EXT cable, clicks, or a case chaotic by nature (cases())
	std::string unflat;
	bool allRates = false; // also at 32, 96 and 192 kHz
	double seconds = 1.2;
	double step = 0.12; // between notes
	enum Keys { Ends, Past, Fast, None, One } keys = Ends; // One: MIDI 60 from kTriggerKey, held
	bool trigger = false; // the trigger sweep: both contours must leave their rest after the key
	// Per block, given the time and the block's index: automation.
	std::function<void(MinimoogProcessor &, double, int)> automate;
	bool bend = false, modWheel = false; // the PITCH wheel swept full down and up; MOD swept 0-10-0
	int powerCycleBlock = -1;            // POWER off for this block, then on (a power-on)
};

// The keys: both ends of the keyboard (MIDI 41 and 84 are its ends) and between, short and legato;
// Past: MIDI 0-127, the string extended past both ends; Fast: the ends at 30 ms.
juce::MidiBuffer notes(double rate, const Case &k)
{
	juce::MidiBuffer m;
	static const int ends[] = {41, 84, 60, 79, 41, 72, 53, 84};
	static const int past[] = {0, 127, 24, 108, 41, 84, 12, 120};
	const int *keys = k.keys == Case::Past ? past : ends;
	const double step = k.keys == Case::Fast ? 0.03 : k.step;
	int i = 0;
	if (k.keys == Case::One) {
		m.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), int(kTriggerKey * rate));
		return m;
	}
	if (k.keys != Case::None && k.keys != Case::One)
		for (double t = 0.02; t < k.seconds - 0.25; t += step, ++i) {
			const int key = keys[i % 8];
			const bool legato = i % 3 == 2;
			m.addEvent(juce::MidiMessage::noteOn(1, key, juce::uint8(100)), int(t * rate));
			m.addEvent(juce::MidiMessage::noteOff(1, key), int((t + (legato ? 1.3 : 0.6) * step) * rate));
		}
	if (k.bend || k.modWheel)
		for (double t = 0; t < k.seconds; t += 0.01) {
			const double v = std::sin(t * 2 * kPi * 3);
			if (k.bend)
				m.addEvent(juce::MidiMessage::pitchWheel(1, std::clamp(int(8192 + 8191 * v), 0, 16383)), int(t * rate));
			if (k.modWheel)
				m.addEvent(juce::MidiMessage::controllerEvent(1, 1, std::clamp(int(63.5 - 63.5 * std::cos(t * 2 * kPi)), 0, 127)),
				           int(t * rate));
		}
	return m;
}

// The usual starting point of a case: KEYBOARD CONTROL 1 and 2 on (the filter follows the keys to
// both ends), the loudness contour held open while a key is down, VOLUME 10.
Params base()
{
	return {{Id::kbd1, 1},    {Id::kbd2, 1},     {Id::lAttack, 0}, {Id::lDecay, 0.3f}, {Id::lSustain, 1},
	        {Id::fAttack, 0}, {Id::fDecay, 0.3f}, {Id::fSustain, 0.5f}, {Id::volume, 1}};
}

Params operator+(Params a, const Params &b)
{
	a.insert(a.end(), b.begin(), b.end());
	return a;
}

std::string fmt(const char *f, double a, double b = 0, double c = 0)
{
	char n[128];
	std::snprintf(n, sizeof n, f, a, b, c);
	return n;
}

std::vector<Case> cases()
{
	std::vector<Case> c;
	auto add = [&](Case k) { c.push_back(std::move(k)); };
	// The filter: CUTOFF x EMPHASIS x the contour at full AMOUNT or none x what the mixer feeds it
	// (oscillator 1's sawtooth; all three at 2' and full VOLUME, driving it hard; nothing, the
	// self-oscillation alone).
	const float cutoffs[] = {0, 0.25f, 0.5f, 0.7f, 0.85f, 1};
	const float emphases[] = {0, 0.5f, 0.75f, 0.9f, 1};
	const char *srcName[] = {"saw", "hard", "none"};
	for (float co : cutoffs)
		for (float em : emphases)
			for (int env = 0; env < 2; ++env)
				for (int src = 0; src < 3; ++src) {
					Case k;
					k.name = fmt("cutoff %.2f emphasis %.2f contour %.0f ", co, em, env) + srcName[src];
					Params p = {{Id::cutoff, co}, {Id::emphasis, em}, {Id::amount, float(env)}};
					if (src == 1)
						p = p + Params{{Id::on2, 1}, {Id::on3, 1}, {Id::vol2, 1}, {Id::vol3, 1}, {Id::range1, 5}, {Id::range2, 5}, {Id::range3, 5}, {Id::freq2, 0.6f}};
					if (src == 2)
						p.push_back({Id::on1, 0});
					k.params = base() + p;
					k.allRates = (co == 0 || co == 1) && (em == 0 || em == 1) && src != 0;
					add(k);
				}
	// Every RANGE and WAVEFORM, the three oscillators together (2 and 3 detuned), the filter
	// fairly open and resonant.
	const char *waves[] = {"triangle", "shark tooth/reverse saw", "sawtooth", "square", "wide", "narrow"};
	const char *ranges[] = {"LO", "32'", "16'", "8'", "4'", "2'"};
	for (int r = 0; r < 6; ++r)
		for (int w = 0; w < 6; ++w) {
			Case k;
			k.name = std::string("oscillators ") + ranges[r] + " " + waves[w];
			k.params = base() + Params{{Id::cutoff, 0.8f}, {Id::emphasis, 0.7f}, {Id::on2, 1}, {Id::on3, 1}, {Id::vol2, 1}, {Id::vol3, 1},
			                           {Id::range1, float(r)}, {Id::range2, float(r)}, {Id::range3, float(r)},
			                           {Id::wave1, float(w)}, {Id::wave2, float(w)}, {Id::wave3, float(w)},
			                           {Id::freq2, 0.3f}, {Id::freq3, 0.7f}};
			k.allRates = (r == 0 || r == 5) && (w == 2 || w == 5);
			add(k);
		}
	// Oscillator 3 modulating the filter and oscillators 1 and 2 at full MOD (the wheel at 10):
	// every RANGE, four waveforms, not in the mixer and off the keyboard. At EMPHASIS 7, just under
	// where the filter starts to oscillate (7.74), and at 9, where it does: a self-oscillating filter
	// swept over octaves at an audio rate while oscillators 1 and 2 drive it is chaotic by nature
	// (its spectrum continuous over a long window at any step size, tolerance or rate, with the
	// solver converging everywhere; alone, with nothing driving it, it is periodic), so those are
	// checked for everything but flatness (but for the square, which steps it between two places).
	const int modWaves[] = {0, 1, 2, 3};
	for (float em : {0.7f, 0.9f})
		for (int r = 0; r < 6; ++r)
			for (int w : modWaves) {
				Case k;
				k.name = std::string("osc 3 modulating, ") + ranges[r] + " " + (w == 1 ? "reverse sawtooth" : waves[w]) +
				         fmt(", EMPHASIS %.0f", em * 10);
				k.params = base() + Params{{Id::cutoff, 0.6f}, {Id::emphasis, em}, {Id::oscMod, 1}, {Id::filterMod, 1}, {Id::modMix, 0},
				                           {Id::on3, 0}, {Id::range3, float(r)}, {Id::wave3, float(w)}, {Id::osc3Control, 0}, {Id::on2, 1}, {Id::vol2, 1}};
				k.automate = [](MinimoogProcessor &p, double, int b) {
					if (b == 0)
						p.setModWheel(1.0);
				};
				if (em > 0.8f && r > 0 && w != 3) // a square's two levels don't sweep it
					k.unflat = "chaotic";
				k.allRates = r == 5 && w == 3;
				add(k);
			}
	{
		Case k{"osc 3 modulating at 2', CUTOFF 10, EMPHASIS 10"};
		k.params = base() + Params{{Id::cutoff, 1}, {Id::emphasis, 1}, {Id::amount, 1}, {Id::oscMod, 1}, {Id::filterMod, 1}, {Id::on3, 1},
		                           {Id::vol3, 1}, {Id::range3, 5}, {Id::wave3, 3}, {Id::osc3Control, 0}};
		k.automate = [](MinimoogProcessor &p, double, int b) {
			if (b == 0)
				p.setModWheel(1.0);
		};
		k.allRates = true;
		add(k);
	}
	// Noise: in the mixer, and as the modulation (MODULATION MIX at 10 and halfway).
	for (int pink = 0; pink < 2; ++pink)
		for (float em : {0.5f, 1.0f}) {
			Case k;
			k.name = std::string("noise ") + (pink ? "pink" : "white") + fmt(" in the mixer, EMPHASIS %.0f", em * 10);
			k.params = base() + Params{{Id::on1, 0}, {Id::onNoise, 1}, {Id::volNoise, 1}, {Id::noise, float(pink)}, {Id::cutoff, 0.85f},
			                           {Id::emphasis, em}};
			k.unflat = "noise";
			k.allRates = em == 1;
			add(k);
		}
	for (float mix : {0.5f, 1.0f}) {
		Case k{fmt("noise modulating, MODULATION MIX %.0f", mix * 10)};
		k.params = base() + Params{{Id::cutoff, 0.6f}, {Id::emphasis, 0.9f}, {Id::oscMod, 1}, {Id::filterMod, 1}, {Id::modMix, mix}};
		k.automate = [](MinimoogProcessor &p, double, int b) {
			if (b == 0)
				p.setModWheel(1.0);
		};
		k.unflat = "noise";
		add(k);
	}
	// EXT: the input on with nothing in it (its pre-amplifier's hiss), and the PHONES-to-EXT cable.
	{
		Case k{"EXT on, nothing in the jack, EXTERNAL INPUT VOLUME 10"};
		k.params = base() + Params{{Id::onExt, 1}, {Id::volExt, 1}, {Id::cutoff, 0.85f}, {Id::emphasis, 0.9f}};
		k.unflat = "noise"; // its pre-amplifier's hiss
		add(k);
	}
	for (float vol : {0.5f, 1.0f})
		for (float em : {0.0f, 1.0f}) {
			Case k{fmt("PHONES to EXT, VOLUME and PHONES %.0f, EMPHASIS %.0f", vol * 10, em * 10)};
			k.params = base() + Params{{Id::phonesToExt, 1}, {Id::onExt, 1}, {Id::volExt, vol}, {Id::phones, vol}, {Id::cutoff, 0.85f},
			                           {Id::emphasis, em}};
			k.unflat = "feedback"; // the patch can scream
			k.allRates = vol == 1 && em == 1;
			add(k);
		}
	// The contours and GLIDE at their ends.
	for (float t : {0.0f, 1.0f})
		for (float s : {0.0f, 1.0f})
			for (int decay = 0; decay < 2; ++decay) {
				Case k{fmt("contours ATTACK/DECAY %.0f SUSTAIN %.0f, DECAY switch %.0f", t * 10, s * 10, decay)};
				k.params = base() + Params{{Id::fAttack, t}, {Id::fDecay, t},   {Id::fSustain, s}, {Id::lAttack, t}, {Id::lDecay, t},
				                           {Id::lSustain, s}, {Id::amount, 1}, {Id::cutoff, 0.3f}, {Id::emphasis, 0.9f}, {Id::decay, float(decay)}};
				k.seconds = 2.0;
				k.step = 0.3;
				k.allRates = t == 0 && s == 0 && decay == 1;
				if (t == 0 && s == 0)
					k.unflat = "clicks"; // each note a 3 ms click: broadband by nature
				add(k);
			}
	for (float em : {0.0f, 1.0f}) {
		Case k{fmt("GLIDE 10, EMPHASIS %.0f", em * 10)};
		k.params = base() + Params{{Id::glide, 1}, {Id::glideOn, 1}, {Id::cutoff, 0.7f}, {Id::emphasis, em}};
		k.seconds = 2.5;
		k.step = 0.4;
		add(k);
	}
	// Keys: past both ends of the keyboard, and fast.
	for (float co : {0.0f, 1.0f})
		for (float em : {0.0f, 1.0f}) {
			Case k{fmt("keys MIDI 0-127, CUTOFF %.0f, EMPHASIS %.0f", co * 10 - 5, em * 10)};
			k.params = base() + Params{{Id::cutoff, co}, {Id::emphasis, em}, {Id::amount, 1}};
			k.keys = Case::Past;
			k.allRates = true;
			add(k);
		}
	{
		Case k{"keys at 30 ms, both ends, EMPHASIS 10, contour 10"};
		k.params = base() + Params{{Id::cutoff, 0.5f}, {Id::emphasis, 1}, {Id::amount, 1}, {Id::fDecay, 0}, {Id::fSustain, 0}};
		k.keys = Case::Fast;
		add(k);
	}
	// Sweeps and jumps, a block at a time (512 samples).
	auto sweep = [&](const char *name, Params p, std::function<void(MinimoogProcessor &, double, int)> f, bool all = false) {
		Case k{name};
		k.params = base() + p;
		k.seconds = 2.0;
		k.automate = std::move(f);
		k.allRates = all;
		add(k);
	};
	auto cosine = [](double t) { return float(0.5 - 0.5 * std::cos(t * kPi)); };
	sweep("CUTOFF swept 0-10-0 in 2 s, EMPHASIS 10", {{Id::emphasis, 1}},
	      [cosine](MinimoogProcessor &p, double t, int) { set(p, Id::cutoff, cosine(t)); }, true);
	sweep("CUTOFF swept 0-10-0 in 2 s, EMPHASIS 10, no oscillator", {{Id::emphasis, 1}, {Id::on1, 0}},
	      [cosine](MinimoogProcessor &p, double t, int) { set(p, Id::cutoff, cosine(t)); });
	sweep("EMPHASIS swept 0-10-0 at CUTOFF 10", {{Id::cutoff, 1}},
	      [cosine](MinimoogProcessor &p, double t, int) { set(p, Id::emphasis, cosine(t)); });
	sweep("CUTOFF jumps 0 / 10 each block, EMPHASIS 10", {{Id::emphasis, 1}},
	      [](MinimoogProcessor &p, double, int b) { set(p, Id::cutoff, b % 2 ? 1.f : 0.f); }, true);
	sweep("EMPHASIS jumps 0 / 10 each block, CUTOFF 8.5", {{Id::cutoff, 0.85f}},
	      [](MinimoogProcessor &p, double, int b) { set(p, Id::emphasis, b % 2 ? 1.f : 0.f); });
	sweep("AMOUNT jumps 0 / 10 each block, EMPHASIS 9", {{Id::emphasis, 0.9f}, {Id::cutoff, 0.4f}},
	      [](MinimoogProcessor &p, double, int b) { set(p, Id::amount, b % 2 ? 1.f : 0.f); });
	sweep("VOLUME jumps 0 / 10 each block", {{Id::emphasis, 0.9f}, {Id::cutoff, 0.8f}},
	      [](MinimoogProcessor &p, double, int b) { set(p, Id::volume, b % 2 ? 1.f : 0.f); });
	sweep("RANGE jumps LO / 2' each block", {{Id::emphasis, 0.8f}, {Id::cutoff, 0.8f}, {Id::on2, 1}, {Id::vol2, 1}},
	      [](MinimoogProcessor &p, double, int b) {
		      set(p, Id::range1, b % 2 ? 5.f : 0.f);
		      set(p, Id::range2, b % 2 ? 0.f : 5.f);
	      });
	sweep("WAVEFORM steps each block", {{Id::emphasis, 0.8f}, {Id::cutoff, 0.8f}, {Id::on3, 1}, {Id::vol3, 1}},
	      [](MinimoogProcessor &p, double, int b) {
		      set(p, Id::wave1, float(b % 6));
		      set(p, Id::wave3, float((b + 3) % 6));
	      });
	sweep("TUNE and FREQUENCY 2/3 jump end to end each block", {{Id::emphasis, 0.9f}, {Id::cutoff, 0.8f}, {Id::on2, 1}, {Id::on3, 1}},
	      [](MinimoogProcessor &p, double, int b) {
		      set(p, Id::tune, b % 2 ? 1.f : 0.f);
		      set(p, Id::freq2, b % 2 ? 0.f : 1.f);
		      set(p, Id::freq3, b % 2 ? 1.f : 0.f);
	      });
	sweep("mixer switches toggle each block", {{Id::emphasis, 0.9f}, {Id::cutoff, 0.8f}, {Id::vol2, 1}, {Id::vol3, 1}},
	      [](MinimoogProcessor &p, double, int b) {
		      set(p, Id::on1, float(b % 2));
		      set(p, Id::on2, float((b / 2) % 2));
		      set(p, Id::on3, float((b / 4) % 2));
	      });
	sweep("A-440 toggles every 8 blocks, EMPHASIS 10", {{Id::emphasis, 1}, {Id::cutoff, 0.7f}},
	      [](MinimoogProcessor &p, double, int b) { set(p, Id::a440, float((b / 8) % 2)); });
	{
		Case k{"PITCH wheel swept full, CUTOFF 9, EMPHASIS 10"};
		k.params = base() + Params{{Id::cutoff, 0.9f}, {Id::emphasis, 1}, {Id::on2, 1}, {Id::vol2, 1}};
		k.bend = true;
		k.seconds = 2.0;
		add(k);
	}
	{
		Case k{"MOD wheel swept, osc 3 at 8' into both, EMPHASIS 10"};
		k.params = base() + Params{{Id::cutoff, 0.6f}, {Id::emphasis, 1}, {Id::oscMod, 1}, {Id::filterMod, 1}, {Id::range3, 3}, {Id::wave3, 2}};
		k.modWheel = true;
		k.seconds = 2.0;
		add(k);
	}
	{
		Case k{"POWER off and on mid-note, EMPHASIS 10"};
		k.params = base() + Params{{Id::cutoff, 0.8f}, {Id::emphasis, 1}};
		k.seconds = 2.0;
		k.powerCycleBlock = 40;
		k.allRates = true;
		add(k);
	}
	// The trigger sweep: each contour's ATTACK through its whole rotation, with its DECAY and SUSTAIN
	// at 0 and at 5, the other contour's ATTACK at 0 and 8 and its DECAY 0 or 5 with SUSTAIN 0,
	// AMOUNT OF CONTOUR 0 and 5 (it loads the filter contour's output).
	for (const bool loud : {true, false})
		for (int a = 0; a <= 50; ++a)
			for (const float ds : {0.0f, 0.5f})
				for (const float other : {0.0f, 0.8f})
					for (const float od : {0.0f, 0.5f})
						for (const float amount : {0.0f, 0.5f}) {
						const char *mine = loud ? "LOUDNESS" : "FILTER";
						Case k{std::string("trigger: ") + mine + fmt(" ATTACK %.2f, DECAY and SUSTAIN %.0f", a * 0.02, ds * 10) +
						       fmt(", the other's ATTACK %.0f, DECAY %.0f", other * 10, od * 10) + fmt(", AMOUNT %.0f", amount * 10)};
						const auto [at, de, su] = loud ? std::tuple{Id::lAttack, Id::lDecay, Id::lSustain} : std::tuple{Id::fAttack, Id::fDecay, Id::fSustain};
						const auto [oa, odc, osu] = loud ? std::tuple{Id::fAttack, Id::fDecay, Id::fSustain} : std::tuple{Id::lAttack, Id::lDecay, Id::lSustain};
						k.params = base() + Params{{at, a * 0.02f}, {de, ds}, {su, ds}, {oa, other}, {odc, od}, {osu, 0.0f}, {Id::amount, amount}};
						k.keys = Case::One;
						k.trigger = true;
						k.seconds = kTriggerKey + 0.12;
						k.unflat = "trigger sweep";
						add(k);
						}
	{
		Case k{"no key, A-440 on, EMPHASIS 10"};
		k.params = base() + Params{{Id::a440, 1}, {Id::emphasis, 1}, {Id::cutoff, 1}};
		k.keys = Case::None;
		add(k);
	}
	return c;
}

// Median spectral flatness over 40 Hz-16 kHz, Hann windows above -70 dBFS, about 46 ms long (2048
// samples at 44.1 and 48 kHz; at 22.05 kHz 2048 samples took in twice the keys' changes, and the
// windows straddling them made a glide's median 0.3).
double medianFlatness(const std::vector<float> &x, double rate)
{
	int n = 512;
	while (n < 8192 && std::abs(2.0 * n - 0.0464 * rate) < std::abs(double(n) - 0.0464 * rate))
		n *= 2;
	std::vector<double> flat;
	std::vector<std::complex<double>> a(static_cast<size_t>(n));
	for (size_t start = 0; start + size_t(n) <= x.size(); start += size_t(n)) {
		double e = 0;
		for (int i = 0; i < n; ++i)
			e += double(x[start + size_t(i)]) * x[start + size_t(i)];
		if (std::sqrt(e / n) < 3.2e-4)
			continue;
		for (int i = 0; i < n; ++i)
			a[size_t(i)] = x[start + size_t(i)] * (0.5 - 0.5 * std::cos(2 * kPi * i / n));
		// Radix-2 FFT.
		for (int i = 1, j = 0; i < n; ++i) {
			int bit = n >> 1;
			for (; j & bit; bit >>= 1)
				j ^= bit;
			j ^= bit;
			if (i < j)
				std::swap(a[size_t(i)], a[size_t(j)]);
		}
		for (int len = 2; len <= n; len <<= 1) {
			const std::complex<double> w = std::polar(1.0, -2 * kPi / len);
			for (int i = 0; i < n; i += len) {
				std::complex<double> wk = 1;
				for (int k = 0; k < len / 2; ++k, wk *= w) {
					const auto u = a[size_t(i + k)], v = a[size_t(i + k + len / 2)] * wk;
					a[size_t(i + k)] = u + v;
					a[size_t(i + k + len / 2)] = u - v;
				}
			}
		}
		const int lo = int(std::ceil(40.0 * n / rate)), hi = std::min(int(16000.0 * n / rate), n / 2);
		double lg = 0, ar = 0;
		for (int k = lo; k <= hi; ++k) {
			const double p = std::norm(a[size_t(k)]) + 1e-30;
			lg += std::log(p);
			ar += p;
		}
		const int m = hi - lo + 1;
		flat.push_back(std::exp(lg / m) / (ar / m));
	}
	if (flat.empty())
		return 0;
	std::nth_element(flat.begin(), flat.begin() + long(flat.size() / 2), flat.end());
	return flat[flat.size() / 2];
}

struct Result {
	minimoog::SolverStats solver;
	std::string blocks; // the circuits with failures, retries or failed operating points
	double flatness = 0;
	float peak = 0;
	bool finite = true;
	double rise[2] = {0, 0};  // the trigger sweep: how far the loudness and filter contours rose after the key
	double slope[2] = {0, 0}; // and how far they rose in the last 50 ms
	double drift[2] = {0, 0}; // and moved in the 50 ms before the key
	double seconds = 0; // wall time
};

Result run(const Case &k, double rate, const std::string &wavDir)
{
	const auto t0 = std::chrono::steady_clock::now();
	MinimoogProcessor p;
	for (const auto &q : k.params)
		set(p, q.first, q.second);
	const int block = 512;
	p.setPlayConfigDetails(0, 2, rate, block);
	p.prepareToPlay(rate, block);
	const int total = int(k.seconds * rate);
	const juce::MidiBuffer all = notes(rate, k);
	std::vector<float> out(static_cast<size_t>(total));
	juce::AudioBuffer<float> buf(2, block);
	Result r;
	double rest[2] = {0, 0}, rest0[2] = {0, 0}, before[2] = {0, 0};
	int b = 0;
	for (int pos = 0; pos < total; pos += block, ++b) {
		const int n = std::min(block, total - pos);
		buf.setSize(2, n, false, false, true);
		buf.clear();
		juce::MidiBuffer midi;
		for (const auto m : all)
			if (m.samplePosition >= pos && m.samplePosition < pos + n)
				midi.addEvent(m.getMessage(), m.samplePosition - pos);
		if (k.automate)
			k.automate(p, pos / rate, b);
		if (k.powerCycleBlock >= 0 && (b == k.powerCycleBlock || b == k.powerCycleBlock + 1))
			set(p, Id::power, b == k.powerCycleBlock ? 0.f : 1.f);
		p.processBlock(buf, midi);
		if (k.trigger) {
			static const char *contour[2] = {"lout", "fout"};
			for (int c = 0; c < 2; ++c) {
				const double v = p.board().signal(contour[c]);
				if (pos + n <= int((kTriggerKey - 0.05) * rate))
					rest0[c] = v; // 50 ms before the key
				if (pos + n <= int(kTriggerKey * rate))
					rest[c] = v; // before the key
				else
					r.rise[c] = std::max(r.rise[c], v - rest[c]);
				if (pos + n <= total - int(0.05 * rate))
					before[c] = v; // 50 ms before the end
				r.slope[c] = v - before[c];
				r.drift[c] = rest[c] - rest0[c];
			}
		}
		const float *s = buf.getReadPointer(0);
		for (int i = 0; i < n; ++i) {
			r.finite = r.finite && std::isfinite(s[i]);
			r.peak = std::max(r.peak, std::abs(s[i]));
			out[size_t(pos + i)] = s[i];
		}
	}
	r.solver = p.solverStats();
	for (const auto &[name, st] : p.board().blockStats())
		if (st.failures || st.retried || st.dcFailures || st.held)
			r.blocks += " " + name + " (" + std::to_string(st.failures) + " unconverged, " + std::to_string(st.retried) + " retried, " +
			            std::to_string(st.held) + " held, " + std::to_string(st.dcFailures) + " DC failed)";
	if (!wavDir.empty()) {
		juce::String name = juce::String(int(rate)) + "-" + juce::String(k.name).replaceCharacters(" /,'+:&()-", "__________") + ".wav";
		const juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(wavDir).getChildFile(name);
		f.getParentDirectory().createDirectory();
		f.deleteFile();
		juce::WavAudioFormat wav;
		std::unique_ptr<juce::OutputStream> st(f.createOutputStream());
		if (st != nullptr)
			if (auto w = wav.createWriterFor(st, juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(32).withSampleFormat(
			                                         juce::AudioFormatWriterOptions::SampleFormat::floatingPoint))) {
				const float *ch[] = {out.data()};
				w->writeFromFloatArrays(ch, 1, total);
			}
	}
	r.flatness = k.unflat.empty() ? medianFlatness(out, rate) : 0;
	r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	return r;
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI juce;
	std::vector<double> rates;
	std::string only, wavDir;
	bool list = false, blocks = false;
	int jobs = std::max(1, int(std::thread::hardware_concurrency()) - 2);
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rate" && i + 1 < argc)
			rates = {std::atof(argv[++i])};
		else if (a == "--only" && i + 1 < argc)
			only = argv[++i];
		else if (a == "--jobs" && i + 1 < argc)
			jobs = std::max(1, std::atoi(argv[++i]));
		else if (a == "--wav" && i + 1 < argc)
			wavDir = argv[++i];
		else if (a == "--list")
			list = true;
		else if (a == "--blocks")
			blocks = true;
		else {
			std::fprintf(stderr, "usage: minimoogcorners [--rate HZ] [--only TEXT] [--list] [--jobs N] [--wav DIR] [--blocks]\n");
			return 2;
		}
	}
	std::vector<Case> all;
	for (auto &k : cases())
		if (only.empty() || k.name.find(only) != std::string::npos)
			all.push_back(k);
	// the renders: every case at 44.1 and 48 kHz, the allRates ones at 32, 96 and 192 kHz too
	struct Job {
		size_t c;
		double rate;
	};
	std::vector<Job> work;
	const std::vector<double> main = {44100, 48000}, extra = {32000, 96000, 192000};
	for (double rate : rates.empty() ? std::vector<double>{44100, 48000, 32000, 96000, 192000} : rates)
		for (size_t i = 0; i < all.size(); ++i)
			if (!rates.empty() || std::find(main.begin(), main.end(), rate) != main.end() || all[i].allRates)
				work.push_back({i, rate});
	if (list) {
		for (const auto &j : work)
			std::printf("%6.0f  %s\n", j.rate, all[j.c].name.c_str());
		return 0;
	}
	// the slowest first, so the pool ends together: the longer cases and the higher rates
	std::stable_sort(work.begin(), work.end(),
	                 [&](const Job &a, const Job &b) { return all[a.c].seconds * a.rate > all[b.c].seconds * b.rate; });
	const auto t0 = std::chrono::steady_clock::now();
	std::vector<Result> res(work.size());
	std::atomic<size_t> next{0};
	std::vector<std::thread> pool;
	for (int j = 0; j < jobs; ++j)
		pool.emplace_back([&] {
			for (size_t i; (i = next++) < work.size();)
				res[i] = run(all[work[i].c], work[i].rate, wavDir);
		});
	for (auto &t : pool)
		t.join();

	int bad = 0;
	std::vector<double> rateList;
	for (const auto &j : work)
		if (std::find(rateList.begin(), rateList.end(), j.rate) == rateList.end())
			rateList.push_back(j.rate);
	std::sort(rateList.begin(), rateList.end());
	for (double rate : rateList) {
		minimoog::SolverStats total;
		long n = 0;
		std::map<std::string, int> unflat;
		size_t worst = work.size(), slowest = work.size();
		float loudest = 0;
		for (size_t i = 0; i < work.size(); ++i) {
			if (work[i].rate != rate)
				continue;
			const Result &r = res[i];
			const Case &k = all[work[i].c];
			++n;
			total += r.solver;
			if (!k.unflat.empty())
				++unflat[k.unflat];
			loudest = std::max(loudest, r.peak);
			if (worst == work.size() || r.flatness > res[worst].flatness)
				worst = i;
			if (slowest == work.size() || r.seconds / k.seconds > res[slowest].seconds / all[work[slowest].c].seconds)
				slowest = i;
			std::string why;
			if (r.solver.failures > 0)
				why += " unconverged " + std::to_string(r.solver.failures);
			if (r.solver.dcFailures > 0)
				why += " operating points unconverged " + std::to_string(r.solver.dcFailures);
			if (r.solver.cutFailures > 0)
				why += " cut disagreeing " + std::to_string(r.solver.cutFailures);
			if (r.solver.vcoOverflows > 0)
				why += " oscillator events overflowing " + std::to_string(r.solver.vcoOverflows);
			if (r.flatness > kNoiseFlatness)
				why += " noise (flatness " + juce::String(r.flatness, 3).toStdString() + ")";
			// the board is read once a block: a contour with ATTACK and DECAY at 0 peaks and falls
			// between two reads, and shows only as kTriggerRise from a rest that had settled
			const auto fired = [&](int c) {
				return r.rise[c] > kTriggerPeak || r.slope[c] > kTriggerSlope || (r.rise[c] > kTriggerRise && std::abs(r.drift[c]) < kTriggerSettled);
			};
			if (k.trigger && !(fired(0) && fired(1)))
				why += " a contour stayed at rest after the key (loudness " + juce::String(1000 * r.rise[0], 2).toStdString() + " mV, " +
				       juce::String(1000 * r.slope[0], 2).toStdString() + " mV in the last 50 ms; filter " + juce::String(1000 * r.rise[1], 2).toStdString() +
				       " mV, " + juce::String(1000 * r.slope[1], 2).toStdString() + " mV)";
			if (!r.finite || r.peak > kMaxPeak)
				why += " output " + std::string(r.finite ? "peak " + juce::String(r.peak, 2).toStdString() : "not finite");
			if (!why.empty()) {
				++bad;
				std::printf("  FAIL %6.0f  %-58s%s\n", rate, k.name.c_str(), why.c_str());
				if (blocks && !r.blocks.empty())
					std::printf("        %s\n", r.blocks.c_str());
			}
		}
		std::printf("%6.0f Hz: %ld cases, %ld solves, %ld in shorter steps (%.3f %%), %ld held, %ld softened, %ld retried, "
		            "%ld unconverged, %ld operating points unconverged; loudest %.2f; noisiest: %s (median flatness %.3f, limit %.2f); "
		            "slowest: %s (%.0f %% of a core)\n",
		            rate, n, total.solves, total.substepped, total.solves ? 100.0 * double(total.substepped) / double(total.solves) : 0.0,
		            total.held, total.softened, total.retried, total.failures, total.dcFailures, double(loudest),
		            all[work[worst].c].name.c_str(), res[worst].flatness, kNoiseFlatness, all[work[slowest].c].name.c_str(),
		            100 * res[slowest].seconds / all[work[slowest].c].seconds);
		std::string skipped;
		for (const auto &[why, count] : unflat)
			skipped += (skipped.empty() ? "" : ", ") + std::to_string(count) + " " + why;
		if (!skipped.empty())
			std::printf("          flatness not checked: %s\n", skipped.c_str());
	}
	const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::printf("%s: %d failing of %zu renders (%.0f s, %d threads)\n", bad ? "FAIL" : "PASS", bad, work.size(), wall, jobs);
	return bad ? 1 : 0;
}
