#include "HardwareView.h"
#include "Fonts.h"
#include "PanelData.h"

#include <RatFonts.h>

#include <cmath>
#include <tuple>

namespace rat {

using namespace ratpanel;

namespace {
constexpr float kPi = juce::MathConstants<float>::pi;
// Where the panel's mm origin (rear-left corner of the outline) sits in the view, in mm.
constexpr float kOriginX = (HardwareView::kWidth / HardwareView::kPxPerMm - ratpanel::kWidth) / 2;
constexpr float kOriginY = 9.0f;
// The front face is drawn under the top as if seen slightly from the front: foreshortened.
constexpr float kFrontScale = 0.42f;
constexpr float kFrontTop = kShellTop.y1;
constexpr float kFrontBottom = kFrontTop + kFrontHeight * kFrontScale;

// INPUT's label is short: its value ("-12.0 dB") gets the room.
constexpr float kInputLabelWidth = 52.0f;

const char *const kKnobParams[3] = {"distortion", "filter", "volume"};
const char *const kKnobNames[3] = {"DISTORTION", "FILTER", "VOLUME"};

juce::Colour col(uint32_t argb) { return juce::Colour(argb); }
float rad(float deg) { return deg * kPi / 180.0f; }
juce::Point<float> polar(float cx, float cy, float r, float deg) { return {cx + r * std::sin(rad(deg)), cy - r * std::cos(rad(deg))}; }
juce::Rectangle<float> box(const Rect &r) { return {r.x0, r.y0, r.w(), r.h()}; }

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) {
		return fonts::mono(size, weight == 2 ? fonts::Weight::SemiBold : weight == 1 ? fonts::Weight::Medium : fonts::Weight::Regular);
	};
	return m;
}

// The legends' Helvetica Bold, stood in for by Nimbus Sans Bold (fonts/README.md).
juce::Typeface::Ptr legendFace()
{
	static const auto face = juce::Typeface::createSystemTypefaceFor(RatFonts::NimbusSansBold_ttf, size_t(RatFonts::NimbusSansBold_ttfSize));
	return face;
}

// A legend drawn so its letters fill their measured ink box.
void drawLegend(juce::Graphics &g, const Label &l)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(juce::Font(juce::FontOptions(legendFace()).withHeight(10.0f)), l.text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto ink = p.getBounds();
	p.applyTransform(juce::AffineTransform::fromTargetPoints(ink.getTopLeft(), {l.ink.x0, l.ink.y0}, ink.getTopRight(), {l.ink.x1, l.ink.y0},
	                                                         ink.getBottomLeft(), {l.ink.x0, l.ink.y1}));
	g.fillPath(p);
}

// A brand mark in its place: the user's own picture as it looks, or an older pack's outline in
// `ink`, each fitted to the place with its proportions kept.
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

// A round part's shadow on the plate, under soft light from above and a little behind: a soft halo,
// a little longer to the front, wider the taller the part (a knob 16.4 mm, the plunger 22.5).
void softShadow(juce::Graphics &g, float cx, float cy, float r, float height)
{
	const float spread = 0.12f * height, drop = 0.05f * height;
	constexpr int kSteps = 8;
	for (int i = kSteps; i >= 1; --i) {
		const float t = float(i) / float(kSteps);
		g.setColour(juce::Colours::black.withAlpha(0.09f));
		g.fillEllipse(juce::Rectangle<float>(2 * (r + spread * t), 2 * (r + spread * t)).withCentre({cx, cy + drop * t}));
	}
}
} // namespace

HardwareView::HardwareView(RatProcessor &p) : m_proc(p)
{
	setWantsKeyboardFocus(true);
	m_barInput = m_bar.add(lemus::panel::Bar::kSlider, "INPUT: gain in front of the pedal, to hit it harder or softer (0 dBFS is +4 dBu at its jacks). "
	                                                   "Drag or scroll; double-click: 0 dB");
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

void HardwareView::toggleFootswitch()
{
	if (auto *p = m_proc.params().getParameter("on")) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
		p->endChangeGesture();
	}
}

juce::Point<float> HardwareView::toMm(juce::Point<float> px) const
{
	return {px.x / kPxPerMm - kOriginX, px.y / kPxPerMm - kOriginY};
}

int HardwareView::knobAt(juce::Point<float> mm) const
{
	for (int k = 0; k < 3; ++k)
		if (mm.getDistanceFrom({kScales[k].cx, kScales[k].cy}) < kKnob.skirtD / 2 + 1.0f)
			return k;
	return -1;
}

