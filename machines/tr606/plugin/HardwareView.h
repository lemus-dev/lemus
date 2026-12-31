#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"
#include "host/SyncList.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <vector>

namespace tr606 {

// The TR-606's top panel, drawn from the measured layout (docs/panel.json, embedded as is) at
// 4 px/mm, with the plugin bar underneath. The level knobs, TEMPO and VOLUME drag vertically
// (shift for fine, double click resets); VOLUME's fully anticlockwise end is its POWER SW, OFF.
// TRACK/INSTRUMENT and MODE click or drag between detents, SCALE clicks or drags to its nearest
// position, keys press and release like the real ones, and the LEDs show the firmware's. The
// computer keyboard plays the panel keys; '?' lists them. SERVICE takes the panel off
// (HardwareService.cpp): the three boards with their parts where the service notes' drawing puts
// them, and the four trimmers.
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 4.0f;
	static constexpr float kPanelW = 300.0f, kPanelH = 144.36f;
	static constexpr int kPanelHeight = 578;
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = 1200, kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(TR606Processor &);
	~HardwareView() override;

	void showHelp(bool on) // the key list (?): tools' snapshots
	{
		m_showHelp = on;
		repaint();
	}
	void paint(juce::Graphics &) override;
	void mouseMove(const juce::MouseEvent &) override;
	void mouseExit(const juce::MouseEvent &) override;
	void mouseDown(const juce::MouseEvent &) override;
	void mouseDrag(const juce::MouseEvent &) override;
	void mouseUp(const juce::MouseEvent &) override;
	void mouseDoubleClick(const juce::MouseEvent &) override;
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
	void mouseMagnify(const juce::MouseEvent &, float scaleFactor) override;
	bool keyPressed(const juce::KeyPress &) override;
	bool keyStateChanged(bool isKeyDown) override;
	void focusLost(FocusChangeType) override;

	// One element of the panel (docs/panel.json): its type, id, the parameter it moves, its box in
	// panel millimetres and everything else as the JSON has it.
	struct Element {
		juce::String type, id, param, label;
		juce::Rectangle<float> box;
		juce::Point<float> centre;
		juce::var v;
	};
	static const std::vector<Element> &elements();

	// SERVICE (HardwareService.cpp). Tools (tr606plugintest): shown or not; a trimmer's row in view
	// px; a point of the boards in view px (panel mm, the switch board's folded out as drawn).
	void showService(bool on);
	bool serviceShown() const { return m_service; }
	static juce::Rectangle<float> serviceTrimRow(int i);
	juce::Point<float> servicePx(juce::Point<float> boardMm) const;
	void serviceView(float zoom, juce::Point<float> centreMm); // tools: zoomed onto a point of the boards

private:
	enum class HitKind { None, Knob, Switch, Slide, Key, BarSync, BarHelp, BarService, Board, Drawer, TrimRow, Trimmer };
	struct Hit {
		HitKind kind = HitKind::None;
		int index = -1; // element index
	};

	void timerCallback() override;
	Hit hitAt(juce::Point<float> px) const;

	void renderStatic(juce::Graphics &);
	void drawStaticElement(juce::Graphics &, const Element &);
	void drawKnob(juce::Graphics &, const Element &, float value, bool hover);
	void drawRotary(juce::Graphics &, const Element &, int position, bool hover);
	void drawSlide(juce::Graphics &, const Element &, int position, bool hover);
	void drawKey(juce::Graphics &, const Element &, bool down, bool hover);
	void drawLed(juce::Graphics &, const Element &, float level);
	void drawBar(juce::Graphics &);
	void drawHelp(juce::Graphics &);
	void drawTooltip(juce::Graphics &);

	float paramValue(const juce::String &id) const;
	void setParamValue(const juce::String &id, float v);
	int choiceIndex(const juce::String &id) const;
	int choiceCount(const juce::String &id) const;
	void setChoice(const juce::String &id, int index);
	juce::String tipText(const Element &) const;
	// A knob's rotation as drawn, 0-1: VOLUME sits at its OFF end while the power is off.
	float knobValue(const Element &) const;
	// A knob moved from the panel. VOLUME at its OFF end switches the 606 off, off it on again.
	void setKnob(const Element &, float v);
	// SCALE: its position in panel order (0 = "4", at the top) and the parameter's index (0 = "1").
	int slidePosition(const Element &) const;
	void setSlidePosition(const Element &, int position);
	int slideNearest(const Element &, juce::Point<float> mm) const;
	int keyOf(const Element &) const; // TR606Processor::Key, -1 if none
	void releaseAllKeys();
	float ledLevel(const Element &) const;
	const lemus::Mark *markAt(const juce::String &place) const; // a logo slot's mark, if the user has it
	juce::Point<float> mmAt(juce::Point<float> px) const;        // the panel mm under a point (SERVICE: on the boards)

	// SERVICE (HardwareService.cpp)
	juce::AffineTransform underside() const; // board mm -> view px at the zoom and pan
	void paintService(juce::Graphics &);
	void renderBoards(juce::Graphics &, const juce::AffineTransform &mmToPx); // the still parts
	void drawBoardsLive(juce::Graphics &, const juce::AffineTransform &mmToPx); // knobs, keys, LEDs, trimmers
	void drawDrawer(juce::Graphics &);
	Hit hitService(juce::Point<float> px) const;
	void serviceDown(const juce::MouseEvent &, const Hit &);
	void serviceDrag(const juce::MouseEvent &);
	void serviceUp(const juce::MouseEvent &);
	void serviceDoubleClick(const Hit &);
	void serviceWheel(const juce::MouseEvent &, const juce::MouseWheelDetails &, const Hit &);
	void zoomService(float factor, juce::Point<float> aboutPx);
	void clampPan();
	void applyService(bool rebuild); // m_svc to the processor: the clocks at once, the board when `rebuild`
	void setTrim(int i, double rotation, bool rebuild);
	juce::String serviceStatus() const;
	int partAt(juce::Point<float> px) const; // the board part under a point, -1 none
	bool offDefault() const { return m_svc.offDefault(); }

	TR606Processor &m_proc;
	std::map<juce::String, lemus::Mark> m_logos; // by mark: roland, drumatix, tr606, computer_controlled
	juce::Image m_static;
	float m_staticScale = 0;
	TR606Processor::Snapshot m_snap;
	// what the panel showed at the last tick: timerCallback repaints only what changed
	bool m_shownAny = false, m_shownRom = false;
	juce::String m_shownStatus, m_shownVoices;
	std::vector<float> m_shownParams;
	void barTexts(juce::String &status, juce::String &voices) const;
	Hit m_hover, m_drag;
	float m_dragStartValue = 0;
	juce::Point<float> m_dragStart;
	lemus::panel::Keys m_held; // by element: the keys held by the mouse and the computer keyboard
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	lemus::panel::SyncList m_syncList;
	int m_barSync = -1, m_barService = -1;
	bool m_showHelp = false;

	bool m_service = false;                // SERVICE: the panel off
	tr606::service::Settings m_svc;        // its trimmers as shown (the processor's, or being dragged)
	float m_zoom = 1.0f;                   // 1: the three boards whole
	juce::Point<float> m_pan;              // the view's offset at that zoom, px
	juce::Image m_boards;                  // the still parts at the zoom and pan
	float m_boardsZoom = 0, m_boardsScale = 0;
	juce::Point<float> m_boardsPan;
	bool m_panning = false;
	juce::Point<float> m_dragPan;
	double m_dragStartTrim = 0;
	int m_hoverPart = -1;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace tr606
