#include "HardwareView.h"
#include "Fonts.h"
#include "Scales.h"

#include <A3630Panel.h>

#include <cmath>
#include <tuple>

namespace a3630 {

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
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(A3630Panel::panel_json, A3630Panel::panel_jsonSize));
	return v;
}

float num(const juce::var &v, float fallback = 0) { return v.isVoid() ? fallback : float(double(v)); }
juce::Rectangle<float> boxOf(const juce::var &v) { return {num(v[0]), num(v[1]), num(v[2]), num(v[3])}; }
juce::Colour colour(const juce::String &name)
{
	const auto s = panel()["colours"][juce::Identifier(name)].toString();
	return juce::Colour::fromString("ff" + s.fromFirstOccurrenceOf("#", false, false));
}
float channelOffset(int channel) { return channel == 1 ? num(panel()["channel_b"]) : 0.0f; }

// Where a channel's LED k sits (mm): 0-11 the GR row left to right, 12-23 the I/O row, 24 the gate's
// OPEN, 25 its CLOSE.
juce::Point<float> ledCentre(int ch, int k)
{
	const auto leds = panel()["leds"];
	const float dx = channelOffset(ch), y = num(leds["y"]), pitch = num(leds["pitch"]);
	if (k < 12)
		return {num(leds["gr_first"]) + dx + pitch * float(k), y};
	if (k < 24)
		return {num(leds["io_first"]) + dx + pitch * float(k - 12), y};
	return {num(leds["gate"][k - 24]) + dx, y};
}

// The front's legends (Michroma, thickened) and the rear's (Nimbus Sans Narrow Bold).
enum class Face { Front, Rear };

juce::Font faceFont(Face f, float height) { return f == Face::Front ? fonts::legend(height) : fonts::narrow(height); }

// A face's cap height as a share of the font's height, measured once: the ink's height, not the line's.
float capRatio(Face f)
{
	auto measure = [](Face face) {
		juce::GlyphArrangement ga;
		ga.addLineOfText(faceFont(face, 100.0f), "H", 0, 0);
		juce::Path p;
		ga.createPath(p);
		const float h = p.getBounds().getHeight();
		return h > 0 ? h / 100.0f : 0.72f;
	};
	static const float front = measure(Face::Front), rear = measure(Face::Rear);
	return f == Face::Front ? front : rear;
}

juce::GlyphArrangement shaped(const juce::String &text, float capMm, Face f)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(faceFont(f, capMm * kPx / capRatio(f)), text, 0, 0);
	return ga;
}

juce::Rectangle<float> inkOf(const juce::GlyphArrangement &ga)
{
	juce::Path p;
	ga.createPath(p);
	return p.getBounds();
}

float textWidthMm(const juce::String &text, float capMm, Face f = Face::Front) { return inkOf(shaped(text, capMm, f)).getWidth() / kPx; }

// One line with its cap height centred on `midY` (mm): left of, centred on or right of x; or squeezed
// into [x, x + width] when width is given and the line is wider (fit: stretched or squeezed to it).
// The front's face is a heavy extended sans: Michroma's regular strokes are thickened to it, bold more.
void drawLegend(juce::Graphics &g, const juce::String &text, float x, float midY, float capMm, juce::Colour c,
                juce::Justification just = juce::Justification::horizontallyCentred, float width = 0, bool bold = false, bool fit = false,
                Face face = Face::Front)
{
	auto ga = shaped(text, capMm, face);
	const auto bounds = inkOf(ga);
	float sx = 1;
	if (width > 0 && bounds.getWidth() > 0 && (fit || bounds.getWidth() > width * kPx))
		sx = width * kPx / bounds.getWidth();
	const float w = bounds.getWidth() * sx;
	float left = x * kPx;
	if (just.testFlags(juce::Justification::horizontallyCentred))
		left -= w / 2;
	else if (just.testFlags(juce::Justification::right))
		left -= w;
	const float baseline = midY * kPx + capMm * kPx / 2;
	const auto t = juce::AffineTransform::translation(-bounds.getX(), 0).scaled(sx, 1).translated(left, baseline);
	juce::Path p;
	ga.createPath(p);
	p.applyTransform(t);
	g.setColour(c);
	g.fillPath(p);
	if (face == Face::Front)
		g.strokePath(p, juce::PathStrokeType(capMm * kPx * (bold ? 0.14f : 0.09f)));
}

// Lines split at '\n', stacked about midY.
void drawLines(juce::Graphics &g, const juce::String &text, float x, float midY, float capMm, juce::Colour c)
{
	juce::StringArray lines;
	lines.addLines(text);
	const float step = capMm * 1.45f;
	float y = midY - step * float(lines.size() - 1) / 2;
	for (const auto &l : lines) {
		drawLegend(g, l, x, y, capMm, c);
		y += step;
	}
}

