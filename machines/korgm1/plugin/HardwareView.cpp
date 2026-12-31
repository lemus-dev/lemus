#include "HardwareView.h"
#include "Fonts.h"

#include <KorgM1Panel.h>

#include <algorithm>
#include <cmath>

namespace korgm1 {

namespace {

namespace pf = lemus::panel;

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) {
		using korgm1fonts::Weight;
		return korgm1fonts::mono(size, weight == 2 ? Weight::SemiBold : weight == 1 ? Weight::Medium : Weight::Regular);
	};
	return m;
}

const juce::var &panelJson()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(KorgM1Panel::panel_json, KorgM1Panel::panel_jsonSize));
	return v;
}

float num(const juce::var &v, float fallback = 0) { return v.isVoid() ? fallback : float(double(v)); }
juce::Point<float> pointOf(const juce::var &p) { return {num(p[0]), num(p[1])}; }
juce::Rectangle<float> boxOf(const juce::var &b) { return {num(b[0]), num(b[1]), num(b[2]), num(b[3])}; }

// The piano keys' notes from the computer keys (by place, host/KeyPlace.h): A is C.
const char kNoteRow[] = "awsedftgyhujkolp;'";

// White keys in an octave and the black keys' centres (in white-key widths from the octave's C):
// C-E is three white keys over five key backs, F-B four over seven.
const int kWhiteOf[12] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6};
const float kBlackCentre[12] = {0, 0.9f, 0, 2.1f, 0, 0, 3.0f + 6.0f / 7.0f, 0, 5.0f, 0, 3.0f + 4.0f * 5.5f / 7.0f, 0};

} // namespace

HardwareView::HardwareView(KorgM1Processor &p) : m_proc(p)
{
	load();
	m_held.reset(m_keys.size(), [this](int i, bool down) {
		const auto &k = m_keys[size_t(i)];
		m_proc.setPanelKey(k.row, k.col, down);
		repaintPanel(v(k.mm).expanded(4));
	});
	m_notes.reset(61, [this](int i, bool down) {
		m_proc.panelNote(m_firstNote + i, down ? m_velocity[size_t(i)] : 0);
		repaintPanel(v(m_keysBox));
	});
	m_velocity.assign(61, 100);
	for (const auto &mark : p.artwork().marks())
		m_marks[mark.id] = mark;
	m_state = p.panelState();
	for (int r = 0; r < 16; ++r)   // what flashed while no view was open
		p.takeLampsLit(r);
	setWantsKeyboardFocus(true);
	setOpaque(true);
	startTimerHz(30);
}

void HardwareView::load()
{
	const auto &j = panelJson();
	for (const auto &name : j["colours"].getDynamicObject()->getProperties())
		m_col[name.name.toString()] = juce::Colour::fromString("ff" + name.value.toString().substring(1));
	m_cap = num(j["legend_cap"], 1.9f);
	m_lineW = num(j["line_width"], 0.4f);
	auto legendOf = [this](const juce::var &l) {
		Legend out{l["text"].toString(), pointOf(l["at"]), num(l["cap"], m_cap), 0};
		const auto a = l["align"].toString();
		out.align = a == "left" ? -1 : a == "right" ? 1 : 0;
		return out;
	};
	for (const auto &k : *j["round_keys"].getArray())
	{
		PanelKey key;
		key.id = k["id"].toString();
		const float d = num(k["d"]);
		key.mm = juce::Rectangle<float>(d, d).withCentre(pointOf(k["c"]));
		key.round = true;
		key.row = int(k["switch"][0]);
		key.col = int(k["switch"][1]);
		if (k["lamp"].isArray())
		{
			key.lampRow = int(k["lamp"][0]);
			key.lampBit = int(k["lamp"][1]);
		}
		key.label = legendOf(k["label"]);
		m_keys.push_back(key);
	}
	for (const auto &k : *j["rect_keys"].getArray())
	{
		PanelKey key;
		key.id = k["id"].toString();
		key.mm = boxOf(k["box"]);
		key.row = int(k["switch"][0]);
		key.col = int(k["switch"][1]);
		key.label = legendOf(k["label"]);
		m_keys.push_back(key);
	}
	for (const auto &s : *j["sliders"].getArray())
	{
		Slider sl;
		sl.id = s["id"].toString();
		sl.slot = boxOf(s["slot"]);
		sl.capW = num(s["cap"][0]);
		sl.capH = num(s["cap"][1]);
		sl.top = num(s["travel"][0]);
		sl.bottom = num(s["travel"][1]);
		sl.scaleX0 = num(s["scale_x"][0]);
		sl.scaleX1 = num(s["scale_x"][1]);
		for (const auto &b : *s["bars"].getArray())
			sl.bars.push_back({num(b[0]), num(b[1])});
		for (const auto &t : *s["ticks"].getArray())
			sl.ticks.push_back(num(t));
		for (const auto &l : *s["label"].getArray())
			sl.labels.push_back(legendOf(l));
		sl.adc = s.hasProperty("adc") ? int(s["adc"]) : -1;
		sl.param = s["param"].toString();
		m_sliders.push_back(sl);
	}
	for (const auto &t : *j["texts"].getArray())
		m_texts.push_back(legendOf(t));
	for (const auto &l : *j["lines"].getArray())
		m_lines.push_back({pointOf(l["from"]), pointOf(l["to"])});
	for (const auto &a : *j["arrows"].getArray())
		m_arrows.push_back({a["dir"].toString() == "up", boxOf(a["box"])});
	for (const auto &l : *j["logos"].getArray())
		m_logos.push_back({l["mark"].toString(), l["label"].toString(), boxOf(l["box"])});
	for (const auto &r : *j["ridges"].getArray())
		m_ridges.push_back(num(r));
	const auto &lcd = j["lcd"];
	m_bezel = boxOf(lcd["bezel"]);
	m_lcdFrame = boxOf(lcd["frame"]);
	m_lcdGlass = boxOf(lcd["glass"]);
	m_lcdText = boxOf(lcd["text"]);
	m_slot = boxOf(j["card_slot"]["box"]);
	m_slotLabel = legendOf(j["card_slot"]["label"]);
	const auto &kb = j["keyboard"];
	m_keysBox = boxOf(kb["box"]);
	m_keybed = boxOf(kb["opening"]);
	m_firstNote = int(kb["first_note"]);
	m_blackLen = num(kb["black_length"]);
	m_blackW = num(kb["black_width_of_white"]);
	const auto &js = j["joystick"];
	m_stickHousing = boxOf(js["housing"]);
	m_stickCentre = pointOf(js["centre"]);
	m_stickTravel = num(js["travel"], 9);
	const auto &r = j["rear"];
	m_rearH = num(r["height"], 98);
	m_power = boxOf(r["power"]["box"]);
	m_powerLabel = legendOf(r["power"]["label"]);
	m_onOff = legendOf(r["power"]["on_off"]);
	m_acInlet = boxOf(r["ac_inlet"]);
	m_acLabel = legendOf(r["ac_label"]);
	m_plate = boxOf(r["plate"]);
	m_rearSlot = boxOf(r["card_slot"]["box"]);
	m_rearSlotLabel = legendOf(r["card_slot"]["label"]);
	m_contrast = pointOf(r["contrast"]["c"]);
	m_contrastD = num(r["contrast"]["d"], 5.4f);
	m_contrastLabel = legendOf(r["contrast"]["label"]);
	for (const auto &s : *r["screws"].getArray())
		m_screws.push_back(pointOf(s));
	for (const auto &jk : *r["jacks"].getArray())
		m_jacks.push_back({jk["id"].toString(), jk["tip"].toString(), jk["kind"].toString() == "din", pointOf(jk["c"]), num(jk["d"], 10), legendOf(jk["label"])});
	for (const auto &t : *r["texts"].getArray())
		m_rearTexts.push_back(legendOf(t));
	for (const auto &l : *r["lines"].getArray())
		m_rearLines.push_back({pointOf(l[0]), pointOf(l[1])});
	for (const auto &l : *r["logos"].getArray())
		m_rearLogos.push_back({l["mark"].toString(), l["label"].toString(), boxOf(l["box"])});
	m_barSync = m_bar.add(pf::Bar::kSyncList, pf::syncTip("the M1", "MIDI clock, its song (SEQ mode) run from the DAW's transport", KorgM1Processor::standaloneApp(), "one of its songs"));
	m_barWhole = m_bar.add(108, "The whole unit, with the joystick and all 61 keys (off: the close-up on the controls)");
	m_barRear = m_bar.add(pf::Bar::kRear, "The rear panel: POWER, the LCD's CONTRAST and the jacks");
}

