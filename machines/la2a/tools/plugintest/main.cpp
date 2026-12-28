// Headless plugin test: runs La2aProcessor without a host. Checks silence and sleep (exact zeros,
// waking the same as if it had run through), POWER, the knobs' effect, INPUT, the meter, NaN and
// infinity in, no allocation in the audio thread, random-settings stress, every sample rate and
// block size, mono, a long run, and the state round trip. With an output directory it also writes a
// WAV of the stress run and a PNG of the view.
//   la2aplugintest [OUT_DIR]
#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>

// Allocations counted while g_counting is on (none on the audio thread: tests/plugin.cpp, testAudioThreadMemory)
static std::atomic<bool> g_counting{false};
static std::atomic<long> g_allocs{0};

void *operator new(std::size_t n)
{
	if (g_counting.load(std::memory_order_relaxed))
		g_allocs.fetch_add(1, std::memory_order_relaxed);
	if (void *q = std::malloc(n ? n : 1))
		return q;
	throw std::bad_alloc();
}
void *operator new[](std::size_t n) { return operator new(n); }
void operator delete(void *q) noexcept { std::free(q); }
void operator delete[](void *q) noexcept { std::free(q); }
void operator delete(void *q, std::size_t) noexcept { std::free(q); }
void operator delete[](void *q, std::size_t) noexcept { std::free(q); }

namespace {
int g_failures = 0;

void check(bool ok, const juce::String &what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.toRawUTF8());
	if (!ok)
		++g_failures;
}

void setParam(La2aProcessor &p, const char *id, float plain)
{
	auto *par = p.params().getParameter(id);
	par->setValueNotifyingHost(par->convertTo0to1(plain));
}

juce::AudioBuffer<float> run(La2aProcessor &p, double seconds, double rate, int block, std::function<float(int)> gen, int channels = 2,
                             std::function<void(int)> perBlock = {})
{
	const int total = int(seconds * rate);
	juce::AudioBuffer<float> out(channels, total);
	juce::AudioBuffer<float> buf(channels, block);
	juce::MidiBuffer midi;
	int b = 0;
	for (int pos = 0; pos < total; pos += block, ++b) {
		if (perBlock)
			perBlock(b);
		const int n = std::min(block, total - pos);
		buf.setSize(channels, n, false, false, true);
		for (int ch = 0; ch < channels; ++ch)
			for (int i = 0; i < n; ++i)
				buf.setSample(ch, i, gen(pos + i));
		p.processBlock(buf, midi);
		for (int ch = 0; ch < channels; ++ch)
			out.copyFrom(ch, pos, buf, ch, 0, n);
	}
	return out;
}

double rms(const juce::AudioBuffer<float> &b, int from, int n, int ch = 0)
{
	double s = 0;
	for (int i = from; i < from + n && i < b.getNumSamples(); ++i)
		s += double(b.getSample(ch, i)) * b.getSample(ch, i);
	return std::sqrt(s / std::max(1, n));
}

bool finiteAndBounded(const juce::AudioBuffer<float> &b, float limit)
{
	for (int ch = 0; ch < b.getNumChannels(); ++ch)
		for (int i = 0; i < b.getNumSamples(); ++i) {
			const float v = b.getSample(ch, i);
			if (!std::isfinite(v) || std::abs(v) > limit)
				return false;
		}
	return true;
}

std::function<float(int)> tone(double hz, double amp, double rate)
{
	return [=](int i) { return float(amp * std::sin(2 * juce::MathConstants<double>::pi * hz * i / rate)); };
}

