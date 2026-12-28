// Every machine against the host's deadline: the machine in Lemus (host/LemusProcessor), played
// as a DAW plays it and timed block by block. A host's audio thread has one block's time to render
// one block; a block that takes longer is a crackle, whatever the average. So this reports the
// worst blocks against that time and what was happening in each (a note, a chord, a knob).
//
//   lemusdeadline_instrument|fx [ID...] [--block N] [--rate R] [--paced] [--load N] [--limit P]
//                               [--worst K] [--warm S] [--knob S] [--notes S] [--knobs A,B]
//                               [--computation F] [--no-rt]
//
// ID...: the machines (all of this host's when none). --block: the host's buffer (128); --rate (48000);
// --paced: wait for each block's time to come as a host does, on a real-time thread in an audio work
// interval (otherwise as fast as it goes on an ordinary thread at the audio QoS, timing each block:
// the machine's own cost, quicker; a real-time thread that never waits is demoted by the system); --load N: N threads of other work beside it; --limit P: exit
// 1 if any block took more than P % of its time (none); --worst K: the K slowest blocks listed (5);
// --warm S: seconds rendered first, untimed (6: power-on, firmware boots); --knob S: seconds per
// knob (1.6: up, held at the top, down, held at the bottom, back; 0: no knobs); --notes S: seconds of notes and of chords (8 each); --knobs A,B:
// only the knobs whose names hold one of these; --computation F: the real-time policy's computation
// as a share of the period (0.5); --no-rt: paced on an ordinary thread instead.
//
// The workload, the same for every machine and every run: notes walking over C2-C6 with jumps,
// then three-note chords, then every parameter swept to its top and held, to its bottom and held,
// and back to its default while notes go on (for an effect, a riff at its input throughout). Paced, on macOS, the rendering
// thread is a real-time thread in an audio work interval with each block's deadline, as a DAW's
// audio thread is (so the system schedules and clocks it as one).
#include "common.h"

#include "machines/drivers.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <limits>
#include <cstdlib>
#include <thread>
#include <vector>

#if defined(__APPLE__)
#include <AudioToolbox/AudioWorkInterval.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <os/workgroup.h>
#include <pthread.h>
#endif

namespace {

using namespace lemus;
using namespace lemus::test;

struct Options {
	int block = 128;
	double rate = 48000;
	bool paced = false;
	int load = 0;
	double limit = 0; // %; 0: none
	int worst = 5;
	double warm = 6, knob = 1.6, notes = 8;
	double computation = 0.5; // the real-time policy's computation, against the period
	bool realtime = true;     // false: an ordinary thread at the audio QoS, no work interval
	juce::StringArray knobs;  // only the knobs whose names contain one of these (all when empty)
};

struct Block {
	double cost; // its time against the block's
	double cpu;  // the rendering thread's own CPU time in it against the block's (what it took, without
	             // the time other threads had the core: steadier on a busy machine)
	double at;   // seconds into the timed part
	juce::String what;
};

// The calling thread's CPU time, in seconds.
double threadCpu()
{
#if defined(_WIN32)
	return 0; // not counted: the Windows thread times tick too coarsely for one block
#else
	timespec t{};
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
	return double(t.tv_sec) + double(t.tv_nsec) * 1e-9;
#endif
}

#if defined(__APPLE__)
mach_timebase_info_data_t g_tb;
uint64_t toTicks(double s) { return uint64_t(s * 1e9 * g_tb.denom / g_tb.numer); }
double toSeconds(uint64_t t) { return double(t) * g_tb.numer / g_tb.denom / 1e9; }
uint64_t now() { return mach_absolute_time(); }

// The policy a DAW's audio thread has: real time, a period of one block.
bool makeRealtime(double period, double computation)
{
	thread_time_constraint_policy_data_t p;
	p.period = uint32_t(toTicks(period));
	p.computation = uint32_t(toTicks(std::min(period * computation, 0.05)));
	p.constraint = uint32_t(toTicks(period));
	p.preemptible = 1;
	return thread_policy_set(mach_thread_self(), THREAD_TIME_CONSTRAINT_POLICY, thread_policy_t(&p),
	                         THREAD_TIME_CONSTRAINT_POLICY_COUNT) == KERN_SUCCESS;
}
#else
using Clock = std::chrono::steady_clock;
uint64_t now() { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count()); }
uint64_t toTicks(double s) { return uint64_t(s * 1e9); }
double toSeconds(uint64_t t) { return double(t) / 1e9; }
#endif

