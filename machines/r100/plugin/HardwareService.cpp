// SERVICE: the R-100CPU board, its parts where the service manual's layout has them (docs/board.json)
// and drawn as a photo of one shows them, to change the sound ROM: U24, the stock kit's MN234001KAA
// or Kawai's electronic (KAB) and jazz/fusion (KAC) ones, which lie under the board. The wheel or a
// pinch zooms, a drag moves the board. The copper is generated: Kawai's own tracks stay out of Lemus.
#include "HardwareView.h"
#include "PanelDraw.h"

#include <array>
#include <cmath>
#include <map>
#include <tuple>

namespace r100 {

using namespace draw;

namespace {

constexpr float kPi = juce::MathConstants<float>::pi;
constexpr float kStripH = 112, kMaxZoom = 7;
const juce::Colour kMask(0xff125a41), kCopper(0xff23744f), kPlane(0xff3b8158), kSilk(0xffdfe8e0), kLead(0xffc6cacf), kLeadEdge(0xff7f858b);

enum class Kind { R, C, CElec, D, Q, Ic, Qfp, Ra, Cn, Vr, X, B, Jp };
struct Part {
	juce::String ref, value;
	Kind kind = Kind::R;
	std::vector<juce::Point<float>> pads; // mm, pin 1 first
	juce::Rectangle<float> box;           // a shell or a case, where the layout draws one
	juce::Point<float> c;
	float d = 0;
	juce::Point<float> refAt; // its designator's middle, and whether that stands up the board
	bool refUp = false;
};
struct Board {
	juce::String name;
	juce::Rectangle<float> box;
	std::vector<Part> parts;
	juce::Path plane, lands, bores, tracks[3];
	std::vector<juce::Point<float>> holes;
};
constexpr float kTrackWidths[3] = {0.35f, 0.45f, 0.8f}; // mm

Kind kindOf(const juce::String &k)
{
	static const std::map<juce::String, Kind> kinds = {{"R", Kind::R}, {"C", Kind::C}, {"CE", Kind::CElec}, {"D", Kind::D}, {"Q", Kind::Q}, {"IC", Kind::Ic}, {"QFP", Kind::Qfp},
	                                                   {"RA", Kind::Ra}, {"CN", Kind::Cn}, {"VR", Kind::Vr}, {"X", Kind::X}, {"B", Kind::B}, {"JP", Kind::Jp}};
	const auto it = kinds.find(k);
	return it == kinds.end() ? Kind::R : it->second;
}

// Tracks from each land to its nearest neighbours of other parts (a spanning forest, shortest
// first), at 0, 45 and 90 degrees (as machines/tr909 and tr707 draw theirs).
void makeCopper(Board &bd, const juce::Array<juce::var> &loose)
{
	struct Land {
		juce::Point<float> at;
		int part;
	};
	std::vector<Land> lands;
	for (size_t i = 0; i < bd.parts.size(); ++i)
		if (bd.parts[i].kind != Kind::Qfp)
			for (const auto &q : bd.parts[i].pads)
				lands.push_back({q, int(i)});
	for (int k = 0; k < loose.size(); ++k)
		lands.push_back({pointOf(loose[k]), -1 - k});
	for (const auto &l : lands) {
		bd.lands.addEllipse(l.at.x - 0.75f, l.at.y - 0.75f, 1.5f, 1.5f);
		bd.bores.addEllipse(l.at.x - 0.36f, l.at.y - 0.36f, 0.72f, 0.72f);
	}
	const int m = int(lands.size());
	std::vector<std::tuple<float, int, int>> edges;
	for (int a = 0; a < m; ++a) {
		std::array<std::pair<float, int>, 4> best;
		best.fill({1e9f, -1});
		for (int b = 0; b < m; ++b)
			if (b != a && lands[size_t(b)].part != lands[size_t(a)].part)
				if (const float d = lands[size_t(a)].at.getDistanceFrom(lands[size_t(b)].at); d < best.back().first) {
					best.back() = {d, b};
					std::sort(best.begin(), best.end());
				}
		for (const auto &[d, b] : best)
			if (b >= 0 && d < 20)
				edges.emplace_back(d, std::min(a, b), std::max(a, b));
	}
	std::sort(edges.begin(), edges.end());
	std::vector<int> parent(static_cast<size_t>(m));
	for (int i = 0; i < m; ++i)
		parent[size_t(i)] = i;
	auto root = [&](int x) {
		while (parent[size_t(x)] != x)
			x = parent[size_t(x)] = parent[size_t(parent[size_t(x)])];
		return x;
	};
	uint32_t seed = 100u;
	auto next = [&] { return float((seed = seed * 1664525u + 1013904223u) >> 8) / float(1u << 24); };
	for (const auto &[d, ia, ib] : edges) {
		const int ra = root(ia), rb = root(ib);
		if (ra == rb)
			continue;
		parent[size_t(ra)] = rb;
		const auto a = lands[size_t(ia)].at, b = lands[size_t(ib)].at;
		const float dx = b.x - a.x, dy = b.y - a.y, diag = std::min(std::abs(dx), std::abs(dy));
		const juce::Point<float> step(dx >= 0 ? diag : -diag, dy >= 0 ? diag : -diag);
		juce::Path t;
		t.startNewSubPath(a);
		t.lineTo(next() < 0.5f ? a + step : b - step);
		t.lineTo(b);
		const float pick = next();
		bd.tracks[pick < 0.5f ? 0 : pick < 0.9f ? 1 : 2].addPath(t);
	}
}

// A DIP's body: between its rows, past its end pins.
juce::Rectangle<float> dipBody(const Part &p)
{
	const auto a = p.pads.front(), z = p.pads[p.pads.size() / 2 - 1];
	const float x1 = p.pads.back().x, in = x1 - a.x > 12 ? 0.9f : 0.65f;
	return juce::Rectangle<float>::leftTopRightBottom(a.x + in, a.y - 1.4f, x1 - in, z.y + 1.4f);
}

// What a part covers of the board, its pins included.
juce::Rectangle<float> extent(const Part &p)
{
	if (p.kind == Kind::Ic)
		return dipBody(p).expanded(1.7f, 0);
	if (p.kind == Kind::Qfp)
		return juce::Rectangle<float>(18.0f, 24.0f).withCentre(p.c);
	juce::Rectangle<float> r = p.box;
	for (const auto &q : p.pads) {
		const auto at = juce::Rectangle<float>(1.6f, 1.6f).withCentre(q);
		r = r.isEmpty() ? at : r.getUnion(at);
	}
	if (p.kind == Kind::CElec || p.kind == Kind::Vr)
		r = r.getUnion(juce::Rectangle<float>(p.d, p.d).withCentre(p.kind == Kind::Vr ? p.c : (p.pads[0] + p.pads[1]) * 0.5f));
	if (p.kind == Kind::C)
		r = r.getWidth() > r.getHeight() ? r.expanded(0.4f, 0.5f) : r.expanded(0.5f, 0.4f);
	if (p.kind == Kind::Q)
		r = r.expanded(1.4f);
	return r;
}

// The designators, each beside its part where nothing covers it: above or below one lying across
// the board, left or right of one standing up it.
void placeRefs(Board &bd)
{
	std::vector<juce::Rectangle<float>> taken;
	for (const auto &p : bd.parts)
		taken.push_back(extent(p));
	for (size_t i = 0; i < bd.parts.size(); ++i) {
		auto &p = bd.parts[i];
		const auto r = taken[i];
		const float w = 0.95f * float(p.ref.length()) + 0.3f, h = 1.5f;
		const bool up = r.getHeight() > r.getWidth() * 1.2f;
		const std::array<std::pair<juce::Point<float>, bool>, 4> places{{{{r.getCentreX(), r.getY() - 1.0f}, false},
		                                                                 {{r.getCentreX(), r.getBottom() + 1.0f}, false},
		                                                                 {{r.getX() - 1.0f, r.getCentreY()}, true},
		                                                                 {{r.getRight() + 1.0f, r.getCentreY()}, true}}};
		float least = 1e9f;
		juce::Rectangle<float> best;
		for (int k = 0; k < 4; ++k) {
			const auto &[at, stands] = places[size_t(up ? (k + 2) % 4 : k)];
			const auto box = juce::Rectangle<float>(stands ? h : w, stands ? w : h).withCentre(at);
			float covered = bd.box.contains(box) ? 0.0f : 10.0f;
			for (size_t o = 0; o < taken.size(); ++o)
				if (o != i) {
					const auto both = taken[o].getIntersection(box);
					covered += both.getWidth() * both.getHeight();
				}
			if (covered < least - 0.02f) {
				least = covered;
				best = box;
				p.refAt = at;
				p.refUp = stands;
			}
		}
		taken.push_back(best);
	}
}

const Board &board()
{
	static const Board b = [] {
		Board out;
		const auto json = juce::JSON::parse(juce::String::fromUTF8(R100Panel::board_json, R100Panel::board_jsonSize));
		out.name = json["name"].toString();
		out.box = {0, 0, num(json["size"][0]), num(json["size"][1])};
		for (const auto &h : listOf(json["holes"]))
			out.holes.push_back(pointOf(h));
		for (const auto &r : listOf(json["plane"]))
			out.plane.addRectangle(boxOf(r));
		out.plane.setUsingNonZeroWinding(true);
		for (const auto &v : listOf(json["parts"])) {
			Part p;
			p.ref = v["ref"].toString();
			p.value = v["value"].toString();
			p.kind = kindOf(v["kind"].toString());
			for (const auto &q : listOf(v["pads"]))
				p.pads.push_back(pointOf(q));
			if (v.hasProperty("box"))
				p.box = boxOf(v["box"]);
			p.d = num(v["d"]);
			if (v.hasProperty("c"))
				p.c = pointOf(v["c"]);
			else {
				for (const auto &q : p.pads)
					p.c += q;
				p.c /= float(juce::jmax<size_t>(1, p.pads.size()));
			}
			out.parts.push_back(p);
		}
		makeCopper(out, listOf(json["pads"]));
		placeRefs(out);
		return out;
	}();
	return b;
}

const Part &soundRom()
{
	static const Part &u24 = [&]() -> const Part & {
		for (const auto &p : board().parts)
			if (p.ref == "U24")
				return p;
		return board().parts.front();
	}();
	return u24;
}

// ------------------------------------------------------------------ the parts, in mm
void shadow(juce::Graphics &g, const juce::Path &p, float lift)
{
	g.setColour(juce::Colours::black.withAlpha(0.26f));
	g.fillPath(p, juce::AffineTransform::translation(0.2f * lift + 0.1f, 0.34f * lift + 0.1f));
	g.setColour(juce::Colours::black.withAlpha(0.14f));
	g.fillPath(p, juce::AffineTransform::translation(0.4f * lift + 0.15f, 0.7f * lift + 0.2f));
}

void lead(juce::Graphics &g, juce::Point<float> a, juce::Point<float> b, float w = 0.5f)
{
	g.setColour(kLeadEdge);
	g.drawLine(juce::Line<float>(a, b), w + 0.2f);
	g.setColour(kLead);
	g.drawLine(juce::Line<float>(a, b), w);
}

// A round body's shading across its width.
juce::ColourGradient across(juce::Colour c, juce::Point<float> a, juce::Point<float> b, float half)
{
	const auto d = (b - a) / juce::jmax(1e-3f, a.getDistanceFrom(b));
	const juce::Point<float> n(-d.y, d.x);
	const auto m = (a + b) * 0.5f;
	const float s = n.x + n.y >= 0 ? 1.0f : -1.0f;
	juce::ColourGradient gr(c.brighter(0.35f), m - n * half * s, c.darker(0.5f), m + n * half * s, false);
	gr.addColour(0.4, c.brighter(0.08f));
	return gr;
}

void text(juce::Graphics &g, const juce::String &t, juce::Point<float> c, float height, juce::Colour colour, float turn, Weight w = Weight::Medium)
{
	const juce::Graphics::ScopedSaveState keep(g);
	g.addTransform(juce::AffineTransform::rotation(turn).translated(c));
	print(g, t, 0, height / 2, height, 0, colour, w);
}

// Each resistor's value in its bands, with a gold tolerance.
void drawResistor(juce::Graphics &g, const Part &p)
{
	static const juce::uint32 kBand[10] = {0xff1b1b1b, 0xff7a4a22, 0xffd8352a, 0xffee8a22, 0xfff0d23a, 0xff3e9a42, 0xff3159c4, 0xff8a4fc0, 0xff8f8f8f, 0xfff4f4f4};
	const auto a = p.pads[0], b = p.pads[1];
	const auto dir = (b - a) / a.getDistanceFrom(b), m = (a + b) * 0.5f;
	const float len = 3.5f, r = 0.8f;
	lead(g, a, b, 0.45f);
	const auto t = juce::AffineTransform::rotation(std::atan2(dir.y, dir.x)).translated(m);
	juce::Path body;
	body.addRoundedRectangle(-len / 2, -r, len, 2 * r, r * 0.8f);
	body.applyTransform(t);
	shadow(g, body, 1.0f);
	g.setGradientFill(across(juce::Colour(0xffd9b98a), m - dir, m + dir, r));
	g.fillPath(body);
	double ohms = p.value.getDoubleValue() * (p.value.endsWithChar('K') ? 1e3 : p.value.endsWithChar('M') ? 1e6 : 1.0);
	int exp = 0;
	while (ohms >= 99.5)
		ohms /= 10, ++exp;
	const int two = int(std::lround(ohms)), code[3] = {two / 10, two % 10, exp};
	const float at[4] = {-1.15f, -0.6f, -0.05f, 0.95f};
	for (int i = 0; i < 4; ++i) {
		juce::Path band;
		band.addRectangle(at[i], -r, 0.32f, 2 * r);
		band.applyTransform(t);
		g.setColour(i == 3 ? juce::Colour(0xffb98f35) : juce::Colour(kBand[juce::jlimit(0, 9, code[i])]));
		g.fillPath(band);
	}
}

void drawDiode(juce::Graphics &g, const Part &p)
{
	const auto k = p.pads[0], a = p.pads[1];
	const auto dir = (a - k) / k.getDistanceFrom(a), m = (a + k) * 0.5f;
	lead(g, k, a, 0.42f);
	const auto t = juce::AffineTransform::rotation(std::atan2(dir.y, dir.x)).translated(m);
	juce::Path body, band;
	body.addRoundedRectangle(-1.5f, -0.75f, 3.0f, 1.5f, 0.6f);
	body.applyTransform(t);
	band.addRectangle(-1.1f, -0.75f, 0.5f, 1.5f);
	band.applyTransform(t);
	shadow(g, body, 1.0f);
	g.setGradientFill(across(juce::Colour(0xffd1562a), m - dir, m + dir, 0.75f));
	g.fillPath(body);
	g.setColour(juce::Colour(0xff18181a));
	g.fillPath(band);
}

// A ceramic disc standing over its leads: big and red-brown (0.1 uF), small and ochre (pF, 0.01 uF).
void drawDisc(juce::Graphics &g, const Part &p)
{
	const auto a = p.pads[0], b = p.pads[1];
	const auto dir = (b - a) / a.getDistanceFrom(b), m = (a + b) * 0.5f;
	const bool big = p.value == "0.1u";
	const float len = big ? 6.6f : 4.6f, r = big ? 1.25f : 1.1f;
	const juce::Colour c(big ? 0xffc4592c : 0xffd48a34);
	juce::Path body, glint;
	body.addEllipse(-len / 2, -r, len, 2 * r);
	glint.addEllipse(-len * 0.3f, -r * 0.62f, len * 0.5f, r * 0.5f);
	const auto t = juce::AffineTransform::rotation(std::atan2(dir.y, dir.x)).translated(m);
	body.applyTransform(t);
	glint.applyTransform(t);
	shadow(g, body, 2.2f);
	g.setGradientFill(across(c, m - dir, m + dir, r));
	g.fillPath(body);
	g.setColour(juce::Colours::white.withAlpha(0.2f));
	g.fillPath(glint);
}

// An electrolytic from above: its sleeve, the minus stripe, the can's scored top.
void drawElectrolytic(juce::Graphics &g, const Part &p)
{
	const auto plus = p.pads[0], minus = p.pads[1], m = (plus + minus) * 0.5f;
	const float r = p.d / 2, rt = r * 0.82f;
	juce::Path sleeve;
	sleeve.addEllipse(m.x - r, m.y - r, p.d, p.d);
	shadow(g, sleeve, 3.0f);
	const juce::Colour blue(0xff1d3f6e);
	g.setGradientFill(juce::ColourGradient(blue.brighter(0.35f), m.x - r, m.y - r, blue.darker(0.4f), m.x + r, m.y + r, false));
	g.fillPath(sleeve);
	const auto d = minus - plus;
	const float at = std::atan2(d.x, -d.y);
	juce::Path stripe;
	stripe.addCentredArc(m.x, m.y, r * 0.92f, r * 0.92f, 0, at - 0.4f, at + 0.4f, true);
	g.setColour(juce::Colour(0xffc7d0da));
	g.strokePath(stripe, juce::PathStrokeType(r * 0.13f));
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xffdde0e4), m.x - rt * 0.6f, m.y - rt * 0.6f, juce::Colour(0xff8b9198), m.x + rt, m.y + rt, true));
	g.fillEllipse(m.x - rt, m.y - rt, 2 * rt, 2 * rt);
	g.setColour(juce::Colour(0xff6c7279));
	const float w = juce::jmax(0.12f, rt * 0.05f);
	g.drawLine(m.x - rt * 0.55f, m.y, m.x + rt * 0.55f, m.y, w);
	g.drawLine(m.x, m.y - rt * 0.55f, m.x, m.y + rt * 0.55f, w);
}

