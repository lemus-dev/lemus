// SERVICE: the TR-707 opened, its voicing board 7313604000 component side up, every part where the
// service notes' board drawing puts it (p.14, "view from foil side", read off into docs/boards.json;
// docs/boards.md), drawn as the part it is: resistors banded by the schematic's values, film,
// ceramic, tantalum and electrolytic capacitors, glass diodes, TO-92 transistors, the ICs with their
// markings, the jacks and connectors. The three trimmers turn on the board (TM-1 the tempo clock,
// TM-2 and TM-3 the accent's two ends) and in the drawer at the right, beside the resonator X2's
// tolerance (PARTS), the LCD's TEMPO window the procedure reads (READING: TEMPO and ACCENT are set
// on the front) and the procedure (service notes p.7-p.8). The board's copper shows through faintly,
// generated from the pads (makeCopper), not Roland's tracks. The view zooms (the wheel, a pinch;
// double-click for the whole board) and pans (drag). Parts are drawn as the TR-909's SERVICE draws
// its own (machines/tr909/plugin/HardwareService.cpp).
#include "HardwareView.h"
#include "Fonts.h"
#include "TR707Panel.h"

#include <array>
#include <cmath>
#include <map>

namespace tr707 {

namespace {

constexpr float kPi = juce::MathConstants<float>::pi;
const juce::Colour kOrange(0xffff8c1a), kCardText(0xffc9cfd8), kDim(0xff8a929e), kInSpec(0xff46c37b);
const juce::Colour kSilk(0xffe6ece6), kLead(0xffc9cdd2), kMask(0xff0f6247), kMaskEdge(0xff0a4732), kCopperThrough(0xff0c5640);

// ------------------------------------------------------------------ layout (view px)
constexpr float kDrawerX = 912, kDrawerW = float(HardwareView::kWidth) - kDrawerX;
constexpr float kCanvasW = kDrawerX, kCanvasH = float(HardwareView::kPanelHeight);
constexpr float kIx = kDrawerX + 8, kIw = kDrawerW - 16;
constexpr float kRowH = 62;
constexpr float kMaxZoom = 6.0f;
const juce::Rectangle<float> kTrimCase(kIx, 8, kIw, 30 + 3 * kRowH + 6);
const juce::Rectangle<float> kPartsCase(kIx, kTrimCase.getBottom() + 8, kIw, 30 + kRowH + 6);
const juce::Rectangle<float> kReadCase(kIx, kPartsCase.getBottom() + 8, kIw, 104);
const juce::Rectangle<float> kHowCase(kIx, kReadCase.getBottom() + 8, kIw, kCanvasH - 8 - (kReadCase.getBottom() + 8));
juce::Rectangle<float> rowOf(juce::Rectangle<float> card, int i) { return {card.getX() + 6, card.getY() + 30 + float(i) * kRowH, card.getWidth() - 12, kRowH - 4}; }
juce::Rectangle<float> trackOf(juce::Rectangle<float> row) { return {row.getX() + 24, row.getY() + 42, row.getWidth() - 48, 4}; }

struct Trim {
	const char *id, *ref, *board, *what, *part;
	double factory;
};
const Trim kTrims[3] = {{TR707Processor::kTm1Id, "TM-1", "TM1", "tempo clock", "200K", TR707Processor::kTm1Default},
                        {TR707Processor::kTm2Id, "TM-2", "TM2", "accent, low end", "50K", TR707Processor::kTm2Default},
                        {TR707Processor::kTm3Id, "TM-3", "TM3", "accent, high end", "200K", TR707Processor::kTm3Default}};

juce::Font sans(float px, bool bold = false) { return juce::Font(juce::FontOptions("Helvetica Neue", px, bold ? juce::Font::bold : juce::Font::plain)); }


// A value as Roland prints it: "47K", "2.2M", "470", "0.047µ", "47µ/16", "100P".
double valueOf(const juce::String &printed)
{
	auto v = printed.upToFirstOccurrenceOf("/", false, false).trim().toUpperCase().replace(juce::CharPointer_UTF8("\xc2\xb5"), "U").replace("MU", "U");
	if (v.isEmpty() || (!juce::CharacterFunctions::isDigit(v[0]) && v[0] != '.'))
		return -1;
	double mult = 1;
	juce::String digits;
	for (auto c : v) {
		if (juce::CharacterFunctions::isDigit(c) || c == '.') {
			digits += juce::String::charToString(c);
			continue;
		}
		mult = c == 'K' ? 1e3 : c == 'M' ? 1e6 : c == 'U' ? 1e-6 : c == 'N' ? 1e-9 : c == 'P' ? 1e-12 : 1;
		if (c == 'R' || c == 'K' || c == 'M' || c == 'U' || c == 'N' || c == 'P') {
			// "4K7": the letter as the decimal point
			const auto rest = v.fromFirstOccurrenceOf(juce::String::charToString(c), false, false).retainCharacters("0123456789");
			if (rest.isNotEmpty() && !digits.containsChar('.'))
				digits << "." << rest;
		}
		break;
	}
	return digits.isEmpty() ? -1 : digits.getDoubleValue() * mult;
}

// ------------------------------------------------------------------ the board (docs/boards.json)
enum class Kind { R, C, CFilm, CTant, CElec, D, Led, Q, Ic, Ra, Tm, Vr, X, Jack, Din, Dc, Cn, Sw, L, Other };

struct Part {
	juce::String ref, value; // value: as the schematic prints it ("47K", "0.047µ", "HD6303XP")
	Kind kind = Kind::Other;
	std::vector<juce::Point<float>> pads; // board mm, component side; pin 1 first when it's known
	bool pin1 = false;
};

struct Board {
	juce::String name, number;
	juce::Path outline;
	juce::Rectangle<float> box;
	juce::Path lands, tracks[3]; // the other side's copper, generated (makeCopper)
	std::vector<Part> parts;
};

Kind kindOf(const juce::String &k)
{
	static const std::map<juce::String, Kind> kinds = {{"R", Kind::R}, {"C", Kind::C}, {"C-film", Kind::CFilm}, {"C-tant", Kind::CTant}, {"C-elec", Kind::CElec},
	                                                   {"D", Kind::D}, {"D-LED", Kind::Led}, {"Q", Kind::Q}, {"IC", Kind::Ic}, {"RA", Kind::Ra},
	                                                   {"TM", Kind::Tm}, {"VR", Kind::Vr}, {"X", Kind::X}, {"J", Kind::Jack}, {"J-DIN", Kind::Din},
	                                                   {"J-DC", Kind::Dc}, {"CN", Kind::Cn}, {"SW", Kind::Sw}, {"L", Kind::L}};
	const auto it = kinds.find(k);
	return it == kinds.end() ? Kind::Other : it->second;
}

// The board's copper, seen from the component side: a land at every pad, and tracks from each pad
// to its nearest neighbours of other parts (a spanning forest, shortest first), routed at 0/45/90
// degrees as a board's traces run (the TR-909's makeCopper). The real tracks are Roland's artwork
// and stay out of Lemus.
constexpr float kTrackWidths[3] = {0.5f, 0.65f, 0.8f}; // mm

void makeCopper(Board &bd, const juce::var &pads)
{
	struct Hole {
		juce::Point<float> at;
		int part;
	};
	std::vector<Hole> holes;
	std::vector<std::pair<juce::Point<float>, int>> owned;
	for (size_t i = 0; i < bd.parts.size(); ++i)
		for (const auto &q : bd.parts[i].pads) {
			owned.push_back({q, int(i)});
			holes.push_back({q, int(i)});
		}
	if (const auto *list = pads.getArray())
		for (int k = 0; k < list->size(); ++k) {
			const juce::Point<float> at{float(double((*list)[k][0])), float(double((*list)[k][1]))};
			bool known = false;
			for (const auto &[q, i] : owned)
				known = known || q.getDistanceFrom(at) < 0.8f;
			if (!known)
				holes.push_back({at, -1 - k});
		}
	for (const auto &h : holes)
		bd.lands.addEllipse(h.at.x - 0.9f, h.at.y - 0.9f, 1.8f, 1.8f);

	struct Edge {
		float d;
		int a, b;
	};
	std::vector<Edge> edges;
	const int m = int(holes.size());
	for (int a = 0; a < m; ++a) {
		std::array<std::pair<float, int>, 4> best;
		best.fill({1e9f, -1});
		for (int b = 0; b < m; ++b) {
			if (b == a || holes[size_t(b)].part == holes[size_t(a)].part)
				continue;
			const float d = holes[size_t(a)].at.getDistanceFrom(holes[size_t(b)].at);
			if (d < best.back().first) {
				best.back() = {d, b};
				std::sort(best.begin(), best.end());
			}
		}
		for (const auto &[d, b] : best)
			if (b >= 0 && d < 16)
				edges.push_back({d, std::min(a, b), std::max(a, b)});
	}
	std::sort(edges.begin(), edges.end(), [](const Edge &x, const Edge &y) { return std::tie(x.d, x.a, x.b) < std::tie(y.d, y.a, y.b); });
	std::vector<int> parent(static_cast<size_t>(m));
	for (int i = 0; i < m; ++i)
		parent[size_t(i)] = i;
	auto root = [&](int x) {
		while (parent[size_t(x)] != x)
			x = parent[size_t(x)] = parent[size_t(parent[size_t(x)])];
		return x;
	};
	uint32_t seed = 707u;
	auto next = [&] { return float((seed = seed * 1664525u + 1013904223u) >> 8) / float(1u << 24); };
	for (const auto &e : edges) {
		const int ra = root(e.a), rb = root(e.b);
		if (ra == rb)
			continue;
		parent[size_t(ra)] = rb;
		const auto a = holes[size_t(e.a)].at, b = holes[size_t(e.b)].at;
		const float dx = b.x - a.x, dy = b.y - a.y, diag = std::min(std::abs(dx), std::abs(dy));
		const juce::Point<float> step(dx >= 0 ? diag : -diag, dy >= 0 ? diag : -diag);
		juce::Path t;
		t.startNewSubPath(a);
		t.lineTo(next() < 0.5f ? a + step : b - step);
		t.lineTo(b);
		bd.tracks[int(next() * 3) % 3].addPath(t);
	}
}

const Board &board()
{
	static const Board b = [] {
		Board out;
		const auto json = juce::JSON::parse(juce::String::fromUTF8(TR707Panel::boards_json, TR707Panel::boards_jsonSize));
		const auto &bv = json["board"];
		out.name = bv["name"].toString();
		out.number = bv["number"].toString();
		if (const auto *pts = bv["outline"].getArray())
			for (int i = 0; i < pts->size(); ++i) {
				const juce::Point<float> p{float(double((*pts)[i][0])), float(double((*pts)[i][1]))};
				if (i == 0)
					out.outline.startNewSubPath(p);
				else
					out.outline.lineTo(p);
			}
		out.outline.closeSubPath();
		out.box = out.outline.getBounds();
		if (const auto *list = json["parts"].getArray())
			for (const auto &v : *list) {
				Part p;
				p.ref = v["ref"].toString();
				p.value = v["value"].toString();
				p.kind = kindOf(v["kind"].toString());
				p.pin1 = bool(v["pin1"]);
				if (const auto *pads = v["pads"].getArray())
					for (const auto &q : *pads)
						p.pads.push_back({float(double(q[0])), float(double(q[1]))});
				if (!p.pads.empty())
					out.parts.push_back(p);
			}
		makeCopper(out, json["pads"]);
		return out;
	}();
	return b;
}

juce::Point<float> centreOf(const Part &p)
{
	juce::Point<float> c;
	for (const auto &q : p.pads)
		c += q;
	return c / float(std::max<size_t>(1, p.pads.size()));
}

const Part *partNamed(const juce::String &ref)
{
	for (const auto &p : board().parts)
		if (p.ref == ref)
			return &p;
	return nullptr;
}

// The board's area the view fits at zoom 1 (mm), and the fit.
juce::Rectangle<float> content() { return board().box.expanded(4); }
float fit() { return std::min(kCanvasW / content().getWidth(), kCanvasH / content().getHeight()); }
juce::Point<float> origin() { return {(kCanvasW - content().getWidth() * fit()) / 2, (kCanvasH - content().getHeight() * fit()) / 2}; }

// ------------------------------------------------------------------ part drawing (mm, g transformed)
// A shape with a soft shadow under it toward the front-right (light from the rear-left).
void shadowed(juce::Graphics &g, const juce::Path &p, float lift = 1.0f)
{
	g.setColour(juce::Colours::black.withAlpha(0.28f));
	g.fillPath(p, juce::AffineTransform::translation(0.16f * lift + 0.08f, 0.32f * lift + 0.12f));
	g.setColour(juce::Colours::black.withAlpha(0.16f));
	g.fillPath(p, juce::AffineTransform::translation(0.32f * lift + 0.15f, 0.62f * lift + 0.2f));
}

void lead(juce::Graphics &g, juce::Point<float> a, juce::Point<float> b, float w = 0.5f)
{
	g.setColour(juce::Colour(0xff8d9298));
	g.drawLine(juce::Line<float>(a, b), w + 0.22f);
	g.setColour(kLead);
	g.drawLine(juce::Line<float>(a, b), w);
}

// A cylinder's shading across its width: lit edge, body, shaded edge.
juce::ColourGradient across(juce::Colour body, juce::Point<float> a, juce::Point<float> b, float halfW)
{
	const auto d = (b - a) / std::max(1e-3f, a.getDistanceFrom(b));
	const juce::Point<float> n(-d.y, d.x);
	const auto m = (a + b) * 0.5f;
	juce::ColourGradient gr(body.brighter(0.45f), m - n * halfW, body.darker(0.45f), m + n * halfW, false);
	gr.addColour(0.35, body.brighter(0.12f));
	gr.addColour(0.7, body);
	return gr;
}

// Resistor colour codes from the schematic's value (gold tolerance); an unread value gets a code
// from its designator.
const juce::uint32 kBand[10] = {0xff1b1b1b, 0xff7a4a22, 0xffd8352a, 0xffee8a22, 0xfff0d23a, 0xff3e9a42, 0xff3159c4, 0xff8a4fc0, 0xff8f8f8f, 0xfff4f4f4};
// A resistor's three value bands from its printed value (-1: the gold x0.1 multiplier). False when
// the value isn't known: the body is drawn plain rather than with bands it may not have.
bool bandsFor(const Part &p, int out[3])
{
	const double ohms = valueOf(p.value);
	if (ohms <= 0)
		return false;
	int exp = int(std::floor(std::log10(ohms))) - 1;
	int two = int(std::lround(ohms / std::pow(10.0, exp)));
	if (two >= 100) {
		two /= 10;
		++exp;
	}
	out[0] = (two / 10) % 10, out[1] = two % 10, out[2] = std::clamp(exp, -1, 9);
	return true;
}

void drawResistor(juce::Graphics &g, const Part &p)
{
	const auto a = p.pads[0], b = p.pads[1];
	const float d = a.getDistanceFrom(b);
	int bands[3];
	const bool banded = bandsFor(p, bands);
	const juce::Colour body(0xffe9d5ae);
	if (d < 6.2f) {
		// standing: the body upright over one pad, its top lead bent over to the other
		const float r = 1.25f;
		juce::Path loop;
		const auto pa = a + (b - a) * 0.15f;
		const auto mid = (pa + b) * 0.5f + juce::Point<float>(-(b - pa).y, (b - pa).x) * 0.25f;
		loop.startNewSubPath(pa);
		loop.quadraticTo(mid, b);
		g.setColour(juce::Colour(0xff8d9298));
		g.strokePath(loop, juce::PathStrokeType(0.72f));
		g.setColour(kLead);
		g.strokePath(loop, juce::PathStrokeType(0.5f));
		juce::Path disc;
		disc.addEllipse(a.x - r, a.y - r, 2 * r, 2 * r);
		shadowed(g, disc, 2.5f);
		g.setGradientFill(juce::ColourGradient(body.brighter(0.3f), a.x - r * 0.5f, a.y - r * 0.6f, body.darker(0.35f), a.x + r, a.y + r, true));
		g.fillPath(disc);
		if (banded) {
			g.setColour(juce::Colour(kBand[bands[0]]).withAlpha(0.9f));
			g.drawEllipse(a.x - r * 0.72f, a.y - r * 0.72f, r * 1.44f, r * 1.44f, 0.28f);
		}
		return;
	}
	// lying flat: a 6.3 mm body between bent leads
	const auto dir = (b - a) / d;
	const float len = std::min(6.3f, d - 1.4f), hw = 1.2f;
	const auto m = (a + b) * 0.5f;
	const auto e0 = m - dir * (len / 2), e1 = m + dir * (len / 2);
	lead(g, a, e0);
	lead(g, e1, b);
	const auto t = juce::AffineTransform::rotation(std::atan2(dir.y, dir.x)).translated(m);
	juce::Path shape;
	shape.addRoundedRectangle(-len / 2, -hw, len, 2 * hw, hw);
	shape.addEllipse(-len / 2, -(hw + 0.12f), 1.9f, 2 * hw + 0.24f);
	shape.addEllipse(len / 2 - 1.9f, -(hw + 0.12f), 1.9f, 2 * hw + 0.24f);
	shape.applyTransform(t);
	shadowed(g, shape, 1.2f);
	g.setGradientFill(across(body, e0, e1, hw + 0.1f));
	g.fillPath(shape);
	const float xs[4] = {-len * 0.34f, -len * 0.21f, -len * 0.08f, len * 0.26f};
	for (int i = banded ? 0 : 4; i < 4; ++i) {
		juce::Path band;
		band.addRectangle(xs[i], -(hw - 0.05f), 0.5f, 2 * hw - 0.1f);
		band.applyTransform(t);
		const juce::Colour bc = i == 3 || bands[i] < 0 ? juce::Colour(0xffc9a24a) : juce::Colour(kBand[bands[i]]);
		g.setGradientFill(across(bc, e0, e1, hw));
		g.fillPath(band);
	}
}

void drawDiode(juce::Graphics &g, const Part &p)
{
	auto k = p.pads[0], a = p.pads[1];
	const float d = k.getDistanceFrom(a);
	const juce::Colour glass(0xffcf4b2a);
	if (d < 5.2f) {
		const float r = 0.95f;
		lead(g, a + (k - a) * 0.2f, k, 0.42f);
		juce::Path disc;
		disc.addEllipse(a.x - r, a.y - r, 2 * r, 2 * r);
		shadowed(g, disc, 2.0f);
		g.setGradientFill(juce::ColourGradient(glass.brighter(0.6f), a.x - r * 0.5f, a.y - r * 0.5f, glass.darker(0.4f), a.x + r, a.y + r, true));
		g.fillPath(disc);
		g.setColour(juce::Colour(0xff151515));
		g.drawEllipse(a.x - r * 0.75f, a.y - r * 0.75f, r * 1.5f, r * 1.5f, 0.25f);
		return;
	}
	const auto dir = (a - k) / d;
	const float len = 3.6f, hw = 0.85f;
	const auto m = (a + k) * 0.5f;
	lead(g, k, m - dir * (len / 2), 0.42f);
	lead(g, m + dir * (len / 2), a, 0.42f);
	const auto t = juce::AffineTransform::rotation(std::atan2(dir.y, dir.x)).translated(m);
	juce::Path body;
	body.addRoundedRectangle(-len / 2, -hw, len, 2 * hw, hw * 0.8f);
	body.applyTransform(t);
	shadowed(g, body, 0.9f);
	g.setGradientFill(across(glass, m - dir, m + dir, hw));
	g.fillPath(body);
	juce::Path band;
	band.addRectangle(-(len / 2 - 0.35f), -hw, 0.55f, 2 * hw);
	band.applyTransform(t);
	g.setColour(juce::Colour(0xff18181a));
	g.fillPath(band);
	juce::Path glint;
	glint.addRoundedRectangle(-0.9f, -hw * 0.65f, 1.9f, 0.35f, 0.15f);
	glint.applyTransform(t);
	g.setColour(juce::Colours::white.withAlpha(0.45f));
	g.fillPath(glint);
}

void drawCapacitor(juce::Graphics &g, const Part &p)
{
	const auto a = p.pads[0], b = p.pads.size() > 1 ? p.pads[1] : p.pads[0] + juce::Point<float>(2.5f, 0);
	const float d = std::max(2.0f, a.getDistanceFrom(b));
	const auto dir = (b - a) / d;
	const auto m = (a + b) * 0.5f;
	const auto t = juce::AffineTransform::rotation(std::atan2(dir.y, dir.x)).translated(m);
	const double f = valueOf(p.value);
	if (p.kind == Kind::CTant) {
		// a dipped tantalum bead, its + marked
		juce::Path bead;
		bead.addEllipse(-1.9f, -1.6f, 3.8f, 3.6f);
		bead.applyTransform(t);
		shadowed(g, bead, 2.0f);
		const juce::Colour c(0xffd9a514);
		g.setGradientFill(juce::ColourGradient(c.brighter(0.5f), m.x - 1.2f, m.y - 1.2f, c.darker(0.45f), m.x + 1.8f, m.y + 1.8f, true));
		g.fillPath(bead);
		g.setColour(juce::Colour(0xff4a3608));
		g.drawLine(juce::Line<float>(m - dir * 1.0f + juce::Point<float>(0, -0.45f), m - dir * 1.0f + juce::Point<float>(0, 0.45f)), 0.25f);
		return;
	}
	if (p.kind == Kind::CElec) {
		// a radial can from above: sleeve, minus stripe, the aluminium top with its vent
		const float dia = f >= 1e-3 ? 12.5f : f >= 4.7e-4 ? 10.0f : f >= 1e-4 ? 8.0f : f >= 3.3e-5 ? 6.3f : 5.0f;
		const float r = dia / 2;
		juce::Path sleeve;
		sleeve.addEllipse(m.x - r, m.y - r, 2 * r, 2 * r);
		shadowed(g, sleeve, 3.0f);
		const juce::Colour sl(0xff1c1e23);
		g.setGradientFill(juce::ColourGradient(sl.brighter(0.5f), m.x - r, m.y - r, sl.darker(0.3f), m.x + r, m.y + r, false));
		g.fillPath(sleeve);
		const float stripeAt = std::atan2(dir.x, -dir.y);
		juce::Path stripe;
		stripe.addCentredArc(m.x, m.y, r * 0.93f, r * 0.93f, 0, stripeAt - 0.55f, stripeAt + 0.55f, true);
		g.setColour(juce::Colour(0xffb9c0c9).withAlpha(0.85f));
		g.strokePath(stripe, juce::PathStrokeType(r * 0.12f));
		const float rt = r * 0.8f;
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe3e6ea), m.x - rt * 0.6f, m.y - rt * 0.6f, juce::Colour(0xff8f959d), m.x + rt, m.y + rt, true));
		g.fillEllipse(m.x - rt, m.y - rt, 2 * rt, 2 * rt);
		g.setColour(juce::Colour(0xff6f757d));
		const float v = rt * 0.5f, w = std::max(0.12f, rt * 0.08f);
		g.drawLine(m.x, m.y - v, m.x, m.y + v, w);
		g.drawLine(m.x, m.y, m.x + v * 0.85f, m.y - v * 0.6f, w);
		g.drawLine(m.x, m.y, m.x + v * 0.85f, m.y + v * 0.6f, w);
		return;
	}
	if (p.kind == Kind::C && f > 0 && f < 1e-8) {
		// a ceramic disc, edge on
		juce::Path disc;
		disc.addRoundedRectangle(-2.0f, -1.0f, 4.0f, 2.0f, 0.9f);
		disc.applyTransform(t);
		shadowed(g, disc, 1.2f);
		g.setGradientFill(across(juce::Colour(0xffc98a3e), m - dir, m + dir, 1.0f));
		g.fillPath(disc);
		return;
	}
	// a dipped film capacitor: a glossy lozenge
	const float len = std::clamp(d + 1.6f, 4.5f, 7.4f), hw = 1.6f;
	juce::Path body;
	body.addRoundedRectangle(-len / 2, -hw, len, 2 * hw, hw * 0.95f);
	body.applyTransform(t);
	shadowed(g, body, 1.6f);
	const juce::Colour green(0xff2b8152);
	g.setGradientFill(across(green, m - dir, m + dir, hw));
	g.fillPath(body);
	juce::Path glint;
	glint.addRoundedRectangle(-(len / 2 - 1.1f), -hw * 0.7f, len - 2.8f, 0.5f, 0.25f);
	glint.applyTransform(t);
	g.setColour(juce::Colours::white.withAlpha(0.32f));
	g.fillPath(glint);
}

