// SERVICE on the plugin bar: the TR-606 with its panel off, as the 303's and the 808's SERVICE show
// theirs. The three boards lie as the service notes draw them (p.6, component side: the sub board
// folded out behind the main board, the switch board in front of it on its harness), every part
// whose designator the drawing prints where it prints it (docs/boards.json; docs/boards.md), drawn
// as the part it is: resistors banded by their netlist values, film, ceramic and electrolytic
// capacitors, glass diodes, TO-92 transistors, the ICs with their markings, the trimmers, the CPU
// clock's coil, the jacks. The knobs stay on their pots and the rotary switches, SCALE and the keys
// on their switches, played as on the panel, the LEDs lit by the firmware. The boards are plain
// mask, with no tracks: real or none, and none are made up (decided 2026-12-03). No legend either (designators, board names): no photo of a real board
// shows one; the part under the mouse reads in the status line. The view zooms (the wheel, a pinch;
// double-click for the whole) and pans (drag).
//
// On the right: the four trimmers (S1 p.8, ADJUSTMENT; each on its board too) with what their
// procedures read.

#include "HardwareView.h"
#include "Fonts.h"

#include <TR606Panel.h>

#include <algorithm>
#include <cmath>
#include <functional>

namespace tr606 {

namespace {
using namespace tr606::service;

const lemus::panel::Mono kMono = [](float size, int weight) { return fonts::mono(size, fonts::Weight(weight)); };
constexpr float kPi = juce::MathConstants<float>::pi;

// ------------------------------------------------------------------ layout (view px)
constexpr float kDrawerW = 304;
constexpr float kCanvasW = float(HardwareView::kWidth) - kDrawerW, kCanvasH = float(HardwareView::kPanelHeight);
constexpr float kMaxZoom = 8;
const juce::Rectangle<float> kContent(0, -44, 296, 213); // board mm the view fits at zoom 1
const float kFit = std::min(kCanvasW / kContent.getWidth(), kCanvasH / kContent.getHeight());
const juce::Point<float> kOrigin((kCanvasW - kContent.getWidth() * kFit) / 2, (kCanvasH - kContent.getHeight() * kFit) / 2);

constexpr float kIx = kCanvasW + 8, kIw = kDrawerW - 16;
constexpr float kRowH = 32;
const juce::Rectangle<float> kTrimCase(kIx, 8, kIw, 26 + float(kTrims) * kRowH + 4);
juce::Rectangle<float> trimRow(int i) { return {kTrimCase.getX() + 6, kTrimCase.getY() + 26 + float(i) * kRowH, kTrimCase.getWidth() - 12, kRowH - 2}; }
// a row's track (its value along it) and where its value reads
juce::Rectangle<float> rowTrack(juce::Rectangle<float> r) { return {r.getX() + 18, r.getY() + 22, r.getWidth() - 18 - 84, 4}; }
juce::Rectangle<float> rowValue(juce::Rectangle<float> r) { return {r.getRight() - 80, r.getY() + 12, 80, 16}; }

const juce::Colour kCard(0xff181b21), kCardEdge(0xff2a303a), kInk(0xffe6e9ee), kDim(0xff8b93a1), kOrange(0xffff8c1a), kInSpec(0xff46c37b);
const juce::Colour kMask(0xff0f6247), kMaskEdge(0xff0a4732), kPadCol(0xffc9cdd2), kLead(0xffb9bec4);

juce::Font sans(float px, bool bold = false) { return juce::Font(juce::FontOptions("Helvetica Neue", px, bold ? juce::Font::bold : juce::Font::plain)); }

// ------------------------------------------------------------------ the boards (docs/boards.json)
struct Board {
	juce::String id, name;
	juce::Rectangle<float> box;
};
struct Part {
	juce::String ref, kind, board, model, marking;
	juce::Point<float> c;
	juce::Rectangle<float> box; // big parts with a box
	bool vertical = false;
	double value = 0; // 0: not known
	float d = 0;      // round big parts
	int pins = 0;
	juce::String notch;
};
struct Boards {
	std::vector<Board> boards;
	std::vector<Part> parts; // the small parts, then the big ones
	int smallCount = 0;
	float fold = 0; // mm: the switch board's keys and LEDs below their panel places
};

const Boards &boards()
{
	static const Boards all = [] {
		Boards b;
		const auto j = juce::JSON::parse(juce::String::fromUTF8(TR606Panel::boards_json, TR606Panel::boards_jsonSize));
		auto f = [](const juce::var &v) { return float(double(v)); };
		b.fold = f(j["switch_fold_mm"]);
		if (auto *a = j["boards"].getArray())
			for (const auto &x : *a)
				b.boards.push_back({x["id"].toString(), x["name"].toString(),
				                    juce::Rectangle<float>::leftTopRightBottom(f(x["x0"]), f(x["y0"]), f(x["x1"]), f(x["y1"]))});
		if (auto *a = j["parts"].getArray())
			for (const auto &x : *a) {
				Part p;
				p.ref = x["ref"].toString();
				p.kind = x["kind"].toString();
				p.board = x["board"].toString();
				p.c = {f(x["x"]), f(x["y"])};
				p.vertical = bool(x["vertical"]);
				p.value = x["value"].isVoid() || x["value"].isUndefined() ? 0.0 : double(x["value"]);
				p.model = x["model"].isString() ? x["model"].toString() : juce::String();
				b.parts.push_back(p);
			}
		b.smallCount = int(b.parts.size());
		if (auto *a = j["big"].getArray())
			for (const auto &x : *a) {
				Part p;
				p.ref = x["ref"].toString();
				p.kind = x["kind"].toString();
				p.board = x["board"].toString();
				p.marking = x["marking"].toString();
				if (x.hasProperty("x0")) {
					p.box = juce::Rectangle<float>::leftTopRightBottom(f(x["x0"]), f(x["y0"]), f(x["x1"]), f(x["y1"]));
					p.c = p.box.getCentre();
				} else {
					p.c = {f(x["x"]), f(x["y"])};
					p.d = f(x["d"]);
					p.box = juce::Rectangle<float>(p.d, p.d).withCentre(p.c);
				}
				p.pins = int(x["pins"]);
				p.notch = x["notch"].toString();
				b.parts.push_back(p);
			}
		return b;
	}();
	return all;
}

// A trimmer's place on the boards: TM1, TM2, TM3, T1 (the big parts' entries).
const Part *trimPart(int i)
{
	static const char *refs[kTrims] = {"TM1", "TM2", "TM3", "T1"};
	for (const auto &p : boards().parts)
		if (p.ref == refs[i])
			return &p;
	return nullptr;
}

// ------------------------------------------------------------------ the parts, drawn (mm)
const juce::Colour kBandColours[10] = {juce::Colour(0xff111111), juce::Colour(0xff7a3d12), juce::Colour(0xffd22a1e), juce::Colour(0xffef7d18),
                                        juce::Colour(0xfff2d02a), juce::Colour(0xff2f9a3e), juce::Colour(0xff2a5fc2), juce::Colour(0xff7b3fb0),
                                        juce::Colour(0xff8c8c8c), juce::Colour(0xfff4f4f4)};
const juce::Colour kGold(0xffc9a43a);

// the resistor's four bands (two digits, the multiplier, 5 % gold), or none for an unknown value
bool resistorBands(double ohms, juce::Colour out[4])
{
	if (!(ohms > 0))
		return false;
	int e = int(std::floor(std::log10(ohms))) - 1;
	int sig = int(std::lround(ohms / std::pow(10.0, e)));
	if (sig >= 100) {
		sig /= 10;
		++e;
	}
	out[0] = kBandColours[sig / 10];
	out[1] = kBandColours[sig % 10];
	out[2] = e >= 0 && e <= 9 ? kBandColours[e] : kGold;
	out[3] = kGold;
	return true;
}

void pad(juce::Graphics &g, juce::Point<float> p, float d = 1.5f)
{
	g.setColour(kPadCol);
	g.fillEllipse(p.x - d / 2, p.y - d / 2, d, d);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillEllipse(p.x - 0.25f, p.y - 0.25f, 0.5f, 0.5f);
}

// Two leads along the part's axis, `pitch` apart, with its body (length x width) between them.
void axial(juce::Graphics &g, const Part &p, float pitch, float len, float wid, juce::Colour body, std::function<void(juce::Rectangle<float>)> marks)
{
	const juce::Point<float> u = p.vertical ? juce::Point<float>(0, 1) : juce::Point<float>(1, 0);
	const auto a = p.c - u * (pitch / 2), b = p.c + u * (pitch / 2);
	g.setColour(kLead);
	g.drawLine({a, b}, 0.45f);
	pad(g, a);
	pad(g, b);
	const auto r = p.vertical ? juce::Rectangle<float>(wid, len).withCentre(p.c) : juce::Rectangle<float>(len, wid).withCentre(p.c);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillRoundedRectangle(r.translated(0.25f, 0.3f), wid / 2);
	g.setColour(body);
	g.fillRoundedRectangle(r, wid / 2);
	if (marks)
		marks(r);
	g.setColour(juce::Colours::white.withAlpha(0.25f));
	if (p.vertical)
		g.drawLine(r.getX() + 0.35f, r.getY() + wid / 2, r.getX() + 0.35f, r.getBottom() - wid / 2, 0.25f);
	else
		g.drawLine(r.getX() + wid / 2, r.getY() + 0.35f, r.getRight() - wid / 2, r.getY() + 0.35f, 0.25f);
}

void drawResistor(juce::Graphics &g, const Part &p)
{
	juce::Colour bands[4];
	const bool known = resistorBands(p.value, bands);
	axial(g, p, 10.0f, 6.0f, 2.2f, juce::Colour(0xffd8c29a), [&](juce::Rectangle<float> r) {
		if (!known)
			return;
		for (int k = 0; k < 4; ++k) {
			const float t = k < 3 ? 0.2f + 0.15f * float(k) : 0.78f;
			g.setColour(bands[k]);
			if (p.vertical)
				g.fillRect(r.getX(), r.getY() + r.getHeight() * t, r.getWidth(), 0.55f);
			else
				g.fillRect(r.getX() + r.getWidth() * t, r.getY(), 0.55f, r.getHeight());
		}
	});
}

void drawDiode(juce::Graphics &g, const Part &p)
{
	axial(g, p, 7.5f, 3.6f, 1.7f, juce::Colour(0xffd9783a).withAlpha(0.95f), [&](juce::Rectangle<float> r) {
		g.setColour(juce::Colour(0xff151515));
		if (p.vertical)
			g.fillRect(r.getX(), r.getY() + 0.45f, r.getWidth(), 0.5f);
		else
			g.fillRect(r.getX() + 0.45f, r.getY(), 0.5f, r.getHeight());
	});
}

void drawCap(juce::Graphics &g, const Part &p)
{
	const juce::Point<float> u = p.vertical ? juce::Point<float>(0, 1) : juce::Point<float>(1, 0);
	const float pitch = 5.0f;
	const auto a = p.c - u * (pitch / 2), b = p.c + u * (pitch / 2);
	pad(g, a);
	pad(g, b);
	if (p.value > 0 && p.value < 1e-9) { // a ceramic disc
		g.setColour(juce::Colours::black.withAlpha(0.35f));
		g.fillEllipse(juce::Rectangle<float>(4.0f, 4.0f).withCentre(p.c).translated(0.25f, 0.3f));
		g.setColour(juce::Colour(0xffc06a2b));
		g.fillEllipse(juce::Rectangle<float>(4.0f, 4.0f).withCentre(p.c));
		g.setColour(juce::Colours::white.withAlpha(0.25f));
		g.drawEllipse(juce::Rectangle<float>(3.0f, 3.0f).withCentre(p.c.translated(-0.3f, -0.3f)), 0.25f);
		return;
	}
	// a film box, its long side across the leads
	const auto r = p.vertical ? juce::Rectangle<float>(2.6f, 5.4f).withCentre(p.c) : juce::Rectangle<float>(5.4f, 2.6f).withCentre(p.c);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillRoundedRectangle(r.translated(0.25f, 0.3f), 0.5f);
	g.setColour(juce::Colour(0xff8a3b2c));
	g.fillRoundedRectangle(r, 0.5f);
	g.setColour(juce::Colours::white.withAlpha(0.2f));
	g.drawRoundedRectangle(r.reduced(0.3f), 0.4f, 0.2f);
}

void drawElectrolytic(juce::Graphics &g, const Part &p)
{
	const float d = p.value >= 9.9e-6 ? 6.3f : 5.0f;
	const juce::Point<float> u = p.vertical ? juce::Point<float>(0, 1) : juce::Point<float>(1, 0);
	pad(g, p.c - u * 1.25f);
	pad(g, p.c + u * 1.25f);
	const auto r = juce::Rectangle<float>(d, d).withCentre(p.c);
	g.setColour(juce::Colours::black.withAlpha(0.4f));
	g.fillEllipse(r.translated(0.3f, 0.35f));
	g.setColour(juce::Colour(0xff1d2c4c));
	g.fillEllipse(r);
	g.setColour(juce::Colour(0xff8fa0b8)); // the minus stripe
	juce::Path s;
	s.addPieSegment(r, kPi * 0.65f, kPi * 0.95f, 0);
	g.fillPath(s);
	g.setColour(juce::Colour(0xffb9c0c8)); // the vent cross on its top
	g.drawEllipse(r.reduced(d * 0.18f), 0.25f);
	g.drawLine(p.c.x - d * 0.22f, p.c.y, p.c.x + d * 0.22f, p.c.y, 0.2f);
	g.drawLine(p.c.x, p.c.y - d * 0.22f, p.c.x, p.c.y + d * 0.22f, 0.2f);
}

void drawTransistor(juce::Graphics &g, const Part &p)
{
	// TO-92 from above: a D, its flat side to the front (the drawing's flats aren't read)
	const float w = 4.6f;
	for (int k = -1; k <= 1; ++k)
		pad(g, p.c.translated(float(k) * 2.54f, 0.9f), 1.3f);
	juce::Path d;
	d.addCentredArc(p.c.x, p.c.y, w / 2, w / 2, 0, -kPi / 2 - 0.2f, kPi / 2 + 0.2f, true);
	d.closeSubPath();
	juce::Path sh = d;
	sh.applyTransform(juce::AffineTransform::translation(0.3f, 0.35f));
	g.setColour(juce::Colours::black.withAlpha(0.4f));
	g.fillPath(sh);
	g.setColour(juce::Colour(0xff1e1e1e));
	g.fillPath(d);
	g.setColour(juce::Colours::white.withAlpha(0.2f));
	g.strokePath(d, juce::PathStrokeType(0.2f));
}

void drawIc(juce::Graphics &g, const Part &p)
{
	const auto r = p.box;
	const bool vertical = r.getHeight() > r.getWidth();
	const int perSide = std::max(1, p.pins / 2);
	g.setColour(juce::Colour(0xffbfc4ca));
	for (int k = 0; k < perSide; ++k) {
		const float t = (float(k) + 0.5f) / float(perSide);
		if (vertical) {
			const float y = r.getY() + r.getHeight() * t;
			g.fillRect(r.getX() - 0.7f, y - 0.3f, 0.9f, 0.6f);
			g.fillRect(r.getRight() - 0.2f, y - 0.3f, 0.9f, 0.6f);
		} else {
			const float x = r.getX() + r.getWidth() * t;
			g.fillRect(x - 0.3f, r.getY() - 0.7f, 0.6f, 0.9f);
			g.fillRect(x - 0.3f, r.getBottom() - 0.2f, 0.6f, 0.9f);
		}
	}
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.fillRect(r.translated(0.35f, 0.4f));
	g.setColour(juce::Colour(0xff232323));
	g.fillRect(r);
	g.setColour(juce::Colour(0xff3a3a3a));
	g.drawRect(r, 0.2f);
	// the notch, and pin 1's dimple
	const float nr = std::min(r.getWidth(), r.getHeight()) * 0.16f;
	juce::Point<float> nc = p.notch == "E" ? juce::Point<float>(r.getRight(), r.getCentreY())
	                      : p.notch == "W" ? juce::Point<float>(r.getX(), r.getCentreY())
	                      : p.notch == "S" ? juce::Point<float>(r.getCentreX(), r.getBottom())
	                                       : juce::Point<float>(r.getCentreX(), r.getY());
	g.setColour(juce::Colour(0xff111111));
	g.fillEllipse(nc.x - nr, nc.y - nr, 2 * nr, 2 * nr);
	// its marking, along its length
	g.setColour(juce::Colour(0xffcfcfcf));
	g.setFont(sans(std::min(1.5f, std::min(r.getWidth(), r.getHeight()) * 0.3f)));
	if (vertical) {
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::rotation(-kPi / 2, r.getCentreX(), r.getCentreY()));
		g.drawText(p.marking, juce::Rectangle<float>(r.getHeight(), r.getWidth()).withCentre(r.getCentre()), juce::Justification::centred, false);
	} else {
		g.drawText(p.marking, r, juce::Justification::centred, false);
	}
}

void drawBig(juce::Graphics &g, const Part &p)
{
	const auto r = p.box;
	if (p.kind == "IC") {
		drawIc(g, p);
	} else if (p.kind == "J") { // a jack's housing
		g.setColour(juce::Colours::black.withAlpha(0.45f));
		g.fillRoundedRectangle(r.translated(0.4f, 0.5f), 0.6f);
		g.setColour(juce::Colour(0xff2b2c2e));
		g.fillRoundedRectangle(r, 0.6f);
		g.setColour(juce::Colour(0xff4a4c50));
		g.drawRoundedRectangle(r.reduced(0.4f), 0.5f, 0.3f);
		if (p.marking.isNotEmpty()) {
			g.setColour(juce::Colour(0xffa8acb2));
			g.setFont(sans(1.6f));
			g.drawText(p.marking, r.withTrimmedTop(1).withHeight(3), juce::Justification::centred, false);
		}
	} else if (p.kind == "SW") { // a slide switch: its metal frame and slot
		g.setColour(juce::Colour(0xff8f959c));
		g.fillRoundedRectangle(r, 0.4f);
		g.setColour(juce::Colour(0xff3a3e44));
		const bool v = r.getHeight() > r.getWidth();
		g.fillRoundedRectangle(v ? r.reduced(r.getWidth() * 0.3f, 1.2f) : r.reduced(1.2f, r.getHeight() * 0.3f), 0.3f);
	} else if (p.kind == "SIP") { // a connector strip to the switch board
		g.setColour(juce::Colour(0xffe9e6dc));
		g.fillRect(r);
		g.setColour(juce::Colour(0xff9a9488));
		for (float x = r.getX() + 1.27f; x < r.getRight(); x += 2.54f)
			g.fillRect(x - 0.3f, r.getCentreY() - 0.3f, 0.6f, 0.6f);
	} else if (p.kind == "REG") { // the regulator's round can
		g.setColour(juce::Colours::black.withAlpha(0.4f));
		g.fillEllipse(r.translated(0.4f, 0.5f));
		g.setColour(juce::Colour(0xffb7bcc2));
		g.fillEllipse(r);
		g.setColour(juce::Colour(0xff7d838a));
		g.drawEllipse(r.reduced(1.0f), 0.3f);
		g.setColour(juce::Colour(0xff3a3e44));
		g.setFont(sans(1.6f));
		g.drawText(p.marking, r, juce::Justification::centred, false);
	} else if (p.kind == "VR" || p.kind == "ROT") { // a pot's or a rotary switch's metal body
		g.setColour(juce::Colours::black.withAlpha(0.4f));
		g.fillEllipse(r.translated(0.5f, 0.6f));
		g.setColour(p.kind == "VR" ? juce::Colour(0xff8a9097) : juce::Colour(0xff7b8189));
		g.fillEllipse(r);
		g.setColour(juce::Colour(0xff5d6369));
		g.drawEllipse(r.reduced(0.6f), 0.35f);
	} else if (p.kind == "VRS") { // a square pot
		g.setColour(juce::Colours::black.withAlpha(0.4f));
		g.fillRect(r.translated(0.5f, 0.6f));
		g.setColour(juce::Colour(0xff9aa0a6));
		g.fillRect(r);
		g.setColour(juce::Colour(0xff60666c));
		g.drawRect(r.reduced(0.6f), 0.35f);
	} else if (p.kind == "TM") { // a trimmer's base (its rotor moves: drawBoardsLive)
		const auto b = juce::Rectangle<float>(p.d * 0.92f, p.d * 0.92f).withCentre(p.c);
		g.setColour(juce::Colours::black.withAlpha(0.4f));
		g.fillRoundedRectangle(b.translated(0.4f, 0.5f), 0.8f);
		g.setColour(juce::Colour(0xff2f6fb5));
		g.fillRoundedRectangle(b, 0.8f);
	} else if (p.kind == "T") { // the CPU clock's coil can
		g.setColour(juce::Colours::black.withAlpha(0.4f));
		g.fillRect(r.translated(0.4f, 0.5f));
		g.setColour(juce::Colour(0xffc4c9ce));
		g.fillRect(r);
		g.setColour(juce::Colour(0xff8a9096));
		g.drawRect(r.reduced(0.4f), 0.3f);
	}
}

void drawPart(juce::Graphics &g, const Part &p)
{
	if (p.kind == "R")
		drawResistor(g, p);
	else if (p.kind == "D")
		drawDiode(g, p);
	else if (p.kind == "C")
		drawCap(g, p);
	else if (p.kind == "CE")
		drawElectrolytic(g, p);
	else if (p.kind == "Q")
		drawTransistor(g, p);
	else
		drawBig(g, p);
}

// A part's value as read: "22k", "0.047 uF", "2SC945".
juce::String valueText(const Part &p)
{
	if (p.kind == "Q" || p.kind == "D")
		return p.model;
	if (p.value <= 0)
		return p.marking;
	const double v = p.value;
	if (p.kind == "R")
		return v >= 1e6 ? juce::String(v / 1e6, 1).trimCharactersAtEnd("0").trimCharactersAtEnd(".") + "M"
		     : v >= 1e3 ? juce::String(v / 1e3, 1).trimCharactersAtEnd("0").trimCharactersAtEnd(".") + "k"
		                : juce::String(juce::roundToInt(v));
	if (v < 1e-9)
		return juce::String(juce::roundToInt(v * 1e12)) + " pF";
	return juce::String(v * 1e6, v < 1e-6 ? 4 : 1).trimCharactersAtEnd("0").trimCharactersAtEnd(".") + " uF";
}

juce::String readingText(int i, double v)
{
	if (i == TM3)
		return juce::String(juce::roundToInt(v * 1e3)) + " mV";
	if (i == T1)
		return juce::String(v * 1e6, 2) + " us";
	return juce::String(v * 1e3, 2) + " ms";
}

void drawCase(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &title, const juce::String &caption)
{
	g.setColour(kCard);
	g.fillRoundedRectangle(r, 8);
	g.setColour(kCardEdge);
	g.drawRoundedRectangle(r.reduced(0.5f), 8, 1);
	g.setFont(kMono(11.0f, 2));
	g.setColour(kInk);
	g.drawText(title, r.getX() + 12, r.getY() + 6, 120, 16, juce::Justification::centredLeft);
	g.setFont(kMono(10.0f, 0));
	g.setColour(kDim);
	g.drawText(caption, r.getX() + 100, r.getY() + 6, r.getWidth() - 112, 16, juce::Justification::centredRight);
}

// A row: its dot (green at the default, orange off it), reference, name, value and track.
void drawRow(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &ref, const juce::String &name, const juce::String &value,
             float pos, bool off, bool hot)
{
	if (hot) {
		g.setColour(juce::Colours::white.withAlpha(0.04f));
		g.fillRoundedRectangle(r, 5);
	}
	g.setColour(off ? kOrange : kInSpec);
	g.fillEllipse(r.getX() + 3, r.getY() + 8, 6, 6);
	g.setFont(kMono(11.0f, 2));
	g.setColour(kInk);
	g.drawText(ref, r.getX() + 16, r.getY() + 3, 66, 16, juce::Justification::centredLeft);
	g.setFont(kMono(10.5f, 0));
	g.setColour(kDim);
	g.drawText(name, r.getX() + 82, r.getY() + 3, r.getWidth() - 82 - 84, 16, juce::Justification::centredLeft);
	g.setFont(kMono(11.0f, 1));
	g.setColour(off ? kOrange : kInk);
	g.drawText(value, rowValue(r).withTrimmedRight(4), juce::Justification::centredRight);
	const auto t = rowTrack(r);
	g.setColour(juce::Colour(0xff3a414c));
	g.fillRoundedRectangle(t, 2);
	const float x = t.getX() + t.getWidth() * juce::jlimit(0.0f, 1.0f, pos);
	g.setColour(hot ? juce::Colour(0xfff4f6f8) : juce::Colour(0xffd6dae0));
	g.fillEllipse(x - 5, t.getCentreY() - 5, 10, 10);
	g.setColour(juce::Colour(0xff5b6370));
	g.drawEllipse(x - 5, t.getCentreY() - 5, 10, 10, 1);
}

void tick(juce::Graphics &g, juce::Rectangle<float> t, float pos) // the factory's trim
{
	const float x = t.getX() + t.getWidth() * pos;
	g.setColour(kDim);
	g.fillRect(x - 0.5f, t.getY() - 6, 1.0f, 5.0f);
}

} // namespace

