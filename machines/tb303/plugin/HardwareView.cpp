#include "HardwareView.h"
#include "Fonts.h"
#include "PanelData.h"
#include "PowerSwitch.h"
#include "TracidPanel.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string_view>
#include <vector>

using tb303::Machine;
using namespace panel;

namespace {
constexpr float kPi = juce::MathConstants<float>::pi;
const lemus::panel::Mono kMono = [](float size, int weight) { return fonts::mono(size, fonts::Weight(weight)); };

juce::Colour col(uint32_t argb) { return juce::Colour(argb); }

// The standalone app has no transport to follow: no SYNC: HOST there (a session's goes off as it loads),
// RUN/STOP and TEMPO run the 303. The app's type: a 303 the host makes later has no wrapperType.
bool standalone() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }

const Element &el(int i) { return elements[i]; }

int findElement(const char *id)
{
	for (int i = 0; i < kElementCount; ++i)
		if (std::strcmp(elements[i].id, id) == 0)
			return i;
	jassertfalse;
	return 0;
}

juce::Rectangle<float> boxOf(const Element &e) { return {e.x0, e.y0, e.x1 - e.x0, e.y1 - e.y0}; }
juce::Point<float> centreOf(const Element &e) { return {0.5f * (e.x0 + e.x1), 0.5f * (e.y0 + e.y1)}; }

// Panel legends. Helvetica's cap height is about 0.717 of the font height.
juce::Font legendFont(PFont f, float capH)
{
	switch (f) {
	case PFont::HelvBold:
		return juce::Font(juce::FontOptions("Helvetica Neue", capH / 0.717f, juce::Font::bold));
	case PFont::HelvRegular:
		return juce::Font(juce::FontOptions("Helvetica Neue", capH / 0.717f, juce::Font::plain));
	case PFont::TimesBold:
		return juce::Font(juce::FontOptions("Times New Roman", capH / 0.662f, juce::Font::bold));
	case PFont::TimesBoldItalic:
	case PFont::Segno:
		return juce::Font(juce::FontOptions("Times New Roman", capH / 0.662f, juce::Font::bold | juce::Font::italic));
	case PFont::HelvMedium:
	default:
		return juce::Font(juce::FontOptions("Helvetica Neue", capH / 0.717f, juce::Font::plain).withStyle("Medium"));
	}
}

// A legend as glyph paths, baseline at y = 0. '#' is drawn as the panel's raised, smaller sharp sign.
juce::Path legendPath(const juce::String &text, const juce::Font &font)
{
	const int sharp = text.indexOfChar('#');
	const juce::String before = sharp >= 0 ? text.substring(0, sharp) : text;
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, before, 0, 0);
	juce::Path p;
	ga.createPath(p);
	float w = before.isEmpty() ? 0.0f : ga.getBoundingBox(0, -1, true).getRight();
	if (sharp >= 0) {
		// As the photo's keys: the sharp 1.17x the cap height, from 0.16 cap above the baseline to 0.33 cap
		// over the letters, its ink 0.2-0.3 mm from the letter's (2026-12-21; 0.64x, top-aligned, before).
		const juce::Font sf = font.withHeight(font.getHeight() * 1.2f);
		juce::GlyphArrangement gs;
		const float capH = font.getHeight() * 0.717f;
		gs.addLineOfText(sf, "#", w, -0.16f * capH);
		juce::Path ps;
		gs.createPath(ps);
		p.addPath(ps);
		w = gs.getBoundingBox(0, -1, true).getRight();
		if (sharp + 1 < text.length()) {
			juce::GlyphArrangement ga2;
			ga2.addLineOfText(font, text.substring(sharp + 1), w, 0);
			juce::Path p2;
			ga2.createPath(p2);
			p.addPath(p2);
		}
	}
	return p;
}

// Draws a legend with its cap height centred in box, at sx times the font's own width.
void drawLegendPath(juce::Graphics &g, const juce::String &text, juce::Rectangle<float> box, juce::Font font, juce::Colour c,
                    float sx = 1.0f)
{
	juce::Path p = legendPath(text, font);
	const auto bb = p.getBounds();
	if (bb.isEmpty())
		return;
	const float capH = font.getHeight() * 0.717f;
	// Baseline so the cap height is centred in the box.
	const float baseline = box.getCentreY() + capH * 0.5f;
	p.applyTransform(juce::AffineTransform::translation(-bb.getCentreX(), 0)
	                     .scaled(sx, 1.0f)
	                     .translated(box.getCentreX(), baseline));
	g.setColour(c);
	g.fillPath(p);
}

// A Text legend's width: one per typeface and size. Each legend used to be fitted to the width measured
// off the photo (0.78-1.25x), so letters of one typeface came out different widths: C# and D# stretched
// 10-25 % beside a plain C and D, where on the panel the C of C# is a plain C. Now the legends of one font
// and cap height share the median of their words' measured/natural widths; a single character, or a
// note and its sharp (the '#' is drawn, not measured), takes its set's width: the font's own where the
// set has no words (the note keys, the pattern digits).
float legendWidthScale(int index)
{
	static const std::vector<float> scales = [] {
		const auto set = [](const Element &e) { return std::make_pair(int(e.font), juce::roundToInt(e.capH * 100.0f)); };
		std::map<std::pair<int, int>, std::vector<float>> words;
		for (int i = 0; i < kElementCount; ++i) {
			const Element &e = elements[i];
			const juce::String text(e.label);
			if (e.type != PType::Text || text.removeCharacters("#").length() < 2)
				continue;
			const auto bb = legendPath(text, legendFont(e.font, e.capH)).getBounds();
			if (bb.getWidth() > 0)
				words[set(e)].push_back((e.x1 - e.x0) / bb.getWidth());
		}
		std::vector<float> s(kElementCount, 1.0f);
		for (int i = 0; i < kElementCount; ++i) {
			const auto it = words.find(set(elements[i]));
			if (elements[i].type != PType::Text || it == words.end())
				continue;
			auto r = it->second;
			std::sort(r.begin(), r.end());
			const size_t n = r.size();
			const float median = n % 2 ? r[n / 2] : 0.5f * (r[n / 2 - 1] + r[n / 2]);
			s[i] = juce::jlimit(0.78f, 1.25f, median);
		}
		return s;
	}();
	return scales[index];
}


// Small note glyph: head centre (x, y), stem up of height h, n flags.
void noteGlyph(juce::Path &p, float x, float y, float h, int flags, bool filled = true)
{
	const float hw = h * 0.22f, hh = h * 0.15f;
	juce::Path head;
	head.addEllipse(-hw, -hh, 2 * hw, 2 * hh);
	head.applyTransform(juce::AffineTransform::rotation(-0.35f).translated(x, y));
	if (filled)
		p.addPath(head);
	const float sx = x + hw * 0.92f;
	p.addRectangle(sx - h * 0.035f, y - h, h * 0.07f, h);
	for (int i = 0; i < flags; ++i) {
		juce::Path f;
		const float fy = y - h + i * h * 0.22f;
		f.startNewSubPath(sx, fy);
		f.cubicTo(sx + h * 0.08f, fy + h * 0.15f, sx + h * 0.33f, fy + h * 0.22f, sx + h * 0.22f, fy + h * 0.45f);
		f.cubicTo(sx + h * 0.27f, fy + h * 0.25f, sx + h * 0.06f, fy + h * 0.2f, sx, fy + h * 0.14f);
		f.closeSubPath();
		p.addPath(f);
	}
}
} // namespace

// ====================================================================== setup

