#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/Rack.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace qv2 {

// The QuadraVerb 2's front panel as docs/panel.json measures it (built in, read once): the
// concentric INPUT LEVEL knobs and OUTPUT, the input meter, the LCD as the firmware writes it, the
// VALUE/ENTER wheel (turn: drag or the mouse wheel; push: a click), the sixteen keys with their
// LEDs, POWER, the brand marks from the user's artwork (none without it), at 2.6 px/mm; the bar every
// machine shares under it (host/PanelFrame.h). REAR in the bar turns it round: the rear's jacks,
// where BYPASS and ADVANCE take a click as a footswitch press.
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = lemus::rack::kPxPerMm;
	static constexpr int kPanelHeight = lemus::rack::panelHeight(43.66f);
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = lemus::rack::kWidth, kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(QV2Processor &);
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
	juce::Point<float> syncPillForTests() const { return m_bar[m_barSync].getCentre(); }
	void hoverForTests(juce::Point<float> at) { setHover(at); }
	void showHelpForTests() { m_help = true; }
	void showRearForTests() { m_rear = true; }

private:
	struct KeyRef {
		int key;                    // core/board.h numbering
		juce::String name;
		juce::Rectangle<float> box; // mm
		int ledLatch = -1, ledBit = 0; // the LED: U10 (0) or U11 (1) and its bit, active low; -1 none
		juce::String group, half, stencil, digit;
	};
	struct Jack {
		juce::String name, kind; // kind: din, jack, bnc, optical
		float x, d;              // rear mm: centre, outer size
		int footswitch;          // QV2Processor::setFootswitch's: 0 ADVANCE, 1 BYPASS; -1 none
		juce::StringArray label;
	};
	struct Knob {
		juce::String name;
		juce::Point<float> centre; // mm
		float d = 10;
		bool outer = false;
		juce::RangedAudioParameter *param = nullptr;
	};

	void timerCallback() override;
	void paintFront(juce::Graphics &g);
	void paintRear(juce::Graphics &g);
	int jackAt(juce::Point<float> mm) const;
	void drawKnob(juce::Graphics &g, const Knob &k, bool hover);
	void drawKey(juce::Graphics &g, const KeyRef &k, bool down, bool hover);
	void drawWheel(juce::Graphics &g);
	void drawLcd(juce::Graphics &g);
	void drawMeter(juce::Graphics &g);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	juce::Rectangle<float> toView(juce::Rectangle<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	int knobAt(juce::Point<float> mm) const;
	int keyAt(juce::Point<float> mm) const;
	bool onWheel(juce::Point<float> mm) const;
	bool onPower(juce::Point<float> mm) const;
	juce::String status() const;

	QV2Processor &m_proc;
	std::vector<KeyRef> m_keys;
	std::vector<Knob> m_knobs;
	std::vector<Jack> m_jacks;
	std::map<juce::String, lemus::Mark> m_logos;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};

	int m_hoverKnob = -1, m_hoverKey = -1, m_hoverBar = -1, m_hoverJack = -1, m_barSync = -1, m_barRear = -1;
	int m_dragKnob = -1, m_mouseKey = -1, m_footswitch = -1;
	bool m_hoverWheel = false, m_hoverPower = false;
	bool m_wheelDown = false, m_wheelTurned = false; // the mouse on the wheel: turned (drag) or pushed (click)
	float m_dragStart = 0, m_dragValue = 0, m_wheelAccum = 0;
	float m_wheelAngle = 0; // the wheel's drawn rotation, radians
	bool m_help = false, m_rear = false;
	QV2Processor::Display m_display;
	// What the last tick showed, so that a tick repaints only what changed: the LCD, the meter, a
	// key's LED, a knob turned by the host; the whole view when the power, the boot or the ROMs change.
	bool m_ticked = false, m_shownRom = false, m_shownPowered = false, m_shownBooted = false, m_shownSynced = false;
	std::vector<float> m_shownKnobs;
	juce::Rectangle<int> m_lcdArea, m_meterArea;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace qv2
