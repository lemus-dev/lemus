#include "HardwareView.h"
#include "Fonts.h"
#include "PanelData.h"

#include <Bbe362Fonts.h>

#include <cmath>
#include <tuple>

namespace bbe362 {

using namespace bbe362panel;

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

// The legends' Helvetica, stood in for by Nimbus Sans (fonts/README.md).
juce::Typeface::Ptr legendFace()
{
	static const auto face = juce::Typeface::createSystemTypefaceFor(Bbe362Fonts::NimbusSansRegular_ttf, size_t(Bbe362Fonts::NimbusSansRegular_ttfSize));
	return face;
}

// Text whose letters fill a measured ink box.
void drawInk(juce::Graphics &g, const juce::String &text, const Rect &ink)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(juce::Font(juce::FontOptions(legendFace()).withHeight(10.0f)), text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto b = p.getBounds();
	p.applyTransform(juce::AffineTransform::fromTargetPoints(b.getTopLeft(), {ink.x0, ink.y0}, b.getTopRight(), {ink.x1, ink.y0},
	                                                         b.getBottomLeft(), {ink.x0, ink.y1}));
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

// A black Phillips pan head.
void drawScrew(juce::Graphics &g, Pt c, float d)
{
	const auto r = juce::Rectangle<float>(d, d).withCentre({c.x, c.y});
	g.setColour(juce::Colours::black.withAlpha(0.4f));
	g.fillEllipse(r.translated(0.2f, 0.35f));
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4a4c), c.x - d / 3, c.y - d / 2, juce::Colour(0xff0c0c0d), c.x + d / 3, c.y + d / 2, false));
	g.fillEllipse(r);
	g.setColour(juce::Colour(0xff050505));
	const float a = d * 0.3f, w = d * 0.12f;
	g.drawLine(c.x - a, c.y, c.x + a, c.y, w);
	g.drawLine(c.x, c.y - a, c.x, c.y + a, w);
}

void drawTriangle(juce::Graphics &g, const Rect &r, bool left)
{
	juce::Path p;
	if (left)
		p.addTriangle(r.x0, r.cy(), r.x1, r.y0, r.x1, r.y1);
	else
		p.addTriangle(r.x1, r.cy(), r.x0, r.y0, r.x0, r.y1);
	g.fillPath(p);
}

const char *const kKnobNames[2] = {"LO CONTOUR", "PROCESS"};
// INPUT's label is short: its value ("-12.0 dB") gets the room (the RAT's).
constexpr float kInputLabelWidth = 52.0f;
} // namespace

