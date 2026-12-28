// The E-mu Proteus/1 XR's front panel as docs/panel.json measures it (from photos, built in), at
// 2.6 px/mm, with the bar every machine shares under it (host/PanelFrame.h):
//   - MASTER, EDIT, ENTER and CURSOR, on the MFP's GPIP lines (docs/research.md, "Panel"), and
//     their LEDs from the latch at B00001, with MIDI's;
//   - the 2 x 16 LCD module as the firmware writes it, dot by dot from the HD44780's character
//     ROM, its contrast from the firmware's VIEWING ANGLE ladder;
//   - the DATA ENTRY knob (drag round it or the wheel: detents into the encoder's quadrature);
//   - VOLUME (the pot the firmware reads through a one-shot), POWER;
//   - the brand marks only from the user's artwork.
#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/Rack.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace proteus {

class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = lemus::rack::kPxPerMm;
	static constexpr int kWidth = lemus::rack::kWidth;
	static constexpr int kPanelHeight = lemus::rack::panelHeight(44.45f);
	static constexpr int kBarHeight = 40;
	static constexpr int kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(ProteusProcessor &);
	~HardwareView() override { stopTimer(); }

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
	void refreshForSnapshot() { timerCallback(); }
	void showHelpForTests(bool on) { m_help = on; repaint(); }

private:
	struct Legend {
		juce::String text;
		juce::Rectangle<float> box;   // mm: the ink's box
		juce::Colour colour;
	};
	struct Button {
		juce::String id, name;
		int key = 0;                  // proteus::Board::Key
		juce::Rectangle<float> box;   // mm
		bool round = false;
		int led = -1;                 // its LED's bit in PanelState::leds, or -1
		juce::Point<float> ledC;
		float ledD = 3.0f;
		juce::Rectangle<float> ledWindow, ledLens;   // mm, empty for a round LED
		juce::Colour cap;
	};
	enum class HitKind { None, Button, Data, Volume, Power };
	struct Hit {
		HitKind kind = HitKind::None;
		int index = -1;
	};

	void timerCallback() override;
	void load();
	static juce::Rectangle<float> v(juce::Rectangle<float> mm) { return mm * kPxPerMm; }
	static juce::Point<float> v(juce::Point<float> mm) { return mm * kPxPerMm; }
	Hit hitAt(juce::Point<float> px) const;
	juce::String tipFor(const Hit &h) const;
	juce::String status() const;
	float param(const char *id) const;
	void setParam(const char *id, float value);
	juce::Colour col(const juce::String &name) const;

	void drawPanel(juce::Graphics &g);
	void drawLegend(juce::Graphics &g, const Legend &l);
	void drawLcd(juce::Graphics &g);
	void drawButton(juce::Graphics &g, int i);
	void drawKnob(juce::Graphics &g, juce::Point<float> c, float d, float capD, float wellD, float angle, bool index, bool hover);
	void drawLed(juce::Graphics &g, juce::Point<float> c, float d, juce::Rectangle<float> window, juce::Rectangle<float> lens, bool on,
	             const juce::String &colourKey);
	void drawRibs(juce::Graphics &g);
	void drawBar(juce::Graphics &g);

	// what the panel showed at the last full repaint, besides the LCD's dots
	struct Shown {
		bool powered = false, lcdOn = false;
		uint8_t leds = 0xff;
		int angle = 99;
		float volume = -1;
		bool roms = false;
		bool operator==(const Shown &o) const
		{
			return powered == o.powered && lcdOn == o.lcdOn && leds == o.leds && angle == o.angle && volume == o.volume && roms == o.roms;
		}
	};

	ProteusProcessor &m_proc;
	ProteusProcessor::PanelState m_state;
	Shown m_shown;
	std::map<juce::String, juce::Colour> m_col;
	std::vector<Button> m_buttons;
	std::vector<Legend> m_texts;
	std::vector<juce::Rectangle<float>> m_rules;
	std::vector<std::pair<juce::String, juce::Rectangle<float>>> m_logos;   // mark, box (mm)
	std::vector<juce::Rectangle<float>> m_ears, m_slots, m_screws, m_vents;
	struct Rib {
		float y0, y1, x0, x1;
		std::vector<std::pair<float, float>> breaks;
	};
	std::vector<Rib> m_ribs;   // the moulded ridges: a dark line at y0, a highlight at y1
	juce::Rectangle<float> m_namePanel, m_badgeFrame, m_midiWindow, m_midiLens;
	float m_volWellD = 0, m_dataWellD = 0, m_volDotD = 1.9f, m_volDotR = 3.5f;
	juce::Rectangle<float> m_plate, m_lcdBezel, m_lcdGlass, m_lcdActive, m_power;
	float m_cellW = 2.95f, m_cellH = 5.55f, m_dotW = 0.55f, m_dotH = 0.65f;
	juce::Point<float> m_volC, m_dataC, m_midiC;
	float m_volD = 14, m_volCapD = 12, m_dataD = 20, m_dataCapD = 18, m_midiD = 3;
	float m_dataAngle = 0;   // the data knob's index, where it was left (radians)

	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	lemus::panel::Keys m_held;
	Hit m_hover, m_drag;
	int m_mouseButton = -1, m_hoverBar = -1;
	float m_dragStartY = 0, m_dragStartValue = 0, m_dataRemainder = 0;
	bool m_help = false;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace proteus
