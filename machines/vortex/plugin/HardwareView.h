#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/Rack.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace vortex {

// The Vortex's front panel as docs/panel.json measures it (built in, read once): the INPUT pot with
// LVL and OVL, PEDAL/TAP, the PARAMETER, VALUE and REGISTER/PRESET knobs (16 detents, endless), STORE,
// CLEAR, A/B, REGISTER/PRESET, the two digits with A, B and VALUE; the brand marks from the user's
// artwork (none without it), at kPxPerMm; the bar every machine shares under it
// (host/PanelFrame.h). REAR turns it round: the power, the footswitch and pedal jacks work there;
// the relay and audio jacks are drawn.
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = lemus::rack::kPxPerMm;
	static constexpr int kPanelHeight = lemus::rack::panelHeight(43.66f);
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = lemus::rack::kWidth, kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(VortexProcessor &);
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
	void hoverForTests(juce::Point<float> at) { setHover(at); }
	void showHelpForTests(bool on = true) { m_help = on; }
	void showRearForTests(bool on = true) { m_rear = on; }
	juce::String tipForTests(juce::Point<float> at) const { return tipFor(at); }
	bool typeForTests(const juce::KeyPress &k) { return keyPressed(k); }
	int knobCount() const { return int(m_knobs.size()); }
	int buttonCount() const { return int(m_buttons.size()); }
	int jackCount() const { return int(m_jacks.size()); }
	// every knob but VALUE (an encoder) with its parameter, every button and working jack with its switch
	int unmappedControls() const;

private:
	struct Button {
		Board::Switch sw;
		juce::String name, label;
		juce::Rectangle<float> box; // mm
		int lamp = -1;              // its LED (Board::Lamp), -1 none
		juce::Point<float> led;     // mm
	};
	struct Knob {
		juce::String name, kind;    // kind: pot (stops), detent (16, endless), encoder (VALUE)
		juce::Point<float> centre;  // mm
		juce::RangedAudioParameter *param = nullptr;
		juce::StringArray legends;  // around a detent knob, clockwise from position 1
	};
	struct Jack {
		juce::String name;
		float x = 0, y = 0, d = 10; // rear mm
		int kind = 0;               // 0 power, 1 footswitch (two switches), 2 pedal, 3 audio, 4 relay
		Board::Switch tip = Board::kSwitchCount, ring = Board::kSwitchCount;
	};

	void timerCallback() override;
	bool refresh();
	void paintFront(juce::Graphics &g);
	void paintRear(juce::Graphics &g);
	void drawKnob(juce::Graphics &g, const Knob &k, bool hover);
	void drawButton(juce::Graphics &g, const Button &b, bool down, bool hover);
	void drawLed(juce::Graphics &g, juce::Point<float> mm, float lit, juce::Colour on, float d = 3.0f);
	void drawDisplay(juce::Graphics &g);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	juce::Rectangle<float> toView(juce::Rectangle<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	int knobAt(juce::Point<float> mm) const;
	int buttonAt(juce::Point<float> mm) const;
	int jackAt(juce::Point<float> mm) const;
	float knobAngle(const Knob &k) const;
	void turnKnob(int index, int detents);
	juce::String status() const;
	juce::String tipFor(juce::Point<float> at) const;

	VortexProcessor &m_proc;
	std::vector<Button> m_buttons;
	std::vector<Knob> m_knobs;
	std::vector<Jack> m_jacks;
	std::map<juce::String, lemus::Mark> m_logos;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};

	int m_hoverKnob = -1, m_hoverButton = -1, m_hoverBar = -1, m_hoverJack = -1, m_barRear = -1;
	int m_dragKnob = -1, m_mouseButton = -1, m_mouseJack = -1;
	float m_dragStart = 0, m_dragValue = 0, m_dragAccum = 0, m_wheelAccum = 0;
	juce::Point<float> m_mouse;
	bool m_help = false, m_rear = false;
	std::map<int, Board::Switch> m_footKeys; // computer keys holding a footswitch
	VortexProcessor::Display m_display;
	// the lamps' brightness as the eye sees it: each copy's lit share, eased
	float m_seg[2][8]{}, m_lamp[Board::kLampCount]{};
	// what the last repaint showed of the rest that can move on its own
	std::vector<float> m_seen;
	bool m_seenPowered = false, m_seenPedal = false;
	juce::String m_seenStatus;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace vortex
