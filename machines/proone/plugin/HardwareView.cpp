#include "HardwareView.h"

#include "Fonts.h"
#include "ProOneFonts.h"
#include "ProOnePanel.h"

#include <cmath>

namespace proone {

namespace {

constexpr float kPx = HardwareView::kPxPerMm;
constexpr int kSixteenths = 3; // 1/16 among Sync Clock's choices
constexpr float kPi = 3.14159265f;

const lemus::panel::Mono &barMono()
{
	static const lemus::panel::Mono m = [](float size, int weight) { return fonts::mono(size, weight); };
	return m;
}

// docs/panel.json, built in.
const juce::var &panel()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(ProOnePanel::panel_json, ProOnePanel::panel_jsonSize));
	return v;
}

float num(const juce::var &v, float fallback = 0) { return v.isVoid() || v.isUndefined() ? fallback : float(double(v)); }
// [x0, y0, x1, y1]; an empty box where an element has none
juce::Rectangle<float> bboxOf(const juce::var &b)
{
	if (!b.isArray() || b.size() < 4)
		return {};
	return {num(b[0]), num(b[1]), num(b[2]) - num(b[0]), num(b[3]) - num(b[1])};
}
juce::Rectangle<float> view(juce::Rectangle<float> mm) { return mm * kPx; }
juce::Colour colour(const juce::String &name)
{
	const auto s = panel()["colours"][juce::Identifier(name)]["hex"].toString();
	return s.isEmpty() ? juce::Colours::magenta : juce::Colour::fromString("ff" + s.fromFirstOccurrenceOf("#", false, false));
}

// The panel's square-round grotesque (Eurostile) stood in for by Michroma, the repo's OFL face of
// that family: fitted into each legend's measured ink box, with a stroke for the heavy weight.
juce::Typeface::Ptr legendFace()
{
	static const auto t = juce::Typeface::createSystemTypefaceFor(ProOneFonts::MichromaRegular_ttf, size_t(ProOneFonts::MichromaRegular_ttfSize));
	return t;
}

void drawLegend(juce::Graphics &g, const juce::String &text, juce::Rectangle<float> inkMm, juce::Colour c, float weightMm)
{
	if (text.isEmpty() || inkMm.isEmpty())
		return;
	const juce::Font font(juce::FontOptions(legendFace()).withHeight(100.0f));
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text, 0, 0);
	juce::Path p;
	ga.createPath(p);
	const auto b = p.getBounds();
	if (b.isEmpty())
		return;
	// cap height to the ink box's height (descenders such as Q's tail may hang below), width to its width
	const float capTop = -font.getAscent() * 0.72f;
	const float sy = inkMm.getHeight() * kPx / -capTop, sx = inkMm.getWidth() * kPx / b.getWidth();
	const auto t = juce::AffineTransform::translation(-b.getX(), -capTop).scaled(sx, sy).translated(inkMm.getX() * kPx, inkMm.getY() * kPx);
	p.applyTransform(t);
	g.setColour(c);
	g.fillPath(p);
	if (weightMm > 0)
		g.strokePath(p, juce::PathStrokeType(weightMm * kPx, juce::PathStrokeType::mitered));
}

void drawPolyline(juce::Graphics &g, const juce::var &points, float strokeMm, juce::Colour c, const juce::var &gaps = {}, float dy = 0)
{
	if (!points.isArray() || points.size() < 2)
		return;
	g.setColour(c);
	juce::Path p;
	for (int i = 0; i < points.size(); ++i) {
		const juce::Point<float> q(num(points[i][0]) * kPx, (num(points[i][1]) + dy) * kPx);
		if (i == 0)
			p.startNewSubPath(q);
		else
			p.lineTo(q);
	}
	if (gaps.isArray() && gaps.size() > 0) {
		// a straight rule broken where words sit on it: clip the gaps out
		juce::Graphics::ScopedSaveState s(g);
		for (const auto &gap : *gaps.getArray())
			g.excludeClipRegion(juce::Rectangle<float>(num(gap[0]) * kPx, -10.0f, (num(gap[1]) - num(gap[0])) * kPx, 1e4f).toNearestInt());
		g.strokePath(p, juce::PathStrokeType(strokeMm * kPx, juce::PathStrokeType::mitered));
		return;
	}
	g.strokePath(p, juce::PathStrokeType(strokeMm * kPx, juce::PathStrokeType::mitered));
}

// Mahogany: the edges in shade, the grain running along `r`'s length (vertical when taller).
void drawWood(juce::Graphics &g, juce::Rectangle<float> r, int seed, bool shaded = true)
{
	g.setColour(colour("wood"));
	g.fillRect(r);
	const bool tall = r.getHeight() > r.getWidth();
	const float across = tall ? r.getWidth() : r.getHeight();
	const auto shade = colour("wood_shade");
	if (tall && shaded) {
		g.setGradientFill(juce::ColourGradient(shade.withAlpha(0.7f), r.getX(), 0, juce::Colours::transparentBlack, r.getX() + across * 0.35f, 0, false));
		g.fillRect(r);
		g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack, r.getRight() - across * 0.35f, 0, shade.withAlpha(0.8f), r.getRight(), 0, false));
		g.fillRect(r);
	}
	juce::Random rng(seed);
	for (int i = 0; i < 16; ++i) {
		const float at = 1 + rng.nextFloat() * (across - 2), wobble = 0.6f + rng.nextFloat();
		const float len = tall ? r.getHeight() : r.getWidth();
		juce::Path grain;
		for (float t = 0; t <= len; t += 12) {
			const float off = at + wobble * std::sin(t * 0.013f + float(i));
			const juce::Point<float> q = tall ? juce::Point<float>(r.getX() + off, r.getY() + t) : juce::Point<float>(r.getX() + t, r.getY() + off);
			if (t == 0)
				grain.startNewSubPath(q);
			else
				grain.lineTo(q);
		}
		g.setColour((rng.nextBool() ? shade : colour("wood").brighter(0.25f)).withAlpha(0.18f + 0.25f * rng.nextFloat()));
		g.strokePath(grain, juce::PathStrokeType(0.35f + 0.6f * rng.nextFloat()));
	}
}

