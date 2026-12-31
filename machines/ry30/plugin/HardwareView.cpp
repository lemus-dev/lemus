#include "HardwareView.h"
#include "Fonts.h"
#include "RY30Panel.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <tuple>

namespace ry30 {

namespace {

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(RY30Panel::panel_json, RY30Panel::panel_jsonSize));
	return v;
}

float num(const juce::var &v, float fallback = 0) { return v.isVoid() ? fallback : float(double(v)); }
juce::Point<float> pointOf(const juce::var &v) { return {num(v[0]), num(v[1])}; }
juce::Rectangle<float> boxOf(const juce::var &v) { return {num(v[0]), num(v[1]), num(v[2]), num(v[3])}; }
juce::Colour hex(const juce::String &s) { return juce::Colour::fromString("ff" + s.fromFirstOccurrenceOf("#", false, false)); }

constexpr float kPx = HardwareView::kPxPerMm;
constexpr float kWidthMm = 370.0f, kHeightMm = 252.2f; // docs/panel.json "geometry" "size"
const int kWidth = juce::roundToInt(kWidthMm * kPx), kPanelHeight = juce::roundToInt(kHeightMm * kPx);

// The panel's print: a Helvetica (its cap height about 0.717 of the font's height); cap height in mm.
juce::Font legendFont(float capMm, bool bold, float px = kPx)
{
	return juce::Font(juce::FontOptions("Helvetica Neue", capMm * px / 0.717f, bold ? juce::Font::bold : juce::Font::plain));
}

// Text with its cap height centred on `mid` (view px), centred on x; squeezed to `maxW` px if wider.
void drawText(juce::Graphics &g, const juce::String &text, juce::Point<float> mid, float capMm, juce::Colour c, bool bold, float maxW = 0,
              float px = kPx)
{
	const auto font = legendFont(capMm, bold, px);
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

// The REAR's tags: their rows under the case (px below its bottom) and height, px.
constexpr float kTagRowY[3] = {100.0f, 160.0f, 204.0f};
constexpr float kTagH = 27.0f;

// A jack plug seen end on (its knurled ring and the black boot), as ro-drums-909's REAR draws one;
// s is px a mm.
void drawPlug(juce::Graphics &g, juce::Point<float> c, float s)
{
	const float d = 10.9f * s;
	g.setColour(juce::Colour(0xff8e9095));
	g.fillEllipse(juce::Rectangle<float>(d * 1.06f, d * 1.06f).withCentre(c));
	g.setColour(juce::Colour(0xffb9bbbf));
	g.fillEllipse(juce::Rectangle<float>(d * 0.82f, d * 0.82f).withCentre(c));
	g.setColour(juce::Colour(0xff161618));
	g.fillEllipse(juce::Rectangle<float>(d * 0.57f, d * 0.57f).withCentre(c));
}

// A mark printed among the jacks' names, from x0 to x1 (view px) with its middle at y, in a line of
// cap height `capMm` (px a mm: `px`), as the manual's drawing of the rear shows them (its places
// along the mark, as fractions of its width):
//   "power": the push switch's two positions round ON/ OFF: a low button on its base (in, ON),
//            then a tall one (out, OFF);
//   "dc":    the adaptor plug's polarity: minus to the sleeve (the ring, open to the right), the
//            centre pin to plus.
void drawMark(juce::Graphics &g, const juce::String &kind, float x0, float x1, float y, float capMm, juce::Colour c, float px)
{
	const float w = x1 - x0, cap = capMm * px, t = juce::jmax(1.0f, 0.11f * cap);
	const auto X = [&](float f) { return x0 + f * w; };
	const juce::PathStrokeType stroke(t, juce::PathStrokeType::mitered, juce::PathStrokeType::square);
	g.setColour(c);
	if (kind == "power") {
		const float base = y + cap / 2;
		const auto button = [&](float b0, float b1, float c0, float c1, float h) {
			juce::Path p;
			p.startNewSubPath(X(b0), base);
			p.lineTo(X(b1), base);
			p.startNewSubPath(X(c0), base);
			p.lineTo(X(c0), base - h);
			p.lineTo(X(c1), base - h);
			p.lineTo(X(c1), base);
			g.strokePath(p, stroke);
		};
		button(0.0f, 0.162f, 0.022f, 0.140f, 0.3f * cap);
		button(0.515f, 0.676f, 0.529f, 0.662f, cap);
		drawText(g, "ON/", {X(0.309f), y}, capMm, c, true, 0, px);
		drawText(g, "OFF", {X(0.868f), y}, capMm, c, true, 0, px);
	} else if (kind == "dc") {
		const float cx = X(0.5f), r = 0.145f * w, ri = 0.08f * w;
		g.fillRect(juce::Rectangle<float>(X(0.0f), y - 0.8f * t, 0.108f * w, 1.6f * t));
		juce::Path p;
		p.startNewSubPath(X(0.203f), y);
		p.lineTo(cx - r, y);
		p.addCentredArc(cx, y, r, r, 0, juce::MathConstants<float>::halfPi + 0.7f, juce::MathConstants<float>::twoPi + juce::MathConstants<float>::halfPi - 0.7f, true);
		p.addEllipse(cx - ri, y - ri, 2 * ri, 2 * ri);
		p.startNewSubPath(cx + ri, y);
		p.lineTo(X(0.797f), y);
		const float pc = X(0.912f), arm = 0.074f * w;
		p.startNewSubPath(pc - arm, y);
		p.lineTo(pc + arm, y);
		p.startNewSubPath(pc, y - arm);
		p.lineTo(pc, y + arm);
		g.strokePath(p, juce::PathStrokeType(t));
	}
}

// The panel's keys by name (docs/panel.json) and their place in the matrix (core/board.h).
const std::map<juce::String, int> &keyIds()
{
	static const std::map<juce::String, int> ids = {
		{"PATTERN", kPattern},   {"SONG", kSong},        {"UTILITY", kUtility},    {"TEMPO", kTempo},     {"PAD BANK", kPadBank},
		{"VOICE EDIT", kVoiceEdit}, {"MACRO REC", kMacroRec}, {"PAGE-", kPageMinus}, {"PAGE+", kPagePlus}, {"MACRO", kMacro},
		{"EXIT", kExit},         {"ENTER", kEnter},      {"7", kNum7},             {"8", kNum8},          {"9", kNum9},
		{"4", kNum4},            {"5", kNum5},           {"6", kNum6},             {"1", kNum1},          {"2", kNum2},
		{"3", kNum3},            {"PAGE", kPage},        {"0", kNum0},             {"-", kMinus},         {"REC", kRec},
		{"STOP/CONTINUE", kStop}, {"START", kStart},     {"DEC", kDec},            {"INC", kInc},         {"<", kLeft},
		{">", kRight},           {"SENSE", kSense},      {"CLEAR", kClear}};
	return ids;
}

// The pads by their panel letter.
int padOf(const juce::String &letter)
{
	static const std::map<juce::String, int> pads = {{"A", kPadA}, {"B", kPadB}, {"C", kPadC}, {"D", kPadD}, {"E", kPadE}, {"F", kPadF},
	                                                 {"G", kPadG}, {"H", kPadH}, {"I", kPadI}, {"J", kPadJ}, {"K", kPadK}, {"L", kPadL}};
	const auto it = pads.find(letter);
	return it == pads.end() ? -1 : it->second;
}

// The computer keys (as on a US keyboard): the panel key by its ry30::Key, or a pad as kPadBase +
// ry30::Pad. The pads' two rows on Q .. Y and A .. H, as they sit on the panel.
struct ComputerKey {
	juce::juce_wchar c;
	int control;
};
const std::vector<ComputerKey> &computerKeys()
{
	constexpr int P = RY30Processor::kPadBase;
	static const std::vector<ComputerKey> keys = {
		{'q', P + kPadA}, {'w', P + kPadB}, {'e', P + kPadC}, {'r', P + kPadD}, {'t', P + kPadE}, {'y', P + kPadF},
		{'a', P + kPadG}, {'s', P + kPadH}, {'d', P + kPadI}, {'f', P + kPadJ}, {'g', P + kPadK}, {'h', P + kPadL},
		// the keypad
		{'1', kNum1}, {'2', kNum2}, {'3', kNum3}, {'4', kNum4}, {'5', kNum5}, {'6', kNum6}, {'7', kNum7}, {'8', kNum8}, {'9', kNum9},
		{'0', kNum0}, {'-', kMinus}, {'=', kPage},
		// the modes and pages, as their block sits
		{'u', kPattern}, {'i', kSong}, {'o', kUtility}, {'j', kTempo}, {'k', kPadBank}, {'l', kVoiceEdit},
		{'m', kMacroRec}, {'[', kPageMinus}, {']', kPagePlus}, {'n', kMacro}, {'b', kExit},
		// the transport, SENSE
		{'z', kStart}, {'x', kStop}, {'c', kRec}, {'v', kSense}};
	return keys;
}

juce::String keyName(juce::juce_wchar c)
{
	switch (c) {
	case '-': return "minus";
	case '=': return "equals";
	case '[': return "[";
	case ']': return "]";
	default: return juce::String::charToString(juce::CharacterFunctions::toUpperCase(c));
	}
}

} // namespace

