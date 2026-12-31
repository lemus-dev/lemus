#include "HardwareView.h"
#include "Fonts.h"

#include "DrumulatorPanel.h"

#include <cmath>
#include <tuple>

namespace drumulator {

namespace {

const juce::var &panelJson()
{
	static const juce::var v = juce::JSON::parse(juce::String::fromUTF8(DrumulatorPanel::panel_json, DrumulatorPanel::panel_jsonSize));
	return v;
}

juce::Colour colour(const juce::String &name)
{
	return juce::Colour::fromString("ff" + panelJson()["colours"][juce::Identifier(name)].toString().substring(1));
}

juce::Point<float> pt(const juce::var &v) { return {float(double(v[0])), float(double(v[1]))}; }
juce::Rectangle<float> rect(const juce::var &v) { return {float(double(v[0])), float(double(v[1])), float(double(v[2])), float(double(v[3]))}; }

struct KeyId {
	const char *id;
	int key;
	int led; // its LED's bit in the LED group's latch (docs/firmware.md, "Display")
};
constexpr KeyId kKeyIds[] = {
	{"cassette", kCassette, 7}, {"extclock", kExtClock, 5}, {"tempo", kTempo, -1}, {"accent", kAccent, -1},
	{"level", kLevel, -1}, {"songseg", kSongSegment, -1}, {"percdrums", kPercDrums, -1},
	{"selectauto", kSelectAuto, -1}, {"repeatswing", kRepeatSwing, -1}, {"endcopy", kEndCopy, -1},
	{"measlength", kMeasLength, -1}, {"seglength", kSegLength, -1}, {"inserterase", kInsertErase, -1},
	{"deleterecord", kDeleteRecord, -1}, {"enter", kEnter, -1}, {"clavebass", kClaveBass, -1},
	{"cowsnare", kCowSnare, -1}, {"claprim", kClapRim, -1}, {"hhohitom", kHhoHiTom, -1},
	{"hhcmidtom", kHhcMidTom, -1}, {"ridelotom", kRideLoTom, -1}, {"loadmet", kLoadMetTrig, -1},
	{"savemem", kSaveMem, -1}, {"runstop", kRunStop, 0}, {"playa", kPlayA, -1}, {"playb", kPlayB, -1},
	{"playc", kPlayC, -1}, {"playd", kPlayD, -1}};

int ledBit(const juce::String &id)
{
	static const std::map<juce::String, int> m = {{"runstop", 0}, {"drums", 1}, {"perc", 2}, {"segment", 3},
	                                              {"extclock", 5}, {"song", 6}, {"cassette", 7}};
	const auto it = m.find(id);
	return it != m.end() ? it->second : -1;
}

} // namespace

HardwareView::HardwareView(DrumulatorProcessor &p) : m_proc(p)
{
	m_panel = panelJson();
	const auto keySize = pt(m_panel["keySize"]), padSize = pt(m_panel["padSize"]);
	auto addKey = [&](const juce::var &k, bool pad) {
		PanelKey pk;
		pk.id = k["id"].toString();
		pk.label = k["label"].toString();
		pk.c = pt(k["c"]);
		pk.size = pad ? padSize : keySize;
		pk.pad = pad;
		for (const auto &e : kKeyIds)
			if (pk.id == e.id) {
				pk.key = e.key;
				pk.led = e.led;
			}
		m_keys.push_back(pk);
	};
	for (const auto &k : *m_panel["keys"].getArray())
		addKey(k, false);
	for (const auto &k : *m_panel["pads"].getArray())
		addKey(k, true);
	for (const auto &k : *m_panel["knobs"].getArray()) {
		Knob kn;
		kn.id = k["id"].toString();
		kn.label = k["label"].toString();
		kn.c = pt(k["c"]);
		kn.d = float(double(k["d"]));
		kn.param = m_proc.params().getParameter(kn.id == "mix" ? DrumulatorProcessor::kMixId : DrumulatorProcessor::kClickId);
		m_knobs.push_back(kn);
	}
	m_slider = m_proc.params().getParameter(DrumulatorProcessor::kSliderId);
	m_sync = m_proc.params().getParameter(DrumulatorProcessor::kSyncId);
	m_patterns = m_proc.params().getParameter(DrumulatorProcessor::kPatternsId);
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	// the rear's outputs: MIX OUT and the channel jacks, by their print
	static const std::map<juce::String, int> kJackOf = {{"MIX OUT", -1}, {"LO TOM", kJackLoTom}, {"H/M TOMS", kJackMidHiTom},
	                                                    {"CLAVE/CWB", kJackClaveCowbell}, {"CLAP", kJackClaps}, {"CYMBAL", kJackRide},
	                                                    {"HATS", kJackHiHat}, {"SNARE/RIM", kJackSnareRim}, {"BASS", kJackBass},
	                                                    {"MET/TRIG", kJackClick}};
	for (const auto &j : *m_panel["rear"]["jacks"].getArray())
		if (const auto it = kJackOf.find(j["label"].toString()); it != kJackOf.end())
			m_outJacks.push_back({it->second, it->first, pt(j["c"]), j["kind"].toString() == "phone"});
	m_held.reset(kKeyCount, [this](int i, bool down) { m_proc.setKey(i, down); });
	// (the app has no transport to follow, and without the OS ROM no segment can play)
	if (const bool app = DrumulatorProcessor::standaloneApp(); !app || m_proc.romLoaded())
		m_barSync = m_bar.add(lemus::panel::Bar::kSyncList, lemus::panel::syncTip("the Drumulator", "24 clocks a quarter into CLK/CASS IN, for its EXTERNAL CLOCK, from the DAW's transport", app));
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: POWER, and the jacks (a cable in each output the host has on)");
	m_barService = m_bar.add(lemus::panel::Bar::kService, "The board's adjustments: the tom filters' IF trimmers and their test points");
	setWantsKeyboardFocus(true);
	setOpaque(true);
	startTimerHz(30);
}

HardwareView::~HardwareView() { m_held.releaseAll(true); }

juce::Font HardwareView::legendFont(float mm) const
{
	// the print's cap height in mm; Liberation Sans Bold's caps are 0.716 of its size
	return fonts::legend(mm * kPxPerMm / 0.716f);
}

void HardwareView::timerCallback()
{
	const auto d = m_proc.display();
	if (m_service) { // SERVICE's scope sweeps
		m_display = d;
		updateScope();
		++m_flash;
		repaint();
		m_shownAny = false;
		return;
	}
	// Repaint only what changed, so an open window at rest draws nothing (it drew the whole panel 30
	// times a second: GitHub #9). A display, an LED, a key and the bar on their own; the whole
	// panel when POWER, the ROM, SYNC, an output or a parameter (a session load, the host's
	// automation) changes.
	const bool power = m_proc.powered(), rom = m_proc.romLoaded(), synced = m_proc.synced();
	uint32_t outputs = 0;
	for (int j = 0; j < kJacks; ++j)
		outputs |= m_proc.outputOn(j) ? 1u << j : 0u;
	bool all = !m_shownAny || power != m_shownPower || rom != m_shownRom || synced != m_shownSynced || outputs != m_shownOutputs;
	const auto &ps = m_proc.getParameters();
	m_shownParams.resize(size_t(ps.size()), -1.0f);
	for (int i = 0; i < ps.size(); ++i) {
		const float v = ps[i]->getValue();
		all = all || v != m_shownParams[size_t(i)];
		m_shownParams[size_t(i)] = v;
	}
	std::vector<juce::Rectangle<int>> areas;
	auto add = [&](juce::Rectangle<float> px) { areas.push_back(px.expanded(3.0f).getSmallestIntegerContainer()); };
	if (!m_rear) {
		int di = 0;
		for (const auto &disp : *m_panel["displays"].getArray()) {
			if (d.lights.digits[size_t(2 * di)] != m_display.lights.digits[size_t(2 * di)] ||
			    d.lights.digits[size_t(2 * di + 1)] != m_display.lights.digits[size_t(2 * di + 1)]) {
				const auto c = pt(disp["c"]), sz = pt(disp["size"]);
				add(view(juce::Rectangle<float>(c.x - sz.x / 2, c.y - sz.y / 2, sz.x, sz.y)).expanded(0.6f * kPxPerMm));
			}
			++di;
		}
		const uint8_t ledsChanged = d.lights.leds ^ m_display.lights.leds;
		const float ledD = float(double(m_panel["ledDiameter"]));
		for (const auto &l : *m_panel["leds"].getArray()) {
			const int bit = ledBit(l["id"].toString());
			if (bit >= 0 && ((ledsChanged >> bit) & 1)) {
				const float r = ledD / 2 * kPxPerMm * 2.6f;
				add(juce::Rectangle<float>(2 * r, 2 * r).withCentre(view(pt(l["c"]))));
			}
		}
		for (const auto &k : m_keys)
			if ((k.key >= 0 && d.keys[size_t(k.key)] != m_display.keys[size_t(k.key)]) || (k.led >= 0 && ((ledsChanged >> k.led) & 1)))
				add(view(k.hit()).expanded(0.8f * kPxPerMm + 1.0f));
	}
	m_display = d;
	const auto text = status();
	const bool bar = text != m_shownStatus;
	m_shownStatus = text;
	m_shownAny = true;
	m_shownPower = power;
	m_shownRom = rom;
	m_shownSynced = synced;
	m_shownOutputs = outputs;
	if (all) {
		repaint();
		return;
	}
	for (const auto &r : areas)
		repaint(r);
	if (bar)
		repaint(0, kPanelHeight, kWidth, kBarHeight);
}

// ---------------------------------------------------------------------------- painting

void HardwareView::paint(juce::Graphics &g)
{
	if (m_service)
		paintService(g);
	else if (m_rear)
		paintRear(g);
	else
		paintTop(g);
	drawBar(g);
	if (m_help)
		lemus::panel::drawHelp(g, getLocalBounds().toFloat().withHeight(float(kPanelHeight)), "DRUMULATOR", lemus::panel::byPlace(helpLines()), fonts::mono);
	else
		drawTip(g);
}

void HardwareView::paintTop(juce::Graphics &g)
{
	g.fillAll(juce::Colour(0xff17181b));
	g.setColour(colour("panel"));
	g.fillRect(view(juce::Rectangle<float>(0, 0, kPanelW, kPanelH)));
	{ // its front edge, rounding over below the frame, and the case's lip under it
		const float e = kPanelH - 4.2f;
		const auto band = view(juce::Rectangle<float>(0, e, kPanelW, kPanelH - e));
		g.setGradientFill(juce::ColourGradient(colour("panel").brighter(0.5f), 0, band.getY(), colour("panel").darker(0.55f), 0, band.getY() + band.getHeight() * 0.6f, false));
		g.fillRect(band.withHeight(band.getHeight() * 0.6f));
		g.setGradientFill(juce::ColourGradient(colour("panel").brighter(0.15f), 0, band.getY() + band.getHeight() * 0.6f, colour("panel").darker(0.2f), 0, band.getBottom(), false));
		g.fillRect(band.withTrimmedTop(band.getHeight() * 0.6f));
		g.setColour(juce::Colours::white.withAlpha(0.35f));
		g.fillRect(band.withTrimmedTop(band.getHeight() * 0.6f).withHeight(1.0f));
	}
	// the printed frames, the divider and the CASSETTE bracket over 7 and 8
	g.setColour(colour("frame"));
	for (const auto &f : *m_panel["frames"].getArray())
		g.drawRoundedRectangle(view(rect(f["r"])), float(double(f["radius"])) * kPxPerMm, float(double(f["line"])) * kPxPerMm);
	for (const auto &l : *m_panel["lines"].getArray())
		g.drawLine(juce::Line<float>(view(pt(l["from"])), view(pt(l["to"]))), float(double(l["line"])) * kPxPerMm);
	{
		const auto b = view(rect(m_panel["bracket"]["r"]));
		const float lw = 0.6f * kPxPerMm;
		const auto f = legendFont(2.5f);
		const float tw = juce::GlyphArrangement::getStringWidth(f, "CASSETTE") + 2.0f * kPxPerMm;
		const float cy = b.getY() + lw / 2;
		g.setFont(f);
		g.drawText("CASSETTE", juce::Rectangle<float>(b.getCentreX() - tw / 2, b.getY() - 2.6f * kPxPerMm, tw, 5.2f * kPxPerMm), juce::Justification::centred);
		g.drawLine(b.getX(), cy, b.getCentreX() - tw / 2, cy, lw);
		g.drawLine(b.getCentreX() + tw / 2, cy, b.getRight(), cy, lw);
		g.drawLine(b.getX(), cy, b.getX(), b.getBottom(), lw);
		g.drawLine(b.getRight(), cy, b.getRight(), b.getBottom(), lw);
	}
	// the legends
	g.setColour(colour("legend"));
	for (const auto &l : *m_panel["legends"].getArray()) {
		const auto c = view(pt(l["c"]));
		const float size = float(double(l["size"]));
		g.setFont(legendFont(size));
		g.drawText(l["text"].toString(), juce::Rectangle<float>(c.x - 40 * kPxPerMm, c.y - size * kPxPerMm, 80 * kPxPerMm, 2 * size * kPxPerMm),
		           juce::Justification::centred, false);
	}
	// the brand marks (the user's artwork)
	for (const auto &lg : *m_panel["logos"].getArray()) {
		const auto it = m_logos.find(lg["mark"].toString());
		if (it != m_logos.end() && it->second.picture != nullptr)
			it->second.picture->drawWithin(g, view(rect(lg["box"])));
	}
	// the displays
	const auto &d = m_display.lights.digits;
	int di = 0;
	for (const auto &disp : *m_panel["displays"].getArray()) {
		const auto c = pt(disp["c"]), s = pt(disp["size"]);
		drawDisplay(g, {c.x - s.x / 2, c.y - s.y / 2, s.x, s.y}, d.data() + 2 * di);
		++di;
	}
	// the LEDs
	const float ledD = float(double(m_panel["ledDiameter"]));
	for (const auto &l : *m_panel["leds"].getArray()) {
		const int bit = ledBit(l["id"].toString());
		const bool on = bit >= 0 && ((m_display.lights.leds >> bit) & 1);
		const auto c = view(pt(l["c"]));
		const float r = ledD / 2 * kPxPerMm;
		if (on) {
			g.setGradientFill(juce::ColourGradient(colour("ledOn").withAlpha(0.45f), c, colour("ledOn").withAlpha(0.0f), c.translated(r * 2.6f, 0), true));
			g.fillEllipse(c.x - r * 2.6f, c.y - r * 2.6f, r * 5.2f, r * 5.2f);
		}
		g.setColour(on ? colour("ledOn") : colour("ledOff"));
		g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
		g.setColour(juce::Colours::white.withAlpha(on ? 0.55f : 0.18f));
		g.fillEllipse(c.x - r * 0.45f, c.y - r * 0.6f, r * 0.6f, r * 0.45f);
	}
	for (int i = 0; i < int(m_knobs.size()); ++i)
		drawKnob(g, m_knobs[size_t(i)], i == m_hoverKnob || i == m_dragKnob);
	drawSlider(g, m_hoverSlider || m_dragSlider);
	for (int i = 0; i < int(m_keys.size()); ++i)
		drawKey(g, m_keys[size_t(i)], i == m_hoverKey);
}

void HardwareView::drawDisplay(juce::Graphics &g, juce::Rectangle<float> mm, const uint8_t *digits)
{
	const auto r = view(mm);
	g.setColour(juce::Colour(0xff101012));
	g.fillRoundedRectangle(r.expanded(0.6f * kPxPerMm), 1.2f * kPxPerMm);
	g.setColour(colour("display"));
	g.fillRect(r);
	const float cellW = r.getWidth() / 2;
	for (int i = 0; i < 2; ++i)
		drawDigit(g, juce::Rectangle<float>(r.getX() + cellW * float(i), r.getY(), cellW, r.getHeight()), digits[i]);
}

void HardwareView::drawDigit(juce::Graphics &g, juce::Rectangle<float> cell, uint8_t bits)
{
	// a TIL312: 7.6 mm characters, segments slanted 10 degrees, the decimal point at the right
	const float h = float(double(m_panel["digitHeight"])) * kPxPerMm;
	const float w = h * 0.55f, t = h * 0.12f, slant = 0.17f;
	const auto c = cell.getCentre();
	const float x0 = c.x - w / 2, y0 = c.y - h / 2;
	auto P = [&](float x, float y) { return juce::Point<float>(x0 + x + (h / 2 - y) * slant, y0 + y); };
	auto seg = [&](juce::Point<float> a, juce::Point<float> b, bool on) {
		g.setColour(on ? colour("segOn") : colour("segOff"));
		juce::Path p;
		p.startNewSubPath(a);
		p.lineTo(b);
		g.strokePath(p, juce::PathStrokeType(t, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
	};
	const float m = t * 0.75f;
	// bit 0 d, 2 c, 3 g, 4 b, 5 e, 6 a, 7 f (the firmware's font at 0x190E), 1 the point
	seg(P(m, 0), P(w - m, 0), bits & 0x40);          // a
	seg(P(w, m), P(w, h / 2 - m), bits & 0x10);      // b
	seg(P(w, h / 2 + m), P(w, h - m), bits & 0x04);  // c
	seg(P(m, h), P(w - m, h), bits & 0x01);          // d
	seg(P(0, h / 2 + m), P(0, h - m), bits & 0x20);  // e
	seg(P(0, m), P(0, h / 2 - m), bits & 0x80);      // f
	seg(P(m, h / 2), P(w - m, h / 2), bits & 0x08);  // g
	const auto dp = P(w + t * 1.6f, h);
	g.setColour((bits & 0x02) ? colour("segOn") : colour("segOff"));
	g.fillEllipse(dp.x - t * 0.6f, dp.y - t * 0.6f, t * 1.2f, t * 1.2f);
}

void HardwareView::drawKnob(juce::Graphics &g, const Knob &k, bool hover)
{
	// a tapered black knob seen from above: the fluted skirt, the cap on top (two thirds of it, a
	// little toward the light), the white line across the cap and a tick on the skirt's edge
	const auto c = view(k.c);
	const float r = k.d / 2 * kPxPerMm, rc = r * 0.66f;
	g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.5f), c.translated(r * 0.25f, r * 0.35f), juce::Colours::transparentBlack,
	                                       c.translated(r * 0.25f + r * 1.35f, r * 0.35f), true));
	g.fillEllipse(c.x - r * 1.1f, c.y - r * 0.75f, r * 2.7f, r * 2.7f);
	juce::Path skirt; // the flutes: 24 shallow scallops round the edge
	for (int i = 0; i <= 96; ++i) {
		const float a = juce::MathConstants<float>::twoPi * float(i) / 96.0f;
		const float rr = r * (1.0f - 0.025f * (0.5f + 0.5f * std::cos(a * 24.0f)));
		const juce::Point<float> q(c.x + std::sin(a) * rr, c.y - std::cos(a) * rr);
		i == 0 ? skirt.startNewSubPath(q) : skirt.lineTo(q);
	}
	skirt.closeSubPath();
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff363233), c.translated(-r * 0.55f, -r * 0.6f), juce::Colour(0xff060505), c.translated(r * 0.7f, r * 0.8f), true));
	g.fillPath(skirt);
	g.setColour(juce::Colours::white.withAlpha(0.05f));
	for (int i = 0; i < 24; ++i) {
		const float a = juce::MathConstants<float>::twoPi * float(i) / 24.0f;
		g.drawLine(c.x + std::sin(a) * rc * 1.05f, c.y - std::cos(a) * rc * 1.05f, c.x + std::sin(a) * r * 0.96f, c.y - std::cos(a) * r * 0.96f, 0.8f);
	}
	const auto cc = c.translated(-r * 0.04f, -r * 0.05f);
	g.setColour(juce::Colours::black.withAlpha(0.55f));
	g.drawEllipse(cc.x - rc - 0.5f, cc.y - rc - 0.5f, 2 * rc + 1, 2 * rc + 1, 1.2f);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2e2b2c), cc.translated(-rc * 0.5f, -rc * 0.6f), juce::Colour(0xff121011), cc.translated(rc * 0.6f, rc * 0.7f), true));
	g.fillEllipse(cc.x - rc, cc.y - rc, 2 * rc, 2 * rc);
	g.setColour(juce::Colours::white.withAlpha(0.10f));
	g.drawEllipse(cc.x - rc + 0.6f, cc.y - rc + 0.6f, 2 * rc - 1.2f, 2 * rc - 1.2f, 0.7f);
	// the white line, 300 degrees of travel
	const float v = k.param != nullptr ? k.param->getValue() : 0.5f;
	const float a = juce::degreesToRadians(-150.0f + 300.0f * v);
	const float sx = std::sin(a), sy = -std::cos(a);
	g.setColour(juce::Colour(0xfff2f2f2));
	g.drawLine(cc.x + sx * rc * 0.2f, cc.y + sy * rc * 0.2f, cc.x + sx * rc * 0.9f, cc.y + sy * rc * 0.9f, 0.75f * kPxPerMm);
	g.drawLine(c.x + sx * r * 0.8f, c.y + sy * r * 0.8f, c.x + sx * r * 0.96f, c.y + sy * r * 0.96f, 0.6f * kPxPerMm);
	if (hover) {
		g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
		g.drawEllipse(c.x - r - 2, c.y - r - 2, 2 * r + 4, 2 * r + 4, 1.5f);
	}
}