void HardwareView::timerCallback()
{
	auto s = m_proc.panelState();
	for (size_t r = 0; r < s.lamps.size(); ++r)   // a flash between two looks shows too
		if (const uint8_t lit = m_proc.takeLampsLit(int(r)); s.powered)
			s.lamps[r] |= lit;
	const bool lcd = s.lcd != m_state.lcd || s.cgram != m_state.cgram;
	const bool lamps = s.lamps != m_state.lamps;
	const bool adc = s.adc != m_state.adc;
	const bool song = s.song != m_state.song || (s.song >= 0 && std::abs(s.bpm - m_state.bpm) >= 0.05);
	bool power = s.powered != m_state.powered;
	m_state = s;
	// a parameter the host moved (CONTRAST, a slider's), or a session load: the whole panel
	const auto &ps = m_proc.getParameters();
	m_shownParams.resize(size_t(ps.size()), -1.0f);
	for (int i = 0; i < ps.size(); ++i)
	{
		const float pv = ps[i]->getValue();
		power = power || (pv != m_shownParams[size_t(i)] && m_shownParamsValid);
		m_shownParams[size_t(i)] = pv;
	}
	m_shownParamsValid = true;
	const std::array<bool, 2> outputs{m_proc.outputOn(0), m_proc.outputOn(1)};
	power = power || (m_rear && outputs != m_outputsShown);   // the host turned OUTPUT 3 or 4 on or off
	m_outputsShown = outputs;
	if (power)
	{
		repaint();
		return;
	}
	if (song)
		repaint(getLocalBounds().removeFromBottom(kBarHeight));
	if (lcd)
		repaintPanel(v(m_lcdGlass));
	if (lamps)
		for (const auto &k : m_keys)
			if (k.lampRow >= 0)
				repaintPanel(v(k.mm).expanded(6));
	if (adc)
		for (const auto &sl : m_sliders)
			repaintPanel(v(sl.slot).expanded(4));
}

// ==================================================================================== drawing

void HardwareView::drawLegend(juce::Graphics &g, const Legend &l)
{
	const auto font = korgm1fonts::legend(l.cap * kPxPerMm);
	g.setFont(font);
	const float w = juce::GlyphArrangement::getStringWidth(font, l.text) + 2;
	const float h = l.cap * kPxPerMm;
	const auto at = v(l.at);
	const float x = l.align < 0 ? at.x : l.align > 0 ? at.x - w : at.x - w / 2;
	// the cap height centred on the point: the baseline half a cap below it
	g.drawSingleLineText(l.text, juce::roundToInt(x + 1), juce::roundToInt(at.y + h / 2));
}

void HardwareView::drawBody(juce::Graphics &g)
{
	g.fillAll(juce::Colour(0xff121216));
	const auto &j = panelJson();
	const juce::Rectangle<float> body(0, 0, num(j["width"]), num(j["height"]));
	g.setColour(m_col["body"]);
	g.fillRoundedRectangle(v(body), num(j["body"]["corner"]) * kPxPerMm);
	// the ridges between the panel and the keys
	g.setColour(m_col["ridge"].brighter(0.25f));
	for (const float y : m_ridges)
		g.fillRect(v(juce::Rectangle<float>(4, y, body.getWidth() - 8, 0.5f)));
	// the keybed's opening and the joystick's housing
	g.setColour(juce::Colour(0xff0c0c10));
	g.fillRect(v(m_keybed));
	const auto housing = v(m_stickHousing);
	g.setGradientFill(juce::ColourGradient(m_col["cheek"].brighter(0.15f), housing.getCentre(), juce::Colour(0xff0e0e12), housing.getTopLeft(), true));
	g.fillEllipse(housing);
	g.setColour(m_col["ridge"].brighter(0.2f));
	g.drawEllipse(housing, 1.0f);

	// the card slot
	g.setColour(m_col["ridge"].brighter(0.3f));
	g.fillRoundedRectangle(v(m_slot).expanded(1.0f), 2.0f);
	g.setColour(m_col["slot"]);
	g.fillRoundedRectangle(v(m_slot.reduced(0.8f, 0.6f)), 1.5f);
	g.setColour(m_col["legend"]);
	drawLegend(g, m_slotLabel);

	// the display's bezel and frame
	g.setColour(m_col["bezel"]);
	g.fillRoundedRectangle(v(m_bezel), 3.0f);
	g.setColour(m_col["lcd_frame"]);
	g.fillRect(v(m_lcdFrame));

	// legends, the SEQ bracket, the arrows by UP and DOWN
	g.setColour(m_col["legend"]);
	for (const auto &t : m_texts)
		drawLegend(g, t);
	for (const auto &k : m_keys)
		drawLegend(g, k.label);
	for (const auto &sl : m_sliders)
		for (const auto &l : sl.labels)
			drawLegend(g, l);
	for (const auto &[a, b] : m_lines)
		g.drawLine({v(a), v(b)}, m_lineW * kPxPerMm);
	for (const auto &[up, box] : m_arrows)
	{
		const auto r = v(box);
		juce::Path tri;
		if (up)
			tri.addTriangle(r.getCentreX(), r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getBottom());
		else
			tri.addTriangle(r.getX(), r.getY(), r.getRight(), r.getY(), r.getCentreX(), r.getBottom());
		g.strokePath(tri, juce::PathStrokeType(m_lineW * kPxPerMm));
	}

	// brand marks: the user's artwork, or none
	for (const auto &l : m_logos)
	{
		const auto it = m_marks.find(l.mark);
		if (it == m_marks.end())
			continue;
		const auto box = v(l.box);
		if (it->second.picture != nullptr)
			it->second.picture->drawWithin(g, box);
		else if (!it->second.outline.isEmpty())
		{
			g.setColour(m_col["legend"].brighter(0.4f));
			g.fillPath(it->second.outline, juce::AffineTransform::scale(kPxPerMm));
		}
	}
}

