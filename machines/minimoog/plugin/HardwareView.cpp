#include "HardwareView.h"
#include "Fonts.h"

#include <MinimoogPanel.h>

#include <cmath>

namespace minimoog {

namespace {
using Id = MinimoogProcessor::Id;
constexpr float kPi = juce::MathConstants<float>::pi;

const juce::var &panelJson()
{
	static const juce::var json = juce::JSON::parse(juce::String::fromUTF8(MinimoogPanel::panel_json, MinimoogPanel::panel_jsonSize));
	return json;
}

juce::Colour colourOf(const juce::var &key, juce::Colour fallback = juce::Colours::magenta)
{
	if (!key.isString())
		return fallback;
	const auto c = panelJson()["colours"][juce::Identifier(key.toString())];
	if (!c.isObject())
		return fallback;
	return juce::Colour::fromString("ff" + c["hex"].toString().removeCharacters("#"));
}

float num(const juce::var &v, float fallback = 0)
{
	return v.isDouble() || v.isInt() || v.isInt64() ? float(double(v)) : fallback;
}

// The i-th item of a JSON array as a number (fallback if it isn't one).
float item(const juce::var &a, int i, float fallback = 0)
{
	auto *array = a.getArray();
	return array != nullptr && i < array->size() ? num((*array)[i], fallback) : fallback;
}

juce::Point<float> pointOf(const juce::var &p)
{
	return {item(p, 0), item(p, 1)};
}

juce::Rectangle<float> rectOf(const juce::var &bb, juce::Point<float> off = {})
{
	return juce::Rectangle<float>(item(bb, 0), item(bb, 1), item(bb, 2) - item(bb, 0), item(bb, 3) - item(bb, 1)) + off;
}

juce::Path polyline(const juce::var &points, juce::Point<float> off, bool closed)
{
	juce::Path p;
	if (auto *a = points.getArray())
		for (int i = 0; i < a->size(); ++i) {
			const auto q = pointOf((*a)[i]) + off;
			if (i == 0)
				p.startNewSubPath(q);
			else
				p.lineTo(q);
		}
	if (closed)
		p.closeSubPath();
	return p;
}

juce::Point<float> polar(juce::Point<float> c, float r, float a) { return {c.x + r * std::sin(a), c.y - r * std::cos(a)}; }

// The legends: panel.json has Futura (Medium for the section titles, Bold for the rest). macOS
// ships it; elsewhere Jost (SIL OFL, fonts/OFL-jost.txt), a Futura revival, bundled.
juce::Font legendFont(const juce::String &spec)
{
	static const bool futura = juce::Font::findAllTypefaceNames().contains("Futura");
	const bool medium = spec.containsIgnoreCase("medium");
	if (futura)
		return juce::Font(juce::FontOptions("Futura", medium ? "Medium" : "Bold", 10.0f));
	return fonts::jost(medium);
}

// A legend as glyph paths, its ink box fitted to the measured one (box: the ink box, cap height to
// baseline): the height exactly, the width within a quarter of the face's own. The file's
// hyphen-minus is printed as long as Futura's en dash ("-2", "M-SEC.", "A-440": the dashed legends
// fit their boxes to 13 % with it, against up to 49 % with Futura's short hyphen).
void drawLegend(juce::Graphics &g, const juce::String &text, juce::Rectangle<float> box, const juce::Font &font, juce::Colour c)
{
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text.replaceCharacter('-', juce::juce_wchar(0x2013)), 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto bb = p.getBounds();
	if (bb.isEmpty() || box.isEmpty())
		return;
	const float s = box.getHeight() / bb.getHeight();
	const float sx = text.length() > 1 ? juce::jlimit(0.8f, 1.25f, box.getWidth() / (bb.getWidth() * s)) : 1.0f;
	p.applyTransform(juce::AffineTransform::translation(-bb.getCentreX(), -bb.getY()).scaled(s * sx, s).translated(box.getCentreX(), box.getY()));
	g.setColour(c);
	g.fillPath(p);
}

// Walnut: the board's colour with fine grain along its length (vertical: up and down).
void wood(juce::Graphics &g, const juce::Path &shape, juce::Colour base, bool vertical, int seed)
{
	g.setColour(base);
	g.fillPath(shape);
	juce::Graphics::ScopedSaveState s(g);
	g.reduceClipRegion(shape);
	const auto r = shape.getBounds();
	const float across = vertical ? r.getWidth() : r.getHeight(), along = vertical ? r.getHeight() : r.getWidth();
	juce::Random rng(seed);
	const int n = juce::jmax(4, int(across / 0.55f));
	for (int i = 0; i < n; ++i) {
		const float pos = rng.nextFloat() * across, w = 0.12f + rng.nextFloat() * 0.5f;
		const float amp = 0.3f + rng.nextFloat() * 1.6f, wave = 40.0f + rng.nextFloat() * 160.0f, phase = rng.nextFloat() * 6.3f;
		juce::Path streak;
		for (float t = -2; t <= along + 8; t += 6) {
			const float d = pos + amp * std::sin(phase + t / wave * 2 * kPi);
			const juce::Point<float> q = vertical ? juce::Point<float>(r.getX() + d, r.getY() + t) : juce::Point<float>(r.getX() + t, r.getY() + d);
			if (t <= -2)
				streak.startNewSubPath(q);
			else
				streak.lineTo(q);
		}
		const bool dark = rng.nextFloat() < 0.7f;
		g.setColour((dark ? juce::Colour(0xff1c0e05) : juce::Colour(0xffd9a274)).withAlpha(0.05f + rng.nextFloat() * (dark ? 0.16f : 0.07f)));
		g.strokePath(streak, juce::PathStrokeType(w));
	}
}

// A black Phillips head.
void screw(juce::Graphics &g, juce::Point<float> c, float d, juce::Colour colour)
{
	const float r = d / 2;
	g.setColour(juce::Colours::black.withAlpha(0.5f));
	g.fillEllipse(c.x - r, c.y - r + 0.25f, d, d);
	juce::ColourGradient sg(colour.brighter(0.6f), c.x - r * 0.6f, c.y - r * 0.7f, colour.darker(0.6f), c.x + r, c.y + r, true);
	g.setGradientFill(sg);
	g.fillEllipse(c.x - r, c.y - r, d, d);
	g.setColour(juce::Colours::black.withAlpha(0.8f));
	g.drawLine(c.x - r * 0.6f, c.y, c.x + r * 0.6f, c.y, r * 0.22f);
	g.drawLine(c.x, c.y - r * 0.6f, c.x, c.y + r * 0.6f, r * 0.22f);
}

// A 1/4 in jack: the chrome nut (a hexagon), its washer, the sleeve and the hole.
void jack(juce::Graphics &g, juce::Point<float> c, const juce::var &v)
{
	const float nut = num(v["nut_d"], 15.0f), sleeve = num(v["sleeve_d"], 8.0f), hole = num(v["hole_d"], 6.4f);
	const auto chrome = colourOf(v["colour"], juce::Colour(0xffd6d6d2));
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.fillEllipse(c.x - nut / 2, c.y - nut / 2 + 0.8f, nut, nut);
	juce::ColourGradient washer(chrome.brighter(0.2f), c.x, c.y - nut / 2, chrome.darker(0.45f), c.x, c.y + nut / 2, false);
	g.setGradientFill(washer);
	g.fillEllipse(c.x - nut / 2, c.y - nut / 2, nut, nut);
	juce::Path hex;
	const float rh = nut * 0.5f * 0.86f;
	for (int k = 0; k < 6; ++k) {
		const auto q = polar(c, rh, kPi / 6 + float(k) * kPi / 3);
		if (k == 0)
			hex.startNewSubPath(q);
		else
			hex.lineTo(q);
	}
	hex.closeSubPath();
	juce::ColourGradient face(chrome.brighter(0.35f), c.x - rh, c.y - rh, chrome.darker(0.3f), c.x + rh, c.y + rh, false);
	g.setGradientFill(face);
	g.fillPath(hex);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.strokePath(hex, juce::PathStrokeType(0.25f));
	juce::ColourGradient sl(chrome.darker(0.5f), c.x, c.y - sleeve / 2, chrome.brighter(0.25f), c.x, c.y + sleeve / 2, false);
	g.setGradientFill(sl);
	g.fillEllipse(c.x - sleeve / 2, c.y - sleeve / 2, sleeve, sleeve);
	g.setColour(colourOf(v["hole_colour"], juce::Colour(0xff060606)));
	g.fillEllipse(c.x - hole / 2, c.y - hole / 2, hole, hole);
}

// The rear's jacks (panel.json "rear"): where each is, in view mm, and whether it takes a cable.
struct RearJack {
	juce::String id;
	juce::Point<float> c;
	float d = 15;
	bool cable = false, strig = false;
	juce::var v;
};
const std::vector<RearJack> &rearJacks()
{
	static const std::vector<RearJack> list = [] {
		std::vector<RearJack> out;
		const auto &r = panelJson()["rear"];
		if (auto *a = r["jacks"].getArray())
			for (const auto &v : *a) {
				RearJack j;
				j.id = v["id"].toString();
				j.c = {num(v["x"]), num(r["row_y"])};
				j.strig = v["kind"].toString() == "s_trig";
				j.d = j.strig ? num(v["d"], 16.9f) : num(v["nut_d"], 15.0f);
				j.cable = bool(v["cable"]);
				j.v = v;
				out.push_back(j);
			}
		return out;
	}();
	return list;
}

// The rear strip's legends: a plain bold sans (Helvetica as on the strip, else Arial or the
// default), set by cap height, centred on x (or from x, left).
juce::Font rearFont()
{
	static const juce::String family = [] {
		const auto names = juce::Font::findAllTypefaceNames();
		for (const char *f : {"Helvetica", "Arial"})
			if (names.contains(f))
				return juce::String(f);
		return juce::Font::getDefaultSansSerifFontName();
	}();
	return juce::Font(juce::FontOptions(family, 10.0f, juce::Font::bold));
}

void rearText(juce::Graphics &g, const juce::String &text, float x, float top, float cap, juce::Colour c, bool centred = true)
{
	static const float capH = [] {
		juce::GlyphArrangement ga;
		ga.addLineOfText(rearFont(), "H", 0, 0);
		juce::Path p;
		ga.createPath(p);
		return juce::jmax(1.0f, p.getBounds().getHeight());
	}();
	juce::GlyphArrangement ga;
	ga.addLineOfText(rearFont(), text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const float s = cap / capH;
	const auto bb = p.getBounds();
	p.applyTransform(juce::AffineTransform::scale(s).translated(centred ? x - bb.getCentreX() * s : x - bb.getX() * s, top + cap));
	g.setColour(c);
	g.fillPath(p);
}

// The two cables INPUT EXT. SIGNAL takes, a colour each: the owners' patch cable from PHONES, the
// DAW's (the sidechain). The mains cord stays black.
const juce::Colour kPhonesCable{0xfff08a24}, kDawCable{0xff3f7fe0}, kMainsCord{0xff0d0d0d};

// A cable's plug seen end on: its boot over the jack's nut, in the cable's colour, lit from the
// upper left (the cable leaves its centre: cableRun from there).
void plugBoot(juce::Graphics &g, juce::Point<float> c, juce::Colour colour, bool shadow)
{
	const float d = 13.4f;
	if (shadow) {
		g.setColour(juce::Colours::black.withAlpha(0.45f));
		g.fillEllipse(juce::Rectangle<float>(d + 0.8f, d + 0.8f).withCentre(c + juce::Point<float>(0.7f, 1.3f)));
	}
	g.setColour(colour);
	g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(c));
	g.setColour(juce::Colours::black.withAlpha(0.55f));
	g.drawEllipse(juce::Rectangle<float>(d, d).withCentre(c), 0.5f);
	g.setColour(juce::Colour(0xff1c1c1c));
	g.fillEllipse(juce::Rectangle<float>(d * 0.56f, d * 0.56f).withCentre(c));
	juce::Path rim;
	rim.addCentredArc(c.x, c.y, d / 2 - 0.9f, d / 2 - 0.9f, 0, -1.9f, -0.2f, true);
	g.setColour(colour.brighter(0.6f));
	g.strokePath(rim, juce::PathStrokeType(0.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// Its cable: a shadow (the front's; the rear has none), the jacket, a soft highlight along it.
void cableRun(juce::Graphics &g, const juce::Path &p, juce::Colour colour, bool shadow)
{
	const auto round = [](float w) { return juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };
	if (shadow) {
		g.setColour(juce::Colours::black.withAlpha(0.35f));
		g.strokePath(p, round(6.0f), juce::AffineTransform::translation(1.0f, 1.6f));
	}
	g.setColour(colour);
	g.strokePath(p, round(4.2f));
	g.setColour(colour == kMainsCord ? juce::Colour(0xff454545) : colour.brighter(0.7f).withAlpha(0.6f));
	g.strokePath(p, round(0.8f), juce::AffineTransform::translation(-0.8f, -0.6f));
}

// Brushed aluminium: fine streaks along x.
void brushed(juce::Graphics &g, juce::Rectangle<float> r, int seed)
{
	juce::Random rng(seed);
	for (float y = r.getY() + 0.3f; y < r.getBottom(); y += 0.45f) {
		g.setColour((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha(0.03f + 0.04f * rng.nextFloat()));
		const float x0 = r.getX() + rng.nextFloat() * r.getWidth() * 0.3f, x1 = r.getRight() - rng.nextFloat() * r.getWidth() * 0.3f;
		g.fillRect(x0, y, x1 - x0, 0.18f);
	}
}

// The parameter hints in panel.json -> the processor's IDs.
const std::map<juce::String, const char *> &paramMap()
{
	static const std::map<juce::String, const char *> m = {
		{"tune", Id::tune},
		{"glide", Id::glide},
		{"mod_mix", Id::modMix},
		{"osc1_range", Id::range1},
		{"osc2_range", Id::range2},
		{"osc3_range", Id::range3},
		{"osc2_freq", Id::freq2},
		{"osc3_freq", Id::freq3},
		{"osc1_waveform", Id::wave1},
		{"osc2_waveform", Id::wave2},
		{"osc3_waveform", Id::wave3},
		{"osc1_volume", Id::vol1},
		{"osc2_volume", Id::vol2},
		{"osc3_volume", Id::vol3},
		{"ext_volume", Id::volExt},
		{"noise_volume", Id::volNoise},
		{"cutoff", Id::cutoff},
		{"emphasis", Id::emphasis},
		{"contour_amount", Id::amount},
		{"filter_attack", Id::fAttack},
		{"filter_decay", Id::fDecay},
		{"filter_sustain", Id::fSustain},
		{"loudness_attack", Id::lAttack},
		{"loudness_decay", Id::lDecay},
		{"loudness_sustain", Id::lSustain},
		{"main_volume", Id::volume},
		{"phones_volume", Id::phones},
		{"osc_modulation", Id::oscMod},
		{"osc3_control", Id::osc3Control},
		{"osc1_on", Id::on1},
		{"ext_on", Id::onExt},
		{"osc2_on", Id::on2},
		{"noise_on", Id::onNoise},
		{"osc3_on", Id::on3},
		{"noise_color", Id::noise},
		{"filter_modulation", Id::filterMod},
		{"keyboard_control_1", Id::kbd1},
		{"keyboard_control_2", Id::kbd2},
		{"main_output_on", Id::mainOut},
		{"a440", Id::a440},
		{"power", Id::power},
		{"glide_on", Id::glideOn},
		{"decay_on", Id::decay},
		{"phones_to_ext", Id::phonesToExt},
	};
	return m;
}

const char *const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
juce::String noteName(int midi) { return juce::String(kNoteNames[midi % 12]) + juce::String(midi / 12 - 1); }

// The computer keyboard: two rows from C, as in most hosts (C4 at octave 0).
const char kKeyRow[] = "awsedftgyhujkolp;'";

// The shared panel frame's monospace (host/PanelFrame.h): weight 0 regular, 1 medium, 2 semibold.
const lemus::panel::Mono kMono = [](float size, int weight) {
	return fonts::mono(size, weight >= 2 ? fonts::Weight::SemiBold : weight == 1 ? fonts::Weight::Medium : fonts::Weight::Regular);
};
} // namespace

// ====================================================================== the panel

const char *HardwareView::paramIdOf(const juce::String &panelParam)
{
	const auto &m = paramMap();
	const auto it = m.find(panelParam);
	return it == m.end() ? nullptr : it->second;
}

juce::String HardwareView::layoutMismatch()
{
	const auto frames = panelJson()["frames"];
	const float panelH = num(frames["panel"]["h"]), deckW = num(frames["deck"]["w"]), deckH = num(frames["deck"]["h"]);
	const float x0 = num(frames["placement"]["panel_x0_in_deck"]);
	juce::String out;
	if (std::abs(deckW - kViewW) > 0.01f || std::abs(panelH + deckH - kViewH) > 0.01f)
		out << "the view is " << kViewW << " x " << kViewH << " mm, the frames " << deckW << " x " << (panelH + deckH) << "; ";
	if (std::abs(x0 - kPanelX) > 0.01f || std::abs(panelH - kDeckY) > 0.01f)
		out << "the panel sits at x " << kPanelX << ", the deck at y " << kDeckY << ", the file says " << x0 << ", " << panelH;
	return out;
}

const std::vector<HardwareView::Element> &HardwareView::elements()
{
	static const std::vector<Element> list = [] {
		std::vector<Element> out;
		if (auto *a = panelJson()["elements"].getArray())
			for (const auto &v : *a) {
				Element e;
				e.type = v["type"].toString();
				e.id = v["id"].toString();
				e.param = v["param"].toString();
				e.label = v["label"].toString();
				e.off = v["frame"].toString() == "deck" ? juce::Point<float>(0, kDeckY) : juce::Point<float>(kPanelX, 0);
				e.box = rectOf(v["bbox"], e.off);
				e.centre = juce::Point<float>(num(v["x"], e.box.getCentreX() - e.off.x), num(v["y"], e.box.getCentreY() - e.off.y)) + e.off;
				e.v = v;
				e.paramId = paramIdOf(e.param);
				if (e.type == "key") {
					e.key = int(num(v["midi"])) - kLowKeyNote;
					e.outline = polyline(v["points"], e.off, true);
					if (bool(v["white"]))
						e.outline = e.outline.createPathWithRoundedCorners(num(v["front_corner_r"], 0.8f));
				}
				out.push_back(e);
			}
		return out;
	}();
	return list;
}

HardwareView::HardwareView(MinimoogProcessor &p) : m_proc(p)
{
	setSize(kWidth, kHeight);
	setWantsKeyboardFocus(true);
	setOpaque(true);
	const auto &all = elements();
	m_keyElement.assign(size_t(kKeys), -1);
	for (size_t i = 0; i < all.size(); ++i) {
		const auto &e = all[i];
		if (e.type == "knob" && e.paramId != nullptr)
			m_knobs.push_back(int(i));
		else if (e.type == "rocker" && e.paramId != nullptr)
			m_rockers.push_back(int(i));
		else if (e.type == "wheel")
			m_wheels.push_back(int(i));
		else if (e.type == "led")
			m_lamps.push_back(int(i));
		else if (e.type == "key" && e.key >= 0 && e.key < kKeys)
			m_keyElement[size_t(e.key)] = int(i);
		else if (e.type == "jack" && e.paramId != nullptr)
			m_phonesJack = int(i);
	}
	m_held.reset(size_t(kKeys), [this](int key, bool down) { pressKey(key, down); });
	// the bar: what INPUT EXT. SIGNAL takes, the DAW's sidechain or the owners' feedback cable from
	// PHONES (drawBar sets its tooltip)
	m_barExt = m_bar.add(lemus::panel::inputPillWidth("EXT IN", {"PHONES"}));
	m_barRear = m_bar.add(lemus::panel::Bar::kRear,
	                      p.standalone() ? "The rear: INPUT EXT. SIGNAL, with your audio input's cable (blue) or the one from PHONES (orange) in it"
	                                     : "The rear: INPUT EXT. SIGNAL, with the DAW's cable (blue) or the one from PHONES (orange) in it");
	// The nameplate's marks come from the user's artwork (MinimoogProcessor::artworkSpec): a place's
	// own file, drawn as it looks in its box, or an older pack's outline (deck millimetres, in the
	// panel's colour); without either the plate is plain black. Ids are the logo elements' "logo".
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_snap = p.snapshot();
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	m_held.releaseAll(true);
}

// ====================================================================== parameters, keys, wheels

float HardwareView::paramValue(const char *id) const
{
	if (id != nullptr)
		if (auto *p = m_proc.params().getParameter(id))
			return p->getValue();
	return 0;
}

void HardwareView::setParamValue(const char *id, float v)
{
	if (id != nullptr)
		if (auto *p = m_proc.params().getParameter(id))
			p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
}

juce::String HardwareView::paramText(const char *id) const
{
	if (id != nullptr)
		if (auto *p = m_proc.params().getParameter(id))
			return p->getName(40) + "  " + p->getCurrentValueAsText();
	return {};
}

void HardwareView::beginGesture(const char *id)
{
	if (id != nullptr)
		if (auto *p = m_proc.params().getParameter(id))
			p->beginChangeGesture();
}

void HardwareView::endGesture(const char *id)
{
	if (id != nullptr)
		if (auto *p = m_proc.params().getParameter(id))
			p->endChangeGesture();
}

// The RANGE and WAVEFORM switches: their parameter's item is the detent, in panel order.
int HardwareView::detentOf(const Element &e) const
{
	if (auto *p = dynamic_cast<juce::AudioParameterChoice *>(m_proc.params().getParameter(e.paramId)))
		return p->getIndex();
	return 0;
}

void HardwareView::setDetent(const Element &e, int detent)
{
	if (auto *p = dynamic_cast<juce::AudioParameterChoice *>(m_proc.params().getParameter(e.paramId))) {
		detent = juce::jlimit(0, p->choices.size() - 1, detent);
		if (detent != p->getIndex())
			p->setValueNotifyingHost(p->convertTo0to1(float(detent)));
	}
}

// Where a knob points, in degrees from 12 o'clock, clockwise.
float HardwareView::knobAngle(const Element &e) const
{
	const auto rot = e.v["rotation"];
	if (auto *d = rot["detents_deg"].getArray(); d != nullptr && !d->isEmpty())
		return item(rot["detents_deg"], juce::jlimit(0, d->size() - 1, detentOf(e)));
	return num(rot["min_deg"], -150) + (num(rot["max_deg"], 150) - num(rot["min_deg"], -150)) * paramValue(e.paramId);
}

// A rocker's on_side end pressed in. WHITE is printed above the noise rocker and PINK below: its
// top end pressed is WHITE (the parameter's first item).
bool HardwareView::rockerOnSidePressed(const Element &e) const
{
	const bool high = paramValue(e.paramId) >= 0.5f;
	return e.param == "noise_color" ? !high : high;
}

float HardwareView::wheelValue(const Element &e) const
{
	if (e.param == "pitch_bend")
		return m_pitchPending ? m_pitch : float(m_snap.pitchWheel);
	return m_modPending ? m_mod : float(m_snap.modWheel);
}

void HardwareView::setWheel(const Element &e, float value)
{
	value = juce::jlimit(0.0f, 1.0f, value);
	if (e.param == "pitch_bend") {
		// the centre detent catches the wheel near the middle
		if (std::abs(value - 0.5f) < 0.018f)
			value = 0.5f;
		m_pitch = value;
		m_pitchPending = true;
		m_proc.setPitchWheel(value);
	} else {
		m_mod = value;
		m_modPending = true;
		m_proc.setModWheel(value);
	}
	repaint();
}

void HardwareView::pressKey(int key, bool down)
{
	if (key < 0 || key >= kKeys)
		return;
	m_proc.setKey(key, down);
	repaint();
}

void HardwareView::timerCallback()
{
	// Repaint what changed: a key MIDI holds, a wheel, a parameter the host moved, POWER.
	followInput();
	const auto s = m_proc.snapshot();
	bool changed = s.keys != m_snap.keys || s.overload != m_snap.overload || hostIn() != m_hostShown;
	if (m_pitchPending && std::abs(s.pitchWheel - m_pitch) < 1e-6)
		m_pitchPending = false;
	if (m_modPending && std::abs(s.modWheel - m_mod) < 1e-6)
		m_modPending = false;
	changed = changed || (!m_pitchPending && s.pitchWheel != m_snap.pitchWheel) || (!m_modPending && s.modWheel != m_snap.modWheel);
	m_snap = s;
	const auto &all = elements();
	size_t n = 0;
	m_shown.resize(m_knobs.size() + m_rockers.size(), -1.0f);
	for (const auto *list : {&m_knobs, &m_rockers})
		for (int i : *list) {
			const float v = paramValue(all[size_t(i)].paramId);
			changed = changed || v != m_shown[n];
			m_shown[n++] = v;
		}
	// a resize has settled: the drawing again at the window's scale
	const bool rescale = m_static.isValid() && std::abs(m_lastPhys - m_staticScale) > 0.01f && juce::Time::getMillisecondCounter() - m_resizedAt >= 200;
	if (changed || rescale)
		repaint();
}

// ====================================================================== the still parts

void HardwareView::drawStaticElement(juce::Graphics &g, const Element &e)
{
	const auto &v = e.v;
	const auto colour = colourOf(v["colour"]);
	if (e.type == "region" || e.type == "case") {
		const float r = num(v["corner_r"]), rb = num(v["corner_r_bottom"], num(v["corner_r_front"]));
		juce::Path shape;
		if (e.id.startsWith("cheek_")) {
			// the case's cheeks run on up beside the raised panel, as the top views show them, rounded
			// at the rear
			juce::Path front;
			front.addRoundedRectangle(e.box.getX(), e.box.getBottom() - 20.0f, e.box.getWidth(), 20.0f, rb, rb, false, false, true, true);
			shape.addRoundedRectangle(e.box.getX(), 0.0f, e.box.getWidth(), e.box.getBottom() - 10.0f, 4.0f, 4.0f, true, true, false, false);
			shape.addPath(front);
			shape.setUsingNonZeroWinding(true);
		} else if (rb > 0)
			shape.addRoundedRectangle(e.box.getX(), e.box.getY(), e.box.getWidth(), e.box.getHeight(), rb, rb, false, false, true, true);
		else
			shape.addRoundedRectangle(e.box, r);
		const auto key = v["colour"].toString();
		if (key == "walnut" || key == "walnut_dark") {
			const bool vertical = e.box.getHeight() > e.box.getWidth() * 3;
			wood(g, shape, colour, vertical, e.id.hashCode());
			if (e.id == "trim_strip") {
				// its edges a shade darker, the face lit from above
				juce::ColourGradient lit(juce::Colours::white.withAlpha(0.06f), 0, e.box.getY(), juce::Colours::black.withAlpha(0.12f), 0, e.box.getBottom(), false);
				g.setGradientFill(lit);
				g.fillPath(shape);
				g.setColour(colourOf(v["edge_colour"], colour.darker(0.4f)));
				g.strokePath(shape, juce::PathStrokeType(0.6f));
			}
		} else if (key == "aluminium") {
			// brushed, the light from above
			const bool tall = e.box.getHeight() > e.box.getWidth();
			juce::ColourGradient al(colour.brighter(0.12f), e.box.getX(), e.box.getY(), colour.darker(0.18f), tall ? e.box.getRight() : e.box.getX(),
			                        tall ? e.box.getY() : e.box.getBottom(), false);
			g.setGradientFill(al);
			g.fillPath(shape);
			if (e.id == "hinge") {
				// a piano hinge: its knuckles
				g.setColour(colour.darker(0.55f));
				for (float x = e.box.getX() + 9.0f; x < e.box.getRight(); x += 12.7f)
					g.fillRect(x, e.box.getY(), 0.35f, e.box.getHeight());
			}
		} else if (key == "faceplate") {
			g.setColour(colour);
			g.fillPath(shape);
			// satin: a faint sheen towards the top, the face leaning back to the light
			juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.035f), 0, e.box.getY(), juce::Colours::black.withAlpha(0.06f), 0, e.box.getBottom(), false);
			g.setGradientFill(sheen);
			g.fillPath(shape);
			// the trim strip's shadow along its top edge
			juce::ColourGradient sh(juce::Colours::black.withAlpha(0.55f), 0, e.box.getY(), juce::Colours::black.withAlpha(0.0f), 0, e.box.getY() + 2.2f, false);
			g.setGradientFill(sh);
			g.fillRect(e.box.withHeight(2.2f));
		} else if (key == "lh_plate") {
			juce::ColourGradient pl(colour.brighter(0.05f), 0, e.box.getY(), colour.darker(0.12f), 0, e.box.getBottom(), false);
			g.setGradientFill(pl);
			g.fillPath(shape);
		} else if (key == "nameplate") {
			g.setColour(juce::Colours::black.withAlpha(0.4f));
			g.fillRoundedRectangle(e.box.translated(0.3f, 0.5f), r);
			g.setColour(colour);
			g.fillPath(shape);
			g.setColour(juce::Colours::white.withAlpha(0.08f));
			g.strokePath(shape, juce::PathStrokeType(0.3f));
		} else {
			g.setColour(colour);
			g.fillPath(shape);
		}
	} else if (e.type == "line") {
		g.setColour(colour);
		g.strokePath(polyline(v["points"], e.off, false), juce::PathStrokeType(num(v["stroke"], 0.7f), juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
	} else if (e.type == "text") {
		drawLegend(g, e.label, e.box, legendFont(v["font"].toString()), colour);
	} else if (e.type == "symbol") {
		if (e.label == "screw") {
			screw(g, e.centre, num(v["d"], 3.5f), colour);
		} else if (auto *paths = v["paths"].getArray()) {
			g.setColour(colour);
			for (const auto &p : *paths)
				g.strokePath(polyline(p, e.off, false), juce::PathStrokeType(num(v["stroke"], 0.55f), juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
		}
	} else if (e.type == "logo") {
		const auto it = m_logos.find(v["logo"].toString());
		if (it != m_logos.end() && it->second.picture != nullptr) {
			it->second.picture->drawWithin(g, rectOf(v["bbox"], e.off));
		} else if (it != m_logos.end()) {
			g.setColour(colour);
			g.fillPath(it->second.outline, juce::AffineTransform::translation(e.off));
		}
	} else if (e.type == "knob") {
		// the printed scale: its ticks, the long ones out to r_outer_long
		const auto sc = v["scale"];
		const float r0 = num(sc["r_inner"], 11.8f), r1 = num(sc["r_outer"], 15.0f), rl = num(sc["r_outer_long"], r1);
		g.setColour(colourOf(sc["colour"], colourOf("print_white")));
		if (auto *angles = sc["angles_deg"].getArray())
			for (const auto &deg : *angles) {
				const float d = num(deg);
				bool isLong = false;
				if (auto *longAt = sc["long_at_deg"].getArray())
					for (const auto &l : *longAt)
						isLong = isLong || std::abs(num(l) - d) < 0.05f;
				const float a = juce::degreesToRadians(d);
				g.drawLine({polar(e.centre, r0, a), polar(e.centre, isLong ? rl : r1, a)}, num(sc["tick_w"], 0.65f));
			}
	} else if (e.type == "jack") {
		jack(g, e.centre, v);
	} else if (e.type == "wheel") {
		const auto slot = rectOf(v["opening"]["bbox"], e.off);
		g.setColour(colourOf(v["opening"]["colour"], juce::Colours::black));
		g.fillRoundedRectangle(slot, 1.2f);
		g.setColour(juce::Colours::white.withAlpha(0.08f));
		g.drawRoundedRectangle(slot.expanded(0.2f), 1.3f, 0.3f);
	} else if (e.type == "key") {
		drawKey(g, e, false, false);
	}
}

void HardwareView::renderStatic(juce::Graphics &g)
{
	const auto &all = elements();
	const auto find = [&](const char *id) -> const Element * {
		for (const auto &e : all)
			if (e.id == id)
				return &e;
		return nullptr;
	};
	g.fillAll(juce::Colour(0xff141312));

	// Between the cheeks (which run up beside the raised panel) and the panel's ends: the cheeks'
	// inner faces in shade, dark along the trim strip's ends and the aluminium end plates.
	const auto *cheekL = find("cheek_left");
	const auto *cheekR = find("cheek_right");
	const auto *plateL = find("end_plate_left");
	const auto *plateR = find("end_plate_right");
	const auto *trim = find("trim_strip");
	if (cheekL != nullptr && cheekR != nullptr && plateL != nullptr && plateR != nullptr && trim != nullptr) {
		const auto inner = colourOf("walnut_dark").darker(0.35f);
		for (const bool left : {true, false}) {
			const float x0 = left ? cheekL->box.getRight() : plateR->box.getRight();
			const float x1 = left ? plateL->box.getX() : cheekR->box.getX();
			juce::Path gap;
			gap.addRectangle(x0, 2.0f, x1 - x0, kDeckY - 2.0f);
			wood(g, gap, inner, true, left ? 11 : 12);
			// darker towards the panel, into the case
			juce::ColourGradient sh(juce::Colours::black.withAlpha(0.15f), left ? x0 : x1, 0, juce::Colours::black.withAlpha(0.6f), left ? x1 : x0, 0, false);
			g.setGradientFill(sh);
			g.fillPath(gap);
			g.setColour(juce::Colours::black.withAlpha(0.8f));
			g.fillRect(left ? x1 - 0.8f : x0, trim->box.getBottom(), 0.8f, kDeckY - trim->box.getBottom());
			g.fillRect(left ? trim->box.getX() - 0.6f : trim->box.getRight(), 2.0f, 0.6f, trim->box.getBottom() - 2.0f);
		}
	}

	// The deck first (the panel's hinge sits over its rear edge), then the panel.
	for (const char *frame : {"deck", "panel"}) {
		auto inFrame = [&](const Element &e) { return e.v["frame"].toString() == frame; };
		for (const auto &e : all)
			if (inFrame(e) && (e.type == "case" || e.type == "region"))
				drawStaticElement(g, e);
		if (juce::String(frame) == "deck") {
			// the key bed's gaps, the keys' shade under the name board, the keys (white, then black)
			const float x0 = find("lh_side_right") != nullptr ? find("lh_side_right")->box.getRight() : 90.7f;
			const float kx1 = find("keybed_end_right") != nullptr ? find("keybed_end_right")->box.getX() : 704.5f;
			const auto bed = juce::Rectangle<float>(x0, kDeckY + 82.64f, kx1 - x0, 217.02f - 82.64f);
			g.setColour(colourOf("key_gap"));
			g.fillRect(bed);
			for (int pass = 0; pass < 2; ++pass)
				for (const auto &e : all)
					if (e.type == "key" && bool(e.v["white"]) == (pass == 0))
						drawKey(g, e, false, false);
			juce::ColourGradient under(juce::Colours::black.withAlpha(0.5f), 0, bed.getY(), juce::Colours::black.withAlpha(0.0f), 0, bed.getY() + 6.0f, false);
			g.setGradientFill(under);
			g.fillRect(bed.withHeight(6.0f));
			// the name board's front edge and the rail's back edge, a little proud of the keys
			if (const auto *nb = find("name_board")) {
				g.setColour(colourOf("walnut_dark").darker(0.3f));
				g.fillRect(nb->box.getX(), nb->box.getBottom() - 0.6f, nb->box.getWidth(), 0.6f);
			}
			// the panel's shadow on the name board's rear edge
			juce::ColourGradient rear(juce::Colours::black.withAlpha(0.45f), 0, kDeckY, juce::Colours::black.withAlpha(0.0f), 0, kDeckY + 4.0f, false);
			g.setGradientFill(rear);
			g.fillRect(10.85f, kDeckY, 699.9f, 4.0f);
		}
		for (const char *type : {"line", "text", "symbol", "logo", "knob", "jack", "wheel"})
			for (const auto &e : all)
				if (inFrame(e) && e.type == type)
					drawStaticElement(g, e);
	}
}

// The Minimoog's back (panel.json "rear", measured off SN 8034): the module's back alone, flat and
// straight on, the walnut trim on top, the back cover's lip with the jack strip, the cover under
// it; no case (no perspective or shadows, as every machine's rear; textures as the front has them).
void HardwareView::renderRear(juce::Graphics &g)
{
	const auto &r = panelJson()["rear"];
	const auto alu = colourOf("aluminium", juce::Colour(0xffc4c7cb));
	const auto walnut = colourOf("walnut");
	const auto box = [&](const juce::var &b) { return rectOf(b); };
	g.fillAll(juce::Colour(0xff141312));
	const auto trim = box(r["trim"]), lip = box(r["lip"]), slope = box(r["slope"]);

	const auto edge = alu.darker(0.45f);
	// the sloped cover and its five screws
	{
		g.setColour(alu);
		g.fillRect(slope);
		brushed(g, slope, 31);
		g.setColour(edge);
		g.fillRect(slope.withHeight(0.4f));
		g.fillRect(slope.withTrimmedTop(slope.getHeight() - 0.4f));
		const auto &ss = r["slope_screws"];
		if (auto *xs = ss["x"].getArray())
			for (const auto &x : *xs)
				screw(g, {num(x), num(ss["y"])}, num(ss["d"], 5.0f), alu.darker(0.15f));
	}
	// the lip, the label strip across it
	{
		g.setColour(alu.darker(0.06f));
		g.fillRect(lip);
		brushed(g, lip, 32);
		const auto strip = box(r["strip"]);
		g.setColour(alu.brighter(0.18f));
		g.fillRect(strip);
		g.setColour(edge);
		g.fillRect(strip.withHeight(0.25f));
		g.fillRect(strip.withTrimmedTop(strip.getHeight() - 0.25f));
		g.fillRect(lip.withWidth(0.4f));
		g.fillRect(lip.withTrimmedLeft(lip.getWidth() - 0.4f));
	}
	// the module's walnut trim over it
	{
		juce::Path p;
		p.addRectangle(trim);
		wood(g, p, walnut, false, 23);
	}

	const auto legend = juce::Colour(0xff1a1a1a);
	const float cap = num(r["legend_cap"], 1.8f);
	// the lip's screws
	{
		const auto &sc = r["screws"];
		if (auto *xs = sc["x"].getArray())
			for (const auto &x : *xs)
				screw(g, {num(x), num(sc["y"])}, num(sc["d"], 4.2f), colourOf("screw", juce::Colour(0xff202020)));
	}
	// the line-voltage switch: a grey plate, the slider in its lower half
	{
		const auto &s = r["line_switch"];
		const auto plate = juce::Rectangle<float>(num(s["w"]), num(s["h"])).withCentre({num(s["x"]), num(s["y"])});
		g.setColour(alu.darker(0.25f));
		g.fillRoundedRectangle(plate, 0.5f);
		g.setColour(juce::Colour(0xff1e1e1f));
		g.fillRect(plate.reduced(1.6f, 1.4f).withTrimmedTop(plate.getHeight() * 0.48f));
		g.setColour(juce::Colour(0xff2a2a2c));
		g.fillRect(plate.reduced(2.4f, 1.6f).withHeight(plate.getHeight() * 0.3f));
	}
	// REGULATED D.C. POWER OUT: two black sockets, 2 x 3 square holes each
	{
		const auto &s = r["sockets"];
		if (auto *xs = s["x"].getArray())
			for (const auto &x : *xs) {
				const auto c = juce::Point<float>(num(x), num(s["y"]));
				const auto body = juce::Rectangle<float>(num(s["w"]), num(s["h"])).withCentre(c);
				g.setColour(juce::Colour(0xff151516));
				g.fillRoundedRectangle(body, 0.6f);
				for (int row = 0; row < 2; ++row)
					for (int col = 0; col < 3; ++col) {
						const auto hc = c + juce::Point<float>(float(col - 1) * 8.2f, row == 0 ? -3.6f : 3.6f);
						g.setColour(juce::Colour(0xff040404));
						g.fillRect(juce::Rectangle<float>(4.0f, 3.4f).withCentre(hc));
					}
			}
	}
	// the AC cord, hanging down past the case, and its strain relief
	{
		const auto &s = r["cord"];
		const auto c = juce::Point<float>(num(s["x"]), num(s["y"]));
		juce::Path cord;
		cord.startNewSubPath(c + juce::Point<float>(0, 4));
		cord.cubicTo(c + juce::Point<float>(-1, 40), c + juce::Point<float>(-6, 90), c + juce::Point<float>(-4, 150));
		cord.cubicTo(c + juce::Point<float>(-2, 200), c + juce::Point<float>(2, 240), c + juce::Point<float>(3, 290));
		cableRun(g, cord, kMainsCord, false);
		const float d = num(s["d"], 18.6f);
		g.setColour(juce::Colour(0xff1a1a1b));
		g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(c));
		g.setColour(juce::Colour(0xff3a3a3c));
		for (int k = 0; k < 16; ++k) {
			const float a = float(k) * kPi / 8;
			g.drawLine({polar(c, d * 0.36f, a), polar(c, d * 0.49f, a)}, 0.5f);
		}
		g.setColour(juce::Colour(0xff0e0e0f));
		g.fillEllipse(juce::Rectangle<float>(d * 0.55f, d * 0.55f).withCentre(c));
	}
	// the fuse holders: knurled black caps, the AC one with its red insert
	{
		const float y = num(r["fuse_y"]);
		if (auto *fs = r["fuses"].getArray())
			for (const auto &f : *fs) {
				const auto c = juce::Point<float>(num(f["x"]), y);
				const float d = num(f["d"], 20.0f);
				g.setColour(juce::Colour(0xff222224));
				g.fillEllipse(juce::Rectangle<float>(d, d).withCentre(c));
				g.setColour(juce::Colour(0xff555558));
				for (int k = 0; k < 28; ++k) {
					const float a = float(k) * kPi / 14;
					g.drawLine({polar(c, d * 0.40f, a), polar(c, d * 0.49f, a)}, 0.35f);
				}
				g.setColour(juce::Colour(0xff1c1c1d));
				g.fillEllipse(juce::Rectangle<float>(d * 0.72f, d * 0.72f).withCentre(c));
				if (f["insert"].toString() == "red") {
					const float di = num(f["insert_d"], 10.0f);
					g.setColour(juce::Colour(0xffc4232c));
					g.fillEllipse(juce::Rectangle<float>(di, di).withCentre(c));
				}
			}
	}
	// the jacks, and S-TRIG's black Cinch-Jones socket with its two blade slots
	for (const auto &j : rearJacks()) {
		if (!j.strig) {
			jack(g, j.c, j.v);
			continue;
		}
		const auto body = juce::Rectangle<float>(j.d, j.d).withCentre(j.c);
		g.setColour(juce::Colour(0xff141415));
		g.fillRoundedRectangle(body, j.d * 0.3f);
		g.setColour(juce::Colour(0xff222224));
		g.fillRoundedRectangle(body.reduced(j.d * 0.11f), j.d * 0.24f);
		for (const float dx : {-2.7f, 2.7f}) {
			g.setColour(juce::Colour(0xff030303));
			g.fillRect(juce::Rectangle<float>(1.5f, 4.6f).withCentre(j.c + juce::Point<float>(dx, 0)));
			g.setColour(juce::Colour(0xffb8954a));
			g.fillRect(juce::Rectangle<float>(0.45f, 3.6f).withCentre(j.c + juce::Point<float>(dx, 0)));
		}
	}
	// the patent label: black, white capitals
	{
		const auto &pl = r["patent_label"];
		const auto b = box(pl["box"]);
		g.setColour(juce::Colour(0xff121212));
		g.fillRoundedRectangle(b, 1.0f);
		const auto ink = juce::Colour(0xffe6e6e6);
		const float pc = 1.25f, pitch = (b.getHeight() - 2.6f) / 5.0f;
		if (auto *ls = pl["lines"].getArray())
			for (int i = 0; i < ls->size(); ++i)
				rearText(g, (*ls)[i].toString(), b.getX() + 2.0f, b.getY() + 1.6f + pitch * float(i), pc, ink, false);
		rearText(g, pl["part_no"].toString(), b.getRight() - 9.0f, b.getY() + 1.6f + pitch * 4.0f + 0.3f, 0.9f, ink, false);
	}
	// the strip's legends
	const float top0 = item(r["legend_top"], 0), top1 = item(r["legend_top"], 1);
	if (auto *ls = r["legends"].getArray())
		for (const auto &l : *ls)
			if (auto *lines = l["lines"].getArray())
				for (int k = 0; k < lines->size() && k < 2; ++k)
					if ((*lines)[k].toString().isNotEmpty())
						rearText(g, (*lines)[k].toString(), num(l["x"]), k == 0 ? top0 : top1, cap, legend);
}

int HardwareView::appExt() const
{
	return paramValue(Id::phonesToExt) >= 0.5f ? 1 : m_proc.standaloneInputOn() ? 2 : 0;
}

void HardwareView::setPhones(bool in)
{
	if ((paramValue(Id::phonesToExt) >= 0.5f) == in)
		return;
	beginGesture(Id::phonesToExt);
	setParamValue(Id::phonesToExt, in ? 1.0f : 0.0f);
	endGesture(Id::phonesToExt);
}

void HardwareView::stepExt()
{
	switch (appExt()) {
	case 0: setPhones(true); break;
	case 1:
		setPhones(false);
		m_proc.setStandaloneInput(true); // can't be had: OFF, and the status line says why
		break;
	default: m_proc.setStandaloneInput(false); break;
	}
	m_inputWasOn = m_proc.standaloneInputOn();
}

void HardwareView::followInput()
{
	if (!m_proc.standalone())
		return;
	const bool on = m_proc.standaloneInputOn();
	if (on && !m_inputWasOn)
		setPhones(false);
	m_inputWasOn = on;
}

void HardwareView::drawCable(juce::Graphics &g)
{
	m_hostShown = hostIn();
	const bool phones = paramValue(Id::phonesToExt) >= 0.5f;
	if (m_rear) {
		juce::Point<float> c{-1, -1};
		for (const auto &j : rearJacks())
			if (j.cable)
				c = j.c;
		if (c.x < 0)
			return;
		auto at = [&](float x, float y) { return c + juce::Point<float>(x, y); };
		juce::Path p;
		p.startNewSubPath(at(0, 0));
		if (phones) {
			// up from INPUT EXT. SIGNAL, over the trim and off to the left: from behind, the front's
			// right-hand end, where the cable from PHONES comes round
			p.cubicTo(at(0, -29), at(-18, -49), at(-73, -67));
			p.cubicTo(at(-134, -86), at(-224, -94), at(-320, -102));
		} else if (m_hostShown) {
			// the DAW's cable, out to the left clear of the jack's legend, then hanging down past the
			// case as the mains cord does
			p.cubicTo(at(-8, 3), at(-30, 8), at(-33, 30));
			p.cubicTo(at(-36, 80), at(-29, 140), at(-31, 200));
			p.cubicTo(at(-32, 240), at(-29, 265), at(-30, 290));
		} else {
			return;
		}
		const auto colour = phones ? kPhonesCable : kDawCable;
		plugBoot(g, c, colour, false);
		cableRun(g, p, colour, false);
		return;
	}
	// the front: only the cable from PHONES (the DAW's is in at the back, where REAR shows it)
	if (!phones || m_phonesJack < 0)
		return;
	// down from PHONES, over the name board, off the right-hand end round to INPUT EXT. SIGNAL on
	// the back
	const auto c = elements()[size_t(m_phonesJack)].centre;
	auto at = [&](float x, float y) { return c + juce::Point<float>(x, y); };
	juce::Path p;
	p.startNewSubPath(at(0, 0));
	p.cubicTo(at(-0.5f, 31), at(3.5f, 59), at(21, 76));
	p.cubicTo(at(39, 92), at(60, 99), at(78, 105));
	plugBoot(g, c, kPhonesCable, true);
	cableRun(g, p, kPhonesCable, true);
}

juce::Point<float> HardwareView::rearJackCentre(const juce::String &id)
{
	for (const auto &j : rearJacks())
		if (j.id == id)
			return j.c;
	return {-1, -1};
}

bool HardwareView::clickable(const Hit &h) const
{
	if (h.kind == HitKind::None)
		return false;
	if (h.kind == HitKind::RearJack)
		return h.index >= 0 && h.index < int(rearJacks().size()) && rearJacks()[size_t(h.index)].cable;
	return true;
}

juce::String HardwareView::jackTip(const Hit &h, juce::Point<float> &at) const
{
	const bool in = paramValue(Id::phonesToExt) >= 0.5f, host = m_proc.sideChainIn();
	if (h.kind == HitKind::Jack && m_proc.standalone()) {
		const auto &e = elements()[size_t(h.index)];
		at = {e.centre.x, e.centre.y + num(e.v["nut_d"], 15.0f) / 2};
		return in ? "PHONES: a cable into INPUT EXT. SIGNAL on the rear, the owners' feedback patch. Click to pull it out (EXT IN goes OFF)"
		          : juce::String("PHONES: click to plug in a cable to INPUT EXT. SIGNAL on the rear, the owners' feedback patch") +
		                (m_proc.standaloneInputOn() ? ", in place of your audio input" : "");
	}
	if (h.kind == HitKind::Jack) {
		const auto &e = elements()[size_t(h.index)];
		at = {e.centre.x, e.centre.y + num(e.v["nut_d"], 15.0f) / 2};
		return in ? "PHONES: a cable into INPUT EXT. SIGNAL on the rear, the owners' feedback patch. Click to pull it out (EXT IN goes back to the DAW sidechain)"
		          : "PHONES: click to plug in a cable to INPUT EXT. SIGNAL on the rear, the owners' feedback patch, in place of the DAW sidechain";
	}
	const auto &j = rearJacks()[size_t(h.index)];
	at = {j.c.x, j.c.y + j.d / 2};
	if (j.cable && m_proc.standalone()) {
		const int ext = appExt();
		return ext == 1 ? "INPUT EXT. SIGNAL: the cable from PHONES, the owners' feedback patch. Click to plug in your audio input"
		       : ext == 2 ? "INPUT EXT. SIGNAL: your audio input, through EXTERNAL INPUT VOLUME and the MIXER's EXT. Hold a key to hear it. Click to "
		                    "pull it out"
		                  : "INPUT EXT. SIGNAL: nothing in it. Click for the cable from PHONES, the owners' feedback patch";
	}
	if (j.cable) {
		if (in)
			return "INPUT EXT. SIGNAL: the cable from PHONES, the owners' feedback patch. Click for the DAW sidechain";
		return host ? "INPUT EXT. SIGNAL: the DAW sidechain, through EXTERNAL INPUT VOLUME and the MIXER's EXT; hold a key to hear it. Click for "
		              "the cable from PHONES"
		            : "INPUT EXT. SIGNAL: route a track to the DAW sidechain to play it through the filter, or click for the cable from PHONES, "
		              "the owners' feedback patch";
	}
	if (j.id == "main_high")
		return "MAIN OUTPUT HIGH: the plugin's output";
	if (j.id == "main_low")
		return "MAIN OUTPUT LOW: not in the plugin (it plays HIGH)";
	if (j.id == "s_trig")
		return "INPUT EXT. S-TRIG: not in the plugin";
	return "EXT. CONTROL INPUTS: not in the plugin";
}

// ====================================================================== the moving parts

// The spun aluminium insert, d mm across, drawn pixel by pixel once per size and scale: fine
// concentric rings, the light from the upper left catching them in a bow tie, the rim's bevel.
const juce::Image &HardwareView::capImage(float d, juce::Colour cap)
{
	const int key = juce::roundToInt(d * 100);
	auto &img = m_caps[key];
	if (img.isValid())
		return img;
	const int n = juce::jmax(8, int(std::ceil(d * m_capPxPerMm)));
	img = juce::Image(juce::Image::ARGB, n, n, true);
	juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
	const float R = float(n) / 2;
	juce::Random rng(key);
	std::vector<float> ring(size_t(n) + 2);
	for (auto &x : ring)
		x = rng.nextFloat() * 2 - 1;
	const float light = std::atan2(-1.0f, -0.8f); // towards the upper left (y down)
	for (int y = 0; y < n; ++y)
		for (int x = 0; x < n; ++x) {
			const float dx = (float(x) + 0.5f - R) / R, dy = (float(y) + 0.5f - R) / R;
			const float r = std::sqrt(dx * dx + dy * dy);
			const float alpha = juce::jlimit(0.0f, 1.0f, (1 - r) * R + 0.5f);
			if (alpha <= 0)
				continue;
			const float t = std::atan2(dy, dx);
			const float bow = std::pow(0.5f + 0.5f * std::cos(2 * (t - light)), 2.0f);
			float lum = 0.68f + 0.42f * bow + 0.035f * ring[size_t(r * R)];
			if (r > 0.9f) // the rim's bevel: lit at the upper left, shaded at the lower right
				lum *= 1.0f - 0.25f * (dx + dy) * 0.7f;
			if (r < 0.06f)
				lum *= 0.7f; // the centre
			auto colour = juce::Colour::fromFloatRGBA(juce::jlimit(0.0f, 1.0f, cap.getFloatRed() * lum), juce::jlimit(0.0f, 1.0f, cap.getFloatGreen() * lum),
			                                          juce::jlimit(0.0f, 1.0f, cap.getFloatBlue() * lum), alpha);
			bd.setPixelColour(x, y, colour);
		}
	return img;
}

// A knob seen straight-on: its shadow on the panel, the glossy black fluted skirt, the spun
// aluminium insert, and the white index (a dot on the skirt, or a line along the pointer).
void HardwareView::drawKnob(juce::Graphics &g, const Element &e, float angleDeg, bool hover)
{
	const auto &v = e.v;
	const auto c = e.centre;
	const auto style = v["knob_style"].toString();
	const bool pointer = style == "pointer";
	const float rCap = num(v["knob_d"], 15.2f) / 2;
	const float rBase = num(v["base_d"], 22.6f) / 2 * (pointer ? 0.86f : 1.0f);
	const float a = juce::degreesToRadians(angleDeg);
	const auto body = colourOf(v["colour"], juce::Colour(0xff0e0e10));
	const auto shade = colourOf("knob_shade", juce::Colour(0xff050506));

	// the shadow it casts on the panel, lit from above and a little in front
	{
		juce::ColourGradient sh(juce::Colours::black.withAlpha(0.6f), c.x, c.y + rBase * 0.35f, juce::Colours::black.withAlpha(0.0f), c.x, c.y + rBase * 1.55f, true);
		g.setGradientFill(sh);
		g.fillEllipse(c.x - rBase * 1.2f, c.y - rBase * 0.8f, rBase * 2.4f, rBase * 2.6f);
	}
	// the pointer: a tapered fin from the body out to its tip
	juce::Path fin;
	if (pointer) {
		const auto pv = v["pointer"];
		const float len = num(pv["length"], 13.2f), root = num(pv["root_w"], 8.0f) / 2, tip = num(pv["tip_w"], 3.2f) / 2;
		fin.startNewSubPath(-root, 0);
		fin.lineTo(-tip, -len + tip);
		fin.quadraticTo(0, -len - tip * 0.25f, tip, -len + tip);
		fin.lineTo(root, 0);
		fin.closeSubPath();
		fin.applyTransform(juce::AffineTransform::rotation(a).translated(c));
		g.setColour(juce::Colours::black.withAlpha(0.45f));
		g.fillPath(fin, juce::AffineTransform::translation(0.3f, 1.2f));
	}
	// the skirt: glossy black, its flutes turning with it
	const int flutes = style == "large" ? 10 : 8;
	juce::Path skirt;
	for (int k = 0; k <= 180; ++k) {
		const float t = float(k) / 180.0f * 2 * kPi;
		const float notch = std::pow(0.5f + 0.5f * std::cos(float(flutes) * (t - a)), 4.0f);
		const auto q = polar(c, rBase - 0.6f * notch, t);
		if (k == 0)
			skirt.startNewSubPath(q);
		else
			skirt.lineTo(q);
	}
	skirt.closeSubPath();
	juce::ColourGradient sk(body.brighter(0.5f), c.x, c.y - rBase, shade, c.x, c.y + rBase, false);
	sk.addColour(0.45, body);
	g.setGradientFill(sk);
	g.fillPath(skirt);
	if (pointer) {
		juce::ColourGradient fg(body.brighter(0.55f), c.x, c.y - rBase, shade, c.x, c.y + rBase, false);
		g.setGradientFill(fg);
		g.fillPath(fin);
		g.setColour(juce::Colours::white.withAlpha(0.18f));
		g.strokePath(fin, juce::PathStrokeType(0.25f));
	}
	// the flutes: a groove at each notch, the ridges between them glossy, more so towards the light
	for (int k = 0; k < flutes; ++k) {
		const float t = a + float(k) * 2 * kPi / float(flutes);
		const float ridge = t + kPi / float(flutes);
		g.setColour(juce::Colours::black.withAlpha(0.55f));
		g.drawLine({polar(c, rCap + 0.5f, t), polar(c, rBase - 0.5f, t)}, 0.6f);
		const float lit = 0.5f + 0.5f * std::cos(ridge + 0.5f);
		g.setColour(juce::Colours::white.withAlpha(0.03f + 0.13f * lit * lit));
		g.drawLine({polar(c, rCap + 1.0f, ridge), polar(c, rBase - 0.7f, ridge)}, 0.45f);
	}
	{
		juce::Path gloss;
		gloss.addCentredArc(c.x, c.y, rBase - 0.9f, rBase - 0.9f, 0, -kPi * 0.42f, kPi * 0.42f, true);
		g.setColour(juce::Colours::white.withAlpha(0.22f));
		g.strokePath(gloss, juce::PathStrokeType(0.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	}
	// the spun aluminium insert (a sprite: fine rings, the light catching them in a bow tie)
	{
		g.setColour(juce::Colours::black.withAlpha(0.6f));
		g.fillEllipse(c.x - rCap - 0.35f, c.y - rCap - 0.2f, 2 * rCap + 0.7f, 2 * rCap + 0.7f);
		g.setOpacity(1.0f); // (an image is drawn at the current colour's opacity)
		g.drawImage(capImage(2 * rCap, colourOf(v["cap_colour"], juce::Colour(0xffd9dadb))), juce::Rectangle<float>(c.x - rCap, c.y - rCap, 2 * rCap, 2 * rCap));
	}
	// the index
	const auto index = v["index"];
	g.setColour(colourOf(index["colour"], juce::Colour(0xfff2efe4)));
	if (index["kind"].toString() == "line") {
		g.drawLine({polar(c, num(index["r0"], 6.4f), a), polar(c, num(index["r1"], 13.0f), a)}, num(index["w"], 0.7f));
	} else {
		const auto p = polar(c, num(index["r"], 9.4f), a);
		const float d = num(index["d"], 1.0f);
		g.fillEllipse(p.x - d / 2, p.y - d / 2, d, d);
	}
	if (hover) {
		g.setColour(juce::Colours::white.withAlpha(0.08f));
		g.fillPath(skirt);
		if (pointer)
			g.fillPath(fin);
	}
}

// A rocker seen straight-on: its paddle's two faces meet at `split`. The pressed end sits down in
// its frame, its face sloping away from the light (darker towards its end); the other end stands
// up, its face lit, a bright lip along its edge, and the paddle casts a shadow down the panel.
void HardwareView::drawRocker(juce::Graphics &g, const Element &e, bool onSidePressed, bool hover)
{
	const auto &v = e.v;
	const auto b = e.box;
	const bool vertical = v["orientation"].toString() == "v";
	const auto onSide = v["on_side"].toString();
	const float split = num(v["split"], 0.5f);
	auto colour = colourOf(v["colour"], juce::Colours::grey);
	if (hover)
		colour = colour.brighter(0.08f);
	const bool black = v["colour"].toString() == "rocker_black";
	const float cr = 0.7f;

	// its frame (the POWER rocker's chrome, the left-hand rockers' black), and its shadow
	if (v["frame_colour"].isString()) {
		const auto fc = colourOf(v["frame_colour"]);
		const auto fr = b.expanded(black ? 1.4f : 1.0f);
		juce::ColourGradient fg(fc.brighter(0.2f), fr.getX(), fr.getY(), fc.darker(0.4f), fr.getRight(), fr.getBottom(), false);
		g.setGradientFill(fg);
		g.fillRoundedRectangle(fr, 0.6f);
		g.setColour(juce::Colour(0xff050505));
		g.fillRect(b.expanded(0.25f));
	} else {
		juce::ColourGradient sh(juce::Colours::black.withAlpha(0.6f), b.getCentreX(), b.getCentreY() + 1.0f, juce::Colours::black.withAlpha(0.0f), b.getCentreX(),
		                        b.getBottom() + 3.2f, false);
		g.setGradientFill(sh);
		g.fillRoundedRectangle(b.translated(0.3f, 1.8f).expanded(0.7f), 1.4f);
	}
	// the paddle's sides below and to the right of its faces, in shade
	g.setColour(colour.darker(black ? 0.1f : 0.75f));
	g.fillRoundedRectangle(b, cr);
	const auto faces = b.withTrimmedBottom(0.6f).withTrimmedRight(0.35f);
	juce::Rectangle<float> first, second;
	if (vertical) {
		first = faces.withHeight(faces.getHeight() * split);
		second = faces.withTrimmedTop(faces.getHeight() * split);
	} else {
		first = faces.withWidth(faces.getWidth() * split);
		second = faces.withTrimmedLeft(faces.getWidth() * split);
	}
	const bool onSideIsSecond = onSide == "right" || onSide == "bottom";
	const bool secondPressed = onSideIsSecond == onSidePressed;
	auto face = [&](juce::Rectangle<float> r, bool pressed, bool isSecond) {
		// from the ridge (inner) to the paddle's end (outer)
		juce::Point<float> inner, outer;
		if (vertical) {
			inner = {r.getCentreX(), isSecond ? r.getY() : r.getBottom()};
			outer = {r.getCentreX(), isSecond ? r.getBottom() : r.getY()};
		} else {
			inner = {isSecond ? r.getX() : r.getRight(), r.getCentreY()};
			outer = {isSecond ? r.getRight() : r.getX(), r.getCentreY()};
		}
		const auto atInner = pressed ? colour.darker(black ? 0.0f : 0.08f) : colour.brighter(black ? 0.25f : 0.1f);
		const auto atOuter = pressed ? colour.darker(black ? 0.1f : 0.42f) : colour.brighter(black ? 0.45f : 0.28f);
		juce::ColourGradient fg(atInner, inner.x, inner.y, atOuter, outer.x, outer.y, false);
		g.setGradientFill(fg);
		g.fillRect(r);
		if (!pressed) {
			// the raised end's lip catching the light
			const float lip = 0.6f;
			g.setColour(juce::Colours::white.withAlpha(black ? 0.35f : 0.45f));
			if (vertical)
				g.fillRect(r.getX(), isSecond ? r.getBottom() - lip : r.getY(), r.getWidth(), lip);
			else
				g.fillRect(isSecond ? r.getRight() - lip : r.getX(), r.getY(), lip, r.getHeight());
		}
	};
	face(first, !secondPressed, false);
	face(second, secondPressed, true);
	// the ridge where the faces meet: lit on its raised side
	const bool raisedIsSecond = !secondPressed;
	if (vertical) {
		const float y = second.getY();
		g.setColour(juce::Colours::black.withAlpha(0.4f));
		g.fillRect(faces.getX(), raisedIsSecond ? y - 0.35f : y, faces.getWidth(), 0.35f);
		g.setColour(juce::Colours::white.withAlpha(0.25f));
		g.fillRect(faces.getX(), raisedIsSecond ? y : y - 0.3f, faces.getWidth(), 0.3f);
	} else {
		const float x = second.getX();
		g.setColour(juce::Colours::black.withAlpha(0.4f));
		g.fillRect(raisedIsSecond ? x - 0.35f : x, faces.getY(), 0.35f, faces.getHeight());
		g.setColour(juce::Colours::white.withAlpha(0.25f));
		g.fillRect(raisedIsSecond ? x : x - 0.3f, faces.getY(), 0.3f, faces.getHeight());
	}
	// the top edge catches the light
	g.setColour(juce::Colours::white.withAlpha(black ? 0.12f : 0.2f));
	g.fillRect(faces.getX() + cr, faces.getY(), faces.getWidth() - 2 * cr, 0.3f);
}

// A jewel lamp in its bezel; lit, it glows.
void HardwareView::drawLamp(juce::Graphics &g, const Element &e, bool lit)
{
	const auto &v = e.v;
	const auto c = e.centre;
	const float d = num(v["d"], 6.0f), bd = num(v["bezel_d"], d + 2);
	const auto bezel = colourOf(v["bezel_colour"], juce::Colour(0xff121212));
	g.setColour(juce::Colours::black.withAlpha(0.5f));
	g.fillEllipse(c.x - bd / 2, c.y - bd / 2 + 0.7f, bd, bd);
	juce::ColourGradient bg(bezel.brighter(0.4f), c.x, c.y - bd / 2, bezel.darker(0.5f), c.x, c.y + bd / 2, false);
	g.setGradientFill(bg);
	g.fillEllipse(c.x - bd / 2, c.y - bd / 2, bd, bd);
	g.setColour(juce::Colours::black.withAlpha(0.6f));
	g.fillEllipse(c.x - d / 2 - 0.3f, c.y - d / 2 - 0.3f, d + 0.6f, d + 0.6f);
	const auto unlit = colourOf(v["colour"], juce::Colour(0xff6b4a22)), on = colourOf(v["colour_lit"], juce::Colours::red);
	if (lit) {
		juce::ColourGradient glow(on.withAlpha(0.45f), c.x, c.y, on.withAlpha(0.0f), c.x + d * 1.6f, c.y, true);
		g.setGradientFill(glow);
		g.fillEllipse(c.x - d * 1.6f, c.y - d * 1.6f, d * 3.2f, d * 3.2f);
	}
	const auto lens = lit ? on : unlit;
	juce::ColourGradient jewel(lens.brighter(lit ? 0.5f : 0.3f), c.x - d * 0.2f, c.y - d * 0.25f, lens.darker(lit ? 0.2f : 0.6f), c.x + d / 2, c.y + d / 2, true);
	g.setGradientFill(jewel);
	g.fillEllipse(c.x - d / 2, c.y - d / 2, d, d);
	// the jewel's facets and its highlight
	g.setColour(juce::Colours::black.withAlpha(0.18f));
	for (int k = 0; k < 6; ++k)
		g.drawLine({c, polar(c, d / 2, float(k) * kPi / 3)}, 0.12f);
	if (v["led"].toString() == "overload" && !lit) {
		g.setColour(juce::Colour(0xff2a1c10));
		g.drawLine(c.x - d * 0.18f, c.y + d * 0.1f, c.x + d * 0.18f, c.y + d * 0.1f, 0.2f); // the filament
	}
	g.setColour(juce::Colours::white.withAlpha(lit ? 0.75f : 0.45f));
	g.fillEllipse(c.x - d * 0.28f, c.y - d * 0.32f, d * 0.24f, d * 0.18f);
}

// A wheel in its slot, seen from above: its ribbed rim, darker where it curves away at the ends;
// the ribs move as it turns.
void HardwareView::drawWheel(juce::Graphics &g, const Element &e, float value, bool hover)
{
	const auto &v = e.v;
	const auto face = rectOf(v["face"]["bbox"], e.off);
	const auto tr = v["travel"];
	const float travel = num(tr["bottom_y"], 190.7f) - num(tr["top_y"], 136.3f);
	auto base = colourOf(v["face"]["colour"], juce::Colour(0xff5a5c5e));
	if (hover)
		base = base.brighter(0.1f);
	juce::ColourGradient grad(base.darker(0.7f), face.getX(), face.getY(), base.darker(0.8f), face.getX(), face.getBottom(), false);
	grad.addColour(0.22, base.brighter(0.05f));
	grad.addColour(0.42, base.brighter(0.5f));
	grad.addColour(0.5, base.brighter(0.25f));
	grad.addColour(0.75, base.darker(0.05f));
	g.setGradientFill(grad);
	g.fillRoundedRectangle(face, 0.8f);
	// ribs across the rim, closer together towards the ends (they turn away from the eye)
	{
		juce::Graphics::ScopedSaveState s(g);
		juce::Path clip;
		clip.addRoundedRectangle(face, 0.8f);
		g.reduceClipRegion(clip);
		const float half = face.getHeight() / 2, cy = face.getCentreY();
		const float R = half * 1.08f; // the rim's radius as seen: the face is a little less than its half-turn
		const float pitch = 1.5f;     // mm along the rim
		const float shift = value * travel;
		for (int k = -60; k <= 60; ++k) {
			const float arc = float(k) * pitch - std::fmod(shift, pitch);
			const float ang = arc / R;
			if (std::abs(ang) >= kPi / 2)
				continue;
			const float y = cy + R * std::sin(ang);
			if (y < face.getY() || y > face.getBottom())
				continue;
			const float lum = std::cos(ang);
			g.setColour(juce::Colours::black.withAlpha(0.12f + 0.2f * (1 - lum)));
			g.fillRect(face.getX() + 0.3f, y - 0.18f, face.getWidth() - 0.6f, 0.36f);
		}
	}
	// its edges, and the light along its crown
	g.setColour(juce::Colours::black.withAlpha(0.45f));
	g.drawRoundedRectangle(face, 0.8f, 0.3f);
	juce::ColourGradient crown(juce::Colours::white.withAlpha(0.0f), face.getX(), 0, juce::Colours::white.withAlpha(0.0f), face.getRight(), 0, false);
	crown.addColour(0.35, juce::Colours::white.withAlpha(0.14f));
	g.setGradientFill(crown);
	g.fillRect(face);
}

// A key from above. White: ivory-white, the notches round the black keys; black: the flat top
// between its sloped sides and front bevel. Pressed, the key's front dips: it darkens towards the
// front.
void HardwareView::drawKey(juce::Graphics &g, const Element &e, bool down, bool hover)
{
	const auto &v = e.v;
	const auto b = e.box;
	if (bool(v["white"])) {
		auto colour = colourOf(v["colour"], juce::Colour(0xfff3f0e6));
		if (hover)
			colour = colour.darker(0.04f);
		juce::ColourGradient kg(colour, 0, b.getY(), down ? colour.darker(0.3f) : colour.darker(0.04f), 0, b.getBottom(), false);
		g.setGradientFill(kg);
		g.fillPath(e.outline);
		g.setColour(juce::Colours::black.withAlpha(down ? 0.4f : 0.22f));
		g.strokePath(e.outline, juce::PathStrokeType(down ? 0.35f : 0.25f));
		return;
	}
	const auto colour = colourOf(v["colour"], juce::Colour(0xff141618));
	auto top = colourOf(v["top_colour"], juce::Colour(0xff24272a));
	if (hover)
		top = top.brighter(0.15f);
	g.setColour(juce::Colours::black.withAlpha(0.35f));
	g.fillRect(b.translated(0.5f, 0.8f));
	g.setColour(colour);
	g.fillPath(e.outline);
	const float inset = num(v["top_inset"], 2.0f), bevel = num(v["front_bevel"], 3.0f);
	const auto flat = b.withTrimmedLeft(inset).withTrimmedRight(inset).withTrimmedBottom(down ? bevel * 0.6f : bevel);
	juce::ColourGradient tg(down ? top.darker(0.2f) : top.brighter(0.08f), 0, flat.getY(), down ? top.darker(0.5f) : top, 0, flat.getBottom(), false);
	g.setGradientFill(tg);
	g.fillRect(flat);
	// the sides catch a little light; the front bevel a sheen
	g.setColour(juce::Colours::white.withAlpha(0.07f));
	g.fillRect(b.getX() + 0.3f, b.getY(), 0.5f, flat.getBottom() - b.getY());
	g.setColour(juce::Colours::white.withAlpha(down ? 0.05f : 0.12f));
	g.fillRect(flat.getX(), flat.getBottom(), flat.getWidth(), 0.4f);
}

// ====================================================================== the bar, tooltips, help

void HardwareView::drawBar(juce::Graphics &g)
{
	namespace lp = lemus::panel;
	lp::drawBarBackground(g, m_bar);
	auto hover = [&](int item) { return m_hover.kind == HitKind::Bar && m_hover.index == item; };
	const bool cable = paramValue(Id::phonesToExt) >= 0.5f;
	// EXT IN, the shared side-chain pill: lit with the cable from PHONES in, or once the DAW's sound
	// comes in (its blue cable on the rear)
	if (m_proc.standalone()) {
		// the app: OFF, PHONES or ON, a click one on
		const int ext = appExt();
		m_bar.setTip(m_barExt, ext == 1 ? "EXT IN: the cable from PHONES, the owners' feedback patch (the MIXER's EXT and EXTERNAL INPUT VOLUME "
		                                  "set it). Click to plug in your audio input (Options, Audio/MIDI Settings: which one)"
		                       : ext == 2 ? "EXT IN: your audio input is in INPUT EXT. SIGNAL (the MIXER's EXT and EXTERNAL INPUT VOLUME set it). "
		                                    "Click to pull it out"
		                                  : "EXT IN: nothing in INPUT EXT. SIGNAL. Click for the cable from PHONES, the owners' feedback patch");
		lp::drawInputPill(g, m_bar[m_barExt], "EXT IN", ext == 1 ? "PHONES" : ext == 2 ? "ON" : "OFF", ext != 0, hover(m_barExt), kMono);
	} else {
		m_bar.setTip(m_barExt, cable ? "EXT IN: the cable from PHONES, the owners' feedback patch (the MIXER's EXT and EXTERNAL INPUT VOLUME set "
		                               "it). Click for the DAW's side-chain"
		                             : lp::inputTip("EXT IN") + " (the MIXER's EXT and EXTERNAL INPUT VOLUME set it), or click for the cable from "
		                                                        "PHONES, the owners' feedback patch");
		lp::drawInputPill(g, m_bar[m_barExt], "EXT IN", cable ? juce::String("PHONES") : lp::kDawSideChain, cable || m_proc.sideChainIn(),
		                  hover(m_barExt), kMono);
	}
	lp::drawPill(g, m_bar[m_barRear], "REAR", m_rear, hover(m_barRear), kMono);
	// keys a right-click holds take the status line over until they're let go
	lp::drawStatus(g, m_bar.status(), status(), kMono, m_held.anyLatched() ? lp::col::accent : lp::col::status);
	lp::drawPill(g, m_bar.help(), "?", m_showHelp, hover(lp::Bar::kHelp), kMono);
}

juce::String HardwareView::status() const
{
	const auto held = m_held.latchedNames([](int k) { return noteName(k + kLowKeyNote); });
	if (!held.isEmpty())
		return lemus::panel::heldStatus(held);
	if (paramValue(Id::power) < 0.5f)
		return "POWER OFF: the POWER rocker switches it on";
	if (m_proc.standaloneInputError().isNotEmpty())
		return "EXT IN: " + m_proc.standaloneInputError();
	if (m_rear && m_proc.standalone())
		return appExt() == 1 ? "THE REAR: INPUT EXT. SIGNAL has the cable from PHONES (click it for your audio input)"
		       : appExt() == 2 ? "THE REAR: INPUT EXT. SIGNAL has your audio input (click it to pull it out)"
		                       : "THE REAR: INPUT EXT. SIGNAL is empty (click it for the cable from PHONES)";
	if (m_rear)
		return paramValue(Id::phonesToExt) >= 0.5f ? "THE REAR: INPUT EXT. SIGNAL has the cable from PHONES (click it for the DAW sidechain)"
		       : m_proc.sideChainIn()             ? "THE REAR: INPUT EXT. SIGNAL has the DAW sidechain (click it for the cable from PHONES)"
		                                           : "THE REAR: route a track to the DAW sidechain into INPUT EXT. SIGNAL, or click it for the cable from PHONES";
	juce::String status;
	const int low = 60 + 12 * m_octave;
	status << "COMPUTER KEYS " << noteName(juce::jmax(low, kLowKeyNote)) << "-" << noteName(juce::jmin(low + 17, kLowKeyNote + kKeys - 1))
	       << "  (Z X: octave)";
	juce::StringArray down;
	for (int k = 0; k < kKeys; ++k)
		if (m_held.down(k) || m_snap.keys[size_t(k)])
			down.add(noteName(k + kLowKeyNote));
	if (!down.isEmpty())
		status << "   KEYS " << down.joinIntoString(" ");
	// the wheels carry no marks: where they stand, when not at rest
	for (int i : m_wheels) {
		const auto &e = elements()[size_t(i)];
		const float w = wheelValue(e);
		if (e.param == "pitch_bend" && std::abs(w - 0.5f) > 0.001f)
			status << "   PITCH " << (w > 0.5f ? "+" : "") << juce::String((w - 0.5f) * 2.0f, 2);
		else if (e.param == "mod_wheel" && w > 0.001f)
			status << "   MOD. " << juce::roundToInt(w * 100) << " %";
	}
	return status;
}

void HardwareView::drawTooltip(juce::Graphics &g)
{
	const Hit &h = m_drag.kind != HitKind::None ? m_drag : m_hover;
	if (h.kind == HitKind::Bar) {
		if (m_drag.kind == HitKind::None)
			lemus::panel::drawBarTip(g, m_bar, h.index, getLocalBounds().toFloat(), kMono);
		return;
	}
	if (h.index < 0 || h.kind == HitKind::Key)
		return;
	if (h.kind == HitKind::Jack || h.kind == HitKind::RearJack) {
		juce::Point<float> at;
		const auto text = jackTip(h, at);
		lemus::panel::drawTooltip(g, text, {at.x * kPxPerMm, at.y * kPxPerMm + 6}, juce::Rectangle<float>(0, 0, float(kWidth), float(kPanelHeight)), kMono);
		return;
	}
	const auto &e = elements()[size_t(h.index)];
	juce::String text;
	if (h.kind == HitKind::Wheel) {
		const float w = wheelValue(e);
		if (e.param == "pitch_bend")
			text = "PITCH  " + (std::abs(w - 0.5f) < 1e-4f ? juce::String("centre (detent)") : (w > 0.5f ? "+" : "") + juce::String((w - 0.5f) * 2.0f, 2));
		else
			text = "MOD.  " + juce::String(juce::roundToInt(w * 100)) + " %";
	} else {
		text = paramText(e.paramId);
		// the external input's controls: what they set, when nothing is plugged in
		if ((e.paramId == Id::volExt || e.paramId == Id::onExt) && paramValue(Id::phonesToExt) < 0.5f && !hostIn())
			text << (m_proc.standalone() ? "  (nothing in INPUT EXT. SIGNAL: set EXT IN to PHONES or ON)"
			                             : "  (nothing in INPUT EXT. SIGNAL: route a track to the DAW sidechain, or set EXT IN to PHONES)");
	}
	// under the control, clear of its skirt or paddle
	const float below = h.kind == HitKind::Knob || h.kind == HitKind::Switch ? e.centre.y + num(e.v["base_d"], 22.6f) / 2 : e.box.getBottom();
	lemus::panel::drawTooltip(g, text, {e.centre.x * kPxPerMm, below * kPxPerMm + 6}, juce::Rectangle<float>(0, 0, float(kWidth), float(kPanelHeight)),
	                          kMono);
}

void HardwareView::drawHelp(juce::Graphics &g)
{
	// EXT IN: in a DAW, its side-chain or the cable from PHONES; in the app, OFF, PHONES or ON
	const auto ext = m_proc.standalone()
	                     ? std::vector<juce::String>{"EXT IN: click for OFF, PHONES (the owners' feedback cable from PHONES) or ON (your audio input,",
	                                                 "which one: Options, Audio/MIDI Settings), in INPUT EXT. SIGNAL on the rear (REAR turns it round).",
	                                                 "The PHONES jack and INPUT EXT. SIGNAL take clicks too. Hold a key to open the VCA. The MIXER's EXT",
	                                                 "and EXTERNAL INPUT VOLUME set either. OVERLOAD lights as the signal gets too hot."}
	                     : std::vector<juce::String>{lemus::panel::inputTip("EXT IN") + " to play it through the filter (hold a key to",
	                                                 "open the VCA). Or click EXT IN, the PHONES jack or INPUT EXT. SIGNAL on the rear (REAR turns",
	                                                 "it round) for the owners' feedback cable from PHONES. The MIXER's EXT and EXTERNAL INPUT",
	                                                 "VOLUME set either; OVERLOAD lights as the signal gets too hot."};
	lemus::panel::drawHelp(g, juce::Rectangle<float>(0, 0, float(kWidth), float(kPanelHeight)), "MINIMOOG",
	                       lemus::panel::byPlace({
	                           "A W S E D F T G Y H U J K O L P ; '   keys C C# D D# E F F# G G# A A# B C C# D D# E F",
	                           "Z  X                                  octave down / up (C4 at the start; the keys run F2-C6)",
	                           "",
	                           "RANGE and WAVEFORM: drag round to a position, or click to step on (shift-click: back).",
	                           "Rockers: click to switch. POWER switches the Minimoog off and on.",
	                           "Keys: slide along them to play legato.",
	                           "PITCH and MOD.: drag up and down. They stay where they are left, as on the Model D (PITCH",
	                           "has a detent at its centre). Double-click a wheel to hand it back to MIDI.",
	                           "MIDI notes press the keys (MIDI 41 is the low F; notes past the 44 keys extend the",
	                           "string). Pitch bend turns PITCH and CC 1 turns MOD. while the panel's wheel is MIDI's.",
	                           ext[0],
	                           ext[1],
	                           ext[2],
	                           ext[3],
	                       }),
	                       kMono);
}

// ====================================================================== paint

void HardwareView::paint(juce::Graphics &g)
{
	const float phys = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
	m_lastPhys = phys;
	const bool stale = !m_static.isValid() || m_staticRear != m_rear ||
	                   (std::abs(phys - m_staticScale) > 0.01f && juce::Time::getMillisecondCounter() - m_resizedAt >= 200);
	if (stale) {
		m_staticScale = phys;
		m_staticRear = m_rear;
		m_static = juce::Image(juce::Image::RGB, juce::roundToInt(kWidth * phys), juce::roundToInt(kPanelHeight * phys), true);
		juce::Graphics sg(m_static);
		sg.addTransform(juce::AffineTransform::scale(phys * kPxPerMm));
		if (m_rear)
			renderRear(sg);
		else
			renderStatic(sg);
	}
	g.drawImage(m_static, juce::Rectangle<float>(0, 0, float(kWidth), float(kPanelHeight)));
	auto hot = [&](HitKind k, int i) { return (m_hover.kind == k && m_hover.index == i) || (m_drag.kind == k && m_drag.index == i); };
	// a jack that takes the cable, under the mouse: a ring round its nut
	auto ring = [&](juce::Point<float> c, float d) {
		g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
		g.drawEllipse(juce::Rectangle<float>(d + 3.2f, d + 3.2f).withCentre(c), 1.1f);
	};
	if (std::abs(phys * kPxPerMm - m_capPxPerMm) > 0.01f && (m_caps.empty() || juce::Time::getMillisecondCounter() - m_resizedAt >= 200)) {
		m_capPxPerMm = phys * kPxPerMm;
		m_caps.clear();
	}
	if (m_rear) {
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		const auto &jacks = rearJacks();
		for (int i = 0; i < int(jacks.size()); ++i)
			if (jacks[size_t(i)].cable && hot(HitKind::RearJack, i))
				ring(jacks[size_t(i)].c, jacks[size_t(i)].d);
		drawCable(g);
	} else { // the panel, in view mm
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		const auto &all = elements();
		const bool powered = paramValue(Id::power) >= 0.5f;
		// keys held (by the view or by MIDI) and the one under the mouse, black keys over white
		for (int pass = 0; pass < 2; ++pass)
			for (int k = 0; k < kKeys; ++k) {
				const int i = m_keyElement[size_t(k)];
				if (i < 0 || bool(all[size_t(i)].v["white"]) != (pass == 0))
					continue;
				const bool down = m_held.down(k) || (powered && m_snap.keys[size_t(k)]);
				const bool hover = hot(HitKind::Key, i);
				if (down || hover || pass == 1)
					drawKey(g, all[size_t(i)], down, hover);
			}
		for (int i : m_wheels)
			drawWheel(g, all[size_t(i)], wheelValue(all[size_t(i)]), hot(HitKind::Wheel, i));
		for (int i : m_lamps) {
			const auto &e = all[size_t(i)];
			drawLamp(g, e, e.v["led"].toString() == "power" ? powered : powered && m_snap.overload);
		}
		for (int i : m_rockers)
			drawRocker(g, all[size_t(i)], rockerOnSidePressed(all[size_t(i)]), hot(HitKind::Rocker, i));
		for (int i : m_knobs) {
			const auto &e = all[size_t(i)];
			const bool isSwitch = e.v["rotation"]["detents_deg"].isArray();
			drawKnob(g, e, knobAngle(e), hot(isSwitch ? HitKind::Switch : HitKind::Knob, i));
		}
		if (m_phonesJack >= 0 && hot(HitKind::Jack, m_phonesJack))
			ring(all[size_t(m_phonesJack)].centre, num(all[size_t(m_phonesJack)].v["nut_d"], 15.0f));
		drawCable(g);
	}
	drawBar(g);
	drawTooltip(g);
	if (m_showHelp)
		drawHelp(g);
}

// ====================================================================== mouse

HardwareView::Hit HardwareView::hitAt(juce::Point<float> px) const
{
	if (px.y >= float(kPanelHeight)) {
		const int b = m_bar.hit(px);
		return b != -1 ? Hit{HitKind::Bar, b} : Hit{};
	}
	const auto mm = px / kPxPerMm;
	if (m_rear) {
		const auto &jacks = rearJacks();
		for (int i = 0; i < int(jacks.size()); ++i)
			if (mm.getDistanceFrom(jacks[size_t(i)].c) < jacks[size_t(i)].d / 2 + 1.0f)
				return {HitKind::RearJack, i};
		return {};
	}
	const auto &all = elements();
	if (m_phonesJack >= 0 && mm.getDistanceFrom(all[size_t(m_phonesJack)].centre) < num(all[size_t(m_phonesJack)].v["nut_d"], 15.0f) / 2 + 1.0f)
		return {HitKind::Jack, m_phonesJack};
	for (int i : m_knobs) {
		const auto &e = all[size_t(i)];
		const bool isSwitch = e.v["rotation"]["detents_deg"].isArray();
		const float r = isSwitch ? num(e.v["pointer"]["length"], 13.2f) : num(e.v["base_d"], 22.6f) / 2;
		if (mm.getDistanceFrom(e.centre) < r + 0.8f)
			return {isSwitch ? HitKind::Switch : HitKind::Knob, i};
	}
	for (int i : m_rockers)
		if (all[size_t(i)].box.expanded(1.0f).contains(mm))
			return {HitKind::Rocker, i};
	for (int i : m_wheels)
		if (all[size_t(i)].box.expanded(1.5f).contains(mm))
			return {HitKind::Wheel, i};
	// black keys sit over the white ones: try them first
	for (int pass = 0; pass < 2; ++pass)
		for (int k = 0; k < kKeys; ++k) {
			const int i = m_keyElement[size_t(k)];
			if (i >= 0 && bool(all[size_t(i)].v["white"]) == (pass == 1) && all[size_t(i)].outline.contains(mm))
				return {HitKind::Key, i};
		}
	return {};
}

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	const auto h = hitAt(e.position);
	if (h.kind != m_hover.kind || h.index != m_hover.index) {
		m_hover = h;
		setMouseCursor(clickable(h) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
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
	const auto at = hitAt(e.position);
	if (m_showHelp && !(at.kind == HitKind::Bar && at.index == lemus::panel::Bar::kHelp)) {
		m_showHelp = false; // any click closes the key list
		repaint();
		return;
	}
	m_drag = at;
	m_dragStart = e.position;
	m_dragMoved = false;
	if (m_drag.kind == HitKind::None || (m_drag.index < 0 && m_drag.kind != HitKind::Bar)) {
		m_drag = {};
		return;
	}
	const auto *el = m_drag.kind != HitKind::Bar && m_drag.kind != HitKind::RearJack && m_drag.index >= 0 ? &elements()[size_t(m_drag.index)] : nullptr;
	switch (m_drag.kind) {
	case HitKind::Jack:
	case HitKind::RearJack:
		// the cable in or out
		if (clickable(m_drag) && m_proc.standalone()) {
			// the app: PHONES toggles the cable from PHONES (pulling your audio input out for it);
			// INPUT EXT. SIGNAL steps on as EXT IN does
			if (m_drag.kind == HitKind::RearJack) {
				stepExt();
			} else if (paramValue(Id::phonesToExt) >= 0.5f) {
				setPhones(false);
			} else {
				if (m_proc.standaloneInputOn())
					m_proc.setStandaloneInput(false);
				setPhones(true);
				m_inputWasOn = m_proc.standaloneInputOn();
			}
		} else if (clickable(m_drag)) {
			beginGesture(Id::phonesToExt);
			setParamValue(Id::phonesToExt, paramValue(Id::phonesToExt) >= 0.5f ? 0.0f : 1.0f);
			endGesture(Id::phonesToExt);
		}
		break;
	case HitKind::Knob:
		m_dragStartValue = paramValue(el->paramId);
		beginGesture(el->paramId);
		break;
	case HitKind::Switch:
		m_dragStartValue = float(detentOf(*el));
		beginGesture(el->paramId);
		break;
	case HitKind::Rocker:
		beginGesture(el->paramId);
		setParamValue(el->paramId, paramValue(el->paramId) >= 0.5f ? 0.0f : 1.0f);
		endGesture(el->paramId);
		break;
	case HitKind::Wheel:
		m_dragStartValue = wheelValue(*el);
		break;
	case HitKind::Key: {
		// A right-click (ctrl-click on a Mac) holds a key down until it is clicked again: a drone,
		// or a held note to set the panel against.
		const int k = el->key;
		if (k >= 0 && k < kKeys && m_held.mouseDown(k, e.mods))
			m_mouseKey = k;
		else
			m_drag = {};
		break;
	}
	case HitKind::Bar: {
		const int b = m_drag.index;
		if (b == lemus::panel::Bar::kHelp)
			m_showHelp = !m_showHelp;
		else if (b == m_barRear) {
			m_rear = !m_rear;
			m_hover = {};
		} else if (b == m_barExt && m_proc.standalone()) {
			stepExt();
		} else if (b == m_barExt) {
			beginGesture(Id::phonesToExt);
			setParamValue(Id::phonesToExt, paramValue(Id::phonesToExt) >= 0.5f ? 0.0f : 1.0f);
			endGesture(Id::phonesToExt);
		}
		break;
	}
	case HitKind::None:
	default:
		break;
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_drag.kind == HitKind::None || m_drag.kind == HitKind::Bar || m_drag.kind == HitKind::Jack || m_drag.kind == HitKind::RearJack ||
	    m_drag.index < 0)
		return;
	m_dragMoved = m_dragMoved || e.getDistanceFromDragStart() > 3;
	const auto &el = elements()[size_t(m_drag.index)];
	switch (m_drag.kind) {
	case HitKind::Knob: {
		const float sens = e.mods.isShiftDown() ? 0.0008f : 0.004f;
		const float dy = (m_dragStart.y - e.position.y) + (e.position.x - m_dragStart.x) * 0.3f;
		setParamValue(el.paramId, m_dragStartValue + dy * sens);
		break;
	}
	case HitKind::Switch: {
		// turned round: the detent nearest the mouse's angle about the shaft
		if (!m_dragMoved)
			break;
		const auto mm = e.position / kPxPerMm;
		const float deg = juce::radiansToDegrees(std::atan2(mm.x - el.centre.x, -(mm.y - el.centre.y)));
		int best = 0;
		float bestD = 1e9f;
		if (auto *d = el.v["rotation"]["detents_deg"].getArray())
			for (int k = 0; k < d->size(); ++k)
				if (const float dist = std::abs(num((*d)[k]) - deg); dist < bestD) {
					bestD = dist;
					best = k;
				}
		setDetent(el, best);
		break;
	}
	case HitKind::Wheel: {
		// rolled: the rim moves with the mouse (shift: a quarter as far)
		const auto tr = el.v["travel"];
		const float travel = (num(tr["bottom_y"], 190.7f) - num(tr["top_y"], 136.3f)) * kPxPerMm;
		const float fine = e.mods.isShiftDown() ? 0.25f : 1.0f;
		setWheel(el, m_dragStartValue + (m_dragStart.y - e.position.y) / travel * fine);
		break;
	}
	case HitKind::Key: {
		// sliding along the keys plays them in turn (not over a held one)
		const auto h = hitAt(e.position);
		if (h.kind == HitKind::Key && m_mouseKey >= 0) {
			const int k = elements()[size_t(h.index)].key;
			if (k != m_mouseKey && k >= 0 && !m_held.latched(k)) {
				const int was = m_mouseKey;
				if (m_held.mouseDown(k, {})) { // the new key first: legato, as a player's fingers
					m_mouseKey = k;
					m_held.mouseUp(was);
					m_drag = h;
				}
			}
		}
		break;
	}
	case HitKind::Rocker:
	case HitKind::Bar:
	case HitKind::Jack:
	case HitKind::RearJack:
	case HitKind::None:
	default:
		break;
	}
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &e)
{
	const auto *el = m_drag.kind != HitKind::Bar && m_drag.kind != HitKind::RearJack && m_drag.index >= 0 ? &elements()[size_t(m_drag.index)] : nullptr;
	switch (m_drag.kind) {
	case HitKind::Knob:
		endGesture(el->paramId);
		break;
	case HitKind::Switch:
		// a click without a drag steps it on (shift or right-click: back)
		if (!m_dragMoved) {
			const int n = int(el->v["rotation"]["detents_deg"].size());
			const int pos = juce::roundToInt(m_dragStartValue);
			setDetent(*el, (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? n - 1 : 1)) % juce::jmax(1, n));
		}
		endGesture(el->paramId);
		break;
	case HitKind::Key:
		if (m_mouseKey >= 0)
			m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
		break;
	case HitKind::Rocker:
	case HitKind::Wheel:
	case HitKind::Bar:
	case HitKind::Jack:
	case HitKind::RearJack:
	case HitKind::None:
	default:
		break;
	}
	m_drag = {};
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	const auto h = hitAt(e.position);
	if (h.index < 0 || h.kind == HitKind::Bar || h.kind == HitKind::RearJack)
		return;
	const auto &el = elements()[size_t(h.index)];
	if (h.kind == HitKind::Knob) {
		if (auto *p = m_proc.params().getParameter(el.paramId))
			p->setValueNotifyingHost(p->getDefaultValue());
	} else if (h.kind == HitKind::Wheel) {
		// the wheel back to MIDI (the detent, or 0, until MIDI moves it)
		if (el.param == "pitch_bend") {
			m_proc.setPitchWheel(-1);
			m_pitchPending = false;
		} else {
			m_proc.setModWheel(-1);
			m_modPending = false;
		}
		repaint();
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	const auto h = hitAt(e.position);
	if (h.index < 0 || h.kind == HitKind::Bar || h.kind == HitKind::RearJack)
		return;
	const auto &el = elements()[size_t(h.index)];
	if (h.kind == HitKind::Knob) {
		setParamValue(el.paramId, paramValue(el.paramId) + w.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.08f));
	} else if (h.kind == HitKind::Switch) {
		if (w.deltaY != 0)
			setDetent(el, detentOf(el) + (w.deltaY > 0 ? 1 : -1));
	} else if (h.kind == HitKind::Wheel) {
		setWheel(el, wheelValue(el) + w.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.08f));
	}
}

// ====================================================================== keyboard

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	switch (lemus::panel::commonKey(k)) {
	case lemus::panel::Common::Help:
		m_showHelp = !m_showHelp;
		repaint();
		return true;
	case lemus::panel::Common::Escape:
		m_showHelp = false;
		m_held.releaseAll(true);
		m_mouseKey = -1;
		repaint();
		return true;
	case lemus::panel::Common::None: break;
	}
	// Space is left to the host (the DAW's transport); the standalone has nothing on it either.
	if (k.getKeyCode() == juce::KeyPress::spaceKey)
		return false;
	const auto lc = lemus::panel::usKey(k); // by place: QWERTZ and AZERTY play the key list's shape
	if (lc == 0)
		return false;
	if (lc == 'z' || lc == 'x') {
		m_octave = juce::jlimit(-2, 1, m_octave + (lc == 'x' ? 1 : -1));
		repaint();
		return true;
	}
	int semi = -1;
	for (int i = 0; kKeyRow[i] != 0; ++i)
		if (juce::juce_wchar(kKeyRow[i]) == lc)
			semi = i;
	if (semi < 0)
		return false;
	const int key = 60 + 12 * m_octave + semi - kLowKeyNote;
	if (key >= 0 && key < kKeys)
		m_held.keyDown(k.getKeyCode(), key);
	return true;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

// Keys held on the computer keyboard won't see their key-up now; held (right-clicked) keys stay.
void HardwareView::focusLost(FocusChangeType) { m_held.focusLost(); }

} // namespace minimoog
