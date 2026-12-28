#include "HardwareView.h"

#include "Fonts.h"
#include "Matrix1000Panel.h"

#include <cmath>
#include <map>

namespace matrix1000 {

namespace {

constexpr float kPx = HardwareView::kPxPerMm;

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(Matrix1000Panel::panel_json, Matrix1000Panel::panel_jsonSize));
	return v;
}

float num(const juce::var &v, float fallback = 0) { return v.isVoid() || v.isUndefined() ? fallback : float(double(v)); }
juce::Point<float> pointOf(const juce::var &v) { return {num(v[0]), num(v[1])}; }
juce::Rectangle<float> boxOf(const juce::var &v) { return {num(v[0]), num(v[1]), num(v[2]), num(v[3])}; }
juce::Rectangle<float> view(juce::Rectangle<float> mm) { return mm * kPx; }
juce::Point<float> view(juce::Point<float> mm) { return mm * kPx; }
juce::Colour colour(const juce::String &name)
{
	static std::map<juce::String, juce::Colour> known; // the message thread's alone
	if (const auto it = known.find(name); it != known.end())
		return it->second;
	const auto s = panel()["colours"][juce::Identifier(name)].toString();
	const auto c = s.isEmpty() ? juce::Colours::magenta : juce::Colour::fromString("ff" + s.fromFirstOccurrenceOf("#", false, false));
	known[name] = c;
	return c;
}

// The display's segments and the LEDs lit: red LEDs (the photo's lit display, 104411550_0.jpg).
const juce::Colour kLedOn{0xffff2a2a};

juce::Point<float> polar(juce::Point<float> c, float deg, float r)
{
	const float a = juce::degreesToRadians(deg);
	return {c.x + r * std::sin(a), c.y - r * std::cos(a)};
}

float capRatio()
{
	static const float r = [] {
		juce::GlyphArrangement ga;
		ga.addLineOfText(juce::Font(juce::FontOptions(fonts::legend()).withHeight(100.0f)), "H", 0, 0);
		juce::Path p;
		ga.createPath(p);
		return p.getBounds().getHeight() / 100.0f;
	}();
	return r;
}

// `text` as a path in view pixels: cap height `cap` mm centred on `midY`, its ink centred on x,
// condensed as the panel's print (Helvetica Bold Condensed in the photo: 0.82 of Liberation Sans
// Bold's width at its cap height).
juce::Path textPath(const juce::String &text, float x, float midY, float cap, float condense = 0.82f)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(juce::Font(juce::FontOptions(fonts::legend()).withHeight(100.0f)), text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto b = p.getBounds();
	if (b.isEmpty())
		return {};
	const float sy = cap * kPx / (capRatio() * 100.0f);
	const float sx = sy * condense;
	const float width = b.getWidth() * sx;
	p.applyTransform(juce::AffineTransform::translation(-b.getX(), 0).scaled(sx, sy).translated(x * kPx - width / 2, (midY + cap / 2) * kPx));
	return p;
}

// The keys' names and the computer keys that press them, in Board::Key order.
struct KeyInfo {
	const char *id, *name, *computer;
};
const KeyInfo kKeyInfo[Board::kKeys] = {
	{"key0", "0", "0"}, {"key1", "1", "1"}, {"key2", "2", "2"}, {"key3", "3", "3"}, {"key4", "4", "4"},
	{"key5", "5", "5"}, {"key6", "6", "6"}, {"key7", "7", "7"}, {"key8", "8", "8"}, {"key9", "9", "9"},
	{"select", "Select", "S"}, {"bank", "Bank Lock", "B"}, {"plus", "+", "="}, {"minus", "\xe2\x88\x92", "-"}, {"enter", "Enter", "Return"},
};

