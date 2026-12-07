// minimoogbench: the workloads every round measures, their cost and golden renders.
//
//   minimoogbench time [N] [CASE]    cost per workload, best of N runs (default 3): the process's CPU
//                                      time against the audio's duration, the worst 256-sample block
//                                      (wall) against its own duration (each block's fastest of the N, then
//                                      the slowest block), time asleep, and on Apple Silicon the
//                                      instructions per second of audio (Mins/s: steady to about
//                                      0.2 % where the time moves 3 %, so the number to compare) and
//                                      the CPU cycles (Mcyc/s, the fewest of the N runs: unlike the
//                                      time, steady on a busy machine, and unlike the instructions
//                                      they show work that runs faster without fewer instructions)
//   minimoogbench golden DIR [CASE]  render every workload (or CASE) into DIR (mono float 32 WAV)
//   minimoogbench blocks CASE        (MOOG_PROFILE=1) the worst blocks by time, each partition's share,
//                                      and the worst by instructions (steady on a busy machine)
//   minimoogbench check DIR [CASE]   render again and compare: the largest difference per workload
//                                      in dB re full scale ("exact" when bit-identical); exit status
//                                      1 when a render is missing
//   minimoogbench keys [BLOCK] [K] [S] [ID=VALUE...]  the deadline test's notes and chords
//                                      (tests/deadline.cpp: default knobs but those given, a key every
//                                      0.25 s over C2-C6; S seconds of each, 8),
//                                      BLOCK-sample blocks (128), the rendering thread's instructions:
//                                      the K worst blocks by instructions (8), each partition's
//                                      instructions (MOOG_PROFILE=ins, else seconds) and each circuit's
//                                      Newton work in them (steps, iterations, factorisations,
//                                      substepped and retried samples, halvings, linearisations);
//                                      MOOG_KEYSWAV=PATH writes the part's output, to compare renders
//   minimoogbench list
//   minimoogbench run CASE           one workload, once, untimed (for a profiler)
//
// Each workload is the plugin's processor (plugin/PluginProcessor) as a host runs it, in 256-sample
// blocks: switched on and run 2.5 s past its power-on (untimed, unrendered), then its controls set,
// its MIDI played. The hiss and the drift on, as in the plugin; their noise starts from fixed seeds,
// so a render repeats sample for sample. The cases cover docs/solver.md's "Linear mode's threshold"
// table (a held note, hard, three oscillators at EMPHASIS 10, a filter contour run, oscillator 3 and
// the noise sweeping the filter, PHONES to EXT), idle, the PHONES-to-EXT patch screaming
// (minimoogcorners' slowest), a bassline and automation; `hard` and the bassline also at 44.1 kHz.
#include "PluginProcessor.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <libproc.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace {

using Id = MinimoogProcessor::Id;
constexpr int kBlock = 256;
constexpr double kWarmUp = 2.5; // past the power-on's 2.1 s (no sleep until then)

using Params = std::vector<std::pair<std::string, float>>;

struct Event {
	double t;
	enum Kind { On, Off, Mod } kind;
	int value; // MIDI note, or CC 1's value
};

struct Case {
	const char *name;
	double rate, seconds;
	Params params; // plain values: knobs 0..1 (a dial's 0..10), choices by index, rockers 0/1
	std::vector<Event> events;
	// Per block, given the time: automation.
	std::function<void(MinimoogProcessor &, double)> automate;
};

void set(MinimoogProcessor &p, const std::string &id, float plain)
{
	auto *param = p.params().getParameter(id);
	if (param == nullptr) {
		std::fprintf(stderr, "no parameter %s\n", id.c_str());
		std::abort();
	}
	param->setValueNotifyingHost(param->convertTo0to1(plain));
}

std::vector<Event> held(int note, double on, double off) { return {{on, Event::On, note}, {off, Event::Off, note}}; }

// A riff from `from`, a note every `step` seconds, each held `len` of the step.
std::vector<Event> riff(double from, double step, int n, const std::vector<int> &notes, double len = 0.6)
{
	std::vector<Event> e;
	for (int i = 0; i < n; ++i) {
		const int note = notes[size_t(i) % notes.size()];
		e.push_back({from + i * step, Event::On, note});
		e.push_back({from + (i + len) * step, Event::Off, note});
	}
	return e;
}

