#include "HardwareView.h"
#include "Fonts.h"
#include "SP12Panel.h"

#include <cmath>
#include <cstring>
#include <tuple>

namespace sp12 {

namespace {

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(SP12Panel::panel_json, SP12Panel::panel_jsonSize));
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
juce::StringArray strings(const juce::var &v)
{
	juce::StringArray out;
	if (const auto *a = v.getArray())
		for (const auto &s : *a)
			out.add(s.toString());
	return out;
}

constexpr float kPx = HardwareView::kPxPerMm;

// A face's cap height as a share of the font's height, measured once.
float capShare(const juce::Font &f)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(f.withHeight(100.0f), "H", 0, 0);
	const float h = ga.getBoundingBox(0, -1, true).getHeight() / 100.0f;
	return h > 0.3f && h < 1.0f ? h : 0.7f;
}

// Panel legends: Helvetica caps (Nimbus Sans, built in), bold on the top panel (a stroke about a
// fifth of the cap height in close-ups 94782811-9 and 96216915-5), regular on the rear plate; the
// section titles a light, low-contrast old-style serif (close-ups 96216915-5, 94782811-9), P052.
juce::Font legendFont(float capMm, bool serif = false, bool bold = false)
{
	static const float serifShare = capShare(sp12::fonts::serif(100.0f)), sansShare = capShare(sp12::fonts::sans(100.0f, false)),
	                   boldShare = capShare(sp12::fonts::sans(100.0f, true));
	if (serif)
		return sp12::fonts::serif(capMm * kPx / serifShare);
	return sp12::fonts::sans(capMm * kPx / (bold ? boldShare : sansShare), bold);
}

// The top panel's legends at one width: Nimbus Sans Bold's own is 1.00 of the measured ink widths
// (the median over the panel's 109 legends of three letters or more; one legend's measure alone is
// blur-limited, 0.90-1.08 for the middle 80 %).
constexpr float kLegendScaleX = 1.0f;

// Text on a baseline (mm): its left edge, centre or right edge at x.
// `squeezeToMm`: at most that wide; `fitMm`: exactly that wide (the measured ink extent).
void drawText(juce::Graphics &g, const juce::String &text, juce::Point<float> anchor, float capMm, juce::Colour c,
              const juce::String &align, bool serif = false, float squeezeToMm = 0, float fitMm = 0, bool bold = false, float scaleX = 1)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(legendFont(capMm, serif, bold), text, 0, 0);
	const auto b = ga.getBoundingBox(0, -1, true);
	float sx = scaleX;
	if (fitMm > 0 && b.getWidth() > 0)
		sx = fitMm * kPx / b.getWidth();
	else if (squeezeToMm > 0 && b.getWidth() > squeezeToMm * kPx)
		sx = squeezeToMm * kPx / b.getWidth();
	const float w = b.getWidth() * sx;
	float left = anchor.x * kPx;
	if (align == "centre" || align == "center")
		left -= w / 2;
	else if (align == "right")
		left -= w;
	g.setColour(c);
	ga.draw(g, juce::AffineTransform::translation(-b.getX(), 0).scaled(sx, 1).translated(left, anchor.y * kPx));
}

juce::Path roundedPolygon(const juce::var &pts, float radius)
{
	juce::Path p;
	const auto *a = pts.getArray();
	if (a == nullptr || a->isEmpty())
		return p;
	p.startNewSubPath(pointOf((*a)[0]) * kPx);
	for (int i = 1; i < a->size(); ++i)
		p.lineTo(pointOf((*a)[i]) * kPx);
	p.closeSubPath();
	return p.createPathWithRoundedCorners(radius * kPx);
}

// The computer keys: by place (KeyPlace.h) for the pads, the keypad and the arrows; R and T by
// their labels. Each names the panel key by its id in panel.json.
struct ComputerKey {
	juce::juce_wchar ch; // usKey() character, or 0 for a key code
	int code;
	const char *id;
	const char *shown;
};
const std::vector<ComputerKey> &computerKeys()
{
	static const std::vector<ComputerKey> keys = {
		{'z', 0, "play_1", "Z"}, {'x', 0, "play_2", "X"}, {'c', 0, "play_3", "C"}, {'v', 0, "play_4", "V"},
		{'b', 0, "play_5", "B"}, {'n', 0, "play_6", "N"}, {'m', 0, "play_7", "M"}, {',', 0, "play_8", ","},
		{'0', 0, "key_0", "0"}, {'1', 0, "key_1", "1"}, {'2', 0, "key_2", "2"}, {'3', 0, "key_3", "3"},
		{'4', 0, "key_4", "4"}, {'5', 0, "key_5", "5"}, {'6', 0, "key_6", "6"}, {'7', 0, "key_7", "7"},
		{'8', 0, "key_8", "8"}, {'9', 0, "key_9", "9"},
		{0, juce::KeyPress::leftKey, "left", "Left"}, {0, juce::KeyPress::rightKey, "right", "Right"},
		{0, juce::KeyPress::returnKey, "enter", "Return"}};
	return keys;
}

// How hard a pad is hit from the mouse or the computer: full, or soft with Shift.
constexpr float kHardHit = 1.0f, kSoftHit = 0.35f;

} // namespace

HardwareView::HardwareView(SP12Processor &p) : m_proc(p)
{
	const auto &v = panel();
	for (const auto &k : *v["keys"].getArray()) {
		Key key;
		key.id = k["id"].toString();
		key.kind = k["kind"].toString();
		key.box = boxOf(k["box"]);
		key.cap = boxOf(k["cap"]);
		key.matrix = int(k["matrix"]["index"]);
		auto above = strings(k["label"]["above"]), below = strings(k["label"]["below"]);
		if (key.id.startsWith("play_")) {
			key.pad = key.id.getTrailingIntValue() - 1;
			key.name = "PLAY " + juce::String(key.pad + 1);
		} else if (key.id.startsWith("key_")) {
			key.name = key.id.substring(4);
			if (key.name == "7")
				key.name << " (NO)";
			else if (key.name == "9")
				key.name << " (YES)";
		} else {
			juce::StringArray all = above;
			all.addArray(below);
			key.name = all.joinIntoString(" / ");
			if (key.name.isEmpty())
				key.name = k["matrix"]["schematic"].toString();
		}
		m_keys.push_back(key);
	}
	for (const auto &l : *v["leds"].getArray())
		m_leds.push_back({pointOf(l["centre"]), num(l["diameter"], 4.3f), l["latch"]["port"].toString().getHexValue32(), int(l["latch"]["bit"])});
	const auto sl = v["sliders"];
	m_travelTop = num(sl["travel"]["top"]);
	m_travelBottom = num(sl["travel"]["bottom"]);
	int n = 0;
	for (const auto &s : *sl["items"].getArray())
		m_sliders.push_back({num(s["x"]), p.params().getParameter(SP12Processor::sliderId(n++))});
	for (const auto &k : *v["knobs"].getArray()) {
		const auto id = k["id"].toString();
		const char *param = id == "sample_gain" ? "samplegain" : id == "mix_volume" ? "mix" : "metronome";
		m_knobs.push_back({strings(k["label"]).joinIntoString(" "), pointOf(k["centre"]), num(k["diameter"], 19.0f), num(k["top_diameter"], 13.5f),
		                   p.params().getParameter(param)});
	}
	for (const auto &c : *v["rear"]["connectors"].getArray()) {
		Jack j{c["id"].toString(), strings(c["label"]), {num(c["x"]), num(c["y"])},
		       num(c.hasProperty("nut_diameter") ? c["nut_diameter"] : c["diameter"], 14.2f), c["kind"].toString(), -1};
		if (j.id == "foot_tap_auto_rep")
			j.footswitch = 0;
		else if (j.id == "foot_step_end_rep")
			j.footswitch = 1;
		else if (j.id == "foot_run_stop")
			j.footswitch = 2;
		else if (j.id.startsWith("out_"))
			j.output = j.id.getTrailingIntValue() - 1;
		else if (j.id == "met_out")
			j.output = 8;
		m_jacks.push_back(j);
	}
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_held.reset(m_keys.size(), [this](int i, bool down) {
		const auto &k = m_keys[size_t(i)];
		if (k.pad >= 0)
			m_proc.setPad(k.pad, down, m_softPress ? kSoftHit : kHardHit);
		else
			m_proc.setKey(k.matrix, down);
	});
	m_barIn = m_bar.add(lemus::panel::inputPillWidth("SAMPLE INPUT"), inputTip());
	// (the app has no transport to follow: the unit's own SYNC key takes MIDI clock there. Without the program ROMs no segment can play)
	if (const bool app = m_proc.standalone(); !app || !m_proc.voiceMode())
		m_barSync = m_bar.add(lemus::panel::Bar::kSyncList, lemus::panel::syncTip("the SP-12", "MIDI sync, run from the DAW's transport", app));
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: POWER, the output jacks (click one to plug a cable in) and the footswitch jacks");
	setWantsKeyboardFocus(true);
	setOpaque(true);
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_held.releaseAll(true);
	if (m_footswitch >= 0)
		m_proc.setFootswitch(m_footswitch, false);
}