std::vector<lemus::ArtworkPlace> artworkPlaces()
{
	std::vector<lemus::ArtworkPlace> places;
	for (const auto &l : *panel()["logos"].getArray()) {
		const auto box = boxOf(l["box"]);
		const auto place = l["place"].toString();
		places.push_back({place, place == "maker" ? "yamaha" : "ry30", l["label"].toString(), box.getWidth(), box.getHeight()});
	}
	return places;
}

juce::Rectangle<float> HardwareView::Slider::capBox() const
{
	const float v = param != nullptr ? param->getValue() : 0.5f;
	const float travel = slot.getHeight() - capH;
	const float y = slot.getBottom() - capH / 2 - travel * v;
	return juce::Rectangle<float>(wheel ? slot.getWidth() : slot.getWidth() + 3.6f, capH).withCentre({slot.getCentreX(), y});
}

HardwareView::HardwareView(RY30Processor &p) : m_proc(p), m_bar(kWidth, kPanelHeight, kBarHeight)
{
	m_panel = panel();
	m_width = kWidth;
	m_panelHeight = kPanelHeight;
	const auto &geo = m_panel["geometry"];
	const auto &legends = m_panel["legends"];
	for (const auto &k : *geo["keys"].getArray()) {
		PanelKey key;
		key.name = k["name"].toString();
		key.key = keyIds().at(key.name);
		key.box = boxOf(k["box"]);
		for (const auto &l : *legends[juce::Identifier(key.name)].getArray())
			key.legend.add(l.toString());
		m_keys.push_back(key);
	}
	for (const auto &pd : *geo["pads"].getArray()) {
		PanelKey key;
		key.letter = pd["letter"].toString();
		key.pad = padOf(key.letter);
		key.name = pd["name"].toString();
		key.box = boxOf(pd["box"]);
		key.colour = "pad";
		m_keys.push_back(key);
	}
	{
		Slider w;
		w.id = RY30Processor::kWheelId;
		w.name = p.params().getParameter(RY30Processor::kWheelId)->getName(64).toUpperCase();
		w.slot = boxOf(geo["wheel"]);
		w.capH = 4.0f;
		w.wheel = true;
		w.param = p.params().getParameter(RY30Processor::kWheelId);
		m_sliders.push_back(w);
	}
	for (const char *id : {RY30Processor::kVolumeId, RY30Processor::kDataId}) {
		Slider s;
		s.id = id;
		s.name = p.params().getParameter(id)->getName(64).toUpperCase();
		s.slot = boxOf(geo[juce::Identifier(id)]);
		s.capH = 7.0f;
		s.param = p.params().getParameter(id);
		m_sliders.push_back(s);
	}
	m_selectorSlot = boxOf(geo["selector"]);
	for (int i = 0; i < kSelectorPositions; ++i)
		m_selectorY[size_t(i)] = num(m_panel["print"]["selector"]["y"][i]);
	m_selector = p.params().getParameter(RY30Processor::kSelectorId);
	for (const auto &j : *m_panel["rear"]["jacks"].getArray()) {
		Jack jack;
		jack.name = j["name"].toString();
		jack.kind = j["kind"].toString();
		jack.x = num(j["x"]);
		jack.y = num(j["y"]);
		jack.w = num(j["w"], num(j["d"]));
		jack.h = num(j["h"], num(j["d"]));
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
			m_proc.setKey(RY30Processor::kPadBase + k.pad, down, m_soft ? 0.35f : 1.0f);
		else
			m_proc.setKey(k.key, down);
	});
	// (the app has no transport to follow: the unit takes MIDI clock from the MIDI input there)
	m_barSync = m_bar.add(lemus::panel::Bar::kSyncList, lemus::panel::syncTip("the RY30", "MIDI sync, run from the DAW's transport", RY30Processor::standaloneApp()));
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: the jacks, POWER and a footswitch");
	setSize(kWidth, kPanelHeight + kBarHeight);
	setWantsKeyboardFocus(true);
	setOpaque(true);
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_held.releaseAll(true);
	if (m_footJack >= 0)
		m_proc.setFootswitch(false);
}

juce::Colour HardwareView::colour(const juce::String &name) const
{
	const auto v = m_panel["colours"][juce::Identifier(name)];
	return v.isVoid() ? juce::Colours::magenta : hex(v.toString());
}

void HardwareView::timerCallback()
{
	const auto was = m_display;
	m_display = m_proc.display();
	++m_blink;
	Shown now;
	now.valid = true;
	now.blinkPhase = m_display.on && m_display.blink && m_display.cursor >= 0 && (m_blink / 8) % 2 == 0;
	now.powered = m_proc.powered();
	now.romLoaded = m_proc.romLoaded();
	now.sync = lemus::panel::syncOf(m_proc.synced(), m_proc.patterns());
	now.footswitch = m_display.footswitch;
	for (size_t i = 0; i < m_keys.size(); ++i) {
		const auto &k = m_keys[i];
		now.keys.push_back(m_held.down(int(i)) || (k.pad >= 0 && m_display.pads[size_t(k.pad)]) || (k.pad < 0 && m_display.keys[size_t(k.key)]));
	}
	for (const auto &j : m_jacks)
		if (j.out >= 2)
			now.indiv.push_back(m_proc.indivOn(j.out - 2));
	for (const auto &sl : m_sliders)
		now.params.push_back(sl.param != nullptr ? sl.param->getValue() : 0.0f);
	now.params.push_back(m_selector != nullptr ? m_selector->getValue() : 0.0f);
	now.status = status();

	// the panel as a whole: the power, the ROMs, a setting from the host (automation, a state)
	if (!m_shown.valid || now.powered != m_shown.powered || now.romLoaded != m_shown.romLoaded || now.sync != m_shown.sync ||
	    now.footswitch != m_shown.footswitch || now.indiv != m_shown.indiv || now.params != m_shown.params) {
		repaint();
	} else {
		if (now.status != m_shown.status)
			repaint(0, m_panelHeight, getWidth(), getHeight() - m_panelHeight);
		if (!m_rear) {
			const auto &geo = m_panel["geometry"];
			// the LCD
			if (std::memcmp(was.text, m_display.text, sizeof was.text) != 0 || std::memcmp(was.cgram, m_display.cgram, sizeof was.cgram) != 0 ||
			    was.on != m_display.on || was.cursor != m_display.cursor || was.underline != m_display.underline || was.blink != m_display.blink ||
			    now.blinkPhase != m_shown.blinkPhase)
				repaint(toView(boxOf(geo["lcd_bezel"])).getSmallestIntegerContainer().expanded(2));
			// the LEDs, with their glow
			const float d = num(m_panel["led_d"], 2.2f);
			for (const auto &l : *m_panel["leds"].getArray()) {
				const bool beat = l["led"].toString() == "beat";
				if (beat ? was.beatLed != m_display.beatLed : was.senseLed != m_display.senseLed)
					repaint(toView(juce::Rectangle<float>(d, d).withCentre(pointOf(l["c"]))).getSmallestIntegerContainer().expanded(5));
			}
			// the keys and pads
			for (size_t i = 0; i < m_keys.size(); ++i)
				if (now.keys[i] != m_shown.keys[i])
					repaint(toView(m_keys[i].box.expanded(1.0f)).getSmallestIntegerContainer());
		}
	}
	m_shown = std::move(now);
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_rear)
		paintRear(g);
	else
		paintFront(g);
	drawBar(g);
	if (m_help)
		lemus::panel::drawHelp(g, getLocalBounds().toFloat().withHeight(float(kPanelHeight)), "RY30", lemus::panel::byPlace(helpLines()), barMono());
	else
		drawTip(g);
}