// ====================================================================== the view

void HardwareView::showService(bool on)
{
	m_service = on;
	m_svc = m_proc.service();
	m_zoom = 1;
	m_pan = {};
	m_hover = {};
	m_drag = {};
	m_hoverPart = -1;
	m_boards = {};
	repaint();
}

juce::Rectangle<float> HardwareView::serviceTrimRow(int i) { return trimRow(i); }

juce::AffineTransform HardwareView::underside() const
{
	return juce::AffineTransform::translation(-kContent.getX(), -kContent.getY())
	    .scaled(kFit * m_zoom)
	    .translated(kOrigin.x + m_pan.x, kOrigin.y + m_pan.y);
}

juce::Point<float> HardwareView::servicePx(juce::Point<float> boardMm) const { return boardMm.transformedBy(underside()); }

void HardwareView::serviceView(float zoom, juce::Point<float> centreMm)
{
	m_zoom = juce::jlimit(1.0f, kMaxZoom, zoom);
	m_pan = {};
	m_pan = juce::Point<float>(kCanvasW / 2, kCanvasH / 2) - centreMm.transformedBy(underside());
	clampPan();
	repaint();
}

void HardwareView::renderBoards(juce::Graphics &g, const juce::AffineTransform &t)
{
	const auto &b = boards();
	juce::Graphics::ScopedSaveState s(g);
	g.addTransform(t);
	for (const auto &bd : b.boards) {
		g.setColour(juce::Colours::black.withAlpha(0.5f));
		g.fillRoundedRectangle(bd.box.translated(1.0f, 1.2f), 1.5f);
		g.setColour(kMask);
		g.fillRoundedRectangle(bd.box, 1.5f);
		g.setColour(kMaskEdge);
		g.drawRoundedRectangle(bd.box.reduced(0.3f), 1.4f, 0.6f);
	}
	// the parts under the panel's controls first (the knobs and caps go over them), then the rest
	for (int pass = 0; pass < 2; ++pass)
		for (const auto &p : b.parts) {
			const bool under = p.kind == "VR" || p.kind == "VRS" || p.kind == "ROT";
			if (under == (pass == 0))
				drawPart(g, p);
		}
}