void HardwareView::timerCallback()
{
	// Repaint only what changed since the last tick: the LCD, an LED, a slider or a knob the host
	// moved. What the bar or the rear shows (the ROMs, POWER, the boot, SYNC, the DAW's outputs)
	// repaints the whole view; it changes seldom.
	if (m_proc.standalone() && m_proc.synced())
		m_proc.setSync(false); // on in a state from a DAW: nothing would run it here
	const auto d = m_proc.display();
	uint32_t state = (m_proc.romLoaded() ? 1u : 0u) | (m_proc.voiceMode() ? 2u : 0u) | (m_proc.powered() ? 4u : 0u) |
	                 (m_proc.booted() ? 8u : 0u) | (m_proc.synced() ? 16u : 0u) | (d.syncMidi ? 32u : 0u) |
	                 (m_proc.patterns() ? 1u << 19 : 0u) | uint32_t(d.segment + 1) << 20;
	for (int j = 0; j < SP12Processor::kOutputJacks; ++j)
		state |= (m_proc.outputOn(j) ? 1u : 0u) << (6 + j);
	state |= (m_proc.standalone() ? 1u << 16 : 0u) | (m_proc.sampleInputPlugged() ? 1u << 17 : 0u) |
	         (m_proc.standaloneInputError().isNotEmpty() ? 1u << 18 : 0u);
	std::vector<float> values;
	values.reserve(m_sliders.size() + m_knobs.size());
	for (size_t i = 0; i < m_sliders.size(); ++i)
		values.push_back(sliderValue(int(i)));
	for (const auto &k : m_knobs)
		values.push_back(k.param != nullptr ? k.param->getValue() : 0.0f);
	const auto was = m_display;
	m_display = d;
	if (state != m_shownState || values.size() != m_shownValues.size() || std::lround(was.bpm * 10) != std::lround(d.bpm * 10)) {
		m_shownState = state;
		m_shownValues = std::move(values);
		repaint();
		return;
	}
	if (m_rear) { // none of the rest shows there; going back to the front repaints it all
		m_shownValues = std::move(values);
		return;
	}
	if (std::memcmp(was.text, d.text, sizeof d.text) != 0 || std::memcmp(was.cgram, d.cgram, sizeof d.cgram) != 0 || was.on != d.on ||
	    was.cursor != d.cursor)
		repaint(toView(boxOf(panel()["lcd"]["window"])).expanded(2.0f).getSmallestIntegerContainer());
	for (const auto &l : m_leds) {
		const uint8_t a = l.port == 0x90 ? was.leds90 : was.leds8C, b = l.port == 0x90 ? d.leds90 : d.leds8C;
		if (((a ^ b) >> l.bit) & 1) // the glow reaches 2.5 px past the lens
			repaint((juce::Rectangle<float>(l.d, l.d).withCentre(l.centre) * kPx).expanded(4.0f).getSmallestIntegerContainer());
	}
	const auto cap = panel()["sliders"]["cap"];
	const float capW = num(cap["width"], 17.0f), capD = num(cap["depth"], 7.3f);
	for (size_t i = 0; i < values.size(); ++i) {
		if (values[i] == m_shownValues[i])
			continue;
		const bool slider = i < m_sliders.size();
		const int n = slider ? int(i) : int(i - m_sliders.size());
		if (slider ? (n == m_hoverSlider || n == m_dragSlider) : (n == m_hoverKnob || n == m_dragKnob)) {
			repaint(); // its tip shows the value too
			break;
		}
		if (slider) {
			const float x = m_sliders[i].x;
			repaint((juce::Rectangle<float>(x - capW / 2 - 1.0f, m_travelTop - capD / 2 - 1.0f, capW + 2.0f, m_travelBottom - m_travelTop + capD + 2.0f) * kPx)
			            .getSmallestIntegerContainer());
		} else {
			const auto &k = m_knobs[size_t(n)];
			repaint((juce::Rectangle<float>(k.d, k.d).withCentre(k.centre).expanded(1.5f) * kPx).getSmallestIntegerContainer());
		}
	}
	m_shownValues = std::move(values);
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_rear)
		paintRear(g);
	else
		paintFront(g);
	drawBar(g);
	if (!m_help)
		drawTip(g);
	else
		lemus::panel::drawHelp(g, getLocalBounds().toFloat().withHeight(float(kPanelHeight)), "SP-12",
		                       lemus::panel::byPlace({"Z X C V B N M ,   PLAY 1-8 (Shift: a soft hit; the pads sense how hard they're struck)",
		                                              "0-9            the keypad (7 = NO, 9 = YES)",
		                                              "Left / Right   the arrow keys",
		                                              "Return         ENTER",
		                                              "R              RECORD/EDIT",
		                                              "T              TAP/REPEAT",
		                                              "Pads: click for a full hit, Shift-click for a soft one",
		                                              "Sliders: drag; Shift for fine, double-click for the bottom, or the mouse wheel",
		                                              m_proc.standalone() ? "SAMPLE INPUT: click for your audio input in the jack, or out (which one: Options, Audio/MIDI Settings)"
		                                                                  : lemus::panel::inputTip("SAMPLE INPUT"),
		                                              m_proc.standalone() ? "SYNC on the panel: 1 its own clock; 2 MIDI clock from your MIDI input"
		                                                                  : "SYNC: HOST puts the SP-12 in MIDI sync (SYNC 2) and runs it from the DAW's transport",
		                                              m_proc.standalone() ? "  (Options, Audio/MIDI Settings: which one)"
		                                                                  : "  (clock, start, stop); it takes no song position, so it starts from its top at a bar line",
		                                              "SYNC: PATTERN: MIDI notes 24 (C1) to 122 (D9) play segments 1 to 99 for as long as they're held",
		                                              "REAR: POWER; the channel and MET OUT jacks (click one to plug a cable in: the channel",
		                                              "  leaves the mix for the DAW's output of that name); the footswitch jacks (click to close)"}),
		                       barMono());
}

