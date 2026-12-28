#include "HardwareView.h"
#include "Fonts.h"
#include "PanelData.h"

#include <La2aFonts.h>

#include <cmath>
#include <tuple>

namespace la2a {

using namespace la2apanel;

namespace {
constexpr float kPi = juce::MathConstants<float>::pi;

juce::Colour col(unsigned argb) { return juce::Colour(argb); }
float rad(float deg) { return deg * kPi / 180.0f; }
juce::Point<float> polar(Pt c, float r, float deg) { return {c.x + r * std::sin(rad(deg)), c.y - r * std::cos(rad(deg))}; }
juce::Rectangle<float> box(const Rect &r) { return {r.x0, r.y0, r.w(), r.h()}; }

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) {
		return fonts::mono(size, weight == 2 ? fonts::Weight::SemiBold : weight == 1 ? fonts::Weight::Medium : fonts::Weight::Regular);
	};
	return m;
}

// The print's geometric sans, stood in for by URW Gothic: Demi for the panel's legends, the knobs'
// numbers and the rear's print (their strokes 0.18 of the capitals' height), Book for the meter's
// face (fonts/README.md).
juce::Typeface::Ptr legendFace()
{
	static const auto face = juce::Typeface::createSystemTypefaceFor(La2aFonts::URWGothicBook_ttf, size_t(La2aFonts::URWGothicBook_ttfSize));
	return face;
}
juce::Typeface::Ptr demiFace()
{
	static const auto face = juce::Typeface::createSystemTypefaceFor(La2aFonts::URWGothicDemi_ttf, size_t(La2aFonts::URWGothicDemi_ttfSize));
	return face;
}

// Text whose letters fill a measured ink box.
void drawInk(juce::Graphics &g, const juce::String &text, const Rect &ink, juce::Typeface::Ptr face = legendFace())
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(juce::Font(juce::FontOptions(face).withHeight(10.0f)), text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto b = p.getBounds();
	p.applyTransform(juce::AffineTransform::fromTargetPoints(b.getTopLeft(), {ink.x0, ink.y0}, b.getTopRight(), {ink.x1, ink.y0},
	                                                         b.getBottomLeft(), {ink.x0, ink.y1}));
	g.fillPath(p);
}

// Text centred on a point at a cap height (the scales' numbers).
void drawCentred(juce::Graphics &g, const juce::String &text, juce::Point<float> c, float capH, juce::Typeface::Ptr face = legendFace())
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(juce::Font(juce::FontOptions(face).withHeight(10.0f)), text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto b = p.getBounds();
	const float s = capH / b.getHeight();
	p.applyTransform(juce::AffineTransform::translation(-b.getCentreX(), -b.getCentreY()).scaled(s).translated(c.x, c.y));
	g.fillPath(p);
}

void drawMark(juce::Graphics &g, const lemus::Artwork &art, const char *id, juce::Rectangle<float> place, juce::Colour ink)
{
	const auto *m = art.find(id);
	if (m == nullptr)
		return;
	if (m->picture != nullptr) {
		m->picture->drawWithin(g, place);
		return;
	}
	auto p = m->outline;
	p.applyTransform(p.getTransformToScaleToFit(place, true));
	g.setColour(ink);
	g.fillPath(p);
}

void drawScrew(juce::Graphics &g, Pt c, float d, bool phillips)
{
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe6e6e6), c.x - d / 2, c.y - d / 2, juce::Colour(0xff8c8c8c), c.x + d / 2, c.y + d / 2, false));
	g.fillEllipse(juce::Rectangle<float>(d, d).withCentre({c.x, c.y}));
	g.setColour(juce::Colour(0xff5a5a5a));
	g.drawEllipse(juce::Rectangle<float>(d, d).withCentre({c.x, c.y}), 0.2f);
	g.setColour(juce::Colour(0xff3a3a3a));
	g.drawLine(c.x - d * 0.32f, c.y, c.x + d * 0.32f, c.y, d * 0.1f);
	if (phillips)
		g.drawLine(c.x, c.y - d * 0.32f, c.x, c.y + d * 0.32f, d * 0.1f);
}

const char *const kKnobNames[2] = {"GAIN", "PEAK REDUCTION"};
const char *const kMeterNames[3] = {"OUTPUT +10", "GAIN REDUCTION", "OUTPUT +4"};
// INPUT's label is short: its value ("-12.0 dB") gets the room (the RAT's).
constexpr float kInputLabelWidth = 52.0f;
// The rear is flat (no lighting): a screw is a disc, its rim and its slot or cross.
void drawFlatScrew(juce::Graphics &g, Pt c, float d, bool phillips, float slotDeg = 0)
{
	const auto b = juce::Rectangle<float>(d, d).withCentre({c.x, c.y});
	g.setColour(juce::Colour(0xffa9a9a7));
	g.fillEllipse(b);
	g.setColour(juce::Colour(0xff6a6a68));
	g.drawEllipse(b, 0.2f);
	g.setColour(juce::Colour(0xff3c3c3a));
	g.drawLine(juce::Line<float>(polar(c, d * 0.34f, slotDeg - 90), polar(c, d * 0.34f, slotDeg + 90)), d * 0.12f);
	if (phillips)
		g.drawLine(juce::Line<float>(polar(c, d * 0.34f, slotDeg), polar(c, d * 0.34f, slotDeg + 180)), d * 0.12f);
}

juce::Path hexagon(Pt c, float acrossCorners, float rotDeg = 0)
{
	juce::Path p;
	for (int k = 0; k < 6; ++k) {
		const auto v = polar(c, acrossCorners / 2, rotDeg + 60.0f * float(k));
		if (k == 0)
			p.startNewSubPath(v);
		else
			p.lineTo(v);
	}
	p.closeSubPath();
	return p;
}

// The rear's controls' angle: the screwdriver pots turn 270 degrees; R37 is flat fully clockwise.
float potDeg(float v) { return -kPotTurnDeg + 2 * kPotTurnDeg * v; }
} // namespace

HardwareView::HardwareView(La2aProcessor &p) : m_proc(p)
{
	setWantsKeyboardFocus(true);
	m_barInput = m_bar.add(lemus::panel::Bar::kSlider, "INPUT: gain in front of the unit, to hit it harder or softer (0 dBFS is +18 dBu at its jacks). "
	                                                   "Drag or scroll; double-click: 0 dB");
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: R37 and R3 (drag), the STEREO terminal TB2-6 and the COMP / LIM switch (click)");
	startTimerHz(30);
}

HardwareView::~HardwareView() = default;

float HardwareView::paramValue(const char *id) const
{
	auto *p = m_proc.params().getParameter(id);
	return p ? p->getValue() : 0.0f;
}