void HardwareView::drawLcd(juce::Graphics &g)
{
	const auto glass = v(m_lcdGlass);
	if (!m_state.powered)
	{
		g.setColour(m_col["lcd_glass"].darker(0.7f));
		g.fillRect(glass);
		return;
	}
	g.setColour(m_col["lcd_glass"]);
	g.fillRect(glass);
	// CONTRAST (the rear's trimmer): low, the characters fade; high, the unlit dots show
	auto *cp = m_proc.params().getParameter("contrast");
	const float contrast = cp != nullptr ? cp->getValue() : 0.5f;
	const auto ink = m_col["lcd_ink"].withMultipliedAlpha(juce::jlimit(0.15f, 1.0f, 0.2f + 1.6f * contrast));
	const float unlitAlpha = juce::jlimit(0.0f, 1.0f, (contrast - 0.6f) * 2.5f);
	// 40 x 2 cells of 6 dots, a character 5 x 8 dots at the top left of its cell, a dot 0.9 of its
	// pitch; codes 0-15 the OS's own characters (CGRAM), the rest the HD44780's character ROM. Drawn
	// into an image at the screen's resolution (the close-up's zoom included) and put down 1:1, its
	// corner on a whole screen pixel (common_gotchas.md, "Blurred LCD dots", "Uneven LCD dots"), as
	// machines/r100 draws its LCD. From 2 pixels a dot, where whole ones keep a character's width
	// within a pixel (the close-up at 150 % and 200 %), every dot is the same whole number of pixels
	// and every character the same whole number of pixels from the next. Otherwise (0.9 to 1.9 a dot:
	// the whole unit at every scale, the close-up at 100 % and 125 %) each dot fills its cell by
	// area, in the ink its dot and gap average to, from each character's corner on a whole pixel:
	// rounded on its own, a dot came out one pixel here and two there.
	const auto &t = m_lcdText;   // mm
	constexpr int kCols = 40;
	const float pitch = t.getWidth() / float(kCols), linePitch = t.getHeight() / 2.0f, dot = pitch / 6.0f;
	const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
	const float k = kPxPerMm * s;          // screen pixels a millimetre
	const float fx = dot * k, fy = dot * k;   // screen pixels a dot, its gap included
	const bool area = juce::jmin(fx, fy) < 2 || std::abs(5 * (fx - std::round(fx))) > 1;
	int px = juce::jmax(1, juce::roundToInt(fx));
	const int py = juce::jmax(1, juce::roundToInt(fy));
	const auto advance = [&](int d) { return juce::jmax(juce::roundToInt(pitch * k), 5 * d + 1); };
	while (px > 1 && float((kCols - 1) * advance(px) + 5 * px) > m_lcdGlass.getWidth() * k)
		--px;
	const int ax = advance(px), ay = juce::jmax(juce::roundToInt(linePitch * k), 8 * py + 1);
	const int gap = juce::jmin(px, py) >= 4 ? 1 : 0;   // at 3 it would take over half a dot: pale text
	const int w = area ? int(std::ceil(pitch * float(kCols - 1) * k + 5 * fx)) : (kCols - 1) * ax + 5 * px;
	const int h = area ? int(std::ceil(linePitch * k + 8 * fy)) : ay + 8 * py;
	constexpr int kMargin = 2;   // clear, so that no dot lies on the image's edge
	// JUCE's own renderer on every platform (CoreGraphics shaded the same dot a level apart in two cells)
	juce::Image img(juce::Image::ARGB, w + 2 * kMargin, h + 2 * kMargin, true, juce::SoftwareImageType());
	const auto &font = m_proc.lcdFont();
	// by area, a dot's edges from its character's corner on the renderer's 1/256 pixel, so that they
	// round alike in every cell (a corner's own size otherwise moved an edge's last bit)
	auto edge = [](float f, int i) { return std::round(f * float(i) * 256) / 256; };
	juce::RectangleList<float> dots, blanks;
	for (int r = 0; r < 2; ++r)
		for (int c = 0; c < kCols; ++c)
		{
			const int ox = kMargin + (area ? juce::roundToInt(pitch * float(c) * k) : c * ax);
			const int oy = kMargin + (area ? juce::roundToInt(linePitch * float(r) * k) : r * ay);
			const uint8_t code = m_state.lcd[size_t(r)][size_t(c)];
			const uint8_t *rows = code < 16 ? m_state.cgram.data() + (code & 7) * 8 : font.size() == 4096 ? font.data() + code * 16 : nullptr;
			for (int y = 0; y < 8; ++y)
				for (int x = 0; x < 5; ++x)
				{
					const bool lit = rows != nullptr && ((rows[y] >> (4 - x)) & 1);
					if (!lit && unlitAlpha <= 0)
						continue;
					(lit ? dots : blanks)
					    .addWithoutMerging(area ? juce::Rectangle<float>::leftTopRightBottom(float(ox) + edge(fx, x), float(oy) + edge(fy, y), float(ox) + edge(fx, x + 1), float(oy) + edge(fy, y + 1))
					                            : juce::Rectangle<int>(ox + x * px, oy + y * py, px - gap, py - gap).toFloat());
				}
		}
	{
		// by area, a dot (0.9 of its pitch each way) is 0.81 of its cell: that far from the glass
		const float cover = area ? 0.81f : 1.0f;
		const auto glassCol = m_col["lcd_glass"];
		const auto unlit = glassCol.overlaidWith(m_col["lcd_unlit"].withMultipliedAlpha(unlitAlpha));
		juce::Graphics ig(img);
		ig.setColour(glassCol.interpolatedWith(unlit, cover));
		ig.fillRectList(blanks);
		ig.setColour(glassCol.interpolatedWith(unlit.overlaidWith(ink), cover));
		ig.fillRectList(dots);
	}
	// where the text has always been, its corner on a whole screen pixel through the camera: the
	// glass's room to spare shared out either side as the panel shares it (1.6 mm left, 5.9 right),
	// so that a line made wider by whole pixels (19 pixels in the close-up at 200 %) stays on the
	// glass, where centring would push it off at the left
	const auto cam = camera();
	const float d = s / std::sqrt(std::abs(cam.getDeterminant()));   // screen pixels a view pixel
	const juce::Rectangle<float> inked{t.getX(), t.getY(), float(kCols - 1) * pitch + 5 * dot, linePitch + 8 * dot};   // mm
	const auto &gm = m_lcdGlass;
	const auto gs = v(gm).transformedBy(cam) * d;   // the glass on the screen
	const float sx = (inked.getX() - gm.getX()) / (gm.getWidth() - inked.getWidth()), sy = (inked.getY() - gm.getY()) / (gm.getHeight() - inked.getHeight());
	const float x0 = std::round(gs.getX() + (gs.getWidth() - float(w)) * sx) - kMargin, y0 = std::round(gs.getY() + (gs.getHeight() - float(h)) * sy) - kMargin;
	const juce::Graphics::ScopedSaveState state(g);
	g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
	g.drawImageTransformed(img, juce::AffineTransform::translation(x0, y0).scaled(1.0f / d).followedBy(cam.inverted()));
}