juce::Point<float> linesSize(const juce::String &text, float capMm)
{
	juce::StringArray lines;
	lines.addLines(text);
	float w = 0;
	for (const auto &l : lines)
		w = juce::jmax(w, textWidthMm(l, capMm));
	return {w, capMm + capMm * 1.45f * float(lines.size() - 1)};
}

// The switch legends' marks: the position pressed in an open half-round, the one out a filled one.
void drawMark(juce::Graphics &g, float x, float y, bool filled, juce::Colour c)
{
	const float h = 1.25f * kPx, w = 0.75f * kPx;
	juce::Path p;
	p.startNewSubPath(x * kPx - w / 2, y * kPx - h / 2);
	p.quadraticTo(x * kPx + w / 2 + w * 0.3f, y * kPx - h / 2, x * kPx + w / 2 + w * 0.3f, y * kPx);
	p.quadraticTo(x * kPx + w / 2 + w * 0.3f, y * kPx + h / 2, x * kPx - w / 2, y * kPx + h / 2);
	p.closeSubPath();
	g.setColour(c);
	if (filled)
		g.fillPath(p);
	else
		g.strokePath(p, juce::PathStrokeType(0.22f * kPx));
}

const char *switchTitle(const juce::String &name)
{
	if (name == "peak")
		return "PEAK/RMS";
	if (name == "knee")
		return "HARD KNEE/SOFT KNEE";
	if (name == "meter")
		return "INPUT/OUTPUT display";
	return "BYPASS/COMP";
}

juce::String knobTitle(const juce::String &name)
{
	if (name == "gate")
		return "GATE THRESHOLD";
	if (name == "rate")
		return "GATE RATE";
	return name.toUpperCase();
}

} // namespace

HardwareView::HardwareView(A3630Processor &p) : m_proc(p)
{
	const auto &v = panel();
	for (int ch = 0; ch < 2; ++ch) {
		const float dx = channelOffset(ch);
		for (const auto &k : *v["knobs"].getArray()) {
			const auto name = k["name"].toString();
			m_knobs.push_back({name, knobTitle(name), ch, {num(k["x"]) + dx, num(v["knob"]["y"])}, &k["marks"],
			                   p.params().getParameter(A3630Processor::id(ch, name.toRawUTF8()))});
		}
		for (const auto &s : *v["switches"].getArray()) {
			const auto name = s["name"].toString();
			m_switches.push_back({switchTitle(name), ch, {num(s["x"]) + dx, num(s["y"])}, p.params().getParameter(A3630Processor::id(ch, name.toRawUTF8()))});
		}
	}
	m_switches.push_back({"STEREO LINK/DUAL MONO", -1, {num(v["link"]["x"]), num(v["link"]["y"])}, p.params().getParameter("link")});
	const auto &rear = v["rear"];
	const float rx = num(rear["chassis"][0]);
	for (const auto &c : *rear["switches"].getArray()) {
		const int ch = int(c["channel"]);
		m_rearSwitches.push_back({ch, {rx + num(c["x"]), num(rear["switch_y"])}, p.params().getParameter(A3630Processor::id(ch, "level"))});
	}
	for (const auto &j : *rear["jacks"].getArray())
		if (j["kind"].toString() == "sidechain") {
			const int ch = int(j["channel"]);
			m_rearJacks.push_back({ch, {rx + num(j["x"]), num(rear["jack_y"])}, p.params().getParameter(A3630Processor::id(ch, "sidechain"))});
		}
	m_power = boxOf(v["power"]["rocker"]);
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: each channel's -10dBV/+4dBu IN/OUT LEVEL switch and SIDE CHAIN jack");
	setWantsKeyboardFocus(true);
	setOpaque(true);
	timerCallback();
	startTimerHz(30);
}

HardwareView::~HardwareView() { stopTimer(); }