// The panel.json control ids and the parameters they turn.
const std::map<juce::String, const char *> &paramOf()
{
	static const std::map<juce::String, const char *> m = {
		{"kn_mod_filenv", "mod_fenv"},    {"kn_mod_oscb", "mod_oscb"},         {"kn_mod_lfo", "mod_lfo"},
		{"kn_osca_freq", "osca_freq"},    {"kn_osca_pw", "osca_pw"},           {"kn_mix_osca", "mix_a"},
		{"kn_mix_oscb", "mix_b"},         {"kn_mix_noise", "mix_noise"},       {"kn_f_cutoff", "cutoff"},
		{"kn_f_res", "resonance"},        {"kn_f_envamt", "filt_env"},         {"kn_f_kbamt", "filt_kbd"},
		{"kn_f_attack", "filt_a"},        {"kn_f_decay", "filt_d"},            {"kn_f_sustain", "filt_s"},
		{"kn_f_release", "filt_r"},       {"kn_oscb_freq", "oscb_freq"},       {"kn_oscb_pw", "oscb_pw"},
		{"kn_glide_rate", "glide"},       {"kn_lfo_freq", "lfo_freq"},         {"kn_a_attack", "amp_a"},
		{"kn_a_decay", "amp_d"},          {"kn_a_sustain", "amp_s"},           {"kn_a_release", "amp_r"},
		{"kn_master_tune", "tune"},       {"kn_volume", "volume"},             {"rs_osca_octave", "osca_octave"},
		{"rs_oscb_octave", "oscb_octave"}, {"sw_route_filenv", "route_fenv"},  {"sw_route_oscb", "route_oscb"},
		{"sw_route_lfo", "route_lfo"},    {"sw_dest_osca_freq", "dest_osca_freq"}, {"sw_dest_osca_pw", "dest_osca_pw"},
		{"sw_dest_oscb_freq", "dest_oscb_freq"}, {"sw_dest_oscb_pw", "dest_oscb_pw"}, {"sw_dest_filter", "dest_filter"},
		{"sw_osca_saw", "osca_saw"},      {"sw_osca_pulse", "osca_pulse"},     {"sw_osca_sync", "osca_sync"},
		{"sw_oscb_saw", "oscb_saw"},      {"sw_oscb_tri", "oscb_tri"},         {"sw_oscb_pulse", "oscb_pulse"},
		{"sw_oscb_lofreq", "oscb_lofreq"}, {"sw_oscb_kybd", "oscb_kybd"},      {"sw_glide_auto", "glide_auto"},
		{"sw_lfo_saw", "lfo_saw"},        {"sw_lfo_tri", "lfo_tri"},           {"sw_lfo_pulse", "lfo_square"},
		{"sw_seq_bank", "seq"},           {"sw_seq_record", "record"},         {"sw_arp", "arp"},
		{"sw_mode_retrig", "retrig"},     {"sw_mode_repeat", "repeat"},        {"sw_mode_drone", "drone"},
	};
	return m;
}

// The computer keyboard: two rows from C, as in most hosts (C4, the unit's C2, at octave 0).
const char kKeyRow[] = "awsedftgyhujkolp;'";
const char *const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
juce::String keyName(int key) { return juce::String(kNoteNames[key % 12]) + juce::String(key / 12); }

} // namespace

juce::Rectangle<float> HardwareView::Control::hit() const
{
	if (kind == Kind::Switch)
		return slot.expanded(1.5f, 2.0f);
	return juce::Rectangle<float>(d + 3, d + 3).withCentre(c);
}

HardwareView::HardwareView(ProOneProcessor &p) : m_proc(p)
{
	const auto &v = panel();
	for (const auto &e : *v["elements"].getArray()) {
		const auto type = e["type"].toString();
		if (type == "knob" || type == "rotary" || type == "switch") {
			Control c;
			c.id = e["id"].toString();
			c.label = e["label"].toString();
			c.kind = type == "knob" ? Kind::Knob : type == "rotary" ? Kind::Rotary : Kind::Switch;
			c.c = {num(e["x"]), num(e["y"])};
			c.d = num(e["d"], 16.5f);
			c.minDeg = num(e["min_deg"], -150);
			c.maxDeg = num(e["max_deg"], 150);
			c.scale = e["scale"];
			if (c.kind == Kind::Rotary)
				for (const auto &d : *e["detents_deg"].getArray())
					c.detents.push_back(num(d));
			if (c.kind == Kind::Switch) {
				c.slot = bboxOf(e["slot"]);
				for (const auto &o : *e["cap_y_offsets"].getArray())
					c.capOffsets.push_back(num(o));
				c.cap = {0, 0, num(e["cap"]["w"], 5.6f), num(e["cap"]["h"], 6.8f)};
				c.positions = int(c.capOffsets.size());
				if (e["legends_top_to_bottom"].isArray())
					for (const auto &l : *e["legends_top_to_bottom"].getArray())
						c.legends.add(l.toString());
			}
			if (c.kind == Kind::Rotary)
				c.positions = int(c.detents.size());
			const auto it = paramOf().find(c.id);
			if (it != paramOf().end()) {
				c.param = p.params().getParameter(it->second);
				c.boolean = dynamic_cast<juce::AudioParameterBool *>(c.param) != nullptr;
			}
			m_controls.push_back(std::move(c));
		} else if (type == "key") {
			m_keys.push_back({int(e["key"]), bool(e["white"]), bboxOf(e["bbox"])});
		}
	}
	std::stable_sort(m_keys.begin(), m_keys.end(), [](const Key &a, const Key &b) { return a.white && !b.white; });
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_held.reset(Board::kKeys, [this](int i, bool down) { m_proc.setKey(i, down); });
	m_barIn = m_bar.add(lemus::panel::inputPillWidth("AUDIO IN"), inputTip());
	if (ProOneProcessor::standaloneApp()) // it has no transport to follow
		m_barSync = m_bar.add(lemus::panel::Bar::kSyncList, "OFF: the LFO clocks the sequencer, arpeggiator and REPEAT. PATTERN: MIDI notes 24 (C1) and 25 play SEQ 1 and SEQ 2");
	else
		m_barSync = m_bar.add(178, "OFF: the LFO clocks the sequencer, arpeggiator and REPEAT. HOST: the DAW's tempo does (GATE/CLK IN), "
		                           "a step per 1/32, 1/16, 1/8, 1/4 or triplet. PATTERN: MIDI notes 24 (C1) and 25 play SEQ 1 and SEQ 2");
	m_barRear = m_bar.add(lemus::panel::Bar::kRear,
	                      m_proc.standalone() ? "The rear panel: POWER, and AUDIO IN (click it for your audio input): a plug there replaces the noise, and its gate clocks the sequencer and arpeggiator"
	                                          : "The rear panel: POWER, and AUDIO IN, where the DAW's side-chain plugs in once it plays: it replaces the noise, and its gate clocks the sequencer and arpeggiator");
	// the cover's wrinkle paint: a fine pebble of lit and shaded specks, one tile drawn repeatedly
	m_wrinkle = juce::Image(juce::Image::ARGB, 96, 96, true);
	{
		juce::Graphics t(m_wrinkle);
		juce::Random rng(1981);
		for (int i = 0; i < 96 * 96 / 3; ++i) {
			const float x = rng.nextFloat() * 96, y = rng.nextFloat() * 96;
			const bool lit = rng.nextBool();
			t.setColour(lit ? juce::Colours::white.withAlpha(0.035f + 0.04f * rng.nextFloat()) : juce::Colours::black.withAlpha(0.18f + 0.2f * rng.nextFloat()));
			t.fillEllipse(x, y, 0.7f + rng.nextFloat() * 0.9f, 0.7f + rng.nextFloat() * 0.6f);
		}
	}
	setWantsKeyboardFocus(true);
	setOpaque(true);
	m_pitch = m_proc.wheels().pitch; // where the session left them
	m_mod = m_proc.wheels().mod;
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_proc.setWheels(0, m_mod); // the PITCH wheel springs back
}

void HardwareView::hoverForTests(const juce::String &id)
{
	m_hoverControl = -1;
	for (int i = 0; i < int(m_controls.size()); ++i)
		if (m_controls[size_t(i)].id == id || (m_controls[size_t(i)].param != nullptr && m_controls[size_t(i)].param->getParameterID() == id))
			m_hoverControl = i;
	repaint();
}

