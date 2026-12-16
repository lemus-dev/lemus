#include "HardwareView.h"
#include "Fonts.h"

#include <ProteusPanel.h>

#include <cmath>
#include <cstring>

namespace proteus {

// The knobs' bodies: flat facets about 45 degrees wide where Audiofanzine 6911578 shows their edges
// (docs/panel.json, knobs).
constexpr int kKnobFacets = 8;

namespace {
namespace pf = lemus::panel;
constexpr float kPi = 3.14159265358979f;
constexpr int kDetentsPerTurn = 24;   // the DATA knob's encoder: a turn of the view's knob

const pf::Mono &barMono()
{
	static const pf::Mono m = [](float size, int weight) {
		return proteusfonts::mono(size, weight == 2 ? proteusfonts::Weight::SemiBold : weight == 1 ? proteusfonts::Weight::Medium : proteusfonts::Weight::Regular);
	};
	return m;
}

bool isArray(const juce::var &a, int n)
{
	return a.isArray() && a.size() >= n;
}
juce::Rectangle<float> rect(const juce::var &a)
{
	if (isArray(a, 4))
		return {float(a[0]), float(a[1]), float(a[2]), float(a[3])};
	if (a.isObject())
	{
		if (a.hasProperty("box"))
			return rect(a["box"]);
		if (a.hasProperty("rect"))
			return rect(a["rect"]);
		if (a.hasProperty("x"))
			return {float(a["x"]), float(a["y"]), float(a["w"]), float(a["h"])};
		if (a.hasProperty("c") && a.hasProperty("w"))
			return juce::Rectangle<float>(float(a["w"]), float(a["h"])).withCentre({float(a["c"][0]), float(a["c"][1])});
	}
	return {};
}
juce::Point<float> point(const juce::var &a)
{
	if (isArray(a, 2))
		return {float(a[0]), float(a[1])};
	return {};
}
float num(const juce::var &a, float fallback)
{
	return a.isDouble() || a.isInt() || a.isInt64() ? float(a) : fallback;
}
// the LCD's dot pitch in mm, a dot and its gap (docs/panel.json, lcd.dot_pitch)
juce::Point<float> lcdDotPitch()
{
	static const auto pitch = [] {
		const auto p = point(juce::JSON::parse(juce::String::fromUTF8(ProteusPanel::panel_json, ProteusPanel::panel_jsonSize))["lcd"]["dot_pitch"]);
		return p.x > 0 && p.y > 0 ? p : juce::Point<float>(0.585f, 0.70f);
	}();
	return pitch;
}
} // namespace

HardwareView::HardwareView(ProteusProcessor &p) : m_proc(p)
{
	load();
	m_held.reset(m_buttons.size(), [this](int i, bool down) { m_proc.setPanelKey(m_buttons[size_t(i)].key, down); });
	setOpaque(true);
	setWantsKeyboardFocus(true);
	setSize(kWidth, kHeight);
	m_proc.takeLedsLit(); // what flashed before the panel was open doesn't show
	timerCallback();
	startTimerHz(30);
}

juce::Colour HardwareView::col(const juce::String &name) const
{
	const auto it = m_col.find(name);
	return it != m_col.end() ? it->second : juce::Colours::magenta;
}

void HardwareView::load()
{
	const auto json = juce::JSON::parse(juce::String::fromUTF8(ProteusPanel::panel_json, ProteusPanel::panel_jsonSize));
	if (auto *cols = json["colours"].getDynamicObject())
		for (const auto &c : cols->getProperties())
			if (c.value.isString() && c.value.toString().startsWith("#"))
				m_col[c.name.toString()] = juce::Colour::fromString("ff" + c.value.toString().fromFirstOccurrenceOf("#", false, false));
	const float w = num(json["width"], 482.6f), h = num(json["height"], 44.45f);
	m_plate = json.hasProperty("plate") ? rect(json["plate"]) : juce::Rectangle<float>(0, 0, w, h);
	if (m_plate.isEmpty())
		m_plate = {0, 0, w, h};
	const auto &ears = json["ears"];
	if (ears.isArray())
		for (const auto &e : *ears.getArray())
			m_ears.push_back(rect(e));
	else
		for (const char *side : {"left", "right"})
			if (ears.hasProperty(side))
				m_ears.push_back(rect(ears[side]));
	if (const auto *slots = json["slots"].getArray())
		for (const auto &s : *slots)
		{
			const auto c = point(s.isObject() ? s["c"] : s);
			const float sw = num(s["w"], 10.0f), sh = num(s["h"], 6.5f);
			m_slots.push_back(juce::Rectangle<float>(sw, sh).withCentre(c));
		}
	if (const auto *logos = json["logos"].getArray())
		for (const auto &l : *logos)
			m_logos.push_back({l["mark"].toString(), rect(l["box"])});
	if (const auto *texts = json["legends"].getArray())
		for (const auto &t : *texts)
			m_texts.push_back({t["text"].toString(), rect(t["box"]), col(t["colour"].toString().isNotEmpty() ? t["colour"].toString() : "legend")});
	if (const auto *rules = json["rules"].getArray())
		for (const auto &r : *rules)
			m_rules.push_back(rect(r));
	// the power legend's push-button pictograms: filled in the legend colour as the rules are
	if (const auto *marks = json["power_pictograms"].getArray())
		for (const auto &r : *marks)
			m_rules.push_back(rect(r));
	const auto &lcd = json["lcd"];
	m_lcdBezel = rect(lcd["bezel"]);
	m_lcdGlass = rect(lcd["glass"]);
	m_lcdActive = rect(lcd["active"]);
	if (isArray(lcd["char_pitch"], 2))
	{
		m_cellW = float(lcd["char_pitch"][0]);
		m_cellH = float(lcd["char_size"].isArray() ? lcd["char_size"][1] : juce::var(m_cellH));
	}
	const auto &knobs = json["knobs"];
	m_volC = point(knobs["volume"]["c"]);
	m_volD = num(knobs["volume"]["d"], m_volD);
	m_volCapD = num(knobs["volume"]["cap_d"], m_volD * 0.85f);
	m_dataC = point(knobs["data"]["c"]);
	m_dataD = num(knobs["data"]["d"], m_dataD);
	m_dataCapD = num(knobs["data"]["cap_d"], m_dataD * 0.85f);
	m_midiC = point(json["leds"]["midi"]["c"]);
	m_midiD = num(json["leds"]["midi"]["d"], m_midiD);
	auto ledRects = [&](const juce::var &led, juce::Rectangle<float> &window, juce::Rectangle<float> &lens) {
		if (!led.hasProperty("w"))
			return;
		const auto c = point(led["c"]);
		window = juce::Rectangle<float>(num(led["w"], 0), num(led["h"], 0)).withCentre(c);
		lens = led.hasProperty("lens") ? juce::Rectangle<float>(num(led["lens"]["w"], 0), num(led["lens"]["h"], 0)).withCentre(c)
		                                : window.reduced(0.5f);
	};
	ledRects(json["leds"]["midi"], m_midiWindow, m_midiLens);
	m_volWellD = num(knobs["volume"]["well_d"], 0);
	m_dataWellD = num(knobs["data"]["well_d"], 0);
	if (knobs["volume"]["index"].isObject())
	{
		m_volDotD = num(knobs["volume"]["index"]["d"], m_volDotD);
		m_volDotR = num(knobs["volume"]["index"]["r"], m_volDotR);
	}
	m_power = rect(json["power"]);
	if (json["name_panel"].isObject())
		m_namePanel = rect(json["name_panel"]["box"]);
	if (json["badge"]["xr"].isObject())
		m_badgeFrame = rect(json["badge"]["xr"]["frame"]);
	if (const auto *vents = json["vents"].getArray())
		for (const auto &r : *vents)
			m_vents.push_back(rect(r));
	if (const auto *ribs = json["ribs"].getArray())
		for (const auto &r : *ribs)
		{
			if (!isArray(r["y"], 2) || !isArray(r["x"], 2))
				continue;
			Rib rib{float(r["y"][0]), float(r["y"][1]), float(r["x"][0]), float(r["x"][1]), {}};
			if (const auto *br = r["breaks"].getArray())
				for (const auto &b : *br)
					if (isArray(b, 2))
						rib.breaks.push_back({float(b[0]), float(b[1])});
			m_ribs.push_back(rib);
		}
	static const struct {
		const char *id, *name;
		int key, led;
	} kButtons[] = {{"master", "MASTER", Board::kMaster, 0}, {"edit", "EDIT", Board::kEdit, 1}, {"enter", "ENTER", Board::kEnter, 2}, {"cursor", "CURSOR", Board::kCursor, -1}};
	if (const auto *buttons = json["buttons"].getArray())
		for (const auto &b : *buttons)
			for (const auto &k : kButtons)
				if (b["id"].toString() == k.id)
				{
					Button btn;
					btn.id = k.id;
					btn.name = k.name;
					btn.key = k.key;
					btn.box = rect(b);
					btn.round = b["shape"].toString().containsIgnoreCase("round") || b["shape"].toString().containsIgnoreCase("circ");
					btn.led = b.hasProperty("led") ? k.led : -1;
					btn.ledC = point(b["led"]["c"]);
					btn.ledD = num(b["led"]["d"], 3.0f);
					ledRects(b["led"], btn.ledWindow, btn.ledLens);
					const auto capKey = "button_" + btn.id;
					btn.cap = m_col.count(capKey) ? m_col[capKey] : col("button");
					m_buttons.push_back(btn);
				}
}

// Only what changed is drawn again: the LCD's glass when only its dots moved, the whole view when
// anything else the panel shows did. At rest nothing is.
void HardwareView::timerCallback()
{
	auto s = m_proc.panelState();
	// an LED that flashed between two frames shows for one
	const auto lit = m_proc.takeLedsLit();
	if (s.powered)
		s.leds |= lit;
	const Shown shown{s.powered, s.lcdOn, s.leds, s.viewingAngle, param("volume"), m_proc.romsLoaded()};
	const bool dots = std::memcmp(s.lcd, m_state.lcd, sizeof s.lcd) != 0;
	m_state = s;
	if (!(shown == m_shown))
	{
		m_shown = shown;
		repaint();
	}
	else if (dots)
		repaint(v(m_lcdBezel.isEmpty() ? m_lcdActive.expanded(3) : m_lcdBezel).getSmallestIntegerContainer().expanded(1));
}

float HardwareView::param(const char *id) const
{
	auto *p = m_proc.params().getParameter(id);
	return p != nullptr ? p->getValue() : 0.0f;
}

void HardwareView::setParam(const char *id, float value)
{
	if (auto *p = m_proc.params().getParameter(id))
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value));
}