// Repaints only what changed: an LED whose light moved, the whole panel when a control (the host's
// automation, POWER) or the side-chain bus did. At rest nothing is repainted.
void HardwareView::timerCallback()
{
	const auto &ps = m_proc.getParameters();
	bool whole = m_shown.size() != size_t(ps.size()) || m_shownSideChain != m_proc.sideChainOn();
	m_shown.resize(size_t(ps.size()));
	for (int i = 0; i < ps.size(); ++i) {
		const float v = ps[i]->getValue();
		if (v != m_shown[size_t(i)]) {
			m_shown[size_t(i)] = v;
			whole = true;
		}
	}
	m_shownSideChain = m_proc.sideChainOn();

	const float glow = num(panel()["leds"]["d"], 3.0f) * 1.7f; // drawLed's halo
	for (int ch = 0; ch < 2; ++ch) {
		const auto &l = m_proc.lamps(ch);
		for (int k = 0; k < 26; ++k) {
			const auto &src = k < 12 ? l.gr[size_t(11 - k)] : k < 24 ? l.io[size_t(k - 12)] : k == 24 ? l.open : l.close;
			const float v = src.load(std::memory_order_relaxed);
			float &shown = m_lit[ch].at(k);
			// under a step of the colour's 8 bits it looks the same; off and full always land
			if (v == shown || (std::abs(v - shown) < 1.0f / 256 && v > 0 && v < 1))
				continue;
			shown = v;
			if (!whole && !m_rear)
				repaint(toView(juce::Rectangle<float>(glow, glow).withCentre(ledCentre(ch, k))).expanded(2).getSmallestIntegerContainer());
		}
	}
	if (whole)
		repaint();
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_rear)
		paintRear(g);
	else
		paintFront(g);
	drawBar(g);
	if (m_help) {
		lemus::panel::drawHelp(g, getLocalBounds().toFloat(), "3630",
		                       {"CHANNEL A, B  the left and right sides; a mono track goes through A",
		                        "Switches      click: in or out; in is PEAK, HARD KNEE, INPUT, BYPASS, STEREO LINK",
		                        "STEREO LINK   channel A's controls set both (B's knobs and switches do nothing)",
		                        "POWER         click: on or off",
		                        "REAR          IN/OUT LEVEL, click: -10dBV or +4dBu; SIDE CHAIN, click: plug in or out",
		                        "SIDE CHAIN    plugged: that channel's detector and gate hear the host's side-chain (A its left, B its right)"},
		                       barMono(), false);
	} else {
		drawTip(g);
	}
}

void HardwareView::paintFront(juce::Graphics &g)
{
	const auto &v = panel();
	const auto face = colour("face"), legend = colour("legend");
	g.fillAll(face);

	// the rack ears, their slots
	const auto ears = v["ears"];
	g.setColour(colour("ear"));
	for (const char *side : {"left", "right"}) {
		const float x0 = num(ears[side][0]), x1 = num(ears[side][1]);
		g.fillRect(toView({x0, 0, x1 - x0, 44.45f}));
	}
	for (const char *side : {"left", "right"})
		for (const auto &sy : *ears["slot_y"].getArray()) {
			const float a = num(ears["slot_x"][0]), b = num(ears["slot_x"][1]);
			const float x0 = std::string(side) == "left" ? a : 482.6f - b, x1 = std::string(side) == "left" ? b : 482.6f - a;
			const auto r = toView({x0, num(sy[0]), x1 - x0, num(sy[1]) - num(sy[0])});
			g.setColour(colour("slot"));
			g.fillRoundedRectangle(r, r.getHeight() / 2);
			g.setColour(juce::Colours::white.withAlpha(0.06f));
			g.drawRoundedRectangle(r, r.getHeight() / 2, 1.0f);
		}

	// the maker's mark and the name: the user's artwork, or none
	for (const char *place : {"logo", "name"})
		if (const auto it = m_logos.find(v[place]["mark"].toString()); it != m_logos.end()) {
			if (it->second.picture != nullptr) {
				it->second.picture->drawWithin(g, toView(boxOf(v[place]["box"])));
			} else {
				g.setColour(legend);
				g.fillPath(it->second.outline, juce::AffineTransform::scale(kPx));
			}
		}
	for (const auto &t : *v["texts"].getArray()) {
		const float x0 = num(t["x0"]), x1 = num(t["x1"]);
		drawLegend(g, t["text"].toString(), x0, num(t["y"]), num(t["cap"]), legend, juce::Justification::left, x1 - x0, bool(t["bold"]), true);
	}

	// POWER: a black rocker in its bezel, the pressed half shaded
	{
		const auto r = toView(m_power);
		g.setColour(juce::Colour(0xff050506));
		g.fillRoundedRectangle(r.expanded(0.6f * kPx), 0.8f * kPx);
		g.setColour(colour("rocker"));
		g.fillRoundedRectangle(r, 0.6f * kPx);
		const bool on = m_proc.powered();
		auto top = r.withHeight(r.getHeight() / 2), bottom = r.withTrimmedTop(r.getHeight() / 2);
		g.setColour(juce::Colours::white.withAlpha(0.10f));
		g.fillRect((on ? top : bottom).reduced(0.5f * kPx, 0.4f * kPx));
		g.setColour(juce::Colours::white.withAlpha(0.22f));
		g.drawLine(r.getX() + 2, (on ? r.getY() : r.getCentreY()) + 1.5f, r.getRight() - 2, (on ? r.getY() : r.getCentreY()) + 1.5f, 1.0f);
		if (m_hoverPower) {
			g.setColour(lemus::panel::col::accent.withAlpha(0.5f));
			g.drawRoundedRectangle(r.expanded(0.9f * kPx), 0.9f * kPx, 1.5f);
		}
	}

	for (int ch = 0; ch < 2; ++ch)
		paintChannel(g, ch);

	// STEREO LINK, between the channels
	{
		const auto l = v["link"];
		const float cap = num(v["switch_legend_cap"]);
		const auto &lines = *l["lines"].getArray();
		for (int i = 0; i < lines.size(); ++i)
			drawLegend(g, lines[i].toString(), num(l["text_x"]), num(l["lines_y"][i]), cap, legend, juce::Justification::left);
		drawMark(g, num(l["mark_x"]), num(l["lines_y"][int(l["mark_line"])]), false, legend);
		const auto &below = *l["below"].getArray();
		for (int i = 0; i < below.size(); ++i)
			drawLegend(g, below[i].toString(), num(l["text_x"]), num(l["below_y"][i]), cap, legend, juce::Justification::left);
		drawMark(g, num(l["mark_x"]), num(l["below_y"][int(l["below_mark_line"])]), true, legend);
	}
	for (int i = 0; i < int(m_switches.size()); ++i)
		drawSwitch(g, m_switches[size_t(i)], i == m_hoverSwitch);
	for (int i = 0; i < int(m_knobs.size()); ++i)
		drawKnob(g, m_knobs[size_t(i)], i == m_hoverKnob || i == m_dragKnob);
}