std::vector<Event> operator+(std::vector<Event> a, const std::vector<Event> &b)
{
	a.insert(a.end(), b.begin(), b.end());
	return a;
}

std::vector<Case> cases()
{
	const std::vector<int> bassline = {36, 36, 48, 43, 39, 36, 46, 41};
	// a loud 2' sawtooth with the filter and the loudness contour open (docs/solver.md, "Speed"):
	// key 40 (MIDI 81)
	const Params hard = {{Id::range1, 5}, {Id::cutoff, 1}, {Id::lSustain, 1}};
	const Params bass = {{Id::range1, 1}, {Id::on2, 1}, {Id::vol2, 0.8f}, {Id::freq2, 0.53f}, {Id::cutoff, 0.3f},
	                     {Id::emphasis, 0.55f}, {Id::amount, 0.7f}, {Id::fDecay, 0.35f}, {Id::fSustain, 0.1f},
	                     {Id::lDecay, 0.4f}, {Id::lSustain, 0.6f}, {Id::kbd1, 1}};
	return {
		// switched on a while, no key: the board asleep, the floor's hiss playing on
		{"idle-48k", 48000, 4, {}, {}, {}},
		// minimoogplugintest's CPU line: a held note on two oscillators
		{"note-48k", 48000, 3, {{Id::on2, 1}, {Id::vol2, 0.8f}, {Id::emphasis, 0.6f}}, held(48, 0.01, 2.5), {}},
		// the rectangles: oscillator 1 square, 2 wide, 3 narrow (the widths from the panel's divider)
		{"pulses-48k", 48000, 3,
		 {{Id::wave1, 3}, {Id::on2, 1}, {Id::wave2, 4}, {Id::vol2, 0.8f}, {Id::on3, 1}, {Id::wave3, 5}, {Id::vol3, 0.8f},
		  {Id::freq2, 0.52f}, {Id::freq3, 0.47f}, {Id::cutoff, 0.7f}},
		 held(48, 0.02, 2.5),
		 {}},
		{"hard-48k", 48000, 3, hard, held(81, 0.02, 2.5), {}},
		{"hard-44k", 44100, 3, hard, held(81, 0.02, 2.5), {}},
		// three oscillators at full VOLUME into the filter at EMPHASIS 10
		{"emph10-48k", 48000, 3,
		 {{Id::on2, 1}, {Id::on3, 1}, {Id::vol2, 1}, {Id::vol3, 1}, {Id::freq2, 0.52f}, {Id::freq3, 0.47f}, {Id::emphasis, 1},
		  {Id::cutoff, 0.6f}},
		 held(48, 0.02, 2.5),
		 {}},
		// the filter contour at full AMOUNT, retriggered, fast attack and decay
		{"fcontour-48k", 48000, 3,
		 {{Id::cutoff, 0.2f}, {Id::emphasis, 0.5f}, {Id::amount, 1}, {Id::fDecay, 0.25f}, {Id::fSustain, 0}},
		 riff(0.02, 0.2, 13, {48, 55, 60, 55}),
		 {}},
		// oscillator 3 at LO range sweeping the filter through FILTER MODULATION, the MOD wheel full
		{"osc3sweep-48k", 48000, 3,
		 {{Id::filterMod, 1}, {Id::osc3Control, 0}, {Id::range3, 0}, {Id::freq3, 0.7f}, {Id::cutoff, 0.4f},
		  {Id::emphasis, 0.6f}},
		 std::vector<Event>{{0.0, Event::Mod, 127}} + held(48, 0.02, 2.5),
		 {}},
		// the noise sweeping the filter (MODULATION MIX full NOISE)
		{"noisesweep-48k", 48000, 3,
		 {{Id::filterMod, 1}, {Id::modMix, 1}, {Id::cutoff, 0.4f}, {Id::emphasis, 0.6f}},
		 std::vector<Event>{{0.0, Event::Mod, 127}} + held(48, 0.02, 2.5),
		 {}},
		// the owners' feedback patch: a cable from PHONES into EXT SIGNAL INPUT
		{"phonesext-48k", 48000, 3,
		 {{Id::phonesToExt, 1}, {Id::onExt, 1}, {Id::volExt, 0.6f}, {Id::phones, 0.7f}, {Id::emphasis, 0.3f}},
		 held(48, 0.02, 2.5),
		 {}},
		// the same patch screaming: EXTERNAL INPUT VOLUME and PHONES full, CUTOFF 8.5, EMPHASIS 10, the
		// keyboard and the loudness contour open (minimoogcorners' slowest case)
		{"feedback-48k", 48000, 3,
		 {{Id::phonesToExt, 1}, {Id::onExt, 1}, {Id::volExt, 1}, {Id::phones, 1}, {Id::cutoff, 0.85f}, {Id::emphasis, 1},
		  {Id::kbd1, 1}, {Id::kbd2, 1}, {Id::lDecay, 0.3f}, {Id::volume, 1}},
		 held(48, 0.02, 2.5),
		 {}},
		// a bassline: two oscillators, KEYBOARD CONTROL 1, the filter contour, notes every 125 ms
		{"bass-48k", 48000, 4, bass, riff(0.02, 0.125, 30, bassline), {}},
		{"bass-44k", 44100, 4, bass, riff(0.02, 0.125, 30, bassline), {}},
		// CUTOFF and EMPHASIS turned every block (each move rebuilds the filter board's settings)
		{"auto-48k", 48000, 3, {{Id::on2, 1}, {Id::vol2, 0.7f}}, held(48, 0.02, 2.8),
		 [](MinimoogProcessor &p, double t) {
			 set(p, Id::cutoff, float(0.5 + 0.4 * std::sin(2 * 3.14159265358979 * 0.7 * t)));
			 set(p, Id::emphasis, float(0.4 + 0.3 * std::sin(2 * 3.14159265358979 * 0.3 * t)));
		 }},
	};
}