// The 7-segment digit's segments a-g in `box` (mm), slanted as the display's (10 degrees).
std::array<juce::Path, 7> segments(juce::Rectangle<float> box)
{
	const float t = box.getWidth() * 0.16f, gap = t * 0.15f;
	const float slant = std::tan(juce::degreesToRadians(10.0f));
	const float lean = box.getHeight() * slant / 2; // the box is the slanted digit's own, as measured
	const float x0 = box.getX() + lean, x1 = box.getRight() - lean;
	const float ya = box.getY() + t / 2, yg = box.getCentreY(), yd = box.getBottom() - t / 2;
	auto sk = [&](juce::Point<float> p) { return view(juce::Point<float>(p.x + (box.getBottom() - p.y) * slant - box.getHeight() * slant / 2, p.y)); };
	auto horizontal = [&](float yc) {
		juce::Path p;
		p.startNewSubPath(sk({x0 + t / 2 + gap, yc}));
		for (const auto &q : std::initializer_list<juce::Point<float>>{{x0 + t + gap, yc - t / 2}, {x1 - t - gap, yc - t / 2}, {x1 - t / 2 - gap, yc},
		                                                             {x1 - t - gap, yc + t / 2}, {x0 + t + gap, yc + t / 2}})
			p.lineTo(sk(q));
		p.closeSubPath();
		return p;
	};
	auto vertical = [&](float xc, float y0, float y1) {
		juce::Path p;
		p.startNewSubPath(sk({xc, y0 + t / 2 + gap}));
		for (const auto &q : std::initializer_list<juce::Point<float>>{{xc + t / 2, y0 + t + gap}, {xc + t / 2, y1 - t - gap}, {xc, y1 - t / 2 - gap},
		                                                             {xc - t / 2, y1 - t - gap}, {xc - t / 2, y0 + t + gap}})
			p.lineTo(sk(q));
		p.closeSubPath();
		return p;
	};
	const float xl = x0 + t / 2, xr = x1 - t / 2;
	return {horizontal(ya), vertical(xr, ya, yg), vertical(xr, yg, yd), horizontal(yd), vertical(xl, yg, yd), vertical(xl, ya, yg), horizontal(yg)};
}

juce::Point<float> decimalPoint(juce::Rectangle<float> box) { return {box.getRight() - 0.3f, box.getBottom() - 0.6f}; }

} // namespace

// ============================================================================== setup

HardwareView::HardwareView(Matrix1000Processor &p) : m_proc(p)
{
	const auto &v = panel();
	m_volume = p.params().getParameter(v["knob"]["param"].toString());
	std::map<juce::String, const juce::var *> byId;
	for (const auto &k : *v["keys"].getArray())
		byId[k["id"].toString()] = &k;
	for (const auto &info : kKeyInfo) {
		Key key;
		key.id = info.id;
		key.name = juce::String::fromUTF8(info.name);
		key.computer = info.computer;
		if (const auto it = byId.find(key.id); it != byId.end()) {
			const auto &k = *it->second;
			key.box = boxOf(k["box"]);
			if (k.hasProperty("legend")) {
				const auto &l = k["legend"];
				key.legend = {juce::String::fromUTF8(l["text"].toString().toRawUTF8()), num(l["x"]), num(l["y"]), num(l["cap"], 3.0f), colour("key_text")};
			}
		}
		m_keys.push_back(key);
	}
	m_held.reset(m_keys.size(), [this](int i, bool down) { m_proc.setKey(i, down); });
	m_displayAreas.push_back(view(boxOf(v["display"]["window"])).expanded(2).toNearestInt());
	for (const auto &l : *v["leds"].getArray()) {
		const float r = num(l["d"], 2.6f) * 1.3f;
		m_displayAreas.push_back(view(juce::Rectangle<float>(2 * r, 2 * r).withCentre(pointOf(l["c"]))).expanded(2).toNearestInt());
	}
	buildStatic();
	setWantsKeyboardFocus(true);
	setOpaque(true);
	m_display = m_proc.display();
	m_signature = signature();
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_held.releaseAll(true);
}