void HardwareView::paintFront(juce::Graphics &g)
{
	const auto &v = panel();
	g.fillAll(juce::Colour(0xff202023));
	// the case top and the faceplate
	g.setColour(colour(v["case"]["colour"].toString()));
	g.fillPath(roundedPolygon(v["case"]["outline"], num(v["case"]["corner_radius"], 6.4f)));
	{
		const auto f = v["faceplate"];
		g.setColour(colour(f["colour"].toString()));
		g.fillRoundedRectangle(toView(boxOf(f["box"])), num(f["corner_radius"], 4.7f) * kPx);
	}
	// the sections: the blue field, the header band, the rules, the white outline, the title
	for (const auto &s : *v["sections"].getArray()) {
		const auto field = s["field"];
		g.setColour(colour(field["colour"].toString()));
		if (field.hasProperty("polygon"))
			g.fillPath(roundedPolygon(field["polygon"], 3.5f));
		else
			g.fillRect(toView(boxOf(field["box"])));
		const auto header = s["header"];
		if (header.isObject()) {
			const auto band = header["band"];
			g.setColour(colour(band["colour"].toString()));
			const auto bb = toView(boxOf(band["box"]));
			juce::Path p;
			p.addRoundedRectangle(bb.getX(), bb.getY(), bb.getWidth(), bb.getHeight(), 3.5f * kPx, 3.5f * kPx, true, true, false, false);
			g.fillPath(p);
			const auto red = header["red_rule"];
			g.setColour(colour(red["colour"].toString()));
			for (const auto &seg : *red["segments"].getArray())
				g.fillRect(juce::Rectangle<float>(num(seg[0]), num(red["y"]) - num(red["width"]) / 2, num(seg[1]) - num(seg[0]), num(red["width"])) * kPx);
			const auto dark = header["dark_rule"];
			g.setColour(colour(dark["colour"].toString()));
			g.fillRect(juce::Rectangle<float>(num(dark["x"][0]), num(dark["y"]) - num(dark["width"]) / 2, num(dark["x"][1]) - num(dark["x"][0]),
			                                  num(dark["width"])) * kPx);
		}
		const auto outline = s["outline"];
		g.setColour(colour(outline["colour"].toString()));
		const float lw = num(outline["width"], 1.1f) * kPx;
		if (s.hasProperty("outline_polygon"))
			g.strokePath(roundedPolygon(s["outline_polygon"], num(s["corner_radius"], 4.1f)), juce::PathStrokeType(lw));
		else
			g.drawRoundedRectangle(toView(boxOf(s["box"])), num(s["corner_radius"], 4.1f) * kPx, lw);
		const auto t = s["title_text"];
		if (t.isObject())
			drawText(g, t["text"].toString(), pointOf(t["anchor"]), num(t["cap_height"], 7.0f), colour(t["colour"].toString()), "left", true, 0,
			         num(t["box"][2]));
	}
	// the slider scale lines, under the slots
	{
		const auto sc = v["sliders"]["scale"];
		g.setColour(colour(sc["colour"].toString()));
		for (const auto &y : *sc["lines_y"].getArray())
			g.fillRect(juce::Rectangle<float>(num(sc["x"][0]), num(y) - num(sc["line_width"]) / 2, num(sc["x"][1]) - num(sc["x"][0]), num(sc["line_width"])) * kPx);
		const auto sl = v["sliders"];
		g.setColour(colour("slider_slot"));
		for (const auto &s : m_sliders)
			g.fillRoundedRectangle(juce::Rectangle<float>(s.x - num(sl["slot_width"]) / 2, num(sl["slot_top"]), num(sl["slot_width"]),
			                                              num(sl["slot_bottom"]) - num(sl["slot_top"])) * kPx, 0.8f * kPx);
	}
	// the printed legends and rules
	for (const auto &t : *v["texts"].getArray()) {
		// the arrows are drawn as long as the panel prints them; the rest at the one width
		const auto text = t["text"].toString();
		const bool arrow = text == juce::String(juce::CharPointer_UTF8("\xe2\x86\x90")) || text == juce::String(juce::CharPointer_UTF8("\xe2\x86\x92"));
		drawText(g, text, pointOf(t["anchor"]), num(t["cap_height"], 2.0f), colour(t["colour"].toString()), t["align"].toString(), false, 0,
		         arrow ? num(t["box"][2]) : 0.0f, true, kLegendScaleX);
	}
	for (const auto &r : *v["rules"].getArray()) {
		g.setColour(colour(r["colour"].toString()));
		const auto a = pointOf(r["from"]) * kPx, b = pointOf(r["to"]) * kPx;
		g.drawLine(a.x, a.y, b.x, b.y, num(r["width"], 0.35f) * kPx);
	}
	// the keys, LEDs, knobs, slider caps, the LCD
	for (size_t i = 0; i < m_keys.size(); ++i)
		drawKey(g, m_keys[i], m_held.down(int(i)), int(i) == m_hoverKey);
	for (const auto &l : m_leds) {
		const uint8_t latch = l.port == 0x90 ? m_display.leds90 : m_display.leds8C;
		const bool on = m_proc.booted() && !(latch & (1 << l.bit));
		const auto c = juce::Rectangle<float>(l.d, l.d).withCentre(l.centre) * kPx;
		g.setColour(on ? colour("led_red_on") : colour("led_red_off"));
		g.fillEllipse(c);
		if (on) {
			g.setColour(colour("led_red_on").withAlpha(0.25f));
			g.fillEllipse(c.expanded(2.5f));
			g.setColour(juce::Colours::white.withAlpha(0.45f));
			g.fillEllipse(c.reduced(c.getWidth() * 0.32f).translated(-c.getWidth() * 0.08f, -c.getWidth() * 0.08f));
		}
	}
	for (size_t i = 0; i < m_knobs.size(); ++i)
		drawKnob(g, m_knobs[i], int(i) == m_hoverKnob || int(i) == m_dragKnob);
	for (size_t i = 0; i < m_sliders.size(); ++i)
		drawSlider(g, m_sliders[i], int(i) == m_hoverSlider || int(i) == m_dragSlider);
	drawLcd(g);
	// the brand marks from the user's artwork (nothing without it)
	for (const auto &l : *v["logos"].getArray()) {
		const auto it = m_logos.find(l["mark"].toString());
		if (it == m_logos.end())
			continue;
		const auto box = toView(boxOf(l["box"]));
		if (it->second.picture != nullptr)
			it->second.picture->drawWithin(g, box);
		else {
			g.setColour(colour("legend_dark"));
			g.fillPath(it->second.outline, juce::AffineTransform::scale(kPx));
		}
	}
}

void HardwareView::drawKey(juce::Graphics &g, const Key &k, bool down, bool hover)
{
	const auto box = toView(k.box), cap = toView(k.cap);
	if (k.kind == "play_pad") {
		// a black square pad: the base, bevelled sides, the flat top
		g.setColour(juce::Colour(0xff101011));
		g.fillRoundedRectangle(box, 1.2f * kPx);
		const auto top = down ? cap.translated(0, 0.4f * kPx) : cap;
		juce::ColourGradient bevel(colour("play_pad").brighter(0.25f), box.getTopLeft(), colour("play_pad").darker(0.4f), box.getBottomRight(), false);
		g.setGradientFill(bevel);
		g.fillRoundedRectangle(box.reduced(0.8f * kPx), 1.0f * kPx);
		g.setColour(hover ? colour("play_pad").brighter(0.35f) : colour("play_pad"));
		g.fillRoundedRectangle(top, 0.8f * kPx);
		return;
	}
	// a square cap in a black switch body: flat and matte, its edge a shade darker
	g.setColour(colour("key_bezel"));
	g.fillRoundedRectangle(box, 0.8f * kPx);
	const auto c = k.kind == "red_square" ? colour("red_key") : colour("key_blue");
	const auto top = down ? cap.reduced(0.25f * kPx).translated(0, 0.3f * kPx) : cap;
	const auto face = down ? c.darker(0.25f) : hover ? c.brighter(0.12f) : c;
	g.setColour(face.darker(0.18f));
	g.fillRoundedRectangle(top, 0.6f * kPx);
	g.setColour(face);
	g.fillRoundedRectangle(top.reduced(0.35f * kPx), 0.45f * kPx);
}

float HardwareView::sliderValue(int i) const
{
	const auto *p = m_sliders[size_t(i)].param;
	return p != nullptr ? p->getValue() : 0.0f;
}

float HardwareView::sliderCapY(int i) const { return m_travelBottom - sliderValue(i) * (m_travelBottom - m_travelTop); }

void HardwareView::drawSlider(juce::Graphics &g, const Slider &s, bool hover)
{
	const auto cap = panel()["sliders"]["cap"];
	const int i = int(&s - m_sliders.data());
	const float w = num(cap["width"], 17.0f), d = num(cap["depth"], 7.3f);
	const auto r = juce::Rectangle<float>(w, d).withCentre({s.x, sliderCapY(i)}) * kPx;
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillRoundedRectangle(r.translated(0.6f * kPx, 0.8f * kPx), 0.8f * kPx);
	g.setColour(hover ? colour("slider_cap").brighter(0.3f) : colour("slider_cap"));
	g.fillRoundedRectangle(r, 0.8f * kPx);
	const float stripe = num(cap["stripe"]["depth"], 1.2f) * kPx;
	g.setColour(colour("slider_cap_stripe"));
	g.fillRect(r.withTop(r.getBottom() - stripe - 0.6f * kPx).withHeight(stripe).reduced(0.6f * kPx, 0));
}

