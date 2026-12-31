#include "HardwareView.h"
#include "Fonts.h"
#include "TR707Panel.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <tuple>

namespace tr707 {

namespace {

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(TR707Panel::panel_json, TR707Panel::panel_jsonSize));
	return v;
}

float num(const juce::var &v, float fallback = 0) { return v.isVoid() ? fallback : float(double(v)); }
juce::Point<float> pointOf(const juce::var &v) { return {num(v[0]), num(v[1])}; }
juce::Rectangle<float> boxOf(const juce::var &v) { return {num(v[0]), num(v[1]), num(v[2]), num(v[3])}; }
juce::Colour hex(const juce::String &s) { return juce::Colour::fromString("ff" + s.fromFirstOccurrenceOf("#", false, false)); }

constexpr float kPx = HardwareView::kPxPerMm;
constexpr float kPi = juce::MathConstants<float>::pi;

// ------------------------------------------------------------------ the print
// The panel's print as outlines: cap height 1 (mm), baseline at y 0, the ink's left edge at x 0;
// Helvetica, and where the text has lower case, small capitals: a lower-case letter is a capital
// `ratio` of the cap height (the LCD's row names and the pads' instrument boxes).
struct Glyphs {
	juce::Path path;
	float width = 0; // the ink's, in cap heights
};

const Glyphs &glyphs(const juce::String &text, const juce::String &style, float ratio)
{
	static std::map<juce::String, Glyphs> cache;
	const auto key = text + "|" + style + "|" + juce::String(ratio, 3);
	if (const auto it = cache.find(key); it != cache.end())
		return it->second;
	// the panel's sans in its weight ("Medium", "Bold", "Regular"), or "serif": the roman numerals
	auto font = [&](float h) {
		return style == "serif" ? juce::Font(juce::FontOptions("Times New Roman", "Bold", h)) : juce::Font(juce::FontOptions("Helvetica Neue", style, h));
	};
	const juce::Font big = font(100.0f), small = font(100.0f * ratio);
	float cap = 71.7f;
	{
		// the ink's height: a glyph's own bounds run from its ascent to its descent
		juce::GlyphArrangement h;
		h.addLineOfText(big, "H", 0, 0);
		juce::Path hp;
		h.createPath(hp);
		cap = hp.getBounds().getHeight();
	}
	juce::Path p;
	float x = 0;
	// runs of one case, each set as a line (its kerning kept)
	for (int i = 0; i < text.length();) {
		const bool lower = juce::CharacterFunctions::isLowerCase(text[i]);
		int j = i;
		while (j < text.length() && juce::CharacterFunctions::isLowerCase(text[j]) == lower)
			++j;
		const auto run = text.substring(i, j).toUpperCase();
		const auto &f = lower ? small : big;
		juce::GlyphArrangement ga;
		ga.addLineOfText(f, run, x, 0);
		ga.createPath(p);
		x += juce::GlyphArrangement::getStringWidth(f, run);
		i = j;
	}
	const auto b = p.getBounds();
	p.applyTransform(juce::AffineTransform::translation(-b.getX(), 0).scaled(1.0f / cap));
	auto &g = cache[key];
	g.path = p;
	g.width = b.getWidth() / cap;
	return g;
}

// Text with its cap height `cap` centred on c (mm); stretched to the printed width `w` where it is
// given; centred on c.x, or with its left edge at c.x (align < 0).
void print(juce::Graphics &g, const juce::String &text, juce::Point<float> c, float cap, float w, juce::Colour col, const char *style = "Medium", int align = 0,
           float ratio = 0.76f)
{
	const auto &gl = glyphs(text, style, ratio);
	const float natural = gl.width * cap;
	const float sx = w > 0 && natural > 0 ? w / natural : 1.0f;
	const float width = natural * sx;
	const float left = align < 0 ? c.x : c.x - width / 2;
	g.setColour(col);
	g.fillPath(gl.path, juce::AffineTransform::scale(cap * sx, cap).translated(left, c.y + cap / 2));
}

// A label from panel.json: {"t", "c", "cap", "w", "align": "left", "x"}.
void printItem(juce::Graphics &g, const juce::var &it, juce::Colour col, float ratio = 0.76f)
{
	const auto c = pointOf(it["c"]);
	const bool left = it["align"].toString() == "left";
	print(g, it["t"].toString(), left ? juce::Point<float>(num(it["x"]), c.y) : c, num(it["cap"]), num(it["w"]), col, "Medium", left ? -1 : 0, ratio);
}

// A music note on the scale strips: an eighth (with its flag) or a quarter, `h` mm tall, its head's
// centre at c.
void drawNote(juce::Graphics &g, juce::Point<float> c, float h, bool eighth)
{
	const float hw = h * 0.36f, hh = h * 0.24f;
	juce::Path head;
	head.addEllipse(-hw / 2, -hh / 2, hw, hh);
	head.applyTransform(juce::AffineTransform::rotation(-0.42f).translated(c.x, c.y));
	g.fillPath(head);
	const float sx = c.x + hw * 0.42f, top = c.y - h;
	g.fillRect(juce::Rectangle<float>(sx - 0.13f, top, 0.26f, h - hh * 0.2f));
	if (eighth) {
		juce::Path flag;
		flag.startNewSubPath(sx, top);
		flag.cubicTo(sx + 0.1f, top + h * 0.25f, sx + h * 0.34f, top + h * 0.3f, sx + h * 0.22f, top + h * 0.62f);
		g.strokePath(flag, juce::PathStrokeType(0.28f));
	}
}

// The tr707::Key a panel.json key names.
int keyNamed(const juce::String &n)
{
	static const std::map<juce::String, int> kKeys = {
		{"clear", kPatternClear}, {"scale", kScale},     {"last_step", kLastStep}, {"inst_select", kInstSelect}, {"shuffle", kShuffle},
		{"tempo", kTempo},        {"track", kTrack},     {"pattern", kPattern},    {"group_a", kGroupA},         {"group_b", kGroupB},
		{"group_c", kGroupC},     {"group_d", kGroupD},  {"stop_cont", kStopCont}, {"start", kStart},            {"shift", kShift},
		{"enter", kEnter}};
	if (n.startsWith("pad"))
		return kPad1 + n.substring(3).getIntValue() - 1;
	const auto it = kKeys.find(n);
	return it == kKeys.end() ? -1 : it->second;
}

// The tr707::Led a panel.json LED names (-1 the cartridge's).
int ledNamed(const juce::String &n)
{
	static const int kSteps[16] = {kLed1, kLed2, kLed3, kLed4, kLed5, kLed6, kLed7, kLed8, kLed9, kLed10, kLed11, kLed12, kLed13, kLed14, kLed15, kLed16};
	static const std::map<juce::String, int> kLeds = {{"group_a", kLedGroupA}, {"group_b", kLedGroupB}, {"group_c", kLedGroupC}, {"group_d", kLedGroupD},
	                                                  {"scale1", kLedScale1},  {"scale2", kLedScale2},  {"scale3", kLedScale3},  {"scale4", kLedScale4}};
	if (n.startsWith("step"))
		return kSteps[juce::jlimit(1, 16, n.substring(4).getIntValue()) - 1];
	const auto it = kLeds.find(n);
	return it == kLeds.end() ? -1 : it->second;
}

// The computer keys (as on a US keyboard, by place): the panel key by its tr707::Key.
struct ComputerKey {
	juce::juce_wchar c;
	int key;
};
const std::vector<ComputerKey> &computerKeys()
{
	static const std::vector<ComputerKey> keys = {
		// the pads: 1-8 on the digits, 9-16 on Q .. I (as the 909's step keys)
		{'1', kPad1}, {'2', kPad2}, {'3', kPad3}, {'4', kPad4}, {'5', kPad5}, {'6', kPad6}, {'7', kPad7}, {'8', kPad8},
		{'q', kPad9}, {'w', kPad10}, {'e', kPad11}, {'r', kPad12}, {'t', kPad13}, {'y', kPad14}, {'u', kPad15}, {'i', kPad16},
		// PATTERN GROUP, then PLAY's TRACK and PATTERN
		{'a', kGroupA}, {'s', kGroupB}, {'d', kGroupC}, {'f', kGroupD}, {'g', kTrack}, {'h', kPattern},
		// the row above the pads, left to right
		{'z', kScale}, {'x', kLastStep}, {'c', kInstSelect}, {'v', kShuffle}, {'b', kTempo},
		// START, STOP/CONT
		{',', kStart}, {'.', kStopCont}};
	return keys;
}

juce::String keyName(juce::juce_wchar c)
{
	switch (c) {
	case ',': return "comma";
	case '.': return "period";
	default: return juce::String::charToString(juce::CharacterFunctions::toUpperCase(c));
	}
}

// The MAME layout's units (roland_tr707.lay) on the LCD's glass.
struct LcdMap {
	juce::Rectangle<float> glass;
	float sx = 1, sy = 1, ox = 0, oy = 0;
	juce::Point<float> at(float u, float v) const { return {glass.getX() + (u - ox) * sx, glass.getY() + (v - oy) * sy}; }
	juce::Rectangle<float> box(float u, float v, float w, float h) const { return {at(u, v).x, at(u, v).y, w * sx, h * sy}; }
};
LcdMap lcdMap(const juce::var &lcd)
{
	LcdMap m;
	m.glass = boxOf(lcd["glass"]);
	const auto o = pointOf(lcd["mame"]["origin"]), s = pointOf(lcd["mame"]["size"]);
	m.ox = o.x;
	m.oy = o.y;
	m.sx = m.glass.getWidth() / s.x;
	m.sy = m.glass.getHeight() / s.y;
	return m;
}