void drawTransistor(juce::Graphics &g, const Part &p)
{
	const auto c = p.c;
	juce::Path d;
	d.startNewSubPath(c.x - 1.3f, c.y - 2.3f);
	d.lineTo(c.x - 1.3f, c.y + 2.3f);
	d.cubicTo(c.x + 3.4f, c.y + 2.6f, c.x + 3.4f, c.y - 2.6f, c.x - 1.3f, c.y - 2.3f);
	d.closeSubPath();
	shadow(g, d, 2.2f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff45474d), c.x - 2, c.y - 2, juce::Colour(0xff151618), c.x + 2, c.y + 2, false));
	g.fillPath(d);
}

// A plastic DIP on its pins, its notch at pin 1's end, the type along it.
void drawDip(juce::Graphics &g, juce::Rectangle<float> r, const std::vector<juce::Point<float>> &pads, const juce::String &mark, bool upright)
{
	for (const auto &q : pads) {
		const auto edge = upright ? juce::Point<float>(q.x < r.getCentreX() ? r.getX() + 0.2f : r.getRight() - 0.2f, q.y)
		                          : juce::Point<float>(q.x, q.y < r.getCentreY() ? r.getY() + 0.2f : r.getBottom() - 0.2f);
		lead(g, edge, q, 0.55f);
	}
	juce::Path body;
	body.addRoundedRectangle(r, 0.35f);
	shadow(g, body, 2.0f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff34363a), r.getX(), r.getY(), juce::Colour(0xff1a1b1e), r.getRight(), r.getBottom(), false));
	g.fillPath(body);
	g.setColour(juce::Colour(0x26ffffff));
	g.strokePath(body, juce::PathStrokeType(0.16f));
	const float n = juce::jmin(r.getWidth(), r.getHeight()) > 8 ? 2.2f : 1.5f;
	const auto end = upright ? juce::Point<float>(r.getCentreX(), r.getY()) : juce::Point<float>(r.getX(), r.getCentreY());
	{
		const juce::Graphics::ScopedSaveState keep(g);
		g.reduceClipRegion(body);
		g.setColour(juce::Colour(0xff0c0d0f));
		g.fillEllipse(juce::Rectangle<float>(n, n).withCentre(end));
	}
	const float across = upright ? r.getWidth() : r.getHeight();
	text(g, mark, r.getCentre(), juce::jmin(2.0f, across * 0.28f), juce::Colour(0xffa9adb3), upright ? -kPi / 2 : 0);
}

