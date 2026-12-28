// Headless plugin test: runs A3630Processor without a host. Checks silence and sleep (the hiss plays
// on, waking the same as if it had run through), POWER, the knobs' and switches' effects, the lamps,
// STEREO LINK, the rear's IN/OUT LEVEL, random-settings stress, every sample rate and block size,
// mono, a long run, and the state round trip. With an output directory it also writes a WAV of the
// stress run and PNGs of the view (front with a signal, rear, the key list), with the artwork of
// ROM_FOLDER if given (the maker's mark; none without it).
//   a3630plugintest [OUT_DIR [ROM_FOLDER]]
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "host/Roms.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>

namespace {
int g_failures = 0;
constexpr double kRate = 48000;
const double kVu = std::pow(10.0, -18 / 20.0) * std::sqrt(2.0); // a 0 VU (+4 dBu) sine's peak

void check(bool ok, const juce::String &what)
{
	std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.toRawUTF8());
	if (!ok)
		++g_failures;
}

// A knob 0-1, a switch or choice by its index.
void setParam(A3630Processor &p, const juce::String &id, float plain)
{
	auto *par = p.params().getParameter(id);
	par->setValueNotifyingHost(par->convertTo0to1(plain));
}

juce::AudioBuffer<float> run(A3630Processor &p, double seconds, double rate, int block, std::function<float(int, int)> gen, int channels = 2,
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
				buf.setSample(ch, i, gen(pos + i, ch));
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

std::function<float(int, int)> tone(double hz, double amp, double rate)
{
	return [=](int i, int) { return float(amp * std::sin(2 * juce::MathConstants<double>::pi * hz * i / rate)); };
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

void snapshot(juce::Component &view, const juce::File &f)
{
	const auto img = view.createComponentSnapshot(view.getLocalBounds(), true, 2.0f);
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

	std::printf("Defaults\n");
	{
		A3630Processor p;
		p.prepareToPlay(kRate, 512);
		const auto b = run(p, 1.5, kRate, 512, tone(1000, kVu, kRate));
		const double gain = db(rms(b, int(kRate), int(0.5 * kRate))) - db(kVu / std::sqrt(2.0));
		check(std::abs(gain) < 1.5, "at the knobs' start positions 0 VU comes out at 0 VU, give or take the unit's own (" + juce::String(gain, 2) + " dB)");
		check(p.unit().gainReductionDb(0) < 0.05, "and nothing is compressed (" + juce::String(p.unit().gainReductionDb(0), 2) + " dB)");
		check(std::abs(p.getLatencySamples() - p.unit().latency()) < 0.5, "the oversampler's delay reported as latency (" + juce::String(p.getLatencySamples()) + ")");
	}

	std::printf("Silence and sleep\n");
	{
		A3630Processor p, q;
		p.prepareToPlay(kRate, 512);
		q.prepareToPlay(kRate, 512);
		q.setIdleSleep(false);
		const auto a = run(p, 3.0, kRate, 512, [](int, int) { return 0.0f; });
		const auto b = run(q, 3.0, kRate, 512, [](int, int) { return 0.0f; });
		check(p.asleep(), "silence in: it sleeps");
		const double hissSleep = rms(a, int(2 * kRate), int(kRate)), hissRun = rms(b, int(2 * kRate), int(kRate));
		check(hissRun > 0 && std::abs(db(hissSleep / hissRun)) < 1.0,
		      "asleep, its hiss at the circuit's level (" + juce::String(db(hissSleep), 1) + " against " + juce::String(db(hissRun), 1) + " dBFS)");
		auto signal = [](int i, int) {
			const double t = i / kRate;
			return float(t < 1 || t > 2.5 ? 0.3 * std::sin(2 * juce::MathConstants<double>::pi * 220 * t) : 0.0);
		};
		A3630Processor r, w;
		for (auto *x : {&r, &w}) {
			setParam(*x, "a_threshold", 0.3f);
			setParam(*x, "b_threshold", 0.3f);
			x->prepareToPlay(kRate, 512);
		}
		w.setIdleSleep(false);
		const auto withSleep = run(r, 4.0, kRate, 512, signal);
		const auto without = run(w, 4.0, kRate, 512, signal);
		double d = 0, sig = 0;
		for (int i = int(2.6 * kRate); i < withSleep.getNumSamples(); ++i) {
			const double e = withSleep.getSample(0, i) - without.getSample(0, i);
			d += e * e;
			sig += double(without.getSample(0, i)) * without.getSample(0, i);
		}
		check(d < sig * 1e-5, "it wakes as if it had run through (the difference " + juce::String(10 * std::log10(d / sig + 1e-30), 1) + " dB against the tone)");
	}

	std::printf("POWER\n");
	{
		A3630Processor p;
		p.prepareToPlay(kRate, 256);
		setParam(p, "power", 0);
		const auto a = run(p, 2.0, kRate, 256, tone(440, 0.2, kRate));
		const double tail = rms(a, int(1.5 * kRate), int(0.5 * kRate));
		check(tail == 0.0, "off: once the rails are down nothing comes through (" + juce::String(db(tail), 1) + " dBFS)");
		check(finiteAndBounded(a, 2.0f), "and going down, finite and bounded");
		setParam(p, "power", 1);
		const auto b = run(p, 1.0, kRate, 256, tone(440, 0.2, kRate));
		check(finiteAndBounded(b, 2.0f) && rms(b, b.getNumSamples() / 2, b.getNumSamples() / 2) > 0.05, "on again: it plays");
	}

	std::printf("Knobs and switches\n");
	{
		auto levelOf = [&](std::function<void(A3630Processor &)> set, double amp = kVu, int ch = 0) {
			A3630Processor p;
			set(p);
			p.prepareToPlay(kRate, 512);
			const auto b = run(p, 2.0, kRate, 512, tone(1000, amp, kRate));
			return db(rms(b, int(1.5 * kRate), int(0.5 * kRate), ch));
		};
		const double plain = levelOf([](auto &) {});
		const double comp = levelOf([](auto &p) { setParam(p, "a_threshold", 0.2f); });
		check(comp < plain - 6, "THRESHOLD down: 0 VU compressed (" + juce::String(plain - comp, 1) + " dB)");
		const double hard = levelOf([](auto &p) { setParam(p, "a_threshold", 0.2f); setParam(p, "a_ratio", 1.0f); });
		check(hard < comp - 2, "RATIO up: more (" + juce::String(comp - hard, 1) + " dB)");
		// 20 dB under 0 VU, so +20 dB stays under the output stage's clipping
		const double quiet = levelOf([](auto &) {}, kVu * 0.1);
		const double loud = levelOf([](auto &p) { setParam(p, "a_output", 1.0f); }, kVu * 0.1);
		check(loud - quiet > 18 && std::abs(loud - quiet - (a3630::outputDb(1.0) - a3630::outputDb(0.5))) < 0.5,
		      "OUTPUT fully up: the circuit's gain, the printed +20 or more (" + juce::String(loud - quiet, 2) + " dB; the circuit " +
		          juce::String(a3630::outputDb(1.0) - a3630::outputDb(0.5), 2) + ")");
		const double by = levelOf([](auto &p) { setParam(p, "a_threshold", 0.0f); setParam(p, "a_bypass", 1); });
		check(std::abs(by - db(kVu / std::sqrt(2.0))) < 1.0, "BYPASS in: unity whatever the knobs (" + juce::String(by - db(kVu / std::sqrt(2.0)), 2) + " dB)");
		const double gated = levelOf([](auto &p) { setParam(p, "a_gate", 1.0f); }, kVu * 0.01);
		const double open = levelOf([](auto &) {}, kVu * 0.01);
		check(gated < open - 20, "GATE THRESHOLD up: a -40 dB tone gated (" + juce::String(open - gated, 1) + " dB down)");
		// -10dBV at the rear: U2's input gain (1 + R15/R13) and the output pad R42/(R41 + R42) undo each
		// other, so a -10 dBV signal plays as a +4 dBu one does at +4dBu
		const double m10 = std::pow(10.0, -20 * std::log10(1 + 6.2 / 2.2) / 20);
		const double minus10 = levelOf([](auto &p) { setParam(p, "a_level", 1); }, kVu * m10);
		check(std::abs(minus10 - db(m10) - plain) < 0.3,
		      "-10dBV at the rear: a -10 dBV tone through at the gain a +4 dBu one gets at +4dBu (" + juce::String(minus10 - db(m10) - plain, 2) + " dB)");
		const double minus10comp = levelOf([](auto &p) { setParam(p, "a_level", 1); setParam(p, "a_threshold", 0.45f); });
		const double plusComp = levelOf([](auto &p) { setParam(p, "a_threshold", 0.45f); });
		check(minus10comp < plusComp - 3, "and the threshold 11.8 dB lower against the signal (" + juce::String(plusComp - minus10comp, 1) + " dB more reduction)");

		// the lamps: under reduction the GR LEDs light; the I/O display shows the level
		A3630Processor p;
		setParam(p, "a_threshold", 0.2f);
		setParam(p, "a_meter", 1); // INPUT: 0 VU in
		p.prepareToPlay(kRate, 512);
		run(p, 1.0, kRate, 512, tone(1000, kVu, kRate));
		int grLit = 0, ioLit = 0;
		for (int i = 0; i < 12; ++i) {
			grLit += p.lamps(0).gr[size_t(i)].load() > 0.5f;
			ioLit += p.lamps(0).io[size_t(i)].load() > 0.5f;
		}
		check(grLit >= 3, "GAIN REDUCTION LEDs lit under reduction (" + juce::String(grLit) + ")");
		check(ioLit >= 8 && ioLit <= 10, "INPUT display: 0 VU lights the LEDs up to 0 (" + juce::String(ioLit) + " lit)");
		check(p.lamps(0).open.load() > 0.5f && p.lamps(0).close.load() < 0.1f, "the gate's OPEN lit, CLOSE dark");

		// every readout typed back sets the knob to it (a host's text field)
		A3630Processor r;
		bool roundTrip = true;
		juce::String worst;
		for (auto *q : r.getParameters())
			if (auto *f = dynamic_cast<juce::AudioParameterFloat *>(q))
				for (float v : {0.0f, 0.13f, 0.5f, 0.87f, 1.0f}) {
					const auto t = q->getText(v, 32);
					const float back = q->getValueForText(t);
					// a readout to 3 figures: back within its rounding
					if (std::abs(back - v) > 0.01f && !(t == "OFF" && back == 0.0f) && !t.contains("between")) {
						roundTrip = false;
						worst = f->getName(64) + " \"" + t + "\" -> " + juce::String(back, 3);
					}
				}
		check(roundTrip, "every readout typed back sets the knob to it" + (worst.isEmpty() ? juce::String() : " (not " + worst + ")"));
	}

	std::printf("NaN and infinity in\n");
	{
		// 0.3 s of NaN, +inf and -inf mid-tone, against the same stretch silent (the same hiss seed):
		// taken as silence, so the output and the INPUT/OUTPUT LEDs after it are the same
		const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
		auto through = [&](bool bad, int &ioLit) {
			A3630Processor p;
			p.setSeed(7);
			setParam(p, "a_threshold", 0.4f);
			setParam(p, "b_threshold", 0.4f);
			p.prepareToPlay(kRate, 512);
			const auto t = tone(1000, kVu, kRate);
			auto y = run(p, 2.0, kRate, 512, [&](int i, int ch) {
				const int at = i - int(0.5 * kRate);
				if (at < 0 || at >= int(0.3 * kRate))
					return t(i, ch);
				if (!bad)
					return 0.0f;
				return at < int(0.1 * kRate) ? nan : at < int(0.2 * kRate) ? inf : -inf;
			});
			ioLit = 0;
			for (int i = 0; i < 12; ++i)
				ioLit += p.lamps(0).io[size_t(i)].load() > 0.5f;
			return y;
		};
		int ioBad = 0, ioQuiet = 0;
		const auto bad = through(true, ioBad), quiet = through(false, ioQuiet);
		check(finiteAndBounded(bad, 4.0f), "the output finite and bounded throughout");
		float worst = 0;
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < bad.getNumSamples(); ++i)
				worst = std::max(worst, std::abs(bad.getSample(ch, i) - quiet.getSample(ch, i)));
		check(worst == 0, "taken as silence: the output the same as with the stretch silent");
		check(ioBad == ioQuiet && ioBad > 0, "and the INPUT/OUTPUT LEDs after it the same (" + juce::String(ioBad) + " lit)");
	}

	std::printf("No thump at a load\n");
	{
		// A fresh instance starts where a long run settles: with silence in, its first half second is
		// what it puts out 3.5 s on (the output's DC offset and hiss), and a burst after 0.5 s of silence
		// is the same as one after 2.5 s more (the compression's state included).
		{
			A3630Processor q;
			q.prepareToPlay(kRate, 512);
			const auto z = run(q, 4.0, kRate, 512, [](int, int) { return 0.0f; });
			const double first = db(z.getMagnitude(0, 0, int(0.5 * kRate))), later = db(z.getMagnitude(0, int(3.5 * kRate), int(0.5 * kRate)));
			check(std::abs(first - later) < 0.5, juce::String::formatted("silence after a load: peak %.1f dBFS, 3.5 s on %.1f (its DC offset and hiss)", first, later));
		}
		A3630Processor p;
		setParam(p, "a_threshold", 0.4f);
		setParam(p, "b_threshold", 0.4f);
		p.prepareToPlay(kRate, 512);
		const auto t = tone(1000, kVu, kRate);
		auto burst = [&](int i, double from) { return i >= int(from * kRate) && i < int((from + 0.5) * kRate); };
		const auto y = run(p, 4.0, kRate, 512, [&](int i, int ch) { return burst(i, 0.5) || burst(i, 3.0) ? t(i, ch) : 0.0f; });
		bool same = true;
		juce::String at;
		for (double ms : {10.0, 50.0, 500.0}) {
			const int k = int(ms / 1000 * kRate);
			const double a = db(rms(y, int(0.5 * kRate), k)), b = db(rms(y, int(3.0 * kRate), k));
			at << juce::String::formatted(" %.0f ms %.2f/%.2f", ms, a, b);
			same = same && std::abs(a - b) < 0.05;
		}
		check(same, "the first burst as loud as a later one (dB, first and later:" + at + ")");
	}

	std::printf("STEREO LINK\n");
	{
		// left: loud bursts; right: a quiet steady tone. Linked, the right side is reduced with the left.
		auto run2 = [&](bool link) {
			A3630Processor p;
			setParam(p, "a_threshold", 0.3f);
			setParam(p, "b_threshold", 0.3f);
			setParam(p, "link", link ? 1.0f : 0.0f);
			p.prepareToPlay(kRate, 512);
			return run(p, 6.0, kRate, 512, [](int i, int ch) {
				const double t = i / kRate;
				return ch == 0 ? float((std::fmod(t, 2.0) < 1.0 ? 0.8 : 0.02) * std::sin(2 * juce::MathConstants<double>::pi * 300 * t)) : float(0.02 * std::sin(2 * juce::MathConstants<double>::pi * 1000 * t));
			});
		};
		auto dip = [](const juce::AudioBuffer<float> &b) {
			return db(rms(b, int(4.7 * kRate), int(0.2 * kRate), 1) / rms(b, int(5.7 * kRate), int(0.2 * kRate), 1));
		};
		const auto apart = run2(false), joined = run2(true);
		check(dip(apart) > -1.0, "DUAL MONO: the right side isn't reduced by the left (" + juce::String(dip(apart), 1) + " dB)");
		check(dip(joined) < -3.0, "STEREO LINK: it is (" + juce::String(dip(joined), 1) + " dB)");
	}

	std::printf("Stress: random settings every block\n");
	{
		A3630Processor p;
		p.prepareToPlay(kRate, 256);
		juce::Random rnd(42);
		const auto out = run(
			p, 6.0, kRate, 256,
			[](int i, int) {
				const double t = i / kRate;
				return float(0.8 * std::sin(2 * juce::MathConstants<double>::pi * 55 * t) * (std::fmod(t, 0.5) < 0.2 ? 1 : 0.05) + 0.1 * std::sin(2 * juce::MathConstants<double>::pi * 3000 * t));
			},
			2, [&](int b) {
				if (b % 7 == 0)
					for (auto *q : p.getParameters())
						if (q != p.params().getParameter("power"))
							q->setValueNotifyingHost(rnd.nextFloat());
			});
		check(finiteAndBounded(out, 4.0f), "finite and bounded");
		save(outDir, "stress.wav", out, kRate);
	}

	std::printf("Rates, blocks, mono\n");
	for (double rate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0})
		for (int block : {1, 64, 1024}) {
			A3630Processor p;
			p.prepareToPlay(rate, block);
			const auto out = run(p, 0.5, rate, block, tone(220, 0.1, rate));
			check(finiteAndBounded(out, 2.0f) && rms(out, out.getNumSamples() / 2, out.getNumSamples() / 2) > 1e-2,
			      juce::String(rate, 0) + " Hz, blocks of " + juce::String(block));
		}
	{
		A3630Processor p;
		juce::AudioProcessor::BusesLayout mono;
		mono.inputBuses.add(juce::AudioChannelSet::mono());
		mono.inputBuses.add(juce::AudioChannelSet::disabled());
		mono.outputBuses.add(juce::AudioChannelSet::mono());
		check(p.checkBusesLayoutSupported(mono), "mono in, mono out");
		p.setBusesLayout(mono);
		p.prepareToPlay(kRate, 512);
		const auto out = run(p, 0.5, kRate, 512, tone(220, 0.1, kRate), 1);
		check(rms(out, out.getNumSamples() / 2, out.getNumSamples() / 2) > 1e-2, "and it plays through channel A");
	}

	std::printf("SIDE CHAIN\n");
	{
		// The main input on both channels; the host's side-chain a 100 Hz tone at 0 VU on its left
		// (both channels when mono). THRESHOLD at -22 dBu, RATIO at 4:1-ish, hard knee, PEAK.
		struct Case {
			bool plugA = false, plugB = false, link = false;
			int bus = 2;          // the side-chain's channels; 0 = the host has it off
			int main = 2;         // the main bus's channels
			double mainVu = -30;  // the main input, dB re 0 VU (-30: under the threshold)
			double scVu = 0;      // the side-chain's left, dB re 0 VU (-200: silence)
		};
		struct Result {
			double gainA = 0, gainB = 0; // out against in over the last 0.5 s, dB
			bool scZeroed = true, asleep = false;
		};
		const auto stereo = juce::AudioChannelSet::stereo(), mono = juce::AudioChannelSet::mono();
		const auto runCase = [&](const Case &c) {
			A3630Processor p;
			auto layout = p.getBusesLayout();
			layout.inputBuses.getReference(0) = layout.outputBuses.getReference(0) = c.main == 1 ? mono : stereo;
			layout.inputBuses.getReference(1) = c.bus == 0 ? juce::AudioChannelSet::disabled() : c.bus == 1 ? mono : stereo;
			Result r;
			if (!p.setBusesLayout(layout)) {
				r.scZeroed = false;
				return r;
			}
			for (const char *ch : {"a_", "b_"}) {
				setParam(p, juce::String(ch) + "threshold", 0.3f);
				setParam(p, juce::String(ch) + "ratio", 0.75f);
				setParam(p, juce::String(ch) + "peak", 1);
				setParam(p, juce::String(ch) + "knee", 1);
			}
			setParam(p, "a_sidechain", c.plugA ? 1 : 0);
			setParam(p, "b_sidechain", c.plugB ? 1 : 0);
			setParam(p, "link", c.link ? 1 : 0);
			p.prepareToPlay(kRate, 512);
			const int total = int(2.0 * kRate), chans = std::max(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
			const int scFirst = p.getMainBusNumInputChannels();
			const double mainAmp = kVu * std::pow(10.0, c.mainVu / 20), scAmp = kVu * std::pow(10.0, c.scVu / 20);
			juce::AudioBuffer<float> buf(chans, 512), out(c.main, total);
			juce::MidiBuffer midi;
			for (int pos = 0; pos < total; pos += 512) {
				const int n = std::min(512, total - pos);
				buf.setSize(chans, n, false, false, true);
				buf.clear();
				for (int i = 0; i < n; ++i) {
					const double t = (pos + i) / kRate;
					for (int ch = 0; ch < c.main; ++ch)
						buf.setSample(ch, i, float(mainAmp * std::sin(2 * juce::MathConstants<double>::pi * 1000 * t)));
					if (c.bus > 0)
						buf.setSample(scFirst, i, float(scAmp * std::sin(2 * juce::MathConstants<double>::pi * 100 * t)));
				}
				p.processBlock(buf, midi);
				for (int ch = 0; ch < c.main; ++ch)
					out.copyFrom(ch, pos, buf, ch, 0, n);
				for (int ch = c.main; ch < chans; ++ch)
					r.scZeroed = r.scZeroed && buf.getMagnitude(ch, 0, n) == 0.0f;
			}
			const double in = db(mainAmp / std::sqrt(2.0));
			r.gainA = db(rms(out, total - int(0.5 * kRate), int(0.5 * kRate), 0)) - in;
			r.gainB = c.main > 1 ? db(rms(out, total - int(0.5 * kRate), int(0.5 * kRate), 1)) - in : 0;
			r.asleep = p.asleep();
			return r;
		};
		const auto f = [](double v) { return juce::String(v, 1); };

		const auto none = runCase({});
		check(std::abs(none.gainA - none.gainB) < 0.2 && none.gainA > -1.0 && none.gainA < 2.0,
		      "no plug: the side-chain isn't heard, the jack is normalled (A " + f(none.gainA) + ", B " + f(none.gainB) + " dB)");
		check(none.scZeroed, "the side-chain's channels come back zeroed");
		const auto a = runCase({true});
		check(a.gainA < none.gainA - 10 && std::abs(a.gainB - none.gainB) < 0.2,
		      "a plug in A's jack: A ducks under the side-chain's left (" + f(a.gainA - none.gainA) + " dB), B doesn't (" + f(a.gainB - none.gainB) + ")");
		const auto b = runCase({false, true});
		check(std::abs(b.gainA - none.gainA) < 0.2 && std::abs(b.gainB - none.gainB) < 0.2,
		      "a plug in B's jack: B hears the side-chain's right, silent here (" + f(b.gainB - none.gainB) + " dB)");
		const auto monoBus = runCase({true, true, false, 1});
		check(monoBus.gainA < none.gainA - 10 && monoBus.gainB < none.gainB - 10,
		      "a mono side-chain feeds both jacks (A " + f(monoBus.gainA - none.gainA) + ", B " + f(monoBus.gainB - none.gainB) + " dB)");
		const auto linked = runCase({true, false, true});
		check(linked.gainA < none.gainA - 10 && linked.gainB < none.gainB - 10,
		      "STEREO LINK: A's side-chain ducks both (A " + f(linked.gainA - none.gainA) + ", B " + f(linked.gainB - none.gainB) + " dB)");
		const auto monoMain = runCase({true, false, false, 2, 1});
		check(monoMain.gainA < none.gainA - 10 && monoMain.scZeroed,
		      "mono in and out with a stereo side-chain: A reads its left (" + f(monoMain.gainA - none.gainA) + " dB)");

		const auto loud = runCase({false, false, false, 2, 2, 0, -200});
		const auto plugNothing = runCase({true, false, false, 2, 2, 0, -200});
		check(loud.gainA < loud.gainB + 0.2 && loud.gainA < 0 && plugNothing.gainA > loud.gainA + 6 && std::abs(plugNothing.gainB - loud.gainB) < 0.2,
		      "a plug with silence on it: A's detector hears nothing, the input at 0 VU goes through (A " + f(plugNothing.gainA) + " against " +
		          f(loud.gainA) + " dB unplugged)");
		const auto plugOff = runCase({true, false, false, 0, 2, 0});
		check(std::abs(plugOff.gainA - plugNothing.gainA) < 0.2, "and the same with the host's side-chain off (" + f(plugOff.gainA) + " dB)");

		const auto awake = runCase({true, false, false, 2, 2, -200, 0});
		const auto sleeps = runCase({false, false, false, 2, 2, -200, 0});
		check(!awake.asleep && sleeps.asleep, "a silent input with a side-chain in a plugged jack keeps it awake; unplugged, it sleeps");
	}

	std::printf("Long run\n");
	{
		A3630Processor p;
		setParam(p, "a_threshold", 0.2f);
		setParam(p, "b_threshold", 0.2f);
		setParam(p, "a_gate", 0.5f);
		p.prepareToPlay(kRate, 512);
		const auto out = run(p, 30.0, kRate, 512, [](int i, int) {
			const double t = i / kRate;
			return float(0.3 * std::sin(2 * juce::MathConstants<double>::pi * (100 + 50 * std::sin(t)) * t) * (std::fmod(t, 3.0) < 2.0 ? 1.0 : 0.001));
		});
		check(finiteAndBounded(out, 2.0f), "30 s under reduction and gating: finite and bounded");
	}

	std::printf("State\n");
	{
		A3630Processor a;
		setParam(a, "a_threshold", 0.63f);
		setParam(a, "b_ratio", 0.71f);
		setParam(a, "a_peak", 1);
		setParam(a, "link", 1);
		setParam(a, "b_level", 1);
		juce::MemoryBlock saved;
		a.getStateInformation(saved);
		A3630Processor b;
		b.setStateInformation(saved.getData(), int(saved.getSize()));
		bool same = true;
		for (auto *q : a.getParameters()) {
			auto *id = dynamic_cast<juce::AudioProcessorParameterWithID *>(q);
			same = same && id != nullptr && q->getValue() == b.params().getParameter(id->paramID)->getValue();
		}
		check(same, "every parameter round-trips");
		check(b.modelVersion() == A3630Processor::kModelVersion, "with the model version");
		a.prepareToPlay(kRate, 512);
		b.prepareToPlay(kRate, 512);
		a.setSeed(7);
		b.setSeed(7);
		const auto ya = run(a, 1.0, kRate, 512, tone(330, 0.2, kRate));
		const auto yb = run(b, 1.0, kRate, 512, tone(330, 0.2, kRate));
		double worst = 0;
		for (int i = 0; i < ya.getNumSamples(); ++i)
			worst = std::max(worst, double(std::abs(ya.getSample(0, i) - yb.getSample(0, i))));
		check(worst == 0, "and sounds the same");
	}

	{
		std::printf("\nPANEL REPAINTS (the view's 30 Hz timer)\n");
		// counts the pixels the view asks to repaint
		struct Recorder : juce::CachedComponentImage {
			juce::Component *view = nullptr;
			juce::int64 px = 0;
			void paint(juce::Graphics &) override {}
			bool invalidateAll() override { return add(view->getLocalBounds()); }
			bool invalidate(const juce::Rectangle<int> &r) override { return add(r); }
			void releaseResources() override {}
			bool add(juce::Rectangle<int> r)
			{
				px += juce::int64(r.getWidth()) * r.getHeight();
				return false;
			}
		};
		A3630Processor p;
		p.prepareToPlay(kRate, 512);
		a3630::HardwareView view(p);
		view.setBounds(0, 0, a3630::HardwareView::kWidth, a3630::HardwareView::kHeight);
		view.setVisible(true);
		auto *rec = new Recorder;
		rec->view = &view;
		view.setCachedComponentImage(rec); // the view owns it
		const double panel = double(view.getWidth()) * view.getHeight();
		auto second = [&](std::function<float(int, int)> gen) {
			rec->px = 0;
			for (int t = 0; t < 30; ++t) {
				run(p, 1.0 / 30, kRate, 512, gen);
				view.timerCallbackForTests();
			}
			return double(rec->px) / panel;
		};
		const auto silence = [](int, int) { return 0.0f; };
		run(p, 2.0, kRate, 512, silence);
		view.timerCallbackForTests();
		const double rest = second(silence);
		check(rest == 0, juce::String::formatted("at rest, powered with silence in: %.3f panels a second repainted", rest));
		const double onset = second(tone(440, kVu, kRate));
		const double steady = second(tone(440, kVu, kRate));
		std::printf("  a 0 VU tone: its first second %.2f panels, the next %.3f\n", onset, steady);
		check(steady < 1, "a steady tone repaints less than a panel a second (only LEDs that move)");
		rec->px = 0;
		setParam(p, "a_threshold", 0.6f); // as the host's automation would
		view.timerCallbackForTests();
		check(rec->px == juce::int64(panel), "a control moved by the host repaints the panel once");
		check(second(tone(440, kVu, kRate)) < 1, "and then only LEDs again");
	}

	if (outDir != juce::File()) {
		lemus::Artwork artwork;
		if (argc > 2) {
			// the driver's places (a3630.cpp)
			lemus::ArtworkSpec spec;
			spec.name = "a3630.svg";
			spec.places.push_back({"maker", "maker", "ALESIS logo", a3630::HardwareView::kLogoWidth, a3630::HardwareView::kLogoHeight});
			spec.places.push_back({"name", "name", "3630 COMPRESSOR", 41.9f, 2.45f});
			lemus::RomSet roms;
			lemus::romfolder::addArtwork(roms, spec, lemus::romfolder::findAllArtwork(juce::File(argv[2]), spec));
			artwork = lemus::Artwork::load(roms, spec);
			std::printf("  artwork: %d marks from %s\n", int(artwork.marks().size()), argv[2]);
		}
		A3630Processor p(std::move(artwork));
		setParam(p, "a_threshold", 0.25f);
		setParam(p, "b_threshold", 0.25f);
		setParam(p, "a_gate", 0.4f);
		setParam(p, "b_peak", 1);
		p.prepareToPlay(kRate, 512);
		run(p, 1.0, kRate, 512, [](int i, int ch) { return float((ch == 0 ? 0.4 : 0.15) * std::sin(2 * juce::MathConstants<double>::pi * 440 * i / kRate)); });
		a3630::HardwareView view(p);
		view.setBounds(0, 0, a3630::HardwareView::kWidth, a3630::HardwareView::kHeight);
		view.timerCallbackForTests();
		snapshot(view, outDir.getChildFile("view.png"));
		view.showRear(true);
		snapshot(view, outDir.getChildFile("view-rear.png"));
		setParam(p, "a_sidechain", 1); // a plug in A's SIDE CHAIN jack
		snapshot(view, outDir.getChildFile("view-rear-plug.png"));
		setParam(p, "a_sidechain", 0);
		view.showRear(false);
		view.showHelpForTests();
		snapshot(view, outDir.getChildFile("view-help.png"));
	}

	std::printf(g_failures == 0 ? "\nAll checks passed.\n" : "\n%d checks failed.\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