juce::Rectangle<float> HardwareView::sliderCap() const
{
	const auto &s = m_panel["slider"];
	const float lo = float(double(s["travel"][0])), hi = float(double(s["travel"][1]));
	const float v = m_slider != nullptr ? m_slider->getValue() : 0.5f;
	const float y = hi + (lo - hi) * v; // 1 at the top
	const auto cap = pt(s["cap"]);
	const float x = float(double(s["slotX"]));
	return {x - cap.x / 2, y - cap.y / 2, cap.x, cap.y};
}

void HardwareView::drawSlider(juce::Graphics &g, bool hover)
{
	const auto &s = m_panel["slider"];
	const float x = float(double(s["slotX"])), w = float(double(s["slotWidth"]));
	const auto slot = view(juce::Rectangle<float>(x - w / 2, float(double(s["slotTop"])), w, float(double(s["slotBottom"])) - float(double(s["slotTop"]))));
	g.setColour(juce::Colour(0xff0a0a0b));
	g.fillRoundedRectangle(slot, slot.getWidth() / 2);
	const auto cap = view(sliderCap());
	g.setColour(juce::Colours::black.withAlpha(0.4f));
	g.fillRoundedRectangle(cap.translated(2, 4), 3);
	g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2b2b2e), cap.getTopLeft(), juce::Colour(0xff060607), cap.getBottomLeft(), false));
	g.fillRoundedRectangle(cap, 3);
	g.setColour(juce::Colour(0xffbcbcbc));
	g.fillRect(cap.withHeight(1.2f).withCentre(cap.getCentre()).reduced(cap.getWidth() * 0.1f, 0));
	if (hover) {
		g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
		g.drawRoundedRectangle(cap.expanded(2), 4, 1.5f);
	}
}