// A 7-segment digit in the box: segments a-g in bits 0-6, upright, as photo 05 shows them.
void drawDigit(juce::Graphics &g, juce::Rectangle<float> r, uint8_t segs)
{
	const float t = r.getWidth() * 0.16f, gap = t * 0.18f;
	const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), ym = r.getCentreY();
	auto hseg = [&](float y) {
		juce::Path p;
		p.startNewSubPath(x0 + gap, y);
		p.lineTo(x0 + gap + t / 2, y - t / 2);
		p.lineTo(x1 - gap - t / 2, y - t / 2);
		p.lineTo(x1 - gap, y);
		p.lineTo(x1 - gap - t / 2, y + t / 2);
		p.lineTo(x0 + gap + t / 2, y + t / 2);
		p.closeSubPath();
		return p;
	};
	auto vseg = [&](float x, float ya, float yb) {
		juce::Path p;
		p.startNewSubPath(x, ya + gap);
		p.lineTo(x + t / 2, ya + gap + t / 2);
		p.lineTo(x + t / 2, yb - gap - t / 2);
		p.lineTo(x, yb - gap);
		p.lineTo(x - t / 2, yb - gap - t / 2);
		p.lineTo(x - t / 2, ya + gap + t / 2);
		p.closeSubPath();
		return p;
	};
	const float l = x0 + t / 2, rr = x1 - t / 2, top = y0 + t / 2, bot = y1 - t / 2;
	const juce::Path s[7] = {hseg(top), vseg(rr, top, ym), vseg(rr, ym, bot), hseg(bot), vseg(l, ym, bot), vseg(l, top, ym), hseg(ym)};
	for (int i = 0; i < 7; ++i)
		if (segs & (1 << i))
			g.fillPath(s[i]);
}

} // namespace

std::vector<lemus::ArtworkPlace> artworkPlaces()
{
	std::vector<lemus::ArtworkPlace> places;
	auto add = [&](const juce::var &l) {
		const auto box = boxOf(l["box"]);
		places.push_back({l["place"].toString(), l["mark"].toString(), l["label"].toString(), box.getWidth(), box.getHeight()});
	};
	for (const auto &l : *panel()["logos"].getArray())
		add(l);
	for (const auto &l : *panel()["rear"]["logos"].getArray())
		add(l);
	return places;
}

juce::Rectangle<float> HardwareView::Slider::capBox() const
{
	const float v = param != nullptr ? param->getValue() : 0.5f;
	const float y = bottom - (bottom - top) * v;
	return juce::Rectangle<float>(cap.x, cap.y).withCentre({x, y});
}

HardwareView::HardwareView(TR707Processor &p) : m_proc(p)
{
	m_panel = panel();
	for (const auto &k : *m_panel["keys"].getArray()) {
		PanelKey key;
		key.key = keyNamed(k["key"].toString());
		key.name = k["name"].toString();
		key.box = boxOf(k["box"]);
		key.big = bool(k["big"]);
		key.pad = bool(k["pad"]);
		if (key.pad)
			key.name = "pad " + key.name;
		m_keys.push_back(key);
	}
	for (const auto &l : *m_panel["leds"].getArray()) {
		const auto name = l["led"].toString();
		Led led;
		led.led = name == "cartridge" ? -1 : ledNamed(name);
		led.box = boxOf(l["box"]);
		led.window = l.hasProperty("window") ? boxOf(l["window"]) : juce::Rectangle<float>();
		m_leds.push_back(led);
	}
	const auto &f = m_panel["fader"];
	auto addSlider = [&](const juce::var &s, const juce::var &shape, bool volume) {
		Slider sl;
		sl.id = s["id"].toString();
		sl.name = s["name"].toString();
		sl.x = num(s["x"]);
		const auto &sh = volume ? s : shape;
		sl.top = num(sh["travel"][0]);
		sl.bottom = num(sh["travel"][1]);
		sl.cap = pointOf(sh["cap"]);
		const float cw = num(sh["channel"][0]);
		sl.channel = {sl.x - cw / 2, num(sh["channel"][1]), cw, num(sh["channel"][2]) - num(sh["channel"][1])};
		sl.volume = volume;
		const juce::String id = volume ? juce::String(TR707Processor::kVolumeId)
		                        : sl.id == "accent" ? juce::String(TR707Processor::kAccentId)
		                                            : TR707Processor::levelId(int(m_sliders.size()) - 1);
		sl.param = p.params().getParameter(id);
		m_sliders.push_back(sl);
	};
	for (const auto &s : *f["sliders"].getArray())
		addSlider(s, f["slider"], false);
	addSlider(f["volume"], {}, true);
	for (const auto &j : *m_panel["rear"]["jacks"].getArray()) {
		Jack jack;
		jack.name = j["name"].toString();
		jack.kind = j["kind"].toString();
		jack.role = j["role"].toString();
		jack.label = j["label"].toString();
		jack.c = {num(j["x"]), num(j["y"])};
		jack.d = num(j["d"]);
		jack.h = num(j["h"], jack.d);
		jack.ly = num(j["ly"]);
		jack.out = j.hasProperty("out") ? int(j["out"]) : -1;
		m_jacks.push_back(jack);
	}
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_sync = p.params().getParameter(TR707Processor::kSyncId);
	m_patterns = p.params().getParameter(TR707Processor::kPatternsId);
	m_tempo = p.params().getParameter(TR707Processor::kTempoId);
	m_held.reset(m_keys.size(), [this](int i, bool down) { m_proc.setKey(m_keys[size_t(i)].key, down); });
	// (the app has no transport to follow: the unit's own S-M takes MIDI clock there. And without the program no pattern can play)
	if (!p.standalone() || !p.voiceMode())
		m_barSync = m_bar.add(lemus::panel::Bar::kSyncList, lemus::panel::syncTip("the " + p.getName(), "MIDI sync, run from the DAW's transport", p.standalone()));
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: the jacks (click an individual out to plug a cable in), START/STOP's footswitch and POWER");
	m_barService = m_bar.add(lemus::panel::Bar::kService, "The trimmers (TM-1 tempo, TM-2 and TM-3 accent) and the resonator");
	m_display = m_proc.display(); // the unit as it is when the window opens, before the first tick
	setSize(kWidth, kHeight);
	setWantsKeyboardFocus(true);
	setOpaque(true);
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_held.releaseAll(true);
	if (m_footDown)
		m_proc.setFootswitch(false);
}

juce::Colour HardwareView::colour(const juce::String &name) const
{
	const auto v = m_panel["colours"][juce::Identifier(name)];
	return v.isVoid() ? juce::Colours::magenta : hex(v.toString());
}

int HardwareView::keyIndex(int key) const
{
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (m_keys[i].key == key)
			return int(i);
	return -1;
}

// What the view draws besides the unit's display, which changes only now and then (a click, the
// host, a session): when any of it changes, the whole view is drawn again.
std::vector<float> HardwareView::look() const
{
	std::vector<float> v{float(m_proc.powered()), float(m_proc.romLoaded()), float(m_proc.voiceMode()), float(m_proc.synced())};
	for (int c = 0; c < tr707::kChannelCount; ++c) {
		v.push_back(float(m_proc.cable(c)));
		v.push_back(float(m_proc.outputOn(c)));
	}
	for (const auto *p : m_proc.getParameters())
		v.push_back(p->getValue());
	return v;
}

// Each tick draws again only what changed on the unit: an LED, the LCD, a key the plugin presses.
// At rest nothing is drawn (redrawing the whole panel 30 times a second costs a share of a core
// where drawing isn't done by the GPU).
void HardwareView::timerCallback()
{
	const auto was = m_display;
	m_display = m_proc.display();
	const auto &d = m_display;
	auto look = this->look();
	if (look != m_look || d.cartIn != was.cartIn) {
		m_look = std::move(look);
		repaint();
		return;
	}
	if (d.syncing != was.syncing || d.pattern != was.pattern || d.bpm != was.bpm) // the bar's status
		repaint(0, kPanelHeight, kWidth, getHeight() - kPanelHeight);
	if (m_rear) {
		if (d.footswitch != was.footswitch)
			repaint();
		return;
	}
	if (m_service) {
		// the READING card: the LCD's TEMPO window
		if (d.lcdOn != was.lcdOn || std::memcmp(d.lcd.digits, was.lcd.digits, sizeof d.lcd.digits) != 0 || std::memcmp(d.lcd.text, was.lcd.text, sizeof d.lcd.text) != 0)
			repaint(readingArea());
		return;
	}
	const float px = panelPx();
	const auto o = panelOrigin();
	auto dirty = [&](juce::Rectangle<float> mm) { repaint((mm * px + o).getSmallestIntegerContainer().expanded(1)); };
	if (d.lcdOn != was.lcdOn)
		dirty(lcdMap(m_panel["lcd"]).glass.expanded(0.5f));
	else if (std::memcmp(&d.lcd, &was.lcd, sizeof d.lcd) != 0) {
		// the marks that changed (drawLcd's places): a dot, a triangle; the readouts below the grid
		const auto m = lcdMap(m_panel["lcd"]);
		for (int i = 0; i < 10; ++i) {
			const float v = 183.0f + 12.0f * float(i);
			if (d.lcd.triangles[i] != was.lcd.triangles[i])
				dirty(m.box(412, v - 1, 9, 9));
			for (int j = 0; j < 16; ++j)
				if (d.lcd.dots[j][i] != was.lcd.dots[j][i])
					dirty(m.box(494.0f + 11.0f * float(j), v - 1, 9, 9));
		}
		if (std::memcmp(d.lcd.track, was.lcd.track, sizeof d.lcd.track) != 0 || std::memcmp(d.lcd.text, was.lcd.text, sizeof d.lcd.text) != 0 ||
		    std::memcmp(d.lcd.digits, was.lcd.digits, sizeof d.lcd.digits) != 0)
			dirty(m.box(407, 302, 268, 70));
	}
	for (const auto &l : m_leds)
		if (l.led >= 0 ? d.leds[size_t(l.led)] != was.leds[size_t(l.led)] : d.cartLed != was.cartLed)
			dirty(l.box.expanded(1.3f)); // its glow
	for (const auto &k : m_keys)
		if (k.key >= 0 && d.keys[size_t(k.key)] != was.keys[size_t(k.key)])
			dirty(k.box.expanded(0.5f));
}