void HardwareView::paintFront(juce::Graphics &g)
{
	const auto &geo = m_panel["geometry"];
	const auto &pr = m_panel["print"];
	g.fillAll(juce::Colour(0xff17181b));
	// the case: its footprint, the sloped sides and front, the top face, the raised band at the back
	g.setColour(colour("edge"));
	g.fillRoundedRectangle(toView({0, 0, kWidthMm, kHeightMm}), 3.0f * kPx);
	const auto face = boxOf(geo["top_face"]);
	const auto band = boxOf(geo["rear_band"]);
	g.setColour(colour("case"));
	g.fillRoundedRectangle(toView(face.withTop(band.getY())), 2.0f * kPx);
	g.setColour(colour("face"));
	g.fillRoundedRectangle(toView(face), 2.0f * kPx);
	g.setColour(colour("rear_band"));
	g.fillRoundedRectangle(toView(band), 1.5f * kPx);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillRect(toView({face.getX(), band.getBottom(), face.getWidth(), 0.6f}));
	g.setColour(juce::Colours::white.withAlpha(0.06f));
	g.fillRect(toView({face.getX(), face.getY(), face.getWidth(), 0.4f}));

	// the band's print: the jacks behind it
	{
		const auto print = colour("print");
		const float cap = num(pr["rear_cap"], 1.1f);
		const float y0 = num(pr["rear_band_y"][0]), y1 = num(pr["rear_band_y"][1]);
		for (const auto &t : *pr["rear_band"].getArray()) {
			const float y = int(t["line"]) == 0 ? y0 : y1;
			if (t.hasProperty("mark")) {
				drawMark(g, t["mark"].toString(), num(t["x0"]) * kPx, num(t["x1"]) * kPx, (band.getY() + y) * kPx, cap, print, kPx);
				continue;
			}
			drawText(g, t["text"].toString(), {num(t["x"]) * kPx, (band.getY() + y) * kPx}, cap, print, true);
			if (t.hasProperty("rule")) {
				g.setColour(print);
				g.fillRect(toView({num(t["rule"][0]), band.getY() + num(t["rule_y"]) - 0.15f, num(t["rule"][1]) - num(t["rule"][0]), 0.3f}));
			}
		}
	}

	// the brand marks: the user's artwork, or none; the tagline as printed
	for (const auto &l : *m_panel["logos"].getArray()) {
		const auto place = l["place"].toString();
		const auto it = m_logos.find(place == "maker" ? juce::String("yamaha") : juce::String("ry30"));
		if (it == m_logos.end())
			continue;
		const auto box = toView(boxOf(l["box"]));
		if (it->second.picture != nullptr)
			it->second.picture->drawWithin(g, box);
		else {
			g.setColour(colour("print"));
			g.fillPath(it->second.outline, juce::AffineTransform::scale(kPx));
		}
	}
	{
		const auto t = pr["tagline"];
		const auto mm = boxOf(t["box"]);
		drawText(g, t["text"].toString(), toView(mm).getCentre(), mm.getHeight(), colour("print"), true, mm.getWidth() * kPx);
	}

	drawLcd(g);

	// the LEDs: red
	{
		const float d = num(m_panel["led_d"], 2.2f);
		for (const auto &l : *m_panel["leds"].getArray()) {
			const bool lit = l["led"].toString() == "beat" ? m_display.beatLed : m_display.senseLed;
			const auto r = toView(juce::Rectangle<float>(d, d).withCentre(pointOf(l["c"])));
			g.setColour(juce::Colours::black.withAlpha(0.6f));
			g.fillEllipse(r.expanded(1.0f));
			g.setColour(lit ? colour("led_on") : colour("led_off"));
			g.fillEllipse(r);
			if (lit) {
				g.setColour(colour("led_on").withAlpha(0.25f));
				g.fillEllipse(r.expanded(3.0f));
			}
		}
	}

	// the keys and pads, the print round them
	const auto print = colour("print");
	const float labelCap = num(pr["label_cap"], 1.2f);
	for (size_t i = 0; i < m_keys.size(); ++i) {
		const auto &k = m_keys[i];
		const bool down = m_held.down(int(i)) || (k.pad >= 0 && m_display.pads[size_t(k.pad)]) || (k.pad < 0 && m_display.keys[size_t(k.key)]);
		drawKey(g, k, down, int(i) == m_hoverKey);
		if (k.pad >= 0)
			continue;
		if (const auto a = pr["above"][juce::Identifier(k.name)]; !a.isVoid())
			drawText(g, a.toString(), {k.box.getCentreX() * kPx, (k.box.getY() - num(pr["above_gap"])) * kPx}, labelCap, print, true);
		if (const auto b = pr["below"][juce::Identifier(k.name)]; !b.isVoid())
			drawText(g, b.toString(), {k.box.getCentreX() * kPx, (k.box.getBottom() + num(pr["below_gap"])) * kPx}, labelCap, print, true);
	}

	// the wheel: the case dips above and below it, in a cut-out as wide as the wheel, and rises to a
	// rounded cheek either side, as tall as its middle
	{
		const auto face = colour("face");
		const auto r = toView(boxOf(geo["wheel_recess"]));
		g.setGradientFill(juce::ColourGradient(face.brighter(0.18f), 0, r.getY(), face.darker(0.35f), 0, r.getY() + r.getHeight() * 0.18f, false));
		g.fillRect(r.withHeight(r.getHeight() / 2));
		g.setGradientFill(juce::ColourGradient(face.darker(0.35f), 0, r.getBottom() - r.getHeight() * 0.18f, face.brighter(0.08f), 0, r.getBottom(), false));
		g.fillRect(r.withTrimmedTop(r.getHeight() / 2));
		g.setColour(juce::Colours::black.withAlpha(0.5f));
		g.drawRect(r, 1.0f);
		for (const auto &h : *geo["wheel_humps"].getArray()) {
			const auto b = toView(boxOf(h));
			juce::ColourGradient round(face.darker(0.5f), 0, b.getY(), face.darker(0.3f), 0, b.getBottom(), false);
			round.addColour(0.5, face.brighter(0.16f));
			g.setGradientFill(round);
			g.fillRoundedRectangle(b, 1.0f * kPx);
			g.setColour(juce::Colours::black.withAlpha(0.6f));
			g.drawRoundedRectangle(b, 1.0f * kPx, 1.0f);
		}
	}
	for (size_t i = 0; i < m_sliders.size(); ++i)
		drawSlider(g, m_sliders[i], int(i) == m_hoverSlider || int(i) == m_dragSlider);
	drawSelector(g, m_hoverSelector);
}

