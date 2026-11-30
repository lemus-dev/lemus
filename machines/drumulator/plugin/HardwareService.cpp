// SERVICE: the board's adjustments as the 303's, 808's and 909's SERVICE views lay theirs out: a
// scope and its readouts, the trimmers with their procedure (SM p.18), on cards at the right.
#include "HardwareView.h"
#include "Fonts.h"

#include "DrumulatorPanel.h"

#include <algorithm>
#include <cmath>

namespace drumulator {

namespace {

const juce::Colour kOrange(0xffff8c1a), kProbe(0xfff5d742), kCardText(0xffc9cfd8), kDim(0xff8a929e);

// the right-hand side, view px
constexpr float kDrawerW = 304;
constexpr float kCanvasW = float(HardwareView::kWidth) - kDrawerW;
constexpr float kIx = kCanvasW + 8, kIw = kDrawerW - 16;
// the scope under the board, wide; the readouts, trimmers, procedure and the part at the right
const juce::Rectangle<float> kScopeCase(8, 641, kCanvasW - 16, 276), kScopeScreen(20, 665, kCanvasW - 40, 200);
const juce::Rectangle<float> kHzCase(kIx, 8, 140, 56), kVppCase(kIx + kIw - 140, 8, 140, 56);
const juce::Rectangle<float> kTrimCase(kIx, 72, kIw, 168);
const juce::Rectangle<float> kHowCase(kIx, 248, kIw, 132);
const juce::Rectangle<float> kPartCase(kIx, 388, kIw, float(HardwareView::kPanelHeight) - 8 - 388);
juce::Rectangle<float> trimRow(int i) { return {kTrimCase.getX() + 6, kTrimCase.getY() + 30 + float(i) * 66, kTrimCase.getWidth() - 12, 62}; }
juce::Rectangle<float> trimTrack(int i) { return {trimRow(i).getX() + 26, trimRow(i).getY() + 42, trimRow(i).getWidth() - 52, 4}; }
juce::Rectangle<float> setUpPill(int i) { return {trimRow(i).getRight() - 76, trimRow(i).getY() + 6, 68, 18}; }

constexpr float kTimes[] = {0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f}; // ms a division
constexpr float kVolts[] = {0.05f, 0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 5.0f};  // V a division
// where SERVICE's probe can go, in the order its caption steps through them
constexpr int kProbes[] = {-1, kJackLoTom, kJackMidHiTom, kJacks};
juce::String probeName(int p)
{
	return p == kJackLoTom ? "LO TOM" : p == kJackMidHiTom ? "H/M TOMS" : p == kJacks ? "MIX OUT" : "";
}
juce::String timeText(float ms) { return ms < 1 ? juce::String(juce::roundToInt(ms * 1000)) + " us" : juce::String(ms, 0) + " ms"; }
juce::String voltText(float v) { return v < 1 ? juce::String(juce::roundToInt(v * 1000)) + " mV" : juce::String(v, 0) + " V"; }

void drawTrimmerKnob(juce::Graphics &g, juce::Point<float> c, float r, float v, bool hot)
{
	// a cermet trimmer's top: the slotted rotor, 270 degrees of travel
	g.setColour(juce::Colour(0xff15171a));
	g.fillEllipse(c.x - r - 1.5f, c.y - r - 1.5f, 2 * r + 3, 2 * r + 3);
	g.setColour(hot ? kOrange : juce::Colour(0xff2f6db5));
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	g.setColour(juce::Colour(0xffe8e8e0));
	g.fillEllipse(c.x - r * 0.62f, c.y - r * 0.62f, r * 1.24f, r * 1.24f);
	const float a = juce::degreesToRadians(-135.0f + 270.0f * v);
	const juce::Point<float> d(std::sin(a), -std::cos(a));
	g.setColour(juce::Colour(0xff333333));
	g.drawLine(c.x - d.x * r * 0.55f, c.y - d.y * r * 0.55f, c.x + d.x * r * 0.55f, c.y + d.y * r * 0.55f, 1.6f);
}

} // namespace

// ------------------------------------------------------------------ the board
// The main board as the service view shows it: component side, seen from inside the opened case
// with the rear at the top, as docs/board.json traces it from photographs (the chips by the
// schematic's grid codes; the keys, LEDs, pads and pots placed from docs/panel.json, mirrored). The
// tom filters' corner (SM p.18), where the trimmers turn and the test points take a jumper, is
// traced in its close-up's frame (mm about that photograph's centre), scaled into board mm by
// board.json's "corner".
namespace {

const juce::var &boardJson()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(DrumulatorPanel::board_json, DrumulatorPanel::board_jsonSize));
	return v;
}
float num(const juce::var &v) { return float(double(v)); }
juce::Rectangle<float> rectOf(const juce::var &v) { return {num(v[0]), num(v[1]), num(v[2]), num(v[3])}; }

// board mm -> view px, and the close-up's mm -> board mm
struct Map {
	juce::Point<float> o;
	float s = 1;
	juce::Point<float> c0;
	float ck = 1;
	juce::Point<float> P(float x, float y) const { return o + juce::Point<float>(x, y) * s; }
	juce::Rectangle<float> R(float x, float y, float w, float h) const { return {o.x + x * s, o.y + y * s, w * s, h * s}; }
	juce::Rectangle<float> R(juce::Rectangle<float> r) const { return R(r.getX(), r.getY(), r.getWidth(), r.getHeight()); }
	juce::Point<float> C(float x, float y) const { return P(c0.x + x * ck, c0.y + y * ck); }
	float L(float mm) const { return mm * s; }
	float CL(float mm) const { return mm * ck * s; }
};

// the photographs' colours: the teal solder mask, its white print, tinned pads
const juce::Colour kMask(0xff1d6a84), kSilkW(0xffe6eef0), kPad(0xffc6cbcf);
const juce::Colour kBody(0xff26272b), kPrint(0xffaeb2b8), kLeg(0xffb4b9be);

// the whole board, across the canvas, its rear jacks clear of the top
constexpr float kS = 1.77f;
Map overview()
{
	const auto &b = boardJson();
	Map m;
	m.s = kS;
	m.o = {(kCanvasW - num(b["size"][0]) * kS) / 2, 38};
	m.c0 = {num(b["corner"]["origin"][0]), num(b["corner"]["origin"][1])};
	m.ck = num(b["corner"]["scale"]);
	return m;
}

// the corner's trace, in the close-up's mm
struct Group { float x, y0, pitch; int n; float half; };
constexpr Group kResistors[] = {{-33.75f, -20.7f, 2.53f, 4, 5.1f}, {-18.35f, -21.1f, 2.6f, 4, 5.1f}, {-1.05f, -22.4f, 3.05f, 3, 5.1f},
                                {15.35f, -22.8f, 3.05f, 3, 5.1f},  {-31.6f, 8.5f, 2.2f, 3, 6.4f},   {28.6f, 6.4f, 2.3f, 3, 6.4f}};
struct Label { const char *text; float x, y; };
constexpr Label kLabels[] = {{"R30", -0.5f, -12.1f}, {"R38", -32.3f, 5.2f}, {"R40", -32.1f, 17.2f}, {"R41", 39.4f, 6.4f}, {"R42", 39.4f, 8.7f},
                             {"R43", 39.4f, 11.0f}, {"C14", -6.6f, 11.7f}, {"C15", -8.7f, 16.0f}, {"C18", 4.0f, 8.3f}, {"C19", 4.9f, 13.7f},
                             {"AGND", -28.3f, 24.1f}, {"MID TOM", -32.1f, -9.2f}, {"LO TOM", 29.2f, -8.9f}};
constexpr Label kTestPrint[] = {{"JPR FOR", 31.6f, -21.3f}, {"MT OSC", 31.6f, -18.7f}, {"LT OSC", 31.6f, -16.1f}};
const juce::Point<float> kTrimC[2] = {{29.2f, -1.6f}, {-32.1f, -2.3f}}; // RT4, RT3 (as the params: 0 low tom)
const juce::Point<float> kTestPads[2][2] = {{{26.6f, -16.1f}, {29.3f, -16.1f}}, {{26.8f, -18.7f}, {29.5f, -18.7f}}}; // LT OSC, MT OSC
juce::Rectangle<float> trimmerRect(int t)
{
	const auto m = overview();
	return juce::Rectangle<float>(m.CL(9.8f), m.CL(9.8f)).withCentre(m.C(kTrimC[t].x, kTrimC[t].y));
}
juce::Rectangle<float> testRect(int t)
{
	const auto m = overview();
	return juce::Rectangle<float>(m.C(kTestPads[t][0].x - 1.6f, kTestPads[t][0].y - 1.3f), m.C(kTestPads[t][1].x + 1.6f, kTestPads[t][0].y + 1.3f));
}