float HardwareView::panelPx() const { return kPx; }
juce::Point<float> HardwareView::panelOrigin() const { return {0, 0}; }

bool HardwareView::onPanel(juce::Point<float> p) const
{
	if (m_rear || m_service || p.y >= float(kPanelHeight))
		return false;
	const auto mm = toMm(p);
	return mm.x >= 0 && mm.y >= 0 && mm.x <= 380 && mm.y <= 250;
}

void HardwareView::paint(juce::Graphics &g)
{
	g.fillAll(juce::Colour(0xff17181b));
	if (m_rear)
		paintRear(g);
	else if (m_service)
		paintService(g);
	else
		paintPanel(g, panelOrigin(), kPx);
	drawBar(g);
	if (m_help)
		lemus::panel::drawHelp(g, getLocalBounds().toFloat().withHeight(float(kPanelHeight)), m_proc.getName().toUpperCase(),
		                       lemus::panel::byPlace(helpLines(m_proc.standalone())), barMono());
	else
		drawTip(g);
}

// ------------------------------------------------------------------ the panel

void HardwareView::paintPanel(juce::Graphics &g, juce::Point<float> origin, float px)
{
	// the still parts, drawn once at the screen's resolution (again when it changes)
	const float phys = g.getInternalContext().getPhysicalPixelScaleFactor() * px / kPx;
	if (m_static.isNull() || std::abs(phys - m_staticScale) > 0.01f) {
		m_staticScale = phys;
		m_static = juce::Image(juce::Image::RGB, juce::roundToInt(float(kWidth) * phys), juce::roundToInt(float(kPanelHeight) * phys), true);
		juce::Graphics sg(m_static);
		sg.addTransform(juce::AffineTransform::scale(phys * kPx));
		renderStatic(sg);
	}
	g.drawImage(m_static, juce::Rectangle<float>(origin.x, origin.y, 380 * px, 250 * px));

	const juce::Graphics::ScopedSaveState save(g);
	g.addTransform(juce::AffineTransform::scale(px).translated(origin));
	drawLcd(g);
	drawCartridge(g, m_hover == Hit::Cartridge);
	// the LEDs: red, the cartridge's red or green (both: amber)
	const bool on = m_proc.powered() && !m_proc.voiceMode();
	for (const auto &l : m_leds) {
		juce::Colour lit;
		bool isLit = false;
		if (on && l.led >= 0 && m_display.leds[size_t(l.led)]) {
			lit = colour("led_on");
			isLit = true;
		} else if (on && l.led < 0 && m_display.cartLed != 0) {
			lit = m_display.cartLed == 1 ? colour("led_on") : m_display.cartLed == 2 ? colour("led_green") : juce::Colour(0xffffb020);
			isLit = true;
		}
		g.setColour(juce::Colours::black.withAlpha(0.35f));
		g.fillRect(l.box.expanded(0.18f));
		g.setColour(isLit ? lit : colour("led_off"));
		g.fillRect(l.box);
		if (isLit) {
			g.setColour(juce::Colours::white.withAlpha(0.35f));
			g.fillRect(l.box.withHeight(l.box.getHeight() * 0.35f).reduced(0.4f, 0.1f));
			g.setColour(lit.withAlpha(0.22f));
			g.fillRoundedRectangle(l.box.expanded(1.0f), 1.0f);
		}
	}
	for (size_t i = 0; i < m_keys.size(); ++i) {
		const auto &k = m_keys[i];
		const bool down = m_held.down(int(i)) || (k.key >= 0 && m_display.keys[size_t(k.key)]);
		drawKey(g, k, down, (m_hover == Hit::Key && m_hoverIndex == int(i)));
	}
	for (size_t i = 0; i < m_sliders.size(); ++i)
		drawSlider(g, m_sliders[i], (m_hover == Hit::Slider && m_hoverIndex == int(i)) || (m_drag == Hit::Slider && m_dragIndex == int(i)));
	drawKnob(g, m_hover == Hit::Knob || m_drag == Hit::Knob);
}