void HardwareView::drawLcd(juce::Graphics &g)
{
	const auto &geo = m_panel["geometry"];
	const auto &l = m_panel["lcd"];
	g.setColour(colour("lcd_bezel"));
	g.fillRoundedRectangle(toView(boxOf(geo["lcd_bezel"])), 1.5f * kPx);
	const auto glass = boxOf(geo["lcd_window"]);
	const bool on = m_proc.powered() && m_proc.romLoaded();
	const auto lit = colour("lcd_lit"), ink = colour("lcd_ink");
	g.setColour(on ? lit : colour("lcd_off"));
	g.fillRect(toView(glass));
	if (!on || !m_display.on)
		return;
	// 24 x 2 cells of 5 x 8 dots: codes 0-15 the firmware's own characters (CGRAM), the rest the
	// HD44780's character ROM; the cursor an underline (row 8) or the whole cell blinking. Drawn into
	// an image at the screen's resolution with a clear margin and put down 1:1 (common_gotchas.md,
	// "Blurred LCD dots", "Uneven LCD dots"), as machines/r100 and machines/h3000 draw theirs. From 2
	// pixels a dot, where whole ones keep a character's width within a pixel, every dot is the same
	// whole number of pixels and every character the same whole number of pixels from the next, a
	// pixel clear of it, with a pixel between dots only from 4 a dot (at 3 the gap pales the text).
	// Otherwise each dot fills its cell by area, in the ink its dot and gap average to, from each
	// character's corner on a whole pixel: rounded on its own, a dot came out one pixel here and two
	// there (a T's stem looked bold).
	constexpr int kCols = kLcdColumns;
	constexpr float kGap = 0.05f; // mm between dots
	const float pitch = num(l["pitch"], 3.22f), cw = num(l["char"][0], 2.72f), ch = num(l["char"][1], 4.9f), rowPitch = num(l["row_pitch"], 5.9f);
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
	const int gap = juce::jmin(px, py) >= 4 ? 1 : 0;
	const int w = area ? int(std::ceil(pitch * (kCols - 1) * k + 5 * fx)) : (kCols - 1) * ax + 5 * px;
	const int h = area ? int(std::ceil(rowPitch * k + 8 * fy)) : ay + 8 * py;
	constexpr int kMargin = 2;
	// A software image: on Windows a native one is drawn on the graphics card, and JUCE copies each back
	// to memory once drawn, the host's UI thread waiting, at every redraw.
	juce::Image img(juce::Image::ARGB, w + 2 * kMargin, h + 2 * kMargin, true, juce::SoftwareImageType());
	juce::RectangleList<float> dots, blanks;
	for (int line = 0; line < 2; ++line)
		for (int i = 0; i < kCols; ++i) {
			const uint8_t c = m_display.text[line][i];
			const uint8_t *rows = c < 0x10 ? m_display.cgram + (c & 7) * 8 : font.size() == 4096 ? font.data() + c * 16 : nullptr;
			const bool cursorHere = m_display.cursor == line * kCols + i;
			const int ox = kMargin + (area ? juce::roundToInt(pitch * float(i) * k) : i * ax);
			const int oy = kMargin + (area ? juce::roundToInt(rowPitch * float(line) * k) : line * ay);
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
		const float cover = area ? (1 - kGap * 5 / (cw + kGap)) * (1 - kGap * 8 / (ch + kGap)) : 1.0f;
		juce::Graphics ig(img);
		ig.setColour(lit.interpolatedWith(ink, 0.07f * cover));
		ig.fillRectList(blanks);
		ig.setColour(lit.interpolatedWith(ink, cover));
		ig.fillRectList(dots);
	}
	// centred on the glass, its corner on a whole screen pixel
	const auto mid = toView(glass).getCentre() * s;
	const float x0 = std::round(mid.x - float(w) / 2) - kMargin, y0 = std::round(mid.y - float(h) / 2) - kMargin;
	const juce::Graphics::ScopedSaveState state(g);
	g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
	g.drawImageTransformed(img, juce::AffineTransform::translation(x0, y0).scaled(1.0f / s));
}

void HardwareView::drawKey(juce::Graphics &g, const PanelKey &k, bool down, bool hover)
{
	auto r = toView(k.box);
	const bool pad = k.pad >= 0;
	const float radius = (pad ? 0.8f : 1.2f) * kPx;
	g.setColour(juce::Colours::black.withAlpha(0.5f));
	g.fillRoundedRectangle(r.translated(0, down ? 0.6f : 1.6f), radius);
	if (down)
		r = r.translated(0, 1.0f);
	auto face = pad ? colour("pad") : colour("key");
	if (down)
		face = face.darker(0.25f);
	else if (hover)
		face = face.brighter(pad ? 0.08f : 0.35f);
	g.setColour(face);
	g.fillRoundedRectangle(r, radius);
	if (!pad) { // the keys' bevel catches the light: a grey rim round each
		g.setColour(colour("key_rim").withAlpha(down ? 0.5f : 0.8f));
		g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
	}
	g.setColour(juce::Colours::white.withAlpha(pad ? 0.12f : 0.10f));
	g.drawLine(r.getX() + 2, r.getY() + 1.0f, r.getRight() - 2, r.getY() + 1.0f, 1.0f);
	g.setColour(juce::Colours::black.withAlpha(0.25f));
	g.drawLine(r.getX() + 2, r.getBottom() - 0.8f, r.getRight() - 2, r.getBottom() - 0.8f, 1.2f);
	const auto &pr = m_panel["print"];
	if (pad) {
		// the letter in the top-left corner, the name in the middle
		const auto ink = colour("pad_legend");
		drawText(g, k.letter, {r.getX() + num(pr["letter_at"][0]) * kPx, r.getY() + num(pr["letter_at"][1]) * kPx}, num(pr["letter_cap"]), ink, true);
		drawText(g, k.name, {r.getCentreX(), r.getY() + num(pr["pad_name_y"]) * kPx}, num(pr["pad_cap"]), ink, true, r.getWidth() - 3 * kPx);
		return;
	}
	const auto ink = k.name == "REC" ? colour("rec_legend") : colour("key_legend");
	const float cap = num(pr["key_cap"], 1.3f);
	const float maxW = r.getWidth() - 1.6f * kPx;
	if (k.name == "<" || k.name == ">") {
		// a triangle each way
		juce::Path t;
		const float w = 2.6f * kPx, h = 3.0f * kPx;
		const auto c = r.getCentre();
		if (k.name == "<")
			t.addTriangle(c.x - w / 2, c.y, c.x + w / 2, c.y - h / 2, c.x + w / 2, c.y + h / 2);
		else
			t.addTriangle(c.x + w / 2, c.y, c.x - w / 2, c.y - h / 2, c.x - w / 2, c.y + h / 2);
		g.setColour(ink);
		g.fillPath(t);
		return;
	}
	if (k.legend.size() == 1)
		drawText(g, k.legend[0], r.getCentre(), cap, ink, true, maxW);
	else if (k.legend[0].length() == 1 && k.legend.size() == 2) {
		// the keypad: the digit on the left, its letters on the right
		drawText(g, k.legend[0], {r.getX() + r.getWidth() * num(pr["digit_x"]), r.getCentreY()}, num(pr["digit_cap"]), ink, true);
		drawText(g, k.legend[1], {r.getX() + r.getWidth() * num(pr["letters_x"]), r.getCentreY()}, num(pr["letters_cap"]), ink, true, r.getWidth() * 0.5f);
	} else {
		const float half = cap * 0.95f * kPx;
		drawText(g, k.legend[0], {r.getCentreX(), r.getCentreY() - half}, cap, ink, true, maxW);
		drawText(g, k.legend[1], {r.getCentreX(), r.getCentreY() + half}, cap, ink, true, maxW);
	}
}