void HardwareView::setParamValue(const char *id, float v)
{
	if (auto *p = m_proc.params().getParameter(id))
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
}

const char *HardwareView::paramOf(int control) const
{
	switch (control) {
	case cGain: return "gain";
	case cPeak: return "peak";
	case cSelector: return "meter";
	case cPower: return "power";
	case cR3: return "stereo";
	case cR37: return "r37";
	case cMode: return "mode";
	case cLink: return "link";
	default: return nullptr;
	}
}

void HardwareView::stepSelector(int dir)
{
	setSelector(m_proc.meterMode() + dir);
}

void HardwareView::setSelector(int pos)
{
	if (auto *p = m_proc.params().getParameter("meter")) {
		pos = juce::jlimit(0, 2, pos);
		if (pos == m_proc.meterMode())
			return;
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->convertTo0to1(float(pos)));
		p->endChangeGesture();
	}
}

void HardwareView::togglePower()
{
	if (auto *p = m_proc.params().getParameter("power")) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
		p->endChangeGesture();
	}
}

int HardwareView::controlAt(juce::Point<float> mm) const
{
	if (m_rear) {
		if (mm.getDistanceFrom({kR3.x, kR3.y}) < kPotNutD / 2 + 1)
			return cR3;
		if (mm.getDistanceFrom({kR37.x, kR37.y}) < kPotNutD / 2 + 1)
			return cR37;
		if (mm.getDistanceFrom({kModeSwitch.x, kModeSwitch.y}) < kModeBatLen + 1)
			return cMode;
		// TB2-6: its screw and the lug above it
		if (juce::Rectangle<float>(kTb2X[5] - kTermD / 2 - 0.5f, kLugTop, kTermD + 1, kTbY + kTermD / 2 - kLugTop + 0.5f).contains(mm))
			return cLink;
		return cNone;
	}
	if (mm.getDistanceFrom({kGain.c.x, kGain.c.y}) < kKnobD / 2 + 1)
		return cGain;
	if (mm.getDistanceFrom({kPeak.c.x, kPeak.c.y}) < kKnobD / 2 + 1)
		return cPeak;
	if (mm.getDistanceFrom({kSelector.x, kSelector.y}) < kSelectorD / 2 + 1)
		return cSelector;
	if (mm.getDistanceFrom({kPower.x, kPower.y + 3}) < kPowerBushingD)
		return cPower;
	return cNone;
}

juce::Point<float> HardwareView::centreOf(int control) const
{
	switch (control) {
	case cGain: return {kGain.c.x, kGain.c.y};
	case cPeak: return {kPeak.c.x, kPeak.c.y};
	case cSelector: return {kSelector.x, kSelector.y};
	case cPower: return {kPower.x, kPower.y};
	case cR3: return {kR3.x, kR3.y};
	case cR37: return {kR37.x, kR37.y};
	case cMode: return {kModeSwitch.x, kModeSwitch.y};
	case cLink: return {kTb2X[5], kTbY};
	default: return {};
	}
}

float HardwareView::needleDeg(float v)
{
	constexpr int n = int(sizeof(kMeterMarks) / sizeof(kMeterMarks[0]));
	if (v <= kMeterMarks[0].share)
		return kMeterMarks[0].deg;
	int i = 1;
	while (i < n - 1 && v > kMeterMarks[i].share)
		++i;
	const auto &a = kMeterMarks[i - 1], &b = kMeterMarks[i];
	return a.deg + (b.deg - a.deg) * (v - a.share) / (b.share - a.share);
}

float HardwareView::needleTipPx(float v)
{
	return (needleDeg(v) - needleDeg(0)) * juce::MathConstants<float>::pi / 180 * kNeedleTipR * kPxPerMm;
}

void HardwareView::timerCallback()
{
	// a control changed: the whole panel; only the needle moved (a visible amount): only the meter's face
	const std::array<float, 9> now{paramValue("gain"),  paramValue("peak"), paramValue("meter"),  paramValue("power"), paramValue("input"),
	                               paramValue("r37"),   paramValue("stereo"), paramValue("link"), paramValue("mode")};
	const float needle = m_proc.needle();
	if (now != m_shown) {
		m_shown = now;
		m_shownNeedle = needle;
		repaint();
	} else if (std::abs(needleTipPx(needle) - needleTipPx(m_shownNeedle)) >= kNeedleStepPx) {
		m_shownNeedle = needle;
		if (!m_rear)
			repaint((box(kMeterFace) * kPxPerMm).getSmallestIntegerContainer().expanded(1));
	}
}

// ====================================================================== the panel

void HardwareView::drawPanel(juce::Graphics &g)
{
	// the panel, ears and all, a shade darker than the hinged front, with the ears' slots open to the
	// edges (la2apanel's mm: the view's own kWidth is pixels)
	const float pw = la2apanel::kWidth, ph = la2apanel::kHeight;
	g.setColour(col(kPanelGrey).darker(0.06f));
	g.fillRect(juce::Rectangle<float>(0, 0, pw, ph));
	g.setColour(juce::Colour(0xff1d1e21));
	for (float y : kSlotY) {
		g.fillRoundedRectangle(juce::Rectangle<float>(-kSlotH / 2, y - kSlotH / 2, kSlotW + kSlotH / 2, kSlotH), kSlotH / 2);
		g.fillRoundedRectangle(juce::Rectangle<float>(pw - kSlotW, y - kSlotH / 2, kSlotW + kSlotH / 2, kSlotH), kSlotH / 2);
	}
	g.setColour(col(kPanelGrey));
	g.fillRect(box(kFace));
	g.setColour(col(kPanelGrey).darker(0.25f));
	g.drawLine(kFace.x0, kFace.y0, kFace.x0, kFace.y1, 0.4f);
	g.drawLine(kFace.x1, kFace.y0, kFace.x1, kFace.y1, 0.4f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe2e2e2), 0, kHinge.y0, juce::Colour(0xff9a9a9a), 0, kHinge.y1, false));
	g.fillRect(box(kHinge));
	g.setColour(juce::Colour(0xff7a7a7a));
	for (float x = kHinge.x0 + 12; x < kHinge.x1; x += 12.3f)
		g.drawLine(x, kHinge.y0, x, kHinge.y1, 0.25f);

	for (const auto &t : kThumbscrews) {
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff2f2f2), t.x - 4, t.y - 4, juce::Colour(0xff8a8a8a), t.x + 4, t.y + 4, false));
		g.fillEllipse(juce::Rectangle<float>(kThumbscrewD, kThumbscrewD).withCentre({t.x, t.y}));
		g.setColour(juce::Colour(0xff6a6a6a));
		g.drawEllipse(juce::Rectangle<float>(kThumbscrewD, kThumbscrewD).withCentre({t.x, t.y}), 0.3f);
	}
	for (const auto &s : kScrews)
		drawScrew(g, s, kScrewD, true);

	// the print: its strokes are 0.18 of the capitals' height (0.69 mm in GAIN's 3.9), Demi's weight
	g.setColour(col(kInk));
	for (const auto &l : kLegends)
		drawInk(g, l.text, l.ink, demiFace());
	drawInk(g, kLegendOn.text, kLegendOn.ink, demiFace());
	// the knobs' scales: 0-100 in tens, ticks each 2 (their inner ends under the knob), the numbers
	// radial and heavier than the legends
	for (const auto *k : {&kGain, &kPeak}) {
		for (int v = 0; v <= 100; v += 2) {
			const float deg = kScaleMinDeg + (kScaleMaxDeg - kScaleMinDeg) * float(v) / 100.0f;
			g.drawLine(juce::Line<float>(polar(k->c, kScaleTickR0, deg), polar(k->c, kScaleTickR1, deg)), v % 10 == 0 ? 0.45f : 0.3f);
		}
		for (int v = 0; v <= 100; v += 10) {
			const float deg = kScaleMinDeg + (kScaleMaxDeg - kScaleMinDeg) * float(v) / 100.0f;
			juce::Graphics::ScopedSaveState s(g);
			const auto at = polar(k->c, kScaleNumberR, deg);
			g.addTransform(juce::AffineTransform::rotation(rad(deg), at.x, at.y));
			drawCentred(g, juce::String(v), at, kScaleNumberCap, demiFace());
		}
	}
	// the meter-zero screwdriver pot and the hole for the meter's own zero screw
	drawScrew(g, kZero, kZeroD, false);
	g.setColour(juce::Colour(0xff151515));
	g.fillEllipse(juce::Rectangle<float>(kMeterHoleD, kMeterHoleD).withCentre({kMeterHole.x, kMeterHole.y}));

	// the brand marks
	drawMark(g, m_proc.artwork(), "maker", box(kPlaceMaker), col(kMeterRed));
	drawMark(g, m_proc.artwork(), "model", box(kPlaceModel), col(kInk));
}