void HardwareView::drawKey(juce::Graphics &g, int i)
{
	const auto &k = m_keys[size_t(i)];
	const bool down = m_held.down(i), hover = m_hover.kind == HitKind::Key && m_hover.index == i;
	const auto r = v(k.mm);
	const bool lit = k.lampRow >= 0 && ((m_state.lamps[size_t(k.lampRow)] >> (k.lampBit - 4)) & 1) != 0;
	if (k.round)
	{
		// a domed key: its rim, the dome, the light's two reflections; a lamp glows through it
		g.setColour(m_col["key_rim"]);
		g.fillEllipse(r);
		const auto dome = r.reduced(r.getWidth() * 0.08f);
		if (lit)
		{
			g.setGradientFill(juce::ColourGradient(juce::Colour(0xffffe2b0), dome.getCentre(), m_col["lamp"].withAlpha(0.95f), dome.getTopLeft(), true));
			g.fillEllipse(dome);
		}
		else
		{
			const auto base = down ? m_col["key"].darker(0.4f) : hover ? m_col["key"].brighter(0.25f) : m_col["key"];
			g.setGradientFill(juce::ColourGradient(base.brighter(0.12f), dome.getCentre(), base.darker(0.5f), dome.getTopLeft(), true));
			g.fillEllipse(dome);
		}
		g.setColour(juce::Colours::white.withAlpha(down ? 0.25f : 0.55f));
		const float w = dome.getWidth();
		g.fillRoundedRectangle(dome.getX() + w * 0.18f, dome.getY() + w * 0.28f, w * 0.08f, w * 0.22f, w * 0.04f);
		g.fillRoundedRectangle(dome.getRight() - w * 0.28f, dome.getY() + w * 0.22f, w * 0.07f, w * 0.3f, w * 0.035f);
		return;
	}
	// a flat key: dark, its top edge catching the light
	g.setColour(down ? m_col["rect_key"].darker(0.6f) : hover ? m_col["rect_key"].brighter(0.4f) : m_col["rect_key"]);
	g.fillRoundedRectangle(r, 1.5f);
	g.setColour(juce::Colour(0xff4a4a52).withAlpha(down ? 0.3f : 0.8f));
	g.drawLine(r.getX() + 1, r.getY() + 0.5f, r.getRight() - 1, r.getY() + 0.5f, 1.0f);
}

float HardwareView::sliderValue(const Slider &s) const
{
	if (s.adc >= 0)
		return float(m_state.adc[size_t(s.adc)]) / 255.0f;
	if (auto *p = m_proc.params().getParameter(s.param))
		return p->getValue();
	return 0;
}

void HardwareView::setSliderValue(const Slider &s, float value)
{
	value = juce::jlimit(0.0f, 1.0f, value);
	if (s.adc >= 0)
		m_proc.setAdc(s.adc, uint8_t(juce::roundToInt(value * 255)));
	else if (auto *p = m_proc.params().getParameter(s.param))
		p->setValueNotifyingHost(value);
	m_state.adc = m_proc.panelState().adc;
	repaintPanel(v(s.slot).expanded(4));
}

void HardwareView::drawSlider(juce::Graphics &g, const Slider &s, float value, bool hover)
{
	// the scale: its two end bars and the ticks between
	g.setColour(m_col["scale"]);
	const float x0 = s.scaleX0, x1 = s.scaleX1;
	for (const auto &[a, b] : s.bars)
	{
		g.drawRect(v(juce::Rectangle<float>(x0 + 0.8f, a, 1.6f, b - a)), 1.0f);
	}
	for (const float t : s.ticks)
		g.fillRect(v(juce::Rectangle<float>(x0, t - 0.25f, x1 - x0, 0.5f)));
	// the slot, and the cap at its value (the top is the most)
	g.setColour(m_col["slot"]);
	g.fillRect(v(s.slot));
	const float y = s.bottom - value * (s.bottom - s.top);
	const auto cap = v(juce::Rectangle<float>(s.capW, s.capH).withCentre({s.slot.getCentreX(), y}));
	g.setColour(hover ? m_col["slider_cap"].brighter(0.3f) : m_col["slider_cap"]);
	g.fillRect(cap);
	g.setColour(juce::Colour(0xff3a3a42));
	g.drawRect(cap, 1.0f);
	g.setColour(m_col["slider_mark"]);
	g.fillRect(cap.withSizeKeepingCentre(cap.getWidth() * 0.45f, 2.2f));
}

void HardwareView::drawJoystick(juce::Graphics &g)
{
	const auto c = v(m_stickCentre + m_stick);
	const float r = 4.5f * kPxPerMm;
	const bool hover = m_hover.kind == HitKind::Joystick || m_drag.kind == HitKind::Joystick;
	g.setColour(juce::Colour(0xff08080a));
	g.fillEllipse(juce::Rectangle<float>(r * 3.0f, r * 3.0f).withCentre(v(m_stickCentre)));
	g.setGradientFill(juce::ColourGradient(juce::Colour(hover ? 0xff4a4a54 : 0xff383840), c, juce::Colour(0xff101014), c + juce::Point<float>(r, r), true));
	g.fillEllipse(juce::Rectangle<float>(2 * r, 2 * r).withCentre(c));
}

juce::Rectangle<float> HardwareView::noteRect(int i, bool &black) const
{
	const float w = m_keysBox.getWidth() / 36.0f;
	const int octave = i / 12, semi = i % 12;
	const float ox = m_keysBox.getX() + float(octave) * 7.0f * w;
	black = kWhiteOf[semi] < 0;
	if (!black)
		return {ox + float(kWhiteOf[semi]) * w, m_keysBox.getY(), w, m_keysBox.getHeight()};
	const float bw = w * m_blackW;
	return {ox + kBlackCentre[semi] * w - bw / 2, m_keysBox.getY(), bw, m_blackLen};
}

int HardwareView::noteAt(juce::Point<float> mm, float &depth) const
{
	for (int pass = 0; pass < 2; ++pass)
		for (int i = 0; i < 61; ++i)
		{
			bool black = false;
			const auto r = noteRect(i, black);
			if (black == (pass == 0) && r.contains(mm))
			{
				depth = (mm.y - r.getY()) / r.getHeight();
				return i;
			}
		}
	return -1;
}