// ===================================================================================== drawing

void HardwareView::drawLegend(juce::Graphics &g, const Legend &l)
{
	// the stand-in face set to the measured cap height and stretched to the measured width
	const auto box = v(l.box);
	auto font = proteusfonts::legend(box.getHeight());
	const float natural = juce::GlyphArrangement::getStringWidth(font, l.text);
	if (natural > 0)
		font = font.withHorizontalScale(box.getWidth() / natural);
	g.setColour(l.colour);
	g.setFont(font);
	g.drawSingleLineText(l.text, juce::roundToInt(box.getX()), juce::roundToInt(box.getBottom()));
}

void HardwareView::drawLcd(juce::Graphics &g)
{
	if (!m_lcdBezel.isEmpty())
	{
		g.setColour(col("lcd_bezel"));
		g.fillRect(v(m_lcdBezel));
	}
	const bool on = m_state.powered && m_state.lcdOn;
	const auto lit = m_col.count("lcd_lit") ? col("lcd_lit") : col("lcd_glass_unlit");
	g.setColour(m_state.powered ? lit : col("lcd_glass_unlit"));
	g.fillRect(v(m_lcdGlass.isEmpty() ? m_lcdActive.expanded(2.0f, 1.5f) : m_lcdGlass));
	if (!on || m_lcdActive.isEmpty())
		return;
	// VIEWING ANGLE (the latch's R-2R ladder into the module's contrast): -5, where the firmware's
	// Initialize leaves it, is the photographed ink (docs/panel.json); the steps fade or darken it
	const int angle = m_state.viewingAngle + 5;
	const float k0 = juce::jlimit(0.0f, 1.0f, 0.75f + float(angle) * 0.05f);
	const auto ink = lit.interpolatedWith(col("lcd_ink"), k0);
	const auto unlit = lit.interpolatedWith(col("lcd_ink"), juce::jlimit(0.0f, 0.3f, 0.07f + float(angle) * 0.01f));
	// 16 x 2 characters of 5 x 8 dots, drawn into an image at the screen's resolution and put down 1:1,
	// centred on the text's place with its corner on a whole screen pixel (common_gotchas.md, "Blurred
	// LCD dots", "Uneven LCD dots"), as machines/r100 draws its LCD. From 2 pixels a dot, where whole
	// ones keep a character's width within a pixel (3 x 4 at 2x), every dot is the same whole number
	// of pixels and every character the same whole number of pixels from the next, a pixel between
	// dots from 4 a dot. Otherwise (1.5 x 1.8 on a 1x screen, 1.9 at 1.25x, 2.3 at 1.5x) each dot
	// fills its cell by area, in the ink its dot and gap average to, from each character's corner on
	// a whole pixel: rounded on its own, a dot came out one pixel here and two there.
	const auto text = m_lcdActive;
	const auto glass = m_lcdGlass.isEmpty() ? m_lcdActive.expanded(2.0f, 1.5f) : m_lcdGlass;
	constexpr int kCols = 16;
	const auto dp = lcdDotPitch();
	const float pitch = m_cellW, linePitch = text.getHeight() - m_cellH; // 3.46 and 5.9 mm (docs/panel.json)
	const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
	const float k = kPxPerMm * s;                // screen pixels a millimetre
	const float fx = dp.x * k, fy = dp.y * k;    // screen pixels a dot, its gap included
	const bool area = juce::jmin(fx, fy) < 2 || std::abs(5 * (fx - std::round(fx))) > 1;
	int px = juce::jmax(1, juce::roundToInt(fx));
	const int py = juce::jmax(1, juce::roundToInt(fy));
	const auto advance = [&](int dot) { return juce::jmax(juce::roundToInt(pitch * k), 5 * dot + 1); };
	while (px > 1 && float((kCols - 1) * advance(px) + 5 * px) > glass.getWidth() * k)
		--px;
	const int ax = advance(px), ay = juce::jmax(juce::roundToInt(linePitch * k), 8 * py + 1);
	const int gap = juce::jmin(px, py) >= 4 ? 1 : 0; // at 3 the gap would take over half a dot: pale text
	const int w = area ? int(std::ceil(pitch * (kCols - 1) * k + 5 * fx)) : (kCols - 1) * ax + 5 * px;
	const int h = area ? int(std::ceil(linePitch * k + 8 * fy)) : ay + 8 * py;
	constexpr int kMargin = 2;
	juce::Image img(juce::Image::ARGB, w + 2 * kMargin, h + 2 * kMargin, true);
	juce::RectangleList<float> dots, blanks;
	for (int line = 0; line < 2; ++line)
		for (int i = 0; i < kCols; ++i)
		{
			const int ox = kMargin + (area ? juce::roundToInt(pitch * float(i) * k) : i * ax);
			const int oy = kMargin + (area ? juce::roundToInt(linePitch * float(line) * k) : line * ay);
			for (int y = 0; y < 8; ++y)
				for (int x = 0; x < 5; ++x)
				{
					const bool dot = (m_state.lcd[line][i][y] >> (4 - x)) & 1;
					(dot ? dots : blanks)
					    .addWithoutMerging(area ? juce::Rectangle<float>(float(ox) + fx * float(x), float(oy) + fy * float(y), fx, fy)
					                            : juce::Rectangle<int>(ox + x * px, oy + y * py, px - gap, py - gap).toFloat());
				}
		}
	{
		// a 0.55 x 0.65 mm dot in its 0.585 x 0.70 cell: by area, 0.87 of the way from the glass
		const float cover = area ? m_dotW / dp.x * (m_dotH / dp.y) : 1.0f;
		juce::Graphics ig(img);
		ig.setColour(lit.interpolatedWith(unlit, cover));
		ig.fillRectList(blanks);
		ig.setColour(lit.interpolatedWith(ink, cover));
		ig.fillRectList(dots);
	}
	const auto mid = v(text).getCentre() * s;
	const float x0 = std::round(mid.x - float(w) / 2) - kMargin, y0 = std::round(mid.y - float(h) / 2) - kMargin;
	const juce::Graphics::ScopedSaveState state(g);
	g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
	g.drawImageTransformed(img, juce::AffineTransform::translation(x0, y0).scaled(1.0f / s));
}