void HardwareView::drawKey(juce::Graphics &g, const PanelKey &k, bool hover)
{
	// each key sits in a dark square well; pressed, it goes down into it
	const bool down = k.key >= 0 && (m_held.down(k.key) || m_display.keys[size_t(k.key)]);
	const auto hit = view(k.hit());
	const float m = 0.8f * kPxPerMm;
	const auto well = hit.expanded(m);
	g.setColour(juce::Colours::white.withAlpha(0.07f));
	g.drawRoundedRectangle(well.expanded(0.6f), 1.8f, 0.9f);
	g.setColour(juce::Colour(0xff141518));
	g.fillRoundedRectangle(well, 1.6f);
	auto r = hit.reduced(0.25f * kPxPerMm);
	if (down)
		r = r.translated(0, 0.5f * kPxPerMm).reduced(0.2f * kPxPerMm);
	if (k.pad) {
		// black, its front edge curving down: a light lip along the bottom
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xff222225), r.getX(), r.getY(), juce::Colour(0xff0c0c0e), r.getX(), r.getBottom(), false));
		g.fillRoundedRectangle(r, 1.5f);
		const float lipTop = r.getY() + r.getHeight() * (down ? 0.80f : 0.74f);
		juce::Path lip;
		lip.startNewSubPath(r.getX() + r.getWidth() * 0.06f, r.getBottom() - r.getHeight() * 0.03f);
		lip.lineTo(r.getX() + r.getWidth() * 0.1f, lipTop + r.getHeight() * 0.04f);
		lip.quadraticTo(r.getCentreX(), lipTop - r.getHeight() * 0.03f, r.getRight() - r.getWidth() * 0.1f, lipTop + r.getHeight() * 0.04f);
		lip.lineTo(r.getRight() - r.getWidth() * 0.06f, r.getBottom() - r.getHeight() * 0.03f);
		lip.closeSubPath();
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xff8b8b90).withAlpha(down ? 0.55f : 0.85f), 0, lipTop, juce::Colour(0xff2a2a2d), 0, r.getBottom(), false));
		g.fillPath(lip);
	} else {
		// blue, lighter toward the top, a bright ridge across near the bottom
		const auto cap = colour("cap");
		g.setColour(colour("capEdge"));
		g.fillRoundedRectangle(r, 1.4f);
		const auto face = r.reduced(r.getWidth() * 0.05f);
		g.setGradientFill(juce::ColourGradient(cap.brighter(down ? 0.05f : 0.3f), face.getX(), face.getY(), cap.darker(down ? 0.3f : 0.08f), face.getX(), face.getBottom(), false));
		g.fillRoundedRectangle(face, 1.2f);
		const float ry = face.getY() + face.getHeight() * 0.8f;
		g.setColour(juce::Colour(0xffd9f0f2).withAlpha(down ? 0.4f : 0.75f));
		g.fillRect(face.getX() + 1, ry, face.getWidth() - 2, 0.35f * kPxPerMm);
		g.setColour(cap.darker(0.35f));
		g.fillRect(face.getX() + 1, ry + 0.35f * kPxPerMm, face.getWidth() - 2, face.getBottom() - ry - 0.35f * kPxPerMm - 1);
	}
	if (hover || (k.key >= 0 && m_held.latched(k.key))) {
		g.setColour(lemus::panel::col::accent.withAlpha(m_held.latched(k.key) ? 0.9f : 0.55f));
		g.drawRoundedRectangle(well.expanded(1.5f), 3, 1.5f);
	}
}