void HardwareView::paintChannel(juce::Graphics &g, int ch)
{
	const auto &v = panel();
	const float dx = channelOffset(ch);
	const auto legend = colour("legend");

	// the rules between the sections
	g.setColour(colour("rule"));
	const auto sep = v["separators"];
	for (const auto &x : *sep["x"].getArray())
		g.fillRect(toView({num(x) + dx - num(sep["w"]) / 2, num(sep["y"][0]), num(sep["w"]), num(sep["y"][1]) - num(sep["y"][0])}));

	// the knobs' names in their boxes
	const auto boxes = v["boxes"];
	const float by0 = num(boxes["y"][0]), by1 = num(boxes["y"][1]), gap = num(boxes["gap"]);
	for (const auto &b : *boxes["items"].getArray()) {
		const float x0 = num(b["from"]) + dx + gap, x1 = num(b["to"]) + dx - gap;
		g.setColour(colour("box"));
		g.fillRect(toView({x0, by0, x1 - x0, by1 - by0}));
		drawLegend(g, b["text"].toString(), (x0 + x1) / 2, (by0 + by1) / 2, num(boxes["cap"]), colour("box_ink"),
		           juce::Justification::horizontallyCentred, x1 - x0 - 1.0f);
	}
	const auto title = v["channel_title"];
	drawLegend(g, title["text"].toString() + (ch == 0 ? " A" : " B"), num(title["x"]) + dx, num(title["y"]), num(title["cap"]), legend);

	// the switches' legends
	const float scap = num(v["switch_legend_cap"]);
	for (const auto &s : *v["switches"].getArray()) {
		for (int i = 0; i < 2; ++i)
			drawLegend(g, s["lines"][i].toString(), num(s["text_x"]) + dx, num(s["lines_y"][i]), scap, legend, juce::Justification::left);
		drawMark(g, num(s["mark_x"]) + dx, num(s["lines_y"][0]), false, legend);
		drawMark(g, num(s["mark_x"]) + dx, num(s["lines_y"][1]), true, legend);
	}

	// the LED windows, the LEDs as lit, the numbers under them
	g.setColour(colour("window"));
	for (const char *w : {"gr", "io", "gate"}) {
		auto r = boxOf(v["windows"][w]);
		g.fillRoundedRectangle(toView(r.translated(dx, 0)), 0.5f * kPx);
	}
	const auto leds = v["leds"];
	const auto numbers = v["numbers"];
	const float ncap = num(numbers["cap"]), ny = num(numbers["y"]);
	auto &lit = m_lit[ch];
	for (int i = 0; i < 12; ++i) {
		const auto c = ledCentre(ch, i), ci = ledCentre(ch, 12 + i);
		drawLed(g, c, colour("led_red"), lit.at(i));
		drawLegend(g, numbers["gr"][i].toString(), c.x, ny, ncap, legend);
		drawLed(g, ci, colour(leds["io_colours"][i].toString()), lit.at(12 + i));
		drawLegend(g, numbers["io"][i].toString(), ci.x, ny, ncap, legend);
	}
	for (int i = 0; i < 2; ++i) {
		const auto c = ledCentre(ch, 24 + i);
		drawLed(g, c, colour(i == 0 ? "led_green" : "led_red"), lit.at(24 + i));
		drawLegend(g, numbers["gate"][i].toString(), c.x, ny, ncap, legend);
	}

	// the brackets under them: hooks up at the ends, the name in a gap in the middle
	const auto br = v["brackets"];
	const float y = num(br["y"]), hook = num(br["hook"]), w = num(br["w"]) * kPx;
	g.setColour(legend);
	for (const auto &b : *br["items"].getArray()) {
		const float x0 = num(b["x"][0]) + dx, x1 = num(b["x"][1]) + dx;
		const float t0 = num(b["text_x"][0]) + dx, t1 = num(b["text_x"][1]) + dx;
		g.drawLine(x0 * kPx, (y - hook) * kPx, x0 * kPx, y * kPx, w);
		g.drawLine(x1 * kPx, (y - hook) * kPx, x1 * kPx, y * kPx, w);
		g.drawLine(x0 * kPx, y * kPx, (t0 - 0.9f) * kPx, y * kPx, w);
		g.drawLine((t1 + 0.9f) * kPx, y * kPx, x1 * kPx, y * kPx, w);
		drawLegend(g, b["text"].toString(), t0, y, num(br["cap"]), legend, juce::Justification::left, t1 - t0, false, true);
	}
}

