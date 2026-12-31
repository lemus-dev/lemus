// SYNC's button on the machines that play stored patterns from MIDI notes: a click opens the list of its settings.
// Header only, as PanelFrame.h is; apart from it because this one sets a plugin's parameters.
#pragma once

#include "PanelFrame.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <utility>
#include <vector>

namespace lemus::panel {

// Sets both, each only if it changes. What goes on goes on first: with both on it is PATTERN, so the machine never sees OFF between the two.
inline void setSync(juce::RangedAudioParameter *host, juce::RangedAudioParameter *patterns, Sync to)
{
	const auto set = [](juce::RangedAudioParameter *p, bool on) {
		if (p == nullptr || (p->getValue() >= 0.5f) == on)
			return;
		p->beginChangeGesture();
		p->setValueNotifyingHost(on ? 1.0f : 0.0f);
		p->endChangeGesture();
	};
	if (to == Sync::Host)
		set(host, true);
	if (to == Sync::Pattern)
		set(patterns, true);
	if (to != Sync::Host)
		set(host, false);
	if (to != Sync::Pattern)
		set(patterns, false);
}

// SYNC's pill on such a machine: a click opens the list of its settings (SyncList), so none is passed on the way to another.
inline void drawSyncPill(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &text, bool on, bool hover, const Mono &mono)
{
	drawPill(g, r, {}, on, hover, mono);
	g.setColour(on ? col::inkOn : col::ink);
	g.setFont(mono(12.0f, 1));
	g.drawText(text, r.withTrimmedRight(16), juce::Justification::centred);
	juce::Path arrow;
	const float x = r.getX() + (r.getWidth() - 16 + juce::GlyphArrangement::getStringWidth(mono(12.0f, 1), text)) / 2 + 7, y = r.getCentreY() - 2;
	arrow.addTriangle(x, y, x + 8, y, x + 4, y + 5);
	g.fillPath(arrow);
}

// The list, over the pill and the panel. While it is open it has the panel's mouse: a click on a line picks it, one anywhere else
// or Escape closes the list and does nothing more. A click outside the panel closes it too. A member of the panel's view, in its
// coordinates.
class SyncList final : public juce::Component, public juce::KeyListener {
public:
	struct Line {
		juce::String text;
		bool on = false; // as it is set now
		std::function<void()> pick;
	};
	~SyncList() override { close(); }

	void open(juce::Component &panel, juce::Rectangle<float> pill, std::vector<Line> lines, Mono mono)
	{
		close();
		m_lines = std::move(lines);
		m_mono = std::move(mono);
		m_over = -1;
		float width = pill.getWidth();
		for (const auto &l : m_lines)
			width = juce::jmax(width, kText + juce::GlyphArrangement::getStringWidth(m_mono(12.0f, 1), l.text) + 2 * kPad + 8);
		const float height = kLine * float(m_lines.size()) + 2 * kPad;
		m_box = {pill.getX(), juce::jmax(2.0f, pill.getY() - 4 - height), width, height};
		m_panel = &panel;
		setBounds(panel.getLocalBounds());
		panel.addAndMakeVisible(this);
		panel.addKeyListener(this);
		juce::Desktop::getInstance().addGlobalMouseListener(&m_anywhere);
	}
	void close()
	{
		if (m_panel == nullptr)
			return;
		juce::Desktop::getInstance().removeGlobalMouseListener(&m_anywhere);
		m_panel->removeKeyListener(this);
		m_panel->removeChildComponent(this);
		m_panel = nullptr;
	}
	bool isOpen() const { return m_panel != nullptr; }
	// A click on any component of the plugin's. (The panel's own is the one that opened the list.)
	void clicked(const juce::Component *on)
	{
		if (on != this && on != m_panel)
			close();
	}
	const std::vector<Line> &lines() const { return m_lines; }
	juce::Rectangle<float> area(int i) const { return {m_box.getX() + kPad, m_box.getY() + kPad + kLine * float(i), m_box.getWidth() - 2 * kPad, kLine}; }