void HardwareView::drawMeter(juce::Graphics &g)
{
	// the bezel: a blue-grey frame whose four sides slope in to the window (each side's grey sampled
	// from serial 425's, the original: #286's bezel is a replacement), the corners' seams, and the
	// cream face lit from inside
	const auto bezel = box(kMeterBezel), face = box(kMeterFace);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillRect(bezel.translated(0.6f, 0.9f));
	const juce::Point<float> o[4] = {bezel.getTopLeft(), bezel.getTopRight(), bezel.getBottomRight(), bezel.getBottomLeft()};
	const juce::Point<float> in[4] = {face.getTopLeft(), face.getTopRight(), face.getBottomRight(), face.getBottomLeft()};
	const juce::Colour sides[4] = {col(kBezelTop), col(kBezelRight), col(kBezelBottom), col(kBezelLeft)};
	for (int k = 0; k < 4; ++k) {
		juce::Path side;
		side.startNewSubPath(o[k]);
		side.lineTo(o[(k + 1) % 4]);
		side.lineTo(in[(k + 1) % 4]);
		side.lineTo(in[k]);
		side.closeSubPath();
		g.setColour(sides[k]);
		g.fillPath(side);
	}
	g.setColour(col(kBezelLeft).darker(0.3f));
	for (int k = 0; k < 4; ++k)
		g.drawLine(juce::Line<float>(o[k], in[k]), 0.25f);
	g.drawRect(bezel, 0.3f);
	const bool lit = m_proc.powered();
	g.setGradientFill(juce::ColourGradient(col(kMeterCream).darker(lit ? 0.0f : 0.25f), face.getCentreX(), face.getY(),
	                                       col(kMeterCream).darker(lit ? 0.08f : 0.35f), face.getCentreX(), face.getBottom(), false));
	g.fillRect(face);
	juce::Graphics::ScopedSaveState s(g);
	g.reduceClipRegion(face.toNearestInt().reduced(0));
	// the scale, at the angles its marks were measured at: the black arc from -20 to 0 VU, the red band
	// on to +3; the dB marks outward, numbered; the percentage dots inside, numbered under them
	const Pt pv = kMeterPivot;
	auto degAt = [](float vu) { return needleDeg(std::pow(10.0f, vu / 20.0f)); };
	juce::Path arc, red;
	arc.addCentredArc(pv.x, pv.y, kMeterArcR, kMeterArcR, 0, rad(degAt(-20)), rad(degAt(0)), true);
	red.addCentredArc(pv.x, pv.y, kMeterArcR - kMeterRedW / 2 + kMeterArcW / 2, kMeterArcR - kMeterRedW / 2 + kMeterArcW / 2, 0, rad(degAt(0)),
	                  rad(degAt(3)), true);
	g.setColour(col(kInk));
	g.strokePath(arc, juce::PathStrokeType(kMeterArcW));
	g.setColour(col(kMeterRed));
	g.strokePath(red, juce::PathStrokeType(kMeterRedW));
	for (const auto &m : kMeterNumbers) {
		const float deg = degAt(m.vu);
		g.setColour(m.vu > 0 ? col(kMeterRed) : col(kInk));
		g.drawLine(juce::Line<float>(polar(pv, kMeterArcR - kMeterArcW / 2, deg), polar(pv, kMeterArcR + kMeterTickMajor, deg)), 0.35f);
		drawInk(g, m.text, m.ink);
	}
	for (float vu : kMeterMinorVu) {
		g.setColour(vu > 0 ? col(kMeterRed) : col(kInk));
		g.drawLine(juce::Line<float>(polar(pv, kMeterArcR - kMeterArcW / 2, degAt(vu)), polar(pv, kMeterArcR + kMeterTickMinor, degAt(vu))), 0.3f);
	}
	g.setColour(col(kInk));
	for (int pct = 20; pct <= 100; pct += 10)
		g.fillEllipse(juce::Rectangle<float>(kMeterDotD, kMeterDotD).withCentre(polar(pv, kMeterDotR, needleDeg(float(pct) / 100.0f))));
	for (const auto &m : kMeterPercents)
		drawInk(g, m.text, m.ink);
	drawInk(g, kMeterTitle.text, kMeterTitle.ink);
	drawInk(g, kMeterVuLeft.text, kMeterVuLeft.ink);
	g.setColour(col(kMeterRed));
	drawInk(g, kMeterVuRight.text, kMeterVuRight.ink);
	drawMark(g, m_proc.artwork(), "meterlogo", box(kPlaceMeterLogo), col(kInk));
	// the needle, from under the face's lower edge
	const float deg = needleDeg(m_proc.needle());
	g.setColour(juce::Colour(0xff151515));
	g.drawLine(juce::Line<float>(polar(pv, 12.0f, deg), polar(pv, kNeedleTipR, deg)), 0.45f);
}

