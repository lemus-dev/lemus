#include "HardwareView.h"
#include "Fonts.h"
#include "QV2Panel.h"

#include <cmath>
#include <cstring>
#include <tuple>
#include <utility>

namespace qv2 {

namespace {

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(QV2Panel::panel_json, QV2Panel::panel_jsonSize));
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

// Panel legends in Helvetica (cap height about 0.717 of the font's height), cap height in mm.
juce::Font legendFont(float capMm, bool bold)
{
	return juce::Font(juce::FontOptions("Helvetica Neue", capMm * kPx / 0.717f, bold ? juce::Font::bold : juce::Font::plain));
}

// Text with its cap height centred on `midY` (mm): left of, centred on or right of x; or squeezed to
// `width` when it's given.
void drawLegend(juce::Graphics &g, const juce::String &text, float x, float midY, float capMm, juce::Colour c, bool bold, juce::Justification just,
                float width = 0)
{
	const auto font = legendFont(capMm, bold);
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text, 0, 0);
	auto bounds = ga.getBoundingBox(0, -1, true);
	float sx = 1;
	if (width > 0 && bounds.getWidth() > 0)
		sx = width * kPx / bounds.getWidth();
	const float w = bounds.getWidth() * sx;
	float left = x * kPx;
	if (width <= 0) {
		if (just.testFlags(juce::Justification::horizontallyCentred))
			left -= w / 2;
		else if (just.testFlags(juce::Justification::right))
			left -= w;
	}
	const float baseline = midY * kPx + capMm * kPx / 2;
	g.setColour(c);
	ga.draw(g, juce::AffineTransform::translation(-bounds.getX(), 0).scaled(sx, 1).translated(left, baseline));
}

// The computer keys that press panel keys, as the key list and the tooltips name them.
struct ComputerKey {
	int code, key;
	const char *shown;
};
const std::vector<ComputerKey> &computerKeys()
{
	static const std::vector<ComputerKey> keys = {{juce::KeyPress::leftKey, Board::kKeyPageLeft, "Left"},
	                                              {juce::KeyPress::rightKey, Board::kKeyPageRight, "Right"},
	                                              {'[', Board::kKeyBlockLeft, "["},
	                                              {']', Board::kKeyBlockRight, "]"},
	                                              {'P', Board::kKeyProgram, "P"},
	                                              {'B', Board::kKeyBypass, "B"},
	                                              {'S', Board::kKeyStore, "S"},
	                                              {'C', Board::kKeyCompare, "C"}};
	return keys;
}

// The glass's seven-segment digits: CGRAM character 0, rows 1-7 are segments d, c, e, g, b, f, a;
// bit 0 the units, bit 1 the tens (docs/firmware.md).
bool segment(const uint8_t *cgram, int digit, char seg)
{
	static const char order[] = "dcegbfa";
	const int row = 1 + int(std::strchr(order, seg) - order);
	return (cgram[row] >> (digit == 0 ? 1 : 0)) & 1;
}

} // namespace

HardwareView::HardwareView(QV2Processor &p) : m_proc(p)
{
	const auto &v = panel();
	const float kw = num(v["key_size"][0], 15.8f), kh = num(v["key_size"][1], 12.7f);
	for (const auto &k : *v["keys"].getArray()) {
		const float w = num(k["w"], kw);
		const float y = num(v["rows"][juce::Identifier(k["row"].toString())]);
		KeyRef ref{int(k["key"]), k["name"].toString(), {num(k["x"]) - w / 2, y - kh / 2, w, kh}};
		if (k["led"].isArray()) {
			ref.ledLatch = int(k["led"][0]);
			ref.ledBit = int(k["led"][1]);
		}
		ref.group = k["group"].toString();
		ref.half = k["half"].toString();
		ref.stencil = k["stencil"].toString();
		ref.digit = k["digit"].toString();
		m_keys.push_back(ref);
	}
	for (const auto &k : *v["knobs"].getArray())
		m_knobs.push_back({k["name"].toString(), pointOf(k["c"]), num(k["d"], 10.0f), bool(k["outer"]), p.params().getParameter(k["param"].toString())});
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	for (const auto &j : *v["rear"]["jacks"].getArray()) {
		juce::StringArray label;
		for (const auto &l : *j["label"].getArray())
			label.add(l.toString());
		m_jacks.push_back({j["name"].toString(), j["kind"].toString(), num(j["x"]), num(j["d"], 14.9f),
		                   j.hasProperty("footswitch") ? int(j["footswitch"]) : -1, label});
	}
	m_held.reset(m_keys.size(), [this](int i, bool down) { m_proc.setKey(m_keys[size_t(i)].key, down); });
	if (!QV2Processor::standaloneApp()) // the app has no transport to follow: there the unit takes MIDI clock from the MIDI input
		m_barSync = m_bar.add(lemus::panel::Bar::kSync, "OFF: the QuadraVerb 2's own times. HOST: the DAW's tempo, for the TAP TEMPO delays");
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: click the BYPASS or ADVANCE jack to press its footswitch");
	m_lcdArea = toView(boxOf(v["lcd"]["glass"])).getSmallestIntegerContainer().expanded(1);
	{
		const auto m = v["meter"];
		juce::Rectangle<float> leds;
		for (const auto &row : *m["rows"].getArray())
			for (int ch = 0; ch < 2; ++ch)
				leds = leds.getUnion(juce::Rectangle<float>(num(m["led"][0]), num(m["led"][1])).withCentre({num(m["led_x"][ch]), num(row["y"])}));
		m_meterArea = toView(leds).getSmallestIntegerContainer().expanded(3); // the lit LEDs' glow
	}
	setWantsKeyboardFocus(true);
	setOpaque(true);
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	if (m_footswitch >= 0)
		m_proc.setFootswitch(m_footswitch, false);
}