HardwareView::HardwareView(Bbe362Processor &p) : m_proc(p)
{
	setWantsKeyboardFocus(true);
	m_barInput = m_bar.add(lemus::panel::Bar::kSlider, "INPUT: gain in front of the unit, to hit it harder or softer (0 dBFS is +8 dBu at its jacks). "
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

void HardwareView::toggle(const char *id)
{
	if (auto *p = m_proc.params().getParameter(id)) {
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
		p->endChangeGesture();
	}
}

const char *HardwareView::paramOf(int control) const
{
	switch (control) {
	case cLo: return "lo";
	case cProcess: return "process";
	case cFunction: return "function";
	case cPower: return "power";
	default: return nullptr;
	}
}

int HardwareView::controlAt(juce::Point<float> mm) const
{
	if (mm.getDistanceFrom({kLo.x, kLo.y}) < kDotR + 0.5f)
		return cLo;
	if (mm.getDistanceFrom({kProcess.x, kProcess.y}) < kDotR + 0.5f)
		return cProcess;
	if (juce::Rectangle<float>(kButton + 3, kButton + 3).withCentre({kFunction.x, kFunction.y}).contains(mm))
		return cFunction;
	if (box(kRockerBezel).expanded(1).contains(mm))
		return cPower;
	return cNone;
}

void HardwareView::timerCallback()
{
	const std::array<float, 8> now{paramValue("lo"), paramValue("process"), paramValue("function"), paramValue("power"),
	                               paramValue("input"), m_proc.clipLed(0), m_proc.clipLed(1), m_proc.lampsLit() ? 1.0f : 0.0f};
	if (now != m_shown) {
		m_shown = now;
		repaint();
	}
}

// ====================================================================== the panel

void HardwareView::drawPanel(juce::Graphics &g)
{
	const float pw = bbe362panel::kWidth, ph = bbe362panel::kHeight;
	// the plate, brushed black, catching a little light at the top
	g.setGradientFill(juce::ColourGradient(col(kPlate).brighter(0.12f), 0, 0, col(kPlate).darker(0.15f), 0, ph, false));
	g.fillRect(juce::Rectangle<float>(0, 0, pw, ph));

	// the end caps' bars, thinning inwards to their stair
	g.setColour(col(kCap));
	for (int side = 0; side < 2; ++side)
		for (int i = 0; i < kBars; ++i) {
			const float yc = kBarTop + (float(i) + 0.5f) * kBarPitch, end = barEnd(i);
			juce::Path p;
			constexpr int kSteps = 16;
			auto xAt = [&](float u) { return side == 0 ? u * end : pw - u * end; };
			auto half = [&](float u) { return 0.5f * kBarPitch * juce::jlimit(kBarDutyMin, kBarDutyMax, 1.40f - 1.29f * u); };
			p.startNewSubPath(xAt(0), yc - half(0));
			for (int k = 1; k <= kSteps; ++k) {
				const float u = float(k) / kSteps;
				p.lineTo(xAt(u), yc - half(u));
			}
			for (int k = kSteps; k >= 0; --k) {
				const float u = float(k) / kSteps;
				p.lineTo(xAt(u), yc + half(u));
			}
			p.closeSubPath();
			g.fillPath(p);
		}
	// the ears' slots
	g.setColour(juce::Colour(0xff0b0b0c));
	for (const auto &s : kSlots)
		g.fillRoundedRectangle(juce::Rectangle<float>(kSlotW, kSlotH).withCentre({s.x, s.y}), kSlotH / 2);
	for (const auto &s : kCapScrews)
		drawScrew(g, s, kScrewD);
	for (const auto &s : kPlateScrews)
		drawScrew(g, s, kScrewD);

	// the print
	g.setColour(col(kInk));
	for (const auto &l : kLegends)
		drawInk(g, l.text, l.ink);
	drawTriangle(g, kArrowOn, true);
	drawTriangle(g, kArrowOff, false);
	g.drawLine(kRuleX0, kRuleY, kRuleX1, kRuleY, kRuleW);
	g.drawLine(kRuleX0, kCornerTop, kRuleX0, kRuleY + kRuleW / 2, kRuleW);
	g.drawLine(kRuleX1, kFunction.y + kButton / 2 + 0.6f, kRuleX1, kRuleY + kRuleW / 2, kRuleW);
	for (float x : kTicks)
		g.drawLine(x, kTickTop, x, kRuleY, kRuleW);
	g.drawLine(kTopRuleX0, kTopRuleY, kTopRuleX1, kTopRuleY, kRuleW);
	g.drawLine(kTopRuleX1, kTopRuleY - kRuleW / 2, kTopRuleX1, kTopRuleDrop, kRuleW);
	// FUNCTION's icons: the cap standing up (OUT), and pushed down (IN), each on its base line
	{
		const auto out = box(kIconOut), in = box(kIconIn);
		g.fillRect(out.withTrimmedLeft(out.getWidth() * 0.2f).withTrimmedRight(out.getWidth() * 0.2f).withTrimmedBottom(out.getHeight() * 0.3f));
		g.fillRect(out.withTop(out.getBottom() - out.getHeight() * 0.18f));
		g.fillRect(in.withTrimmedLeft(in.getWidth() * 0.2f).withTrimmedRight(in.getWidth() * 0.2f).withTrimmedBottom(in.getHeight() * 0.55f));
		g.fillRect(in.withTop(in.getBottom() - in.getHeight() * 0.35f));
	}
	// the knobs' dots
	for (const auto c : {kLo, kProcess})
		for (int i = 0; i < kDots; ++i) {
			const float deg = -kSweepDeg + 2 * kSweepDeg * float(i) / float(kDots - 1);
			g.fillEllipse(juce::Rectangle<float>(kDotD, kDotD).withCentre(polar(c, kDotR, deg)));
		}

	// the brand marks
	drawMark(g, m_proc.artwork(), "model", box(kPlaceModel), col(kInk));
	drawMark(g, m_proc.artwork(), "process", box(kPlaceProcess), col(kInk));
	drawMark(g, m_proc.artwork(), "maker", box(kPlaceMaker), col(kInk));
}

void HardwareView::drawKnob(juce::Graphics &g, int which, float value, bool hot)
{
	const Pt c = which == 0 ? kLo : kProcess;
	const float deg = -kSweepDeg + 2 * kSweepDeg * value;
	const float r = kKnobD / 2;
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.fillEllipse(juce::Rectangle<float>(2 * r + 0.8f, 2 * r + 0.8f).withCentre({c.x + 0.4f, c.y + 0.8f}));
	g.setGradientFill(juce::ColourGradient(col(kKnob).brighter(0.5f), c.x - r, c.y - r, col(kKnob), c.x + r * 0.6f, c.y + r * 0.6f, false));
	g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre({c.x, c.y}));
	// the flutes round the edge, turning with it
	g.setColour(juce::Colour(0xff2e2e32));
	for (int i = 0; i < 20; ++i) {
		const float a = deg + 18.0f * float(i);
		g.drawLine(juce::Line<float>(polar(c, r * 0.8f, a), polar(c, r * 0.99f, a)), 0.35f);
	}
	g.setColour(col(kKnob).brighter(0.15f));
	g.fillEllipse(juce::Rectangle<float>(1.5f * r, 1.5f * r).withCentre({c.x, c.y}));
	// the pointer: a wide white bar inlaid from the middle to the edge
	{
		juce::Path bar;
		bar.addRectangle(-0.9f, -r * 0.97f, 1.8f, r * 0.97f);
		bar.applyTransform(juce::AffineTransform::rotation(rad(deg)).translated(c.x, c.y));
		g.setColour(juce::Colour(0xfff2efe6));
		g.fillPath(bar);
	}
	if (hot) {
		g.setColour(juce::Colour(0x30ffffff));
		g.drawEllipse(juce::Rectangle<float>(2 * r + 1.2f, 2 * r + 1.2f).withCentre({c.x, c.y}), 0.3f);
	}
}

void HardwareView::drawLed(juce::Graphics &g, juce::Point<float> c, juce::Colour on, float level)
{
	const float d = kLedD;
	// the recess, then the lens: dark red when off, glowing with the current
	g.setColour(juce::Colour(0xff0a0a0a));
	g.fillEllipse(juce::Rectangle<float>(d + 1.0f, d + 1.0f).withCentre(c));
	const auto off = on.darker(2.2f).withMultipliedSaturation(0.7f);
	const auto lens = off.interpolatedWith(on, juce::jlimit(0.0f, 1.0f, level));
	g.setGradientFill(juce::ColourGradient(lens.brighter(0.4f), c.x - d / 4, c.y - d / 4, lens.darker(0.3f), c.x + d / 2, c.y + d / 2, true));
	g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(c));
	if (level > 0.02f) {
		g.setGradientFill(juce::ColourGradient(on.withAlpha(0.45f * level), c.x, c.y, on.withAlpha(0.0f), c.x + 2.6f * d, c.y, true));
		g.fillEllipse(juce::Rectangle<float>(5.2f * d, 5.2f * d).withCentre(c));
	}
}