void HardwareView::drawLed(juce::Graphics &g, juce::Point<float> c, float d, juce::Rectangle<float> window, juce::Rectangle<float> lens,
                           bool on, const juce::String &colourKey)
{
	const auto lit = m_col.count(colourKey) ? col(colourKey) : col("led_on");
	if (!window.isEmpty())
	{
		// a rectangular window in the plate with the lens behind it
		g.setColour(col("plate").darker(0.7f));
		g.fillRect(v(window));
		g.setColour(on ? lit : col("led_off"));
		g.fillRect(v(lens));
		if (on)
		{
			g.setColour(lit.withAlpha(0.22f));
			g.fillRect(v(window.expanded(0.6f)));
		}
		return;
	}
	const auto r = v(juce::Rectangle<float>(d, d).withCentre(c));
	g.setColour(on ? lit : col("led_off"));
	g.fillEllipse(r);
	if (on)
	{
		g.setColour(lit.withAlpha(0.25f));
		g.fillEllipse(r.expanded(r.getWidth() * 0.35f));
	}
}

void HardwareView::drawButton(juce::Graphics &g, int i)
{
	const auto &b = m_buttons[size_t(i)];
	const auto r = v(b.box);
	const bool down = m_held.down(i);
	g.setColour(col("plate").darker(0.6f));
	if (b.round)
		g.fillEllipse(r.expanded(0.4f * kPxPerMm));
	else
		g.fillRoundedRectangle(r.expanded(0.4f * kPxPerMm), 0.6f * kPxPerMm);
	// a glossy black dome (the photos): lighter towards the top, a highlight up and to the left,
	// pressed in it sits lower and darker
	const auto cap = down ? b.cap.darker(0.3f) : b.cap;
	if (b.round)
	{
		g.setGradientFill(juce::ColourGradient(cap.brighter(0.25f), r.getCentreX(), r.getY(), cap.darker(0.4f), r.getCentreX(), r.getBottom(), false));
		g.fillEllipse(r);
		if (!down)
		{
			const auto hl = juce::Rectangle<float>(r.getWidth() * 0.42f, r.getHeight() * 0.26f).withCentre({r.getX() + r.getWidth() * 0.4f, r.getY() + r.getHeight() * 0.27f});
			g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.16f), hl.getCentreX(), hl.getCentreY(), juce::Colours::white.withAlpha(0.0f), hl.getRight(), hl.getBottom(), true));
			g.fillEllipse(hl);
		}
		g.setColour(juce::Colours::black.withAlpha(0.5f));
		g.drawEllipse(r.reduced(0.3f), 0.6f);
	}
	else
	{
		g.setColour(cap);
		g.fillRoundedRectangle(r, 0.5f * kPxPerMm);
	}
	if (m_hover.kind == HitKind::Button && m_hover.index == i)
	{
		g.setColour(juce::Colours::white.withAlpha(0.12f));
		if (b.round)
			g.fillEllipse(r);
		else
			g.fillRoundedRectangle(r, 0.5f * kPxPerMm);
	}
	if (b.led >= 0)
		drawLed(g, b.ledC, b.ledD, b.ledWindow, b.ledLens, m_state.powered && ((m_state.leds >> b.led) & 1), "led_" + b.id);
}

