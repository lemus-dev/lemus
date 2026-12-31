#include "HardwareView.h"
#include "Fonts.h"
#include "HR16Panel.h"

#include <cstring>
#include <tuple>

namespace hr16 {

namespace {

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(HR16Panel::panel_json, HR16Panel::panel_jsonSize));
	return v;
}

float num(const juce::var &v, float fallback = 0) { return v.isVoid() ? fallback : float(double(v)); }
juce::Point<float> pointOf(const juce::var &v) { return {num(v[0]), num(v[1])}; }
juce::Rectangle<float> boxOf(const juce::var &v) { return {num(v[0]), num(v[1]), num(v[2]), num(v[3])}; }
juce::Colour hex(const juce::String &s) { return juce::Colour::fromString("ff" + s.fromFirstOccurrenceOf("#", false, false)); }

constexpr float kPx = HardwareView::kPxPerMm;
constexpr int kWidth = 686, kPanelHeight = 832; // 263.7 x 320 mm at 2.6 px/mm (docs/panel.json "size")

// The panel's print: Helvetica (its cap height about 0.717 of the font's height), bold italic as the
// keys' legends and the pads' names are; cap height in mm.
juce::Font legendFont(float capMm, bool bold, bool italic, float px = kPx)
{
	int style = bold ? juce::Font::bold : juce::Font::plain;
	if (italic)
		style |= juce::Font::italic;
	return juce::Font(juce::FontOptions("Helvetica Neue", capMm * px / 0.717f, style));
}

// Text with its cap height centred on `mid` (view px), centred on x; squeezed to `maxW` px if wider.
void drawText(juce::Graphics &g, const juce::String &text, juce::Point<float> mid, float capMm, juce::Colour c, bool bold, bool italic,
              float maxW = 0, float px = kPx)
{
	const auto font = legendFont(capMm, bold, italic, px);
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text, 0, 0);
	const auto b = ga.getBoundingBox(0, -1, true);
	float sx = 1;
	if (maxW > 0 && b.getWidth() > maxW)
		sx = maxW / b.getWidth();
	const float left = mid.x - b.getWidth() * sx / 2;
	const float baseline = mid.y + capMm * px / 2;
	g.setColour(c);
	ga.draw(g, juce::AffineTransform::translation(-b.getX(), 0).scaled(sx, 1).translated(left, baseline));
}

// A key's legend: bold italic squeezed to `squeeze` of its width (and to `maxW` px if still wider), its
// strokes thickened by `weightMm` each side, its cap height centred on `mid`.
void drawLegend(juce::Graphics &g, const juce::String &text, juce::Point<float> mid, float capMm, juce::Colour c, float squeeze, float weightMm,
                float maxW)
{
	const auto font = legendFont(capMm, true, true);
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text, 0, 0);
	const auto b = ga.getBoundingBox(0, -1, true);
	float sx = squeeze;
	if (maxW > 0 && b.getWidth() * sx > maxW)
		sx = maxW / b.getWidth();
	juce::Path p;
	ga.createPath(p);
	p.applyTransform(juce::AffineTransform::translation(-b.getX(), 0).scaled(sx, 1).translated(mid.x - b.getWidth() * sx / 2, mid.y + capMm * kPx / 2));
	g.setColour(c);
	g.fillPath(p);
	if (weightMm > 0)
		g.strokePath(p, juce::PathStrokeType(2 * weightMm * kPx, juce::PathStrokeType::mitered));
}

// The computer keys (as on a US keyboard, by place where a row stands for a row of pads): the panel
// key by its hr16::Key, or a pad as kPadBase + hr16::Pad.
struct ComputerKey {
	juce::juce_wchar c;
	int control;
};
const std::vector<ComputerKey> &computerKeys()
{
	constexpr int P = Hr16Processor::kPadBase;
	static const std::vector<ComputerKey> keys = {
		// the bottom row of pads on Z .. comma, the top row on A .. K
		{'z', P + kKick}, {'x', P + kSnare}, {'c', P + kClosedHat}, {'v', P + kMidHat}, {'b', P + kOpenHat}, {'n', P + kClaps},
		{'m', P + kPerc3}, {',', P + kPerc4}, {'a', P + kTom1}, {'s', P + kTom2}, {'d', P + kTom3}, {'f', P + kTom4},
		{'g', P + kRide}, {'h', P + kCrash}, {'j', P + kPerc1}, {'k', P + kPerc2},
		// the keypad on the digits
		{'1', kNum1}, {'2', kNum2}, {'3', kNum3}, {'4', kNum4}, {'5', kNum5}, {'6', kNum6}, {'7', kNum7}, {'8', kNum8}, {'9', kNum9},
		{'0', kNum0}, {'-', kMinus}, {'=', kPlus},
		// the rest by their names
		{'q', kQuant}, {'w', kSwing}, {'e', kErase}, {'r', kRecord}, {'t', kTempo}, {'y', kVoice}, {'u', kTune}, {'i', kMix},
		{'o', kSong}, {'p', kPatt}, {'l', kLength}, {';', kOffset}, {'\'', kCopy}, {'[', kInsert}, {']', kDelete}, {'\\', kTape},
		{'.', kFill}, {'/', kMidiUtil}};
	return keys;
}

juce::String keyName(juce::juce_wchar c)
{
	switch (c) {
	case ',': return "comma";
	case '.': return "period";
	case '/': return "slash";
	case ';': return "semicolon";
	case '\'': return "quote";
	case '\\': return "backslash";
	case '-': return "minus";
	case '=': return "equals";
	default: return juce::String::charToString(juce::CharacterFunctions::toUpperCase(c));
	}
}

} // namespace

std::vector<lemus::ArtworkPlace> artworkPlaces(Model model)
{
	std::vector<lemus::ArtworkPlace> places;
	for (const auto &l : *panel()["logos"].getArray()) {
		const auto box = boxOf(l["box"]);
		const auto place = l["place"].toString();
		if (place == "name")
			places.push_back({"name", model == Model::Hr16b ? "hr16b" : "hr16", model == Model::Hr16b ? "HR-16:B logo" : "HR-16 logo", box.getWidth(),
			                  box.getHeight()});
		else
			places.push_back({"maker", "alesis", "Alesis logo", box.getWidth(), box.getHeight()});
	}
	return places;
}

