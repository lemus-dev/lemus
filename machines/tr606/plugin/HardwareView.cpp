#include "HardwareView.h"
#include "Fonts.h"

#include <TR606Panel.h>

#include <algorithm>
#include <cmath>

namespace tr606 {

namespace {
const lemus::panel::Mono kMono = [](float size, int weight) { return fonts::mono(size, fonts::Weight(weight)); };
constexpr float kPi = juce::MathConstants<float>::pi;

const juce::var &panelJson()
{
	static const juce::var json = juce::JSON::parse(juce::String::fromUTF8(TR606Panel::panel_json, TR606Panel::panel_jsonSize));
	return json;
}

juce::Colour colourOf(const juce::var &key, juce::Colour fallback = juce::Colours::magenta)
{
	if (!key.isString())
		return fallback;
	const auto c = panelJson()["colours"][juce::Identifier(key.toString())];
	if (!c.isObject())
		return fallback;
	return juce::Colour::fromString("ff" + c["hex"].toString().removeCharacters("#"));
}

float num(const juce::var &v, float fallback = 0)
{
	return v.isDouble() || v.isInt() || v.isInt64() ? float(double(v)) : fallback;
}

juce::Point<float> pointOf(const juce::var &p)
{
	return {num(p[0]), num(p[1])};
}

juce::Rectangle<float> rectOf(const juce::var &b)
{
	return {num(b[0]), num(b[1]), num(b[2]) - num(b[0]), num(b[3]) - num(b[1])};
}

juce::Path polygon(const juce::var &points, bool closed)
{
	juce::Path p;
	if (auto *a = points.getArray())
		for (int i = 0; i < a->size(); ++i) {
			const auto q = pointOf((*a)[i]);
			if (i == 0)
				p.startNewSubPath(q);
			else
				p.lineTo(q);
		}
	if (closed)
		p.closeSubPath();
	return p;
}

void fillCircle(juce::Graphics &g, juce::Point<float> c, float r)
{
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
}

// Panel legends: Helvetica's cap height is about 0.717 of the font height, Times' 0.662. The
// italic serif capitals (D.C., D.S.) and the roman numerals (I, II) are a Times.
juce::Font legendFont(const juce::String &spec, float capH)
{
	const bool bold = spec.containsIgnoreCase("bold");
	if (spec.containsIgnoreCase("serif")) {
		const int style = (bold ? juce::Font::bold : 0) | (spec.containsIgnoreCase("italic") ? juce::Font::italic : 0);
		return juce::Font(juce::FontOptions("Times New Roman", capH / 0.662f, style));
	}
	const bool regular = spec.containsIgnoreCase("regular");
	juce::FontOptions o("Helvetica Neue", capH / 0.717f, bold ? juce::Font::bold : juce::Font::plain);
	if (!bold && !regular)
		o = o.withStyle("Medium");
	return juce::Font(o);
}

enum class Fit { None, Both, Shrink };

// Text as glyph paths, its ink centred in box, squeezed or stretched a little to the measured
// width (the panel's text boxes are ink boxes). Open letters (LAST STEP) are stroked.
void drawLegend(juce::Graphics &g, const juce::String &text, juce::Rectangle<float> box, const juce::Font &font, juce::Colour c,
                Fit fit, float outline = 0)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto bb = p.getBounds();
	if (bb.isEmpty())
		return;
	const float ratio = box.getWidth() / bb.getWidth();
	const float sx = fit == Fit::Both ? juce::jlimit(0.75f, 1.3f, ratio) : fit == Fit::Shrink ? juce::jlimit(0.6f, 1.0f, ratio) : 1.0f;
	p.applyTransform(juce::AffineTransform::translation(-bb.getCentreX(), -bb.getCentreY()).scaled(sx, 1.0f).translated(box.getCentre()));
	g.setColour(c);
	if (outline > 0)
		g.strokePath(p, juce::PathStrokeType(outline, juce::PathStrokeType::mitered));
	else
		g.fillPath(p);
}

// Full and small capitals on one baseline (the level labels: the code letters full height),
// stretched to the measured ink width.
void drawSpans(juce::Graphics &g, const juce::var &v, juce::Rectangle<float> box, juce::Colour c)
{
	auto *spans = v["spans"].getArray();
	if (spans == nullptr)
		return;
	const auto spec = v["font"].toString();
	const float big = num(v["cap_h_large"], box.getHeight()), small = num(v["cap_h_small"], box.getHeight() * 0.64f);
	juce::Path p;
	float x = 0;
	for (const auto &s : *spans) {
		juce::GlyphArrangement ga;
		ga.addLineOfText(legendFont(spec, s["size"].toString() == "large" ? big : small), s["text"].toString(), x, 0);
		juce::Path sp;
		ga.createPath(sp);
		p.addPath(sp);
		x = ga.getBoundingBox(0, -1, true).getRight() + 0.12f;
	}
	const auto bb = p.getBounds();
	if (bb.isEmpty())
		return;
	const float sx = juce::jlimit(0.7f, 1.3f, box.getWidth() / bb.getWidth());
	p.applyTransform(juce::AffineTransform::translation(-bb.getX(), 0).scaled(sx, 1).translated(box.getX(), num(v["baseline_y"], box.getBottom())));
	g.setColour(c);
	g.fillPath(p);
}

// An eighth or quarter note: head centre, stem up of height h.
void noteGlyph(juce::Graphics &g, juce::Point<float> head, float h, bool flag)
{
	const float hw = h * 0.21f, hh = h * 0.15f;
	juce::Path p;
	p.addEllipse(-hw, -hh, 2 * hw, 2 * hh);
	p.applyTransform(juce::AffineTransform::rotation(-0.35f).translated(head));
	const float sx = head.x + hw * 0.9f;
	p.addRectangle(sx - h * 0.035f, head.y - h, h * 0.07f, h);
	if (flag) {
		juce::Path f;
		const float fy = head.y - h;
		f.startNewSubPath(sx, fy);
		f.cubicTo(sx + h * 0.08f, fy + h * 0.15f, sx + h * 0.33f, fy + h * 0.22f, sx + h * 0.22f, fy + h * 0.47f);
		f.cubicTo(sx + h * 0.27f, fy + h * 0.27f, sx + h * 0.06f, fy + h * 0.22f, sx, fy + h * 0.16f);
		f.closeSubPath();
		p.addPath(f);
	}
	g.fillPath(p);
}

// The segno (over PATTERN GROUP): a slanted S, the stroke through it and a dot either side.
void segno(juce::Graphics &g, juce::Rectangle<float> b)
{
	const float h = b.getHeight(), cx = b.getCentreX(), cy = b.getCentreY();
	juce::GlyphArrangement ga;
	ga.addLineOfText(juce::Font(juce::FontOptions("Times New Roman", h * 1.2f, juce::Font::bold)), "S", 0, 0);
	juce::Path s;
	ga.createPath(s);
	const auto bb = s.getBounds();
	if (bb.isEmpty())
		return;
	const float k = h * 0.88f / bb.getHeight();
	s.applyTransform(juce::AffineTransform::translation(-bb.getCentreX(), -bb.getCentreY()).scaled(k).sheared(-0.18f, 0).translated(cx, cy));
	g.fillPath(s);
	g.drawLine(cx - h * 0.34f, cy + h * 0.44f, cx + h * 0.34f, cy - h * 0.44f, h * 0.075f);
	const float d = h * 0.17f;
	g.fillEllipse(cx - h * 0.4f - d / 2, cy + h * 0.06f - d / 2, d, d);
	g.fillEllipse(cx + h * 0.4f - d / 2, cy - h * 0.06f - d / 2, d, d);
}

// A tag that runs into an arrow pointing right (BAR filled, LAST STEP as an outline): the box to
// body_x1, a neck, the head to tip_x. Box and head are the bbox's height, the neck about a third.
juce::Path arrowTag(juce::Rectangle<float> b, const juce::var &arrow)
{
	const float x0 = b.getX(), y0 = b.getY(), y1 = b.getBottom(), yc = b.getCentreY(), h = b.getHeight();
	const float bx = num(arrow["body_x1"], b.getRight() - h), tip = num(arrow["tip_x"], b.getRight());
	const float hx = bx + (tip - bx) * 0.28f, neck = h * 0.18f, head = h * 0.46f;
	juce::Path p;
	p.startNewSubPath(x0, y0);
	p.lineTo(bx, y0);
	p.lineTo(bx, yc - neck);
	p.lineTo(hx, yc - neck);
	p.lineTo(hx, yc - head);
	p.lineTo(tip, yc);
	p.lineTo(hx, yc + head);
	p.lineTo(hx, yc + neck);
	p.lineTo(bx, yc + neck);
	p.lineTo(bx, y1);
	p.lineTo(x0, y1);
	p.closeSubPath();
	return p;
}

juce::Point<float> polar(juce::Point<float> c, float r, float a) { return {c.x + r * std::sin(a), c.y - r * std::cos(a)}; }

// A chrome knob from above (N-195 levels, N-194 TEMPO and VOLUME): the panel hole's dark collar,
// the chrome flange in it, the knurled skirt, and the flat satin top with its index (panel.json's
// "pointers" by knob style: where it runs from and to, in mm from the centre).
void chromeKnob(juce::Graphics &g, const juce::var &v, juce::Point<float> c, float angle, bool hover)
{
	const auto chrome = colourOf(v["colour"], juce::Colour(0xffbfc2c2)), top = colourOf(v["cap_colour"], juce::Colour(0xffd4d6d4));
	const float collarR = num(v["collar_d"], 16) / 2, r = num(v["knob_d"], 12) / 2, cr = num(v["cap_d"], 9) / 2;
	g.setColour(colourOf(v["collar_colour"], juce::Colour(0xff4a4a46)));
	fillCircle(g, c, collarR);
	const float fr = collarR - 0.6f; // the flange
	juce::ColourGradient flange(chrome.brighter(0.2f), c.x - fr, c.y - fr, chrome.darker(0.45f), c.x + fr, c.y + fr, false);
	g.setGradientFill(flange);
	fillCircle(g, c, fr);
	g.setColour(juce::Colours::black.withAlpha(0.4f)); // the skirt's shadow on it
	fillCircle(g, c.translated(0.35f, 0.55f), r + 0.15f);
	juce::ColourGradient skirt(chrome.brighter(0.02f), c.x - r, c.y - r, chrome.darker(0.6f), c.x + r, c.y + r, false);
	g.setGradientFill(skirt);
	fillCircle(g, c, r);
	const int ridges = int(r * 9);
	for (int i = 0; i < ridges; ++i) { // the knurl
		const float a = 2 * kPi * float(i) / float(ridges);
		g.setColour(i % 2 == 0 ? juce::Colours::white.withAlpha(0.16f) : juce::Colours::black.withAlpha(0.22f));
		g.drawLine({polar(c, cr + 0.1f, a), polar(c, r - 0.1f, a)}, 0.17f);
	}
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.drawEllipse(c.x - r, c.y - r, 2 * r, 2 * r, 0.15f);
	juce::ColourGradient face(top.brighter(0.12f), c.x - cr, c.y - cr, top.darker(0.14f), c.x + cr, c.y + cr, false);
	g.setGradientFill(face);
	fillCircle(g, c, cr);
	g.setColour(juce::Colours::black.withAlpha(0.3f));
	g.drawEllipse(c.x - cr, c.y - cr, 2 * cr, 2 * cr, 0.12f);
	const auto spec = panelJson()["pointers"][juce::Identifier(v["knob_style"].toString().isEmpty() ? "n195" : v["knob_style"].toString())];
	g.setColour(colourOf(v["pointer_colour"], juce::Colour(0xff2a2a28)));
	g.drawLine({polar(c, num(spec["r_inner"], cr * 0.6f), angle), polar(c, num(spec["r_outer"], cr), angle)}, num(spec["w"], 0.6f));
	if (hover) {
		g.setColour(juce::Colours::white.withAlpha(0.12f));
		fillCircle(g, c, r);
	}
}

// The N-198 bar knob (TRACK/INSTRUMENT, MODE) from above: the collar, a chrome rim round the
// polished dome, the raised bar across it along the pointer, and at the pointer end the bar's
// notch and the index line out to the rim.
void barKnob(juce::Graphics &g, const juce::var &v, juce::Point<float> c, float angle, bool hover)
{
	const auto chrome = colourOf(v["colour"], juce::Colour(0xffbfc2c2));
	const float collarR = num(v["collar_d"], 22) / 2, r = num(v["knob_d"], 20) / 2;
	g.setColour(colourOf(v["collar_colour"], juce::Colour(0xff4a4a46)));
	fillCircle(g, c, collarR);
	g.setColour(juce::Colours::black.withAlpha(0.4f));
	fillCircle(g, c.translated(0.35f, 0.55f), r);
	juce::ColourGradient rim(chrome.brighter(0.15f), c.x - r, c.y - r, chrome.darker(0.5f), c.x + r, c.y + r, false);
	g.setGradientFill(rim);
	fillCircle(g, c, r);
	const float dr = r - 1.1f; // the dome, mirroring the room: dark, with a soft light band
	juce::ColourGradient dome(juce::Colour(0xff8c8e8c), c.x - dr * 0.7f, c.y - dr, juce::Colour(0xff3a3b3a), c.x + dr * 0.3f, c.y + dr * 0.4f, false);
	dome.addColour(0.75, juce::Colour(0xff4a4b4a));
	g.setGradientFill(dome);
	fillCircle(g, c, dr);
	juce::ColourGradient band(juce::Colours::white.withAlpha(0.0f), c.x, c.y + dr * 0.2f, juce::Colours::white.withAlpha(0.16f), c.x, c.y + dr, false);
	g.setGradientFill(band);
	fillCircle(g, c, dr);

	const auto bar = v["bar"];
	const float l = num(bar["l"], 13.8f), w = num(bar["w"], 6.9f);
	const auto barColour = colourOf(bar["colour"], juce::Colour(0xffe0e3e4));
	const auto turn = juce::AffineTransform::rotation(angle, c.x, c.y);
	const juce::Rectangle<float> body(c.x - w / 2, c.y - l / 2, w, l); // pointing up before the turn
	juce::Path shape;
	shape.addRoundedRectangle(body, 0.35f);
	// the notch in the pointer end
	juce::Path notch;
	notch.addRectangle(c.x - 0.7f, body.getY() - 0.1f, 1.4f, 0.9f);
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.fillPath(shape, turn.translated(0.45f, 0.7f));
	g.setGradientFill(juce::ColourGradient(barColour.brighter(0.08f), polar(c, w / 2, angle - kPi / 2), barColour.darker(0.2f), polar(c, w / 2, angle + kPi / 2), false));
	g.fillPath(shape, turn);
	juce::Path edge; // the raised bar's sides catching the light
	edge.addRoundedRectangle(body.reduced(0.45f), 0.25f);
	g.setColour(juce::Colours::white.withAlpha(0.35f));
	g.strokePath(edge, juce::PathStrokeType(0.12f), turn);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.strokePath(shape, juce::PathStrokeType(0.15f), turn);
	g.setColour(juce::Colour(0xff2a2a28));
	g.fillPath(notch, turn);
	g.drawLine({polar(c, l / 2 - 0.2f, angle), polar(c, r - 0.25f, angle)}, 0.35f);
	if (hover) {
		g.setColour(juce::Colours::white.withAlpha(0.12f));
		fillCircle(g, c, r);
	}
}

// panel.json names its logo slots by artwork place; the artwork's marks go by tr606.cpp's ids.
const char *markOfPlace(const juce::String &place)
{
	if (place == "maker")
		return "roland";
	if (place == "name")
		return "drumatix";
	if (place == "model")
		return "tr606";
	if (place == "tagline")
		return "computer_controlled";
	return "";
}
} // namespace

