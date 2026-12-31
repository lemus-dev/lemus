#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/SyncList.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace tr707 {

// The TR-707's top panel as docs/panel.json measures it (built in, read once), at 3.2 px/mm: the
// LCD as the firmware drives it (its segments over the grid printed on the glass), the keys and
// pads, the LEDs, the eleven sliders and VOLUME, TEMPO, the cartridge slot (a click puts the M-64C
// in or takes it out), and the print. REAR shows the back drawn flat: the jacks (a click plugs a
// cable into an individual out or pulls it), START/STOP's footswitch, POWER. SERVICE shows the voicing
// board with every part, its trimmers turning, and beside it the trimmers, the resonator, the LCD's
// reading and the procedure (HardwareService.cpp). The brand marks come from the user's artwork
// (none without it). The bar every machine shares sits under it (host/PanelFrame.h).
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 3.2f;
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = 1216, kPanelHeight = 800; // 380 x 250 mm
	static constexpr int kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(TR707Processor &);
	~HardwareView() override;

	void paint(juce::Graphics &) override;
	void mouseMove(const juce::MouseEvent &) override;
	void mouseExit(const juce::MouseEvent &) override;
	void mouseDown(const juce::MouseEvent &) override;
	void mouseDrag(const juce::MouseEvent &) override;
	void mouseUp(const juce::MouseEvent &) override;
	void mouseDoubleClick(const juce::MouseEvent &) override;
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
	void mouseMagnify(const juce::MouseEvent &, float scale) override;
	bool keyPressed(const juce::KeyPress &) override;
	bool keyStateChanged(bool isKeyDown) override;
	void modifierKeysChanged(const juce::ModifierKeys &) override;
	void focusLost(FocusChangeType) override;

	// Tools and tests.
	void timerCallbackForTests() { timerCallback(); }
	void showRear(bool on)
	{
		m_rear = on;
		m_service = false;
		repaint();
	}
	void showServiceForTests(bool on)
	{
		m_service = on;
		m_rear = false;
		repaint();
	}
	void zoomBoardForTests(float zoom, juce::Point<float> about)
	{
		zoomBoard(zoom / m_zoom, about);
		m_viewChangedAt = 0;
	}
	juce::Point<float> boardTrimCentreForTests(int i) const;
	void showHelpForTests(bool on)
	{
		m_help = on;
		repaint();
	}
	void hoverForTests(juce::Point<float> at) { setHover(at); }
	juce::Point<float> jackCentreForTests(const juce::String &name) const;
	int keyCount() const { return int(m_keys.size()); }
	// The panel key (index into the panel's keys) a typed key presses (as on a US keyboard), -1 none.
	int controlForChar(juce::juce_wchar c) const;
	// The panel's key for a tr707::Key, -1 none.
	int keyIndex(int key) const;
	static std::vector<juce::String> helpLines(bool standalone = false); // the standalone app's, or a DAW's

