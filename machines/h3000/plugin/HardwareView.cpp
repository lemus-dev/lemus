#include "HardwareView.h"
#include "Fonts.h"
#include "H3000Panel.h"

#include <cmath>
#include <cstring>
#include <tuple>

namespace h3000 {

namespace {

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(H3000Panel::panel_json, H3000Panel::panel_jsonSize));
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

// Text with its cap height centred on `mid` (mm), centred on its x; squeezed to `width` (mm) when
// it's given.
void drawLegend(juce::Graphics &g, const juce::String &text, juce::Point<float> mid, float capMm, juce::Colour c, bool bold = false, float width = 0)
{
	const auto font = legendFont(capMm, bold);
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text, 0, 0);
	const auto bounds = ga.getBoundingBox(0, -1, true);
	float sx = 1;
	if (width > 0 && bounds.getWidth() > 0)
		sx = width * kPx / bounds.getWidth();
	const float w = bounds.getWidth() * sx;
	const float left = mid.x * kPx - w / 2;
	const float baseline = mid.y * kPx + capMm * kPx / 2;
	g.setColour(c);
	ga.draw(g, juce::AffineTransform::translation(-bounds.getX(), 0).scaled(sx, 1).translated(left, baseline));
}

// The cream keys' legends, measured by their ink: the text's outline scaled so its ink fills `ink`
// (w x h, mm), centred on `mid` (mm).
juce::Path outlineOf(const juce::Font &font, const juce::String &text)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	return p;
}
void drawInk(juce::Graphics &g, const juce::Path &p, juce::Point<float> mid, juce::Point<float> ink)
{
	const auto b = p.getBounds();
	if (b.isEmpty())
		return;
	g.fillPath(p, juce::AffineTransform::translation(-b.getCentreX(), -b.getCentreY()).scaled(ink.x * kPx / b.getWidth(), ink.y * kPx / b.getHeight()).translated(mid * kPx));
}
// A figure: every one at the scale that gives the 0 its measured ink, each centred across the key on
// its own ink and all on the 0's middle, so they share a line as printed.
void drawFigure(juce::Graphics &g, const juce::String &figure, juce::Point<float> mid, juce::Point<float> zeroInk)
{
	const auto font = fonts::keypad(100.0f);
	const auto zero = outlineOf(font, "0").getBounds();
	const auto p = outlineOf(font, figure);
	const auto b = p.getBounds();
	g.fillPath(p, juce::AffineTransform::translation(-b.getCentreX(), -zero.getCentreY())
	                  .scaled(zeroInk.x * kPx / zero.getWidth(), zeroInk.y * kPx / zero.getHeight())
	                  .translated(mid * kPx));
}

// The computer keys that press panel keys (by name, as panel.json names them), as the key list and
// the tooltips show them.
struct ComputerKey {
	int code;
	const char *name, *shown;
};
const std::vector<ComputerKey> &computerKeys()
{
	static const std::vector<ComputerKey> keys = {
	    {'0', "0", "0"}, {'1', "1", "1"}, {'2', "2", "2"}, {'3', "3", "3"}, {'4', "4", "4"}, {'5', "5", "5"}, {'6', "6", "6"},
	    {'7', "7", "7"}, {'8', "8", "8"}, {'9', "9", "9"}, {'.', ".", "."}, {'-', "-", "-"},
	    {juce::KeyPress::upKey, "UP", "Up"}, {juce::KeyPress::downKey, "DOWN", "Down"}, {juce::KeyPress::returnKey, "ENT", "Return"},
	    {juce::KeyPress::backspaceKey, "CXL", "Backspace"}, {juce::KeyPress::deleteKey, "CXL", "Delete"},
	    {'Q', "SOFT KEY 1", "Q"}, {'W', "SOFT KEY 2", "W"}, {'E', "SOFT KEY 3", "E"}, {'R', "SOFT KEY 4", "R"},
	    {'P', "PROGRAM", "P"}, {'F', "FUNCTION", "F"}, {'M', "PARAMETER", "M"}, {'L', "LEVELS", "L"}, {'B', "LINE", "B"}};
	return keys;
}
// The soft keys go by place (a row, as under the display); the rest by their labels.
bool byPlace(const ComputerKey &c) { return c.code == 'Q' || c.code == 'W' || c.code == 'E' || c.code == 'R'; }

} // namespace