void HardwareView::drawKnob(juce::Graphics &g, juce::Point<float> c, float d, float capD, float wellD, float angle, bool index, bool hover)
{
	const auto pc = v(c);
	if (wellD > 0)
	{
		const float rw = wellD * kPxPerMm / 2;
		g.setColour(col("plate").darker(0.55f));
		g.fillEllipse(pc.x - rw, pc.y - rw, 2 * rw, 2 * rw);
	}
	const float r = d * kPxPerMm / 2, rc = capD * kPxPerMm / 2;
	// its shadow in the well, the light from above
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.fillEllipse(pc.x - r * 1.02f, pc.y - r * 1.02f + 0.5f * kPxPerMm, 2.04f * r, 2.04f * r);
	// the body: kKnobFacets flat facets (docs/panel.json, knobs), turning with the knob; each shaded
	// by how far it faces up, into the light
	const auto knob = col("knob");
	const auto corner = [&](int i) {
		const float a = angle + (float(i) + 0.5f) * 2 * kPi / float(kKnobFacets);
		return juce::Point<float>(pc.x + r * std::sin(a), pc.y - r * std::cos(a));
	};
	for (int i = 0; i < kKnobFacets; i++)
	{
		const float mid = angle + float(i + 1) * 2 * kPi / float(kKnobFacets);   // the facet's outward direction
		const float up = std::cos(mid);                                          // 1 facing up, -1 down
		juce::Path facet;
		facet.addTriangle(pc, corner(i), corner(i + 1));
		g.setColour(up > 0 ? knob.brighter(0.55f * up) : knob.darker(0.6f * -up));
		g.fillPath(facet);
		g.setColour(juce::Colours::black.withAlpha(0.5f));
		g.drawLine(juce::Line<float>(corner(i), corner(i + 1)), 0.6f);
	}
	// the face: flat, a little lighter towards the top, its rim catching the light above
	const juce::Rectangle<float> face(pc.x - rc, pc.y - rc, 2 * rc, 2 * rc);
	g.setGradientFill(juce::ColourGradient(knob.brighter(0.25f), pc.x, pc.y - rc, knob.darker(0.15f), pc.x, pc.y + rc, false));
	g.fillEllipse(face);
	g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.28f), pc.x, pc.y - rc, juce::Colours::black.withAlpha(0.4f), pc.x, pc.y + rc, false));
	g.drawEllipse(face.reduced(0.4f), 0.8f);
	if (hover)
	{
		g.setColour(juce::Colours::white.withAlpha(0.08f));
		g.fillEllipse(face);
	}
	if (index)
	{
		// VOLUME's index: a dot on the cap's face
		const float rd = m_volDotD * kPxPerMm / 2, rr = m_volDotR * kPxPerMm;
		g.setColour(col("knob_index"));
		g.fillEllipse(pc.x + rr * std::sin(angle) - rd, pc.y - rr * std::cos(angle) - rd, 2 * rd, 2 * rd);
	}
}