void HardwareView::addFill(juce::Colour c, const juce::Path &p)
{
	if (!m_layers.empty() && m_layers.back().colour == c)
		m_layers.back().path.addPath(p);
	else
		m_layers.push_back({c, p});
}

// Everything printed or fixed: the face, the ears' slots, the screws, the blue stripe, the display's
// window, the knob's skirt, the power switch's bezel, the legends.
void HardwareView::buildStatic()
{
	const auto &v = panel();
	{
		juce::Path p;
		p.addRectangle(0, 0, float(kWidth), float(kPanelHeight));
		addFill(colour("face"), p);
	}
	{
		const auto &s = v["slots"];
		juce::Path p;
		const float w = num(s["w"], 8.8f), h = num(s["h"], 6.6f);
		for (const auto &c : *s["centres"].getArray())
			p.addRoundedRectangle(view(juce::Rectangle<float>(w, h).withCentre(pointOf(c))), h * kPx / 2);
		addFill(colour("slot"), p);
	}
	{
		juce::Path heads, crosses;
		const float d = num(v["screws"]["d"], 5.6f);
		for (const auto &c : *v["screws"]["centres"].getArray()) {
			const auto cc = pointOf(c);
			heads.addEllipse(view(juce::Rectangle<float>(d, d).withCentre(cc)));
			crosses.addRectangle(view(juce::Rectangle<float>(d * 0.62f, 0.55f).withCentre(cc)));
			crosses.addRectangle(view(juce::Rectangle<float>(0.55f, d * 0.62f).withCentre(cc)));
		}
		addFill(colour("screw"), heads);
		addFill(juce::Colour(0xff0a0a0c), crosses);
	}
	{
		juce::Path p;
		p.addRectangle(view(boxOf(v["stripe"]["box"])));
		addFill(colour("stripe"), p);
	}
	{
		juce::Path w, segs;
		const auto &d = v["display"];
		w.addRoundedRectangle(view(boxOf(d["window"])), 0.6f * kPx);
		addFill(colour("display"), w);
		for (const auto &b : *d["digits"].getArray()) {
			for (const auto &s : segments(boxOf(b)))
				segs.addPath(s);
			segs.addEllipse(juce::Rectangle<float>(1.2f * kPx, 1.2f * kPx).withCentre(view(decimalPoint(boxOf(b)))));
		}
		addFill(colour("display_filter"), segs);
	}
	{
		const auto &k = v["knob"];
		const auto c = view(pointOf(k["c"]));
		const float r = num(k["d"], 13.2f) / 2 * kPx;
		juce::Path shadow, skirt;
		shadow.addEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(c.translated(0.6f, 1.2f)));
		skirt.addEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(c));
		addFill(juce::Colours::black.withAlpha(0.45f), shadow);
		addFill(colour("skirt"), skirt);
	}
	{
		juce::Path bezel;
		bezel.addRoundedRectangle(view(boxOf(v["power"]["bezel"])), 0.5f * kPx);
		addFill(colour("bezel"), bezel);
	}
	{
		std::vector<Text> texts;
		for (const auto &t : *v["texts"]["legends"].getArray())
			texts.push_back({t["text"].toString(), num(t["x"]), num(t["y"]), num(t["cap"], 2.3f), colour(t["colour"].toString())});
		std::stable_sort(texts.begin(), texts.end(), [](const Text &a, const Text &b) { return a.colour.getARGB() < b.colour.getARGB(); });
		for (const auto &t : texts)
			addFill(t.colour, textPath(t.text, t.x, t.y, t.cap));
	}
}

// ============================================================================== painting

void HardwareView::timerCallback()
{
	if (!m_focused && isShowing()) {
		grabKeyboardFocus(); // the computer keys work without a click first
		m_focused = true;
	}
	const auto d = m_proc.display();
	const bool displayChanged = d.digits != m_display.digits || d.leds != m_display.leds;
	m_display = d;
	if (const auto s = signature(); s != m_signature) {
		m_signature = s;
		repaint();
	} else if (displayChanged) {
		for (const auto &r : m_displayAreas)
			repaint(r);
	}
}

