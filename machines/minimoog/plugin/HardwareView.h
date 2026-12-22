#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <vector>

namespace minimoog {

// The Minimoog Model D seen from above with its front panel raised, drawn from the measured layout
// (docs/panel.json, embedded as is) at 1.8 px/mm: the front panel (its own frame, straight-on) over
// the lower deck (the name board, the left-hand controller and the 44 keys), placed as the file's
// frames.placement says, with a slim plugin bar underneath. Knobs drag (shift for fine, double
// click resets, or the mouse wheel); the RANGE and WAVEFORM switches turn to their detents (drag
// round, click to step); rockers toggle; the PITCH and MOD. wheels roll and stay where they are
// left (PITCH has its centre detent); keys play while held (a right-click holds one until clicked
// again) and show the keys MIDI holds. The computer keyboard plays the keys; '?' lists them. The
// bar's EXT IN says what INPUT EXT. SIGNAL takes, the DAW's sidechain or the owners' feedback
// cable from PHONES (a click on PHONES toggles it too; the orange cable shows, down from PHONES
// and off the case's right-hand end). REAR turns it round: the rear's jack strip (panel.json's
// "rear"), where INPUT EXT. SIGNAL has that cable's other end, or the DAW's blue one while the
// sidechain is routed; a click on it switches them. In the standalone app EXT IN clicks through
// OFF (nothing in INPUT EXT. SIGNAL), PHONES (that cable) and ON (your audio input, the blue
// cable), as INPUT EXT. SIGNAL does; an input picked in the app's Options is ON.
class HardwareView : public juce::Component, private juce::Timer {
public:
	static constexpr float kPxPerMm = 1.8f;
	// The view in millimetres: the deck's frame across (718.86 mm), the panel's frame (198.3 mm)
	// above the deck's (230.05 mm). The panel's x 0 sits at deck x kPanelX.
	static constexpr float kViewW = 718.86f, kViewH = 428.35f;
	static constexpr float kPanelX = 14.94f, kDeckY = 198.3f;
	static constexpr int kPanelHeight = 771;
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = 1294, kHeight = kPanelHeight + kBarHeight;

	explicit HardwareView(MinimoogProcessor &);
	~HardwareView() override;

	void paint(juce::Graphics &) override;
	// The window is being resized (the editor scales the view): the cached drawing is stretched
	// meanwhile and redrawn at the new scale once resizing has stopped.
	void resizing() { m_resizedAt = juce::Time::getMillisecondCounter(); }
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

	// One element of docs/panel.json: its type, id, parameter hint and label, its box and centre in
	// view millimetres (`off` moves its own frame's coordinates there), and the JSON as it is.
	struct Element {
		juce::String type, id, param, label;
		juce::Point<float> off;
		juce::Rectangle<float> box;
		juce::Point<float> centre;
		juce::var v;
		juce::Path outline;        // a key's top, in view mm
		const char *paramId = nullptr; // the processor's parameter, for knobs, switches and rockers
		int key = -1;              // a key: 0 (low F) .. 43
	};
	static const std::vector<Element> &elements();
	// Empty if the view's frames (kViewW, kViewH, kPanelX, kDeckY) are panel.json's frames and
	// placement; what differs otherwise.
	static juce::String layoutMismatch();
	// The processor's parameter a panel.json parameter hint moves, or null.
	static const char *paramIdOf(const juce::String &panelParam);
	// tools: the computer keyboard's octave (-2 .. 1), the help shown
	void setOctave(int o) { m_octave = juce::jlimit(-2, 1, o); repaint(); }
	void showHelp(bool on) { m_showHelp = on; repaint(); }
	void timerCallbackForTests() { timerCallback(); }
	// the bar's EXT IN pill, view mm (a click toggles the PHONES-to-EXT cable)
	juce::Point<float> extInPill() const { return m_bar[m_barExt].getCentre() / kPxPerMm; }
	void showRear(bool on) { m_rear = on; m_hover = {}; repaint(); }
	juce::Point<float> rearPill() const { return m_bar[m_barRear].getCentre() / kPxPerMm; } // view mm
	static juce::Point<float> rearJackCentre(const juce::String &id); // view mm; (-1, -1) if none
	bool rearShown() const { return m_rear; }

private:
	enum class HitKind { None, Knob, Switch, Rocker, Wheel, Key, Bar, Jack, RearJack };
	struct Hit {
		HitKind kind = HitKind::None;
		int index = -1; // element; Bar: the bar's item (or Bar::kHelp); RearJack: the rear's jack
	};