void HardwareView::renderStatic(juce::Graphics &g)
{
	const auto &v = m_panel;
	g.fillAll(juce::Colour(0xff17181b));
	const auto upperBox = boxOf(v["faces"]["upper"]), lowerBox = boxOf(v["faces"]["lower"]);
	const float groove = num(v["faces"]["groove"]);
	// the case: the upper face (the logos, the bays) and the lower one (the keys), one plastic each
	// face's own tone
	{
		juce::Path c;
		c.addRoundedRectangle(0, 0, 380, 250, 2.0f);
		g.setColour(colour("lower"));
		g.fillPath(c);
		juce::Path u;
		u.addRoundedRectangle(upperBox.getX(), upperBox.getY(), upperBox.getWidth(), upperBox.getHeight(), 2.0f, 2.0f, true, true, false, false);
		g.setColour(colour("upper"));
		g.fillPath(u);
		// the groove under the logos, the step down to the lower face
		g.setColour(colour("upper").darker(0.35f));
		g.fillRect(0.0f, groove - 0.2f, 380.0f, 0.35f);
		g.setColour(juce::Colours::white.withAlpha(0.5f));
		g.fillRect(0.0f, groove + 0.15f, 380.0f, 0.25f);
		g.setColour(colour("lower").darker(0.45f));
		g.fillRect(0.0f, lowerBox.getY() - 0.1f, 380.0f, 0.45f);
		g.setColour(juce::Colours::white.withAlpha(0.35f));
		g.fillRect(0.0f, lowerBox.getY() + 0.35f, 380.0f, 0.25f);
	}
	// a bay set into the upper face: its tone, the edges' shade (the light from the back)
	auto bay = [&](juce::Rectangle<float> r, juce::Colour c, bool raised = false) {
		g.setColour(c);
		g.fillRect(r);
		const auto dark = juce::Colours::black.withAlpha(0.22f), light = juce::Colours::white.withAlpha(0.45f);
		g.setColour(raised ? light : dark);
		g.fillRect(r.getX(), r.getY(), r.getWidth(), 0.35f);
		g.fillRect(r.getX(), r.getY(), 0.35f, r.getHeight());
		g.setColour(raised ? dark : light);
		g.fillRect(r.getX(), r.getBottom() - 0.35f, r.getWidth(), 0.35f);
		g.fillRect(r.getRight() - 0.35f, r.getY(), 0.35f, r.getHeight());
	};
	const auto &cart = v["cartridge"];
	bay(boxOf(cart["bay"]), colour("cart_bay"));
	for (const auto &t : *cart["print"].getArray())
		printItem(g, t, colour("cart_bay").darker(0.25f));
	const auto &lcd = v["lcd"];
	bay(boxOf(lcd["bay"]), colour("lcd_bay"));
	bay(boxOf(lcd["bezel"]), colour("lcd_bezel"), true);
	drawLcdPrint(g);

	// the faders' bay: the channels, the slots, the scales, the names
	const auto &f = v["fader"];
	const auto ink = colour("print");
	bay(boxOf(f["bay"]), colour("fader_bay"), true);
	for (const auto &s : m_sliders) {
		bay(s.channel, colour("fader_channel"), true);
		const auto &sh = s.volume ? f["volume"] : f["slider"];
		const float sw = num(sh["slot"][0]);
		g.setColour(colour("slot"));
		g.fillRoundedRectangle(juce::Rectangle<float>(s.x - sw / 2, num(sh["slot"][1]), sw, num(sh["slot"][2]) - num(sh["slot"][1])), 0.4f); // square-ended (photo 01)
	}
	for (const auto &t : *f["ticks"].getArray()) {
		const float x0 = num(t["x"][0]), x1 = num(t["x"][1]), y0 = num(t["y"][0]), y1 = num(t["y"][1]);
		const int n = int(t["n"]);
		std::vector<int> thick;
		for (const auto &k : *t["thick"].getArray())
			thick.push_back(int(k));
		for (int i = 0; i < n; ++i) {
			const float y = y0 + (y1 - y0) * float(i) / float(n - 1);
			const bool th = std::find(thick.begin(), thick.end(), i) != thick.end();
			g.setColour(ink);
			if (th)
				g.fillRect(juce::Rectangle<float>(x0, y - 0.3f, x1 - x0, 0.6f));
			else
				g.fillRect(juce::Rectangle<float>(num(t["thin_x"][0]), y - 0.15f, num(t["thin_x"][1]) - num(t["thin_x"][0]), 0.3f));
		}
	}
	{
		const auto &b = f["between"];
		const float dx = num(b["dx"]), w = num(b["w"]), y0 = num(b["y"][0]), y1 = num(b["y"][1]);
		const int n = int(b["n"]);
		for (size_t s = 0; s + 2 < m_sliders.size(); ++s) // between AC .. RIDE, not after RIDE
			for (int i = 0; i < n; ++i) {
				const float y = y0 + (y1 - y0) * float(i) / float(n - 1);
				const bool th = i == 0 || i == n / 2 || i == n - 1;
				g.setColour(ink);
				g.fillRect(juce::Rectangle<float>(m_sliders[s].x + dx - w / 2, y - (th ? 0.25f : 0.15f), w, th ? 0.5f : 0.3f));
			}
	}
	for (const auto &s : *f["sliders"].getArray())
		printItem(g, s["label"], ink);
	printItem(g, f["volume"]["label"], ink);
	for (const auto &t : *f["print"].getArray())
		printItem(g, t, ink);

	// the lower face's print: the labels, the rules beside the headings, the frame lines
	for (const auto &t : *v["print"].getArray())
		printItem(g, t, ink);
	g.setColour(ink);
	for (const auto &r : *v["rules"].getArray())
		g.fillRect(juce::Rectangle<float>(num(r[0]), num(r[1]) - 0.15f, num(r[2]) - num(r[0]), 0.3f));
	for (const auto &r : *v["frame_lines"].getArray())
		g.drawLine(num(r[0]), num(r[1]), num(r[2]), num(r[3]), 0.3f);
	// the instrument boxes under the pads, small capitals
	{
		const float y0 = num(v["box_y"][0]), y1 = num(v["box_y"][1]), cap = num(v["box_cap"][0]), ratio = num(v["small_caps"], 0.76f);
		for (const auto &b : *v["boxes"].getArray()) {
			const float x0 = num(b["x"][0]), x1 = num(b["x"][1]);
			g.setColour(ink);
			g.drawRect(juce::Rectangle<float>(x0, y0, x1 - x0, y1 - y0), 0.22f);
			const auto t = b["t"].toString();
			const auto &gl = glyphs(t, "Medium", ratio);
			const float maxW = x1 - x0 - 1.2f;
			print(g, t, {(x0 + x1) / 2, (y0 + y1) / 2}, cap, gl.width * cap > maxW ? maxW : num(v["box_text_w"][juce::Identifier(t)]), ink, "Medium", 0, ratio);
		}
	}
	// the orange strips, their text cream
	{
		const float cap = num(v["strip_cap"], 1.75f);
		for (const auto &s : *v["strips"].getArray()) {
			const auto r = boxOf(s["box"]);
			g.setColour(colour("orange"));
			g.fillRect(r);
			const auto &t = *s["t"].getArray();
			for (int i = 0; i < t.size(); ++i) {
				const float x = s.hasProperty("tx") ? num(s["tx"][i]) : r.getCentreX();
				print(g, t[i].toString(), {x, r.getCentreY()}, cap, 0, colour("orange_text"), bool(s["serif"]) ? "serif" : "Bold");
			}
		}
	}
	// the scale: four dark strips, their LEDs' windows at the left, the notes, the tuplets' brackets
	for (const auto &row : *v["scale"]["rows"].getArray()) {
		const float y0 = num(row["y"][0]), y1 = num(row["y"][1]);
		for (const auto &s : *row["segs"].getArray()) {
			g.setColour(colour("strip"));
			g.fillRect(juce::Rectangle<float>(num(s[0]), y0, num(s[1]) - num(s[0]), y1 - y0));
		}
		const bool eighth = row["note"].toString() == "eighth";
		g.setColour(colour("strip_mark"));
		for (const auto &n : *row["notes"].getArray())
			drawNote(g, {num(n), y1 - 1.4f}, 3.4f, eighth);
		for (const auto &s : *row["slurs"].getArray()) {
			const float x0 = num(s[0]), x1 = num(s[1]), y = y0 + 0.75f;
			juce::Path p;
			p.startNewSubPath(x0, y + 1.0f);
			p.lineTo(x0 + 1.2f, y);
			p.lineTo(x1 - 1.2f, y);
			p.lineTo(x1, y + 1.0f);
			g.strokePath(p, juce::PathStrokeType(0.22f));
		}
	}
	for (const auto &l : m_leds)
		if (!l.window.isEmpty()) {
			g.setColour(colour("strip_mark"));
			g.drawRect(l.window, 0.25f);
		}
	// the knob's scale
	{
		const auto &k = v["knob"];
		const auto c = pointOf(k["c"]);
		const auto &t = k["ticks"];
		const int n = int(t["n"]), every = int(t["every"]);
		const float a0 = num(t["from"]), a1 = num(t["to"]);
		g.setColour(ink);
		for (int i = 0; i < n; ++i) {
			const float a = juce::degreesToRadians(a0 + (a1 - a0) * float(i) / float(n - 1));
			const bool lng = i % every == 0;
			const auto &r = lng ? t["long"] : t["short"];
			const juce::Point<float> d(std::sin(a), -std::cos(a));
			g.drawLine(juce::Line<float>(c + d * num(r[0]), c + d * num(r[1])), lng ? 0.45f : 0.3f);
		}
	}
	// the wells the keys sit in
	for (const auto &k : m_keys) {
		g.setColour(juce::Colours::black.withAlpha(0.28f));
		g.fillRoundedRectangle(k.box.expanded(0.35f), 0.9f);
	}
	// the brand marks: the user's artwork, or none
	for (const auto &l : *v["logos"].getArray()) {
		const auto it = m_logos.find(l["mark"].toString());
		if (it == m_logos.end())
			continue;
		const auto box = boxOf(l["box"]);
		if (it->second.picture != nullptr)
			it->second.picture->drawWithin(g, box);
		else {
			g.setColour(ink);
			g.fillPath(it->second.outline);
		}
	}
}

// What the LCD has printed on it (the grid, its names, TRACK and MODE), MAME's layout on the glass.
void HardwareView::drawLcdPrint(juce::Graphics &g)
{
	const auto &lcd = m_panel["lcd"];
	const auto m = lcdMap(lcd);
	const auto glass = hex(lcd["colours"]["glass"].toString()), line = hex(lcd["colours"]["line"].toString()),
	           ink = hex(lcd["colours"]["ink"].toString());
	g.setColour(glass);
	g.fillRect(m.glass);
	g.setColour(juce::Colours::black.withAlpha(0.18f));
	g.fillRect(m.glass.withHeight(0.5f));
	const float lw = 1.0f * m.sy;
	auto frame = [&](float u, float v, float w, float h) {
		g.setColour(line);
		g.drawRoundedRectangle(m.box(u + 0.5f, v + 0.5f, w - 1, h - 1), 3.5f * m.sx, lw);
	};
	frame(407, 167, 268, 134);
	frame(407, 307, 104, 64);
	frame(515, 307, 160, 24);
	frame(515, 333, 160, 38);
	g.setColour(line);
	auto hline = [&](float u0, float u1, float v) { g.fillRect(m.box(u0, v, u1 - u0, 1)); };
	auto vline = [&](float u, float v0, float v1) { g.fillRect(m.box(u, v0, 1, v1 - v0)); };
	hline(407, 675, 180);
	vline(424, 180, 300);
	vline(487, 180, 300);
	for (int j = 0; j < 16; ++j)
		vline(498.0f + 11.0f * float(j), 180, 300);
	for (int i = 0; i < 10; ++i) {
		hline(488, 674, 186.0f + 12.0f * float(i));
		hline(424, 488, 180.0f + 12.0f * float(i));
	}
	// the text: 8 units tall in MAME's boxes, cap height about 0.72 of that
	const float cap8 = 8 * 0.72f * m.sy;
	print(g, "STEP", m.at(428, 175), cap8, 0, ink, "Regular", -1);
	for (int j = 0; j < 16; ++j)
		print(g, juce::String(j + 1), m.at(498.5f + 11.0f * float(j), 175), cap8, 0, ink, "Regular");
	const auto &rows = *lcd["rows"].getArray();
	for (int i = 0; i < rows.size(); ++i)
		print(g, rows[i].toString(), m.at(428, 187.0f + 12.0f * float(i)), cap8, 0, ink, "Regular", -1, 0.72f);
	print(g, "TRACK", m.at(519, 318.5f), 11 * 0.72f * m.sy, 0, ink, "Bold", -1);
	print(g, "MODE", m.at(519, 340), 10 * 0.62f * m.sy, 0, ink, "Regular", -1);
}

// The LCD's segments as the firmware drives them.
void HardwareView::drawLcd(juce::Graphics &g)
{
	if (!m_proc.powered() || !m_proc.romLoaded() || m_proc.voiceMode() || !m_display.lcdOn)
		return;
	const auto &lcd = m_panel["lcd"];
	const auto m = lcdMap(lcd);
	const auto ink = hex(lcd["colours"]["ink"].toString()).withAlpha(0.85f);
	const auto &d = m_display.lcd;
	g.setColour(ink);
	for (int i = 0; i < 10; ++i) {
		const float v = 183.0f + 12.0f * float(i);
		if (d.triangles[i]) {
			juce::Path t;
			t.addTriangle(m.at(413, v), m.at(419, v + 3.5f), m.at(413, v + 7));
			g.fillPath(t);
		}
		for (int j = 0; j < 16; ++j)
			if (d.dots[j][i])
				g.fillEllipse(m.box(495.0f + 11.0f * float(j), v, 7, 7));
	}
	const float cap10 = 10 * 0.62f * m.sy;
	static const char *const kWords[7] = {"TEMPO", "MEASURE", "TRACK PLAY", "TRACK WRITE", "PATTERN PLAY", "STEP WRITE", "TAP WRITE"};
	static const float kWordAt[7][2] = {{421, 318}, {455, 318}, {519, 352}, {519, 364}, {595, 340}, {595, 352}, {595, 364}};
	for (int i = 0; i < 7; ++i)
		if (d.text[i])
			print(g, kWords[i], m.at(kWordAt[i][0], kWordAt[i][1]), cap10, 0, ink, "Regular", -1);
	for (int i = 0; i < 3; ++i)
		drawDigit(g, m.box(416.0f + 30.0f * float(i), 330, 24, 34), d.digits[i]);
	static const char *const kRoman[4] = {"I", "II", "III", "IV"};
	for (int i = 0; i < 4; ++i)
		if (d.track[i])
			print(g, kRoman[i], m.at(594.0f + 22.0f * float(i), 320), 14 * m.sy, 0, ink, "Regular");
}

