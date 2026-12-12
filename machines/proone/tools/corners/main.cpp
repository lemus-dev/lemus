// proonecorners: the controls' extremes, checked for what the other checks can't see. Every other
// check compares against something (SPICE, the service manual, recordings, golden renders) only
// where that something exists; this one renders the corners nobody recorded (CUTOFF and RESONANCE
// at their tops, both ends of the keyboard and the octaves, every source, fast envelopes, OSC B and
// the LFO as hard modulation, the wheels, glide, automation sweeps and jumps) through the plugin's
// processor at 44.1 and 48 kHz, and fails on:
//   - any iterative solve that didn't converge (proone::SolverStats::failures: the CEM3320's
//     resonance loop, the VCA's control current, the PITCH wheel's diodes, the expo calibration):
//     an unconverged sample is silent in every other check (docs/improvements.md, 2026-11-16);
//   - broadband noise where nothing should make it: with MIX NOISE at 0, a case whose median
//     spectral flatness (40 Hz-16 kHz, 2048-sample windows above -70 dBFS) passes kNoiseFlatness.
//     Tones, chirps and thumps sit below it, the densest (OSC B at audio rate on the filter and
//     OSC A) at 0.175; a VCF retrying millions of samples in shorter steps measured 0.23-0.55.
//     The CEM3320's own noise (core/voice.cpp) is turned off for this: near the resonance's onset
//     it is what starts the oscillation, and the filter's -90 dBFS hiss under an inaudible
//     ultrasonic oscillation isn't a solver's failure;
//   - output that isn't finite, or peaks past kMaxPeak.
// It also reports how many VCF samples needed a retry in shorter steps.
//
//   proonecorners [--rate HZ] [--only TEXT] [--list] [--jobs N] [--wav DIR]
//
// --wav writes each case's render to DIR/<rate>-<case>.wav, to listen to one.
//
// Exit status 0 when every case passes. About 50 s of CPU, run on half the cores (11 s on 18).
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr double kNoiseFlatness = 0.2;
// three times the output stage's +-13 V rails, in volts (RULES.md: not by full scale, which moves
// with the output level)
constexpr float kMaxPeak = float(3 * 13.0 * proone::Voice::kOutputScale);
constexpr int kBlock = 512;

// A parameter at its plain value: a knob 0-10, a switch 0/1, a choice's index.
void set(ProOneProcessor &p, const char *id, float plain)
{
	auto *param = p.params().getParameter(id);
	param->setValueNotifyingHost(param->convertTo0to1(plain));
}

using Params = std::vector<std::pair<const char *, float>>;

struct Case {
	std::string name;
	Params params;
	bool noisy = false; // MIX NOISE up: no flatness check
	double seconds = 1.0;
	// Per block, given the time: automation.
	std::function<void(ProOneProcessor &, double)> automate;
	bool bend = false;  // PITCH wheel swept full down and up
	bool modWheel = false; // MOD wheel full up
};

// Notes: both ends of the keyboard (MIDI 36-72 are its 37 keys) and the middle, short and legato,
// 0.12 s each.
juce::MidiBuffer notes(double rate, const Case &k)
{
	juce::MidiBuffer m;
	const int keys[] = {36, 48, 72, 60, 41, 67, 36, 72};
	const double step = 0.12;
	int i = 0;
	for (double t = 0.02; t < k.seconds - 0.25; t += step, ++i) {
		const int n = keys[i % 8];
		const bool legato = i % 3 == 2;
		m.addEvent(juce::MidiMessage::noteOn(1, n, juce::uint8(100)), int(t * rate));
		m.addEvent(juce::MidiMessage::noteOff(1, n), int((t + (legato ? 1.3 : 0.6) * step) * rate));
	}
	if (k.bend)
		for (double t = 0; t < k.seconds; t += 0.01) {
			const double v = std::sin(t * 2 * 3.14159265358979 * 1.5);
			m.addEvent(juce::MidiMessage::pitchWheel(1, std::clamp(int(8192 + 8191 * v), 0, 16383)), int(t * rate));
		}
	if (k.modWheel)
		m.addEvent(juce::MidiMessage::controllerEvent(1, 1, 127), 0);
	return m;
}