private:
	struct PanelKey {
		int key = -1; // tr707::Key
		juce::String name;
		juce::Rectangle<float> box; // mm
		bool big = false, pad = false;
	};
	struct Led {
		int led = -1;        // tr707::Led, or -1 the cartridge's
		juce::Rectangle<float> box, window; // mm
	};
	struct Slider {
		juce::String id, name;
		float x = 0, top = 0, bottom = 0; // mm: the cap's line from MAX to MIN
		juce::Point<float> cap;           // its size
		juce::Rectangle<float> channel;
		bool volume = false;
		juce::RangedAudioParameter *param = nullptr;
		juce::Rectangle<float> capBox() const;
	};
	struct Jack {
		juce::String name, kind, role, label;
		juce::Point<float> c; // rear mm
		float d = 0, h = 0, ly = 0;
		int out = -1; // an individual out: its channel
	};
	enum class Hit { None, Key, Slider, Knob, Cartridge, Jack, Bar, Service, BoardTrim, Pan };

	void timerCallback() override;
	std::vector<float> look() const;
	// The panel at `px` view pixels a millimetre, its top-left at `origin`.
	void paintPanel(juce::Graphics &g, juce::Point<float> origin, float px);
	void renderStatic(juce::Graphics &g); // in mm
	void drawLcdPrint(juce::Graphics &g);
	void drawLcd(juce::Graphics &g);
	void drawKey(juce::Graphics &g, const PanelKey &k, bool down, bool hover);
	void drawSlider(juce::Graphics &g, const Slider &s, bool hover);
	void drawKnob(juce::Graphics &g, bool hover);
	void drawCartridge(juce::Graphics &g, bool hover);
	void paintRear(juce::Graphics &g);
	void drawRearCables(juce::Graphics &g);
	void paintService(juce::Graphics &g);
	void paintServiceDrawer(juce::Graphics &g);
	void drawBar(juce::Graphics &g);
	void drawTip(juce::Graphics &g);
	void setHover(juce::Point<float> at);
	juce::String status() const;
	juce::Colour colour(const juce::String &name) const;

	// Where the panel is drawn (the whole view).
	float panelPx() const;
	juce::Point<float> panelOrigin() const;
	juce::Point<float> toMm(juce::Point<float> p) const { return (p - panelOrigin()) / panelPx(); }
	juce::Point<float> toView(juce::Point<float> mm) const { return panelOrigin() + mm * panelPx(); }
	bool onPanel(juce::Point<float> p) const;
	int keyAt(juce::Point<float> mm) const;
	int sliderAt(juce::Point<float> mm) const;
	bool knobAt(juce::Point<float> mm) const;
	bool cartridgeAt(juce::Point<float> mm) const;
	// the rear
	float rearScale() const;
	juce::Point<float> rearOrigin() const;
	juce::Rectangle<float> jackBox(const Jack &j) const; // view px
	int jackAt(juce::Point<float> p) const;
	// SERVICE (HardwareService.cpp)
	struct ServiceItem {
		juce::String id, name;
		juce::Rectangle<float> r; // view px
		juce::RangedAudioParameter *param = nullptr;
	};
	std::vector<ServiceItem> serviceItems() const;
	int serviceAt(juce::Point<float> p) const;
	// the board: board mm -> view px at a zoom and pan; the trimmer (0-2) under a point
	juce::AffineTransform boardToView(float zoom, juce::Point<float> pan) const;
	void clampPan();
	void zoomBoard(float factor, juce::Point<float> about);
	void wholeBoard();
	bool onBoardCanvas(juce::Point<float> p) const;
	int boardTrimAt(juce::Point<float> p) const;
	static juce::Rectangle<int> readingArea();

	TR707Processor &m_proc;
	juce::var m_panel;
	std::vector<PanelKey> m_keys;
	std::vector<Led> m_leds;
	std::vector<Slider> m_sliders;
	std::vector<Jack> m_jacks;
	std::map<juce::String, lemus::Mark> m_logos;
	lemus::panel::Keys m_held;
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	lemus::panel::SyncList m_syncList;
	int m_barSync = -1, m_barRear = -1, m_barService = -1;
	juce::RangedAudioParameter *m_sync = nullptr, *m_patterns = nullptr, *m_tempo = nullptr;

	juce::Image m_static; // the panel's still parts, at the screen's resolution
	float m_staticScale = 0;

	Hit m_hover = Hit::None, m_drag = Hit::None;
	int m_hoverIndex = -1, m_dragIndex = -1, m_mouseKey = -1;
	float m_dragStart = 0, m_dragValue = 0;
	bool m_footDown = false, m_shiftHeld = false;
	bool m_help = false, m_rear = false, m_service = false;
	TR707Processor::Display m_display;
	// SERVICE's board: its zoom and pan, and its pictures (the whole board; the view zoomed, once still)
	float m_zoom = 1;
	juce::Point<float> m_pan, m_panFrom;
	juce::uint32 m_viewChangedAt = 0;
	juce::Image m_boardBase, m_boardDetail;
	float m_boardBaseScale = 0, m_detailZoom = 0, m_detailScale = 0;
	juce::Point<float> m_detailPan;
	std::vector<float> m_look; // look(): at the last tick

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace tr707