void HardwareView::paintRear(juce::Graphics &g)
{
	g.fillAll(juce::Colour(0xff17181b));
	const auto &r = m_panel["rear"];
	const auto &cs = r["case"];
	auto num = [](const juce::var &v) { return float(double(v)); };
	const float cx = num(cs["centre"]);
	// the rear face straight on, at the photograph's proportions across the view
	const float k = float(kWidth) / 404.0f;
	const float x0 = float(kWidth) / 2 - cx * k, y0 = 150.0f + 8.0f * k;
	m_rearScale = k;
	m_rearX = x0;
	m_rearTop = y0;
	auto V = [&](float x, float y) { return juce::Point<float>(x0 + x * k, y0 + y * k); };
	auto VR = [&](juce::Rectangle<float> mm) { return juce::Rectangle<float>(x0 + mm.getX() * k, y0 + mm.getY() * k, mm.getWidth() * k, mm.getHeight() * k); };
	const auto paint = colour("panel");
	const auto &lid = cs["lid"], &pan = cs["pan"];
	const float lidTop = num(lid["top"]), lidBottom = num(lid["bottom"]), panTop = num(pan["top"]), panBottom = num(pan["bottom"]);
	const float panHb = num(pan["halfBottom"]);
	{
		const auto c = pt(r["power"]["c"]), sz = pt(r["power"]["size"]);
		m_powerRear = {c.x - sz.x / 2, c.y - sz.y / 2, sz.x, sz.y};
	}
	// the case, its print and everything fixed on it, drawn once at the screen's pixel scale
	auto drawCase = [&](juce::Graphics &g) {
		// a trapezoid: y from yt to yb, half widths ht and hb about the centre
		auto band = [&](float yt, float yb, float ht, float hb, float radius = 0) {
			juce::Path p;
			if (radius <= 0) {
				p.startNewSubPath(V(cx - ht, yt));
				p.lineTo(V(cx + ht, yt));
				p.lineTo(V(cx + hb, yb));
				p.lineTo(V(cx - hb, yb));
			} else { // the top corners rounded
				p.startNewSubPath(V(cx - ht + radius, yt));
				p.lineTo(V(cx + ht - radius, yt));
				p.quadraticTo(V(cx + ht, yt), V(cx + ht + (hb - ht) * radius / (yb - yt), yt + radius));
				p.lineTo(V(cx + hb, yb));
				p.lineTo(V(cx - hb, yb));
				p.lineTo(V(cx - ht - (hb - ht) * radius / (yb - yt), yt + radius));
				p.quadraticTo(V(cx - ht, yt), V(cx - ht + radius, yt));
			}
			p.closeSubPath();
			return p;
		};
		// the lid's rear face, with the jack plates set in it
		{
			g.setColour(paint);
			g.fillPath(band(lidTop, lidBottom, num(lid["halfTop"]), num(lid["halfBottom"]), num(lid["radius"])));
		}
		for (const auto &pl : *r["plates"].getArray()) {
			const auto pr = VR(rect(pl["r"]));
			g.setColour(juce::Colours::black.withAlpha(0.5f)); // the cut-out's edge
			g.fillRect(pr.expanded(0.5f * k));
			g.setColour(colour("rearPlate"));
			g.fillRect(pr);
		}
		// POWER's opening (the rocker in it is drawn live)
		{
			const auto sz = pt(r["power"]["size"]);
			g.setColour(juce::Colour(0xff070708));
			g.fillRect(VR({num(r["plates"][0]["r"][0]) + 0.6f, m_powerRear.getY() - 1.6f, m_powerRear.getRight() - num(r["plates"][0]["r"][0]) + 0.4f, sz.y + 3.6f}));
		}
		// the jacks: the 1/4 in ones black plastic bushings, the RCAs nickel rings
		for (const auto &j : *r["jacks"].getArray()) {
			const auto c = V(num(j["c"][0]), num(j["c"][1]));
			auto disc = [&](float d, juce::Colour a, juce::Colour b, float lift = 0.35f) {
				const float rad = d / 2 * k;
				g.setGradientFill(juce::ColourGradient(a, c.x - rad * lift, c.y - rad * lift, b, c.x + rad, c.y + rad, true));
				g.fillEllipse(c.x - rad, c.y - rad, 2 * rad, 2 * rad);
			};
			if (j["kind"].toString() == "phone") {
				if (j["label"].toString() == "RUN/STOP") { // on its own small square plate
					const auto sq = juce::Rectangle<float>(16.0f * k, 16.6f * k).withCentre(c);
					g.setColour(colour("rearPlate").brighter(0.12f));
					g.fillRect(sq);
					g.setColour(juce::Colours::black.withAlpha(0.35f));
					g.drawRect(sq, 1.0f);
				}
				disc(11.0f, juce::Colour(0xff3a3a3d), juce::Colour(0xff0c0c0d));
				disc(7.4f, juce::Colour(0xff0a0a0b), juce::Colour(0xff1b1b1d));
				disc(6.4f, juce::Colour(0xff020202), juce::Colour(0xff0b0b0c));
				// the tip contact, seen down the hole
				g.setColour(juce::Colour(0xffa39c8c));
				g.fillRect(juce::Rectangle<float>(2.2f * k, 1.1f * k).withCentre(c.translated(0.3f * k, 0.9f * k)));
				g.setColour(juce::Colour(0xff6c675d));
				g.fillRect(juce::Rectangle<float>(1.2f * k, 1.0f * k).withCentre(c.translated(-0.9f * k, -0.4f * k)));
			} else {
				disc(10.0f, juce::Colour(0xffe9e9e6), juce::Colour(0xff6a6a68));
				disc(7.6f, juce::Colour(0xff4a4a49), juce::Colour(0xff1c1c1c));
				disc(5.8f, juce::Colour(0xff2c2c2d), juce::Colour(0xff0f0f10), -0.3f);
				disc(1.7f, juce::Colour(0xff000000), juce::Colour(0xff111111));
			}
		}
		// the lid's lower edge over the gap, and the bottom pan below
		{
			const float l0 = num(cs["lip"][0]), l1 = num(cs["lip"][1]);
			g.setColour(paint.darker(0.6f));
			g.fillPath(band(l0, l1, num(lid["halfBottom"]), num(pan["halfTop"])));
		}
		{
			g.setColour(paint);
			g.fillPath(band(panTop, panBottom, num(pan["halfTop"]), panHb));
		}
		// the print: each label in upright letters stacked down, as the unit has them
		g.setColour(colour("rearPrint"));
		const float pitch = num(r["labelPitch"]);
		for (const auto &l : *r["labels"].getArray()) {
			const float sizeMm = num(l["size"]);
			g.setFont(fonts::legend(sizeMm * k / 0.716f));
			const float x = x0 + num(l["x"]) * k;
			float y = y0 + num(l["top"]) * k;
			for (auto ch : l["text"].toString()) {
				if (ch != ' ')
					g.drawText(juce::String::charToString(ch), juce::Rectangle<float>(x - sizeMm * k, y, 2 * sizeMm * k, sizeMm * k), juce::Justification::centred, false);
				y += pitch * k;
			}
		}
		g.setFont(fonts::legend(1.55f * k / 0.716f));
		for (const char *which : {"caution", "fcc"})
			g.drawFittedText(r[which]["text"].toString(), VR(rect(r[which]["r"])).toNearestInt(), juce::Justification::topLeft, 8, 0.9f);
		for (const auto &lg : *r["logos"].getArray()) {
			const auto it = m_logos.find(lg["mark"].toString());
			if (it != m_logos.end() && it->second.picture != nullptr)
				it->second.picture->drawWithin(g, VR(rect(lg["box"])));
		}
		// MIDI IN: the DIN on its nickel flange, a screw above and below
		{
			const auto c = V(num(r["midi"]["c"][0]), num(r["midi"]["c"][1]));
			const float ro = 9.4f * k, tip = 14.6f * k, lobe = 3.6f * k;
			juce::Path f;
			f.addEllipse(c.x - ro, c.y - ro, 2 * ro, 2 * ro);
			for (float sgn : {-1.0f, 1.0f}) {
				juce::Path l;
				l.startNewSubPath(c.x - ro * 0.72f, c.y + sgn * ro * 0.5f);
				l.lineTo(c.x - lobe, c.y + sgn * (tip - lobe * 0.4f));
				l.quadraticTo(c.x, c.y + sgn * (tip + lobe * 0.35f), c.x + lobe, c.y + sgn * (tip - lobe * 0.4f));
				l.lineTo(c.x + ro * 0.72f, c.y + sgn * ro * 0.5f);
				l.closeSubPath();
				f.addPath(l);
			}
			g.setColour(juce::Colours::black.withAlpha(0.35f));
			g.fillPath(f, juce::AffineTransform::translation(0.8f, 1.4f));
			g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd6d3cb), c.x - ro, c.y - tip, juce::Colour(0xff7f7c75), c.x + ro, c.y + tip, false));
			g.fillPath(f);
			for (float sgn : {-1.0f, 1.0f}) { // the screws
				const auto sc = c.translated(0, sgn * 11.4f * k);
				const float rs = 2.1f * k;
				g.setGradientFill(juce::ColourGradient(juce::Colour(0xffeeeeea), sc.x - rs, sc.y - rs, juce::Colour(0xff8d8b86), sc.x + rs, sc.y + rs, false));
				g.fillEllipse(sc.x - rs, sc.y - rs, 2 * rs, 2 * rs);
				g.setColour(juce::Colour(0xff55534f));
				g.drawLine(sc.x - rs * 0.7f, sc.y - rs * 0.7f, sc.x + rs * 0.7f, sc.y + rs * 0.7f, 0.5f * k);
				g.drawLine(sc.x - rs * 0.7f, sc.y + rs * 0.7f, sc.x + rs * 0.7f, sc.y - rs * 0.7f, 0.5f * k);
			}
			const float rsock = 7.3f * k;
			g.setColour(juce::Colour(0xff0b0b0c));
			g.fillEllipse(c.x - rsock, c.y - rsock, 2 * rsock, 2 * rsock);
			g.setColour(juce::Colour(0xff1d1d1f));
			g.fillEllipse(c.x - rsock * 0.86f, c.y - rsock * 0.86f, 2 * rsock * 0.86f, 2 * rsock * 0.86f);
			g.setColour(juce::Colour(0xffc8a868)); // the five pins on their half circle, the key at the right
			for (int i = 0; i < 5; ++i) {
				const float a = juce::MathConstants<float>::pi * (0.5f + float(i) * 0.25f);
				const auto pc = c.translated(std::cos(a) * 3.7f * k, -std::sin(a) * 3.7f * k);
				g.fillEllipse(pc.x - 0.55f * k, pc.y - 0.55f * k, 1.1f * k, 1.1f * k);
			}
			g.setColour(juce::Colour(0xff050505));
			g.fillRect(juce::Rectangle<float>(1.6f * k, 2.2f * k).withCentre(c.translated(rsock * 0.8f, 0)));
		}

	};
	const float scale = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
	const int bw = juce::roundToInt(float(kWidth) * scale), bh = juce::roundToInt(float(kPanelHeight) * scale);
	if (m_rearBase.getWidth() != bw || m_rearBase.getHeight() != bh) {
		m_rearBase = juce::Image(juce::Image::ARGB, bw, bh, true, juce::SoftwareImageType());
		juce::Graphics bg(m_rearBase);
		bg.addTransform(juce::AffineTransform::scale(scale));
		drawCase(bg);
	}
	// the case, then what changes on it
	g.drawImageTransformed(m_rearBase, juce::AffineTransform::scale(1.0f / scale));
	// POWER: the rocker, its ON half (right) pressed in when on
	{
		const auto sw = VR(m_powerRear);
		const bool on = m_proc.powered();
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2c2c30), sw.getX(), sw.getY(), juce::Colour(0xff111113), sw.getX(), sw.getBottom(), false));
		g.fillRect(sw);
		auto raised = on ? sw.withTrimmedRight(sw.getWidth() / 2) : sw.withTrimmedLeft(sw.getWidth() / 2);
		auto pressed = on ? sw.withTrimmedLeft(sw.getWidth() / 2) : sw.withTrimmedRight(sw.getWidth() / 2);
		g.setColour(juce::Colour(0xff3a3a3f));
		g.fillRect(raised.reduced(0.6f * k));
		g.setColour(juce::Colour(0xff151517));
		g.fillRect(pressed.reduced(0.6f * k));
		g.setColour(juce::Colours::white.withAlpha(0.12f));
		g.fillRect(raised.reduced(0.6f * k).withHeight(0.9f * k));
	}

	// the cables: MIX OUT's always (the main output), and each channel jack's whose output the host
	// has on. Each plug is seen end-on; its cable comes toward us, slips into the gap left of its
	// jack's print and hangs down there, so no label is covered.
	struct Cable {
		const OutJack *oj;
		juce::Path path;
		float width;
	};
	std::vector<Cable> cables;
	const float yUnit = y0 + panBottom * k;
	for (const auto &oj : m_outJacks) {
		if (oj.jack >= 0 && !m_proc.outputOn(oj.jack))
			continue;
		const auto c = V(oj.c.x, oj.c.y);
		const float gx = x0 + (oj.c.x - 6.7f) * k, bend = y0 + 27.5f * k;
		const float drift = float((oj.jack + 2) * 37 % 11 - 5) * 0.8f * k;
		juce::Path p;
		p.startNewSubPath(c);
		p.cubicTo(c.x, c.y + (bend - c.y) * 0.6f, gx, bend - (bend - c.y) * 0.45f, gx, bend);
		p.lineTo(gx, yUnit);
		p.cubicTo(gx, yUnit + 90, gx + drift, float(kPanelHeight) - 120, gx + drift, float(kPanelHeight) + 8);
		cables.push_back({&oj, p, (oj.phone ? 5.6f : 4.4f) * k});
	}
	{ // their shadows on the case
		juce::Graphics::ScopedSaveState ss(g);
		g.reduceClipRegion(juce::Rectangle<float>(0, 0, float(kWidth), yUnit).toNearestInt());
		for (const auto &cb : cables) {
			g.setColour(juce::Colours::black.withAlpha(0.38f));
			g.strokePath(cb.path, juce::PathStrokeType(cb.width * 1.1f), juce::AffineTransform::translation(0.9f * k, 1.6f * k));
		}
	}
	for (const auto &cb : cables) {
		const auto c = V(cb.oj->c.x, cb.oj->c.y);
		// the plug end-on: a 1/4 in plug's black boot, an RCA's nickel shell, and the strain relief
		const float rp = (cb.oj->phone ? 6.0f : 5.0f) * k;
		g.setColour(juce::Colours::black.withAlpha(0.4f));
		g.fillEllipse(c.x - rp + 0.8f * k, c.y - rp + 1.4f * k, 2 * rp, 2 * rp);
		if (cb.oj->phone)
			g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3b3b40), c.x - rp * 0.4f, c.y - rp * 0.5f, juce::Colour(0xff09090a), c.x + rp, c.y + rp, true));
		else
			g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff0f0ee), c.x - rp * 0.4f, c.y - rp * 0.5f, juce::Colour(0xff5d5d5b), c.x + rp, c.y + rp, true));
		g.fillEllipse(c.x - rp, c.y - rp, 2 * rp, 2 * rp);
		const float rr = rp * 0.68f;
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2e2e32), c.x - rr * 0.4f, c.y - rr * 0.5f, juce::Colour(0xff0b0b0c), c.x + rr, c.y + rr, true));
		g.fillEllipse(c.x - rr, c.y - rr, 2 * rr, 2 * rr);
		g.setColour(juce::Colours::white.withAlpha(0.07f));
		g.drawEllipse(c.x - rr * 0.78f, c.y - rr * 0.78f, 2 * rr * 0.78f, 2 * rr * 0.78f, 0.8f);
	}
	for (const auto &cb : cables) {
		g.setColour(juce::Colour(0xff111113));
		g.strokePath(cb.path, juce::PathStrokeType(cb.width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		g.setColour(juce::Colours::white.withAlpha(0.13f));
		g.strokePath(cb.path, juce::PathStrokeType(cb.width * 0.22f), juce::AffineTransform::translation(-cb.width * 0.24f, 0));
	}

	// hovered: POWER or an output jack, ringed as the top's controls are
	g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
	if (m_hoverPower)
		g.drawRect(VR(m_powerRear.expanded(1.2f)), 1.5f);
	if (m_hoverJack >= 0) {
		const auto &oj = m_outJacks[size_t(m_hoverJack)];
		const auto c = V(oj.c.x, oj.c.y);
		const float rad = 7.0f * k;
		g.drawEllipse(c.x - rad, c.y - rad, 2 * rad, 2 * rad, 1.5f);
	}
}

int HardwareView::outJackAt(juce::Point<float> p) const
{
	const auto mm = toRearMm(p);
	for (size_t i = 0; i < m_outJacks.size(); ++i)
		if (mm.getDistanceFrom(m_outJacks[i].c) < 6.5f)
			return int(i);
	return -1;
}

void HardwareView::hoverJackForTests(const juce::String &label)
{
	m_hoverJack = -1;
	for (size_t i = 0; i < m_outJacks.size(); ++i)
		if (m_outJacks[i].label == label)
			m_hoverJack = int(i);
	repaint();
}

void HardwareView::drawBar(juce::Graphics &g)
{
	using namespace lemus::panel;
	drawBarBackground(g, m_bar);
	if (m_barSync >= 0)
		if (const auto sync = syncOf(m_proc.synced(), m_proc.patterns()); true)
			drawSyncPill(g, m_bar[m_barSync], syncText(sync), sync != Sync::Off, m_hoverBar == m_barSync, fonts::mono);
	drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, fonts::mono);
	drawPill(g, m_bar[m_barService], "SERVICE", m_service, m_hoverBar == m_barService, fonts::mono);
	drawPill(g, m_bar[Bar::kHelp], "?", m_help, m_hoverBar == Bar::kHelp, fonts::mono);
	drawStatus(g, m_bar.status(), status(), fonts::mono);
}

