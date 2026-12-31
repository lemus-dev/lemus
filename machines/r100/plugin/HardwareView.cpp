#include "HardwareView.h"
#include "PanelDraw.h"

#include <cmath>
#include <cstring>
#include <tuple>

namespace r100 {

using namespace draw;

namespace {

constexpr const char *kKitNames[R100Processor::kKits] = {"stock", "electronic", "jazz/fusion"};

constexpr float kPx = HardwareView::kPxPerMm;
int panelWidthPx() { return juce::roundToInt(num(panel()["size"][0], 436.0f) * kPx); }
int panelHeightPx() { return juce::roundToInt(num(panel()["size"][1], 251.0f) * kPx); }

// The LEDs by their id in docs/panel.json: the CPU port pin each is driven from (docs/firmware.md,
// "LEDs"); port 4 is the 4300h latch. INST. SELECT's three go top to bottom with the pad rows' groups;
// ERASE/NOTE's two are NOTE SELECT's, the upper (plain) labels then the triplets. SAVE/LOAD isn't
// traced: it stays dark.
struct LedPin {
	const char *name;
	int port, bit;
};
constexpr LedPin kLedPins[] = {
	{"PATTERN", 1, 3},        {"SONG", 1, 2},           {"CHAIN", 1, 1},          {"FUNCTION", 1, 0},
	{"LEVEL", 1, 4},          {"SENS.", 1, 5},          {"TUNE", 1, 6},           {"PAN.", 1, 7},
	{"INST. SELECT 1", 2, 3}, {"INST. SELECT 2", 2, 4}, {"INST. SELECT 3", 2, 5}, {"ERASE/NOTE 1", 2, 6},
	{"ERASE/NOTE 2", 2, 7},   {"PLAY BACK", 2, 2},      {"REC.", 2, 1},           {"TEMPO", 4, 7},
};

// The computer keys (as on a US keyboard): the pads along Z .. comma; the rockers' upper halves on
// Q .. I and lower halves on A .. K, as the eight stand; the keypad on the digits; the rest by name.
struct ComputerKey {
	juce::juce_wchar c;
	int key; // r100::Key, or kPadBase + pad
};
const std::vector<ComputerKey> &computerKeys()
{
	constexpr int P = R100Processor::kPadBase;
	static const std::vector<ComputerKey> keys = {
		{'z', P + 0}, {'x', P + 1}, {'c', P + 2}, {'v', P + 3}, {'b', P + 4}, {'n', P + 5}, {'m', P + 6}, {',', P + 7},
		{'q', kCmd1Up}, {'w', kCmd2Up}, {'e', kCmd3Up}, {'r', kCmd4Up}, {'t', kCmd5Up}, {'y', kCmd6Up}, {'u', kCmd7Up}, {'i', kCmd8Up},
		{'a', kCmd1Down}, {'s', kCmd2Down}, {'d', kCmd3Down}, {'f', kCmd4Down}, {'g', kCmd5Down}, {'h', kCmd6Down}, {'j', kCmd7Down}, {'k', kCmd8Down},
		{'0', kNum0}, {'1', kNum1}, {'2', kNum2}, {'3', kNum3}, {'4', kNum4}, {'5', kNum5}, {'6', kNum6}, {'7', kNum7}, {'8', kNum8}, {'9', kNum9},
		{'-', kDec}, {'=', kInc},
		{'o', kGroup}, {'p', kMulti}, {'l', kInst}, {'.', kErase}, {';', kTempo}, {'\'', kTiming}, {'/', kTap}};
	return keys;
}

juce::String keyName(juce::juce_wchar c)
{
	switch (c) {
	case ',': return "comma";
	case '.': return "period";
	case '/': return "slash";
	case ';': return "semicolon";
	case '\'': return "quote";
	case '-': return "minus";
	case '=': return "equals";
	default: return juce::String::charToString(juce::CharacterFunctions::toUpperCase(c));
	}
}

// A pad's two contacts in the sensor rows: the first (KS) and the second (KT), which the firmware
// reads as the hit.
int padFirstKey(int pad) { return (pad / 4) * 8 + pad % 4; }
int padKey(int pad) { return padFirstKey(pad) + 4; }

} // namespace

std::vector<lemus::ArtworkPlace> artworkPlaces()
{
	std::vector<lemus::ArtworkPlace> places;
	for (const auto &l : listOf(panel()["logos"])) {
		const auto box = boxOf(l["box"]);
		if (l["place"].toString() == "name")
			places.push_back({"name", "r100", "R-100 logo", box.getWidth(), box.getHeight()});
		else
			places.push_back({"maker", "kawai", "Kawai logo", box.getWidth(), box.getHeight()});
	}
	return places;
}

HardwareView::HardwareView(R100Processor &p)
	: m_proc(p), m_width(panelWidthPx()), m_panelHeight(panelHeightPx()), m_bar(panelWidthPx(), panelHeightPx(), kBarHeight)
{
	for (const auto &k : listOf(panel()["keys"])) {
		Control c;
		c.key = int(k["key"]);
		c.name = k["name"].toString();
		for (const auto &l : listOf(k["legend"]))
			c.legend.add(l.toString());
		c.box = c.body = boxOf(k["box"]);
		m_controls.push_back(c);
	}
	for (const auto &r : listOf(panel()["rockers"])) {
		const int n = int(r["n"]);
		if (n < 1 || n > 8)
			continue;
		const auto body = boxOf(r["box"]);
		const int down = n <= 4 ? kCmd1Down + (n - 1) : kCmd5Down + (n - 5);
		for (const bool upper : {true, false}) {
			Control c;
			c.key = upper ? down + 4 : down;
			c.rocker = n;
			c.upper = upper;
			c.name = "COMMAND SELECT " + juce::String(n) + (upper ? " (upper)" : " (lower)");
			c.body = body;
			c.box = upper ? body.withHeight(body.getHeight() / 2) : body.withTrimmedTop(body.getHeight() / 2);
			m_controls.push_back(c);
		}
	}
	static const char *kPadNames[kPads] = {"BD", "SD", "TOM HI", "TOM MID", "TOM LO", "HH", "RIDE", "CRASH"};
	for (const auto &pd : listOf(panel()["pads"])) {
		Control c;
		c.pad = juce::jlimit(0, kPads - 1, int(pd["pad"]));
		c.name = juce::String("PAD ") + juce::String(c.pad + 1) + " (" + kPadNames[c.pad] + ")";
		c.box = c.body = boxOf(pd["box"]);
		m_controls.push_back(c);
	}
	for (const auto &l : listOf(panel()["leds"])) {
		Led led;
		led.name = l["led"].toString();
		led.c = pointOf(l["c"]);
		led.green = l["colour"].toString() == "green";
		for (const auto &pin : kLedPins)
			if (led.name.equalsIgnoreCase(pin.name)) {
				led.port = pin.port;
				led.bit = pin.bit;
			}
		m_leds.push_back(led);
	}
	for (const auto &k : listOf(panel()["knobs"])) {
		Knob knob;
		knob.id = k["id"].toString();
		knob.name = k["name"].toString();
		knob.c = pointOf(k["c"]);
		knob.d = num(k["d"], 10.0f);
		knob.param = p.params().getParameter(knob.id == "metronome" ? R100Processor::kMetronomeId : R100Processor::kVolumeId);
		m_knobs.push_back(knob);
	}
	for (const auto &j : listOf(panel()["rear"]["jacks"])) {
		Jack jack;
		jack.name = j["name"].toString();
		jack.kind = j["kind"].toString();
		if (j.hasProperty("c")) {
			jack.x = num(j["c"][0]);
			jack.y = num(j["c"][1]);
		} else if (j.hasProperty("box")) {
			jack.box = boxOf(j["box"]);
			jack.opening = boxOf(j["opening"]);
			jack.x = jack.box.getCentreX();
			jack.y = jack.box.getCentreY();
		} else {
			continue;
		}
		jack.d = num(j["d"]);
		jack.power = jack.kind == "power";
		// the plugin's outputs: the stereo pair, OUTPUTS 1-8
		if (jack.name == "L(MONO)")
			jack.out = 0;
		else if (jack.name == "R")
			jack.out = 1;
		else if (jack.name.containsOnly("12345678") && jack.name.length() == 1)
			jack.out = 1 + jack.name.getIntValue();
		jack.metronome = jack.name == "METRO.";
		m_jacks.push_back(jack);
	}
	for (const auto &mark : p.artwork().marks())
		m_logos[mark.id] = mark;
	m_kit = p.params().getParameter(R100Processor::kKitId);
	m_held.reset(m_controls.size(), [this](int i, bool down) {
		const auto &c = m_controls[size_t(i)];
		if (c.pad >= 0)
			m_proc.setKey(R100Processor::kPadBase + c.pad, down, m_soft ? 0.35f : 1.0f);
		else
			m_proc.setKey(c.key, down);
	});
	// (the app has no transport to follow: the unit takes MIDI clock from the MIDI input there)
	m_barSync = m_bar.add(lemus::panel::Bar::kSyncList, lemus::panel::syncTip("the R-100", "MIDI sync, run from the DAW's transport", R100Processor::standaloneApp()));
	m_barRear = m_bar.add(lemus::panel::Bar::kRear, "The rear panel: POWER, the jacks and their cables");
	m_barService = m_bar.add(lemus::panel::Bar::kService, "The main board: change the sound ROM");
	setSize(m_width, m_panelHeight + kBarHeight);
	setWantsKeyboardFocus(true);
	setOpaque(true);
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	stopTimer();
	m_held.releaseAll(true);
}

juce::Colour HardwareView::colour(const juce::String &name) const
{
	const auto v = panel()["colours"][juce::Identifier(name)];
	return v.isVoid() ? juce::Colours::magenta : hex(v.toString());
}

bool HardwareView::ledOn(const Led &l) const
{
	return l.port >= 0 && m_display.on && ((m_display.ports[l.port] >> l.bit) & 1) != 0;
}

bool HardwareView::downIn(const R100Processor::Display &d, const Control &c)
{
	if (c.pad >= 0)
		return d.keys[size_t(padKey(c.pad))];
	return c.key >= 0 && c.key < kKeyCount && d.keys[size_t(c.key)];
}

void HardwareView::timerCallback()
{
	// Repaint only what changed, so an open window at rest draws nothing: the LCD, an LED, a key, a
	// knob the host moved and the bar on their own; the whole panel when POWER or the ROM changes.
	const auto d = m_proc.display();
	const bool power = m_proc.powered(), rom = m_proc.romLoaded();
	const auto sync = lemus::panel::syncOf(m_proc.synced(), m_proc.patterns());
	int outs = m_proc.metronomeCable() ? 1 : 0;
	for (int k = 1; k <= R100Processor::kMetroOut; ++k)
		outs |= m_proc.outputOn(k) ? 1 << k : 0;
	const int kit = m_proc.kit();
	const bool all = !m_shownAny || power != m_shownPower || rom != m_shownRom || kit != m_shownKit || (m_rear && outs != m_shownOuts);
	const bool lcd = d.on != m_display.on || std::memcmp(d.dots, m_display.dots, sizeof d.dots) != 0;
	const bool bar = sync != m_shownSync || d.pattern != m_display.pattern || std::lround(d.bpm * 10) != std::lround(m_display.bpm * 10);
	std::vector<juce::Rectangle<int>> areas;
	if (onFront()) {
		const float ld = num(panel()["led"]["d"], 3.0f);
		for (const auto &led : m_leds)
			if (led.port >= 0 && (((d.ports[led.port] ^ m_display.ports[led.port]) >> led.bit) & 1) != 0)
				areas.push_back(toView(juce::Rectangle<float>(ld, ld).withCentre(led.c)).expanded(4.0f).getSmallestIntegerContainer());
		for (const auto &c : m_controls)
			if (downIn(m_display, c) != downIn(d, c))
				areas.push_back(toView(c.body).expanded(3.0f).getSmallestIntegerContainer());
		m_shownKnobs.resize(m_knobs.size(), -1.0f);
		for (size_t i = 0; i < m_knobs.size(); ++i) {
			const float v = m_knobs[i].param != nullptr ? m_knobs[i].param->getValue() : 0.5f;
			if (v != m_shownKnobs[i]) {
				m_shownKnobs[i] = v;
				areas.push_back(toView(juce::Rectangle<float>(m_knobs[i].d, m_knobs[i].d).withCentre(m_knobs[i].c)).expanded(4.0f).getSmallestIntegerContainer());
			}
		}
	}
	m_display = d;
	m_shownAny = true;
	m_shownPower = power;
	m_shownRom = rom;
	m_shownSync = sync;
	m_shownKit = kit;
	m_shownOuts = outs;
	if (all) {
		repaint();
		return;
	}
	if (lcd && onFront())
		repaint(toView(boxOf(panel()["lcd"]["opening"])).expanded(2.0f).getSmallestIntegerContainer());
	for (const auto &r : areas)
		repaint(r);
	if (bar)
		repaint(getLocalBounds().withTrimmedTop(getHeight() - kBarHeight));
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_rear)
		paintRear(g);
	else if (m_service)
		paintService(g);
	else
		paintFront(g);
	drawBar(g);
	if (m_help)
		lemus::panel::drawHelp(g, getLocalBounds().toFloat().withHeight(float(m_panelHeight)), "R-100", lemus::panel::byPlace(helpLines()), barMono());
	else
		drawTip(g);
}