	void paint(juce::Graphics &g) override
	{
		g.setColour(col::overlay.withAlpha(1.0f));
		g.fillRoundedRectangle(m_box, 6);
		g.setColour(col::border.brighter(0.15f));
		g.drawRoundedRectangle(m_box.reduced(0.5f), 6, 1);
		g.setFont(m_mono(12.0f, 1));
		for (int i = 0; i < int(m_lines.size()); ++i) {
			const auto &l = m_lines[size_t(i)];
			const auto r = area(i);
			if (l.on || i == m_over) {
				g.setColour(l.on ? col::pillOn : col::pillHover);
				g.fillRoundedRectangle(r, 4);
			}
			g.setColour(l.on ? col::inkOn : col::ink);
			if (l.on) {
				juce::Path tick;
				const float x = r.getX() + 8, y = r.getCentreY();
				tick.startNewSubPath(x, y);
				tick.lineTo(x + 3, y + 3.5f);
				tick.lineTo(x + 8.5f, y - 4);
				g.strokePath(tick, juce::PathStrokeType(1.5f));
			}
			g.drawText(l.text, r.withTrimmedLeft(kText), juce::Justification::centredLeft);
		}
	}
	void mouseMove(const juce::MouseEvent &e) override { over(at(e.position)); }
	void mouseExit(const juce::MouseEvent &) override { over(-1); }
	void mouseDown(const juce::MouseEvent &e) override
	{
		const int i = at(e.position);
		const auto pick = i >= 0 ? m_lines[size_t(i)].pick : std::function<void()>();
		auto *panel = m_panel;
		close();
		if (pick)
			pick();
		if (panel != nullptr)
			panel->repaint();
	}
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override {} // (not the panel's under it)

	using juce::Component::keyPressed;
	bool keyPressed(const juce::KeyPress &k, juce::Component *) override
	{
		if (k.getKeyCode() != juce::KeyPress::escapeKey)
			return false;
		close();
		return true;
	}

private:
	struct Anywhere final : juce::MouseListener {
		explicit Anywhere(SyncList &l) : list(l) {}
		void mouseDown(const juce::MouseEvent &e) override { list.clicked(e.eventComponent); }
		SyncList &list;
	};
	static constexpr float kPad = 5, kLine = 27, kText = 24;
	int at(juce::Point<float> p) const
	{
		for (int i = 0; i < int(m_lines.size()); ++i)
			if (area(i).contains(p))
				return i;
		return -1;
	}
	void over(int i)
	{
		if (i != std::exchange(m_over, i))
			repaint();
	}

	Anywhere m_anywhere{*this};
	std::vector<Line> m_lines;
	Mono m_mono;
	juce::Rectangle<float> m_box;
	juce::Component *m_panel = nullptr;
	int m_over = -1;
};

// The list's lines: OFF, HOST (not in the app) and PATTERN (`plays`: the machine has the ROM it needs for that). With `step`, HOST
// has a line for each of its choices, how much of the DAW's beat a step of the sequence takes (they go from long to short, the list
// the other way), and PATTERN starts at `sixteenth`, its 1/16: set after it, as HOST's is before, so HOST never runs at another.
inline std::vector<SyncList::Line> syncLines(juce::RangedAudioParameter *host, juce::RangedAudioParameter *patterns, Sync is, bool standalone, bool plays,
                                             juce::AudioParameterChoice *step = nullptr, int sixteenth = 0)
{
	const auto pick = [host, patterns, step](Sync to, int choice) {
		return [host, patterns, step, to, choice] {
			if (to == Sync::Pattern)
				setSync(host, patterns, to);
			if (step != nullptr && choice >= 0 && step->getIndex() != choice) {
				step->beginChangeGesture();
				step->setValueNotifyingHost(step->convertTo0to1(float(choice)));
				step->endChangeGesture();
			}
			if (to != Sync::Pattern)
				setSync(host, patterns, to);
		};
	};
	std::vector<SyncList::Line> lines{{"OFF", is == Sync::Off, pick(Sync::Off, -1)}};
	if (!standalone && step == nullptr)
		lines.push_back({"HOST", is == Sync::Host, pick(Sync::Host, -1)});
	if (!standalone && step != nullptr)
		for (int i = step->choices.size() - 1; i >= 0; --i)
			lines.push_back({"HOST " + step->choices[i], is == Sync::Host && step->getIndex() == i, pick(Sync::Host, i)});
	if (plays)
		lines.push_back({"PATTERN", is == Sync::Pattern, pick(Sync::Pattern, step != nullptr ? sixteenth : -1)});
	return lines;
}

} // namespace lemus::panel