void HardwareView::timerCallback()
{
	const auto old = m_display;
	m_display = m_proc.display();
	const bool rom = m_proc.romLoaded(), powered = m_proc.powered(), booted = m_proc.booted(), synced = m_proc.synced();
	std::vector<float> knobs;
	for (const auto &k : m_knobs)
		knobs.push_back(k.param != nullptr ? k.param->getValue() : 0.0f);
	const bool all = !m_ticked || rom != m_shownRom || powered != m_shownPowered || booted != m_shownBooted || synced != m_shownSynced;
	const auto oldKnobs = std::exchange(m_shownKnobs, knobs);
	m_ticked = true;
	m_shownRom = rom;
	m_shownPowered = powered;
	m_shownBooted = booted;
	m_shownSynced = synced;
	if (all) {
		repaint();
		return;
	}
	if (m_rear)
		return; // the front repaints whole when it is turned back
	if (old.on != m_display.on || std::memcmp(old.text, m_display.text, sizeof old.text) != 0 || std::memcmp(old.cgram, m_display.cgram, sizeof old.cgram) != 0)
		repaint(m_lcdArea);
	if (old.u25 != m_display.u25)
		repaint(m_meterArea);
	for (const auto &k : m_keys) {
		if (k.ledLatch < 0)
			continue;
		const uint8_t was = k.ledLatch == 0 ? old.u10 : old.u11, now = k.ledLatch == 0 ? m_display.u10 : m_display.u11;
		if (((was ^ now) >> k.ledBit) & 1)
			repaint(toView(juce::Rectangle<float>(1.3f, 1.3f).withCentre({k.box.getX() + 2.2f, k.box.getY() + 2.2f})).getSmallestIntegerContainer().expanded(4));
	}
	const int tip = m_dragKnob >= 0 ? m_dragKnob : m_hoverKnob;
	for (size_t i = 0; i < m_knobs.size(); ++i) {
		if (i >= oldKnobs.size() || oldKnobs[i] == knobs[i])
			continue;
		if (int(i) == tip) {
			repaint(); // its tooltip shows the setting
			return;
		}
		const auto &k = m_knobs[i];
		repaint(toView(juce::Rectangle<float>(k.d, k.d).withCentre(k.centre)).getSmallestIntegerContainer().expanded(2));
	}
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_rear)
		paintRear(g);
	else
		paintFront(g);
	drawBar(g);
	if (m_help)
		lemus::panel::drawHelp(g, getLocalBounds().toFloat(), "QUADRAVERB 2",
		                       {"Left / Right   PAGE left / right", "[ / ]          BLOCK left / right", "Up / Down      VALUE/ENTER: turn",
		                        "Return         VALUE/ENTER: push", "P  B  S  C     PROGRAM, BYPASS, STORE, COMPARE",
		                        "VALUE/ENTER: drag or the mouse wheel to turn it, click to push it",
		                        "Knobs: drag up and down, Shift for fine, double-click for the start position, or the mouse wheel;",
		                        "  INPUT LEVEL: the outer ring is LEFT, the centre RIGHT",
		                        "REAR: click BYPASS or ADVANCE for a footswitch press"},
		                       barMono());
	else
		drawTip(g);
}

void HardwareView::paintFront(juce::Graphics &g)
{
	const auto &v = panel();
	const auto face = colour("face"), legend = colour("legend"), stencil = colour("stencil");
	g.fillAll(face);
	// the ears: separate brackets, a shade darker, with their slots
	for (const auto &e : *v["ears"].getArray()) {
		g.setColour(colour("ear"));
		g.fillRect(juce::Rectangle<float>(num(e[0]) * kPx, 0, (num(e[1]) - num(e[0])) * kPx, float(kPanelHeight)));
	}
	const auto slots = v["slots"];
	for (const auto &c : *slots["centres"].getArray()) {
		const auto r = juce::Rectangle<float>(num(slots["w"]), num(slots["h"])).withCentre(pointOf(c));
		g.setColour(juce::Colour(0xff050506));
		g.fillRoundedRectangle(toView(r), r.getHeight() * kPx / 2);
		g.setColour(juce::Colours::white.withAlpha(0.07f));
		g.drawRoundedRectangle(toView(r), r.getHeight() * kPx / 2, 1.0f);
	}
	// the plate's curve: lighter along its top edge
	g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.06f), 0, 0, juce::Colours::transparentBlack, 0, float(kPanelHeight) * 0.5f, false));
	g.fillRect(juce::Rectangle<float>(15.8f * kPx, 0, (466.8f - 15.8f) * kPx, float(kPanelHeight)));

	// brand marks: the user's artwork, or none
	for (const auto &l : *v["logos"].getArray()) {
		const auto it = m_logos.find(l["mark"].toString());
		if (it == m_logos.end())
			continue;
		const auto box = toView(boxOf(l["box"]));
		if (it->second.picture != nullptr)
			it->second.picture->drawWithin(g, box);
		else {
			g.setColour(l["place"].toString() == "maker" ? legend : colour("blue"));
			g.fillPath(it->second.outline, juce::AffineTransform::scale(kPx));
		}
	}
	for (const auto &t : *v["texts"].getArray()) {
		const auto b = boxOf(t["box"]);
		drawLegend(g, t["text"].toString(), b.getX(), b.getCentreY(), b.getHeight(), colour(t["colour"].toString()), bool(t["bold"]),
		           juce::Justification::left, b.getWidth());
	}
	for (const auto &t : *v["knob_labels"].getArray()) {
		const auto c = pointOf(t["c"]);
		drawLegend(g, t["text"].toString(), c.x, c.y, num(t["cap"], 1.7f), legend, true, juce::Justification::horizontallyCentred);
	}
	// the bracket over the block keys
	{
		const auto b = v["block_bracket"];
		const float x0 = num(b["from"]), x1 = num(b["to"]), y = num(b["y"]);
		const float tw = 9.0f, mid = (x0 + x1) / 2, w = 0.25f * kPx;
		g.setColour(legend);
		g.drawLine(x0 * kPx, (y + 1.2f) * kPx, x0 * kPx, y * kPx, w);
		g.drawLine(x1 * kPx, (y + 1.2f) * kPx, x1 * kPx, y * kPx, w);
		g.drawLine(x0 * kPx, y * kPx, (mid - tw / 2) * kPx, y * kPx, w);
		g.drawLine((mid + tw / 2) * kPx, y * kPx, x1 * kPx, y * kPx, w);
		drawLegend(g, b["text"].toString(), mid, y, 1.5f, legend, true, juce::Justification::horizontallyCentred);
	}

	// the LCD's bezel, the meter in it, the glass
	g.setColour(colour("bezel"));
	g.fillRoundedRectangle(toView(boxOf(v["bezel"])), 1.0f * kPx);
	drawMeter(g);
	drawLcd(g);

	for (int i = 0; i < int(m_knobs.size()); ++i)
		drawKnob(g, m_knobs[size_t(i)], i == m_hoverKnob || (m_knobs[size_t(i)].outer && m_hoverKnob == i));
	drawWheel(g);

	for (size_t i = 0; i < m_keys.size(); ++i)
		drawKey(g, m_keys[i], m_held.down(int(i)), int(i) == m_hoverKey);
	// the double keys' shared legends: < BLOCK >, < PAGE >
	for (size_t i = 0; i < m_keys.size(); ++i) {
		const auto &k = m_keys[i];
		if (k.half != "left")
			continue;
		const auto r = k.box.getUnion(m_keys[i + 1].box);
		const float y = r.getCentreY() - 0.8f;
		drawLegend(g, k.group, r.getCentreX(), y, num(v["key_cap"], 1.7f), colour("key_text"), true, juce::Justification::horizontallyCentred);
		for (const float side : {-1.0f, 1.0f}) {
			const float cx = r.getCentreX() + side * r.getWidth() * 0.33f, h = 1.6f, w = 2.0f;
			juce::Path p;
			p.addTriangle((cx - side * w / 2) * kPx, (y - h / 2) * kPx, (cx - side * w / 2) * kPx, (y + h / 2) * kPx, (cx + side * w / 2) * kPx, y * kPx);
			g.setColour(colour("key_text"));
			g.fillPath(p);
		}
	}
	(void)stencil;

	// POWER: a round black button
	{
		const auto pw = v["power"];
		const auto c = pointOf(pw["c"]) * kPx;
		const float r = num(pw["d"], 8.7f) / 2 * kPx;
		g.setColour(juce::Colour(0xff0a0a0b));
		g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(c));
		g.setColour(juce::Colours::white.withAlpha(m_hoverPower ? 0.25f : 0.14f));
		g.drawEllipse(juce::Rectangle<float>(2 * r - 1, 2 * r - 1).withCentre(c), 1.0f);
	}
}