void HardwareView::drawRibs(juce::Graphics &g)
{
	// each moulded ridge: a dark line along its top, shading lighter downwards, a sharp highlight
	// along its bottom edge; broken where the LCD's window cuts through
	const auto plate = col("plate");
	for (const auto &rib : m_ribs)
	{
		std::vector<std::pair<float, float>> spans{{rib.x0, rib.x1}};
		for (const auto &[b0, b1] : rib.breaks)
		{
			std::vector<std::pair<float, float>> next;
			for (const auto &[a0, a1] : spans)
			{
				if (b1 <= a0 || b0 >= a1)
				{
					next.push_back({a0, a1});
					continue;
				}
				if (b0 > a0)
					next.push_back({a0, b0});
				if (b1 < a1)
					next.push_back({b1, a1});
			}
			spans = next;
		}
		for (const auto &[x0, x1] : spans)
		{
			const auto band = v(juce::Rectangle<float>(x0, rib.y0, x1 - x0, rib.y1 - rib.y0));
			g.setGradientFill(juce::ColourGradient(plate.darker(0.25f), band.getX(), band.getY(), plate.brighter(0.06f), band.getX(),
			                                       band.getBottom(), false));
			g.fillRect(band);
			g.setColour(plate.darker(0.6f));
			g.fillRect(band.withHeight(std::max(1.0f, 0.25f * kPxPerMm)));
			g.setColour(plate.brighter(0.45f));
			g.fillRect(band.withTop(band.getBottom() - std::max(1.0f, 0.2f * kPxPerMm)));
		}
	}
}

