#include "HardwareView.h"
#include "Fonts.h"
#include "VortexPanel.h"

#include <cmath>
#include <tuple>

namespace vortex {

namespace {

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(VortexPanel::panel_json, VortexPanel::panel_jsonSize));
	return v;
}

float num(const juce::var &v, float fallback = 0) { return v.isVoid() ? fallback : float(double(v)); }
juce::Point<float> pointOf(const juce::var &v) { return {num(v[0]), num(v[1])}; }
juce::Rectangle<float> boxOf(const juce::var &v) { return {num(v[0]), num(v[1]), num(v[2]), num(v[3])}; }
juce::Colour colour(const juce::String &name)
{
	const auto s = panel()["colours"][juce::Identifier(name)].toString();
	return juce::Colour::fromString("ff" + s.fromFirstOccurrenceOf("#", false, false));
}

constexpr float kPx = HardwareView::kPxPerMm;
constexpr float kPi = 3.14159265f;

Board::Switch switchNamed(const juce::String &n)
{
	static const std::map<juce::String, Board::Switch> names = {
		{"store", Board::kStore},       {"clear", Board::kClear},     {"pedal", Board::kPedalButton},
		{"preset", Board::kPresetReg},  {"ab", Board::kAB},           {"tap", Board::kFootTap},
		{"fab", Board::kFootAB},        {"bypass", Board::kFootBypass}, {"step", Board::kFootStep}};
	const auto it = names.find(n);
	return it == names.end() ? Board::kSwitchCount : it->second;
}

int lampNamed(const juce::String &n)
{
	static const std::map<juce::String, int> names = {{"a", Board::kLampA},         {"b", Board::kLampB},
	                                                  {"value", Board::kLampValue}, {"register", Board::kLampRegister},
	                                                  {"pedal", Board::kLampPedal}, {"lvl", Board::kLampLevel},
	                                                  {"ovl", Board::kLampOverload}};
	const auto it = names.find(n);
	return it == names.end() ? -1 : it->second;
}

// Panel legends in Helvetica Neue (cap height about 0.717 of the font's height), cap height in mm:
// the front's bold italic, the rear's bold.
juce::Font legendFont(float capMm, bool italic)
{
	return juce::Font(juce::FontOptions("Helvetica Neue", capMm * kPx / 0.717f, italic ? juce::Font::bold | juce::Font::italic : juce::Font::bold));
}

// A legend in its measured box (mm: x, y, w, h with h the cap height), fitted to its width.
void drawLegendBox(juce::Graphics &g, const juce::String &text, juce::Rectangle<float> box, juce::Colour c)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(legendFont(box.getHeight(), true), text, 0, 0);
	const auto ink = ga.getBoundingBox(0, -1, true);
	if (ink.getWidth() <= 0)
		return;
	const float sx = box.getWidth() * kPx / ink.getWidth();
	const float baseline = box.getBottom() * kPx;
	g.setColour(c);
	ga.draw(g, juce::AffineTransform::translation(-ink.getX(), 0).scaled(sx, 1.0f).translated(box.getX() * kPx, baseline));
}

// A legend centred on a row (mm), at its natural width.
void drawLegend(juce::Graphics &g, const juce::String &text, juce::Point<float> at, float capMm, juce::Colour c, juce::Justification just)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(legendFont(capMm, false), text, 0, 0);
	const auto bounds = ga.getBoundingBox(0, -1, true);
	float left = at.x * kPx;
	if (just.testFlags(juce::Justification::horizontallyCentred))
		left -= bounds.getWidth() / 2;
	else if (just.testFlags(juce::Justification::right))
		left -= bounds.getWidth();
	const float baseline = at.y * kPx + capMm * kPx / 2;
	g.setColour(c);
	ga.draw(g, juce::AffineTransform::translation(left - bounds.getX(), baseline));
}

juce::Justification justOf(const juce::var &l)
{
	return l["align"].toString() == "left"    ? juce::Justification::centredLeft
	     : l["align"].toString() == "right" ? juce::Justification::centredRight
	                                        : juce::Justification::centred;
}

