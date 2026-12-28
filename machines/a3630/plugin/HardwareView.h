#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/Rack.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace a3630 {

// The 3630's front panel as docs/panel.json measures it (built in, read once): per channel the seven
// knobs with their printed scales, the four push switches, the GAIN REDUCTION, INPUT/OUTPUT and GATE
// LEDs as the unit's comparators light them; STEREO LINK between the channels, POWER, the maker's
// mark from the user's artwork (none without it), at 2.6 px/mm; the bar every machine shares under
// it (host/PanelFrame.h). REAR shows the rear, where each channel's -10dBV/+4dBu IN/OUT LEVEL switch
// and SIDE CHAIN jack (a plug in or not) take a click.
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = lemus::rack::kPxPerMm;
	static constexpr int kPanelHeight = lemus::rack::panelHeight(44.45f);
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = lemus::rack::kWidth, kHeight = kPanelHeight + kBarHeight;
	// The maker's mark's place on the front, mm (docs/panel.json "logo"; the host test checks they agree).
	static constexpr float kLogoWidth = 23.67f, kLogoHeight = 4.2f;

	explicit HardwareView(A3630Processor &);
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

	// Tools and tests.
	void timerCallbackForTests() { timerCallback(); }
	void showRear(bool on) { m_rear = on; repaint(); }
	void hoverForTests(juce::Point<float> at) { setHover(at); }
	void showHelpForTests() { m_help = true; }

private:
	struct Knob {
		juce::String name, title; // the parameter's short name; the box's legend
		int channel;
		juce::Point<float> centre; // mm
		const juce::var *marks;
		juce::RangedAudioParameter *param;
	};
	struct Switch {
		juce::String title; // "PEAK/RMS"
		int channel;        // -1: STEREO LINK
		juce::Point<float> centre;
		juce::RangedAudioParameter *param;
	};
	struct RearSwitch {
		int channel;
		juce::Point<float> centre;
		juce::RangedAudioParameter *param;
	};

	void timerCallback() override;
	void paintFront(juce::Graphics &g);
	void paintRear(juce::Graphics &g);
	void paintChannel(juce::Graphics &g, int channel);
	void drawKnob(juce::Graphics &g, const Knob &k, bool hover);
	void drawSwitch(juce::Graphics &g, const Switch &s, bool hover);
	void drawLed(juce::Graphics &g, juce::Point<float> c, juce::Colour on, float level);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	static juce::Rectangle<float> toView(juce::Rectangle<float> mm) { return mm * kPxPerMm; }
	static juce::Point<float> toMm(juce::Point<float> p) { return p / kPxPerMm; }
	int knobAt(juce::Point<float> mm) const;
	int switchAt(juce::Point<float> mm) const;
	int rearSwitchAt(juce::Point<float> mm) const;
	int rearJackAt(juce::Point<float> mm) const;
	bool powerAt(juce::Point<float> mm) const;
	void toggle(juce::RangedAudioParameter *p);
	juce::String status() const;

	A3630Processor &m_proc;
	std::vector<Knob> m_knobs;
	std::vector<Switch> m_switches;
	std::vector<RearSwitch> m_rearSwitches, m_rearJacks; // jacks: the SIDE CHAIN plugs
	juce::Rectangle<float> m_power;
	std::map<juce::String, lemus::Mark> m_logos;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	int m_barRear = -1;

	struct Lit {
		float gr[12]{}, io[12]{}, open = 0, close = 0;
		// LED k as ledCentre() numbers them: the GR row is drawn -30 first, so reversed.
		float &at(int k) { return k < 12 ? gr[11 - k] : k < 24 ? io[k - 12] : k == 24 ? open : close; }
	} m_lit[2]; // as last painted
	std::vector<float> m_shown; // every parameter's value as last painted
	bool m_shownSideChain = false;

	int m_hoverKnob = -1, m_hoverSwitch = -1, m_hoverRear = -1, m_hoverJack = -1, m_hoverBar = -1;
	int m_dragKnob = -1;
	float m_dragStart = 0, m_dragValue = 0;
	bool m_hoverPower = false;
	bool m_help = false, m_rear = false;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace a3630