void HardwareView::drawPanel(juce::Graphics &g)
{
	g.setColour(col("ear"));
	for (const auto &e : m_ears)
		g.fillRect(v(e));
	g.setColour(col("plate"));
	g.fillRect(v(m_plate));
	drawRibs(g);
	g.setColour(m_col.count("slot") ? col("slot") : juce::Colour(0xff0a0a0a));
	for (const auto &s : m_slots)
		g.fillRoundedRectangle(v(s), s.getHeight() * kPxPerMm / 2);
	for (const auto &s : m_vents)
		g.fillRoundedRectangle(v(s), s.getHeight() * kPxPerMm / 2);
	if (!m_namePanel.isEmpty())
	{
		// the recessed strip behind the name, with a thin light lip along its top and bottom
		const auto np = v(m_namePanel);
		g.setColour(m_col.count("name_panel") ? col("name_panel") : col("plate").darker(0.2f));
		g.fillRect(np);
		g.setColour(col("plate").brighter(0.25f));
		g.fillRect(np.withHeight(std::max(1.0f, 0.2f * kPxPerMm)));
		g.fillRect(np.withTop(np.getBottom() - std::max(1.0f, 0.2f * kPxPerMm)));
	}
	if (!m_badgeFrame.isEmpty())
	{
		const auto bf = v(m_badgeFrame);
		g.setColour(m_col.count("xr_badge") ? col("xr_badge") : col("plate"));
		g.fillRect(bf);
		g.setColour(m_col.count("xr_frame") ? col("xr_frame") : col("legend"));
		g.drawRect(bf, std::max(1.0f, 0.25f * kPxPerMm));
	}
	g.setColour(col("legend"));
	for (const auto &r : m_rules)
		g.fillRect(v(r));
	for (const auto &t : m_texts)
		drawLegend(g, t);
	// the brand marks: the user's artwork only
	for (const auto &[mark, box] : m_logos)
		if (const auto *m = m_proc.artwork().find(mark); m != nullptr && m->picture != nullptr)
			m->picture->drawWithin(g, v(box));
	drawLcd(g);
	// VOLUME: 300 degrees, 7 to 5 o'clock
	drawKnob(g, m_volC, m_volD, m_volCapD, m_volWellD, (-150.0f + 300.0f * param("volume")) * kPi / 180.0f, true,
	         m_hover.kind == HitKind::Volume || m_drag.kind == HitKind::Volume);
	// DATA: plain flat face, no index
	drawKnob(g, m_dataC, m_dataD, m_dataCapD, m_dataWellD, m_dataAngle, false, m_hover.kind == HitKind::Data || m_drag.kind == HitKind::Data);
	for (int i = 0; i < int(m_buttons.size()); i++)
		drawButton(g, i);
	drawLed(g, m_midiC, m_midiD, m_midiWindow, m_midiLens, m_state.powered && (m_state.leds & 8), "led_midi");
	// POWER
	if (!m_power.isEmpty())
	{
		// a glossy black cylinder standing proud: push on, push off (pushed in when on)
		const auto pr = v(m_power);
		g.setColour(col("plate").darker(0.7f));
		g.fillEllipse(pr.expanded(0.5f * kPxPerMm));
		const auto cap = col("power_switch");
		g.setGradientFill(juce::ColourGradient(cap.brighter(m_state.powered ? 0.25f : 0.45f), pr.getCentreX(), pr.getY(),
		                                       cap.darker(0.3f), pr.getCentreX(), pr.getBottom(), false));
		g.fillEllipse(m_state.powered ? pr.reduced(0.3f * kPxPerMm) : pr);
		if (m_hover.kind == HitKind::Power)
		{
			g.setColour(juce::Colours::white.withAlpha(0.12f));
			g.fillEllipse(pr);
		}
	}
}

