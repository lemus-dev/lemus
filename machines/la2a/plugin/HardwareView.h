// The LA-2A as it is: the grey front panel drawn in code from PanelData.h (measured from a photo,
// docs/panel.md). The brand marks (the TELETRONIX logo and its stripes, the model legend, the logo
// on the meter) are artwork places from the user's own files; without them the panel is plain.
// GAIN and PEAK REDUCTION turn, the meter selector clicks through its three positions, POWER
// toggles, and the VU meter shows what the selector picks. REAR shows the back (measured from a
// photo too): R37 and R3 turn, TB2-6 takes the stereo link, the COMP / LIM switch flips. The bar
// underneath (host/PanelFrame.h) holds what the unit doesn't have: INPUT, a gain in front of it (the
// RAT's).
#pragma once

#include "PluginProcessor.h"

#include "host/PanelFrame.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace la2a {

class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 2.0f;
	static constexpr int kWidth = 966;       // 482.6 mm
	static constexpr int kPanelHeight = 268; // 133.35 mm
	static constexpr int kBarHeight = 40;
	static constexpr int kHeight = kPanelHeight + kBarHeight;
	// The needle's angle (degrees from 12 o'clock) for a deflection v (0 rest, 1 at 0 VU), read
	// from the face's marks (PanelData.h, kMeterMarks).
	static float needleDeg(float v);
	// The needle's tip, in pixels along its arc from rest, for a deflection v.
	static float needleTipPx(float v);
	// The least move of the tip worth a repaint: a twentieth of a pixel. Under it (hiss at rest moves
	// the needle about 0.0002 px) the panel stays as drawn.
	static constexpr float kNeedleStepPx = 0.05f;

	explicit HardwareView(La2aProcessor &);
	~HardwareView() override;
	// REAR as its bar pill sets it (the plugin test's snapshots)
	void showRear(bool rear) { m_rear = rear; repaint(); }

	void paint(juce::Graphics &) override;
	void mouseMove(const juce::MouseEvent &) override;
	void mouseExit(const juce::MouseEvent &) override;
	void mouseDown(const juce::MouseEvent &) override;
	void mouseDrag(const juce::MouseEvent &) override;
	void mouseUp(const juce::MouseEvent &) override;
	void mouseDoubleClick(const juce::MouseEvent &) override;
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
	bool keyPressed(const juce::KeyPress &) override;

private:
	// the front's controls, then the rear's (REAR)
	enum Control { cNone = -1, cGain, cPeak, cSelector, cPower, cR3, cR37, cMode, cLink };
	void timerCallback() override;
	void drawPanel(juce::Graphics &g);
	void drawMeter(juce::Graphics &g);
	void drawKnob(juce::Graphics &g, int which, float value, bool hot);
	void drawSelector(juce::Graphics &g, bool hot);
	void drawPower(juce::Graphics &g, bool hot);
	void drawRear(juce::Graphics &g);
	void drawBar(juce::Graphics &g);
	juce::String status() const;
	juce::String tooltipFor(int control) const;
	int controlAt(juce::Point<float> mm) const; // on the view shown, front or rear
	juce::Point<float> centreOf(int control) const;
	juce::Point<float> toMm(juce::Point<float> px) const { return {px.x / kPxPerMm, px.y / kPxPerMm}; }
	const char *paramOf(int control) const;
	float paramValue(const char *id) const;
	void setParamValue(const char *id, float v);
	void stepSelector(int dir);
	void setSelector(int pos);
	void togglePower();
	void setInputFromBar(float x);

	La2aProcessor &m_proc;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	int m_barInput = -1, m_barRear = -1;
	int m_hoverBar = -1, m_hover = cNone, m_drag = cNone, m_dragBar = -1;
	bool m_help = false, m_rear = false;
	float m_dragStart = 0, m_dragStartValue = 0;
	// the meter selector: a click steps it toward the side clicked; a drag turns it a position each
	// 40 px; the wheel a position each notch
	int m_selStart = 0, m_selClickDir = 0;
	bool m_selMoved = false;
	float m_wheelAcc = 0;
	std::array<float, 9> m_shown{};
	float m_shownNeedle = 0;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace la2a