void HardwareView::drawFunction(juce::Graphics &g, bool hot)
{
	const bool in = m_proc.functionIn();
	const auto bezel = juce::Rectangle<float>(kButton + 1.0f, kButton + 1.0f).withCentre({kFunction.x, kFunction.y});
	g.setColour(juce::Colour(0xff0a0a0a));
	g.fillRoundedRectangle(bezel, 0.5f);
	// IN: the cap pushed down into the panel, smaller and shadowed; OUT: standing proud
	const float s = in ? kButton - 0.5f : kButton;
	const auto cap = juce::Rectangle<float>(s, s).withCentre({kFunction.x, kFunction.y + (in ? 0.1f : -0.15f)});
	const auto red = col(kButtonRed);
	g.setGradientFill(juce::ColourGradient(red.brighter(in ? 0.05f : 0.3f), cap.getX(), cap.getY(), red.darker(in ? 0.5f : 0.25f), cap.getRight(),
	                                       cap.getBottom(), false));
	g.fillRoundedRectangle(cap, 0.4f);
	g.setColour(red.brighter(0.5f).withAlpha(in ? 0.15f : 0.35f));
	g.drawRoundedRectangle(cap.reduced(0.5f), 0.3f, 0.25f);
	if (hot) {
		g.setColour(juce::Colour(0x30ffffff));
		g.drawRoundedRectangle(bezel.expanded(0.6f), 0.6f, 0.3f);
	}
}

