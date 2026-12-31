#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/SyncList.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace hr16 {

// The HR-16's (or HR-16:B's) top panel as docs/panel.json measures it (built in, read once): the
// LCD as the firmware writes it (drawn from the HD44780's character ROM), the 32 keys and nine LEDs,
// the 16 pads, VOLUME and the data slider (SELECT), and the print, at 2.6 px/mm. REAR shows the back
// drawn flat: the jacks, POWER (ON/OFF). The brand marks come from the user's artwork (none without
// it). The bar every machine shares sits under it (host/PanelFrame.h).
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 2.6f;
	static constexpr int kBarHeight = 40;

	explicit HardwareView(Hr16Processor &);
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

	// The computer keys: the panel key or pad (index into the panel's keys, then pads after them) a
	// typed key presses (as on a US keyboard), -1 none.
	int controlForChar(juce::juce_wchar c) const;
	static std::vector<juce::String> helpLines();

private:
	struct PanelKey {
		int key = -1; // hr16::Key, or a pad (pad >= 0)
		int pad = -1;
		juce::String name;
		juce::StringArray legend;
		juce::Rectangle<float> box; // mm
		juce::String colour = "key";
		bool digit = false, wide = false, big = false;
	};
	struct Led {
		int bit = 0;      // in the LED latch; bit 0 high PATT, low SONG
		bool song = false; // the SONG LED (bit 0 low)
		juce::Point<float> c;
	};
	struct Slider {
		juce::String id, name;
		float x = 0, top = 0, bottom = 0, bracketX = 0, labelY = 0;
		juce::Point<float> cap;
		juce::RangedAudioParameter *param = nullptr;
		juce::Rectangle<float> capBox() const;
	};
	struct Jack {
		juce::String name, kind, label, label2;
		float x = 0, d = 0;
		int out = -1;
		bool foot = false, power = false;
	};

	void timerCallback() override;
	void paintFront(juce::Graphics &g);
	void paintRear(juce::Graphics &g);
	void drawLcd(juce::Graphics &g);
	void drawKey(juce::Graphics &g, const PanelKey &k, bool down, bool hover);
	void drawSlider(juce::Graphics &g, const Slider &s, bool hover);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	juce::String status() const;
	juce::Colour colour(const juce::String &name) const;
	juce::Rectangle<float> toView(juce::Rectangle<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	int keyAt(juce::Point<float> mm) const;
	int sliderAt(juce::Point<float> mm) const;
	int jackAt(juce::Point<float> p) const; // view px on the rear
	juce::Rectangle<float> jackBox(const Jack &j) const; // view px
	float rearScale() const;
	juce::Point<float> rearOrigin() const;

	Hr16Processor &m_proc;
	juce::var m_panel;
	juce::String m_model;
	std::vector<PanelKey> m_keys; // the keys, then the pads
	std::vector<Led> m_leds;
	std::vector<Slider> m_sliders;
	std::vector<Jack> m_jacks;
	std::map<juce::String, lemus::Mark> m_logos;
	int m_width = 0, m_panelHeight = 0;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{686, 832, kBarHeight};
	lemus::panel::SyncList m_syncList;
	int m_barSync = -1, m_barRear = -1;

	int m_hoverKey = -1, m_hoverSlider = -1, m_hoverBar = -1, m_hoverJack = -1;
	int m_dragSlider = -1, m_mouseKey = -1;
	float m_dragStart = 0, m_dragValue = 0;
	bool m_soft = false; // Shift with the last pad press: a soft hit
	bool m_help = false, m_rear = false;
	Hr16Processor::Display m_display;
	uint32_t m_blink = 0;
	// what the panel showed at the last tick: timerCallback repaints only what changed
	bool m_shownAny = false, m_shownPower = false, m_shownRom = false, m_shownOut2 = false;
	lemus::panel::Sync m_shownSync = lemus::panel::Sync::Off;
	std::vector<float> m_shownSliders;
	juce::Rectangle<int> sliderArea(const Slider &) const;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace hr16