HardwareView::HardwareView(H3000Processor &p) : m_proc(p)
{
	const auto &v = panel();
	const auto cream = v["cream_key"];
	for (const auto &k : *v["keys"].getArray()) {
		const auto c = pointOf(k["c"]);
		const auto size = k["size"].isArray() ? pointOf(k["size"]) : pointOf(cream["size"]);
		KeyRef ref{int(k["key"]), k["name"].toString(), k["legend"].isVoid() ? k["name"].toString() : k["legend"].toString(), k["kind"].toString(),
		           juce::Rectangle<float>(size.x, size.y).withCentre(c)};
		if (k["led"].isArray()) {
			ref.led = pointOf(k["led"]);
			ref.ledR = num(k["led"][2]) / 2;
		}
		m_keys.push_back(ref);
	}
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_held.reset(m_keys.size(), [this](int i, bool down) {
		const int key = m_keys[size_t(i)].key;
		if (key < 0)
			m_proc.setLineKey(down);
		else
			m_proc.setKey(key, down);
	});
	setWantsKeyboardFocus(true);
	if (!H3000Processor::standaloneApp()) // the app has no transport to follow: there the unit takes MIDI clock from the MIDI input
		m_barSync = m_bar.add(lemus::panel::Bar::kSync, "OFF: the H3000's own times. HOST: the DAW's tempo as MIDI clock, for programs like 696 MIDIPLEX");
	setOpaque(true);
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_held.releaseAll(true);
}

// Only what changed is drawn again: the LCD, the meter or the LINE lamp, or the whole panel when
// the power, the boot or the ROMs change. At rest nothing is.
void HardwareView::timerCallback()
{
	const auto d = m_proc.display();
	const int state = (m_proc.romLoaded() ? 1 : 0) | (m_proc.powered() ? 2 : 0) | (m_proc.booted() ? 4 : 0) | (m_proc.synced() ? 8 : 0);
	if (state != m_shownState) {
		m_shownState = state;
		m_display = d;
		repaint();
		return;
	}
	const auto &l = panel()["lcd"];
	if (std::memcmp(d.text, m_display.text, sizeof d.text) != 0 || std::memcmp(d.cgram, m_display.cgram, sizeof d.cgram) != 0 || d.on != m_display.on)
		repaint(toView(boxOf(l["bezel"])).getSmallestIntegerContainer().expanded(1));
	if (d.meter != m_display.meter) {
		const auto m = panel()["meter"];
		const auto size = pointOf(m["led"]);
		const float top = num(m["top"]), bottom = top + num(m["pitch"]) * 9;
		const float x0 = juce::jmin(num(m["columns"][0]), num(m["columns"][1])), x1 = juce::jmax(num(m["columns"][0]), num(m["columns"][1]));
		const auto box = juce::Rectangle<float>::leftTopRightBottom(x0 - size.x / 2, top - size.y / 2, x1 + size.x / 2, bottom + size.y / 2);
		repaint(toView(box).getSmallestIntegerContainer().expanded(3));
	}
	if (d.relay != m_display.relay)
		for (const auto &k : m_keys)
			if (k.ledR > 0) {
				const auto led = juce::Rectangle<float>(2 * k.ledR, 2 * k.ledR).withCentre(k.led);
				repaint(toView(k.box.getUnion(led.expanded(led.getWidth()))).getSmallestIntegerContainer().expanded(3));
			}
	m_display = d;
}

