#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/Rack.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace matrix1000 {

// The Matrix-1000's front panel as docs/panel.json measures it (built in, read once): VOLUME, the
// fifteen keys, the six mode LEDs and the three-digit display as the firmware lights them, POWER,
// every printed legend; the brand marks from the user's artwork (none without it). The bar every
// machine shares sits under it (host/PanelFrame.h).
class HardwareView : public juce::Component, private juce::Timer {
public:
	// 2.6 px/mm, as the other 19" panels: 1255 px wide at scale 1.
	static constexpr float kPxPerMm = lemus::rack::kPxPerMm;
	static constexpr int kWidth = lemus::rack::kWidth;
	static constexpr int kPanelHeight = lemus::rack::panelHeight(43.6f);
	static constexpr int kBarHeight = 40;
	static constexpr int kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(Matrix1000Processor &);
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
	// The pointer over a control: "volume", "power" or a key's panel.json id ("key5", "enter").
	void hoverForTests(const juce::String &id);
	void showHelpForTests(bool on);
	int controlCount() const { return int(m_keys.size()) + 2; }
	int unmappedControls() const { return m_volume == nullptr ? 1 : 0; }
	bool typeForTests(const juce::KeyPress &k) { return keyPressed(k); }
	bool keyDown(int key) const { return m_held.down(key); }

private:
	struct Text {
		juce::String text;
		float x = 0, y = 0, cap = 1.5f; // mm: centre, cap-height centre, cap height
		juce::Colour colour;
	};
	struct Key {
		juce::String id, name, computer;
		juce::Rectangle<float> box; // mm
		Text legend;
	};
	struct Layer {
		juce::Colour colour;
		juce::Path path;
	};

	void timerCallback() override;
	void buildStatic();
	void addFill(juce::Colour c, const juce::Path &p);
	void paintPanel(juce::Graphics &g);
	void drawKnob(juce::Graphics &g, bool hover) const;
	void drawKey(juce::Graphics &g, const Key &k, bool down, bool hover) const;
	void drawDisplay(juce::Graphics &g) const;
	void drawLed(juce::Graphics &g, juce::Point<float> c, float d, bool lit) const;
	void drawPower(juce::Graphics &g, bool hover) const;
	void drawMarks(juce::Graphics &g) const;
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	juce::String status() const;
	void setHover(juce::Point<float> at);
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	bool onKnob(juce::Point<float> mm) const;
	bool onPower(juce::Point<float> mm) const;
	int keyAt(juce::Point<float> mm) const;
	uint64_t signature() const;

	Matrix1000Processor &m_proc;
	juce::RangedAudioParameter *m_volume = nullptr;
	std::vector<Layer> m_layers;
	std::vector<Key> m_keys; // in matrix1000::Board::Key order
	std::vector<juce::Rectangle<int>> m_displayAreas;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};

	int m_hoverKey = -1, m_hoverBar = -1;
	bool m_hoverKnob = false, m_hoverPower = false;
	bool m_dragKnob = false;
	int m_mouseKey = -1;
	float m_dragStart = 0, m_dragValue = 0;
	bool m_help = false, m_focused = false;
	Matrix1000Processor::Display m_display;
	uint64_t m_signature = 0;
	juce::Image m_static;
	float m_staticScale = 0;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace matrix1000