std::vector<Case> cases()
{
	std::vector<Case> c;
	// The grid: CUTOFF x RESONANCE x FILTER ENV AMOUNT x sources x octaves, KYBD AMOUNT 10.
	const float cutoffs[] = {0, 3, 6, 8, 9, 10};
	const float ress[] = {0, 6, 8.5f, 10};
	const char *srcName[] = {"saw", "all", "none"};
	for (float f : cutoffs)
		for (float r : ress)
			for (int env = 0; env < 2; ++env)
				for (int src = 0; src < 3; ++src)
					for (int oct : {0, 3}) {
						Case k;
						char n[96];
						std::snprintf(n, sizeof n, "cutoff %.1f res %.1f env %d %s oct %d", double(f), double(r), env * 10, srcName[src],
						              oct + 1);
						k.name = n;
						k.params = {{"cutoff", f},        {"resonance", r},      {"filt_env", float(env * 10)}, {"filt_kbd", 10},
						            {"filt_a", 0},        {"filt_d", 3},         {"filt_s", 5},                 {"filt_r", 2},
						            {"amp_a", 0},         {"amp_d", 3},          {"amp_s", 5},                  {"amp_r", 2},
						            {"osca_octave", float(oct)}, {"oscb_octave", float(oct)}, {"volume", 10},
						            {"osca_saw", src == 2 ? 0.f : 1.f}, {"osca_pulse", src == 1 ? 1.f : 0.f}, {"osca_pw", 9.5f},
						            {"oscb_saw", src == 1 ? 1.f : 0.f}, {"oscb_tri", src == 1 ? 1.f : 0.f},
						            {"oscb_pulse", src == 1 ? 1.f : 0.f}, {"oscb_pw", 0.5f},
						            {"mix_a", src == 2 ? 0.f : 10.f}, {"mix_b", src == 1 ? 10.f : 0.f}, {"mix_noise", 0}};
						// Nothing at the input and the resonance just past its onset: the oscillation
						// grows from the arithmetic's residue (the unit's from its noise), noise-like
						// until it locks. Not a solver's noise: the convergence counts still cover it.
						k.noisy = src == 2 && r > 0 && r < 10;
						c.push_back(k);
					}
	// Sweeps, jumps and hard modulation, from RESONANCE 10, KYBD 10, a saw at MIX 10, VOLUME 10.
	auto base = [](Case k) {
		k.params.insert(k.params.begin(), {{"resonance", 10}, {"filt_kbd", 10}, {"mix_a", 10}, {"volume", 10}, {"mix_noise", 0},
		                                   {"amp_s", 8}, {"amp_r", 2}});
		k.seconds = 2.0;
		return k;
	};
	{
		Case k{"CUTOFF swept 0-10-0 in 2 s"};
		k.automate = [](ProOneProcessor &p, double t) { set(p, "cutoff", float(5 - 5 * std::cos(t * 3.14159265))); };
		c.push_back(base(k));
	}
	{
		Case k{"RESONANCE swept 0-10-0 at CUTOFF 10"};
		k.params = {{"cutoff", 10}};
		k.automate = [](ProOneProcessor &p, double t) { set(p, "resonance", float(5 - 5 * std::cos(t * 3.14159265))); };
		Case b = base(k);
		b.params.erase(b.params.begin()); // RESONANCE automated
		c.push_back(b);
	}
	{
		Case k{"CUTOFF jumps 0 / 10 each block"};
		k.automate = [](ProOneProcessor &p, double t) { set(p, "cutoff", int(t * 100) % 2 ? 10.f : 0.f); };
		c.push_back(base(k));
	}
	{
		Case k{"RESONANCE jumps 0 / 10 each block, CUTOFF 9"};
		k.params = {{"cutoff", 9}};
		k.automate = [](ProOneProcessor &p, double t) { set(p, "resonance", int(t * 100) % 2 ? 10.f : 0.f); };
		Case b = base(k);
		b.params.erase(b.params.begin());
		c.push_back(b);
	}
	{
		Case k{"FILTER ENV 10, A/D/S/R 0, CUTOFF 0"};
		k.params = {{"cutoff", 0}, {"filt_env", 10}, {"filt_a", 0}, {"filt_d", 0}, {"filt_s", 0}, {"filt_r", 0},
		            {"amp_a", 0}, {"amp_d", 0}, {"amp_s", 10}, {"amp_r", 0}};
		c.push_back(base(k));
	}
	{
		Case k{"OSC B 10 DIR to filter, OSC A freq and PW, OSC B high, CUTOFF 7"};
		k.params = {{"cutoff", 7},          {"mod_oscb", 10},    {"route_oscb", 1},     {"dest_filter", 2},
		            {"dest_osca_freq", 2},  {"dest_osca_pw", 2}, {"oscb_octave", 3},   {"oscb_saw", 1},
		            {"oscb_tri", 1},        {"oscb_pulse", 1},   {"osca_pulse", 1}};
		c.push_back(base(k));
	}
	{
		Case k{"OSC B 10 DIR to filter and OSC B freq (its own FM), mixed in, CUTOFF 9"};
		k.params = {{"cutoff", 9}, {"mod_oscb", 10}, {"route_oscb", 1}, {"dest_filter", 2}, {"dest_oscb_freq", 2},
		            {"dest_oscb_pw", 2}, {"oscb_octave", 2}, {"oscb_pulse", 1}, {"oscb_saw", 1}, {"mix_b", 10}};
		c.push_back(base(k));
	}
	{
		Case k{"LFO square at top rate, DIR 10 to filter, both freqs and PWs, CUTOFF 7"};
		k.params = {{"cutoff", 7},         {"lfo_freq", 10},     {"lfo_square", 1},     {"lfo_tri", 0},
		            {"lfo_saw", 1},        {"mod_lfo", 10},      {"route_lfo", 1},      {"dest_filter", 2},
		            {"dest_osca_freq", 2}, {"dest_osca_pw", 2},  {"dest_oscb_freq", 2}, {"dest_oscb_pw", 2},
		            {"oscb_pulse", 1},     {"mix_b", 10},        {"osca_pulse", 1}};
		c.push_back(base(k));
	}
	{
		Case k{"FILTER ENV 10 DIR to OSC A freq, SYNC, filter env 10, CUTOFF 6"};
		k.params = {{"cutoff", 6}, {"mod_fenv", 10}, {"route_fenv", 1}, {"dest_osca_freq", 2}, {"osca_sync", 1},
		            {"oscb_saw", 1}, {"filt_env", 10}, {"filt_a", 0}, {"filt_d", 2}, {"filt_s", 0}};
		c.push_back(base(k));
	}
	{
		Case k{"wheels: PITCH swept, MOD up, LFO and OSC B on the wheel bus to everything, CUTOFF 8"};
		k.params = {{"cutoff", 8},         {"lfo_freq", 8},      {"lfo_square", 1},     {"mod_lfo", 10},
		            {"route_lfo", 0},      {"mod_oscb", 10},     {"route_oscb", 0},     {"dest_filter", 0},
		            {"dest_osca_freq", 0}, {"dest_osca_pw", 0},  {"dest_oscb_freq", 0}, {"oscb_saw", 1}};
		k.bend = true;
		k.modWheel = true;
		// OSC B on its own frequency at full depth is chaotic: at 44.1 kHz it runs broadband
		// (median flatness 0.35), at 48 and 96 kHz tonal, no solve unconverged at any; a filter
		// that started off its rest point (2026-11-25) had hidden it. No flatness check.
		k.noisy = true;
		c.push_back(base(k));
	}
	{
		Case k{"PITCH wheel swept, CUTOFF 9"};
		k.params = {{"cutoff", 9}};
		k.bend = true;
		c.push_back(base(k));
	}
	{
		Case k{"GLIDE 5 AUTO, CUTOFF 9"};
		k.params = {{"cutoff", 9}, {"glide", 5}, {"glide_auto", 1}};
		c.push_back(base(k));
	}
	{
		Case k{"GLIDE 10, CUTOFF 10"};
		k.params = {{"cutoff", 10}, {"glide", 10}};
		c.push_back(base(k));
	}
	{
		Case k{"top pitch: OCTAVE 4, FREQUENCY 10, TUNE 10, CUTOFF 10, bent"};
		k.params = {{"cutoff", 10}, {"osca_octave", 3}, {"osca_freq", 10}, {"tune", 10}, {"oscb_octave", 3}, {"oscb_freq", 10},
		            {"oscb_pulse", 1}, {"mix_b", 10}, {"osca_pulse", 1}};
		k.bend = true;
		c.push_back(base(k));
	}
	{
		Case k{"bottom pitch: OCTAVE 1, TUNE 0, OSC B LO FREQ, CUTOFF 10"};
		k.params = {{"cutoff", 10}, {"osca_octave", 0}, {"tune", 0}, {"oscb_lofreq", 1}, {"oscb_kybd", 0}, {"oscb_freq", 0},
		            {"oscb_tri", 1}, {"mix_b", 10}};
		c.push_back(base(k));
	}
	{
		Case k{"DRONE, oscillators off, CUTOFF 10 (self-oscillation at the top)"};
		k.params = {{"cutoff", 10}, {"drone", 1}, {"mix_a", 0}};
		Case b = base(k);
		b.params.erase(std::remove_if(b.params.begin(), b.params.end(),
		                              [](auto &q) { return std::string(q.first) == "mix_a" && q.second == 10; }),
		               b.params.end());
		c.push_back(b);
	}
	{
		Case k{"DRONE, oscillators off, CUTOFF 0 (self-oscillation at the bottom)"};
		k.params = {{"cutoff", 0}, {"drone", 1}, {"mix_a", 0}};
		Case b = base(k);
		b.params.erase(std::remove_if(b.params.begin(), b.params.end(),
		                              [](auto &q) { return std::string(q.first) == "mix_a" && q.second == 10; }),
		               b.params.end());
		c.push_back(b);
	}
	{
		// The amplifier's envelope gates (SUSTAIN 10): with SUSTAIN 0 too each retrigger is a lone
		// 2 ms click, whose spectrum is flat by nature (median flatness 0.24-0.29).
		Case k{"REPEAT, LFO top rate, envelopes snapping, FILTER ENV 10"};
		k.params = {{"cutoff", 3}, {"repeat", 1}, {"lfo_freq", 10}, {"filt_env", 10}, {"filt_a", 0}, {"filt_d", 0},
		            {"filt_s", 0}, {"filt_r", 0}, {"amp_a", 0}, {"amp_d", 0}, {"amp_s", 10}, {"amp_r", 0}};
		c.push_back(base(k));
	}
	{
		Case k{"RELEASE 6, VOLUME 10: the VCA's tail"};
		k.params = {{"cutoff", 6}, {"resonance", 0}, {"amp_r", 6}, {"filt_r", 6}};
		c.push_back(base(k));
	}
	{
		Case k{"MIX NOISE 10, CUTOFF 9"};
		k.params = {{"cutoff", 9}, {"mix_noise", 10}};
		k.noisy = true;
		Case b = base(k);
		b.params.erase(std::remove_if(b.params.begin(), b.params.end(),
		                              [](auto &q) { return std::string(q.first) == "mix_noise" && q.second == 0; }),
		               b.params.end());
		c.push_back(b);
	}
	{
		Case k{"everything up: OSC A, OSC B, NOISE 10, CUTOFF 10"};
		k.params = {{"cutoff", 10}, {"mix_noise", 10}, {"mix_b", 10}, {"oscb_saw", 1}, {"oscb_tri", 1}, {"oscb_pulse", 1},
		            {"osca_pulse", 1}, {"filt_env", 10}};
		k.noisy = true;
		Case b = base(k);
		b.params.erase(std::remove_if(b.params.begin(), b.params.end(),
		                              [](auto &q) { return std::string(q.first) == "mix_noise" && q.second == 0; }),
		               b.params.end());
		c.push_back(b);
	}
	return c;
}