// The front's still parts: the case, its print, the window, the slot, the brand marks.
void HardwareView::drawFrontStill(juce::Graphics &g) const
{
	const auto &v = panel();
	g.fillAll(colour("case"));
	g.addTransform(juce::AffineTransform::scale(kPx));
	const float width = num(v["size"][0]), bend = num(v["faces"][1]["y"][1]), lip = num(v["faces"][3]["y"][0]), height = num(v["size"][1]);
	juce::Path all;
	all.addRectangle(0, 0, width, lip);
	paintSpeckle(g, all, colour("case"));
	// the bend between the level rear section and the slope, the leaning rear face, the front lip
	g.setColour(juce::Colour(0x30ffffff));
	g.fillRect(0.0f, bend, width, 0.3f);
	g.setColour(juce::Colour(0x48000000));
	g.fillRect(0.0f, 0.0f, width, num(v["faces"][0]["y"][1]));
	g.setColour(colour("lip"));
	g.fillRect(0.0f, lip, width, height - lip);
	g.setColour(juce::Colour(0xff26272a));
	g.fillRect(0.0f, lip, width, 0.5f);

	// the smoked window, let into the case
	const auto win = boxOf(v["window"]);
	g.setColour(juce::Colour(0xff0b0b0c));
	g.fillRoundedRectangle(win.expanded(0.45f), 0.7f);
	g.setColour(colour("window"));
	g.fillRoundedRectangle(win, 0.5f);
	g.setColour(juce::Colour(0x1cffffff));
	g.drawRoundedRectangle(win.reduced(0.25f), 0.4f, 0.25f);

	// the cartridge slot: a frame sloping down to the dark opening
	const auto slot = boxOf(v["cart_slot"]), hole = slot.reduced(2.0f, 1.8f);
	g.setColour(juce::Colour(0xff0d0d0e));
	g.fillRect(slot);
	auto side = [&](juce::Point<float> a, juce::Point<float> b, juce::Point<float> c, juce::Point<float> d, juce::Colour colour_) {
		juce::Path p;
		p.addQuadrilateral(a.x, a.y, b.x, b.y, c.x, c.y, d.x, d.y);
		g.setColour(colour_);
		g.fillPath(p);
	};
	const auto edge = colour("slot_edge");
	side(slot.getTopLeft(), slot.getTopRight(), hole.getTopRight(), hole.getTopLeft(), juce::Colour(0xff0f0f11));
	side(slot.getTopLeft(), hole.getTopLeft(), hole.getBottomLeft(), slot.getBottomLeft(), edge);
	side(slot.getTopRight(), hole.getTopRight(), hole.getBottomRight(), slot.getBottomRight(), edge.darker(0.6f));
	side(slot.getBottomLeft(), hole.getBottomLeft(), hole.getBottomRight(), slot.getBottomRight(), edge.darker(0.25f));
	g.setColour(colour("slot"));
	g.fillRect(hole);
	g.setColour(juce::Colour(0xff0a0a0b));
	g.fillRect(hole.withHeight(0.9f));
	g.drawRect(hole, 0.35f);

	g.setColour(colour("strip"));
	g.fillRect(boxOf(v["strip"]));
	for (const auto &l : listOf(v["lines"])) {
		const auto c = l[5].toString();
		g.setColour(c == "legend" ? colour(c).withAlpha(0.8f) : colour(c));
		g.fillRect(num(l[0]), num(l[1]) - num(l[4]) / 2, num(l[2]) - num(l[0]), num(l[4]));
	}
	for (const auto &t : listOf(v["print"])) {
		const auto box = boxOf(t["box"]);
		const bool left = t["align"].toString() == "left", bold = t["group"].toString() == "section" || t["group"].toString() == "window";
		print(g, (t.hasProperty("glyphs") ? t["glyphs"] : t["text"]).toString(), left ? box.getX() : box.getCentreX(), box.getBottom(), box.getHeight(), box.getWidth(),
		      colour(t["colour"].toString()), bold ? Weight::Bold : Weight::Medium, left ? 0 : 1);
	}
	for (const auto &n : listOf(v["note_symbols"]))
		drawNoteSymbol(g, n["symbol"].toString(), boxOf(n["box"]), colour(n["colour"].toString()));
	// the brand marks: the user's artwork, each in its measured box
	for (const auto &l : listOf(v["logos"])) {
		const auto it = m_logos.find(l["place"].toString() == "name" ? "r100" : "kawai");
		if (it != m_logos.end() && it->second.picture != nullptr)
			it->second.picture->drawWithin(g, boxOf(l["box"]));
	}
}

