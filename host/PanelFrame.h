// The frame every machine's panel shares, so that they all work alike: the bar under the panel,
// keys held by a right-click, the computer keyboard's common keys, the key list (?) and tooltips.
// The hardware is each machine's own; this is everything around it (the top README, "Machine
// panels", says what goes where). Header only: a machine's editor and its tools include it without
// linking the host, as they do host/Artwork.h.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "KeyPlace.h"

#include <algorithm>
#include <functional>
#include <map>
#include <utility>
#include <vector>

namespace lemus::panel {

// The panel's monospace (each machine bundles IBM Plex Mono): a size in px and a weight, 0 regular,
// 1 medium, 2 semibold.
using Mono = std::function<juce::Font(float size, int weight)>;

namespace col {
inline const juce::Colour bar{0xff1b1d21}, barLine{0xff2a2f37}, pill{0xff232830}, pillHover{0xff2c323b}, pillOn{0xff2a1e12},
	border{0xff2e343d}, accent{0xffff8c1a}, ink{0xffe9ecf1}, inkOn{0xffffb866}, status{0xff9aa4b1}, overlay{0xf01b1f25},
	overlayText{0xffc8ced6}, tip{0xe8101317};
}

// ====================================================================== the bar

// Under the panel, what the unit doesn't have: pills from the left, in the order the side-chain's
// jack (drawInputPill), SYNC, the machine's own, REAR, SERVICE (each where the machine has it); the
// status line after them; ? at the right end. Never a button for what the unit can't do itself
// (no memory clear, no factory trim): the host's State pop-up has Reset.
class Bar {
public:
	static constexpr float kPillHeight = 26, kLeft = 10, kGap = 8;
	// The standard pills' widths.
	static constexpr float kSync = 110, kRear = 64, kService = 82;
	static constexpr float kSyncList = 132; // SYNC that opens a list (drawSyncPill)
	static constexpr float kSlider = 196; // a slider (drawBarSlider)
	static constexpr int kHelp = -2; // hit(): the ? pill

	Bar(int width, int panelHeight, int barHeight)
		: m_width(float(width)), m_top(float(panelHeight)), m_height(float(barHeight)), m_y(float(panelHeight) + (float(barHeight) - kPillHeight) / 2)
	{
	}

	// Adds a pill `width` px wide after the others, with the tooltip it shows; returns its index.
	int add(float width, juce::String tip = {})
	{
		const float x = m_items.empty() ? kLeft : m_items.back().r.getRight() + kGap;
		m_items.push_back({{x, m_y, width, kPillHeight}, std::move(tip)});
		return int(m_items.size()) - 1;
	}
	void setTip(int i, juce::String tip) { m_items[size_t(i)].tip = std::move(tip); }