juce::String HardwareView::status() const
{
	if (!m_proc.romsLoaded())
		return "NO ROMS: the Proteus needs its program, wave and LCD font ROMs";
	if (!m_state.powered)
		return "POWER off";
	if (m_held.anyLatched())
		return pf::heldStatus(m_held.latchedNames([this](int i) { return m_buttons[size_t(i)].name; }));
	return {};
}

void HardwareView::drawBar(juce::Graphics &g)
{
	pf::drawBarBackground(g, m_bar);
	pf::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() ? pf::col::accent : pf::col::status);
	pf::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == pf::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && !m_help)
		pf::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

void HardwareView::paint(juce::Graphics &g)
{
	g.fillAll(juce::Colour(0xff151617));
	drawPanel(g);
	drawBar(g);
	const auto panel = getLocalBounds().toFloat().withTrimmedBottom(float(kBarHeight));
	if (m_help)
	{
		const auto lines = pf::byPlace({
		    "M  E  Return                 MASTER, EDIT, ENTER",
		    "Left / Right                 CURSOR",
		    "Up / Down, Page Up / Down    DATA, a detent up / down",
		    "DATA: drag up or down (shift for fine), or the mouse wheel",
		    "VOLUME: drag up and down, shift for fine, double-click for the default, or the mouse wheel",
		    "POWER: click to switch on or off",
		    "Diagnostics: hold MASTER and EDIT at power-on (right-click latches a key)",
		});
		pf::drawHelp(g, getLocalBounds().toFloat(), "PROTEUS/1 XR", lines, barMono());
		return;
	}
	if (m_hover.kind != HitKind::None && m_drag.kind == HitKind::None)
		pf::drawTooltip(g, tipFor(m_hover), getMouseXYRelative().toFloat(), panel, barMono());
}

// ================================================================================== the mouse

HardwareView::Hit HardwareView::hitAt(juce::Point<float> px) const
{
	if (px.y >= float(kPanelHeight))
		return {};
	const auto mm = px / kPxPerMm;
	for (int i = 0; i < int(m_buttons.size()); i++)
		if (m_buttons[size_t(i)].box.expanded(0.8f).contains(mm))
			return {HitKind::Button, i};
	if (mm.getDistanceFrom(m_dataC) <= m_dataD / 2 + 0.5f)
		return {HitKind::Data, 0};
	if (mm.getDistanceFrom(m_volC) <= m_volD / 2 + 0.5f)
		return {HitKind::Volume, 0};
	if (m_power.expanded(1.0f).contains(mm))
		return {HitKind::Power, 0};
	return {};
}

