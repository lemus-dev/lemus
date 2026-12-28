// Headless plugin test: runs Bbe362Processor without a host. Checks silence and sleep (the hiss
// asleep at its level, waking the same as if it had run through), POWER (off, on, from cold through
// pin 16's bypass), FUNCTION, the knobs, INPUT, the level standard, CLIP, the readouts, random-settings
// stress, every sample rate and block size, mono, a long run and the state round trip. With an
// output directory it also writes a WAV of the stress run and PNGs of the view.
//   bbe362plugintest [OUT_DIR]
#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>

namespace {
int g_failures = 0;
constexpr double kPi = 3.14159265358979323846;

void check(bool ok, const juce::String &what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.toRawUTF8());
	if (!ok)
		++g_failures;
}

void setParam(Bbe362Processor &p, const char *id, float plain)
{
	auto *par = p.params().getParameter(id);
	par->setValueNotifyingHost(par->convertTo0to1(plain));
}

juce::AudioBuffer<float> run(Bbe362Processor &p, double seconds, double rate, int block, std::function<float(int)> gen, int channels = 2,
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
	int k = 0;
	for (int i = from; i < from + n && i < b.getNumSamples(); ++i, ++k)
		s += double(b.getSample(ch, i)) * b.getSample(ch, i);
	return std::sqrt(s / std::max(1, k));
}

double db(double x) { return 20 * std::log10(x + 1e-30); }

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
	return [=](int i) { return float(amp * std::sin(2 * kPi * hz * i / rate)); };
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