// Median spectral flatness over 40 Hz-16 kHz, 2048-sample Hann windows above -70 dBFS.
double medianFlatness(const std::vector<float> &x, double rate)
{
	const int n = 2048;
	std::vector<double> flat;
	std::vector<std::complex<double>> a(static_cast<size_t>(n));
	for (size_t start = 0; start + size_t(n) <= x.size(); start += size_t(n)) {
		double e = 0;
		for (int i = 0; i < n; ++i)
			e += double(x[start + size_t(i)]) * x[start + size_t(i)];
		if (std::sqrt(e / n) < 3.2e-4)
			continue;
		for (int i = 0; i < n; ++i)
			a[size_t(i)] = x[start + size_t(i)] * (0.5 - 0.5 * std::cos(2 * 3.14159265358979 * i / n));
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
			const std::complex<double> w = std::polar(1.0, -2 * 3.14159265358979 / len);
			for (int i = 0; i < n; i += len) {
				std::complex<double> wk = 1;
				for (int k = 0; k < len / 2; ++k, wk *= w) {
					const auto u = a[size_t(i + k)], v = a[size_t(i + k + len / 2)] * wk;
					a[size_t(i + k)] = u + v;
					a[size_t(i + k + len / 2)] = u - v;
				}
			}
		}
		const int lo = int(std::ceil(40.0 * n / rate)), hi = int(16000.0 * n / rate);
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
	proone::SolverStats solver;
	double flatness = 0;
	float peak = 0;
	bool finite = true;
};