void HardwareView::showHelpForTests(bool on)
{
	m_help = on;
	repaint();
}

int HardwareView::unmappedControls() const
{
	int n = 0;
	for (const auto &c : m_controls)
		n += c.param == nullptr;
	return n;
}

void HardwareView::timerCallback()
{
	m_display = m_proc.display();
	const auto w = m_proc.wheels(); // MIDI moves the wheels too
	if (m_dragWheel < 0) {
		m_pitch = w.pitch;
		m_mod = w.mod;
	}
	// Repaint only when something the panel shows has moved: at rest it paints nothing.
	Shown now;
	now.keys = m_display.keys;
	now.gate = m_display.gate;
	now.pitch = m_pitch;
	now.mod = m_mod;
	now.powered = m_proc.powered();
	now.audioIn = m_proc.audioInPlugged();
	now.asleep = m_proc.asleep();
	now.latched = m_held.anyLatched();
	now.status = status();
	now.sync = syncText();
	now.values.reserve(m_controls.size());
	for (const auto &c : m_controls)
		now.values.push_back(c.param != nullptr ? c.param->getValue() : 0.0f);
	if (now != m_shown) {
		m_shown = std::move(now);
		repaint();
	}
}

// ------------------------------------------------------------------------------------- painting

void HardwareView::paint(juce::Graphics &g)
{
	g.fillAll(colour("case_black"));
	if (m_rear)
		paintRear(g);
	else
		paintTop(g);
	drawControlTip(g);
	drawBar(g);
	if (m_help)
		lemus::panel::drawHelp(
			g, getLocalBounds().toFloat().withTrimmedBottom(kBarHeight), "PRO-ONE",
			lemus::panel::byPlace({"A W S E D F T G Y H U J K O L P ; '   the keyboard, from C (C4 = the Pro-One's C2 at octave 0)",
			 "Z  X                                   octave down / up (the 37 keys run C2-C5 in MIDI terms)",
			 "Knobs: drag up and down (shift for fine), double-click for the default, or the mouse wheel",
			 "Switches: click above or below the lever to move it (a two-position one flips), or drag it",
			 "OCTAVE: click to step it round (shift or right-click back), or drag the pointer; the wheel moves any control",
			 "Wheels: drag. PITCH springs back to the centre when let go; MOD stays",
			 "SYNC: PATTERN: MIDI notes 24 (C1) and 25 play SEQ 1 and SEQ 2 from the first step for as long as they're held",
			 m_proc.standalone() ? "REAR: click POWER to switch the unit off and on, AUDIO IN to plug your audio input in or out"
			                     : "REAR: click POWER to switch the unit off and on. The DAW's side-chain plugs into AUDIO IN once it plays",
			 m_proc.standalone() ? "AUDIO IN: click for your audio input in the jack, or out (which one: Options, Audio/MIDI Settings)"
			                     : lemus::panel::inputTip("AUDIO IN")}),
			barMono());
}

void HardwareView::drawMark(juce::Graphics &g, const juce::String &place, juce::Rectangle<float> boxMm)
{
	const auto it = m_logos.find(place);
	if (it == m_logos.end() || it->second.picture == nullptr)
		return;
	it->second.picture->drawWithin(g, view(boxMm));
}

void HardwareView::paintTop(juce::Graphics &g)
{
	const auto &v = panel();
	const auto white = colour("print_white");
	for (const auto &e : *v["elements"].getArray()) {
		const auto type = e["type"].toString();
		const auto box = bboxOf(e["bbox"]);
		if (type == "case") {
			g.setColour(colour(e["colour"].toString()));
			g.fillRect(view(box));
		} else if (type == "region") {
			const auto c = colour(e["colour"].toString());
			g.setColour(c);
			g.fillRect(view(box));
			const auto r = view(box);
			if (e["colour"].toString() == "wood") {
				drawWood(g, r, int(box.getX()) + 17);
			} else if (e["colour"].toString() == "cover_black") {
				// wrinkle paint
				g.setTiledImageFill(m_wrinkle, 0, 0, 1.0f);
				g.fillRect(r);
			} else if (e["id"].toString() == "key_well") {
				// the fascia's lip over the keys catches the light
				g.setColour(juce::Colours::white.withAlpha(0.13f));
				g.fillRect(juce::Rectangle<float>(r.getX() + 4, r.getY(), r.getWidth() - 4, 0.5f * kPx));
				g.setColour(juce::Colours::black.withAlpha(0.6f));
				g.fillRect(juce::Rectangle<float>(r.getX(), r.getY() + 0.5f * kPx, r.getWidth(), 2.0f * kPx));
			}
		} else if (type == "fill") {
			const auto r = view(box);
			const float cr = num(e["corner_r"]) * kPx;
			g.setColour(colour(e["colour"].toString()));
			g.fillRoundedRectangle(r, cr);
			if (e["id"].toString() == "panel_print_area") {
				// satin: a broad sheen from the upper left, the step into the well in shade
				juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.045f), r.getX(), r.getY(), juce::Colours::black.withAlpha(0.14f), r.getRight(), r.getBottom(), false);
				sheen.addColour(0.45, juce::Colours::transparentWhite);
				g.setGradientFill(sheen);
				g.fillRoundedRectangle(r, cr);
				g.setColour(juce::Colours::black.withAlpha(0.7f));
				g.drawRoundedRectangle(r.expanded(0.5f), cr, 1.4f);
				g.setColour(juce::Colours::white.withAlpha(0.07f));
				g.drawLine(r.getX() + cr, r.getBottom() + 1.5f, r.getRight() - cr, r.getBottom() + 1.5f, 1.0f);
			}
		} else if (type == "outline_box") {
			juce::Graphics::ScopedSaveState s(g);
			if (e["gap_top"].isArray()) {
				const float x0 = num(e["gap_top"][0]), x1 = num(e["gap_top"][1]);
				g.excludeClipRegion(juce::Rectangle<float>(x0 * kPx, (box.getY() - 2) * kPx, (x1 - x0) * kPx, 4 * kPx).toNearestInt());
			}
			g.setColour(colour(e["colour"].toString()));
			g.drawRoundedRectangle(view(box), num(e["corner_r"]) * kPx, num(e["stroke"], 0.75f) * kPx);
		} else if (type == "line") {
			drawPolyline(g, e["points"], num(e["stroke"], 0.6f), colour(e["colour"].toString()), e["gaps"]);
		} else if (type == "symbol") {
			drawPolyline(g, e["points"], num(e["stroke"], 0.6f), colour(e["colour"].toString()));
		} else if (type == "text") {
			const bool title = e["font"].toString() == "panel_title";
			drawLegend(g, e["label"].toString(), box, colour(e["colour"].toString()), title ? 0.22f : 0.12f);
		} else if (type == "hole") {
			g.setColour(colour("hole_black"));
			g.fillEllipse(view(box));
		} else if (type == "screw") {
			const auto r = view(box);
			g.setColour(juce::Colours::black.withAlpha(0.45f));
			g.fillEllipse(r.translated(0.4f * kPx, 0.6f * kPx));
			g.setGradientFill(juce::ColourGradient(colour("screw_silver").brighter(0.5f), r.getX() + r.getWidth() * 0.3f, r.getY() + r.getHeight() * 0.3f, colour("screw_silver").darker(0.6f), r.getRight(), r.getBottom(), true));
			g.fillEllipse(r);
			g.setColour(juce::Colours::black.withAlpha(0.6f));
			g.drawLine(r.getX() + r.getWidth() * 0.18f, r.getCentreY() + r.getHeight() * 0.1f, r.getRight() - r.getWidth() * 0.18f, r.getCentreY() - r.getHeight() * 0.1f, 0.45f * kPx);
		} else if (type == "led") {
			const bool lit = m_proc.powered() && m_display.gate;
			const auto r = view(box);
			g.setColour(colour(lit ? "led_on" : "led_off"));
			g.fillEllipse(r);
			if (lit) {
				g.setColour(colour("led_on").withAlpha(0.35f));
				g.fillEllipse(r.expanded(r.getWidth() * 0.5f));
			}
			g.setColour(juce::Colours::white.withAlpha(lit ? 0.5f : 0.15f));
			g.fillEllipse(r.reduced(r.getWidth() * 0.3f).translated(-r.getWidth() * 0.1f, -r.getHeight() * 0.1f));
		} else if (type == "logo") {
			if (m_logos.count(e["place"].toString()) != 0) {
				// the plate stands on the deck: its shadow down and to the right
				const float cr = num(e["corner_r"], 2.0f) * kPx;
				g.setColour(juce::Colours::black.withAlpha(0.35f));
				g.fillRoundedRectangle(view(box).translated(0.5f * kPx, 0.9f * kPx).expanded(0.4f * kPx), cr);
				g.setColour(juce::Colours::black.withAlpha(0.45f));
				g.fillRoundedRectangle(view(box).translated(0.25f * kPx, 0.45f * kPx), cr);
			}
			drawMark(g, e["place"].toString(), box);
		} else if (type == "wheel") {
			const bool pitch = e["id"].toString() == "wheel_pitch";
			drawWheel(g, e, pitch ? m_pitch : m_mod, pitch);
		}
	}
	for (int i = 0; i < int(m_controls.size()); ++i)
		drawControl(g, m_controls[size_t(i)], i == m_hoverControl);
	juce::ignoreUnused(white);
	drawKeys(g);
}