	juce::Rectangle<float> operator[](int i) const { return i == kHelp ? help() : m_items[size_t(i)].r; }
	// ? stays clear of the window's resize grip: JUCE's corner is 18 px at every window size, and a
	// panel can be drawn at half size, where those 18 px are 36 of the bar's.
	static constexpr float kGripClear = 36;
	juce::Rectangle<float> help() const { return {m_width - 10 - kGripClear - 34, m_y, 34, kPillHeight}; }
	juce::Rectangle<float> area() const { return {0, m_top, m_width, m_height}; }
	// The status line: from after the last pill to `right` (by default, up to ?).
	juce::Rectangle<float> status(float right = -1) const
	{
		const float x = (m_items.empty() ? 0 : m_items.back().r.getRight()) + 14;
		const float r = right < 0 ? help().getX() - 12 : right;
		return {x, m_top, juce::jmax(0.0f, r - x), m_height};
	}
	// The pill at `p`: its index, kHelp, or -1.
	int hit(juce::Point<float> p) const
	{
		if (help().contains(p))
			return kHelp;
		for (size_t i = 0; i < m_items.size(); ++i)
			if (m_items[i].r.contains(p))
				return int(i);
		return -1;
	}
	// Its tooltip, above it.
	const juce::String &tip(int i) const
	{
		static const juce::String keys("The computer keys and what the mouse does");
		return i == kHelp ? keys : m_items[size_t(i)].tip;
	}

private:
	struct Item {
		juce::Rectangle<float> r;
		juce::String tip;
	};
	float m_width, m_top, m_height, m_y;
	std::vector<Item> m_items;
};

// A slider on the bar, for what differs from unit to unit and the unit has no knob for (the 303's
// CUT OFF MAX, the 909's BD PITCH): its label, its track and its value, in an item Bar::kSlider
// wide. The machine drags its parameter along barSliderTrack (shift: a tenth as far), the wheel
// nudges it, a double-click sets its default. `value` is the parameter's 0-1. `labelWidth`: a short
// label leaves its value more room (pr-dist-r's INPUT, "-12.0 dB").
inline juce::Rectangle<float> barSliderTrack(juce::Rectangle<float> item, float labelWidth = 90)
{
	return {item.getX() + labelWidth, item.getCentreY() - 1.5f, 62, 3};
}

inline void drawBarSlider(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &label, float value,
                          const juce::String &valueText, bool active, const Mono &mono, float labelWidth = 90)
{
	g.setColour(active ? col::pillHover : col::pill);
	g.fillRoundedRectangle(r, 6);
	g.setColour(col::border);
	g.drawRoundedRectangle(r.reduced(0.5f), 6, 1);
	g.setFont(mono(11.0f, 1));
	g.setColour(col::status);
	const auto track = barSliderTrack(r, labelWidth);
	g.drawText(label, r.withRight(track.getX()).withTrimmedLeft(8), juce::Justification::centredLeft);
	g.setColour(juce::Colour(0xff3a414c));
	g.fillRoundedRectangle(track, 1.5f);
	g.setColour(col::accent);
	g.fillRoundedRectangle(track.withWidth(track.getWidth() * value), 1.5f);
	g.fillEllipse(track.getX() + track.getWidth() * value - 4, track.getCentreY() - 4, 8, 8);
	g.setColour(col::ink);
	g.drawText(valueText, r.withTrimmedLeft(track.getRight() - r.getX() + 6).withTrimmedRight(8), juce::Justification::centredRight);
}

inline void drawBarBackground(juce::Graphics &g, const Bar &bar)
{
	const auto a = bar.area();
	g.setColour(col::bar);
	g.fillRect(a);
	g.setColour(col::barLine);
	g.drawLine(0, a.getY() + 0.5f, a.getWidth(), a.getY() + 0.5f, 1.0f);
}

// A pill: lit (orange) while its setting is on.
inline void drawPill(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &text, bool on, bool hover, const Mono &mono)
{
	g.setColour(on ? col::pillOn : hover ? col::pillHover : col::pill);
	g.fillRoundedRectangle(r, 6);
	g.setColour(on ? col::accent : col::border);
	g.drawRoundedRectangle(r.reduced(0.5f), 6, 1);
	g.setColour(on ? col::inkOn : col::ink);
	g.setFont(mono(12.0f, 1));
	g.drawText(text, r, juce::Justification::centred);
}

// SYNC's settings, for a machine with stored patterns: the parameters "sync" (HOST) and "patterns" (PATTERN, which wins).
// The standalone app has no transport to follow: OFF and PATTERN there.
enum class Sync { Off, Host, Pattern };
inline Sync syncOf(float host, float patterns) { return patterns >= 0.5f ? Sync::Pattern : host >= 0.5f ? Sync::Host : Sync::Off; }
inline const char *syncText(Sync s) { return s == Sync::Host ? "SYNC: HOST" : s == Sync::Pattern ? "SYNC: PATTERN" : "SYNC: OFF"; }
// `unit`: "the 303". `host`: how it follows the DAW. `plays`: what a note plays.
inline juce::String syncTip(const juce::String &unit, const juce::String &host, bool standalone, const juce::String &plays = "a stored pattern")
{
	return "OFF: " + unit + "'s own clock. " + (standalone ? juce::String() : "HOST: " + host + ". ") + "PATTERN: each MIDI note plays " + plays;
}

// The side-chain's jack, for a machine with one (MachineInfo::sideChain): first on the bar, so it's
// always plain that the input exists and what's in it. The text is the unit's own name for the jack
// and what's in it ("AUDIO IN: DAW SIDECHAIN"). Dim while the DAW's side-chain is the source and
// no sound has come in; lit once it has (in when the host has the bus on and a block brings a
// sample that isn't zero, out when the bus goes off, held through silence: AU hosts keep the bus on
// with nothing routed), which is also when the machine draws the DAW's cable on its panel. A cable
// of the unit's own that's really in (the Minimoog's from PHONES) is always lit. A click only where
// the unit takes more than one thing (DAW SIDECHAIN or PHONES); elsewhere it only reports. Its
// tooltip, and a line in the key list (?), is inputTip(jack).
inline const juce::String kDawSideChain{"DAW SIDECHAIN"};
inline juce::String inputTip(const juce::String &jack) { return jack + ": route a side-chain to it in your DAW"; }
// Wide enough for "<jack>: DAW SIDECHAIN" and the jack's other values.
inline float inputPillWidth(const juce::String &jack, std::initializer_list<const char *> others = {})
{
	int chars = (jack + ": " + kDawSideChain).length();
	for (const char *v : others)
		chars = juce::jmax(chars, (jack + ": " + v).length());
	return std::ceil(float(chars) * 7.25f) + 24;
}
inline void drawInputPill(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &jack, const juce::String &in, bool lit, bool hover,
                          const Mono &mono)
{
	drawPill(g, r, jack + ": " + in, lit, hover, mono);
}

inline void drawStatus(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &text, const Mono &mono, juce::Colour c = col::status)
{
	g.setFont(mono(11.0f, 0));
	g.setColour(c);
	g.drawText(text, r, juce::Justification::centredLeft, true);
}

// The status line's wording, the same on every machine.
// Without the program ROM: `rom` is its name in the machine's ROM list, as the host's prompt says it.
inline juce::String voiceModeStatus(const juce::String &rom, bool voices)
{
	return "VOICE MODE (no " + rom + "): MIDI plays the " + (voices ? "voices" : "voice");
}
// Keys held by a right-click take the status line over until they're let go: they're easy to
// forget, and they change what the other keys do.
inline juce::String heldStatus(const juce::StringArray &held)
{
	return held.joinIntoString(", ") + " held: click " + (held.size() > 1 ? "them" : "it") + " or Esc to release";
}

// ====================================================================== the keys

// The panel's keys as the mouse and the computer keyboard hold them. A click holds a key while the
// button is down. A right-click (ctrl-click) holds it until it's clicked again, for what takes two
// keys at once; Escape lets go of them all. A computer key holds its panel key while it's down; a
// key latched by the mouse stays down when its computer key comes up.
class Keys {
public:
	// Presses (true) or lets go of panel key i on the machine; called only on a change.
	using Send = std::function<void(int key, bool down)>;