void HardwareView::drawSlider(juce::Graphics &g, const Slider &s, bool hover)
{
	if (s.wheel) {
		// the wheel: its edge through the slot, ribbed, rolled as far as the parameter says
		const auto r = toView(s.slot);
		g.setColour(colour("slot"));
		g.fillRoundedRectangle(r.expanded(0.6f * kPx), 1.0f * kPx);
		g.setColour(hover ? colour("wheel").brighter(0.25f) : colour("wheel"));
		g.fillRoundedRectangle(r, 2.0f * kPx);
		const float v = s.param != nullptr ? s.param->getValue() : 0.5f; // 0.5 centre
		const float pitch = 2.0f * kPx, shift = (v - 0.5f) * 4.0f * pitch;
		g.saveState();
		g.reduceClipRegion(r.toNearestInt());
		for (float y = r.getY() - pitch + std::fmod(shift + 100 * pitch, pitch); y < r.getBottom() + pitch; y += pitch) {
			// the ribs bunch towards the ends, as on a cylinder
			const float t = (y - r.getCentreY()) / (r.getHeight() / 2);
			const float shade = juce::jlimit(0.0f, 1.0f, 1.0f - t * t);
			g.setColour(colour("wheel_rib").withMultipliedAlpha(0.3f + 0.7f * shade));
			g.fillRect(juce::Rectangle<float>(r.getX() + 1, y, r.getWidth() - 2, 0.6f * kPx));
		}
		g.restoreState();
		return; // no centre mark: neither the drawing nor the photos show one
	}
	const auto slot = toView(s.slot.withSizeKeepingCentre(1.6f, s.slot.getHeight()));
	g.setColour(colour("slot"));
	g.fillRoundedRectangle(slot, 0.8f * kPx);
	// the scale beside it: evenly spaced ticks, all one length
	const auto &sc = m_panel["print"]["scale"];
	const int ticks = int(sc["count"]);
	g.setColour(colour("print").withAlpha(0.7f));
	for (int i = 0; i < ticks; ++i) {
		const float y = s.slot.getY() + num(sc["y"][0]) + (num(sc["y"][1]) - num(sc["y"][0])) * float(i) / float(ticks - 1);
		g.fillRect(toView({s.slot.getRight() + num(sc["dx"]), y - 0.15f, num(sc["len"]), 0.3f}));
	}
	drawText(g, s.name, {s.slot.getCentreX() * kPx, num(m_panel["print"]["sliders"]["y"]) * kPx}, num(m_panel["print"]["label_cap"], 1.2f),
	         colour("print"), true);
	const auto cap = toView(s.capBox());
	g.setColour(juce::Colours::black.withAlpha(0.5f));
	g.fillRoundedRectangle(cap.translated(1.0f, 2.0f), 2.0f);
	g.setColour(hover ? colour("cap").brighter(0.3f) : colour("cap"));
	g.fillRoundedRectangle(cap, 2.0f);
	g.setColour(colour("cap_line"));
	g.fillRect(cap.withSizeKeepingCentre(cap.getWidth() - 4, 1.0f));
}

void HardwareView::drawSelector(juce::Graphics &g, bool hover)
{
	// the PARAMETER selector: a slide switch, its knob at the position chosen, the names beside it
	const auto slot = toView(m_selectorSlot.withSizeKeepingCentre(2.2f, m_selectorSlot.getHeight()));
	g.setColour(colour("slot"));
	g.fillRoundedRectangle(slot, 1.0f * kPx);
	const auto &sel = m_panel["print"]["selector"];
	const auto print = colour("print");
	const float x = num(sel["x"]), cap = num(m_panel["print"]["label_cap"], 1.2f);
	for (int i = 0; i < kSelectorPositions; ++i) {
		const float y = m_selectorY[size_t(i)];
		g.setColour(print);
		g.fillRect(toView({num(sel["dash"][0]), y - 0.15f, num(sel["dash"][1]) - num(sel["dash"][0]), 0.3f}));
		const auto name = sel["names"][i].toString();
		const auto font = legendFont(cap, true);
		juce::GlyphArrangement ga;
		ga.addLineOfText(font, name, 0, 0);
		const auto b = ga.getBoundingBox(0, -1, true);
		g.setColour(print);
		ga.draw(g, juce::AffineTransform::translation(-b.getX() + x * kPx, (y + cap / 2) * kPx));
	}
	const int pos = m_selector != nullptr ? juce::roundToInt(m_selector->convertFrom0to1(m_selector->getValue())) : 0;
	const auto knob = toView(juce::Rectangle<float>(m_selectorSlot.getWidth() * 0.75f, 4.6f).withCentre({m_selectorSlot.getCentreX(), m_selectorY[size_t(juce::jlimit(0, 4, pos))]}));
	g.setColour(juce::Colours::black.withAlpha(0.5f));
	g.fillRoundedRectangle(knob.translated(1.0f, 2.0f), 2.0f);
	g.setColour(hover ? colour("cap").brighter(0.3f) : colour("cap"));
	g.fillRoundedRectangle(knob, 2.0f);
	g.setColour(colour("cap_line"));
	g.fillRect(knob.withSizeKeepingCentre(knob.getWidth() - 4, 1.0f));
}

float HardwareView::rearScale() const { return float(kWidth) / num(m_panel["rear"]["size"][0]); }

// The rear and the tags hanging under it, centred in the panel's height.
juce::Point<float> HardwareView::rearOrigin() const
{
	const float h = num(m_panel["rear"]["bottom"]) * rearScale() + kTagRowY[2] + kTagH;
	return {0, std::round((float(kPanelHeight) - h) / 2)};
}

juce::Rectangle<float> HardwareView::jackBox(const Jack &j) const
{
	const float s = rearScale();
	return juce::Rectangle<float>(j.w * s, j.h * s).withCentre(rearOrigin() + juce::Point<float>(j.x, j.y) * s);
}