// The process's CPU time so far.
double threadSeconds()
{
	timespec t{};
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
	return double(t.tv_sec) + 1e-9 * double(t.tv_nsec);
}

// The process's instructions so far (Apple Silicon; 0 elsewhere).
double instructions()
{
#if defined(__APPLE__)
	rusage_info_v4 r{};
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&r)) == 0)
		return double(r.ri_instructions);
#endif
	return 0;
}

// The process's CPU cycles so far (Apple Silicon; 0 elsewhere).
double cycles()
{
#if defined(__APPLE__)
	rusage_info_v4 r{};
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&r)) == 0)
		return double(r.ri_cycles);
#endif
	return 0;
}

// The calling thread's instructions so far (Apple Silicon: the kernel's per-thread counts, which
// another thread of the process, JUCE's or the processor's own, doesn't move; 0 elsewhere).
double threadInstructions()
{
#if defined(__APPLE__) && defined(__aarch64__)
	struct {
		uint64_t instructions, cycles;
	} c{};
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
	if (syscall(SYS_thread_selfcounts, 1, &c, sizeof c) == 0) // 1: instructions and cycles
		return double(c.instructions);
#pragma clang diagnostic pop
#endif
	return 0;
}

struct Result {
	std::vector<float> out;
	std::vector<double> blocks; // each block's time against its duration
	std::vector<std::array<double, 8>> parts; // MOOG_PROFILE=1: each partition's, the same way
	std::vector<double> blockIns;             // each block's instructions (blocks mode)
	double cpu = 0, ins = 0, cyc = 0, asleep = 0;
};

bool g_blockIns = false; // blocks mode: count each block's instructions

