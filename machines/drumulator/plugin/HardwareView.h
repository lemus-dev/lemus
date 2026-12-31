#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/SyncList.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace drumulator {

// The Drumulator's top panel as docs/panel.json measures it (built in, read once): the two
// displays, MIX and METRONOME VOLUME, the slider, the 23 keys with their LEDs, RUN/STOP and the
// four pads, and the print, at 2.6 px/mm. REAR shows the back as the rear photograph has it: the
// case with its top seen beyond, POWER and the jacks, a cable in each output in use. The brand
// marks come from the user's artwork (none without it). The bar every machine shares sits under it
// (host/PanelFrame.h).
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 2.6f;
	static constexpr float kPanelW = 358.2f, kPanelH = 355.8f;
	static constexpr int kWidth = 931;        // 358 mm
	static constexpr int kPanelHeight = 925;  // 356 mm
	static constexpr int kBarHeight = 40;
	static constexpr int kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(DrumulatorProcessor &);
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
	void showRear(bool on) { m_rear = on; repaint(); }
	bool rearShown() const { return m_rear; }
	void hoverJackForTests(const juce::String &label);
	void showHelpForTests(bool on) { m_help = on; repaint(); }
	void showServiceForTests(bool on) { m_service = on; m_rear = false; repaint(); }
	void hoverForTests(const juce::String &id);
	// SERVICE: press an item as a click would (its id), and what the scope's readouts show
	void serviceClickForTests(const juce::String &id);
	float scopeHzForTests() const { return m_scope.hz; }
	void hoverChipForTests(int i) { m_hoverChip = i; repaint(); }
	float scopePpForTests() const { return m_scope.pp; }
	int keyCount() const { return int(m_keys.size()); }

	// The computer keys: the panel key a typed key (as on a US keyboard) presses, -1 none.
	static int keyForChar(juce::juce_wchar c);
	static std::vector<juce::String> helpLines();

private:
	struct PanelKey {
		juce::String id, label;
		int key = -1;               // drumulator::Key
		juce::Point<float> c;       // mm
		juce::Point<float> size;    // mm
		bool pad = false;
		int led = -1;               // its LED's bit in the LED latch, -1 none
		juce::Rectangle<float> hit() const { return {c.x - size.x / 2, c.y - size.y / 2, size.x, size.y}; }
	};
	struct Knob {
		juce::String id, label;
		juce::Point<float> c;
		float d = 20.9f;
		juce::RangedAudioParameter *param = nullptr;
	};

	void timerCallback() override;
	void paintTop(juce::Graphics &g);
	void paintRear(juce::Graphics &g);
	void paintService(juce::Graphics &g);
	// SERVICE (HardwareService.cpp): what can be clicked or dragged, in view px: the two trimmers'
	// tracks, their SET UP (the test points), the scope's probe, time base and volts
	struct ServiceItem {
		juce::String id, label;
		juce::Rectangle<float> r;
		juce::RangedAudioParameter *param = nullptr; // the trimmers
		int jumper = -1;                             // SET UP: 0 LT OSC, 1 MT OSC
		int action = 0;                              // the scope: 1 probe, 2 time base, 3 volts
		bool knob = false;                           // a trimmer on the board: a vertical drag turns it
	};
	std::vector<ServiceItem> serviceItems() const;
	int serviceAt(juce::Point<float> p) const;
	void serviceAction(const ServiceItem &it);
	void updateScope();
	void paintServiceBoard(juce::Graphics &g, juce::Rectangle<float> area);
	int boardChipAt(juce::Point<float> p) const; // docs/board.json's chip under p, -1 none
	int m_hoverChip = -1;
	struct Scope {
		bool have = false;
		std::vector<float> lo, hi; // a column per screen pixel, volts about the mean
		float pp = 0, hz = 0;
	} m_scope;
	std::vector<float> m_scopeBuf;
	int m_scopeTime = 2, m_scopeVolts = 4; // 0.5 ms, 1 V a division
	void drawDisplay(juce::Graphics &g, juce::Rectangle<float> mm, const uint8_t *digits);
	void drawDigit(juce::Graphics &g, juce::Rectangle<float> cell, uint8_t bits);
	void drawKnob(juce::Graphics &g, const Knob &k, bool hover);
	void drawSlider(juce::Graphics &g, bool hover);
	void drawKey(juce::Graphics &g, const PanelKey &k, bool hover);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	juce::String status() const;
	juce::Rectangle<float> view(juce::Rectangle<float> mm) const { return {mm.getX() * kPxPerMm, mm.getY() * kPxPerMm, mm.getWidth() * kPxPerMm, mm.getHeight() * kPxPerMm}; }
	juce::Point<float> view(juce::Point<float> mm) const { return mm * kPxPerMm; }
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }
	int keyAt(juce::Point<float> mm) const;
	int knobAt(juce::Point<float> mm) const;
	bool sliderAt(juce::Point<float> mm) const;
	juce::Rectangle<float> sliderCap() const;
	juce::Font legendFont(float mm) const;

	DrumulatorProcessor &m_proc;
	std::vector<PanelKey> m_keys;
	std::vector<Knob> m_knobs;
	juce::RangedAudioParameter *m_slider = nullptr, *m_sync = nullptr, *m_patterns = nullptr;
	juce::var m_panel;
	std::map<juce::String, lemus::Mark> m_logos;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	lemus::panel::SyncList m_syncList;
	int m_barSync = -1, m_barRear = -1, m_barService = -1;
	bool m_service = false;
	int m_hoverService = -1, m_dragService = -1;
	mutable std::map<float, double> m_oscCache; // trim -> the frequency it resonates at
	juce::Rectangle<float> m_powerRear; // the rear's POWER switch, rear mm
	float m_rearScale = 1, m_rearX = 0, m_rearTop = 0; // the rear view's px a mm and where rear mm 0,0 is
	juce::Point<float> toRearMm(juce::Point<float> p) const { return {(p.x - m_rearX) / m_rearScale, (p.y - m_rearTop) / m_rearScale}; }
	juce::Image m_rearBase;   // the rear's case and everything fixed on it, at the screen's pixel scale
	juce::Image m_boardImage; // SERVICE's board and its enlarged corner, the same
	// The rear's outputs: MIX OUT and the channel jacks (rear mm), as docs/panel.json has them.
	struct OutJack {
		int jack = -1; // drumulator::Jack, -1 MIX OUT
		juce::String label;
		juce::Point<float> c;
		bool phone = false;
	};
	std::vector<OutJack> m_outJacks;
	int outJackAt(juce::Point<float> p) const; // view px -> m_outJacks index, -1 none
	int m_hoverJack = -1;                      // m_outJacks index
	bool m_hoverPower = false;

	int m_hoverKey = -1, m_hoverKnob = -1, m_hoverBar = -1;
	bool m_hoverSlider = false;
	int m_dragKnob = -1, m_mouseKey = -1;
	bool m_dragSlider = false;
	float m_dragStart = 0, m_dragValue = 0;
	bool m_help = false, m_rear = false;
	juce::Point<float> m_mouse;
	DrumulatorProcessor::Display m_display;
	uint32_t m_flash = 0;
	// what the panel showed at the last tick: timerCallback repaints only what changed
	bool m_shownAny = false, m_shownPower = false, m_shownRom = false, m_shownSynced = false;
	uint32_t m_shownOutputs = 0;
	juce::String m_shownStatus;
	std::vector<float> m_shownParams;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace drumulator
