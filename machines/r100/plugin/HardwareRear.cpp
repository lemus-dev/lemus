// REAR: the back of the R-100 straight on, as docs/panel.json ("rear") measures it, with the cables
// that are in it. The stereo pair's are always in. OUTPUTS 1-8 have one where the host has that
// output on: on the unit a plug there changes nothing (each instrument's OUTPUT setting sends it to
// the stereo pair, its own jack or both), so there is nothing to click. METRONOME's jack switches:
// click it and the click leaves the stereo mix for the plugin's METRONOME output.
#include "HardwareView.h"
#include "PanelDraw.h"

#include <cmath>

namespace r100 {

using namespace draw;

namespace {

constexpr float kRearTop = 62;    // mm, the view's top to the shell's
constexpr float kTagH = 11, kTagText = 4.9f, kRowA = 94, kRowB = 111, kRowC = 128; // the tags, mm under the shell's top
const juce::Colour kMain(0xff7aa2f7), kOn(0xffff8c1a), kOffInDaw(0xff9aa4b1);

juce::Path circle(juce::Point<float> c, float r)
{
	juce::Path p;
	p.addEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	return p;
}

void fillCircle(juce::Graphics &g, juce::Point<float> c, float d, juce::Colour colour)
{
	g.setColour(colour);
	g.fillEllipse(c.x - d / 2, c.y - d / 2, d, d);
}

// A 1/4" jack in its hole: the black plastic bushing, its lip, the dark bore.
void drawJack(juce::Graphics &g, juce::Point<float> c, float d)
{
	fillCircle(g, c, d + 0.7f, juce::Colour(0xff1c1d20));
	fillCircle(g, c, d, juce::Colour(0xff0c0c0e));
	g.setColour(juce::Colour(0xff34363b));
	g.drawEllipse(c.x - d * 0.4f, c.y - d * 0.4f, d * 0.8f, d * 0.8f, 0.5f);
	fillCircle(g, c, d * 0.67f, juce::Colour(0xff26282c));
	fillCircle(g, c, d * 0.6f, juce::Colour(0xff020203));
}

// A five-pin DIN in its hole: the black shell's ring, the dark grey insert, the keyway at the top.
void drawDin(juce::Graphics &g, juce::Point<float> c, float d)
{
	fillCircle(g, c, d + 0.7f, juce::Colour(0xff1c1d20));
	fillCircle(g, c, d, juce::Colour(0xff08080a));
	fillCircle(g, c, 13.7f, juce::Colour(0xff17181b));
	g.setColour(juce::Colour(0xff3a3c42));
	g.drawEllipse(c.x - 6.75f, c.y - 6.75f, 13.5f, 13.5f, 0.35f);
	fillCircle(g, c, 11.3f, juce::Colour(0xff393b40));
	g.setColour(juce::Colour(0xff0a0a0c));
	g.fillRoundedRectangle(c.x - 1.35f, c.y - 5.9f, 2.7f, 2.4f, 0.4f);
	for (const auto &p : {juce::Point<float>(-3.5f, 0.2f), {3.5f, 0.2f}, {-2.5f, 2.5f}, {2.5f, 2.5f}, {0.0f, 3.6f}})
		fillCircle(g, c + p, 1.9f, juce::Colour(0xff030304));
}

void drawScrew(juce::Graphics &g, juce::Point<float> c, float d, float turn)
{
	fillCircle(g, c, d + 0.6f, juce::Colour(0xff1b1c1f));
	fillCircle(g, c, d, juce::Colour(0xff8d9095));
	fillCircle(g, c, d * 0.86f, juce::Colour(0xffa6a9ae));
	juce::Path cross;
	cross.addRoundedRectangle(-d * 0.3f, -d * 0.07f, d * 0.6f, d * 0.14f, d * 0.04f);
	cross.addRoundedRectangle(-d * 0.07f, -d * 0.3f, d * 0.14f, d * 0.6f, d * 0.04f);
	g.setColour(juce::Colour(0xff2c2e32));
	g.fillPath(cross, juce::AffineTransform::rotation(turn).translated(c));
}

} // namespace

float HardwareView::rearScale() const { return float(m_width - 36) / num(panel()["rear"]["size"][0], 434.5f); }
juce::Point<float> HardwareView::rearOrigin() const { return {18.0f, kRearTop * rearScale()}; }

juce::Rectangle<float> HardwareView::jackBox(const Jack &j) const
{
	const float s = rearScale();
	const auto o = rearOrigin();
	if (!j.box.isEmpty())
		return j.box * s + o;
	return juce::Rectangle<float>(j.d * s, j.d * s).withCentre(o + juce::Point<float>(j.x, j.y) * s);
}

bool HardwareView::cableIn(const Jack &j) const
{
	return j.out == 0 || j.out == 1 || (j.metronome && m_proc.metronomeCable()) || (j.out >= 2 && m_proc.outputOn(j.out - 1));
}

// Everything that doesn't change: the shell, its print, the empty sockets.
void HardwareView::drawRearStill(juce::Graphics &g) const
{
	const auto &rear = panel()["rear"];
	g.fillAll(juce::Colour(0xff24262a));
	g.addTransform(juce::AffineTransform::scale(rearScale()).translated(rearOrigin()));
	const float w = num(rear["size"][0]), h = num(rear["size"][1]);
	const auto shellColour = colour("case"), legend = colour("legend");

	// the bottom tray, black, set in from the shell's foot
	const auto &tray = rear["tray"];
	juce::Path t;
	t.startNewSubPath(num(tray["inset"][0]), h - 1);
	t.lineTo(w - num(tray["inset"][0]), h - 1);
	t.lineTo(w - num(tray["inset"][1]), num(tray["bottom"]));
	t.lineTo(num(tray["inset"][1]), num(tray["bottom"]));
	t.closeSubPath();
	g.setColour(juce::Colour(0xff101113));
	g.fillPath(t);

	// the shell: its sides flare a little to the foot, its top corners are round
	auto face = [](float x0, float x1, float top, float flare, float bottom, float r, float rBottom) {
		juce::Path p;
		p.startNewSubPath(x0 + flare, top + r);
		p.quadraticTo(x0 + flare, top, x0 + flare + r, top);
		p.lineTo(x1 - flare - r, top);
		p.quadraticTo(x1 - flare, top, x1 - flare, top + r);
		p.lineTo(x1, bottom - rBottom);
		p.quadraticTo(x1, bottom, x1 - rBottom, bottom);
		p.lineTo(x0 + rBottom, bottom);
		p.quadraticTo(x0, bottom, x0, bottom - rBottom);
		p.closeSubPath();
		return p;
	};
	const auto &sh = rear["shell"], &fc = rear["face"];
	const auto shell = face(0, w, 0, num(sh["top_inset"]), h, num(sh["r"]), 1.2f);
	paintSpeckle(g, shell, shellColour.darker(0.12f));
	// the face is set into it
	const float in0 = num(fc["inset"][1]), in1 = num(fc["inset"][0]);
	const auto inner = face(in0, w - in0, num(fc["top"]), in1 - in0, num(fc["bottom"]), num(fc["r"]), 1.0f);
	paintSpeckle(g, inner, shellColour);
	g.setColour(juce::Colour(0xff1f2023));
	g.strokePath(inner, juce::PathStrokeType(0.45f));

	// the mains cord: its grommet and strain-relief screw in the tray
	const auto &cord = rear["cord"];
	const auto cc = pointOf(cord["c"]);
	drawScrew(g, pointOf(cord["screw"]), num(cord["screw"][2]), 0.5f);
	juce::Path lead;
	lead.startNewSubPath(cc);
	lead.cubicTo(cc.x + 1, cc.y + 70, cc.x - 24, cc.y + 90, cc.x - 20, cc.y + 260);
	g.setColour(juce::Colour(0xff0a0a0b));
	g.strokePath(lead, juce::PathStrokeType(num(cord["cable"]), juce::PathStrokeType::curved));
	g.setColour(juce::Colour(0xff3a3c42));
	g.strokePath(lead, juce::PathStrokeType(0.7f), juce::AffineTransform::translation(-1.1f, 0));
	fillCircle(g, cc, num(cord["d"]), juce::Colour(0xff1e1f22));
	fillCircle(g, cc, num(cord["d"]) * 0.72f, juce::Colour(0xff0d0d0f));

	for (const auto &sc : listOf(rear["screws"]))
		drawScrew(g, pointOf(sc["c"]), num(sc["d"]), num(sc["c"][0]) > 170 ? 0.35f : -0.2f);

	// the print
	for (const auto &l : listOf(rear["labels"])) {
		const float cap = num(l["cap"]);
		const auto c = pointOf(l["c"]);
		if (l["text"].toString() == "1") { // a plain bar
			g.setColour(legend);
			g.fillRect(juce::Rectangle<float>(num(l["w"]), cap).withCentre(c));
		} else {
			print(g, l["text"].toString(), c.x, c.y + cap / 2, cap, num(l["w"]), legend);
		}
	}
	g.setColour(legend);
	for (const auto &l : listOf(rear["lines"]))
		g.drawLine(num(l[0]), num(l[1]), num(l[2]), num(l[3]), num(rear["dash_w"]));
	const auto &n = rear["notice"];
	g.drawRoundedRectangle(boxOf(n["box"]), num(n["r"]), num(n["w"]));
	for (const auto &l : listOf(n["lines"]))
		print(g, l["text"].toString(), num(l["x"]), num(l["foot"]), num(l["cap"]), num(l["w"]), legend, Weight::Bold, 0);

	for (const auto &j : m_jacks)
		if (j.kind == "din5")
			drawDin(g, {j.x, j.y}, j.d);
		else if (!j.power)
			drawJack(g, {j.x, j.y}, j.d);
}

void HardwareView::paintRear(juce::Graphics &g)
{
	m_rearStill.paint(g, {0, 0, m_width, m_panelHeight}, [this](juce::Graphics &ig) { drawRearStill(ig); });
	const juce::Graphics::ScopedSaveState keep(g);
	g.reduceClipRegion(0, 0, m_width, m_panelHeight);
	g.addTransform(juce::AffineTransform::scale(rearScale()).translated(rearOrigin()));

	struct Cable {
		juce::Point<float> from;
		float tx, ty, tag; // where it ends, and its tag's middle
		juce::String text;
		juce::Colour colour;
		bool off;
	};
	std::vector<Cable> cables;
	const float w = num(panel()["rear"]["size"][0]);
	auto tagWidth = [](const juce::String &t) { return float(t.length()) * kTagText * 0.6f + 6.0f; };
	for (const auto &j : m_jacks) {
		const juce::Point<float> c(j.x, j.y);
		const bool hot = &j == (m_hoverJack >= 0 ? &m_jacks[size_t(m_hoverJack)] : nullptr) && (j.power || j.metronome);
		if (j.power) {
			// the rocker in its bezel: ON at the left, as printed; the half pressed in is the dark one
			g.setColour(juce::Colour(0xff0b0b0c));
			g.fillRoundedRectangle(j.box, 1.0f);
			g.setColour(juce::Colour(0xff2b2c30));
			g.drawRoundedRectangle(j.box.reduced(0.4f), 0.9f, 0.35f);
			g.setColour(juce::Colour(0xff000000));
			g.fillRect(j.opening);
			const auto key = j.opening.reduced(0.4f);
			const bool on = m_proc.powered();
			const auto left = key.withWidth(key.getWidth() / 2), right = key.withTrimmedLeft(key.getWidth() / 2);
			g.setColour(juce::Colour(0xff17181a));
			g.fillRect(on ? left : right);
			g.setColour(juce::Colour(0xff3b3d42));
			g.fillRect(on ? right : left);
			const float edge = on ? key.getRight() - 1.0f : key.getX();
			g.setColour(juce::Colour(0xff595c62));
			g.fillRect(edge, key.getY(), 1.0f, key.getHeight());
		} else if (cableIn(j)) {
			Cable cb;
			cb.from = c;
			cb.off = false;
			cb.colour = kOn;
			if (j.out == 0 || j.out == 1) {
				cb.text = j.out == 0 ? "Main L out" : "Main R out";
				cb.colour = kMain;
				cb.tx = c.x + (j.out == 0 ? 7.0f : -14.0f);
				cb.ty = kRowA;
			} else if (j.metronome) {
				cb.off = !m_proc.outputOn(R100Processor::kMetroOut);
				cb.text = cb.off ? "METRONOME: off in DAW" : "METRONOME";
				cb.colour = cb.off ? kOffInDaw : kOn;
				cb.tx = c.x + 22;
				cb.ty = kRowC;
			} else {
				cb.text = "OUTPUT " + j.name;
				cb.tx = c.x;
				cb.ty = j.name.getIntValue() % 2 == 0 ? kRowA : kRowB;
			}
			cb.tag = juce::jmin(cb.tx, w - tagWidth(cb.text) / 2);
			cables.push_back(cb);
		}
		if (hot) {
			g.setColour(lemus::panel::col::accent);
			if (j.power)
				g.drawRoundedRectangle(j.box.expanded(0.9f), 1.4f, 0.8f);
			else
				g.strokePath(circle(c, j.d / 2 + 1.4f), juce::PathStrokeType(0.9f));
		}
	}

	// the leads, the lower jacks' first: METRONOME's hangs past OUTPUT 1's
	std::stable_sort(cables.begin(), cables.end(), [](const Cable &a, const Cable &b) { return a.from.y > b.from.y; });
	for (const auto &cb : cables) {
		juce::Path p;
		p.startNewSubPath(cb.from.translated(0, 2));
		const bool aside = cb.tx - cb.from.x > 15;
		p.cubicTo(cb.from.x + (aside ? 20.0f : 0.0f), cb.from.y + (aside ? 26.0f : 34.0f), cb.tx, cb.ty - 34, cb.tx, cb.ty);
		g.setColour(juce::Colour(0xff0e0e10));
		g.strokePath(p, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		g.setColour(juce::Colour(0xff55585f));
		g.strokePath(p, juce::PathStrokeType(0.6f), juce::AffineTransform::translation(-0.6f, 0));
		// the plug end on: its knurled ring and the black boot
		fillCircle(g, cb.from, 14.4f, juce::Colour(0xff8e9095));
		fillCircle(g, cb.from, 11.2f, juce::Colour(0xffb9bbbf));
		fillCircle(g, cb.from, 7.8f, juce::Colour(0xff161618));
		const juce::Rectangle<float> tag(cb.tag - tagWidth(cb.text) / 2, cb.ty, tagWidth(cb.text), kTagH);
		g.setColour(juce::Colour(0xff1b1d21));
		g.fillRoundedRectangle(tag, 2.4f);
		g.setColour(cb.colour);
		juce::Path outline;
		outline.addRoundedRectangle(tag.reduced(0.3f), 2.4f);
		if (cb.off) {
			juce::Path dashed;
			const float dash[] = {1.6f, 1.0f};
			juce::PathStrokeType(0.6f).createDashedStroke(dashed, outline, dash, 2);
			g.fillPath(dashed);
		} else {
			g.strokePath(outline, juce::PathStrokeType(0.6f));
		}
		g.setFont(fonts::mono(kTagText));
		g.drawText(cb.text, tag, juce::Justification::centred, false);
	}
}

// What a jack says under the mouse.
juce::String HardwareView::jackTip(const Jack &j) const
{
	if (j.power)
		return m_proc.powered() ? "POWER: on. Click to switch off (the battery keeps the patterns and songs)"
		                        : "POWER: off. Click to switch on (the firmware starts again)";
	if (j.metronome) {
		if (!m_proc.metronomeCable())
			return "METRO.: click to plug a cable in. The click leaves the stereo mix for the METRONOME output";
		return m_proc.outputOn(R100Processor::kMetroOut) ? "METRO.: the click, on the METRONOME output. Click to pull the cable out"
		                                                 : "METRO.: the METRONOME output is off in the host. Click to pull the cable out";
	}
	if (j.out >= 2)
		return "OUTPUT " + j.name + (m_proc.outputOn(j.out - 1) ? ": the sounds whose OUTPUT is INDIV or BOTH" : ": off in the host");
	if (j.out >= 0)
		return j.name + ": the main output";
	return j.name;
}

} // namespace r100
