// minimoogplugintest: the machine's processor headless. MIDI notes and their pitch, legato (single
// triggering), the wheels, sleep (exact zeros once idle, waking on a note, sounding the same as a
// board that never slept), state round trips, every host rate, and the CPU it takes; the editor:
// every control on the panel moves its parameter, key or wheel (mouse and computer keyboard); the
// standalone app's EXT IN (OFF, PHONES, ON).
//   minimoogplugintest
//   minimoogplugintest --panel OUT.png [SCALE] [held] [off] [help] [rear] [cable] [host] [app] [--artwork PACK.svg | --artwork DIR]
//   (app: as the standalone app draws it, host there being your audio input in)
//   (DIR: a file per artwork place, maker / company / name .svg or .png, as artwork/minimoog/ holds them)
//     (draws the editor, no window, into a PNG; held: keys and wheels held, some switches moved)
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <chrono>
#include <algorithm>
#include <cmath>
#include <functional>
#include <ctime>
#include <cstdio>
#include <map>
#include <set>
#include <thread>
#include <vector>

namespace {

int g_failed = 0;
void check(bool ok, const char *what)
{
	std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		++g_failed;
}

struct Run {
	std::vector<float> out;
};

// Renders `seconds` in blocks of 256, with MIDI events (sample, message) at their samples.
std::vector<float> render(MinimoogProcessor &p, double rate, double seconds,
                          const std::vector<std::pair<int, juce::MidiMessage>> &events)
{
	const int n = int(seconds * rate), block = 256;
	std::vector<float> out(static_cast<size_t>(n));
	juce::AudioBuffer<float> buf(2, block);
	size_t e = 0;
	for (int s = 0; s < n; s += block) {
		const int len = std::min(block, n - s);
		juce::MidiBuffer midi;
		while (e < events.size() && events[e].first < s + len) {
			midi.addEvent(events[e].second, std::max(0, events[e].first - s));
			++e;
		}
		buf.setSize(2, len, false, false, true);
		buf.clear();
		p.processBlock(buf, midi);
		std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + len, out.begin() + s);
	}
	return out;
}

// As render(), with the host's audio routed to INPUT EXT. SIGNAL: source(sample) into both of the
// side-chain's channels (the buffer an instrument shares with its output), the bus turned on first.
std::vector<float> renderIn(MinimoogProcessor &p, double rate, double seconds, const std::vector<std::pair<int, juce::MidiMessage>> &events,
                            const std::function<float(int)> &source)
{
	const int n = int(seconds * rate), block = 256;
	std::vector<float> out(static_cast<size_t>(n));
	juce::AudioBuffer<float> buf(2, block);
	size_t e = 0;
	for (int s = 0; s < n; s += block) {
		const int len = std::min(block, n - s);
		juce::MidiBuffer midi;
		while (e < events.size() && events[e].first < s + len) {
			midi.addEvent(events[e].second, std::max(0, events[e].first - s));
			++e;
		}
		buf.setSize(2, len, false, false, true);
		for (int ch = 0; ch < 2; ++ch)
			for (int i = 0; i < len; ++i)
				buf.setSample(ch, i, source(s + i));
		p.processBlock(buf, midi);
		std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + len, out.begin() + s);
	}
	return out;
}

// The side-chain (INPUT EXT. SIGNAL) on or off, then prepared.
void routeInput(MinimoogProcessor &p, double rate, bool on)
{
	auto layout = p.getBusesLayout();
	layout.inputBuses.getReference(0) = on ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
	p.setBusesLayout(layout);
	p.setRateAndBufferSizeDetails(rate, 256);
	p.prepareToPlay(rate, 256);
}

// The fundamental of x[from, to) by autocorrelation, refined parabolically.
double pitchHz(const std::vector<float> &x, double rate, int from, int to)
{
	const int n = to - from;
	double best = 0;
	int lag = 0;
	for (int l = int(rate / 2000); l < int(rate / 30) && l < n / 2; ++l) {
		double c = 0, e1 = 0, e2 = 0;
		for (int i = 0; i < n - l; ++i) {
			c += double(x[size_t(from + i)]) * x[size_t(from + i + l)];
			e1 += double(x[size_t(from + i)]) * x[size_t(from + i)];
			e2 += double(x[size_t(from + i + l)]) * x[size_t(from + i + l)];
		}
		const double r = c / std::sqrt(e1 * e2 + 1e-30);
		if (r > best + 1e-9) {
			best = r;
			lag = l;
		}
		if (best > 0.9 && r < best - 0.2)
			break;
	}
	return lag > 0 ? rate / lag : 0;
}

// The process's CPU time (on Windows the time that passed).
double processSeconds() { return double(std::clock()) / CLOCKS_PER_SEC; }

double rms(const std::vector<float> &x, int from, int to)
{
	double s = 0;
	for (int i = from; i < to; ++i)
		s += double(x[size_t(i)]) * x[size_t(i)];
	return std::sqrt(s / std::max(1, to - from));
}

// The editor's view, from an editor.
minimoog::HardwareView *viewOf(juce::AudioProcessorEditor &ed)
{
	for (auto *child : ed.getChildren())
		if (auto *v = dynamic_cast<minimoog::HardwareView *>(child))
			return v;
	return nullptr;
}

const minimoog::HardwareView::Element *element(const char *id)
{
	for (const auto &e : minimoog::HardwareView::elements())
		if (e.id == id)
			return &e;
	return nullptr;
}

// A mouse event on the view at view mm `at` (pressed at `down`, mm).
juce::MouseEvent mouseAt(juce::Component &c, juce::Point<float> at, juce::Point<float> down, juce::ModifierKeys mods = {}, int clicks = 1)
{
	const float k = minimoog::HardwareView::kPxPerMm;
	const auto now = juce::Time::getCurrentTime();
	return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at * k, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &c,
	                        &c, now, down * k, now, clicks, at != down);
}

// A click (down and up) at view mm `at`.
void click(juce::Component &c, juce::Point<float> at, juce::ModifierKeys mods = {})
{
	c.mouseDown(mouseAt(c, at, at, mods));
	c.mouseUp(mouseAt(c, at, at, mods));
}

// A drag from `from` to `to` (view mm), released there.
void drag(juce::Component &c, juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = {})
{
	c.mouseDown(mouseAt(c, from, from, mods));
	for (int i = 1; i <= 8; ++i)
		c.mouseDrag(mouseAt(c, from + (to - from) * (float(i) / 8), from, mods));
	c.mouseUp(mouseAt(c, to, from, mods));
}

float value(MinimoogProcessor &p, const char *id) { return p.params().getParameter(id)->getValue(); }
int index(MinimoogProcessor &p, const char *id) { return dynamic_cast<juce::AudioParameterChoice *>(p.params().getParameter(id))->getIndex(); }