void HardwareView::paintFront(juce::Graphics &g)
{
	const auto &v = panel();
	m_frontStill.paint(g, {0, 0, m_width, m_panelHeight}, [this](juce::Graphics &ig) { drawFrontStill(ig); });
	drawLcd(g);
	// the LEDs: red when lit, each in its hole
	const float ld = num(v["led"]["d"], 3.0f);
	const auto redOn = hex(v["led"]["on"].toString()), redOff = hex(v["led"]["off"].toString());
	// PLAY BACK's green lens; no photo shows it lit, so its lit colour is a plain green LED's
	const auto greenOff = v["led"]["off_green"].isString() ? hex(v["led"]["off_green"].toString()) : redOff;
	const auto greenOn = v["led"]["on_green"].isString() ? hex(v["led"]["on_green"].toString()) : juce::Colour(0xff5cff6a);
	for (const auto &led : m_leds) {
		const auto r = toView(juce::Rectangle<float>(ld, ld).withCentre(led.c));
		const bool lit = ledOn(led);
		const auto on = led.green ? greenOn : redOn, off = led.green ? greenOff : redOff;
		if (lit) {
			g.setColour(on.withAlpha(0.3f));
			g.fillEllipse(r.expanded(r.getWidth() * 0.4f));
		}
		g.setColour(juce::Colour(0xff0a0a0b));
		g.fillEllipse(r.expanded(0.35f * kPx));
		g.setColour(lit ? on : off);
		g.fillEllipse(r);
		g.setColour(juce::Colours::white.withAlpha(lit ? 0.45f : 0.14f));
		g.fillEllipse(r.reduced(r.getWidth() * 0.3f).translated(-r.getWidth() * 0.12f, -r.getHeight() * 0.12f));
	}
	for (size_t i = 0; i < m_controls.size(); ++i)
		drawControl(g, i);
	for (size_t i = 0; i < m_knobs.size(); ++i)
		drawKnob(g, m_knobs[i], int(i) == m_hoverKnob || int(i) == m_dragKnob);
}