void HardwareView::drawControl(juce::Graphics &g, const Control &c, bool hover)
{
	const auto white = colour("print_white");
	if (c.kind == Kind::Switch) {
		// the slot's open end shows black: where the lever isn't
		const auto slot = view(c.slot);
		g.setColour(juce::Colour(0xff000000));
		g.fillRoundedRectangle(slot, 1.2f * kPx);
		const int pos = juce::jlimit(0, int(c.capOffsets.size()) - 1, position(c));
		const auto capMm = c.cap.withCentre({c.slot.getCentreX(), c.slot.getCentreY() + c.capOffsets[size_t(pos)]});
		const auto cap = view(capMm);
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4a4c), cap.getX(), cap.getY(), juce::Colour(0xff1c1c1d), cap.getX(), cap.getBottom(), false));
		g.fillRoundedRectangle(cap, 0.8f * kPx);
		g.setColour(juce::Colours::white.withAlpha(hover ? 0.45f : 0.28f));
		for (int r = 1; r < 9; ++r) {
			const float y = cap.getY() + cap.getHeight() * float(r) / 9.0f;
			g.drawLine(cap.getX() + 1.5f, y, cap.getRight() - 1.5f, y, 0.7f);
		}
		g.setColour(juce::Colours::white.withAlpha(0.35f));
		g.drawRoundedRectangle(cap, 0.8f * kPx, 0.8f);
		return;
	}
	// the printed scale
	const auto &s = c.scale;
	if (s.isObject()) {
		g.setColour(white);
		const float r0 = num(s["tick_r"][0], 8.6f), r1 = num(s["tick_r"][1], 12.8f), tw = num(s["tick_w"], 0.55f);
		if (s["ticks_deg"].isArray())
			for (const auto &t : *s["ticks_deg"].getArray()) {
				const float a = num(t) * kPi / 180;
				const auto u = juce::Point<float>(std::sin(a), -std::cos(a));
				const auto p0 = (c.c + u * r0) * kPx, p1 = (c.c + u * r1) * kPx;
				g.drawLine(p0.x, p0.y, p1.x, p1.y, tw * kPx);
			}
		const float cap = num(s["numeral_cap_h"], 2.55f);
		if (s["numerals"].isArray())
			for (const auto &n : *s["numerals"].getArray()) {
				const float a = num(n["deg"]) * kPi / 180;
				const auto at = c.c + juce::Point<float>(std::sin(a), -std::cos(a)) * num(n["r"]);
				const auto text = n["text"].toString();
				const float w = cap * 0.82f * float(text.length());
				drawLegend(g, text, juce::Rectangle<float>(w, cap).withCentre(at), white, 0.12f);
			}
	}
	// the knob from above, lit from the upper left: its shadow, the fluted skirt (each flute lit by
	// where it faces), the satin top and its white line from the centre to the top's edge
	const auto r = juce::Rectangle<float>(c.d, c.d).withCentre(c.c);
	const auto rv = view(r);
	for (int k = 3; k >= 1; --k) {
		g.setColour(juce::Colours::black.withAlpha(0.17f));
		g.fillEllipse(rv.expanded(float(k) * 0.3f * kPx).translated(0.5f * kPx, 1.0f * kPx));
	}
	g.setColour(colour("knob_black"));
	g.fillEllipse(rv);
	constexpr float kLight = -0.8f; // radians from up, towards the upper left
	for (int f = 0; f < 40; ++f) {
		const float a = float(f) * 2 * kPi / 40;
		const auto u = juce::Point<float>(std::sin(a), -std::cos(a));
		const float lit = std::max(0.0f, std::cos(a - kLight));
		const auto p0 = (c.c + u * (c.d * 0.40f)) * kPx, p1 = (c.c + u * (c.d * 0.495f)) * kPx;
		g.setColour(juce::Colours::white.withAlpha(0.035f + 0.24f * lit * lit + (hover ? 0.06f : 0.0f)));
		g.drawLine(p0.x, p0.y, p1.x, p1.y, 0.3f * kPx);
	}
	const auto top = view(r.reduced(c.d * 0.1f));
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff393c40), top.getX() + top.getWidth() * 0.32f, top.getY() + top.getHeight() * 0.28f,
	                                       colour("knob_black"), top.getRight(), top.getBottom(), true));
	g.fillEllipse(top);
	g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.25f), top.getX(), top.getY(), juce::Colours::black.withAlpha(0.6f), top.getRight(), top.getBottom(), false));
	g.drawEllipse(top, 0.25f * kPx);
	float deg = 0;
	if (c.param != nullptr) {
		if (c.kind == Kind::Rotary)
			deg = c.detents[size_t(juce::jlimit(0, int(c.detents.size()) - 1, position(c)))];
		else
			deg = c.minDeg + (c.maxDeg - c.minDeg) * c.param->getValue();
	}
	const float a = deg * kPi / 180;
	const auto u = juce::Point<float>(std::sin(a), -std::cos(a));
	juce::Path pointer;
	pointer.startNewSubPath((c.c + u * (c.d * 0.03f)) * kPx);
	pointer.lineTo((c.c + u * (c.d * 0.385f)) * kPx);
	g.setColour(colour("pointer_white"));
	g.strokePath(pointer, juce::PathStrokeType(0.75f * kPx, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void HardwareView::drawKeys(juce::Graphics &g)
{
	for (const auto &k : m_keys) {
		const bool down = m_display.keys[size_t(k.key)];
		auto r = view(k.box);
		if (k.white) {
			const auto base = down ? colour("key_white").darker(0.18f) : colour("key_white");
			const auto kr = r.reduced(0.6f, 0);
			g.setGradientFill(juce::ColourGradient(base.darker(0.35f), 0, kr.getY(), base, 0, kr.getY() + 9 * kPx, false));
			g.fillRoundedRectangle(kr, 1.2f);
			g.setColour(base.darker(0.12f));
			g.fillRect(kr.withTop(kr.getBottom() - 2.5f * kPx));
			g.setColour(juce::Colours::black.withAlpha(0.35f));
			g.drawRoundedRectangle(r.reduced(0.6f, 0), 1.2f, 0.8f);
			if (int(k.key) == m_hoverKey) {
				g.setColour(juce::Colours::black.withAlpha(0.06f));
				g.fillRoundedRectangle(r.reduced(0.6f, 0), 1.2f);
			}
		} else {
			g.setColour(juce::Colours::black.withAlpha(0.4f));
			g.fillRoundedRectangle(r.translated(1.0f, 1.5f), 1.2f);
			g.setColour(down ? colour("key_black").brighter(0.25f) : colour("key_black"));
			g.fillRoundedRectangle(r, 1.2f);
			g.setColour(juce::Colours::white.withAlpha(int(k.key) == m_hoverKey ? 0.22f : 0.1f));
			g.fillRoundedRectangle(r.reduced(r.getWidth() * 0.16f, 2.0f).withTrimmedBottom(r.getHeight() * 0.1f), 1.0f);
		}
	}
}

void HardwareView::drawWheel(juce::Graphics &g, const juce::var &w, double value, bool spring)
{
	// from above: the wheel's rim rising out of its slot, nearest (and lit) at the middle and
	// falling away at both ends, rounded across; its grip ribs and the raised bar turn with it
	const auto slot = view(bboxOf(w["opening"]["bbox"]));
	g.setColour(colour("slot_black"));
	g.fillRoundedRectangle(slot, 0.8f * kPx);
	const auto face = slot.reduced(0.9f * kPx, 0.7f * kPx);
	const float cy = face.getCentreY(), R = face.getHeight() * 0.5f;
	juce::ColourGradient along(juce::Colour(0xff020202), 0, face.getY(), juce::Colour(0xff020202), 0, face.getBottom(), false);
	along.addColour(0.40, juce::Colour(0xff3a3c40));
	along.addColour(0.58, juce::Colour(0xff222326));
	g.setGradientFill(along);
	g.fillRoundedRectangle(face, 0.6f * kPx);
	const float edge = face.getWidth() * 0.38f;
	g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.5f), face.getX(), 0, juce::Colours::transparentBlack, face.getX() + edge, 0, false));
	g.fillRect(face.withWidth(edge));
	g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack, face.getRight() - edge, 0, juce::Colours::black.withAlpha(0.7f), face.getRight(), 0, false));
	g.fillRect(face.withTrimmedLeft(face.getWidth() - edge));
	const float turn = (spring ? float(value) : float(value * 2 - 1)) * 0.6f; // radians either way
	constexpr float kRib = 0.1f;
	for (int k = -16; k <= 16; ++k) {
		const float th = float(k) * kRib + std::fmod(turn, kRib);
		if (std::abs(th) > 1.4f)
			continue;
		const float y = cy - R * std::sin(th);
		g.setColour(juce::Colours::white.withAlpha(0.13f * std::cos(th)));
		g.drawLine(face.getX() + 1, y, face.getRight() - 1, y, 0.5f);
	}
	const float ty = cy - R * std::sin(turn), h = std::max(1.0f, 1.6f * kPx * std::cos(turn));
	g.setColour(juce::Colours::black.withAlpha(0.7f));
	g.fillRect(face.getX(), ty, face.getWidth(), h);
	g.setColour(juce::Colour(0xff64666a));
	g.fillRect(face.getX(), ty - h, face.getWidth(), h);
}