void HardwareView::drawLed(juce::Graphics &g, juce::Point<float> c, juce::Colour on, float level)
{
	const float d = num(panel()["leds"]["d"], 3.0f);
	const auto r = toView(juce::Rectangle<float>(d, d).withCentre(c));
	const float lv = juce::jlimit(0.0f, 1.0f, level);
	const auto off = on.withMultipliedBrightness(0.2f).withMultipliedSaturation(0.55f);
	g.setColour(off.interpolatedWith(on, lv));
	g.fillEllipse(r);
	if (lv > 0.02f) {
		g.setColour(on.withAlpha(0.28f * lv));
		g.fillEllipse(r.expanded(r.getWidth() * 0.35f));
	}
	g.setColour(juce::Colours::white.withAlpha(0.10f + 0.35f * lv));
	g.fillEllipse(r.reduced(r.getWidth() * 0.32f).translated(-r.getWidth() * 0.1f, -r.getHeight() * 0.1f));
}

void HardwareView::drawKnob(juce::Graphics &g, const Knob &k, bool hover)
{
	const auto &kv = panel()["knob"];
	const float d = num(kv["d"]);
	const auto c = k.centre * kPx;
	const auto legend = colour("legend");

	// the scale: a tick at each mark, its legend outside it
	const float t0 = num(kv["tick"][0]), t1 = num(kv["tick"][1]), cap = num(kv["label_cap"]);
	g.setColour(legend);
	for (const auto &m : *k.marks->getArray()) {
		const float a = juce::degreesToRadians(num(m[0]));
		const float s = std::sin(a), co = -std::cos(a);
		g.drawLine(c.x + t0 * kPx * s, c.y + t0 * kPx * co, c.x + t1 * kPx * s, c.y + t1 * kPx * co, num(kv["tick_w"]) * kPx);
		const auto text = m[1].toString();
		if (text.isEmpty())
			continue;
		const auto size = linesSize(text, cap);
		const float r = t1 + 0.55f + std::abs(s) * size.x / 2 + std::abs(co) * size.y / 2;
		drawLines(g, text, k.centre.x + r * s, k.centre.y + r * co, cap, legend);
	}

	// a black cap, its white line
	const float rr = d / 2 * kPx;
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.fillEllipse(juce::Rectangle<float>(2 * rr, 2 * rr).withCentre(c.translated(0, 1.2f)));
	g.setColour(colour("knob"));
	g.fillEllipse(juce::Rectangle<float>(2 * rr, 2 * rr).withCentre(c));
	g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(hover ? 0.16f : 0.10f), c.x, c.y - rr, juce::Colours::transparentWhite, c.x,
	                                       c.y + rr * 0.3f, false));
	g.fillEllipse(juce::Rectangle<float>(2 * rr - 2, 2 * rr - 2).withCentre(c));
	g.setColour(juce::Colours::white.withAlpha(0.12f));
	g.drawEllipse(juce::Rectangle<float>(2 * rr - 1, 2 * rr - 1).withCentre(c), 0.8f);
	const float value = k.param != nullptr ? k.param->getValue() : 0.0f;
	const float a = juce::degreesToRadians(Scale::angleOf(value));
	const float w = num(kv["pointer_w"]) * kPx;
	juce::Path line;
	line.addRoundedRectangle(-w / 2, -rr * 0.92f, w, rr * 0.62f, w / 2);
	g.setColour(juce::Colour(0xfff0f0ec));
	g.fillPath(line, juce::AffineTransform::rotation(a).translated(c));
}