HardwareView::HardwareView(TB303Processor &p) : m_proc(p)
{
	setSize(kWidth, kHeight);
	setWantsKeyboardFocus(true);
	setOpaque(true);

	auto knob = [this](const char *id, const char *param) { m_knobs.push_back({findElement(id), param}); };
	knob("knob_tuning", "tuning");
	knob("knob_cutoff", "cutoff");
	knob("knob_resonance", "resonance");
	knob("knob_envmod", "envmod");
	knob("knob_decay", "decay");
	knob("knob_accent", "accent");
	knob("knob_tempo", "tempo");
	knob("knob_volume", "volume");
	m_switches.push_back({findElement("switch_patt_group"), TB303Processor::kTrackId, {-105, -75, -45, -15, 15, 45, 75}});
	m_switches.push_back({findElement("switch_mode"), TB303Processor::kModeId, {45, 75, 105, 135}});

	auto key = [this](const char *id, int k) { m_keys.push_back({findElement(id), k}); };
	key("key_C", int(Machine::Key::C));
	key("key_Cs", int(Machine::Key::Cs));
	key("key_D", int(Machine::Key::D));
	key("key_Ds", int(Machine::Key::Ds));
	key("key_E", int(Machine::Key::E));
	key("key_F", int(Machine::Key::F));
	key("key_Fs", int(Machine::Key::Fs));
	key("key_G", int(Machine::Key::G));
	key("key_Gs", int(Machine::Key::Gs));
	key("key_A", int(Machine::Key::A));
	key("key_As", int(Machine::Key::As));
	key("key_B", int(Machine::Key::B));
	key("key_C2", int(Machine::Key::C2));
	key("key_down", int(Machine::Key::Down));
	key("key_up", int(Machine::Key::Up));
	key("key_accent", int(Machine::Key::Accent));
	key("key_slide", int(Machine::Key::Slide));
	key("key_function", int(Machine::Key::Function));
	key("key_pitch_mode", int(Machine::Key::PitchMode));
	key("key_time_mode", int(Machine::Key::TimeMode));
	key("key_pattern_clear", int(Machine::Key::PatternClear));
	key("key_back", int(Machine::Key::Back));
	key("key_tap", int(Machine::Key::Tap));
	key("key_run_stop", -1);
	m_held.reset(m_keys.size(), [this](int i, bool down) {
		const int k = m_keys[size_t(i)].key;
		if (k < 0) { // RUN/STOP acts on the press
			if (down)
				m_proc.toggleRun();
		} else {
			m_proc.setKey(Machine::Key(k), down);
		}
		repaint();
	});
	using Bar = lemus::panel::Bar;
	if (!standalone() || p.romLoaded()) // (without the ROM no pattern can play)
		m_barSync = m_bar.add(Bar::kSyncList, lemus::panel::syncTip("the 303", "run from the DAW's transport (DIN sync)", standalone()));
	m_barService = m_bar.add(Bar::kService);

	auto led = [this](const char *id, Machine::Led l) { m_leds.push_back({findElement(id), l}); };
	led("led_pitch_mode", Machine::Led::PitchMode);
	led("led_time_mode", Machine::Led::TimeMode);
	led("led_function", Machine::Led::Function);
	led("led_run", Machine::Led::Run);
	led("led_C", Machine::Led::C);
	led("led_Cs", Machine::Led::Cs);
	led("led_D", Machine::Led::D);
	led("led_Ds", Machine::Led::Ds);
	led("led_E", Machine::Led::E);
	led("led_F", Machine::Led::F);
	led("led_Fs", Machine::Led::Fs);
	led("led_G", Machine::Led::G);
	led("led_Gs", Machine::Led::Gs);
	led("led_A", Machine::Led::A);
	led("led_As", Machine::Led::As);
	led("led_B", Machine::Led::B);
	led("led_C2", Machine::Led::C2);
	led("led_down", Machine::Led::Down);
	led("led_up", Machine::Led::Up);
	led("led_accent", Machine::Led::Accent);
	led("led_slide", Machine::Led::Slide);

	// The brand marks come from the user's artwork (the Artwork pop-up's files, or an older
	// tb303.svg pack); without it the panel has none. Their ids are the panel's logo ids without
	// "logo_".
	for (const auto &mark : p.artwork().marks())
		m_logos["logo_" + mark.id.toStdString()] = mark;

	m_trim = juce::jlimit(0, kUnit, int(p.params().state.getProperty("serviceTrim", m_trim)));
	setService(bool(p.params().state.getProperty("service", false)));
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	m_proc.setScopeOn(false);
	releaseAllKeys();
}

// ====================================================================== parameters

float HardwareView::paramValue(const char *id) const
{
	if (auto *p = m_proc.params().getParameter(id))
		return p->getValue();
	return 0;
}

void HardwareView::setParamValue(const char *id, float v)
{
	if (auto *p = m_proc.params().getParameter(id))
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
}

juce::String HardwareView::paramText(const char *id) const
{
	if (auto *p = m_proc.params().getParameter(id))
		return p->getName(32) + "  " + p->getCurrentValueAsText();
	return {};
}

void HardwareView::pressKey(int keyIndex, bool down)
{
	m_held.set(keyIndex, down);
}

void HardwareView::releaseAllKeys()
{
	m_held.releaseAll(true);
}

void HardwareView::timerCallback()
{
	const auto snap = m_proc.snapshot();
	if (m_service) { // SERVICE's scope sweeps
		m_snap = snap;
		updateScope();
		repaint();
		m_shownAny = false;
		return;
	}
	// Repaint only what changed, so an open window at rest draws nothing (it drew the whole panel 30
	// times a second: GitHub #9). An LED and the bar's readings on their own; the whole panel when
	// POWER, the ROM or a parameter (a session load, the host's automation) changes, and once a
	// resized window has settled (the still parts drawn again at its scale).
	const bool rom = m_proc.romLoaded();
	const bool rescale = m_static.isValid() && std::abs(m_lastPhys - m_staticScale) > 0.01f &&
	                     juce::Time::getMillisecondCounter() - m_resizedAt >= 200;
	bool all = !m_shownAny || snap.powered != m_snap.powered || rom != m_shownRom || rescale;
	const auto &ps = m_proc.getParameters();
	m_shownParams.resize(size_t(ps.size()), -1.0f);
	for (int i = 0; i < ps.size(); ++i) {
		const float v = ps[i]->getValue();
		all = all || v != m_shownParams[size_t(i)];
		m_shownParams[size_t(i)] = v;
	}
	// An LED redraws when it moves visibly (past 1/32 of full, or its glow comes or goes): the
	// firmware's bus traffic moves the LEDs PC0-3 drive by a percent or two from one look to the next.
	auto snapLeds = snap;
	std::vector<juce::Rectangle<int>> leds;
	for (const auto &l : m_leds) {
		auto &now = snapLeds.leds[size_t(l.led)];
		const float was = m_snap.leds[size_t(l.led)];
		if (all || std::abs(now - was) > 1.0f / 32 || (now > 0.02f) != (was > 0.02f)) {
			const auto c = centreOf(el(l.element));
			leds.push_back((juce::Rectangle<float>(10.0f, 10.0f).withCentre(c) * kPxPerMm).expanded(2.0f).getSmallestIntegerContainer());
		} else {
			now = was; // drawn as it was
		}
	}
	m_snap = snapLeds;
	const auto status = statusText();
	const bool bar = status != m_shownStatus;
	m_shownStatus = status;
	m_shownAny = true;
	m_shownRom = rom;
	if (all) {
		repaint();
		return;
	}
	for (const auto &r : leds)
		repaint(r);
	if (bar)
		repaint(0, kPanelHeight, kWidth, kBarHeight);
}

// ====================================================================== static artwork