void HardwareView::paint(juce::Graphics &g)
{
	const auto &v = panel();
	const auto face = colour("face"), legend = colour("legend");
	g.fillAll(face);
	// the plate's edges catch the light along the top
	g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.05f), 0, 0, juce::Colours::transparentBlack, 0, float(kPanelHeight) * 0.4f, false));
	g.fillRect(0.0f, 0.0f, float(kWidth), float(kPanelHeight));

	// the rack slots and the screws holding the plate
	const auto slots = v["slots"];
	for (const auto &c : *slots["centres"].getArray()) {
		const auto r = juce::Rectangle<float>(num(slots["w"]), num(slots["h"])).withCentre(pointOf(c));
		g.setColour(juce::Colour(0xff0d0d0e));
		g.fillRoundedRectangle(toView(r), r.getHeight() * kPx / 2);
	}
	const auto screws = v["screws"];
	for (const auto &c : *screws["centres"].getArray()) {
		const auto r = toView(juce::Rectangle<float>(num(screws["d"]), num(screws["d"])).withCentre(pointOf(c)));
		g.setColour(juce::Colour(0xff1c1c1e));
		g.fillEllipse(r);
		g.setColour(juce::Colours::white.withAlpha(0.10f));
		g.drawEllipse(r.reduced(0.5f), 1.0f);
		g.setColour(juce::Colour(0xff060607));
		const auto m = r.getCentre();
		const float a = r.getWidth() * 0.3f;
		g.drawLine(m.x - a, m.y, m.x + a, m.y, 1.6f);
		g.drawLine(m.x, m.y - a, m.x, m.y + a, 1.6f);
	}

	// the four boxes' outlines
	const auto frames = v["frames"];
	g.setColour(legend);
	for (const auto &b : *frames["boxes"].getArray()) {
		const auto r = juce::Rectangle<float>::leftTopRightBottom(num(b[0]), num(b[1]), num(b[2]), num(b[3]));
		g.drawRoundedRectangle(toView(r), num(frames["radius"]) * kPx, num(frames["width"]) * kPx);
	}
	// the rules either side of SOFT KEYS
	for (const auto &r : *v["rules"].getArray())
		g.fillRect(juce::Rectangle<float>(num(r[0]), num(r[1]) - 0.15f, num(r[2]) - num(r[0]), 0.3f) * kPx);

	// brand marks: the user's artwork, or none
	for (const auto &l : *v["logos"].getArray()) {
		const auto it = m_logos.find(l["mark"].toString());
		if (it == m_logos.end())
			continue;
		const auto box = toView(boxOf(l["box"]));
		if (it->second.picture != nullptr)
			it->second.picture->drawWithin(g, box);
		else {
			g.setColour(legend);
			g.fillPath(it->second.outline, juce::AffineTransform::scale(kPx));
		}
	}
	for (const auto &t : *v["legends"].getArray())
		drawLegend(g, t["text"].toString(), pointOf(t["c"]), num(t["cap"]), legend, false, num(t["w"]));
	{
		const auto m = v["line_marks"];
		const float d = num(m["d"]) * kPx;
		g.setColour(legend);
		g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(pointOf(m["filled"]) * kPx));
		g.drawEllipse(juce::Rectangle<float>(d, d).withCentre(pointOf(m["hollow"]) * kPx), 0.25f * kPx);
	}

	drawMeter(g);
	drawLcd(g);
	for (size_t i = 0; i < m_keys.size(); ++i)
		drawKey(g, m_keys[i], m_held.down(int(i)), int(i) == m_hoverKey);
	drawKnob(g);
	drawPower(g);

	drawBar(g);
	if (m_help) {
		std::vector<juce::String> lines = {"0-9  .  -       the keypad",
		                                   "Up / Down       the keypad's arrows",
		                                   "Return          ENT",
		                                   "Backspace       CXL",
		                                   "Q W E R         SOFT KEYS 1-4",
		                                   "P  F  M         PROGRAM, FUNCTION, PARAMETER",
		                                   "L               LEVELS",
		                                   "B               LINE (in or out)",
		                                   "Left / Right    the knob",
		                                   "The knob: drag up and down, or the mouse wheel",
		                                   "Hold FUNCTION through POWER on: the reinitialization's questions (right-click it to hold it)"};
		lines = lemus::panel::byPlace(lines);
		lemus::panel::drawHelp(g, getLocalBounds().toFloat(), "H3000-SE", lines, barMono());
	} else
		drawTip(g);
}