void HardwareView::drawSwitch(juce::Graphics &g, const Switch &s, bool hover)
{
	const auto size = panel()["switch_cap"];
	const bool in = s.param != nullptr && s.param->getValue() > 0.5f;
	auto r = toView(juce::Rectangle<float>(num(size[0]), num(size[1])).withCentre(s.centre));
	// the cap's front face below it when out (the light comes from above); flush when in
	if (!in) {
		g.setColour(juce::Colours::black.withAlpha(0.55f));
		g.fillRect(r.translated(0, r.getHeight() * 0.7f).reduced(r.getWidth() * 0.04f, 0));
	}
	r = r.translated(0, in ? r.getHeight() * 0.25f : 0);
	g.setColour(juce::Colour(0xff060607));
	g.fillRect(r);
	const float ix = r.getWidth() * 0.1f;
	g.setColour(juce::Colour(in ? 0xff9a9ca6 : 0xffd8dbe6));
	g.fillRect(juce::Rectangle<float>(r.getX() + ix, r.getY() + r.getHeight() * 0.16f, r.getWidth() - 2 * ix, r.getHeight() * 0.2f));
	g.setColour(juce::Colour(in ? 0xff3c3d43 : 0xff5a5c64));
	g.fillRect(juce::Rectangle<float>(r.getX() + ix, r.getY() + r.getHeight() * 0.56f, r.getWidth() - 2 * ix, r.getHeight() * 0.16f));
	if (hover) {
		g.setColour(lemus::panel::col::accent.withAlpha(0.55f));
		g.drawRect(r.expanded(2.0f), 1.5f);
	}
}

void HardwareView::paintRear(juce::Graphics &g)
{
	// Flat and straight on: the chassis' back between the front panel's ears.
	const auto &rear = panel()["rear"];
	const auto legend = colour("legend");
	g.fillAll(colour("face").darker(0.6f));
	const auto chassis = boxOf(rear["chassis"]);
	g.setColour(juce::Colour(0xff141416));
	g.fillRect(toView(chassis));
	const float rx = chassis.getX();

	// the 1/4" jacks: a black plastic nut, the socket
	const float jy = num(rear["jack_y"]), jd = num(rear["jack_d"]), hole = num(rear["jack_hole"]);
	for (const auto &j : *rear["jacks"].getArray()) {
		const auto c = juce::Point<float>(rx + num(j["x"]), jy);
		const auto r = toView(juce::Rectangle<float>(jd, jd).withCentre(c));
		g.setColour(juce::Colour(0xff1f1f22));
		g.fillEllipse(r);
		g.setColour(juce::Colour(0xff3a3a3f));
		g.drawEllipse(r.reduced(0.6f * kPx), 0.5f * kPx);
		g.drawEllipse(r.reduced(2.4f * kPx), 0.35f * kPx);
		g.setColour(juce::Colour(0xff050506));
		g.fillEllipse(toView(juce::Rectangle<float>(hole, hole).withCentre(c)));
	}
	// a plug in a SIDE CHAIN jack: its round boot, the cable leaving it towards the viewer
	for (int i = 0; i < int(m_rearJacks.size()); ++i) {
		const auto &j = m_rearJacks[size_t(i)];
		const bool plugged = j.param != nullptr && j.param->getValue() > 0.5f;
		if (plugged) {
			const auto boot = toView(juce::Rectangle<float>(12.0f, 12.0f).withCentre(j.centre));
			g.setColour(juce::Colour(0xff2c2c31));
			g.fillEllipse(boot);
			g.setColour(juce::Colour(0xff55555d));
			g.drawEllipse(boot.reduced(0.4f * kPx), 0.6f * kPx);
			const auto cable = toView(juce::Rectangle<float>(6.0f, 6.0f).withCentre(j.centre));
			g.setColour(juce::Colour(0xff0c0c0e));
			g.fillEllipse(cable);
			g.setColour(juce::Colour(0xff3c3c43));
			g.drawEllipse(cable.reduced(0.5f * kPx), 0.35f * kPx);
		}
		if (i == m_hoverJack) {
			g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
			g.drawEllipse(toView(juce::Rectangle<float>(jd, jd).withCentre(j.centre)).expanded(3.0f), 1.5f);
		}
	}
	// the brackets: hooks down at the ends, the channel's name in a gap in the middle
	const float by = num(rear["bracket_y"]), hook = num(rear["bracket_hook"]), w = 0.3f * kPx;
	g.setColour(legend);
	for (const auto &b : *rear["brackets"].getArray()) {
		const float x0 = rx + num(b["x"][0]), x1 = rx + num(b["x"][1]);
		const float t0 = rx + num(b["text_x"][0]), t1 = rx + num(b["text_x"][1]);
		g.drawLine(x0 * kPx, by * kPx, x0 * kPx, (by + hook) * kPx, w);
		g.drawLine(x1 * kPx, by * kPx, x1 * kPx, (by + hook) * kPx, w);
		g.drawLine(x0 * kPx, by * kPx, (t0 - 1.2f) * kPx, by * kPx, w);
		g.drawLine((t1 + 1.2f) * kPx, by * kPx, x1 * kPx, by * kPx, w);
	}
	for (const auto &t : *rear["texts"].getArray()) {
		const float x0 = rx + num(t["x0"]), x1 = rx + num(t["x1"]);
		drawLegend(g, t["text"].toString(), x0, num(t["y"]), num(t["cap"]), legend, juce::Justification::left, x1 - x0, false, true, Face::Rear);
	}

	// the IN/OUT LEVEL slide switches: the knob to the -10dBV side or the +4dBu side
	const auto sb = rear["switch_box"];
	for (int i = 0; i < int(m_rearSwitches.size()); ++i) {
		const auto &s = m_rearSwitches[size_t(i)];
		const bool minus10 = s.param != nullptr && s.param->getValue() > 0.5f;
		const auto r = toView(juce::Rectangle<float>(num(sb[0]), num(sb[1])).withCentre(s.centre));
		g.setColour(juce::Colour(0xff050506));
		g.fillRoundedRectangle(r, 0.4f * kPx);
		const auto slot = r.reduced(r.getWidth() * 0.12f, r.getHeight() * 0.22f);
		g.setColour(juce::Colour(0xff222226));
		g.fillRect(slot);
		const auto knob = slot.withWidth(slot.getWidth() * 0.45f).translated(minus10 ? 0 : slot.getWidth() * 0.55f, 0);
		g.setColour(juce::Colour(0xff6c6c72));
		g.fillRect(knob);
		if (i == m_hoverRear) {
			g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
			g.drawRoundedRectangle(r.expanded(3.0f), 2.0f, 1.5f);
		}
	}

	// the maker's mark (the user's artwork, as on the front)
	if (const auto it = m_logos.find(rear["logo"]["mark"].toString()); it != m_logos.end() && it->second.picture != nullptr)
		it->second.picture->drawWithin(g, toView(boxOf(rear["logo"]["box"]).translated(rx, 0)));

	// POWER 9V AC: the adapter's socket
	const auto pw = rear["power"];
	const auto pb = boxOf(pw["box"]).translated(rx, 0);
	g.setColour(juce::Colour(0xff222225));
	g.fillRect(toView(pb));
	g.setColour(juce::Colour(0xff050506));
	g.fillEllipse(toView(juce::Rectangle<float>(num(pw["hole"]), num(pw["hole"])).withCentre(pb.getCentre())));
}