uint64_t HardwareView::signature() const
{
	uint64_t h = 1469598103934665603ull;
	auto mix = [&h](uint64_t x) { h = (h ^ x) * 1099511628211ull; };
	if (m_volume != nullptr)
		mix(uint64_t(m_volume->getValue() * 65536.0f));
	mix(uint64_t(m_proc.powered()) | uint64_t(m_proc.warmingUp()) << 1 | uint64_t(m_proc.romsLoaded()) << 2 | uint64_t(m_proc.asleep()) << 3);
	const auto &marks = m_proc.artwork().marks();
	mix(marks.size());
	for (const auto &m : marks)
		mix(uint64_t(reinterpret_cast<uintptr_t>(m.picture.get())) ^ uint64_t(m.outline.getBounds().getWidth() * 1000.0f));
	return h;
}

void HardwareView::paint(juce::Graphics &g)
{
	paintPanel(g);
	drawBar(g);
	if (m_help)
		lemus::panel::drawHelp(g, getLocalBounds().toFloat(), "MATRIX-1000",
		                       lemus::panel::byPlace({"0 1 2 3 4 5 6 7 8 9   the number keys (the numeric keypad's too)",
		                                              "-  =                  - and + (the numeric keypad's - and + too)",
		                                              "S  B                  Select, Bank Lock", "Return                Enter",
		                                              "Volume: drag up and down, Shift for fine, double-click for the start position, or the mouse wheel",
		                                              "Power: click the rocker"}),
		                       barMono());
	else
		drawTip(g);
}

void HardwareView::paintPanel(juce::Graphics &g)
{
	const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
	if (!m_static.isValid() || std::abs(scale - m_staticScale) > 1e-3f) {
		m_staticScale = scale;
		m_static = juce::Image(juce::Image::RGB, juce::jmax(1, int(std::ceil(float(kWidth) * scale))), juce::jmax(1, int(std::ceil(float(kPanelHeight) * scale))), false);
		juce::Graphics ig(m_static);
		ig.addTransform(juce::AffineTransform::scale(scale));
		for (const auto &l : m_layers) {
			ig.setColour(l.colour);
			ig.fillPath(l.path);
		}
	}
	g.drawImageTransformed(m_static, juce::AffineTransform::scale(1.0f / scale));
	drawMarks(g);
	drawDisplay(g);
	const auto &v = panel();
	int i = 0;
	for (const auto &l : *v["leds"].getArray())
		drawLed(g, pointOf(l["c"]), num(l["d"], 2.6f), m_proc.powered() && ((m_display.leds >> i++) & 1));
	drawKnob(g, m_hoverKnob || m_dragKnob);
	for (int k = 0; k < int(m_keys.size()); ++k)
		drawKey(g, m_keys[size_t(k)], m_held.down(k), k == m_hoverKey);
	drawPower(g, m_hoverPower);
}

void HardwareView::drawMarks(juce::Graphics &g) const
{
	for (const auto &l : *panel()["logos"].getArray()) {
		const auto *mark = m_proc.artwork().find(l["mark"].toString());
		if (mark == nullptr)
			continue;
		const auto box = view(boxOf(l["box"]));
		if (mark->picture != nullptr) {
			mark->picture->drawWithin(g, box);
		} else {
			g.setColour(colour("legend"));
			g.fillPath(mark->outline, juce::AffineTransform::scale(kPx));
		}
	}
}