void HardwareView::drawBoardsLive(juce::Graphics &g, const juce::AffineTransform &t)
{
	const auto &b = boards();
	juce::Graphics::ScopedSaveState s(g);
	g.addTransform(t);
	// the trimmers' rotors and the coil's slug, at their rotations (270 degrees of travel)
	for (int i = 0; i < kTrims; ++i) {
		const auto *p = trimPart(i);
		if (p == nullptr)
			continue;
		const float a = (-135.0f + 270.0f * float(m_svc.trims[size_t(i)])) * kPi / 180.0f;
		const bool hot = (m_hover.kind == HitKind::Trimmer || m_hover.kind == HitKind::TrimRow) && m_hover.index == i;
		const bool dragged = (m_drag.kind == HitKind::Trimmer || m_drag.kind == HitKind::TrimRow) && m_drag.index == i;
		if (i == T1) {
			const auto c = p->box.getCentre();
			const float r = std::min(p->box.getWidth(), p->box.getHeight()) * 0.3f;
			juce::Path hex;
			for (int k = 0; k < 6; ++k) {
				const float q = a + float(k) * kPi / 3;
				const juce::Point<float> v(c.x + r * std::cos(q), c.y + r * std::sin(q));
				k == 0 ? hex.startNewSubPath(v) : hex.lineTo(v);
			}
			hex.closeSubPath();
			g.setColour(juce::Colour(0xff4a3a2a));
			g.fillPath(hex);
			g.setColour(juce::Colour(0xff8a7a62));
			g.drawLine(c.x - r * 0.7f * std::cos(a), c.y - r * 0.7f * std::sin(a), c.x + r * 0.7f * std::cos(a), c.y + r * 0.7f * std::sin(a), 0.35f);
		} else {
			const float r = p->d * 0.34f;
			g.setColour(juce::Colour(0xffe8e8e2));
			g.fillEllipse(p->c.x - r, p->c.y - r, 2 * r, 2 * r);
			g.setColour(juce::Colour(0xff9a9a92));
			g.drawEllipse(p->c.x - r, p->c.y - r, 2 * r, 2 * r, 0.25f);
			// the screwdriver slot, across the rotor; a pointer at its end
			const float sx = std::sin(a), sy = -std::cos(a);
			g.setColour(juce::Colour(0xff3c3c38));
			g.drawLine(p->c.x - sx * r * 0.8f, p->c.y - sy * r * 0.8f, p->c.x + sx * r * 0.8f, p->c.y + sy * r * 0.8f, 0.55f);
			g.fillEllipse(p->c.x + sx * r * 0.62f - 0.45f, p->c.y + sy * r * 0.62f - 0.45f, 0.9f, 0.9f);
		}
		if (hot || dragged || m_svc.trimOff(i)) {
			g.setColour((m_svc.trimOff(i) ? kOrange : juce::Colours::white).withAlpha(hot || dragged ? 0.9f : 0.6f));
			g.drawEllipse(p->box.expanded(0.8f), 0.4f);
		}
	}
	// the knobs on their pots, the rotary switches and SCALE where the panel has them, the keys and
	// LEDs on the switch board, folded out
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
	}
	g.addTransform(juce::AffineTransform::translation(0, b.fold));
	for (size_t i = 0; i < all.size(); ++i) {
		const auto &e = all[i];
		if (e.type == "key")
			drawKey(g, e, m_held.down(int(i)), m_hover.index == int(i) || m_drag.index == int(i));
	}
	for (const auto &e : all)
		if (e.type == "led")
			drawLed(g, e, ledLevel(e));
}