// A moulded key in its opening: a flat face with soft edges, lit along the top and left (tilt: a
// rocker's, -1 its upper half pressed, 1 its lower).
static void drawKey(juce::Graphics &g, juce::Rectangle<float> mm, juce::Colour face, float bevel, float round, bool down, int tilt)
{
	const juce::Graphics::ScopedSaveState keep(g);
	g.addTransform(juce::AffineTransform::scale(kPx));
	g.setColour(juce::Colour(0xff070708));
	g.fillRoundedRectangle(mm.expanded(0.55f), round + 0.4f);
	const auto r = down ? mm.reduced(0.3f) : mm;
	const float dim = down ? 0.16f : 0.0f;
	juce::Path body;
	body.addRoundedRectangle(r, round);
	g.setColour(face.darker(0.55f + dim));
	g.fillPath(body);
	g.reduceClipRegion(body);
	g.setColour(face.brighter(down ? 0.05f : 0.3f));
	juce::Path lit;
	lit.addTriangle(r.getX(), r.getY(), r.getRight(), r.getY(), r.getX(), r.getBottom());
	g.fillPath(lit);
	const auto top = r.reduced(bevel);
	juce::ColourGradient shade(face.brighter(0.07f).darker(dim), top.getX(), top.getY(), face.darker(0.08f + dim), top.getX(), top.getBottom(), false);
	if (tilt != 0)
		shade = juce::ColourGradient(face.darker(tilt < 0 ? 0.4f : 0.0f).brighter(tilt < 0 ? 0.0f : 0.14f), top.getX(), top.getY(),
		                             face.darker(tilt < 0 ? 0.0f : 0.4f).brighter(tilt < 0 ? 0.14f : 0.0f), top.getX(), top.getBottom(), false);
	g.setGradientFill(shade);
	g.fillRoundedRectangle(top, juce::jmax(0.2f, round - bevel * 0.5f));
}

void HardwareView::drawControl(juce::Graphics &g, size_t i)
{
	const auto &c = m_controls[i];
	const bool down = controlDown(c);
	auto ring = [&](juce::Rectangle<float> mm, float round) {
		g.setColour(lemus::panel::col::accent.withAlpha(0.6f));
		g.drawRoundedRectangle(toView(mm).reduced(0.5f), round * kPx, 1.6f);
	};
	if (c.rocker > 0) {
		// a rocker: drawn once, with its upper half's entry; tilted toward the half pressed
		if (!c.upper)
			return;
		drawKey(g, c.body, colour("rocker"), 0.45f, 0.7f, false, down ? -1 : controlDown(m_controls[i + 1]) ? 1 : 0);
		if (m_hoverControl == int(i) || m_hoverControl == int(i + 1))
			ring(m_controls[size_t(m_hoverControl)].box, 0.7f);
		return;
	}
	const bool pad = c.pad >= 0, large = pad || c.key == kStart || c.key == kStop;
	drawKey(g, c.body, colour(pad ? "pad" : c.key == kStart ? "start" : c.key == kStop ? "stop" : "key"), large ? 0.75f : 0.45f, large ? 1.3f : 0.8f, down, 0);
	if (int(i) == m_hoverControl)
		ring(c.body, large ? 1.3f : 0.8f);
}