void HardwareView::drawDisplay(juce::Graphics &g) const
{
	if (!m_proc.romsLoaded() || !m_proc.powered())
		return;
	const auto &digits = *panel()["display"]["digits"].getArray();
	juce::Path lit;
	for (int i = 0; i < digits.size() && i < 3; ++i) {
		const auto box = boxOf(digits[i]);
		const uint8_t bits = m_display.digits[size_t(i)];
		const auto segs = segments(box);
		for (int s = 0; s < 7; ++s)
			if ((bits >> s) & 1)
				lit.addPath(segs[size_t(s)]);
		if ((bits >> 7) & 1)
			lit.addEllipse(juce::Rectangle<float>(1.2f * kPx, 1.2f * kPx).withCentre(view(decimalPoint(box))));
	}
	if (!lit.isEmpty()) {
		g.setColour(kLedOn.withAlpha(0.25f));
		g.strokePath(lit, juce::PathStrokeType(0.6f * kPx, juce::PathStrokeType::curved));
		g.setColour(kLedOn);
		g.fillPath(lit);
	}
}

void HardwareView::drawLed(juce::Graphics &g, juce::Point<float> c, float d, bool lit) const
{
	const auto r = view(juce::Rectangle<float>(d, d).withCentre(c));
	if (lit) {
		g.setColour(kLedOn.withAlpha(0.3f));
		g.fillEllipse(r.expanded(r.getWidth() * 0.45f));
	}
	g.setColour(lit ? kLedOn : colour("led_off"));
	g.fillEllipse(r);
	g.setColour(juce::Colours::white.withAlpha(lit ? 0.5f : 0.14f));
	g.fillEllipse(r.reduced(r.getWidth() * 0.32f).translated(-r.getWidth() * 0.1f, -r.getHeight() * 0.12f));
}

void HardwareView::drawKnob(juce::Graphics &g, bool hover) const
{
	const auto &k = panel()["knob"];
	const auto c = view(pointOf(k["c"]));
	const float r = num(k["d"], 13.2f) / 2 * kPx * 0.86f;
	const auto cap = juce::Rectangle<float>(2 * r, 2 * r).withCentre(c);
	const auto black = colour("skirt");
	g.setGradientFill(juce::ColourGradient(black.brighter(hover ? 0.5f : 0.3f), cap.getX(), cap.getY(), black, cap.getRight(), cap.getBottom(), false));
	g.fillEllipse(cap);
	// the white dot, over a 300 degree travel
	const float value = m_volume != nullptr ? m_volume->getValue() : 0.0f;
	const float a = num(k["from"], -150) + (num(k["to"], 150) - num(k["from"], -150)) * value;
	const auto dot = polar(pointOf(k["c"]), a, num(k["pointer_r"], 3.9f));
	g.setColour(colour("legend"));
	g.fillEllipse(view(juce::Rectangle<float>(1.4f, 1.4f).withCentre(dot)));
}

void HardwareView::drawKey(juce::Graphics &g, const Key &k, bool down, bool hover) const
{
	auto r = view(k.box);
	const float dy = down ? 0.25f * kPx : 0.0f;
	const auto grey = colour("key");
	g.setColour(juce::Colours::black.withAlpha(0.5f));
	g.fillRoundedRectangle(r.translated(0.5f, 1.5f), 0.7f * kPx);
	g.setColour(grey.darker(0.6f));
	g.fillRoundedRectangle(r, 0.7f * kPx);
	auto face = r.withTrimmedRight(0.35f * kPx).withTrimmedBottom(0.45f * kPx).translated(0, dy);
	const auto top = down ? grey.darker(0.2f) : hover ? grey.brighter(0.25f) : grey;
	g.setGradientFill(juce::ColourGradient(top.brighter(0.15f), face.getX(), face.getY(), top.darker(0.1f), face.getX(), face.getBottom(), false));
	g.fillRoundedRectangle(face, 0.6f * kPx);
	g.setColour(juce::Colours::white.withAlpha(down ? 0.08f : 0.18f));
	g.drawLine(face.getX() + 3, face.getY() + 1.2f, face.getRight() - 3, face.getY() + 1.2f, 1.0f);
	if (k.legend.text.isNotEmpty()) {
		g.setColour(k.legend.colour);
		g.fillPath(textPath(k.legend.text, k.legend.x, k.legend.y, k.legend.cap, 0.9f), juce::AffineTransform::translation(0, dy));
	}
}