void snapshot(const juce::File &dir, const char *name, bbe362::HardwareView &view)
{
	if (dir == juce::File())
		return;
	view.timerCallbackForTests();
	const auto img = view.createComponentSnapshot(view.getLocalBounds(), true, 2.0f);
	auto f = dir.getChildFile(name);
	f.deleteFile();
	juce::FileOutputStream s(f);
	juce::PNGImageFormat().writeImageToStream(img, s);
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
	constexpr double kNominal = 0.125892541; // -18 dBFS: the 362's -10 dBu at INPUT 0 dB

	std::printf("Silence and sleep\n");
	{
		Bbe362Processor p, q;
		p.prepareToPlay(kRate, 512);
		q.prepareToPlay(kRate, 512);
		q.setIdleSleep(false);
		const auto a = run(p, 4.0, kRate, 512, [](int) { return 0.0f; });
		const auto b = run(q, 4.0, kRate, 512, [](int) { return 0.0f; });
		check(p.asleep(), "silence in: it sleeps");
		const double hissSleep = rms(a, int(3 * kRate), int(kRate)), hissRun = rms(b, int(3 * kRate), int(kRate));
		check(hissRun > 0 && std::abs(db(hissSleep / hissRun)) < 0.5,
		      "asleep, its hiss at the circuit's level (" + juce::String(db(hissSleep), 1) + " against " + juce::String(db(hissRun), 1) + " dBFS)");
		// a tone, a gap, the tone again: the same with sleep as without, but for the hiss
		auto signal = [](int i) {
			const double t = i / kRate;
			return float(t < 1 || t > 4.5 ? 0.1 * std::sin(2 * kPi * 220 * t) : 0.0);
		};
		Bbe362Processor r, w;
		r.prepareToPlay(kRate, 512);
		w.prepareToPlay(kRate, 512);
		w.setIdleSleep(false);
		bool slept = false;
		const auto withSleep = run(r, 6.0, kRate, 512, signal, 2, [&](int) { slept = slept || r.asleep(); });
		const auto without = run(w, 6.0, kRate, 512, signal);
		double d = 0, sig = 0;
		for (int i = int(4.6 * kRate); i < withSleep.getNumSamples(); ++i) {
			const double e = withSleep.getSample(0, i) - without.getSample(0, i);
			d += e * e;
			sig += double(without.getSample(0, i)) * without.getSample(0, i);
		}
		check(slept, "it slept in the gap");
		check(d < sig * 1e-5, "it wakes as if it had run through (the difference is the hiss's own, " + juce::String(10 * std::log10(d / sig + 1e-30), 1) +
		                          " dB against the tone)");
	}

	std::printf("POWER\n");
	{
		Bbe362Processor p;
		p.prepareToPlay(kRate, 256);
		setParam(p, "power", 0);
		const auto a = run(p, 0.5, kRate, 256, tone(440, 0.2, kRate));
		check(a.getMagnitude(0, int(0.3 * kRate), int(0.2 * kRate)) == 0.0f, "off: after the rails fall, nothing comes through");
		check(rms(a, 0, int(0.1 * kRate)) > 0.01, "the reservoirs hold the first 0.15 s");
		check(!p.lampsLit(), "and the lamps are out");
		setParam(p, "power", 1);
		const auto b = run(p, 1.0, kRate, 256, tone(440, 0.2, kRate));
		check(rms(b, b.getNumSamples() / 2, b.getNumSamples() / 2) > 0.01 && p.lampsLit(), "on again: it plays, the lamps lit");
	}

	std::printf("POWER from cold: pin 16 holds bypass until C8 charges down\n");
	{
		// 5 kHz with PROCESS at MAX: the BBE path lifts it about 8 dB over bypass
		auto sine = tone(5000, kNominal, kRate);
		Bbe362Processor warm, p, byp;
		setParam(warm, "process", 9);
		setParam(p, "process", 9);
		setParam(byp, "function", 0);
		warm.prepareToPlay(kRate, 512);
		byp.prepareToPlay(kRate, 512);
		p.prepareToPlay(kRate, 512);
		const double warmDb = db(rms(run(warm, 2.0, kRate, 512, sine), int(kRate), int(kRate)));
		const double bypDb = db(rms(run(byp, 2.0, kRate, 512, sine), int(kRate), int(kRate)));
		setParam(p, "power", 0);
		run(p, 2.0, kRate, 512, sine);
		setParam(p, "power", 1);
		const auto b = run(p, 2.0, kRate, 512, sine);
		const double early = db(rms(b, int(0.08 * kRate), int(0.1 * kRate))), late = db(rms(b, int(1.0 * kRate), int(0.5 * kRate)));
		check(std::abs(early - bypDb) < 1.0, "the first 0.2 s bypassed (" + juce::String(early - bypDb, 2) + " dB against bypass)");
		check(std::abs(late - warmDb) < 0.2, "then the BBE path (" + juce::String(late - warmDb, 2) + " dB against warm; bypass " +
		                                         juce::String(bypDb - warmDb, 1) + " dB)");
	}

	std::printf("FUNCTION\n");
	{
		auto levelOf = [&](bool in, double hz, float lo, float pr) {
			Bbe362Processor p;
			setParam(p, "function", in ? 1.0f : 0.0f);
			setParam(p, "lo", lo);
			setParam(p, "process", pr);
			p.prepareToPlay(kRate, 512);
			return db(rms(run(p, 2.0, kRate, 512, tone(hz, kNominal, kRate)), int(kRate), int(kRate))) - db(kNominal / std::sqrt(2.0));
		};
		const double out500 = levelOf(false, 500, 9, 9);
		check(std::abs(out500) < 0.5, "OUT: about unity at 500 Hz (" + juce::String(out500, 2) + " dB; the service check's -0.5)");
		const double out5k = levelOf(false, 5000, 9, 9), in5k = levelOf(true, 5000, 9, 9);
		check(in5k > out5k + 6, "IN, PROCESS MAX: 5 kHz lifted (" + juce::String(in5k - out5k, 1) + " dB over OUT)");
		// pressing it while a tone plays: the switch rides C8, about 19 ms to bypass, 0.47 s back
		Bbe362Processor p;
		setParam(p, "process", 9);
		p.prepareToPlay(kRate, 64);
		const auto b = run(p, 2.0, kRate, 64, tone(5000, kNominal, kRate), 2, [&](int blk) {
			if (blk == int(0.5 * kRate / 64))
				setParam(p, "function", 0);
			if (blk == int(1.0 * kRate / 64))
				setParam(p, "function", 1);
		});
		check(finiteAndBounded(b, 2.0f), "pressed while playing: finite and bounded");
		const double at = db(rms(b, int(0.56 * kRate), int(0.02 * kRate))), back = db(rms(b, int(1.7 * kRate), int(0.2 * kRate)));
		check(std::abs(at - (out5k + db(kNominal / std::sqrt(2.0)))) < 1.0 && std::abs(back - (in5k + db(kNominal / std::sqrt(2.0)))) < 0.5,
		      "OUT within 60 ms, IN again by 0.7 s");
	}

	std::printf("Knobs and INPUT\n");
	{
		auto levelAt = [&](float lo, float pr, double hz, double amp = kNominal, float input = 0) {
			Bbe362Processor p;
			setParam(p, "lo", lo);
			setParam(p, "process", pr);
			setParam(p, "input", input);
			p.prepareToPlay(kRate, 512);
			return db(rms(run(p, 2.0, kRate, 512, tone(hz, amp, kRate)), int(kRate), int(kRate))) - db(amp / std::sqrt(2.0));
		};
		const double lo50min = levelAt(1, 1, 50), lo50max = levelAt(9, 1, 50);
		check(lo50max > lo50min + 6, "LO CONTOUR MIN to MAX: 50 Hz up " + juce::String(lo50max - lo50min, 1) + " dB (the service check's 8.5)");
		const double p5min = levelAt(1, 1, 5000), p5max = levelAt(1, 9, 5000);
		check(p5max > p5min + 6, "PROCESS MIN to MAX: 5 kHz up " + juce::String(p5max - p5min, 1) + " dB (the service check's 8.5)");
		const double noon1k = levelAt(5, 5, 1000);
		check(std::abs(noon1k) < 1.5, "at noon, the nominal -18 dBFS at 1 kHz comes out at " + juce::String(noon1k, 2) + " dB (the unit's own gain)");
		// INPUT: a gain in front of the unit, the output not made up for it (the RAT's)
		const double up12 = levelAt(5, 5, 1000, kNominal, 12) - noon1k;
		check(std::abs(up12 - 12) < 0.1, "INPUT +12 dB: the same tone 12 dB louder out (" + juce::String(up12, 2) + " dB)");
	}

	std::printf("CLIP\n");
	{
		auto ledAt = [&](double amp) {
			Bbe362Processor p;
			setParam(p, "input", 8);
			p.prepareToPlay(kRate, 512);
			run(p, 0.5, kRate, 512, tone(1000, amp, kRate));
			return p.clipLed(0);
		};
		// INPUT +8 dB: 0 dBFS is +16 dBu at the input jack, the nominal -10 dBu -26 dBFS; CLIP comes on from about +13 dBu in at noon
		const float quiet = ledAt(0.05), hot = ledAt(1.0);
		check(quiet < 0.01f, "at the nominal level: dark (" + juce::String(quiet, 3) + ")");
		check(hot > 0.5f, "at +16 dBu in: lit (" + juce::String(hot, 3) + ")");
	}

	std::printf("Readouts\n");
	{
		Bbe362Processor r;
		setParam(r, "lo", 3.25f);
		auto *lo = r.params().getParameter("lo");
		check(lo->getCurrentValueAsText() == "3.25" && std::abs(lo->getValueForText("7.41") - lo->convertTo0to1(7.41f)) < 1e-6f,
		      "LO CONTOUR reads in its dots to two places (" + lo->getCurrentValueAsText() + ")");
		check(r.params().getParameter("function")->getCurrentValueAsText() == "In", "FUNCTION reads In or Out");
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
		// 0.3 s of NaN, +inf and -inf mid-tone, against the same stretch silent: taken as silence, and
		// the tone comes back through the converters as it would after silence
		const auto tone1k = tone(1000, kNominal, kRate);
		auto through = [&](float bad) {
			Bbe362Processor p;
			p.prepareToPlay(kRate, 512);
			const float inf = std::numeric_limits<float>::infinity();
			return run(p, 2.0, kRate, 512, [&](int i) {
				const int at = i - int(0.5 * kRate);
				if (at < 0 || at >= int(0.3 * kRate))
					return tone1k(i);
				if (std::isnan(bad))
					return at < int(0.1 * kRate) ? bad : at < int(0.2 * kRate) ? inf : -inf;
				return 0.0f;
			});
		};
		const auto bad = through(std::numeric_limits<float>::quiet_NaN()), quiet = through(0.0f);
		check(finiteAndBounded(bad, 2.0f), "the output finite and bounded throughout");
		const double after = db(rms(bad, int(1.6 * kRate), int(0.3 * kRate))), ref = db(rms(quiet, int(1.6 * kRate), int(0.3 * kRate)));
		check(std::abs(after - ref) < 0.05, "the tone back as after silence (" + juce::String(after - ref, 3) + " dB)");
	}

	std::printf("Stress: random settings every block\n");
	{
		Bbe362Processor p;
		p.prepareToPlay(kRate, 256);
		juce::Random rnd(42);
		const auto out = run(
			p, 8.0, kRate, 256,
			[](int i) {
				const double t = i / kRate;
				return float(0.8 * std::sin(2 * kPi * 55 * t) * (std::fmod(t, 0.5) < 0.2 ? 1 : 0.05) + 0.2 * std::sin(2 * kPi * 3000 * t));
			},
			2, [&](int b) {
				if (b % 7 == 0) {
					setParam(p, "lo", 1 + rnd.nextFloat() * 8);
					setParam(p, "process", 1 + rnd.nextFloat() * 8);
					setParam(p, "input", -12 + rnd.nextFloat() * 36);
				}
				if (b % 41 == 0)
					setParam(p, "function", rnd.nextBool() ? 1.0f : 0.0f);
				if (b % 211 == 0)
					setParam(p, "power", rnd.nextFloat() < 0.3f ? 0.0f : 1.0f);
			});
		check(finiteAndBounded(out, 16.0f), "finite and bounded");
		save(outDir, "stress.wav", out, kRate);
	}

	std::printf("Rates, blocks, mono\n");
	for (double rate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0})
		for (int block : {1, 64, 1024}) {
			Bbe362Processor p;
			p.prepareToPlay(rate, block);
			const auto out = run(p, 0.5, rate, block, tone(220, 0.1, rate));
			check(finiteAndBounded(out, 4.0f) && rms(out, out.getNumSamples() / 2, out.getNumSamples() / 2) > 1e-3,
			      juce::String(rate, 0) + " Hz, blocks of " + juce::String(block));
		}
	{
		Bbe362Processor p;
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
		Bbe362Processor p;
		setParam(p, "lo", 9);
		setParam(p, "process", 9);
		p.prepareToPlay(kRate, 512);
		const auto out = run(p, 30.0, kRate, 512, [](int i) {
			const double t = i / kRate;
			return float(0.5 * std::sin(2 * kPi * (100 + 50 * std::sin(t)) * t) + 0.1 * std::sin(2 * kPi * 6000 * t));
		});
		check(finiteAndBounded(out, 4.0f), "30 s at full LO CONTOUR and PROCESS: finite and bounded");
	}

	std::printf("State\n");
	{
		Bbe362Processor a;
		setParam(a, "lo", 6.3f);
		setParam(a, "process", 2.71f);
		setParam(a, "function", 0);
		setParam(a, "input", 6.5f);
		juce::MemoryBlock saved;
		a.getStateInformation(saved);
		Bbe362Processor b;
		b.setStateInformation(saved.getData(), int(saved.getSize()));
		bool same = true;
		for (const char *id : {"lo", "process", "function", "power", "input"})
			same = same && a.params().getParameter(id)->getValue() == b.params().getParameter(id)->getValue();
		check(same, "every parameter round-trips");
		check(b.modelVersion() == Bbe362Processor::kModelVersion, "with the model version");
		a.prepareToPlay(kRate, 512);
		b.prepareToPlay(kRate, 512);
		const auto ya = run(a, 1.0, kRate, 512, tone(330, 0.2, kRate));
		const auto yb = run(b, 1.0, kRate, 512, tone(330, 0.2, kRate));
		double worst = 0;
		for (int i = 0; i < ya.getNumSamples(); ++i)
			worst = std::max(worst, double(std::abs(ya.getSample(0, i) - yb.getSample(0, i))));
		check(worst == 0, "and sounds the same");
		// a session saved with POWER off loads off: silent, no boot
		Bbe362Processor c;
		setParam(c, "power", 0);
		c.prepareToPlay(kRate, 512);
		const auto yc = run(c, 0.2, kRate, 512, tone(330, 0.2, kRate));
		check(yc.getMagnitude(0, yc.getNumSamples()) == 0.0f, "loaded with POWER off: silent from the first sample");
	}

	if (outDir != juce::File()) {
		{
			// at rest, every control at its default: the website's picture
			Bbe362Processor rest;
			rest.prepareToPlay(kRate, 512);
			run(rest, 0.3, kRate, 512, [](int) { return 0.0f; });
			bbe362::HardwareView view(rest);
			view.setBounds(0, 0, bbe362::HardwareView::kWidth, bbe362::HardwareView::kHeight);
			snapshot(outDir, "view-rest.png", view);
		}
		Bbe362Processor p;
		setParam(p, "input", 8);
		p.prepareToPlay(kRate, 512);
		run(p, 0.3, kRate, 512, tone(1000, 1.0, kRate)); // CLIP lit
		bbe362::HardwareView view(p);
		view.setBounds(0, 0, bbe362::HardwareView::kWidth, bbe362::HardwareView::kHeight);
		snapshot(outDir, "view.png", view);
		setParam(p, "function", 0);
		setParam(p, "lo", 9);
		setParam(p, "process", 1);
		run(p, 0.5, kRate, 512, [](int) { return 0.0f; });
		snapshot(outDir, "view-out.png", view);
		setParam(p, "power", 0);
		run(p, 0.5, kRate, 512, [](int) { return 0.0f; });
		snapshot(outDir, "view-off.png", view);
		view.hoverForTests({bbe362::HardwareView::kPxPerMm * 145.8f, bbe362::HardwareView::kPxPerMm * 24.0f});
		snapshot(outDir, "view-hover.png", view);
		view.showHelpForTests();
		snapshot(outDir, "view-help.png", view);
	}

	std::printf(g_failures == 0 ? "\nAll checks passed.\n" : "\n%d checks failed.\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