juce::String HardwareView::status() const
{
	if (m_held.anyLatched()) {
		const auto names = m_held.latchedNames([this](int key) {
			for (const auto &k : m_keys)
				if (k.key == key)
					return k.label;
			return juce::String();
		});
		return lemus::panel::heldStatus(names);
	}
	if (m_service)
		return "SERVICE: SET UP clips a test point across. Drag a trimmer to turn it";
	if (!m_proc.romLoaded())
		return lemus::panel::voiceModeStatus("OS ROM", true);
	if (!m_proc.powered())
		return "POWER OFF";
	if (m_display.segment >= 0)
		return "SEGMENT " + juce::String(m_display.segment / 6 + 1) + juce::String(m_display.segment % 6 + 1) + "   " + juce::String(m_display.bpm, 1) + " BPM";
	if (m_display.midiMode && !m_proc.patterns())
		return "MIDI mode: the host's MIDI goes into the unit's MIDI IN (ENTER leaves it)";
	if (m_proc.synced() && !m_proc.patterns())
		return "SYNC: the host's transport clocks CLK/CASS IN (EXTERNAL CLOCK, then RUN/STOP)";
	juce::StringArray on; // the channel jacks the host has on
	for (int j = 0; j < kJacks; ++j)
		if (m_proc.outputOn(j))
			on.add(DrumulatorProcessor::kJackNames[j]);
	if (!on.isEmpty())
		return "Outputs on: " + on.joinIntoString(" ") + " (and every sound in MIX OUT)";
	return {};
}