juce::String HardwareView::status() const
{
	if (!m_proc.powered())
		return "OFF: the POWER switch";
	if (m_proc.linked())
		return "STEREO LINK: channel A's controls set both channels";
	return {};
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	lemus::panel::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono());
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

// The control under the mouse (or the knob being turned): its name and setting under it.
void HardwareView::drawTip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	const float d = num(panel()["knob"]["d"]);
	if (m_rear && m_hoverJack >= 0) {
		const auto &j = m_rearJacks[size_t(m_hoverJack)];
		const bool plugged = j.param != nullptr && j.param->getValue() > 0.5f;
		text = juce::String("CHANNEL ") + (j.channel == 0 ? "A" : "B") + " SIDE CHAIN: ";
		if (plugged)
			text << "plugged, the detector and gate hear the host's side-chain (" << (j.channel == 0 ? "left" : "right")
			     << (m_proc.sideChainOn() ? "" : "; it sends none now") << "). Click to unplug";
		else
			text << "no plug, the detector and gate hear the input. Click to plug in the host's side-chain";
		at = {j.centre.x * kPx, (j.centre.y + num(panel()["rear"]["jack_d"]) / 2 + 1.0f) * kPx};
	} else if (m_rear) {
		if (m_hoverRear < 0)
			return;
		const auto &s = m_rearSwitches[size_t(m_hoverRear)];
		const bool minus10 = s.param != nullptr && s.param->getValue() > 0.5f;
		text = juce::String("CHANNEL ") + (s.channel == 0 ? "A" : "B") + " IN/OUT LEVEL: " + (minus10 ? "-10dBV" : "+4dBu") + ". Click for " +
		       (minus10 ? "+4dBu" : "-10dBV");
		at = {s.centre.x * kPx, (s.centre.y + 4.0f) * kPx};
	} else if (const int k = m_dragKnob >= 0 ? m_dragKnob : m_hoverKnob; k >= 0) {
		const auto &knob = m_knobs[size_t(k)];
		text = juce::String(knob.channel == 0 ? "A " : "B ") + knob.title + "  " + (knob.param != nullptr ? knob.param->getCurrentValueAsText() : juce::String());
		if (knob.channel == 1 && m_proc.linked())
			text << "  (STEREO LINK: channel A's sets both)";
		at = {knob.centre.x * kPx, (knob.centre.y + d / 2 + 1.0f) * kPx};
	} else if (m_hoverSwitch >= 0) {
		const auto &s = m_switches[size_t(m_hoverSwitch)];
		const auto parts = juce::StringArray::fromTokens(s.title, "/", "");
		const bool in = s.param != nullptr && s.param->getValue() > 0.5f;
		text = (s.channel < 0 ? juce::String() : juce::String(s.channel == 0 ? "A " : "B ")) + (in ? parts[0] : parts[1]) + " (" + (in ? "in" : "out") +
		       "). Click for " + (in ? parts[1] : parts[0]);
		if (s.channel == 1 && m_proc.linked())
			text << "  (STEREO LINK: channel A's sets both)";
		at = {s.centre.x * kPx, (s.centre.y + 3.5f) * kPx};
	} else if (m_hoverPower) {
		text = m_proc.powered() ? "POWER: on. Click to switch off" : "POWER: off. Click to switch on";
		at = {m_power.getCentreX() * kPx, (m_power.getBottom() + 1.5f) * kPx};
	} else {
		return;
	}
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), barMono());
}