	void reset(size_t count, Send send)
	{
		m_down.assign(count, false);
		m_latched.assign(count, false);
		m_computer.clear();
		m_send = std::move(send);
	}
	size_t size() const { return m_down.size(); }
	bool down(int i) const { return valid(i) && m_down[size_t(i)]; }
	bool latched(int i) const { return valid(i) && m_latched[size_t(i)]; }
	bool anyLatched() const { return std::find(m_latched.begin(), m_latched.end(), true) != m_latched.end(); }

	// A mouse press on key i: true if the mouse now holds it (mouseUp() lets go). A key that acts
	// on the press alone (`canLatch` false) is never latched.
	bool mouseDown(int i, const juce::ModifierKeys &mods, bool canLatch = true)
	{
		if (!valid(i))
			return false;
		if (m_latched[size_t(i)]) {
			set(i, false);
			return false;
		}
		if (mods.isPopupMenu() && canLatch) {
			set(i, true);
			m_latched[size_t(i)] = true;
			return false;
		}
		set(i, true);
		return true;
	}
	void mouseUp(int i)
	{
		if (valid(i) && !m_latched[size_t(i)])
			set(i, false);
	}

	// A computer key (its KeyPress code) going down on panel key i.
	void keyDown(int code, int i)
	{
		if (!valid(i) || m_computer.count(code) != 0)
			return;
		m_computer[code] = i;
		set(i, true);
	}
	// From keyStateChanged: lets go of the keys whose computer key came up. True if any did.
	bool keysChanged()
	{
		bool any = false;
		for (auto it = m_computer.begin(); it != m_computer.end();) {
			if (juce::KeyPress::isKeyCurrentlyDown(it->first)) {
				++it;
				continue;
			}
			if (!m_latched[size_t(it->second)])
				set(it->second, false);
			it = m_computer.erase(it);
			any = true;
		}
		return any;
	}
	// Focus gone: the computer keys won't see their key-up; latched keys stay down.
	void focusLost() { releaseAll(false); }
	// Escape (latchedToo) and the like.
	void releaseAll(bool latchedToo)
	{
		for (size_t i = 0; i < m_down.size(); ++i)
			if (latchedToo || !m_latched[i])
				set(int(i), false);
		m_computer.clear();
	}
	// Presses or lets go of a key directly (a machine's own keys, such as the computer's Shift).
	void set(int i, bool down)
	{
		if (!valid(i))
			return;
		if (!down)
			m_latched[size_t(i)] = false;
		if (m_down[size_t(i)] == down)
			return;
		m_down[size_t(i)] = down;
		if (m_send)
			m_send(i, down);
	}
	// The latched keys' names, for heldStatus().
	juce::StringArray latchedNames(const std::function<juce::String(int)> &name) const
	{
		juce::StringArray out;
		for (size_t i = 0; i < m_latched.size(); ++i)
			if (m_latched[i])
				out.add(name(int(i)));
		return out;
	}

private:
	bool valid(int i) const { return i >= 0 && size_t(i) < m_down.size(); }
	std::vector<bool> m_down, m_latched;
	std::map<int, int> m_computer; // KeyPress code -> key
	Send m_send;
};

// The computer keys every panel reads alike, before its own map: ? shows the key list, Escape
// closes it and lets go of every key.
enum class Common { None, Help, Escape };
inline Common commonKey(const juce::KeyPress &k)
{
	if (k.getTextCharacter() == '?' || (k.getKeyCode() == '/' && k.getModifiers().isShiftDown()))
		return Common::Help;
	if (k.getKeyCode() == juce::KeyPress::escapeKey)
		return Common::Escape;
	return Common::None;
}
// Space is the machine's run key in the standalone app only: in a plugin it goes on to the DAW's
// transport.
inline bool spaceIsOurs(const juce::KeyPress &k)
{
	return k.getKeyCode() == juce::KeyPress::spaceKey && juce::JUCEApplicationBase::isStandaloneApp();
}
// Backspace and Delete are both the panel's clear key.
inline bool isClear(const juce::KeyPress &k)
{
	return k.getKeyCode() == juce::KeyPress::backspaceKey || k.getKeyCode() == juce::KeyPress::deleteKey;
}
// The key pressed as the character it types on a US keyboard, lower case: the keys a panel picks
// by place (note rows, step rows, Z X for octaves) go by where they sit, so QWERTZ and AZERTY
// play the shape the key list shows (KeyPlace.h). 0 with Command or Ctrl down: those are the
// host's shortcuts. A key picked for its label (E for EDIT) reads the KeyPress as typed instead.
inline juce::juce_wchar usKey(const juce::KeyPress &k)
{
	if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown())
		return 0;
	const auto c = juce::CharacterFunctions::toLowerCase(juce::juce_wchar(k.getKeyCode()));
	return usKeyAt != nullptr ? juce::juce_wchar(usKeyAt(char32_t(c))) : c;
}
// A key list whose keys go by place (usKey), with a line saying so when this computer's keyboard
// isn't laid out like a US one (its A, Q, W, Y or Z elsewhere).
inline std::vector<juce::String> byPlace(std::vector<juce::String> lines)
{
	if (usKeyAt != nullptr)
		for (const char32_t c : {U'a', U'q', U'w', U'y', U'z'})
			if (usKeyAt(c) != c) {
				lines.push_back("");
				lines.push_back("Letter, number and punctuation keys go by place, as on a US keyboard: press the key where the US one sits.");
				break;
			}
	return lines;
}