void HardwareView::drawKnob(juce::Graphics &g, const Knob &k, bool hover)
{
	const auto r = toView(juce::Rectangle<float>(k.d, k.d).withCentre(k.c));
	const float v = k.param != nullptr ? k.param->getValue() : 0.5f;
	// the printed scale round it (docs/panel.json: each tick's angle from twelve o'clock, its radii)
	for (const auto &kj : listOf(panel()["knobs"]))
		if (kj["id"].toString() == k.id)
			for (const auto &t : listOf(kj["scale"])) {
				const float ta = juce::degreesToRadians(num(t["angle"])), r0 = num(t["r"][0]), r1 = num(t["r"][1]);
				g.setColour(colour("legend"));
				g.drawLine((k.c.x + std::sin(ta) * r0) * kPx, (k.c.y - std::cos(ta) * r0) * kPx, (k.c.x + std::sin(ta) * r1) * kPx,
				           (k.c.y - std::cos(ta) * r1) * kPx, juce::jmax(1.0f, 0.45f * kPx));
			}
	// 300 degrees of travel, 0 at seven o'clock
	const float a = juce::degreesToRadians(-150.0f + 300.0f * v);
	g.setColour(juce::Colour(0xff040405));
	g.fillEllipse(r.expanded(1.5f));
	// its sides, then the flat top, a little lighter
	g.setColour(colour("knob").darker(0.25f));
	g.fillEllipse(r);
	const auto top = r.reduced(r.getWidth() * 0.07f);
	g.setGradientFill(juce::ColourGradient(colour("knob").brighter(0.34f), top.getX(), top.getY(), colour("knob").brighter(0.08f), top.getRight(), top.getBottom(), false));
	g.fillEllipse(top);
	g.setColour(colour("knob").brighter(0.5f));
	g.drawEllipse(top, 0.7f);
	const auto c = r.getCentre();
	const float len = r.getWidth() * 0.43f;
	g.setColour(colour("knob_mark"));
	g.drawLine(c.x + std::sin(a) * len * 0.35f, c.y - std::cos(a) * len * 0.35f, c.x + std::sin(a) * len, c.y - std::cos(a) * len, juce::jmax(1.2f, 0.5f * kPx));
	if (hover) {
		g.setColour(lemus::panel::col::accent.withAlpha(0.55f));
		g.drawEllipse(r.expanded(2.0f), 1.6f);
	}
}