int HardwareView::knobAt(juce::Point<float> mm) const
{
	const float r = num(panel()["knob"]["d"]) / 2 + 0.8f;
	for (size_t i = 0; i < m_knobs.size(); ++i)
		if (mm.getDistanceFrom(m_knobs[i].centre) < r)
			return int(i);
	return -1;
}

int HardwareView::switchAt(juce::Point<float> mm) const
{
	const auto size = panel()["switch_cap"];
	for (size_t i = 0; i < m_switches.size(); ++i)
		if (juce::Rectangle<float>(num(size[0]), num(size[1])).withCentre(m_switches[i].centre).expanded(1.0f, 1.5f).contains(mm))
			return int(i);
	return -1;
}

int HardwareView::rearSwitchAt(juce::Point<float> mm) const
{
	const auto sb = panel()["rear"]["switch_box"];
	for (size_t i = 0; i < m_rearSwitches.size(); ++i)
		if (juce::Rectangle<float>(num(sb[0]), num(sb[1])).withCentre(m_rearSwitches[i].centre).expanded(2.0f).contains(mm))
			return int(i);
	return -1;
}

int HardwareView::rearJackAt(juce::Point<float> mm) const
{
	const float r = num(panel()["rear"]["jack_d"]) / 2;
	for (size_t i = 0; i < m_rearJacks.size(); ++i)
		if (m_rearJacks[i].centre.getDistanceFrom(mm) <= r)
			return int(i);
	return -1;
}

bool HardwareView::powerAt(juce::Point<float> mm) const { return m_power.expanded(1.0f).contains(mm); }

void HardwareView::setHover(juce::Point<float> at)
{
	const auto mm = toMm(at);
	const bool onPanel = at.y < float(kPanelHeight);
	const auto hover = [this] { return std::make_tuple(m_hoverKnob, m_hoverSwitch, m_hoverPower, m_hoverRear, m_hoverJack, m_hoverBar); };
	const auto before = hover();
	m_hoverKnob = onPanel && !m_rear ? knobAt(mm) : -1;
	m_hoverSwitch = onPanel && !m_rear && m_hoverKnob < 0 ? switchAt(mm) : -1;
	m_hoverPower = onPanel && !m_rear && m_hoverKnob < 0 && m_hoverSwitch < 0 && powerAt(mm);
	m_hoverRear = onPanel && m_rear ? rearSwitchAt(mm) : -1;
	m_hoverJack = onPanel && m_rear && m_hoverRear < 0 ? rearJackAt(mm) : -1;
	m_hoverBar = onPanel ? -1 : m_bar.hit(at);
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKnob = m_hoverSwitch = m_hoverRear = m_hoverJack = m_hoverBar = -1;
	m_hoverPower = false;
	repaint();
}

void HardwareView::toggle(juce::RangedAudioParameter *p)
{
	if (p == nullptr)
		return;
	p->beginChangeGesture();
	p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
	p->endChangeGesture();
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
		setHover(e.position);
		return;
	}
	const auto mm = toMm(e.position);
	if (m_rear) {
		if (const int s = rearSwitchAt(mm); s >= 0)
			toggle(m_rearSwitches[size_t(s)].param);
		else if (const int j = rearJackAt(mm); j >= 0)
			toggle(m_rearJacks[size_t(j)].param);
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
	if (const int s = switchAt(mm); s >= 0) {
		toggle(m_switches[size_t(s)].param);
	} else if (powerAt(mm)) {
		toggle(m_proc.params().getParameter("power"));
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_dragKnob < 0)
		return;
	m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / (e.mods.isShiftDown() ? 1000.0f : 200.0f));
	m_dragStart = e.position.y;
	m_knobs[size_t(m_dragKnob)].param->setValueNotifyingHost(m_dragValue);
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_dragKnob >= 0) {
		m_knobs[size_t(m_dragKnob)].param->endChangeGesture();
		m_dragKnob = -1;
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
	if (const int k = knobAt(toMm(e.position)); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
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
		repaint();
		return true;
	case lemus::panel::Common::None: break;
	}
	return false;
}

} // namespace a3630
