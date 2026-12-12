// Headless test of the Vortex's processor: it boots on preset 1, the effects sound, the knobs and
// buttons work, the session keeps the board, the unit sleeps and wakes, the power, the user
// diagnostics, and the same input gives the same output. Needs the ROM from the private folder
// (VORTEX_ROM).
//
//   vortexplugintest [--panel [DIR]]               the checks; with --panel the view's too, its shots in DIR
//   vortexplugintest --snapshot out.png [--artwork ROMFOLDER] [--hover X Y] [--help] [--rear] [--program N] [--scale S]
//   vortexplugintest --states DIR N...          plugin states with preset N (1-16; 17-32: N-16 on B) (DIR/pNN.state)
//   vortexplugintest --levels [--input X] [N...] in against out on the presets, A and B
#include "HardwareView.h"
#include "PluginProcessor.h"
#include "VortexPanel.h"
#include "host/Roms.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace {

using vortex::Board;
using vortex::VortexProcessor;

int g_failures = 0;
void check(bool ok, const char *what)
{
	std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++g_failures;
}

constexpr double kRate = 48000.0;
constexpr int kBlock = 480;

// A plucked riff: decaying harmonic notes, 4 a second.
juce::AudioBuffer<float> riff(int samples)
{
	static const double notes[] = {220.0, 261.63, 329.63, 392.0};
	juce::AudioBuffer<float> b(2, samples);
	for (int i = 0; i < samples; ++i) {
		const double t = i / kRate, step = t / 0.25, u = (step - std::floor(step)) * 0.25;
		double v = 0;
		for (int h = 1; h <= 6; ++h)
			v += std::sin(2 * juce::MathConstants<double>::pi * notes[int(step) % 4] * h * u) / (h * h);
		v *= 0.25 * std::exp(-u * 9);
		b.setSample(0, i, float(v));
		b.setSample(1, i, float(v));
	}
	return b;
}

juce::AudioBuffer<float> silence(int samples)
{
	juce::AudioBuffer<float> b(2, samples);
	b.clear();
	return b;
}

juce::AudioBuffer<float> run(VortexProcessor &p, const juce::AudioBuffer<float> &in, int extra = 0)
{
	const int n = in.getNumSamples() + extra;
	juce::AudioBuffer<float> out(2, n);
	out.clear();
	juce::MidiBuffer midi;
	for (int at = 0; at < n; at += kBlock) {
		const int len = std::min(kBlock, n - at);
		juce::AudioBuffer<float> block(2, len);
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < len; ++i)
				block.setSample(ch, i, at + i < in.getNumSamples() ? in.getSample(ch, at + i) : 0.0f);
		p.processBlock(block, midi);
		for (int ch = 0; ch < 2; ++ch)
			out.copyFrom(ch, at, block, ch, 0, len);
	}
	return out;
}

float rmsDb(const juce::AudioBuffer<float> &b, int from, int to)
{
	double s = 0;
	for (int ch = 0; ch < 2; ++ch)
		for (int i = from; i < to; ++i)
			s += double(b.getSample(ch, i)) * b.getSample(ch, i);
	return float(10 * std::log10(s / (2.0 * (to - from)) + 1e-30));
}

// The two digits as read off the panel ("01", " d", blank as spaces); a trailing '.' when the LSD's
// dot is lit.
juce::String digits(const VortexProcessor &p)
{
	static const struct {
		int mask;
		char c;
	} table[] = {{0x3f, '0'}, {0x06, '1'}, {0x5b, '2'}, {0x4f, '3'}, {0x66, '4'}, {0x6d, '5'}, {0x7d, '6'},
	             {0x07, '7'}, {0x7f, '8'}, {0x6f, '9'}, {0x67, '9'}, {0x77, 'A'}, {0x7c, 'b'}, {0x39, 'C'}, {0x5e, 'd'},
	             {0x79, 'E'}, {0x71, 'F'}, {0x00, ' '}, {0x40, '-'}, {0x76, 'H'}, {0x38, 'L'}, {0x73, 'P'},
	             {0x50, 'r'}, {0x54, 'n'}, {0x5c, 'o'}, {0x1c, 'u'}, {0x3e, 'U'}, {0x6e, 'y'}, {0x31, 'T'}};
	const auto d = p.display();
	juce::String s;
	for (int digit = 0; digit < 2; ++digit) {
		int m = 0;
		for (int seg = 0; seg < 7; ++seg)
			if (d.segments[digit][seg] > 0.1f)
				m |= 1 << seg;
		char c = '?';
		for (const auto &t : table)
			if (t.mask == m)
				c = t.c;
		s += juce::String::charToString(juce::juce_wchar(c));
	}
	if (d.segments[1][7] > 0.1f)
		s += ".";
	return s;
}