void HardwareView::drawKnob(juce::Graphics &g, const Knob &k, bool hover)
{
	const auto base = juce::Rectangle<float>(k.d, k.d).withCentre(k.centre) * kPx;
	const auto top = juce::Rectangle<float>(k.top, k.top).withCentre(k.centre) * kPx;
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillEllipse(base.translated(0.6f * kPx, 0.9f * kPx));
	g.setColour(colour("knob").darker(0.2f));
	g.fillEllipse(base);
	g.setColour(hover ? colour("knob").brighter(0.25f) : colour("knob").brighter(0.08f));
	g.fillEllipse(top);
	// the pointer: 300 degrees of travel, 0 at seven o'clock
	const float value = k.param != nullptr ? k.param->getValue() : 0.0f;
	const float angle = juce::MathConstants<float>::pi * (-5.0f / 6.0f + value * 5.0f / 3.0f);
	const auto c = k.centre * kPx;
	const float r0 = k.top * 0.12f * kPx, r1 = k.top * 0.48f * kPx;
	g.setColour(colour("knob_line"));
	g.drawLine(c.x + r0 * std::sin(angle), c.y - r0 * std::cos(angle), c.x + r1 * std::sin(angle), c.y - r1 * std::cos(angle), 0.7f * kPx);
}

void HardwareView::drawLcd(juce::Graphics &g)
{
	const auto lcd = panel()["lcd"];
	g.setColour(colour(lcd["window_colour"].toString()));
	g.fillRect(toView(boxOf(lcd["window"])));
	const bool on = m_proc.booted() && m_display.on;
	const auto glassMm = boxOf(lcd["glass"]);
	const auto glassColour = colour(lcd["glass_colour"].toString());
	g.setColour(on ? glassColour : glassColour.darker(0.5f));
	g.fillRect(toView(glassMm));
	if (!on)
		return;
	const auto ch = lcd["chars"];
	const auto origin = pointOf(ch["origin"]);
	const float px = num(ch["pitch_x"], 3.55f), py = num(ch["pitch_y"], 5.94f);
	const float cw = num(ch["cell"][0], 2.96f), chh = num(ch["cell"][1], 5.56f);
	const float dotX = num(ch["dot_pitch"][0], 0.6f), dotY = num(ch["dot_pitch"][1], 0.7f);
	const auto ink = colour(ch["ink"].toString()).darker(0.6f);
	// 16 x 2 characters of 5 x 8 dots: codes 0-15 the OS's own characters (CGRAM, eight of them), the
	// rest the HD44780's character ROM, the cursor the eighth row lit. Drawn into an image at the
	// screen's resolution and put down 1:1, centred where the text sits with its corner on a whole
	// screen pixel (common_gotchas.md, "Blurred LCD dots", "Uneven LCD dots"), as machines/r100 draws
	// its LCD. From 2 pixels a dot, where whole ones keep a character's width within a pixel, every
	// dot is the same whole number of pixels and every character the same whole number of pixels from
	// the next (2 x 3 at 1.8x, 3 x 3 at 2.4x: a 120 % window on a 1.5x or 2x screen). Otherwise
	// (1.2 x 1.4 pixels a dot at 1x, under 2 up to 1.5x; 2.4 x 2.8 at 2x, where 2 would narrow a letter
	// by 2 pixels) each dot fills its cell by area, in the ink its dot and gap average to, from each
	// character's corner on a whole pixel: rounded on its own, a dot came out one pixel here and two
	// there.
	const auto &font = m_proc.lcdFont();
	const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
	const float k = kPx * s;                  // screen pixels a millimetre
	const float fx = dotX * k, fy = dotY * k; // screen pixels a dot, its gap included
	const bool byArea = juce::jmin(fx, fy) < 2 || std::abs(5 * (fx - std::round(fx))) > 1;
	int dpx = juce::jmax(1, juce::roundToInt(fx));
	const int dpy = juce::jmax(1, juce::roundToInt(fy));
	const auto advance = [&](int dot) { return juce::jmax(juce::roundToInt(px * k), 5 * dot + 1); };
	while (dpx > 1 && float(15 * advance(dpx) + 5 * dpx) > glassMm.getWidth() * k)
		--dpx;
	const int ax = advance(dpx), ay = juce::jmax(juce::roundToInt(py * k), 8 * dpy + 1);
	const int gap = juce::jmin(dpx, dpy) >= 4 ? 1 : 0; // at 3 it would take over half a dot's area: pale text
	const int w = byArea ? int(std::ceil(px * 15 * k + 5 * fx)) : 15 * ax + 5 * dpx;
	const int h = byArea ? int(std::ceil(py * k + 8 * fy)) : ay + 8 * dpy;
	constexpr int margin = 2;
	juce::Image img(juce::Image::ARGB, w + 2 * margin, h + 2 * margin, true);
	juce::RectangleList<float> blanks, dots;
	for (int row = 0; row < 2; ++row)
		for (int col = 0; col < 16; ++col) {
			const uint8_t c = m_display.text[row][col];
			const uint8_t *rows = c < 16 ? m_display.cgram + (c & 7) * 8 : font.size() == 4096 ? font.data() + c * 16 : nullptr;
			const bool cursor = m_display.cursor == (row ? 0x40 : 0) + col; // the eighth row lit
			const int ox = margin + (byArea ? juce::roundToInt(px * float(col) * k) : col * ax);
			const int oy = margin + (byArea ? juce::roundToInt(py * float(row) * k) : row * ay);
			blanks.addWithoutMerging(byArea ? juce::Rectangle<float>(float(ox), float(oy), 5 * fx, 8 * fy)
			                                : juce::Rectangle<int>(ox, oy, 5 * dpx - gap, 8 * dpy - gap).toFloat());
			for (int y = 0; y < 8; ++y) {
				const int bits = (rows != nullptr ? rows[y] : 0) | (cursor && y == 7 ? 0x1f : 0);
				for (int x = 0; x < 5; ++x)
					if ((bits & (0x10 >> x)) != 0)
						dots.addWithoutMerging(byArea ? juce::Rectangle<float>(float(ox) + fx * float(x), float(oy) + fy * float(y), fx, fy)
						                              : juce::Rectangle<int>(ox + x * dpx, oy + y * dpy, dpx - gap, dpy - gap).toFloat());
			}
		}
	{
		// by area a dot is 0.56 of its 0.6 mm pitch across and 0.66 of its 0.7 down (the cell less the
		// other dots' pitches), over the character's faint shade
		const auto faint = ink.withAlpha(0.06f);
		const float cover = byArea ? (cw - 4 * dotX) / dotX * (chh - 7 * dotY) / dotY : 1.0f;
		juce::Graphics ig(img);
		ig.setColour(faint);
		ig.fillRectList(blanks);
		ig.setColour(glassColour.overlaidWith(faint).interpolatedWith(ink, cover));
		ig.fillRectList(dots);
	}
	const auto mid = toView(juce::Rectangle<float>(origin.x, origin.y, 15 * px + cw, py + chh)).getCentre() * s;
	const float x0 = std::round(mid.x - float(w) / 2) - float(margin), y0 = std::round(mid.y - float(h) / 2) - float(margin);
	const juce::Graphics::ScopedSaveState state(g);
	g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
	g.drawImageTransformed(img, juce::AffineTransform::translation(x0, y0).scaled(1.0f / s));
}

// The rear panel, its own millimetres, drawn at the panel's scale in the middle of the view.
juce::Rectangle<float> HardwareView::rearArea() const
{
	const auto rear = panel()["rear"];
	const float w = num(rear["width"], 495.3f), h = num(rear["height"], 139.7f);
	return {(float(kPanelWidth) / kPx - w) / 2, (float(kPanelHeight) / kPx - h) / 2, w, h};
}