void HardwareView::drawPower(juce::Graphics &g, bool hover) const
{
	const auto r = view(boxOf(panel()["power"]["rocker"]));
	const bool on = m_proc.powered();
	const auto face = colour("rocker");
	// a rocker: the pressed half sits lower, lit from above
	auto upper = r.withHeight(r.getHeight() / 2), lower = r.withTrimmedTop(r.getHeight() / 2);
	g.setColour(face.brighter(hover ? 0.4f : 0.25f));
	g.fillRect(on ? upper : lower);
	g.setColour(face);
	g.fillRect(on ? lower : upper);
	g.setColour(juce::Colours::white.withAlpha(0.7f));
	const auto dot = juce::Point<float>(r.getCentreX(), upper.getY() + upper.getHeight() * 0.45f);
	g.fillEllipse(juce::Rectangle<float>(0.9f * kPx, 0.9f * kPx).withCentre(dot));
}

juce::String HardwareView::status() const
{
	if (!m_proc.romsLoaded())
		return "NO ROMS: add the OS and patch EPROMs to the ROM folder";
	if (!m_proc.powered())
		return "POWER OFF";
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) { return m_keys[size_t(i)].name; }));
	if (const auto s = m_proc.status(); s.isNotEmpty())
		return s;
	return m_proc.asleep() ? "IDLE" : "";
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() ? lemus::panel::col::accent : lemus::panel::col::status);
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

void HardwareView::drawTip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	const auto &v = panel();
	if (m_hoverKnob || m_dragKnob) {
		if (m_volume == nullptr)
			return;
		text = m_volume->getName(100) + "  " + m_volume->getCurrentValueAsText();
		at = view(pointOf(v["knob"]["c"]) + juce::Point<float>(0, num(v["knob"]["d"], 13.2f) / 2 + 0.6f));
	} else if (m_hoverPower) {
		text = juce::String("Power  ") + (m_proc.powered() ? "on" : "off");
		at = view(juce::Point<float>(boxOf(v["power"]["bezel"]).getCentreX(), boxOf(v["power"]["bezel"]).getBottom() + 0.5f));
	} else if (m_hoverKey >= 0) {
		const auto &key = m_keys[size_t(m_hoverKey)];
		text = key.name + "   (" + key.computer + ")";
		at = view(juce::Point<float>(key.box.getCentreX(), key.box.getBottom() + 0.5f));
	} else {
		return;
	}
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), barMono());
}

// ============================================================================== the mouse

bool HardwareView::onKnob(juce::Point<float> mm) const
{
	const auto &k = panel()["knob"];
	return mm.getDistanceFrom(pointOf(k["c"])) < num(k["d"], 13.2f) / 2 + 0.6f;
}

bool HardwareView::onPower(juce::Point<float> mm) const { return boxOf(panel()["power"]["bezel"]).expanded(0.5f).contains(mm); }

int HardwareView::keyAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (m_keys[i].box.expanded(0.4f).contains(mm))
			return int(i);
	return -1;
}

void HardwareView::setHover(juce::Point<float> at)
{
	const auto mm = toMm(at);
	const bool onPanel = at.y < float(kPanelHeight);
	const bool knob = onPanel && onKnob(mm);
	const bool power = onPanel && !knob && onPower(mm);
	const int key = onPanel && !knob && !power ? keyAt(mm) : -1;
	const int bar = onPanel ? -1 : m_bar.hit(at);
	if (knob != m_hoverKnob || power != m_hoverPower || key != m_hoverKey || bar != m_hoverBar) {
		m_hoverKnob = knob;
		m_hoverPower = power;
		m_hoverKey = key;
		m_hoverBar = bar;
		repaint();
	}
}