// The editor: the panel's controls against the processor's parameters, and each kind of control
// worked with the mouse and the computer keyboard.
void panelChecks(double rate)
{
	using View = minimoog::HardwareView;
	using Id = MinimoogProcessor::Id;
	MinimoogProcessor p;
	p.setPlayConfigDetails(0, 2, rate, 256);
	p.prepareToPlay(rate, 256);
	auto block = [&] { render(p, rate, 256 / rate, {}); };

	const auto &all = View::elements();
	int knobs = 0, rockers = 0, wheels = 0, keys = 0;
	std::map<juce::String, int> onPanel;
	std::set<int> keySet;
	bool mapped = true;
	for (const auto &e : all) {
		if (e.type == "jack" && e.paramId != nullptr) {
			onPanel[e.paramId]++;
		} else if (e.type == "knob" || e.type == "rocker") {
			(e.type == "knob" ? knobs : rockers)++;
			mapped = mapped && e.paramId != nullptr && p.params().getParameter(e.paramId) != nullptr;
			if (e.paramId != nullptr)
				onPanel[e.paramId]++;
		} else if (e.type == "wheel") {
			++wheels;
		} else if (e.type == "key") {
			++keys;
			keySet.insert(e.key);
		}
	}
	std::printf("    panel.json: %d elements, %d knobs, %d rockers, %d wheels, %d keys\n", int(all.size()), knobs, rockers, wheels, keys);
	check(all.size() == 383 && knobs == 27 && rockers == 16 && wheels == 2 && keys == 44, "the panel's 383 elements, every control among them");
	bool once = true;
	for (auto *param : p.getParameters())
		if (auto *withId = dynamic_cast<juce::AudioProcessorParameterWithID *>(param))
			once = once && onPanel[withId->paramID] == 1;
	check(mapped && once, "every knob and rocker moves a parameter, and every parameter has one control (the feedback cable: the PHONES jack)");
	check(int(keySet.size()) == 44 && *keySet.begin() == 0 && *keySet.rbegin() == 43, "the keys are the board's 44, low F to top C");
	const auto layout = View::layoutMismatch();
	if (layout.isNotEmpty())
		std::printf("    %s\n", layout.toRawUTF8());
	check(layout.isEmpty(), "the view places the panel over the deck as panel.json's frames.placement says");

	p.params().state.setProperty("scale", 0.75, nullptr);
	check(p.hasEditor(), "it has an editor");
	std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
	check(ed->getWidth() == juce::roundToInt(View::kWidth * 0.75) && std::abs(ed->getHeight() - View::kHeight * 0.75) <= 1, "the editor opens at its saved scale");
	auto *v = viewOf(*ed);
	if (v == nullptr) {
		check(false, "the editor holds the hardware view");
		return;
	}
	auto at = [](const char *id) { return element(id)->centre; };

	// rockers toggle
	const bool on2 = value(p, Id::on2) >= 0.5f;
	click(*v, at("sw_mix_osc2"));
	const bool after1 = value(p, Id::on2) >= 0.5f;
	click(*v, at("sw_mix_osc2"));
	check(after1 != on2 && (value(p, Id::on2) >= 0.5f) == on2, "a rocker (OSCILLATOR-2 ON) toggles on a click");
	click(*v, at("sw_noise_color"));
	check(index(p, Id::noise) == 1, "WHITE/PINK switches the noise to pink");
	click(*v, at("sw_noise_color"));

	// knobs drag (up = clockwise), double-click resets
	const float cutoff = value(p, Id::cutoff);
	drag(*v, at("knob_cutoff"), at("knob_cutoff").translated(0, -50 / View::kPxPerMm));
	const float dragged = value(p, Id::cutoff);
	v->mouseDoubleClick(mouseAt(*v, at("knob_cutoff"), at("knob_cutoff"), {}, 2));
	std::printf("    CUTOFF dragged 50 px up: %.3f -> %.3f\n", cutoff, dragged);
	check(std::abs(dragged - cutoff - 0.2f) < 0.01f && value(p, Id::cutoff) == cutoff, "a knob drags (50 px: a fifth of its turn) and resets on a double-click");

	// the RANGE and WAVEFORM switches: a click steps, a drag turns to the detent at the mouse
	const int range1 = index(p, Id::range1);
	click(*v, at("knob_osc1_range"));
	const int stepped = index(p, Id::range1);
	drag(*v, at("knob_osc1_range"), at("knob_osc1_range") + juce::Point<float>(std::sin(-1.31f), -std::cos(-1.31f)) * 12.0f);
	const int toLo = index(p, Id::range1);
	drag(*v, at("knob_osc3_wave"), at("knob_osc3_wave") + juce::Point<float>(std::sin(1.31f), -std::cos(1.31f)) * 12.0f);
	check(stepped == (range1 + 1) % 6 && toLo == 0 && index(p, Id::wave3) == 5, "RANGE steps on a click and turns to LO; WAVEFORM turns to its last detent");

	// keys play while held
	const int c3 = 48 - 41;
	const auto *keyC3 = element("key_C3");
	v->mouseDown(mouseAt(*v, keyC3->centre.translated(0, 30), keyC3->centre.translated(0, 30)));
	block();
	const bool down = p.snapshot().keys[size_t(c3)];
	v->mouseUp(mouseAt(*v, keyC3->centre.translated(0, 30), keyC3->centre.translated(0, 30)));
	block();
	check(down && !p.snapshot().keys[size_t(c3)], "a key plays while the mouse holds it");
	const auto *keyCs3 = element("key_Cs3");
	click(*v, keyCs3->centre, juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier | juce::ModifierKeys::popupMenuClickModifier));
	block();
	const bool latched = p.snapshot().keys[size_t(c3 + 1)];
	click(*v, keyCs3->centre);
	block();
	check(latched && !p.snapshot().keys[size_t(c3 + 1)], "a right-click holds a (black) key until it is clicked again");

	// wheels roll and stay; a double-click hands them back to MIDI
	const auto *pitch = element("wheel_pitch");
	const float travel = float(pitch->v["travel"]["bottom_y"]) - float(pitch->v["travel"]["top_y"]);
	drag(*v, pitch->centre, pitch->centre.translated(0, -travel * 0.25f));
	const auto *mod = element("wheel_mod");
	drag(*v, mod->centre, mod->centre.translated(0, -travel * 0.4f));
	block();
	const auto s = p.snapshot();
	std::printf("    PITCH rolled a quarter up: %.3f, MOD. 0.4 up: %.3f\n", s.pitchWheel, s.modWheel);
	check(std::abs(s.pitchWheel - 0.75) < 0.01 && std::abs(s.modWheel - 0.4) < 0.01, "the wheels roll with the mouse and stay where they are left");
	drag(*v, pitch->centre, pitch->centre.translated(0, travel * 0.24f)); // 0.75 -> 0.51: the detent
	block();
	const double nearDetent = p.snapshot().pitchWheel;
	v->mouseDoubleClick(mouseAt(*v, pitch->centre, pitch->centre, {}, 2));
	v->mouseDoubleClick(mouseAt(*v, mod->centre, mod->centre, {}, 2));
	{
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 64), 0);
		juce::AudioBuffer<float> buf(2, 256);
		p.processBlock(buf, midi);
	}
	check(nearDetent == 0.5 && p.snapshot().pitchWheel == 0.5 && std::abs(p.snapshot().modWheel - 64 / 127.0) < 1e-6,
	      "PITCH's detent catches it at the centre; a double-click hands the wheels back to MIDI");

	// the computer keyboard: A is C4 at the start, Z/X move the octave; Space goes to the host
	v->keyPressed(juce::KeyPress('A', {}, 'a'));
	block();
	const bool c4 = p.snapshot().keys[size_t(60 - 41)];
	v->keyStateChanged(false); // the key is up (nothing is held on a headless keyboard)
	block();
	v->keyPressed(juce::KeyPress('Z', {}, 'z'));
	v->keyPressed(juce::KeyPress('K', {}, 'k'));
	block();
	const bool c4low = p.snapshot().keys[size_t(60 - 41)];
	v->keyStateChanged(false);
	v->keyPressed(juce::KeyPress('X', {}, 'x'));
	check(c4 && c4low && !v->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)), "the computer keyboard plays the keys (A = C4, Z: an octave down to K = C4); Space is left to the host");

	// POWER
	click(*v, at("sw_power"));
	const bool off = value(p, Id::power) < 0.5f;
	click(*v, at("sw_power"));
	check(off && value(p, Id::power) >= 0.5f, "POWER switches off and on");

	// the feedback cable: PHONES on the front, or EXT IN in the bar
	click(*v, at("jack_phones"));
	const bool in = value(p, Id::phonesToExt) >= 0.5f;
	click(*v, v->extInPill());
	const bool out = value(p, Id::phonesToExt) < 0.5f;
	click(*v, v->extInPill());
	const bool inAgain = value(p, Id::phonesToExt) >= 0.5f;
	click(*v, at("jack_phones"));
	check(in && out && inAgain && value(p, Id::phonesToExt) < 0.5f,
	      "a click on PHONES, or on EXT IN in the bar, plugs the feedback cable in or pulls it out");

	// REAR in the bar turns it round; INPUT EXT. SIGNAL there switches the same way, the rear's other
	// jacks take nothing
	click(*v, v->rearPill());
	const bool rear = v->rearShown();
	click(*v, View::rearJackCentre("main_low"));
	const bool lowNothing = value(p, Id::phonesToExt) < 0.5f;
	click(*v, View::rearJackCentre("ext_signal"));
	const bool rearIn = value(p, Id::phonesToExt) >= 0.5f;
	click(*v, View::rearJackCentre("ext_signal"));
	const bool rearOut = value(p, Id::phonesToExt) < 0.5f;
	click(*v, v->rearPill());
	check(rear && lowNothing && rearIn && rearOut && !v->rearShown() && View::rearJackCentre("ext_signal").x > 0,
	      "REAR turns it round and back; a click on INPUT EXT. SIGNAL there plugs in the cable from PHONES or pulls it out, the other jacks take nothing");

	// the DAW's cable (EXT IN lit, REAR's blue cable): the bus on alone doesn't put it in (AU hosts
	// keep it on with nothing routed); sound does, and it stays through silence until the bus goes
	// off. EXT IN puts the cable from PHONES in instead, and back.
	routeInput(p, rate, true);
	block();
	const bool silentOut = !p.sideChainIn();
	renderIn(p, rate, 256 / rate, {}, [](int i) { return 0.1f * std::sin(float(i) * 0.05f); });
	const bool routed = p.sideChainIn();
	block();
	const bool held = p.sideChainIn();
	click(*v, v->extInPill());
	const bool cableOver = value(p, Id::phonesToExt) >= 0.5f;
	click(*v, v->extInPill());
	routeInput(p, rate, false);
	block();
	check(silentOut && routed && held && cableOver && value(p, Id::phonesToExt) < 0.5f && !p.sideChainIn(),
	      "the side-chain on with nothing coming in: no DAW cable; sound puts it in, held through silence, the bus off takes it out; EXT IN "
	      "plugs in the cable from PHONES instead, and pulls it out again");
}