// The rear as panel.json's "rear" measures it: the chassis' back between the front's ears, its jacks,
// legends and marks (the user's artwork, as on the front).
void HardwareView::paintRear(juce::Graphics &g)
{
	const auto &rear = panel()["rear"];
	const auto legend = colour("legend");
	g.fillAll(colour("face").darker(0.45f));
	g.setColour(juce::Colour(0xff151517));
	g.fillRect(toView(boxOf(rear["face"])));
	for (const auto &c : *rear["screws"].getArray()) {
		const auto r = toView(juce::Rectangle<float>(num(rear["screw_d"]), num(rear["screw_d"])).withCentre(pointOf(c)));
		g.setColour(juce::Colour(0xff2c2c30));
		g.fillEllipse(r);
		g.setColour(juce::Colour(0xff0e0e10));
		const auto m = r.getCentre();
		const float a = r.getWidth() * 0.32f;
		g.drawLine(m.x - a, m.y, m.x + a, m.y, 1.4f);
		g.drawLine(m.x, m.y - a, m.x, m.y + a, 1.4f);
	}
	for (const auto &c : *rear["slots"].getArray()) {
		g.setColour(juce::Colour(0xff050506));
		g.fillRoundedRectangle(toView(juce::Rectangle<float>(1.6f, 5.0f).withCentre(pointOf(c))), 1.5f);
	}
	const float jy = num(rear["jack_y"]), cap = num(rear["label_cap"], 1.8f);
	const float ly0 = num(rear["label_y"][0]), ly1 = num(rear["label_y"][1]);
	for (int i = 0; i < int(m_jacks.size()); ++i) {
		const auto &j = m_jacks[size_t(i)];
		const bool foot = j.footswitch >= 0, hover = i == m_hoverJack && foot;
		const auto r = toView(juce::Rectangle<float>(j.d, j.d).withCentre({j.x, jy}));
		if (j.kind == "din") {
			// a DIN socket: the black shell, the pins
			g.setColour(juce::Colour(0xff2a2a2d));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff0a0a0b));
			g.fillEllipse(r.reduced(r.getWidth() * 0.12f));
			g.setColour(juce::Colour(0xff8a8a8e));
			for (int pin = 0; pin < 5; ++pin) {
				const float a = juce::MathConstants<float>::pi * (1.0f + 0.25f * float(pin));
				const auto c = r.getCentre() + juce::Point<float>(std::cos(a), std::sin(a)) * (r.getWidth() * 0.25f);
				g.fillEllipse(juce::Rectangle<float>(2.4f, 2.4f).withCentre(c));
			}
		} else if (j.kind == "bnc") {
			// the 48 kHz clock's BNC: a nickel ring, the insulator, the pin
			g.setColour(juce::Colour(0xffb8b8bc));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff6e6e72));
			g.drawEllipse(r.reduced(r.getWidth() * 0.1f), 1.0f);
			g.setColour(juce::Colour(0xffd9d4c2));
			g.fillEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.5f, r.getHeight() * 0.5f));
			g.setColour(juce::Colour(0xff9a9a9e));
			g.fillEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.14f, r.getHeight() * 0.14f));
		} else if (j.kind == "optical") {
			// an optical port: the black square, the shuttered socket
			g.setColour(juce::Colour(0xff2a2a2d));
			g.fillRect(r);
			g.setColour(juce::Colour(0xff050506));
			g.fillRect(r.reduced(r.getWidth() * 0.22f));
		} else {
			// a 1/4" jack: its black nut, the socket
			g.setColour(juce::Colour(0xff2a2a2d));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff4a4a4e));
			g.drawEllipse(r.reduced(r.getWidth() * 0.18f), 1.2f);
			g.setColour(juce::Colour(0xff050506));
			g.fillEllipse(r.withSizeKeepingCentre(r.getWidth() * 0.42f, r.getHeight() * 0.42f));
		}
		if (foot && (hover || m_footswitch == j.footswitch)) {
			g.setColour(lemus::panel::col::accent.withAlpha(m_footswitch == j.footswitch ? 0.9f : 0.5f));
			g.drawEllipse(r.expanded(3), 2.0f);
		}
		for (int k = 0; k < j.label.size(); ++k)
			drawLegend(g, j.label[k], j.x, k == 0 ? ly0 : ly1, cap, legend, true, juce::Justification::horizontallyCentred);
	}
	// the brackets under the pairs: a line, the name in its middle
	for (const auto &b : *rear["brackets"].getArray()) {
		const float x0 = num(b["from"]) - 3, x1 = num(b["to"]) + 3, y = ly1;
		const auto text = b["text"].toString();
		juce::GlyphArrangement ga;
		ga.addLineOfText(legendFont(cap, true), text, 0, 0);
		const float tw = ga.getBoundingBox(0, -1, true).getWidth() / kPx + 1.6f, mid = (x0 + x1) / 2;
		g.setColour(legend);
		const float w = 0.25f * kPx;
		g.drawLine(x0 * kPx, (y - 1.4f) * kPx, x0 * kPx, y * kPx, w);
		g.drawLine(x1 * kPx, (y - 1.4f) * kPx, x1 * kPx, y * kPx, w);
		g.drawLine(x0 * kPx, y * kPx, (mid - tw / 2) * kPx, y * kPx, w);
		g.drawLine((mid + tw / 2) * kPx, y * kPx, x1 * kPx, y * kPx, w);
		drawLegend(g, text, mid, y, cap, legend, true, juce::Justification::horizontallyCentred);
	}
	for (const auto &l : *rear["logos"].getArray())
		if (const auto it = m_logos.find(l["mark"].toString()); it != m_logos.end() && it->second.picture != nullptr)
			it->second.picture->drawWithin(g, toView(boxOf(l["box"])));
}