void HardwareView::hoverForTests(const juce::String &id)
{
	m_hoverKnob = id == "volume";
	m_hoverPower = id == "power";
	m_hoverKey = -1;
	for (int i = 0; i < int(m_keys.size()); ++i)
		if (m_keys[size_t(i)].id == id)
			m_hoverKey = i;
	repaint();
}

void HardwareView::showHelpForTests(bool on)
{
	m_help = on;
	repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKnob = m_hoverPower = false;
	m_hoverKey = m_hoverBar = -1;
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
		if (m_bar.hit(e.position) == lemus::panel::Bar::kHelp)
			m_help = true;
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (onKnob(mm) && m_volume != nullptr) {
		m_dragKnob = true;
		m_dragStart = e.position.y;
		m_dragValue = m_volume->getValue();
		m_volume->beginChangeGesture();
		return;
	}
	if (onPower(mm)) {
		m_proc.setPowered(!m_proc.powered());
		repaint();
		return;
	}
	if (const int k = keyAt(mm); k >= 0 && m_held.mouseDown(k, e.mods))
		m_mouseKey = k;
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (!m_dragKnob)
		return;
	m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / (e.mods.isShiftDown() ? 1000.0f : 200.0f));
	m_dragStart = e.position.y;
	m_volume->setValueNotifyingHost(m_dragValue);
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_dragKnob) {
		m_volume->endChangeGesture();
		m_dragKnob = false;
	}
	if (m_mouseKey >= 0) {
		m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	if (e.position.y >= float(kPanelHeight) || m_volume == nullptr || !onKnob(toMm(e.position)))
		return;
	m_volume->beginChangeGesture();
	m_volume->setValueNotifyingHost(m_volume->getDefaultValue());
	m_volume->endChangeGesture();
	repaint();
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	if (e.position.y >= float(kPanelHeight) || m_volume == nullptr || !onKnob(toMm(e.position)))
		return;
	m_volume->beginChangeGesture();
	m_volume->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, m_volume->getValue() + (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.05f : 0.25f)));
	m_volume->endChangeGesture();
	repaint();
}

// ============================================================================== the computer keys

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	switch (lemus::panel::commonKey(k)) {
	case lemus::panel::Common::Help:
		m_help = !m_help;
		repaint();
		return true;
	case lemus::panel::Common::Escape:
		m_help = false;
		m_held.releaseAll(true);
		repaint();
		return true;
	case lemus::panel::Common::None: break;
	}
	if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown())
		return false;
	int key = -1;
	const int code = k.getKeyCode();
	if (code >= juce::KeyPress::numberPad0 && code <= juce::KeyPress::numberPad9)
		key = code - juce::KeyPress::numberPad0;
	else if (code == juce::KeyPress::numberPadSubtract)
		key = Board::Minus;
	else if (code == juce::KeyPress::numberPadAdd)
		key = Board::Plus;
	else if (code == juce::KeyPress::returnKey)
		key = Board::Enter;
	else if (const auto c = lemus::panel::usKey(k); c >= '0' && c <= '9')
		key = int(c - '0');
	else if (c == '-')
		key = Board::Minus;
	else if (c == '=')
		key = Board::Plus;
	else {
		const auto t = juce::CharacterFunctions::toLowerCase(k.getTextCharacter());
		if (t == 's')
			key = Board::Select;
		else if (t == 'b')
			key = Board::BankLock;
	}
	if (key < 0)
		return false; // Space and the rest go on to the host
	m_held.keyDown(code, key);
	repaint();
	return true;
}

bool HardwareView::keyStateChanged(bool)
{
	if (!m_held.keysChanged())
		return false;
	repaint();
	return true;
}

void HardwareView::focusLost(FocusChangeType)
{
	m_held.focusLost();
	repaint();
}

} // namespace matrix1000
