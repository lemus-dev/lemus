// tr606bench: times the TR-606 processor on fixed workloads at 44.1 and 48 kHz, and keeps golden
// renders to show that speed work leaves the sound alone.
//
//   tr606bench time [SECONDS]   per workload: CPU % of one core, the worst 512-sample block, the share
//                               of blocks the board slept through, and at 48 kHz the instructions and
//                               cycles a second of audio takes (Apple Silicon: instructions are steady
//                               to 0.2 % where time moves 10 % with the machine's load)
//   tr606bench golden DIR       renders every workload at 48 kHz into DIR/<workload>.wav
//   tr606bench check DIR        renders them again and prints the largest difference in dB against
//                               DIR's (exit 1 if any is over -120 dBFS)
//
// Workloads (MIDI, no CPU, so they don't depend on the ROM; "sequencer" runs the firmware when the
// ROM is there): idle, each voice alone every 125 ms (bd ... ch), busy (a 16-step beat with every
// voice at 120 BPM, accents), all (every voice on every 16th), automation (busy with every knob
// swept), sequencer (the internal clock playing a pattern written from the panel).
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#if defined(__APPLE__)
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace {
struct FakePlayHead : juce::AudioPlayHead {
	juce::Optional<PositionInfo> getPosition() const override
	{
		PositionInfo p;
		p.setIsPlaying(false);
		p.setBpm(120);
		return p;
	}
};

const int kNotes[] = {36, 38, 43, 50, 49, 46, 42};
const char *kVoiceNames[] = {"bd", "sd", "lt", "ht", "cy", "oh", "ch"};

struct Workload {
	std::string name;
	// the MIDI for the block starting at `pos` (samples), `n` long, at `rate`; knob moves too
	std::function<void(TR606Processor &, juce::MidiBuffer &, int64_t pos, int n, double rate)> feed;
	bool needsRom = false;
};

void notesEvery(juce::MidiBuffer &m, int64_t pos, int n, double rate, double period, const std::function<void(int step, juce::MidiBuffer &, int at)> &f)
{
	const int64_t p = int64_t(period * rate);
	for (int64_t s = (pos + p - 1) / p * p; s < pos + n; s += p)
		f(int(s / p), m, int(s - pos));
}

std::vector<Workload> workloads()
{
	std::vector<Workload> w;
	w.push_back({"idle", [](TR606Processor &, juce::MidiBuffer &, int64_t, int, double) {}});
	for (int v = 0; v < 7; ++v)
		w.push_back({kVoiceNames[v], [v](TR606Processor &, juce::MidiBuffer &m, int64_t pos, int n, double rate) {
			             notesEvery(m, pos, n, rate, 0.125, [v](int, juce::MidiBuffer &mm, int at) {
				             mm.addEvent(juce::MidiMessage::noteOn(10, kNotes[v], juce::uint8(90)), at);
			             });
		             }});
	auto busy = [](TR606Processor &, juce::MidiBuffer &m, int64_t pos, int n, double rate) {
		notesEvery(m, pos, n, rate, 0.125, [](int step, juce::MidiBuffer &mm, int at) {
			const int s = step % 16;
			const auto vel = juce::uint8(s % 4 == 0 ? 120 : 80);
			if (s == 0 || s == 6 || s == 10)
				mm.addEvent(juce::MidiMessage::noteOn(10, 36, vel), at);
			if (s == 4 || s == 12)
				mm.addEvent(juce::MidiMessage::noteOn(10, 38, vel), at);
			if (s == 14)
				mm.addEvent(juce::MidiMessage::noteOn(10, 43, vel), at);
			if (s == 15)
				mm.addEvent(juce::MidiMessage::noteOn(10, 50, vel), at);
			if (s == 0)
				mm.addEvent(juce::MidiMessage::noteOn(10, 49, vel), at);
			mm.addEvent(juce::MidiMessage::noteOn(10, s % 4 == 2 ? 46 : 42, vel), at);
		});
	};
	w.push_back({"busy", busy});
	w.push_back({"all", [](TR606Processor &, juce::MidiBuffer &m, int64_t pos, int n, double rate) {
		             notesEvery(m, pos, n, rate, 0.125, [](int step, juce::MidiBuffer &mm, int at) {
			             for (int v = 0; v < 7; ++v)
				             if (v != 6 || step % 2) // OH and CH alternate (CH chokes OH)
					             mm.addEvent(juce::MidiMessage::noteOn(10, v == 5 && step % 2 ? 42 : kNotes[v], juce::uint8(step % 4 == 0 ? 120 : 80)), at);
		             });
	             }});
	w.push_back({"automation", [busy](TR606Processor &p, juce::MidiBuffer &m, int64_t pos, int n, double rate) {
		             busy(p, m, pos, n, rate);
		             const double t = double(pos) / rate;
		             int k = 0;
		             for (const char *id : {"ac_level", "bd_level", "sd_level", "tom_level", "cy_level", "hh_level"})
			             if (auto *q = p.params().getParameter(id))
				             q->setValueNotifyingHost(float(0.5 + 0.45 * std::sin(t * (1.3 + 0.37 * k++))));
	             }});
	w.push_back({"sequencer", [](TR606Processor &, juce::MidiBuffer &, int64_t, int, double) {}, true});
	return w;
}

// The sequencer workload's start: a beat written straight into a new processor's RAM through the
// panel would take seconds; run() writes it through the keys once (programPattern in plugintest is
// the tested path): here a simple pattern is entered the same way.
void press(TR606Processor &p, int key, double rate, std::function<void(double)> runFor)
{
	p.setKey(key, true);
	runFor(0.13);
	p.setKey(key, false);
	runFor(0.13);
	(void)rate;
}

void setUpSequencer(TR606Processor &p, double rate, std::function<void(double)> runFor)
{
	using P = TR606Processor;
	p.setRam({}); // from a cleared memory, as before the factory rhythms: the firmware's phase at the
	              // render's start depends on what pattern 1 held before CLEAR
	auto choose = [&](const char *id, int i) {
		if (auto *q = dynamic_cast<juce::AudioParameterChoice *>(p.params().getParameter(id)))
			*q = i;
	};
	choose(P::kModeId, 3); // Pattern Write
	runFor(0.2);
	press(p, P::Step1, rate, runFor);
	p.setKey(P::Step1, true);
	runFor(0.1);
	press(p, P::Clear, rate, runFor);
	p.setKey(P::Step1, false);
	press(p, P::RunStop, rate, runFor);
	choose(P::kScaleId, 0);
	press(p, P::Function, rate, runFor);
	p.setKey(P::Function, true);
	runFor(0.1);
	press(p, P::Step1 + 15, rate, runFor);
	p.setKey(P::Function, false);
	runFor(0.1);
	auto steps = [&](int inst, std::initializer_list<int> keys) {
		choose(P::kInstrumentId, inst);
		runFor(0.1);
		for (int k : keys)
			press(p, P::Step1 + k - 1, rate, runFor);
	};
	steps(1, {1, 7, 11});
	steps(2, {5, 13});
	steps(5, {1});
	steps(7, {1, 3, 5, 7, 9, 11, 13, 15});
	steps(6, {16});
	steps(0, {1, 9});
	choose(P::kModeId, 2); // Pattern Play: keeps running
	runFor(0.2);
}

// The process's instructions and cycles so far (Apple Silicon; 0 elsewhere).
void counters(double &instructions, double &cycles)
{
	instructions = cycles = 0;
#if defined(__APPLE__)
	rusage_info_v4 r{};
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&r)) == 0) {
		instructions = double(r.ri_instructions);
		cycles = double(r.ri_cycles);
	}