// The machine's parameters as the host sees them: the slots a machine parameter stands behind.
std::vector<int> usedSlots(LemusProcessor &p, const juce::StringArray &knobs)
{
	std::vector<int> slots;
	for (int i = 0; i < LemusProcessor::kSlots; ++i)
		if (p.slot(i).target() != nullptr) {
			const auto name = p.slot(i).getName(64);
			if (knobs.isEmpty() || std::any_of(knobs.begin(), knobs.end(), [&](const juce::String &k) { return name.containsIgnoreCase(k); }))
				slots.push_back(i);
		}
	return slots;
}

// One machine at one buffer size. Returns false if it couldn't run.
bool run(const juce::String &id, const Options &o, bool &overLimit)
{
	LemusProcessor p;
	if (!p.selectMachine(id) || p.machine() == nullptr) {
		std::printf("%-12s  (not run: it didn't load; its ROMs?)\n", id.toRawUTF8());
		return false;
	}
	const int B = o.block;
	const double period = B / o.rate;
	// the warm-up as an offline render: a firmware booting on its own thread is waited for (some
	// pass their input through meanwhile, so sound doesn't mean booted)
	p.setNonRealtime(true);
	p.setRateAndBufferSizeDetails(o.rate, B);
	p.prepareToPlay(o.rate, B);
	const int ins = p.getTotalNumInputChannels(), outs = p.getTotalNumOutputChannels();
	juce::AudioBuffer<float> buf(std::max({ins, outs, 2}), B);
	const auto riff = testSignal(int(o.rate * 2));
	const auto slots = usedSlots(p, o.knobs);
	std::vector<float> defaults;
	for (int s : slots)
		defaults.push_back(p.slot(s).getDefaultValue());

	// The timeline: notes, chords, then each knob in turn (notes going on), as block-by-block actions.
	// The warm-up lasts --warm seconds, and on until the machine has made a sound for a second (a
	// firmware that boots on a thread of its own is silent until it is up), 60 s at most.
	int warmBlocks = std::numeric_limits<int>::max();
	const int minWarm = int(o.warm / period), maxWarm = int(60.0 / period), heardFor = int(1.0 / period);
	const int noteBlocks = int(o.notes / period);
	const int knobBlocks = std::max(3, int(o.knob / period));
	const int timedBlocks = 2 * noteBlocks + (o.knob > 0 ? knobBlocks * int(slots.size()) : 0);
	std::vector<Block> blocks;
	blocks.reserve(size_t(timedBlocks));
	std::vector<int> held;
	int noteIndex = 0;
	long inPos = 0;
	juce::MidiBuffer midi;
	juce::String what;

	auto step = [&](int b) {
		midi.clear();
		buf.clear();
		what = {};
		const double t = b * period;
		const bool timed = b >= warmBlocks;
		const double tt = t - warmBlocks * period;
		// notes every 0.25 s, held 0.2 s; three at once in the chord part; on in the knob part too
		const bool chords = timed && tt >= o.notes && tt < 2 * o.notes;
		const double slot = 0.25;
		const long k0 = long(std::floor(t / slot)), k1 = long(std::floor((t + period) / slot));
		const double offAt = std::floor(t / slot) * slot + 0.2;
		if (!held.empty() && t <= offAt && t + period > offAt) {
			const int pos = std::clamp(int((offAt - t) * o.rate), 0, B - 1);
			for (int n : held)
				midi.addEvent(juce::MidiMessage::noteOff(1, n), pos);
			held.clear();
		}
		if (k1 != k0 || b == 0) {
			const int pos = b == 0 ? 0 : std::clamp(int((k1 * slot - t) * o.rate), 0, B - 1);
			const int base = 36 + (noteIndex * 7 + (noteIndex / 5) * 5) % 49; // C2..C6, with jumps
			const auto vel = uint8_t(40 + (noteIndex * 37) % 88);
			++noteIndex;
			if (!held.empty())
				for (int n : held)
					midi.addEvent(juce::MidiMessage::noteOff(1, n), pos);
			held.clear();
			for (int n : chords ? std::vector<int>{base, base + 4, base + 7} : std::vector<int>{base}) {
				midi.addEvent(juce::MidiMessage::noteOn(1, std::min(n, 108), vel), pos);
				held.push_back(std::min(n, 108));
			}
			what = (chords ? "chord " : "note ") + juce::MidiMessage::getMidiNoteName(base, true, true, 3);
		}
		// the knobs: up to the top and held there, down to the bottom and held there, back to the
		// default, a value each block (a sweep alone only grazes a setting that overloads for as long
		// as it stays: the MS-20's LPF at full CUTOFF and PEAK)
		const int kb = b - warmBlocks - 2 * noteBlocks;
		if (timed && kb >= 0 && kb / knobBlocks < int(slots.size())) {
			const int k = kb / knobBlocks, s = slots[size_t(k)];
			const double f = double(kb % knobBlocks) / (knobBlocks - 1);
			const double d = defaults[size_t(k)];
			auto ramp = [&](double from, double to, double f0, double f1) { return from + (to - from) * (f - f0) / (f1 - f0); };
			const double v = f < 0.15 ? ramp(d, 1, 0, 0.15)
			                 : f < 0.40 ? 1.0
			                 : f < 0.55 ? ramp(1, 0, 0.40, 0.55)
			                 : f < 0.80 ? 0.0
			                            : ramp(0, d, 0.80, 1.0);
			p.slot(s).setValue(f >= 1.0 ? float(d) : std::clamp(float(v), 0.0f, 1.0f));
			if (what.isEmpty())
				what = "knob " + p.slot(s).getName(40);
			else
				what << ", knob " << p.slot(s).getName(40);
		}
		if (ins > 0) // an effect's input: the riff
			for (int ch = 0; ch < ins; ++ch)
				for (int i = 0; i < B; ++i)
					buf.setSample(ch, i, riff.getSample(std::min(ch, 1), int((inPos + i) % riff.getNumSamples())));
		inPos += B;
	};

	std::atomic<bool> stop{false};
	std::vector<std::thread> loaders;
	for (int i = 0; i < o.load; ++i)
		loaders.emplace_back([&] {
			volatile double x = 1;
			while (!stop.load(std::memory_order_relaxed))
				for (int k = 0; k < 10000; ++k)
					x = x * 1.0000001 + 1e-9;
		});

	std::atomic<bool> finished{false};
	std::thread audio([&] {
#if defined(__APPLE__)
		pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
		// the warm-up, untimed, on an ordinary thread as fast as it goes (a real-time thread that never
		// waits is demoted by the system for a while, which would land in the timed part)
		// (as fast as it goes, a firmware booting on its own thread needs real time: wait for it)
		int b = 0, heard = -1;
		const auto warmStart = std::chrono::steady_clock::now();
		auto wallLeft = [&] { return std::chrono::steady_clock::now() - warmStart < std::chrono::seconds(60); };
		for (; b < maxWarm || (heard < 0 && wallLeft()); ++b) {
			if (heard < 0 && b >= minWarm)
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			step(b);
			{
				const juce::ScopedLock sl(p.getCallbackLock());
				p.processBlock(buf, midi);
			}
			if (heard < 0 && buf.getMagnitude(0, B) > 1e-5f)
				heard = b;
			if (b + 1 >= minWarm && heard >= 0 && b - heard >= heardFor)
				break;
		}
		warmBlocks = b + 1;
		p.setNonRealtime(false);
		if (heard < 0)
			std::printf("%-12s  (silent through the warm-up: timed anyway)\n", id.toRawUTF8());
#if defined(__APPLE__)
		// paced: from here a real-time thread in an audio work interval, as a DAW's audio thread, and
		// three seconds of blocks untimed first so the system has seen the load (after one, a run in five
		// still started on a slow core for half a second)
		os_workgroup_interval_t wg = nullptr;
		os_workgroup_join_token_s token{};
		bool joined = false;
		if (o.realtime && o.paced) {
			makeRealtime(period, o.computation);
			wg = os_workgroup_interval_t(AudioWorkIntervalCreate("lemusdeadline", OS_CLOCK_MACH_ABSOLUTE_TIME, nullptr));
			joined = wg != nullptr && os_workgroup_join(wg, &token) == 0;
		}
#endif
		uint64_t next = now() + toTicks(period);
		if (o.paced) {
			const int settle = int(3.0 / period);
			b = warmBlocks;
			for (int k = 0; k < settle; ++k, ++b) {
				step(b);
#if defined(__APPLE__)
				mach_wait_until(next);
				if (joined)
					os_workgroup_interval_start(wg, now(), next + toTicks(period), nullptr);
#else
				std::this_thread::sleep_until(Clock::time_point(std::chrono::nanoseconds(next)));
#endif
				{
					const juce::ScopedLock sl(p.getCallbackLock());
					p.processBlock(buf, midi);
				}
#if defined(__APPLE__)
				if (joined)
					os_workgroup_interval_finish(wg, nullptr);
#endif
				next += toTicks(period);
			}
			warmBlocks = b;
		}
		for (b = warmBlocks; b < warmBlocks + timedBlocks; ++b) {
			step(b);
			if (o.paced) {
#if defined(__APPLE__)
				mach_wait_until(next);
#else
				std::this_thread::sleep_until(Clock::time_point(std::chrono::nanoseconds(next)));
#endif
			}
			const double c0 = threadCpu();
			const uint64_t t0 = now();
			// this block's deadline: a period after it was due (paced), or after it started
			const uint64_t deadline = (o.paced ? next : t0) + toTicks(period);
#if defined(__APPLE__)
			if (joined)
				os_workgroup_interval_start(wg, t0, deadline, nullptr);
#endif
			{
				const juce::ScopedLock sl(p.getCallbackLock());
				p.processBlock(buf, midi);
			}
			const double cost = toSeconds(now() - t0) / period;
			const double cpu = (threadCpu() - c0) / period;
#if defined(__APPLE__)
			if (joined)
				os_workgroup_interval_finish(wg, nullptr);
#endif
			if (b >= warmBlocks)
				blocks.push_back({cost, cpu, (b - warmBlocks) * period, what});
			if (o.paced)
				next += toTicks(period);
		}
#if defined(__APPLE__)
		if (joined)
			os_workgroup_leave(wg, &token);
		if (wg != nullptr)
			os_release(wg);
#endif
		finished = true;
	});
	// The message thread keeps running meanwhile, as in a host: a firmware that boots on a thread
	// of its own may finish on it.
	while (!finished.load())
		pump(20);
	audio.join();
	stop = true;
	for (auto &t : loaders)
		t.join();
	p.releaseResources();

	if (blocks.empty())
		return false;
	// Each figure twice: the block's time on the clock (what the host sees), and the thread's own CPU
	// time in it (what the machine took; on a busy computer the clock also counts other work).
	auto stats = [&](double Block::*field, const char *label) {
		std::vector<double> v;
		for (const auto &bl : blocks)
			v.push_back(bl.*field);
		double avg = 0;
		for (double c : v)
			avg += c;
		avg /= double(v.size());
		std::sort(v.begin(), v.end());
		auto pct = [&](double q) { return v[std::min(v.size() - 1, size_t(q * double(v.size())))]; };
		int over = 0;
		for (double c : v)
			over += c > 1.0 ? 1 : 0;
		std::printf("%-12s  B=%-4d %-5s avg %5.1f %%  p99 %6.1f %%  p99.9 %6.1f %%  worst %7.1f %%  over %d/%zu\n", id.toRawUTF8(), B,
		            label, avg * 100, pct(0.99) * 100, pct(0.999) * 100, v.back() * 100, over, v.size());
		return v.back();
	};
	const double worstWall = stats(&Block::cost, "clock");
	const double worstCpu = stats(&Block::cpu, "cpu");
	// By part: notes, chords, knobs (CPU time: average and worst), and the knobs with the worst blocks.
	auto part = [&](double from, double to, const char *label) {
		double sum = 0, worst = 0;
		int n = 0;
		for (const auto &bl : blocks)
			if (bl.at >= from && bl.at < to) {
				sum += bl.cpu;
				worst = std::max(worst, bl.cpu);
				++n;
			}
		if (n > 0)
			std::printf("              %-6s avg %5.1f %%  worst %7.1f %%\n", label, 100 * sum / n, 100 * worst);
	};
	part(0, o.notes, "notes");
	part(o.notes, 2 * o.notes, "chords");
	part(2 * o.notes, 1e9, "knobs");
	{
		std::vector<std::pair<double, juce::String>> knobs; // worst CPU per knob
		for (const auto &bl : blocks) {
			const int at = bl.what.indexOf("knob ");
			if (at < 0)
				continue;
			const auto name = bl.what.substring(at + 5);
			auto it = std::find_if(knobs.begin(), knobs.end(), [&](const auto &k) { return k.second == name; });
			if (it == knobs.end())
				knobs.push_back({bl.cpu, name});
			else
				it->first = std::max(it->first, bl.cpu);
		}
		std::sort(knobs.begin(), knobs.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
		juce::String line;
		for (size_t i = 0; i < std::min<size_t>(6, knobs.size()); ++i)
			line << (i ? ", " : "") << knobs[i].second << " " << juce::String(100 * knobs[i].first, 0) << " %";
		if (line.isNotEmpty())
			std::printf("              knobs' worst: %s\n", line.toRawUTF8());
	}
	auto order = blocks;
	std::sort(order.begin(), order.end(), [](const Block &a, const Block &b) { return a.cpu > b.cpu; });
	for (int i = 0; i < std::min(o.worst, int(order.size())); ++i)
		std::printf("              cpu %7.1f %%  clock %7.1f %%  at %6.2f s  %s\n", order[size_t(i)].cpu * 100, order[size_t(i)].cost * 100,
		            order[size_t(i)].at, order[size_t(i)].what.isEmpty() ? "-" : order[size_t(i)].what.toRawUTF8());
	std::fflush(stdout);
	if (o.limit > 0 && std::max(worstWall, worstCpu) * 100 > o.limit)
		overLimit = true;
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
#if defined(__APPLE__)
	mach_timebase_info(&g_tb);
#endif
	Options o;
	juce::StringArray ids;
	for (int i = 1; i < argc; ++i) {
		const juce::String a(argv[i]);
		auto next = [&] { return i + 1 < argc ? juce::String(argv[++i]) : juce::String(); };
		if (a == "--block") o.block = next().getIntValue();
		else if (a == "--rate") o.rate = next().getDoubleValue();
		else if (a == "--paced") o.paced = true;
		else if (a == "--load") o.load = next().getIntValue();
		else if (a == "--limit") o.limit = next().getDoubleValue();
		else if (a == "--worst") o.worst = next().getIntValue();
		else if (a == "--warm") o.warm = next().getDoubleValue();
		else if (a == "--knob") o.knob = next().getDoubleValue();
		else if (a == "--notes") o.notes = next().getDoubleValue();
		else if (a == "--computation") o.computation = next().getDoubleValue();
		else if (a == "--no-rt") o.realtime = false;
		else if (a == "--knobs") o.knobs = juce::StringArray::fromTokens(next(), ",", "");
		else if (a.startsWith("--")) {
			std::fprintf(stderr, "unknown option %s\n", argv[i]);
			return 2;
		} else
			ids.add(a);
	}
	if (o.block <= 0 || o.rate <= 0)
		return 2;
	lemus::romfolder::setOverride(juce::File(juce::String(LEMUS_PRIVATE_DIR) + "/roms"));
	if (ids.isEmpty())
		for (const auto &m : lemus::machines())
			ids.add(m.id);
	std::printf("%s, %d-sample blocks at %.0f Hz (%.2f ms), %s%s\n", JucePlugin_Name, o.block, o.rate, 1000.0 * o.block / o.rate,
	            o.paced ? "paced" : "free-running", o.load > 0 ? (", " + juce::String(o.load) + " threads of load").toRawUTF8() : "");
	bool overLimit = false;
	for (const auto &id : ids)
		run(id, o, overLimit);
	return overLimit ? 1 : 0;
}