// The firmware's EPROMs: the brown ceramic package, a white label over the window.
void drawEprom(juce::Graphics &g, const Part &p, const juce::String &label)
{
	const auto r = dipBody(p);
	for (const auto &q : p.pads)
		lead(g, {q.x < r.getCentreX() ? r.getX() + 0.2f : r.getRight() - 0.2f, q.y}, q, 0.55f);
	juce::Path body;
	body.addRoundedRectangle(r, 0.3f);
	shadow(g, body, 2.4f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff5d4546), r.getX(), r.getY(), juce::Colour(0xff3f2d30), r.getRight(), r.getBottom(), false));
	g.fillPath(body);
	g.setColour(juce::Colour(0xff241a1b));
	g.fillEllipse(juce::Rectangle<float>(2.4f, 2.4f).withCentre({r.getCentreX(), r.getY() + 0.5f}));
	const juce::Rectangle<float> sticker(r.getX() + 0.3f, r.getCentreY() - 6.0f, r.getWidth() - 0.6f, 11.0f);
	g.setColour(juce::Colour(0xffe4e4df));
	g.fillRect(sticker);
	g.setColour(juce::Colour(0xff3a3a3c));
	g.setFont(fonts::mono(3.4f));
	g.drawText(label, sticker, juce::Justification::centred, false);
}