// A TO-92 from above: a D over its three leads, the flat along their line.
void drawTransistor(juce::Graphics &g, const Part &p)
{
	const auto c = centreOf(p);
	const auto line = p.pads.size() >= 2 ? p.pads.back() - p.pads.front() : juce::Point<float>(1, 0);
	const float rot = std::atan2(line.y, line.x);
	const float r = 2.35f;
	juce::Path d;
	d.startNewSubPath(-r, 0.55f);
	d.lineTo(r, 0.55f);
	d.addCentredArc(0, 0.55f, r, 3.1f, 0, kPi / 2, kPi * 1.5f, false);
	d.closeSubPath();
	const auto t = juce::AffineTransform::rotation(rot).translated(c);
	d.applyTransform(t);
	shadowed(g, d, 2.2f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4c52), c.x - r, c.y - r, juce::Colour(0xff141518), c.x + r, c.y + r, false));
	g.fillPath(d);
	juce::Path flat;
	flat.addRectangle(-r * 0.92f, 0.1f, r * 1.84f, 0.45f);
	flat.applyTransform(t);
	g.setColour(juce::Colour(0xff5d6067));
	g.fillPath(flat);
}

// The pads' long axis and spread across it: a DIP's two rows, or a single row.
struct Rows {
	juce::Point<float> c, along, across;
	float length = 0, gap = 0;
};
Rows rowsOf(const std::vector<juce::Point<float>> &pads)
{
	Rows r;
	for (const auto &q : pads)
		r.c += q;
	r.c /= float(pads.size());
	float sxx = 0, syy = 0, sxy = 0;
	for (const auto &q : pads) {
		const auto d = q - r.c;
		sxx += d.x * d.x, syy += d.y * d.y, sxy += d.x * d.y;
	}
	const float ang = 0.5f * std::atan2(2 * sxy, sxx - syy);
	r.along = {std::cos(ang), std::sin(ang)};
	r.across = {-r.along.y, r.along.x};
	float lo = 1e9f, hi = -1e9f, alo = 1e9f, ahi = -1e9f;
	for (const auto &q : pads) {
		const auto d = q - r.c;
		const float u = d.x * r.along.x + d.y * r.along.y, v = d.x * r.across.x + d.y * r.across.y;
		lo = std::min(lo, u), hi = std::max(hi, u), alo = std::min(alo, v), ahi = std::max(ahi, v);
	}
	r.length = hi - lo;
	r.gap = ahi - alo;
	r.c += r.along * ((lo + hi) / 2) + r.across * ((alo + ahi) / 2);
	return r;
}

