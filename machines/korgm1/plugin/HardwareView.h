// The Korg M1's top surface as docs/panel.json measures it (tools/panel/measure.py, from a photo,
// built in), at 1.5 px/mm, with the bar every machine shares under it (host/PanelFrame.h):
//   - the panel keys, through the OS's switch matrix, with their lamps as the OS drives them;
//   - the LCD as the OS drives it, dot by dot from the HD44780's character ROM and its CGRAM;
//   - the VALUE slider and the joystick, into the OS's analog inputs; MASTER VOLUME;
//   - the 61 keys, into MIDI IN (velocity from where the key is clicked: nearer the front is harder);
//   - the brand marks (KORG, M1, the MUSIC WORKSTATION badge) only from the user's artwork.
#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/SyncList.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <map>
#include <vector>

namespace korgm1 {

class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 1.5f;
	static constexpr int kWidth = 1587;       // 1058 mm
	static constexpr int kPanelHeight = 534;  // 356 mm
	static constexpr int kBarHeight = 40;
	static constexpr int kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(KorgM1Processor &);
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
	// the panel as the processor has it now (the timer does this 30 times a second)
	void refreshForSnapshot() { timerCallback(); }
	// the rear's cables, left to right: the jack each is in, its tag's text and place (view pixels)
	struct RearCable {
		juce::Point<float> jack;
		juce::String text;
		bool main = false, on = true;   // on: the host has that output on
		juce::Rectangle<float> tag;
	};
	std::vector<RearCable> rearCables() const;
	void showRear(bool on) { m_rear = on; repaint(); }   // tools: the rear, as REAR shows it
	void showWhole(bool on) { m_whole = on; repaint(); } // tools: the whole unit, as WHOLE UNIT shows it

private:
	struct Legend {
		juce::String text;
		juce::Point<float> at;   // mm: the ink's centre (left or right edge by align)
		float cap = 1.9f;
		int align = 0;           // -1 left, 0 centre, 1 right
	};
	struct PanelKey {
		juce::String id;
		juce::Rectangle<float> mm;
		bool round = false;
		int row = 0, col = 0;
		int lampRow = -1, lampBit = -1;
		Legend label;
	};
	struct Slider {
		juce::String id;
		juce::Rectangle<float> slot;
		float capW = 0, capH = 0, top = 0, bottom = 0, scaleX0 = 0, scaleX1 = 0;
		std::vector<std::pair<float, float>> bars;
		std::vector<float> ticks;
		std::vector<Legend> labels;
		int adc = -1;               // the OS's analog input, or
		juce::String param;         // a plugin parameter
	};
	struct Logo {
		juce::String mark, label;
		juce::Rectangle<float> box;
	};
	enum class HitKind { None, Key, Slider, Joystick, Note, Power, Contrast, Jack };
	// the rear panel (REAR): its jacks (tooltips), POWER, the LCD's CONTRAST trimmer
	struct RearJack {
		juce::String id, tip;
		bool din = false;
		juce::Point<float> c;
		float d = 10;
		Legend label;
	};
	struct Hit {
		HitKind kind = HitKind::None;
		int index = -1;
	};

	void timerCallback() override;
	void load();
	juce::Rectangle<float> v(juce::Rectangle<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> v(juce::Point<float> mm) const { return mm * kPxPerMm; }
	// The camera on the top panel: the close-up on the controls (m_closeUp, mm) filling the panel
	// area, or the whole unit (WHOLE UNIT; the rear has its own). From the panel's px (1.5 px/mm,
	// the whole unit) to the view's.
	juce::AffineTransform camera() const;
	juce::Point<float> panelPx(juce::Point<float> viewPx) const;   // a mouse position, into the panel's px
	void repaintPanel(juce::Rectangle<float> px);                   // the panel's px
	Hit hitAt(juce::Point<float> px) const;
	juce::String tipFor(const Hit &h) const;
	juce::String status() const;

	void drawBody(juce::Graphics &g);
	void drawLegend(juce::Graphics &g, const Legend &l);
	void drawLcd(juce::Graphics &g);
	void drawKey(juce::Graphics &g, int i);
	void drawSlider(juce::Graphics &g, const Slider &s, float value, bool hover);
	void drawJoystick(juce::Graphics &g);
	void drawKeyboard(juce::Graphics &g);
	void drawBar(juce::Graphics &g);
	void drawRear(juce::Graphics &g);
	void drawRearCables(juce::Graphics &g);
	float rearTop() const { return (float(kPanelHeight) - m_rearH * kPxPerMm) / 2; }   // px

	// the keyboard: note i's outline (mm) and whether it's black
	juce::Rectangle<float> noteRect(int i, bool &black) const;
	int noteAt(juce::Point<float> mm, float &depth) const;
	float sliderValue(const Slider &s) const;
	void setSliderValue(const Slider &s, float value);
	void setJoystick(juce::Point<float> offsetMm);

	KorgM1Processor &m_proc;
	KorgM1Processor::PanelState m_state;
	std::vector<float> m_shownParams; // the parameters at the last tick
	bool m_shownParamsValid = false;
	std::vector<PanelKey> m_keys;
	std::vector<Slider> m_sliders;
	std::vector<Legend> m_texts;
	std::vector<std::pair<juce::Point<float>, juce::Point<float>>> m_lines;
	std::vector<std::pair<bool, juce::Rectangle<float>>> m_arrows;   // up?, box
	std::vector<Logo> m_logos;
	std::map<juce::String, lemus::Mark> m_marks;
	std::vector<float> m_ridges;
	juce::Rectangle<float> m_bezel, m_lcdFrame, m_lcdGlass, m_lcdText, m_slot, m_keybed, m_keysBox, m_stickHousing;
	Legend m_slotLabel;
	juce::Point<float> m_stickCentre, m_stick;
	float m_stickTravel = 9, m_blackLen = 99, m_blackW = 0.58f, m_cap = 1.9f, m_lineW = 0.4f;
	int m_firstNote = 36;
	bool m_rear = false, m_whole = false;
	int m_barSync = -1, m_barRear = -1, m_barWhole = -1;
	// the close-up: MASTER VOLUME to the numeric keys and the keyboard's upper half, in the panel
	// area's proportions (1058 x 356)
	juce::Rectangle<float> m_closeUp{122.0f, 76.0f, 675.0f, 227.1f};
	float m_rearH = 98, m_contrastD = 5.4f;
	std::array<bool, 2> m_outputsShown{};   // OUTPUT 3 and 4 on in the host, as last drawn
	std::vector<RearJack> m_jacks;
	std::vector<Legend> m_rearTexts;
	std::vector<std::pair<juce::Point<float>, juce::Point<float>>> m_rearLines;
	std::vector<juce::Point<float>> m_screws;
	std::vector<Logo> m_rearLogos;
	juce::Rectangle<float> m_power, m_acInlet, m_plate, m_rearSlot;
	Legend m_powerLabel, m_onOff, m_acLabel, m_rearSlotLabel, m_contrastLabel;
	juce::Point<float> m_contrast;
	std::map<juce::String, juce::Colour> m_col;

	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	lemus::panel::SyncList m_syncList;
	lemus::panel::Keys m_held;    // the panel keys
	lemus::panel::Keys m_notes;   // the 61 keys
	std::vector<int> m_velocity;  // per note, the velocity it was pressed with
	Hit m_hover, m_drag;
	int m_mouseKey = -1, m_mouseNote = -1, m_hoverBar = -1, m_octave = 0;
	float m_dragStartY = 0, m_dragStartValue = 0;
	bool m_help = false;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace korgm1
