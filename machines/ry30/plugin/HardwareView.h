#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/SyncList.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace ry30 {

// The RY30's top panel as docs/panel.json measures it (built in, read once): the LCD as the firmware
// writes it (drawn from the HD44780's character ROM), the 33 keys and two LEDs, the 12 pads, the
// control wheel, the PARAMETER selector, VOLUME and DATA, and the print, at 3.3 px/mm (about as wide
// as the other drum machines open). REAR shows the back seen from behind, as the manual draws it: the
// jacks, POWER (pushed in or out), a footswitch in FOOT SW, a cable in each output with a tag naming
// the DAW output it reaches (as ro-drums-909 draws them). The brand marks come from
// the user's artwork (none without it). The bar every machine shares sits under it
// (host/PanelFrame.h).
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 3.3f;
	static constexpr int kBarHeight = 40;

	explicit HardwareView(RY30Processor &);
	~HardwareView() override;

	int panelHeight() const { return m_panelHeight; }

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
	bool rearShown() const { return m_rear; }
	void showHelpForTests(bool on) { m_help = on; repaint(); }
	void hoverForTests(juce::Point<float> at) { setHover(at); }
	int keyCount() const { return int(m_keys.size()); }

	// The computer keys: the panel key or pad (index into m_keys) a typed key presses (as on a US
	// keyboard), -1 none.
	int controlForChar(juce::juce_wchar c) const;
	static std::vector<juce::String> helpLines();

private:
	struct PanelKey {
		int key = -1; // ry30::Key, or -1 for a pad
		int pad = -1; // ry30::Pad
		juce::String name, letter;
		juce::StringArray legend;
		juce::Rectangle<float> box; // mm
		juce::String colour = "key";
	};
	// The sliders and the wheel: a parameter along a slot (mm), up = more.
	struct Slider {
		juce::String id, name;
		juce::Rectangle<float> slot; // mm
		float capH = 0;
		juce::RangedAudioParameter *param = nullptr;
		bool wheel = false; // the control wheel: springs back to its centre when let go
		juce::Rectangle<float> capBox() const;
	};
	struct Jack {
		juce::String name, kind;
		float x = 0, y = 0, w = 0, h = 0; // its outline on the rear, mm
		int out = -1; // 0, 1 OUTPUT; 2, 3 INDIV OUT
		bool foot = false, power = false;
	};

	void timerCallback() override;
	void paintFront(juce::Graphics &g);
	void paintRear(juce::Graphics &g);
	void drawRearCables(juce::Graphics &g);
	void drawLcd(juce::Graphics &g);
	void drawKey(juce::Graphics &g, const PanelKey &k, bool down, bool hover);
	void drawSlider(juce::Graphics &g, const Slider &s, bool hover);
	void drawSelector(juce::Graphics &g, bool hover);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	juce::String status() const;
	juce::Colour colour(const juce::String &name) const;
	juce::Rectangle<float> toView(juce::Rectangle<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	int keyAt(juce::Point<float> mm) const;
	int sliderAt(juce::Point<float> mm) const;
	bool selectorAt(juce::Point<float> mm) const;
	int selectorPositionAt(float yMm) const;
	int jackAt(juce::Point<float> p) const;              // view px on the rear
	juce::Rectangle<float> jackBox(const Jack &j) const; // view px
	float rearScale() const;
	juce::Point<float> rearOrigin() const;
	void setSelector(int position);

	RY30Processor &m_proc;
	juce::var m_panel;
	std::vector<PanelKey> m_keys; // the keys, then the pads
	std::vector<Slider> m_sliders;
	std::vector<Jack> m_jacks;
	juce::Rectangle<float> m_selectorSlot; // mm
	std::array<float, kSelectorPositions> m_selectorY{};
	std::map<juce::String, lemus::Mark> m_logos;
	int m_width = 0, m_panelHeight = 0;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar;
	lemus::panel::SyncList m_syncList;
	int m_barSync = -1, m_barRear = -1;
	juce::RangedAudioParameter *m_selector = nullptr;

	int m_hoverKey = -1, m_hoverSlider = -1, m_hoverBar = -1, m_hoverJack = -1;
	bool m_hoverSelector = false, m_dragSelector = false;
	int m_dragSlider = -1, m_mouseKey = -1, m_footJack = -1;
	float m_dragStart = 0, m_dragValue = 0;
	bool m_soft = false; // Shift with the last pad press: a soft hit
	bool m_help = false, m_rear = false;
	RY30Processor::Display m_display;
	uint32_t m_blink = 0;
	// What the panel showed at the last timer tick: the timer draws again only what has changed, so
	// a panel at rest draws nothing.
	struct Shown {
		bool valid = false, blinkPhase = false, powered = false, romLoaded = false, footswitch = false;
		lemus::panel::Sync sync = lemus::panel::Sync::Off;
		std::vector<bool> keys, indiv;
		std::vector<float> params; // the sliders' and the selector's
		juce::String status;
	} m_shown;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace ry30