Result run(const Case &c)
{
	MinimoogProcessor p;
	p.setPlayConfigDetails(0, 2, c.rate, kBlock);
	p.prepareToPlay(c.rate, kBlock);
	juce::AudioBuffer<float> buf(2, kBlock);
	juce::MidiBuffer none;
	for (int pos = 0; pos < int(kWarmUp * c.rate); pos += kBlock) {
		buf.clear();
		p.processBlock(buf, none);
	}
	for (const auto &[id, v] : c.params)
		set(p, id, v);

	Result r;
	const int total = int(c.seconds * c.rate);
	r.out.assign(size_t(total), 0.0f);
	int asleep = 0;
	const double cpu0 = threadSeconds(), ins0 = instructions(), cyc0 = cycles();
	for (int pos = 0; pos < total; pos += kBlock) {
		const int n = std::min(kBlock, total - pos);
		const double t = pos / c.rate, t1 = (pos + n) / c.rate;
		juce::MidiBuffer midi;
		for (const auto &e : c.events)
			if (e.t >= t && e.t < t1) {
				const int at = std::clamp(int((e.t - t) * c.rate), 0, n - 1);
				if (e.kind == Event::On)
					midi.addEvent(juce::MidiMessage::noteOn(1, e.value, juce::uint8(100)), at);
				else if (e.kind == Event::Off)
					midi.addEvent(juce::MidiMessage::noteOff(1, e.value), at);
				else
					midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, e.value), at);
			}
		if (c.automate)
			c.automate(p, t);
		buf.setSize(2, n, false, false, true);
		buf.clear();
		double parts0[8], parts1[8];
		minimoog::Board::profileTotals(parts0);
		const double bi0 = g_blockIns ? instructions() : 0;
		const auto b0 = std::chrono::steady_clock::now();
		p.processBlock(buf, midi);
		const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count();
		if (g_blockIns)
			r.blockIns.push_back(instructions() - bi0);
		minimoog::Board::profileTotals(parts1);
		r.blocks.push_back(took / (n / c.rate));
		std::array<double, 8> part{};
		for (int k = 0; k < 8; ++k)
			part[size_t(k)] = (parts1[k] - parts0[k]) / (n / c.rate);
		r.parts.push_back(part);
		std::memcpy(r.out.data() + pos, buf.getReadPointer(0), size_t(n) * sizeof(float));
		if (p.asleep())
			asleep += n;
	}
	r.cpu = threadSeconds() - cpu0;
	r.ins = instructions() - ins0;
	r.cyc = cycles() - cyc0;
	r.asleep = double(asleep) / total;
	return r;
}

void writeWav(const std::string &path, const std::vector<float> &x, int rate);