void HardwareView::drawKeyboard(juce::Graphics &g)
{
	for (int pass = 0; pass < 2; ++pass)
		for (int i = 0; i < 61; ++i)
		{
			bool black = false;
			auto r = noteRect(i, black);
			if (black != (pass == 1))
				continue;
			const bool down = m_notes.down(i);
			const auto px = v(r);
			if (!black)
			{
				g.setColour(down ? m_col["white_key"].darker(0.18f) : m_col["white_key"]);
				g.fillRoundedRectangle(px.reduced(0.6f, 0).withTrimmedTop(-2), 2.0f);
				g.setColour(juce::Colour(0x30000000));
				g.fillRect(px.withHeight(4));
			}
			else
			{
				g.setColour(down ? m_col["black_key"].brighter(0.25f) : m_col["black_key"]);
				g.fillRoundedRectangle(px, 1.5f);
				g.setColour(juce::Colour(0x40ffffff));
				g.fillRect(px.reduced(px.getWidth() * 0.2f, 0).withTrimmedTop(px.getHeight() * 0.9f).withHeight(2.0f));
			}
		}
}

void HardwareView::drawRear(juce::Graphics &g)
{
	g.fillAll(juce::Colour(0xff121216));
	juce::Graphics::ScopedSaveState s(g);
	g.addTransform(juce::AffineTransform::translation(0, rearTop()));
	const auto &j = panelJson();
	g.setColour(juce::Colour::fromString("ff" + j["rear"]["colour"].toString().substring(1)));
	g.fillRoundedRectangle(v(juce::Rectangle<float>(0, 0, 1058, m_rearH)), 6.0f);
	// the AC inlet, the serial plate, the screws, the card slot
	g.setColour(juce::Colour(0xff0a0a0c));
	g.fillRoundedRectangle(v(m_acInlet), 4.0f);
	g.setColour(juce::Colour(0xff3a3a42));
	g.drawRoundedRectangle(v(m_acInlet), 4.0f, 1.0f);
	g.fillRect(v(m_acInlet.reduced(m_acInlet.getWidth() * 0.3f, m_acInlet.getHeight() * 0.25f)));
	g.setColour(juce::Colour(0xff8e8a80));
	g.drawRect(v(m_plate), 1.0f);
	for (const auto &p : m_screws)
	{
		g.setColour(juce::Colour(0xff3c3c44));
		g.fillEllipse(juce::Rectangle<float>(4.5f * kPxPerMm, 4.5f * kPxPerMm).withCentre(v(p)));
		g.setColour(juce::Colour(0xff15151a));
		g.drawLine({v(p) - juce::Point<float>(2.5f, 0), v(p) + juce::Point<float>(2.5f, 0)}, 1.0f);
	}
	g.setColour(m_col["slot"]);
	g.fillRect(v(m_rearSlot));
	// the jacks: DIN sockets and quarter-inch nuts
	for (int i = 0; i < int(m_jacks.size()); ++i)
	{
		const auto &jk = m_jacks[size_t(i)];
		const bool hover = m_hover.kind == HitKind::Jack && m_hover.index == i;
		const auto r = juce::Rectangle<float>(jk.d, jk.d).withCentre(jk.c);
		g.setColour(hover ? juce::Colour(0xff5a5a64) : juce::Colour(0xff3a3a42));
		g.fillEllipse(v(r));
		g.setColour(juce::Colour(0xff050507));
		g.fillEllipse(v(r.reduced(jk.d * (jk.din ? 0.12f : 0.25f))));
		if (jk.din)
		{
			g.setColour(juce::Colour(0xff6a6a72));
			for (int pin = 0; pin < 5; ++pin)
			{
				const float a = juce::MathConstants<float>::pi * (1.0f + float(pin) / 4.0f);
				const auto pc = v(jk.c) + juce::Point<float>(std::cos(a), -std::sin(a)) * (jk.d * 0.22f * kPxPerMm);
				g.fillEllipse(juce::Rectangle<float>(2.0f, 2.0f).withCentre(pc));
			}
		}
	}
	// POWER: the switch at ON or OFF
	const bool on = m_proc.powered(), hoverPower = m_hover.kind == HitKind::Power;
	const auto pr = v(m_power);
	g.setColour(juce::Colour(0xff0a0a0c));
	g.fillRect(pr);
	g.setColour(hoverPower ? juce::Colour(0xff6a6a76) : juce::Colour(0xff4a4a54));
	g.fillRect(on ? pr.withWidth(pr.getWidth() / 2).reduced(1.5f) : pr.withTrimmedLeft(pr.getWidth() / 2).reduced(1.5f));
	// CONTRAST: the trimmer's slot at its setting
	const float c = m_proc.params().getParameter("contrast") != nullptr ? m_proc.params().getParameter("contrast")->getValue() : 0.5f;
	const auto tr = juce::Rectangle<float>(m_contrastD, m_contrastD).withCentre(m_contrast);
	g.setColour(m_hover.kind == HitKind::Contrast || m_drag.kind == HitKind::Contrast ? juce::Colour(0xff6a6a76) : juce::Colour(0xff45454e));
	g.fillEllipse(v(tr));
	const float a = juce::MathConstants<float>::pi * (1.25f - 1.5f * c);
	const auto tc = v(m_contrast);
	const auto dir = juce::Point<float>(std::cos(a), -std::sin(a)) * (m_contrastD * 0.45f * kPxPerMm);
	g.setColour(juce::Colour(0xff101014));
	g.drawLine({tc - dir, tc + dir}, 1.5f);
	// the print
	g.setColour(m_col["legend"]);
	for (const auto *l : {&m_powerLabel, &m_onOff, &m_acLabel, &m_rearSlotLabel, &m_contrastLabel})
		drawLegend(g, *l);
	for (const auto &jk : m_jacks)
		drawLegend(g, jk.label);
	for (const auto &t : m_rearTexts)
		drawLegend(g, t);
	for (const auto &[a2, b2] : m_rearLines)
		g.drawLine({v(a2), v(b2)}, m_lineW * kPxPerMm);
	for (const auto &l : m_rearLogos)
	{
		const auto it = m_marks.find(l.mark);
		if (it != m_marks.end() && it->second.picture != nullptr)
			it->second.picture->drawWithin(g, v(l.box));
	}
	drawRearCables(g);
}