// The note values printed under the pads (docs/panel.json "note_symbols"), in mm in their measured
// boxes: a slanted head and stem with 0-3 flags, or a rest; a triplet's has a 3 over an arc above it.
void HardwareView::drawNoteSymbol(juce::Graphics &g, const juce::String &symbol, juce::Rectangle<float> mm, juce::Colour c) const
{
	g.setColour(c);
	auto r = mm;
	if (symbol.startsWith("triplet")) {
		print(g, "3", mm.getCentreX(), mm.getY() + 1.75f, 1.75f, 1.45f, c, Weight::Medium);
		juce::Path arc;
		arc.startNewSubPath(mm.getX(), mm.getY() + 3.1f);
		arc.quadraticTo(mm.getCentreX(), mm.getY() + 1.6f, mm.getRight(), mm.getY() + 3.1f);
		g.strokePath(arc, juce::PathStrokeType(0.32f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		r = mm.withTrimmedTop(mm.getHeight() - 3.3f).withSizeKeepingCentre(mm.getWidth() * 0.66f, 3.3f);
	}
	const int flags = symbol.contains("thirty-second") ? 3 : symbol.contains("sixteenth") ? 2 : symbol.contains("eighth") ? 1 : 0;
	const juce::PathStrokeType fine(0.28f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
	const float cx = r.getCentreX(), top = r.getY(), foot = r.getBottom();
	juce::Path p;
	if (symbol.contains("note")) {
		const float stem = cx + 0.45f;
		juce::Path head;
		head.addEllipse(-0.72f, -0.5f, 1.44f, 1.0f);
		g.fillPath(head, juce::AffineTransform::rotation(-0.5f).translated(stem - 0.55f, foot - 0.55f));
		p.startNewSubPath(stem, foot - 0.7f);
		p.lineTo(stem + 0.18f, top);
		for (int f = 0; f < flags; ++f) {
			const float y = top + float(f) * 0.62f;
			p.startNewSubPath(stem + 0.17f, y);
			p.quadraticTo(stem + 0.35f, y + 0.6f, stem + 0.95f, y + 0.95f);
			p.quadraticTo(stem + 1.15f, y + 1.2f, stem + 0.8f, y + 1.6f);
		}
		g.strokePath(p, fine);
		return;
	}
	if (flags == 0) { // the quarter rest
		p.startNewSubPath(cx - 0.35f, top);
		p.lineTo(cx + 0.4f, top + 0.95f);
		p.quadraticTo(cx - 0.45f, top + 1.45f, cx + 0.45f, top + 2.25f);
		g.strokePath(p, juce::PathStrokeType(0.5f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
		p.clear();
		p.startNewSubPath(cx + 0.45f, top + 2.25f);
		p.quadraticTo(cx - 0.7f, top + 1.9f, cx - 0.05f, foot - 0.1f);
		g.strokePath(p, fine);
		return;
	}
	const float slope = 0.28f, x0 = cx + 0.65f; // a slanted stem, a dot and its curve for each flag
	const float h = 1.7f + 0.62f * float(flags - 1), y0 = top + (r.getHeight() - h) / 2 - 0.2f;
	p.startNewSubPath(x0, y0);
	p.lineTo(x0 - slope * h - 0.15f, y0 + h + 0.4f);
	for (int f = 0; f < flags; ++f) {
		const float y = y0 + 0.62f * float(f), x = x0 - slope * 0.62f * float(f);
		p.startNewSubPath(x, y);
		p.quadraticTo(x - 0.45f, y + 0.7f, x - 1.05f, y + 0.35f);
		g.fillEllipse(juce::Rectangle<float>(0.75f, 0.75f).withCentre({x - 1.05f, y + 0.12f}));
	}
	g.strokePath(p, fine);
}

void HardwareView::drawLcd(juce::Graphics &g)
{
	const auto &l = panel()["lcd"];
	g.setColour(colour("window"));
	g.fillRect(toView(boxOf(l["opening"])));
	const auto glass = boxOf(l["glass"]);
	const bool on = m_proc.powered() && m_proc.romLoaded() && m_display.on;
	const auto lit = hex(l["lit"].toString()), ink = hex(l["ink"].toString());
	g.setColour(on ? lit : hex(l["off"].toString()));
	g.fillRect(toView(glass));
	if (!on)
		return;
	// 16 x 2 characters of 5 x 8 dots, drawn into an image at the screen's resolution and put down 1:1
	// (common_gotchas.md, "Blurred LCD dots", "Uneven LCD dots"), as machines/h3000 draws its LCD.
	// From 2 pixels a dot, where whole ones keep a character's width within a pixel, every dot is the
	// same whole number of pixels and every character the same whole number of pixels from the next.
	// Otherwise (1.3 x 1.5 on a 1x screen; 2.6 at 2x, where 3 would crowd the letters) each dot fills its
	// cell by area, in the ink its dot and gap average to, from each character's corner on a whole
	// pixel: rounded on its own, a dot came out one pixel here and two there.
	const float pitch = num(l["pitch"], 3.55f), cw = num(l["char"][0], 2.95f), ch = num(l["char"][1], 5.55f), rowPitch = num(l["row_pitch"], 5.95f);
	constexpr int kCols = 16;
	constexpr float kGap = 0.05f; // mm between dots: the module's characters are 5 x 0.60 and 8 x 0.70 less one gap
	const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
	const float k = kPx * s;                                           // screen pixels a millimetre
	const float fx = (cw + kGap) / 5 * k, fy = (ch + kGap) / 8 * k;    // screen pixels a dot, its gap included
	const bool area = juce::jmin(fx, fy) < 2 || std::abs(5 * (fx - std::round(fx))) > 1;
	int px = juce::jmax(1, juce::roundToInt(fx));
	const int py = juce::jmax(1, juce::roundToInt(fy));
	const auto advance = [&](int dot) { return juce::jmax(juce::roundToInt(pitch * k), 5 * dot + 1); };
	while (px > 1 && float((kCols - 1) * advance(px) + 5 * px) > glass.getWidth() * k)
		--px;
	const int ax = advance(px), ay = juce::jmax(juce::roundToInt(rowPitch * k), 8 * py + 1);
	const int gap = juce::jmin(px, py) >= 4 ? 1 : 0; // at 3 it would take over half a dot's area: pale text at 2x
	const int w = area ? int(std::ceil(pitch * (kCols - 1) * k + 5 * fx)) : (kCols - 1) * ax + 5 * px;
	const int h = area ? int(std::ceil(rowPitch * k + 8 * fy)) : ay + 8 * py;
	constexpr int kMargin = 2;
	juce::Image img(juce::Image::ARGB, w + 2 * kMargin, h + 2 * kMargin, true);
	juce::RectangleList<float> dots, blanks;
	for (int line = 0; line < 2; ++line)
		for (int i = 0; i < kCols; ++i) {
			const int ox = kMargin + (area ? juce::roundToInt(pitch * float(i) * k) : i * ax), oy = kMargin + (area ? juce::roundToInt(rowPitch * float(line) * k) : line * ay);
			for (int y = 0; y < 8; ++y)
				for (int x = 0; x < 5; ++x) {
					const bool dot = (m_display.dots[line][i][y] >> (4 - x)) & 1;
					(dot ? dots : blanks)
					    .addWithoutMerging(area ? juce::Rectangle<float>(float(ox) + fx * float(x), float(oy) + fy * float(y), fx, fy)
					                            : juce::Rectangle<int>(ox + x * px, oy + y * py, px - gap, py - gap).toFloat());
				}
		}
	{
		const float cover = area ? (1 - kGap * 5 / (cw + kGap)) * (1 - kGap * 8 / (ch + kGap)) : 1.0f;
		juce::Graphics ig(img);
		ig.setColour(lit.interpolatedWith(ink, 0.07f * cover));
		ig.fillRectList(blanks);
		ig.setColour(lit.interpolatedWith(ink, cover));
		ig.fillRectList(dots);
	}
	// centred on the glass, its corner on a whole screen pixel
	const auto mid = toView(glass).getCentre() * s;
	const float x0 = std::round(mid.x - float(w) / 2) - kMargin, y0 = std::round(mid.y - float(h) / 2) - kMargin;
	const juce::Graphics::ScopedSaveState state(g);
	g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
	g.drawImageTransformed(img, juce::AffineTransform::translation(x0, y0).scaled(1.0f / s));
}

juce::String HardwareView::status() const
{
	if (!m_proc.romLoaded())
		return "NO ROMS: add kawai_6p13c.u18 and kawai_6p14c.u16 (or revision B's), kawai_mn234001kaa.u20 and hd44780_a00.bin to the ROM folder";
	if (!m_proc.powered())
		return "OFF: the POWER switch (REAR)";
	if (!m_proc.hasKit(m_proc.kit()))
		return juce::String("NO ") + juce::String(kKitNames[m_proc.kit()]).toUpperCase() + " ROM: playing the stock kit";
	if (m_held.anyLatched())
		return lemus::panel::heldStatus(m_held.latchedNames([this](int i) { return m_controls[size_t(i)].name; }));
	if (m_display.pattern >= 0)
		return "PATTERN " + juce::String(m_display.pattern).paddedLeft('0', 2) + "   " + juce::String(m_display.bpm, 1) + " BPM";
	return {};
}

void HardwareView::drawBar(juce::Graphics &g)
{
	lemus::panel::drawBarBackground(g, m_bar);
	const auto sync = lemus::panel::syncOf(m_proc.synced(), m_proc.patterns());
	lemus::panel::drawSyncPill(g, m_bar[m_barSync], lemus::panel::syncText(sync), sync != lemus::panel::Sync::Off, m_hoverBar == m_barSync, barMono());
	lemus::panel::drawPill(g, m_bar[m_barRear], "REAR", m_rear, m_hoverBar == m_barRear, barMono());
	lemus::panel::drawPill(g, m_bar[m_barService], "SERVICE", m_service, m_hoverBar == m_barService, barMono());
	lemus::panel::drawStatus(g, m_bar.status(), status(), barMono(), m_held.anyLatched() ? lemus::panel::col::accent : lemus::panel::col::status);
	lemus::panel::drawPill(g, m_bar.help(), "?", m_help, m_hoverBar == lemus::panel::Bar::kHelp, barMono());
	if (m_hoverBar != -1 && !m_help)
		lemus::panel::drawBarTip(g, m_bar, m_hoverBar, getLocalBounds().toFloat(), barMono());
}

// The control under the mouse (or the knob being turned): its name and setting, or its computer
// key, under it.
void HardwareView::drawTip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	if (m_rear) {
		if (m_hoverJack < 0)
			return;
		const auto &j = m_jacks[size_t(m_hoverJack)];
		const auto r = jackBox(j);
		text = jackTip(j);
		at = {r.getCentreX(), rearOrigin().y - 40.0f}; // over the unit: clear of the jacks and their print
	} else if (m_service) {
		if (m_hoverRom < 0)
			return;
		text = romTip(m_hoverRom);
		at = romTipAt(m_hoverRom);
	} else if (const int kn = m_dragKnob >= 0 ? m_dragKnob : m_hoverKnob; kn >= 0) {
		const auto &k = m_knobs[size_t(kn)];
		text = k.name + "  " + (k.param != nullptr ? k.param->getCurrentValueAsText() : juce::String());
		at = {k.c.x * kPx, (k.c.y + k.d / 2 + 1.0f) * kPx};
	} else if (m_hoverControl >= 0) {
		const auto &c = m_controls[size_t(m_hoverControl)];
		text = c.name;
		const int control = c.pad >= 0 ? R100Processor::kPadBase + c.pad : c.key;
		for (const auto &ck : computerKeys())
			if (ck.key == control)
				text << "   (" << keyName(ck.c) << ")";
		if (c.pad >= 0)
			text << "   Shift: soft";
		at = {c.box.getCentreX() * kPx, (c.box.getBottom() + 1.0f) * kPx};
	} else {
		return;
	}
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), barMono());
}

int HardwareView::controlAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_controls.size(); ++i)
		if (m_controls[i].box.expanded(m_controls[i].rocker > 0 ? 0.4f : 0.6f).contains(mm))
			return int(i);
	return -1;
}