// Polylines (mm), `w` mm wide, square ends.
void drawLines(juce::Graphics &g, const juce::var &lines, float w, juce::Colour c)
{
	g.setColour(c);
	if (!lines.isArray())
		return;
	for (const auto &l : *lines.getArray()) {
		juce::Path p;
		for (int i = 0; i < l.size(); ++i) {
			const auto pt = pointOf(l[i]) * kPx;
			if (i == 0)
				p.startNewSubPath(pt);
			else
				p.lineTo(pt);
		}
		g.strokePath(p, juce::PathStrokeType(w * kPx, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
	}
}

// The computer keys that press panel buttons, as the key list names them.
struct ComputerKey {
	int code;
	Board::Switch sw;
	const char *shown;
};
const std::vector<ComputerKey> &computerKeys()
{
	static const std::vector<ComputerKey> keys = {{'p', Board::kPedalButton, "P"}, {'s', Board::kStore, "S"},
	                                              {'c', Board::kClear, "C"},       {'a', Board::kAB, "A"},
	                                              {'r', Board::kPresetReg, "R"},   {'t', Board::kFootTap, "T"},
	                                              {'b', Board::kFootBypass, "B"},  {'n', Board::kFootStep, "N"},
	                                              {'f', Board::kFootAB, "F"}};
	return keys;
}

// The seven segments of a 0.56" digit in its own box (0-1 across, 0-1 down), slanted 10 degrees.
juce::Path segmentPath(int s, juce::Rectangle<float> box)
{
	const float w = box.getWidth(), h = box.getHeight(), t = w * 0.16f, slant = std::tan(10 * kPi / 180) * h;
	auto pt = [&](float x, float y) { return juce::Point<float>(box.getX() + x * w + (1 - y) * slant * 0.5f, box.getY() + y * h); };
	const float tx = t / w, ty = t / h;
	juce::Path p;
	auto bar = [&](juce::Point<float> a, juce::Point<float> b, float thick) {
		const auto d = (b - a);
		const auto n = juce::Point<float>(-d.y, d.x) / d.getDistanceFromOrigin() * (thick / 2);
		const auto u = d / d.getDistanceFromOrigin() * (thick / 2);
		p.startNewSubPath(a);
		p.lineTo(a + u + n);
		p.lineTo(b - u + n);
		p.lineTo(b);
		p.lineTo(b - u - n);
		p.lineTo(a + u - n);
		p.closeSubPath();
	};
	const float gap = 0.02f;
	switch (s) {
	case 0: bar(pt(0.1f + gap, ty / 2), pt(0.9f - gap, ty / 2), t); break;           // a
	case 1: bar(pt(1 - tx / 2, 0.05f + gap), pt(1 - tx / 2, 0.5f - gap), t); break;   // b
	case 2: bar(pt(1 - tx / 2, 0.5f + gap), pt(1 - tx / 2, 0.95f - gap), t); break;   // c
	case 3: bar(pt(0.1f + gap, 1 - ty / 2), pt(0.9f - gap, 1 - ty / 2), t); break;    // d
	case 4: bar(pt(tx / 2, 0.5f + gap), pt(tx / 2, 0.95f - gap), t); break;           // e
	case 5: bar(pt(tx / 2, 0.05f + gap), pt(tx / 2, 0.5f - gap), t); break;           // f
	case 6: bar(pt(0.1f + gap, 0.5f), pt(0.9f - gap, 0.5f), t); break;                // g
	default: break;
	}
	return p;
}

} // namespace

HardwareView::HardwareView(VortexProcessor &p) : m_proc(p)
{
	const auto &v = panel();
	for (const auto &b : *v["buttons"].getArray()) {
		Button btn{switchNamed(b["switch"].toString()), b["name"].toString(), b["label"].toString(), boxOf(b["box"]),
		           lampNamed(b["lamp"].toString()), b["led"].isArray() ? pointOf(b["led"]) : juce::Point<float>()};
		m_buttons.push_back(btn);
	}
	for (const auto &k : *v["knobs"].getArray()) {
		Knob knob{k["name"].toString(), k["kind"].toString(), pointOf(k["c"]),
		          k.hasProperty("param") ? p.params().getParameter(k["param"].toString()) : nullptr, {}};
		if (k["legends"].isArray())
			for (const auto &l : *k["legends"].getArray())
				knob.legends.add(l.toString());
		m_knobs.push_back(knob);
	}
	for (const auto &j : *v["rear"]["jacks"].getArray()) {
		Jack jack{j["name"].toString(), num(j["x"]), num(j["y"]), num(j["d"], 10.0f), int(j["kind"]),
		          switchNamed(j["tip"].toString()), switchNamed(j["ring"].toString())};
		m_jacks.push_back(jack);
	}
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_held.reset(m_buttons.size(), [this](int i, bool down) { m_proc.setSwitch(m_buttons[size_t(i)].sw, down); });
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: click POWER for the adaptor, a footswitch jack for its press, PEDAL to plug a pedal in");
	setWantsKeyboardFocus(true);
	setOpaque(true);
	refresh(); // the first paint shows the unit as it is, so the first tick has nothing to redraw
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_held.releaseAll(true);
	if (m_mouseJack >= 0) {
		const auto &j = m_jacks[size_t(m_mouseJack)];
		if (j.tip != Board::kSwitchCount)
			m_proc.setSwitch(j.tip, false);
	}
}

int HardwareView::unmappedControls() const
{
	int n = 0;
	for (const auto &k : m_knobs)
		n += k.kind != "encoder" && k.param == nullptr;
	for (const auto &b : m_buttons)
		n += b.sw == Board::kSwitchCount;
	for (const auto &j : m_jacks)
		n += j.kind == 1 && (j.tip == Board::kSwitchCount || j.ring == Board::kSwitchCount);
	return n;
}

void HardwareView::timerCallback()
{
	if (refresh())
		repaint();
}

// What the panel shows that moves on its own, read again; true when any of it changed.
bool HardwareView::refresh()
{
	m_display = m_proc.display();
	// repaint only when something on the panel moved (GitHub #9: a panel at rest costs nothing);
	// a brightness takes a new value when it moves by more than the eye sees
	bool changed = false;
	const auto take = [&changed](float &shown, float now) {
		if (std::abs(now - shown) > 1.0f / 128) {
			shown = now;
			changed = true;
		}
	};
	// LEDs and segments as the eye takes them: a multiplexed segment lit half the time looks lit
	// (its peak current is twice), so a digit's share is doubled
	for (int d = 0; d < 2; ++d)
		for (int s = 0; s < 8; ++s)
			take(m_seg[d][s], juce::jlimit(0.0f, 1.0f, m_display.segments[d][s] * 2.0f));
	for (int i = 0; i < Board::kLampCount; ++i) {
		const bool multiplexed = i == Board::kLampA || i == Board::kLampB || i == Board::kLampValue;
		take(m_lamp[i], juce::jlimit(0.0f, 1.0f, m_display.lamps[i] * (multiplexed ? 2.0f : 1.0f)));
	}
	// what else can move without the mouse: knobs the host automates, the plugs, the bar's text
	m_seen.resize(m_knobs.size());
	for (size_t i = 0; i < m_knobs.size(); ++i) {
		const float a = knobAngle(m_knobs[i]);
		changed |= a != m_seen[i];
		m_seen[i] = a;
	}
	const bool powered = m_proc.powered(), pedal = m_proc.params().getRawParameterValue("pedalIn")->load() >= 0.5f;
	const auto text = status();
	changed |= powered != m_seenPowered || pedal != m_seenPedal || text != m_seenStatus;
	m_seenPowered = powered;
	m_seenPedal = pedal;
	m_seenStatus = text;
	return changed;
}

float HardwareView::knobAngle(const Knob &k) const
{
	// pots: 300 degrees from 7 o'clock; detent knobs: position 1 at the first legend's angle
	if (k.kind == "pot")
		return (-150.0f + 300.0f * (k.param != nullptr ? k.param->getValue() : 0.0f)) * kPi / 180;
	int detent = 0;
	if (k.kind == "encoder")
		detent = m_proc.valueDetent();
	else if (k.param != nullptr)
		detent = juce::roundToInt(k.param->convertFrom0to1(k.param->getValue())) - 1;
	const float start = num(panel()["detent_start_deg"], -168.75f);
	return (start + 22.5f * float(detent)) * kPi / 180;
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_rear)
		paintRear(g);
	else
		paintFront(g);
	drawBar(g);
	if (m_help) {
		lemus::panel::drawHelp(g, getLocalBounds().toFloat(), "VORTEX",
		                       {"Left / Right   REGISTER/PRESET down / up", "Down / Up      VALUE down / up",
		                        "[ / ]          PARAMETER down / up", "S C A P R      STORE, CLEAR, A/B, PEDAL/TAP, REGISTER/PRESET",
		                        "T F B N        the footswitches: TAP, A/B, BYPASS, STEP",
		                        "REAR: click POWER for the adaptor, a footswitch jack for its tip's press (right-click: its ring's), PEDAL to plug a pedal in",
		                        "Diagnostics: power on holding REGISTER/PRESET and A/B (right-click both to hold them, then REAR, POWER)"},
		                       barMono());
	}
	drawTip(g);
}