void HardwareView::drawCartridge(juce::Graphics &g, bool hover)
{
	const auto &c = m_panel["cartridge"];
	const auto slot = boxOf(c["slot"]);
	g.setColour(colour("cart_slot"));
	g.fillRoundedRectangle(slot, 0.8f);
	if (!m_display.cartIn) {
		if (hover) {
			g.setColour(lemus::panel::col::accent.withAlpha(0.7f));
			g.drawRoundedRectangle(slot.expanded(0.5f), 1.0f, 0.5f);
		}
		return;
	}
	// the M-64C standing in its slot: its silver label on top, the dark plastic round it, its shadow
	const auto top = boxOf(c["top"]);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillRoundedRectangle(top.translated(1.6f, 2.0f), 0.8f);
	g.setColour(colour("cart_body"));
	g.fillRoundedRectangle(top, 0.8f);
	// its aluminium top, the dark plastic showing at the ends (photo 01)
	const auto label = top.reduced(0.45f, 1.8f);
	g.setGradientFill(juce::ColourGradient(colour("cart_label").brighter(0.2f), label.getX(), 0, colour("cart_label").darker(0.1f), label.getRight(), 0, false));
	g.fillRect(label);
	g.setColour(juce::Colours::white.withAlpha(0.18f));
	for (float x = label.getX() + 0.9f; x < label.getRight() - 0.5f; x += 1.7f)
		g.fillRect(juce::Rectangle<float>(x, label.getY(), 0.25f, label.getHeight()));
	g.setColour(juce::Colours::black.withAlpha(0.2f));
	g.drawRect(label, 0.15f);
	if (hover) {
		g.setColour(lemus::panel::col::accent.withAlpha(0.7f));
		g.drawRoundedRectangle(top.expanded(0.5f), 1.0f, 0.5f);
	}
}

void HardwareView::drawKey(juce::Graphics &g, const PanelKey &k, bool down, bool hover)
{
	auto r = k.box;
	if (down)
		r = r.translated(0, 0.25f);
	const float radius = k.big || k.pad ? 0.9f : 0.7f;
	auto face = colour(k.pad ? "pad" : "key");
	if (down)
		face = face.darker(0.35f);
	else if (hover)
		face = face.brighter(0.18f);
	g.setColour(face.darker(0.4f));
	g.fillRoundedRectangle(r, radius);
	// the top, a little in from the sides that slope down to the well
	const auto top = r.reduced(0.55f).withTrimmedBottom(0.25f);
	g.setGradientFill(juce::ColourGradient(face.brighter(0.08f), 0, top.getY(), face.darker(0.08f), 0, top.getBottom(), false));
	g.fillRoundedRectangle(top, radius * 0.8f);
	g.setColour(juce::Colours::white.withAlpha(down ? 0.06f : 0.14f));
	g.fillRect(top.getX() + 0.4f, top.getY() + 0.15f, top.getWidth() - 0.8f, 0.2f);
}

void HardwareView::drawSlider(juce::Graphics &g, const Slider &s, bool hover)
{
	const auto r = s.capBox();
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillRoundedRectangle(r.translated(0.5f, 0.9f), 0.6f);
	auto body = colour("cap");
	if (hover)
		body = body.brighter(0.2f);
	// the cap: its grip ridges above and below the line, the sides shaded
	g.setGradientFill(juce::ColourGradient(body.brighter(0.1f), r.getX(), 0, colour("cap_shade"), r.getRight(), 0, false));
	g.fillRoundedRectangle(r, 0.6f);
	g.setColour(juce::Colours::black.withAlpha(0.18f));
	for (int i = 1; i < 6; ++i) {
		const float y = r.getY() + r.getHeight() * float(i) / 12.0f;
		g.fillRect(r.getX() + 0.8f, y, r.getWidth() - 1.6f, 0.18f);
		g.fillRect(r.getX() + 0.8f, r.getBottom() - (y - r.getY()), r.getWidth() - 1.6f, 0.18f);
	}
	g.setColour(s.volume ? colour("volume_line") : colour("cap_line"));
	g.fillRect(juce::Rectangle<float>(r.getX() + 0.7f, r.getCentreY() - 0.3f, r.getWidth() - 1.4f, 0.6f));
}

void HardwareView::drawKnob(juce::Graphics &g, bool hover)
{
	const auto &k = m_panel["knob"];
	const auto c = pointOf(k["c"]);
	const float skirt = num(k["skirt"]) / 2, cap = num(k["cap"]) / 2;
	const float v = m_tempo != nullptr ? m_tempo->getValue() : 0.5f;
	g.setColour(juce::Colours::black.withAlpha(0.3f));
	g.fillEllipse(juce::Rectangle<float>(2 * skirt, 2 * skirt).withCentre(c + juce::Point<float>(0.8f, 1.2f)));
	// the thin metal ring on the panel (photo 01), the knob's black body inside it, then its top
	g.setGradientFill(juce::ColourGradient(colour("knob_skirt").brighter(0.6f), c.x - skirt, c.y - skirt, colour("knob_skirt").darker(0.2f), c.x + skirt,
	                                       c.y + skirt, false));
	g.fillEllipse(juce::Rectangle<float>(2 * skirt, 2 * skirt).withCentre(c));
	const float body = skirt - 1.1f;
	g.setColour(colour("knob").darker(0.45f));
	g.fillEllipse(juce::Rectangle<float>(2 * body, 2 * body).withCentre(c));
	auto face = colour("knob");
	if (hover)
		face = face.brighter(0.15f);
	g.setGradientFill(juce::ColourGradient(face.brighter(0.12f), c.x - cap, c.y - cap, face.darker(0.35f), c.x + cap, c.y + cap, true));
	g.fillEllipse(juce::Rectangle<float>(2 * cap, 2 * cap).withCentre(c));
	const float a = juce::degreesToRadians(-135.0f + 270.0f * v);
	const juce::Point<float> d(std::sin(a), -std::cos(a));
	g.setColour(colour("knob_pointer"));
	g.drawLine(juce::Line<float>(c + d * (cap * num(k["pointer"][0])), c + d * (cap * num(k["pointer"][1]))), 0.7f);
}

// ------------------------------------------------------------------ the rear

// The rear (380 x 40 mm) drawn flat in one strip at its own proportions, across the view's width
// and centred down the panel's area, as the TR-808's, TR-909's and R-100's are.
namespace {
constexpr float kRearMargin = 16;
}

float HardwareView::rearScale() const { return (float(kWidth) - 2 * kRearMargin) / num(m_panel["rear"]["size"][0]); }
juce::Point<float> HardwareView::rearOrigin() const
{
	const float h = num(m_panel["rear"]["size"][1]) * rearScale();
	return {kRearMargin, (float(kPanelHeight) - h) / 2};
}

juce::Rectangle<float> HardwareView::jackBox(const Jack &j) const
{
	const float s = rearScale();
	return juce::Rectangle<float>(j.d * s, j.h * s).withCentre(rearOrigin() + j.c * s);
}