// the parts list in the PART card: every chip by its grid code, row by row from the rear
const std::vector<int> &chipOrder()
{
	static const std::vector<int> v = [] {
		const auto &chips = *boardJson()["chips"].getArray();
		std::vector<int> o;
		for (int i = 0; i < chips.size(); ++i)
			o.push_back(i);
		auto key = [&](int i) {
			const auto loc = chips.getReference(i)["loc"].toString();
			return std::make_pair(loc.getLastCharacter(), loc.getIntValue());
		};
		std::sort(o.begin(), o.end(), [&](int a, int b) { return key(a) < key(b); });
		return o;
	}();
	return v;
}
constexpr int kListRows = 22;
juce::Rectangle<float> partListRow(int k)
{
	const float colW = (kPartCase.getWidth() - 28) / 3;
	return {kPartCase.getX() + 14 + float(k / kListRows) * colW, kPartCase.getY() + 172 + float(k % kListRows) * 15, colW, 15};
}

void pad(juce::Graphics &g, juce::Point<float> c, float r)
{
	// a tinned pad, the lead's end in it
	g.setColour(kPad);
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	if (r > 1.2f) {
		g.setColour(juce::Colour(0xff8a9095));
		g.fillEllipse(c.x - r * 0.4f, c.y - r * 0.4f, r * 0.8f, r * 0.8f);
	}
}

void silk(juce::Graphics &g, const juce::String &t, juce::Point<float> c, float px, juce::Justification j = juce::Justification::centred)
{
	g.setFont(fonts::legend(px / 0.716f));
	g.setColour(kSilkW);
	auto r = juce::Rectangle<float>(px * 24, px * 2).withCentre(c);
	if (j == juce::Justification::centredLeft)
		r = r.withX(c.x);
	g.drawText(t, r, j, false);
}

float silkLine(const Map &m) { return juce::jmax(0.6f, m.L(0.3f)); }

// a silkscreen outline about a centre, rotated with its part
void silkBox(juce::Graphics &g, const Map &m, juce::Point<float> c, float len, float wid, float ang, float corner = 0)
{
	juce::Path p;
	p.addRoundedRectangle(-len / 2, -wid / 2, len, wid, corner);
	g.setColour(kSilkW.withAlpha(0.75f));
	g.strokePath(p, juce::PathStrokeType(silkLine(m)), juce::AffineTransform::rotation(ang).translated(c));
}

void resistorAt(juce::Graphics &g, const Map &m, juce::Point<float> a, juce::Point<float> b, float bodyMm, bool outline = true)
{
	// lying flat between its pads: leads, a beige body (values not legible: no colour code)
	const auto c = (a + b) * 0.5f;
	const float ang = std::atan2(b.y - a.y, b.x - a.x);
	if (outline)
		silkBox(g, m, c, a.getDistanceFrom(b) + m.L(2.6f), m.L(3.0f), ang, m.L(0.6f));
	g.setColour(kLeg);
	g.drawLine(a.x, a.y, b.x, b.y, juce::jmax(0.6f, m.L(0.5f)));
	pad(g, a, m.L(0.85f));
	pad(g, b, m.L(0.85f));
	const float len = m.L(bodyMm), wid = m.L(2.3f);
	juce::Path body;
	body.addRoundedRectangle(-len / 2, -wid / 2, len, wid, wid / 2);
	body.applyTransform(juce::AffineTransform::rotation(ang).translated(c));
	g.setColour(juce::Colours::black.withAlpha(0.25f));
	g.fillPath(body, juce::AffineTransform::translation(m.L(0.2f), m.L(0.3f)));
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xffeee0c2), c.x, c.y - wid / 2, juce::Colour(0xffbfab88), c.x, c.y + wid / 2, false));
	g.fillPath(body);
}

void discAt(juce::Graphics &g, juce::Rectangle<float> r, juce::Colour c, const char *code = nullptr, float codePx = 0)
{
	// a ceramic disc seen from above: its dipped coat, lighter where it bulges
	g.setColour(juce::Colours::black.withAlpha(0.25f));
	g.fillEllipse(r.translated(r.getWidth() * 0.04f, r.getHeight() * 0.07f));
	g.setGradientFill(juce::ColourGradient(c.brighter(0.18f), r.getCentreX() - r.getWidth() * 0.15f, r.getCentreY() - r.getHeight() * 0.2f, c.darker(0.2f), r.getRight(),
	                                       r.getBottom(), true));
	g.fillEllipse(r);
	g.setColour(c.darker(0.45f).withAlpha(0.5f));
	g.drawEllipse(r, 0.6f);
	if (code != nullptr && codePx > 4) {
		g.setFont(fonts::legend(codePx / 0.716f));
		g.setColour(juce::Colour(0xff3a2a1a));
		g.drawText(code, r, juce::Justification::centred, false);
	}
}