juce::Rectangle<float> HardwareView::Slider::capBox() const
{
	const float v = param != nullptr ? param->getValue() : 0.5f;
	const float y = bottom - (bottom - top) * v;
	return juce::Rectangle<float>(cap.x, cap.y).withCentre({x, y});
}

HardwareView::HardwareView(Hr16Processor &p) : m_proc(p)
{
	m_panel = panel();
	m_model = p.model() == Model::Hr16b ? "hr16b" : "hr16";
	m_width = kWidth;
	m_panelHeight = kPanelHeight;
	for (const auto &k : *m_panel["keys"].getArray()) {
		PanelKey key;
		key.key = int(k["key"]);
		key.name = k["name"].toString();
		for (const auto &l : *k["legend"].getArray())
			key.legend.add(l.toString());
		const auto c = pointOf(k["c"]), s = pointOf(k["size"]);
		key.box = juce::Rectangle<float>(s.x, s.y).withCentre(c);
		if (k.hasProperty("colour"))
			key.colour = k["colour"].toString();
		key.digit = bool(k["digit"]);
		key.wide = bool(k["wide"]);
		key.big = bool(k["big"]);
		m_keys.push_back(key);
	}
	for (const auto &pd : *m_panel["pads"].getArray()) {
		PanelKey key;
		key.pad = int(pd["pad"]);
		key.name = pd["name"].toString();
		key.box = boxOf(pd["box"]);
		key.colour = "pad";
		m_keys.push_back(key);
	}
	static const std::map<juce::String, int> kLedBits = {{"patt", kLedPattSong}, {"song", kLedPattSong}, {"play", kLedPlay}, {"record", kLedRecord},
	                                                     {"voice", kLedVoice},   {"tune", kLedTune},     {"mix", kLedMix},   {"tempo", kLedTempo},
	                                                     {"midi", kLedMidi}};
	for (const auto &l : *m_panel["leds"].getArray()) {
		const auto name = l["led"].toString();
		m_leds.push_back({kLedBits.at(name), name == "song", pointOf(l["c"])});
	}
	for (const auto &s : *m_panel["sliders"].getArray()) {
		Slider sl;
		sl.id = s["id"].toString();
		sl.name = s["name"].toString();
		sl.x = num(s["x"]);
		sl.top = num(s["y"][0]);
		sl.bottom = num(s["y"][1]);
		sl.bracketX = num(s["bracket_x"]);
		sl.labelY = num(s["label_y"]);
		sl.cap = pointOf(s["cap"]);
		sl.param = p.params().getParameter(sl.id == "volume" ? Hr16Processor::kVolumeId : Hr16Processor::kSliderId);
		m_sliders.push_back(sl);
	}
	for (const auto &j : *m_panel["rear"]["jacks"].getArray()) {
		Jack jack;
		jack.name = j["name"].toString();
		jack.kind = j["kind"].toString();
		jack.label = j["label"].toString();
		jack.label2 = j["label2"].toString();
		jack.x = num(j["x"]);
		jack.d = num(j["d"]);
		jack.out = j.hasProperty("out") ? int(j["out"]) : -1;
		jack.foot = bool(j["foot"]);
		jack.power = bool(j["power"]);
		m_jacks.push_back(jack);
	}
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_held.reset(m_keys.size(), [this](int i, bool down) {
		const auto &k = m_keys[size_t(i)];
		if (k.pad >= 0)
			m_proc.setKey(Hr16Processor::kPadBase + k.pad, down, m_soft ? 0.35f : 1.0f);
		else
			m_proc.setKey(k.key, down);
	});
	// (the app has no transport to follow: the unit takes MIDI clock from the MIDI input there)
	m_barSync = m_bar.add(lemus::panel::Bar::kSyncList, lemus::panel::syncTip("the " + p.getName(), "MIDI sync, run from the DAW's transport", Hr16Processor::standaloneApp()));
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: the jacks and POWER");
	setSize(kWidth, kPanelHeight + kBarHeight);
	setWantsKeyboardFocus(true);
	setOpaque(true);
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_held.releaseAll(true);
}

juce::Colour HardwareView::colour(const juce::String &name) const
{
	const auto v = m_panel["models"][juce::Identifier(m_model)][juce::Identifier(name)];
	return v.isVoid() ? juce::Colours::magenta : hex(v.toString());
}

void HardwareView::timerCallback()
{
	// Repaint only what changed, so an open window at rest draws nothing (it drew the whole panel 30
	// times a second: GitHub #9). The LCD (and its blinking cursor), an LED, a key or pad, a slider
	// the host moved and the bar on their own; the whole panel when POWER or the ROM changes.
	const auto d = m_proc.display();
	const bool power = m_proc.powered(), rom = m_proc.romLoaded(), out2 = m_proc.out2On();
	const auto sync = lemus::panel::syncOf(m_proc.synced(), m_proc.patterns());
	const bool blinking = d.on && d.cursor >= 0 && d.blink;
	const bool phase = (m_blink / 8) % 2 != ((m_blink + 1) / 8) % 2;
	++m_blink;
	const bool all = !m_shownAny || power != m_shownPower || rom != m_shownRom || (m_rear && out2 != m_shownOut2);
	const bool lcd = d.on != m_display.on || d.cursor != m_display.cursor || d.blink != m_display.blink ||
	                 d.underline != m_display.underline || std::memcmp(d.text, m_display.text, sizeof d.text) != 0 ||
	                 std::memcmp(d.cgram, m_display.cgram, sizeof d.cgram) != 0 || (blinking && phase);
	const bool bar = sync != m_shownSync || d.pattern != m_display.pattern || d.bpm != m_display.bpm;
	std::vector<juce::Rectangle<int>> areas;
	if (!m_rear) {
		const auto size = pointOf(m_panel["led"]["size"]);
		for (const auto &led : m_leds) {
			const int bit = led.bit == kLedPattSong ? 0 : led.bit;
			if (((d.leds ^ m_display.leds) >> bit & 1) != 0)
				areas.push_back(toView(juce::Rectangle<float>(size.x, size.y).withCentre(led.c)).expanded(4.0f).getSmallestIntegerContainer());
		}
		for (const auto &k : m_keys) {
			const bool changed = k.pad >= 0 ? d.pads[size_t(k.pad)] != m_display.pads[size_t(k.pad)]
			                                : k.key >= 0 && d.keys[size_t(k.key)] != m_display.keys[size_t(k.key)];
			if (changed)
				areas.push_back(toView(k.box).expanded(3.0f).withTrimmedBottom(-3.0f).getSmallestIntegerContainer());
		}
		m_shownSliders.resize(m_sliders.size(), -1.0f);
		for (size_t i = 0; i < m_sliders.size(); ++i) {
			const float v = m_sliders[i].param != nullptr ? m_sliders[i].param->getValue() : 0.5f;
			if (v != m_shownSliders[i]) {
				m_shownSliders[i] = v;
				areas.push_back(sliderArea(m_sliders[i]));
			}
		}
	}
	m_display = d;
	m_shownAny = true;
	m_shownPower = power;
	m_shownRom = rom;
	m_shownSync = sync;
	m_shownOut2 = out2;
	if (all) {
		repaint();
		return;
	}
	if (lcd && !m_rear)
		repaint(toView(boxOf(m_panel["lcd"]["opening"])).expanded(2.0f).getSmallestIntegerContainer());
	for (const auto &r : areas)
		repaint(r);
	if (bar)
		repaint(getLocalBounds().withTrimmedTop(getHeight() - kBarHeight));
}