float lamp(const VortexProcessor &p, int which) { return p.display().lamps[which]; }

void prepare(VortexProcessor &x, const juce::MemoryBlock *state = nullptr)
{
	x.setRateAndBufferSizeDetails(kRate, kBlock);
	if (state != nullptr)
		x.setStateInformation(state->getData(), int(state->getSize()));
	x.waitForBoot();
	x.prepareToPlay(kRate, kBlock);
	run(x, silence(kBlock * 10));
}

// POWER on, then the start in real time, as the audio thread runs it, with silence in: until the
// display shows `preset` (at most 5 s). The seconds until the display first lights and until the
// preset is on it, and the output's peak meanwhile.
struct PowerOn {
	double lit = -1, in = -1;
	float peak = 0;
};
PowerOn powerOn(VortexProcessor &x, const char *preset)
{
	x.setPowered(true);
	x.waitForBoot();
	PowerOn r;
	for (int n = 0; n < int(kRate * 5); n += kBlock) {
		const auto out = run(x, silence(kBlock));
		const double t = double(n + kBlock) / kRate;
		const auto shown = digits(x);
		if (r.lit < 0 && shown.trim().isNotEmpty())
			r.lit = t;
		if (shown == preset) {
			r.in = t;
			break;
		}
		r.peak = std::max(r.peak, out.getMagnitude(0, out.getNumSamples()));
	}
	return r;
}

void press(VortexProcessor &x, Board::Switch s)
{
	x.setSwitch(s, true);
	run(x, silence(int(kRate * 0.15)));
	x.setSwitch(s, false);
	run(x, silence(int(kRate * 0.3)));
}

void setParam(VortexProcessor &p, const char *id, float value)
{
	auto *param = p.params().getParameter(id);
	param->setValueNotifyingHost(param->convertTo0to1(value));
}

// Preset n (1-16) on the REGISTER/PRESET knob, bank B or A with the A/B button.
void pick(VortexProcessor &p, int n, bool b)
{
	setParam(p, "program", float(n));
	run(p, silence(int(kRate * 0.4)));
	if ((lamp(p, Board::kLampB) > 0.1f) != b)
		press(p, Board::kAB);
	run(p, silence(int(kRate * 0.4)));
}

// --levels [--input X] [N...]: in against out at INPUT X (the default otherwise) on presets N (all
// 16 otherwise), A and B: the riff at -18 dBFS RMS, the output's level over the riff and a second
// after it against the input's over the riff (RULES.md, the level standard: an effect at unity, a
// nominal input at -18 dBFS).
int levels(const juce::MemoryBlock &rom, float input, std::vector<int> presets)
{
	if (presets.empty())
		for (int n = 1; n <= 16; ++n)
			presets.push_back(n);
	auto in = riff(int(kRate * 3));
	in.applyGain(std::pow(10.0f, (-18.0f - rmsDb(in, 0, in.getNumSamples())) / 20.0f));
	const float inDb = rmsDb(in, 0, in.getNumSamples());
	std::printf("  the riff at %.1f dBFS RMS, peaks %.1f dBFS\n", inDb, 20 * std::log10(in.getMagnitude(0, in.getNumSamples())));
	std::vector<float> diffs;
	for (const int n : presets)
		for (const bool b : {false, true}) {
			VortexProcessor p(&rom);
			prepare(p);
			if (input >= 0)
				setParam(p, "input", input);
			pick(p, n, b);
			const auto out = run(p, in, int(kRate));
			float peak = 0;
			for (int ch = 0; ch < 2; ++ch)
				peak = std::max(peak, out.getMagnitude(ch, 0, out.getNumSamples()));
			const float d = rmsDb(out, 0, out.getNumSamples()) - inDb;
			diffs.push_back(d);
			std::printf("  %2d%c  %+6.1f dB  peak %+6.1f dBFS  |%s|  LVL %.2f OVL %.2f\n", n, b ? 'B' : 'A', d,
			            20 * std::log10(peak + 1e-30f), digits(p).toRawUTF8(), lamp(p, Board::kLampLevel), lamp(p, Board::kLampOverload));
		}
	std::sort(diffs.begin(), diffs.end());
	std::printf("  out against in: median %+.1f dB, from %+.1f to %+.1f\n", diffs[diffs.size() / 2], diffs.front(), diffs.back());
	return 0;
}

