#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/Rack.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace h3000 {

// The H3000-SE's front panel as docs/panel.json measures it (built in, read once): the INPUT
// LEVELS bars and LEVELS, the LCD as the OS writes it, the soft keys, PROGRAM, FUNCTION and
// PARAMETER, the knob (drag or the mouse wheel), the keypad, POWER and LINE with its lamp, the brand
// marks from the user's artwork (none without it), at 2.6 px/mm; the bar every machine shares under
// it (host/PanelFrame.h).
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = lemus::rack::kPxPerMm;
	static constexpr int kPanelHeight = lemus::rack::panelHeight(86.6f);
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = lemus::rack::kWidth, kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(H3000Processor &);
	~HardwareView() override;

	void paint(juce::Graphics &) override;
	void mouseMove(const juce::MouseEvent &) override;
	void mouseExit(const juce::MouseEvent &) override;
	void mouseDown(const juce::MouseEvent &) override;
	void mouseDrag(const juce::MouseEvent &) override;
	void mouseUp(const juce::MouseEvent &) override;
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
	bool keyPressed(const juce::KeyPress &) override;
	bool keyStateChanged(bool isKeyDown) override;
	void focusLost(FocusChangeType) override;

	// Tools and tests.
	void timerCallbackForTests() { timerCallback(); }
	juce::Point<float> syncPillForTests() const { return m_bar[m_barSync].getCentre(); }
	void hoverForTests(juce::Point<float> at) { setHover(at); }
	void showHelpForTests() { m_help = true; }

private:
	struct KeyRef {
		int key;                    // core/board.h numbering; -1 LINE
		juce::String name, legend, kind;
		juce::Rectangle<float> box; // mm
		juce::Point<float> led;     // LINE's lamp, mm (radius in ledR)
		float ledR = 0;
	};

	void timerCallback() override;
	void drawMeter(juce::Graphics &g);
	void drawLcd(juce::Graphics &g);
	void drawKey(juce::Graphics &g, const KeyRef &k, bool down, bool hover);
	void drawKnob(juce::Graphics &g);
	void drawPower(juce::Graphics &g);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	void turn(int counts);
	juce::Rectangle<float> toView(juce::Rectangle<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	int keyAt(juce::Point<float> mm) const;
	bool onKnob(juce::Point<float> mm) const;
	bool onPower(juce::Point<float> mm) const;
	juce::String status() const;

	H3000Processor &m_proc;
	std::vector<KeyRef> m_keys;
	std::map<juce::String, lemus::Mark> m_logos;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};

	int m_hoverKey = -1, m_hoverBar = -1, m_barSync = -1, m_mouseKey = -1;
	bool m_hoverKnob = false, m_hoverPower = false, m_knobDown = false;
	float m_dragStart = 0, m_knobAccum = 0;
	float m_knobAngle = 0; // the knob's drawn rotation, radians
	bool m_help = false;
	H3000Processor::Display m_display;
	int m_shownState = -1; // romLoaded | powered << 1 | booted << 2 | synced << 3, as last drawn

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace h3000