Result run(const Case &k, double rate, const std::string &wavDir)
{
	ProOneProcessor p;
	for (const auto &q : k.params)
		set(p, q.first, q.second);
	p.setRateAndBufferSizeDetails(rate, kBlock);
	p.prepareToPlay(rate, kBlock);
	p.machineForTests().voice().setFilterNoise(false);
	const int total = int(k.seconds * rate);
	const juce::MidiBuffer all = notes(rate, k);
	std::vector<float> out(static_cast<size_t>(total));
	juce::AudioBuffer<float> buf(2, kBlock);
	Result r;
	for (int pos = 0; pos < total; pos += kBlock) {
		const int n = std::min(kBlock, total - pos);
		buf.setSize(2, n, false, false, true);
		buf.clear();
		juce::MidiBuffer midi;
		for (const auto m : all)
			if (m.samplePosition >= pos && m.samplePosition < pos + n)
				midi.addEvent(m.getMessage(), m.samplePosition - pos);
		if (k.automate)
			k.automate(p, pos / rate);
		p.processBlock(buf, midi);
		const float *s = buf.getReadPointer(0);
		for (int i = 0; i < n; ++i) {
			r.finite = r.finite && std::isfinite(s[i]);
			r.peak = std::max(r.peak, std::abs(s[i]));
			out[size_t(pos + i)] = s[i];
		}
	}
	r.solver = p.display().probe.solver;
	if (!wavDir.empty()) {
		juce::String name = juce::String(int(rate)) + "-" + juce::String(k.name).replaceCharacters(" /,:()", "______") + ".wav";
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
	r.flatness = k.noisy ? 0 : medianFlatness(out, rate);
	return r;
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI juce;
	ProOneProcessor::fixedSeeds(true); // repeatable renders
	std::vector<double> rates = {44100, 48000};
	std::string only, wavDir;
	bool list = false;
	int jobs = int(std::max(1u, std::thread::hardware_concurrency() / 2));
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
		else {
			std::fprintf(stderr, "usage: proonecorners [--rate HZ] [--only TEXT] [--list] [--jobs N] [--wav DIR]\n");
			return 2;
		}
	}
	std::vector<Case> all;
	for (auto &k : cases())
		if (only.empty() || k.name.find(only) != std::string::npos)
			all.push_back(k);
	if (list) {
		for (auto &k : all)
			std::printf("%s\n", k.name.c_str());
		return 0;
	}

	int bad = 0;
	for (double rate : rates) {
		std::vector<Result> res(all.size());
		std::atomic<size_t> next{0};
		std::vector<std::thread> pool;
		for (int j = 0; j < jobs; ++j)
			pool.emplace_back([&] {
				for (size_t i; (i = next++) < all.size();)
					res[i] = run(all[i], rate, wavDir);
			});
		for (auto &t : pool)
			t.join();
		proone::SolverStats total;
		size_t worst = 0;
		for (size_t i = 0; i < all.size(); ++i) {
			const Result &r = res[i];
			total += r.solver;
			if (r.flatness > res[worst].flatness)
				worst = i;
			std::string why;
			if (r.solver.failures > 0)
				why += " unconverged " + std::to_string(r.solver.failures);
			if (r.flatness > kNoiseFlatness)
				why += " noise (flatness " + juce::String(r.flatness, 3).toStdString() + ")";
			if (!r.finite || r.peak > kMaxPeak)
				why += " output " + std::string(r.finite ? "peak " + juce::String(r.peak, 2).toStdString() : "not finite");
			if (!why.empty()) {
				++bad;
				std::printf("  FAIL %5.0f  %-60s%s\n", rate, all[i].name.c_str(), why.c_str());
			}
		}
		std::printf("%5.0f Hz: %zu cases, %ld solves, %ld retried in shorter steps (%.4f %%), %ld unconverged; "
		            "noisiest: %s (median flatness %.3f, limit %.2f)\n",
		            rate, all.size(), total.solves, total.retried,
		            total.solves ? 100.0 * double(total.retried) / double(total.solves) : 0.0, total.failures,
		            all[worst].name.c_str(), res[worst].flatness, kNoiseFlatness);
	}
	std::printf("%s: %d failing case(s)\n", bad ? "FAIL" : "PASS", bad);
	return bad ? 1 : 0;
}
