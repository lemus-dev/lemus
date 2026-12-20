#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the
// scale is saved with the state.
class RY30Editor : public juce::AudioProcessorEditor {
public:
	explicit RY30Editor(RY30Processor &);
	~RY30Editor() override = default;

	void resized() override;
	ry30::HardwareView &viewForTests() { return m_view; }

private:
	RY30Processor &m_proc;
	ry30::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RY30Editor)
};