// A DIP as the photographs show them: pads on the 2.54 mm grid, the legs between them and the
// body, the type printed along it, the silkscreen's outline with pin 1's notch toward the rear
// and the grid code under it. r is its outline as traced (pads, or the socket, included): the
// part is placed by its centre at the package's own size. A smaller part sits at the front end
// of a bigger socket (the 6116s in 28-pin sockets), as the photograph shows.
void chip(juce::Graphics &g, const Map &m, juce::Rectangle<float> r, int pins, int socket, const juce::String &loc, const juce::String &type)
{
	const bool vertical = r.getHeight() >= r.getWidth();
	const int perSide = juce::jmax(1, pins / 2), sockPer = juce::jmax(perSide, socket / 2);
	const bool wide = juce::jmax(pins, socket) >= 24;
	const float row = wide ? 15.24f : 7.62f, bodyW = wide ? 13.6f : 6.35f;
	const float bodyL = float(perSide) * 2.54f + 1.2f, shift = float(sockPer - perSide) * 1.27f;
	const auto c = r.getCentre();
	// u along the part (toward the front, or the right), v across it
	auto at = [&](float u, float v) { return vertical ? m.P(c.x + v, c.y + u) : m.P(c.x + u, c.y + v); };
	auto box = [&](float u0, float v0, float u1, float v1) { return juce::Rectangle<float>(at(u0, v0), at(u1, v1)); };
	const float sl = float(sockPer) * 1.27f;

	// the print: its outline, the notch's gap and dip, the grid code
	const float ou = sl + 0.9f, ov = row / 2 + 1.5f;
	const auto outline = box(-ou, -ov, ou, ov);
	g.setColour(kSilkW.withAlpha(0.75f));
	g.drawRect(outline, silkLine(m));
	const float nr = 1.1f;
	const auto nc = at(-ou, 0);
	g.setColour(kMask);
	g.fillRect(juce::Rectangle<float>(m.L(nr * 2), m.L(nr * 2)).withCentre(nc).reduced(vertical ? 0 : m.L(nr * 0.55f), vertical ? m.L(nr * 0.55f) : 0));
	juce::Path dip;
	dip.addCentredArc(nc.x, nc.y, m.L(nr), m.L(nr), 0, vertical ? juce::MathConstants<float>::halfPi : 0,
	                  vertical ? juce::MathConstants<float>::halfPi * 3 : juce::MathConstants<float>::pi, true);
	g.setColour(kSilkW.withAlpha(0.75f));
	g.strokePath(dip, juce::PathStrokeType(silkLine(m)));
	if (loc.isNotEmpty())
		silk(g, loc, vertical ? at(ou + 1.7f, 0) : at(0, ov + 1.7f), m.L(1.6f));

	// the pads, a socket's for each of its positions
	for (int i = 0; i < sockPer; ++i)
		for (float v : {-row / 2, row / 2})
			pad(g, at((float(i) - float(sockPer - 1) / 2) * 2.54f, v), m.L(0.85f));
	if (socket > 0) {
		// the socket: its black frame, a contact at each position, open where no pin is
		const auto frame = box(-sl - 0.4f, -row / 2 - 1.1f, sl + 0.4f, row / 2 + 1.1f);
		g.setColour(juce::Colours::black.withAlpha(0.3f));
		g.fillRect(frame.translated(m.L(0.25f), m.L(0.4f)));
		g.setColour(juce::Colour(0xff1b1c1f));
		g.fillRect(frame);
		g.setColour(juce::Colour(0xff2d2f33));
		g.drawRect(frame, 0.6f);
		g.setColour(juce::Colour(0xff121214));
		g.fillRect(box(-sl + 1.2f, -row / 2 + 1.6f, sl - 1.2f, row / 2 - 1.6f));
		for (int i = 0; i < sockPer; ++i) {
			const float u = (float(i) - float(sockPer - 1) / 2) * 2.54f;
			for (float v : {-row / 2, row / 2}) {
				g.setColour(juce::Colour(0xff0b0b0c));
				g.fillRect(juce::Rectangle<float>(m.L(1.3f), m.L(1.3f)).withCentre(at(u, v)));
				g.setColour(juce::Colour(0xff9b8a5c));
				g.fillEllipse(juce::Rectangle<float>(m.L(0.6f), m.L(0.6f)).withCentre(at(u, v)));
			}
		}
	}
	// the legs, from the body's sides down to their pads
	g.setColour(kLeg);
	for (int i = 0; i < perSide; ++i) {
		const float u = shift + (float(i) - float(perSide - 1) / 2) * 2.54f;
		for (float sgn : {-1.0f, 1.0f})
			g.fillRect(box(u - 0.45f, sgn * bodyW / 2, u + 0.45f, sgn * (row / 2 + 0.3f)));
	}
	// the body: black epoxy, its edge catching the light; the notch, pin 1's dimple
	const auto body = box(shift - bodyL / 2, -bodyW / 2, shift + bodyL / 2, bodyW / 2);
	const float rad = m.L(0.35f);
	g.setColour(juce::Colours::black.withAlpha(0.3f));
	g.fillRoundedRectangle(body.translated(m.L(0.25f), m.L(0.4f)), rad);
	g.setGradientFill(juce::ColourGradient(kBody.brighter(0.12f), body.getX(), body.getY(), kBody.darker(0.25f), body.getRight(), body.getBottom(), false));
	g.fillRoundedRectangle(body, rad);
	g.setColour(juce::Colour(0x1effffff));
	g.drawRoundedRectangle(body.reduced(0.3f), rad, 0.7f);
	{
		juce::Graphics::ScopedSaveState ss(g);
		g.reduceClipRegion(body.toNearestInt());
		const auto n = at(shift - bodyL / 2, 0);
		const float r0 = m.L(wide ? 1.3f : 0.9f);
		g.setColour(juce::Colour(0xff121315));
		g.fillEllipse(n.x - r0, n.y - r0, 2 * r0, 2 * r0);
	}
	const auto dimple = at(shift - bodyL / 2 + (wide ? 2.6f : 1.6f), (vertical ? -1.0f : 1.0f) * (bodyW / 2 - (wide ? 2.2f : 1.3f)));
	const float dr = m.L(wide ? 0.9f : 0.5f);
	g.setColour(juce::Colour(0xff1a1b1e));
	g.fillEllipse(dimple.x - dr, dimple.y - dr, 2 * dr, 2 * dr);
	if (type == "2764") { // the program ROM: its window under a printed label
		const auto lab = box(shift - bodyL * 0.33f, -bodyW * 0.36f, shift + bodyL * 0.33f, bodyW * 0.36f);
		g.setColour(juce::Colour(0xffd3d6dc));
		g.fillRect(lab);
		g.setColour(juce::Colour(0xff8f939a));
		g.drawRect(lab, 0.6f);
	} else {
		juce::Graphics::ScopedSaveState ss(g);
		g.addTransform(juce::AffineTransform::rotation(vertical ? juce::MathConstants<float>::halfPi : 0).translated(at(shift, 0)));
		g.setFont(fonts::mono(m.L(wide ? 2.4f : 1.75f)));
		g.setColour(kPrint);
		g.drawText(type, juce::Rectangle<float>(m.L(bodyL), m.L(bodyW * 0.8f)).withCentre({}), juce::Justification::centred, false);
	}
}

void trimmerAt(juce::Graphics &g, juce::Point<float> c, float r, float v, bool spacer, bool hot)
{
	// a 10k cermet trimmer: its white body, the black knurled rotor and its slot
	const float half = r * 1.17f;
	const juce::Rectangle<float> body(c.x - half, c.y - half, 2 * half, 2 * half);
	g.setColour(juce::Colours::black.withAlpha(0.3f));
	g.fillRoundedRectangle(body.translated(r * 0.1f, r * 0.15f), r * 0.2f);
	g.setColour(juce::Colour(0xffeceae2));
	g.fillRoundedRectangle(body, r * 0.2f);
	if (spacer) {
		const float rs = r * 1.27f;
		g.setColour(juce::Colour(0xffd9d2b0));
		g.fillEllipse(c.x - rs, c.y - rs, 2 * rs, 2 * rs);
	}
	juce::Path rotor;
	for (int i = 0; i <= 120; ++i) {
		const float a = juce::MathConstants<float>::twoPi * float(i) / 120.0f;
		const float rr = r * (1.0f - 0.05f * (0.5f + 0.5f * std::cos(a * 30.0f)));
		const juce::Point<float> q(c.x + std::sin(a) * rr, c.y - std::cos(a) * rr);
		i == 0 ? rotor.startNewSubPath(q) : rotor.lineTo(q);
	}
	rotor.closeSubPath();
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillPath(rotor, juce::AffineTransform::translation(r * 0.07f, r * 0.12f));
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4c50), c.x - r * 0.5f, c.y - r * 0.6f, juce::Colour(0xff151618), c.x + r, c.y + r, true));
	g.fillPath(rotor);
	const float a = juce::degreesToRadians(-135.0f + 270.0f * v);
	const juce::Point<float> d(std::sin(a), -std::cos(a));
	g.setColour(juce::Colour(0xff0a0a0b));
	g.drawLine(c.x - d.x * r * 0.78f, c.y - d.y * r * 0.78f, c.x + d.x * r * 0.78f, c.y + d.y * r * 0.78f, juce::jmax(1.0f, r * 0.22f));
	if (hot) {
		g.setColour(kOrange.withAlpha(0.9f));
		g.drawEllipse(c.x - half - 2.5f, c.y - half - 2.5f, 2 * half + 5, 2 * half + 5, 1.5f);
	}
}