// The 100-pin flat packs: 30 leads down each long side, 20 along the short ones.
void drawQfp(juce::Graphics &g, const Part &p)
{
	const juce::Rectangle<float> r = juce::Rectangle<float>(14.0f, 20.0f).withCentre(p.c);
	g.setColour(kLead);
	for (int i = 0; i < 30; ++i) {
		const float y = p.c.y + (float(i) - 14.5f) * 0.65f;
		g.fillRect(r.getX() - 1.9f, y - 0.16f, 2.2f, 0.32f);
		g.fillRect(r.getRight() - 0.3f, y - 0.16f, 2.2f, 0.32f);
	}
	for (int i = 0; i < 20; ++i) {
		const float x = p.c.x + (float(i) - 9.5f) * 0.65f;
		g.fillRect(x - 0.16f, r.getY() - 1.9f, 0.32f, 2.2f);
		g.fillRect(x - 0.16f, r.getBottom() - 0.3f, 0.32f, 2.2f);
	}
	juce::Path body;
	body.addRoundedRectangle(r, 0.5f);
	shadow(g, body, 1.4f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3c41), r.getX(), r.getY(), juce::Colour(0xff1c1d20), r.getRight(), r.getBottom(), false));
	g.fillPath(body);
	g.setColour(juce::Colour(0xff121315));
	g.fillEllipse(r.getX() + 1.0f, r.getY() + 1.0f, 1.3f, 1.3f);
	text(g, p.value, p.c, 1.7f, juce::Colour(0xffa9adb3), -kPi / 2);
}