void HardwareView::drawTip(juce::Graphics &g)
{
	using namespace lemus::panel;
	const auto within = getLocalBounds().toFloat();
	if (m_hoverBar != -1) {
		drawBarTip(g, m_bar, m_hoverBar, within, fonts::mono);
		return;
	}
	if (m_service) {
		const int i = m_dragService >= 0 ? m_dragService : m_hoverService;
		if (i >= 0) {
			const auto items = serviceItems();
			const auto &it = items[size_t(i)];
			if (it.param != nullptr || it.jumper >= 0) {
				const auto text = it.param != nullptr ? it.param->getName(40) + "  " + it.param->getCurrentValueAsText()
				                                      : it.label + (m_proc.oscJumper(it.jumper) ? "  jumpered" : "  open");
				drawTooltip(g, text, {it.r.getCentreX(), it.r.getBottom() + 6}, within, fonts::mono);
			}
		}
		return;
	}
	if (m_rear) {
		auto at = [this](juce::Point<float> mm) { return juce::Point<float>(m_rearX + mm.x * m_rearScale, m_rearTop + mm.y * m_rearScale); };
		if (m_hoverPower) {
			drawTooltip(g, m_proc.powered() ? "POWER  on" : "POWER  off", at({m_powerRear.getCentreX(), m_powerRear.getBottom() + 3}), within, fonts::mono);
		} else if (m_hoverJack >= 0) {
			// the jack and the plugin output it is: on, or off in the DAW
			const auto &oj = m_outJacks[size_t(m_hoverJack)];
			juce::String text = "MIX OUT  main output";
			if (oj.jack >= 0) {
				const juce::String out = DrumulatorProcessor::kJackNames[oj.jack];
				text = oj.label + "  output" + (out == oj.label ? juce::String() : " " + out) + (m_proc.outputOn(oj.jack) ? ": on" : ": off in the DAW");
			}
			drawTooltip(g, text, at(oj.c.translated(0, 9)), within, fonts::mono);
		}
		return;
	}
	if (m_hoverKnob >= 0 || m_dragKnob >= 0) {
		const auto &k = m_knobs[size_t(m_dragKnob >= 0 ? m_dragKnob : m_hoverKnob)];
		const auto c = view(k.c);
		drawTooltip(g, k.param != nullptr ? k.param->getName(40) + "  " + k.param->getCurrentValueAsText() : k.label, {c.x, c.y + k.d / 2 * kPxPerMm + 22}, within, fonts::mono);
	} else if (m_hoverSlider || m_dragSlider) {
		const auto cap = view(sliderCap());
		drawTooltip(g, m_slider->getName(40) + "  " + m_slider->getCurrentValueAsText(), {cap.getCentreX() + 50, cap.getBottom() + 6}, within, fonts::mono);
	} else if (m_hoverKey >= 0) {
		const auto &k = m_keys[size_t(m_hoverKey)];
		const auto r = view(k.hit());
		drawTooltip(g, k.label, {r.getCentreX(), r.getBottom() + 4}, within, fonts::mono);
	}
}