// The standalone app (lemus::StandaloneInputUser): EXT IN clicks through OFF (nothing in INPUT EXT.
// SIGNAL), PHONES (the owners' cable) and ON (your audio input); OFF and PHONES sound as a DAW's
// with the side-chain off, sample for sample.
void standaloneChecks(double rate)
{
	using View = minimoog::HardwareView;
	using Id = MinimoogProcessor::Id;
	{
		MinimoogProcessor d;
		check(!d.standalone(), "in a DAW: no switch (EXT IN is the DAW sidechain or PHONES, as above)");
	}
	MinimoogProcessor a;
	int asks = 0;
	bool want = false;
	// the app: the input opened or closed at once, the bus with it (host/StandaloneInput)
	a.connectStandaloneInput([&](bool on) {
		++asks, want = on;
		a.standaloneInputChanged(on);
		routeInput(a, rate, on);
	});
	routeInput(a, rate, false);
	std::unique_ptr<juce::AudioProcessorEditor> ed(a.createEditor());
	auto *v = viewOf(*ed);
	v->timerCallbackForTests();
	auto phones = [&] { return value(a, Id::phonesToExt) >= 0.5f; };
	check(a.standalone() && !phones() && !a.standaloneInputOn() && asks == 0, "standalone: EXT IN starts OFF, nothing in INPUT EXT. SIGNAL");
	click(*v, v->extInPill());
	const bool p1 = phones() && asks == 0;
	click(*v, v->extInPill());
	const bool on = !phones() && asks == 1 && want && a.standaloneInputOn();
	click(*v, v->extInPill());
	check(p1 && on && asks == 2 && !want && !a.standaloneInputOn() && !phones(),
	      "a click on EXT IN: PHONES (the cable from PHONES), then ON (asks the app for its audio input), then OFF (closes it)");
	click(*v, v->extInPill());
	click(*v, v->extInPill()); // ON
	click(*v, element("jack_phones")->centre);
	const bool swapped = phones() && !a.standaloneInputOn() && asks == 4;
	click(*v, element("jack_phones")->centre);
	check(swapped && !phones() && !a.standaloneInputOn(), "ON, a click on PHONES plugs its cable in for your audio input; another pulls it out: OFF");
	v->showRear(true);
	click(*v, View::rearJackCentre("ext_signal"));
	const bool r1 = phones();
	click(*v, View::rearJackCentre("ext_signal"));
	const bool r2 = !phones() && a.standaloneInputOn();
	click(*v, View::rearJackCentre("ext_signal"));
	check(r1 && r2 && !phones() && !a.standaloneInputOn(), "INPUT EXT. SIGNAL on the rear steps the same way: PHONES, ON, OFF");
	v->showRear(false);
	click(*v, v->extInPill()); // PHONES
	a.standaloneInputChanged(true); // an input picked in Options
	v->timerCallbackForTests();
	check(!phones() && a.standaloneInputOn(), "an input picked in Options is ON: the cable from PHONES comes out for it");
	a.standaloneInputChanged(false);
	routeInput(a, rate, false);
	v->timerCallbackForTests();

	// OFF and PHONES as a DAW's with the side-chain off, sample for sample; ON plays the input
	MinimoogProcessor::fixedSeeds(true);
	const std::vector<std::pair<int, juce::MidiMessage>> note{{int(0.05 * rate), juce::MidiMessage::noteOn(1, 60, 1.0f)},
	                                                          {int(0.4 * rate), juce::MidiMessage::noteOff(1, 60)}};
	for (int cable = 0; cable < 2; ++cable) {
		MinimoogProcessor d, s;
		bool open = false;
		s.connectStandaloneInput([&](bool o) { open = o; });
		std::unique_ptr<juce::AudioProcessorEditor> se(s.createEditor());
		for (auto *p : {&d, &s}) {
			routeInput(*p, rate, false);
			p->params().getParameter(Id::onExt)->setValueNotifyingHost(1.0f);
			p->params().getParameter(Id::phonesToExt)->setValueNotifyingHost(float(cable));
		}
		viewOf(*se)->timerCallbackForTests();
		const auto daw = render(d, rate, 0.5, note), app = render(s, rate, 0.5, note);
		float peak = 0;
		for (float x : app)
			peak = std::max(peak, std::abs(x));
		check(daw == app && peak > 0.01f && !open, cable ? "PHONES: sample for sample as in a DAW with the side-chain off, the cable from PHONES in"
		                                                 : "OFF: sample for sample as in a DAW with the side-chain off");
	}
	MinimoogProcessor::fixedSeeds(false);
	MinimoogProcessor s;
	s.connectStandaloneInput([&](bool o) { s.standaloneInputChanged(o); });
	routeInput(s, rate, true);
	s.standaloneInputChanged(true);
	s.params().getParameter(Id::onExt)->setValueNotifyingHost(1.0f);
	s.params().getParameter(Id::volExt)->setValueNotifyingHost(1.0f);
	for (const char *osc : {Id::on1, Id::on2, Id::on3})
		s.params().getParameter(osc)->setValueNotifyingHost(0.0f);
	const auto sine = [rate](int i) { return 0.3f * float(std::sin(6.283185307179586 * 220.0 * i / rate)); };
	const auto played = renderIn(s, rate, 0.5, note, sine);
	double sum = 0;
	for (int i = int(0.1 * rate); i < int(0.35 * rate); ++i)
		sum += double(played[size_t(i)]) * played[size_t(i)];
	const double db = 10 * std::log10(sum / (0.25 * rate) + 1e-30);
	std::printf("    ON, a 220 Hz sine in, the oscillators off, a key held: %.1f dB\n", db);
	check(db > -40, "ON: your audio input plays through the filter");
}