	void timerCallback() override;
	Hit hitAt(juce::Point<float> px) const;

	void renderStatic(juce::Graphics &);
	void renderRear(juce::Graphics &);
	void drawCable(juce::Graphics &); // the front: the PHONES-to-EXT cable when it's in; the rear: it, or the DAW's when routed
	bool clickable(const Hit &) const;
	// The host's cable in INPUT EXT. SIGNAL: the DAW's once its sound comes in, or in the standalone
	// app your audio input while it's on.
	bool hostIn() const { return m_proc.standalone() ? m_proc.standaloneInputOn() : m_proc.sideChainIn(); }
	// The standalone app's EXT IN: 0 OFF, 1 PHONES, 2 ON. stepExt: one on (OFF, PHONES, ON, OFF).
	int appExt() const;
	void stepExt();
	void setPhones(bool in);
	void followInput(); // an input picked in the app's Options: ON, the cable from PHONES out
	juce::String jackTip(const Hit &, juce::Point<float> &at) const; // at: under the jack, view mm
	void drawStaticElement(juce::Graphics &, const Element &);
	void drawKnob(juce::Graphics &, const Element &, float angleDeg, bool hover);
	const juce::Image &capImage(float d, juce::Colour cap);
	void drawRocker(juce::Graphics &, const Element &, bool onSidePressed, bool hover);
	void drawLamp(juce::Graphics &, const Element &, bool lit);
	void drawWheel(juce::Graphics &, const Element &, float value, bool hover);
	void drawKey(juce::Graphics &, const Element &, bool down, bool hover);
	void drawBar(juce::Graphics &);
	void drawHelp(juce::Graphics &);
	void drawTooltip(juce::Graphics &);
	juce::String status() const;

	float paramValue(const char *id) const;
	void setParamValue(const char *id, float v);
	juce::String paramText(const char *id) const;
	int detentOf(const Element &) const;
	void setDetent(const Element &, int detent);
	float knobAngle(const Element &) const;
	bool rockerOnSidePressed(const Element &) const;
	float wheelValue(const Element &) const;
	void setWheel(const Element &, float value);
	void pressKey(int key, bool down); // m_held's: the processor's key
	void beginGesture(const char *id);
	void endGesture(const char *id);

	MinimoogProcessor &m_proc;
	std::vector<int> m_knobs, m_rockers, m_wheels, m_lamps; // element indices
	std::vector<int> m_keyElement;                            // by key
	std::map<juce::String, lemus::Mark> m_logos; // by the logo elements' "logo" ids

	juce::Image m_static;
	float m_staticScale = 0;
	std::map<int, juce::Image> m_caps; // the knobs' aluminium inserts, by diameter (0.01 mm)
	float m_capPxPerMm = 0;
	uint32_t m_resizedAt = 0;
	float m_lastPhys = 1; // the physical scale the view was last painted at

	MinimoogProcessor::Snapshot m_snap;
	std::vector<float> m_shown; // the parameter values as last drawn, to repaint when the host moves one
	Hit m_hover, m_drag;
	float m_dragStartValue = 0;
	juce::Point<float> m_dragStart;
	bool m_dragMoved = false;
	int m_mouseKey = -1;                  // the key held by the mouse
	lemus::panel::Keys m_held;            // the keys the view holds (mouse, right-click latch, computer keys)
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	int m_barExt = -1, m_barRear = -1;
	int m_phonesJack = -1; // the PHONES jack's element
	bool m_hostShown = false;     // the host's audio in INPUT EXT. SIGNAL, as last drawn
	bool m_inputWasOn = false;    // the standalone app's input at the last followInput()
	bool m_rear = false;          // the rear shown
	bool m_staticRear = false;    // m_static holds the rear
	// The wheels as the view last set them, shown until the processor's snapshot has them (it
	// shows MIDI's moves after that).
	float m_pitch = 0.5f, m_mod = 0;
	bool m_pitchPending = false, m_modPending = false;
	int m_octave = 0;                     // the computer keyboard's octave
	bool m_showHelp = false;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};

} // namespace minimoog