#endif
}

struct Result {
	double cpuPercent = 0, worstBlockPercent = 0, asleep = 0;
	double mins = 0, mcyc = 0; // millions of instructions and cycles a second of audio
	double worstIns = 0;       // the most instructions a block took, in millions a second of its audio
	std::string worstProfile;  // TR606_PROFILE: that block's time per circuit
	double worstAt = 0;
	juce::AudioBuffer<float> audio;
};

Result runWorkload(const Workload &w, const juce::MemoryBlock *rom, double rate, double seconds, bool keepAudio)
{
	TR606Processor p(rom);
	FakePlayHead ph;
	p.setPlayHead(&ph);
	// TR606_BLOCK (tools): the host's block (512)
	const int block = std::getenv("TR606_BLOCK") ? std::max(16, std::atoi(std::getenv("TR606_BLOCK"))) : 512;
	p.prepareToPlay(rate, block);
	juce::AudioBuffer<float> buf(2, block);
	int64_t pos = 0;
	auto plain = [&](double s) {
		for (int64_t end = pos + int64_t(s * rate); pos < end; pos += block) {
			juce::MidiBuffer m;
			buf.clear();
			p.processBlock(buf, m);
		}
	};
	if (w.needsRom)
		setUpSequencer(p, rate, plain);
	pos = 0;
	Result r;
	const int total = int(seconds * rate);
	if (keepAudio)
		r.audio.setSize(1, total);
	double busy = 0, worst = 0;
	int blocks = 0, slept = 0;
	double i0, c0;
	counters(i0, c0);
	for (int at = 0; at < total; at += block) {
		const int n = std::min(block, total - at);
		buf.setSize(2, n, false, false, true);
		buf.clear();
		juce::MidiBuffer m;
		w.feed(p, m, at, n, rate);
		static const bool profiling = std::getenv("TR606_PROFILE") != nullptr;
		std::vector<std::pair<std::string, double>> prof0;
		if (profiling)
			prof0 = p.board().profile();
		double bi0, bc0, bi1, bc1;
		counters(bi0, bc0);
		const auto t0 = std::chrono::steady_clock::now();
		p.processBlock(buf, m);
		const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		counters(bi1, bc1);
		const double ins = (bi1 - bi0) / 1e6 / (n / rate);
		if (profiling && ins > r.worstIns) { // tools: where the worst block's time went
			const auto prof1 = p.board().profile();
			r.worstProfile.clear();
			for (size_t k = 0; k < prof1.size() && k < prof0.size(); ++k)
				r.worstProfile += "    " + prof1[k].first + " " + std::to_string(int(1e6 * (prof1[k].second - prof0[k].second))) + " us\n";
			r.worstAt = double(at) / rate;
		}
		r.worstIns = std::max(r.worstIns, ins);
		busy += dt;
		worst = std::max(worst, dt / (n / rate));
		++blocks;
		slept += p.voiceAsleep();
		if (keepAudio)
			r.audio.copyFrom(0, at, buf, 0, 0, n);
	}
	if (std::getenv("TR606_PROFILE") != nullptr) { // tools: each circuit's share of the whole run's stepping time
		const auto prof = p.board().profile();
		double sum = 0;
		for (const auto &c : prof)
			sum += c.second;
		r.worstProfile += "  whole run, share of stepping time:\n";
		for (const auto &c : prof)
			r.worstProfile += "    " + c.first + " " + std::to_string(int(1000 * c.second / std::max(1e-12, sum)) / 10.0).substr(0, 4) + " %\n";
	}
	double i1, c1;
	counters(i1, c1);
	r.mins = (i1 - i0) / 1e6 / seconds;
	r.mcyc = (c1 - c0) / 1e6 / seconds;
	if (std::getenv("TR606_REPORT")) // tools: what each circuit's solver did in this workload
		std::fprintf(stderr, "%s (%.0f Hz):\n%s", w.name.c_str(), rate, p.board().blockReport().c_str());
	r.cpuPercent = 100 * busy / seconds;
	r.worstBlockPercent = 100 * worst;
	r.asleep = double(slept) / std::max(1, blocks);
	return r;
}