// everything on the board that doesn't move
void drawBoardStatic(juce::Graphics &g, const Map &m, const juce::var &panel)
{
	const auto &b = boardJson();
	const float W = num(b["size"][0]), H = num(b["size"][1]);
	const float ax = num(b["panelMirror"][0]), by0 = num(b["panelMirror"][1]);
	auto fromPanel = [&](float px, float py) { return juce::Point<float>(ax - px, py + by0); };
	// the board: the mask, its cut edge
	const auto br = m.R(0, 0, W, H);
	g.setColour(juce::Colours::black.withAlpha(0.4f));
	g.fillRoundedRectangle(br.translated(0, m.L(1.0f)).expanded(m.L(0.5f)), m.L(2.5f));
	g.setColour(kMask.darker(0.35f));
	g.fillRoundedRectangle(br, m.L(2));
	g.setColour(kMask);
	g.fillRoundedRectangle(br.reduced(m.L(0.8f)), m.L(1.6f));
	// the print's dividing lines, the panel's keys and pads as their switches' outlines (the
	// switches on the other side), the LEDs' and displays' pads
	g.setColour(kSilkW.withAlpha(0.75f));
	for (const auto &l : *b["lines"].getArray())
		g.drawLine(juce::Line<float>(m.P(num(l[0]), num(l[1])), m.P(num(l[2]), num(l[3]))), silkLine(m));
	for (const char *list : {"keys", "pads"})
		for (const auto &k : *panel[list].getArray()) {
			const bool padKey = juce::String(list) == "pads";
			const auto c = fromPanel(num(k["c"][0]), num(k["c"][1]));
			const float s = padKey ? 24.0f : 14.0f;
			g.setColour(kSilkW.withAlpha(0.75f));
			g.drawRect(m.R(c.x - s / 2, c.y - s / 2, s, s), silkLine(m));
			for (float dx : {-s * 0.3f, s * 0.3f})
				for (float dy : {-s * 0.3f, s * 0.3f})
					pad(g, m.P(c.x + dx, c.y + dy), m.L(0.9f));
			silk(g, k["label"].toString().replace("\n", " "), m.P(c.x, c.y - s * 0.05f), m.L(padKey ? 1.8f : 1.35f));
		}
	for (const auto &l : *panel["leds"].getArray()) {
		const auto c = fromPanel(num(l["c"][0]), num(l["c"][1]));
		const auto cc = m.P(c.x, c.y);
		juce::Path p; // the LED's outline, flat on the cathode side
		p.addCentredArc(cc.x, cc.y, m.L(2.7f), m.L(2.7f), 0, 0.5f, juce::MathConstants<float>::twoPi - 0.5f, true);
		p.closeSubPath();
		g.setColour(kSilkW.withAlpha(0.75f));
		g.strokePath(p, juce::PathStrokeType(silkLine(m)));
		pad(g, m.P(c.x - 1.27f, c.y), m.L(0.75f));
		pad(g, m.P(c.x + 1.27f, c.y), m.L(0.75f));
	}
	for (const auto &dsp : *panel["displays"].getArray()) {
		const auto c = fromPanel(num(dsp["c"][0]), num(dsp["c"][1]));
		for (float dx : {-7.6f, 7.6f}) { // two TIL312s each
			g.setColour(kSilkW.withAlpha(0.75f));
			g.drawRect(m.R(c.x + dx - 6.5f, c.y - 9.5f, 13, 19), silkLine(m));
			for (int i = 0; i < 7; ++i)
				for (float px : {-3.81f, 3.81f})
					pad(g, m.P(c.x + dx + px, c.y - 7.6f + 2.54f * float(i)), m.L(0.75f));
		}
	}
	// mounting screws: pan heads on their pads
	for (const auto &s : {juce::Point<float>(8.2f, 158.2f), juce::Point<float>(97.1f, 117.3f), juce::Point<float>(237.5f, 117.3f), juce::Point<float>(325.0f, 158.2f),
	                      juce::Point<float>(97.1f, 198.6f), juce::Point<float>(169.2f, 304.8f), juce::Point<float>(325.0f, 317.8f)}) {
		const auto c = m.P(s.x, s.y);
		const float r = m.L(3.2f), rp = m.L(4.3f);
		g.setColour(kPad.withAlpha(0.8f));
		g.fillEllipse(c.x - rp, c.y - rp, 2 * rp, 2 * rp);
		g.setColour(juce::Colours::black.withAlpha(0.3f));
		g.fillEllipse(c.x - r + m.L(0.2f), c.y - r + m.L(0.4f), 2 * r, 2 * r);
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe8ebee), c.x - r * 0.5f, c.y - r * 0.5f, juce::Colour(0xff80858a), c.x + r, c.y + r, true));
		g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
		g.setColour(juce::Colour(0xff4f5459));
		g.drawLine(c.x - r * 0.6f, c.y, c.x + r * 0.6f, c.y, juce::jmax(0.6f, r * 0.18f));
		g.drawLine(c.x, c.y - r * 0.6f, c.x, c.y + r * 0.6f, juce::jmax(0.6f, r * 0.18f));
	}
	// the small parts: the decoupling and filter discs on their outlines, the resistors traced
	for (const auto &c : *b["caps"].getArray()) {
		const auto cc = m.P(num(c[0]), num(c[1]));
		silkBox(g, m, cc, m.L(6.6f), m.L(3.4f), 0, m.L(1.6f));
		pad(g, m.P(num(c[0]) - 2.54f, num(c[1])), m.L(0.8f));
		pad(g, m.P(num(c[0]) + 2.54f, num(c[1])), m.L(0.8f));
		discAt(g, juce::Rectangle<float>(m.L(4.6f), m.L(2.6f)).withCentre(cc), juce::Colour(0xffd59a5c));
	}
	for (const auto &r : *b["resistors"].getArray())
		resistorAt(g, m, m.P(num(r[0]), num(r[1])), m.P(num(r[2]), num(r[3])), 6.3f);
	for (const auto &r : *b["bigResistors"].getArray()) {
		const auto rr = m.R(rectOf(r));
		g.setColour(kLeg);
		g.drawLine(rr.getX() - m.L(2), rr.getCentreY(), rr.getRight() + m.L(2), rr.getCentreY(), juce::jmax(0.6f, m.L(0.6f)));
		pad(g, {rr.getX() - m.L(2), rr.getCentreY()}, m.L(0.9f));
		pad(g, {rr.getRight() + m.L(2), rr.getCentreY()}, m.L(0.9f));
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff2eee2), rr.getX(), rr.getY(), juce::Colour(0xffc9c1ac), rr.getX(), rr.getBottom(), false));
		g.fillRoundedRectangle(rr, rr.getHeight() / 2);
		g.setColour(juce::Colour(0xff9c8f73));
		g.drawRoundedRectangle(rr, rr.getHeight() / 2, 0.6f);
	}
	for (const auto &r : *b["diodes"].getArray()) {
		const auto rr = m.R(rectOf(r));
		g.setColour(kLeg);
		g.drawLine(rr.getCentreX(), rr.getY() - m.L(2), rr.getCentreX(), rr.getBottom() + m.L(2), juce::jmax(0.6f, m.L(0.5f)));
		pad(g, {rr.getCentreX(), rr.getY() - m.L(2)}, m.L(0.8f));
		pad(g, {rr.getCentreX(), rr.getBottom() + m.L(2)}, m.L(0.8f));
		g.setColour(juce::Colour(0xff1b1b1d));
		g.fillRoundedRectangle(rr, rr.getWidth() / 2);
		g.setColour(juce::Colour(0xffc9ccd0));
		g.fillRect(rr.withHeight(rr.getHeight() * 0.12f).translated(0, rr.getHeight() * 0.12f));
	}
	for (const auto &t : *b["transistors"].getArray()) { // TO-92s: the flat face toward the front
		const auto c = m.P(num(t[0]), num(t[1]));
		const float r = m.L(2.4f);
		for (float dx : {-1.27f, 0.0f, 1.27f})
			pad(g, {c.x + m.L(dx), c.y + m.L(0.6f)}, m.L(0.6f));
		juce::Path p;
		p.addPieSegment(c.x - r, c.y - r, 2 * r, 2 * r, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, 0);
		p.closeSubPath();
		g.setColour(juce::Colour(0xff17181b));
		g.fillPath(p);
		g.setColour(juce::Colour(0x22ffffff));
		g.strokePath(p, juce::PathStrokeType(0.6f));
	}
	for (const auto &t : *b["greyDiscs"].getArray())
		discAt(g, juce::Rectangle<float>(m.L(4.4f), m.L(4.4f)).withCentre(m.P(num(t[0]), num(t[1]))), juce::Colour(0xffb8bdc2));
	// the big parts
	for (const auto &c : *b["capsBig"].getArray()) { // electrolytics, seen from above (the big one blue)
		const auto cc = m.P(num(c[0]), num(c[1]));
		const bool blue = num(c[2]) > 9.5f;
		const float r = m.L(num(c[2]));
		g.setColour(kSilkW.withAlpha(0.75f));
		g.drawEllipse(cc.x - r - m.L(0.8f), cc.y - r - m.L(0.8f), 2 * r + m.L(1.6f), 2 * r + m.L(1.6f), silkLine(m));
		g.setColour(juce::Colours::black.withAlpha(0.35f));
		g.fillEllipse(cc.x - r + m.L(0.5f), cc.y - r + m.L(0.8f), 2 * r, 2 * r);
		g.setColour(juce::Colour(0xff1c1d22));
		g.fillEllipse(cc.x - r, cc.y - r, 2 * r, 2 * r);
		if (blue) {
			g.setGradientFill(juce::ColourGradient(juce::Colour(0xff6f8fd8), cc.x - r * 0.4f, cc.y - r * 0.4f, juce::Colour(0xff2d3f86), cc.x + r, cc.y + r, true));
			g.fillEllipse(cc.x - r, cc.y - r, 2 * r, 2 * r);
		}
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xffdcdfe2), cc.x - r * 0.4f, cc.y - r * 0.4f, juce::Colour(0xff8c9196), cc.x + r, cc.y + r, true));
		g.fillEllipse(cc.x - r * 0.82f, cc.y - r * 0.82f, r * 1.64f, r * 1.64f);
		g.setColour(juce::Colour(0xff6c7176));
		g.drawLine(cc.x - r * 0.5f, cc.y, cc.x + r * 0.5f, cc.y, 0.8f);
		g.drawLine(cc.x, cc.y - r * 0.5f, cc.x, cc.y + r * 0.5f, 0.8f);
	}
	for (const auto &k : *panel["knobs"].getArray()) { // MIX and METRONOME VOLUME's pots, under their knobs
		const auto c = fromPanel(num(k["c"][0]), num(k["c"][1]));
		const auto cc = m.P(c.x, c.y);
		const float r = m.L(13.0f);
		for (float dx : {-5.0f, 0.0f, 5.0f}) // its lugs, toward the front
			pad(g, m.P(c.x + dx, c.y + 15.5f), m.L(1.1f));
		g.setColour(juce::Colours::black.withAlpha(0.35f));
		g.fillEllipse(cc.x - r + m.L(0.6f), cc.y - r + m.L(1.0f), 2 * r, 2 * r);
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff4f5f6), cc.x - r * 0.4f, cc.y - r * 0.5f, juce::Colour(0xff9aa0a6), cc.x + r, cc.y + r, true));
		g.fillEllipse(cc.x - r, cc.y - r, 2 * r, 2 * r);
		g.setColour(juce::Colour(0xff80868c));
		g.drawEllipse(cc.x - r * 0.7f, cc.y - r * 0.7f, r * 1.4f, r * 1.4f, 0.8f);
	}
	auto box = [&](const juce::var &r, juce::Colour c, float radius = 0.4f) {
		const auto rr = m.R(rectOf(r));
		g.setColour(juce::Colours::black.withAlpha(0.3f));
		g.fillRoundedRectangle(rr.translated(m.L(0.3f), m.L(0.5f)), m.L(radius));
		g.setGradientFill(juce::ColourGradient(c.brighter(0.15f), rr.getX(), rr.getY(), c.darker(0.2f), rr.getRight(), rr.getBottom(), false));
		g.fillRoundedRectangle(rr, m.L(radius));
		return rr;
	};
	{ // the lithium battery, lying in its holder: silver, its blue end
		const auto rr = box(b["battery"], juce::Colour(0xffc9ced3), 6.0f);
		g.setColour(juce::Colour(0xff2f5fb8));
		g.fillRoundedRectangle(rr.withWidth(rr.getWidth() * 0.16f), rr.getHeight() / 2);
	}
	for (const auto &r : *b["regulators"].getArray()) { // TO-220s: the black body and its metal tab
		const auto rr = box(r, juce::Colour(0xff1d1e21));
		g.setColour(juce::Colour(0xffb5b9bd));
		g.fillRect(rr.withHeight(rr.getHeight() * 0.35f));
	}
	g.setColour(kSilkW.withAlpha(0.75f));
	{
		const auto hp = m.R(rectOf(b["heatsinkPads"]));
		g.drawRect(hp.withHeight(hp.getHeight() * 0.48f), silkLine(m));
		g.drawRect(hp.withTrimmedTop(hp.getHeight() * 0.52f), silkLine(m));
	}
	{ // the power header: white, nine pins
		const auto rr = box(b["powerHeader"], juce::Colour(0xffe8e8e2));
		for (int i = 0; i < 9; ++i)
			pad(g, {rr.getX() + rr.getWidth() * (0.22f + 0.28f * float(i % 3)), rr.getY() + rr.getHeight() * (0.22f + 0.28f * float(i / 3))}, m.L(0.8f));
	}
	{ // POWER: the slide switch
		const auto rr = box(b["powerSwitch"], juce::Colour(0xffdedfdc));
		g.setColour(juce::Colour(0xff2a2b2e));
		g.fillRect(rr.reduced(rr.getWidth() * 0.3f, rr.getHeight() * 0.25f).withTrimmedBottom(rr.getHeight() * 0.18f));
	}
	box(b["crystal"], juce::Colour(0xffd4d8dc), 1.0f);
	box(b["whitePart"], juce::Colour(0xffeceae4), 0.4f);
	for (const auto &r : *b["blueTrimmers"].getArray()) { // RT1, RT2: multi-turn, a brass screw at one end
		const auto rr = box(r, juce::Colour(0xff2f6db5), 0.6f);
		const float sr = rr.getWidth() * 0.28f;
		g.setColour(juce::Colour(0xffd4b25a));
		g.fillEllipse(rr.getCentreX() - sr, rr.getY() + sr * 0.8f, 2 * sr, 2 * sr);
	}
	{ // RT5, the slider's pot: its long red body
		const auto rr = box(b["slider"], juce::Colour(0xffa63a2c), 0.8f);
		g.setColour(juce::Colour(0xff6e241b));
		g.fillRect(rr.reduced(rr.getWidth() * 0.42f, rr.getHeight() * 0.06f));
	}
	// the rear's jacks along the top edge (docs/panel.json "rear", its x onto the board)
	const float rearOff = num(b["rearOffset"]);
	for (const auto &j : *panel["rear"]["jacks"].getArray()) {
		const float x = num(j["c"][0]) + rearOff;
		const bool phone = j["kind"].toString() == "phone";
		const float w = phone ? 13.0f : 10.5f;
		for (float px : {-w * 0.28f, 0.0f, w * 0.28f})
			pad(g, m.P(x + px, 10.0f), m.L(0.8f));
		const auto body = m.R(x - w / 2, -17.0f, w, 25.0f);
		g.setColour(juce::Colours::black.withAlpha(0.35f));
		g.fillRect(body.translated(m.L(0.3f), m.L(0.6f)));
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2b2e), body.getX(), body.getY(), juce::Colour(0xff0e0f10), body.getX(), body.getBottom(), false));
		g.fillRect(body);
		g.setColour(juce::Colours::white.withAlpha(0.06f));
		g.drawRect(body, 1.0f);
	}
	// the chips, by the schematic's codes
	for (const auto &c : *b["chips"].getArray())
		chip(g, m, rectOf(c["r"]), int(c["pins"]), int(c.getProperty("socket", 0)), c["loc"].toString(), c["type"].toString());

	// the tom filters' corner, from its close-up
	for (const auto &gr : kResistors) {
		const float y1 = gr.y0 + gr.pitch * float(gr.n - 1);
		g.setColour(kSilkW.withAlpha(0.75f));
		g.drawRect(juce::Rectangle<float>(m.C(gr.x - gr.half - 1.4f, gr.y0 - 1.9f), m.C(gr.x + gr.half + 1.4f, y1 + 1.9f)), juce::jmax(0.6f, m.CL(0.3f)));
		for (int i = 0; i < gr.n; ++i) {
			const float y = gr.y0 + gr.pitch * float(i);
			resistorAt(g, m, m.C(gr.x - gr.half, y), m.C(gr.x + gr.half, y), 6.3f * m.ck, false);
		}
	}
	g.setColour(kSilkW.withAlpha(0.75f));
	g.drawRect(juce::Rectangle<float>(m.C(-11.6f, 12.0f), m.C(-1.8f, 15.4f)), juce::jmax(0.6f, m.CL(0.3f)));
	g.drawRect(juce::Rectangle<float>(m.C(-0.6f, 9.0f), m.C(8.7f, 12.2f)), juce::jmax(0.6f, m.CL(0.3f)));
	for (const auto &q : {juce::Point<float>(-10.0f, 13.7f), juce::Point<float>(-3.4f, 13.7f), juce::Point<float>(1.0f, 10.6f), juce::Point<float>(7.1f, 10.6f)})
		pad(g, m.C(q.x, q.y), m.CL(0.85f));
	auto cdisc = [&](float x, float y, float w, float h, juce::Colour c, const char *code = nullptr) {
		discAt(g, juce::Rectangle<float>(m.C(x - w / 2, y - h / 2), m.C(x + w / 2, y + h / 2)), c, code, m.CL(1.5f));
	};
	cdisc(-7.4f, -13.9f, 4.2f, 3.6f, juce::Colour(0xffa0402a));
	const juce::Colour tan(0xffd9b47e);
	for (const auto &q : {juce::Point<float>(-6.8f, -8.2f), juce::Point<float>(-7.2f, -4.8f), juce::Point<float>(-7.4f, -1.2f), juce::Point<float>(-7.6f, 2.6f)})
		cdisc(q.x, q.y, 7.6f, 5.4f, tan.withMultipliedBrightness(0.92f));
	cdisc(-6.7f, 6.7f, 8.0f, 5.8f, tan, "104");
	for (const auto &q : {juce::Point<float>(3.6f, -1.2f), juce::Point<float>(3.3f, 2.0f)})
		cdisc(q.x, q.y, 7.0f, 5.0f, tan.withMultipliedBrightness(0.92f));
	cdisc(2.3f, -4.8f, 6.6f, 5.0f, tan, "103");
	cdisc(3.7f, 5.2f, 7.2f, 4.8f, tan, "103");
	pad(g, m.C(-31.4f, 21.7f), m.CL(0.85f));
	pad(g, m.C(-25.3f, 21.7f), m.CL(0.85f));
	{
		juce::Path w;
		w.startNewSubPath(m.C(-31.4f, 21.7f));
		w.cubicTo(m.C(-31.4f, 19.6f), m.C(-25.3f, 19.6f), m.C(-25.3f, 21.7f));
		g.setColour(juce::Colour(0xffd4d8dc));
		g.strokePath(w, juce::PathStrokeType(juce::jmax(0.8f, m.CL(0.6f))));
	}
	for (const auto &l : kLabels)
		silk(g, l.text, m.C(l.x, l.y), m.CL(1.5f));
	for (const auto &l : kTestPrint)
		silk(g, l.text, m.C(l.x, l.y), m.CL(1.5f), juce::Justification::centredLeft);
	for (int t = 0; t < 2; ++t)
		for (const auto &q : kTestPads[t])
			pad(g, m.C(q.x, q.y), m.CL(0.8f));
}
} // namespace