void HardwareView::drawMeter(juce::Graphics &g)
{
	// U25 (active low), as the firmware drives it: bits 7-4 the left column, 3-0 the right, each from
	// -32 dB to CLIP (a left-only ramp lights bit 7 at -30 dBFS, 6 at -12, 5 at -3, 4 at 0; the
	// right's 3-0 the same)
	const auto m = panel()["meter"];
	const auto legend = colour("legend");
	const float cap = num(m["cap"], 1.2f);
	const auto &rows = *m["rows"].getArray();
	const bool on = m_proc.powered() && m_proc.booted();
	for (int i = 0; i < rows.size(); ++i) {
		const auto &row = rows[i];
		const float y = num(row["y"]);
		drawLegend(g, row["label"].toString(), num(m["label_x"]), y, cap, legend.withAlpha(0.8f), false, juce::Justification::horizontallyCentred);
		for (int ch = 0; ch < 2; ++ch) {
			const int bit = (ch == 0 ? 4 : 0) + i; // rows from the top: CLIP, -3, -12, -32
			const bool lit = on && !((m_display.u25 >> bit) & 1);
			const auto c = colour(row["colour"].toString());
			const auto r = toView(juce::Rectangle<float>(num(m["led"][0]), num(m["led"][1])).withCentre({num(m["led_x"][ch]), y}));
			g.setColour(lit ? c : c.withMultipliedBrightness(0.18f).withMultipliedSaturation(0.5f));
			g.fillRect(r);
			if (lit) {
				g.setColour(c.withAlpha(0.25f));
				g.fillRect(r.expanded(2.0f));
			}
		}
	}
	drawLegend(g, m["footer"]["text"].toString(), num(m["label_x"]), num(m["footer"]["y"]), cap, legend.withAlpha(0.8f), false,
	           juce::Justification::horizontallyCentred);
}