void HardwareView::drawDrawer(juce::Graphics &g)
{
	g.setColour(juce::Colour(0xff111317));
	g.fillRect(kCanvasW, 0.0f, kDrawerW, kCanvasH);

	drawCase(g, kTrimCase, "TRIMMERS", "S1 p.8   tick: the factory's");
	for (int i = 0; i < kTrims; ++i) {
		const auto r = trimRow(i);
		const bool hot = (m_hover.kind == HitKind::TrimRow || m_hover.kind == HitKind::Trimmer) && m_hover.index == i;
		const bool dragged = (m_drag.kind == HitKind::TrimRow || m_drag.kind == HitKind::Trimmer) && m_drag.index == i;
		// while TM3 is dragged its reading waits for the board (rebuilt on release)
		const juce::String reading = dragged && i == TM3 ? juce::String("...") : readingText(i, m_proc.trimReading(i));
		drawRow(g, r, kTrimDefs[i].ref, kTrimDefs[i].name, reading, float(m_svc.trims[size_t(i)]), m_svc.trimOff(i), hot || dragged);
		tick(g, rowTrack(r), float(trimFactory(i)));
	}
}

void HardwareView::paintService(juce::Graphics &g)
{
	g.setColour(juce::Colour(0xff0d0e10));
	g.fillRect(0.0f, 0.0f, kCanvasW, kCanvasH);
	const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
	if (m_boards.isNull() || m_boardsZoom != m_zoom || m_boardsPan != m_pan || std::abs(m_boardsScale - scale) > 0.01f) {
		m_boardsZoom = m_zoom;
		m_boardsPan = m_pan;
		m_boardsScale = scale;
		m_boards = juce::Image(juce::Image::ARGB, int(std::ceil(kCanvasW * scale)), int(std::ceil(kCanvasH * scale)), true);
		juce::Graphics bg(m_boards);
		renderBoards(bg, underside().scaled(scale));
	}
	{
		juce::Graphics::ScopedSaveState s(g);
		g.reduceClipRegion(juce::Rectangle<int>(0, 0, int(kCanvasW), int(kCanvasH)));
		g.drawImage(m_boards, juce::Rectangle<float>(0, 0, kCanvasW, kCanvasH));
		drawBoardsLive(g, underside());
		// the part under the mouse, ringed
		if (m_hoverPart >= 0 && m_hoverPart < int(boards().parts.size())) {
			const auto &p = boards().parts[size_t(m_hoverPart)];
			const auto r = (m_hoverPart < boards().smallCount ? juce::Rectangle<float>(p.vertical ? 4.0f : 10.0f, p.vertical ? 10.0f : 4.0f).withCentre(p.c) : p.box.expanded(0.8f))
			                   .transformedBy(underside());
			g.setColour(juce::Colours::white.withAlpha(0.8f));
			g.drawRoundedRectangle(r, 3, 1.2f);
		}
	}
	drawDrawer(g);
}