void HardwareView::drawElement(juce::Graphics &g, int index)
{
	const Element &e = el(index);
	const auto box = boxOf(e);
	switch (e.type) {
	case PType::Case:
		break;
	case PType::Region: {
		g.setColour(col(e.colour));
		g.fillRect(box);
		break;
	}
	case PType::Fill: {
		g.setColour(col(e.colour));
		if (e.corner > 0) {
			// Bottom corners rounded (printed keys and bands).
			juce::Path p;
			p.addRoundedRectangle(box.getX(), box.getY(), box.getWidth(), box.getHeight(), e.corner, e.corner, false, false, true, true);
			g.fillPath(p);
		} else {
			g.fillRect(box);
		}
		break;
	}
	case PType::Outline:
		g.setColour(col(e.colour));
		if (std::strcmp(e.id, "box_function") == 0) {
			// The FUNCTION box's right edge stops where the PATTERN band's keyline takes over.
			juce::Path p;
			p.startNewSubPath(e.x0, e.y1);
			p.lineTo(e.x0, e.y0);
			p.lineTo(e.x1, e.y0);
			p.lineTo(e.x1, 111.23f);
			g.strokePath(p, juce::PathStrokeType(e.stroke));
		} else {
			g.drawRect(box, e.stroke);
		}
		break;
	case PType::Line: {
		// The rule between the tb303 and computer_controlled marks goes with them: without either
		// (no artwork for them) it would stand on its own.
		if (std::string_view(e.id) == "rule_tb303" && m_logos.count("logo_tb303") == 0 && m_logos.count("logo_computer_controlled") == 0)
			break;
		juce::Path p;
		for (int i = 0; i < e.pointCount; ++i) {
			const float x = points[2 * (e.pointStart + i)], y = points[2 * (e.pointStart + i) + 1];
			if (i == 0)
				p.startNewSubPath(x, y);
			else
				p.lineTo(x, y);
		}
		g.setColour(col(e.colour));
		if (e.pointCount > 2)
			p = p.createPathWithRoundedCorners(1.4f); // printed keylines turn with rounded corners
		g.strokePath(p, juce::PathStrokeType(e.stroke, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
		break;
	}
	case PType::LabelBox: {
		g.setColour(col(e.colour));
		g.fillRect(box);
		const float capH = juce::jmin(box.getHeight() * 0.64f, 2.3f);
		drawLegendPath(g, juce::String(e.label), box.reduced(box.getWidth() * 0.12f, 0), legendFont(e.font, capH),
		               col(e.textColour));
		break;
	}
	case PType::OutlineBox: {
		g.setColour(col(e.colour));
		g.drawRect(box, e.stroke);
		const juce::String label(e.label);
		if (e.font == PFont::Segno) {
			// Segno: a slanted S with a slash and two dots.
			const auto c = box.getCentre();
			const float h = box.getHeight() * 0.72f;
			juce::Path s;
			juce::GlyphArrangement ga;
			ga.addLineOfText(legendFont(PFont::TimesBoldItalic, h * 0.75f), "S", 0, 0);
			ga.createPath(s);
			const auto bb = s.getBounds();
			s.applyTransform(juce::AffineTransform::translation(c.x - bb.getCentreX(), c.y - bb.getCentreY()));
			g.fillPath(s);
			g.drawLine(c.x - h * 0.32f, c.y + h * 0.42f, c.x + h * 0.32f, c.y - h * 0.42f, h * 0.07f);
			g.fillEllipse(c.x - h * 0.42f - h * 0.06f, c.y + h * 0.05f - h * 0.06f, h * 0.12f, h * 0.12f);
			g.fillEllipse(c.x + h * 0.42f - h * 0.06f, c.y - h * 0.05f - h * 0.06f, h * 0.12f, h * 0.12f);
		} else {
			const float capH = e.font == PFont::TimesBoldItalic ? box.getHeight() * 0.56f : 1.9f;
			drawLegendPath(g, label, box.reduced(box.getWidth() * (e.font == PFont::TimesBoldItalic ? 0.14f : 0.06f), 0),
			               legendFont(e.font, capH), col(e.colour));
		}
		break;
	}
	case PType::Text: {
		juce::String label(e.label);
		drawLegendPath(g, label, box, legendFont(e.font, e.capH), col(e.colour), legendWidthScale(index));
		break;
	}
	case PType::Symbol: {
		const juce::String label(e.label);
		const auto c = box.getCentre();
		g.setColour(col(e.colour));
		if (label == "square") {
			g.fillRect(box);
		} else if (label == "dot") {
			g.fillEllipse(box);
		} else if (label.startsWith("filled triangle")) {
			juce::Path t;
			t.addTriangle(box.getX(), box.getBottom(), box.getRight(), box.getBottom(), c.x, box.getY());
			g.fillPath(t);
		} else if (label.startsWith("sawtooth")) {
			juce::Path p;
			const float w = box.getWidth(), h = box.getHeight();
			p.startNewSubPath(box.getX(), box.getBottom());
			for (int i = 0; i < 2; ++i) {
				const float x = box.getX() + i * w / 2;
				p.lineTo(x, box.getY());
				p.lineTo(x + w / 2, box.getBottom());
			}
			(void)h;
			g.strokePath(p, juce::PathStrokeType(0.42f));
		} else if (label.startsWith("square-wave")) {
			juce::Path p;
			const float w = box.getWidth();
			float x = box.getX();
			p.startNewSubPath(x, box.getBottom());
			for (int i = 0; i < 2; ++i) {
				p.lineTo(x, box.getY());
				p.lineTo(x + w / 4, box.getY());
				p.lineTo(x + w / 4, box.getBottom());
				p.lineTo(x + w / 2, box.getBottom());
				x += w / 2;
			}
			g.strokePath(p, juce::PathStrokeType(0.42f));
		} else if (label.startsWith("filled dot")) {
			const float h = box.getHeight();
			g.fillEllipse(box.getX(), c.y - h * 0.12f, h * 0.28f, h * 0.28f);
			juce::Path n;
			noteGlyph(n, box.getRight() - h * 0.55f, box.getBottom() - h * 0.12f, h * 0.9f, 2);
			g.fillPath(n);
		} else if (label.startsWith("hollow dot")) {
			const float h = box.getHeight();
			g.drawEllipse(box.getX() + 0.15f, c.y - h * 0.1f, h * 0.24f, h * 0.24f, 0.18f);
			juce::Path n;
			noteGlyph(n, box.getRight() - h * 0.55f, box.getBottom() - h * 0.18f, h * 0.8f, 2);
			g.fillPath(n);
			juce::Path tie;
			tie.startNewSubPath(box.getRight() - h * 1.2f, box.getBottom() - h * 0.05f);
			tie.quadraticTo(box.getRight() - h * 0.8f, box.getBottom() + h * 0.12f, box.getRight() - h * 0.45f, box.getBottom() - h * 0.1f);
			g.strokePath(tie, juce::PathStrokeType(0.2f));
		} else if (label.startsWith("dash")) {
			const float h = box.getHeight();
			g.fillRect(box.getX(), c.y - 0.15f, h * 0.55f, 0.32f);
			// sixteenth rest: two flags on a slanted stem
			const float x = box.getRight() - h * 0.45f;
			juce::Path r;
			r.startNewSubPath(x + h * 0.25f, box.getY() + h * 0.1f);
			r.lineTo(x - h * 0.05f, box.getBottom());
			g.strokePath(r, juce::PathStrokeType(0.25f));
			for (int i = 0; i < 2; ++i) {
				const float fy = box.getY() + h * (0.15f + i * 0.3f);
				const float fx = x + h * 0.22f - i * h * 0.1f;
				g.fillEllipse(fx - h * 0.32f, fy, h * 0.18f, h * 0.18f);
				juce::Path f;
				f.startNewSubPath(fx - h * 0.25f, fy + h * 0.12f);
				f.quadraticTo(fx - h * 0.05f, fy + h * 0.15f, fx, fy);
				g.strokePath(f, juce::PathStrokeType(0.2f));
			}
		} else if (label.startsWith("three beamed")) {
			const float h = box.getHeight();
			juce::Path n;
			for (int i = 0; i < 3; ++i)
				noteGlyph(n, box.getX() + h * 0.25f + i * h * 0.4f, box.getY() + h * 0.58f, h * 0.5f, 0);
			n.addRectangle(box.getX() + h * 0.25f + h * 0.1f, box.getY() + h * 0.06f, h * 0.85f, h * 0.08f);
			g.fillPath(n);
			juce::Path br;
			const float by = box.getBottom() - h * 0.18f;
			br.startNewSubPath(box.getX() + h * 0.15f, by - h * 0.12f);
			br.lineTo(box.getX() + h * 0.15f, by);
			br.lineTo(box.getRight() - h * 0.15f, by);
			br.lineTo(box.getRight() - h * 0.15f, by - h * 0.12f);
			g.strokePath(br, juce::PathStrokeType(0.18f));
			drawLegendPath(g, "3", {c.x - 1.0f, by - 0.6f, 2.0f, 1.2f}, legendFont(PFont::HelvBold, 1.1f), col(e.colour));
		}
		break;
	}
	case PType::Logo: {
		// A place's own file as it looks, fitted to the mark's box; a pack's outline where it is,
		// in the print colour.
		auto it = m_logos.find(e.id);
		if (it != m_logos.end()) {
			if (it->second.picture != nullptr) {
				it->second.picture->drawWithin(g, box);
			} else {
				g.setColour(col(e.colour));
				g.fillPath(it->second.outline);
			}
		}
		break;
	}
	default:
		break;
	}
}

void HardwareView::renderStatic(juce::Graphics &g)
{
	// Case and the three surfaces.
	g.fillAll(juce::Colour(0xff2a2b2d));
	g.setColour(col(c_case_silver));
	g.fillRoundedRectangle(0, 0, panel::kWidth, panel::kHeight, 1.3f);

	for (int i = 0; i < kElementCount; ++i)
		if (el(i).type == PType::Region)
			drawElement(g, i);

	// Satin sheen and grain on the upper surfaces, a cooler sheen on the sub-panel.
	{
		juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.10f), 0, 0, juce::Colours::black.withAlpha(0.05f), 0, 70, false);
		g.setGradientFill(sheen);
		g.fillRect(0.0f, 0.0f, panel::kWidth, 69.98f);
		juce::ColourGradient sheen2(juce::Colours::white.withAlpha(0.07f), 0, 71.5f, juce::Colours::black.withAlpha(0.06f), 0, 135.4f, false);
		g.setGradientFill(sheen2);
		g.fillRect(2.39f, 71.55f, 295.86f, 63.82f);
	}
	// Seam between the tone strip and the middle section, and the step down to the sub-panel.
	g.setColour(col(c_seam_dark));
	g.fillRect(1.38f, 26.66f, 297.4f, 0.83f);
	g.setColour(col(c_seam_hilite));
	g.fillRect(1.38f, 27.49f, 297.4f, 0.3f);
	{
		juce::ColourGradient step(juce::Colour(0xff8d8d89), 0, 69.98f, juce::Colour(0xffb5b5b1), 0, 71.55f, false);
		g.setGradientFill(step);
		g.fillRect(1.01f, 69.98f, 297.98f, 1.57f);
		g.setColour(juce::Colours::white.withAlpha(0.6f));
		g.fillRect(2.39f, 71.45f, 295.86f, 0.18f);
		// shade along the sub-panel's left, right and front edges
		g.setColour(juce::Colours::black.withAlpha(0.12f));
		g.fillRect(2.39f, 71.55f, 0.6f, 63.82f);
		g.fillRect(297.65f, 71.55f, 0.6f, 63.82f);
		juce::ColourGradient front(juce::Colour(0xff8f8f8b), 0, 135.37f, juce::Colour(0xffa9a9a5), 0, 137.0f, false);
		g.setGradientFill(front);
		g.fillRect(0.0f, 135.37f, panel::kWidth, 1.63f);
		g.setColour(col(c_case_front_rim));
		g.fillRect(0.0f, 137.0f, panel::kWidth, 5.0f);
		g.setColour(juce::Colours::white.withAlpha(0.5f));
		g.fillRect(0.5f, 141.6f, panel::kWidth - 1, 0.2f);
	}

	// Print, in layer order.
	for (PType t : {PType::Fill, PType::Outline, PType::Line, PType::LabelBox, PType::OutlineBox, PType::Text, PType::Symbol, PType::Logo})
		for (int i = 0; i < kElementCount; ++i)
			if (el(i).type == t)
				drawElement(g, i);

	if (tracid())
		tb303::tracid::drawSticker(g);

	// Knob scales and wells.
	for (const auto &k : m_knobs) {
		const Element &e = el(k.element);
		const auto c = centreOf(e);
		const bool large = e.extra > 15;
		g.setColour(col(c_print_black));
		if (large) {
			for (int i = 0; i <= 20; ++i) {
				const float a = juce::degreesToRadians(-150.0f + 15.0f * i);
				const bool longTick = i % 2 == 0;
				const float r0 = 12.8f, r1 = longTick ? 14.83f : 13.72f;
				juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
				g.drawLine(l, 0.45f);
			}
		} else {
			for (int i = 0; i <= 10; ++i) {
				if (i == 5)
					continue; // the square marker
				const float a = juce::degreesToRadians(-150.0f + 30.0f * i);
				const float r0 = 8.66f, r1 = 10.41f;
				juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
				g.drawLine(l, 0.4f);
			}
		}
		// Chrome well rim and the dark gap.
		const float rw = (e.x1 - e.x0) * 0.5f;
		juce::ColourGradient rim(juce::Colour(0xfff4f4f2), c.x - rw, c.y - rw, juce::Colour(0xff8e8e8a), c.x + rw, c.y + rw, false);
		g.setGradientFill(rim);
		g.fillEllipse(c.x - rw, c.y - rw, 2 * rw, 2 * rw);
		g.setColour(col(c_bezel_gap));
		const float rg = rw - 0.95f;
		g.fillEllipse(c.x - rg, c.y - rg, 2 * rg, 2 * rg);
	}
	for (const auto &s : m_switches) {
		const Element &e = el(s.element);
		const auto c = centreOf(e);
		const float rw = (e.x1 - e.x0) * 0.5f;
		juce::ColourGradient rim(juce::Colour(0xfff4f4f2), c.x - rw, c.y - rw, juce::Colour(0xff8e8e8a), c.x + rw, c.y + rw, false);
		g.setGradientFill(rim);
		g.fillEllipse(c.x - rw, c.y - rw, 2 * rw, 2 * rw);
		g.setColour(col(c_bezel_gap));
		const float rg = rw - 0.95f;
		g.fillEllipse(c.x - rg, c.y - rg, 2 * rg, 2 * rg);
	}
	// Key cut-outs and LED sockets.
	for (const auto &k : m_keys) {
		const auto b = boxOf(el(k.element));
		g.setColour(col(c_key_hole));
		g.fillRoundedRectangle(b, 0.35f);
	}
	for (const auto &l : m_leds) {
		const Element &e = el(l.element);
		const auto c = centreOf(e);
		g.setColour(juce::Colours::black.withAlpha(0.55f));
		g.fillEllipse(c.x - 1.75f, c.y - 1.75f, 3.5f, 3.5f);
	}
}