void HardwareView::drawLcd(juce::Graphics &g)
{
	const auto l = panel()["lcd"];
	const auto glass = boxOf(l["glass"]);
	const bool on = m_proc.powered() && m_proc.booted() && m_display.on;
	const auto lit = colour("lcd_lit"), ink = colour("lcd_ink");
	g.setColour(on ? lit : colour("lcd_off"));
	g.fillRoundedRectangle(toView(glass), 0.6f * kPx);
	if (!on)
		return;
	const auto faint = lit.interpolatedWith(ink, 0.06f);
	auto at = [&](float x, float y) { return juce::Point<float>(glass.getX() + x, glass.getY() + y); };

	// The 32 characters: codes 0-15 the firmware's own (CGRAM), the rest the character ROM, drawn into
	// an image at the screen's resolution and put down 1:1, centred on the text line with its corner on
	// a whole screen pixel (common_gotchas.md, "Blurred LCD dots", "Uneven LCD dots"), as machines/r100
	// draws its LCD. From 2 pixels a dot, where whole ones keep a character's width within a pixel,
	// every dot is the same whole number of pixels and every character the same whole number of pixels
	// from the next (3 x 3 at 2x), with a pixel between dots from 4. Otherwise (1.6 x 1.4 on a 1x
	// screen, 2.3 x 2.1 at 1.5x) each dot fills its cell by area from each character's corner on a
	// whole pixel: rounded on its own, a dot came out one pixel here and two there, and the same letter
	// differed with its place.
	const auto t = l["text"];
	const float pitch = num(t["pitch"], 3.6f), cw = num(t["w"], 3.0f), ch = num(t["h"], 4.4f);
	const int chars = juce::jmin(int(t["chars"]), kLcdColumns);
	const auto &font = m_proc.lcdFont();
	const float scr = g.getInternalContext().getPhysicalPixelScaleFactor();
	const float spm = kPx * scr;                            // screen pixels a millimetre
	const float fx = cw / 5.0f * spm, fy = ch / 8.0f * spm; // screen pixels a dot
	const auto textLine = juce::Rectangle<float>(pitch * float(chars - 1) + cw, ch).withPosition(at(num(t["x"]), num(t["y"])));
	// the line has 0.3 mm to spare above and below it before the glass's icons, and stays inside the glass
	const float margin = 0.3f, room = 2 * juce::jmin(textLine.getCentreX() - glass.getX(), glass.getRight() - textLine.getCentreX());
	int px = juce::jmax(1, juce::roundToInt(fx));
	const int py = juce::jmax(1, juce::roundToInt(fy));
	const auto advance = [&](int dot) { return juce::jmax(juce::roundToInt(pitch * spm), 5 * dot + 1); };
	while (px > 1 && float((chars - 1) * advance(px) + 5 * px) > room * spm)
		--px;
	const bool area = juce::jmin(fx, fy) < 2.0f || std::abs(5.0f * (fx - std::round(fx))) > 1.0f || float(8 * py) > (ch + 2 * margin) * spm;
	const int adv = advance(px);
	const int dotGap = juce::jmin(px, py) >= 4 ? 1 : 0; // at 3 it would take over half a dot's area: pale text
	const int w = area ? int(std::ceil(pitch * float(chars - 1) * spm + 5.0f * fx)) : (chars - 1) * adv + 5 * px;
	const int h = area ? int(std::ceil(8.0f * fy)) : 8 * py;
	const int pad = 2; // a clear margin: the image's own edges are softened where it lands
	juce::Image img(juce::Image::ARGB, w + 2 * pad, h + 2 * pad, true);
	juce::RectangleList<float> dots, blanks;
	for (int i = 0; i < chars; ++i) {
		const int ox = pad + (area ? juce::roundToInt(pitch * float(i) * spm) : i * adv), oy = pad;
		const uint8_t c = m_display.text[i];
		const uint8_t *rows = c < 0x10 ? m_display.cgram + (c & 7) * 8 : font.size() == 4096 ? font.data() + c * 16 : nullptr;
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 5; ++x) {
				const bool dot = rows != nullptr && ((rows[y] >> (4 - x)) & 1);
				(dot ? dots : blanks)
				    .addWithoutMerging(area ? juce::Rectangle<float>(float(ox) + fx * float(x), float(oy) + fy * float(y), fx, fy)
				                            : juce::Rectangle<int>(ox + x * px, oy + y * py, px - dotGap, py - dotGap).toFloat());
			}
	}
	{
		// by area too a lit dot is the ink and an unlit one the faint shade: the measured characters
		// (w, h) are 5 x 8 dots with no gap of their own, so a dot covers its whole cell
		juce::Graphics ig(img);
		ig.setColour(faint);
		ig.fillRectList(blanks);
		ig.setColour(ink);
		ig.fillRectList(dots);
	}
	{
		const auto mid = toView(textLine).getCentre() * scr;
		const float x0 = std::round(mid.x - float(w) / 2) - float(pad), y0 = std::round(mid.y - float(h) / 2) - float(pad);
		const juce::Graphics::ScopedSaveState state(g);
		g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
		g.drawImageTransformed(img, juce::AffineTransform::translation(x0, y0).scaled(1.0f / scr));
	}

	// Line 2 is the custom glass: the firmware writes CGRAM characters 0-7 at fixed places, so its
	// 320 bits (as one 40 x 8 bitmap: the characters side by side, column c = char * 5 + dot, row r
	// = the character's byte) light the icons. The bits' meanings were found by driving the
	// firmware (docs/firmware.md, "The glass"); the places from Line 47's video of a real unit,
	// fitted to this LCD's measured text line and digits (+-1 mm).
	const auto bit = [&](int c, int r) { return c >= 0 && c < 40 && r >= 0 && r < 8 && ((m_display.cgram[(c / 5) * 8 + r] >> (4 - c % 5)) & 1) != 0; };
	const float small = 1.1f;
	const auto inkIf = [&](bool b) { return b ? ink : faint; };
	auto legendAt = [&](const juce::String &txt, float x, float y, float cap, bool b, juce::Justification j) {
		const auto p = at(x, y);
		drawLegend(g, txt, p.x, p.y, cap, inkIf(b), true, j);
	};
	// the flags, the page numbers (lit for the pages there are, the current one underlined), the
	// program's status
	for (const auto &f : *l["flags"].getArray()) {
		const auto p = at(num(f["x"]), num(f["y"]));
		const bool midi = f["label"].toString() == "MIDI";
		drawLegend(g, f["label"].toString(), p.x, p.y + 0.6f, small, ink, true, juce::Justification::left);
		g.setColour(inkIf(midi && bit(0, 6)));
		g.fillRect(toView({p.x + 0.4f, p.y + 1.6f, 4.0f, 0.9f}));
	}
	const auto pg = l["page"];
	legendAt("PAGE", num(pg["x"]), num(pg["label_y"]), small, true, juce::Justification::left);
	static const int digitBits[9][2] = {{1, 7}, {1, 5}, {1, 3}, {1, 1}, {0, 1}, {2, 6}, {2, 4}, {2, 2}, {2, 0}};
	static const int lineBits[9][2] = {{1, 6}, {1, 4}, {1, 2}, {0, 2}, {0, 0}, {2, 5}, {2, 3}, {2, 1}, {-1, -1}};
	for (int n = 0; n < 9; ++n) {
		const float x = num(pg["x"]) + (n < 5 ? 0.0f : 2.6f), y = num(pg["digits_y"]) + num(pg["pitch"], 2.4f) * float(n % 5);
		legendAt(juce::String(n + 1), x, y, small, bit(digitBits[n][0], digitBits[n][1]), juce::Justification::left);
		g.setColour(inkIf(bit(lineBits[n][0], lineBits[n][1])));
		g.fillRect(toView({at(x, 0).x, at(0, y + 0.9f).y, 0.9f, 0.18f}));
	}
	const auto pr = l["program"];
	legendAt("PROGRAM", num(pr["label"][0]), num(pr["label"][1]), small, bit(2, 7), juce::Justification::left);
	legendAt("PRESET", num(pr["preset"][0]), num(pr["preset"][1]), small, bit(3, 0), juce::Justification::left);
	legendAt("EDITED", num(pr["preset"][0]) + 6.4f, num(pr["preset"][1]), small, bit(4, 0), juce::Justification::left);

	// the program number: two seven-segment digits
	const auto d = pr["digits"];
	const float dw = num(d[2]), dh = num(d[3]), stroke = num(d[4], 1.2f);
	for (int digit = 0; digit < 2; ++digit) {
		const auto o = at(num(d[0]) + (dw + 1.2f) * float(digit), num(d[1]));
		struct Seg {
			char name;
			float x0, y0, x1, y1;
		};
		const Seg segs[] = {{'a', 0, 0, 1, 0}, {'b', 1, 0, 1, 0.5f}, {'c', 1, 0.5f, 1, 1}, {'d', 0, 1, 1, 1},
		                    {'e', 0, 0.5f, 0, 1}, {'f', 0, 0, 0, 0.5f}, {'g', 0, 0.5f, 1, 0.5f}};
		for (const auto &s : segs) {
			const bool onSeg = segment(m_display.cgram, digit, s.name);
			g.setColour(onSeg ? ink : faint);
			const auto a = juce::Point<float>(o.x + s.x0 * dw, o.y + s.y0 * dh) * kPx, b = juce::Point<float>(o.x + s.x1 * dw, o.y + s.y1 * dh) * kPx;
			g.drawLine(a.x, a.y, b.x, b.y, stroke * kPx * 0.8f);
		}
	}

	// the blocks: eight cells of 4 x 8 bits, block k from column 4k + 3 (pointer, bracket, the
	// function, the channels, the input's arrow)
	const auto ic = l["icons"];
	const float bx = num(ic["block_x"]), bp = num(ic["block_pitch"]), bwid = num(ic["bracket"][0]), btop = num(ic["bracket"][1]), bbot = num(ic["bracket"][2]);
	const float lw = 0.25f * kPx;
	for (int k = 0; k < 8; ++k) {
		const int c0 = 4 * (k + 1) + 3;
		const float x0 = bx + bp * float(k), x1 = x0 + bwid, xm = (x0 + x1) / 2;
		const bool present = bit(c0, 2) || bit(c0, 4) || bit(c0 + 1, 1) || bit(c0 + 2, 5);
		// the bracket: corners, the sides with their gaps, the block's number between the bottom corners
		g.setColour(inkIf(present));
		const float arm = 1.3f, gap = (bbot - btop) * 0.18f, ym = (btop + bbot) / 2;
		auto line = [&](float ax, float ay, float bx2, float by) { const auto a = at(ax, ay) * kPx, b = at(bx2, by) * kPx; g.drawLine(a.x, a.y, b.x, b.y, lw * 1.6f); };
		line(x0, btop, x0 + arm, btop); line(x1 - arm, btop, x1, btop); line(x0, bbot, x0 + arm, bbot); line(x1 - arm, bbot, x1, bbot);
		line(x0, btop, x0, ym - gap); line(x0, ym + gap, x0, bbot); line(x1, btop, x1, ym - gap * 2.2f); line(x1, ym + gap * 2.2f, x1, bbot);
		legendAt(juce::String(k + 1), xm, bbot, 0.9f, present, juce::Justification::horizontallyCentred);
		// the pointer above it
		{
			juce::Path tri;
			const auto a = at(xm - 1.2f, btop - 1.1f) * kPx, b = at(xm + 1.2f, btop - 1.1f) * kPx, c = at(xm, btop - 0.5f) * kPx;
			tri.addTriangle(a, b, c);
			g.setColour(inkIf(bit(c0, 5)));
			g.fillPath(tri);
		}
		// the function: EQ, PCH, DLY, RVB from the top
		static const char *const fn[4] = {"EQ", "PCH", "DLY", "RVB"};
		for (int f = 0; f < 4; ++f)
			legendAt(fn[f], xm - 0.4f, btop + 1.05f + (bbot - btop - 2.1f) * float(f) / 3.0f, 1.0f, bit(c0 + 1, 5 - f), juce::Justification::horizontallyCentred);
		// the channels: L, M, R
		static const char *const chn[3] = {"L", "M", "R"};
		for (int n = 0; n < 3; ++n)
			legendAt(chn[n], x1 - 0.1f, ym - 1.4f + 1.4f * float(n), 0.9f, bit(c0 + 2, 4 - n), juce::Justification::left);
		// the input's arrow
		g.setColour(inkIf(bit(c0, 3)));
		line(x0 - 1.6f, ym + 0.3f, x0 - 0.4f, ym + 0.3f);
		{
			juce::Path head;
			head.addTriangle(at(x0 - 0.2f, ym + 0.3f) * kPx, at(x0 - 0.7f, ym - 0.05f) * kPx, at(x0 - 0.7f, ym + 0.65f) * kPx);
			g.fillPath(head);
		}
	}
	// the routes: the buses over and under the blocks (fixed dashes, and the segments a route lights),
	// each block's outputs up to the top bus (L, M) and down to the bottom one (R), the drops from the
	// buses into the next block's input, the direct lines from one block to the next; IN's column (6)
	// and OUT's (39) the same at the ends
	const float yTop = num(ic["bus"][0]), yBot = num(ic["bus"][1]);
	const float ym = (btop + bbot) / 2;
	auto seg = [&](bool b, float ax, float ay, float bx2, float by) {
		g.setColour(inkIf(b));
		const auto a = at(ax, ay) * kPx, e = at(bx2, by) * kPx;
		g.drawLine(a.x, a.y, e.x, e.y, lw * 1.4f);
	};
	const float inX = num(ic["in_x"]), outX = num(ic["out_x"]);
	for (int k = -1; k < 8; ++k) {
		// the cell from this block's bracket (or IN's box) to the next block's (or OUT's)
		const int c0 = 4 * (k + 1) + 3;
		const float x0 = k < 0 ? inX : bx + bp * float(k), x1 = k < 0 ? inX + 1.9f : x0 + bwid;
		const float nx = k == 7 ? outX : bx + bp * float(k + 1);
		if (k >= 0) {
			// the buses over the block: the long pieces always lit (o1 r7, o0 r0), the joins a route lights
			seg(bit(c0 + 1, 7), x0 - 0.2f, yTop, x1 + 0.5f, yTop);
			seg(bit(c0, 0), x0 - 0.2f, yBot, x1 + 0.5f, yBot);
			seg(bit(c0, 6) || bit(c0 + 1, 6), x0 - 0.6f, yTop, x0 - 0.2f, yTop);
			seg(bit(c0, 1) || bit(c0 + 1, 0), x0 - 0.6f, yBot, x0 - 0.2f, yBot);
			seg(bit(c0 + 2, 7), x1 + 0.5f, yTop, x1 + 0.9f, yTop);
			seg(bit(c0 + 2, 0), x1 + 0.5f, yBot, x1 + 0.9f, yBot);
			// the outputs: up to the top bus, down to the bottom one
			seg(bit(c0 + 2, 6), x1 + 0.9f, ym - 1.4f, x1 + 0.9f, yTop);
			seg(bit(c0 + 2, 1), x1 + 0.9f, ym + 1.4f, x1 + 0.9f, yBot);
		}
		const int cg = k < 0 ? 6 : c0 + 3; // the gap's column
		const float xd = nx - 2.3f;        // where the buses come down (up) to the next input
		// the buses over the gap, the dashes there, the drops and rises into the next block
		seg(bit(cg, 7), x1 + 0.9f, yTop, nx - 0.6f, yTop);   // the long pieces over the gap
		seg(bit(cg, 0), x1 + 0.9f, yBot, nx - 0.6f, yBot);
		if (k < 0) {
			seg(bit(cg, 5), x1 + 0.2f, yTop, x1 + 0.9f, yTop);
			seg(bit(cg, 2), x1 + 0.2f, yBot, x1 + 0.9f, yBot);
		}
		if (k < 0) {
			seg(bit(6, 6), x1 + 0.7f, ym - 0.9f, x1 + 0.7f, yTop); // IN L up to the top bus
			seg(bit(6, 1), x1 + 0.7f, ym + 1.0f, x1 + 0.7f, yBot); // IN R down to the bottom bus
		} else {
			seg(bit(cg, 5), xd, yTop, xd, ym + 0.3f);
			seg(bit(cg, 2), xd, yBot, xd, ym + 0.3f);
		}
		// the direct lines: from L (or M) and R to the next input
		seg(bit(cg, 4), x1 + 0.3f, ym - 0.9f, xd, ym + 0.3f);
		seg(bit(cg, 3), x1 + 0.3f, ym + 1.0f, xd, ym + 0.3f);
		seg(bit(cg, 3) || bit(cg, 4) || (k >= 0 && (bit(cg, 5) || bit(cg, 2))), xd, ym + 0.3f, nx - 1.6f, ym + 0.3f);
	}
	// OUT's arrows: down from the top bus into L, up from the bottom one into R
	seg(bit(39, 7), outX - 1.1f, yTop, outX - 1.1f, ym - 0.9f);
	seg(bit(39, 2), outX - 1.1f, yBot, outX - 1.1f, ym + 1.0f);
	seg(bit(39, 6), outX - 1.1f, ym - 0.9f, outX - 0.1f, ym - 0.9f);
	seg(bit(39, 1), outX - 1.1f, ym + 1.0f, outX - 0.1f, ym + 1.0f);

	// IN and OUT: their boxes with L and R
	for (int side = 0; side < 2; ++side) {
		const float x = num(ic[side == 0 ? "in_x" : "out_x"]);
		const auto box = juce::Rectangle<float>(at(x, btop + 1.2f).x, at(0, btop + 1.2f).y, 1.9f, bbot - btop - 2.4f);
		g.setColour(ink);
		g.drawRect(toView(box), lw);
		legendAt(side == 0 ? "IN" : "OUT", x + 0.95f, btop - 1.0f, 0.9f, true, juce::Justification::horizontallyCentred);
		legendAt("L", x + 0.95f, ym - 0.9f, 0.9f, true, juce::Justification::horizontallyCentred);
		legendAt("R", x + 0.95f, ym + 1.0f, 0.9f, true, juce::Justification::horizontallyCentred);
	}
}