void HardwareView::drawMeter(juce::Graphics &g)
{
	const auto m = panel()["meter"];
	const auto &cols = *m["colours"].getArray();
	const bool on = m_proc.powered() && m_proc.booted();
	const auto size = pointOf(m["led"]);
	const auto off = colour("led_off");
	for (int ch = 0; ch < 2; ++ch)
		for (int k = 0; k < 10; ++k) {
			// LED k + 1 from the bottom; the top one is CLIP
			const float y = num(m["top"]) + num(m["pitch"]) * float(9 - k);
			const auto r = toView(juce::Rectangle<float>(size.x, size.y).withCentre({num(m["columns"][ch]), y}));
			const bool lit = on && m_display.meter[size_t(ch)] > k;
			const auto c = colour(cols[k].toString());
			g.setColour(lit ? c : off);
			g.fillRect(r);
			if (lit) {
				g.setColour(c.withAlpha(0.3f));
				g.fillRect(r.expanded(1.5f));
			}
		}
}

void HardwareView::drawLcd(juce::Graphics &g)
{
	const auto l = panel()["lcd"];
	const auto glass = boxOf(l["glass"]);
	g.setColour(colour("bezel"));
	g.fillRect(toView(boxOf(l["bezel"])));
	const bool on = m_proc.powered() && m_proc.booted() && m_display.on;
	// The backlit glass, its unlit dots a little lighter than the glass between them and the lit
	// ones lighter still (panel.json's notes).
	const auto glassColour = colour("lcd_glass"), dotOff = colour("lcd_dot_off"), dotOn = colour("lcd_dot_on");
	g.setColour(on ? glassColour : colour("lcd_off"));
	g.fillRect(toView(glass));
	if (!on)
		return;
	// The 80 characters: codes 0-15 the OS's own (CGRAM), the rest the character ROM, drawn into an
	// image at the screen's resolution and put down 1:1, centred on the glass with its corner on a
	// whole screen pixel (common_gotchas.md, "Blurred LCD dots", "Uneven LCD dots"). From 2 pixels a
	// dot, where whole ones keep a character's width within a pixel, every dot is the same whole
	// number of pixels and every character the same whole number of pixels from the next, as
	// machines/ry30 draws its LCD, with a pixel between dots once they are 4 apart (at 3 the gap
	// takes over half a dot: pale text, machines/r100); a character keeps a pixel clear of the next,
	// and the 40 x 2 stay inside the glass. Otherwise (1.7 on a 1x screen, 2.5 at 1.5x, 3.3 at 2x)
	// each dot fills its cell by area, in the colour its dot and gap average to, from each
	// character's corner on a whole pixel, as machines/k5m draws its LCD: rounded on its own, a dot
	// came out one pixel here and two there, and left a pixel row empty through the top line.
	const auto t = l["text"];
	const float pitch = num(t["pitch"]), cw = num(t["w"]), ch = num(t["h"]), linePitch = num(t["line"]);
	const int chars = juce::jmin(int(t["chars"]), kLcdColumns);
	const auto &font = m_proc.lcdFont();
	const float scr = g.getInternalContext().getPhysicalPixelScaleFactor();
	const float spm = kPx * scr;                           // screen pixels a millimetre
	const float fx = cw / 5.0f * spm, fy = ch / 8.0f * spm; // screen pixels a dot
	const bool area = juce::jmin(fx, fy) < 2.0f || std::abs(5.0f * (fx - std::round(fx))) > 1.0f;
	int px = juce::jmax(1, juce::roundToInt(fx));
	const int py = juce::jmax(1, juce::roundToInt(fy));
	const auto advance = [&](int dot) { return juce::jmax(juce::roundToInt(pitch * spm), 5 * dot + 1); };
	while (px > 1 && float((chars - 1) * advance(px) + 5 * px) > glass.getWidth() * spm)
		--px;
	const int ax = advance(px), ay = juce::jmax(juce::roundToInt(linePitch * spm), 8 * py + 1);
	const int gap = juce::jmin(px, py) >= 4 ? 1 : 0;
	// a character's corner: by area at the panel's own pitch, rounded to a whole pixel
	auto corner = [&](int i, int row) {
		return area ? juce::Point<int>(juce::roundToInt(pitch * float(i) * spm), juce::roundToInt(linePitch * float(row) * spm))
		            : juce::Point<int>(i * ax, row * ay);
	};
	const int w = area ? int(std::ceil(pitch * float(chars - 1) * spm + 5.0f * fx)) : (chars - 1) * ax + 5 * px;
	const int h = area ? int(std::ceil(linePitch * spm + 8.0f * fy)) : ay + 8 * py;
	const int pad = 2; // a clear margin
	juce::Image img(juce::Image::ARGB, w + 2 * pad, h + 2 * pad, true);
	juce::RectangleList<int> dots, blanks;
	juce::RectangleList<float> areaDots, areaBlanks;
	for (int row = 0; row < 2; ++row)
		for (int i = 0; i < chars; ++i) {
			const int ox = pad + corner(i, row).x, oy = pad + corner(i, row).y;
			const uint8_t c = m_display.text[row][i];
			const uint8_t *rows = c < 0x10 ? m_display.cgram + (c & 7) * 8 : font.size() == 4096 ? font.data() + c * 16 : nullptr;
			for (int y = 0; y < 8; ++y)
				for (int x = 0; x < 5; ++x) {
					const bool dot = rows != nullptr && ((rows[y] >> (4 - x)) & 1);
					if (area)
						(dot ? areaDots : areaBlanks).addWithoutMerging({float(ox) + fx * float(x), float(oy) + fy * float(y), fx, fy});
					else
						(dot ? dots : blanks).addWithoutMerging({ox + x * px, oy + y * py, px - gap, py - gap});
				}
		}
	{
		// a dot is 0.9 of its cell each way: by area, 0.81 of the way from the glass; whole-pixel dots
		// with no pixel between them fill their cells, so they take the same average
		constexpr float cover = 0.81f;
		juce::Graphics ig(img);
		ig.setColour(gap > 0 ? dotOff : glassColour.interpolatedWith(dotOff, cover));
		ig.fillRectList(blanks);
		ig.setColour(gap > 0 ? dotOn : glassColour.interpolatedWith(dotOn, cover));
		ig.fillRectList(dots);
		ig.setColour(glassColour.interpolatedWith(dotOff, cover));
		ig.fillRectList(areaBlanks);
		ig.setColour(glassColour.interpolatedWith(dotOn, cover));
		ig.fillRectList(areaDots);
	}
	const auto mid = toView(glass).getCentre() * scr;
	const float x0 = std::round(mid.x - float(w) / 2) - float(pad), y0 = std::round(mid.y - float(h) / 2) - float(pad);
	const juce::Graphics::ScopedSaveState state(g);
	g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
	g.drawImageTransformed(img, juce::AffineTransform::translation(x0, y0).scaled(1.0f / scr));
}