void HardwareView::paintRear(juce::Graphics &g)
{
	// Straight on, as docs/panel.json's "rear" measures it from photos: the case's rear with its
	// flat panel set in, the blue label plate along the bottom with its white rule and legends,
	// the jacks, the power parts.
	const auto &v = panel();
	const auto rear = v["rear"];
	const auto a = rearArea();
	const float H = a.getHeight();
	auto pt = [&](float x, float y) { return juce::Point<float>(x + a.getX(), y + a.getY()) * kPx; };
	auto rect = [&](juce::Rectangle<float> r) { return r.translated(a.getX(), a.getY()) * kPx; };
	auto rule = [&](juce::Path &p, juce::Colour c, float widthMm) {
		g.setColour(c);
		g.strokePath(p, juce::PathStrokeType(widthMm * kPx, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
	};
	auto textWidth = [](const juce::String &t, float capMm) {
		juce::GlyphArrangement ga;
		ga.addLineOfText(legendFont(capMm), t, 0, 0);
		return ga.getBoundingBox(0, -1, true).getWidth() / kPx;
	};
	auto text = [&](const juce::String &t, float x, float y, float capMm, juce::Colour c, float squeezeMm = 0) {
		drawText(g, t, {x + a.getX(), y + a.getY()}, capMm, c, "centre", false, squeezeMm);
	};
	const auto panelCol = colour("rear_panel"), plateCol = colour("rear_plate_blue"), ink = colour("legend_white");
	g.fillAll(juce::Colour(0xff202023));

	// the feet, the case's rear, the flat panel set in it (its edge a lighter line), the screws
	const auto feet = rear["feet"];
	g.setColour(juce::Colour(0xff151517));
	for (const auto &x : *feet["x"].getArray())
		g.fillRoundedRectangle(rect({num(x) - num(feet["size"][0], 23.7f) / 2, H - 2.0f, num(feet["size"][0], 23.7f), num(feet["size"][1], 9.5f) + 2.0f}), 1.5f * kPx);
	g.setColour(panelCol);
	g.fillRoundedRectangle(a * kPx, 3.0f * kPx);
	const auto plate = boxOf(rear["label_plate"]["box"]);
	{
		juce::Path edge;
		const float top = num(rear["inner_panel_top"], 17.2f);
		edge.startNewSubPath(pt(plate.getX(), H));
		edge.lineTo(pt(plate.getX(), top));
		edge.lineTo(pt(plate.getRight(), top));
		edge.lineTo(pt(plate.getRight(), H));
		rule(edge, panelCol.brighter(0.25f), 0.4f);
	}
	for (const auto &sc : *rear["screws"].getArray()) {
		const auto c = pt(num(sc[0]), num(sc[1]));
		const float d = num(sc[2], 4.0f) * kPx;
		g.setColour(panelCol.darker(0.45f));
		g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(c));
		g.setColour(panelCol.brighter(0.2f));
		g.drawEllipse(juce::Rectangle<float>(d, d).withCentre(c), 0.25f * kPx);
		g.setColour(panelCol.darker(0.8f));
		g.drawLine(c.x - d * 0.3f, c.y, c.x + d * 0.3f, c.y, 0.45f * kPx);
		g.drawLine(c.x, c.y - d * 0.3f, c.x, c.y + d * 0.3f, 0.45f * kPx);
	}

	// the vents and the power parts
	for (const auto &u : *rear["upper"].getArray()) {
		const auto kind = u["kind"].toString();
		if (kind == "slots") {
			g.setColour(juce::Colour(0xff121214));
			for (const auto &x : *u["x"].getArray())
				for (const auto &y : *u["rows_y"].getArray())
					g.fillRoundedRectangle(rect(juce::Rectangle<float>(num(u["slot_size"][0]), num(u["slot_size"][1])).withCentre({num(x), num(y)})), 1.0f * kPx);
			continue;
		}
		if (!u.hasProperty("x"))
			continue;
		const auto centre = juce::Point<float>(num(u["x"]), num(u["y"]));
		const auto size = juce::Point<float>(num(u["size"][0], 10.0f), num(u["size"][1], 10.0f));
		const auto r = rect(juce::Rectangle<float>(size.x, size.y).withCentre(centre));
		if (kind == "fuse_holder") { // a red square cap in a black bezel, FUSE printed on it
			g.setColour(juce::Colour(0xff161618));
			g.fillRoundedRectangle(r, 1.2f * kPx);
			const auto cap = r.reduced(2.2f * kPx);
			g.setColour(colour("fuse_red"));
			g.fillRoundedRectangle(cap, 0.8f * kPx);
			text(u["label"].toString(), centre.x, centre.y - size.y / 2 + 2.2f + 4.4f, 2.0f, juce::Colours::white);
		} else if (kind == "rocker_switch") { // black, ON printed on its upper half, OFF on its lower
			const bool on = m_proc.powered();
			g.setColour(juce::Colour(0xff0a0a0b));
			g.fillRoundedRectangle(r, 1.0f * kPx);
			const auto rocker = r.reduced(1.4f * kPx);
			const auto upper = rocker.withHeight(rocker.getHeight() / 2), lower = rocker.withTrimmedTop(rocker.getHeight() / 2);
			const auto raised = on ? lower : upper, pressed = on ? upper : lower;
			const auto lift = m_hoverPower ? juce::Colour(0xff34343a) : juce::Colour(0xff26262a);
			g.setColour(juce::Colour(0xff111113));
			g.fillRect(pressed);
			g.setColour(lift);
			g.fillRect(raised);
			g.setColour(juce::Colours::white.withAlpha(0.12f)); // the raised half's outer edge catches the light
			g.fillRect(on ? raised.withTrimmedTop(raised.getHeight() - 0.6f * kPx) : raised.withHeight(0.6f * kPx));
			text("ON", centre.x, centre.y - size.y / 4 + 1.0f, 2.0f, ink);
			text("OFF", centre.x, centre.y + size.y / 4 + 1.0f, 2.0f, ink);
		} else if (kind == "slide_switch") { // a slot, the slider up, its label printed under it
			g.setColour(juce::Colour(0xff111113));
			g.fillRoundedRectangle(r, 0.6f * kPx);
			g.setColour(juce::Colour(0xff3c3c41));
			g.fillRoundedRectangle(r.reduced(0.8f * kPx).withHeight(r.getHeight() * 0.38f), 0.4f * kPx);
			text(u["label"].toString(), centre.x, centre.y + size.y / 2 - 1.2f, 1.4f, ink, size.x - 0.6f);
		} else if (kind == "iec_c14") { // the mains inlet: its housing, the recess, three pins
			g.setColour(juce::Colour(0xff131315));
			g.fillRoundedRectangle(r, 1.5f * kPx);
			const float w = 23.0f, h = 12.5f, ch = 3.0f;
			juce::Path recess;
			recess.startNewSubPath(pt(centre.x - w / 2, centre.y - h / 2));
			recess.lineTo(pt(centre.x + w / 2, centre.y - h / 2));
			recess.lineTo(pt(centre.x + w / 2, centre.y + h / 2 - ch));
			recess.lineTo(pt(centre.x + w / 2 - ch, centre.y + h / 2));
			recess.lineTo(pt(centre.x - w / 2 + ch, centre.y + h / 2));
			recess.lineTo(pt(centre.x - w / 2, centre.y + h / 2 - ch));
			recess.closeSubPath();
			g.setColour(juce::Colour(0xff050506));
			g.fillPath(recess);
			g.setColour(juce::Colour(0xffa9a9a3));
			for (const auto [dx, dy] : {std::pair{-5.0f, -1.8f}, std::pair{5.0f, -1.8f}, std::pair{0.0f, 2.2f}})
				g.fillRect(rect(juce::Rectangle<float>(1.3f, 4.2f).withCentre({centre.x + dx, centre.y + dy})));
		}
	}

	// the label plate and its white rule: over channels 1-8 the rule is the CHANNEL OUTPUTS bracket,
	// its ends turned down; under the cassette jacks a box holds CASS/SYNC/SMPTE
	g.setColour(plateCol);
	g.fillRect(rect(plate));
	const auto border = rear["label_plate"]["border"];
	const float bl = plate.getX() + num(border["inset_x"], 2.1f), br = plate.getRight() - num(border["inset_x"], 2.1f);
	const float bt = num(border["top"], 103.7f), bb = num(border["bottom"], 137.2f), rad = num(border["radius"], 1.5f), lw = num(border["width"], 0.35f);
	auto jackX = [&](const juce::StringArray &ids, bool last) {
		float x = last ? -1e9f : 1e9f;
		for (const auto &j : m_jacks)
			if (ids.contains(j.id))
				x = last ? juce::jmax(x, j.centre.x) : juce::jmin(x, j.centre.x);
		return x;
	};
	float gapL = br, gapR = br; // where the top rule breaks for the bracket
	for (const auto &b : *rear["brackets"].getArray()) {
		const auto legend = b["text"].toString();
		const auto ids = strings(b.hasProperty("over") ? b["over"] : b["under"]);
		const float x0 = jackX(ids, false), x1 = jackX(ids, true);
		if (x0 > x1)
			continue;
		const float y = num(b["y"]);
		if (b.hasProperty("over")) {
			const float cap = num(b["cap_height"], 2.1f), mid = (x0 + x1) / 2, half = textWidth(legend, cap) / 2 + 1.0f;
			gapL = x0 - 6.7f - 5.8f;
			gapR = x1 + 6.7f + 5.8f;
			juce::Path p;
			p.startNewSubPath(pt(x0 - 10.0f, y + 4.3f));
			p.lineTo(pt(x0 - 6.7f, y));
			p.lineTo(pt(mid - half, y));
			p.startNewSubPath(pt(mid + half, y));
			p.lineTo(pt(x1 + 6.7f, y));
			p.lineTo(pt(x1 + 10.0f, y + 4.3f));
			rule(p, ink, lw);
			text(legend, mid, y + cap / 2, cap, ink);
			int n = 1;
			for (const auto &j : m_jacks)
				if (ids.contains(j.id))
					text(juce::String(n++), j.centre.x, num(b["numbers_y"], 108.6f), 2.3f, ink);
		} else {
			const float reach = num(b["reach"], 8.3f), cap = 1.9f;
			juce::Path p;
			p.startNewSubPath(pt(x0 - reach, bb));
			p.lineTo(pt(x0 - reach, y));
			p.lineTo(pt(x1 + reach, y));
			p.lineTo(pt(x1 + reach, bb));
			rule(p, ink, lw);
			text(legend, (x0 + x1) / 2, (y + bb) / 2 + cap / 2, cap, ink);
		}
	}
	{
		juce::Path p; // from the bracket's left break round the plate to its right break
		p.startNewSubPath(pt(gapL, bt));
		p.lineTo(pt(bl + rad, bt));
		p.quadraticTo(pt(bl, bt), pt(bl, bt + rad));
		p.lineTo(pt(bl, bb - rad));
		p.quadraticTo(pt(bl, bb), pt(bl + rad, bb));
		p.lineTo(pt(br - rad, bb));
		p.quadraticTo(pt(br, bb), pt(br, bb - rad));
		p.lineTo(pt(br, bt + rad));
		p.quadraticTo(pt(br, bt), pt(br - rad, bt));
		p.lineTo(pt(juce::jmin(gapR, br - rad), bt));
		rule(p, ink, lw);
	}

	// the jacks: a nickel hex nut on its bushing, the hole; the DIN sockets: a metal ring, the black
	// face, the pins on their arc
	const auto labels = rear["labels"];
	const float base = num(labels["baseline"], 131.6f), pitch = num(labels["pitch"], 4.8f), labelCap = num(labels["cap_height"], 2.3f);
	for (size_t i = 0; i < m_jacks.size(); ++i) {
		const auto &j = m_jacks[i];
		const auto c = pt(j.centre.x, j.centre.y);
		const bool hover = int(i) == m_hoverJack;
		if (j.kind.startsWith("din")) {
			const float d = j.d * kPx;
			g.setColour(hover ? juce::Colour(0xffb4b4ae) : juce::Colour(0xff8e8e89));
			g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(c));
			g.setColour(colour("din_socket"));
			g.fillEllipse(juce::Rectangle<float>(d, d).reduced(1.0f * kPx).withCentre(c));
			g.setColour(juce::Colour(0xff4a4a50));
			for (int k = 0; k < 5; ++k) { // five on the lower half-circle, the key at the top
				const float ang = juce::MathConstants<float>::pi * float(k) / 4.0f;
				g.fillEllipse(juce::Rectangle<float>(1.1f * kPx, 1.1f * kPx).withCentre(c + juce::Point<float>(std::cos(ang), std::sin(ang)) * (3.6f * kPx)));
			}
			if (j.kind == "din6")
				g.fillEllipse(juce::Rectangle<float>(1.1f * kPx, 1.1f * kPx).withCentre(c));
			g.fillRect(juce::Rectangle<float>(1.6f * kPx, 1.4f * kPx).withCentre(c + juce::Point<float>(0, -5.6f * kPx))); // the key
		} else {
			const bool closed = j.footswitch >= 0 && j.footswitch == m_footswitch;
			const auto nut = hover ? colour("jack_nut").brighter(0.3f) : colour("jack_nut");
			juce::Path hex;
			for (int k = 0; k < 6; ++k) {
				const float ang = juce::MathConstants<float>::pi / 3.0f * float(k);
				const auto p = c + juce::Point<float>(std::cos(ang), std::sin(ang)) * (j.d / 2 * kPx);
				k == 0 ? hex.startNewSubPath(p) : hex.lineTo(p);
			}
			hex.closeSubPath();
			g.setColour(nut);
			g.fillPath(hex);
			g.setColour(nut.darker(0.35f));
			g.fillEllipse(juce::Rectangle<float>(10.0f * kPx, 10.0f * kPx).withCentre(c));
			g.setColour(nut.darker(0.1f));
			g.fillEllipse(juce::Rectangle<float>(8.6f * kPx, 8.6f * kPx).withCentre(c));
			g.setColour(juce::Colour(0xff0c0c0d));
			g.fillEllipse(juce::Rectangle<float>(6.4f * kPx, 6.4f * kPx).withCentre(c));
			if (closed) { // a footswitch's plug in it
				g.setColour(juce::Colour(0xff1c1c1e));
				g.fillEllipse(juce::Rectangle<float>(11.0f * kPx, 11.0f * kPx).withCentre(c));
				g.setColour(lemus::panel::col::accent);
				g.drawEllipse(juce::Rectangle<float>(11.0f * kPx, 11.0f * kPx).withCentre(c), 0.5f * kPx);
			}
		}
		float y = base;
		for (const auto &l : j.label) {
			text(l, j.centre.x, y, labelCap, ink, 17.0f);
			y += pitch;
		}
	}
	drawCables(g);
}