bool HardwareView::onFootswitch(juce::Point<float> mm) const
{
	return mm.getDistanceFrom({kFootswitch.x, kFootswitch.y}) < kFootswitch.bezelD / 2 + 1.0f;
}

void HardwareView::timerCallback()
{
	const std::array<float, 5> now{paramValue("distortion"), paramValue("filter"), paramValue("volume"), paramValue("on"), paramValue("input")};
	if (now != m_shown) {
		m_shown = now;
		repaint();
	}
}

// ====================================================================== the pedal

void HardwareView::drawPedal(juce::Graphics &g)
{
	// The surface it sits on.
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff34363b), kWidth / kPxPerMm / 2, 0, juce::Colour(0xff1f2024), kWidth / kPxPerMm / 2,
	                                       kPanelHeight / kPxPerMm, false));
	g.fillRect(juce::Rectangle<float>(0, 0, kWidth / kPxPerMm, kPanelHeight / kPxPerMm));
	g.addTransform(juce::AffineTransform::translation(kOriginX, kOriginY));

	// Its shadow in front, then the cheeks: plain steel side plates, past the top plate at both ends
	// and down the sides of the front face.
	g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.55f), 0, kFrontBottom - 1, juce::Colours::transparentBlack, 0,
	                                       kFrontBottom + 4, false));
	g.fillRoundedRectangle(juce::Rectangle<float>(-0.5f, kFrontBottom - 1, ratpanel::kWidth + 1, 5), 2.0f);
	// Black like the shell; their worn top edges catch the light.
	for (const Rect &c : {kCheekLeft, kCheekRight}) {
		const juce::Rectangle<float> r(c.x0, c.y0, c.w(), kFrontBottom + 0.6f - c.y0);
		g.setColour(col(kCheek));
		g.fillRoundedRectangle(r, 1.2f);
		g.setColour(juce::Colour(0xff3c3c40));
		g.drawRoundedRectangle(r.reduced(0.15f), 1.1f, 0.3f);
	}

	// The front face, foreshortened, with the front logo's place.
	{
		const juce::Rectangle<float> face(kGapLeft.x0, kFrontTop, kGapRight.x1 - kGapLeft.x0, kFrontBottom - kFrontTop);
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xff17171a), 0, face.getY(), juce::Colour(0xff09090a), 0, face.getBottom(), false));
		g.fillRect(face);
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(1.0f, kFrontScale, 0, kFrontTop).translated(0, 0));
		const juce::Rectangle<float> place(kPlaceFront.x0, kFrontTop + kPlaceFront.y0, kPlaceFront.w(), kPlaceFront.h());
		drawMark(g, m_proc.artwork(), "proco_front", place, col(kPrintWhite));
	}

	// The top plate between its black gaps, its rear edge lit, its front edge rolling away.
	g.setColour(col(kPlate));
	g.fillRect(box(kShellTop));
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3a3c), 0, kShellTop.y0, col(kPlate), 0, kShellTop.y0 + 1.6f, false));
	g.fillRect(juce::Rectangle<float>(kShellTop.x0, kShellTop.y0, kShellTop.w(), 1.6f));
	g.setGradientFill(juce::ColourGradient(col(kPlate), 0, kShellTop.y1 - 1.8f, juce::Colour(0xff26262a), 0, kShellTop.y1, false));
	g.fillRect(juce::Rectangle<float>(kShellTop.x0, kShellTop.y1 - 1.8f, kShellTop.w(), 1.8f));
	g.setColour(col(kGap));
	g.fillRect(juce::Rectangle<float>(kGapLeft.x0, kGapLeft.y0, kGapLeft.w(), kFrontBottom - kGapLeft.y0));
	g.fillRect(juce::Rectangle<float>(kGapRight.x0, kGapRight.y0, kGapRight.w(), kFrontBottom - kGapRight.y0));

	// The print: the legend box, its legends, the scales, the RAT box and its white block.
	const auto white = col(kPrintWhite);
	g.setColour(white);
	g.drawRect(box(kLegendBox).expanded(kLegendStroke / 2), kLegendStroke);
	for (float x : kLegendDivs)
		g.drawLine(x, kLegendBox.y0, x, kLegendBox.y1, kLegendStroke);
	for (const auto &l : kLabels)
		drawLegend(g, l);
	for (const auto &s : kScales) {
		juce::Path arc;
		arc.addCentredArc(s.cx, s.cy, s.r, s.r, 0, rad(kArcDeg[0]), rad(kArcDeg[1]), true);
		g.strokePath(arc, juce::PathStrokeType(s.stroke, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
		for (float deg : kTickDeg)
			g.drawLine(juce::Line<float>(polar(s.cx, s.cy, kTickRIn, deg), polar(s.cx, s.cy, s.r + s.stroke / 2, deg)), kTickW);
	}
	g.drawRect(box(kRatBox).expanded(kRatBoxStroke / 2), kRatBoxStroke);
	g.setColour(col(kBlockWhite));
	g.fillRect(box(kWhiteBlock));
	drawMark(g, m_proc.artwork(), "proco", box(kPlaceProco), col(kPlate));
	drawMark(g, m_proc.artwork(), "rat", box(kPlaceRat), col(kPlate));
}

void HardwareView::drawKnob(juce::Graphics &g, int index, float value, bool hot)
{
	const auto &s = kScales[index];
	const float cx = s.cx, cy = s.cy, rs = kKnob.skirtD / 2, rt = kKnob.topD / 2;
	const float deg = kKnob.minDeg + value * (kKnob.maxDeg - kKnob.minDeg);

	softShadow(g, cx, cy, rs, kKnob.height);
	// The knurled skirt: ridges lit from the rear, turning with the knob.
	g.setColour(juce::Colour(0xff121213));
	g.fillEllipse(juce::Rectangle<float>(2 * rs, 2 * rs).withCentre({cx, cy}));
	constexpr int kKnurls = 40;
	for (int i = 0; i < kKnurls; ++i) {
		const float a = 2 * kPi * float(i) / float(kKnurls) + rad(deg);
		const float sx = std::sin(a), sy = -std::cos(a);
		const float light = std::pow(std::max(0.0f, -sy), 1.2f) * 0.8f + 0.2f;
		const auto v = uint8_t(juce::jlimit(0.0f, 255.0f, 20 + 70 * light));
		g.setColour(juce::Colour(v, v, uint8_t(v + 1)));
		g.drawLine(cx + sx * rt, cy + sy * rt, cx + sx * rs, cy + sy * rs, 0.35f);
	}
	// The flat top (its measured tone, a touch lighter towards the light), its rounded edge lit at
	// the rear and falling dark at the front, and the white pointer line from near the centre.
	const auto top = col(kKnobTop);
	g.setGradientFill(juce::ColourGradient(top.withMultipliedBrightness(1.15f), cx, cy - rt, top.withMultipliedBrightness(0.88f), cx, cy + rt, false));
	g.fillEllipse(juce::Rectangle<float>(2 * rt, 2 * rt).withCentre({cx, cy}));
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff58585c), cx, cy - rt, juce::Colour(0xff151516), cx, cy + rt * 0.4f, false));
	g.drawEllipse(juce::Rectangle<float>(2 * rt - 0.4f, 2 * rt - 0.4f).withCentre({cx, cy}), 0.4f);
	g.setColour(col(kPrintWhite).brighter(0.2f));
	g.drawLine(juce::Line<float>(polar(cx, cy, kKnob.pointerR0, deg), polar(cx, cy, kKnob.pointerR1, deg)), kKnob.pointerW);
	if (hot) {
		g.setColour(juce::Colour(0x30ffffff));
		g.drawEllipse(juce::Rectangle<float>(2 * rs + 1.2f, 2 * rs + 1.2f).withCentre({cx, cy}), 0.25f);
	}
}