juce::Rectangle<int> HardwareView::sliderArea(const Slider &s) const
{
	// the slot's whole travel, the cap and its shadow at either end
	const auto top = toView(juce::Rectangle<float>(s.cap.x, s.cap.y).withCentre({s.x, s.top}));
	const auto bottom = toView(juce::Rectangle<float>(s.cap.x, s.cap.y).withCentre({s.x, s.bottom}));
	return top.getUnion(bottom).expanded(3.0f).withTrimmedBottom(-2.0f).getSmallestIntegerContainer();
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_rear)
		paintRear(g);
	else
		paintFront(g);
	drawBar(g);
	if (m_help)
		lemus::panel::drawHelp(g, getLocalBounds().toFloat().withHeight(float(kPanelHeight)), m_proc.getName().toUpperCase(),
		                       lemus::panel::byPlace(helpLines()), barMono());
	else
		drawTip(g);
}

void HardwareView::paintFront(juce::Graphics &g)
{
	const auto &v = m_panel;
	g.fillAll(juce::Colour(0xff17181b));
	// the case: two faces of one grey (black on the :B) plastic, the upper one sloping up to the vents and
	// catching the light (1.5-1.9 times the lower one's level in the photos), the fold between them
	const float caseW = num(v["size"][0]), caseH = num(v["size"][1]), fold = num(v["plates"]["fold"]);
	const auto caseBox = toView({0, 0, caseW, caseH});
	const auto &shade = v["plates"]["shade"];
	// a face's colour scaled to its level at y0 (back) and y1 (front), as a vertical gradient
	auto faceFill = [&](const char *name, const char *face, float y0, float y1) {
		const auto c = colour(name);
		auto scaled = [&](float f) {
			return juce::Colour::fromFloatRGBA(juce::jlimit(0.0f, 1.0f, c.getFloatRed() * f), juce::jlimit(0.0f, 1.0f, c.getFloatGreen() * f),
			                                   juce::jlimit(0.0f, 1.0f, c.getFloatBlue() * f), 1.0f);
		};
		g.setGradientFill(juce::ColourGradient(scaled(num(shade[face][0], 1)), 0, y0 * kPx, scaled(num(shade[face][1], 1)), 0, y1 * kPx, false));
	};
	faceFill("case", "lower", fold, caseH);
	g.fillRoundedRectangle(caseBox, 1.2f * kPx);
	{
		juce::Path top;
		top.addRoundedRectangle(caseBox.getX(), caseBox.getY(), caseBox.getWidth(), fold * kPx, 1.2f * kPx, 1.2f * kPx, true, true, false, false);
		faceFill("upper", "upper", 0, fold);
		g.fillPath(top);
		g.setColour(juce::Colours::white.withAlpha(0.10f));
		g.fillRect(caseBox.getX(), fold * kPx - 1.0f, caseBox.getWidth(), 1.0f);
		g.setColour(juce::Colours::black.withAlpha(0.30f));
		g.fillRect(caseBox.getX(), fold * kPx, caseBox.getWidth(), 1.5f);
	}
	const auto &plates = v["plates"];
	// the vents: ridges across the back edge
	{
		const auto r = toView(boxOf(plates["vents"]));
		g.setColour(colour("vents").darker(0.5f));
		g.fillRect(r);
		const float pitch = 5.35f * kPx, w = 3.1f * kPx;
		for (float x = r.getX() + 1.0f * kPx; x + w <= r.getRight(); x += pitch) {
			g.setColour(colour("vents"));
			g.fillRect(juce::Rectangle<float>(x, r.getY(), w, r.getHeight()));
			g.setColour(juce::Colours::white.withAlpha(0.10f));
			g.fillRect(juce::Rectangle<float>(x, r.getY(), 1.0f, r.getHeight()));
		}
	}
	// the plates set into the faces, the face's own colour: a seam round each, darker on the edges
	// away from the light
	auto plate = [&](const char *name) {
		const auto r = toView(boxOf(plates[name]));
		g.setColour(juce::Colours::black.withAlpha(0.28f));
		g.drawRect(r, 1.0f);
		g.setColour(juce::Colours::white.withAlpha(0.06f));
		g.fillRect(r.getX() + 1.0f, r.getBottom() - 2.0f, r.getWidth() - 2.0f, 1.0f);
	};
	plate("top");
	plate("mid");
	plate("pads");
	// the hood over the display, the upper face's tongue: its lip, the shadow under it, its inner face
	// sloping down to the display, lit
	{
		const auto h = boxOf(plates["hood"]);
		const float lip = num(plates["hood_bands"][0]), shade = num(plates["hood_bands"][1]);
		const auto inner = toView(h.withTrimmedTop(lip));
		g.setColour(colour("hood_inner"));
		g.fillRect(inner);
		const auto band = toView(h.withTrimmedTop(lip).withHeight(shade));
		g.setGradientFill(juce::ColourGradient(colour("hood_shadow"), band.getX(), band.getY(), colour("hood_inner"), band.getX(), band.getBottom() + 0.6f * kPx, false));
		g.fillRect(band);
		g.setColour(juce::Colours::black.withAlpha(0.35f));
		g.drawRect(inner, 1.0f);
		const auto top = toView(h.withHeight(lip));
		g.setColour(juce::Colours::black.withAlpha(0.45f));
		g.fillRect(top.translated(0, 1.0f));
		g.setColour(colour("hood_lip"));
		g.fillRect(top);
		g.setColour(juce::Colours::white.withAlpha(0.12f));
		g.fillRect(top.withHeight(1.0f));
	}

	// the badge the Alesis wordmark sits in: a black plate, printed (the wordmark is the user's)
	g.setColour(juce::Colour(0xff0b0b0c));
	g.fillRect(toView(boxOf(v["badge"])));
	g.setColour(juce::Colours::white.withAlpha(0.08f));
	g.drawRect(toView(boxOf(v["badge"])), 1.0f);
	// the brand marks: the user's artwork, or none
	for (const auto &l : *v["logos"].getArray()) {
		// the marks go by their names (artworkPlaces): the logo by the model's, the wordmark "alesis"
		const auto it = m_logos.find(l["place"].toString() == "name" ? m_model : juce::String("alesis"));
		if (it == m_logos.end())
			continue;
		const auto box = toView(boxOf(l["box"]));
		if (it->second.picture != nullptr)
			it->second.picture->drawWithin(g, box);
		else {
			g.setColour(colour("tagline"));
			g.fillPath(it->second.outline, juce::AffineTransform::scale(kPx));
		}
	}
	{
		const auto t = v["tagline"];
		const auto mm = boxOf(t["box"][juce::Identifier(m_model)]);
		const auto b = toView(mm);
		drawText(g, t["text"].toString(), b.getCentre(), mm.getHeight() * 0.72f, colour("tagline"), true, true, b.getWidth());
	}

	drawLcd(g);

	// the LEDs: a red bar each, PATT lit with bit 0 high, SONG with it low
	{
		const auto size = pointOf(v["led"]["size"]);
		const bool on = m_proc.powered() && m_proc.romLoaded();
		for (const auto &led : m_leds) {
			bool lit = false;
			if (on) {
				if (led.bit == kLedPattSong)
					lit = led.song ? !(m_display.leds & 1) : (m_display.leds & 1) != 0;
				else
					lit = !(m_display.leds & (1 << led.bit));
			}
			const auto r = toView(juce::Rectangle<float>(size.x, size.y).withCentre(led.c));
			g.setColour(juce::Colours::black.withAlpha(0.6f));
			g.fillRect(r.expanded(1.0f));
			g.setColour(lit ? hex(v["led"]["on"].toString()) : hex(v["led"]["off"].toString()));
			g.fillRect(r);
			if (lit) {
				g.setColour(hex(v["led"]["on"].toString()).withAlpha(0.25f));
				g.fillRoundedRectangle(r.expanded(3.0f), 3.0f);
			}
		}
	}

	// the label strips and the pads' names
	for (const auto &s : *v["strips"].getArray()) {
		g.setColour(colour("strip"));
		g.fillRect(toView(boxOf(s)));
	}
	const float padDy = num(v["pad_label_dy"], 2.6f), padCap = num(v["pad_label_cap"], 1.7f);
	for (size_t i = 0; i < m_keys.size(); ++i) {
		const auto &k = m_keys[i];
		drawKey(g, k, m_held.down(int(i)) || (k.pad >= 0 && m_display.pads[size_t(k.pad)]) || (k.key >= 0 && k.pad < 0 && m_display.keys[size_t(k.key)]),
		        int(i) == m_hoverKey);
		if (k.pad >= 0)
			drawText(g, k.name, {k.box.getCentreX() * kPx, (k.box.getBottom() + padDy) * kPx}, padCap, colour("pad_legend"), true, true);
	}

	for (size_t i = 0; i < m_sliders.size(); ++i)
		drawSlider(g, m_sliders[i], int(i) == m_hoverSlider || int(i) == m_dragSlider);
}