// The brown nylon connectors, a slot over each pin.
void drawConnector(juce::Graphics &g, const Part &p)
{
	const auto r = p.box;
	const bool upright = r.getHeight() > r.getWidth();
	juce::Path body;
	body.addRoundedRectangle(r, 0.4f);
	shadow(g, body, 3.0f);
	const juce::Colour c(0xff8c4a2b);
	g.setGradientFill(upright ? juce::ColourGradient(c.brighter(0.2f), r.getX(), r.getY(), c.darker(0.35f), r.getRight(), r.getY(), false)
	                          : juce::ColourGradient(c.brighter(0.2f), r.getX(), r.getY(), c.darker(0.35f), r.getX(), r.getBottom(), false));
	g.fillPath(body);
	for (const auto &q : p.pads) {
		g.setColour(juce::Colour(0xff3a1c10));
		g.fillRect(juce::Rectangle<float>(1.5f, 1.5f).withCentre(q));
		g.setColour(juce::Colour(0xffc9b48a));
		g.fillRect(juce::Rectangle<float>(0.64f, 0.64f).withCentre(q));
	}
}

void drawCrystal(juce::Graphics &g, const Part &p)
{
	const auto r = p.box;
	const bool upright = p.pads[0].y > r.getBottom();
	for (const auto &q : p.pads)
		lead(g, q, upright ? juce::Point<float>(q.x, r.getBottom() - 1) : juce::Point<float>(r.getX() + 1, q.y), 0.5f);
	juce::Path can;
	can.addRoundedRectangle(r, 1.3f);
	shadow(g, can, 2.0f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe2e4e6), r.getX(), r.getY(), juce::Colour(0xff8f959b), r.getRight(), r.getBottom(), false));
	g.fillPath(can);
	g.setColour(juce::Colour(0xff7e848a));
	g.strokePath(can, juce::PathStrokeType(0.25f));
	text(g, p.value, r.getCentre(), 1.8f, juce::Colour(0xff4a4e53), 0);
}