void writeWav(const juce::File &f, const juce::AudioBuffer<float> &b, double rate)
{
	f.deleteFile();
	juce::WavAudioFormat wav;
	std::unique_ptr<juce::OutputStream> s(f.createOutputStream());
	const auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(32).withSampleFormat(
	    juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
	if (auto w = wav.createWriterFor(s, opts))
		w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
}

juce::AudioBuffer<float> readWav(const juce::File &f)
{
	juce::WavAudioFormat wav;
	juce::AudioBuffer<float> b;
	if (auto r = std::unique_ptr<juce::AudioFormatReader>(wav.createReaderFor(f.createInputStream().release(), true))) {
		b.setSize(1, int(r->lengthInSamples));
		r->read(&b, 0, int(r->lengthInSamples), 0, true, false);
	}
	return b;
}
} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const std::string mode = argc > 1 ? argv[1] : "time";
	juce::MemoryBlock rom;
	juce::File(TR606_ROM_PATH).loadFileAsData(rom);
	const juce::MemoryBlock *romp = rom.getSize() == 2048 ? &rom : nullptr;
	if (mode == "time") {
		const double seconds = argc > 2 ? std::atof(argv[2]) : 10.0;
		std::printf("%-11s %18s %18s %8s %9s %9s\n", "workload", "CPU % 44.1 / 48", "worst block %", "asleep", "Mins/s 48", "Mcyc/s 48");
		const char *only = std::getenv("TR606_ONLY"); // tools: one workload, at 48 kHz only (profiling)
		for (const auto &w : workloads()) {
			if (w.needsRom && !romp)
				continue;
			if (only && w.name != only)
				continue;
			if (only) {
				const auto b = runWorkload(w, romp, 48000, seconds, false);
				std::printf("%-11s %8s / %7.1f %8s / %7.1f %7.0f%% %9.0f %9.0f  worst block %6.0f Mins/s\n", w.name.c_str(), "", b.cpuPercent, "",
				            b.worstBlockPercent, 100 * b.asleep, b.mins, b.mcyc, b.worstIns);
				if (!b.worstProfile.empty())
					std::printf("  worst block at %.3f s:\n%s", b.worstAt, b.worstProfile.c_str());
				continue;
			}
			const auto a = runWorkload(w, romp, 44100, seconds, false), b = runWorkload(w, romp, 48000, seconds, false);
			std::printf("%-11s %8.1f / %7.1f %8.1f / %7.1f %7.0f%% %9.0f %9.0f\n", w.name.c_str(), a.cpuPercent, b.cpuPercent, a.worstBlockPercent,
			            b.worstBlockPercent, 100 * b.asleep, b.mins, b.mcyc);
		}
		return 0;
	}
	if ((mode == "golden" || mode == "check") && argc > 2) {
		const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
		dir.createDirectory();
		int bad = 0;
		for (const auto &w : workloads()) {
			if (w.needsRom && !romp)
				continue;
			const auto r = runWorkload(w, romp, 48000, 6.0, true);
			const auto f = dir.getChildFile(w.name + ".wav");
			if (mode == "golden") {
				writeWav(f, r.audio, 48000);
				std::printf("%-11s written\n", w.name.c_str());
				continue;
			}
			const auto g = readWav(f);
			double diff = g.getNumSamples() == r.audio.getNumSamples() ? 0 : 1;
			for (int i = 0; i < std::min(g.getNumSamples(), r.audio.getNumSamples()); ++i)
				diff = std::max(diff, double(std::abs(g.getSample(0, i) - r.audio.getSample(0, i))));
			const double db = 20 * std::log10(diff + 1e-30);
			std::printf("%-11s largest difference %7.1f dBFS%s\n", w.name.c_str(), db, db > -120 ? "  <-- differs" : "");
			bad += db > -120;
		}
		return bad ? 1 : 0;
	}
	std::fprintf(stderr, "usage: tr606bench time [SECONDS] | golden DIR | check DIR\n");
	return 2;
}