void HardwareView::drawKnob(juce::Graphics &g, const Knob &k, bool hover)
{
	const float r = k.d / 2 * kPx;
	const auto c = k.centre * kPx;
	// a black cap, a skirt for the outer ring, a white dot for the pointer
	g.setColour(juce::Colour(k.outer ? 0xff101012 : 0xff0b0b0d));
	g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(c));
	g.setColour(juce::Colours::white.withAlpha(hover ? 0.22f : 0.12f));
	g.drawEllipse(juce::Rectangle<float>(2 * r - 1, 2 * r - 1).withCentre(c), 1.0f);
	const float value = k.param != nullptr ? k.param->getValue() : 0.0f;
	const float a = juce::degreesToRadians(-150.0f + 300.0f * value);
	const float at = r - (k.outer ? 1.6f : 1.4f) * kPx;
	g.setColour(juce::Colour(0xfff2f2ee));
	g.fillEllipse(juce::Rectangle<float>(0.9f * kPx, 0.9f * kPx).withCentre(c + juce::Point<float>(std::sin(a), -std::cos(a)) * at));
}

void HardwareView::drawWheel(juce::Graphics &g)
{
	const auto w = panel()["wheel"];
	const auto c = pointOf(w["c"]) * kPx;
	const float r = num(w["d"], 31.4f) / 2 * kPx;
	g.setColour(juce::Colour(0xff060607));
	g.fillEllipse(juce::Rectangle<float>(2 * r + 4, 2 * r + 4).withCentre(c));
	g.setColour(m_wheelDown && !m_wheelTurned ? juce::Colour(0xff0e0e10) : juce::Colour(0xff151517));
	g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(c));
	g.setColour(juce::Colours::white.withAlpha(m_hoverWheel ? 0.2f : 0.1f));
	g.drawEllipse(juce::Rectangle<float>(2 * r - 1, 2 * r - 1).withCentre(c), 1.0f);
	// the finger dimple, turning with it
	const auto dm = w["dimple"];
	const float dr = num(dm[1], -7.6f) * kPx, dd = num(dm[2], 6.4f) * kPx;
	const auto p = c + juce::Point<float>(-std::sin(m_wheelAngle) * dr, std::cos(m_wheelAngle) * dr);
	g.setColour(juce::Colour(0xff0a0a0b));
	g.fillEllipse(juce::Rectangle<float>(dd, dd).withCentre(p));
	g.setColour(juce::Colours::white.withAlpha(0.12f));
	g.drawEllipse(juce::Rectangle<float>(dd, dd).withCentre(p), 0.8f);
}