juce::MemoryBlock wrap(VortexProcessor &p)
{
	juce::MemoryBlock inner;
	p.getStateInformation(inner);
	juce::ValueTree outer("LEMUS");
	outer.setProperty("version", 1, nullptr);
	outer.setProperty("savedBy", "vortexplugintest", nullptr);
	outer.setProperty("machine", "vortex", nullptr);
	outer.setProperty("state", inner, nullptr);
	juce::MemoryBlock out;
	juce::MemoryOutputStream stream(out, false);
	outer.writeToStream(stream);
	stream.flush();
	return out;
}

// --states DIR N...: for each preset N (1-16 on A, 17-32 the same on B), the plugin with it picked,
// saved in Lemus's own wrapper (host/LemusProcessor.cpp) as DIR/pNN.state, for lemus-render and
// Lemus AB scenes.
int writeStates(const juce::MemoryBlock &rom, const juce::File &dir, const std::vector<int> &presets)
{
	dir.createDirectory();
	int bad = 0;
	for (const int n : presets) {
		VortexProcessor p(&rom);
		prepare(p);
		pick(p, (n - 1) % 16 + 1, n > 16);
		const auto out = wrap(p);
		const auto file = dir.getChildFile(juce::String::formatted("p%02d.state", n));
		if (!file.replaceWithData(out.getData(), out.getSize()))
			++bad;
		std::printf("  %s  |%s| %s\n", file.getFileName().toRawUTF8(), digits(p).toRawUTF8(), lamp(p, Board::kLampB) > 0.1f ? "B" : "A");
	}
	return bad ? 1 : 0;
}