void HardwareView::drawKey(juce::Graphics &g, const KeyRef &k, bool down, bool hover)
{
	auto r = toView(k.box);
	if (down)
		r = r.translated(0, 0.8f);
	if (k.kind == "cream") {
		const auto c = panel()["cream_key"];
		// the black well the key sits in, showing above it and to its left
		const auto well = c["well"];
		g.setColour(colour("well"));
		g.fillRect(toView(juce::Rectangle<float>::leftTopRightBottom(k.box.getX() - num(well[0]), k.box.getY() - num(well[1]), k.box.getRight() + num(well[2]),
		                                                             k.box.getBottom() + num(well[3]))));
		const auto cream = colour("cream");
		g.setColour(down ? cream.darker(0.18f) : hover ? cream.brighter(0.08f) : cream);
		g.fillRoundedRectangle(r, 1.0f * kPx);
		const auto mid = k.box.getCentre() + juce::Point<float>(0, down ? 0.3f : 0.0f);
		g.setColour(colour("cream_text"));
		if (k.name.containsOnly("0123456789"))
			drawFigure(g, k.name, mid, pointOf(c["digit_ink"]));
		else if (k.name == ".") {
			const float d = num(c["dot_d"]);
			g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(mid) * kPx);
		} else if (k.name == "-")
			g.fillRect(juce::Rectangle<float>(num(c["dash"][0]), num(c["dash"][1])).withCentre(mid) * kPx);
		else if (c["word_ink"].hasProperty(juce::Identifier(k.name)))
			drawInk(g, outlineOf(legendFont(4.0f, true), k.name), mid, pointOf(c["word_ink"][juce::Identifier(k.name)]));
		else // the arrows
			drawInk(g, outlineOf(legendFont(4.0f, false), k.legend), mid, pointOf(c["arrow_ink"]));
		return;
	}
	// the black keys: a square (or flat) bezel with the cap in it
	const auto key = colour("key");
	g.setColour(juce::Colour(0xff070708));
	g.fillRect(toView(k.box));
	auto cap = r.reduced(k.kind == "flat" ? 0.9f * kPx : 1.4f * kPx, k.kind == "flat" ? 1.1f * kPx : 1.4f * kPx);
	g.setColour(down ? key.darker(0.4f) : hover ? key.brighter(0.25f) : key);
	if (k.kind == "flat")
		g.fillRoundedRectangle(cap, 0.6f * kPx);
	else
		g.fillEllipse(cap.reduced(0.6f * kPx));
	g.setColour(juce::Colours::white.withAlpha(hover ? 0.16f : 0.09f));
	if (k.kind == "flat")
		g.drawLine(cap.getX() + 3, cap.getY() + 1.5f, cap.getRight() - 3, cap.getY() + 1.5f, 1.0f);
	else
		g.drawEllipse(cap.reduced(0.6f * kPx), 1.0f);
	if (k.ledR > 0) {
		// LINE's lamp: lit while K1 is energized (the processed signal on the outputs)
		const bool litLed = m_proc.powered() && m_proc.booted() && m_display.relay;
		const auto led = juce::Rectangle<float>(2 * k.ledR, 2 * k.ledR).withCentre(k.led) * kPx;
		const auto c = colour("line_led");
		g.setColour(litLed ? c : juce::Colour(0xff3a1416));
		g.fillEllipse(led.translated(0, down ? 0.8f : 0.0f));
		if (litLed) {
			g.setColour(c.withAlpha(0.35f));
			g.fillEllipse(led.expanded(led.getWidth() * 0.7f).translated(0, down ? 0.8f : 0.0f));
		}
	}
}