// ====================================================================== live parts

namespace {

// How squarely a face turned to `dir` (clockwise from up) meets the light from the upper left, 0-1.
float lit(float dir)
{
	return 0.5f + 0.5f * std::cos(dir + kPi * 0.25f);
}

juce::Colour metal(float light)
{
	return juce::Colour(0xff5b5955).interpolatedWith(juce::Colour(0xfff0f0ed), light);
}

// A polished round base, lit from the upper left, with its shadow in the well.
void drawKnobBase(juce::Graphics &g, juce::Point<float> c, float r)
{
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillEllipse(c.x - r + 0.5f, c.y - r + 0.9f, 2 * r + 0.4f, 2 * r + 0.4f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xffdededb), c.x - r * 0.7f, c.y - r * 0.7f, juce::Colour(0xff83837f), c.x + r * 0.7f,
	                                       c.y + r * 0.7f, false));
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	g.setColour(juce::Colours::white.withAlpha(0.35f));
	g.drawEllipse(c.x - r + 0.12f, c.y - r + 0.12f, 2 * r - 0.24f, 2 * r - 0.24f, 0.2f);
}

constexpr float kLift = 0.55f; // mm the tops lean up the panel, seen from in front

// A sloping face's tone: below the satin top's whichever way it's turned, so the cut reads.
juce::Colour slope(float dir)
{
	return metal(0.06f + 0.5f * lit(dir));
}

// A satin top face: `p` is already turned into place round `c`.
void fillSatin(juce::Graphics &g, const juce::Path &p, juce::Point<float> c, float r, bool hover)
{
	juce::ColourGradient satin(juce::Colour(0xffe2e2df), c.x - r * 0.6f, c.y - r * 0.7f, juce::Colour(0xff9c9c98), c.x + r * 0.7f, c.y + r * 0.8f, true);
	satin.addColour(0.45, col(c_knob_cap));
	g.setGradientFill(satin);
	g.fillPath(p);
	g.setColour(juce::Colours::white.withAlpha(0.5f));
	g.strokePath(p, juce::PathStrokeType(0.16f));
	if (hover) {
		g.setColour(juce::Colour(0x30ffffff));
		g.fillPath(p);
	}
}

// The pointer groove down a sloping face, from its top to its foot.
void drawGroove(juce::Graphics &g, const juce::AffineTransform &turn, juce::Point<float> from, juce::Point<float> to, float w)
{
	const auto o = juce::Point<float>(0, 0).transformedBy(turn), side = (juce::Point<float>(1, 0).transformedBy(turn) - o) * (w * 0.5f);
	juce::Path dark;
	dark.startNewSubPath(from - side);
	dark.lineTo(from + side);
	dark.lineTo(to + side);
	dark.lineTo(to - side);
	dark.closeSubPath();
	g.setColour(juce::Colour(0xff252422));
	g.fillPath(dark);
	g.setColour(juce::Colours::white.withAlpha(0.45f));
	g.drawLine({from + side, to + side}, 0.16f);
}

} // namespace

// A round base, a knurled body tapering to a satin cap, and on the pointer's side a flat face sloping
// from the cap to the base: it cuts the cap straight, and the pointer is a groove down it. Sizes from
// two photos taken from above (docs/panel.md, section 6).
void HardwareView::drawKnob(juce::Graphics &g, const Knob &k, float v, bool hover)
{
	const Element &e = el(k.element);
	const auto c = centreOf(e);
	const bool large = e.extra > 15;
	const float angle = juce::degreesToRadians(-150.0f + 300.0f * v);
	if (tracid() && std::strcmp(k.param, "tuning") == 0) {
		tb303::tracid::drawShaft(g, c, angle, hover);
		return;
	}
	const float rBase = large ? 9.75f : 6.5f, rFoot = large ? 8.2f : 4.95f, rCap = large ? 7.1f : 4.05f;
	const float flat = rCap * (large ? 0.6f : 0.7f); // the cap's centre to its straight edge
	const int ridges = large ? 50 : 30;
	const auto top = c.translated(0.0f, -kLift);
	const auto turn = juce::AffineTransform::rotation(angle).translated(c.x, c.y), turnTop = turn.translated(0.0f, -kLift);

	drawKnobBase(g, c, rBase);
	g.setColour(juce::Colours::black.withAlpha(0.28f));
	g.fillEllipse(c.x - rFoot + 0.45f, c.y - rFoot + 0.6f, 2 * rFoot, 2 * rFoot);

	// The knurl.
	g.setColour(col(c_knob_knurl_dark));
	g.fillEllipse(c.x - rFoot, c.y - rFoot, 2 * rFoot, 2 * rFoot);
	for (int i = 0; i < ridges; ++i) {
		const float a0 = angle + 2 * kPi * (float(i) + 0.25f) / float(ridges), a1 = a0 + kPi / float(ridges);
		const auto at = [](juce::Point<float> o, float r, float a) { return o + juce::Point<float>(r * std::sin(a), -r * std::cos(a)); };
		juce::Path w;
		w.startNewSubPath(at(c, rFoot, a0));
		w.lineTo(at(c, rFoot, a1));
		w.lineTo(at(top, rCap * 0.97f, a1));
		w.lineTo(at(top, rCap * 0.97f, a0));
		w.closeSubPath();
		g.setColour(col(c_knob_knurl_dark).interpolatedWith(col(c_knob_knurl_light), 0.12f + 0.75f * lit(a0)));
		g.fillPath(w);
	}

	// The sloping face, where a plane from the cap's straight edge to the foot cuts the taper.
	juce::Path face;
	constexpr int steps = 12;
	for (int i = -steps; i <= steps; ++i) {
		const float t = 1.0f - std::abs(float(i)) / float(steps);
		const float r = rCap + (rFoot - rCap) * t, d = flat + (rFoot * 0.985f - flat) * t;
		const float x = std::sqrt(juce::jmax(0.0f, r * r - d * d));
		const auto p = [&](float side) { return juce::Point<float>(side * x, -d).transformedBy(turn).translated(0.0f, -kLift * (1.0f - t)); };
		if (i == -steps)
			face.startNewSubPath(p(-1));
		else
			face.lineTo(p(i <= 0 ? -1.0f : 1.0f));
		if (i == 0)
			face.lineTo(p(1));
	}
	face.closeSubPath();
	g.setColour(slope(angle));
	g.fillPath(face);
	g.setColour(juce::Colours::black.withAlpha(0.3f));
	g.strokePath(face, juce::PathStrokeType(0.14f));
	const float notch = large ? 1.25f : 1.0f;
	drawGroove(g, turn, juce::Point<float>(0, -flat).transformedBy(turnTop), juce::Point<float>(0, -rFoot * 0.985f).transformedBy(turn), notch * 0.6f);
	if (large)
		drawGroove(g, turn, juce::Point<float>(0, -rBase + 0.9f).transformedBy(turn), juce::Point<float>(0, -rBase + 0.05f).transformedBy(turn),
		           notch * 0.6f); // it goes on in the base's rim

	// The cap: a circle cut straight, the groove's end notched into the cut.
	juce::Path cap;
	const float half = std::acos(flat / rCap), depth = large ? 0.8f : 0.65f;
	cap.addCentredArc(0, 0, rCap, rCap, 0, half, 2 * kPi - half, true);
	cap.lineTo(-notch * 0.5f, -flat);
	cap.lineTo(-notch * 0.5f, -flat + depth);
	cap.lineTo(notch * 0.5f, -flat + depth);
	cap.lineTo(notch * 0.5f, -flat);
	cap.closeSubPath();
	cap.applyTransform(turnTop);
	juce::Path under;
	under.addRectangle(-notch * 0.5f, -flat - 0.05f, notch, depth + 0.05f);
	g.setColour(juce::Colour(0xff1e1d1b));
	g.fillPath(under, turnTop);
	fillSatin(g, cap, top, rCap, hover);
}