juce::String HardwareView::serviceStatus() const
{
	juce::String s;
	const auto &b = boards();
	if (m_hoverPart >= 0 && m_hoverPart < int(b.parts.size())) {
		const auto &p = b.parts[size_t(m_hoverPart)];
		s << p.ref;
		const auto v = valueText(p);
		if (v.isNotEmpty())
			s << " " << v;
	} else {
		s << "wheel: zoom, drag: move";
	}
	return s;
}

int HardwareView::partAt(juce::Point<float> px) const
{
	const auto mm = px.transformedBy(underside().inverted());
	const auto &b = boards();
	// the trimmers, ICs, jacks and the like by their boxes; the small parts by their bodies
	for (size_t i = size_t(b.smallCount); i < b.parts.size(); ++i) {
		const auto &p = b.parts[i];
		if (p.kind != "VR" && p.kind != "VRS" && p.kind != "ROT" && p.box.contains(mm))
			return int(i);
	}
	int best = -1;
	float bestD = 2.6f;
	for (int i = 0; i < b.smallCount; ++i) {
		const auto &p = b.parts[size_t(i)];
		const auto d = mm - p.c;
		const float along = std::abs(p.vertical ? d.y : d.x), across = std::abs(p.vertical ? d.x : d.y);
		const float dist = std::max(0.0f, along - 3.0f) + across;
		if (dist < bestD)
			bestD = dist, best = i;
	}
	return best;
}