void HardwareView::drawKnob(juce::Graphics &g)
{
	const auto k = panel()["knob"];
	const auto c = pointOf(k["c"]) * kPx;
	const float ring = num(k["ring_d"]) / 2 * kPx, r = num(k["d"]) / 2 * kPx;
	const auto disc = [](juce::Point<float> at, float radius) { return juce::Rectangle<float>(2 * radius, 2 * radius).withCentre(at); };
	// a soft shadow on the panel, the aluminium rim lit from above, the dark seam at the cap's edge
	g.setColour(juce::Colours::black.withAlpha(0.2f));
	g.fillEllipse(disc(c, ring + num(k["shadow"]) * kPx));
	g.setGradientFill(juce::ColourGradient(colour("rim_light"), c.x, c.y - ring, colour("rim_mid"), c.x, c.y + ring, false));
	g.fillEllipse(disc(c, ring));
	g.setColour(juce::Colour(0xff020203));
	g.fillEllipse(disc(c, r));
	// the glossy black cap
	const auto cap = colour("knob_cap");
	const float inner = r - num(k["seam"]) * kPx;
	g.setGradientFill(juce::ColourGradient(cap.withMultipliedBrightness(1.2f), c.x, c.y - inner, cap.withMultipliedBrightness(0.8f), c.x, c.y + inner, false));
	g.fillEllipse(disc(c, inner));
	if (m_hoverKnob) {
		g.setColour(juce::Colours::white.withAlpha(0.2f));
		g.drawEllipse(disc(c, inner - 1), 1.0f);
	}
	// the finger dish, turning with the knob, lit from above whichever way it turns (a listing
	// photo's profile down through it): its lip catching the light, its upper edge in shadow, its inside lighter than the cap
	// above and darker below, and a glint along its lower edge
	const auto dm = k["dimple"];
	const auto p = c + (pointOf(dm) * kPx - c).rotatedAboutOrigin(m_knobAngle);
	const float dr = num(dm[2]) / 2 * kPx;
	g.setGradientFill(juce::ColourGradient(cap.withMultipliedBrightness(1.3f), p.x, p.y - dr * 0.5f, cap.withMultipliedBrightness(0.35f), p.x, p.y + dr * 0.6f, false));
	g.fillEllipse(disc(p, dr));
	const auto arc = [&](float radius, float from, float to, float width, juce::Colour colour) {
		juce::Path a;
		a.addCentredArc(p.x, p.y, radius, radius, 0, from, to, true);
		g.setColour(colour);
		g.strokePath(a, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	};
	constexpr float pi = juce::MathConstants<float>::pi;
	g.setColour(juce::Colours::white.withAlpha(0.16f)); // the lip, catching the light all round
	g.drawEllipse(disc(p, dr), 0.3f * kPx);
	arc(dr - 0.35f * kPx, -1.2f, 1.2f, 0.5f * kPx, juce::Colours::black.withAlpha(0.5f));
	arc(dr - 0.35f * kPx, pi - 0.55f, pi + 0.55f, 0.45f * kPx, juce::Colours::white.withAlpha(0.6f));
}

void HardwareView::drawPower(juce::Graphics &g)
{
	const auto pw = panel()["power"];
	const auto r = toView(juce::Rectangle<float>(num(pw["size"][0]), num(pw["size"][1])).withCentre(pointOf(pw["c"])));
	g.setColour(juce::Colour(0xff070708));
	g.fillRect(r);
	// the rocker: "1" (top) pressed in when on
	const bool on = m_proc.powered();
	auto rocker = r.reduced(r.getWidth() * 0.12f, r.getHeight() * 0.08f);
	g.setColour(juce::Colour(m_hoverPower ? 0xff222225 : 0xff18181a));
	g.fillRect(rocker);
	const auto raised = on ? rocker.withTrimmedTop(rocker.getHeight() * 0.5f) : rocker.withTrimmedBottom(rocker.getHeight() * 0.5f);
	g.setColour(juce::Colour(m_hoverPower ? 0xff2c2c30 : 0xff232326));
	g.fillRect(raised);
	g.setColour(juce::Colours::white.withAlpha(0.1f));
	g.drawLine(raised.getX() + 2, on ? raised.getY() + 1 : raised.getBottom() - 1, raised.getRight() - 2, on ? raised.getY() + 1 : raised.getBottom() - 1, 1.0f);
}

juce::String HardwareView::status() const
{
	if (!m_proc.romLoaded())
		return "NO ROMS: add h3000se_216_rom1.bin, h3000se_216_rom2.bin, h3000se_216_rom3.bin and hd44780_a00.bin to the ROM folder";
	if (!m_proc.powered())
		return "OFF: the POWER switch (the input goes straight to the output)";
	if (!m_proc.booted())
		return "STARTING: the OS is booting";
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) { return m_keys[size_t(i)].name; }));
	return {};
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() ? lemus::panel::col::accent : lemus::panel::col::status);
	if (m_barSync >= 0)
		lemus::panel::drawPill(g, m_bar[m_barSync], m_proc.synced() ? "SYNC: HOST" : "SYNC: OFF", m_proc.synced(), m_hoverBar == m_barSync, barMono());
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