void HardwareView::drawKnob(juce::Graphics &g, int which, float value, bool hot)
{
	// black and domed: the knurled rim (its ridges turn with it), the smooth top catching the light
	// at its upper left, the white pointer line from near the centre to the rim
	const Pt c = which == 0 ? kGain.c : kPeak.c;
	const juce::Point<float> cp{c.x, c.y};
	const float deg = kScaleMinDeg + (kScaleMaxDeg - kScaleMinDeg) * value;
	const float r = kKnobD / 2;
	g.setColour(juce::Colours::black.withAlpha(0.3f));
	g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(cp.translated(0.5f, 1.0f)));
	g.setColour(col(kKnobBlack));
	g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(cp));
	g.setColour(juce::Colour(0xff3a3a40));
	for (int i = 0; i < int(kKnurlCount); ++i) {
		const float a = deg + 360.0f / kKnurlCount * float(i);
		g.drawLine(juce::Line<float>(polar(c, kKnurlR0 + 0.3f, a), polar(c, r - 0.2f, a)), 0.28f);
	}
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3e3e44), c.x - 4.5f, c.y - 5.5f, col(kKnobBlack), c.x + 5.5f, c.y + 6.5f, true));
	g.fillEllipse(juce::Rectangle<float>(2 * kKnurlR0, 2 * kKnurlR0).withCentre(cp));
	g.setColour(juce::Colour(0xffe6e6e2));
	g.drawLine(juce::Line<float>(polar(c, kPointerR0, deg), polar(c, r - 0.4f, deg)), kPointerW);
	if (hot) {
		g.setColour(juce::Colour(0x30ffffff));
		g.drawEllipse(juce::Rectangle<float>(2 * r + 1.5f, 2 * r + 1.5f).withCentre(cp), 0.3f);
	}
}

void HardwareView::drawSelector(juce::Graphics &g, bool hot)
{
	const Pt c = kSelector;
	const float r = kSelectorD / 2;
	const float deg = kSelectorDeg[juce::jlimit(0, 2, m_proc.meterMode())];
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillEllipse(juce::Rectangle<float>(2 * r + 1, 2 * r + 1).withCentre({c.x + 0.4f, c.y + 0.8f}));
	g.setGradientFill(juce::ColourGradient(col(kKnobBlack).brighter(0.4f), c.x - r, c.y - r, col(kKnobBlack), c.x + r, c.y + r, false));
	g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre({c.x, c.y}));
	g.setColour(juce::Colour(0xffe8e8e8));
	g.drawLine(juce::Line<float>(polar(c, r * 0.35f, deg), polar(c, r * 0.95f, deg)), 0.6f);
	if (hot) {
		g.setColour(juce::Colour(0x30ffffff));
		g.drawEllipse(juce::Rectangle<float>(2 * r + 1.5f, 2 * r + 1.5f).withCentre({c.x, c.y}), 0.3f);
	}
}

void HardwareView::drawPower(juce::Graphics &g, bool hot)
{
	const Pt c = kPower;
	const float r = kPowerBushingD / 2;
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xffeeeeee), c.x - r, c.y - r, juce::Colour(0xff7c7c7c), c.x + r, c.y + r, false));
	g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre({c.x, c.y}));
	g.setColour(juce::Colour(0xff555555));
	g.drawEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre({c.x, c.y}), 0.3f);
	// the bat handle: up for ON (the legend above), down for off; chrome, its shadow on the panel
	const bool on = m_proc.powered();
	const float len = 8.0f * (on ? -1.0f : 1.0f);
	g.setColour(juce::Colours::black.withAlpha(0.3f));
	g.drawLine(c.x + 0.6f, c.y + 0.8f, c.x + 0.6f, c.y + len + 0.8f, 2.2f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff6e6e70), c.x - 1.2f, 0, juce::Colour(0xfff4f4f4), c.x + 0.3f, 0, false));
	g.drawLine(c.x, c.y, c.x, c.y + len * 0.85f, 1.8f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff8f8f8), c.x - 1.4f, c.y + len - 1.4f, juce::Colour(0xff5c5c5e), c.x + 1.4f,
	                                       c.y + len + 1.4f, false));
	g.fillEllipse(juce::Rectangle<float>(2.8f, 2.8f).withCentre({c.x, c.y + len}));
	if (hot) {
		g.setColour(juce::Colour(0x30ffffff));
		g.drawEllipse(juce::Rectangle<float>(2 * r + 2, 2 * r + 2).withCentre({c.x, c.y}), 0.3f);
	}
}

// ====================================================================== the rear