std::vector<HardwareView::ServiceItem> HardwareView::serviceItems() const
{
	auto &ps = m_proc.params();
	std::vector<ServiceItem> v;
	// on the board: the trimmers (turned by a vertical drag) and the test points
	v.push_back({"brt4", "RT4 LO TOM IF TRIM", trimmerRect(0), ps.getParameter(DrumulatorProcessor::kRt4Id), -1, 0, true});
	v.push_back({"brt3", "RT3 MID TOM IF TRIM", trimmerRect(1), ps.getParameter(DrumulatorProcessor::kRt3Id), -1, 0, true});
	v.push_back({"bltosc", "LT OSC", testRect(0).expanded(3), nullptr, 0, 0});
	v.push_back({"bmtosc", "MT OSC", testRect(1).expanded(3), nullptr, 1, 0});
	v.push_back({"rt4", "RT4 LO TOM IF TRIM", trimTrack(0).expanded(10, 12), ps.getParameter(DrumulatorProcessor::kRt4Id), -1, 0});
	v.push_back({"rt3", "RT3 MID TOM IF TRIM", trimTrack(1).expanded(10, 12), ps.getParameter(DrumulatorProcessor::kRt3Id), -1, 0});
	v.push_back({"ltosc", "LT OSC", setUpPill(0), nullptr, 0, 0});
	v.push_back({"mtosc", "MT OSC", setUpPill(1), nullptr, 1, 0});
	v.push_back({"probe", "", {kScopeCase.getX() + 8, kScopeCase.getY() + 4, kScopeCase.getWidth() - 100, 20}, nullptr, -1, 1});
	v.push_back({"time", "", {kScopeCase.getRight() - 88, kScopeCase.getY() + 4, 80, 20}, nullptr, -1, 2});
	v.push_back({"volts", "", {kScopeScreen.getRight() - 70, kScopeScreen.getY() + 2, 66, 16}, nullptr, -1, 3});
	return v;
}