// A round base with a bar across it: a satin top, curved at the tail and cut straight at the pointer
// end, where a grooved face slopes down to the base; its sides are hollow (docs/panel.md, section 6).
void HardwareView::drawSwitch(juce::Graphics &g, const Switch &s, int pos, bool hover)
{
	const Element &e = el(s.element);
	const auto c = centreOf(e);
	const float rBase = e.extra * 0.5f;
	const float angle = juce::degreesToRadians(s.detentsDeg[size_t(juce::jlimit(0, int(s.detentsDeg.size()) - 1, pos))]);
	const auto turn = juce::AffineTransform::rotation(angle).translated(c.x, c.y), turnTop = turn.translated(0.0f, -kLift);
	constexpr float half = 3.45f, foot = 5.5f, front = 5.8f, tail = 8.8f; // half widths; the top's ends from the centre
	const float r = rBase - 0.15f;
	drawKnobBase(g, c, rBase);

	// The hollow sides, steep under the top and flattening into the base.
	for (const float side : {-1.0f, 1.0f}) {
		juce::Path p;
		const float in = std::asin((half - kLift) / r), out = std::asin(foot / r);
		p.addCentredArc(0, 0, r, r, 0, side * in, side * out, true);
		p.addCentredArc(0, 0, r, r, 0, side * (kPi - out), side * (kPi - in));
		p.closeSubPath();
		p.applyTransform(turn);
		const float light = lit(angle + side * kPi * 0.5f);
		const auto from = juce::Point<float>(side * half, 0).transformedBy(turn), to = juce::Point<float>(side * foot, 0).transformedBy(turn);
		juce::ColourGradient hollow(metal(0.9f * light), from, metal(0.35f + 0.5f * light), to, false);
		hollow.addColour(0.55, metal(0.1f + 0.85f * light));
		g.setGradientFill(hollow);
		g.fillPath(p);
		juce::Path edge;
		edge.startNewSubPath(side * foot, -std::sqrt(r * r - foot * foot));
		edge.lineTo(side * foot, std::sqrt(r * r - foot * foot));
		g.setColour(juce::Colours::white.withAlpha(0.45f));
		g.strokePath(edge, juce::PathStrokeType(0.18f), turn);
	}

	// The sloping face at the pointer end, and the sliver of the tail's.
	for (const bool pointer : {true, false}) {
		juce::Path p;
		const float a = std::asin(half / r), side = pointer ? half : -half, end = pointer ? -front : std::sqrt(tail * tail - half * half);
		p.addCentredArc(0, 0, r, r, 0, pointer ? -a : kPi - a, pointer ? a : kPi + a, true);
		p.applyTransform(turn);
		p.lineTo(juce::Point<float>(side, end).transformedBy(turnTop));
		p.lineTo(juce::Point<float>(-side, end).transformedBy(turnTop));
		p.closeSubPath();
		g.setColour(slope(pointer ? angle : angle + kPi));
		g.fillPath(p);
		g.setColour(juce::Colours::black.withAlpha(0.3f));
		g.strokePath(p, juce::PathStrokeType(0.14f));
	}
	drawGroove(g, turn, juce::Point<float>(0, -front).transformedBy(turnTop), juce::Point<float>(0, -r).transformedBy(turn), 0.65f);

	juce::Path top;
	const float a = std::asin(half / tail);
	constexpr float notch = 1.0f, depth = 0.7f;
	top.addCentredArc(0, 0, tail, tail, 0, kPi - a, kPi + a, true);
	top.lineTo(-half, -front);
	top.lineTo(-notch * 0.5f, -front);
	top.lineTo(-notch * 0.5f, -front + depth);
	top.lineTo(notch * 0.5f, -front + depth);
	top.lineTo(notch * 0.5f, -front);
	top.lineTo(half, -front);
	top.closeSubPath();
	top.applyTransform(turnTop);
	juce::Path under;
	under.addRectangle(-notch * 0.5f, -front - 0.05f, notch, depth + 0.05f);
	g.setColour(juce::Colour(0xff1e1d1b));
	g.fillPath(under, turnTop);
	fillSatin(g, top, c, tail, hover);
}

void HardwareView::drawKey(juce::Graphics &g, const Key &k, bool down)
{
	const Element &e = el(k.element);
	const auto hole = boxOf(e);
	const bool horizontal = hole.getWidth() > hole.getHeight() && e.extra < 0.5f;
	(void)horizontal;
	const float inset = 0.42f;
	auto cap = hole.reduced(inset);
	if (down)
		cap = cap.translated(0.1f, 0.25f);
	// side faces: the cap stands proud, its lower/right sides in shade
	g.setColour(col(c_keycap_shadow));
	g.fillRoundedRectangle(cap.translated(0.0f, down ? 0.15f : 0.55f), 0.45f);
	juce::ColourGradient face(down ? juce::Colour(0xffa8a8a5) : juce::Colour(0xffcfcfcc), cap.getX(), cap.getY(),
	                          down ? juce::Colour(0xff8f8f8c) : juce::Colour(0xffa9a9a6), cap.getRight(), cap.getBottom(), false);
	g.setGradientFill(face);
	g.fillRoundedRectangle(cap, 0.45f);
	// chamfer highlights
	g.setColour(col(c_keycap_hilite).withAlpha(down ? 0.35f : 0.85f));
	g.drawLine(cap.getX() + 0.4f, cap.getY() + 0.25f, cap.getRight() - 0.4f, cap.getY() + 0.25f, 0.3f);
	g.drawLine(cap.getX() + 0.25f, cap.getY() + 0.4f, cap.getX() + 0.25f, cap.getBottom() - 0.4f, 0.25f);
	g.setColour(col(c_keycap_shadow).withAlpha(0.7f));
	g.drawLine(cap.getX() + 0.4f, cap.getBottom() - 0.2f, cap.getRight() - 0.3f, cap.getBottom() - 0.2f, 0.3f);
	g.drawLine(cap.getRight() - 0.2f, cap.getY() + 0.4f, cap.getRight() - 0.2f, cap.getBottom() - 0.3f, 0.25f);
	// inner flat face
	juce::ColourGradient flat(juce::Colour(0xffc4c4c1), cap.getX(), cap.getY(), juce::Colour(0xffb0b0ad), cap.getX(), cap.getBottom(), false);
	g.setGradientFill(flat);
	g.fillRoundedRectangle(cap.reduced(0.7f), 0.3f);
	if (e.extra > 0.5f && !down) {
		// moulding line on the wide caps
		g.setColour(juce::Colours::black.withAlpha(0.12f));
		const float x = cap.getX() + cap.getWidth() * 0.75f;
		g.drawLine(x, cap.getY() + 0.8f, x, cap.getBottom() - 0.8f, 0.15f);
	}
}

void HardwareView::drawLed(juce::Graphics &g, const Led &l, float level)
{
	const Element &e = el(l.element);
	const auto c = centreOf(e);
	const float r = 1.5f;
	level = juce::jlimit(0.0f, 1.0f, level);
	const bool blue = tracid();
	const juce::Colour unlit = col(blue ? tb303::tracid::kLedUnlit : c_led_unlit), lit = col(blue ? tb303::tracid::kLedLit : c_led_lit);
	if (level > 0.02f) {
		const juce::Colour halo = blue ? col(tb303::tracid::kLedGlow) : lit;
		juce::ColourGradient glow(halo.withAlpha(0.55f * level), c.x, c.y, halo.withAlpha(0.0f), c.x + r * 3.2f, c.y, true);
		g.setGradientFill(glow);
		g.fillEllipse(c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);
	}
	const juce::Colour body = unlit.interpolatedWith(lit, level);
	// Brightened towards white as the red is, the blue goes pale: it keeps its hue, and its lit spot is a colour of its own.
	const juce::Colour top = blue ? body.withMultipliedBrightness(1.4f).interpolatedWith(col(tb303::tracid::kLedCore), level) : body.brighter(0.4f + 0.5f * level);
	juce::ColourGradient dome(top, c.x - r * 0.4f, c.y - r * 0.4f, body.darker(0.6f - 0.4f * level), c.x + r,
	                          c.y + r, true);
	g.setGradientFill(dome);
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	g.setColour(juce::Colours::white.withAlpha(0.55f));
	g.fillEllipse(c.x - r * 0.55f, c.y - r * 0.6f, r * 0.5f, r * 0.35f);
}