// ====================================================================== the panel

const std::vector<HardwareView::Element> &HardwareView::elements()
{
	static const std::vector<Element> list = [] {
		std::vector<Element> out;
		if (auto *a = panelJson()["elements"].getArray())
			for (const auto &v : *a) {
				Element e;
				e.type = v["type"].toString();
				e.id = v["id"].toString();
				e.param = v.hasProperty("param") ? v["param"].toString() : v["param_hint"].toString();
				e.label = v["label"].toString();
				e.box = rectOf(v["bbox"]);
				e.centre = {num(v["x"], e.box.getCentreX()), num(v["y"], e.box.getCentreY())};
				e.v = v;
				out.push_back(e);
			}
		return out;
	}();
	return list;
}

HardwareView::HardwareView(TR606Processor &p) : m_proc(p)
{
	setSize(kWidth, kHeight);
	setWantsKeyboardFocus(true);
	setOpaque(true);
	// The brand marks come from the user's artwork (a file per place, or a tr606.svg pack); without
	// it the panel has none.
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_held.reset(elements().size(), [this](int el, bool down) {
		const int k = keyOf(elements()[size_t(el)]);
		if (k >= 0)
			m_proc.setKey(k, down);
		repaint();
	});
	if (!TR606Processor::standaloneApp() || p.romLoaded()) // (the app has no transport to follow, and without the ROM no pattern can play)
		m_barSync = m_bar.add(lemus::panel::Bar::kSyncList, lemus::panel::syncTip("the 606", "run from the DAW's transport (DIN sync)", TR606Processor::standaloneApp()));
	m_barService = m_bar.add(lemus::panel::Bar::kService);
	m_svc = p.service();
	m_snap = p.snapshot();
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	releaseAllKeys();
}