void HardwareView::drawLcd(juce::Graphics &g)
{
	const auto &l = m_panel["lcd"];
	g.setColour(juce::Colour(0xff050506));
	g.fillRect(toView(boxOf(l["opening"])));
	const auto glass = boxOf(l["glass"]);
	const bool on = m_proc.powered() && m_proc.romLoaded() && m_display.on;
	const auto lit = hex(l["lit"].toString()), ink = hex(l["ink"].toString());
	g.setColour(on ? lit : hex(l["off"].toString()));
	g.fillRect(toView(glass));
	if (!on)
		return;
	// 16 x 2 cells of 5 x 8 dots: codes 0-15 the firmware's own characters (CGRAM), the rest the
	// HD44780's character ROM; the cursor an underline (row 8) or the whole cell blinking. Drawn into
	// an image at the screen's resolution and put down 1:1, centred on the glass with its corner on a
	// whole screen pixel (common_gotchas.md, "Blurred LCD dots", "Uneven LCD dots"), as machines/r100
	// draws its LCD. From 2 pixels a dot, where whole ones keep a character's width within a pixel
	// (3 x 4 at 2x), every dot is the same whole number of pixels and every character the same whole
	// number of pixels from the next, with a pixel between dots once they are 4 apart. Otherwise (1.6 x
	// 1.8 on a 1x screen, 2.0 x 2.3 at 1.25x, 2.3 x 2.7 at 1.5x) each dot fills its cell by area, in the
	// ink its dot and gap average to, from each character's corner on a whole pixel: rounded on its
	// own, a dot came out one pixel here and two there.
	const float pitch = num(l["pitch"], 3.55f), cw = num(l["char"][0], 2.95f), ch = num(l["char"][1], 5.55f), rowPitch = num(l["row_pitch"], 5.95f);
	constexpr int kCols = 16;
	constexpr float kGap = 0.05f; // mm between dots: a standard module's characters are 5 x 0.60 and 8 x 0.70 less one gap
	const auto &font = m_proc.lcdFont();
	const bool blinkPhase = (m_blink / 8) % 2 == 0; // the HD44780 blinks at about 1.9 Hz
	const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
	const float k = kPx * s;                                        // screen pixels a millimetre
	const float fx = (cw + kGap) / 5 * k, fy = (ch + kGap) / 8 * k; // screen pixels a dot, its gap included
	const bool area = juce::jmin(fx, fy) < 2 || std::abs(5 * (fx - std::round(fx))) > 1;
	int px = juce::jmax(1, juce::roundToInt(fx));
	const int py = juce::jmax(1, juce::roundToInt(fy));
	const auto advance = [&](int dot) { return juce::jmax(juce::roundToInt(pitch * k), 5 * dot + 1); };
	while (px > 1 && float((kCols - 1) * advance(px) + 5 * px) > glass.getWidth() * k)
		--px;
	const int ax = advance(px), ay = juce::jmax(juce::roundToInt(rowPitch * k), 8 * py + 1);
	const int gap = juce::jmin(px, py) >= 4 ? 1 : 0; // at 3 it would take over half a dot's area: pale text
	const int w = area ? int(std::ceil(pitch * (kCols - 1) * k + 5 * fx)) : (kCols - 1) * ax + 5 * px;
	const int h = area ? int(std::ceil(rowPitch * k + 8 * fy)) : ay + 8 * py;
	// a clear margin round the image: the renderer softens an image's outer pixels when its corner is
	// off the pixel grid
	constexpr int kMargin = 2;
	juce::Image img(juce::Image::ARGB, w + 2 * kMargin, h + 2 * kMargin, true);
	juce::RectangleList<float> dots, blanks;
	for (int line = 0; line < 2; ++line)
		for (int i = 0; i < kCols; ++i) {
			const uint8_t c = m_display.text[line][i];
			const uint8_t *rows = c < 0x10 ? m_display.cgram + (c & 7) * 8 : font.size() == 4096 ? font.data() + c * 16 : nullptr;
			const bool cursorHere = m_display.cursor == line * kCols + i;
			const int ox = kMargin + (area ? juce::roundToInt(pitch * float(i) * k) : i * ax), oy = kMargin + (area ? juce::roundToInt(rowPitch * float(line) * k) : line * ay);
			for (int y = 0; y < 8; ++y)
				for (int x = 0; x < 5; ++x) {
					bool dot = rows != nullptr && ((rows[y] >> (4 - x)) & 1);
					if (cursorHere && m_display.underline && y == 7)
						dot = true;
					if (cursorHere && m_display.blink && blinkPhase)
						dot = true;
					(dot ? dots : blanks)
					    .addWithoutMerging(area ? juce::Rectangle<float>(float(ox) + fx * float(x), float(oy) + fy * float(y), fx, fy)
					                            : juce::Rectangle<int>(ox + x * px, oy + y * py, px - gap, py - gap).toFloat());
				}
		}
	{
		// a dot is 0.55 x 0.65 of a 0.60 x 0.70 cell: by area, 0.85 of the way from the glass
		const float cover = area ? (1 - kGap * 5 / (cw + kGap)) * (1 - kGap * 8 / (ch + kGap)) : 1.0f;
		juce::Graphics ig(img);
		ig.setColour(lit.interpolatedWith(ink, 0.07f * cover));
		ig.fillRectList(blanks);
		ig.setColour(lit.interpolatedWith(ink, cover));
		ig.fillRectList(dots);
	}
	// centred on the glass, as the text sat before, its corner on a whole screen pixel
	const auto mid = toView(glass).getCentre() * s;
	const float x0 = std::round(mid.x - float(w) / 2) - kMargin, y0 = std::round(mid.y - float(h) / 2) - kMargin;
	const juce::Graphics::ScopedSaveState state(g);
	g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
	g.drawImageTransformed(img, juce::AffineTransform::translation(x0, y0).scaled(1.0f / s));
}