// The rear seen from behind, as the owner's manual draws it (docs/panel.json "rear",
// tools/panel/rear.py): the top section with the jacks' names, the ledge, the recessed jack panel
// between the side brackets, the feet. Flat: no shading, a dark line where parts meet.
void HardwareView::paintRear(juce::Graphics &g)
{
	const auto &rear = m_panel["rear"];
	const float s = rearScale();
	const auto o = rearOrigin();
	const auto toView = juce::AffineTransform::scale(s).translated(o);
	const auto view = [&](juce::Rectangle<float> mm) { return mm.transformedBy(toView); };
	const auto at = [&](float x, float y) { return o + juce::Point<float>(x, y) * s; };
	const auto pt = [](const juce::var &v) { return juce::Point<float>(num(v[0]), num(v[1])); };
	g.fillAll(juce::Colour(0xff17181b));
	const float w = num(rear["size"][0]), bottom = num(rear["bottom"]);
	const auto line = juce::Colours::black.withAlpha(0.6f);
	const float lw = juce::jmax(1.0f, 0.25f * s);

	// the feet and the tab under the WAVE CARD slot
	g.setColour(colour("edge"));
	for (const auto &f : *rear["feet"].getArray())
		g.fillRect(view({num(f[0]), bottom - 0.5f, num(f[1]) - num(f[0]), num(rear["feet_bottom"]) - bottom + 0.5f}));
	{
		const auto &t = rear["tab"];
		g.fillRect(view({num(t[0]), bottom - 0.5f, num(t[1]) - num(t[0]), num(t[2]) - bottom + 0.5f}));
	}

	// the case under the ledge: a side bracket at each end, the sides down to the bottom
	const auto &b = rear["bracket"];
	const auto o0 = pt(b["outer"][0]), o1 = pt(b["outer"][1]), corner = pt(b["corner"]);
	const float inner = num(b["inner"]), bb = num(b["bottom"]);
	const auto s0 = pt(rear["side_below"][0]), s1 = pt(rear["side_below"][1]);
	const auto mirror = [w](juce::Point<float> p) { return juce::Point<float>(w - p.x, p.y); };
	juce::Path lower;
	lower.startNewSubPath(o0);
	lower.lineTo(o1);
	lower.quadraticTo({o1.x + 0.6f, bb}, corner);
	lower.lineTo(s0);
	lower.lineTo(s1);
	lower.lineTo(mirror(s1));
	lower.lineTo(mirror(s0));
	lower.lineTo(mirror(corner));
	lower.quadraticTo(mirror({o1.x + 0.6f, bb}), mirror(o1));
	lower.lineTo(mirror(o0));
	lower.closeSubPath();
	g.setColour(colour("case"));
	g.fillPath(lower, toView);
	g.setColour(line);
	g.strokePath(lower, juce::PathStrokeType(lw), toView);
	// the recessed panel the jacks are in
	juce::Path panel;
	const auto &pn = rear["panel"];
	panel.startNewSubPath(pt(pn[0]));
	for (int i = 1; i < pn.size(); ++i)
		panel.lineTo(pt(pn[i]));
	panel.closeSubPath();
	g.setColour(colour("face"));
	g.fillPath(panel, toView);
	g.setColour(line);
	g.strokePath(panel, juce::PathStrokeType(lw), toView);
	for (const float x : {inner, w - inner})
		g.drawLine(juce::Line<float>(at(x, o0.y), at(x, bb)), lw);
	g.setColour(colour("slot"));
	for (const auto &sl : *rear["slots"].getArray()) {
		const auto r = view({num(sl[0]), num(sl[1]), num(sl[2]), num(sl[3])});
		g.fillRoundedRectangle(r, r.getHeight() / 2);
	}

	// the top section, its ends sloping in towards the top, and the ledge under it
	{
		const auto &t = rear["top"];
		const float tb = num(t["bottom"]), inset = num(t["inset"]), rad = num(t["radius"]);
		const float xr = inset * (1 - rad / tb); // the slope's x where the corner's curve starts
		juce::Path top;
		top.startNewSubPath(0, tb);
		top.lineTo(xr, rad);
		top.quadraticTo(inset, 0, inset + rad, 0);
		top.lineTo(w - inset - rad, 0);
		top.quadraticTo(w - inset, 0, w - xr, rad);
		top.lineTo(w, tb);
		top.closeSubPath();
		g.setColour(colour("case"));
		g.fillPath(top, toView);
		g.setColour(line);
		g.strokePath(top, juce::PathStrokeType(lw), toView);
		const float l0 = num(rear["ledge"][0]), l1 = num(rear["ledge"][1]);
		g.setColour(colour("rear_band"));
		g.fillRect(view({0, l0, w, l1 - l0}));
		g.setColour(line);
		g.drawLine(juce::Line<float>(at(0, l1), at(w, l1)), lw);
	}

	// the print: two lines of names, the rules over the groups, the POWER and DC marks
	const auto print = colour("print");
	const float cap = num(rear["label_cap"]);
	const float ly[2] = {num(rear["label_y"][0]), num(rear["label_y"][1])};
	for (const auto &t : *rear["print"].getArray()) {
		const float y = ly[int(t["line"]) == 0 ? 0 : 1];
		if (t.hasProperty("mark"))
			drawMark(g, t["mark"].toString(), at(num(t["x0"]), y).x, at(num(t["x1"]), y).x, at(0, y).y, cap, print, s);
		else
			drawText(g, t["text"].toString(), at(num(t["x"]), y), cap, print, true, 0, s);
	}
	g.setColour(print);
	for (const auto &r : *rear["rules"].getArray())
		g.fillRect(view({num(r[0]), num(rear["rule_y"]) - 0.15f, num(r[1]) - num(r[0]), 0.3f}));

	// the WAVE CARD slot, empty: no card's ROM is known dumped
	{
		const auto &c = rear["card"];
		const juce::Point<float> mid(num(c["x"]), num(c["y"]));
		g.setColour(juce::Colour(0xff0e0e0f));
		g.fillRect(view(juce::Rectangle<float>(num(c["w"]), num(c["h"])).withCentre(mid)));
		g.setColour(colour("slot"));
		g.fillRect(view(juce::Rectangle<float>(num(c["opening"][0]), num(c["opening"][1])).withCentre(mid)));
	}
	// the screws
	{
		const float d = num(rear["screw_d"]), head = num(rear["screw_head"]);
		for (const auto &sc : *rear["screws"].getArray()) {
			const auto c = at(num(sc[0]), num(sc[1]));
			g.setColour(line);
			g.drawEllipse(juce::Rectangle<float>(d * s, d * s).withCentre(c), lw);
			g.setColour(juce::Colour(0xff55575b));
			g.fillEllipse(juce::Rectangle<float>(head * s, head * s).withCentre(c));
			g.setColour(juce::Colour(0xff1a1a1c));
			const float arm = 0.32f * head * s, t = juce::jmax(1.0f, 0.4f * s);
			g.fillRect(juce::Rectangle<float>(2 * arm, t).withCentre(c));
			g.fillRect(juce::Rectangle<float>(t, 2 * arm).withCentre(c));
		}
	}

	// the jacks
	const auto metal = juce::Colour(0xff6e7075);
	for (int i = 0; i < int(m_jacks.size()); ++i) {
		const auto &j = m_jacks[size_t(i)];
		const auto &data = rear["jacks"][i];
		const auto r = jackBox(j);
		const auto c = r.getCentre();
		const auto circle = [&](float dMm) { return juce::Rectangle<float>(dMm * s, dMm * s).withCentre(c); };
		if (j.kind == "din") {
			g.setColour(juce::Colour(0xff151516));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff050505));
			g.fillEllipse(r.reduced(r.getWidth() * 0.18f));
			g.setColour(juce::Colour(0xff3a3a3c));
			for (int pin = 0; pin < 5; ++pin) {
				const float a = juce::MathConstants<float>::pi * (1.0f + 0.25f * float(pin));
				const auto p = c + juce::Point<float>(std::cos(a), std::sin(a)) * (r.getWidth() * 0.22f);
				g.fillEllipse(juce::Rectangle<float>(0.9f * s, 0.9f * s).withCentre(p));
			}
		} else if (j.kind == "phone") {
			// the hex nut seen flat (a point at each side), the bushing's ring, the socket
			juce::Path nut;
			nut.addPolygon(c, 6, r.getWidth() / 2, juce::MathConstants<float>::halfPi);
			nut.applyTransform(juce::AffineTransform::scale(1.0f, r.getHeight() / (r.getWidth() * std::sqrt(3.0f) / 2), c.x, c.y));
			g.setColour(metal);
			g.fillPath(nut);
			g.setColour(juce::Colour(0xff2a2b2e));
			g.fillEllipse(circle(num(data["rings"][0])));
			g.setColour(juce::Colour(0xff030303));
			g.fillEllipse(circle(num(data["rings"][1])));
		} else if (j.kind == "mini") {
			g.setColour(metal);
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff030303));
			g.fillEllipse(circle(num(data["hole"])));
		} else if (j.kind == "dc") {
			g.setColour(juce::Colour(0xff2a2b2e));
			g.fillRect(r);
			g.setColour(line);
			g.drawRect(r, lw);
			const auto sc = c + juce::Point<float>(0, num(data["socket"][0]) * s);
			const float sd = num(data["socket"][1]) * s;
			g.setColour(juce::Colour(0xff030303));
			g.fillEllipse(juce::Rectangle<float>(sd, sd).withCentre(sc));
			g.setColour(metal);
			g.fillEllipse(juce::Rectangle<float>(0.3f * sd, 0.3f * sd).withCentre(sc));
		} else if (j.kind == "button") {
			// the push switch: in when on, out when off (its rim then catches the light)
			const bool on = m_proc.powered();
			g.setColour(juce::Colour(0xff0b0b0c));
			g.fillEllipse(r);
			g.setColour(on ? juce::Colour(0xff1f2023) : juce::Colour(0xff3a3b3f));
			g.fillEllipse(r.reduced(r.getWidth() * 0.08f));
			g.setColour(juce::Colour(0xff1f2023));
			g.fillEllipse(r.reduced(r.getWidth() * 0.14f));
		}
		// a footswitch in FOOT SW while the mouse holds it
		if (j.foot && m_display.footswitch)
			drawPlug(g, c, s);
		if (i == m_hoverJack && (j.power || j.foot || j.out >= 0)) {
			g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
			g.drawEllipse(r.expanded(3), 2.0f);
		}
	}
	drawRearCables(g);
}

