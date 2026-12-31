#pragma once

#include "PanelDraw.h"
#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/SyncList.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace r100 {

// The R-100's top panel as docs/panel.json measures it (built in, read once): the LCD as the
// firmware writes it (drawn from the HD44780's character ROM), the keys, the eight COMMAND SELECT
// rockers (each an upper and a lower half), the eight pads, the LEDs, METRONOME VOLUME and STEREO
// VOLUME, and the print. REAR shows the back drawn flat, its jacks, cables and POWER
// (HardwareRear.cpp); SERVICE the main board, where the sound ROM changes (HardwareService.cpp). The
// brand marks come from the user's artwork (none without it). The bar every machine shares sits
// under it (host/PanelFrame.h).
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 2.2f;
	static constexpr int kBarHeight = 40;

	explicit HardwareView(R100Processor &);
	~HardwareView() override;

	int panelHeight() const { return m_panelHeight; }

	void paint(juce::Graphics &) override;
	void mouseMove(const juce::MouseEvent &) override;
	void mouseExit(const juce::MouseEvent &) override;
	void mouseDown(const juce::MouseEvent &) override;
	void mouseDrag(const juce::MouseEvent &) override;
	void mouseUp(const juce::MouseEvent &) override;
	void mouseDoubleClick(const juce::MouseEvent &) override;
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
	void mouseMagnify(const juce::MouseEvent &, float factor) override;
	bool keyPressed(const juce::KeyPress &) override;
	bool keyStateChanged(bool isKeyDown) override;
	void focusLost(FocusChangeType) override;

	// Tools and tests.
	void timerCallbackForTests() { timerCallback(); }
	enum class View { Front, Rear, Service };
	void show(View v);
	void showHelpForTests(bool on) { m_help = on; repaint(); }
	void hoverForTests(juce::Point<float> at) { setHover(at); }
	void clickBarForTests(juce::Point<float> at) { clickBar(at); }
	void clickRearForTests(juce::Point<float> at) { clickRear(at); }
	void clickRomForTests(juce::Point<float> at) { fitRom(romAt(at)); }
	void zoomForTests(float factor, juce::Point<float> about) { zoomBoard(factor, about); }
	juce::Rectangle<float> servicePillForTests() const { return m_bar[m_barService]; }
	bool rearShown() const { return m_rear; }
	juce::Point<float> jackForTests(const juce::String &name) const
	{
		for (const auto &j : m_jacks)
			if (j.name == name)
				return jackBox(j).getCentre();
		return {-1, -1};
	}
	juce::Point<float> romForTests(int kit) const { return romSlot(kit).getCentre(); }
	juce::Point<float> u24ForTests() const;
	int controlCount() const { return int(m_controls.size()); }

	// The computer keys: the control (index into the panel's controls) a typed key presses (as on a
	// US keyboard), -1 none.
	int controlForChar(juce::juce_wchar c) const;
	static std::vector<juce::String> helpLines();