HardwareView::Hit HardwareView::hitService(juce::Point<float> px) const
{
	if (px.x >= kCanvasW) {
		for (int i = 0; i < kTrims; ++i)
			if (trimRow(i).contains(px))
				return {HitKind::TrimRow, i};
		return {HitKind::Drawer, -1};
	}
	const auto mm = px.transformedBy(underside().inverted());
	for (int i = 0; i < kTrims; ++i)
		if (const auto *p = trimPart(i); p != nullptr && p->box.expanded(0.5f).contains(mm))
			return {HitKind::Trimmer, i};
	const auto &all = elements();
	for (size_t i = 0; i < all.size(); ++i) {
		const auto &e = all[i];
		if (e.type == "knob") {
			if (mm.getDistanceFrom(e.centre) < (float(double(e.v["knob_d"])) + 3) / 2)
				return {HitKind::Knob, int(i)};
		} else if (e.type == "rotary_switch") {
			if (mm.getDistanceFrom(e.centre) < float(double(e.v["d"])) / 2 + 1)
				return {HitKind::Switch, int(i)};
		} else if (e.type == "slide_switch" && e.box.expanded(1.5f).contains(mm)) {
			return {HitKind::Slide, int(i)};
		} else if (e.type == "key" && e.box.translated(0, boards().fold).contains(mm)) {
			return {HitKind::Key, int(i)};
		}
	}
	return {HitKind::Board, -1};
}