// The cables: MIX OUT's to the main output always, and one in each output jack it was clicked
// into, hanging below the panel to a tag naming the DAW output it reaches (dashed and grey while
// the DAW has that output off: the channel then goes nowhere).
void HardwareView::drawCables(juce::Graphics &g)
{
	const auto a = rearArea();
	juce::Graphics::ScopedSaveState s(g);
	g.addTransform(juce::AffineTransform::scale(kPx));
	for (const auto &j : m_jacks) {
		const bool main = j.id == "mix_out", in = j.id == "sample_input";
		if (in ? !m_proc.sampleInputPlugged() : !main && (j.output < 0 || !m_proc.cable(j.output)))
			continue;
		const auto c = j.centre + a.getPosition();
		const bool on = main || in || m_proc.outputOn(j.output);
		// two rows of tags, so neighbours don't touch (MIX OUT's between SAMPLE INPUT's and channel 1's)
		const float tx = c.x, ty = a.getBottom() + (in || (!main && j.output % 2 == 0) ? 12.0f : 26.0f);
		juce::Path p;
		p.startNewSubPath(c.translated(0, 2));
		p.cubicTo(c.x, c.y + 14, tx, ty - 8, tx, ty);
		g.setColour(juce::Colour(0xff151517));
		g.strokePath(p, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		g.setColour(juce::Colour(0xff4a4c52));
		g.strokePath(p, juce::PathStrokeType(0.6f), juce::AffineTransform::translation(-0.6f, 0));
		// the plug in the jack, end-on: its knurled ring and the black boot
		g.setColour(juce::Colour(0xff8e9095));
		g.fillEllipse(c.x - 6.2f, c.y - 6.2f, 12.4f, 12.4f);
		g.setColour(juce::Colour(0xffb9bbbf));
		g.fillEllipse(c.x - 4.8f, c.y - 4.8f, 9.6f, 9.6f);
		g.setColour(juce::Colour(0xff161618));
		g.fillEllipse(c.x - 3.4f, c.y - 3.4f, 6.8f, 6.8f);
		// its tag
		const juce::String text = main ? juce::String("Main out") : in ? juce::String("Sample in") : j.output == 8 ? juce::String("Metronome") : "Out " + juce::String(j.output + 1);
		const auto colour = main || in ? juce::Colour(0xff7aa2f7) : on ? lemus::panel::col::accent : juce::Colour(0xff9aa4b1);
		const juce::Rectangle<float> tag(tx - 13, ty, 26, 9);
		g.setColour(juce::Colour(0xff1b1d21));
		g.fillRoundedRectangle(tag, 1.6f);
		g.setColour(colour);
		juce::Path outline;
		outline.addRoundedRectangle(tag.reduced(0.25f), 1.6f);
		if (on)
			g.strokePath(outline, juce::PathStrokeType(0.5f));
		else {
			juce::Path dashed;
			const float dash[] = {1.2f, 0.8f};
			juce::PathStrokeType(0.5f).createDashedStroke(dashed, outline, dash, 2);
			g.fillPath(dashed);
		}
		g.setFont(sp12::fonts::mono(4.2f, 1));
		g.drawText(text, tag, juce::Justification::centred);
	}
}

juce::String HardwareView::inputTip() const
{
	if (!m_proc.standalone())
		return lemus::panel::inputTip("SAMPLE INPUT");
	return m_proc.standaloneInputOn() ? "SAMPLE INPUT: your audio input is in the jack. Click to pull it out"
	                                  : "SAMPLE INPUT: nothing in the jack. Click to plug in your audio input (Options, Audio/MIDI Settings: which one)";
}

juce::String HardwareView::status() const
{
	if (!m_proc.romLoaded())
		return "NO ROMS: add the SP-12's sound ROMs and level PROM to the ROM folder";
	if (m_proc.voiceMode())
		return lemus::panel::voiceModeStatus("Program ROMs", true);
	if (!m_proc.powered())
		return "OFF: the POWER switch is on the rear";
	if (!m_proc.booted())
		return "STARTING: the firmware is starting";
	if (m_footswitch >= 0) {
		static const char *names[3] = {"TAP/AUTO REPEAT", "STEP/END REPEAT", "RUN/STOP"};
		return juce::String(names[m_footswitch]) + " footswitch closed";
	}
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) { return m_keys[size_t(i)].name; }));
	if (m_proc.standaloneInputError().isNotEmpty())
		return "SAMPLE INPUT: " + m_proc.standaloneInputError();
	if (m_display.segment >= 0)
		return "SEGMENT " + juce::String(m_display.segment + 1) + "   " + juce::String(m_display.bpm, 1) + " BPM";
	if (m_proc.synced() && !m_proc.patterns())
		return m_display.syncMidi ? "SYNC: HOST runs the SP-12 from the DAW (it starts from its top, at a bar line)"
		                          : "SYNC: HOST waits for the SP-12's own SYNC 2 (MIDI), set once it stops";
	return {};
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	const auto sync = lemus::panel::syncOf(m_proc.synced(), m_proc.patterns());
	const bool in = m_proc.sampleInputPlugged();
	m_bar.setTip(m_barIn, inputTip());
	lemus::panel::drawInputPill(g, m_bar[m_barIn], "SAMPLE INPUT", !m_proc.standalone() ? lemus::panel::kDawSideChain : in ? "ON" : "OFF", in,
	                            m_hoverBar == m_barIn, barMono());
	if (m_barSync >= 0)
		lemus::panel::drawSyncPill(g, m_bar[m_barSync], lemus::panel::syncText(sync), sync != lemus::panel::Sync::Off, m_hoverBar == m_barSync, barMono());
	lemus::panel::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() ? lemus::panel::col::accent : lemus::panel::col::status);
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