// ====================================================================== the key list and tooltips

// The lines every key list ends with. `keys`: the panel has keys to press; an effect without any
// (pr-dist-r) leaves out what the mouse and right-click do to them.
inline std::vector<juce::String> commonHelp(bool keys = true)
{
	if (!keys) // a pedal's narrow window: the last line in two
		return {"", "Mouse: drag the knobs (shift = fine, double-click = default, or the wheel).",
		        "Space: standalone only (in a DAW it is the DAW's transport).", "Any click, ? or Escape closes this."};
	return {"",
	        "Mouse: drag the knobs (shift = fine, double-click = default, or the wheel), press the keys.",
	        "Right-click (ctrl-click) a key: it stays down until clicked again. Escape lets go of them all.",
	        "Space: standalone only (in a DAW it is the DAW's transport). Any click, ? or Escape closes this."};
}

// The key list in two columns, for a panel too short for one (a 1U rack unit): the lines without
// the blank ones, down the left column then the right, over all of `over` with a narrow frame.
inline void drawHelpColumns(juce::Graphics &g, juce::Rectangle<float> over, const juce::String &model, const std::vector<juce::String> &all, const Mono &mono)
{
	std::vector<juce::String> lines;
	for (const auto &l : all)
		if (l.isNotEmpty())
			lines.push_back(l);
	const size_t rows = (lines.size() + 1) / 2;
	constexpr float kTop = 36, kBottom = 10, kSide = 24, kGap = 32;
	const auto r = over.reduced(2);
	const float line = juce::jmin(21.0f, (r.getHeight() - kTop - kBottom) / float(rows));
	// the size that fits each column's widest line side by side, up to the one-column list's
	auto width = [&](float size, size_t from, size_t to) {
		float w = 0;
		for (size_t i = from; i < to; ++i)
			w = juce::jmax(w, juce::GlyphArrangement::getStringWidth(mono(size, 0), lines[i]));
		return w;
	};
	float size = juce::jmin(12.5f, line - 6.0f);
	const float room = r.getWidth() - 2 * kSide - kGap;
	if (const float need = width(size, 0, rows) + width(size, rows, lines.size()); need > room)
		size *= room / need;
	const float left = width(size, 0, rows);
	g.setColour(col::overlay);
	g.fillRoundedRectangle(r, 12);
	g.setColour(col::border);
	g.drawRoundedRectangle(r, 12, 1);
	g.setColour(col::ink);
	g.setFont(mono(15.0f, 2));
	g.drawText(model + " KEYS", r.reduced(kSide, 12).removeFromTop(18), juce::Justification::topLeft);
	g.setFont(mono(size, 0));
	g.setColour(col::overlayText);
	for (size_t i = 0; i < lines.size(); ++i) {
		const bool second = i >= rows;
		const float x = r.getX() + kSide + (second ? left + kGap : 0.0f);
		const float y = r.getY() + kTop + line * float(second ? i - rows : i);
		g.drawText(lines[i], juce::Rectangle<float>(x, y, r.getRight() - kSide - x, line), juce::Justification::centredLeft);
	}
}