void HardwareView::drawKey(juce::Graphics &g, const PanelKey &k, bool down, bool hover)
{
	auto r = toView(k.box);
	const float radius = (k.pad >= 0 ? 0.6f : 0.9f) * kPx;
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.fillRoundedRectangle(r.translated(0, down ? 0.8f : 2.0f), radius);
	if (down)
		r = r.translated(0, 1.0f);
	auto face = k.colour == "pad" ? colour("pad") : k.colour == "key_play" ? colour("key_play") : k.colour == "key_record" ? colour("key_record")
	                                                                                                                      : k.name.startsWith("STOP") ? colour("key_stop") : colour("key");
	if (down)
		face = face.darker(0.2f);
	else if (hover)
		face = face.brighter(0.1f);
	g.setColour(face);
	g.fillRoundedRectangle(r, radius);
	g.setColour(juce::Colours::white.withAlpha(k.pad >= 0 ? 0.12f : 0.25f));
	g.drawLine(r.getX() + 2, r.getY() + 1.2f, r.getRight() - 2, r.getY() + 1.2f, 1.0f);
	g.setColour(juce::Colours::black.withAlpha(0.25f));
	g.drawLine(r.getX() + 2, r.getBottom() - 0.8f, r.getRight() - 2, r.getBottom() - 0.8f, 1.2f);
	if (k.pad >= 0 || k.legend.isEmpty())
		return;
	// the legend: black on every key (PLAY and RECORD too), a heavy condensed italic (docs/panel.json
	// "key_legend")
	const auto &kl = m_panel["key_legend"];
	const auto ink = colour("key_ink");
	const float squeeze = num(kl["squeeze"]), weight = num(kl["weight"]);
	if (k.wide) {
		// "- <" and "> +": the two marks at the ends
		const float cap = num(kl["mark_cap"]);
		drawLegend(g, k.legend[0], {r.getX() + r.getWidth() * 0.2f, r.getCentreY()}, cap, ink, 1.0f, weight, 0);
		drawLegend(g, k.legend[1], {r.getX() + r.getWidth() * 0.8f, r.getCentreY()}, cap, ink, 1.0f, weight, 0);
		return;
	}
	const float maxW = r.getWidth() - 1.2f * kPx;
	if (k.legend.size() == 1)
		drawLegend(g, k.legend[0], r.getCentre(), num(k.digit ? kl["digit_cap"] : kl["cap"]), ink, squeeze, weight, maxW);
	else {
		const float cap = num(kl["two_line_cap"]), half = num(kl["two_line_pitch"]) * kPx / 2;
		drawLegend(g, k.legend[0], {r.getCentreX(), r.getCentreY() - half}, cap, ink, squeeze, weight, maxW);
		drawLegend(g, k.legend[1], {r.getCentreX(), r.getCentreY() + half}, cap, ink, squeeze, weight, maxW);
	}
}