void HardwareView::paintFront(juce::Graphics &g)
{
	const auto &v = panel();
	// the rack ears (their own pieces, their slots), the face plate between them, its red stripe
	g.fillAll(colour("ear"));
	g.setColour(colour("face"));
	g.fillRect(toView(boxOf(v["face"])));
	g.setColour(colour("ear").darker(0.6f));
	for (const float x : {num(v["face"][0]), num(v["face"][0]) + num(v["face"][2])})
		g.fillRect(x * kPx - 0.5f, 0.0f, 1.0f, float(kPanelHeight));
	g.setColour(juce::Colours::black);
	for (const auto &h : *v["holes"].getArray()) {
		const auto r = toView(boxOf(h));
		g.fillRoundedRectangle(r, r.getHeight() / 2);
	}
	g.setColour(colour("red"));
	g.fillRect(toView(boxOf(v["stripe"])));
	const auto legend = colour("legend");
	drawLines(g, v["lines"], num(v["line_w"], 0.5f), legend);
	for (const auto &l : *v["legends"].getArray())
		drawLegendBox(g, l["text"].toString(), boxOf(l["box"]), legend);
	// brand marks: the user's artwork, or none
	for (const auto &m : *v["marks"].getArray()) {
		const auto it = m_logos.find(m["mark"].toString());
		if (it == m_logos.end())
			continue;
		if (it->second.picture != nullptr)
			it->second.picture->drawWithin(g, toView(boxOf(m["box"])));
		else {
			g.setColour(legend);
			g.fillPath(it->second.outline, juce::AffineTransform::scale(kPx));
		}
	}
	const float led = num(v["led_d"], 3.0f);
	drawLed(g, pointOf(v["leds"]["lvl"]), m_lamp[Board::kLampLevel], colour("led_green"), led);
	drawLed(g, pointOf(v["leds"]["ovl"]), m_lamp[Board::kLampOverload], colour("led_red"), led);
	for (size_t i = 0; i < m_knobs.size(); ++i)
		drawKnob(g, m_knobs[i], int(i) == m_hoverKnob || int(i) == m_dragKnob);
	for (size_t i = 0; i < m_buttons.size(); ++i)
		drawButton(g, m_buttons[i], m_held.down(int(i)), int(i) == m_hoverButton);
	drawDisplay(g);
}

