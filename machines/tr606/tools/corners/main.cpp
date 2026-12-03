// tr606corners: renders the controls' extremes through the processor and fails on any circuit step
// the solver didn't converge on, or on output that isn't finite or bounded. Each voice at both ends of ACCENT and its LEVEL,
// VOLUME at both ends, every voice at once accented at full VOLUME (the mixer driven into its
// clamps), the knobs swept and jumping during hits; at 44.1, 48 and 88.2 kHz.
//
//   tr606corners [--rate HZ] [--only TEXT] [--wav DIR]
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>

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
const char *kLevelIds[] = {"bd_level", "sd_level", "tom_level", "tom_level", "cy_level", "hh_level", "hh_level"};

void set(TR606Processor &p, const char *id, float v)
{
	if (auto *q = p.params().getParameter(id))
		q->setValueNotifyingHost(v);
}

struct Case {
	std::string name;
	std::function<void(TR606Processor &)> setUp;
	std::function<void(TR606Processor &, juce::MidiBuffer &, int64_t pos, int n, double rate)> feed;
	double seconds = 1.5;
};

std::vector<Case> cases()
{
	std::vector<Case> c;
	for (int v = 0; v < 7; ++v)
		for (float acc : {0.0f, 1.0f})
			for (float lvl : {0.0f, 1.0f}) {
				char name[64];
				std::snprintf(name, sizeof name, "%s accent %.0f level %.0f", kVoiceNames[v], acc, lvl);
				c.push_back({name,
				             [=](TR606Processor &p) {
					             set(p, "ac_level", acc);
					             set(p, kLevelIds[v], lvl);
					             set(p, "volume", 1.0f);
				             },
				             [=](TR606Processor &, juce::MidiBuffer &m, int64_t pos, int n, double rate) {
					             for (double t : {0.05, 0.6})
						             if (const int64_t s = int64_t(t * rate); s >= pos && s < pos + n)
							             m.addEvent(juce::MidiMessage::noteOn(10, kNotes[v], juce::uint8(t < 0.5 ? 60 : 127)), int(s - pos));
				             },
				             1.5});
			}
	c.push_back({"everything accented, full volume",
	             [](TR606Processor &p) {
		             for (const char *id : {"ac_level", "bd_level", "sd_level", "tom_level", "cy_level", "hh_level", "volume"})
			             set(p, id, 1.0f);
	             },
	             [](TR606Processor &, juce::MidiBuffer &m, int64_t pos, int n, double rate) {
		             const int64_t period = int64_t(0.125 * rate);
		             for (int64_t s = (pos + period - 1) / period * period; s < pos + n; s += period)
			             for (int v = 0; v < 6; ++v)
				             m.addEvent(juce::MidiMessage::noteOn(10, kNotes[v], juce::uint8(127)), int(s - pos));
	             },
	             3.0});
	c.push_back({"knobs swept and jumping",
	             [](TR606Processor &p) { set(p, "volume", 1.0f); },
	             [](TR606Processor &p, juce::MidiBuffer &m, int64_t pos, int n, double rate) {
		             const int64_t period = int64_t(0.1 * rate);
		             for (int64_t s = (pos + period - 1) / period * period; s < pos + n; s += period)
			             m.addEvent(juce::MidiMessage::noteOn(10, kNotes[(s / period) % 7], juce::uint8(127)), int(s - pos));
		             const double t = double(pos) / rate;
		             int k = 0;
		             for (const char *id : {"ac_level", "bd_level", "sd_level", "tom_level", "cy_level", "hh_level"}) {
			             const double x = (k % 2) ? 0.5 + 0.5 * std::sin(t * 9.0 * (k + 1)) : (std::fmod(t * 3.0 + k * 0.17, 1.0) < 0.5 ? 0.0 : 1.0);
			             set(p, id, float(x));
			             ++k;
		             }
	             },
	             3.0});
	return c;
}
} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	std::vector<double> rates{44100, 48000, 88200};
	std::string only;
	juce::File wavDir;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rate" && i + 1 < argc)
			rates = {std::atof(argv[++i])};
		else if (a == "--only" && i + 1 < argc)
			only = argv[++i];
		else if (a == "--wav" && i + 1 < argc)
			wavDir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[++i]);
	}
	int failures = 0;
	for (double rate : rates)
		for (const auto &k : cases()) {
			if (!only.empty() && k.name.find(only) == std::string::npos)
				continue;
			TR606Processor p(nullptr);
			FakePlayHead ph;
			p.setPlayHead(&ph);
			k.setUp(p);
			const int block = 512;
			p.prepareToPlay(rate, block);
			const int total = int(k.seconds * rate);
			juce::AudioBuffer<float> out(1, total), buf(2, block);
			for (int at = 0; at < total; at += block) {
				const int n = std::min(block, total - at);
				buf.setSize(2, n, false, false, true);
				buf.clear();
				juce::MidiBuffer m;
				k.feed(p, m, at, n, rate);
				p.processBlock(buf, m);
				out.copyFrom(0, at, buf, 0, 0, n);
			}
			long failed = 0;
			for (const auto &s : p.solverStats())
				failed += s.stats.failures;
			bool finite = true;
			float peak = 0;
			for (int i = 0; i < total; ++i) {
				const float v = out.getSample(0, i);
				finite = finite && std::isfinite(v);
				peak = std::max(peak, std::abs(v));
			}
			// bounded: inside the board's +15 V supply at the jack, whatever full scale is
			const bool ok = failed == 0 && finite && peak * tr606::VoiceBoard::kVoltsFullScale < 15.0;
			failures += !ok;
			std::printf("%-6.0f %-34s peak %6.1f dBFS  unconverged %ld%s\n", rate, k.name.c_str(), 20 * std::log10(peak + 1e-12), failed,
			            ok ? "" : "  <-- FAIL");
			if (wavDir != juce::File()) {
				wavDir.createDirectory();
				auto name = juce::String(k.name).replaceCharacters(" ,", "__") + "_" + juce::String(int(rate)) + ".wav";
				auto f = wavDir.getChildFile(name);
				f.deleteFile();
				juce::WavAudioFormat wav;
				std::unique_ptr<juce::OutputStream> s(f.createOutputStream());
				const auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(32).withSampleFormat(
				    juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
				if (auto w = wav.createWriterFor(s, opts))
					w->writeFromAudioSampleBuffer(out, 0, total);
			}
		}
	std::printf("%s: %d failing case%s\n", failures ? "FAILED" : "passed", failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