void HardwareView::drawTip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	if (m_rear) {
		const auto a = rearArea();
		if (m_hoverPower) {
			text = m_proc.powered() ? "POWER: on. Click to switch off (the battery keeps the memory and the samples)"
			                        : "POWER: off. Click to switch on (the firmware starts again)";
			for (const auto &u : *panel()["rear"]["upper"].getArray())
				if (u["kind"].toString() == "rocker_switch")
					at = juce::Point<float>(num(u["x"]) + a.getX(), num(u["y"]) + a.getY() + num(u["size"][1]) / 2 + 1.5f) * kPx;
		} else if (m_hoverJack >= 0) {
			const auto &j = m_jacks[size_t(m_hoverJack)];
			if (j.footswitch >= 0)
				text = j.label.joinIntoString(" ").replace("/ ", "/") + " footswitch: click to close it";
			else if (j.output >= 0) {
				const juce::String jackName = j.output == 8 ? "MET OUT" : "Channel " + juce::String(j.output + 1) + " output";
				const juce::String out = j.output == 8 ? "Metronome" : "Out " + juce::String(j.output + 1);
				const juce::String inMix = j.output == 8 ? "the click goes nowhere" : "the channel is in the mix";
				if (!m_proc.cable(j.output))
					text = jackName + ": no cable, " + inMix + ". Click to plug one in: the DAW's \"" + out + "\"";
				else if (m_proc.outputOn(j.output))
					text = jackName + ": cable in, on the DAW's \"" + out + "\"" + (j.output == 8 ? "" : ", out of the mix") + ". Click to pull it out";
				else
					text = jackName + ": cable in, but the DAW has \"" + out + "\" off, so it goes nowhere. Click to pull it out";
			} else if (j.id == "mix_out")
				text = "MIX OUT: the main output, always connected";
			else if (j.id == "sample_input")
				text = inputTip();
			else if (j.id == "midi_in" || j.id == "midi_out" || j.id == "midi_thru")
				text = j.label.joinIntoString(" ") + ": the host's MIDI";
			else
				text = j.label.joinIntoString(" ") + ": not connected";
			at = juce::Point<float>(j.centre.x + a.getX(), j.centre.y + a.getY() + j.d / 2 + 1.0f) * kPx;
		} else
			return;
	} else if (const int s = m_dragSlider >= 0 ? m_dragSlider : m_hoverSlider; s >= 0) {
		const auto &sl = m_sliders[size_t(s)];
		text = "Slider " + juce::String(s + 1) + "  " + (sl.param != nullptr ? sl.param->getCurrentValueAsText() : juce::String());
		at = {sl.x * kPx, (m_travelBottom + 4.0f) * kPx};
	} else if (const int k = m_dragKnob >= 0 ? m_dragKnob : m_hoverKnob; k >= 0) {
		const auto &knob = m_knobs[size_t(k)];
		text = knob.name + "  " + (knob.param != nullptr ? knob.param->getCurrentValueAsText() : juce::String());
		at = {knob.centre.x * kPx, (knob.centre.y + knob.d / 2 + 1.0f) * kPx};
	} else if (m_hoverKey >= 0) {
		const auto &key = m_keys[size_t(m_hoverKey)];
		text = key.name;
		for (const auto &c : computerKeys())
			if (key.id == c.id)
				text << "   (" << c.shown << ")";
		at = {key.box.getCentreX() * kPx, (key.box.getBottom() + 0.8f) * kPx};
	} else
		return;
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
	const auto cap = panel()["sliders"]["cap"];
	for (size_t i = 0; i < m_sliders.size(); ++i) {
		const auto r = juce::Rectangle<float>(num(cap["width"], 17.0f), num(cap["depth"], 7.3f)).withCentre({m_sliders[i].x, sliderCapY(int(i))});
		const auto slot = juce::Rectangle<float>(m_sliders[i].x - 3.0f, m_travelTop - 2.0f, 6.0f, m_travelBottom - m_travelTop + 4.0f);
		if (r.expanded(0.8f).contains(mm) || slot.contains(mm))
			return int(i);
	}
	return -1;
}