std::vector<HardwareView::RearCable> HardwareView::rearCables() const
{
	std::vector<RearCable> cables;
	for (const auto &jk : m_jacks)
	{
		RearCable c;
		c.jack = v(jk.c) + juce::Point<float>(0, rearTop());
		if (jk.id == "OUTPUT 1/L" || jk.id == "OUTPUT 2/R")
		{
			c.main = true;
			c.text = jk.id == "OUTPUT 1/L" ? "Main L out" : "Main R out";
		}
		else if (jk.id == "OUTPUT 3" || jk.id == "OUTPUT 4")
		{
			const int out = jk.id == "OUTPUT 3" ? 0 : 1;
			c.on = m_proc.outputOn(out);
			c.text = "Out " + juce::String(3 + out) + (c.on ? " output" : ": off in DAW");
		}
		else
			continue;
		cables.push_back(c);
	}
	std::sort(cables.begin(), cables.end(), [](const RearCable &a, const RearCable &b) { return a.jack.x < b.jack.x; });
	// the tags in a row under the panel, from the right edge leftwards, so they never overlap
	const auto font = barMono()(11.0f, 0);
	const float y = rearTop() + m_rearH * kPxPerMm + 92.0f;
	float right = float(kWidth) - 10.0f;
	for (auto c = cables.rbegin(); c != cables.rend(); ++c)
	{
		const float w = juce::jmax(104.0f, juce::GlyphArrangement::getStringWidth(font, c->text) + 18.0f);
		c->tag = {right - w, y, w, 27.0f};
		right -= w + 10.0f;
	}
	return cables;
}

// The four outputs' cables, as ro-drums-909's REAR draws them: each plug end on over its jack, its
// cable hanging below the panel to a tag naming the plugin output it reaches (dashed when the host
// has that output off).
void HardwareView::drawRearCables(juce::Graphics &g)
{
	juce::Graphics::ScopedSaveState s(g);
	g.addTransform(juce::AffineTransform::translation(0, -rearTop()));   // rearCables is in view pixels
	const auto cables = rearCables();
	for (const auto &c : cables)
	{
		const float tx = c.tag.getCentreX(), ty = c.tag.getY(), drop = ty - c.jack.y;
		juce::Path p;
		p.startNewSubPath(c.jack);
		p.cubicTo(c.jack.x, c.jack.y + drop * 0.75f, tx, ty - drop * 0.45f, tx, ty);
		g.setColour(juce::Colour(0xff34353b));   // lighter than the panel and the view behind it, so it shows
		g.strokePath(p, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		g.setColour(juce::Colour(0xff64666e));
		g.strokePath(p, juce::PathStrokeType(0.9f), juce::AffineTransform::translation(-0.8f, 0));
	}
	for (const auto &c : cables)
	{
		const auto disc = [&](juce::uint32 colour, float mm) {
			g.setColour(juce::Colour(colour));
			g.fillEllipse(juce::Rectangle<float>(mm * kPxPerMm, mm * kPxPerMm).withCentre(c.jack));
		};
		disc(0xff8e9095, 12.4f);   // the knurled ring
		disc(0xffb9bbbf, 9.6f);
		disc(0xff161618, 6.7f);    // the boot
	}
	g.setFont(barMono()(11.0f, 0));
	for (const auto &c : cables)
	{
		g.setColour(juce::Colour(0xff1b1d21));
		g.fillRoundedRectangle(c.tag, 6.0f);
		g.setColour(c.main ? juce::Colour(0xff7aa2f7) : c.on ? pf::col::accent : juce::Colour(0xff9aa4b1));
		juce::Path outline;
		outline.addRoundedRectangle(c.tag.reduced(0.75f), 6.0f);
		if (!c.on)
		{
			const float dash[] = {4.0f, 2.5f};
			juce::PathStrokeType(1.5f).createDashedStroke(outline, juce::Path(outline), dash, 2);
			g.fillPath(outline);
		}
		else
			g.strokePath(outline, juce::PathStrokeType(1.5f));
		g.drawText(c.text, c.tag, juce::Justification::centred, false);
	}
}

void HardwareView::drawBar(juce::Graphics &g)
{
	pf::drawBarBackground(g, m_bar);
	const auto sync = pf::syncOf(m_proc.synced(), m_proc.patterns());
	pf::drawSyncPill(g, m_bar[m_barSync], pf::syncText(sync), sync != pf::Sync::Off, m_hoverBar == m_barSync, barMono());
	pf::drawPill(g, m_bar[m_barWhole], "WHOLE UNIT", m_whole, m_hoverBar == m_barWhole, barMono());
	pf::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	pf::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() || m_notes.anyLatched() ? pf::col::accent : pf::col::status);
	pf::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == pf::Bar::kHelp, barMono());
	if (m_hoverBar != -1)
		pf::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

juce::String HardwareView::status() const
{
	if (!m_proc.romsLoaded())
		return "NO ROMS: the M1 needs its OS, PCM and table ROMs";
	juce::StringArray held = m_held.latchedNames([this](int i) { return m_keys[size_t(i)].id; });
	if (m_notes.anyLatched())
		held.add("keys");
	if (!held.isEmpty())
		return pf::heldStatus(held);
	if (m_state.song >= 0)
		return "SONG " + juce::String(m_state.song) + "   " + juce::String(m_state.bpm, 1) + " BPM";
	juce::String s = "OCT " + juce::String(m_octave > 0 ? "+" : "") + juce::String(m_octave);
	if (!m_proc.factoryPrograms())
		s << "   Programs: the OS's own (no factory preload dump in the ROM folder)";
	return s;
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_rear)
	{
		drawRear(g);
		drawBar(g);
		if (m_help)
			pf::drawHelp(g, getLocalBounds().toFloat().withTrimmedBottom(kBarHeight), "M1",
			             {"POWER: click it. Off, the M1 stops; on, it boots from its memory, as the real one does.",
			              "CONTRAST (the LCD's): drag up or down. The jacks: hover for what each is connected to.",
			              "The cables: each tag names the output it reaches in your DAW. OUTPUT 3 and 4 play once the DAW has them on."},
			             barMono());
		else if (m_hover.kind != HitKind::None && m_drag.kind == HitKind::None)
			pf::drawTooltip(g, tipFor(m_hover), getMouseXYRelative().toFloat(), getLocalBounds().toFloat().withTrimmedBottom(kBarHeight), barMono());
		return;
	}
	{
		juce::Graphics::ScopedSaveState saved(g);
		g.reduceClipRegion(0, 0, kWidth, kPanelHeight);
		g.addTransform(camera());
		drawBody(g);
		drawLcd(g);
		for (int i = 0; i < int(m_keys.size()); ++i)
			drawKey(g, i);
		for (int i = 0; i < int(m_sliders.size()); ++i)
		{
			const bool hover = (m_hover.kind == HitKind::Slider && m_hover.index == i) || (m_drag.kind == HitKind::Slider && m_drag.index == i);
			drawSlider(g, m_sliders[size_t(i)], sliderValue(m_sliders[size_t(i)]), hover);
		}
		drawJoystick(g);
		drawKeyboard(g);
	}
	drawBar(g);
	const auto panel = getLocalBounds().toFloat().withTrimmedBottom(kBarHeight);
	if (m_help)
	{
		pf::drawHelp(g, panel, "M1",
		             pf::byPlace({
		                 "A W S E D F T G Y H U J K O L P ; '   the keys C to F, from C4 (Z X: octave down / up, -2 to +2)",
		                 "0-9                                   the numeric keys",
		                 "Up / Down arrows                      UP / DOWN",
		                 "Page Up / Page Down                   PAGE + / PAGE -",
		                 "",
		                 "The keys: click (nearer the front is harder). The joystick: drag (it springs back).",
		                 "VALUE and MASTER VOLUME: drag up or down (shift = fine, the wheel too; double-click MASTER",
		                 "VOLUME for its default). MIDI plays it as MIDI IN does. WHOLE UNIT shows the joystick and all",
		                 "61 keys; off, the panel is the close-up on the controls.",
		                 "",
		                 "SYNC: PATTERN: MIDI notes 24 (C1) to 33 (A1) play songs 0 to 9 for as long as they're held.",
		             }),
		             barMono());
		return;
	}
	if (m_hover.kind != HitKind::None && m_drag.kind == HitKind::None)
		pf::drawTooltip(g, tipFor(m_hover), getMouseXYRelative().toFloat(), panel, barMono());
}