void HardwareView::drawFootswitch(juce::Graphics &g)
{
	// Outwards from the plunger, as measured (docs/panel.md): the bushing's bright chrome ring, a dark
	// groove, the nut's satin face, its knurled edge (60 teeth). Tones relative to the nut's face
	// (its measured colour) as the close-up photo has them: bushing 1.15, groove 0.55, plunger top
	// 0.8 (its own measured colour), the plunger's rim 1.25.
	const float cx = kFootswitch.x, cy = kFootswitch.y, rb = kFootswitch.bezelD / 2, rk = kFootswitch.knurlD / 2,
	            rg = kFootswitch.grooveD / 2, rbu = kFootswitch.bushingD / 2, rp = kFootswitch.plungerD / 2;
	const auto face = col(kChrome);
	auto disc = [&](float r) { return juce::Rectangle<float>(2 * r, 2 * r).withCentre({cx, cy}); };
	auto lit = [&](juce::Colour c, float r) {
		g.setGradientFill(juce::ColourGradient(c.withMultipliedBrightness(1.25f), cx, cy - r, c.withMultipliedBrightness(0.75f), cx, cy + r, false));
	};
	// Pressed, the plunger is down in the bushing: a shorter part's shadow, its top in less light.
	softShadow(g, cx, cy, rb, m_pressFoot ? kFootswitch.plungerH - 2.0f : kFootswitch.plungerH);
	g.setColour(face.withMultipliedBrightness(0.6f));
	g.fillEllipse(disc(rb));
	constexpr int kTeeth = 60;
	for (int i = 0; i < kTeeth; ++i) {
		const float a = 2 * kPi * (float(i) + 0.5f) / float(kTeeth), sx = std::sin(a), sy = -std::cos(a);
		const float light = 0.75f + 0.5f * std::max(0.0f, -sy);
		g.setColour(face.withMultipliedBrightness(light));
		g.drawLine(cx + sx * rk, cy + sy * rk, cx + sx * (rb - 0.05f), cy + sy * (rb - 0.05f), 0.32f);
	}
	lit(face, rk);
	g.fillEllipse(disc(rk));
	g.setColour(face.withMultipliedBrightness(0.55f));
	g.fillEllipse(disc(rg));
	lit(face.withMultipliedBrightness(1.15f), rbu);
	g.fillEllipse(disc(rbu));
	// The plunger's turned top: its bright rim, the machining rings and the centre's dimple. The 1984
	// RAT has no LED: on or bypassed, it looks the same (the bar says which).
	const auto plunger = col(kPlunger).withMultipliedBrightness(m_pressFoot ? 0.82f : 1.0f);
	g.setColour(face.withMultipliedBrightness(m_pressFoot ? 1.0f : 1.25f));
	g.fillEllipse(disc(rp));
	lit(plunger, rp);
	g.fillEllipse(disc(rp - 0.3f));
	g.setColour(plunger.withMultipliedBrightness(0.85f));
	for (float r = rp * 0.22f; r < rp - 0.4f; r += rp * 0.16f)
		g.drawEllipse(disc(r), 0.12f);
	g.setColour(plunger.withMultipliedBrightness(0.7f));
	g.drawEllipse(disc(0.7f), 0.25f);
	if (m_hoverFoot) {
		g.setColour(juce::Colour(0x30ffffff));
		g.drawEllipse(juce::Rectangle<float>(2 * rb + 1.2f, 2 * rb + 1.2f).withCentre({cx, cy}), 0.25f);
	}
}