void HardwareView::drawLed(juce::Graphics &g, juce::Point<float> mm, float lit, juce::Colour on, float d)
{
	const auto c = mm * kPx;
	const float r = d * kPx / 2;
	const auto off = on.withMultipliedBrightness(0.22f).withMultipliedSaturation(0.6f);
	g.setColour(off.interpolatedWith(on, lit));
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	if (lit > 0.05f) {
		g.setColour(on.withAlpha(0.35f * lit));
		g.fillEllipse(c.x - 2 * r, c.y - 2 * r, 4 * r, 4 * r);
	}
}

void HardwareView::drawKnob(juce::Graphics &g, const Knob &k, bool hover)
{
	const auto &shape = panel()["knob_shape"];
	const auto c = k.centre * kPx;
	const auto &ticks = panel()["knobs"][int(&k - m_knobs.data())]["ticks"];
	if (ticks.isObject()) {
		g.setColour(colour("legend"));
		const float r0 = num(ticks["r"][0]) * kPx, r1 = num(ticks["r"][1]) * kPx;
		for (const auto &deg : *ticks["deg"].getArray()) {
			const float a = float(double(deg)) * kPi / 180;
			const juce::Point<float> u(std::sin(a), -std::cos(a));
			g.drawLine({c + u * r0, c + u * r1}, num(ticks["w"], 0.5f) * kPx);
		}
	}
	const float r = num(shape["d"], 18.8f) * kPx / 2, rc = num(shape["cap"], 15.0f) * kPx / 2;
	g.setColour(colour("knob_skirt"));
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	g.setColour(colour("knob_edge"));
	g.drawEllipse(c.x - rc, c.y - rc, 2 * rc, 2 * rc, 0.3f * kPx);
	g.setColour(colour("knob").brighter(hover ? 0.15f : 0.0f));
	g.fillEllipse(c.x - rc, c.y - rc, 2 * rc, 2 * rc);
	const float a = knobAngle(k);
	const juce::Point<float> u(std::sin(a), -std::cos(a));
	g.setColour(colour("pointer"));
	g.drawLine({c + u * num(shape["pointer"][0], 1.2f) * kPx, c + u * num(shape["pointer"][1], 7.0f) * kPx},
	           num(shape["pointer_w"], 0.8f) * kPx);
}