// ================================================================================ the camera

juce::AffineTransform HardwareView::camera() const
{
	if (m_whole || m_rear)
		return {};
	const auto r = v(m_closeUp);
	return juce::AffineTransform::translation(-r.getX(), -r.getY()).scaled(float(kWidth) / r.getWidth());
}

juce::Point<float> HardwareView::panelPx(juce::Point<float> p) const
{
	if (p.y >= float(kPanelHeight))
		return p;   // the bar
	return p.transformedBy(camera().inverted());
}

void HardwareView::repaintPanel(juce::Rectangle<float> px)
{
	repaint(px.transformedBy(camera()).getSmallestIntegerContainer().getIntersection({0, 0, kWidth, kPanelHeight}));
}

// ================================================================================ the mouse

HardwareView::Hit HardwareView::hitAt(juce::Point<float> px) const
{
	if (px.y >= float(kPanelHeight))
		return {};
	if (m_rear)
	{
		const auto rm = (px - juce::Point<float>(0, rearTop())) / kPxPerMm;
		if (m_power.expanded(1).contains(rm))
			return {HitKind::Power, 0};
		if (rm.getDistanceFrom(m_contrast) <= m_contrastD)
			return {HitKind::Contrast, 0};
		for (int i = 0; i < int(m_jacks.size()); ++i)
			if (rm.getDistanceFrom(m_jacks[size_t(i)].c) <= m_jacks[size_t(i)].d / 2)
				return {HitKind::Jack, i};
		return {};
	}
	const auto mm = px / kPxPerMm;
	for (int i = 0; i < int(m_keys.size()); ++i)
	{
		const auto &k = m_keys[size_t(i)];
		if (k.round ? k.mm.getCentre().getDistanceFrom(mm) <= k.mm.getWidth() / 2 : k.mm.contains(mm))
			return {HitKind::Key, i};
	}
	for (int i = 0; i < int(m_sliders.size()); ++i)
		if (m_sliders[size_t(i)].slot.expanded(2, 0).contains(mm))
			return {HitKind::Slider, i};
	if (mm.getDistanceFrom(m_stickCentre + m_stick) <= 7.0f)
		return {HitKind::Joystick, 0};
	float depth = 0;
	if (const int n = noteAt(mm, depth); n >= 0)
		return {HitKind::Note, n};
	return {};
}

juce::String HardwareView::tipFor(const Hit &h) const
{
	switch (h.kind)
	{
	case HitKind::Key: return m_keys[size_t(h.index)].id;
	case HitKind::Slider:
	{
		const auto &s = m_sliders[size_t(h.index)];
		// VALUE: the 8-bit count the OS reads; MASTER VOLUME: its 0-10 scale, to two decimals
		if (s.adc >= 0)
			return s.id + "  " + juce::String(juce::roundToInt(sliderValue(s) * 255.0f));
		return s.id + "  " + juce::String(sliderValue(s) * 10.0f, 2);
	}
	case HitKind::Joystick: return "Joystick: left and right bend the pitch, up adds vibrato and down brings in the filter LFO. It springs back when you let go.";
	case HitKind::Note: return juce::MidiMessage::getMidiNoteName(m_firstNote + h.index, true, true, 4);
	case HitKind::Power: return m_proc.powered() ? "POWER: ON (click: off)" : "POWER: OFF (click: on, and the M1 boots)";
	case HitKind::Contrast: return "CONTRAST (the LCD's)  " + juce::String(m_proc.params().getParameter("contrast")->getValue() * 10, 2) + "/10";
	case HitKind::Jack:
	{
		const auto &jk = m_jacks[size_t(h.index)];
		const int out = jk.id == "OUTPUT 3" ? 0 : jk.id == "OUTPUT 4" ? 1 : -1;
		return out >= 0 && !m_proc.outputOn(out) ? jk.tip + ". It's off in your DAW, so nothing sent there is heard" : jk.tip;
	}
	case HitKind::None: break;
	}
	return {};
}

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	const auto h = hitAt(panelPx(e.position));
	const int bar = e.position.y >= float(kPanelHeight) ? m_bar.hit(e.position) : -1;
	if (h.kind != m_hover.kind || h.index != m_hover.index || bar != m_hoverBar)
	{
		m_hover = h;
		m_hoverBar = bar;
		repaint();
	}
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hover = {};
	m_hoverBar = -1;
	repaint();
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	if (m_help)
	{
		m_help = false;
		repaint();
		return;
	}
	if (e.position.y >= float(kPanelHeight))
	{
		const int b = m_bar.hit(e.position);
		if (b == pf::Bar::kHelp)
			m_help = true;
		else if (b == m_barRear)
		{
			m_rear = !m_rear;
			m_hover = {};
		}
		else if (b == m_barSync)
		{
			m_syncList.open(*this, m_bar[m_barSync],
			                pf::syncLines(m_proc.params().getParameter(KorgM1Processor::kSyncId), m_proc.params().getParameter(KorgM1Processor::kPatternsId), pf::syncOf(m_proc.synced(), m_proc.patterns()), KorgM1Processor::standaloneApp(), true), barMono());
		}
		else if (b == m_barWhole)
		{
			m_whole = !m_whole;
			m_rear = false;
			m_hover = {};
		}
		repaint();
		return;
	}
	const auto pos = panelPx(e.position);
	const auto h = hitAt(pos);
	m_drag = {};
	switch (h.kind)
	{
	case HitKind::Key:
		if (m_held.mouseDown(h.index, e.mods))
			m_mouseKey = h.index;
		break;
	case HitKind::Slider:
	{
		const auto &s = m_sliders[size_t(h.index)];
		if (s.param.isNotEmpty())
			if (auto *p = m_proc.params().getParameter(s.param))
				p->beginChangeGesture();
		m_drag = h;
		m_dragStartY = pos.y;
		m_dragStartValue = sliderValue(s);
		break;
	}
	case HitKind::Joystick: m_drag = h; break;
	case HitKind::Power: m_proc.setPower(!m_proc.powered()); break;
	case HitKind::Contrast:
		m_drag = h;
		m_dragStartY = e.position.y;
		m_dragStartValue = m_proc.params().getParameter("contrast")->getValue();
		m_proc.params().getParameter("contrast")->beginChangeGesture();
		break;
	case HitKind::Jack: break;
	case HitKind::Note:
	{
		float depth = 0;
		noteAt(pos / kPxPerMm, depth);
		m_velocity[size_t(h.index)] = juce::jlimit(1, 127, juce::roundToInt(30.0f + 97.0f * depth));
		if (m_notes.mouseDown(h.index, e.mods))
			m_mouseNote = h.index;
		break;
	}
	case HitKind::None: break;
	}
	repaint();
}