void HardwareView::applyService(bool rebuild)
{
	if (rebuild) {
		m_proc.setService(m_svc);
	} else {
		// the clocks alone: TM3 as the processor has it until the release
		auto s = m_proc.service();
		s.trims[TM1] = m_svc.trims[TM1];
		s.trims[TM2] = m_svc.trims[TM2];
		s.trims[T1] = m_svc.trims[T1];
		m_proc.setService(s);
	}
}

void HardwareView::setTrim(int i, double rotation, bool rebuild)
{
	m_svc.trims[size_t(i)] = juce::jlimit(0.0, 1.0, rotation);
	if (rebuild)
		applyService(true);
	else if (i != TM3) // the clocks follow the drag; TM3 waits for the release (it rebuilds the board)
		applyService(false);
	repaint();
}

void HardwareView::serviceDown(const juce::MouseEvent &e, const Hit &h)
{
	m_drag = h;
	m_dragStart = e.position;
	if (h.kind == HitKind::TrimRow) {
		const auto t = rowTrack(trimRow(h.index));
		setTrim(h.index, (e.position.x - t.getX()) / t.getWidth(), false);
	} else if (h.kind == HitKind::Trimmer) {
		m_dragStartTrim = m_svc.trims[size_t(h.index)];
	} else if (h.kind == HitKind::Board || h.kind == HitKind::None) {
		m_panning = true;
		m_dragPan = m_pan;
		m_drag = {};
	} else {
		m_drag = {};
	}
	repaint();
}