void HardwareView::drawButton(juce::Graphics &g, const Button &b, bool down, bool hover)
{
	auto r = toView(b.box);
	if (down)
		r = r.translated(0, 0.3f * kPx);
	g.setColour(colour("button_edge"));
	g.fillRoundedRectangle(r, 0.6f * kPx);
	g.setColour(colour("button").brighter(hover ? 0.2f : 0.0f).darker(down ? 0.3f : 0.0f));
	g.fillRoundedRectangle(r.reduced(0.35f * kPx), 0.4f * kPx);
	if (b.lamp >= 0)
		drawLed(g, b.led, m_lamp[b.lamp], b.lamp == Board::kLampRegister ? colour("led_red") : colour("led_green"),
		        num(panel()["led_d"], 3.0f));
}

void HardwareView::drawDisplay(juce::Graphics &g)
{
	const auto &d = panel()["display"];
	g.setColour(colour("window"));
	g.fillRoundedRectangle(toView(boxOf(d["box"])), 0.8f * kPx);
	g.setColour(colour("filter"));
	g.fillRect(toView(boxOf(d["filter"])));
	const auto on = colour("led_red"), off = colour("seg_off");
	for (int digit = 0; digit < 2; ++digit) {
		const auto box = toView(boxOf(d["digits"][digit]));
		for (int s = 0; s < 7; ++s) {
			g.setColour(off.interpolatedWith(on, m_seg[digit][s]));
			g.fillPath(segmentPath(s, box));
		}
		// the LSD's point is the edit dot; the MSD's isn't fitted (its line lights VALUE)
		if (digit == 1) {
			const float r = box.getWidth() * 0.09f;
			g.setColour(off.interpolatedWith(on, m_seg[1][7]));
			g.fillEllipse(box.getRight() + r * 0.6f, box.getBottom() - 2 * r, 2 * r, 2 * r);
		}
	}
	const float led = num(d["led_d"], 2.2f);
	drawLed(g, pointOf(d["a"]), m_lamp[Board::kLampA], on, led);
	drawLed(g, pointOf(d["b"]), m_lamp[Board::kLampB], on, led);
	drawLed(g, pointOf(d["value"]), m_lamp[Board::kLampValue], on, led);
}