int HardwareView::knobAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_knobs.size(); ++i)
		if (mm.getDistanceFrom(m_knobs[i].centre) < m_knobs[i].d / 2 + 0.5f)
			return int(i);
	return -1;
}

int HardwareView::jackAt(juce::Point<float> mm) const
{
	const auto a = rearArea();
	for (size_t i = 0; i < m_jacks.size(); ++i)
		if (mm.getDistanceFrom(m_jacks[i].centre + a.getPosition()) < m_jacks[i].d / 2 + 0.8f)
			return int(i);
	return -1;
}

bool HardwareView::powerAt(juce::Point<float> mm) const
{
	const auto a = rearArea();
	for (const auto &u : *panel()["rear"]["upper"].getArray())
		if (u["kind"].toString() == "rocker_switch")
			return juce::Rectangle<float>(num(u["size"][0]), num(u["size"][1])).withCentre({num(u["x"]) + a.getX(), num(u["y"]) + a.getY()}).expanded(1.0f).contains(mm);
	return false;
}

void HardwareView::setHover(juce::Point<float> at)
{
	const auto mm = toMm(at);
	const bool onPanel = at.y < float(kPanelHeight);
	const auto hover = [this] { return std::make_tuple(m_hoverSlider, m_hoverKnob, m_hoverKey, m_hoverJack, m_hoverPower, m_hoverBar); };
	const auto before = hover();
	m_hoverSlider = onPanel && !m_rear ? sliderAt(mm) : -1;
	m_hoverKnob = onPanel && !m_rear && m_hoverSlider < 0 ? knobAt(mm) : -1;
	m_hoverKey = onPanel && !m_rear && m_hoverSlider < 0 && m_hoverKnob < 0 ? keyAt(mm) : -1;
	m_hoverJack = onPanel && m_rear ? jackAt(mm) : -1;
	m_hoverPower = onPanel && m_rear && powerAt(mm);
	m_hoverBar = onPanel ? -1 : m_bar.hit(at);
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKey = m_hoverSlider = m_hoverKnob = m_hoverJack = m_hoverBar = -1;
	m_hoverPower = false;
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
		else if (hit == m_barIn)
			m_proc.setStandaloneInput(!m_proc.standaloneInputOn());
		else if (hit >= 0 && hit == m_barSync) {
			m_syncList.open(*this, m_bar[m_barSync],
			                lemus::panel::syncLines(m_proc.params().getParameter(SP12Processor::kSyncId), m_proc.params().getParameter(SP12Processor::kPatternsId), lemus::panel::syncOf(m_proc.synced(), m_proc.patterns()), m_proc.standalone(), !m_proc.voiceMode()), barMono());
		}
		else if (hit == m_barRear)
			m_rear = !m_rear;
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (m_rear) {
		if (powerAt(mm))
			m_proc.setPowered(!m_proc.powered());
		else if (const int j = jackAt(mm); j >= 0 && m_jacks[size_t(j)].footswitch >= 0) {
			m_footswitch = m_jacks[size_t(j)].footswitch;
			m_proc.setFootswitch(m_footswitch, true);
		} else if (j >= 0 && m_jacks[size_t(j)].output >= 0) {
			const int o = m_jacks[size_t(j)].output;
			m_proc.setCable(o, !m_proc.cable(o));
		} else if (j >= 0 && m_jacks[size_t(j)].id == "sample_input")
			m_proc.setStandaloneInput(!m_proc.standaloneInputOn());
		repaint();
		return;
	}
	if (const int s = sliderAt(mm); s >= 0 && m_sliders[size_t(s)].param != nullptr) {
		m_dragSlider = s;
		m_dragStart = e.position.y;
		m_dragValue = sliderValue(s);
		auto *p = m_sliders[size_t(s)].param;
		p->beginChangeGesture();
		// a click on the slot away from the cap moves the cap there
		const float capY = sliderCapY(s);
		if (std::abs(mm.y - capY) > 4.0f) {
			m_dragValue = juce::jlimit(0.0f, 1.0f, (m_travelBottom - mm.y) / (m_travelBottom - m_travelTop));
			p->setValueNotifyingHost(m_dragValue);
		}
		return;
	}
	if (const int k = knobAt(mm); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		m_dragKnob = k;
		m_dragStart = e.position.y;
		m_dragValue = m_knobs[size_t(k)].param->getValue();
		m_knobs[size_t(k)].param->beginChangeGesture();
		return;
	}
	m_softPress = e.mods.isShiftDown();
	if (const int k = keyAt(mm); k >= 0 && m_held.mouseDown(k, e.mods))
		m_mouseKey = k;
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	const float fine = e.mods.isShiftDown() ? 0.1f : 1.0f;
	if (m_dragSlider >= 0) {
		m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + fine * (m_dragStart - e.position.y) / ((m_travelBottom - m_travelTop) * kPx));
		m_dragStart = e.position.y;
		m_sliders[size_t(m_dragSlider)].param->setValueNotifyingHost(m_dragValue);
		repaint();
	} else if (m_dragKnob >= 0) {
		m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + fine * (m_dragStart - e.position.y) / 200.0f);
		m_dragStart = e.position.y;
		m_knobs[size_t(m_dragKnob)].param->setValueNotifyingHost(m_dragValue);
		repaint();
	}
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_dragSlider >= 0) {
		m_sliders[size_t(m_dragSlider)].param->endChangeGesture();
		m_dragSlider = -1;
	}
	if (m_dragKnob >= 0) {
		m_knobs[size_t(m_dragKnob)].param->endChangeGesture();
		m_dragKnob = -1;
	}
	if (m_mouseKey >= 0) {
		m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
	}
	if (m_footswitch >= 0) {
		m_proc.setFootswitch(m_footswitch, false);
		m_footswitch = -1;
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	if (m_rear)
		return;
	juce::RangedAudioParameter *p = nullptr;
	const auto mm = toMm(e.position);
	if (const int s = sliderAt(mm); s >= 0)
		p = m_sliders[size_t(s)].param;
	else if (const int k = knobAt(mm); k >= 0)
		p = m_knobs[size_t(k)].param;
	if (p != nullptr) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->getDefaultValue());
		p->endChangeGesture();
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	if (m_rear)
		return;
	juce::RangedAudioParameter *p = nullptr;
	const auto mm = toMm(e.position);
	if (const int s = sliderAt(mm); s >= 0)
		p = m_sliders[size_t(s)].param;
	else if (const int k = knobAt(mm); k >= 0)
		p = m_knobs[size_t(k)].param;
	if (p != nullptr) {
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
	const char *id = nullptr;
	if (lemus::panel::spaceIsOurs(k))
		id = "run_stop";
	else if (k.getKeyCode() == juce::KeyPress::spaceKey)
		return false; // the host's transport
	else {
		const auto us = lemus::panel::usKey(k);
		for (const auto &c : computerKeys())
			if ((c.ch != 0 && us == c.ch) || (c.ch == 0 && k.getKeyCode() == c.code)) {
				id = c.id;
				break;
			}
		if (id == nullptr && !k.getModifiers().isCommandDown()) {
			const auto typed = juce::CharacterFunctions::toLowerCase(k.getTextCharacter());
			if (typed == 'r')
				id = "record_edit";
			else if (typed == 't')
				id = "tap_repeat";
		}
	}
	if (id == nullptr)
		return false;
	m_softPress = k.getModifiers().isShiftDown();
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (m_keys[i].id == id) {
			m_held.keyDown(k.getKeyCode(), int(i));
			return true;
		}
	return false;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

void HardwareView::focusLost(FocusChangeType) { m_held.focusLost(); }

} // namespace sp12
