#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <map>
#include <vector>

namespace proone {

// The Pro-One as docs/panel.json measures it (built in, read once): the whole top surface as seen
// from above (the printed panel with its 26 knobs, two rotary switches and 26 slide switches, the
// GATE LED, the deck with the wheels and the badge, the 37 keys, the wooden cheeks), at 1.7 px/mm.
// REAR shows the back: the jacks, POWER, and the DAW's cable in AUDIO IN while its side-chain
// plays in (in the standalone app, your audio input's while the bar's AUDIO IN, or a click on the
// jack, has it in). The brand marks come from the user's artwork (none without it). The bar every
// machine shares sits under it (host/PanelFrame.h).
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 1.7f;
	static constexpr float kTopMm = 417.0f; // the top view
	static constexpr int kWidth = 1110;      // 653 mm
	static constexpr int kPanelHeight = 709; // 417 mm
	static constexpr int kBarHeight = 40;
	static constexpr int kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(ProOneProcessor &);
	~HardwareView() override;

	void paint(juce::Graphics &) override;
	void mouseMove(const juce::MouseEvent &) override;
	void mouseExit(const juce::MouseEvent &) override;
	void mouseDown(const juce::MouseEvent &) override;
	void mouseDrag(const juce::MouseEvent &) override;
	void mouseUp(const juce::MouseEvent &) override;
	void mouseDoubleClick(const juce::MouseEvent &) override;
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
	bool keyPressed(const juce::KeyPress &) override;
	bool keyStateChanged(bool isKeyDown) override;
	void focusLost(FocusChangeType) override;

	// Tools and tests.
	void timerCallbackForTests() { timerCallback(); }
	void showRear(bool on) { m_rear = on; repaint(); }
	// The controls the view knows, by panel.json id, and whether each found its parameter.
	int controlCount() const { return int(m_controls.size()); }
	int unmappedControls() const;
	// For tools: the pointer over control `id` (its tooltip shown), or the key list open; the
	// snapshots of a UX round.
	void hoverForTests(const juce::String &id);
	void showHelpForTests(bool on);
	void clickSyncForTests(bool back) { turnSync(back); }
	// the rear's AUDIO IN jack (px), once the rear has been painted
	juce::Point<float> audioInJackForTests() const { return m_audioInRear.getCentre() * kPxPerMm; }

private:
	enum class Kind { Knob, Rotary, Switch };
	struct Control {
		juce::String id, label;
		Kind kind;
		juce::Point<float> c;           // mm
		float d = 16.5f;                // knob diameter
		juce::Rectangle<float> slot;    // switch slot (mm)
		std::vector<float> capOffsets;  // switch: actuator centre per position from the slot centre
		juce::Rectangle<float> cap;     // switch actuator size
		std::vector<float> detents;     // rotary: degrees per position
		float minDeg = -150, maxDeg = 150;
		juce::var scale;                // the printed scale (ticks, numerals)
		juce::RangedAudioParameter *param = nullptr;
		bool boolean = false;           // a bool parameter: position 0 is on
		int positions = 2;
		juce::StringArray legends;      // switch: each position's legend, top to bottom
		juce::Rectangle<float> hit() const;
	};
	struct Key {
		int key;
		bool white;
		juce::Rectangle<float> box;
	};

	void timerCallback() override;
	void paintTop(juce::Graphics &g);
	void paintRear(juce::Graphics &g);
	void drawControl(juce::Graphics &g, const Control &c, bool hover);
	void drawKeys(juce::Graphics &g);
	void drawWheel(juce::Graphics &g, const juce::var &w, double value, bool spring);
	void drawMark(juce::Graphics &g, const juce::String &place, juce::Rectangle<float> boxMm);
	void drawBar(juce::Graphics &g);
	void drawControlTip(juce::Graphics &g);
	juce::String status() const;
	juce::String inputTip() const; // AUDIO IN's, on the bar
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	int controlAt(juce::Point<float> mm) const;
	int keyAt(juce::Point<float> mm) const;
	int wheelAt(juce::Point<float> mm) const;
	int position(const Control &c) const;
	void setPosition(const Control &c, int pos);
	void pressKey(int key, bool down);

	ProOneProcessor &m_proc;
	std::vector<Control> m_controls;
	std::vector<Key> m_keys; // white keys first, then black (drawn on top, hit first)
	std::map<juce::String, lemus::Mark> m_logos;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	int m_barIn = -1, m_barSync = -1, m_barRear = -1; // AUDIO IN's pill (report only in a DAW, the app's switch), SYNC (none in the app), REAR
	void turnSync(bool back); // OFF, then HOST at each of Sync Clock's steps
	juce::String syncText() const;
	juce::Rectangle<float> m_powerRear; // the rear's POWER rocker, in the rear view's mm
	juce::Rectangle<float> m_audioInRear; // the rear's AUDIO IN jack, the same (a click: the app's switch)
	juce::Image m_wrinkle; // the cover's wrinkle paint, a tile

	int m_hoverControl = -1, m_hoverKey = -1, m_hoverBar = -1, m_hoverWheel = -1;
	int m_dragControl = -1, m_dragWheel = -1, m_mouseKey = -1;
	float m_dragStart = 0, m_dragValue = 0;
	// a switch or OCTAVE under the mouse: a drag picks the position nearest it; OCTAVE clicked
	// without a drag steps (shift or right-click back)
	int m_dragSwitch = -1;
	bool m_switchMoved = false, m_switchBack = false;
	juce::Point<float> m_switchFrom;
	int nearestPosition(const Control &c, juce::Point<float> mm) const;
	double m_pitch = 0, m_mod = 0;
	int m_octave = 0; // the computer keyboard: C4 (the unit's C2) at 0
	bool m_help = false, m_rear = false;
	ProOneProcessor::Display m_display;
	// What the timer last saw of the processor and the parameters (timerCallback).
	struct Shown {
		std::array<bool, proone::Board::kKeys> keys{};
		bool gate = false, powered = false, audioIn = false, asleep = false, latched = false;
		double pitch = 0, mod = 0;
		juce::String status; // the bar's line: the keyboard's octave, latched keys
		juce::String sync;   // SYNC's pill
		std::vector<float> values;
		static bool same(double a, double b) { return !(a < b) && !(a > b); }
		bool operator!=(const Shown &o) const
		{
			return keys != o.keys || gate != o.gate || powered != o.powered || audioIn != o.audioIn || asleep != o.asleep
			       || latched != o.latched || !same(pitch, o.pitch) || !same(mod, o.mod) || status != o.status || sync != o.sync
			       || !std::equal(values.begin(), values.end(), o.values.begin(), o.values.end(), [](float a, float b) { return same(a, b); });
		}
	};
	Shown m_shown;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace proone