void HardwareView::paintRear(juce::Graphics &g)
{
	const auto &v = panel();
	const auto &r = v["rear"];
	// seen from behind: the ears' backs either side of the chassis
	g.fillAll(colour("ear"));
	g.setColour(juce::Colours::black);
	for (const auto &h : *v["holes"].getArray()) {
		const auto box = boxOf(h);
		const auto m = toView(box.withX(num(v["size"][0]) - box.getRight()));
		g.fillRoundedRectangle(m, m.getHeight() / 2);
	}
	g.setColour(colour("rear"));
	g.fillRect(toView(boxOf(r["chassis"])));
	const auto legend = colour("legend");
	drawLines(g, r["lines"], num(r["line_w"], 0.4f), legend);
	g.setColour(legend);
	for (const auto &b : *r["boxes"].getArray())
		g.drawRect(toView(boxOf(b)), num(r["line_w"], 0.4f) * kPx);
	g.setColour(colour("ear").darker(0.5f));
	for (const auto &b : *r["blanks"].getArray())
		g.fillRect(toView(boxOf(b)));
	for (const auto &l : *r["legends"].getArray())
		drawLegend(g, l["text"].toString(), pointOf(l["at"]), num(l["cap"], 2.0f), legend, justOf(l));
	for (const auto &m : *r["marks"].getArray()) {
		const auto it = m_logos.find(m["mark"].toString());
		if (it != m_logos.end() && it->second.picture != nullptr)
			it->second.picture->drawWithin(g, toView(boxOf(m["box"])));
	}
	for (size_t i = 0; i < m_jacks.size(); ++i) {
		const auto &j = m_jacks[i];
		const auto c = juce::Point<float>(j.x, j.y) * kPx;
		const float rad = j.d * kPx / 2;
		const bool hover = int(i) == m_hoverJack;
		bool lit = false;
		if (j.kind == 0)
			lit = m_proc.powered();
		else if (j.kind == 2)
			lit = m_proc.params().getRawParameterValue("pedalIn")->load() >= 0.5f;
		g.setColour(colour("jack").brighter(hover ? 0.3f : 0.0f));
		if (j.kind == 0) // the power socket's square body
			g.fillRect(juce::Rectangle<float>(2 * rad, 2 * rad).withCentre(c));
		else
			g.fillEllipse(c.x - rad, c.y - rad, 2 * rad, 2 * rad);
		const float hole = rad * (j.kind == 0 ? 0.6f : 0.5f);
		g.setColour(colour("jack_hole"));
		g.fillEllipse(c.x - hole, c.y - hole, 2 * hole, 2 * hole);
		if (lit) { // a plug in it: the adapter's, the pedal's
			const float plug = rad * (j.kind == 0 ? 0.85f : 0.7f);
			g.setColour(colour("plug"));
			g.fillEllipse(c.x - plug, c.y - plug, 2 * plug, 2 * plug);
			g.setColour(colour("jack"));
			g.drawEllipse(c.x - plug, c.y - plug, 2 * plug, 2 * plug, 0.3f * kPx);
		}
	}
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	lemus::panel::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono());
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
}

juce::String HardwareView::status() const
{
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) { return m_buttons[size_t(i)].name; }));
	if (!m_proc.romLoaded())
		return "No firmware ROM (vortex_u5_v1.1.bin): nothing runs";
	if (!m_proc.powered())
		return "Unplugged: REAR, click POWER to plug it in";
	if (!m_proc.booted())
		return "Starting";
	return m_proc.asleep() ? "Asleep (no input)" : "";
}

juce::String HardwareView::tipFor(juce::Point<float> at) const
{
	const auto mm = toMm(at);
	if (m_rear) {
		const int j = jackAt(mm);
		if (j < 0)
			return {};
		const auto &jack = m_jacks[size_t(j)];
		switch (jack.kind) {
		case 0: return m_proc.powered() ? "POWER: click to unplug the adaptor" : "POWER: click to plug the adaptor in";
		case 1: return jack.name + ": click the tip's footswitch, right-click the ring's";
		case 2: return "PEDAL: click to plug an expression pedal in or out";
		default: return jack.name;
		}
	}
	if (const int k = knobAt(mm); k >= 0) {
		const auto &knob = m_knobs[size_t(k)];
		if (knob.param != nullptr)
			return knob.name + ": " + knob.param->getCurrentValueAsText();
		return knob.name;
	}
	if (const int b = buttonAt(mm); b >= 0)
		return m_buttons[size_t(b)].name;
	return {};
}

void HardwareView::drawTip(juce::Graphics &g)
{
	if (m_hoverBar != -1 && m_hoverBar != m_barRear && m_hoverBar != lemus::panel::Bar::kHelp)
		return;
	if (m_hoverBar >= 0 || m_hoverBar == lemus::panel::Bar::kHelp) {
		const auto r = m_bar[m_hoverBar];
		lemus::panel::drawTooltip(g, m_bar.tip(m_hoverBar), {r.getCentreX(), r.getY() - 30}, getLocalBounds().toFloat(), barMono());
		return;
	}
	if (m_dragKnob >= 0 || m_hoverKnob >= 0 || m_hoverButton >= 0 || m_hoverJack >= 0)
		lemus::panel::drawTooltip(g, tipFor(m_mouse), m_mouse + juce::Point<float>(0, 18), getLocalBounds().toFloat(), barMono());
}