// keys mode: the deadline test's timeline (tests/deadline.cpp), its notes and chords parts
int keysMode(int block, int worstK, double notes, const Params &params)
{
	constexpr double rate = 48000, warm = 6;
	MinimoogProcessor p;
	p.setPlayConfigDetails(0, 2, rate, block);
	p.prepareToPlay(rate, block);
	for (const auto &[id, v] : params)
		set(p, id, v);
	juce::AudioBuffer<float> buf(2, block);
	const double period = block / rate;
	const int warmBlocks = int(warm / period), timedBlocks = 2 * int(notes / period);
	using St = minimoog::circuit::Circuit::Stats;
	struct Rec {
		double ins = 0;
		double parts[8] = {};
		std::vector<St> st; // per circuit, this block's
		std::string what;
	};
	std::vector<Rec> recs;
	recs.reserve(size_t(timedBlocks));
	std::vector<float> wav; // MOOG_KEYSWAV=PATH: the timed part's output, to compare renders
	const char *wavPath = std::getenv("MOOG_KEYSWAV");
	std::vector<int> heldNotes;
	int noteIndex = 0;
	std::vector<std::string> names;
	for (const auto &[n, s] : p.board().blockStats())
		names.push_back(n);
	auto diff = [](const St &a, const St &b) {
		St d;
		d.steps = a.steps - b.steps;
		d.iterations = a.iterations - b.iterations;
		d.substepped = a.substepped - b.substepped;
		d.failures = a.failures - b.failures;
		d.factorizations = a.factorizations - b.factorizations;
		d.retried = a.retried - b.retried;
		d.halvings = a.halvings - b.halvings;
		d.linearSteps = a.linearSteps - b.linearSteps;
		d.linearizations = a.linearizations - b.linearizations;
		d.softened = a.softened - b.softened;
		return d;
	};
	for (int b = 0; b < warmBlocks + timedBlocks; ++b) {
		juce::MidiBuffer midi;
		std::string what;
		const double t = b * period, tt = t - warmBlocks * period;
		const bool timed = b >= warmBlocks, chords = timed && tt >= notes;
		const double slot = 0.25;
		const long k0 = long(std::floor(t / slot)), k1 = long(std::floor((t + period) / slot));
		const double offAt = std::floor(t / slot) * slot + 0.2;
		if (!heldNotes.empty() && t <= offAt && t + period > offAt) {
			const int pos = std::clamp(int((offAt - t) * rate), 0, block - 1);
			for (int n : heldNotes)
				midi.addEvent(juce::MidiMessage::noteOff(1, n), pos);
			heldNotes.clear();
			what = "off";
		}
		if (k1 != k0 || b == 0) {
			const int pos = b == 0 ? 0 : std::clamp(int((k1 * slot - t) * rate), 0, block - 1);
			const int base = 36 + (noteIndex * 7 + (noteIndex / 5) * 5) % 49;
			const auto vel = juce::uint8(40 + (noteIndex * 37) % 88);
			++noteIndex;
			for (int n : heldNotes)
				midi.addEvent(juce::MidiMessage::noteOff(1, n), pos);
			heldNotes.clear();
			for (int n : chords ? std::vector<int>{base, base + 4, base + 7} : std::vector<int>{base}) {
				midi.addEvent(juce::MidiMessage::noteOn(1, std::min(n, 108), vel), pos);
				heldNotes.push_back(std::min(n, 108));
			}
			what = std::string(chords ? "chord " : "note ") + std::to_string(base) + " at " + std::to_string(pos);
		}
		buf.clear();
		Rec r;
		std::vector<St> before;
		double parts0[8], parts1[8];
		if (timed) {
			for (const auto &[n, s] : p.board().blockStats())
				before.push_back(s);
			minimoog::Board::profileTotals(parts0);
			r.ins = threadInstructions();
		}
		p.processBlock(buf, midi);
		if (!timed)
			continue;
		r.ins = threadInstructions() - r.ins;
		minimoog::Board::profileTotals(parts1);
		for (int k = 0; k < 8; ++k)
			r.parts[k] = parts1[k] - parts0[k];
		size_t j = 0;
		for (const auto &[n, s] : p.board().blockStats())
			r.st.push_back(diff(s, before[j++]));
		r.what = what;
		recs.push_back(std::move(r));
		if (wavPath)
			wav.insert(wav.end(), buf.getReadPointer(0), buf.getReadPointer(0) + block);
	}
	if (wavPath)
		writeWav(wavPath, wav, int(rate));
	std::vector<double> ins;
	double sum = 0;
	for (const auto &r : recs) {
		ins.push_back(r.ins);
		sum += r.ins;
	}
	std::sort(ins.begin(), ins.end());
	auto q = [&](double f) { return ins[std::min(ins.size() - 1, size_t(f * double(ins.size())))]; };
	std::printf("%zu blocks of %d: mean %.2f M instructions, median %.2f, p99 %.2f, p99.9 %.2f, worst %.2f\n", recs.size(), block,
	            sum / double(recs.size()) / 1e6, q(0.5) / 1e6, q(0.99) / 1e6, q(0.999) / 1e6, ins.back() / 1e6);
	{
		// the top 1 % of blocks' mean, and the blocks over a few multiples of the mean
		const size_t top = std::max<size_t>(1, ins.size() / 100);
		double t = 0;
		for (size_t i = ins.size() - top; i < ins.size(); ++i)
			t += ins[i];
		const double mean = sum / double(recs.size());
		std::printf("  the top 1 %%'s mean %.2f M; blocks over 2, 2.25, 2.5, 2.75 times the mean:", t / double(top) / 1e6);
		for (double f : {2.0, 2.25, 2.5, 2.75})
			std::printf(" %ld", long(std::count_if(ins.begin(), ins.end(), [&](double x) { return x > f * mean; })));
		std::printf("\n");
	}
	{
		double mp[8] = {};
		for (const auto &r : recs)
			for (int k = 0; k < 8; ++k)
				mp[k] += r.parts[k] / double(recs.size());
		const char *pn[] = {"kbd", "contour", "noise", "osc", "modmix", "vcf", "vca", "a440"};
		std::printf("  the mean block's parts:");
		for (int k = 0; k < 8; ++k)
			if (mp[k] > 0)
				std::printf(" %s %.2f", pn[k], mp[k] / 1e6);
		std::printf("\n");
	}
	std::vector<size_t> idx(recs.size());
	for (size_t i = 0; i < idx.size(); ++i)
		idx[i] = i;
	std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return recs[a].ins > recs[b].ins; });
	const char *parts[] = {"kbd", "contour", "noise", "osc", "modmix", "vcf", "vca", "a440"};
	for (int j = 0; j < worstK && j < int(idx.size()); ++j) {
		const auto &r = recs[idx[size_t(j)]];
		std::printf("\nblock %zu (%.3f s) %.2f M  %s\n  parts:", idx[size_t(j)], double(idx[size_t(j)]) * period, r.ins / 1e6, r.what.c_str());
		for (int k = 0; k < 8; ++k)
			if (r.parts[k] > 0)
				std::printf(" %s %.2f", parts[k], r.parts[k] / 1e6);
		std::printf("\n");
		for (size_t c = 0; c < names.size(); ++c) {
			const auto &d = r.st[c];
			if (d.iterations == 0 && d.substepped == 0 && d.linearizations == 0)
				continue;
			std::printf("  %-12s steps %5ld lin %5ld its %6ld facts %6ld sub %3ld retried %ld halvings %ld relin %ld softened %ld fail %ld\n", names[c].c_str(),
			            d.steps, d.linearSteps, d.iterations, d.factorizations, d.substepped, d.retried, d.halvings, d.linearizations, d.softened,
			            d.failures);
		}
	}
	return 0;
}