// --panel: the editor drawn into a PNG at SCALE (no window).
int panelShot(const char *path, float scale, bool held, bool off, bool help, bool rear, bool cable, bool host, bool app, const char *artworkPath)
{
	const auto spec = MinimoogProcessor::artworkSpec();
	lemus::RomSet roms;
	if (artworkPath != nullptr) {
		const auto at = juce::File::getCurrentWorkingDirectory().getChildFile(artworkPath);
		if (at.isDirectory()) {
			for (const auto &place : spec.places)
				for (const char *ext : {".svg", ".png"}) {
					juce::MemoryBlock data; // loadFileAsData appends
					if (at.getChildFile(place.id + ext).loadFileAsData(data))
						roms.add(lemus::ArtworkSpec::key(place.id), data);
				}
		} else if (juce::MemoryBlock data; at.loadFileAsData(data)) {
			roms.add(spec.name, data);
		}
	}
	MinimoogProcessor p(lemus::Artwork::load(roms, spec));
	if (artworkPath != nullptr)
		std::printf("artwork: %d marks\n", int(p.artwork().marks().size()));
	const double rate = 48000;
	routeInput(p, rate, host); // host: the side-chain routed, the host's audio in INPUT EXT. SIGNAL
	if (app) { // the standalone app: host is your audio input, ON
		p.connectStandaloneInput([&](bool on) { p.standaloneInputChanged(on); });
		p.standaloneInputChanged(host);
	}
	if (held) {
		using Id = MinimoogProcessor::Id;
		for (int k : {7, 14, 18})
			p.setKey(k, true);
		p.setPitchWheel(0.8);
		p.setModWheel(0.35);
		for (const char *id : {Id::on2, Id::on3, Id::kbd1, Id::glideOn, Id::a440})
			p.params().getParameter(id)->setValueNotifyingHost(1.0f);
		p.params().getParameter(Id::range2)->setValueNotifyingHost(0.4f);
		p.params().getParameter(Id::wave2)->setValueNotifyingHost(1.0f);
		p.params().getParameter(Id::emphasis)->setValueNotifyingHost(0.65f);
		p.params().getParameter(Id::noise)->setValueNotifyingHost(1.0f);
	}
	if (off)
		p.params().getParameter(MinimoogProcessor::Id::power)->setValueNotifyingHost(0.0f);
	if (cable)
		p.params().getParameter(MinimoogProcessor::Id::phonesToExt)->setValueNotifyingHost(1.0f);
	if (host) // sound coming in: the DAW's cable in
		renderIn(p, rate, 0.05, {}, [](int i) { return 0.1f * std::sin(float(i) * 0.05f); });
	else
		render(p, rate, 0.05, {});
	std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
	if (auto *v = viewOf(*ed)) { // (it took the processor's snapshot as it opened)
		v->showHelp(help);
		v->showRear(rear);
	}
	const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
	juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(path);
	out.deleteFile();
	juce::FileOutputStream os(out);
	juce::PNGImageFormat png;
	return png.writeImageToStream(img, os) ? 0 : 1;
}

} // namespace