// The view: its controls mapped, the keys, the tips, the rear's jacks; shots of each state in `dir`.
void testPanel(const juce::MemoryBlock &rom, const juce::File &dir)
{
	std::printf("Panel\n");
	VortexProcessor p(&rom);
	prepare(p);
	{
		std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
		check(ed != nullptr && ed->getWidth() > 0, "the editor opens");
	}
	vortex::HardwareView v(p);
	v.setBounds(0, 0, vortex::HardwareView::kWidth, vortex::HardwareView::kHeight);
	check(v.knobCount() == 4 && v.buttonCount() == 5 && v.jackCount() == 9 && v.unmappedControls() == 0,
	      "4 knobs, 5 buttons, 9 jacks, each with its parameter or switch");

	// panel.json: every legend and line on the plate, no two legends overlapping
	const auto json = juce::JSON::parse(juce::String::fromUTF8(VortexPanel::panel_json, VortexPanel::panel_jsonSize));
	const juce::Rectangle<float> plate(0, 0, float(double(json["size"][0])), float(double(json["size"][1])));
	auto boxOf = [](const juce::var &b) { return juce::Rectangle<float>(float(double(b[0])), float(double(b[1])), float(double(b[2])), float(double(b[3]))); };
	bool inside = true, apart = true;
	const auto &legends = *json["legends"].getArray();
	for (int i = 0; i < legends.size(); ++i) {
		const auto a = boxOf(legends[i]["box"]);
		inside = inside && plate.contains(a);
		for (int j = i + 1; j < legends.size(); ++j)
			apart = apart && !a.intersects(boxOf(legends[j]["box"]));
	}
	for (const auto &l : *json["lines"].getArray())
		for (const auto &pt : *l.getArray())
			inside = inside && plate.contains(float(double(pt[0])), float(double(pt[1])));
	check(inside && apart, "every legend and line on the plate, no two legends overlapping");

	const float k = vortex::HardwareView::kPxPerMm;
	auto at = [&](double x, double y) { return juce::Point<float>(float(x) * k, float(y) * k); };
	check(v.tipForTests(at(146.56, 23.45)).startsWith("PARAMETER: "), "PARAMETER's tip names it and its detent");
	check(v.tipForTests(at(110.7, 14.9)) == "PEDAL/TAP", "PEDAL/TAP's tip");
	check(v.tipForTests(at(250, 40)).isEmpty(), "no tip on the bare plate");

	// keys: the bracket keys turn PARAMETER, the arrows the program knob and VALUE, Space goes on
	auto *param = p.params().getParameter("parameter");
	const float before = param->getValue();
	check(v.typeForTests(juce::KeyPress(']', {}, ']')) && param->getValue() != before, "] turns PARAMETER a detent");
	check(!v.typeForTests(juce::KeyPress(juce::KeyPress::spaceKey)), "Space goes on to the host");
	check(v.typeForTests(juce::KeyPress(juce::KeyPress::escapeKey)), "Escape is the view's");
	run(p, silence(int(kRate * 0.3)));

	dir.createDirectory();
	auto shot = [&](const char *name) {
		v.timerCallbackForTests();
		juce::Image img(juce::Image::ARGB, v.getWidth() * 2, v.getHeight() * 2, true);
		{
			juce::Graphics g(img);
			g.addTransform(juce::AffineTransform::scale(2.0f));
			v.paintEntireComponent(g, true);
		}
		const auto file = dir.getChildFile(name);
		file.deleteFile();
		juce::FileOutputStream out(file);
		juce::PNGImageFormat().writeImageToStream(img, out);
	};
	shot("panel.png");
	v.hoverForTests(at(146.56, 23.45));
	shot("tip-parameter.png");
	v.hoverForTests({});
	{
		juce::Image img(juce::Image::ARGB, v.getWidth(), v.getHeight(), true);
		const auto t0 = juce::Time::getMillisecondCounterHiRes();
		for (int i = 0; i < 20; ++i) {
			juce::Graphics g(img);
			v.paintEntireComponent(g, true);
		}
		std::printf("    a whole repaint: %.1f ms\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 20);
	}
	v.showHelpForTests(true);
	shot("keys.png");
	v.showHelpForTests(false);

	// the rear: the working jacks have tips, the drawn ones none
	v.showRearForTests(true);
	const auto &jacks = *json["rear"]["jacks"].getArray();
	bool tips = true;
	for (const auto &j : jacks) {
		const auto tip = v.tipForTests(at(double(j["x"]), double(j["y"])));
		tips = tips && (int(j["kind"]) <= 2 ? tip.isNotEmpty() : tip.isEmpty());
	}
	check(tips, "REAR: POWER, the footswitches and FOOTPEDAL answer the mouse; the relay and audio jacks are drawn");
	shot("rear.png");
	p.params().getParameter("pedalIn")->setValueNotifyingHost(1.0f);
	run(p, silence(int(kRate * 0.1)));
	shot("rear-pedal.png");
	std::printf("    shots in %s\n", dir.getFullPathName().toRawUTF8());
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	const juce::String snapshot = argc > 2 && juce::String(argv[1]) == "--snapshot" ? juce::String(argv[2]) : juce::String();
	lemus::Artwork artwork;
	if (argc > 4 && juce::String(argv[3]) == "--artwork") {
		const auto v = juce::JSON::parse(juce::String::fromUTF8(VortexPanel::panel_json, VortexPanel::panel_jsonSize));
		lemus::ArtworkSpec spec;
		spec.name = "vortex.svg";
		spec.plugin = "lx-fx-v";
		for (const auto *marks : {&v["marks"], &v["rear"]["marks"]})
			for (const auto &l : *marks->getArray())
				spec.places.push_back({l["place"].toString(), l["mark"].toString(), l["mark"].toString(), float(double(l["box"][2])), float(double(l["box"][3]))});
		lemus::RomSet roms;
		lemus::romfolder::addArtwork(roms, spec, lemus::romfolder::findAllArtwork(juce::File(argv[4]), spec));
		artwork = lemus::Artwork::load(roms, spec);
		std::printf("    artwork: %d marks from %s\n", int(artwork.marks().size()), argv[4]);
	}
	juce::MemoryBlock rom;
	if (!juce::File(VORTEX_ROM).loadFileAsData(rom)) {
		std::printf("No ROM at %s: skipped.\n", VORTEX_ROM);
		return 0;
	}

	if (argc > 1 && juce::String(argv[1]) == "--levels") {
		float input = -1;
		std::vector<int> presets;
		for (int i = 2; i < argc; ++i) {
			const juce::String a(argv[i]);
			if (a == "--input" && i + 1 < argc)
				input = juce::String(argv[++i]).getFloatValue();
			else
				presets.push_back(a.getIntValue());
		}
		return levels(rom, input, presets);
	}
	if (argc > 2 && juce::String(argv[1]) == "--states") {
		std::vector<int> presets;
		for (int i = 3; i < argc; ++i)
			presets.push_back(juce::String(argv[i]).getIntValue());
		return writeStates(rom, juce::File(argv[2]), presets);
	}

	std::printf("Boot\n");
	VortexProcessor p(&rom, artwork);
	prepare(p);
	check(p.romLoaded() && p.booted(), "the firmware boots");
	std::printf("    display |%s|  A %.2f B %.2f REG %.2f\n", digits(p).toRawUTF8(), lamp(p, Board::kLampA), lamp(p, Board::kLampB),
	            lamp(p, Board::kLampRegister));
	check(digits(p) == "01" && lamp(p, Board::kLampA) > 0.2f && lamp(p, Board::kLampB) < 0.05f, "on preset 1, bank A");
	if (snapshot.isNotEmpty()) {
		for (int i = 3; i + 1 < argc; ++i)
			if (juce::String(argv[i]) == "--program")
				pick(p, juce::String(argv[i + 1]).getIntValue(), false);
		vortex::HardwareView view(p);
		view.setBounds(0, 0, vortex::HardwareView::kWidth, vortex::HardwareView::kHeight);
		view.timerCallbackForTests();
		for (int i = 3; i < argc; ++i)
			if (juce::String(argv[i]) == "--rear")
				view.showRearForTests();
		for (int i = 3; i + 2 < argc; ++i)
			if (juce::String(argv[i]) == "--hover")
				view.hoverForTests({juce::String(argv[i + 1]).getFloatValue(), juce::String(argv[i + 2]).getFloatValue()});
		for (int i = 3; i < argc; ++i)
			if (juce::String(argv[i]) == "--help")
				view.showHelpForTests();
		float scale = 2.0f;
		for (int i = 3; i + 1 < argc; ++i)
			if (juce::String(argv[i]) == "--scale")
				scale = juce::String(argv[i + 1]).getFloatValue();
		juce::Image img(juce::Image::ARGB, int(std::ceil(float(view.getWidth()) * scale)), int(std::ceil(float(view.getHeight()) * scale)), true);
		juce::Graphics g(img);
		g.addTransform(juce::AffineTransform::scale(scale));
		view.paintEntireComponent(g, true);
		juce::FileOutputStream os{juce::File(snapshot)};
		os.setPosition(0);
		os.truncate();
		juce::PNGImageFormat().writeImageToStream(img, os);
		std::printf("    panel drawn to %s\n", snapshot.toRawUTF8());
		return 0;
	}
	std::printf("Readouts\n");
	{
		bool back = true;
		for (auto *param : p.getParameters())
			if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(param))
				for (int i = 0; i <= 15; ++i) {
					const float v = r->convertTo0to1(r->convertFrom0to1(float(i) / 15.0f));
					const auto text = r->getText(v, 64);
					if (std::abs(r->getValueForText(text) - v) > 0.006f) {
						std::printf("    %s: \"%s\" types back as %.3f, not %.3f\n", r->getName(64).toRawUTF8(), text.toRawUTF8(), r->getValueForText(text), v);
						back = false;
					}
				}
		check(back, "every readout types back to its value");
		auto *prog = p.params().getParameter("program");
		auto *par = p.params().getParameter("parameter");
		check(prog->getText(prog->convertTo0to1(9), 64) == "9 DEJA VU" && par->getText(par->convertTo0to1(2), 64) == "OUTPUT"
		          && std::abs(prog->getValueForText("shimmer") - prog->convertTo0to1(11)) < 1e-6f
		          && std::abs(par->getValueForText("1") - par->convertTo0to1(1)) < 1e-6f,
		      "the detent knobs read as printed (9 DEJA VU, OUTPUT); a name or a number types in");
		const auto json = juce::JSON::parse(juce::String::fromUTF8(VortexPanel::panel_json, VortexPanel::panel_jsonSize));
		bool same = true;
		for (int i = 0; i < 16; ++i)
			same = same && json["knobs"][1]["legends"][i].toString() == juce::String::fromUTF8(VortexProcessor::kParameterNames[size_t(i)])
			       && json["knobs"][3]["legends"][i].toString() == juce::String::fromUTF8(VortexProcessor::kProgramNames[size_t(i)]);
		check(same, "the readouts' names are panel.json's legends");
	}
	std::printf("    latency %d samples at 48 kHz\n", p.getLatencySamples());
	check(p.getLatencySamples() == vortex::Unit::latencyAt(kRate), "the resamplers' latency reported");
	check(std::isinf(p.getTailLengthSeconds()), "an endless tail: 9B and 16B hold their loop with no input");

	std::printf("Sound\n");
	const auto in = riff(int(kRate * 2));
	const auto out = run(p, in, int(kRate * 4));
	const float wet = rmsDb(out, 0, int(kRate * 2)), tail = rmsDb(out, int(kRate * 2.5), int(kRate * 3));
	std::printf("    level %.1f dB, tail 0.5-1 s after %.1f dB\n", wet, tail);
	check(wet > -40, "the effects sound");
	check(tail > -120 && tail < wet, "with Reflexion's tail after the input stops");
	{
		VortexProcessor fresh(&rom);
		fresh.setNonRealtime(true);
		fresh.setRateAndBufferSizeDetails(kRate, kBlock);
		fresh.prepareToPlay(kRate, kBlock);
		const auto first = run(fresh, riff(kBlock * 40));
		check(rmsDb(first, 0, kBlock * 40) > -60, "rendered offline from load, it waits for the firmware and sounds");
	}
	{
		VortexProcessor fresh(&rom);
		fresh.setRateAndBufferSizeDetails(kRate, kBlock);
		fresh.prepareToPlay(kRate, kBlock);
		fresh.prepareToPlay(44100.0, kBlock);
		const int during = fresh.getLatencySamples();
		fresh.waitForBoot();
		std::printf("    44.1 kHz latency %d while booting, the unit's %d\n", during, fresh.unitForTests().latency());
		check(during > 0 && during == vortex::Unit::latencyAt(44100.0) && fresh.unitForTests().latency() == during,
		      "prepared at 44.1 kHz while booting: that rate's latency at once, and the unit prepared at it");
	}
	{
		auto bad = riff(kBlock * 2);
		bad.setSample(0, 10, std::numeric_limits<float>::quiet_NaN());
		bad.setSample(1, 20, std::numeric_limits<float>::quiet_NaN());
		bad.setSample(1, 30, std::numeric_limits<float>::infinity());
		run(p, bad);
		const auto after = run(p, riff(int(kRate * 0.5)));
		bool finite = true;
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < after.getNumSamples(); ++i)
				finite = finite && std::isfinite(after.getSample(ch, i));
		check(finite && rmsDb(after, 0, after.getNumSamples()) > -60, "NaN and Inf in the input are silence: the audio after them still sounds");
		run(p, silence(int(kRate * 0.5)));
	}

	std::printf("Knobs and buttons\n");
	{
		setParam(p, "program", 5.0f);
		run(p, silence(int(kRate * 0.4)));
		std::printf("    display |%s|\n", digits(p).toRawUTF8());
		check(digits(p) == "05", "REGISTER/PRESET to 5 shows 05");
		press(p, Board::kAB);
		std::printf("    A %.2f B %.2f relay %d\n", lamp(p, Board::kLampA), lamp(p, Board::kLampB), int(p.display().relay));
		check(lamp(p, Board::kLampB) > 0.2f && lamp(p, Board::kLampA) < 0.05f && p.display().relay, "A/B: the B LED and the relay");
		setParam(p, "parameter", 3.0f);
		run(p, silence(int(kRate * 0.3)));
		const auto before = digits(p);
		p.turnValue(3);
		run(p, silence(int(kRate * 0.4)));
		std::printf("    VALUE: |%s| to |%s|, VALUE LED %.2f\n", before.toRawUTF8(), digits(p).toRawUTF8(), lamp(p, Board::kLampValue));
		check(digits(p) != before && lamp(p, Board::kLampValue) > 0.2f, "turning VALUE shows the value, with the VALUE LED");
		press(p, Board::kPresetReg);
		check(lamp(p, Board::kLampRegister) > 0.2f, "REGISTER/PRESET: the register LED");
		press(p, Board::kPresetReg);
		check(lamp(p, Board::kLampRegister) < 0.05f, "and back to presets");
		press(p, Board::kAB);
		setParam(p, "program", 1.0f);
		run(p, silence(int(kRate * 0.4)));
	}

	std::printf("Sleep\n");
	{
		check(p.params().getParameter("hiss") == nullptr, "no HISS setting: the hiss is always there");
		check(p.params().getParameter("input")->getCurrentValueAsText().containsChar('.'), "the INPUT knob reads to two decimals");
		const auto quiet = run(p, silence(int(kRate * 30)));
		check(p.asleep(), "asleep once the tail has gone");
		const float awake = rmsDb(quiet, int(kRate * 5), int(kRate * 6)), after = rmsDb(quiet, int(kRate * 28), int(kRate * 30));
		std::printf("    idle %.1f dBFS at 5 s, %.1f dBFS asleep\n", awake, after);
		check(after > -140 && after < -60, "and the hiss goes on");
		run(p, riff(kBlock * 4));
		check(!p.asleep(), "input wakes it");
		run(p, silence(int(kRate * 30)));
		check(p.asleep(), "asleep again");
		p.turnValue(1);
		run(p, silence(kBlock * 4));
		check(!p.asleep(), "a turn of VALUE wakes it");
		p.turnValue(-1);
		run(p, silence(kBlock * 4));
	}

	std::printf("Session\n");
	setParam(p, "program", 7.0f);
	run(p, silence(int(kRate * 0.4)));
	press(p, Board::kAB);
	juce::MemoryBlock state;
	p.getStateInformation(state);
	VortexProcessor q(&rom);
	prepare(q, &state);
	std::printf("    display |%s| B %.2f\n", digits(q).toRawUTF8(), lamp(q, Board::kLampB));
	check(q.booted() && digits(q) == "07" && lamp(q, Board::kLampB) > 0.2f, "a session load is the unit as it was: 07, bank B");

	std::printf("Determinism\n");
	VortexProcessor a(&rom), b(&rom);
	prepare(a, &state);
	prepare(b, &state);
	const auto ra = run(a, in), rb = run(b, in);
	bool same = true;
	for (int ch = 0; ch < 2; ++ch)
		same = same && std::memcmp(ra.getReadPointer(ch), rb.getReadPointer(ch), sizeof(float) * size_t(ra.getNumSamples())) == 0;
	check(same, "the same session and input give the same output, bit for bit");

	std::printf("Layouts\n");
	{
		const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
		auto layout = [](juce::AudioChannelSet i, juce::AudioChannelSet o) {
			juce::AudioProcessor::BusesLayout l;
			l.inputBuses.add(i);
			l.outputBuses.add(o);
			return l;
		};
		bool all = true;
		for (const auto &i : {mono, stereo})
			for (const auto &o : {mono, stereo})
				all = all && a.checkBusesLayoutSupported(layout(i, o));
		check(all, "mono or stereo in, mono or stereo out");
	}

	std::printf("Footswitch and pedal\n");
	{
		const auto shown = digits(a);
		a.setSwitch(Board::kFootStep, true);
		run(a, silence(int(kRate * 0.2)));
		a.setSwitch(Board::kFootStep, false);
		run(a, silence(int(kRate * 1.0)));
		std::printf("    STEP: |%s| to |%s| REG %.2f\n", shown.toRawUTF8(), digits(a).toRawUTF8(), double(lamp(a, Board::kLampRegister)));
		check(digits(a) == shown && lamp(a, Board::kLampRegister) > 0.2f,
		      "STEP in preset mode: register mode, the knob's register (as the factory loaded them)");
		const bool relay = a.display().relay;
		a.setSwitch(Board::kFootAB, true);
		run(a, silence(int(kRate * 0.2)));
		a.setSwitch(Board::kFootAB, false);
		run(a, silence(int(kRate * 0.4)));
		check(a.display().relay != relay, "the A/B footswitch toggles the relay");
		setParam(a, "pedalIn", 1.0f);
		setParam(a, "pedal", 10.0f);
		run(a, silence(int(kRate * 0.4)));
		press(a, Board::kPedalButton);
		check(lamp(a, Board::kLampPedal) > 0.2f, "with a pedal in, PEDAL/TAP assigns it: its LED");
		setParam(a, "pedal", 0.0f);
		run(a, riff(int(kRate * 0.5)));
		press(a, Board::kPedalButton);
		setParam(a, "pedalIn", 0.0f);
		run(a, silence(int(kRate * 0.4)));
	}

	std::printf("Stress\n");
	{
		juce::Random rng(7);
		bool finite = true;
		float peak = 0;
		for (int round = 0; round < 12; ++round) {
			for (auto *param : a.getParameters())
				param->setValueNotifyingHost(rng.nextFloat());
			const auto sw = Board::Switch(rng.nextInt(Board::kSwitchCount));
			a.setSwitch(sw, true);
			a.turnValue(rng.nextInt(9) - 4);
			auto chunk = run(a, in, 0);
			a.setSwitch(sw, false);
			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < chunk.getNumSamples(); ++i) {
					const float x = chunk.getSample(ch, i);
					finite = finite && std::isfinite(x);
					peak = std::max(peak, std::abs(x));
				}
		}
		std::printf("    peak %.1f dBFS\n", 20 * std::log10(peak + 1e-30f));
		check(finite, "random knobs, buttons and VALUE for 24 s: the output stays finite");
		check(peak <= 4.0f, "and within the output stage's swing");
		for (auto *param : a.getParameters())
			param->setValueNotifyingHost(param->getDefaultValue());
	}

	std::printf("Long run\n");
	{
		bool finite = true;
		float peak = 0;
		for (int k = 0; k < 30; ++k) {
			const auto chunk = run(b, in);
			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < chunk.getNumSamples(); ++i) {
					finite = finite && std::isfinite(chunk.getSample(ch, i));
					peak = std::max(peak, std::abs(chunk.getSample(ch, i)));
				}
		}
		check(finite && peak <= 4.0f, "60 s of playing: finite, no runaway");
	}

	std::printf("Power\n");
	b.setPowered(false);
	const auto off = run(b, in);
	check(off.getMagnitude(0, off.getNumSamples()) == 0.0f, "unplugged: silent");
	b.setPowered(true);
	prepare(b);
	// POWER boots in real time (a load is warm): the display test first, the preset after
	run(b, silence(int(kRate * 0.2)));
	const auto starting = digits(b);
	run(b, silence(int(kRate * 1.0)));
	std::printf("    display at 0.2 s |%s|, at 1.2 s |%s|\n", starting.toRawUTF8(), digits(b).toRawUTF8());
	check(starting.startsWith("88"), "plugged in: the display test first, in real time");
	check(b.booted() && digits(b) == "07", "then on the knob's preset");
	// timed, block by block: the display lights, then the preset; the output meanwhile at the
	// noise floor
	b.setPowered(false);
	const auto on = powerOn(b, "07");
	std::printf("    after POWER: the display lit at %.2f s, 07 at %.2f s; the output meanwhile peaks at %.1f dBFS\n", on.lit, on.in,
	            20 * std::log10(on.peak + 1e-30f));
	check(on.lit > 0 && on.in > on.lit + 0.3 && on.in < 1.5 && on.peak < 0.001f, "timed: the display test, then the preset, the output under -60 dBFS meanwhile");
	{
		VortexProcessor fresh(&rom);
		prepare(fresh);
		check(fresh.booted() && digits(fresh) == "01", "a load still comes up warm: on preset 1 0.1 s in (its start runs ahead)");
	}

	// The user diagnostics (service manual): REGISTER/PRESET and A/B held through the power-on.
	b.setPowered(false);
	b.setSwitch(Board::kPresetReg, true);
	b.setSwitch(Board::kAB, true);
	b.setPowered(true);
	prepare(b);
	run(b, silence(int(kRate * 1.2)));
	std::printf("    display |%s|\n", digits(b).toRawUTF8());
	check(digits(b) == " d", "plugged in holding REGISTER/PRESET and A/B: \"d\", the diagnostics");
	b.setSwitch(Board::kPresetReg, false);
	b.setSwitch(Board::kAB, false);
	run(b, silence(int(kRate * 0.3)));
	press(b, Board::kPresetReg);
	std::printf("    display |%s|\n", digits(b).toRawUTF8());
	check(digits(b) == "06", "REGISTER/PRESET: the test the knob picks (position 7: test 06)");
	b.setPowered(false);
	b.setPowered(true);
	prepare(b);
	run(b, silence(int(kRate * 1.2)));
	check(digits(b) == "07", "unplugged and plugged in again: running, on the knob's preset");

	if (argc > 1 && juce::String(argv[1]) == "--panel")
		testPanel(rom, juce::File::getCurrentWorkingDirectory().getChildFile(argc > 2 ? argv[2] : "vortex-panel"));
	std::printf(g_failures ? "\n%d FAILED\n" : "\nAll passed.\n", g_failures);
	return g_failures ? 1 : 0;
}