const lemus::Mark *HardwareView::markAt(const juce::String &place) const
{
	auto it = m_logos.find(markOfPlace(place));
	if (it == m_logos.end())
		it = m_logos.find(place);
	return it != m_logos.end() ? &it->second : nullptr;
}

// ====================================================================== parameters

float HardwareView::paramValue(const juce::String &id) const
{
	if (auto *p = m_proc.params().getParameter(id))
		return p->getValue();
	return 0;
}

void HardwareView::setParamValue(const juce::String &id, float v)
{
	if (auto *p = m_proc.params().getParameter(id))
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
}

int HardwareView::choiceCount(const juce::String &id) const
{
	if (auto *c = dynamic_cast<juce::AudioParameterChoice *>(m_proc.params().getParameter(id)))
		return c->choices.size();
	return 2;
}

int HardwareView::choiceIndex(const juce::String &id) const
{
	if (auto *c = dynamic_cast<juce::AudioParameterChoice *>(m_proc.params().getParameter(id)))
		return c->getIndex();
	return paramValue(id) > 0.5f ? 1 : 0;
}

void HardwareView::setChoice(const juce::String &id, int index)
{
	if (auto *c = dynamic_cast<juce::AudioParameterChoice *>(m_proc.params().getParameter(id))) {
		index = juce::jlimit(0, c->choices.size() - 1, index);
		if (index != c->getIndex())
			c->setValueNotifyingHost(c->convertTo0to1(float(index)));
	}
}

juce::String HardwareView::tipText(const Element &e) const
{
	auto *p = m_proc.params().getParameter(e.param);
	if (p == nullptr)
		return {};
	if (e.param == "volume" && !m_proc.powered())
		return p->getName(40) + "  OFF";
	return p->getName(40) + "  " + p->getCurrentValueAsText();
}

float HardwareView::knobValue(const Element &e) const
{
	if (e.param == "volume" && !m_proc.powered())
		return 0;
	return paramValue(e.param);
}

void HardwareView::setKnob(const Element &e, float v)
{
	v = juce::jlimit(0.0f, 1.0f, v);
	setParamValue(e.param, v); // VOLUME at 0 is the POWER switch's OFF (TR606Processor::powered)
}

int HardwareView::slidePosition(const Element &e) const
{
	const int index = choiceIndex(e.param);
	if (auto *pos = e.v["positions"].getArray())
		for (int k = 0; k < pos->size(); ++k)
			if (int(num((*pos)[k]["value"])) - 1 == index)
				return k;
	return 0;
}

void HardwareView::setSlidePosition(const Element &e, int position)
{
	if (auto *pos = e.v["positions"].getArray())
		if (position >= 0 && position < pos->size())
			setChoice(e.param, int(num((*pos)[position]["value"], 1)) - 1);
}

int HardwareView::slideNearest(const Element &e, juce::Point<float> mm) const
{
	int best = 0;
	float bestD = 1e9f;
	if (auto *pos = e.v["positions"].getArray())
		for (int k = 0; k < pos->size(); ++k) {
			const float d = std::abs(mm.y - (e.centre.y + num((*pos)[k]["offset"])));
			if (d < bestD)
				bestD = d, best = k;
		}
	return best;
}

int HardwareView::keyOf(const Element &e) const
{
	if (e.type != "key")
		return -1;
	if (e.param.startsWith("step"))
		return TR606Processor::Step1 + juce::jlimit(1, 16, e.param.substring(4).getIntValue()) - 1;
	if (e.param == "clear")
		return TR606Processor::Clear;
	if (e.param == "function")
		return TR606Processor::Function;
	if (e.param == "pattern_group")
		return TR606Processor::Group;
	if (e.param == "tap")
		return TR606Processor::Tap;
	if (e.param == "run_stop")
		return TR606Processor::RunStop;
	return -1;
}

void HardwareView::releaseAllKeys()
{
	m_held.releaseAll(true);
}

float HardwareView::ledLevel(const Element &e) const
{
	if (e.id.startsWith("led_step_"))
		return m_snap.steps[size_t(juce::jlimit(1, 16, e.id.substring(9).getIntValue()) - 1)];
	if (e.id == "led_group_1")
		return m_snap.groups[0];
	if (e.id == "led_group_2")
		return m_snap.groups[1];
	if (e.id == "led_run")
		return m_snap.run;
	return 0;
}