// ====================================================================== bar

void HardwareView::setInputFromBar(float x)
{
	const auto track = lemus::panel::barSliderTrack(m_bar[m_barInput], kInputLabelWidth);
	setParamValue("input", (x - track.getX()) / track.getWidth());
}

juce::String HardwareView::status() const
{
	if (m_dragKnob >= 0)
		if (auto *p = m_proc.params().getParameter(kKnobParams[m_dragKnob]))
			return juce::String(kKnobNames[m_dragKnob]) + "  " + p->getCurrentValueAsText();
	if (m_proc.engaged())
		return "ON";
	return "BYPASSED: the footswitch is off (true bypass)";
}

void HardwareView::drawBar(juce::Graphics &g)
{
	namespace pf = lemus::panel;
	pf::drawBarBackground(g, m_bar);
	const auto *input = m_proc.params().getParameter("input");
	pf::drawBarSlider(g, m_bar[m_barInput], "INPUT", paramValue("input"), input ? input->getCurrentValueAsText() : juce::String(),
	                  m_hoverBar == m_barInput || m_dragInput, barMono(), kInputLabelWidth);
	pf::drawStatus(g, m_bar.status(), status(), barMono());
	pf::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == pf::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && !m_dragInput)
		pf::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

void HardwareView::paint(juce::Graphics &g)
{
	{
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		drawPedal(g);
		for (int k = 0; k < 3; ++k)
			drawKnob(g, k, paramValue(kKnobParams[k]), k == m_hoverKnob || k == m_dragKnob);
		drawFootswitch(g);
	}
	drawBar(g);
	const auto panel = getLocalBounds().toFloat().withTrimmedBottom(kBarHeight);
	if (m_help) {
		lemus::panel::drawHelp(g, panel, "RAT",
		                       {"Knobs        DISTORTION, FILTER (clockwise is darker), VOLUME",
		                        "Footswitch   click: on, or true bypass (the bar says which: the pedal has no LED)",
		                        "INPUT        gain in front of the pedal; 0 dBFS is +4 dBu at its jacks"},
		                       barMono(), false);
		return;
	}
	if (m_hoverKnob >= 0 && m_dragKnob < 0)
		if (auto *p = m_proc.params().getParameter(kKnobParams[m_hoverKnob])) {
			const auto &s = kScales[m_hoverKnob];
			lemus::panel::drawTooltip(g, juce::String(kKnobNames[m_hoverKnob]) + "  " + p->getCurrentValueAsText(),
			                          {(s.cx + kOriginX) * kPxPerMm, (s.cy + kOriginY + kKnob.skirtD / 2 + 4.5f) * kPxPerMm}, panel, barMono());
		}
	if (m_hoverFoot)
		lemus::panel::drawTooltip(g, m_proc.engaged() ? "ON (click to bypass)" : "BYPASSED (click to engage)",
		                          {(kFootswitch.x + kOriginX) * kPxPerMm, (kFootswitch.y + kOriginY + kFootswitch.bezelD / 2 + 2) * kPxPerMm}, panel,
		                          barMono());
}