void drawIc(juce::Graphics &g, const Part &p)
{
	const auto rw = rowsOf(p.pads);
	const bool single = rw.gap < 3.0f || p.kind == Kind::Ra;
	const float len = rw.length + 2.4f;
	const float wid = single ? 3.0f : rw.gap > 14 ? rw.gap - 1.8f : std::max(5.0f, rw.gap - 1.4f);
	const auto t = juce::AffineTransform::rotation(std::atan2(rw.along.y, rw.along.x)).translated(rw.c);
	if (!single)
		for (const auto &q : p.pads) {
			const auto d = q - rw.c;
			const float v = d.x * rw.across.x + d.y * rw.across.y;
			const auto edge = rw.c + rw.along * (d.x * rw.along.x + d.y * rw.along.y) + rw.across * (v > 0 ? wid / 2 : -wid / 2);
			lead(g, edge, q, 0.45f);
		}
	juce::Path shape;
	shape.addRoundedRectangle(-len / 2, -wid / 2, len, wid, single ? 0.25f : 0.35f);
	shape.applyTransform(t);
	shadowed(g, shape, single ? 3.0f : 1.8f);
	const auto bb = shape.getBounds();
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff35373c), bb.getX(), bb.getY(), juce::Colour(0xff17181b), bb.getRight(), bb.getBottom(), false));
	g.fillPath(shape);
	g.setColour(juce::Colour(0x22ffffff));
	g.strokePath(shape, juce::PathStrokeType(0.18f));
	if (!single) {
		// pin 1's notch, at pin 1's end
		float u1 = -len / 2;
		if (p.pin1) {
			const auto d = p.pads[0] - rw.c;
			u1 = (d.x * rw.along.x + d.y * rw.along.y) < 0 ? -len / 2 : len / 2;
		}
		const auto n = rw.c + rw.along * u1;
		g.setColour(juce::Colour(0xff0d0e10));
		g.fillEllipse(juce::Rectangle<float>(1.6f, 1.6f).withCentre(n));
	}
	const auto mark = p.value.retainCharacters("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-");
	if (mark.isNotEmpty() && mark != "?") {
		juce::Graphics::ScopedSaveState s(g);
		float ang = std::atan2(rw.along.y, rw.along.x);
		if (ang > kPi / 2 || ang < -kPi / 2)
			ang += kPi; // reads left to right, or bottom to top
		g.addTransform(juce::AffineTransform::rotation(ang).translated(rw.c));
		juce::Font f(juce::FontOptions("Helvetica Neue", std::min(1.9f, wid * 0.42f), juce::Font::plain));
		const float avail = len - 2.0f, w = juce::GlyphArrangement::getStringWidth(f, mark);
		if (w > avail)
			f.setHorizontalScale(avail / w);
		g.setFont(f);
		g.setColour(juce::Colour(0xffb9bcc1));
		g.drawText(mark, juce::Rectangle<float>(len, 2.6f).withCentre({}), juce::Justification::centred, false);
	}
}