void HardwareView::drawRear(juce::Graphics &g)
{
	// Flat and straight on (no shading), textures where the metal has them: the front panel's back
	// (its ears and their slots), the covers' edges above and below, the chassis' back plate, and on
	// the plate what's fixed to it, as serial 286 has it (PanelData.h, "the rear")
	const float pw = la2apanel::kWidth, ph = la2apanel::kHeight;
	g.setColour(col(kRearEar));
	g.fillRect(juce::Rectangle<float>(0, 0, pw, ph));
	g.setColour(juce::Colour(0xff1d1e21));
	for (float y : kSlotY) {
		g.fillRoundedRectangle(juce::Rectangle<float>(-kSlotH / 2, y - kSlotH / 2, kSlotW + kSlotH / 2, kSlotH), kSlotH / 2);
		g.fillRoundedRectangle(juce::Rectangle<float>(pw - kSlotW, y - kSlotH / 2, kSlotW + kSlotH / 2, kSlotH), kSlotH / 2);
	}
	g.setColour(col(kRearCover));
	g.fillRect(juce::Rectangle<float>(kRearPlate.x0, 0, kRearPlate.w(), ph));
	g.setColour(col(kRearPlateGrey));
	g.fillRect(box(kRearPlate));
	// the plate's brushed grain: fine horizontal streaks, a little lighter or darker each
	{
		juce::Random grain(0x2a2a);
		for (float y = kRearPlate.y0 + 0.2f; y < kRearPlate.y1; y += 0.35f) {
			const float v = grain.nextFloat();
			g.setColour(v < 0.5f ? juce::Colours::white.withAlpha(0.10f * v) : juce::Colours::black.withAlpha(0.06f * (v - 0.5f)));
			const float x0 = kRearPlate.x0 + grain.nextFloat() * 60.0f, x1 = kRearPlate.x1 - grain.nextFloat() * 60.0f;
			g.drawLine(x0, y, x1, y, 0.18f);
		}
	}
	g.setColour(col(kRearPlateGrey).darker(0.45f));
	g.drawRect(box(kRearPlate), 0.25f);
	for (const auto &s : kRearScrews)
		drawFlatScrew(g, s, kRearScrewD, true);

	// the fuse holder: its hex panel nut and the black cap, scalloped for the fingers
	{
		g.setColour(juce::Colour(0xffb4b4b0));
		g.fillPath(hexagon(kFuse, kFuseD * 1.08f, 0));
		juce::Path cap;
		for (int k = 0; k <= 96; ++k) {
			const float a = 360.0f * float(k) / 96.0f;
			const float r = kFuseD / 2 * (0.9f + 0.1f * std::cos(rad(a * 8)));
			const auto v = polar(kFuse, r, a);
			if (k == 0)
				cap.startNewSubPath(v);
			else
				cap.lineTo(v);
		}
		cap.closeSubPath();
		g.setColour(juce::Colour(0xff0e0e0e));
		g.fillPath(cap);
		g.setColour(juce::Colour(0xff3a3a3a));
		g.drawEllipse(juce::Rectangle<float>(kFuseD * 0.42f, kFuseD * 0.42f).withCentre({kFuse.x, kFuse.y}), 0.35f);
	}
	// the filter can, end on: its rolled rim, and the spun aluminium of its end in fine rings
	{
		const juce::Point<float> c{kCan.x, kCan.y};
		g.setColour(col(kCanGrey).darker(0.22f));
		g.fillEllipse(juce::Rectangle<float>(kCanD, kCanD).withCentre(c));
		g.setColour(col(kCanGrey).darker(0.06f));
		g.fillEllipse(juce::Rectangle<float>(kCanD - 2.2f, kCanD - 2.2f).withCentre(c));
		juce::Random spun(0x5ca1);
		for (float r = 0.6f; r < kCanD / 2 - 1.3f; r += 0.3f) {
			const float v = spun.nextFloat();
			g.setColour(v < 0.5f ? juce::Colours::white.withAlpha(0.35f * v) : juce::Colours::black.withAlpha(0.16f * (v - 0.5f)));
			g.drawEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(c), 0.15f);
		}
		// the end's sparkle: fine flecks across the spun rings
		for (int k = 0; k < 900; ++k) {
			const float a = spun.nextFloat() * 360.0f, r = std::sqrt(spun.nextFloat()) * (kCanD / 2 - 1.4f);
			const float v = spun.nextFloat();
			g.setColour(v < 0.5f ? juce::Colours::white.withAlpha(0.5f) : juce::Colours::black.withAlpha(0.18f));
			g.fillRect(juce::Rectangle<float>(0.28f, 0.28f).withCentre(polar(kCan, r, a)));
		}
		g.setColour(col(kCanGrey).darker(0.45f));
		g.drawEllipse(juce::Rectangle<float>(kCanD, kCanD).withCentre(c), 0.3f);
		g.drawEllipse(juce::Rectangle<float>(kCanD - 2.2f, kCanD - 2.2f).withCentre(c), 0.2f);
	}
	// the power transformer, end on: its frame, the clamp straps, the core's laminations, the end bells
	g.setColour(col(kXfmrFrameGrey));
	g.fillRoundedRectangle(box(kXfmrFrame), 3.0f);
	for (const auto &r : {kXfmrStrapL, kXfmrStrapR}) {
		g.setColour(col(kStrapGrey));
		g.fillRect(box(r));
		g.setColour(col(kStrapGrey).darker(0.3f));
		g.drawRect(box(r), 0.25f);
		g.drawLine(r.cx(), r.y0 + 1, r.cx(), r.y1 - 1, 0.2f);
	}
	g.setColour(col(kCoreBlack));
	g.fillRect(box(kXfmrCore));
	g.setColour(juce::Colour(0xff2e2f30));
	for (float y = kXfmrCore.y0 + 0.5f; y < kXfmrCore.y1; y += 0.5f)
		g.drawLine(kXfmrCore.x0 + 0.4f, y, kXfmrCore.x1 - 0.4f, y, 0.12f);
	for (const auto &r : {kXfmrBellL, kXfmrBellR}) {
		g.setColour(col(kBellGrey));
		g.fillRoundedRectangle(box(r), kXfmrBellRadius);
		g.setColour(col(kBellGrey).darker(0.35f));
		g.drawRoundedRectangle(box(r), kXfmrBellRadius, 0.3f);
	}
	for (const auto &sc : kXfmrScrews)
		drawFlatScrew(g, sc, kXfmrScrewD, true);
	// the mains cord: its strain relief in the grommet, the cord curving down out of the view
	{
		juce::Path cord;
		cord.startNewSubPath(kGrommet.x, kGrommet.y);
		cord.cubicTo(kGrommet.x - 1, kGrommet.y + 12, kGrommet.x - 12, kGrommet.y + 14, kGrommet.x - 13, ph + 2);
		g.setColour(juce::Colour(0xff141414));
		g.strokePath(cord, juce::PathStrokeType(kCordD, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		g.setColour(juce::Colour(0xff0c0c0c));
		g.fillEllipse(juce::Rectangle<float>(kGrommetD, kGrommetD).withCentre({kGrommet.x, kGrommet.y}));
		g.setColour(juce::Colour(0xff2c2c2c));
		for (float r : {kGrommetD * 0.36f, kGrommetD * 0.28f})
			g.drawEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre({kGrommet.x, kGrommet.y}), 0.35f);
	}

	// the type plate: red, its white bands, TYPE and SER. and their fields, the model stamped in TYPE's
	// an artwork place
	g.setColour(col(kTypeRed));
	g.fillRect(box(kTypePlate));
	g.setColour(col(kMakerPlateWhite));
	g.drawRect(box(kTypePlate).reduced(0.7f), 0.35f);
	g.fillRect(juce::Rectangle<float>(kTypePlate.x0 + 2, kTypeBand[0], kTypePlate.w() - 4, kTypeBand[1] - kTypeBand[0]).reduced(0, 0.6f));
	g.fillRect(juce::Rectangle<float>(kTypePlate.x0 + 2, kTypeBand[2], kTypePlate.w() - 4, kTypeBand[3] - kTypeBand[2]).reduced(0, 0.6f));
	g.fillRect(box(kTypeField));
	g.fillRect(box(kSerField));
	drawInk(g, "TYPE", kTypeInk, demiFace());
	drawInk(g, "SER.", kSerInk, demiFace());
	drawMark(g, m_proc.artwork(), "rear_model", box(kPlaceRearModel), col(kInk));
	for (float x : {kTypePlate.x0 + 5.1f, kTypePlate.x1 - 4.7f})
		drawFlatScrew(g, {x, kTypePlate.cy()}, 3.6f, false);
	// the maker's plate (its print an artwork place) and its screws
	g.setColour(col(kMakerPlateWhite));
	g.fillRect(box(kMakerPlate));
	g.setColour(col(kMakerPlateWhite).darker(0.3f));
	g.drawRect(box(kMakerPlate), 0.3f);
	drawMark(g, m_proc.artwork(), "rear_maker", box(kPlaceRearMaker), col(kTypeRed));
	for (float x : {kMakerPlate.x0 + 4.1f, kMakerPlate.x1 - 4.8f})
		drawFlatScrew(g, {x, kMakerPlate.cy()}, 3.6f, false);

	// the terminal strips: brown, a screw per terminal and the mounting screws at the ends; spade lugs
	// and their wires on the wired terminals, TB2-6's when the two units are joined
	auto strip = [&](const Rect &r, const float *xs) {
		g.setColour(col(kStripBrown));
		g.fillRect(box(r));
		for (int k = 0; k < 7; ++k)
			drawFlatScrew(g, {xs[k], kTbY}, k == 0 || k == 6 ? kTbEndD : kTermD, k == 0 || k == 6, k == 0 || k == 6 ? 0 : 30);
	};
	strip(kTb2, kTb2X);
	strip(kTb1, kTb1X);
	auto lug = [&](float x, juce::Colour wire) {
		g.setColour(wire);
		g.fillRect(juce::Rectangle<float>(x - kWireW / 2, 0, kWireW, kLugTop + 0.5f));
		g.setColour(col(kLugPink));
		g.fillRoundedRectangle(juce::Rectangle<float>(x - kLugW / 2, kLugTop, kLugW, kLugBottom - kLugTop), 0.8f);
		g.setColour(juce::Colour(0xffc9c9c6));
		g.fillRect(juce::Rectangle<float>(x - kLugW * 0.35f, kLugBottom, kLugW * 0.7f, kTbY - kLugBottom - 1.2f));
	};
	const juce::Colour black(0xff1a1a1a), white(0xffe8e8e4), green(0xff3f8f4a);
	lug(kTb2X[1], black);
	lug(kTb2X[3], white);
	lug(kTb2X[4], green);
	lug(kTb1X[1], black);
	lug(kTb1X[3], green);
	lug(kTb1X[5], white);
	if (m_proc.linkWanted())
		lug(kTb2X[5], juce::Colour(0xffd9b23a));

	// the tubes, end on, as #286's 6AQ5 measures: the socket's saddle flange with a screw each side, the
	// shield's skirt (its outer ring), its lip, the dark inside, the tube's glass top and its tip
	for (const auto &t : kTubes) {
		const juce::Point<float> c{t.c.x, t.c.y};
		g.setColour(col(kTubeRing).darker(0.08f));
		g.fillRoundedRectangle(juce::Rectangle<float>(t.flange, t.ring * 0.62f).withCentre(c), t.ring * 0.3f);
		g.setColour(col(kTubeRing).darker(0.4f));
		g.drawRoundedRectangle(juce::Rectangle<float>(t.flange, t.ring * 0.62f).withCentre(c), t.ring * 0.3f, 0.25f);
		for (float dx : {-t.flange / 2 + 2.3f, t.flange / 2 - 2.3f})
			drawFlatScrew(g, {c.x + dx, c.y}, 2.6f, false);
		auto disc = [&](float d, juce::Colour fill, juce::Colour edge) {
			const auto b = juce::Rectangle<float>(t.ring * d, t.ring * d).withCentre(c);
			g.setColour(fill);
			g.fillEllipse(b);
			g.setColour(edge);
			g.drawEllipse(b, 0.25f);
		};
		disc(1.0f, col(kTubeRing), col(kTubeRing).darker(0.5f));
		disc(0.82f, col(kTubeRing).darker(0.1f), col(kTubeRing).darker(0.45f));
		disc(0.66f, juce::Colour(0xff2b2522), juce::Colour(0xff1a1614));
		disc(0.45f, col(kTubeGlass), juce::Colour(0xff3a3430));
		disc(0.12f, juce::Colour(0xff6d6a66), juce::Colour(0xff4a4744));
	}
	// the transformer cans: UTC's two (grey-green, a hole each corner), T4A's (silver, printed)
	for (const Rect *rp : {&kUtcUpper, &kUtcLower}) {
		const Rect &r = *rp;
		g.setColour(col(kUtcGrey));
		g.fillRoundedRectangle(box(r), 4.3f);
		g.setColour(col(kUtcGrey).darker(0.35f));
		g.drawRoundedRectangle(box(r), 4.3f, 0.3f);
		g.setColour(col(kUtcGrey).darker(0.12f));
		g.drawRoundedRectangle(box(r).reduced(1.6f), 3.0f, 0.25f);
		drawMark(g, m_proc.artwork(), "utc", box(rp == &kUtcUpper ? kPlaceUtcUpper : kPlaceUtcLower), col(kUtcGrey).darker(0.3f));
		g.setColour(juce::Colour(0xff111111));
		for (float x : {r.x0 + 3.5f, r.x1 - 3.5f})
			for (float y : {r.y0 + 3.5f, r.y1 - 3.5f})
				g.fillEllipse(juce::Rectangle<float>(1.6f, 1.6f).withCentre({x, y}));
	}
	// T4A's can: drawn tin, its grain vertical, its rolled edge
	g.setColour(col(kT4aSilver));
	g.fillRoundedRectangle(box(kT4aCan), 3.0f);
	{
		juce::Graphics::ScopedSaveState clip(g);
		g.reduceClipRegion(box(kT4aCan).reduced(1.2f).toNearestInt());
		juce::Random grain(0x74a);
		for (float x = kT4aCan.x0; x < kT4aCan.x1; x += 0.3f) {
			const float v = grain.nextFloat();
			g.setColour(v < 0.5f ? juce::Colours::white.withAlpha(0.16f * v) : juce::Colours::black.withAlpha(0.07f * (v - 0.5f)));
			g.drawLine(x, kT4aCan.y0, x, kT4aCan.y1, 0.15f);
		}
	}
	g.setColour(col(kT4aSilver).darker(0.4f));
	g.drawRoundedRectangle(box(kT4aCan), 3.0f, 0.3f);
	g.setColour(col(kT4aSilver).darker(0.15f));
	g.drawRoundedRectangle(box(kT4aCan).reduced(1.2f), 2.0f, 0.25f);
	g.setColour(col(kInk));
	drawInk(g, kT4aCanInk.text, kT4aCanInk.ink, demiFace());

	// the print on the plate
	g.setColour(col(kInk));
	for (const auto &l : kRearLegends)
		drawInk(g, l.text, l.ink, demiFace());
	{
		juce::Path arrow;
		arrow.addArrow(juce::Line<float>(kFlatArrowX0, kFlatArrowY, kFlatArrowX1, kFlatArrowY), 0.7f, 2.6f, 2.4f);
		g.fillPath(arrow);
	}
	for (const auto &l : kModeLegends)
		drawInk(g, l.text, l.ink, demiFace());

	// R3 and R37: the hex nut, the bush, the slotted shaft turned to its setting
	for (int which : {cR3, cR37}) {
		const Pt c = which == cR3 ? kR3 : kR37;
		const float v = which == cR3 ? paramValue("stereo") : 1.0f - paramValue("r37");
		const bool hot = m_hover == which || m_drag == which;
		g.setColour(juce::Colour(0xffb8b8b4));
		g.fillPath(hexagon(c, kPotNutD, 0));
		g.setColour(juce::Colour(0xff6e6e6a));
		g.strokePath(hexagon(c, kPotNutD, 0), juce::PathStrokeType(0.3f));
		g.setColour(juce::Colour(0xffcfcfcb));
		g.fillEllipse(juce::Rectangle<float>(kPotBushD, kPotBushD).withCentre({c.x, c.y}));
		g.setColour(juce::Colour(0xff7a7a76));
		g.drawEllipse(juce::Rectangle<float>(kPotBushD, kPotBushD).withCentre({c.x, c.y}), 0.25f);
		g.setColour(juce::Colour(0xffa6a6a2));
		g.fillEllipse(juce::Rectangle<float>(kPotShaftD, kPotShaftD).withCentre({c.x, c.y}));
		g.setColour(juce::Colour(0xff2e2e2c));
		const float a = potDeg(v);
		g.drawLine(juce::Line<float>(polar(c, kPotShaftD / 2 - 0.2f, a), polar(c, kPotShaftD / 2 - 0.2f, a + 180)), 0.8f);
		if (hot) {
			g.setColour(juce::Colour(0x50ffffff));
			g.drawEllipse(juce::Rectangle<float>(kPotNutD + 1.5f, kPotNutD + 1.5f).withCentre({c.x, c.y}), 0.3f);
		}
	}
	// COMP / LIM: the nut and the bat, end on, up in COMP
	{
		const Pt c = kModeSwitch;
		const bool comp = m_proc.compress();
		g.setColour(juce::Colour(0xffb8b8b4));
		g.fillPath(hexagon(c, kModeNutD, 30));
		g.setColour(juce::Colour(0xff6e6e6a));
		g.strokePath(hexagon(c, kModeNutD, 30), juce::PathStrokeType(0.3f));
		g.setColour(juce::Colour(0xffcfcfcb));
		g.fillEllipse(juce::Rectangle<float>(7.0f, 7.0f).withCentre({c.x, c.y}));
		const float tip = c.y + (comp ? -kModeBatLen : kModeBatLen);
		g.setColour(juce::Colour(0xffdededa));
		g.drawLine(c.x, c.y, c.x, tip, 2.4f);
		g.fillEllipse(juce::Rectangle<float>(3.2f, 3.2f).withCentre({c.x, tip}));
		g.setColour(juce::Colour(0xff7a7a76));
		g.drawEllipse(juce::Rectangle<float>(3.2f, 3.2f).withCentre({c.x, tip}), 0.25f);
		if (m_hover == cMode) {
			g.setColour(juce::Colour(0x50ffffff));
			g.drawEllipse(juce::Rectangle<float>(kModeNutD + 1.5f, kModeNutD + 1.5f).withCentre({c.x, c.y}), 0.3f);
		}
	}
	if (m_hover == cLink) {
		g.setColour(juce::Colour(0x50ffffff));
		g.drawRect(juce::Rectangle<float>(kTb2X[5] - kTermD / 2 - 0.5f, kLugTop, kTermD + 1, kTbY + kTermD / 2 - kLugTop + 0.5f), 0.3f);
	}
}