// The key list (?), over the panel `over`: "<MODEL> KEYS", the machine's lines, then commonHelp(keys).
inline void drawHelp(juce::Graphics &g, juce::Rectangle<float> over, const juce::String &model, std::vector<juce::String> lines, const Mono &mono,
                     bool keys = true)
{
	for (auto &l : commonHelp(keys))
		lines.push_back(std::move(l));
	// 21 px a line, closer (and the text smaller) when that won't fit over the panel; two columns
	// when even 15 px won't
	constexpr float kWidth = 980, kFrame = 64 + 20;
	const float line = juce::jmin(21.0f, (over.getHeight() - 20 - kFrame) / float(lines.size()));
	if (line < 15.0f) {
		drawHelpColumns(g, over, model, lines, mono);
		return;
	}
	const auto r = juce::Rectangle<float>(juce::jmin(kWidth, over.getWidth() - 40), kFrame + line * float(lines.size())).withCentre(over.getCentre());
	g.setColour(col::overlay);
	g.fillRoundedRectangle(r, 12);
	g.setColour(col::border);
	g.drawRoundedRectangle(r, 12, 1);
	g.setColour(col::ink);
	g.setFont(mono(15.0f, 2));
	g.drawText(model + " KEYS", r.reduced(24).removeFromTop(24), juce::Justification::topLeft);
	g.setFont(mono(juce::jmin(12.5f, line - 6.0f), 0));
	g.setColour(col::overlayText);
	float y = r.getY() + 64;
	for (const auto &l : lines) {
		g.drawText(l, juce::Rectangle<float>(r.getX() + 24, y, r.getWidth() - 48, line), juce::Justification::centredLeft);
		y += line;
	}
}

// A tooltip: `text` centred under (or, for the bar, over) `at`, kept inside `within`.
inline void drawTooltip(juce::Graphics &g, const juce::String &text, juce::Point<float> at, juce::Rectangle<float> within, const Mono &mono)
{
	if (text.isEmpty())
		return;
	const auto font = mono(12.0f, 1);
	g.setFont(font);
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, text, 0, 0);
	const float w = ga.getBoundingBox(0, -1, true).getWidth() + 16;
	const auto box = juce::Rectangle<float>(at.x - w / 2, at.y, w, 22).constrainedWithin(within.reduced(4));
	g.setColour(col::tip);
	g.fillRoundedRectangle(box, 5);
	g.setColour(col::inkOn);
	g.drawText(text, box, juce::Justification::centred);
}
// A bar pill's tooltip, above it.
inline void drawBarTip(juce::Graphics &g, const Bar &bar, int item, juce::Rectangle<float> within, const Mono &mono)
{
	const auto r = bar[item];
	drawTooltip(g, bar.tip(item), {r.getCentreX(), r.getY() - 30}, within, mono);
}

} // namespace lemus::panel