void HardwareView::serviceDrag(const juce::MouseEvent &e)
{
	if (m_panning) {
		m_pan = m_dragPan + (e.position - m_dragStart);
		clampPan();
	} else if (m_drag.kind == HitKind::TrimRow) {
		const auto t = rowTrack(trimRow(m_drag.index));
		setTrim(m_drag.index, (e.position.x - t.getX()) / t.getWidth(), false);
	} else if (m_drag.kind == HitKind::Trimmer) {
		const float range = e.mods.isShiftDown() ? 1500.0f : 300.0f;
		setTrim(m_drag.index, m_dragStartTrim + (m_dragStart.y - e.position.y) / range, false);
	}
	repaint();
}

void HardwareView::serviceUp(const juce::MouseEvent &)
{
	if (m_drag.kind == HitKind::TrimRow || m_drag.kind == HitKind::Trimmer)
		setTrim(m_drag.index, m_svc.trims[size_t(m_drag.index)], true);
	m_panning = false;
}

void HardwareView::serviceDoubleClick(const Hit &h)
{
	if (h.kind == HitKind::TrimRow || h.kind == HitKind::Trimmer) {
		setTrim(h.index, trimFactory(h.index), true);
	} else if (h.kind == HitKind::Board || h.kind == HitKind::None) {
		m_zoom = 1;
		m_pan = {};
	}
	repaint();
}

void HardwareView::serviceWheel(const juce::MouseEvent &e, const juce::MouseWheelDetails &w, const Hit &h)
{
	if (h.kind == HitKind::TrimRow || h.kind == HitKind::Trimmer) {
		setTrim(h.index, m_svc.trims[size_t(h.index)] + w.deltaY * (e.mods.isShiftDown() ? 0.01f : 0.05f), true);
	} else if (e.position.x < kCanvasW && e.position.y < kCanvasH) {
		zoomService(std::exp(w.deltaY * 1.5f), e.position);
	}
}

void HardwareView::mouseMagnify(const juce::MouseEvent &e, float scaleFactor)
{
	if (m_service && e.position.x < kCanvasW && e.position.y < kCanvasH)
		zoomService(scaleFactor, e.position);
}

void HardwareView::zoomService(float factor, juce::Point<float> about)
{
	const float z = juce::jlimit(1.0f, kMaxZoom, m_zoom * factor);
	if (z == m_zoom)
		return;
	const auto mm = about.transformedBy(underside().inverted());
	m_zoom = z;
	const auto now = mm.transformedBy(underside());
	m_pan += about - now;
	clampPan();
	repaint();
}

void HardwareView::clampPan()
{
	// the boards' extent in view px at this zoom: kept over the canvas, centred while they fit
	const float w = kContent.getWidth() * kFit * m_zoom, h = kContent.getHeight() * kFit * m_zoom;
	auto axis = [](float &pan, float origin, float size, float view) {
		if (size <= view) {
			pan = 0;
			return;
		}
		const float left = origin + pan;
		pan += juce::jlimit(view - size, 0.0f, left) - left;
	};
	axis(m_pan.x, kOrigin.x, w, kCanvasW);
	axis(m_pan.y, kOrigin.y, h, kCanvasH);
}

} // namespace tr606