void HardwareView::timerCallback()
{
	// Repaint only what changed, so an open window at rest draws nothing (it drew the whole panel 30
	// times a second: GitHub #9). An LED (past 1/32 of full, or its glow) and the bar on their own;
	// the whole view when POWER, the ROM, a parameter or SERVICE's trimmers change.
	auto s = m_proc.snapshot();
	const auto svc = m_proc.service();
	// SERVICE's settings as the processor has them (a session loaded, Reset), unless being dragged
	const bool dragging = m_drag.kind == HitKind::TrimRow || m_drag.kind == HitKind::Trimmer;
	const bool trims = !dragging && svc.trims != m_svc.trims;
	if (!dragging)
		m_svc = svc;
	const bool rom = m_proc.romLoaded();
	bool all = !m_shownAny || s.power != m_snap.power || rom != m_shownRom || trims;
	const auto &ps = m_proc.getParameters();
	m_shownParams.resize(size_t(ps.size()), -1.0f);
	for (int i = 0; i < ps.size(); ++i) {
		const float v = ps[i]->getValue();
		all = all || v != m_shownParams[size_t(i)];
		m_shownParams[size_t(i)] = v;
	}
	std::vector<juce::Rectangle<int>> leds;
	auto led = [&](float &now, float was, const Element &e) {
		if (all || std::abs(now - was) > 1.0f / 32 || (now > 0.02f) != (was > 0.02f)) {
			const float d = num(e.v["d"], 3) * 3.4f;
			leds.push_back((juce::Rectangle<float>(d, d).withCentre(e.centre) * kPxPerMm).expanded(2.0f).getSmallestIntegerContainer());
		} else {
			now = was; // drawn as it was
		}
	};
	for (const auto &e : elements()) {
		if (e.type != "led")
			continue;
		if (e.id.startsWith("led_step_")) {
			const auto i = size_t(juce::jlimit(1, 16, e.id.substring(9).getIntValue()) - 1);
			led(s.steps[i], m_snap.steps[i], e);
		} else if (e.id == "led_group_1") {
			led(s.groups[0], m_snap.groups[0], e);
		} else if (e.id == "led_group_2") {
			led(s.groups[1], m_snap.groups[1], e);
		} else if (e.id == "led_run") {
			led(s.run, m_snap.run, e);
		}
	}
	m_snap = s;
	juce::String status, voices;
	barTexts(status, voices);
	const bool bar = status != m_shownStatus || voices != m_shownVoices;
	m_shownStatus = status;
	m_shownVoices = voices;
	m_shownAny = true;
	m_shownRom = rom;
	if (all) {
		repaint();
		return;
	}
	if (!m_service)
		for (const auto &r : leds)
			repaint(r);
	if (bar)
		repaint(0, kPanelHeight, kWidth, kBarHeight);
}

juce::Point<float> HardwareView::mmAt(juce::Point<float> px) const
{
	return m_service ? px.transformedBy(underside().inverted()) : px / kPxPerMm;
}

// ====================================================================== static artwork