int main(int argc, char **argv)
{
	juce::ScopedJuceInitialiser_GUI init;
	if (argc > 2 && juce::String(argv[1]) == "--panel") {
		const char *artwork = nullptr;
		bool held = false, off = false, help = false, rear = false, cable = false, host = false, app = false;
		float scale = 1.0f;
		for (int a = 3; a < argc; ++a) {
			const juce::String s(argv[a]);
			if (s == "--artwork" && a + 1 < argc)
				artwork = argv[++a];
			else if (s == "held")
				held = true;
			else if (s == "off")
				off = true;
			else if (s == "help")
				help = true;
			else if (s == "rear")
				rear = true;
			else if (s == "cable")
				cable = true;
			else if (s == "host")
				host = true;
			else if (s == "app")
				app = true;
			else
				scale = s.getFloatValue();
		}
		return panelShot(argv[2], scale > 0 ? scale : 1.0f, held, off, help, rear, cable, host, app, artwork);
	}
	const double rate = 48000;

	std::printf("\nPower\n");
	{
		// a new instance (a plugin load, a session's) is a unit that has been on a while: no thump,
		// the pitch right at once, as the other machines load warm
		MinimoogProcessor p;
		p.setPlayConfigDetails(0, 2, rate, 256);
		p.prepareToPlay(rate, 256);
		const auto quiet = render(p, rate, 0.5, {});
		float peak = 0;
		for (float x : quiet)
			peak = std::max(peak, std::abs(x));
		const auto out = render(p, rate, 1.0, {{100, juce::MidiMessage::noteOn(1, 69, 1.0f)}});
		const double early = pitchHz(out, rate, int(0.05 * rate), int(0.08 * rate));
		std::printf("    a new instance: peak %.5f of full scale in its first 0.5 s; A4 50 ms after the key %.1f Hz\n", peak, early);
		check(peak < 0.001f, "a new instance starts warm: no thump");
		check(std::abs(1200 * std::log2(early / 440.0)) < 50, "and plays in tune at once");

		// the POWER rocker off and on is a power-on: the filter board's capacitors charge (a thump),
		// the oscillators stall until the -5 V reference passes -4 V, then their pitch comes in
		MinimoogProcessor q;
		q.setPlayConfigDetails(0, 2, rate, 256);
		q.prepareToPlay(rate, 256);
		render(q, rate, 0.1, {});
		q.params().getParameter(MinimoogProcessor::Id::power)->setValueNotifyingHost(0.0f);
		render(q, rate, 0.1, {});
		q.params().getParameter(MinimoogProcessor::Id::power)->setValueNotifyingHost(1.0f);
		const auto boot = render(q, rate, 3.0, {{100, juce::MidiMessage::noteOn(1, 69, 1.0f)}});
		float thump = 0;
		for (int i = 0; i < int(0.1 * rate); ++i)
			thump = std::max(thump, std::abs(boot[size_t(i)]));
		const double booting = pitchHz(boot, rate, int(0.50 * rate), int(0.53 * rate)), late = pitchHz(boot, rate, int(2.5 * rate), int(2.9 * rate));
		std::printf("    POWER off and on: thump %.3f of full scale; A4 at 0.5 s %.1f Hz, at 2.7 s %.2f Hz\n", thump, booting, late);
		check(thump > 0.01f, "switching on with POWER thumps");
		check(booting < late * 0.9 && std::abs(1200 * std::log2(late / 440.0)) < 50, "the pitch comes in as the -5 V reference charges");
		// POWER off a while: the power-on's operating points are worked out on the cold-start thread
		// meanwhile, not in the power-on's block; off for one block, on the audio thread (or waited
		// for). The same to the bit either way.
		{
			MinimoogProcessor::fixedSeeds(true);
			auto cycle = [&](bool longOff, int &prepared) {
				MinimoogProcessor c;
				c.setPlayConfigDetails(0, 2, rate, 256);
				c.prepareToPlay(rate, 256);
				render(c, rate, 0.2, {{100, juce::MidiMessage::noteOn(1, 57, 1.0f)}});
				c.params().getParameter(MinimoogProcessor::Id::power)->setValueNotifyingHost(0.0f);
				render(c, rate, longOff ? 0.1 : 256 / rate, {});
				if (longOff) // the thread's time (about 10 ms of work)
					std::this_thread::sleep_for(std::chrono::milliseconds(100));
				c.params().getParameter(MinimoogProcessor::Id::power)->setValueNotifyingHost(1.0f);
				auto out = render(c, rate, 1.0, {{4800, juce::MidiMessage::noteOn(1, 69, 1.0f)}});
				prepared = c.preparedPowerOns();
				return out;
			};
			int preparedLong = 0, preparedShort = 0;
			const auto slow = cycle(true, preparedLong), quick = cycle(false, preparedShort);
			MinimoogProcessor::fixedSeeds(false);
			std::printf("    POWER off 0.1 s: %s; off one block: %s\n", preparedLong ? "operating points from the cold-start thread" : "on the audio thread",
			            preparedShort ? "from the thread (waited for)" : "on the audio thread");
			check(preparedLong == 1, "POWER off a while: the power-on's operating points come from the cold-start thread");
			check(slow == quick, "and the power-on is the same to the bit as one worked out on the audio thread");
		}
		MinimoogProcessor r;
		r.setPlayConfigDetails(0, 2, rate, 256);
		r.prepareToPlay(rate, 256);
		r.params().getParameter(MinimoogProcessor::Id::power)->setValueNotifyingHost(0.0f);
		render(r, rate, 0.1, {});
		r.params().getParameter(MinimoogProcessor::Id::power)->setValueNotifyingHost(1.0f);
		render(r, rate, 1.0, {});
		check(!r.asleep(), "no sleep in the first second after switching on");
		render(r, rate, 2.0, {});
		check(r.asleep(), "asleep once settled");
	}

	// the unit warmed up (a new instance starts warm; kept for the hiss and drift to run a while)
	auto warmUp = [&](MinimoogProcessor &p, double r) { render(p, r, 2.5, {}); };

	std::printf("\nNotes\n");
	{
		MinimoogProcessor p;
		p.setPlayConfigDetails(0, 2, rate, 256);
		p.prepareToPlay(rate, 256);
		warmUp(p, rate);
		const auto out = render(p, rate, 1.5, {{4800, juce::MidiMessage::noteOn(1, 69, 1.0f)}, {48000, juce::MidiMessage::noteOff(1, 69)}});
		const double hz = pitchHz(out, rate, 24000, 40000);
		std::printf("    A4 (MIDI 69) at 8': %.2f Hz\n", hz);
		check(std::abs(1200 * std::log2(hz / 440.0)) < 50, "MIDI 69 plays near 440 Hz at 8'");
		check(rms(out, 24000, 40000) > 1e-3, "a held note sounds");
		check(rms(out, 70000, 72000) < rms(out, 24000, 40000) * 0.01, "the release falls 40 dB within 0.5 s (DECAY off)");
	}
	{
		// 12.4 hours in at 48 kHz: the board's samples pass 2^31, where the count ended on Windows (a long) and no key
		// sounded for the 12 hours after. A held note runs it past, then another.
		MinimoogProcessor p;
		p.setPlayConfigDetails(0, 2, rate, 256);
		p.prepareToPlay(rate, 256);
		p.board().setSampleCount((int64_t(1) << 31) - 4800);
		const auto out = render(p, rate, 1.5, {{100, juce::MidiMessage::noteOn(1, 60, 1.0f)}, {9600, juce::MidiMessage::noteOff(1, 60)},
		                                       {36000, juce::MidiMessage::noteOn(1, 69, 1.0f)}});
		check(rms(out, 34000, 36000) < 1e-3 && rms(out, 48000, 70000) > 1e-3, "a note stops and the next sounds with the board 2^31 samples in");
	}

	std::printf("\nSleep\n");
	{
		// no HISS or DRIFT setting: the circuits' own noise and the oscillators' drift are always on,
		// as on the unit
		MinimoogProcessor p;
		check(p.params().getParameter("hiss") == nullptr && p.params().getParameter("drift") == nullptr,
		      "no HISS or DRIFT setting: the hiss and the drift are always there");
		// a session saved by a version with them off loads with them, and doesn't carry the settings on
		MinimoogProcessor a;
		juce::MemoryBlock m;
		a.getStateInformation(m);
		auto xml = juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize()));
		for (const char *id : {"hiss", "drift"}) {
			auto *old = xml->createNewChildElement("PARAM");
			old->setAttribute("id", id);
			old->setAttribute("value", 0.0);
		}
		juce::MemoryBlock oldState;
		juce::AudioProcessor::copyXmlToBinary(*xml, oldState);
		p.setStateInformation(oldState.getData(), int(oldState.getSize()));
		p.setPlayConfigDetails(0, 2, rate, 256);
		p.prepareToPlay(rate, 256);
		render(p, rate, 0.1, {});
		juce::MemoryBlock saved;
		p.getStateInformation(saved);
		const auto again = juce::AudioProcessor::getXmlFromBinary(saved.getData(), int(saved.getSize()));
		bool carried = false;
		for (auto *e : again->getChildIterator())
			carried = carried || e->getStringAttribute("id") == "hiss" || e->getStringAttribute("id") == "drift";
		check(p.board().controls().hiss && p.board().controls().drift && !carried,
		      "a session saved with HISS and DRIFT off: both on, the settings not saved again");
	}
	{
		// asleep, the floor's hiss runs on at the level the board gave
		MinimoogProcessor p;
		p.setPlayConfigDetails(0, 2, rate, 256);
		p.prepareToPlay(rate, 256);
		p.params().getParameter(MinimoogProcessor::Id::volume)->setValueNotifyingHost(1.0f);
		const auto out = render(p, rate, 4.0, {{4800, juce::MidiMessage::noteOn(1, 60, 1.0f)}, {24000, juce::MidiMessage::noteOff(1, 60)}});
		const double awake = rms(out, int(2.3 * rate), int(2.35 * rate)), asleep = rms(out, int(3.6 * rate), int(4.0 * rate));
		std::printf("    floor at VOLUME 10: %.1f dBFS awake, %.1f dBFS asleep\n", 20 * std::log10(awake + 1e-30), 20 * std::log10(asleep + 1e-30));
		check(p.asleep() && p.sleepHissLevel() > 0, "idle after a note: asleep, hissing");
		// the closed floor, about 67 uV at HIGH OUTPUT
		const double v = asleep * minimoog::Board::kVoltsFullScale;
		check(asleep > 0 && std::abs(20 * std::log10(asleep / p.sleepHissLevel())) < 0.5 && v > 30e-6 && v < 120e-6,
		      "asleep: the hiss at the floor (about -98 dBFS at VOLUME 10)");
		// asleep, the drift goes on (a unit left a while comes back where its wander took it)
		const double before = p.board().signal("drift");
		render(p, rate, 20.0, {});
		const double after = p.board().signal("drift");
		std::printf("    the drift's common offset: %+.3f cents asleep, %+.3f after 20 s more\n", before, after);
		check(p.asleep() && before != after, "asleep, the drift goes on");
		const auto woken = render(p, rate, 0.5, {{100, juce::MidiMessage::noteOn(1, 60, 1.0f)}});
		check(!p.asleep() && rms(woken, 4800, 24000) > 1e-3, "a note wakes it");
	}
	{
		// each instance its own unit: its own hiss and drift; MinimoogProcessor::fixedSeeds for tools
		MinimoogProcessor a, b;
		for (auto *q : {&a, &b}) {
			q->setPlayConfigDetails(0, 2, rate, 256);
			q->prepareToPlay(rate, 256);
		}
		const auto oa = render(a, rate, 1.0, {{100, juce::MidiMessage::noteOn(1, 60, 1.0f)}});
		const auto ob = render(b, rate, 1.0, {{100, juce::MidiMessage::noteOn(1, 60, 1.0f)}});
		check(oa != ob && rms(oa, 4800, 48000) > 1e-3 && rms(ob, 4800, 48000) > 1e-3, "two instances hiss and wander apart: each its own unit");
		MinimoogProcessor::fixedSeeds(true);
		MinimoogProcessor c, d;
		MinimoogProcessor::fixedSeeds(false);
		for (auto *q : {&c, &d}) {
			q->setPlayConfigDetails(0, 2, rate, 256);
			q->prepareToPlay(rate, 256);
		}
		check(render(c, rate, 1.0, {{100, juce::MidiMessage::noteOn(1, 60, 1.0f)}}) ==
		          render(d, rate, 1.0, {{100, juce::MidiMessage::noteOn(1, 60, 1.0f)}}),
		      "fixedSeeds (the tools): two instances alike, sample for sample");
	}

	std::printf("\nBroken MIDI\n");
	{
		// From the DAW (card #282): a raw note cut short, or with a data byte over 127. None plays and none lets go of a
		// note: sample for sample as without them. A note byte over 127 wrote past the 128 notes of m_midiHeld.
		using Events = std::vector<std::pair<int, juce::MidiMessage>>;
		const auto raw = [&](double t, std::vector<uint8_t> bytes) { return std::pair<int, juce::MidiMessage>{int(t * rate), juce::MidiMessage(bytes.data(), int(bytes.size()))}; };
		const Events without{{int(0.1 * rate), juce::MidiMessage::noteOn(1, 60, 1.0f)}, {int(0.8 * rate), juce::MidiMessage::noteOff(1, 60)}};
		Events with = without;
		for (const auto &e : {raw(0.05, {0x90, 0x80 | 72, 100}), raw(0.05, {0x90, 72, 0x80 | 100}), raw(0.05, {0x90}), raw(0.05, {0x90, 72}),
		                      raw(0.3, {0x80, 0x80 | 60, 0}), raw(0.3, {0x80}), raw(0.3, {0x80, 60})})
			with.push_back(e);
		std::stable_sort(with.begin(), with.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
		MinimoogProcessor::fixedSeeds(true);
		MinimoogProcessor a, b;
		MinimoogProcessor::fixedSeeds(false);
		for (auto *q : {&a, &b}) {
			q->setPlayConfigDetails(0, 2, rate, 256);
			q->prepareToPlay(rate, 256);
		}
		check(render(a, rate, 1.0, with) == render(b, rate, 1.0, without), "notes cut short or with a byte over 127 change nothing: sample for sample as without them");
	}

	std::printf("\nINPUT EXT. SIGNAL\n");
	{
		// INPUT EXT. SIGNAL as the host's sidechain: off until the host routes something to it
		MinimoogProcessor p;
		const auto *bus = p.getBus(true, 0);
		auto layout = p.getBusesLayout();
		bool mono = false, stereo = false, surround = false;
		for (auto [set, flag] : {std::pair{juce::AudioChannelSet::mono(), &mono}, std::pair{juce::AudioChannelSet::stereo(), &stereo},
		                         std::pair{juce::AudioChannelSet::create5point1(), &surround}}) {
			auto l = layout;
			l.inputBuses.getReference(0) = set;
			*flag = p.checkBusesLayoutSupported(l);
		}
		check(p.getBusCount(true) == 1 && bus->getName() == "INPUT EXT. SIGNAL" && !bus->isEnabledByDefault() && !bus->isEnabled() && mono && stereo &&
		          !surround,
		      "one input, INPUT EXT. SIGNAL: a side-chain, off by default, mono or stereo");
	}
	{
		// a held note with the oscillators off and the MIXER's EXT on: the host's sine through the
		// pre-amplifier, the filter and the VCA; EXT off, next to nothing; the cable in, the cable wins
		MinimoogProcessor::fixedSeeds(true);
		auto make = [&](bool routed, bool ext, bool cable) {
			auto p = std::make_unique<MinimoogProcessor>();
			routeInput(*p, rate, routed);
			auto set = [&](const char *id, float v) { p->params().getParameter(id)->setValueNotifyingHost(v); };
			set(MinimoogProcessor::Id::on1, 0);
			set(MinimoogProcessor::Id::onExt, ext ? 1.0f : 0.0f);
			set(MinimoogProcessor::Id::volExt, 0.3f);
			set(MinimoogProcessor::Id::cutoff, 1.0f);
			set(MinimoogProcessor::Id::phonesToExt, cable ? 1.0f : 0.0f);
			return p;
		};
		const std::vector<std::pair<int, juce::MidiMessage>> held{{100, juce::MidiMessage::noteOn(1, 48, 1.0f)}};
		auto sine = [&](int i) { return float(0.25 * std::sin(6.283185307179586 * 220.0 * i / rate)); };
		auto silence = [](int) { return 0.0f; };
		auto a = make(true, true, false), b = make(true, false, false), c = make(false, true, false), d = make(false, true, false);
		auto e = make(true, true, true), f = make(true, true, true);
		const auto through = renderIn(*a, rate, 1.0, held, sine), extOff = renderIn(*b, rate, 1.0, held, sine);
		const auto busOff = renderIn(*c, rate, 1.0, held, sine), busOffQuiet = renderIn(*d, rate, 1.0, held, silence);
		const auto cable = renderIn(*e, rate, 1.0, held, sine), cableQuiet = renderIn(*f, rate, 1.0, held, silence);
		MinimoogProcessor::fixedSeeds(false);
		const double hz = pitchHz(through, rate, 24000, 48000), lv = rms(through, 24000, 48000), off = rms(extOff, 24000, 48000);
		std::printf("    a 220 Hz sine at -12 dBFS, EXTERNAL INPUT VOLUME 3: %.1f Hz at %.1f dBFS; the MIXER's EXT off: %.1f dBFS\n", hz,
		            20 * std::log10(lv + 1e-30), 20 * std::log10(off + 1e-30));
		check(std::abs(hz - 220) < 1 && lv > 1e-2, "the host's audio through the pre-amplifier, the MIXER's EXT, the filter and the VCA");
		check(off < lv * 1e-3, "the MIXER's EXT off: next to nothing of it");
		check(busOff == busOffQuiet, "the side-chain off: whatever the buffer holds is ignored");
		check(cable == cableQuiet && rms(cable, 24000, 48000) > 1e-4, "the PHONES cable in: the cable wins, the host's audio unheard");
	}
	{
		// sleep: a routed input that is silent lets the board sleep; audio coming in wakes it and keeps
		// it awake with no key down (the OVERLOAD lamp lights at 0 dBFS, EXTERNAL INPUT VOLUME 10)
		MinimoogProcessor p;
		routeInput(p, rate, true);
		p.params().getParameter(MinimoogProcessor::Id::volExt)->setValueNotifyingHost(1.0f);
		renderIn(p, rate, 1.0, {}, [](int) { return 0.0f; });
		const bool slept = p.asleep();
		renderIn(p, rate, 0.5, {}, [&](int i) { return float(std::sin(6.283185307179586 * 220.0 * i / rate)); });
		const bool awake = !p.asleep(), lamp = p.snapshot().overload;
		renderIn(p, rate, 1.0, {}, [](int) { return 0.0f; });
		check(slept && awake && lamp && p.asleep(), "routed but silent: asleep; audio coming in wakes it (the OVERLOAD lamp lit), silence again: asleep");
	}

	std::printf("\nReadouts\n");
	{
		// a knob read off its printed dial shows two decimals (0-10, -5..+5, -7..+7)
		MinimoogProcessor p;
		auto text = [&](const char *id, float v) { return p.params().getParameter(id)->getText(v, 32); };
		std::printf("    VOLUME %s, CUTOFF %s, OSC. 2 FREQUENCY %s\n", text(MinimoogProcessor::Id::volume, 0.735f).toRawUTF8(),
		            text(MinimoogProcessor::Id::cutoff, 0.2f).toRawUTF8(), text(MinimoogProcessor::Id::freq2, 0.6f).toRawUTF8());
		check(text(MinimoogProcessor::Id::volume, 0.735f) == "7.35" && text(MinimoogProcessor::Id::cutoff, 0.2f) == "-3.00" &&
		          text(MinimoogProcessor::Id::freq2, 0.6f) == "1.40",
		      "dial readouts show two decimals, centre-zero ones signed");
		// typed text is read on the dial's scale, not as the 0-1 value: "5.00" -> value -> "5.00"
		auto back = [&](const char *id, const char *t) {
			auto *q = p.params().getParameter(id);
			return q->getText(q->getValueForText(t), 32);
		};
		check(back(MinimoogProcessor::Id::volume, "5.00") == "5.00" && back(MinimoogProcessor::Id::cutoff, "-3.00") == "-3.00" &&
		          back(MinimoogProcessor::Id::freq2, "1.40") == "1.40" && back(MinimoogProcessor::Id::volume, "5") == "5.00",
		      "typed readouts round-trip on the dial's scale (\"5\" is 5 on the dial, not the top)");
	}

	std::printf("\nState\n");
	{
		MinimoogProcessor a, b;
		a.params().getParameter(MinimoogProcessor::Id::cutoff)->setValueNotifyingHost(0.73f);
		a.params().getParameter(MinimoogProcessor::Id::wave2)->setValueNotifyingHost(0.6f);
		juce::MemoryBlock m;
		a.getStateInformation(m);
		b.setStateInformation(m.getData(), int(m.getSize()));
		check(std::abs(b.params().getRawParameterValue(MinimoogProcessor::Id::cutoff)->load() - 0.73f) < 1e-6 &&
		          b.params().getRawParameterValue(MinimoogProcessor::Id::wave2)->load() ==
		              a.params().getRawParameterValue(MinimoogProcessor::Id::wave2)->load(),
		      "parameters survive a state round trip");
		check(b.modelVersion() == MinimoogProcessor::kModelVersion, "the model version is saved");

		// the wheels stay where they are left, a session's too
		MinimoogProcessor c, d;
		c.setPlayConfigDetails(0, 2, rate, 256);
		c.prepareToPlay(rate, 256);
		c.setPitchWheel(0.8);
		c.setModWheel(0.4);
		render(c, rate, 0.05, {});
		juce::MemoryBlock mw;
		c.getStateInformation(mw);
		d.setPlayConfigDetails(0, 2, rate, 256);
		d.prepareToPlay(rate, 256);
		d.setStateInformation(mw.getData(), int(mw.getSize()));
		render(d, rate, 0.05, {});
		check(std::abs(d.snapshot().pitchWheel - 0.8) < 1e-6 && std::abs(d.snapshot().modWheel - 0.4) < 1e-6, "a session reopens the wheels where they were left");
	}

	std::printf("\nEditor\n");
	panelChecks(rate);
	std::printf("\nStandalone app\n");
	standaloneChecks(rate);

	std::printf("\nCPU\n");
	{
		// the generated sparse code (core/sparse_gen.cpp) against the loops it unrolls, the same to
		// the bit: the screaming patch, the filter driven hard and the host's audio in EXT (a stale
		// sparse_gen.cpp after a change to the loops shows here: run minimoogsparsegen again)
		const double r = 48000;
		MinimoogProcessor::fixedSeeds(true);
		const std::vector<std::pair<int, juce::MidiMessage>> notes{{100, juce::MidiMessage::noteOn(1, 36, 1.0f)},
		                                                         {int(0.5 * r), juce::MidiMessage::noteOff(1, 36)},
		                                                         {int(0.6 * r), juce::MidiMessage::noteOn(1, 60, 1.0f)}};
		auto sine = [&](int i) { return float(0.25 * std::sin(6.283185307179586 * 110.0 * i / r)); };
		auto play = [&](bool generated) {
			minimoog::circuit::Circuit::useGenerated(generated);
			std::vector<float> all;
			for (int patch = 0; patch < 3; ++patch) {
				MinimoogProcessor p;
				routeInput(p, r, patch == 2);
				auto set = [&](const char *id, float v) { p.params().getParameter(id)->setValueNotifyingHost(v); };
				set(MinimoogProcessor::Id::on2, 1);
				set(MinimoogProcessor::Id::on3, 1);
				set(MinimoogProcessor::Id::vol2, 0.8f);
				set(MinimoogProcessor::Id::vol3, 0.8f);
				set(MinimoogProcessor::Id::emphasis, 1);
				set(MinimoogProcessor::Id::cutoff, 0.85f);
				set(MinimoogProcessor::Id::amount, 1);
				set(MinimoogProcessor::Id::onExt, patch == 1 ? 0.0f : 1.0f);
				set(MinimoogProcessor::Id::volExt, patch == 0 ? 1.0f : 0.5f);
				set(MinimoogProcessor::Id::phonesToExt, patch == 0 ? 1.0f : 0.0f);
				set(MinimoogProcessor::Id::phones, patch == 0 ? 1.0f : 0.5f);
				const auto out = patch == 2 ? renderIn(p, r, 1.0, notes, sine) : render(p, r, 1.0, notes);
				all.insert(all.end(), out.begin(), out.end());
			}
			return all;
		};
		const auto generated = play(true), loops = play(false);
		minimoog::circuit::Circuit::useGenerated(true);
		MinimoogProcessor::fixedSeeds(false);
		size_t differ = generated.size() == loops.size() ? 0 : generated.size();
		float peak = 0;
		for (size_t i = 0; i < std::min(generated.size(), loops.size()); ++i) {
			differ += generated[i] != loops[i];
			peak = std::max(peak, std::abs(generated[i]));
		}
		std::printf("    generated sparse code against the loops: %zu of %zu samples differ (peak %.2f)\n", differ, generated.size(), peak);
		check(differ == 0 && peak > 0.01f, "the generated sparse code gives the loops' output to the bit");
	}
	for (const double r : {44100.0, 48000.0, 96000.0}) {
		MinimoogProcessor p;
		p.setPlayConfigDetails(0, 2, r, 256);
		p.prepareToPlay(r, 256);
		p.params().getParameter(MinimoogProcessor::Id::on2)->setValueNotifyingHost(1.0f);
		p.params().getParameter(MinimoogProcessor::Id::vol2)->setValueNotifyingHost(0.8f);
		p.params().getParameter(MinimoogProcessor::Id::emphasis)->setValueNotifyingHost(0.6f);
		warmUp(p, r);
		const double c0 = processSeconds();
		render(p, r, 2.0, {{100, juce::MidiMessage::noteOn(1, 48, 1.0f)}});
		const double took = processSeconds() - c0;
		std::printf("    %.0f Hz: a held note, two oscillators: %.0f %% of a core\n", r, 100 * took / 2.0);
	}
	{
		// the same with the host's audio in INPUT EXT. SIGNAL and the MIXER's EXT on (the external
		// input's block and the interpolators run every sample)
		const double r = 48000;
		MinimoogProcessor p;
		routeInput(p, r, true);
		p.params().getParameter(MinimoogProcessor::Id::on2)->setValueNotifyingHost(1.0f);
		p.params().getParameter(MinimoogProcessor::Id::vol2)->setValueNotifyingHost(0.8f);
		p.params().getParameter(MinimoogProcessor::Id::emphasis)->setValueNotifyingHost(0.6f);
		p.params().getParameter(MinimoogProcessor::Id::onExt)->setValueNotifyingHost(1.0f);
		p.params().getParameter(MinimoogProcessor::Id::volExt)->setValueNotifyingHost(0.3f);
		auto sine = [&](int i) { return float(0.25 * std::sin(6.283185307179586 * 110.0 * i / r)); };
		renderIn(p, r, 0.5, {}, sine);
		const double c0 = processSeconds();
		renderIn(p, r, 2.0, {{100, juce::MidiMessage::noteOn(1, 48, 1.0f)}}, sine);
		const double took = processSeconds() - c0;
		std::printf("    %.0f Hz: the same, the host's audio in EXT: %.0f %% of a core\n", r, 100 * took / 2.0);
	}

	std::printf("\n%s\n", g_failed ? "FAILED" : "all passed");
	return g_failed ? 1 : 0;
}