int HardwareView::serviceAt(juce::Point<float> p) const
{
	const auto items = serviceItems();
	for (int i = 0; i < int(items.size()); ++i)
		if (items[size_t(i)].r.contains(p))
			return i;
	return -1;
}

void HardwareView::serviceClickForTests(const juce::String &id)
{
	for (const auto &it : serviceItems())
		if (it.id == id)
			serviceAction(it);
	repaint();
}

void HardwareView::serviceAction(const ServiceItem &it)
{
	if (it.jumper >= 0) {
		// SET UP: the test point jumpered (the filter rings), the probe on that tom's jack
		const bool on = !m_proc.oscJumper(it.jumper);
		m_proc.setOscJumper(it.jumper, on);
		if (on) {
			m_proc.setProbe(it.jumper == 0 ? kJackLoTom : kJackMidHiTom);
			m_scopeTime = 2;
		}
	} else if (it.action == 1) {
		int i = 0;
		while (i < int(std::size(kProbes)) && kProbes[i] != m_proc.probe())
			++i;
		m_proc.setProbe(kProbes[(i + 1) % int(std::size(kProbes))]);
	} else if (it.action == 2) {
		m_scopeTime = (m_scopeTime + 1) % int(std::size(kTimes));
	} else if (it.action == 3) {
		m_scopeVolts = (m_scopeVolts + 1) % int(std::size(kVolts));
	}
}

// On the timer while SERVICE shows: the probe's newest samples, triggered on a rising crossing,
// into a column per screen pixel, and what the readouts show.
void HardwareView::updateScope()
{
	const int probe = m_proc.probe();
	const double rate = m_proc.sampleRate();
	m_scope.have = probe >= 0 && rate > 0;
	if (!m_scope.have)
		return;
	const int span = juce::jlimit(16, DrumulatorProcessor::kProbeRing / 2, int(10.0 * kTimes[m_scopeTime] * 1e-3 * rate));
	const int n = juce::jmin(DrumulatorProcessor::kProbeRing, juce::jmax(8192, 2 * span));
	m_scopeBuf.resize(size_t(n));
	m_proc.readProbe(m_scopeBuf.data(), n);
	const float *x = m_scopeBuf.data();
	// the readouts from the newest 8192: peak to peak, and the frequency from the rising crossings
	// of its mean (each placed between its two samples)
	const int m = juce::jmin(n, 8192);
	const float *y = x + (n - m);
	float lo = y[0], hi = y[0];
	double mean = 0;
	for (int i = 0; i < m; ++i) {
		lo = juce::jmin(lo, y[i]);
		hi = juce::jmax(hi, y[i]);
		mean += y[i];
	}
	mean /= m;
	m_scope.pp = hi - lo;
	double first = -1, last = -1;
	int crossings = 0;
	const float hyst = 0.1f * m_scope.pp;
	bool below = true;
	for (int i = 1; i < m; ++i) {
		const float a = y[i - 1] - float(mean), b = y[i] - float(mean);
		if (below && a < 0 && b >= 0) {
			const double t = double(i - 1) + double(-a / (b - a));
			if (first < 0)
				first = t;
			last = t;
			++crossings;
			below = false;
		} else if (!below && b < -hyst) {
			below = true;
		}
	}
	m_scope.hz = m_scope.pp > 0.02f && crossings > 2 ? float(double(crossings - 1) / ((last - first) / rate)) : 0.0f;
	// the trace: the last rising crossing with a full screen after it, else the newest screenful
	int at = n - span;
	for (int i = n - span - 1; i > n - 2 * span && i > 0; --i)
		if (x[i - 1] < float(mean) && x[i] >= float(mean)) {
			at = i;
			break;
		}
	const int cols = juce::roundToInt(kScopeScreen.getWidth());
	m_scope.lo.assign(size_t(cols), 0.0f);
	m_scope.hi.assign(size_t(cols), 0.0f);
	// each column the trace's range across it, on the straight line between samples where a
	// screen's span holds fewer samples than columns
	auto value = [&](double t) {
		const int i = juce::jlimit(0, n - 2, int(t));
		return x[i] + (x[i + 1] - x[i]) * juce::jlimit(0.0f, 1.0f, float(t - double(i)));
	};
	for (int c = 0; c < cols; ++c) {
		const double t0 = double(at) + double(c) * span / cols, t1 = double(at) + double(c + 1) * span / cols;
		float l = juce::jmin(value(t0), value(t1)), h = juce::jmax(value(t0), value(t1));
		for (int i = int(std::ceil(t0)); double(i) < t1 && i < n; ++i) {
			l = juce::jmin(l, x[i]);
			h = juce::jmax(h, x[i]);
		}
		m_scope.lo[size_t(c)] = l - float(mean);
		m_scope.hi[size_t(c)] = h - float(mean);
	}
}