void writeWav(const std::string &path, const std::vector<float> &x, int rate)
{
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };
	const uint32_t bytes = uint32_t(x.size() * 4);
	f.write("RIFF", 4);
	u32(36 + bytes);
	f.write("WAVEfmt ", 8);
	u32(16);
	u16(3);
	u16(1);
	u32(uint32_t(rate));
	u32(uint32_t(rate * 4));
	u16(4);
	u16(32);
	f.write("data", 4);
	u32(bytes);
	f.write(reinterpret_cast<const char *>(x.data()), std::streamsize(bytes));
	if (!f) {
		std::fprintf(stderr, "can't write %s\n", path.c_str());
		std::exit(1);
	}
}

std::vector<float> readWav(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (d.size() < 44)
		return {};
	std::vector<float> x((d.size() - 44) / 4);
	std::memcpy(x.data(), d.data() + 44, x.size() * 4);
	return x;
}

} // namespace

int main(int argc, char **argv)
{
	// the workloads repeat sample for sample: the board's fixed random streams, not an instance's own
	MinimoogProcessor::fixedSeeds(true);
	juce::ScopedJuceInitialiser_GUI juce; // the processor's parameters and editor classes
	if (argc < 2) {
		std::fprintf(stderr, "minimoogbench time [N] [CASE] | golden DIR [CASE] | check DIR [CASE] | list | run CASE | blocks CASE (MOOG_PROFILE=1) | keys [BLOCK] [K] [S] [ID=VALUE...]\n");
		return 1;
	}
	const std::string mode = argv[1];
	const auto all = cases();
	if (mode == "list") {
		for (const auto &c : all)
			std::printf("%s\n", c.name);
		return 0;
	}
	if (mode == "run" && argc > 2) {
		for (const auto &c : all)
			if (c.name == std::string(argv[2]))
				run(c);
		return 0;
	}
	if (mode == "keys") {
		Params params; // ID=VALUE after S: plain values, as the workloads' (a dial's 0..10 as 0..1)
		for (int a = 5; a < argc; ++a) {
			const std::string kv = argv[a];
			const auto eq = kv.find('=');
			if (eq != std::string::npos)
				params.push_back({kv.substr(0, eq), std::stof(kv.substr(eq + 1))});
		}
		return keysMode(argc > 2 ? std::max(16, std::atoi(argv[2])) : 128, argc > 3 ? std::atoi(argv[3]) : 8,
		                argc > 4 ? std::max(1.0, std::atof(argv[4])) : 8.0, params);
	}
	if (mode == "blocks" && argc > 2) {
		// MOOG_PROFILE=1: the worst blocks, each partition's share of the block's duration
		const char *names[] = {"kbd", "contour", "noise", "osc", "modmix", "vcf", "vca", "a440"};
		for (const auto &c : all) {
			if (c.name != std::string(argv[2]))
				continue;
			g_blockIns = true;
			const auto r = run(c);
			// by instructions (steady, where a busy machine's times aren't), as a share of the
			// block's duration at the run's own instructions a second of CPU
			const double ipsCpu = r.ins / r.cpu;
			double worstIns = 0, worstAt = 0;
			for (size_t i = 0; i < r.blockIns.size(); ++i)
				if (r.blockIns[i] > worstIns) {
					worstIns = r.blockIns[i];
					worstAt = double(i) * kBlock / c.rate;
				}
			std::printf("%s: worst block by instructions %.2f M at %.3f s: %.1f %% of its duration at %.2f G/s; the mean block %.2f M\n", c.name,
			            worstIns / 1e6, worstAt, 100 * worstIns / ipsCpu / (kBlock / c.rate), ipsCpu / 1e9, r.ins / double(r.blockIns.size()) / 1e6);
			std::vector<size_t> idx(r.blocks.size());
			for (size_t i = 0; i < idx.size(); ++i)
				idx[i] = i;
			std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return r.blocks[a] > r.blocks[b]; });
			std::array<double, 8> mean{};
			for (const auto &pt : r.parts)
				for (size_t k = 0; k < 8; ++k)
					mean[k] += pt[k] / double(r.parts.size());
			std::printf("%-10s %7s", "block", "whole");
			for (const char *nm : names)
				std::printf(" %8s", nm);
			std::printf("\n%-10s %6.1f%%", "mean", 100 * r.cpu / c.seconds);
			for (double m : mean)
				std::printf(" %7.1f%%", 100 * m);
			std::printf("\n");
			for (size_t j = 0; j < std::min<size_t>(8, idx.size()); ++j) {
				const size_t i = idx[j];
				std::printf("%-10.3f %6.1f%%", double(i) * kBlock / c.rate, 100 * r.blocks[i]);
				for (double v : r.parts[i])
					std::printf(" %7.1f%%", 100 * v);
				std::printf("\n");
			}
		}
		return 0;
	}
	if (mode == "time") {
		const int n = argc > 2 ? std::max(1, std::atoi(argv[2])) : 3;
		const std::string only = argc > 3 ? argv[3] : "";
		std::printf("%-16s %8s %10s %8s %8s %9s %9s\n", "workload", "core %", "worst blk", "at s", "asleep", "Mins/s", "Mcyc/s");
		for (const auto &c : all) {
			if (!only.empty() && only != c.name)
				continue;
			// the worst block is each block's fastest over the N runs, then the slowest of those: a
			// block another process preempted in one run doesn't count (the runs are identical)
			Result best;
			std::vector<double> fastest;
			double cyc = 0;
			for (int i = 0; i < n; ++i) {
				auto r = run(c);
				cyc = i == 0 ? r.cyc : std::min(cyc, r.cyc);
				if (i == 0)
					fastest = r.blocks;
				for (size_t b = 0; b < fastest.size() && b < r.blocks.size(); ++b)
					fastest[b] = std::min(fastest[b], r.blocks[b]);
				if (i == 0 || r.cpu < best.cpu)
					best = std::move(r);
			}
			double worst = 0, worstAt = 0;
			for (size_t b = 0; b < fastest.size(); ++b)
				if (fastest[b] > worst) {
					worst = fastest[b];
					worstAt = double(b * kBlock) / c.rate;
				}
			std::printf("%-16s %7.1f%% %9.1f%% %8.3f %7.0f%% %9.0f %9.0f\n", c.name, 100 * best.cpu / c.seconds, 100 * worst, worstAt,
			            100 * best.asleep, best.ins / c.seconds / 1e6, cyc / c.seconds / 1e6);
			std::fflush(stdout);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 2) {
		const std::string dir = argv[2];
		const std::string only = argc > 3 ? argv[3] : "";
		std::error_code made;
		if (mode == "golden")
			std::filesystem::create_directories(dir, made); // (writeWav says if it can't write)
		int bad = 0;
		for (const auto &c : all) {
			if (!only.empty() && only != c.name)
				continue;
			const auto r = run(c);
			const std::string path = dir + "/" + c.name + ".wav";
			if (mode == "golden") {
				writeWav(path, r.out, int(c.rate));
				std::printf("%s\n", path.c_str());
				continue;
			}
			const auto ref = readWav(path);
			if (ref.size() != r.out.size()) {
				std::printf("%-16s missing or different length\n", c.name);
				++bad;
				continue;
			}
			double worst = 0;
			for (size_t i = 0; i < ref.size(); ++i)
				worst = std::max(worst, double(std::fabs(ref[i] - r.out[i])));
			if (worst == 0)
				std::printf("%-16s exact\n", c.name);
			else
				std::printf("%-16s %7.1f dB\n", c.name, 20 * std::log10(worst));
			std::fflush(stdout);
		}
		return bad ? 1 : 0;
	}
	std::fprintf(stderr, "unknown mode\n");
	return 1;
}