void HardwareView::drawStaticElement(juce::Graphics &g, const Element &e)
{
	const auto &v = e.v;
	const auto colour = colourOf(v["colour"]);
	if (e.type == "case" || e.type == "region" || e.type == "fill") {
		g.setColour(colour);
		if (v["points"].isArray()) {
			auto p = polygon(v["points"], true);
			if (num(v["corner_r"]) > 0)
				p = p.createPathWithRoundedCorners(num(v["corner_r"]));
			g.fillPath(p);
		} else {
			g.fillRoundedRectangle(e.box, num(v["corner_r"]));
		}
	} else if (e.type == "line") {
		if (bool(v["with_logo"]) && markAt("tagline") == nullptr)
			return; // the rule over "Computer Controlled" goes with it
		auto p = polygon(v["points"], bool(v["closed"]));
		g.setColour(colour);
		g.strokePath(p, juce::PathStrokeType(num(v["stroke"], 0.4f), juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
	} else if (e.type == "outline_box") {
		const float s = num(v["stroke"], 0.4f);
		g.setColour(colour);
		if (v["arrow"].isObject()) // LAST STEP: the keyline runs into an open arrow, the letters open too
			g.strokePath(arrowTag(e.box.reduced(s / 2), v["arrow"]), juce::PathStrokeType(s, juce::PathStrokeType::mitered));
		else
			g.drawRoundedRectangle(e.box.reduced(s / 2), num(v["corner_r"]), s);
		if (v["text_bbox"].isArray()) {
			const auto tb = rectOf(v["text_bbox"]);
			const auto spec = v["font"].toString();
			drawLegend(g, v.hasProperty("text") ? v["text"].toString() : e.label, tb, legendFont(spec, tb.getHeight()), colour, Fit::Both,
			           spec.containsIgnoreCase("outline") ? 0.1f : 0.0f);
		}
	} else if (e.type == "label_box") {
		g.setColour(colour);
		if (v["arrow"].isObject())
			g.fillPath(arrowTag(e.box, v["arrow"]));
		else
			g.fillRoundedRectangle(e.box, num(v["corner_r"]));
		const auto tc = colourOf(v["text_colour"], juce::Colours::white);
		const bool hasTextBox = v["text_bbox"].isArray();
		const auto textBox = hasTextBox ? rectOf(v["text_bbox"]) : e.box.reduced(e.box.getWidth() * 0.1f, 0);
		if (e.label == "/") { // the number bar's two slashes: a stroke from lower left to upper right
			const auto b = e.box.reduced(e.box.getWidth() * 0.2f, e.box.getHeight() * 0.22f);
			g.setColour(tc);
			g.drawLine(b.getX(), b.getBottom(), b.getRight(), b.getY(), 0.42f);
		} else {
			const float capH = num(v["cap_h"], textBox.getHeight() * 0.7f);
			drawLegend(g, e.label, textBox, legendFont(v["font"].toString(), capH), tc, hasTextBox && e.label.length() > 2 ? Fit::Both : Fit::Shrink);
		}
	} else if (e.type == "text") {
		const auto spec = v["font"].toString();
		float capH = num(v["cap_h"], e.box.getHeight());
		if (e.id.startsWith("step_num_")) {
			// the orange step numbers are one size: their measured heights (1.95-2.44 mm) are thin
			// print blending into the black, so they take the median
			std::vector<float> h;
			for (const auto &t : elements())
				if (t.id.startsWith("step_num_"))
					h.push_back(num(t.v["cap_h"], capH));
			std::nth_element(h.begin(), h.begin() + long(h.size() / 2), h.end());
			capH = h[h.size() / 2];
		}
		if (v["spans"].isArray()) {
			drawSpans(g, v, e.box, colour);
		} else if (e.label.endsWith(juce::String::fromUTF8("\xe2\x80\xa2"))) {
			// SCALE's "4•" ... "1•": the figure where it is printed, the dots in one column (the
			// right edge of the widest, 4•)
			float right = e.box.getRight();
			for (const auto &t : elements())
				if (t.type == "text" && t.label.endsWith(juce::String::fromUTF8("\xe2\x80\xa2")))
					right = std::max(right, t.box.getRight());
			const auto font = legendFont(spec, capH);
			const auto figure = e.label.dropLastCharacters(1);
			juce::GlyphArrangement ga;
			ga.addLineOfText(font, figure, 0, 0);
			const float w = ga.getBoundingBox(0, -1, false).getWidth();
			drawLegend(g, figure, {e.box.getX(), e.box.getY(), w, e.box.getHeight()}, font, colour, Fit::None);
			const float d = capH * 0.36f;
			g.fillEllipse(right - d - 0.05f, e.box.getCentreY() - d / 2, d, d);
		} else {
			drawLegend(g, e.label, e.box, legendFont(spec, capH), colour, e.label.length() > 1 ? Fit::Both : Fit::None);
		}
	} else if (e.type == "symbol") {
		g.setColour(colour);
		const auto &label = e.label;
		if (label == "eighth_note" || label == "quarter_note") {
			const auto head = v["head"].isArray() ? pointOf(v["head"]) : juce::Point<float>(e.box.getX() + e.box.getWidth() * 0.3f, e.box.getBottom() - 0.7f);
			noteGlyph(g, head, e.box.getHeight() * 0.82f, label == "eighth_note");
		} else if (label == "segno") {
			segno(g, e.box);
		} else if (v["points"].isArray()) {
			g.fillPath(polygon(v["points"], true));
		} else if (label == "dot") {
			const float d = num(v["d"], e.box.getWidth());
			g.fillEllipse(e.centre.x - d / 2, e.centre.y - d / 2, d, d);
		} else {
			g.fillRect(e.box);
		}
	} else if (e.type == "logo") {
		// the user's own file for the place, as it looks, fitted to the slot; a pack's outline where
		// it is, in the print colour; nothing without artwork
		if (const auto *mark = markAt(v["logo"].toString())) {
			if (mark->picture != nullptr) {
				mark->picture->drawWithin(g, e.box);
			} else {
				g.setColour(colour);
				g.fillPath(mark->outline);
			}
		}
	} else if (e.type == "knob") {
		// the scale: long ticks, the short ones between them (TEMPO, VOLUME) and the filled top mark
		// of the levels
		const auto sc = v["scale"];
		const auto c = e.centre;
		g.setColour(colourOf(sc["colour"], juce::Colours::black));
		const int n = int(num(sc["count"], 11));
		const float start = num(sc["start_deg"], -150), step = num(sc["step_deg"], 30);
		const auto sh = sc["short"];
		const int shortFrom = sh.isObject() ? int(num(sh["every_other_from"], 1)) : -1;
		for (int i = 0; i < n; ++i) {
			const float deg = start + step * float(i);
			if (bool(sc["skip_top"]) && std::abs(deg) < 0.01f)
				continue;
			const bool isShort = shortFrom >= 0 && i >= shortFrom && (i - shortFrom) % 2 == 0;
			const float a = juce::degreesToRadians(deg);
			g.drawLine({polar(c, num(isShort ? sh["r_inner"] : sc["r_inner"]), a), polar(c, num(isShort ? sh["r_outer"] : sc["r_outer"]), a)},
			           num(sc["tick_w"], 0.44f));
		}
		const auto tm = v["top_mark"];
		if (tm.isObject()) {
			const float a = juce::degreesToRadians(num(tm["angle_deg"])), ri = num(tm["r_inner"]), ro = num(tm["r_outer"]), w = num(tm["w"], 1.2f);
			juce::Path mark;
			mark.addRectangle(c.x - w / 2, c.y - ro, w, ro - ri);
			g.setColour(colourOf(tm["colour"], juce::Colours::black));
			g.fillPath(mark, juce::AffineTransform::rotation(a, c.x, c.y));
		}
	} else if (e.type == "rotary_switch") {
		g.setColour(colourOf(v["dot_colour"], juce::Colours::black));
		const float d = num(v["dot_d"], 0.9f);
		if (auto *pos = v["positions"].getArray())
			for (const auto &p : *pos)
				if (p["dot"].isArray()) {
					const auto q = pointOf(p["dot"]);
					g.fillEllipse(q.x - d / 2, q.y - d / 2, d, d);
				}
	} else if (e.type == "slide_switch") {
		g.setColour(colourOf(v["slot_colour"], juce::Colours::black));
		g.fillRoundedRectangle(e.box, num(v["corner_r"]));
		g.setColour(juce::Colours::white.withAlpha(0.08f));
		g.drawRoundedRectangle(e.box, num(v["corner_r"]), 0.2f);
	} else if (e.type == "key") {
		const auto cb = v["cutout_bbox"];
		if (cb.isArray()) {
			g.setColour(colourOf(v["cutout_colour"], juce::Colours::black));
			g.fillRoundedRectangle(rectOf(cb), 0.5f);
		}
	}
}

void HardwareView::renderStatic(juce::Graphics &g)
{
	g.fillAll(juce::Colour(0xff111110));
	const auto &all = elements();
	for (const char *type : {"case", "region", "fill", "line", "outline_box", "label_box", "text", "symbol", "logo", "knob", "rotary_switch",
	                         "slide_switch", "key"})
		for (const auto &e : all)
			if (e.type == type)
				drawStaticElement(g, e);
}

// ====================================================================== moving parts

void HardwareView::drawKnob(juce::Graphics &g, const Element &e, float value, bool hover)
{
	chromeKnob(g, e.v, e.centre, juce::degreesToRadians(-150.0f + 300.0f * value), hover);
}

void HardwareView::drawRotary(juce::Graphics &g, const Element &e, int position, bool hover)
{
	float angle = 0;
	if (auto *pos = e.v["positions"].getArray())
		angle = juce::degreesToRadians(num((*pos)[juce::jlimit(0, pos->size() - 1, position)]["angle_deg"]));
	barKnob(g, e.v, e.centre, angle, hover);
}

void HardwareView::drawSlide(juce::Graphics &g, const Element &e, int position, bool hover)
{
	const auto &v = e.v;
	auto *pos = v["positions"].getArray();
	if (pos == nullptr || pos->isEmpty())
		return;
	const float off = num((*pos)[juce::jlimit(0, pos->size() - 1, position)]["offset"]);
	const auto s = v["slider"];
	const float w = num(s["w"], 4), h = num(s["h"], 4);
	const auto c = e.centre.translated(0, off);
	const juce::Rectangle<float> r(c.x - w / 2, c.y - h / 2, w, h);
	const auto col = colourOf(s["colour"], juce::Colours::lightgrey);
	g.setColour(juce::Colours::black.withAlpha(0.5f));
	g.fillRoundedRectangle(r.translated(0.25f, 0.4f), 0.4f);
	juce::ColourGradient grad(col.brighter(0.1f), r.getX(), r.getY(), col.darker(0.35f), r.getRight(), r.getBottom(), false);
	g.setGradientFill(grad);
	g.fillRoundedRectangle(r, 0.4f);
	g.setColour(col.darker(0.6f)); // the cap's groove across it
	g.fillRect(r.getX() + 0.4f, c.y - 0.15f, w - 0.8f, 0.3f);
	g.setColour(juce::Colours::white.withAlpha(0.5f));
	g.drawLine(r.getX() + 0.3f, r.getY() + 0.2f, r.getRight() - 0.3f, r.getY() + 0.2f, 0.15f);
	if (hover) {
		g.setColour(juce::Colours::white.withAlpha(0.15f));
		g.fillRoundedRectangle(r, 0.4f);
	}
}

void HardwareView::drawKey(juce::Graphics &g, const Element &e, bool down, bool hover)
{
	const auto &v = e.v;
	const auto col = colourOf(v["colour"], juce::Colours::grey);
	auto r = e.box;
	if (down)
		r = r.reduced(0.12f).translated(0.05f, 0.2f);
	g.setColour(juce::Colours::black.withAlpha(0.5f)); // its shadow in the cut-out
	g.fillRoundedRectangle(r.translated(0.3f, 0.45f), 0.3f);
	const float dim = down ? 0.12f : 0.0f;
	if (v["shape"].toString() == "rect_large") {
		// N-191 (RUN/STOP, TAP): a wide flat cap; its left end catches the light, its right end is
		// in shade, each past a crease
		g.setColour(col.darker(dim));
		g.fillRoundedRectangle(r, 0.35f);
		const float lw = r.getWidth() * 0.17f, rw = r.getWidth() * 0.15f;
		g.setColour(col.brighter(0.2f).darker(dim));
		g.fillRect(r.getX() + 0.3f, r.getY() + 0.3f, lw - 0.3f, r.getHeight() - 0.6f);
		g.setColour(col.darker(0.22f + dim));
		g.fillRect(r.getRight() - rw, r.getY() + 0.3f, rw - 0.3f, r.getHeight() - 0.6f);
		juce::ColourGradient face(col.brighter(0.1f).darker(dim), 0, r.getY(), col.darker(0.06f + dim), 0, r.getBottom(), false);
		g.setGradientFill(face);
		g.fillRect(r.getX() + lw, r.getY() + 0.3f, r.getWidth() - lw - rw, r.getHeight() - 0.6f);
		g.setColour(juce::Colours::white.withAlpha(0.45f));
		g.drawLine(r.getX() + lw, r.getY() + 0.4f, r.getX() + lw, r.getBottom() - 0.4f, 0.15f);
		g.setColour(juce::Colours::black.withAlpha(0.25f));
		g.drawLine(r.getRight() - rw, r.getY() + 0.4f, r.getRight() - rw, r.getBottom() - 0.4f, 0.15f);
	} else {
		// N-192 (the step keys, FUNCTION; CLEAR and PATTERN GROUP turned sideways): a glossy
		// rectangular cap, its right and front sides in view
		g.setColour(col.darker(0.32f + dim));
		g.fillRoundedRectangle(r, 0.3f);
		const auto face = r.withTrimmedRight(0.4f).withTrimmedBottom(0.45f);
		juce::ColourGradient grad(col.brighter(0.14f).darker(dim), face.getX(), face.getY(), col.darker(0.06f + dim), face.getRight(), face.getBottom(), false);
		g.setGradientFill(grad);
		g.fillRoundedRectangle(face, 0.25f);
		g.setColour(juce::Colours::white.withAlpha(down ? 0.25f : 0.55f)); // the gloss along its top and left edges
		g.drawLine(face.getX() + 0.2f, face.getY() + 0.15f, face.getRight() - 0.2f, face.getY() + 0.15f, 0.14f);
		g.drawLine(face.getX() + 0.15f, face.getY() + 0.2f, face.getX() + 0.15f, face.getBottom() - 0.2f, 0.14f);
	}
	if (hover) {
		g.setColour(juce::Colours::white.withAlpha(0.14f));
		g.fillRoundedRectangle(r, 0.3f);
	}
}

void HardwareView::drawLed(juce::Graphics &g, const Element &e, float level)
{
	const float d = num(e.v["d"], 3);
	const auto c = e.centre;
	const auto off = colourOf(e.v["colour"], juce::Colour(0xff5a1814)), on = colourOf(e.v["colour_lit"], juce::Colours::red);
	level = juce::jlimit(0.0f, 1.0f, level);
	g.setColour(juce::Colours::black.withAlpha(0.7f)); // its hole
	fillCircle(g, c, d / 2 + 0.22f);
	if (level > 0.02f) {
		juce::ColourGradient glow(on.withAlpha(0.5f * level), c.x, c.y, on.withAlpha(0.0f), c.x + d * 1.6f, c.y, true);
		g.setGradientFill(glow);
		fillCircle(g, c, d * 1.6f);
	}
	g.setColour(off.interpolatedWith(on, level));
	fillCircle(g, c, d / 2);
	g.setColour(juce::Colours::white.withAlpha(0.22f + 0.35f * level));
	g.fillEllipse(c.x - d * 0.22f, c.y - d * 0.3f, d * 0.22f, d * 0.18f);
}

// ====================================================================== the bar

// The bar's status line and the voices sounding, as drawBar shows them.
void HardwareView::barTexts(juce::String &status, juce::String &voices) const
{
	namespace panel = lemus::panel;
	status = {};
	if (m_service)
		status = serviceStatus();
	else if (!m_snap.power)
		status = "POWER OFF";
	else if (!m_proc.romLoaded())
		status = panel::voiceModeStatus("CPU ROM", true);
	else if (m_snap.pattern >= 0) // PATTERN GROUP and number
		status << "PATT " << (m_snap.pattern < 16 ? "I-" : "II-") << m_snap.pattern % 16 + 1 << "   " << juce::String(m_snap.bpm, 1) << " BPM";
	else
		status << (m_snap.synced ? "HOST " : m_snap.running ? "RUN  " : "STOP ") << juce::String(m_snap.bpm, 1) << " BPM   "
		       << m_proc.params().getParameter(TR606Processor::kModeId)->getCurrentValueAsText().toUpperCase();
	// A key held by a right-click (PATTERN CLEAR with a step key) takes the status line over.
	const auto held = m_held.latchedNames([](int el) { return elements()[size_t(el)].label.replace("\n", " "); });
	if (!held.isEmpty())
		status = panel::heldStatus(held);
	static const char *names[tr606::kSections] = {"BD ", "SD ", "TOM", "CY ", "HH "};
	voices = {};
	for (int k = 0; k < tr606::kSections; ++k)
		voices << (m_snap.sections[size_t(k)] > 0.05f ? names[k] : "   ") << " ";
}

void HardwareView::drawBar(juce::Graphics &g)
{
	namespace panel = lemus::panel;
	panel::drawBarBackground(g, m_bar);
	const auto sync = panel::syncOf(paramValue("sync"), m_proc.patterns());
	if (m_barSync >= 0)
		panel::drawSyncPill(g, m_bar[m_barSync], panel::syncText(sync), sync != panel::Sync::Off, m_hover.kind == HitKind::BarSync, kMono);
	panel::drawPill(g, m_bar[m_barService], "SERVICE", m_service, m_hover.kind == HitKind::BarService, kMono);
	const bool dot = offDefault();
	if (dot) { // a trimmer off the factory's trim
		const auto r = m_bar[m_barService];
		g.setColour(panel::col::accent);
		g.fillEllipse(r.getRight() - 13, r.getCentreY() - 3, 6, 6);
	}
	m_bar.setTip(m_barService, m_service ? juce::String("Put the panel back")
	                                     : juce::String("Take the panel off: the boards and the four trimmers")
	                                           + (dot ? ". The dot: a trimmer is off the factory's trim" : ""));
	panel::drawPill(g, m_bar.help(), "?", m_showHelp, m_hover.kind == HitKind::BarHelp, kMono);

	juce::String status, voices;
	barTexts(status, voices);
	const bool heldAny = m_held.anyLatched();
	constexpr float kVoicesW = 140;
	const float voicesX = m_bar.help().getX() - 12 - kVoicesW;
	panel::drawStatus(g, m_bar.status(voicesX - 6), status, kMono, heldAny ? panel::col::accent : panel::col::status);
	g.setColour(panel::col::accent);
	g.drawText(voices.trimEnd(), juce::Rectangle<float>(voicesX, float(kPanelHeight), kVoicesW, float(kBarHeight)), juce::Justification::centredRight);
	const int tip = m_hover.kind == HitKind::BarSync      ? m_barSync
	              : m_hover.kind == HitKind::BarService ? m_barService
	              : m_hover.kind == HitKind::BarHelp    ? panel::Bar::kHelp
	                                                    : -1;
	if (tip != -1 && m_drag.kind == HitKind::None && !m_showHelp)
		panel::drawBarTip(g, m_bar, tip, getLocalBounds().toFloat(), kMono);
}

void HardwareView::drawHelp(juce::Graphics &g)
{
	lemus::panel::drawHelp(g, {0, 0, float(kWidth), float(kPanelHeight)}, "TR-606",
	                       lemus::panel::byPlace({
	                           "1 2 3 4 5 6 7 8               step keys 1-8",
	                           "Q W E R T Y U I               step keys 9-16",
	                           "Z X C V B N M ,               TRACK/INSTRUMENT 1-8: AC BD SD LT HT CY OH CH",
	                           "F                             FUNCTION",
	                           "G                             PATTERN GROUP",
	                           "Backspace, Delete             PATTERN CLEAR",
	                           "Return                        TAP (WRITE/NEXT, STEP RESET)",
	                           "Space                         RUN/STOP",
	                           "F1-F4                         MODE: track write, track play, pattern play, pattern write",
	                           "F5-F8                         SCALE 1-4",
	                           "",
	                           "Drag the levels, TEMPO and VOLUME like knobs; click or drag the rotary switches and SCALE.",
	                           "VOLUME fully anticlockwise is POWER SW OFF: the 606 off, its LEDs dark. Turn it up to switch on.",
	                           TR606Processor::standaloneApp() ? "The app has no DAW transport, so the 606 runs on its own TEMPO."
	                                                           : "SYNC: HOST runs the sequencer from the DAW transport (DIN sync: run + 24 ppqn clock).",
	                           "SYNC: PATTERN: MIDI notes 24 (C1) to 55 (G3) play the patterns for as long as they're held: GROUP I",
	                           "1-16, then II. Otherwise MIDI notes play the voices (36 BD, 38 SD, 43 LT, 50 HT, 49 CY, 46 OH, 42 CH):",
	                           "velocity 100 and up accents.",
	                           "SERVICE: the panel off. Wheel or pinch zooms, drag moves the boards; drag a trimmer on its board",
	                           "or its row; double-click one for the factory's trim.",
	                       }),
	                       kMono);
}

void HardwareView::drawTooltip(juce::Graphics &g)
{
	const Hit &h = m_drag.kind != HitKind::None ? m_drag : m_hover;
	if (h.index < 0 || h.kind == HitKind::Key || m_showHelp)
		return;
	const auto &e = elements()[size_t(h.index)];
	lemus::panel::drawTooltip(g, tipText(e), {e.box.getCentreX() * kPxPerMm, e.box.getBottom() * kPxPerMm + 4}, {0, 0, float(kWidth), float(kPanelHeight)},
	                          kMono);
}

// ====================================================================== paint

void HardwareView::paint(juce::Graphics &g)
{
	if (m_service) {
		paintService(g);
		drawBar(g);
		if (m_showHelp)
			drawHelp(g);
		return;
	}
	const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
	if (m_static.isNull() || std::abs(scale - m_staticScale) > 0.01f) {
		m_staticScale = scale;
		m_static = juce::Image(juce::Image::RGB, int(std::ceil(kWidth * scale)), int(std::ceil(kPanelHeight * scale)), true);
		juce::Graphics sg(m_static);
		sg.addTransform(juce::AffineTransform::scale(scale * kPxPerMm));
		renderStatic(sg);
	}
	g.drawImage(m_static, juce::Rectangle<float>(0, 0, float(kWidth), float(kPanelHeight)));
	{
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		const auto &all = elements();
		for (size_t i = 0; i < all.size(); ++i) {
			const auto &e = all[i];
			const bool hover = m_hover.index == int(i) || m_drag.index == int(i);
			if (e.type == "knob")
				drawKnob(g, e, knobValue(e), hover);
			else if (e.type == "rotary_switch")
				drawRotary(g, e, choiceIndex(e.param), hover);
			else if (e.type == "slide_switch")
				drawSlide(g, e, slidePosition(e), hover);
			else if (e.type == "key")
				drawKey(g, e, m_held.down(int(i)), hover);
		}
		for (const auto &e : all)
			if (e.type == "led")
				drawLed(g, e, ledLevel(e));
	}
	drawBar(g);
	drawTooltip(g);
	if (m_showHelp)
		drawHelp(g);
}

// ====================================================================== mouse

HardwareView::Hit HardwareView::hitAt(juce::Point<float> px) const
{
	if (px.y >= float(kPanelHeight)) {
		const int i = m_bar.hit(px);
		return i == lemus::panel::Bar::kHelp ? Hit{HitKind::BarHelp, -1}
		     : i >= 0 && i == m_barSync     ? Hit{HitKind::BarSync, -1}
		     : i == m_barService            ? Hit{HitKind::BarService, -1}
		                                    : Hit{};
	}
	if (m_service)
		return hitService(px);
	const auto mm = px / kPxPerMm;
	const auto &all = elements();
	for (size_t i = 0; i < all.size(); ++i) {
		const auto &e = all[i];
		if (e.type == "knob") {
			if (mm.getDistanceFrom(e.centre) < std::max(num(e.v["collar_d"]), num(e.v["knob_d"], 12) + 3) / 2)
				return {HitKind::Knob, int(i)};
		} else if (e.type == "rotary_switch") {
			if (mm.getDistanceFrom(e.centre) < num(e.v["d"], 28) / 2 + 1)
				return {HitKind::Switch, int(i)};
		} else if (e.type == "slide_switch" && e.box.expanded(1.5f).contains(mm)) {
			return {HitKind::Slide, int(i)};
		} else if (e.type == "key" && (e.v["cutout_bbox"].isArray() ? rectOf(e.v["cutout_bbox"]) : e.box).contains(mm)) {
			return {HitKind::Key, int(i)};
		}
	}
	return {};
}

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	const auto h = hitAt(e.position);
	const int part = m_service && h.kind == HitKind::Board ? partAt(e.position) : -1;
	if (h.kind != m_hover.kind || h.index != m_hover.index || part != m_hoverPart) {
		m_hover = h;
		m_hoverPart = part;
		repaint();
	}
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hover = {};
	repaint();
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	grabKeyboardFocus();
	if (m_showHelp) { // any click closes the key list
		m_showHelp = false;
		repaint();
		return;
	}
	const auto h = hitAt(e.position);
	m_drag = h;
	m_dragStart = e.position;
	if (h.kind == HitKind::BarSync) {
		m_syncList.open(*this, m_bar[m_barSync],
		                lemus::panel::syncLines(m_proc.params().getParameter("sync"), m_proc.params().getParameter("patterns"), lemus::panel::syncOf(paramValue("sync"), m_proc.patterns()), TR606Processor::standaloneApp(), m_proc.romLoaded()), kMono);
		m_drag = {};
	} else if (h.kind == HitKind::BarService) {
		showService(!m_service);
		m_drag = {};
	} else if (m_service && (h.kind == HitKind::Board || h.kind == HitKind::Drawer || h.kind == HitKind::TrimRow || h.kind == HitKind::Trimmer
	                         || h.kind == HitKind::None)) {
		serviceDown(e, h);
	} else if (h.kind == HitKind::BarHelp) {
		m_showHelp = !m_showHelp;
		m_drag = {};
	} else if (h.index >= 0) {
		const auto &el = elements()[size_t(h.index)];
		const auto mm = mmAt(e.position);
		if (h.kind == HitKind::Knob) {
			m_dragStartValue = knobValue(el);
			if (auto *p = m_proc.params().getParameter(el.param))
				p->beginChangeGesture();
		} else if (h.kind == HitKind::Switch) {
			m_dragStartValue = float(choiceIndex(el.param));
			// a click by a dot goes there; on the knob it steps clockwise (mouseUp)
			int best = -1;
			float bestD = 3.5f;
			if (auto *pos = el.v["positions"].getArray())
				for (int k = 0; k < pos->size(); ++k)
					if ((*pos)[k]["dot"].isArray()) {
						const float d = mm.getDistanceFrom(pointOf((*pos)[k]["dot"]));
						if (d < bestD)
							bestD = d, best = k;
					}
			if (best >= 0)
				setChoice(el.param, best);
		} else if (h.kind == HitKind::Slide) {
			setSlidePosition(el, slideNearest(el, mm));
		} else if (h.kind == HitKind::Key) {
			// A right-click (ctrl-click) latches it, for PATTERN CLEAR or FUNCTION with a step key;
			// RUN/STOP acts on the press, so it doesn't latch.
			if (keyOf(el) < 0 || !m_held.mouseDown(h.index, e.mods, keyOf(el) != TR606Processor::RunStop))
				m_drag = {};
		}
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_service && (m_panning || m_drag.kind == HitKind::TrimRow || m_drag.kind == HitKind::Trimmer)) {
		serviceDrag(e);
		return;
	}
	if (m_drag.index < 0)
		return;
	const auto &el = elements()[size_t(m_drag.index)];
	const float dy = m_dragStart.y - e.position.y;
	if (m_drag.kind == HitKind::Knob) {
		const float range = e.mods.isShiftDown() ? 1200.0f : 240.0f;
		setKnob(el, m_dragStartValue + dy / range);
	} else if (m_drag.kind == HitKind::Switch) {
		const int steps = int(std::round((dy + (e.position.x - m_dragStart.x)) / 22.0f));
		if (e.position.getDistanceFrom(m_dragStart) > 4)
			setChoice(el.param, int(m_dragStartValue) + steps);
	} else if (m_drag.kind == HitKind::Slide) {
		setSlidePosition(el, slideNearest(el, mmAt(e.position)));
	}
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &e)
{
	if (m_service && (m_panning || m_drag.kind == HitKind::TrimRow || m_drag.kind == HitKind::Trimmer)) {
		serviceUp(e);
		m_drag = {};
		repaint();
		return;
	}
	if (m_drag.kind == HitKind::Key) {
		m_held.mouseUp(m_drag.index);
	} else if (m_drag.kind == HitKind::Knob) {
		if (auto *p = m_proc.params().getParameter(elements()[size_t(m_drag.index)].param))
			p->endChangeGesture();
	} else if (m_drag.kind == HitKind::Switch && e.position.getDistanceFrom(m_dragStart) < 4) {
		// a plain click on the knob (not by a dot): one position clockwise, wrapping (right-click:
		// anticlockwise)
		const auto &el = elements()[size_t(m_drag.index)];
		const auto mm = mmAt(e.position);
		const int n = choiceCount(el.param);
		if (mm.getDistanceFrom(el.centre) < num(el.v["knob_d"], 20) / 2 && int(m_dragStartValue) == choiceIndex(el.param))
			setChoice(el.param, (int(m_dragStartValue) + (e.mods.isPopupMenu() ? -1 : 1) + n) % n);
	}
	m_drag = {};
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	const auto h = hitAt(e.position);
	if (m_service && h.kind != HitKind::Knob) {
		serviceDoubleClick(h);
		return;
	}
	if (h.kind == HitKind::Knob) {
		const auto &el = elements()[size_t(h.index)];
		if (auto *p = m_proc.params().getParameter(el.param))
			setKnob(el, p->getDefaultValue());
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	const auto h = hitAt(e.position);
	if (m_service && h.kind != HitKind::Knob && h.kind != HitKind::Switch && h.kind != HitKind::Slide) {
		serviceWheel(e, w, h);
		return;
	}
	if (h.index < 0)
		return;
	const auto &el = elements()[size_t(h.index)];
	if (h.kind == HitKind::Knob)
		setKnob(el, knobValue(el) + w.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.1f));
	else if (h.kind == HitKind::Switch)
		setChoice(el.param, choiceIndex(el.param) + (w.deltaY > 0 ? 1 : -1));
	else if (h.kind == HitKind::Slide) // up the slot: towards 4
		setSlidePosition(el, juce::jlimit(0, 3, slidePosition(el) + (w.deltaY > 0 ? -1 : 1)));
	repaint();
}

// ====================================================================== keyboard

namespace {
int stepForKey(juce::juce_wchar c)
{
	const char *row1 = "12345678", *row2 = "qwertyui";
	for (int i = 0; i < 8; ++i) {
		if (c == juce::juce_wchar(row1[i]))
			return i;
		if (c == juce::juce_wchar(row2[i]))
			return 8 + i;
	}
	return -1;
}

int instrumentForKey(juce::juce_wchar c)
{
	const char *row = "zxcvbnm,";
	for (int i = 0; i < 8; ++i)
		if (c == juce::juce_wchar(row[i]))
			return i;
	return -1;
}
} // namespace

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	namespace panel = lemus::panel;
	const int code = k.getKeyCode();
	switch (panel::commonKey(k)) {
	case panel::Common::Help:
		m_showHelp = !m_showHelp;
		repaint();
		return true;
	case panel::Common::Escape:
		m_showHelp = false;
		m_held.releaseAll(true);
		repaint();
		return true;
	case panel::Common::None:
		break;
	}
	if (code >= juce::KeyPress::F1Key && code <= juce::KeyPress::F4Key) {
		setChoice(TR606Processor::kModeId, code - juce::KeyPress::F1Key);
		return true;
	}
	if (code >= juce::KeyPress::F5Key && code <= juce::KeyPress::F8Key) {
		setChoice(TR606Processor::kScaleId, code - juce::KeyPress::F5Key);
		return true;
	}
	const auto us = panel::usKey(k);
	if (const int inst = instrumentForKey(us); inst >= 0) {
		setChoice(TR606Processor::kInstrumentId, inst);
		return true;
	}
	juce::String param;
	if (const int step = stepForKey(us); step >= 0)
		param = "step" + juce::String(step + 1);
	else if (panel::isClear(k))
		param = "clear";
	else if (code == juce::KeyPress::returnKey)
		param = "tap";
	else if (us == 'f')
		param = "function";
	else if (us == 'g')
		param = "pattern_group";
	else if (panel::spaceIsOurs(k))
		param = "run_stop";
	if (param.isEmpty())
		return false;
	const auto &all = elements();
	for (size_t i = 0; i < all.size(); ++i)
		if (all[i].type == "key" && all[i].param == param) {
			m_held.keyDown(code, int(i));
			return true;
		}
	return false;
}

bool HardwareView::keyStateChanged(bool)
{
	return m_held.keysChanged();
}

void HardwareView::focusLost(FocusChangeType)
{
	m_held.focusLost();
}

} // namespace tr606