void drawConnector(juce::Graphics &g, const Part &p)
{
	const auto rw = rowsOf(p.pads);
	const float len = rw.length + 2.5f, wid = std::max(5.0f, rw.gap + 4.0f);
	juce::Path shape;
	shape.addRoundedRectangle(-len / 2, -wid / 2, len, wid, 0.4f);
	shape.applyTransform(juce::AffineTransform::rotation(std::atan2(rw.along.y, rw.along.x)).translated(rw.c));
	shadowed(g, shape, 2.5f);
	const auto bb = shape.getBounds();
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff2ede0), bb.getX(), bb.getY(), juce::Colour(0xffb7ad97), bb.getRight(), bb.getBottom(), false));
	g.fillPath(shape);
	g.setColour(juce::Colour(0xff8d8473));
	for (const auto &q : p.pads)
		g.fillEllipse(juce::Rectangle<float>(0.9f, 0.9f).withCentre(q));
}

// A board-mounted socket from above (a 1/4" or 3.5 mm jack, a DIN socket, the DC jack): its black
// body over its pins, its mouth at the board's rear edge (y 0).
void drawSocket(juce::Graphics &g, const Part &p, float rearY)
{
	auto c = centreOf(p);
	const float w = p.kind == Kind::Din ? 21.0f : p.kind == Kind::Dc ? 9.0f : 12.0f;
	const float depth = p.kind == Kind::Din ? 20.0f : p.kind == Kind::Dc ? 14.0f : 20.0f;
	float top = rearY - 1.0f, bottom = top + depth;
	for (const auto &q : p.pads)
		bottom = std::max(bottom, q.y + 1.5f);
	juce::Path body;
	body.addRoundedRectangle(c.x - w / 2, top, w, bottom - top, 1.0f);
	shadowed(g, body, 4.0f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3c41), c.x - w / 2, top, juce::Colour(0xff141518), c.x + w / 2, bottom, false));
	g.fillPath(body);
	g.setColour(juce::Colour(0x18ffffff));
	g.strokePath(body, juce::PathStrokeType(0.2f));
}