void HardwareView::paintRear(juce::Graphics &g)
{
	const auto &rear = m_panel["rear"];
	const float s = rearScale();
	const auto o = rearOrigin();
	const float w = num(rear["size"][0]), h = num(rear["size"][1]);
	const auto &col = rear["colours"];
	auto c = [&](const char *n) { return hex(col[n].toString()); };
	{
		const juce::Graphics::ScopedSaveState save(g);
		g.reduceClipRegion(juce::Rectangle<float>(o.x, o.y, w * s, h * s).getSmallestIntegerContainer());
		g.addTransform(juce::AffineTransform::scale(s).translated(o.x, o.y));
		// the face, its recessed plate, the DIN sockets' plate
		g.setColour(c("face"));
		g.fillRect(0.0f, 0.0f, w, h);
		const auto plate = boxOf(rear["plate"]);
		g.setColour(c("plate"));
		g.fillRoundedRectangle(plate, 1.2f);
		g.setColour(c("plate").darker(0.25f));
		g.drawRoundedRectangle(plate, 1.2f, 0.3f);
		const auto din = boxOf(rear["din_plate"]);
		g.setColour(c("face"));
		g.fillRoundedRectangle(din, 0.8f);
		g.setColour(c("plate").darker(0.25f));
		g.drawRoundedRectangle(din, 0.8f, 0.3f);
		for (const auto &sc : *rear["screws"].getArray()) {
			const auto p = pointOf(sc);
			const float d = num(rear["screw_d"]);
			g.setColour(c("screw"));
			g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(p));
			g.setColour(c("screw").darker(0.6f));
			g.drawLine(p.x - d * 0.3f, p.y, p.x + d * 0.3f, p.y, 0.35f);
			g.drawLine(p.x, p.y - d * 0.3f, p.x, p.y + d * 0.3f, 0.35f);
		}
		const auto ink = c("print");
		for (const auto &t : *rear["print"].getArray())
			printItem(g, t, ink);
		for (const auto &j : m_jacks)
			if (j.label.isNotEmpty())
				print(g, j.label, {j.c.x, j.ly}, num(rear["cap"], 2.0f), 0, ink);
		g.setColour(ink);
		for (const auto &r : *rear["rules"].getArray())
			g.fillRect(juce::Rectangle<float>(num(r[0]), num(r[1]) - 0.12f, num(r[2]) - num(r[0]), 0.24f));
		for (const auto &r : *rear["rule_v"].getArray()) {
			if (num(r[2]) > num(r[1]) + 2)
				g.fillRect(juce::Rectangle<float>(num(r[0]) - 0.12f, num(r[1]), 0.24f, num(r[2]) - num(r[1])));
			else
				g.fillRect(juce::Rectangle<float>(num(r[0]), num(r[1]) - 0.12f, num(r[2]) - num(r[0]), 0.24f));
		}
		for (const auto &l : *rear["logos"].getArray())
			if (const auto it = m_logos.find(l["mark"].toString()); it != m_logos.end() && it->second.picture != nullptr)
				it->second.picture->drawWithin(g, boxOf(l["box"]));
	}
	// the jacks, sockets and switch, in view px; a cable in each that something is plugged into
	for (int i = 0; i < int(m_jacks.size()); ++i) {
		const auto &j = m_jacks[size_t(i)];
		const auto r = jackBox(j);
		const bool hover = m_hover == Hit::Jack && m_hoverIndex == i;
		// the audio outs' plugs and cables are drawn after the jacks (drawRearCables)
		const bool plugged = j.role == "midi_in" || j.role == "midi_out" || j.role == "dc" || j.role == "footswitch";
		const bool dead = false;
		if (j.kind == "din") {
			g.setColour(c("din"));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff050505));
			g.fillEllipse(r.reduced(r.getWidth() * 0.14f));
			g.setColour(juce::Colour(0xff3c3c3e));
			for (int pin = 0; pin < 5; ++pin) {
				const float a = kPi * (1.0f + 0.25f * float(pin));
				const auto p = r.getCentre() + juce::Point<float>(std::cos(a), -std::sin(a)) * (r.getWidth() * 0.24f);
				g.fillEllipse(juce::Rectangle<float>(r.getWidth() * 0.09f, r.getWidth() * 0.09f).withCentre(p));
			}
			g.fillRect(juce::Rectangle<float>(r.getWidth() * 0.08f, r.getWidth() * 0.1f).withCentre(r.getCentre() + juce::Point<float>(0, -r.getHeight() * 0.36f)));
			if (plugged) {
				g.setColour(juce::Colour(0xff0d0d0e));
				g.fillEllipse(r.reduced(r.getWidth() * 0.08f));
				g.setColour(juce::Colour(0xff8d8d92));
				g.drawEllipse(r.reduced(r.getWidth() * 0.08f), 1.2f);
			}
		} else if (j.kind == "switch") {
			const bool on = m_proc.powered();
			g.setColour(c("switch"));
			g.fillRect(r);
			const auto rocker = r.reduced(r.getWidth() * 0.12f, r.getHeight() * 0.06f);
			g.setColour(c("switch_rocker"));
			g.fillRect(on ? rocker.withTrimmedBottom(rocker.getHeight() * 0.5f) : rocker.withTrimmedTop(rocker.getHeight() * 0.5f));
			g.setColour(juce::Colours::white.withAlpha(0.12f));
			g.fillRect((on ? rocker.withTrimmedBottom(rocker.getHeight() * 0.5f) : rocker.withTrimmedTop(rocker.getHeight() * 0.5f)).withHeight(1.5f));
		} else if (j.kind == "dc") {
			g.setColour(c("dc"));
			g.fillRect(r);
			g.setColour(juce::Colour(0xff050505));
			g.fillEllipse(juce::Rectangle<float>(r.getWidth() * 0.5f, r.getWidth() * 0.5f).withCentre(r.getCentre()));
			g.setColour(juce::Colour(0xffb0b0b0));
			g.fillEllipse(juce::Rectangle<float>(r.getWidth() * 0.14f, r.getWidth() * 0.14f).withCentre(r.getCentre()));
		} else {
			// a jack's black nut, its socket
			g.setColour(j.kind == "mini" ? c("mini_nut") : c("nut"));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff36363a));
			g.drawEllipse(r.reduced(r.getWidth() * 0.1f), 1.0f);
			g.setColour(c("socket"));
			g.fillEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.55f, r.getHeight() * 0.55f));
			if (plugged) {
				g.setColour(juce::Colour(0xff0a0a0a));
				g.fillEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.66f, r.getHeight() * 0.66f));
				g.setColour(juce::Colour(dead ? 0xff4a4a4e : 0xff9a9a9e));
				g.drawEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.66f, r.getHeight() * 0.66f), 1.4f);
			}
		}
		if (j.role == "footswitch" && m_display.footswitch) {
			g.setColour(lemus::panel::col::accent);
			g.fillEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.3f, r.getHeight() * 0.3f));
		}
		if (hover && (j.out >= 0 || j.role == "power" || j.role == "footswitch")) {
			g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
			if (j.kind == "switch")
				g.drawRect(r.expanded(3), 2.0f);
			else
				g.drawEllipse(r.expanded(3), 2.0f);
		}
	}
	drawRearCables(g);
}

// The cables, as the TR-909's REAR draws them: L and R(MONO) always (the main pair), and each
// individual out with one in. Each plug is seen end on over its jack, its cable hanging below the
// panel to a tag naming the plugin output it reaches (dashed when the DAW has that output off).
void HardwareView::drawRearCables(juce::Graphics &g)
{
	const float s = rearScale();
	const auto o = rearOrigin();
	const auto view = [&](juce::Point<float> mm) { return o + mm * s; };
	const float faceBottom = o.y + num(m_panel["rear"]["size"][1]) * s;
	const auto font = fonts::mono(11.0f);
	const float tagH = 27.0f, gap = 8.0f, edge = 8.0f;

	struct Cable {
		const Jack *jack;
		juce::String text;
		juce::Colour colour;
		bool on;
		float w, tx, ty;
	};
	std::vector<Cable> cables;
	const auto tagWidth = [&](const juce::String &t) {
		return juce::jmax(110.0f, juce::GlyphArrangement::getStringWidth(font, t) + 16.0f);
	};
	// the main pair: R(MONO)'s tag to the left of it, L's to the right
	const Jack *mainR = nullptr, *mainL = nullptr;
	for (const auto &j : m_jacks) {
		if (j.role == "mix_r")
			mainR = &j;
		else if (j.role == "mix_l")
			mainL = &j;
	}
	if (mainR != nullptr && mainL != nullptr) {
		const float w = tagWidth("Main R out"), ty = faceBottom + 100;
		const float rx = juce::jmax(edge + w / 2, view(mainR->c).x - 40);
		const float lx = juce::jmax(rx + w + gap, view(mainL->c).x + 40);
		cables.push_back({mainR, "Main R out", juce::Colour(0xff7aa2f7), true, w, rx, ty});
		cables.push_back({mainL, "Main L out", juce::Colour(0xff7aa2f7), true, w, lx, ty});
	}
	// the individual outs with a cable in, left to right, their tags in two rows so they never overlap
	std::vector<const Jack *> outs;
	for (const auto &j : m_jacks)
		if (j.out >= 0 && m_proc.cable(j.out))
			outs.push_back(&j);
	std::sort(outs.begin(), outs.end(), [](const Jack *a, const Jack *b) { return a->c.x < b->c.x; });
	float rowEnd[2] = {-1e9f, -1e9f};
	const float rowY[2] = {faceBottom + 160, faceBottom + 204};
	for (const auto *j : outs) {
		const bool on = m_proc.outputOn(j->out);
		const juce::String text = j->name + (on ? " output" : ": off in DAW");
		const float w = tagWidth(text), x = view(j->c).x;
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
		cables.push_back({j, text, on ? lemus::panel::col::accent : juce::Colour(0xff9aa4b1), on, w, best, rowY[row]});
	}

	// the cables, then the plugs over their jacks, then the tags over everything
	const float lw = 2.25f * s, d = 10.9f * s;
	for (const auto &cb : cables) {
		const auto from = view(cb.jack->c);
		const float drop = cb.ty - from.y;
		juce::Path p;
		p.startNewSubPath(from);
		p.cubicTo(from.x, from.y + drop * 0.6f, cb.tx, cb.ty - drop * 0.5f, cb.tx, cb.ty);
		g.setColour(juce::Colour(0xff2d2e33)); // lighter than the view behind it (0xff17181b), so it shows
		g.strokePath(p, juce::PathStrokeType(lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		g.setColour(juce::Colour(0xff5c5e65));
		g.strokePath(p, juce::PathStrokeType(0.6f * s * 0.5f), juce::AffineTransform::translation(-0.25f * s, 0));
	}
	for (const auto &cb : cables) {
		// the plug in the jack, end on: its knurled ring and the black boot
		const auto c = view(cb.jack->c);
		g.setColour(juce::Colour(0xff8e9095));
		g.fillEllipse(juce::Rectangle<float>(d * 1.06f, d * 1.06f).withCentre(c));
		g.setColour(juce::Colour(0xffb9bbbf));
		g.fillEllipse(juce::Rectangle<float>(d * 0.82f, d * 0.82f).withCentre(c));
		g.setColour(juce::Colour(0xff161618));
		g.fillEllipse(juce::Rectangle<float>(d * 0.57f, d * 0.57f).withCentre(c));
	}
	g.setFont(font);
	for (const auto &cb : cables) {
		const juce::Rectangle<float> tag(cb.tx - cb.w / 2, cb.ty, cb.w, tagH);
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

juce::Point<float> HardwareView::jackCentreForTests(const juce::String &name) const
{
	for (const auto &j : m_jacks)
		if (j.name == name)
			return jackBox(j).getCentre();
	return {};
}

int HardwareView::jackAt(juce::Point<float> p) const
{
	for (size_t i = 0; i < m_jacks.size(); ++i)
		if (jackBox(m_jacks[i]).expanded(3).contains(p))
			return int(i);
	return -1;
}

// ------------------------------------------------------------------ the bar, the tips

juce::String HardwareView::status() const
{
	if (!m_proc.romLoaded())
		return "NO ROMS: add hn61256p_c71_15179694.ic34, hn61256p_c72_15179695.ic35, hn61256p_c73_15179696.ic19 and "
		       "hn61256p_c74_15179697.ic22 to the ROM folder";
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) { return m_keys[size_t(i)].name; }));
	if (!m_proc.powered())
		return "OFF: the POWER switch (REAR)";
	if (m_proc.voiceMode())
		return lemus::panel::voiceModeStatus("Program ROM", true);
	if (m_display.syncing)
		return m_proc.synced() || m_proc.patterns() ? "SYNC: setting the unit to MIDI sync (S-M) with its keys" : "SYNC: setting the unit back to its own tempo";
	if (m_display.pattern >= 0) // PATTERN GROUP and number
		return juce::String("PATT ") + "ABCD"[m_display.pattern / 16] + "-" + juce::String(m_display.pattern % 16 + 1) + "   " + juce::String(m_display.bpm, 1) + " BPM";
	return {};
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	const auto sync = lemus::panel::syncOf(m_proc.synced(), m_proc.patterns());
	if (m_barSync >= 0)
		lemus::panel::drawSyncPill(g, m_bar[m_barSync], lemus::panel::syncText(sync), sync != lemus::panel::Sync::Off, m_hover == Hit::Bar && m_hoverIndex == m_barSync, barMono());
	lemus::panel::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hover == Hit::Bar && m_hoverIndex == m_barRear, barMono());
	lemus::panel::drawPill(g, m_bar[m_barService], "SERVICE", m_service, m_hover == Hit::Bar && m_hoverIndex == m_barService, barMono());
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() ? lemus::panel::col::accent : lemus::panel::col::status);
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hover == Hit::Bar && m_hoverIndex == lemus::panel::Bar::kHelp, barMono());
	if (m_hover == Hit::Bar && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverIndex, getLocalBounds().toFloat(), barMono());
}