// ====================================================================== interaction

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	const bool onPanel = e.position.y < float(kPanelHeight);
	const auto mm = toMm(e.position);
	const auto hover = [this] { return std::make_tuple(m_hoverKnob, m_hoverFoot, m_hoverBar); };
	const auto before = hover();
	m_hoverKnob = onPanel ? knobAt(mm) : -1;
	m_hoverFoot = onPanel && m_hoverKnob < 0 && onFootswitch(mm);
	m_hoverBar = onPanel ? -1 : m_bar.hit(e.position);
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverKnob = m_hoverBar = -1;
	m_hoverFoot = false;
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
		} else if (hit == m_barInput) {
			// as the other bars' sliders: the click sets it where it lands on the track
			m_dragInput = true;
			m_dragStartX = e.position.x;
			if (auto *p = m_proc.params().getParameter("input"))
				p->beginChangeGesture();
			setInputFromBar(e.position.x);
		}
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (const int k = knobAt(mm); k >= 0) {
		m_dragKnob = k;
		m_dragStartY = e.position.y;
		m_dragStartValue = paramValue(kKnobParams[k]);
		if (auto *p = m_proc.params().getParameter(kKnobParams[k]))
			p->beginChangeGesture();
	} else if (onFootswitch(mm)) {
		// a latching switch: it changes over as it goes down, and comes back up on release
		m_pressFoot = true;
		toggleFootswitch();
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
	if (m_dragKnob >= 0) {
		setParamValue(kKnobParams[m_dragKnob], m_dragStartValue + (m_dragStartY - e.position.y) / 260.0f * fine);
		repaint();
	} else if (m_dragInput) {
		// shift: a tenth as far from where the drag started, for small steps
		setInputFromBar(e.mods.isShiftDown() ? m_dragStartX + (e.position.x - m_dragStartX) * 0.1f : e.position.x);
		repaint();
	}
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_dragKnob >= 0)
		if (auto *p = m_proc.params().getParameter(kKnobParams[m_dragKnob]))
			p->endChangeGesture();
	if (m_dragInput)
		if (auto *p = m_proc.params().getParameter("input"))
			p->endChangeGesture();
	m_dragKnob = -1;
	m_dragInput = false;
	m_pressFoot = false;
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	const char *id = nullptr;
	if (e.position.y >= float(kPanelHeight))
		id = m_bar.hit(e.position) == m_barInput ? "input" : nullptr;
	else if (const int k = knobAt(toMm(e.position)); k >= 0)
		id = kKnobParams[k];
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
	if (e.position.y >= float(kPanelHeight))
		id = m_bar.hit(e.position) == m_barInput ? "input" : nullptr;
	else if (const int k = knobAt(toMm(e.position)); k >= 0)
		id = kKnobParams[k];
	if (id == nullptr)
		return;
	if (auto *p = m_proc.params().getParameter(id)) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.05f : 0.25f)));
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
	// Space works the footswitch in the standalone app; in a plugin it goes on to the host's transport.
	if (lemus::panel::spaceIsOurs(k)) {
		toggleFootswitch();
		return true;
	}
	return false;
}

} // namespace rat