// ---------------------------------------------------------------------------- the mouse

int HardwareView::keyAt(juce::Point<float> mm) const
{
	for (int i = 0; i < int(m_keys.size()); ++i)
		if (m_keys[size_t(i)].hit().expanded(0.8f).contains(mm))
			return i;
	return -1;
}

int HardwareView::knobAt(juce::Point<float> mm) const
{
	for (int i = 0; i < int(m_knobs.size()); ++i)
		if (mm.getDistanceFrom(m_knobs[size_t(i)].c) <= m_knobs[size_t(i)].d / 2 + 1)
			return i;
	return -1;
}

bool HardwareView::sliderAt(juce::Point<float> mm) const
{
	const auto &s = m_panel["slider"];
	const float x = float(double(s["slotX"]));
	return sliderCap().expanded(1).contains(mm) ||
	       (std::abs(mm.x - x) < 4 && mm.y > float(double(s["slotTop"])) && mm.y < float(double(s["slotBottom"])));
}

void HardwareView::hoverForTests(const juce::String &id)
{
	m_hoverKey = m_hoverKnob = -1;
	m_hoverSlider = id == "slider";
	for (int i = 0; i < int(m_keys.size()); ++i)
		if (m_keys[size_t(i)].id == id)
			m_hoverKey = i;
	for (int i = 0; i < int(m_knobs.size()); ++i)
		if (m_knobs[size_t(i)].id == id)
			m_hoverKnob = i;
	repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
	m_mouse = e.position;
	const int bar = m_bar.hit(e.position);
	const auto mm = toMm(e.position);
	const bool onPanel = e.position.y < float(kPanelHeight) && !m_help;
	const auto hover = [this] { return std::make_tuple(m_hoverBar, m_hoverService, m_hoverChip, m_hoverKey, m_hoverKnob, m_hoverSlider, m_hoverJack, m_hoverPower); };
	const auto before = hover();
	m_hoverBar = bar;
	m_hoverService = m_service && onPanel ? serviceAt(e.position) : -1;
	m_hoverChip = m_service && onPanel && m_hoverService < 0 ? boardChipAt(e.position) : -1;
	const bool top = !m_rear && !m_service;
	m_hoverKey = onPanel && top ? keyAt(mm) : -1;
	m_hoverKnob = onPanel && top && m_hoverKey < 0 ? knobAt(mm) : -1;
	m_hoverSlider = onPanel && top && m_hoverKey < 0 && m_hoverKnob < 0 && sliderAt(mm);
	m_hoverJack = onPanel && m_rear ? outJackAt(e.position) : -1;
	m_hoverPower = onPanel && m_rear && m_powerRear.expanded(2).contains(toRearMm(e.position));
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverBar = m_hoverKey = m_hoverKnob = -1;
	m_hoverSlider = false;
	repaint();
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	if (m_help) {
		m_help = false;
		repaint();
		return;
	}
	const int bar = m_bar.hit(e.position);
	if (bar != -1) {
		if (bar >= 0 && bar == m_barSync) {
			m_syncList.open(*this, m_bar[m_barSync],
			                lemus::panel::syncLines(m_sync, m_patterns, lemus::panel::syncOf(m_proc.synced(), m_proc.patterns()), DrumulatorProcessor::standaloneApp(), m_proc.romLoaded()), fonts::mono);
		} else if (bar == m_barRear) {
			m_rear = !m_rear;
			m_service = false;
		} else if (bar == m_barService) {
			m_service = !m_service;
			m_rear = false;
		}
		else if (bar == lemus::panel::Bar::kHelp)
			m_help = true;
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (m_service) {
		const int i = serviceAt(e.position);
		if (i >= 0) {
			const auto items = serviceItems();
			const auto &it = items[size_t(i)];
			if (it.param != nullptr) {
				// a trimmer: dragged along its track
				m_dragService = i;
				m_dragStart = it.knob ? e.position.y : e.position.x;
				m_dragValue = it.param->getValue();
				it.param->beginChangeGesture();
			} else {
				serviceAction(it);
			}
		}
		repaint();
		return;
	}
	if (m_rear) {
		if (m_powerRear.expanded(2).contains(toRearMm(e.position)))
			m_proc.setPowered(!m_proc.powered());
		repaint();
		return;
	}
	if (const int k = keyAt(mm); k >= 0) {
		if (m_held.mouseDown(m_keys[size_t(k)].key, e.mods))
			m_mouseKey = m_keys[size_t(k)].key;
		repaint();
		return;
	}
	if (const int k = knobAt(mm); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		m_dragKnob = k;
		m_dragStart = e.position.y;
		m_dragValue = m_knobs[size_t(k)].param->getValue();
		m_knobs[size_t(k)].param->beginChangeGesture();
		return;
	}
	if (sliderAt(mm) && m_slider != nullptr) {
		m_dragSlider = true;
		m_dragStart = e.position.y;
		m_dragValue = m_slider->getValue();
		m_slider->beginChangeGesture();
		// a click on the slot away from the cap moves it there
		if (!sliderCap().contains(mm)) {
			const auto &s = m_panel["slider"];
			const float lo = float(double(s["travel"][0])), hi = float(double(s["travel"][1]));
			m_dragValue = juce::jlimit(0.0f, 1.0f, (hi - mm.y) / (hi - lo));
			m_slider->setValueNotifyingHost(m_dragValue);
		}
	}
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	m_mouse = e.position;
	const float fine = e.mods.isShiftDown() ? 0.1f : 1.0f;
	if (m_dragService >= 0) {
		const auto items = serviceItems();
		const auto &it = items[size_t(m_dragService)];
		if (auto *p = it.param)
			p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, m_dragValue + (it.knob ? (m_dragStart - e.position.y) / 200.0f
			                                                                          : (e.position.x - m_dragStart) / (it.r.getWidth() - 20)) * fine));
		repaint();
		return;
	}
	if (m_dragKnob >= 0) {
		auto *p = m_knobs[size_t(m_dragKnob)].param;
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / 200.0f * fine));
		repaint();
	} else if (m_dragSlider) {
		const auto &s = m_panel["slider"];
		const float travel = (float(double(s["travel"][1])) - float(double(s["travel"][0]))) * kPxPerMm;
		m_slider->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / travel * fine));
		repaint();
	}
}

