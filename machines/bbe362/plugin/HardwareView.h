// The 362 as it is: the black front with its blue end caps, drawn in code from PanelData.h (measured,
// docs/panel.md). The model legend, BBE PROCESS and the BBE logo are artwork places from the user's
// own files; without them those spots are plain. LO CONTOUR and PROCESS turn, FUNCTION pushes in and
// out, POWER rocks; the CLIP LEDs and FUNCTION's red and green LED show what the circuit does. The bar
// underneath (host/PanelFrame.h) holds INPUT, a gain in front of the unit (the RAT's).
#pragma once

#include "PluginProcessor.h"

#include "host/PanelFrame.h"
#include "host/Rack.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace bbe362 {

class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = lemus::rack::kPxPerMm;
	static constexpr int kWidth = lemus::rack::kWidth;
	static constexpr int kPanelHeight = lemus::rack::panelHeight(43.66f);
	static constexpr int kBarHeight = 40;
	static constexpr int kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(Bbe362Processor &);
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
	void showHelpForTests() { m_help = true; }
	void hoverForTests(juce::Point<float> px)
	{
		m_hover = px.y < float(kPanelHeight) ? controlAt(toMm(px)) : cNone;
		m_hoverBar = px.y < float(kPanelHeight) ? -1 : m_bar.hit(px);
	}

private:
	enum Control { cNone = -1, cLo, cProcess, cFunction, cPower };
	void timerCallback() override;
	void drawPanel(juce::Graphics &g);
	void drawKnob(juce::Graphics &g, int which, float value, bool hot);
	void drawLed(juce::Graphics &g, juce::Point<float> c, juce::Colour on, float level);
	void drawFunction(juce::Graphics &g, bool hot);
	void drawPower(juce::Graphics &g, bool hot);
	void drawBar(juce::Graphics &g);
	void setInputFromBar(float x);
	juce::String status() const;
	juce::String tooltipFor(int control) const;
	int controlAt(juce::Point<float> mm) const;
	juce::Point<float> toMm(juce::Point<float> px) const { return {px.x / kPxPerMm, px.y / kPxPerMm}; }
	const char *paramOf(int control) const;
	float paramValue(const char *id) const;
	void setParamValue(const char *id, float v);
	void toggle(const char *id);

	Bbe362Processor &m_proc;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	int m_barInput = -1;
	int m_hoverBar = -1, m_hover = cNone, m_drag = cNone;
	bool m_help = false, m_dragInput = false;
	float m_dragStart = 0, m_dragStartValue = 0;
	std::array<float, 8> m_shown{};

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace bbe362