void HardwareView::drawWaveformSwitch(juce::Graphics &g, bool square)
{
	// Stand-in for the rear-panel slide switch, at the rear edge above the WAVEFORM glyphs.
	const juce::Rectangle<float> slot(32.45f, 0.15f, 5.5f, 1.55f);
	g.setColour(juce::Colour(0xff151515));
	g.fillRoundedRectangle(slot, 0.4f);
	const float w = 2.5f;
	juce::Rectangle<float> knob(square ? slot.getRight() - w - 0.18f : slot.getX() + 0.18f, slot.getY() + 0.18f, w, slot.getHeight() - 0.36f);
	juce::ColourGradient gk(juce::Colour(0xff6a6a6a), knob.getX(), knob.getY(), juce::Colour(0xff222222), knob.getX(), knob.getBottom(), false);
	g.setGradientFill(gk);
	g.fillRoundedRectangle(knob, 0.25f);
	g.setColour(juce::Colours::white.withAlpha(0.25f));
	for (int i = 1; i < 4; ++i)
		g.drawLine(knob.getX() + w * i / 4, knob.getY() + 0.2f, knob.getX() + w * i / 4, knob.getBottom() - 0.2f, 0.12f);
}

// ====================================================================== plugin bar

juce::Rectangle<float> HardwareView::barRect(BarItem i) const
{
	switch (i) {
	case BarItem::Sync: return m_bar[m_barSync];
	case BarItem::Service: return m_bar[m_barService];
	case BarItem::Help: return m_bar.help();
	}
	return {};
}

bool HardwareView::offFactory() const
{
	if (m_proc.unit() != tb303::Unit::Factory)
		return true;
	for (int i = 0; i < 6; ++i)
		if (!m_proc.trimAtFactory(i))
			return true;
	const auto *p = m_proc.params().getParameter(pickId(kPart));
	return std::abs(p->getValue() - p->getDefaultValue()) > 1e-4f;
}

void HardwareView::drawBar(juce::Graphics &g)
{
	namespace lp = lemus::panel;
	lp::drawBarBackground(g, m_bar);
	auto pill = [&](BarItem i, const juce::String &text, bool on, bool hover) { lp::drawPill(g, barRect(i), text, on, hover, kMono); };
	const auto sync = lp::syncOf(paramValue("sync"), m_proc.patterns());
	if (m_barSync >= 0)
		lp::drawSyncPill(g, barRect(BarItem::Sync), lp::syncText(sync), sync != lp::Sync::Off, m_hover.kind == HitKind::BarSync, kMono);
	pill(BarItem::Service, "SERVICE", m_service, m_hover.kind == HitKind::BarService);
	if (offFactory()) { // a measured unit, or one out of its factory trim or with the part moved: a dot on SERVICE
		const auto r = barRect(BarItem::Service);
		g.setColour(juce::Colour(0xffff8c1a));
		g.fillEllipse(r.getRight() - 13, r.getCentreY() - 3, 6, 6);
	}
	pill(BarItem::Help, "?", m_showHelp, m_hover.kind == HitKind::BarHelp);

	const bool held = m_held.anyLatched();
	lp::drawStatus(g, m_bar.status(), statusText(), kMono, !held || m_service ? lp::col::status : lp::col::accent);
}

// Status: clock source, tempo, what the voice is doing.
juce::String HardwareView::statusText() const
{
	namespace lp = lemus::panel;
	juce::String status;
	if (m_snap.pattern >= 0) { // I A 1
		static const char *groups[] = {"I", "II", "III", "IV"};
		status << "PATT " << groups[m_snap.pattern >> 4 & 3] << " " << (m_snap.pattern >> 3 & 1 ? "B" : "A") << ((m_snap.pattern & 7) + 1) << " ";
	} else
		status << (m_snap.synced ? "HOST " : m_snap.running ? "RUN  " : "STOP ");
	status << juce::String(m_snap.bpm, 1) << " BPM";
	const auto &l = m_snap.lines;
	static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	status << "  NOTE "<< names[l.note % 12] << (l.note / 12 - 1) << (l.gate ? "  GATE" : "      ") << (l.accent ? "  ACC" : "     ")
	       << (l.slide && l.gate ? "  SLIDE" : "       ") << "  VCF " << TB303Processor::hzText(m_snap.probe.vcfHz);
	if (!m_proc.romLoaded())
		status = lp::voiceModeStatus("CPU ROM", false) + "   NOTE " + juce::String(names[l.note % 12]) + juce::String(l.note / 12 - 1) + (l.gate ? "  GATE" : "      ") +
		         (l.accent ? "  ACC" : "     ") + (l.slide && l.gate ? "  SLIDE" : "       ");
	// Keys held down by a right-click: easy to forget, and the firmware won't leave pitch mode while TAP
	// is down, so they take over the status until let go.
	static const char *keyNames[] = {"C",    "C#",   "D",      "D#",    "E",             "F",        "F#",         "G",
	                                 "G#",   "A",    "A#",     "B",     "C'",            "DOWN",     "UP",         "ACCENT",
	                                 "SLIDE", "PATTERN CLEAR", "FUNCTION", "PITCH MODE", "TIME MODE", "BACK", "TAP"};
	const auto held = m_held.latchedNames([this](int i) { return juce::String(keyNames[m_keys[size_t(i)].key]); });
	if (!held.isEmpty() && !m_service)
		status = lp::heldStatus(held);
	if (m_service)
		status = m_unitMenu ? juce::String::fromUTF8("PANEL OFF  UNIT: \xe2\x86\x91\xe2\x86\x93 go through the list, return or a click puts it on the bench \xc2\xb7 esc closes it")
		       : m_trim == kUnit ? juce::String::fromUTF8("PANEL OFF  UNIT: \xe2\x86\x90\xe2\x86\x92 the TB-303 on the bench, click its name for the list \xc2\xb7 \xe2\x86\x91\xe2\x86\x93 pick \xc2\xb7 the keys play")
		       : m_trim == kPart ? juce::String::fromUTF8("PANEL OFF  VR3 CUT OFF: \xe2\x86\x90\xe2\x86\x92 turn, double-click: 2.30 kHz, a typical unit's \xc2\xb7 \xe2\x86\x91\xe2\x86\x93 pick \xc2\xb7 the keys play")
		                         : juce::String::fromUTF8("PANEL OFF  pick a trimmer or part on the right \xc2\xb7 \xe2\x86\x91\xe2\x86\x93 pick, \xe2\x86\x90\xe2\x86\x92 turn \xc2\xb7 the keys play");
	return status;
}

void HardwareView::drawHelp(juce::Graphics &g)
{
	lemus::panel::drawHelp(g, {0, 0, float(kWidth), float(kPanelHeight)}, "TB-303",
	                       lemus::panel::byPlace({
	                           "A W S E D F T G Y H U J K   note keys C C# D D# E F F# G G# A A# B C (patterns 1-8)",
	                           "Z X C V                     DOWN  UP  ACCENT  SLIDE   (note / tie / rest in TIME MODE)",
	                           "Q                           PITCH MODE",
	                           "R                           TIME MODE",
	                           "I                           FUNCTION (BAR)",
	                           "Backspace, Delete           PATTERN CLEAR (D.C. / BAR RESET)",
	                           ",                           BACK",
	                           "Return                      WRITE/NEXT  (TAP)",
	                           "Space                       RUN/STOP",
	                           "1-7                         TRACK / PATT.GROUP switch",
	                           "F1 F2 F3 F4                 MODE: track write, track play, pattern play, pattern write",
	                           "",
	                           "FUNCTION won't end PITCH MODE while TAP is down. For TAP + ACCENT/SLIDE, latch TAP and click them.",
	                           "SYNC: PATTERN: MIDI notes 24 (C1) to 87 (D#6) play the patterns for as long as they're held: I A 1-8, I B 1-8, II A ...",
	                           "Otherwise MIDI notes play the voice: velocity >= 100 accents, overlapping notes slide (the same pitch too),",
	                           "and with the sustain pedal down every note slides: an accented slide into the same note.",
	                           standalone() ? "RUN/STOP and TEMPO run the sequencer on the 303's own clock."
	                                        : "SYNC: HOST runs the sequencer from the DAW transport (DIN sync: run + 24 ppqn clock).",
	                           "SERVICE: the panel off. Pick a trimmer or part on the right (up/down), turn it there or on the board (left/right).",
	                           "PARTS in SERVICE: VR3, CUT OFF's pot law: how high full CUT OFF reaches, 1.2 to 3 kHz (double-click: 2.3 kHz, as it ships).",
	                           "UNIT in SERVICE: which TB-303 is on the bench. Factory, or a real one fitted to its owner's recordings, its trims and parts.",
	                           "Programming follows the original manual: PATTERN WRITE, pick A/B and 1-8, hold the",
	                           "pattern key + PATTERN CLEAR, PITCH MODE to enter notes, TIME MODE for note/tie/rest.",
	                       }),
	                       kMono);
}