int HardwareView::knobAt(juce::Point<float> mm) const
{
	for (size_t i = 0; i < m_knobs.size(); ++i)
		if (m_knobs[i].c.getDistanceFrom(mm) <= m_knobs[i].d / 2 + 1.5f)
			return int(i);
	return -1;
}

int HardwareView::jackAt(juce::Point<float> p) const
{
	for (size_t i = 0; i < m_jacks.size(); ++i)
		if (jackBox(m_jacks[i]).expanded(3).contains(p))
			return int(i);
	return -1;
}

void HardwareView::setHover(juce::Point<float> at)
{
	const auto mm = toMm(at);
	const bool onPanel = at.y < float(m_panelHeight);
	const auto hover = [this] { return std::make_tuple(m_hoverKnob, m_hoverControl, m_hoverRom, m_hoverJack, m_hoverBar); };
	const auto before = hover();
	m_hoverKnob = onPanel && onFront() ? knobAt(mm) : -1;
	m_hoverControl = onPanel && onFront() && m_hoverKnob < 0 ? controlAt(mm) : -1;
	m_hoverRom = onPanel && m_service ? romAt(at) : -1;
	m_hoverJack = onPanel && m_rear ? jackAt(at) : -1;
	m_hoverBar = onPanel ? -1 : m_bar.hit(at);
	if (hover() != before) // a move within one control changes nothing (GitHub #9)
		repaint();
}

void HardwareView::mouseMove(const juce::MouseEvent &e) { setHover(e.position); }

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hoverControl = m_hoverKnob = m_hoverBar = m_hoverJack = m_hoverRom = -1;
	repaint();
}

void HardwareView::clickBar(juce::Point<float> at)
{
	const int hit = m_bar.hit(at);
	if (hit == lemus::panel::Bar::kHelp)
		m_help = true;
	else if (hit == m_barRear)
		show(m_rear ? View::Front : View::Rear);
	else if (hit == m_barService)
		show(m_service ? View::Front : View::Service);
	else if (hit == m_barSync) {
		m_syncList.open(*this, m_bar[m_barSync],
		                lemus::panel::syncLines(m_proc.params().getParameter(R100Processor::kSyncId), m_proc.params().getParameter(R100Processor::kPatternsId), lemus::panel::syncOf(m_proc.synced(), m_proc.patterns()), R100Processor::standaloneApp(), true), barMono());
	}
}

void HardwareView::show(View v)
{
	m_rear = v == View::Rear;
	m_service = v == View::Service;
	m_hoverControl = m_hoverKnob = m_hoverJack = m_hoverRom = -1;
	repaint();
}