// The control under the mouse (or the one being moved): its name and setting, or its computer key.
void HardwareView::drawTip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	const Hit hit = m_drag != Hit::None ? m_drag : m_hover;
	const int index = m_drag != Hit::None ? m_dragIndex : m_hoverIndex;
	switch (hit) {
	case Hit::Jack: {
		const auto &j = m_jacks[size_t(index)];
		const auto r = jackBox(j);
		if (j.role == "power")
			text = m_proc.powered() ? "POWER: on. Click to switch off (the battery keeps the patterns)" : "POWER: off. Click to switch on";
		else if (j.out >= 0) {
			if (!m_proc.cable(j.out))
				text = j.name + ": no cable, the voice is in the mix. Click to plug one in: the DAW's \"" + j.name + "\"";
			else if (m_proc.outputOn(j.out))
				text = j.name + ": cable in, on the DAW's \"" + j.name + "\", out of the mix. Click to pull it out";
			else
				text = j.name + ": cable in, but the DAW has \"" + j.name + "\" off, so it goes nowhere. Click to pull it out";
		}
		else if (j.role == "mix_l" || j.role == "mix_r")
			text = j.name + ": the plugin's main output";
		else if (j.role == "footswitch")
			text = "START/STOP: a footswitch. Hold the mouse on it to press it";
		else if (j.role == "midi_in")
			text = "MIDI IN: the host's MIDI";
		else if (j.role == "midi_out")
			text = "MIDI OUT: to the host";
		else
			text = j.name;
		at = {r.getCentreX(), r.getBottom() + 4.0f};
		break;
	}
	case Hit::Slider: {
		const auto &sl = m_sliders[size_t(index)];
		text = sl.name + "  " + (sl.param != nullptr ? sl.param->getCurrentValueAsText() : juce::String());
		const auto cap = sl.capBox();
		at = toView({cap.getCentreX(), cap.getBottom() + 0.5f});
		break;
	}
	case Hit::Knob: {
		const auto &k = m_panel["knob"];
		text = "TEMPO  " + (m_tempo != nullptr ? m_tempo->getCurrentValueAsText() : juce::String());
		at = toView(pointOf(k["c"]) + juce::Point<float>(0, num(k["skirt"]) / 2 + 0.5f));
		break;
	}
	case Hit::Cartridge: {
		const auto slot = boxOf(m_panel["cartridge"]["slot"]);
		text = m_display.cartIn ? "M-64C: in. Click to take it out (it keeps its memory)" : "CARTRIDGE: empty. Click to put the M-64C in";
		at = toView({slot.getCentreX(), slot.getBottom() + 0.5f});
		break;
	}
	case Hit::Key: {
		const auto &k = m_keys[size_t(index)];
		text = k.name;
		for (const auto &c : computerKeys())
			if (c.key == k.key)
				text << "   (" << keyName(c.c) << ")";
		if (k.key == kShift)
			text << "   (Shift)";
		else if (k.key == kPatternClear)
			text << "   (Backspace)";
		else if (k.key == kEnter)
			text << "   (Return)";
		at = toView({k.box.getCentreX(), k.box.getBottom() + 0.5f});
		break;
	}
	case Hit::Service: {
		const auto items = serviceItems();
		const auto &it = items[size_t(index)];
		if (it.param == nullptr)
			return;
		text = it.name + "  " + it.param->getCurrentValueAsText();
		at = {it.r.getCentreX(), it.r.getBottom() + 4.0f};
		break;
	}
	case Hit::BoardTrim: {
		const auto items = serviceItems();
		const auto &it = items[size_t(index)];
		if (it.param == nullptr)
			return;
		text = it.name + "  " + it.param->getCurrentValueAsText() + "   (drag up or down; double-click: factory)";
		at = boardTrimCentreForTests(index) + juce::Point<float>(0, 30);
		break;
	}
	case Hit::None:
	case Hit::Pan:
	case Hit::Bar: return;
	}
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), barMono());
}

// ------------------------------------------------------------------ the mouse

int HardwareView::keyAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (m_keys[i].box.expanded(0.4f).contains(mm))
			return int(i);
	return -1;
}

int HardwareView::sliderAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_sliders.size(); ++i) {
		const auto &s = m_sliders[i];
		if (s.capBox().expanded(0.6f).contains(mm) || s.channel.contains(mm))
			return int(i);
	}
	return -1;
}

bool HardwareView::knobAt(juce::Point<float> mm) const
{
	const auto &k = m_panel["knob"];
	return mm.getDistanceFrom(pointOf(k["c"])) <= num(k["skirt"]) / 2 + 1.0f;
}

bool HardwareView::cartridgeAt(juce::Point<float> mm) const { return boxOf(m_panel["cartridge"]["bay"]).contains(mm); }