// The ceramic resonator: a small moulded block on its two (or three) leads.
void drawResonator(juce::Graphics &g, const Part &p)
{
	const auto a = p.pads.front(), b = p.pads.back();
	const auto m = (a + b) * 0.5f, dir = (b - a) / std::max(1e-3f, a.getDistanceFrom(b));
	juce::Path body;
	body.addRoundedRectangle(-4.2f, -1.8f, 8.4f, 3.6f, 1.1f);
	body.applyTransform(juce::AffineTransform::rotation(std::atan2(dir.y, dir.x)).translated(m));
	shadowed(g, body, 2.5f);
	g.setGradientFill(across(juce::Colour(0xffd28a3a), m - dir, m + dir, 1.8f));
	g.fillPath(body);
}

void drawSwitch(juce::Graphics &g, const Part &p)
{
	const auto rw = rowsOf(p.pads);
	juce::Path body;
	body.addRoundedRectangle(juce::Rectangle<float>(rw.length + 4.0f, rw.gap + 6.0f).withCentre(rw.c), 0.6f);
	shadowed(g, body, 3.0f);
	g.setColour(juce::Colour(0xff26282c));
	g.fillPath(body);
}

void drawCoil(juce::Graphics &g, const Part &p)
{
	const auto c = centreOf(p);
	juce::Path body;
	body.addEllipse(c.x - 2.4f, c.y - 2.4f, 4.8f, 4.8f);
	shadowed(g, body, 2.5f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4f5a3e), c.x - 2, c.y - 2, juce::Colour(0xff1f2419), c.x + 2.4f, c.y + 2.4f, true));
	g.fillPath(body);
}

// A trimmer from above: its body and the rotor with its cross slot (the 303's, the 909's).
void drawTrimmerAt(juce::Graphics &g, juce::Point<float> c, float r, float v)
{
	const float a = juce::degreesToRadians(-135.0f + 270.0f * v);
	juce::Path body;
	body.addEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	g.setColour(juce::Colours::black.withAlpha(0.32f));
	g.fillEllipse(c.x - r + r * 0.12f, c.y - r + r * 0.25f, 2 * r, 2 * r);
	const juce::Colour base(0xffefebe1);
	g.setGradientFill(juce::ColourGradient(base.brighter(0.35f), c.x - r * 0.5f, c.y - r * 0.6f, base.darker(0.35f), c.x + r, c.y + r, true));
	g.fillPath(body);
	g.setColour(base.darker(0.5f).withAlpha(0.6f));
	g.strokePath(body, juce::PathStrokeType(r * 0.05f));
	const auto t = juce::AffineTransform::rotation(a).translated(c);
	const float s = r * 0.62f;
	juce::Path boss;
	boss.addRoundedRectangle(-s, -s, 2 * s, 2 * s, s * 0.22f);
	boss.applyTransform(t);
	g.setColour(base.darker(0.45f).withAlpha(0.5f));
	g.fillPath(boss, juce::AffineTransform::translation(r * 0.06f, r * 0.1f));
	g.setGradientFill(juce::ColourGradient(base.brighter(0.5f), c.x - s, c.y - s, base.darker(0.15f), c.x + s, c.y + s, false));
	g.fillPath(boss);
	for (int k = 0; k < 2; ++k) {
		juce::Path arm;
		const float lw = s * (k == 0 ? 0.95f : 0.8f), hw = s * 0.17f;
		arm.addRoundedRectangle(-hw, -lw, 2 * hw, 2 * lw, hw * 0.6f);
		arm.applyTransform(juce::AffineTransform::rotation(float(k) * kPi / 2).followedBy(t));
		g.setColour(juce::Colour(0xff9b968a));
		g.fillPath(arm);
	}
}

// A trimmer turns about the middle of its three pins.
juce::Point<float> trimCentre(const Part &p) { return centreOf(p); }