void HardwareView::drawKey(juce::Graphics &g, const KeyRef &k, bool down, bool hover)
{
	const auto &v = panel();
	auto r = toView(k.box.reduced(0.4f, 0));
	if (k.half == "left")
		r.setRight(r.getRight() + 0.4f * kPx);
	else if (k.half == "right")
		r.setX(r.getX() - 0.4f * kPx);
	if (down)
		r = r.translated(0, 1.0f);
	const auto key = colour("key");
	g.setColour(juce::Colours::black.withAlpha(0.6f));
	g.fillRoundedRectangle(r.translated(0, 1.5f), 0.6f * kPx);
	g.setColour(down ? key.darker(0.3f) : hover ? key.brighter(0.15f) : key);
	g.fillRoundedRectangle(r, 0.6f * kPx);
	g.setColour(juce::Colours::white.withAlpha(0.12f));
	g.drawLine(r.getX() + 2, r.getY() + 1, r.getRight() - 2, r.getY() + 1, 1.0f);
	if (k.half == "right") {
		g.setColour(juce::Colours::black.withAlpha(0.35f));
		g.drawLine(r.getX(), r.getY() + 3, r.getX(), r.getBottom() - 3, 1.0f);
	}
	const auto text = colour("key_text"), stencil = colour("stencil");
	const float cap = num(v["key_cap"], 1.7f);
	if (k.group.isEmpty())
		drawLegend(g, k.name, k.box.getCentreX(), k.box.getCentreY() - 0.6f + (down ? 0.4f : 0), cap, text, true, juce::Justification::horizontallyCentred);
	if (k.stencil.isNotEmpty())
		drawLegend(g, k.stencil, k.box.getX() + 1.6f, k.box.getBottom() - 1.8f, 1.4f, stencil, true, juce::Justification::left);
	if (k.digit.isNotEmpty())
		drawLegend(g, k.digit, k.box.getRight() - 1.6f, k.box.getBottom() - 1.8f, 1.4f, stencil, true, juce::Justification::right);
	if (k.ledLatch >= 0) {
		const uint8_t latch = k.ledLatch == 0 ? m_display.u10 : m_display.u11;
		const bool lit = m_proc.booted() && m_proc.powered() && !((latch >> k.ledBit) & 1);
		const auto led = juce::Rectangle<float>(1.3f, 1.3f).withCentre({k.box.getX() + 2.2f, k.box.getY() + 2.2f}) * kPx;
		g.setColour(lit ? colour("led_red") : juce::Colour(0xff2a1210));
		g.fillEllipse(led);
		if (lit) {
			g.setColour(colour("led_red").withAlpha(0.3f));
			g.fillEllipse(led.expanded(led.getWidth() * 0.6f));
		}
	}
}

juce::String HardwareView::status() const
{
	if (!m_proc.romLoaded())
		return "NO ROMS: add qv2_v201e.bin and hd44780_a00.bin to the ROM folder";
	if (!m_proc.powered())
		return "OFF: the POWER switch";
	if (!m_proc.booted())
		return "STARTING: the firmware is booting";
	if (m_footswitch >= 0)
		return m_footswitch == 0 ? "ADVANCE footswitch down" : "BYPASS footswitch down";
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) { return m_keys[size_t(i)].name; }));
	return {};
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() ? lemus::panel::col::accent : lemus::panel::col::status);
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
	if (m_barSync >= 0)
		lemus::panel::drawPill(g, m_bar[m_barSync], m_proc.synced() ? "SYNC: HOST" : "SYNC: OFF", m_proc.synced(), m_hoverBar == m_barSync, barMono());
	lemus::panel::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	if (m_hoverBar != -1 && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

// The control under the mouse (or the knob being turned): its name and setting, or its computer
// key, under it.
void HardwareView::drawTip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	if (m_rear) {
		if (m_hoverJack < 0)
			return;
		const auto &j = m_jacks[size_t(m_hoverJack)];
		text = j.name + " footswitch: click to press it";
		at = {j.x * kPx, (num(panel()["rear"]["jack_y"]) + j.d / 2 + 2.0f) * kPx};
	} else if (const int k = m_dragKnob >= 0 ? m_dragKnob : m_hoverKnob; k >= 0) {
		const auto &knob = m_knobs[size_t(k)];
		text = knob.name + "  " + (knob.param != nullptr ? knob.param->getCurrentValueAsText() : juce::String());
		at = {knob.centre.x * kPx, (knob.centre.y + 7.5f) * kPx};
	} else if (m_hoverKey >= 0) {
		const auto &key = m_keys[size_t(m_hoverKey)];
		text = key.name;
		for (const auto &c : computerKeys())
			if (c.key == key.key)
				text << "   (" << c.shown << ")";
		at = {key.box.getCentreX() * kPx, (key.box.getBottom() + 0.6f) * kPx};
	} else if (m_hoverWheel) {
		const auto w = panel()["wheel"];
		text = "VALUE/ENTER: drag or the mouse wheel to turn (Up / Down), click to push (Return)";
		at = {num(w["c"][0]) * kPx, (num(w["c"][1]) + num(w["d"]) / 2) * kPx};
	} else if (m_hoverPower) {
		const auto pw = panel()["power"];
		text = m_proc.powered() ? "POWER: on. Click to switch off (the battery keeps the programs)" : "POWER: off. Click to switch on (the firmware starts again)";
		at = {num(pw["c"][0]) * kPx, (num(pw["c"][1]) + 5.0f) * kPx};
	} else
		return;
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), barMono());
}

int HardwareView::knobAt(juce::Point<float> mm) const
{
	// the inner knobs first: the concentric INPUT LEVEL's centre is RIGHT, its ring LEFT
	int best = -1;
	float bestD = 1e9f;
	for (size_t i = 0; i < m_knobs.size(); ++i) {
		const float dist = mm.getDistanceFrom(m_knobs[i].centre);
		if (dist < m_knobs[i].d / 2 + 0.5f && m_knobs[i].d < bestD) {
			best = int(i);
			bestD = m_knobs[i].d;
		}
	}
	return best;
}