void HardwareView::drawTooltip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	const Hit &h = m_drag.kind != HitKind::None ? m_drag : m_hover;
	if (h.kind == HitKind::Knob) {
		const auto &k = m_knobs[size_t(h.index)];
		text = paramText(k.param);
		const Element &e = el(k.element);
		at = {centreOf(e).x * kPxPerMm, e.y1 * kPxPerMm + 6};
	} else if (h.kind == HitKind::Switch) {
		const auto &s = m_switches[size_t(h.index)];
		text = paramText(s.param);
		const Element &e = el(s.element);
		at = {centreOf(e).x * kPxPerMm, e.y1 * kPxPerMm + 6};
	} else if (h.kind == HitKind::Waveform) {
		text = paramText("waveform");
		at = {35.2f * kPxPerMm, 10 * kPxPerMm};
	} else if (h.kind == HitKind::BarSync || h.kind == HitKind::BarService || h.kind == HitKind::BarHelp) {
		m_bar.setTip(m_barService, m_service      ? "Put the panel back"
		                           : offFactory() ? "Take the panel off: the unit, its trimmers and CUT OFF's pot (the dot: not the factory's)"
		                                          : "Take the panel off: the unit, its trimmers, CUT OFF's pot, and the service notes' adjustments");
		if (!m_showHelp)
			lemus::panel::drawBarTip(g, m_bar,
			                         h.kind == HitKind::BarSync      ? m_barSync
			                         : h.kind == HitKind::BarService ? m_barService
			                                                         : lemus::panel::Bar::kHelp,
			                         getLocalBounds().toFloat(), kMono);
		return;
	} else if (h.kind == HitKind::Trimmer) {
		text = trimmerText(h.index);
		const auto c = trimmerPos(h.index);
		at = {c.x, c.y + 26};
	}
	if (m_service && (h.kind == HitKind::Knob || h.kind == HitKind::Switch || h.kind == HitKind::Waveform)) {
		const auto c = h.kind == HitKind::Knob     ? servicePos(m_knobs[size_t(h.index)].element)
		               : h.kind == HitKind::Switch ? servicePos(m_switches[size_t(h.index)].element)
		                                           : waveformPos();
		at = {c.x, c.y + 32};
	}
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), kMono);
}

// ====================================================================== paint

bool HardwareView::redrawCache(const juce::Image &image, float drawnAt, float phys) const
{
	if (!image.isValid())
		return true;
	if (std::abs(phys - drawnAt) <= 0.01f)
		return false;
	// The timer's next repaint after the resizing stops does it.
	return juce::Time::getMillisecondCounter() - m_resizedAt >= 200;
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_service) {
		paintService(g);
		drawBar(g);
		drawTooltip(g);
		if (m_showHelp)
			drawHelp(g);
		return;
	}
	const float phys = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
	m_lastPhys = phys;
	if (m_staticTracid != tracid() || redrawCache(m_static, m_staticScale, phys)) {
		m_staticScale = phys;
		m_staticTracid = tracid();
		m_static = juce::Image(juce::Image::RGB, juce::roundToInt(kWidth * phys), juce::roundToInt(kPanelHeight * phys), true);
		juce::Graphics sg(m_static);
		sg.addTransform(juce::AffineTransform::scale(phys * kPxPerMm));
		renderStatic(sg);
		// Paint grain: faint per-pixel noise on the silver surfaces (not on the print).
		juce::Image::BitmapData bd(m_static, juce::Image::BitmapData::readWrite);
		juce::Random rng(303);
		for (int y = 0; y < bd.height; ++y)
			for (int x = 0; x < bd.width; ++x) {
				auto c = bd.getPixelColour(x, y);
				if (c.getBrightness() < 0.55f || c.getSaturation() > 0.12f)
					continue;
				const float n = (rng.nextFloat() - 0.5f) * 0.035f;
				bd.setPixelColour(x, y, n > 0 ? c.brighter(n) : c.darker(-n));
			}
	}
	g.drawImageTransformed(m_static, juce::AffineTransform::scale(1.0f / m_staticScale));

	{
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		drawWaveformSwitch(g, paramValue("waveform") > 0.5f);
		for (size_t i = 0; i < m_knobs.size(); ++i)
			drawKnob(g, m_knobs[i], paramValue(m_knobs[i].param),
			         (m_hover.kind == HitKind::Knob && m_hover.index == int(i)) || (m_drag.kind == HitKind::Knob && m_drag.index == int(i)));
		for (size_t i = 0; i < m_switches.size(); ++i) {
			auto *p = m_proc.params().getParameter(m_switches[i].param);
			const int n = int(m_switches[i].detentsDeg.size());
			const int pos = p ? juce::roundToInt(p->getValue() * (n - 1)) : 0;
			drawSwitch(g, m_switches[i], pos, m_hover.kind == HitKind::Switch && m_hover.index == int(i));
		}
		for (size_t i = 0; i < m_keys.size(); ++i)
			drawKey(g, m_keys[i], m_held.down(int(i)));
		for (const auto &l : m_leds)
			drawLed(g, l, m_snap.leds[size_t(l.led)]);
	}
	drawBar(g);
	drawTooltip(g);
	if (m_showHelp)
		drawHelp(g);
}

// ====================================================================== interaction