// The cables, as the TR-909's REAR draws them: OUTPUT L/MONO and R always (the main pair), and
// INDIV OUT 1 and 2 (the plug-in's two other outputs; a voice's OUTPUT ASSIGN sends it there). Each
// plug is seen end on over its jack, its cable hanging below the case to a tag naming the plug-in
// output it reaches, dashed when the DAW has that output off.
void HardwareView::drawRearCables(juce::Graphics &g)
{
	const float s = rearScale();
	const auto o = rearOrigin();
	const auto view = [&](float x, float y) { return o + juce::Point<float>(x, y) * s; };
	const float faceBottom = o.y + num(m_panel["rear"]["bottom"]) * s;
	const auto font = fonts::mono(11.0f);
	const float gap = 8.0f, edge = 8.0f;

	struct Cable {
		juce::Point<float> from;
		juce::String text;
		juce::Colour colour;
		bool on;
		float w, tx, ty;
	};
	std::vector<Cable> cables;
	const auto tagWidth = [&](const juce::String &t) {
		return juce::jmax(110.0f, juce::GlyphArrangement::getStringWidth(font, t) + 16.0f);
	};
	const Jack *mainR = nullptr, *mainL = nullptr;
	std::vector<const Jack *> outs;
	for (const auto &j : m_jacks) {
		if (j.out == 1)
			mainR = &j;
		else if (j.out == 0)
			mainL = &j;
		else if (j.out >= 2)
			outs.push_back(&j);
	}
	// the main pair: R's tag to the left of it, L/MONO's to the right (R is on the left, seen from
	// behind), both clear of the INDIV OUT cables hanging past them to the rows below
	float clear = -1e9f;
	for (const auto *j : outs)
		clear = juce::jmax(clear, view(j->x, 0).x);
	if (mainR != nullptr && mainL != nullptr) {
		const float w = tagWidth("Main R out"), ty = faceBottom + kTagRowY[0];
		const float rx = juce::jmax(edge + w / 2, view(mainR->x, 0).x - 40, clear + gap + w / 2);
		const float lx = juce::jmax(rx + w + gap, view(mainL->x, 0).x + 40);
		cables.push_back({view(mainR->x, mainR->y), "Main R out", juce::Colour(0xff7aa2f7), true, w, rx, ty});
		cables.push_back({view(mainL->x, mainL->y), "Main L out", juce::Colour(0xff7aa2f7), true, w, lx, ty});
	}
	// INDIV OUT 2 and 1, left to right, their tags in two rows so they never overlap
	std::sort(outs.begin(), outs.end(), [](const Jack *a, const Jack *b) { return a->x < b->x; });
	float rowEnd[2] = {-1e9f, -1e9f};
	for (const auto *j : outs) {
		const bool on = m_proc.indivOn(j->out - 2);
		const juce::String text = j->name + (on ? " output" : ": off in DAW");
		const float w = tagWidth(text), x = view(j->x, 0).x;
		float best = 1e9f;
		int row = 0;
		for (int r = 0; r < 2; ++r) {
			const float tx = juce::jmax(x, rowEnd[r] + gap + w / 2, edge + w / 2);
			if (tx < best - 0.5f) {
				best = tx;
				row = r;
			}
		}
		best = juce::jmin(best, float(kWidth) - edge - w / 2);
		rowEnd[row] = best + w / 2;
		cables.push_back({view(j->x, j->y), text, on ? lemus::panel::col::accent : juce::Colour(0xff9aa4b1), on, w, best, faceBottom + kTagRowY[1 + row]});
	}
	// a tag in the upper row moves aside for a cable hanging past it to the lower row
	for (auto &a : cables)
		for (const auto &b : cables)
			if (a.ty < b.ty && a.ty > faceBottom + kTagRowY[0] && std::abs(b.from.x - a.tx) < a.w / 2 + gap)
				a.tx = juce::jmax(edge + a.w / 2, b.from.x > a.tx ? b.from.x - gap - a.w / 2 : b.from.x + gap + a.w / 2);

	// the cables, then the plugs over their jacks, then the tags over everything
	const float lw = 2.25f * s;
	for (const auto &cb : cables) {
		const float drop = cb.ty - cb.from.y;
		juce::Path p;
		p.startNewSubPath(cb.from);
		p.cubicTo(cb.from.x, cb.from.y + drop * 0.6f, cb.tx, cb.ty - drop * 0.5f, cb.tx, cb.ty);
		g.setColour(juce::Colour(0xff2d2e33)); // lighter than the view behind it (0xff17181b), so it shows
		g.strokePath(p, juce::PathStrokeType(lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		g.setColour(juce::Colour(0xff5c5e65));
		g.strokePath(p, juce::PathStrokeType(0.6f * s * 0.5f), juce::AffineTransform::translation(-0.25f * s, 0));
	}
	for (const auto &cb : cables)
		drawPlug(g, cb.from, s);
	g.setFont(font);
	for (const auto &cb : cables) {
		const juce::Rectangle<float> tag(cb.tx - cb.w / 2, cb.ty, cb.w, kTagH);
		g.setColour(juce::Colour(0xff1b1d21));
		g.fillRoundedRectangle(tag, 6.0f);
		g.setColour(cb.colour);
		juce::Path outline;
		outline.addRoundedRectangle(tag.reduced(0.75f), 6.0f);
		if (cb.on) {
			g.strokePath(outline, juce::PathStrokeType(1.5f));
		} else {
			juce::Path dashed;
			const float dash[] = {4.0f, 2.5f};
			juce::PathStrokeType(1.5f).createDashedStroke(dashed, outline, dash, 2);
			g.fillPath(dashed);
		}
		g.drawText(cb.text, tag, juce::Justification::centred, false);
	}
}

juce::String HardwareView::status() const
{
	if (!m_proc.romLoaded())
		return "NO ROMS: add yamaha_ry30_prog.bin, yamaha_ry30_wave_XJ293A00.bin, yamaha_ry30_wave_XJ294B00.bin and hd44780_a00.bin to the ROM folder";
	if (!m_proc.powered())
		return "OFF: the POWER switch (REAR)";
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) {
			const auto &k = m_keys[size_t(i)];
			return k.pad >= 0 ? k.letter + " " + k.name : k.name;
		}));
	if (m_display.pattern >= 0)
		return "PATTERN " + juce::String(m_display.pattern).paddedLeft('0', 3) + "   " + juce::String(m_display.bpm, 1) + " BPM";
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
			text = m_proc.powered() ? "POWER: on. Click to switch off (the battery keeps the memory)" : "POWER: off. Click to switch on (the firmware starts again)";
		else if (j.foot)
			text = "FOOT SW: hold the mouse down to press a footswitch (START, STOP/CONTINUE)";
		else if (j.out >= 2)
			text = j.name + (m_proc.indivOn(j.out - 2) ? ": the plugin's " + j.name + " output" : ": a plugin output, off in the host");
		else if (j.out >= 0)
			text = j.name + ": the plugin's main output";
		else if (j.name.startsWith("MIDI"))
			text = j.name + ": the host's MIDI";
		else
			text = j.name + ": not connected";
		at = {r.getCentreX(), r.getBottom() + 4.0f};
	} else if (const int s = m_dragSlider >= 0 ? m_dragSlider : m_hoverSlider; s >= 0) {
		const auto &sl = m_sliders[size_t(s)];
		text = sl.name + "  " + (sl.param != nullptr ? sl.param->getCurrentValueAsText() : juce::String());
		if (sl.wheel)
			text << "   (springs back when let go)";
		const auto cap = sl.capBox();
		at = {cap.getCentreX() * kPx, (sl.slot.getBottom() + 1.0f) * kPx};
	} else if (m_hoverSelector) {
		text = (m_selector != nullptr ? m_selector->getName(64).toUpperCase() + "  " + m_selector->getCurrentValueAsText() : juce::String()) + "   (click or drag to a position)";
		at = {m_selectorSlot.getCentreX() * kPx, (m_selectorSlot.getBottom() + 1.0f) * kPx};
	} else if (m_hoverKey >= 0) {
		const auto &k = m_keys[size_t(m_hoverKey)];
		text = k.pad >= 0 ? k.letter + " " + k.name : k.name;
		const int control = k.pad >= 0 ? RY30Processor::kPadBase + k.pad : k.key;
		for (const auto &c : computerKeys())
			if (c.control == control)
				text << "   (" << keyName(c.c) << ")";
		if (k.key == kEnter)
			text << "   (Return)";
		else if (k.key == kClear)
			text << "   (Backspace)";
		else if (k.key == kLeft || k.key == kRight)
			text << (k.key == kLeft ? "   (Left)" : "   (Right)");
		else if (k.key == kInc || k.key == kDec)
			text << (k.key == kInc ? "   (Up)" : "   (Down)");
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
		if (s.capBox().expanded(1.0f).contains(mm) || s.slot.expanded(2.0f, 0).contains(mm))
			return int(i);
	}
	return -1;
}