void HardwareView::paintRear(juce::Graphics &g)
{
	// the back as seen from behind, centred in the panel's area
	const auto &rear = panel()["rear_panel"];
	const float x0 = num(rear["face"]["x"][0]), x1 = num(rear["face"]["x"][1]), h = num(rear["face"]["z"][1], 112.5f);
	const float oy = (kTopMm - h) / 2;
	auto xr = [&](const juce::var &i, const char *key) { return num(i[key]); };
	const auto faceMm = juce::Rectangle<float>(653.0f - x1, oy, x1 - x0, h);
	g.setColour(colour("cover_black"));
	g.fillRect(view(faceMm));
	g.setTiledImageFill(m_wrinkle, 0, 0, 1.0f);
	g.fillRect(view(faceMm));
	// the bottom pan's lip under the face
	g.setColour(colour("case_black"));
	g.fillRect(view(juce::Rectangle<float>(faceMm.getX(), faceMm.getBottom(), faceMm.getWidth(), 6.0f)));
	drawWood(g, view(juce::Rectangle<float>(0, oy - 6, 12.7f, h + 12)), 5, false);
	drawWood(g, view(juce::Rectangle<float>(653.0f - 12.7f, oy - 6, 12.7f, h + 12)), 23, false);
	const auto white = colour("print_white");
	// the jacks' link lines (GATE OUT with CV OUT, GATE/CLK IN with CV IN)
	for (const auto &i : *rear["items"].getArray())
		if (i["type"].toString() == "line" && i["x"].isArray()) {
			const float a = 653.0f - num(i["x"][1]), b = 653.0f - num(i["x"][0]), z = oy + num(i["z"]);
			g.setColour(white);
			g.drawLine(a * kPx, z * kPx, b * kPx, z * kPx, 0.5f * kPx);
		}
	for (const auto &i : *rear["items"].getArray()) {
		const auto type = i["type"].toString();
		// x as seen from behind
		auto span = [&](const char *seen, const char *top) -> juce::Range<float> {
			if (i[seen].isArray())
				return {num(i[seen][0]), num(i[seen][1])};
			if (i[top].isArray())
				return {653.0f - num(i[top][1]), 653.0f - num(i[top][0])};
			const float x = i[seen].isVoid() ? 653.0f - num(i[top]) : num(i[seen]);
			return {x, x};
		};
		const auto xs = span("x_seen_from_rear", "x");
		if (type == "jack") {
			const float d = num(i["d_nut"], 9.5f);
			const auto jackMm = juce::Rectangle<float>(d, d).withCentre({xs.getStart(), oy + xr(i, "z")});
			const auto r = view(jackMm);
			const bool audioIn = i["id"].toString() == "rear_jack_audio_in", clkIn = i["id"].toString() == "rear_jack_gate_clk_in";
			if (audioIn)
				m_audioInRear = jackMm;
			g.setColour(juce::Colour(0xff8e8e92));
			g.fillEllipse(r);
			g.setColour(juce::Colour(0xff050506));
			g.fillEllipse(r.reduced(r.getWidth() * 0.28f));
			const auto &l = i["legend"];
			const auto text = l["text"].toString();
			const float cap = num(l["cap_h"], 2.4f);
			drawLegend(g, text, juce::Rectangle<float>(cap * 0.8f * float(text.length()), cap).withCentre({xs.getStart(), oy + num(l["z"])}), white, 0.1f);
			if ((audioIn && m_proc.audioInPlugged()) || (clkIn && (m_proc.synced() || m_proc.patterns()))) {
				// the DAW's cable (its side-chain, or SYNC's clock): the plug's moulded body end on over the nut, the cable leaving to the
				// right and dropping clear of the legend, out of the view
				const float d2 = r.getWidth(), drop = (clkIn ? 1.75f : 1.35f) * d2;
				juce::Path cable;
				cable.startNewSubPath(r.getCentreX(), r.getCentreY());
				cable.lineTo(r.getCentreX() + 0.9f * d2, r.getCentreY());
				cable.quadraticTo(r.getCentreX() + drop, r.getCentreY(), r.getCentreX() + drop, r.getCentreY() + 0.5f * d2);
				cable.lineTo(r.getCentreX() + drop, float(kPanelHeight) + 10);
				g.setColour(juce::Colour(0xff0d0d0e));
				g.strokePath(cable, juce::PathStrokeType(4.5f * kPx, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
				const auto body = r.withSizeKeepingCentre(d2 * 1.2f, d2 * 1.2f);
				g.setColour(juce::Colour(0xff1c1c1e));
				g.fillEllipse(body);
				g.setColour(juce::Colour(0xff3a3a3d));
				g.drawEllipse(body.reduced(d2 * 0.22f), 0.5f * kPx);
			}
		} else if (type == "outline_box") {
			const auto r = juce::Rectangle<float>(xs.getStart(), oy + num(i["z"][0]), xs.getLength(), num(i["z"][1]) - num(i["z"][0]));
			g.setColour(white);
			g.drawRoundedRectangle(view(r), num(i["corner_r"], 4.0f) * kPx, num(i["stroke"], 0.6f) * kPx);
		} else if (type == "switch" && i["kind"].toString() == "rocker") {
			// a black rocker in its bezel, I and O moulded on it (no printed legend): the pressed half
			// darker, the raised half lighter, flat (a rear view has no shading: RULES.md)
			const auto r = juce::Rectangle<float>(xs.getStart(), oy + num(i["z"][0]), xs.getLength(), num(i["z"][1]) - num(i["z"][0]));
			m_powerRear = r;
			const bool on = m_proc.powered();
			const auto bezel = view(r);
			g.setColour(juce::Colour(0xff0c0c0c));
			g.fillRoundedRectangle(bezel, 1.5f * kPx);
			const auto rocker = bezel.reduced(1.4f * kPx);
			const auto upper = rocker.withHeight(rocker.getHeight() / 2), lower = rocker.withTrimmedTop(rocker.getHeight() / 2);
			const auto raised = on ? lower : upper, pressed = on ? upper : lower;
			g.setColour(juce::Colour(0xff101011));
			g.fillRect(pressed);
			g.setColour(juce::Colour(0xff2c2c2f));
			g.fillRect(raised);
			const auto mark = juce::Colours::white.withAlpha(0.55f);
			g.fillRect(juce::Rectangle<float>(0.55f * kPx, 2.8f * kPx).withCentre(upper.getCentre()));
			g.setColour(mark);
			g.drawEllipse(juce::Rectangle<float>(2.6f * kPx, 2.6f * kPx).withCentre(lower.getCentre()), 0.45f * kPx);
		} else if (type == "logo") {
			const auto r = juce::Rectangle<float>(xs.getStart(), oy + num(i["z"][0]), xs.getLength(), num(i["z"][1]) - num(i["z"][0]));
			drawMark(g, i["id"].toString() == "rear_logo_maker" ? "rear_maker" : "rear_name", r);
		} else if (type == "fuseholder") {
			// the square red push-to-open cap, FUSE and PRESS moulded on it
			const auto r = view(juce::Rectangle<float>(xs.getStart(), oy + num(i["z"][0]), xs.getLength(), num(i["z"][1]) - num(i["z"][0])));
			g.setColour(juce::Colour(0xff0d0d0d));
			g.fillRoundedRectangle(r, 1.2f * kPx);
			const auto cap = r.reduced(1.6f * kPx);
			g.setColour(juce::Colour(0xffc4232b));
			g.fillRoundedRectangle(cap, 0.8f * kPx);
			const auto moulded = juce::Colour(0xffffc6c2).withAlpha(0.75f);
			const auto c = juce::Point<float>(cap.getCentreX(), cap.getCentreY()) / kPx;
			drawLegend(g, "FUSE", juce::Rectangle<float>(9.0f, 2.2f).withCentre(c.translated(0, -3.5f)), moulded, 0.0f);
			drawLegend(g, "PRESS", juce::Rectangle<float>(7.5f, 1.6f).withCentre(c.translated(0, 4.0f)), moulded.withAlpha(0.5f), 0.0f);
		} else if (type == "switch" && i["kind"].toString() == "slide") {
			// the line voltage selector: a small black slide between two screws
			const auto r = juce::Rectangle<float>(xs.getStart(), oy + num(i["z"][0]), xs.getLength(), num(i["z"][1]) - num(i["z"][0]));
			g.setColour(juce::Colour(0xff050505));
			g.fillRoundedRectangle(view(r), 0.6f * kPx);
			g.setColour(juce::Colour(0xff2c2c2e));
			g.fillRoundedRectangle(view(r.reduced(1.2f, 1.5f).withTrimmedBottom(r.getHeight() * 0.35f)), 0.4f * kPx);
			for (const float dz : {-4.0f, r.getHeight() + 4.0f}) {
				const auto sr = view(juce::Rectangle<float>(3.6f, 3.6f).withCentre({r.getCentreX(), r.getY() + dz}));
				g.setColour(colour("screw_silver"));
				g.fillEllipse(sr);
				g.setColour(juce::Colours::black.withAlpha(0.6f));
				g.drawLine(sr.getX() + 1, sr.getCentreY(), sr.getRight() - 1, sr.getCentreY(), 0.35f * kPx);
			}
		} else if (type == "grommet") {
			// the mains cord through its strain relief, hanging down out of the view
			const auto r = view(juce::Rectangle<float>(10, 10).withCentre({xs.getStart(), oy + xr(i, "z")}));
			juce::Path cord;
			cord.startNewSubPath(r.getCentre());
			cord.cubicTo(r.getCentreX(), r.getCentreY() + 1.5f * r.getHeight(), r.getCentreX() - 0.8f * r.getWidth(), r.getCentreY() + 2.5f * r.getHeight(),
			             r.getCentreX() - 1.0f * r.getWidth(), float(kPanelHeight) + 10);
			g.setColour(juce::Colour(0xff0b0b0c));
			g.strokePath(cord, juce::PathStrokeType(5.0f * kPx, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
			g.setColour(juce::Colour(0xff161617));
			g.fillEllipse(r);
		}
	}
}

// ------------------------------------------------------------------------------------- the bar

juce::String HardwareView::status() const
{
	if (!m_proc.powered())
		return "POWER OFF (REAR)";
	const auto held = m_held.latchedNames([](int i) { return keyName(i); });
	if (!held.isEmpty())
		return lemus::panel::heldStatus(held);
	if (m_proc.standaloneInputError().isNotEmpty())
		return "AUDIO IN: " + m_proc.standaloneInputError();
	juce::String s;
	if (const int pattern = m_proc.display().pattern; pattern >= 0) // a note plays it
		s << "SEQ " << (pattern + 1) << "   ";
	s << "KEYS C" << (4 + m_octave) << " (Z X)";
	if (m_proc.asleep())
		s << "   IDLE";
	return s;
}

juce::String HardwareView::inputTip() const
{
	if (!m_proc.standalone())
		return lemus::panel::inputTip("AUDIO IN");
	return m_proc.standaloneInputOn() ? "AUDIO IN: your audio input is in the jack, in place of the noise. Click to pull it out"
	                                  : "AUDIO IN: nothing in the jack. Click to plug in your audio input (Options, Audio/MIDI Settings: which one)";
}

// The control under the mouse (or being dragged): its name and setting, under it.
void HardwareView::drawControlTip(juce::Graphics &g)
{
	const int i = m_dragControl >= 0 ? m_dragControl : m_hoverControl;
	if (i < 0 || m_rear || m_help)
		return;
	const auto &c = m_controls[size_t(i)];
	if (c.param == nullptr)
		return;
	// the parameter's name and value as a host shows them, as on the other machines
	const juce::String text = c.param->getName(100) + "  " + c.param->getCurrentValueAsText();
	const float below = c.kind == Kind::Switch ? c.slot.getBottom() : c.c.y + c.d / 2;
	lemus::panel::drawTooltip(g, text, {c.c.x * kPx, below * kPx + 6}, getLocalBounds().toFloat().withTrimmedBottom(kBarHeight), barMono());
}

juce::String HardwareView::syncText() const
{
	const auto sync = lemus::panel::syncOf(m_proc.synced() ? 1.0f : 0.0f, m_proc.patterns() ? 1.0f : 0.0f);
	juce::String text = lemus::panel::syncText(sync);
	if (auto *step = dynamic_cast<juce::AudioParameterChoice *>(m_proc.params().getParameter("sync_clock")))
		if (m_proc.synced() || (m_proc.patterns() && step->getIndex() != kSixteenths && !ProOneProcessor::standaloneApp()))
			text << " " << step->getCurrentChoiceName();
	return text;
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	m_bar.setTip(m_barIn, inputTip());
	lemus::panel::drawInputPill(g, m_bar[m_barIn], "AUDIO IN", !m_proc.standalone() ? lemus::panel::kDawSideChain : m_proc.standaloneInputOn() ? "ON" : "OFF",
	                            m_proc.audioInPlugged(), m_hoverBar == m_barIn, barMono());
	if (m_barSync >= 0)
		lemus::panel::drawSyncPill(g, m_bar[m_barSync], syncText(), m_proc.synced() || m_proc.patterns(), m_hoverBar == m_barSync, barMono());
	lemus::panel::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
	const bool latched = m_held.anyLatched();
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono(), latched ? lemus::panel::col::inkOn : lemus::panel::col::status);
	if (m_hoverBar != -1 && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

// ------------------------------------------------------------------------------------- mouse

int HardwareView::controlAt(juce::Point<float> mm) const
{
	for (int i = 0; i < int(m_controls.size()); ++i)
		if (m_controls[size_t(i)].hit().contains(mm))
			return i;
	return -1;
}

int HardwareView::keyAt(juce::Point<float> mm) const
{
	for (auto it = m_keys.rbegin(); it != m_keys.rend(); ++it) // black keys first
		if (it->box.contains(mm))
			return it->key;
	return -1;
}

int HardwareView::wheelAt(juce::Point<float> mm) const
{
	for (const auto &e : *panel()["elements"].getArray())
		if (e["type"].toString() == "wheel" && bboxOf(e["bbox"]).expanded(4, 2).contains(mm))
			return e["id"].toString() == "wheel_pitch" ? 0 : 1;
	return -1;
}

int HardwareView::position(const Control &c) const
{
	if (c.param == nullptr)
		return 0;
	if (c.boolean)
		return c.param->getValue() > 0.5f ? 0 : 1; // the upper position is on
	return juce::roundToInt(c.param->convertFrom0to1(c.param->getValue()));
}

void HardwareView::setPosition(const Control &c, int pos)
{
	if (c.param == nullptr)
		return;
	pos = juce::jlimit(0, c.positions - 1, pos);
	const float v = c.boolean ? (pos == 0 ? 1.0f : 0.0f) : c.param->convertTo0to1(float(pos));
	c.param->beginChangeGesture();
	c.param->setValueNotifyingHost(v);
	c.param->endChangeGesture();
}

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	const int bar = e.position.y >= float(kPanelHeight) ? m_bar.hit(e.position) : -1;
	const auto mm = toMm(e.position);
	const int c = m_rear || bar != -1 ? -1 : controlAt(mm);
	const int k = m_rear || bar != -1 ? -1 : keyAt(mm);
	const int w = m_rear || bar != -1 ? -1 : wheelAt(mm);
	if (bar != m_hoverBar || c != m_hoverControl || k != m_hoverKey || w != m_hoverWheel) {
		m_hoverBar = bar;
		m_hoverControl = c;
		m_hoverKey = k;
		m_hoverWheel = w;
		repaint();
	}
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverBar = m_hoverControl = m_hoverKey = m_hoverWheel = -1;
	repaint();
}

void HardwareView::pressKey(int key, bool down)
{
	if (down)
		m_held.set(key, true);
	else
		m_held.set(key, false);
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
		if (hit == lemus::panel::Bar::kHelp)
			m_help = true;
		else if (hit == m_barIn) // the standalone app's switch (nothing in a DAW: the DAW routes it)
			m_proc.setStandaloneInput(!m_proc.standaloneInputOn());
		else if (hit == m_barSync && hit >= 0)
			m_syncList.open(*this, m_bar[m_barSync],
			                lemus::panel::syncLines(m_proc.params().getParameter("sync"), m_proc.params().getParameter("patterns"), lemus::panel::syncOf(m_proc.synced(), m_proc.patterns()),
			                                        ProOneProcessor::standaloneApp(), true, dynamic_cast<juce::AudioParameterChoice *>(m_proc.params().getParameter("sync_clock")), kSixteenths), barMono());
		else if (hit == m_barRear)
			m_rear = !m_rear;
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (m_rear) {
		if (m_powerRear.expanded(2).contains(mm))
			m_proc.setPowered(!m_proc.powered());
		else if (m_audioInRear.expanded(1).contains(mm))
			m_proc.setStandaloneInput(!m_proc.standaloneInputOn());
		repaint();
		return;
	}
	if (const int i = controlAt(mm); i >= 0) {
		const auto &c = m_controls[size_t(i)];
		if (c.param == nullptr)
			return;
		if (c.kind == Kind::Switch || c.kind == Kind::Rotary) {
			m_dragSwitch = i;
			m_switchMoved = false;
			m_switchBack = e.mods.isRightButtonDown() || e.mods.isShiftDown() || e.mods.isPopupMenu();
			m_switchFrom = e.position;
			if (c.kind == Kind::Switch && c.positions == 2) {
				setPosition(c, 1 - position(c)); // a two-position switch flips wherever it's clicked
			} else if (c.kind == Kind::Switch) {
				// above the lever moves it up a position, below it down
				const int pos = position(c);
				const float capY = c.slot.getCentreY() + c.capOffsets[size_t(juce::jlimit(0, int(c.capOffsets.size()) - 1, pos))];
				setPosition(c, mm.y < capY ? pos - 1 : pos + 1);
			} // (OCTAVE: on the mouse's release, or by a drag)
		} else {
			m_dragControl = i;
			m_dragStart = e.position.y;
			m_dragValue = c.param->getValue();
			c.param->beginChangeGesture();
		}
		repaint();
		return;
	}
	if (const int w = wheelAt(mm); w >= 0) {
		m_dragWheel = w;
		m_dragStart = e.position.y;
		m_dragValue = float(w == 0 ? m_pitch : m_mod);
		return;
	}
	if (const int k = keyAt(mm); k >= 0 && m_held.mouseDown(k, e.mods))
		m_mouseKey = k;
	repaint();
}

int HardwareView::nearestPosition(const Control &c, juce::Point<float> mm) const
{
	int best = 0;
	float bestD = 1e9f;
	for (int p = 0; p < c.positions; ++p) {
		float d;
		if (c.kind == Kind::Rotary) {
			const float deg = juce::radiansToDegrees(std::atan2(mm.x - c.c.x, -(mm.y - c.c.y)));
			d = std::abs((p < int(c.detents.size()) ? c.detents[size_t(p)] : 0.0f) - deg);
		} else
			d = std::abs(c.slot.getCentreY() + c.capOffsets[size_t(juce::jlimit(0, int(c.capOffsets.size()) - 1, p))] - mm.y);
		if (d < bestD) {
			bestD = d;
			best = p;
		}
	}
	return best;
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_dragSwitch >= 0) {
		// the lever, or OCTAVE's pointer, follows the mouse to the nearest position
		if (e.position.getDistanceFrom(m_switchFrom) > 3)
			m_switchMoved = true;
		if (m_switchMoved) {
			const auto &c = m_controls[size_t(m_dragSwitch)];
			if (const int p = nearestPosition(c, toMm(e.position)); p != position(c))
				setPosition(c, p);
			repaint();
		}
		return;
	}
	if (m_dragControl >= 0) {
		auto *p = m_controls[size_t(m_dragControl)].param;
		m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / (e.mods.isShiftDown() ? 1000.0f : 200.0f));
		m_dragStart = e.position.y;
		p->setValueNotifyingHost(m_dragValue);
		repaint();
		return;
	}
	if (m_dragWheel >= 0) {
		const float range = m_dragWheel == 0 ? 2.0f : 1.0f;
		m_dragValue = juce::jlimit(m_dragWheel == 0 ? -1.0f : 0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / 120.0f * range);
		m_dragStart = e.position.y;
		(m_dragWheel == 0 ? m_pitch : m_mod) = m_dragValue;
		m_proc.setWheels(m_pitch, m_mod);
		repaint();
		return;
	}
	// a slide along the keys plays the next key
	if (m_mouseKey >= 0) {
		const int k = keyAt(toMm(e.position));
		if (k >= 0 && k != m_mouseKey && !m_held.latched(m_mouseKey)) {
			m_held.mouseUp(m_mouseKey);
			if (m_held.mouseDown(k, {}))
				m_mouseKey = k;
		}
	}
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_dragSwitch >= 0) {
		const auto &c = m_controls[size_t(m_dragSwitch)];
		if (c.kind == Kind::Rotary && !m_switchMoved) // a click steps OCTAVE clockwise, round
			setPosition(c, (position(c) + (m_switchBack ? c.positions - 1 : 1)) % c.positions);
		m_dragSwitch = -1;
	}
	if (m_dragControl >= 0) {
		m_controls[size_t(m_dragControl)].param->endChangeGesture();
		m_dragControl = -1;
	}
	if (m_dragWheel >= 0) {
		if (m_dragWheel == 0) { // the PITCH wheel's spring
			m_pitch = 0;
			m_proc.setWheels(m_pitch, m_mod);
		}
		m_dragWheel = -1;
	}
	if (m_mouseKey >= 0) {
		m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	if (m_rear)
		return;
	if (const int i = controlAt(toMm(e.position)); i >= 0) {
		const auto &c = m_controls[size_t(i)];
		if (c.kind != Kind::Knob || c.param == nullptr)
			return;
		c.param->beginChangeGesture();
		c.param->setValueNotifyingHost(c.param->getDefaultValue());
		c.param->endChangeGesture();
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	if (m_rear)
		return;
	const auto mm = toMm(e.position);
	if (const int i = controlAt(mm); i >= 0) {
		const auto &c = m_controls[size_t(i)];
		if (c.param == nullptr || w.deltaY == 0)
			return;
		if (c.kind == Kind::Knob) {
			c.param->beginChangeGesture();
			c.param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, c.param->getValue() + w.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.08f)));
			c.param->endChangeGesture();
		} else // up the panel, or clockwise, for a positive wheel
			setPosition(c, position(c) + (w.deltaY > 0 ? 1 : -1) * (c.kind == Kind::Switch ? -1 : 1));
		repaint();
		return;
	}
	if (wheelAt(mm) == 1 && w.deltaY != 0) { // the MOD wheel (PITCH springs back to the centre)
		m_mod = juce::jlimit(0.0, 1.0, m_mod + w.deltaY * (e.mods.isShiftDown() ? 0.02 : 0.08));
		m_proc.setWheels(m_pitch, m_mod);
		repaint();
	}
}

// ------------------------------------------------------------------------------------- keys

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	switch (lemus::panel::commonKey(k)) {
	case lemus::panel::Common::Help:
		m_help = !m_help;
		repaint();
		return true;
	case lemus::panel::Common::Escape:
		m_help = false;
		m_held.releaseAll(true);
		repaint();
		return true;
	case lemus::panel::Common::None: break;
	}
	if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown() || k.getKeyCode() == juce::KeyPress::spaceKey)
		return false;
	const auto lc = lemus::panel::usKey(k);
	if (lc == 'z' || lc == 'x') {
		m_octave = juce::jlimit(-2, 0, m_octave + (lc == 'x' ? 1 : -1));
		repaint();
		return true;
	}
	int semi = -1;
	for (int i = 0; kKeyRow[i] != 0; ++i)
		if (juce::juce_wchar(kKeyRow[i]) == lc)
			semi = i;
	if (semi < 0)
		return false;
	const int key = 24 + 12 * m_octave + semi; // C4 = the unit's C2 = key 24
	if (key >= 0 && key < Board::kKeys)
		m_held.keyDown(k.getKeyCode(), key);
	return true;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

void HardwareView::focusLost(FocusChangeType) { m_held.focusLost(); }

} // namespace proone