// ====================================================================== bar

juce::String HardwareView::status() const
{
	if (!m_proc.powered())
		return "POWER off";
	if (m_proc.unit(0).warming())
		return "POWER on: the tubes warming up";
	if (m_drag == cGain || m_drag == cPeak || m_drag == cR3 || m_drag == cR37)
		return tooltipFor(m_drag);
	const auto &u = m_proc.unit(0);
	return "GAIN REDUCTION " + juce::String(u.gainReductionDb(), 1) + " dB";
}

juce::String HardwareView::tooltipFor(int control) const
{
	const auto *p = paramOf(control) ? m_proc.params().getParameter(paramOf(control)) : nullptr;
	const juce::String value = p ? p->getCurrentValueAsText() : juce::String();
	switch (control) {
	case cGain:
	case cPeak: return juce::String(kKnobNames[control]) + "  " + value;
	case cSelector: return juce::String("METER  ") + kMeterNames[juce::jlimit(0, 2, m_proc.meterMode())] + " (click to the left or right, drag or scroll)";
	case cPower: return m_proc.powered() ? "POWER on (click: off)" : "POWER off (click: on)";
	case cR3: return "R3 STEREO ADJ.  " + value + " %: the side chain's level into the cell's driver (full on as shipped; drag or scroll)";
	case cR37:
		return "R37 LIM. RESP. ADJ.  " + value + ": " +
		       (value == "flat" ? juce::String("the reduction flat with frequency") : juce::String("lows reduced less than highs")) +
		       " (FLAT fully clockwise; drag or scroll)";
	case cMode:
		return m_proc.compress() ? "COMP / LIM  COMPRESS: R7 shorted, a gentler ratio (click: LIMIT). Later units' switch"
		                         : "COMP / LIM  LIMIT, as the drawing's units (click: COMPRESS). Later units' switch";
	case cLink:
		return m_proc.linkWanted() ? "TB2-6 STEREO  joined to the other unit's: both sides reduced together (click: apart)"
		                           : "TB2-6 STEREO  not joined (click: join it to the other unit's, so both sides are reduced together)";
	default: return {};
	}
}