// Where a part's designator goes: past an IC's or connector's pin-1 end, above a part lying across
// the view, left of one standing up it, on the flat side of a transistor, above a can.
std::pair<juce::Rectangle<float>, juce::Justification> designatorBox(const Part &p)
{
	const auto c = centreOf(p);
	const float h = 1.6f, w = 12.0f;
	auto beside = [&](juce::Point<float> axis, float halfLen, float halfWid) -> std::pair<juce::Rectangle<float>, juce::Justification> {
		if (std::abs(axis.x) >= std::abs(axis.y))
			return {juce::Rectangle<float>(w, h).withCentre(c + juce::Point<float>(0, -halfWid - 0.95f)), juce::Justification::centred};
		juce::ignoreUnused(halfLen);
		return {juce::Rectangle<float>(c.x - halfWid - 0.5f - w, c.y - h / 2, w, h), juce::Justification::centredRight};
	};
	switch (p.kind) {
	case Kind::Ic: case Kind::Ra: case Kind::Cn: {
		const auto rw = rowsOf(p.pads);
		const float len = rw.length + 2.4f;
		auto end = rw.along;
		if (p.pin1 && (p.pads[0] - rw.c).getDotProduct(rw.along) > 0)
			end = -end;
		if (!p.pin1 && (std::abs(end.x) >= std::abs(end.y) ? end.x > 0 : end.y > 0))
			end = -end; // left or top end
		const auto at = rw.c + end * (len / 2);
		if (std::abs(end.x) >= std::abs(end.y))
			return end.x < 0 ? std::pair{juce::Rectangle<float>(at.x - 0.6f - w, at.y - h / 2, w, h), juce::Justification::centredRight}
			                 : std::pair{juce::Rectangle<float>(at.x + 0.6f, at.y - h / 2, w, h), juce::Justification::centredLeft};
		return {juce::Rectangle<float>(w, h).withCentre(at + juce::Point<float>(0, end.y < 0 ? -1.0f : 1.0f)), juce::Justification::centred};
	}
	case Kind::Q: {
		const auto line = p.pads.size() >= 2 ? p.pads.back() - p.pads.front() : juce::Point<float>(1, 0);
		const float rot = std::atan2(line.y, line.x);
		const auto flat = juce::Point<float>(0, -1.75f).rotatedAboutOrigin(rot);
		return {juce::Rectangle<float>(w, h).withCentre(c + flat), juce::Justification::centred};
	}
	case Kind::CElec: {
		const double f = valueOf(p.value);
		const float r = (f >= 1e-3 ? 12.5f : f >= 4.7e-4 ? 10.0f : f >= 1e-4 ? 8.0f : f >= 3.3e-5 ? 6.3f : 5.0f) / 2;
		return {juce::Rectangle<float>(w, h).withCentre(c + juce::Point<float>(0, -r - 0.9f)), juce::Justification::centred};
	}
	case Kind::Jack: case Kind::Din: case Kind::Dc: case Kind::Sw: case Kind::L:
		return {juce::Rectangle<float>(w, h).withCentre(c), juce::Justification::centred};
	case Kind::R: case Kind::C: case Kind::CFilm: case Kind::CTant: case Kind::D: case Kind::Led: case Kind::Tm: case Kind::Vr: case Kind::X: case Kind::Other: {
		if (p.pads.size() < 2)
			return {juce::Rectangle<float>(w, h).withCentre(c + juce::Point<float>(0, -2.0f)), juce::Justification::centred};
		const auto axis = p.pads[1] - p.pads[0];
		const float d = axis.getDistanceFromOrigin();
		const bool standing = p.kind == Kind::R ? d < 6.2f : (p.kind == Kind::D || p.kind == Kind::Led) ? d < 5.2f : false;
		const float hw = standing ? 1.3f : p.kind == Kind::R ? 1.25f : p.kind == Kind::D || p.kind == Kind::Led ? 0.9f
		                 : p.kind == Kind::CTant ? 1.8f : p.kind == Kind::C && valueOf(p.value) > 0 && valueOf(p.value) < 1e-8 ? 1.0f : 1.6f;
		return beside(axis, d / 2, hw);
	}
	}
}