void HardwareView::drawSlider(juce::Graphics &g, const Slider &s, bool hover)
{
	// the slot, the bracket beside it with the name across, the cap
	const auto slot = toView(juce::Rectangle<float>(s.x - 1.3f, s.top, 2.6f, s.bottom - s.top));
	g.setColour(colour("slot"));
	g.fillRoundedRectangle(slot, 1.3f * kPx);
	const auto legend = colour("legend");
	const float bx = s.bracketX * kPx, w = 0.3f * kPx;
	const float t = (s.top + 2.0f) * kPx, b = (s.bottom - 2.0f) * kPx, mid = s.labelY * kPx, half = 6.5f * kPx;
	g.setColour(legend);
	g.drawLine(bx, t, bx, mid - half, w);
	g.drawLine(bx, mid + half, bx, b, w);
	g.drawLine(bx, t, bx + 1.2f * kPx, t, w);
	g.drawLine(bx, b, bx + 1.2f * kPx, b, w);
	{
		juce::Graphics::ScopedSaveState save(g);
		g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, bx, mid));
		drawText(g, s.name, {bx, mid}, 1.5f, legend, true, true);
	}
	const auto cap = toView(s.capBox());
	g.setColour(juce::Colours::black.withAlpha(0.5f));
	g.fillRoundedRectangle(cap.translated(1.0f, 2.0f), 2.0f);
	g.setColour(hover ? colour("slider_cap").brighter(0.25f) : colour("slider_cap"));
	g.fillRoundedRectangle(cap, 2.0f);
	g.setColour(juce::Colours::white.withAlpha(0.12f));
	for (int i = 1; i < 6; ++i) {
		const float y = cap.getY() + cap.getHeight() * float(i) / 6.0f;
		g.drawLine(cap.getX() + 3, y, cap.getRight() - 3, y, 1.0f);
	}
}

float HardwareView::rearScale() const { return float(kWidth) / num(m_panel["rear"]["size"][0]); }

juce::Point<float> HardwareView::rearOrigin() const
{
	const float h = num(m_panel["rear"]["size"][1]) * rearScale();
	return {0, (float(kPanelHeight) - h) / 2};
}

juce::Rectangle<float> HardwareView::jackBox(const Jack &j) const
{
	const float s = rearScale();
	const auto o = rearOrigin();
	const float y = num(m_panel["rear"]["jack_y"]);
	if (j.kind == "switch")
		return juce::Rectangle<float>(5.5f * s, 7.5f * s).withCentre(o + juce::Point<float>(j.x, y) * s);
	return juce::Rectangle<float>(j.d * s, j.d * s).withCentre(o + juce::Point<float>(j.x, y) * s);
}

void HardwareView::paintRear(juce::Graphics &g)
{
	const auto &rear = m_panel["rear"];
	const float s = rearScale();
	const auto o = rearOrigin();
	auto view = [&](juce::Rectangle<float> mm) { return juce::Rectangle<float>(o.x + mm.getX() * s, o.y + mm.getY() * s, mm.getWidth() * s, mm.getHeight() * s); };
	g.fillAll(juce::Colour(0xff17181b));
	// the top's back edge (the vents) across, the housing under it, its label plate
	g.setColour(colour("case"));
	g.fillRect(view({0, 0, num(rear["size"][0]), 5.0f}));
	g.setColour(colour("case").darker(0.6f));
	g.fillRect(view(boxOf(rear["housing"])));
	g.setColour(colour("rear_plate"));
	g.fillRect(view(boxOf(rear["plate"])));
	const auto legend = juce::Colour(0xffe8e8e4);
	const float cap = num(rear["label_cap"], 2.0f);
	const float ly0 = num(rear["label_y"][0]), ly1 = num(rear["label_y"][1]);
	for (int i = 0; i < int(m_jacks.size()); ++i) {
		const auto &j = m_jacks[size_t(i)];
		const auto r = jackBox(j);
		const bool hover = i == m_hoverJack;
		if (j.kind == "din") {
			g.setColour(juce::Colour(0xff151516));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff050505));
			g.fillEllipse(r.reduced(r.getWidth() * 0.18f));
			g.setColour(juce::Colour(0xff3a3a3c));
			for (int pin = 0; pin < 5; ++pin) {
				const float a = juce::MathConstants<float>::pi * (1.0f + 0.25f * float(pin));
				const auto c = r.getCentre() + juce::Point<float>(std::cos(a), std::sin(a)) * (r.getWidth() * 0.22f);
				g.fillEllipse(juce::Rectangle<float>(2.2f, 2.2f).withCentre(c));
			}
		} else if (j.kind == "switch") {
			g.setColour(juce::Colour(0xff0d0d0e));
			g.fillRect(r.expanded(2));
			const bool on = m_proc.powered();
			g.setColour(juce::Colour(0xffd8d6cf));
			g.fillRect(on ? r.withTrimmedBottom(r.getHeight() * 0.45f) : r.withTrimmedTop(r.getHeight() * 0.45f));
		} else {
			// a jack: the black knurled nut (a silver ring on the 3.5 mm ones), the socket
			g.setColour(j.kind == "mini" || j.kind == "power" ? juce::Colour(0xffa9a9ad) : juce::Colour(0xff121213));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff2c2c2e));
			g.drawEllipse(r.reduced(r.getWidth() * 0.12f), 1.0f);
			g.setColour(juce::Colour(0xff030303));
			g.fillEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.5f, r.getHeight() * 0.5f));
			// a cable in each output the host has on
			const bool cable = (j.out == 0 || j.out == 1) || ((j.out == 2 || j.out == 3) && m_proc.out2On());
			if (j.out >= 0 && cable) {
				g.setColour(juce::Colour(0xff0a0a0a));
				g.fillEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.62f, r.getHeight() * 0.62f));
				g.setColour(juce::Colour(0xff9a9a9e));
				g.drawEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.62f, r.getHeight() * 0.62f), 1.2f);
			}
		}
		if (hover && (j.power || j.out >= 0)) {
			g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
			g.drawEllipse(r.expanded(3), 2.0f);
		}
		drawText(g, j.label, {o.x + j.x * s, o.y + ly0 * s}, cap, legend, j.kind != "phone" || j.out < 0, false, 0, s);
		if (j.label2.isNotEmpty())
			drawText(g, j.label2, {o.x + j.x * s, o.y + ly1 * s}, cap, legend, true, false, 0, s);
	}
	for (const auto &gr : *rear["groups"].getArray()) {
		const float x0 = num(gr["from"]), x1 = num(gr["to"]);
		drawText(g, gr["text"].toString(), {o.x + (x0 + x1) / 2 * s, o.y + ly1 * s}, cap, legend, true, false, 0, s);
		if (bool(gr["bracket"])) {
			const float y = o.y + (ly1 + cap * 0.5f) * s, w = 0.3f * s;
			g.setColour(legend);
			g.drawLine(o.x + (x0 - 2) * s, y, o.x + (x0 + 4) * s, y, w);
			g.drawLine(o.x + (x1 - 4) * s, y, o.x + (x1 + 2) * s, y, w);
			g.drawLine(o.x + (x0 - 2) * s, y, o.x + (x0 - 2) * s, y - 2.0f * s, w);
			g.drawLine(o.x + (x1 + 2) * s, y, o.x + (x1 + 2) * s, y - 2.0f * s, w);
		}
	}
	{
		const auto pl = rear["power_label"];
		drawText(g, pl["text"].toString(), {o.x + num(pl["x"]) * s, o.y + num(pl["y"]) * s}, cap, legend, true, false, 0, s);
	}
	const auto &notice = rear["notice"];
	for (int i = 0; i < notice["lines"].size(); ++i)
		drawText(g, notice["lines"][i].toString(), {o.x + num(notice["x"]) * s, o.y + num(notice["y"][i]) * s}, num(notice["cap"], 1.4f), legend, false, false, 0, s);
	if (const auto it = m_logos.find("alesis"); it != m_logos.end() && it->second.picture != nullptr)
		it->second.picture->drawWithin(g, view(boxOf(rear["logo"]["box"])));
}