void HardwareView::setInputFromBar(float x)
{
	const auto track = lemus::panel::barSliderTrack(m_bar[m_barInput], kInputLabelWidth);
	setParamValue("input", (x - track.getX()) / track.getWidth());
}

void HardwareView::drawBar(juce::Graphics &g)
{
	namespace pf = lemus::panel;
	pf::drawBarBackground(g, m_bar);
	const auto *input = m_proc.params().getParameter("input");
	pf::drawBarSlider(g, m_bar[m_barInput], "INPUT", paramValue("input"), input ? input->getCurrentValueAsText() : juce::String(),
	                  m_hoverBar == m_barInput || m_dragBar == m_barInput, barMono(), kInputLabelWidth);
	pf::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	pf::drawStatus(g, m_bar.status(), status(), barMono());
	pf::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == pf::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && m_dragBar < 0)
		pf::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

void HardwareView::paint(juce::Graphics &g)
{
	{
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		if (m_rear) {
			drawRear(g);
		} else {
			drawPanel(g);
			drawMeter(g);
			drawKnob(g, 0, paramValue("gain"), m_hover == cGain || m_drag == cGain);
			drawKnob(g, 1, paramValue("peak"), m_hover == cPeak || m_drag == cPeak);
			drawSelector(g, m_hover == cSelector);
			drawPower(g, m_hover == cPower);
		}
	}
	drawBar(g);
	const auto panel = getLocalBounds().toFloat().withTrimmedBottom(kBarHeight);
	if (m_help) {
		lemus::panel::drawHelp(g, panel, "LA-2A",
		                       {"GAIN            the level into the amplifier, after the optical attenuator",
		                        "PEAK REDUCTION  how hard the cell is lit: how much gain reduction",
		                        "Meter selector  click left or right of it, drag or scroll: OUTPUT +10, GAIN REDUCTION, OUTPUT +4",
		                        "POWER           click: on or off",
		                        "INPUT           gain in front of the unit; 0 dBFS is +18 dBu at its jacks",
		                        "REAR            the back: R37 and R3 (drag), TB2-6 STEREO and COMP / LIM (click)",
		                        "R37, R3         the gain reduction's frequency response (FLAT clockwise), the side chain's level",
		                        "TB2-6 STEREO    the two units joined: both sides reduced together",
		                        "COMP / LIM      later units' switch (this drawing's units LIMIT); click for the other"},
		                       barMono(), false); // no keys
		return;
	}
	if (m_hover != cNone && m_drag == cNone) {
		const auto c = centreOf(m_hover);
		const float below = m_rear ? (m_hover == cLink ? 8.0f : 10.0f) : 18.0f;
		lemus::panel::drawTooltip(g, tooltipFor(m_hover), {c.x * kPxPerMm, (c.y + below) * kPxPerMm}, panel, barMono());
	}
}