void drawTrimmer(juce::Graphics &g, const Part &p)
{
	const float r = p.d / 2;
	juce::Path body;
	body.addEllipse(p.c.x - r, p.c.y - r, p.d, p.d);
	shadow(g, body, 2.4f);
	const juce::Colour blue(0xff2f78c8);
	g.setGradientFill(juce::ColourGradient(blue.brighter(0.4f), p.c.x - r * 0.6f, p.c.y - r * 0.6f, blue.darker(0.4f), p.c.x + r, p.c.y + r, true));
	g.fillPath(body);
	g.setColour(blue.brighter(0.25f));
	g.fillEllipse(p.c.x - r * 0.55f, p.c.y - r * 0.55f, r * 1.1f, r * 1.1f);
	juce::Path cross;
	cross.addRectangle(-r * 0.45f, -0.35f, r * 0.9f, 0.7f);
	cross.addRectangle(-0.35f, -r * 0.45f, 0.7f, r * 0.9f);
	g.setColour(blue.darker(0.7f));
	g.fillPath(cross, juce::AffineTransform::rotation(0.5f).translated(p.c));
}

// The memory's lithium cell, welded tabs at both ends.
void drawCell(juce::Graphics &g, const Part &p)
{
	const auto r = p.box;
	g.setColour(juce::Colour(0xffb4b9be));
	g.fillRect(p.pads[0].x - 1.1f, p.pads[0].y - 1.1f, 2.2f, p.pads[1].y - p.pads[0].y + 2.2f);
	g.fillRect(p.pads[0].x, r.getCentreY() - 2.5f, 3.0f, 5.0f);
	g.fillRect(r.getRight() - 1.0f, p.pads[2].y - 2.0f, p.pads[2].x - r.getRight() + 2.2f, 4.0f);
	juce::Path body;
	body.addRoundedRectangle(r, 0.9f);
	shadow(g, body, 4.0f);
	juce::ColourGradient cream(juce::Colour(0xffcfc3a4), r.getX(), r.getY(), juce::Colour(0xff9d9072), r.getX(), r.getBottom(), false);
	cream.addColour(0.35, juce::Colour(0xfff0e6cb));
	g.setGradientFill(cream);
	g.fillPath(body);
	const auto band = r.withTrimmedTop(1.0f).withHeight(5.4f).reduced(1.6f, 0);
	g.setColour(juce::Colour(0xff1b1a1a));
	g.fillRect(band);
	text(g, "Lithium", band.getCentre(), 2.9f, juce::Colour(0xffe8552a), 0, Weight::Bold);
	text(g, p.value + "(3V)", {r.getCentreX(), r.getY() + 11.4f}, 1.9f, juce::Colour(0xff2a2724), 0, Weight::Bold);
}

void drawRef(juce::Graphics &g, const Part &p) { text(g, p.ref, p.refAt, 1.35f, kSilk, p.refUp ? -kPi / 2 : 0, Weight::Bold); }

const std::array<const char *, R100Processor::kKits> kRomMark{"MN234001KAA", "MN234001KAB", "MN234001KAC"};
const std::array<const char *, R100Processor::kKits> kRomName{"Stock", "Electronic (CP-2)", "Jazz/fusion (CP-3)"};
const std::array<const char *, R100Processor::kKits> kRomFile{"kawai_mn234001kaa.u20", "r50e-kab.bin", "r50-kac.bin"};

} // namespace

// ------------------------------------------------------------------ geometry
float HardwareView::boardHeight() const { return float(m_panelHeight) - kStripH; }

juce::AffineTransform HardwareView::boardToView() const
{
	const auto c = board().box.expanded(3.0f);
	const float fit = juce::jmin(float(m_width) / c.getWidth(), boardHeight() / c.getHeight()) * m_zoom;
	return juce::AffineTransform::translation(-board().box.getCentre()).scaled(fit).translated(juce::Point<float>(float(m_width) / 2, boardHeight() / 2) + m_pan);
}

// Never past the board's edge, and centred while it all fits.
void HardwareView::clampPan()
{
	const auto c = board().box.expanded(3.0f).transformedBy(boardToView().translated(-m_pan));
	const float px = juce::jmax(0.0f, (c.getWidth() - float(m_width)) / 2), py = juce::jmax(0.0f, (c.getHeight() - boardHeight()) / 2);
	m_pan = {juce::jlimit(-px, px, m_pan.x), juce::jlimit(-py, py, m_pan.y)};
}

void HardwareView::zoomBoard(float factor, juce::Point<float> about)
{
	const auto at = about.transformedBy(boardToView().inverted());
	m_zoom = juce::jlimit(1.0f, kMaxZoom, m_zoom * factor);
	m_pan += about - at.transformedBy(boardToView());
	clampPan();
	m_boardStill.clear();
	repaint();
}

juce::Rectangle<float> HardwareView::romSlot(int kit) const
{
	const float w = 190, gap = 12, left = float(m_width) - 16 - 3 * w - 2 * gap;
	return {left + float(kit) * (w + gap), boardHeight() + 10, w, kStripH - 20};
}

// The kit whose ROM is under the mouse: one in the tray, or U24 (the next one there is). -1: none.
int HardwareView::romAt(juce::Point<float> p) const
{
	if (p.y >= boardHeight()) {
		for (int k = 0; k < R100Processor::kKits; ++k)
			if (romSlot(k).contains(p))
				return k;
		return -1;
	}
	return overU24(p) ? kOnBoard : -1;
}