// The control under the mouse: its name and its computer key, under it.
void HardwareView::drawTip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	if (m_hoverKey >= 0) {
		const auto &key = m_keys[size_t(m_hoverKey)];
		text = key.key < 0 ? juce::String("LINE: in (lamp lit) or out") : key.name;
		juce::StringArray shown;
		for (const auto &c : computerKeys())
			if (key.name == c.name)
				shown.add(c.shown);
		if (!shown.isEmpty())
			text << "   (" << shown.joinIntoString(", ") << ")";
		at = {key.box.getCentreX() * kPx, (key.box.getBottom() + 0.6f) * kPx};
	} else if (m_hoverKnob) {
		const auto k = panel()["knob"];
		text = "The knob: drag or the mouse wheel (Left / Right)";
		at = {num(k["c"][0]) * kPx, (num(k["c"][1]) + num(k["ring_d"]) / 2) * kPx};
	} else if (m_hoverPower) {
		const auto pw = panel()["power"];
		text = m_proc.powered() ? "POWER: on. Click to switch off (the battery keeps the programs)" : "POWER: off. Click to switch on (the OS starts again)";
		at = {num(pw["c"][0]) * kPx, (num(pw["c"][1]) + num(pw["size"][1]) / 2 + 1.0f) * kPx};
	} else
		return;
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), barMono());
}