void HardwareView::drawPower(juce::Graphics &g, bool hot)
{
	const auto bezel = box(kRockerBezel), rocker = box(kRocker);
	g.setColour(juce::Colours::black.withAlpha(0.4f));
	g.fillRoundedRectangle(bezel.translated(0.3f, 0.5f), 0.8f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2a2c), 0, bezel.getY(), juce::Colour(0xff0e0e10), 0, bezel.getBottom(), false));
	g.fillRoundedRectangle(bezel, 0.8f);
	g.setColour(juce::Colour(0xff050506));
	g.fillRect(rocker.expanded(0.4f));
	// the rocker: the side pressed in is the darker, the other catches the light (ON on the left)
	const bool on = m_proc.powered();
	const auto left = rocker.withWidth(rocker.getWidth() / 2), right = rocker.withTrimmedLeft(rocker.getWidth() / 2);
	const auto pressed = on ? left : right, proud = on ? right : left;
	g.setColour(juce::Colour(0xff111113));
	g.fillRect(pressed);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3a3d), proud.getX(), 0, juce::Colour(0xff1a1a1c), proud.getRight(), 0, !on));
	g.fillRect(proud);
	g.setColour(juce::Colour(0xff050506));
	g.drawLine(rocker.getCentreX(), rocker.getY(), rocker.getCentreX(), rocker.getBottom(), 0.3f);
	if (hot) {
		g.setColour(juce::Colour(0x30ffffff));
		g.drawRoundedRectangle(bezel.expanded(0.6f), 1.0f, 0.3f);
	}
}

// ====================================================================== bar

juce::String HardwareView::status() const
{
	if (!m_proc.powered())
		return "POWER off";
	if (m_drag == cLo || m_drag == cProcess)
		return tooltipFor(m_drag);
	return m_proc.functionIn() ? "FUNCTION IN: the BBE process" : "FUNCTION OUT: bypassed";
}