void HardwareView::setJoystick(juce::Point<float> offset)
{
	if (offset.getDistanceFromOrigin() > m_stickTravel)
		offset = offset * (m_stickTravel / offset.getDistanceFromOrigin());
	m_stick = offset;
	m_proc.setAdc(0, uint8_t(juce::jlimit(0, 255, juce::roundToInt(128.0f + offset.x / m_stickTravel * 127.0f))));
	m_proc.setAdc(1, uint8_t(juce::jlimit(0, 255, juce::roundToInt(128.0f - offset.y / m_stickTravel * 127.0f))));
	repaintPanel(v(m_stickHousing).expanded(6));
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_drag.kind == HitKind::Slider)
	{
		const auto &s = m_sliders[size_t(m_drag.index)];
		const float range = (s.bottom - s.top) * kPxPerMm * (e.mods.isShiftDown() ? 4.0f : 1.0f);
		setSliderValue(s, m_dragStartValue - (panelPx(e.position).y - m_dragStartY) / range);
	}
	else if (m_drag.kind == HitKind::Joystick)
		setJoystick(panelPx(e.position) / kPxPerMm - m_stickCentre);
	else if (m_drag.kind == HitKind::Contrast)
	{
		auto *p = m_proc.params().getParameter("contrast");
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, m_dragStartValue - (e.position.y - m_dragStartY) / (e.mods.isShiftDown() ? 400.0f : 100.0f)));
		repaint();
	}
	else if (m_mouseNote >= 0)
	{
		// a glissando: the key under the mouse takes over
		float depth = 0;
		const int n = e.position.y < float(kPanelHeight) ? noteAt(panelPx(e.position) / kPxPerMm, depth) : -1;
		if (n >= 0 && n != m_mouseNote)
		{
			m_notes.mouseUp(m_mouseNote);
			m_velocity[size_t(n)] = juce::jlimit(1, 127, juce::roundToInt(30.0f + 97.0f * depth));
			m_mouseNote = m_notes.mouseDown(n, {}) ? n : -1;
		}
	}
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_drag.kind == HitKind::Slider)
	{
		const auto &s = m_sliders[size_t(m_drag.index)];
		if (s.param.isNotEmpty())
			if (auto *p = m_proc.params().getParameter(s.param))
				p->endChangeGesture();
	}
	if (m_drag.kind == HitKind::Joystick)
		setJoystick({});
	if (m_drag.kind == HitKind::Contrast)
		m_proc.params().getParameter("contrast")->endChangeGesture();
	m_drag = {};
	if (m_mouseKey >= 0)
		m_held.mouseUp(m_mouseKey);
	if (m_mouseNote >= 0)
		m_notes.mouseUp(m_mouseNote);
	m_mouseKey = m_mouseNote = -1;
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	// MASTER VOLUME back to its default
	const auto h = hitAt(panelPx(e.position));
	if (h.kind == HitKind::Slider)
	{
		const auto &s = m_sliders[size_t(h.index)];
		if (auto *p = s.param.isNotEmpty() ? m_proc.params().getParameter(s.param) : nullptr)
			p->setValueNotifyingHost(p->getDefaultValue());
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	const auto h = hitAt(panelPx(e.position));
	if (h.kind != HitKind::Slider)
		return;
	const auto &s = m_sliders[size_t(h.index)];
	auto *p = s.param.isNotEmpty() ? m_proc.params().getParameter(s.param) : nullptr;
	if (p != nullptr)
		p->beginChangeGesture();
	setSliderValue(s, sliderValue(s) + (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.05f : 0.25f));
	if (p != nullptr)
		p->endChangeGesture();
}

// ====================================================================== the computer keyboard

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	switch (pf::commonKey(k))
	{
	case pf::Common::Help: m_help = !m_help; repaint(); return true;
	case pf::Common::Escape:
		m_help = false;
		m_held.releaseAll(true);
		m_notes.releaseAll(true);
		repaint();
		return true;
	case pf::Common::None: break;
	}
	auto keyNamed = [this](const juce::String &id) {
		for (int i = 0; i < int(m_keys.size()); ++i)
			if (m_keys[size_t(i)].id == id)
				return i;
		return -1;
	};
	if (k.getKeyCode() == juce::KeyPress::upKey || k.getKeyCode() == juce::KeyPress::downKey)
	{
		m_held.keyDown(k.getKeyCode(), keyNamed(k.getKeyCode() == juce::KeyPress::upKey ? "UP" : "DOWN"));
		return true;
	}
	if (k.getKeyCode() == juce::KeyPress::pageUpKey || k.getKeyCode() == juce::KeyPress::pageDownKey)
	{
		m_held.keyDown(k.getKeyCode(), keyNamed(k.getKeyCode() == juce::KeyPress::pageUpKey ? "PAGE+" : "PAGE-"));
		return true;
	}
	if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown() || k.getKeyCode() == juce::KeyPress::spaceKey)
		return false;
	const auto lc = pf::usKey(k);
	if (lc >= '0' && lc <= '9')
	{
		m_held.keyDown(k.getKeyCode(), keyNamed(juce::String::charToString(lc)));
		return true;
	}
	if (lc == 'z' || lc == 'x')
	{
		m_octave = juce::jlimit(-2, 2, m_octave + (lc == 'x' ? 1 : -1));
		repaint();
		return true;
	}
	for (int i = 0; kNoteRow[i] != 0; ++i)
		if (juce::juce_wchar(kNoteRow[i]) == lc)
		{
			const int n = 60 + 12 * m_octave + i - m_firstNote;
			if (n >= 0 && n < 61)
			{
				m_velocity[size_t(n)] = 100;
				m_notes.keyDown(k.getKeyCode(), n);
			}
			return true;
		}
	return false;
}

bool HardwareView::keyStateChanged(bool)
{
	const bool a = m_held.keysChanged();
	const bool b = m_notes.keysChanged();
	return a || b;
}

void HardwareView::focusLost(FocusChangeType)
{
	m_held.focusLost();
	m_notes.focusLost();
}

} // namespace korgm1