int HardwareView::keyAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (m_keys[i].box.contains(mm))
			return int(i);
	return -1;
}

bool HardwareView::onKnob(juce::Point<float> mm) const
{
	const auto k = panel()["knob"];
	return mm.getDistanceFrom(pointOf(k["c"])) <= num(k["ring_d"]) / 2;
}

bool HardwareView::onPower(juce::Point<float> mm) const
{
	const auto pw = panel()["power"];
	return juce::Rectangle<float>(num(pw["size"][0]), num(pw["size"][1])).withCentre(pointOf(pw["c"])).contains(mm);
}

void HardwareView::setHover(juce::Point<float> at)
{
	const auto hover = [this] { return std::make_tuple(m_hoverKey, m_hoverBar, m_hoverKnob, m_hoverPower); };
	const auto before = hover();
	m_hoverKey = -1;
	m_hoverBar = -1;
	m_hoverKnob = m_hoverPower = false;
	if (at.y >= float(kPanelHeight))
		m_hoverBar = m_bar.hit(at);
	else {
		const auto mm = toMm(at);
		m_hoverKey = keyAt(mm);
		m_hoverKnob = m_hoverKey < 0 && onKnob(mm);
		m_hoverPower = m_hoverKey < 0 && onPower(mm);
	}
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKey = m_hoverBar = -1;
	m_hoverKnob = m_hoverPower = false;
	repaint();
}

// The knob: an optical encoder with no stops; each count one of the OS's steps.
void HardwareView::turn(int counts)
{
	if (counts == 0)
		return;
	m_proc.turnKnob(counts);
	m_knobAngle += 0.1f * float(counts);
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
			auto *sync = m_proc.params().getParameter(H3000Processor::kSyncId);
			sync->beginChangeGesture();
			sync->setValueNotifyingHost(m_proc.synced() ? 0.0f : 1.0f);
			sync->endChangeGesture();
		}
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (onPower(mm)) {
		m_proc.setPowered(!m_proc.powered());
		repaint();
		return;
	}
	if (const int k = keyAt(mm); k >= 0) {
		if (m_held.mouseDown(k, e.mods))
			m_mouseKey = k;
		repaint();
		return;
	}
	if (onKnob(mm)) {
		m_knobDown = true;
		m_dragStart = e.position.y;
		m_knobAccum = 0;
	}
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (!m_knobDown)
		return;
	// a count every 4 px of drag, up to turn it clockwise
	m_knobAccum += m_dragStart - e.position.y;
	m_dragStart = e.position.y;
	const int counts = int(m_knobAccum / 4.0f);
	m_knobAccum -= 4.0f * float(counts);
	turn(counts);
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	m_knobDown = false;
	if (m_mouseKey >= 0) {
		m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
	}
	repaint();
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	if (!onKnob(toMm(e.position)) || m_help)
		return;
	m_knobAccum += (w.deltaY + w.deltaX) * 30.0f;
	const int counts = int(m_knobAccum);
	m_knobAccum -= float(counts);
	turn(counts);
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
	if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown())
		return false;
	const int code = k.getKeyCode();
	if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) {
		turn(code == juce::KeyPress::rightKey ? 1 : -1);
		return true;
	}
	const auto place = juce::juce_wchar(juce::CharacterFunctions::toUpperCase(lemus::panel::usKey(k)));
	const auto label = juce::juce_wchar(juce::CharacterFunctions::toUpperCase(juce::juce_wchar(code)));
	for (const auto &c : computerKeys()) {
		const bool special = c.code > 0xff || c.code == juce::KeyPress::backspaceKey || c.code == juce::KeyPress::deleteKey || c.code == juce::KeyPress::returnKey;
		const bool hit = special ? code == c.code : (byPlace(c) ? int(place) == c.code : int(label) == c.code);
		if (!hit)
			continue;
		for (size_t i = 0; i < m_keys.size(); ++i)
			if (m_keys[i].name == c.name) {
				m_held.keyDown(code, int(i));
				return true;
			}
	}
	return false;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

void HardwareView::focusLost(FocusChangeType) { m_held.focusLost(); }

} // namespace h3000