juce::String HardwareView::status() const
{
	if (!m_proc.romLoaded()) {
		const bool b = m_proc.model() == Model::Hr16b;
		return b ? "NO ROMS: add 2-19-0256-v200.u11, 2-27-0008.u16, 2-27-0007.u15 and hd44780_a00.bin to the ROM folder"
		         : "NO ROMS: add hr16-v2.0.bin (or an earlier firmware), 2-27-0004.u16, 2-27-0003.u15 and hd44780_a00.bin to the ROM folder";
	}
	if (!m_proc.powered())
		return "OFF: the POWER switch (REAR)";
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) { return m_keys[size_t(i)].name; }));
	if (m_display.pattern >= 0)
		return "PATTERN " + juce::String(m_display.pattern).paddedLeft('0', 2) + "   " + juce::String(m_display.bpm, 1) + " BPM";
	return {};
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	const auto sync = lemus::panel::syncOf(m_proc.synced(), m_proc.patterns());
	lemus::panel::drawSyncPill(g, m_bar[m_barSync], lemus::panel::syncText(sync), sync != lemus::panel::Sync::Off, m_hoverBar == m_barSync, barMono());
	lemus::panel::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() ? lemus::panel::col::accent : lemus::panel::col::status);
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

// The control under the mouse (or the slider being moved): its name and setting, or its computer
// key, under it.
void HardwareView::drawTip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	if (m_rear) {
		if (m_hoverJack < 0)
			return;
		const auto &j = m_jacks[size_t(m_hoverJack)];
		const auto r = jackBox(j);
		if (j.power)
			text = m_proc.powered() ? "POWER: on. Click to switch off (the battery keeps the patterns and songs)"
			                        : "POWER: off. Click to switch on (the firmware starts again)";
		else if (j.out >= 2)
			text = j.name + (m_proc.out2On() ? ": the plugin's second output" : ": the plugin's second output, off in the host");
		else if (j.out >= 0)
			text = j.name + ": the plugin's main output";
		else
			text = j.name;
		at = {r.getCentreX(), r.getBottom() + 4.0f};
	} else if (const int s = m_dragSlider >= 0 ? m_dragSlider : m_hoverSlider; s >= 0) {
		const auto &sl = m_sliders[size_t(s)];
		text = sl.name + "  " + (sl.param != nullptr ? sl.param->getCurrentValueAsText() : juce::String());
		if (sl.id == "slider")
			text << "   (Up / Down)";
		const auto cap = sl.capBox();
		at = {cap.getCentreX() * kPx, (cap.getBottom() + 1.0f) * kPx};
	} else if (m_hoverKey >= 0) {
		const auto &k = m_keys[size_t(m_hoverKey)];
		text = k.name;
		const int control = k.pad >= 0 ? Hr16Processor::kPadBase + k.pad : k.key;
		for (const auto &c : computerKeys())
			if (c.control == control)
				text << "   (" << keyName(c.c) << ")";
		if (k.pad >= 0)
			text << "   Shift: soft";
		at = {k.box.getCentreX() * kPx, (k.box.getBottom() + 1.0f) * kPx};
	} else {
		return;
	}
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), barMono());
}

int HardwareView::keyAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (m_keys[i].box.expanded(0.6f).contains(mm))
			return int(i);
	return -1;
}

int HardwareView::sliderAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_sliders.size(); ++i) {
		const auto &s = m_sliders[i];
		if (s.capBox().expanded(1.0f).contains(mm) || juce::Rectangle<float>(s.x - 4.0f, s.top, 8.0f, s.bottom - s.top).contains(mm))
			return int(i);
	}
	return -1;
}

int HardwareView::jackAt(juce::Point<float> p) const
{
	for (size_t i = 0; i < m_jacks.size(); ++i)
		if (jackBox(m_jacks[i]).expanded(3).contains(p))
			return int(i);
	return -1;
}