private:
	// Something to press: a key, half a rocker or a pad.
	struct Control {
		int key = -1; // r100::Key, or -1 for a pad
		int pad = -1; // 0-7
		juce::String name;
		juce::StringArray legend;
		juce::Rectangle<float> box; // mm: what the mouse hits
		juce::Rectangle<float> body; // mm: what is drawn (a rocker's whole key for both halves)
		int rocker = 0;              // 1-8 for a rocker's half
		bool upper = false;
	};
	struct Led {
		juce::String name;
		int port = -1, bit = 0; // -1: not yet traced to a pin (drawn dark)
		juce::Point<float> c;
		bool green = false;
	};
	struct Knob {
		juce::String id, name;
		juce::Point<float> c;
		float d = 10;
		juce::RangedAudioParameter *param = nullptr;
	};
	struct Jack {
		juce::String name, kind;
		float x = 0, y = 0, d = 0;
		juce::Rectangle<float> box, opening; // mm: POWER's bezel and the rocker's opening
		int out = -1;                        // 0 L, 1 R, 2-9 OUTPUTS 1-8
		bool power = false, metronome = false;
	};

	void timerCallback() override;
	void paintFront(juce::Graphics &g);
	void drawFrontStill(juce::Graphics &g) const;
	void paintRear(juce::Graphics &g);
	void drawRearStill(juce::Graphics &g) const;
	void paintService(juce::Graphics &g);
	void drawBoardStill(juce::Graphics &g) const;
	bool onFront() const { return !m_rear && !m_service; }
	void drawLcd(juce::Graphics &g);
	void drawControl(juce::Graphics &g, size_t i);
	void drawKnob(juce::Graphics &g, const Knob &k, bool hover);
	void drawNoteSymbol(juce::Graphics &g, const juce::String &symbol, juce::Rectangle<float> mm, juce::Colour c) const;
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	void clickBar(juce::Point<float> at);
	void clickRear(juce::Point<float> at);
	juce::String status() const;
	juce::Colour colour(const juce::String &name) const;
	juce::Rectangle<float> toView(juce::Rectangle<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	static bool downIn(const R100Processor::Display &d, const Control &c);
	bool controlDown(const Control &c) const { return downIn(m_display, c); }
	int controlAt(juce::Point<float> mm) const;
	int knobAt(juce::Point<float> mm) const;
	int jackAt(juce::Point<float> p) const; // view px on the rear
	juce::Rectangle<float> jackBox(const Jack &j) const; // view px
	float rearScale() const;
	juce::Point<float> rearOrigin() const;
	bool cableIn(const Jack &j) const;
	juce::String jackTip(const Jack &j) const;
	// SERVICE: the board's view, and the ROM under the mouse: a kit's in the tray, or U24 on the board
	static constexpr int kOnBoard = R100Processor::kKits;
	float boardHeight() const;
	juce::AffineTransform boardToView() const;
	void clampPan();
	void zoomBoard(float factor, juce::Point<float> about); // factor 0: the whole board
	juce::Rectangle<float> romSlot(int kit) const;
	int romAt(juce::Point<float> p) const;
	bool overU24(juce::Point<float> p) const;
	int fitted() const;
	void fitRom(int kit);
	juce::String romTip(int rom) const;
	juce::Point<float> romTipAt(int rom) const;
	bool ledOn(const Led &l) const;

	R100Processor &m_proc;
	std::vector<Control> m_controls; // keys, rocker halves, pads
	std::vector<Led> m_leds;
	std::vector<Knob> m_knobs;
	std::vector<Jack> m_jacks;
	std::map<juce::String, lemus::Mark> m_logos;
	int m_width = 0, m_panelHeight = 0;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar;
	lemus::panel::SyncList m_syncList;
	int m_barSync = -1, m_barRear = -1, m_barService = -1;
	juce::RangedAudioParameter *m_kit = nullptr;

	int m_hoverControl = -1, m_hoverKnob = -1, m_hoverBar = -1, m_hoverJack = -1, m_hoverRom = -1;
	juce::Point<float> m_pan, m_dragPan;
	float m_zoom = 1;
	int m_dragRom = -1;
	bool m_dragBoard = false;
	draw::Still m_frontStill, m_rearStill, m_boardStill;
	int m_dragKnob = -1, m_mouseControl = -1;
	float m_dragStart = 0, m_dragValue = 0;
	bool m_soft = false; // Shift with the last pad press: a soft hit
	bool m_help = false, m_rear = false, m_service = false;
	R100Processor::Display m_display;
	// what the panel showed at the last tick: timerCallback repaints only what changed
	bool m_shownAny = false, m_shownPower = false, m_shownRom = false;
	lemus::panel::Sync m_shownSync = lemus::panel::Sync::Off;
	int m_shownKit = 0, m_shownOuts = 0;
	std::vector<float> m_shownKnobs;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace r100