int HardwareView::keyAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (m_keys[i].box.expanded(0.4f, 0.6f).contains(mm))
			return int(i);
	return -1;
}

bool HardwareView::onWheel(juce::Point<float> mm) const
{
	const auto w = panel()["wheel"];
	return mm.getDistanceFrom(pointOf(w["c"])) < num(w["d"]) / 2 + 1.0f;
}

bool HardwareView::onPower(juce::Point<float> mm) const
{
	const auto pw = panel()["power"];
	return mm.getDistanceFrom(pointOf(pw["c"])) < num(pw["d"]) / 2 + 1.0f;
}

int HardwareView::jackAt(juce::Point<float> mm) const
{
	const float jy = num(panel()["rear"]["jack_y"]);
	for (size_t i = 0; i < m_jacks.size(); ++i)
		if (m_jacks[i].footswitch >= 0 && mm.getDistanceFrom({m_jacks[i].x, jy}) < m_jacks[i].d / 2 + 1.0f)
			return int(i);
	return -1;
}

void HardwareView::setHover(juce::Point<float> at)
{
	const auto mm = toMm(at);
	const bool onPanel = at.y < float(kPanelHeight) && !m_rear;
	const auto hover = [this] { return std::make_tuple(m_hoverJack, m_hoverKnob, m_hoverKey, m_hoverWheel, m_hoverPower, m_hoverBar); };
	const auto before = hover();
	m_hoverJack = at.y < float(kPanelHeight) && m_rear ? jackAt(mm) : -1;
	m_hoverKnob = onPanel ? knobAt(mm) : -1;
	m_hoverKey = onPanel && m_hoverKnob < 0 ? keyAt(mm) : -1;
	m_hoverWheel = onPanel && m_hoverKnob < 0 && m_hoverKey < 0 && onWheel(mm);
	m_hoverPower = onPanel && m_hoverKnob < 0 && m_hoverKey < 0 && !m_hoverWheel && onPower(mm);
	m_hoverBar = at.y < float(kPanelHeight) ? -1 : m_bar.hit(at);
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKnob = m_hoverKey = m_hoverBar = m_hoverJack = -1;
	m_hoverWheel = m_hoverPower = false;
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
		else if (hit == m_barSync && m_barSync >= 0) {
			auto *sync = m_proc.params().getParameter(QV2Processor::kSyncId);
			sync->beginChangeGesture();
			sync->setValueNotifyingHost(m_proc.synced() ? 0.0f : 1.0f);
			sync->endChangeGesture();
		} else if (hit == m_barRear) {
			m_rear = !m_rear;
			setHover(e.position);
		}
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (m_rear) {
		if (const int j = jackAt(mm); j >= 0) {
			m_footswitch = m_jacks[size_t(j)].footswitch;
			m_proc.setFootswitch(m_footswitch, true);
		}
		repaint();
		return;
	}
	if (onPower(mm)) {
		m_proc.setPowered(!m_proc.powered());
		repaint();
		return;
	}
	if (const int k = knobAt(mm); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		m_dragKnob = k;
		m_dragStart = e.position.y;
		m_dragValue = m_knobs[size_t(k)].param->getValue();
		m_knobs[size_t(k)].param->beginChangeGesture();
		return;
	}
	if (onWheel(mm)) {
		m_wheelDown = true;
		m_wheelTurned = false;
		m_wheelAccum = 0;
		m_dragStart = e.position.y;
		repaint();
		return;
	}
	if (const int k = keyAt(mm); k >= 0 && m_held.mouseDown(k, e.mods))
		m_mouseKey = k;
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_wheelDown) {
		// a detent every 6 px of drag, up to turn it up
		m_wheelAccum += m_dragStart - e.position.y;
		m_dragStart = e.position.y;
		while (std::abs(m_wheelAccum) >= 6.0f) {
			const int dir = m_wheelAccum > 0 ? 1 : -1;
			m_proc.turnWheel(dir);
			m_wheelAngle += 0.26f * float(dir);
			m_wheelAccum -= 6.0f * float(dir);
			m_wheelTurned = true;
		}
		repaint();
		return;
	}
	if (m_dragKnob < 0)
		return;
	m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / (e.mods.isShiftDown() ? 1000.0f : 200.0f));
	m_dragStart = e.position.y;
	m_knobs[size_t(m_dragKnob)].param->setValueNotifyingHost(m_dragValue);
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_footswitch >= 0) {
		m_proc.setFootswitch(m_footswitch, false);
		m_footswitch = -1;
		repaint();
		return;
	}
	if (m_wheelDown) {
		m_wheelDown = false;
		if (!m_wheelTurned) {
			// a click: the push, held as long as a finger would
			m_proc.pushWheel(true);
			juce::Component::SafePointer<HardwareView> self(this);
			juce::Timer::callAfterDelay(120, [self] {
				if (self != nullptr)
					self->m_proc.pushWheel(false);
			});
		}
		repaint();
		return;
	}
	if (m_dragKnob >= 0) {
		m_knobs[size_t(m_dragKnob)].param->endChangeGesture();
		m_dragKnob = -1;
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
	if (const int k = knobAt(toMm(e.position)); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		auto *p = m_knobs[size_t(k)].param;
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
	if (onWheel(mm)) {
		m_wheelAccum += (w.deltaY + w.deltaX) * 30.0f;
		while (std::abs(m_wheelAccum) >= 1.0f) {
			const int dir = m_wheelAccum > 0 ? 1 : -1;
			m_proc.turnWheel(dir);
			m_wheelAngle += 0.26f * float(dir);
			m_wheelAccum -= float(dir);
		}
		repaint();
		return;
	}
	if (const int k = knobAt(mm); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		auto *p = m_knobs[size_t(k)].param;
		p->beginChangeGesture();
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.05f : 0.25f)));
		p->endChangeGesture();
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
	if (k.getModifiers().isCommandDown())
		return false;
	int code = k.getKeyCode();
	if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) {
		const int dir = code == juce::KeyPress::upKey ? 1 : -1;
		m_proc.turnWheel(dir);
		m_wheelAngle += 0.26f * float(dir);
		repaint();
		return true;
	}
	if (code == juce::KeyPress::returnKey) {
		m_proc.pushWheel(true);
		juce::Component::SafePointer<HardwareView> self(this);
		juce::Timer::callAfterDelay(120, [self] {
			if (self != nullptr)
				self->m_proc.pushWheel(false);
		});
		return true;
	}
	if (code >= 'a' && code <= 'z')
		code -= 32;
	const auto &keys = computerKeys();
	const auto it = std::find_if(keys.begin(), keys.end(), [code](const ComputerKey &c) { return c.code == code; });
	if (it == keys.end())
		return false;
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (m_keys[i].key == it->key) {
			m_held.keyDown(k.getKeyCode(), int(i));
			return true;
		}
	return false;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

void HardwareView::focusLost(FocusChangeType) { m_held.focusLost(); }

} // namespace qv2