void HardwareView::setHover(juce::Point<float> at)
{
	const auto mm = toMm(at);
	const bool onPanel = at.y < float(kPanelHeight);
	const auto hover = [this] { return std::make_tuple(m_hoverSlider, m_hoverKey, m_hoverJack, m_hoverBar); };
	const auto before = hover();
	m_hoverSlider = onPanel && !m_rear ? sliderAt(mm) : -1;
	m_hoverKey = onPanel && !m_rear && m_hoverSlider < 0 ? keyAt(mm) : -1;
	m_hoverJack = onPanel && m_rear ? jackAt(at) : -1;
	m_hoverBar = onPanel ? -1 : m_bar.hit(at);
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKey = m_hoverSlider = m_hoverBar = m_hoverJack = -1;
	repaint();
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	grabKeyboardFocus();
	if (m_help) {
		m_help = false;
		repaint();
		return;
	}
	if (e.position.y >= float(kPanelHeight)) {
		const int hit = m_bar.hit(e.position);
		if (hit == lemus::panel::Bar::kHelp)
			m_help = true;
		else if (hit == m_barRear)
			m_rear = !m_rear;
		else if (hit == m_barSync) {
			m_syncList.open(*this, m_bar[m_barSync],
			                lemus::panel::syncLines(m_proc.params().getParameter(Hr16Processor::kSyncId), m_proc.params().getParameter(Hr16Processor::kPatternsId), lemus::panel::syncOf(m_proc.synced(), m_proc.patterns()), Hr16Processor::standaloneApp(), true), barMono());
		}
		repaint();
		return;
	}
	if (m_rear) {
		if (const int j = jackAt(e.position); j >= 0 && m_jacks[size_t(j)].power)
			m_proc.setPowered(!m_proc.powered());
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (const int s = sliderAt(mm); s >= 0 && m_sliders[size_t(s)].param != nullptr) {
		auto &sl = m_sliders[size_t(s)];
		m_dragSlider = s;
		m_dragStart = e.position.y;
		m_dragValue = sl.param->getValue();
		sl.param->beginChangeGesture();
		// a click on the slot away from the cap moves the cap there
		if (!sl.capBox().expanded(1.0f).contains(mm)) {
			m_dragValue = juce::jlimit(0.0f, 1.0f, (sl.bottom - mm.y) / (sl.bottom - sl.top));
			sl.param->setValueNotifyingHost(m_dragValue);
		}
		repaint();
		return;
	}
	m_soft = e.mods.isShiftDown();
	if (const int k = keyAt(mm); k >= 0 && m_held.mouseDown(k, e.mods))
		m_mouseKey = k;
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_dragSlider < 0)
		return;
	auto &sl = m_sliders[size_t(m_dragSlider)];
	const float travel = (sl.bottom - sl.top) * kPx;
	m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / travel * (e.mods.isShiftDown() ? 0.2f : 1.0f));
	m_dragStart = e.position.y;
	sl.param->setValueNotifyingHost(m_dragValue);
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_dragSlider >= 0) {
		m_sliders[size_t(m_dragSlider)].param->endChangeGesture();
		m_dragSlider = -1;
	}
	if (m_mouseKey >= 0) {
		m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	if (m_rear)
		return;
	if (const int s = sliderAt(toMm(e.position)); s >= 0 && m_sliders[size_t(s)].param != nullptr) {
		auto *p = m_sliders[size_t(s)].param;
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->getDefaultValue());
		p->endChangeGesture();
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	if (m_rear)
		return;
	if (const int s = sliderAt(toMm(e.position)); s >= 0 && m_sliders[size_t(s)].param != nullptr) {
		auto *p = m_sliders[size_t(s)].param;
		p->beginChangeGesture();
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.05f : 0.25f)));
		p->endChangeGesture();
	}
}

int HardwareView::controlForChar(juce::juce_wchar c) const
{
	for (const auto &ck : computerKeys())
		if (ck.c == c)
			for (size_t i = 0; i < m_keys.size(); ++i) {
				const auto &k = m_keys[i];
				if ((k.pad >= 0 && ck.control == Hr16Processor::kPadBase + k.pad) || (k.pad < 0 && ck.control == k.key))
					return int(i);
			}
	return -1;
}

std::vector<juce::String> HardwareView::helpLines()
{
	return {"Z X C V B N M comma   the bottom pads, KICK .. PERC 4",
	        "A S D F G H J K       the top pads, TOM 1 .. PERC 2",
	        "Shift with a pad      a soft hit (a key or a click)",
	        "1 .. 0                the keypad",
	        "minus  equals         - and + (or Left, Right)",
	        "Up  Down              SELECT, the data slider (Shift: fine)",
	        "Return  Backspace     PLAY, STOP/CONTINUE",
	        "R  P  O  T            RECORD, PATT, SONG, TEMPO",
	        "slash  Y  U  I        MIDI/UTIL, VOICE, TUNE, MIX",
	        "Q  L  W  semicolon    QUANT, LENGTH, SWING, OFFSET",
	        "quote  E  [  ]        COPY, ERASE, INSERT, DELETE",
	        "backslash  period     TAPE, FILL",
	        "Space                 PLAY or STOP (standalone only)",
	        "Sliders               drag (Shift: fine), click the slot, double-click,",
	        "                      or the mouse wheel",
	        "SYNC: PATTERN         MIDI notes 24 (C1) to 123 (D#9) play patterns 00 to 99 for as long as",
	        "                      they're held",
	        "REAR                  ON/OFF switches the power"};
}

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	using namespace lemus::panel;
	switch (commonKey(k)) {
	case Common::Help:
		m_help = !m_help;
		repaint();
		return true;
	case Common::Escape:
		m_help = false;
		m_held.releaseAll(true);
		repaint();
		return true;
	case Common::None: break;
	}
	if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown())
		return false;
	m_soft = k.getModifiers().isShiftDown();
	auto press = [&](int key) {
		for (size_t i = 0; i < m_keys.size(); ++i)
			if (m_keys[i].pad < 0 && m_keys[i].key == key) {
				m_held.keyDown(k.getKeyCode(), int(i));
				return true;
			}
		return false;
	};
	if (spaceIsOurs(k))
		return press(!(m_display.leds & (1 << kLedPlay)) ? kStop : kPlay);
	if (k.getKeyCode() == juce::KeyPress::returnKey)
		return press(kPlay);
	if (k.getKeyCode() == juce::KeyPress::backspaceKey)
		return press(kStop);
	if (k.getKeyCode() == juce::KeyPress::leftKey)
		return press(kMinus);
	if (k.getKeyCode() == juce::KeyPress::rightKey)
		return press(kPlus);
	if (k.getKeyCode() == juce::KeyPress::upKey || k.getKeyCode() == juce::KeyPress::downKey) {
		if (auto *p = m_sliders.size() > 1 ? m_sliders[1].param : nullptr) {
			const float step = (k.getModifiers().isShiftDown() ? 0.004f : 0.02f) * (k.getKeyCode() == juce::KeyPress::upKey ? 1.0f : -1.0f);
			p->beginChangeGesture();
			p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + step));
			p->endChangeGesture();
		}
		return true;
	}
	if (const int i = controlForChar(usKey(k)); i >= 0) {
		m_held.keyDown(k.getKeyCode(), i);
		return true;
	}
	return false;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

void HardwareView::focusLost(FocusChangeType) { m_held.focusLost(); }

} // namespace hr16