HardwareView::Hit HardwareView::hitTest(juce::Point<float> p) const
{
	if (p.y >= kPanelHeight) {
		const int i = m_bar.hit(p);
		if (i == lemus::panel::Bar::kHelp)
			return {HitKind::BarHelp, int(BarItem::Help)};
		if (i >= 0 && i == m_barSync)
			return {HitKind::BarSync, int(BarItem::Sync)};
		if (i == m_barService)
			return {HitKind::BarService, int(BarItem::Service)};
		return {};
	}
	if (m_service)
		return hitTestService(p);
	const auto mm = toMm(p);
	for (size_t i = 0; i < m_knobs.size(); ++i) {
		const Element &e = el(m_knobs[i].element);
		if (centreOf(e).getDistanceFrom(mm) < (e.x1 - e.x0) * 0.5f + 0.5f)
			return {HitKind::Knob, int(i)};
	}
	for (size_t i = 0; i < m_switches.size(); ++i) {
		const Element &e = el(m_switches[i].element);
		if (centreOf(e).getDistanceFrom(mm) < (e.x1 - e.x0) * 0.5f + 1.0f)
			return {HitKind::Switch, int(i)};
	}
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (boxOf(el(m_keys[i].element)).expanded(0.6f).contains(mm))
			return {HitKind::Key, int(i)};
	if (juce::Rectangle<float>(26.0f, 0.0f, 19.0f, 8.0f).contains(mm))
		return {HitKind::Waveform, 0};
	return {};
}

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	const Hit h = hitTest(e.position);
	if (h.kind != m_hover.kind || h.index != m_hover.index) {
		m_hover = h;
		m_wheelPull = 0;
		if (h.kind == HitKind::UnitItem)
			m_unitMenuHot = h.index;
		setMouseCursor(h.kind == HitKind::None || h.kind == HitKind::UnitList ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
		repaint();
	}
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hover = {};
	repaint();
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	grabKeyboardFocus();
	if (m_showHelp) {
		m_showHelp = false;
		repaint();
		return;
	}
	if (m_unitMenu) {
		// The list of units is open: a unit in it goes on the bench; any other click closes it, and does
		// nothing else (a click on its headings leaves it open).
		const Hit h = hitTest(e.position);
		m_drag = {};
		if (h.kind == HitKind::UnitList)
			return;
		if (h.kind == HitKind::UnitItem)
			m_proc.chooseUnit(tb303::kUnitOrder[h.index]);
		showUnitMenu(false);
		return;
	}
	m_drag = hitTest(e.position);
	m_dragStart = e.position;
	switch (m_drag.kind) {
	case HitKind::Knob:
		m_dragStartValue = paramValue(m_knobs[size_t(m_drag.index)].param);
		if (auto *p = m_proc.params().getParameter(m_knobs[size_t(m_drag.index)].param))
			p->beginChangeGesture();
		break;
	case HitKind::Switch: {
		auto *p = m_proc.params().getParameter(m_switches[size_t(m_drag.index)].param);
		m_dragStartValue = p ? p->getValue() : 0;
		break;
	}
	case HitKind::Key: {
		// A right-click (ctrl-click on a Mac) latches it, so steps that need two keys at once, such
		// as TAP with ACCENT, work with the mouse alone. RUN/STOP acts on the press: it doesn't latch.
		if (!m_held.mouseDown(m_drag.index, e.mods, m_keys[size_t(m_drag.index)].key >= 0))
			m_drag = {};
		break;
	}
	case HitKind::Waveform:
		setParamValue("waveform", paramValue("waveform") > 0.5f ? 0.0f : 1.0f);
		break;
		break;
	case HitKind::BarSync:
	{
		m_syncList.open(*this, barRect(BarItem::Sync),
		                lemus::panel::syncLines(m_proc.params().getParameter("sync"), m_proc.params().getParameter("patterns"), lemus::panel::syncOf(paramValue("sync"), m_proc.patterns()), standalone(), m_proc.romLoaded()), kMono);
		break;
	}
	case HitKind::BarService:
		setService(!m_service);
		break;
	case HitKind::Trimmer:
	case HitKind::TrimSlider:
		// On the board or its control: picking it lights it up and sets the instruments on it.
		if (m_drag.index != m_trim)
			setServiceTrim(m_drag.index);
		if (auto *p = m_proc.params().getParameter(pickId(m_drag.index)))
			p->beginChangeGesture();
		// A click only picks it; a drag turns it from where it is, never jumping to the mouse.
		m_dragStartValue = paramValue(pickId(m_drag.index));
		break;
	case HitKind::TrimRow:
		setServiceTrim(m_drag.index);
		break;
	case HitKind::UnitRow:
		setServiceTrim(kUnit);
		showUnitMenu();
		break;
	case HitKind::UnitStep:
		setServiceTrim(kUnit);
		stepUnit(m_drag.index);
		break;
	case HitKind::BarHelp:
		m_showHelp = !m_showHelp;
		break;
	default:
		break;
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_drag.kind == HitKind::Knob) {
		const float sens = e.mods.isShiftDown() ? 0.0008f : 0.004f;
		const float dy = (m_dragStart.y - e.position.y) + (e.position.x - m_dragStart.x) * 0.3f;
		const char *id = m_knobs[size_t(m_drag.index)].param;
		float v = m_dragStartValue + dy * sens;
		if (std::strcmp(id, "volume") == 0) {
			bool clicked = false;
			v = PowerSwitch::turn(paramValue(id), v, 16.0f * sens, clicked); // 16 px past the stop
			if (clicked) {
				m_dragStartValue = v;
				m_dragStart = e.position;
			}
		}
		setParamValue(id, v);
	} else if (m_drag.kind == HitKind::Switch) {
		const auto &s = m_switches[size_t(m_drag.index)];
		const auto c = m_service ? servicePos(s.element) : centreOf(el(s.element)) * kPxPerMm;
		const float deg = juce::radiansToDegrees(std::atan2(e.position.x - c.x, -(e.position.y - c.y)));
		int best = 0;
		for (size_t i = 0; i < s.detentsDeg.size(); ++i)
			if (std::abs(s.detentsDeg[i] - deg) < std::abs(s.detentsDeg[size_t(best)] - deg))
				best = int(i);
		setParamValue(s.param, float(best) / float(s.detentsDeg.size() - 1));
	} else if (m_drag.kind == HitKind::Trimmer) {
		// A trimmer turns a long way for a short drag on the board: shift for a screwdriver's touch.
		const float sens = e.mods.isShiftDown() ? 0.0002f : 0.002f;
		const float dy = (m_dragStart.y - e.position.y) + (e.position.x - m_dragStart.x) * 0.3f;
		setParamValue(TB303Processor::kTrimIds[m_drag.index], m_dragStartValue + dy * sens);
	} else if (m_drag.kind == HitKind::TrimSlider) {
		// Along the control's track; shift a tenth as far.
		const float dx = (e.position.x - m_dragStart.x) / trimTrack(m_drag.index).getWidth();
		setParamValue(pickId(m_drag.index), m_dragStartValue + dx * (e.mods.isShiftDown() ? 0.1f : 1.0f));
	}
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &e)
{
	if (m_drag.kind == HitKind::Key) {
		m_held.mouseUp(m_drag.index);
	} else if (m_drag.kind == HitKind::Knob) {
		if (auto *p = m_proc.params().getParameter(m_knobs[size_t(m_drag.index)].param))
			p->endChangeGesture();
	} else if (m_drag.kind == HitKind::Trimmer || m_drag.kind == HitKind::TrimSlider) {
		if (auto *p = m_proc.params().getParameter(pickId(m_drag.index)))
			p->endChangeGesture();
	} else if (m_drag.kind == HitKind::Switch && e.getDistanceFromDragStart() < 4) {
		// Click without dragging steps to the next position (wrapping).
		const auto &s = m_switches[size_t(m_drag.index)];
		const int n = int(s.detentsDeg.size());
		const int pos = juce::roundToInt(m_dragStartValue * (n - 1));
		setParamValue(s.param, float((pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? n - 1 : 1)) % n) / float(n - 1));
	}
	m_drag = {};
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	const Hit h = hitTest(e.position);
	if (h.kind == HitKind::Knob)
		if (auto *p = m_proc.params().getParameter(m_knobs[size_t(h.index)].param))
			p->setValueNotifyingHost(p->getDefaultValue());
	if (h.kind == HitKind::Trimmer || h.kind == HitKind::TrimSlider)
		resetTrim(h.index);
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	const Hit h = hitTest(e.position);
	if (h.kind == HitKind::Knob) {
		const char *id = m_knobs[size_t(h.index)].param;
		const float step = w.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.08f), now = paramValue(id);
		if (std::strcmp(id, "volume") != 0) {
			setParamValue(id, now + step);
			return;
		}
		// A scroll coasting on after the fingers leave doesn't work the switch.
		if (m_wheelPull * step < 0 || w.isInertial)
			m_wheelPull = 0;
		bool clicked = false;
		const float to = now + m_wheelPull + step, v = PowerSwitch::turn(now, to, w.isInertial ? 10.0f : 0.05f, clicked);
		m_wheelPull = clicked || w.isInertial ? 0.0f : to - v;
		setParamValue(id, v);
	} else if (h.kind == HitKind::Switch) {
		const auto &s = m_switches[size_t(h.index)];
		const int n = int(s.detentsDeg.size());
		const int pos = juce::roundToInt(paramValue(s.param) * (n - 1)) + (w.deltaY > 0 ? 1 : -1);
		setParamValue(s.param, float(juce::jlimit(0, n - 1, pos)) / float(n - 1));
	} else if (h.kind == HitKind::Trimmer || h.kind == HitKind::TrimRow || h.kind == HitKind::TrimSlider) {
		nudgeTrim(h.index, w.deltaY * (e.mods.isShiftDown() ? 0.001f : 0.01f));
	}
}

namespace {
// Computer keyboard -> panel key index (the order keys were added in the constructor).
int keyIndexForChar(juce::juce_wchar c)
{
	switch (juce::CharacterFunctions::toLowerCase(c)) {
	case 'a': return 0;   // C
	case 'w': return 1;   // C#
	case 's': return 2;   // D
	case 'e': return 3;   // D#
	case 'd': return 4;   // E
	case 'f': return 5;   // F
	case 't': return 6;   // F#
	case 'g': return 7;   // G
	case 'y': return 8;   // G#
	case 'h': return 9;   // A
	case 'u': return 10;  // A#
	case 'j': return 11;  // B
	case 'k': return 12;  // C'
	case 'z': return 13;  // DOWN
	case 'x': return 14;  // UP
	case 'c': return 15;  // ACCENT
	case 'v': return 16;  // SLIDE
	case 'i': return 17;  // FUNCTION
	case 'q': return 18;  // PITCH MODE
	case 'r': return 19;  // TIME MODE
	case ',': return 21;  // BACK
	default: return -1;
	}
}
} // namespace

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	const auto c = lemus::panel::usKey(k);
	switch (lemus::panel::commonKey(k)) {
	case lemus::panel::Common::Help:
		m_showHelp = !m_showHelp;
		repaint();
		return true;
	case lemus::panel::Common::Escape:
		if (m_unitMenu) { // closes the list of units, and only that
			showUnitMenu(false);
			return true;
		}
		m_showHelp = false;
		m_held.releaseAll(true);
		repaint();
		return true;
	case lemus::panel::Common::None:
		break;
	}
	if (m_service) {
		// Up/down pick the unit, a trimmer or the part, left/right turn it (shift: a tenth as far) or step the unit.
		const int code = k.getKeyCode();
		if (m_unitMenu) { // the list of units open: up/down go through it, return puts the one lit on the bench
			if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) {
				m_unitMenuHot = (m_unitMenuHot + (code == juce::KeyPress::upKey ? tb303::kUnitsListed - 1 : 1)) % tb303::kUnitsListed;
				repaint();
				return true;
			}
			if (code == juce::KeyPress::returnKey) {
				m_proc.chooseUnit(tb303::kUnitOrder[m_unitMenuHot]);
				showUnitMenu(false);
				return true;
			}
		}
		if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) {
			setServiceTrim((m_trim + (code == juce::KeyPress::upKey ? kUnit : 1)) % (kUnit + 1));
			return true;
		}
		if ((code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) && m_trim == kUnit) {
			stepUnit(code == juce::KeyPress::rightKey ? 1 : -1);
			return true;
		}
		if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) {
			nudgeTrim(m_trim, (code == juce::KeyPress::rightKey ? 1.0f : -1.0f) * (k.getModifiers().isShiftDown() ? 0.0002f : 0.002f));
			return true;
		}
	}
	if (c >= '1' && c <= '7') {
		setParamValue(TB303Processor::kTrackId, float(c - '1') / 6.0f);
		return true;
	}
	for (int f = 0; f < 4; ++f)
		if (k.getKeyCode() == juce::KeyPress::F1Key + f) {
			setParamValue(TB303Processor::kModeId, float(f) / 3.0f);
			return true;
		}
	int idx = keyIndexForChar(c);
	if (lemus::panel::isClear(k))
		idx = 20; // PATTERN CLEAR
	else if (k.getKeyCode() == juce::KeyPress::returnKey)
		idx = 22; // TAP
	else if (lemus::panel::spaceIsOurs(k))
		idx = 23; // RUN/STOP
	if (idx < 0)
		return false;
	m_held.keyDown(k.getKeyCode(), idx);
	return true;
}

bool HardwareView::keyStateChanged(bool)
{
	return m_held.keysChanged();
}

void HardwareView::focusLost(FocusChangeType)
{
	m_held.focusLost();
}
