#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/SyncList.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace sp12 {

// The SP-12's top panel as docs/panel.json measures it (built in, read once): the sections and
// their printed lists, the 40 keys of the key matrix (play pads sensing how hard they're hit), the
// 15 LEDs, the eight sliders, the three knobs, the LCD as the firmware writes it, the brand marks
// from the user's artwork (none without it), at 2 px/mm; the bar every machine shares under it
// (host/PanelFrame.h). REAR shows the rear: POWER; the channel and METR OUT jacks, where a click
// plugs a cable in or pulls it out; the footswitch jacks, which take a click as a footswitch
// closing.
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 2.0f;
	static constexpr int kPanelWidth = 1004, kPanelHeight = 788; // 501.5 x 393.5 mm
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = kPanelWidth, kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(SP12Processor &);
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
	void showHelpForTests() { m_help = true; }
	void hoverForTests(juce::Point<float> at) { setHover(at); }

private:
	struct Key {
		juce::String id, name;
		int matrix = -1; // key-matrix number (row * 5 + column)
		int pad = -1;    // PLAY 1-8: 0-7
		juce::String kind;
		juce::Rectangle<float> box, cap; // mm
	};
	struct Led {
		juce::Point<float> centre;
		float d = 4.3f;
		int port = 0x8C, bit = 0;
	};
	struct Slider {
		float x = 0;
		juce::RangedAudioParameter *param = nullptr;
	};
	struct Knob {
		juce::String name;
		juce::Point<float> centre;
		float d = 19.0f, top = 13.5f;
		juce::RangedAudioParameter *param = nullptr;
	};
	struct Jack {
		juce::String id;
		juce::StringArray label;
		juce::Point<float> centre;
		float d = 14.2f;
		juce::String kind;
		int footswitch = -1; // 0-2: FOOT1-3
		int output = -1;     // a cable can go in: 0-7 the channel outputs, 8 METR OUT
	};

	void timerCallback() override;
	void paintFront(juce::Graphics &g);
	void paintRear(juce::Graphics &g);
	void drawCables(juce::Graphics &g);
	void drawKey(juce::Graphics &g, const Key &k, bool down, bool hover);
	void drawSlider(juce::Graphics &g, const Slider &s, bool hover);
	void drawKnob(juce::Graphics &g, const Knob &k, bool hover);
	void drawLcd(juce::Graphics &g);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	juce::Rectangle<float> toView(juce::Rectangle<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	juce::Rectangle<float> rearArea() const; // the rear panel's mm frame inside the view
	int keyAt(juce::Point<float> mm) const;
	int sliderAt(juce::Point<float> mm) const;
	int knobAt(juce::Point<float> mm) const;
	int jackAt(juce::Point<float> mm) const;
	bool powerAt(juce::Point<float> mm) const;
	float sliderValue(int i) const;
	float sliderCapY(int i) const;
	juce::String status() const;
	juce::String inputTip() const; // the SAMPLE input's, on the bar and on the rear

	SP12Processor &m_proc;
	std::vector<Key> m_keys;
	std::vector<Led> m_leds;
	std::vector<Slider> m_sliders;
	std::vector<Knob> m_knobs;
	std::vector<Jack> m_jacks;
	float m_travelTop = 0, m_travelBottom = 1;
	std::map<juce::String, lemus::Mark> m_logos;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	lemus::panel::SyncList m_syncList;
	int m_barIn = -1, m_barSync = -1, m_barRear = -1;

	int m_hoverKey = -1, m_hoverSlider = -1, m_hoverKnob = -1, m_hoverJack = -1, m_hoverBar = -1;
	bool m_hoverPower = false;
	int m_mouseKey = -1, m_dragSlider = -1, m_dragKnob = -1, m_footswitch = -1;
	float m_dragStart = 0, m_dragValue = 0;
	bool m_softPress = false; // Shift with a pad: a soft hit
	bool m_help = false, m_rear = false;
	SP12Processor::Display m_display;
	// What the timer last saw, so that it repaints only what changed: the bar's and the rear's
	// state as bits, and the sliders' values, then the knobs'.
	uint32_t m_shownState = ~0u;
	std::vector<float> m_shownValues;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace sp12