// ====================================================================== interaction

namespace {
bool isTurned(int c) { return c == 0 || c == 1 || c == 4 || c == 5; } // GAIN, PEAK REDUCTION, R3, R37
bool isClicked(int c) { return c == 6 || c == 7; }                  // COMP / LIM, TB2-6
} // namespace

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	const bool onPanel = e.position.y < float(kPanelHeight);
	const auto hover = [this] { return std::make_tuple(m_hover, m_hoverBar); };
	const auto before = hover();
	m_hover = onPanel ? controlAt(toMm(e.position)) : cNone;
	m_hoverBar = onPanel ? -1 : m_bar.hit(e.position);
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hover = cNone;
	m_hoverBar = -1;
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
		if (hit == lemus::panel::Bar::kHelp) {
			m_help = true;
		} else if (hit == m_barRear) {
			m_rear = !m_rear;
			m_hover = cNone;
		} else if (hit == m_barInput) {
			m_dragBar = hit;
			m_dragStart = e.position.x;
			m_dragStartValue = paramValue("input");
			if (auto *p = m_proc.params().getParameter("input"))
				p->beginChangeGesture();
			setInputFromBar(e.position.x); // as the other bars' sliders: the click sets it where it lands on the track
		}
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	const int c = controlAt(mm);
	if (isTurned(c)) {
		m_drag = c;
		m_dragStart = e.position.y;
		m_dragStartValue = paramValue(paramOf(c));
		if (auto *p = m_proc.params().getParameter(paramOf(c)))
			p->beginChangeGesture();
	} else if (isClicked(c)) {
		if (auto *p = m_proc.params().getParameter(paramOf(c))) {
			p->beginChangeGesture();
			p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
			p->endChangeGesture();
		}
	} else if (c == cSelector) {
		m_drag = cSelector;
		m_dragStart = e.position.y;
		m_selStart = m_proc.meterMode();
		m_selMoved = false;
		m_selClickDir = mm.x < kSelector.x - 1.5f ? -1 : mm.x > kSelector.x + 1.5f ? 1 : (m_proc.meterMode() == 1 ? 1 : -1);
	} else if (c == cPower) {
		togglePower();
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
	if (isTurned(m_drag)) {
		// up turns clockwise; R37's value grows anticlockwise, away from FLAT
		const float dir = m_drag == cR37 ? -1.0f : 1.0f;
		setParamValue(paramOf(m_drag), m_dragStartValue + dir * (m_dragStart - e.position.y) / 260.0f * fine);
		repaint();
	} else if (m_drag == cSelector) {
		const int steps = juce::roundToInt((m_dragStart - e.position.y) / 40.0f);
		if (steps != 0 || m_selMoved) {
			m_selMoved = true;
			setSelector(m_selStart + steps);
			repaint();
		}
	} else if (m_dragBar == m_barInput) {
		// shift: a tenth as far from where the drag started, for small steps
		setInputFromBar(e.mods.isShiftDown() ? m_dragStart + (e.position.x - m_dragStart) * 0.1f : e.position.x);
		repaint();
	}
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_drag == cSelector) {
		if (!m_selMoved)
			stepSelector(m_selClickDir);
		m_drag = cNone;
		repaint();
		return;
	}
	if (const char *id = isTurned(m_drag) ? paramOf(m_drag) : m_dragBar == m_barInput ? "input" : nullptr)
		if (auto *p = m_proc.params().getParameter(id))
			p->endChangeGesture();
	m_drag = cNone;
	m_dragBar = -1;
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	const char *id = nullptr;
	if (e.position.y >= float(kPanelHeight))
		id = m_bar.hit(e.position) == m_barInput ? "input" : nullptr;
	else if (const int c = controlAt(toMm(e.position)); isTurned(c) || c == cSelector)
		id = paramOf(c);
	if (id == nullptr)
		return;
	if (auto *p = m_proc.params().getParameter(id)) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->getDefaultValue());
		p->endChangeGesture();
	}
	repaint();
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	const char *id = nullptr;
	float dir = 1.0f;
	if (e.position.y >= float(kPanelHeight)) {
		id = m_bar.hit(e.position) == m_barInput ? "input" : nullptr;
	} else if (const int c = controlAt(toMm(e.position)); isTurned(c)) {
		id = paramOf(c);
		dir = c == cR37 ? -1.0f : 1.0f;
	} else if (c == cSelector) {
		// a position a notch (a trackpad's small deltas add up)
		m_wheelAcc += w.deltaY + w.deltaX;
		if (std::abs(m_wheelAcc) >= 0.1f) {
			stepSelector(m_wheelAcc > 0 ? 1 : -1);
			m_wheelAcc = 0;
		}
		repaint();
		return;
	}
	if (id == nullptr)
		return;
	if (auto *p = m_proc.params().getParameter(id)) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + dir * (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.05f : 0.25f)));
		p->endChangeGesture();
	}
	repaint();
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

} // namespace la2a