void HardwareView::setHover(juce::Point<float> at)
{
	const auto hover = [this] { return std::make_tuple(m_hover, m_hoverIndex); };
	const auto before = hover();
	m_hover = Hit::None;
	m_hoverIndex = -1;
	if (at.y >= float(kPanelHeight)) {
		const int b = m_bar.hit(at);
		if (b != -1) {
			m_hover = Hit::Bar;
			m_hoverIndex = b;
		}
	} else if (m_rear) {
		if (const int j = jackAt(at); j >= 0) {
			m_hover = Hit::Jack;
			m_hoverIndex = j;
		}
	} else if (m_service) {
		if (const int i = serviceAt(at); i >= 0) {
			m_hover = Hit::Service;
			m_hoverIndex = i;
		} else if (const int t = onBoardCanvas(at) ? boardTrimAt(at) : -1; t >= 0) {
			m_hover = Hit::BoardTrim;
			m_hoverIndex = t;
		}
	} else if (onPanel(at)) {
		const auto mm = toMm(at);
		if (const int s = sliderAt(mm); s >= 0) {
			m_hover = Hit::Slider;
			m_hoverIndex = s;
		} else if (knobAt(mm)) {
			m_hover = Hit::Knob;
		} else if (const int k = keyAt(mm); k >= 0) {
			m_hover = Hit::Key;
			m_hoverIndex = k;
		} else if (cartridgeAt(mm)) {
			m_hover = Hit::Cartridge;
		}
	}
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hover = Hit::None;
	m_hoverIndex = -1;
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
	setHover(e.position);
	auto beginParam = [&](juce::RangedAudioParameter *p, Hit kind, int index) {
		if (p == nullptr)
			return;
		m_drag = kind;
		m_dragIndex = index;
		m_dragStart = e.position.y;
		m_dragValue = p->getValue();
		p->beginChangeGesture();
	};
	switch (m_hover) {
	case Hit::Bar:
		if (m_hoverIndex == lemus::panel::Bar::kHelp)
			m_help = true;
		else if (m_hoverIndex == m_barRear) {
			m_rear = !m_rear;
			m_service = false;
		} else if (m_hoverIndex == m_barService) {
			m_service = !m_service;
			m_rear = false;
		} else if (m_barSync >= 0 && m_hoverIndex == m_barSync) {
			m_syncList.open(*this, m_bar[m_barSync],
			                lemus::panel::syncLines(m_sync, m_patterns, lemus::panel::syncOf(m_proc.synced(), m_proc.patterns()), m_proc.standalone(), !m_proc.voiceMode()), barMono());
		}
		break;
	case Hit::Jack: {
		const auto &j = m_jacks[size_t(m_hoverIndex)];
		if (j.role == "power")
			m_proc.setPowered(!m_proc.powered());
		else if (j.out >= 0) {
			m_proc.setCable(j.out, !m_proc.cable(j.out));
			repaint();
		} else if (j.role == "footswitch") {
			m_footDown = true;
			m_proc.setFootswitch(true);
		}
		break;
	}
	case Hit::Slider: {
		auto &sl = m_sliders[size_t(m_hoverIndex)];
		beginParam(sl.param, Hit::Slider, m_hoverIndex);
		// a click on the slot away from the cap moves the cap there
		const auto mm = toMm(e.position);
		if (sl.param != nullptr && !sl.capBox().expanded(0.6f).contains(mm)) {
			m_dragValue = juce::jlimit(0.0f, 1.0f, (sl.bottom - mm.y) / (sl.bottom - sl.top));
			sl.param->setValueNotifyingHost(m_dragValue);
		}
		break;
	}
	case Hit::Knob: beginParam(m_tempo, Hit::Knob, 0); break;
	case Hit::Service: {
		const auto items = serviceItems();
		beginParam(items[size_t(m_hoverIndex)].param, Hit::Service, m_hoverIndex);
		m_dragStart = e.position.x; // a track: dragged sideways
		break;
	}
	case Hit::BoardTrim: beginParam(serviceItems()[size_t(m_hoverIndex)].param, Hit::BoardTrim, m_hoverIndex); break;
	case Hit::Cartridge: m_proc.setCartridge(!m_display.cartIn); break;
	case Hit::Key:
		if (m_held.mouseDown(m_hoverIndex, e.mods))
			m_mouseKey = m_hoverIndex;
		break;
	case Hit::None:
		if (onBoardCanvas(e.position)) {
			m_drag = Hit::Pan;
			m_panFrom = e.position;
		}
		break;
	case Hit::Pan: break;
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_drag == Hit::Pan) {
		m_pan += e.position - m_panFrom;
		m_panFrom = e.position;
		clampPan();
		m_viewChangedAt = juce::Time::getMillisecondCounter();
		repaint();
		return;
	}
	juce::RangedAudioParameter *p = nullptr;
	float travel = 0;
	if (m_drag == Hit::Slider) {
		const auto &sl = m_sliders[size_t(m_dragIndex)];
		p = sl.param;
		travel = (sl.bottom - sl.top) * panelPx();
	} else if (m_drag == Hit::Knob || m_drag == Hit::BoardTrim) {
		p = m_drag == Hit::Knob ? m_tempo : serviceItems()[size_t(m_dragIndex)].param;
		travel = 200;
	} else if (m_drag == Hit::Service) {
		const auto items = serviceItems();
		p = items[size_t(m_dragIndex)].param;
		travel = items[size_t(m_dragIndex)].r.getWidth();
		// a horizontal track: right is up
		if (p != nullptr) {
			m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (e.position.x - m_dragStart) / travel * (e.mods.isShiftDown() ? 0.1f : 1.0f));
			m_dragStart = e.position.x;
			p->setValueNotifyingHost(m_dragValue);
			repaint();
		}
		return;
	}
	if (p == nullptr)
		return;
	m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / travel * (e.mods.isShiftDown() ? 0.2f : 1.0f));
	m_dragStart = e.position.y;
	p->setValueNotifyingHost(m_dragValue);
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_drag == Hit::Pan) {
		m_drag = Hit::None;
		m_viewChangedAt = juce::Time::getMillisecondCounter() - 1000; // still: draw it sharp
	} else if (m_drag != Hit::None) {
		juce::RangedAudioParameter *p = m_drag == Hit::Slider ? m_sliders[size_t(m_dragIndex)].param
		                                : m_drag == Hit::Knob  ? m_tempo
		                                                       : serviceItems()[size_t(m_dragIndex)].param;
		if (p != nullptr)
			p->endChangeGesture();
		m_drag = Hit::None;
		m_dragIndex = -1;
	}
	if (m_mouseKey >= 0) {
		m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
	}
	if (m_footDown) {
		m_footDown = false;
		m_proc.setFootswitch(false);
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	setHover(e.position);
	juce::RangedAudioParameter *p = m_hover == Hit::Slider ? m_sliders[size_t(m_hoverIndex)].param
	                                : m_hover == Hit::Knob  ? m_tempo
	                                : m_hover == Hit::Service || m_hover == Hit::BoardTrim ? serviceItems()[size_t(m_hoverIndex)].param
	                                                                                       : nullptr;
	if (p != nullptr) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->getDefaultValue());
		p->endChangeGesture();
	} else if (onBoardCanvas(e.position)) {
		wholeBoard();
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	setHover(e.position);
	juce::RangedAudioParameter *p = m_hover == Hit::Slider ? m_sliders[size_t(m_hoverIndex)].param
	                                : m_hover == Hit::Knob  ? m_tempo
	                                : m_hover == Hit::Service || m_hover == Hit::BoardTrim ? serviceItems()[size_t(m_hoverIndex)].param
	                                                                                       : nullptr;
	if (p != nullptr) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.02f : 0.1f)));
		p->endChangeGesture();
	} else if (onBoardCanvas(e.position)) {
		zoomBoard(std::pow(2.0f, w.deltaY * 1.5f), e.position);
	}
}

void HardwareView::mouseMagnify(const juce::MouseEvent &e, float scale)
{
	if (onBoardCanvas(e.position))
		zoomBoard(scale, e.position);
}


// ------------------------------------------------------------------ the computer keys

int HardwareView::controlForChar(juce::juce_wchar c) const
{
	for (const auto &ck : computerKeys())
		if (ck.c == c)
			return keyIndex(ck.key);
	return -1;
}

std::vector<juce::String> HardwareView::helpLines(bool standalone)
{
	return {"1 2 3 4 5 6 7 8  Q W E R T Y U I   the pads 1-16",
	        "A S D F                            PATTERN GROUP A-D",
	        "G H                                PLAY: TRACK, PATTERN",
	        "Z X C V B                          SCALE, LAST STEP, INSTRUMENT, SHUFFLE, TEMPO",
	        "Backspace, Delete                  CLEAR",
	        "Return                             ENTER",
	        "Shift                              SHIFT, held while the computer's Shift is",
	        ",  .                               START, STOP/CONT",
	        "Space                              START, or STOP/CONT while running",
	        "",
	        "CARTRIDGE: click the slot to put the M-64C in or take it out; it keeps its memory.",
	        standalone ? "SHIFT + TEMPO in TRACK PLAY, stopped, steps the sync mode: S-d, S-t, S-M (MIDI clock from"
	                   : "SYNC: HOST puts the 707 in MIDI sync (S-M) with its own keys and runs it from the DAW's",
	        standalone ? "your MIDI input), then back to the 707's own tempo." : "transport, starting on the DAW's next bar line.",
	        "REAR: click an individual out to plug a cable in: its voice leaves the mix and plays on the",
	        "DAW's output of that name. Hold the mouse on START/STOP to press its footswitch; POWER",
	        "switches the 707 off and on.",
	        "SERVICE: the voicing board (wheel or pinch to zoom, drag to move); turn TM-1 (tempo) and",
	        "TM-2, TM-3 (accent) on it or in the drawer, beside the resonator X2 and the LCD's reading.",
	        "SYNC: PATTERN: MIDI notes 24 (C1) to 87 (D#6) play the patterns for as long as they're held:",
	        "GROUP A 1-16, then B, C and D.",
	        "Otherwise MIDI notes play the voices in TRACK PLAY: 35, 36 BD; 38, 40 SD; 41, 43 LT; 45, 47 MT;",
	        "48, 50 HT; 37 RIM; 56 COW; 39 HCP; 54 TAMB; 42, 44 CH; 46 OH; 49 crash; 51 ride.",
	        "On any channel (OMNI ON). SHIFT + MIDI CH shows the 707's channel (10); with ENTER it",
	        "switches OMNI, with a pad it sets the channel."};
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
	auto press = [&](int key) {
		if (const int i = keyIndex(key); i >= 0) {
			m_held.keyDown(k.getKeyCode(), i);
			return true;
		}
		return false;
	};
	if (spaceIsOurs(k))
		return press(m_display.running ? kStopCont : kStart);
	if (isClear(k))
		return press(kPatternClear);
	if (k.getKeyCode() == juce::KeyPress::returnKey)
		return press(kEnter);
	if (const int i = controlForChar(usKey(k)); i >= 0) {
		m_held.keyDown(k.getKeyCode(), i);
		return true;
	}
	return false;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

void HardwareView::modifierKeysChanged(const juce::ModifierKeys &m)
{
	// the computer's Shift holds the 707's SHIFT
	if (m.isShiftDown() == m_shiftHeld)
		return;
	m_shiftHeld = m.isShiftDown();
	const int i = keyIndex(kShift);
	if (!m_held.latched(i))
		m_held.set(i, m_shiftHeld);
}

void HardwareView::focusLost(FocusChangeType)
{
	m_held.focusLost();
	m_shiftHeld = false;
}

} // namespace tr707