void HardwareView::mouseUp(const juce::MouseEvent &)
{
	if (m_dragService >= 0) {
		const auto items = serviceItems();
		if (auto *p = items[size_t(m_dragService)].param)
			p->endChangeGesture();
		m_dragService = -1;
	}
	if (m_mouseKey >= 0) {
		m_held.mouseUp(m_mouseKey);
		m_mouseKey = -1;
	}
	if (m_dragKnob >= 0) {
		m_knobs[size_t(m_dragKnob)].param->endChangeGesture();
		m_dragKnob = -1;
	}
	if (m_dragSlider) {
		m_slider->endChangeGesture();
		m_dragSlider = false;
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	if (m_service) {
		const int i = serviceAt(e.position);
		if (i >= 0)
			if (auto *p = serviceItems()[size_t(i)].param)
				p->setValueNotifyingHost(p->getDefaultValue());
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (m_rear || e.position.y >= float(kPanelHeight))
		return;
	if (const int k = knobAt(mm); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		auto *p = m_knobs[size_t(k)].param;
		p->setValueNotifyingHost(p->getDefaultValue());
	} else if (sliderAt(mm) && m_slider != nullptr)
		m_slider->setValueNotifyingHost(m_slider->getDefaultValue());
	repaint();
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	if (m_service) {
		const int i = serviceAt(e.position);
		if (i >= 0)
			if (auto *p = serviceItems()[size_t(i)].param) {
				const float step = (e.mods.isShiftDown() ? 0.001f : 0.01f) * (w.deltaY > 0 ? 1.0f : w.deltaY < 0 ? -1.0f : 0.0f);
				p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + step));
			}
		repaint();
		return;
	}
	const auto mm = toMm(e.position);
	if (m_rear)
		return;
	juce::RangedAudioParameter *p = nullptr;
	if (const int k = knobAt(mm); k >= 0)
		p = m_knobs[size_t(k)].param;
	else if (sliderAt(mm))
		p = m_slider;
	if (p == nullptr)
		return;
	const float step = (e.mods.isShiftDown() ? 0.002f : 0.02f) * (w.deltaY > 0 ? 1.0f : w.deltaY < 0 ? -1.0f : 0.0f);
	p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + step));
	repaint();
}

// ---------------------------------------------------------------------------- the computer keys

int HardwareView::keyForChar(juce::juce_wchar c)
{
	switch (c) {
	case 'z': return kPlayA;
	case 'x': return kPlayB;
	case 'c': return kPlayC;
	case 'v': return kPlayD;
	case 'b': return kRunStop;
	case '1': return kClaveBass;
	case '2': return kCowSnare;
	case '3': return kClapRim;
	case '4': return kHhoHiTom;
	case '5': return kHhcMidTom;
	case '6': return kRideLoTom;
	case '7': return kLoadMetTrig;
	case '8': return kSaveMem;
	case 'q': return kSelectAuto;
	case 'w': return kRepeatSwing;
	case 'e': return kEndCopy;
	case 'r': return kMeasLength;
	case 't': return kSegLength;
	case 'y': return kInsertErase;
	case 'u': return kDeleteRecord;
	case 'i': return kEnter;
	case 'a': return kSongSegment;
	case 's': return kPercDrums;
	case 'j': return kTempo;
	case 'k': return kAccent;
	case 'l': return kLevel;
	case 'o': return kCassette;
	case 'p': return kExtClock;
	default: return -1;
	}
}

std::vector<juce::String> HardwareView::helpLines()
{
	return {"Z X C V: PLAY A B C D        B: RUN/STOP (and Space in the standalone app)",
	        "1-8: the sound keys 1-8 (BASS/CLAVE .. SAVE/MEM)",
	        "Q W E R T Y U I: SELECT, REPEAT, END, <, >, INSERT, DELETE, ENTER (Return: ENTER too)",
	        "A: SONG/SEGMENT   S: PERC./DRUMS   J K L: TEMPO, ACCENT, LEVEL   O: CASSETTE   P: EXTERNAL CLOCK",
	        "Up/Down: the slider (shift: fine)",
	        "SYNC: PATTERN: MIDI notes 24 (C1) to 59 (B3) play segments 11-16, 21-26 and on to 66 for as long as they're held.",
	        "Otherwise MIDI notes play the sounds as the unit's own MIDI mode does: 36 bass, 37 rim, 38/40 snare, 39 claps,",
	        "  41/43 low tom, 42/44 closed and 46 open hi-hat, 45/47 mid tom, 48/50 hi tom, 49/51 cymbal,",
	        "  56 cowbell, 59 clave and 60 the metronome, at a level of the velocity / 8."};
}

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	using namespace lemus::panel;
	switch (commonKey(k)) {
	case Common::Help:
		m_help = !m_help;
		repaint();
		return true;
	case Common::Escape:
		m_help = false;
		m_held.releaseAll(true);
		repaint();
		return true;
	case Common::None: break;
	}
	if (spaceIsOurs(k)) {
		m_held.keyDown(k.getKeyCode(), kRunStop);
		return true;
	}
	if (k.getKeyCode() == juce::KeyPress::returnKey) {
		m_held.keyDown(k.getKeyCode(), kEnter);
		return true;
	}
	if (k.getKeyCode() == juce::KeyPress::upKey || k.getKeyCode() == juce::KeyPress::downKey) {
		if (m_slider != nullptr) {
			const float step = (k.getModifiers().isShiftDown() ? 0.005f : 0.05f) * (k.getKeyCode() == juce::KeyPress::upKey ? 1.0f : -1.0f);
			m_slider->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, m_slider->getValue() + step));
		}
		return true;
	}
	const int key = keyForChar(usKey(k));
	if (key >= 0) {
		m_held.keyDown(k.getKeyCode(), key);
		return true;
	}
	return false;
}

bool HardwareView::keyStateChanged(bool)
{
	return m_held.keysChanged();
}

void HardwareView::focusLost(FocusChangeType)
{
	m_held.focusLost();
}

} // namespace drumulator