bool HardwareView::overU24(juce::Point<float> p) const
{
	return p.y < boardHeight() && dipBody(soundRom()).expanded(2.0f).contains(p.transformedBy(boardToView().inverted()));
}

juce::Point<float> HardwareView::u24ForTests() const { return soundRom().c.transformedBy(boardToView()); }

// The ROM that's in the socket: the chosen kit's, or the stock one where the chosen one isn't there.
int HardwareView::fitted() const { return m_proc.hasKit(m_proc.kit()) ? m_proc.kit() : int(R100Processor::kStock); }

void HardwareView::fitRom(int kit)
{
	if (kit == kOnBoard) {
		kit = fitted();
		do
			kit = (kit + 1) % R100Processor::kKits;
		while (!m_proc.hasKit(kit));
	}
	if (m_kit == nullptr || !m_proc.hasKit(kit) || kit == m_proc.kit())
		return;
	m_kit->beginChangeGesture();
	m_kit->setValueNotifyingHost(m_kit->convertTo0to1(float(kit)));
	m_kit->endChangeGesture();
}

// ------------------------------------------------------------------ drawing
void HardwareView::drawBoardStill(juce::Graphics &g) const
{
	g.fillAll(juce::Colour(0xff15171a));
	const auto &b = board();
	const auto t = boardToView();
	g.addTransform(t);
	juce::Path edge;
	edge.addRoundedRectangle(b.box, 0.6f);
	shadow(g, edge, 2.5f);
	g.setColour(kMask);
	g.fillPath(edge);
	g.setColour(kPlane);
	g.fillPath(b.plane);
	g.setColour(kCopper);
	for (int k = 0; k < 3; ++k)
		g.strokePath(b.tracks[k], juce::PathStrokeType(kTrackWidths[k], juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
	g.setColour(juce::Colour(0xffb5bcb8));
	g.fillPath(b.lands);
	g.setColour(juce::Colour(0xff6f7774));
	g.fillPath(b.bores);
	for (const auto &h : b.holes) {
		g.setColour(juce::Colour(0xff9ba19e));
		g.fillEllipse(juce::Rectangle<float>(6.6f, 6.6f).withCentre(h));
		g.setColour(juce::Colour(0xffc9a860));
		g.fillEllipse(juce::Rectangle<float>(5.4f, 5.4f).withCentre(h));
		g.setColour(juce::Colour(0xff5e4a22));
		g.fillRect(juce::Rectangle<float>(3.2f, 0.7f).withCentre(h));
		g.fillRect(juce::Rectangle<float>(0.7f, 3.2f).withCentre(h));
	}
	text(g, b.name, {227, 167.8f}, 3.0f, kSilk, 0, Weight::Bold);
	for (const auto &p : b.parts) // the connectors' names, along the edge they're on
		if (p.kind == Kind::Cn && p.box.getWidth() > p.box.getHeight())
			text(g, p.value, {p.box.getCentreX() + 6, p.box.getY() - 1.5f}, 1.5f, kSilk, 0, Weight::Bold);
	// the designators once they can be read, then the parts, the low ones first
	if (std::sqrt(std::abs(t.getDeterminant())) > 5.0f)
		for (const auto &p : b.parts)
			drawRef(g, p);
	const bool revB = m_proc.revision() == "B";
	for (int pass = 0; pass < 3; ++pass)
		for (const auto &p : b.parts)
			switch (p.kind) {
			case Kind::R: if (pass == 0) drawResistor(g, p); break;
			case Kind::D: if (pass == 0) drawDiode(g, p); break;
			case Kind::Jp: if (pass == 0) lead(g, p.pads[0], p.pads[1], 0.6f); break;
			case Kind::Qfp: if (pass == 0) drawQfp(g, p); break;
			case Kind::Ic:
				if (pass != 1 || p.ref == "U24")
					break;
				if (p.ref == "U16" || p.ref == "U18")
					drawEprom(g, p, juce::String(p.ref == "U16" ? "6P14" : "6P13") + (revB ? "B" : "C"));
				else
					drawDip(g, dipBody(p), p.pads, p.value, true);
				break;
			case Kind::Ra:
				if (pass == 1) {
					juce::Path body;
					body.addRoundedRectangle(p.c.x - 1.2f, p.pads.front().y - 1.4f, 2.4f, p.pads.back().y - p.pads.front().y + 2.8f, 0.5f);
					shadow(g, body, 2.4f);
					g.setColour(juce::Colour(0xff25272b));
					g.fillPath(body);
				}
				break;
			case Kind::X: if (pass == 1) drawCrystal(g, p); break;
			case Kind::Vr: if (pass == 1) drawTrimmer(g, p); break;
			case Kind::Cn: if (pass == 1) drawConnector(g, p); break;
			case Kind::C: if (pass == 2) drawDisc(g, p); break;
			case Kind::CElec: if (pass == 2) drawElectrolytic(g, p); break;
			case Kind::Q: if (pass == 2) drawTransistor(g, p); break;
			case Kind::B: if (pass == 2) drawCell(g, p); break;
			}
}

void HardwareView::paintService(juce::Graphics &g)
{
	const juce::Rectangle<int> canvas(0, 0, m_width, int(boardHeight()));
	m_boardStill.paint(g, canvas, [this](juce::Graphics &ig) { drawBoardStill(ig); });
	const auto &u24 = soundRom();
	const bool hot = m_hoverRom == kOnBoard;
	{ // U24, with the ROM that's in it
		const juce::Graphics::ScopedSaveState keep(g);
		g.reduceClipRegion(canvas);
		g.addTransform(boardToView());
		drawDip(g, dipBody(u24), u24.pads, kRomMark[size_t(fitted())], true);
		g.setColour(lemus::panel::col::accent.withAlpha(hot ? 1.0f : 0.75f));
		g.drawRoundedRectangle(dipBody(u24).expanded(4.5f, 1.8f), 1.2f, hot ? 0.9f : 0.5f);
	}

	// the tray under it: the three sound ROMs, an empty place for the one on the board
	g.setColour(juce::Colour(0xff1a1c20));
	g.fillRect(juce::Rectangle<float>(0, boardHeight(), float(m_width), kStripH));
	g.setColour(lemus::panel::col::barLine);
	g.fillRect(juce::Rectangle<float>(0, boardHeight(), float(m_width), 1));
	const juce::Rectangle<float> about(18, boardHeight() + 16, romSlot(0).getX() - 36, kStripH - 30);
	g.setFont(fonts::mono(12.5f, 1));
	g.setColour(lemus::panel::col::inkOn);
	g.drawText("U24: the sound ROM", about.withHeight(18), juce::Justification::centredLeft);
	g.setFont(fonts::mono(11.0f));
	g.setColour(lemus::panel::col::overlayText);
	g.drawFittedText("Click a ROM to fit it. The patterns and\nsongs stay in memory.\nWheel: zoom. Drag: move the board.", about.withTrimmedTop(24).toNearestInt(),
	                 juce::Justification::topLeft, 4, 1.0f);
	for (int k = 0; k < R100Processor::kKits; ++k) {
		const auto r = romSlot(k);
		const bool here = fitted() == k, have = m_proc.hasKit(k), over = m_hoverRom == k && have && !here;
		g.setColour(over ? lemus::panel::col::pillHover : lemus::panel::col::pill);
		g.fillRoundedRectangle(r, 6);
		g.setColour(here ? lemus::panel::col::accent : over ? lemus::panel::col::accent.withAlpha(0.45f) : lemus::panel::col::border);
		g.drawRoundedRectangle(r.reduced(0.5f), 6, 1);
		const auto chip = juce::Rectangle<float>(50.8f, 13.4f).withCentre({});
		{
			const juce::Graphics::ScopedSaveState keep(g);
			g.addTransform(juce::AffineTransform::scale(2.9f).translated(r.getCentreX(), r.getY() + 33));
			if (here || !have) {
				juce::Path outline, dashed;
				outline.addRoundedRectangle(chip, 0.6f);
				const float dash[] = {1.4f, 1.0f};
				juce::PathStrokeType(0.35f).createDashedStroke(dashed, outline, dash, 2);
				g.setColour(juce::Colour(0xff4a515c));
				g.fillPath(dashed);
			} else {
				std::vector<juce::Point<float>> pins;
				for (int i = 0; i < 20; ++i)
					for (const float y : {-7.6f, 7.6f})
						pins.push_back({(float(i) - 9.5f) * 2.54f, y});
				drawDip(g, chip, pins, kRomMark[size_t(k)], false);
			}
		}
		const auto label = r.withTrimmedTop(r.getHeight() - 30);
		if (here || !have) {
			g.setFont(fonts::mono(11.0f, 1));
			g.setColour(here ? lemus::panel::col::inkOn : lemus::panel::col::status);
			g.drawText(here ? "in U24" : "no ROM", juce::Rectangle<float>(r.getX(), r.getY() + 24, r.getWidth(), 18), juce::Justification::centred);
		}
		g.setFont(fonts::mono(11.5f, 1));
		g.setColour(have ? lemus::panel::col::ink : lemus::panel::col::status);
		g.drawText(kRomName[size_t(k)], label, juce::Justification::centred);
	}
}

// Under the chip on the board; over the tray for one in it.
juce::Point<float> HardwareView::romTipAt(int rom) const
{
	if (rom != kOnBoard)
		return {romSlot(rom).getCentreX(), boardHeight() - 34.0f};
	const auto r = dipBody(soundRom()).expanded(4.5f, 1.8f).transformedBy(boardToView());
	return {juce::jlimit(0.0f, float(m_width), r.getCentreX()), juce::jlimit(0.0f, boardHeight() - 34.0f, r.getBottom() + 6.0f)};
}

juce::String HardwareView::romTip(int rom) const
{
	if (rom == kOnBoard)
		return juce::String("U24, the sound ROM: ") + kRomMark[size_t(fitted())] + ", " + juce::String(kRomName[size_t(fitted())]).toLowerCase() + ". Click for the next one there is";
	const auto name = juce::String(kRomName[size_t(rom)]);
	if (!m_proc.hasKit(rom))
		return name + ": " + kRomFile[size_t(rom)] + " isn't in the ROM folder";
	return fitted() == rom ? name + ": on the board, in U24" : name + ": click to fit it in U24";
}

} // namespace r100