int HardwareView::knobAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_knobs.size(); ++i)
		if (mm.getDistanceFrom(m_knobs[i].centre) <= num(panel()["knob_shape"]["d"], 18.8f) / 2)
			return int(i);
	return -1;
}

int HardwareView::buttonAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_buttons.size(); ++i)
		if (m_buttons[i].box.expanded(0.8f).contains(mm))
			return int(i);
	return -1;
}

int HardwareView::jackAt(juce::Point<float> mm) const
{
	// the jacks that do something: the power, the footswitches, the pedal
	for (size_t i = 0; i < m_jacks.size(); ++i)
		if (m_jacks[i].kind <= 2 && mm.getDistanceFrom({m_jacks[i].x, m_jacks[i].y}) <= m_jacks[i].d / 2 + 1)
			return int(i);
	return -1;
}

void HardwareView::setHover(juce::Point<float> at)
{
	const auto hover = [this] { return std::make_tuple(m_hoverBar, m_hoverKnob, m_hoverButton, m_hoverJack); };
	const auto before = hover();
	m_hoverBar = at.y >= kPanelHeight ? m_bar.hit(at) : -1;
	const auto mm = toMm(at);
	const bool panelArea = at.y < kPanelHeight;
	m_hoverKnob = panelArea && !m_rear ? knobAt(mm) : -1;
	m_hoverButton = panelArea && !m_rear ? buttonAt(mm) : -1;
	m_hoverJack = panelArea && m_rear ? jackAt(mm) : -1;
	if (hover() != before) { // a move within one control changes nothing (GitHub #9)
		m_mouse = at; // its tooltip stays where the mouse came in
		repaint();
	}
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }
void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKnob = m_hoverButton = m_hoverBar = m_hoverJack = -1;
	repaint();
}