bool HardwareView::selectorAt(juce::Point<float> mm) const { return m_selectorSlot.expanded(2.0f, 1.0f).contains(mm); }

int HardwareView::selectorPositionAt(float yMm) const
{
	int best = 0;
	for (int i = 1; i < kSelectorPositions; ++i)
		if (std::abs(m_selectorY[size_t(i)] - yMm) < std::abs(m_selectorY[size_t(best)] - yMm))
			best = i;
	return best;
}

void HardwareView::setSelector(int position)
{
	if (m_selector == nullptr)
		return;
	m_selector->beginChangeGesture();
	m_selector->setValueNotifyingHost(m_selector->convertTo0to1(float(position)));
	m_selector->endChangeGesture();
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
	const auto hover = [this] { return std::make_tuple(m_hoverSlider, m_hoverSelector, m_hoverKey, m_hoverJack, m_hoverBar); };
	const auto before = hover();
	m_hoverSlider = onPanel && !m_rear ? sliderAt(mm) : -1;
	m_hoverSelector = onPanel && !m_rear && m_hoverSlider < 0 && selectorAt(mm);
	m_hoverKey = onPanel && !m_rear && m_hoverSlider < 0 && !m_hoverSelector ? keyAt(mm) : -1;
	m_hoverJack = onPanel && m_rear ? jackAt(at) : -1;
	m_hoverBar = onPanel ? -1 : m_bar.hit(at);
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKey = m_hoverSlider = m_hoverBar = m_hoverJack = -1;
	m_hoverSelector = false;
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
			                lemus::panel::syncLines(m_proc.params().getParameter(RY30Processor::kSyncId), m_proc.params().getParameter(RY30Processor::kPatternsId), lemus::panel::syncOf(m_proc.synced(), m_proc.patterns()), RY30Processor::standaloneApp(), true), barMono());
		}
		repaint();
		return;
	}
	if (m_rear) {
		if (const int j = jackAt(e.position); j >= 0) {
			if (m_jacks[size_t(j)].power)
				m_proc.setPowered(!m_proc.powered());
			else if (m_jacks[size_t(j)].foot) {
				m_footJack = j;
				m_proc.setFootswitch(true);
			}
		}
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
		// a click on a slider's slot away from the cap moves the cap there (the wheel is rolled)
		if (!sl.wheel && !sl.capBox().expanded(1.0f).contains(mm)) {
			m_dragValue = juce::jlimit(0.0f, 1.0f, (sl.slot.getBottom() - sl.capH / 2 - mm.y) / (sl.slot.getHeight() - sl.capH));
			sl.param->setValueNotifyingHost(m_dragValue);
		}
		repaint();
		return;
	}
	if (selectorAt(mm)) {
		m_dragSelector = true;
		setSelector(selectorPositionAt(mm.y));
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
	if (m_dragSelector) {
		setSelector(selectorPositionAt(toMm(e.position).y));
		repaint();
		return;
	}
	if (m_dragSlider < 0)
		return;
	auto &sl = m_sliders[size_t(m_dragSlider)];
	const float travel = (sl.wheel ? sl.slot.getHeight() * 1.5f : sl.slot.getHeight() - sl.capH) * kPx;
	m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / travel * (e.mods.isShiftDown() ? 0.2f : 1.0f));
	m_dragStart = e.position.y;
	sl.param->setValueNotifyingHost(m_dragValue);
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	m_dragSelector = false;
	if (m_dragSlider >= 0) {
		auto &sl = m_sliders[size_t(m_dragSlider)];
		if (sl.wheel) // the wheel's spring takes it back to the centre
			sl.param->setValueNotifyingHost(sl.param->getDefaultValue());
		sl.param->endChangeGesture();
		m_dragSlider = -1;
	}
	if (m_mouseKey >= 0) {
		m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
	}
	if (m_footJack >= 0) {
		m_proc.setFootswitch(false);
		m_footJack = -1;
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	if (m_rear)
		return;
	if (const int s = sliderAt(toMm(e.position)); s >= 0 && m_sliders[size_t(s)].param != nullptr && !m_sliders[size_t(s)].wheel) {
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
	const auto mm = toMm(e.position);
	if (const int s = sliderAt(mm); s >= 0 && m_sliders[size_t(s)].param != nullptr && !m_sliders[size_t(s)].wheel) {
		auto *p = m_sliders[size_t(s)].param;
		p->beginChangeGesture();
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.05f : 0.25f)));
		p->endChangeGesture();
	} else if (selectorAt(mm) && m_selector != nullptr) {
		const int pos = juce::roundToInt(m_selector->convertFrom0to1(m_selector->getValue()));
		setSelector(juce::jlimit(0, kSelectorPositions - 1, pos + (w.deltaY > 0 ? -1 : 1)));
	}
}

int HardwareView::controlForChar(juce::juce_wchar c) const
{
	for (const auto &ck : computerKeys())
		if (ck.c == c)
			for (size_t i = 0; i < m_keys.size(); ++i) {
				const auto &k = m_keys[i];
				if ((k.pad >= 0 && ck.control == RY30Processor::kPadBase + k.pad) || (k.pad < 0 && ck.control == k.key))
					return int(i);
			}
	return -1;
}

std::vector<juce::String> HardwareView::helpLines()
{
	return {"Q W E R T Y           the top pads, A TOM1 .. F PERC1",
	        "A S D F G H           the bottom pads, G BD .. L PERC2",
	        "Shift with a pad      a soft hit (a key or a click)",
	        "1 .. 0  minus  equals the keypad: the digits, - SPACE, PAGE",
	        "Up  Down              INC, DEC",
	        "Left  Right           <  >",
	        "[  ]                  PAGE-, PAGE+",
	        "Return                ENTER (YES)",
	        "B                     EXIT (NO)",
	        "Backspace, Delete     CLEAR",
	        "U  I  O               PATTERN, SONG, UTILITY",
	        "J  K  L               TEMPO, PAD BANK, VOICE EDIT",
	        "N  M                  MACRO, MACRO REC",
	        "Z  X  C  V            START, STOP/CONTINUE, REC, SENSE",
	        "Space                 START or STOP/CONTINUE (standalone only)",
	        "VOLUME, DATA          drag (Shift: fine), click the slot, double-click,",
	        "                      or the mouse wheel",
	        "Control wheel         drag; it springs back to the centre when let go",
	        "PARAMETER             click or drag to a position, or the mouse wheel",
	        "SYNC: PATTERN         MIDI notes 24 (C1) to 123 (D#9) play patterns 000 to 099 for as long as",
	        "                      they're held, or 100 to 199 with one of those picked",
	        "REAR                  POWER; hold FOOT SW for a footswitch"};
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
		return press(m_display.running ? kStop : kStart);
	if (k.getKeyCode() == juce::KeyPress::returnKey)
		return press(kEnter);
	if (isClear(k))
		return press(kClear);
	if (k.getKeyCode() == juce::KeyPress::leftKey)
		return press(kLeft);
	if (k.getKeyCode() == juce::KeyPress::rightKey)
		return press(kRight);
	if (k.getKeyCode() == juce::KeyPress::upKey)
		return press(kInc);
	if (k.getKeyCode() == juce::KeyPress::downKey)
		return press(kDec);
	if (const int i = controlForChar(usKey(k)); i >= 0) {
		m_held.keyDown(k.getKeyCode(), i);
		return true;
	}
	return false;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

void HardwareView::focusLost(FocusChangeType) { m_held.focusLost(); }

} // namespace ry30