juce::String HardwareView::tooltipFor(int control) const
{
	switch (control) {
	case cLo:
	case cProcess:
		if (auto *p = m_proc.params().getParameter(paramOf(control)))
			return juce::String(kKnobNames[control]) + "  " + p->getCurrentValueAsText();
		return {};
	case cFunction: return m_proc.functionIn() ? "FUNCTION IN: the BBE process (click: OUT, bypass)" : "FUNCTION OUT: bypass (click: IN)";
	case cPower: return m_proc.powered() ? "POWER on (click: off)" : "POWER off (click: on)";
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
		drawPanel(g);
		drawKnob(g, 0, paramValue("lo"), m_hover == cLo || m_drag == cLo);
		drawKnob(g, 1, paramValue("process"), m_hover == cProcess || m_drag == cProcess);
		const bool lit = m_proc.lampsLit();
		drawLed(g, {kClipA.x, kClipA.y}, col(kLedRedOn), lit ? m_proc.clipLed(0) : 0.0f);
		drawLed(g, {kClipB.x, kClipB.y}, col(kLedRedOn), lit ? m_proc.clipLed(1) : 0.0f);
		// FUNCTION's LED: green for IN, red for OUT (S1B straight to the LED, R2 and R3)
		drawLed(g, {kFunctionLed.x, kFunctionLed.y}, m_proc.functionIn() ? col(kLedGreenOn) : col(kLedRedOn), lit ? 1.0f : 0.0f);
		drawFunction(g, m_hover == cFunction);
		drawPower(g, m_hover == cPower);
	}
	drawBar(g);
	const auto panel = getLocalBounds().toFloat().withTrimmedBottom(kBarHeight);
	if (m_help) {
		lemus::panel::drawHelp(g, getLocalBounds().toFloat(), "362",
		                       {"LO CONTOUR      bass boost, up to about 9 dB at 50 Hz",
		                        "PROCESS         high-band boost, up to about 8 dB at 5 kHz",
		                        "Knob values     the dots: 1 at MIN, 9 at MAX",
		                        "FUNCTION        click: IN (green) or OUT, bypassed (red)",
		                        "POWER           click: on or off",
		                        "CLIP A, B       light as the outputs near their limit",
		                        "INPUT           gain in front of the unit; 0 dBFS is +8 dBu at its jacks"},
		                       barMono(), false); // no keys
		return;
	}
	if (m_hover != cNone && m_drag == cNone) {
		const Pt c = m_hover == cLo ? kLo : m_hover == cProcess ? kProcess : m_hover == cFunction ? kFunction : Pt{kRocker.cx(), kRocker.cy()};
		lemus::panel::drawTooltip(g, tooltipFor(m_hover), {c.x * kPxPerMm, (c.y + 9) * kPxPerMm}, panel, barMono());
	}
}

// ====================================================================== interaction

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
		} else if (hit == m_barInput) {
			// as the other bars' sliders: the click sets it where it lands on the track
			m_dragInput = true;
			m_dragStart = e.position.x;
			if (auto *p = m_proc.params().getParameter("input"))
				p->beginChangeGesture();
			setInputFromBar(e.position.x);
		}
		repaint();
		return;
	}
	const int c = controlAt(toMm(e.position));
	if (c == cLo || c == cProcess) {
		m_drag = c;
		m_dragStart = e.position.y;
		m_dragStartValue = paramValue(paramOf(c));
		if (auto *p = m_proc.params().getParameter(paramOf(c)))
			p->beginChangeGesture();
	} else if (c == cFunction || c == cPower) {
		toggle(paramOf(c));
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
	if (m_drag == cLo || m_drag == cProcess) {
		setParamValue(paramOf(m_drag), m_dragStartValue + (m_dragStart - e.position.y) / 200.0f * fine);
		repaint();
	} else if (m_dragInput) {
		// shift: a tenth as far from where the drag started, for small steps
		setInputFromBar(e.mods.isShiftDown() ? m_dragStart + (e.position.x - m_dragStart) * 0.1f : e.position.x);
		repaint();
	}
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (const char *id = m_drag >= 0 ? paramOf(m_drag) : m_dragInput ? "input" : nullptr)
		if (auto *p = m_proc.params().getParameter(id))
			p->endChangeGesture();
	m_drag = cNone;
	m_dragInput = false;
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	const char *id = nullptr;
	if (e.position.y >= float(kPanelHeight))
		id = m_bar.hit(e.position) == m_barInput ? "input" : nullptr;
	else if (const int c = controlAt(toMm(e.position)); c == cLo || c == cProcess)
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
	if (e.position.y >= float(kPanelHeight))
		id = m_bar.hit(e.position) == m_barInput ? "input" : nullptr;
	else if (const int c = controlAt(toMm(e.position)); c == cLo || c == cProcess)
		id = paramOf(c);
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
	return false;
}

} // namespace bbe362