// A detent knob or VALUE turned by whole detents.
void HardwareView::turnKnob(int index, int detents)
{
	auto &k = m_knobs[size_t(index)];
	if (k.kind == "encoder") {
		m_proc.turnValue(detents);
		return;
	}
	if (k.param == nullptr)
		return;
	if (k.kind == "detent") {
		// endless: 16 wraps to 1
		const int now = juce::roundToInt(k.param->convertFrom0to1(k.param->getValue()));
		const int next = ((now - 1 + detents) % 16 + 16) % 16 + 1;
		k.param->beginChangeGesture();
		k.param->setValueNotifyingHost(k.param->convertTo0to1(float(next)));
		k.param->endChangeGesture();
	}
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	m_mouse = e.position;
	if (m_help) {
		m_help = false;
		repaint();
		return;
	}
	if (e.position.y >= kPanelHeight) {
		const int hit = m_bar.hit(e.position);
		if (hit == lemus::panel::Bar::kHelp)
			m_help = true;
		else if (hit == m_barRear)
			m_rear = !m_rear;
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (m_rear) {
		const int j = jackAt(mm);
		if (j < 0)
			return;
		const auto &jack = m_jacks[size_t(j)];
		if (jack.kind == 0)
			m_proc.setPowered(!m_proc.powered());
		else if (jack.kind == 2) {
			auto *p = m_proc.params().getParameter("pedalIn");
			p->beginChangeGesture();
			p->setValueNotifyingHost(p->getValue() >= 0.5f ? 0.0f : 1.0f);
			p->endChangeGesture();
		} else if (jack.kind == 1) {
			const auto sw = e.mods.isPopupMenu() ? jack.ring : jack.tip;
			if (sw != Board::kSwitchCount) {
				m_proc.setSwitch(sw, true);
				m_mouseJack = j;
				m_dragValue = float(int(sw));
			}
		}
		repaint();
		return;
	}
	if (const int k = knobAt(mm); k >= 0) {
		m_dragKnob = k;
		m_dragStart = e.position.y;
		m_dragAccum = 0;
		const auto &knob = m_knobs[size_t(k)];
		if (knob.kind == "pot" && knob.param != nullptr) {
			m_dragValue = knob.param->getValue();
			knob.param->beginChangeGesture();
		}
		return;
	}
	if (const int b = buttonAt(mm); b >= 0)
		m_mouseButton = m_held.mouseDown(b, e.mods) ? b : -1;
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	m_mouse = e.position;
	if (m_dragKnob < 0)
		return;
	auto &k = m_knobs[size_t(m_dragKnob)];
	const float dy = m_dragStart - e.position.y;
	const float fine = e.mods.isShiftDown() ? 0.1f : 1.0f;
	if (k.kind == "pot" && k.param != nullptr) {
		k.param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, m_dragValue + dy * fine / 200.0f));
	} else {
		// a detent every 12 px
		m_dragAccum += dy * fine;
		m_dragStart = e.position.y;
		const int detents = int(m_dragAccum / 12.0f);
		if (detents != 0) {
			m_dragAccum -= float(detents) * 12.0f;
			turnKnob(m_dragKnob, detents);
		}
	}
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_dragKnob >= 0) {
		const auto &k = m_knobs[size_t(m_dragKnob)];
		if (k.kind == "pot" && k.param != nullptr)
			k.param->endChangeGesture();
		m_dragKnob = -1;
	}
	if (m_mouseButton >= 0) {
		m_held.mouseUp(m_mouseButton);
		m_mouseButton = -1;
	}
	if (m_mouseJack >= 0) {
		m_proc.setSwitch(Board::Switch(int(m_dragValue)), false);
		m_mouseJack = -1;
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	const int k = knobAt(toMm(e.position));
	if (k < 0 || m_rear)
		return;
	auto &knob = m_knobs[size_t(k)];
	if (knob.kind == "pot" && knob.param != nullptr) {
		knob.param->beginChangeGesture();
		knob.param->setValueNotifyingHost(knob.param->getDefaultValue());
		knob.param->endChangeGesture();
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	const int k = knobAt(toMm(e.position));
	if (k < 0 || m_rear)
		return;
	auto &knob = m_knobs[size_t(k)];
	if (knob.kind == "pot" && knob.param != nullptr) {
		knob.param->beginChangeGesture();
		knob.param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, knob.param->getValue() + w.deltaY * 0.05f));
		knob.param->endChangeGesture();
		return;
	}
	m_wheelAccum += w.deltaY * 8.0f;
	const int detents = int(m_wheelAccum);
	if (detents != 0) {
		m_wheelAccum -= float(detents);
		turnKnob(k, detents);
	}
}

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
	auto knobNamed = [&](const char *name) {
		for (size_t i = 0; i < m_knobs.size(); ++i)
			if (m_knobs[i].name == name)
				return int(i);
		return -1;
	};
	const int code = k.getKeyCode();
	if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) {
		turnKnob(knobNamed("VALUE"), code == juce::KeyPress::upKey ? 1 : -1);
		return true;
	}
	if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) {
		turnKnob(knobNamed("REGISTER/PRESET"), code == juce::KeyPress::rightKey ? 1 : -1);
		return true;
	}
	const auto c = lemus::panel::usKey(k);
	if (c == '[' || c == ']') {
		turnKnob(knobNamed("PARAMETER"), c == ']' ? 1 : -1);
		return true;
	}
	for (const auto &ck : computerKeys())
		if (c == ck.code) {
			for (size_t i = 0; i < m_buttons.size(); ++i)
				if (m_buttons[i].sw == ck.sw) {
					m_held.keyDown(k.getKeyCode(), int(i));
					return true;
				}
			// a footswitch: not on the front panel
			m_proc.setSwitch(ck.sw, true);
			m_footKeys[k.getKeyCode()] = ck.sw;
			return true;
		}
	return false;
}

bool HardwareView::keyStateChanged(bool)
{
	bool any = m_held.keysChanged();
	for (auto it = m_footKeys.begin(); it != m_footKeys.end();) {
		if (juce::KeyPress::isKeyCurrentlyDown(it->first)) {
			++it;
			continue;
		}
		m_proc.setSwitch(it->second, false);
		it = m_footKeys.erase(it);
		any = true;
	}
	if (any)
		repaint();
	return any;
}

void HardwareView::focusLost(FocusChangeType)
{
	m_held.focusLost();
	for (const auto &f : m_footKeys)
		m_proc.setSwitch(f.second, false);
	m_footKeys.clear();
}

} // namespace vortex