// The still picture: the board, its copper through it, every part but the trimmers.
void renderBoard(juce::Graphics &g, const juce::AffineTransform &t)
{
	g.fillAll(juce::Colour(0xff15171a));
	const auto &b = board();
	const bool detail = std::sqrt(std::abs(t.getDeterminant())) > 5.0f; // px per mm: designators when legible
	juce::Graphics::ScopedSaveState s(g);
	g.addTransform(t);
	for (int k = 3; k >= 1; --k) {
		g.setColour(juce::Colours::black.withAlpha(0.14f));
		g.fillPath(b.outline, juce::AffineTransform::translation(0.5f * float(k), 0.9f * float(k)));
	}
	g.setColour(kMask);
	g.fillPath(b.outline);
	{
		juce::Graphics::ScopedSaveState c(g);
		g.reduceClipRegion(b.outline);
		g.setColour(kCopperThrough);
		g.fillPath(b.lands);
		for (int k = 0; k < 3; ++k)
			g.strokePath(b.tracks[k], juce::PathStrokeType(kTrackWidths[k], juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	}
	g.setColour(kMaskEdge);
	g.strokePath(b.outline, juce::PathStrokeType(0.5f));
	g.setColour(kSilk.withAlpha(0.8f));
	g.setFont(sans(2.6f, true));
	g.drawText(b.name + "  " + b.number, juce::Rectangle<float>(b.box.getRight() - 84, b.box.getBottom() - 6.5f, 80, 4), juce::Justification::centredRight, false);
	// the parts, flat ones first so the tall ones' shadows fall on them
	auto pass = [&](auto pred) {
		for (const auto &p : b.parts)
			if (pred(p.kind))
				switch (p.kind) {
				case Kind::R: if (p.pads.size() >= 2) drawResistor(g, p); break;
				case Kind::D: case Kind::Led: if (p.pads.size() >= 2) drawDiode(g, p); break;
				case Kind::C: case Kind::CFilm: case Kind::CTant: case Kind::CElec: drawCapacitor(g, p); break;
				case Kind::Q: drawTransistor(g, p); break;
				case Kind::Ic: case Kind::Ra: if (p.pads.size() >= 3) drawIc(g, p); break;
				case Kind::Cn: if (p.pads.size() >= 2) drawConnector(g, p); break;
				case Kind::Jack: case Kind::Din: case Kind::Dc: drawSocket(g, p, b.box.getY()); break;
				case Kind::X: if (p.pads.size() >= 2) drawResonator(g, p); break;
				case Kind::Sw: if (p.pads.size() >= 2) drawSwitch(g, p); break;
				case Kind::L: drawCoil(g, p); break;
				case Kind::Tm: case Kind::Vr: case Kind::Other: break; // the trimmers are drawn live
				}
	};
	pass([](Kind k) { return k == Kind::R || k == Kind::D || k == Kind::Led || k == Kind::L; });
	pass([](Kind k) { return k == Kind::Ic || k == Kind::Ra || k == Kind::Cn || k == Kind::X || k == Kind::Sw; });
	pass([](Kind k) { return k == Kind::C || k == Kind::CFilm || k == Kind::CTant || k == Kind::CElec || k == Kind::Q; });
	pass([](Kind k) { return k == Kind::Jack || k == Kind::Din || k == Kind::Dc; });
	if (detail) {
		// the designators, beside each part (off its body, as a silkscreen puts them)
		g.setFont(sans(1.35f, true));
		g.setColour(kSilk.withAlpha(0.85f));
		for (const auto &p : b.parts) {
			if (p.kind == Kind::Tm)
				continue;
			const auto [box, just] = designatorBox(p);
			g.drawText(p.ref, box, just, false);
		}
	}
}

} // namespace

// ====================================================================== geometry

juce::AffineTransform HardwareView::boardToView(float zoom, juce::Point<float> pan) const
{
	return juce::AffineTransform::translation(-content().getPosition()).scaled(fit() * zoom).translated(origin() + pan);
}

void HardwareView::clampPan()
{
	const float w = content().getWidth() * fit() * m_zoom, h = content().getHeight() * fit() * m_zoom;
	auto clampAxis = [](float pan, float start, float size, float view) {
		if (size <= view)
			return view / 2 - size / 2 - start;
		return juce::jlimit(view - size - start - 12, -start + 12, pan);
	};
	m_pan.x = clampAxis(m_pan.x, origin().x, w, kCanvasW);
	m_pan.y = clampAxis(m_pan.y, origin().y, h, kCanvasH);
}

void HardwareView::zoomBoard(float factor, juce::Point<float> about)
{
	const float z = juce::jlimit(1.0f, kMaxZoom, m_zoom * factor);
	if (std::abs(z - m_zoom) < 1e-6f)
		return;
	const auto mm = about.transformedBy(boardToView(m_zoom, m_pan).inverted());
	m_zoom = z;
	m_pan += about - mm.transformedBy(boardToView(m_zoom, m_pan));
	clampPan();
	m_viewChangedAt = juce::Time::getMillisecondCounter();
	repaint();
}

void HardwareView::wholeBoard()
{
	m_zoom = 1;
	m_pan = {};
	clampPan();
	m_viewChangedAt = 0;
	repaint();
}

bool HardwareView::onBoardCanvas(juce::Point<float> p) const { return m_service && p.x < kCanvasW && p.y < kCanvasH; }

juce::Point<float> HardwareView::boardTrimCentreForTests(int i) const
{
	const auto *tm = partNamed(kTrims[i].board);
	return tm == nullptr ? juce::Point<float>() : trimCentre(*tm).transformedBy(boardToView(m_zoom, m_pan));
}

int HardwareView::boardTrimAt(juce::Point<float> p) const
{
	const auto t = boardToView(m_zoom, m_pan);
	const float r = std::max(9.0f, 4.0f * fit() * m_zoom);
	for (int i = 0; i < 3; ++i)
		if (const auto *tm = partNamed(kTrims[i].board); tm != nullptr && trimCentre(*tm).transformedBy(t).getDistanceFrom(p) <= r)
			return i;
	return -1;
}

std::vector<HardwareView::ServiceItem> HardwareView::serviceItems() const
{
	auto &ps = m_proc.params();
	std::vector<ServiceItem> v;
	for (int i = 0; i < 3; ++i)
		v.push_back({kTrims[i].id, juce::String(kTrims[i].ref) + " " + kTrims[i].what, trackOf(rowOf(kTrimCase, i)).expanded(10, 14),
		             ps.getParameter(kTrims[i].id)});
	v.push_back({TR707Processor::kResonatorId, "X2 resonator", trackOf(rowOf(kPartsCase, 0)).expanded(10, 14), ps.getParameter(TR707Processor::kResonatorId)});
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

juce::Rectangle<int> HardwareView::readingArea() { return kReadCase.getSmallestIntegerContainer(); }

// ====================================================================== paint

void HardwareView::paintService(juce::Graphics &g)
{
	const float phys = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
	const bool settled = juce::Time::getMillisecondCounter() - m_viewChangedAt >= 150 && m_drag != Hit::Pan;
	if (!m_boardBase.isValid() || std::abs(phys - m_boardBaseScale) > 0.01f) {
		m_boardBaseScale = phys;
		m_boardBase = juce::Image(juce::Image::RGB, juce::roundToInt(kCanvasW * phys), juce::roundToInt(kCanvasH * phys), true);
		juce::Graphics bg(m_boardBase);
		renderBoard(bg, boardToView(1, {}).scaled(phys));
		m_detailZoom = 0;
	}
	{
		juce::Graphics::ScopedSaveState s(g);
		g.reduceClipRegion(juce::Rectangle<int>(0, 0, int(kCanvasW), int(kCanvasH)));
		if (m_zoom > 1.001f && settled && (std::abs(m_detailZoom - m_zoom) > 1e-6f || m_detailPan.getDistanceFrom(m_pan) > 1e-3f || std::abs(m_detailScale - phys) > 0.01f)) {
			m_detailZoom = m_zoom;
			m_detailPan = m_pan;
			m_detailScale = phys;
			m_boardDetail = juce::Image(juce::Image::RGB, juce::roundToInt(kCanvasW * phys), juce::roundToInt(kCanvasH * phys), true);
			juce::Graphics dg(m_boardDetail);
			renderBoard(dg, boardToView(m_zoom, m_pan).scaled(phys));
		}
		if (m_zoom > 1.001f && std::abs(m_detailZoom - m_zoom) < 1e-6f && m_detailPan.getDistanceFrom(m_pan) < 1e-3f && m_boardDetail.isValid()) {
			g.drawImage(m_boardDetail, juce::Rectangle<float>(0, 0, kCanvasW, kCanvasH));
		} else {
			g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
			g.drawImageTransformed(m_boardBase, juce::AffineTransform::scale(1 / phys).translated(-origin()).scaled(m_zoom).translated(origin() + m_pan));
		}
		// what moves: the trimmers' rotors; a ring round the part the mouse is on (here or in the
		// drawer), and each trimmer's and X2's name in view px, legible at any zoom
		const auto t = boardToView(m_zoom, m_pan);
		const int hotTrim = m_drag == Hit::BoardTrim ? m_dragIndex : m_hover == Hit::BoardTrim ? m_hoverIndex : -1;
		const int hotRow = m_drag == Hit::Service ? m_dragIndex : m_hover == Hit::Service ? m_hoverIndex : -1;
		const auto items = serviceItems();
		auto tag = [&](juce::Point<float> at, const juce::String &text, bool hot) {
			g.setFont(fonts::mono(10.5f, 2));
			const float w = float(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text)) + 10;
			const juce::Rectangle<float> r(at.x - w / 2, at.y, w, 16);
			g.setColour(juce::Colour(0xdd15171a));
			g.fillRoundedRectangle(r, 3);
			g.setColour(hot ? kOrange : kCardText);
			g.drawText(text, r, juce::Justification::centred, false);
		};
		for (int i = 0; i < 3; ++i) {
			const auto *tm = partNamed(kTrims[i].board);
			if (tm == nullptr)
				continue;
			const bool hot = hotTrim == i || hotRow == i;
			const auto c = trimCentre(*tm);
			{
				juce::Graphics::ScopedSaveState e(g);
				g.addTransform(t);
				drawTrimmerAt(g, c, 3.2f, items[size_t(i)].param != nullptr ? items[size_t(i)].param->getValue() : 0.5f);
				if (hot) {
					g.setColour(kOrange);
					g.drawEllipse(c.x - 4.6f, c.y - 4.6f, 9.2f, 9.2f, 0.6f);
				}
			}
			const auto v = c.transformedBy(t);
			tag(v + juce::Point<float>(0, std::max(10.0f, 4.4f * fit() * m_zoom)), kTrims[i].ref, hot);
		}
		if (const auto *x2 = partNamed("X2")) {
			const bool hot = hotRow == 3;
			const auto c = centreOf(*x2);
			if (hot) {
				juce::Graphics::ScopedSaveState e(g);
				g.addTransform(t);
				g.setColour(kOrange);
				g.drawEllipse(c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f, 0.6f);
			}
			tag(c.transformedBy(t) + juce::Point<float>(0, std::max(10.0f, 3.4f * fit() * m_zoom)), "X2", hot);
		}
		g.setFont(fonts::mono(10.0f));
		g.setColour(kDim);
		g.drawText("VOICING BOARD, component side (service notes p.14)   wheel: zoom   drag: move   double-click: whole board",
		           juce::Rectangle<float>(12, kCanvasH - 22, kCanvasW - 24, 16), juce::Justification::centredLeft, false);
	}
	paintServiceDrawer(g);
}

void HardwareView::paintServiceDrawer(juce::Graphics &g)
{
	g.setColour(juce::Colour(0xff15171a));
	g.fillRect(juce::Rectangle<float>(kDrawerX, 0, kDrawerW, float(kPanelHeight)));
	g.setColour(juce::Colour(0xff23262c));
	g.fillRect(juce::Rectangle<float>(kDrawerX, 0, 1, float(kPanelHeight)));
	const auto items = serviceItems();
	const int hot = m_drag == Hit::Service || m_drag == Hit::BoardTrim ? m_dragIndex : m_hover == Hit::Service || m_hover == Hit::BoardTrim ? m_hoverIndex : -1;
	auto card = [&](juce::Rectangle<float> c, const juce::String &title, const juce::String &right) {
		g.setColour(juce::Colour(0xff1d2026));
		g.fillRoundedRectangle(c, 7);
		g.setColour(juce::Colour(0xff2a2f37));
		g.drawRoundedRectangle(c.reduced(0.5f), 7, 1);
		g.setFont(fonts::mono(10.5f, 2));
		g.setColour(kCardText);
		g.drawText(title, juce::Rectangle<float>(c.getX() + 14, c.getY() + 6, 160, 18), juce::Justification::centredLeft);
		g.setFont(fonts::mono(10.0f));
		g.setColour(kDim);
		g.drawText(right, juce::Rectangle<float>(c.getX() + 14, c.getY() + 6, c.getWidth() - 28, 18), juce::Justification::centredRight);
	};
	// a row: the part, what it sets, its setting, its track with the procedure's (or the printed
	// part's) tick
	auto row = [&](juce::Rectangle<float> r, const juce::String &ref, const juce::String &what, const ServiceItem &it, float factory, bool isHot) {
		g.setColour(isHot ? juce::Colour(0xff2b2620) : juce::Colour(0xff21252b));
		g.fillRoundedRectangle(r, 5);
		if (isHot) {
			g.setColour(kOrange.withAlpha(0.7f));
			g.drawRoundedRectangle(r.reduced(0.5f), 5, 1);
		}
		const float v = it.param != nullptr ? it.param->getValue() : 0.0f;
		const bool atFactory = std::abs(v - factory) < 1e-4f;
		const float y1 = r.getY() + 6;
		g.setColour(atFactory ? kInSpec : kOrange);
		g.fillEllipse(r.getX() + 11, y1 + 5, 7, 7);
		g.setFont(fonts::mono(11.5f, 2));
		g.setColour(juce::Colour(0xffeef1f5));
		g.drawText(ref, juce::Rectangle<float>(r.getX() + 24, y1, 60, 17), juce::Justification::centredLeft);
		g.setFont(fonts::mono(10.5f));
		g.setColour(juce::Colour(0xff8f98a5));
		g.drawText(what, juce::Rectangle<float>(r.getX() + 24, y1 + 16, r.getWidth() - 40, 14), juce::Justification::centredLeft);
		g.setFont(fonts::mono(11.0f, 1));
		g.setColour(atFactory ? juce::Colour(0xffe9ecf1) : juce::Colour(0xffffb866));
		g.drawText(it.param != nullptr ? it.param->getCurrentValueAsText() : juce::String(), juce::Rectangle<float>(r.getRight() - 120, y1, 112, 17),
		           juce::Justification::centredRight);
		const auto track = trackOf(r);
		g.setColour(juce::Colour(0xff3a414c));
		g.fillRoundedRectangle(track, 2);
		g.setColour(kCardText);
		const float fx = track.getX() + factory * track.getWidth();
		g.drawLine(fx, track.getY() - 5, fx, track.getBottom() + 5, 1.2f);
		// the knob on the track: a trimmer's rotor, as on the board
		const juce::Point<float> c(track.getX() + v * track.getWidth(), track.getCentreY());
		if (isHot) {
			g.setColour(kOrange);
			g.fillEllipse(c.x - 9.5f, c.y - 9.5f, 19, 19);
		}
		drawTrimmerAt(g, c, 8.0f, v);
	};

	card(kTrimCase, "TRIMMERS", "voicing board   SN p.7-8");
	for (int i = 0; i < 3; ++i)
		row(rowOf(kTrimCase, i), kTrims[i].ref, juce::String(kTrims[i].what) + "   " + kTrims[i].part, items[size_t(i)], float(kTrims[i].factory), hot == i);

	card(kPartsCase, "PARTS", "tick: as printed");
	{
		const auto &it = items[3];
		const float printed = it.param != nullptr ? it.param->convertTo0to1(float(TR707Processor::kResonatorDefault)) : 0.5f;
		row(rowOf(kPartsCase, 0), "X2", juce::String(juce::CharPointer_UTF8("CSA1.6MK, \xc2\xb1" "0.5 %: every pitch")), it, printed, hot == 3);
	}

	// what the procedure reads: the LCD's TEMPO window
	card(kReadCase, "READING", "the LCD's TEMPO window");
	{
		juce::String digits;
		for (int i = 0; i < 3; ++i)
			digits += juce::String::charToString(juce::juce_wchar(sevenSegChar(m_display.lcd.digits[i])));
		const bool on = m_proc.powered() && !m_proc.voiceMode() && m_display.lcdOn;
		const juce::Rectangle<float> win(kReadCase.getX() + 14, kReadCase.getY() + 32, kReadCase.getWidth() - 28, 56);
		g.setColour(juce::Colour(0xffb3b8b6));
		g.fillRoundedRectangle(win, 4);
		g.setColour(juce::Colour(0xff141412));
		g.setFont(fonts::mono(40.0f, 2));
		g.drawText(on ? digits : juce::String(), win.reduced(12, 0), juce::Justification::centredRight);
		g.setFont(fonts::mono(11.0f, 1));
		const bool tempo = m_display.lcd.text[0], measure = m_display.lcd.text[1];
		g.drawText(on && tempo ? "TEMPO" : on && measure ? "MEASURE" : "", win.reduced(10, 6), juce::Justification::topLeft);
	}

	// the procedure (service notes p.7-p.8)
	card(kHowCase, "PROCEDURE", "SN p.7-8");
	{
		const auto text = kHowCase.reduced(14, 0).withTrimmedTop(30).withTrimmedBottom(26);
		g.setFont(fonts::mono(10.0f));
		g.setColour(juce::Colour(0xffaab2bd));
		g.drawFittedText("TEMPO CLOCK (TM-1). On the front, turn TEMPO fully to FAST; then set TM-1 so the reading is 250 "
		                 "(at SLOW it then reads 38).\n\n"
		                 "TEST MODE. On the front, hold CLEAR and INSTRUMENT (right-click each) and switch POWER off and on "
		                 "(REAR). ENTER steps to TEST 3, where ACCENT's place reads 1 to 16. Switching off leaves it.\n\n"
		                 "ACCENT (TM-2, TM-3). ACCENT at MIN: set TM-2 where the reading changes between 1 and 2. "
		                 "ACCENT at MAX: set TM-3 where it changes between 15 and 16. The two act on each other: repeat.",
		                 text.toNearestInt(), juce::Justification::topLeft, 30, 1.0f);
		g.setColour(kDim);
		g.drawText("double-click a trimmer: back to factory", juce::Rectangle<float>(text.getX(), kHowCase.getBottom() - 24, text.getWidth(), 16),
		           juce::Justification::centredLeft, false);
	}
}

} // namespace tr707