// A click on REAR: POWER, or METRONOME's jack (a cable in, or out again).
void HardwareView::clickRear(juce::Point<float> at)
{
	const int i = jackAt(at);
	if (i < 0)
		return;
	if (m_jacks[size_t(i)].power)
		m_proc.setPowered(!m_proc.powered());
	else if (m_jacks[size_t(i)].metronome)
		m_proc.setMetronomeCable(!m_proc.metronomeCable());
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	grabKeyboardFocus();
	if (m_help) {
		m_help = false;
		repaint();
		return;
	}
	if (e.position.y >= float(m_panelHeight)) {
		clickBar(e.position);
		repaint();
		return;
	}
	if (m_rear) {
		clickRear(e.position);
		repaint();
		return;
	}
	if (m_service) {
		// a click fits a ROM when the button comes up, unless it has dragged the board
		m_dragRom = romAt(e.position);
		m_dragBoard = e.position.y < boardHeight();
		m_dragPan = m_pan;
		return;
	}
	const auto mm = toMm(e.position);
	if (const int k = knobAt(mm); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		m_dragKnob = k;
		m_dragStart = e.position.y;
		m_dragValue = m_knobs[size_t(k)].param->getValue();
		m_knobs[size_t(k)].param->beginChangeGesture();
		repaint();
		return;
	}
	m_soft = e.mods.isShiftDown();
	if (const int c = controlAt(mm); c >= 0 && m_held.mouseDown(c, e.mods))
		m_mouseControl = c;
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_service && m_dragBoard) {
		if (e.getDistanceFromDragStart() > 3) {
			m_dragRom = -1;
			m_pan = m_dragPan + e.getOffsetFromDragStart().toFloat();
			clampPan();
			m_boardStill.clear();
			repaint();
		}
		return;
	}
	if (m_dragKnob < 0)
		return;
	auto *p = m_knobs[size_t(m_dragKnob)].param;
	m_dragValue = juce::jlimit(0.0f, 1.0f, m_dragValue + (m_dragStart - e.position.y) / 200.0f * (e.mods.isShiftDown() ? 0.2f : 1.0f));
	m_dragStart = e.position.y;
	p->setValueNotifyingHost(m_dragValue);
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &e)
{
	if (m_service && m_dragRom >= 0 && romAt(e.position) == m_dragRom)
		fitRom(m_dragRom);
	m_dragRom = -1;
	m_dragBoard = false;
	if (m_dragKnob >= 0) {
		m_knobs[size_t(m_dragKnob)].param->endChangeGesture();
		m_dragKnob = -1;
	}
	if (m_mouseControl >= 0) {
		m_held.mouseUp(m_mouseControl);
		m_mouseControl = -1;
	}
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	if (m_service && romAt(e.position) < 0 && e.position.y < boardHeight())
		zoomBoard(0, e.position); // the whole board again
	if (!onFront())
		return;
	if (const int k = knobAt(toMm(e.position)); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		auto *p = m_knobs[size_t(k)].param;
		p->beginChangeGesture();
		p->setValueNotifyingHost(p->getDefaultValue());
		p->endChangeGesture();
	}
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	if (m_service && e.position.y < boardHeight())
		zoomBoard(std::exp(w.deltaY * 1.6f), e.position);
	if (!onFront())
		return;
	if (const int k = knobAt(toMm(e.position)); k >= 0 && m_knobs[size_t(k)].param != nullptr) {
		auto *p = m_knobs[size_t(k)].param;
		p->beginChangeGesture();
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + (w.deltaY + w.deltaX) * (e.mods.isShiftDown() ? 0.05f : 0.25f)));
		p->endChangeGesture();
	}
}

void HardwareView::mouseMagnify(const juce::MouseEvent &e, float factor)
{
	if (m_service && e.position.y < boardHeight())
		zoomBoard(factor, e.position);
}

int HardwareView::controlForChar(juce::juce_wchar c) const
{
	for (const auto &ck : computerKeys())
		if (ck.c == c)
			for (size_t i = 0; i < m_controls.size(); ++i) {
				const auto &k = m_controls[i];
				if ((k.pad >= 0 && ck.key == R100Processor::kPadBase + k.pad) || (k.pad < 0 && ck.key == k.key))
					return int(i);
			}
	return -1;
}

std::vector<juce::String> HardwareView::helpLines()
{
	return {"Z X C V B N M comma   the pads, BD .. CRASH",
	        "Shift with a pad      a soft hit (a key or a click)",
	        "Q W E R T Y U I       COMMAND SELECT 1-8, the upper half",
	        "A S D F G H J K       COMMAND SELECT 1-8, the lower half",
	        "0 .. 9                the keypad",
	        "minus  equals         the keypad's down and up keys (or Left, Right)",
	        "Return  Backspace     START, STOP/CONT. START",
	        "O  P  L  period       GROUP SELECT, MULTI, INST. SELECT, ERASE/NOTE",
	        "semicolon  quote      TEMPO, TIMING",
	        "slash                 TAP/ENTER/REPEAT",
	        "Space                 START or STOP (standalone only)",
	        "SYNC: PATTERN         MIDI notes 24 (C1) to 123 (D#9) play patterns 00 to 99 for as long as they're held",
	        "REAR                  POWER; a click on METRO. plugs a cable in or pulls it out",
	        "SERVICE               the main board: click U24 or a ROM under it to change the sounds",
	        "SERVICE: wheel, drag  zoom, move the board; a double-click shows it all"};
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
	if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown())
		return false;
	m_soft = k.getModifiers().isShiftDown();
	auto press = [&](int key) {
		for (size_t i = 0; i < m_controls.size(); ++i)
			if (m_controls[i].pad < 0 && m_controls[i].key == key) {
				m_held.keyDown(k.getKeyCode(), int(i));
				return true;
			}
		return false;
	};
	if (spaceIsOurs(k)) {
		// the PLAY BACK LED says whether it runs
		const bool running = (m_display.ports[2] >> 2) & 1;
		return press(running ? kStop : kStart);
	}
	if (k.getKeyCode() == juce::KeyPress::returnKey)
		return press(kStart);
	if (k.getKeyCode() == juce::KeyPress::backspaceKey)
		return press(kStop);
	if (k.getKeyCode() == juce::KeyPress::leftKey)
		return press(kDec);
	if (k.getKeyCode() == juce::KeyPress::rightKey)
		return press(kInc);
	if (const int i = controlForChar(usKey(k)); i >= 0) {
		m_held.keyDown(k.getKeyCode(), i);
		return true;
	}
	return false;
}

bool HardwareView::keyStateChanged(bool) { return m_held.keysChanged(); }

void HardwareView::focusLost(FocusChangeType) { m_held.focusLost(); }

} // namespace r100