void save(const juce::File &dir, const char *name, const juce::AudioBuffer<float> &b, double rate)
{
	if (dir == juce::File())
		return;
	auto f = dir.getChildFile(name);
	f.deleteFile();
	juce::WavAudioFormat wav;
	std::unique_ptr<juce::OutputStream> s(f.createOutputStream());
	if (auto w = std::unique_ptr<juce::AudioFormatWriter>(wav.createWriterFor(s.get(), rate, uint32_t(b.getNumChannels()), 24, {}, 0))) {
		s.release();
		w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
	}
}
} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	if (argc > 1 && argv[1][0] == '-') { // not a folder's name
		std::fprintf(stderr, "unknown option %s\n", argv[1]);
		return 2;
	}
	const juce::File outDir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]) : juce::File();
	if (outDir != juce::File())
		outDir.createDirectory();
	constexpr double kRate = 48000;

	std::printf("Silence and sleep\n");
	{
		// silence in: it falls asleep, and the hiss and hum play on at the circuit's own level
		La2aProcessor p, q;
		p.prepareToPlay(kRate, 512);
		q.prepareToPlay(kRate, 512);
		q.setIdleSleep(false);
		const auto a = run(p, 3.0, kRate, 512, [](int) { return 0.0f; });
		const auto b = run(q, 3.0, kRate, 512, [](int) { return 0.0f; });
		check(p.asleep(0), "silence in: it sleeps");
		const double hissSleep = rms(a, int(2 * kRate), int(kRate)), hissRun = rms(b, int(2 * kRate), int(kRate));
		check(hissRun > 0 && std::abs(20 * std::log10(hissSleep / hissRun)) < 1.0,
		      "asleep, its hiss and hum at the circuit's level (" + juce::String(20 * std::log10(hissSleep + 1e-30), 1) + " against " +
		          juce::String(20 * std::log10(hissRun + 1e-30), 1) + " dBFS)");
		// a tone, a gap, the tone again: the same with sleep as without, but for the hiss
		auto signal = [](int i) {
			const double t = i / kRate;
			return float(t < 1 || t > 2.5 ? 0.1 * std::sin(2 * juce::MathConstants<double>::pi * 220 * t) : 0.0);
		};
		La2aProcessor r, w;
		r.prepareToPlay(kRate, 512);
		w.prepareToPlay(kRate, 512);
		w.setIdleSleep(false);
		const auto withSleep = run(r, 4.0, kRate, 512, signal);
		const auto without = run(w, 4.0, kRate, 512, signal);
		double d = 0, sig = 0;
		for (int i = int(2.6 * kRate); i < withSleep.getNumSamples(); ++i) {
			const double e = withSleep.getSample(0, i) - without.getSample(0, i);
			d += e * e;
			sig += double(without.getSample(0, i)) * without.getSample(0, i);
		}
		check(d < sig * 1e-5, "it wakes as if it had run through (the difference is the hiss's own, " +
		                          juce::String(10 * std::log10(d / sig + 1e-30), 1) + " dB against the tone)");
	}

	std::printf("POWER\n");
	{
		La2aProcessor p;
		p.prepareToPlay(kRate, 256);
		setParam(p, "power", 0);
		const auto a = run(p, 0.3, kRate, 256, tone(440, 0.2, kRate));
		check(a.getMagnitude(0, a.getNumSamples()) == 0.0f, "off: nothing comes through");
		setParam(p, "power", 1);
		const auto b = run(p, 0.3, kRate, 256, tone(440, 0.2, kRate));
		check(rms(b, b.getNumSamples() / 2, b.getNumSamples() / 2) > 0.01, "on again: it plays");
	}

	std::printf("POWER from cold\n");
	{
		// a minute off, then on: silent while the cathodes warm, then up to the warm level
		auto sine = [](int i) { return float(0.1 * std::sin(2 * juce::MathConstants<double>::pi * 1000 * i / kRate)); };
		La2aProcessor warm, p;
		warm.prepareToPlay(kRate, 512);
		p.prepareToPlay(kRate, 512);
		const auto ref = run(warm, 2.0, kRate, 512, sine, 1);
		const double warmDb = 20 * std::log10(rms(ref, int(kRate), int(kRate)));
		setParam(p, "power", 0);
		run(p, 60.0, kRate, 512, sine, 1);
		setParam(p, "power", 1);
		const auto b = run(p, 40.0, kRate, 512, sine, 1);
		auto levelAt = [&](double t) { return 20 * std::log10(rms(b, int(t * kRate), int(0.25 * kRate)) + 1e-12) - warmDb; };
		double firstSound = -1, within = -1;
		for (double t = 0; t < 39.75; t += 0.25) {
			const double d = levelAt(t);
			if (firstSound < 0 && d > -20)
				firstSound = t;
			if (d > -0.5 && d < 0.5) {
				if (within < 0)
					within = t;
			} else
				within = -1;
		}
		check(finiteAndBounded(b, 4.0f), "warming up: finite and bounded");
		check(levelAt(0) < -40 && levelAt(2) < -40, "the first seconds silent (" + juce::String(levelAt(0), 1) + ", " + juce::String(levelAt(2), 1) + " dB)");
		check(firstSound > 4 && firstSound < 15, "it comes up within 20 dB at " + juce::String(firstSound, 2) + " s");
		check(within > 0 && within < 35, "and stays within 0.5 dB of warm from " + juce::String(within, 2) + " s");
		std::printf("    level against warm, dB:");
		for (double t : {0.0, 2.0, 4.0, 6.0, 8.0, 10.0, 12.0, 15.0, 20.0, 25.0, 30.0, 35.0, 39.0})
			std::printf(" %.0fs %.1f", t, levelAt(t));
		std::printf("\n");
	}

	std::printf("STEREO PARALLEL\n");
	{
		// left: loud bursts; right: a quiet steady tone. Joined, the right side is reduced with the left.
		auto run2 = [&](bool link, bool toggle) {
			La2aProcessor p;
			p.prepareToPlay(kRate, 512);
			setParam(p, "peak", 70);
			setParam(p, "link", link ? 1.0f : 0.0f);
			const int total = int(6 * kRate);
			juce::AudioBuffer<float> out(2, total), buf(2, 512);
			juce::MidiBuffer midi;
			for (int pos = 0; pos < total; pos += 512) {
				if (toggle && pos >= int(3 * kRate) && pos < int(3 * kRate) + 512)
					setParam(p, "link", link ? 0.0f : 1.0f);
				const int n = std::min(512, total - pos);
				buf.setSize(2, n, false, false, true);
				for (int i = 0; i < n; ++i) {
					const double t = (pos + i) / kRate;
					buf.setSample(0, i, float((std::fmod(t, 2.0) < 1.0 ? 0.5 : 0.02) * std::sin(2 * juce::MathConstants<double>::pi * 300 * t)));
					buf.setSample(1, i, float(0.05 * std::sin(2 * juce::MathConstants<double>::pi * 1000 * t)));
				}
				p.processBlock(buf, midi);
				for (int ch = 0; ch < 2; ++ch)
					out.copyFrom(ch, pos, buf, ch, 0, n);
			}
			return out;
		};
		auto dip = [](const juce::AudioBuffer<float> &b) {
			// the right side's level in the left's burst (4.7-4.9 s) against after it (5.7-5.9 s)
			return 20 * std::log10(rms(b, int(4.7 * kRate), int(0.2 * kRate), 1) / rms(b, int(5.7 * kRate), int(0.2 * kRate), 1));
		};
		const auto apart = run2(false, false), joined = run2(true, false), switched = run2(false, true);
		check(dip(apart) > -1.0, "apart: the right side isn't reduced by the left (" + juce::String(dip(apart), 1) + " dB)");
		check(dip(joined) < -3.0, "joined: it is (" + juce::String(dip(joined), 1) + " dB)");
		check(finiteAndBounded(switched, 4.0f) && dip(switched) < -3.0, "joined while playing: finite, and joined after (" + juce::String(dip(switched), 1) + " dB)");
	}

	std::printf("LIMIT / COMPRESS\n");
	{
		// a loud tone at PEAK REDUCTION 70: COMPRESS (R7 shorted) reduces it less
		auto levelIn = [&](bool compress) {
			La2aProcessor p;
			p.prepareToPlay(kRate, 512);
			setParam(p, "peak", 70);
			setParam(p, "mode", compress ? 1.0f : 0.0f);
			const auto b = run(p, 3.0, kRate, 512, tone(1000, 0.9, kRate), 1);
			return 20 * std::log10(rms(b, int(2 * kRate), int(kRate)));
		};
		const double lim = levelIn(false), comp = levelIn(true);
		check(comp > lim + 0.5, "COMPRESS reduces less than LIMIT (" + juce::String(comp - lim, 1) + " dB louder)");
	}

	std::printf("Knobs and meter\n");
	{
		auto levelAt = [&](float gain, float peak, int meter, float *needle) {
			La2aProcessor p;
			setParam(p, "gain", gain);
			setParam(p, "peak", peak);
			setParam(p, "meter", float(meter));
			p.prepareToPlay(kRate, 512);
			const auto b = run(p, 2.0, kRate, 512, tone(1000, 0.05, kRate));
			if (needle)
				*needle = p.needle();
			return 20 * std::log10(rms(b, int(1.5 * kRate), int(0.5 * kRate)) + 1e-12);
		};
		float n0 = 0, n1 = 0, nOut = 0;
		const double quiet = levelAt(20, 0, 1, &n0), loud = levelAt(40, 0, 1, nullptr);
		check(loud > quiet + 5, "GAIN up: louder (" + juce::String(quiet, 1) + " -> " + juce::String(loud, 1) + " dBFS)");
		const double free = levelAt(50, 0, 1, nullptr), reduced = levelAt(50, 100, 1, &n1);
		check(reduced < free - 3, "PEAK REDUCTION up: quieter (" + juce::String(free, 1) + " -> " + juce::String(reduced, 1) + " dBFS)");
		check(std::abs(n0 - 1.0f) < 0.05f, "GAIN REDUCTION with none: the needle at 0 VU (" + juce::String(n0, 2) + ")");
		check(n1 < n0 - 0.1f, "with reduction: the needle down (" + juce::String(n1, 2) + ")");
		levelAt(50, 0, 0, &nOut);
		check(nOut > 0.01f, "OUTPUT +10: the needle shows the level (" + juce::String(nOut, 2) + ")");
		// at rest (default knobs, silence, hiss running) the needle holds still to the editor, which
		// repaints only for a move of HardwareView::kNeedleStepPx at the tip
		for (int meter : {1, 0}) {
			La2aProcessor q;
			setParam(q, "meter", float(meter));
			q.prepareToPlay(kRate, 512);
			int moves = 0;
			float shown = -1;
			const int from = int(3.0 * kRate / 512);
			run(q, 5.0, kRate, 512, [](int) { return 0.0f; }, 2, [&](int b) {
				const float px = la2a::HardwareView::needleTipPx(q.needle());
				if (b == from)
					shown = px;
				else if (b > from && std::abs(px - shown) >= la2a::HardwareView::kNeedleStepPx)
					++moves, shown = px;
			});
			check(moves == 0, juce::String(meter == 1 ? "GAIN REDUCTION" : "OUTPUT +10") +
			                      ", at rest: the needle still after 3 s (" + juce::String(moves) + " visible moves in 2 s)");
		}
		// the front knobs read to two places of their printed 0-100, and set to them
		La2aProcessor r;
		setParam(r, "gain", 37.25f);
		auto *gain = r.params().getParameter("gain");
		const auto text = gain->getCurrentValueAsText();
		check(text == "37.25" && gain->getValueForText("41.37") == gain->convertTo0to1(41.37f),
		      "GAIN reads to two places (" + text + ")");
		// the level standard: unity at the default knobs, a -18 dBFS input
		{
			La2aProcessor u;
			u.prepareToPlay(kRate, 512);
			const auto b = run(u, 4.0, kRate, 512, tone(1000, std::pow(10.0, -18.0 / 20), kRate));
			const double out = 20 * std::log10(std::sqrt(2.0) * rms(b, int(3 * kRate), int(kRate)) + 1e-12);
			check(std::abs(out + 18) < 0.1, "default knobs: -18 dBFS in, " + juce::String(out, 2) + " dBFS out");
		}
		// INPUT: a gain in front of the unit, the output not made up for it (the RAT's); hit harder, the
		// same tone is reduced more
		{
			auto outAt = [&](float input, float peak) {
				La2aProcessor u;
				setParam(u, "input", input);
				setParam(u, "peak", peak);
				u.prepareToPlay(kRate, 512);
				const auto b = run(u, 4.0, kRate, 512, tone(1000, std::pow(10.0, -40.0 / 20), kRate));
				return 20 * std::log10(std::sqrt(2.0) * rms(b, int(3 * kRate), int(kRate)) + 1e-12);
			};
			const double up = outAt(12, 0) - outAt(0, 0);
			check(std::abs(up - 12) < 0.1, "INPUT +12 dB, PEAK REDUCTION 0: 12 dB louder out (" + juce::String(up, 2) + " dB)");
			const double upReduced = outAt(12, 60) - outAt(0, 60);
			check(upReduced < 11, "INPUT +12 dB, PEAK REDUCTION 60: reduced at least 1 dB more, " + juce::String(upReduced, 1) + " dB louder out");
		}
		// every number's text typed back sets what it shows (a host's text field)
		bool roundTrip = true;
		juce::String worst;
		for (auto *q : r.getParameters())
			if (auto *f = dynamic_cast<juce::AudioParameterFloat *>(q))
				for (float v : {0.0f, 0.13f, 0.5f, 0.87f, 1.0f}) {
					const float shown = f->convertTo0to1(f->convertFrom0to1(v));
					const auto t = q->getText(shown, 32);
					if (std::abs(q->getValueForText(t) - shown) > 2e-3f) {
						roundTrip = false;
						worst = f->getName(64) + " \"" + t + "\"";
					}
				}
		check(roundTrip, "every readout typed back sets the knob to it" + (worst.isEmpty() ? juce::String() : " (not " + worst + ")"));
	}

	std::printf("NaN and infinity in\n");
	{
		// 0.3 s of NaN, +inf and -inf mid-tone, against the same stretch silent: taken as silence, so
		// the output after it (the cell's state and the hiss included) is the same
		const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
		auto through = [&](bool bad) {
			La2aProcessor p;
			setParam(p, "peak", 60);
			p.prepareToPlay(kRate, 512);
			const auto t = tone(1000, 0.126, kRate);
			return run(p, 2.0, kRate, 512, [&](int i) {
				const int at = i - int(0.5 * kRate);
				if (at < 0 || at >= int(0.3 * kRate))
					return t(i);
				if (!bad)
					return 0.0f;
				return at < int(0.1 * kRate) ? nan : at < int(0.2 * kRate) ? inf : -inf;
			});
		};
		const auto bad = through(true), quiet = through(false);
		check(finiteAndBounded(bad, 4.0f), "the output finite and bounded throughout");
		int differ = 0; // counted as "not equal", so a NaN counts
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < bad.getNumSamples(); ++i)
				differ += !(bad.getSample(ch, i) == quiet.getSample(ch, i));
		check(differ == 0, "taken as silence: the output the same as with the stretch silent (" + juce::String(differ) + " samples differ)");
	}

	std::printf("No allocation in the audio thread\n");
	{
		// Every control moved, the sides parting after the same signal, TB2-6 joined and parted, POWER off
		// and on, falling asleep and waking: processBlock allocates nothing for any of them
		La2aProcessor p;
		p.prepareToPlay(kRate, 256);
		juce::AudioBuffer<float> buf(2, 256);
		juce::MidiBuffer midi;
		int pos = 0;
		auto blocks = [&](int count, bool split, bool silent) {
			long a = 0;
			for (int b = 0; b < count; ++b, pos += 256) {
				for (int i = 0; i < 256; ++i) {
					const float v = silent ? 0.0f : float(0.2 * std::sin(2 * juce::MathConstants<double>::pi * 220 * (pos + i) / kRate));
					buf.setSample(0, i, v);
					buf.setSample(1, i, split ? 0.5f * v : v);
				}
				g_allocs = 0;
				g_counting = true;
				p.processBlock(buf, midi);
				g_counting = false;
				a += g_allocs.load();
			}
			return a;
		};
		blocks(int(2 * kRate / 256), false, false);
		struct Step {
			const char *what;
			std::function<void()> act;
			bool split, silent;
			int count;
		};
		const std::vector<Step> steps{
			{"GAIN", [&] { setParam(p, "gain", 60); }, false, false, 8},
			{"PEAK REDUCTION", [&] { setParam(p, "peak", 70); }, false, false, 8},
			{"R37", [&] { setParam(p, "r37", 500); }, false, false, 8},
			{"R3", [&] { setParam(p, "stereo", 40); }, false, false, 8},
			{"INPUT", [&] { setParam(p, "input", 6); }, false, false, 8},
			{"COMPRESS", [&] { setParam(p, "mode", 1); }, false, false, 8},
			{"LIMIT", [&] { setParam(p, "mode", 0); }, false, false, 8},
			{"the sides parting", [] {}, true, false, 8},
			{"TB2-6 joined", [&] { setParam(p, "link", 1); }, true, false, 8},
			{"TB2-6 parted", [&] { setParam(p, "link", 0); }, true, false, 8},
			{"POWER off", [&] { setParam(p, "power", 0); }, true, false, 8},
			{"POWER on", [&] { setParam(p, "power", 1); }, true, false, int(20 * kRate / 256)},
			{"falling asleep", [] {}, true, true, int(3 * kRate / 256)},
			{"waking", [] {}, true, false, 8},
		};
		juce::String where;
		long total = 0;
		for (const auto &st : steps) {
			st.act();
			const long a = blocks(st.count, st.split, st.silent);
			total += a;
			if (a > 0)
				where << (where.isEmpty() ? "" : ", ") << st.what << " " << juce::String(a);
		}
		check(total == 0, "none" + (where.isEmpty() ? juce::String() : " (" + where + ")"));
	}

	std::printf("Stress: random settings every block\n");
	{
		La2aProcessor p;
		p.prepareToPlay(kRate, 256);
		juce::Random rnd(42);
		const auto out = run(
			p, 6.0, kRate, 256,
			[](int i) {
				const double t = i / kRate;
				return float(0.8 * std::sin(2 * juce::MathConstants<double>::pi * 55 * t) * (std::fmod(t, 0.5) < 0.2 ? 1 : 0.05) + 0.1 * std::sin(2 * juce::MathConstants<double>::pi * 3000 * t));
			},
			2, [&](int b) {
				if (b % 7 == 0) {
					setParam(p, "gain", rnd.nextFloat() * 100);
					setParam(p, "peak", rnd.nextFloat() * 100);
					setParam(p, "r37", rnd.nextFloat() * 1000);
					setParam(p, "stereo", rnd.nextFloat() * 100);
				}
			});
		check(finiteAndBounded(out, 16.0f), "finite and bounded");
		const auto s = p.unit(0).stats();
		check(s.failures == 0, "every sample converged (" + juce::String(s.failures) + " not, " + juce::String(s.substepped) + " substepped)");
		save(outDir, "stress.wav", out, kRate);
	}

	std::printf("Rates, blocks, mono\n");
	for (double rate : {44100.0, 48000.0, 88200.0, 96000.0})
		for (int block : {1, 64, 1024}) {
			La2aProcessor p;
			p.prepareToPlay(rate, block);
			const auto out = run(p, 0.5, rate, block, tone(220, 0.1, rate));
			check(finiteAndBounded(out, 4.0f) && rms(out, out.getNumSamples() / 2, out.getNumSamples() / 2) > 1e-3,
			      juce::String(rate, 0) + " Hz, blocks of " + juce::String(block));
		}
	{
		La2aProcessor p;
		juce::AudioProcessor::BusesLayout mono;
		mono.inputBuses.add(juce::AudioChannelSet::mono());
		mono.outputBuses.add(juce::AudioChannelSet::mono());
		check(p.checkBusesLayoutSupported(mono), "mono in, mono out");
		p.setBusesLayout(mono);
		p.prepareToPlay(kRate, 512);
		const auto out = run(p, 0.5, kRate, 512, tone(220, 0.1, kRate), 1);
		check(rms(out, out.getNumSamples() / 2, out.getNumSamples() / 2) > 1e-3, "and it plays");
	}

	std::printf("Long run\n");
	{
		La2aProcessor p;
		setParam(p, "peak", 80);
		p.prepareToPlay(kRate, 512);
		const auto out = run(p, 30.0, kRate, 512, [](int i) {
			const double t = i / kRate;
			return float(0.3 * std::sin(2 * juce::MathConstants<double>::pi * (100 + 50 * std::sin(t)) * t));
		});
		check(finiteAndBounded(out, 4.0f), "30 s under reduction: finite and bounded");
	}

	std::printf("State\n");
	{
		La2aProcessor a;
		setParam(a, "gain", 63);
		setParam(a, "peak", 71);
		setParam(a, "meter", 2);
		setParam(a, "r37", 300);
		setParam(a, "input", 6.5f);
		juce::MemoryBlock saved;
		a.getStateInformation(saved);
		La2aProcessor b;
		b.setStateInformation(saved.getData(), int(saved.getSize()));
		bool same = true;
		for (const char *id : {"gain", "peak", "meter", "r37", "stereo", "input", "power"})
			same = same && a.params().getParameter(id)->getValue() == b.params().getParameter(id)->getValue();
		check(same, "every parameter round-trips");
		check(b.modelVersion() == La2aProcessor::kModelVersion, "with the model version");
		a.prepareToPlay(kRate, 512);
		b.prepareToPlay(kRate, 512);
		const auto ya = run(a, 1.0, kRate, 512, tone(330, 0.2, kRate));
		const auto yb = run(b, 1.0, kRate, 512, tone(330, 0.2, kRate));
		double worst = 0;
		for (int i = 0; i < ya.getNumSamples(); ++i)
			worst = std::max(worst, double(std::abs(ya.getSample(0, i) - yb.getSample(0, i))));
		check(worst == 0, "and sounds the same");
	}

	if (outDir != juce::File()) {
		La2aProcessor p;
		p.prepareToPlay(kRate, 512);
		la2a::HardwareView view(p);
		view.setBounds(0, 0, la2a::HardwareView::kWidth, la2a::HardwareView::kHeight);
		const auto img = view.createComponentSnapshot(view.getLocalBounds(), true, 2.0f);
		auto f = outDir.getChildFile("view.png");
		f.deleteFile();
		juce::FileOutputStream s(f);
		juce::PNGImageFormat().writeImageToStream(img, s);
		// and the key list (?)
		view.keyPressed(juce::KeyPress('/', juce::ModifierKeys::shiftModifier, '?'));
		const auto help = view.createComponentSnapshot(view.getLocalBounds(), true, 2.0f);
		auto h = outDir.getChildFile("view-help.png");
		h.deleteFile();
		juce::FileOutputStream hs(h);
		juce::PNGImageFormat().writeImageToStream(help, hs);
		view.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
		// REAR: as shipped, then with the rear's four settings away from it
		auto shot = [&](const char *name) {
			const auto img = view.createComponentSnapshot(view.getLocalBounds(), true, 2.0f);
			auto r = outDir.getChildFile(name);
			r.deleteFile();
			juce::FileOutputStream rs(r);
			juce::PNGImageFormat().writeImageToStream(img, rs);
		};
		view.showRear(true);
		shot("view-rear.png");
		setParam(p, "link", 1.0f);
		setParam(p, "mode", 1.0f);
		setParam(p, "r37", 500.0f);
		setParam(p, "stereo", 30.0f);
		shot("view-rear-set.png");
	}

	std::printf(g_failures == 0 ? "\nAll checks passed.\n" : "\n%d checks failed.\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