void HardwareView::paintService(juce::Graphics &g)
{
	g.fillAll(juce::Colour(0xff17181b));
	paintServiceBoard(g, juce::Rectangle<float>(0, 0, kCanvasW, float(kPanelHeight)));
	g.setColour(juce::Colour(0xff15171a));
	g.fillRect(juce::Rectangle<float>(kCanvasW, 0, kDrawerW, float(kPanelHeight)));
	const auto items = serviceItems();
	auto hot = [&](const char *id) {
		const int i = m_dragService >= 0 ? m_dragService : m_hoverService;
		return i >= 0 && items[size_t(i)].id == id;
	};
	auto card = [&](juce::Rectangle<float> c) {
		g.setColour(juce::Colour(0xff1d2026));
		g.fillRoundedRectangle(c, 7);
		g.setColour(juce::Colour(0xff2a2f37));
		g.drawRoundedRectangle(c.reduced(0.5f), 7, 1);
	};
	auto caption = [&](juce::Rectangle<float> c, juce::Colour dot, const juce::String &text, const juce::String &right, bool hotLeft = false, bool hotRight = false) {
		const float y = c.getY() + 8;
		g.setColour(dot);
		g.fillEllipse(c.getX() + 12, y + 2, 7, 7);
		g.setFont(fonts::mono(10.5f, 2));
		g.setColour(hotLeft ? kOrange : kCardText);
		g.drawText(text, juce::Rectangle<float>(c.getX() + 25, y - 2, c.getWidth() - 37, 14), juce::Justification::centredLeft);
		g.setFont(fonts::mono(10.0f));
		g.setColour(hotRight ? kOrange : kDim);
		g.drawText(right, juce::Rectangle<float>(c.getX() + 25, y - 2, c.getWidth() - 37, 14), juce::Justification::centredRight);
	};

	// the scope, on what its probe is on
	const int probe = m_proc.probe();
	card(kScopeCase);
	caption(kScopeCase, probe >= 0 ? kProbe : juce::Colour(0xff4a505a), probe >= 0 ? "SCOPE  on " + probeName(probe) : juce::String("SCOPE  probe off"),
	        timeText(kTimes[m_scopeTime]) + "/div", hot("probe"), hot("time"));
	{
		const auto sc = kScopeScreen;
		g.setColour(juce::Colour(0xff07120c));
		g.fillRoundedRectangle(sc, 4);
		g.setColour(juce::Colour(0xff0f2a1a));
		g.drawRoundedRectangle(sc, 4, 1);
		for (int i = 1; i < 10; ++i) {
			g.setColour(juce::Colour(0xff16382a));
			g.drawVerticalLine(juce::roundToInt(sc.getX() + sc.getWidth() * float(i) / 10), sc.getY(), sc.getBottom());
		}
		for (int i = 1; i < 8; ++i) {
			g.setColour(juce::Colour(i == 4 ? 0xff1d4433 : 0xff16382a));
			g.drawHorizontalLine(juce::roundToInt(sc.getY() + sc.getHeight() * float(i) / 8), sc.getX(), sc.getRight());
		}
		if (m_scope.have && !m_scope.lo.empty()) {
			juce::Graphics::ScopedSaveState s(g);
			g.reduceClipRegion(sc.toNearestInt());
			const float perV = sc.getHeight() / 8 / kVolts[m_scopeVolts];
			juce::Path trace;
			const int n = int(m_scope.lo.size());
			for (int x = 0; x < n; ++x) {
				const float y0 = sc.getCentreY() - m_scope.hi[size_t(x)] * perV, y1 = sc.getCentreY() - m_scope.lo[size_t(x)] * perV;
				trace.addRectangle(sc.getX() + float(x) * sc.getWidth() / float(n), y0 - 0.5f, sc.getWidth() / float(n) + 0.3f, juce::jmax(1.0f, y1 - y0 + 1.0f));
			}
			g.setColour(juce::Colour(0xff7dffa8).withAlpha(0.22f));
			g.fillPath(trace, juce::AffineTransform::translation(0, 0.8f));
			g.setColour(juce::Colour(0xffb9ffd0));
			g.fillPath(trace);
		}
		g.setFont(fonts::mono(10.0f));
		g.setColour(hot("volts") ? kOrange : juce::Colour(0xff4f9a6a));
		g.drawText(voltText(kVolts[m_scopeVolts]) + "/div", items[10].r, juce::Justification::centredRight);
	}
	g.setFont(fonts::mono(10.0f));
	g.setColour(juce::Colour(0xffaab2bd));
	g.drawFittedText(probe >= 0 ? "Click the probe, the time base or the volts in the caption to change them."
	                            : "Click the probe in the caption to clip it on LO TOM, H/M TOMS or MIX OUT.",
	                 juce::Rectangle<float>(kScopeScreen.getX(), kScopeScreen.getBottom() + 6, kScopeScreen.getWidth(), 36).toNearestInt(), juce::Justification::centredLeft, 2, 0.95f);

	// the readouts: the probe's frequency (what the procedure trims to) and its peak to peak
	auto readout = [&](juce::Rectangle<float> c, const juce::String &digits, const juce::String &unit) {
		const juce::Rectangle<float> win(c.getX() + 10, c.getY() + 22, c.getWidth() - 20, 27);
		g.setColour(juce::Colour(0xff160707));
		g.fillRoundedRectangle(win, 3);
		g.setColour(juce::Colour(0xffff3b2f));
		g.setFont(fonts::mono(18.0f, 2));
		g.drawText(digits, win.withTrimmedRight(unit.length() > 2 ? 40 : 28), juce::Justification::centredRight);
		g.setFont(fonts::mono(11.0f, 1));
		g.drawText(unit, win.withTrimmedRight(6), juce::Justification::centredRight);
	};
	card(kHzCase);
	caption(kHzCase, kProbe, "FREQUENCY", "CH1");
	readout(kHzCase, m_scope.have && m_scope.hz > 0 ? juce::String(m_scope.hz, 1) : juce::String("----"), "Hz");
	card(kVppCase);
	caption(kVppCase, kProbe, "PEAK-PEAK", "CH1");
	readout(kVppCase, m_scope.have ? juce::String(m_scope.pp, 2) : juce::String("----"), "Vp-p");

	// the trimmers: each tom filter's IF trim, its SET UP (the test point jumpered)
	card(kTrimCase);
	g.setFont(fonts::mono(10.5f, 2));
	g.setColour(kCardText);
	g.drawText("TRIMMERS", juce::Rectangle<float>(kTrimCase.getX() + 14, kTrimCase.getY() + 6, 120, 18), juce::Justification::centredLeft);
	g.setFont(fonts::mono(10.0f));
	g.setColour(kDim);
	g.drawText("SM p.18   the tick is the procedure's setting", juce::Rectangle<float>(kTrimCase.getX() + 14, kTrimCase.getY() + 6, kTrimCase.getWidth() - 28, 18),
	           juce::Justification::centredRight);
	for (int t = 0; t < 2; ++t) {
		const auto &it = items[size_t(t + 4)];
		const auto row = trimRow(t);
		const bool rowHot = hot(t == 0 ? "rt4" : "rt3") || hot(t == 0 ? "brt4" : "brt3"), pillHot = hot(t == 0 ? "ltosc" : "mtosc") || hot(t == 0 ? "bltosc" : "bmtosc");
		const bool jumpered = m_proc.oscJumper(t);
		g.setColour(rowHot ? juce::Colour(0xff2b2620) : juce::Colour(0xff21252b));
		g.fillRoundedRectangle(row, 5);
		if (rowHot) {
			g.setColour(kOrange.withAlpha(0.7f));
			g.drawRoundedRectangle(row.reduced(0.5f), 5, 1);
			g.setColour(kOrange);
			g.fillRoundedRectangle(row.withWidth(3).reduced(0, 6), 1.5f);
		}
		const float v = it.param->getValue(), factory = float(DrumulatorProcessor::factoryTrim());
		const bool atFactory = std::abs(v - factory) < 1e-4f;
		const float y1 = row.getY() + 6;
		g.setColour(atFactory ? juce::Colour(0xff46c37b) : kOrange);
		g.fillEllipse(row.getX() + 11, y1 + 5, 7, 7);
		g.setFont(fonts::mono(11.5f, 2));
		g.setColour(juce::Colour(0xffeef1f5));
		g.drawText(t == 0 ? "RT4" : "RT3", juce::Rectangle<float>(row.getX() + 24, y1, 40, 17), juce::Justification::centredLeft);
		g.setFont(fonts::mono(10.5f));
		g.setColour(juce::Colour(0xff8f98a5));
		g.drawText(t == 0 ? "low tom IF" : "mid/hi tom IF", juce::Rectangle<float>(row.getX() + 56, y1, 120, 17), juce::Justification::centredLeft);
		// SET UP: lit while the test point is jumpered
		const auto pill = setUpPill(t);
		g.setColour(jumpered ? juce::Colour(0xff2a1e12) : pillHot ? juce::Colour(0xff2c323b) : juce::Colour(0xff23272e));
		g.fillRoundedRectangle(pill, 5);
		g.setColour(jumpered ? kOrange : juce::Colour(0xff3a414c));
		g.drawRoundedRectangle(pill.reduced(0.5f), 5, 1);
		g.setFont(fonts::mono(9.5f, 1));
		g.setColour(jumpered ? kOrange : kCardText);
		g.drawText("SET UP", pill, juce::Justification::centred);
		g.setFont(fonts::mono(10.0f));
		g.setColour(jumpered ? kOrange : kDim);
		g.drawText(juce::String(t == 0 ? "LT OSC" : "MT OSC") + (jumpered ? " jumpered" : " open"), juce::Rectangle<float>(row.getX() + 24, y1 + 17, 160, 14),
		           juce::Justification::centredLeft);
		g.setFont(fonts::mono(11.0f, 1));
		g.setColour(atFactory ? juce::Colour(0xffe9ecf1) : juce::Colour(0xffffb866));
		g.drawText(it.param->getCurrentValueAsText(), juce::Rectangle<float>(row.getRight() - 96, y1 + 17, 88, 14), juce::Justification::centredRight);
		const auto track = trimTrack(t);
		g.setColour(juce::Colour(0xff3a414c));
		g.fillRoundedRectangle(track, 2);
		g.setColour(kCardText);
		const float fx = track.getX() + factory * track.getWidth();
		g.drawLine(fx, track.getY() - 5, fx, track.getBottom() + 5, 1.2f);
		drawTrimmerKnob(g, {track.getX() + v * track.getWidth(), track.getCentreY()}, 7.0f, v, rowHot);
	}

	// the procedure
	card(kHowCase);
	g.setFont(fonts::mono(10.5f, 2));
	g.setColour(kCardText);
	g.drawText("PROCEDURE", juce::Rectangle<float>(kHowCase.getX() + 14, kHowCase.getY() + 6, 120, 18), juce::Justification::centredLeft);
	g.setFont(fonts::mono(10.5f));
	g.setColour(juce::Colour(0xffaab2bd));
	g.drawFittedText("SET UP clips the filter's test point across, as the manual's alligator clip does, so the filter rings on its "
	                 "tom's jack and the mix, and the probe goes there. Turn the trimmer until the frequency reads 1200 Hz, then press "
	                 "SET UP again to take the clip off. A double-click puts a trimmer back where the procedure leaves it.",
	                 kHowCase.reduced(14, 0).withTrimmedTop(28).withTrimmedBottom(8).toNearestInt(), juce::Justification::topLeft, 6, 0.95f);

	// the part the mouse is on: its place on the board's grid, its type, what it does (the schematic's)
	card(kPartCase);
	g.setFont(fonts::mono(10.5f, 2));
	g.setColour(kCardText);
	g.drawText("PART", juce::Rectangle<float>(kPartCase.getX() + 14, kPartCase.getY() + 6, 120, 18), juce::Justification::centredLeft);
	g.setFont(fonts::mono(10.0f));
	g.setColour(kDim);
	g.drawText("the schematic's", juce::Rectangle<float>(kPartCase.getX() + 14, kPartCase.getY() + 6, kPartCase.getWidth() - 28, 18), juce::Justification::centredRight);
	auto inner = kPartCase.reduced(14, 0).withTrimmedTop(32).withHeight(124);
	if (m_hoverChip >= 0) {
		const auto &c = boardJson()["chips"][m_hoverChip];
		g.setFont(fonts::mono(24.0f, 2));
		g.setColour(juce::Colour(0xffeef1f5));
		g.drawText(c["loc"].toString(), inner.removeFromTop(30), juce::Justification::centredLeft);
		g.setFont(fonts::mono(13.0f, 1));
		g.setColour(kOrange);
		g.drawText(c["type"].toString() + "   " + juce::String(int(c["pins"])) + " pins", inner.removeFromTop(22), juce::Justification::centredLeft);
		inner.removeFromTop(4);
		g.setFont(fonts::mono(11.0f));
		g.setColour(juce::Colour(0xffaab2bd));
		g.drawFittedText(c["what"].toString(), inner.toNearestInt(), juce::Justification::topLeft, 5, 1.0f);
	} else {
		g.setFont(fonts::mono(10.5f));
		g.setColour(juce::Colour(0xffaab2bd));
		g.drawFittedText("Point at a chip, on the board or in the list, to see its place on the board's grid, its type and what it "
		                 "does. You're looking at the board from inside the opened case, with the rear jacks at the top.",
		                 inner.toNearestInt(), juce::Justification::topLeft, 8, 0.95f);
	}
	g.setColour(juce::Colour(0xff2a2f37));
	g.drawHorizontalLine(juce::roundToInt(kPartCase.getY() + 164), kPartCase.getX() + 14, kPartCase.getRight() - 14);
	const auto &chips = *boardJson()["chips"].getArray();
	const auto &order = chipOrder();
	for (int k = 0; k < int(order.size()); ++k) {
		const auto &c = chips.getReference(order[size_t(k)]);
		const auto row = partListRow(k);
		const bool on = order[size_t(k)] == m_hoverChip;
		g.setFont(fonts::mono(10.0f, on ? 2 : 1));
		g.setColour(on ? kOrange : juce::Colour(0xffdfe3e9));
		g.drawText(c["loc"].toString(), row.withWidth(30), juce::Justification::centredLeft);
		g.setFont(fonts::mono(10.0f));
		g.setColour(on ? kOrange : kDim);
		g.drawText(c["type"].toString(), row.withTrimmedLeft(30), juce::Justification::centredLeft);
	}
}