juce::String HardwareView::tipFor(const Hit &h) const
{
	switch (h.kind)
	{
	case HitKind::Button: return m_buttons[size_t(h.index)].name;
	case HitKind::Data: return "DATA: drag up or down, or the wheel";
	case HitKind::Volume:
		if (auto *p = m_proc.params().getParameter("volume"))
			return "VOLUME  " + p->getCurrentValueAsText();
		return "VOLUME";
	case HitKind::Power: return m_state.powered ? "POWER: on (click to switch off)" : "POWER: off (click to switch on)";
	case HitKind::None: break;
	}
	return {};
}

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	const auto h = hitAt(e.position);
	const int bar = e.position.y >= float(kPanelHeight) ? m_bar.hit(e.position) : -1;
	if (h.kind != m_hover.kind || h.index != m_hover.index || bar != m_hoverBar)
	{
		m_hover = h;
		m_hoverBar = bar;
		repaint();
	}
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hover = {};
	m_hoverBar = -1;
	repaint();
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	grabKeyboardFocus();
	if (m_help)
	{
		m_help = false;
		repaint();
		return;
	}
	if (e.position.y >= float(kPanelHeight))
	{
		if (m_bar.hit(e.position) == pf::Bar::kHelp)
			m_help = true;
		repaint();
		return;
	}
	const auto h = hitAt(e.position);
	m_drag = {};
	switch (h.kind)
	{
	case HitKind::Button:
		if (m_held.mouseDown(h.index, e.mods))
			m_mouseButton = h.index;
		break;
	case HitKind::Data:
		m_drag = h;
		m_dragStartY = e.position.y;
		m_dataRemainder = 0;
		break;
	case HitKind::Volume:
		m_drag = h;
		m_dragStartY = e.position.y;
		m_dragStartValue = param("volume");
		break;
	case HitKind::Power: m_proc.setPower(!m_proc.powered()); break;
	case HitKind::None: break;
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_drag.kind == HitKind::Data)
	{
		// a detent every 6 px of drag, up to turn it up (24 px with shift), as the other machines'
		// encoders; quick detents speed the firmware up as the knob does
		m_dataRemainder += (m_dragStartY - e.position.y) / (e.mods.isShiftDown() ? 24.0f : 6.0f);
		m_dragStartY = e.position.y;
		while (std::abs(m_dataRemainder) >= 1.0f)
		{
			const int dir = m_dataRemainder > 0 ? 1 : -1;
			m_proc.turnKnob(dir);
			m_dataAngle += float(dir) * 2 * kPi / float(kDetentsPerTurn);
			m_dataRemainder -= float(dir);
		}
		repaint();
	}
	else if (m_drag.kind == HitKind::Volume)
	{
		const float travel = 120.0f;   // px for the whole turn
		const float scale = e.mods.isShiftDown() ? 0.1f : 1.0f;
		setParam("volume", m_dragStartValue + (m_dragStartY - e.position.y) / travel * scale);
		repaint();
	}
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_mouseButton >= 0)
		m_held.mouseUp(m_mouseButton);
	m_mouseButton = -1;
	m_drag = {};
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	if (hitAt(e.position).kind == HitKind::Volume)
		if (auto *p = m_proc.params().getParameter("volume"))
			p->setValueNotifyingHost(p->getDefaultValue());
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	const auto h = hitAt(e.position);
	const float dy = w.isReversed ? -w.deltaY : w.deltaY;
	if (h.kind == HitKind::Data && dy != 0)
	{
		m_proc.turnKnob(dy > 0 ? 1 : -1);
		m_dataAngle += (dy > 0 ? 1.0f : -1.0f) * 2 * kPi / float(kDetentsPerTurn);
		repaint();
	}
	else if (h.kind == HitKind::Volume)
		setParam("volume", param("volume") + dy * (e.mods.isShiftDown() ? 0.01f : 0.05f));
}

// =============================================================================== the computer keys

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	switch (pf::commonKey(k))
	{
	case pf::Common::Help: m_help = !m_help; repaint(); return true;
	case pf::Common::Escape:
		m_help = false;
		m_held.releaseAll(true);
		repaint();
		return true;
	case pf::Common::None: break;
	}
	auto press = [&](const char *id) {
		for (int i = 0; i < int(m_buttons.size()); i++)
			if (m_buttons[size_t(i)].id == id)
			{
				m_held.keyDown(k.getKeyCode(), i);
				repaint();
				return true;
			}
		return false;
	};
	auto turn = [&](int d) {
		m_proc.turnKnob(d);
		m_dataAngle += float(d) * 2 * kPi / float(kDetentsPerTurn);
		repaint();
		return true;
	};
	const int code = k.getKeyCode();
	if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
		return press("cursor");
	if (code == juce::KeyPress::upKey || code == juce::KeyPress::pageUpKey)
		return turn(1);
	if (code == juce::KeyPress::downKey || code == juce::KeyPress::pageDownKey)
		return turn(-1);
	if (code == juce::KeyPress::returnKey)
		return press("enter");
	// by place, as on a US keyboard (host/KeyPlace.h): M and E where a US keyboard has them
	switch (pf::usKey(k))
	{
	case 'm': return press("master");
	case 'e': return press("edit");
	default: break;
	}
	return false;
}

bool HardwareView::keyStateChanged(bool)
{
	if (m_held.keysChanged())
	{
		repaint();
		return true;
	}
	return false;
}

void HardwareView::focusLost(FocusChangeType)
{
	m_held.focusLost();
	repaint();
}

} // namespace proteus