int HardwareView::boardChipAt(juce::Point<float> p) const
{
	const auto &chips = *boardJson()["chips"].getArray();
	const auto m = overview();
	for (int i = 0; i < chips.size(); ++i)
		if (m.R(rectOf(chips.getReference(i)["r"])).expanded(1.5f).contains(p))
			return i;
	const auto &order = chipOrder();
	for (int k = 0; k < int(order.size()); ++k)
		if (partListRow(k).contains(p))
			return order[size_t(k)];
	return -1;
}

void HardwareView::paintServiceBoard(juce::Graphics &g, juce::Rectangle<float> area)
{
	juce::ignoreUnused(area);
	const float scale = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
	const int w = juce::roundToInt(kCanvasW * scale), h = juce::roundToInt(float(kPanelHeight) * scale);
	const auto m = overview();
	if (m_boardImage.getWidth() != w || m_boardImage.getHeight() != h) {
		// what doesn't move, drawn once at the screen's pixel scale
		m_boardImage = juce::Image(juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
		juce::Graphics bg(m_boardImage);
		bg.addTransform(juce::AffineTransform::scale(scale));
		drawBoardStatic(bg, m, m_panel);
	}
	g.drawImageTransformed(m_boardImage, juce::AffineTransform::scale(1.0f / scale));

	// what moves: the trimmers, the jumpers on the test points, what the mouse is on
	const auto items = serviceItems();
	auto hotId = [&](const char *id) {
		const int i = m_dragService >= 0 ? m_dragService : m_hoverService;
		return i >= 0 && items[size_t(i)].id == id;
	};
	if (m_hoverChip >= 0) {
		const auto r = m.R(rectOf(boardJson()["chips"][m_hoverChip]["r"])).expanded(2.5f);
		g.setColour(kOrange);
		g.drawRoundedRectangle(r, 2.5f, 1.5f);
	}
	for (int t = 0; t < 2; ++t) {
		auto *p = m_proc.params().getParameter(t == 0 ? DrumulatorProcessor::kRt4Id : DrumulatorProcessor::kRt3Id);
		trimmerAt(g, m.C(kTrimC[t].x, kTrimC[t].y), m.CL(4.1f), p->getValue(), t == 0, hotId(t == 0 ? "brt4" : "brt3") || hotId(t == 0 ? "rt4" : "rt3"));
	}
	for (int t = 0; t < 2; ++t) {
		const bool on = m_proc.oscJumper(t);
		if (on) { // the clip lead across the test point
			const auto a = m.C(kTestPads[t][0].x, kTestPads[t][0].y), b = m.C(kTestPads[t][1].x, kTestPads[t][1].y);
			juce::Path wire;
			wire.startNewSubPath(a);
			wire.cubicTo(a.translated(0, -m.CL(2.6f)), b.translated(0, -m.CL(2.6f)), b);
			g.setColour(juce::Colours::black.withAlpha(0.35f));
			g.strokePath(wire, juce::PathStrokeType(juce::jmax(1.2f, m.CL(0.9f))), juce::AffineTransform::translation(0.6f, 1.0f));
			g.setColour(juce::Colour(0xffd23a2e));
			g.strokePath(wire, juce::PathStrokeType(juce::jmax(1.2f, m.CL(0.9f)), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		}
		if (on || hotId(t == 0 ? "bltosc" : "bmtosc") || hotId(t == 0 ? "ltosc" : "mtosc")) {
			g.setColour(on ? kOrange : kOrange.withAlpha(0.7f));
			g.drawRoundedRectangle(testRect(t).expanded(2), 3, 1.3f);
		}
	}
}

} // namespace drumulator
